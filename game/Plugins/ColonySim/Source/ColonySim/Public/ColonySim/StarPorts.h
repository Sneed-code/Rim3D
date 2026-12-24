#pragma once

#include "ColonySim/Api.h"
#include "ColonySim/Defs.h"
#include "ColonySim/Entity.h"

#include <cstdint>
#include <functional>
#include <string>
#include <utility>

namespace colony {

class AircraftSystem;
class Map;
class Things;
struct Aircraft;
struct Recipe;

// Star ports (sneed 2026-12-15, docs/design/star-port.md): landing pads for the flying machines, and the bench beside
// them where machines are built and mended.
//
// A pad is a group of finished buildings whose def says `building.landingPad` (the star port's 2 x 2 m slabs), joined
// side by side. A bench (a def with `starPort.bench`) works for the pad nearest it within `starPort.reach` metres. A
// recipe with `aircraft` (a Things def with an aircraft block) makes that machine: the bill is only worked while the
// pad is free of machines, and when it is done the machine stands parked in the pad's middle, its home pad there. A
// recipe with `repairAircraft` (a share of the machine's hit points) mends the player's machine parked on the pad;
// it is only worked while one stands there damaged. Machines coming home from a trip land on a free pad.
struct StarPad {
    float x = 0.0f;  // the middle (metres)
    float y = 0.0f;
    int minX = 0;    // the cells it covers
    int minY = 0;
    int maxX = -1;
    int maxY = -1;
    int cells = 0;   // cells covered (16 x 16 m pad: 256)
    bool contains(float px, float py) const {
        return px >= static_cast<float>(minX) && px < static_cast<float>(maxX + 1) && py >= static_cast<float>(minY) &&
               py < static_cast<float>(maxY + 1);
    }
};

class COLONY_API StarPortSystem {
public:
    StarPortSystem(Things& things, const Map& map, const DefDatabase& defs, AircraftSystem& aircraft);

    // The pad a bench works for, if any.
    bool padOf(Entity bench, StarPad& pad) const;
    // The pad with no machine on it nearest (x, y), within `maxM` metres of its middle (0: anywhere).
    bool freePadNear(float x, float y, float maxM, StarPad& pad) const;
    // A machine of any side on the pad (parked, landing or taking off), or null.
    const Aircraft* onPad(const StarPad& pad) const;
    // Where a robotics facility's cell sets a finished robot down, facing its way out (robots.md); false for other benches.
    bool slipway(Entity bench, float& x, float& y, float& yaw) const;
    const Aircraft* boatAt(float x, float y) const;
    bool robotOutput(Entity bench, float& x, float& y, float& yaw) const;
    // Turns that spot into the robot's first post: the nearest free place in rows before it.
    void robotPost(Entity bench, float& x, float& y, float yaw) const;

    // Whether a bench can work this recipe's bill now (BillSystem's gate). True for recipes that aren't the port's.
    bool canWork(Entity bench, const Recipe& recipe, std::string* why = nullptr) const;
    // A bill done at the bench: the machine made or mended. False (with `error`) when it couldn't be.
    bool finish(Entity bench, const Recipe& recipe, std::string& error);

    // Whether something that is no machine yet takes a pad's place (the starship being built). Unset: nothing.
    void setTaken(std::function<bool(float x, float y)> taken) { taken_ = std::move(taken); }

    // Machines made and mended so far (tests, smoke).
    uint64_t made() const { return made_; }
    uint64_t mended() const { return mended_; }

private:
    bool isPadBuilding(Entity e) const;

    Things& things_;
    const Map& map_;
    const DefDatabase& defs_;
    AircraftSystem& aircraft_;
    std::function<bool(float, float)> taken_;
    uint64_t made_ = 0;
    uint64_t mended_ = 0;
};

}  // namespace colony
