# Измеряет время решения одной задачи НИР на разных сетках и числе процессов. Повторяет запуски и
# сохраняет результаты для анализа ускорения.

"""Измеряем ускорение при фиксированном размере задачи. Записываем данные компьютера и программ, повторы запускаем в случайном порядке без трассировки."""
from pathlib import Path
import argparse, csv, hashlib, json, os, platform, random, shutil, statistics, subprocess, time
root=Path(__file__).resolve().parents[2]
p=argparse.ArgumentParser();p.add_argument('--quick',action='store_true',help='Only 60 s series');p.add_argument('--mpiexec',default=os.environ.get('MPIEXEC') or shutil.which('mpiexec') or str(Path(os.environ.get('ProgramFiles','C:/Program Files'))/'Microsoft MPI/Bin/mpiexec.exe'));args=p.parse_args()
def call(cmd):return subprocess.run(cmd,check=True,capture_output=True,text=True,timeout=30).stdout.strip()
def cpu():
    if platform.system()=='Windows':
        try:
            import winreg
            with winreg.OpenKey(winreg.HKEY_LOCAL_MACHINE,r'HARDWARE\DESCRIPTION\System\CentralProcessor\0') as key:return winreg.QueryValueEx(key,'ProcessorNameString')[0].strip()
        except Exception:return platform.processor() or 'unknown'
    try:return next(line.split(':',1)[1].strip() for line in Path('/proc/cpuinfo').read_text().splitlines() if line.startswith('model name'))
    except Exception:return platform.processor() or 'unknown'
def sha(path):return hashlib.sha256(path.read_bytes()).hexdigest()
serial=root/'build-qt/heat_serial.exe';mpi=root/'build-qt/heat_mpi.exe'
metadata={'date':time.strftime('%Y-%m-%d %H:%M:%S %z'),'os':platform.platform(),'cpu':cpu(),'available_logical_cpus':len(os.sched_getaffinity(0)) if hasattr(os,'sched_getaffinity') else os.cpu_count(),'serial_version':call([str(serial),'--version']),'mpi_version':call([args.mpiexec,'-n','1',str(mpi),'--version']),'source_sha256':{f.name:sha(f) for f in sorted((root/'src/nir').glob('*'))},'binaries_sha256':{f.name:sha(f) for f in (serial,mpi)},'mpi_launcher':args.mpiexec,'environment':{k:os.environ[k] for k in os.environ if k.startswith('OMPI_MCA_') or k in ('MSMPI_BENCHMARK','UCX_VFS_ENABLE')},'repeat_order_seed':64,'build_info':json.loads((root/'build-qt/build_info.json').read_text(encoding='utf-8-sig')) if (root/'build-qt/build_info.json').exists() else None}
base=root/'results'/('benchmark_'+time.strftime('%Y%m%d_%H%M%S'));base.mkdir(parents=True)
cases=[(f'early_{n}x{n}','cylinder','B',n,n,1,60,5,[0,1,2,4]) for n in [32,64,128]]
if not args.quick:cases += [('full_cylinder_16x24','cylinder','B',16,24,10,9000,3,[0,2,4]),('full_flange_12x20','flange','A',12,20,10,9000,3,[0,2,4]),('full_cylinder_64x64','cylinder','B',64,64,10,9000,3,[0,2,4])]
jobs=[(c,r,n) for c in cases for r in range(c[7]) for n in c[8]];random.Random(64).shuffle(jobs)
trials=[]
# Порядок запусков влияет на прогрев процессора, поэтому задания перемешаны.
for c,r,n in jobs:
    name,profile,mode,nr,nz,dt,end,repeats,_=c;out=base/f'{name}_p{n}_r{r}'
    cmd=([str(serial)] if not n else [args.mpiexec,'-n',str(n),str(mpi)])+['--case','heat','--profile',profile,'--scenario',mode,'--nr',str(nr),'--nz',str(nz),'--dt',str(dt),'--end',str(end),'--out',str(out)]
    start=time.perf_counter();res=subprocess.run(cmd,capture_output=True,text=True,timeout=600);wall=time.perf_counter()-start
    if res.returncode or not (out/'COMPLETE').exists():raise RuntimeError(res.stdout+res.stderr)
    summary=json.loads((out/'summary.json').read_text());trials.append(dict(case=name,p=n,repeat=r,external_wall_s=wall,summary=summary,command=cmd));print(name,n,r,round(wall,4),flush=True)
    (base/'progress.json').write_text(json.dumps(trials,indent=2))
rows=[]
for c in cases:
    for n in c[8]:
        items=[x for x in trials if x['case']==c[0] and x['p']==n];wall=[x['external_wall_s'] for x in items];solver=[x['summary']['solver_s'] for x in items]
        rows.append(dict(case=c[0],nr=c[3],nz=c[4],dt=c[5],end=c[6],p=n,repeats=len(items),wall_median_s=statistics.median(wall),wall_min_s=min(wall),wall_max_s=max(wall),solver_median_s=statistics.median(solver)))
for row in rows:
    ref=next(x for x in rows if x['case']==row['case'] and x['p']==0);row['speedup_wall']=ref['wall_median_s']/row['wall_median_s'];row['speedup_solver']=ref['solver_median_s']/row['solver_median_s']
result=dict(metadata=metadata,rows=rows,trials=trials)
(root/'benchmark_latest.json').write_text(json.dumps(result,ensure_ascii=False,indent=2),encoding='utf-8')
with (root/'benchmark_latest.csv').open('w',newline='',encoding='utf-8-sig') as f:w=csv.DictWriter(f,fieldnames=rows[0].keys());w.writeheader();w.writerows(rows)
print('BENCHMARK COMPLETE',flush=True)
