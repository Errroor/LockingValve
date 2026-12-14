// Обрабатывает сохранённые температурные поля. Находит экстремумы, размах температур, скорость
// нагрева и момент достижения цели.

#include "lockingvalve/metrics.hpp"
#include "lockingvalve/control_points.hpp"
#include "lockingvalve/solver.hpp"
#include <algorithm>
#include <cmath>
#include <limits>
#include <map>
#include "lockingvalve/constants.hpp"
#include <stdexcept>
namespace lockingvalve {
using namespace std;

namespace {
void require(bool ok,const char* text){if(!ok)throw invalid_argument(text);}
bool meaningful(const string& value){return value.find_first_not_of(" \r\n\t")!=string::npos;}
Json optional_json(optional<double> value){return value?Json(*value):Json(nullptr);}
struct Accumulator {
    double minimum=numeric_limits<double>::infinity(),maximum=-minimum,rate=-minimum;
    long double sum=0,weight=0;
    void add(double temperature,double w,optional<double> derivative){minimum=min(minimum,temperature);maximum=max(maximum,temperature);sum+=static_cast<long double>(temperature)*w;weight+=w;if(derivative)rate=max(rate,*derivative);}
    MetricFrame frame(double time,bool hasRate)const{MetricFrame f{time,minimum,maximum,maximum-minimum,double(sum/weight),{}};if(hasRate)f.maximum_rate_c_min=rate;require(weight>0&&isfinite(f.difference_c)&&isfinite(f.mean_c)&&(!hasRate||isfinite(rate)),"Показатель не является конечным числом");return f;}
};
}
namespace {
// Для треугольной сетки учитываем только узлы, принадлежащие металлу.
MetricsAnalysis fem_metrics(const Json& result){
    const auto& mesh=result.at("mesh");const auto& points=mesh.at("nodes_m");const auto& frames=result.at("frames");
    MetricsAnalysis analysis;analysis.run_id=result.at("run_id");analysis.input_revision=result.at("input_revision");analysis.fem_summary=result.at("nir_summary");
    const char* names[]={"whole_model","inner_wall","outer_wall","z_min","z_max"};
    for(size_t i=0;i<5;++i)analysis.regions[i].region=names[i];
    vector<array<double,5>> weights(points.size());
    for(size_t i=0;i<points.size();++i)weights[i][0]=mesh.at("weights_m3")[i];
    map<pair<size_t,size_t>,int> edges;
    for(const auto& t:mesh.at("triangles")){auto ids=t.get<array<size_t,3>>();for(int k=0;k<3;++k)++edges[minmax(ids[k],ids[(k+1)%3])];}
    const double ri=mesh.at("r_centers_m").front(),height=mesh.at("z_centers_m").back();
    for(const auto& edge:edges)if(edge.second==1){size_t a=edge.first.first,b=edge.first.second;double ar=points[a][0],az=points[a][1],br=points[b][0],bz=points[b][1];
        size_t region=ar==ri&&br==ri?1:az==0&&bz==0?3:az==height&&bz==height?4:2;
        double length=hypot(ar-br,az-bz);weights[a][region]+=2*pi*length*(2*ar+br)/6;weights[b][region]+=2*pi*length*(ar+2*br)/6;
    }
    size_t before=0;
    for(size_t f=0;f<frames.size();++f){double time=frames[f].at("time_s");bool haveRate=time>=60;array<Accumulator,5> values;
        if(haveRate)while(before+1<f&&frames[before+1].at("time_s").get<double>()<=time-60)++before;
        for(size_t node=0;node<points.size();++node)if(mesh.at("active")[node].get<bool>()){
            double temperature=frames[f].at("temperature_c")[node];optional<double> rate;
            if(haveRate){double ta=frames[before].at("time_s"),tb=frames[before+1].at("time_s"),a=frames[before].at("temperature_c")[node],b=frames[before+1].at("temperature_c")[node];rate=temperature-(a+(b-a)*(time-60-ta)/(tb-ta));}
            for(size_t region=0;region<5;++region)if(weights[node][region]>0)values[region].add(temperature,weights[node][region],rate);
        }
        for(size_t region=0;region<5;++region)analysis.regions[region].frames.push_back(values[region].frame(time,haveRate));
    }
    return analysis;
}
}
MetricsAnalysis analyze_metrics(const Json& result){
    if(result.at("model")==fem_model)return fem_metrics(result);
    require((result.at("format")=="lockingvalve-thermal-result"||result.at("format")=="lockingvalve-mpi-result")&&result.at("schema_version").is_number_integer()&&result.at("schema_version")==1&&result.at("model")==thermal_model&&result.at("state")=="completed","Неизвестная модель или незавершенный результат");
    auto points=default_points(result);(void)points;auto& mesh=result.at("mesh");require(mesh.at("indexing")=="r*nz+z","Неизвестный порядок ячеек");size_t nr=mesh.at("radial_cells"),nz=mesh.at("axial_cells");auto r=mesh.at("r_faces_m").get<vector<double>>(),z=mesh.at("z_faces_m").get<vector<double>>();require(r.front()>0&&z.front()==0,"Неизвестная расчетная область");auto& frames=result.at("frames");require(frames.is_array()&&frames.size()>=2&&frames.size()<=1001&&nr*nz<=16000000/frames.size(),"Недостаточный или слишком большой набор полей");
    vector<double> sections(nr),dz(nz),volumes(nr*nz);for(size_t i=0;i<nr;++i){sections[i]=lockingvalve::pi*(r[i+1]-r[i])*(r[i+1]+r[i]);for(size_t j=0;j<nz;++j){dz[j]=z[j+1]-z[j];volumes[i*nz+j]=sections[i]*dz[j];require(isfinite(volumes[i*nz+j])&&volumes[i*nz+j]>0,"Некорректный объем ячейки");}}
    MetricsAnalysis analysis;analysis.run_id=result.at("run_id");analysis.input_revision=result.at("input_revision");const char* names[]={"whole_model","inner_wall","outer_wall","z_min","z_max"};for(size_t i=0;i<5;++i)analysis.regions[i].region=names[i];vector<double> previous;double previousTime=-1;
    for(size_t frameIndex=0;frameIndex<frames.size();++frameIndex){auto& frame=frames[frameIndex];require(frame.at("time_s").is_number(),"Нет времени поля");double time=frame.at("time_s");require(isfinite(time)&&time>=0&&time>previousTime&&(frameIndex||time==0),"Неверная временная ось");auto& field=frame.at("temperature_c");require(field.is_array()&&field.size()==nr*nz,"Неполное температурное поле");vector<double> values;values.reserve(nr*nz);array<Accumulator,5> accumulators;
        for(size_t i=0;i<nr;++i)for(size_t j=0;j<nz;++j){size_t k=i*nz+j;require(field[k].is_number(),"Температура отсутствует");double temperature=field[k];require(isfinite(temperature),"Некорректная температура");values.push_back(temperature);optional<double> rate;if(frameIndex){rate=(temperature-previous[k])*60/(time-previousTime);require(isfinite(*rate),"Некорректная производная");}accumulators[0].add(temperature,volumes[k],rate);if(i==0)accumulators[1].add(temperature,dz[j],rate);if(i+1==nr)accumulators[2].add(temperature,dz[j],rate);if(j==0)accumulators[3].add(temperature,sections[i],rate);if(j+1==nz)accumulators[4].add(temperature,sections[i],rate);}
        for(size_t i=0;i<5;++i){analysis.regions[i].frames.push_back(accumulators[i].frame(time,frameIndex>0));}
        previous=move(values);previousTime=time;
    }return analysis;
}
// Отдельно учитываем конец наблюдения, если металл ещё не достиг цели.
TargetMetrics evaluate_target(const MetricsAnalysis& analysis,const TargetDefinition& target,const PackageSettings& settings){
    TargetMetrics evaluated;if(!analysis.fem_summary.is_null()){
        if(target.region!="center_wall"||target.rule!="first_crossing"||!meaningful(target.source)||!settings.target_c||!settings.max_duration_s||analysis.fem_summary.at("target_center_C")!=*settings.target_c){evaluated.reason="Для МКЭ задайте цель в середине стенки, первое пересечение и источник";return evaluated;}
        evaluated.observed_until_s=min(*settings.max_duration_s,analysis.regions[0].frames.back().time_s);evaluated.state="not_observed";evaluated.reason="Пересечение цели не обнаружено";
        const auto& time=analysis.fem_summary.at("target_time_s");if(time.is_number()&&time.get<double>()<=evaluated.observed_until_s){evaluated.time_s=time.get<double>();evaluated.state="reached";evaluated.reason="Первое пересечение с линейной интерполяцией по временной истории решателя";}return evaluated;
    }
auto region=find_if(analysis.regions.begin(),analysis.regions.end(),[&](auto& item){return item.region==target.region;});
    if(region==analysis.regions.end()||region->frames.empty()){evaluated.reason="Не выбрана область цели";return evaluated;}
    if(target.rule!="minimum_within_tolerance"&&target.rule!="mean_within_tolerance"){evaluated.reason="Не выбрано правило цели";return evaluated;}
    if(!meaningful(target.source)){evaluated.reason="Не указан источник цели";return evaluated;}
    if(!settings.target_c||!settings.tolerance_c||!settings.max_duration_s||!isfinite(*settings.target_c)||!isfinite(*settings.tolerance_c)||*settings.tolerance_c<0||!isfinite(*settings.max_duration_s)||*settings.max_duration_s<=0){evaluated.reason="Не заданы корректные температура цели, допуск и предельная длительность";return evaluated;}
    evaluated.state="not_observed";for(auto& frame:region->frames){if(frame.time_s>*settings.max_duration_s)break;evaluated.observed_until_s=frame.time_s;double value=target.rule=="minimum_within_tolerance"?frame.minimum_c:frame.mean_c;if(!evaluated.time_s&&abs(static_cast<long double>(value)-*settings.target_c)<=*settings.tolerance_c)evaluated.time_s=frame.time_s;}
    if(evaluated.time_s){evaluated.state="reached";evaluated.reason="Первый сохраненный момент в полосе цели, без интерполяции и выдержки";}else evaluated.reason="Цель не обнаружена на сохраненных моментах доступного интервала";return evaluated;
}
Json encode_metrics(const Json& result,const MetricsAnalysis& analysis,const TargetDefinition& target,const PackageSettings& settings){
    require(result.at("run_id")==analysis.run_id&&result.at("input_revision")==analysis.input_revision,"Показатели принадлежат другому запуску");
    auto goal=evaluate_target(analysis,target,settings);Json regions=Json::array();for(auto& region:analysis.regions){Json frames=Json::array();for(auto& frame:region.frames)frames.push_back({{"time_s",frame.time_s},{"minimum_c",frame.minimum_c},{"maximum_c",frame.maximum_c},{"difference_c",frame.difference_c},{"mean_c",frame.mean_c},{"maximum_rate_c_min",optional_json(frame.maximum_rate_c_min)}});regions.push_back({{"region",region.region},{"sampling",result.at("model")==fem_model?"p1-nodes":"cell-centers"},{"mean_weight",result.at("model")==fem_model?(region.region=="whole_model"?"lumped-p1-axisymmetric-volume":"p1-boundary-area"):(region.region=="whole_model"?"annular-cell-volume":"boundary-face-area")},{"frames",frames}});}
    return {{"format","lockingvalve-metrics"},{"schema_version",1},{"algorithm_version",result.at("model")==fem_model?"saved-node-metrics-2":"saved-cell-metrics-1"},{"project_id",result.at("project_id")},{"mode_id",result.at("mode_id")},{"run_id",result.at("run_id")},{"input_revision",result.at("input_revision")},{"model",result.at("model")},{"solver_version",result.at("solver_version")},{"demonstration",result.at("demonstration")},{"units",{{"temperature","degC"},{"difference","degC"},{"rate","degC/min"},{"time","s"}}},{"derivative",result.at("model")==fem_model?"maximum-signed-60-second-difference-of-saved-nodes":"maximum-signed-backward-difference-of-saved-cells"},{"regions",regions},{"target",{{"region",target.region},{"rule",target.rule},{"source",target.source},{"temperature_c",optional_json(settings.target_c)},{"tolerance_c",optional_json(settings.tolerance_c)},{"max_duration_s",optional_json(settings.max_duration_s)},{"state",goal.state},{"reason",goal.reason},{"time_s",optional_json(goal.time_s)},{"observed_until_s",goal.observed_until_s},{"time_method",result.at("model")==fem_model?"first-center-crossing-linear-time-interpolation":"first-saved-sample-no-interpolation-no-dwell"}}},{"constraints_checked",false},{"physical_validation_checked",false}};
}
}
