// Управляет деревом процессов MPI в Windows. При отмене расчёта или закрытии приложения завершает
// связанные процессы вместе с программой запуска.

// Этот процесс управляет запуском MPI в Windows. Графическому приложению не требуется загружать среду MPI.
#define NOMINMAX
#define _WIN32_WINNT 0x0A00
#include <windows.h>
#include "solver_io.hpp"
#include <chrono>
#include <thread>
using namespace std;

using namespace lockingvalve;
namespace {
struct Handle {
    HANDLE value=nullptr;
    ~Handle(){if(value&&value!=INVALID_HANDLE_VALUE)CloseHandle(value);}
    Handle()=default;Handle(const Handle&)=delete;Handle& operator=(const Handle&)=delete;
};
void check(bool ok,const char* message){if(!ok)throw runtime_error(string(message)+" (Windows "+to_string(GetLastError())+")");}
wstring quote(const wstring& arg){
    wstring out=L"\"";size_t slashes=0;
    for(wchar_t c:arg){if(c==L'\\'){++slashes;continue;}if(c==L'\"'){out.append(slashes*2+1,L'\\');out+=c;}else{out.append(slashes,L'\\');out+=c;}slashes=0;}
    out.append(slashes*2,L'\\');return out+L"\"";
}
DWORD active_processes(HANDLE job){JOBOBJECT_BASIC_ACCOUNTING_INFORMATION info{};check(QueryInformationJobObject(job,JobObjectBasicAccountingInformation,&info,sizeof(info),nullptr)!=0,"Cannot query MPI process group");return info.ActiveProcesses;}
bool wait_empty(HANDLE job,int milliseconds){auto end=chrono::steady_clock::now()+chrono::milliseconds(milliseconds);do{if(active_processes(job)==0)return true;this_thread::sleep_for(chrono::milliseconds(10));}while(chrono::steady_clock::now()<end);return active_processes(job)==0;}
struct Attributes {
    vector<unsigned char> memory;
    LPPROC_THREAD_ATTRIBUTE_LIST list=nullptr;
    explicit Attributes(HANDLE* job){SIZE_T size=0;InitializeProcThreadAttributeList(nullptr,1,0,&size);memory.resize(size);list=reinterpret_cast<LPPROC_THREAD_ATTRIBUTE_LIST>(memory.data());check(InitializeProcThreadAttributeList(list,1,0,&size)!=0,"Cannot initialize MPI process attributes");check(UpdateProcThreadAttribute(list,0,PROC_THREAD_ATTRIBUTE_JOB_LIST,job,sizeof(HANDLE),nullptr,nullptr)!=0,"Cannot assign MPI group at process creation");}
    ~Attributes(){if(list)DeleteProcThreadAttributeList(list);}
};
}
int wmain(int argc,wchar_t** argv){
    if(argc!=7)return 1;
    // Объект задания Windows объединяет дочерние процессы, чтобы завершать их вместе.
    Handle job,process,thread,readPipe,writePipe;string id;bool started=false;
    try{
        auto q=decode_request(solver_io::load(argv[4]));id=q.run_id;size_t used=0;int processes=stoi(argv[3],&used);
        if(used!=wstring(argv[3]).size()||!valid_partition(q,processes))throw invalid_argument("Too many MPI processes for the selected mesh");
        if(!filesystem::is_regular_file(argv[1])||!filesystem::is_regular_file(argv[2]))throw runtime_error("MPI runtime or solver executable is unavailable");
        if(filesystem::exists(argv[5]))throw runtime_error("Result file already exists");
        if(filesystem::exists(argv[6])){solver_io::event({{"run_id",id},{"state","cancelled"}});return 2;}
        job.value=CreateJobObjectW(nullptr,nullptr);check(job.value!=nullptr,"Cannot create MPI process group");
        JOBOBJECT_EXTENDED_LIMIT_INFORMATION limits{};limits.BasicLimitInformation.LimitFlags=JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE;
        check(SetInformationJobObject(job.value,JobObjectExtendedLimitInformation,&limits,sizeof(limits))!=0,"Cannot protect MPI process group");
        SECURITY_ATTRIBUTES security{sizeof(security),nullptr,TRUE};check(CreatePipe(&readPipe.value,&writePipe.value,&security,0)!=0,"Cannot create MPI event pipe");check(SetHandleInformation(readPipe.value,HANDLE_FLAG_INHERIT,0)!=0,"Cannot protect MPI event pipe");
        Attributes attributes(&job.value);STARTUPINFOEXW info{};info.StartupInfo.cb=sizeof(info);info.StartupInfo.dwFlags=STARTF_USESTDHANDLES;info.StartupInfo.hStdOutput=writePipe.value;info.StartupInfo.hStdError=GetStdHandle(STD_ERROR_HANDLE);info.StartupInfo.hStdInput=GetStdHandle(STD_INPUT_HANDLE);info.lpAttributeList=attributes.list;
        wstring command=quote(argv[1])+L" -n "+to_wstring(processes)+L" "+quote(argv[2])+L" "+quote(argv[4])+L" "+quote(argv[5])+L" "+quote(argv[6]);PROCESS_INFORMATION created{};
        check(CreateProcessW(argv[1],command.data(),nullptr,nullptr,TRUE,EXTENDED_STARTUPINFO_PRESENT|CREATE_NO_WINDOW,nullptr,nullptr,&info.StartupInfo,&created)!=0,"Cannot launch local MPI");
        process.value=created.hProcess;thread.value=created.hThread;started=true;CloseHandle(writePipe.value);writePipe.value=nullptr;
        string buffer,pending,terminal;bool cancelling=false,forced=false;auto cancelTime=chrono::steady_clock::now();
        auto drain=[&]{DWORD available=0;while(PeekNamedPipe(readPipe.value,nullptr,0,nullptr,&available,nullptr)&&available){char bytes[4096];DWORD count=0;check(ReadFile(readPipe.value,bytes,min<DWORD>(available,sizeof(bytes)),&count,nullptr)!=0,"Cannot read MPI events");buffer.append(bytes,count);if(buffer.size()>65536)throw runtime_error("MPI event exceeds 64 KiB");size_t end=0;while((end=buffer.find('\n'))!=string::npos){auto line=buffer.substr(0,end);buffer.erase(0,end+1);if(line.empty()||line=="\r")continue;auto event=Json::parse(line);auto state=event.at("state").get<string>();if(!terminal.empty())throw runtime_error("MPI event follows terminal event");if(state=="completed"||state=="cancelled"||state=="failed"){terminal=state;pending=line;}else cout<<line<<endl;}}};
        while(true){
            drain();auto wait=WaitForSingleObject(process.value,20);check(wait!=WAIT_FAILED,"Cannot observe MPI launcher");if(wait==WAIT_OBJECT_0)break;
            if(filesystem::exists(argv[6])){if(!cancelling){cancelling=true;cancelTime=chrono::steady_clock::now();}else if(chrono::steady_clock::now()-cancelTime>chrono::seconds(2)){check(TerminateJobObject(job.value,2)!=0,"Cannot stop MPI process group");forced=true;break;}}
        }
        if(!wait_empty(job.value,3000)){check(TerminateJobObject(job.value,1)!=0,"Cannot clean up MPI process group");check(wait_empty(job.value,3000),"MPI process group did not stop");throw runtime_error("MPI child processes did not terminate normally");}
        drain();if(!buffer.empty()&&!forced)throw runtime_error("Incomplete MPI event");
        if(forced){solver_io::event({{"run_id",id},{"state","cancelled"}});return 2;}
        DWORD code=1;check(GetExitCodeProcess(process.value,&code)!=0,"Cannot read MPI exit code");
        if(terminal=="cancelled"&&(cancelling||filesystem::exists(argv[6]))){cout<<pending<<endl;return 2;}
        if(code==0&&terminal=="completed"){cout<<pending<<endl;return 0;}
        if(terminal=="failed"){cout<<pending<<endl;return 1;}
        throw runtime_error("MPI launcher exited without a complete result, exit code "+to_string(code));
    }catch(const exception& e){
        if(started&&job.value){TerminateJobObject(job.value,1);try{wait_empty(job.value,3000);}catch(...){}}
        solver_io::event({{"run_id",id},{"state","failed"},{"error",{{"code","MPI_HOST_ERROR"},{"message",e.what()}}}});return 1;
    }
}
