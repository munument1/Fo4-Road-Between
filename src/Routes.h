#pragma once
#include "Translation.h"
#include "Nav.h"
#include <cstddef>
#include <span>
#include <string_view>

namespace rb::fusion {
constexpr char receiver[]="FusionMap";
constexpr Id type=0x42325254u, version=1, openWindow=0x4232574fu;
using Reply=void(*)(const char*);
// B21's public RouteLink, v1. Sender-owned storage remains alive until Dispatch returns.
struct Message {
    Id magic, version;
    const char* json;
    Id length, accepted;
    Reply reply;
};
static_assert(sizeof(Message)==32 && offsetof(Message,accepted)==20 && offsetof(Message,reply)==24);
using Dispatch=std::function<bool(Message&)>;
struct Options {
    Id maxArrows=24;
    float minLeg=11500, tolerance=2500;
    bool korean=false;
};
struct Destination {
    Id sequence{}, world{};
    Vec point{};
    bool cancelled{}, knownZ{};
    std::string name;
};
std::optional<Destination> parseReply(std::string_view json,Id sequence);
std::vector<Vec> simplify(const std::vector<Vec>& path,const Options& opt,const Graph* graph=nullptr,
                          std::span<const Id> pathFaces={});
class Bridge {
public:
    explicit Bridge(Dispatch dispatch) : dispatch_(std::move(dispatch)) {}
    bool pick(Id seq, Reply reply, const lang::Text& strings={}) const;
    bool withdraw(Id seq) const;
    bool draw(Id world, const std::vector<Vec>& points, const std::string& name, const lang::Text& strings={});
    bool clear();
    Id count() const { return count_; }
private:
    Dispatch dispatch_;
    Id count_{};
    bool send(const std::string& json, Reply reply=nullptr) const;
};
} // namespace rb::fusion

