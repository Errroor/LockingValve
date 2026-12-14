// Проходит пользовательский путь в Qt от подготовки модели до выгрузки результатов. Создаёт файлы,
// которые затем проверяет verify_workflow.py.

#define LOCKINGVALVE_GUI_TEST
#include "../src/gui/main.cpp"
#include "file_dialog_input.hpp"
#include <QtTest>
#include <QTimer>

// Тесты используют главное окно Window, диалоги, контроллер и запись CSV из приложения.
// Только для имитации сбоев используем process_fixture. При успехе сохраняем рассчитанные поля без правок.
using namespace std;

static QString auditDirectory;
static QString firstRunProject;
static QString diplomaProject;
class WorkflowTests final:public QObject {
    Q_OBJECT
    Json sources_=Json::object();
    static QPushButton* button(Window& w,const char* name){
        for(auto b:w.findChildren<QPushButton*>())if(b->text()==QString::fromUtf8(name)||b->accessibleName()==QString::fromUtf8(name))return b;
        qFatal("Missing workflow button: %s",name);return nullptr;
    }
    static BatchController* batch(Window& w){
        for(auto child:w.findChildren<QObject*>())if(auto controller=dynamic_cast<BatchController*>(child))return controller;
        qFatal("Missing batch controller");return nullptr;
    }
    static CsvPanel* csv(Window& w){return dynamic_cast<CsvPanel*>(w.findChild<QFrame*>("csvPanel"));}
    static RankingPanel* ranking(Window& w){return dynamic_cast<RankingPanel*>(w.findChild<QFrame*>("rankingPanel"));}
    static string bytes(const QString& path){return project_archive::read(path,project_archive::max_file_bytes);}
    static Json json(const QString& path){return project_archive::parse(bytes(path));}
    static void write(const QString& path,const Json& value){
        QSaveFile file(path);auto raw=QByteArray::fromStdString(value.dump(2));
        if(!file.open(QIODevice::WriteOnly)||file.write(raw)!=raw.size()||!file.commit())qFatal("Cannot write workflow evidence");
    }
    // Таймер закрывает неожиданные диалоги, чтобы CTest мог сообщить об ошибке и продолжить работу.
    static int dialogs(Window& w,const char* action,const QString& path,int cancelStage=0){
        QTimer timer;QElapsedTimer elapsed;elapsed.start();int seen=0;bool choiceSeen=false,fileSeen=false;qint64 nextAccept=0;
        QObject::connect(&timer,&QTimer::timeout,[&]{
            auto modal=QApplication::activeModalWidget();
            if(elapsed.elapsed()>5000){if(auto dialog=qobject_cast<QDialog*>(modal))dialog->reject();return;}
            if(auto choice=dynamic_cast<CsvChoiceDialog*>(modal);choice&&!choiceSeen){choiceSeen=true;++seen;
                choice->findChild<QComboBox*>("csvSelection")->setCurrentIndex(0);
                choice->findChild<QPushButton*>(cancelStage==1?"cancelCsv":"chooseCsvFile")->click();
            }else if(auto file=qobject_cast<QFileDialog*>(modal)){
                if(!fileSeen){fileSeen=true;++seen;if(cancelStage==2){file->reject();return;}enter_test_file_path(file,path);nextAccept=elapsed.elapsed()+50;}
                if(elapsed.elapsed()>=nextAccept){nextAccept=elapsed.elapsed()+50;QMetaObject::invokeMethod(file,"accept",Qt::QueuedConnection);}
            }else if(auto box=qobject_cast<QMessageBox*>(modal)){++seen;box->done(QMessageBox::Cancel);}
        });
        timer.start(5);
        if(QString::fromUtf8(action)=="Открыть")w.findChild<QAction*>("openFromFile")->trigger();
        else button(w,action)->click();
        timer.stop();
        return elapsed.elapsed()>5000?-1:seen;
    }
    bool prepare(Window& w,const char* name,bool rejectAll=false){
        auto project=demo_project();apply_teaching_conditions(project);
        project.name=string("Workflow test: ")+name;
        project.settings.target_c=25;project.settings.tolerance_c=.01;project.settings.max_duration_s=6;
        project.settings.max_c=rejectAll?24:1000;project.settings.max_delta_c=1000;project.settings.max_rate_c_min=100000;
        project.evaluation.target={"whole_model","minimum_within_tolerance","Integration test only"};
        for(auto& criterion:project.evaluation.criteria){criterion.region="whole_model";criterion.interval="all";criterion.equality="allow";criterion.source="Integration test only, not an engineering limit";}
        auto path=auditDirectory+"/"+name+"-project.json";write(path,encode(project));
        if(dialogs(w,"Открыть",path)!=1){QTest::qFail("Project file dialog did not complete",__FILE__,__LINE__);return false;}
        if(w.findChild<QLineEdit*>("name")->text()!=QString::fromStdString(project.name)){QTest::qFail("Project did not open",__FILE__,__LINE__);return false;}
        button(w,"Расчеты")->click();w.findChild<QComboBox*>("processCount")->setCurrentText("2");w.findChild<QSpinBox*>("radialCells")->setValue(3);w.findChild<QSpinBox*>("axialCells")->setValue(4);
        w.findChild<QDoubleSpinBox*>("runDuration")->setValue(.1);w.findChild<QDoubleSpinBox*>("outputInterval")->setValue(3);return true;
    }
    void compare(Window& w,const QString& state){
        w.findChild<QComboBox*>("rankingPolicy")->setCurrentIndex(1);w.findChild<QPushButton*>("rankModes")->click();
        QTRY_VERIFY_WITH_TIMEOUT(!ranking(w)->busy(),10000);
        QCOMPARE(ranking(w)->property("state").toString(),state);
        QVERIFY(!ranking(w)->property("decisionCurrent").toBool());
    }
    void exportAndRecord(Window& w,const char* name,Json rankingEvidence=nullptr){
        auto controller=batch(w);QVERIFY(!controller->running());auto source=csv(w)->source();
        Json entry={{"context",{{"batch_id",source.context.batch_id},{"batch_state",source.context.batch_state},{"batch_complete",source.context.batch_complete}}},{"runs",Json::array()},{"batch_manifest",json(controller->manifestPath())},{"ranking",rankingEvidence.is_null()?ranking(w)->archiveRanking():rankingEvidence}};
        // Сверяем данные с сохранёнными входами и результатами контроллера независимо от модуля записи CSV.
        for(const auto& item:source.items){
            auto request=json(item.snapshotPath);QCOMPARE(request,encode_request(item.request));
            Json result=nullptr;string digest;
            if(item.state==JobState::Completed){auto raw=bytes(item.resultPath);result=project_archive::parse(raw);digest=project_archive::digest(raw);}
            auto pointsFile=QFileInfo(item.resultPath).absolutePath()+"/control-points.json";
            auto points=item.state==JobState::Completed&&QFile::exists(pointsFile)?json(pointsFile):Json(nullptr);
            entry["runs"].push_back({{"request",request},{"snapshot_file",item.snapshotPath.toStdString()},{"state",job_state_name(item.state)},{"message",item.message.toStdString()},{"result",result},{"result_file",item.resultPath.toStdString()},{"result_sha256",digest},{"mpi",item.mpi},{"processes",item.processes},{"points",points},{"journal",item.journalPath.isEmpty()?Json(nullptr):json(item.journalPath)}});
        }
        const pair<const char*,const char*> exports[]={{"Скачать сводку CSV","summary-v1"},{"Скачать температурные ряды CSV","field-v1"},{"Скачать контрольные точки CSV","control-points-v1"}};
        for(auto [action,kind]:exports){auto path=auditDirectory+"/"+name+"-"+kind+".csv";
            QCOMPARE(dialogs(w,action,path),2);QTRY_VERIFY_WITH_TIMEOUT(!csv(w)->busy(),10000);
            QCOMPARE(csv(w)->property("csvSavedPath").toString(),path);QVERIFY(QFileInfo(path).size()>0);
        }
        sources_[name]=std::move(entry);
    }
private slots:
    void initTestCase(){QApplication::setAttribute(Qt::AA_DontUseNativeDialogs);QVERIFY(!auditDirectory.isEmpty());QVERIFY(QDir().mkpath(auditDirectory));}
    void completeModelToCsv(){
        Window w;QVERIFY(prepare(w,"complete"));button(w,"Запустить пакет")->click();QTRY_VERIFY_WITH_TIMEOUT(button(w,"Запустить пакет")->isEnabled(),20000);
        QCOMPARE(batch(w)->state(),BatchState::Completed);QCOMPARE(w.findChild<QComboBox*>("resultRun")->count(),3);
        for(const auto& item:batch(w)->items())QCOMPARE(item.state,JobState::Completed);
        compare(w,"ranked");auto report=ranking(w)->archiveRanking();QCOMPARE(report["rows"].size(),size_t(3));
        for(const auto& row:report["rows"])QVERIFY(row["candidate"].get<bool>());
        // Отмена в любом из двух диалогов сохраняет прежний CSV без сообщения об успешной записи.
        auto untouched=auditDirectory+"/cancel-export.csv";QFile file(untouched);QVERIFY(file.open(QIODevice::WriteOnly));file.write("original");file.close();
        QCOMPARE(dialogs(w,"Скачать сводку CSV",untouched,1),1);
        QCOMPARE(dialogs(w,"Скачать сводку CSV",untouched,2),2);
        QCOMPARE(bytes(untouched),string("original"));QVERIFY(csv(w)->property("csvSavedPath").toString().isEmpty());
        // Некорректные правки черновика не должны менять исходные данные запуска, используемые для CSV.
        w.findChild<QLineEdit*>("initial_temperature_c")->setText("invalid draft, preserved");exportAndRecord(w,"complete",report);
        QCOMPARE(w.findChild<QLineEdit*>("initial_temperature_c")->text(),QString("invalid draft, preserved"));
    }
    // Сбой одного задания не должен препятствовать выгрузке остальных результатов.
    void solverErrorRetainsOtherModesAndExportsIncompleteBatch(){
        Window w(RunnerOptions{QCoreApplication::applicationDirPath()+"/process_fixture" LV_EXE_SUFFIX,{"fail-first"},1000,100});QVERIFY(prepare(w,"solver-error"));
        button(w,"Запустить пакет")->click();QTRY_VERIFY_WITH_TIMEOUT(button(w,"Запустить пакет")->isEnabled(),20000);
        QCOMPARE(batch(w)->state(),BatchState::Partial);QCOMPARE(batch(w)->items()[0].state,JobState::Failed);
        for(size_t i=1;i<3;++i)QCOMPARE(batch(w)->items()[i].state,JobState::Completed);
        QCOMPARE(w.findChild<QComboBox*>("resultRun")->count(),2);compare(w,"ranked");
        auto report=ranking(w)->archiveRanking();int candidates=0;for(const auto& row:report["rows"])candidates+=row["candidate"].get<bool>();QCOMPARE(candidates,2);
        exportAndRecord(w,"solver-error");
    }
    // Даже при отсутствии допустимых режимов фактические показатели нужны для анализа.
    void noAdmissibleModesStillExportsComputedFacts(){
        Window w;QVERIFY(prepare(w,"no-candidates",true));button(w,"Запустить пакет")->click();QTRY_VERIFY_WITH_TIMEOUT(button(w,"Запустить пакет")->isEnabled(),20000);
        QCOMPARE(batch(w)->state(),BatchState::Completed);compare(w,"no_candidates");
        QVERIFY(!w.findChild<QPushButton*>("confirmEngineerMode")->isEnabled());
        auto report=ranking(w)->archiveRanking();for(const auto& row:report["rows"])QVERIFY(!row["candidate"].get<bool>());
        exportAndRecord(w,"no-candidates");
    }
    void runningCancellationWaitsForStopAndExportsNoInventedFacts(){
        Window w(RunnerOptions{QCoreApplication::applicationDirPath()+"/process_fixture" LV_EXE_SUFFIX,{"hang"},1000,100});QVERIFY(prepare(w,"cancel-running"));
        button(w,"Запустить пакет")->click();QVERIFY(!batch(w)->items().empty());QTRY_COMPARE_WITH_TIMEOUT(batch(w)->items()[0].state,JobState::Running,5000);
        QVERIFY_THROWS_EXCEPTION(runtime_error,csv(w)->source());button(w,"Отменить расчет")->click();
        QCOMPARE(batch(w)->items()[0].state,JobState::Cancelling);QVERIFY(batch(w)->running());
        QTRY_VERIFY_WITH_TIMEOUT(button(w,"Запустить пакет")->isEnabled(),20000);QCOMPARE(batch(w)->state(),BatchState::Cancelled);
        for(const auto& item:batch(w)->items()){QCOMPARE(item.state,JobState::Cancelled);QVERIFY(item.resultPath.isEmpty()||!QFile::exists(item.resultPath));}
        compare(w,"no_candidates");QVERIFY(!w.findChild<QPushButton*>("confirmEngineerMode")->isEnabled());exportAndRecord(w,"cancel-running");
    }
    void cancellationAfterOneResultPreservesItInPartialCsv(){
        Window w;QVERIFY(prepare(w,"cancel-partial"));bool cancelled=false;
        auto worker=w.findChild<QProcess*>("thermalSolverProcess");QVERIFY(worker);
        connect(worker,&QProcess::finished,&w,[&]{if(!cancelled&&batch(w)->items()[0].state==JobState::Completed){cancelled=true;button(w,"Отменить расчет")->click();}});
        button(w,"Запустить пакет")->click();QTRY_VERIFY_WITH_TIMEOUT(button(w,"Запустить пакет")->isEnabled(),20000);QVERIFY(cancelled);
        QCOMPARE(batch(w)->state(),BatchState::Partial);QCOMPARE(batch(w)->items()[0].state,JobState::Completed);
        for(size_t i=1;i<3;++i)QCOMPARE(batch(w)->items()[i].state,JobState::Cancelled);
        compare(w,"ranked");exportAndRecord(w,"cancel-partial");
    }
    void exportErrorsPreserveInputsAndPreviousFile(){
        Window w;auto panel=csv(w);button(w,"Скачать сводку CSV")->click();QVERIFY(panel->findChild<QLabel*>("csvStatus")->text().contains(QString::fromUtf8("нет расчетов")));
        QVERIFY(prepare(w,"export-errors"));button(w,"Запустить пакет")->click();QTRY_VERIFY_WITH_TIMEOUT(button(w,"Запустить пакет")->isEnabled(),20000);
        auto frozen=panel->source();auto path=auditDirectory+"/preserved.csv";panel->saveTo(path,CsvKind::Summary,frozen);QTRY_VERIFY_WITH_TIMEOUT(!panel->busy(),10000);
        QCOMPARE(panel->property("csvSavedPath").toString(),path);auto original=bytes(path);
        auto input=w.findChild<QLineEdit*>("initial_temperature_c");input->setText("unchanged after export errors");
        auto resultPath=frozen.items[0].resultPath;auto originalResult=json(resultPath);
        for(bool badUnit:{false,true}){auto broken=originalResult;if(badUnit)broken["units"]["temperature"]="K";else broken["run_id"]="foreign-run";write(resultPath,broken);
            panel->saveTo(path,CsvKind::Summary,frozen);QTRY_VERIFY_WITH_TIMEOUT(!panel->busy(),10000);QCOMPARE(bytes(path),original);
            QVERIFY(panel->findChild<QLabel*>("csvStatus")->text().contains(QString::fromUtf8("не сохранен")));QCOMPARE(input->text(),QString("unchanged after export errors"));
        }write(resultPath,originalResult);
        // QSaveFile не может заменить каталог независимо от прав пользователя.
        auto blocked=auditDirectory+"/blocked.csv";QVERIFY(QDir().mkpath(blocked));write(blocked+"/sentinel.json",{{"preserved",true}});
        panel->saveTo(blocked,CsvKind::Summary,frozen);QTRY_VERIFY_WITH_TIMEOUT(!panel->busy(),10000);
        QCOMPARE(json(blocked+"/sentinel.json"),Json({{"preserved",true}}));QCOMPARE(bytes(path),original);
        QCOMPARE(panel->property("csvSavedPath").toString(),path);QCOMPARE(input->text(),QString("unchanged after export errors"));
    }
    void firstRunInstructionUsesTheShippedExample(){
        QVERIFY(QFile::exists(firstRunProject));auto project=decode(json(firstRunProject));QVERIFY(project.demonstration);
        QCOMPARE(project.settings.source,string("First-run tutorial; synthetic criteria, not approved engineering limits"));
        Window w;QCOMPARE(dialogs(w,"Открыть",firstRunProject),1);QCOMPARE(w.findChild<QLineEdit*>("name")->text(),QString::fromStdString(project.name));
        button(w,"Расчеты")->click();w.findChild<QSpinBox*>("radialCells")->setValue(7);w.findChild<QSpinBox*>("axialCells")->setValue(9);
        w.findChild<QDoubleSpinBox*>("runDuration")->setValue(90);w.findChild<QDoubleSpinBox*>("maximumStep")->setValue(1);w.findChild<QDoubleSpinBox*>("outputInterval")->setValue(60);
        button(w,"Запустить пакет")->click();QTRY_VERIFY_WITH_TIMEOUT(button(w,"Запустить пакет")->isEnabled(),20000);QCOMPARE(batch(w)->state(),BatchState::Completed);
        for(const auto& item:batch(w)->items()){QCOMPARE(item.request.project.id,project.id);QCOMPARE(item.request.nr,size_t(7));QCOMPARE(item.request.nz,size_t(9));QCOMPARE(item.request.duration_s,5400.);}
        compare(w,"ranked");auto protocol=ranking(w)->archiveRanking();for(const auto& row:protocol["rows"])QVERIFY(row["candidate"].get<bool>());
        exportAndRecord(w,"first-run");
    }
    void diplomaDraftPreservesSourcedPropertiesAndBlocksMissingGeometry(){
        auto project=decode(json(diplomaProject));QVERIFY(project.demonstration);QVERIFY(!project.geometry.inner_mm);QVERIFY(!project.geometry.outer_mm);QVERIFY(!project.geometry.length_mm);
        QCOMPARE(project.geometry.wall_mm.value(),47.3);QCOMPARE(project.material.density.value(),7700.);QCOMPARE(project.material.heat_capacity.value(),514.);QCOMPARE(project.material.conductivity.value(),45.);
        Window w;QCOMPARE(dialogs(w,"Открыть",diplomaProject),1);QCOMPARE(w.findChild<QLineEdit*>("density_kg_m3")->text(),QString("7700"));
        QVERIFY(w.findChild<QLineEdit*>("inner_radius_mm")->text().isEmpty());QCOMPARE(w.findChild<QLineEdit*>("initial_temperature_c")->text(),QString("497"));
        button(w,"Расчеты")->click();button(w,"Запустить пакет")->click();QVERIFY(!batch(w)->running());QVERIFY(batch(w)->items().empty());
        QCOMPARE(w.findChild<QLineEdit*>("density_kg_m3")->text(),QString("7700"));QVERIFY(w.findChild<QLineEdit*>("outer_radius_mm")->text().isEmpty());
    }
    void cleanupTestCase(){write(auditDirectory+"/workflow-source.json",sources_);}
};
int main(int argc,char** argv){
    QApplication app(argc,argv);auto args=app.arguments();auto index=args.indexOf("--directory");
    if(index<0||index+1>=args.size())return 2;auditDirectory=QDir(args[index+1]).absolutePath();args.removeAt(index+1);args.removeAt(index);
    index=args.indexOf("--first-run-project");if(index<0||index+1>=args.size())return 2;firstRunProject=args[index+1];args.removeAt(index+1);args.removeAt(index);
    index=args.indexOf("--diploma-project");if(index<0||index+1>=args.size())return 2;diplomaProject=args[index+1];args.removeAt(index+1);args.removeAt(index);
    WorkflowTests tests;return QTest::qExec(&tests,args);
}
#include "workflow_tests.moc"
