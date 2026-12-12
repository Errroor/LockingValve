#pragma once
#include "project.hpp"
#include <array>
namespace lockingvalve {
struct MetricFrame {
    double time_s=0,minimum_c=0,maximum_c=0,difference_c=0,mean_c=0;
    std::optional<double> maximum_rate_c_min;
};
struct RegionMetrics {std::string region;std::vector<MetricFrame> frames;};
struct MetricsAnalysis {std::string run_id,input_revision;std::array<RegionMetrics,5> regions;Json fem_summary;};
struct TargetMetrics {
    std::string state="undefined",reason;
    std::optional<double> time_s;
    double observed_until_s=0;
};
MetricsAnalysis analyze_metrics(const Json& result);
TargetMetrics evaluate_target(const MetricsAnalysis& analysis,const TargetDefinition& target,const PackageSettings& settings);
Json encode_metrics(const Json& result,const MetricsAnalysis& analysis,const TargetDefinition& target,const PackageSettings& settings);
}
