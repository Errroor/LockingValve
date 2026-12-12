#pragma once
#include "project.hpp"
namespace lockingvalve {
struct ControlPoint {std::string name;double r_m=0,z_m=0;};
struct PointCell {size_t radial=0,axial=0,index=0;double r_center_m=0,z_center_m=0;};
struct PointSample {double time_s=0;std::optional<double> temperature_c;};
PointCell locate_point(const Json& result,const ControlPoint& point);
void validate_points(const Json& result,const std::vector<ControlPoint>& points);
std::vector<ControlPoint> default_points(const Json& result);
std::optional<double> point_temperature(const Json& result,size_t frame,const ControlPoint& point);
std::vector<PointSample> point_series(const Json& result,const ControlPoint& point);
Json encode_points(const Json& result,const std::vector<ControlPoint>& points);
std::vector<ControlPoint> decode_points(const Json& result,const Json& json);
}
