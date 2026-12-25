#include "FusionCompatibility.h"
#include "TravelSettings.h"
#include <fusionui/FusionUI.h>
#include <fusionui/Settings.h>
#include <Windows.h>
#include <spdlog/spdlog.h>
#include <algorithm>
#include <atomic>
#include <bit>
#include <memory>
#include <span>
#include <string>
#include <vector>

namespace rb::prefs {
namespace {
// Use the SDK's size-aware Register overload. The framework owns the context,
// fonts, settings window, scrolling and input. Nothing here reads Fusion Map.
struct Controls {
    decltype(&fusionui::Register) registerPage{};
    decltype(&fusionui::SetSettingsIndex) index{};
    decltype(&fusionui::SettingsMatches) matches{};
    void (*heading)(std::string_view,int){};
    void (*muted)(std::string_view){};
    void (*begin)(std::string_view,bool){};
    void (*end)(std::string_view){};
    bool (*reset)(bool,const char*){};
    bool (*toggle)(const char*,bool,bool){};
    int (*select)(const char*,std::span<const char* const>,int){};
    bool (*slider)(const char*,int&,int,int,const char*,int){};
    bool (*retry)(const char*){};
    void (*push)(int){};
    void (*pop)(){};
    bool resolve() {
        auto lib=GetModuleHandleW(L"FusionFramework.dll");
        if (!lib) return false;
        const auto* v=reinterpret_cast<const unsigned*>(GetProcAddress(lib,"F4SEPlugin_Version"));
        if (!v || !compat::framework(v[0],v[1])) return false;
        // Client and ClientOptions follow the host ABI, whatever the release number says.
        const auto api=std::bit_cast<const FUSIONUI_HostApi*(*)()>(GetProcAddress(lib,
            "?HostApiTable@game@fusionui@@YAPEBUFUSIONUI_HostApi@@XZ"));
        const auto* host=api?api():nullptr;
        if (!host || host->abiVersion!=FUSIONUI_ABI_VERSION) {
            spdlog::warn("Fusion Framework {:08X} UI ABI changed",v[1]);
            return false;
        }
        auto bind=[&]<class T>(T& fn,const char* name) {
            fn=std::bit_cast<T>(GetProcAddress(lib,name));
            if (!fn) spdlog::warn("Missing Fusion Settings export {}",name);
            return fn!=nullptr;
        };
        return bind(registerPage,"?Register@fusionui@@YA_NAEAVClient@1@AEBUClientOptions@1@_K@Z") &&
            bind(index,"?SetSettingsIndex@fusionui@@YAXAEBVClient@1@V?$span@$$CBUSettingsEntry@fusionui@@$0?0@std@@@Z") &&
            bind(matches,"?SettingsMatches@fusionui@@YA_NV?$basic_string_view@DU?$char_traits@D@std@@@std@@0@Z") &&
            bind(heading,"?Heading@w@modern@fusionui@@YAXV?$basic_string_view@DU?$char_traits@D@std@@@std@@H@Z") &&
            bind(muted,"?Muted@w@modern@fusionui@@YAXV?$basic_string_view@DU?$char_traits@D@std@@@std@@@Z") &&
            bind(begin,"?BeginRow@w@modern@fusionui@@YAXV?$basic_string_view@DU?$char_traits@D@std@@@std@@_N@Z") &&
            bind(end,"?EndRow@w@modern@fusionui@@YAXV?$basic_string_view@DU?$char_traits@D@std@@@std@@@Z") &&
            bind(reset,"?RowReset@w@modern@fusionui@@YA_N_NPEBD@Z") &&
            bind(toggle,"?Switch@w@modern@fusionui@@YA_NPEBD_N1@Z") &&
            bind(select,"?Segmented@w@modern@fusionui@@YAHPEBDV?$span@QEBD$0?0@std@@H@Z") &&
            bind(slider,"?SliderInt@w@modern@fusionui@@YA_NPEBDAEAHHH0H@Z") &&
            bind(retry,"?SmallButton@ImGui@@YA_NPEBD@Z") &&
            bind(push,"?PushID@ImGui@@YAXH@Z") &&
            bind(pop,"?PopID@ImGui@@YAXXZ");
    }
} ui;

struct Row {
    const char* title{};
    const char* help{};
    const char* section{};
    std::array<const char*,8> choices{};
};

class Page;
// The render thread can see the new client as soon as Register returns.
// Publish it only after labels, choices and search entries are initialized.
std::atomic<Page*> page{};
class Page final : public fusionui::Client {
    std::filesystem::path data;
    bool korean{};
    std::atomic<bool> refresh{};
    Values values=defaults();
    lang::Text text;
    std::array<Row,Count> rows{};
    bool fallback{},failed{};
public:
    Page(const std::filesystem::path& root,bool ko):data(root),korean(ko) {
        values=read(data,korean);
    }
    void translate() {
        std::string error;
        auto language=lang::load(data/L"F4SE/Plugins/RoadsBetweenFO4/Translations",values[iLanguage],error);
        fallback=!error.empty();
        if (fallback) spdlog::warn("Fusion Settings translation: {}",error);
        text=language.map;
        std::vector<fusionui::SettingsEntry> entries;
        entries.reserve(Count);
        for (std::size_t i=0;i<Count;++i) {
            const auto& spec=fields[i];
            const std::string id=spec.id;
            auto& row=rows[i];
            row.title=label(text,id);
            row.help=label(text,id+"_help");
            row.section=label(text,spec.section);
            if (spec.kind==Kind::choice)
                for (int n=0;n<=spec.high;++n) row.choices.at(n)=label(text,id+"_"+std::to_string(n));
            // The leading '@' asks the host to reveal the row on a search hit.
            entries.push_back({row.title,row.section,row.help,"@"});
        }
        ui.index(*this,entries);
    }
    void OnFocusChanged(bool focused) override {
        if (focused) refresh=true;
    }
    void persist() {
        failed=!save(data,values);
        if (failed) spdlog::warn("Could not save or verify Travel.ini");
        else spdlog::info("Travel.ini saved (language={}, metric={})",values[iLanguage],values[iUnits]);
    }
    void resetAll() {
        values=defaults();
        persist();
        translate();
    }
    void Draw(const fusionui::FrameContext&) override {
        if (page.load()!=this) return;
        if (refresh.exchange(false) && !failed) {
            values=read(data,korean);
            translate();
        }
        if (failed) {
            ui.heading(label(text,"error"),-1);
            if (ui.retry(label(text,"retry"))) persist();
        }
        if (fallback) ui.muted(label(text,"missing"));
        ui.muted(label(text,"note"));
        const auto before=values;
        std::string_view previous;
        for (std::size_t i=0;i<Count;++i) {
            const auto& spec=fields[i];
            const auto& row=rows[i];
            if (!ui.matches(row.title,row.help)) continue;
            if (previous!=spec.section) {
                previous=spec.section;
                ui.heading(row.section,-1);
            }
            auto& value=values[i];
            const bool different=value!=spec.initial;
            ui.push(static_cast<int>(i)); // translations may reuse labels
            ui.begin(row.title,different);
            const bool restore=ui.reset(different,label(text,"reset"));
            if (spec.kind==Kind::toggle) {
                if (ui.toggle("##on",value!=0,true)) value=!value;
            } else if (spec.kind==Kind::choice) {
                const int selected=ui.select("##choice",{row.choices.data(),std::size_t(spec.high+1)},value);
                if (selected>=0 && selected<=spec.high) value=selected;
            } else {
                ui.slider("##value",value,spec.low,spec.high,spec.kind==Kind::percent?"%d%%":"%d",0);
                value=std::clamp(value,spec.low,spec.high);
            }
            if (restore) value=spec.initial;
            ui.end(row.help);
            ui.pop();
        }
        if (values!=before) {
            persist();
            // Do not invalidate string references while widgets are drawing.
            if (values[iLanguage]!=before[iLanguage]) translate();
        }
    }
};
void reset() {
    try {if (auto* active=page.load()) active->resetAll();}
    catch (...) {spdlog::warn("Unable to reset travel settings");}
}
} // namespace

void install(const std::filesystem::path& data,bool korean) {
    if (page.load()) return;
    try {
        if (ui.resolve()) {
            fusionui::ClientOptions spec{};
            spec.name="RoadsBetweenFO4Settings";
            spec.settings=true;
            spec.pausesGame=true;
            spec.settingsLabel="Roads Between";
            spec.settingsCategory="Script Extender";
            spec.settingsVersion="1.3.2";
            spec.settingsReset=reset;
            auto client=std::make_unique<Page>(data,korean);
            if (ui.registerPage(*client,spec,sizeof(spec))) {
                auto* registered=client.release(); // the host retains this address until process exit
                registered->translate();
                page.store(registered);
                spdlog::info("Fusion Settings page registered: Roads Between ({} options)",fields.size());
                return;
            }
        }
    } catch (const std::exception& e) {
        spdlog::warn("Fusion Settings: {}",e.what());
    }
    spdlog::warn("Fusion Settings page unavailable. Travel.ini remains usable.");
}
} // namespace rb::prefs
