#include "RideSession.h"
#include <iostream>
#include <stdexcept>
#include <thread>

void require(bool,const std::string&);
void rideSessionChecks() {
    using namespace rb;
    using namespace rb::ride;
    using namespace std::chrono_literals;
    const Time now{};
    constexpr Id ka=0xff00102b,anchor=0x1f24;
    const Ride pilot{Transport::air,ka,15,1};
    int player{},other{};
    Session s;
    float distance=53942.f;
    require(!s.arm(0,anchor,ka,31) && !s.arm(41,0,ka,31) && !s.arm(41,anchor,0,31),"invalid reservation");
    require(s.arm(41,anchor,ka,31) && !s.arm(42,anchor,ka,31),"single live reservation");
    require(!s.moving(41) && !s.arrived(41,now),"no consent from just a ticket");
    {
        Timing different(s,&player,anchor+1,&distance);
        require(!Timing::apply(&player,92,1,10) && distance==53942.f,"other fast travel left untouched");
    }
    {
        Timing call(s,&player,anchor,&distance);
        require(!Timing::apply(&other,92,1,10),"ignore another actor");
        {
            Timing nested(s,&player,anchor,&distance);
            require(!Timing::matches(&player),"no nested takeover");
        }
        bool separate=false;
        std::thread unrelated([&]{separate=!Timing::matches(&player);});
        unrelated.join();
        require(separate,"engine calculation stays on owning thread");
        require(Timing::apply(&player,92,1,10)==31 && std::abs(distance/92*10-31)<.0001f &&
            !Timing::apply(&player,130,1,10) && s.moving(41) && !s.moving(42),"one 31 s charge");
        require(!s.suppress(ka,900,now) && !s.arrived(42,now) && s.arrived(41,now),"owner arrival");
    }
    require(distance==53942.f && !Timing::matches(&player) && !s.arrived(41,now),"restore distance on return");
    // Recorded KA-26 sequence. Clock::now() is supplied by the test here.
    // kFinish at .798, boarding at .903, drive at .922, 900 damage at .965.
    const auto board=now+124ms;
    require(s.suppress(ka,1,now+105ms),"bridge covers the boarding gap");
    require(s.update(ka,pilot,board)==Session::Change::boarded,"start the single three-second window");
    float hp=1200;
    auto hit=[&](Id target,float amount,Time time){if (!s.suppress(target,amount,time)) hp-=amount;};
    hit(ka,900,now+167ms);
    require(hp==1200 && !s.suppress(ka,0,board) && !s.suppress(ka,-1,board),"replay max damage, allow repair");
    s.clear(false); // completion can precede the three-second deadline
    require(!s.suppress(0x14,900,board+100ms) && !s.suppress(ka+1,900,board+100ms),"player and other vehicles remain vulnerable");
    s.update(ka,pilot,board+2500ms);
    std::thread worker([&]{hit(ka,30,board+2999ms);});
    worker.join();
    require(hp==1200 && s.status(board+2999ms).blocked==3,"queued damage and ticket completion");
    hit(ka,100,board+3s);
    require(hp==1100 && !s.status(board+3s).vehicle,"normal damage resumes independently of task polling");
    require(s.update(ka,pilot,board+3s)==Session::Change::ended,"expire");
    require(s.arm(42,anchor,ka,0),"disable clock");
    try {
        Timing call(s,&player,anchor,&distance);
        require(Timing::apply(&player,0,2,20)==0 && distance==0,"advance game clock disabled");
        throw 3;
    } catch (int) {}
    require(distance==53942.f && s.arrived(42,now),"scope restores even on exception");
    s.clear(true);
    require(!s.suppress(ka,1,now) && !s.status(now).blocked,"save change clears guard");
    require(s.arm(44,anchor,ka,60),"new ride");
    {
        Timing call(s,&player,anchor,&distance);
        s.clear(true);
        require(!Timing::apply(&player,92,1,10) && !s.arrived(44,now),"stale callback after cancellation");
    }
    std::cout<<"PASS offline ride session: 31 s transfer, KA-26 900-damage replay, isolation, expiry and cancellation\n";
}
