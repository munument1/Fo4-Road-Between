#include "ScenarioPacks.h"
#include <nlohmann/json.hpp>
#include <algorithm>
#include <charconv>
#include <format>
#include <fstream>
#include <stdexcept>

namespace rb::travel::stories {
namespace fs=std::filesystem;
namespace {
using Json=nlohmann::json;
using View=std::string_view;
using namespace std::literals;
std::string filename(const fs::path& path) {
    const auto u=path.filename().u8string();
    return {reinterpret_cast<const char*>(u.data()),u.size()};
}
std::string lower(std::string value) {
    for(auto& c:value)if(c>='A' && c<='Z')c=char(c+('a'-'A'));
    return value;
}
[[noreturn]] void fail(const std::string& reason) {throw std::invalid_argument(reason);}
void require(bool good,const std::string& reason) {if(!good)fail(reason);}
void keys(const Json& j,std::initializer_list<View> allowed) {
    require(j.is_object(),"expected an object");
    for (auto& [name,value]:j.items()) {
        if(std::find(allowed.begin(),allowed.end(),name)==allowed.end())
            fail("unknown field "+name.substr(0,64));
    }
}
const Json& need(const Json& j,const char* field) {
    auto it=j.find(field);
    if(it==j.end())fail(std::string("missing ")+field);
    return *it;
}
bool on(const Json& j,const char* field,bool fallback=false) {
    if(!j.contains(field))return fallback;
    const auto& x=j.at(field);
    if(!x.is_boolean())fail(std::string(field)+" must be true or false");
    return x.get<bool>();
}
int bounded(const Json& x,View name,int low,int high) {
    if(!x.is_number_integer() || (x.is_number_unsigned() && x.get<std::uint64_t>()>std::uint64_t(high)) ||
       x.get<std::int64_t>()<low || x.get<std::int64_t>()>high)
        fail(std::format("{} must be an integer from {} to {}",name,low,high));
    return x.get<int>();
}
int number(const Json& j,const char* field,int low,int high,int fallback) {
    return j.contains(field)?bounded(j.at(field),field,low,high):fallback;
}
std::string text(const Json& v,View name,std::size_t limit) {
    if(!v.is_string())fail(std::string(name)+" must be a string");
    const auto& s=v.get_ref<const std::string&>();
    std::size_t length=0;
    for(unsigned char c:s) {
        if(c<32 || c==127)fail(std::string(name)+" contains a control character");
        if((c&0xc0)!=0x80)++length;
    }
    if(s.find_first_not_of(' ')==std::string::npos || length>limit)
        fail(std::format("{} needs 1 to {} characters",name,limit));
    return s;
}
std::string token(const Json& v,View field) {
    auto s=text(v,field,maxName);
    if(!validToken(s))fail(std::format("{} must start with a-z and contain only a-z, 0-9, _ or -",field));
    return s;
}
template<class T> T symbol(const Json& v,View field,std::initializer_list<std::pair<View,T>> items) {
    auto name=text(v,field,32);
    for(auto& [label,id]:items)if(name==label)return id;
    fail(std::format("unknown {} '{}'",field,name));
}
Goods goods(const Json& j,const char* key) {
    if(!j.contains(key))return {};
    const auto& g=j.at(key);
    if(!g.is_array() || g.size()!=2)fail(std::string(key)+" must be [item, amount]");
    const auto item=symbol<Supply>(g[0],"supply",{
        {"caps",Supply::caps},{"pin",Supply::pin},{"water",Supply::water},{"stim",Supply::stim},
        {"away",Supply::away},{"radx",Supply::radx},{"cola",Supply::cola},{"rounds",Supply::rounds},
        {"cell",Supply::cell},{"ten",Supply::ten}});
    return {item,bounded(g[1],key,1,150)};
}
Json parseDocument(const std::string& input) {
    // Keep duplicate keys visible instead of allowing last-one-wins semantics.
    std::vector<std::set<std::string>> stack;
    return Json::parse(input,[&](int depth,Json::parse_event_t event,Json& val){
        using enum Json::parse_event_t;
        if(depth>16)fail("nesting exceeds 16 levels");
        if(event==object_start)stack.emplace_back();
        if(event==object_end)stack.pop_back();
        if(event==key) {
            const auto& field=val.get_ref<const std::string&>();
            if(field.size()>64)fail("oversized field name");
            if(!stack.back().insert(field).second)fail("duplicate field "+field);
        }
        return true;
    });
}
std::string pluginName(std::string value) {
    value=lower(std::move(value));
    if(value.size()<5 || value.find_first_of("\\/:|*?<>\"")!=std::string::npos ||
       !(value.ends_with(".esm") || value.ends_with(".esp") || value.ends_with(".esl")))
        fail("expected a plugin filename");
    return value;
}
struct Pack {
    std::string id,missing;
    bool enabled=true;
    std::vector<Story> rows;
    std::shared_ptr<TextPool> pool=std::make_shared<TextPool>();
    std::map<std::string,std::set<std::string>> edges;
    std::string current;
    bool hasFight{},unresolved{};
    const Prefixes& loaded;
    bool checking;
    // Local form IDs avoid load-order dependencies. Duplicate keys are compared
    // after normalizing plugin case and leading zeros, even in the offline checker.
    Id form(const Json& v,View field,std::set<std::string>* seen=nullptr,bool customAV=false) {
        const auto s=text(v,field,260);
        const auto pos=s.find('|');
        require(pos!=std::string::npos,std::string(field)+" must be Plugin.esp|LOCAL_HEX_ID");
        const auto name=pluginName(s.substr(0,pos));
        require(name.size()<=255,"plugin filename is too long");
        const auto first=s.data()+pos+1,last=s.data()+s.size();
        Id local{};
        auto [end,ec]=std::from_chars(first,last,local,16);
        require(ec==std::errc{} && end==last && last-first<=6 && local && local<=0xffffff,
            std::string(field)+" requires a 1 to 6 digit nonzero local hex ID");
        if (customAV) require(name!="fallout4.esm","use health or ap for built-in resources");
        if (seen) require(seen->insert(name+"|"+std::to_string(local)).second,"duplicate "+std::string(field));
        const auto file=loaded.find(name);
        if (name.ends_with(".esl") || (file!=loaded.end() && (file->second>>24)==0xfe))
            require(local<=0xfff,"light plugin local ID exceeds 0xFFF");
        if (file==loaded.end()) {
            if (!checking) {
                if (field=="worldspace") missing=name;
                else unresolved=true;
            }
            return local; // never eligible when unresolved
        }
        if (customAV) require(file->second!=0,"custom resource must come from a plugin");
        return file->second|local;
    }
    void conditions(const Json& j,const char* key,std::array<Id,8>& ids,std::set<std::string>& seen) {
        if (!j.contains(key)) return;
        const auto& list=j.at(key);
        require(list.is_array() && !list.empty() && list.size()<=ids.size(),
                std::string(key)+" must have 1 to 8 form references");
        for (std::size_t i=0;i<list.size();++i) ids[i]=form(list[i],key,&seen);
    }
    void companion(const Json& j,Requirements& need) {
        if (!j.contains("companion")) return;
        const auto& v=j.at("companion");
        need.companion=v=="none"?Party::none:Party::required;
        if (v=="none" || v=="required") return;
        const bool one=v.is_string() && v.get_ref<const std::string&>().contains('|');
        require(one || (v.is_array() && !v.empty() && v.size()<=need.companions.size()),
                "companion must be \"required\", \"none\" or 1 to 8 form references");
        // Any one of them is enough, so an absent plugin only removes its own entry.
        const bool other=std::exchange(unresolved,false);
        std::set<std::string> seen;
        std::size_t count=0;
        for (std::size_t i=0;i<(one?1:v.size());++i) {
            const auto who=form(one?v:v[i],"companion",&seen);
            if (!std::exchange(unresolved,false)) need.companions[count++]=who;
        }
        unresolved=other || !count;
    }
    Extras extras(const Json& j) {
        Extras result;
        if (j.contains("equip")) {
            const auto& gear=j.at("equip");
            keys(gear,{"form","addIfMissing"});
            result.equip=form(need(gear,"form"),"equip.form");
            result.addIfMissing=on(gear,"addIfMissing",true);
        }
        if (j.contains("drain")) {
            const auto& list=j.at("drain");
            require(list.is_array() && !list.empty() && list.size()<=result.drain.size(),
                    "drain must have 1 to 4 entries");
            std::set<std::string> seen;
            for (std::size_t i=0;i<list.size();++i) {
                const auto& row=list[i];
                keys(row,{"av","amount"});
                auto& d=result.drain[i];
                d.amount=bounded(need(row,"amount"),"drain.amount",1,1000);
                const auto& av=need(row,"av");
                if (av=="health" || av=="ap") {
                    require(seen.insert(av.get<std::string>()).second,"duplicate drain.av");
                    d.resource=av=="health"?Resource::health:Resource::ap;
                } else {
                    d.resource=Resource::custom;
                    d.form=form(av,"drain.av",&seen,true);
                }
            }
        }
        return result;
    }
    Word word(const Json& j,const char* key,int limit) {
        return {nullptr,pool->keep(text(need(j,key),key,limit))};
    }
    Effect effect(const Json& j) {
        keys(j,{"text","gain","bonus","pace","delay","shortcut","fight","opens","equip","drain"});
        Effect e;
        e.gain=goods(j,"gain");
        e.extras=extras(j);
        e.bonus=number(j,"bonus",0,25,0);
        e.pace=number(j,"pace",-2,2,0);
        e.delay=number(j,"delay",0,20,0);
        e.shortcut=on(j,"shortcut");
        e.fight=on(j,"fight");
        hasFight|=e.fight;
        if(j.contains("opens")) {
            auto target=id+"/"+token(j.at("opens"),"opens");
            edges[current].insert(target);
            e.leadsTo=pool->keep(std::move(target));
        }
        return e;
    }
    Action action(const Json& j) {
        keys(j,{"label","stat","base","minutes","cost","win","lose"});
        Action a;
        a.label=word(j,"label",40);
        a.cost=goods(j,"cost");
        a.minutes=number(j,"minutes",0,30,0);
        if(j.contains("stat")) {
            a.stat=symbol<int>(j.at("stat"),"stat",{{"STR",0},{"PER",1},{"END",2},{"CHA",3},
                {"INT",4},{"AGI",5},{"LCK",6}});
            a.base=number(j,"base",0,50,12);
            auto& loss=need(j,"lose");
            a.lose=effect(loss);
            a.failure=word(loss,"text",180);
        } else require(!j.contains("lose") && !j.contains("base"),"lose and base require stat");
        auto& win=need(j,"win");
        a.win=effect(win);
        a.success=word(win,"text",180);
        return a;
    }
    Story story(const Json& j) {
        unresolved=false;
        keys(j,{"id","title","text","kind","gate","worldspace","level","weight","danger","actions",
                "cooldownHours","once","followUp","requiresPerks","requiresKeywords","companion"});
        current=id+"/"+token(need(j,"id"),"story id");
        require(edges.emplace(current,std::set<std::string>{}).second,"duplicate story id "+current);
        Story s;
        s.key=pool->keep(current);
        s.title=word(j,"title",48);
        s.prompt=word(j,"text",200);
        if(j.contains("kind"))s.kind=symbol<Kind>(j.at("kind"),"kind",{{"people",Kind::people},
            {"salvage",Kind::salvage},{"hazard",Kind::hazard},{"faction",Kind::faction}});
        if(j.contains("gate"))s.gate=symbol<Gate>(j.at("gate"),"gate",{
            {"any",Gate::any},{"common",Gate::common},{"island",Gate::island},{"park",Gate::park},
            {"robots",Gate::robots},{"brotherhood",Gate::brotherhood},{"railroad",Gate::railroad},
            {"institute",Gate::institute},{"minutemen",Gate::minutemen},{"custom",Gate::custom},
            {"night",Gate::night},{"day",Gate::day},{"glowing",Gate::glowing},{"gang",Gate::gang}});
        if(j.contains("worldspace"))s.world=form(j.at("worldspace"),"worldspace");
        std::set<std::string> seen;
        conditions(j,"requiresPerks",s.requiresPlayer.perks,seen);
        conditions(j,"requiresKeywords",s.requiresPlayer.keywords,seen);
        companion(j,s.requiresPlayer);
        s.level=number(j,"level",1,100,1);
        s.weight=number(j,"weight",1,10,1);
        s.cooldown=number(j,"cooldownHours",0,maxCooldownHours,-1);
        s.followUp=on(j,"followUp");
        s.once=on(j,"once");
        if(j.contains("danger"))s.danger=symbol<Scene>(j.at("danger"),"danger",{
            {"raider",Scene::raider},{"feral",Scene::feral},{"dog",Scene::dog},{"mutant",Scene::mutant},
            {"gunner",Scene::gunner},{"institute",Scene::institute},{"trapper",Scene::trapper},
            {"rustDevils",Scene::rustDevils},{"brotherhood",Scene::brotherhood},{"railroad",Scene::railroad},
            {"disciples",Scene::disciples},{"operators",Scene::operators},{"pack",Scene::pack},
            {"mechanist",Scene::mechanist},{"rogue",Scene::rogue}});
        const auto& options=need(j,"actions");
        require(options.is_array() && options.size()>=1 && options.size()<=3,"actions must contain 1 to 3 entries");
        s.count=int(options.size());
        hasFight=false;
        for(int n=0;n<s.count;++n) {
            try {s.actions[n]=action(options[n]);}
            catch(const std::exception& e){fail(std::format("action {}: {}",n+1,e.what()));}
        }
        require(hasFight==(s.danger!=Scene::none),"a fight outcome and danger must be specified together");
        s.requiresPlayer.missing=unresolved;
        return s;
    }
    void validateLinks() {
        std::set<std::string> destinations,targets,active,done,oneTime;
        for(auto& s:rows)if(s.followUp) {
            destinations.insert(s.key);
            if(s.once)oneTime.insert(s.key);
        }
        for(auto& s:rows)for(auto& a:s.actions)for(auto* e:{&a.win,&a.lose}) {
            if(e->leadsTo)e->oneTimeLead=oneTime.contains(e->leadsTo);
        }
        for(auto& [src,to]:edges)for(auto& target:to) {
            require(destinations.contains(target),src+" opens missing or non-followUp story "+target);
            targets.insert(target);
        }
        for(auto& target:destinations)require(targets.contains(target),"unreachable followUp "+target);
        auto visit=[&](auto&& self,const std::string& name)->void {
            if(done.contains(name))return;
            require(active.insert(name).second,"cyclic follow-up at "+name);
            for(auto& target:edges.at(name))self(self,target);
            active.erase(name);
            done.insert(name);
        };
        for(auto& [name,to]:edges)visit(visit,name);
    }
    Pack(const Json& j,const Prefixes& files,bool validation):loaded(files),checking(validation) {
        keys(j,{"schemaVersion","id","name","enabled","requiresPlugins","stories"});
        bounded(need(j,"schemaVersion"),"schemaVersion",1,1);
        id=token(need(j,"id"),"pack id");
        if(j.contains("name"))(void)text(j.at("name"),"name",96);
        enabled=on(j,"enabled",true);
        if(j.contains("requiresPlugins")) {
            auto& list=j.at("requiresPlugins");
            require(list.is_array() && list.size()<=32,"requiresPlugins must be an array of at most 32 names");
            for(const auto& item:list) {
                const auto name=pluginName(text(item,"requiresPlugins",255));
                if(!validation && !files.contains(name))missing=name;
            }
        }
        const auto& stories=need(j,"stories");
        require(stories.is_array() && !stories.empty() && stories.size()<=maxPerPack,"expected 1 to 64 stories");
        for(const auto& entry:stories) {
            current.clear();
            try {rows.push_back(story(entry));}
            catch(const std::exception& e){fail(std::format("story {} {}: {}",rows.size()+1,current,e.what()));}
        }
        validateLinks();
    }
};
} // namespace
bool validToken(std::string_view s) {
    if(s.empty() || s.size()>maxName || s.front()<'a' || s.front()>'z')return false;
    return std::ranges::all_of(s,[](char c){
        return (c>='a' && c<='z') || (c>='0' && c<='9') || c=='-' || c=='_';
    });
}
Prefixes activePlugins(std::span<const File> files) {
    Prefixes out;
    for(const auto& f:files) {
        if((f.prefix>>24)==0xff)continue;
        out[lower(filename(f.path))]=f.prefix;
    }
    return out;
}
const Story& get(int id,const Rules& rules) {
    if(id<=total)return get(id);
    if(!rules.library)throw std::out_of_range("no custom stories available");
    return rules.library->stories.at(static_cast<std::size_t>(id-total-1));
}

std::shared_ptr<const Library> loadPacks(const fs::path& path,const Prefixes& files,
        Log log,Cancel cancelled,bool validateOnly) {
    auto out=std::make_shared<Library>();
    auto note=[&](const std::string& s){if(log)log("Scenarios: "+s);};
    auto stopped=[&](){return cancelled && cancelled();};
    std::vector<fs::path> inputs;
    try {
        if(!fs::exists(path)) {
            if(validateOnly)fail("scenario directory not found");
            return out;
        }
        if(validateOnly && fs::is_regular_file(path))inputs.push_back(path);
        else {
            for(auto& entry:fs::directory_iterator(path)) {
                if(stopped())return {};
                if(lower(filename(entry.path().extension()))!=".json")continue;
                inputs.push_back(entry.path());
            }
        }
        std::sort(inputs.begin(),inputs.end());
    } catch(const std::exception& e) {
        ++out->rejected;
        note(std::string("cannot read pack list: ")+e.what());
        return out;
    }
    if(inputs.size()>maxFiles) {
        note(std::format("{} files over the {} file limit were skipped",inputs.size()-maxFiles,maxFiles));
        out->rejected+=inputs.size()-maxFiles;
        inputs.resize(maxFiles);
    }
    std::size_t used=0;
    std::map<std::string,std::pair<std::string,std::unique_ptr<Pack>>> accepted;
    for(const auto& file:inputs) {
        if(stopped())return {};
        std::string label="<unknown>";
        try {
            label=filename(file);
            require(!fs::is_symlink(file) && fs::is_regular_file(file),"expected a regular JSON file");
            const auto bytes=fs::file_size(file);
            require(bytes>0 && bytes<=maxPackBytes,"pack size must be between 1 byte and 256 KiB");
            require(used+bytes<=maxAllBytes,"combined pack size exceeds 4 MiB");
            used+=bytes;
            std::ifstream in(file,std::ios::binary);
            std::string data(static_cast<std::size_t>(bytes),'\0');
            if(!in.read(data.data(),std::streamsize(data.size())) || in.peek()!=std::char_traits<char>::eof())
                fail("file changed during read or could not be opened");
            auto pack=std::make_unique<Pack>(parseDocument(data),files,validateOnly);
            if(!validateOnly && (!pack->enabled || !pack->missing.empty())) {
                note(label+(pack->enabled?": missing "+pack->missing:": disabled"));
                ++out->skipped;
                continue;
            }
            // Reject every participant in a duplicate namespace. Loading
            // the first would let a renamed file inherit another author's history.
            auto id=pack->id;
            auto [it,fresh]=accepted.try_emplace(id,label,nullptr);
            if(!fresh) {
                if(it->second.second){++out->rejected;it->second.second.reset();}
                fail("duplicate pack id "+id+" (also "+it->second.first+")");
            }
            it->second.second=std::move(pack);
        } catch(const std::exception& e) {
            ++out->rejected;
            auto msg=std::string(e.what()).substr(0,350);
            for(auto& c:msg)if(static_cast<unsigned char>(c)<32)c=' ';
            note(label+": "+msg);
        }
    }
    for(auto& [id,entry]:accepted) {
        if(stopped())return {};
        auto& [label,pack]=entry;
        if(!pack)continue;
        if(out->stories.size()+pack->rows.size()>maxStories) {
            ++out->rejected;note(label+": combined story limit exceeded");continue;
        }
        out->packs.push_back(pack->pool);
        // Reordering JSON files or rows cannot swap saved histories.
        std::ranges::sort(pack->rows,{},[](const Story& s){return std::string_view(s.key);});
        for(auto& row:pack->rows) {
            if (row.requiresPlayer.missing) note(std::string(row.key)+": optional form plugin missing, story disabled");
            row.id=total+1+int(out->stories.size());
            out->stories.push_back(row);
        }
        note(std::format("{} loaded {} ({})",label,id,pack->rows.size()));
    }
    if(!inputs.empty() || validateOnly)note(std::format("{} packs, {} stories, {} skipped, {} rejected",
        out->packs.size(),out->stories.size(),out->skipped,out->rejected));
    return out;
}

namespace {
bool validKey(std::string_view name) {
    const auto slash=name.find('/');
    return slash!=std::string_view::npos && validToken(name.substr(0,slash)) && validToken(name.substr(slash+1));
}
constexpr std::uint32_t latestMinute=1440000001;
}
std::vector<std::uint8_t> encodeHistory(const Records& records) {
    if(records.size()>maxHistory)return {};
    std::vector<std::uint8_t> out;
    auto write=[&](std::uint32_t value) {
        for(unsigned bit=0;bit<32;bit+=8)out.push_back(std::uint8_t(value>>bit));
    };
    write(std::uint32_t(records.size()));
    for(const auto& [name,entry]:records) {
        if(!validKey(name) || entry.stamp>latestMinute)return {};
        out.push_back(std::uint8_t(name.size()));
        out.insert(out.end(),name.begin(),name.end());
        write(entry.stamp);
        out.push_back(std::uint8_t((entry.lead?1u:0u) | (entry.completed?2u:0u)));
    }
    return out;
}
std::optional<Records> decodeHistory(std::uint32_t version,std::span<const std::uint8_t> bytes) {
    if(version!=packVersion || bytes.size()<4 || bytes.size()>maxRecordBytes)return {};
    auto read=[&](){
        std::uint32_t value=0;
        for(unsigned i=0;i<4;++i)value|=std::uint32_t(bytes[i])<<(8*i);
        bytes=bytes.subspan(4);
        return value;
    };
    const auto n=read();
    if(n>maxHistory)return {};
    Records out;
    for(unsigned i=0;i<n;++i) {
        if(bytes.empty())return {};
        const auto length=std::size_t(bytes.front());
        if(length>maxKey || bytes.size()<length+6)return {};
        std::string key(reinterpret_cast<const char*>(bytes.data()+1),length);
        bytes=bytes.subspan(1+length);
        auto stamp=read();
        const auto flags=bytes.front();
        bytes=bytes.subspan(1);
        if(!validKey(key) || stamp>latestMinute || flags>3 ||
           !out.emplace(key,History{stamp,(flags&1)!=0,(flags&2)!=0}).second)return {};
    }
    if(!bytes.empty())return {};
    return out;
}
} // namespace rb::travel::stories
