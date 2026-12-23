#pragma once
#include <array>
#include <cstddef>
#include <filesystem>
#include <string_view>
#include "Journey.h"

namespace rb::prefs {
enum Key : std::size_t {
    iLanguage, iUnits, bEnabled, bFollow, iSpeed,
    bPassTime, iPacePreset, iRoadPreset, iAirPreset,
    bVanilla, bLocalGroups, bVehicleEncounters, iLimit, iChance,
    iHostile, iFriendly, bUncertainGroups, iIdentifyPer, iDifficulty, bWrongTurns,
    bRoadStories,bStoryChains,bStoryCombat,iStoryCooldown,iStoryPriority,
    iPeopleWeight,iSalvageWeight,iHazardWeight,iFactionWeight,bCustomStories,iCustomStoryChance,Count
};
enum class Kind { toggle, choice, slider, percent };
struct Field {
    const char* id;
    const char* section;
    Kind kind;
    int initial,low,high;
};
inline constexpr std::array<Field,Count> fields{{
    {"iLanguage","display",Kind::choice,0,0,4},
    {"iUnits","display",Kind::choice,0,0,1},
    {"bEnabled","display",Kind::toggle,1,0,1},
    {"bFollow","display",Kind::toggle,1,0,1},
    {"iSpeed","display",Kind::percent,100,25,400},
    {"bPassTime","clock",Kind::toggle,1,0,1},
    {"iPacePreset","clock",Kind::choice,2,0,6},
    {"iRoadPreset","clock",Kind::choice,4,0,7},
    {"iAirPreset","clock",Kind::choice,1,0,6},
    {"bVanilla","stops",Kind::toggle,1,0,1},
    {"bLocalGroups","stops",Kind::toggle,1,0,1},
    {"bVehicleEncounters","stops",Kind::toggle,0,0,1},
    {"iLimit","stops",Kind::slider,3,0,8},
    {"iChance","stops",Kind::percent,65,0,100},
    {"iHostile","groups",Kind::percent,60,0,100},
    {"iFriendly","groups",Kind::percent,50,0,100},
    {"bUncertainGroups","groups",Kind::toggle,0,0,1},
    {"iIdentifyPer","groups",Kind::slider,6,1,10},
    {"iDifficulty","groups",Kind::choice,1,0,2},
    {"bWrongTurns","groups",Kind::toggle,1,0,1},
    {"bRoadStories","tales",Kind::toggle,1,0,1},
    {"bStoryChains","tales",Kind::toggle,1,0,1},
    {"bStoryCombat","tales",Kind::toggle,1,0,1},
    {"iStoryCooldown","tales",Kind::slider,72,0,168},
    {"iStoryPriority","tales",Kind::percent,50,0,100},
    {"iPeopleWeight","tales",Kind::percent,100,0,200},
    {"iSalvageWeight","tales",Kind::percent,100,0,200},
    {"iHazardWeight","tales",Kind::percent,100,0,200},
    {"iFactionWeight","tales",Kind::percent,100,0,200},
    {"bCustomStories","packs",Kind::toggle,1,0,1},
    {"iCustomStoryChance","packs",Kind::percent,35,0,100},
}};
using Values=std::array<int,Count>;

constexpr Values defaults() {
    Values values{};
    for (std::size_t i=0;i<Count;++i) values[i]=fields[i].initial;
    return values;
}
std::filesystem::path path(const std::filesystem::path& data);
Values read(const std::filesystem::path& data,bool korean);
bool save(const std::filesystem::path& data,const Values& values);
travel::Config config(const Values& values);
const char* label(const lang::Text& strings,std::string_view key);
void install(const std::filesystem::path& data,bool korean);
} // namespace rb::prefs
