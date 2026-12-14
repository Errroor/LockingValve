// Направляет последовательное задание в нужный решатель. Для МКЭ вызывает solve_fem, для
// воспроизведения старых проектов оставляет конечно-объёмную схему.
// Также проверяет формат задания и полученного результата.

#include "lockingvalve/solver.hpp"
#include "lockingvalve/fem.hpp"
#include <algorithm>
#include <chrono>
#include <cmath>
#include <limits>
#include "lockingvalve/constants.hpp"
#include <set>
#include <stdexcept>

namespace lockingvalve {
using namespace std;

namespace {
void require(bool ok,const char* message){if(!ok)throw invalid_argument(message);}
void positive(double value){require(isfinite(value)&&value>0,"Expected a finite positive thermal or mesh value");}
const HeatingMode& mode_of(const SolverRequest& q){auto it=find_if(q.project.modes.begin(),q.project.modes.end(),[&](auto& m){return m.id==q.mode_id;});require(it!=q.project.modes.end(),"Selected mode does not exist");return *it;}
const BoundaryCondition& boundary_of(const HeatingMode& mode,const char* region){auto it=find_if(mode.boundaries.begin(),mode.boundaries.end(),[&](auto& b){return b.region==region;});require(it!=mode.boundaries.end(),"A boundary is missing");return *it;}
array<const BoundaryCondition*,4> boundaries_of(const HeatingMode& mode){return {&boundary_of(mode,"inner_wall"),&boundary_of(mode,"outer_wall"),&boundary_of(mode,"z_min"),&boundary_of(mode,"z_max")};}
void request_valid(const SolverRequest& q){
    if(q.project.fem){validate_fem_request(q);return;}
    require(!q.run_id.empty()&&!q.input_revision.empty(),"Run identity and input revision are required");
    require(validate(q.project).empty(),"Model inputs must pass validation before calculation");
    require(q.nr>0&&q.nz>0&&q.nr<=1000000/q.nz,"Mesh exceeds the limit of 1000000 cells");
    positive(q.duration_s);positive(q.max_step_s);positive(q.output_interval_s);
    require(q.duration_s/q.output_interval_s<=1000.,"Too many output frames");
    require(double(q.nr)*double(q.nz)*(ceil(q.duration_s/q.output_interval_s)+1)<=16000000.,"Output exceeds the limit of 16000000 temperatures");
    auto& mode=mode_of(q);require(mode.included,"Selected mode is excluded from the package");
    require(validate_boundaries(mode.boundaries,true).empty(),"Boundary conditions are incomplete or invalid");
    for(auto b:boundaries_of(mode))if(b->type!="insulated")require(b->after_last!="stop"||q.duration_s<=*b->points.back().time_s,"A boundary profile stops before the requested duration");
}
void keys(const Json& j,initializer_list<const char*> names){require(j.is_object()&&j.size()==names.size(),"Missing or unknown solver fields");for(auto name:names)require(j.contains(name),"Missing solver field");}
string str(const Json& j){require(j.is_string(),"Expected a solver string");return j.get<string>();}
double number(const Json& j){require(j.is_number(),"Expected a solver number");double value=j.get<double>();require(isfinite(value),"Non-finite solver number");return value;}
size_t count(const Json& j){require(j.is_number_integer()&&j>0&&j<=1000000,"Invalid mesh cell count");return j.get<size_t>();}
}
Mesh make_mesh(GeometrySI g,size_t nr,size_t nz){
    positive(g.inner_m);positive(g.outer_m);positive(g.length_m);require(g.outer_m>g.inner_m,"Outer radius must exceed inner radius");
    require(nr>0&&nz>0&&nr<=1000000/nz,"Invalid or oversized mesh");Mesh m;m.nr=nr;m.nz=nz;m.dr=(g.outer_m-g.inner_m)/nr;m.dz=g.length_m/nz;positive(m.dr);positive(m.dz);
    for(size_t i=0;i<=nr;++i)m.r_faces.push_back(i==nr?g.outer_m:g.inner_m+i*m.dr);
    for(size_t j=0;j<=nz;++j)m.z_faces.push_back(j==nz?g.length_m:j*m.dz);
    for(size_t i=0;i<nr;++i){m.r_centers.push_back(g.inner_m+(i+.5)*m.dr);double section=lockingvalve::pi*(m.r_faces[i+1]-m.r_faces[i])*(m.r_faces[i+1]+m.r_faces[i]);double volume=section*m.dz;positive(volume);for(size_t j=0;j<nz;++j)m.volumes.push_back(volume);}
    for(size_t j=0;j<nz;++j)m.z_centers.push_back((j+.5)*m.dz);
    return m;
}
// Коэффициенты постоянной сетки вычисляем заранее и используем на каждом шаге.
ThermalOperator::ThermalOperator(const Mesh& m,ThermalProperties p,const array<FaceCondition,4>& boundaries,size_t radial_begin,size_t radial_end):stability_step_(numeric_limits<double>::infinity()){
    positive(p.density);positive(p.heat_capacity);positive(p.conductivity);
    require(m.nr>0&&m.nz>0&&m.nr<=1000000/m.nz&&m.volumes.size()==m.nr*m.nz&&m.r_faces.size()==m.nr+1,"Malformed mesh");
    positive(m.dr);positive(m.dz);
    for(auto& b:boundaries){require(b.type=="insulated"||b.type=="convection"||b.type=="temperature","Unknown boundary type");if(b.type=="convection")positive(b.transfer);}
    if(radial_end==size_t(-1))radial_end=m.nr;
    require(radial_begin<radial_end&&radial_end<=m.nr,"Invalid radial partition");first_=radial_begin*m.nz;total_=m.nr*m.nz;nz_=m.nz;
    cells_.resize((radial_end-radial_begin)*m.nz);
    for(size_t i=radial_begin;i<radial_end;++i)for(size_t j=0;j<m.nz;++j){auto k=m.index(i,j);auto& c=cells_[k-first_];c.mass=p.density*p.heat_capacity*m.volumes[k];positive(c.mass);
        const double section=m.volumes[k]/m.dz;
        array<double,4> area={2*lockingvalve::pi*m.r_faces[i]*m.dz,2*lockingvalve::pi*m.r_faces[i+1]*m.dz,section,section};
        c.neighbor={i?ptrdiff_t(m.index(i-1,j)):-1,i+1<m.nr?ptrdiff_t(m.index(i+1,j)):-1,j?ptrdiff_t(m.index(i,j-1)):-1,j+1<m.nz?ptrdiff_t(m.index(i,j+1)):-1};
        for(int side=0;side<4;++side){double distance=side<2?m.dr:m.dz;double conductance=0;
            if(c.neighbor[side]>=0)conductance=p.conductivity*area[side]/distance;
            else if(boundaries[side].type=="temperature")conductance=p.conductivity*area[side]/(distance*.5);
            else if(boundaries[side].type=="convection")conductance=area[side]/(distance*.5/p.conductivity+1/boundaries[side].transfer);
            require(isfinite(conductance)&&conductance>=0,"Thermal conductance overflow");c.conductance[side]=conductance;c.sum+=conductance;
        }
        require(isfinite(c.sum),"Thermal conductance sum overflow");if(c.sum>0)stability_step_=min(stability_step_,.8*c.mass/c.sum);
    }
    require(stability_step_>0,"Stability limit underflow");
}
void ThermalOperator::advance(const vector<double>& old,vector<double>& next,double dt,const array<double,4>& temperatures)const{
    require(first_==0&&cells_.size()==total_,"Partitioned operator requires halo rows");advance_impl(old,next,dt,temperatures,0);
}
void ThermalOperator::advance_halo(const vector<double>& old,vector<double>& next,double dt,const array<double,4>& temperatures)const{advance_impl(old,next,dt,temperatures,nz_);}
// Смещение учитывает крайние ряды соседних процессов в буфере старых температур.
void ThermalOperator::advance_impl(const vector<double>& old,vector<double>& next,double dt,const array<double,4>& temperatures,size_t padding)const{
    require(old.size()==cells_.size()+2*padding&&next.size()==cells_.size()&&old.data()!=next.data(),"Invalid temperature buffers");positive(dt);require(dt<=stability_step_*(1+1e-12),"Time step exceeds the stability limit");
    for(double temperature:old)require(isfinite(temperature),"Non-finite input temperature");
    for(double temperature:temperatures)require(isfinite(temperature),"Non-finite boundary temperature");
    for(size_t k=0;k<cells_.size();++k){auto& c=cells_[k];double flux=0;for(int side=0;side<4;++side)if(c.conductance[side])flux+=c.conductance[side]*((c.neighbor[side]<0?temperatures[side]:old[size_t(c.neighbor[side]-ptrdiff_t(first_)+ptrdiff_t(padding))])-old[k+padding]);
        next[k]=old[k+padding]+dt/c.mass*flux;require(isfinite(next[k]),"Temperature overflow during calculation");}
}
double profile_temperature(const BoundaryCondition& b,double time){
    require(isfinite(time)&&time>=0,"Invalid profile time");require(b.type!="insulated"&&!b.points.empty(),"Temperature profile is missing");
    require(b.interpolation=="linear"||b.interpolation=="previous","Interpolation is unspecified");
    for(size_t i=0;i<b.points.size();++i){auto& point=b.points[i];require(point.time_s&&point.temperature_c&&isfinite(*point.time_s)&&isfinite(*point.temperature_c)&&*point.time_s>=0,"Invalid profile point");if(i)require(*point.time_s>*b.points[i-1].time_s,"Profile time must strictly increase");}
    if(time>*b.points.back().time_s){require(b.after_last=="hold","Profile ends before requested time");return *b.points.back().temperature_c;}
    auto upper=upper_bound(b.points.begin(),b.points.end(),time,[](double t,const TimePoint& p){return t<*p.time_s;});
    require(upper!=b.points.begin(),"Time precedes the first profile point");auto& left=*(upper-1);if(upper==b.points.end()||b.interpolation=="previous")return *left.temperature_c;
    double fraction=(time-*left.time_s)/(*upper->time_s-*left.time_s);return (1-fraction)**left.temperature_c+fraction**upper->temperature_c;
}
// Модель проекта определяет выбор между МКЭ и архивной схемой конечных объёмов.
SolverResult solve_sequential(const SolverRequest& q,const function<bool(double)>& progress,const FrameObserver& preview){
    if(q.project.fem)return solve_fem(q,progress,preview);
    request_valid(q);auto& mode=mode_of(q);auto boundaries=boundaries_of(mode);SolverResult result;result.mesh=make_mesh(geometry_si(q.project),q.nr,q.nz);
    auto& material=q.project.material;array<FaceCondition,4> conditions;for(int i=0;i<4;++i)conditions[i]={boundaries[i]->type,boundaries[i]->transfer.value_or(0)};
    ThermalOperator op(result.mesh,{*material.density,*material.heat_capacity,*material.conductivity},conditions);result.stability_step_s=op.stability_step();
    vector<double> current(q.nr*q.nz,*q.project.initial_c),next(current.size());result.frames.push_back({0,current});double time=0;
    size_t outputIndex=1;double nextOutput=min(q.duration_s,q.output_interval_s);
    if(progress&&!progress(0))throw SolverCancelled();
    while(time<q.duration_s){
        double target=nextOutput;for(auto b:boundaries)if(b->type!="insulated")for(auto& point:b->points)if(*point.time_s>time)target=min(target,*point.time_s);
        double dt=min({q.max_step_s,op.stability_step(),target-time});require(dt>0&&time+dt>time,"Time step is too small to advance");require(result.steps<5000000,"Calculation exceeds 5000000 time steps");
        auto started=chrono::steady_clock::now();array<double,4> values{};for(int i=0;i<4;++i)if(boundaries[i]->type!="insulated")values[i]=profile_temperature(*boundaries[i],time);op.advance(current,next,dt,values);current.swap(next);
        result.compute_s+=chrono::duration<double>(chrono::steady_clock::now()-started).count();time=dt==target-time?target:time+dt;++result.steps;
        if(time==nextOutput){result.frames.push_back({time,current});++outputIndex;nextOutput=min(q.duration_s,outputIndex*q.output_interval_s);}
        if(progress&&(result.steps%100==0||time==q.duration_s)&&!progress(time/q.duration_s))throw SolverCancelled();
    }
    return result;
}
Json encode_request(const SolverRequest& q){request_valid(q);return {{"format","lockingvalve-solver-request"},{"schema_version",1},{"model",q.project.fem?fem_model:thermal_model},{"project",encode(q.project)},{"mode_id",q.mode_id},{"run_id",q.run_id},{"input_revision",q.input_revision},{"mesh",{{"radial_cells",q.nr},{"axial_cells",q.nz}}},{"time",{{"duration_s",q.duration_s},{"max_step_s",q.max_step_s},{"output_interval_s",q.output_interval_s}}}};}
SolverRequest decode_request(const Json& j){
    keys(j,{"format","schema_version","model","project","mode_id","run_id","input_revision","mesh","time"});require(j.at("format")=="lockingvalve-solver-request"&&j.at("schema_version").is_number_integer()&&j.at("schema_version")==1&&(j.at("model")==thermal_model||j.at("model")==fem_model),"Unsupported solver request version or model");
    SolverRequest q;q.project=decode(j.at("project"));require(j.at("model")== (q.project.fem?fem_model:thermal_model),"Request model and project disagree");q.mode_id=str(j.at("mode_id"));q.run_id=str(j.at("run_id"));q.input_revision=str(j.at("input_revision"));auto& m=j.at("mesh");keys(m,{"radial_cells","axial_cells"});q.nr=count(m.at("radial_cells"));q.nz=count(m.at("axial_cells"));auto& t=j.at("time");keys(t,{"duration_s","max_step_s","output_interval_s"});q.duration_s=number(t.at("duration_s"));q.max_step_s=number(t.at("max_step_s"));q.output_interval_s=number(t.at("output_interval_s"));request_valid(q);return q;
}
Json encode_result(const SolverRequest& q,const SolverResult& result){
    if(q.project.fem)return encode_fem_result(q,result);
    require(result.mesh.nr==q.nr&&result.mesh.nz==q.nz&&result.steps>0&&isfinite(result.compute_s)&&result.compute_s>=0,"Invalid result metadata");
    require(result.frames.size()>=2&&result.frames.front().time_s==0&&result.frames.back().time_s==q.duration_s,"Incomplete result cannot be completed");Json frames=Json::array();double previous=-1;for(auto& f:result.frames){require(isfinite(f.time_s)&&f.time_s>previous&&f.time_s<=q.duration_s,"Invalid result time axis");previous=f.time_s;require(f.temperature.size()==result.mesh.nr*result.mesh.nz,"Invalid result frame size");for(double t:f.temperature)require(isfinite(t),"Non-finite result temperature");frames.push_back({{"time_s",f.time_s},{"temperature_c",f.temperature}});}
    return {{"format","lockingvalve-thermal-result"},{"schema_version",1},{"model",thermal_model},{"solver_version","sequential-fvm-1"},{"project_id",q.project.id},{"mode_id",q.mode_id},{"run_id",q.run_id},{"input_revision",q.input_revision},{"demonstration",q.project.demonstration},{"state","completed"},{"units",{{"coordinate","m"},{"time","s"},{"temperature","degC"}}},{"mesh",{{"radial_cells",result.mesh.nr},{"axial_cells",result.mesh.nz},{"r_faces_m",result.mesh.r_faces},{"z_faces_m",result.mesh.z_faces},{"r_centers_m",result.mesh.r_centers},{"z_centers_m",result.mesh.z_centers},{"indexing","r*nz+z"}}},{"steps",result.steps},{"compute_s",result.compute_s},{"stability_step_s",isfinite(result.stability_step_s)?Json(result.stability_step_s):Json(nullptr)},{"frames",frames}};
}
Json encode_mpi_result(const SolverRequest& q,const SolverResult& result,int processes){
    if(q.project.fem)return encode_fem_result(q,result,processes);
    require(processes>=1&&processes<=64&&size_t(processes)<=q.nr,"Invalid MPI process count");auto j=encode_result(q,result);j["format"]="lockingvalve-mpi-result";j["solver_version"]="mpi-fvm-1";j["execution"]={{"implementation","mpi"},{"processes",processes},{"partition","radial-slabs"}};return j;
}
void validate_mpi_result(const SolverRequest& q,const Json& j,int processes){
    if(q.project.fem){validate_fem_result(q,j,processes);return;}
    require(processes>=1&&processes<=64&&size_t(processes)<=q.nr,"Invalid MPI process count");require(j.at("format")=="lockingvalve-mpi-result"&&j.at("solver_version")=="mpi-fvm-1"&&j.at("execution").at("processes").is_number_integer()&&j.at("execution")==Json({{"implementation","mpi"},{"processes",processes},{"partition","radial-slabs"}}),"Unexpected MPI execution metadata");
    auto normalized=j;normalized.erase("execution");normalized["format"]="lockingvalve-thermal-result";normalized["solver_version"]="sequential-fvm-1";validate_result(q,normalized);
}
void apply_teaching_conditions(Project& p){
    require(p.demonstration,"Teaching conditions require an explicit demonstration project");auto modes=p.modes;for(auto& mode:modes){require(mode.start_c&&mode.end_c&&mode.ramp_s&&*mode.ramp_s>0&&mode.transfer&&p.settings.environment_c&&p.settings.outer_transfer,"Teaching profile values are incomplete");
        mode.boundaries=new_boundaries();for(auto& b:mode.boundaries){b.source="Teaching example: annular wall, unverified physical parameters";b.type="insulated";}
        auto& inner=mode.boundaries[0];inner.type="convection";inner.transfer=mode.transfer;inner.interpolation="linear";inner.jumps="reject";inner.after_last="hold";inner.points={{0,mode.start_c},{mode.ramp_s,mode.end_c}};
        auto& outer=mode.boundaries[1];outer.type="convection";outer.transfer=p.settings.outer_transfer;outer.interpolation="linear";outer.jumps="reject";outer.after_last="hold";outer.points={{0,p.settings.environment_c}};
    }
    p.modes=move(modes);
}
void validate_result(const SolverRequest& q,const Json& j){
    if(q.project.fem){validate_fem_result(q,j);return;}
    request_valid(q);keys(j,{"format","schema_version","model","solver_version","project_id","mode_id","run_id","input_revision","demonstration","state","units","mesh","steps","compute_s","stability_step_s","frames"});
    require(j.at("format")=="lockingvalve-thermal-result"&&j.at("schema_version").is_number_integer()&&j.at("schema_version")==1&&j.at("model")==thermal_model&&j.at("solver_version")=="sequential-fvm-1"&&j.at("state")=="completed","Unsupported thermal result");
    require(j.at("project_id")==q.project.id&&j.at("mode_id")==q.mode_id&&j.at("run_id")==q.run_id&&j.at("input_revision")==q.input_revision&&j.at("demonstration").is_boolean()&&j.at("demonstration")==q.project.demonstration,"Result does not match the input snapshot");
    require(j.at("units")==Json({{"coordinate","m"},{"time","s"},{"temperature","degC"}}),"Invalid thermal result units");
    auto mesh=make_mesh(geometry_si(q.project),q.nr,q.nz);Json expected={{"radial_cells",mesh.nr},{"axial_cells",mesh.nz},{"r_faces_m",mesh.r_faces},{"z_faces_m",mesh.z_faces},{"r_centers_m",mesh.r_centers},{"z_centers_m",mesh.z_centers},{"indexing","r*nz+z"}};require(j.at("mesh")==expected,"Result mesh does not match the input snapshot");
    require(j.at("steps").is_number_integer()&&j.at("steps")>0&&j.at("steps")<=5000000&&number(j.at("compute_s"))>=0,"Invalid solver timing or step count");if(!j.at("stability_step_s").is_null())positive(number(j.at("stability_step_s")));
    auto& frames=j.at("frames");size_t expectedCount=size_t(ceil(q.duration_s/q.output_interval_s))+1;require(frames.is_array()&&frames.size()==expectedCount,"Incomplete result frames");
    for(size_t i=0;i<frames.size();++i){auto& frame=frames[i];keys(frame,{"time_s","temperature_c"});require(number(frame.at("time_s"))==min(q.duration_s,i*q.output_interval_s),"Invalid result time axis");auto& values=frame.at("temperature_c");require(values.is_array()&&values.size()==q.nr*q.nz,"Invalid temperature field size");for(auto& value:values){auto temperature=number(value);if(i==0)require(temperature==*q.project.initial_c,"Initial field does not match the input snapshot");}}
}
}
