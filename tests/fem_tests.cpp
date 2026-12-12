#include "lockingvalve/fem.hpp"
#include "lockingvalve/control_points.hpp"
#include "lockingvalve/metrics.hpp"
#include <iostream>
using namespace lockingvalve;
void check(bool ok,const char* message){if(!ok)throw std::runtime_error(message);}
int main(){try{
    check(std::abs(nir_steam_temperature(0)-120.211545936)<1e-6,"IAPWS initial temperature");
    for(auto profile:{"cylinder","flange"}){
        auto p=nir_project();p.fem->profile=profile;
        check(encode(decode(encode(p)))==encode(p),"FEM project round trip");
        if(p.fem->profile=="flange"){SolverRequest meshRequest{p,p.modes[1].id,"mesh","revision",32,48,60,10,60};check(make_fem_mesh(meshRequest).at("radial_cells")==50,"SI conversion preserves the published CLI mesh");}
        SolverRequest q{p,p.modes[1].id,"fem-test","fem-revision",8,12,9000,10,60};
        auto saved=encode_request(q);q=decode_request(saved);
        auto result=encode_result(q,solve_sequential(q));validate_result(q,result);
        check(result.at("model")==fem_model,"New model identity");
        auto points=default_points(result);check(points.size()==3,"FEM default probes");
        double center=*point_temperature(result,result.at("frames").size()-1,points[1]);
        check(std::abs(center-result.at("nir_summary").at("center_C").get<double>())<1e-8,"P1 centre agrees with kernel history");
        auto metrics=analyze_metrics(result);auto target=evaluate_target(metrics,p.evaluation.target,p.settings);
        check(target.time_s&&*target.time_s>7000,"Real centre target crossing");
        check(std::abs(center-(p.fem->profile=="cylinder"?475.461:469.099))<.002,"NIR reference final temperature");
        if(p.fem->profile=="flange"){
            bool rejected=false;try{locate_point(result,{"cutout",.17,0});}catch(const std::invalid_argument&){rejected=true;}check(rejected,"Void probe rejected");
        }
        bool cancelled=false;try{solve_sequential(q,[](double){return false;});}catch(const SolverCancelled&){cancelled=true;}check(cancelled,"Real FEM cancellation");
    }
    std::cout<<"FEM model, fields, probes, target, archive schema and cancellation passed\n";return 0;
}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}}
