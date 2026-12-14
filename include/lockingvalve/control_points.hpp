// Контрольные точки, их положение на сетке и изменение температуры во времени.

#pragma once
#include "project.hpp"

namespace lockingvalve {
    using namespace std;

    // Координаты контрольной точки.
    struct ControlPoint {
        string name;     // Название точки.
        double r_m = 0;  // Радиальная координата, м.
        double z_m = 0;  // Осевая координата, м.
    };

    // Положение точки на расчётной сетке.
    // Индекс выбранного узла служит ориентиром. Температуру МКЭ определяют по трём вершинам.
    struct PointCell {
        size_t radial = 0; // Радиальный индекс.
        size_t axial = 0;  // Осевой индекс.
        size_t index = 0;  // Индекс в массиве температур.

        double r_center_m = 0; // Радиальная координата узла или центра ячейки, м.
        double z_center_m = 0; // Осевая координата узла или центра ячейки, м.
    };

    // Температура в определённый момент времени.
    struct PointSample {
        double time_s = 0;              // Время с начала прогрева, с.
        optional<double> temperature_c; // Температура металла, °C.
    };

    // Общие параметры функций:
    // result — результаты расчёта.
    // point — контрольная точка.
    // points — список контрольных точек.

    // Поиск положения точки на сетке.
    PointCell locate_point(const Json& result, const ControlPoint& point);

    // Проверка координат, уникальности имён и количества точек (до 16).
    void validate_points(const Json& result, const vector<ControlPoint>& points);

    // Создание трёх точек на внутренней поверхности, в середине и на наружной поверхности стенки.
    vector<ControlPoint> default_points(const Json& result);

    // Расчёт температуры точки на временном слое frame.
    // В МКЭ используется интерполяция по трём вершинам треугольника.
    optional<double> point_temperature(const Json& result, size_t frame, const ControlPoint& point);

    // Формирование температурного ряда для построения графика прогрева.
    vector<PointSample> point_series(const Json& result, const ControlPoint& point);

    // Преобразование контрольных точек в формат JSON.
    Json encode_points(const Json& result, const vector<ControlPoint>& points);

    // Загрузка точек из JSON с проверкой принадлежности текущему расчёту.
    vector<ControlPoint> decode_points(const Json& result, const Json& json);

} // Конец пространства имён lockingvalve.