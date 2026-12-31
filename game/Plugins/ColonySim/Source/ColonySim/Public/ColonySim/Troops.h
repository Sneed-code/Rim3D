#pragma once

#include "ColonySim/Api.h"
#include "ColonySim/Entity.h"

#include <cstdint>
#include <string>
#include <utility>
#include <vector>

namespace colony {

class Def;
class DefDatabase;
class HealthSystem;
class Things;
struct Colonist;

// How good a faction's people are, apart from their tech level (docs/design/factions.md): a Factions def's `troops`, with a
// PawnKinds def's own `troops` on top. All ours (sneed 2026-12-23: "tech level doesn't relate to strength").
struct TroopSpec {
    int skillMin = -1;    // Shooting and Melee are raised into this range; below 0: as the pawn was made
    int skillMax = -1;
    int quality = -1;     // the usual quality of its weapon and clothes (Quality::level 0 to 6), now and then one off; below 0: plain
    float cost = 1.0f;    // times the kind's combatPower when raid points buy it
    float nerve = -1.0f;  // share of a raid lost at which it runs; 1 and more never does; below 0: RaidRules::fleeLostFraction
    std::vector<std::pair<std::string, float>> implants;  // Hediffs defs of artificial parts and the chance of each
    std::vector<std::string> traits;  // Traits every one of them has

    // Resonance from somewhere else (the Party Line's operators, party-line.md): a level and the Powers it knows.
    int powerLevel = 0;
    std::vector<std::string> powers;

    bool any() const { return skillMin >= 0 || quality >= 0 || !implants.empty() || !traits.empty() || powerLevel > 0; }
};

// `faction` and `kind` may be null.
COLONY_API TroopSpec readTroops(const Def* faction, const Def* kind);
// Before the pawn gets its Colonist part: skills and traits. All from `seed`, so nobody else's random numbers move.
COLONY_API void trainTroop(const DefDatabase& defs, const TroopSpec& spec, uint64_t seed, Colonist& person);
// Once it is dressed and armed: the quality of what it has, and its artificial parts.
COLONY_API void outfitTroop(Things& things, HealthSystem& health, const DefDatabase& defs, const TroopSpec& spec,
                            uint64_t seed, Entity pawn);

// Whether a faction has shown itself yet (Factions `emerges`: a day and raid points, both reached). One without is there from
// the start.
COLONY_API bool factionEmerged(const Def& faction, double day, float points);
// The faction to use as an enemy where `faction` is asked for: itself once it has emerged, else who stands in for it
// (`beforeThen`), itself again when that leads nowhere.
COLONY_API std::string factionStandIn(const DefDatabase& defs, const std::string& faction, double day, float points);

}  // namespace colony
