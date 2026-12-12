#pragma once
#include "batch_controller.hpp"
#include "scaling_chart.hpp"
#include "lockingvalve/comparison.hpp"
#include <QComboBox>
#include <QDateTime>
#include <QFileDialog>
#include <QFrame>
#include <QFutureWatcher>
#include <QLabel>
#include <QPushButton>
#include <QSysInfo>
#include <QThread>
#include <QSignalBlocker>
#include <QVBoxLayout>
#include <QtConcurrent/QtConcurrentRun>
#include <map>

inline lockingvalve::Json execution_environment(const RunnerOptions& options){
#ifdef _MSC_FULL_VER
    std::string compiler="MSVC "+std::to_string(_MSC_FULL_VER);
#else
    std::string compiler=__VERSION__;
#endif
#ifdef NDEBUG
    const char* build="Release";
#else
    const char* build="Debug";
#endif
    return {{"os",QSysInfo::prettyProductName().toStdString()},{"architecture",QSysInfo::currentCpuArchitecture().toStdString()},
        {"logical_processors",std::max(1,QThread::idealThreadCount())},{"compiler",compiler},{"build",build},{"qt",qVersion()},
        {"launcher",options.program.toStdString()},{"implementation",options.mpi?"mpi":"sequential"},{"processes",options.processes}};
}
class ComparisonPanel final:public QFrame {
    struct StoredRun {BatchItem item;lockingvalve::Json environment;};
    struct Outcome {lockingvalve::Json protocol;QString error;};
    std::vector<StoredRun> runs_;
    QComboBox *sequential_,*mpi_;
    QPushButton *compare_,*save_;
    QLabel* status_;
    ScalingChart* scaling_;
    std::optional<lockingvalve::SolverRequest> scalingRequest_;
    QFutureWatcher<Outcome>* watcher_;
    lockingvalve::Json protocol_;
    bool busy_=false;
    void invalidate(){protocol_=lockingvalve::Json();save_->setEnabled(false);setProperty("protocolPath",QString());status_->setText("Выберите завершённые запуски обеих реализаций.");}
    void refresh(){
        auto seqId=sequential_->currentData(),mpiId=mpi_->currentData();QSignalBlocker a(sequential_),b(mpi_);sequential_->clear();mpi_->clear();
        for(auto& run:runs_){QString name;for(auto& mode:run.item.request.project.modes)if(mode.id==run.item.request.mode_id)name=QString::fromStdString(mode.name);auto id=QString::fromStdString(run.item.request.run_id);auto caption=name+" · "+(run.item.mpi?QString("MPI ×%1").arg(run.item.processes):QString("последовательный"))+" · "+id.left(8);(run.item.mpi?mpi_:sequential_)->addItem(caption,id);}
        int seqIndex=sequential_->findData(seqId),mpiIndex=mpi_->findData(mpiId);sequential_->setCurrentIndex(seqIndex>=0?seqIndex:sequential_->count()-1);mpi_->setCurrentIndex(mpiIndex>=0?mpiIndex:mpi_->count()-1);
        if(sequential_->currentData()!=seqId||mpi_->currentData()!=mpiId)invalidate();
    }
    StoredRun selected(QComboBox* combo)const{auto id=combo->currentData().toString().toStdString();auto it=std::find_if(runs_.begin(),runs_.end(),[&](auto& run){return run.item.request.run_id==id;});if(it==runs_.end())throw std::invalid_argument("Выберите два завершённых расчёта");return *it;}
    static lockingvalve::Json read(const QString& path){QFile file(path);if(!file.open(QIODevice::ReadOnly)||file.size()>512*1024*1024)throw std::runtime_error("Файл результата недоступен или слишком большой");return lockingvalve::Json::parse(file.readAll().toStdString());}
    void start(){
        if(busy_)return;invalidate();
        try{auto seq=selected(sequential_),mpi=selected(mpi_);busy_=true;compare_->setEnabled(false);sequential_->setEnabled(false);mpi_->setEnabled(false);status_->setText("Проверяю снимки и сравниваю сохранённые поля…");
            watcher_->setFuture(QtConcurrent::run([seq,mpi]{Outcome out;try{auto environment=seq.environment;environment["sequential_run"]=seq.environment;environment["mpi_run"]=mpi.environment;out.protocol=lockingvalve::compare_results(seq.item.request,read(seq.item.resultPath),mpi.item.request,read(mpi.item.resultPath),mpi.item.processes,environment);out.protocol["created_utc"]=QDateTime::currentDateTimeUtc().toString(Qt::ISODate).toStdString();out.protocol["files"]={{"sequential_result",seq.item.resultPath.toStdString()},{"mpi_result",mpi.item.resultPath.toStdString()}};}catch(const std::exception& e){out.error=QString::fromUtf8(e.what());}return out;}));
        }catch(const std::exception& e){busy_=false;compare_->setEnabled(true);sequential_->setEnabled(true);mpi_->setEnabled(true);status_->setText(QString::fromUtf8(e.what()));}
    }
    void completed(){
        auto out=watcher_->result();busy_=false;compare_->setEnabled(true);sequential_->setEnabled(true);mpi_->setEnabled(true);refresh();if(!out.error.isEmpty()){status_->setText("Сравнение не выполнено: "+out.error);return;}
        if(sequential_->currentData().toString().toStdString()!=out.protocol.at("sequential").at("request").at("run_id").get<std::string>()||mpi_->currentData().toString().toStdString()!=out.protocol.at("mpi").at("request").at("run_id").get<std::string>()){invalidate();status_->setText("Пара запусков изменилась. Выполните сравнение выбранной пары.");return;}
        protocol_=std::move(out.protocol);
        auto measured=lockingvalve::decode_request(protocol_.at("sequential").at("request"));
        if(scalingRequest_&&!lockingvalve::comparison_differences(*scalingRequest_,measured).empty())scaling_->speedups.clear();scalingRequest_=measured;
        scaling_->speedups[protocol_.at("mpi").at("processes").get<int>()]=protocol_.at("time_ratio").get<double>();scaling_->update();QTemporaryDir directory(QDir::tempPath()+"/LockingValve-comparison-XXXXXX");auto filename=directory.filePath("comparison.json");QSaveFile file(filename);auto bytes=QByteArray::fromStdString(protocol_.dump(2));
        if(!directory.isValid()||!file.open(QIODevice::WriteOnly)||file.write(bytes)!=bytes.size()||!file.commit()){invalidate();status_->setText("Не удалось сохранить протокол сравнения");return;}
        directory.setAutoRemove(false);setProperty("protocolPath",filename);save_->setEnabled(true);auto& metric=protocol_.at("metric");
        status_->setText(QString("%1\nМаксимум |T MPI − T посл.|: %2 °C · целевой предел: 0,01 °C\nВремя ядра: последовательный %3 с; MPI %4 с · процессов: %5\nУскорение S = T1 / Tp: %6 · эффективность E = S / p: %8. Требование ускорения 2× и физическая точность не проверены.\nПротокол: %7")
            .arg(metric.at("within_target").get<bool>()?"Сверка в пределах целевого допуска":"Целевой допуск сверки превышен").arg(metric.at("value").get<double>(),0,'g',15)
            .arg(protocol_.at("sequential").at("compute_s").get<double>(),0,'g',6).arg(protocol_.at("mpi").at("compute_s").get<double>(),0,'g',6).arg(protocol_.at("mpi").at("processes").get<int>()).arg(protocol_.at("time_ratio").get<double>(),0,'g',6).arg(filename).arg(protocol_.at("time_ratio").get<double>()/protocol_.at("mpi").at("processes").get<int>(),0,'g',6));
        if(protocol_.at("sequential").contains("wall_s")&&protocol_.at("mpi").contains("wall_s")&&protocol_.at("sequential").at("wall_s").is_number()&&protocol_.at("mpi").at("wall_s").is_number())status_->setText(status_->text()+QString("\nПолный запуск с проверкой и сохранением: последовательно %1 с; MPI %2 с").arg(protocol_.at("sequential").at("wall_s").get<double>(),0,'f',3).arg(protocol_.at("mpi").at("wall_s").get<double>(),0,'f',3));
    }
    void saveProtocol(){if(protocol_.is_null())return;auto chosen=QFileDialog::getSaveFileName(this,"Сохранить протокол",{},"JSON (*.json)");if(chosen.isEmpty())return;QSaveFile file(chosen);auto bytes=QByteArray::fromStdString(protocol_.dump(2));if(!file.open(QIODevice::WriteOnly)||file.write(bytes)!=bytes.size()||!file.commit())status_->setText("Не удалось сохранить копию протокола");}
public:
    explicit ComparisonPanel(QWidget* parent=nullptr):QFrame(parent){
        setObjectName("comparisonPanel");auto layout=new QVBoxLayout(this);layout->setContentsMargins(24,24,24,24);auto title=new QLabel("Сравнение последовательного и MPI-расчётов");title->setProperty("role","section");layout->addWidget(title);
        auto help=new QLabel("Сравниваются все ячейки во все сохранённые моменты. Входы, сетка, временные настройки и версия модели должны совпадать. Список хранит последние 128 завершённых запусков текущей сессии.");help->setWordWrap(true);layout->addWidget(help);
        layout->addWidget(new QLabel("Последовательный запуск"));sequential_=new QComboBox;sequential_->setObjectName("compareSequential");layout->addWidget(sequential_);layout->addWidget(new QLabel("MPI-запуск"));mpi_=new QComboBox;mpi_->setObjectName("compareMpi");layout->addWidget(mpi_);
        auto actions=new QHBoxLayout;compare_=new QPushButton("Сравнить реализации");compare_->setObjectName("compareImplementations");compare_->setMinimumHeight(38);compare_->setProperty("primary",true);actions->addWidget(compare_);save_=new QPushButton("Сохранить протокол");save_->setMinimumHeight(38);actions->addWidget(save_);actions->addStretch();layout->addLayout(actions);
        status_=new QLabel;status_->setObjectName("comparisonStatus");status_->setWordWrap(true);layout->addWidget(status_);scaling_=new ScalingChart;scaling_->setObjectName("scalingChart");layout->addWidget(scaling_);watcher_=new QFutureWatcher<Outcome>(this);
        connect(compare_,&QPushButton::clicked,this,[this]{start();});connect(save_,&QPushButton::clicked,this,[this]{saveProtocol();});connect(sequential_,&QComboBox::currentIndexChanged,this,[this]{invalidate();});connect(mpi_,&QComboBox::currentIndexChanged,this,[this]{invalidate();});connect(watcher_,&QFutureWatcher<Outcome>::finished,this,[this]{completed();});invalidate();
    }
    bool busy()const{return busy_;}
    const lockingvalve::Json& archiveProtocol()const{return protocol_;}
    std::vector<BatchItem> archiveRuns()const{std::vector<BatchItem> items;for(const auto& run:runs_)items.push_back(run.item);return items;}
    std::map<std::string,lockingvalve::Json> archiveEnvironments()const{std::map<std::string,lockingvalve::Json> result;for(const auto& run:runs_)result[run.item.request.run_id]=run.environment;return result;}
    void addCompleted(const BatchItem& item,const lockingvalve::Json& environment){if(item.state!=JobState::Completed)return;for(auto& run:runs_)if(run.item.request.run_id==item.request.run_id)return;runs_.push_back({item,environment});if(runs_.size()>128)runs_.erase(runs_.begin());if(!busy_)refresh();}
};
