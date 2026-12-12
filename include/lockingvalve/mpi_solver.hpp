#pragma once
#include "solver.hpp"
#include <mpi.h>
namespace lockingvalve {
struct RadialPartition {size_t begin,count;};
RadialPartition radial_partition(size_t radial_cells,int rank,int processes);
SolverResult solve_mpi(const SolverRequest& request,MPI_Comm communicator,const std::function<bool(double)>& progress={});
Json encode_mpi_result(const SolverRequest& request,const SolverResult& result,int processes);
void validate_mpi_result(const SolverRequest& request,const Json& result,int expected_processes);
}

namespace lockingvalve { SolverResult solve_fem_mpi(const SolverRequest&,const std::function<bool(double)>&); }
