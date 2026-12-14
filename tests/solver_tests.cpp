// Проверяет последовательный расчёт исходной конечно-объёмной модели, параметры сетки и
// корректность возвращаемых температур.

#include "lockingvalve/solver.hpp"
#include <algorithm>
#include <cmath>
#include <iostream>
#include <limits>
#include "lockingvalve/constants.hpp"
#include <stdexcept>
using namespace std;

using namespace lockingvalve;
namespace {
int checks=0;void check(bool ok,const char* message){++checks;if(!ok)throw runtime_error(message);}
template<class F>void rejects(F f){bool rejected=false;try{f();}catch(const exception&){rejected=true;}check(rejected,"Expected solver rejection");}
array<FaceCondition,4> insulated(){return {{{"insulated",0},{"insulated",0},{"insulated",0},{"insulated",0}}};}
double energy(const Mesh& m,const vector<double>& field){double sum=0;for(size_t k=0;k<field.size();++k)sum+=m.volumes[k]*field[k];return sum;}
double radial_error(size_t nr){
    auto mesh=make_mesh({.12,.26,.48},nr,2);auto boundary=insulated();boundary[0].type=boundary[1].type="temperature";ThermalOperator op(mesh,{1,1,1},boundary);vector<double> a(nr*2,20),b(a.size());for(int i=0;i<3000;++i){op.advance(a,b,op.stability_step(),{100,20,0,0});a.swap(b);}double error=0;for(size_t i=0;i<nr;++i){double exact=100-80*log(mesh.r_centers[i]/.12)/log(.26/.12);error=max(error,abs(a[mesh.index(i,0)]-exact));}return error;
}
double eigen_error(size_t nz,double maxDt,bool twoModes=false,bool semidiscrete=false){
    auto mesh=make_mesh({.12,.26,1.},2,nz);auto boundary=insulated();boundary[2].type=boundary[3].type="temperature";ThermalOperator op(mesh,{1,1,1},boundary);vector<double> a(mesh.nr*mesh.nz),b(a.size());
    auto exact=[&](double z,double t){if(twoModes)return sin(6*lockingvalve::pi*z)*exp(-36*lockingvalve::pi*lockingvalve::pi*t)+3*sin(2*lockingvalve::pi*z)*exp(-4*lockingvalve::pi*lockingvalve::pi*t);double eigenvalue=semidiscrete?4*pow(sin(lockingvalve::pi/(2*nz)),2)/(mesh.dz*mesh.dz):lockingvalve::pi*lockingvalve::pi;return sin(lockingvalve::pi*z)*exp(-eigenvalue*t);};
    for(size_t i=0;i<mesh.nr;++i)for(size_t j=0;j<nz;++j)a[mesh.index(i,j)]=exact(mesh.z_centers[j],0);
    double time=0,end=twoModes?.002:.02;while(time<end){double dt=min({maxDt,op.stability_step(),end-time});op.advance(a,b,dt,{});a.swap(b);time=dt==end-time?end:time+dt;}
    double error=0;for(size_t i=0;i<mesh.nr;++i)for(size_t j=0;j<nz;++j)error=max(error,abs(a[mesh.index(i,j)]-exact(mesh.z_centers[j],end)));return error;
}
}
int main(){try{
    auto mesh=make_mesh({.12,.26,.48},7,9);check(mesh.volumes.size()==63,"Mesh dimensions");double volume=0;for(double v:mesh.volumes)volume+=v;check(abs(volume-lockingvalve::pi*(.26*.26-.12*.12)*.48)<1e-14,"Cylindrical volume");check(mesh.r_faces.front()==.12&&mesh.r_faces.back()==.26,"Radial faces");check(mesh.z_faces.front()==0&&mesh.z_faces.back()==.48,"Axial faces");
    rejects([]{make_mesh({.12,.26,.48},0,2);});rejects([]{make_mesh({.26,.12,.48},2,2);});rejects([]{make_mesh({.12,.26,.48},1000001,2);});
    // Равномерно нагретая изолированная стенка должна сохранять начальную температуру.
    ThermalOperator isolated(mesh,{7800,520,35},insulated());vector<double> a(63,25),b(63);isolated.advance(a,b,isolated.stability_step(),{});check(a==b,"Constant insulated field changed");
    for(size_t k=0;k<a.size();++k)a[k]=20+double(k);
    double initialEnergy=energy(mesh,a);for(int n=0;n<100;++n){isolated.advance(a,b,isolated.stability_step(),{});a.swap(b);}check(abs(energy(mesh,a)-initialEnergy)<1e-12,"Insulated energy is not conserved");
    rejects([&]{isolated.advance(a,b,isolated.stability_step()*1.01,{});});rejects([&]{isolated.advance(a,a,isolated.stability_step(),{});});
    ThermalOperator part(mesh,{7800,520,35},insulated(),2,5);vector<double> halo(a.begin()+9,a.begin()+54),local(27);isolated.advance(a,b,min(part.stability_step(),isolated.stability_step()),{});part.advance_halo(halo,local,min(part.stability_step(),isolated.stability_step()),{});check(equal(local.begin(),local.end(),b.begin()+18),"Partition operator differs from the full stencil");rejects([&]{part.advance_halo(halo,halo,part.stability_step(),{});});
    auto hot=insulated();hot[0]={"convection",850};hot[1]={"convection",15};ThermalOperator op(mesh,{7800,520,35},hot);a.assign(63,25);for(int n=0;n<500;++n){op.advance(a,b,op.stability_step(),{500,25,0,0});a.swap(b);}check(*max_element(a.begin(),a.end())>25,"No convective heating");check(*min_element(a.begin(),a.end())>=25-1e-10&&*max_element(a.begin(),a.end())<=500+1e-10,"Discrete maximum principle failed");check(a[0]>a[mesh.index(6,0)],"Radial heat flow direction");
    auto one=make_mesh({.12,.26,.48},1,1);ThermalOperator single(one,{1,1,1},insulated());vector<double> x{25},y(1);single.advance(x,y,10,{});check(y[0]==25,"Single insulated cell");
    auto mixed=insulated();mixed[0]={"convection",7};mixed[1].type="temperature";mixed[2]={"convection",3};mixed[3].type="temperature";ThermalOperator mixedOp(one,{1,1,2},mixed);double dt=mixedOp.stability_step()*.3,section=one.volumes[0]/one.dz;double flux=2*lockingvalve::pi*.12*one.dz/(one.dr/4+1./7)*(100-25)+2*2*lockingvalve::pi*.26*one.dz/(one.dr/2)*(20-25)+section/(one.dz/4+1./3)*(80-25)+2*section/(one.dz/2)*(10-25);mixedOp.advance(x,y,dt,{100,20,80,10});check(abs(y[0]-(25+dt/one.volumes[0]*flux))<1e-12,"Mixed boundary flux or half-cell resistance");
    double radialCoarse=radial_error(8),radialFine=radial_error(16);check(radialFine<radialCoarse*.35,"Radial logarithmic steady solution convergence failed");
    auto p=demo_project();apply_teaching_conditions(p);check(validate_boundaries(p.modes[0].boundaries,true).empty(),"Teaching conditions incomplete");auto bc=p.modes[0].boundaries[0];check(profile_temperature(bc,0)==25,"Profile initial point");check(abs(profile_temperature(bc,*bc.points[1].time_s/2)-287.5)<1e-12,"Linear interpolation");check(profile_temperature(bc,10000)==550,"Holding the last point");bc.interpolation="previous";bc.jumps="right_continuous";check(profile_temperature(bc,*bc.points[1].time_s)==550,"Right continuous jump");bc.after_last="stop";rejects([&]{profile_temperature(bc,10000);});bc.points[0].temperature_c.reset();rejects([&]{profile_temperature(bc,0);});
    SolverRequest q{p,p.modes[0].id,"run-test","revision-test",7,9,123,10,40};auto j=encode_request(q);check(encode_request(decode_request(j))==j,"Request round trip");auto result=solve_sequential(q);check(result.frames.size()==5&&result.frames.back().time_s==123,"Output times and final step");check(result.frames[1].time_s==40&&result.frames[3].time_s==120,"Exact output schedule");auto output=encode_result(q,result);check(output.at("run_id")==q.run_id&&output.at("input_revision")==q.input_revision,"Result identity");check(output.at("demonstration")==true,"Demo provenance lost");
    validate_result(q,output);check(true,"Result contract");
    auto corrupt=output;corrupt["run_id"]="another-run";rejects([&]{validate_result(q,corrupt);});corrupt=output;corrupt["frames"].erase(1);rejects([&]{validate_result(q,corrupt);});corrupt=output;corrupt["frames"][1]["time_s"]=39.;rejects([&]{validate_result(q,corrupt);});corrupt=output;corrupt["frames"][1]["temperature_c"][0]=nullptr;rejects([&]{validate_result(q,corrupt);});corrupt=output;corrupt["mesh"]["r_centers_m"][0]=.2;rejects([&]{validate_result(q,corrupt);});corrupt=output;corrupt["units"]["temperature"]="K";rejects([&]{validate_result(q,corrupt);});
    auto bad=q;bad.project.modes[0].boundaries.clear();rejects([&]{solve_sequential(bad);});bad=q;bad.project.modes[0].boundaries[0].after_last="stop";bad.duration_s=5000;rejects([&]{solve_sequential(bad);});bad=q;bad.nr=0;rejects([&]{solve_sequential(bad);});
    bool cancelled=false;try{solve_sequential(q,[](double){return false;});}catch(const SolverCancelled&){cancelled=true;}check(cancelled,"Cancellation ignored");
    result.frames.pop_back();rejects([&]{encode_result(q,result);});j=encode_request(q);j["model"]="full-3d";rejects([&]{decode_request(j);});j=encode_request(q);j["mesh"]["radial_cells"]=7.5;rejects([&]{decode_request(j);});
    double coarse=eigen_error(16,1e-6),fine=eigen_error(32,1e-6);check(fine<coarse*.35,"Spatial convergence failed");double largeStep=eigen_error(128,1.5e-5,false,true),smallStep=eigen_error(128,3.75e-6,false,true);check(smallStep<largeStep*.3,"Temporal refinement failed");double petsc=eigen_error(96,1e-6,true);check(petsc<.002,"Independent two-mode heat test failed");
    cout<<checks<<" solver checks passed\nspatial errors: "<<coarse<<" -> "<<fine<<"\ntemporal errors: "<<largeStep<<" -> "<<smallStep<<"\nPETSc-formula test error: "<<petsc<<"\n";return 0;
}catch(const exception& e){cerr<<e.what()<<'\n';return 1;}}
