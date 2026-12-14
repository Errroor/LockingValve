// Подключает общий код МКЭ в режиме MPI. Передаёт задание в run_fem, где все процессы участвуют в
// расчёте одной стенки.

// Макросы выбирают параллельный обмен и отдельное пространство имён для общей реализации.
#define HEAT_MPI
#define HEAT_NAMESPACE heat_parallel
#include "fem_driver.hpp"
#include "lockingvalve/mpi_solver.hpp"
namespace lockingvalve {
using namespace std;

SolverResult solve_fem_mpi(const SolverRequest& q,const function<bool(double)>& progress,const FrameObserver& preview){return run_fem(q,progress,preview);}
}
