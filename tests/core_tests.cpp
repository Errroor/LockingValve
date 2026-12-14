// Проверяет основные операции с проектом. Создаёт примеры, изменяет параметры, проверяет ошибки
// ввода и повторное открытие файлов.

#include "lockingvalve/project.hpp"
#include <cmath>
#include <fstream>
#include <iostream>
#include <limits>
#include <stdexcept>
using namespace std;

using namespace lockingvalve;
namespace {
int checks=0;
void check(bool ok,const char* message){++checks;if(!ok)throw runtime_error(message);}
template<class F>void rejects(F f){bool rejected=false;try{f();}catch(const exception&){rejected=true;}check(rejected,"Expected rejection");}
}
int main(int argc,char** argv){
    // Временный каталог изолирует проверку сохранения от рабочих проектов пользователя.
    auto dir=filesystem::temp_directory_path()/new_project("tests").id;
    try{
        filesystem::create_directory(dir);
        auto p=demo_project();check(validate(p).empty(),"Demo should pass structural validation");
        check(new_project("a").id!=new_project("a").id,"Unique project IDs");
        auto blank=new_project("blank");check(!blank.geometry.inner_mm,"Missing is not zero");
        check(!validate(blank).empty(),"Blank cannot run");
        auto si=geometry_si(p);check(abs(si.inner_m-.120)<1e-14,"mm to m");
        check(*p.geometry.inner_mm==120.,"Conversion must preserve input");
        auto j=encode(p);check(encode(decode(j))==j,"Full round trip");
        j["demonstration"]=false;rejects([&]{decode(j);});
        j["schema_version"]=99;rejects([&]{decode(j);});
        j=encode(p);j["schema_version"]=4294967298ULL;rejects([&]{decode(j);});
        j=encode(p);j["units"]["length"]="m";rejects([&]{decode(j);});
        j=encode(p);j["geometry"]["inner_radius_mm"]="120";rejects([&]{decode(j);});
        j=encode(p);j["demonstration"]=1;rejects([&]{decode(j);});
        j=encode(p);j["mystery"]=true;rejects([&]{decode(j);});
        auto unchanged=encode(p);auto bad=p;bad.geometry.outer_mm=120.;check(!validate(bad).empty(),"Radius ordering");
        check(decode(unchanged).modes.size()==3,"Modes are restored");
        check(decode(unchanged).settings.max_duration_s==5400.,"Package settings retain seconds");
        auto copy=p;copy.modes[0].end_c=560.;check(p.modes[0].end_c==550.,"Mode edits are independent");
        j=unchanged;j["modes"].push_back(j["modes"][0]);rejects([&]{decode(j);});
        j=unchanged;j["settings"]["max_c"]="550";rejects([&]{decode(j);});
        bad=p;bad.geometry.wall_mm=139.;check(!validate(bad).empty(),"Wall consistency");
        bad=p;bad.material.source=" ";check(!validate(bad).empty(),"Source required");
        for(double x:{0.,-1.,numeric_limits<double>::infinity(),numeric_limits<double>::quiet_NaN()}){
            bad=p;bad.geometry.inner_mm=x;check(!validate(bad).empty(),"Invalid numeric input");
        }
        bad=p;bad.initial_c=0.;check(validate(bad).empty(),"Zero Celsius is valid");
        bad=p;bad.material.conductivity=numeric_limits<double>::quiet_NaN();rejects([&]{encode(bad);});
        check(encode(p)==unchanged,"Validation must not mutate inputs");
        auto path=dir/"project.json";save_project(p,path);check(encode(open_project(path))==unchanged,"Saved round trip");
        save_project(blank,dir/"draft.json");check(!open_project(dir/"draft.json").initial_c,"Draft retains null");
        auto unicode=dir/filesystem::u8path(u8"Клапан.json");
        save_project(p,unicode);check(open_project(unicode).id==p.id,"Unicode file path round trip");
        auto second=p;second.name="Changed";save_project(second,path);check(open_project(path).name=="Changed","Atomic overwrite");
        second.material.conductivity=numeric_limits<double>::infinity();rejects([&]{save_project(second,path);});
        check(open_project(path).name=="Changed","Failed serialization preserves old file");
        second=p;second.material.source=string(4*1024*1024,'x');rejects([&]{save_project(second,path);});
        check(open_project(path).name=="Changed","Oversized save preserves old file");
        rejects([&]{save_project(p,dir/"missing"/"file.json");});
        rejects([&]{save_project(p,dir);});check(open_project(path).name=="Changed","Failed write preserves old file");
        {ofstream f(dir/"bad.json");f<<"{broken";}rejects([&]{open_project(dir/"bad.json");});
        {auto text=unchanged.dump();text.insert(1,"\"schema_version\":1,");ofstream f(dir/"duplicate.json");f<<text;}
        rejects([&]{open_project(dir/"duplicate.json");});
        {ofstream f(dir/"large.json");f<<string(4*1024*1024+1,' ');}rejects([&]{open_project(dir/"large.json");});
        Json e={{"format","lockingvalve-exchange"},{"schema_version",1},{"project_id",p.id},{"run_id","run-test"},
            {"input_revision","input-test"},{"solver_version","fixture-only"},{"demonstration",true},{"state","queued"},{"payload",Json::object()}};
        validate_exchange(e);++checks;e["state"]="mystery";rejects([&]{validate_exchange(e);});
        e["state"]="completed";rejects([&]{validate_exchange(e);});
        e["payload"]={{"result",{{"units",{{"time","s"},{"coordinate","m"},{"temperature","degC"}}},
            {"samples",Json::array({{{"time_s",0.},{"r_m",.12},{"z_m",0.},{"temperature_c",25.}}})}}}};
        validate_exchange(e);++checks;e["payload"]["result"]["samples"][0]["temperature_c"]=nullptr;rejects([&]{validate_exchange(e);});
        e["state"]="failed";e["payload"]={{"error",{{"code","NO_SOLVER"},{"message","Not connected"}}}};validate_exchange(e);++checks;
        if(argc>1){
            auto examples=filesystem::path(argv[1]);
            auto legacy=open_project(examples/"demo-project.json");
            check(validate(legacy).empty(),"Valid example project");
            check(legacy.modes.empty()&&!legacy.geometry.inlet_mm,"Version 1 imports without invented settings");
            check(encode(legacy).at("schema_version")==4,"Legacy projects save using the current schema");
            rejects([&]{open_project(examples/"invalid-project.json");});
            for(auto file:{"completed-demo.json","failed-demo.json"}){
                ifstream f(examples/file);Json x;f>>x;validate_exchange(x);++checks;
            }
            ifstream f(examples/"invalid-exchange.json");Json x;f>>x;rejects([&]{validate_exchange(x);});
        }
        filesystem::remove_all(dir);cout<<checks<<" checks passed\n";return 0;
    }catch(const exception& e){cerr<<e.what()<<'\n';error_code ec;filesystem::remove_all(dir,ec);return 1;}
}
