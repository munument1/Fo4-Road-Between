#pragma once
// What B21_Vehicles tells other B21 mods through fusionframework::api (Api.h): who rides which vehicle. B21_Vehicles
// publishes it at plugin load; callers find it at kGameDataReady or later and do without it when it is missing.
// Append fields only, and read them through FUSIONFRAMEWORK_API_HAS.
#include <cstdint>

enum B21Vehicles_Seat : std::int32_t {
    B21Vehicles_Driver = 1,     // at the controls: the player, or an NPC driving their own vehicle
    B21Vehicles_Passenger = 2,  // riding along (a pillion too)
    B21Vehicles_Gunner = 3,     // at a door gun
};

struct B21Vehicles_Riding
{
    std::uint32_t vehicle;  // the vehicle's reference form ID
    std::int32_t seat;      // B21Vehicles_Seat
};

struct B21Vehicles_Api
{
    std::uint32_t size;
    // Any thread, as of the last frame: true and `out` filled while the actor sits in a vehicle's seat; false on foot,
    // and for the player standing on a ship's deck.
    bool (*riding)(std::uint32_t actorFormID, B21Vehicles_Riding* out);
    // Game thread, after death prevention and before selecting a reviver. Seated companions are restrained
    // until they leave their vehicle, which otherwise excludes them from the search.
    void (*preparePlayerDown)();
};

inline constexpr const char* kB21VehiclesApi = "B21_Vehicles";
