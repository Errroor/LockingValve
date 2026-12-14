# Дополняет серию замеров benchmark.py запусками на восьми процессах MPI с теми же исходными
# параметрами.

"""Дополнительная проверка на восьми процессах с теми же входными данными, что и в benchmark.py."""
from pathlib import Path
import csv, json, random, statistics, subprocess, time

root=Path(__file__).resolve().parents[2]
baseline=json.loads((root/'benchmark_latest.json').read_text(encoding='utf-8-sig'))
templates={trial['case']:trial for trial in baseline['trials'] if trial['p']==0}
folder=root/'results'/('benchmark_eight_'+time.strftime('%Y%m%d_%H%M%S'))
folder.mkdir(parents=True,exist_ok=False)
jobs=[(case,repeat) for case in templates for repeat in range(3)]
random.Random(64).shuffle(jobs)
trials=[]
for case,repeat in jobs:
    template=templates[case]
    output=folder/f'{case}_{repeat}'
    args=template['command'][1:].copy()
    original=Path(args[args.index('--out')+1])
    args[args.index('--out')+1]=str(output)
    command=[baseline['metadata']['mpi_launcher'],'-n','8',str(root/'build-qt/heat_mpi.exe'),*args]
    started=time.perf_counter()
    process=subprocess.run(command,capture_output=True,text=True,timeout=240)
    wall=time.perf_counter()-started
    if process.returncode or not (output/'COMPLETE').exists():raise RuntimeError(process.stdout+process.stderr)
    summary=json.loads((output/'summary.json').read_text())
    with (original/'final.csv').open() as a,(output/'final.csv').open() as b:
        serial,parallel=list(csv.DictReader(a)),list(csv.DictReader(b))
    assert len(serial)==len(parallel)
    error=0
    for a,b in zip(serial,parallel):
        assert all(a[k]==b[k] for k in ('node_id','r_m','z_m'))
        error=max(error,abs(float(a['temperature_C'])-float(b['temperature_C'])))
    assert error<1e-8
    trials.append(dict(case=case,p=8,repeat=repeat,external_wall_s=wall,summary=summary,max_final_difference_C=error,command=command))
    print(case,repeat,round(wall,4),flush=True)
rows=[]
for case in templates:
    selected=[trial for trial in trials if trial['case']==case]
    reference=next(row for row in baseline['rows'] if row['case']==case and row['p']==0)
    # Полное время включает запуск процессов, а время решателя охватывает только вычисления.
    wall=statistics.median(trial['external_wall_s'] for trial in selected)
    solver=statistics.median(trial['summary']['solver_s'] for trial in selected)
    rows.append(dict(case=case,p=8,repeats=3,wall_median_s=wall,solver_median_s=solver,speedup_wall=reference['wall_median_s']/wall,speedup_solver=reference['solver_median_s']/solver))
(root/'benchmark_eight_latest.json').write_text(json.dumps(dict(metadata=baseline['metadata'],rows=rows,trials=trials),indent=2))
print('EIGHT-PROCESS BENCHMARK PASSED',flush=True)
