// Создаёт и проверяет файлы проектов из командной строки. Позволяет подготовить исходные данные
// без запуска графического интерфейса.

#include "lockingvalve/project.hpp"
#include <iostream>
using namespace std;

int main(int argc,char** argv){
    using namespace lockingvalve;
    try {
        if(argc!=3){cerr<<"Usage: lockingvalve_cli new|nir|demo|validate FILE\n";return 2;}
        string command=argv[1];
        if(command=="new")save_project(new_project("Untitled project"),argv[2]);
        else if(command=="nir")save_project(nir_project(),argv[2]);
        else if(command=="demo")save_project(demo_project(),argv[2]);
        // Команда проверки читает проект с диска и выводит замечания без изменения файла.
        else if(command=="validate"){
            auto p=open_project(argv[2]);auto errors=validate(p);
            for(auto& e:errors)cerr<<e.field<<": "<<e.message<<'\n';
            if(!errors.empty())return 1;
            cout<<(p.demonstration?"VALID DEMONSTRATION INPUT (not a physics result)":"VALID INPUT (not a physics result)")<<'\n';
        }else return 2;
        return 0;
    }catch(const exception& e){cerr<<e.what()<<'\n';return 1;}
}
