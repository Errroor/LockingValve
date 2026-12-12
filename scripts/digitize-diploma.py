"""Digitize the selected figure 16 from the supplied diploma, preserving provenance."""
import argparse
import csv
import hashlib
from io import BytesIO
import json
from pathlib import Path
import statistics
from zipfile import ZipFile

from PIL import Image


def sha(data):
    return hashlib.sha256(data).hexdigest()


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--docx", required=True)
    parser.add_argument("--directory", required=True)
    args = parser.parse_args()
    source, output = Path(args.docx), Path(args.directory)
    if output.exists() and any(output.iterdir()):
        raise ValueError("Use a new or empty output directory; previous reference data is preserved")
    output.mkdir(parents=True, exist_ok=True)
    part = "word/media/image16.png"
    with ZipFile(source) as package:
        raw = package.read(part)
    image = Image.open(BytesIO(raw)).convert("RGB")
    if image.size != (725, 300):
        raise ValueError("Figure dimensions changed; visually recalibrate the original plot before digitizing")
    # Manually verified against the original image and labelled major ticks:
    # x=84 -> 0 s, x=671 -> 5000 s; y=254 -> 0, y=58 -> 1.2 degC/% stroke.
    x0, x1, y0, y1 = 84, 671, 254, 58
    seconds_per_pixel, units_per_pixel = 5000/(x1-x0), 1.2/(y0-y1)
    points = []
    for x in range(x0+1, x1):
        pixels = []
        for y in range(y1+1, y0):
            red, green, blue = image.getpixel((x, y))
            if red > 170 and red-green > 20 and red-blue > 20:
                pixels.append(y)
        if not pixels:
            continue
        median = statistics.median(pixels)
        value = (y0-median)*units_per_pixel
        # The envelope includes the whole coloured stroke and two extra vertical
        # pixels for anti-aliasing/calibration; it is not a statistical confidence interval.
        lower = (y0-max(pixels)-2)*units_per_pixel
        upper = (y0-min(pixels)+2)*units_per_pixel
        points.append({"figure": 16, "point_index": len(points), "pixel_x": x,
                       "pixel_y_min": min(pixels), "pixel_y_median": median, "pixel_y_max": max(pixels),
                       "time_s": (x-x0)*seconds_per_pixel, "time_reading_bound_s": 2*seconds_per_pixel,
                       "response_degC_per_percent_stroke": value, "response_lower": lower, "response_upper": upper,
                       "reconstructed_temperature_c": 472+25*value,
                       "reconstructed_temperature_lower_c": 472+25*lower,
                       "reconstructed_temperature_upper_c": 472+25*upper,
                       "source_kind": "digitized_simulation_plot"})
    if len(points) < 400 or points[0]["pixel_x"] != 85 or points[-1]["pixel_x"] != 554:
        raise ValueError("Unexpected line extent; the selected figure or extraction threshold must be reviewed")
    if any(b["pixel_x"] != a["pixel_x"]+1 for a, b in zip(points, points[1:])):
        raise ValueError("Missing plotted columns; do not interpolate silently")
    path = output/"reference.csv"
    with path.open("w", encoding="utf-8", newline="") as stream:
        writer = csv.DictWriter(stream, fieldnames=list(points[0]), lineterminator="\r\n")
        writer.writeheader();writer.writerows(points)
    manifest = {"format": "lockingvalve-digitized-reference", "schema_version": 1,
                "source_document": source.name, "source_document_sha256": sha(source.read_bytes()),
                "source_figure": 16, "image_part": part, "image_sha256": sha(raw), "image_size_px": list(image.size),
                "selection": "The owner selected figure 16 after confirming that the original numerical data was lost",
                "calibration": {"time_zero_x": x0, "time_5000_s_x": x1, "response_zero_y": y0, "response_1_2_y": y1,
                                "seconds_per_pixel": seconds_per_pixel, "response_units_per_pixel": units_per_pixel},
                "pixel_rule": {"red_min_exclusive": 170, "red_minus_green_min_exclusive": 20, "red_minus_blue_min_exclusive": 20,
                               "response_reading_envelope": "whole vertical coloured stroke plus 2 pixels on each side",
                               "time_reading_bound_pixels": 2},
                "points": len(points), "time_range_s": [points[0]["time_s"], points[-1]["time_s"]],
                "reference_csv_sha256": sha(path.read_bytes()), "origin_kind": "digitized_simulation_plot",
                "temperature_reconstruction": {"formula": "472 + 25 * response", "baseline_c": 472, "stroke_step_percent": 25,
                                               "source": "diploma section 3.3; inferred normalization of figure 16 in degC per percent stroke",
                                               "assumption": "Linear normalization about the identification operating point; not original measured samples"},
                "initial_zero_point_invented": False, "interpolated_columns": False,
                "statistical_confidence_interval": False, "physical_validation_checked": False,
                "limitations": ["No original numerical array", "SimInTech/TempSystem response of the control channel, not a measured 2D temperature field",
                                "Surface response is not the centre of an annular-wall cell", "Time/temperature reading bounds are raster estimates, not source-experiment uncertainty",
                                "No data is extrapolated to 5000 s or an exact t=0 sample"]}
    (output/"manifest.json").write_text(json.dumps(manifest, ensure_ascii=False, indent=2)+"\n", encoding="utf-8")
    print(f"Figure 16: {len(points)} digitized columns, {points[0]['time_s']:.3f}..{points[-1]['time_s']:.3f} s")


if __name__ == "__main__":
    main()
