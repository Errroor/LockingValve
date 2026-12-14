// Запускает отдельный процесс расчёта и обрабатывает его сообщения без блокировки окна.
// Отслеживает прогресс, отмену, ошибки и завершение.

#pragma once
#include "lockingvalve/solver.hpp"
#include <QCoreApplication>
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QProcess>
#include <QSaveFile>
#include <QTemporaryDir>
#include <QTimer>
#include <functional>
#include <memory>

enum class JobState {Idle,Queued,Running,Cancelling,Completed,Failed,Cancelled};
inline const char* job_state_name(JobState s){switch(s){
case JobState::Idle:return "idle";case JobState::Queued:return "queued";case JobState::Running:return "running";
case JobState::Cancelling:return "cancelling";case JobState::Completed:return "completed";case JobState::Failed:return "failed";case JobState::Cancelled:return "cancelled";}return "failed";}
inline QString job_state_label(JobState s){switch(s){
case JobState::Idle:return "Нет задания";case JobState::Queued:return "В очереди";case JobState::Running:return "Выполняется";
case JobState::Cancelling:return "Ожидается отмена";case JobState::Completed:return "Завершено";case JobState::Failed:return "Ошибка";case JobState::Cancelled:return "Отменено";}return "Ошибка";}
// Время ожидания сообщений и задержка до принудительной остановки задаются в миллисекундах.
struct RunnerOptions {QString program;QStringList prefixArguments;int silenceWarningMs=30000,stopGraceMs=2000;bool mpi=false;int processes=1;};
class RunController final:public QObject {
    QProcess* process_;
    QTimer* monitor_;
    std::unique_ptr<QTemporaryDir> directory_;
    RunnerOptions options_;
    QByteArray buffer_,stderr_;
    QString terminal_,error_,errorCode_;
    JobState state_=JobState::Idle;
    bool active_=false,forcedCancel_=false,silenceReported_=false;
    double lastProgress_=0,wallTime_=0;
    QElapsedTimer elapsed_,lastEvent_;
    lockingvalve::SolverRequest request_;
    lockingvalve::Json events_=lockingvalve::Json::array();
    void saveJournal(){
        if(!directory_)return;
        lockingvalve::Json log={{"format","lockingvalve-job-log"},{"schema_version",1},{"run_id",request_.run_id},{"input_revision",request_.input_revision},
            {"state",job_state_name(state_)},{"progress",lastProgress_},{"complete",state_==JobState::Completed},{"events",events_},{"implementation",options_.mpi?"mpi":"sequential"},{"processes",options_.processes},
            {"wall_s",wallTime_},{"error_code",errorCode_.toStdString()},{"diagnostic",error_.toStdString()},{"stderr",QString::fromUtf8(stderr_).toStdString()}};
        QSaveFile file(journalPath());auto bytes=QByteArray::fromStdString(log.dump());
        if(!file.open(QIODevice::WriteOnly)||file.write(bytes)!=bytes.size()||!file.commit())if(warning)warning("Не удалось сохранить журнал запуска");
    }
    void record(const char* event,const QString& message={}){
        events_.push_back({{"event",event},{"elapsed_ms",elapsed_.isValid()?elapsed_.elapsed():0},{"state",job_state_name(state_)},{"message",message.toStdString()}});saveJournal();
    }
    void transition(JobState s){state_=s;record("state");if(stateChanged)stateChanged(s);}
    void finish(JobState s,const QString& message){if(!active_)return;wallTime_=elapsed_.nsecsElapsed()/1e9;active_=false;monitor_->stop();transition(s);if(done)done(s==JobState::Completed,message);}
    void fault(const QString& code,const QString& message){if(error_.isEmpty()){errorCode_=code;error_=message;record("error",message);}process_->kill();}
    // Сообщение решателя может прийти частями, поэтому сохраняем незавершённую строку в буфере.
    void output(){
        using namespace std;
        buffer_+=process_->readAllStandardOutput();if(buffer_.size()>65536){fault("PROTOCOL_SIZE","Слишком большой ответ расчетного процесса");return;}
        while(buffer_.contains('\n')){
            auto end=buffer_.indexOf('\n');auto line=buffer_.left(end).trimmed();buffer_.remove(0,end+1);if(line.isEmpty())continue;
            try{
                auto j=lockingvalve::Json::parse(line.toStdString());
                if(!j.is_object()||!j.contains("state")||!j.at("state").is_string()||!j.contains("run_id"))throw runtime_error("Missing event identity or state");
                auto s=j.at("state").get<string>();
                if(j.at("run_id")!=request_.run_id&&!(s=="failed"&&j.at("run_id")==""))throw runtime_error("Unexpected run identity");
                if(!terminal_.isEmpty())throw runtime_error("Event after terminal state");
                if(s=="running"){
                    if(j.size()!=3||!j.contains("progress")||!j.at("progress").is_number())throw runtime_error("Missing progress");
                    double p=j.at("progress").get<double>();if(!isfinite(p)||p<lastProgress_||p>1)throw runtime_error("Invalid or decreasing progress");
                    lastProgress_=p;if(progress)progress(p);
                }else if(s=="completed"){
                    if(j.size()!=3||j.at("progress")!=1)throw runtime_error("Invalid completion event");terminal_="completed";
                }else if(s=="cancelled"){
                    if(j.size()!=2||state_!=JobState::Cancelling)throw runtime_error("Unexpected cancellation");terminal_="cancelled";
                }else if(s=="failed"){
                    if(j.size()!=3||!j.at("error").is_object()||j.at("error").size()!=2)throw runtime_error("Invalid error event");
                    auto code=j.at("error").at("code").get<string>();auto message=j.at("error").at("message").get<string>();
                    if(code.empty()||message.empty())throw runtime_error("Empty solver diagnostic");terminal_="failed";errorCode_=QString::fromStdString(code);error_=QString::fromStdString(message);
                }else throw runtime_error("Unknown process state");
                lastEvent_.restart();silenceReported_=false;record("solver_event",QString::fromStdString(s));
            }catch(const exception& e){fault("PROTOCOL_ERROR","Ошибка протокола: "+QString::fromUtf8(e.what()));return;}
        }
    }
    void stderrOutput(){stderr_+=process_->readAllStandardError();if(stderr_.size()>16384)stderr_=stderr_.right(16384);}
    // Проверяем код завершения и содержимое результата до показа статуса задания.
    void exited(int code,QProcess::ExitStatus status){
        using namespace std;
        if(!active_)return;output();stderrOutput();
        if(!buffer_.trimmed().isEmpty()&&error_.isEmpty()){errorCode_="PROTOCOL_TRUNCATED";error_="Неполное сообщение расчетного процесса";}
        if(!error_.isEmpty()){finish(JobState::Failed,error_);return;}
        if((code==2&&status==QProcess::NormalExit&&terminal_=="cancelled")||forcedCancel_){finish(JobState::Cancelled,"Расчет отменен");return;}
        if(code!=0||status!=QProcess::NormalExit||terminal_!="completed"){
            errorCode_=status==QProcess::CrashExit?"PROCESS_CRASH":"PROCESS_EXIT";
            error_=status==QProcess::CrashExit?"Расчетный процесс аварийно завершен":"Расчетный процесс завершился без полного результата";
            if(!stderr_.isEmpty())error_+="\n"+QString::fromUtf8(stderr_);finish(JobState::Failed,error_);return;
        }
        try{
            QFile file(resultPath());if(!file.open(QIODevice::ReadOnly)||file.size()>512*1024*1024)throw runtime_error("Cannot read result file");
            auto j=lockingvalve::Json::parse(file.readAll().toStdString());if(options_.mpi)lockingvalve::validate_mpi_result(request_,j,options_.processes);else lockingvalve::validate_result(request_,j);result=std::move(j);lastProgress_=1;if(progress)progress(1);finish(JobState::Completed,"Расчет завершен");
        }catch(const exception& e){errorCode_="RESULT_INVALID";error_="Ошибка результата: "+QString::fromUtf8(e.what());finish(JobState::Failed,error_);}
    }
public:
    std::function<void(double)> progress;
    std::function<void(JobState)> stateChanged;
    std::function<void(const QString&)> warning;
    std::function<void(bool,const QString&)> done;
    lockingvalve::Json result;
    explicit RunController(QObject* parent=nullptr,RunnerOptions options={}):QObject(parent),options_(std::move(options)){
        using namespace std;
        process_=new QProcess(this);process_->setObjectName("thermalSolverProcess");monitor_=new QTimer(this);monitor_->setInterval(max(10,min(1000,options_.silenceWarningMs)));
        connect(monitor_,&QTimer::timeout,this,[this]{if(active_&&!silenceReported_&&lastEvent_.elapsed()>=options_.silenceWarningMs){silenceReported_=true;auto message="Нет новых сообщений решателя. Расчет не подтвержден; можно запросить отмену.";record("silence",message);if(warning)warning(message);}});
        connect(process_,&QProcess::started,this,[this]{if(active_&&state_==JobState::Queued)transition(JobState::Running);});
        connect(process_,&QProcess::readyReadStandardOutput,this,[this]{if(active_)output();});
        connect(process_,&QProcess::readyReadStandardError,this,[this]{stderrOutput();});
        connect(process_,&QProcess::errorOccurred,this,[this](QProcess::ProcessError error){if(error==QProcess::FailedToStart&&active_){errorCode_="START_FAILED";error_="Не удалось запустить решатель: "+process_->errorString();finish(JobState::Failed,error_);}});
        connect(process_,&QProcess::finished,this,[this](int code,QProcess::ExitStatus status){exited(code,status);});
    }
    bool running()const{return active_;}
    double wallSeconds()const{return wallTime_;}
    void configure(RunnerOptions options){
        using namespace std;
        if(active_)throw runtime_error("Cannot change a running job");options_=std::move(options);monitor_->setInterval(max(10,min(1000,options_.silenceWarningMs)));}
    JobState state()const{return state_;}
    QString errorCode()const{return errorCode_;}
    const lockingvalve::SolverRequest& request()const{return request_;}
    QString resultPath()const{return directory_?directory_->filePath("result.json"):QString();}
    QString requestPath()const{return directory_?directory_->filePath("request.json"):QString();}
    QString journalPath()const{return directory_?directory_->filePath("job-log.json"):QString();}
    void start(const lockingvalve::SolverRequest& request){
        using namespace std;
        if(active_)throw runtime_error("Calculation is already running");auto encoded=lockingvalve::encode_request(request);
        if(options_.mpi&&(options_.program.isEmpty()||!lockingvalve::valid_partition(request,options_.processes)))throw invalid_argument("Проверьте запуск MPI и число процессов. Для МКЭ оно не должно превышать число осевых узловых слоев (Nz + 1).");
        auto directory=make_unique<QTemporaryDir>(QDir::tempPath()+"/LockingValve-run-XXXXXX");if(!directory->isValid())throw runtime_error("Cannot create run directory");
        QSaveFile file(directory->filePath("request.json"));auto data=QByteArray::fromStdString(encoded.dump());
        if(!file.open(QIODevice::WriteOnly)||file.write(data)!=data.size()||!file.commit())throw runtime_error("Cannot save input snapshot");
        directory->setAutoRemove(false);directory_=std::move(directory);request_=request;buffer_.clear();stderr_.clear();result=lockingvalve::Json();events_=lockingvalve::Json::array();
        terminal_.clear();error_.clear();errorCode_.clear();forcedCancel_=silenceReported_=false;lastProgress_=0;wallTime_=0;active_=true;elapsed_.start();lastEvent_.start();transition(JobState::Queued);
        auto program=options_.program;if(program.isEmpty()){
            program=QCoreApplication::applicationDirPath()+"/lockingvalve_solver";
#ifdef Q_OS_WIN
            program+=".exe";
#endif
        }
        auto args=options_.prefixArguments;args<<requestPath()<<resultPath()<<directory_->filePath("cancel.flag");process_->setProgram(program);process_->setArguments(args);process_->start();monitor_->start();
    }
    // Сначала уведомляем решатель об отмене, затем контролируем завершение процесса.
    void cancel(){
        if(!active_||state_==JobState::Cancelling)return;transition(JobState::Cancelling);QFile flag(directory_->filePath("cancel.flag"));
        if(!flag.open(QIODevice::WriteOnly)||flag.write("cancel\n")!=7)record("cancel_flag_error","Не удалось передать запрос отмены; ожидается принудительная остановка");
        flag.close();auto run=request_.run_id;
        QTimer::singleShot(options_.stopGraceMs,this,[this,run]{if(active_&&state_==JobState::Cancelling&&request_.run_id==run){if(options_.mpi){errorCode_="MPI_STOP_UNCONFIRMED";error_="Программа запуска MPI не подтвердила остановку группы процессов";}else forcedCancel_=true;record("forced_stop");process_->kill();}});
    }
};
