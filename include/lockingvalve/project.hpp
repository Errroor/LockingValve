#pragma once
#include <filesystem>
#include <optional>
#include <string>
#include <vector>
#include <nlohmann/json.hpp>

namespace lockingvalve {
using Json = nlohmann::json;
struct Problem { std::string field; std::string message; };
struct Geometry {
    std::optional<double> inner_mm, outer_mm, length_mm, wall_mm;
    std::optional<double> inlet_mm, outlet_mm, stem_mm;
};
struct TimePoint {
    std::optional<double> time_s, temperature_c;
};
struct BoundaryCondition {
    std::string region;
    std::string type="unspecified", interpolation="unspecified", jumps="unspecified", after_last="unspecified";
    std::optional<double> transfer;
    std::string source;
    std::vector<TimePoint> points;
};
struct HeatingMode {
    std::string id, name;
    std::optional<double> start_c, end_c, ramp_s, transfer;
    bool included = true;
    std::vector<BoundaryCondition> boundaries;
};
struct PackageSettings {
    std::optional<double> environment_c, outer_transfer, target_c, tolerance_c, max_duration_s;
    std::optional<double> max_c, max_delta_c, max_rate_c_min;
    std::string source;
};
struct Material {
    std::string id, source;
    std::optional<double> density, heat_capacity, conductivity;
};
struct Criterion {
    std::string quantity,unit,region="unspecified",interval="unspecified",equality="unspecified",source;
    std::optional<double> start_s,end_s;
};
struct TargetDefinition {
    std::string region="unspecified",rule="unspecified",source;
};
struct EvaluationRules {
    std::vector<Criterion> criteria;
    TargetDefinition target;
};
struct FemSettings {
    std::string profile="cylinder";
    double flange_mm=23.65, alpha_initial=8000, tolerance=1e-12;
    int max_iterations=3000;
};
struct Project {
    std::string id, name;
    std::string template_id = "blank-axisymmetric";
    int template_version = 1;
    bool demonstration = false;
    Geometry geometry;
    Material material;
    std::optional<double> initial_c;
    std::vector<HeatingMode> modes;
    PackageSettings settings;
    EvaluationRules evaluation;
    std::optional<FemSettings> fem;
};
struct GeometrySI { double inner_m, outer_m, length_m; };

Project new_project(std::string name);
Project demo_project();
Project nir_project();
HeatingMode new_mode(std::string name);
std::vector<BoundaryCondition> new_boundaries();
// complete=false permits missing draft values, but checks entered values and ordering.
std::vector<Problem> validate_boundaries(const std::vector<BoundaryCondition>& boundaries,bool complete);
Json encode_boundaries(const std::vector<BoundaryCondition>& boundaries);
std::vector<BoundaryCondition> decode_boundaries(const Json& json);
EvaluationRules new_evaluation();
std::vector<Problem> validate_evaluation(const EvaluationRules& rules,const PackageSettings& settings,bool complete);
Json encode_evaluation(const EvaluationRules& rules);
EvaluationRules decode_evaluation(const Json& json);
std::vector<Problem> validate(const Project& project);
GeometrySI geometry_si(const Project& project);
Json encode(const Project& project);
Project decode(const Json& json);
Project open_project(const std::filesystem::path& path);
void save_project(const Project& project, const std::filesystem::path& path);
// Checks the process exchange envelope, not physical accuracy of its payload.
void validate_exchange(const Json& message);
}
