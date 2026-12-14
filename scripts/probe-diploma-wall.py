# Проверяет, насколько выбранная модель эквивалентной стенки воспроизводит график из ВКР. Это
# проверка гипотезы о геометрии и заданных условиях прогрева.

"""Сопоставляет расчёт для выбранной эквивалентной стенки с графиком на рисунке 16 из ВКР."""
import argparse
import bisect
import copy
import csv
import hashlib
import json
import math
import os
from pathlib import Path
import subprocess
import uuid

ROOT = Path(__file__).resolve().parents[1]


def require(ok, reason):
    if not ok:
        raise ValueError(reason)


def digest(path):
    return hashlib.sha256(path.read_bytes()).hexdigest()


def save(path, value):
    temp = path.with_suffix(path.suffix+".tmp")
    temp.write_text(json.dumps(value, ensure_ascii=False, indent=2, allow_nan=False)+"\n", encoding="utf-8")
    os.replace(temp, path)


# Подбираем размеры кольцевой стенки по площадям её поверхностей и толщине.
def equivalent_geometry(inner_area=1.931, outer_area=2., thickness=.0473):
    require(all(math.isfinite(v) and v > 0 for v in (inner_area, outer_area, thickness)) and outer_area > inner_area,
            "Equivalent cylinder requires positive areas/thickness and outer area greater than inner area")
    inner = inner_area*thickness/(outer_area-inner_area)
    length = (outer_area-inner_area)/(2*math.pi*thickness)
    outer = inner+thickness
    volume = math.pi*(outer-inner)*(outer+inner)*length
    return {"inner_radius_m": inner, "outer_radius_m": outer, "length_m": length,
            "wall_thickness_m": thickness, "inner_area_m2": inner_area, "outer_area_m2": outer_area,
            "volume_m3": volume, "diploma_volume_m3": .093, "volume_difference_percent": 100*(volume-.093)/.093,
            "interpretation": "Equivalent cylinder constrained by areas and thickness; not measured valve radii"}


def proposal(geometry):
    project = json.loads((ROOT/"examples/diploma-input-draft.json").read_text(encoding="utf-8"))
    project.update(project_id="diploma-equivalent-wall-h1", name="ВКР: эквивалентная стенка, пробная гипотеза H1",
                   template={"id": "diploma-equivalent-wall-hypothesis", "version": 1}, initial_temperature_c=472)
    project["geometry"].update(inner_radius_mm=geometry["inner_radius_m"]*1000,
                               outer_radius_mm=geometry["outer_radius_m"]*1000, length_mm=geometry["length_m"]*1000)
    project["settings"]["source"] += " Гипотеза H1: 25 % ХРО заменены мгновенным скачком температуры пара на 25 C; это не исходный сигнал ВКР."
    template = project["modes"][0]
    project["modes"] = []
    for name, steam in (("baseline", 472.), ("step", 497.)):
        mode = copy.deepcopy(template)
        mode.update(id="hypothesis-"+name, name="H1: "+name, start_c=steam, end_c=steam, ramp_s=1.)
        for boundary in mode["boundaries"]:
            if boundary["region"] in ("z_min", "z_max"):
                boundary.update(type="insulated", source="Гипотеза H1: теплоизоляция торцов, в ВКР не задана")
            elif boundary["region"] == "inner_wall":
                boundary["points"] = [{"time_s": 0., "temperature_c": steam}]
                boundary["source"] = "ВКР h=8000; гипотеза H1 о постоянной температуре пара 472/497 C"
        project["modes"].append(mode)
    return project


def interpolate(times, values, at):
    require(len(times) == len(values) and len(times) >= 2, "Incomplete interpolation data")
    require(all(math.isfinite(t) for t in times) and all(math.isfinite(v) for v in values)
            and all(b > a for a, b in zip(times, times[1:])), "Invalid interpolation axis or values")
    require(math.isfinite(at) and times[0] <= at <= times[-1], "Reference is outside saved model times; no extrapolation")
    index = bisect.bisect_left(times, at)
    if index < len(times) and times[index] == at:
        return values[index]
    a, b = index-1, index
    return values[a]+(values[b]-values[a])*(at-times[a])/(times[b]-times[a])


def incremental_observables(baseline, step, project):
    for key in ("mesh", "units", "steps", "stability_step_s"):
        require(baseline[key] == step[key], "Baseline and step differ in "+key)
    mesh = baseline["mesh"]
    nr, nz = mesh["radial_cells"], mesh["axial_cells"]
    faces, zfaces = mesh["r_faces_m"], mesh["z_faces_m"]
    volumes = [math.pi*(faces[r+1]-faces[r])*(faces[r+1]+faces[r])*(zfaces[z+1]-zfaces[z]) for r in range(nr) for z in range(nz)]
    k = project["material"]["conductivity_w_m_k"]
    h = next(b for b in project["modes"][0]["boundaries"] if b["region"] == "inner_wall")["transfer_w_m2_k"]
    film, half_cell = 1/h, (mesh["r_centers_m"][0]-faces[0])/k
    require(len(baseline["frames"]) == len(step["frames"]), "Different baseline/step frame counts")
    times, surface, average = [], [], []
    for before, after in zip(baseline["frames"], step["frames"]):
        require(before["time_s"] == after["time_s"], "Different baseline/step time axes")
        a, b = before["temperature_c"], after["temperature_c"]
        require(len(a) == len(b) == nr*nz, "Incomplete baseline/step field")
        delta = [y-x for x, y in zip(a, b)]
        require(all(math.isfinite(v) for v in delta), "Non-finite perturbation")
        cell_mean = math.fsum(delta[:nz])/nz
        surface.append((cell_mean*film+25*half_cell)/(film+half_cell))
        average.append(math.fsum(t*v for t, v in zip(delta, volumes))/math.fsum(volumes))
        times.append(before["time_s"])
    require(all(b > a for a, b in zip(times, times[1:])), "Model time axis must increase")
    return {"times_s": times, "inner_surface_rise_c": surface, "volume_average_rise_c": average}


def exact_steady_surface(geometry, k=45., inner_h=8000., outer_h=2.):
    resistance_inner = 1/(inner_h*geometry["inner_area_m2"])
    resistance_wall = math.log(geometry["outer_radius_m"]/geometry["inner_radius_m"])/(2*math.pi*k*geometry["length_m"])
    resistance_outer = 1/(outer_h*geometry["outer_area_m2"])
    heat_w = 25/(resistance_inner+resistance_wall+resistance_outer)
    return 25-heat_w*resistance_inner


def metrics(trace, reference):
    times, values = trace["times_s"], trace["inner_surface_rise_c"]
    errors, conservative, details = [], [], []
    for row in reference:
        t = float(row["time_s"]);actual = interpolate(times, values, t)
        expected = 25*float(row["response_degC_per_percent_stroke"])
        error = abs(actual-expected)
        low, high = 25*float(row["response_lower"]), 25*float(row["response_upper"])
        dt = float(row["time_reading_bound_s"])
        left, right = max(times[0], t-dt), min(times[-1], t+dt)
        candidates = [interpolate(times, values, left), interpolate(times, values, right)]
        candidates += [v for s, v in zip(times, values) if left <= s <= right]
        bound = max(min(candidates)-high, low-max(candidates), 0.)
        errors.append(error);conservative.append(bound)
        details.append({"time_s": t, "reference_rise_c": expected, "model_inner_surface_rise_c": actual,
                        "reference_reconstructed_temperature_c": 472+expected,
                        "model_reconstructed_temperature_c": 472+actual, "absolute_difference_c": error,
                        "minimum_separation_with_raster_time_and_value_bounds_c": bound})
    require(bool(details), "Empty reference")
    worst = max(range(len(errors)), key=errors.__getitem__)
    return {"max_absolute_difference_c": max(errors), "at_time_s": details[worst]["time_s"],
            "max_error_percent_of_25_c_step": max(errors)/25*100,
            "rms_error_percent_of_25_c_step": math.sqrt(math.fsum(e*e for e in errors)/len(errors))/25*100,
            "minimum_separation_percent_with_raster_bounds": max(conservative)/25*100,
            "observed_5_percent_metric_passed": max(errors) <= 1.25}, details


def draw_comparison(folder):
    from reportlab.graphics.shapes import Drawing, String, Line, Rect
    from reportlab.graphics.charts.lineplots import LinePlot
    from reportlab.graphics import renderSVG
    from reportlab.lib.colors import HexColor
    from reportlab.pdfbase import pdfmetrics
    from reportlab.pdfbase.ttfonts import TTFont
    pdfmetrics.registerFont(TTFont("Manrope", str(ROOT/"assets/fonts/Manrope.ttf")))
    data = json.loads((folder/"r128-comparison.json").read_text(encoding="utf-8"))
    points = data["points"];summary = data["metrics"]
    drawing = Drawing(850, 490);drawing.add(Rect(0, 0, 850, 490, fillColor=HexColor("#ffffff"), strokeColor=None))
    def text(x, y, value, size=10):
        drawing.add(String(x, y, value, fontName="Manrope", fontSize=size, fillColor=HexColor("#344054")))
    text(60, 455, "Пробная гипотеза H1 и рисунок 16", 20)
    text(60, 430, "25 % хода клапана заменены скачком температуры пара на 25 °C. Параметры не подгонялись.")
    text(60, 406, f"Максимальная разность: {summary['max_absolute_difference_c']:.3f} °C, или {summary['max_error_percent_of_25_c_step']:.2f} % диапазона 25 °C.", 11)
    plot = LinePlot();plot.x=70;plot.y=115;plot.width=720;plot.height=245
    plot.data = [[(p["time_s"],p[key]) for p in points] for key in ("reference_rise_c","model_inner_surface_rise_c")]
    plot.xValueAxis.valueMin=0;plot.xValueAxis.valueMax=4005;plot.xValueAxis.valueSteps=[0,1000,2000,3000,4000]
    plot.yValueAxis.valueMin=0;plot.yValueAxis.valueMax=30;plot.yValueAxis.valueSteps=[0,5,10,15,20,25,30]
    for axis in (plot.xValueAxis, plot.yValueAxis):
        axis.labels.fontName="Manrope";axis.labels.fontSize=10;axis.visibleGrid=True
        axis.gridStrokeColor=HexColor("#e4e7ec");axis.gridStrokeWidth=.5;axis.strokeColor=HexColor("#98a2b3")
    for index, color in enumerate(("#b42318","#175cd3")):
        plot.lines[index].strokeColor=HexColor(color);plot.lines[index].strokeWidth=1.5
    drawing.add(plot);text(70, 375, "Прирост внутренней поверхностной температуры, °C");text(700, 80, "Время, с")
    for x, color, label in ((70,"#b42318","Рисунок 16: 25·y"),(360,"#175cd3","H1: поверхность стенки, сетка 128×4")):
        drawing.add(Line(x,60,x+25,60,strokeColor=HexColor(color),strokeWidth=1.5));text(x+32,57,label)
    text(70,25,"Результат отвергает эту совокупность допущений. Проверка физической точности 5 % не пройдена.",9)
    renderSVG.drawToFile(drawing, str(folder/"comparison.svg"))


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--build", required=True);parser.add_argument("--directory", required=True)
    parser.add_argument("--mpiexec");parser.add_argument("--timeout", type=float, default=180.)
    parser.add_argument("--plot", action="store_true", help="Write an SVG with the bundled ReportLab runtime")
    args = parser.parse_args();folder = Path(args.directory).resolve();build = Path(args.build).resolve()
    require(not folder.exists() or not any(folder.iterdir()), "Use a new or empty probe directory")
    folder.mkdir(parents=True, exist_ok=True)
    suffix = ".exe" if os.name == "nt" else ""
    worker, driver = build/("lockingvalve_solver"+suffix), build/("benchmark_driver"+suffix)
    geometry = equivalent_geometry();project = proposal(geometry)
    save(folder/"project-hypothesis.json", project)
    reference_path = ROOT/"docs/verification/diploma-figure-16/reference.csv"
    manifest = json.loads(reference_path.with_name("manifest.json").read_text(encoding="utf-8"))
    require(digest(reference_path) == manifest["reference_csv_sha256"], "Reference checksum mismatch")
    with reference_path.open(encoding="utf-8", newline="") as stream:
        reference = list(csv.DictReader(stream, strict=True))
    report = {"format": "lockingvalve-diploma-wall-probe", "schema_version": 1,
              "experiment_kind": "exploratory surrogate comparison; no parameter fitting",
              "source_revision": subprocess.check_output(["git", "rev-parse", "HEAD"], cwd=ROOT, text=True).strip(),
              "script_sha256": digest(Path(__file__)), "geometry": geometry,
              "hypotheses": ["Equivalent cylinder matches the supplied areas and wall thickness, not real valve radii",
                             "Axial end faces are insulated; response is uniform in z",
                             "25 percent valve stroke is replaced by an instantaneous 25 degC steam-temperature step",
                             "The initial field is uniform 472 degC; subtracting an unforced baseline removes shared cooling drift",
                             "The observable is the reconstructed inner face temperature, not the first cell-centre temperature"],
              "hypotheses_approved_as_physical_specification": False, "physical_validation_checked": False,
              "reference_sha256": digest(reference_path), "reference_kind": manifest["origin_kind"],
              "metric": "maximum absolute difference of temperature rises divided by 25 degC over all digitized times",
              "target_percent": 5., "target_absolute_c": 1.25,
              "interpolation": "Linear interpolation of model samples every 5 s to original reference times; no extrapolation",
              "numerical_checks": "32/64/128 radial cells, 4 axial cells; final grid also repeated with half stability step",
              "grids": [], "status": "running", "binary_sha256": {p.name: digest(p) for p in (worker, driver)}}
    save(folder/"report.json", report)
    results = {}
    def execute(nr, mode_index, label, max_step=1., processes=0):
        mode = project["modes"][mode_index]
        request = {"format": "lockingvalve-solver-request", "schema_version": 1, "model": "annular-wall-fvm-v1",
                   "project": project, "mode_id": mode["id"], "run_id": str(uuid.uuid4()), "input_revision": "diploma-h1-v1",
                   "mesh": {"radial_cells": nr, "axial_cells": 4},
                   "time": {"duration_s": 4005., "max_step_s": max_step, "output_interval_s": 5.}}
        request_path, result_path = folder/(label+"-request.json"), folder/(label+"-result.json")
        save(request_path, request)
        command = [str(worker)]
        if processes:
            launcher, mpi = Path(args.mpiexec).resolve(), build/("lockingvalve_mpi"+suffix)
            command = [str(build/("lockingvalve_mpi_host"+suffix)), str(launcher), str(mpi), str(processes)] if os.name == "nt" else [str(launcher), "-n", str(processes), str(mpi)]
            binaries = (launcher, mpi, build/("lockingvalve_mpi_host"+suffix)) if os.name == "nt" else (launcher, mpi)
            report["binary_sha256"].update({p.name: digest(p) for p in binaries})
        command += [str(request_path), str(result_path), str(folder/(label+"-cancel.flag"))]
        print(label, flush=True)
        with (folder/(label+"-stdout.log")).open("wb") as out, (folder/(label+"-stderr.log")).open("wb") as err:
            subprocess.run(command, stdout=out, stderr=err, timeout=args.timeout, check=True)
        subprocess.run([str(driver), "validate", str(request_path), str(result_path), str(processes)], stdout=subprocess.DEVNULL, check=True)
        result = json.loads(result_path.read_text(encoding="utf-8"))
        report.setdefault("runs", []).append({"label": label, "request_file": str(request_path), "result_file": str(result_path),
                                            "request_sha256": digest(request_path), "result_sha256": digest(result_path),
                                            "compute_s": result["compute_s"], "steps": result["steps"], "command": command})
        save(folder/"report.json", report)
        return result
    try:
        for nr in (32, 64, 128):
            baseline = execute(nr, 0, f"r{nr}-baseline");step = execute(nr, 1, f"r{nr}-step")
            trace = incremental_observables(baseline, step, project);comparison, detail = metrics(trace, reference)
            exact = exact_steady_surface(geometry)
            report["grids"].append({"radial_cells": nr, "axial_cells": 4, "stability_step_s": step["stability_step_s"],
                                    **comparison, "steady_inner_surface_rise_exact_c": exact,
                                    "last_inner_surface_rise_c": trace["inner_surface_rise_c"][-1],
                                    "steady_surface_error_c": abs(trace["inner_surface_rise_c"][-1]-exact)})
            save(folder/f"r{nr}-comparison.json", {"metrics": comparison, "points": detail, "trace": trace})
            results[nr] = (baseline, step, trace)
        coarse_difference = max(abs(a-b) for a, b in zip(results[32][2]["inner_surface_rise_c"], results[64][2]["inner_surface_rise_c"]))
        fine_difference = max(abs(a-b) for a, b in zip(results[64][2]["inner_surface_rise_c"], results[128][2]["inner_surface_rise_c"]))
        # При t = 0 сопротивление половины ячейки даёт скачок восстановленной температуры, зависящий от сетки.
        # Отдельно приводим сохранённые значения при t ≥ 5 с, поскольку эталонный ряд начинается примерно с 8,5 с.
        report["spatial_refinement"] = {"max_change_32_to_64_c": coarse_difference, "max_change_64_to_128_c": fine_difference,
            "max_change_64_to_128_for_saved_t_ge_5_c": max(abs(a-b) for a, b in zip(results[64][2]["inner_surface_rise_c"][1:], results[128][2]["inner_surface_rise_c"][1:]))}
        half_step = results[128][1]["stability_step_s"]/2
        refined_base = execute(128, 0, "r128-halfstep-baseline", half_step);refined_step = execute(128, 1, "r128-halfstep-step", half_step)
        refined_trace = incremental_observables(refined_base, refined_step, project)
        report["temporal_refinement"] = {"max_step_s": half_step,
            "max_change_c": max(abs(a-b) for a, b in zip(results[128][2]["inner_surface_rise_c"], refined_trace["inner_surface_rise_c"]))}
        if args.mpiexec:
            report["mpi_equivalence"] = []
            for processes in (1, 2, 4):
                mpi = execute(128, 1, f"r128-mpi{processes}", processes=processes)
                seq = results[128][1]
                for key in ("mesh", "units", "steps", "stability_step_s"):
                    require(seq[key] == mpi[key], "Incomparable MPI "+key)
                require(len(seq["frames"]) == len(mpi["frames"]), "Different MPI frame count")
                error = 0.
                for a, b in zip(seq["frames"], mpi["frames"]):
                    require(a["time_s"] == b["time_s"] and len(a["temperature_c"]) == len(b["temperature_c"]), "Different MPI saved field")
                    error = max(error, max(abs(x-y) for x, y in zip(a["temperature_c"], b["temperature_c"])))
                report["mpi_equivalence"].append({"processes": processes, "max_temperature_difference_c": error, "technical_limit_passed": error <= .01})
        report["status"] = "completed_exploratory_comparison"
        report["interpretation"] = "The declared H1 hypothesis has been tested; its discrepancy does not by itself identify the missing steam/valve dynamics or establish physical validation."
        save(folder/"report.json", report)
        if args.plot:
            draw_comparison(folder)
        print(json.dumps(report["grids"], indent=2), flush=True)
    except Exception as error:
        report["status"] = "failed";report["error"] = str(error);save(folder/"report.json", report);raise


if __name__ == "__main__":
    main()
