#pragma once

#include <cstdint>
#include <filesystem>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace rb {
using Id = std::uint32_t;
struct Vec {
    float x{}, y{}, z{};
    Vec operator+(Vec b) const { return {x+b.x, y+b.y, z+b.z}; }
    Vec operator-(Vec b) const { return {x-b.x, y-b.y, z-b.z}; }
    Vec operator*(float s) const { return {x*s, y*s, z*s}; }
};
float length(Vec a);
float horizontal(Vec a);
struct File {
    std::filesystem::path path;
    Id prefix{}; // e.g. 0x05000000 or 0xFE012000
    std::vector<Id> masters; // runtime master prefixes, in TES4.MAST order if supplied
};
using Log = std::function<void(const std::string&)>;
using Cancel = std::function<bool()>;
struct Inventory {
    std::size_t plugins{}, worlds{}, meshes{}, replaced{}, deleted{}, cells{}, partial{}, sites{};
};
// A placed, enabled standard RE trigger. The game's own script decides what can run.
struct Site {
    Id ref{},base{},world{};
    Vec center{},half{};
    float yaw{};
    bool enter() const {return base==0x2e503;}
};
struct Addons {
    Id coast{}, nuka{}, robot{}; // runtime prefixes for the active masters, zero when absent
    bool island(Id world) const {return coast && world==(coast|0xB0F);}
    bool park(Id world) const {return nuka && world==(nuka|0x290F);}
    bool custom(Id world) const {return world!=0x3C && !island(world) && !park(world);}
};
struct Resident {
    Id base{},faction{};
    int level{};
    std::vector<Id> memberships;
    bool needsEnemy{},solitary{};
};
struct Area {
    Addons addons;
    std::vector<Resident> residents;
};
struct Statistics {
    Id world{};
    std::size_t meshes{}, triangles{}, dry{}, preferred{}, edges{}, skipped{}, modern{}, legacy{}, uncertain{}, land{}, waterCells{};
};
enum class Transport { foot, road, air, water, unknown };
struct Ride {
    Transport mode=Transport::foot;
    Id ref{},base{};
    int seat{};
    bool driving() const {return ref && seat==1 && (mode==Transport::road || mode==Transport::air);}
    bool onFoot() const {return mode==Transport::foot && !ref;}
    bool operator==(const Ride&) const = default;
};
constexpr const char* name(Transport mode) {
    switch (mode) {
        case Transport::foot:return "foot";
        case Transport::road:return "road";
        case Transport::air:return "air";
        case Transport::water:return "water";
        default:return "unknown";
    }
}
// One 1..100 roll when planning. A missing actor value (zero) cannot trigger.
constexpr int wrongTurn(bool enabled,Ride ride,int intelligence,int roll) {
    return enabled && ride.onFoot() && intelligence>=1 && intelligence<=3 &&
        roll>=1 && roll<=15*(4-intelligence)?intelligence:0;
}
struct Query {
    Id world{};
    Vec start{}, end{};
    bool knownZ = false;
    float roadBias = 3.8f;
    float maxSnap = 1024.f;
    Ride ride;
    int turn{};
    unsigned turnSeed{};
    bool pickedLocation{}; // RouteLink marker, as opposed to a point on the exterior map
    float offRoad() const {return ride.mode==Transport::road && roadBias<9.f?9.f:roadBias;}
};
struct Result {
    std::vector<Vec> path;
    std::vector<Id> pathFaces; // one connected dry face at each portal, local to this graph
    std::string error;
    float distance{}, preferred{}, startGap{}, endGap{};
    std::size_t visited{};
    // Only a valid search with no usable landing can continue an existing flight.
    bool noLanding{};
    float extra{}; // actual added portal distance in world units
    explicit operator bool() const { return error.empty() && !path.empty(); }
};
class Graph {
public:
    struct Data;
    Statistics stats;
    // LAND below CELL/WRLD waterline, or wet NAVM where LAND data is missing. A dry bridge deck
    // can still be above such a point, so this is a display constraint, not a movement ban.
    bool overWater(Vec point) const;
    // Horizontal tolerance in world units. Used for both the route itself and adjacent faces.
    static constexpr float deckGap=24.f;
    bool nearDeck(Vec point,Id pathFace) const;
    Result find(const Query& q, Cancel cancelled = {}) const;
private:
    friend class Catalog;
    std::shared_ptr<Data> data;
};
class Catalog {
public:
    struct Data;
    Inventory stats;
    explicit Catalog(std::vector<File> active, Log log = {}, Cancel cancelled = {});
    std::vector<Id> worlds() const;
    std::vector<Site> sites(Id world) const;
    Area area(Id world) const;
    bool allowsVehicleDestination(const Query&) const;
    Graph build(Id world, Cancel cancelled = {}) const;
private:
    std::shared_ptr<Data> data;
};
} // namespace rb

