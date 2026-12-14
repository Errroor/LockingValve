// Тестовая MPI-программа для Windows. После сообщения о начале работы делает паузу, чтобы
// проверить принудительную остановку всех процессов.

#define NOMINMAX
#include <windows.h>
#include <mpi.h>
#include "../src/solver_io.hpp"
#include <thread>
using namespace std;

int wmain(int argc,wchar_t** argv){
    MPI_Init(nullptr,nullptr);int rank=0;MPI_Comm_rank(MPI_COMM_WORLD,&rank);if(argc!=4){MPI_Abort(MPI_COMM_WORLD,1);return 1;}
    // По отдельному файлу с номером процесса тест проверит завершение каждого участника.
    auto q=lockingvalve::decode_request(lockingvalve::solver_io::load(argv[1]));auto filename=filesystem::path(argv[1]).parent_path()/("rank-"+to_string(rank)+".pid");{ofstream file(filename);file<<GetCurrentProcessId();}
    if(rank==0)lockingvalve::solver_io::event({{"run_id",q.run_id},{"state","running"},{"progress",0}});
    this_thread::sleep_for(chrono::seconds(30));MPI_Finalize();return 0;
}
