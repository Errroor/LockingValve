// Показывает расхождение температур и время последовательного и MPI-расчётов. Разделяет время ядра
// и полную длительность запуска.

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
    using namespace std;
#ifdef _MSC_FULL_VER
    string compiler="MSVC "+to_string(_MSC_FULL_VER);
#else
    string compiler=__VERSION__;
#endif
#ifdef NDEBUG
    const char* build="Release";
#else
    const char* build="Debug";
#endif
    return {{"os",QSysInfo::prettyProductName().toStdString()},{"architecture",QSysInfo::currentCpuArchitecture().toStdString()},
        {"logical_processors",max(1,QThread::idealThreadCount())},{"compiler",compiler},{"build",build},{"qt",qVersion()},
        {"launcher",options.program.toStdString()},{"implementation",options.mpi?"mpi":"sequential"},{"processes",options.processes}};
}
class ComparisonPanel final:public QFrame {
    struct StoredRun {BatchItem item;lockingvalve::Json environment;};
    struct Outcome {lockingvalve::Json protocol;QString error;};
    std::vector<StoredRun> runs_;
    QComboBox* modes_;
    QPushButton* save_;
    QLabel* status_;
    ScalingChart* scaling_;
    std::optional<lockingvalve::SolverRequest> scalingRequest_;
    QFutureWatcher<Outcome>* watcher_;
    lockingvalve::Json protocol_;
    bool busy_=false;
    // После смены входных данных прежний протокол уже не описывает текущую задачу.
    void invalidate(){scaling_->hide();protocol_=lockingvalve::Json();save_->setEnabled(false);setProperty("protocolPath",QString());status_->setText("Запустите расчет для сравнения.");}
    static lockingvalve::Json read(const QString& path){
        using namespace std;
        QFile file(path);if(!file.open(QIODevice::ReadOnly)||file.size()>512*1024*1024)throw runtime_error("Файл результата недоступен или слишком большой");return lockingvalve::Json::parse(file.readAll().toStdString());}
    void start(){
        using namespace std;
        invalidate();
        const int row=modes_->currentIndex();
        if(busy_ || row<0)return;
        try{
            const auto seq=runs_.at(2*row),mpi=runs_.at(2*row+1);
            busy_=true;
            status_->setText("Сравниваю сохраненные поля…");
            watcher_->setProperty("run",modes_->currentData());
            watcher_->setFuture(QtConcurrent::run([seq,mpi]{Outcome out;try{auto environment=seq.environment;environment["sequential_run"]=seq.environment;environment["mpi_run"]=mpi.environment;out.protocol=lockingvalve::compare_results(seq.item.request,read(seq.item.resultPath),mpi.item.request,read(mpi.item.resultPath),mpi.item.processes,environment);out.protocol["created_utc"]=QDateTime::currentDateTimeUtc().toString(Qt::ISODate).toStdString();out.protocol["files"]={{"sequential_result",seq.item.resultPath.toStdString()},{"mpi_result",mpi.item.resultPath.toStdString()}};}catch(const exception& e){out.error=QString::fromUtf8(e.what());}return out;}));
        }catch(const exception& e){busy_=false;status_->setText(QString::fromUtf8(e.what()));}
    }
    void completed(){
        using namespace std;
        auto out=watcher_->result();busy_=false;
        if(modes_->currentIndex()<0)return;
        if(watcher_->property("run").toString()!=modes_->currentData().toString()){start();return;}
        if(!out.error.isEmpty()){status_->setText("Сравнение не выполнено. "+out.error);return;}
        protocol_=std::move(out.protocol);
        auto measured=lockingvalve::decode_request(protocol_.at("sequential").at("request"));
        if(scalingRequest_&&!lockingvalve::comparison_differences(*scalingRequest_,measured).empty())scaling_->speedups.clear();scalingRequest_=measured;
        scaling_->speedups[protocol_.at("mpi").at("processes").get<int>()]=protocol_.at("time_ratio").get<double>();scaling_->update();QTemporaryDir directory(QDir::tempPath()+"/LockingValve-comparison-XXXXXX");auto filename=directory.filePath("comparison.json");QSaveFile file(filename);auto bytes=QByteArray::fromStdString(protocol_.dump(2));
        if(!directory.isValid()||!file.open(QIODevice::WriteOnly)||file.write(bytes)!=bytes.size()||!file.commit()){invalidate();status_->setText("Не удалось сохранить протокол сравнения");return;}
        directory.setAutoRemove(false);setProperty("protocolPath",filename);save_->setEnabled(true);auto& metric=protocol_.at("metric");
        const auto& serial=protocol_.at("sequential");
        const auto& mpi=protocol_.at("mpi");
        const int n=mpi.at("processes");
        const bool ok=metric.at("within_target");
        auto row=[](QString label,double a,double b){
            QString gain="—";
            if(a>0 && b>0){
                const double factor=max(a,b)/min(a,b);
                gain=factor<1.005?"Одинаково":QString("%1 в %2 раза").arg(a>b?"Быстрее":"Дольше").arg(factor,0,'f',2);
            }
            auto elapsed=[](double seconds){
                if(seconds>0 && seconds<0.001)return QString::number(seconds*1e6,'g',4)+" мкс";
                if(seconds>0 && seconds<1)return QString::number(seconds*1000,'g',4)+" мс";
                return QString::number(seconds,'g',4)+" с";
            };
            return QString("<tr><td>%1</td><td>%2</td><td>%3</td><td><b>%4</b></td></tr>")
                .arg(label,elapsed(a),elapsed(b),gain);
        };
        QString text=QString("<b style='color:%1'>%2</b> &nbsp; Расхождение %3 °C при допуске 0,01 °C")
            .arg(ok?"#08734c":"#b2122f",ok?"Сверка в пределах допуска":"Превышен допуск")
            .arg(metric.at("value").get<double>(),0,'g',3);
        text+=QString("<table cellspacing='0' cellpadding='7' width='100%'><tr bgcolor='#eaf1fa'><td>Этап</td><td>Последовательно</td><td>MPI × %1</td><td>Время с MPI</td></tr>").arg(n);
        if(serial.contains("wall_s") && mpi.contains("wall_s") && serial.at("wall_s").is_number() && mpi.at("wall_s").is_number())
            text+=row("Полный запуск",serial.at("wall_s"),mpi.at("wall_s"));
        text+=row("Только расчет",serial.at("compute_s"),mpi.at("compute_s"));
        text+=QString("</table>Эффективность %1 % &nbsp; · &nbsp; Совместный запуск, один замер").arg(100*protocol_.at("time_ratio").get<double>()/n,0,'f',1);
        status_->setText(text);
        scaling_->setVisible(scaling_->speedups.size()>1);
    }
    void saveProtocol(){if(protocol_.is_null())return;auto chosen=QFileDialog::getSaveFileName(this,"Сохранить протокол",{},"JSON (*.json)");if(chosen.isEmpty())return;QSaveFile file(chosen);auto bytes=QByteArray::fromStdString(protocol_.dump(2));if(!file.open(QIODevice::WriteOnly)||file.write(bytes)!=bytes.size()||!file.commit())status_->setText("Не удалось сохранить копию протокола");}
public:
    explicit ComparisonPanel(QWidget* parent=nullptr):QFrame(parent){
        setObjectName("comparisonPanel");auto layout=new QVBoxLayout(this);layout->setContentsMargins(24,24,24,24);auto title=new QLabel("Сравнение последовательного и MPI-расчетов");title->setProperty("role","section");layout->addWidget(title);
        auto actions=new QHBoxLayout;
        modes_=new QComboBox;
        modes_->setObjectName("comparisonMode");
        modes_->setAccessibleName("Режим сравнения");
        actions->addWidget(modes_,1);
        save_=new QPushButton("Сохранить протокол");save_->setMinimumHeight(38);actions->addWidget(save_);actions->addStretch();layout->addLayout(actions);
        status_=new QLabel;status_->setObjectName("comparisonStatus");status_->setWordWrap(true);layout->addWidget(status_);scaling_=new ScalingChart;scaling_->setObjectName("scalingChart");layout->addWidget(scaling_);watcher_=new QFutureWatcher<Outcome>(this);
        connect(save_,&QPushButton::clicked,this,[this]{saveProtocol();});
        connect(modes_,&QComboBox::currentIndexChanged,this,[this]{start();});
        connect(watcher_,&QFutureWatcher<Outcome>::finished,this,[this]{completed();});
        clear();
    }
    void clear(QString message="Запустите расчет для сравнения."){
        QSignalBlocker block(modes_);
        modes_->clear();modes_->hide();runs_.clear();
        invalidate();status_->setText(message);
    }
    // Для каждого режима связываем результаты двух реализаций одной задачи.
    void showPairs(const BatchController& serial,const BatchController& mpi,
                   const lockingvalve::Json& a,const lockingvalve::Json& b,const QString& selected){
        clear("Нет завершенных пар для сравнения.");
        int index=0;
        {
            QSignalBlocker block(modes_);
            for(size_t i=0;i<serial.items().size();++i){
                const auto& left=serial.items()[i];
                const auto& right=mpi.items().at(i);
                if(left.state!=JobState::Completed || right.state!=JobState::Completed ||
                   left.request.mode_id!=right.request.mode_id || left.request.input_revision!=right.request.input_revision)continue;
                auto add=[this](const BatchItem& item,lockingvalve::Json env){
                    env["wall_s"]=item.wall_s;
                    runs_.push_back({item,std::move(env)});
                };
                add(left,a);add(right,b);
                if(QString::fromStdString(left.request.mode_id)==selected)index=modes_->count();
                for(const auto& mode:left.request.project.modes)if(mode.id==left.request.mode_id)
                    modes_->addItem(QString::fromStdString(mode.name),QString::fromStdString(left.request.run_id));
            }
            if(!modes_->count())return;
            modes_->setCurrentIndex(index);modes_->show();
        }
        start();
    }
    void selectMode(const QString& id){
        for(int i=0;i<modes_->count();++i){
            if(QString::fromStdString(runs_[2*i].item.request.mode_id)==id){
                if(modes_->currentIndex()!=i)modes_->setCurrentIndex(i);
                return;
            }
        }
        if(!runs_.empty())modes_->setCurrentIndex(-1);
    }
    bool busy()const{return busy_;}
    const lockingvalve::Json& archiveProtocol()const{return protocol_;}
    std::vector<BatchItem> archiveRuns()const{
        using namespace std;
        vector<BatchItem> items;for(const auto& run:runs_)items.push_back(run.item);return items;}
    std::map<std::string,lockingvalve::Json> archiveEnvironments()const{
        using namespace std;
        std::map<string,lockingvalve::Json> result;for(const auto& run:runs_)result[run.item.request.run_id]=run.environment;return result;}
};
