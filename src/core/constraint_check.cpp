#include "lockingvalve/constraint_check.hpp"
#include <algorithm>
#include <cmath>
#include <stdexcept>

namespace lockingvalve {
namespace {
constexpr const char* quantities[] = {"max_temperature", "temperature_difference", "heating_rate"};
std::string unit(const std::string& quantity) { return quantity == "heating_rate" ? "degC/min" : "degC"; }
bool known(const std::string& quantity) {
    return std::any_of(std::begin(quantities), std::end(quantities), [&](auto q) { return quantity == q; });
}
Json optional(std::optional<double> value) { return value ? Json(*value) : Json(nullptr); }
std::optional<double> limit(const PackageSettings& settings, const std::string& quantity) {
    if (quantity == "max_temperature") return settings.max_c;
    if (quantity == "temperature_difference") return settings.max_delta_c;
    if (quantity == "heating_rate") return settings.max_rate_c_min;
    return {};
}
ConstraintCheck describe(const std::string& quantity, const SolverRequest* request) {
    ConstraintCheck check; check.quantity = quantity; check.unit = unit(quantity);
    if (!request) return check;
    check.limit = limit(request->project.settings, quantity);
    for (auto& criterion : request->project.evaluation.criteria) if (criterion.quantity == quantity) {
        check.unit = criterion.unit; check.region = criterion.region; check.interval = criterion.interval;
        check.equality = criterion.equality; check.source = criterion.source;
        check.start_s = criterion.start_s; check.end_s = criterion.end_s;
        break;
    }
    return check;
}
bool violates(double fact, double bound, const std::string& equality) {
    return equality == "allow" ? fact > bound : fact >= bound;
}
void evaluate(ConstraintCheck& check, const MetricsAnalysis& analysis,
              const std::vector<Problem>& problems, double duration_s) {
    const auto prefix = "criteria." + check.quantity;
    for (auto& problem : problems) if (problem.field == prefix || problem.field.rfind(prefix + ".", 0) == 0) {
        if (!check.reason.empty()) check.reason += "; ";
        check.reason += problem.message;
    }
    if (!check.reason.empty()) return;
    auto region = std::find_if(analysis.regions.begin(), analysis.regions.end(),
                              [&](auto& item) { return item.region == check.region; });
    if (region == analysis.regions.end() || region->frames.empty() || !check.limit) {
        check.reason = "Нет области, показателя или предела"; return;
    }
    const double start = check.interval == "all" ? 0 : *check.start_s;
    const double end = check.interval == "all" ? duration_s : *check.end_s;
    check.start_s = start; check.end_s = end;
    auto hasTime = [&](double time) { return std::any_of(region->frames.begin(), region->frames.end(),
                                                       [&](auto& frame) { return frame.time_s == time; }); };
    if (start < 0 || end > duration_s || !hasTime(start) || !hasTime(end)) {
        check.reason = "Интервал должен целиком входить в расчёт, а его границы совпадать с сохранёнными моментами";
        return;
    }
    for (size_t i = 0; i < region->frames.size(); ++i) {
        const auto& frame = region->frames[i];
        if (frame.time_s < start || frame.time_s > end) continue;
        std::optional<double> value;
        if (check.quantity == "max_temperature") value = frame.maximum_c;
        else if (check.quantity == "temperature_difference") value = frame.difference_c;
        else {
            // Only differences with BOTH endpoints inside the chosen interval are checked.
            if (!i || region->frames[i - 1].time_s < start) continue;
            value = frame.maximum_rate_c_min;
        }
        if (!value || !std::isfinite(*value)) {
            check.reason = "В интервале отсутствует необходимый показатель"; return;
        }
        ++check.checked_samples;
        if (!check.fact || *value > *check.fact) { check.fact = *value; check.time_s = frame.time_s; }
        if (violates(*value, *check.limit, check.equality)) {
            ++check.violated_samples;
            if (!check.first_violation_s) check.first_violation_s = frame.time_s;
        }
    }
    if (!check.fact) { check.reason = "В интервале нет доступных значений показателя"; return; }
    const double margin = *check.limit - *check.fact;
    if (!std::isfinite(margin)) { check.reason = "Разность факта и предела не является конечным числом"; return; }
    check.margin = margin; check.excess = std::max(0., -margin);
    check.state = check.violated_samples ? "violated" : "passed";
    if (check.state == "passed") check.reason = "Этот критерий выполнен на проверенных сохранённых моментах";
    else if (*check.fact == *check.limit) check.reason = "Равенство пределу считается нарушением по выбранному правилу";
    else check.reason = "Фактическое значение превышает заданный предел";
}
}
ConstraintReport check_constraints(const SolverRequest* request, const Json& result) {
    ConstraintReport report;
    for (auto quantity : quantities) report.checks.push_back(describe(quantity, request));
    if (request) {
        report.project_id = request->project.id; report.mode_id = request->mode_id;
        report.run_id = request->run_id; report.input_revision = request->input_revision;
        report.model = request->project.fem?fem_model:thermal_model; report.demonstration = request->project.demonstration;
        for (auto& criterion : request->project.evaluation.criteria) if (!known(criterion.quantity)) {
            auto check = describe(criterion.quantity, request); check.reason = "Неизвестный критерий";
            report.checks.push_back(std::move(check));
        }
    }
    try {
        if (!request) throw std::invalid_argument("Нет снимка входов запуска");
        report.input_snapshot = encode_request(*request);
        if (!result.is_object()) throw std::invalid_argument("Нет завершённого результата");
        if (result.at("format") == "lockingvalve-mpi-result") {
            if (!result.at("execution").at("processes").is_number_integer()) throw std::invalid_argument("Неизвестное число MPI-процессов");
            validate_mpi_result(*request, result, result.at("execution").at("processes").get<int>());
        } else validate_result(*request, result);
        report.solver_version = result.at("solver_version");
        auto analysis = analyze_metrics(result);
        auto problems = validate_evaluation(request->project.evaluation, request->project.settings, true);
        for (auto& check : report.checks) if (known(check.quantity)) evaluate(check, analysis, problems, request->duration_s);
        report.all_evaluated = std::all_of(report.checks.begin(), report.checks.end(), [](auto& check) { return check.state != "unknown"; });
        report.has_violations = std::any_of(report.checks.begin(), report.checks.end(), [](auto& check) { return check.state == "violated"; });
        report.state = !report.all_evaluated ? "incomplete" : report.has_violations ? "violated" : "passed";
        report.reason = !report.all_evaluated ? "Проверка не завершена: есть неоценённые критерии" :
                        report.has_violations ? "Найдены нарушения заданных ограничений" :
                        "Три заданных ограничения выполнены на сохранённых моментах";
    } catch (const std::exception& error) {
        report.state = "incomplete"; report.all_evaluated = false; report.has_violations = false;
        report.reason = "Результат не прошёл проверку: " + std::string(error.what());
        for (auto& check : report.checks) { check.state = "unknown"; check.reason = report.reason; }
    }
    return report;
}
Json encode_constraint_report(const ConstraintReport& report) {
    Json checks = Json::array();
    for (auto& check : report.checks) checks.push_back({
        {"quantity", check.quantity}, {"unit", check.unit}, {"region", check.region},
        {"interval", check.interval}, {"start_s", optional(check.start_s)}, {"end_s", optional(check.end_s)},
        {"equality", check.equality}, {"source", check.source}, {"limit", optional(check.limit)},
        {"fact", optional(check.fact)}, {"time_s", optional(check.time_s)}, {"excess", optional(check.excess)},
        {"margin", optional(check.margin)}, {"first_violation_s", optional(check.first_violation_s)},
        {"checked_samples", check.checked_samples}, {"violated_samples", check.violated_samples},
        {"state", check.state}, {"reason", check.reason}});
    return {{"format", "lockingvalve-constraint-check"}, {"schema_version", 1},
        {"algorithm_version", "saved-cell-limits-1"}, {"metrics_algorithm", "saved-cell-metrics-1"},
        {"project_id", report.project_id}, {"mode_id", report.mode_id}, {"run_id", report.run_id},
        {"input_revision", report.input_revision}, {"model", report.model}, {"solver_version", report.solver_version},
        {"demonstration", report.demonstration}, {"request", report.input_snapshot},
        {"state", report.state}, {"reason", report.reason}, {"all_evaluated", report.all_evaluated},
        {"has_violations", report.has_violations}, {"checks", checks},
        {"time_unit", "s"}, {"sampling", "saved-cell-centers-no-interpolation"},
        {"rate_interval_policy", "both-endpoints-inside"}, {"range_endpoints", "exact-saved-times-inclusive"},
        {"target_checked_as_constraint", false}, {"physical_validation_checked", false}};
}
}
