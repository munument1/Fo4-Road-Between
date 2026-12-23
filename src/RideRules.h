#pragma once
#include "Nav.h"
#include <chrono>
#include <cmath>
#include <limits>

namespace rb::ride {
using Clock=std::chrono::steady_clock;
using Time=Clock::time_point;
constexpr int maxSeconds=7*86400;

// Both supported runtimes divide fastTravelDist by effective walk speed times speedMult,
// then passes real seconds to the calendar, actor effects and other systems.
// Only the temporary distance used for time is changed, never the destination.
inline std::optional<float> clockDistance(int seconds,float walk,float mult,float scale) {
    if (seconds<0 || seconds>maxSeconds || !std::isfinite(walk) ||
        !std::isfinite(mult) || mult<=0 || !std::isfinite(scale) || scale<0) return {};
    const float speed=(walk>0?walk:1.f)*mult;
    if (!std::isfinite(speed) || speed<=0) return {};
    if (seconds==0 || scale==0) return 0.f;
    const double real=double(seconds)/scale;
    const double target=real*speed;
    if (real>std::numeric_limits<int>::max() || target>std::numeric_limits<float>::max()) return {};
    return float(target);
}

// One specific, live marker handle (includes its generation) can consume the request.
// Never match a nearby destination, a different trip, or the next vanilla fast travel.
struct Request {
    int ticket{};
    Id marker{},vehicle{};
    int seconds{};
    bool claimed{},timed{};
    bool claim(Id handle) {
        if (!ticket || !handle || marker!=handle || claimed) return false;
        claimed=true;
        return true;
    }
    bool matches(int key) const {return key && key==ticket && claimed && timed;}
};

// Fusion Map polls its own key even under the travel modal. Only an
// explicit, unsuccessful flight stop may restore that covered map once.
struct FlightMapRecovery {
    enum class Step { live, waiting, reopen, lost };
    bool watching{},requested{};
    unsigned paints{};
    Time started{},lastPaint{};
    void watch(Time now) {
        *this={};
        watching=true;
        started=lastPaint=now;
    }
    Step poll(Time now,bool painted,bool open,bool focused) {
        using namespace std::chrono_literals;
        if (!watching) return Step::live;
        if (!open || now-started>=1800ms) {
            *this={};
            return Step::lost;
        }
        // The last frame of the closing map might already be in flight.
        // Require a second frame to confirm that rendering has resumed.
        if (painted) {
            lastPaint=now;
            if (++paints>=2) {
                *this={};
                return Step::live;
            }
        }
        if (focused && !requested && now-lastPaint>=150ms) {
            requested=true;
            paints=0;
            return Step::reopen;
        }
        return Step::waiting;
    }
};

struct Arrival {
    Id vehicle{};
    Time until{}, boardingDeadline{};
    bool seated{};
    void start(Id ref,Time now) {
        vehicle=ref;
        // Cover the boarding gap too. Never leave protection pending indefinitely.
        boardingDeadline=until=now+std::chrono::seconds(5);
        seated=false;
    }
    bool covers(Id ref,Time now) const {
        return ref && ref==vehicle && now<until;
    }
    void update(Ride seat,Time now) {
        if (!vehicle) return;
        using namespace std::chrono_literals;
        if (now>=until || (seat.ref && seat.ref!=vehicle) || seat.seat>1) {
            *this={};
        } else if (seated && seat.onFoot()) {
            // Fusion can report the old driving seat for one frame after
            // kFinish, then "on foot" just before the vehicle is rebuilt.
            // Only reopen the original boarding gap during the first 250 ms.
            // Never renew its deadline on another transient seat sample.
            if (now<boardingDeadline-5s+250ms) {
                seated=false;
                until=boardingDeadline;
            } else {
                *this={};
            }
        } else if (!seated && seat.driving() && seat.ref==vehicle) {
            seated=true;
            until=now+3s;
        }
    }
};

struct Status {Id vehicle{}; unsigned blocked{};};
Status status();
bool install();
bool ready();
bool arm(int ticket,Id handle,Id vehicle,int rideSeconds);
bool moving(int ticket);
bool arrived(int ticket);
void tick();
void clear(bool endProtection=true);
} // namespace rb::ride
