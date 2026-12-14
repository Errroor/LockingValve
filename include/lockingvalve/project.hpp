// Исходные данные проекта, параметры модели, режимы прогрева и критерии оценки.
// В числовых полях проекта пустое значение optional отличает незаполненное поле от нуля.

#pragma once
#include <filesystem>
#include <optional>
#include <string>
#include <vector>
#include <nlohmann/json.hpp>

namespace lockingvalve {
    using namespace std;

    using Json = nlohmann::json; // Сокращённое название типа JSON.

    // Ошибка проверки исходных данных.
    struct Problem {
        string field;   // Название поля.
        string message; // Описание ошибки.
    };

    // Геометрические параметры клапана, мм.
    struct Geometry {
        optional<double> inner_mm;  // Внутренний радиус.
        optional<double> outer_mm;  // Наружный радиус.
        optional<double> length_mm; // Длина корпуса.
        optional<double> wall_mm;   // Толщина стенки.
        optional<double> inlet_mm;  // Диаметр входа.
        optional<double> outlet_mm; // Диаметр выхода.
        optional<double> stem_mm;   // Диаметр штока.
    };

    // Точка графика изменения температуры.
    struct TimePoint {
        optional<double> time_s;        // Время, с.
        optional<double> temperature_c; // Температура, °C.
    };

    // Граничные условия теплообмена.
    struct BoundaryCondition {
        string region;                        // Поверхность модели.
        string type = "unspecified";          // Тип граничного условия.
        string interpolation = "unspecified"; // Способ интерполяции между точками.
        string jumps = "unspecified";         // Правило обработки скачков температуры.
        string after_last = "unspecified";    // Условие после последней точки.

        optional<double> transfer; // Коэффициент теплоотдачи, Вт/(м²·К).
        string source;             // Источник данных.
        vector<TimePoint> points;  // Временной профиль температуры.
    };

    // Параметры режима прогрева.
    struct HeatingMode {
        string id;   // Идентификатор режима.
        string name; // Название режима.

        optional<double> start_c;  // Начальная температура пара, °C.
        optional<double> end_c;    // Конечная температура пара, °C.
        optional<double> ramp_s;   // Время линейного повышения температуры, с.
        optional<double> transfer; // Коэффициент теплоотдачи, Вт/(м²·К).

        bool included = true; // Включение режима в пакет расчётов.
        vector<BoundaryCondition> boundaries; // Граничные условия.
    };

    // Общие параметры и ограничения для всех режимов.
    struct PackageSettings {
        optional<double> environment_c;  // Температура окружающей среды, °C.
        optional<double> outer_transfer; // Наружная теплоотдача, Вт/(м²·К).
        optional<double> target_c;       // Целевая температура металла, °C.
        optional<double> tolerance_c;    // Допустимое отклонение от цели, °C.
        optional<double> max_duration_s; // Максимальная продолжительность расчёта, с.

        optional<double> max_c;          // Предельная температура металла, °C.
        optional<double> max_delta_c;    // Допустимый перепад температур, °C.
        optional<double> max_rate_c_min; // Максимальная скорость нагрева, °C/мин.

        string source; // Источник заданных параметров.
    };

    // Теплофизические свойства материала.
    struct Material {
        string id;     // Идентификатор материала.
        string source; // Источник характеристик.

        optional<double> density;       // Плотность, кг/м³.
        optional<double> heat_capacity; // Удельная теплоёмкость, Дж/(кг·К).
        optional<double> conductivity;  // Теплопроводность, Вт/(м·К).
    };

    // Критерий проверки ограничения.
    struct Criterion {
        string quantity;                 // Проверяемый показатель.
        string unit;                     // Единица измерения.
        string region = "unspecified";   // Область проверки.
        string interval = "unspecified"; // Временной интервал проверки.
        string equality = "unspecified"; // Допустимость равенства пределу.
        string source;                   // Источник ограничения.

        optional<double> start_s; // Начало проверки, с.
        optional<double> end_s;   // Окончание проверки, с.
    };

    // Условия достижения целевой температуры.
    struct TargetDefinition {
        string region = "unspecified"; // Контролируемая область.
        string rule = "unspecified";   // Правило достижения цели.
        string source;                 // Источник требования.
    };

    // Правила оценки режима прогрева.
    struct EvaluationRules {
        vector<Criterion> criteria; // Список критериев.
        TargetDefinition target;    // Целевое состояние.
    };

    // Параметры метода конечных элементов (МКЭ).
    struct FemSettings {
        string profile = "cylinder"; // Геометрический профиль модели.

        double flange_mm = 23.65;    // Размер наружного выступа, мм.
        double alpha_initial = 8000; // Начальная теплоотдача, Вт/(м²·К).
        double tolerance = 1e-12;    // Допуск сходимости итерационного метода.

        int max_iterations = 3000;   // Максимальное количество итераций PCG.
    };

    // Основная структура проекта.
    struct Project {
        string id;   // Идентификатор проекта.
        string name; // Название проекта.

        string template_id = "blank-axisymmetric"; // Идентификатор шаблона.
        int template_version = 1;                 // Версия шаблона.
        bool demonstration = false;               // Использование учебных данных.

        Geometry geometry;                 // Геометрия клапана.
        Material material;                 // Свойства материала.
        optional<double> initial_c;        // Начальная температура металла, °C.
        vector<HeatingMode> modes;         // Режимы прогрева.
        PackageSettings settings;          // Общие настройки расчёта.
        EvaluationRules evaluation;        // Правила оценки результатов.
        optional<FemSettings> fem;         // Настройки МКЭ.
    };

    // Геометрические параметры в системе СИ.
    struct GeometrySI {
        double inner_m;  // Внутренний радиус, м.
        double outer_m;  // Наружный радиус, м.
        double length_m; // Длина расчётной области, м.
    };

    // Создание проектов и режимов прогрева.
    Project new_project(string name); // Новый пустой проект.
    Project demo_project();           // Демонстрационный проект.
    Project nir_project();            // Проект с параметрами НИР.
    HeatingMode new_mode(string name); // Новый режим прогрева.

    // Создание начального набора граничных условий.
    vector<BoundaryCondition> new_boundaries();

    // Проверка граничных условий.
    // complete = false допускает незаполненные поля черновика.
    vector<Problem> validate_boundaries(
        const vector<BoundaryCondition>& boundaries,
        bool complete
    );

    // Преобразование граничных условий в JSON и обратно.
    Json encode_boundaries(const vector<BoundaryCondition>& boundaries);
    vector<BoundaryCondition> decode_boundaries(const Json& json);

    // Создание начальных правил оценки.
    EvaluationRules new_evaluation();

    // Проверка критериев и условий достижения цели.
    vector<Problem> validate_evaluation(
        const EvaluationRules& rules,
        const PackageSettings& settings,
        bool complete
    );

    // Преобразование правил оценки в JSON и обратно.
    Json encode_evaluation(const EvaluationRules& rules);
    EvaluationRules decode_evaluation(const Json& json);

    // Проверка исходных данных проекта и получение списка ошибок.
    vector<Problem> validate(const Project& project);

    // Перевод геометрических размеров из миллиметров в метры.
    GeometrySI geometry_si(const Project& project);

    // Преобразование проекта в JSON и обратно.
    Json encode(const Project& project);
    Project decode(const Json& json);

    // Открытие и сохранение файла проекта.
    Project open_project(const filesystem::path& path);
    void save_project(const Project& project, const filesystem::path& path);

    // Проверка структуры сообщения при обмене данными между процессами.
    void validate_exchange(const Json& message);

} // Конец пространства имён lockingvalve.