#pragma once
#include "lockingvalve/fem.hpp"
#include "../nir/heat.hpp"

// Each executable uses the same numerical source; MPI has a separate namespace
// so linking the sequential reference into an MPI test cannot violate the ODR.
namespace {
namespace kernel = HEAT_NAMESPACE;
double metres(double millimetres){
    // Canonical SI decimals keep ceil-based mesh sizes identical to the CLI.
    std::ostringstream text;text<<std::setprecision(15)<<millimetres/1000;
    return std::stod(text.str());
}
kernel::Config fem_config(const lockingvalve::SolverRequest& q) {
    lockingvalve::validate_fem_request(q);
    const auto& p=q.project;
    const auto& f=*p.fem;
    const auto mode=std::find_if(p.modes.begin(),p.modes.end(),[&](const auto& m){return m.id==q.mode_id;});
    kernel::Config c;
    c.nr=int(q.nr);c.nz=int(q.nz);c.dt=q.max_step_s;c.end=q.duration_s;
    c.ri=metres(*p.geometry.inner_mm);c.ro=metres(*p.geometry.outer_mm);c.height=metres(*p.geometry.length_mm);
    c.profile=f.profile;c.flange=metres(f.flange_mm);
    c.rho=*p.material.density;c.cp=*p.material.heat_capacity;c.k=*p.material.conductivity;c.t0=*p.initial_c;
    c.alpha_initial=f.alpha_initial;c.alpha=*mode->transfer;
    // The form stores the actual late coefficient, not a second scenario factor.
    c.scenario="B";c.target=*p.settings.target_c;c.tol=f.tolerance;c.maxit=f.max_iterations;
    return c;
}
lockingvalve::SolverResult run_fem(const lockingvalve::SolverRequest& q,const std::function<bool(double)>& progress) {
    using namespace lockingvalve;
    auto c=fem_config(q);kernel::Comm world;
    std::string directory;
    if(world.rank==0)directory=(std::filesystem::temp_directory_path()/std::filesystem::u8path("LockingValve-FEM-"+new_project("run").id)).u8string();
#ifdef HEAT_MPI
    int length=int(directory.size());MPI_Bcast(&length,1,MPI_INT,0,MPI_COMM_WORLD);
    directory.resize(size_t(length));MPI_Bcast(directory.data(),length,MPI_CHAR,0,MPI_COMM_WORLD);
#endif
    c.out=directory;
    SolverResult result;
    result.fem_mesh=make_fem_mesh(q);
    const size_t width=result.fem_mesh.at("radial_cells"),layers=result.fem_mesh.at("axial_cells");
    result.mesh.nr=width;result.mesh.nz=layers;
    kernel::Observer observer;observer.output_interval=q.output_interval_s;observer.quiet=true;observer.progress=progress;
    observer.frame=[&](double t,const kernel::Vec& full){
        Frame frame{t,std::vector<double>(width*layers,*q.project.initial_c)};
        for(size_t r=0;r<width;++r)for(size_t z=0;z<layers;++z)
            if(result.fem_mesh.at("active")[r*layers+z].get<bool>())frame.temperature[r*layers+z]=full[z*width+r]+c.t0;
        result.frames.push_back(std::move(frame));
    };
    try {
        kernel::run(c,world,observer);
        if(world.rank==0){
            std::ifstream input(std::filesystem::u8path(directory)/"summary.json");input>>result.fem_summary;
            result.steps=result.fem_summary.at("time_steps");result.compute_s=result.fem_summary.at("solver_s");
            result.fem_history=Json::array();
            std::ifstream history(std::filesystem::u8path(directory)/"history.csv");std::string line;std::getline(history,line);
            while(std::getline(history,line)){
                std::vector<std::string> cells;std::istringstream row(line);std::string cell;
                while(std::getline(row,cell,','))cells.push_back(cell);
                if(cells.size()<9)throw std::runtime_error("Incomplete FEM history");
                result.fem_history.push_back({{"time_s",std::stod(cells[0])},{"minimum_c",std::stod(cells[1])},{"maximum_c",std::stod(cells[2])},{"center_c",std::stod(cells[3])},{"inner_c",std::stod(cells[6])},{"outer_c",std::stod(cells[7])},{"wall_difference_c",std::stod(cells[8])},{"inner_rate_c_min",cells.size()>9&&!cells[9].empty()?Json(std::stod(cells[9])):Json(nullptr)}});
            }
        }
        world.barrier();
        if(world.rank==0)std::filesystem::remove_all(std::filesystem::u8path(directory));
        return result;
    }catch(const kernel::Cancelled&){
        world.barrier();if(world.rank==0)std::filesystem::remove_all(std::filesystem::u8path(directory));throw SolverCancelled();
    }
}
}
