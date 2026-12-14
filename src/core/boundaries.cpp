// Проверяет граничные условия на поверхностях стенки и определяет температуру среды между
// заданными временными точками.

#include "lockingvalve/project.hpp"
#include <algorithm>
#include <cmath>
#include <set>
#include <stdexcept>

namespace lockingvalve {
using namespace std;

namespace {
bool one_of(const string& s,initializer_list<const char*> values){return any_of(values.begin(),values.end(),[&](auto v){return s==v;});}
bool text(const string& s){return s.find_first_not_of(" \t\r\n")!=string::npos;}
void require(bool ok){if(!ok)throw invalid_argument("Invalid boundary schema, type or unit");}
void keys(const Json& j,initializer_list<const char*> names){require(j.is_object()&&j.size()==names.size());for(auto n:names)require(j.contains(n));}
optional<double> number(const Json& j){if(j.is_null())return {};require(j.is_number());double x=j.get<double>();require(isfinite(x));return x;}
// Пустое поле при записи становится null, а введённый ноль остаётся числом.
Json value(optional<double> n){if(!n)return nullptr;require(isfinite(*n));return *n;}
void format(const BoundaryCondition& b){
    require(one_of(b.region,{"inner_wall","outer_wall","z_min","z_max"}));
    require(one_of(b.type,{"unspecified","convection","temperature","insulated"}));
    require(one_of(b.interpolation,{"unspecified","linear","previous"}));
    require(one_of(b.jumps,{"unspecified","reject","right_continuous"}));
    require(one_of(b.after_last,{"unspecified","hold","stop"}));
}
}
vector<BoundaryCondition> new_boundaries(){
    vector<BoundaryCondition> out;for(auto r:{"inner_wall","outer_wall","z_min","z_max"}){BoundaryCondition b;b.region=r;out.push_back(move(b));}return out;
}
vector<Problem> validate_boundaries(const vector<BoundaryCondition>& boundaries,bool complete){
    vector<Problem> out;set<string> seen;
    // Привязываем замечания к полям формы, чтобы пользователь мог исправить их за один проход.
    auto add=[&](string field,string message){out.push_back({move(field),move(message)});};
    for(auto& b:boundaries){
        auto prefix="boundaries."+b.region;
        try{format(b);}catch(const invalid_argument&){add(prefix,"Неизвестный тип условия, граница или правило профиля");continue;}
        if(!seen.insert(b.region).second)add(prefix,"Граница описана несколько раз");
        if(complete&&b.type=="unspecified")add(prefix+".type","Выберите тип граничного условия");
        if(complete&&!text(b.source))add(prefix+".source","Укажите источник данных в дополнительных настройках");
        if(b.transfer&&(!isfinite(*b.transfer)||*b.transfer<=0))add(prefix+".transfer","Коэффициент теплоотдачи должен быть конечным и больше нуля");
        if(b.type=="insulated"){
            if(!b.points.empty()||b.transfer)add(prefix,"Для теплоизоляции не задают температурный профиль и коэффициент теплоотдачи");
            continue;
        }
        if(complete&&b.type=="convection"&&!b.transfer)add(prefix+".transfer","Задайте коэффициент теплоотдачи в Вт/(м²·К)");
        if(complete&&b.points.empty())add(prefix+".points","Добавьте временные точки профиля");
        if(complete&&b.interpolation=="unspecified")add(prefix+".interpolation","Выберите интерполяцию явно");
        if(complete&&b.jumps=="unspecified")add(prefix+".jumps","Укажите правило обработки скачков");
        if(complete&&b.after_last=="unspecified")add(prefix+".after_last","Укажите действие после последней точки");
        optional<double> previous;bool changes=false;optional<double> previousTemperature;
        for(size_t i=0;i<b.points.size();++i){auto& point=b.points[i];auto field=prefix+".points["+to_string(i)+"]";
            if(!point.time_s){if(complete)add(field+".time_s","Укажите время в секундах");}
            else if(!isfinite(*point.time_s)||*point.time_s<0)add(field+".time_s","Время должно быть конечным и неотрицательным");
            else{if(previous&&*point.time_s<=*previous)add(field+".time_s","Время должно строго возрастать; дубликаты запрещены");previous=point.time_s;}
            if(!point.temperature_c){if(complete)add(field+".temperature_c","Укажите температуру в °C");}
            else if(!isfinite(*point.temperature_c))add(field+".temperature_c","Температура должна быть конечным числом");
            else{changes|=previousTemperature&&*point.temperature_c!=*previousTemperature;previousTemperature=point.temperature_c;}
        }
        if(complete&&!b.points.empty()&&b.points.front().time_s&&*b.points.front().time_s!=0)add(prefix+".points[0].time_s","Начните профиль с t = 0, чтобы не оставлять начальный интервал без условия");
        if(complete&&b.interpolation=="previous"&&b.jumps=="reject"&&changes)add(prefix+".jumps","Ступенчатый профиль с изменением температуры содержит скачки");
    }
    if(complete)for(auto r:{"inner_wall","outer_wall","z_min","z_max"})if(seen.find(r)==seen.end())add(string("boundaries.")+r,"Граничное условие не задано");
    return out;
}
Json encode_boundaries(const vector<BoundaryCondition>& boundaries){
    Json array=Json::array();set<string> seen;
    for(auto& b:boundaries){format(b);require(seen.insert(b.region).second);Json points=Json::array();for(auto& p:b.points)points.push_back({{"time_s",value(p.time_s)},{"temperature_c",value(p.temperature_c)}});
        array.push_back({{"region",b.region},{"type",b.type},{"interpolation",b.interpolation},{"jumps",b.jumps},{"after_last",b.after_last},{"transfer_w_m2_k",value(b.transfer)},{"source",b.source},{"points",points}});}
    return array;
}
vector<BoundaryCondition> decode_boundaries(const Json& json){
    require(json.is_array());vector<BoundaryCondition> out;set<string> seen;
    for(auto& item:json){keys(item,{"region","type","interpolation","jumps","after_last","transfer_w_m2_k","source","points"});
        BoundaryCondition b;
        for(auto [key,target]:{pair{"region",&b.region},pair{"type",&b.type},pair{"interpolation",&b.interpolation},pair{"jumps",&b.jumps},pair{"after_last",&b.after_last},pair{"source",&b.source}}){require(item.at(key).is_string());*target=item.at(key).get<string>();}
        format(b);require(seen.insert(b.region).second);b.transfer=number(item.at("transfer_w_m2_k"));auto& points=item.at("points");require(points.is_array());
        for(auto& p:points){keys(p,{"time_s","temperature_c"});b.points.push_back({number(p.at("time_s")),number(p.at("temperature_c"))});}out.push_back(move(b));
    }
    return out;
}
}
