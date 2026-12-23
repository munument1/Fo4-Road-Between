#pragma once
#include "RideRules.h"
#include <atomic>
#include <mutex>

namespace rb::ride {
// The engine's damage queue can run on another thread. Never hold the gate
// while calling an engine, UI or Fusion method.
class Session {
    mutable std::mutex gate;
    Request request;
    Arrival arrival;
    std::atomic<Id> watching{};
    unsigned blocked{};
public:
    bool arm(int ticket,Id marker,Id vehicle,int seconds) {
        if (!ticket || !marker || !vehicle || seconds<0 || seconds>maxSeconds) return false;
        std::scoped_lock guard(gate);
        if (request.ticket) return false;
        request={ticket,marker,vehicle,seconds};
        arrival={};
        watching=0;
        blocked=0;
        return true;
    }
    Request claim(Id marker) {
        std::scoped_lock guard(gate);
        return request.claim(marker)?request:Request{};
    }
    bool apply(int ticket,float& field,float distance) {
        std::scoped_lock guard(gate);
        if (request.ticket!=ticket || !request.claimed || request.timed) return false;
        field=distance;
        request.timed=true;
        return true;
    }
    bool moving(int ticket) const {
        std::scoped_lock guard(gate);
        return request.matches(ticket);
    }
    bool arrived(int ticket,Time now) {
        std::scoped_lock guard(gate);
        if (!request.matches(ticket)) return false;
        arrival.start(request.vehicle,now);
        watching=request.vehicle;
        request={};
        return true;
    }
    Id watched() const {return watching.load();}
    bool suppress(Id ref,float amount,Time now) {
        if (amount<=0.f || !ref || ref!=watched()) return false;
        std::scoped_lock guard(gate);
        if (!arrival.covers(ref,now)) return false;
        ++blocked;
        return true;
    }
    enum class Change { same, boarded, ended };
    Change update(Id id,Ride ride,Time now) {
        std::scoped_lock guard(gate);
        if (!id || id!=arrival.vehicle) return Change::same;
        const bool seated=arrival.seated;
        arrival.update(ride,now);
        if (!arrival.vehicle) {
            watching=0;
            return Change::ended;
        }
        return !seated && arrival.seated?Change::boarded:Change::same;
    }
    Status status(Time now) const {
        std::scoped_lock guard(gate);
        return {arrival.covers(arrival.vehicle,now)?arrival.vehicle:0,blocked};
    }
    void clear(bool endProtection) {
        std::scoped_lock guard(gate);
        request={};
        if (endProtection) {
            watching=0;
            arrival={};
            blocked=0;
        }
    }
};

// A nested travel call temporarily suspends the outer scope. A second thread
// cannot see its target, and exceptions also restore the local distance.
class Timing {
    inline static thread_local Timing* active{};
    Timing* previous;
    Session& session;
    const void* player;
    float* field;
    Request request;
    float saved{};
    bool used{};
public:
    Timing(Session& state,const void* actor,Id marker,float* distance):
        previous(active),session(state),player(actor),field(distance) {
        if (actor && field && marker) request=session.claim(marker);
        if (request.ticket) saved=*field;
        active=request.ticket?this:nullptr;
    }
    Timing(const Timing&)=delete;
    Timing& operator=(const Timing&)=delete;
    ~Timing() {
        active=previous;
        if (request.ticket) *field=saved;
    }
    static bool matches(const void* actor) {
        return active && active->player==actor && !active->used;
    }
    static std::optional<int> apply(const void* actor,float speed,float mult,float scale) {
        if (!matches(actor)) return {};
        auto& self=*active;
        self.used=true;
        const auto distance=clockDistance(self.request.seconds,speed,mult,scale);
        if (!distance || !self.session.apply(self.request.ticket,*self.field,*distance)) return {};
        return self.request.seconds;
    }
};
} // namespace rb::ride
