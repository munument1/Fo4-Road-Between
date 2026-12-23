#include "Journey.h"
#include <algorithm>
#include <cmath>
#include <format>
#include <stdexcept>

namespace rb::travel {
std::string distanceText(double metres,bool metric,const lang::Text& strings) {
    if (!std::isfinite(metres) || metres<0) metres=0;
    if (metric) {
        if (metres>=1000) return strings.format("format.kilometres","{n} km",{{"n",std::format("{:.2f}",metres/1000.)}});
        return strings.format("format.metres","{n} m",{{"n",std::to_string(int(std::ceil(metres)))}});
    }
    const auto miles=metres/1609.344;
    const auto number=miles>0 && miles<.01?"<0.01":std::format("{:.2f}",miles);
    return strings.format("format.miles","{n} mi",{{"n",number}});
}
const char* name(Phase p) {
    constexpr const char* phases[]={"preview","moving","choice","result","arriving","closing","applying","finished","failed"};
    return phases[static_cast<int>(p)];
}
Route::Route(std::vector<Vec> path) : points(std::move(path)) {
    metres.resize(points.size());
    for (std::size_t i=1;i<points.size();++i)
        metres[i]=metres[i-1]+length(points[i]-points[i-1])/unitsPerMetre;
    if (points.size()<2 || !std::isfinite(total()) || total()<=0.)
        throw std::runtime_error("invalid travel path");
}
Position Route::at(double distance) const {
    if (!(distance>0)) return {0,0,points.front()};
    if (distance>=total()) return {points.size()-2,1,points.back()};
    auto it=std::upper_bound(metres.begin(),metres.end(),distance);
    const auto i=static_cast<std::size_t>(it-metres.begin())-1;
    const float t=static_cast<float>((distance-metres[i])/(metres[i+1]-metres[i]));
    return {i,t,points[i]+(points[i+1]-points[i])*t};
}

namespace {
// Search ahead on the same dry route. Try different gaps before giving up
// on a large party. Every slot must clear every other slot, even on bends.
std::optional<std::vector<Vec>> formation(const Route& r,double stop,int count,
        Vec driver,Vec vehicle,float clearance,bool parked) {
    if (count<1 || count>maxGroupSize || !(stop>=0 && stop<r.total() && clearance>=0) ||
        !std::isfinite(length(driver-vehicle))) return {};
    const auto origin=r.at(stop).point;
    const auto close=r.at(stop+spottedMetres).point;
    const auto dc=close-origin;
    const auto closeDist=horizontal(dc);
    // Even a peaceful stop needs this fallback. A failed sneak may reveal
    // a single traveller or a whole group at short range.
    if (!parked && (closeDist<365 || std::abs(dc.z)>155)) return {};
    std::vector<Vec> spots;
    spots.reserve(count);
    const auto find=[&](auto&& self,int previous)->bool {
        const bool first=spots.empty();
        const int start=first?10:previous+4;
        const int last=first?(parked?26:13):previous+7;
        for (int offset=start;offset<=last;++offset) {
            if (stop+offset+4*(count-1-int(spots.size()))>r.total()) break;
            const auto p=r.at(stop+offset).point;
            const auto d=p-origin;
            const auto dist=horizontal(d);
            if (std::abs(d.z)>(parked?180.f:175.f)) continue;
            if (parked) {
                const auto gap=horizontal(p-driver);
                if (horizontal(p-vehicle)<clearance || gap<420.f || gap>2000.f ||
                    std::abs(p.z-driver.z)>=230.f) continue;
            } else if (horizontal(p-close)<230.f || (first &&
                    (std::abs(p.z-close.z)>150.f || dc.x*d.x+dc.y*d.y<.88f*dist*closeDist))) continue;
            if (first) {
                if (dist<offset*unitsPerMetre*(parked?.78:.84)) continue;
            } else {
                const auto ahead=spots.front()-origin;
                if (dist<horizontal(spots.back()-origin)+120.f || std::abs(p.z-spots.back().z)>150.f ||
                    d.x*ahead.x+d.y*ahead.y<.88f*dist*horizontal(ahead) ||
                    std::ranges::any_of(spots,[&](Vec other){return horizontal(p-other)<230.f;})) continue;
            }
            spots.push_back(p);
            if (int(spots.size())==count || self(self,offset)) return true;
            spots.pop_back();
        }
        return false;
    };
    if (!find(find,0)) return {};
    return spots;
}
} // namespace

std::optional<std::vector<Vec>> Route::roadside(double stop,Vec driver,Vec vehicle,float clearance,int count) const {
    return formation(*this,stop,count,driver,vehicle,clearance,true);
}

std::vector<int> Transfer::actors() const {
    std::vector<int> ids;
    if (!pair || spots.empty() || spots.size()>maxGroupSize) return ids;
    for (std::size_t i=0;i<spots.size();++i) ids.push_back(int(pair.role(i)));
    return ids;
}
std::vector<float> packPoints(std::span<const Vec> spots) {
    if (spots.size()>maxGroupSize) return {};
    std::vector<float> values;
    values.reserve(3*spots.size());
    for (const auto& p:spots) {
        if (!std::isfinite(p.x) || !std::isfinite(p.y) || !std::isfinite(p.z)) return {};
        values.insert(values.end(),{p.x,p.y,p.z});
    }
    return values;
}
bool validMembers(std::span<const int> ids,int expected) {
    if (expected<1 || expected>maxGroupSize || int(ids.size())!=expected) return false;
    for (std::size_t i=0;i<ids.size();++i) {
        if (!ids[i] || ids[i]==0x14) return false;
        for (std::size_t j=0;j<i;++j) if (ids[i]==ids[j]) return false;
    }
    return true;
}

Journey::Journey(Id sequence,Id wrld,Vec start,std::shared_ptr<const Route> path,
        std::string destination,Config cfg,int clock,unsigned seed,std::span<const Site> sites,Population state) :
        route(std::move(path)),world(wrld),origin(start),rng(seed),population(std::move(state)) {
    view.sequence=sequence;
    view.config=cfg;
    view.total=route->total();
    view.destination=std::move(destination);
    const double speed=std::clamp(cfg.speed,25,400)*55./100.;
    if (cfg.ride.driving() && cfg.ride.mode==Transport::air)
        mapSpeed=std::min(4.*speed,view.total/1.5);
    else if (cfg.ride.driving()) {
        // Keep a large road detour from playing more slowly than walking.
        // Only the map animation is capped. The clock still bills the full route.
        const double direct=length(route->points.back()-route->points.front())/unitsPerMetre;
        const auto detourSpeed=direct>0?1.25*speed*view.total/direct:0.;
        mapSpeed=std::min(view.total/2.,std::max(2.*speed,detourSpeed));
    } else mapSpeed=std::min(speed,view.total/3.);
    view.mapSeconds=view.total/mapSpeed;
    // Road distance includes bends. An air route has only its two endpoints.
    // Use seconds in a vehicle so a short flight is not rounded up to a minute.
    if (cfg.ride.driving()) {
        rideDuration=int(std::ceil(std::clamp(view.total*3.6/cfg.kph(),1.,7.*86400.)));
        duration=(rideDuration+59)/60;
    } else duration=int(std::ceil(std::clamp(view.total*.06/cfg.kph(),1.,7.*1440.)));
    startClock=clock;
    schedule(sites,seed);
    itinerary=rng;
    storySeed=seed^0x237BBC93u;
    time();
}
int Journey::draw(int low,int high) {return std::uniform_int_distribution<int>(low,high)(rng);}
void Journey::phase(Phase p) {
    if (p!=Phase::moving && p!=Phase::arriving) view.landingNotice=0;
    view.phase=p;
    ++view.revision;
}
void Journey::refreshTime(int clock,int second) {
    if (view.phase==Phase::preview && (clock!=startClock || second!=startSecond)) {
        startClock=clock;
        startSecond=std::clamp(second,0,59);
        time();
    }
}
int Journey::rideTimeAt(double fraction) const {
    if (!rideDuration) return 0;
    return int(std::ceil(std::clamp(pace.elapsed(fraction)*view.total*3.6/view.config.kph(),1.,7.*86400.)-1.e-9));
}
int Journey::walkTimeAt(double fraction) const {
    return int(std::ceil(std::clamp(pace.elapsed(fraction)*view.total*.06/view.config.kph(),1.,7.*1440.)-1.e-9));
}
void Journey::time() {
    view.position=route->at(view.travelled);
    view.pacePercent=pace.percent();
    view.mapSeconds=pace.totalTime()*view.total/mapSpeed;
    const auto fraction=view.fraction();
    if (rideDuration) {
        const int total=rideTimeAt(1.);
        view.rideSecondsElapsed=fraction>=1.?total:std::clamp(
            int(std::floor(pace.elapsed(fraction)*view.total*3.6/view.config.kph())),0,total-1);
        view.rideSecondsLeft=total-view.rideSecondsElapsed;
        view.remaining=(view.rideSecondsLeft+59)/60;
        view.elapsed=view.rideSecondsElapsed/60+added;
        view.eta=(startClock+(total+startSecond)/60+added)%1440;
    } else {
        const int total=walkTimeAt(1.);
        // Freeze the time already travelled. Neither the shortcut nor a rest
        // discounts the minutes spent on an action or a previous leg.
        const int used=fraction>=1.?total:std::clamp(int(std::floor(pace.elapsed(fraction)*duration)),0,total);
        view.remaining=total-used;
        view.elapsed=used+added;
        view.eta=(startClock+total+added)%1440;
    }
}
namespace {
// Only stop ON the route. A travel trigger must contain the arrival point.
// Cell-load encounters allow a short approach on the connected NAVM.
std::optional<Stop> nearRoute(const Route& r,const Site& site) {
    const float co=std::cos(site.yaw),si=std::sin(site.yaw);
    double best=1.e20,at=0;
    for (std::size_t i=1;i<r.points.size();++i) {
        const auto a=r.points[i-1],dir=r.points[i]-a,d=site.center-a;
        const float sq=dir.x*dir.x+dir.y*dir.y;
        if (sq<.001f) continue;
        const float f=std::clamp((dir.x*d.x+dir.y*d.y)/sq,0.f,1.f);
        const auto delta=d-dir*f;
        const auto dist=horizontal(delta);
        if (!(dist<best && dist<1800 && std::abs(delta.z)<380)) continue;
        const double s=std::lerp(r.metres[i-1],r.metres[i],double(f));
        if (s<55 || s>r.total()-30) continue;
        if (site.enter() && (std::abs(delta.x*co-delta.y*si)>site.half.x-48 ||
            std::abs(delta.x*si+delta.y*co)>site.half.y-48 ||
            std::abs(delta.z-60)>site.half.z+24)) continue;
        best=dist;at=s;
    }
    if (!at) return {};
    return Stop{at,Scene::vanilla,{},site.ref,site.base};
}
} // namespace
void Journey::schedule(std::span<const Site> sites,unsigned seed) {
    // Group size cannot consume a story, encounter or SPECIAL roll.
    std::mt19937 sizes(seed^0x9E3779B9u);
    // One opportunity per ~500 m, never right at the start or finish. A missed
    // roll cannot be retried by pausing, changing the frame rate or zooming.
    const auto& cfg=view.config;
    // Filter before looking for vanilla triggers or rolling any group/event.
    if (!cfg.allowStops() || view.total<120 || cfg.limit<=0) return;
    const auto nearStop=[&](double s){
        return std::any_of(stops.begin(),stops.end(),[s](const Stop& a){return std::abs(a.distance-s)<100.;});
    };
    auto byDistance=[](const Stop& a,const Stop& b){return a.distance<b.distance;};
    if (cfg.nativeSites) {
        std::vector<Stop> candidates;
        for (const auto& site:sites) if (site.world==world && site.ref) {
            if (const auto hit=nearRoute(*route,site)) candidates.push_back(*hit);
        }
        std::stable_sort(candidates.begin(),candidates.end(),byDistance);
        for (const auto& stop:candidates) {
            if (int(stops.size())>=cfg.limit) break;
            if (!nearStop(stop.distance)) stops.push_back(stop);
        }
    }
    if (cfg.rate<=0) return;
    const int count=std::clamp(int(view.total/500.),1,48);
    // Let one successful extra roll take priority even on a road densely
    // covered by vanilla sites. Retain the site's IDs as a fallback if the
    // player has exhausted the pool. A 100% group setting remains exclusive.
    std::mt19937 priority(seed^0x52B14A1Du);
    bool prefer=cfg.tales.enabled && cfg.hostile<100 && cfg.friendly<100 &&
        std::ranges::any_of(cfg.tales.weight,[](int n){return n>0;}) &&
        std::uniform_int_distribution<int>(1,100)(priority)<=cfg.tales.priority;
    if (prefer && !stops.empty() && int(stops.size())==cfg.limit) {
        for (int i=0;i<count;++i) if (std::uniform_int_distribution<int>(1,100)(priority)<=cfg.rate) {
            stops.back().scene=Scene::tale;
            break;
        }
    }
    Scene last=Scene::none;
    Id lastFaction{};
    std::vector<Scene> hostile;
    for (const auto& list:{std::span<const Scene>(enemies),std::span<const Scene>(regional)})
        for (auto scene:list) if (roster(scene,world,population)) hostile.push_back(scene);
    const bool useLocal=cfg.localGroups && population.addons.custom(world) && !population.locals.empty();
    for (int i=0;i<count && int(stops.size())<cfg.limit;++i) {
        if (draw(1,100)>cfg.rate) continue;
        const double centre=view.total*(i+1)/(count+1);
        const double span=std::min(75.,view.total/(count+1)*.22);
        const double s=centre+span*draw(-100,100)*.01;
        if (nearStop(s)) continue;
        const auto pick=[&](const auto& list) {
            std::array<Scene,enemies.size()+regional.size()> pool{};
            int n=0;
            bool repeat=false;
            for (const auto candidate:list) {
                if ((threat(candidate) || civilian(candidate)) && !roster(candidate,world,population)) continue;
                if (candidate==last) repeat=true;
                else pool[n++]=candidate;
            }
            return n?pool[draw(0,n-1)]:repeat?last:Scene::none;
        };
        const auto kind=prefer?Scene::tale:draw(1,100)<=cfg.hostile?(useLocal?Scene::local:pick(hostile)):
            draw(1,100)<=cfg.friendly?pick(civilians):cfg.tales.enabled?Scene::tale:pick(classicStories);
        prefer=false;
        if (kind==Scene::none) continue;
        Stop stop{s,kind};
        if (kind==Scene::local) {
            const auto& choices=population.locals;
            int index=draw(0,int(choices.size())-1);
            if (choices.size()>1 && last==Scene::local && choices[index].faction==lastFaction)
                index=(index+draw(1,int(choices.size())-1))%int(choices.size());
            stop.local=choices[index];
        }
        if (threat(kind) || civilian(kind)) {
            const auto range=groupRange(kind,population.level,stop.local.solitary);
            const int wanted=std::uniform_int_distribution<int>(range.min,range.max)(sizes);
            // Only reduce the count before the player sees the encounter.
            // Once offered, even a parked car must leave room for everyone.
            for (int n=wanted;n>=range.min && stop.spots.empty();--n) {
                for (int shift:{0,-5,5,-10,10,-15,15,-20,20}) {
                    stop.distance=s+shift;
                    if (stop.distance<35 || stop.distance>view.total-25 || nearStop(stop.distance)) continue;
                    if (auto spots=formation(*route,stop.distance,n,{},{},0.f,false)) {
                        stop.spots=std::move(*spots);
                        stop.closeSpot=route->at(stop.distance+spottedMetres).point;
                        break;
                    }
                }
            }
            if (stop.spots.empty()) continue;
        }
        stops.push_back(stop);
        last=kind;lastFaction=stop.local.faction;
    }
    std::stable_sort(stops.begin(),stops.end(),byDistance);
}
bool Journey::begin(Special special,int clock,int second,stories::Session initial) {
    if (view.phase!=Phase::preview || !view.config.enabled || view.blocked!=Block::none) return false;
    book=initial;
    storyDice.seed(storySeed);
    pace={};
    view.exchange=book.deal;
    rng=itinerary; // Reopening the same preview must not reroll the same checks.
    startClock=clock;
    startSecond=std::clamp(second,0,59);
    view.special=special;
    phase(Phase::moving);
    time();
    return true;
}
void Journey::cancel() {
    // Keep the same itinerary for the current preview. No game changes have been committed.
    view.travelled=0;view.paused=false;view.stopped=false;view.scene=Scene::none;view.contact=view.battle=false;view.firstStrike=false;
    view.lastRoll=view.delay=view.bonus=view.stops=view.selected=added=0;
    view.choices={};view.won=false;view.groupSize=0;view.localName.clear();
    view.investigate=false;view.site=view.base=0;
    arrivalSeconds=0;next=0;
    book={};pace={};
    view.story=0;view.exchange={};view.effect={};
    phase(Phase::preview);time();
}
bool Journey::canStopAt(double paintedMetres) const {
    const auto& v=view;
    // Do not rewind a choice or a result to an older position.
    return v.phase>=Phase::moving && v.phase<Phase::closing && std::isfinite(paintedMetres) &&
        paintedMetres>0. && paintedMetres<=v.travelled &&
        (v.phase==Phase::moving || paintedMetres==v.travelled);
}
StopDecision Journey::requestStop(double metres,const Graph* surface,const Query& flight) {
    if (!canStopAt(metres)) return StopDecision::invalid;
    std::optional<Vec> landing;
    if (view.config.ride.mode==Transport::air && metres<view.total) {
        if (!surface || flight.world!=world || flight.ride!=view.config.ride || !flight.ride.driving())
            return StopDecision::invalid;
        // Interpolated flight altitude is not a ground marker. Probe the same
        // XY used on the map and leave the original destination unchanged.
        auto q=flight;
        q.end=route->at(metres).point;
        q.knownZ=false;
        const auto approach=surface->find(q);
        if (approach.noLanding) {
            // No commit, time charge, change to the itinerary or queued landing.
            // A later stop requires a fresh command from the new visible frame.
            view.paused=false;
            view.landingNotice=3.;
            ++view.revision;
            return StopDecision::keepFlying;
        }
        if (!approach) return StopDecision::invalid;
        landing=approach.path.back();
    }
    return stopHere(metres,landing)?StopDecision::transfer:StopDecision::invalid;
}
bool Journey::stopHere(double paintedMetres,const std::optional<Vec>& landing) {
    if (!canStopAt(paintedMetres)) return false;
    auto& v=view;
    const bool flying=v.config.ride.mode==Transport::air;
    const bool partial=paintedMetres<v.total;
    if (flying && partial && (!landing || !std::isfinite(length(*landing-origin)) ||
        horizontal(*landing-origin)<1.f)) return false;

    // Cancel only the unfinished part of this route. An unconfirmed encounter
    // must not dispatch a quest, actors, hostility or an opening hit.
    v.travelled=paintedMetres;
    v.stopped=partial;
    v.paused=false;
    v.scene=Scene::none;
    v.story=0;v.effect={};
    v.investigate=v.contact=v.battle=v.firstStrike=v.won=false;
    v.site=v.base=0;
    v.groupSize=v.selected=v.lastRoll=v.delay=v.bonus=0;
    v.choices={};
    v.localName.clear();
    time();
    if (flying && partial) v.position.point=*landing;
    if (rideDuration) {
        v.rideSecondsElapsed=rideTimeAt(v.fraction());
        v.rideSecondsLeft=0;
        v.elapsed=v.rideSecondsElapsed/60+added;
        v.eta=(startClock+(v.rideSecondsElapsed+startSecond)/60+added)%1440;
    } else {
        // Round only the portion actually travelled, in the same units as
        // a full walking trip. Keep delays from prior encounter decisions.
        v.elapsed=walkTimeAt(v.fraction())+added;
        v.eta=(startClock+v.elapsed)%1440;
    }
    v.remaining=0;
    phase(Phase::closing);
    return true;
}
bool Journey::offerStory(Stop& event) {
    auto& v=view;
    event.spots.clear();
    const auto& rules=v.config.tales;
    if (rules.combat && v.config.ride.onFoot() && !population.addons.custom(world)) {
        // The smallest ordinary pack consists of two actors. A risk is never
        // offered unless a complete formation fits AND the roster is valid.
        if (auto p=formation(*route,event.distance,2,{},{},0.f,false)) event.spots=std::move(*p);
    }
    const int hour=((startClock+(v.config.advanceTime?v.elapsed:0))%1440)/60;
    const stories::Context context{world,population,v.position.point,hour,v.config.ride.driving(),!event.spots.empty()};
    v.story=book.draw(context,rules,storyDice);
    if (!v.story) {
        event.spots.clear();
        if (!event.site) return false;
        v.scene=Scene::vanilla;
        return true;
    }
    v.site=v.base=0;
    v.groupSize=0;
    const auto& s=v.tale();
    if (s.danger==Scene::none) event.spots.clear();
    else {
        const auto range=groupRange(s.danger,population.level);
        const int size=std::uniform_int_distribution<int>(range.min,range.max)(storyDice);
        for (int n=size;n>2;--n) {
            if (auto p=formation(*route,event.distance,n,{},{},0.f,false)) {
                event.spots=std::move(*p);
                break;
            }
        }
    }
    return true;
}
void Journey::advance(double seconds,Special special) {
    if (!(seconds>0 && std::isfinite(seconds)) || view.paused) return;
    if (view.landingNotice>0.) view.landingNotice=std::max(0.,view.landingNotice-seconds);
    if (view.phase==Phase::arriving) {
        arrivalSeconds+=seconds;
        if (arrivalSeconds>=.85) phase(Phase::closing);
        return;
    }
    if (view.phase!=Phase::moving) return;
    const double target=std::min(view.total,view.travelled+seconds*mapSpeed*100./pace.percent());
    while (next<stops.size() && target>=stops[next].distance) {
        auto& event=stops[next++];
        view.travelled=event.distance;
        view.scene=event.scene;
        view.groupSize=int(event.spots.size());
        view.site=event.site;view.base=event.base;
        time();
        if (event.scene==Scene::tale && !offerStory(event)) {
            view.scene=Scene::none;view.groupSize=0;
            continue;
        }
        ++view.stops;
        offer(special);
        view.localName=view.identified()?event.local.label:std::string{};
        return;
    }
    view.travelled=target;
    if (view.travelled>=view.total) phase(Phase::arriving);
    time();
}
void Journey::offer(Special special) {
    auto& v=view;
    v.special=special;
    const auto [str,per,end,cha,intel,agi,luck]=special;
    const int adjust=(1-view.config.difficulty)*15+v.bonus;
    const auto check=[&](int stat,int raw,int cost) {
        return Option{stat,std::clamp(raw+adjust,5,100),cost};
    };
    v.selected=0;v.lastRoll=0;v.delay=0;v.won=false;
    v.effect={};
    if (v.story) {
        v.choices={};
        const auto& story=v.tale();
        for (int i=0;i<story.count;++i) {
            const auto& a=story.actions[i];
            auto& opt=v.choices[i];
            opt.minutes=a.minutes;
            opt.available=book.allowed(a);
            if (a.stat>=0) {
                const int raw=story.original()?(i==0?12+special[a.stat]*10+luck*2:18+cha*10+luck):
                    a.base+std::clamp(special[a.stat],0,100)*8+std::clamp(luck,0,100)*2;
                const bool available=opt.available;
                opt=check(a.stat,raw,a.minutes);
                opt.available=available;
            }
            auto projected=pace;
            projected.change(v.fraction(),a.win);
            opt.afterRate=projected.percent();
        }
        while (v.selected<story.count && !v.choices[v.selected].available) ++v.selected;
    } else if (v.scene==Scene::vanilla || v.roadGroup() || v.friendlyWalk()) {
        v.choices={};
    } else if (v.group()) {
        v.choices={check(5,10+agi*8+per*2+luck*2,2),check(2,27+end*7+agi*2+luck,8),
            check(1,9+per*7+str*3+luck*2,0),Option{}};
    } else {
        // The first choice helps a stranger. The second trades time for information.
        int stat=v.scene==Scene::cart?0:v.scene==Scene::radio?4:1;
        v.choices={check(stat,12+special[stat]*10+luck*2,4),check(3,18+cha*10+luck,2),Option{}};
    }
    phase(Phase::choice);
}
void Journey::choose(int i) {
    auto& v=view;
    v.selected=i;
    if (v.scene==Scene::vanilla) {
        v.investigate=i==0;
        if (v.investigate) phase(Phase::closing);
        else {v.site=v.base=0;v.scene=Scene::none;phase(Phase::moving);}
        return;
    }
    if (v.roadGroup() || v.friendlyWalk()) {
        // Keep the existing driving order. On foot, known friends offer
        // Approach first and Pass by second. A masked party always has the
        // same four options regardless of its actual disposition.
        v.won=true;
        v.contact=v.roadGroup()?i==1:i==0;
        v.battle=v.contact && v.hostile();
        v.firstStrike=false;
        if (v.contact) phase(Phase::result);
        else {v.scene=Scene::none;v.groupSize=0;v.localName.clear();phase(Phase::moving);}
        return;
    }
    const Option o=v.choices[i];
    v.lastRoll=o.stat<0?0:draw(1,100);
    v.won=v.lastRoll<=o.chance;
    // Passing a story makes no check. Leave the tip for the next actual roll.
    if (o.stat>=0) v.bonus=0;
    v.delay=o.minutes;
    if (v.story) {
        const auto& story=v.tale();
        if (!book.resolve(story,i,v.won,v.config.tales)) return;
        if (i<story.count) {
            const auto& a=story.actions[i];
            v.effect=v.won?a.win:a.lose;
            if (!v.config.tales.follow) {v.effect.opens=stories::Thread::none;v.effect.leadsTo=nullptr;}
            v.delay+=v.effect.delay;
            if (v.effect.bonus) v.bonus=std::max(v.bonus,v.effect.bonus);
            pace.change(v.fraction(),v.effect);
            if (v.effect.fight) {
                v.scene=story.danger;
                v.groupSize=int(stops.at(next-1).spots.size());
                v.contact=v.battle=true;
                v.firstStrike=false;
            }
        }
        v.exchange=book.deal;
    } else if (v.group()) {
        // The check determines the opening hit, never whether the attack was made.
        v.contact=i>=2 || !v.won;
        v.battle=v.contact && (i==2 || v.hostile());
        v.firstStrike=i==2 && v.won;
        if (v.lost()) v.delay+=failedDetourMinutes;
    } else if (o.stat>=0) {
        if (v.won) v.bonus=i==0?25:15;
        else v.delay+=3;
    }
    added+=v.delay;
    time();phase(Phase::result);
}
bool Journey::input(Input a) {
    using enum Input;
    if (a==none || view.phase==Phase::preview || view.phase>=Phase::closing) return false;
    if (a==Input::stop) return stopHere(view.travelled);
    if (view.phase==Phase::moving && a==hold) {view.paused=!view.paused;++view.revision;return true;}
    if (view.phase==Phase::choice) {
        if (a==previous || a==Input::next) {
            do {
                view.selected=(view.selected+(a==previous?view.count()-1:1))%view.count();
            } while (!view.choices[view.selected].available);
            return true;
        }
        const int i=a==accept?view.selected:int(a)-int(first);
        if (i<0 || i>=view.count() || !view.choices[i].available) return false;
        choose(i);
        return true;
    }
    if (view.phase==Phase::result && a==accept) {
        if (view.contact) phase(Phase::closing);
        else {
            view.story=0;view.effect={};
            view.scene=Scene::none;view.groupSize=0;view.localName.clear();phase(Phase::moving);
        }
        return true;
    }
    return false;
}
Transfer Journey::transfer() const {
    if (view.phase!=Phase::closing && view.phase!=Phase::applying)
        throw std::logic_error("unconfirmed transfer");
    // Vehicle transfers use the engine's own fast travel clock. Only charge
    // the minutes spent on decisions, never add the distance a second time.
    const auto minutes=view.config.ride.onFoot()?std::max(1,view.elapsed):added;
    Transfer t{world,view.position.point,view.config.advanceTime?minutes:0};
    if (view.config.advanceTime && view.config.ride.driving())
        t.rideSeconds=rideTimeAt(view.fraction());
    if (view.investigate) t.site=view.site;
    if (view.contact) {
        const auto& stop=stops.at(next-1);
        const bool local=view.scene==Scene::local;
        t.pair=local?stop.local.pair:roster(view.scene,world,population);
        t.faction=local?stop.local.faction:affiliation(view.scene,population.addons);
        t.needsEnemy=local?stop.local.needsEnemy:requiresEnemy(view.scene);
        t.solitary=local && stop.local.solitary;
        t.spots=stop.spots;
        if (view.spotted()) {
            // Include the close point, dropping only the last position.
            std::shift_right(t.spots.begin(),t.spots.end(),1);
            t.spots.front()=stop.closeSpot;
        }
        t.attack=!view.story && !view.roadGroup() && !view.friendlyWalk() && view.selected==2;
        t.firstStrike=t.attack && view.firstStrike;
    }
    return t;
}
} // namespace rb::travel
