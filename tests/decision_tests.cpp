// Проверяет подтверждение выбора инженером и журнал решений. Контролирует связь записи с
// конкретным режимом и проверенными входными данными.

#include "ranking_fixture.hpp"
#include "lockingvalve/decision.hpp"
#include <iostream>
using namespace std;

using namespace lockingvalve;
namespace { int checkCount=0;void check(bool value){++checkCount;if(!value)throw runtime_error("Decision check failed at "+to_string(checkCount));}
template<class F>void rejects(F action){bool rejected=false;try{action();}catch(const exception&){rejected=true;}check(rejected);}
}
int main(){try{
    auto inputs=ranking_fixture::inputs();for(size_t i=0;i<inputs.size();++i){inputs[i].result_file="synthetic-result-"+to_string(i)+".json";inputs[i].result_sha256=string(64,char('a'+i));}
    auto ranking=encode_ranking(rank_modes(inputs,time_margin_order));ranking["batch_id"]="decision-batch";
    // Фиксируем исходный рейтинг, чтобы обнаружить изменения перед подтверждением выбора.
    auto make=[&](const string& name,const string& time,const string& id){return make_decision(inputs,ranking,inputs[2].request.run_id,name,time,id);};
    auto record=make("Тестовый инженер","2026-11-29T12:34:56Z","decision-one");validate_decision(record);check(record.at("engineer")=="Тестовый инженер");check(record.at("confirmed_at_utc")=="2026-11-29T12:34:56Z");
    check(record.at("run_id")==inputs[2].request.run_id&&record.at("mode_id")==inputs[2].request.mode_id);check(record.at("input_revision")=="rank-revision"&&record.at("solver_version")=="sequential-fvm-1");check(record.at("ranking_snapshot")==ranking&&record.at("result_sha256")==inputs[2].result_sha256);check(!record.at("electronic_signature").get<bool>()&&!record.at("equipment_commands_sent").get<bool>());
    rejects([&]{make("","2026-11-29T12:34:56Z","empty-name");});rejects([&]{make("   ","2026-11-29T12:34:56Z","space-name");});rejects([&]{validate_engineer_name("\xc2\xa0\xe3\x80\x80");});rejects([&]{validate_engineer_name("Name\nOther");});rejects([&]{validate_engineer_name(string(257,'a'));});rejects([&]{validate_engineer_name(string(1,char(255)));});
    validate_utc_timestamp("2000-02-29T00:00:00Z");
    for(const auto* value:{"2100-02-29T00:00:00Z","2026-00-01T00:00:00Z","2026-13-01T00:00:00Z","2026-04-31T00:00:00Z","2026-01-00T00:00:00Z"})rejects([&]{validate_utc_timestamp(value);});
    validate_utc_timestamp("2024-02-29T00:00:00Z");check(true);rejects([&]{validate_utc_timestamp("2026-02-29T00:00:00Z");});rejects([&]{validate_utc_timestamp("2026-11-29T24:00:00Z");});rejects([&]{validate_utc_timestamp("2026-11-29T00:00:00+03:00");});rejects([&]{make("Name","2026-11-29T12:34:56Z","../bad");});
    rejects([&]{make_decision(inputs,ranking,inputs[3].request.run_id,"Name","2026-11-29T12:34:56Z","violated");});rejects([&]{make_decision(inputs,ranking,"missing-run","Name","2026-11-29T12:34:56Z","missing");});
    auto nonLeading=make_decision(inputs,ranking,inputs[0].request.run_id,"Name","2026-11-29T12:34:56Z","manual-choice");check(nonLeading.at("run_id")==inputs[0].request.run_id);
    auto changed=inputs;changed[2].result_sha256=string(64,'0');rejects([&]{make_decision(changed,ranking,inputs[2].request.run_id,"Name","2026-11-29T12:34:56Z","changed-bytes");});
    changed=inputs;changed[0].result["frames"][1]["temperature_c"][0]=999;rejects([&]{make_decision(changed,ranking,inputs[2].request.run_id,"Name","2026-11-29T12:34:56Z","changed-alternative");});
    changed=inputs;changed[2].request.project.settings.max_c=101;rejects([&]{make_decision(changed,ranking,inputs[2].request.run_id,"Name","2026-11-29T12:34:56Z","changed-limit");});
    auto noPolicy=encode_ranking(rank_modes(inputs,"unspecified"));noPolicy["batch_id"]="decision-batch";rejects([&]{make_decision(inputs,noPolicy,inputs[2].request.run_id,"Name","2026-11-29T12:34:56Z","no-policy");});
    auto tampered=record;tampered["run_id"]=inputs[0].request.run_id;rejects([&]{validate_decision(tampered);});tampered=record;tampered["solver_version"]="other";rejects([&]{validate_decision(tampered);});tampered=record;tampered["ranking_snapshot"]["rows"][2]["constraints"]["checks"][0]["state"]="unknown";rejects([&]{validate_decision(tampered);});
    auto journal=new_decision_journal();validate_decision_journal(journal);check(journal.at("events").empty()&&journal.at("current_decision_id").is_null());
    auto saved=append_decision(journal,record);check(journal.at("events").empty()&&saved.at("events").size()==1);check(saved.at("current_decision_id")=="decision-one");rejects([&]{append_decision(saved,record);});
    auto stale=invalidate_decision(saved,"inputs_changed","2026-11-29T12:35:00Z");check(stale.at("current_decision_id").is_null()&&stale.at("events").size()==2);check(stale.at("events")[0]["record"]==record);check(invalidate_decision(stale,"still_changed","2026-11-29T12:35:10Z")==stale);
    auto second=make("Другой инженер","2026-11-29T12:36:00Z","decision-two");auto updated=append_decision(stale,second);check(updated.at("events").size()==3&&updated.at("current_decision_id")=="decision-two");
    auto replaced=append_decision(saved,second);check(replaced.at("events")[0]["record"]==record&&replaced.at("current_decision_id")=="decision-two");
    tampered=updated;tampered["current_decision_id"]="decision-one";rejects([&]{validate_decision_journal(tampered);});tampered=stale;tampered["events"][1]["decision_id"]="wrong";rejects([&]{validate_decision_journal(tampered);});
    check(Json::parse(updated.dump())==updated);
    cout<<checkCount<<" decision checks passed\n";return 0;
}catch(const exception& error){cerr<<error.what()<<'\n';return 1;}}
