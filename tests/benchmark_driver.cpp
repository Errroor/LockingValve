// Вспомогательная консольная программа для замеров. Готовит задания и обрабатывает файлы
// результатов, полученные при запуске решателей.

#include "lockingvalve/solver.hpp"
#include "../src/solver_io.hpp"
#include <fstream>
#include <iostream>
using namespace std;

using namespace lockingvalve;
namespace {
Json load_result(const filesystem::path& path){
    if(filesystem::file_size(path)>128u*1024u*1024u)throw runtime_error("Benchmark result exceeds 128 MiB");
    ifstream file(path,ios::binary);if(!file)throw runtime_error("Cannot read benchmark result");
    return Json::parse(file);
}
int run(const vector<filesystem::path>& args){
    try{
        if(args.size()==2&&args[1]=="info"){
            Json info={{"cplusplus",__cplusplus},{"build_date",__DATE__}};
#ifdef _MSC_VER
            info["compiler"]="MSVC";info["compiler_version"]=_MSC_FULL_VER;
#else
            info["compiler"]=__VERSION__;
#endif
#ifdef NDEBUG
            info["ndebug"]=true;
#else
            info["ndebug"]=false;
#endif
            cout<<info.dump()<<endl;return 0;
        }
        if(args.size()==8&&args[1]=="prepare"){
            auto project=demo_project();apply_teaching_conditions(project);
            SolverRequest q{project,project.modes.front().id,"benchmark-template","benchmark-input-v1",
                Json::parse(args[3].string()).get<size_t>(),Json::parse(args[4].string()).get<size_t>(),
                Json::parse(args[5].string()).get<double>(),Json::parse(args[7].string()).get<double>(),Json::parse(args[6].string()).get<double>()};
            solver_io::write_result(encode_request(q),args[2]);return 0;
        }
        if(args.size()==5&&args[1]=="validate"){
            auto q=decode_request(solver_io::load(args[2]));auto result=load_result(args[3]);auto processes=Json::parse(args[4].string()).get<int>();
            if(processes==0)validate_result(q,result);else validate_mpi_result(q,result,processes);
            cout<<Json({{"run_id",q.run_id},{"steps",result.at("steps")},{"compute_s",result.at("compute_s")}}).dump()<<endl;return 0;
        }
        throw invalid_argument("Use info, prepare REQUEST NR NZ DURATION OUTPUT_INTERVAL MAX_STEP, or validate REQUEST RESULT MPI_PROCESSES (0 for sequential)");
    }catch(const exception& error){cerr<<error.what()<<endl;return 1;}
}
}
#ifdef _WIN32
int wmain(int argc,wchar_t** argv){return run(vector<filesystem::path>(argv,argv+argc));}
#else
// Точка входа для замеров без затрат на отрисовку интерфейса.
int main(int argc,char** argv){return run(vector<filesystem::path>(argv,argv+argc));}
#endif
