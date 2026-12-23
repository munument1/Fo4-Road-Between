#include "Vehicles.h"
#include <charconv>
#include <nlohmann/json.hpp>

namespace rb::vehicles {
void read(Fleet& fleet,std::string_view text,const Lookup& lookup) {
    const auto root=nlohmann::json::parse(text,nullptr,false);
    if (!root.is_object() || !root.contains("vehicles") || !root["vehicles"].is_object()) return;
    for (const auto& [key,def]:root["vehicles"].items()) {
        const auto bar=key.find('|');
        if (!def.is_object() || !bar || bar==key.npos || bar>255 || key.find_first_of("/\\:")!=key.npos ||
            key.find('\0')!=key.npos) continue;
        std::string_view number=std::string_view(key).substr(bar+1);
        if (number.starts_with("0x") || number.starts_with("0X")) number.remove_prefix(2);
        Id local{};
        const auto [end,error]=std::from_chars(number.data(),number.data()+number.size(),local,16);
        if (error!=std::errc{} || end!=number.data()+number.size() || !local || local>0xffffff) continue;
        const auto base=lookup(std::string_view(key).substr(0,bar),local);
        if (!base) continue;
        auto has=[&](const char* field){return def.contains(field) && def[field].is_object();};
        // A rotor-equipped amphibious craft can fly. A hover car follows
        // terrain just like a wheeled car. Never guess flight from its name.
        const auto mode=has("plane") || has("rotor") || has("airship")?Transport::air:
            has("boat")?Transport::water:Transport::road;
        auto [it,inserted]=fleet.emplace(base,mode);
        if (!inserted && it->second!=mode) it->second=Transport::unknown;
    }
}
} // namespace rb::vehicles
