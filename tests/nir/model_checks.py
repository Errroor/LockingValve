# Проверяет энергетический баланс, диапазон температур и изменение результатов при сгущении сетки
# и уменьшении шага времени.

"""Проверяем границы значений, энергию, показатели, сходимость полного расчёта при сгущении сетки и обработку ошибок."""
import csv, json, math, subprocess, time, hashlib, os
from pathlib import Path
root=Path(__file__).resolve().parents[2]
base=root/'results'/('model_checks_'+time.strftime('%Y%m%d_%H%M%S'));base.mkdir(parents=True)
# Имя эксперимента отделяет его выходные файлы от других вариантов сетки и шага.
def run(name, args, mpi=False):
    out=base/name
    cmd=([os.environ.get('MPIEXEC','mpiexec'),'-n','4',str(root/'build-qt/heat_mpi.exe')] if mpi else [str(root/'build-qt/heat_serial.exe')])+list(map(str,args))+['--out',str(out)]
    r=subprocess.run(cmd,capture_output=True,text=True,timeout=240)
    if r.returncode:raise RuntimeError(r.stdout+r.stderr)
    s=json.loads((out/'summary.json').read_text());rows=list(csv.DictReader((out/'history.csv').open()))
    assert (out/'COMPLETE').is_file() and len(rows)==s['time_steps']+1
    assert s['max_error_C'] is None and s['relative_L2'] is None and not s['error_evaluated']
    assert s['min_C']>=90-1e-7 and s['max_C']<=497+1e-7
    assert s['energy_balance_relative']<1e-8
    assert abs(max(float(x['wall_delta_C']) for x in rows)-s['peak_wall_delta_C'])<1e-10
    rates=[float(x['inner_rate_60s_C_min']) for x in rows if x['inner_rate_60s_C_min']]
    if rates:assert abs(max(0,*rates)-s['max_inner_rate_C_min'])<1e-10
    else:assert s['max_inner_rate_C_min'] is None
    assert (s['target_time_s'] is not None)==s['target_reached']
    print(name,round(s['center_C'],5),round(s['peak_wall_delta_C'],5),s['max_inner_rate_C_min'],flush=True)
    return s,rows,out
rows=[]
for profile in ['cylinder','flange']:
    for nr,nz in [(4,6),(12,20),(24,40)]:
        for dt in [1,10,20]:
            name=f'bound_{profile}_{nr}_{nz}_{dt}';s,_,_=run(name,['--profile',profile,'--nr',nr,'--nz',nz,'--dt',dt,'--end',60]);rows.append(dict(name=name,summary=s))
refinement=[]
for profile in ['cylinder','flange']:
    for nr,nz,dt in [(8,12,10),(16,24,10),(32,48,10),(32,48,5),(32,48,2.5),(32,48,1.25)]:
        name=f'full_{profile}_{nr}_{nz}_{dt}';s,h,o=run(name,['--profile',profile,'--nr',nr,'--nz',nz,'--dt',dt]);refinement.append(dict(profile=profile,nr=nr,nz=nz,dt=dt,summary=s,directory=str(o)))
scenarios=[]
for name in ['A','B','C']:
    s,h,o=run('scenario_'+name,['--nr',16,'--nz',24,'--scenario',name]);scenarios.append(dict(scenario=name,summary=s,directory=str(o)))
assert scenarios[0]['summary']['center_C']>scenarios[1]['summary']['center_C']>scenarios[2]['summary']['center_C']
s,h,o=run('knots',['--nr',8,'--nz',12,'--dt',700,'--end',2000,'--target',600]);assert {900.,1800.}.issubset({float(x['time_s']) for x in h}) and not s['target_reached']
s,h,o=run('short',['--nr',8,'--nz',12,'--dt',1,'--end',2,'--target',600]);assert s['target_time_s'] is None and s['max_inner_rate_C_min'] is None
bad=[]
for k,argv in [('limit',['--maxit','1']),('geometry',['--ri','.2']),('material',['--cp','0'])]:
    out=base/('bad_'+k);cmd=[str(root/'build-qt/heat_serial.exe')]+argv+['--out',str(out)]
    r=subprocess.run(cmd,capture_output=True,text=True,timeout=20);assert r.returncode!=0 and not (out/'COMPLETE').exists()
    if k=='limit':assert json.loads((out/'status.json').read_text())['status']=='failed'
    bad.append({'name':k,'returncode':r.returncode,'message':r.stderr.strip()})
result={'bounds':rows,'refinement':refinement,'scenarios':scenarios,'invalid':bad,'all_passed':True,'source_sha256':hashlib.sha256((root/'src/nir/heat.hpp').read_bytes()).hexdigest()}
(root/'model_checks_latest.json').write_text(json.dumps(result,indent=2));print('MODEL CHECKS PASSED',flush=True)
