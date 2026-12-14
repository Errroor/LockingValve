// Создаёт учебные шаблоны и сетку МКЭ, проверяет задание и запускает последовательное ядро. Здесь
// же формируется и проверяется результат в формате приложения.

#include "lockingvalve/heating_limits.hpp"
#include "fem_driver.hpp"
#include <cctype>

namespace lockingvalve {
using namespace std;

void validate_fem_request(const SolverRequest& q) {
    auto require=[](bool ok,const char* text){if(!ok)throw invalid_argument(text);};
    require(q.project.fem.has_value(),"Missing FEM configuration");
    require(validate(q.project).empty(),"Model inputs must pass validation before calculation");
    require(!q.run_id.empty()&&!q.input_revision.empty(),"Run identity and input revision are required");
    const auto& f=*q.project.fem;
    auto positive=[](double x){return isfinite(x)&&x>0;};
    require(f.profile=="cylinder"||f.profile=="flange","Unknown FEM geometry");
    require(isfinite(f.flange_mm)&&f.flange_mm>=0&&isfinite(f.alpha_initial)&&f.alpha_initial>=0,"Invalid flange or initial heat transfer");
    require(f.profile!="flange"||f.flange_mm>0,"Для профиля с выступом укажите положительный размер выступа.");
    require(positive(f.tolerance)&&f.tolerance<1&&f.max_iterations>0&&f.max_iterations<=100000,"Invalid PCG settings");
    require(q.nr>=2&&q.nr<=512&&q.nz>=3&&q.nz<=512,"FEM mesh requires nr >= 2 and nz >= 3, at most 512");
    require(positive(q.max_step_s)&&positive(q.duration_s)&&positive(q.output_interval_s),"Invalid FEM time settings");
    require(q.project.settings.target_c&&isfinite(*q.project.settings.target_c)&&*q.project.initial_c>=-273.15,"Invalid FEM initial or target temperature");
    const auto mode=find_if(q.project.modes.begin(),q.project.modes.end(),[&](const auto& m){return m.id==q.mode_id;});
    require(mode!=q.project.modes.end() && mode->name.find_first_not_of(" \t\n\r")!=string::npos,"Укажите название режима.");
    require(mode!=q.project.modes.end()&&mode->included&&mode->transfer&&isfinite(*mode->transfer)&&*mode->transfer>=0,"Включите режим в пакет и укажите неотрицательный коэффициент теплоотдачи режима.");
    require(q.project.geometry.inlet_mm==nullopt&&q.project.geometry.outlet_mm==nullopt&&q.project.geometry.stem_mm==nullopt,"В учебной геометрии МКЭ размеры патрубков и штока не поддерживаются.");
    require(!q.project.settings.tolerance_c||*q.project.settings.tolerance_c==0 || (controlled(q.project) && *q.project.settings.tolerance_c==0.01),"Допуск цели для контроля прогрева составляет 0 или 0,01 °C.");
    require(q.project.evaluation.target.region=="center_wall"&&q.project.evaluation.target.rule=="first_crossing","Для МКЭ выберите первое достижение целевой температуры в центре стенки.");
    require((!mode->start_c||abs(*mode->start_c-nir_steam_temperature(0))<1e-8)&&(!mode->end_c||*mode->end_c==497)&&(!mode->ramp_s||*mode->ramp_s==9000),"Измените температуру пара через таблицу в дополнительных настройках режима. Поля архивного линейного графика для МКЭ недоступны.");
    require(!q.project.settings.outer_transfer||*q.project.settings.outer_transfer==0,"Наружные поверхности модели МКЭ теплоизолированы.");
    require(q.duration_s<=9000 || (controlled(q.project) && !mode->boundaries.empty() && q.duration_s<=21000),
            "Расчет НИР ограничен 9000 с. Для шаблона контроля с таблицей доступно до 21000 с.");
    if(controlled(q.project)){
        require(!mode->boundaries.empty(),"Для управляемого прогрева задайте профиль среды.");
        require(q.max_step_s==q.output_interval_s && fmod(60.,q.max_step_s)==0 &&
                fmod(q.duration_s,q.max_step_s)==0,
                "Для контроля стенки выберите одинаковый шаг и интервал записи, на которые делятся минута и длительность (например, 15 с).");
    }
    if(!mode->boundaries.empty()){
        const auto issues=validate_boundaries(mode->boundaries,true);
        if(!issues.empty())throw invalid_argument(issues.front().message);
        for(const auto& b:mode->boundaries){
            if(b.region!="inner_wall"){
                require(b.type=="insulated","Для МКЭ наружная поверхность и торцы должны оставаться теплоизолированными.");
                continue;
            }
            require(b.type=="convection" && b.transfer==mode->transfer,"Для внутренней стенки задайте конвекцию и коэффициент теплоотдачи режима.");
            require(b.after_last=="hold" || *b.points.back().time_s>=q.duration_s,"Профиль пара заканчивается раньше расчета.");
            for(const auto& point:b.points){
                require(*point.temperature_c>=-273.15,"Температура среды ниже абсолютного нуля.");
                if(controlled(q.project))require(fmod(*point.time_s,q.max_step_s)==0,
                    "Для контроля стенки временные точки должны совпадать с шагами записи.");
            }
        }
    }
    const double extra=f.profile=="flange"?ceil(q.nr*f.flange_mm/(*q.project.geometry.outer_mm-*q.project.geometry.inner_mm)):0;
    const double storage=(q.nr+2+extra)*(q.nz+1);
    require(extra<=2000&&storage*(ceil(q.duration_s/q.output_interval_s)+1)<=16000000&&q.duration_s/q.output_interval_s<=(controlled(q.project)?2100:1000),"Слишком много данных для сохранения. Увеличьте интервал записи полей или уменьшите сетку.");
    require(q.duration_s/q.max_step_s<=1000000,"Слишком много шагов МКЭ. Увеличьте шаг по времени.");
}
double nir_steam_temperature(double t){return kernel::steam(t)[1];}
// Этот шаблон сохраняет исходные условия НИР для повторения эксперимента.
Project nir_project() {
    auto p=new_project("Учебная модель НИР");p.template_id="nir-p1-fem-v2";p.demonstration=true;p.fem=FemSettings{};
    p.geometry={112.5,159.8,189.2,47.3,{},{},{}};
    p.material={"Учебная сталь","Постоянные свойства из НИР; не паспорт оборудования",7700,514,45};p.initial_c=90;
    for(auto alpha:{600.,300.,150.}){auto mode=new_mode(alpha==600?"A":alpha==300?"B":"C");mode.transfer=alpha;mode.start_c=nir_steam_temperature(0);mode.end_c=497;mode.ramp_s=9000;mode.boundaries.clear();p.modes.push_back(mode);}
    p.settings.target_c=450;p.settings.tolerance_c=0;p.settings.max_duration_s=9000;
    p.settings.max_c=500;
    p.settings.max_delta_c=50;
    p.settings.max_rate_c_min=4;
    p.settings.source="Учебные пределы T и размаха, скорость и ΔT стенки";
    for(auto& rule:p.evaluation.criteria){
        rule.region=rule.quantity=="heating_rate"?"inner_wall":"whole_model";
        rule.interval="all";
        rule.equality="allow";
        rule.source=rule.quantity=="heating_rate"?"Базовая скорость нагрева":
                    rule.quantity=="max_temperature"?"Учебный предел 500 °C":"Учебный предел размаха по области 50 °C";
    }
    p.evaluation.target={"center_wall","first_crossing","Цель учебной модели НИР"};
    return p;
}
// В этом шаблоне сравниваем режимы с учётом скорости нагрева и перепада по стенке.
Project controlled_project() {
    Project p=nir_project();
    p.template_id="controlled-wall-v1";
    p.name="Прогрев с контролем стенки";
    p.fem->profile="flange";
    p.fem->alpha_initial=1560;
    p.settings.max_duration_s=21000;
    p.settings.target_c=497;
    p.settings.tolerance_c=0.01;
    p.evaluation.target.source="Прогрев середины стенки до температуры пара с допуском 0,01 °C";
    for(auto& mode:p.modes){
        mode.start_c.reset();mode.end_c.reset();mode.ramp_s.reset();
        mode.transfer=1560;
        mode.boundaries=new_boundaries();
        for(auto& face:mode.boundaries){
            face.type="insulated";
            face.source="Теплоизоляция по НИР";
        }
        auto& wall=mode.boundaries.front();
        wall.type="convection";wall.interpolation="linear";wall.jumps="reject";wall.after_last="hold";
        wall.transfer=mode.transfer;
        wall.source="Учебный профиль "+mode.name+", исходный α по SimInTech, ветвь Macro127";
        if(mode.name=="C"){
            mode.name+=" · Аварийный";
            wall.source="Учебный сценарий C для проверки превышения скорости и перепада";
            wall.points={{0.,90.},{120.,497.}};
        }else{
            // Задана температура среды. Температуру металла определяет решатель.
            const double factor=mode.name=="A"?.985:.65;
            mode.name+=mode.name=="A"?" · Оптимальный":" · Медленный";
            double medium=90;
            for(int t=0;t<=21000;t+=60){
                wall.points.push_back({double(t),medium});
                if(medium>=497)break;
                medium=min(497.,medium+factor*rate_limit(medium));
            }
        }
    }
    return p;
}
Json make_fem_mesh(const SolverRequest& q) {
    const auto c=fem_config(q);const size_t width=kernel::grid_width(c),layers=c.nz+1;
    Json points=Json::array(),active=Json::array(),triangles=Json::array();vector<double> r,z,weights(width*layers);
    auto index=[&](size_t id){return (id%width)*layers+id/width;};
    for(size_t i=0;i<width;++i)r.push_back(kernel::point(int(i),c).r);
    for(size_t j=0;j<layers;++j)z.push_back(kernel::z_coordinate(int(j),c));
    for(size_t i=0;i<width;++i)for(size_t j=0;j<layers;++j){points.push_back({r[i],z[j]});active.push_back(kernel::active_node(int(j*width+i),c));}
    auto triangle=[&](array<size_t,3> ids){for(auto& id:ids)id=index(id);triangles.push_back(ids);
        const auto a=points[ids[0]],b=points[ids[1]],d=points[ids[2]];
        const double area=abs((b[0].get<double>()-a[0].get<double>())*(d[1].get<double>()-a[1].get<double>())-(d[0].get<double>()-a[0].get<double>())*(b[1].get<double>()-a[1].get<double>()))/2;
        double sum=0;for(auto id:ids)sum+=points[id][0].get<double>();
        for(auto id:ids)weights[id]+=area*kernel::pi*(sum+points[id][0].get<double>())/6;
    };
    for(size_t j=0;j<size_t(c.nz);++j)for(size_t i=0;i<size_t(kernel::radial_cells(int(j),c));++i){size_t a=j*width+i,b=a+1,d=a+width,e=d+1;triangle({a,b,e});triangle({a,e,d});}
    return {{"radial_cells",width},{"axial_cells",layers},{"radial_divisions",q.nr},{"axial_divisions",q.nz},{"r_centers_m",r},{"z_centers_m",z},{"r_faces_m",r},{"z_faces_m",z},{"indexing","r*nz+z"},{"sampling","p1-nodes"},{"nodes_m",points},{"triangles",triangles},{"active",active},{"weights_m3",weights},{"base_outer_m",c.ro},{"probe_axial_index",kernel::extra_cells(c)?(kernel::band_begin(c)+kernel::band_end(c))/2:c.nz/2}};
}
SolverResult solve_fem(const SolverRequest& q,const function<bool(double)>& progress,const FrameObserver& preview){return run_fem(q,progress,preview);}
Json encode_fem_result(const SolverRequest& q,const SolverResult& r,int processes) {
    Json frames=Json::array();const auto& mask=r.fem_mesh.at("active");
    for(const auto& frame:r.frames){Json values=Json::array();for(size_t i=0;i<frame.temperature.size();++i)values.push_back(mask[i].get<bool>()?Json(frame.temperature[i]):Json(nullptr));frames.push_back({{"time_s",frame.time_s},{"temperature_c",values}});}
    Json j={{"format",processes?"lockingvalve-mpi-result":"lockingvalve-thermal-result"},{"schema_version",2},{"model",fem_model},{"solver_version",processes?"mpi-fem-2":"sequential-fem-2"},{"project_id",q.project.id},{"mode_id",q.mode_id},{"run_id",q.run_id},{"input_revision",q.input_revision},{"demonstration",q.project.demonstration},{"state","completed"},{"units",{{"coordinate","m"},{"time","s"},{"temperature","degC"}}},{"mesh",r.fem_mesh},{"steps",r.steps},{"compute_s",r.compute_s},{"stability_step_s",nullptr},{"frames",frames},{"nir_summary",r.fem_summary},{"nir_history",r.fem_history}};
    if(controlled(q.project)){
        const auto c=fem_config(q);
        j["heat_transfer"]={{"law","constant"},{"template",q.project.template_id},{"alpha_w_m2_k",c.alpha}};
    }
    if(processes)j["execution"]={{"implementation","mpi"},{"processes",processes},{"partition","axial-node-slabs"}};
    validate_fem_result(q,j,processes);return j;
}
// Проверяем, что сохранённое поле соответствует заданию, прежде чем передать его интерфейсу.
void validate_fem_result(const SolverRequest& q,const Json& j,int processes) {
    validate_fem_request(q);
    auto require=[](bool ok,const char* text){if(!ok)throw invalid_argument(text);};
    if(controlled(q.project)){
        const auto c=fem_config(q);
        require(j.at("heat_transfer")==Json({{"law","constant"},{"template",q.project.template_id},{"alpha_w_m2_k",c.alpha}}),
                "Incorrect constant heat transfer metadata");
    }else require(!j.contains("heat_transfer"),"Heat transfer law does not match the project");
    require(j.at("model")==fem_model&&j.at("schema_version")==2&&j.at("solver_version")== (processes?"mpi-fem-2":"sequential-fem-2")&&j.at("state")=="completed","Unsupported FEM result");
    require(j.at("format")==(processes?"lockingvalve-mpi-result":"lockingvalve-thermal-result"),"Invalid FEM implementation");
    require(j.at("project_id")==q.project.id&&j.at("mode_id")==q.mode_id&&j.at("run_id")==q.run_id&&j.at("input_revision")==q.input_revision&&j.at("demonstration")==q.project.demonstration,"FEM result does not match input snapshot");
    require(j.at("units")==Json({{"coordinate","m"},{"time","s"},{"temperature","degC"}})&&j.at("mesh")==make_fem_mesh(q),"FEM mesh or units do not match input snapshot");
    if(processes)require(valid_partition(q,processes)&&j.at("execution")==Json({{"implementation","mpi"},{"processes",processes},{"partition","axial-node-slabs"}}),"Invalid FEM MPI metadata");
    require(j.at("compute_s").is_number()&&isfinite(j.at("compute_s").get<double>())&&j.at("compute_s")>=0&&j.at("steps").is_number_unsigned()&&j.at("steps")>0,"Invalid FEM timing or step count");
    const auto& frames=j.at("frames");const auto& active=j.at("mesh").at("active");
    require(frames.size()==size_t(ceil(q.duration_s/q.output_interval_s))+1,"Incomplete FEM output time axis");
    for(size_t f=0;f<frames.size();++f){require(abs(frames[f].at("time_s").get<double>()-min(q.duration_s,f*q.output_interval_s))<1e-8,"Invalid FEM output time");const auto& values=frames[f].at("temperature_c");require(values.size()==active.size(),"Invalid FEM field size");
        // Вне контура выступа ячейки массива пусты. Нулевая температура означала бы реальный узел.
        for(size_t i=0;i<active.size();++i){if(!active[i].get<bool>()){require(values[i].is_null(),"Inactive FEM node contains a temperature");continue;}require(values[i].is_number()&&isfinite(values[i].get<double>()),"Non-finite FEM temperature");if(f==0)require(values[i]==*q.project.initial_c,"Invalid FEM initial field");}}
    const auto& summary=j.at("nir_summary");const auto& history=j.at("nir_history");
    require(summary.at("target_center_C")==*q.project.settings.target_c&&summary.at("processes")== (processes?processes:1),"FEM summary does not match request");
    require(summary.at("nodes")==size_t(count(active.begin(),active.end(),Json(true)))&&summary.at("storage_nodes")==active.size()&&summary.at("triangles")==j.at("mesh").at("triangles").size(),"Invalid physical FEM mesh counts");
    double previous=-1,previousCenter=*q.project.initial_c,peakDifference=0,peakRate=0;optional<double> target;
    for(const auto& row:history){double time=row.at("time_s"),center=row.at("center_c");require(isfinite(time)&&time>=0&&time>previous&&time<=q.duration_s,"Invalid FEM history time");
        for(auto name:{"minimum_c","maximum_c","center_c","inner_c","outer_c","wall_difference_c"})require(row.at(name).is_number()&&isfinite(row.at(name).get<double>()),"Non-finite FEM history");
        require(abs(row.at("wall_difference_c").get<double>()-abs(row.at("inner_c").get<double>()-row.at("outer_c").get<double>()))<1e-7,"Inconsistent wall difference");
        peakDifference=max(peakDifference,row.at("wall_difference_c").get<double>());
        if(time<60)require(row.at("inner_rate_c_min").is_null(),"Rate requires a 60-second interval");
        else{require(row.at("inner_rate_c_min").is_number()&&isfinite(row.at("inner_rate_c_min").get<double>()),"Invalid FEM rate");peakRate=max(peakRate,row.at("inner_rate_c_min").get<double>());}
        const double threshold=*q.project.settings.target_c-q.project.settings.tolerance_c.value_or(0.);
        // Момент достижения цели уточняем линейной интерполяцией между соседними отсчётами.
        if(!target&&center>=threshold)target=time==0?0:previous+(time-previous)*(threshold-previousCenter)/(center-previousCenter);
        previous=time;previousCenter=center;
    }
    require(!history.empty()&&history.front().at("time_s")==0&&abs(previous-q.duration_s)<1e-8,"Incomplete FEM history interval");
    require(abs(summary.at("peak_wall_delta_C").get<double>()-peakDifference)<1e-7&&summary.at("target_reached")==target.has_value(),"Inconsistent FEM summary");
    if(target)require(summary.at("target_time_s").is_number()&&abs(summary.at("target_time_s").get<double>()-*target)<1e-6,"Incorrect target time");else require(summary.at("target_time_s").is_null(),"Missing target time is not zero");
    if(q.duration_s>=60)require(summary.at("max_inner_rate_C_min").is_number()&&abs(summary.at("max_inner_rate_C_min").get<double>()-peakRate)<1e-7,"Incorrect peak heating rate");else require(summary.at("max_inner_rate_C_min").is_null(),"Unavailable rate is not zero");
    require(j.at("nir_summary").at("status")=="completed"&&j.at("nir_summary").at("time_steps")==j.at("steps")&&j.at("nir_history").size()==j.at("steps").get<size_t>()+1,"Incomplete FEM history");
}
}
