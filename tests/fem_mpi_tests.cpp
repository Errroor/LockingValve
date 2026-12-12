#include "lockingvalve/fem.hpp"
#include "lockingvalve/mpi_solver.hpp"
#include "lockingvalve/comparison.hpp"
#include <iostream>
using namespace lockingvalve;
int main(){MPI_Init(nullptr,nullptr);int rank=0,p=0;MPI_Comm_rank(MPI_COMM_WORLD,&rank);MPI_Comm_size(MPI_COMM_WORLD,&p);
try{
    for(auto profile:{"cylinder","flange"}){
        auto project=nir_project();project.fem->profile=profile;
        SolverRequest q{project,project.modes[0].id,"fem-mpi","revision",4,7,100,10,20};
        auto mpi=solve_mpi(q,MPI_COMM_WORLD);
        if(rank==0){auto parallel=encode_mpi_result(q,mpi,p);auto serial=encode_result(q,solve_sequential(q));
            Json env={{"os","test"},{"architecture","x64"},{"logical_processors",p},{"compiler","MSVC"},{"build","Release"}};
            auto report=compare_results(q,serial,q,parallel,p,env);
            if(report.at("metric").at("value").get<double>()>1e-8)throw std::runtime_error("FEM MPI mismatch");
            std::cout<<profile<<" p="<<p<<" max difference="<<report.at("metric").at("value")<<'\n';}
    }
    MPI_Finalize();return 0;
}catch(const std::exception& e){std::cerr<<e.what()<<'\n';MPI_Abort(MPI_COMM_WORLD,1);return 1;}}
