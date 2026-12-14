// Общие структуры и функции последовательного и параллельного решателей.

// Время моделирования описывает прогрев металла, а время вычислений измеряет работу программы.
#pragma once
#include "project.hpp"
#include <array>
#include <functional>
#include <stdexcept>

namespace lockingvalve {
    using namespace std;

    // Идентификаторы математических моделей.
    inline constexpr const char* fem_model = "axisymmetric-p1-fem-v2"; // Метод конечных элементов.
    inline constexpr const char* thermal_model = "annular-wall-fvm-v1"; // Метод конечных объёмов.

    // Расчётная сетка конечно-объёмной модели.
    struct Mesh {
        size_t nr = 0; // Количество ячеек по радиусу.
        size_t nz = 0; // Количество ячеек вдоль оси z.

        double dr = 0; // Радиальный шаг сетки, м.
        double dz = 0; // Осевой шаг сетки, м.

        vector<double> r_faces;   // Радиальные координаты границ ячеек.
        vector<double> z_faces;   // Осевые координаты границ ячеек.
        vector<double> r_centers; // Радиальные координаты центров ячеек.
        vector<double> z_centers; // Осевые координаты центров ячеек.
        vector<double> volumes;   // Объёмы ячеек, м³.

        // Преобразование двумерного индекса в одномерный.
        size_t index(size_t r, size_t z) const {
            return r * nz + z;
        }
    };

    // Построение сетки по геометрии и заданному количеству ячеек.
    Mesh make_mesh(GeometrySI geometry, size_t nr, size_t nz);

    // Теплофизические свойства материала.
    struct ThermalProperties {
        double density;       // Плотность, кг/м³.
        double heat_capacity; // Удельная теплоёмкость, Дж/(кг·К).
        double conductivity;  // Теплопроводность, Вт/(м·К).
    };

    // Граничное условие на поверхности.
    struct FaceCondition {
        string type;         // Тип граничного условия.
        double transfer = 0; // Коэффициент теплоотдачи, Вт/(м²·К).
    };

    // Оператор теплопроводности прежней конечно-объёмной модели.
    class ThermalOperator {

        // Расчётные характеристики одной ячейки.
        struct Cell {
            double mass = 0; // Теплоёмкость ячейки (ρ · c · V), Дж/К.
            double sum = 0;  // Суммарная тепловая проводимость, Вт/К.

            array<double, 4> conductance{}; // Проводимость четырёх граней.
            array<ptrdiff_t, 4> neighbor{};  // Индексы соседей, -1 означает границу.
        };

        vector<Cell> cells_;    // Ячейки текущего участка сетки.
        double stability_step_; // Максимальный устойчивый шаг времени, с.

        size_t first_ = 0; // Индекс первой ячейки участка.
        size_t total_ = 0; // Общее количество ячеек сетки.
        size_t nz_ = 0;    // Количество ячеек вдоль оси z.

        // Вычисление температур на следующем временном слое.
        void advance_impl(
            const vector<double>& old,            // Текущие температуры.
            vector<double>& next,                 // Новые температуры.
            double dt,                            // Шаг времени, с.
            const array<double, 4>& temperatures, // Температуры на границах.
            size_t padding                        // Число дополнительных элементов с каждой стороны.
        ) const;

    public:
        // Подготовка коэффициентов теплопередачи для участка сетки.
        ThermalOperator(
            const Mesh& mesh,                         // Расчётная сетка.
            ThermalProperties properties,             // Свойства материала.
            const array<FaceCondition, 4>& boundaries, // Граничные условия.
            size_t radial_begin = 0,                  // Начало участка.
            size_t radial_end = size_t(-1)            // Конец участка, по умолчанию до края сетки.
        );

        // Получение допустимого шага времени.
        double stability_step() const {
            return stability_step_;
        }

        // Выполнение одного шага последовательного расчёта.
        void advance(
            const vector<double>& old,
            vector<double>& next,
            double dt,
            const array<double, 4>& boundary_temperatures
        ) const;

        // Выполнение шага с учётом граничных рядов соседних MPI-процессов.
        void advance_halo(
            const vector<double>& old_with_two_halo_rows,
            vector<double>& next,
            double dt,
            const array<double, 4>& boundary_temperatures
        ) const;
    };

    // Определение температуры по заданному временному профилю.
    double profile_temperature(const BoundaryCondition& boundary, double time_s);

    // Исходные параметры расчётного задания.
    struct SolverRequest {
        Project project;       // Исходные данные проекта.
        string mode_id;        // Идентификатор режима прогрева.
        string run_id;         // Идентификатор запуска.
        string input_revision; // Версия исходных данных.

        size_t nr = 32; // Число разбиений по радиусу.
        size_t nz = 48; // Число разбиений вдоль оси z.

        double duration_s = 0;         // Продолжительность моделирования, с.
        double max_step_s = 1;         // Максимальный шаг времени, с.
        double output_interval_s = 60; // Интервал сохранения результатов, с.
    };

    // Проверка допустимого количества MPI-процессов.
    // В МКЭ сетка делится вдоль оси z, в прежней модели — по радиусу.
    inline bool valid_partition(const SolverRequest& q, int processes) {
        return processes >= 1 && processes <= 64 &&
            size_t(processes) <= (q.project.fem ? q.nz + 1 : q.nr);
    }

    // Температурное поле в определённый момент времени.
    struct Frame {
        double time_s;              // Время с начала прогрева, с.
        vector<double> temperature; // Температуры в узлах или ячейках, °C.
    };

    // Функция передачи промежуточного температурного поля для отображения.
    using FrameObserver = function<void(const Frame&)>;

    // Результаты моделирования прогрева.
    struct SolverResult {
        Mesh mesh;            // Конечно-объёмная сетка.
        vector<Frame> frames; // Сохранённые температурные поля.

        size_t steps = 0;           // Количество выполненных шагов.
        double stability_step_s = 0; // Шаг времени по условию устойчивости, с.
        double compute_s = 0;       // Время выполнения вычислений, с.

        Json fem_mesh;    // Сетка конечных элементов.
        Json fem_summary; // Итоговые показатели расчёта МКЭ.
        Json fem_history; // История изменения показателей МКЭ.
    };

    // Исключение при отмене расчёта.
    struct SolverCancelled : runtime_error {
        SolverCancelled() : runtime_error("Calculation cancelled") {};
    };

    // Запуск последовательного расчёта.
    SolverResult solve_sequential(
        const SolverRequest& request,                // Расчётное задание.
        const function<bool(double)>& progress = {}, // Отслеживание прогресса и отмена.
        const FrameObserver& preview = {}            // Просмотр промежуточных результатов.
    );

    // Преобразование расчётного задания в JSON и обратно.
    Json encode_request(const SolverRequest& request);
    SolverRequest decode_request(const Json& json);

    // Сохранение и проверка результатов последовательного расчёта.
    Json encode_result(const SolverRequest& request, const SolverResult& result);
    void validate_result(const SolverRequest& request, const Json& result);

    // Сохранение и проверка результатов параллельного расчёта.
    Json encode_mpi_result(const SolverRequest& request,
        const SolverResult& result, int processes);

    void validate_mpi_result(const SolverRequest& request,
        const Json& result, int expected_processes);

    // Установка учебных граничных условий по выбору пользователя
    void apply_teaching_conditions(Project& project);

} // Конец пространства имён lockingvalve.