// Файл содержит объявления функций для сравнения последовательного
// и параллельного расчётов прогрева стопорного клапана.
// Для сопоставления нужны одинаковые условия задачи, сетка и моменты сохранения полей.

#pragma once // Защита от повторного подключения заголовочного файла.

#include "solver.hpp" // Структуры входных данных и типы данных решателя.

namespace lockingvalve {
    using namespace std;

    // Проверяет совпадение исходных параметров двух расчётов.
    // sequential — параметры последовательного расчёта.
    // mpi — параметры параллельного расчёта.
    // Возвращает список обнаруженных различий.
    // Если параметры совпадают, список остаётся пустым.
    vector<string> comparison_differences(
        const SolverRequest& sequential,
        const SolverRequest& mpi
    );

    // Сравнивает результаты последовательного и параллельного расчётов.
    // Определяет расхождение температур, ускорение и эффективность.
    //
    // sequential_request — исходные параметры последовательного расчёта.
    // sequential_result — результаты последовательного расчёта.
    // mpi_request — исходные параметры параллельного расчёта.
    // mpi_result — результаты параллельного расчёта.
    // processes — количество MPI-процессов.
    // environment — сведения о вычислительной среде.
    //
    // Возвращает результаты сравнения в формате JSON.
    Json compare_results(
        const SolverRequest& sequential_request,
        const Json& sequential_result,
        const SolverRequest& mpi_request,
        const Json& mpi_result,
        int processes,
        const Json& environment
    );

} // Конец пространства имён lockingvalve.