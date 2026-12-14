// Воспроизводит действия пользователя в окнах Qt. Проверяет ввод, переходы между страницами,
// расчёты, анализ результатов, подтверждение и выгрузку.

#define LOCKINGVALVE_GUI_TEST
#include "../src/gui/main.cpp"
#include "ranking_fixture.hpp"
#include "file_dialog_input.hpp"
#include <QtTest>
#include <QTemporaryDir>
#include <QTimer>
using namespace std;

class GuiTests : public QObject {
    Q_OBJECT
    static int csvDialogs(Window& window,const char* action,const QString& path,bool all,bool cancel=false){
        QTimer timer;bool composed=false,picked=false;int seen=0;
        QObject::connect(&timer,&QTimer::timeout,[&]{auto modal=QApplication::activeModalWidget();if(auto choice=dynamic_cast<CsvChoiceDialog*>(modal);choice&&!composed){composed=true;++seen;if(all)choice->findChild<QComboBox*>("csvSelection")->setCurrentIndex(0);choice->findChild<QPushButton*>(cancel?"cancelCsv":"chooseCsvFile")->click();}
            else if(auto file=qobject_cast<QFileDialog*>(modal);file&&!picked){picked=true;++seen;enter_test_file_path(file,path);QTimer::singleShot(20,file,[file]{QMetaObject::invokeMethod(file,"accept");});}});
        timer.start(5);button(window,action)->click();timer.stop();return seen;
    }
    static Json readJson(const QString& path){QFile file(path);if(!file.open(QIODevice::ReadOnly))qFatal("Cannot read decision journal");return Json::parse(file.readAll().toStdString());}
    static bool withDecision(RankingPanel& panel,const function<void(DecisionDialog*,int&)>& action){
        QTimer timer;QElapsedTimer elapsed;elapsed.start();int phase=0;bool timedOut=false;
        QObject::connect(&timer,&QTimer::timeout,[&]{auto dialog=dynamic_cast<DecisionDialog*>(QApplication::activeModalWidget());if(!dialog)return;
            if(elapsed.elapsed()>5000){timedOut=true;dialog->reject();return;}action(dialog,phase);});
        timer.start(5);panel.findChild<QPushButton*>("confirmEngineerMode")->click();timer.stop();return !timedOut&&phase>0;
    }
    static vector<BatchItem> rankingItems(QTemporaryDir& directory,const vector<RankingInput>& inputs){
        vector<BatchItem> items;
        for(size_t i=0;i<inputs.size();++i){auto& input=inputs[i];BatchItem item;item.request=input.request;item.state=JobState::Completed;item.mpi=input.mpi;item.processes=input.processes;item.resultPath=directory.filePath(QString("result-%1.json").arg(i));QFile file(item.resultPath);if(!file.open(QIODevice::WriteOnly))qFatal("Cannot write ranking fixture");auto data=QByteArray::fromStdString(input.result.dump());if(file.write(data)!=data.size())qFatal("Incomplete fixture");items.push_back(std::move(item));}return items;
    }
    static void loadLegacy(Window& w) {
        w.project_=demo_project();
        w.findChild<QComboBox*>("processCount")->setCurrentText("2");
        w.path_.clear();
        w.fill();
        w.edited();
    }
    static QPushButton* button(Window& w,const char* text) {
        for(auto b:w.findChildren<QPushButton*>())if(b->text()==QString::fromUtf8(text)||b->accessibleName()==QString::fromUtf8(text)){
            if(QString::fromUtf8(text)==QString::fromUtf8("Сохранить"))button(w,"Сохранение и экспорт")->click();
            return b;
        }
        qFatal("Expected button was not found");
        return nullptr;
    }
    // Управляем модальными окнами во вложенном цикле обработки событий кнопки.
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
        timer.start(5);
        if(QString::fromUtf8(action)=="Открыть")w.findChild<QAction*>("openFromFile")->trigger();
        else button(w,action)->click();
        timer.stop();return elapsed.elapsed()>5000?-1:seen;
    }
private slots:
    // Отсутствие MPI должно приводить к сообщению об ошибке без скрытого запуска другой реализации.
    void missingMpiDoesNotRunSerial(){
        const auto oldPath=qgetenv("PATH");
        const auto oldProgramFiles=qgetenv("ProgramFiles");
        QTemporaryDir empty;
        qputenv("PATH",empty.path().toUtf8());
        qputenv("ProgramFiles",empty.path().toUtf8());
        Window window;
        window.findChild<QAction*>("nirTemplate")->trigger();
        button(window,"Расчеты")->click();
        button(window,"Запустить расчет")->click();
        qputenv("PATH",oldPath);
        qputenv("ProgramFiles",oldProgramFiles);
        QVERIFY(window.findChild<QLabel*>("runStatus")->text().contains("MPI недоступна"));
        QCOMPARE(window.findChild<QTableWidget*>("jobsTable")->rowCount(),0);
    }
    void femWorkerCancellationIsConfirmedWithoutPublishingAField(){
        auto project=nir_project();SolverRequest request{project,project.modes[1].id,"fem-cancel","fem-cancel-revision",64,64,9000,1,9000};
        RunController controller;bool finished=false,ok=true,responsive=false;
        controller.done=[&](bool success,const QString&){ok=success;finished=true;};
        controller.start(request);QTimer::singleShot(0,&controller,[&]{responsive=true;controller.cancel();});
        QTRY_VERIFY_WITH_TIMEOUT(finished,10000);QVERIFY(responsive);QVERIFY(!ok);QCOMPARE(controller.state(),JobState::Cancelled);
        QVERIFY(!QFileInfo::exists(controller.resultPath()));
    }
    void controlledBatchAndExport(){
        Window window;window.show();window.resize(1366,730);
        window.findChild<QAction*>("controlledTemplate")->trigger();
        QVERIFY(!window.findChild<QDoubleSpinBox*>("initialAlpha")->isVisible());
        const auto dir=qEnvironmentVariable("LV_VIEW_SHOTS");
        if(!dir.isEmpty()){QTest::qWait(35);QVERIFY(window.grab().save(dir+"/controlled-template.png"));}
        button(window,"Расчеты")->click();
        window.findChild<QDoubleSpinBox*>("runDuration")->setValue(30);
        window.findChild<QComboBox*>("runMode")->setCurrentIndex(1);
        auto run=button(window,"Запустить расчет");
        run->click();
        auto list=window.findChild<QComboBox*>("resultRun");
        QTRY_VERIFY_WITH_TIMEOUT(run->isEnabled() && list->count()==1 && !window.comparison_->busy(),40000);
        QVERIFY(list->currentText().startsWith("B"));
        window.findChild<QPushButton*>("showValveResult")->click();
        auto view=window.findChild<QWidget*>("valveWindow");
        view->resize(880,748);
        auto slider=view->findChild<QSlider*>("valveTime");
        QCOMPARE(slider->maximum(),120);
        auto text=view->findChild<QLabel*>("wallReading");
        slider->setValue(120);
        QVERIFY(text->text().contains("1560"));
        auto style=view->findChild<QComboBox*>("valveView");
        style->setCurrentIndex(2);
        QVERIFY(view->findChild<QWidget*>("valve3D")->isVisible());
        if(!dir.isEmpty()){QTest::qWait(60);QVERIFY(view->grab().save(dir+"/controlled-B-1800.png"));}
        slider->setValue(12);
        QVERIFY(!view->findChild<QComboBox*>("valveScale"));
        if(!dir.isEmpty()){QTest::qWait(60);QVERIFY(view->grab().save(dir+"/controlled-B-180.png"));}
        QVERIFY(!view->findChild<QLabel*>("wallDelta")->property("alarm").toBool());
        QVERIFY(!view->findChild<QPushButton*>("valveEarly"));
        slider->setValue(0);
        view->findChild<QPushButton*>("valvePlay")->click();
        QTRY_VERIFY_WITH_TIMEOUT(slider->value()>0,2000);
        view->close();
        QTemporaryDir directory;
        auto csv=dynamic_cast<CsvPanel*>(window.findChild<QFrame*>("csvPanel"));
        auto path=directory.filePath("controlled.csv");
        csv->saveTo(path,CsvKind::Summary,csv->source());
        QTRY_VERIFY_WITH_TIMEOUT(!csv->busy(),10000);
        QFile file(path);QVERIFY(file.open(QIODevice::ReadOnly));
        auto bytes=file.readAll();
        QVERIFY(bytes.contains("alpha_w_m2_k") && bytes.contains("1560") && bytes.contains("controlled-wall-v1"));
        auto archive=dynamic_cast<ArchivePanel*>(window.findChild<QFrame*>("archivePanel"));
        auto snapshot=directory.filePath("controlled.lvsnapshot");archive->saveTo(snapshot,archive->source());
        QTRY_VERIFY_WITH_TIMEOUT(!archive->busy(),20000);
        auto saved=project_archive::open(snapshot);
        QVERIFY(controlled(decode(saved.at("project"))));
        if(!dir.isEmpty()){
            QVERIFY(QFile::copy(path,dir+"/controlled-summary.csv"));
            QVERIFY(QFile::copy(snapshot,dir+"/controlled.lvsnapshot"));
        }
    }
    void selectedModeFollowsNavigation(){
        Window w;
        w.findChild<QAction*>("controlledTemplate")->trigger();
        auto modes=w.findChild<QListWidget*>("modesList");
        auto run=w.findChild<QComboBox*>("runMode");
        button(w,"Режимы прогрева")->click();
        modes->setCurrentRow(1);
        button(w,"Перейти к расчетам")->click();
        QCOMPARE(run->currentData().toString(),QString::fromStdString(w.project_.modes[1].id));
        button(w,"Режимы прогрева")->click();
        modes->setCurrentRow(2);
        button(w,"Расчеты")->click();
        QCOMPARE(run->currentIndex(),2);
        const auto id=w.project_.modes[2].id;
        button(w,"Запустить расчет")->click();
        QTRY_VERIFY_WITH_TIMEOUT(!w.paired_ && !w.comparison_->busy(),15000);
        QCOMPARE(w.batch_->items().size(),size_t(1));
        QCOMPARE(w.batch_->items().front().request.mode_id,id);
        QCOMPARE(w.batch_->items().front().state,JobState::Completed);
        button(w,"Расчеты")->click();
        run->setCurrentIndex(0);
        button(w,"Режимы прогрева")->click();
        QCOMPARE(modes->currentRow(),0);
        button(w,"Дублировать")->click();
        button(w,"Расчеты")->click();
        QCOMPARE(run->currentData().toString(),QString::fromStdString(w.project_.modes.back().id));
    }
    // Проверяем весь путь от расчёта трёх режимов до исключения аварийного режима.
    void controlledBatchAndWarning(){
        Window window;window.resize(1366,730);window.show();
        auto load=window.findChild<QAction*>("controlledTemplate");
        QVERIFY(load);
        auto menu=window.findChild<QPushButton*>("openProject")->menu();
        QCOMPARE(menu->actions().size(),4);
        QVERIFY(menu->actions().last()->objectName()=="openFromFile");
        QVERIFY(!window.findChild<QPushButton*>("templates"));
        QVERIFY(!window.findChild<QPushButton*>("archiveFvm"));
        load->trigger();
        QCOMPARE(window.findChild<QDoubleSpinBox*>("initialAlpha")->value(),1560.);
        auto p=controlled_project();
        BoundaryEditor editor(p.modes[1],&window,true,true);
        auto preset=editor.findChild<QComboBox*>("steamPreset");
        QCOMPARE(preset->currentIndex(),3);
        QVERIFY(!(preset->model()->flags(preset->model()->index(0,0))&Qt::ItemIsEnabled));
        const auto dir=qEnvironmentVariable("LV_VIEW_SHOTS");
        if(!dir.isEmpty()){QTest::qWait(50);QVERIFY(window.grab().save(dir+"/template.png"));}
        button(window,"Расчеты")->click();
        auto run=button(window,"Запустить пакет");
        run->click();
        auto list=window.findChild<QComboBox*>("resultRun");
        QTRY_VERIFY_WITH_TIMEOUT(run->isEnabled() && list->count()==3,30000);
        auto pairs=window.findChild<QComboBox*>("comparisonMode");
        QTRY_COMPARE_WITH_TIMEOUT(pairs->count(),3,5000);
        QVERIFY(pairs->currentText().startsWith("A · Оптимальный"));
        QVERIFY(pairs->itemText(1).startsWith("B · Медленный"));
        QVERIFY(pairs->itemText(2).startsWith("C · Аварийный"));
        pairs->setCurrentIndex(2);
        QTRY_VERIFY_WITH_TIMEOUT(!window.comparison_->busy(),10000);
        const auto& active=window.comparison_->archiveProtocol();
        QCOMPARE(active.at("mpi").at("request").at("mode_id"),Json(window.project_.modes[2].id));
        QCOMPARE(active.at("sequential").at("request").at("mode_id"),Json(window.project_.modes[2].id));

        auto table=window.findChild<QTableWidget*>("modeRanking");
        QTRY_VERIFY_WITH_TIMEOUT(table->item(0,0) && table->item(0,0)->text()=="1",15000);
        QVERIFY(table->item(0,1)->text().startsWith("A"));
        QVERIFY(table->item(1,1)->text().startsWith("B"));
        QCOMPARE(table->item(2,2)->text(),QString("Исключен"));

        auto confirm=window.findChild<QPushButton*>("confirmEngineerMode");
        table->setCurrentCell(2,0);
        QVERIFY(!confirm->isEnabled());
        table->setCurrentCell(1,0);
        QVERIFY(confirm->isEnabled());
        QVERIFY(withDecision(*window.ranking_,[&](DecisionDialog* dialog,int& phase){
            if(phase++)return;
            dialog->findChild<QLineEdit*>("decisionEngineer")->setText("Тестовый инженер");
            auto margin=dialog->findChild<QLabel*>("wallMargin");
            QVERIFY(margin && margin->isVisible() && !margin->text().isEmpty());
            if(!dir.isEmpty())dialog->grab().save(dir+"/confirm.png");
            dialog->findChild<QPushButton*>("submitDecision")->click();
        }));
        QVERIFY(window.ranking_->property("decisionCurrent").toBool());
        auto journal=readJson(window.ranking_->property("decisionJournalPath").toString());
        validate_decision_journal(journal);
        auto record=journal.at("events").at(0).at("record");
        QCOMPARE(record.at("mode_id"),Json(window.project_.modes[1].id));
        auto& checks=record["ranking_snapshot"]["rows"][1]["constraints"]["checks"];
        QCOMPARE(checks.size(),size_t(4));
        QCOMPARE(checks[3]["quantity"],Json("wall_gap"));
        checks[3]["state"]="violated";
        QVERIFY_EXCEPTION_THROWN(validate_decision(record),invalid_argument);
        checks.erase(3);
        QVERIFY_EXCEPTION_THROWN(validate_decision(record),invalid_argument);
        if(!dir.isEmpty())window.ranking_->findChild<QLabel*>("engineerDecisionStatus")->grab().save(dir+"/confirmed.png");
        if(!dir.isEmpty()){
            auto scroll=window.findChild<QScrollArea*>("workspaceScroll");
            QTest::qWait(50);
            scroll->verticalScrollBar()->setValue(scroll->verticalScrollBar()->maximum());
            QTest::qWait(60);
            QVERIFY(window.grab().save(dir+"/results-filled.png"));
            scroll->verticalScrollBar()->setValue(0);
        }
        table->setCurrentCell(0,0);
        auto serialText=window.findChild<QPlainTextEdit*>("rankingModeDetails");
        auto mpiText=window.findChild<QPlainTextEdit*>("rankingMpiDetails");
        QVERIFY(serialText && mpiText);
        button(window,"Параметры выбранного режима")->click();
        for(int row:{1,2,0}){
            table->setCurrentCell(row,0);
            QCoreApplication::processEvents();
            const auto& left=window.batch_->items().at(row);
            const auto& right=window.parallel_->items().at(row);
            QVERIFY(serialText->toPlainText().contains(QString::fromStdString(left.request.run_id)));
            QVERIFY(mpiText->toPlainText().contains(QString::fromStdString(right.request.run_id)));
            QVERIFY(!mpiText->toPlainText().contains(QString::fromStdString(left.request.run_id)));
            QVERIFY(serialText->toPlainText().contains(QString::number(left.compute_s,'g',5)));
            QVERIFY(mpiText->toPlainText().contains(QString::number(right.compute_s,'g',5)));
            if(row==1 && !dir.isEmpty())QVERIFY(window.findChild<QWidget*>("modeParameters")->grab().save(dir+"/pair.png"));
        }
        button(window,"Параметры выбранного режима")->click();
        QCOMPARE(list->currentIndex(),0);
        auto toggle=window.findChild<QPushButton*>("toggleMetrics");
        auto info=window.findChild<QLabel*>("thermalMetrics");
        QVERIFY(!info->isVisible());toggle->click();QVERIFY(info->isVisible());toggle->click();QVERIFY(!info->isVisible());
        if(!dir.isEmpty()){QVERIFY(table->grab().save(dir+"/ranking.png"));QVERIFY(window.grab().save(dir+"/winner.png"));}
        list->setCurrentIndex(2);
        window.findChild<QPushButton*>("showValveResult")->click();
        auto view=window.findChild<QWidget*>("valveWindow");
        view->resize(840,715);
        auto text=view->findChild<QLabel*>("wallReading");
        auto slider=view->findChild<QSlider*>("valveTime");
        QVERIFY(!view->findChild<QPushButton*>("wallPeak"));
        auto history=view->findChild<QLabel*>("wallHistory");
        QVERIFY(history && history->isVisible());
        slider->setValue(10);
        QVERIFY(view->findChild<QLabel*>("wallDelta")->text().contains("АВАРИЙНЫЙ"));
        QCOMPARE(slider->value(),10);
        QVERIFY(text->text().contains("Нарушение ΔT"));
        QVERIFY(text->text().contains("Нарушение скорости"));
        if(!dir.isEmpty()){
            QTest::qWait(60);QVERIFY(view->grab().save(dir+"/C.png"));
        }
        auto display=view->findChild<QComboBox*>("valveView");
        display->setCurrentIndex(1);
        auto section=view->findChild<QWidget*>("valveCanvas");
        auto redAt=[&](int seconds){
            slider->setValue(seconds/15);
            QCoreApplication::processEvents();
            const auto pixels=section->grab().toImage();
            if(!dir.isEmpty())view->grab().save(dir+QString("/wall-%1.png").arg(seconds));
            int red=0;
            for(int y=0;y<pixels.height();++y)for(int x=0;x<pixels.width();++x){
                auto c=pixels.pixelColor(x,y);
                if(c.red()>160 && c.green()<70 && c.blue()<95)++red;
            }
            return red;
        };
        const int start=redAt(30),maximum=redAt(150),late=redAt(900);
        QVERIFY(start==0 && maximum>start && late>0 && late<maximum);
        QCOMPARE(redAt(1200),0);
        display->setCurrentIndex(0);
        view->resize(840,448);
        QCoreApplication::processEvents();
        QCOMPARE(view->size(),QSize(840,448));
        auto scroll=view->findChild<QScrollArea*>();
        QVERIFY(scroll);
        scroll->ensureWidgetVisible(slider);
        QCoreApplication::processEvents();
        QVERIFY(scroll->viewport()->rect().contains(slider->mapTo(scroll->viewport(),slider->rect().center())));
        view->resize(840,715);
        slider->setValue(slider->maximum());
        QVERIFY(text->text().contains("к этому кадру") && !text->text().endsWith("≈ 0 с"));
        slider->setValue(0);
        QVERIFY(text->text().endsWith("≈ 0 с"));
        QVERIFY(!text->text().contains("Нарушение"));
        QVERIFY(history->isVisible());
        list->setCurrentIndex(1);
        QVERIFY(history->isHidden());
        QVERIFY(!view->findChild<QPushButton*>("wallPeak"));
        slider->setValue(75);
        QVERIFY(!text->text().contains("Нарушение"));
        QVERIFY(text->text().contains("За минуту"));
        if(!dir.isEmpty()){
            QTest::qWait(60);QVERIFY(view->grab().save(dir+"/B.png"));
            view->findChild<QComboBox*>("valveView")->setCurrentIndex(1);
            QTest::qWait(60);QVERIFY(view->grab().save(dir+"/B-local.png"));
            slider->setValue(10);
            QTest::qWait(60);QVERIFY(view->grab().save(dir+"/B-150.png"));
        }
        list->setCurrentIndex(2);
        QVERIFY(list->currentText().contains("Аварийный"));
        display->setCurrentIndex(2);
        slider->setValue(8);
        QCoreApplication::processEvents();
        QVERIFY(text->property("speedAlarm").toBool());
        QVERIFY(view->findChild<QLabel*>("wallDelta")->property("alarm").toBool());
        QVERIFY(!view->findChild<QPushButton*>("wallPeak"));
        if(!dir.isEmpty())QVERIFY(view->grab().save(dir+"/C120.png"));
        slider->setValue(0);
        QVERIFY(!text->property("speedAlarm").toBool());
        QVERIFY(!view->findChild<QLabel*>("wallDelta")->property("alarm").toBool());
        view->close();
    }
    void steamTemplatesPreserveSource(){
        auto project=nir_project();
        for(const auto& mode:project.modes){
            BoundaryEditor dialog(mode,nullptr,true);
            auto source=dialog.findChild<QLineEdit*>("boundary.inner_wall.source");
            QVERIFY(source->text().contains("НИР"));
            dialog.findChild<QPushButton*>("saveBoundaries")->click();
            QCOMPARE(dialog.result(),int(QDialog::Accepted));
            QVERIFY(dialog.boundaries().empty());
        }
        auto mode=project.modes.front();
        for(int i:{1,2}){
            BoundaryEditor dialog(mode,nullptr,true);
            dialog.show();
            auto presets=dialog.findChild<QComboBox*>("steamPreset");
            auto source=dialog.findChild<QLineEdit*>("boundary.inner_wall.source");
            QVERIFY(!source->isVisible());
            presets->setCurrentIndex(i);
            dialog.findChild<QPushButton*>("boundary.inner_wall.advanced")->click();
            QVERIFY(source->isVisible() && source->isEnabled());
            QVERIFY(source->text().contains("Учебный пример"));
            dialog.findChild<QPushButton*>("saveBoundaries")->click();
            QCOMPARE(dialog.result(),int(QDialog::Accepted));
            auto b=dialog.boundaries().front();
            QCOMPARE(b.points.size(),size_t(i==1?2:4));
            QCOMPARE(b.transfer.value(),600.);
            if(i==2)QCOMPARE(profile_temperature(b,4200),300.);
            else QVERIFY(profile_temperature(b,4200)<300);
            mode.boundaries=dialog.boundaries();
        }
        Window owner;
        BoundaryEditor dialog(mode,&owner,true);
        dialog.resize(870,760);dialog.show();
        auto source=dialog.findChild<QLineEdit*>("boundary.inner_wall.source");
        QVERIFY(source->text().contains("выдержка"));
        auto presets=dialog.findChild<QComboBox*>("steamPreset");
        presets->setCurrentIndex(2);
        dialog.findChild<QPushButton*>("boundary.inner_wall.advanced")->click();
        const auto dir=qEnvironmentVariable("LV_VIEW_SHOTS");
        if(!dir.isEmpty()){QTest::qWait(50);QVERIFY(dialog.grab().save(dir+"/profile.png"));}
        dialog.findChild<QTableWidget*>("boundary.inner_wall.points")->item(1,1)->setText("280");
        QCOMPARE(presets->currentIndex(),3);
        QCOMPARE(source->text(),QString("Задано пользователем"));
        source->setText("Измерения 1");
        dialog.findChild<QPushButton*>("saveBoundaries")->click();
        QCOMPARE(dialog.boundaries().front().source,string("Измерения 1"));
    }
    void templateLimitsAndSpeedAlert(){
        Window window;
        for(auto action:{"controlledTemplate","nirTemplate"}){
            Window w;
            w.findChild<QAction*>(action)->trigger();
            for(auto key:{"target_c","max_duration_min","max_c","max_delta_c","max_rate_c_min","limits.source"})
                QVERIFY(!w.findChild<QLineEdit*>(key)->text().isEmpty());
            QVERIFY(validate_evaluation(w.project_.evaluation,w.project_.settings,true).empty());
        }
        auto p=nir_project();
        SolverRequest q{p,p.modes[0].id,"rate-test","revision",16,24,500,10,10};
        auto data=encode_result(q,solve_sequential(q));
        ThermalResultView result;
        result.setResult(data,"A",false,{},&q.project,&q);
        result.openValve();
        auto view=result.valve();
        view->resize(1024,760);
        view->slider()->setValue(44);
        QCoreApplication::processEvents();
        auto rate=view->findChild<QLabel*>("wallReading");
        QVERIFY(rate->property("speedAlarm").toBool());
        QVERIFY(!view->findChild<QLabel*>("wallDelta")->property("alarm").toBool());
        QVERIFY(rate->text().contains("3.895"));
        auto scene=view->findChild<QWidget*>("valve3D");
        auto countRed=[&]{
            auto image=scene->grab().toImage();
            int n=0;
            for(int y=0;y<image.height();++y)for(int x=0;x<image.width();++x){
                auto c=image.pixelColor(x,y);
                if(c.red()>160 && c.green()<70 && c.blue()<95)++n;
            }
            return n;
        };
        QCOMPARE(countRed(),0);
        if(auto dir=qEnvironmentVariable("LV_VIEW_SHOTS");!dir.isEmpty())QVERIFY(view->grab().save(dir+"/speed440.png"));
        view->slider()->setValue(0);
        QCOMPARE(countRed(),0);
        QVERIFY(!view->findChild<QPushButton*>("ratePeak"));
        q.mode_id=p.modes[2].id;
        q.duration_s=9000;
        auto c=encode_result(q,solve_sequential(q));
        result.setResult(c,"C",false,{},&q.project,&q);
        view->slider()->setValue(34);
        QCoreApplication::processEvents();
        QVERIFY(rate->text().contains("4.560") && rate->text().contains("3.554"));
        QVERIFY(view->findChild<QLabel*>("wallDelta")->text().contains("10.25"));
        QCOMPARE(countRed(),0);
        QVERIFY(!view->findChild<QPushButton*>("wallPeak"));
        if(auto dir=qEnvironmentVariable("LV_VIEW_SHOTS");!dir.isEmpty())QVERIFY(view->grab().save(dir+"/C340.png"));
    }
    void valveHeatAndLimit(){
        QCOMPARE(wallLimit(90),50.);
        QCOMPARE(wallLimit(400),30.);
        QCOMPARE(wallLimit(425),25.);
        QCOMPARE(wallLimit(450),20.);
        QCOMPARE(wallLimit(480),14.);
        QVERIFY(!wallExceeded(494,480));
        QVERIFY(wallExceeded(494.01,480));
        QVERIFY(!wallExceeded(400,480));
        QVERIFY(!wallExceeded(560,550));
        auto project=nir_project();
        SolverRequest q{project,project.modes[0].id,"heat-test","revision",16,24,240,10,10};
        ui::fonts();
        ThermalResultView result;
        result.setStyleSheet(ui::style());
        auto load=[&]{
            auto data=encode_result(q,solve_sequential(q));
            result.setResult(data,"A",false,{},&q.project,&q);
            result.openValve();QCoreApplication::processEvents();
        };
        load();
        auto view=result.valve();
        auto slider=view->slider();
        auto delta=view->findChild<QLabel*>("wallDelta");
        auto probe=view->findChild<QLabel*>("valveProbe");
        const auto dir=qEnvironmentVariable("LV_VIEW_SHOTS");
        auto shot=[&](QString name){
            QCoreApplication::processEvents();
            if(!dir.isEmpty())QVERIFY(view->grab().save(dir+"/"+name+".png"));
        };
        slider->setValue(0);
        QCOMPARE(slider->value(),0);
        shot("start");
        slider->setValue(4);
        QVERIFY(delta->text().contains("24.17"));
        QVERIFY(!delta->property("alarm").toBool());
        QVERIFY(probe->text().contains("119.0") && probe->text().contains("94.9"));
        shot("40s");
        slider->setValue(18);shot("180s");
        slider->setValue(19);
        QVERIFY(!view->findChild<QPushButton*>("valveEarly"));
        q.project.initial_c=25;
        load();slider->setValue(4);
        QVERIFY(delta->property("alarm").toBool());
        shot("excess");
        auto redPixels=[&]{
            const auto image=view->findChild<QWidget*>("valve3D")->grab().toImage();
            int red=0;
            for(int y=0;y<image.height();++y)for(int x=0;x<image.width();++x){
                auto c=image.pixelColor(x,y);
                if(c.red()>140 && c.green()<90 && c.blue()<100)++red;
            }
            return red;
        };
        QVERIFY(redPixels()>0);
        auto sparse=encode_result(q,solve_sequential(q));
        sparse["frames"]=Json::array({sparse["frames"][0]});
        view->configure(&q,&sparse);
        QVERIFY(view->findChild<QLabel*>("wallHistory")->text().contains("Между сохраненными кадрами"));
        load();
        slider->setValue(0);
        QVERIFY(!delta->property("alarm").toBool());
        QCOMPARE(redPixels(),0);
        auto& mode=q.project.modes[0];
        mode.boundaries=new_boundaries();
        for(auto& b:mode.boundaries){b.source="test";b.type="insulated";}
        auto& steam=mode.boundaries[0];
        steam.type="convection";steam.transfer=mode.transfer;
        steam.interpolation="linear";steam.jumps="reject";steam.after_last="hold";
        steam.points={{0.,25.},{240.,145.}};
        load();slider->setValue(4);
        QVERIFY(probe->text().contains("45.0"));
        QVERIFY(!delta->property("alarm").toBool());
    }
    // Проверяем два источника кадров, текущий расчёт и воспроизведение сохранённых полей.
    void valvePlaybackAndLivePreview(){
        Window window;window.show();
        window.findChild<QAction*>("nirTemplate")->trigger();
        window.findChild<QComboBox*>("femProfile")->setCurrentIndex(1);
        button(window,"Расчеты")->click();
        window.findChild<QSpinBox*>("radialCells")->setValue(16);
        window.findChild<QSpinBox*>("axialCells")->setValue(24);
        window.findChild<QDoubleSpinBox*>("runDuration")->setValue(150);
        window.findChild<QDoubleSpinBox*>("maximumStep")->setValue(5);
        window.findChild<QDoubleSpinBox*>("outputInterval")->setValue(60);
        window.findChild<QComboBox*>("processCount")->setCurrentText("2");
        window.findChild<QPushButton*>("showValveLive")->click();
        auto view=window.findChild<QWidget*>("valveWindow");
        QVERIFY(view->isVisible() && view->isWindow());
        auto play=view->findChild<QPushButton*>("valvePlay");
        auto slider=view->findChild<QSlider*>("valveTime");
        auto mode=view->findChild<QComboBox*>("valveView");
        auto mainTime=window.findChild<QSlider*>("resultTime");
        auto surface=view->findChild<QWidget*>("valveCanvas");
        const auto dir=qEnvironmentVariable("LV_VIEW_SHOTS");
        QCOMPARE(mode->currentText(),QString("3D-модель клапана"));
        auto scene=view->findChild<QWidget*>("valve3D");
        auto cut=view->findChild<QPushButton*>("valveCut");
        QVERIFY(scene && scene->isVisible() && cut && cut->isChecked());
        for(int mpi:{0,1}){
#ifndef LOCKINGVALVE_TEST_MPI_GUI
            if(mpi)break;
#endif
            window.findChild<QComboBox*>("runMode")->setCurrentIndex(mpi);
        button(window,"Запустить расчет")->click();
            QVERIFY(!play->isEnabled());
            QTRY_VERIFY_WITH_TIMEOUT(surface->property("liveTime").toDouble()>0 || play->isEnabled(),30000);
            if(!play->isEnabled()){
                qInfo()<<"Live FEM time"<<surface->property("liveTime")<<"MPI"<<mpi;
                if(!dir.isEmpty())QVERIFY(view->grab().save(dir+(mpi?"/live-mpi.png":"/live.png")));
            }
            QTRY_VERIFY_WITH_TIMEOUT(play->isEnabled(),30000);
            QCOMPARE(slider->maximum(),150);
            QCOMPARE(slider->value(),mainTime->value());
            QVERIFY(view->findChild<QLabel*>("valveStatus")->text().startsWith(mpi?"B":"A"));
            slider->setValue(0);
            QCOMPARE(mainTime->value(),0);
            auto cold=surface->grab().toImage();
            mainTime->setValue(80);
            QCOMPARE(slider->value(),80);
            QVERIFY(cold!=surface->grab().toImage());
            auto section=scene->grab().toImage();
            cut->click();
            QVERIFY(scene->grab().toImage()!=section);
            QTest::mousePress(scene,Qt::LeftButton,{},QPoint(50,60));
            QTest::mouseMove(scene,QPoint(125,75));
            QTest::mouseRelease(scene,Qt::LeftButton,{},QPoint(125,75));
            auto rotated=scene->grab().toImage();
            view->findChild<QPushButton*>("valveReset")->click();
            QVERIFY(scene->grab().toImage()!=rotated);
            cut->click();
            QCOMPARE(scene->grab().toImage(),section);
            for(int i:{0,1,2}){
                mode->setCurrentIndex(i);
                QCOMPARE(scene->isVisible(),i==2);
                QCOMPARE(mainTime->value(),80);
            }
            if(!dir.isEmpty()&&!mpi){
                mainTime->setValue(30);
                QCoreApplication::processEvents();
                QVERIFY(view->grab().save(dir+"/valve3d-cut.png"));
                cut->click();
                QVERIFY(view->grab().save(dir+"/valve3d.png"));
                cut->click();
                mode->setCurrentIndex(0);
                QCoreApplication::processEvents();
                QVERIFY(view->grab().save(dir+"/valve.png"));
                mode->setCurrentIndex(1);
                QVERIFY(view->grab().save(dir+"/section.png"));
                mode->setCurrentIndex(2);
            }
            slider->setValue(150);play->click();
            QTRY_VERIFY_WITH_TIMEOUT(slider->value()>0 && slider->value()<150,2000);
            play->click();auto paused=slider->value();QTest::qWait(200);QCOMPARE(slider->value(),paused);
            view->close();
            window.findChild<QPushButton*>("showValveResult")->click();
            QCOMPARE(slider->value(),mainTime->value());
            button(window,"Расчеты")->click();
        }
    }
    void femBatchRequiresEngineeringLimits(){
        Window window;
        window.findChild<QAction*>("nirTemplate")->trigger();
        button(window,"Расчеты")->click();
        window.findChild<QSpinBox*>("radialCells")->setValue(4);
        window.findChild<QSpinBox*>("axialCells")->setValue(6);
        window.findChild<QDoubleSpinBox*>("runDuration")->setValue(150);
        window.findChild<QDoubleSpinBox*>("maximumStep")->setValue(10);
        window.findChild<QComboBox*>("processCount")->setCurrentText("2");
        QVERIFY(!window.findChild<QComboBox*>("batchImplementation"));
        auto csv=dynamic_cast<CsvPanel*>(window.findChild<QFrame*>("csvPanel"));
        auto ranking=dynamic_cast<RankingPanel*>(window.findChild<QFrame*>("rankingPanel"));
        auto run=button(window,"Запустить пакет");
        vector<double> reference;
        for(int method=0;method<2;++method){
#ifndef LOCKINGVALVE_TEST_MPI_GUI
            if(method==1)break;
#endif
        if(method==0){
                run->click();
                QVERIFY(window.batch_->running() && window.parallel_->running());
            }

            QTRY_VERIFY_WITH_TIMEOUT(run->isEnabled(),30000);
        auto source=csv->source();
            if(method)source.items=window.parallel_->items();
            QVERIFY(source.context.batch_complete);
            QCOMPARE(source.items.size(),size_t(3));
            vector<double> center;
            for(const auto& item:source.items){
                auto result=readJson(item.resultPath);
                QCOMPARE(result.at("solver_version"),Json(method?"mpi-fem-2":"sequential-fem-2"));
                center.push_back(result.at("nir_summary").at("center_C").get<double>());
            }
            QVERIFY(center[0]>center[1] && center[1]>center[2]);
            if(!method)reference=center;
            else for(size_t i=0;i<3;++i)QVERIFY(abs(reference[i]-center[i])<1e-8);
            window.findChild<QComboBox*>("rankingPolicy")->setCurrentIndex(1);
            window.findChild<QPushButton*>("rankModes")->click();
            QTRY_VERIFY_WITH_TIMEOUT(!ranking->busy(),10000);
            QCOMPARE(ranking->property("state").toString(),QString("no_candidates"));
            QVERIFY(!window.findChild<QPushButton*>("confirmEngineerMode")->isEnabled());
            button(window,"Расчеты")->click();
        }
    }
    void femMainWorkflowComparesSavesAndExportsPhysicalNodes(){
#ifndef LOCKINGVALVE_TEST_MPI_GUI
        QSKIP("MPI worker not built");
#endif
        QTemporaryDir directory;Window window;
        window.findChild<QAction*>("nirTemplate")->trigger();
        window.findChild<QComboBox*>("femProfile")->setCurrentIndex(1);
        button(window,"Расчеты")->click();
        window.findChild<QSpinBox*>("radialCells")->setValue(3);
        window.findChild<QSpinBox*>("axialCells")->setValue(7);
        window.findChild<QDoubleSpinBox*>("runDuration")->setValue(150);
        window.findChild<QDoubleSpinBox*>("maximumStep")->setValue(10);
        window.findChild<QDoubleSpinBox*>("outputInterval")->setValue(60);
        window.findChild<QComboBox*>("processCount")->setCurrentText("4");
        window.findChild<QPushButton*>("runComparison")->click();
        auto comparison=window.findChild<QFrame*>("comparisonPanel");
        QTRY_VERIFY_WITH_TIMEOUT(!comparison->property("protocolPath").toString().isEmpty(),15000);
        auto protocol=readJson(comparison->property("protocolPath").toString());
        QCOMPARE(protocol.at("model"),Json(fem_model));
        QVERIFY(protocol.at("metric").at("value").get<double>()<1e-8);
        QVERIFY(protocol.at("sequential").at("wall_s").get<double>()>0);
        auto firstPath=comparison->property("protocolPath").toString();
        window.findChild<QComboBox*>("processCount")->setCurrentText("2");
        window.findChild<QPushButton*>("runComparison")->click();
        QTRY_VERIFY_WITH_TIMEOUT(!comparison->property("protocolPath").toString().isEmpty() &&
            comparison->property("protocolPath").toString()!=firstPath,15000);
        const auto second=readJson(comparison->property("protocolPath").toString());
        QCOMPARE(second.at("mpi").at("processes"),Json(2));
        QVERIFY(second.at("sequential").at("request").at("run_id")!=protocol.at("sequential").at("request").at("run_id"));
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
            QVERIFY(QDir().mkpath(review));const auto scale=window.devicePixelRatioF();
            window.resize(qRound(1366/scale),qRound(768/scale));window.show();
            window.findChild<QSlider*>("resultTime")->setValue(1);
            const char* pages[]={"Модель клапана","Режимы прогрева","Расчеты","Результаты","Сохранение и экспорт"};
            for(int i=0;i<5;++i){button(window,pages[i])->click();QCoreApplication::processEvents();QTest::qWait(20);qInfo()<<"Page"<<i+1<<"horizontal overflow"<<window.findChild<QScrollArea*>("workspaceScroll")->horizontalScrollBar()->maximum();QVERIFY(window.grab().save(review+QString("/fem-page-%1.png").arg(i+1)));}
            auto slider=window.findChild<QSlider*>("resultTime");
            slider->setValue(1);
            auto field=window.findChild<QWidget*>("temperatureField");QVERIFY(field->grab().save(review+"/fem-field.png"));
            for(auto name:{"temperatureCurves","nirGeometry","comparisonPanel"}){
                auto view=window.findChild<QWidget*>(name);
                QVERIFY(view && view->grab().save(review+"/"+name+".png"));
            }
            auto scaling=window.findChild<QWidget*>("scalingChart");QVERIFY(scaling->grab().save(review+"/fem-scaling.png"));
            QVERIFY(QFile::copy(snapshot,review+"/fem-workflow.lvsnapshot"));QVERIFY(QFile::copy(path,review+"/fem-field.csv"));
        }
    }
    // На малых экранах проверяем доступность кнопок и отсутствие горизонтального переполнения.
    void mainPagesRemainReachableInSmallWindows() {
        Window window;
        loadLegacy(window);
        const QString directory=qEnvironmentVariable("LOCKINGVALVE_REVIEW_DIRECTORY");
        if(!directory.isEmpty())QVERIFY(QDir().mkpath(directory));
        const char* pages[]={"Модель клапана","Режимы прогрева","Расчеты","Результаты","Сохранение и экспорт"};
        for(const auto size:{QSize(1366,720),QSize(1092,560),QSize(910,480)}) {
            window.resize(size);window.show();QTest::qWait(30);
            QCOMPARE(window.size(),size);
            for(int i=0;i<5;++i) {
                auto navigation=button(window,pages[i]);
                QVERIFY(navigation->isVisible());
                QVERIFY(window.rect().contains(QRect(navigation->mapTo(&window,QPoint()),navigation->size())));
                navigation->click();QCoreApplication::processEvents();
                QCOMPARE(window.pages_->currentIndex(),i);
                auto scroll=window.findChild<QScrollArea*>("workspaceScroll");QVERIFY(scroll);
                QVERIFY(scroll->viewport()->width()>300);
                if(i>=2){
                    auto stack=window.pages_;
                    QCOMPARE(stack->minimumSizeHint().height(),stack->currentWidget()->minimumSizeHint().height());
                    QWidget* last=window.findChild<QWidget*>(i==2?"toResults":i==3?"toExport":"csvPanel");
                    QVERIFY(last);
                    scroll->verticalScrollBar()->setValue(scroll->verticalScrollBar()->maximum());
                    if(i==4){
                        auto csv=window.findChild<QPushButton*>("exportPointsCsv");
                        QVERIFY(scroll->viewport()->rect().contains(csv->mapTo(scroll->viewport(),csv->rect().center())));
                    }
                    const int bottom=last->mapTo(scroll->viewport(),last->rect().bottomLeft()).y();
                    QVERIFY2(bottom>=scroll->viewport()->height()-65 || scroll->verticalScrollBar()->maximum()==0,
                        qPrintable(QString("page %1 bottom %2 viewport %3").arg(i).arg(bottom).arg(scroll->viewport()->height())));
                }
                if(!directory.isEmpty())QVERIFY(window.grab().save(directory+QString("/page-%1-%2x%3.png").arg(i+1).arg(size.width()).arg(size.height())));
            }
        }
    }
    void csvExportsActualBatchThroughCompositionAndFileDialogs(){
        QTemporaryDir dir;Window window;loadLegacy(window);button(window,"Расчеты")->click();button(window,"Условия учебного примера")->click();window.findChild<QSpinBox*>("radialCells")->setValue(3);window.findChild<QSpinBox*>("axialCells")->setValue(4);window.findChild<QDoubleSpinBox*>("runDuration")->setValue(.1);button(window,"Запустить пакет")->click();QTRY_VERIFY_WITH_TIMEOUT(window.findChild<QPushButton*>("rankModes")->isEnabled(),10000);
        auto panel=dynamic_cast<CsvPanel*>(window.findChild<QFrame*>("csvPanel"));QVERIFY(panel);auto summary=dir.filePath("summary.csv");QCOMPARE(csvDialogs(window,"Скачать сводку CSV",summary,true,true),1);QVERIFY(!QFile::exists(summary));QVERIFY(!panel->busy());
        QCOMPARE(csvDialogs(window,"Скачать сводку CSV",summary,true),2);QTRY_VERIFY_WITH_TIMEOUT(!panel->busy(),10000);QCOMPARE(panel->property("csvSavedPath").toString(),summary);QCOMPARE(panel->property("csvRows").toULongLong(),qulonglong(9));
        auto field=dir.filePath("field.csv");QCOMPARE(csvDialogs(window,"Скачать температурные ряды CSV",field,false),2);QTRY_VERIFY_WITH_TIMEOUT(!panel->busy(),10000);QCOMPARE(panel->property("csvRows").toULongLong(),qulonglong(24));
        auto frozen=panel->source();window.findChild<QLineEdit*>("initial_temperature_c")->setText("bad current input");auto points=dir.filePath("points.csv");QCOMPARE(csvDialogs(window,"Скачать контрольные точки CSV",points,true),2);QTRY_VERIFY_WITH_TIMEOUT(!panel->busy(),10000);QCOMPARE(panel->property("csvRows").toULongLong(),qulonglong(18));QCOMPARE(window.findChild<QLineEdit*>("initial_temperature_c")->text(),QString("bad current input"));
        auto before=project_archive::read(points,1000000);panel->saveTo(dir.filePath("missing/fail.csv"),CsvKind::Field,frozen);QTRY_VERIFY_WITH_TIMEOUT(!panel->busy(),10000);QCOMPARE(panel->property("csvSavedPath").toString(),points);QCOMPARE(project_archive::read(points,1000000),before);QVERIFY(panel->findChild<QLabel*>("csvStatus")->text().contains(QString::fromUtf8("не сохранен")));
    }
    void archiveSavesRealWindowBatchAndOpensWithoutReplacingCurrentInputs(){
        QTemporaryDir directory;auto path=directory.filePath("real-window.lvsnapshot");Window w;loadLegacy(w);button(w,"Расчеты")->click();button(w,"Условия учебного примера")->click();
        w.findChild<QDoubleSpinBox*>("runDuration")->setValue(.1);w.findChild<QSpinBox*>("radialCells")->setValue(3);w.findChild<QSpinBox*>("axialCells")->setValue(4);
        button(w,"Запустить пакет")->click();QTRY_VERIFY_WITH_TIMEOUT(w.findChild<QPushButton*>("rankModes")->isEnabled(),10000);
        auto panel=dynamic_cast<ArchivePanel*>(w.findChild<QFrame*>("archivePanel"));QVERIFY(panel);QTRY_VERIFY_WITH_TIMEOUT(!w.comparison_->busy(),10000);QCOMPARE(dialogs(w,"Сохранить проект с результатами",path),1);QTRY_VERIFY_WITH_TIMEOUT(!panel->busy(),10000);
        QCOMPARE(panel->property("archiveSavedPath").toString(),path);auto archive=project_archive::open(path);QCOMPARE(archive.at("runs").size(),size_t(6));QCOMPARE(archive.at("numerical").at("radial_cells"),Json(3));
        for(const auto& run:archive.at("runs")){auto q=decode_request(run.at("request"));QCOMPARE(q.nr,size_t(3));QCOMPARE(q.nz,size_t(4));QCOMPARE(q.duration_s,6.);QCOMPARE(run.at("state"),Json("completed"));}
        w.findChild<QLineEdit*>("initial_temperature_c")->setText("31");bool seen=false,readonly=false;QTimer timer;connect(&timer,&QTimer::timeout,[&]{auto viewer=dynamic_cast<ArchiveViewer*>(QApplication::activeModalWidget());if(!viewer||seen)return;seen=true;readonly=!viewer->findChild<QPushButton*>("editPoints")&&viewer->findChild<QComboBox*>("archiveRun")->count()==6;viewer->accept();});timer.start(5);
        auto renamed=directory.filePath("archive.json");
        QVERIFY(QFile::copy(path,renamed));
        QCOMPARE(dialogs(w,"Открыть",renamed),1);
        QTRY_VERIFY_WITH_TIMEOUT(seen,10000);timer.stop();QVERIFY(readonly);QCOMPARE(w.findChild<QLineEdit*>("initial_temperature_c")->text(),QString("31"));QVERIFY(!w.findChild<QFrame*>("rankingPanel")->property("decisionCurrent").toBool());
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
        Window running;auto livePanel=dynamic_cast<ArchivePanel*>(running.findChild<QFrame*>("archivePanel"));loadLegacy(running);button(running,"Расчеты")->click();button(running,"Условия учебного примера")->click();running.findChild<QDoubleSpinBox*>("runDuration")->setValue(.1);
        button(running,"Запустить пакет")->click();QVERIFY2(!button(running,"Запустить пакет")->isEnabled(),qPrintable(running.findChild<QLabel*>("runStatus")->text()));QVERIFY_THROWS_EXCEPTION(runtime_error,livePanel->source());button(running,"Отменить расчет")->click();QTRY_VERIFY_WITH_TIMEOUT(running.findChild<QPushButton*>("rankModes")->isEnabled(),10000);
    }
    void archiveHistoryViewerKeepsInvalidationBoundToTheOriginalRun(){
        QTemporaryDir directory;auto inputs=ranking_fixture::inputs();auto items=rankingItems(directory,inputs);RankingPanel ranking;ranking.setBatch(items,false,"history-batch");ranking.findChild<QComboBox*>("rankingPolicy")->setCurrentIndex(1);ranking.findChild<QPushButton*>("rankModes")->click();QTRY_VERIFY_WITH_TIMEOUT(!ranking.busy(),10000);
        QVERIFY(withDecision(ranking,[](DecisionDialog* dialog,int& phase){if(phase++)return;dialog->findChild<QLineEdit*>("decisionEngineer")->setText("Archive history test");dialog->findChild<QPushButton*>("submitDecision")->click();}));ranking.markPrevious();
        project_archive::Source source;source.project=inputs[0].request.project;source.numerical=project_archive::numerical(2,2,180,1,60,4);source.batch={{"batch_id","history-batch"},{"state","completed"},{"run_ids",Json::array()}};for(const auto& item:items)source.batch["run_ids"].push_back(item.request.run_id);source.items=items;source.decisions=ranking.archiveDecisions();
        auto archive=project_archive::capture(source);for(size_t i=0;i<items.size();++i)QCOMPARE(archive["runs"][i]["request"]["run_id"],Json(items[i].request.run_id));ArchiveViewer viewer(archive);auto table=viewer.findChild<QTableWidget*>("archiveDecisions");QCOMPARE(table->rowCount(),2);QCOMPARE(table->item(0,0)->text(),QString("Archive history test"));QCOMPARE(table->item(0,2)->text(),QString::fromStdString(inputs[2].request.run_id));QCOMPARE(table->item(1,2)->text(),QString::fromStdString(inputs[2].request.run_id));QVERIFY(!viewer.findChild<QPushButton*>("confirmEngineerMode"));
    }
    // Отмена диалога и пустое имя не должны создавать запись в журнале.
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
        QVERIFY(!panel.findChild<QLabel*>("rankingStatus")->text().contains(QString::fromUtf8("Режим инженером не подтвержден")));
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
        // Каталог на месте целевого файла гарантирует ошибку записи без изменения прав доступа.
        locked.close(); auto backup=directory.filePath("saved-original.json");QVERIFY(QFile::rename(path,backup));QVERIFY(QDir().mkdir(path));
        store.invalidate("Inputs changed","2026-11-29T12:35:00Z");QVERIFY(!store.current());QVERIFY(!store.error().isEmpty());QCOMPARE(readJson(backup),before);
        QCOMPARE(store.document()["events"][0]["record"],record);QCOMPARE(store.document()["events"][1]["kind"],Json("invalidated"));validate_decision_journal(store.document());
    }
    void rankingFiltersOrdersExportsAndOpensTheCorrectCheck(){
        QTemporaryDir directory;auto inputs=ranking_fixture::inputs();auto items=rankingItems(directory,inputs);RankingPanel panel;panel.setBatch(items,false,"fixture-batch");auto apply=panel.findChild<QPushButton*>("rankModes");auto policy=panel.findChild<QComboBox*>("rankingPolicy");auto table=panel.findChild<QTableWidget*>("modeRanking");QCOMPARE(policy->currentIndex(),0);apply->click();QTRY_VERIFY_WITH_TIMEOUT(!panel.busy(),10000);QCOMPARE(panel.property("state").toString(),QString("policy_required"));QCOMPARE(table->rowCount(),4);QCOMPARE(table->item(0,0)->text(),QString::fromUtf8("–"));QCOMPARE(table->item(3,2)->text(),QString::fromUtf8("Исключен"));
        policy->setCurrentIndex(1);QVERIFY(panel.property("rankingPath").toString().isEmpty());apply->click();QTRY_VERIFY_WITH_TIMEOUT(!panel.busy(),10000);QCOMPARE(panel.property("state").toString(),QString("ranked"));QCOMPARE(table->item(0,1)->text(),QString::fromStdString(inputs[2].request.project.modes[2].name));QCOMPARE(table->item(0,0)->text(),QString("1"));QCOMPARE(table->item(0,3)->text(),QString("60"));QVERIFY(panel.findChild<QPlainTextEdit*>("rankingModeDetails")->toPlainText().contains(QString::fromUtf8("Внутренняя стенка")));QVERIFY(panel.findChild<QPlainTextEdit*>("rankingModeDetails")->toPlainText().contains(QString::fromUtf8("линейно")));QVERIFY(panel.findChild<QPlainTextEdit*>("rankingModeDetails")->toPlainText().contains("7800"));
        bool opened=false,correct=false;QTimer modal;connect(&modal,&QTimer::timeout,[&]{auto dialog=qobject_cast<QDialog*>(QApplication::activeModalWidget());if(!dialog||opened)return;auto check=dialog->findChild<QWidget*>("constraintPanel");if(!check)return;opened=true;correct=check->property("state").toString()=="passed"&&check->findChild<QLabel*>("constraintStatus")->text().contains(QString::fromStdString(inputs[2].request.run_id));dialog->accept();});modal.start(5);panel.findChild<QPushButton*>("openRankCheck")->click();modal.stop();QVERIFY(opened&&correct);
        QFile protocol(panel.property("rankingPath").toString());QVERIFY(protocol.open(QIODevice::ReadOnly));auto expected=Json::parse(protocol.readAll().toStdString());QCOMPARE(expected.at("batch_id"),Json("fixture-batch"));QVERIFY(expected.at("rows")[0]["result_sha256"].get<string>().size()==64);QCOMPARE(expected.at("rows")[0]["constraints"]["request"],encode_request(inputs[0].request));protocol.close();
        auto exported=directory.filePath("exported-ranking.json");bool picked=false;QTimer save;connect(&save,&QTimer::timeout,[&]{auto dialog=qobject_cast<QFileDialog*>(QApplication::activeModalWidget());if(!dialog)return;picked=true;enter_test_file_path(dialog,exported);QTimer::singleShot(20,dialog,[dialog]{QMetaObject::invokeMethod(dialog,"accept");});});save.start(5);panel.findChild<QPushButton*>("saveRanking")->click();save.stop();QVERIFY(picked);QFile file(exported);QVERIFY(file.open(QIODevice::ReadOnly));QCOMPARE(Json::parse(file.readAll().toStdString()),expected);
        auto mismatched=items;mismatched[0].request.nr=3;panel.setBatch(mismatched,false,"different-mesh");apply->click();QTRY_VERIFY_WITH_TIMEOUT(!panel.busy(),10000);QCOMPARE(panel.property("state").toString(),QString("incomparable"));QVERIFY(panel.findChild<QLabel*>("rankingStatus")->text().contains(QString::fromUtf8("сетка")));QCOMPARE(table->item(0,0)->text(),QString::fromUtf8("–"));
    }
    void rankingDiscardsAnOutcomeAfterInputsOrBatchChange(){
        QTemporaryDir directory;auto inputs=ranking_fixture::inputs();auto items=rankingItems(directory,inputs);RankingPanel panel;panel.setBatch(items,false,"old-batch");auto apply=panel.findChild<QPushButton*>("rankModes");panel.findChild<QComboBox*>("rankingPolicy")->setCurrentIndex(1);apply->click();QVERIFY(panel.busy());panel.markPrevious();QTRY_VERIFY_WITH_TIMEOUT(!panel.busy(),10000);QVERIFY(panel.property("rankingPath").toString().isEmpty());QVERIFY(!apply->isEnabled());QVERIFY(panel.findChild<QLabel*>("rankingStatus")->text().contains(QString::fromUtf8("Входы изменены")));
        panel.setBatch(items,false,"new-batch");QVERIFY(apply->isEnabled());apply->click();auto queued=items;for(auto& item:queued)item.state=JobState::Queued;panel.setBatch(queued,true,"running-batch");QTRY_VERIFY_WITH_TIMEOUT(!panel.busy(),10000);QVERIFY(panel.property("rankingPath").toString().isEmpty());QVERIFY(!apply->isEnabled());auto table=panel.findChild<QTableWidget*>("modeRanking");QCOMPARE(table->item(0,2)->text(),job_state_label(JobState::Queued));
        for(auto& item:queued){item.state=JobState::Failed;item.message="Synthetic failure";}panel.setBatch(queued,false,"running-batch");apply->click();QTRY_VERIFY_WITH_TIMEOUT(!panel.busy(),10000);QCOMPARE(panel.property("state").toString(),QString("no_candidates"));QCOMPARE(table->rowCount(),4);QVERIFY(panel.findChild<QLabel*>("rankingStatus")->text().contains(QString::fromUtf8("Рекомендация отсутствует")));
    }
    void rankingUsesRealBatchAndInvalidatesAfterEditingTheForm(){
        Window w;loadLegacy(w);button(w,"Расчеты")->click();button(w,"Условия учебного примера")->click();w.findChild<QDoubleSpinBox*>("runDuration")->setValue(.1);w.findChild<QSpinBox*>("radialCells")->setValue(3);w.findChild<QSpinBox*>("axialCells")->setValue(4);button(w,"Запустить пакет")->click();auto apply=w.findChild<QPushButton*>("rankModes");QVERIFY(!apply->isEnabled());QTRY_VERIFY_WITH_TIMEOUT(apply->isEnabled(),10000);button(w,"Результаты")->click();auto panel=w.findChild<QFrame*>("rankingPanel");w.findChild<QComboBox*>("rankingPolicy")->setCurrentIndex(1);apply->click();QTRY_VERIFY_WITH_TIMEOUT(!panel->property("rankingPath").toString().isEmpty(),10000);QCOMPARE(panel->property("state").toString(),QString("no_candidates"));QCOMPARE(w.findChild<QTableWidget*>("modeRanking")->rowCount(),3);w.findChild<QLineEdit*>("initial_temperature_c")->setText("30");QVERIFY(panel->property("rankingPath").toString().isEmpty());QVERIFY(!apply->isEnabled());
    }
    void constraintChecksShowExcessAndReplacePreviousScenario(){
        QTemporaryDir directory;auto path=directory.filePath("constraints.json");auto p=demo_project();apply_teaching_conditions(p);for(auto& c:p.evaluation.criteria){c.region="whole_model";c.interval="all";c.equality="allow";c.source="Synthetic limit source";}p.settings.max_c=100;p.settings.max_delta_c=100;p.settings.max_rate_c_min=5;SolverRequest q{p,p.modes[0].id,"constraint-ui","constraint-revision",2,2,180,1,60};auto result=encode_result(q,solve_sequential(q));result["frames"][1]["temperature_c"]={30.8,28,25,25};result["frames"][2]["temperature_c"]={34.4,29,25,25};result["frames"][3]["temperature_c"]={34.4,29,25,25};ConstraintPanel panel;panel.setResult(&q,result,path);auto table=panel.findChild<QTableWidget*>("constraintChecks");QCOMPARE(panel.property("state").toString(),QString("violated"));QCOMPARE(table->item(2,2)->text(),QString("5.800"));QCOMPARE(table->item(2,3)->text(),QString("5.000"));QCOMPARE(table->item(2,4)->text(),QString("0.800"));QCOMPARE(table->item(2,5)->text(),QString::fromUtf8("°C/мин"));QVERIFY(panel.findChild<QLabel*>("constraintDetails")->text().contains("Synthetic limit source"));QVERIFY(panel.findChild<QLabel*>("constraintStatus")->text().contains("constraint-ui"));
        auto close=q;close.project.settings.max_rate_c_min=table->item(2,2)->toolTip().toDouble()-1e-8;panel.setResult(&close,result);QCOMPARE(table->item(2,2)->text(),table->item(2,3)->text());QVERIFY(table->item(2,2)->toolTip().toDouble()>table->item(2,3)->toolTip().toDouble());QCOMPARE(table->item(2,1)->text(),QString::fromUtf8("Нарушен"));
        auto next=q;next.run_id="next-scenario";next.mode_id=p.modes[1].id;next.project.settings.max_rate_c_min=100;auto nextResult=result;nextResult["run_id"]=next.run_id;nextResult["mode_id"]=next.mode_id;panel.setResult(&next,nextResult,path);QCOMPARE(panel.property("state").toString(),QString("passed"));QCOMPARE(table->item(2,4)->text(),QString("0.000"));QVERIFY(!panel.findChild<QLabel*>("constraintStatus")->text().contains("constraint-ui"));QFile file(path);QVERIFY(file.open(QIODevice::ReadOnly));auto protocol=Json::parse(file.readAll().toStdString());QCOMPARE(protocol.at("run_id"),Json("next-scenario"));QCOMPARE(protocol.at("mode_id"),Json(next.mode_id));file.close();next.project.settings.max_rate_c_min.reset();panel.setResult(&next,nextResult,path);QCOMPARE(panel.property("state").toString(),QString("incomplete"));QCOMPARE(table->item(2,2)->text(),QString::fromUtf8("–"));QVERIFY(panel.findChild<QLabel*>("constraintStatus")->text().contains(QString::fromUtf8("не завершена")));panel.setResult(&next,Json());QVERIFY(!panel.property("allEvaluated").toBool());QCOMPARE(table->item(0,1)->text(),QString::fromUtf8("Не оценен"));
    }
    void windowConstraintReportKeepsTheCalculationSnapshot(){
        Window w;loadLegacy(w);button(w,"Расчеты")->click();button(w,"Условия учебного примера")->click();w.findChild<QDoubleSpinBox*>("runDuration")->setValue(.1);w.findChild<QSpinBox*>("radialCells")->setValue(3);w.findChild<QSpinBox*>("axialCells")->setValue(4);button(w,"Запустить расчет")->click();auto panel=w.findChild<QWidget*>("constraintPanel");QVERIFY(panel);QTRY_VERIFY_WITH_TIMEOUT(!panel->property("constraintsPath").toString().isEmpty(),10000);QFile file(panel->property("constraintsPath").toString());QVERIFY(file.open(QIODevice::ReadOnly));auto before=file.readAll();auto protocol=Json::parse(before.toStdString());QVERIFY(protocol.at("request").is_object());QCOMPARE(protocol.at("state"),Json("incomplete"));file.close();w.findChild<QLineEdit*>("initial_temperature_c")->setText("30");QVERIFY(file.open(QIODevice::ReadOnly));QCOMPARE(file.readAll(),before);QVERIFY(w.findChild<QLabel*>("thermalIdentity")->text().contains(QString::fromUtf8("предыдущий результат")));
    }
    void metricScopeTimeAndUndefinedTargetStayExplicit(){
        QTemporaryDir directory;auto path=directory.filePath("metrics.json");auto p=demo_project();apply_teaching_conditions(p);p.evaluation.target={"inner_wall","minimum_within_tolerance","Synthetic target source"};p.settings.target_c=318;p.settings.tolerance_c=0;p.settings.max_duration_s=150;SolverRequest q{p,p.modes[0].id,"metric-view","metric-revision",2,2,150,1,60};auto result=encode_result(q,solve_sequential(q));result["frames"][1]["temperature_c"]={258,300,346,300};result["frames"][2]["temperature_c"]={318,330,316,300};result["frames"][3]["temperature_c"]={348,360,346,330};MetricsPanel panel;panel.setResult(result,&p,path);panel.select(1);auto values=panel.findChild<QLabel*>("thermalMetrics");QVERIFY(values->text().contains("88.00"));panel.findChild<QComboBox*>("metricRegion")->setCurrentIndex(1);QVERIFY(values->text().contains("42.00"));QVERIFY(panel.findChild<QLabel*>("targetMetrics")->text().contains("120"));panel.select(0);QVERIFY(values->text().contains(QString::fromUtf8("max dT/dt: –")));QFile file(path);QVERIFY(file.open(QIODevice::ReadOnly));auto protocol=Json::parse(file.readAll().toStdString());QCOMPARE(protocol.at("run_id"),Json("metric-view"));QCOMPARE(protocol.at("target").at("time_s"),Json(120));QCOMPARE(protocol.at("regions")[0]["frames"][3]["time_s"],Json(150));file.close();
        p.settings.target_c=1000;panel.setResult(result,&p,path);QVERIFY(panel.findChild<QLabel*>("targetMetrics")->text().contains(QString::fromUtf8("не обнаружена")));QVERIFY(file.open(QIODevice::ReadOnly));QVERIFY(Json::parse(file.readAll().toStdString()).at("target").at("time_s").is_null());file.close();p.evaluation.target.rule="unspecified";panel.setResult(result,&p,{});QVERIFY(panel.findChild<QLabel*>("targetMetrics")->text().contains(QString::fromUtf8("не определено")));QVERIFY(panel.property("metricsPath").toString().isEmpty());
    }
    void resultNavigationAndExport(){
        Window window;window.resize(1366,720);window.show();
        auto scroll=window.findChild<QScrollArea*>("workspaceScroll");
        auto folder=qEnvironmentVariable("LV_VIEW_SHOTS");
        button(window,"Расчеты")->click();
        for(auto id:{"toResults","toExport"}){
            auto next=window.findChild<QPushButton*>(id);
            QVERIFY(next && next->isVisible());
            QTest::qWait(50);
            scroll->verticalScrollBar()->setValue(scroll->verticalScrollBar()->maximum());
            QTest::qWait(40);
            QVERIFY(scroll->viewport()->rect().contains(next->mapTo(scroll->viewport(),next->rect().center())));
            if(!folder.isEmpty())QVERIFY(window.grab().save(folder+"/"+id+".png"));
            next->click();
            QCOMPARE(window.pages_->currentIndex(),QString(id)=="toResults"?3:4);
        }
        QVERIFY(window.findChild<QPushButton*>("saveProjectSnapshot")->isVisible());
        QVERIFY(!window.findChild<QPushButton*>("editPoints"));
        for(auto b:window.findChildren<QPushButton*>())QVERIFY(b->text()!="Изменить режимы");
        for(auto label:window.findChildren<QLabel*>())QVERIFY(label->text()!="Проект с результатами");
        QTest::qWait(60);
        if(!folder.isEmpty())QVERIFY(window.grab().save(folder+"/export.png"));
    }
    void readOnlyPointsLoadLegacyFilesAndFollowTime(){
        QTemporaryDir directory;auto path=directory.filePath("control-points.json");
        auto p=demo_project();apply_teaching_conditions(p);
        SolverRequest q{p,p.modes[0].id,"point-view","point-revision",2,2,2,1,1};
        auto solved=solve_sequential(q);solved.frames[1].temperature={10,20,30,40};solved.frames[2].temperature={11,21,31,41};
        auto result=encode_result(q,solved);
        QFile legacy(path);QVERIFY(legacy.open(QIODevice::WriteOnly));
        legacy.write(QByteArray::fromStdString(encode_points(result,{{"Inner edge",.12,0}}).dump()));legacy.close();
        ThermalResultView view;view.setResult(result,"Saved points",false,path);
        auto values=view.findChild<QTableWidget*>("pointValues");
        QCOMPARE(values->editTriggers(),QAbstractItemView::EditTriggers(QAbstractItemView::NoEditTriggers));
        QCOMPARE(values->item(0,5)->text(),QString("11.000"));
        view.findChild<QSlider*>("resultTime")->setValue(1);
        QCOMPARE(values->item(0,5)->text(),QString("10.000"));
        ThermalResultView reopened;reopened.setResult(result,"Same run",false,path);QCOMPARE(reopened.findChild<QTableWidget*>("pointValues")->rowCount(),1);QCOMPARE(reopened.findChild<QTableWidget*>("pointValues")->item(0,0)->text(),QString("Inner edge"));auto other=result;other["run_id"]="other-run";reopened.setResult(other,"Other run",false,directory.filePath("other.json"));QCOMPARE(reopened.findChild<QTableWidget*>("pointValues")->rowCount(),3);QCOMPARE(reopened.findChild<QTableWidget*>("pointValues")->item(0,0)->text(),QString("T1"));reopened.setResult(other,"Wrong sidecar",false,path);QCOMPARE(reopened.findChild<QTableWidget*>("pointValues")->rowCount(),0);QVERIFY(reopened.findChild<QLabel*>("pointStatus")->text().contains(QString::fromUtf8("Ошибка")));QFile file(path);QVERIFY(file.open(QIODevice::ReadOnly));QCOMPARE(Json::parse(file.readAll().toStdString()).at("run_id"),Json("point-view"));
    }
    void curveRendererLeavesMissingIntervalBlank(){
        TemperatureCurves curves;curves.resize(600,300);curves.setCurves({{"Gap",{{0,0.},{60,nullopt},{120,10.}}}});auto gap=curves.grab().toImage();QCOMPARE(gap.pixelColor(312,132),QColor("#f8fafc"));curves.setCurves({{"Gap",{{0,0.},{60,5.},{120,10.}}}});auto full=curves.grab().toImage();QVERIFY(full.pixelColor(312,132)!=QColor("#f8fafc"));
    }
    void fieldTimeScaleAndIdentityStayConsistent(){
        auto p=demo_project();apply_teaching_conditions(p);SolverRequest q{p,p.modes[0].id,"field-render-test","field-revision",2,2,2,1,1};auto solved=solve_sequential(q);solved.frames[1].temperature={25,30,35,40};solved.frames[2].temperature={25,40,60,100};auto result=encode_result(q,solved);ThermalResultView view;view.setResult(result,"Synthetic rendering fixture",false);auto time=view.findChild<QSlider*>("resultTime");auto field=view.findChild<QWidget*>("temperatureField");QVERIFY(!view.findChild<QComboBox*>("temperatureScale"));auto metrics=view.findChild<QLabel*>("thermalMetrics");QCOMPARE(time->value(),2);QCOMPARE(field->property("scaleMaximum").toDouble(),100.);QVERIFY(view.findChild<QLabel*>("thermalIdentity")->text().contains("field-render-test"));QVERIFY(metrics->text().contains("100.00"));time->setValue(0);QVERIFY(metrics->text().contains("25.00"));QCOMPARE(field->property("scaleMinimum").toDouble(),25.);QCOMPARE(field->property("scaleMaximum").toDouble(),25.);time->setValue(1);QCOMPARE(field->property("scaleMaximum").toDouble(),40.);
        auto bad=result;bad["frames"][1]["temperature_c"][0]=nullptr;QVERIFY_THROWS_EXCEPTION(invalid_argument,view.setResult(bad,"Bad",false));QVERIFY(view.findChild<QLabel*>("thermalIdentity")->text().contains("field-render-test"));bad=result;bad["units"]["temperature"]="K";QVERIFY_THROWS_EXCEPTION(invalid_argument,view.setResult(bad,"Bad",false));
    }
    void fieldImageChangesWithSavedFrame(){
        auto p=demo_project();apply_teaching_conditions(p);SolverRequest q{p,p.modes[0].id,"image-test","image-revision",2,2,2,1,1};auto solved=solve_sequential(q);solved.frames[1].temperature={25,30,35,40};solved.frames[2].temperature={25,40,60,100};auto result=encode_result(q,solved);TemperatureCanvas canvas;canvas.resize(440,280);canvas.setFrame(result,1);auto first=canvas.grab().toImage();canvas.setFrame(result,2);auto second=canvas.grab().toImage();QVERIFY(!first.isNull());QVERIFY(first!=second);
    }
    void realSolverProcessAndSnapshot(){
        auto p=demo_project();apply_teaching_conditions(p);SolverRequest q{p,p.modes[0].id,"process-test","revision-process",7,9,123,10,40};RunController run;bool finished=false,success=false;QString message;int events=0;run.progress=[&](double){++events;};run.done=[&](bool ok,const QString& text){success=ok;message=text;finished=true;};run.start(q);q.project.name="Edited after launch";
        QTRY_VERIFY_WITH_TIMEOUT(finished,10000);QVERIFY2(success,qPrintable(message));QVERIFY(events>0);QCOMPARE(run.request().project.name,p.name);QCOMPARE(run.result.at("frames").size(),size_t(5));QVERIFY(QFileInfo::exists(run.requestPath()));QVERIFY(QFileInfo::exists(run.resultPath()));QDir(QFileInfo(run.requestPath()).absolutePath()).removeRecursively();
    }
    void workerUnicodeFilesAndFailurePreservesOutput(){
        QTemporaryDir directory;QVERIFY(directory.isValid());auto folder=directory.filePath(QString::fromUtf8("Расчет клапана"));QVERIFY(QDir().mkpath(folder));auto input=folder+"/request.json",output=folder+"/result.json",cancel=folder+"/cancel.flag";
        auto p=demo_project();apply_teaching_conditions(p);SolverRequest q{p,p.modes[0].id,"unicode-test","unicode-revision",3,4,2,1,1};auto data=QByteArray::fromStdString(encode_request(q).dump());QFile file(input);QVERIFY(file.open(QIODevice::WriteOnly));QCOMPARE(file.write(data),data.size());file.close();
        auto execute=[&]{QProcess worker;worker.start(QCoreApplication::applicationDirPath()+"/lockingvalve_solver" LV_EXE_SUFFIX,{input,output,cancel});if(!worker.waitForFinished(10000))return -1;return worker.exitCode();};QCOMPARE(execute(),0);QFile result(output);QVERIFY(result.open(QIODevice::ReadOnly));auto original=result.readAll();result.close();validate_result(q,Json::parse(original.toStdString()));QCOMPARE(execute(),1);QVERIFY(result.open(QIODevice::ReadOnly));QCOMPARE(result.readAll(),original);result.close();
        QVERIFY(file.open(QIODevice::WriteOnly|QIODevice::Truncate));file.write("{broken}");file.close();QCOMPARE(execute(),1);QVERIFY(result.open(QIODevice::ReadOnly));QCOMPARE(result.readAll(),original);
    }
    void cancelRealSolverWithoutResult(){
        auto p=demo_project();apply_teaching_conditions(p);SolverRequest q{p,p.modes[0].id,"cancel-test","revision-cancel",128,128,600,1,600};RunController run;bool finished=false,success=true,responsive=false;QString message;run.done=[&](bool ok,const QString& text){success=ok;message=text;finished=true;};run.start(q);QTimer::singleShot(0,&run,[&]{responsive=true;run.cancel();});QTRY_VERIFY_WITH_TIMEOUT(finished,10000);QVERIFY(responsive);QVERIFY(!success);QVERIFY(message.contains(QString::fromUtf8("отменен")));QVERIFY(!QFileInfo::exists(run.resultPath()));QDir(QFileInfo(run.requestPath()).absolutePath()).removeRecursively();
    }
    void launchFromWindowAndInvalidateResult(){
        Window w;loadLegacy(w);button(w,"Расчеты")->click();button(w,"Условия учебного примера")->click();w.findChild<QDoubleSpinBox*>("runDuration")->setValue(.1);w.findChild<QSpinBox*>("radialCells")->setValue(7);w.findChild<QSpinBox*>("axialCells")->setValue(9);auto solver=w.findChild<QProcess*>("thermalSolverProcess");QVERIFY(solver);button(w,"Запустить расчет")->click();QTRY_VERIFY_WITH_TIMEOUT(w.findChild<QLabel*>("thermalMetrics")->text().contains("T max"),10000);QCOMPARE(w.pages_->currentIndex(),2);QVERIFY(button(w,"Запустить расчет")->isEnabled());w.findChild<QLineEdit*>("initial_temperature_c")->setText("30");bool previous=false;for(auto label:w.findChildren<QLabel*>())previous|=label->text().contains(QString::fromUtf8("Показан предыдущий результат"));QVERIFY(previous);
    }
    void initTestCase(){QApplication::setAttribute(Qt::AA_DontUseNativeDialogs);}
#ifdef LOCKINGVALVE_TEST_MPI_GUI
    void compareAndExportRealRunsThenRejectDifferentMesh(){
        Window w;loadLegacy(w);button(w,"Расчеты")->click();button(w,"Условия учебного примера")->click();w.findChild<QDoubleSpinBox*>("runDuration")->setValue(.1);w.findChild<QSpinBox*>("radialCells")->setValue(7);w.findChild<QSpinBox*>("axialCells")->setValue(9);w.findChild<QComboBox*>("processCount")->setCurrentText("4");button(w,"Запустить расчет")->click();
        QVERIFY(w.batch_->running() && w.parallel_->running());
        auto panel=w.findChild<QFrame*>("comparisonPanel");QVERIFY(panel);QTRY_VERIFY_WITH_TIMEOUT(!panel->property("protocolPath").toString().isEmpty(),10000);QVERIFY(w.findChild<QLabel*>("comparisonStatus")->text().contains(QString::fromUtf8("Сверка в пределах")));
        auto resultLabel=w.findChild<QLabel*>("comparisonStatus");
        QVERIFY(resultLabel->text().contains("Только расчет"));
        QVERIFY(panel->findChild<QWidget*>("scalingChart")->isHidden());
        if(auto dir=qEnvironmentVariable("LV_VIEW_SHOTS");!dir.isEmpty()){
            w.resize(1366,800);w.show();QTest::qWait(100);
            QVERIFY(panel->grab().save(dir+"/comparison.png"));
        }
        QTemporaryDir directory;auto saved=directory.filePath("comparison.json");QCOMPARE(dialogs(w,"Сохранить протокол",saved),1);QFile file(saved);QVERIFY(file.open(QIODevice::ReadOnly));auto protocol=Json::parse(file.readAll().toStdString());QCOMPARE(protocol.at("metric").at("value"),Json(0));QCOMPARE(protocol.at("mpi").at("processes"),Json(4));QCOMPARE(protocol.at("performance_target_checked"),Json(false));QVERIFY(protocol.at("sequential").at("request").at("run_id")!=protocol.at("mpi").at("request").at("run_id"));
        w.findChild<QSpinBox*>("radialCells")->setValue(8);
        QVERIFY(panel->property("protocolPath").toString().isEmpty());
        QVERIFY(!button(w,"Сохранить протокол")->isEnabled());
        button(w,"Запустить расчет")->click();
        QTRY_VERIFY_WITH_TIMEOUT(!panel->property("protocolPath").toString().isEmpty(),15000);
        QCOMPARE(w.batch_->items().front().request.nr,size_t(8));
        QCOMPARE(w.parallel_->items().front().request.nr,size_t(8));
        QCOMPARE(w.findChild<QComboBox*>("comparisonMode")->count(),1);
    }
    void mpiLaunchFromWindowShowsActualProcessCount(){
        Window w;loadLegacy(w);button(w,"Расчеты")->click();button(w,"Условия учебного примера")->click();w.findChild<QDoubleSpinBox*>("runDuration")->setValue(.1);w.findChild<QSpinBox*>("radialCells")->setValue(7);w.findChild<QSpinBox*>("axialCells")->setValue(9);w.findChild<QComboBox*>("processCount")->setCurrentText("4");button(w,"Запустить расчет")->click();QTRY_VERIFY_WITH_TIMEOUT(w.findChild<QLabel*>("thermalMetrics")->text().contains("T max"),15000);QVERIFY(button(w,"Запустить расчет")->isEnabled());QTRY_VERIFY_WITH_TIMEOUT(!w.comparison_->busy(),5000);
        QCOMPARE(w.comparison_->archiveProtocol().at("mpi").at("processes"),Json(4));
    }
#endif
    void batchThroughWindowKeepsSeparateResults(){
        Window w;loadLegacy(w);button(w,"Расчеты")->click();button(w,"Условия учебного примера")->click();w.findChild<QDoubleSpinBox*>("runDuration")->setValue(.1);w.findChild<QSpinBox*>("radialCells")->setValue(3);w.findChild<QSpinBox*>("axialCells")->setValue(4);button(w,"Запустить пакет")->click();QVERIFY(!button(w,"Запустить пакет")->isEnabled());
        QTRY_VERIFY_WITH_TIMEOUT(button(w,"Запустить пакет")->isEnabled(),10000);auto results=w.findChild<QComboBox*>("resultRun");QVERIFY(results->count()>1);auto table=w.findChild<QTableWidget*>("jobsTable");QCOMPARE(table->rowCount(),results->count());set<QString> ids;for(int i=0;i<table->rowCount();++i){QCOMPARE(table->item(i,1)->text(),QString::fromUtf8("Завершено"));QVERIFY(ids.insert(table->item(i,5)->toolTip()).second);}results->setCurrentIndex(1);bool named=false;for(auto label:w.findChildren<QLabel*>())named|=label->text().startsWith(results->currentText()+" · ");QVERIFY(named);QVERIFY(w.findChild<QLabel*>("thermalMetrics")->text().contains("T max"));
    }
    void batchExcludesUncheckedMode(){
        Window w;loadLegacy(w);button(w,"Режимы прогрева")->click();auto modes=w.findChild<QListWidget*>("modesList");modes->setCurrentRow(1);for(auto checkbox:w.findChildren<QCheckBox*>())if(checkbox->text()==QString::fromUtf8("Включить в расчетный пакет"))checkbox->setChecked(false);
        button(w,"Расчеты")->click();button(w,"Условия учебного примера")->click();w.findChild<QDoubleSpinBox*>("runDuration")->setValue(.1);w.findChild<QSpinBox*>("radialCells")->setValue(3);w.findChild<QSpinBox*>("axialCells")->setValue(4);button(w,"Запустить пакет")->click();QTRY_VERIFY_WITH_TIMEOUT(button(w,"Запустить пакет")->isEnabled(),10000);QCOMPARE(w.findChild<QTableWidget*>("jobsTable")->rowCount(),modes->count()-1);QCOMPARE(w.findChild<QComboBox*>("resultRun")->count(),modes->count()-1);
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
        Window original;loadLegacy(original);
        original.findChild<QLineEdit*>("name")->setText("Saved GUI project");
        QCOMPARE(dialogs(original,"Сохранить",file),1);
        QVERIFY(QFileInfo::exists(file));
        Window reopened;QCOMPARE(dialogs(reopened,"Открыть",file),1);
        QCOMPARE(reopened.findChild<QLineEdit*>("name")->text(),QString("Saved GUI project"));
        QCOMPARE(reopened.findChild<QLineEdit*>("inner_radius_mm")->text(),QString("120"));
        QCOMPARE(reopened.findChild<QLineEdit*>("material.source")->text(),original.findChild<QLineEdit*>("material.source")->text());
        button(reopened,"Проверить")->click();
        auto message=reopened.findChild<QLabel*>("validationStatus");
        QVERIFY(message->isHidden() && message->text().isEmpty());
        QVERIFY(reopened.checkInputs());
        reopened.findChild<QLineEdit*>("inner_radius_mm")->setText("-1");
        QVERIFY(!reopened.checkInputs());
        QVERIFY(!message->isHidden() && !message->text().isEmpty());
        reopened.findChild<QLineEdit*>("inner_radius_mm")->setText("120");
        QVERIFY(reopened.checkInputs());
        QVERIFY(message->isHidden() && message->text().isEmpty());
    }
    void unifiedProjectOpen(){
        QTemporaryDir directory;
        Window w;
        QVERIFY(!w.findChild<QPushButton*>("openProjectSnapshot"));
        auto file=directory.filePath("inputs.lvsnapshot");
        auto input=nir_project();
        input.name="Editable";
        save_project(input,filesystem::u8path(file.toStdString()));
        QCOMPARE(dialogs(w,"Открыть",file),1);
        QCOMPARE(w.findChild<QLineEdit*>("name")->text(),QString("Editable"));
        auto panel=w.archive_;
        auto snapshot=directory.filePath("test.lvsnapshot");
        panel->saveTo(snapshot,panel->source());
        QTRY_VERIFY_WITH_TIMEOUT(!panel->busy(),10000);
        QVERIFY(QFile::exists(snapshot));
        w.findChild<QLineEdit*>("name")->setText("Unsaved");
        bool viewed=false;
        QTimer timer;
        connect(&timer,&QTimer::timeout,[&]{
            if(auto viewer=dynamic_cast<ArchiveViewer*>(QApplication::activeModalWidget())){
                viewed=true;viewer->accept();
            }
        });
        timer.start(10);
        QCOMPARE(dialogs(w,"Открыть",snapshot),1);
        QTRY_VERIFY_WITH_TIMEOUT(viewed,10000);
        QCOMPARE(w.findChild<QLineEdit*>("name")->text(),QString("Unsaved"));
        QVERIFY(w.dirty_);
        QCOMPARE(dialogs(w,"Открыть",file,QMessageBox::Cancel),2);
        QCOMPARE(w.findChild<QLineEdit*>("name")->text(),QString("Unsaved"));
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
        QCOMPARE(dialogs(w,"Новый",{},QMessageBox::Cancel),1);
        QCOMPARE(w.findChild<QLineEdit*>("name")->text(),QString("Unsaved project"));
        QCOMPARE(w.findChild<QLineEdit*>("inner_radius_mm")->text(),QString("123"));
    }
    void navigationAndValidation() {
        Window w;auto pages=w.pages_;QVERIFY(pages);
        const char* sections[]={"Модель клапана","Режимы прогрева","Расчеты","Результаты","Сохранение и экспорт"};
        for(int i=0;i<5;++i){button(w,sections[i])->click();QCOMPARE(pages->currentIndex(),i);}
        button(w,"Модель клапана")->click();button(w,"Проверить")->click();QCOMPARE(pages->currentIndex(),0);
        loadLegacy(w);button(w,"Проверить")->click();QCOMPARE(pages->currentIndex(),1);
        button(w,"Скачать сводку CSV")->click();QVERIFY(w.findChild<QLabel*>("csvStatus")->text().contains(QString::fromUtf8("нет расчетов")));QVERIFY(w.findChild<QFrame*>("csvPanel")->property("csvSavedPath").toString().isEmpty());
    }
    void invalidModeStaysEditableWhenSwitching() {
        Window w;loadLegacy(w);button(w,"Режимы прогрева")->click();
        auto list=w.findChild<QListWidget*>("modesList");auto end=w.findChild<QLineEdit*>("mode.end_c");QVERIFY(list);QVERIFY(end);
        QCOMPARE(list->currentRow(),0);end->setText("bad value");list->setCurrentRow(1);
        QCOMPARE(list->currentRow(),0);QCOMPARE(end->text(),QString("bad value"));
        button(w,"Сохранить")->click();QCOMPARE(w.pages_->currentIndex(),1);QCOMPARE(end->text(),QString("bad value"));
        end->setText("550");list->setCurrentRow(1);QCOMPARE(list->currentRow(),1);QCOMPARE(end->text(),QString("535"));
    }
    void copiedModeAndPackageAreSavedIndependently() {
        QTemporaryDir directory;QVERIFY(directory.isValid());auto file=directory.filePath("modes.json");
        Window w;loadLegacy(w);button(w,"Режимы прогрева")->click();
        auto list=w.findChild<QListWidget*>("modesList");auto end=w.findChild<QLineEdit*>("mode.end_c");
        button(w,"Дублировать")->click();QCOMPARE(list->count(),4);QCOMPARE(list->currentRow(),3);
        end->setText("600");list->setCurrentRow(0);QCOMPARE(end->text(),QString("550"));
        w.findChild<QLineEdit*>("max_duration_min")->setText("125");
        QCOMPARE(dialogs(w,"Сохранить",file),1);
        auto saved=open_project(filesystem::path(file.toStdWString()));
        QCOMPARE(saved.modes.size(),size_t(4));QVERIFY(saved.modes[0].id!=saved.modes[3].id);
        QCOMPARE(*saved.modes[0].end_c,550.);QCOMPARE(*saved.modes[3].end_c,600.);
        QCOMPARE(*saved.settings.max_duration_s,7500.);QCOMPARE(*saved.geometry.inlet_mm,180.);
        Window reopened;QCOMPARE(dialogs(reopened,"Открыть",file),1);
        QCOMPARE(reopened.findChild<QLineEdit*>("max_duration_min")->text(),QString("125"));
        QCOMPARE(reopened.findChild<QListWidget*>("modesList")->count(),4);
    }
    void femGeometryPreview(){
        Window w;const double dpr=w.devicePixelRatioF();w.resize(qRound(1366/dpr),qRound(768/dpr));w.show();
        w.findChild<QAction*>("nirTemplate")->trigger();
        auto pages=w.pages_;
        auto preview=w.findChild<QPushButton*>("openGeometry");
        QVERIFY(preview->isVisible());
        preview->click();QCOMPARE(pages->currentIndex(),5);
        auto scene=w.findChild<QWidget*>("geometryView");
        auto plain=scene->grab().toImage();
        button(w,"К модели")->click();
        w.findChild<QComboBox*>("femProfile")->setCurrentIndex(1);
        w.findChild<QDoubleSpinBox*>("flangeSize")->setValue(0);
        preview->click();QCOMPARE(pages->currentIndex(),0);
        w.findChild<QDoubleSpinBox*>("flangeSize")->setValue(23.65);
        preview->click();QCOMPARE(pages->currentIndex(),5);
        QCoreApplication::processEvents();
        QVERIFY(plain!=scene->grab().toImage());
        QWheelEvent wheel(QPointF(90,90),QPointF(90,90),{},QPoint(0,120),Qt::NoButton,
                          Qt::NoModifier,Qt::NoScrollPhase,false);
        QApplication::sendEvent(scene,&wheel);
        auto model=dynamic_cast<GeometryView*>(scene);
        QVERIFY(model && model->zoom()>1.);
        // В отдельном окне воспроизведения есть своя кнопка сброса.
        for(auto b:pages->currentWidget()->findChildren<QPushButton*>())
            if(b->text()=="Сбросить вид")b->click();
        QCOMPARE(model->zoom(),1.);
        const auto dir=qEnvironmentVariable("LV_VIEW_SHOTS");
        if(!dir.isEmpty())QVERIFY(w.grab().save(dir+"/geometry.png"));
    }
    void geometryPreviewRequiresValidDimensions() {
        Window w;auto pages=w.pages_;
        button(w,"Просмотреть геометрию в 3D")->click();QCOMPARE(pages->currentIndex(),0);
        loadLegacy(w);button(w,"Просмотреть геометрию в 3D")->click();QCOMPARE(pages->currentIndex(),5);
        auto scene=w.findChild<QWidget*>("geometryView");QVERIFY(scene);QVERIFY(!scene->grab().isNull());
        w.findChild<QPushButton*>("geometrySection")->click();button(w,"Сверху")->click();button(w,"К модели")->click();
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
        Window w;loadLegacy(w);button(w,"Режимы прогрева")->click();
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
        QCOMPARE(dialogs(w,"Сохранить",file),1);auto saved=open_project(filesystem::path(file.toStdWString()));
        QCOMPARE(saved.modes[0].boundaries[0].type,string("convection"));
        QCOMPARE(*saved.modes[0].boundaries[0].points[1].time_s,300.);
        QCOMPARE(saved.modes[0].boundaries[0].interpolation,string("unspecified"));
        QVERIFY(saved.modes[1].boundaries[0].points.empty());
    }
    void advancedLimitsAndTemplateVersion() {
        for (auto action : {"nirTemplate", "controlledTemplate"}) {
            Window w;
            w.show();
            w.findChild<QAction*>(action)->trigger();
            QVERIFY(w.findChild<QLabel*>("templateInfo")->text().endsWith(
                QString("версия %1").arg(w.project_.template_version)));
            button(w,"Режимы прогрева")->click();
            const auto original = encode_evaluation(w.project_.evaluation);
            for (int step=0; step<3; ++step) {
                bool opened=false;
                QTimer timer;
                connect(&timer,&QTimer::timeout,[&]{
                    auto editor=dynamic_cast<CriteriaEditor*>(QApplication::activeModalWidget());
                    if (!editor) return;
                    if (opened) { editor->reject(); return; }
                    opened=true;
                    QCOMPARE(editor->findChild<QComboBox*>("criterion.heating_rate.interval")->isEnabled(),
                             !controlled(w.project_));
                    QVERIFY(!editor->findChild<QComboBox*>("target.region")->isEnabled());
                    const QString key="criterion.max_temperature.";
                    auto interval=editor->findChild<QComboBox*>(key+"interval");
                    auto start=editor->findChild<QLineEdit*>(key+"start_s");
                    auto end=editor->findChild<QLineEdit*>(key+"end_s");
                    auto source=editor->findChild<QLineEdit*>(key+"source");
                    auto save=editor->findChild<QPushButton*>("saveCriteria");
                    if (step==2) {
                        QCOMPARE(source->text(),QString("Пример"));
                        interval->setCurrentIndex(interval->findData("all"));
                        QVERIFY(!start->isEnabled() && !end->isEnabled());
                        save->click();
                        return;
                    }
                    interval->setCurrentIndex(interval->findData("range"));
                    QVERIFY(start->isEnabled() && end->isEnabled());
                    start->setText("0,0");
                    end->setText("60");
                    source->clear();
                    save->click();
                    QVERIFY(editor->isVisible());
                    source->setText("Пример");
                    if (step==0) { editor->reject(); return; }
                    editor->findChild<QPushButton*>("checkCriteria")->click();
                    const auto dir=qEnvironmentVariable("LV_VIEW_SHOTS");
                    if (!dir.isEmpty() && controlled(w.project_)) QVERIFY(editor->grab().save(dir+"/criteria.png"));
                    save->click();
                });
                timer.start(20);
                w.findChild<QPushButton*>("editCriteria")->click();
                timer.stop();
                QVERIFY(opened);
                QVERIFY(w.read());
                const auto saved=decode(encode(w.project_));
                const auto& criterion=saved.evaluation.criteria.front();
                if (step==0) QVERIFY(encode_evaluation(saved.evaluation)==original);
                if (step==1) {
                    QCOMPARE(criterion.source,string("Пример"));
                    QVERIFY(criterion.start_s==0. && criterion.end_s==60.);
                }
                if (step==2) QVERIFY(!criterion.start_s && !criterion.end_s && criterion.interval=="all");
            }
        }
    }

    void wallMarginResetsWithReport() {
        ConstraintPanel panel;
        ConstraintReport report;
        ConstraintCheck gap;
        gap.quantity="wall_gap";
        gap.margin=-2.5;
        report.checks.push_back(gap);
        panel.setReport(report);
        auto label=panel.findChild<QLabel*>("wallMargin");
        QVERIFY(!label->isHidden() && label->text().contains("-2.5"));
        panel.setReport({});
        QVERIFY(label->isHidden() && label->text().isEmpty());
    }

    void criteriaEditorKeepsBadIntervalAndSeparateTarget() {
        auto p=demo_project();CriteriaEditor editor(p.evaluation,p.settings);editor.show();QVERIFY(editor.height()<=690);
        auto interval=editor.findChild<QComboBox*>("criterion.max_temperature.interval");interval->setCurrentIndex(interval->findData("range"));
        auto start=editor.findChild<QLineEdit*>("criterion.max_temperature.start_s");auto end=editor.findChild<QLineEdit*>("criterion.max_temperature.end_s");start->setText("120");end->setText("60");
        editor.findChild<QPushButton*>("saveCriteria")->click();QVERIFY(editor.isVisible());QCOMPARE(end->text(),QString("60"));
        QVERIFY(editor.findChild<QLabel*>("criteriaStatus")->text().contains(QString::fromUtf8("позже начала")));
        end->setText("300");editor.findChild<QLineEdit*>("target.source")->setText("Independent target source");
        editor.findChild<QPushButton*>("saveCriteria")->click();QCOMPARE(editor.result(),int(QDialog::Accepted));
        QCOMPARE(*editor.rules().criteria[0].start_s,120.);QCOMPARE(editor.rules().target.source,string("Independent target source"));
        QVERIFY(!validate_evaluation(editor.rules(),p.settings,true).empty());
    }
    void packageParametersAndInnerWall() {
        Window w;
        w.findChild<QAction*>("nirTemplate")->trigger();
        QVERIFY(w.findChild<QPushButton*>("editCriteria"));
        QVERIFY(w.findChild<QLabel*>("validationStatus")->isHidden());
        for(auto key:{"max_c","max_delta_c","max_rate_c_min"})
            w.findChild<QLineEdit*>(key)->setText("10");
        QVERIFY(w.read());
        for(auto& c:w.project_.evaluation.criteria){
            QCOMPARE(c.interval,string("all"));
            QVERIFY(!c.source.empty());
        }
        BoundaryEditor editor(w.project_.modes.front(),&w,true);
        auto tabs=editor.findChild<QTabWidget*>("boundaryTabs");
        QCOMPARE(tabs->count(),1);
        QCOMPARE(tabs->tabText(0),QString("Внутренняя стенка"));
        Window controlledWindow;controlledWindow.findChild<QAction*>("controlledTemplate")->trigger();
        QTemporaryDir directory;
        auto file=directory.filePath("criteria.json");
        auto original=encode_evaluation(controlledWindow.project_.evaluation);
        QCOMPARE(dialogs(controlledWindow,"Сохранить",file),1);
        auto saved=open_project(filesystem::path(file.toStdWString()));
        QVERIFY(encode_evaluation(saved.evaluation)==original);
    }
};
QTEST_MAIN(GuiTests)
#include "gui_tests.moc"
