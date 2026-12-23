#pragma once
#include <F4SE/F4SE.h>

namespace rb::support {
// Check the two complete runtime/loader pairs before touching a game object.
// OG reports TaskInterface v2 but has no AddTaskPermanent slot.
inline bool accepts(const F4SE::QueryInterface* api) noexcept {
    if (!api || api->IsEditor()) return false;
    const auto game=api->RuntimeVersion(), loader=api->F4SEVersion();
    return (game==F4SE::RUNTIME_1_10_163 && loader>=REL::Version{0,6,23,0} && loader<REL::Version{0,7,0,0}) ||
           (game==F4SE::RUNTIME_1_11_240 && loader>=REL::Version{0,7,9,0});
}
} // namespace rb::support
