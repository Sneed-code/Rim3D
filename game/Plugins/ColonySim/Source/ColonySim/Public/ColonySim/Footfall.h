#pragma once

#include "ColonySim/Api.h"

#include <cstdint>

namespace colony {

class Sim;

// What a foot throws up as it comes down (docs/design/footfall.md), one rule for everything that walks: dust off dry
// ground when it runs, clods off mud, powder off snow, spray off standing water. Cosmetic, plain C++ so it is tested.
enum class FootSpray : uint8_t { None, Dust, Sand, Mud, Snow, Water };
COLONY_API const char* footSprayName(FootSpray spray);

struct FootGround {
    enum class Kind : uint8_t { Earth, Sand, Mud, Hard } kind = Kind::Earth;  // Hard: stone and laid floors
    float snow = 0.0f;    // depth, percent (Weather::snowDepth)
    float water = 0.0f;   // metres standing over it (a ford, a flood)
    float puddle = 0.0f;  // 0 to 1
    float wet = 0.0f;     // 0 to 1: rained on
    bool indoors = false;
};

struct Footfall {
    FootSpray spray = FootSpray::None;
    float strength = 0.0f;  // 1: a grown body coming down hard
};
// `speed` metres a second over the ground, `massKg` of the body, `drop` metres a second downwards when it lands from a
// jump or a fall (0 for a step).
COLONY_API Footfall footfall(const FootGround& ground, float speed, float massKg, float drop = 0.0f);

// The ground of a cell of the map, but for puddles (they are only drawn: GroundSurface).
COLONY_API FootGround footGround(const Sim& sim, float x, float y, int level);

}  // namespace colony
