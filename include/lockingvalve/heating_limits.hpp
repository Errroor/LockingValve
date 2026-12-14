// Контроль скорости нагрева и перепада температуры по толщине стенки.
// Определение участков с превышением допустимых значений.

#pragma once
#include "project.hpp"
#include <algorithm>
#include <cmath>

namespace lockingvalve {
    using namespace std;

    // Проверка использования модели с контролируемым прогревом.
    inline bool controlled(const Project& p) {
        return p.fem && p.template_id == "controlled-wall-v1";
    }

    // Создание проекта с контролируемым прогревом.
    Project controlled_project();

    // Допустимая скорость нагрева внутренней поверхности, °C/мин.
    // Согласно разделу 4.4 ВКР, без форсированного нагрева.
    // inner — температура внутренней поверхности, °C.
    inline double rate_limit(double inner) {
        return clamp(4.57 - 0.0068 * inner, 1.5, 4.0);
    }

    // Допустимый перепад температуры по толщине стенки, °C.
    // outer — температура наружной поверхности, °C.
    inline double wall_limit(double outer) {
        // Верхняя граница перепада в зависимости от температуры металла.
        double cap = outer <= 400 ? 50 : outer <= 450 ? 30 : 20;

        return clamp(110 - 0.2 * outer, 0.0, cap);
    }

    // Температуры в одном поперечном сечении стенки.
    struct WallSection {
        double inner; // Температура внутренней поверхности, °C.
        double outer; // Температура наружной поверхности, °C.

        // Фактический перепад температуры по толщине стенки.
        double delta() const {
            return inner - outer;
        }

        // Проверка превышения допустимого перепада.
        bool exceeded() const {
            return wall_limit(outer) > 0 && delta() > wall_limit(outer);
        }
    };

    // Получение температур внутренней и наружной поверхностей.
    // values — температурное поле.
    // nz — количество позиций сетки по оси z.
    // z — индекс рассматриваемого сечения.
    inline WallSection wall_section(const Json& values, size_t nz, size_t z) {
        size_t i = z;

        // Поиск последнего активного узла по радиусу.
        while (i + nz < values.size() && !values.at(i + nz).is_null())
            i += nz;

        return { values.at(z).get<double>(), values.at(i).get<double>() };
    }

    // Результат проверки ограничения в отдельном сечении.
    struct LocalLimit {
        double value = 0; // Фактическое значение.
        double limit = 0; // Допустимое значение.
        size_t index = 0; // Индекс сечения.

        // Запас до предела. Отрицательное значение означает превышение.
        double margin() const {
            return limit - value;
        }
    };

    // Результаты проверки всей стенки.
    struct WallReview {
        LocalLimit gap;            // Перепад с наименьшим запасом.
        bool inRange = true;       // Применимость ограничения во всех сечениях.
        double maximumDelta = 0;   // Максимальный перепад температуры, °C.
        optional<LocalLimit> rate; // Скорость нагрева с наименьшим запасом.
        vector<bool> red;          // Сечения для выделения красным цветом.
    };

    // Проверка ограничений для каждого сечения стенки.
    // result — результаты расчёта.
    // frame — индекс временного слоя.
    // limits — заданные ограничения прогрева.
    // Самый большой перепад и наименьший запас могут наблюдаться в разных сечениях.
    inline WallReview review_wall(const Json& result, size_t frame,
        const PackageSettings& limits) {

        const auto& frames = result.at("frames"); // Сохранённые временные слои.
        const auto& temperatures = frames.at(frame).at("temperature_c"); // Температурное поле.
        const size_t nz = result.at("mesh").at("axial_cells"); // Размер сетки по оси z.
        const double t = frames.at(frame).at("time_s"); // Текущее время, с.

        const Json* earlier = nullptr; // Температурное поле минуту назад.

        // Поиск временного слоя для вычисления скорости нагрева за 60 секунд.
        if (t >= 60 && frame > 0) {
            const auto span = size_t(llround(60 / frames[1].at("time_s").get<double>()));

            if (frame >= span && frames[frame - span].at("time_s") == t - 60)
                earlier = &frames[frame - span].at("temperature_c");
        }

        WallReview r;

        // Последовательная проверка сечений вдоль оси z.
        for (size_t z = 0; z < nz; ++z) {
            const auto wall = wall_section(temperatures, nz, z);

            // Расчёт фактического и допустимого перепада температуры.
            LocalLimit d{ wall.delta(), wall_limit(wall.outer), z };

            // Поиск максимального перепада по всей стенке.
            r.maximumDelta = max(r.maximumDelta, d.value);

            // Проверка применимости температурного ограничения.
            if (d.limit <= 0)
                r.inRange = false;

            // Отметка сечений с превышением перепада для визуализации.
            r.red.push_back(wall.exceeded());

            // Выбор сечения с наименьшим запасом по перепаду.
            if (!z || d.margin() < r.gap.margin())
                r.gap = d;

            // Проверка скорости нагрева внутренней поверхности.
            if (earlier) {
                LocalLimit v{
                    wall.inner - earlier->at(z).get<double>(), // Изменение за минуту.
                    min(rate_limit(wall.inner),
                        limits.max_rate_c_min.value_or(4)),     // Более строгий предел.
                    z                                           // Индекс сечения.
                };

                // Выбор сечения с наименьшим запасом по скорости нагрева.
                if (!r.rate || v.margin() < r.rate->margin())
                    r.rate = v;
            }
        }

        return r;
    }

} // Конец пространства имён lockingvalve.