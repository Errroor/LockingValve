# Сопоставляет отклик передаточной функции из ВКР с точками, полученными по рисунку 16. Проверяет
# воспроизведение графика исходной работы.

"""Сверяет отклик передаточной функции из ВКР с оцифрованными данными рисунка 16."""
import argparse
import csv
import hashlib
import json
import math
from pathlib import Path

COEFFICIENTS = {"gain": 1.00191, "a3": 336723.78, "a2": 11243.07, "a1": 219.123}


def response(times, coefficients=COEFFICIENTS, max_step=.25):
    if not math.isfinite(max_step) or max_step <= 0 or any(not math.isfinite(t) or t < 0 for t in times) or any(b < a for a, b in zip(times, times[1:])):
        raise ValueError("Invalid integration time axis")
    if not all(math.isfinite(v) for v in coefficients.values()) or coefficients["a3"] <= 0:
        raise ValueError("Invalid transfer function coefficients")
    # Производные задают систему первого порядка для интегрирования методом Рунге — Кутты.
    def derivative(v):
        return (v[1], v[2], (coefficients["gain"]-v[0]-coefficients["a1"]*v[1]-coefficients["a2"]*v[2])/coefficients["a3"])
    def add(v, k, h):
        return [a+h*b for a, b in zip(v, k)]
    state, time, result = [0., 0., 0.], 0., []
    for target in times:
        while time < target:
            h = min(max_step, target-time)
            k1 = derivative(state);k2 = derivative(add(state, k1, h/2));k3 = derivative(add(state, k2, h/2));k4 = derivative(add(state, k3, h))
            state = [v+h*(a+2*b+2*c+d)/6 for v, a, b, c, d in zip(state, k1, k2, k3, k4)]
            if not all(math.isfinite(v) for v in state):
                raise ValueError("Non-finite integrated response")
            time = target if h == target-time else time+h
        result.append(state[0])
    return result


def load_reference(directory):
    manifest = json.loads((directory/"manifest.json").read_text(encoding="utf-8"))
    raw = (directory/"reference.csv").read_bytes()
    if hashlib.sha256(raw).hexdigest() != manifest["reference_csv_sha256"]:
        raise ValueError("Reference checksum mismatch")
    with (directory/"reference.csv").open(encoding="utf-8", newline="") as stream:
        rows = list(csv.DictReader(stream, strict=True))
    if len(rows) != manifest["points"] or manifest["physical_validation_checked"] is not False:
        raise ValueError("Invalid reference provenance")
    calibration = manifest["calibration"]
    for index, row in enumerate(rows):
        if row["source_kind"] != "digitized_simulation_plot" or int(row["point_index"]) != index:
            raise ValueError("Lost digitized provenance or row order")
        for key, value in row.items():
            if key != "source_kind" and not math.isfinite(float(value)):
                raise ValueError("Non-finite digitized value")
        time = (float(row["pixel_x"])-calibration["time_zero_x"])*calibration["seconds_per_pixel"]
        value = (calibration["response_zero_y"]-float(row["pixel_y_median"]))*calibration["response_units_per_pixel"]
        if abs(float(row["time_s"])-time) > 1e-10 or abs(float(row["response_degC_per_percent_stroke"])-value) > 1e-12:
            raise ValueError("Digitization calibration changed")
        if abs(float(row["reconstructed_temperature_c"])-(472+25*value)) > 1e-10:
            raise ValueError("Temperature reconstruction changed")
        if not float(row["response_lower"]) <= value <= float(row["response_upper"]):
            raise ValueError("Invalid raster reading envelope")
    return manifest, rows


def analyze(directory):
    manifest, rows = load_reference(directory)
    times = [float(row["time_s"]) for row in rows]
    predicted = response(times)
    refined = response(times, max_step=.125)
    differences = [abs(p-float(r["response_degC_per_percent_stroke"])) for p, r in zip(predicted, rows)]
    worst = max(range(len(rows)), key=differences.__getitem__)
    outside = [max(float(r["response_lower"])-p, p-float(r["response_upper"]), 0) for p, r in zip(predicted, rows)]
    result = {"format": "lockingvalve-diploma-source-check", "schema_version": 1,
              "source": "figure 16 selected by the owner vs transfer function in diploma section 3.4",
              "reference_sha256": manifest["reference_csv_sha256"], "coefficients": COEFFICIENTS,
              "ode": "a3*y''' + a2*y'' + a1*y' + y = gain for unit stroke step; zero initial state",
              "method": "RK4 with maximum step 0.25 s; checked again with 0.125 s",
              "sample_count": len(rows), "max_absolute_response_difference_degC_per_percent_stroke": differences[worst],
              "at_time_s": times[worst], "digitized_response": float(rows[worst]["response_degC_per_percent_stroke"]),
              "transfer_function_response": predicted[worst], "max_distance_outside_raster_envelope": max(outside),
              "max_step_refinement_difference": max(abs(a-b) for a, b in zip(predicted, refined)),
              "difference_percent_of_unit_response_scale": differences[worst]*100,
              "physical_validation_checked": False, "current_2d_solver_tested": False,
              "interpretation": "Consistency check of two descriptions in the diploma. No parameters were fitted. This is not a physical error estimate of the annular-wall solver."}
    return result, rows, predicted


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--directory", required=True)
    parser.add_argument("--plot", action="store_true")
    args = parser.parse_args()
    directory = Path(args.directory)
    result, rows, predicted = analyze(directory)
    (directory/"source-check.json").write_text(json.dumps(result, ensure_ascii=False, indent=2, allow_nan=False)+"\n", encoding="utf-8")
    if args.plot:
        from reportlab.graphics.shapes import Drawing, String, Line, Rect
        from reportlab.graphics.charts.lineplots import LinePlot
        from reportlab.graphics import renderSVG
        from reportlab.lib.colors import HexColor
        from reportlab.pdfbase import pdfmetrics
        from reportlab.pdfbase.ttfonts import TTFont
        font_path = Path(__file__).resolve().parents[1]/"assets"/"fonts"/"Manrope.ttf"
        pdfmetrics.registerFont(TTFont("Manrope", str(font_path)))
        times = [float(r["time_s"]) for r in rows];values = [float(r["response_degC_per_percent_stroke"]) for r in rows]
        drawing = Drawing(840, 570)
        drawing.add(Rect(0, 0, 840, 570, fillColor=HexColor("#ffffff"), strokeColor=None))
        def text(x, y, label, size=10, color="#344054"):
            drawing.add(String(x, y, label, fontName="Manrope", fontSize=size, fillColor=HexColor(color)))
        text(60, 540, "Проверка двух описаний объекта в дипломе", 18, "#101828")
        text(60, 518, "Рисунок 16 оцифрован без подгонки. Передаточная функция взята из §3.4.", 10)
        def chart(y, height, data, xmax, ymin, ymax, step, colors):
            plot = LinePlot();plot.x=65;plot.y=y;plot.width=720;plot.height=height;plot.data=data
            plot.xValueAxis.valueMin=0;plot.xValueAxis.valueMax=xmax;plot.xValueAxis.valueStep=xmax/4
            plot.yValueAxis.valueMin=ymin;plot.yValueAxis.valueMax=ymax;plot.yValueAxis.valueStep=step
            plot.yValueAxis.valueSteps=[round(ymin+i*step,9) for i in range(int((ymax-ymin)/step+1e-8)+1)]
            for axis in (plot.xValueAxis, plot.yValueAxis):
                axis.labels.fontName="Manrope";axis.labels.fontSize=9;axis.strokeColor=HexColor("#98a2b3")
                axis.visibleGrid=True;axis.gridStrokeColor=HexColor("#e4e7ec");axis.gridStrokeWidth=.5
            for i, color in enumerate(colors):
                plot.lines[i].strokeColor=HexColor(color);plot.lines[i].strokeWidth=1.3 if i<2 else .6
            drawing.add(plot)
        chart(265, 205, [list(zip(times, values)), list(zip(times, predicted)),
              list(zip(times, [float(r["response_lower"]) for r in rows])), list(zip(times, [float(r["response_upper"]) for r in rows]))], 5000, 0, 1.2, .2,
              ["#b42318", "#175cd3", "#98a2b3", "#98a2b3"])
        text(65, 485, "Отклик, °C / % ХРО");text(690, 235, "Время, с")
        for x, color, label in ((65,"#b42318","Рисунок 16"),(230,"#175cd3","Передаточная функция"),(500,"#98a2b3","Границы чтения растра")):
            drawing.add(Line(x,210,x+25,210,strokeColor=HexColor(color),strokeWidth=1.5));text(x+32,207,label)
        chart(65, 100, [[(t, abs(a-b)) for t, a, b in zip(times, values, predicted) if t<=1000]], 1000, 0, .32, .1, ["#344054"])
        text(65,180,"Абсолютная разность на раннем участке, °C / % ХРО");text(690,35,"Время, с")
        text(65,10,"Сопоставление источников диплома. Физическая точность 2D модели этим графиком не проверяется.",9)
        renderSVG.drawToFile(drawing, str(directory/"source-comparison.svg"))
    print(json.dumps(result, ensure_ascii=True, indent=2))


if __name__ == "__main__":
    main()
