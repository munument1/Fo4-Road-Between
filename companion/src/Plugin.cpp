#include "Bridge.h"
#include "RuntimeSupport.h"
#include <RE/Fallout.h>
#include <spdlog/spdlog.h>
#include <Windows.h>
#include <algorithm>
#include <span>
#include <vector>

namespace {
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
// One of these NPCs, by reference or NPC record ID, or anybody if none are given.
std::optional<bool> accompanied(std::span<const std::uint32_t> who) {
    const auto* player=RE::PlayerCharacter::GetSingleton();
    const auto* lists=RE::ProcessLists::GetSingleton();
    if (!lists || !player || player->IsDead(false)) return {};
    std::vector<std::uint32_t> party;
    // Someone who fell behind can be in a lower list and still arrives with the player.
    for (const auto* list:{&lists->highActorHandles,&lists->middleHighActorHandles,
                           &lists->middleLowActorHandles,&lists->lowActorHandles})
        for (const auto& handle:*list) {
            const auto actor=handle.get();
            if (!actor || actor.get()==player || actor->IsDeleted() || actor->IsDisabled() ||
                actor->IsDead(false) || !follows(*actor,*player)) continue;
            const auto* npc=actor->GetObjectReference();
            party.insert(party.end(),{actor->GetFormID(),npc?npc->GetFormID():0});
        }
    // Every story with the condition asks. Log only when the answer changes.
    static std::vector<std::uint32_t> last;
    if (party!=last) {
        for (std::size_t i=0;i<party.size();i+=2) spdlog::info("{:08X} is following, NPC {:08X}",party[i],party[i+1]);
        if (party.empty()) spdlog::info("Nobody is following");
        last=party;
    }
    return who.empty()?!party.empty():std::ranges::any_of(who,[&](auto id) {return std::ranges::contains(party,id);});
}
void F4SEAPI message(F4SE::MessagingInterface::Message* msg) {
    // Every plugin is loaded by now, and no scenario has been read yet.
    if (!msg || msg->type!=F4SE::MessagingInterface::kPostLoad) return;
    if (const auto* reason=rbf::companion::install(GetModuleHandleW(L"RoadsBetweenFramework.dll"),accompanied))
        spdlog::error("Companion condition is off: {}. Packs that use it will be skipped.",reason);
    else spdlog::info("Companion condition is ready");
}
}

F4SE_PLUGIN_LOAD(const F4SE::LoadInterface* f4se) {
    if (!rb::support::accepts(f4se)) return false;
    F4SE::InitInfo info{};
    info.hook=false;
    F4SE::Init(f4se,info);
    auto* messages=F4SE::GetMessagingInterface();
    if (messages && messages->RegisterListener(message)) return true;
    spdlog::error("F4SE messaging is unavailable");
    return false;
}
