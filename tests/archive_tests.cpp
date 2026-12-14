// Проверяет сохранение и чтение снимка проекта с результатами, связи между запусками и отказ при
// повреждённых данных.

#include "../src/gui/project_archive.hpp"
#include "ranking_fixture.hpp"
#include <QtTest>
#ifdef Q_OS_WIN
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif
using namespace std;

using namespace project_archive;
class ArchiveTests:public QObject {
    Q_OBJECT
    static Source source(QTemporaryDir& directory){
        Source s;auto inputs=ranking_fixture::inputs();s.project=inputs.front().request.project;
        s.numerical=numerical(2,2,180,1,60,4);s.batch={{"batch_id","archive-batch"},{"state","completed"},{"run_ids",Json::array()}};
        for(size_t i=0;i<inputs.size();++i){auto& input=inputs[i];BatchItem item;item.request=input.request;item.state=JobState::Completed;item.resultPath=directory.filePath(QString("result-%1.json").arg(i));QFile file(item.resultPath);if(!file.open(QIODevice::WriteOnly))qFatal("Cannot create archive fixture");file.write(QByteArray::fromStdString(input.result.dump(2)));file.close();s.batch["run_ids"].push_back(item.request.run_id);s.items.push_back(item);}
        auto partial=capture(s);vector<lockingvalve::RankingInput> loaded;for(const auto& item:s.items){lockingvalve::RankingInput in;in.request=item.request;in.state="completed";in.result_file=item.resultPath.toStdString();auto raw=read(item.resultPath,max_result_bytes);in.result_sha256=digest(raw);in.result=parse(raw);loaded.push_back(in);}
        s.ranking=lockingvalve::encode_ranking(lockingvalve::rank_modes(loaded,lockingvalve::time_margin_order));s.ranking["batch_id"]="archive-batch";
        auto record=lockingvalve::make_decision(loaded,s.ranking,inputs[2].request.run_id,"Archive test engineer","2026-11-29T20:00:00Z","archive-decision");s.decisions=lockingvalve::append_decision(s.decisions,record);return s;
    }
private slots:
    void portableRoundTripPreservesRawBytesInputsAndDecision(){
        QTemporaryDir directory;auto s=source(directory);auto archive=capture(s);auto path=directory.filePath("project.lvsnapshot");save(archive,path);auto restored=open(path);QCOMPARE(restored,archive);
        QCOMPARE(restored.at("project"),lockingvalve::encode(s.project));QCOMPARE(restored.at("numerical"),s.numerical);QCOMPARE(restored.at("decisions"),s.decisions);
        QCOMPARE(restored.at("runs").size(),s.items.size());for(const auto& item:s.items){auto run=findRun(restored,item.request.run_id);QCOMPARE(run.at("request"),lockingvalve::encode_request(item.request));QCOMPARE(run.at("result_text"),Json(read(item.resultPath,max_result_bytes)));QVERIFY(QFile::remove(item.resultPath));}
        // Для открытия достаточно данных внутри архива, даже если все исходные результаты удалены.
        QCOMPARE(open(path),archive);QCOMPARE(archive.at("decisions").at("current_decision_id"),Json("archive-decision"));
    }
    // Изменение байтов вложенного файла должно обнаруживаться при проверке снимка.
    void changedBytesOrBindingsAreRejectedBeforeReplacingSuccessfulCopy(){
        QTemporaryDir directory;auto s=source(directory);auto path=directory.filePath("good.lvsnapshot");auto archive=capture(s);save(archive,path);auto successful=read(path,max_file_bytes);
        auto bad=archive;bad["runs"][0]["result_text"]=bad["runs"][0]["result_text"].get<string>()+" ";QVERIFY_THROWS_EXCEPTION(invalid_argument,save(bad,path));QCOMPARE(read(path,max_file_bytes),successful);
        bad=archive;auto raw=bad["runs"][0]["result_text"].get<string>();auto result=parse(raw);result["input_revision"]="other";raw=result.dump();bad["runs"][0]["result_text"]=raw;bad["runs"][0]["result_sha256"]=digest(raw);QVERIFY_THROWS_EXCEPTION(invalid_argument,validate(bad));
        bad=archive;bad["runs"][0]["request"]["project"]["material"]["source"]="changed";QVERIFY_THROWS_EXCEPTION(invalid_argument,validate(bad));
        bad=archive;bad["decisions"]["events"][0]["record"]["run_id"]="missing";QVERIFY_THROWS_EXCEPTION(invalid_argument,validate(bad));
        bad=archive;bad["ranking"]["rows"][0]["margins"]["temperature_c"]=12345;QVERIFY_THROWS_EXCEPTION(invalid_argument,validate(bad));
        QFile changed(s.items[0].resultPath);QVERIFY(changed.open(QIODevice::Append));changed.write(" ");changed.close();QVERIFY_THROWS_EXCEPTION(invalid_argument,capture(s));QCOMPARE(read(path,max_file_bytes),successful);
    }
    void atomicFailureKeepsPreviousBytesAndCanRetry(){
        QTemporaryDir directory;auto s=source(directory);auto archive=capture(s);auto path=directory.filePath("good.lvsnapshot");save(archive,path);auto bytes=read(path,max_file_bytes);
        // Запрещаем замену предыдущей копии без изменения прав доступа.
#ifdef Q_OS_WIN
        auto name=path.toStdWString();HANDLE held=CreateFileW(name.c_str(),GENERIC_READ,FILE_SHARE_READ,nullptr,OPEN_EXISTING,FILE_ATTRIBUTE_NORMAL,nullptr);QVERIFY(held!=INVALID_HANDLE_VALUE);
        bool rejected=false;try{save(archive,path);}catch(const exception&){rejected=true;}CloseHandle(held);QVERIFY(rejected);QCOMPARE(read(path,max_file_bytes),bytes);
#endif
        auto missing=directory.filePath("missing/project.lvsnapshot");QVERIFY_THROWS_EXCEPTION(invalid_argument,save(archive,missing));QCOMPARE(read(path,max_file_bytes),bytes);
        auto occupied=directory.filePath("occupied.lvsnapshot");QVERIFY(QDir().mkdir(occupied));QVERIFY_THROWS_EXCEPTION(invalid_argument,save(archive,occupied));QCOMPARE(read(path,max_file_bytes),bytes);
        QDir().mkpath(QFileInfo(missing).absolutePath());save(archive,missing);QCOMPARE(open(missing),archive);QCOMPARE(read(path,max_file_bytes),bytes);
        auto newer=archive;newer["snapshot_id"]="replacement";save(newer,path);QCOMPARE(open(path),newer);
    }
    void rejectsMalformedUnknownDuplicateAndOversizedInput(){
        QTemporaryDir directory;auto s=source(directory);auto archive=capture(s);auto path=directory.filePath("bad.lvsnapshot");
        auto write=[&](const string& raw){QFile file(path);if(!file.open(QIODevice::WriteOnly))qFatal("Cannot write malformed fixture");file.write(QByteArray::fromStdString(raw));};
        auto bad=archive;bad["schema_version"]=99;write(bad.dump());QVERIFY_THROWS_EXCEPTION(invalid_argument,open(path));
        bad=archive;bad["foreign"]=true;QVERIFY_THROWS_EXCEPTION(invalid_argument,validate(bad));
        write("{\"format\":1,\"format\":2}");QVERIFY_THROWS_EXCEPTION(invalid_argument,open(path));
        write("{broken");QVERIFY_THROWS_EXCEPTION(exception,open(path));
        bad=archive;bad["runs"].push_back(bad["runs"][0]);QVERIFY_THROWS_EXCEPTION(invalid_argument,validate(bad));
        bad=archive;bad["batch"]["run_ids"][0]="unknown";QVERIFY_THROWS_EXCEPTION(invalid_argument,validate(bad));
        QVERIFY_THROWS_EXCEPTION(invalid_argument,parse(string(130,'[')+"0"+string(130,']')));
        QFile large(path);QVERIFY(large.open(QIODevice::WriteOnly));QVERIFY(large.resize(qint64(max_file_bytes)+1));large.close();QVERIFY_THROWS_EXCEPTION(invalid_argument,open(path));
    }
    void draftAndPartialPackageKeepNullResultsAndOldSnapshot(){
        QTemporaryDir directory;Source empty;empty.project=lockingvalve::new_project("Draft");empty.numerical=numerical(32,48,5400,1,60,4);empty.batch={{"batch_id",nullptr},{"state","idle"},{"run_ids",Json::array()}};auto draft=capture(empty);QVERIFY(draft.at("runs").empty());QVERIFY(draft.at("project").at("material").at("density_kg_m3").is_null());
        auto s=source(directory);auto original=s.items[0].request;s.ranking=nullptr;s.decisions=lockingvalve::new_decision_journal();s.items[1].state=JobState::Failed;s.items[1].message="Synthetic failure";s.items[2].state=JobState::Cancelled;s.items[3].state=JobState::Cancelled;s.batch["state"]="partial";s.project.material.source="Current form edited after calculation";s.numerical["radial_cells"]=3;
        auto partial=capture(s);QCOMPARE(partial.at("project"),lockingvalve::encode(s.project));QCOMPARE(findRun(partial,original.run_id).at("request"),lockingvalve::encode_request(original));
        const auto& failed=findRun(partial,s.items[1].request.run_id);QVERIFY(failed.at("result_text").is_null());QVERIFY(failed.at("result_sha256").is_null());QCOMPARE(failed.at("message"),Json("Synthetic failure"));
        s.items[1].state=JobState::Running;QVERIFY_THROWS_EXCEPTION(invalid_argument,capture(s));
    }
    void historyPullsPreviousBatchResultsAndChecksAllAlternatives(){
        QTemporaryDir directory;auto s=source(directory);auto original=s.decisions;auto old=s.items;s.decisions=lockingvalve::invalidate_decision(s.decisions,"New batch","2026-11-29T20:01:00Z");s.ranking=nullptr;s.batch={{"batch_id",nullptr},{"state","idle"},{"run_ids",Json::array()}};s.items.clear();
        auto archive=capture(s);QCOMPARE(archive.at("runs").size(),old.size());QCOMPARE(archive["decisions"]["events"][0],original["events"][0]);QVERIFY(archive["decisions"]["current_decision_id"].is_null());
        QVERIFY(QFile::remove(old[0].resultPath));QVERIFY_THROWS_EXCEPTION(invalid_argument,capture(s));
    }
    void controlPointsAndJobIdentityAreBoundToTheirRun(){
        QTemporaryDir directory;auto s=source(directory);auto archive=capture(s);auto& run=archive["runs"][0];auto result=parse(run["result_text"].get<string>());run["control_points"]=lockingvalve::encode_points(result,lockingvalve::default_points(result));validate(archive);
        run["control_points"]["run_id"]="other";QVERIFY_THROWS_EXCEPTION(invalid_argument,validate(archive));run["control_points"]=nullptr;
        run["journal"]={{"format","lockingvalve-job-log"},{"schema_version",1},{"run_id",run["request"]["run_id"]},{"input_revision",run["request"]["input_revision"]}};validate(archive);run["journal"]["input_revision"]="other";QVERIFY_THROWS_EXCEPTION(invalid_argument,validate(archive));
    }
    void mpiResultAndComparisonAreRestoredAndRecomputed(){
        QTemporaryDir directory;auto s=source(directory);auto sq=s.items[0].request;auto mq=sq;mq.run_id="archived-mpi-run";
        auto solved=lockingvalve::solve_sequential(mq);solved.compute_s=.5;auto result=lockingvalve::encode_mpi_result(mq,solved,2);
        BatchItem mpi;mpi.request=mq;mpi.mpi=true;mpi.processes=2;mpi.state=JobState::Completed;mpi.resultPath=directory.filePath("mpi-result.json");
        QFile file(mpi.resultPath);QVERIFY(file.open(QIODevice::WriteOnly));file.write(QByteArray::fromStdString(result.dump()));file.close();s.items.push_back(mpi);
        Json env={{"os","Synthetic test OS"},{"architecture","x64"},{"compiler","Synthetic compiler"},{"build","test"},{"logical_processors",4}};
        auto seq=parse(read(s.items[0].resultPath,max_result_bytes));s.comparison=lockingvalve::compare_results(sq,seq,mq,result,2,env);s.comparison["created_utc"]="2026-11-29T20:00:00Z";s.comparison["files"]={{"sequential_result",s.items[0].resultPath.toStdString()},{"mpi_result",mpi.resultPath.toStdString()}};
        auto archive=capture(s);auto path=directory.filePath("comparison.lvsnapshot");save(archive,path);QCOMPARE(open(path).at("comparison"),s.comparison);QCOMPARE(findRun(archive,mq.run_id).at("implementation"),Json("mpi"));
        archive["comparison"]["metric"]["value"]=999999;QVERIFY_THROWS_EXCEPTION(invalid_argument,validate(archive));
        archive=capture(s);auto& run=const_cast<Json&>(findRun(archive,mq.run_id));run["processes"]=1;QVERIFY_THROWS_EXCEPTION(invalid_argument,validate(archive));
    }
    void projectFilterRetainsOnlyItsOwnHistoryWithoutRevivingOldDecision(){
        QTemporaryDir first,second;auto a=source(first),b=source(second);QVERIFY(a.project.id!=b.project.id);
        auto other=b.decisions["events"][0]["record"];other["decision_id"]="other-project-decision";other["confirmed_at_utc"]="2026-11-29T20:02:00Z";
        auto combined=lockingvalve::append_decision(a.decisions,other);auto filtered=journalForProject(combined,a.project.id);lockingvalve::validate_decision_journal(filtered);
        QCOMPARE(filtered["events"].size(),size_t(2));QVERIFY(filtered["current_decision_id"].is_null());QCOMPARE(filtered["events"][0],a.decisions["events"][0]);
        auto onlyOther=journalForProject(combined,b.project.id);QCOMPARE(onlyOther["events"].size(),size_t(1));QCOMPARE(onlyOther["current_decision_id"],Json("other-project-decision"));
        auto none=journalForProject(combined,"unknown-project");QVERIFY(none["events"].empty());QVERIFY(none["current_decision_id"].is_null());
    }
};
QTEST_GUILESS_MAIN(ArchiveTests)
#include "archive_tests.moc"
