// Выгрузка сводки расчётов, температурного поля и контрольных точек в CSV.

#pragma once
#include "solver.hpp"
#include "control_points.hpp"
#include <functional>
#include <string_view>

namespace lockingvalve {
    using namespace std;

    // Виды выгрузки данных.
    enum class CsvKind {
        Summary,       // Сводка результатов расчётов.
        Field,         // Температурное поле.
        ControlPoints  // Температуры в контрольных точках.
    };

    // Данные одного запуска расчёта.
    struct CsvRun {
        SolverRequest request; // Исходные параметры расчёта.
        string state;          // Состояние расчёта.
        string message;        // Сообщение о выполнении или ошибке.
        string result_file;    // Путь к файлу результатов.
        string result_sha256;  // Контрольная сумма файла результатов.

        bool mpi = false;      // Использование MPI.
        int processes = 1;      // Количество процессов.

        Json result = nullptr; // Результаты расчёта.
        optional<vector<ControlPoint>> points; // Список контрольных точек.
    };

    // Общие сведения о выгрузке.
    struct CsvContext {
        string export_id;       // Идентификатор выгрузки.
        string exported_at_utc; // Дата и время выгрузки в UTC.
        string batch_id;        // Идентификатор пакета расчётов.
        string batch_state;     // Состояние пакета.
        bool batch_complete = false; // Признак завершённости пакета.
    };

    // Статистика записанных данных.
    // Размер в байтах учитывает кодировку UTF-8, поэтому он может отличаться от числа символов.
    struct CsvStats {
        size_t rows = 0;  // Количество строк.
        size_t bytes = 0; // Объём данных в байтах.
    };

    // Получение названия вида выгрузки.
    const char* csv_kind_name(CsvKind kind);

    // Запись данных в CSV с сохранением точности чисел и защитой от формул.
    // Кодировка UTF-8, разделитель — запятая, конец строки — CRLF.
    // Пустая ячейка означает отсутствие значения.
    CsvStats write_csv(
        CsvKind kind,                           // Вид выгрузки.
        const CsvContext& context,              // Сведения о выгрузке.
        const vector<CsvRun>& runs,             // Список расчётов.
        const function<void(string_view)>& sink, // Функция записи данных.
        size_t max_rows = 1000000,              // Максимальное количество строк.
        size_t max_bytes = 512u * 1024u * 1024u // Максимальный объём — 512 МиБ.
    );

} // Конец пространства имён lockingvalve.