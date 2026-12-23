#include "Residents.h"
#include <algorithm>
#include <array>
#include <map>
#include <stdexcept>
#include <string_view>
#include <utility>

namespace rb::residents {
void Index::merge(Index&& update) {
    const auto replace=[](auto& accumulated,auto& patch) {
        for (auto& [id,value]:patch) accumulated.insert_or_assign(id,std::move(value));
    };
    replace(refs,update.refs);
    replace(bases,update.bases);
    replace(lists,update.lists);
    replace(factions,update.factions);
    replace(quests,update.quests);
}
namespace {
bool special(std::string_view editor) {
    for (auto token:{"boss","checkpoint","militia","ambush","script","quest","cutscene","scene","turret","captive",
            "prisoner","friendly","pacifist","companion","merchant","trader","settler","civilian","child",
            "corpse","dead","dummy","debug","test","legendary","suicid","minebot","hitsquad","holotape",
            "lookout","grenade","missile","missle","vertibird","patrol","guard","trapdoor","explosi"})
        if (editor.contains(token)) return true;
    for (auto prefix:{"mq","ms","sq","quest","dn","ffer"}) {
        const auto pos=editor.find(prefix);
        if (pos==editor.npos) continue;
        const auto i=pos+std::string_view(prefix).size();
        if (i<editor.size() && editor[i]>='0' && editor[i]<='9') return true;
    }
    return false;
}
bool reserved(Id f,Addons a) {
    // Political and official story groups have their own gates. A mod using one
    // as set dressing must not bring it back through automatic discovery.
    switch (f) {
        case 0x1C21C: case 0x5DE41: case 0x994F6: case 0x5E558: case 0x83B31:
        case 0x342D0: case 0x2E005: return true;
    }
    return (a.nuka && f>=(a.nuka|0xF438) && f<=(a.nuka|0xF43A)) ||
        (a.robot && (f==(a.robot|0x4385) || f==(a.robot|0x10004) || f==(a.robot|0x8B5)));
}
struct Detector {
    const Index& db;
    Addons addons;
    std::unordered_set<Id> aliases;
    bool safe(Id id,const Base& b) const {
        return b.valid && !aliases.contains(id) && !special(b.editor);
    }
    Id primary(const std::vector<Id>& memberships,const std::string& actor) const {
        Id best=0;
        int score=0;
        for (Id f:memberships) {
            const auto it=db.factions.find(f);
            if (it==db.factions.end() || it->second.empty() || reserved(f,addons)) return 0;
            std::string_view key=it->second;
            bool helper=false;
            for (const auto* word:{"voice","dialogue","crime","friend","allied","smoker","idle","hit","combatstyle",
                                   "captive","companion","excluded","exclusion","vendor","player","follower","workshop"})
                if (key.contains(word)) {helper=true;break;}
            if (helper || special(key)) continue;
            const bool suffix=key.ends_with("faction");
            if (suffix) key.remove_suffix(7);
            if (const auto i=key.rfind('_');i!=key.npos) key.remove_prefix(i+1);
            const bool matches=key.size()>=3 && actor.contains(key);
            const int s=(matches?4:0)+(suffix?2:0)+1;
            if (s>score) {best=f;score=s;}
            else if (s==score && best!=f) best=0; // ambiguous combat faction
        }
        return best;
    }
    // Resolve only simple, single-parent NPC inheritance. Never send LVLN,
    // a scripted actor, or an unresolved random template to PlaceAtMe.
    Resident concrete(Id id,int minimum) const {
        Resident result{id};
        int aggression=-1;
        bool stats=false,baseData=false,affinity=false;
        const Base* first=nullptr;
        for (int depth=0;id;++depth) {
            const auto it=db.bases.find(id);
            if (depth>=12 || it==db.bases.end() || !safe(id,it->second)) return {};
            const auto& npc=it->second;
            if (!first) first=&npc;
            // Read the NPC and inherited editor IDs, never translated FULL
            // names. A custom template may inherit a giant creature's body.
            for (auto token:{"deathclaw","yaoguai","yao_guai","behemoth","mirelurkqueen","fogcrawler"})
                if (npc.editor.contains(token)) result.solitary=true;
            if (!stats && !(npc.mask&2)) {minimum=std::max(minimum,npc.level);stats=true;}
            if (!affinity && !(npc.mask&4)) {result.memberships=npc.factions;affinity=true;}
            if (aggression<0 && !(npc.mask&16)) {
                if (npc.aggression<0) return {};
                aggression=npc.aggression;
            }
            if (!baseData && !(npc.mask&128)) {
                if (!(npc.flags&8)) return {}; // ordinary respawning actors only
                baseData=true;
            }
            id=npc.parent;
        }
        if (!first || !stats || !affinity || !baseData || (aggression!=1 && aggression!=2)) return {};
        result.level=minimum;
        result.needsEnemy=aggression==1; // merely aggressive actors need current hostility
        result.faction=primary(result.memberships,first->editor);
        return result;
    }
    void expand(Id root,std::map<Id,Resident>& result) const {
        struct Node {Id id;int minimum;int depth;};
        std::vector<Node> pending{{root,1,0}};
        std::unordered_map<Id,int> visited;
        int budget=4096;
        while (!pending.empty() && --budget>0) {
            const auto [id,minimum,depth]=pending.back();
            pending.pop_back();
            if (depth>12 || aliases.contains(id)) continue;
            auto& level=visited[id];
            if (level && level<=minimum) continue;
            level=minimum;
            if (const auto list=db.lists.find(id);list!=db.lists.end()) {
                if (special(list->second.editor) || db.bases.contains(id)) continue;
                for (const auto& [target,gate]:list->second.entries)
                    pending.push_back({target,std::max(gate,minimum),depth+1});
                continue;
            }
            const auto it=db.bases.find(id);
            if (it==db.bases.end() || !safe(id,it->second)) continue;
            const auto& npc=it->second;
            if (npc.parent && db.lists.contains(npc.parent)) {
                // A custom wrapper may turn enemies into allies, change AI or
                // supply its own stats. Do not strip those overrides.
                if ((npc.mask&0x16)==0x16) pending.push_back({npc.parent,minimum,depth+1});
                continue;
            }
            auto actor=concrete(id,minimum);
            if (!actor.faction) continue;
            if (auto found=result.find(id);found!=result.end() && found->second.level<=actor.level) continue;
            result.insert_or_assign(id,std::move(actor));
        }
    }
};
} // namespace

std::unordered_map<Id,std::vector<Resident>> Index::finish(Addons addons,const Cancel& stop) const {
    Detector detector{*this,addons};
    for (const auto& [quest,targets]:quests) detector.aliases.insert(targets.begin(),targets.end());
    struct Evidence {
        std::array<Vec,3> points{};
        std::size_t count{};
        bool temporary{};
        void add(const Placement& ref) {
            temporary|=!ref.persistent;
            if (count==points.size()) return;
            for (std::size_t i=0;i<count;++i) if (horizontal(points[i]-ref.point)<128.f) return;
            points[count++]=ref.point;
        }
    };
    std::map<Id,std::map<Id,Evidence>> worlds;
    std::vector<Id> outdoor;
    for (const auto& [id,ref]:refs)
        if (ref.actor && addons.custom(ref.world) && !detector.aliases.contains(id)) outdoor.push_back(id);
    std::ranges::sort(outdoor);
    for (const auto id:outdoor) {
        const auto& ref=refs.at(id);
        worlds[ref.world][ref.actor].add(ref);
    }
    std::unordered_map<Id,std::vector<Resident>> result;
    for (const auto& [world,roots]:worlds) {
        std::map<Id,Resident> candidates;
        for (const auto& [base,evidence]:roots) {
            if (stop && stop()) throw std::runtime_error("cancelled");
            // Persistent generic actors exist in some worlds. Require three
            // independent outdoor samples if there is no temporary evidence.
            if (evidence.count>=(evidence.temporary?2u:3u)) detector.expand(base,candidates);
        }
        for (auto& [id,actor]:candidates) result[world].push_back(std::move(actor));
    }
    return result;
}
} // namespace rb::residents
