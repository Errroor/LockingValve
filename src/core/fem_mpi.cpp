#define HEAT_MPI
#define HEAT_NAMESPACE heat_parallel
#include "fem_driver.hpp"
#include "lockingvalve/mpi_solver.hpp"
namespace lockingvalve {
SolverResult solve_fem_mpi(const SolverRequest& q,const std::function<bool(double)>& progress){return run_fem(q,progress);}
}
