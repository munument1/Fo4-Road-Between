#pragma once
#include "Dashes.h"

namespace rb::overlay {
struct Layer {
    std::string editor;
    dashes::Transform transform;
};
struct Status {
    std::size_t points{}, frames{}, strips{};
};
bool install();
void publish(Id sequence,std::vector<Layer> layers,std::vector<Vec> path,bool marker);
void clear();
Status status();
} // namespace rb::overlay
