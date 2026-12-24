#pragma once

#include "ColonySim/Api.h"
#include "ColonySim/Defs.h"
#include "ColonySim/Weather.h"

#include <cstdint>

namespace colony {

// The clouds of one kind of weather (Weathers defs, `visual.sky`): real cloud types as numbers, so a storm's
// cumulonimbus, a rain day's nimbostratus and a fair day's cumulus are the same rule with other values.
struct COLONY_API CloudLook {
    double cover = 0.3;        // 0 clear to 1 a closed sky
    double baseKm = 0.8;       // height of the flat bases above the ground
    double topKm = 2.5;        // height of the tallest tops
    double extinction = 0.04;  // how thick the cloud is, per metre (cumulus about 0.04, a storm's core 0.07)
    double heap = 1.0;         // 0 a flat sheet (stratus) to 1 heaped towers (cumulus, cumulonimbus)
    double anvil = 0.0;        // 0 none to 1 a storm's wide icy anvil at the top
    double cirrus = 0.3;       // thin high ice cloud
    double rain = 0.0;         // the grey curtains of rain that hang under it
};

// The drawn sky now (docs/design/tropical-sky.md). Weather comes in on the wind: the sky is three bands across the wind's
// path, what is leaving (downwind), what is here and what is coming (upwind), with moving edges between them. All
// distances are along the wind from the middle of the map: positive is upwind, where weather comes from.
struct COLONY_API SkyScene {
    CloudLook leaving;
    CloudLook here;
    CloudLook coming;
    double leavingEdgeKm = -1000.0;  // where `leaving` ends and `here` begins
    double comingEdgeKm = 1000.0;    // where `here` ends and `coming` begins
    double leavingWidthKm = 8.0;     // how gradual each edge is (a storm's is sharp: its shelf cloud)
    double comingWidthKm = 8.0;
    WindDirection travel;            // the way it all moves
    // Kilometres to the nearest thundercloud (0 overhead), and the unit vector toward it. Negative: none in reach.
    double stormKm = -1.0;
    WindDirection towardStorm;
    double stormComing = 0.0;  // 0 to 1: a thunderstorm is on its way and this near (1 as it arrives); 0 once it is here
    double afterRain = 0.0;    // 1 as rain ends, fading over some hours: wet ground steams, the air is thick
    double damp = 0.0;         // how much the last rain still feeds mist, slower to fade than afterRain (1 in the rain)
    double calm = 1.0;         // 1 still air to 0 a wind that stirs mist away
    double heating = 0.0;      // 0 to 1: how far the sun has built the day's heaped clouds (most in mid afternoon)
};

// How fast the edges move over the land, metres per game second (ours: a slow tropical storm), and how long
// after a weather begins its edge is overhead, as a share of the change (its rain has just begun to be felt).
inline constexpr double kSkyFrontSpeed = 4.0;
inline constexpr double kSkyArrivalShare = 0.2;
// Thunder and its lightning are drawn this far out.
inline constexpr double kSkyStormReachKm = 40.0;

COLONY_API CloudLook cloudLookOf(const DefDatabase& defs, DefId weather);

// The sky at a game second (with its fraction, so it moves smoothly between the sim's steps). A pure function of the
// weather, so it is right after a load and costs nothing to keep. It never changes the sim.
COLONY_API SkyScene skySceneOf(const Weather& weather, const DefDatabase& defs, double seconds);

}  // namespace colony
