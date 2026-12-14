// Проверяет контроллер одного задания. Охватывает запуск, сообщения о прогрессе, отмену, ошибки и
// завершение процесса.

#include "../src/gui/run_controller.hpp"
#include <QtTest>
using namespace std;

using namespace lockingvalve;
class RunControllerTests:public QObject {
    Q_OBJECT
    static SolverRequest request(){auto p=demo_project();apply_teaching_conditions(p);return {p,p.modes[0].id,"controller-run","revision-controller",3,4,2,1,1};}
    static RunnerOptions fixture(const QString& scenario){return {QCoreApplication::applicationDirPath()+"/process_fixture" LV_EXE_SUFFIX,{scenario},80,100};}
    static Json journal(const RunController& run){QFile file(run.journalPath());if(!file.open(QIODevice::ReadOnly))return {};return Json::parse(file.readAll().toStdString());}
    static void cleanup(const RunController& run){QDir(QFileInfo(run.requestPath()).absolutePath()).removeRecursively();}
private slots:
    void successfulLifecycle(){
        RunController run;vector<JobState> states;int doneCount=0;bool success=false;run.stateChanged=[&](JobState s){states.push_back(s);};run.done=[&](bool ok,const QString&){success=ok;++doneCount;};run.start(request());QVERIFY(!states.empty()&&states.front()==JobState::Queued);
        QTRY_COMPARE_WITH_TIMEOUT(doneCount,1,10000);QVERIFY(success);QVERIFY(states==vector<JobState>({JobState::Queued,JobState::Running,JobState::Completed}));auto log=journal(run);QCOMPARE(log.at("state"),Json("completed"));QCOMPARE(log.at("complete"),Json(true));QCOMPARE(log.at("run_id"),Json("controller-run"));cleanup(run);
    }
    // Отсутствие исполняемого файла проверяем отдельно от ошибки уже запущенной программы.
    void missingProgramFailsOnce(){
        RunController run(nullptr,{QCoreApplication::applicationDirPath()+"/missing-solver.exe",{},80,100});int finishes=0;run.done=[&](bool ok,const QString&){QVERIFY(!ok);++finishes;};run.start(request());QTRY_COMPARE_WITH_TIMEOUT(finishes,1,5000);QCOMPARE(run.state(),JobState::Failed);QCOMPARE(run.errorCode(),QString("START_FAILED"));QVERIFY(run.result.is_null());QCOMPARE(journal(run).at("complete"),Json(false));cleanup(run);
    }
    void badProcess_data(){QTest::addColumn<QString>("scenario");QTest::addColumn<QString>("code");
        QTest::newRow("malformed")<<"malformed"<<"PROTOCOL_ERROR";QTest::newRow("truncated")<<"truncated"<<"PROTOCOL_TRUNCATED";
        QTest::newRow("wrong-run")<<"identity"<<"PROTOCOL_ERROR";QTest::newRow("progress-regression")<<"regression"<<"PROTOCOL_ERROR";
        QTest::newRow("no-result")<<"no-result"<<"RESULT_INVALID";QTest::newRow("bad-result")<<"bad-result"<<"RESULT_INVALID";
        QTest::newRow("solver-error")<<"failure"<<"TEST_FAILURE";
    }
    void badProcess(){QFETCH(QString,scenario);QFETCH(QString,code);RunController run(nullptr,fixture(scenario));bool done=false;QString message;run.done=[&](bool ok,const QString& text){QVERIFY(!ok);message=text;done=true;};run.start(request());QTRY_VERIFY_WITH_TIMEOUT(done,5000);QCOMPARE(run.state(),JobState::Failed);QCOMPARE(run.errorCode(),code);QVERIFY(!message.isEmpty());QVERIFY(run.result.is_null());auto log=journal(run);QCOMPARE(log.at("complete"),Json(false));if(scenario=="failure")QVERIFY(log.at("stderr").get<string>().find("fixture stderr details")!=string::npos);cleanup(run);}
    void silentChannelWarnsThenConfirmedCancellation(){
        RunController run(nullptr,fixture("silent"));bool warned=false,done=false;run.warning=[&](const QString&){warned=true;};run.done=[&](bool ok,const QString&){QVERIFY(!ok);done=true;};run.start(request());QTRY_VERIFY_WITH_TIMEOUT(warned,5000);QVERIFY(run.running());QVERIFY(run.state()!=JobState::Completed);run.cancel();QCOMPARE(run.state(),JobState::Cancelling);QVERIFY(!done);QTRY_VERIFY_WITH_TIMEOUT(done,5000);QCOMPARE(run.state(),JobState::Cancelled);QVERIFY(!QFileInfo::exists(run.resultPath()));auto log=journal(run);QCOMPARE(log.at("complete"),Json(false));bool forced=false;for(auto& e:log.at("events"))forced|=e.at("event")=="forced_stop";QVERIFY(forced);cleanup(run);
    }
    void crashIsFailureAndDoesNotLoseSnapshot(){
        RunController run(nullptr,fixture("hang"));bool done=false;run.done=[&](bool ok,const QString&){QVERIFY(!ok);done=true;};run.start(request());QTRY_COMPARE_WITH_TIMEOUT(run.state(),JobState::Running,5000);run.findChild<QProcess*>("thermalSolverProcess")->kill();QTRY_VERIFY_WITH_TIMEOUT(done,5000);QCOMPARE(run.state(),JobState::Failed);QCOMPARE(run.errorCode(),QString("PROCESS_CRASH"));QVERIFY(QFileInfo::exists(run.requestPath()));QCOMPARE(journal(run).at("complete"),Json(false));cleanup(run);
    }
    void completeResultWinsCancellationRace(){
        auto options=fixture("late-complete");options.stopGraceMs=1000;RunController run(nullptr,options);bool done=false,success=false;run.done=[&](bool ok,const QString&){success=ok;done=true;};auto q=request();run.start(q);run.cancel();QTRY_VERIFY_WITH_TIMEOUT(done,5000);QVERIFY(success);QCOMPARE(run.state(),JobState::Completed);validate_result(q,run.result);cleanup(run);
    }
    void restartRejectsConcurrentStartAndOldCancellationTimer(){
        auto options=fixture("late-complete");options.stopGraceMs=250;RunController run(nullptr,options);int finishes=0;run.done=[&](bool ok,const QString&){QVERIFY(ok);++finishes;};auto q=request();run.start(q);QVERIFY_THROWS_EXCEPTION(runtime_error,run.start(q));run.cancel();QTRY_COMPARE_WITH_TIMEOUT(finishes,1,5000);cleanup(run);q.run_id="next-run";run.start(q);QTRY_COMPARE_WITH_TIMEOUT(finishes,2,5000);QCOMPARE(run.state(),JobState::Completed);QCOMPARE(journal(run).at("run_id"),Json("next-run"));cleanup(run);
    }
};
QTEST_GUILESS_MAIN(RunControllerTests)
#include "run_controller_tests.moc"
