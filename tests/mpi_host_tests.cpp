// Проверяет управление процессами MPI в Windows, включая отмену зависшего задания и завершение
// дочерних процессов.

#define NOMINMAX
#include <windows.h>
#include "../src/gui/run_controller.hpp"
#include <QtTest>
using namespace std;

using namespace lockingvalve;
class MpiHostTests:public QObject {
    Q_OBJECT
    static SolverRequest request(){auto p=demo_project();apply_teaching_conditions(p);return {p,p.modes[0].id,"host-test","host-revision",7,9,123,10,13};}
    static RunnerOptions options(int processes,const QString& program="lockingvalve_mpi.exe"){auto dir=QCoreApplication::applicationDirPath();return {dir+"/lockingvalve_mpi_host.exe",{QString::fromUtf8(MPIEXEC_PATH),dir+"/"+program,QString::number(processes)},30000,10000,true,processes};}
    static void cleanup(const RunController& run){QDir(QFileInfo(run.requestPath()).absolutePath()).removeRecursively();}
private slots:
    void actualMpiThroughController_data(){QTest::addColumn<int>("processes");QTest::newRow("one")<<1;QTest::newRow("two")<<2;QTest::newRow("four")<<4;}
    void actualMpiThroughController(){QFETCH(int,processes);RunController run(nullptr,options(processes));bool done=false,ok=false;QString message;run.done=[&](bool success,const QString& text){done=true;ok=success;message=text;};auto q=request();run.start(q);QTRY_VERIFY_WITH_TIMEOUT(done,15000);QVERIFY2(ok,qPrintable(message));validate_mpi_result(q,run.result,processes);QCOMPARE(run.result.at("frames"),encode_result(q,solve_sequential(q)).at("frames"));cleanup(run);}
    void missingRuntimeFailsWithoutFallback(){auto opts=options(2);opts.prefixArguments[0]=QCoreApplication::applicationDirPath()+"/missing-mpiexec.exe";RunController run(nullptr,opts);bool done=false;run.done=[&](bool ok,const QString&){QVERIFY(!ok);done=true;};run.start(request());QTRY_VERIFY_WITH_TIMEOUT(done,10000);QCOMPARE(run.state(),JobState::Failed);QCOMPARE(run.errorCode(),QString("MPI_HOST_ERROR"));QVERIFY(run.result.is_null());QVERIFY(!QFileInfo::exists(run.resultPath()));cleanup(run);}
    // Сначала проверяем штатную отмену через сигнал решателю.
    void cooperativeCancellationIsConfirmed(){RunController run(nullptr,options(2));bool done=false,cancelled=false;run.done=[&](bool ok,const QString&){QVERIFY(!ok);done=true;};run.progress=[&](double){if(!cancelled){cancelled=true;run.cancel();}};auto q=request();q.nr=q.nz=128;q.duration_s=600;q.output_interval_s=600;run.start(q);QTRY_VERIFY_WITH_TIMEOUT(done,10000);QCOMPARE(run.state(),JobState::Cancelled);QVERIFY(!QFileInfo::exists(run.resultPath()));cleanup(run);}
    void hostCrashClosesEveryRank(){
        RunController run(nullptr,options(2,"mpi_hang_fixture.exe"));bool done=false;run.done=[&](bool ok,const QString&){QVERIFY(!ok);done=true;};run.start(request());auto folder=QFileInfo(run.requestPath()).absolutePath();QTRY_VERIFY_WITH_TIMEOUT(QFileInfo::exists(folder+"/rank-0.pid")&&QFileInfo::exists(folder+"/rank-1.pid"),10000);vector<HANDLE> processes;for(int rank=0;rank<2;++rank){QFile file(folder+QString("/rank-%1.pid").arg(rank));QVERIFY(file.open(QIODevice::ReadOnly));auto handle=OpenProcess(SYNCHRONIZE,FALSE,file.readAll().toUInt());QVERIFY(handle);processes.push_back(handle);}run.findChild<QProcess*>("thermalSolverProcess")->kill();QTRY_VERIFY_WITH_TIMEOUT(done,10000);QCOMPARE(run.state(),JobState::Failed);for(auto handle:processes){QCOMPARE(WaitForSingleObject(handle,3000),DWORD(WAIT_OBJECT_0));CloseHandle(handle);}QVERIFY(!QFileInfo::exists(run.resultPath()));cleanup(run);
    }
    void cancellationStopsEveryHungRank(){
        RunController run(nullptr,options(2,"mpi_hang_fixture.exe"));bool done=false;run.done=[&](bool ok,const QString&){QVERIFY(!ok);done=true;};run.start(request());auto folder=QFileInfo(run.requestPath()).absolutePath();QTRY_VERIFY_WITH_TIMEOUT(QFileInfo::exists(folder+"/rank-0.pid")&&QFileInfo::exists(folder+"/rank-1.pid"),10000);
        vector<HANDLE> processes;for(int rank=0;rank<2;++rank){QFile file(folder+QString("/rank-%1.pid").arg(rank));QVERIFY(file.open(QIODevice::ReadOnly));auto handle=OpenProcess(SYNCHRONIZE,FALSE,file.readAll().toUInt());QVERIFY(handle);processes.push_back(handle);}run.cancel();QCOMPARE(run.state(),JobState::Cancelling);QVERIFY(!done);QTRY_VERIFY_WITH_TIMEOUT(done,10000);QCOMPARE(run.state(),JobState::Cancelled);for(auto handle:processes){QCOMPARE(WaitForSingleObject(handle,0),DWORD(WAIT_OBJECT_0));CloseHandle(handle);}QVERIFY(!QFileInfo::exists(run.resultPath()));cleanup(run);
    }
};
QTEST_GUILESS_MAIN(MpiHostTests)
#include "mpi_host_tests.moc"
