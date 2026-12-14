// Проверяет граничные условия. Сверяет значения профиля между заданными моментами и реакцию на
// ошибки во временных точках.

#include "lockingvalve/project.hpp"
#include <fstream>
#include <iostream>
#include <limits>
#include <stdexcept>
using namespace std;

using namespace lockingvalve;
int main(int argc,char** argv){
    int count=0;auto check=[&](bool ok,const char* message){++count;if(!ok)throw runtime_error(message);};
    auto rejects=[&](auto action){bool rejected=false;try{action();}catch(const exception&){rejected=true;}check(rejected,"Invalid boundary JSON accepted");};
    try{
        auto draft=new_boundaries();check(validate_boundaries(draft,false).empty(),"Empty draft rejected");check(!validate_boundaries(draft,true).empty(),"Incomplete draft accepted as complete");
        auto b=draft;for(auto& x:b){x.type="insulated";x.source="Test fixture only";}
        auto& heated=b[0];heated.type="convection";heated.transfer=850.;heated.interpolation="linear";heated.jumps="reject";heated.after_last="hold";heated.points={{0.,25.},{60.,100.},{120.,200.}};
        check(validate_boundaries(b,true).empty(),"Complete fixture rejected");
        // После преобразования в JSON и обратно должны сохраниться все условия теплообмена.
        auto original=encode_boundaries(b);check(encode_boundaries(decode_boundaries(original))==original,"Boundary round trip");
        auto p=demo_project();p.modes[0].boundaries=b;check(encode(decode(encode(p)))==encode(p),"Project loses boundaries");
        auto copy=p.modes[0];copy.boundaries[0].points[0].temperature_c=99.;check(p.modes[0].boundaries[0].points[0].temperature_c==25.,"Copied profile shares points");
        for(double t:{60.,-1.,numeric_limits<double>::quiet_NaN(),numeric_limits<double>::infinity()}){auto invalid=b;invalid[0].points[2].time_s=t;check(!validate_boundaries(invalid,false).empty(),"Invalid temporal axis accepted");}
        auto invalid=b;invalid[0].points[1].temperature_c=numeric_limits<double>::infinity();check(!validate_boundaries(invalid,false).empty(),"Infinite temperature accepted");rejects([&]{encode_boundaries(invalid);});
        invalid=b;invalid[0].transfer=0.;check(!validate_boundaries(invalid,false).empty(),"Zero convection coefficient accepted");
        invalid=b;invalid[0].transfer.reset();check(!validate_boundaries(invalid,true).empty(),"Convection without coefficient accepted");
        invalid=b;invalid[0].interpolation="unspecified";check(!validate_boundaries(invalid,true).empty(),"Interpolation silently defaulted");
        invalid=b;invalid[0].jumps="unspecified";check(!validate_boundaries(invalid,true).empty(),"Jump rule silently defaulted");
        invalid=b;invalid[0].after_last="unspecified";check(!validate_boundaries(invalid,true).empty(),"End rule silently defaulted");
        invalid=b;invalid[0].interpolation="previous";check(!validate_boundaries(invalid,true).empty(),"Contradictory step rule accepted");invalid[0].jumps="right_continuous";check(validate_boundaries(invalid,true).empty(),"Explicit step rule rejected");
        invalid=b;invalid.pop_back();check(!validate_boundaries(invalid,true).empty(),"Missing end boundary accepted");
        auto j=original;j[0]["points"][0]["time_s"]="0";rejects([&]{decode_boundaries(j);});
        j=original;j[0]["interpolation"]="guess";rejects([&]{decode_boundaries(j);});
        j=original;j.push_back(j[0]);rejects([&]{decode_boundaries(j);});
        if(argc>1){auto legacy=open_project(filesystem::path(argv[1])/"demo-project-v2.json");check(legacy.modes[0].boundaries.empty(),"Legacy boundary conditions were invented");check(decode(encode(legacy)).modes[0].boundaries.empty(),"Legacy draft changed during migration");}
        check(encode_boundaries(b)==original,"Validation changed source points");
        cout<<count<<" boundary checks passed\n";return 0;
    }catch(const exception& e){cerr<<e.what()<<'\n';return 1;}
}
