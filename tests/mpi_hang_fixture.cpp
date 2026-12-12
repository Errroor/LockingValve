#define NOMINMAX
#include <windows.h>
#include <mpi.h>
#include "../src/solver_io.hpp"
#include <thread>
int wmain(int argc,wchar_t** argv){
    MPI_Init(nullptr,nullptr);int rank=0;MPI_Comm_rank(MPI_COMM_WORLD,&rank);if(argc!=4){MPI_Abort(MPI_COMM_WORLD,1);return 1;}
    auto q=lockingvalve::decode_request(lockingvalve::solver_io::load(argv[1]));auto filename=std::filesystem::path(argv[1]).parent_path()/("rank-"+std::to_string(rank)+".pid");{std::ofstream file(filename);file<<GetCurrentProcessId();}
    if(rank==0)lockingvalve::solver_io::event({{"run_id",q.run_id},{"state","running"},{"progress",0}});
    std::this_thread::sleep_for(std::chrono::seconds(30));MPI_Finalize();return 0;
}
