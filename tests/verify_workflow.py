# Запускает сквозные тесты интерфейса и независимо проверяет созданные ими файлы CSV.

"""Выполняем пользовательский сценарий в Qt и независимо проверяем файлы CSV средствами Python."""
import argparse
import hashlib
import json
from pathlib import Path
import subprocess

from verify_csv import EXTRA, audit_file, need

CASES = {
    "complete": ("completed", ["completed"]*3, 3),
    "solver-error": ("partial", ["failed", "completed", "completed"], 2),
    "no-candidates": ("completed", ["completed"]*3, 0),
    "cancel-running": ("cancelled", ["cancelled"]*3, 0),
    "cancel-partial": ("partial", ["completed", "cancelled", "cancelled"], 1),
    "first-run": ("completed", ["completed"]*3, 3),
}


# Путь к исполняемому файлу и каталог результатов передаются при запуске теста.
def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("--workflow-exe", required=True)
    parser.add_argument("--directory", required=True)
    args = parser.parse_args()
    root = Path(args.directory).resolve()
    root.mkdir(parents=True, exist_ok=True)
    # Каждый запуск очищает свои прежние файлы, чтобы при повторе не появлялся запрос на перезапись.
    for case in CASES:
        for kind in EXTRA:
            (root/f"{case}-{kind}.csv").unlink(missing_ok=True)
    first_run = Path(__file__).resolve().parents[1]/"examples"/"first-run-project.json"
    diploma = first_run.parent/"diploma-input-draft.json"
    subprocess.run([args.workflow_exe, "--directory", str(root), "--first-run-project", str(first_run), "--diploma-project", str(diploma), "-o", str(root/"qt-results.txt")+",txt"], check=True)
    sources = json.loads((root/"workflow-source.json").read_text(encoding="utf-8"))
    need(set(sources) == set(CASES), "Missing workflow scenario evidence")
    audits = {}
    for name, source in sources.items():
        state, states, candidates = CASES[name]
        context, runs, ranking, manifest = (source[k] for k in ("context", "runs", "ranking", "batch_manifest"))
        need(context["batch_state"] == state and context["batch_complete"] == (state == "completed"), "Wrong batch export state")
        need([r["state"] for r in runs] == states, "Unexpected per-mode states")
        need(manifest["batch_id"] == context["batch_id"] and manifest["state"] == state, "CSV lost batch origin")
        need(manifest["complete"] == context["batch_complete"], "Wrong manifest completeness")
        need(ranking["state"] == ("ranked" if candidates else "no_candidates"), "Wrong ranking outcome")
        need(sum(r["candidate"] for r in ranking["rows"]) == candidates, "Wrong admissible mode count")
        need(ranking["engineer_confirmed"] is False and ranking["physical_validation_checked"] is False, "Unrequested confirmation or validation")
        need(ranking["batch_id"] == context["batch_id"], "Ranking is from another batch")
        need({r["run_id"] for r in ranking["rows"]} == {r["request"]["run_id"] for r in runs}, "Ranking lost run identities")
        for run, saved in zip(runs, manifest["runs"]):
            request = run["request"]
            need(json.loads(Path(run["snapshot_file"]).read_text(encoding="utf-8")) == request, "Input snapshot changed")
            need(saved["run_id"] == request["run_id"] and saved["mode_id"] == request["mode_id"] and saved["input_revision"] == request["input_revision"], "Manifest identity mismatch")
            need(saved["state"] == run["state"] and saved["complete"] == (run["result"] is not None), "Manifest state mismatch")
            row = next(r for r in ranking["rows"] if r["run_id"] == request["run_id"])
            need(row["source_state"] == run["state"], "Ranking used a different source state")
            if run["journal"] is not None:
                journal = run["journal"]
                need(journal["run_id"] == request["run_id"] and journal["state"] == run["state"], "Job journal mismatch")
                need(journal["complete"] == (run["result"] is not None), "Job journal completeness mismatch")
                if name == "solver-error" and run["state"] == "failed":
                    need(journal["error_code"] == "TEST_FAILURE", "Error was not propagated from the process")
                if name == "cancel-running" and journal["events"]:
                    need(any(e["state"] == "cancelling" for e in journal["events"]), "Cancellation skipped the stop request")
            result = run["result"]
            if result is None:
                need(not row["candidate"] and row["target_time_s"] is None, "Incomplete run became a candidate")
                continue
            raw = Path(run["result_file"]).read_bytes()
            need(hashlib.sha256(raw).hexdigest() == run["result_sha256"] and json.loads(raw) == result, "Saved result changed")
            # Начальная температура равна 25 °C. В тесте цель достигнута при t = 0.
            # При пределе 24 °C проверка должна отклонить режим, хотя решатель завершает работу успешно.
            need(all(t == 25 for t in result["frames"][0]["temperature_c"]), "Initial field changed")
            if name == "first-run":
                need(row["target_time_s"] is not None and row["target_time_s"] > 0, "Tutorial goal must be reached after heating")
                need(request["project"] == json.loads(first_run.read_text(encoding="utf-8")), "Tutorial used a different project")
            else:
                need(row["target_time_s"] == 0, "Goal at the initial frame was lost")
            need(row["candidate"] == (name != "no-candidates"), "Criterion rejection confused with solver failure")
        for kind in EXTRA:
            filename = f"{name}-{kind}.csv"
            audits[filename] = audit_file(root/filename, source, kind)
    (root/"audit.json").write_text(json.dumps(audits, indent=2), encoding="utf-8")
    print(f"Model-to-CSV workflow: {len(CASES)} scenarios, {len(audits)} files, {sum(a['rows'] for a in audits.values())} rows independently verified")


if __name__ == "__main__":
    main()
