// Собирает исходные данные, параметры расчёта, результаты и решения в один снимок проекта. При
// открытии проверяет целостность и связь записей.

#pragma once
#include "batch_controller.hpp"
#include "lockingvalve/decision.hpp"
#include "lockingvalve/comparison.hpp"
#include "lockingvalve/control_points.hpp"
#include <QCryptographicHash>
#include <QDateTime>
#include <QFileInfo>
#include <map>
#include <cmath>
#include <set>

namespace project_archive {
using namespace std;

using lockingvalve::Json;
constexpr size_t max_file_bytes=128u*1024u*1024u, max_result_bytes=64u*1024u*1024u;
inline void require(bool ok,const char* message){if(!ok)throw invalid_argument(message);}
inline void keys(const Json& value,initializer_list<const char*> fields){
    require(value.is_object()&&value.size()==fields.size(),"Неизвестные или отсутствующие поля снимка");
    for(auto field:fields)require(value.contains(field),"Неизвестные или отсутствующие поля снимка");
}
inline Json parse(const string& bytes){
    require(bytes.size()<=max_file_bytes,"Снимок превышает 128 МиБ");vector<set<string>> seen;
    return Json::parse(bytes,[&](int depth,Json::parse_event_t event,Json& value){
        require(depth<=128,"Слишком глубокая вложенность снимка");
        if(event==Json::parse_event_t::object_start)seen.emplace_back();
        if(event==Json::parse_event_t::key)require(seen.back().insert(value.get<string>()).second,"Повторное поле JSON");
        if(event==Json::parse_event_t::object_end)seen.pop_back();return true;
    });
}
inline string digest(const string& bytes){return QCryptographicHash::hash(QByteArray::fromStdString(bytes),QCryptographicHash::Sha256).toHex().toStdString();}
inline string read(const QString& path,size_t limit){
    QFile file(path);require(file.open(QIODevice::ReadOnly),"Не удалось открыть связанный файл");
    require(file.size()>=0&&quint64(file.size())<=limit,"Связанный файл превышает допустимый размер");
    auto data=file.read(qint64(limit)+1);require(file.error()==QFileDevice::NoError&&size_t(data.size())<=limit,"Ошибка чтения или превышен размер файла");return data.toStdString();
}
struct Source {
    lockingvalve::Project project;
    Json numerical,batch,ranking=nullptr,decisions=lockingvalve::new_decision_journal(),comparison=nullptr;
    vector<BatchItem> items;
    std::map<string,Json> environments;
};
inline Json numerical(size_t nr,size_t nz,double duration,double step,double interval,int processes){
    return {{"radial_cells",nr},{"axial_cells",nz},{"duration_s",duration},{"max_step_s",step},{"output_interval_s",interval},{"mpi_processes",processes}};
}
inline Json journalForProject(const Json& journal,const string& project){
    lockingvalve::validate_decision_journal(journal);auto filtered=lockingvalve::new_decision_journal();
    for(const auto& event:journal.at("events")){
        if(event.at("kind")=="confirmed"){
            if(event.at("record").at("project_id")==project){filtered["events"].push_back(event);filtered["current_decision_id"]=event.at("record").at("decision_id");}
            else if(!filtered.at("current_decision_id").is_null())filtered=lockingvalve::invalidate_decision(filtered,"Выбран другой проект",event.at("record").at("confirmed_at_utc"));
        }else if(event.at("decision_id")==filtered.at("current_decision_id")){filtered["events"].push_back(event);filtered["current_decision_id"]=nullptr;}
    }
    lockingvalve::validate_decision_journal(filtered);return filtered;
}
inline const Json& findRun(const Json& archive,const Json& id){
    for(const auto& run:archive.at("runs"))if(run.at("request").at("run_id")==id)return run;
    throw invalid_argument("Потеряна связь с сохраненным запуском");
}
inline vector<lockingvalve::RankingInput> rankingInputs(const Json& archive,const Json& ranking){
    require(ranking.at("rows").is_array()&&ranking.at("rows").size()<=64,"Неверный размер сравнения");vector<lockingvalve::RankingInput> inputs;
    for(const auto& row:ranking.at("rows")){
        const auto& run=findRun(archive,row.at("run_id"));lockingvalve::RankingInput input;
        input.request=lockingvalve::decode_request(run.at("request"));input.state=run.at("state");input.message=run.at("message");
        input.result_file=run.at("result_file");if(!run.at("result_sha256").is_null())input.result_sha256=run.at("result_sha256");
        input.mpi=run.at("implementation")=="mpi";input.processes=run.at("processes");
        if(!run.at("result_text").is_null())input.result=parse(run.at("result_text").get<string>());
        inputs.push_back(std::move(input));
    }return inputs;
}
// Восстанавливаем рейтинг из сохранённых данных и сверяем его с записью в снимке.
inline void validateRanking(const Json& archive,const Json& ranking){
    auto expected=ranking;require(expected.at("batch_id").is_string()&&!expected.at("batch_id").get<string>().empty(),"Не указан пакет сравнения");expected.erase("batch_id");
    auto inputs=rankingInputs(archive,ranking);require(lockingvalve::encode_ranking(lockingvalve::rank_modes(inputs,ranking.at("policy")))==expected,"Сравнение не соответствует сохраненным результатам");
}
inline void validate(const Json& archive){
    keys(archive,{"format","schema_version","snapshot_id","created_at_utc","app_version","purpose","project","numerical","batch","runs","ranking","decisions","comparison"});
    require(archive.at("format")=="lockingvalve-project-snapshot"&&archive.at("schema_version").is_number_integer()&&archive.at("schema_version")==1&&archive.at("app_version")=="mvp-archive-1"&&archive.at("purpose")=="review-only-no-automatic-rerun","Неподдерживаемый формат снимка");
    require(archive.at("snapshot_id").is_string()&&!archive.at("snapshot_id").get<string>().empty(),"Не указан идентификатор снимка");
    lockingvalve::validate_utc_timestamp(archive.at("created_at_utc"));auto project=lockingvalve::decode(archive.at("project"));
    const auto& settings=archive.at("numerical");keys(settings,{"radial_cells","axial_cells","duration_s","max_step_s","output_interval_s","mpi_processes"});
    for(auto key:{"radial_cells","axial_cells","mpi_processes"})require(settings.at(key).is_number_integer()&&settings.at(key)>=1&&settings.at(key)<=1024,"Неверные численные настройки снимка");
    require(settings.at("radial_cells").get<size_t>()<=1000000/settings.at("axial_cells").get<size_t>()&&settings.at("mpi_processes")<=64,"Неверная сетка или число процессов");
    for(auto key:{"duration_s","max_step_s","output_interval_s"})require(settings.at(key).is_number()&&isfinite(settings.at(key).get<double>())&&settings.at(key)>0,"Неверные временные настройки снимка");
    require(archive.at("runs").is_array()&&archive.at("runs").size()<=256,"Слишком много запусков в снимке");
    set<string> ids;size_t bytes=0;
    for(const auto& run:archive.at("runs")){
        keys(run,{"request","state","message","implementation","processes","result_file","result_sha256","result_text","control_points","environment","journal"});
        auto q=lockingvalve::decode_request(run.at("request"));require(q.project.id==project.id&&ids.insert(q.run_id).second,"Чужой проект или повторный запуск в снимке");
        require(run.at("message").is_string()&&run.at("result_file").is_string(),"Неверные сведения о запуске");
        bool mpi=run.at("implementation")=="mpi";require((mpi||run.at("implementation")=="sequential")&&run.at("processes").is_number_integer(),"Неизвестная реализация");
        require(run.at("processes")>=1&&run.at("processes")<=64,"Неверное число процессов запуска");int p=run.at("processes");require(!mpi?p==1:size_t(p)<=(q.project.fem?q.nz+1:q.nr),"Неверное число процессов запуска");
        if(run.at("state")=="completed"){
            require(run.at("result_text").is_string()&&!run.at("result_file").get<string>().empty(),"Отсутствует завершенный результат");
            const auto& raw=run.at("result_text").get_ref<const string&>();bytes+=raw.size();require(bytes<=max_result_bytes,"Результаты превышают 64 МиБ");
            require(run.at("result_sha256")==digest(raw),"Контрольная сумма результата не совпала");auto result=parse(raw);
            if(mpi)lockingvalve::validate_mpi_result(q,result,p);else lockingvalve::validate_result(q,result);
            (void)lockingvalve::analyze_metrics(result);
            if(!run.at("control_points").is_null())(void)lockingvalve::decode_points(result,run.at("control_points"));
        }else require((run.at("state")=="failed"||run.at("state")=="cancelled")&&run.at("result_text").is_null()&&run.at("result_sha256").is_null()&&run.at("control_points").is_null(),"Незавершенный запуск нельзя выдавать за результат");
        if(!run.at("journal").is_null()){
            const auto& log=run.at("journal");require(log.at("format")=="lockingvalve-job-log"&&log.at("schema_version")==1&&log.at("run_id")==q.run_id&&log.at("input_revision")==q.input_revision,"Журнал относится к другому заданию");
        }
        require(run.at("environment").is_null()||run.at("environment").is_object(),"Неверное описание среды");
    }
    const auto& batch=archive.at("batch");keys(batch,{"batch_id","state","run_ids"});require(batch.at("run_ids").is_array()&&batch.at("run_ids").size()<=64,"Неверный пакет снимка");
    if(batch.at("run_ids").empty())require(batch.at("batch_id").is_null()&&batch.at("state")=="idle","Неверный пустой пакет");
    else{
        require(batch.at("batch_id").is_string()&&!batch.at("batch_id").get<string>().empty(),"Не указан пакет");Json common=nullptr;set<string> selected,modes;size_t complete=0,failed=0;
        for(const auto& id:batch.at("run_ids")){const auto& run=findRun(archive,id);require(selected.insert(id.get<string>()).second,"Повторный запуск пакета");auto q=run.at("request");require(modes.insert(q.at("mode_id")).second,"Повторный режим пакета");q.erase("run_id");q.erase("mode_id");q["execution"]={{"implementation",run.at("implementation")},{"processes",run.at("processes")}};if(common.is_null())common=q;else require(common==q,"Различаются общие входы пакета");complete+=run.at("state")=="completed";failed+=run.at("state")=="failed";}
        string state=complete==selected.size()?"completed":complete?"partial":failed?"failed":"cancelled";require(batch.at("state")==state,"Статус пакета не соответствует результатам");
    }
    if(!archive.at("ranking").is_null()){
        const auto& ranking=archive.at("ranking");require(ranking.at("batch_id")==batch.at("batch_id"),"Сравнение относится к другому пакету");
        Json ordered=Json::array();for(const auto& row:ranking.at("rows"))ordered.push_back(row.at("run_id"));require(ordered==batch.at("run_ids"),"Состав сравнения отличается от пакета");validateRanking(archive,ranking);
    }
    lockingvalve::validate_decision_journal(archive.at("decisions"));
    for(const auto& event:archive.at("decisions").at("events"))if(event.at("kind")=="confirmed"){
        const auto& record=event.at("record");require(record.at("project_id")==project.id,"Решение относится к другому проекту");validateRanking(archive,record.at("ranking_snapshot"));
        const auto& run=findRun(archive,record.at("run_id"));require(record.at("result_sha256")==run.at("result_sha256")&&record.at("result_file")==run.at("result_file"),"Потерян результат решения");
        if(record.at("decision_id")==archive.at("decisions").at("current_decision_id")){
            require(record.at("ranking_snapshot")==archive.at("ranking")&&run.at("request").at("project")==archive.at("project"),"Текущее решение не относится к сохраненным входам");
            auto q=lockingvalve::decode_request(run.at("request"));require(q.nr==settings.at("radial_cells")&&q.nz==settings.at("axial_cells")&&q.duration_s==settings.at("duration_s")&&q.max_step_s==settings.at("max_step_s")&&q.output_interval_s==settings.at("output_interval_s"),"Настройки текущего решения изменились");
        }
    }
    if(!archive.at("comparison").is_null()){
        auto saved=archive.at("comparison");const auto& a=findRun(archive,saved.at("sequential").at("request").at("run_id"));const auto& b=findRun(archive,saved.at("mpi").at("request").at("run_id"));
        require(a.at("state")=="completed"&&b.at("state")=="completed"&&a.at("implementation")=="sequential"&&b.at("implementation")=="mpi","Нет результатов сравнения реализаций");
        require(saved.at("files")==Json{{"sequential_result",a.at("result_file")},{"mpi_result",b.at("result_file")}},"Ссылки сравнения не совпадают");lockingvalve::validate_utc_timestamp(saved.at("created_utc"));saved.erase("created_utc");saved.erase("files");
        auto expected=lockingvalve::compare_results(lockingvalve::decode_request(a.at("request")),parse(a.at("result_text").get<string>()),lockingvalve::decode_request(b.at("request")),parse(b.at("result_text").get<string>()),b.at("processes"),saved.at("environment"));require(saved==expected,"Протокол сравнения не соответствует полям");
    }
}
inline BatchItem itemFromRow(const Json& row){
    BatchItem item;item.request=lockingvalve::decode_request(row.at("constraints").at("request"));auto state=row.at("source_state").get<string>();
    item.state=state=="completed"?JobState::Completed:state=="failed"?JobState::Failed:JobState::Cancelled;
    require(state=="completed"||state=="failed"||state=="cancelled","Пакет еще выполняется");item.mpi=row.at("execution").at("implementation")=="mpi";item.processes=row.at("execution").at("processes");item.resultPath=QString::fromStdString(row.at("result_file"));
    string prefix="Расчет не завершен успешно: "+state+"; ";auto reason=row.at("reason").get<string>();if(reason.rfind(prefix,0)==0)item.message=QString::fromStdString(reason.substr(prefix.size()));return item;
}
// Включаем содержимое результатов в архив, чтобы его можно было открыть на другом компьютере.
inline Json capture(const Source& source){
    std::map<string,BatchItem> items;for(const auto& item:source.items)if(item.request.project.id==source.project.id)items[item.request.run_id]=item;
    auto collect=[&](const Json& ranking){if(ranking.is_null())return;for(const auto& row:ranking.at("rows")){auto item=itemFromRow(row);auto old=items.find(item.request.run_id);if(old==items.end())items.emplace(item.request.run_id,std::move(item));else require(lockingvalve::encode_request(old->second.request)==lockingvalve::encode_request(item.request)&&old->second.resultPath==item.resultPath&&old->second.state==item.state,"Противоречивые сведения о запуске");}};
    collect(source.ranking);for(const auto& event:source.decisions.at("events"))if(event.at("kind")=="confirmed")collect(event.at("record").at("ranking_snapshot"));
    Json runs=Json::array();size_t bytes=0;require(items.size()<=256,"Слишком много запусков в снимке");
    vector<string> order=source.batch.at("run_ids").get<vector<string>>();
    for(const auto& [id,item]:items)if(std::find(order.begin(),order.end(),id)==order.end())order.push_back(id);
    for(const auto& id:order){const auto& item=items.at(id);
        Json run={{"request",lockingvalve::encode_request(item.request)},{"state",job_state_name(item.state)},{"message",item.message.toStdString()},{"implementation",item.mpi?"mpi":"sequential"},{"processes",item.processes},{"result_file",item.resultPath.toStdString()},{"result_sha256",nullptr},{"result_text",nullptr},{"control_points",nullptr},{"environment",nullptr},{"journal",nullptr}};
        if(item.state==JobState::Completed){auto raw=read(item.resultPath,max_result_bytes-bytes);bytes+=raw.size();run["result_sha256"]=digest(raw);auto result=parse(raw);run["result_text"]=std::move(raw);auto points=QFileInfo(item.resultPath).absolutePath()+"/control-points.json";if(QFile::exists(points))run["control_points"]=parse(read(points,1024*1024));}
        if(!item.journalPath.isEmpty()&&QFile::exists(item.journalPath))run["journal"]=parse(read(item.journalPath,4*1024*1024));
        auto environment=source.environments.find(id);if(environment!=source.environments.end())run["environment"]=environment->second;runs.push_back(std::move(run));
    }
    Json archive={{"format","lockingvalve-project-snapshot"},{"schema_version",1},{"snapshot_id",QUuid::createUuid().toString(QUuid::WithoutBraces).toStdString()},{"created_at_utc",QDateTime::currentDateTimeUtc().toString("yyyy-MM-dd'T'HH:mm:ss'Z'").toStdString()},{"app_version","mvp-archive-1"},{"purpose","review-only-no-automatic-rerun"},{"project",lockingvalve::encode(source.project)},{"numerical",source.numerical},{"batch",source.batch},{"runs",std::move(runs)},{"ranking",source.ranking},{"decisions",source.decisions},{"comparison",source.comparison}};validate(archive);return archive;
}
inline void save(const Json& archive,const QString& path){
    validate(archive);auto payload=QByteArray::fromStdString(archive.dump());require(size_t(payload.size())<=max_file_bytes,"Снимок превышает 128 МиБ");
    QSaveFile file(path);file.setDirectWriteFallback(false);require(file.open(QIODevice::WriteOnly)&&file.write(payload)==payload.size()&&file.commit(),"Не удалось сохранить снимок. Предыдущая копия не заменена");
}
inline Json open(const QString& path){auto archive=parse(read(path,max_file_bytes));validate(archive);return archive;}
}
