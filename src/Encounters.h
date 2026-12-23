#pragma once
#include "Nav.h"
#include <array>
#include <cstddef>

namespace rb::travel {
enum class Scene {
    none, raider, feral, dog, cart, radio, scout, vanilla,
    mutant, gunner, yaoGuai, brotherhood, railroad, merchants, settlers,
    institute, trapper, disciples, operators, pack, rustDevils, mechanist, rogue, local, tale, count
};
constexpr std::array enemies{Scene::raider,Scene::feral,Scene::dog,Scene::mutant,Scene::gunner,
    Scene::yaoGuai,Scene::brotherhood,Scene::railroad};
constexpr std::array regional{Scene::institute,Scene::trapper,Scene::disciples,Scene::operators,
    Scene::pack,Scene::rustDevils,Scene::mechanist,Scene::rogue};
constexpr std::array civilians{Scene::merchants,Scene::settlers};
constexpr std::array classicStories{Scene::cart,Scene::radio,Scene::scout};
constexpr bool civilian(Scene s) {return s==Scene::merchants || s==Scene::settlers;}
constexpr bool threat(Scene s) {
    return (s>=Scene::raider && s<=Scene::dog) || (s>=Scene::mutant && s<=Scene::railroad) ||
        (s>=Scene::institute && s<=Scene::local);
}
constexpr bool political(Scene s) {return s==Scene::brotherhood || s==Scene::railroad;}
constexpr bool gang(Scene s) {return s>=Scene::disciples && s<=Scene::pack;}
constexpr bool requiresEnemy(Scene s) {return political(s) || gang(s) || s==Scene::institute;}
const char* name(Scene s);
Id affiliation(Scene s,Addons addons={});
Id regionalFaction(Scene s,Addons addons);
struct Progress {
    bool encountered{},expelled{},destroyed{},member{},enemy{};
    bool atWar() const {return encountered && expelled && enemy && !destroyed && !member;}
};
constexpr int maxGroupSize=5;
struct GroupRange {
    int min{},max{};
    bool contains(int n) const {return min>0 && n>=min && n<=max;}
};
GroupRange groupRange(Scene scene,int level,bool solitary=false);

// These are two *roles*, independent of how many actors will be placed.
// Only slot zero can be the leader (in particular, a travelling merchant).
struct Pair {
    Id leader{},partner{};
    explicit operator bool() const {return leader && partner;}
    Id role(std::size_t index) const {return index==0?leader:partner;}
    bool operator==(const Pair&) const = default;
};
struct Group {
    Pair pair;
    Id faction{};
    bool needsEnemy{};
    std::string label;
    bool solitary{};
};
struct Gangs {
    bool kickedOut{};
    int rebel{};
    std::array<bool,3> enemy{};
};
struct Robots {
    bool attacks{},resolved{},radiants{};
};
// Read from the loaded save on the game thread. Never write to factions or quest stages.
struct Population {
    int level=1;
    Progress brotherhood,railroad;
    std::array<bool,static_cast<std::size_t>(Scene::count)> blocked{};
    Progress institute;
    Addons addons;
    Gangs gangs;
    Robots robots;
    std::vector<Group> locals;
    bool minutemen{};
};
Pair regionalRoster(Scene scene,Id world,const Population& state);
std::string localGroupName(const char* faction,const char* leader);
std::vector<Group> localGroups(const std::vector<Resident>& valid,int level,unsigned seed=0);
bool available(Scene scene,Id world,const Population& state,const Group& selected);
Pair roster(Scene scene,Id world,const Population& state);
} // namespace rb::travel
