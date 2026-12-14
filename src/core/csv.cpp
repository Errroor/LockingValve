// Преобразует результаты в строки CSV. Формирует сводку по критериям, значения поля и ряды
// контрольных точек с единицами измерения.

#include "lockingvalve/csv.hpp"
#include "lockingvalve/heating_limits.hpp"
#include "lockingvalve/constraint_check.hpp"
#include "lockingvalve/decision.hpp"
#include <algorithm>
#include <charconv>
#include <cmath>
#include <limits>
#include <set>

namespace lockingvalve {
using namespace std;

namespace {
void require(bool ok,const char* message){if(!ok)throw invalid_argument(message);}
using Cells=vector<string>;
string text(string value){
    (void)Json(value).dump();require(value.find('\0')==string::npos,"CSV text contains a null byte");
    // Защищаем текстовые ячейки от выполнения формул при открытии в электронной таблице.
    auto first=value.find_first_not_of(" \t\r\n");
    bool guard=(!value.empty()&&(value.front()=='\''||static_cast<unsigned char>(value.front())<32))||
        (first!=string::npos&&string_view("=+-@").find(value[first])!=string_view::npos);
    string out="\"";if(guard)out+='\'';for(char c:value){out+=c;if(c=='\"')out+='\"';}return out+'\"';
}
string number(optional<double> value){
    if(!value)return {};
    require(isfinite(*value),"Non-finite CSV number");char buffer[64];
    auto result=to_chars(buffer,buffer+sizeof(buffer),*value,chars_format::general,numeric_limits<double>::max_digits10);
    require(result.ec==errc(),"Cannot format CSV number");return {buffer,result.ptr};
}
string integer(size_t value){return to_string(value);}
string boolean(bool value){return value?"true":"false";}
string line(const Cells& cells){string value;for(size_t i=0;i<cells.size();++i){if(i)value+=',';value+=cells[i];}return value+"\r\n";}
Cells headers(CsvKind kind,bool fem,bool constant){
    Cells h={"csv_schema_version","export_kind","text_encoding","export_id","exported_at_utc","batch_id","batch_state","batch_complete","project_id","mode_id","mode_name","run_id","input_revision","model","solver_version","demonstration","run_state","result_complete","implementation","processes","result_file","result_sha256","radial_cells","axial_cells","duration_s","max_step_s","output_interval_s","initial_temperature_c","physical_validation_checked"};
    h.insert(h.end(),{"project_schema_version","request_schema_version","result_schema_version"});if(fem)h.push_back("spatial_sampling");Cells extra;
    if(constant)h.insert(h.end(),{"heat_transfer_law","alpha_w_m2_k","template_id"});
    if(kind==CsvKind::Summary)extra={"row_kind","criteria_state","criteria_reason","target_state","target_reason","target_time_s","target_observed_until_s","peak_temperature_c","peak_difference_c","peak_heating_rate_c_min","criterion_quantity","criterion_unit","criterion_region","criterion_interval","criterion_start_s","criterion_end_s","criterion_equality","criterion_source","limit_value","fact_value","fact_time_s","excess_value","margin_value","first_violation_s","checked_samples","violated_samples","criterion_state","criterion_reason"};
    else if(kind==CsvKind::Field)extra={"row_kind","frame_index","time_s","radial_cell_index","axial_cell_index","r_m","z_m","temperature_c","reason"};
    else extra={"row_kind","frame_index","time_s","point_name","point_definition_source","r_requested_m","z_requested_m","radial_cell_index","axial_cell_index","r_cell_center_m","z_cell_center_m","temperature_c","heating_rate_c_min","reason"};
    h.insert(h.end(),extra.begin(),extra.end());if(fem)for(auto& name:h){if(name=="radial_cells")name="radial_divisions";if(name=="axial_cells")name="axial_divisions";if(name=="radial_cell_index")name="radial_node_index";if(name=="axial_cell_index")name="axial_node_index";if(name=="r_cell_center_m")name="r_reference_node_m";if(name=="z_cell_center_m")name="z_reference_node_m";}return h;
}
Cells metadata(CsvKind kind,const CsvContext& context,const CsvRun& run){
    const auto& q=run.request;string name;for(const auto& mode:q.project.modes)if(mode.id==q.mode_id)name=mode.name;
    bool complete=run.state=="completed";
    Cells cells={q.project.fem?"2":"1",text(q.project.fem?(kind==CsvKind::Summary?"summary-v2":kind==CsvKind::Field?"field-v2":"control-points-v2"):csv_kind_name(kind)),text("apostrophe-prefix-v1"),text(context.export_id),text(context.exported_at_utc),text(context.batch_id),text(context.batch_state),boolean(context.batch_complete),text(q.project.id),text(q.mode_id),text(name),text(q.run_id),text(q.input_revision),text(q.project.fem?fem_model:thermal_model),complete?text(run.result.at("solver_version")):text(""),boolean(q.project.demonstration),text(run.state),boolean(complete),text(run.mpi?"mpi":"sequential"),integer(size_t(run.processes)),text(run.result_file),text(run.result_sha256),integer(q.nr),integer(q.nz),number(q.duration_s),number(q.max_step_s),number(q.output_interval_s),number(q.project.initial_c),"false",q.project.fem?"5":"4","1",complete?(q.project.fem?"2":"1"):""};
    if(q.project.fem)cells.push_back(text("p1-nodes"));
    if(controlled(q.project)){
        for(const auto& mode:q.project.modes)if(mode.id==q.mode_id)
            cells.insert(cells.end(),{text("constant"),number(mode.transfer),text(q.project.template_id)});
    }
    return cells;
}
void validate(const CsvContext& context,const vector<CsvRun>& runs){
    require(!context.export_id.empty()&&!context.batch_id.empty(),"Missing CSV export or batch identity");validate_utc_timestamp(context.exported_at_utc);
    require(context.batch_state=="completed"||context.batch_state=="partial"||context.batch_state=="failed"||context.batch_state=="cancelled","CSV batch is not terminal");
    require(context.batch_complete==(context.batch_state=="completed"),"Inconsistent CSV batch status");
    require(!runs.empty()&&runs.size()<=64,"Choose 1..64 modes for CSV");set<string> ids,modes;Json common=nullptr;
    for(const auto& run:runs){
        const auto& q=run.request;(void)decode_request(encode_request(q));require(ids.insert(q.run_id).second,"Duplicate CSV run identity");
        require(run.processes>=1&&run.processes<=64&&(run.mpi?size_t(run.processes)<=(q.project.fem?q.nz+1:q.nr):run.processes==1),"Invalid CSV implementation or process count");
        require(modes.insert(q.mode_id).second,"Duplicate CSV mode identity");auto snapshot=encode_request(q);snapshot.erase("run_id");snapshot.erase("mode_id");snapshot["execution"]={{"mpi",run.mpi},{"processes",run.processes}};if(common.is_null())common=snapshot;else require(common==snapshot,"CSV modes do not share one batch snapshot");
        if(run.state=="completed"){
            require(context.batch_state!="failed"&&context.batch_state!="cancelled","Completed run in a failed/cancelled batch");
            require(!run.result_file.empty()&&run.result_sha256.size()==64&&all_of(run.result_sha256.begin(),run.result_sha256.end(),[](char c){return(c>='0'&&c<='9')||(c>='a'&&c<='f');}),"Missing CSV result provenance");
            if(run.mpi)validate_mpi_result(q,run.result,run.processes);else validate_result(q,run.result);
            if(run.points)validate_points(run.result,*run.points);
        }else require(!context.batch_complete&&(run.state=="failed"||run.state=="cancelled")&&run.result.is_null()&&run.result_sha256.empty()&&!run.points,"Incomplete CSV run cannot carry a completed field");
        // Проверяем все текстовые поля до начала записи, чтобы при ошибке не получить неполный файл.
        (void)metadata(CsvKind::Summary,context,run);(void)text(run.message);
    }
}
}
const char* csv_kind_name(CsvKind kind){switch(kind){case CsvKind::Summary:return "summary-v1";case CsvKind::Field:return "field-v1";case CsvKind::ControlPoints:return "control-points-v1";}throw invalid_argument("Unknown CSV schema");}
// Передаём строки получателю по мере формирования, чтобы не хранить весь CSV в памяти.
CsvStats write_csv(CsvKind kind,const CsvContext& context,const vector<CsvRun>& runs,const function<void(string_view)>& sink,size_t max_rows,size_t max_bytes){
    (void)csv_kind_name(kind);validate(context,runs);require(bool(sink),"Missing CSV output");auto head=headers(kind,!runs.empty()&&runs.front().request.project.fem.has_value(),!runs.empty()&&controlled(runs.front().request.project));CsvStats stats;
    auto emit=[&](const string& value,bool row){require(!row||stats.rows<max_rows,"CSV exceeds row limit");require(value.size()<=max_bytes-stats.bytes,"CSV exceeds byte limit");sink(value);stats.bytes+=value.size();stats.rows+=row;};
    emit(line(head),false);
    for(const auto& run:runs){
        auto base=metadata(kind,context,run);auto prefix=line(base);prefix.resize(prefix.size()-2);prefix+=',';
        auto row=[&](const Cells& extra){require(base.size()+extra.size()==head.size(),"CSV column mismatch");emit(prefix+line(extra),true);};
        if(kind==CsvKind::Summary){
            auto checks=check_constraints(&run.request,run.result);TargetMetrics target;optional<double> peakT,peakDelta,peakRate,until;
            if(run.state=="completed"){
                auto metrics=analyze_metrics(run.result);target=evaluate_target(metrics,run.request.project.evaluation.target,run.request.project.settings);
                if(target.state!="undefined")until=target.observed_until_s;
                for(const auto& frame:metrics.regions[0].frames){peakT=peakT?max(*peakT,frame.maximum_c):frame.maximum_c;peakDelta=peakDelta?max(*peakDelta,frame.difference_c):frame.difference_c;if(frame.maximum_rate_c_min)peakRate=peakRate?max(*peakRate,*frame.maximum_rate_c_min):frame.maximum_rate_c_min;}
            }else{target.reason="Нет завершенного результата: "+run.message;}
            for(const auto& c:checks.checks)row({text("criterion"),text(checks.state),text(checks.reason),text(target.state),text(target.reason),number(target.time_s),number(until),number(peakT),number(peakDelta),number(peakRate),text(c.quantity),text(c.unit),text(c.region),text(c.interval),number(c.start_s),number(c.end_s),text(c.equality),text(c.source),number(c.limit),number(c.fact),number(c.time_s),number(c.excess),number(c.margin),number(c.first_violation_s),integer(c.checked_samples),integer(c.violated_samples),text(c.state),text(c.reason)});
        }else if(run.state!="completed"){
            Cells extra(head.size()-base.size());extra[0]=text("unavailable");extra.back()=text(run.message.empty()?"Нет завершенного результата":run.message);row(extra);
        }else if(kind==CsvKind::Field){
            const auto& mesh=run.result.at("mesh");size_t nz=mesh.at("axial_cells"),nr=mesh.at("radial_cells");
            for(size_t f=0;f<run.result.at("frames").size();++f){const auto& frame=run.result.at("frames")[f];for(size_t r=0;r<nr;++r)for(size_t z=0;z<nz;++z)if(!frame.at("temperature_c")[r*nz+z].is_null())row({text("sample"),integer(f),number(frame.at("time_s").get<double>()),integer(r),integer(z),number(mesh.at("r_centers_m")[r].get<double>()),number(mesh.at("z_centers_m")[z].get<double>()),number(frame.at("temperature_c")[r*nz+z].get<double>()),text("")});}
        }else{
            auto points=run.points?*run.points:default_points(run.result);validate_points(run.result,points);
            if(points.empty()){Cells extra(head.size()-base.size());extra[0]=text("no_control_points");extra.back()=text("Сохраненный список точек пуст");row(extra);}
            for(const auto& point:points){auto cell=locate_point(run.result,point);auto series=point_series(run.result,point);
                for(size_t f=0;f<series.size();++f){optional<double> rate;if(f&&series[f].temperature_c&&series[f-1].temperature_c)rate=(*series[f].temperature_c-*series[f-1].temperature_c)/(series[f].time_s-series[f-1].time_s)*60;
                    row({text("sample"),integer(f),number(series[f].time_s),text(point.name),text(run.points?"saved":run.request.project.fem?"default-mid-wall-probes-v2":"default-cell-centers-v1"),number(point.r_m),number(point.z_m),integer(cell.radial),integer(cell.axial),number(cell.r_center_m),number(cell.z_center_m),number(series[f].temperature_c),number(rate),text("")});}
            }
        }
    }return stats;
}
}
