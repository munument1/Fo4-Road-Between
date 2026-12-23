#include "Encounters.h"
#include <algorithm>
#include <span>

namespace rb::travel {
const char* name(Scene scene) {
    constexpr const char* names[]={"none","raider","feral","dog","cart","radio","scout","vanilla",
        "mutant","gunner","yaoGuai","brotherhood","railroad","merchants","settlers",
        "institute","trapper","disciples","operators","pack","rustDevils","mechanist","rogue","local","tale"};
    static_assert(std::size(names)==static_cast<std::size_t>(Scene::count));
    return scene<Scene::count?names[static_cast<std::size_t>(scene)]:"none";
}
GroupRange groupRange(Scene scene,int level,bool solitary) {
    if (!threat(scene) && !civilian(scene)) return {};
    if (scene==Scene::settlers) return {1,3};
    if (scene==Scene::merchants) return {2,3};
    if (scene==Scene::yaoGuai || (scene==Scene::local && solitary)) return {1,1};
    if (scene==Scene::local) return {1,level<10?2:3};
    // The same rank tables still determine the leader. Delay larger packs
    // until the player has reached levels 10 (four) and 20 (five).
    const int cap=level<10?3:level<20?4:maxGroupSize;
    switch (scene) {
        case Scene::raider:case Scene::feral:return {2,cap};
        case Scene::dog:case Scene::gunner:case Scene::institute:case Scene::trapper:
        case Scene::disciples:case Scene::operators:case Scene::pack:return {2,std::min(4,cap)};
        default:return {2,3};
    }
}
Id affiliation(Scene s,Addons addons) {
    switch (s) {
        case Scene::raider: return 0x01CBED;
        case Scene::feral: return 0x077C6C;
        case Scene::dog: return 0x01D15B;
        case Scene::mutant: return 0x058305;
        case Scene::gunner: return 0x058303;
        case Scene::yaoGuai: return 0x0B3D82;
        case Scene::brotherhood: return 0x05DE41;
        case Scene::railroad: return 0x0994F6;
        case Scene::merchants: return 0x0342D0; // REScavengerFaction on LvlMerchant
        case Scene::settlers: return 0x02E005;
        default: return regionalFaction(s,addons);
    }
}

namespace {
// Fallout4.esm LChar* minimum levels and generic NPC_ forms. Maintain a small
// allow-list rather than picking unique or scripted additions to a modded list.
// Omit the protected rank 22 ghoul. Raise the first gunner, mutant and bear
// gates to the actual minimum level of their leader.
struct Tier {int level;Id base;Id melee{};};
constexpr Tier raider[]={
    { 1,0x03183A,0x047162},
    { 4,0x0758AF,0x0EB30F},
    { 9,0x1E7429,0x1E742B},
    {14,0x0758B0,0x0EB310},
    {21,0x0758B1,0x0EB311},
    {30,0x0758B2,0x0EB312},
    {39,0x149C9F,0x149CA1},
};
constexpr Tier feral[]={
    { 1,0x0758AD},
    { 9,0x11669D},
    {15,0x165790},
    {32,0x07ED08},
    {42,0x11669E},
    {52,0x07ED07},
    {62,0x1166A0},
};
constexpr Tier dog[]={
    { 1,0x01D15A},
    {12,0x1324D8},
    {20,0x1324D9},
    {30,0x1324DA},
    {40,0x1324DB},
    {50,0x1324DC},
};
constexpr Tier mutant[]={
    {10,0x0EDCC6,0x0EDCD6},
    {16,0x0EDCC7,0x0EDCD7},
    {22,0x0EDCC8,0x0EDCD8},
    {28,0x0EDCC9,0x0EDCD9},
    {35,0x0EDCCA,0x0EDCDA},
    {42,0x0EDCCB,0x0EDCDB},
    {48,0x14238B,0x14238E},
    {58,0x142391,0x142394},
    {68,0x142397,0x14239A},
};
constexpr Tier gunner[]={
    { 8,0x20F489},
    {14,0x0CE985},
    {22,0x0FD3A0},
    {30,0x0FD3A1},
    {38,0x0FD3A2},
    {46,0x070506},
    {58,0x070507},
    {70,0x070508},
    {82,0x070509},
    {94,0x07050A},
};
constexpr Tier yaoGuai[]={
    {16,0x0295A0},
    {26,0x0A0F33},
    {36,0x1437F2},
    {46,0x1437F3},
    {56,0x1437F4},
    {66,0x1437F5},
    {76,0x1437F6},
};
constexpr Tier brotherhood[]={
    { 1,0x0769FE},
    { 9,0x0769FA},
    {17,0x0769FB},
    {25,0x0769FC},
    {33,0x0769FD},
    {41,0x1F6B05},
    {49,0x1F6B06},
    {57,0x1F6B07},
    {67,0x21DDB7},
};
constexpr Tier railroad[]={
    { 1,0x17FCE9},
    { 9,0x183306},
    {18,0x183307},
    {27,0x183308},
    {36,0x183309},
    {45,0x18330A},
};

Pair scaled(std::span<const Tier> list,int level) {
    if (level<list.front().level) return {};
    auto rank=std::upper_bound(list.begin(),list.end(),level,[](int n,const Tier& t){return n<t.level;})-1;
    const auto& wing=rank==list.begin()?*rank:*(rank-1);
    return {rank->base,wing.melee?wing.melee:wing.base};
}
} // namespace
Pair roster(Scene s,Id world,const Population& state) {
    if ((!threat(s) && !civilian(s)) || state.blocked[static_cast<std::size_t>(s)]) return {};
    if (state.addons.custom(world)) return {}; // Unknown worlds use only their own actors and existing sites.
    if (world!=0x3C) {
        if (political(s) || s==Scene::raider) return {};
        if (state.addons.island(world) && s==Scene::gunner) return {};
        if (state.addons.park(world) && s==Scene::mutant) return {};
    }
    const auto level=std::max(1,state.level);
    switch (s) {
        case Scene::raider: return scaled(raider,level);
        case Scene::feral: return scaled(feral,level);
        case Scene::dog: return scaled(dog,level);
        case Scene::mutant: return scaled(mutant,level);
        case Scene::gunner: return scaled(gunner,level);
        case Scene::yaoGuai: return scaled(yaoGuai,level);
        case Scene::brotherhood: return state.brotherhood.atWar()?scaled(brotherhood,level):Pair{};
        case Scene::railroad: return state.railroad.atWar()?scaled(railroad,level):Pair{};
        case Scene::merchants: return {0x1C4033,0x02F5FC}; // LvlMerchant and REMerchantGuard
        case Scene::settlers: return {0x05DB93,0x05DB93}; // each REFarmerNoScript rolls independently
        default: return regionalRoster(s,world,state);
    }
}
} // namespace rb::travel
