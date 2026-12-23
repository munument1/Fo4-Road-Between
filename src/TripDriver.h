#pragma once
#include "Journey.h"
#include "RideRules.h"
#include <chrono>
#include <nlohmann/json_fwd.hpp>

namespace rb::travel {
bool registerScript();
void rollWrongTurn(Query& query,const std::filesystem::path& data,bool ko);
Config settings(const std::filesystem::path& data,bool ko);
class Driver {
    using Clock=std::chrono::steady_clock;
    using Time=Clock::time_point;
    std::unique_ptr<Journey> trip;
    bool installed{},suspended{};
    Time last{},seen{},deadline{},checkAt{},messageAt{};
    std::size_t frames{};
    int result{};
    std::vector<int> members;
    Id quest{};
    Transfer committed{};
    Area area;
    std::optional<Graph> flightSurface;
    Query flightQuery;
    ride::FlightMapRecovery flightMap;
    unsigned seed{};
    float damage{};
    int startedAt{};
    void finish(int code);
    void commit();
    Block check() const;
    void cancel();
public:
    void init(bool map);
    void clear();
    void suspend(bool hide);
    bool busy() const;
    bool completed() const;
    void plan(const std::filesystem::path& data,bool ko,Id seq,const Query& query,
        const std::vector<Vec>& path,const std::string& name,const std::vector<Site>& sites,Area region,std::optional<Graph> surface,float detour,
        std::shared_ptr<const stories::Library> library);
    void tick(bool canControl);
    void describe(nlohmann::json& out) const;
};
} // namespace rb::travel
