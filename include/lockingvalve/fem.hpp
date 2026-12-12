#pragma once
#include "solver.hpp"

namespace lockingvalve {
void validate_fem_request(const SolverRequest& request);
Json make_fem_mesh(const SolverRequest& request);
SolverResult solve_fem(const SolverRequest& request,const std::function<bool(double)>& progress);
Json encode_fem_result(const SolverRequest& request,const SolverResult& result,int processes=0);
void validate_fem_result(const SolverRequest& request,const Json& result,int processes=0);
double nir_steam_temperature(double time_s);
}
