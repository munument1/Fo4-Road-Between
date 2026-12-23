#include "Journey.h"
#include "RideRules.h"
#include "Vehicles.h"
#include <cmath>
#include <iostream>
#include <stdexcept>
using namespace rb;
using namespace rb::travel;
void require(bool,const std::string&);
void regionChecks() {
    require(localGroupName("모드 지역 수비대","Local soldier")=="모드 지역 수비대","winning faction FULL first");
    for (auto* bad:{"","   ","$ID","LOOKUP FAILED!", "<id>", "bad\nvalue", "\xff"})
        require(localGroupName(bad,"모드 NPC")=="모드 NPC","unusable faction falls back to leader FULL");
    require(localGroupName(nullptr,"Wild cat")=="Wild cat" && localGroupName(nullptr,nullptr).empty() &&
        localGroupName("","$Missing").empty() && localGroupName(std::string(121,'A').c_str(),"Leader")=="Leader",
        "unresolved names use translated group fallback");
    constexpr Addons active{0x19000000,0x0F000000,0x31000000};
    constexpr Id island=active.coast|0xB0F,park=active.nuka|0x290F,foreign=0xFE035803;
    Population p;
    p.level=72;
    for (auto s:regional) require(!roster(s,60,p) && !roster(s,park,p) && !roster(s,island,p),"no DLC slot assumptions");
    p.addons=active;
    for (int i=0;i<32;++i) {
        p.institute={bool(i&1),bool(i&2),bool(i&4),bool(i&8),bool(i&16)};
        require(bool(roster(Scene::institute,60,p))==(i==19),"synths need active expulsion and hostility");
    }
    p.institute={true,true,false,false,true};
    require(roster(Scene::institute,60,p)==Pair{0x1A03F9,0x1A03F8} && !roster(Scene::institute,park,p) &&
        requiresEnemy(Scene::institute),"Institute ranks and region");
    require(roster(Scene::trapper,island,p)==Pair{active.coast|0x2DBD,active.coast|0x2DBC} &&
        affiliation(Scene::trapper,active)==(active.coast|0x2DB4),"trappers use active coast prefix");
    for (int rebel=0;rebel<=4;++rebel) for (int mask=0;mask<16;++mask) {
        p.gangs={bool(mask&8),rebel,{bool(mask&1),bool(mask&2),bool(mask&4)}};
        for (int i=0;i<3;++i) {
            const auto s=Scene(int(Scene::disciples)+i);
            auto actors=roster(s,park,p);
            require(bool(actors)==bool((mask&(1<<i)) && ((mask&8) || rebel==i+1)) && requiresEnemy(s),"independent gang hostility");
            require(!actors || (actors.leader>>24==15 && actors.partner>>24==15 &&
                affiliation(s,active)==(active.nuka|Id(0xF438+i))),"gang prefixes");
            require(!roster(s,island,p) && !roster(s,60,p),"gang boundary");
        }
    }
    for (int mask=0;mask<8;++mask) {
        p.robots={bool(mask&1),bool(mask&2),bool(mask&4)};
        require(bool(roster(Scene::rustDevils,60,p))==bool(mask&1) &&
            bool(roster(Scene::mechanist,60,p))==((mask&3)==1) &&
            bool(roster(Scene::rogue,60,p))==(mask==7),"attack startup, resolution and postquest gates");
    }
    require(roster(Scene::rustDevils,60,p)==Pair{active.robot|0xE6BB,active.robot|0x5050} &&
        roster(Scene::rogue,60,p)==Pair{active.robot|0xE6C2,active.robot|0x26F5} &&
        affiliation(Scene::rogue,active)==(active.robot|0x10004),"Robot forms, do not use the Mechanist NPC's faction");
    for (auto s:regional) {
        require(!roster(s,foreign,p),"no official groups in unknown worlds");
        for (auto w:{60u,island,park}) {
            auto disabled=p;
            disabled.blocked[std::size_t(s)]=true;
            require(!roster(s,w,disabled),"live relation veto");
        }
    }
    p.level=1;
    for (auto s:regional)
        require(!roster(s,island,p) && !roster(s,60,p) && !roster(s,park,p),"protect early levels");
    p.level=15;
    require(roster(Scene::rustDevils,60,p).leader==(active.robot|0x109C) &&
        roster(Scene::trapper,island,p).leader==(active.coast|0x2DB9),"DLC lower ranks");
    require(!roster(Scene::raider,foreign,p) && !roster(Scene::gunner,foreign,p) &&
        !roster(Scene::settlers,foreign,p),"no mainland fallback");
    const std::vector<Resident> actors{{41,10,7},{51,10,1},{31,10,7},{61,10,90},{71,12,15,{},true},{82,18,16}};
    p.locals=localGroups(actors,p.level);
    bool varied=false;
    for (unsigned i=1;i<=32;++i) {
        const auto a=localGroups(actors,p.level,i),b=localGroups(actors,p.level,i);
        require(a[0].pair==b[0].pair && a[0].pair.partner==51,"stable choice across revalidation");
        varied|=a[0].pair.leader!=p.locals[0].pair.leader;
    }
    require(varied,"same-level local variants can differ on new plans");
    require(p.locals.size()==2 && p.locals[0].pair==Pair{31,51} && p.locals[1].pair==Pair{71,71} &&
        p.locals[1].needsEnemy && !p.locals[0].needsEnemy,"one choice per local faction and closest eligible ranks");
    p.locals[0].label=localGroupName("Dune hunters","Hunter");
    p.locals[1].label=localGroupName(nullptr,"Wild cat");
    const auto road=std::make_shared<Route>(std::vector<Vec>{{0,0,0},{70000,0,0}});
    Config cfg;
    cfg.rate=cfg.hostile=100;
    cfg.uncertainGroups=true;
    Special high{10,10,10,10,10,10,10};
    Journey trip(1,foreign,{},road,"",cfg,0,2,{},p);
    trip.begin({},0);trip.advance(999,{});
    require(trip.view.scene==Scene::local && trip.view.localName.empty() && trip.view.uncertain() &&
        std::string(trip.view.shownScene())=="group","do not leak local names");
    auto at=trip.view.travelled;
    trip.cancel();trip.begin(high,0);trip.advance(999,high);
    const auto label=trip.view.localName;
    require(trip.view.travelled==at && !label.empty(),"recognize local faction or leader on same itinerary");
    trip.input(Input::first);trip.input(Input::accept);trip.advance(999,high);
    require(!trip.view.localName.empty() && trip.view.localName!=label,"avoid repeated faction");
    trip.input(Input::fourth);trip.input(Input::accept);
    const auto t=trip.transfer();
    Group selected{t.pair,t.faction,t.needsEnemy};
    require(available(Scene::local,foreign,p,selected) && !available(Scene::local,60,p,selected),"recheck local choice");
    cfg.localGroups=false;
    Journey disabled(2,foreign,{},road,"",cfg,0,2,{},p);
    disabled.begin(high,0);disabled.advance(999,high);
    require(disabled.view.phase==Phase::arriving,"settings disable inferred groups");
    cfg.localGroups=true;
    p.locals.clear();
    require(!available(Scene::local,foreign,p,selected),"relationship or level change invalidates group");
    const Site camp{10,0x2e503,foreign,{14000,0,40},{250,250,160},0};
    Journey empty(2,foreign,{},road,"",cfg,0,2,{&camp,1},p);
    empty.begin(high,0);empty.advance(999,high);
    require(empty.view.scene==Scene::vanilla,"native site preserved without eligible population");
    empty.input(Input::second);empty.advance(999,high);
    require(empty.view.phase==Phase::arriving,"empty area adds no replacement enemies");
    std::cout<<"PASS Institute, Trappers, 240 gang decisions, Automatron, dynamic indices, local level selection, PER and site fallback\n";
}
void rideClockChecks() {
    using namespace rb::ride;
    int trials=0;
    for (auto scale:{.5f,1.f,5.f,10.f,20.f,60.f,100.f}) for (auto mult:{.2f,1.f,1.5f,4.f})
        for (auto walk:{0.f,1.f,92.f,130.2f}) for (const int seconds:{0,1,31,40,59,60,120,905,86400,maxSeconds}) {
            const auto d=clockDistance(seconds,walk,mult,scale);
            require(d && *d>=0 && std::isfinite(*d),"finite timing distance");
            const float game=*d/((walk>0?walk:1.f)*mult)*scale;
            require(std::abs(game-seconds)<=std::max(.001f,seconds*3.e-7f),"paced ride clock round trip");
            ++trials;
        }
    require(!clockDistance(-1,0,1,1) && !clockDistance(maxSeconds+1,0,1,1) &&
        !clockDistance(10,1,0,1) && !clockDistance(10,NAN,1,1) && !clockDistance(10,1,1,INFINITY) &&
        clockDistance(10,1,1,0)==0.f,"invalid or stopped clocks");
    Request r{55,0x200560,0xff00102b,31};
    require(!r.claim(0) && !r.claim(0x400560) && !r.matches(55) && r.claim(0x200560) &&
        !r.matches(55) && !r.claim(0x200560),"one matching generation of the marker handle");
    r.timed=true;
    require(r.matches(55) && !r.matches(54),"clock must match live ticket");
    r={};
    require(!r.matches(55) && !r.claim(0x200560),"unrelated travel after clear");
    Arrival a;
    const auto now=Clock::now();
    constexpr Id vehicle=0xff00102b;
    using namespace std::chrono_literals;
    require(!a.covers(vehicle,now),"inactive before travel");
    a.start(vehicle,now);
    require(a.covers(vehicle,now+44ms) && !a.covers(vehicle+1,now+44ms),"only transferred ride during boarding");
    const auto boarded=now+250ms;
    a.update({Transport::air,vehicle,123,1},boarded);
    for (int ms:{0,35,44,2000,2999}) {
        a.update({Transport::air,vehicle,123,1},boarded+std::chrono::milliseconds(ms));
        require(a.covers(vehicle,boarded+std::chrono::milliseconds(ms)),"three seconds after boarding");
    }
    require(!a.covers(vehicle,boarded+3s) && !a.covers(vehicle,boarded+6s),"no indefinite refresh");
    a.start(vehicle,now);
    a.update({Transport::road,vehicle,123,1},boarded);
    a.update({},boarded+1s);
    require(!a.covers(vehicle,boarded+1s),"dismount ends protection");
    // OG Coupe trace: kFinish, old seat +60 ms, foot +75 ms, recall +90 ms.
    const Ride coupe{Transport::road,vehicle,123,1};
    a.start(vehicle,now);
    a.update(coupe,now+60ms);
    a.update({},now+75ms);
    require(!a.seated && a.covers(vehicle,now+89ms),"transient foot sample before recall");
    a.update(coupe,now+105ms);
    require(a.seated && a.covers(vehicle,now+3104ms) && !a.covers(vehicle,now+3105ms),"time from rebuilt seat");
    a.start(vehicle,now);
    for (int ms:{25,75,125,175,225}) {
        a.update(coupe,now+std::chrono::milliseconds(ms));
        a.update({},now+std::chrono::milliseconds(ms+10));
    }
    require(!a.seated && !a.covers(vehicle,now+5s),"seat churn cannot extend the boarding deadline");
    a.start(vehicle,now);
    a.update(coupe,now+60ms);
    a.update({Transport::road,vehicle,123,2},now+75ms);
    require(!a.covers(vehicle,now+90ms),"no grace on switching seats");
    a.start(vehicle,now);
    a.update(coupe,now+60ms);
    a.update({},now+250ms);
    require(!a.covers(vehicle,now+250ms),"grace window has a fixed end");
    a.start(vehicle,now);
    a.update({Transport::road,vehicle+1,123,1},boarded);
    require(!a.covers(vehicle,boarded) && !a.covers(vehicle+1,boarded),"no carryover to another vehicle");
    a.start(vehicle,now);
    a.update({Transport::air,vehicle,123,1},now+6s);
    require(!a.covers(vehicle,now+6s),"missing or late seat expires even without a tick");
    std::cout<<"PASS "<<trials<<" native travel clock cases, marker ownership and 3-second vehicle guard\n";
}
void vehicleChecks() {
    require(vehicles::finiteLocation({7,-1,20000}) && !vehicles::finiteLocation({0,NAN,0}) &&
        !vehicles::finiteLocation({0,0,INFINITY}) && !vehicles::finiteLocation({-INFINITY,1,0}),
        "reject invalid world coordinates even in airborne vehicle mode");
    vehicles::Fleet fleet;
    const auto lookup=[](std::string_view mod,Id local) -> Id {
        return mod=="Test.esl" && local<4096?0xfe12f000|local:0;
    };
    vehicles::read(fleet,R"({"vehicles":{
        "Test.esl|001":{"wheels":[]}, "Test.esl|002":{"rotor":{}}, "Test.esl|003":{"plane":{}},
        "Test.esl|0x4":{"airship":{}}, "Test.esl|005":{"boat":{}}, "Test.esl|006":{"hover":{}},
        "Test.esl|007":{"boat":{},"rotor":{}},"Missing.esm|002":{"plane":{}},
        "Invalid":{},"Test.esl|1001":{},"Test.esl|00g":{},"Test.esl|00A":false}})",lookup);
    vehicles::read(fleet,"{",lookup);
    constexpr auto road=Transport::road,air=Transport::air;
    require(fleet.size()==7 && fleet.at(0xfe12f001)==road && fleet.at(0xfe12f002)==air &&
        fleet.at(0xfe12f003)==air && fleet.at(0xfe12f004)==air && fleet.at(0xfe12f005)==Transport::water &&
        fleet.at(0xfe12f006)==road && fleet.at(0xfe12f007)==air,"vehicle catalog classification and ESL resolution");
    vehicles::read(fleet,R"({"vehicles":{"Test.esl|001":{"plane":{}}}})",lookup);
    require(fleet.at(0xfe12f001)==Transport::unknown,"conflicting catalogs cannot supply a driving mode");
    const auto route=std::make_shared<Route>(std::vector<Vec>{{0,0,0},{140000,0,0}});
    const Site site{10,0x2e503,60,{14000,0,40},{250,250,160},0};
    for (auto mode:{Transport::foot,road,air}) for (bool allowed:{false,true})
        for (bool sites:{false,true}) for (int kind=0;kind<3;++kind) {
            Config c;
            c.rate=100;c.hostile=kind==0?100:0;c.friendly=kind==1?100:0;c.limit=8;
            c.nativeSites=sites;
            c.vehicleEncounters=allowed;
            if (mode!=Transport::foot) c.ride={mode,11,12,1};
            const bool expect=mode==Transport::foot || (mode==road && allowed);
            Journey t(1,60,{},route,"",c,0,4,{&site,1});
            require(t.begin({},0),"begin vehicle trial");
            t.advance(999,{});
            require((t.view.phase==Phase::choice)==expect,"transport encounter toggle");
            if (!expect) {
                require(t.view.phase==Phase::arriving && !t.view.stops && !t.view.site &&
                    t.view.scene==Scene::none && !t.view.contact,"no encounters of any type in flight");
                t.advance(1,{});
                const auto result=t.transfer();
                require(!result.minutes && !result.site && !result.pair,"no duplicate travel time or group while riding");
            } else if (sites) require(t.view.scene==Scene::vanilla,"site retained on foot or opted-in drive");
            else require(t.view.hostile()==(kind==0) && t.view.group()==(kind!=2),"matching road encounter kind");
        }
    const Vec driver{7750,0,0},car{7700,0,0};
    const auto moved=route->roadside(100,driver,car,550,2);
    require(moved && horizontal(moved->front()-driver)>=420 &&
        horizontal(moved->front()-car)>=550 && horizontal(moved->back()-car)>=550 &&
        horizontal(moved->front()-moved->back())>=230,"parked car displaces both planned group positions");
    require(!route->roadside(100,driver,car,3000,2) &&
        !route->roadside(100,{7750,0,600},car,300,2) && !route->roadside(1995,driver,car,300,2),
        "no spawning inside oversize vehicle, across levels, or past destination");
    require(!route->roadside(100,{NAN,0,0},car,300,2),"no group for a non-finite driver");
    std::cout<<"PASS recheck group clearance around actual parked vehicle and driver\n";
    for (bool hostile:{true,false}) for (int perception:{1,10}) for (bool hide:{true,false}) {
        Config c;
        c.vehicleEncounters=true;c.ride={road,11,12,1};c.uncertainGroups=hide;
        c.hostile=hostile?100:0;c.rate=c.friendly=100;c.limit=1;c.nativeSites=false;
        const Special sp{1,perception,1,1,1,1,1};
        Journey drive(1,60,{},route,"",c,580,4);
        drive.begin(sp,580);
        drive.view.bonus=25;
        drive.advance(999,sp);
        const auto& v=drive.view;
        require(v.roadGroup() && v.count()==2 && v.hostile()==hostile && v.uncertain()==(hide && perception<6),
            "two driver choices regardless of identification");
        for (int i=0;i<2;i++) require(v.choices[i].stat<0 && v.choices[i].chance==100 &&
            v.choices[i].minutes==0,"driver choices have no roll or time cost");
        require(!drive.input(Input::third) && !drive.input(Input::fourth) && v.phase==Phase::choice,
            "no hidden attack or old approach shortcut");
        auto meet=drive;
        const auto eta=v.eta;
        drive.input(Input::first);
        require(v.phase==Phase::moving && v.scene==Scene::none && v.eta==eta && v.delay==0 &&
            !v.lastRoll && v.bonus==25 && !v.contact && !v.battle && !v.firstStrike,
            "driving past is immediate and consumes no information bonus");
        drive.advance(999,sp);drive.advance(1,sp);
        const auto passed=drive.transfer();
        require(!passed.pair && !passed.site && !passed.minutes && !passed.attack && !passed.firstStrike,
            "driving past does not spawn or attack at destination");
        meet.input(Input::previous);
        require(meet.view.selected==1,"driver selection wraps to second option");
        meet.input(Input::accept);
        const auto& m=meet.view;
        require(m.phase==Phase::result && m.contact && m.battle==hostile && !m.lastRoll && !m.delay &&
            !m.lost() && !m.spotted() && !m.firstStrike && m.shownBattle()==(hostile && !m.uncertain()),
            "driver meeting respects allegiance and conceals it until confirmation");
        auto abort=meet;
        abort.cancel();
        require(abort.view.phase==Phase::preview && !abort.view.contact && !abort.view.stops,"discard pending driver meeting on reset");
        meet.input(Input::accept);
        const auto meeting=meet.transfer();
        require(meeting.rideSeconds>0 && meeting.rideSeconds<passed.rideSeconds && passed.rideSeconds==240,
            "stop only bills the route to the group. Passing adds no time");
        require(meeting.pair && !meeting.attack && !meeting.firstStrike && !meeting.minutes,
            "driver can stop and meet, never initiate an attack");
    }
    std::cout<<"PASS drive past and stop to meet for eight PER, allegiance and uncertainty combinations\n";
    require(!Config{}.vehicleEncounters,"ground stops off by default");
    const auto bend=std::make_shared<Route>(std::vector<Vec>{{0,0,0},{35000,0,0},{35000,35000,0}});
    Config drive;
    drive.ride={road,11,12,1};
    Journey carTrip(1,60,{},bend,"",drive,1439,4);
    require(carTrip.view.remaining==2 && carTrip.view.rideSecondsLeft==120 && carTrip.view.eta==1,
        "car clock uses the whole road, not the chord, across midnight");
    drive.pace=8;
    drive.ride.mode=air;
    Journey flight(1,60,{},bend,"",drive,1439,4);
    require(flight.view.rideSecondsLeft==40 && flight.view.remaining==1,"1 km takes 40 game seconds by air");
    flight.refreshTime(1439,19);
    require(flight.view.eta==1439,"short flights can arrive in the current minute");
    flight.refreshTime(1439,20);
    require(flight.view.eta==0,"short flights use the current second across midnight");
    carTrip.begin({},1439);flight.begin({},1439);
    carTrip.advance(1,{});flight.advance(1,{});
    require(std::abs(carTrip.view.travelled-110)<1.e-6 && std::abs(flight.view.travelled-220)<1.e-6 && carTrip.view.rideSecondsLeft>flight.view.rideSecondsLeft,
        "vehicle map multipliers");
    const auto holdAt=flight.view.travelled;
    require(flight.input(Input::hold),"pause input");flight.advance(20,{});
    require(holdAt==flight.view.travelled,"pause a flight");
    flight.cancel();
    require(flight.view.rideSecondsLeft==40 && !flight.view.travelled && !flight.view.rideSecondsElapsed,"cancel restores whole flight");
    rideClockChecks();
    const auto winding=std::make_shared<Route>(std::vector<Vec>{{0,0,0},{0,70000,0},{35000,70000,0},{35000,0,0}});
    drive.ride.mode=road;
    Journey detour(1,60,{},winding,"",drive,1439,4);
    require(detour.view.rideSecondsLeft==300 && detour.view.mapSeconds<500./55.,"steep detour animation cap preserves clock");
    for (int speed:{25,100,400}) for (int carSpeed:roadPaces) for (int airSpeed:airPaces) {
        drive.speed=speed;
        drive.roadPace=carSpeed;
        drive.airPace=airSpeed;
        drive.ride.mode=road;
        Journey land(1,60,{},bend,"",drive,0,4);
        drive.ride.mode=air;
        Journey sky(1,60,{},bend,"",drive,0,4);
        require(land.view.rideSecondsLeft==int(std::ceil(3600./carSpeed)) &&
            sky.view.rideSecondsLeft==int(std::ceil(3600./airSpeed)) &&
            land.view.rideSecondsLeft>sky.view.rideSecondsLeft &&
            land.view.mapSeconds>sky.view.mapSeconds,"every speed preset and map slider");
    }
    drive.advanceTime=false;
    Journey frozen(1,60,{},bend,"",drive,0,4);
    frozen.begin({},0);frozen.advance(400,{});frozen.advance(1,{});
    require(!frozen.transfer().minutes && !frozen.transfer().rideSeconds,"no mounted charge with clock disabled");
    std::cout<<"PASS vehicle catalog, light plugins, direct flight and 36 transport/encounter combinations\n";
}
void stopHereChecks() {
    const auto path=std::make_shared<Route>(std::vector<Vec>{{0,0,0},{0,35000,0},{0,35000,0},{35000,35000,0}});
    Config quiet;quiet.rate=0;
    Journey walk(77,60,{},path,"Gate",quiet,1438,13);
    require(!walk.input(Input::stop) && !walk.stopHere(1),"preview cannot stop");
    require(walk.begin({},1438) && !walk.stopHere(0),"no teleport or minute at the starting line");
    walk.advance(10,{});
    require(!walk.stopHere(-1) && !walk.stopHere(NAN) && !walk.stopHere(INFINITY) &&
        !walk.stopHere(walk.view.travelled+1),"reject invalid or future frames");
    require(walk.stopHere(510.5) && walk.view.stopped && walk.view.phase==Phase::closing &&
        !walk.view.remaining && walk.view.travelled==510.5 && walk.view.eta==6,
        "use the visible frame at the bend, not the later clock sample");
    auto transfer=walk.transfer();
    require(length(transfer.where-Vec{735,35000,0})<.1f && transfer.world==60 &&
        transfer.minutes==8 && !transfer.rideSeconds && !walk.input(Input::stop) &&
        !walk.input(Input::hold) && !walk.stopHere(490),"one partial transfer, once");
    walk.cancel();
    require(walk.view.phase==Phase::preview && !walk.view.stopped && !walk.view.travelled &&
        !walk.view.elapsed && walk.view.remaining==15,"loss of session still resets to departure");
    walk.begin({},0);walk.advance(.1,{});
    require(walk.input(Input::hold),"pause first");
    const auto marker=walk.view.position.point;
    walk.advance(999,{});
    require(walk.input(Input::stop) && !walk.view.paused && walk.view.stopped &&
        length(walk.transfer().where-marker)<.01f && walk.transfer().minutes==1,
        "stop during pause at exact position and bill at least one minute");
    walk.cancel();walk.begin({},0);walk.advance(999,{});
    require(walk.view.phase==Phase::arriving && walk.input(Input::stop) && !walk.view.stopped &&
        walk.transfer().minutes==15 && walk.transfer().where.x==35000,"arrival still counts as arrival");

    Config hostile;hostile.rate=hostile.hostile=100;
    const Special high{10,10,10,10,10,10,10};
    Journey group(78,60,{},path,"Gate",hostile,800,9);
    group.begin(high,800);group.advance(999,high);
    const auto here=group.view.travelled;
    require(group.view.phase==Phase::choice && !group.stopHere(here-1) && group.input(Input::stop) &&
        !group.transfer().pair && group.transfer().actors().empty(),"no group created by stop at a choice");
    group.cancel();group.begin(high,800);group.advance(999,high);
    require(group.input(Input::third) && group.view.firstStrike && group.view.contact && group.view.battle &&
        group.input(Input::stop),"unconfirmed encounter result can be stopped");
    transfer=group.transfer();
    require(!transfer.attack && !transfer.firstStrike && !transfer.pair && transfer.spots.empty() &&
        !group.view.contact && !group.view.battle && !group.view.firstStrike && !group.view.shownSize() &&
        group.view.scene==Scene::none && group.view.travelled==here,"no unconfirmed first strike leaks into stop");
    group.cancel();group.begin(high,800);group.advance(999,high);
    require(group.input(Input::second) && group.view.delay==8 && group.input(Input::accept),"detour");
    group.advance(.5,high);
    require(group.input(Input::stop) && group.transfer().minutes==8+int(std::ceil(group.view.travelled*.06/4)),
        "preserve detour minutes once");
    const Site site{10,0x2e503,60,{0,14000,40},{250,250,160},0};
    Journey native(79,60,{},path,"Gate",quiet,0,9,{&site,1});
    native.begin({},0);native.advance(999,{});
    require(native.view.site==10 && native.input(Input::stop) && !native.transfer().site &&
        !native.transfer().pair && !native.view.investigate,"stop does not request a vanilla quest");

    for (bool clock:{false,true}) {
        quiet.advanceTime=clock;
        Journey foot(80,60,{},path,"Gate",quiet,0,1);
        foot.begin({},0);foot.advance(5,{});
        require(foot.input(Input::stop) && foot.transfer().minutes==(clock?5:0),"partial walking clock switch");
        quiet.ride={Transport::road,11,12,1};
        Journey car(81,60,{},path,"Gate",quiet,1439,1);
        car.begin({},1439,58);car.advance(3,{});
        require(car.stopHere(201) && car.view.rideSecondsElapsed==25 && !car.view.rideSecondsLeft &&
            car.view.eta==0 && !car.transfer().minutes && car.transfer().rideSeconds==(clock?25:0),
            "partial road transfer uses seconds including midnight carry");
        quiet.ride.mode=Transport::air;
        Journey air(82,60,{},path,"Gate",quiet,0,1);
        air.begin({},0);air.advance(2,{});
        require(!air.input(Input::stop) && !air.stopHere(201,Vec{}) && !air.stopHere(201,Vec{NAN,0,1}) &&
            air.view.phase==Phase::moving,"no flight transfer without landing");
        require(air.stopHere(201,Vec{0,14070,52}) && air.transfer().where.z==52 &&
            !air.transfer().minutes && air.transfer().rideSeconds==(clock?9:0),
            "land on dry surface, only charge for the flight already shown");
        quiet.ride={};
    }
    std::cout<<"PASS stop here: rendered coordinates, pause, delays, encounters, arrival, vehicles and rollback\n";
}
void tipBonusChecks() {
    const auto path=std::make_shared<Route>(std::vector<Vec>{{0,0,0},{0,70000,0}});
    Config mixed;mixed.tales.enabled=false;mixed.rate=100;mixed.hostile=50;mixed.friendly=0;mixed.limit=2;
    // Every initial story can succeed. The same character has a base 40% sneak chance.
    const Special sp{10,10,1,10,10,1,1};
    int pairs=0,changed25=0,changed15=0,example=0;
    for (unsigned seed=1;seed<=512;++seed) {
        Journey help(1,60,{},path,"Gate",mixed,600,seed);
        help.begin(sp,600);help.advance(999,sp);
        if (help.view.phase!=Phase::choice || help.view.group()) continue;
        auto advice=help;
        require(help.input(Input::first) && help.view.bonus==25 &&
            advice.input(Input::second) && advice.view.bonus==15,"earn both tips from a real story roll");
        auto control=help;
        control.view.bonus=0; // isolate the modifier without changing the RNG state
        for (auto* j:{&control,&advice,&help}) {
            require(j->input(Input::accept),"continue after earning tip");
            j->advance(999,sp);
        }
        if (help.view.phase!=Phase::choice || !help.view.hostile()) continue;
        ++pairs;
        for (auto* j:{&control,&advice,&help}) {
            const auto& v=j->view;
            const auto tip=v.bonus;
            require(v.scene==control.view.scene && v.travelled==control.view.travelled &&
                v.choices[0].chance==40+tip && v.choices[1].chance==37+tip &&
                v.choices[2].chance==100 && v.choices[3].stat<0,
                "tip changes displayed SPECIAL chances and respects the cap");
            require(j->input(Input::first) && v.lastRoll==control.view.lastRoll &&
                v.won==(v.lastRoll<=40+tip) && v.battle!=v.won && !v.bonus,
                "the same roll uses the displayed chance and spends the tip once, win or lose");
        }
        if (help.view.won && !control.view.won) ++changed25;
        if (advice.view.won && !control.view.won) ++changed15;
        if (!example && help.view.won && !advice.view.won) example=help.view.lastRoll;
    }
    require(pairs>50 && changed25>changed15 && changed15>0 && example>55 && example<=65,
        "a real passing roll must separate 40, 55 and 65 percent chances");
    std::cout<<"PASS tip pairs="<<pairs<<", wins gained at +15="<<changed15<<", +25="<<changed25
             <<", same roll "<<example<<" vs 40/55/65 = fail/fail/success\n"<<std::flush;

    const auto longer=std::make_shared<Route>(std::vector<Vec>{{0,0,0},{0,126000,0}});
    Config storyOnly=mixed;storyOnly.limit=3;storyOnly.hostile=0;
    Journey skip(2,60,{},longer,"Gate",storyOnly,600,10);
    skip.begin(sp,600);skip.advance(999,sp);
    require(skip.input(Input::first) && skip.view.bonus==25 && skip.input(Input::accept),"first story");
    skip.advance(999,sp);
    require(skip.input(Input::third) && !skip.view.lastRoll && !skip.view.delay &&
        skip.view.bonus==25 && skip.input(Input::accept),"passing a story without a check keeps the tip");
    skip.advance(999,sp);
    require(skip.view.choices[1].chance==100 && skip.view.bonus==25 && skip.input(Input::second) &&
        skip.view.bonus==15,"next actual check spends the tip and replaces it without stacking");
    std::cout<<"PASS tip kept on skip, consumed by next check, never stacked\n";
}
void flightRecoveryChecks() {
    using namespace std::chrono_literals;
    using Watch=rb::ride::FlightMapRecovery;
    using Step=Watch::Step;
    const auto now=rb::ride::Time{}+1s;
    Watch gate;
    require(gate.poll(now,false,true,true)==Step::live,"unrelated map loss never requests reopen");
    gate.watch(now);
    require(gate.poll(now+10ms,true,true,true)==Step::waiting &&
        gate.poll(now+26ms,true,true,true)==Step::live && !gate.watching,"still visible after M");
    gate.watch(now);
    require(gate.poll(now+12ms,true,true,true)==Step::waiting &&
        gate.poll(now+159ms,false,true,true)==Step::waiting &&
        gate.poll(now+162ms,false,true,true)==Step::reopen &&
        gate.poll(now+362ms,false,true,true)==Step::waiting &&
        gate.poll(now+380ms,true,true,true)==Step::waiting &&
        gate.poll(now+400ms,true,true,true)==Step::live && !gate.watching,
        "only one open request after final frame, then wait for map confirmation");
    gate.watch(now);
    require(gate.poll(now+180ms,false,true,false)==Step::waiting &&
        gate.poll(now+225ms,false,false,false)==Step::lost && !gate.watching,
        "never take focus from another modal or revive a lost journey");
    gate.watch(now);
    require(gate.poll(now+200ms,false,true,true)==Step::reopen &&
        gate.poll(now+1750ms,false,true,true)==Step::waiting &&
        gate.poll(now+1800ms,false,true,true)==Step::lost && !gate.watching,
        "timeout is bounded even if dispatch succeeded");
    const auto path=std::make_shared<Route>(std::vector<Vec>{{0,0,900},{0,70000,0}});
    Config flying;
    flying.ride={Transport::air,11,12,1};
    Query q{60,{},path->points.back(),true,3.8f,1024,flying.ride};
    Journey trip(84,60,{},path,"",flying,0,3);
    trip.begin({},0);trip.advance(1,{});
    Graph empty;
    require(trip.requestStop(10,nullptr,q)==StopDecision::invalid &&
        trip.requestStop(10,&empty,q)==StopDecision::invalid &&
        trip.requestStop(trip.view.total,&empty,q)==StopDecision::invalid &&
        !trip.view.landingNotice && trip.view.phase==Phase::moving,
        "a missing or invalid surface and stale commands are not failed landing probes");
    trip.advance(999,{});
    require(trip.requestStop(trip.view.total,nullptr,q)==StopDecision::transfer && !trip.view.stopped &&
        !trip.view.landingNotice && trip.transfer().rideSeconds>0,"full flight arrival still completes");
    std::cout<<"PASS flight map recovery: visible, closed, timeout, lost focus, invalid state and arrival\n";
}
void travelChecks() {
    flightRecoveryChecks();
    tipBonusChecks();
    stopHereChecks();
    vehicleChecks();
    regionChecks();
    require(!Config{}.metric && !Config{}.korean && distanceText(1609.344,false)=="1.00 mi" &&
        distanceText(431.7,false)=="0.27 mi" && distanceText(3,false)=="<0.01 mi" &&
        distanceText(0,false)=="0.00 mi" && distanceText(431.7,true)=="432 m" &&
        distanceText(1609.344,true)=="1.61 km","English miles default and unit conversion");
    const auto route=std::make_shared<Route>(std::vector<Vec>{{0,0,0},{0,35000,0},{0,35000,0},{35000,35000,0}});
    const auto shortRoute=std::make_shared<Route>(std::vector<Vec>{{0,0,0},{0,210,0}});
    require(route->total()==1000 && route->at(500).point.y==35000 && route->at(750).point.x==17500,"route interpolation");
    const Special high{10,10,10,10,10,10,10}, low{1,1,1,1,1,1,1};
    Config off; off.rate=0;
    Journey simple(1,60,{},route,"Gate",off,1437,9);
    simple.view.blocked=Block::weight;
    require(!simple.begin(high,1437) && simple.view.phase==Phase::preview,"overweight preflight");
    simple.view.blocked=Block::none;
    require(simple.view.remaining==15 && simple.view.eta==12,"time and midnight rollover");
    bool refused=false;
    try { (void)simple.transfer(); } catch (const std::logic_error&) { refused=true; }
    require(refused && simple.begin(high,1437) && !simple.begin(high,1437),"confirm exactly once");
    simple.advance(1,high);
    require(simple.view.travelled==55 && simple.input(Input::hold),"speed and pause");
    simple.advance(30,low);
    require(simple.view.travelled==55 && simple.input(Input::hold),"pause does not advance");
    simple.advance(999,high);
    require(simple.view.phase==Phase::arriving && simple.view.remaining==0,"arrival");
    simple.advance(1,high);
    require(simple.transfer().minutes==15 && !simple.transfer().pair && simple.transfer().where.x==35000,"destination");
    Config fastMap=off, slowWalk=off;
    fastMap.speed=200;
    slowWalk.pace=2;
    Journey quick(1,60,{},route,"Gate",fastMap,600,1);
    Journey walking(1,60,{},route,"Gate",slowWalk,600,1);
    quick.begin(high,600);walking.begin(high,600);
    quick.advance(1,high);walking.advance(1,high);
    require(quick.view.travelled==110 && quick.view.eta==615 &&
        walking.view.travelled==55 && walking.view.eta==630,"map seconds and game minutes are independent");
    quick.advance(10,high);walking.advance(10,high);
    require(quick.view.phase==Phase::arriving && walking.view.phase==Phase::moving &&
        walking.view.elapsed+walking.view.remaining==30,"map speed does not change the game clock");
    Config hostile;hostile.hostile=hostile.rate=100;
    Journey tiny(2,60,{},shortRoute,"",hostile,10,9);
    tiny.begin(low,10);tiny.advance(2,low);
    require(tiny.view.phase==Phase::moving,"short hop must be cancellable");
    tiny.advance(2,low);
    require(tiny.view.phase==Phase::arriving && tiny.view.stops==0,"short hop never produces encounter");
    Site sites[]={
        {10,0x2e503,60,{0,14000,40},{250,250,160},0},
        {11,0x2e504,60,{0,14500,0},{250,250,160},0}, // too close to the first
        {12,0x2dfe5,61,{0,26000,0},{250,250,160},0}, // different world
        {13,0x2e503,60,{500,30000,0},{250,250,160},0}, // misses trigger volume
        {14,0x2e505,60,{9000,35000,5000},{250,250,160},0}, // stacked
        {15,0x2e504,60,{14000,35000,0},{250,250,160},0}};
    Journey vanilla(1,60,{},route,"Gate",off,0,1,sites);
    vanilla.begin(low,0);vanilla.advance(30,low);
    require(vanilla.view.site==10 && vanilla.view.count()==2 && !vanilla.input(Input::third),"only real route triggers");
    vanilla.input(Input::second);vanilla.advance(30,low);
    require(vanilla.view.site==15 && vanilla.view.stops==2,"pass by without firing, filter wrong world, height and width");
    vanilla.input(Input::first);
    const auto visit=vanilla.transfer();
    require(visit.site==15 && !visit.pair && length(visit.where-Vec{14000,35000,0})<.01f,
        "vanilla visit uses the route and never spawns a second enemy");
    off.nativeSites=false;
    Journey quiet(1,60,{},route,"Gate",off,0,1,sites);
    quiet.begin(low,0);quiet.advance(30,low);
    require(quiet.view.phase==Phase::arriving,"disable native sites separately");
    unsigned failures=0,storyCount=0,types=0;
    for (unsigned seed=1;seed<=150;++seed) {
        Journey game(7,60,{},route,"",hostile,800,seed);
        game.begin(low,800);game.advance(999,high);
        auto& v=game.view;
        require(v.phase==Phase::choice && v.stops==1 && v.special==high && v.hostile(),"stop at first offer and sample SPECIAL");
        const double here=v.travelled;
        game.advance(99,low);
        require(v.travelled==here && v.choices[0].chance==100 && v.choices[1].chance==100,"choice freezes simulation");
        game.input(Input::first);game.advance(99,high);
        require(v.phase==Phase::result && !v.battle && v.won && v.delay==2 && v.travelled==here,"stealth");
        game.input(Input::accept);game.advance(999,high);
        require(v.phase==Phase::choice && v.stops==2 && v.travelled>here,"next encounter");
        game.input(Input::second);
        require(v.delay==8 && !v.battle && v.eta==825,"detour time");
        game.cancel();
        require(v.phase==Phase::preview && v.travelled==0 && !v.battle && v.elapsed==0,"rollback on session reset");
        game.begin(high,800);game.advance(999,high);
        require(v.travelled==here && v.stops==1,"same itinerary");
        game.input(Input::previous);
        require(v.selected==3 && game.input(Input::previous),"controller navigates the fourth option");
        require(v.selected==2 && game.input(Input::accept) && v.battle && v.firstStrike,"first strike check");
        game.input(Input::accept);
        auto t=game.transfer();
        require(t.pair && t.firstStrike && t.minutes<15 && length(t.spots[0]-t.where)>399 && (t.spots.size()==1 || length(t.spots[1]-t.spots[0])>=230),"interrupt at encounter");
        Journey fail(7,60,{},route,"",hostile,800,seed);
        fail.begin(low,800);fail.advance(999,low);
        require(fail.view.choices[0].chance==22 && fail.view.choices[1].chance==37,"low stats");
        fail.input(seed%2?Input::first:Input::second);
        failures+=fail.view.battle;
        require(fail.view.battle==!fail.view.won && !fail.view.firstStrike,"failed stealth or evasion leads to fight");
        const auto delay=seed%2?2:fail.view.won?8:13;
        require(fail.view.delay==delay && fail.view.eta==815+delay &&
            fail.view.elapsed+fail.view.remaining==15+delay,"detour costs five extra minutes only on failure");
        const int rolled=fail.view.lastRoll;
        fail.cancel();
        fail.begin(low,800);fail.advance(999,low);fail.input(seed%2?Input::first:Input::second);
        require(fail.view.lastRoll==rolled,"same preview does not reroll a check on cancel");
        auto cfg=hostile;cfg.tales.enabled=false;cfg.hostile=cfg.friendly=0;cfg.advanceTime=false;cfg.limit=1;
        Journey event(7,60,{},route,"",cfg,800,seed);
        event.begin(high,800);event.advance(99,high);
        require(!event.input(Input::fourth) && event.view.count()==3,"story rejects group action");
        types|=1u<<int(event.view.scene);
        event.input(Input::first);event.input(Input::accept);event.advance(99,high);event.advance(2,high);
        auto done=event.transfer();
        require(done.minutes==0 && !done.pair && event.view.stops==1 && event.view.bonus>0,"story, limit and no clock adjustment");
        storyCount+=1;
    }
    require(failures>65 && failures<150 && storyCount==150 && types==112,"distribution and variety");
    const Progress atWar{true,true,false,false,true};
    Population late{76,atWar,atWar};
    for (const auto s:enemies) {
        auto current=late;
        const auto roster76=roster(s,60,current);
        require(roster76 && affiliation(s),"all enemy pairs and affiliations");
        current.level=1;
        if (s==Scene::mutant || s==Scene::gunner || s==Scene::yaoGuai)
            require(!roster(s,60,current),"higher minimum level");
        else require(roster(s,60,current).leader!=roster76.leader,"higher leader tier");
        if (political(s)) {
            require(!roster(s,61,late) && !roster(s,60,{}),"no premature or out-of-world patrols");
            for (int mask=0;mask<32;++mask) {
                const Progress progress{bool(mask&1),bool(mask&2),bool(mask&4),bool(mask&8),bool(mask&16)};
                current.brotherhood=current.railroad=progress;
                require(bool(roster(s,60,current))==(mask==19),"only encountered, expelled and hostile living factions");
            }
        }
        current=late;
        current.blocked[std::size_t(s)]=true;
        require(!roster(s,60,current),"blocked actor or faction removed");
    }
    require(roster(Scene::raider,60,{20}).leader==0x758b0 &&
        roster(Scene::raider,60,{21}).leader==0x758b1 && roster(Scene::raider,60,{21}).partner==0xeb310 &&
        roster(Scene::feral,60,{22}).leader==0x165790 && !roster(Scene::gunner,60,{7}) &&
        roster(Scene::gunner,60,{8}).leader==0x20f489 && roster(Scene::gunner,60,{100}).leader==0x7050a,
        "level gates, previous tier partner, protected ghoul removed and highest band");
    unsigned possible=0,seen=0,misses=0;
    for (const auto s:enemies) possible|=1u<<int(s);
    for (const auto s:civilians) possible|=1u<<int(s);
    for (unsigned seed=1;seed<=220;++seed) {
        auto neutral=hostile;
        neutral.hostile=0;neutral.friendly=100;neutral.uncertainGroups=true;
        auto hidden=hostile;hidden.uncertainGroups=true;
        Journey friends(1,60,{},route,"",neutral,0,seed,{},late);
        Journey foes(1,60,{},route,"",hidden,0,seed,{},late);
        auto& f=friends.view;
        auto& h=foes.view;
        for (auto* trip:{&friends,&foes}) {
            trip->begin(low,0);trip->advance(999,low);
            auto& v=trip->view;
            seen|=1u<<int(v.scene);
            require(v.phase==Phase::choice && v.count()==4 && v.uncertain() && !v.peaceful() &&
                !v.danger() && std::string(v.shownScene())=="group","no identity or colour leak");
        }
        require(!f.hostile() && h.hostile(),"different real dispositions");
        for (int i=0;i<4;++i) {
            const auto a=f.choices[i],b=h.choices[i];
            require(a.stat==b.stat && a.chance==b.chance && a.minutes==b.minutes,"identical costs and odds");
        }
        for (auto* trip:{&friends,&foes}) {
            auto& v=trip->view;
            const auto kind=v.scene;
            require(trip->input(Input::fourth) && v.contact && !v.lastRoll && !v.firstStrike &&
                v.battle==v.hostile() && !v.shownBattle() && std::string(v.shownScene())=="group","approach without free damage");
            trip->input(Input::accept);
            const auto contact=trip->transfer();
            require(contact.pair && !contact.attack && !contact.firstStrike && contact.minutes==v.elapsed &&
                contact.pair.partner==roster(kind,60,late).partner,"approach using verified roles");
            trip->cancel();
            require(!v.contact && !v.battle && v.scene==Scene::none && !v.firstStrike,"reset contact");
            trip->begin(low,0);trip->advance(999,low);
            trip->input(Input::third);
            if (!v.won) ++misses;
            require(v.contact && v.battle && v.shownBattle() && v.firstStrike==v.won && v.scene==kind && !v.delay,
                "attacking even civilians provokes combat even on a miss");
            trip->input(Input::accept);
            require(trip->transfer().attack && trip->transfer().firstStrike==v.won,"send intent and hit separately");
            trip->cancel();
            trip->begin(low,0);trip->advance(999,low);trip->input(Input::first);
            require(v.contact==!v.won && v.battle==(!v.won && v.hostile()),"failed stealth meets civilians peacefully");
            if (!v.won) {
                require(v.spotted() && !v.lost() && !v.shownBattle() && v.delay==2,"close contact, no forced damage or leak");
                trip->input(Input::accept);
                const auto close=trip->transfer();
                const auto distance=horizontal(close.spots[0]-close.where);
                require(distance>=365 && distance<=421 && distance+105<horizontal(contact.spots[0]-contact.where)
                    && close.spots.size()==contact.spots.size() && (close.spots.size()==1 || horizontal(close.spots[1]-close.spots[0])>=230) && !close.attack && !close.firstStrike &&
                    close.minutes==v.elapsed,"close point before regular formation, same route and clock");
            }
            trip->cancel();
            trip->begin(low,0);trip->advance(999,low);trip->input(Input::second);
            if (!v.won) {
                require(v.lost() && !v.spotted() && !v.shownBattle() && v.delay==13 && v.eta==28,
                    "lost time plus ordinary detour with hidden disposition");
                trip->input(Input::accept);
                const auto lost=trip->transfer();
                require(lost.minutes==v.elapsed && !lost.attack && !lost.firstStrike &&
                    horizontal(lost.spots[0]-contact.spots[0])==0,"failed detour at normal distance");
            }
            trip->cancel();
            auto threshold=low;threshold[1]=6;
            trip->begin(threshold,0);trip->advance(999,threshold);
            require(v.identified() && !v.uncertain() && v.danger()==v.hostile() &&
                std::string(v.shownScene())==name(kind),"inclusive PER threshold");
            trip->cancel();
            v.config.uncertainGroups=false;
            trip->begin(low,0);trip->advance(999,low);
            require(!v.identified() && !v.uncertain() && std::string(v.shownScene())==(v.hostile()?"hostile":"friendly"),
                "low PER with default setting only hides group name");
            if (v.hostile()) {
                require(!v.friendlyWalk() && v.count()==4,"known hostiles keep all four tactics");
            } else {
                require(v.friendlyWalk() && v.count()==2 && v.choices[0].stat<0 && v.choices[1].stat<0 &&
                    !v.choices[0].minutes && !v.choices[1].minutes,"known friendly disposition even below name threshold");
                require(!trip->input(Input::third) && !trip->input(Input::fourth),"no hidden foot attack");
                auto pass=*trip;
                pass.view.bonus=25;
                const int start=pass.view.elapsed;
                require(pass.input(Input::previous) && pass.view.selected==1 && pass.input(Input::accept) &&
                    pass.view.phase==Phase::moving && pass.view.elapsed==start && !pass.view.delay &&
                    !pass.view.contact && !pass.view.battle && !pass.view.lastRoll && pass.view.bonus==25,
                    "recognized friendly pass is immediate and keeps intel");
                require(trip->input(Input::first) && v.contact && !v.battle && !v.lastRoll && !v.firstStrike &&
                    !v.spotted() && !v.lost() && v.phase==Phase::result,"approach waits for confirmation");
                auto stopped=*trip;
                require(stopped.input(Input::stop) && !stopped.transfer().pair && stopped.transfer().actors().empty(),
                    "stop at confirmation does not create a friendly group");
                require(trip->input(Input::accept) && trip->transfer().pair && !trip->transfer().attack,
                    "peaceful transfer only after confirmation");
            }
        }
    }
    require(seen==possible && misses>0 && misses<440,"all ten groups, including both outcomes");
    auto cliff=std::make_shared<Route>(std::vector<Vec>{{0,0,0},{0,0,35000}});
    Journey unsafe(1,60,{},cliff,"",hostile,0,10);
    unsafe.begin(low,0);unsafe.advance(999,low);
    require(unsafe.view.phase==Phase::arriving && unsafe.view.stops==0,"no group on unsafe elevation");
    std::cout<<"PASS all ten core groups, level tiers, 64 faction states, PER, civilian attack, peaceful approach, close detection and detour penalty\n";
    std::cout<<"PASS journey timing, units, vanilla sites, SPECIAL, all story types, first strike, stealth, evasion and cancellation\n";
}
