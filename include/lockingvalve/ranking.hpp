// Сравнение режимов прогрева, проверка их допустимости и формирование рейтинга.

#pragma once
#include "constraint_check.hpp"

namespace lockingvalve {
    using namespace std;

    // Порядок приоритетов: время прогрева, запасы по температуре, перепаду и скорости.
    inline constexpr const char* time_margin_order = "time-temperature-difference-rate-v1";

    // Исходные данные для сравнения одного режима.
    struct RankingInput {
        SolverRequest request; // Параметры расчёта.
        string state;          // Состояние расчёта.
        string message;        // Сообщение о выполнении или ошибке.
        string result_file;    // Путь к файлу результатов.
        string result_sha256;  // Контрольная сумма файла.

        bool mpi = false;      // Использование MPI.
        int processes = 1;      // Количество процессов.
        Json result = nullptr; // Результаты расчёта.
    };

    // Результат оценки отдельного режима.
    // Исключённые режимы остаются в таблице с причиной исключения, без места в рейтинге.
    struct RankingRow {
        string mode_id;        // Идентификатор режима.
        string mode_name;      // Название режима.
        string run_id;         // Идентификатор запуска.
        string input_revision; // Версия исходных данных.
        string source_state;   // Исходное состояние расчёта.

        string state = "excluded"; // Статус режима в рейтинге.
        string reason;             // Причина допуска или исключения.
        string order_reason;       // Обоснование места в рейтинге.
        string result_file;        // Файл результатов.
        string result_sha256;      // Контрольная сумма файла.

        bool candidate = false; // Допуск режима к ранжированию.
        bool mpi = false;       // Использование MPI.
        int processes = 1;       // Количество процессов.

        optional<double> target_time_s; // Время достижения цели, с.

        // Запасы до предельных значений температуры, перепада и скорости нагрева.
        array<optional<double>, 3> margins;

        optional<size_t> rank;        // Место режима в рейтинге.
        ConstraintReport constraints; // Результаты проверки ограничений.
        TargetMetrics target;         // Результат проверки достижения цели.
        Json mode_parameters = nullptr; // Параметры режима прогрева.
    };

    // Итоговый отчёт о сравнении режимов.
    struct RankingReport {
        string policy; // Правило ранжирования.
        string state;  // Статус сравнения.
        string reason; // Пояснение результата.

        bool comparable = true; // Сопоставимость исходных данных.
        bool partial = false;   // Неполный набор результатов.
        bool ranked = false;    // Признак сформированного рейтинга.

        vector<string> differences;     // Различия в исходных данных.
        vector<string> leading_run_ids; // Идентификаторы лучших расчётов.
        vector<RankingRow> rows;        // Результаты оценки всех режимов.
        vector<size_t> order;           // Индексы режимов в порядке рейтинга.
    };

    // Сравнение режимов по выбранному правилу.
    RankingReport rank_modes(
        const vector<RankingInput>& inputs, // Данные расчётов.
        const string& policy                // Правило ранжирования.
    );

    // Преобразование итогового рейтинга в JSON.
    Json encode_ranking(const RankingReport& report);

} // Конец пространства имён lockingvalve.