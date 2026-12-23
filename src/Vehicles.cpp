#include "Vehicles.h"
#include "FusionCompatibility.h"
#include <F4SE/F4SE.h>
#include <RE/Fallout.h>
#include <fusionframework/Api.h>
#include <fusionframework/contracts/B21Vehicles.h>
#include <spdlog/spdlog.h>
#include <Windows.h>
#include <bit>
#include <fstream>

namespace rb::vehicles {
namespace {
const B21Vehicles_Api* api{};
Fleet fleet;
constexpr auto findSymbol="?Find@api@fusionframework@@YAPEBXV?$basic_string_view@DU?$char_traits@D@std@@@std@@@Z";
}
void load(const std::filesystem::path& data,const std::vector<File>& files) {
    namespace fs=std::filesystem;
    api=nullptr;
    fleet.clear();
    const auto framework=GetModuleHandleW(L"FusionFramework.dll");
    const auto mod=GetModuleHandleW(L"B21_Vehicles.dll");
    if (!framework || !mod) return;
    const auto* fw=reinterpret_cast<const unsigned*>(GetProcAddress(framework,"F4SEPlugin_Version"));
    const auto* v=reinterpret_cast<const unsigned*>(GetProcAddress(mod,"F4SEPlugin_Version"));
    if (!fw || !v || !compat::framework(fw[0],fw[1]) || !compat::vehicles(v[0],v[1])) return;
    using Find=const void*(*)(std::string_view);
    if (const auto find=std::bit_cast<Find>(GetProcAddress(framework,findSymbol))) {
        auto* t=static_cast<const B21Vehicles_Api*>(find(kB21VehiclesApi));
        if (FUSIONFRAMEWORK_API_HAS(t,riding) && t->riding) api=t;
    }
    std::vector<std::pair<std::string,Id>> prefixes;
    for (const auto& f:files) {
        const auto filename=f.path.filename().u8string();
        prefixes.emplace_back(std::string(filename.begin(),filename.end()),f.prefix);
    }
    const auto lookup=[&](std::string_view name,Id local)->Id {
        for (const auto& [file,prefix]:prefixes) {
            if (name.size()!=file.size() || _strnicmp(name.data(),file.data(),name.size())) continue;
            if (prefix>>24==0xfe && local>0xfff) return 0;
            const auto id=prefix|local;
            auto* base=RE::TESForm::GetFormByID<RE::TESFurniture>(id);
            return base && !base->IsDeleted()?id:0;
        }
        return 0;
    };
    const auto dir=data/L"F4SE/Plugins/B21_Vehicles";
    std::error_code ec;
    for (fs::directory_iterator it(dir,ec),end;!ec && it!=end;it.increment(ec)) {
        const auto& path=it->path();
        if (_wcsicmp(path.extension().c_str(),L".json")) continue;
        std::ifstream file(path,std::ios::binary|std::ios::ate);
        const auto size=file.tellg();
        if (size<=0 || size>16*1024*1024) continue;
        std::string bytes(static_cast<std::size_t>(size),'\0');
        if (file.seekg(0).read(bytes.data(),bytes.size())) read(fleet,bytes,lookup);
    }
    std::size_t air=0,road=0,water=0;
    for (const auto& [id,m]:fleet) {
        air+=m==Transport::air; road+=m==Transport::road; water+=m==Transport::water;
    }
    spdlog::info("Fusion Vehicles riding API={} road={} air={} water={} catalogs={}",
        api!=nullptr,road,air,water,!ec);
}
Ride current() {
    auto* player=RE::PlayerCharacter::GetSingleton();
    if (!player) return {};
    B21Vehicles_Riding seat{};
    if (!api || !api->riding(player->GetFormID(),&seat)) {
        // Never treat a sitting player as a walking player during a mount or
        // dismount transition, even with a missing or older vehicle API.
        if (player->DoGetSitSleepState()!=RE::SIT_SLEEP_STATE::kNormal)
            return {Transport::unknown};
        return {};
    }
    auto* ref=RE::TESForm::GetFormByID<RE::TESObjectREFR>(seat.vehicle);
    auto* base=ref && !ref->IsDeleted() && !ref->IsDisabled()?ref->GetObjectReference():nullptr;
    auto key=base?base->GetFormID():0u;
    auto found=fleet.find(key);
    auto transport=found!=fleet.end()?found->second:Transport::unknown;
    return {transport,seat.vehicle,key,seat.seat};
}
// A seat can already be reported while the vehicle is being rebuilt.
// Reject non-finite transforms that are visible to us. The external vehicle
// physics simulation can still fail independently of these checks.
bool validLocation(const Ride& ride) {
    auto* ref=RE::TESForm::GetFormByID<RE::TESObjectREFR>(ride.ref);
    if (!ref || ref->IsDeleted() || ref->IsDisabled()) return false;
    const auto p=ref->GetPosition();
    if (!finiteLocation({p.x,p.y,p.z})) return false;
    if (const auto* node=ref->Get3D()) {
        const auto pos=node->GetWorldTranslate();
        if (!finiteLocation({pos.x,pos.y,pos.z}) || !std::isfinite(node->GetWorldScale())) return false;
    }
    return true;
}
bool permits(const Ride& ride) {
    if (!ride.driving() || ride!=current() || !validLocation(ride)) return false;
    auto* p=RE::PlayerCharacter::GetSingleton();
    if (!p || p->IsDead(false) || p->IsInCombat() || p->queuedTargetLoc.isValid ||
        p->GetDifficultyLevel()==RE::DifficultyLevel::kTrueSurvival) return false;
    // The same engine gate used by Fusion Map, for a same-world coordinate.
    using CanTravel=bool(*)(RE::PlayerCharacter*,std::uint32_t,RE::BSString*);
    static REL::Relocation<CanTravel> check{REL::VariantID{82743,2232916}};
    RE::BSString reason;
    return check(p,0xffffffff,&reason);
}
} // namespace rb::vehicles
