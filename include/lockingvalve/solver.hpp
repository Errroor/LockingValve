#pragma once
#include "project.hpp"
#include <array>
#include <functional>
#include <stdexcept>

namespace lockingvalve {
inline constexpr const char* fem_model="axisymmetric-p1-fem-v2";
inline constexpr const char* thermal_model="annular-wall-fvm-v1";
struct Mesh {
    size_t nr=0,nz=0;
    double dr=0,dz=0;
    std::vector<double> r_faces,z_faces,r_centers,z_centers,volumes;
    size_t index(size_t r,size_t z)const{return r*nz+z;}
};
Mesh make_mesh(GeometrySI geometry,size_t nr,size_t nz);
struct ThermalProperties {double density,heat_capacity,conductivity;};
struct FaceCondition {std::string type;double transfer=0;};
class ThermalOperator {
    struct Cell {double mass=0,sum=0;std::array<double,4> conductance{};std::array<std::ptrdiff_t,4> neighbor{};};
    std::vector<Cell> cells_;
    double stability_step_;
    size_t first_=0,total_=0,nz_=0;
    void advance_impl(const std::vector<double>& old,std::vector<double>& next,double dt,const std::array<double,4>& temperatures,size_t padding)const;
public:
    ThermalOperator(const Mesh& mesh,ThermalProperties properties,const std::array<FaceCondition,4>& boundaries,size_t radial_begin=0,size_t radial_end=size_t(-1));
    double stability_step()const{return stability_step_;}
    void advance(const std::vector<double>& old,std::vector<double>& next,double dt,const std::array<double,4>& boundary_temperatures)const;
    void advance_halo(const std::vector<double>& old_with_two_halo_rows,std::vector<double>& next,double dt,const std::array<double,4>& boundary_temperatures)const;
};
double profile_temperature(const BoundaryCondition& boundary,double time_s);
struct SolverRequest {
    Project project;
    std::string mode_id,run_id,input_revision;
    size_t nr=32,nz=48;
    double duration_s=0,max_step_s=1,output_interval_s=60;
};
struct Frame {double time_s;std::vector<double> temperature;};
struct SolverResult {
    Mesh mesh;
    std::vector<Frame> frames;
    size_t steps=0;
    double stability_step_s=0,compute_s=0;
    Json fem_mesh, fem_summary, fem_history;
};
struct SolverCancelled:std::runtime_error {SolverCancelled():std::runtime_error("Calculation cancelled"){};};
SolverResult solve_sequential(const SolverRequest& request,const std::function<bool(double)>& progress={});
Json encode_request(const SolverRequest& request);
SolverRequest decode_request(const Json& json);
Json encode_result(const SolverRequest& request,const SolverResult& result);
void validate_result(const SolverRequest& request,const Json& result);
Json encode_mpi_result(const SolverRequest& request,const SolverResult& result,int processes);
void validate_mpi_result(const SolverRequest& request,const Json& result,int expected_processes);
// Explicitly chosen teaching boundary example; never applied when opening an old project.
void apply_teaching_conditions(Project& project);
}
