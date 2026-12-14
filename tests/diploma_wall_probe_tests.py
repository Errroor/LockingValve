# Проверяет эксперимент сопоставления эквивалентной стенки с графиком ВКР, его входные данные и
# расчёт расхождений.

import copy
import importlib.util
import math
from pathlib import Path
import unittest

ROOT = Path(__file__).resolve().parents[1]
spec = importlib.util.spec_from_file_location("wall_probe", ROOT/"scripts"/"probe-diploma-wall.py")
probe = importlib.util.module_from_spec(spec);spec.loader.exec_module(probe)


class WallProbeTests(unittest.TestCase):
    def test_equivalent_geometry_matches_areas_and_distinguishes_measured_sizes(self):
        g = probe.equivalent_geometry()
        self.assertAlmostEqual(2*math.pi*g["inner_radius_m"]*g["length_m"], 1.931, places=12)
        self.assertAlmostEqual(2*math.pi*g["outer_radius_m"]*g["length_m"], 2., places=12)
        self.assertAlmostEqual(g["volume_m3"], .09296815, places=12)
        self.assertIn("not measured", g["interpretation"])
        for args in ((2., 1., .05), (1., 1., .05), (1., 2., 0.), (float("nan"), 2., .05)):
            with self.assertRaises(ValueError):
                probe.equivalent_geometry(*args)

    # За пределами временного ряда нельзя достоверно восстановить температуру интерполяцией.
    def test_interpolation_refuses_extrapolation_and_corrupted_axes(self):
        self.assertEqual(probe.interpolate([0., 2.], [10., 30.], .5), 15.)
        for times, values, at in (([0., 2.], [10., 30.], 3.), ([0., 0.], [10., 30.], 0.),
                                  ([0., 2.], [10., float("nan")], .5), ([0., 2.], [10.], 1.)):
            with self.assertRaises(ValueError):
                probe.interpolate(times, values, at)

    def test_error_uses_heating_range_instead_of_large_celsius_baseline(self):
        trace = {"times_s": [0., 1.], "inner_surface_rise_c": [0., 15.]}
        reference = [{"time_s": "1", "response_degC_per_percent_stroke": ".4", "response_lower": ".39",
                      "response_upper": ".41", "time_reading_bound_s": "0"}]
        report, rows = probe.metrics(trace, reference)
        self.assertEqual(report["max_absolute_difference_c"], 5.)
        self.assertEqual(report["max_error_percent_of_25_c_step"], 20.)
        self.assertFalse(report["observed_5_percent_metric_passed"])
        self.assertEqual(rows[0]["reference_reconstructed_temperature_c"], 482.)
        self.assertAlmostEqual(report["minimum_separation_percent_with_raster_bounds"], 19.)

    def test_baseline_subtraction_and_face_temperature_match_two_equal_resistances(self):
        mesh = {"radial_cells": 1, "axial_cells": 2, "r_faces_m": [1., 2.], "z_faces_m": [0., .5, 1.], "r_centers_m": [1.5]}
        baseline = {"mesh": mesh, "units": {"temperature": "degC"}, "steps": 1, "stability_step_s": 1.,
                    "frames": [{"time_s": 0., "temperature_c": [472., 472.]}, {"time_s": 1., "temperature_c": [470., 470.]}]}
        step = copy.deepcopy(baseline);step["frames"][1]["temperature_c"] = [480., 480.]
        project = {"material": {"conductivity_w_m_k": 1.}, "modes": [{"boundaries": [{"region": "inner_wall", "transfer_w_m2_k": 2.}]}]}
        trace = probe.incremental_observables(baseline, step, project)
        self.assertEqual(trace["volume_average_rise_c"][-1], 10.)
        # При равных сопротивлениях половины ячейки и плёнки берём среднее приростов температуры ячейки (10) и среды (25).
        self.assertEqual(trace["inner_surface_rise_c"][-1], 17.5)
        damaged = copy.deepcopy(step);damaged["frames"][1]["time_s"] = 2.
        with self.assertRaises(ValueError):
            probe.incremental_observables(baseline, damaged, project)


if __name__ == "__main__":
    unittest.main()
