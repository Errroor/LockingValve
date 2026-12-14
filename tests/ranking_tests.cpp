// Проверяет порядок допустимых режимов и причины исключения вариантов, нарушающих ограничения или
// не имеющих достаточных данных.

#include "ranking_fixture.hpp"
#include <algorithm>
#include <iostream>
using namespace std;

using namespace lockingvalve;
namespace {int checkCount=0;void check(bool ok){++checkCount;if(!ok)throw runtime_error("Ranking check failed at "+to_string(checkCount));}}
int main(){try{
    auto inputs=ranking_fixture::inputs();auto report=rank_modes(inputs,time_margin_order);
    check(report.ranked&&report.comparable&&report.state=="ranked");check(report.order==vector<size_t>({2,1,0}));
    check(report.rows[2].target_time_s==60&&report.rows[0].target_time_s==120);
    check(report.rows[3].state=="excluded"&&!report.rows[3].candidate&&!report.rows[3].rank);
    check(report.rows[3].reason.find("Нарушены")!=string::npos&&report.rows[3].constraints.has_violations);
    check(report.rows[3].target_time_s==60&&report.rows[3].margins[0]==-100);
    check(report.leading_run_ids==vector<string>{inputs[2].request.run_id});
    check(report.rows[2].margins[0]==45&&report.rows[1].margins[0]==37);
    // Перестановка входных данных не должна менять результат выбора.
    auto shuffled=inputs;reverse(shuffled.begin(),shuffled.end());auto again=rank_modes(shuffled,time_margin_order);
    check(again.leading_run_ids==report.leading_run_ids);vector<string> first,second;for(auto i:report.order)first.push_back(report.rows[i].run_id);for(auto i:again.order)second.push_back(again.rows[i].run_id);check(first==second);
    auto noPolicy=rank_modes(inputs,"unspecified");check(noPolicy.state=="policy_required"&&noPolicy.order.empty()&&!noPolicy.ranked&&noPolicy.leading_run_ids.empty());
    check(noPolicy.rows[0].candidate&&!noPolicy.rows[0].rank);check(rank_modes(inputs,"unknown").state=="policy_required");
    check(encode_ranking(noPolicy).at("order_keys").empty());
    // Создаём режим с теми же показателями, чтобы проверить равенство мест.
    auto twin=inputs[1];twin.request.mode_id=inputs[3].request.mode_id;twin.request.run_id="twin";twin.result["mode_id"]=twin.request.mode_id;twin.result["run_id"]="twin";
    auto tied=rank_modes({inputs[1],twin,inputs[0]},time_margin_order);check(tied.leading_run_ids.size()==2&&tied.rows[0].rank==1&&tied.rows[1].rank==1&&tied.rows[2].rank==3);
    auto near=twin;near.result["frames"][3]["temperature_c"][3]=63.00000001;auto close=rank_modes({inputs[1],near},time_margin_order);check(close.rows[0].rank==1&&close.rows[1].rank==2);
    check(tied.rows[0].order_reason.find("равны")!=string::npos);
    auto difference=twin;difference.result["frames"][1]["temperature_c"]={50,50,50,50};difference.result["frames"][2]["temperature_c"]={55,55,55,55};difference.result["frames"][3]["temperature_c"]={63,63,63,63};
    auto delta=rank_modes({inputs[1],difference},time_margin_order);check(delta.order.front()==1&&delta.rows[0].margins[0]==delta.rows[1].margins[0]&&*delta.rows[1].margins[1]>*delta.rows[0].margins[1]);
    difference.result["frames"][3]["temperature_c"]={60,61,62,63};auto rate=rank_modes({inputs[1],difference},time_margin_order);
    check(rate.order.front()==1&&rate.rows[0].margins[1]==rate.rows[1].margins[1]&&*rate.rows[1].margins[2]>*rate.rows[0].margins[2]);
    check(report.rows[0].margins[0]>report.rows[1].margins[0]&&*report.rows[0].rank>*report.rows[1].rank);
    auto missing=inputs[0];missing.request.project.evaluation.target.source.clear();auto unknown=rank_modes({missing},time_margin_order);check(unknown.state=="no_candidates"&&!unknown.rows[0].candidate&&unknown.rows[0].reason.find("цели")!=string::npos);
    missing=inputs[0];missing.request.project.settings.target_c=1000;check(rank_modes({missing},time_margin_order).state=="no_candidates");
    missing=inputs[0];missing.request.project.evaluation.criteria[0].source.clear();check(!rank_modes({missing},time_margin_order).rows[0].candidate);
    missing=inputs[0];missing.result=nullptr;check(rank_modes({missing},time_margin_order).state=="no_candidates");
    missing=inputs[0];missing.result["run_id"]="wrong";check(!rank_modes({missing},time_margin_order).rows[0].candidate);
    missing=inputs[0];missing.result["frames"][1]["temperature_c"][0]=nullptr;check(!rank_modes({missing},time_margin_order).rows[0].candidate);
    auto failed=inputs[0];failed.state="failed";failed.message="Synthetic worker failure";auto partial=rank_modes({failed,inputs[1]},time_margin_order);
    check(partial.ranked&&partial.partial&&!partial.rows[0].candidate&&partial.order==vector<size_t>{1});
    check(partial.rows[0].reason.find("Synthetic worker failure")!=string::npos);
    failed.state="cancelled";check(!rank_modes({failed},time_margin_order).rows[0].candidate);
    failed.state="running";check(rank_modes({failed,inputs[1]},time_margin_order).state=="pending");
    auto changed=inputs[0];changed.request.nr=3;auto incompatible=rank_modes({changed,inputs[1]},time_margin_order);
    check(!incompatible.comparable&&!incompatible.ranked&&incompatible.order.empty());check(std::find(incompatible.differences.begin(),incompatible.differences.end(),"mesh")!=incompatible.differences.end());
    changed=inputs[0];changed.request.project.geometry.length_mm=490;check(!rank_modes({changed,inputs[1]},time_margin_order).comparable);
    changed=inputs[0];changed.request.project.material.conductivity=36;check(!rank_modes({changed,inputs[1]},time_margin_order).comparable);
    changed=inputs[0];changed.request.project.initial_c=30;check(!rank_modes({changed,inputs[1]},time_margin_order).comparable);
    changed=inputs[0];changed.request.max_step_s=.5;check(!rank_modes({changed,inputs[1]},time_margin_order).comparable);
    changed=inputs[0];changed.request.project.settings.max_c=101;check(!rank_modes({changed,inputs[1]},time_margin_order).comparable);
    changed=inputs[0];changed.request.project.evaluation.criteria[0].equality="violation";check(!rank_modes({changed,inputs[1]},time_margin_order).comparable);
    changed=inputs[0];changed.request.input_revision="other";check(!rank_modes({changed,inputs[1]},time_margin_order).comparable);
    changed=inputs[0];changed.result["model"]="other-model";check(!rank_modes({changed,inputs[1]},time_margin_order).comparable);
    changed=inputs[0];changed.result["solver_version"]="sequential-fvm-2";check(!rank_modes({changed,inputs[1]},time_margin_order).comparable);
    changed=inputs[0];changed.result["schema_version"]=2;check(!rank_modes({changed,inputs[1]},time_margin_order).comparable);
    changed=inputs[0];changed.request.project.demonstration=false;changed.result["demonstration"]=false;check(!rank_modes({changed,inputs[1]},time_margin_order).comparable);
    auto mpi=inputs;for(auto& input:mpi){input.mpi=true;input.processes=2;input.result["format"]="lockingvalve-mpi-result";input.result["solver_version"]="mpi-fvm-1";input.result["execution"]={{"implementation","mpi"},{"processes",2},{"partition","radial-slabs"}};}
    check(rank_modes(mpi,time_margin_order).order==report.order);check(!rank_modes({inputs[0],mpi[1]},time_margin_order).comparable);
    check(encode_ranking(rank_modes(mpi,time_margin_order)).at("rows")[0]["execution"]["processes"]==2);
    mpi[0].processes=1;check(!rank_modes({mpi[0]},time_margin_order).rows[0].candidate);
    check(!rank_modes({inputs[0],inputs[0]},time_margin_order).comparable);
    changed=inputs[0];changed.request.run_id="new-run";changed.result["run_id"]="new-run";check(!rank_modes({inputs[0],changed},time_margin_order).comparable);
    check(rank_modes({},time_margin_order).state=="unavailable");check(rank_modes(vector<RankingInput>(65,inputs[0]),time_margin_order).state=="unavailable");
    auto initial=inputs[0];initial.request.project.settings.target_c=25;auto zero=rank_modes({initial},time_margin_order);check(zero.rows[0].candidate&&zero.rows[0].target_time_s==0&&zero.ranked);
    auto encoded=encode_ranking(report);check(encoded.at("weights").is_null()&&!encoded.at("engineer_confirmed").get<bool>());check(encoded.at("rows")[0]["constraints"]["request"]==encode_request(inputs[0].request));
    check(encoded.at("rows")[0]["mode_parameters"]["id"]==inputs[0].request.mode_id&&encoded.at("rows")[3]["rank"].is_null());
    check(encoded.at("policy")==time_margin_order&&encoded.at("order")==Json({2,1,0}));
    cout<<checkCount<<" ranking checks passed\n";return 0;
}catch(const exception& error){cerr<<error.what()<<'\n';return 1;}}
