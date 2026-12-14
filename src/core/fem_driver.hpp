// Связывает задание приложения с ядром НИР. Переводит размеры из миллиметров в метры, передаёт
// условия прогрева и собирает поля в нужные моменты времени.
// Этот путь используется и для последовательного, и для MPI-расчёта.

#pragma once
#include "lockingvalve/fem.hpp"
#include "lockingvalve/heating_limits.hpp"
#include "../nir/heat.hpp"

// Обе программы используют одно вычислительное ядро. Код MPI вынесен в отдельное пространство имён,
// чтобы в одном тесте можно было подключить оба решателя без повторного определения функций.
namespace {
using namespace std;

namespace kernel = HEAT_NAMESPACE;
double metres(double millimetres){
    // При переводе в метры сохраняем десятичное представление, чтобы округление вверх давало ту же сетку, что и при запуске из консоли.
    ostringstream text;text<<setprecision(15)<<millimetres/1000;
    return stod(text.str());
}
kernel::Config fem_config(const lockingvalve::SolverRequest& q) {
    lockingvalve::validate_fem_request(q);
    const auto& p=q.project;
    const auto& f=*p.fem;
    const auto mode=find_if(p.modes.begin(),p.modes.end(),[&](const auto& m){return m.id==q.mode_id;});
    kernel::Config c;
    c.nr=int(q.nr);c.nz=int(q.nz);c.dt=q.max_step_s;c.end=q.duration_s;
    c.ri=metres(*p.geometry.inner_mm);c.ro=metres(*p.geometry.outer_mm);c.height=metres(*p.geometry.length_mm);
    c.profile=f.profile;c.flange=metres(f.flange_mm);
    c.rho=*p.material.density;c.cp=*p.material.heat_capacity;c.k=*p.material.conductivity;c.t0=*p.initial_c;
    c.alpha=*mode->transfer;
    c.alpha_initial=controlled(p)?c.alpha:f.alpha_initial;
    // В форме уже указан итоговый коэффициент после 1800 с. Повторно умножать его на множитель сценария нельзя.
    c.scenario="B";c.target=*p.settings.target_c;c.target_tolerance=p.settings.tolerance_c.value_or(0.);c.tol=f.tolerance;c.maxit=f.max_iterations;
    return c;
}
lockingvalve::SolverResult run_fem(const lockingvalve::SolverRequest& q,const function<bool(double)>& progress,const lockingvalve::FrameObserver& preview) {
    using namespace lockingvalve;
    auto c=fem_config(q);kernel::Comm world;
    SolverResult result;
    const size_t width=kernel::grid_width(c), layers=c.nz+1;
    // Полную сетку для передачи в интерфейс формирует только процесс с номером ноль.
    if(world.rank==0){
        result.fem_mesh=make_fem_mesh(q);
        result.mesh.nr=width;
        result.mesh.nz=layers;
        result.fem_history=Json::array();
    }
    kernel::Observer observer;
    observer.output_interval=q.output_interval_s;
    observer.progress=progress;
    for(const auto& mode:q.project.modes)if(mode.id==q.mode_id){
        for(const auto& b:mode.boundaries)if(b.region=="inner_wall"){
            for(const auto& point:b.points)observer.knots.push_back(*point.time_s);
            observer.steam_temperature=[&b](double t){return profile_temperature(b,t);};
        }
    }
    // Ядро хранит приращения по рядам z. Для интерфейса меняем порядок индексов и возвращаем начальную температуру.
    observer.frame=[&](double t,const kernel::Vec& full){
        Frame frame{t,vector<double>(width*layers,c.t0)};
        for(size_t r=0;r<width;++r)
            for(size_t z=0;z<layers;++z)
                frame.temperature[r*layers+z]=full[z*width+r]+c.t0;
        if(preview)preview(frame);
        result.frames.push_back(move(frame));
    };
    observer.sample=[&](const kernel::Sample& s){
        result.fem_history.push_back({
            {"time_s",s.time},{"minimum_c",s.minimum},{"maximum_c",s.maximum},
            {"center_c",s.center},{"inner_c",s.inner},{"outer_c",s.outer},
            {"wall_difference_c",s.delta},{"inner_rate_c_min",s.rate?Json(*s.rate):Json(nullptr)}
        });
    };
    observer.summary=[&](const string& summary){
        result.fem_summary=Json::parse(summary);
        result.steps=result.fem_summary.at("time_steps");
        result.compute_s=result.fem_summary.at("solver_s");
    };
    try {
        kernel::run(c,world,observer);
    } catch(const kernel::Cancelled&) {
        throw SolverCancelled();
    }
    return result;
}
}
