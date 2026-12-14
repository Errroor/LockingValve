// Проверяет правила оценки прогрева, включая область, интервал времени, источник предела и условие
// достижения цели. Читает и записывает эти правила в JSON.

#include "lockingvalve/project.hpp"
#include <algorithm>
#include <cmath>
#include <set>
#include <stdexcept>

namespace lockingvalve {
using namespace std;

namespace {
void require(bool ok){if(!ok)throw invalid_argument("Invalid evaluation schema or unit");}
bool one_of(const string& s,initializer_list<const char*> list){return any_of(list.begin(),list.end(),[&](auto v){return s==v;});}
bool text(const string& s){return s.find_first_not_of(" \t\r\n")!=string::npos;}
bool region(const string& s){return one_of(s,{"unspecified","whole_model","inner_wall","outer_wall","z_min","z_max","center_wall"});}
string unit(const string& quantity){require(one_of(quantity,{"max_temperature","temperature_difference","heating_rate"}));return quantity=="heating_rate"?"degC/min":"degC";}
void format(const Criterion& c){require(c.unit==unit(c.quantity)&&region(c.region)&&c.region!="center_wall");require(one_of(c.interval,{"unspecified","all","range"}));require(one_of(c.equality,{"unspecified","allow","violation"}));}
void keys(const Json& j,initializer_list<const char*> fields){require(j.is_object()&&j.size()==fields.size());for(auto f:fields)require(j.contains(f));}
string str(const Json& j){require(j.is_string());return j.get<string>();}
optional<double> number(const Json& j){if(j.is_null())return {};require(j.is_number());auto n=j.get<double>();require(isfinite(n));return n;}
Json value(optional<double> n){if(!n)return nullptr;require(isfinite(*n));return *n;}
}
EvaluationRules new_evaluation(){EvaluationRules r;for(auto q:{"max_temperature","temperature_difference","heating_rate"}){Criterion c;c.quantity=q;c.unit=unit(q);r.criteria.push_back(move(c));}return r;}
// В черновике допускаются незаполненные поля, но уже введённые значения проверяются.
vector<Problem> validate_evaluation(const EvaluationRules& rules,const PackageSettings& settings,bool complete){
    vector<Problem> out;auto add=[&](string f,string m){out.push_back({move(f),move(m)});};set<string> seen;
    for(auto& c:rules.criteria){auto prefix="criteria."+c.quantity;try{format(c);}catch(const exception&){add(prefix,"Неизвестная величина, единица, область или правило");continue;}
        if(!seen.insert(c.quantity).second)add(prefix,"Критерий задан несколько раз");
        auto limit=c.quantity=="max_temperature"?settings.max_c:c.quantity=="temperature_difference"?settings.max_delta_c:settings.max_rate_c_min;
        if(limit&&(!isfinite(*limit)||(c.quantity!="max_temperature"&&*limit<0)))add(prefix+".value","Введите конечный предел; перепад и скорость не могут быть отрицательными");
        if(complete&&!limit)add(prefix+".value","Предел не задан");
        if(complete&&c.region=="unspecified")add(prefix+".region","Область проверки не выбрана");
        if(complete&&c.interval=="unspecified")add(prefix+".interval","Интервал действия не выбран");
        if(complete&&c.equality=="unspecified")add(prefix+".equality","Правило равенства пределу не выбрано");
        if(complete&&!text(c.source))add(prefix+".source","Источник предела не указан");
        if((c.start_s&&(!isfinite(*c.start_s)||*c.start_s<0))||(c.end_s&&(!isfinite(*c.end_s)||*c.end_s<0)))add(prefix+".time","Время должно быть конечным и неотрицательным");
        if(c.start_s&&c.end_s&&*c.end_s<=*c.start_s)add(prefix+".time","Конец интервала должен быть позже начала");
        if(c.interval=="all"&&(c.start_s||c.end_s))add(prefix+".time","Для всего прогрева отдельные границы интервала не задаются");
        if(complete&&c.interval=="range"&&(!c.start_s||!c.end_s))add(prefix+".time","Укажите обе границы интервала в секундах");
    }
    if(complete)for(auto q:{"max_temperature","temperature_difference","heating_rate"})if(seen.find(q)==seen.end())add(string("criteria.")+q,"Критерий отсутствует");
    if(!region(rules.target.region)||!one_of(rules.target.rule,{"unspecified","minimum_within_tolerance","mean_within_tolerance","first_crossing"}))add("target","Неизвестная область или правило достижения цели");
    if(settings.target_c&&!isfinite(*settings.target_c))add("target.value","Целевая температура должна быть конечной");
    if(settings.tolerance_c&&(!isfinite(*settings.tolerance_c)||*settings.tolerance_c<0))add("target.tolerance","Допуск должен быть конечным и неотрицательным");
    if(settings.max_duration_s&&(!isfinite(*settings.max_duration_s)||*settings.max_duration_s<=0))add("target.duration","Предельная длительность должна быть конечной и больше нуля");
    if(complete){if(!settings.target_c||!settings.tolerance_c||!settings.max_duration_s)add("target.value","Укажите цель, допуск и предельную длительность");if(rules.target.region=="unspecified"||rules.target.rule=="unspecified"||!text(rules.target.source))add("target","Укажите область, правило достижения и источник цели");}
    return out;
}
Json encode_evaluation(const EvaluationRules& rules){
    Json list=Json::array();set<string> seen;for(auto& c:rules.criteria){format(c);require(seen.insert(c.quantity).second);list.push_back({{"quantity",c.quantity},{"unit",c.unit},{"region",c.region},{"interval",c.interval},{"start_s",value(c.start_s)},{"end_s",value(c.end_s)},{"equality",c.equality},{"source",c.source}});}
    require(region(rules.target.region)&&one_of(rules.target.rule,{"unspecified","minimum_within_tolerance","mean_within_tolerance","first_crossing"}));return {{"criteria",list},{"target",{{"region",rules.target.region},{"rule",rules.target.rule},{"source",rules.target.source}}}};
}
EvaluationRules decode_evaluation(const Json& json){
    keys(json,{"criteria","target"});require(json.at("criteria").is_array());EvaluationRules rules;set<string> seen;
    for(auto& item:json.at("criteria")){keys(item,{"quantity","unit","region","interval","start_s","end_s","equality","source"});Criterion c;
        c.quantity=str(item.at("quantity"));c.unit=str(item.at("unit"));c.region=str(item.at("region"));c.interval=str(item.at("interval"));c.equality=str(item.at("equality"));c.source=str(item.at("source"));c.start_s=number(item.at("start_s"));c.end_s=number(item.at("end_s"));format(c);require(seen.insert(c.quantity).second);rules.criteria.push_back(move(c));}
    auto& t=json.at("target");keys(t,{"region","rule","source"});rules.target={str(t.at("region")),str(t.at("rule")),str(t.at("source"))};require(region(rules.target.region)&&one_of(rules.target.rule,{"unspecified","minimum_within_tolerance","mean_within_tolerance","first_crossing"}));return rules;
}
}
