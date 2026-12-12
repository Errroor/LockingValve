#include "lockingvalve/project.hpp"
#include <iostream>
int main(int argc,char** argv){
    using namespace lockingvalve;
    try {
        if(argc!=3){std::cerr<<"Usage: lockingvalve_cli new|nir|demo|validate FILE\n";return 2;}
        std::string command=argv[1];
        if(command=="new")save_project(new_project("Untitled project"),argv[2]);
        else if(command=="nir")save_project(nir_project(),argv[2]);
        else if(command=="demo")save_project(demo_project(),argv[2]);
        else if(command=="validate"){
            auto p=open_project(argv[2]);auto errors=validate(p);
            for(auto& e:errors)std::cerr<<e.field<<": "<<e.message<<'\n';
            if(!errors.empty())return 1;
            std::cout<<(p.demonstration?"VALID DEMONSTRATION INPUT (not a physics result)":"VALID INPUT (not a physics result)")<<'\n';
        }else return 2;
        return 0;
    }catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
}
