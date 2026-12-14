// Сопоставляет результаты с заданными пределами. Определяет превышения и не позволяет признать
// режим допустимым при неполных данных.

#include "lockingvalve/heating_limits.hpp"
#include "lockingvalve/constraint_check.hpp"
#include <algorithm>
#include <cmath>
#include <stdexcept>

namespace lockingvalve {
using namespace std;

namespace {
constexpr const char* quantities[] = {"max_temperature", "temperature_difference", "heating_rate"};
string unit(const string& quantity) { return quantity == "heating_rate" ? "degC/min" : "degC"; }
bool known(const string& quantity) {
    return any_of(begin(quantities), end(quantities), [&](auto q) { return quantity == q; });
}
Json optional_json(optional<double> value) { return value ? Json(*value) : Json(nullptr); }
optional<double> limit(const PackageSettings& settings, const string& quantity) {
    if (quantity == "max_temperature") return settings.max_c;
    if (quantity == "temperature_difference") return settings.max_delta_c;
    if (quantity == "heating_rate") return settings.max_rate_c_min;
    return {};
}
ConstraintCheck describe(const string& quantity, const SolverRequest* request) {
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
bool violates(double fact, double bound, const string& equality) {
    return equality == "allow" ? fact > bound : fact >= bound;
}
void evaluate(ConstraintCheck& check, const MetricsAnalysis& analysis,
              const vector<Problem>& problems, double duration_s,
              const Project& p, const Json& result) {
    const auto prefix = "criteria." + check.quantity;
    for (auto& problem : problems) if (problem.field == prefix || problem.field.rfind(prefix + ".", 0) == 0) {
        if (!check.reason.empty()) check.reason += "; ";
        check.reason += problem.message;
    }
    if (!check.reason.empty()) return;
    auto region = find_if(analysis.regions.begin(), analysis.regions.end(),
                              [&](auto& item) { return item.region == check.region; });
    if (region == analysis.regions.end() || region->frames.empty() || !check.limit) {
        check.reason = "Нет области, показателя или предела"; return;
    }
    const double start = check.interval == "all" ? 0 : *check.start_s;
    const double end = check.interval == "all" ? duration_s : *check.end_s;
    check.start_s = start; check.end_s = end;
    // Границы интервала должны совпадать с сохранёнными моментами времени.
    auto hasTime = [&](double time) { return any_of(region->frames.begin(), region->frames.end(),
                                                       [&](auto& frame) { return frame.time_s == time; }); };
    if (start < 0 || end > duration_s || !hasTime(start) || !hasTime(end)) {
        check.reason = "Интервал должен целиком входить в расчет, а его границы совпадать с сохраненными моментами";
        return;
    }
    const bool local=p.fem && (check.quantity=="wall_gap" || (check.quantity=="heating_rate" && (controlled(p) || (check.region=="inner_wall" && check.interval=="all"))));
    const bool rate=check.quantity=="heating_rate";
    if(local && (check.interval!="all" || check.region!=(rate?"inner_wall":"whole_model"))){
        check.reason="Для контроля за весь прогрев выберите внутреннюю стенку для скорости и всю модель для перепада.";
        return;
    }
    for (size_t i = 0; i < region->frames.size(); ++i) {
        const auto& frame = region->frames[i];
        if (frame.time_s < start || frame.time_s > end) continue;
        if(local){
            if(rate && frame.time_s<60)continue;
            const auto review=review_wall(result,i,p.settings);
            if(!rate && !review.inRange){check.reason="Вне диапазона. Предел ΔT неположителен";return;}
            if(rate && !review.rate){check.reason="Нет поля за 60 с до проверяемого момента";return;}
            const auto& worst=rate?*review.rate:review.gap;
            // Фиксируем значение и предел из одного сечения и одного момента времени.
            if(!check.margin || worst.margin()<*check.margin){
                check.fact=worst.value;check.limit=worst.limit;check.time_s=frame.time_s;
                check.margin=worst.margin();
            }
            ++check.checked_samples;
            if(violates(worst.value,worst.limit,check.equality)){
                ++check.violated_samples;
                if(!check.first_violation_s)check.first_violation_s=frame.time_s;
            }
            continue;
        }
        optional<double> value;
        if (check.quantity == "max_temperature") value = frame.maximum_c;
        else if (check.quantity == "temperature_difference") value = frame.difference_c;
        else {
            // Проверяем разность только тогда, когда оба момента времени попадают в выбранный интервал.
            if (!i) continue;
            const double windowStart = analysis.fem_summary.is_null()
                ? region->frames[i - 1].time_s : frame.time_s - 60.;
            if (windowStart < start) continue;
            value = frame.maximum_rate_c_min;
        }
        if (!value || !isfinite(*value)) {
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
    if (!isfinite(margin)) { check.reason = "Разность факта и предела не является конечным числом"; return; }
    check.margin = margin; check.excess = max(0., -margin);
    check.state = check.violated_samples ? "violated" : "passed";
    if (check.state == "passed") check.reason = "Этот критерий выполнен на проверенных сохраненных моментах";
    else if (*check.fact == *check.limit) check.reason = "Равенство пределу считается нарушением по выбранному правилу";
    else check.reason = "Фактическое значение превышает заданный предел";
    if(local)check.reason+=rate?". Показана скорость за 60 с при наименьшем запасе":
                                 ". Показан перепад по толщине при наименьшем запасе";
}
}
// Сохраняем идентификаторы запуска, чтобы проверку можно было связать с исходными данными.
ConstraintReport check_constraints(const SolverRequest* request, const Json& result) {
    ConstraintReport report;
    for (auto quantity : quantities) report.checks.push_back(describe(quantity, request));
    if (request) {
        report.project_id = request->project.id; report.mode_id = request->mode_id;
        report.run_id = request->run_id; report.input_revision = request->input_revision;
        report.model = request->project.fem?fem_model:thermal_model; report.demonstration = request->project.demonstration;
        for (auto& criterion : request->project.evaluation.criteria) if (!known(criterion.quantity)) {
            auto check = describe(criterion.quantity, request); check.reason = "Неизвестный критерий";
            report.checks.push_back(move(check));
        }
    }
    try {
        if (!request) throw invalid_argument("Нет снимка входов запуска");
        report.input_snapshot = encode_request(*request);
        if (!result.is_object()) throw invalid_argument("Нет завершенного результата");
        if (result.at("format") == "lockingvalve-mpi-result") {
            if (!result.at("execution").at("processes").is_number_integer()) throw invalid_argument("Неизвестное число MPI-процессов");
            validate_mpi_result(*request, result, result.at("execution").at("processes").get<int>());
        } else validate_result(*request, result);
        report.solver_version = result.at("solver_version");
        auto analysis = analyze_metrics(result);
        auto problems = validate_evaluation(request->project.evaluation, request->project.settings, true);
        for (auto& check : report.checks) if (known(check.quantity)) evaluate(check, analysis, problems, request->duration_s, request->project, result);
        if(request->project.fem){
            ConstraintCheck wall;
            wall.quantity="wall_gap";wall.unit="degC";wall.region="whole_model";
            wall.interval="all";wall.equality="allow";wall.source="Перепад по толщине стенки при нагреве";
            wall.limit=50;
            evaluate(wall,analysis,problems,request->duration_s,request->project,result);
            report.checks.push_back(wall);
        }
        report.all_evaluated = all_of(report.checks.begin(), report.checks.end(), [](auto& check) { return check.state != "unknown"; });
        report.has_violations = any_of(report.checks.begin(), report.checks.end(), [](auto& check) { return check.state == "violated"; });
        report.state = !report.all_evaluated ? "incomplete" : report.has_violations ? "violated" : "passed";
        report.reason = !report.all_evaluated ? "Проверка не завершена: есть неоцененные критерии" :
                        report.has_violations ? "Найдены нарушения заданных ограничений" :
                        request->project.fem?"Выполнены три критерия пакета и проверка стенки":"Три заданных ограничения выполнены на сохраненных моментах";
    } catch (const exception& error) {
        report.state = "incomplete"; report.all_evaluated = false; report.has_violations = false;
        report.reason = "Результат не прошел проверку: " + string(error.what());
        for (auto& check : report.checks) { check.state = "unknown"; check.reason = report.reason; }
    }
    return report;
}
Json encode_constraint_report(const ConstraintReport& report) {
    const bool local=report.input_snapshot.is_object() &&
        report.input_snapshot.at("project").at("template").at("id")=="controlled-wall-v1";
    Json checks = Json::array();
    for (auto& check : report.checks) checks.push_back({
        {"quantity", check.quantity}, {"unit", check.unit}, {"region", check.region},
        {"interval", check.interval}, {"start_s", optional_json(check.start_s)}, {"end_s", optional_json(check.end_s)},
        {"equality", check.equality}, {"source", check.source}, {"limit", optional_json(check.limit)},
        {"fact", optional_json(check.fact)}, {"time_s", optional_json(check.time_s)}, {"excess", optional_json(check.excess)},
        {"margin", optional_json(check.margin)}, {"first_violation_s", optional_json(check.first_violation_s)},
        {"checked_samples", check.checked_samples}, {"violated_samples", check.violated_samples},
        {"state", check.state}, {"reason", check.reason}});
    return {{"format", "lockingvalve-constraint-check"}, {"schema_version", 1},
        {"algorithm_version", local?"wall-vkr-1":"saved-cell-limits-1"}, {"metrics_algorithm", local?"saved-node-metrics-2":"saved-cell-metrics-1"},
        {"project_id", report.project_id}, {"mode_id", report.mode_id}, {"run_id", report.run_id},
        {"input_revision", report.input_revision}, {"model", report.model}, {"solver_version", report.solver_version},
        {"demonstration", report.demonstration}, {"request", report.input_snapshot},
        {"state", report.state}, {"reason", report.reason}, {"all_evaluated", report.all_evaluated},
        {"has_violations", report.has_violations}, {"checks", checks},
        {"time_unit", "s"}, {"sampling", local?"saved-p1-nodes":"saved-cell-centers-no-interpolation"},
        {"rate_interval_policy", "both-endpoints-inside"}, {"range_endpoints", "exact-saved-times-inclusive"},
        {"target_checked_as_constraint", false}, {"physical_validation_checked", false}};
}
}
