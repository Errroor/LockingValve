#pragma once
#include "solver.hpp"
namespace lockingvalve {
std::vector<std::string> comparison_differences(const SolverRequest& sequential,const SolverRequest& mpi);
Json compare_results(const SolverRequest& sequential_request,const Json& sequential_result,
    const SolverRequest& mpi_request,const Json& mpi_result,int processes,const Json& environment);
}
