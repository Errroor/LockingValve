// Управляет очередью расчётов для нескольких режимов прогрева. Следит за состоянием каждого
// задания и собирает результаты пакета.
// Распределением сетки внутри одного MPI-расчёта занимается ядро НИР.

#pragma once
#include "run_controller.hpp"
#include <QUuid>
#include <set>

struct BatchItem {
    lockingvalve::SolverRequest request;
    JobState state=JobState::Queued;
    double progress=0;
    QString message,snapshotPath,requestPath,resultPath,journalPath;
    double compute_s=0,wall_s=0;
    bool mpi=false;
    int processes=1;
};
// Частичный результат позволяет анализировать завершённые режимы при сбое остальных.
enum class BatchState {Idle,Running,Completed,Partial,Failed,Cancelled};
inline const char* batch_state_name(BatchState s){switch(s){case BatchState::Idle:return "idle";case BatchState::Running:return "running";case BatchState::Completed:return "completed";case BatchState::Partial:return "partial";case BatchState::Failed:return "failed";case BatchState::Cancelled:return "cancelled";}return "failed";}
inline QString batch_state_label(BatchState s){switch(s){case BatchState::Idle:return "Нет пакета";case BatchState::Running:return "Выполняется пакет";case BatchState::Completed:return "Пакет завершен";case BatchState::Partial:return "Пакет завершен частично";case BatchState::Failed:return "Пакет завершен с ошибками";case BatchState::Cancelled:return "Пакет отменен";}return "Ошибка";}
class BatchController final:public QObject {
    RunController* worker_;
    RunnerOptions options_;
    std::vector<BatchItem> items_;
    std::unique_ptr<QTemporaryDir> directory_;
    QString id_;
    BatchState state_=BatchState::Idle;
    bool active_=false,cancelling_=false;
    size_t next_=0,current_=size_t(-1);
    quint64 generation_=0;
    void save(){
        lockingvalve::Json entries=lockingvalve::Json::array();
        for(auto& item:items_)entries.push_back({{"mode_id",item.request.mode_id},{"run_id",item.request.run_id},{"input_revision",item.request.input_revision},
            {"state",job_state_name(item.state)},{"progress",item.progress},{"complete",item.state==JobState::Completed},{"message",item.message.toStdString()},{"implementation",item.mpi?"mpi":"sequential"},{"processes",item.processes},
            {"snapshot_file",item.snapshotPath.toStdString()},{"request_file",item.requestPath.toStdString()},{"result_file",item.resultPath.toStdString()},{"journal_file",item.journalPath.toStdString()}});
        lockingvalve::Json manifest={{"format","lockingvalve-batch"},{"schema_version",1},{"batch_id",id_.toStdString()},
            {"state",batch_state_name(state_)},{"complete",state_==BatchState::Completed},{"policy","sequential-continue-on-error"},{"runs",entries}};
        QSaveFile file(manifestPath());auto bytes=QByteArray::fromStdString(manifest.dump());
        if(!file.open(QIODevice::WriteOnly)||file.write(bytes)!=bytes.size()||!file.commit())if(warning)warning("Не удалось сохранить журнал пакета");
    }
    void notify(size_t index){save();if(changed)changed(index);}
    // Номер поколения защищает новый пакет от отложенных вызовов предыдущего.
    void later(){auto generation=generation_;QTimer::singleShot(0,this,[this,generation]{if(active_&&generation==generation_)advance();});}
    void advance(){
        using namespace std;
        current_=size_t(-1);
        if(cancelling_)for(size_t i=next_;i<items_.size();++i){items_[i].state=JobState::Cancelled;items_[i].message="Не запускался: пакет отменен";notify(i);}
        if(cancelling_||next_==items_.size()){
            size_t completed=0,failed=0;for(auto& item:items_){completed+=item.state==JobState::Completed;failed+=item.state==JobState::Failed;}
            state_=completed==items_.size()?BatchState::Completed:completed?BatchState::Partial:failed?BatchState::Failed:BatchState::Cancelled;
            active_=false;save();if(finished)finished();return;
        }
        current_=next_++;auto& item=items_[current_];
        try{worker_->start(item.request);item.requestPath=worker_->requestPath();item.resultPath=worker_->resultPath();item.journalPath=worker_->journalPath();notify(current_);}
        catch(const exception& e){item.state=JobState::Failed;item.message="Не удалось создать запуск: "+QString::fromUtf8(e.what());notify(current_);later();}
    }
public:
    std::function<void(size_t)> changed;
    std::function<void()> finished;
    std::function<void(const QString&)> warning;
    explicit BatchController(QObject* parent=nullptr,RunnerOptions options={}):QObject(parent),options_(options){
        worker_=new RunController(this,std::move(options));
        worker_->stateChanged=[this](JobState s){if(current_>=items_.size())return;items_[current_].state=s;notify(current_);};
        worker_->progress=[this](double p){if(current_>=items_.size())return;items_[current_].progress=p;notify(current_);};
        worker_->warning=[this](const QString& message){if(warning)warning(message);};
        worker_->done=[this](bool ok,const QString& message){if(current_>=items_.size())return;auto& item=items_[current_];item.message=message;item.wall_s=worker_->wallSeconds();item.state=worker_->state();item.requestPath=worker_->requestPath();item.resultPath=worker_->resultPath();item.journalPath=worker_->journalPath();if(ok){item.progress=1;item.compute_s=worker_->result.at("compute_s");}notify(current_);later();};
    }
    bool running()const{return active_;}
    void configure(RunnerOptions options){
        using namespace std;
        if(active_)throw runtime_error("Cannot change a running batch");worker_->configure(options);options_=std::move(options);}
    BatchState state()const{return state_;}
    const std::vector<BatchItem>& items()const{return items_;}
    size_t currentIndex()const{return current_;}
    QString id()const{return id_;}
    QString manifestPath()const{return directory_?directory_->filePath("batch.json"):QString();}
    // Каждому режиму соответствует отдельное задание со своим состоянием и результатом.
    void start(const std::vector<lockingvalve::SolverRequest>& requests){
        using namespace std;
        if(active_)throw runtime_error("A batch is already running");
        if(requests.empty()||requests.size()>64)throw invalid_argument("Choose between 1 and 64 included modes");
        set<string> ids,modes;double total=0;vector<lockingvalve::Json> encoded;
        auto project=lockingvalve::encode(requests.front().project);auto revision=requests.front().input_revision;
        for(auto& q:requests){
            if(!ids.insert(q.run_id).second||!modes.insert(q.mode_id).second)throw invalid_argument("Duplicate batch mode or run identity");
            if(lockingvalve::encode(q.project)!=project||q.input_revision!=revision||q.nr!=requests.front().nr||q.nz!=requests.front().nz||q.duration_s!=requests.front().duration_s||q.max_step_s!=requests.front().max_step_s||q.output_interval_s!=requests.front().output_interval_s)throw invalid_argument("Batch inputs and numerical settings must share one snapshot");
            encoded.push_back(lockingvalve::encode_request(q));total+=double(q.nr)*q.nz*(ceil(q.duration_s/q.output_interval_s)+1);
            if(options_.mpi&&(!lockingvalve::valid_partition(q,options_.processes)||options_.program.isEmpty()))throw invalid_argument("Проверьте запуск MPI и число процессов. Для МКЭ оно не должно превышать число осевых узловых слоев (Nz + 1).");
        }
        if(total>16000000)throw invalid_argument("Batch output exceeds 16000000 temperatures");
        auto directory=make_unique<QTemporaryDir>(QDir::tempPath()+"/LockingValve-batch-XXXXXX");if(!directory->isValid())throw runtime_error("Cannot create batch directory");
        vector<BatchItem> items;
        for(size_t i=0;i<requests.size();++i){auto filename=directory->filePath(QString("input-%1.json").arg(i));QSaveFile file(filename);auto bytes=QByteArray::fromStdString(encoded[i].dump());if(!file.open(QIODevice::WriteOnly)||file.write(bytes)!=bytes.size()||!file.commit())throw runtime_error("Cannot save batch snapshot");BatchItem item;item.request=requests[i];item.snapshotPath=filename;item.mpi=options_.mpi;item.processes=options_.processes;items.push_back(std::move(item));}
        directory->setAutoRemove(false);directory_=std::move(directory);items_=std::move(items);id_=QUuid::createUuid().toString(QUuid::WithoutBraces);state_=BatchState::Running;active_=true;cancelling_=false;current_=size_t(-1);next_=0;++generation_;save();for(size_t i=0;i<items_.size();++i)if(changed)changed(i);later();
    }
    void cancel(){if(!active_||cancelling_)return;cancelling_=true;if(worker_->running())worker_->cancel();else later();}
    lockingvalve::Json loadResult(size_t index)const{
        using namespace std;
        auto& item=items_.at(index);if(item.state!=JobState::Completed)throw runtime_error("Mode has no complete result");QFile file(item.resultPath);if(!file.open(QIODevice::ReadOnly)||file.size()>512*1024*1024)throw runtime_error("Cannot read batch result");auto result=lockingvalve::Json::parse(file.readAll().toStdString());if(item.mpi)lockingvalve::validate_mpi_result(item.request,result,item.processes);else lockingvalve::validate_result(item.request,result);return result;
    }
};
