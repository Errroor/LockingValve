// Имитирует ответы внешнего процесса для тестов контроллера. Позволяет воспроизводить сбои и
// отмену независимо от длительности реального расчёта.

// Эту программу запускают только тесты контроллера. Искусственные поля в приложение не передаются.
#include "lockingvalve/solver.hpp"
#include <QCoreApplication>
#include <QFile>
#include <QThread>
#include <iostream>
using namespace std;

using namespace lockingvalve;
int main(int argc,char** argv){
    QCoreApplication app(argc,argv);auto args=app.arguments();if(args.size()!=5)return 4;
    QFile input(args[2]);if(!input.open(QIODevice::ReadOnly))return 5;
    auto request=decode_request(Json::parse(input.readAll().toStdString()));auto scenario=args[1];
    // Подменяем события рабочего процесса, чтобы воспроизводить ошибки протокола.
    auto send=[&](const Json& event){cout<<event.dump()<<endl;};
    if(scenario=="silent"){QThread::msleep(10000);return 1;}
    if(scenario=="malformed"){cout<<"not-json"<<endl;return 0;}
    if(scenario=="truncated"){cout<<"{\"state\":"<<flush;return 0;}
    if(scenario=="identity"){send({{"state","running"},{"run_id","other-run"},{"progress",.2}});return 0;}
    send({{"state","running"},{"run_id",request.run_id},{"progress",.2}});
    if(scenario=="regression"){send({{"state","running"},{"run_id",request.run_id},{"progress",.1}});return 0;}
    if(scenario=="failure"||(scenario=="fail-first"&&request.mode_id==request.project.modes.front().id)){cerr<<"fixture stderr details"<<endl;send({{"state","failed"},{"run_id",request.run_id},{"error",{{"code","TEST_FAILURE"},{"message","fixture solver error"}}}});return 3;}
    if(scenario=="hang"){QThread::msleep(10000);return 1;}
    if(scenario=="late-complete")QThread::msleep(100);
    if(scenario!="no-result"){
        auto result=encode_result(request,solve_sequential(request));if(scenario=="bad-result")result["run_id"]="wrong-run";
        QFile output(args[3]);if(!output.open(QIODevice::WriteOnly))return 6;output.write(QByteArray::fromStdString(result.dump()));output.close();
    }
    send({{"state","completed"},{"run_id",request.run_id},{"progress",1}});return 0;
}
