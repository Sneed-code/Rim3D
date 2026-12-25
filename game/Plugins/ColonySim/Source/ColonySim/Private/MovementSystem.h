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
    // Who walks at full pace in the dark besides those born to it (the dark vision talent).
    void setDarkSight(std::function<bool(Entity)> sight) { darkSight_ = std::move(sight); }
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
    // Living bodies too big to walk through (the nest's queen, docs/design/insect-lair.md): round posts everybody but
    // `owner` slides round. Asked once a step, adds to the list; none if not set.
    struct BodyPost {
        Entity owner = kNoEntity;
        float x = 0.0f, y = 0.0f, radius = 0.0f;
        int level = 0;
    };
    void setBigBodies(std::function<void(std::vector<BodyPost>&)> posts) { bigBodies_ = std::move(posts); }
    // How far a big body reaches from its middle: `ahead` (and behind) and to the `side`, metres; both 0 for one that is
    // person-sized (a person, a sheep), which keeps the usual room. Two big ones never walk into each other, whichever way
    // they face (docs/design/insect-lair.md "No insect stands in another").
    struct BodySpan {
        float ahead = 0.0f, side = 0.0f;
    };
    void setFootprint(std::function<BodySpan(Entity)> footprint) { footprint_ = std::move(footprint); }
    // A pawn on a mount goes at the mount's pace (Riding.h movePace: metres a step, 0 stays, below 0 on foot), and gathers
    // and loses speed no faster than `accel` metres a step, each step; none rides if not set.
    void setRiding(std::function<float(Entity)> pace, float accel) {
        ridePace_ = std::move(pace);
        rideAccel_ = accel;
    }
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
        float newVx = 0.0f;
        float newVy = 0.0f;
        int bucket = 0;
        BodySpan body;        // a big body's, else 0
        float faceX = 1.0f;   // the way a big body faces
        float faceY = 0.0f;
        bool climbed = false;  // came to the end of stairs or a ladder this step: stands at `to`
        float toX = 0.0f;
        float toY = 0.0f;
        int toLevel = 0;
    };

    static float bodyTowards(const Agent& a, float dx, float dy);
    static float pairReach(const Agent& a, const Agent& b);

    std::vector<Agent> agents_;
    std::vector<int> bucketHead_;  // first agent index in each bucket, or -1
    std::vector<int> nextInBucket_;
    uint64_t heldUp_ = 0;
    uint64_t phased_ = 0;
    DoorNumbers doors_;
    const Lights* lights_ = nullptr;
    const TraitBook* traits_ = nullptr;
    std::function<bool(Entity)> darkSight_;
    std::function<float(Entity)> speedFactor_;
    const Weather* weather_ = nullptr;
    std::function<int(Entity)> doorSpeed_;
    std::function<bool(Entity, Entity)> doorOpensAhead_;
    void requestDoorsAhead(Entity pawn, const Mover& mover, float x, float y, int level, const Map& map);
    std::function<float(Entity)> bodyHeight_;
    std::function<float(Entity)> solidBody_;
    std::function<void(std::vector<BodyPost>&)> bigBodies_;
    std::function<BodySpan(Entity)> footprint_;
    std::vector<BodyPost> bodyPosts_;  // this step's
    std::function<float(Entity)> ridePace_;
    float rideAccel_ = 0.02f;
    std::vector<Entity> doorRequests_;  // doors a pawn is in, waiting at or about to walk into this step
};

}  // namespace colony
