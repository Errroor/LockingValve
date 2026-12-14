# Проверяет решатели НИР на задаче с известным точным решением (MMS). Оценивает сходимость и
# сверяет сохранённые поля последовательного и MPI-расчётов.

"""Запускаем собранные программы и сравниваем все узлы на каждом сохранённом временном слое."""
from pathlib import Path
import subprocess, json, csv, math, xml.etree.ElementTree as ET, statistics, time, hashlib, sys, os, shutil
root = Path(__file__).resolve().parents[2]
stamp = time.strftime('%Y%m%d_%H%M%S')
base = root / 'results' / ('verification_' + stamp)
base.mkdir(parents=True, exist_ok=False)
mpiexec=os.environ.get('MPIEXEC') or shutil.which('mpiexec') or str(Path(os.environ.get('ProgramFiles','C:/Program Files'))/'Microsoft MPI/Bin/mpiexec.exe')

def run(name, args, p=0, trace=True):
    out = base / name
    cmd = [str(root / 'build-qt/heat_serial.exe')] if p == 0 else [mpiexec,
        '-n', str(p), str(root / 'build-qt/heat_mpi.exe')]
    cmd += list(map(str, args)) + ['--out', str(out)]
    if trace:
        cmd += ['--trace']
    r = subprocess.run(cmd, cwd=root, capture_output=True, text=True,
        timeout=240)
    if r.returncode:
        raise RuntimeError(' '.join(cmd) + '\n' + r.stdout + r.stderr)
    assert (out / 'COMPLETE').exists()
    info = json.loads((out / 'summary.json').read_text())
    assert info['max_true_residual'] <= 1.00001e-12
    print(name, r.stdout.strip(), flush=True)
    return (out, info)

def rows(path):
    with path.open(newline='') as f:
        return list(csv.DictReader(f))

# Сравниваем соответствующие строки по ключам, чтобы не пропустить различие временных слоёв.
def diff(a, b, name, keys):
    ar, br = (rows(a / name), rows(b / name))
    assert len(ar) == len(br)
    error = 0
    for x, y in zip(ar, br):
        assert all((x[k] == y[k] for k in keys))
        error = max(error, abs(float(x['temperature_C']) - float(y[
            'temperature_C'])))
    assert error < 1e-08, (name, error)
    return (error, len(ar))

def vtk(path):
    final = {int(x['node_id']): float(x['temperature_C']) for x in rows(
        path / 'final.csv')}
    index = ET.parse(path / 'result.pvtu')
    counts = 0
    for part in index.findall('.//Piece'):
        tree = ET.parse(path / part.attrib['Source'])
        piece = tree.find('.//Piece')
        data = piece.find('PointData')
        vals = {x.attrib['Name']: x.text.split() for x in data}
        assert len(vals['GlobalNodeId']) == int(piece.attrib[
            'NumberOfPoints'])
        for i, t in zip(vals['GlobalNodeId'], vals['Temperature_C']):
            assert abs(final[int(i)] - float(t)) < 1e-09
        conn = piece.find(
            'Cells/DataArray[@Name="connectivity"]').text.split()
        assert len(conn) == 3 * int(piece.attrib['NumberOfCells'])
        assert all((0 <= int(x) < int(piece.attrib['NumberOfPoints'])
            for x in conn))
        counts += int(piece.attrib['NumberOfCells'])
    assert counts == json.loads((path / 'summary.json').read_text())[
        'triangles']
    return len(final)
comparisons = []
space = []
for n in [8, 16, 32]:
    args = ['--case', 'mms', '--nr', n, '--nz', n, '--dt', 0.05, '--end',
        60]
    a, info = run('mms_n' + str(n) + '_serial', args)
    space.append(info | {'n': n})
    for p in [1, 2, 4] if n == 16 else [4]:
        b, binfo = run('mms_n' + str(n) + '_p' + str(p), args, p)
        de, nt = diff(a, b, 'trace.csv', ['time_s', 'node_id'])
        df, nn = diff(a, b, 'final.csv', ['node_id', 'r_m', 'z_m'])
        vtk(b)
        comparisons.append({'case': 'mms', 'n': n, 'processes': p,
            'max_history_difference_C': de, 'max_final_difference_C': df,
            'compared_history_values': nt, 'nodes': nn, 'serial': info,
            'parallel': binfo})
for i in range(1, len(space)):
    space[i]['order_L2'] = math.log2(space[i - 1]['relative_L2'] / space[i][
        'relative_L2'])
    assert 1.8 < space[i]['order_L2'] < 2.1
for profile, n, nz, scenario in [('cylinder', 16, 24, 'B'), ('flange', 12,
    20, 'A')]:
    args = ['--case', 'heat', '--profile', profile, '--scenario', scenario,
        '--nr', n, '--nz', nz, '--dt', 10, '--end', 9000]
    a, info = run(profile + '_serial', args)
    for p in [1, 2, 4]:
        b, binfo = run(profile + '_p' + str(p), args, p)
        de, nt = diff(a, b, 'trace.csv', ['time_s', 'node_id'])
        df, nn = diff(a, b, 'final.csv', ['node_id', 'r_m', 'z_m'])
        vtk(b)
        comparisons.append({'case': profile, 'scenario': scenario,
            'processes': p, 'max_history_difference_C': de,
            'max_final_difference_C': df, 'compared_history_values': nt,
            'nodes': nn, 'serial': info, 'parallel': binfo})
    args = ['--case', 'mms', '--nr', 7, '--nz', 10, '--dt', 0.3, '--end', 2]
a, ia = run('uneven_serial', args)
b, ib = run('uneven_p4', args, 4)
de, nt = diff(a, b, 'trace.csv', ['time_s', 'node_id'])
vtk(b)
comparisons.append({'case': 'uneven_partition_short_final_step',
    'processes': 4, 'max_history_difference_C': de,
    'compared_history_values': nt, 'serial': ia, 'parallel': ib})
temporal = []
ref, ir = run('time_reference', ['--case', 'mms', '--nr', 16, '--nz', 16,
    '--dt', 0.125, '--end', 60], trace=False)
reference = [float(x['temperature_C']) for x in rows(ref / 'final.csv')]
for dt in [4, 2, 1]:
    a, info = run('time_dt' + str(dt), ['--case', 'mms', '--nr', 16, '--nz',
        16, '--dt', dt, '--end', 60], trace=False)
    values = [float(x['temperature_C']) for x in rows(a / 'final.csv')]
    temporal.append({'dt': dt, 'difference_to_dt_0125_C': max((abs(x - y)
        for x, y in zip(values, reference)))})
assert temporal[0]['difference_to_dt_0125_C'] > temporal[1][
    'difference_to_dt_0125_C'] > temporal[2]['difference_to_dt_0125_C']
before = hashlib.sha256((a / 'final.csv').read_bytes()).hexdigest()
bad = []
for args in [['--dt', '0', '--out', str(base / 'bad_dt')], ['--nr', 'oops',
    '--out', str(base / 'bad_nr')], ['--case', 'mms', '--profile', 'flange',
    '--out', str(base / 'bad_mms')], ['--out', str(a)]]:
    r = subprocess.run([str(root / 'build-qt/heat_serial.exe')] + args, cwd=root,
        capture_output=True, text=True, timeout=20)
    assert r.returncode != 0
    bad.append({'arguments': args, 'returncode': r.returncode,
        'message': r.stderr.strip()})
assert hashlib.sha256((a / 'final.csv').read_bytes()).hexdigest() == before
result = {'run_directory': str(base), 'comparison_tolerance_C': 1e-08,
    'space': space, 'temporal': temporal, 'comparisons': comparisons,
    'invalid_input_checks': bad, 'all_passed': True, 'source_sha256':hashlib.sha256((root/'src/nir/heat.hpp').read_bytes()).hexdigest()}
(base / 'verification.json').write_text(json.dumps(result, indent=2),
    encoding='utf-8')
(root / 'verification_latest.json').write_text(json.dumps(result, indent=2),
    encoding='utf-8')
print('ALL VERIFICATION CHECKS PASSED', flush=True)
