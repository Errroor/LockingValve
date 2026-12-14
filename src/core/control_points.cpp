// Находит контрольную точку на сетке и строит её температурный ряд. В треугольнике МКЭ использует
// значения трёх вершин, в старой модели берёт значение ячейки.

#include "lockingvalve/control_points.hpp"
#include "lockingvalve/solver.hpp"
#include <algorithm>
#include <cmath>
#include <cctype>
#include <set>
#include <stdexcept>
namespace lockingvalve {
using namespace std;

namespace {
void require(bool ok, const char *message) {
    if (!ok)
        throw invalid_argument(message);
}
void units(const Json &result) {
    require(result.at("units") == Json({{"coordinate", "m"}, {"time", "s"}, {"temperature", "degC"}}),
            "Неизвестные единицы результата");
}
size_t cells(const Json &j) {
    require(j.is_number_integer() && j > 0 && j <= 1000000, "Некорректный размер сетки");
    return j.get<size_t>();
}
vector<double> axis(const Json &json, size_t count) {
    require(json.is_array() && json.size() == count, "Некорректная ось сетки");
    vector<double> values;
    for (auto &value : json) {
        require(value.is_number(), "Отсутствует координата сетки");
        double coordinate = value;
        require(isfinite(coordinate) && (values.empty() || coordinate > values.back()),
                "Координаты сетки должны возрастать");
        values.push_back(coordinate);
    }
    return values;
}
size_t containing(const vector<double> &faces, double coordinate) {
    require(isfinite(coordinate) && coordinate >= faces.front() && coordinate <= faces.back(),
            "Точка находится вне расчетной области");
    return min(faces.size() - 2,
                    size_t(upper_bound(faces.begin(), faces.end(), coordinate) - faces.begin() - 1));
}
optional<double> sample(const Json &frame, size_t index) {
    if (!frame.contains("temperature_c") || !frame.at("temperature_c").is_array() ||
        index >= frame.at("temperature_c").size())
        return {};
    auto &value = frame.at("temperature_c")[index];
    if (value.is_null())
        return {};
    require(value.is_number() && isfinite(value.get<double>()), "Некорректная температура точки");
    return value.get<double>();
}
void keys(const Json &j, initializer_list<const char *> names) {
    require(j.is_object() && j.size() == names.size(),
            "Неизвестные или отсутствующие поля контрольных точек");
    for (auto name : names)
        require(j.contains(name), "Неизвестные или отсутствующие поля контрольных точек");
}

struct FemLocation {
    array<size_t, 3> nodes;
    array<double, 3> weights;
};
// Для интерполяции ищем треугольник, содержащий точку, и веса трёх вершин.
FemLocation fem_location(const Json &result, const ControlPoint &point) {
    require(isfinite(point.r_m) && isfinite(point.z_m), "Некорректная координата точки");
    const auto &mesh = result.at("mesh");
    const auto &points = mesh.at("nodes_m");
    for (const auto &triangle : mesh.at("triangles")) {
        auto ids = triangle.get<array<size_t, 3>>();
        const auto &a = points[ids[0]], &b = points[ids[1]], &c = points[ids[2]];
        double ar = a[0], az = a[1], br = b[0], bz = b[1], cr = c[0], cz = c[1];
        double det = (br - ar) * (cz - az) - (cr - ar) * (bz - az);
        double wb = ((point.r_m - ar) * (cz - az) - (cr - ar) * (point.z_m - az)) / det;
        double wc = ((br - ar) * (point.z_m - az) - (point.r_m - ar) * (bz - az)) / det, wa = 1 - wb - wc;
        if (wa >= -1e-10 && wb >= -1e-10 && wc >= -1e-10)
            return {ids, {wa, wb, wc}};
    }
    throw invalid_argument("Точка находится вне физической расчетной области");
}

optional<double> interpolate(const Json &frame, const FemLocation &location) {
    double value = 0;
    for (size_t i = 0; i < location.nodes.size(); ++i) {
        auto temperature = sample(frame, location.nodes[i]);
        if (!temperature)
            return {};
        value += location.weights[i] * *temperature;
    }
    return value;
}
} // Конец безымянного пространства имён.
// Для привязки к сетке выбираем вершину с наибольшим весом.
PointCell locate_point(const Json &result, const ControlPoint &point) {
    if (result.at("model") == fem_model) {
        units(result);
        auto location = fem_location(result, point);
        auto k = size_t(max_element(location.weights.begin(), location.weights.end()) -
                        location.weights.begin());
        size_t id = location.nodes[k], nz = result.at("mesh").at("axial_cells");
        const auto &p = result.at("mesh").at("nodes_m")[id];
        return {id / nz, id % nz, id, p[0], p[1]};
    }
    units(result);
    auto &mesh = result.at("mesh");
    size_t nr = cells(mesh.at("radial_cells")), nz = cells(mesh.at("axial_cells"));
    require(nr <= 1000000 / nz, "Слишком большая сетка");
    auto r = axis(mesh.at("r_faces_m"), nr + 1), z = axis(mesh.at("z_faces_m"), nz + 1),
         rc = axis(mesh.at("r_centers_m"), nr), zc = axis(mesh.at("z_centers_m"), nz);
    size_t ri = containing(r, point.r_m), zi = containing(z, point.z_m);
    require(rc[ri] > r[ri] && rc[ri] < r[ri + 1] && zc[zi] > z[zi] && zc[zi] < z[zi + 1],
            "Центр ячейки находится вне ее границ");
    return {ri, zi, ri * nz + zi, rc[ri], zc[zi]};
}
void validate_points(const Json &result, const vector<ControlPoint> &points) {
    require(points.size() <= 16, "Можно выбрать не более 16 точек");
    set<string> names;
    for (auto &point : points) {
        bool content = false;
        require(!point.name.empty() && point.name.size() <= 128,
                "Имя точки должно содержать от 1 до 128 байт UTF-8");
        for (unsigned char c : point.name) {
            require(c >= 32, "Имя точки содержит управляющий символ");
            content |= !isspace(c);
        }
        require(content && names.insert(point.name).second,
                "Имена точек должны быть непустыми и уникальными");
        locate_point(result, point);
    }
}
vector<ControlPoint> default_points(const Json &result) {
    if (result.at("model") == fem_model) {
        const auto &m = result.at("mesh");
        size_t nz = m.at("axial_cells"), nr = m.at("radial_cells"), z = m.at("probe_axial_index"), outer = 0;
        for (size_t r = 0; r < nr; ++r)
            if (m.at("active")[r * nz + z].get<bool>())
                outer = r;
        double ri = m.at("r_centers_m")[0], ro = m.at("r_centers_m")[outer], zm = m.at("z_centers_m")[z];
        return {{"Внутренняя", ri, zm}, {"Середина", (ri + ro) / 2, zm}, {"Наружная", ro, zm}};
    }
    units(result);
    auto &mesh = result.at("mesh");
    size_t nr = cells(mesh.at("radial_cells")), nz = cells(mesh.at("axial_cells"));
    auto r = axis(mesh.at("r_centers_m"), nr), z = axis(mesh.at("z_centers_m"), nz);
    vector<ControlPoint> points = {
        {"T1", r.front(), z[nz / 2]}, {"T2", r[nr / 2], z[nz / 2]}, {"T3", r.back(), z[nz / 2]}};
    validate_points(result, points);
    return points;
}
optional<double> point_temperature(const Json &result, size_t frame, const ControlPoint &point) {
    if (result.at("model") == fem_model) {
        const auto location = fem_location(result, point);
        return interpolate(result.at("frames").at(frame), location);
    }
    const auto cell = locate_point(result, point);
    return sample(result.at("frames").at(frame), cell.index);
}

vector<PointSample> point_series(const Json &result, const ControlPoint &point) {
    // Сетка и веса интерполяции одинаковы для всех сохранённых моментов времени.
    optional<FemLocation> location;
    size_t cell = 0;
    if (result.at("model") == fem_model) {
        units(result);
        location = fem_location(result, point);
    } else {
        cell = locate_point(result, point).index;
    }
    const auto &frames = result.at("frames");
    require(frames.is_array(), "Нет временного ряда");
    vector<PointSample> values;
    values.reserve(frames.size());
    double previous = -1;
    for (const auto &frame : frames) {
        require(frame.at("time_s").is_number(), "Отсутствует время");
        double time = frame.at("time_s");
        require(isfinite(time) && time >= 0 && time > previous, "Временной ряд должен возрастать");
        previous = time;
        values.push_back({time, location ? interpolate(frame, *location) : sample(frame, cell)});
    }
    return values;
}
Json encode_points(const Json &result, const vector<ControlPoint> &points) {
    validate_points(result, points);
    Json entries = Json::array();
    for (auto &point : points)
        entries.push_back({{"name", point.name}, {"r_m", point.r_m}, {"z_m", point.z_m}});
    return {{"format", "lockingvalve-control-points"},
            {"schema_version", 1},
            {"run_id", result.at("run_id")},
            {"input_revision", result.at("input_revision")},
            {"model", result.at("model")},
            {"method", result.at("model") == fem_model ? "p1-barycentric" : "containing-cell"},
            {"units", {{"coordinate", "m"}}},
            {"points", entries}};
}
vector<ControlPoint> decode_points(const Json &result, const Json &j) {
    keys(j, {"format", "schema_version", "run_id", "input_revision", "model", "method", "units", "points"});
    require(j.at("format") == "lockingvalve-control-points" && j.at("schema_version").is_number_integer() &&
                j.at("schema_version") == 1 && j.at("run_id") == result.at("run_id") &&
                j.at("input_revision") == result.at("input_revision") && j.at("model") == result.at("model"),
            "Контрольные точки не принадлежат выбранному запуску");
    require(j.at("method") == (result.at("model") == fem_model ? "p1-barycentric" : "containing-cell") &&
                j.at("units") == Json({{"coordinate", "m"}}),
            "Неизвестный метод или единицы точек");
    require(j.at("points").is_array() && j.at("points").size() <= 16, "Некорректный список точек");
    vector<ControlPoint> points;
    for (auto &point : j.at("points")) {
        keys(point, {"name", "r_m", "z_m"});
        require(point.at("name").is_string() && point.at("r_m").is_number() && point.at("z_m").is_number(),
                "Некорректные координаты или имя точки");
        points.push_back({point.at("name"), point.at("r_m"), point.at("z_m")});
    }
    validate_points(result, points);
    return points;
}
} // Конец пространства имён lockingvalve.
