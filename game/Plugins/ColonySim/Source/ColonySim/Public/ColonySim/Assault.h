#pragma once

#include "ColonySim/Api.h"
#include "ColonySim/Entity.h"
#include "ColonySim/Grid.h"

#include <cstdint>
#include <string>
#include <vector>

namespace colony {

class DefDatabase;

// The colony attacking a settlement (docs/design/assault.md). Sim only: it runs on another map of a settlement's tile
// (W6) while the colony's people fight its defenders there. Its parts:
// - the defenders' commander: hold points on three lines (the outer wall, an inner ring, the keep in the middle); the
//   garrison is spread over the current line's points that face the attackers, falls back to the next line when the
//   line is broken, and runs when too few are left;
// - reinforcements: other settlements of the defenders' faction near on the world map send a group each, which walks in
//   from the side its home lies on;
// - allies: a faction allied to the colony asked for military aid (AssaultCommand "allies") sends a group that fights
//   on the player's side (FighterSystem::setAllies);
// - the outcome: taken (no defender left standing and none on the way), repelled (the colony's people there all down)
//   or withdrawn (they all left). A taken settlement is razed on the world map (Sim::razedSettlements).

enum class AssaultPhase : uint8_t { None, UnderAttack, Taken, Repelled, Withdrawn };
COLONY_API const char* assaultPhaseName(AssaultPhase phase);

// The defence lines, outermost first: the wall, an inner ring, the keep. Defenders only ever fall back inwards.
inline constexpr int kAssaultLines = 3;

struct AssaultHoldPoint {
    CellPos cell;
    uint8_t line = 0;  // 0 outer wall, 1 inner ring, 2 keep
};

// A defender of the garrison and the hold point it was sent to (an index into AssaultState::points, -1 for none).
struct AssaultPost {
    Entity pawn = kNoEntity;
    int point = -1;
};

// A group on its way to the settlement's map: reinforcements of the defenders' faction or an allied contingent.
struct AssaultArrival {
    std::string faction;  // Factions defName
    float points = 0.0f;  // raid points it is bought with
    int64_t at = 0;       // game second it walks in
    int edge = -1;        // the map edge it walks in at (0 north, 1 east, 2 south, 3 west, -1 any)
    bool ally = false;
};

// Everything the assault keeps between steps; saved in section "assault" (Save.cpp).
struct AssaultState {
    AssaultPhase phase = AssaultPhase::None;
    std::string faction;  // the defenders' Factions defName
    uint32_t visit = 0;   // the settlement's visit on this map's trade system
    CellPos centre;       // the settlement's middle
    int radius = 0;       // half its size, cells
    int64_t startedAt = 0;
    int64_t endedAt = 0;
    int64_t nextThink = 0;
    int line = 0;               // the line the garrison holds now
    int defendersAtStart = 0;   // able garrison when the assault started
    int lineStrength = 0;       // able garrison when the current line was taken up
    bool routed = false;        // the garrison broke and runs
    int attackEdge = -1;        // the edge nearest the attackers when it started (allies come in there)
    int reinforcementsCalled = 0;
    std::vector<AssaultHoldPoint> points;   // every line's, in line order
    std::vector<AssaultHoldPoint> extraPoints;  // given by a town layout (Sim::addAssaultHoldPoint), used first
    std::vector<Entity> extraDefenders;     // given by a town (Sim::addAssaultDefenders), sorted
    std::vector<AssaultPost> posts;         // by pawn
    std::vector<AssaultArrival> coming;     // by time, then in the order called
    std::vector<uint32_t> squads;           // raid squads it brought here: reinforcements and allies, sorted
    std::vector<std::string> alliesCalled;  // allied factions asked this assault (once each)
};

// The numbers (AssaultRules in data/defs/Rules/AssaultRules.json).
struct AssaultRules {
    int thinkEverySeconds = 10;
    float lineRadius[kAssaultLines] = {1.0f, 0.5f, 0.0f};  // fraction of the settlement's half size
    int wallInset = 2;            // the outer line stands this many cells inside the settlement's edge
    float holdLeash = 6.0f;       // metres a defender may stand from its hold point
    float fallBackBelow[kAssaultLines - 1] = {0.6f, 0.35f};  // able share of the line's start strength
    float breachRatio = 1.5f;     // attackers inside a line's ring at this many per able defender break it
    float routBelow = 0.2f;       // able share of the garrison at the start: below it the rest run
    int reinforceRangeTiles = 8;  // other settlements of the faction this near send a group
    int reinforceMaxGroups = 2;
    float reinforceHoursPerTile = 2.0f;
    float reinforceMinHours = 2.0f;
    float pointsPerDefender = 130.0f;  // a gunner's raid points (settlements.md)
    float reinforceStrength = 0.5f;    // a group is worth this share of the garrison's points
    float allyGoodwillCost = 31.0f;    // military aid (comms-console.md)
    float allyPoints[2] = {500.0f, 800.0f};
    float allyArriveHours = 1.0f;
    static AssaultRules read(const DefDatabase& defs);
};

}  // namespace colony
