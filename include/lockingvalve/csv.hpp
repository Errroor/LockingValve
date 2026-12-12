#pragma once
#include "solver.hpp"
#include "control_points.hpp"
#include <functional>
#include <string_view>
namespace lockingvalve {
enum class CsvKind {Summary,Field,ControlPoints};
struct CsvRun {
    SolverRequest request;
    std::string state,message,result_file,result_sha256;
    bool mpi=false;
    int processes=1;
    Json result=nullptr;
    std::optional<std::vector<ControlPoint>> points;
};
struct CsvContext {
    std::string export_id,exported_at_utc,batch_id,batch_state;
    bool batch_complete=false;
};
struct CsvStats {size_t rows=0,bytes=0;};
const char* csv_kind_name(CsvKind kind);
// UTF-8, comma, CRLF, locale-independent round-trip numbers. Empty numeric cell means unavailable.
// Text beginning with a formula marker or apostrophe has one reversible apostrophe prefix.
CsvStats write_csv(CsvKind kind,const CsvContext& context,const std::vector<CsvRun>& runs,
                   const std::function<void(std::string_view)>& sink,
                   size_t max_rows=1000000,size_t max_bytes=512u*1024u*1024u);
}
