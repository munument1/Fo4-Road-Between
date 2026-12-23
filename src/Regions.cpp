#include "Encounters.h"
#include <algorithm>
#include <map>
#include <random>
#include <span>
#include <Windows.h>

namespace rb::travel {
namespace {
// File-local NPC_ IDs from the official LVLN ranks. The game decides load
// order. Nothing in this table assumes an installed or fixed-slot DLC.
struct Rank {int level;Id actor;};
constexpr Rank synth[]={
    {5,0x063EA0},{13,0x15F03C},{21,0x1A03F4},{29,0x1A03F5},
    {39,0x1A03F6},{49,0x1A03F7},{61,0x1A03F8},{71,0x1A03F9}};
constexpr Rank trapper[]={
    {8,0x002DB7},{14,0x002DB9},{22,0x002DBA},{30,0x002DBB},{38,0x002DBC},{46,0x002DBD}};
constexpr Rank disciples[]={
    {14,0x02E7FC},{21,0x02E7FD},{30,0x02E7FE},{39,0x02E7FF},
    {49,0x02E7EB},{59,0x02E7EC},{69,0x02E7ED}};
constexpr Rank operators[]={
    {14,0x02E800},{21,0x02E802},{30,0x02E804},{39,0x02E806},
    {49,0x02E808},{59,0x02E80A},{69,0x02E80C}};
constexpr Rank pack[]={
    {14,0x02E801},{21,0x02E803},{30,0x02E805},{39,0x02E807},
    {49,0x02E809},{59,0x02E80B},{69,0x02E80D}};
constexpr Rank raiderBot[]={
    {15,0x00109C},{22,0x00244C},{32,0x007079},{42,0x00E6BA},{52,0x00E6BB}};
constexpr Rank protectron[]={
    {15,0x001025},{22,0x002802},{32,0x001A7F},{42,0x00E6C1},{52,0x00E6C2}};
constexpr Rank handy[]={
    {15,0x00101D},{22,0x0026EF},{32,0x0026F4},{42,0x0026F5},{52,0x00E6AB}};
Pair ranked(Id prefix,std::span<const Rank> list,int level) {
    if (level<list.front().level) return {};
    const auto it=std::upper_bound(list.begin(),list.end(),level,[](int n,const Rank& r){return n<r.level;})-1;
    const auto& other=it==list.begin()?*it:*(it-1);
    return {prefix|it->actor,prefix|other.actor};
}
} // namespace
Id regionalFaction(Scene s,Addons a) {
    switch (s) {
        case Scene::institute:return 0x05E558;
        case Scene::trapper:return a.coast?a.coast|0x002DB4:0;
        case Scene::disciples:return a.nuka?a.nuka|0x00F438:0;
        case Scene::operators:return a.nuka?a.nuka|0x00F439:0;
        case Scene::pack:return a.nuka?a.nuka|0x00F43A:0;
        case Scene::rustDevils:return a.robot?a.robot|0x004385:0;
        // The robot faction is distinct from the Mechanist's own faction.
        case Scene::rogue:case Scene::mechanist:return a.robot?a.robot|0x010004:0;
        default:return 0;
    }
}
Pair regionalRoster(Scene s,Id world,const Population& p) {
    const auto a=p.addons;
    if (s==Scene::institute && world==0x3C && p.institute.atWar())
        return ranked(0,synth,p.level);
    if (s==Scene::trapper && a.island(world)) return ranked(a.coast,trapper,p.level);
    if (gang(s) && a.park(world)) {
        const auto i=int(s)-int(Scene::disciples);
        if (!p.gangs.enemy[i] || (!p.gangs.kickedOut && p.gangs.rebel!=i+1)) return {};
        if (s==Scene::disciples) return ranked(a.nuka,disciples,p.level);
        if (s==Scene::operators) return ranked(a.nuka,operators,p.level);
        return ranked(a.nuka,pack,p.level);
    }
    if (world!=0x3C || !a.robot || p.level<15 || !p.robots.attacks) return {};
    if (s==Scene::rustDevils) {
        // Scale the leading robot explicitly. The accompanying Rust Devil
        // retains DLC01LvlBotRaider's ordinary outfit and local level roll.
        return {ranked(a.robot,raiderBot,p.level).leader,a.robot|0x005050};
    }
    if ((s==Scene::mechanist && !p.robots.resolved) ||
        (s==Scene::rogue && p.robots.resolved && p.robots.radiants))
        return {ranked(a.robot,protectron,p.level).leader,ranked(a.robot,handy,p.level).partner};
    return {};
}

std::string localGroupName(const char* faction,const char* leader) {
    // FULL fields are already resolved against the active load order and
    // string tables. Never expose editor IDs or a missing string reference.
    for (const auto* raw:{faction,leader}) {
        if (!raw || !*raw) continue;
        const std::string_view name(raw,strnlen_s(raw,121));
        const auto first=name.find_first_not_of(' ');
        if (name.size()>120 || first==name.npos || name[first]=='$' || name.find_first_of("<>{}")!=name.npos ||
            name.substr(first).starts_with("LOOKUP FAILED") ||
            std::ranges::any_of(name,[](unsigned char c){return c<32 || c==127;}) ||
            !MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,name.data(),int(name.size()),nullptr,0)) continue;
        return std::string(name);
    }
    return {}; // The panel supplies scene.local in the selected language.
}

std::vector<Group> localGroups(const std::vector<Resident>& valid,int level,unsigned seed) {
    // One lottery slot per faction, not per face/sex variation or placed
    // reference. Use the closest eligible rank and another of the same faction.
    std::map<Id,std::vector<const Resident*>> families;
    for (const auto& actor:valid) if (actor.base && actor.faction && actor.level<=level)
        families[actor.faction].push_back(&actor);
    std::vector<Group> out;
    for (auto& [f,list]:families) {
        // Keep the same variant on preview, cancellation and final validation.
        // A new itinerary can use different equipment or face variants.
        std::ranges::sort(list,{},&Resident::base);
        if (seed) std::shuffle(list.begin(),list.end(),std::mt19937(seed^f));
        std::stable_sort(list.begin(),list.end(),[](const auto* a,const auto* b){
            return a->level>b->level;
        });
        const auto* lead=list.front();
        // A solitary creature never becomes a follower in a mixed faction.
        const Resident* other=lead;
        if (!lead->solitary) {
            for (const auto* candidate:list) {
                if (candidate->solitary || candidate==lead) continue;
                if (other==lead || candidate->level<lead->level) other=candidate;
                if (candidate->level<lead->level) break;
            }
        }
        out.push_back({{lead->base,other->base},f,lead->needsEnemy || other->needsEnemy,{},lead->solitary});
    }
    return out;
}
bool available(Scene scene,Id world,const Population& p,const Group& selected) {
    if (!selected.pair || !selected.faction) return false;
    if (scene==Scene::local)
        return p.addons.custom(world) && std::ranges::any_of(p.locals,[&](const Group& g){
            return g.faction==selected.faction && g.pair==selected.pair && g.needsEnemy==selected.needsEnemy && g.solitary==selected.solitary;
        });
    return roster(scene,world,p)==selected.pair && affiliation(scene,p.addons)==selected.faction &&
        requiresEnemy(scene)==selected.needsEnemy;
}
} // namespace rb::travel
