// Проверяет, что выбранный режим соответствует результатам расчёта и действующим правилам.
// Записывает выбор инженера и сохраняет историю его изменений.

#include "lockingvalve/decision.hpp"
#include <algorithm>
#include <charconv>
#include <cmath>
#include <set>
#include <stdexcept>

namespace lockingvalve {
using namespace std;

namespace {
void require(bool ok, const char* message) { if (!ok) throw invalid_argument(message); }
void keys(const Json& json, initializer_list<const char*> fields) {
    require(json.is_object() && json.size() == fields.size(), "Неизвестные или отсутствующие поля записи решения");
    for (auto field : fields) require(json.contains(field), "Неизвестные или отсутствующие поля записи решения");
}
string read_string(const Json& value) { require(value.is_string(), "Ожидалась строка записи решения"); return value.get<string>(); }
bool hex_digest(const Json& value) {
    if (!value.is_string()) return false;
    auto text = value.get<string>();
    return text.size() == 64 && all_of(text.begin(), text.end(), [](char c) { return (c >= '0' && c <= '9') || (c >= 'a' && c <= 'f'); });
}
void identifier(const string& id) {
    require(!id.empty() && id.size() <= 128 && all_of(id.begin(), id.end(), [](unsigned char c) {
        return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '-' || c == '_';
    }), "Некорректный идентификатор решения");
}
const Json& selected_row(const Json& ranking, const string& run_id) {
    require(ranking.is_object() && ranking.at("format") == "lockingvalve-mode-ranking" && ranking.at("schema_version").is_number_integer() && ranking.at("schema_version") == 1 &&
        ranking.at("algorithm_version") == "verified-batch-ranking-1" && ranking.at("policy") == time_margin_order && ranking.at("state") == "ranked" &&
        ranking.at("ranked") == true && ranking.at("comparable") == true && ranking.at("engineer_confirmed") == false && !read_string(ranking.at("batch_id")).empty(),
        "Для подтверждения нужно актуальное сопоставимое сравнение с выбранным правилом");
    require(ranking.at("rows").is_array() && !ranking.at("rows").empty() && ranking.at("rows").size() <= 64, "Нет проверенных строк сравнения");
    const Json* selected = nullptr;
    for (auto& row : ranking.at("rows")) if (row.at("run_id") == run_id) { require(!selected, "Повторный запуск в сравнении"); selected = &row; }
    require(selected, "Выбранный запуск отсутствует в сравнении");
    const auto& row = *selected; const auto& check = row.at("constraints");
    require(row.at("candidate") == true && row.at("state") == "candidate" && row.at("source_state") == "completed" && row.at("rank").is_number_integer() && row.at("rank") > 0 &&
        check.at("state") == "passed" && check.at("all_evaluated") == true && check.at("has_violations") == false && row.at("target").at("state") == "reached" &&
        row.at("target_time_s").is_number() && isfinite(row.at("target_time_s").get<double>()) && row.at("target_time_s").get<double>() >= 0,
        "Непроверенный, нарушающий или не достигший цели режим подтверждать нельзя");
    require(hex_digest(row.at("result_sha256")) && !read_string(row.at("result_file")).empty(), "Потеряна ссылка на проверенный результат");
    auto request = decode_request(check.at("request"));
    require(request.run_id == run_id && check.at("run_id") == run_id && row.at("mode_id") == request.mode_id && check.at("mode_id") == request.mode_id &&
        row.at("input_revision") == request.input_revision && check.at("input_revision") == request.input_revision && check.at("project_id") == request.project.id &&
        check.at("model") == (request.project.fem?fem_model:thermal_model), "Потеряна связь решения со снимком входов и критериями");
    const size_t required = request.project.fem ? 4 : 3;
    require(check.at("checks").is_array() && check.at("checks").size() == required, "Нет полного набора проверок");
    const char* quantities[] = {"max_temperature", "temperature_difference", "heating_rate", "wall_gap"};
    for (size_t i = 0; i < required; ++i) require(check.at("checks")[i].at("quantity") == quantities[i] && check.at("checks")[i].at("state") == "passed", "Нет полного набора выполненных критериев");
    return row;
}
void journal_size(const Json& journal) { require(journal.dump().size() <= 16u * 1024u * 1024u, "Журнал решений превысил 16 МиБ"); }
}
void validate_engineer_name(const string& name) {
    require(!name.empty() && name.size() <= 256 && name.find_first_not_of(" \t\r\n") != string::npos, "Введите имя инженера, не длиннее 256 байт UTF-8");
    for (unsigned char c : name) require(c >= 32 && c != 127, "Имя не должно содержать управляющие символы");
    (void)Json(name).dump();
    bool content = false;
    for (size_t i = 0; i < name.size();) {
        auto first = static_cast<unsigned char>(name[i]); size_t length = first < 128 ? 1 : first < 224 ? 2 : first < 240 ? 3 : 4;
        const unsigned masks[] = {0,127,31,15,7}; unsigned code = first & masks[length];
        for (size_t j = 1; j < length; ++j) code = (code << 6) | (static_cast<unsigned char>(name[i+j]) & 63u);
        bool space = code == 32 || code == 0x85 || code == 0xa0 || code == 0x1680 || (code >= 0x2000 && code <= 0x200b) ||
            code == 0x2028 || code == 0x2029 || code == 0x202f || code == 0x205f || code == 0x2060 || code == 0x3000 || code == 0xfeff;
        content |= !space; i += length;
    }
    require(content, "Введите непустое имя инженера");
}
void validate_utc_timestamp(const string& value) {
    require(value.size() == 20 && value[4] == '-' && value[7] == '-' && value[10] == 'T' && value[13] == ':' && value[16] == ':' && value[19] == 'Z', "Время решения должно быть задано в UTC");
    auto number = [&](size_t start, size_t length) { int parsed = 0; auto first = value.data() + start; auto last = first + length;
        require(all_of(first,last,[](char c){return c>='0'&&c<='9';}), "Некорректное время решения");
        auto result = from_chars(first, last, parsed); require(result.ec == errc() && result.ptr == last, "Некорректное время решения"); return parsed; };
    int year = number(0,4), month = number(5,2), day = number(8,2);
    const int days[] = {31,28,31,30,31,30,31,31,30,31,30,31};
    const bool leap = year % 4 == 0 && (year % 100 != 0 || year % 400 == 0);
    require(year >= 1970 && month >= 1 && month <= 12 && day >= 1 &&
        day <= days[month-1] + (month == 2 && leap ? 1 : 0) &&
        number(11,2) < 24 && number(14,2) < 60 && number(17,2) < 60, "Некорректная дата или время решения");
}
// Повторная проверка не даёт подтвердить устаревшую рекомендацию.
Json make_decision(const vector<RankingInput>& inputs, const Json& expected, const string& run_id,
                   const string& engineer, const string& confirmed_at, const string& id) {
    validate_engineer_name(engineer); validate_utc_timestamp(confirmed_at); identifier(id);
    auto original = expected; auto batch_id = read_string(original.at("batch_id")); original.erase("batch_id");
    auto current = encode_ranking(rank_modes(inputs, read_string(expected.at("policy"))));
    require(current == original, "Результаты, критерии или сравнение изменились. Повторите проверку перед подтверждением");
    const auto& row = selected_row(expected, run_id); const auto& check = row.at("constraints");
    Json record = {{"format","lockingvalve-engineer-decision"},{"schema_version",1},{"decision_id",id},{"engineer",engineer},{"confirmed_at_utc",confirmed_at},
        {"batch_id",batch_id},{"project_id",check.at("project_id")},{"mode_id",row.at("mode_id")},{"run_id",run_id},{"input_revision",row.at("input_revision")},
        {"model",check.at("model")},{"solver_version",check.at("solver_version")},{"demonstration",check.at("demonstration")},
        {"result_file",row.at("result_file")},{"result_sha256",row.at("result_sha256")},{"ranking_snapshot",expected},
        {"identity_method","self-entered-name"},{"electronic_signature",false},{"scope","selection-for-saved-model-snapshot"},{"equipment_commands_sent",false}};
    validate_decision(record); return record;
}
void validate_decision(const Json& record) {
    keys(record,{"format","schema_version","decision_id","engineer","confirmed_at_utc","batch_id","project_id","mode_id","run_id","input_revision","model","solver_version","demonstration","result_file","result_sha256","ranking_snapshot","identity_method","electronic_signature","scope","equipment_commands_sent"});
    require(record.at("format") == "lockingvalve-engineer-decision" && record.at("schema_version").is_number_integer() && record.at("schema_version") == 1 &&
        record.at("identity_method") == "self-entered-name" && record.at("electronic_signature") == false && record.at("scope") == "selection-for-saved-model-snapshot" && record.at("equipment_commands_sent") == false,
        "Неизвестный формат или назначение решения");
    identifier(read_string(record.at("decision_id"))); validate_engineer_name(read_string(record.at("engineer"))); validate_utc_timestamp(read_string(record.at("confirmed_at_utc")));
    const auto& ranking = record.at("ranking_snapshot"); auto run_id = read_string(record.at("run_id"));
    const auto& row = selected_row(ranking, run_id); const auto& check = row.at("constraints");
    require(record.at("batch_id") == ranking.at("batch_id") && record.at("mode_id") == row.at("mode_id") && record.at("input_revision") == row.at("input_revision") &&
        record.at("result_file") == row.at("result_file") && record.at("result_sha256") == row.at("result_sha256"), "Ссылка решения не соответствует выбранной строке");
    for (auto field : {"project_id","model","solver_version","demonstration"}) require(record.at(field) == check.at(field), "Версии решения не соответствуют результату");
}
Json new_decision_journal() { return {{"format","lockingvalve-decision-journal"},{"schema_version",1},{"current_decision_id",nullptr},{"events",Json::array()}}; }
void validate_decision_journal(const Json& journal) {
    keys(journal,{"format","schema_version","current_decision_id","events"});
    require(journal.at("format") == "lockingvalve-decision-journal" && journal.at("schema_version").is_number_integer() && journal.at("schema_version") == 1 &&
        journal.at("events").is_array() && journal.at("events").size() <= 256, "Неизвестный или слишком большой журнал решений");
    Json current = nullptr; set<string> identifiers;
    for (auto& event : journal.at("events")) {
        if (event.at("kind") == "confirmed") {
            keys(event,{"kind","record"}); validate_decision(event.at("record")); auto id = read_string(event.at("record").at("decision_id"));
            require(identifiers.insert(id).second, "Повторный идентификатор решения"); current = id;
        } else {
            keys(event,{"kind","decision_id","at_utc","reason"});
            require(event.at("kind") == "invalidated" && !current.is_null() && event.at("decision_id") == current && !read_string(event.at("reason")).empty() && read_string(event.at("reason")).size() <= 512, "Некорректная отметка неактуальности решения");
            validate_utc_timestamp(read_string(event.at("at_utc"))); current = nullptr;
        }
    }
    require(current == journal.at("current_decision_id"), "Текущее решение не соответствует событиям журнала"); journal_size(journal);
}
Json append_decision(const Json& journal, const Json& record) {
    validate_decision_journal(journal); validate_decision(record); auto next = journal;
    require(journal.at("events").size() <= 254, "Журнал заполнен; новое решение не записано");
    next["events"].push_back({{"kind","confirmed"},{"record",record}}); next["current_decision_id"] = record.at("decision_id");
    validate_decision_journal(next); require(next.dump().size() <= 16u * 1024u * 1024u - 4096u, "Журнал заполнен; новое решение не записано"); return next;
}
// Отмену фиксируем отдельным событием, сохраняя первоначальный выбор.
Json invalidate_decision(const Json& journal, const string& reason, const string& at_utc) {
    validate_decision_journal(journal); if (journal.at("current_decision_id").is_null()) return journal;
    require(!reason.empty(), "Не указана причина неактуальности решения"); validate_utc_timestamp(at_utc); auto next = journal;
    next["events"].push_back({{"kind","invalidated"},{"decision_id",journal.at("current_decision_id")},{"at_utc",at_utc},{"reason",reason}});
    next["current_decision_id"] = nullptr; validate_decision_journal(next); return next;
}
}
