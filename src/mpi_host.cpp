// Windows-only local MPI supervisor. The GUI never loads the MPI runtime.
#define NOMINMAX
#define _WIN32_WINNT 0x0A00
#include <windows.h>
#include "solver_io.hpp"
#include <chrono>
#include <thread>
using namespace lockingvalve;
namespace {
struct Handle {
    HANDLE value=nullptr;
    ~Handle(){if(value&&value!=INVALID_HANDLE_VALUE)CloseHandle(value);}
    Handle()=default;Handle(const Handle&)=delete;Handle& operator=(const Handle&)=delete;
};
void check(bool ok,const char* message){if(!ok)throw std::runtime_error(std::string(message)+" (Windows "+std::to_string(GetLastError())+")");}
std::wstring quote(const std::wstring& arg){
    std::wstring out=L"\"";size_t slashes=0;
    for(wchar_t c:arg){if(c==L'\\'){++slashes;continue;}if(c==L'\"'){out.append(slashes*2+1,L'\\');out+=c;}else{out.append(slashes,L'\\');out+=c;}slashes=0;}
    out.append(slashes*2,L'\\');return out+L"\"";
}
DWORD active_processes(HANDLE job){JOBOBJECT_BASIC_ACCOUNTING_INFORMATION info{};check(QueryInformationJobObject(job,JobObjectBasicAccountingInformation,&info,sizeof(info),nullptr)!=0,"Cannot query MPI process group");return info.ActiveProcesses;}
bool wait_empty(HANDLE job,int milliseconds){auto end=std::chrono::steady_clock::now()+std::chrono::milliseconds(milliseconds);do{if(active_processes(job)==0)return true;std::this_thread::sleep_for(std::chrono::milliseconds(10));}while(std::chrono::steady_clock::now()<end);return active_processes(job)==0;}
struct Attributes {
    std::vector<unsigned char> memory;
    LPPROC_THREAD_ATTRIBUTE_LIST list=nullptr;
    explicit Attributes(HANDLE* job){SIZE_T size=0;InitializeProcThreadAttributeList(nullptr,1,0,&size);memory.resize(size);list=reinterpret_cast<LPPROC_THREAD_ATTRIBUTE_LIST>(memory.data());check(InitializeProcThreadAttributeList(list,1,0,&size)!=0,"Cannot initialize MPI process attributes");check(UpdateProcThreadAttribute(list,0,PROC_THREAD_ATTRIBUTE_JOB_LIST,job,sizeof(HANDLE),nullptr,nullptr)!=0,"Cannot assign MPI group at process creation");}
    ~Attributes(){if(list)DeleteProcThreadAttributeList(list);}
};
}
int wmain(int argc,wchar_t** argv){
    if(argc!=7)return 1;
    Handle job,process,thread,readPipe,writePipe;std::string id;bool started=false;
    try{
        auto q=decode_request(solver_io::load(argv[4]));id=q.run_id;size_t used=0;int processes=std::stoi(argv[3],&used);
        if(used!=std::wstring(argv[3]).size()||processes<1||processes>64||size_t(processes)>q.nr)throw std::invalid_argument("MPI process count must be between 1 and min(radial cells,64)");
        if(!std::filesystem::is_regular_file(argv[1])||!std::filesystem::is_regular_file(argv[2]))throw std::runtime_error("MPI runtime or solver executable is unavailable");
        if(std::filesystem::exists(argv[5]))throw std::runtime_error("Result file already exists");
        if(std::filesystem::exists(argv[6])){solver_io::event({{"run_id",id},{"state","cancelled"}});return 2;}
        job.value=CreateJobObjectW(nullptr,nullptr);check(job.value!=nullptr,"Cannot create MPI process group");
        JOBOBJECT_EXTENDED_LIMIT_INFORMATION limits{};limits.BasicLimitInformation.LimitFlags=JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE;
        check(SetInformationJobObject(job.value,JobObjectExtendedLimitInformation,&limits,sizeof(limits))!=0,"Cannot protect MPI process group");
        SECURITY_ATTRIBUTES security{sizeof(security),nullptr,TRUE};check(CreatePipe(&readPipe.value,&writePipe.value,&security,0)!=0,"Cannot create MPI event pipe");check(SetHandleInformation(readPipe.value,HANDLE_FLAG_INHERIT,0)!=0,"Cannot protect MPI event pipe");
        Attributes attributes(&job.value);STARTUPINFOEXW info{};info.StartupInfo.cb=sizeof(info);info.StartupInfo.dwFlags=STARTF_USESTDHANDLES;info.StartupInfo.hStdOutput=writePipe.value;info.StartupInfo.hStdError=GetStdHandle(STD_ERROR_HANDLE);info.StartupInfo.hStdInput=GetStdHandle(STD_INPUT_HANDLE);info.lpAttributeList=attributes.list;
        std::wstring command=quote(argv[1])+L" -n "+std::to_wstring(processes)+L" "+quote(argv[2])+L" "+quote(argv[4])+L" "+quote(argv[5])+L" "+quote(argv[6]);PROCESS_INFORMATION created{};
        check(CreateProcessW(argv[1],command.data(),nullptr,nullptr,TRUE,EXTENDED_STARTUPINFO_PRESENT|CREATE_NO_WINDOW,nullptr,nullptr,&info.StartupInfo,&created)!=0,"Cannot launch local MPI");
        process.value=created.hProcess;thread.value=created.hThread;started=true;CloseHandle(writePipe.value);writePipe.value=nullptr;
        std::string buffer,pending,terminal;bool cancelling=false,forced=false;auto cancelTime=std::chrono::steady_clock::now();
        auto drain=[&]{DWORD available=0;while(PeekNamedPipe(readPipe.value,nullptr,0,nullptr,&available,nullptr)&&available){char bytes[4096];DWORD count=0;check(ReadFile(readPipe.value,bytes,std::min<DWORD>(available,sizeof(bytes)),&count,nullptr)!=0,"Cannot read MPI events");buffer.append(bytes,count);if(buffer.size()>65536)throw std::runtime_error("MPI event exceeds 64 KiB");size_t end=0;while((end=buffer.find('\n'))!=std::string::npos){auto line=buffer.substr(0,end);buffer.erase(0,end+1);if(line.empty()||line=="\r")continue;auto event=Json::parse(line);auto state=event.at("state").get<std::string>();if(!terminal.empty())throw std::runtime_error("MPI event follows terminal event");if(state=="completed"||state=="cancelled"||state=="failed"){terminal=state;pending=line;}else std::cout<<line<<std::endl;}}};
        while(true){
            drain();auto wait=WaitForSingleObject(process.value,20);check(wait!=WAIT_FAILED,"Cannot observe MPI launcher");if(wait==WAIT_OBJECT_0)break;
            if(std::filesystem::exists(argv[6])){if(!cancelling){cancelling=true;cancelTime=std::chrono::steady_clock::now();}else if(std::chrono::steady_clock::now()-cancelTime>std::chrono::seconds(2)){check(TerminateJobObject(job.value,2)!=0,"Cannot stop MPI process group");forced=true;break;}}
        }
        if(!wait_empty(job.value,3000)){check(TerminateJobObject(job.value,1)!=0,"Cannot clean up MPI process group");check(wait_empty(job.value,3000),"MPI process group did not stop");throw std::runtime_error("MPI child processes did not terminate normally");}
        drain();if(!buffer.empty()&&!forced)throw std::runtime_error("Incomplete MPI event");
        if(forced){solver_io::event({{"run_id",id},{"state","cancelled"}});return 2;}
        DWORD code=1;check(GetExitCodeProcess(process.value,&code)!=0,"Cannot read MPI exit code");
        if(terminal=="cancelled"&&(cancelling||std::filesystem::exists(argv[6]))){std::cout<<pending<<std::endl;return 2;}
        if(code==0&&terminal=="completed"){std::cout<<pending<<std::endl;return 0;}
        if(terminal=="failed"){std::cout<<pending<<std::endl;return 1;}
        throw std::runtime_error("MPI launcher exited without a complete result, exit code "+std::to_string(code));
    }catch(const std::exception& e){
        if(started&&job.value){TerminateJobObject(job.value,1);try{wait_empty(job.value,3000);}catch(...){}}
        solver_io::event({{"run_id",id},{"state","failed"},{"error",{{"code","MPI_HOST_ERROR"},{"message",e.what()}}}});return 1;
    }
}
