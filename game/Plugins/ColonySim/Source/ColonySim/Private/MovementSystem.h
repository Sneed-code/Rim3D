#pragma once

#include "ColonySim/Doors.h"
#include "ColonySim/Entity.h"

#include <entt/entity/fwd.hpp>

#include <cstdint>
#include <functional>
#include <utility>
#include <vector>

namespace colony {

class Lights;
class Map;
struct Mover;
class TraitBook;
class Weather;

// Moves every pawn that has a Mover, once per step: along its path at the speed the ground and
// slope allow, steering around the pawns near it, and up and down stairs and ladders at their own
// speed (docs/design/levels.md). See docs/design/movement.md.
//
// Every pawn decides from the positions and velocities at the start of the step and the new ones
// are written together at the end, so the order pawns are visited in can't change the result.
// Neighbours are always taken in the same order (nearest first, ties to the lower entity id).
//
// It also runs the doors: a pawn can't walk into a closed door's cell, it waits at the edge and asks
// the door to open, and every door counts down to closing (docs/design/rooms.md).
class MovementSystem {
public:
    void setDoors(const DoorNumbers& doors) { doors_ = doors; }
    // Walking slows in the dark (docs/design/light.md); null: it doesn't.
    void setLights(const Lights* lights) { lights_ = lights; }
    // Fast walkers and joggers walk faster, slowpokes slower (docs/design/traits.md).
    void setTraits(const TraitBook* traits) { traits_ = traits; }
    // A load slows walking: the factor for a pawn, 1 if none set.
    void setSpeedFactor(std::function<float(Entity)> factor) { speedFactor_ = std::move(factor); }
    // Rain, snow and the rest slow a pawn under the open sky (docs/design/weather.md).
    void setWeather(const Weather* weather) { weather_ = weather; }
    // How many times faster a door opens than a plain one (an autodoor with power: 4); 1 if none set.
    void setDoorSpeed(std::function<int(Entity)> speed) { doorSpeed_ = std::move(speed); }
    // Whether `door` opens ahead for `pawn` walking towards it (a powered autodoor and a friend, Doors.h); none if not set.
    void setDoorOpensAhead(std::function<bool(Entity door, Entity pawn)> ahead) { doorOpensAhead_ = std::move(ahead); }
    // How tall a pawn is, metres, which decides how deep water is for it (docs/design/water.md); 1.8 if none set.
    void setBodyHeight(std::function<float(Entity)> height) { bodyHeight_ = std::move(height); }
    // A body lying on the ground that is solid to walk into (a machine's wreck: sneed 2026-12-07, "I can still walk inside
    // mech corpses"): its radius, metres; 0 for one that is stepped over (people, animals). None if not set.
    void setSolidBody(std::function<float(Entity)> radius) { solidBody_ = std::move(radius); }
    // Whether a walker vaults low furniture its path crosses (walkerVaults: people); others give a blocked walk up and path again.
    void setVaults(std::function<bool(Entity)> vaults) { vaults_ = std::move(vaults); }
    // A walker's own body radius, metres (BodyMotionSystem::bodyRadius: a machine's `race.bodyRadiusM`): pawns keep that far
    // apart and off furniture (docs/design/solids.md "Big bodies"). Never less than kPawnRadius; unset: kPawnRadius for all.
    void setBodyRadius(std::function<float(Entity)> radius) { bodyRadius_ = std::move(radius); }
    void step(entt::registry& registry, Map& map);

    // Pawns whose walk was held up by other pawns this step, for the stats simrun prints.
    uint64_t pawnsHeldUp() const { return heldUp_; }
    // Times a stuck pawn was let walk through walls (the stuck watchdog), since the start.
    uint64_t pawnsPhased() const { return phased_; }

private:
    void movePawns(entt::registry& registry, const Map& map);
    void requestDoor(Entity door) { doorRequests_.push_back(door); }
    void updateDoors(entt::registry& registry, Map& map);

    struct Agent {
        Entity entity = kNoEntity;
        float x = 0.0f;
        float y = 0.0f;
        int level = 0;
        float vx = 0.0f;
        float vy = 0.0f;
        float radius = 0.0f;  // its body, metres (setBodyRadius)
        float newVx = 0.0f;
        float newVy = 0.0f;
        int bucket = 0;
        bool climbed = false;  // came to the end of stairs or a ladder this step: stands at `to`
        float toX = 0.0f;
        float toY = 0.0f;
        int toLevel = 0;
    };

    std::vector<Agent> agents_;
    std::vector<int> bucketHead_;  // first agent index in each bucket, or -1
    std::vector<int> nextInBucket_;
    uint64_t heldUp_ = 0;
    uint64_t phased_ = 0;
    DoorNumbers doors_;
    const Lights* lights_ = nullptr;
    const TraitBook* traits_ = nullptr;
    std::function<float(Entity)> speedFactor_;
    std::function<bool(Entity)> vaults_;
    const Weather* weather_ = nullptr;
    std::function<int(Entity)> doorSpeed_;
    std::function<bool(Entity, Entity)> doorOpensAhead_;
    void requestDoorsAhead(Entity pawn, const Mover& mover, float x, float y, int level, const Map& map);
    std::function<float(Entity)> bodyHeight_;
    std::function<float(Entity)> solidBody_;
    std::function<float(Entity)> bodyRadius_;
    std::vector<Entity> doorRequests_;  // doors a pawn is in, waiting at or about to walk into this step
};

}  // namespace colony
