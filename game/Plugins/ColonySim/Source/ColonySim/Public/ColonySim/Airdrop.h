#pragma once

#include "ColonySim/Api.h"
#include "ColonySim/Defs.h"
#include "ColonySim/Entity.h"
#include "ColonySim/Grid.h"

#include <cstdint>
#include <functional>
#include <string>
#include <vector>

namespace colony {

class GlideSystem;
class Map;
class Rng;
class StateHasher;
class Things;
struct GameTime;

// Paratroopers (sneed 2026-12-23, docs/design/gliders.md section 5). A faction's own craft flies over high up in a straight
// line and its people jump one after the other, each with a parachute (or whatever glider the faction uses) in the bag. The
// craft allows for the wind and jumps them upwind of the place it means; from there every one is a Gliding body like any
// other, that the wind pushes about and that can be shot out of the air.
//
// Whether and how a faction does it is data: Factions `paradrop` {craft, gear, chance, minPoints, heightM, speedMps, gapS}.

struct AirdropStyle {
    std::string craft;          // a Things def with a `shuttle` group
    std::string gear = "Parachute_Round";
    float chance = 0.0f;        // of its assaults that don't come by lander
    float minPoints = 0.0f;     // weaker raids don't
    float heightM = 110.0f;     // over the highest ground under its way
    float speedMps = 26.0f;
    float gapS = 0.7f;          // from one jump to the next
};

// One craft on its way over. Saved as a whole.
struct AirdropRun {
    uint32_t id = 0;
    std::string craft;
    std::string gear;
    std::string faction;
    uint32_t squad = 0;
    float startX = 0.0f;  // where it was at `startStep`, metres; off the map
    float startY = 0.0f;
    float dirX = 1.0f;
    float dirY = 0.0f;
    float z = 0.0f;       // above sea level
    float speed = 26.0f;  // metres a second
    float zoneX = 0.0f;   // what they mean to come down around
    float zoneY = 0.0f;
    int64_t startStep = 0;
    int64_t firstJump = 0;  // step
    int gap = 21;           // steps
    int64_t endStep = 0;    // off the map again
    int jumped = 0;
    std::vector<std::string> kinds;  // PawnKinds, in the order they jump
};

struct AirdropSaved {
    uint32_t nextId = 1;
    std::vector<AirdropRun> runs;
};

class COLONY_API AirdropSystem {
public:
    AirdropSystem(Things& things, Map& map, GlideSystem& glide, const DefDatabase& defs, const GameTime& time, Rng& rng);

    // Makes one of a run's people on the ground cell given, enlisted and dressed; kNoEntity when it stays aboard (the raid is over).
    void setMaker(std::function<Entity(const AirdropRun&, const std::string& kind, CellPos cell)> maker) { maker_ = std::move(maker); }

    // Sends one off on wings of their own instead, in the air there and with that speed; false for one without.
    void setLaunch(std::function<bool(Entity, float x, float y, float z, float vx, float vy)> launch) { launch_ = std::move(launch); }

    // How a faction does it, or false when it has no craft for it.
    bool style(const std::string& faction, AirdropStyle& out) const;
    // Sends enough craft over for all of `kinds` to come down between minM and maxM of the target; returns how many are aboard
    // (0: nowhere open enough). `zone` is where the first load means to land.
    int send(const std::string& faction, uint32_t squad, const std::vector<std::string>& kinds, CellPos target, float minM, float maxM, CellPos& zone);

    const std::vector<AirdropRun>& runs() const { return runs_; }
    void place(const AirdropRun& run, float& x, float& y) const;  // now
    // Every step, before the gliders'.
    void step();

    AirdropSaved saved() const { return AirdropSaved{nextId_, runs_}; }
    bool restore(const AirdropSaved& saved, std::string& error);
    void hashState(StateHasher& h) const;

private:
    bool findZone(CellPos target, float minM, float maxM, CellPos& zone) const;

    Things& things_;
    Map& map_;
    GlideSystem& glide_;
    const DefDatabase& defs_;
    const GameTime& time_;
    Rng& rng_;
    std::function<Entity(const AirdropRun&, const std::string&, CellPos)> maker_;
    std::function<bool(Entity, float, float, float, float, float)> launch_;
    std::vector<AirdropRun> runs_;
    uint32_t nextId_ = 1;
};

}  // namespace colony
