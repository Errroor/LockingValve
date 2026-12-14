// Подтверждение выбора режима прогрева инженером и ведение журнала решений.

#pragma once
#include "ranking.hpp"

namespace lockingvalve {
    using namespace std;

    // Проверка корректности имени инженера.
    void validate_engineer_name(const string& name);

    // Проверка формата даты и времени в UTC.
    void validate_utc_timestamp(const string& timestamp);

    // Создание записи о подтверждённом выборе режима прогрева.
    // Перед записью повторно сверяем выбранный запуск с результатами ранжирования.
    Json make_decision(
        const vector<RankingInput>& inputs, // Данные для ранжирования режимов.
        const Json& expected_ranking,       // Ожидаемые результаты ранжирования.
        const string& selected_run_id,      // Идентификатор выбранного расчёта.
        const string& engineer,             // Имя инженера.
        const string& confirmed_at_utc,     // Время подтверждения выбора в UTC.
        const string& decision_id           // Идентификатор решения.
    );

    // Проверка корректности записи о принятом решении.
    void validate_decision(const Json& decision);

    // Создание пустого журнала решений.
    Json new_decision_journal();

    // Проверка структуры и содержимого журнала решений.
    void validate_decision_journal(const Json& journal);

    // Добавление нового решения в журнал.
    Json append_decision(const Json& journal, const Json& decision);

    // Отмена действия ранее принятого решения с сохранением истории.
    Json invalidate_decision(
        const Json& journal,  // Журнал решений.
        const string& reason, // Причина отмены решения.
        const string& at_utc  // Время отмены в UTC.
    );

} // Конец пространства имён lockingvalve.