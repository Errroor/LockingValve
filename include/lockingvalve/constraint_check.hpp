#pragma once
#include "metrics.hpp"
#include "solver.hpp"

namespace lockingvalve {
struct ConstraintCheck {
    std::string quantity, unit, region, interval, equality, source;
    std::string state = "unknown", reason;
    std::optional<double> limit, fact, time_s, excess, margin;
    std::optional<double> start_s, end_s, first_violation_s;
    size_t checked_samples = 0, violated_samples = 0;
};
struct ConstraintReport {
    std::string project_id, mode_id, run_id, input_revision, model, solver_version;
    std::string state = "incomplete", reason;
    bool demonstration = false, all_evaluated = false, has_violations = false;
    Json input_snapshot = nullptr;
    std::vector<ConstraintCheck> checks;
};
// An absent or invalid result produces unknown checks, never a positive status.
ConstraintReport check_constraints(const SolverRequest* request, const Json& result);
Json encode_constraint_report(const ConstraintReport& report);
}
