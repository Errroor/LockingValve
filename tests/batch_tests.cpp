// Проверяет выполнение пакета режимов, переходы между заданиями, обработку ошибок и отмену пакета.

#include "../src/gui/batch_controller.hpp"
#include <QtTest>
using namespace std;

using namespace lockingvalve;
class BatchTests:public QObject {
    Q_OBJECT
    static vector<SolverRequest> requests(){auto p=demo_project();apply_teaching_conditions(p);vector<SolverRequest> out;for(auto& m:p.modes)if(m.included)out.push_back({p,m.id,"batch-run-"+to_string(out.size()),"batch-revision",3,4,2,1,1});return out;}
    static Json manifest(const BatchController& batch){QFile file(batch.manifestPath());if(!file.open(QIODevice::ReadOnly))return {};return Json::parse(file.readAll().toStdString());}
    static void cleanup(const BatchController& batch){for(auto& i:batch.items())if(!i.requestPath.isEmpty())QDir(QFileInfo(i.requestPath).absolutePath()).removeRecursively();QDir(QFileInfo(batch.manifestPath()).absolutePath()).removeRecursively();}
private slots:
    void realBatchKeepsAllResultsAndSnapshot(){
        auto q=requests();QVERIFY(q.size()>1);BatchController batch;bool finished=false;batch.finished=[&]{finished=true;};batch.start(q);QVERIFY(batch.running());QVERIFY(!batch.id().isEmpty());for(auto& i:batch.items()){QCOMPARE(i.state,JobState::Queued);QVERIFY(QFileInfo::exists(i.snapshotPath));}q.front().project.name="changed after batch start";
        QTRY_VERIFY_WITH_TIMEOUT(finished,10000);QCOMPARE(batch.state(),BatchState::Completed);auto log=manifest(batch);QCOMPARE(log.at("complete"),Json(true));set<string> ids;for(size_t i=0;i<batch.items().size();++i){auto& item=batch.items()[i];QCOMPARE(item.state,JobState::Completed);QVERIFY(ids.insert(item.request.run_id).second);QVERIFY(item.request.project.name!="changed after batch start");validate_result(item.request,batch.loadResult(i));}cleanup(batch);
    }
    // Если второй режим задан неверно, проверка должна остановить весь пакет до первого запуска.
    void invalidSecondModeDoesNotStartAny(){auto q=requests();QVERIFY(q.size()>1);for(auto& request:q)request.project.modes[1].boundaries.clear();BatchController batch;QVERIFY_THROWS_EXCEPTION(invalid_argument,batch.start(q));QVERIFY(!batch.running());QVERIFY(batch.items().empty());QVERIFY(batch.manifestPath().isEmpty());}
    void duplicateAndMismatchedInputsRejected(){auto q=requests();BatchController batch;auto bad=q;bad[1].run_id=bad[0].run_id;QVERIFY_THROWS_EXCEPTION(invalid_argument,batch.start(bad));bad=q;bad[1].max_step_s=2;QVERIFY_THROWS_EXCEPTION(invalid_argument,batch.start(bad));QVERIFY_THROWS_EXCEPTION(invalid_argument,batch.start({}));QVERIFY(batch.items().empty());}
    void failedModeDoesNotPreventOthers(){
        BatchController batch(nullptr,{QCoreApplication::applicationDirPath()+"/process_fixture" LV_EXE_SUFFIX,{"fail-first"},1000,100});bool finished=false;batch.finished=[&]{finished=true;};batch.start(requests());QTRY_VERIFY_WITH_TIMEOUT(finished,10000);QCOMPARE(batch.state(),BatchState::Partial);QCOMPARE(batch.items()[0].state,JobState::Failed);QVERIFY_THROWS_EXCEPTION(runtime_error,batch.loadResult(0));for(size_t i=1;i<batch.items().size();++i){QCOMPARE(batch.items()[i].state,JobState::Completed);validate_result(batch.items()[i].request,batch.loadResult(i));}QCOMPARE(manifest(batch).at("complete"),Json(false));cleanup(batch);
    }
    void cancelQueuedBatchStartsNoProcess(){BatchController batch;bool finished=false;batch.finished=[&]{finished=true;};batch.start(requests());batch.cancel();QTRY_VERIFY_WITH_TIMEOUT(finished,5000);QCOMPARE(batch.state(),BatchState::Cancelled);for(auto& item:batch.items()){QCOMPARE(item.state,JobState::Cancelled);QVERIFY(item.requestPath.isEmpty());QVERIFY(QFileInfo::exists(item.snapshotPath));}QCOMPARE(manifest(batch).at("complete"),Json(false));cleanup(batch);}
    void cancelAfterFirstKeepsCompletedResult(){
        BatchController batch;bool finished=false,cancelled=false;batch.changed=[&](size_t i){if(i==0&&!cancelled&&batch.items()[0].state==JobState::Completed){cancelled=true;batch.cancel();}};batch.finished=[&]{finished=true;};batch.start(requests());QTRY_VERIFY_WITH_TIMEOUT(finished,10000);QCOMPARE(batch.state(),BatchState::Partial);QCOMPARE(batch.items()[0].state,JobState::Completed);validate_result(batch.items()[0].request,batch.loadResult(0));for(size_t i=1;i<batch.items().size();++i){QCOMPARE(batch.items()[i].state,JobState::Cancelled);QVERIFY(batch.items()[i].requestPath.isEmpty());}cleanup(batch);
    }
    void cancelRunningAlsoCancelsRemainingQueue(){
        BatchController batch(nullptr,{QCoreApplication::applicationDirPath()+"/process_fixture" LV_EXE_SUFFIX,{"hang"},1000,100});bool finished=false;batch.finished=[&]{finished=true;};batch.start(requests());QTRY_COMPARE_WITH_TIMEOUT(batch.items()[0].state,JobState::Running,5000);batch.cancel();QCOMPARE(batch.items()[0].state,JobState::Cancelling);QTRY_VERIFY_WITH_TIMEOUT(finished,5000);QCOMPARE(batch.state(),BatchState::Cancelled);for(auto& item:batch.items()){QCOMPARE(item.state,JobState::Cancelled);QVERIFY(item.resultPath.isEmpty()||!QFileInfo::exists(item.resultPath));}cleanup(batch);
    }
};
QTEST_GUILESS_MAIN(BatchTests)
#include "batch_tests.moc"
