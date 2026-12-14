// Ищет программу запуска MPI и проверяет доступность компонентов параллельного расчёта. Помогает
// сообщить пользователю, чего не хватает для запуска.

#pragma once
#include "run_controller.hpp"
#include <QFileInfo>
#include <QStandardPaths>
inline RunnerOptions mpi_options(int processes){
    using namespace std;
    if(processes!=1 && processes!=2 && processes!=4 && processes!=8)
        throw invalid_argument("Выберите 1, 2, 4 или 8 процессов MPI");
#ifdef Q_OS_WIN
    // Для запуска в Windows нужны исполнитель MPI, программа расчёта и процесс управления.
    auto directory=QCoreApplication::applicationDirPath();auto host=directory+"/lockingvalve_mpi_host.exe",solver=directory+"/lockingvalve_mpi.exe";
    auto runtime=QStandardPaths::findExecutable("mpiexec.exe");if(runtime.isEmpty())runtime=QStandardPaths::findExecutable("mpiexec.exe",{qEnvironmentVariable("ProgramFiles")+"/Microsoft MPI/Bin"});
    if(runtime.isEmpty()||!QFileInfo::exists(host)||!QFileInfo::exists(solver))throw runtime_error("MPI недоступна: нужны MS-MPI Runtime и файлы MPI-решателя рядом с приложением.");

    return {host,{runtime,solver,QString::number(processes)},30000,10000,true,processes};
#else
    const auto runtime=QStandardPaths::findExecutable("mpiexec");
    const auto solver=QCoreApplication::applicationDirPath()+"/lockingvalve_mpi";
    if(runtime.isEmpty()||!QFileInfo(solver).isExecutable())
        throw runtime_error("MPI недоступна. Проверьте mpiexec и наличие lockingvalve_mpi рядом с приложением.");
    return {runtime,{"-n",QString::number(processes),solver},30000,10000,true,processes};
#endif
}
