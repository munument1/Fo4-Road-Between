#include "FusionCompatibility.h"
#include "MapOverlay.h"
#include "TravelPanel.h"
#include <REL/ASM.h>
#include <REL/Utility.h>
#include <REL/Trampoline.h>
#include <spdlog/spdlog.h>
#include <Windows.h>
#include <algorithm>
#include <array>
#include <atomic>
#include <bit>
#include <cmath>
#include <cstring>
#include <limits>
#include <utility>

namespace rb::overlay {
namespace {
using namespace rb::dashes;
using Block=const std::byte*;
struct Preview {
    Id sequence{};
    std::vector<Layer> layers;
    std::vector<Vec> path;
    bool marker{};
    mutable std::atomic<std::size_t> frames{},strips{};
};
std::atomic<std::shared_ptr<const Preview>> current;

// Use only the executable section and unwind table of the already loaded
// module. No hardcoded address, disk dependency, or file modification.
const unsigned* pluginVersion(HMODULE module) {
    return module?reinterpret_cast<const unsigned*>(GetProcAddress(module,"F4SEPlugin_Version")):nullptr;
}
std::optional<compat::MapBuild> identify(HMODULE module) {
    const auto* base=reinterpret_cast<const unsigned char*>(module);
    const auto* dos=reinterpret_cast<const IMAGE_DOS_HEADER*>(base);
    if (dos->e_magic!=IMAGE_DOS_SIGNATURE || dos->e_lfanew<=0 || dos->e_lfanew>0x10000) return {};
    const auto* nt=reinterpret_cast<const IMAGE_NT_HEADERS64*>(base+dos->e_lfanew);
    if (nt->Signature!=IMAGE_NT_SIGNATURE || nt->FileHeader.Machine!=IMAGE_FILE_MACHINE_AMD64 ||
        nt->OptionalHeader.Magic!=IMAGE_NT_OPTIONAL_HDR64_MAGIC ||
        nt->OptionalHeader.NumberOfRvaAndSizes<=IMAGE_DIRECTORY_ENTRY_EXCEPTION) return {};
    const auto& table=nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_EXCEPTION];
    const auto size=nt->OptionalHeader.SizeOfImage;
    auto block=[&](std::uint32_t rva,std::uint32_t len)->compat::Bytes {
        if (!rva || !len || len>size || rva>size-len) return {};
        for (auto* p=base+rva;p<base+rva+len;) {
            MEMORY_BASIC_INFORMATION region{};
            if (!VirtualQuery(p,&region,sizeof(region)) || region.AllocationBase!=module ||
                region.State!=MEM_COMMIT || (region.Protect&(PAGE_GUARD|PAGE_NOACCESS)) ||
                region.Protect==PAGE_EXECUTE) return {};
            p=static_cast<const unsigned char*>(region.BaseAddress)+region.RegionSize;
        }
        return {base+rva,len};
    };
    const auto* section=IMAGE_FIRST_SECTION(nt);
    for (unsigned i=0;i<nt->FileHeader.NumberOfSections;++i) {
        const auto& s=section[i];
        if (!std::memcmp(s.Name,".text\0\0\0",8) && (s.Characteristics&IMAGE_SCN_MEM_EXECUTE))
            return compat::mapLayout(block(s.VirtualAddress,s.Misc.VirtualSize),s.VirtualAddress,
                                     block(table.VirtualAddress,table.Size));
    }
    return {};
}
template<class T> T field(Block data,std::size_t offset) {
    static_assert(std::is_trivially_copyable_v<T>);
    T result;
    std::memcpy(&result,data+offset,sizeof(T));
    return result;
}
// A matching code layout is necessary but not sufficient for borrowed objects.
// Reject inaccessible regions before consuming a live frame. Never change the
// page protections of a map view, even when automatic following is enabled.
bool accessible(const void* ptr,std::size_t bytes,bool write=false) {
    if (!ptr || !bytes) return false;
    const auto start=reinterpret_cast<std::uintptr_t>(ptr);
    if (bytes>std::numeric_limits<std::uintptr_t>::max()-start) return false;
    const auto end=start+bytes;
    for (auto cursor=start;cursor<end;) {
        MEMORY_BASIC_INFORMATION info{};
        if (!VirtualQuery(reinterpret_cast<const void*>(cursor),&info,sizeof(info)) ||
            info.State!=MEM_COMMIT || (info.Protect&PAGE_GUARD)) return false;
        constexpr DWORD writable=PAGE_READWRITE|PAGE_WRITECOPY|PAGE_EXECUTE_READWRITE|PAGE_EXECUTE_WRITECOPY;
        constexpr DWORD readable=writable|PAGE_READONLY|PAGE_EXECUTE_READ;
        if (!(info.Protect&(write?writable:readable))) return false;
        const auto next=reinterpret_cast<std::uintptr_t>(info.BaseAddress)+info.RegionSize;
        if (next<=cursor) return false;
        cursor=next;
    }
    return true;
}
static_assert(sizeof(Pixel)==8 && sizeof(std::string)==32 && sizeof(Rect)==32);
// Only trivially copyable parameters cross DLL boundaries. No borrowed addresses survive a frame.
struct Graphics {
    void (*original)(void*,Block,Block,const void*,float){};
    void (*project)(Block,double,double,double&,double&){};
    float (*width)(){};
    float (*height)(){};
    void (*polyline)(void*,const Pixel*,int,unsigned,int,float){};
    void (*fill)(void*,const Pixel&,float,unsigned,int){};
    void (*ring)(void*,const Pixel&,float,unsigned,int,float){};
    std::size_t world{}; // UiState::world, differs between Fusion Map releases
    bool resolve(HMODULE lib,std::uintptr_t base,const compat::MapBuild& build) {
        original=std::bit_cast<decltype(original)>(base+build.drawRoutes);
        project=std::bit_cast<decltype(project)>(base+build.mapToScreen);
        world=build.uiWorld;
        auto symbol=[&]<class T>(T& slot,const char* name) {
            slot=std::bit_cast<T>(GetProcAddress(lib,name));
            return slot!=nullptr;
        };
        return symbol(width,"?GetWindowWidth@ImGui@@YAMXZ") && symbol(height,"?GetWindowHeight@ImGui@@YAMXZ") &&
            symbol(polyline,"?AddPolyline@ImDrawList@@QEAAXPEBUImVec2@@HIHM@Z") &&
            symbol(fill,"?AddCircleFilled@ImDrawList@@QEAAXAEBUImVec2@@MIH@Z") &&
            symbol(ring,"?AddCircle@ImDrawList@@QEAAXAEBUImVec2@@MIHM@Z");
    }
} gfx;

struct Canvas {
    std::vector<Pixel> projected;
    Ink ink;
    struct Saved {Id sequence;double scale,x,y;std::string editor;};
    std::optional<Saved> saved;
    void follow(Block ui,const std::string& editor,const Map& map,const Layer& layer,
            const travel::View& v,double w,double h,bool live) {
        if (!v.config.follow) return;
        const auto s=field<double>(ui,0),x=field<double>(ui,8),y=field<double>(ui,16);
        if (!(s>0 && s<=128 && std::isfinite(x) && std::isfinite(y))) return;
        if (saved && (saved->sequence!=v.sequence || saved->editor!=editor || saved->scale!=s)) saved.reset();
        double tx,ty;
        if (v.phase==travel::Phase::preview || v.phase>=travel::Phase::closing) {
            if (!saved) return;
            tx=saved->x;ty=saved->y;saved.reset();
        } else {
            if (!saved) saved=Saved{v.sequence,s,x,y,editor};
            double px{},py{};
            map.project(v.position.point,layer.transform,px,py);
            auto pan=[&](double old,double target,double range,double screen){
                const auto t=std::lerp(old,target,.105);
                if (live) return std::clamp(t,screen/2-range,screen/2);
                return range<=screen?(screen-range)*.5:std::clamp(t,screen-range,0.);
            };
            const bool side=v.phase==travel::Phase::choice || v.phase==travel::Phase::result;
            tx=pan(x,w*(side?.59:.50)-px*s,map.width*s,w);
            ty=pan(y,h*(side?.47:.41)-py*s,map.height*s,h);
        }
        // Apply only the verified map view's two pan coordinates for the next frame.
        // No manipulation of player controls, zoom, map textures or the 3D camera.
        if (std::isfinite(tx) && std::isfinite(ty) && accessible(ui+8,16,true)) {
            std::memcpy(const_cast<std::byte*>(ui)+8,&tx,8);
            std::memcpy(const_cast<std::byte*>(ui)+16,&ty,8);
        }
    }
    void draw(void* list,Block ui,Block model,float markerSize,const Preview& preview) {
        // UiState::view starts at 0. These are the current frame's WorldState and NukeTargetingState.
        if (!list || !accessible(ui,gfx.world+sizeof(Block)) || !accessible(model,0xc8)) return;
        const auto world=field<Block>(ui,gfx.world),nuke=field<Block>(model,0xc0);
        if (!accessible(world,0x188) || !accessible(nuke,1) || field<unsigned char>(nuke,0)) return;
        const auto& editor=*reinterpret_cast<const std::string*>(world+0x20);
        if (editor.empty() || editor.size()>1024 || editor.size()>editor.capacity() ||
            !accessible(editor.data(),editor.size())) return;
        const auto layer=std::find_if(preview.layers.begin(),preview.layers.end(),
            [&](const Layer& l){return matches(l.editor,editor);});
        if (layer==preview.layers.end()) return;
        const Map map{field<Rect>(world,0x168),field<double>(world,0xc0),field<double>(world,0xc8)};
        const float w=gfx.width(),h=gfx.height();
        if (!map.valid() || !(w>=128 && h>=96 && w<32768 && h<32768)) return;
        const float k=std::clamp(std::min(w/1280.f,h/720.f),.65f,6.f);
        static_assert(sizeof(Camera)==0xb0);
        const auto live=field<Block>(ui,0x18);
        if (live && !accessible(live,sizeof(Camera))) return;
        const auto camera=live?field<Camera>(live,0):Camera{};
        const bool useHeight=live && layer==preview.layers.begin() && layer->transform.scale==1. &&
            layer->transform.dx==0 && layer->transform.dy==0 && camera.width==w && camera.height==h;
        projected.resize(preview.path.size());
        for (std::size_t i=0;i<preview.path.size();++i) {
            if (useHeight) {
                projected[i]=camera.project(preview.path[i]);
                continue;
            }
            double px,py,x{},y{};
            map.project(preview.path[i],layer->transform,px,py);
            // Map packs and inherited parent maps use Fusion Map's own marker projection.
            gfx.project(ui,px,py,x,y);
            projected[i]={float(x),float(y)};
        }
        const float pad=4*k;
        const Rect clip{-pad,-pad,w+pad,h+pad};
        auto view=panel::snapshot(preview.sequence);
        constexpr unsigned shadow=0xe51a1611,cream=0xffe9f6fa,gold=0xff81c6eb,muted=0xffcfc9c0;
        const auto paint=[&](unsigned color,float thickness) {
            for (const auto& strip:ink.strips)
                gfx.polyline(list,ink.vertices.data()+strip.start,int(strip.count),color,0,thickness*k);
        };
        const Pixel origin=projected.front();
        Pixel traveler=origin,dir{};
        if (projected.size()>1) dir={projected[1].x-origin.x,projected[1].y-origin.y};
        std::size_t passed=0,start=0;
        if (view && view->phase!=travel::Phase::preview && view->position.index+1<projected.size()) {
            start=view->position.index;
            const auto a=projected[start],b=projected[start+1];
            const auto t=view->position.fraction;
            traveler={std::lerp(a.x,b.x,t),std::lerp(a.y,b.y,t)};
            dir=view->config.ride.mode==Transport::road?
                roadHeading(projected,start,traveler,8.f*k):Pixel{b.x-a.x,b.y-a.y};
            projected[start+1]=traveler;
            if (ink.layout(std::span(projected).first(start+2),clip,k,true)) {
                paint(shadow,5.6f);
                paint(0xff56c4ff,3.2f);
                passed=ink.strips.size();
            }
            projected[start+1]=b;
            projected[start]=traveler;
        }
        if (ink.layout(std::span(projected).subspan(start),clip,k)) {
            paint(shadow,4.f);
            paint(cream,2.1f);
        }
        const auto visible=[&](Pixel p){return p.x>=0 && p.y>=0 && p.x<=w && p.y<=h;};
        const auto dot=[&](Pixel p,float radius,unsigned color) {
            if (!visible(p)) return;
            gfx.fill(list,p,(radius+1.6f)*k,shadow,20);
            gfx.fill(list,p,radius*k,color,20);
        };
        dot(origin,3,muted);
        dot(projected.back(),5,gold);
        if (preview.marker && visible(projected.back()) && markerSize>0 && markerSize<1000) {
            const auto radius=std::max(markerSize*.61f,8*k);
            gfx.ring(list,projected.back(),radius,shadow,40,4*k);
            gfx.ring(list,projected.back(),radius,gold,40,2*k);
        }
        if (view) {
            panel::draw(*view,w,h,k,traveler,dir);
            follow(ui,editor,map,*layer,*view,w,h,live!=nullptr);
        }
        preview.strips=passed+ink.strips.size();
        if (!preview.frames.fetch_add(1)) {
            spdlog::info("Dash frame #{} map={} viewport={}x{} height={} points={} dashes={} start=({:.1f},{:.1f}) end=({:.1f},{:.1f})",
                preview.sequence,editor,w,h,useHeight,projected.size(),ink.strips.size(),projected.front().x,
                projected.front().y,projected.back().x,projected.back().y);
        }
    }
};
void render(void* list,Block ui,Block model,const void* palette,float markerSize) {
    // Leave the map's normal drawing pass intact, including routes from other mods.
    gfx.original(list,ui,model,palette,markerSize);
    if (auto line=current.load()) {
        try {
            static thread_local Canvas canvas;
            canvas.draw(list,ui,model,markerSize,*line);
        } catch (...) {
            if (current.compare_exchange_strong(line,{})) spdlog::warn("Discarded invalid dash frame");
        }
    }
}
} // namespace

bool install() {
    const auto map=GetModuleHandleW(L"FusionMap.dll"),lib=GetModuleHandleW(L"FusionFramework.dll");
    const auto* version=pluginVersion(map);
    const auto* fw=pluginVersion(lib);
    if (!version || !fw || version[0]!=1 || fw[0]!=1 || !compat::compatiblePair(version[1],fw[1])) {
        spdlog::warn("Missing or incompatible Fusion Map / Framework generation. Using RouteLink preview.");
        return false;
    }
    const auto build=identify(map);
    if (!build) {
        spdlog::warn("Fusion Map {:08X} layout changed or already modified. RouteLink preview only.",version[1]);
        return false;
    }
    const auto canvasCall=build->canvasCall,drawRoutes=build->drawRoutes,mapToScreen=build->mapToScreen;
    const auto base=reinterpret_cast<std::uintptr_t>(map),call=base+canvasCall;
    const auto* code=reinterpret_cast<const unsigned char*>(base);
    // Both endpoint projections inside DrawRoutes must still call the reviewed projection.
    const auto calls=[&](std::uintptr_t site,std::uintptr_t target) {
        return code[site]==0xe8 && REL::ASM::CALL5::TARGET(base+site)==base+target;
    };
    if (!calls(canvasCall,drawRoutes) || !calls(drawRoutes+0x157,mapToScreen) ||
        !calls(drawRoutes+0x1a1,mapToScreen) ||
        std::memcmp(code+drawRoutes,"\x48\x89\x5c\x24\x20\x55\x56\x57",8) ||
        std::memcmp(code+mapToScreen,"\x48\x8b\x51\x18\x48\x8b\x44\x24",8) || !gfx.resolve(lib,base,*build)) {
        spdlog::warn("Map drawing interface not available or already modified");
        return false;
    }
    // Redirect just the DrawCanvas call in the loaded map. Install once at PostPostLoad,
    // before any map can open. No file patches and no hooks on shared ImGui functions.
    auto destination=std::bit_cast<std::uintptr_t>(&render);
    const auto range=static_cast<std::int64_t>(destination)-static_cast<std::int64_t>(call+5);
    if (!std::in_range<std::int32_t>(range)) {
        static REL::Trampoline relay{"RoadsBetweenFO4 map"};
        relay.create(32,reinterpret_cast<void*>(call+0x10000));
        destination=relay.allocate_branch5(destination);
    }
    const auto distance=static_cast<std::int64_t>(destination)-static_cast<std::int64_t>(call+5);
    if (!std::in_range<std::int32_t>(distance)) return false;
    const REL::ASM::CALL5 instruction{call,destination};
    const bool ok=REL::WriteSafeData(call,instruction);
    FlushInstructionCache(GetCurrentProcess(),reinterpret_cast<void*>(call),sizeof(instruction));
    if (!ok) spdlog::warn("Map call site protection change failed");
    if (REL::ASM::CALL5::TARGET(call)!=destination) return false;
    spdlog::info("Confirmed Fusion Map {:08X} ({} layout, world +{:X}) / Framework {:08X} draw and projection",version[1],build->layout,build->uiWorld,fw[1]);
    return true;
}
void publish(Id sequence,std::vector<Layer> layers,std::vector<Vec> path,bool marker) {
    auto line=std::make_shared<Preview>();
    line->sequence=sequence;
    line->layers=std::move(layers);
    line->path=std::move(path);
    line->marker=marker;
    current.store(std::move(line));
}
void clear() { current.store(nullptr); }
Status status() {
    auto p=current.load();
    if (!p) return {};
    return {p->path.size(),p->frames.load(),p->strips.load()};
}
} // namespace rb::overlay
