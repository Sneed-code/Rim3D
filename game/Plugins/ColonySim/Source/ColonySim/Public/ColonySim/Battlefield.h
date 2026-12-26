// The Debug battle (sneed 2026-12-03, docs/design/battlefield.md): two hostile factions of 100 fighters each, people of
// every race on both sides, on a field with sandbag lines, barricades and ruined walls, made like a random raid, to watch the combat AI.
#pragma once

#include "ColonySim/Api.h"
#include "ColonySim/Entity.h"
#include "ColonySim/Grid.h"

#include <cstdint>
#include <string>

namespace colony {

class DefDatabase;
class Sim;

// The Scenarios def a battle sim starts with (no colonists, no protagonist).
inline constexpr const char* kBattlefieldScenario = "Battlefield";

struct BattlefieldCounts {
    int fighters[2] = {0, 0};  // pawns each side set down
    int naked[2] = {0, 0};     // of them with nothing on
    int armoured[2] = {0, 0};  // of them in marine, recon or cataphract armour
    int races[2] = {0, 0};     // how many different lineages (Lineages defs) stand on it
    int winged[2] = {0, 0};    // of them who fly
    int grenadiers[2] = {0, 0};  // of them carrying grenades
    int sandbags = 0;
    int barricades = 0;
    int ruinWalls = 0;
    uint32_t squads[2] = {0, 0};
    std::string factions[2];
    CellPos centre[2];  // where each side starts
    CellPos middle;     // the middle of the field
    int front = 0;      // metres it is wide
};

// The map size BattlefieldRules asks for (cells per side), 160 if the rules are missing.
COLONY_API int battlefieldMapSize(const DefDatabase& defs);

// Lays out the field on a sim started with the Battlefield scenario: clears the plants off it, builds two sandbag lines
// in front of each side, barricades and ruins between them, then sets down the two sides (BattlefieldRules) as
// skirmish squads that go for each other. `seed` picks the layout, the gear and weapon shares and the people, so a
// new seed is a new battle. Empty on success, else what went wrong in plain words.
// `perSide` fighters a side instead of the rules' own `perSide` (0 keeps that): the front, its cover and the gear dealt out,
// which the rules give for a side of `sides.count`, grow with it.
COLONY_API std::string setUpBattlefield(Sim& sim, uint64_t seed, BattlefieldCounts& counts, int perSide = 0);

// You in the battle (sneed 2026-12-03): a protagonist set down at the south edge of the field, level with its middle,
// that no fighter of either side aims at or goes for (NobodysTarget); stray shots and blasts still hit it. kNoEntity if
// it can't be placed. Call after setUpBattlefield.
COLONY_API Entity addBattlefieldPlayer(Sim& sim, uint64_t seed, const BattlefieldCounts& counts);

}  // namespace colony
