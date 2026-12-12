#pragma once
#include "project_archive.hpp"
#include "lockingvalve/csv.hpp"
namespace csv_export {
struct Source {
    lockingvalve::CsvContext context;
    std::vector<BatchItem> items;
    std::string selected_run;
};
inline std::vector<lockingvalve::CsvRun> load(const Source& source,lockingvalve::CsvKind kind){
    std::vector<lockingvalve::CsvRun> runs;size_t bytes=0;
    for(const auto& item:source.items){
        lockingvalve::CsvRun run;run.request=item.request;run.state=job_state_name(item.state);run.message=item.message.toStdString();run.mpi=item.mpi;run.processes=item.processes;run.result_file=item.resultPath.toStdString();
        if(item.state==JobState::Completed){auto raw=project_archive::read(item.resultPath,128u*1024u*1024u-bytes);bytes+=raw.size();run.result_sha256=project_archive::digest(raw);run.result=project_archive::parse(raw);
            if(kind==lockingvalve::CsvKind::ControlPoints){auto path=QFileInfo(item.resultPath).absolutePath()+"/control-points.json";if(QFile::exists(path))run.points=lockingvalve::decode_points(run.result,project_archive::parse(project_archive::read(path,1024*1024)));}}
        runs.push_back(std::move(run));
    }return runs;
}
inline lockingvalve::CsvStats save(const QString& path,lockingvalve::CsvKind kind,const Source& source,size_t max_rows=1000000,size_t max_bytes=512u*1024u*1024u){
    auto resolved=[](const QString& value){QFileInfo info(value);auto canonical=info.canonicalFilePath();return canonical.isEmpty()?QDir::cleanPath(info.absoluteFilePath()):canonical;};
    auto target=resolved(path);
    for(const auto& item:source.items){QStringList protectedFiles={item.resultPath,item.requestPath,item.snapshotPath,item.journalPath};if(!item.resultPath.isEmpty()){auto dir=QFileInfo(item.resultPath).absolutePath();protectedFiles<<dir+"/control-points.json"<<dir+"/metrics.json"<<dir+"/constraints.json";}
        for(const auto& input:protectedFiles)if(!input.isEmpty()){
#ifdef Q_OS_WIN
            bool same=target.compare(resolved(input),Qt::CaseInsensitive)==0;
#else
            bool same=target==resolved(input);
#endif
            if(same)throw std::invalid_argument("Выберите другой путь: CSV не должен заменять исходный файл расчёта");
        }
    }
    auto runs=load(source,kind);QSaveFile file(path);file.setDirectWriteFallback(false);
    if(!file.open(QIODevice::WriteOnly))throw std::runtime_error("Не удалось создать временный CSV. Предыдущий файл сохранён");
    auto stats=lockingvalve::write_csv(kind,source.context,runs,[&](std::string_view bytes){if(file.write(bytes.data(),qint64(bytes.size()))!=qint64(bytes.size()))throw std::runtime_error("Ошибка записи CSV. Предыдущий файл сохранён");},max_rows,max_bytes);
    if(!file.commit())throw std::runtime_error("Не удалось заменить CSV. Предыдущий файл сохранён");return stats;
}
}
