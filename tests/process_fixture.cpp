// Executed only by controller tests. No simulated fields enter the application.
#include "lockingvalve/solver.hpp"
#include <QCoreApplication>
#include <QFile>
#include <QThread>
#include <iostream>
using namespace lockingvalve;
int main(int argc,char** argv){
    QCoreApplication app(argc,argv);auto args=app.arguments();if(args.size()!=5)return 4;
    QFile input(args[2]);if(!input.open(QIODevice::ReadOnly))return 5;
    auto request=decode_request(Json::parse(input.readAll().toStdString()));auto scenario=args[1];
    auto send=[&](const Json& event){std::cout<<event.dump()<<std::endl;};
    if(scenario=="silent"){QThread::msleep(10000);return 1;}
    if(scenario=="malformed"){std::cout<<"not-json"<<std::endl;return 0;}
    if(scenario=="truncated"){std::cout<<"{\"state\":"<<std::flush;return 0;}
    if(scenario=="identity"){send({{"state","running"},{"run_id","other-run"},{"progress",.2}});return 0;}
    send({{"state","running"},{"run_id",request.run_id},{"progress",.2}});
    if(scenario=="regression"){send({{"state","running"},{"run_id",request.run_id},{"progress",.1}});return 0;}
    if(scenario=="failure"||(scenario=="fail-first"&&request.mode_id==request.project.modes.front().id)){std::cerr<<"fixture stderr details"<<std::endl;send({{"state","failed"},{"run_id",request.run_id},{"error",{{"code","TEST_FAILURE"},{"message","fixture solver error"}}}});return 3;}
    if(scenario=="hang"){QThread::msleep(10000);return 1;}
    if(scenario=="late-complete")QThread::msleep(100);
    if(scenario!="no-result"){
        auto result=encode_result(request,solve_sequential(request));if(scenario=="bad-result")result["run_id"]="wrong-run";
        QFile output(args[3]);if(!output.open(QIODevice::WriteOnly))return 6;output.write(QByteArray::fromStdString(result.dump()));output.close();
    }
    send({{"state","completed"},{"run_id",request.run_id},{"progress",1}});return 0;
}
