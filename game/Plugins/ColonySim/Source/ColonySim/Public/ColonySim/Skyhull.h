#pragma once

#include "ColonySim/Api.h"
#include "ColonySim/Defs.h"
#include "ColonySim/Entity.h"
#include "ColonySim/Grid.h"
#include "ColonySim/PitchedRoofs.h"

#include <cstdint>
#include <map>
#include <string>
#include <utility>
#include <vector>

namespace colony {

class AircraftSystem;
class DefDatabase;
class Floors;
class HealthSystem;
class JobSystem;
class Map;
class StateHasher;
class Things;
struct GameTime;

// The skyhull (RimWorld's gravship; docs/design/skyhull.md): a base built on lift deck that flies to another place with
// everything on it. This system belongs to one map: it knows the deck, finds the hull a lift engine holds together and
// says why it can't fly. The flight itself, which goes from map to map, is the colony sim's (Sim::skyhullFlights,
// SkyhullFlights.cpp).

// What a Things def is on a skyhull (its `skyhull.part`).
enum class SkyhullPart : uint8_t { None, Engine, Console, Thruster, Extender, Jammer, Anchor };

// The numbers (SkyhullRules in data/defs/Rules).
struct COLONY_API SkyhullRules {
    std::string deckFloor = "LiftDeck";
    std::string fuelItem = "Chemfuel";
    int cellsBase = 500;           // deck cells one engine lifts
    int cellsPerExtender = 250;
    int extendersMax = 6;
    float engineRadius = 19.0f;    // cells from the engine its field reaches
    float extenderRadius = 17.0f;
    float fuelPerTile = 10.0f;
    float fuelMin = 50.0f;
    int exhaustCells = 5;          // clear cells behind a thruster
    float thrusterWorksAbove = 0.5f;  // share of its hit points under which a thruster gives nothing
    int boardSeconds = 90;         // real seconds at 1x people get to come aboard
    int spoolSeconds = 8;
    int climbSeconds = 10;         // the shortest time between maps
    double secondsPerTile = 20.0;  // sim steps a world tile takes
    int hoverSeconds = 60;         // over the place, for the player to move the landing spot
    int descendSeconds = 8;
    double cooldownDays = 2.0;     // the engine rests after a landing, at launch quality 0
    double cooldownDaysBest = 0.5; // and at quality 1
    float mishapChance = 0.3f;     // of a rough landing at quality 0; none at 1
    float scorchCells = 4.0f;      // how far the lift tears the ground up without a lift anchor
    float maxSlopeM = 2.0f;        // ground that rises more than this under the hull can't be landed on
    float pilotShare = 0.2f;       // quality a pilot at 100% adds
    float pilotShareBest = 0.3f;   // and at 250%
    float crewShare = 0.02f;       // each of the crew, five at most
    int crewMax = 5;
    static SkyhullRules read(const DefDatabase& defs);
};

// One skyhull as it stands on a map: what the engine's field holds.
struct SkyhullReport {
    Entity engine = kNoEntity;
    std::vector<int> cells;           // its deck, ground cell indices, sorted
    int limit = 0;                    // deck cells its field can hold
    int leftOut = 0;                  // deck joined to it but outside the field or past the limit: it stays behind
    std::vector<Entity> consoles;     // by id, as all the lists
    std::vector<Entity> thrusters;    // that push
    std::vector<Entity> blockedThrusters;  // broken ones, or with something in their exhaust
    std::vector<Entity> tanks;
    int extenders = 0;
    bool jammer = false;
    bool anchored = false;            // a lift anchor stands on this map
    float fuel = 0.0f;
    float fuelCapacity = 0.0f;
    int thrustRange = 0;              // world tiles the thrusters can push it
    int range = 0;                    // and with the fuel it has now
    std::vector<Entity> aboard;       // the colony's living people on it
    std::vector<Entity> ashore;       // free colonists on this map who aren't
    int others = 0;                   // prisoners, animals and machines aboard
    int buildings = 0;
    int64_t readyAt = 0;              // game second the engine has cooled down
    std::vector<std::string> problems;  // why it can't take off, in plain words; empty when it can

    bool hasCell(int index) const;
};

class COLONY_API SkyhullSystem {
public:
    SkyhullSystem(Map& map, Things& things, Floors& floors, HealthSystem& health, AircraftSystem& aircraft, const DefDatabase& defs,
                  const GameTime& time);

    const SkyhullRules& rules() const { return rules_; }
    SkyhullPart partOf(DefId def) const;
    SkyhullPart partOf(Entity building) const;
    // Any lift engine stands on this map (finished).
    bool any() const;

    // Keeps the deck in step with the floors: a carpet or tiles may lie on it, and taking those up shows it again.
    void step();
    bool deckAt(CellPos c) const;
    const std::map<int, uint8_t>& deck() const { return deck_; }

    // Every hull on the map, by engine id. Worked out again when something was built or a second went by.
    const std::vector<SkyhullReport>& hulls() const;
    // The hull this building belongs to (its engine, a console, a tank...), or null.
    const SkyhullReport* hullOf(Entity building) const;
    // Works one engine's hull out now.
    SkyhullReport inspect(Entity engine) const;

    // The cells behind a thruster that must stay clear.
    std::vector<CellPos> exhaustCells(Entity thruster) const;

    // How well a take-off would go, 0 to 1, with this pilot (docs/design/skyhull.md, "Quality").
    float launchQuality(const SkyhullReport& hull, Entity pilot) const;
    // The best pilot aboard: a free colonist who can stand, the cleverest; kNoEntity for none.
    Entity bestPilot(const SkyhullReport& hull) const;

    // Whether the hull `cells` (offsets from `origin`'s corner) can come down with its corner at (x, y). `why` in plain
    // words when it can't. Plants, items and people under it don't matter: they are cleared or moved.
    bool canLand(const std::vector<CellPos>& cells, int x, int y, std::string* why = nullptr) const;
    // The nearest place to (x, y) it can come down with its corner there; false if the map has none.
    bool findLanding(const std::vector<CellPos>& cells, int x, int y, CellPos& out) const;

    // Fuel of the hull's tanks, taken evenly from first to last by id.
    void burn(const SkyhullReport& hull, float amount);

    int64_t readyAt(Entity engine) const;
    void setReadyAt(Entity engine, int64_t second);
    const std::map<Entity, int64_t>& cooling() const { return readyAt_; }

    // Lays deck under the floors at these cells, or forgets it (a hull arriving or leaving).
    void putDeck(const std::vector<std::pair<int, uint8_t>>& cells);
    void takeDeck(const std::vector<int>& cells);
    void touch() { stamp_ = ~uint64_t{0}; }
    bool restore(const std::vector<std::pair<int, uint8_t>>& deck, const std::vector<std::pair<Entity, int64_t>>& readyAt);
    void hashState(StateHasher& h) const;

private:
    struct PartNumbers {
        SkyhullPart part = SkyhullPart::None;
        int range = 0;
        int max = 0;
        float quality = 0.0f;
    };
    bool finished(Entity building) const;
    bool landable(CellPos c, std::string* why) const;

    Map& map_;
    Things& things_;
    Floors& floors_;
    HealthSystem& health_;
    AircraftSystem& aircraft_;
    const DefDatabase& defs_;
    const GameTime& time_;
    SkyhullRules rules_;
    DefId deckDef_;
    DefId fuelDef_;
    std::vector<PartNumbers> parts_;   // per def id
    std::map<int, uint8_t> deck_;      // ground cell -> 1 while another floor lies on it
    std::map<Entity, int64_t> readyAt_;
    uint64_t floorsSeen_ = ~uint64_t{0};
    mutable uint64_t stamp_ = ~uint64_t{0};
    mutable std::vector<SkyhullReport> hulls_;
};

// ---- Flights ------------------------------------------------------------------------------------

enum class SkyhullStage : uint8_t {
    Boarding,    // people walk aboard, the pilot to the console
    Spooling,    // the engine winds up; still on the ground
    Cruising,    // off every map
    Hovering,    // over the place, waiting for the landing spot
    Descending,  // coming down on it
    Gone,        // left the world for good (the story's ending)
};
inline constexpr int kSkyhullStages = 6;

// Off the world altogether: SkyhullCommand::tile for the ending. Closed until the story opens it
// (Sim::openSkyhullWayOut).
inline constexpr int kSkyhullOffWorld = -2;
// AwayPawn::tile of someone aboard a hull in the air: this minus the flight's id.
inline constexpr int kSkyhullAwayTile = -1000;

struct SkyhullFlight {
    int id = 0;
    SkyhullStage stage = SkyhullStage::Boarding;
    int stageSteps = 0;                // steps the stage has lasted
    int fromMap = -1;                  // the map it left (-1: the colony's)
    int to = -1;                       // the world tile it flies to
    int atMap = -2;                    // from Hovering: the map it is over (-1 the colony's, -2 not there yet)
    Entity engine = kNoEntity;         // on the map it is (or was) on
    Entity pilot = kNoEntity;
    Entity control = kNoEntity;        // the player's own colonist, if aboard: under control again after landing
    std::vector<Entity> boarding;      // who was called aboard
    double cruiseSteps = 0.0;
    int64_t mapSecond = 0;             // game second the map it flies to is made for (it is made while it flies)
    float quality = 0.0f;
    float fuelUsed = 0.0f;
    uint64_t seed = 0;                 // rolls the landing
    int cornerX = 0;                   // the hull's lowest cell corner where it took off
    int cornerY = 0;
    std::vector<CellPos> cells;        // its deck, from its lowest corner, as it is turned now
    int turns = 0;                     // quarter turns since it took off, 0 to 3 (HullPlacement)
    int landX = 0;                     // the corner where it comes down
    int landY = 0;
    bool haveSpot = false;
    bool picked = false;               // the player chose the spot
    bool turnedBack = false;           // there was nowhere to land and it flew home
    std::vector<uint8_t> cargo;        // everything on it, as a save of its own
};

// Where a hull's load goes: from the corner it was taken off at to the corner it comes down at, turned on the way. A
// quarter turn is the one the game draws buildings with (Grid.h, footprintPoint): (x, y) -> (-y, x), clockwise seen from
// above.
struct COLONY_API HullPlacement {
    int fromX = 0;  // its lowest corner where it took off
    int fromY = 0;
    int sizeX = 0;  // and its size there, cells
    int sizeY = 0;
    int toX = 0;    // the lowest corner it comes down with
    int toY = 0;
    int turns = 0;  // 0 to 3

    CellPos cell(CellPos c) const;
    CellRect rect(const CellRect& r) const;
    void point(float& x, float& y) const;
    void way(float& x, float& y) const;  // a direction
    // A building's facing. Most turn as their model does. `byFront` is for those whose facing means a side of the map (a
    // work spot, where stairs lead, a cooler's cold side: North is +y there, East +x), which run round the other way.
    Rot4 facing(Rot4 rot, bool byFront) const;
    int turnedX() const { return turns % 2 == 0 ? sizeX : sizeY; }
    int turnedY() const { return turns % 2 == 0 ? sizeY : sizeX; }
};
// Which of the two a building is (HullPlacement::facing).
COLONY_API bool hullTurnsByFront(const Def& def);

// One building, item or piece of floor of a hull in the air, for drawing it: metres from the hull's corner.
struct SkyhullPiece {
    DefId def;
    DefId stuff;
    bool floor = false;     // a Terrain def lying on the ground cell at (x, y)
    bool item = false;      // lies there, or stands on a shelf
    float x = 0.0f;         // the footprint's middle
    float y = 0.0f;
    int level = 0;
    Rot4 rotation = Rot4::North;
    Entity thing = kNoEntity;  // its id on the map it left
};

// Someone standing on a hull in the air (the downed and the dead lie out of sight).
struct SkyhullPerson {
    Entity pawn = kNoEntity;  // the id on the map it left
    float x = 0.0f;
    float y = 0.0f;
    int level = 0;
    float facingX = 0.0f;     // 0 and 0: nothing said
    float facingY = 0.0f;
};

// A hull in the air as it is turned now, everything from its corner.
struct SkyhullLook {
    std::vector<SkyhullPiece> pieces;
    std::vector<CellPos> roofs;         // cells under a flat built roof, no floor over it
    std::vector<SkyhullPerson> people;
    std::vector<PitchedRoof> pitched;   // their tiles are among the pieces
};

COLONY_API const char* skyhullStageName(SkyhullStage stage);

}  // namespace colony
