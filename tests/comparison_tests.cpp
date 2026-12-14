// Проверяет сравнение двух расчётов. Контролирует совместимость данных, поиск наибольшего
// расхождения и вычисление показателей ускорения.

#include "lockingvalve/comparison.hpp"
#include <iostream>
using namespace std;

using namespace lockingvalve;
namespace {int checks=0;void check(bool ok){++checks;if(!ok)throw runtime_error("Comparison check failed");}template<class F>void rejects(F f){bool rejected=false;try{f();}catch(const exception&){rejected=true;}check(rejected);}}
int main(){try{
    auto p=demo_project();apply_teaching_conditions(p);SolverRequest sq{p,p.modes[0].id,"seq-run","seq-revision",7,9,123,10,40},mq=sq;mq.run_id="mpi-run";mq.input_revision="mpi-revision";auto solved=solve_sequential(sq);auto seq=encode_result(sq,solved),mpi=encode_mpi_result(mq,solved,4);Json env={{"os","test-os"},{"architecture","x64"},{"logical_processors",4},{"compiler","test-compiler"},{"build","test"}};
    auto report=compare_results(sq,seq,mq,mpi,4,env);check(report.at("metric").at("value")==0);check(report.at("metric").at("within_target")==true);check(report.at("metric").at("target")==.01);check(report.at("performance_target_checked")==false&&report.at("physical_validation_checked")==false);check(report.at("environment")==env);check(report.at("measurement_repetitions")==1);check(report.at("mpi").at("request").at("input_revision")=="mpi-revision");
    // Меняем один узел промежуточного слоя, чтобы выявить сравнение только по конечной температуре.
    auto changed=mpi;changed["frames"][1]["temperature_c"][5]=changed["frames"][1]["temperature_c"][5].get<double>()+.008;report=compare_results(sq,seq,mq,changed,4,env);check(report.at("metric").at("within_target")==true);check(report.at("metric").at("maximum_at").at("frame")==1);check(report.at("metric").at("maximum_at").at("axial_cell")==5);
    changed=mpi;changed["frames"][1]["temperature_c"][5]=changed["frames"][1]["temperature_c"][5].get<double>()+.012;check(compare_results(sq,seq,mq,changed,4,env).at("metric").at("within_target")==false);
    auto bad=mq;bad.nr=8;check(!comparison_differences(sq,bad).empty());rejects([&]{compare_results(sq,seq,bad,mpi,4,env);});bad=mq;bad.max_step_s=9;rejects([&]{compare_results(sq,seq,bad,mpi,4,env);});bad=mq;bad.project.initial_c=30;rejects([&]{compare_results(sq,seq,bad,mpi,4,env);});bad=mq;bad.project.modes[0].boundaries[0].points[1].temperature_c=500;rejects([&]{compare_results(sq,seq,bad,mpi,4,env);});
    changed=mpi;changed["mesh"]["r_centers_m"][0]=.2;rejects([&]{compare_results(sq,seq,mq,changed,4,env);});changed=mpi;changed["frames"].erase(1);rejects([&]{compare_results(sq,seq,mq,changed,4,env);});changed=mpi;changed["compute_s"]=0;rejects([&]{compare_results(sq,seq,mq,changed,4,env);});changed=mpi;changed["solver_version"]="unknown";rejects([&]{compare_results(sq,seq,mq,changed,4,env);});rejects([&]{compare_results(sq,seq,mq,mpi,2,env);});rejects([&]{compare_results(sq,seq,mq,mpi,4,Json::object());});
    changed=mpi;changed["steps"]=mpi.at("steps").get<int>()+1;rejects([&]{compare_results(sq,seq,mq,changed,4,env);});changed=mpi;changed["execution"]["processes"]=4.;rejects([&]{validate_mpi_result(mq,changed,4);});
    cout<<checks<<" comparison checks passed\n";return 0;
}catch(const exception& e){cerr<<e.what()<<'\n';return 1;}}
