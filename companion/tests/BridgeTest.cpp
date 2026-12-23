// Loads the released RoadsBetweenFramework.dll and drives its own scenario
// loader and condition code, before and after the bridge is installed.
// Structures come from the Fusion Map edition 1.3.0, which shares this code.
#include "Bridge.h"
#include "ScenarioPacks.h"
#include <nlohmann/json.hpp>
#include <Windows.h>
#include <algorithm>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <stdexcept>

namespace fs=std::filesystem;
using namespace rb;
using namespace rb::travel::stories;
using Json=nlohmann::json;
namespace {
static_assert(sizeof(Story)==1000 && offsetof(Story,key)==0x390 && offsetof(Story,requiresPlayer)==0x3A4);
using Load=std::shared_ptr<const Library>(*)(const fs::path&,const Prefixes&,Log,Cancel,bool);
using Qualify=void(*)(void* session,const void* rules,const void* account);
using PerkCheck=bool(*)(const void*,Id);
using Names=std::set<std::string,std::less<>>;
void require(bool ok,const std::string& what) {if (!ok) throw std::runtime_error(what);}
using People=std::vector<Id>;
std::optional<People> party;
int asked{};
std::optional<bool> following(std::span<const Id> who) {
    ++asked;
    if (!party) return {};
    return who.empty()?!party->empty():std::ranges::any_of(who,[](Id id) {return std::ranges::contains(*party,id);});
}
constexpr Id dogmeat=0x1D15C,piper=0x2F1E,preston=0x19FD9;
std::byte* image{};
fs::path work;
const Prefixes files{{"fallout4.esm",0},{"kit.esp",0x65000000},{"small.esl",0xFE012000}};

struct Result {std::shared_ptr<const Library> library;std::string log;};
Result load(const fs::path& folder) {
    Result r;
    r.library=reinterpret_cast<Load>(image+0x842B0)(folder,files,[&](const std::string& s){r.log+=s+"\n";},{},false);
    require(bool(r.library),"no library");
    return r;
}
fs::path folder(const char* name,std::initializer_list<std::pair<const char*,std::string>> packs) {
    const auto dir=work/name;
    fs::create_directories(dir);
    for (const auto& [file,text]:packs) std::ofstream(dir/file,std::ios::binary)<<text;
    return dir;
}
std::string read(const fs::path& p) {
    std::ifstream in(p,std::ios::binary);
    require(bool(in),"cannot read "+p.string());
    return {std::istreambuf_iterator<char>(in),{}};
}
// The framework's Backpack without a player. Real perks are absent unless granted here.
void* table[10]{};
bool grantPerk(const void* self,Id id) {
    if (id==0x123 || id==0x6500001A) return true;
    return reinterpret_cast<PerkCheck*>(image+0xD3130)[3](self,id);
}
bool grantKeyword(const void*,Id id) {return id==0x456;}
// Only the fields Session::qualify reads, at the framework's own offsets.
Names qualify(const std::shared_ptr<const Library>& library,std::optional<People> now) {
    party=std::move(now);
    alignas(16) std::byte rules[0x100]{},session[0x400]{};
    const Library* raw=library.get();
    rules[0]=rules[0x18]=std::byte{1};
    std::memcpy(rules+8,&raw,sizeof(raw));
    std::memcpy(table,image+0xD3130,sizeof(table));
    table[3]=reinterpret_cast<void*>(&grantPerk);
    table[4]=reinterpret_cast<void*>(&grantKeyword);
    struct {void** vtable;void* player;} account{table,nullptr};
    auto* names=new(session+0x1E0) Names;
    reinterpret_cast<Qualify>(image+0x76E60)(session,rules,&account);
    auto out=*names;
    names->~Names();
    return out;
}
Json pack(const Json& conditions) {
    auto j=Json::parse(R"({"schemaVersion":1,"id":"t","stories":[{"id":"s","title":"T","text":"Text",
        "actions":[{"label":"Go","win":{"text":"Done"}}]}]})");
    j["stories"][0].update(conditions);
    return j;
}
Json list(int count,const char* file) {
    auto out=Json::array();
    for (int i=0;i<count;++i) out.push_back(std::format("{}|{:X}",file,0x800+i));
    return out;
}
void run(const wchar_t* dll,const wchar_t* docs,const wchar_t* temp) {
    work=fs::path(temp)/"packs";
    fs::remove_all(work);
    const auto module=LoadLibraryW(dll);
    require(module!=nullptr,"RoadsBetweenFramework.dll did not load, error "+std::to_string(GetLastError()));
    image=reinterpret_cast<std::byte*>(module);
    const auto trial=folder("trial",{{"trial.json",read(fs::path(docs)/"CompanionTrial.json")}});
    const auto old=folder("old",{{"a.json",read(fs::path(docs)/"FieldTrial.json")},
        {"b.json",read(fs::path(docs)/"ModTrap.json")},{"c.json",read(fs::path(docs)/"QuickStart.json")},
        {"d.json",pack({{"requiresPerks",{"Fallout4.esm|123"}},{"requiresKeywords",{"Fallout4.esm|456"}}}).dump()}});
    const auto before=load(old),refused=load(trial);
    require(refused.library->rejected==1 && refused.library->stories.empty(),"0.6.0 alone must refuse the field");
    std::printf("0.6.0 alone: %s",refused.log.c_str());

    using rbf::companion::install;
    require(install(nullptr,following)!=nullptr,"missing framework");
    require(install(GetModuleHandleW(L"kernel32.dll"),following)!=nullptr,"wrong module");
    for (const std::size_t at:{0x7DFCB,0xD3148,0x76CDE,0x82CF0}) {
        DWORD protection{};
        VirtualProtect(image+at,1,PAGE_EXECUTE_READWRITE,&protection);
        image[at]^=std::byte{4};
        const auto* reason=install(module,following);
        image[at]^=std::byte{4};
        VirtualProtect(image+at,1,protection,&protection);
        require(reason!=nullptr,"accepted a changed framework");
    }
    if (const auto* reason=install(module,following)) throw std::runtime_error(reason);
    require(install(module,following)!=nullptr,"installed twice");
    std::puts("PASS refuses a missing, different or changed framework and a second install");

    const auto after=load(old);
    require(after.log==before.log && after.library->stories.size()==before.library->stories.size(),"existing packs changed");
    for (std::size_t i=0;i<after.library->stories.size();++i) {
        const auto &a=after.library->stories[i],&b=before.library->stories[i];
        require(std::string(a.key)==b.key && a.requiresPlayer.perks==b.requiresPlayer.perks &&
            a.requiresPlayer.keywords==b.requiresPlayer.keywords && a.requiresPlayer.missing==b.requiresPlayer.missing &&
            a.count==b.count && a.weight==b.weight && a.cooldown==b.cooldown,"existing story changed");
    }
    asked=0;
    require(qualify(after.library,People{piper})==qualify(after.library,{}) && !asked,"existing stories must not ask");
    require(qualify(after.library,{}).contains("t/s"),"ordinary perk and keyword conditions");
    std::printf("PASS %zu stories from existing packs load and qualify as before\n",after.library->stories.size());

    const auto now=load(trial);
    require(!now.library->rejected && now.library->stories.size()==3,"trial pack: "+now.log);
    const std::string with="rb-companion-trial/second-pair-of-hands",alone="rb-companion-trial/only-your-footsteps",
        dog="rb-companion-trial/wet-nose";
    require(qualify(now.library,People{piper})==Names{with},"with a companion");
    require(qualify(now.library,People{piper,dogmeat})==Names{with,dog},"with Dogmeat");
    require(qualify(now.library,People{})==Names{alone},"alone");
    require(qualify(now.library,{}).empty(),"unknown state hides all");
    std::puts("PASS required, none, named and unknown companion states through the framework's departure check");

    auto one=[&](const char* name,const Json& conditions) {
        return load(folder(name,{{"p.json",pack(conditions).dump()}}));
    };
    auto both=[&](const Result& r,bool expected,const char* what) {
        require(!r.library->rejected && r.library->stories.size()==1,std::string(what)+": "+r.log);
        require(qualify(r.library,People{piper}).empty()!=expected && qualify(r.library,People{}).empty(),what);
    };
    both(one("perk",{{"companion","required"},{"requiresPerks",{"Fallout4.esm|123","Kit.esp|1A"}}}),true,"perks and companion");
    both(one("noperk",{{"companion","required"},{"requiresPerks",{"Fallout4.esm|124"}}}),false,"missing perk still blocks");
    both(one("keyword",{{"companion","required"},{"requiresKeywords",{"Fallout4.esm|456"}}}),true,"keyword and companion");
    both(one("nokeyword",{{"companion","required"},{"requiresKeywords",list(8,"Fallout4.esm")}}),false,"8 keywords and companion");
    both(one("absent",{{"companion","required"},{"requiresPerks",{"Absent.esp|1"}}}),false,"missing plugin still blocks");
    both(one("seven",{{"companion","required"},{"requiresPerks",list(7,"Fallout4.esm")}}),false,"7 perks and companion");
    both(one("named",{{"companion","Fallout4.esm|2F1E"},{"requiresPerks",{"Fallout4.esm|123"}}}),true,"perk and named companion");
    both(one("namedabsent",{{"companion","Fallout4.esm|2F1E"},{"requiresPerks",{"Absent.esp|1"}}}),false,
         "a named companion must not hide a missing perk plugin");
    std::puts("PASS combined with perks, keywords and missing plugins");

    auto who=[&](const char* name,const Json& value,const People& present) {
        const auto r=one(name,{{"companion",value}});
        require(!r.library->rejected && r.library->stories.size()==1,std::string(name)+": "+r.log);
        return !qualify(r.library,present).empty();
    };
    const Json pair={"Fallout4.esm|002F1E","FALLOUT4.esm|19fd9"},mixed={"Absent.esp|800","Fallout4.esm|2F1E"};
    require(who("pair",pair,{preston}) && who("pair",pair,{piper}) && who("pair",pair,{dogmeat,preston}) &&
        !who("pair",pair,{dogmeat}) && !who("pair",pair,{}),"any one of a list");
    require(who("mixed",mixed,{piper}) && !who("mixed",mixed,{0x800}) && !who("gone","Absent.esp|800",{piper,0x800}) &&
        who("light","Small.esl|801",{0xFE012801}) && who("mod","Kit.esp|801",{0x65000801}),"absent, light and mod plugins");
    // Two lists in one library must stay apart, also after the packs are read again.
    auto two=pack({{"companion","Fallout4.esm|1D15C"}});
    two["stories"].push_back(two["stories"][0]);
    two["stories"][1]["id"]="u";
    two["stories"][1]["companion"]=pair;
    for (int i=0;i<2;++i) {
        const auto r=load(folder("two",{{"p.json",two.dump()}}));
        require(qualify(r.library,People{dogmeat})==Names{"t/s"} && qualify(r.library,People{preston})==Names{"t/u"},"separate lists");
    }
    std::puts("PASS named companions: one, any of a list, absent, light and mod plugins, separate lists and reload");

    auto bad=[&](const char* name,const std::string& text,const char* reason) {
        const auto r=load(folder(name,{{"p.json",text},{"q.json",read(fs::path(docs)/"QuickStart.json")}}));
        require(r.library->rejected==1 && r.library->stories.size()==1 && r.log.contains(reason),std::string(name)+": "+r.log);
        std::printf("  %s",r.log.substr(0,r.log.find('\n')+1).c_str());
    };
    bad("bool",pack({{"companion",true}}).dump(),"companion must be");
    bad("word",pack({{"companion","any"}}).dump(),"companion must be");
    bad("null",pack({{"companion",nullptr}}).dump(),"companion must be");
    bad("eight",pack({{"companion","none"},{"requiresPerks",list(8,"Fallout4.esm")}}).dump(),"at most 7");
    bad("empty",pack({{"companion",Json::array()}}).dump(),"companion must be");
    bad("nine",pack({{"companion",list(9,"Fallout4.esm")}}).dump(),"companion must be");
    bad("mix",pack({{"companion",Json::array({"required"})}}).dump(),"companion must be Plugin.esp|LOCAL_HEX_ID");
    bad("zero",pack({{"companion","Fallout4.esm|0"}}).dump(),"companion requires");
    bad("wide",pack({{"companion","Small.esl|1000"}}).dump(),"light plugin");
    bad("same",pack({{"companion",Json::array({"Kit.esp|1A","KIT.esp|00001a"})}}).dump(),"duplicate companion");
    bad("namedeight",pack({{"companion","Fallout4.esm|2F1E"},{"requiresPerks",list(8,"Fallout4.esm")}}).dump(),"at most 7");
    bad("typo",pack({{"companion","none"},{"companions","none"}}).dump(),"companions");
    auto nested=pack(Json::object());
    nested["stories"][0]["actions"][0]["companion"]="none";
    bad("nested",nested.dump(),"companion");
    auto twice=pack({{"companion","none"}}).dump();
    twice.insert(twice.find("\"companion\""),"\"companion\":\"required\",");
    bad("twice",twice,"duplicate field companion");
    std::puts("PASS 14 invalid packs are skipped with a reason, and the pack beside them still loads");
}
}
extern "C" __declspec(dllexport) int test(const wchar_t* dll,const wchar_t* docs,const wchar_t* temp) {
    int code=0;
    try {run(dll,docs,temp);std::puts("PASS companion bridge");}
    catch (const std::exception& e) {std::printf("FAIL %s\n",e.what());code=1;}
    std::fflush(stdout);
    return code;
}
