// Управляет сохранением и открытием проекта с результатами. Показывает загруженный снимок в
// отдельном окне без замены текущих исходных данных.

#pragma once
#include "project_archive.hpp"
#include "thermal_result_view.hpp"
#include <QDialog>
#include <QFileDialog>
#include <QFutureWatcher>
#include <QPlainTextEdit>
#include <QMessageBox>
#include <QTabWidget>
#include <QtConcurrent/QtConcurrentRun>

class ArchiveViewer final:public QDialog {
    project_archive::Json archive_;
public:
    explicit ArchiveViewer(project_archive::Json archive,QWidget* parent=nullptr):QDialog(parent),archive_(std::move(archive)){
        using namespace std;
        setObjectName("archiveViewer");setWindowTitle("Сохраненный расчетный проект");resize(1080,820);auto layout=new QVBoxLayout(this);
        auto summary=new QLabel(QString::fromStdString(archive_.at("project").at("name"))+"\nСохранен: "+QString::fromStdString(archive_.at("created_at_utc"))+" (UTC)\nПросмотр сохраненных данных. Текущий проект не изменяется, расчет не запускается. Подтверждения показаны как история.");summary->setObjectName("archiveSummary");summary->setTextFormat(Qt::PlainText);summary->setWordWrap(true);layout->addWidget(summary);
        auto tabs=new QTabWidget;layout->addWidget(tabs,1);auto page=new QWidget;auto fields=new QVBoxLayout(page);auto runs=new QComboBox;runs->setObjectName("archiveRun");fields->addWidget(runs);
        auto info=new QLabel;info->setObjectName("archiveRunStatus");info->setWordWrap(true);info->setTextFormat(Qt::PlainText);fields->addWidget(info);
        auto scroll=new QScrollArea;scroll->setWidgetResizable(true);auto view=new ThermalResultView;scroll->setWidget(view);fields->addWidget(scroll);tabs->addTab(page,"Расчеты");
        for(const auto& run:archive_.at("runs")){auto q=lockingvalve::decode_request(run.at("request"));string name=q.mode_id;for(const auto& mode:q.project.modes)if(mode.id==q.mode_id)name=mode.name;auto state=run.at("state")=="completed"?"Завершено":run.at("state")=="failed"?"Ошибка":"Отменено";runs->addItem(QString::fromStdString(name)+" · "+state+" · "+QString::fromStdString(q.run_id));}
        auto select=[this,runs,info,view,scroll]{int index=runs->currentIndex();if(index<0){info->setText("В снимке нет расчетов. Сохранены входы и численные настройки.");scroll->hide();return;}const auto& run=archive_.at("runs").at(size_t(index));auto q=lockingvalve::decode_request(run.at("request"));
            info->setText("Запуск: "+QString::fromStdString(q.run_id)+"\nРевизия входов: "+QString::fromStdString(q.input_revision)+"\n"+QString::fromStdString(run.at("message")));bool completed=run.at("state")=="completed";scroll->setVisible(completed);if(completed){view->setResult(project_archive::parse(run.at("result_text").get<string>()),runs->currentText(),false,{},&q.project,&q);view->setArchivedPoints(run.at("control_points"));}};
        connect(runs,&QComboBox::currentIndexChanged,this,[select]{select();});select();
        auto details=[&](const QString& name,const project_archive::Json& value){auto text=new QPlainTextEdit;text->setReadOnly(true);text->setPlainText(QString::fromStdString(value.dump(2)));tabs->addTab(text,name);};
        project_archive::Json metadata={{"project",archive_.at("project")},{"numerical",archive_.at("numerical")},{"batch",archive_.at("batch")},{"snapshots",project_archive::Json::array()}};
        for(const auto& run:archive_.at("runs"))metadata["snapshots"].push_back({{"request",run.at("request")},{"implementation",run.at("implementation")},{"processes",run.at("processes")},{"environment",run.at("environment")},{"result_sha256",run.at("result_sha256")},{"journal",run.at("journal")}});
        details("Входы и версии",metadata);details("Сравнение режимов",archive_.at("ranking"));details("Сравнение реализаций",archive_.at("comparison"));
        auto decisions=new QWidget;auto dl=new QVBoxLayout(decisions);auto note=new QLabel("Записи относятся к сохраненным снимкам запусков. Открытие файла не подтверждает текущий проект и не удостоверяет личность автора.");note->setWordWrap(true);dl->addWidget(note);auto table=new QTableWidget(0,4);table->setObjectName("archiveDecisions");table->setHorizontalHeaderLabels({"Имя","Время UTC","Запуск","Событие"});table->setEditTriggers(QAbstractItemView::NoEditTriggers);table->horizontalHeader()->setSectionResizeMode(QHeaderView::Stretch);dl->addWidget(table);
        for(const auto& event:archive_.at("decisions").at("events")){int row=table->rowCount();table->insertRow(row);QStringList cells;if(event.at("kind")=="confirmed"){const auto& r=event.at("record");cells={QString::fromStdString(r.at("engineer")),QString::fromStdString(r.at("confirmed_at_utc")),QString::fromStdString(r.at("run_id")),"Подтверждение в истории"};}else {QString run;for(const auto& previous:archive_.at("decisions").at("events"))if(previous.at("kind")=="confirmed"&&previous.at("record").at("decision_id")==event.at("decision_id"))run=QString::fromStdString(previous.at("record").at("run_id"));cells={"–",QString::fromStdString(event.at("at_utc")),run,QString::fromStdString(event.at("reason"))};}for(int col=0;col<4;++col)table->setItem(row,col,new QTableWidgetItem(cells[col]));}tabs->addTab(decisions,"Решения");
        auto close=new QPushButton("Закрыть");layout->addWidget(close);connect(close,&QPushButton::clicked,this,&QDialog::accept);
    }
};

class ArchivePanel final:public QFrame {
    struct Outcome {QString path,error;project_archive::Json archive;bool opening=false,show=false;};
    bool busy_=false;QPushButton *save_;QLabel* status_;QFutureWatcher<Outcome>* watcher_;project_archive::Json loaded_;
    void working(){status_->show();busy_=true;save_->setEnabled(false);status_->setText("Проверяются входы, результаты и связи записей…");}
    void completed(){
        using namespace std;
        auto out=watcher_->result();busy_=false;save_->setEnabled(true);if(!out.error.isEmpty()){status_->setText("Операция не выполнена: "+out.error);
            if(out.opening && out.show)QMessageBox::critical(window(),"Ошибка открытия",out.error);
            return;}
        if(out.opening){try{unique_ptr<ArchiveViewer> viewer;if(out.show)viewer=make_unique<ArchiveViewer>(out.archive,this);loaded_=std::move(out.archive);setProperty("archiveLoadedPath",out.path);status_->setText("Снимок проверен и открыт для просмотра: "+out.path);if(viewer)viewer->exec();}catch(const exception& error){status_->setText("Не удалось показать результаты: "+QString::fromUtf8(error.what()));if(out.show)QMessageBox::critical(window(),"Ошибка открытия",status_->text());}}
        else{setProperty("archiveSavedPath",out.path);status_->setText("Снимок проекта с результатами сохранен: "+out.path+"\nТекущие входы и снимки запусков хранятся отдельно. Для переноса достаточно этого файла.");}}
public:
    std::function<project_archive::Source()> source;
    explicit ArchivePanel(QWidget* parent=nullptr):QFrame(parent){
        using namespace std;
        setObjectName("archivePanel");auto layout=new QVBoxLayout(this);layout->setContentsMargins(0,0,0,0);
        save_=new QPushButton("Сохранить проект с результатами");save_->setObjectName("saveProjectSnapshot");layout->addWidget(save_);status_=new QLabel;status_->setObjectName("archiveStatus");status_->hide();status_->setTextFormat(Qt::PlainText);status_->setWordWrap(true);layout->addWidget(status_);watcher_=new QFutureWatcher<Outcome>(this);connect(watcher_,&QFutureWatcher<Outcome>::finished,this,[this]{completed();});
        connect(save_,&QPushButton::clicked,this,[this]{try{if(!source)return;auto frozen=source();auto path=QFileDialog::getSaveFileName(this,"Сохранить проект с результатами",{},"Снимок LockingValve (*.lvsnapshot)");if(!path.isEmpty())saveTo(path,std::move(frozen));}catch(const exception& error){status_->show();status_->setText(QString::fromUtf8(error.what()));}});
    }
    bool busy()const{return busy_;}
    const project_archive::Json& loaded()const{return loaded_;}
    // Сборка снимка может занять время, поэтому выполняем её вне потока интерфейса.
    void saveTo(const QString& path,project_archive::Source frozen){
        using namespace std;
        if(busy_)return;working();watcher_->setFuture(QtConcurrent::run([path,frozen=std::move(frozen)]{Outcome out;out.path=path;try{auto archive=project_archive::capture(frozen);project_archive::save(archive,path);}catch(const exception& error){out.error=QString::fromUtf8(error.what());}return out;}));}
    // Перед показом проверяем содержимое снимка и связи сохранённых расчётов.
    void openFrom(const QString& path,bool show=true,project_archive::Json parsed=nullptr){
        using namespace std;
        if(busy_)return;
        working();
        watcher_->setFuture(QtConcurrent::run([path,show,data=std::move(parsed)]() mutable {
            Outcome out;out.path=path;out.opening=true;out.show=show;
            try{
                if(data.is_null())out.archive=project_archive::open(path);
                else{project_archive::validate(data);out.archive=std::move(data);}
            }catch(const exception& error){out.error=QString::fromUtf8(error.what());}
            return out;
        }));
    }
};
