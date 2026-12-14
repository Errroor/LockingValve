// Создаёт, проверяет, загружает и сохраняет проект. Отвечает за соответствие полей JSON структурам
// данных приложения.

#include "lockingvalve/project.hpp"
#include <algorithm>
#include <cmath>
#include <fstream>
#include <iomanip>
#include <random>
#include <set>
#include <sstream>
#include <stdexcept>
#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif

namespace lockingvalve {
using namespace std;

namespace {
void require(bool ok, const string& message) {
    if (!ok) throw invalid_argument(message);
}
void keys(const Json& j, initializer_list<const char*> expected) {
    require(j.is_object(), "Expected an object");
    require(j.size() == expected.size(), "Missing or unknown object fields");
    for (auto key : expected) require(j.contains(key), string("Missing field: ")+key);
}
string str(const Json& j) {
    require(j.is_string(), "Expected a string");
    return j.get<string>();
}
bool flag(const Json& j) {
    require(j.is_boolean(), "Expected a boolean");
    return j.get<bool>();
}
optional<double> number(const Json& j) {
    if (j.is_null()) return {};
    require(j.is_number(), "Expected a finite number or null");
    auto x=j.get<double>();
    require(isfinite(x), "Non-finite number");
    return x;
}
Json value(optional<double> x) {
    if (!x) return nullptr;
    require(isfinite(*x), "Cannot encode a non-finite number");
    return *x;
}
bool meaningful(const string& s) { return s.find_first_not_of(" \t\r\n")!=string::npos; }
// Разным проектам и режимам нужны собственные идентификаторы даже при одинаковых названиях.
string unique_id() {
    random_device random;
    ostringstream s;
    s<<hex<<setfill('0');
    for (int i=0;i<4;++i) s<<setw(8)<<random();
    return s.str();
}
Json units(int version=2) {
    Json u={{"length","mm"},{"temperature","degC"},{"density","kg/m3"},
            {"heat_capacity","J/(kg*K)"},{"conductivity","W/(m*K)"}};
    if(version>=2){u["time"]="s";u["heat_transfer"]="W/(m2*K)";u["heating_rate"]="degC/min";}
    return u;
}
void metadata(const Project& p) {
    require(meaningful(p.id), "Empty project identifier");
    if(p.fem)require(isfinite(p.fem->flange_mm)&&isfinite(p.fem->alpha_initial)&&isfinite(p.fem->tolerance),"Non-finite FEM setting");
    require(meaningful(p.name), "Empty project name");
    require(p.template_id!="constant-alpha-v1","Этот шаблон больше не поддерживается. Откройте шаблон НИР или «Контроль прогрева».");
    require(meaningful(p.template_id) && p.template_version>0, "Invalid template");
    require(p.template_id!="demo-dn180" || p.demonstration, "Demo template requires demonstration flag");
}
}
Project new_project(string name) {
    Project p; p.id=unique_id(); p.name=move(name);p.evaluation=new_evaluation(); metadata(p); return p;
}
Project demo_project() {
    auto p=new_project("Demo DN 180"); p.template_id="demo-dn180"; p.demonstration=true;
    p.geometry={120.,260.,480.,140.,180.,180.,55.};
    p.material={"15X1M1F","Figma demo, unverified",7800.,520.,35.};
    p.initial_c=25.;
    for(auto name:{"A – Быстрый","B – Сбалансированный","C – Щадящий"})p.modes.push_back(new_mode(name));
    p.modes[0].start_c=25.;p.modes[0].end_c=550.;p.modes[0].ramp_s=28.*60;p.modes[0].transfer=920.;
    p.modes[1].start_c=25.;p.modes[1].end_c=535.;p.modes[1].ramp_s=42.*60;p.modes[1].transfer=850.;
    p.modes[2].start_c=25.;p.modes[2].end_c=520.;p.modes[2].ramp_s=58.*60;p.modes[2].transfer=720.;
    p.settings={25.,15.,500.,5.,90.*60,550.,60.,5.,"Figma demo, unverified"};
    return p;
}
HeatingMode new_mode(string name){HeatingMode m;m.id=unique_id();m.name=move(name);m.boundaries=new_boundaries();return m;}
vector<Problem> validate(const Project& p) {
    vector<Problem> out;
    auto add=[&](string f,string m){out.push_back({move(f),move(m)});};
    if(!meaningful(p.id))add("project_id","Project identifier is required");
    if(!meaningful(p.name))add("name","Project name is required");
    auto check=[&](optional<double> n,const char* f,bool positive=true){
        if(!n)add(f,"Required value is missing");
        else if(!isfinite(*n))add(f,"Value must be finite");
        else if(positive && *n<=0)add(f,"Value must be positive");
    };
    auto& g=p.geometry;
    check(g.inner_mm,"inner_radius_mm");check(g.outer_mm,"outer_radius_mm");check(g.length_mm,"length_mm");
    if(g.inner_mm&&g.outer_mm&&*g.outer_mm<=*g.inner_mm)add("outer_radius_mm","Outer radius must exceed inner radius");
    if(g.wall_mm){
        check(g.wall_mm,"wall_mm");
        if(g.inner_mm&&g.outer_mm&&isfinite(*g.wall_mm)&&isfinite(*g.inner_mm)&&isfinite(*g.outer_mm)){
            auto expected=*g.outer_mm-*g.inner_mm;
            if(abs(expected-*g.wall_mm)>1e-9*max({1.,abs(expected),abs(*g.wall_mm)}))
                add("wall_mm","Wall must equal outer radius minus inner radius");
        }
    }
    if(!meaningful(p.material.id))add("material.id","Material identifier is required");
    if(!meaningful(p.material.source))add("material.source","Property source is required");
    check(p.material.density,"density_kg_m3");check(p.material.heat_capacity,"heat_capacity_j_kg_k");
    check(p.material.conductivity,"conductivity_w_m_k");check(p.initial_c,"initial_temperature_c",false);
    for(auto [v,k]:{pair{g.inlet_mm,"inlet_mm"},pair{g.outlet_mm,"outlet_mm"},pair{g.stem_mm,"stem_mm"}})
        if(v)check(v,k);
    return out;
}
GeometrySI geometry_si(const Project& p) {
    require(validate(p).empty(),"Project must pass validation before SI conversion");
    return {*p.geometry.inner_mm/1000.,*p.geometry.outer_mm/1000.,*p.geometry.length_mm/1000.};
}
Json encode(const Project& p) {
    metadata(p);
    Json modes=Json::array();
    set<string> ids;
    for(auto& m:p.modes){
        require(meaningful(m.id)&&ids.insert(m.id).second,"Invalid or repeated mode identifier");
        modes.push_back({{"id",m.id},{"name",m.name},{"start_c",value(m.start_c)},{"end_c",value(m.end_c)},
            {"ramp_s",value(m.ramp_s)},{"transfer_w_m2_k",value(m.transfer)},{"included",m.included},{"boundaries",encode_boundaries(m.boundaries)}});
    }
    Json encoded={{"format","lockingvalve-project"},{"schema_version",4},{"project_id",p.id},{"name",p.name},
        {"template",{{"id",p.template_id},{"version",p.template_version}}},{"demonstration",p.demonstration},
        {"model","axisymmetric-2d"},{"units",units()},
        {"geometry",{{"inner_radius_mm",value(p.geometry.inner_mm)},{"outer_radius_mm",value(p.geometry.outer_mm)},
          {"length_mm",value(p.geometry.length_mm)},{"wall_mm",value(p.geometry.wall_mm)},
          {"inlet_mm",value(p.geometry.inlet_mm)},{"outlet_mm",value(p.geometry.outlet_mm)},{"stem_mm",value(p.geometry.stem_mm)}}},
        {"material",{{"id",p.material.id},{"source",p.material.source},{"density_kg_m3",value(p.material.density)},
          {"heat_capacity_j_kg_k",value(p.material.heat_capacity)},{"conductivity_w_m_k",value(p.material.conductivity)}}},
        {"initial_temperature_c",value(p.initial_c)}, {"modes",modes},
        {"settings",{{"environment_c",value(p.settings.environment_c)},{"outer_transfer_w_m2_k",value(p.settings.outer_transfer)},
          {"target_c",value(p.settings.target_c)},{"tolerance_c",value(p.settings.tolerance_c)},
          {"max_duration_s",value(p.settings.max_duration_s)},{"max_c",value(p.settings.max_c)},
          {"max_delta_c",value(p.settings.max_delta_c)},{"max_rate_c_min",value(p.settings.max_rate_c_min)},
          {"source",p.settings.source}}},{"evaluation",encode_evaluation(p.evaluation)}};
    if(p.fem){const auto& f=*p.fem;encoded["schema_version"]=5;encoded["fem"]={{"profile",f.profile},{"flange_mm",f.flange_mm},{"alpha_initial",f.alpha_initial},{"tolerance",f.tolerance},{"max_iterations",f.max_iterations}};}
    return encoded;
}
Project decode(const Json& j) {
    require(j.is_object()&&j.contains("schema_version")&&j.at("schema_version").is_number_integer(),"Missing schema version");
    require(j.at("schema_version")==1||j.at("schema_version")==2||j.at("schema_version")==3||j.at("schema_version")==4||j.at("schema_version")==5,"Unsupported schema version");
    const int version=j.at("schema_version").get<int>();
    if(version==1)keys(j,{"format","schema_version","project_id","name","template","demonstration","model","units","geometry","material","initial_temperature_c"});
    else if(version<4)keys(j,{"format","schema_version","project_id","name","template","demonstration","model","units","geometry","material","initial_temperature_c","modes","settings"});
    else if(version==4)keys(j,{"format","schema_version","project_id","name","template","demonstration","model","units","geometry","material","initial_temperature_c","modes","settings","evaluation"});
    if(version==5)keys(j,{"format","schema_version","project_id","name","template","demonstration","model","units","geometry","material","initial_temperature_c","modes","settings","evaluation","fem"});
    require(j.at("format")=="lockingvalve-project","Unsupported project format");
    require(j.at("model")=="axisymmetric-2d","Unsupported model");
    require(j.at("units")==units(version),"Unsupported or missing units");
    auto& t=j.at("template");keys(t,{"id","version"});
    require(t.at("version").is_number_integer(),"Invalid template version");
    Project p; p.id=str(j.at("project_id"));p.name=str(j.at("name"));
    p.template_id=str(t.at("id"));p.template_version=t.at("version").get<int>();
    p.demonstration=flag(j.at("demonstration"));
    if(version==5){const auto& f=j.at("fem");keys(f,{"profile","flange_mm","alpha_initial","tolerance","max_iterations"});p.fem=FemSettings{str(f.at("profile")),number(f.at("flange_mm")).value(),number(f.at("alpha_initial")).value(),number(f.at("tolerance")).value(),f.at("max_iterations").get<int>()};}
    auto& g=j.at("geometry");
    if(version==1)keys(g,{"inner_radius_mm","outer_radius_mm","length_mm","wall_mm"});
    else keys(g,{"inner_radius_mm","outer_radius_mm","length_mm","wall_mm","inlet_mm","outlet_mm","stem_mm"});
    p.geometry={number(g.at("inner_radius_mm")),number(g.at("outer_radius_mm")),number(g.at("length_mm")),number(g.at("wall_mm")),{},{},{}};
    if(version>=2){p.geometry.inlet_mm=number(g.at("inlet_mm"));p.geometry.outlet_mm=number(g.at("outlet_mm"));p.geometry.stem_mm=number(g.at("stem_mm"));}
    auto& m=j.at("material");keys(m,{"id","source","density_kg_m3","heat_capacity_j_kg_k","conductivity_w_m_k"});
    p.material={str(m.at("id")),str(m.at("source")),number(m.at("density_kg_m3")),number(m.at("heat_capacity_j_kg_k")),number(m.at("conductivity_w_m_k"))};
    p.initial_c=number(j.at("initial_temperature_c"));
    if(version>=2){
        auto& modes=j.at("modes");require(modes.is_array(),"Expected modes array");set<string> ids;
        for(auto& item:modes){
            if(version==2)keys(item,{"id","name","start_c","end_c","ramp_s","transfer_w_m2_k","included"});
            else keys(item,{"id","name","start_c","end_c","ramp_s","transfer_w_m2_k","included","boundaries"});
            HeatingMode mode{str(item.at("id")),str(item.at("name")),number(item.at("start_c")),number(item.at("end_c")),
                number(item.at("ramp_s")),number(item.at("transfer_w_m2_k")),flag(item.at("included")),{}};
            if(version>=3)mode.boundaries=decode_boundaries(item.at("boundaries"));
            require(meaningful(mode.id)&&ids.insert(mode.id).second,"Invalid or repeated mode identifier");p.modes.push_back(mode);
        }
        auto& s=j.at("settings");keys(s,{"environment_c","outer_transfer_w_m2_k","target_c","tolerance_c","max_duration_s","max_c","max_delta_c","max_rate_c_min","source"});
        p.settings={number(s.at("environment_c")),number(s.at("outer_transfer_w_m2_k")),number(s.at("target_c")),number(s.at("tolerance_c")),
            number(s.at("max_duration_s")),number(s.at("max_c")),number(s.at("max_delta_c")),number(s.at("max_rate_c_min")),str(s.at("source"))};
    }
    if(version>=4)p.evaluation=decode_evaluation(j.at("evaluation"));
    metadata(p);return p;
}
Project open_project(const filesystem::path& path) {
    ifstream f(path,ios::binary);
    if(!f)throw runtime_error("Cannot open project file");
    constexpr size_t max_size=4*1024*1024;
    string data(max_size+1,'\0');f.read(data.data(),static_cast<streamsize>(data.size()));
    auto count=f.gcount();if(f.bad())throw runtime_error("Project read failed");
    require(count<=static_cast<streamsize>(max_size),"Project exceeds 4 MiB");data.resize(static_cast<size_t>(count));
    vector<set<string>> seen;
    auto callback=[&](int,Json::parse_event_t event,Json& parsed){
        if(event==Json::parse_event_t::object_start)seen.emplace_back();
        if(event==Json::parse_event_t::key)require(seen.back().insert(parsed.get<string>()).second,"Duplicate JSON key");
        if(event==Json::parse_event_t::object_end)seen.pop_back();
        return true;
    };
    return decode(Json::parse(data,callback));
}
void save_project(const Project& p,const filesystem::path& path) {
    const auto data=encode(p).dump(2)+"\n";
    require(data.size()<=4*1024*1024,"Project exceeds 4 MiB");
    auto tmp=path; tmp += "."+unique_id()+".tmp";
    try {
        ofstream f(tmp,ios::binary|ios::trunc);
        if(!f)throw runtime_error("Cannot create temporary project file");
        f.write(data.data(),static_cast<streamsize>(data.size()));f.flush();
        if(!f)throw runtime_error("Project write failed");
        f.close();if(!f)throw runtime_error("Project close failed");
#ifdef _WIN32
        if(!MoveFileExW(tmp.c_str(),path.c_str(),MOVEFILE_REPLACE_EXISTING|MOVEFILE_WRITE_THROUGH))
            throw runtime_error("Cannot replace project file");
#else
        filesystem::rename(tmp,path);
#endif
    } catch(...) {error_code ec;filesystem::remove(tmp,ec);throw;}
}
// Проверка формата сообщения не заменяет проверку физической модели.
void validate_exchange(const Json& j) {
    keys(j,{"format","schema_version","project_id","run_id","input_revision","solver_version","demonstration","state","payload"});
    require(j.at("format")=="lockingvalve-exchange","Unsupported exchange format");
    require(j.at("schema_version").is_number_integer() && j.at("schema_version")==1,"Unsupported exchange version");
    for(auto k:{"project_id","run_id","input_revision","solver_version"})require(meaningful(str(j.at(k))),string("Empty ")+k);
    flag(j.at("demonstration"));auto state=str(j.at("state"));auto& payload=j.at("payload");
    if(state=="failed") {
        keys(payload,{"error"});auto& e=payload.at("error");keys(e,{"code","message"});
        require(meaningful(str(e.at("code")))&&meaningful(str(e.at("message"))),"Missing error details");
    } else if(state=="completed") {
        keys(payload,{"result"});auto& r=payload.at("result");keys(r,{"units","samples"});
        require(r.at("units")==Json{{"time","s"},{"coordinate","m"},{"temperature","degC"}},"Invalid result units");
        auto& s=r.at("samples");require(s.is_array()&&!s.empty(),"Completed result has no samples");
        for(auto& row:s){
            keys(row,{"time_s","r_m","z_m","temperature_c"});
            for(auto k:{"time_s","r_m","z_m","temperature_c"}){
                auto n=number(row.at(k));require(n.has_value(),"Missing sample value");
                if(string(k)!="temperature_c")require(*n>=0,"Negative time or coordinate");
            }
        }
    } else {
        require(state=="queued"||state=="running"||state=="cancelled","Unknown run state");keys(payload,{});
    }
}
}
