# Проверяет режимы A, B и C шаблона «Контроль прогрева». Исследует влияние параметров модели и при
# указании --compare сверяет поля с результатами MPI.

"""Воспроизводит исследование прогрева стенки с контролем ограничений на программах, собранных в режиме Release."""
import sys
import argparse, csv, json, statistics, subprocess, tempfile, time, uuid
from pathlib import Path

# Множитель задаёт темп роста температуры пара до достижения верхней границы.
def ramp(factor):
    points, T = [], 90.
    for t in range(0, 21001, 60):
        points.append(dict(time_s=t, temperature_c=T))
        if T >= 497:
            break
        T = min(497., T+factor*min(4., max(1.5, 4.57-.0068*T)))
    return points

def run(name, factor=None, alpha=1560, profile='flange', nr=12, nz=20, dt=15, processes=0):
    project=json.loads(example.read_text(encoding='utf8'))
    mode=project['modes']['ABC'.index(name)]
    wall=mode['boundaries'][0]
    project['fem'].update(profile=profile, alpha_initial=alpha)
    wall['transfer_w_m2_k']=mode['transfer_w_m2_k']=alpha
    if factor is not None:
        wall['points']=ramp(factor)
    req=dict(format='lockingvalve-solver-request',schema_version=1,model='axisymmetric-p1-fem-v2',
             run_id=uuid.uuid4().hex,input_revision='study',project=project,mode_id=mode['id'],
             mesh=dict(radial_cells=nr,axial_cells=nz),time=dict(duration_s=21000,max_step_s=dt,output_interval_s=dt))
    with tempfile.TemporaryDirectory() as tmp:
        path=Path(tmp)
        (path/'in.json').write_text(json.dumps(req),encoding='utf8')
        cmd=['mpiexec','-n',str(processes),args.build/('lockingvalve_mpi.exe' if sys.platform=='win32' else 'lockingvalve_mpi')] if processes else [args.build/('lockingvalve_solver.exe' if sys.platform=='win32' else 'lockingvalve_solver')]
        start=time.perf_counter()
        p=subprocess.run(cmd+[path/'in.json',path/'out.json',path/'stop'],capture_output=True,timeout=180)
        elapsed=time.perf_counter()-start
        if p.returncode:
            raise RuntimeError((p.stdout+p.stderr).decode(errors='replace')[-600:])
        result=json.loads((path/'out.json').read_bytes())
    return result, elapsed

def metrics(r):
    frames,mesh=r['frames'],r['mesh']
    nz=mesh['axial_cells']
    outside=[max(i for i in range(z,len(mesh['active']),nz) if mesh['active'][i]) for z in range(nz)]
    field={f['time_s']:f['temperature_c'] for f in frames}
    delta=peak_rate=spread=0
    worst_delta=worst_rate=-1000
    first=None
    for t,v in field.items():
        prev=field.get(t-60)
        for z,i in enumerate(outside):
            a,b=v[z],v[i]
            gap=a-b
            delta=max(delta,gap)
            limit=min(50 if b<=400 else 30 if b<=450 else 20,max(0,110-.2*b))
            if gap-limit>worst_delta:
                worst_delta=gap-limit
                at=t
                peak_limit=limit
                peak_gap=gap
            if gap>limit and first is None:
                first=t
            if prev:
                rate=a-prev[z]
                peak_rate=max(peak_rate,rate)
                worst_rate=max(worst_rate,rate-max(1.5,min(4,4.57-.0068*a)))
        spread=max(spread,max(x for x in v if x is not None)-min(x for x in v if x is not None))
        assert min(x for x in v if x is not None)>=90-1e-6
        assert max(x for x in v if x is not None)<=497+1e-6
    target=r['nir_summary']['target_time_s']
    return dict(target_s=target,peak_rate=peak_rate,rate_excess=worst_rate,peak_delta=delta,
                gap_at_worst=peak_gap,limit_at_worst=peak_limit,worst_s=at,delta_excess=worst_delta,first_red_s=first,
                peak_spread=spread,passed=target is not None and max(worst_rate,worst_delta)<=0 and spread<=50)

def save(file,rows):
    with (args.out/file).open('w',newline='',encoding='utf8') as f:
        writer=csv.DictWriter(f,fieldnames=rows[0])
        writer.writeheader()
        writer.writerows(rows)

def sweep():
    rows=[dict(factor=i/1000,**metrics(run('A',factor=i/1000)[0])) for i in range(900,1021,5)]
    save('sweep.csv',rows)
    print('Fastest feasible',min((r for r in rows if r['passed']),key=lambda r:r['target_s']))
    save('sensitivity.csv',[dict(mode=name,alpha=a,**metrics(run(name,alpha=a)[0]))
                            for name in 'ABC' for a in (1248,1560,1872,8000)])

def history():
    summary=[]
    for name in 'ABC':
        result,_=run(name)
        mesh=result['mesh']
        layers=mesh['axial_cells']
        rows=[]
        exposure=0
        previous=0
        for f,probe in zip(result['frames'],result['nir_history']):
            t,v=f['time_s'],f['temperature_c']
            assert t==probe['time_s']
            worst=-float('inf')
            for z in range(layers):
                inner=v[z]
                outer=next(x for x in reversed(v[z::layers]) if x is not None)
                limit=min(50 if outer<=400 else 30 if outer<=450 else 20,max(0,110-.2*outer))
                delta=inner-outer
                if delta-limit>worst:
                    worst=delta-limit
                    point=dict(z_mm=mesh['z_centers_m'][z]*1000,local_delta=delta,limit=limit)
            if worst>0:
                exposure+=t-previous
            previous=t
            rows.append(dict(**probe,**point,exposure_s=exposure))
        save(f'wall-{name}.csv',rows)
        e=result['nir_summary']['energy_balance_relative']
        assert e<1e-7
        summary.append(dict(mode=name,exposure_s=exposure,energy_error=e,**metrics(result)))
    save('wall.csv',summary)
    assert [row['passed'] for row in summary]==[True,True,False]
    assert summary[0]['target_s']<summary[1]['target_s']

def compare():
    rows=[]
    for profile in ('flange','cylinder'):
        for name in 'ABC':
            ref=None
            for n in (0,1,2,4,8):
                inner,full,err=[],[],0.
                for _ in range(3):
                    r,wall=run(name,profile=profile,processes=n)
                    inner.append(r['compute_s'])
                    full.append(wall)
                    if ref is None:
                        ref=r
                        baseline=metrics(ref)
                        save(f'{profile}-{name}.csv',r['nir_history'])
                    assert r['mesh']==ref['mesh']
                    assert len(r['frames'])==len(ref['frames'])
                    for a,b in zip(ref['frames'],r['frames']):
                        assert a['time_s']==b['time_s']
                        err=max(err,max(abs(x-y) for x,y in zip(a['temperature_c'],b['temperature_c']) if x is not None))
                assert err<=.01 and baseline['passed']==metrics(r)['passed']
                median=statistics.median(inner)
                if n==0:
                    serial=median
                rows.append(dict(mode=name,profile=profile,mpi=n,err=err,median_s=median,wall_s=statistics.median(full),
                                 S=serial/median,E=serial/median/max(1,n),times=inner,full=full,**metrics(r)))
                save('comparison.csv',rows)
                print(profile,name,n,err,median,flush=True)

def refine():
    rows=[]
    for name in 'ABC':
        for nr,nz,dt in [(6,10,30),(12,20,30),(12,20,15),(12,20,12),(24,40,15),(24,40,12)]:
            r,_=run(name,nr=nr,nz=nz,dt=dt)
            rows.append(dict(mode=name,nr=nr,nz=nz,dt=dt,**metrics(r)))
            save('refine.csv',rows)

if __name__=='__main__':
    parser=argparse.ArgumentParser()
    parser.add_argument('build',type=Path)
    parser.add_argument('out',type=Path)
    parser.add_argument('--compare',action='store_true')
    args=parser.parse_args()
    args.out.mkdir(exist_ok=True,parents=True)
    example=Path(__file__).resolve().parents[1]/'examples'/'controlled-project.json'
    history()
    sweep()
    refine()
    if args.compare:
        compare()
