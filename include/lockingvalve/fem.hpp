// Подготовка и решение задачи прогрева клапана методом конечных элементов (МКЭ).

#pragma once
#include "solver.hpp"

namespace lockingvalve {
    using namespace std;

    // Проверка корректности исходных параметров расчёта.
    // Размеры в форме заданы в миллиметрах. Ядро получает их в метрах.
    void validate_fem_request(const SolverRequest& request);

    // Формирование расчётной сетки МКЭ.
    Json make_fem_mesh(const SolverRequest& request);

    // Последовательный расчёт температурного поля методом конечных элементов.
    SolverResult solve_fem(
        const SolverRequest& request,           // Исходные параметры расчёта.
        const function<bool(double)>& progress, // Отслеживание прогресса и отмена расчёта.
        const FrameObserver& preview = {}       // Отображение промежуточных результатов.
    );

    // Преобразование результатов расчёта в формат JSON.
    Json encode_fem_result(
        const SolverRequest& request, // Исходные параметры.
        const SolverResult& result,   // Полученные результаты.
        int processes = 0             // Количество MPI-процессов, 0 — последовательный расчёт.
    );

    // Проверка соответствия результатов исходным параметрам расчёта.
    void validate_fem_result(
        const SolverRequest& request,
        const Json& result,
        int processes = 0
    );

    // Вычисление температуры пара (°C) по закону прогрева из НИР.
    // time_s — время с начала прогрева, с.
    double nir_steam_temperature(double time_s);

} // Конец пространства имён lockingvalve.