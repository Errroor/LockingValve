// Расчёт показателей прогрева и проверка достижения целевой температуры.

#pragma once
#include "project.hpp"
#include <array>

namespace lockingvalve {
    using namespace std;

    // Показатели прогрева в определённый момент времени.
    struct MetricFrame {
        double time_s = 0;      // Время с начала прогрева, с.
        double minimum_c = 0;   // Минимальная температура, °C.
        double maximum_c = 0;   // Максимальная температура, °C.
        double difference_c = 0; // Разность максимальной и минимальной температур, °C.
        double mean_c = 0;      // Средняя температура, °C.

        optional<double> maximum_rate_c_min; // Максимальная скорость нагрева, °C/мин.
    };

    // История изменения показателей для отдельной области модели.
    struct RegionMetrics {
        string region;              // Название области.
        vector<MetricFrame> frames; // Показатели по временным слоям.
    };

    // Общие результаты анализа прогрева.
    struct MetricsAnalysis {
        string run_id;                   // Идентификатор запуска.
        string input_revision;           // Версия исходных данных.
        array<RegionMetrics, 5> regions;  // Показатели пяти областей модели.
        Json fem_summary;                // Сводные показатели расчёта МКЭ.
    };

    // Результат проверки достижения целевой температуры.
    // Если цель не достигнута, время остаётся пустым. Ноль означает достижение в начальный момент.
    struct TargetMetrics {
        string state = "undefined"; // Статус достижения цели.
        string reason;               // Пояснение результата.
        optional<double> time_s;     // Время достижения цели, с.
        double observed_until_s = 0; // Последний проверенный момент времени, с.
    };

    // Вычисление показателей по результатам расчёта.
    MetricsAnalysis analyze_metrics(const Json& result);

    // Проверка достижения целевого состояния.
    TargetMetrics evaluate_target(
        const MetricsAnalysis& analysis, // Рассчитанные показатели.
        const TargetDefinition& target,  // Условия достижения цели.
        const PackageSettings& settings  // Настройки расчёта.
    );

    // Преобразование показателей и результатов проверки цели в JSON.
    Json encode_metrics(
        const Json& result,
        const MetricsAnalysis& analysis,
        const TargetDefinition& target,
        const PackageSettings& settings
    );

} // Конец пространства имён lockingvalve.