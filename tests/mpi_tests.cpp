// Проверяет старую конечно-объёмную модель на нескольких процессах MPI. Сравнивает её с
// последовательной версией и проверяет ошибки разбиения.

#include "lockingvalve/mpi_solver.hpp"
#include <iostream>
using namespace std;

using namespace lockingvalve;
int main(int argc,char** argv){
    MPI_Init(&argc,&argv);MPI_Comm_set_errhandler(MPI_COMM_WORLD,MPI_ERRORS_RETURN);int rank=0,processes=0;MPI_Comm_rank(MPI_COMM_WORLD,&rank);MPI_Comm_size(MPI_COMM_WORLD,&processes);
    try{
        auto p=demo_project();apply_teaching_conditions(p);
        // Все процессы используют один снимок, поскольку идентификаторы демопроекта случайны.
        string bytes=rank==0?encode(p).dump():string();int length=int(bytes.size());MPI_Bcast(&length,1,MPI_INT,0,MPI_COMM_WORLD);if(rank)bytes.resize(size_t(length));MPI_Bcast(bytes.data(),length,MPI_CHAR,0,MPI_COMM_WORLD);p=decode(Json::parse(bytes));
        for(int example=0;example<2;++example){
            auto& boundaries=p.modes[0].boundaries;boundaries[0].interpolation="previous";boundaries[0].jumps="right_continuous";boundaries[0].points={{0,25},{17,550}};
            for(int side=2;side<4;++side){auto& b=boundaries[size_t(side)];b.type="temperature";b.interpolation="linear";b.jumps="reject";b.after_last="hold";b.points={{0,side==2?200.:80.}};}
            SolverRequest q{p,p.modes[0].id,"mpi-test","mpi-revision",example?size_t(processes):7,example?5u:9u,123,10,13};
            if(argc>1&&string(argv[1])=="too-many")q.nr=1;
            // Параллельное решение сравниваем с последовательным при одинаковом разбиении сетки.
            auto parallel=solve_mpi(q,MPI_COMM_WORLD,[&](double){if(argc>1&&string(argv[1])=="fault"&&rank==1)throw runtime_error("Injected rank failure");return true;});
            int ok=1;if(rank==0){auto sequential=solve_sequential(q);auto j=encode_mpi_result(q,parallel,processes);validate_mpi_result(q,j,processes);double discrepancy=0;
                if(parallel.frames.size()!=sequential.frames.size()||parallel.steps!=sequential.steps||parallel.stability_step_s!=sequential.stability_step_s)ok=0;
                for(size_t i=0;i<sequential.frames.size()&&i<parallel.frames.size();++i){if(parallel.frames[i].time_s!=sequential.frames[i].time_s||parallel.frames[i].temperature.size()!=q.nr*q.nz)ok=0;for(size_t k=0;k<parallel.frames[i].temperature.size();++k)discrepancy=max(discrepancy,abs(parallel.frames[i].temperature[k]-sequential.frames[i].temperature[k]));}
                if(discrepancy>1e-12)ok=0;cout<<"MPI "<<processes<<" processes, nr="<<q.nr<<", max discrepancy="<<discrepancy<<", steps="<<parallel.steps<<endl;
            }MPI_Bcast(&ok,1,MPI_INT,0,MPI_COMM_WORLD);if(!ok)throw runtime_error("MPI field or metadata differs from sequential reference");
        }
        MPI_Finalize();return 0;
    }catch(const exception& e){cerr<<"rank "<<rank<<": "<<e.what()<<endl;MPI_Abort(MPI_COMM_WORLD,1);return 1;}
}
