#include "Nav.h"
#include "Routes.h"
#include "MapOverlay.h"
#include "TripDriver.h"
#include "StoryRuntime.h"
#include "ScenarioPacks.h"
#include "TravelSettings.h"
#include "Vehicles.h"
#include "RideRules.h"
#include "RuntimeSupport.h"
#include "QueuedFrame.h"
#include <F4SE/F4SE.h>
#include <RE/Fallout.h>
#include <spdlog/spdlog.h>
#include <nlohmann/json.hpp>
#include <Windows.h>
#include <ShlObj.h>
#include <algorithm>
#include <atomic>
#include <bit>
#include <chrono>
#include <cmath>
#include <filesystem>
#include <format>
#include <fstream>
#include <mutex>
#include <optional>
#include <thread>

namespace {
namespace fs=std::filesystem;
namespace fusion=rb::fusion;
using rb::Id;
using Clock=std::chrono::steady_clock;
using Messaging=F4SE::MessagingInterface;

struct Settings {
    fusion::Options display;
    int vk=VK_F8;
    bool autoOpen=true, exportPath=false, dashed=true;
    float roadBias=3.8f, maxSnap=1024;
    fs::path data, logs;
    void load() {
        std::wstring bin(32768,L'\0');
        auto n=GetModuleFileNameW(nullptr,bin.data(),static_cast<DWORD>(bin.size()));
        if (!n || n>=bin.size()) throw std::runtime_error("game directory unavailable");
        bin.resize(n);
        data=fs::path(bin).parent_path() / L"Data";
        PWSTR path{};
        if (SUCCEEDED(SHGetKnownFolderPath(FOLDERID_Documents,0,nullptr,&path))) {
            logs=fs::path(path)/L"My Games"/F4SE::GetSaveFolderName()/L"F4SE";
            CoTaskMemFree(path);
        }
        auto ini=data/L"F4SE"/L"Plugins"/L"RoadsBetweenFO4.ini";
        auto value=[&](const wchar_t* key,int fallback,int lo,int hi) {
            const auto v=static_cast<int>(GetPrivateProfileIntW(L"Routes",key,fallback,ini.c_str()));
            return std::clamp(v,lo,hi);
        };
        vk=value(L"VirtualKey",VK_F8,0,254);
        autoOpen=value(L"AutoOpenMap",1,0,1)!=0;
        exportPath=value(L"ExportPath",0,0,1)!=0;
        dashed=value(L"Dashed",1,0,1)!=0;
        display.korean=value(L"Korean",0,0,1)!=0;
        display.maxArrows=value(L"MaxArrows",24,1,32);
        display.minLeg=static_cast<float>(value(L"MinLeg",11500,500,40000));
        display.tolerance=static_cast<float>(value(L"Tolerance",2500,100,15000));
        maxSnap=static_cast<float>(value(L"MaxSnap",1024,32,4096));
        roadBias=value(L"OffRoadPercent",380,100,1500)*.01f;
    }
};

Id prefix(const RE::TESFile* f) {
    if (!f || !f->IsActive()) return 0xffffffff;
    if (f->IsLight() || f->GetCompileIndex()==0xfe) {
        if (f->GetSmallFileCompileIndex()>0xfff) return 0xffffffff;
        return 0xfe000000 | (Id(f->GetSmallFileCompileIndex())<<12);
    }
    return Id(f->GetCompileIndex())<<24;
}
fs::path fileName(std::string_view s) {
    // Engine file names can be UTF-8 or from the system ANSI code page.
    if (s.empty() || s.size()>255 || s.find_first_of("/\\:")!=std::string_view::npos || s==".." || s==".")
        throw std::runtime_error("invalid plugin file name");
    std::wstring wide(s.size(),L'\0');
    auto convert=[&](UINT cp,DWORD flags) {
        return MultiByteToWideChar(cp,flags,s.data(),static_cast<int>(s.size()),wide.data(),static_cast<int>(wide.size()));
    };
    auto count=convert(CP_UTF8,MB_ERR_INVALID_CHARS);
    if (count==0) count=convert(CP_ACP,0);
    if (count==0) throw std::runtime_error("invalid filename encoding");
    wide.resize(count);
    return fs::path(wide);
}
std::vector<rb::File> snapshot(const fs::path& data) {
    auto* handler=RE::TESDataHandler::GetSingleton();
    if (!handler) throw std::runtime_error("TESDataHandler missing");
    std::vector<rb::File> plugins;
    // The two compiled arrays split ESLs from full plugins. The master file list preserves their interleaving.
    for (const auto* f:handler->files) {
        Id index=prefix(f);
        if (index==0xffffffff) continue;
        rb::File file{data/fileName(f->GetFilename()),index,{}};
        if (f->masterPtrs && f->masterCount<255)
            for (Id i=0;i<f->masterCount;++i) file.masters.push_back(prefix(f->masterPtrs[i]));
        plugins.push_back(std::move(file));
    }
    if (plugins.empty() || plugins.front().prefix!=0) throw std::runtime_error("empty or unexpected load order");
    return plugins;
}
struct Position { Id world; rb::Vec pos; };
std::vector<rb::overlay::Layer> mapLayers(Id worldId) {
    // Snapshot map parent transforms while game objects are available on the game task.
    std::vector<rb::overlay::Layer> layers;
    rb::dashes::Transform transform;
    auto* world=RE::TESForm::GetFormByID<RE::TESWorldSpace>(worldId);
    for (int i=0;world && i<16;++i) {
        if (!world->editorID.empty()) {
            const auto* editor=world->editorID.c_str();
            if (std::any_of(layers.begin(),layers.end(),[&](const auto& layer){
                    return rb::dashes::matches(layer.editor,editor);})) break;
            layers.push_back({editor,transform});
        }
        auto* parent=world->GetParentWorld(RE::TESWorldSpace::PARENT_USE_FLAG::kMap);
        if (!parent || parent==world) break;
        const auto& offset=world->worldMapOffsetData;
        if (!transform.parent(offset.mapScale,offset.mapOffsetX,offset.mapOffsetY,
                (world->minimumCoords.x+world->maximumCoords.x)*.5,
                (world->minimumCoords.y+world->maximumCoords.y)*.5)) break;
        world=parent;
    }
    return layers;
}
std::optional<Position> current() {
    auto* player=RE::PlayerCharacter::GetSingleton();
    auto* cell=player?player->GetParentCell():nullptr;
    if (!cell || cell->IsInterior()) return {};
    auto* world=player->GetWorldSpace();
    if (!world) return {};
    const auto pos=player->GetPosition();
    return Position{world->GetFormID(),{pos.x,pos.y,pos.z}};
}
bool inputAllowed() {
    const auto* ui=RE::UI::GetSingleton();
    const auto* controls=RE::ControlMap::GetSingleton();
    if (!ui || ui->GameIsPaused() || !controls || controls->byTextEntryCount>0) return false;
    for (const auto& menu:ui->menuStack) {
        if (!menu) continue;
        if (menu->menuFlags.any(RE::UI_MENU_FLAGS::kPausesGame,RE::UI_MENU_FLAGS::kModal,
            RE::UI_MENU_FLAGS::kInventoryItemMenu,RE::UI_MENU_FLAGS::kUsesCursor)) return false;
        auto name=std::string_view(menu->menuName.c_str());
        if (name=="LoadingMenu" || name=="FaderMenu" || name=="MainMenu" || name=="Console" || name=="PipboyMenu") return false;
    }
    return true;
}
bool foreground() {
    DWORD proc{};
    const auto focus=GetForegroundWindow();
    return focus && GetWindowThreadProcessId(focus,&proc) && proc==GetCurrentProcessId();
}
void show(const char* text) {
    spdlog::info("HUD {}",text);
    RE::SendHUDMessage::ShowHUDMessage(text,nullptr,false,false);
}
bool dispatch(fusion::Message& m) {
    return F4SE::GetMessagingInterface()->Dispatch(fusion::type,&m,sizeof(m),fusion::receiver);
}
void onReply(const char* reply);

// Use Fusion Framework's public, queued MenuControls registration. Never modify the engine's
// handlers array from the loader thread. The input sink just schedules a command for the game task.
struct GameKeys final : RE::BSInputEventUser {
    std::atomic<int> action{0};
    int vk{};
    std::atomic<unsigned> modifiers{};
    std::atomic<bool> installed{false};
    bool ShouldHandleEvent(const RE::InputEvent* ev) override {
        return ev && ev->eventType==RE::INPUT_EVENT_TYPE::kButton && ev->device==RE::INPUT_DEVICE::kKeyboard;
    }
    void OnButtonEvent(const RE::ButtonEvent* ev) override {
        if (!ev) return;
        const int key=static_cast<int>(ev->idCode);
        unsigned bit=0;
        switch (key) {
            case VK_LSHIFT: case VK_SHIFT: bit=1; break;
            case VK_RSHIFT: bit=2; break;
            case VK_LCONTROL: case VK_CONTROL: bit=4; break;
            case VK_RCONTROL: bit=8; break;
            case VK_LMENU: case VK_MENU: bit=16; break;
            case VK_RMENU: bit=32; break;
        }
        if (bit) {
            if (ev->QPressed()) modifiers|=bit;
            else modifiers&=~bit;
        }
        const unsigned mods=modifiers.load();
        if (key==vk && ev->QJustPressed() && !(mods&60)) action.store((mods&3)?2:1);
    }
    void install(int button) {
        if (installed || !button) return;
        vk=button;
        using RegisterFn=void(*)(RE::BSInputEventUser*);
        auto lib=GetModuleHandleW(L"FusionFramework.dll");
        if (!lib) return;
        auto proc=GetProcAddress(lib,"?RegisterFront@input@fusionframework@@YAXPEAVBSInputEventUser@RE@@@Z");
        if (!proc) return;
        std::bit_cast<RegisterFn>(proc)(this);
        installed=true;
    }
};
struct Complete {
    Id sequence{};
    rb::Query query;
    rb::Result result;
    std::string label;
    std::vector<rb::Vec> arrows;
    std::vector<rb::overlay::Layer> layers;
    std::vector<rb::Site> sites;
    rb::Area area;
    std::optional<rb::Graph> flightSurface;
    fs::path scenarioPath;
    std::shared_ptr<const rb::travel::stories::Library> library;
    bool partial=false;
    bool fromPicker=false;
};


// Only immutable plugin metadata crosses into a worker. Map requests, callbacks and all engine objects
// stay on F4SE's game task. A generation change invalidates any result queued before a load/clear.
class Runtime {
    // F4SE jobs can run on different engine threads on successive frames. Serialize game-facing
    // state only. Fusion calls can synchronously re-enter the same plugin through a callback.
    std::recursive_mutex controls;
    std::mutex worker,box;
    std::optional<Complete> inbox;
    std::atomic<bool> pending{false}, indexed{false}, loading{false}, reset{false};
    std::atomic<Id> serial{1000}, generation{0};
    std::unique_ptr<rb::Catalog> catalog;
    rb::travel::stories::Prefixes pluginPrefixes;
    std::optional<rb::Graph> graph;
    fusion::Bridge bridge{dispatch};
    GameKeys keys;
    rb::travel::Driver journey;
    Id running{};
    Clock::time_point progressAt{};
    std::string state{"idle"};
    Id picking{};
    bool down=false;
    Settings cfg;
    rb::lang::Text language() const {return rb::travel::settings(cfg.data,cfg.display.korean).language.hud;}
    bool dashed=false;
    struct Reopen { Id sequence,world; Clock::time_point expires; };
    std::optional<Reopen> reopen;
    void openMap() {
        const bool ok=F4SE::GetMessagingInterface()->Dispatch(fusion::openWindow,nullptr,0,fusion::receiver);
        spdlog::info("Fusion Map open request delivered={}",ok);
    }
    void finishPicker() {
        if (!reopen) return;
        if (reopen->sequence!=serial.load() || keys.action.load() || Clock::now()>=reopen->expires) {
            reopen.reset();
            return;
        }
        if (!inputAllowed()) return;
        const auto world=reopen->world;
        reopen.reset();
        if (auto pos=current(); pos && pos->world==world) openMap();
    }
    bool clearPreview() {
        reopen.reset();
        journey.clear();
        rb::overlay::clear();
        return bridge.clear();
    }
    void exportRoute(const Complete& job) const {
        if (!cfg.exportPath || cfg.logs.empty() || !job.result) return;
        std::ofstream out(cfg.logs/"RoadsBetweenFO4-route.csv",std::ios::binary|std::ios::trunc);
        if (!out) { spdlog::warn("Cannot export route"); return; }
        out<<"world,sequence,x,y,z\n";
        out.precision(9);
        for (auto p:job.result.path)
            out<<job.query.world<<','<<job.sequence<<','<<p.x<<','<<p.y<<','<<p.z<<'\n';
    }
    void work(Complete job) {
        std::scoped_lock lock(worker);
        const auto stop=[&](){return job.sequence!=serial.load();};
        if (stop()) return;
        auto then=Clock::now();
        try {
            if (!catalog || !indexed) throw std::runtime_error("index unavailable");
            if (!catalog->allowsVehicleDestination(job.query))
                throw std::invalid_argument("vehicle exterior only");
            if (!graph || graph->stats.world!=job.query.world) {
                graph.reset();
                graph=catalog->build(job.query.world,stop);
            }
            const auto ms=std::chrono::duration_cast<std::chrono::milliseconds>(Clock::now()-then).count();
            job.partial=catalog->stats.partial || graph->stats.skipped;
            job.result=graph->find(job.query,stop);
            if (job.result.extra>0) spdlog::info("Wrong turn #{} INT={} extra={:.1f}m",job.sequence,
                job.query.turn,job.result.extra/rb::travel::unitsPerMetre);
            if (job.result && !job.layers.empty()) {
                job.sites=catalog->sites(job.query.world);
                job.area=catalog->area(job.query.world);
                // Graph is an immutable shared snapshot. Keep the same world's
                // dry landing surfaces until the flight completes or is reset.
                if (job.query.ride.mode==rb::Transport::air) job.flightSurface=*graph;
                else if (!job.scenarioPath.empty() && !stop()) {
                    try {
                        job.library=rb::travel::stories::loadPacks(job.scenarioPath,pluginPrefixes,
                            [](const std::string& line){spdlog::info("{}",line);},stop);
                    } catch(const std::exception& e) {
                        spdlog::warn("Using built-in stories only: {}",e.what());
                    }
                }
            }
            if (stop()) return;
            if (job.layers.empty()) {
                if (job.query.ride.mode==rb::Transport::air) job.arrows=fusion::simplify(job.result.path,cfg.display);
                else job.arrows=fusion::simplify(job.result.path,cfg.display,&*graph,job.result.pathFaces);
            }
            if (stop()) return;
            exportRoute(job);
            if (job.result && job.layers.empty() && job.arrows.empty())
                job.result.error="cannot fit safe crossing in arrow limit";
            spdlog::info("Route #{} world {:08X} start ({:.0f}, {:.0f}, {:.0f}) end ({:.0f}, {:.0f}, {:.0f}) z={} "
                "build={}ms total={}ms visited={} portals={} length={:.0f} pref={:.0f} snap={:.1f}/{:.1f} error={}",
                job.sequence,job.query.world,job.query.start.x,job.query.start.y,job.query.start.z,
                job.query.end.x,job.query.end.y,job.query.end.z,job.query.knownZ,
                ms,std::chrono::duration_cast<std::chrono::milliseconds>(Clock::now()-then).count(),
                job.result.visited,job.result.path.size(),job.result.distance,job.result.preferred,
                job.result.startGap,job.result.endGap,job.result.error);
        } catch (const std::exception& e) {
            if (stop()) return;
            job.result.error=e.what();
            if (job.result.error=="vehicle exterior only")
                spdlog::info("Declined mounted location #{} in {:08X} at ({:.2f}, {:.2f}, {:.2f})",
                    job.sequence,job.query.world,job.query.end.x,job.query.end.y,job.query.end.z);
            else spdlog::error("Route #{} failed: {}",job.sequence,e.what());
        }
        std::scoped_lock done(box);
        if (!stop()) {
            inbox=std::move(job);
            pending=true;
        }
    }
    void apply() {
        std::optional<Complete> ready;
        {
            std::scoped_lock lock(box);
            ready=std::exchange(inbox,std::nullopt);
            pending=false;
        }
        if (!ready || ready->sequence!=serial.load() || loading) return;
        auto& job=*ready;
        running=0;
        state="discarded";
        auto pos=current();
        if (!pos || pos->world!=job.query.world) return;
        const auto hud=language();
        if (job.query.ride!=rb::vehicles::current()) {
            show(hud.get("route.changed_ride","Your ride changed. Pick a new route."));
            return;
        }
        if (!job.result) {
            state=job.result.error;
            spdlog::warn("Preview not drawn: {}",job.result.error);
            if (job.result.error=="already there") show(hud.get("route.already_there","Already there."));
            else if (job.result.error=="no dry mesh near player")
                show(hud.get("route.no_start","No walkable ground nearby. Try from a path."));
            else if (job.result.error=="vehicle exterior only")
                show(hud.get("route.vehicle_exterior","Vehicles need an outdoor destination. Pick open ground outside the entrance."));
            else if (job.result.error=="no dry mesh near destination")
                show(hud.get("route.no_goal","No walkable ground near the destination. Pick another point."));
            else if (job.result.error=="world has no exterior NAVM" ||
                job.result.error=="no usable v15 navigation mesh in world" || job.result.error=="unknown or deleted world")
                show(hud.get("route.no_mesh","No usable outdoor navigation mesh in this world."));
            else if (job.result.error=="cannot fit safe crossing in arrow limit")
                show(hud.get("route.too_complex","Too many turns for a safe preview. Choose a closer point."));
            else show(hud.get("route.no_path","No connected walking route found."));
            return;
        }
        if (rb::length(pos->pos-job.query.start)>2048) {
            show(hud.get("route.moved","You moved. Please pick again."));
            return;
        }
        if (!job.layers.empty()) {
            spdlog::info("Dashed preview #{} ready for {}: {} points (partial index={})",
                job.sequence,job.layers.front().editor,job.result.path.size(),job.partial);
            try {journey.plan(cfg.data,cfg.display.korean,job.sequence,job.query,job.result.path,job.label,job.sites,std::move(job.area),std::move(job.flightSurface),job.result.extra,std::move(job.library));}
            catch (const std::exception& e) {journey.clear();spdlog::warn("Travel unavailable: {}",e.what());}
            rb::overlay::publish(job.sequence,std::move(job.layers),std::move(job.result.path),!job.label.empty());
        } else if (!bridge.draw(job.query.world,job.arrows,job.label,rb::travel::settings(cfg.data,cfg.display.korean).language.map)) {
            state="map rejected";
            show(hud.get("route.rejected","Fusion Map rejected the route."));
            return;
        } else {
            spdlog::info("Fusion Map accepted {} arrows for #{} (partial index={})",bridge.count(),job.sequence,job.partial);
        }
        state="drawn";
        if (job.partial)
            show(hud.get("route.partial","Partial mod data. Check route."));
        else if (job.layers.empty() && !dashed)
            show(hud.get("route.preview_only","Arrow preview only. Map travel needs a compatible Fusion Map."));
        else if (job.query.ride.driving() && !rb::ride::ready())
            show(hud.get("route.incompatible","Vehicle compatibility check failed. Route preview only."));
        else if (job.query.ride.mode==rb::Transport::air)
            show(hud.get("route.aircraft","Direct flight. Aircraft protected for 3 seconds after reboarding."));
        else if (job.query.ride.mode==rb::Transport::road)
            show(hud.get("route.road","Road route shown on the map."));
        else if (job.result.endGap>256)
            show(hud.get("route.snapped","Showing the nearest walkable point."));
        else
            show(hud.get("route.walking","Walking route shown on map."));
        if (cfg.autoOpen) {
            if (inputAllowed()) openMap();
            else if (job.fromPicker) {
                // A short route can finish before Fusion retires its picker cursor.
                // Wait for gameplay input on the game task, then send at most one request.
                reopen=Reopen{job.sequence,job.query.world,Clock::now()+std::chrono::milliseconds(500)};
                spdlog::info("Waiting for picker close #{}",job.sequence);
            }
        }
    }
    void key(bool erase) {
        if (journey.busy() || !inputAllowed()) return;
        const auto hud=language();
        if (erase) {
            ++serial;
            running=0;
            state="cleared";
            if (picking) bridge.withdraw(std::exchange(picking,0));
            const bool ok=clearPreview();
            if (ok) show(hud.get("route.cleared","Route cleared."));
            else show(hud.get("route.clear_failed","Unable to clear route."));
            return;
        }
        if (!indexed) {
            show(hud.get("route.indexing","Navigation index unavailable. Check log."));
            return;
        }
        if (!current()) {
            show(hud.get("route.outdoors","Plan a route outdoors."));
            return;
        }
        if (picking) bridge.withdraw(std::exchange(picking,0));
        picking=++serial;
        running=0;
        state="picking";
        journey.suspend(true);
        if (!bridge.pick(picking,onReply,rb::travel::settings(cfg.data,cfg.display.korean).language.map)) {
            journey.suspend(false);
            picking=0;
            state="map unavailable";
            show(hud.get("route.unavailable","Fusion Map unavailable. Check plugins."));
        } else spdlog::info("Fusion Map accepted pick #{}",picking);
    }
public:
    void init() {
        cfg.load();
        spdlog::info("RoadsBetweenFO4 1.3.2 | VK={} autoOpen={} offRoad={} maxSnap={} arrows={} minLeg={} tolerance={}",
            cfg.vk,cfg.autoOpen,cfg.roadBias,cfg.maxSnap,cfg.display.maxArrows,cfg.display.minLeg,cfg.display.tolerance);
    }
    void lifecycle(Messaging::Message* msg) {
        std::scoped_lock gate(controls);
        if (msg->type==Messaging::kPostPostLoad) {
            if (cfg.dashed && !dashed) dashed=rb::overlay::install();
            if (dashed && GetModuleHandleW(L"B21_Vehicles.dll")) {
                if (rb::ride::install()) spdlog::info("Timed rides and three-second vehicle arrival protection installed");
                else spdlog::warn("Vehicle integration mismatch. Mounted preview only.");
            }
            spdlog::info("Route renderer: {}",dashed?"dashed (verified Fusion Map)":"RouteLink v1 arrows");
        }
        if (msg->type==Messaging::kPreLoadGame || msg->type==Messaging::kNewGame ||
            msg->type==Messaging::kPostLoadGame || msg->type==Messaging::kGameDataReady) {
            ++serial;
            loading=(msg->type==Messaging::kPreLoadGame || (msg->type==Messaging::kGameDataReady && !msg->data));
            journey.clear();
            rb::overlay::clear();
            reset=true;
        }
        if (msg->type!=Messaging::kGameDataReady) return;
        indexed=false;
        const auto epoch=++generation;
        if (!msg->data) return;
        auto files=snapshot(cfg.data);
        try {rb::vehicles::load(cfg.data,files);}
        catch (const std::exception& e) {spdlog::warn("Vehicle catalog unavailable: {}",e.what());}
        rb::prefs::install(cfg.data,cfg.display.korean);
        keys.install(cfg.vk);
        journey.init(dashed);
        spdlog::info("Input source: {}",keys.installed?"Fusion Framework game event":"foreground fallback");
        spdlog::info("Data ready. Captured {} active plugins",files.size());
        std::thread([this,epoch,files=std::move(files)]() mutable {
            std::scoped_lock lock(worker);
            auto stop=[this,epoch](){return generation.load()!=epoch;};
            if (stop()) return;
            try {
                graph.reset();
                catalog.reset();
                auto start=Clock::now();
                pluginPrefixes=rb::travel::stories::activePlugins(files);
                catalog=std::make_unique<rb::Catalog>(std::move(files),
                    [](const std::string& line){spdlog::info("{}",line);},stop);
                if (stop()) return;
                indexed=catalog->stats.meshes>0;
                spdlog::info("Index ready={} worlds with NAVM={} elapsed={}ms",indexed.load(),catalog->worlds().size(),
                    std::chrono::duration_cast<std::chrono::milliseconds>(Clock::now()-start).count());
            } catch (const std::exception& e) { spdlog::error("Index failed: {}",e.what()); }
        }).detach();
    }
    void reply(const char* text,bool fromPicker=true) {
        std::scoped_lock gate(controls);
        if (!text || !picking || picking!=serial.load() || loading) return;
        auto dest=fusion::parseReply(std::string_view(text,strnlen_s(text,16385)),picking);
        if (!dest) { spdlog::warn("Malformed or stale pick response"); return; }
        picking=0;
        if (dest->cancelled) { journey.suspend(false);state="cancelled"; spdlog::info("Selection cancelled"); return; }
        if (!clearPreview()) {
            state="map rejected";
            show(language().get("route.clear_failed","Unable to clear route."));
            return;
        }
        auto pos=current();
        if (!pos || pos->world!=dest->world) {
            state="different world";
            show(language().get("route.same_world","Choose a destination in the same exterior world."));
            return;
        }
        Complete job;
        job.sequence=dest->sequence;
        job.fromPicker=fromPicker;
        const auto ride=rb::vehicles::current();
        if (!ride.onFoot() && !ride.driving()) {
            state="unsupported ride";
            show(language().get("route.driver","Plan on foot or in the driver's or pilot's seat."));
            return;
        }
        job.query={pos->world,pos->pos,dest->point,dest->knownZ,cfg.roadBias,cfg.maxSnap,ride};
        // Fusion Map returns the root WRLD even for child-world icons. Z is set
        // only for an icon. Unnamed XYZ previews from the API are exterior points.
        job.query.pickedLocation=dest->knownZ && (fromPicker || !dest->name.empty());
        spdlog::info("Route #{} mode={} vehicle={:08X} base={:08X} seat={} off-road={}",
            job.sequence,rb::name(ride.mode),ride.ref,ride.base,ride.seat,job.query.offRoad());
        job.label=std::move(dest->name);
        if (dashed) job.layers=mapLayers(pos->world);
        // Read SPECIAL only on the game thread and only for an actual travel preview.
        if (!job.layers.empty()) {
            rb::travel::rollWrongTurn(job.query,cfg.data,cfg.display.korean);
            auto travel=rb::prefs::config(rb::prefs::read(cfg.data,cfg.display.korean));
            travel.ride=ride;
            // The same loose add-ons work with either interface, without the other DLL.
            if(travel.allowPacks())
                job.scenarioPath=cfg.data/L"F4SE/Plugins/RoadsBetweenFramework/Scenarios";
        }
        running=job.sequence;
        progressAt=Clock::now()+std::chrono::milliseconds(500);
        state="computing";
        try {
            std::thread([this,job=std::move(job)]() mutable {work(std::move(job));}).detach();
        } catch (...) {
            running=0;
            state="worker unavailable";
            show(language().get("route.failed","Unable to start the route calculation."));
            throw;
        }
    }
    // Small main-thread API for scripted route previews (including HeadlessHarness plugin.call).
    // Commands operate on this plugin's preview only. There is no arbitrary code/console interface.
    nlohmann::json command(const nlohmann::json& request) {
        std::scoped_lock gate(controls);
        using json=nlohmann::json;
        auto op=request.value("op",std::string("status"));
        if (op!="status" && journey.busy()) return {{"error","map journey in progress"}};
        if (op!="status" && (!indexed || loading)) return {{"error","navigation not ready"}};
        if (op=="pick") {
            key(false);
        } else if (op=="clear") {
            ++serial;
            running=0;
            if (picking) bridge.withdraw(std::exchange(picking,0));
            state=clearPreview()?"cleared":"map rejected";
        } else if (op=="preview") {
            auto pos=current();
            if (!pos) return {{"error","outside world required"}};
            json dest=request;
            dest["op"]="destinationPicked";
            dest["version"]=fusion::version;
            if (!dest.contains("world")) dest["world"]=pos->world;
            dest["sequence"]=serial.load()+1;
            if (!fusion::parseReply(dest.dump(),serial.load()+1)) return {{"error","invalid destination"}};
            if (picking) bridge.withdraw(std::exchange(picking,0));
            running=0;
            picking=++serial;
            dest["sequence"]=picking;
            reply(dest.dump().c_str(),false);
        } else if (op!="status") return {{"error","unknown operation"}};
        const auto shown=rb::overlay::status();
        json result{{"state",state},{"ready",indexed.load()&&!loading},{"sequence",serial.load()},
            {"dashedAvailable",dashed},{"points",shown.points},{"dashFrames",shown.frames},{"dashes",shown.strips},
            {"picking",picking},{"running",running},{"arrows",bridge.count()},{"inputEvent",keys.installed.load()}};
        if (!loading && indexed) if (auto pos=current()) {
            result["world"]=pos->world;
            auto layers=mapLayers(pos->world);
            if (!layers.empty()) result["worldName"]=layers.front().editor;
            result["player"]={pos->pos.x,pos->pos.y,pos->pos.z};
            const auto ride=rb::vehicles::current();
            result["ride"]={{"mode",rb::name(ride.mode)},{"ref",ride.ref},{"base",ride.base},{"seat",ride.seat}};
            result["canPick"]=inputAllowed();
            journey.describe(result);
        }
        return result;
    }
    void tick() {
        std::scoped_lock gate(controls);
        // A return to the title screen followed by a console COC can bypass
        // the load-game events, even when it replaces the player in the same world.
        if (!loading && (state!="idle" || picking || running)) {
            const auto* ui=RE::UI::GetSingleton();
            if (ui && ui->GetMenuOpen("MainMenu")) {
                ++serial;
                reset=true;
                spdlog::info("Clearing the route on return to the main menu");
            }
        }
        if (reset.exchange(false)) {
            running=0;
            state="idle";
            keys.action=0;
            keys.modifiers=0;
            // A save revert clears Fusion Map's store. Revoke our session-local ids as well.
            if (picking) bridge.withdraw(std::exchange(picking,0));
            clearPreview();
        }
        if (loading) return;
        rb::ride::tick();
        finishPicker();
        if (pending.load()) apply();
        journey.tick(journey.busy() && inputAllowed());
        if (state=="drawn" && journey.completed()) state="ended";
        if (journey.busy()) {keys.action=0;return;}
        if (running && Clock::now()>=progressAt) {
            progressAt=Clock::time_point::max();
            if (inputAllowed()) show(language().get("route.calculating","Calculating route."));
        }
        if (!cfg.vk) return;
        if (keys.installed) {
            if (auto action=keys.action.exchange(0)) key(action==2);
            return;
        }
        const bool pressed=(GetAsyncKeyState(cfg.vk)&0x8000)!=0;
        if (!std::exchange(down,pressed) && pressed && foreground() && !(GetAsyncKeyState(VK_CONTROL)&0x8000) &&
                !(GetAsyncKeyState(VK_MENU)&0x8000)) key((GetAsyncKeyState(VK_SHIFT)&0x8000)!=0);
    }
};


// F4SE owns the permanent task for the lifetime of the process. Never join workers under the DLL loader lock.
Runtime& runtime() { static Runtime* instance=new Runtime; return *instance; }
void onReply(const char* reply) {
    try { runtime().reply(reply); }
    catch (const std::exception& e) { spdlog::error("Destination callback: {}",e.what()); }
}
void F4SEAPI message(Messaging::Message* msg) {
    if (!msg) return;
    try { runtime().lifecycle(msg); }
    catch (const std::exception& e) { spdlog::error("F4SE lifecycle callback: {}",e.what()); }
}
void frame() {
    try { runtime().tick(); }
    catch (const std::exception& e) { spdlog::error("F4SE task: {}",e.what()); }
}
}

extern "C" __declspec(dllexport) const char* RoadsBetweenFO4_RouteV1(const char* params) noexcept {
    try {
        static thread_local std::string result;
        if (!params || strnlen_s(params,16385)>16384) return R"({"error":"invalid input"})";
        auto j=nlohmann::json::parse(params,nullptr,false);
        if (!j.is_object()) return R"({"error":"expected JSON object"})";
        result=runtime().command(j).dump();
        return result.c_str();
    } catch (...) { return R"({"error":"invalid route request"})"; }
}

F4SE_PLUGIN_LOAD(const F4SE::LoadInterface* f4se) {
    if (!rb::support::accepts(f4se)) return false;
    F4SE::InitInfo info{};
    info.hook=false;
    F4SE::Init(f4se,info);
    try {
        runtime().init();
        if (!rb::travel::registerScript()) spdlog::warn("VM unavailable, route preview only");
        auto* tasks=F4SE::GetTaskInterface();
        auto* messages=F4SE::GetMessagingInterface();
        if (!tasks || tasks->Version()<2 || !messages || !messages->RegisterListener(message)) {
            spdlog::error("F4SE messaging or task interface is unavailable");
            return false;
        }
        if (!rb::travel::stories::install()) spdlog::warn("No F4SE serialization. Using original tip encounters only.");
        if (f4se->RuntimeVersion()==F4SE::RUNTIME_1_10_163) {
            // Never dereference the extra modern task slot on OG. Only AddTask
            // is called by this timer. All gameplay code runs on the main queue.
            static HANDLE timer{};
            if (!CreateTimerQueueTimer(&timer,nullptr,[](PVOID,BOOLEAN) {
                static rb::support::QueuedFrame gate{};
                gate.request([](auto tick){ F4SE::GetTaskInterface()->AddTask(tick); },frame);
            },nullptr,100,16,WT_EXECUTEDEFAULT)) {
                spdlog::error("Could not start the OG main-thread scheduler");
                return false;
            }
            spdlog::info("Fallout 4 1.10.163 | coalesced F4SE tasks");
        } else {
            tasks->AddTaskPermanent(frame);
            spdlog::info("Fallout 4 1.11.240 | permanent F4SE task");
        }
        return true;
    } catch (const std::exception& e) {
        spdlog::error("Initialization failed: {}",e.what());
        return false;
    }
}
