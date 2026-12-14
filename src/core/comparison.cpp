// Проверяет сопоставимость двух запусков и сравнивает температуры в одинаковых узлах и моментах
// времени. По замерам вычисляет ускорение и эффективность MPI.

#include "lockingvalve/comparison.hpp"
#include <cmath>
namespace lockingvalve {
using namespace std;

vector<string> comparison_differences(const SolverRequest& sequential,const SolverRequest& mpi){
    auto a=encode_request(sequential),b=encode_request(mpi);a.erase("run_id");a.erase("input_revision");b.erase("run_id");b.erase("input_revision");vector<string> differences;
    if(a.at("project").at("geometry")!=b.at("project").at("geometry"))differences.push_back("Геометрия");
    if(a.at("project").at("material")!=b.at("project").at("material"))differences.push_back("Материал и источник свойств");
    if(a.at("project").at("initial_temperature_c")!=b.at("project").at("initial_temperature_c"))differences.push_back("Начальная температура");
    if(a.at("mode_id")!=b.at("mode_id")||a.at("project").at("modes")!=b.at("project").at("modes"))differences.push_back("Режимы и граничные условия");
    if(a.at("mesh")!=b.at("mesh"))differences.push_back("Сетка");
    if(a.at("time")!=b.at("time"))differences.push_back("Временные настройки");
    if(a!=b&&differences.empty())differences.push_back("Снимок проекта и его метаданные");
    return differences;
}
Json compare_results(const SolverRequest& sq,const Json& seq,const SolverRequest& mq,const Json& mpi,int processes,const Json& environment){
    auto differences=comparison_differences(sq,mq);if(!differences.empty()){string message="Несопоставимые расчеты: ";for(size_t i=0;i<differences.size();++i){if(i)message+=", ";message+=differences[i];}throw invalid_argument(message);}
    validate_result(sq,seq);validate_mpi_result(mq,mpi,processes);
    if(seq.at("steps")!=mpi.at("steps")||seq.at("stability_step_s")!=mpi.at("stability_step_s"))throw invalid_argument("Несопоставимые расчеты: число шагов или предел устойчивости");
    for(auto name:{"os","architecture","compiler","build"})if(!environment.contains(name)||!environment.at(name).is_string()||environment.at(name).get<string>().empty())throw invalid_argument("Comparison environment is incomplete");
    if(!environment.contains("logical_processors")||!environment.at("logical_processors").is_number_integer()||environment.at("logical_processors")<1)throw invalid_argument("Invalid comparison processor metadata");
    // Ускорение считаем по времени вычислений без запуска процессов и записи файлов.
    double sequentialTime=seq.at("compute_s"),mpiTime=mpi.at("compute_s");if(!(sequentialTime>0&&mpiTime>0))throw invalid_argument("Время ядра должно быть положительным для сравнения");
    double ratio=sequentialTime/mpiTime;if(!isfinite(ratio)||ratio<=0)throw invalid_argument("Invalid timing ratio");
    // Помимо максимальной ошибки сохраняем номер слоя и положение узла для разбора расхождения.
    double maximum=0;size_t frameIndex=0,cellIndex=0;
    for(size_t frame=0;frame<seq.at("frames").size();++frame){auto& a=seq.at("frames")[frame].at("temperature_c");auto& b=mpi.at("frames")[frame].at("temperature_c");for(size_t cell=0;cell<a.size();++cell){if(a[cell].is_null()&&b[cell].is_null())continue;double difference=abs(a[cell].get<double>()-b[cell].get<double>());if(!isfinite(difference))throw invalid_argument("Temperature difference overflow");if(difference>maximum){maximum=difference;frameIndex=frame;cellIndex=cell;}}}
    Json report={{"format","lockingvalve-comparison"},{"schema_version",1},{"model",sq.project.fem?fem_model:thermal_model},
        {"metric",{{"name","max_absolute_temperature_difference"},{"unit","degC"},{"scope","all_cells_at_saved_times"},{"value",maximum},{"target",.01},{"within_target",maximum<=.01},
            {"maximum_at",{{"frame",frameIndex},{"radial_cell",cellIndex/seq.at("mesh").at("axial_cells").get<size_t>()},{"axial_cell",cellIndex%seq.at("mesh").at("axial_cells").get<size_t>()},{"time_s",seq.at("frames")[frameIndex].at("time_s")}}}}},
        {"sequential",{{"request",encode_request(sq)},{"solver_version",seq.at("solver_version")},{"compute_s",sequentialTime},{"time_scope",sq.project.fem?"rhs_and_pcg":"profile_and_explicit_steps"}}},
        {"mpi",{{"request",encode_request(mq)},{"solver_version",mpi.at("solver_version")},{"processes",processes},{"compute_s",mpiTime},{"time_scope",sq.project.fem?"maximum_over_ranks_rhs_and_pcg_with_exchanges":"maximum_over_ranks_of_halo_profile_steps_and_copy"}}},
        {"time_ratio",ratio},{"measurement_repetitions",1},{"performance_target_checked",false},{"physical_validation_checked",false},{"environment",environment}};
    for(auto implementation:{"sequential","mpi"}){const string source=string(implementation)+"_run";if(environment.contains(source)&&environment.at(source).contains("wall_s")&&environment.at(source).at("wall_s").is_number())report[implementation]["wall_s"]=environment.at(source).at("wall_s");}
    return report;
}
}
