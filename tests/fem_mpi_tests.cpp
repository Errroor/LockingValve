// Сравнивает температурные поля последовательного и параллельного МКЭ-решателей при одинаковых
// параметрах. Проверяет оба профиля стенки.

#include "lockingvalve/heating_limits.hpp"
#include "lockingvalve/fem.hpp"
#include "lockingvalve/mpi_solver.hpp"
#include "lockingvalve/comparison.hpp"
#include <iostream>
using namespace std;

using namespace lockingvalve;
int main(){MPI_Init(nullptr,nullptr);int rank=0,p=0;MPI_Comm_rank(MPI_COMM_WORLD,&rank);MPI_Comm_size(MPI_COMM_WORLD,&p);
try{
    for(bool custom:{false,true})for(auto profile:{"cylinder","flange"}){
        auto project=nir_project();project.fem->profile=profile;
        SolverRequest q{project,project.modes[0].id,"fem-mpi","revision",3,7,2000,25,200};
        if(custom){
            q.project.modes[0].transfer=420;
            q.project.fem->alpha_initial=7200;
            auto& boundaries=q.project.modes[0].boundaries;
            boundaries=new_boundaries();
            for(auto& boundary:boundaries){boundary.type="insulated";boundary.source="test";}
            auto& inner=boundaries.front();
            inner.type="convection";inner.transfer=420;
            inner.interpolation="linear";inner.jumps="reject";inner.after_last="hold";
            inner.points={{0,90},{951,90},{1400,270},{1850,210}};
        }
        // Все процессы участвуют в расчёте, а сопоставление полей выполняется после их сборки.
        auto mpi=solve_mpi(q,MPI_COMM_WORLD);
        if(rank==0){auto parallel=encode_mpi_result(q,mpi,p);auto serial=encode_result(q,solve_sequential(q));
            if(custom && (serial.at("frames")[4].at("temperature_c")[0]!=90 ||
               serial.at("frames").back().at("temperature_c")[0].get<double>()<150))
                throw runtime_error("Custom steam input was ignored");
            Json env={{"os","test"},{"architecture","x64"},{"logical_processors",p},{"compiler","MSVC"},{"build","Release"}};
            auto report=compare_results(q,serial,q,parallel,p,env);
            if(report.at("metric").at("value").get<double>()>1e-8)throw runtime_error("FEM MPI mismatch");
            cout<<profile<<(custom?" custom":" NIR")<<" p="<<p<<" max difference="<<report.at("metric").at("value")<<'\n';}
    }
    for(bool withLimits:{false,true})for(auto geometry:{"flange","cylinder"}){
        auto model=withLimits?controlled_project():nir_project();
        model.fem->profile=geometry;
        for(const auto& mode:model.modes){
            SolverRequest q{model,mode.id,"test","fixed",4,8,1880,10,10};
            auto mpi=solve_mpi(q,MPI_COMM_WORLD);
            if(rank==0){
                auto ref=solve_sequential(q);
                if(ref.frames.size()!=mpi.frames.size())throw runtime_error("Time axis mismatch");
                for(size_t i=0;i<ref.frames.size();++i)
                    for(size_t j=0;j<ref.frames[i].temperature.size();++j)
                        if(abs(ref.frames[i].temperature[j]-mpi.frames[i].temperature[j])>.01)
                            throw runtime_error("Heat transfer law MPI mismatch");
            }
        }
    }
    MPI_Finalize();return 0;
}catch(const exception& e){cerr<<e.what()<<'\n';MPI_Abort(MPI_COMM_WORLD,1);return 1;}}
