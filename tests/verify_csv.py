# Независимо читает выгруженные CSV средствами Python и сверяет данные с исходными результатами,
# не используя код записи CSV на C++.

"""Независимо проверяем CSV без использования кода записи и расчёта показателей на C++."""
import argparse
import bisect
import csv
import datetime
import hashlib
import json
import math
from pathlib import Path
import subprocess

COMMON = "csv_schema_version export_kind text_encoding export_id exported_at_utc batch_id batch_state batch_complete project_id mode_id mode_name run_id input_revision model solver_version demonstration run_state result_complete implementation processes result_file result_sha256 radial_cells axial_cells duration_s max_step_s output_interval_s initial_temperature_c physical_validation_checked project_schema_version request_schema_version result_schema_version".split()
EXTRA = {
    "summary-v1": "row_kind criteria_state criteria_reason target_state target_reason target_time_s target_observed_until_s peak_temperature_c peak_difference_c peak_heating_rate_c_min criterion_quantity criterion_unit criterion_region criterion_interval criterion_start_s criterion_end_s criterion_equality criterion_source limit_value fact_value fact_time_s excess_value margin_value first_violation_s checked_samples violated_samples criterion_state criterion_reason".split(),
    "field-v1": "row_kind frame_index time_s radial_cell_index axial_cell_index r_m z_m temperature_c reason".split(),
    "control-points-v1": "row_kind frame_index time_s point_name point_definition_source r_requested_m z_requested_m radial_cell_index axial_cell_index r_cell_center_m z_cell_center_m temperature_c heating_rate_c_min reason".split(),
}
NUMERIC = set("processes radial_cells axial_cells duration_s max_step_s output_interval_s initial_temperature_c project_schema_version request_schema_version result_schema_version target_time_s target_observed_until_s peak_temperature_c peak_difference_c peak_heating_rate_c_min criterion_start_s criterion_end_s limit_value fact_value fact_time_s excess_value margin_value first_violation_s checked_samples violated_samples frame_index time_s radial_cell_index axial_cell_index r_m z_m temperature_c r_requested_m z_requested_m r_cell_center_m z_cell_center_m heating_rate_c_min".split())

def need(ok, message):
    if not ok:
        raise AssertionError(message)

# Числовые ячейки сверяем с расчётом с учётом допустимой погрешности.
def numeric(row, key, expected):
    value = row[key]
    if expected is None:
        need(value == "", f"{key}: missing value was replaced by {value!r}")
    else:
        need(value != "", f"{key}: lost numeric value")
        actual = float(value)
        need(math.isfinite(actual) and math.isclose(actual, expected, rel_tol=2e-14, abs_tol=1e-12), f"{key}: {actual} != {expected}")

def default_points(result):
    mesh = result["mesh"]
    r, z = mesh["r_centers_m"], mesh["z_centers_m"]
    return [{"name": name, "r_m": coordinate, "z_m": z[len(z)//2]} for name, coordinate in zip(("T1", "T2", "T3"), (r[0], r[len(r)//2], r[-1]))]

def point_definitions(run):
    if run["points"] is None:
        return default_points(run["result"]), "default-cell-centers-v1"
    return run["points"]["points"], "saved"

def check_metadata(row, run, context, kind):
    q, result = run["request"], run["result"]
    project = q["project"]
    mode = next(m for m in project["modes"] if m["id"] == q["mode_id"])
    expected = {"csv_schema_version": "1", "export_kind": kind, "text_encoding": "apostrophe-prefix-v1", "batch_id": context["batch_id"], "batch_state": context["batch_state"], "batch_complete": str(context["batch_complete"]).lower(), "project_id": project["project_id"], "mode_id": q["mode_id"], "mode_name": mode["name"], "run_id": q["run_id"], "input_revision": q["input_revision"], "model": q["model"], "solver_version": result["solver_version"] if result else "", "demonstration": str(project["demonstration"]).lower(), "run_state": run["state"], "result_complete": str(run["state"] == "completed").lower(), "implementation": "mpi" if run["mpi"] else "sequential", "result_file": run["result_file"], "result_sha256": run["result_sha256"], "physical_validation_checked": "false"}
    for key in ("export_id", "exported_at_utc"):
        if key in context:
            expected[key] = context[key]
        need(bool(row[key]), f"Missing {key}")
    datetime.datetime.strptime(row["exported_at_utc"], "%Y-%m-%dT%H:%M:%SZ")
    for key, value in expected.items():
        need(row[key] == value, f"Metadata {key}: {row[key]!r} != {value!r}")
    for key, value in {"processes": run["processes"], "radial_cells": q["mesh"]["radial_cells"], "axial_cells": q["mesh"]["axial_cells"], **q["time"], "initial_temperature_c": project["initial_temperature_c"], "project_schema_version": 4, "request_schema_version": 1, "result_schema_version": 1 if result else None}.items():
        numeric(row, key, value)

def check_summary(rows, run):
    q, result = run["request"], run["result"]
    project, settings = q["project"], q["project"]["settings"]
    need(len(rows) == 3, "Summary must have three criteria rows per run")
    criteria = project["evaluation"]["criteria"]
    frames = result["frames"] if result else []
    times = [f["time_s"] for f in frames]
    peaks = [max(f["temperature_c"]) for f in frames]
    differences = [max(f["temperature_c"])-min(f["temperature_c"]) for f in frames]
    rates = [None] + [max((a-b)/(times[i]-times[i-1])*60 for a, b in zip(frames[i]["temperature_c"], frames[i-1]["temperature_c"])) for i in range(1, len(frames))] if frames else []
    goal = project["evaluation"]["target"]
    target_time = None
    if result:
        need(goal["region"] == "whole_model" and goal["rule"] == "minimum_within_tolerance", "Oracle requires explicit whole-model minimum goal")
        target_time = next((t for t, f in zip(times, frames) if t <= settings["max_duration_s"] and abs(min(f["temperature_c"])-settings["target_c"]) <= settings["tolerance_c"]), None)
    for row, quantity, unit, limit_key, series in zip(rows, ("max_temperature", "temperature_difference", "heating_rate"), ("degC", "degC", "degC/min"), ("max_c", "max_delta_c", "max_rate_c_min"), (peaks, differences, rates)):
        c = next(c for c in criteria if c["quantity"] == quantity)
        need(row["row_kind"] == "criterion" and row["criterion_quantity"] == quantity and row["criterion_unit"] == unit, "Summary schema/units changed")
        for field in ("region", "interval", "equality", "source"):
            need(row["criterion_"+field] == c[field], f"Lost criterion {field}")
        need(c["region"] == "whole_model" and c["interval"] == "all", "Oracle fixture uses complete whole-model criteria")
        limit = settings[limit_key]
        numeric(row, "limit_value", limit)
        numeric(row, "peak_temperature_c", max(peaks) if peaks else None)
        numeric(row, "peak_difference_c", max(differences) if differences else None)
        numeric(row, "peak_heating_rate_c_min", max(x for x in rates if x is not None) if rates else None)
        numeric(row, "target_time_s", target_time)
        numeric(row, "target_observed_until_s", min(times[-1], settings["max_duration_s"]) if times else None)
        need(row["target_state"] == ("reached" if target_time is not None else "not_observed" if result else "undefined"), "Wrong goal state")
        if not result:
            for key in ("fact_value", "fact_time_s", "excess_value", "margin_value", "first_violation_s", "criterion_start_s", "criterion_end_s"):
                numeric(row, key, None)
            need(row["criterion_state"] == "unknown" and row["criteria_state"] == "incomplete", "Failed run became a positive check")
            numeric(row, "checked_samples", 0)
            numeric(row, "violated_samples", 0)
            continue
        numeric(row, "criterion_start_s", times[0])
        numeric(row, "criterion_end_s", times[-1])
        values = [(t, value) for t, value in zip(times, series) if value is not None]
        fact_time, fact = max(values, key=lambda pair: pair[1])
        violations = [t for t, value in values if value > limit or (value == limit and c["equality"] == "violation")]
        for key, value in {"fact_value": fact, "fact_time_s": fact_time, "excess_value": max(0, fact-limit), "margin_value": limit-fact, "first_violation_s": violations[0] if violations else None, "checked_samples": len(values), "violated_samples": len(violations)}.items():
            numeric(row, key, value)
        need(row["criterion_state"] == ("violated" if violations else "passed"), "Wrong criterion status")

def check_rows(rows, source, kind):
    expected_ids = {r["request"]["run_id"] for r in source["runs"]}
    need({r["run_id"] for r in rows} == expected_ids, "Runs lost or injected")
    for run in source["runs"]:
        selected = [r for r in rows if r["run_id"] == run["request"]["run_id"]]
        for row in selected:
            check_metadata(row, run, source["context"], kind)
        result = run["result"]
        if kind == "summary-v1":
            check_summary(selected, run)
        elif result is None:
            need(len(selected) == 1 and selected[0]["row_kind"] == "unavailable", "Missing incomplete-run marker")
            for key in EXTRA[kind]:
                if key in NUMERIC:
                    numeric(selected[0], key, None)
            need(selected[0]["reason"] == run["message"], "Failure text did not round-trip")
        elif kind == "field-v1":
            mesh, frames = result["mesh"], result["frames"]
            nr, nz = mesh["radial_cells"], mesh["axial_cells"]
            need(len(selected) == len(frames)*nr*nz, "Wrong field row count")
            for row, (f, r, z) in zip(selected, ((f, r, z) for f in range(len(frames)) for r in range(nr) for z in range(nz))):
                need(row["row_kind"] == "sample", "Field sample marker changed")
                for key, value in {"frame_index": f, "time_s": frames[f]["time_s"], "radial_cell_index": r, "axial_cell_index": z, "r_m": mesh["r_centers_m"][r], "z_m": mesh["z_centers_m"][z], "temperature_c": frames[f]["temperature_c"][r*nz+z]}.items():
                    numeric(row, key, value)
                need(float(row["temperature_c"]) == frames[f]["temperature_c"][r*nz+z], "Field number lost round-trip precision")
        else:
            points, origin = point_definitions(run)
            frames, mesh = result["frames"], result["mesh"]
            if not points:
                need(len(selected) == 1 and selected[0]["row_kind"] == "no_control_points", "Empty point list became invented points")
                continue
            need(len(selected) == len(points)*len(frames), "Wrong point row count")
            for index, point in enumerate(points):
                r = min(len(mesh["r_centers_m"])-1, bisect.bisect_right(mesh["r_faces_m"], point["r_m"])-1)
                z = min(len(mesh["z_centers_m"])-1, bisect.bisect_right(mesh["z_faces_m"], point["z_m"])-1)
                for f, frame in enumerate(frames):
                    row = selected[index*len(frames)+f]
                    need(row["point_name"] == point["name"] and row["point_definition_source"] == origin, "Point name/definition changed")
                    t = frame["temperature_c"][r*mesh["axial_cells"]+z]
                    rate = None if f == 0 else (t-frames[f-1]["temperature_c"][r*mesh["axial_cells"]+z])/(frame["time_s"]-frames[f-1]["time_s"])*60
                    for key, value in {"frame_index": f, "time_s": frame["time_s"], "r_requested_m": point["r_m"], "z_requested_m": point["z_m"], "radial_cell_index": r, "axial_cell_index": z, "r_cell_center_m": mesh["r_centers_m"][r], "z_cell_center_m": mesh["z_centers_m"][z], "temperature_c": t, "heating_rate_c_min": rate}.items():
                        numeric(row, key, value)

def audit_file(path, source, kind):
    raw = path.read_bytes()
    need(not raw.startswith(b"\xef\xbb\xbf") and raw.endswith(b"\r\n"), "Unexpected BOM or record terminator")
    raw.decode("utf-8", errors="strict")
    with path.open("r", encoding="utf-8", newline="") as stream:
        reader = csv.DictReader(stream, strict=True)
        need(reader.fieldnames == COMMON+EXTRA[kind], f"Unexpected CSV columns in {path.name}")
        rows = list(reader)
    need(rows, "Empty export")
    for row in rows:
        need(None not in row and all(value is not None for value in row.values()), "Column count changed")
        for key in row:
            if key not in NUMERIC and row[key].startswith("'"):
                row[key] = row[key][1:]
    for key in ("export_id", "exported_at_utc"):
        need(len({row[key] for row in rows}) == 1, "Mixed export contexts")
    check_rows(rows, source, kind)
    return {"rows": len(rows), "bytes": len(raw), "sha256": hashlib.sha256(raw).hexdigest()}

def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("--fixture-exe")
    parser.add_argument("--directory", required=True)
    args = parser.parse_args()
    root = Path(args.directory)
    root.mkdir(parents=True, exist_ok=True)
    if args.fixture_exe:
        subprocess.run([args.fixture_exe, "--fixtures", str(root)], check=True)
    sources = json.loads((root/"source.json").read_text(encoding="utf-8"))
    results = {}
    for name, source in sources.items():
        for run in source["runs"]:
            if run["result"]:
                need(hashlib.sha256(Path(run["result_file"]).read_bytes()).hexdigest() == run["result_sha256"], "Result digest mismatch")
        for kind in EXTRA:
            filename = name+"-"+kind+".csv"
            results[filename] = audit_file(root/filename, source, kind)
    (root/"audit.json").write_text(json.dumps(results, indent=2), encoding="utf-8")
    print(f"Independent Python csv reader: {len(results)} files passed; {sum(x['rows'] for x in results.values())} data rows")

if __name__ == "__main__":
    main()
