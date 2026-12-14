// Выбирает параллельный решатель по типу проекта. Для МКЭ вызывает solve_fem_mpi, для старых
// проектов сохраняет конечно-объёмный расчёт с радиальным разбиением.

#include "lockingvalve/mpi_solver.hpp"
#include <algorithm>
#include <iostream>
#include <limits>
namespace lockingvalve {
using namespace std;

namespace {
void mpi_check(int code){if(code!=MPI_SUCCESS){char message[MPI_MAX_ERROR_STRING];int length=0;MPI_Error_string(code,message,&length);throw runtime_error(string(message,size_t(length)));}}
}
// Остаток от деления распределяем между первыми процессами, по одной ячейке на процесс.
RadialPartition radial_partition(size_t nr,int rank,int processes){
    if(processes<=0||processes>64||size_t(processes)>nr||rank<0||rank>=processes)throw invalid_argument("MPI requires 1..min(radial cells,64) processes");
    size_t base=nr/size_t(processes),remainder=nr%size_t(processes);return {size_t(rank)*base+min(size_t(rank),remainder),base+(size_t(rank)<remainder?1:0)};
}
// Для МКЭ сразу переходим в общее ядро НИР, где сетка делится вдоль оси.
SolverResult solve_mpi(const SolverRequest& q,MPI_Comm comm,const function<bool(double)>& progress,const FrameObserver& preview){
    if(q.project.fem){int comparison=0;MPI_Comm_compare(comm,MPI_COMM_WORLD,&comparison);if(comparison!=MPI_IDENT&&comparison!=MPI_CONGRUENT)throw invalid_argument("FEM currently requires MPI_COMM_WORLD");return solve_fem_mpi(q,progress,preview);}
    int rank=0,processes=0;mpi_check(MPI_Comm_rank(comm,&rank));mpi_check(MPI_Comm_size(comm,&processes));
    try{
        auto validated=encode_request(q);(void)validated;auto partition=radial_partition(q.nr,rank,processes);
        auto mode=find_if(q.project.modes.begin(),q.project.modes.end(),[&](auto& m){return m.id==q.mode_id;});
        array<BoundaryCondition,4> boundaries;array<FaceCondition,4> conditions;const char* names[]={"inner_wall","outer_wall","z_min","z_max"};
        for(int side=0;side<4;++side){auto it=find_if(mode->boundaries.begin(),mode->boundaries.end(),[&](auto& b){return b.region==names[side];});boundaries[side]=*it;conditions[side]={it->type,it->transfer.value_or(0)};}
        SolverResult result;result.mesh=make_mesh(geometry_si(q.project),q.nr,q.nz);auto& material=q.project.material;
        ThermalOperator op(result.mesh,{*material.density,*material.heat_capacity,*material.conductivity},conditions,partition.begin,partition.begin+partition.count);
        double localLimit=op.stability_step();mpi_check(MPI_Allreduce(&localLimit,&result.stability_step_s,1,MPI_DOUBLE,MPI_MIN,comm));
        size_t localSize=partition.count*q.nz;vector<double> current(localSize+2*q.nz,*q.project.initial_c),next(localSize);
        vector<int> counts(size_t(processes),0),offsets(size_t(processes),0);for(int r=0;r<processes;++r){auto p=radial_partition(q.nr,r,processes);counts[size_t(r)]=int(p.count*q.nz);offsets[size_t(r)]=int(p.begin*q.nz);}
        auto collect=[&](double time){Frame frame{time,{}};if(rank==0)frame.temperature.resize(q.nr*q.nz);mpi_check(MPI_Gatherv(current.data()+q.nz,int(localSize),MPI_DOUBLE,rank==0?frame.temperature.data():nullptr,counts.data(),offsets.data(),MPI_DOUBLE,0,comm));if(rank==0)result.frames.push_back(move(frame));};
        auto report=[&](double fraction){int cancel=progress&&!progress(fraction),anyCancel=0;mpi_check(MPI_Allreduce(&cancel,&anyCancel,1,MPI_INT,MPI_MAX,comm));if(anyCancel)throw SolverCancelled();};
        collect(0);report(0);double time=0,compute=0;size_t outputIndex=1;double nextOutput=min(q.duration_s,q.output_interval_s);
        while(time<q.duration_s){
            double target=nextOutput;for(auto& b:boundaries)if(b.type!="insulated")for(auto& point:b.points)if(*point.time_s>time)target=min(target,*point.time_s);
            double dt=min({q.max_step_s,result.stability_step_s,target-time});if(!(dt>0&&time+dt>time)||result.steps>=5000000)throw runtime_error("Invalid MPI time step or step limit exceeded");
            double started=MPI_Wtime();int left=rank?rank-1:MPI_PROC_NULL,right=rank+1<processes?rank+1:MPI_PROC_NULL;
            mpi_check(MPI_Sendrecv(current.data()+q.nz,int(q.nz),MPI_DOUBLE,left,10,current.data()+localSize+q.nz,int(q.nz),MPI_DOUBLE,right,10,comm,MPI_STATUS_IGNORE));
            mpi_check(MPI_Sendrecv(current.data()+localSize,int(q.nz),MPI_DOUBLE,right,11,current.data(),int(q.nz),MPI_DOUBLE,left,11,comm,MPI_STATUS_IGNORE));
            array<double,4> values{};for(int side=0;side<4;++side)if(boundaries[side].type!="insulated")values[side]=profile_temperature(boundaries[side],time);
            op.advance_halo(current,next,dt,values);copy(next.begin(),next.end(),current.begin()+q.nz);compute+=MPI_Wtime()-started;
            time=dt==target-time?target:time+dt;++result.steps;
            if(time==nextOutput){collect(time);++outputIndex;nextOutput=min(q.duration_s,outputIndex*q.output_interval_s);}
            if(result.steps%100==0||time==q.duration_s)report(time/q.duration_s);
        }
        mpi_check(MPI_Allreduce(&compute,&result.compute_s,1,MPI_DOUBLE,MPI_MAX,comm));return result;
    }catch(const SolverCancelled&){throw;}
    catch(const exception& e){cerr<<"MPI rank "<<rank<<": "<<e.what()<<endl;MPI_Abort(comm,1);throw;}
}
}
