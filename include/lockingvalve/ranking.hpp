#pragma once
#include "constraint_check.hpp"

namespace lockingvalve {
inline constexpr const char* time_margin_order = "time-temperature-difference-rate-v1";
struct RankingInput {
    SolverRequest request;
    std::string state, message, result_file, result_sha256;
    bool mpi = false;
    int processes = 1;
    Json result = nullptr;
};
struct RankingRow {
    std::string mode_id, mode_name, run_id, input_revision, source_state;
    std::string state = "excluded", reason, order_reason, result_file, result_sha256;
    bool candidate = false;
    bool mpi = false;
    int processes = 1;
    std::optional<double> target_time_s;
    std::array<std::optional<double>, 3> margins;
    std::optional<size_t> rank;
    ConstraintReport constraints;
    TargetMetrics target;
    Json mode_parameters = nullptr;
};
struct RankingReport {
    std::string policy, state, reason;
    bool comparable = true, partial = false, ranked = false;
    std::vector<std::string> differences, leading_run_ids;
    std::vector<RankingRow> rows;
    std::vector<size_t> order;
};
RankingReport rank_modes(const std::vector<RankingInput>& inputs, const std::string& policy);
Json encode_ranking(const RankingReport& report);
}
