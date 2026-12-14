// Проверяет поиск контрольной точки в сетке, выбор температуры и обработку пропусков во временном
// ряду.

#include "lockingvalve/control_points.hpp"
#include "lockingvalve/solver.hpp"
#include <iostream>
#include <limits>
using namespace std;

using namespace lockingvalve;
namespace{int checks=0;void check(bool ok){++checks;if(!ok)throw runtime_error("Control point check failed");}template<class F>void rejects(F f){bool rejected=false;try{f();}catch(const exception&){rejected=true;}check(rejected);}}
int main(){try{
    auto p=demo_project();apply_teaching_conditions(p);SolverRequest q{p,p.modes[0].id,"point-test","point-revision",2,2,2,1,1};auto result=encode_result(q,solve_sequential(q));result["frames"][1]["temperature_c"]={10,20,30,40};result["frames"][2]["temperature_c"]={11,21,31,41};ControlPoint inner{"Внутренняя",.12,0},outer{"Наружная",.26,.48},face{"Грань",result.at("mesh").at("r_faces_m")[1],result.at("mesh").at("z_faces_m")[1]};check(locate_point(result,inner).index==0);check(locate_point(result,outer).index==3);check(locate_point(result,face).index==3);check(point_temperature(result,1,inner)==10);check(point_temperature(result,2,outer)==41);
    // В прежней модели две точки одной ячейки получают одну температуру.
    auto sameCell=inner;sameCell.r_m=.18;sameCell.z_m=.2;check(point_temperature(result,1,sameCell)==10);auto points=default_points(result);check(points.size()==3);auto j=encode_points(result,{inner,outer});check(decode_points(result,j).size()==2);check(encode_points(result,decode_points(result,j))==j);check(decode_points(result,encode_points(result,{})).empty());
    auto bad=inner;bad.r_m=.119;rejects([&]{locate_point(result,bad);});bad=outer;bad.z_m=.481;rejects([&]{locate_point(result,bad);});bad=inner;bad.r_m=numeric_limits<double>::quiet_NaN();rejects([&]{locate_point(result,bad);});bad=inner;bad.name=" ";rejects([&]{validate_points(result,{bad});});rejects([&]{validate_points(result,{inner,inner});});vector<ControlPoint> many(17,inner);rejects([&]{validate_points(result,many);});
    auto missing=result;missing["frames"][1]["temperature_c"][0]=nullptr;auto series=point_series(missing,inner);check(series.size()==3&&series[0].temperature_c==25&&!series[1].temperature_c&&series[2].temperature_c==11);check(!point_temperature(missing,1,inner));missing["frames"][1]["temperature_c"]=Json::array();check(!point_temperature(missing,1,inner));missing=result;missing["frames"][1]["time_s"]=0;rejects([&]{point_series(missing,inner);});
    auto corrupt=j;corrupt["run_id"]="other";rejects([&]{decode_points(result,corrupt);});corrupt=j;corrupt["method"]="linear";rejects([&]{decode_points(result,corrupt);});corrupt=j;corrupt["points"][0]["r_m"]=".12";rejects([&]{decode_points(result,corrupt);});corrupt=result;corrupt["units"]["coordinate"]="mm";rejects([&]{locate_point(corrupt,inner);});
    cout<<checks<<" control point checks passed\n";return 0;
}catch(const exception& e){cerr<<e.what()<<'\n';return 1;}}
