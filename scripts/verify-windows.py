# Запускает серию контрольных расчётов после сборки в Windows. Сравнивает времена работы,
# температурные поля и показатели режимов при уточнении сетки.

from pathlib import Path
import tempfile, json, statistics, subprocess, time, csv, runpy, sys
from types import SimpleNamespace
# Первый аргумент указывает каталог сборки, второй задаёт место для результатов проверки.
build=Path(sys.argv[1]).resolve()
out=Path(sys.argv[2])
out.mkdir(exist_ok=True,parents=True)
ns=runpy.run_path(str(Path(__file__).with_name('check-controlled.py')))
ns['run'].__globals__.update(args=SimpleNamespace(build=build,out=out),example=Path(__file__).resolve().parents[1]/'examples/controlled-project.json')
save=ns['save']
rows=[]
for n in (64,96):
 for rep in range(3):
  fields={}
  for p in ([0,4] if rep%2==0 else [4,0]):
   with tempfile.TemporaryDirectory() as d:
    dest=Path(d)/'data'
    cmd=['mpiexec','-n','4',build/'heat_mpi.exe'] if p else [build/'heat_serial.exe']
    start=time.perf_counter()
    subprocess.run(cmd+f'--profile cylinder --scenario B --nr {n} --nz {n} --dt 1 --end 60 --out'.split()+[dest],check=True,timeout=100)
    wall=time.perf_counter()-start
    r=json.loads((dest/'summary.json').read_bytes())
    fields[p]={i['node_id']:float(i['temperature_C']) for i in csv.DictReader((dest/'final.csv').read_text().splitlines())}
    rows.append(dict(n=n,rep=rep+1,mpi=p,solver=r['solver_s'],wall=wall,balance=r['energy_balance_relative']))
  assert fields[0].keys()==fields[4].keys()
  err=max(abs(x-fields[4][k]) for k,x in fields[0].items())
  assert err<.01
  for i in rows[-2:]:i['error_C']=err
  save('benchmark.csv',rows)
 for k in ['solver','wall']:
  a,b=[statistics.median(i[k] for i in rows if i['n']==n and i['mpi']==p) for p in (0,4)]
  print(n,k,a,b,a/b,flush=True)
rows=[]
for name in 'ABC':
 for nr,nz,dt,p in [(12,20,15,0),(12,20,15,4),(24,40,12,0)]:
  r,t=ns['run'](name,nr=nr,nz=nz,dt=dt,processes=p)
  err=None
  if p:
   assert ref['mesh']==r['mesh'] and len(ref['frames'])==len(r['frames'])
   err=0
   for a,b in zip(ref['frames'],r['frames']):
    assert a['time_s']==b['time_s']
    err=max(err,max(abs(x-y) for x,y in zip(a['temperature_c'],b['temperature_c']) if x is not None))
   assert err<.01 and ns['metrics'](ref)['passed']==ns['metrics'](r)['passed']
  else:ref=r
  rows.append(dict(mode=name,nr=nr,nz=nz,dt=dt,mpi=p,err=err,wall=t,solver=r['compute_s'],balance=r['nir_summary'].get('energy_balance_relative'),**ns['metrics'](r)))
  save('physics.csv',rows)
  print(rows[-1],flush=True)

save('sensitivity.csv',[dict(mode=m,alpha=a,**ns['metrics'](ns['run'](m,alpha=a)[0]))
                        for m in 'BC' for a in (1248,1560,1872)])
