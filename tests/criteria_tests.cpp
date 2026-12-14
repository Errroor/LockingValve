// Проверяет полноту и согласованность правил оценки режима. Отдельно проверяет параметры
// ограничений и условия достижения цели.

#include "lockingvalve/project.hpp"
#include <iostream>
#include <limits>
#include <stdexcept>
using namespace std;

using namespace lockingvalve;
int main(int argc,char** argv){
    int count=0;auto check=[&](bool ok,const char* message){++count;if(!ok)throw runtime_error(message);};auto rejects=[&](auto fn){bool rejected=false;try{fn();}catch(const exception&){rejected=true;}check(rejected,"Invalid criteria JSON accepted");};
    try{
        auto p=demo_project();auto r=new_evaluation();check(validate_evaluation(r,p.settings,false).empty(),"Draft rejected");check(!validate_evaluation(r,p.settings,true).empty(),"Demo treated as approved criteria");
        for(auto& c:r.criteria){c.region="whole_model";c.interval="all";c.equality="allow";c.source="Fixture only";}r.target={"whole_model","minimum_within_tolerance","Fixture target"};
        check(validate_evaluation(r,p.settings,true).empty(),"Complete fixture rejected");auto original=encode_evaluation(r);check(encode_evaluation(decode_evaluation(original))==original,"Criteria lost during round trip");p.evaluation=r;check(encode(decode(encode(p)))==encode(p),"Project loses evaluation metadata");
        // Поочерёдно нарушаем условия проверки, чтобы различать причины ошибок.
        auto bad=r;bad.criteria[0].source.clear();check(!validate_evaluation(bad,p.settings,true).empty(),"Source not required");bad=r;bad.criteria[0].region="unspecified";check(!validate_evaluation(bad,p.settings,true).empty(),"Region silently defaulted");bad=r;bad.criteria[0].equality="unspecified";check(!validate_evaluation(bad,p.settings,true).empty(),"Equality silently defaulted");
        bad=r;bad.criteria[0].interval="range";bad.criteria[0].start_s=60.;bad.criteria[0].end_s=600.;check(validate_evaluation(bad,p.settings,true).empty(),"Explicit interval rejected");bad.criteria[0].end_s=60.;check(!validate_evaluation(bad,p.settings,false).empty(),"Zero interval accepted");bad.criteria[0].start_s=-1.;check(!validate_evaluation(bad,p.settings,false).empty(),"Negative time accepted");bad=r;bad.criteria[0].end_s=100.;check(!validate_evaluation(bad,p.settings,false).empty(),"Extra interval silently ignored");
        auto s=p.settings;s.max_delta_c=-1.;check(!validate_evaluation(r,s,false).empty(),"Negative difference accepted");s=p.settings;s.max_rate_c_min=-1.;check(!validate_evaluation(r,s,false).empty(),"Negative heating rate accepted");s=p.settings;s.max_c=numeric_limits<double>::infinity();check(!validate_evaluation(r,s,false).empty(),"Infinite limit accepted");s=p.settings;s.max_delta_c.reset();check(!validate_evaluation(r,s,true).empty(),"Missing limit accepted");
        bad=r;bad.target.rule="unspecified";check(!validate_evaluation(bad,p.settings,true).empty(),"Target rule silently defaulted");s=p.settings;s.target_c.reset();check(!validate_evaluation(r,s,true).empty(),"Limit substituted for missing target");s=p.settings;s.tolerance_c=-1.;check(!validate_evaluation(r,s,false).empty(),"Negative tolerance accepted");s=p.settings;s.max_duration_s=0.;check(!validate_evaluation(r,s,false).empty(),"Zero duration accepted");
        auto j=original;j["criteria"][0]["unit"]="K";rejects([&]{decode_evaluation(j);});j=original;j["criteria"].push_back(j["criteria"][0]);rejects([&]{decode_evaluation(j);});j=original;j["target"]["rule"]="guessed";rejects([&]{decode_evaluation(j);});
        if(argc>1){auto v3=open_project(filesystem::path(argv[1])/"demo-project-v3.json");check(v3.evaluation.criteria.empty(),"Migration invented criteria provenance");check(!validate_evaluation(v3.evaluation,v3.settings,true).empty(),"Legacy numeric limits treated as complete");}
        check(encode_evaluation(r)==original,"Validation mutated metadata");cout<<count<<" criteria checks passed\n";return 0;
    }catch(const exception& e){cerr<<e.what()<<'\n';return 1;}
}
