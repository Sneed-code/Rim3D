// The imperial cruiser's inside as ground one can walk on (docs/design/imperial-ship.md "Aboard"): its seven rooms round a ring
// of passages, all on one deck, on a map of its own. The deck plan (data/ships/<plan>.json) is written by the scripts that model
// the rooms, so what one sees is what one walks into. A pure function of that file, so nothing of the walls is saved: the map is
// stamped again when a game loads. The doors are real doors, and the guards, the loot and "cleared" are a site's (Sites.h).
// Unreal draws the same plan (UImperialDeckSubsystem).
//
// The great temple (docs/design/great-temple.md) is such a place as well: its plan is drawn from the world's seed (TempleGen.h)
// instead of read from a file, and it has gates, things to use, traps and guards who wait behind the gates.
//
// The colony's own starship has such a deck too (docs/design/starship.md "Inside"): three heights joined by stairs, nobody on guard.
#pragma once

#include "ColonySim/Api.h"
#include "ColonySim/Entity.h"
#include "ColonySim/Grid.h"

#include <cstdint>
#include <string>
#include <vector>

namespace colony {

class DefDatabase;
class Map;
class World;
struct SitePlan;

// Whose the ship's walls and furniture are in the SolidLayer: no thing of the game, so nothing damages them (no holes in the hull).
inline constexpr Entity kShipSolids = static_cast<Entity>(0xFFFFDu);

// Whose deck: the names of their Rules defs.
inline constexpr const char* kImperialDeck = "ShipDeckRules";
inline constexpr const char* kStarshipDeck = "StarshipDeckRules";
inline constexpr const char* kTempleDeck = "TempleDeckRules";
inline constexpr const char* kDrawnTemple = "great_temple";  // the `plan` that is no file

// The numbers (ShipDeckRules, StarshipDeckRules and TempleDeckRules in data/defs/Rules). All ours.
struct ShipDeckRules {
    std::string plan;    // data/ships/<plan>.json; empty: there is no ship to go aboard
    std::string name;    // what the ship is called
    std::string kind;    // its SiteKinds def: whose guards, what is found there; empty: nobody and nothing
    std::vector<std::string> kinds;  // or one PlaceKinds def for each tier of its rooms, the outermost first
    std::string trap;    // the Things def of what lies hidden in the floor
    std::string door;    // the Things def of a door leaf
    float points = 0.0f;  // the guards' threat points
    float glow = 0.8f;   // the light of its lamps, 0 to 1
    static ShipDeckRules read(const DefDatabase& defs, const char* which = kImperialDeck);
};

struct ShipDeckRoom {
    std::string name;
    std::string role;
    CellRect rect;
    int depth = 0;  // rooms from the hangar
    int tier = 0;   // which of the rules' `kinds` guards it
};

struct ShipDeckDoor {
    CellPos cell;
    bool alongX = true;  // it shuts a way that runs along y
};

struct ShipDeckLoot {
    std::string table;  // LootTables
    CellPos cell;
};

// Furniture that is a thing of the game, used like the same thing in a base. Its model is part of the room.
struct ShipDeckThing {
    std::string def;  // Things
    CellPos cell;     // its lowest cell
    Rot4 face = Rot4::North;
};

// Shut until everything in `keys` has been used, or until the guardian (PlaceKinds `guardian`) has fallen.
struct ShipDeckGate {
    std::string id;
    std::string def;  // Things
    CellPos cell;     // its lowest cell
    Rot4 face = Rot4::North;
    std::vector<std::string> keys;  // ids of uses
    bool guardian = false;
};

struct ShipDeckUse {
    std::string id;
    std::string def;  // a Things def with `use`
    CellPos cell;     // its lowest cell
    Rot4 face = Rot4::North;
};


struct ShipDeck {
    std::string rules;  // kImperialDeck, kStarshipDeck or kTempleDeck
    std::string plan;
    std::string name;
    CellPos arrival;  // in the hangar, by the way out
    std::vector<ShipDeckRoom> rooms;
    std::vector<ShipDeckDoor> doors;
    std::vector<CellPos> posts;  // where guards stand, the innermost last
    std::vector<ShipDeckLoot> loot;
    std::vector<ShipDeckThing> furniture;
    std::vector<ShipDeckGate> gates;
    std::vector<ShipDeckUse> uses;
    std::vector<CellPos> traps;
    std::vector<CellPos> clues;  // where something can be read
    int openCells = 0;
    int shapes = 0;
};

// The world tile the ship floats over, and whose map is its deck: open water next to Thalassa, where nobody can walk or settle, so
// the tile is the ship's alone. -1 when there is no city, no water beside it or no ship. The same world always gives the same tile.
COLONY_API int shipDeckTile(const World& world, const DefDatabase& defs);

// The tile whose map is the colony's own starship's inside, wherever the ship is: open water nobody can visit, far from the other's.
COLONY_API int starshipDeckTile(const World& world, const DefDatabase& defs);

// The tile whose map is the great temple's inside: open water nobody can visit, neither ship's.
COLONY_API int templeDeckTile(const World& world, const DefDatabase& defs);

// Which ship's deck a tile's map is: the name of its rules, or null.
COLONY_API const char* shipDeckAt(const World& world, const DefDatabase& defs, int tile);

// How many metres each way the deck's map is; 0 when its plan can't be read.
COLONY_API int shipDeckMapSize(const DefDatabase& defs, const char* which = kImperialDeck);

// The plan as text, the same JSON whether it is a file or drawn: Unreal places the great temple's pieces from it. Empty if there is none.
COLONY_API std::string shipDeckPlanText(const DefDatabase& defs, const char* which, uint64_t worldSeed);

// Turns a flat map into the ship's deck; `worldSeed` is what a drawn plan is drawn from. False, with the reason, when the plan can't be read or doesn't fit.
COLONY_API bool stampShipDeck(const DefDatabase& defs, Map& map, ShipDeck& out, std::string& error, const char* which = kImperialDeck, uint64_t worldSeed = 0);

// The deck as a place to explore: guards at its posts, loot in its rooms, the bridge the deepest. In map cells. `tier`: only the rooms
// guarded together (-1: all); its `rooms` are empty when there is none of that tier.
COLONY_API SitePlan shipDeckSite(const ShipDeck& deck, const Map& map, int tier = -1);

}  // namespace colony
