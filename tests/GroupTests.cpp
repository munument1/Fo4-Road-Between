#include "Journey.h"
#include <algorithm>
#include <cmath>
#include <iostream>
#include <string>

using namespace rb;
using namespace rb::travel;
void require(bool,const std::string&);

namespace {
struct Case {Scene scene; int low,high;};
constexpr Case cases[]={
    {Scene::raider,2,5},{Scene::feral,2,5},{Scene::dog,2,4},{Scene::mutant,2,3},
    {Scene::gunner,2,4},{Scene::yaoGuai,1,1},{Scene::brotherhood,2,3},{Scene::railroad,2,3},
    {Scene::merchants,2,3},{Scene::settlers,1,3},{Scene::institute,2,4},{Scene::trapper,2,4},
    {Scene::disciples,2,4},{Scene::operators,2,4},{Scene::pack,2,4},{Scene::rustDevils,2,3},
    {Scene::mechanist,2,3},{Scene::rogue,2,3},{Scene::local,1,3}
};
static_assert(std::size(cases)==enemies.size()+regional.size()+civilians.size()+1);

Id prepare(Population& state,Scene scene) {
    state.level=75;
    state.addons={0x17000000,0x12000000,0x09000000};
    state.brotherhood=state.institute=state.railroad={true,true,false,false,true};
    state.gangs={true,0,{true,true,true}};
    state.robots={true,scene==Scene::rogue,true};
    state.blocked.fill(true);
    state.blocked[std::size_t(scene)]=false;
    if (scene==Scene::trapper) return state.addons.coast|0xB0F;
    if (gang(scene)) return state.addons.nuka|0x290F;
    if (scene==Scene::local) {
        state.locals=localGroups({{81,22,1},{82,22,10}},state.level);
        return 0xFE12F800;
    }
    return 60;
}
void checkSpots(const Transfer& t,int n) {
    const auto ids=t.actors();
    const auto xyz=packPoints(t.spots);
    require(int(t.spots.size())==n && int(ids.size())==n && int(xyz.size())==n*3,"matching arrays on VM dispatch");
    for (int i=0;i<n;++i) {
        const auto a=t.spots[i];
        require(Id(ids[i])==(i?t.pair.partner:t.pair.leader),"leader first, escorts thereafter");
        require(a.x==xyz[3*i] && a.y==xyz[3*i+1] && a.z==xyz[3*i+2],"xyz packed in order");
        for (int j=0;j<i;++j) require(horizontal(a-t.spots[j])>=230.f,"no slot overlaps any other");
    }
}
} // namespace

void groupChecks(bool extensive) {
    const auto path=std::make_shared<Route>(std::vector<Vec>{{0,0,0},{56000,0,0}});
    const Special hidden{1,1,1,1,1,1,1},shown{8,8,8,8,8,8,8};
    int total=0;
    const auto iterations=extensive?512:32;
    for (auto [scene,lo,hi]:cases) {
        Population pop;
        auto world=prepare(pop,scene);
        const auto range=groupRange(scene,pop.level);
        require(range.min==lo && range.max==hi,"scene-specific band");
        for (int level:{1,9,10,19,20,100}) {
            auto band=groupRange(scene,level);
            const auto cap=scene==Scene::local && level<10?2:level<10?3:level<20?4:5;
            require(band.min==lo && band.max==std::min(cap,hi),"early enemy caps");
        }
        std::array<int,maxGroupSize+1> histogram{};
        for (int seed=1;seed<=iterations;++seed) {
            int size=0;
            for (bool driving:{false,true}) {
                Config cfg;
                cfg.rate=cfg.friendly=100;cfg.hostile=civilian(scene)?0:100;
                cfg.uncertainGroups=true;cfg.limit=1;cfg.vehicleEncounters=true;
                if (driving) cfg.ride={Transport::road,10,12,1};
                Journey trip(1,world,{},path,"",cfg,600,seed,{},pop);
                auto& v=trip.view;
                trip.begin(hidden,600);trip.advance(999,hidden);
                require(v.phase==Phase::choice && v.scene==scene && v.uncertain() && !v.shownSize() &&
                    range.contains(v.groupSize) && !v.shownBattle(),"masked class and count");
                if (driving) require(size==v.groupSize,"same group at same seed on foot and driving");
                size=v.groupSize;
                const auto here=v.travelled;
                trip.input(driving?Input::second:Input::fourth);
                require(!v.shownSize() && v.phase==Phase::result && !v.shownBattle(),"confirmation stays masked");
                trip.cancel();
                require(!v.groupSize && !v.shownSize(),"cancel clears visible count");
                trip.begin(shown,600);trip.advance(999,shown);
                require(v.shownSize()==size && here==v.travelled && v.scene==scene,"fixed size after resuming");
                if (driving) {
                    trip.input(Input::first);
                    require(!v.groupSize && !v.delay && !v.lastRoll && !v.contact,"passing by clears all slots");
                    trip.advance(999,shown);trip.advance(999,shown);
                    require(trip.transfer().actors().empty(),"drive past dispatches no actor");
                    trip.cancel();trip.begin(shown,600);trip.advance(999,shown);
                }
                if (!driving && civilian(scene)) {
                    require(v.friendlyWalk() && v.count()==2 && !trip.input(Input::third) && !trip.input(Input::fourth),
                        "no attack or hidden fourth choice on recognized friends");
                    trip.view.bonus=25;
                    const auto elapsed=v.elapsed;
                    require(trip.input(Input::second) && v.phase==Phase::moving && !v.groupSize &&
                        v.elapsed==elapsed && !v.delay && !v.lastRoll && !v.contact && !v.battle && v.bonus==25,
                        "friendly pass preserves bonus, time and route");
                    trip.advance(999,shown);trip.advance(999,shown);
                    require(trip.transfer().actors().empty(),"pass cannot spawn a friendly party");
                    trip.cancel();trip.begin(shown,600);trip.advance(999,shown);
                }
                trip.input(driving?Input::second:v.friendlyWalk()?Input::first:Input::fourth);
                require(v.contact && v.battle==threat(scene) && !v.firstStrike && v.shownSize()==size,
                    "peaceful or hostile meeting as advertised");
                trip.input(Input::accept);
                const auto t=trip.transfer();
                checkSpots(t,size);
                if (driving) {
                    const auto parked=path->roadside(here,t.where,t.where,400,size);
                    require(parked && int(parked->size())==size,"repark every advertised member");
                }
                if (scene==Scene::merchants)
                    require(t.actors().front()==0x1C4033 && std::ranges::count(t.actors(),0x1C4033)==1 &&
                        std::ranges::count(t.actors(),0x02F5FC)==size-1,"exactly one merchant");
                ++total;
            }
            ++histogram[size];
        }
        for (int i=lo;i<=hi;++i) require(histogram[i]>0,"every size is reachable");
        if (extensive) {
            std::cout<<name(scene);
            for (int i=1;i<=maxGroupSize;++i) std::cout<<' '<<histogram[i];
            std::cout<<'\n';
        }
    }
    for (auto other:{Scene::none,Scene::vanilla,Scene::cart,Scene::radio,Scene::scout})
        require(!groupRange(other,100).contains(1),"do not generate groups for vanilla or stories");
    require(!path->roadside(100,{7000,0,0},{7000,0,0},300,0) &&
        !path->roadside(100,{7000,0,0},{7000,0,0},300,6),"reject invalid party sizes");
    require(path->roadside(780,{54600,0,0},{54600,0,0},300,3) &&
        !path->roadside(780,{54600,0,0},{54600,0,0},300,4),"cannot silently drop a member after parking");
    require(packPoints(std::array{Vec{0,NAN,0}}).empty() && packPoints(std::array<Vec,6>{}).empty(),
        "invalid placement never reaches VM");
    require(validMembers(std::array{-123},1) && validMembers(std::array{-123,-124,-125,-126,-127},5) &&
        !validMembers(std::array{-123,-124,-123},3) && !validMembers(std::array{1,20},2) &&
        !validMembers(std::array{1,0,2},3) && !validMembers(std::array{1,2},3) &&
        !validMembers(std::array{1,2,3,4,5,6},6) && !validMembers({},0),"complete unique signed reference list");
    Population solo;
    const auto mod=prepare(solo,Scene::local);
    solo.locals=localGroups({{1,33,40,{},false,true},{2,33,10},{3,22,30},{4,22,10,{},false,true}},75);
    require(solo.locals[0].pair==Pair{3,3} && !solo.locals[0].solitary &&
        solo.locals[1].pair==Pair{1,1} && solo.locals[1].solitary,"large creature is never an escort");
    solo.locals.erase(solo.locals.begin());
    Config cfg;
    cfg.rate=cfg.hostile=100;
    Journey one(1,mod,{},path,"",cfg,0,1,{},solo);
    one.begin(shown,0);one.advance(999,shown);
    require(one.view.shownSize()==1,"single large mod creature");
    one.input(Input::third);one.input(Input::accept);
    const auto t=one.transfer();
    checkSpots(t,1);
    require(t.solitary && t.attack && !available(Scene::local,mod,solo,{t.pair,t.faction,t.needsEnemy}),
        "revalidate solitary local classification before commit");
    std::cout<<"PASS "<<total<<" trips across 19 groups, size bands, PER, cancellation, capacity, roles and VM arrays\n";
}
