// Подготавливает общие тестовые данные для проверки разных видов CSV. Позволяет повторить выгрузку
// на одних и тех же входах.

#pragma once
#include "../src/gui/csv_export.hpp"
#include "ranking_fixture.hpp"
// Корневой каталог передаёт тест, чтобы записи разных запусков не пересекались.
inline csv_export::Source csvFixture(const QString& root){
    using namespace std;
    csv_export::Source source;source.context={"csv-fixture","2026-11-29T20:00:00Z","csv-batch","completed",true};auto inputs=ranking_fixture::inputs();
    for(size_t i=0;i<inputs.size();++i){auto q=inputs[i].request;for(auto& mode:q.project.modes)mode.name+=" ,\"режим\"";q.project.modes[0].name="=1+2,\"режим\"\nвторая строка";q.project.modes[1].name="'исходное имя";q.project.evaluation.criteria[0].source="Источник, \"учебный\"\r\nне норматив";
        auto result=inputs[i].result;if(i==0)result["frames"][2]["temperature_c"][0]=nextafter(50.,51.);if(i==1){result["frames"][2]["temperature_c"]={10.,11.,12.,13.};result["frames"][3]["temperature_c"]={-5.,-4.,-3.,-2.};}
        auto dir=root+QString("/run-%1").arg(i);if(!QDir().mkpath(dir))throw runtime_error("Cannot create CSV fixture directory");BatchItem item;item.request=q;item.state=JobState::Completed;item.resultPath=dir+"/результат.json";
        QSaveFile file(item.resultPath);auto raw=QByteArray::fromStdString(result.dump(2));if(!file.open(QIODevice::WriteOnly)||file.write(raw)!=raw.size()||!file.commit())throw runtime_error("Cannot save CSV fixture result");
        if(i==0||i==2){vector<lockingvalve::ControlPoint> points;if(i==0){const auto& mesh=result.at("mesh");points={{"=1+2,\"точка\"",mesh.at("r_faces_m")[0],0.},{"'точка",mesh.at("r_centers_m")[1],mesh.at("z_centers_m")[1]}};}QSaveFile saved(dir+"/control-points.json");raw=QByteArray::fromStdString(lockingvalve::encode_points(result,points).dump(2));if(!saved.open(QIODevice::WriteOnly)||saved.write(raw)!=raw.size()||!saved.commit())throw runtime_error("Cannot save CSV fixture points");}
        source.items.push_back(item);
    }source.selected_run=source.items.front().request.run_id;return source;
}
inline void csvWriteFixtures(const QString& root){
    using namespace std;
    using namespace lockingvalve;auto complete=csvFixture(root);auto partial=complete;partial.context.batch_state="partial";partial.context.batch_complete=false;partial.items[1].state=JobState::Failed;partial.items[1].message="Ошибка, \"тестовая\"\r\nбез результата";partial.items[2].state=JobState::Cancelled;partial.items[2].message="Отменено";
    auto mpi=complete;mpi.items.resize(1);mpi.context.batch_id="csv-mpi-batch";mpi.items[0].mpi=true;mpi.items[0].processes=2;auto& mq=mpi.items[0].request;mq.project.demonstration=false;mq.project.template_id="blank-axisymmetric";mq.project.id+="-mpi-fixture";mq.run_id="csv-mpi-run";mq.input_revision="csv-mpi-revision";auto solved=solve_sequential(mq);auto result=encode_mpi_result(mq,solved,2);mpi.items[0].resultPath=root+"/mpi-result.json";QSaveFile file(mpi.items[0].resultPath);auto raw=QByteArray::fromStdString(result.dump(2));if(!file.open(QIODevice::WriteOnly)||file.write(raw)!=raw.size()||!file.commit())throw runtime_error("Cannot save MPI CSV fixture");
    Json manifest=Json::object();
    auto write=[&](const char* name,const csv_export::Source& source){Json runs=Json::array();for(const auto& run:csv_export::load(source,CsvKind::ControlPoints))runs.push_back({{"request",encode_request(run.request)},{"state",run.state},{"message",run.message},{"result_file",run.result_file},{"result_sha256",run.result_sha256},{"result",run.result},{"mpi",run.mpi},{"processes",run.processes},{"points",run.points?encode_points(run.result,*run.points):Json(nullptr)}});
        manifest[name]={{"context",{{"export_id",source.context.export_id},{"exported_at_utc",source.context.exported_at_utc},{"batch_id",source.context.batch_id},{"batch_state",source.context.batch_state},{"batch_complete",source.context.batch_complete}}},{"runs",runs}};
        for(auto kind:{CsvKind::Summary,CsvKind::Field,CsvKind::ControlPoints})csv_export::save(root+"/"+name+"-"+csv_kind_name(kind)+".csv",kind,source);
    };write("complete",complete);write("partial",partial);write("mpi",mpi);
    QSaveFile saved(root+"/source.json");raw=QByteArray::fromStdString(manifest.dump(2));if(!saved.open(QIODevice::WriteOnly)||saved.write(raw)!=raw.size()||!saved.commit())throw runtime_error("Cannot save CSV audit source");
}
