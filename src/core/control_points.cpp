#include "lockingvalve/control_points.hpp"
#include "lockingvalve/solver.hpp"
#include <algorithm>
#include <cmath>
#include <cctype>
#include <set>
#include <stdexcept>
namespace lockingvalve {
namespace {
void require(bool ok,const char* message){if(!ok)throw std::invalid_argument(message);}
void units(const Json& result){require(result.at("units")==Json({{"coordinate","m"},{"time","s"},{"temperature","degC"}}),"Неизвестные единицы результата");}
size_t cells(const Json& j){require(j.is_number_integer()&&j>0&&j<=1000000,"Некорректный размер сетки");return j.get<size_t>();}
std::vector<double> axis(const Json& json,size_t count){require(json.is_array()&&json.size()==count,"Некорректная ось сетки");std::vector<double> values;for(auto& value:json){require(value.is_number(),"Отсутствует координата сетки");double coordinate=value;require(std::isfinite(coordinate)&&(values.empty()||coordinate>values.back()),"Координаты сетки должны возрастать");values.push_back(coordinate);}return values;}
size_t containing(const std::vector<double>& faces,double coordinate){require(std::isfinite(coordinate)&&coordinate>=faces.front()&&coordinate<=faces.back(),"Точка находится вне расчётной области");return std::min(faces.size()-2,size_t(std::upper_bound(faces.begin(),faces.end(),coordinate)-faces.begin()-1));}
std::optional<double> sample(const Json& frame,size_t index){if(!frame.contains("temperature_c")||!frame.at("temperature_c").is_array()||index>=frame.at("temperature_c").size())return {};auto& value=frame.at("temperature_c")[index];if(value.is_null())return {};require(value.is_number()&&std::isfinite(value.get<double>()),"Некорректная температура точки");return value.get<double>();}
void keys(const Json& j,std::initializer_list<const char*> names){require(j.is_object()&&j.size()==names.size(),"Неизвестные или отсутствующие поля контрольных точек");for(auto name:names)require(j.contains(name),"Неизвестные или отсутствующие поля контрольных точек");}
}
namespace {
struct FemLocation {std::array<size_t,3> nodes;std::array<double,3> weights;};
FemLocation fem_location(const Json& result,const ControlPoint& point){
    require(std::isfinite(point.r_m)&&std::isfinite(point.z_m),"Некорректная координата точки");
    const auto& mesh=result.at("mesh");const auto& points=mesh.at("nodes_m");
    for(const auto& triangle:mesh.at("triangles")){
        auto ids=triangle.get<std::array<size_t,3>>();const auto a=points[ids[0]],b=points[ids[1]],c=points[ids[2]];
        double ar=a[0],az=a[1],br=b[0],bz=b[1],cr=c[0],cz=c[1];
        double det=(br-ar)*(cz-az)-(cr-ar)*(bz-az);
        double wb=((point.r_m-ar)*(cz-az)-(cr-ar)*(point.z_m-az))/det;
        double wc=((br-ar)*(point.z_m-az)-(point.r_m-ar)*(bz-az))/det,wa=1-wb-wc;
        if(wa>=-1e-10&&wb>=-1e-10&&wc>=-1e-10)return {ids,{wa,wb,wc}};
    }
    throw std::invalid_argument("Точка находится вне физической расчётной области");
}
}
PointCell locate_point(const Json& result,const ControlPoint& point){
    if(result.at("model")==fem_model){units(result);auto location=fem_location(result,point);auto k=size_t(std::max_element(location.weights.begin(),location.weights.end())-location.weights.begin());size_t id=location.nodes[k],nz=result.at("mesh").at("axial_cells");const auto& p=result.at("mesh").at("nodes_m")[id];return {id/nz,id%nz,id,p[0],p[1]};}
    units(result);auto& mesh=result.at("mesh");size_t nr=cells(mesh.at("radial_cells")),nz=cells(mesh.at("axial_cells"));require(nr<=1000000/nz,"Слишком большая сетка");auto r=axis(mesh.at("r_faces_m"),nr+1),z=axis(mesh.at("z_faces_m"),nz+1),rc=axis(mesh.at("r_centers_m"),nr),zc=axis(mesh.at("z_centers_m"),nz);size_t ri=containing(r,point.r_m),zi=containing(z,point.z_m);require(rc[ri]>r[ri]&&rc[ri]<r[ri+1]&&zc[zi]>z[zi]&&zc[zi]<z[zi+1],"Центр ячейки находится вне её границ");return {ri,zi,ri*nz+zi,rc[ri],zc[zi]};
}
void validate_points(const Json& result,const std::vector<ControlPoint>& points){require(points.size()<=16,"Можно выбрать не более 16 точек");std::set<std::string> names;for(auto& point:points){bool content=false;require(!point.name.empty()&&point.name.size()<=128,"Имя точки должно содержать от 1 до 128 байт UTF-8");for(unsigned char c:point.name){require(c>=32,"Имя точки содержит управляющий символ");content|=!std::isspace(c);}require(content&&names.insert(point.name).second,"Имена точек должны быть непустыми и уникальными");locate_point(result,point);}}
std::vector<ControlPoint> default_points(const Json& result){if(result.at("model")==fem_model){const auto& m=result.at("mesh");size_t nz=m.at("axial_cells"),nr=m.at("radial_cells"),z=m.at("probe_axial_index"),outer=0;for(size_t r=0;r<nr;++r)if(m.at("active")[r*nz+z].get<bool>())outer=r;double ri=m.at("r_centers_m")[0],ro=m.at("r_centers_m")[outer],zm=m.at("z_centers_m")[z];return {{"Внутренняя",ri,zm},{"Середина",(ri+ro)/2,zm},{"Наружная",ro,zm}};}units(result);auto& mesh=result.at("mesh");size_t nr=cells(mesh.at("radial_cells")),nz=cells(mesh.at("axial_cells"));auto r=axis(mesh.at("r_centers_m"),nr),z=axis(mesh.at("z_centers_m"),nz);std::vector<ControlPoint> points={{"T1",r.front(),z[nz/2]},{"T2",r[nr/2],z[nz/2]},{"T3",r.back(),z[nz/2]}};validate_points(result,points);return points;}
std::optional<double> point_temperature(const Json& result,size_t frame,const ControlPoint& point){if(result.at("model")==fem_model){auto l=fem_location(result,point);double value=0;for(size_t k=0;k<3;++k){auto v=sample(result.at("frames").at(frame),l.nodes[k]);if(!v)return {};value+=l.weights[k]**v;}return value;}auto cell=locate_point(result,point);return sample(result.at("frames").at(frame),cell.index);}
std::vector<PointSample> point_series(const Json& result,const ControlPoint& point){auto cell=locate_point(result,point);std::vector<PointSample> values;double previous=-1;require(result.at("frames").is_array(),"Нет временного ряда");for(auto& frame:result.at("frames")){require(frame.at("time_s").is_number(),"Отсутствует время");double time=frame.at("time_s");require(std::isfinite(time)&&time>=0&&time>previous,"Временной ряд должен возрастать");previous=time;values.push_back({time,result.at("model")==fem_model?point_temperature(result,values.size(),point):sample(frame,cell.index)});}return values;}
Json encode_points(const Json& result,const std::vector<ControlPoint>& points){validate_points(result,points);Json entries=Json::array();for(auto& point:points)entries.push_back({{"name",point.name},{"r_m",point.r_m},{"z_m",point.z_m}});return {{"format","lockingvalve-control-points"},{"schema_version",1},{"run_id",result.at("run_id")},{"input_revision",result.at("input_revision")},{"model",result.at("model")},{"method",result.at("model")==fem_model?"p1-barycentric":"containing-cell"},{"units",{{"coordinate","m"}}},{"points",entries}};}
std::vector<ControlPoint> decode_points(const Json& result,const Json& j){keys(j,{"format","schema_version","run_id","input_revision","model","method","units","points"});require(j.at("format")=="lockingvalve-control-points"&&j.at("schema_version").is_number_integer()&&j.at("schema_version")==1&&j.at("run_id")==result.at("run_id")&&j.at("input_revision")==result.at("input_revision")&&j.at("model")==result.at("model"),"Контрольные точки не принадлежат выбранному запуску");require(j.at("method")==(result.at("model")==fem_model?"p1-barycentric":"containing-cell")&&j.at("units")==Json({{"coordinate","m"}}),"Неизвестный метод или единицы точек");require(j.at("points").is_array()&&j.at("points").size()<=16,"Некорректный список точек");std::vector<ControlPoint> points;for(auto& point:j.at("points")){keys(point,{"name","r_m","z_m"});require(point.at("name").is_string()&&point.at("r_m").is_number()&&point.at("z_m").is_number(),"Некорректные координаты или имя точки");points.push_back({point.at("name"),point.at("r_m"),point.at("z_m")});}validate_points(result,points);return points;}
}
