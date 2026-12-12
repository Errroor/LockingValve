#pragma once
#include "ranking.hpp"
namespace lockingvalve {
void validate_engineer_name(const std::string& name);
void validate_utc_timestamp(const std::string& timestamp);
Json make_decision(const std::vector<RankingInput>& inputs, const Json& expected_ranking,
                   const std::string& selected_run_id, const std::string& engineer,
                   const std::string& confirmed_at_utc, const std::string& decision_id);
void validate_decision(const Json& decision);
Json new_decision_journal();
void validate_decision_journal(const Json& journal);
Json append_decision(const Json& journal, const Json& decision);
Json invalidate_decision(const Json& journal, const std::string& reason, const std::string& at_utc);
}
