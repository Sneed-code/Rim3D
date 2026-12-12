#pragma once

#include "ColonySim/Api.h"
#include "ColonySim/Entity.h"
#include "ColonySim/Solids.h"

#include <cstdint>
#include <string>
#include <vector>

namespace colony {

class DefDatabase;
class Map;
class Things;

// Knock-overs (sneed 2026-12-10, docs/design/solids.md "Knocked over"): free-standing furniture tips over when something
// hits it hard enough, about the bottom edge facing the way it was pushed, and lies where it fell, solid, until a pawn
// stands it up (the Upright order) or moves it (reinstall). The sim decides all of it; Unreal draws the fall.
//
// The rule is real physics: tipping a thing over its edge lifts its centre of mass from its height h to the corner's
// reach sqrt(h^2 + d^2), d the distance from the centre of mass to that edge, so it takes m g (sqrt(h^2 + d^2) - h)
// joules. A body that runs into it gives `shoveShare` of its own energy (1/2 m v^2) to that; a blast gives its push.
// Its weight is what it is made of: the def's own `stats.mass` (RimWorld's, where it has one), else the mass of its costs
// (every material's RimWorld mass times the count, the stuff it was made of for `costStuffCount`).
//
// Anchored, never tipped: anything whose model is not solid (walls, doors and other Impassable works, traps, bridges...),
// anything bolted down (Structure, Security and Ship categories, turrets, artillery, `building.anchored` or
// `building.minifiable: 0`), heavier than `anchorMassKg` or bigger than `maxFootprintCells`.

// The ToppleRules def (these values when it is missing); all ours, RimWorld has no knock-overs.
struct ToppleNumbers {
    double shoveShare = 0.15;        // share of a running body's energy that goes into tipping what it runs into
    double minBumpSpeed = 2.5;       // metres per real second: slower (walking into it) never knocks anything over
    // Tip or slide: a push at height hp tips a thing only if hp x friction reaches d, its centre of mass's distance from the
    // edge (else it would slide first, and sliding isn't drawn: it stays). A body hits at about hip height; a blast's push
    // acts at the middle of its height.
    double groundFriction = 0.5;
    double bodyPushHeightM = 1.0;
    double blastJoulesPerDamage = 40.0;  // a blast's push on a building in its reach, joules per point of its damage there
    double anchorMassKg = 500.0;
    int maxFootprintCells = 4;
    double gravity = 9.81;
    double minFallTurnSine = 0.5;    // a fall that would turn it less than 30 degrees (an overhang meets the ground) isn't one
    double uprightSecondsPerKg = 0.6;    // game seconds of work at speed 1 to stand it up, per kg...
    double uprightMinSeconds = 60.0;     // ...at least this
    double uprightMaxSeconds = 1800.0;   // ...at most this
    double defaultStuffMassKg = 0.5;     // a stuff's mass when its def has none
};
COLONY_API ToppleNumbers readToppleNumbers(const DefDatabase& defs);

// The player's Upright order on a knocked-over building (ThingMarkCommand Upright): a constructor stands it up.
struct UprightMarked {
    uint8_t set = 1;
};

// A powered building that was switched on when it fell (it is switched off while down, back on when stood up).
struct ToppledWasOn {
    uint8_t set = 1;
};

class COLONY_API ToppleSystem {
public:
    ToppleSystem(Things& things, Map& map, const DefDatabase& defs);

    const ToppleNumbers& numbers() const { return numbers_; }

    // Free-standing: it could ever be tipped over (built, spawned, solid, not anchored, not too big or heavy).
    bool toppleable(Entity building, std::string* why = nullptr) const;
    bool toppled(Entity building) const;
    // Kilograms, from what it is made of.
    float massKg(Entity building) const;
    // Joules it takes to tip it over towards (dirX, dirY) (any length); fills how it would lie. Negative when it can't fall
    // that way (anchored, already down, or its own overhang would hold it).
    // `lever` gets d, the centre of mass's distance from the edge it turns about, and `top` its height, metres.
    float tipEnergy(Entity building, float dirX, float dirY, Toppled* lies = nullptr, float* lever = nullptr,
                    float* top = nullptr) const;
    // A push of `joules` towards (dirX, dirY) at `height` metres above its foot (0 or less: its middle): it tips over when
    // that is enough, the push is high enough to tip rather than slide it (groundFriction) and where it would lie is clear
    // (no wall, no other building's shape, inside the map). True when it fell.
    bool push(Entity building, float dirX, float dirY, float joules, uint64_t step, float height = 0.0f);
    // A body of `massKg` moving at `speed` metres per real second runs into the building: push() with its share of energy.
    bool bump(Entity building, float dirX, float dirY, float massKg, float speed, uint64_t step);
    // Stands a knocked-over building up where it was (switching it back on as it was) and clears the Upright order.
    void upright(Entity building);
    // Game seconds of work at speed 1 to stand it up.
    float uprightWork(Entity building) const;
    // Blast push (docs/design/solids.md): every toppleable building whose shape is within `radius` of (x, y) on `level`,
    // pushed away from the centre with `damage` (the blast's damage at the centre) falling off with distance as the blast's.
    void blast(float x, float y, int level, float radius, float damage, uint64_t step);

private:
    // The standing building's hull corners on the map (x, y, z triples, z above its floor) and its centre.
    bool standingHulls(Entity building, std::vector<std::vector<float>>& hulls, float& cx, float& cy) const;
    bool lyingClear(Entity building, const Toppled& lies) const;

    Things& things_;
    Map& map_;
    const DefDatabase& defs_;
    ToppleNumbers numbers_;
};

}  // namespace colony
