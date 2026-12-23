#pragma once
#include "Nav.h"
#include <cmath>
#include <string_view>
#include <unordered_map>

namespace rb::vehicles {
using Fleet=std::unordered_map<Id,Transport>;
using Lookup=std::function<Id(std::string_view,Id)>;
// Catalog keys are plugin-local. The consumer supplies the active load order.
void read(Fleet& fleet,std::string_view json,const Lookup& lookup);
void load(const std::filesystem::path& data,const std::vector<File>& files);
Ride current();
inline bool finiteLocation(Vec position) {
    return std::isfinite(position.x) && std::isfinite(position.y) && std::isfinite(position.z);
}
bool validLocation(const Ride& ride);
bool permits(const Ride& ride);
} // namespace rb::vehicles
