#include "FusionCompatibility.h"
#include "RideSession.h"
#include <F4SE/F4SE.h>
#include <RE/Fallout.h>
#include <REL/ASM.h>
#include <REL/Utility.h>
#include <spdlog/spdlog.h>
#include "Vehicles.h"
#include <Windows.h>
#include <algorithm>
#include <array>
#include <atomic>
#include <bit>
#include <cstring>
#include <mutex>
#include <span>
#include <utility>

namespace rb::ride {
namespace {
using Player=RE::PlayerCharacter;
using Marker=RE::TESObjectREFR;
using Target=RE::PLAYER_TARGET_LOC;
static_assert(offsetof(Target,fastTravelMarker)==0x4c && offsetof(Target,fastTravelDist)==0x50);
using TravelFn=void(*)(Player*,Marker*,Target*);
using WalkFn=float(*)(RE::Actor*);
using DamageFn=void(*)(RE::BGSDestructibleObjectForm*,Marker*,float,bool);
TravelFn travel{};
WalkFn walk{};
DamageFn damageObject{};
Session session;
std::atomic<bool> installed{};

bool settings(float& mult,float& scale) {
    auto* cal=RE::Calendar::GetSingleton();
    auto* collection=RE::GameSettingCollection::GetSingleton();
    const auto* setting=collection?collection->GetSetting("fFastTravelSpeedMult"):nullptr;
    if (!cal || !cal->timeScale || !setting) return false;
    mult=setting->GetFloat();
    scale=cal->timeScale->value;
    return std::isfinite(mult) && mult>0 && std::isfinite(scale) && scale>=0;
}

// The handle in the engine's local copy is the queued marker even if an
// interior/door search changes the reference passed as the second argument.
void onTravel(Player* player,Marker* marker,Target* target) {
    const bool valid=player && target && marker && installed.load() && player==Player::GetSingleton();
    Timing scope(session,static_cast<RE::Actor*>(player),valid?target->fastTravelMarker.get_handle():0,
        valid?&target->fastTravelDist:nullptr);
    travel(player,marker,target);
}

float onWalk(RE::Actor* actor) {
    const float speed=walk(actor);
    if (!Timing::matches(actor)) return speed;
    float mult{},scale{};
    if (!settings(mult,scale)) return speed;
    // Use the exact speed that the engine just sampled as the seat unloaded.
    if (const auto seconds=Timing::apply(actor,speed,mult,scale))
        spdlog::info("Ride clock {} game s, walk={:.3f} mult={:.3f} scale={:.3f}",*seconds,speed,mult,scale);
    return speed;
}

// The last exit of each resistance path calls the destructible-object routine.
// Forward to its existing entry (including Fusion Vehicles' own hook) except
// for this one vehicle during handoff. Damage can run off the main thread.
void onDamage(RE::BGSDestructibleObjectForm* form,Marker* ref,float amount,bool selfDamage) {
    const auto id=session.watched();
    if (id && ref && ref->GetFormID()==id && session.suppress(id,amount,Clock::now())) return;
    damageObject(form,ref,amount,selfDamage);
}

template<std::size_t N> bool signature(std::uintptr_t p,const char (&expected)[N]) {
    return std::memcmp(reinterpret_cast<const void*>(p),expected,N-1)==0;
}
struct Call {
    std::uintptr_t site{},original{},destination{};
    bool tail{};
    bool pointsTo(std::uintptr_t fn) const {
        return site && (tail?signature(site,"\xe9"):signature(site,"\xe8")) &&
            REL::ASM::CALL5::TARGET(site)==fn;
    }
    bool nearEnough(std::uintptr_t address) const {
        return std::in_range<std::int32_t>(std::int64_t(address)-std::int64_t(site+5));
    }
    bool prepare() {
        if (!pointsTo(original)) return false;
        if (nearEnough(destination)) return true;
        const auto* pool=F4SE::GetTrampolineInterface();
        const REL::ASM::JMP14 jump{destination};
        auto* place=pool?pool->AllocateFromBranchPool(sizeof(jump)):nullptr;
        if (!place || !nearEnough(reinterpret_cast<std::uintptr_t>(place))) return false;
        std::memcpy(place,&jump,sizeof(jump));
        FlushInstructionCache(GetCurrentProcess(),place,sizeof(jump));
        destination=reinterpret_cast<std::uintptr_t>(place);
        return true;
    }
    bool redirect(std::uintptr_t from,std::uintptr_t to) const {
        if (!pointsTo(from)) return false;
        const auto ok=tail?REL::WriteSafeData(site,REL::ASM::JMP5{site,to}):
            REL::WriteSafeData(site,REL::ASM::CALL5{site,to});
        FlushInstructionCache(GetCurrentProcess(),reinterpret_cast<void*>(site),5);
        return ok && pointsTo(to);
    }
};
std::array<Call,4> calls{};
std::size_t callCount=calls.size();
std::span<Call> activeCalls() {return {calls.data(),callCount};}

using Address=std::uintptr_t;
// Both OG resistance paths converge *before* applying damage. Verify the
// two callers, then protect their one common exit. AE has two separate exits.
// Keep these checks before any redirect, including hooks installed by other mods.
bool ogCalls() {
    const Address position=REL::ID{146861}.address(),positionEnd=REL::ID{1175158}.address();
    const Address fast=REL::ID{746423}.address(),fastEnd=REL::ID{1469293}.address();
    const Address speed=REL::ID{108143}.address(),damage=REL::ID{210663}.address();
    const Address before=REL::ID{128176}.address(),resist=REL::ID{774939}.address();
    const Address after=REL::ID{173003}.address();
    const Address reference=REL::ID{771685}.address(),adjust=REL::ID{239507}.address();
    if (positionEnd-position!=0x1172 || fastEnd-fast!=0x846 ||
        resist-before!=0x26 || after-resist!=0xb4) return false;
    const Address transfer=position+0xac5,velocity=fast+0x179,common=resist+0xaf;
    const bool passes=Call{reference+0x3e,adjust,0,true}.pointsTo(adjust) &&
        Call{adjust+0x60,resist,0}.pointsTo(resist) && Call{before+0x13,resist,0,true}.pointsTo(resist);
    bool distanceRead=false,divide=false;
    // An OG speed sample must precede the fastTravelDist read and the
    // duration calculation. Do not patch the entry of either engine method.
    for (auto p=velocity+5;p<velocity+0x80;++p) {
        const auto* ins=reinterpret_cast<const unsigned char*>(p);
        const auto rex=ins[1]>=0x40 && ins[1]<=0x4f?1U:0U;
        if (ins[0]!=0xf3 || ins[1+rex]!=0x0f) continue;
        if (ins[2+rex]==0x10 && (ins[3+rex]&0xc0)==0x40 && ins[4+rex]==0x50) distanceRead=true;
        if (distanceRead && ins[2+rex]==0x5e) divide=true;
    }
    calls={Call{transfer,fast,std::bit_cast<Address>(&onTravel)},
        Call{velocity,speed,std::bit_cast<Address>(&onWalk)},
        Call{common,damage,std::bit_cast<Address>(&onDamage),true}};
    callCount=3;
    const bool targets=std::ranges::all_of(activeCalls(),[](const Call& c){return c.pointsTo(c.original);});
    spdlog::info("OG ride check | transfer and speed targets={} distance={} divide={} shared damage path={}",
        targets,distanceRead,divide,passes);
    return targets && passes && distanceRead && divide;
}
bool aeCalls() {
    callCount=calls.size();
    const auto position=REL::ID{2232905}.address(),fast=REL::ID{2232917}.address();
    const auto speed=REL::ID{2230019}.address();
    const auto resistance=REL::ID{2192676}.address(),damage=REL::ID{2192675}.address();
    // 1.11.240 uses fixed, independently checked call boundaries.
    if (!signature(position+0x9fd-8,"\x4c\x8d\x44\x24\x50\x48\x8b\xd3") ||
        !signature(fast+0x1fd+5,"\x0f\x2f\xc7\x0f\x28\xc8\x77\x08") ||
        !signature(fast+0x21d,"\xf3\x0f\x10\x73\x50") ||
        !signature(fast+0x229,"\xf3\x0f\x59\xc1\xf3\x0f\x5e\xf0") ||
        !signature(resistance - 0xe - 15,"\x44\x0f\xb6\x4c\x24\x28\x0f\x28\xd3\x49\x8b\xd3\x49\x8b\xca") ||
        !signature(resistance+0x97-16,"\x44\x0f\xb6\x4c\x24\x30\x0f\x28\xd3\x48\x8b\xd3\x49\x8b\xcb\x5b")) return false;
    calls={Call{position+0x9fd,fast,std::bit_cast<std::uintptr_t>(&onTravel)},
        Call{fast+0x1fd,speed,std::bit_cast<std::uintptr_t>(&onWalk)},
        Call{resistance-0xe,damage,std::bit_cast<std::uintptr_t>(&onDamage),true},
        Call{resistance+0x97,damage,std::bit_cast<std::uintptr_t>(&onDamage),true}};
    return true;
}
} // namespace

bool install() {
    if (installed.load()) return ready();
    const auto mod=GetModuleHandleW(L"B21_Vehicles.dll");
    if (!mod) return false;
    const auto* version=reinterpret_cast<const unsigned*>(GetProcAddress(mod,"F4SEPlugin_Version"));
    if (!version || !compat::vehicles(version[0],version[1])) return false;
    const auto game=F4SE::GetRuntimeVersion();
    if (game==F4SE::RUNTIME_1_10_163) {
        if (!ogCalls()) return false;
    } else if (game!=F4SE::RUNTIME_1_11_240 || !aeCalls()) return false;
    for (auto& c:activeCalls()) if (!c.prepare()) return false;
    travel=std::bit_cast<TravelFn>(calls[0].original);
    walk=std::bit_cast<WalkFn>(calls[1].original);
    damageObject=std::bit_cast<DamageFn>(calls[2].original);
    for (const auto& c:activeCalls()) {
        if (!c.redirect(c.original,c.destination)) {
            for (const auto& undo:activeCalls()) {
                if (undo.pointsTo(undo.destination)) undo.redirect(undo.destination,undo.original);
                if (undo.site==c.site) break;
            }
            return false;
        }
    }
    installed=true;
    return true;
}
bool ready() {
    return installed.load() && std::ranges::all_of(activeCalls(),[](const Call& c){return c.pointsTo(c.destination);});
}
bool arm(int ticket,Id handle,Id vehicle,int rideSeconds) {
    float mult{},scale{};
    return ready() && settings(mult,scale) && clockDistance(rideSeconds,1.f,mult,scale) &&
        session.arm(ticket,handle,vehicle,rideSeconds);
}
bool moving(int ticket) {return session.moving(ticket);}
bool arrived(int ticket) {return session.arrived(ticket,Clock::now());}
Status status() {return session.status(Clock::now());}
void tick() {
    const auto id=session.watched();
    if (!id) return;
    const auto seat=vehicles::current();
    const auto change=session.update(id,seat,Clock::now());
    if (change==Session::Change::ended)
        spdlog::info("Arrival guard ended for {:08X}, blocked {} damage events",id,status().blocked);
    else if (change==Session::Change::boarded)
        spdlog::info("Arrival guard: {:08X} reboarded, protected for 3 seconds",id);
}
void clear(bool endProtection) {session.clear(endProtection);}
} // namespace rb::ride
