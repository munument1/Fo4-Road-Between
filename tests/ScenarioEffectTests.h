#pragma once
#include "Fixture.h"
#include "ScenarioPacks.h"
#include <nlohmann/json.hpp>
#include <algorithm>
#include <iostream>
#include <limits>

namespace effect_tests {
using namespace rb;
using namespace rb::travel;
using namespace rb::travel::stories;
using Json=nlohmann::json;
constexpr Id gearID=0x65000100,otherGear=0x65000200,customID=0xfe012abc;
struct Player final:Account {
    bool skilled=true,marked=true,canEquip=true,gearValid=true;
    std::optional<std::vector<Id>> party=std::vector<Id>{};
    int grants{},requests{},items{},supplies=5;
    Id last{};
    float health=10,ap=12,custom=8;
    int count(Supply) const override {return supplies;}
    void change(Supply,int n) override {supplies+=n;}
    bool perk(Id id)const override{return skilled && (id==0x6500001a || id==0x123);}
    bool keyword(Id id)const override{return marked && id==0xfe012002;}
    std::optional<bool> accompanied(std::span<const Id> who)const override{
        if (!party) return {};
        return who.empty()?!party->empty():std::ranges::any_of(who,[&](Id id){return std::ranges::contains(*party,id);});
    }
    int owned(Id id)const override{return gearValid && (id==gearID || id==otherGear)?items:-1;}
    bool grant(Id)override{++grants;++items;return true;}
    bool equip(Id id)override{++requests;last=id;return canEquip;}
    std::optional<float> value(const Drain& d)const override {
        if (d.resource==Resource::health) return health;
        if (d.resource==Resource::ap) return ap;
        if (d.form!=customID) return {};
        return custom;
    }
    bool damage(const Drain& d,float n)override{
        auto& v=d.resource==Resource::health?health:d.resource==Resource::ap?ap:custom;
        v-=n;
        return true;
    }
};
inline void run() {
    const auto dir=fixture::make("effects");
    const Prefixes files{{"fallout4.esm",0},{"kit.esp",0x65000000},{"meters.esl",0xfe012000}};
    auto pack=Json::parse(R"({
      "schemaVersion":1,"id":"filters","stories":[
        {"id":"trap","title":"Trial","text":"Take the risk?",
         "requiresPerks":["Kit.esp|1a","Fallout4.esm|123"],"requiresKeywords":["Meters.esl|002"],
         "actions":[{"label":"Try","stat":"AGI","cost":["caps",2],
           "win":{"text":"Found a suit.","equip":{"form":"Kit.esp|100"},"drain":[{"av":"ap","amount":2}]},
           "lose":{"text":"Caught.","equip":{"form":"Kit.esp|200","addIfMissing":true},
             "drain":[{"av":"health","amount":100},{"av":"ap","amount":20},{"av":"METERS.esl|ABC","amount":3}]}}]},
        {"id":"unrestricted","title":"Camp","text":"Rest?","actions":[{"label":"Yes","win":{"text":"Rested."}}]}]})");
    const auto load=[&](const Json& j,const Prefixes& f) {
        fixture::write(dir/"trial.json",j.dump());
        return loadPacks(dir,f);
    };
    Rules r;r.library=load(pack,files);
    require(r.library && r.library->stories.size()==2,"read common effects");
    const auto& trap=r.library->stories.front();
    require(trap.requiresPlayer.perks[0]==0x6500001a && trap.requiresPlayer.keywords[0]==0xfe012002 &&
        trap.actions[0].lose.extras.drain[2].form==customID,"normal and ESL form resolution");
    Population people;people.level=10;
    Context ctx{0x3c,people,{},12};ctx.room=true;
    Archive archive;
    Player p;
    auto start=[&] {
        stories::Inventory stock{};stock[0]=5;
        auto s=archive.start(stock,2000);s.qualify(r,p);return s;
    };
    auto blocked=[&] {
        auto s=start();
        require(!s.weight(trap,ctx,r) && !s.resolve(trap,0,true,r) && s.pending.empty() && !s.changed,
                "form restrictions fail closed during draw and resolve");
        require(s.weight(r.library->stories.back(),ctx,r)>0,"unrelated story still available");
    };
    p.skilled=false;blocked();p.skilled=true;
    p.marked=false;blocked();p.marked=true;
    p.gearValid=false;blocked();p.gearValid=true;
    p.custom=std::numeric_limits<float>::quiet_NaN();blocked();p.custom=8;
    auto missing=files;missing.erase("meters.esl");
    Rules unavailable=r;unavailable.library=load(pack,missing);
    auto temp=archive.start({},123);temp.qualify(unavailable,p);
    require(unavailable.library->stories.size()==2 && !temp.eligible(unavailable.library->stories[0]) &&
        temp.eligible(unavailable.library->stories[1]),"missing optional plugin hides only its story");
    auto passed=start();
    require(passed.resolve(trap,trap.count,false,r) && passed.pending.empty() &&
        archive.finish(passed,1,p)==Payment::none && !p.requests,"pass is free");
    archive.reset();
    auto stopped=start();
    require(stopped.resolve(trap,0,false,r) && stopped.pending.size()==1 && p.health==10 && !p.requests,
        "no mutations on choice");
    require(archive.finish(stopped,-3,p)==Payment::none && archive.finish(stopped,1,p)==Payment::conflict &&
        p.supplies==5 && !p.requests && p.health==10,"failed travel never pays");
    auto lost=start();
    require(lost.weight(trap,ctx,r)>0 && lost.resolve(trap,0,false,r) && !lost.resolve(trap,0,true,r),
            "one pending outcome only");
    require(archive.finish(lost,1,p)==Payment::paid && p.last==otherGear && p.grants==1 && p.requests==1 &&
        p.health==1 && p.ap==0 && p.custom==5 && p.supplies==3,"loss, HP floor, AP floor, custom AV");
    require(archive.finish(lost,1,p)==Payment::conflict && p.custom==5 && p.requests==1,"no replay");
    require(decodeHistory(1,encodeHistory(archive.saved.custom))==archive.saved.custom,"no new save fields");
    archive.reset();p=Player{};p.items=1;
    auto won=start();
    require(won.resolve(trap,0,true,r) && archive.finish(won,2,p)==Payment::paid && p.last==gearID &&
        !p.grants && p.ap==10 && p.health==10 && p.custom==8,"win with owned gear, no duplicate");
    archive.reset();p=Player{};p.canEquip=false;
    auto partial=start();
    require(partial.resolve(trap,0,true,r) && archive.finish(partial,1,p)==Payment::partial &&
        p.items==1 && p.requests==1 && p.ap==10 && archive.saved.custom.at(trap.key).completed &&
        archive.finish(partial,1,p)==Payment::conflict,"blocked native equip, keep gear, no replay");
    for (int n:{0,1,2}) {
        archive.reset();p=Player{};
        auto s=start();require(s.resolve(trap,0,false,r),"prepare failed payment");
        if (n==0) p.supplies=0;
        if (n==1) p.gearValid=false;
        if (n==2) p.custom=std::numeric_limits<float>::infinity();
        require(!s.payable(p) && archive.finish(s,1,p)==Payment::shortfall &&
            !p.requests && p.health==10 && archive.saved.custom.empty(),"preflight before costs");
    }
    archive.reset();p=Player{};
    auto changed=pack;
    changed["stories"][0]["actions"][0]["win"]["equip"]["addIfMissing"]=false;
    Rules strict=r;strict.library=load(changed,files);
    auto owned=start();owned.qualify(strict,p);
    require(!owned.eligible(strict.library->stories.front()),"owned-only condition");
    p.items=1;owned.qualify(strict,p);
    require(owned.eligible(strict.library->stories.front()),"owned gear allows entry");
    // The companion state is sampled at departure and holds for the whole trip.
    Rules trial;
    trial.library=[&] {
        const auto own=fixture::make("companion");
        fixture::write(own/"trial.json",fixture::read("tools/CompanionTrial.json"));
        return loadPacks(own,files);
    }();
    require(trial.library && !trial.library->rejected && trial.library->stories.size()==3,"companion trial pack");
    // Stories are kept in ID order, not file order.
    const auto& alone=trial.library->stories[0];
    const auto& together=trial.library->stories[1];
    const auto& dog=trial.library->stories[2];
    constexpr Id dogmeat=0x1d15c,piper=0x2f1e,preston=0x19fd9;
    using Followers=std::vector<Id>;
    require(together.requiresPlayer.companion==Party::required && alone.requiresPlayer.companion==Party::none &&
        dog.requiresPlayer.companion==Party::required && dog.requiresPlayer.companions==std::array<Id,8>{dogmeat} &&
        together.requiresPlayer.companions==std::array<Id,8>{} &&
        trap.requiresPlayer.companion==Party::any,"read companion conditions");
    for (const auto& state:{std::optional(Followers{piper}),std::optional(Followers{piper,dogmeat}),std::optional(Followers{}),std::optional<Followers>{}}) {
        archive.reset();p=Player{};p.party=state;
        auto s=archive.start({},2000);s.qualify(trial,p);
        const bool with=state && !state->empty(),without=state && state->empty();
        const bool pet=state && std::ranges::contains(*state,dogmeat);
        require((s.weight(together,ctx,trial)>0)==with && (s.weight(alone,ctx,trial)>0)==without,
                "an unknown companion state hides both kinds");
        require((s.weight(dog,ctx,trial)>0)==pet,"a named companion must be the one following");
        require(start().weight(r.library->stories.back(),ctx,r)>0,"stories without the condition ignore companions");
        p.party=with?Followers{}:Followers{dogmeat};
        require((s.weight(dog,ctx,trial)>0)==pet,"named companion fixed at departure");
        require((s.weight(together,ctx,trial)>0)==with && (s.weight(alone,ctx,trial)>0)==without,"fixed at departure");
        auto choice=s;
        require(choice.resolve(together,0,true,trial)==with,"resolve checks the companion condition too");
    }
    // Any one of a list is enough, and an absent plugin only removes its own entry.
    auto named=[&](const Json& who,const Followers& present) {
        auto j=pack;
        auto& s=j["stories"][1];
        s["companion"]=who;
        Rules one;one.library=load(j,files);
        require(one.library && !one.library->rejected,"named companion pack");
        archive.reset();p=Player{};p.party=present;
        auto trip=start();trip.qualify(one,p);
        return trip.weight(one.library->stories[1],ctx,one)>0;
    };
    const Json pair={"Fallout4.esm|002F1E","FALLOUT4.esm|19fd9"};
    require(named(pair,{preston}) && named(pair,{piper}) && named(pair,{dogmeat,preston}) &&
        !named(pair,{dogmeat}) && !named(pair,{}),"any one of the named companions");
    require(named(Json::array({"Absent.esp|800","Fallout4.esm|2F1E"}),{piper}) &&
        !named(Json::array({"Absent.esp|800","Fallout4.esm|2F1E"}),{0x800}) &&
        !named("Absent.esp|800",{0x800}) && !named(Json::array({"Absent.esp|800"}),{piper,0x800}) &&
        named("Meters.esl|801",{0xfe012801}),"absent and light plugins");
    {
        auto j=pack;
        j["stories"][1]["companion"]=pair;
        j["stories"][1]["requiresPerks"]=Json::array({"Absent.esp|1"});
        const auto absent=load(j,files);
        require(absent->stories[1].requiresPlayer.missing,"a named companion must not hide a missing perk plugin");
        fixture::write(dir/"trial.json",j.dump());
        const auto offline=loadPacks(dir,{},{},{},true);
        require(offline && !offline->rejected && offline->stories.size()==2,"named companions pass the offline check");
    }
    archive.reset();p=Player{};
    auto bad=[&](auto mutate) {
        auto j=pack;
        mutate(j["stories"][0],j["stories"][0]["actions"][0]["lose"]);
        auto parsed=load(j,files);
        require(parsed && parsed->rejected==1 && parsed->stories.empty(),"malformed effect must fail");
    };
    bad([](Json& s,Json&){s["requiresPerks"]={"Kit.esp|1A","KIT.esp|00001a"};});
    bad([](Json& s,Json&){s["requiresKeywords"]={"Meters.esl|1000"};});
    bad([](Json& s,Json&){s["requiresKeywords"]=Json::array();});
    bad([](Json& s,Json&){s["companion"]=true;});
    bad([](Json& s,Json&){s["companion"]="any";});
    bad([](Json& s,Json&){s["companion"]=Json::array();});
    bad([](Json& s,Json&){s["companion"]=Json::object();});
    bad([](Json& s,Json&){s["companion"]=Json::array({"required"});});
    bad([](Json& s,Json&){s["companion"]="Fallout4.esm|0";});
    bad([](Json& s,Json&){s["companion"]="Meters.esl|1000";});
    bad([](Json& s,Json&){s["companion"]={"Kit.esp|1A","KIT.esp|00001a"};});
    bad([](Json& s,Json&){s["companion"]=Json::array();for(int i=1;i<10;++i)s["companion"].push_back("Kit.esp|"+std::to_string(i));});
    bad([](Json& s,Json&){s["actions"][0]["companion"]="none";});
    bad([](Json&,Json& e){e["drain"][0]["amount"]=0;});
    bad([](Json&,Json& e){e["drain"][0]["amount"]=1001;});
    bad([](Json&,Json& e){e["drain"][1]["av"]="health";});
    bad([](Json&,Json& e){e["drain"][1]["av"]="Fallout4.esm|2d4";});
    bad([](Json&,Json& e){e["equip"]["form"]="../foo.esp|A";});
    bad([](Json&,Json& e){e["equip"]["force"]=true;});
    bad([](Json&,Json& e){e["grenade"]="Kit.esp|ab";});
    std::cout<<"PASS perk + keyword + companion filters, ESL forms, win/loss, floors, partial equipment, pass, stale ticket, preflight, invalid JSON and unchanged PACK save\n";
}
} // namespace effect_tests
