#include "Journey.h"
#include "QueuedFrame.h"
#include <functional>
#include <limits>
#include <algorithm>
#include <cmath>
#include <iostream>
#include <set>
#include <stdexcept>
#include <string>

void require(bool,const std::string&);
namespace {
using namespace rb;
using namespace rb::travel;
namespace st=rb::travel::stories;
using st::Supply;
constexpr Special high{25,25,25,25,25,25,25}, low{1,1,1,1,1,1,1};
constexpr unsigned caps=unsigned(Supply::caps),pin=unsigned(Supply::pin),water=unsigned(Supply::water);

class Pack final:public st::Account {
public:
    st::Inventory items{};
    int calls{},failAt{},partialAt{},conflictAt{};
    int count(Supply item) const override {return items[unsigned(item)];}
    void change(Supply item,int count) override {
        ++calls;
        if (calls==failAt) return;
        if (calls==partialAt) count/=2;
        if (calls==conflictAt) count+=42;
        items[unsigned(item)]+=count;
    }
    Pack() {items.fill(150);}
};
struct Example {
    Config cfg;
    Population state;
    int clock=720;
    Id world=0x3c;
    Vec start{1000.f,1200.f,20.f};
    st::Archive archive;
    Pack bag;
    explicit Example(int id) {
        const auto& s=st::get(id);
        cfg.rate=100;cfg.friendly=cfg.hostile=0;cfg.nativeSites=false;cfg.limit=1;
        state.level=45;
        state.addons={0x03000000,0x06000000,0x01000000};
        state.brotherhood.encountered=state.railroad.encountered=true;
        state.institute={true,true,false,false,true};
        state.robots.attacks=true;
        state.minutemen=true;
        using enum st::Gate;
        switch (s.gate) {
            case island:world=state.addons.coast|0xB0F;break;
            case gang:state.gangs.kickedOut=true;[[fallthrough]];
            case park:world=state.addons.nuka|0x290F;break;
            case custom:world=0x8A000340;break;
            case glowing:start={-118000,-110000,50};break;
            case night:clock=10;break;
            default:break;
        }
        // Only this story is off cooldown. Go through normal route scheduling,
        // region filters, selection, roll, outcomes and the real transfer builder.
        archive.saved.seen.fill(14401);
        archive.saved.seen[id-1]=0;
        archive.saved.threads=st::flag(s.needs);
    }
    Journey trip(unsigned seed=1,double metres=1000.) const {
        auto route=std::make_shared<Route>(std::vector<Vec>{start,start+Vec{float(metres*70),0,0}});
        return Journey(12,world,start,route,"Home",cfg,clock,seed,{},state);
    }
    Journey first(int id,Special stats,unsigned seed=1) const {
        auto t=trip(seed);
        require(t.begin(stats,clock,0,archive.start(bag.items,14401)),"start story");
        t.advance(900,stats);
        require(t.view.phase==Phase::choice && t.view.story==id && t.view.count()==3,
            "unreachable story "+std::to_string(id));
        return t;
    }
};
void accounting() {
    Pack p;
    st::Inventory net{};
    net[caps]=-25;net[pin]=-1;net[water]=2;
    const auto initial=p.items;
    require(st::settle(net,p)==st::Payment::paid && p.items[caps]==125 && p.items[pin]==149 &&
        p.items[water]==152 && p.calls==3,"only net changes applied");
    p=Pack{};p.items[pin]=0;
    require(!st::affordable(net,p) && st::settle(net,p)==st::Payment::shortfall && p.calls==0,"atomic preflight");
    for (int j:{1,2,3}) {
        p=Pack{};p.failAt=j;
        require(st::settle(net,p)==st::Payment::reverted && p.items==initial,"rollback on rejected change");
        p=Pack{};p.partialAt=j;
        require(st::settle(net,p)==st::Payment::reverted && p.items==initial,"rollback on partial change");
    }
    p=Pack{};p.conflictAt=3;
    require(st::settle(net,p)==st::Payment::conflict && p.items[caps]==150 && p.items[pin]==150 &&
        p.items[water]==194,"do not undo unrecognized outside changes");
    st::Terms terms;
    require(!terms.apply({Supply::caps,1},{Supply::caps,20}),"no credit without a stake");
    st::Terms saturated{};
    saturated.stock[caps]=std::numeric_limits<int>::max();
    require(!saturated.apply({},{Supply::caps,1}) && saturated.empty(),"overflow changed the ledger");
    require(terms.apply({},{Supply::caps,24}) && !terms.canPay({Supply::caps,25}) &&
        terms.apply({Supply::caps,24},{Supply::water,1}) && !terms.delta[caps] && terms.delta[water]==1,
        "earlier rewards are usable during the same trip");
    require(st::minuteStamp(0)==1 && st::minuteStamp(10)==14401 && !st::minuteStamp(-1) &&
        !st::minuteStamp(NAN) && !st::minuteStamp(INFINITY),"game time validation");
    st::Memory m;
    m.seen[79]=12;m.threads=st::flag(st::Thread::purse);
    auto raw=st::encode(m);
    require(st::decode(1,raw)==m && !st::decode(2,raw) &&
        !st::decode(1,std::span(raw).first(80)),"reject newer or short saves");
    raw[0]=st::flag(st::Thread::count);
    require(!st::decode(1,raw),"invalid flag bits");
    raw[0]=0;raw.back()=0xffffffffu;
    require(!st::decode(1,raw),"invalid game time");
    for (int code=-9;code<=8;++code) {
        Example e(19);auto t=e.first(19,high);
        require(t.input(Input::first) && t.input(Input::stop) && t.transfer().minutes>0 &&
            !t.transfer().pair && t.view.stopped,"confirmed stop with pending reward");
        const auto before=e.archive.saved;
        const auto& pending=t.journal();
        require(!before.has(st::Thread::purse) && e.bag.items==initial && pending.memory.has(st::Thread::purse),
            "no inventory writes before arrival");
        const auto a=e.archive.finish(pending,code,e.bag);
        const bool good=code>=1 && code<=7;
        require(a==(good?st::Payment::paid:st::Payment::none) &&
            e.bag.items[caps]==150+(good?24:0) && e.archive.saved==(good?pending.memory:before),
            "success-only settlement code "+std::to_string(code));
        require(e.archive.finish(pending,1,e.bag)==st::Payment::conflict &&
            e.bag.items[caps]==150+(good?24:0),"ticket replay denied");
    }
    Example stale(19);
    auto j=stale.first(19,high);
    j.input(Input::first);stale.archive.reset();
    require(stale.archive.finish(j.journal(),1,stale.bag)==st::Payment::conflict && !stale.bag.calls,
        "load discards a pending trip");
    j.cancel();
    require(!j.journal().changed && j.journal().deal.empty() && j.journal().memory==st::Memory{}
        && j.view.story==0 && !j.view.delay && j.view.pacePercent==100,"map loss rolls back all pending effects");
    Example changed(60);
    auto paid=changed.first(60,high);
    require(paid.input(Input::second),"paid treatment");
    const auto prior=changed.archive.saved;
    changed.bag.items[caps]=24;
    require(changed.archive.finish(paid.journal(),1,changed.bag)==st::Payment::shortfall &&
        !changed.bag.calls && changed.archive.saved==prior,"inventory changed during transfer");
    std::cout<<"PASS settlement codes -9..8, duplicate and stale tickets, shortfall, partial writes and F4SE records\n";
}
void allStories() {
    int wins=0,losses=0,fights=0,passed=0;
    std::set<int> stats;
    for (const auto& s:st::catalogue()) {
        for (int option=0;option<3;++option) {
            for (bool win:{true,false}) {
                if (!win && (option==2 || s.actions[option].stat<0)) continue;
                Example e(s.id);
                auto t=e.first(s.id,win?high:low);
                const auto input=Input(int(Input::first)+option);
                const auto selected=t.view.choices[option];
                require(t.view.choices[option].available && !t.input(Input::fourth) && t.input(input) &&
                    t.view.phase==Phase::result,"story input "+std::to_string(s.id));
                if (!win) for (unsigned seed=2;t.view.won && seed<=128;++seed) {
                    t=e.first(s.id,low,seed);
                    t.input(input);
                }
                require(t.view.won==win,"unreachable success or failure "+std::to_string(s.id));
                if (option==2) {
                    require(!t.view.lastRoll && !t.view.delay && !t.view.effect.fight && t.journal().deal.empty() &&
                        t.view.pacePercent==100 && t.journal().memory.threads==e.archive.saved.threads,
                        "free pass leaves stories and costs intact");
                    ++passed;
                } else {
                    const auto& a=s.actions[option];
                    const auto& effect=win?a.win:a.lose;
                    require((a.stat<0)==(t.view.lastRoll==0) &&
                        t.view.won==(t.view.lastRoll<=selected.chance) &&
                        t.view.delay==a.minutes+effect.delay,"rolls match displayed odds and time");
                    if (a.stat>=0) stats.insert(a.stat);
                    st::Inventory expected{};
                    expected[a.cost.index()]-=a.cost.count;
                    expected[effect.gain.index()]+=effect.gain.count;
                    require(t.journal().deal.delta==expected && t.view.exchange.delta==expected &&
                        t.view.bonus==effect.bonus && t.view.battle==effect.fight &&
                        t.journal().memory.threads==st::flag(effect.opens),"effect and ledger "+std::to_string(s.id));
                    if (win) {++wins;require(selected.afterRate==t.view.pacePercent,"forecast and actual pace");}
                    else ++losses;
                    if (effect.fight) {
                        ++fights;
                        auto abort=t;
                        require(abort.input(Input::stop) && !abort.transfer().pair &&
                            !abort.view.battle && !abort.view.contact && abort.transfer().spots.empty(),
                            "stop before confirmation cancels combat");
                    }
                }
                const bool combat=t.view.battle;
                require(t.input(Input::accept),"accept outcome");
                if (combat) {
                    auto x=t.transfer();
                    require(x.pair && x.actors().size()>=2 && !x.firstStrike && !x.attack &&
                        x.actors().size()==x.spots.size() && t.view.hostile() &&
                        groupRange(s.danger,e.state.level).contains(int(x.actors().size())),"confirmed story battle");
                } else {
                    require(t.view.phase==Phase::moving && t.view.story==0,"story card dismissed");
                    t.advance(999,high);t.advance(1,high);
                    require(t.view.phase==Phase::closing && !t.transfer().pair &&
                        t.transfer().minutes==t.view.elapsed,"noncombat arrival");
                }
                const auto before=e.bag.items;
                const auto& pending=t.journal();
                const auto result=e.archive.finish(pending,combat?2:1,e.bag);
                require(result==(pending.deal.empty()?st::Payment::none:st::Payment::paid),"finalize inventory exactly once");
                for (unsigned k=0;k<before.size();++k)
                    require(e.bag.items[k]==before[k]+pending.deal.delta[k],"supply delta at arrival");
            }
        }
    }
    require(wins==160 && passed==80 && fights==9 && stats.size()==7,"all IDs, choices, risks and stats");
    std::cout<<"PASS 80 stories, "<<wins<<" successful actions, "<<losses<<" failed checks, "<<passed
        <<" free passes, "<<fights<<" confirmed and cancelled fights, all seven SPECIAL stats\n";
}
void chains() {
    std::set<st::Thread> opened;
    for (auto& s:st::catalogue()) for (int i=0;i<2;++i) {
        const auto key=s.actions[i].win.opens;
        if (key==st::Thread::none) continue;
        const auto list=st::catalogue();
        const auto follower=std::ranges::find(list,key,&st::Story::needs);
        require(follower!=list.end(),"valid follow-up");
        Example e(s.id);
        auto root=e.first(s.id,high);
        require(root.input(i?Input::second:Input::first) && root.input(Input::stop),"open a lead");
        e.archive.finish(root.journal(),1,e.bag);
        const auto image=st::encode(e.archive.saved);
        st::Archive restored;
        restored.reset(st::decode(st::recordVersion,image).value());
        require(restored.saved.has(key),"flag persisted after successful stop");
        Example next(follower->id);
        auto carried=restored.start(e.bag.items,14401+72*60);
        auto ctx=st::Context{next.world,next.state,next.start,next.clock/60,false,true};
        require(carried.weight(*follower,ctx,next.cfg.tales)>0,"eligible on later trip");
        next.cfg.tales.follow=false;
        require(!carried.weight(*follower,ctx,next.cfg.tales),"follow-ups switch");
        next.cfg.tales.follow=true;
        auto skipped=carried;
        require(skipped.resolve(*follower,2,true,next.cfg.tales) && skipped.memory.has(key) &&
            !skipped.weight(*follower,ctx,next.cfg.tales),"pass keeps lead without repeat");
        require(carried.resolve(*follower,0,true,next.cfg.tales) && !carried.memory.has(key) &&
            !carried.resolve(*follower,0,true,next.cfg.tales),"single-use resolution");
        next.cfg.tales.cooldown=0;
        require(!carried.weight(*follower,ctx,next.cfg.tales),"one visit per trip even without cooldown");
        opened.insert(key);
    }
    require(opened.size()==12,"all twelve lead types");
    Example e(19);auto s=e.archive.start(e.bag.items,14401);
    const st::Context ctx{e.world,e.state,e.start,12,false,true};
    require(s.resolve(st::get(19),2,true,e.cfg.tales),"pass skipped story");
    e.archive.finish(s,1,e.bag);
    auto later=e.archive.start(e.bag.items,14401+72*60-1);
    require(later.weight(st::get(19),ctx,e.cfg.tales)==0,"still on cooldown");
    later.stamp+=1;
    require(later.weight(st::get(19),ctx,e.cfg.tales)>0,"cooldown exact boundary");
    std::cout<<"PASS 12 follow-ups, co-save round trips, lead retention on skip and cooldown boundaries\n";
}
void conditions() {
    Example e(60);
    e.bag.items[caps]=5;
    auto choice=e.first(60,high);
    require(choice.view.selected==0 && !choice.view.choices[1].available &&
        !choice.input(Input::second) && !choice.view.lastRoll && !choice.journal().changed &&
        choice.input(Input::next) && choice.view.selected==2 && choice.input(Input::previous) &&
        choice.view.selected==0,"insufficient caps block hotkey, click and pad selection");
    e.bag.items[water]=0;
    auto empty=e.trip();
    empty.begin(low,e.clock,0,e.archive.start(e.bag.items,14401));
    empty.advance(999,low);
    require(empty.view.phase==Phase::arriving && !empty.view.stops,"no empty or impossible prompt");
    for (int id:{2,3,23,27,28,42,51,55,62,64,65,66,67,69,70}) {
        Example site(id);
        st::Context c{site.world,site.state,site.start,12,false,true};
        auto session=site.archive.start(site.bag.items,14401);
        const auto& tale=st::get(id);
        require(session.weight(tale,c,site.cfg.tales)>0,"context eligible");
        c.world=site.world==60?0x77000342:60;
        require(!session.weight(tale,c,site.cfg.tales),"no region leakage");
        c.world=site.world;
        site.cfg.tales.weight[static_cast<int>(tale.kind)]=0;
        require(!session.weight(tale,c,site.cfg.tales),"category disabled");
    }
    Example h(2);
    st::Context c{60,h.state,h.start,12,false,true};
    auto session=h.archive.start(h.bag.items,14401);
    c.where={-96902,-116275,7000};
    require(session.weight(st::get(2),c,h.cfg.tales)>0,"crater");
    c.where={-78806,89795,0};
    require(!session.weight(st::get(2),c,h.cfg.tales),"Sanctuary is outside the Glowing Sea");
    h.state.railroad.destroyed=true;h.state.brotherhood.enemy=true;h.state.institute.destroyed=true;
    require(!session.weight(st::get(64),c,h.cfg.tales) && !session.weight(st::get(65),c,h.cfg.tales) &&
        !session.weight(st::get(66),c,h.cfg.tales),"story faction restrictions");
    h.state.level=1;
    require(!session.weight(st::get(71),c,h.cfg.tales),"level requirement");
    for (const auto& tale:st::catalogue()) if (tale.danger!=Scene::none) {
        Example z(tale.id);
        const auto test=z.archive.start(z.bag.items,14401);
        st::Context f{z.world,z.state,z.start,12,false,false};
        require(!test.weight(tale,f,z.cfg.tales),"no formation");
        f.room=true;f.driving=true;
        require(!test.weight(tale,f,z.cfg.tales),"no story battle in car");
        f.driving=false;z.cfg.tales.combat=false;
        require(!test.weight(tale,f,z.cfg.tales),"risky stories disabled");
        z.cfg.tales.combat=true;z.state.blocked[unsigned(tale.danger)]=true;
        require(!test.weight(tale,f,z.cfg.tales),"blocked battle template");
    }
    Example reserve(19);
    reserve.cfg.tales.priority=100;
    reserve.cfg.nativeSites=true;
    const auto path=std::make_shared<Route>(std::vector<Vec>{reserve.start,reserve.start+Vec{70000,0,0}});
    Site site{10,0x2e503,60,reserve.start+Vec{14000,0,40},{250,250,160},0};
    for (int policy=0;policy<4;++policy) {
        auto cfg=reserve.cfg;
        auto initial=reserve.archive.start(reserve.bag.items,14401);
        if (policy==1) initial.memory.seen.fill(14401);
        if (policy==2) cfg.rate=0;
        if (policy==3) cfg.hostile=100;
        Journey t(1,60,reserve.start,path,"End",cfg,720,4,{&site,1},reserve.state);
        t.begin(high,720,0,initial);t.advance(500,high);
        require(t.view.stops==1 && (policy?(t.view.scene==Scene::vanilla && t.view.site==10):
            (t.view.story==19 && t.view.site==0)),"priority preserves sites when blocked");
    }
    Example demo(17);
    auto v=demo.first(17,high);
    const auto spent=v.view.elapsed;
    const auto original=v.view.mapSeconds;
    const auto pct=v.view.fraction();
    require(v.input(Input::first) && v.view.elapsed==spent+6 && v.view.pacePercent==90 &&
        std::abs(v.view.mapSeconds-original*(pct+(1-pct)*.9))<.00001,"rest changes only untravelled distance");
    require(v.input(Input::stop) && v.transfer().minutes==6+int(std::ceil(pct*15)),
        "no discount on earlier distance or decisions");
    st::Pace pace;
    st::Effect speed;
    speed.pace=-2;
    pace.change(.25,speed);pace.change(.5,speed);
    require(pace.percent()==70 && std::abs(pace.elapsed(.5)-.45)<.0001,"pace stack lower bound");
    speed.pace=0;speed.shortcut=true;
    pace.change(.5,speed);pace.change(.5,speed);
    require(pace.percent()==56 && std::abs(pace.totalTime()-.73)<.0001,"one additional shortcut multiplier");
    pace={};speed={};speed.pace=1;
    for (int i=0;i<8;++i) pace.change(.25,speed);
    require(pace.percent()==130,"slowdown cap");
    Example road(60);
    road.cfg.ride={Transport::road,11,12,1};
    road.cfg.vehicleEncounters=true;
    auto car=road.first(60,high);
    const double f=car.view.fraction();
    car.input(Input::second);car.input(Input::accept);car.advance(900,high);car.advance(1,high);
    require(car.transfer().rideSeconds==int(std::ceil(120*(f+.8*(1-f)))) &&
        car.transfer().minutes==5,"ride seconds and action time counted separately");
    std::cout<<"PASS inventory gates, input, world and faction filters, site priority, effects on foot and in vehicles\n";
}
} // namespace
void storyChecks() {
    // OG drains the F4SE queue to empty. No recursive rescheduling or backlog.
    rb::support::QueuedFrame gate;
    int jobs{},ticks{};
    std::function<void()> task;
    auto queue=[&](auto f){++jobs;task=f;};
    auto tick=[&]{++ticks;gate.request(queue,[]{});};
    for (int i=0;i<10000;++i) gate.request(queue,tick);
    require(jobs==1 && !ticks,"legacy frame queue grew");
    task();
    require(jobs==1 && ticks==1,"legacy task re-entered");
    gate.request([](auto){throw std::runtime_error("queue full");},tick);
    gate.request(queue,tick);
    task();
    require(jobs==2 && ticks==2,"legacy frame gate remained closed");
    for (int intel=0;intel<=10;++intel) {
        int hits=0;
        for (int roll=1;roll<=100;++roll) {
            hits+=rb::wrongTurn(true,{},intel,roll)!=0;
            require(!rb::wrongTurn(false,{},intel,roll) &&
                !rb::wrongTurn(true,{rb::Transport::road,1,2,1},intel,roll) &&
                !rb::wrongTurn(true,{rb::Transport::air,1,2,1},intel,roll),"wrong turn eligibility");
        }
        require(hits==(intel>0 && intel<=3?(4-intel)*15:0),"wrong turn frequency");
    }
    std::cout<<"PASS INT 1/2/3 at 45/30/15 percent, opt-out, vehicles and other INT levels\n";
    accounting();
    allStories();
    chains();
    conditions();
}
