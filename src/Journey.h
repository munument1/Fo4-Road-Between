#pragma once
#include "Encounters.h"
#include "Translation.h"
#include "Stories.h"
#include <algorithm>
#include <array>
#include <random>
#include <span>

namespace rb::travel {
// Display units are an estimate. Retain native XYZ throughout route interpolation and relocation.
constexpr double unitsPerMetre = 70.;
constexpr int failedDetourMinutes=5;
constexpr int spottedMetres=6;
inline constexpr std::array roadPaces{10,15,20,25,30,40,50,60};
inline constexpr std::array airPaces{75,90,120,150,180,240,300};
struct Config {
    bool enabled=true, follow=true, advanceTime=true, korean=false, nativeSites=true, metric=false;
    bool koreanHud=false, uncertainGroups=false, localGroups=true;
    int speed=100, pace=4, rate=65, hostile=60, limit=3, difficulty=1;
    int friendly=50, identifyPer=6;
    lang::Language language;
    Ride ride;
    bool vehicleEncounters=false;
    bool wrongTurns=true;
    int roadPace=30,airPace=90;
    stories::Rules tales;
    int kph() const {
        if (ride.driving() && ride.mode==Transport::air) return std::clamp(airPace,airPaces.front(),airPaces.back());
        if (ride.driving()) return std::clamp(roadPace,roadPaces.front(),roadPaces.back());
        return std::clamp(pace,2,8);
    }
    bool allowPacks() const {
        return enabled && allowStops() && rate>0 && limit>0 && tales.enabled && tales.custom &&
            tales.customChance>0 && hostile<100 && friendly<100;
    }
    bool allowStops() const {
        return ride.onFoot() || (ride.mode==Transport::road && ride.driving() && vehicleEncounters);
    }
};
using Special = std::array<int,7>; // S P E C I A L
enum class Phase { preview, moving, choice, result, arriving, closing, applying, finished, failed };
enum class StopDecision { invalid, transfer, keepFlying };
enum class Input { none, start, stop, first, second, third, fourth, accept, previous, next, hold };
enum class Block { none, moved, combat, weight, unavailable, changedRide, incompatible, fastTravel };
const char* name(Phase p);
std::string distanceText(double metres,bool metric,const lang::Text& strings={});

struct Position {
    std::size_t index{}; // first end of the segment
    float fraction{};
    Vec point{};
};
struct Route {
    std::vector<Vec> points;
    std::vector<double> metres;
    explicit Route(std::vector<Vec> path);
    double total() const { return metres.empty()?0.:metres.back(); }
    Position at(double distance) const;
    std::optional<std::vector<Vec>> roadside(double stop,Vec driver,Vec vehicle,float clearance,int count) const;
};
struct Option {
    int stat=-1, chance=100, minutes=0;
    bool available=true;
    int afterRate=100;
};
struct Stop {
    double distance{};
    Scene scene=Scene::none;
    std::vector<Vec> spots;
    Id site{},base{};
    Vec closeSpot{};
    Group local;
};
struct View {
    Id sequence{}, revision{};
    Phase phase=Phase::preview;
    Block blocked=Block::none;
    Scene scene=Scene::none;
    Config config;
    Special special{};
    std::array<Option,4> choices{};
    Position position;
    std::string destination,localName;
    double total{}, travelled{}, mapSeconds{}, landingNotice{}, detourMetres{};
    int remaining{}, elapsed{}, eta{}, selected{}, lastRoll{}, delay{}, bonus{}, stops{};
    int groupSize{}, rideSecondsLeft{}, rideSecondsElapsed{};
    int story{},pacePercent=100;
    stories::Terms exchange;
    stories::Effect effect;
    bool paused{}, stopped{}, won{}, contact{}, battle{}, firstStrike{};
    Id site{},base{};
    bool investigate{};
    bool group() const {return threat(scene) || civilian(scene);}
    bool roadGroup() const {return group() && config.ride.mode==Transport::road;}
    bool friendlyWalk() const {return config.ride.onFoot() && peaceful();}
    const stories::Story& tale() const {return stories::get(story,config.tales);}
    int count() const {
        if (story) return tale().count+1;
        if (roadGroup() || friendlyWalk() || scene==Scene::vanilla) return 2;
        return group()?4:3;
    }
    bool hostile() const {return threat(scene);}
    bool identified() const {return !group() || special[1]>=config.identifyPer;}
    int shownSize() const {return group() && (identified() || phase==Phase::finished)?groupSize:0;}
    bool uncertain() const {return config.uncertainGroups && !identified();}
    bool danger() const {return hostile() && !uncertain();}
    bool peaceful() const {return civilian(scene) && !uncertain();}
    bool spotted() const {return !story && contact && !roadGroup() && selected==0 && !won;}
    bool lost() const {return !story && contact && !roadGroup() && selected==1 && !won;}
    bool shownBattle() const {return battle && (!uncertain() || selected==2 || phase==Phase::finished);}
    const char* shownScene() const {
        if (identified() || phase==Phase::finished) return name(scene);
        return uncertain()?"group":hostile()?"hostile":"friendly";
    }
    double fraction() const {return total>0?travelled/total:0.;}
};
struct Transfer {
    Id world{};
    Vec where{};
    int minutes{};
    Id site{};
    Pair pair{};
    std::vector<Vec> spots;
    bool attack{},firstStrike{},needsEnemy{},solitary{};
    Id faction{};
    int rideSeconds{};  // native fast travel, distinct from Papyrus minutes
    std::vector<int> actors() const;
};
std::vector<float> packPoints(std::span<const Vec> spots);
bool validMembers(std::span<const int> ids,int expected);

class Journey {
public:
    std::shared_ptr<const Route> route;
    View view;
    Id world{};
    Vec origin{};
    Journey(Id sequence, Id wrld, Vec start, std::shared_ptr<const Route> path,
            std::string destination,Config cfg,int clock,unsigned seed,std::span<const Site> sites={},
            Population state={});
    bool begin(Special special, int clock,int second=0,stories::Session initial={});
    const stories::Session& journal() const {return book;}
    void advance(double seconds, Special special);
    bool input(Input action);
    // Only an explicit stop can turn a visible marker into a partial transfer.
    // Loss of the map, input focus or a session continues to use cancel().
    StopDecision requestStop(double paintedMetres,const Graph* surface,const Query& flight);
    bool stopHere(double paintedMetres, const std::optional<Vec>& landing={});
    void cancel();
    void phase(Phase p);
    Transfer transfer() const;
    void refreshTime(int clock,int second=0);
private:
    std::mt19937 rng;
    std::mt19937 itinerary;
    std::mt19937 storyDice;
    unsigned storySeed{};
    stories::Session book;
    stories::Pace pace;
    bool offerStory(Stop& stop);
    int rideTimeAt(double fraction) const;
    int walkTimeAt(double fraction) const;
    Population population;
    std::vector<Stop> stops;
    std::size_t next{};
    double arrivalSeconds{}, mapSpeed{};
    int startClock{}, startSecond{}, added{}, duration{}, rideDuration{};
    int draw(int low,int high);
    void schedule(std::span<const Site> sites,unsigned seed);
    void time();
    bool canStopAt(double paintedMetres) const;
    void offer(Special special);
    void choose(int option);
};
} // namespace rb::travel
