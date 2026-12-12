#include "lockingvalve/mpi_solver.hpp"
#include "solver_io.hpp"
using namespace lockingvalve;
int run(const std::filesystem::path& input,const std::filesystem::path& output,const std::filesystem::path& cancel){
    MPI_Init(nullptr,nullptr);MPI_Comm_set_errhandler(MPI_COMM_WORLD,MPI_ERRORS_RETURN);int rank=0,processes=0;MPI_Comm_rank(MPI_COMM_WORLD,&rank);MPI_Comm_size(MPI_COMM_WORLD,&processes);std::string id;
    try{
        std::string bytes;if(rank==0){bytes=encode_request(decode_request(solver_io::load(input))).dump();if(std::filesystem::exists(output))throw std::runtime_error("Result file already exists");}
        int length=int(bytes.size());MPI_Bcast(&length,1,MPI_INT,0,MPI_COMM_WORLD);if(length<=0||length>8*1024*1024)throw std::runtime_error("Invalid MPI request broadcast");if(rank)bytes.resize(size_t(length));MPI_Bcast(bytes.data(),length,MPI_CHAR,0,MPI_COMM_WORLD);auto q=decode_request(Json::parse(bytes));id=q.run_id;int last=-1;
        auto result=solve_mpi(q,MPI_COMM_WORLD,[&](double progress){if(rank)return true;if(std::filesystem::exists(cancel))return false;int percent=int(progress*100);if(percent>=last+5){solver_io::event({{"run_id",id},{"state","running"},{"progress",progress}});last=percent;}return true;});
        if(rank==0){auto j=encode_mpi_result(q,result,processes);validate_mpi_result(q,j,processes);solver_io::write_result(j,output);solver_io::event({{"run_id",id},{"state","completed"},{"progress",1}});}MPI_Finalize();return 0;
    }catch(const SolverCancelled&){if(rank==0)solver_io::event({{"run_id",id},{"state","cancelled"}});MPI_Finalize();return 2;}
    catch(const std::exception& e){std::cerr<<"MPI rank "<<rank<<": "<<e.what()<<std::endl;if(rank==0)solver_io::event({{"run_id",id},{"state","failed"},{"error",{{"code","MPI_ERROR"},{"message",e.what()}}}});MPI_Abort(MPI_COMM_WORLD,1);return 1;}
}
#ifdef _WIN32
int wmain(int argc,wchar_t** argv){if(argc!=4)return 1;return run(argv[1],argv[2],argv[3]);}
#else
int main(int argc,char** argv){if(argc!=4)return 1;return run(argv[1],argv[2],argv[3]);}
#endif
