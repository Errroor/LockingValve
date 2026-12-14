// Параллельный расчёт прогрева клапана с использованием MPI.

#pragma once
#include "solver.hpp"
#include <mpi.h>

namespace lockingvalve {
    using namespace std;

    // Участок радиальной сетки прежней конечно-объёмной модели.
    // В МКЭ используется другое разбиение, по рядам узлов вдоль оси z.
    struct RadialPartition {
        size_t begin; // Индекс первой ячейки участка.
        size_t count; // Количество ячеек участка.
    };

    // Распределение радиальных ячеек между MPI-процессами.
    RadialPartition radial_partition(
        size_t radial_cells, // Общее количество радиальных ячеек.
        int rank,            // Номер текущего процесса.
        int processes        // Общее количество процессов.
    );

    // Запуск параллельного расчёта.
    SolverResult solve_mpi(
        const SolverRequest& request,                // Исходные параметры.
        MPI_Comm communicator,                      // Группа взаимодействующих процессов MPI.
        const function<bool(double)>& progress = {}, // Отслеживание прогресса и отмена.
        const FrameObserver& preview = {}            // Просмотр промежуточных результатов.
    );

    // Преобразование результатов MPI-расчёта в JSON.
    Json encode_mpi_result(
        const SolverRequest& request,
        const SolverResult& result,
        int processes
    );

    // Проверка результатов и соответствия количества процессов ожидаемому.
    void validate_mpi_result(
        const SolverRequest& request,
        const Json& result,
        int expected_processes
    );

    // Параллельный расчёт методом конечных элементов.
    // Расчётная область распределяется между процессами вдоль оси z.
    SolverResult solve_fem_mpi(
        const SolverRequest& request,
        const function<bool(double)>& progress,
        const FrameObserver& preview
    );

} // Конец пространства имён lockingvalve.