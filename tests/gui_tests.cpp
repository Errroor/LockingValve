#define LOCKINGVALVE_GUI_TEST
#include "../src/gui/main.cpp"
#include "ranking_fixture.hpp"
#include "file_dialog_input.hpp"
#include <QtTest>
#include <QTemporaryDir>
#include <QTimer>
class GuiTests : public QObject {
    Q_OBJECT
    static int csvDialogs(Window& window,const char* action,const QString& path,bool all,bool cancel=false){
        QTimer timer;bool composed=false,picked=false;int seen=0;
        QObject::connect(&timer,&QTimer::timeout,[&]{auto modal=QApplication::activeModalWidget();if(auto choice=dynamic_cast<CsvChoiceDialog*>(modal);choice&&!composed){composed=true;++seen;if(all)choice->findChild<QComboBox*>("csvSelection")->setCurrentIndex(0);choice->findChild<QPushButton*>(cancel?"cancelCsv":"chooseCsvFile")->click();}
            else if(auto file=qobject_cast<QFileDialog*>(modal);file&&!picked){picked=true;++seen;enter_test_file_path(file,path);QTimer::singleShot(20,file,[file]{QMetaObject::invokeMethod(file,"accept");});}});
        timer.start(5);button(window,action)->click();timer.stop();return seen;
    }
    static Json readJson(const QString& path){QFile file(path);if(!file.open(QIODevice::ReadOnly))qFatal("Cannot read decision journal");return Json::parse(file.readAll().toStdString());}
    static bool withDecision(RankingPanel& panel,const std::function<void(DecisionDialog*,int&)>& action){
        QTimer timer;QElapsedTimer elapsed;elapsed.start();int phase=0;bool timedOut=false;
        QObject::connect(&timer,&QTimer::timeout,[&]{auto dialog=dynamic_cast<DecisionDialog*>(QApplication::activeModalWidget());if(!dialog)return;
            if(elapsed.elapsed()>5000){timedOut=true;dialog->reject();return;}action(dialog,phase);});
        timer.start(5);panel.findChild<QPushButton*>("confirmEngineerMode")->click();timer.stop();return !timedOut&&phase>0;
    }
    static std::vector<BatchItem> rankingItems(QTemporaryDir& directory,const std::vector<RankingInput>& inputs){
        std::vector<BatchItem> items;
        for(size_t i=0;i<inputs.size();++i){auto& input=inputs[i];BatchItem item;item.request=input.request;item.state=JobState::Completed;item.mpi=input.mpi;item.processes=input.processes;item.resultPath=directory.filePath(QString("result-%1.json").arg(i));QFile file(item.resultPath);if(!file.open(QIODevice::WriteOnly))qFatal("Cannot write ranking fixture");auto data=QByteArray::fromStdString(input.result.dump());if(file.write(data)!=data.size())qFatal("Incomplete fixture");items.push_back(std::move(item));}return items;
    }
    static QPushButton* button(Window& w,const char* text) {
        for(auto b:w.findChildren<QPushButton*>())if(b->text()==QString::fromUtf8(text)||b->accessibleName()==QString::fromUtf8(text)){
            if(QString::fromUtf8(text)==QString::fromUtf8("Сохранить"))button(w,"Сохранение и экспорт")->click();
            return b;
        }
        qFatal("Expected button was not found");
        return nullptr;
    }
    // Drive real modal dialogs inside the button's nested event loop.
    static int dialogs(Window& w,const char* action,const QString& file={},
                       QMessageBox::StandardButton answer=QMessageBox::Ok) {
        int seen=0;bool selected=false;QTimer timer;QElapsedTimer elapsed;elapsed.start();qint64 nextAccept=0;
        QObject::connect(&timer,&QTimer::timeout,[&]{
            auto modal=QApplication::activeModalWidget();
            if(elapsed.elapsed()>5000){
                if(auto dialog=qobject_cast<QDialog*>(modal)){qWarning()<<"Dialog timed out"<<action<<dialog->windowTitle();dialog->reject();}
                return;
            }
            if(auto box=qobject_cast<QMessageBox*>(modal)){
                ++seen;box->done(answer);
            }else if(auto dialog=qobject_cast<QFileDialog*>(modal)){
                if(!selected){selected=true;++seen;enter_test_file_path(dialog,file);nextAccept=elapsed.elapsed()+50;}
                if(elapsed.elapsed()>=nextAccept){nextAccept=elapsed.elapsed()+50;enter_test_file_path(dialog,file);QMetaObject::invokeMethod(dialog,"accept",Qt::QueuedConnection);}
            }
        });
        timer.start(5);button(w,action)->click();timer.stop();return elapsed.elapsed()>5000?-1:seen;
    }
private slots:
    void femWorkerCancellationIsConfirmedWithoutPublishingAField(){
        auto project=nir_project();SolverRequest request{project,project.modes[1].id,"fem-cancel","fem-cancel-revision",64,64,9000,1,9000};
        RunController controller;bool finished=false,ok=true,responsive=false;
        controller.done=[&](bool success,const QString&){ok=success;finished=true;};
        controller.start(request);QTimer::singleShot(0,&controller,[&]{responsive=true;controller.cancel();});
        QTRY_VERIFY_WITH_TIMEOUT(finished,10000);QVERIFY(responsive);QVERIFY(!ok);QCOMPARE(controller.state(),JobState::Cancelled);
        QVERIFY(!QFileInfo::exists(controller.resultPath()));
    }
    void femMainWorkflowComparesSavesAndExportsPhysicalNodes(){
        QTemporaryDir directory;Window window;
        button(window,"Модель НИР")->click();
        window.findChild<QComboBox*>("femProfile")->setCurrentIndex(1);
        button(window,"Расчёты")->click();
        window.findChild<QSpinBox*>("radialCells")->setValue(4);
        window.findChild<QSpinBox*>("axialCells")->setValue(7);
        window.findChild<QDoubleSpinBox*>("runDuration")->setValue(150);
        window.findChild<QDoubleSpinBox*>("maximumStep")->setValue(10);
        window.findChild<QDoubleSpinBox*>("outputInterval")->setValue(60);
        window.findChild<QSpinBox*>("processCount")->setValue(4);
        window.findChild<QPushButton*>("runComparison")->click();
        auto comparison=window.findChild<QFrame*>("comparisonPanel");
        QTRY_VERIFY_WITH_TIMEOUT(!comparison->property("protocolPath").toString().isEmpty(),15000);
        auto protocol=readJson(comparison->property("protocolPath").toString());
        QCOMPARE(protocol.at("model"),Json(fem_model));
        QVERIFY(protocol.at("metric").at("value").get<double>()<1e-8);
        QVERIFY(protocol.at("sequential").at("wall_s").get<double>()>0);
        auto csv=dynamic_cast<CsvPanel*>(window.findChild<QFrame*>("csvPanel"));
        auto source=csv->source();QCOMPARE(source.items.size(),size_t(1));
        auto request=source.items[0].request;QVERIFY(request.project.fem.has_value());
        auto result=readJson(source.items[0].resultPath);
        QCOMPARE(result.at("model"),Json(fem_model));
        QVERIFY(window.findChild<QLabel*>("thermalMetrics")->text().contains("T max"));
        auto path=directory.filePath("fem-field.csv");csv->saveTo(path,CsvKind::Field,source);
        QTRY_VERIFY_WITH_TIMEOUT(!csv->busy(),10000);
        QCOMPARE(csv->property("csvRows").toULongLong(),qulonglong(result.at("nir_summary").at("nodes").get<size_t>()*result.at("frames").size()));
        auto archive=dynamic_cast<ArchivePanel*>(window.findChild<QFrame*>("archivePanel"));
        auto snapshot=directory.filePath("fem.lvsnapshot");archive->saveTo(snapshot,archive->source());
        QTRY_VERIFY_WITH_TIMEOUT(!archive->busy(),10000);
        auto saved=project_archive::open(snapshot);QCOMPARE(saved.at("project").at("schema_version"),Json(5));
        QCOMPARE(saved.at("comparison").at("model"),Json(fem_model));
        const auto review=qEnvironmentVariable("LOCKINGVALVE_REVIEW_DIRECTORY");
        if(!review.isEmpty()){
            QVERIFY(QDir().mkpath(review));window.resize(1366,720);window.show();
            const char* pages[]={"Модель клапана","Режимы прогрева","Расчёты","Результаты","Сохранение и экспорт"};
            for(int i=0;i<5;++i){button(window,pages[i])->click();QCoreApplication::processEvents();QTest::qWait(20);QVERIFY(window.grab().save(review+QString("/fem-page-%1.png").arg(i+1)));}
            auto field=window.findChild<QWidget*>("temperatureField");QVERIFY(field->grab().save(review+"/fem-field.png"));
            auto scaling=window.findChild<QWidget*>("scalingChart");QVERIFY(scaling->grab().save(review+"/fem-scaling.png"));
            QVERIFY(QFile::copy(snapshot,review+"/fem-workflow.lvsnapshot"));QVERIFY(QFile::copy(path,review+"/fem-field.csv"));
        }
    }
    void mainPagesRemainReachableInSmallWindows() {
        Window window;
        button(window,"Демо DN180")->click();
        const QString directory=qEnvironmentVariable("LOCKINGVALVE_REVIEW_DIRECTORY");
        if(!directory.isEmpty())QVERIFY(QDir().mkpath(directory));
        const char* pages[]={"Модель клапана","Режимы прогрева","Расчёты","Результаты","Сохранение и экспорт"};
        for(const auto size:{QSize(1366,720),QSize(1092,560),QSize(910,480)}) {
            window.resize(size);window.show();QTest::qWait(30);
            QCOMPARE(window.size(),size);
            for(int i=0;i<5;++i) {
                auto navigation=button(window,pages[i]);
                QVERIFY(navigation->isVisible());
                QVERIFY(window.rect().contains(QRect(navigation->mapTo(&window,QPoint()),navigation->size())));
                navigation->click();QCoreApplication::processEvents();
                QCOMPARE(window.findChild<QStackedWidget*>("pages")->currentIndex(),i);
                auto scroll=window.findChild<QScrollArea*>("workspaceScroll");QVERIFY(scroll);
                QVERIFY(scroll->viewport()->width()>300);
                if(!directory.isEmpty())QVERIFY(window.grab().save(directory+QString("/page-%1-%2x%3.png").arg(i+1).arg(size.width()).arg(size.height())));
            }
        }
    }
    void csvExportsActualBatchThroughCompositionAndFileDialogs(){
        QTemporaryDir dir;Window window;button(window,"Демо DN180")->click();button(window,"Расчёты")->click();button(window,"Условия учебного примера")->click();window.findChild<QSpinBox*>("radialCells")->setValue(3);window.findChild<QSpinBox*>("axialCells")->setValue(4);window.findChild<QDoubleSpinBox*>("runDuration")->setValue(.1);button(window,"Запустить пакет")->click();QTRY_VERIFY_WITH_TIMEOUT(window.findChild<QPushButton*>("rankModes")->isEnabled(),10000);
        auto panel=dynamic_cast<CsvPanel*>(window.findChild<QFrame*>("csvPanel"));QVERIFY(panel);auto summary=dir.filePath("summary.csv");QCOMPARE(csvDialogs(window,"Скачать сводку CSV",summary,true,true),1);QVERIFY(!QFile::exists(summary));QVERIFY(!panel->busy());
        QCOMPARE(csvDialogs(window,"Скачать сводку CSV",summary,true),2);QTRY_VERIFY_WITH_TIMEOUT(!panel->busy(),10000);QCOMPARE(panel->property("csvSavedPath").toString(),summary);QCOMPARE(panel->property("csvRows").toULongLong(),qulonglong(9));
        auto field=dir.filePath("field.csv");QCOMPARE(csvDialogs(window,"Скачать температурные ряды CSV",field,false),2);QTRY_VERIFY_WITH_TIMEOUT(!panel->busy(),10000);QCOMPARE(panel->property("csvRows").toULongLong(),qulonglong(24));
        auto frozen=panel->source();window.findChild<QLineEdit*>("initial_temperature_c")->setText("bad current input");auto points=dir.filePath("points.csv");QCOMPARE(csvDialogs(window,"Скачать контрольные точки CSV",points,true),2);QTRY_VERIFY_WITH_TIMEOUT(!panel->busy(),10000);QCOMPARE(panel->property("csvRows").toULongLong(),qulonglong(18));QCOMPARE(window.findChild<QLineEdit*>("initial_temperature_c")->text(),QString("bad current input"));
        auto before=project_archive::read(points,1000000);panel->saveTo(dir.filePath("missing/fail.csv"),CsvKind::Field,frozen);QTRY_VERIFY_WITH_TIMEOUT(!panel->busy(),10000);QCOMPARE(panel->property("csvSavedPath").toString(),points);QCOMPARE(project_archive::read(points,1000000),before);QVERIFY(panel->findChild<QLabel*>("csvStatus")->text().contains(QString::fromUtf8("не сохранён")));
    }
    void archiveSavesRealWindowBatchAndOpensWithoutReplacingCurrentInputs(){
        QTemporaryDir directory;auto path=directory.filePath("real-window.lvsnapshot");Window w;button(w,"Демо DN180")->click();button(w,"Расчёты")->click();button(w,"Условия учебного примера")->click();
        w.findChild<QDoubleSpinBox*>("runDuration")->setValue(.1);w.findChild<QSpinBox*>("radialCells")->setValue(3);w.findChild<QSpinBox*>("axialCells")->setValue(4);
        button(w,"Запустить пакет")->click();QTRY_VERIFY_WITH_TIMEOUT(w.findChild<QPushButton*>("rankModes")->isEnabled(),10000);
        auto panel=dynamic_cast<ArchivePanel*>(w.findChild<QFrame*>("archivePanel"));QVERIFY(panel);QCOMPARE(dialogs(w,"Сохранить проект с результатами",path),1);QTRY_VERIFY_WITH_TIMEOUT(!panel->busy(),10000);
        QCOMPARE(panel->property("archiveSavedPath").toString(),path);auto archive=project_archive::open(path);QCOMPARE(archive.at("runs").size(),size_t(3));QCOMPARE(archive.at("numerical").at("radial_cells"),Json(3));
        for(const auto& run:archive.at("runs")){auto q=decode_request(run.at("request"));QCOMPARE(q.nr,size_t(3));QCOMPARE(q.nz,size_t(4));QCOMPARE(q.duration_s,6.);QCOMPARE(run.at("state"),Json("completed"));}
        w.findChild<QLineEdit*>("initial_temperature_c")->setText("31");bool seen=false,readonly=false;QTimer timer;connect(&timer,&QTimer::timeout,[&]{auto viewer=dynamic_cast<ArchiveViewer*>(QApplication::activeModalWidget());if(!viewer||seen)return;seen=true;readonly=!viewer->findChild<QPushButton*>("editPoints")->isEnabled()&&viewer->findChild<QComboBox*>("archiveRun")->count()==3;viewer->accept();});timer.start(5);
        panel->openFrom(path);QTRY_VERIFY_WITH_TIMEOUT(seen,10000);timer.stop();QVERIFY(readonly);QCOMPARE(w.findChild<QLineEdit*>("initial_temperature_c")->text(),QString("31"));QVERIFY(!w.findChild<QFrame*>("rankingPanel")->property("decisionCurrent").toBool());
    }
    void archiveFailurePreservesPreviouslyLoadedSnapshotAndInputForm(){
        QTemporaryDir directory;auto path=directory.filePath("draft.lvsnapshot");Window w;auto panel=dynamic_cast<ArchivePanel*>(w.findChild<QFrame*>("archivePanel"));auto source=panel->source();panel->saveTo(path,source);QTRY_VERIFY_WITH_TIMEOUT(!panel->busy(),10000);
        panel->openFrom(path,false);QTRY_VERIFY_WITH_TIMEOUT(!panel->busy(),10000);auto loaded=panel->loaded();QVERIFY(!loaded.is_null());
        auto bad=directory.filePath("broken.lvsnapshot");QFile file(bad);QVERIFY(file.open(QIODevice::WriteOnly));file.write("{broken");file.close();panel->openFrom(bad,false);QTRY_VERIFY_WITH_TIMEOUT(!panel->busy(),10000);
        QCOMPARE(panel->loaded(),loaded);QCOMPARE(panel->property("archiveLoadedPath").toString(),path);QVERIFY(panel->findChild<QLabel*>("archiveStatus")->text().contains(QString::fromUtf8("не выполнена")));
        panel->saveTo(directory.filePath("missing/failure.lvsnapshot"),source);QTRY_VERIFY_WITH_TIMEOUT(!panel->busy(),10000);QCOMPARE(project_archive::open(path),loaded);QCOMPARE(panel->property("archiveSavedPath").toString(),path);
    }
    void archiveBlocksRunningBatchAndFreezesFormBeforeBackgroundWrite(){
        QTemporaryDir directory;Window w;auto panel=dynamic_cast<ArchivePanel*>(w.findChild<QFrame*>("archivePanel"));
        auto frozen=panel->source();auto path=directory.filePath("frozen.lvsnapshot");panel->saveTo(path,frozen);w.findChild<QLineEdit*>("initial_temperature_c")->setText("42");QTRY_VERIFY_WITH_TIMEOUT(!panel->busy(),10000);
        QVERIFY(project_archive::open(path)["project"]["initial_temperature_c"].is_null());QCOMPARE(w.findChild<QLineEdit*>("initial_temperature_c")->text(),QString("42"));
        Window running;auto livePanel=dynamic_cast<ArchivePanel*>(running.findChild<QFrame*>("archivePanel"));button(running,"Демо DN180")->click();button(running,"Расчёты")->click();button(running,"Условия учебного примера")->click();running.findChild<QDoubleSpinBox*>("runDuration")->setValue(.1);
        button(running,"Запустить пакет")->click();QVERIFY2(!button(running,"Запустить пакет")->isEnabled(),qPrintable(running.findChild<QLabel*>("runStatus")->text()));QVERIFY_THROWS_EXCEPTION(std::runtime_error,livePanel->source());button(running,"Отменить расчёт")->click();QTRY_VERIFY_WITH_TIMEOUT(running.findChild<QPushButton*>("rankModes")->isEnabled(),10000);
    }
    void archiveHistoryViewerKeepsInvalidationBoundToTheOriginalRun(){
        QTemporaryDir directory;auto inputs=ranking_fixture::inputs();auto items=rankingItems(directory,inputs);RankingPanel ranking;ranking.setBatch(items,false,"history-batch");ranking.findChild<QComboBox*>("rankingPolicy")->setCurrentIndex(1);ranking.findChild<QPushButton*>("rankModes")->click();QTRY_VERIFY_WITH_TIMEOUT(!ranking.busy(),10000);
        QVERIFY(withDecision(ranking,[](DecisionDialog* dialog,int& phase){if(phase++)return;dialog->findChild<QLineEdit*>("decisionEngineer")->setText("Archive history test");dialog->findChild<QPushButton*>("submitDecision")->click();}));ranking.markPrevious();
        project_archive::Source source;source.project=inputs[0].request.project;source.numerical=project_archive::numerical(2,2,180,1,60,4);source.batch={{"batch_id","history-batch"},{"state","completed"},{"run_ids",Json::array()}};for(const auto& item:items)source.batch["run_ids"].push_back(item.request.run_id);source.items=items;source.decisions=ranking.archiveDecisions();
        auto archive=project_archive::capture(source);for(size_t i=0;i<items.size();++i)QCOMPARE(archive["runs"][i]["request"]["run_id"],Json(items[i].request.run_id));ArchiveViewer viewer(archive);auto table=viewer.findChild<QTableWidget*>("archiveDecisions");QCOMPARE(table->rowCount(),2);QCOMPARE(table->item(0,0)->text(),QString("Archive history test"));QCOMPARE(table->item(0,2)->text(),QString::fromStdString(inputs[2].request.run_id));QCOMPARE(table->item(1,2)->text(),QString::fromStdString(inputs[2].request.run_id));QVERIFY(!viewer.findChild<QPushButton*>("confirmEngineerMode"));
    }
    void decisionCancelAndBlankNameCreateNoRecord(){
        QTemporaryDir directory; auto items=rankingItems(directory,ranking_fixture::inputs());
        auto path=directory.filePath("decisions.json"); RankingPanel panel(nullptr,path);
        panel.setBatch(items,false,"decision-batch"); auto confirm=panel.findChild<QPushButton*>("confirmEngineerMode");
        QVERIFY(!confirm->isEnabled()); panel.findChild<QComboBox*>("rankingPolicy")->setCurrentIndex(1);
        panel.findChild<QPushButton*>("rankModes")->click(); QTRY_VERIFY_WITH_TIMEOUT(!panel.busy(),10000);
        auto table=panel.findChild<QTableWidget*>("modeRanking"); table->setCurrentCell(3,0); QVERIFY(!confirm->isEnabled());
        table->setCurrentCell(0,0); QVERIFY(confirm->isEnabled()); bool blank=false,empty=false,summary=false;
        QVERIFY(withDecision(panel,[&](DecisionDialog* dialog,int& phase){if(phase++)return;
            empty=dialog->findChild<QLineEdit*>("decisionEngineer")->text().isEmpty();
            summary=dialog->findChild<QLabel*>("decisionSummary")->text().contains("rank-revision") && dialog->findChild<QWidget*>("constraintPanel");
            dialog->findChild<QPushButton*>("submitDecision")->click(); blank=!dialog->findChild<QLabel*>("decisionError")->text().isEmpty();
            dialog->findChild<QPushButton*>("cancelDecision")->click();}));
        QVERIFY(blank&&empty&&summary); QVERIFY(!QFile::exists(path)); QVERIFY(!panel.property("decisionCurrent").toBool());
    }
    void decisionRecordsExplicitChoiceAndInvalidatesWithoutChangingHistory(){
        QTemporaryDir directory; auto inputs=ranking_fixture::inputs(); auto items=rankingItems(directory,inputs);
        auto path=directory.filePath("decisions.json"); RankingPanel panel(nullptr,path); panel.setBatch(items,false,"decision-batch");
        panel.findChild<QComboBox*>("rankingPolicy")->setCurrentIndex(1); auto apply=panel.findChild<QPushButton*>("rankModes");
        apply->click(); QTRY_VERIFY_WITH_TIMEOUT(!panel.busy(),10000);
        QVERIFY(withDecision(panel,[](DecisionDialog* dialog,int& phase){if(phase++)return;dialog->findChild<QLineEdit*>("decisionEngineer")->setText(QString::fromUtf8("Тестовый инженер"));dialog->findChild<QPushButton*>("submitDecision")->click();}));
        QVERIFY(panel.property("decisionCurrent").toBool());
        QVERIFY(panel.findChild<QLabel*>("engineerDecisionStatus")->text().contains(QString::fromStdString(inputs[2].request.project.modes[2].name)));
        QVERIFY(!panel.findChild<QLabel*>("rankingStatus")->text().contains(QString::fromUtf8("Режим инженером не подтверждён")));
        auto first=readJson(path); validate_decision_journal(first);
        auto record=first["events"][0]["record"]; QCOMPARE(record["run_id"],Json(inputs[2].request.run_id)); QCOMPARE(record["engineer"],Json("Тестовый инженер"));
        QCOMPARE(record["result_file"],Json(items[2].resultPath.toStdString())); QCOMPARE(record["result_sha256"],Json(load_ranking_inputs(items)[2].result_sha256));
        validate_utc_timestamp(record["confirmed_at_utc"]); QCOMPARE(record["solver_version"],Json("sequential-fvm-1"));
        auto table=panel.findChild<QTableWidget*>("modeRanking"); table->setCurrentCell(2,0); QCOMPARE(readJson(path),first);
        QVERIFY(withDecision(panel,[](DecisionDialog* dialog,int& phase){if(phase++)return;dialog->findChild<QLineEdit*>("decisionEngineer")->setText("Second test engineer");dialog->findChild<QPushButton*>("submitDecision")->click();}));
        auto second=readJson(path); QCOMPARE(second["events"].size(),size_t(2)); QCOMPARE(second["events"][0]["record"],record);
        QCOMPARE(second["events"][1]["record"]["run_id"],Json(inputs[0].request.run_id));
        panel.markPrevious(); QVERIFY(!panel.property("decisionCurrent").toBool()); auto stale=readJson(path); validate_decision_journal(stale);
        QCOMPARE(stale["events"].size(),size_t(3)); QCOMPARE(stale["events"][0]["record"],record); QVERIFY(stale["current_decision_id"].is_null());
        panel.setBatch(items,false,"new-batch"); apply->click(); QTRY_VERIFY_WITH_TIMEOUT(!panel.busy(),10000);
        QVERIFY(!panel.property("decisionCurrent").toBool()); QCOMPARE(readJson(path),stale);
    }
    void decisionCancellationDuringVerificationDiscardsLateResult(){
        QTemporaryDir directory; auto items=rankingItems(directory,ranking_fixture::inputs()); auto path=directory.filePath("decisions.json");
        RankingPanel panel(nullptr,path); panel.setBatch(items,false,"decision-batch"); panel.findChild<QComboBox*>("rankingPolicy")->setCurrentIndex(1);
        panel.findChild<QPushButton*>("rankModes")->click(); QTRY_VERIFY_WITH_TIMEOUT(!panel.busy(),10000); bool working=false;
        QVERIFY(withDecision(panel,[&](DecisionDialog* dialog,int& phase){if(phase++)return;dialog->findChild<QLineEdit*>("decisionEngineer")->setText("Cancel test");
            dialog->findChild<QPushButton*>("submitDecision")->click(); working=panel.busy(); dialog->findChild<QPushButton*>("cancelDecision")->click();}));
        QTRY_VERIFY_WITH_TIMEOUT(!panel.busy(),10000); QVERIFY(working); QVERIFY(!QFile::exists(path)); QVERIFY(!panel.property("decisionCurrent").toBool());
    }
    void decisionRejectsChangedSourceAndKeepsName(){
        QTemporaryDir directory; auto items=rankingItems(directory,ranking_fixture::inputs()); auto path=directory.filePath("decisions.json");
        RankingPanel panel(nullptr,path); panel.setBatch(items,false,"decision-batch"); panel.findChild<QComboBox*>("rankingPolicy")->setCurrentIndex(1);
        panel.findChild<QPushButton*>("rankModes")->click(); QTRY_VERIFY_WITH_TIMEOUT(!panel.busy(),10000);
        QFile changed(items[0].resultPath); QVERIFY(changed.open(QIODevice::Append)); QCOMPARE(changed.write(" "),qint64(1)); changed.close(); bool rejected=false,preserved=false;
        QVERIFY(withDecision(panel,[&](DecisionDialog* dialog,int& phase){
            if(phase==0){++phase;dialog->findChild<QLineEdit*>("decisionEngineer")->setText("Source change test");dialog->findChild<QPushButton*>("submitDecision")->click();}
            else if(phase==1&&!panel.busy()){++phase;rejected=!dialog->findChild<QLabel*>("decisionError")->text().isEmpty();preserved=dialog->findChild<QLineEdit*>("decisionEngineer")->text()=="Source change test";dialog->reject();}}));
        QVERIFY(rejected&&preserved); QVERIFY(!QFile::exists(path));
    }
    void decisionWriteFailureCanBeRetriedAndPolicyChangeInvalidates(){
        QTemporaryDir directory; auto items=rankingItems(directory,ranking_fixture::inputs()); auto path=directory.filePath("missing/decisions.json");
        RankingPanel panel(nullptr,path); panel.setBatch(items,false,"decision-batch"); panel.findChild<QComboBox*>("rankingPolicy")->setCurrentIndex(1);
        panel.findChild<QPushButton*>("rankModes")->click(); QTRY_VERIFY_WITH_TIMEOUT(!panel.busy(),10000); bool failed=false,preserved=false;
        QVERIFY(withDecision(panel,[&](DecisionDialog* dialog,int& phase){
            if(phase==0){++phase;dialog->findChild<QLineEdit*>("decisionEngineer")->setText("Write retry test");dialog->findChild<QPushButton*>("submitDecision")->click();}
            else if(phase==1&&!panel.busy()){++phase;failed=!panel.property("decisionCurrent").toBool()&&!QFile::exists(path)&&!dialog->findChild<QLabel*>("decisionError")->text().isEmpty();preserved=dialog->findChild<QLineEdit*>("decisionEngineer")->text()=="Write retry test";
                QDir().mkpath(QFileInfo(path).absolutePath());dialog->findChild<QPushButton*>("submitDecision")->click();}}));
        QVERIFY(failed&&preserved); QVERIFY(panel.property("decisionCurrent").toBool()); auto original=readJson(path)["events"][0]["record"];
        panel.findChild<QComboBox*>("rankingPolicy")->setCurrentIndex(0); QVERIFY(!panel.property("decisionCurrent").toBool());
        auto journal=readJson(path); validate_decision_journal(journal); QCOMPARE(journal["events"][0]["record"],original); QCOMPARE(journal["events"][1]["kind"],Json("invalidated"));
    }
    void decisionInputChangeDuringVerificationAndFailedInvalidationStayInactive(){
        QTemporaryDir directory; auto items=rankingItems(directory,ranking_fixture::inputs()); auto path=directory.filePath("decisions.json");
        RankingPanel panel(nullptr,path); panel.setBatch(items,false,"decision-batch"); panel.findChild<QComboBox*>("rankingPolicy")->setCurrentIndex(1);
        panel.findChild<QPushButton*>("rankModes")->click(); QTRY_VERIFY_WITH_TIMEOUT(!panel.busy(),10000); bool rejected=false;
        QVERIFY(withDecision(panel,[&](DecisionDialog* dialog,int& phase){
            if(phase==0){++phase;dialog->findChild<QLineEdit*>("decisionEngineer")->setText("Changed inputs test");dialog->findChild<QPushButton*>("submitDecision")->click();panel.markPrevious();}
            else if(phase==1&&!panel.busy()){++phase;rejected=!dialog->findChild<QLabel*>("decisionError")->text().isEmpty();dialog->reject();}}));
        QVERIFY(rejected); QVERIFY(!QFile::exists(path));
        auto inputs=load_ranking_inputs(items);auto ranking=encode_ranking(rank_modes(inputs,time_margin_order));ranking["batch_id"]="decision-batch";
        auto record=make_decision(inputs,ranking,items[2].request.run_id,"Store test","2026-11-29T12:34:56Z","store-test");
        DecisionStore store(path);store.confirm(record);auto before=readJson(path);QFile locked(path);QVERIFY(locked.open(QIODevice::ReadOnly));
        // A directory in place of the target gives a deterministic write failure without changing permissions.
        locked.close(); auto backup=directory.filePath("saved-original.json");QVERIFY(QFile::rename(path,backup));QVERIFY(QDir().mkdir(path));
        store.invalidate("Inputs changed","2026-11-29T12:35:00Z");QVERIFY(!store.current());QVERIFY(!store.error().isEmpty());QCOMPARE(readJson(backup),before);
        QCOMPARE(store.document()["events"][0]["record"],record);QCOMPARE(store.document()["events"][1]["kind"],Json("invalidated"));validate_decision_journal(store.document());
    }
    void rankingFiltersOrdersExportsAndOpensTheCorrectCheck(){
        QTemporaryDir directory;auto inputs=ranking_fixture::inputs();auto items=rankingItems(directory,inputs);RankingPanel panel;panel.setBatch(items,false,"fixture-batch");auto apply=panel.findChild<QPushButton*>("rankModes");auto policy=panel.findChild<QComboBox*>("rankingPolicy");auto table=panel.findChild<QTableWidget*>("modeRanking");QCOMPARE(policy->currentIndex(),0);apply->click();QTRY_VERIFY_WITH_TIMEOUT(!panel.busy(),10000);QCOMPARE(panel.property("state").toString(),QString("policy_required"));QCOMPARE(table->rowCount(),4);QCOMPARE(table->item(0,0)->text(),QString::fromUtf8("–"));QCOMPARE(table->item(3,2)->text(),QString::fromUtf8("Исключён"));
        policy->setCurrentIndex(1);QVERIFY(panel.property("rankingPath").toString().isEmpty());apply->click();QTRY_VERIFY_WITH_TIMEOUT(!panel.busy(),10000);QCOMPARE(panel.property("state").toString(),QString("ranked"));QCOMPARE(table->item(0,1)->text(),QString::fromStdString(inputs[2].request.project.modes[2].name));QCOMPARE(table->item(0,0)->text(),QString("1"));QCOMPARE(table->item(0,3)->text(),QString("60"));QVERIFY(panel.findChild<QPlainTextEdit*>("rankingModeDetails")->toPlainText().contains(QString::fromUtf8("Внутренняя стенка")));QVERIFY(panel.findChild<QPlainTextEdit*>("rankingModeDetails")->toPlainText().contains(QString::fromUtf8("линейно")));QVERIFY(panel.findChild<QPlainTextEdit*>("rankingModeDetails")->toPlainText().contains("7800"));
        bool opened=false,correct=false;QTimer modal;connect(&modal,&QTimer::timeout,[&]{auto dialog=qobject_cast<QDialog*>(QApplication::activeModalWidget());if(!dialog||opened)return;auto check=dialog->findChild<QWidget*>("constraintPanel");if(!check)return;opened=true;correct=check->property("state").toString()=="passed"&&check->findChild<QLabel*>("constraintStatus")->text().contains(QString::fromStdString(inputs[2].request.run_id));dialog->accept();});modal.start(5);panel.findChild<QPushButton*>("openRankCheck")->click();modal.stop();QVERIFY(opened&&correct);
        QFile protocol(panel.property("rankingPath").toString());QVERIFY(protocol.open(QIODevice::ReadOnly));auto expected=Json::parse(protocol.readAll().toStdString());QCOMPARE(expected.at("batch_id"),Json("fixture-batch"));QVERIFY(expected.at("rows")[0]["result_sha256"].get<std::string>().size()==64);QCOMPARE(expected.at("rows")[0]["constraints"]["request"],encode_request(inputs[0].request));protocol.close();
        auto exported=directory.filePath("exported-ranking.json");bool picked=false;QTimer save;connect(&save,&QTimer::timeout,[&]{auto dialog=qobject_cast<QFileDialog*>(QApplication::activeModalWidget());if(!dialog)return;picked=true;enter_test_file_path(dialog,exported);QTimer::singleShot(20,dialog,[dialog]{QMetaObject::invokeMethod(dialog,"accept");});});save.start(5);panel.findChild<QPushButton*>("saveRanking")->click();save.stop();QVERIFY(picked);QFile file(exported);QVERIFY(file.open(QIODevice::ReadOnly));QCOMPARE(Json::parse(file.readAll().toStdString()),expected);
        auto mismatched=items;mismatched[0].request.nr=3;panel.setBatch(mismatched,false,"different-mesh");apply->click();QTRY_VERIFY_WITH_TIMEOUT(!panel.busy(),10000);QCOMPARE(panel.property("state").toString(),QString("incomparable"));QVERIFY(panel.findChild<QLabel*>("rankingStatus")->text().contains(QString::fromUtf8("сетка")));QCOMPARE(table->item(0,0)->text(),QString::fromUtf8("–"));
    }
    void rankingDiscardsAnOutcomeAfterInputsOrBatchChange(){
        QTemporaryDir directory;auto inputs=ranking_fixture::inputs();auto items=rankingItems(directory,inputs);RankingPanel panel;panel.setBatch(items,false,"old-batch");auto apply=panel.findChild<QPushButton*>("rankModes");panel.findChild<QComboBox*>("rankingPolicy")->setCurrentIndex(1);apply->click();QVERIFY(panel.busy());panel.markPrevious();QTRY_VERIFY_WITH_TIMEOUT(!panel.busy(),10000);QVERIFY(panel.property("rankingPath").toString().isEmpty());QVERIFY(!apply->isEnabled());QVERIFY(panel.findChild<QLabel*>("rankingStatus")->text().contains(QString::fromUtf8("Входы изменены")));
        panel.setBatch(items,false,"new-batch");QVERIFY(apply->isEnabled());apply->click();auto queued=items;for(auto& item:queued)item.state=JobState::Queued;panel.setBatch(queued,true,"running-batch");QTRY_VERIFY_WITH_TIMEOUT(!panel.busy(),10000);QVERIFY(panel.property("rankingPath").toString().isEmpty());QVERIFY(!apply->isEnabled());auto table=panel.findChild<QTableWidget*>("modeRanking");QCOMPARE(table->item(0,2)->text(),job_state_label(JobState::Queued));
        for(auto& item:queued){item.state=JobState::Failed;item.message="Synthetic failure";}panel.setBatch(queued,false,"running-batch");apply->click();QTRY_VERIFY_WITH_TIMEOUT(!panel.busy(),10000);QCOMPARE(panel.property("state").toString(),QString("no_candidates"));QCOMPARE(table->rowCount(),4);QVERIFY(panel.findChild<QLabel*>("rankingStatus")->text().contains(QString::fromUtf8("Рекомендация отсутствует")));
    }
    void rankingUsesRealBatchAndInvalidatesAfterEditingTheForm(){
        Window w;button(w,"Демо DN180")->click();button(w,"Расчёты")->click();button(w,"Условия учебного примера")->click();w.findChild<QDoubleSpinBox*>("runDuration")->setValue(.1);w.findChild<QSpinBox*>("radialCells")->setValue(3);w.findChild<QSpinBox*>("axialCells")->setValue(4);button(w,"Запустить пакет")->click();auto apply=w.findChild<QPushButton*>("rankModes");QVERIFY(!apply->isEnabled());QTRY_VERIFY_WITH_TIMEOUT(apply->isEnabled(),10000);button(w,"Результаты")->click();auto panel=w.findChild<QFrame*>("rankingPanel");w.findChild<QComboBox*>("rankingPolicy")->setCurrentIndex(1);apply->click();QTRY_VERIFY_WITH_TIMEOUT(!panel->property("rankingPath").toString().isEmpty(),10000);QCOMPARE(panel->property("state").toString(),QString("no_candidates"));QCOMPARE(w.findChild<QTableWidget*>("modeRanking")->rowCount(),3);w.findChild<QLineEdit*>("initial_temperature_c")->setText("30");QVERIFY(panel->property("rankingPath").toString().isEmpty());QVERIFY(!apply->isEnabled());
    }
    void constraintChecksShowExcessAndReplacePreviousScenario(){
        QTemporaryDir directory;auto path=directory.filePath("constraints.json");auto p=demo_project();apply_teaching_conditions(p);for(auto& c:p.evaluation.criteria){c.region="whole_model";c.interval="all";c.equality="allow";c.source="Synthetic limit source";}p.settings.max_c=100;p.settings.max_delta_c=100;p.settings.max_rate_c_min=5;SolverRequest q{p,p.modes[0].id,"constraint-ui","constraint-revision",2,2,180,1,60};auto result=encode_result(q,solve_sequential(q));result["frames"][1]["temperature_c"]={30.8,28,25,25};result["frames"][2]["temperature_c"]={34.4,29,25,25};result["frames"][3]["temperature_c"]={34.4,29,25,25};ConstraintPanel panel;panel.setResult(&q,result,path);auto table=panel.findChild<QTableWidget*>("constraintChecks");QCOMPARE(panel.property("state").toString(),QString("violated"));QCOMPARE(table->item(2,2)->text(),QString("5.800"));QCOMPARE(table->item(2,3)->text(),QString("5.000"));QCOMPARE(table->item(2,4)->text(),QString("0.800"));QCOMPARE(table->item(2,5)->text(),QString::fromUtf8("°C/мин"));QVERIFY(panel.findChild<QLabel*>("constraintDetails")->text().contains("Synthetic limit source"));QVERIFY(panel.findChild<QLabel*>("constraintStatus")->text().contains("constraint-ui"));
        auto close=q;close.project.settings.max_rate_c_min=table->item(2,2)->toolTip().toDouble()-1e-8;panel.setResult(&close,result);QCOMPARE(table->item(2,2)->text(),table->item(2,3)->text());QVERIFY(table->item(2,2)->toolTip().toDouble()>table->item(2,3)->toolTip().toDouble());QCOMPARE(table->item(2,1)->text(),QString::fromUtf8("Нарушен"));
        auto next=q;next.run_id="next-scenario";next.mode_id=p.modes[1].id;next.project.settings.max_rate_c_min=100;auto nextResult=result;nextResult["run_id"]=next.run_id;nextResult["mode_id"]=next.mode_id;panel.setResult(&next,nextResult,path);QCOMPARE(panel.property("state").toString(),QString("passed"));QCOMPARE(table->item(2,4)->text(),QString("0.000"));QVERIFY(!panel.findChild<QLabel*>("constraintStatus")->text().contains("constraint-ui"));QFile file(path);QVERIFY(file.open(QIODevice::ReadOnly));auto protocol=Json::parse(file.readAll().toStdString());QCOMPARE(protocol.at("run_id"),Json("next-scenario"));QCOMPARE(protocol.at("mode_id"),Json(next.mode_id));file.close();next.project.settings.max_rate_c_min.reset();panel.setResult(&next,nextResult,path);QCOMPARE(panel.property("state").toString(),QString("incomplete"));QCOMPARE(table->item(2,2)->text(),QString::fromUtf8("–"));QVERIFY(panel.findChild<QLabel*>("constraintStatus")->text().contains(QString::fromUtf8("не завершена")));panel.setResult(&next,Json());QVERIFY(!panel.property("allEvaluated").toBool());QCOMPARE(table->item(0,1)->text(),QString::fromUtf8("Не оценён"));
    }
    void windowConstraintReportKeepsTheCalculationSnapshot(){
        Window w;button(w,"Демо DN180")->click();button(w,"Расчёты")->click();button(w,"Условия учебного примера")->click();w.findChild<QDoubleSpinBox*>("runDuration")->setValue(.1);w.findChild<QSpinBox*>("radialCells")->setValue(3);w.findChild<QSpinBox*>("axialCells")->setValue(4);button(w,"Последовательный расчёт")->click();auto panel=w.findChild<QWidget*>("constraintPanel");QVERIFY(panel);QTRY_VERIFY_WITH_TIMEOUT(!panel->property("constraintsPath").toString().isEmpty(),10000);QFile file(panel->property("constraintsPath").toString());QVERIFY(file.open(QIODevice::ReadOnly));auto before=file.readAll();auto protocol=Json::parse(before.toStdString());QVERIFY(protocol.at("request").is_object());QCOMPARE(protocol.at("state"),Json("incomplete"));file.close();w.findChild<QLineEdit*>("initial_temperature_c")->setText("30");QVERIFY(file.open(QIODevice::ReadOnly));QCOMPARE(file.readAll(),before);QVERIFY(w.findChild<QLabel*>("thermalIdentity")->text().contains(QString::fromUtf8("предыдущий результат")));
    }
    void metricScopeTimeAndUndefinedTargetStayExplicit(){
        QTemporaryDir directory;auto path=directory.filePath("metrics.json");auto p=demo_project();apply_teaching_conditions(p);p.evaluation.target={"inner_wall","minimum_within_tolerance","Synthetic target source"};p.settings.target_c=318;p.settings.tolerance_c=0;p.settings.max_duration_s=150;SolverRequest q{p,p.modes[0].id,"metric-view","metric-revision",2,2,150,1,60};auto result=encode_result(q,solve_sequential(q));result["frames"][1]["temperature_c"]={258,300,346,300};result["frames"][2]["temperature_c"]={318,330,316,300};result["frames"][3]["temperature_c"]={348,360,346,330};MetricsPanel panel;panel.setResult(result,&p,path);panel.select(1);auto values=panel.findChild<QLabel*>("thermalMetrics");QVERIFY(values->text().contains("88.00"));panel.findChild<QComboBox*>("metricRegion")->setCurrentIndex(1);QVERIFY(values->text().contains("42.00"));QVERIFY(panel.findChild<QLabel*>("targetMetrics")->text().contains("120"));panel.select(0);QVERIFY(values->text().contains(QString::fromUtf8("max dT/dt: –")));QFile file(path);QVERIFY(file.open(QIODevice::ReadOnly));auto protocol=Json::parse(file.readAll().toStdString());QCOMPARE(protocol.at("run_id"),Json("metric-view"));QCOMPARE(protocol.at("target").at("time_s"),Json(120));QCOMPARE(protocol.at("regions")[0]["frames"][3]["time_s"],Json(150));file.close();
        p.settings.target_c=1000;panel.setResult(result,&p,path);QVERIFY(panel.findChild<QLabel*>("targetMetrics")->text().contains(QString::fromUtf8("не обнаружена")));QVERIFY(file.open(QIODevice::ReadOnly));QVERIFY(Json::parse(file.readAll().toStdString()).at("target").at("time_s").is_null());file.close();p.evaluation.target.rule="unspecified";panel.setResult(result,&p,{});QVERIFY(panel.findChild<QLabel*>("targetMetrics")->text().contains(QString::fromUtf8("не определено")));QVERIFY(panel.property("metricsPath").toString().isEmpty());
    }
    void pointEditorRejectsOutsideAndPreservesInput(){
        auto p=demo_project();apply_teaching_conditions(p);SolverRequest q{p,p.modes[0].id,"editor-points","points-revision",2,2,2,1,1};auto result=encode_result(q,solve_sequential(q));ControlPointEditor editor(result,default_points(result));editor.show();auto table=editor.findChild<QTableWidget*>("controlPointTable");auto save=editor.findChild<QPushButton*>("savePoints");table->item(0,1)->setText("119");save->click();QVERIFY(editor.isVisible());QCOMPARE(table->item(0,1)->text(),QString("119"));QVERIFY(editor.findChild<QLabel*>("pointError")->text().contains(QString::fromUtf8("вне")));table->item(0,1)->setText("bad coordinate");save->click();QVERIFY(editor.isVisible());QCOMPARE(table->item(0,1)->text(),QString("bad coordinate"));table->item(0,1)->setText("120,5");table->item(0,0)->setText("T2");save->click();QVERIFY(editor.isVisible());table->item(0,0)->setText(QString::fromUtf8("Стенка"));save->click();QCOMPARE(editor.result(),int(QDialog::Accepted));QCOMPARE(editor.points()[0].name,std::string("Стенка"));QCOMPARE(editor.points()[0].r_m,.1205);
    }
    void pointEditsPersistOnlyForTheirRunAndFollowTime(){
        QTemporaryDir directory;auto path=directory.filePath("control-points.json");auto p=demo_project();apply_teaching_conditions(p);SolverRequest q{p,p.modes[0].id,"point-view","point-revision",2,2,2,1,1};auto solved=solve_sequential(q);solved.frames[1].temperature={10,20,30,40};solved.frames[2].temperature={11,21,31,41};auto result=encode_result(q,solved);ThermalResultView view;view.setResult(result,"Synthetic point fixture",false,path);QVERIFY(QFile::exists(path));bool edited=false;QTimer timer;connect(&timer,&QTimer::timeout,[&]{auto editor=dynamic_cast<ControlPointEditor*>(QApplication::activeModalWidget());if(!editor||edited)return;edited=true;auto table=editor->findChild<QTableWidget*>("controlPointTable");table->setRowCount(1);table->item(0,0)->setText("Inner edge");table->item(0,1)->setText("120");table->item(0,2)->setText("0");editor->findChild<QPushButton*>("savePoints")->click();});timer.start(5);view.findChild<QPushButton*>("editPoints")->click();timer.stop();QVERIFY(edited);auto values=view.findChild<QTableWidget*>("pointValues");QCOMPARE(values->rowCount(),1);QCOMPARE(values->item(0,0)->text(),QString("Inner edge"));QCOMPARE(values->item(0,1)->text(),QString("120"));QCOMPARE(values->item(0,3)->text(),QString("155"));QCOMPARE(values->item(0,5)->text(),QString("11.000"));view.findChild<QSlider*>("resultTime")->setValue(1);QCOMPARE(values->item(0,5)->text(),QString("10.000"));
        ThermalResultView reopened;reopened.setResult(result,"Same run",false,path);QCOMPARE(reopened.findChild<QTableWidget*>("pointValues")->rowCount(),1);QCOMPARE(reopened.findChild<QTableWidget*>("pointValues")->item(0,0)->text(),QString("Inner edge"));auto other=result;other["run_id"]="other-run";reopened.setResult(other,"Other run",false,directory.filePath("other.json"));QCOMPARE(reopened.findChild<QTableWidget*>("pointValues")->rowCount(),3);QCOMPARE(reopened.findChild<QTableWidget*>("pointValues")->item(0,0)->text(),QString("T1"));reopened.setResult(other,"Wrong sidecar",false,path);QCOMPARE(reopened.findChild<QTableWidget*>("pointValues")->rowCount(),0);QVERIFY(reopened.findChild<QLabel*>("pointStatus")->text().contains(QString::fromUtf8("Ошибка")));QFile file(path);QVERIFY(file.open(QIODevice::ReadOnly));QCOMPARE(Json::parse(file.readAll().toStdString()).at("run_id"),Json("point-view"));
    }
    void curveRendererLeavesMissingIntervalBlank(){
        TemperatureCurves curves;curves.resize(600,300);curves.setCurves({{"Gap",{{0,0.},{60,std::nullopt},{120,10.}}}});auto gap=curves.grab().toImage();QCOMPARE(gap.pixelColor(312,132),QColor("#f8fafc"));curves.setCurves({{"Gap",{{0,0.},{60,5.},{120,10.}}}});auto full=curves.grab().toImage();QVERIFY(full.pixelColor(312,132)!=QColor("#f8fafc"));
    }
    void fieldTimeScaleAndIdentityStayConsistent(){
        auto p=demo_project();apply_teaching_conditions(p);SolverRequest q{p,p.modes[0].id,"field-render-test","field-revision",2,2,2,1,1};auto solved=solve_sequential(q);solved.frames[1].temperature={25,30,35,40};solved.frames[2].temperature={25,40,60,100};auto result=encode_result(q,solved);ThermalResultView view;view.setResult(result,"Synthetic rendering fixture",false);auto time=view.findChild<QSlider*>("resultTime");auto field=view.findChild<QWidget*>("temperatureField");auto scale=view.findChild<QComboBox*>("temperatureScale");auto metrics=view.findChild<QLabel*>("thermalMetrics");QCOMPARE(time->value(),2);QCOMPARE(field->property("scaleMaximum").toDouble(),100.);QVERIFY(view.findChild<QLabel*>("thermalIdentity")->text().contains("field-render-test"));QVERIFY(metrics->text().contains("100.00"));time->setValue(0);QVERIFY(metrics->text().contains("25.00"));QCOMPARE(field->property("scaleMinimum").toDouble(),25.);QCOMPARE(field->property("scaleMaximum").toDouble(),100.);scale->setCurrentIndex(1);QCOMPARE(field->property("scaleMaximum").toDouble(),25.);time->setValue(1);QCOMPARE(field->property("scaleMaximum").toDouble(),40.);
        auto bad=result;bad["frames"][1]["temperature_c"][0]=nullptr;QVERIFY_THROWS_EXCEPTION(std::invalid_argument,view.setResult(bad,"Bad",false));QVERIFY(view.findChild<QLabel*>("thermalIdentity")->text().contains("field-render-test"));bad=result;bad["units"]["temperature"]="K";QVERIFY_THROWS_EXCEPTION(std::invalid_argument,view.setResult(bad,"Bad",false));
    }
    void fieldImageChangesWithSavedFrame(){
        auto p=demo_project();apply_teaching_conditions(p);SolverRequest q{p,p.modes[0].id,"image-test","image-revision",2,2,2,1,1};auto solved=solve_sequential(q);solved.frames[1].temperature={25,30,35,40};solved.frames[2].temperature={25,40,60,100};auto result=encode_result(q,solved);TemperatureCanvas canvas;canvas.resize(440,280);canvas.setFrame(result,1,std::pair{25.,100.});auto first=canvas.grab().toImage();canvas.setFrame(result,2,std::pair{25.,100.});auto second=canvas.grab().toImage();QVERIFY(!first.isNull());QVERIFY(first!=second);
    }
    void realSolverProcessAndSnapshot(){
        auto p=demo_project();apply_teaching_conditions(p);SolverRequest q{p,p.modes[0].id,"process-test","revision-process",7,9,123,10,40};RunController run;bool finished=false,success=false;QString message;int events=0;run.progress=[&](double){++events;};run.done=[&](bool ok,const QString& text){success=ok;message=text;finished=true;};run.start(q);q.project.name="Edited after launch";
        QTRY_VERIFY_WITH_TIMEOUT(finished,10000);QVERIFY2(success,qPrintable(message));QVERIFY(events>0);QCOMPARE(run.request().project.name,p.name);QCOMPARE(run.result.at("frames").size(),size_t(5));QVERIFY(QFileInfo::exists(run.requestPath()));QVERIFY(QFileInfo::exists(run.resultPath()));QDir(QFileInfo(run.requestPath()).absolutePath()).removeRecursively();
    }
    void workerUnicodeFilesAndFailurePreservesOutput(){
        QTemporaryDir directory;QVERIFY(directory.isValid());auto folder=directory.filePath(QString::fromUtf8("Расчёт клапана"));QVERIFY(QDir().mkpath(folder));auto input=folder+"/request.json",output=folder+"/result.json",cancel=folder+"/cancel.flag";
        auto p=demo_project();apply_teaching_conditions(p);SolverRequest q{p,p.modes[0].id,"unicode-test","unicode-revision",3,4,2,1,1};auto data=QByteArray::fromStdString(encode_request(q).dump());QFile file(input);QVERIFY(file.open(QIODevice::WriteOnly));QCOMPARE(file.write(data),data.size());file.close();
        auto execute=[&]{QProcess worker;worker.start(QCoreApplication::applicationDirPath()+"/lockingvalve_solver.exe",{input,output,cancel});if(!worker.waitForFinished(10000))return -1;return worker.exitCode();};QCOMPARE(execute(),0);QFile result(output);QVERIFY(result.open(QIODevice::ReadOnly));auto original=result.readAll();result.close();validate_result(q,Json::parse(original.toStdString()));QCOMPARE(execute(),1);QVERIFY(result.open(QIODevice::ReadOnly));QCOMPARE(result.readAll(),original);result.close();
        QVERIFY(file.open(QIODevice::WriteOnly|QIODevice::Truncate));file.write("{broken}");file.close();QCOMPARE(execute(),1);QVERIFY(result.open(QIODevice::ReadOnly));QCOMPARE(result.readAll(),original);
    }
    void cancelRealSolverWithoutResult(){
        auto p=demo_project();apply_teaching_conditions(p);SolverRequest q{p,p.modes[0].id,"cancel-test","revision-cancel",128,128,600,1,600};RunController run;bool finished=false,success=true,responsive=false;QString message;run.done=[&](bool ok,const QString& text){success=ok;message=text;finished=true;};run.start(q);QTimer::singleShot(0,&run,[&]{responsive=true;run.cancel();});QTRY_VERIFY_WITH_TIMEOUT(finished,10000);QVERIFY(responsive);QVERIFY(!success);QVERIFY(message.contains(QString::fromUtf8("отменён")));QVERIFY(!QFileInfo::exists(run.resultPath()));QDir(QFileInfo(run.requestPath()).absolutePath()).removeRecursively();
    }
    void launchFromWindowAndInvalidateResult(){
        Window w;button(w,"Демо DN180")->click();button(w,"Расчёты")->click();button(w,"Условия учебного примера")->click();w.findChild<QDoubleSpinBox*>("runDuration")->setValue(.1);w.findChild<QSpinBox*>("radialCells")->setValue(7);w.findChild<QSpinBox*>("axialCells")->setValue(9);auto solver=w.findChild<QProcess*>("thermalSolverProcess");QVERIFY(solver);button(w,"Последовательный расчёт")->click();QTRY_VERIFY_WITH_TIMEOUT(w.findChild<QLabel*>("thermalMetrics")->text().contains("T max"),10000);QCOMPARE(w.findChild<QStackedWidget*>("pages")->currentIndex(),3);QVERIFY(button(w,"Последовательный расчёт")->isEnabled());w.findChild<QLineEdit*>("initial_temperature_c")->setText("30");bool previous=false;for(auto label:w.findChildren<QLabel*>())previous|=label->text().contains(QString::fromUtf8("Показан предыдущий результат"));QVERIFY(previous);
    }
    void initTestCase(){QApplication::setAttribute(Qt::AA_DontUseNativeDialogs);}
#ifdef LOCKINGVALVE_TEST_MPI_GUI
    void compareAndExportRealRunsThenRejectDifferentMesh(){
        Window w;button(w,"Демо DN180")->click();button(w,"Расчёты")->click();button(w,"Условия учебного примера")->click();w.findChild<QDoubleSpinBox*>("runDuration")->setValue(.1);w.findChild<QSpinBox*>("radialCells")->setValue(7);w.findChild<QSpinBox*>("axialCells")->setValue(9);auto seq=w.findChild<QComboBox*>("compareSequential"),mpi=w.findChild<QComboBox*>("compareMpi");button(w,"Последовательный расчёт")->click();QTRY_COMPARE_WITH_TIMEOUT(seq->count(),1,10000);button(w,"Расчёты")->click();button(w,"MPI-расчёт")->click();QTRY_COMPARE_WITH_TIMEOUT(mpi->count(),1,15000);button(w,"Расчёты")->click();button(w,"Сравнить реализации")->click();auto panel=w.findChild<QFrame*>("comparisonPanel");QVERIFY(panel);QTRY_VERIFY_WITH_TIMEOUT(!panel->property("protocolPath").toString().isEmpty(),10000);QVERIFY(w.findChild<QLabel*>("comparisonStatus")->text().contains(QString::fromUtf8("Сверка в пределах")));
        QTemporaryDir directory;auto saved=directory.filePath("comparison.json");QCOMPARE(dialogs(w,"Сохранить протокол",saved),1);QFile file(saved);QVERIFY(file.open(QIODevice::ReadOnly));auto protocol=Json::parse(file.readAll().toStdString());QCOMPARE(protocol.at("metric").at("value"),Json(0));QCOMPARE(protocol.at("mpi").at("processes"),Json(4));QCOMPARE(protocol.at("performance_target_checked"),Json(false));QVERIFY(protocol.at("sequential").at("request").at("run_id")!=protocol.at("mpi").at("request").at("run_id"));
        w.findChild<QSpinBox*>("radialCells")->setValue(8);button(w,"MPI-расчёт")->click();QTRY_COMPARE_WITH_TIMEOUT(mpi->count(),2,15000);button(w,"Расчёты")->click();mpi->setCurrentIndex(1);button(w,"Сравнить реализации")->click();QTRY_VERIFY_WITH_TIMEOUT(button(w,"Сравнить реализации")->isEnabled(),10000);QVERIFY(w.findChild<QLabel*>("comparisonStatus")->text().contains(QString::fromUtf8("Сетка")));QVERIFY(panel->property("protocolPath").toString().isEmpty());QVERIFY(!button(w,"Сохранить протокол")->isEnabled());
    }
    void mpiLaunchFromWindowShowsActualProcessCount(){
        Window w;button(w,"Демо DN180")->click();button(w,"Расчёты")->click();button(w,"Условия учебного примера")->click();w.findChild<QDoubleSpinBox*>("runDuration")->setValue(.1);w.findChild<QSpinBox*>("radialCells")->setValue(7);w.findChild<QSpinBox*>("axialCells")->setValue(9);w.findChild<QSpinBox*>("processCount")->setValue(4);button(w,"MPI-расчёт")->click();QTRY_VERIFY_WITH_TIMEOUT(w.findChild<QLabel*>("thermalMetrics")->text().contains("T max"),15000);QVERIFY(button(w,"MPI-расчёт")->isEnabled());bool actual=false;for(auto label:w.findChildren<QLabel*>())actual|=label->text().contains(QString::fromUtf8("MPI · процессов: 4"));QVERIFY2(actual,qPrintable(w.findChild<QLabel*>("runStatus")->text()));
    }
#endif
    void batchThroughWindowKeepsSeparateResults(){
        Window w;button(w,"Демо DN180")->click();button(w,"Расчёты")->click();button(w,"Условия учебного примера")->click();w.findChild<QDoubleSpinBox*>("runDuration")->setValue(.1);w.findChild<QSpinBox*>("radialCells")->setValue(3);w.findChild<QSpinBox*>("axialCells")->setValue(4);button(w,"Запустить пакет")->click();QVERIFY(!button(w,"Запустить пакет")->isEnabled());
        QTRY_VERIFY_WITH_TIMEOUT(button(w,"Запустить пакет")->isEnabled(),10000);auto results=w.findChild<QComboBox*>("resultRun");QVERIFY(results->count()>1);auto table=w.findChild<QTableWidget*>("jobsTable");QCOMPARE(table->rowCount(),results->count());std::set<QString> ids;for(int i=0;i<table->rowCount();++i){QCOMPARE(table->item(i,1)->text(),QString::fromUtf8("Завершено"));QVERIFY(ids.insert(table->item(i,5)->toolTip()).second);}results->setCurrentIndex(1);bool named=false;for(auto label:w.findChildren<QLabel*>())named|=label->text().startsWith(results->currentText()+" · ");QVERIFY(named);QVERIFY(w.findChild<QLabel*>("thermalMetrics")->text().contains("T max"));
    }
    void batchExcludesUncheckedMode(){
        Window w;button(w,"Демо DN180")->click();button(w,"Режимы прогрева")->click();auto modes=w.findChild<QListWidget*>("modesList");modes->setCurrentRow(1);for(auto checkbox:w.findChildren<QCheckBox*>())if(checkbox->text()==QString::fromUtf8("Включить в расчётный пакет"))checkbox->setChecked(false);
        button(w,"Расчёты")->click();button(w,"Условия учебного примера")->click();w.findChild<QDoubleSpinBox*>("runDuration")->setValue(.1);w.findChild<QSpinBox*>("radialCells")->setValue(3);w.findChild<QSpinBox*>("axialCells")->setValue(4);button(w,"Запустить пакет")->click();QTRY_VERIFY_WITH_TIMEOUT(button(w,"Запустить пакет")->isEnabled(),10000);QCOMPARE(w.findChild<QTableWidget*>("jobsTable")->rowCount(),modes->count()-1);QCOMPARE(w.findChild<QComboBox*>("resultRun")->count(),modes->count()-1);
    }
    void invalidInputRemainsEditable() {
        Window w;
        auto inner=w.findChild<QLineEdit*>("inner_radius_mm");
        auto outer=w.findChild<QLineEdit*>("outer_radius_mm");
        QVERIFY(inner);QVERIFY(outer);
        inner->setText("not-a-number");outer->setText("260");
        button(w,"Проверить")->click();
        QCOMPARE(inner->text(),QString("not-a-number"));QCOMPARE(outer->text(),QString("260"));
        bool message=false;
        for(auto l:w.findChildren<QLabel*>())message|=l->text().contains(QString::fromUtf8("конечное число"));
        QVERIFY(message);
    }
    void changingMaterialClearsOldProperties() {
        Window w;
        w.findChild<QLineEdit*>("density_kg_m3")->setText("7800");
        w.findChild<QLineEdit*>("material.source")->setText("old source");
        QTest::keyClicks(w.findChild<QLineEdit*>("material.id"),"new material");
        QVERIFY(w.findChild<QLineEdit*>("density_kg_m3")->text().isEmpty());
        QVERIFY(w.findChild<QLineEdit*>("material.source")->text().isEmpty());
    }
    void saveAndOpenThroughForm() {
        QTemporaryDir directory;QVERIFY(directory.isValid());
        const auto file=directory.filePath(QString::fromUtf8("Клапан.json"));
        Window original;button(original,"Демо DN180")->click();
        original.findChild<QLineEdit*>("name")->setText("Saved GUI project");
        QCOMPARE(dialogs(original,"Сохранить",file),1);
        QVERIFY(QFileInfo::exists(file));
        Window reopened;QCOMPARE(dialogs(reopened,"Открыть",file),1);
        QCOMPARE(reopened.findChild<QLineEdit*>("name")->text(),QString("Saved GUI project"));
        QCOMPARE(reopened.findChild<QLineEdit*>("inner_radius_mm")->text(),QString("120"));
        QCOMPARE(reopened.findChild<QLineEdit*>("material.source")->text(),original.findChild<QLineEdit*>("material.source")->text());
        button(reopened,"Проверить")->click();
        bool valid=false;
        for(auto l:reopened.findChildren<QLabel*>())valid|=l->text().contains(QString::fromUtf8("Структура входов корректна"));
        QVERIFY(valid);
    }
    void failedOpenKeepsCurrentProject() {
        QTemporaryDir directory;QVERIFY(directory.isValid());
        auto file=directory.filePath("broken.json");QFile broken(file);QVERIFY(broken.open(QIODevice::WriteOnly));
        broken.write("{broken");broken.close();
        Window w;QCOMPARE(dialogs(w,"Открыть",file),2);
        QCOMPARE(w.findChild<QLineEdit*>("name")->text(),QString::fromUtf8("Новый проект"));
    }
    void cancelKeepsUnsavedInputs() {
        Window w;w.findChild<QLineEdit*>("name")->setText("Unsaved project");
        w.findChild<QLineEdit*>("inner_radius_mm")->setText("123");
        QCOMPARE(dialogs(w,"Демо DN180",{},QMessageBox::Cancel),1);
        QCOMPARE(w.findChild<QLineEdit*>("name")->text(),QString("Unsaved project"));
        QCOMPARE(w.findChild<QLineEdit*>("inner_radius_mm")->text(),QString("123"));
    }
    void navigationAndValidation() {
        Window w;auto pages=w.findChild<QStackedWidget*>("pages");QVERIFY(pages);
        const char* sections[]={"Модель клапана","Режимы прогрева","Расчёты","Результаты","Сохранение и экспорт"};
        for(int i=0;i<5;++i){button(w,sections[i])->click();QCOMPARE(pages->currentIndex(),i);}
        button(w,"Модель клапана")->click();button(w,"Проверить")->click();QCOMPARE(pages->currentIndex(),0);
        button(w,"Демо DN180")->click();button(w,"Проверить")->click();QCOMPARE(pages->currentIndex(),1);
        button(w,"Скачать сводку CSV")->click();QVERIFY(w.findChild<QLabel*>("csvStatus")->text().contains(QString::fromUtf8("нет расчётов")));QVERIFY(w.findChild<QFrame*>("csvPanel")->property("csvSavedPath").toString().isEmpty());
    }
    void invalidModeStaysEditableWhenSwitching() {
        Window w;button(w,"Демо DN180")->click();button(w,"Режимы прогрева")->click();
        auto list=w.findChild<QListWidget*>("modesList");auto end=w.findChild<QLineEdit*>("mode.end_c");QVERIFY(list);QVERIFY(end);
        QCOMPARE(list->currentRow(),0);end->setText("bad value");list->setCurrentRow(1);
        QCOMPARE(list->currentRow(),0);QCOMPARE(end->text(),QString("bad value"));
        button(w,"Сохранить")->click();QCOMPARE(w.findChild<QStackedWidget*>("pages")->currentIndex(),1);QCOMPARE(end->text(),QString("bad value"));
        end->setText("550");list->setCurrentRow(1);QCOMPARE(list->currentRow(),1);QCOMPARE(end->text(),QString("535"));
    }
    void copiedModeAndPackageAreSavedIndependently() {
        QTemporaryDir directory;QVERIFY(directory.isValid());auto file=directory.filePath("modes.json");
        Window w;button(w,"Демо DN180")->click();button(w,"Режимы прогрева")->click();
        auto list=w.findChild<QListWidget*>("modesList");auto end=w.findChild<QLineEdit*>("mode.end_c");
        button(w,"Дублировать")->click();QCOMPARE(list->count(),4);QCOMPARE(list->currentRow(),3);
        end->setText("600");list->setCurrentRow(0);QCOMPARE(end->text(),QString("550"));
        w.findChild<QLineEdit*>("max_duration_min")->setText("125");
        QCOMPARE(dialogs(w,"Сохранить",file),1);
        auto saved=open_project(std::filesystem::path(file.toStdWString()));
        QCOMPARE(saved.modes.size(),size_t(4));QVERIFY(saved.modes[0].id!=saved.modes[3].id);
        QCOMPARE(*saved.modes[0].end_c,550.);QCOMPARE(*saved.modes[3].end_c,600.);
        QCOMPARE(*saved.settings.max_duration_s,7500.);QCOMPARE(*saved.geometry.inlet_mm,180.);
        Window reopened;QCOMPARE(dialogs(reopened,"Открыть",file),1);
        QCOMPARE(reopened.findChild<QLineEdit*>("max_duration_min")->text(),QString("125"));
        QCOMPARE(reopened.findChild<QListWidget*>("modesList")->count(),4);
    }
    void geometryPreviewRequiresValidDimensions() {
        Window w;auto pages=w.findChild<QStackedWidget*>("pages");
        button(w,"Просмотреть геометрию в 3D")->click();QCOMPARE(pages->currentIndex(),0);
        button(w,"Демо DN180")->click();button(w,"Просмотреть геометрию в 3D")->click();QCOMPARE(pages->currentIndex(),5);
        auto scene=w.findChild<QWidget*>("geometryView");QVERIFY(scene);QVERIFY(!scene->grab().isNull());
        button(w,"Разрез")->click();button(w,"Сверху")->click();button(w,"К модели")->click();
        QCOMPARE(w.findChild<QLineEdit*>("outer_radius_mm")->text(),QString("260"));
        w.findChild<QLineEdit*>("outer_radius_mm")->setText("100");
        button(w,"Просмотреть геометрию в 3D")->click();QCOMPARE(pages->currentIndex(),0);
    }
    void boundaryEditorPreservesInvalidInput() {
        auto mode=new_mode("Boundary test");BoundaryEditor editor(mode);editor.show();QVERIFY(editor.height()<=830);
        auto table=editor.findChild<QTableWidget*>("boundary.inner_wall.points");QVERIFY(table);
        table->setRowCount(3);
        for(int i=0;i<3;++i){table->setItem(i,0,new QTableWidgetItem(QString::number(i*60)));table->setItem(i,1,new QTableWidgetItem(QString::number(25+i*10)));}
        table->item(2,0)->setText("bad time");editor.findChild<QPushButton*>("saveBoundaries")->click();
        QVERIFY(editor.isVisible());QCOMPARE(table->item(2,0)->text(),QString("bad time"));
        table->item(2,0)->setText("60");editor.findChild<QPushButton*>("saveBoundaries")->click();
        QVERIFY(editor.isVisible());QVERIFY(editor.findChild<QLabel*>("boundaryStatus")->text().contains(QString::fromUtf8("строго возрастать")));
        table->item(2,0)->setText("120");editor.findChild<QPushButton*>("checkBoundaries")->click();
        QVERIFY(editor.findChild<QLabel*>("boundaryStatus")->text().contains(QString::fromUtf8("Выберите тип")));
        editor.findChild<QPushButton*>("saveBoundaries")->click();QCOMPARE(editor.result(),int(QDialog::Accepted));
        QCOMPARE(*editor.boundaries()[0].points[2].time_s,120.);QCOMPARE(*editor.boundaries()[0].points[0].temperature_c,25.);
        QVERIFY(!validate_boundaries(editor.boundaries(),true).empty());
        QVERIFY(mode.boundaries[0].points.empty());
    }
    void boundaryDraftIsSavedThroughProjectForm() {
        QTemporaryDir directory;QVERIFY(directory.isValid());auto file=directory.filePath("boundaries.json");
        Window w;button(w,"Демо DN180")->click();button(w,"Режимы прогрева")->click();
        bool edited=false;QTimer timer;
        connect(&timer,&QTimer::timeout,[&]{auto editor=dynamic_cast<BoundaryEditor*>(QApplication::activeModalWidget());if(!editor||edited)return;edited=true;
            auto type=editor->findChild<QComboBox*>("boundary.inner_wall.type");type->setCurrentIndex(type->findData("convection"));
            editor->findChild<QLineEdit*>("boundary.inner_wall.transfer")->setText("850");
            auto table=editor->findChild<QTableWidget*>("boundary.inner_wall.points");table->setRowCount(2);
            table->setItem(0,0,new QTableWidgetItem("0"));table->setItem(0,1,new QTableWidgetItem("25"));
            table->setItem(1,0,new QTableWidgetItem("300"));table->setItem(1,1,new QTableWidgetItem("350"));
            editor->findChild<QPushButton*>("saveBoundaries")->click();
        });
        timer.start(5);button(w,"Границы и временные точки")->click();timer.stop();QVERIFY(edited);
        QCOMPARE(dialogs(w,"Сохранить",file),1);auto saved=open_project(std::filesystem::path(file.toStdWString()));
        QCOMPARE(saved.modes[0].boundaries[0].type,std::string("convection"));
        QCOMPARE(*saved.modes[0].boundaries[0].points[1].time_s,300.);
        QCOMPARE(saved.modes[0].boundaries[0].interpolation,std::string("unspecified"));
        QVERIFY(saved.modes[1].boundaries[0].points.empty());
    }
    void criteriaEditorKeepsBadIntervalAndSeparateTarget() {
        auto p=demo_project();CriteriaEditor editor(p.evaluation,p.settings);editor.show();QVERIFY(editor.height()<=690);
        auto interval=editor.findChild<QComboBox*>("criterion.max_temperature.interval");interval->setCurrentIndex(interval->findData("range"));
        auto start=editor.findChild<QLineEdit*>("criterion.max_temperature.start_s");auto end=editor.findChild<QLineEdit*>("criterion.max_temperature.end_s");start->setText("120");end->setText("60");
        editor.findChild<QPushButton*>("saveCriteria")->click();QVERIFY(editor.isVisible());QCOMPARE(end->text(),QString("60"));
        QVERIFY(editor.findChild<QLabel*>("criteriaStatus")->text().contains(QString::fromUtf8("позже начала")));
        end->setText("300");editor.findChild<QLineEdit*>("target.source")->setText("Independent target source");
        editor.findChild<QPushButton*>("saveCriteria")->click();QCOMPARE(editor.result(),int(QDialog::Accepted));
        QCOMPARE(*editor.rules().criteria[0].start_s,120.);QCOMPARE(editor.rules().target.source,std::string("Independent target source"));
        QVERIFY(!validate_evaluation(editor.rules(),p.settings,true).empty());
    }
    void criteriaSourcesPersistThroughProjectForm() {
        QTemporaryDir directory;QVERIFY(directory.isValid());auto file=directory.filePath("criteria.json");Window w;button(w,"Демо DN180")->click();button(w,"Режимы прогрева")->click();bool edited=false;QTimer timer;
        connect(&timer,&QTimer::timeout,[&]{auto editor=dynamic_cast<CriteriaEditor*>(QApplication::activeModalWidget());if(!editor||edited)return;edited=true;
            editor->findChild<QLineEdit*>("criterion.max_temperature.source")->setText("Metal limit source");editor->findChild<QLineEdit*>("target.source")->setText("Target source");editor->findChild<QPushButton*>("saveCriteria")->click();});
        timer.start(5);button(w,"Область и источники критериев")->click();timer.stop();QVERIFY(edited);QCOMPARE(dialogs(w,"Сохранить",file),1);
        auto saved=open_project(std::filesystem::path(file.toStdWString()));QCOMPARE(saved.evaluation.criteria[0].source,std::string("Metal limit source"));QCOMPARE(saved.evaluation.target.source,std::string("Target source"));QCOMPARE(*saved.settings.target_c,500.);QCOMPARE(*saved.settings.max_c,550.);
    }
};
QTEST_MAIN(GuiTests)
#include "gui_tests.moc"
