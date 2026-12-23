#include "TripDriver.h"
#include "StoryRuntime.h"
#include "TravelSettings.h"
#include "MapOverlay.h"
#include "TravelPanel.h"
#include "Routes.h"
#include "Vehicles.h"
#include "RideRules.h"
#include <F4SE/F4SE.h>
#include <RE/Fallout.h>
#include <RE/B/BSScriptUtil.h>
#include <nlohmann/json.hpp>
#include <spdlog/spdlog.h>
#include <Windows.h>
#include <algorithm>
#include <atomic>
#include <cmath>
#include <mutex>
#include <utility>

namespace rb::travel {
namespace {
using namespace std::chrono_literals;
constexpr auto script="RoadsBetweenJourney";
std::atomic<bool> bound{};
std::atomic<int> active{};
// The VM can resume MoveTo while the destination is still obscured by FaderMenu.
// Only the main-thread task samples the live UI stack. Never read it in Papyrus.
std::atomic<int> playable{};
// Fusion Vehicles resumes a driver only after the engine's fast travel
// package events. Position alone is ambiguous on very short journeys.
struct TravelObserver final:RE::BSTEventSink<RE::PositionPlayerEvent> {
    std::atomic<int> pending{},moving{},arrived{},seconds{};
    RE::PlayerCharacter* watched{};
    void reset() {pending=0;moving=0;arrived=0;}
    void arm(RE::PlayerCharacter* p,int ticket) {
        if (watched!=p) {
            static_cast<RE::BSTEventSource<RE::PositionPlayerEvent>&>(*p).RegisterSink(this);
            watched=p;
        }
        reset();
        pending=ticket;
    }
    RE::BSEventNotifyControl ProcessEvent(const RE::PositionPlayerEvent& event,
            RE::BSTEventSource<RE::PositionPlayerEvent>*) override {
        const auto token=pending.load();
        if (token && token==active.load()) {
            if (event.type==RE::PositionPlayerEvent::kPositionPlayerPreUpdatePackages && rb::ride::moving(token)) moving=token;
            if (event.type==RE::PositionPlayerEvent::kFinishPositionPlayer && moving.load()==token && rb::ride::arrived(token)) {
                arrived=token;
                pending=0;
                spdlog::info("Vehicle fast travel finished. Waiting for driver seat.");
            }
        }
        return RE::BSEventNotifyControl::kContinue;
    }
};
TravelObserver observer;
struct Response {int code{};Id quest{};std::vector<int> members;float hit{};};
std::mutex latch;
Response response;
// All contact tickets carry the expected count. Only ground vehicles
// request revised positions on the original path after parking.
struct Meeting {
    int count{};
    std::shared_ptr<const Route> path;
    double distance{};
    std::optional<std::vector<Vec>> spots;
};
Meeting meeting;
void invalidate(bool endProtection=true) {
    std::scoped_lock guard(latch);
    active=0;
    playable=0;
    observer.reset();
    observer.seconds=0;
    rb::ride::clear(endProtection);
    meeting={};
    response={};
}
bool Active(std::monostate,int ticket) {return ticket!=0 && active==ticket;}
bool CanEngage(std::monostate,int ticket) {return Active({},ticket) && playable==ticket;}
// Stage loading in third person and only restore the same driver. Some
// long transfers still report broken transforms in Fusion Vehicles 2.2.0.
bool RideView(std::monostate,int ticket,int ref,bool restore) {
    if (!Active({},ticket)) return false;
    const auto ride=vehicles::current();
    auto* cam=RE::PlayerCamera::GetSingleton();
    if (!cam || !ride.driving() || ride.ref!=Id(ref)) return false;
    constexpr auto first=RE::CameraState::kFirstPerson,third=RE::CameraState::k3rdPerson;
    if (!cam->QCameraEquals(restore?third:first)) return false;
    const auto state=cam->GetState(restore?first:third);
    if (!state) return false;
    cam->SetState(state.get());
    const auto changed=cam->QCameraEquals(restore?first:third);
    spdlog::info("Journey driver camera {} changed={}",restore?"restore":"stage",changed);
    return changed;
}
std::vector<float> ParkedPoints(std::monostate,int ticket,int ref) {
    if (!CanEngage({},ticket)) return {};
    const auto ride=vehicles::current();
    if (!ride.driving() || ride.mode!=Transport::road || ride.ref!=Id(ref) || !vehicles::validLocation(ride)) return {};
    auto* car=RE::TESForm::GetFormByID<RE::TESObjectREFR>(ride.ref);
    auto* p=RE::PlayerCharacter::GetSingleton();
    auto* base=car?car->GetObjectReference():nullptr;
    if (!base || !p || p->IsDead(false) || p->IsInCombat()) return {};
    const auto& bounds=base->boundData;
    const auto dx=std::max(std::abs(int(bounds.boundMin.x)),std::abs(int(bounds.boundMax.x)));
    const auto dy=std::max(std::abs(int(bounds.boundMin.y)),std::abs(int(bounds.boundMax.y)));
    const auto size=car->refScale?car->refScale/100.f:1.f;
    const float clearance=std::max(300.f,std::hypot(float(dx),float(dy))*size+96.f);
    const auto seat=p->GetPosition(),park=car->GetPosition();
    const Vec driver{seat.x,seat.y,seat.z},vehicle{park.x,park.y,park.z};
    std::scoped_lock guard(latch);
    if (!CanEngage({},ticket) || !meeting.path) return {};
    meeting.spots=meeting.path->roadside(meeting.distance,driver,vehicle,clearance,meeting.count);
    if (!meeting.spots) {
        spdlog::warn("Journey parking: no room for {} on route, vehicle radius with margin={:.1f}",meeting.count,clearance);
        return {};
    }
    for (const auto point:*meeting.spots)
        spdlog::info("Journey parking: margin radius={:.1f} vehicle gap={:.1f} driver gap={:.1f}",
            clearance,horizontal(point-vehicle),horizontal(point-driver));
    return packPoints(*meeting.spots);
}
bool BeginTimedRide(std::monostate,int ticket,int ref,RE::TESObjectREFR* anchor) {
    if (!Active({},ticket) || !anchor || anchor->IsDeleted()) return false;
    const auto ride=vehicles::current();
    if (ride.ref!=Id(ref) || !vehicles::permits(ride)) return false;
    auto* p=RE::PlayerCharacter::GetSingleton();
    if (!p) return false;
    const auto handle=anchor->GetHandle().get_handle();
    std::scoped_lock guard(latch);
    if (!Active({},ticket) || !rb::ride::arm(ticket,handle,ride.ref,observer.seconds.load())) return false;
    observer.arm(p,ticket);
    spdlog::info("Requesting game fast travel with {} {:08X}",rb::name(ride.mode),ride.ref);
    return true;
}
// One synchronized world/position sample instead of eight separate VM calls
// for every temporary marker and actor. This method stays on the game thread.
bool AtPoint(std::monostate,RE::TESObjectREFR* ref,int worldId,float tx,float ty,float tz) {
    if (!ref) return false;
    auto* cell=ref->GetParentCell();
    if (!cell) cell=ref->GetSaveParentCell();
    auto* world=cell && !cell->IsInterior()?ref->GetWorldSpace():nullptr;
    const auto p=ref->GetPosition();
    const float dx=p.x-tx,dy=p.y-ty;
    const bool good=world && world->GetFormID()==Id(worldId) &&
        dx*dx+dy*dy<65536.f && std::abs(p.z-tz)<240.f;
    if (!good && ref->GetFormID()!=0x14) spdlog::warn(
        "Journey placement {:08X} rejected: cell={:08X} world={:08X} expected={:08X} offset={:.1f}/{:.1f}/{:.1f}",
        ref->GetFormID(),cell?cell->GetFormID():0,world?world->GetFormID():0,Id(worldId),dx,dy,p.z-tz);
    return good;
}
void CompleteRoute(std::monostate,int ticket,int code) {
    std::scoped_lock guard(latch);
    if (Active({},ticket)) {response={code};active=0;}
}
void MetGroup(std::monostate,int ticket,int code,std::vector<int> ids,float damage) {
    std::scoped_lock guard(latch);
    if (!Active({},ticket)) return;
    if ((code!=2 && code!=7) || !validMembers(ids,meeting.count) || (meeting.path && !meeting.spots))
        response={-4};
    else response={code,0,std::move(ids),damage};
    active=0;
}
void Visit(std::monostate,int ticket,int quest) {
    std::scoped_lock guard(latch);
    if (Active({},ticket)) {response={quest?4:5,Id(quest)};active=0;}
}
bool F4SEAPI bind(RE::BSScript::IVirtualMachine* vm) {
    if (!vm) return false;
    // Only the two atomic reads are safe from parallel VM tasklets.
    vm->BindNativeMethod(script,"Active",Active,true,false);
    vm->BindNativeMethod(script,"CanEngage",CanEngage,true,false);
    vm->BindNativeMethod(script,"RideView",RideView,false,false);
    vm->BindNativeMethod(script,"ParkedPoints",ParkedPoints,false,false);
    vm->BindNativeMethod(script,"BeginTimedRide",BeginTimedRide,false,false);
    vm->BindNativeMethod(script,"AtPoint",AtPoint,false,false);
    vm->BindNativeMethod(script,"CompleteRoute",CompleteRoute,false,false);
    vm->BindNativeMethod(script,"MetGroup",MetGroup,false,false);
    vm->BindNativeMethod(script,"Visit",Visit,false,false);
    bound=true;
    spdlog::info("Journey script interface registered");
    return true;
}
} // namespace
Config settings(const std::filesystem::path& data,bool ko) {
    auto c=prefs::config(prefs::read(data,ko));
    std::string error;
    c.language=lang::load(data/L"F4SE/Plugins/RoadsBetweenFO4/Translations",c.language.index,error);
    if (!error.empty()) spdlog::warn("Translation fallback: {}",error);
    return c;
}
namespace {
void notify(const char* text) {
    spdlog::info("Travel HUD {}",text);
    RE::SendHUDMessage::ShowHUDMessage(text,nullptr,false,false);
}
float actorValue(RE::Actor* p,Id id) {
    auto* av=RE::TESForm::GetFormByID<RE::ActorValueInfo>(id);
    const float n=p && av?p->GetActorValue(*av):0;
    return std::isfinite(n)?n:0;
}
Special special() {
    auto* p=RE::PlayerCharacter::GetSingleton();
    Special values{};
    for (Id i=0;i<7;++i) values[i]=int(std::clamp(actorValue(p,0x2c2+i),0.f,100.f));
    return values;
}
// Quest kick-out scripts set both the story variable and a live enemy
// relationship with PlayerFaction. A temporary disguise or expulsion alone
// is insufficient. Check both directions, and give membership or allies veto.
bool storyFlag(Id id,bool missing=false) {
    auto* flag=RE::TESForm::GetFormByID<RE::TESGlobal>(id);
    return flag && !flag->IsDeleted() && std::isfinite(flag->value)?flag->value>=.5f:missing;
}
bool progressed(Id id) {
    auto* quest=RE::TESForm::GetFormByID<RE::TESQuest>(id);
    return quest && !quest->IsDeleted() && quest->currentStage>0;
}
bool safeTemplate(Id form) {
    auto* npc=RE::TESForm::GetFormByID<RE::TESNPC>(form);
    return npc && !npc->IsDeleted() && !npc->IsUnique() && !npc->IsEssential() &&
        !npc->IsProtected() && !npc->IsInvulnerable() && !npc->IsGhost();
}
struct Relation {
    bool valid{},member{},enemy{},ally{};
    bool veto() const {return !valid || member || ally;}
};
Relation relation(RE::PlayerCharacter* player,RE::TESFaction* playerFaction,Id id) {
    auto* faction=id?RE::TESForm::GetFormByID<RE::TESFaction>(id):nullptr;
    if (!faction || faction->IsDeleted()) return {};
    Relation r{true,player->IsInFaction(faction)};
    const auto inspect=[&](RE::TESFaction* from,RE::TESFaction* to) {
        for (auto* entry:from->reactionList) if (entry && entry->form==to) {
            using enum RE::FIGHT_REACTION;
            r.enemy|=entry->fightReaction==kEnemy;
            r.ally|=entry->fightReaction==kAlly || entry->fightReaction==kFriend;
        }
    };
    inspect(playerFaction,faction);
    inspect(faction,playerFaction);
    return r;
}
std::string localLabel(const Group& group) {
    auto* faction=RE::TESForm::GetFormByID<RE::TESFaction>(group.faction);
    auto* leader=RE::TESForm::GetFormByID<RE::TESNPC>(group.pair.leader);
    return localGroupName(faction && !faction->IsDeleted()?faction->GetFullName():nullptr,
        leader && !leader->IsDeleted()?leader->GetFullName():nullptr);
}
Population population(Id world,const Area& area,const Config& cfg,unsigned seed) {
    Population state;
    state.addons=area.addons;
    auto* player=RE::PlayerCharacter::GetSingleton();
    auto* playerFaction=RE::TESForm::GetFormByID<RE::TESFaction>(0x01C21C);
    if (!player || !playerFaction) {state.blocked.fill(true);return state;}
    state.level=std::max(1,int(player->GetLevel()));
    const auto inspect=[&](Id id) {return relation(player,playerFaction,id);};
    if (state.addons.custom(world)) {
        if (!cfg.localGroups) return state;
        std::vector<Resident> eligible;
        for (const auto& actor:area.residents) {
            if (actor.level>state.level || !safeTemplate(actor.base)) continue;
            const auto relation=inspect(actor.faction);
            if (relation.veto() || (actor.needsEnemy && !relation.enemy)) continue;
            if (std::ranges::any_of(actor.memberships,[&](Id f){return f!=actor.faction && inspect(f).veto();})) continue;
            eligible.push_back(actor);
        }
        state.locals=localGroups(eligible,state.level,seed);
        for (auto& group:state.locals) group.label=localLabel(group);
        return state;
    }
    const auto militia=inspect(0x068043);
    state.minutemen=militia.valid && !militia.enemy && (militia.member || storyFlag(0x0B9B82));
    state.brotherhood.encountered=storyFlag(0x0C87F1); // Prydwen arrived
    state.brotherhood.expelled=storyFlag(0x0C9B0C);
    state.brotherhood.destroyed=storyFlag(0x0E37CB,true) || storyFlag(0x223339,true);
    state.railroad.encountered=progressed(0x0459D2) || progressed(0x06FA37) || storyFlag(0x098135);
    state.railroad.expelled=storyFlag(0x0B42DC);
    state.railroad.destroyed=storyFlag(0x0B42DB,true);
    state.railroad.member=storyFlag(0x098134,true);
    state.institute.expelled=storyFlag(0x0C9B0D);
    state.institute.encountered=state.institute.expelled;
    state.institute.destroyed=storyFlag(0x0E37CC,true);
    state.institute.member=storyFlag(0x1E2F27,true) || inspect(0x083B31).veto();
    if (const auto n=state.addons.nuka;state.addons.park(world)) {
        state.gangs.kickedOut=storyFlag(n|0x00CCC1);
        auto* rebel=RE::TESForm::GetFormByID<RE::TESGlobal>(n|0x00D370);
        if (rebel && !rebel->IsDeleted())
            for (int i=1;i<=3;++i) if (rebel->value==float(i)) state.gangs.rebel=i;
    }
    if (const auto r=state.addons.robot;r && world==0x3C) {
        state.robots.attacks=storyFlag(r|0x00087B);
        state.robots.resolved=storyFlag(r|0x004F14,true) || storyFlag(r|0x004462,true);
        state.robots.radiants=storyFlag(r|0x003EEC) || storyFlag(r|0x003EEB);
    }
    const auto evaluate=[&](Scene scene) {
        auto& blocked=state.blocked[static_cast<std::size_t>(scene)];
        const auto r=inspect(affiliation(scene,state.addons));
        if (!r.valid) {blocked=true;return;}
        if (political(scene) || scene==Scene::institute) {
            auto& flags=scene==Scene::brotherhood?state.brotherhood:scene==Scene::railroad?state.railroad:state.institute;
            flags.enemy=r.enemy && !r.ally;
            flags.member|=r.member;
        }
        if (gang(scene)) state.gangs.enemy[int(scene)-int(Scene::disciples)]=r.enemy && !r.veto();
        blocked=threat(scene)?r.veto():r.enemy;
        if (scene==Scene::rustDevils && inspect(affiliation(Scene::raider)).veto()) blocked=true;
        if (const auto pair=roster(scene,world,state);pair)
            blocked=!safeTemplate(pair.leader) || !safeTemplate(pair.partner);
    };
    for (const auto s:enemies) evaluate(s);
    for (const auto s:regional) evaluate(s);
    for (const auto s:civilians) evaluate(s);
    return state;
}
int secondsToday() {
    auto* cal=RE::Calendar::GetSingleton();
    if (!cal || !cal->gameHour || !std::isfinite(cal->gameHour->value)) return 0;
    return int(std::clamp(cal->gameHour->value*3600.f,0.f,86399.f));
}
int gameMinutes() {return secondsToday()/60;}
} // namespace

void rollWrongTurn(Query& q,const std::filesystem::path& data,bool ko) {
    if (!q.ride.onFoot()) return;
    const auto c=prefs::config(prefs::read(data,ko));
    if (!c.enabled || !c.wrongTurns) return;
    const auto intelligence=special()[4];
    if (intelligence<1 || intelligence>3) return;
    std::random_device rng;
    q.turn=wrongTurn(c.wrongTurns,q.ride,intelligence,std::uniform_int_distribution<int>(1,100)(rng));
    if (q.turn) q.turnSeed=rng();
}
bool registerScript() {
    auto* papyrus=F4SE::GetPapyrusInterface();
    return papyrus && papyrus->Register(bind);
}
void Driver::init(bool map) {
    if (map && !installed) installed=panel::install();
    spdlog::info("Journey modal ready={} VM bound={}",installed,bound.load());
}
void Driver::clear() {
    invalidate();
    panel::clear();
    panel::close();
    trip.reset();
    flightSurface.reset();
    flightQuery={};
    flightMap={};
    suspended=false;
    members.clear();quest=0;frames=0;result=0;
    committed={};
    area={};
    checkAt={};
    messageAt={};
    damage=0;
}
bool Driver::busy() const {
    return trip && trip->view.phase>Phase::preview && trip->view.phase<Phase::finished;
}
bool Driver::completed() const {return trip && trip->view.phase>=Phase::finished;}
void Driver::suspend(bool hide) {
    if (!trip || trip->view.phase!=Phase::preview) return;
    suspended=hide;
    if (hide) panel::clear();
    else panel::publish(trip->view);
}
void Driver::plan(const std::filesystem::path& data,bool ko,Id seq,const Query& q,
        const std::vector<Vec>& path,const std::string& label,const std::vector<Site>& sites,Area region,std::optional<Graph> surface,float detour,
        std::shared_ptr<const stories::Library> library) {
    clear();
    if (!installed || !bound || path.size()<2) return;
    auto cfg=settings(data,ko);
    if (!cfg.enabled) return;
    cfg.ride=q.ride;
    if (!stories::ready()) cfg.tales.enabled=false;
    if (cfg.allowPacks()) cfg.tales.library=std::move(library);
    auto route=std::make_shared<Route>(path);
    area=std::move(region);
    if (q.ride.mode==Transport::air) {
        flightSurface=std::move(surface);
        flightQuery=q;
    }
    seed=std::random_device{}();
    auto people=cfg.allowStops()?population(q.world,area,cfg,seed):Population{};
    spdlog::info("Journey #{} mode={} ground encounters={} allow stops={}",
        seq,rb::name(q.ride.mode),cfg.vehicleEncounters,cfg.allowStops());
    spdlog::info("Journey #{} world={:08X} local candidates={} families={} Institute at war={} rebel={} kicked out={} robot attacks={} resolved={} radiants={}",
        seq,q.world,area.residents.size(),people.locals.size(),people.institute.atWar(),people.gangs.rebel,
        people.gangs.kickedOut,people.robots.attacks,people.robots.resolved,people.robots.radiants);
    spdlog::info("Journey #{} player level={} Brotherhood at war={} Railroad at war={} PER threshold={} uncertainty={} friendly share={}",
        seq,people.level,people.brotherhood.atWar(),people.railroad.atWar(),cfg.identifyPer,cfg.uncertainGroups,cfg.friendly);
    const int clock=secondsToday();
    trip=std::make_unique<Journey>(seq,q.world,q.start,std::move(route),label,cfg,clock/60,
        seed,sites,std::move(people));
    trip->view.detourMetres=detour/unitsPerMetre;
    trip->refreshTime(clock/60,clock%60);
    trip->view.blocked=check();
    panel::publish(trip->view);
    spdlog::info("Journey #{} {:.1f}m {} min; speed={} pace={} clock={} encounters={} hostile={} limit={} difficulty={} RE sites={}",
        seq,trip->view.total,trip->view.remaining,cfg.speed,cfg.kph(),cfg.advanceTime,cfg.rate,cfg.hostile,cfg.limit,
        cfg.difficulty,cfg.nativeSites?sites.size():0);
}
Block Driver::check() const {
    auto* player=RE::PlayerCharacter::GetSingleton();
    auto* cell=player?player->GetParentCell():nullptr;
    auto* world=cell && !cell->IsInterior()?player->GetWorldSpace():nullptr;
    if (!world || world->GetFormID()!=trip->world || player->IsDead(false)) return Block::moved;
    const auto ride=trip->view.config.ride;
    if (ride!=vehicles::current()) return Block::changedRide;
    if (player->IsInCombat()) return Block::combat;
    auto p=player->GetPosition();
    if (!(length(Vec{p.x,p.y,p.z}-trip->origin)<384)) return Block::moved;
    if (auto* av=RE::ActorValue::GetSingleton();av && av->carryWeight) {
        const auto cap=player->GetActorValue(*av->carryWeight);
        if (std::isfinite(cap) && cap>=0 && player->GetWeightInContainer()>cap) return Block::weight;
    }
    if (ride.driving() && !rb::ride::ready()) return Block::incompatible;
    if (!ride.onFoot() && !vehicles::permits(ride)) return Block::fastTravel;
    return Block::none;
}
void Driver::cancel() {
    flightMap={};
    trip->cancel();
    panel::publish(trip->view);
    panel::close();
    spdlog::info("Journey #{} cancelled before commit",trip->view.sequence);
}
void Driver::finish(int code) {
    invalidate(code<=0);
    result=code;
    trip->phase(code>0?Phase::finished:Phase::failed);
    panel::clear();
    panel::close();
    overlay::clear();
    const auto& v=trip->view;
    const auto& hud=v.config.language.hud;
    spdlog::info("Journey #{} end code={} minute={} -> {} scene={} group size={} spawned={} hit={:.1f} quest={:08X}",
        v.sequence,code,startedAt,gameMinutes(),name(v.scene),v.groupSize,members.size(),damage,quest);
    for (std::size_t slot=0;slot<members.size();++slot)
        spdlog::info("Journey #{} slot {} base={:08X} ref={:08X}",v.sequence,slot,committed.pair.role(slot),Id(members[slot]));
    const auto payment=stories::complete(trip->journal(),code);
    switch (code) {
        case 1:
            notify(v.stopped?hud.get("hud.stopped","Journey ended here."):hud.get("hud.arrived","You have arrived."));
            break;
        case 2:
            if (civilian(v.scene) && members.size()==1) notify(hud.get("hud.settler_attacked","You attacked. The settler turns hostile."));
            else if (civilian(v.scene)) notify(hud.get("hud.group_attacked","You attacked. The group turns hostile."));
            else if (damage>0) notify(hud.get("hud.leader_hit","First strike landed on the leader."));
            else if (members.size()==1) notify(hud.get("hud.face_lone","You face a lone enemy."));
            else notify(hud.get("hud.face_hostile","You face a hostile group."));
            break;
        case 3:notify(hud.get("hud.nearby_combat","Combat nearby. No extra group added."));break;
        case 4:notify(hud.get("hud.site","Encounter nearby. Look around."));break;
        case 5:notify(hud.get("hud.search_area","You have reached the search area."));break;
        case 6:notify(hud.get("hud.changed","Conditions changed. No extra group added."));break;
        case 7:
            if (v.scene==Scene::merchants) notify(hud.get("hud.trader","You meet a trader with an escort."));
            else if (members.size()==1) notify(hud.get("hud.settler","You meet a settler."));
            else notify(hud.get("hud.settlers","You meet a group of settlers."));
            break;
        case -1:notify(hud.get("hud.blocked","Cannot travel now. Check combat, movement and carry weight."));break;
        case -3:notify(hud.get("hud.arrival_failed","Destination unconfirmed. Check your surroundings."));break;
        case -4:notify(hud.get("hud.staging_failed","Arrived, but could not place the group."));break;
        case -5:notify(hud.get("hud.start_changed","Your starting conditions changed. Pick a new route."));break;
        case -6:notify(hud.get("hud.timed_out","Travel unconfirmed. There will be no automatic retry."));break;
        case -7:notify(hud.get("hud.reboard_failed","Could not confirm your ride at the destination. Check your surroundings."));break;
        case -9:notify(hud.get("hud.funds","Supplies changed. Choose a new route."));break;
        case -8:notify(hud.get("hud.anchor_failed","Could not confirm the destination. You have not moved."));break;
        default:notify(hud.get("hud.missing_script","Travel unavailable. Check the journey script installation."));
    }
    if (code>0 && trip->journal().changed) {
        if (payment==stories::Payment::paid) notify(hud.get("hud.paid","Roadside exchanges settled."));
        else if (payment==stories::Payment::partial)
            notify(hud.get("hud.partial_effect","Some encounter effects were blocked. Check your gear and stats."));
        else if (payment==stories::Payment::conflict)
            notify(hud.get("hud.conflict","Roadside exchange interrupted. Check your inventory."));
        else if (payment!=stories::Payment::none)
            notify(hud.get("hud.unpaid","Inventory changed. No roadside rewards or costs applied."));
    }
}
void Driver::commit() {
    if (check()!=Block::none) {finish(-5);return;}
    if (!stories::canTransfer(trip->journal())) {finish(-9);return;}
    const auto t=trip->transfer();
    const auto& v=trip->view;
    const auto actors=t.actors();
    const auto points=packPoints(t.spots);
    if (v.contact) {
        const auto live=population(t.world,area,v.config,seed);
        if (!available(v.scene,t.world,live,{t.pair,t.faction,t.needsEnemy,{},t.solitary}) ||
            !groupRange(v.scene,live.level,t.solitary).contains(v.groupSize) ||
            int(actors.size())!=v.groupSize || points.size()!=actors.size()*3) {finish(-5);return;}
    }
    trip->phase(Phase::applying);
    committed=t;
    panel::clear();
    overlay::clear();
    deadline=Clock::now()+120s;
    static thread_local std::mt19937 generator(std::random_device{}());
    const auto ticket=std::uniform_int_distribution<int>(1,0x7fffffff)(generator);
    {
        std::scoped_lock lock(latch);
        response={};
        meeting={};
        meeting.count=int(actors.size());
        if (v.contact && v.roadGroup()) {
            meeting.path=trip->route;
            meeting.distance=v.travelled;
        }
        playable=0;
        observer.seconds=t.rideSeconds;
        active=ticket;
    }
    auto* vm=static_cast<RE::BSScript::IVirtualMachine*>(RE::BSScript::Internal::VirtualMachine::GetSingleton());
    spdlog::info("Journey #{} transfer to ({:.1f},{:.1f},{:.1f}) minutes={} rideSeconds={} base={:08X} firstStrike={} site={:08X}",
        trip->view.sequence,t.where.x,t.where.y,t.where.z,t.minutes,t.rideSeconds,t.pair.leader,t.firstStrike,t.site);
    const RE::BSTSmartPointer<RE::BSScript::IStackCallbackFunctor> callback{};
    if (!vm || !vm->DispatchStaticCall(script,"CommitGroupRoute",callback,ticket,int(t.world),t.where.x,t.where.y,
        t.where.z,t.minutes,int(t.site),actors,points,
        int(t.faction),v.hostile(),t.attack,t.firstStrike,t.needsEnemy,int(v.config.ride.ref))) finish(-2);
}

void Driver::tick(bool canControl) {
    if (!trip || suspended) return;
    auto& v=trip->view;
    if (v.phase>=Phase::finished) return;
    const auto now=Clock::now();
    // A mod can pause gameplay with its own quest prompt as our map closes.
    // Let the player answer it. Keep the usual timeout for missing VM replies
    // or stuck loaders and never issue a second transfer.
    if (v.phase==Phase::closing || v.phase==Phase::applying) {
        const auto* ui=RE::UI::GetSingleton();
        if (ui && ui->GetMenuOpen("MessageBoxMenu")) {
            playable=0;
            if (messageAt==Time{}) {
                messageAt=now;
                spdlog::info("Journey #{} waiting for message box",v.sequence);
            }
            return;
        }
        if (messageAt!=Time{}) {
            deadline+=now-messageAt;
            spdlog::info("Journey #{} message box closed after {:.1f}s",v.sequence,
                std::chrono::duration<double>(now-messageAt).count());
            messageAt={};
        }
    }
    if (v.phase==Phase::applying) {
        if (v.contact || v.config.ride.driving()) {
            // A pre-transfer frame at the origin cannot grant permission.
            int permit=0;
            if (canControl) {
                if (auto* player=RE::PlayerCharacter::GetSingleton()) {
                    auto p=player->GetPosition();
                    const auto delta=Vec{p.x,p.y,p.z}-v.position.point;
                    const auto ride=v.config.ride;
                    if (ride.onFoot()) {
                        if (length(delta)<352.f) permit=active.load();
                    } else if (observer.arrived.load()==active.load() && ride==vehicles::current() &&
                            player->GetWorldSpace() && player->GetWorldSpace()->GetFormID()==trip->world &&
                            vehicles::finiteLocation(delta) && vehicles::validLocation(ride) &&
                            horizontal(delta)<1600.f && (ride.mode==Transport::air || std::abs(delta.z)<500.f)) {
                        permit=active.load();
                    }
                }
            }
            if (playable.exchange(permit)!=permit && active.load())
                spdlog::info("Journey #{} encounter view ready={}",v.sequence,permit!=0);
        }
        Response answer;
        {
            std::scoped_lock lock(latch);
            answer=response;
            if (!answer.members.empty() && meeting.spots) committed.spots=*meeting.spots;
        }
        if (answer.code) {
            members=std::move(answer.members);quest=answer.quest;damage=answer.hit;
            finish(answer.code);
        } else if (now>deadline) finish(-6);
        return;
    }
    const auto count=overlay::status().frames;
    const bool painted=frames!=count;
    if (painted) {frames=count;seen=now;}
    if (flightMap.watching) {
        // Freeze only the map animation during a possible M-key close. Do
        // not spend flight time, change the marker or start a second trip.
        last=now;
        using Step=ride::FlightMapRecovery::Step;
        auto step=flightMap.poll(now,painted,panel::opened(),panel::focused());
        if (step==Step::reopen) {
            // FusionUI refuses an ordinary map open while our modal owns
            // focus. Release it, reopen the map, then restore our modal in
            // the same task. Dispatch success alone does not prove a frame.
            auto* bus=F4SE::GetMessagingInterface();
            const bool valid=bus && check()==Block::none && panel::focused() && panel::opened();
            if (valid) panel::close();
            if (!valid || !bus->Dispatch(fusion::openWindow,nullptr,0,fusion::receiver) || !panel::open())
                step=Step::lost;
            else spdlog::info("Journey #{} restoring flight map after map-key stop",v.sequence);
        }
        if (step==Step::lost) {
            cancel();
            notify(v.config.language.hud.get("hud.no_landing",
                "No landing nearby. You are still at the start."));
            return;
        }
        if (step!=Step::live) return;
    }
    if (v.phase==Phase::closing) {
        if (canControl && now-seen>100ms && !panel::opened()) commit();
        else if (now>deadline) finish(-6);
        return;
    }
    const auto command=panel::take(v);
    const auto action=command.event;
    if (v.phase==Phase::preview) {
        if ((painted && now>=checkAt) || action==Input::start) {
            checkAt=now+600ms;
            const int old=v.eta;
            const int clock=secondsToday();
            trip->refreshTime(clock/60,clock%60);
            const auto previous=v.blocked;
            v.blocked=check();
            if (v.eta!=old || v.blocked!=previous) panel::publish(v);
        }
        if (action!=Input::start || now-seen>500ms || v.blocked!=Block::none) return;
        const int clock=secondsToday();
        startedAt=clock/60;
        if (!panel::open()) {
            v.blocked=Block::unavailable;
            panel::publish(v);
            spdlog::warn("Unable to open travel modal");
            return;
        }
        const auto& config=trip->view.config;
        trip->begin(special(),startedAt,clock%60,
            config.tales.enabled && config.allowStops() && config.limit && config.rate?
                stories::departure(config.tales):stories::Session{});
        panel::publish(v);
        last=now;
        deadline=now+1600ms;
        spdlog::info("Journey #{} started; SPECIAL={}/{}/{}/{}/{}/{}/{}",v.sequence,
            v.special[0],v.special[1],v.special[2],v.special[3],v.special[4],v.special[5],v.special[6]);
        return;
    }
    const double dt=std::clamp(std::chrono::duration<double>(now-last).count(),0.,.125);
    last=now;
    // Loss of the map is not consent to move the player. A real stop
    // requires a command tied to a recently painted frame of this trip.
    if (now-seen>1800ms || (now>deadline && !panel::opened())) {
        spdlog::info("Journey #{} lost map or panel without an explicit stop",v.sequence);
        cancel();
        return;
    }
    const auto before=v.phase;
    if (action==Input::stop) {
        if (now-seen>500ms || !panel::opened() || !(command.metres>0.) ||
            command.metres>v.travelled) {cancel();return;}
        const auto decision=trip->requestStop(command.metres,flightSurface?&*flightSurface:nullptr,flightQuery);
        if (decision==StopDecision::invalid) {cancel();return;}
        if (decision==StopDecision::keepFlying) {
            last=Clock::now();
            if (command.mapKey) flightMap.watch(last);
            panel::publish(v);
            spdlog::info("Journey #{} no landing at {:.2f}/{:.2f} m, continuing flight, map key={}",
                v.sequence,command.metres,v.total,command.mapKey);
            return;
        }
        spdlog::info("Journey #{} stop requested by {} at {:.2f}/{:.2f} m from {}",
            v.sequence,command.mapKey?"map key":"stop control",command.metres,v.total,name(before));
    } else if (action!=Input::none) trip->input(action);
    else if (panel::focused() && now-seen<220ms && !v.paused &&
            (v.phase==Phase::moving || v.phase==Phase::arriving))
        trip->advance(dt,v.special); // game paused, use the departure SPECIAL snapshot
    else return;
    panel::publish(v);
    if (v.phase!=before) {
        spdlog::info("Journey #{} {} @ {:.1f} m, left={} scene={} site={:08X} option={} roll={} battle={}",
            v.sequence,name(v.phase),v.travelled,v.remaining,v.shownScene(),v.site,v.selected+1,v.lastRoll,
            v.shownBattle());
    }
    if (v.phase==Phase::closing) {
        panel::close();
        deadline=now+45s;
        seen=now;
    }
}
void Driver::describe(nlohmann::json& out) const {
    using json=nlohmann::json;
    json j{{"enabled",installed && bound.load()},{"focused",panel::focused()},{"open",panel::opened()},{"panelId",panel::id()},
        {"phase",trip?name(trip->view.phase):"idle"},{"clock",gameMinutes()}};
    if (auto* cal=RE::Calendar::GetSingleton();cal && cal->gameDaysPassed && cal->gameDay && cal->gameHour) {
        j["days"]=cal->gameDaysPassed->value;
        j["day"]=cal->gameDay->value;
        j["hour"]=cal->gameHour->value;
    }
    auto* p=RE::PlayerCharacter::GetSingleton();
    if (auto* camera=RE::PlayerCamera::GetSingleton();camera && camera->currentState)
        j["view"]=camera->QCameraEquals(RE::CameraState::kFirstPerson)?"first":
            camera->QCameraEquals(RE::CameraState::k3rdPerson)?"third":"other";
    if (p && p->GetParentCell()) {
        j["combat"]=p->IsInCombat();
        j["health"]=actorValue(p,0x2d4);
        j["level"]=p->GetLevel();
    }
    const auto guard=rb::ride::status();
    j["protectedVehicle"]=guard.vehicle;
    j["blockedVehicleDamageEvents"]=guard.blocked;
    if (trip) {
        const auto& v=trip->view;
        const auto& c=v.config;
        const auto spawned=members.empty()?Id{}:Id(members.front());
        j.update(json{{"sequence",v.sequence},{"blocked",int(v.blocked)},{"travelled",v.travelled},{"total",v.total},{"left",v.total-v.travelled},
            {"transport",rb::name(c.ride.mode)},{"vehicle",c.ride.ref},{"allowStops",c.allowStops()},
            {"mapSeconds",v.mapSeconds},{"rideGuard",rb::ride::ready()},{"speedKph",v.config.kph()},{"rideSecondsLeft",v.rideSecondsLeft},{"rideSecondsElapsed",v.rideSecondsElapsed},
            {"eta",v.eta},{"elapsed",v.elapsed},{"remaining",v.remaining},{"scene",v.shownScene()},{"groupSize",v.shownSize()},{"site",v.site},
            {"siteBase",v.base},{"paused",v.paused},{"stopped",v.stopped},
            {"landingNotice",v.landingNotice>0.},{"flightMapRecovery",flightMap.watching},{"special",v.special},{"roll",v.lastRoll},{"won",v.won},
            {"selected",v.selected},{"contact",v.contact},{"battle",v.shownBattle()},{"spotted",v.spotted()},{"lost",v.lost()},{"firstStrike",v.firstStrike},{"bonus",v.bonus},
            {"delay",v.delay},{"stops",v.stops},{"code",result},{"spawned",spawned},{"quest",quest},{"damage",damage},
            {"at",{v.position.point.x,v.position.point.y,v.position.point.z}},
            {"settings",{{"speed",c.speed},{"pace",c.pace},{"hostile",c.hostile},{"chance",c.rate},
                {"friendly",c.friendly},{"identifyPer",c.identifyPer},{"uncertainGroups",c.uncertainGroups},
                {"customStories",c.tales.custom},{"customStoryChance",c.tales.customChance},{"stories",c.tales.enabled},{"storyPriority",c.tales.priority},{"storyCooldown",c.tales.cooldown},
                {"storyChains",c.tales.follow},{"storyCombat",c.tales.combat},{"storyWeights",c.tales.weight},
                {"limit",c.limit},{"difficulty",c.difficulty},{"passTime",c.advanceTime},{"vanilla",c.nativeSites},
                {"localGroups",c.localGroups},{"vehicleEncounters",c.vehicleEncounters},
                {"follow",c.follow},{"metric",c.metric},{"language",c.language.index},
                {"roadKph",c.roadPace},{"airKph",c.airPace},{"korean",c.korean},{"koreanHud",c.koreanHud}}},
            {"displayLeft",distanceText(v.total-v.travelled,c.metric,c.language.map)}});
        j["detourMetres"]=v.detourMetres;
        j["settings"]["wrongTurns"]=c.wrongTurns;
        j["storyID"]=v.story;
        j["storyPace"]=v.pacePercent;
        j["storyCount"]=trip->journal().offers();
        j["storyNet"]=trip->journal().deal.delta;
        if (v.scene==Scene::local && v.identified()) j["localName"]=v.localName;
        if (v.phase==Phase::choice || v.phase==Phase::result) for(int i=0;i<v.count();++i) {
            const auto& o=v.choices[i];
            j["options"].push_back({{"stat",o.stat},{"chance",o.chance},{"minutes",o.minutes},{"available",o.available}});
        }
        for (std::size_t slot=0;slot<members.size();++slot) {
            const Id id=Id(members[slot]);
            if (auto* member=RE::TESForm::GetFormByID<RE::Actor>(id)) {
                auto xyz=member->GetPosition();
                auto* npc=member->GetNPC();
                const auto initial=committed.spots[slot];
                j["members"].push_back({{"id",id},{"base",npc?npc->GetFormID():0},{"level",member->GetLevel()},
                    {"template",committed.pair.role(slot)},
                    {"spawnAt",{initial.x,initial.y,initial.z}},
                    {"combat",member->IsInCombat()},{"health",actorValue(member,0x2d4)},
                    {"position",{xyz.x,xyz.y,xyz.z}}});
            }
        }
        if (spawned) if (auto* foe=RE::TESForm::GetFormByID<RE::Actor>(spawned)) {
            j["foeHealth"]=actorValue(foe,0x2d4);
            j["foeCombat"]=foe->IsInCombat();
            auto xyz=foe->GetPosition();
            j["foePosition"]={xyz.x,xyz.y,xyz.z};
        }
    }
    out["travel"]=std::move(j);
}
} // namespace rb::travel
