// Проверяет обмен сообщениями между приложением и запущенным MPI-решателем, получение результата и
// обработку неудачного запуска.

#include "lockingvalve/mpi_solver.hpp"
#include "lockingvalve/comparison.hpp"
#include <QSysInfo>
#include <QThread>
#include <QDateTime>
#include <QtTest>
#include <QProcess>
#include <QTemporaryDir>
using namespace std;

using namespace lockingvalve;
class MpiProcessTests:public QObject {
    Q_OBJECT
    static SolverRequest request(){auto p=demo_project();apply_teaching_conditions(p);return {p,p.modes[0].id,"mpi-process","mpi-revision",7,9,123,10,13};}
    static QStringList args(int processes,const QString& input,const QString& output,const QString& cancel){return {"-n",QString::number(processes),QCoreApplication::applicationDirPath()+"/lockingvalve_mpi" LV_EXE_SUFFIX,input,output,cancel};}
    static bool save(const QString& filename,const Json& j){QFile file(filename);return file.open(QIODevice::WriteOnly)&&file.write(QByteArray::fromStdString(j.dump()))>0;}
    static bool writeProtocol(const SolverRequest& q,const Json& mpi,int processes){
        auto sq=q;sq.run_id="reference-"+q.run_id;auto seq=encode_result(sq,solve_sequential(sq));
#ifdef _MSC_FULL_VER
        string compiler="MSVC "+to_string(_MSC_FULL_VER);
#else
        string compiler=__VERSION__;
#endif
        Json environment={{"os",QSysInfo::prettyProductName().toStdString()},{"architecture",QSysInfo::currentCpuArchitecture().toStdString()},{"logical_processors",max(1,QThread::idealThreadCount())},{"compiler",compiler},{"build","Release"}};
        auto protocol=compare_results(sq,seq,q,mpi,processes,environment);protocol["created_utc"]=QDateTime::currentDateTimeUtc().toString(Qt::ISODate).toStdString();return save(QCoreApplication::applicationDirPath()+QString("/comparison-mpi-%1.json").arg(processes),protocol);
    }
private slots:
    void actualWorker_data(){QTest::addColumn<int>("processes");QTest::newRow("one")<<1;QTest::newRow("two")<<2;QTest::newRow("four")<<4;}
    void actualWorker(){
        QFETCH(int,processes);QTemporaryDir directory;QVERIFY(directory.isValid());auto folder=directory.filePath(QString::fromUtf8("Прогрев MPI"));QVERIFY(QDir().mkpath(folder));auto input=folder+"/request.json",output=folder+"/field.json",cancel=folder+"/cancel.flag";auto q=request();QVERIFY(save(input,encode_request(q)));QProcess worker;worker.start(QString::fromUtf8(MPIEXEC_PATH),args(processes,input,output,cancel));QVERIFY(worker.waitForFinished(15000));QVERIFY2(worker.exitCode()==0,worker.readAllStandardError().constData());QFile file(output);QVERIFY(file.open(QIODevice::ReadOnly));auto j=Json::parse(file.readAll().toStdString());validate_mpi_result(q,j,processes);auto sequential=encode_result(q,solve_sequential(q));QCOMPARE(j.at("mesh"),sequential.at("mesh"));QCOMPARE(j.at("frames"),sequential.at("frames"));auto lines=worker.readAllStandardOutput().split('\n');int completed=0;for(auto& line:lines)if(!line.trimmed().isEmpty()){auto event=Json::parse(line.toStdString());QCOMPARE(event.at("run_id"),Json(q.run_id));completed+=event.at("state")=="completed";}QCOMPARE(completed,1);QVERIFY(writeProtocol(q,j,processes));
    }
    // После отмены незавершённое температурное поле нельзя выдавать за готовый результат.
    void cooperativeCancellationPublishesNoField(){
        QTemporaryDir directory;auto input=directory.filePath("request.json"),output=directory.filePath("field.json"),cancel=directory.filePath("cancel.flag");auto q=request();q.nr=q.nz=128;q.duration_s=600;q.output_interval_s=600;QVERIFY(save(input,encode_request(q)));QProcess worker;QByteArray events;bool requested=false;connect(&worker,&QProcess::readyReadStandardOutput,this,[&]{events+=worker.readAllStandardOutput();if(!requested&&events.contains("running")){QFile flag(cancel);if(flag.open(QIODevice::WriteOnly)){flag.write("cancel\n");requested=true;}}});worker.start(QString::fromUtf8(MPIEXEC_PATH),args(2,input,output,cancel));QTRY_COMPARE_WITH_TIMEOUT(worker.state(),QProcess::NotRunning,15000);events+=worker.readAllStandardOutput();QVERIFY(requested);QVERIFY(worker.exitCode()!=0);QVERIFY(events.contains("cancelled"));QVERIFY(!events.contains("completed"));QVERIFY(!QFileInfo::exists(output));QVERIFY(QFileInfo::exists(input));
    }
    void invalidInputDoesNotPublishResult(){
        QTemporaryDir directory;auto input=directory.filePath("request.json"),output=directory.filePath("field.json"),cancel=directory.filePath("cancel.flag");auto j=encode_request(request());j["model"]="unknown-model";QVERIFY(save(input,j));QProcess worker;worker.start(QString::fromUtf8(MPIEXEC_PATH),args(2,input,output,cancel));QVERIFY(worker.waitForFinished(15000));QVERIFY(worker.exitCode()!=0);QVERIFY(!QFileInfo::exists(output));QVERIFY(!worker.readAllStandardError().isEmpty());
    }
};
QTEST_GUILESS_MAIN(MpiProcessTests)
#include "mpi_process_tests.moc"
