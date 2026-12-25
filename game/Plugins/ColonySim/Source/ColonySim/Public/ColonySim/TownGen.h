#pragma once

#include "ColonySim/Api.h"
#include "ColonySim/Defs.h"

#include <cstdint>
#include <string>
#include <vector>

namespace colony {

// Plans a faction's town by rules (docs/design/faction-towns.md): clan villages round a fire ground, pirate dens along a
// crooked track, Concord garrison towns along an avenue. The styles are data (TownStyles def). The plan is a town layout
// like the traced ones in data/defs/TownLayouts, so Sim::stampTown builds it and the town brain runs it. The same
// style, tier and seed always give the same plan.

// The style a faction's towns have, empty if it has none (its settlements stay ordinary bases).
COLONY_API std::string townStyleOf(const DefDatabase& defs, const std::string& faction);
// Every style that can be built, by name.
COLONY_API std::vector<std::string> townStyles(const DefDatabase& defs);
// How many sizes a style has, and which one a seed gets (by their weights).
COLONY_API int townTiers(const DefDatabase& defs, const std::string& style);
COLONY_API int townTierFor(const DefDatabase& defs, const std::string& style, uint64_t seed);
// What a building is for, by its preset's name ("tp_smithy" is the smithy of the TownPurposes def); empty for a style's own.
COLONY_API std::string townPurposeOf(const std::string& preset);
// A style's rules with its base style's filled in and the buildings of its level (TownPurposes def), as JSON text. Empty if
// there is no such style.
COLONY_API std::string townStyleJson(const DefDatabase& defs, const std::string& style);

class World;

struct TownPlan {
    int size = 0;        // metres a side
    float island = 0.0f; // over 0: it stands on a floating island, on round ground of this radius about its middle
    std::string layout;  // the layout's JSON text; empty when the style doesn't exist
};
COLONY_API TownPlan planTown(const DefDatabase& defs, const std::string& style, int tier, uint64_t seed);
// Whether a style's towns stand on islands in the air (docs/design/sky-towns.md).
COLONY_API bool townInTheAir(const DefDatabase& defs, const std::string& style);
// The town of one of the world's settlements, the same at every visit: its size and streets by the world and the tile, no
// larger than `room` metres. No size: its faction has no style of its own.
COLONY_API TownPlan townPlanFor(const World& world, const DefDatabase& defs, int settlement, int room);
// The seed of the Debug page's town scene in a game of this seed.
COLONY_API uint64_t townDebugSeed(uint64_t gameSeed);
// Whether a plan can be lived in: nothing stands on anything else, everything is inside, every building the style needs
// at least one of is there, and every front door can be walked to from the gate. `why` says what is wrong.
COLONY_API bool townPlanSound(const DefDatabase& defs, const TownPlan& plan, std::string& why);

}  // namespace colony
