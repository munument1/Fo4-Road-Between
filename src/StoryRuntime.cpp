#include "StoryRuntime.h"
#include "SaveRecords.h"
#include <F4SE/F4SE.h>
#include <RE/Fallout.h>
#include <spdlog/spdlog.h>
#include <mutex>
#include <algorithm>
#include <limits>
#include <utility>
#include <vector>
#include <cmath>

namespace rb::travel::stories {
namespace {
using Storage=F4SE::SerializationInterface;
std::mutex saveLock;
Archive archive;
bool installed{};
struct Form {
    Id id;
    RE::ENUM_FORM_ID type;
};
// Fixed stackable goods for the reversible cost/reward ledger. Scenario gear
// and resources go through separate typed, game-thread-only checks below.
using enum RE::ENUM_FORM_ID;
constexpr Form supplies[]={
    {0x00000F,kMISC}, {0x00000A,kMISC}, {0x0366C0,kALCH}, {0x023736,kALCH},
    {0x023742,kALCH}, {0x024057,kALCH}, {0x04835D,kALCH}, {0x04CE87,kAMMO},
    {0x0C1897,kAMMO}, {0x01F276,kAMMO}
};
static_assert(std::size(supplies)==Inventory{}.size());
// The test behind the game's own GetPlayerFollowers, which the walking script
// uses to bring companions along. A teammate told to wait does not follow.
bool follows(const RE::Actor& actor,const RE::PlayerCharacter& player) {
    const auto* process=actor.currentProcess;
    if (!process) return false;
    constexpr std::uint32_t playerFollower=1u<<4; // package flag "treat as player follower"
    constexpr std::int32_t followProcedure=0x2b;  // keeps its subject in followTarget instead
    const auto& current=process->currentPackage;
    if (const auto* package=current.package) {
        if (current.modifiedPackageFlag&playerFollower) return true;
        const auto type=static_cast<RE::PTYPE>(package->data.packType);
        if (((type==RE::PTYPE::kFollow && package->procedureType.underlying()!=followProcedure) ||
             type==RE::PTYPE::kAccompany) && process->target.get().get()==&player) return true;
    }
    return process->followTarget.get().get()==&player;
}
class Backpack final : public Account {
    RE::PlayerCharacter* player=RE::PlayerCharacter::GetSingleton();
    // One departure asks for every story. Look for followers only once.
    mutable bool looked{};
    mutable std::optional<std::vector<Id>> party;
    // The reference and NPC record IDs of everyone following the player.
    std::optional<std::vector<Id>> followers() const {
        const auto* lists=RE::ProcessLists::GetSingleton();
        if (!lists || !player || player->IsDead(false)) return {};
        std::vector<Id> out;
        // Someone who fell behind can be in a lower list and still arrives with the player.
        for (const auto* list:{&lists->highActorHandles,&lists->middleHighActorHandles,
                               &lists->middleLowActorHandles,&lists->lowActorHandles})
            for (const auto& handle:*list) {
                const auto actor=handle.get();
                if (!actor || actor.get()==player || actor->IsDeleted() || actor->IsDisabled() ||
                    actor->IsDead(false) || !follows(*actor,*player)) continue;
                const auto* npc=actor->GetObjectReference();
                out.insert(out.end(),{actor->GetFormID(),npc?npc->GetFormID():0});
                spdlog::info("Road stories: {:08X} is following, NPC {:08X}",actor->GetFormID(),out.back());
            }
        return out;
    }
    RE::TESBoundObject* resolve(Supply item) const {
        const auto i=static_cast<unsigned>(item);
        if (!player || player->IsDead(false) || i>=std::size(supplies)) return nullptr;
        const auto [id,type]=supplies[i];
        auto* object=RE::TESForm::GetFormByID(id);
        return object && !object->IsDeleted() && object->GetFormType()==type?
            object->As<RE::TESBoundObject>():nullptr;
    }
    template<class T> T* form(Id id) const {
        if (!id || !player || player->IsDead(false)) return nullptr;
        auto* object=RE::TESForm::GetFormByID<T>(id);
        return object && !object->IsDeleted()?object:nullptr;
    }
    RE::TESBoundObject* gear(Id id) const {
        auto* object=form<RE::TESBoundObject>(id);
        return object && (object->GetFormType()==kWEAP || object->GetFormType()==kARMO) &&
               RE::ActorEquipManager::GetSingleton()?object:nullptr;
    }
    RE::ActorValueInfo* resource(const Drain& d) const {
        if (!player || player->IsDead(false)) return nullptr;
        const auto* av=RE::ActorValue::GetSingleton();
        if (!av) return nullptr;
        if (d.resource==Resource::health) return av->health;
        if (d.resource==Resource::ap) return av->actionPoints;
        if (!(d.form>>24) || (d.form>>24)==0xff) return nullptr;
        auto* value=form<RE::ActorValueInfo>(d.form);
        using F=RE::ActorValue::Flags;
        if (!value || value==av->health || value==av->actionPoints ||
            value->flags.any(F::kHardcoded,F::kDerived,F::kEnumeration,F::kNoScriptModAV,
                             F::kDamageIsPositive,F::kDepreciated)) return nullptr;
        return value;
    }
public:
    bool perk(Id id) const override {
        auto* p=form<RE::BGSPerk>(id);
        return p && player->GetPerkRank(p)>0;
    }
    bool keyword(Id id) const override {
        auto* k=form<RE::BGSKeyword>(id);
        return k && static_cast<const RE::IKeywordFormBase&>(*player).HasKeyword(k);
    }
    std::optional<bool> accompanied(std::span<const Id> who) const override {
        if (!std::exchange(looked,true)) party=followers();
        if (!party) return {};
        return who.empty()?!party->empty():std::ranges::any_of(who,[&](Id id) {return std::ranges::contains(*party,id);});
    }
    int owned(Id id) const override {
        auto* item=gear(id);
        if (!item) return -1;
        const auto n=player->GetInventoryObjectCount(item);
        return n<=static_cast<unsigned>(std::numeric_limits<int>::max())?int(n):-1;
    }
    bool grant(Id id) override {
        auto* item=gear(id);
        if (!item || player->GetInventoryObjectCount(item)) return false;
        player->AddObjectToContainer(item,{},1,nullptr,RE::ITEM_REMOVE_REASON::kNone);
        return player->GetInventoryObjectCount(item)>0;
    }
    bool equip(Id id) override {
        auto* item=gear(id);
        auto* bag=item?player->inventoryList:nullptr;
        if (!bag) return false;
        // Use the actual inventory instance, including its weapon/armour mods.
        // An already equipped copy wins. Never replace a locked or temporary stack.
        using Stack=RE::BGSInventoryItem::Stack;
        std::optional<std::uint32_t> choice;
        std::optional<RE::BGSObjectInstance> instance;
        {
            RE::BSAutoReadLock guard(bag->rwLock);
            for (const auto& entry:bag->data) if (entry.object==item) {
                std::uint32_t index=0;
                for (auto* stack=entry.stackData.get();stack;stack=stack->nextStack.get(),++index) {
                    if (!stack->GetCount()) continue;
                    if (stack->IsEquipped()) return true;
                    if (!choice && !stack->flags.any(Stack::Flag::kEquipStateLocked,Stack::Flag::kTemporary))
                        choice=index;
                }
                if (choice) instance.emplace(item,entry.GetInstanceData(*choice));
                break;
            }
        }
        auto* manager=RE::ActorEquipManager::GetSingleton();
        const bool ok=manager && instance && manager->EquipObject(player,*instance,*choice,1,nullptr,
                                                               false,false,true,true,false);
        if (!ok) spdlog::warn("Scenario equipment {:08X} was not equipped",id);
        return ok;
    }
    std::optional<float> value(const Drain& d) const override {
        if (auto* av=resource(d)) return player->GetActorValue(*av);
        return {};
    }
    bool damage(const Drain& d,float amount) override {
        auto* av=resource(d);
        if (!av || !std::isfinite(amount) || amount<=0 || amount>1000) return false;
        const float before=player->GetActorValue(*av);
        if (!std::isfinite(before)) return false;
        const float floor=d.resource==Resource::health?1.f:0.f;
        const auto safe=std::min(amount,before-floor);
        if (safe<=0) return true;
        // Respect engine damage modifiers. No base AV write, no retry after callbacks.
        player->ModActorValue(RE::ACTOR_VALUE_MODIFIER::kDamage,*av,-safe);
        const float after=player->GetActorValue(*av);
        return std::isfinite(after) && after<before;
    }
    int count(Supply item) const override {
        auto* object=resolve(item);
        if (!object) return -1;
        const auto n=player->GetInventoryObjectCount(object);
        return n<=static_cast<unsigned>(std::numeric_limits<int>::max())?int(n):-1;
    }
    void change(Supply item,int amount) override {
        auto* object=resolve(item);
        if (!object || !amount || amount>8000 || amount< -8000) return;
        if (amount<0) {
            RE::TESObjectREFR::RemoveItemData request(object,-amount);
            player->RemoveItem(request);
        } else {
            player->AddObjectToContainer(object,{},amount,nullptr,RE::ITEM_REMOVE_REASON::kNone);
        }
    }
};

void F4SEAPI save(const Storage* storage) {
    const auto snapshot=[]{
        std::scoped_lock lock(saveLock);
        return SavedRecords(archive.saved);
    }();
    snapshot.write(*storage,[](const char* name){
        spdlog::error("Unable to write {} to the F4SE save",name);
    });
}
void F4SEAPI load(const Storage* storage) {
    auto data=readRecords(*storage,[](const char* name,std::uint32_t version,std::uint32_t length){
        spdlog::warn("Skipped invalid {} record version={} bytes={}",name,version,length);
    });
    std::scoped_lock lock(saveLock);
    archive.reset(data.memory);
    if(data.tales || data.packs)
        spdlog::info("Road history restored | leads={:X} custom={}",data.memory.threads,data.memory.custom.size());
}
void F4SEAPI revert(const Storage*) {
    std::scoped_lock lock(saveLock);
    archive.reset();
}
} // namespace
bool install() {
    auto* storage=F4SE::GetSerializationInterface();
    if (!storage || storage->Version()<Storage::kVersion) return false;
    storage->SetUniqueID(owner);
    storage->SetRevertCallback(revert);
    storage->SetLoadCallback(load);
    storage->SetSaveCallback(save);
    installed=true;
    return true;
}
bool ready() {return installed;}
Session departure(const Rules& rules) {
    Backpack player;
    Inventory stock{};
    for (unsigned i=0;i<stock.size();++i) stock[i]=player.count(Supply(i));
    auto* cal=RE::Calendar::GetSingleton();
    const auto stamp=cal && cal->gameDaysPassed?minuteStamp(cal->gameDaysPassed->value):0U;
    auto session=[&] {
        std::scoped_lock lock(saveLock);
        return archive.start(stock,stamp);
    }();
    session.qualify(rules,player);
    return session;
}
bool canTransfer(const Session& s) {
    if (!s.changed) return true;
    Backpack player;
    std::scoped_lock lock(saveLock);
    return archive.current(s) && s.payable(player);
}
Payment complete(const Session& s,int code) {
    if (!s.changed) return Payment::none;
    // Called only from the game-thread task after an acknowledged transfer.
    Backpack player;
    std::scoped_lock lock(saveLock);
    const auto result=archive.finish(s,code,player);
    spdlog::info("Road stories={} transfer={} payment={} leads={:X}",s.offers(),code,
        static_cast<int>(result),archive.saved.threads);
    return result;
}
} // namespace rb::travel::stories
