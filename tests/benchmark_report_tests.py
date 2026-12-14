# Проверяет, как из повторных измерений строится отчёт о производительности и как обрабатываются
# неполные или противоречивые данные.

import copy
import importlib.util
from pathlib import Path
import unittest

spec = importlib.util.spec_from_file_location("benchmark", Path(__file__).resolve().parents[1]/"scripts"/"benchmark-solvers.py")
benchmark = importlib.util.module_from_spec(spec)
spec.loader.exec_module(benchmark)


class BenchmarkReportTests(unittest.TestCase):
    @staticmethod
    def samples():
        result = []
        for name, _ in benchmark.BACKENDS:
            result.append({"backend": name, "cycle": 1, "phase": "warmup", "compute_s": 10000, "process_wall_s": 10000})
            for cycle, value in enumerate((1, 3, 100) if name == "sequential" else (2, 4, 6), 1):
                result.append({"backend": name, "cycle": cycle, "phase": "measured", "compute_s": value, "process_wall_s": value*2})
        return result

    # Ускорение вычисляется по медианам времени после исключения прогревочного запуска.
    def test_ratio_of_medians_excludes_warmup_and_preserves_range(self):
        report = benchmark.summarize(self.samples())
        self.assertEqual(report["sequential"]["compute_s"], {"count": 3, "median": 3, "min": 1, "max": 100, "speedup_ratio_of_medians": 1})
        self.assertEqual(report["mpi-4"]["compute_s"]["speedup_ratio_of_medians"], .75)

    def test_incomplete_or_duplicated_cycles_are_rejected(self):
        rows = self.samples()
        for invalid in (rows[:-1], rows+[rows[1]], [r for r in rows if r["cycle"] != 3]):
            with self.assertRaises(ValueError):
                benchmark.summarize(invalid)

    def test_invalid_measured_times_are_rejected(self):
        for value in (0, -1, float("inf"), float("nan")):
            rows = self.samples();rows[-1]["compute_s"] = value
            with self.assertRaises(ValueError):
                benchmark.summarize(rows)

    @staticmethod
    def inputs():
        request = {"run_id": "seq", "input_revision": "first", "project": {"id": "same"}, "mesh": {"nr": 2}}
        result = {"model": "same", "mesh": {"nr": 2}, "units": {"temperature": "degC"}, "steps": 2, "stability_step_s": 1,
                  "frames": [{"time_s": 0, "temperature_c": [25., 25.]}, {"time_s": 1, "temperature_c": [26., 27.]}]}
        return request, result

    def test_all_saved_temperatures_are_compared_and_run_identity_may_differ(self):
        request, result = self.inputs();mpi_request = copy.deepcopy(request);mpi_request["run_id"] = "mpi";mpi_request["input_revision"] = "second"
        mpi = copy.deepcopy(result);mpi["frames"][1]["temperature_c"][1] += .007
        self.assertAlmostEqual(benchmark.compare(request, result, mpi_request, mpi), .007)

    def test_incomparable_input_and_result_are_rejected(self):
        request, result = self.inputs()
        changed = copy.deepcopy(request);changed["mesh"]["nr"] = 3
        with self.assertRaises(ValueError):
            benchmark.compare(request, result, changed, result)
        for mutation in (lambda r: r["frames"][1].update(time_s=2), lambda r: r["units"].update(temperature="K"),
                         lambda r: r["frames"][1].update(temperature_c=[25]), lambda r: r["frames"][1].update(temperature_c=[25, float("nan")])):
            changed = copy.deepcopy(result);mutation(changed)
            with self.assertRaises(ValueError):
                benchmark.compare(request, result, request, changed)


if __name__ == "__main__":
    unittest.main()
