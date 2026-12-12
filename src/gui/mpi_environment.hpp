#pragma once
#include "run_controller.hpp"
#include <QFileInfo>
#include <QStandardPaths>
inline RunnerOptions mpi_options(int processes){
    auto directory=QCoreApplication::applicationDirPath();auto host=directory+"/lockingvalve_mpi_host.exe",solver=directory+"/lockingvalve_mpi.exe";
    auto runtime=QStandardPaths::findExecutable("mpiexec.exe");if(runtime.isEmpty())runtime=QStandardPaths::findExecutable("mpiexec.exe",{qEnvironmentVariable("ProgramFiles")+"/Microsoft MPI/Bin"});
    if(runtime.isEmpty()||!QFileInfo::exists(host)||!QFileInfo::exists(solver))throw std::runtime_error("MPI недоступна: нужны MS-MPI Runtime и файлы MPI-решателя рядом с приложением. Можно выбрать последовательный расчёт.");
    if(processes<1||processes>64)throw std::invalid_argument("Число MPI-процессов должно быть от 1 до 64");
    return {host,{runtime,solver,QString::number(processes)},30000,10000,true,processes};
}
