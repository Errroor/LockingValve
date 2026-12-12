#include "lockingvalve/csv.hpp"
#include "ranking_fixture.hpp"
#include <iostream>
#include <cmath>
using namespace lockingvalve;
namespace {int checks=0;void check(bool ok){++checks;if(!ok)throw std::runtime_error("CSV check failed at "+std::to_string(checks));}template<class F>void rejects(F action){bool rejected=false;try{action();}catch(const std::exception&){rejected=true;}check(rejected);}}
int main(){try{
    CsvContext context{"csv-unit","2026-11-29T20:00:00Z","csv-batch","completed",true};std::vector<CsvRun> runs;
    auto fixture=ranking_fixture::inputs();for(const auto& in:fixture){CsvRun run;run.request=in.request;run.state="completed";run.result_file="Synthetic result.json";run.result_sha256=std::string(64,'a');run.result=in.result;runs.push_back(run);}
    std::string output;auto save=[&](CsvKind kind,const std::vector<CsvRun>& selected){output.clear();return write_csv(kind,context,selected,[&](std::string_view bytes){output+=bytes;});};
    auto stats=save(CsvKind::Summary,runs);check(stats.rows==12&&stats.bytes==output.size());check(output.rfind("csv_schema_version,export_kind,text_encoding,",0)==0);check(output.find("criterion_unit")!=std::string::npos&&output.find("peak_heating_rate_c_min")!=std::string::npos);
    stats=save(CsvKind::Field,runs);check(stats.rows==64&&stats.bytes==output.size());check(output.find("r_m,z_m,temperature_c,reason\r\n")!=std::string::npos);
    stats=save(CsvKind::ControlPoints,runs);check(stats.rows==48);check(output.find("default-cell-centers-v1")!=std::string::npos);
    auto textRuns=runs;for(auto& run:textRuns){run.request.project.modes[0].name="=1+2,\"имя\"\nстрока";run.request.project.modes[1].name="'исходное имя";}
    save(CsvKind::Summary,textRuns);check(output.find("\"'=1+2,\"\"имя\"\"\nстрока\"")!=std::string::npos);check(output.find("\"''исходное имя\"")!=std::string::npos);
    auto precise=runs;double next=std::nextafter(55.,56.);precise[0].result["frames"][2]["temperature_c"][0]=next;save(CsvKind::Field,precise);check(output.find("55.000000000000007")!=std::string::npos);
    auto noPoints=runs;for(auto& run:noPoints)run.points=std::vector<ControlPoint>{};stats=save(CsvKind::ControlPoints,noPoints);check(stats.rows==4&&output.find("no_control_points")!=std::string::npos);
    auto bad=runs;bad[0].result["units"]["coordinate"]="mm";size_t calls=0;rejects([&]{write_csv(CsvKind::Field,context,bad,[&](std::string_view){++calls;});});check(calls==0);
    bad=runs;bad[1].request.run_id=bad[0].request.run_id;rejects([&]{save(CsvKind::Field,bad);});bad=runs;bad[0].result["run_id"]="foreign";rejects([&]{save(CsvKind::Field,bad);});
    bad=runs;bad[0].result_sha256="missing";rejects([&]{save(CsvKind::Field,bad);});bad=runs;bad[0].result["frames"][1]["temperature_c"][0]=nullptr;rejects([&]{save(CsvKind::Field,bad);});
    bad=runs;bad[0].message=std::string(1,char(255));rejects([&]{save(CsvKind::Summary,bad);});bad=runs;bad[1].request.max_step_s=2;rejects([&]{save(CsvKind::Summary,bad);});
    rejects([&]{save(CsvKind::Summary,{});});rejects([&]{save(static_cast<CsvKind>(99),runs);});
    rejects([&]{write_csv(CsvKind::Field,context,runs,[](std::string_view){throw std::runtime_error("Synthetic sink failure");});});
    rejects([&]{write_csv(CsvKind::Field,context,runs,[](std::string_view){},1);});rejects([&]{write_csv(CsvKind::Field,context,runs,[](std::string_view){},100,10);});
    auto partial=context;partial.batch_state="partial";partial.batch_complete=false;bad=runs;bad[1].state="failed";bad[1].message="Synthetic failure";bad[1].result=nullptr;bad[1].result_sha256.clear();output.clear();stats=write_csv(CsvKind::Field,partial,bad,[&](std::string_view bytes){output+=bytes;});check(stats.rows==49&&output.find("unavailable")!=std::string::npos&&output.find("Synthetic failure")!=std::string::npos);
    partial.batch_complete=true;rejects([&]{write_csv(CsvKind::Field,partial,bad,[](std::string_view){});});
    std::cout<<checks<<" CSV checks passed\n";return 0;
}catch(const std::exception& error){std::cerr<<error.what()<<'\n';return 1;}}
