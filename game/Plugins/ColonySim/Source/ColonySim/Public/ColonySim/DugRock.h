#pragma once

#include "ColonySim/Api.h"

#include <cstdint>
#include <string>
#include <utility>
#include <vector>

namespace colony {

class Def;
class Map;
class TerrainDress;
struct ProcPiece;

// Real rock on the ceilings and floors of what is dug out under a mountain: tunnels, rooms and the old mines, by one rule
// (docs/design/cave-kit.md "Dug rock"). The numbers are CaveRules.json's "dug".
struct DugRockRules {
    std::vector<std::pair<std::string, std::string>> ceilings, floors, feet, pebbles;  // kind and mesh, of the cave kit
    float pieceM = 3.4f;          // a ceiling piece's side as made
    float planeM = 0.62f;         // where the flat ceiling lies in it, from its lowest point up
    float highM = 0.25f;          // its rim, over the flat ceiling
    float headM = 3.25f;          // rock never hangs lower than this over the floor
    float mineHeadM = 3.65f;      // nor lower than this in an old mine: over the timber sets
    float floorM = 3.2f;          // a floor piece's side as made
    float floorUp = 1.0f;         // of a floor piece's height as made: 3 to 6 cm of rough rock, as in the caves
    float footChance = 0.6f;      // a metre of wall with crumbled stone along it
    float pebbleChance = 0.05f;   // a cell
    float dampM = 11.0f;          // how far apart damp stretches are
    bool on() const { return !ceilings.empty(); }
};

COLONY_API DugRockRules readDugRock(const Def& caveRules, const Def& caveProps);

// What a cell under the mountain already has (from the cave generator), bits.
struct DugRockHas {
    static constexpr uint8_t kCave = 1;    // a natural cave, with ceilings and floors of its own
    static constexpr uint8_t kTimber = 2;  // the timber sets of an old mine
    static constexpr uint8_t kRail = 4;    // its rails
};

// The pieces for the dug-out cells of a square of the map. They depend only on the cells within kDugRockReach of it, and
// each spot's look only on the spot, so digging further on changes nothing here. `kinds`: the kind numbers of the rules'
// ceilings, floors, feet and pebbles, in that order.
constexpr int kDugRockReach = 4;
COLONY_API void dugRock(const Map& map, const TerrainDress* terrain, const DugRockRules& rules, const std::vector<uint8_t>& has, const std::vector<uint16_t>& kinds,
                        uint64_t seed, int x0, int y0, int x1, int y1, std::vector<ProcPiece>& out);

}  // namespace colony
