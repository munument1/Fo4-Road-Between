#pragma once
#include "Dashes.h"
#include "Journey.h"

namespace rb::panel {
// The game task owns the journey. The map and the modal only see snapshots.
bool install();
bool open();
bool opened();
Id id();
void close();
void publish(const travel::View& view);
void clear();
std::shared_ptr<const travel::View> snapshot(Id sequence);
struct Command {
    travel::Input event{};
    double metres{};
    bool mapKey{};
};
Command take(const travel::View& view);
bool focused();
void draw(const travel::View& view, float w,float h,float scale,dashes::Pixel position,dashes::Pixel direction);
} // namespace rb::panel
