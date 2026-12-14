# Повторяет запуски последовательного и MPI-решателей, собирает времена и формирует отчёт для
# сравнения производительности.

"""Повторные замеры времени работы штатных решателей на этом компьютере. Физическая достоверность модели здесь не оценивается."""
import argparse
import copy
import datetime
import hashlib
import json
import math
import os
from pathlib import Path
import platform
import statistics
import subprocess
import time
import uuid

BACKENDS = (("sequential", 0), ("mpi-1", 1), ("mpi-2", 2), ("mpi-4", 4))


def need(condition, message):
    if not condition:
        raise ValueError(message)


def digest(path):
    return hashlib.sha256(Path(path).read_bytes()).hexdigest()


def save(path, data):
    temp = path.with_suffix(path.suffix+".tmp")
    with temp.open("w", encoding="utf-8", newline="\n") as stream:
        json.dump(data, stream, ensure_ascii=False, indent=2, allow_nan=False)
    os.replace(temp, path)


def physical_input(request):
    result = copy.deepcopy(request)
    result.pop("run_id")
    result.pop("input_revision")
    return result


# Перед расчётом ускорения проверяем сопоставимость сеток, шагов и полей.
def compare(seq_request, seq, request, result):
    need(physical_input(seq_request) == physical_input(request), "Incomparable benchmark inputs")
    for key in ("model", "mesh", "units", "steps", "stability_step_s"):
        need(seq[key] == result[key], f"Incomparable result {key}")
    need(len(seq["frames"]) == len(result["frames"]) and bool(seq["frames"]), "Incomparable frame count")
    maximum = 0.0
    for reference, actual in zip(seq["frames"], result["frames"]):
        need(reference["time_s"] == actual["time_s"], "Incomparable time axis")
        a, b = reference["temperature_c"], actual["temperature_c"]
        need(len(a) == len(b) and bool(a), "Incomparable temperature array")
        for x, y in zip(a, b):
            need(math.isfinite(x) and math.isfinite(y), "Non-finite temperature")
            maximum = max(maximum, abs(x-y))
    return maximum


def summarize(samples):
    result = {}
    names = {name for name, _ in BACKENDS}
    need(all(s["backend"] in names and s["phase"] in ("warmup", "measured") for s in samples), "Unknown sample backend or phase")
    identities = [(s["phase"], s["cycle"], s["backend"]) for s in samples]
    need(len(set(identities)) == len(identities), "Duplicate benchmark sample")
    measured_cycles = {s["cycle"] for s in samples if s["phase"] == "measured"}
    for backend, _ in BACKENDS:
        selected = [s for s in samples if s["phase"] == "measured" and s["backend"] == backend]
        need({s["cycle"] for s in selected} == measured_cycles, "Unbalanced measured cycles")
        need(len(selected) >= 3, "At least three measured samples are required per backend")
        result[backend] = {}
        for key in ("compute_s", "process_wall_s"):
            values = [s[key] for s in selected]
            need(all(math.isfinite(v) and v > 0 for v in values), "Non-positive or non-finite measured duration")
            result[backend][key] = {"count": len(values), "median": statistics.median(values), "min": min(values), "max": max(values)}
    for backend, _ in BACKENDS:
        for key in ("compute_s", "process_wall_s"):
            result[backend][key]["speedup_ratio_of_medians"] = result["sequential"][key]["median"]/result[backend][key]["median"]
    return result


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--build", required=True)
    parser.add_argument("--mpiexec", required=True)
    parser.add_argument("--directory", required=True)
    parser.add_argument("--environment", required=True, help="JSON with CPU, memory, runtime and build details")
    parser.add_argument("--nr", type=int, default=64)
    parser.add_argument("--nz", type=int, default=96)
    parser.add_argument("--duration", type=float, default=5400)
    parser.add_argument("--output-interval", type=float, default=5400)
    parser.add_argument("--max-step", type=float, default=1)
    parser.add_argument("--repeats", type=int, default=5)
    parser.add_argument("--warmups", type=int, default=1)
    parser.add_argument("--timeout", type=float, default=300)
    args = parser.parse_args()
    need(args.repeats >= 3 and args.warmups >= 1, "Use at least one warmup and three measured cycles")
    need(args.nr >= 4 and args.nz > 0, "The grid must support four MPI ranks")
    need(all(math.isfinite(v) and v > 0 for v in (args.duration, args.output_interval, args.max_step, args.timeout)), "Invalid time settings")
    root, build = Path(args.directory).resolve(), Path(args.build).resolve()
    need(not root.exists() or not any(root.iterdir()), "Use a new or empty benchmark directory; previous results are preserved")
    root.mkdir(parents=True, exist_ok=True)
    suffix = ".exe" if os.name == "nt" else ""
    driver, sequential, mpi = (build/(name+suffix) for name in ("benchmark_driver", "lockingvalve_solver", "lockingvalve_mpi"))
    launcher = Path(args.mpiexec).resolve()
    supervisor = build/("lockingvalve_mpi_host"+suffix) if os.name == "nt" else None
    binaries = (driver, sequential, mpi, launcher)+((supervisor,) if supervisor else ())
    for binary in binaries:
        need(binary.is_file(), f"Missing executable: {binary}")
    environment = json.loads(Path(args.environment).read_text(encoding="utf-8-sig"))
    compiler = json.loads(subprocess.check_output([str(driver), "info"], text=True))
    need(compiler["ndebug"] is True, "Benchmark requires a release build")
    repo = Path(__file__).resolve().parents[1]
    revision = subprocess.check_output(["git", "rev-parse", "HEAD"], cwd=repo, text=True).strip()
    template = root/"template-request.json"
    subprocess.run([str(driver), "prepare", str(template), str(args.nr), str(args.nz), str(args.duration), str(args.output_interval), str(args.max_step)], check=True)
    canonical = json.loads(template.read_text(encoding="utf-8"))
    report = {"format": "lockingvalve-performance", "schema_version": 1, "started_at_utc": datetime.datetime.now(datetime.timezone.utc).isoformat(),
              "source_revision": revision, "source_worktree_status": subprocess.check_output(["git", "status", "--short"], cwd=repo, text=True),
              "platform": platform.platform(), "logical_processors": os.cpu_count(), "environment": environment, "compiler": compiler,
              "binary_sha256": {str(p): digest(p) for p in binaries}, "request": canonical,
              "warmups_per_backend": args.warmups, "measured_cycles": args.repeats, "order": "rotating backend order per cycle; all warmups excluded",
              "timing": {"compute_s": "production worker timer: sequential profile and step; MPI maximum of local accumulated halo exchange, profile, step and copy times; excludes setup, gather, progress, JSON and file I/O",
                         "process_wall_s": "Python perf_counter around child process: includes worker/MPI startup, input, solve, progress output, JSON and file I/O; on Windows includes the production MPI supervisor and its child cleanup; excludes later contract validation and comparison; Qt is not included"},
              "temperature_error_metric": "max absolute difference over every cell at saved times only, degC", "temperature_limit_c": .01,
              "physical_validation_checked": False, "release_target_approved": False, "release_speedup_target_confirmed": False,
              "samples": [], "status": "running"}
    samples = report["samples"]
    save(root/"report.json", report)
    try:
        cycles = [("warmup", i) for i in range(args.warmups)]+[("measured", i) for i in range(args.repeats)]
        for phase, cycle in cycles:
            order = BACKENDS[cycle % len(BACKENDS):]+BACKENDS[:cycle % len(BACKENDS)]
            cycle_results = {}
            for backend, processes in order:
                prefix = f"{phase}-{cycle+1}-{backend}"
                request_path, result_path = root/(prefix+"-request.json"), root/(prefix+"-result.json")
                request = copy.deepcopy(canonical);request["run_id"] = str(uuid.uuid4())
                save(request_path, request)
                launch = ([str(supervisor), str(launcher), str(mpi), str(processes)] if supervisor else [str(launcher), "-n", str(processes), str(mpi)]) if processes else [str(sequential)]
                command = launch+[str(request_path), str(result_path), str(root/(prefix+"-cancel.flag"))]
                print(f"{phase} {cycle+1}: {backend}", flush=True)
                with (root/(prefix+"-stdout.log")).open("wb") as out, (root/(prefix+"-stderr.log")).open("wb") as err:
                    started = time.perf_counter()
                    subprocess.run(command, stdout=out, stderr=err, timeout=args.timeout, check=True)
                    wall = time.perf_counter()-started
                subprocess.run([str(driver), "validate", str(request_path), str(result_path), str(processes)], stdout=subprocess.DEVNULL, check=True)
                result = json.loads(result_path.read_text(encoding="utf-8"))
                sample = {"phase": phase, "cycle": cycle+1, "backend": backend, "processes": processes or 1, "command": command,
                          "request_file": str(request_path), "request_sha256": digest(request_path), "result_file": str(result_path), "result_sha256": digest(result_path),
                          "run_id": request["run_id"], "compute_s": result["compute_s"], "process_wall_s": wall, "steps": result["steps"], "solver_version": result["solver_version"]}
                need(math.isfinite(sample["compute_s"]) and sample["compute_s"] > 0, "Invalid worker timer")
                samples.append(sample);cycle_results[backend] = (request, result, sample)
                save(root/"report.json", report)
            seq_request, seq, _ = cycle_results["sequential"]
            for backend, (request, result, sample) in cycle_results.items():
                error = compare(seq_request, seq, request, result)
                sample["max_temperature_difference_c"] = error
                need(error <= .01, f"{backend} exceeds temperature equivalence limit: {error}")
            save(root/"report.json", report)
        report["summary"] = summarize(samples)
        report["observed_compute_speedup_ge_2_on_4"] = report["summary"]["mpi-4"]["compute_s"]["speedup_ratio_of_medians"] >= 2
        report["status"] = "completed"
        report["completed_at_utc"] = datetime.datetime.now(datetime.timezone.utc).isoformat()
        save(root/"report.json", report)
        print(json.dumps(report["summary"], indent=2), flush=True)
    except Exception as error:
        report["status"] = "failed";report["error"] = str(error);save(root/"report.json", report)
        raise


if __name__ == "__main__":
    main()
