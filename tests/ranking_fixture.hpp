// Подготавливает наборы режимов и результатов для тестов сравнения, ранжирования и подтверждения
// выбора инженером.

#pragma once
#include "lockingvalve/ranking.hpp"
namespace ranking_fixture {
using namespace std;

// Искусственные поля нужны только для проверки отбора и порядка режимов. Физическую модель здесь не проверяем.
inline vector<lockingvalve::RankingInput> inputs() {
    using namespace lockingvalve;
    // При копировании режима меняем идентификатор, чтобы различать записи в рейтинге.
    auto p = demo_project(); auto extra = p.modes[0]; extra.id = new_mode("D").id; extra.name = "D synthetic"; p.modes.push_back(extra);
    apply_teaching_conditions(p);
    for (auto& c : p.evaluation.criteria) { c.region = "whole_model"; c.interval = "all"; c.equality = "allow"; c.source = "Synthetic ranking limit"; }
    p.evaluation.target = {"whole_model", "minimum_within_tolerance", "Synthetic ranking target"};
    p.settings.target_c = 50; p.settings.tolerance_c = 0; p.settings.max_duration_s = 180;
    p.settings.max_c = 100; p.settings.max_delta_c = 100; p.settings.max_rate_c_min = 100;
    vector<RankingInput> values;
    for (size_t i = 0; i < 4; ++i) {
        SolverRequest q{p,p.modes[i].id,"rank-run-"+to_string(i),"rank-revision",2,2,180,1,60};
        RankingInput input; input.request = q; input.state = "completed"; input.result = encode_result(q, solve_sequential(q));
        input.result["frames"][1]["temperature_c"] = i == 0 ? Json({40,42,41,43}) : i == 2 ? Json({50,50,50,50}) : Json({50,51,52,53});
        input.result["frames"][2]["temperature_c"] = i == 0 ? Json({50,51,52,53}) : i == 2 ? Json({55,55,55,55}) : Json({55,56,57,58});
        input.result["frames"][3]["temperature_c"] = i == 0 || i == 2 ? Json({55,55,55,55}) : i == 3 ? Json({200,61,62,63}) : Json({60,61,62,63});
        values.push_back(std::move(input));
    }
    return values;
}
}
