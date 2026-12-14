// Проверяет подключение модели НИР к приложению. Охватывает сетку, нагрев стенки, контрольные
// точки, целевую температуру и ограничения режимов.

#include "lockingvalve/heating_limits.hpp"
#include "lockingvalve/fem.hpp"
#include "lockingvalve/control_points.hpp"
#include "lockingvalve/metrics.hpp"
#include <iostream>
#include "lockingvalve/constraint_check.hpp"
using namespace std;

using namespace lockingvalve;
void check(bool ok,const char* message){if(!ok)throw runtime_error(message);}
int main(){try{
    check(abs(nir_steam_temperature(0)-120.211545936)<1e-6,"IAPWS initial temperature");
    check(!WallSection{150,100}.exceeded() && WallSection{150.00001,100}.exceeded(),"Strict positive gap");
    check(!WallSection{100,190}.exceeded() && !WallSection{600,550}.exceeded(),"No cooling or undefined-limit alarm");
    // Для управляемого прогрева проверяем собственные параметры шаблона отдельно от условий НИР.
    auto control=controlled_project();
    auto retired=encode(control);
    retired["template"]["id"]="constant-alpha-v1";
    bool blocked=false;
    try{(void)decode(retired);}catch(const exception&){blocked=true;}
    check(blocked,"Retired profile must not be silently reinterpreted");
    check(controlled(decode(encode(control))),"Controlled template round trip");
    check(wall_limit(200)==50 && wall_limit(425)==25 && wall_limit(475)==15,"Wall limits");
    check(rate_limit(0)==4 && rate_limit(497)==1.5,"Base rate caps");
    for(size_t i=0;i<3;++i){
        SolverRequest study{control,control.modes[i].id,"control","revision",12,20,21000,15,15};
        auto r=encode_result(study,solve_sequential(study));
        auto checks=check_constraints(&study,r);
        check(checks.all_evaluated && checks.has_violations==(i==2),"Controlled limits");
        check(checks.checks[2].checked_samples==1397,"Full 60 second windows");
        check(r["nir_summary"]["target_reached"]==true,"497 C reached within 0.01 C");
        check(control.settings.target_c==497. && control.settings.tolerance_c==.01,"Controlled goal");
        check(control.modes[i].boundaries.front().points.back().temperature_c==497.,"Steam plateau");
        check(abs(r["nir_summary"]["center_C"].get<double>()-497.)<=.01,"Warm wall");
        auto section=wall_section(r["frames"][8]["temperature_c"],21,10);
        check(section.inner>section.outer && section.outer>90,"Metal heats from inside");
        if(i==2){
            auto frame=review_wall(r,60,control.settings);
            check(frame.red[10] && !frame.red[0],"Flange still exceeds limit after thin wall cools relative to steam");
            check(checks.checks[3].first_violation_s==45,"First violation");
            check(checks.checks[3].time_s==150,"Worst wall time");
            study.output_interval_s=60;
            bool failed=false;
            try{validate_fem_request(study);}catch(const invalid_argument&){failed=true;}
            check(failed,"Sparse output would lose transient peaks");
        }else if(i==0){
            auto time=r["nir_summary"]["target_time_s"].get<double>();
            check(time>10000 && time<18000,"A reference time");
            study.project.settings.max_rate_c_min=2.;
            check(check_constraints(&study,r).checks[2].state=="violated","Stricter user cap");
            study.project.settings.max_rate_c_min.reset();
            check(!check_constraints(&study,r).all_evaluated,"Missing cap cannot pass");
        }
    }
    check(control.modes.size()==3 && control.modes.back().included,"C included in controlled batch");
    SolverRequest emergency{control,control.modes.back().id,"emergency","revision",12,20,21000,15,15};
    auto data=encode_result(emergency,solve_sequential(emergency));
    auto dual=review_wall(data,8,control.settings);
    check(dual.rate && dual.rate->margin() < -20 && dual.gap.margin() < -50,"C violates both limits at 120 s");
    auto rejected=check_constraints(&emergency,data);
    check(rejected.checks[2].state=="violated" && rejected.checks[3].state=="violated","C fails rate and wall checks");
    auto model=nir_project();
    SolverRequest shortRun{model,model.modes[0].id,"window","revision",3,7,120,10,20};
    check(valid_partition(shortRun,8)&&!valid_partition(shortRun,9),"MPI splits axial node rows");
    auto& rules=shortRun.project.evaluation.criteria;
    for(auto& rule:rules){
        rule.region="whole_model";rule.interval="all";rule.equality="allow";rule.source="test";
    }
    auto& settings=shortRun.project.settings;
    settings.max_c=600;settings.max_delta_c=200;settings.max_rate_c_min=100;
    const auto fields=encode_result(shortRun,solve_sequential(shortRun));
    auto report=check_constraints(&shortRun,fields);
    check(report.checks[2].checked_samples==4,"60 second windows end at 60, 80, 100, 120 s");
    rules[2].interval="range";rules[2].start_s=40;rules[2].end_s=120;
    report=check_constraints(&shortRun,fields);
    check(report.checks[2].checked_samples==2,"Only complete windows inside the selected range count");
    check(fields.at("nir_summary").at("target_time_s").is_null(),"Short run cannot reach 450 C");
    for(auto profile:{"cylinder","flange"}){
        auto p=nir_project();p.fem->profile=profile;
        check(encode(decode(encode(p)))==encode(p),"FEM project round trip");
        if(p.fem->profile=="flange"){SolverRequest meshRequest{p,p.modes[1].id,"mesh","revision",32,48,60,10,60};check(make_fem_mesh(meshRequest).at("radial_cells")==50,"SI conversion preserves the published CLI mesh");}
        SolverRequest q{p,p.modes[1].id,"fem-test","fem-revision",8,12,9000,10,60};
        auto saved=encode_request(q);q=decode_request(saved);
        auto result=encode_result(q,solve_sequential(q));validate_result(q,result);
        check(result.at("model")==fem_model,"New model identity");
        auto points=default_points(result);check(points.size()==3,"FEM default probes");
        auto probes = points;
        probes.push_back({"Inside triangle", .12431, .06247});
        for (const auto& point : probes) {
            const auto series = point_series(result, point);
            check(series.size() == result.at("frames").size(), "All frames sampled");
            for (size_t i = 0; i < series.size(); ++i) {
                check(series[i].time_s == result.at("frames")[i].at("time_s"), "Probe time");
                check(series[i].temperature_c == point_temperature(result, i, point), "P1 series matches single sample");
            }
        }
        double center=*point_temperature(result,result.at("frames").size()-1,points[1]);
        check(abs(center-result.at("nir_summary").at("center_C").get<double>())<1e-8,"P1 centre agrees with kernel history");
        auto metrics=analyze_metrics(result);auto target=evaluate_target(metrics,p.evaluation.target,p.settings);
        check(target.time_s&&*target.time_s>7000,"Real centre target crossing");
        check(abs(center-(p.fem->profile=="cylinder"?475.461:469.099))<.002,"NIR reference final temperature");
        if(p.fem->profile=="flange"){
            bool rejected=false;try{locate_point(result,{"cutout",.17,0});}catch(const invalid_argument&){rejected=true;}check(rejected,"Void probe rejected");
        }
        bool cancelled=false;try{solve_sequential(q,[](double){return false;});}catch(const SolverCancelled&){cancelled=true;}check(cancelled,"Real FEM cancellation");
    }
    cout<<"FEM model, fields, probes, target, archive schema and cancellation passed\n";return 0;
}catch(const exception& e){cerr<<e.what()<<'\n';return 1;}}
