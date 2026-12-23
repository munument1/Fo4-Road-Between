#include "Nav.h"
#include "Routes.h"
#include "Dashes.h"
#include "Journey.h"
#include "map/RouteLink.h"
#include <nlohmann/json.hpp>
#include <chrono>
#include <cmath>
#include <fstream>
#include <iostream>
#include <stdexcept>

namespace api = fo76mm::routes;
namespace map = rb::fusion;
using rb::Id;
using json=nlohmann::json;
using Clock=std::chrono::steady_clock;
static_assert(api::kVersion==map::version && api::kMessageType==map::type);
static_assert(std::string_view(api::kReceiverPluginName)==map::receiver);
static_assert(sizeof(map::Message)==sizeof(api::RouteMessage));
static_assert(offsetof(api::RouteMessage,accepted)==offsetof(map::Message,accepted));
static_assert(offsetof(api::RouteMessage,reply)==offsetof(map::Message,reply));
static int replies=0;
void require(bool ok,const std::string& e) { if (!ok) throw std::runtime_error(e); }
void reply(const char* text) {
    auto d=map::parseReply(text,77);
    require(d && d->knownZ && d->point.z==3 && d->name=="지도" && d->world==60,"reply mismatch");
    ++replies;
}
struct Mock {
    api::RouteStore routes;
    bool failSecond=false;
    std::vector<json> raw;
    bool operator()(map::Message& m) {
        require(m.magic==api::kMessageType && m.version==1 && !m.accepted && m.length==std::strlen(m.json),"wire mismatch");
        std::string err;
        auto request=api::Parse({m.json,m.length},err);
        require(request.has_value(),"Fusion Map rejected: "+err);
        const auto& r=*request;
        if (r.op=="route") {
            if (failSecond && r.route.id.ends_with(".01")) return true;
            if (!routes.Put(r.route)) return true;
            raw.push_back(json::parse(m.json));
        } else if (r.op=="routeClear") routes.Erase(r.route.id);
        else if (r.op=="pickDestination") {
            require(m.reply!=nullptr && r.sequence==77,"picker sequence");
            m.reply(api::PickedReply(r.sequence,{60,1,2,3,"지도"}).c_str());
        } else require(r.op=="pickClose" && r.sequence==77,"unexpected op");
        m.accepted=1;
        return true;
    }
};
void protocol() {
    Mock m;
    map::Bridge b{std::ref(m)};
    require(b.pick(77,reply) && replies==1 && b.withdraw(77),"pick or withdraw");
    require(!map::parseReply(api::CancelledReply(77),78),"stale pick");
    auto c=map::parseReply(api::CancelledReply(77),77);
    require(c && c->cancelled,"cancellation");
    require(!map::parseReply("{",77) && !map::parseReply("null",77),"malformed callback");
    auto pos=map::parseReply(api::PickedReply(77,{0xfe010800,1,2,{}, {}}),77);
    require(pos && !pos->knownZ && pos->world==0xfe010800,"ground pick");
    api::Route other;
    other.id="OtherPlugin";
    m.routes.Put(other);
    require(b.draw(60,{{0,0},{0,20},{20,40}},"도착점") && m.routes.All().size()==3,"draw");
    require(b.draw(60,{{0,0},{20,40}},"") && m.routes.All().size()==2,"shorter redraw");
    m.failSecond=true;
    require(!b.draw(60,{{0,0},{0,20},{20,40}},"") && m.routes.All().size()==1 &&
            m.routes.All()[0].id==other.id && b.count()==0,"partial draw rollback");
    auto curve=map::simplify({{0,0},{1,1},{50000,0},{50000,50000}},map::Options{});
    require(curve.size()==3,"bend detection");
    std::cout<<"PASS Fusion Map v1 wire, picker, cancellation, stale reply, rollback and isolation\n";
}
rb::Vec vec(const json& pos) { return {pos.at(0),pos.at(1),pos.size()>2?pos.at(2).get<float>():0.f}; }
void dashChecks() {
    using namespace rb::dashes;
    const auto near=[](double a,double b){return std::abs(a-b)<.0001;};
    const Map map{{-100,200,400,-200},1000,1200};
    require(map.valid() && !Map{{1,1,1,0},500,400}.valid(),"map extent");
    double px,py;
    map.project({0,0},Transform{},px,py);
    require(px==200 && py==600,"non-square map");
    Transform t;
    require(!t.parent(0,0,0,0,0) && t.parent(2,10,5,1,2) && t.parent(.5,3,1,0,0),"parent validation");
    map.project({1,2},t,px,py);
    require(near(px,217) && near(py,586.5),"child map placement");
    require(matches("NewMap","newmap") && !matches("Map","Map2") && !matches("",""),"world scope");
    Camera cam{{1,0,0,0, 0,1,1,0, 0,0,1,0, 0,0,0,10},0,1,1,0,1280,720};
    const auto deck=cam.project({0,0,1}),river=cam.project({0,0,0});
    require(deck.x==640 && deck.y==324 && river.y==360,"camera uses deck elevation");
    cam.matrix[15]=-1;
    require(!std::isfinite(cam.project({0,0,2}).x),"behind camera");
    Ink ink;
    const Rect clip{0,0,100,100};
    const auto line=[&](std::initializer_list<Pixel> points,double scale=1) {
        return ink.layout(std::span(points),clip,scale);
    };
    require(line({{0,0},{3,0},{3,0},{3,50}}) && ink.strips.size()==5 && ink.strips[0].count==3 &&
        near(ink.vertices[2].y,2.72) && near(ink.vertices[3].y,8),"dash continuity at corners");
    require(line({{-16,30},{44,30}}) && near(ink.vertices[0].x,0) && near(ink.vertices[1].x,.72) &&
        near(ink.vertices[2].x,6),"clip retains phase");
    require(line({{-16,30},{-5,30},{44,30}}) && near(ink.vertices[2].x,6),"offscreen prefix");
    require(line({{0,0},{100,0}},2) && ink.strips.size()==5 && near(ink.vertices[1].x,11.44),"resolution scaling");
    require(line({{0,60},{2,60}}) && ink.strips.size()==1 && ink.vertices.back().x==2,"very short path");
    require(line({{0,0},{2,.5f},{3,-.6f},{5,0}}) && ink.centerline.size()==2,"suppress subpixel spikes");
    require(line({{0,0},{5,2},{5,0}}) && ink.centerline.size()==3,"keep a visible corner");
    require(line({{0,0},{5,0},{2,0}}) && ink.centerline.size()==3,"keep a turn back along the same line");
    require(line({{1,1},{NAN,2},{16,20},{21,20}}) && ink.strips.size()==1 && ink.vertices[0].x==16,"bad projection break");
    require(line({{-1e7f,98},{1e7f,98}}) && ink.strips.size()<=11,"visible clipping bound");
    require(line({{-2,0},{-1,90}}) && ink.strips.empty() && !line({{1,1},{2,1}},0),"empty clip or bad scale");
    const Pixel lane[]={{-10,0},{-.1f,0},{.1f,.3f},{.3f,0},{10,0}};
    const auto straight=roadHeading(lane,1,{0,.15f},5);
    require(straight.x>9 && std::abs(straight.y)<.001f,"car ignores subpixel zigzags");
    const Pixel bend[]={{-8,0},{0,0},{0,8},{NAN,NAN},{-100,0}};
    const auto turn=roadHeading(bend,1,{0,0},5);
    require(turn.x==5 && turn.y==5 && roadHeading(bend,1,{0,8},5).y==5,"car heading on turns and breaks");
    const Pixel back[]={{-8,0},{0,0},{-8,0}};
    require(roadHeading(back,1,{0,0},5).x==-5 && roadHeading(back,0,{-8,0},5).x==5,
        "car heading at hairpin and start");
    const Pixel travelled[]={{-20,30},{60,30},{60,95},{NAN,NAN},{80,70},{90,90}};
    require(ink.layout(travelled,{0,0,100,100},1,true) && ink.strips.size()==2 &&
        ink.strips[0].count==3 && ink.vertices.front().x==0 && ink.vertices[2].y==95 &&
        ink.vertices.back().x==90,"travelled prefix is solid, clipped and keeps breaks");
    std::cout<<"PASS dashed route placement, world scope, corners, spacing, scale, clipping and discontinuities\n";
}
json xyz(rb::Vec p) { return json::array({p.x,p.y,p.z}); }
json checkLayout(const std::vector<rb::Vec>& path,bool exportOutline) {
    using namespace rb::dashes;
    require(path.size()>=2,"dash input");
    json views=json::array();
    std::vector<Pixel> screen;
    Ink ink;
    for (float unit:{.004f,.008f,.016f,.032f,.064f,.128f}) {
        const auto start=path.front();
        screen.clear();
        for (const auto& p:path)
            screen.push_back({640+(p.x-start.x)*unit,360-(p.y-start.y)*unit});
        require(ink.layout(screen,{0,0,1280,720},1),"failed layout");
        require(ink.centerline.size()>=2 && !ink.strips.empty(),"empty layout");
        std::size_t n=0;
        for (const auto strip:ink.strips) {
            require(strip.count>=2 && strip.start==n && n+strip.count<=ink.vertices.size(),"strip boundary");
            double length=0;
            for (auto j=n;j<n+strip.count;++j) {
                auto p=ink.vertices[j];
                require(p.x>=-.001 && p.x<=1280.001 && p.y>=-.001 && p.y<=720.001,"dash outside clip");
                if (j>n) length+=std::hypot(p.x-ink.vertices[j-1].x,p.y-ink.vertices[j-1].y);
            }
            require(length<=5.725,"dash ran across a gap");
            n+=strip.count;
        }
        require(ink.vertices.size()==n,"orphaned stroke vertices");
        json view{{"pixelsPerUnit",unit},{"segments",ink.centerline.size()-1},{"visible",ink.strips.size()}};
        if (exportOutline) for (auto p:ink.centerline)
            view["outline"].push_back({start.x+(double(p.x)-640)/unit,start.y-(double(p.y)-360)/unit});
        views.push_back(std::move(view));
    }
    return views;
}
namespace {
json inspectGroups(const rb::Query& q,const std::vector<rb::Vec>& path,const rb::Area& area) {
    using namespace rb;
    using namespace rb::travel;
    auto route=std::make_shared<Route>(path);
    Population p;
    p.addons=area.addons;
    p.level=40;
    // A static survey cannot know quest stages or live hostility. Only use
    // local templates which do not require an existing war with the player.
    auto candidates=area.residents;
    std::erase_if(candidates,[](const auto& a){return a.needsEnemy;});
    p.locals=localGroups(candidates,p.level,123);
    Config cfg;
    cfg.rate=cfg.hostile=100;
    cfg.ride=q.ride;
    cfg.vehicleEncounters=true;
    cfg.limit=1;cfg.nativeSites=false;
    const Special high{8,8,8,8,8,8,8};
    json groups=json::array();
    for (unsigned seed=1;seed<=8;++seed) {
        Journey trip(seed,q.world,q.start,route,"",cfg,0,seed,{},p);
        trip.begin(high,0);trip.advance(1e6,high);
        auto& v=trip.view;
        if (v.phase!=Phase::choice) {
            require(!v.groupSize && v.phase==Phase::arriving,"no pending actors without stop");
            continue;
        }
        require(q.ride.mode!=Transport::air && v.hostile() && v.shownSize()>0,"unexpected group");
        require(!p.addons.custom(q.world) || v.scene==Scene::local,"no mainland group in a mod world");
        trip.input(v.roadGroup()?Input::second:v.friendlyWalk()?Input::first:Input::fourth);
        trip.input(Input::accept);
        const auto transfer=trip.transfer();
        const int n=v.shownSize();
        require(groupRange(v.scene,p.level,transfer.solitary).contains(n) &&
            int(transfer.actors().size())==n && !transfer.attack,"unexpected group size or combat");
        bool found=true;
        auto spots=transfer.spots;
        if (v.roadGroup()) {
            // Approximate a parked car at the stop or up to ten metres ahead.
            // This is a geometric stress test, not an engine parking prediction.
            const auto car=route->at(v.travelled+2*(seed%6)).point;
            const auto seat=car+Vec{0,0,70};
            const auto revised=route->roadside(v.travelled,seat,car,400,n);
            found=bool(revised);
            if (found) {
                spots=*revised;
                for (auto at:spots)
                    require(horizontal(at-car)>=400 && horizontal(at-seat)>=420,"too close to driver");
            }
        }
        require(int(spots.size())==n,"incomplete party");
        for (int i=0;i<n;++i) {
            require(std::abs(spots[i].z-transfer.where.z)<=180,"crossed to a different height");
            for (int j=0;j<i;++j) require(horizontal(spots[i]-spots[j])>=230,"slot overlap");
        }
        groups.push_back({{"scene",name(v.scene)},{"size",n},{"fits",found},{"solitary",transfer.solitary}});
    }
    return groups;
}
}
void translationChecks(const std::filesystem::path& folder);
void settingsChecks(const std::filesystem::path& folder);
void rideSessionChecks();
void storyChecks();
void scenarioChecks();
void travelChecks();
void groupChecks(bool extensive);
static json inspectStops(const rb::Graph& graph,const rb::Query& q,const rb::travel::Journey& started) {
    using namespace rb::travel;
    json samples=json::array();
    for (double at:{.25,.5,.75}) {
        auto trip=started;
        const auto& v=trip.view;
        trip.advance(v.mapSeconds*at,{});
        require(v.phase==Phase::moving && v.travelled>0 && v.travelled<v.total,"partial marker");
        const auto marked=v.position.point;
        const auto metres=v.travelled;
        if (at==.5) require(trip.input(Input::hold),"pause midway");
        trip.advance(.001,{});
        std::optional<rb::Vec> ground;
        if (q.ride.mode==rb::Transport::air) {
            auto request=q;
            request.end=marked;
            request.knownZ=false;
            const auto found=graph.find(request);
            if (found) {
                ground=found.path.back();
                require(rb::horizontal(*ground-marked)<=q.maxSnap+.1f,"landing is outside snap distance");
            } else {
                const auto before=v;
                require(found.noLanding && trip.requestStop(metres,&graph,q)==StopDecision::keepFlying,
                    "unavailable landing continues flight");
                require(v.phase==Phase::moving && !v.paused && !v.stopped && v.landingNotice>0 &&
                    v.revision!=before.revision && v.sequence==before.sequence && v.travelled==before.travelled &&
                    v.rideSecondsElapsed==before.rideSecondsElapsed && v.rideSecondsLeft==before.rideSecondsLeft &&
                    v.eta==before.eta && v.elapsed==before.elapsed && v.remaining==before.remaining &&
                    rb::length(v.position.point-before.position.point)<.01f,"no rewind, time charge or extra journey");
                bool blocked=false;
                try {(void)trip.transfer();} catch (const std::logic_error&) {blocked=true;}
                require(blocked && !v.stops && !v.contact,"no transfer during rejected stop");
                require(trip.requestStop(metres,&graph,q)==StopDecision::keepFlying,
                    "a second missed landing still continues");
                auto retry=trip;
                bool retried=false;
                for (double portion:{.4,.8,.99,.9999}) {
                    const double wanted=at+(1.-at)*portion;
                    retry.advance(retry.view.mapSeconds*(wanted-retry.view.fraction()),{});
                    require(retry.view.phase==Phase::moving,"flight does not stop by itself near land");
                    const auto status=retry.requestStop(retry.view.travelled,&graph,q);
                    if (status==StopDecision::keepFlying) continue;
                    require(status==StopDecision::transfer && retry.view.stopped && !retry.view.landingNotice &&
                        retry.transfer().rideSeconds==int(std::ceil(retry.view.travelled*3.6/retry.view.config.kph())) &&
                        !retry.transfer().minutes && !retry.transfer().pair,"a fresh request can stop over land");
                    retried=true;
                    break;
                }
                trip.advance(.015,{});
                require(v.phase==Phase::moving && v.travelled>before.travelled,"automatic resumption");
                if (v.mapSeconds*(1.-v.fraction())>3.2) {
                    trip.advance(3.1,{});
                    require(!v.landingNotice && v.phase==Phase::moving,"landing message expires");
                }
                trip.advance(v.mapSeconds+1.,{});
                trip.advance(1.,{});
                const auto final=trip.transfer();
                require(!v.stopped && !v.landingNotice && !final.minutes && !final.pair &&
                    final.rideSeconds==started.view.rideSecondsLeft &&
                    rb::length(final.where-started.route->points.back())<.01f,"finish original flight once");
                samples.push_back({{"fraction",at},{"skip",found.error},{"continued",true},
                    {"laterStop",retried},{"fullSeconds",final.rideSeconds}});
                continue;
            }
        }
        require(trip.requestStop(metres,&graph,q)==StopDecision::transfer && v.stopped &&
            !v.remaining && !v.paused && !v.landingNotice,"partial commit");
        const auto t=trip.transfer();
        const auto walking=q.ride.onFoot();
        const int units=int(std::ceil(metres*(walking?.06:3.6)/v.config.kph()));
        require(rb::length(t.where-ground.value_or(marked))<.01f && t.world==q.world &&
            !t.site && !t.pair && !t.attack && t.actors().empty(),"partial marker matches transfer");
        require(t.minutes==(walking?units:0) && t.rideSeconds==(walking?0:units),"partial billing");
        samples.push_back({{"fraction",at},{"metres",metres},{"seconds",t.minutes*60+t.rideSeconds},
            {"snap",rb::horizontal(t.where-marked)}});
    }
    return samples;
}
int main(int argc,char** argv) try {
    if (argc>1 && std::string_view(argv[1])=="--translations") {
        translationChecks(argc>2?argv[2]:"locale");
        settingsChecks(argc>2?argv[2]:"locale");
        return 0;
    }
    if (argc>1 && std::string_view(argv[1])=="--stories") {storyChecks();scenarioChecks();return 0;}
    if (argc==1) storyChecks();
    protocol();
    dashChecks();
    travelChecks();
    rideSessionChecks();
    if (argc==1 || std::string_view(argv[1])=="--groups") {
        groupChecks(argc>1);
        return 0;
    }
    std::ifstream input(argv[1]);
    json config;
    input>>config;
    std::vector<rb::File> active;
    for (auto& f:config.at("files")) {
        auto path=f.at("path").get<std::string>();
        active.push_back({std::filesystem::path(std::u8string_view(reinterpret_cast<const char8_t*>(path.data()),path.size())),
            f.at("prefix").get<Id>(),f.value("masters",std::vector<Id>{})});
    }
    auto before=Clock::now();
    auto elapsed=[&](){return std::chrono::duration_cast<std::chrono::milliseconds>(Clock::now()-before).count();};
    auto log=[](const std::string& s) { std::cout<<s<<std::endl; };
    rb::Catalog catalog(std::move(active),log);
    auto inventory=catalog.stats;
    auto worlds=catalog.worlds();
    json report{{"index_ms",elapsed()},{"plugins",inventory.plugins},{"skipped",inventory.partial},
        {"replaced",inventory.replaced},{"deleted",inventory.deleted},{"worlds",worlds},{"checks",json::array()}};
    require(inventory.partial==config.value("skipped",0u),"unexpected skipped plugins");
    require(inventory.sites==config.value("sites",inventory.sites),"wrong eligible RE trigger count");
    report["sites"]=inventory.sites;
    for (const Id id:config.value("areas",std::vector<Id>{})) {
        auto a=catalog.area(id);
        json area{{"id",id},{"custom",a.addons.custom(id)},{"actors",json::array()}};
        for (const auto& r:a.residents)
            area["actors"].push_back({{"form",r.base},{"faction",r.faction},{"min",r.level},
                {"enemyOnly",r.needsEnemy},{"solitary",r.solitary},{"memberships",r.memberships}});
        report["areas"].push_back(std::move(area));
    }
    require(inventory.replaced==config.value("replaced",inventory.replaced),"wrong NAVM override count");
    require(inventory.deleted==config.value("deleted",inventory.deleted),"wrong NAVM deletion count");
    require(worlds==config.value("expectedWorlds",worlds),"wrong world IDs");
    for (auto& w:config.at("worlds")) {
        before=Clock::now();
        Id id=w.at("id");
        if (w.value("unavailable",false)) {
            bool failed=false;
            try { catalog.build(id); } catch (const std::runtime_error&) { failed=true; }
            require(failed,"deleted or absent world must not be routable");
            continue;
        }
        auto graph=catalog.build(id);
        const auto sites=catalog.sites(id);
        const auto region=config.value("checkGroups",false)?catalog.area(id):rb::Area{};
        const auto& s=graph.stats;
        json test{{"id",id},{"label",w.at("label")},{"build_ms",elapsed()},{"meshes",s.meshes},{"triangles",s.triangles},
          {"preferred",s.preferred},{"walkable",s.dry},{"edges",s.edges},{"skipped",s.skipped},{"land",s.land},{"waterCells",s.waterCells},{"routes",json::array()}};
        require(s.meshes==w.value("meshes",s.meshes) && s.triangles==w.value("triangles",s.triangles),"world inventory mismatch");
        if (w.value("detailSites",false)) for (auto& site:sites)
            test["sites"].push_back({{"id",site.ref},{"base",site.base},{"center",xyz(site.center)},{"half",xyz(site.half)},{"yaw",site.yaw}});
        require(s.edges==w.value("edges",s.edges) && s.skipped==w.value("skipped",s.skipped) &&
                s.dry==w.value("dry",s.dry) && s.preferred==w.value("preferred",s.preferred),"graph counts mismatch");
        for (auto& probe:w.value("water",json::array())) {
            require(graph.overWater(vec(probe.at("position")))==probe.at("wet").get<bool>(),"wrong land/water mask");
        }
        require(!graph.find({id+1,{},{}}),"cross-world route");
        for (auto& r:w.at("routes")) {
            before=Clock::now();
            rb::Query q{id,vec(r.at("from")),vec(r.at("to")),r.at("to").size()>2};
            q.roadBias=r.value("roadBias",q.roadBias);
            q.maxSnap=r.value("maxSnap",q.maxSnap);
            const auto mode=r.value("mode",std::string("foot"));
            if (mode=="air") q.ride={rb::Transport::air,1,2,1};
            else if (mode=="road") q.ride={rb::Transport::road,1,2,1};
            else if (mode=="passenger") q.ride={rb::Transport::road,1,2,2};
            else require(mode=="foot","Bad test transport");
            q.turn=rb::wrongTurn(r.value("wrongTurns",true),q.ride,r.value("intelligence",10),r.value("roll",1));
            q.turnSeed=r.value("turnSeed",0u);
            q.pickedLocation=r.value("pickedLocation",false);
            rb::Result result;
            if(!catalog.allowsVehicleDestination(q))result.error="vehicle exterior only";
            else result=graph.find(q);
            const auto ms=elapsed();
            map::Options options;
            options.maxArrows=r.value("maxArrows",options.maxArrows);
            require(result.path.size()==result.pathFaces.size(),"incomplete route corridor");
            const auto arrows=mode=="air"?map::simplify(result.path,options):
                map::simplify(result.path,options,&graph,result.pathFaces);
            if (mode=="air" && result)
                require(result.path.size()==2 && rb::length(result.path.front()-q.start)<.01f &&
                    result.visited==0 && result.preferred==0,"non-direct flight");
            if (r.contains("cost")) require(q.offRoad()==r.at("cost").get<float>(),"off-road cost");
            const auto finish=elapsed();
            Mock m;
            map::Bridge b(std::ref(m));
            if (r.contains("draw")) require((!arrows.empty())==r["draw"].get<bool>(),"unexpected simplification outcome");
            if (result && (!arrows.empty() || r.value("draw",!config.value("survey",false)))) {
                require(b.draw(id,arrows,r.at("label")),"route submit");
                require(m.routes.All().size()==arrows.size()-1 && b.clear() && m.routes.All().empty(),"erase");
            }
            json item{{"label",r.at("label")},{"ms",ms},{"display_ms",finish-ms},{"visited",result.visited},{"vertices",result.path.size()},
              {"distance",result.distance},{"pref",result.preferred},{"snap1",result.startGap},
              {"snap2",result.endGap},{"error",result.error},{"messages",m.raw},{"visible",!arrows.empty()}};
            if (r.contains("intelligence")) {
                item["detour"]=result.extra;
                if (result.extra) {
                    auto regular=q;regular.turn=0;
                    auto base=graph.find(regular);
                    require(q.ride.onFoot() && base && q.turn>=1 && q.turn<=3 &&
                        rb::length(base.path.front()-result.path.front())<.001f &&
                        rb::length(base.path.back()-result.path.back())<.001f &&
                        result.distance==base.distance+result.extra && result.distance<=base.distance*1.20001f &&
                        result.extra<=21000.f,"detour geometry");
                    item["baseline"]=base.distance;
                }
            }
            if (result && config.value("compareRides",false)) {
                rb::travel::Config cfg;
                cfg.ride=q.ride;
                cfg.rate=0;
                const auto path=std::make_shared<rb::travel::Route>(result.path);
                rb::travel::Journey journey(77,id,q.start,path,"",cfg,1439,77);
                const auto& v=journey.view;
                const int planned=q.ride.driving()?v.rideSecondsLeft:v.remaining*60;
                require(journey.begin({},1439),"mode start");
                if (config.value("checkStops",false)) item["stops"]=inspectStops(graph,q,journey);
                journey.advance(v.mapSeconds+.001,{});
                require(v.phase==rb::travel::Phase::arriving,"mode animation time");
                journey.advance(1,{});
                const auto arrival=journey.transfer();
                const int billed=arrival.minutes*60+arrival.rideSeconds;
                require(planned==billed && planned>0,"whole journey time billed once");
                item["time"]={{"mode",mode},{"kph",cfg.kph()},{"seconds",billed},{"map",v.mapSeconds},{"metres",v.total}};
            }
            if (r.value("detail",false)) for (auto& p:result.path) item["path"].push_back(xyz(p));
            if (result && config.value("checkGroups",false)) item["groups"]=inspectGroups(q,result.path,region);
            if (result && r.contains("parking")) {
                const auto& park=r.at("parking");
                const auto driver=vec(park.at("driver")),car=vec(park.at("car"));
                const auto clearance=park.at("clearance").get<float>();
                const rb::travel::Route path(result.path);
                const auto size=park.value("members",2);
                const auto spots=path.roadside(park.at("distance").get<double>(),driver,car,clearance,size);
                require(spots.has_value()==park.value("expected",true),"unexpected parking result");
                if (spots) require(int(spots->size())==size,"partial group in parking test");
                if (spots) for (const auto& point:*spots) {
                    require(rb::horizontal(point-driver)>=420 && rb::horizontal(point-car)>=clearance,
                        "parking clearance lost");
                    item["parking"].push_back({{"spot",xyz(point)},{"driver",rb::horizontal(point-driver)},
                        {"car",rb::horizontal(point-car)}});
                }
            }
            if (result && w.value("detailSites",false)) {
                rb::travel::Config settings;
                settings.rate=0;settings.limit=8;
                auto route=std::make_shared<rb::travel::Route>(result.path);
                rb::travel::Journey trip(1,id,q.start,route,"",settings,0,0,sites);
                trip.begin({},0);
                for(int i=0;i<9;++i) {
                    trip.advance(1.e5,{});
                    if (trip.view.phase!=rb::travel::Phase::choice) break;
                    require(trip.view.scene==rb::travel::Scene::vanilla && trip.view.site,"invalid native offer");
                    item["visits"].push_back({{"ref",trip.view.site},{"base",trip.view.base},
                        {"m",trip.view.travelled},{"point",xyz(trip.view.position.point)}});
                    trip.input(rb::travel::Input::second);
                }
            }
            if (result && config.value("dashAudit",false))
                item["views"]=checkLayout(result.path,r.value("outline",false));
            std::cout<<r.at("label")<<" "<<ms<<"ms "<<result.path.size()<<" pts / "<<b.count()+m.raw.size()
                     <<" arrows  "<<result.distance<<" wu  "<<result.preferred<<" preferred   "<<result.error<<std::endl;
            if (r.contains("ok")) require(static_cast<bool>(result)==r.at("ok").get<bool>(),"unexpected route outcome");
            if (r.contains("error")) require(result.error==r["error"].get<std::string>(),"wrong route failure reason");
            test["routes"].push_back(std::move(item));
        }
        report["checks"].push_back(std::move(test));
    }
    if (argc>2) {
        std::ofstream output(argv[2],std::ios::binary);
        output<<report.dump(1);
        require(output.good(),"output write failed");
    }
    return 0;
} catch (const std::exception& e) {
    std::cerr<<"FAIL "<<e.what()<<std::endl;
    return 1;
}

