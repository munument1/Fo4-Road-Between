#include "TravelPanel.h"
#include <fusionui/Abi.h>
#include <Windows.h>
#include <algorithm>
#include <atomic>
#include <bit>
#include <cmath>
#include <format>
#include <mutex>
#include <utility>
#include <spdlog/spdlog.h>

namespace rb::panel {
namespace {
using namespace rb::travel;
using dashes::Pixel;
using Color=unsigned;
const FUSIONUI_HostApi* host{};
FUSIONUI_ClientId client{};
std::atomic<std::shared_ptr<const View>> visible;
std::atomic<bool> focus{};
std::atomic<float> mouseX{-1},mouseY{-1};
struct Action { Id sequence{},revision{}; Command command{}; };
std::mutex queueLock;
Action queued,painted;
void post(const View& v,Input action,bool mapKey=false) {
    if (action==Input::none) return;
    std::scoped_lock lock(queueLock);
    if (painted.sequence==v.sequence && painted.revision==v.revision &&
        (queued.command.event==Input::none || action==Input::stop))
        queued={v.sequence,v.revision,{action,painted.command.metres,mapKey}};
}

// The verified Fusion Map runs an ImGui 1.92 context in the framework. All
// drawing calls are made in its canvas pass, never on a game or VM thread.
struct Graphics {
    const FUSIONUI_HostApi* (*api)(){};
    void* (*front)(){};
    void* (*font)(){};
    float (*size)(){};
    void (*measure)(Pixel*,const char*,const char*,bool,float){};
    void (*box)(void*,const Pixel&,const Pixel&,Color,float,int){};
    void (*border)(void*,const Pixel&,const Pixel&,Color,float,int,float){};
    void (*line)(void*,const Pixel&,const Pixel&,Color,float){};
    void (*circle)(void*,const Pixel&,float,Color,int){};
    void (*triangle)(void*,const Pixel&,const Pixel&,const Pixel&,Color){};
    void (*text)(void*,void*,float,const Pixel&,Color,const char*,const char*,float,const void*){};
    bool (*pressed)(int,bool){};
    bool (*active)(){};
    void* (*io)(){};
    void (*key)(void*,int,bool){};
    bool resolve(HMODULE lib) {
        auto symbol=[&]<class T>(T& slot,const char* name) {
            slot=std::bit_cast<T>(GetProcAddress(lib,name));
            if (!slot) spdlog::warn("Missing travel interface {}",name);
            return slot!=nullptr;
        };
        return lib &&
            symbol(api,"?HostApiTable@game@fusionui@@YAPEBUFUSIONUI_HostApi@@XZ") &&
            symbol(front,"?GetForegroundDrawList@ImGui@@YAPEAUImDrawList@@XZ") &&
            symbol(font,"?GetFont@ImGui@@YAPEAUImFont@@XZ") &&
            symbol(size,"?GetFontSize@ImGui@@YAMXZ") &&
            symbol(measure,"?CalcTextSize@ImGui@@YA?AUImVec2@@PEBD0_NM@Z") &&
            symbol(box,"?AddRectFilled@ImDrawList@@QEAAXAEBUImVec2@@0IMH@Z") &&
            symbol(border,"?AddRect@ImDrawList@@QEAAXAEBUImVec2@@0IMHM@Z") &&
            symbol(line,"?AddLine@ImDrawList@@QEAAXAEBUImVec2@@0IM@Z") &&
            symbol(circle,"?AddCircleFilled@ImDrawList@@QEAAXAEBUImVec2@@MIH@Z") &&
            symbol(triangle,"?AddTriangleFilled@ImDrawList@@QEAAXAEBUImVec2@@00I@Z") &&
            symbol(text,"?AddText@ImDrawList@@QEAAXPEAUImFont@@MAEBUImVec2@@IPEBD2MPEBUImVec4@@@Z") &&
            symbol(pressed,"?IsKeyPressed@ImGui@@YA_NW4ImGuiKey@@_N@Z") &&
            symbol(active,"?IsAnyItemActive@ImGui@@YA_NXZ") &&
            symbol(io,"?GetIO@ImGui@@YAAEAUImGuiIO@@XZ") &&
            symbol(key,"?AddKeyEvent@ImGuiIO@@QEAAXW4ImGuiKey@@_N@Z");
    }
} gfx;

struct Box {
    float x{},y{},w{},h{};
    bool has(Pixel p) const {return p.x>=x && p.y>=y && p.x<x+w && p.y<y+h;}
};
struct Layout {
    float k,cx,bottom,top;
    Layout(float w,float h,float scale,const View& v) {
        k=std::min({scale,w/1000.f,h/680.f});
        const bool side=v.phase==Phase::choice || v.phase==Phase::result;
        // Keep the Fusion Map footer free for all phases. Encounters use the
        // column between the map title and footer instead of hiding the route.
        cx=side?30*k:w/2;
        if (side) {
            const float height=v.story?(v.phase==Phase::result?366.f:489.f+storyOffset(v)):v.phase==Phase::result?295.f:v.count()==2?363.f:v.count()==4?489.f:424.f;
            if (height>489.f) k=std::min(k,h/(height+191.f));
            top=(h-height*k)*.5f;
            bottom=top+height*k;
        } else {
            bottom=h-111*k;
            top=bottom-k*(v.phase==Phase::preview?70.f:86.f);
        }
    }
    Pixel at(float x,float y) const {return {cx+k*x,top+k*y};}
    Pixel local(float x,float y) const {return {(x-cx)/k,(y-top)/k};}
    static Box choice(int index) {return {15,145.f+69*index,371,61};}
    static float storyOffset(const View& v) {return (v.tale().count-2)*90.f;}
    static Box storyChoice(const View& v,int i) {return {15,160.f+90*i,393,i==v.tale().count?56.f:82.f};}
    static Box storyContinue() {return {147,304,261,45};}
    static Box proceed() {return {141,232,245,45};}
    static Box pause() {return {225,10,140,31};}
    static Box cancel(const View& v) {
        if (v.story && v.phase==Phase::choice) return {279,435+storyOffset(v),129,38};
        if (v.story && v.phase==Phase::result) return {15,304,123,45};
        return v.phase==Phase::choice?Box{275,v.count()==2?308.f:v.count()==4?437.f:372.f,111,37}:
        v.phase==Phase::result?Box{15,232,118,45}:Box{225,47,140,30};}
    static Input hit(const View& v,Pixel p) {
        if (cancel(v).has(p)) return Input::stop;
        if (v.phase==Phase::choice) for (int i=0;i<v.count();++i)
            if (v.choices[i].available && (v.story?storyChoice(v,i):choice(i)).has(p)) return static_cast<Input>(int(Input::first)+i);
        if (v.phase==Phase::result && (v.story?storyContinue():proceed()).has(p)) return Input::accept;
        if (v.phase==Phase::moving && pause().has(p)) return Input::hold;
        return Input::none;
    }
};
Input keyInput(unsigned code) {
    switch (code) {
        case VK_ESCAPE:return Input::stop;
        case VK_RETURN:case 'E':return Input::accept;
        case VK_SPACE:return Input::hold;
        case '1':case VK_NUMPAD1:return Input::first;
        case '2':case VK_NUMPAD2:return Input::second;
        case '3':case VK_NUMPAD3:return Input::third;
        case '4':case VK_NUMPAD4:return Input::fourth;
        case VK_LEFT:case VK_UP:case 'A':return Input::previous;
        case VK_RIGHT:case VK_DOWN:case 'D':return Input::next;
        default:return Input::none;
    }
}
Input padInput(unsigned code) {
    switch (code) {
        case FUSIONUI_PAD_B:return Input::stop;
        case FUSIONUI_PAD_A:return Input::accept;
        case FUSIONUI_PAD_X:return Input::hold;
        case FUSIONUI_PAD_DPAD_LEFT:case FUSIONUI_PAD_DPAD_UP:return Input::previous;
        case FUSIONUI_PAD_DPAD_RIGHT:case FUSIONUI_PAD_DPAD_DOWN:return Input::next;
        default:return Input::none;
    }
}
// Same binding as Fusion Map's OpenMapKey. A covered map can close before
// the next input event reaches the modal. Sample the edge on the map pass
// too, but only while this process owns the foreground window.
using MapBinding=std::pair<int,int>;
MapBinding (*currentHotkey)(const char*,const char*){};
MapBinding binding() {
    return currentHotkey?currentHotkey("FusionMap","OpenMapKey"):MapBinding{'M',0};
}
bool foreground() {
    DWORD pid{};
    auto window=GetForegroundWindow();
    return window && GetWindowThreadProcessId(window,&pid) && pid==GetCurrentProcessId();
}
bool down(int key) {return (GetAsyncKeyState(key)&0x8000)!=0;}
bool modsMatch(int mods) {
    return !mods || (foreground() &&
        mods==((down(VK_SHIFT)?1:0)|(down(VK_CONTROL)?2:0)|(down(VK_MENU)?4:0)));
}
void checkMapKey(const View& v) {
    struct Edge { Id sequence{}; MapBinding key{}; bool armed{}; };
    static thread_local Edge edge;
    if (!focus || v.phase<Phase::moving || v.phase>=Phase::closing || !foreground()) {
        edge={};
        return;
    }
    const auto chord=binding();
    if (edge.sequence!=v.sequence || edge.key!=chord) edge={v.sequence,chord,false};
    const auto [key,mods]=chord;
    if (key<=0 || key>=256) return;
    const bool pressed=down(key) && modsMatch(mods);
    if (std::exchange(edge.armed,!pressed) && pressed) post(v,Input::stop,true);
}
void onFocus(void*,uint32_t active) {focus=active!=0;}
void onFrame(void*,const FUSIONUI_Frame* frame) {
    if (!frame || frame->size<offsetof(FUSIONUI_Frame,eventCount)+sizeof(frame->eventCount) ||
        !frame->focused || (frame->eventCount && !frame->events)) {focus=false;return;}
    focus=true;
    auto v=visible.load();
    if (!v || v->phase==Phase::preview || v->phase>=Phase::closing) return;
    const float w=frame->displayWidth,h=frame->displayHeight;
    if (!(w>0 && h>0)) return;
    const Layout l(w,h,std::clamp(std::min(w/1280,h/720),.65f,6.f),*v);
    const bool mouse=frame->activeDevice==FUSIONUI_DEVICE_KEYBOARD_MOUSE;
    mouseX=mouse?frame->cursorX:-1;
    mouseY=mouse?frame->cursorY:-1;
    for (uint32_t i=0;i<frame->eventCount;++i) {
        const auto& e=frame->events[i];
        if (!e.down) continue;
        if (e.type==FUSIONUI_EV_KEY) {
            const auto [key,mods]=binding();
            if (key>0 && key<256 && e.code==unsigned(key) && modsMatch(mods))
                post(*v,Input::stop,true);
            else post(*v,keyInput(e.code));
        }
        if (e.type==FUSIONUI_EV_PAD_BUTTON) post(*v,padInput(e.code));
        if (e.type==FUSIONUI_EV_MOUSE_BUTTON && e.code==0)
            post(*v,Layout::hit(*v,l.local(frame->cursorX,frame->cursorY)));
    }
}

// ABGR, deliberately distinct from the map's green player marker.
constexpr Color paper=0xffe9f6fa,muted=0xffc1c7bc,gold=0xff81c6eb,ink=0xff191912,
    mint=0xffb9e89e,red=0xff82a7ff,stroke=0xff56594d,slate=0xff2d2f27,shade=0xf8161813;
std::string duration(int minutes,const lang::Text& text) {
    if (minutes<60) return text.format("format.minutes","{min} min",{{"min",std::to_string(minutes)}});
    return text.format("format.hours","{hour}h {min}m",
        {{"hour",std::to_string(minutes/60)},{"min",std::format("{:02}",minutes%60)}});
}
struct Card : Layout {
    const View& v;
    const lang::Text& strings;
    Pixel mouse;
    void* list;
    void* font;
    float size;
    Card(float w,float h,float scale,const View& data) : Layout(w,h,scale,data),v(data),
        strings(data.config.language.map),mouse(local(mouseX,mouseY)),list(gfx.front()),font(gfx.font()),size(gfx.size()) {}
    const char* tr(const char* key,const char* en) const {return strings.get(key,en);}
    void rect(Box b,Color color,float round=0,Color edge=0) const {
        auto a=at(b.x,b.y),z=at(b.x+b.w,b.y+b.h);
        gfx.box(list,a,z,color,round*k,0);
        if (edge) gfx.border(list,a,z,edge,round*k,0,k);
    }
    void line(float x,float y,float x2,float y2,Color color,float thick=1) const {
        gfx.line(list,at(x,y),at(x2,y2),color,k*thick);
    }
    float length(const std::string& text,float px) const {
        Pixel out;
        gfx.measure(&out,text.c_str(),nullptr,false,-1);
        return px*out.x/size;
    }
    void label(float x,float y,const std::string& text,float px,Color color,float span=0,float align=0) const {
        if (text.empty()) return;
        float wide=length(text,px);
        if (span>0 && wide>span) {
            px*=span/wide;
            wide=span;
        }
        auto p=at(x-wide*align,y-px/2);
        p.x=std::round(p.x);p.y=std::round(p.y);
        gfx.text(list,font,px*k,p,color,text.c_str(),nullptr,0,nullptr);
    }
    void button(Box b,const std::string& text,bool primary=false) const {
        const bool hover=focus && b.has(mouse);
        rect(b,hover?paper:primary?gold:slate,3,hover?paper:primary?gold:stroke);
        label(b.x+b.w/2,b.y+b.h/2,text,18,hover || primary?ink:paper,b.w-16,.5f);
    }
    std::string target() const {
        if (v.destination.empty()) return tr("preview.point","Selected point");
        auto title=v.destination;
        for (auto& c:title) if (static_cast<unsigned char>(c)<32) c=' ';
        if (title.size()>30) {
            std::size_t i=30;
            while (i>0 && (title[i]&0xc0)==0x80) --i;
            title.resize(i);title+="...";
        }
        return title;
    }
    void metric(float x,float y,float width,const char* title,const std::string& value) const {
        label(x,y,title,17,muted,width);
        label(x,y+24,value,22,paper,width);
    }
    void preview() const {
        rect({-380,3,760,66},0x70000000,4);
        rect({-380,0,760,66},shade,4,stroke);
        rect({-380,2,4,62},gold,1);
        if (v.config.ride.driving()) {
            badge(at(-348,33),{0,-1},.93f);
            label(-322,20,v.config.ride.mode==Transport::air?tr("preview.direct","DIRECT FLIGHT"):
                tr("preview.road","ROAD ROUTE"),17,gold,136);
            label(-322,43,target(),20,paper,136);
        } else {
            if (v.detourMetres>0)
                label(-367,20,std::format("{}  +{}",tr("preview.detour","WRONG TURN"),distance(v.detourMetres)),17,gold,177);
            else label(-367,20,tr("preview.route","ROUTE"),17,gold);
            label(-367,43,target(),20,paper,172);
        }
        line(-178,12,-178,54,stroke);
        metric(-155,20,106,tr("preview.distance","DISTANCE"),distance(v.total));
        metric(-28,20,110,tr("preview.duration","DURATION"),timeLeft());
        metric(104,20,93,tr("preview.arrival","ARRIVAL"),eta());
        if (v.blocked==Block::none) {
            rect({221,12,141,42},gold,3);
            label(291,33,tr("preview.start","F7    Travel"),20,ink,126,.5f);
        } else {
            rect({200,12,164,42},slate,3,red);
            const char* reason=v.blocked==Block::weight?tr("preview.overweight","Overencumbered"):
                v.blocked==Block::changedRide?tr("preview.changed_vehicle","Ride changed"):
                v.blocked==Block::incompatible?tr("preview.compatibility","Check vehicle build"):
                v.blocked==Block::fastTravel?tr("preview.blocked","Fast travel blocked"):
                v.blocked==Block::combat?tr("preview.combat","In combat"):
                v.blocked==Block::moved?tr("preview.moved","Pick a new route"):tr("preview.unavailable","Unavailable");
            label(282,33,reason,18,red,150,.5f);
        }
    }
    std::string distance(double metres) const {return distanceText(metres,v.config.metric,strings);}
    std::string timeLeft() const {
        if (!v.config.ride.driving()) return duration(v.remaining,strings);
        const int s=v.rideSecondsLeft;
        if (s<60) return strings.format("format.seconds","{sec} sec",{{"sec",std::to_string(s)}});
        if (s<3600) return strings.format("format.minutes_seconds","{min}m {sec}s",
            {{"min",std::to_string(s/60)},{"sec",std::format("{:02}",s%60)}});
        return duration(v.remaining,strings);
    }
    std::string eta() const {
        return std::format("{}{:02}:{:02}",v.config.ride.driving()?"~":"",v.eta/60,v.eta%60);
    }
    void paragraph(float x,float y,const std::string& text,float px,float width,Color color) const {
        // Keep all narrative and action text inside the narrow left column.
        if (length(text,px)<=width) {label(x,y+12,text,px,color,width);return;}
        std::size_t split=0;
        for (auto i=text.find(' ');i!=text.npos;i=text.find(' ',i+1)) {
            if (length(text.substr(0,i),px)>width) break;
            split=i;
        }
        if (!split) {label(x,y+12,text,px,color,width);return;}
        label(x,y,text.substr(0,split),px,color,width);
        label(x,y+24,text.substr(split+1),px,color,width);
    }
    Color accent() const {return v.danger()?red:v.peaceful()?mint:gold;}
    const char* sceneName() const {
        if (!v.identified()) return v.uncertain()?tr("scene.unknown","Unknown group"):tr("scene.unidentified","Unidentified");
        switch (v.scene) {
            case Scene::raider:return tr("scene.raiders","Raiders");
            case Scene::dog:return tr("scene.dogs","Wild dogs");
            case Scene::yaoGuai:return tr("scene.yao_guai","Yao guai");
            case Scene::feral:return tr("scene.ghouls","Feral ghouls");
            case Scene::mutant:return tr("scene.mutants","Super mutants");
            case Scene::gunner:return tr("scene.gunners","Gunners");
            case Scene::brotherhood:return tr("scene.brotherhood","Brotherhood of Steel");
            case Scene::railroad:return tr("scene.railroad","Railroad agents");
            case Scene::institute:return tr("scene.institute","Institute synths");
            case Scene::trapper:return tr("scene.trappers","Trappers");
            case Scene::disciples:return tr("scene.disciples","Disciples");
            case Scene::operators:return tr("scene.operators","Operators");
            case Scene::pack:return tr("scene.pack","The Pack");
            case Scene::rustDevils:return tr("scene.rust_devils","Rust Devils & robot");
            case Scene::mechanist:return tr("scene.mechanist","Mechanist robots");
            case Scene::rogue:return tr("scene.rogue_robots","Rogue robots");
            case Scene::local:return v.localName.empty()?tr("scene.local","Local group"):v.localName.c_str();
            case Scene::merchants:return tr("scene.merchants","Trader and escort");
            case Scene::settlers:return v.shownSize()==1?tr("scene.settler","Settler"):tr("scene.settlers","Settlers");
            case Scene::cart:return tr("scene.cart","A stranded trader");
            case Scene::radio:return tr("scene.radio","A broken radio");
            case Scene::scout:return tr("scene.scout","A lost scout");
            case Scene::vanilla:return tr("scene.vanilla","Explore the area");
            default:return "";
        }
    }
    void progress() const {
        const bool event=v.phase==Phase::choice || v.phase==Phase::result;
        const auto fill=v.paused?muted:accent();
        const float x=event?0.f:-383.f,width=event?(v.story?423.f:401.f):766.f,height=(bottom-top)/k;
        rect({x+2,4,width,height},0x59000000,6);
        rect({x,0,width,height},0xfc191b16,5,stroke);
        rect({x+4,0,width-8,3},stroke);
        const auto lengthPx=(width-8)*float(v.fraction());
        if (lengthPx>0) rect({x+4,0,lengthPx,3},fill);
        gfx.circle(list,at(x+4+lengthPx,1.5f),4.2f*k,fill,16);
        auto percent=std::min(100,int(std::floor(v.fraction()*100)));
        if (event && v.story) {
            const auto& s=v.tale();
            const bool follow=s.followUp || s.needs!=stories::Thread::none;
            label(17,27,std::format("{}   {:02}",follow?tr("road.follow","FOLLOW-UP"):tr("road.title","ON THE ROAD"),v.story),
                16,follow?mint:gold,130);
            label(406,26,s.title.get(strings),22,paper,248,1);
            label(17,56,std::format("{}%    /    {} {}    /    {}    /    {} {}",percent,
                distance(v.total-v.travelled),tr("progress.left","left"),timeLeft(),
                tr("progress.eta","ETA"),eta()),17,muted,389);
            line(16,74,407,74,stroke);
            return;
        }
        if (event) {
            const bool site=v.scene==Scene::vanilla;
            std::string heading=site?tr("progress.site","LOCAL SITE"):v.danger()?tr("progress.danger","DANGER"):
                v.peaceful()?tr("progress.friendly","FRIENDLY"):tr("progress.encounter","ENCOUNTER");
            if (!v.identified()) heading=std::format("{}  {} / {}",tr("special.per","PER"),v.special[1],v.config.identifyPer);
            if (v.shownSize()) heading+=strings.format("format.count","  x{n}",{{"n",std::to_string(v.shownSize())}});
            label(17,27,heading,17,fill,132);
            label(383,26,sceneName(),22,paper,222,1);
            label(17,56,std::format("{}%    /    {} {}    /    {}    /    {} {}",percent,
                distance(v.total-v.travelled),tr("progress.left","left"),timeLeft(),
                tr("progress.eta","ETA"),eta()),17,muted,365);
            line(16,74,385,74,stroke);
            return;
        }
        if (v.landingNotice>0. && v.config.ride.mode==Transport::air) {
            // Draw on the map itself. A HUD notification can be hidden behind it.
            rect({-240,-45,480,36},0xfc191b16,4,stroke);
            label(0,-27,tr("progress.no_landing","No landing site nearby. Continuing flight."),18,gold,450,.5f);
        }
        auto mode=v.paused?tr("progress.paused","PAUSED"):v.phase==Phase::closing?
            (v.stopped?tr("progress.stopping","STOPPING"):v.contact?tr("progress.meet","MEETING"):v.investigate?tr("progress.explore","EXPLORING"):tr("progress.arriving","ARRIVING")):
            v.phase==Phase::arriving?tr("progress.arrived","ARRIVED"):
            v.config.ride.mode==Transport::air?tr("progress.flying","FLYING"):
            v.config.ride.mode==Transport::road?tr("progress.driving","DRIVING"):tr("progress.walking","TRAVELLING");
        if (v.phase==Phase::moving && v.pacePercent!=100) {
            label(-365,23,std::format("{}   {}%",mode,percent),16,fill,139);
            label(-365,43,std::format("{} {:+d}%",tr("road.travel","Travel time"),v.pacePercent-100),15,v.pacePercent<100?mint:red,139);
        } else label(-365,30,std::format("{}   {}%",mode,percent),17,fill,139);
        label(-365,v.pacePercent!=100 && v.phase==Phase::moving?64.f:56.f,target(),19,paper,136);
        line(-211,18,-211,69,stroke);
        metric(-193,30,88,tr("progress.covered","Covered"),distance(v.travelled));
        line(-194,71,-134,71,0xff56c4ff,2.5f);
        metric(-85,30,92,tr("progress.remaining","Remaining"),distance(v.total-v.travelled));
        for (int i=0;i<6;++i) line(-85.f+11*i,71,-79.f+11*i,71,paper,2);
        metric(31,30,91,tr("progress.time_left","Time left"),timeLeft());
        metric(135,30,75,tr("progress.arrival","ETA"),eta());
        if (v.phase==Phase::moving) {
            button(pause(),v.paused?tr("progress.resume","Space   Resume"):tr("progress.pause","Space   Pause"));
            button(cancel(v),tr("progress.cancel","Esc   Stop here"));
        } else if (v.phase==Phase::closing) {
            label(295,42,tr("progress.close","Esc   Close map"),17,gold,140,.5f);
        } else button(cancel(v),tr("progress.cancel","Esc   Stop here"));
    }
    const char* story() const {
        if (v.uncertain()) return tr("story.unknown","You spot a group along the way. You can't tell if they're friendly.");
        if (v.shownSize()==1) return v.danger()?
            tr("story.lone_enemy","You spot a lone enemy up ahead."):
            tr("story.lone_settler","You spot a settler travelling alone.");
        if (v.danger()) return tr("story.hostile","You spot a hostile group along the way.");
        if (v.peaceful()) return tr("story.friendly","You spot a friendly group along the way.");
        switch (v.scene) {
            case Scene::cart:return tr("story.cart","A trader has a cart stuck in the mud and knows the road well.");
            case Scene::radio:return tr("story.radio","A scavenger offers you a broken radio. It might pick up local chatter.");
            case Scene::scout:return tr("story.scout","A lost scout points to faded trail marks. You could look for tracks together.");
            case Scene::vanilla:
                if (v.base==0x2e503) return tr("story.road","Travellers pass through this stretch of road. Stop and take a look?");
                if (v.base==0x2e504) return tr("story.camp","There is a camping spot nearby. Is anyone staying there?");
                if (v.base==0x2e505) return tr("story.roadside","Something may have been left by the roadside. Stop to search the area?");
                return tr("story.explore","There is a chance of a local encounter up ahead. Stop to explore?");
            default:return "";
        }
    }
    const char* option(int index) const {
        if (v.scene==Scene::vanilla) return index==0?tr("action.investigate","Investigate"):tr("action.leave_site","Pass by");
        if (v.friendlyWalk()) return index==0?tr("action.meet","Approach"):tr("action.walk_past","Pass by");
        if (v.roadGroup()) return index==0?tr("action.drive_past","Drive past"):tr("action.park","Stop and meet");
        if (v.group()) {
            if (index==3) return tr("action.meet","Approach");
            if (!index) return tr("action.sneak","Sneak past");
            return index==1?tr("action.avoid","Detour"):tr("action.strike","Strike first");
        }
        if (index==1) return tr("action.ask","Ask for tips");
        if (index==2) return tr("action.pass","Pass by");
        if (v.scene==Scene::cart) return tr("action.push","Push the cart");
        if (v.scene==Scene::radio) return tr("action.fix","Fix the radio");
        return tr("action.track","Read the trail");
    }
    std::string cost(int i) const {
        if (v.scene==Scene::vanilla)
            return i==0?tr("effect.search","End journey and resume here"):
                tr("effect.skip","Continue on the map");
        if (v.friendlyWalk()) return i==0?tr("effect.meet_peace","Meet them here in peace"):
            tr("road.pass","Pass without a delay");
        if (v.roadGroup()) {
            if (i==0) return tr("effect.drive_past","Keep driving without a delay");
            if (v.uncertain()) return tr("effect.park_unknown","Meet them here  /  Risk of combat");
            return v.danger()?tr("effect.park_fight","Stop here and face them in combat"):
                tr("effect.park_peace","Meet them here in peace");
        }
        if (v.shownSize()==1 && i==2) return tr("effect.lone_strike","Starts combat  /  Hit for 35%");
        if (v.group() && i==2) return v.peaceful()?
            tr("effect.friendly_strike","Turns them hostile  /  Hit leader for 35%"):
            tr("effect.hostile_strike","Starts combat  /  Hit leader for 35%");
        if (v.group() && i==3) return v.uncertain()?
            tr("effect.meet_unknown","Meet them here  /  Risk of combat"):
            v.danger()?tr("effect.meet_fight","Fight without an opening hit"):
                tr("effect.meet_peace","Meet them here in peace");
        auto o=v.choices[i];
        if (o.stat<0) return tr("effect.no_delay","No delay");
        auto delay="+"+duration(o.minutes,strings);
        if (v.group()) {
            if (i==0) return delay+(v.danger()?tr("effect.fight_close","  /  On failure, fight up close"):
                tr("effect.meet_close","  /  On failure, meet up close"));
            const auto extra=duration(failedDetourMinutes,strings);
            return delay+(v.danger()?strings.format("format.detour_fight","  /  On failure, fight and +{delay}",{{"delay",extra}}):
                strings.format("format.detour_meet","  /  On failure, meet and +{delay}",{{"delay",extra}}));
        }
        return delay+(i==0?tr("effect.bonus_25","  /  Next check +25 pts"):
                           tr("effect.bonus_15","  /  Next check +15 pts"));
    }
    void storyBody(const std::string& text) const {
        // Three balanced lines in the same left column. Measure with the actual
        // Fusion font. Keep unbroken Unicode words intact in custom translations.
        std::array<std::string,3> lines;
        int atLine=0;
        float px=19.f;
        for (;px>=15.f;px-=1.f) {
            lines={};
            atLine=0;
            for (std::size_t start=0;start<text.size();) {
                const auto end=text.find(' ',start);
                const auto word=text.substr(start,end-start);
                auto& part=lines[atLine];
                if (atLine<2 && !part.empty() && length(part+" "+word,px)>388.f)
                    lines[++atLine]=word;
                else {
                    if (!part.empty()) part+=" ";
                    part+=word;
                }
                if (end==text.npos) break;
                start=end+1;
            }
            if (std::ranges::all_of(lines,[&](const auto& l){return length(l,px)<=388.f;})) break;
        }
        for (int i=0;i<=atLine;++i) label(17,116.f-11.f*atLine+22.f*i,lines[i],std::max(15.f,px),paper,388);
    }
    std::string goods(stories::Goods item,int sign=1) const {
        return std::format("{:+d} {}",item.count*sign,stories::itemName(item.item,strings));
    }
    std::string extraText(const stories::Extras& e) const {
        std::string out;
        if (e.equip) out=tr("road.equip","Equip gear");
        for (const auto& d:e.drain) if (d.amount) {
            if (!out.empty()) out+="  ";
            const auto* name=d.resource==stories::Resource::health?tr("road.hp","HP"):
                d.resource==stories::Resource::ap?tr("road.ap","AP"):tr("road.resource","AV");
            out+=std::format("-{} {}",d.amount,name);
        }
        return out;
    }
    std::string benefits(const stories::Effect& effect,int rate) const {
        std::string out;
        const auto append=[&](const std::string& s){if (!out.empty()) out+="  /  ";out+=s;};
        if (effect.gain.count) append(goods(effect.gain));
        if (effect.bonus) append(std::format("{} +{}%p",tr("road.check","Next roll"),effect.bonus));
        if (effect.shortcut || effect.pace) append(std::format("{} {}%",
            effect.shortcut?tr("road.short","Shortcut"):tr("road.pace","Time left"),rate));
        if (v.config.tales.follow && (effect.opens!=stories::Thread::none || effect.leadsTo)) append(tr("road.opens","New lead"));
        if (effect.fight) append(tr("road.combat","Combat on confirm"));
        return out;
    }
    void storyOptions() const {
        const auto& s=v.tale();
        storyBody(s.prompt.get(strings));
        const char* names[]={tr("special.str","STR"),tr("special.per","PER"),tr("special.end","END"),
            tr("special.cha","CHA"),tr("special.int","INT"),tr("special.agi","AGI"),tr("special.lck","LCK")};
        for (int i=0;i<v.count();++i) {
            const auto box=storyChoice(v,i);
            const auto& o=v.choices[i];
            const bool hot=o.available && focus && box.has(mouse);
            const bool selected=o.available && (i==v.selected || hot);
            const auto tone=!o.available?muted:paper;
            rect(box,hot?0xff39443e:o.available?slate:ink,4,selected?gold:stroke);
            rect({box.x+10,box.y+(box.h-32.f)/2,31,32},selected?gold:stroke,2);
            label(box.x+25.5f,box.y+box.h/2,std::to_string(i+1),19,selected?ink:paper,24,.5f);
            const float x=box.x+53,right=box.x+box.w-12;
            if (i==s.count) {
                label(x,box.y+28,tr("action.pass","Pass by"),20,tone,140);
                label(right,box.y+28,tr("road.pass","Pass without a delay"),16,muted,180,1);
                continue;
            }
            const auto& a=s.actions[i];
            label(x,box.y+17,a.label.get(strings),20,tone,204);
            if (o.stat>=0) label(right,box.y+17,std::format("{} {}   {}%",names[o.stat],v.special[o.stat],o.chance),
                17,!o.available?muted:o.chance>=65?mint:gold,113,1);
            const auto fee=a.cost;
            auto cost=fee.count?std::format("{}  /  {} {}",goods(fee,-1),tr("road.have","Have"),
                std::max(0LL,static_cast<long long>(v.exchange.stock[fee.index()])+v.exchange.delta[fee.index()])):tr("road.free","No cost");
            if (!o.available) cost=std::string(tr("road.need","Need"))+" "+(fee.count?cost.substr(1):cost);
            const auto time="+"+duration(o.minutes,strings);
            label(x,box.y+41,cost,16,o.available?muted:red,230);
            label(right,box.y+41,time,16,muted,92,1);
            auto gain=benefits(a.win,o.afterRate);
            if (!a.win.extras.empty()) {
                const auto extra=extraText(a.win.extras);
                gain=gain.empty()?extra:extra+"  /  "+gain;
            }
            const auto preview=gain.empty()?tr("road.no_bonus","No extra benefit"):
                std::string(o.stat>=0?tr("road.choice","On success"):tr("road.gain","Reward"))+"  "+gain;
            const bool risk=a.lose.fight || !a.lose.extras.empty();
            label(x,box.y+64,preview,16,!o.available?muted:a.win.extras.drain[0].amount?red:mint,risk?208.f:326.f);
            if (risk) label(right,box.y+64,a.lose.fight?tr("road.risk","Fail = fight"):
                tr("road.trap","Fail = trap"),16,red,115,1);
        }
        label(17,415+storyOffset(v),tr("road.settle","Settled on arrival or stop"),16,muted,389);
        if (v.bonus) label(17,453+storyOffset(v),std::format("{}  +{}%p",tr("hint.bonus","Tip bonus included"),v.bonus),17,mint,250);
        else label(17,453+storyOffset(v),tr("hint.keys","Press a number or click"),17,muted,250);
        button(cancel(v),tr("hint.cancel","Esc  Stop here"));
    }
    void storyResult() const {
        const auto& s=v.tale();
        const auto* a=v.selected<s.count?&s.actions[v.selected]:nullptr;
        storyBody(!a?tr("outcome.pass","You keep moving."):(v.won?a->success:a->failure).get(strings));
        rect({15,161,393,103},slate,4);
        label(28,182,a?a->label.get(strings):tr("action.pass","Pass by"),20,paper,220);
        const auto* result=!a?tr("outcome.skipped","Skipped"):!v.lastRoll?tr("road.done","Done"):
            v.won?tr("outcome.success","Success"):tr("outcome.failure","Failed");
        label(395,182,result,18,v.won?mint:red,134,1);
        auto line=v.delay?"+"+duration(v.delay,strings):tr("outcome.no_delay","No delay");
        if (a && a->cost.count) line+="  /  "+goods(a->cost,-1);
        label(28,211,line,16,muted,219);
        if (v.lastRoll) label(395,211,std::format("{}  {} / {}",tr("outcome.roll","Roll"),v.lastRoll,
            v.choices[v.selected].chance),16,muted,139,1);
        auto notes=benefits(v.effect,v.pacePercent);
        if (notes.empty() && !v.effect.extras.empty()) notes=tr("road.settle","Settled on arrival or stop");
        label(28,239,!a?tr("road.pass","Pass without a delay"):
            notes.empty()?tr("road.no_bonus","No extra benefit"):notes,17,
            v.battle || v.effect.pace>0?red:notes.empty()?muted:mint,367);
        if (!v.effect.extras.empty()) label(16,284,extraText(v.effect.extras),16,
            v.effect.extras.drain[0].amount?red:mint,390);
        else label(16,284,v.bonus && !v.effect.bonus?std::format("{}   +{}%p",tr("road.check","Next roll"),v.bonus):
            !v.exchange.empty()?tr("road.settle","Settled on arrival or stop"):
            std::format("{}   {}%",tr("road.travel","Travel time"),v.pacePercent),16,muted,390);
        button(cancel(v),tr("outcome.cancel","Esc  Stop here"));
        button(storyContinue(),v.battle?tr("outcome.fight","Enter    Start combat"):
            tr("outcome.continue","Enter    Continue"),true);
    }
    void encounter() const {
        if (v.story) {storyOptions();return;}
        paragraph(17,97,story(),20,367,paper);
        const char* names[]={tr("special.str","STR"),tr("special.per","PER"),tr("special.end","END"),tr("special.cha","CHA"),tr("special.int","INT"),tr("special.agi","AGI"),tr("special.lck","LCK")};
        for (int i=0;i<v.count();++i) {
            auto b=choice(i);
            auto o=v.choices[i];
            const bool hot=focus && b.has(mouse);
            const bool selected=i==v.selected || hot;
            rect(b,hot?0xff39443e:slate,4,selected?gold:stroke);
            rect({b.x+10,b.y+14,31,32},selected?gold:stroke,2);
            label(b.x+25.5f,b.y+30,std::to_string(i+1),19,selected?ink:paper,24,.5f);
            const bool drivePast=v.roadGroup() && i==0;
            label(b.x+54,b.y+19,option(i),21,paper,drivePast?225:o.stat<0?b.w-70:174);
            if (drivePast) label(b.x+b.w-14,b.y+19,"100%",19,mint,65,1);
            if (o.stat>=0) label(b.x+b.w-14,b.y+19,std::format("{} {}    {}%",names[o.stat],v.special[o.stat],o.chance),
                19,o.chance>=65?mint:gold,120,1);
            label(b.x+54,b.y+43,cost(i),17,muted,b.w-66);
        }
        if (v.scene==Scene::vanilla)
            paragraph(17,313,tr("hint.no_guarantee","An event is not guaranteed."),16,245,gold);
        else if (v.bonus>0 && !v.roadGroup() && !v.friendlyWalk())
            label(17,cancel(v).y+18,std::format("{}  +{}%p",tr("hint.bonus","Tip bonus included"),v.bonus),17,mint,245);
        else
            label(17,cancel(v).y+18,tr("hint.keys","Press a number or click"),17,muted,245);
        button(cancel(v),tr("hint.cancel","Esc  Stop here"));
    }
    void result() const {
        if (v.story) {storyResult();return;}
        const char* msg;
        if (v.group() && v.selected==2) {
            if (v.shownSize()==1) msg=v.firstStrike?
                tr("outcome.lone_hit","Your strike costs them 35% health. Combat begins."):
                tr("outcome.lone_miss","Your strike misses. Combat begins.");
            else if (v.firstStrike) msg=tr("outcome.hit","Your strike costs the leader 35% health. The whole group will fight.");
            else msg=tr("outcome.miss","Your strike misses. The whole group will fight.");
        } else if (v.spotted()) {
            if (v.danger()) msg=tr("outcome.spotted_fight","They spot you at close range. Be ready to fight.");
            else if (v.peaceful()) msg=tr("outcome.spotted_peace","They spot you up close. You meet them in peace.");
            else msg=tr("outcome.spotted_unknown","They spot you up close. If they're hostile, be ready to fight.");
        } else if (v.lost()) {
            if (v.danger()) msg=tr("outcome.lost_fight","You lose 5 more minutes and run into trouble. Prepare to fight.");
            else if (v.peaceful()) msg=tr("outcome.lost_peace","You lose 5 more minutes and meet a friendly face.");
            else msg=tr("outcome.lost_unknown","You lose 5 more minutes and meet the group. They may be hostile.");
        } else if (v.contact) {
            if (v.uncertain()) msg=tr("outcome.face_unknown","Meet the group here. If they're hostile, be ready for a fight.");
            else if (v.roadGroup() && v.danger()) msg=tr("outcome.park_fight","You stop to face the enemy. Combat will begin here.");
            else if (v.danger()) msg=tr("outcome.face_fight","You face the enemy. Combat starts here without an opening hit.");
            else msg=tr("outcome.face_peace","You stop here to meet them in peace.");
        } else if (v.group()) msg=v.selected==0?
            tr("outcome.sneak","You slip by unseen."):
            tr("outcome.avoid","You take a detour to avoid them.");
        else if (!v.lastRoll) msg=tr("outcome.pass","You keep moving.");
        else if (v.won) msg=tr("outcome.intel","You learn what lies ahead. The next check on this trip gets a bonus.");
        else msg=tr("outcome.no_luck","No luck. You lose another three minutes.");
        paragraph(17,102,msg,20,366,paper);
        rect({15,153,371,61},slate,4);
        label(28,172,option(v.selected),19,paper,178);
        const auto result=!v.lastRoll?(v.contact?tr("outcome.no_check","No check"):tr("outcome.skipped","Skipped")):v.won?tr("outcome.success","Success"):tr("outcome.failure","Failed");
        label(371,172,result,19,v.won?mint:red,150,1);
        if (v.lastRoll) label(28,197,std::format("{}   {} / {}",tr("outcome.roll","Roll"),v.lastRoll,
            v.choices[v.selected].chance),16,muted,160);
        auto effect=v.delay?"+"+duration(v.delay,strings):tr("outcome.no_delay","No delay");
        if (v.lastRoll && v.bonus && !v.roadGroup()) effect+=strings.format("format.bonus","    +{points} pts",{{"points",std::to_string(v.bonus)}});
        label(371,197,effect,16,muted,174,1);
        button(cancel(v),tr("outcome.cancel","Esc  Stop here"));
        button(proceed(),v.contact && !v.shownBattle()?tr("outcome.meet","Enter    Approach"):
            v.contact?tr("outcome.fight","Enter    Start combat"):
            tr("outcome.continue","Enter    Continue"),true);
    }
    void badge(Pixel p,Pixel dir,float scale=1.f) const {
        const float len=std::hypot(dir.x,dir.y),s=k*scale;
        float dx=0,dy=-1;
        if (len>.01f && std::isfinite(len)) {dx=dir.x/len;dy=dir.y/len;}
        const auto pt=[&](float forward,float right) {
            return Pixel{p.x+s*(dx*forward-dy*right),p.y+s*(dy*forward+dx*right)};
        };
        const auto quad=[&](Pixel a,Pixel b,Pixel c,Pixel d,Color color) {
            gfx.triangle(list,a,b,c,color);
            gfx.triangle(list,a,c,d,color);
        };
        gfx.circle(list,p,21*s,0x88000000,40);
        gfx.circle(list,p,19*s,gold,40);
        gfx.circle(list,p,17*s,ink,40);
        if (v.config.ride.mode==Transport::air) {
            gfx.line(list,pt(-10,0),pt(11,0),paper,3.9f*s);
            gfx.circle(list,pt(11,0),2*s,paper,12);
            for (float sign:{-1.f,1.f}) {
                quad(pt(6,0),pt(-1,sign*13),pt(-4,sign*13),pt(0,0),paper);
                quad(pt(-6,0),pt(-10,sign*5),pt(-12,sign*5),pt(-10,0),paper);
            }
        } else {
            quad(pt(11,-5),pt(11,5),pt(-11,5),pt(-11,-5),paper);
            quad(pt(9,-6),pt(9,6),pt(-9,6),pt(-9,-6),paper);
            quad(pt(6,-4.8f),pt(6,4.8f),pt(2,3.6f),pt(2,-3.6f),ink);
            quad(pt(-5,-3.5f),pt(-5,3.5f),pt(-8,4.6f),pt(-8,-4.6f),ink);
            for (float sign:{-1.f,1.f}) {
                gfx.line(list,pt(3,sign*5),pt(2,sign*8),paper,2*s);
                gfx.line(list,pt(0,sign*4.6f),pt(-4,sign*4.6f),ink,1.3f*s);
                gfx.line(list,pt(-10,sign*2),pt(-10,sign*4.6f),red,2*s);
            }
        }
        gfx.triangle(list,pt(23,0),pt(16,5),pt(16,-5),gold);
    }
    void traveler(Pixel p,Pixel dir) const {
        if (!std::isfinite(p.x) || !std::isfinite(p.y)) return;
        if (v.config.ride.driving()) {badge(p,dir);return;}
        const auto len=std::hypot(dir.x,dir.y);
        float x=0,y=-1;
        if (len>.01 && std::isfinite(len)) { x=dir.x/len;y=dir.y/len; }
        const Color color=accent();
        const auto point=[&](float a,float b){return Pixel{p.x+k*(a*x-b*y),p.y+k*(a*y+b*x)};};
        gfx.circle(list,p,17*k,0x50000000,32);
        gfx.circle(list,p,12*k,ink,32);
        gfx.triangle(list,point(18,0),point(5,9),point(5,-9),ink);
        gfx.circle(list,p,9*k,color,32);
        gfx.triangle(list,point(14,0),point(5,6),point(5,-6),color);
        gfx.circle(list,p,5*k,ink,24);
        gfx.circle(list,p,2.6f*k,paper,18);
    }
    void cursor() const {
        if (!focus || mouse.x<-cx/k || mouse.y*k<-top) return;
        auto a=at(mouse.x,mouse.y);
        gfx.triangle(list,a,at(mouse.x+4,mouse.y+23),at(mouse.x+16,mouse.y+15),ink);
        gfx.triangle(list,at(mouse.x+2,mouse.y+4),at(mouse.x+5,mouse.y+20),at(mouse.x+13,mouse.y+15),paper);
    }
};
} // namespace

bool install() {
    if (client) return true;
    if (!gfx.resolve(GetModuleHandleW(L"FusionFramework.dll"))) return false;
    currentHotkey=std::bit_cast<decltype(currentHotkey)>(GetProcAddress(GetModuleHandleW(L"FusionFramework.dll"),
        "?CurrentHotkey@keys@fusionui@@YA?AU?$pair@HH@std@@PEBD0@Z"));
    host=gfx.api();
    if (!host || host->abiVersion!=FUSIONUI_ABI_VERSION || !FUSIONUI_HOST_HAS(host,openOver) ||
        !host->registerClient || !host->isOpen || !host->openOver || !host->close) return false;
    FUSIONUI_ClientDesc desc{};
    desc.size=sizeof(desc);desc.name="RoadsBetweenFO4";desc.kind=FUSIONUI_KIND_MODAL;
    desc.flags=FUSIONUI_FLAG_PAUSES_GAME;
    desc.render=onFrame;desc.focusChanged=onFocus;
    client=host->registerClient(&desc);
    return client!=0;
}
Id id() {return client;}
bool opened() {return client && host->isOpen(client);}
bool open() {return client && !opened() && host->openOver(client);}
bool focused() {return focus;}
void close() {
    if (opened()) host->close(client);
    mouseX=mouseY=-1;
    focus=false;
}
void publish(const View& v) {visible.store(std::make_shared<const View>(v));}
void clear() {
    visible.store(nullptr);
    std::scoped_lock lock(queueLock);
    queued=painted={};
}
std::shared_ptr<const View> snapshot(Id sequence) {
    auto v=visible.load();
    if (v && v->sequence==sequence) return v;
    return {};
}
Command take(const View& v) {
    std::scoped_lock lock(queueLock);
    const auto a=queued;queued={};
    return a.sequence==v.sequence && a.revision==v.revision?a.command:Command{};
}
void draw(const View& v,float w,float h,float scale,Pixel p,Pixel dir) {
    Card card(w,h,scale,v);
    if (!card.list || !card.font || !(card.size>0)) return;
    {
        std::scoped_lock lock(queueLock);
        painted={v.sequence,v.revision,{Input::none,v.travelled,false}};
    }
    checkMapKey(v);
    static thread_local unsigned closeFrames=0;
    if (v.phase!=Phase::closing) closeFrames=0;
    if (v.phase==Phase::preview) {
        if (v.config.ride.driving()) card.traveler(p,dir);
        card.preview();
        constexpr int f7=578;
        if (!gfx.active() && gfx.pressed(f7,false)) post(v,Input::start);
        return;
    }
    card.traveler(p,dir);
    card.progress();
    if (v.phase==Phase::choice) card.encounter();
    if (v.phase==Phase::result) card.result();
    card.cursor();
    // The v1 map message has no close operation. Ask only this map context
    // to go back once after giving it focus. Never send keyboard input to Windows.
    if (v.phase==Phase::closing && ++closeFrames==5 && !gfx.active()) {
        if (auto* io=gfx.io()) {
            constexpr int escape=526;
            gfx.key(io,escape,true);
            gfx.key(io,escape,false);
        }
    }
}
} // namespace rb::panel
