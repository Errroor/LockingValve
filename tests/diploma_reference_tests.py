# Проверяет скрипт сравнения отклика передаточной функции с оцифрованными данными рисунка 16 из
# ВКР.

import importlib.util
import math
from pathlib import Path
import unittest

ROOT = Path(__file__).resolve().parents[1]
spec = importlib.util.spec_from_file_location("diploma_check", ROOT/"scripts"/"check-diploma-response.py")
check = importlib.util.module_from_spec(spec);spec.loader.exec_module(check)


class DiplomaReferenceTests(unittest.TestCase):
    # Сравнение с точным решением отделяет ошибку интегрирования от ошибки исходных данных.
    def test_rk4_against_exact_third_order_step(self):
        times = [0., 1., 2., 5.]
        actual = check.response(times, {"gain": 1., "a3": 1., "a2": 3., "a1": 3.}, .01)
        for time, value in zip(times, actual):
            self.assertAlmostEqual(value, 1-math.exp(-time)*(1+time+time*time/2), delta=1e-8)

    def test_invalid_time_axis_is_rejected(self):
        for times in ([-1], [2, 1], [float("nan")], [float("inf")]):
            with self.assertRaises(ValueError):
                check.response(times)

    def test_selected_source_retains_provenance_and_pixel_mapping(self):
        manifest, rows = check.load_reference(ROOT/"docs"/"verification"/"diploma-figure-16")
        self.assertEqual(manifest["source_figure"], 16);self.assertEqual(len(rows), 470)
        self.assertFalse(manifest["initial_zero_point_invented"]);self.assertFalse(manifest["physical_validation_checked"])
        self.assertEqual(float(rows[0]["pixel_x"]), 85);self.assertEqual(float(rows[-1]["pixel_x"]), 554)
        self.assertGreater(float(rows[0]["time_s"]), 0)

    def test_source_check_is_converged_and_does_not_claim_2d_validation(self):
        result, _, _ = check.analyze(ROOT/"docs"/"verification"/"diploma-figure-16")
        self.assertLess(result["max_step_refinement_difference"], 1e-8)
        self.assertFalse(result["physical_validation_checked"]);self.assertFalse(result["current_2d_solver_tested"])


if __name__ == "__main__":
    unittest.main()
