// Проверяет применение пределов к результату. Охватывает превышение, равенство пределу и ситуации,
// когда данных недостаточно для оценки.

#include "lockingvalve/constraint_check.hpp"
#include <algorithm>
#include <cmath>
#include <iostream>
using namespace std;

using namespace lockingvalve;
namespace {
int checkCount = 0;
void check(bool ok) { ++checkCount; if (!ok) throw runtime_error("Constraint check failed at " + to_string(checkCount)); }
SolverRequest fixture() {
    auto project = demo_project(); apply_teaching_conditions(project);
    for (auto& c : project.evaluation.criteria) { c.region = "whole_model"; c.interval = "all"; c.equality = "allow"; c.source = "Synthetic test limit"; }
    project.settings.max_c = 100; project.settings.max_delta_c = 100; project.settings.max_rate_c_min = 5;
    return {project, project.modes[0].id, "synthetic-limits", "limits-revision", 2, 2, 180, 1, 60};
}
Json result_for(const SolverRequest& q) {
    auto result = encode_result(q, solve_sequential(q));
    result["frames"][1]["temperature_c"] = {30.8, 28, 25, 25};
    result["frames"][2]["temperature_c"] = {34.4, 29, 25, 25};
    result["frames"][3]["temperature_c"] = {34.4, 29, 25, 25};
    return result;
}
}
// Граничный случай для проверки предела возникает, когда факт равен заданному значению.
int main() { try {
    auto q = fixture(); auto result = result_for(q); auto report = check_constraints(&q, result);
    check(report.state == "violated" && report.all_evaluated && report.has_violations);
    check(report.checks[0].state == "passed" && report.checks[1].state == "passed");
    auto& rate = report.checks[2]; check(abs(*rate.fact - 5.8) < 1e-12); check(abs(*rate.excess - .8) < 1e-12);
    check(rate.unit == "degC/min" && rate.time_s == 60 && rate.first_violation_s == 60);
    check(rate.checked_samples == 3 && rate.violated_samples == 1); check(abs(*rate.margin + .8) < 1e-12);
    const double worstRate = *rate.fact;
    auto close = q; close.project.settings.max_rate_c_min = worstRate - 1e-8;
    auto near = check_constraints(&close, result); check(near.checks[2].state == "violated");
    check(abs(*near.checks[2].excess - 1e-8) < 1e-12);
    check(report.checks[0].time_s == 120 && report.checks[0].checked_samples == 4);
    auto restricted = q; auto& c = restricted.project.evaluation.criteria[2]; c.interval = "range"; c.start_s = 60; c.end_s = 120;
    report = check_constraints(&restricted, result); check(report.state == "passed");
    check(abs(*report.checks[2].fact - 3.6) < 1e-12 && report.checks[2].checked_samples == 1);
    restricted.project.settings.max_c = 30; report = check_constraints(&restricted, result);
    check(report.checks[2].state == "passed" && report.state == "violated");
    auto equality = q; equality.project.settings.max_rate_c_min = worstRate;
    check(check_constraints(&equality, result).checks[2].state == "passed");
    equality.project.evaluation.criteria[2].equality = "violation"; report = check_constraints(&equality, result);
    check(report.checks[2].state == "violated" && report.checks[2].excess == 0);
    check(report.checks[2].reason.find("Равенство") != string::npos);
    auto missing = q; missing.project.settings.max_rate_c_min.reset(); report = check_constraints(&missing, result);
    check(report.state == "incomplete" && !report.all_evaluated && report.checks[2].state == "unknown");
    check(report.checks[0].state == "passed" && !report.checks[2].fact);
    missing = q; missing.project.evaluation.criteria[1].source.clear(); report = check_constraints(&missing, result);
    check(report.state == "incomplete" && report.has_violations && report.checks[1].state == "unknown");
    missing = q; missing.project.evaluation.criteria[1].region = "unspecified"; check(check_constraints(&missing, result).checks[1].state == "unknown");
    missing = q; missing.project.evaluation.criteria[1].equality = "unspecified"; check(check_constraints(&missing, result).state == "incomplete");
    missing = q; missing.project.evaluation.criteria.clear(); report = check_constraints(&missing, result);
    check(report.state == "incomplete" && all_of(report.checks.begin(), report.checks.end(), [](auto& check) { return check.state == "unknown"; }));
    restricted = q; restricted.project.evaluation.criteria[2].interval = "range";
    restricted.project.evaluation.criteria[2].start_s = 30; restricted.project.evaluation.criteria[2].end_s = 120;
    check(check_constraints(&restricted, result).checks[2].state == "unknown");
    restricted.project.evaluation.criteria[2].start_s = 60; restricted.project.evaluation.criteria[2].end_s = 240;
    check(check_constraints(&restricted, result).checks[2].state == "unknown");
    restricted.project.evaluation.criteria[2].end_s.reset(); check(check_constraints(&restricted, result).state == "incomplete");
    auto scope = q; scope.project.evaluation.criteria[2].region = "outer_wall";
    check(check_constraints(&scope, result).checks[2].fact == 0);
    check(check_constraints(&q, Json()).state == "incomplete"); check(check_constraints(nullptr, result).state == "incomplete");
    auto bad = result; bad["run_id"] = "other"; check(check_constraints(&q, bad).state == "incomplete");
    bad = result; bad["input_revision"] = "other"; check(check_constraints(&q, bad).state == "incomplete");
    bad = result; bad["mode_id"] = q.project.modes[1].id; check(check_constraints(&q, bad).state == "incomplete");
    bad = result; bad["units"]["temperature"] = "K"; check(check_constraints(&q, bad).state == "incomplete");
    bad = result; bad["state"] = "cancelled"; check(check_constraints(&q, bad).state == "incomplete");
    bad = result; bad["frames"][1]["temperature_c"][0] = nullptr; check(check_constraints(&q, bad).state == "incomplete");
    bad = result; bad["frames"][2]["time_s"] = 119; check(check_constraints(&q, bad).state == "incomplete");
    auto encoded = encode_constraint_report(check_constraints(&q, result));
    check(encoded.at("run_id") == q.run_id && encoded.at("request") == encode_request(q));
    check(encoded.at("checks")[2]["region"] == "whole_model" && encoded.at("checks")[2]["source"] == "Synthetic test limit");
    check(!encoded.at("physical_validation_checked").get<bool>() && encoded.at("time_unit") == "s");
    encoded = encode_constraint_report(check_constraints(&missing, result)); check(encoded.at("checks")[0]["fact"].is_null());
    auto mpi = result; mpi["format"] = "lockingvalve-mpi-result"; mpi["solver_version"] = "mpi-fvm-1";
    mpi["execution"] = {{"implementation", "mpi"}, {"processes", 2}, {"partition", "radial-slabs"}};
    check(check_constraints(&q, mpi).checks[2].fact == check_constraints(&q, result).checks[2].fact);
    auto shortLast = q; shortLast.duration_s = 150; auto lastResult = result_for(shortLast);
    lastResult["frames"][2]["temperature_c"] = {25,25,25,25}; lastResult["frames"][3]["temperature_c"] = {28,25,25,25};
    check(abs(*check_constraints(&shortLast, lastResult).checks[2].fact - 6) < 1e-12);
    cout << checkCount << " constraint checks passed\n"; return 0;
} catch (const exception& error) { cerr << error.what() << '\n'; return 1; } }
