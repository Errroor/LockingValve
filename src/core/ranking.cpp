#include "lockingvalve/ranking.hpp"
#include <algorithm>
#include <cmath>
#include <set>

namespace lockingvalve {
namespace {
Json common(const RankingInput& input) {
    auto request = encode_request(input.request);
    request.erase("run_id"); request.erase("mode_id");
    // A batch intentionally varies its selected mode. The common physical,
    // numerical, target and constraint context must still be identical.
    request["project"].erase("modes");
    request["execution"] = {{"implementation", input.mpi ? "mpi" : "sequential"}, {"processes", input.processes}};
    return request;
}
void addDifference(RankingReport& report, const std::string& text) {
    report.comparable = false;
    if (std::find(report.differences.begin(), report.differences.end(), text) == report.differences.end()) report.differences.push_back(text);
}
void compareContext(RankingReport& report, const Json& base, const Json& current) {
    for (auto key : {"schema_version", "model", "input_revision", "mesh", "time", "execution"})
        if (base.at(key) != current.at(key)) addDifference(report, key);
    const auto& a = base.at("project"); const auto& b = current.at("project");
    for (auto it = a.begin(); it != a.end(); ++it) if (!b.contains(it.key()) || it.value() != b.at(it.key())) addDifference(report, "project." + it.key());
    for (auto it = b.begin(); it != b.end(); ++it) if (!a.contains(it.key())) addDifference(report, "project." + it.key());
}
int compareScores(const RankingRow& a, const RankingRow& b) {
    if (*a.target_time_s != *b.target_time_s) return *a.target_time_s < *b.target_time_s ? -1 : 1;
    for (size_t i = 0; i < 3; ++i) if (*a.margins[i] != *b.margins[i]) return *a.margins[i] > *b.margins[i] ? -1 : 1;
    return 0;
}
std::string distinction(const RankingRow& previous, const RankingRow& current) {
    if (*previous.target_time_s != *current.target_time_s) return "Время достижения цели больше, чем у предыдущей группы";
    const char* names[] = {"температуре", "перепаду", "скорости"};
    for (size_t i = 0; i < 3; ++i) if (*previous.margins[i] != *current.margins[i]) return "При равных предыдущих показателях меньше запас по " + std::string(names[i]);
    return "Время и три запаса равны; преимущество не определено";
}
Json optional(std::optional<double> value) { return value ? Json(*value) : Json(nullptr); }
}
RankingReport rank_modes(const std::vector<RankingInput>& inputs, const std::string& policy) {
    RankingReport report; report.policy = policy;
    if (inputs.empty() || inputs.size() > 64) {
        report.state = "unavailable"; report.comparable = false; report.reason = "Выберите пакет от 1 до 64 режимов"; return report;
    }
    Json base = nullptr; std::set<std::string> runs, modes; std::string solverVersion; bool active = false;
    for (auto& input : inputs) {
        auto& q = input.request;
        RankingRow row; row.mode_id = q.mode_id; row.run_id = q.run_id; row.input_revision = q.input_revision;
        row.source_state = input.state; row.result_file = input.result_file; row.result_sha256 = input.result_sha256;
        row.mpi = input.mpi; row.processes = input.processes;
        for (auto& mode : q.project.modes) if (mode.id == q.mode_id) row.mode_name = mode.name;
        if (!runs.insert(q.run_id).second) addDifference(report, "Повторный идентификатор запуска");
        if (!modes.insert(q.mode_id).second) addDifference(report, "Повторный режим в пакете");
        try {
            auto context = common(input);
            if (base.is_null()) base = std::move(context); else compareContext(report, base, context);
            auto project = encode(q.project);
            for (auto& mode : project.at("modes")) if (mode.at("id") == q.mode_id) row.mode_parameters = mode;
        } catch (const std::exception&) { addDifference(report, "Недоступен корректный общий снимок входов"); }
        if (input.state != "completed") {
            active |= input.state != "failed" && input.state != "cancelled";
            report.partial = true;
            row.reason = "Расчёт не завершён успешно: " + input.state + (input.message.empty() ? "" : "; " + input.message);
            row.constraints = check_constraints(&q, Json());
        } else {
            if (input.result.is_object()) {
                if (input.result.contains("model") && input.result.at("model") != (q.project.fem?fem_model:thermal_model)) addDifference(report, "model");
                if (input.result.contains("solver_version") && input.result.at("solver_version") != (q.project.fem?(input.mpi?"mpi-fem-2":"sequential-fem-2"):(input.mpi ? "mpi-fvm-1" : "sequential-fvm-1"))) addDifference(report, "solver_version");
                if (input.result.contains("schema_version") && (!input.result.at("schema_version").is_number_integer() || input.result.at("schema_version") != (q.project.fem?2:1))) addDifference(report, "result.schema_version");
            }
            row.constraints = check_constraints(&q, input.result);
            bool executionMatches = false;
            try {
                executionMatches = input.mpi ? input.processes >= 1 && input.processes <= 64 &&
                    input.result.at("format") == "lockingvalve-mpi-result" &&
                    input.result.at("execution").at("processes") == input.processes :
                    input.processes == 1 && input.result.at("format") == "lockingvalve-thermal-result";
            } catch (const std::exception&) {}
            bool metricsAvailable = false;
            if (executionMatches && !row.constraints.solver_version.empty()) try {
                auto analysis = analyze_metrics(input.result);
                row.target = evaluate_target(analysis, q.project.evaluation.target, q.project.settings);
                row.target_time_s = row.target.time_s;
                for (size_t i = 0; i < 3; ++i) row.margins[i] = row.constraints.checks.at(i).margin;
                metricsAvailable = true;
            } catch (const std::exception&) {}
            if (!executionMatches || row.constraints.solver_version.empty()) report.partial = true;
            if (!executionMatches) row.reason = "Результат не соответствует выбранной реализации или числу процессов";
            else if (!row.constraints.all_evaluated || row.constraints.state == "incomplete") row.reason = "Проверка ограничений не завершена: " + row.constraints.reason;
            else if (row.constraints.has_violations) {
                row.reason = "Нарушены обязательные критерии: ";
                for (auto& check : row.constraints.checks) if (check.state == "violated") row.reason += check.quantity + "; ";
            } else if (row.constraints.state != "passed") row.reason = "Нет положительной проверки всех обязательных критериев";
            else {
                if (!metricsAvailable) row.reason = "Недоступны проверенные показатели";
                else if (row.target.state != "reached" || !row.target_time_s) row.reason = "Нет времени достижения цели: " + row.target.reason;
                else if (std::any_of(row.margins.begin(), row.margins.end(), [](auto& margin) { return !margin || !std::isfinite(*margin); })) row.reason = "Не определены запасы по всем обязательным критериям";
                else { row.candidate = true; row.state = "candidate"; row.reason = "Три ограничения выполнены, цель обнаружена в сохранённых данных"; }
            }
            // Version mismatch blocks automatic order even if that row is excluded.
            if (!row.constraints.solver_version.empty()) {
                if (solverVersion.empty()) solverVersion = row.constraints.solver_version;
                else if (solverVersion != row.constraints.solver_version) addDifference(report, "solver_version");
            }
            if (row.constraints.solver_version.empty() && !input.message.empty()) row.reason += "; " + input.message;
        }
        report.rows.push_back(std::move(row));
    }
    std::vector<size_t> candidates;
    for (size_t i = 0; i < report.rows.size(); ++i) if (report.rows[i].candidate) candidates.push_back(i);
    if (!report.comparable) { report.state = "incomparable"; report.reason = "Условия не сопоставимы; автоматический порядок и рекомендация недоступны"; return report; }
    if (active) { report.state = "pending"; report.reason = "Пакет ещё выполняется; порядок и рекомендация недоступны"; return report; }
    if (candidates.empty()) { report.state = "no_candidates"; report.reason = "Проверенных кандидатов нет. Рекомендация отсутствует"; return report; }
    if (policy != time_margin_order) { report.state = "policy_required"; report.reason = "Кандидаты проверены. Выберите правило порядка; рекомендация отсутствует"; return report; }
    std::sort(candidates.begin(), candidates.end(), [&](size_t a, size_t b) {
        auto comparison = compareScores(report.rows[a], report.rows[b]);
        return comparison ? comparison < 0 : report.rows[a].mode_id < report.rows[b].mode_id;
    });
    report.order = candidates; report.ranked = true; report.state = "ranked";
    size_t rank = 1;
    for (size_t i = 0; i < candidates.size(); ++i) {
        auto& row = report.rows[candidates[i]];
        if (i && compareScores(report.rows[candidates[i - 1]], row)) rank = i + 1;
        row.rank = rank;
        row.order_reason = i ? distinction(report.rows[candidates[i - 1]], row) : "Первая группа по выбранному правилу";
        if (rank == 1) report.leading_run_ids.push_back(row.run_id);
    }
    if (report.leading_run_ids.size() > 1) for (auto i : candidates) if (report.rows[i].rank == 1) report.rows[i].order_reason = "Время и три запаса равны; единственного предпочтительного режима нет";
    report.reason = report.leading_run_ids.size() == 1 ? "Порядок рассчитан по явно выбранному правилу. Режим инженером не подтверждён" :
        "Лидирующие режимы равны по времени и запасам. Единственная рекомендация отсутствует";
    if (report.partial) report.reason += ". Пакет неполон: ошибочные и незавершённые режимы исключены";
    return report;
}
Json encode_ranking(const RankingReport& report) {
    Json rows = Json::array();
    for (auto& row : report.rows) rows.push_back({
        {"mode_id", row.mode_id}, {"mode_name", row.mode_name}, {"run_id", row.run_id}, {"input_revision", row.input_revision},
        {"source_state", row.source_state}, {"state", row.state}, {"candidate", row.candidate}, {"reason", row.reason},
        {"execution", {{"implementation", row.mpi ? "mpi" : "sequential"}, {"processes", row.processes}}},
        {"rank", row.rank ? Json(*row.rank) : Json(nullptr)}, {"order_reason", row.order_reason},
        {"target_time_s", optional(row.target_time_s)}, {"margins", {{"temperature_c", optional(row.margins[0])}, {"difference_c", optional(row.margins[1])}, {"rate_c_min", optional(row.margins[2])}}},
        {"target", {{"state", row.target.state}, {"reason", row.target.reason}, {"time_s", optional(row.target.time_s)}, {"observed_until_s", row.target.observed_until_s}}},
        {"mode_parameters", row.mode_parameters}, {"constraints", encode_constraint_report(row.constraints)},
        {"result_file", row.result_file}, {"result_sha256", row.result_sha256}});
    return {{"format", "lockingvalve-mode-ranking"}, {"schema_version", 1}, {"algorithm_version", "verified-batch-ranking-1"},
        {"policy", report.policy}, {"order_keys", report.policy == time_margin_order ? Json::array({"target_time_s:ascending", "temperature_margin_c:descending", "difference_margin_c:descending", "rate_margin_c_min:descending"}) : Json::array()},
        {"weights", nullptr}, {"margin_definition", "limit-minus-maximum-fact-over-criterion-interval"},
        {"tie_policy", "exact-score-equality-shared-rank-mode-id-for-display-only"}, {"state", report.state},
        {"reason", report.reason}, {"comparable", report.comparable}, {"differences", report.differences},
        {"partial", report.partial}, {"ranked", report.ranked}, {"order", report.order}, {"leading_run_ids", report.leading_run_ids},
        {"rows", rows}, {"engineer_confirmed", false}, {"physical_validation_checked", false}};
}
}
