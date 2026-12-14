// Выполняет одно последовательное задание от приложения. Читает параметры, вызывает
// solve_sequential и проверяет запрос на отмену.

#include "solver_io.hpp"
using namespace std;

using namespace lockingvalve;
namespace {
using solver_io::load;
using solver_io::write_result;
using solver_io::event;
int run(const filesystem::path& input,const filesystem::path& output,const filesystem::path& cancel){
    string id;try{
        auto request=decode_request(load(input));id=request.run_id;if(filesystem::exists(output))throw runtime_error("Result file already exists");event({{"run_id",id},{"state","running"},{"progress",0}});int last=-1;
        // Появление файла отмены сообщает решателю, что пользователь остановил расчёт.
        auto result=solve_sequential(request,[&](double progress){if(filesystem::exists(cancel))return false;int percent=int(progress*100);if(percent>=last+5){event({{"run_id",id},{"state","running"},{"progress",progress}});last=percent;}return true;},solver_io::preview_writer(output,id));
        write_result(encode_result(request,result),output);event({{"run_id",id},{"state","completed"},{"progress",1}});return 0;
    }catch(const SolverCancelled&){event({{"run_id",id},{"state","cancelled"}});return 2;}
    catch(const exception& e){event({{"run_id",id},{"state","failed"},{"error",{{"code","SOLVER_ERROR"},{"message",e.what()}}}});return 1;}
}
}
#ifdef _WIN32
int wmain(int argc,wchar_t** argv){if(argc!=4){cerr<<"Usage: lockingvalve_solver REQUEST RESULT CANCEL_FLAG\n";return 1;}return run(argv[1],argv[2],argv[3]);}
#else
int main(int argc,char** argv){if(argc!=4){cerr<<"Usage: lockingvalve_solver REQUEST RESULT CANCEL_FLAG\n";return 1;}return run(argv[1],argv[2],argv[3]);}
#endif
