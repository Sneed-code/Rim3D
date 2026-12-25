#pragma once

#include "ColonySim/Api.h"
#include "ColonySim/Defs.h"
#include "ColonySim/Entity.h"
#include "ColonySim/Grid.h"

#include <array>
#include <cstdint>
#include <functional>
#include <map>
#include <string>
#include <utility>
#include <vector>

namespace colony {

class Map;
class StateHasher;
class Things;

// Fish and fishing (docs/design/fishing.md). Every pond, lake, river and stretch of sea on the map holds its own fish, counted
// by kind. Lines, nets, traps, boats and fish-eating animals all take from the same count, and it only grows back so fast: a
// pond fished flat stays poor for seasons, the sea and a river are topped up from beyond the map.
//
// RimWorld (Odyssey) is the baseline: about 300 fish make fishing as good as it gets, a population regrows 2.5% of its most a
// day, 7,500 ticks of fishing land 1 to 6 fish. What is ours: kinds with their own depth, season and hour, spawning seasons,
// shoals that wander, collapse when overfished, nets that take the young ones too.

enum class WaterKind : uint8_t { Pond, Lake, River, Sea };
COLONY_API const char* waterKindName(WaterKind kind);

enum class FishGear : uint8_t { Line = 1, Trap = 2, Net = 4 };

// What a Things def's `fish` block says.
struct FishSpecies {
    DefId item;
    std::string name;             // the def's name
    bool fresh = false;
    bool salt = false;
    float share = 1.0f;           // of a water's fish, against the other kinds that live there
    float depthMin = 0.0f;        // metres of water it is caught in
    float depthMax = 1000.0f;
    std::array<float, 4> seasons{{1.0f, 1.0f, 1.0f, 1.0f}};  // how many are about: spring, summer, autumn, winter
    int spawns = -1;              // the season it breeds in: grows back fast then, slowly the rest of the year. -1 none
    float meanMin = -100.0f;      // the year's mean temperature it lives in, degrees
    float meanMax = 100.0f;
    float night = 1.0f;           // how it bites in the dark, against by day
    uint8_t gear = 7;             // FishGear bits that catch it
    float bites = 0.0f;           // damage it does to the hand that lands it, now and then
    std::string hurts;            // and the DamageTypes def of that
};

struct FishingNumbers {
    double perSquareMetre = 0.05;     // fish a square metre of water 1.5 m deep holds
    double mostFish = 2500.0;
    int smallestBody = 30;            // cells: a smaller puddle holds none
    double fullAt = 300.0;            // RimWorld: fishing is at its best from this many fish
    double batchMin = 1.0;            // fish a batch lands at yield 1, with no fish and with `fullAt`
    double batchMax = 6.0;
    double batchSeconds = 10800.0;    // RimWorld: 7,500 ticks
    double regrowth = 0.025;          // a day, of the most
    double spawnFactor = 2.2;         // regrowth in the breeding season; the other three share what is left, so a year is the same
    double collapseBelow = 0.10;      // under this share of its most a kind grows back in step with how few are left
    double immigration = 0.004;       // a day, of the most, from beyond the map: sea and river
    double leave = 0.10;              // a day, of those too many for the season
    double shoalFactor = 1.5;
    double shoalRadius = 14.0;
    int shoalHours = 3;
    double shoalEvery = 6000.0;       // square metres of water a shoal
    double keep = 0.5;                // a new fishing ground stops at this share of the most
    double trapKeep = 0.3;            // traps outside any fishing ground stop here
    double byCatch = 0.35;            // young fish a net wastes, for each fish it keeps
    double badChance = 0.02;          // RimWorld, a batch
    double rareChance = 0.01;
    double pauseDays = 5.0;           // RimWorld: days between two bad catches, and two rare ones
    double skillYieldLow = 0.30;      // RimWorld: yield at Animals 0, +10% a level to 4, 75% at 5, +5% a level after
    double speedBase = 0.75;          // RimWorld
    double speedPerLevel = 0.025;
    double xpPerSecond = 0.048611;
};

struct WaterBody {
    WaterKind kind = WaterKind::Pond;
    CellPos anchor;             // its first cell in row order
    int cells = 0;
    float meanDepth = 0.0f;
    float maxDepth = 0.0f;
    bool open = false;          // goes on past the map's edge
    double most = 0.0;          // fish it holds at its fullest
    std::vector<double> stock;  // per species()
    std::vector<double> room;   // the most of each kind, before seasons
    double total() const;
};

// A place the player marked for fishing: a rectangle, of which the water counts.
struct FishingZone {
    uint32_t id = 0;
    CellRect rect;
    bool on = true;
    double keep = 0.5;  // stop when the water holds less than this share of its most
};

// On every building whose def has a `fishTrap` block: a trap or a set net.
struct TrapCatch {
    std::vector<std::pair<DefId, int>> fish;
    double due = 0.0;     // part of the next one
    int held() const;
};

struct TrapSpec {
    bool valid = false;
    FishGear gear = FishGear::Trap;
    double perDay = 3.0;   // in water full of fish
    int holds = 10;
    int emptyAt = 5;       // somebody comes for it from this many
};

struct FishHaul {
    DefId item;            // none: nothing this time
    int count = 0;
    bool rare = false;     // not a fish: something the line brought up
    float hurt = 0.0f;     // the fish bit or stung
    std::string hurts;     // DamageTypes def
};

struct FishShoal {
    int body = 0;
    float x = 0.0f;
    float y = 0.0f;
    float radius = 0.0f;
};

// The player's own line in the water (WaterOrderCommand "cast", "strike"): steps, not calendar.
struct PlayerLine {
    Entity pawn = kNoEntity;
    float x = 0.0f;        // the float
    float y = 0.0f;
    int64_t castAt = 0;
    int64_t biteAt = 0;
    int64_t biteEnds = 0;
};

struct FishBodySaved {
    CellPos anchor;
    WaterKind kind = WaterKind::Pond;
    std::vector<std::pair<std::string, double>> stock;  // by def name
    float meanDepth = -1.0f;  // as measured when the waters were last drawn (below 0: a save from before this was kept)
    float maxDepth = 0.0f;
};

struct FishingSaved {
    std::vector<FishBodySaved> bodies;
    std::vector<int> labels;     // pairs: how many cells in a row, which body (-1 none)
    std::vector<FishingZone> zones;
    std::vector<PlayerLine> lines;
    uint32_t nextZone = 1;
    uint64_t draws = 0;
    int64_t badAt = -1;          // calendar second of the last bad and rare catch; -1 never
    int64_t rareAt = -1;
    int64_t landed = 0;          // fish the colony has landed in all
};

class COLONY_API FishingSystem {
public:
    FishingSystem(const Map& map, Things& things, const DefDatabase& defs, uint64_t seed);

    // The outdoor temperature now and the tile's mean over the year (degrees). Unset: 20.
    void setClimate(std::function<float()> now, std::function<float()> mean) {
        tempNow_ = std::move(now);
        tempMean_ = std::move(mean);
    }

    const FishingNumbers& numbers() const { return numbers_; }
    const std::vector<FishSpecies>& species() const { return species_; }

    // ---- The waters
    // Finds the waters and fills them, unless that is done. After the map is made.
    void fill();
    // The waters again after the ground changed; fish stay with the water they were in.
    void survey();
    const std::vector<WaterBody>& bodies() const { return bodies_; }
    int bodyAt(CellPos cell) const;  // index into bodies(), -1 none
    // How full of fish the water at a cell is, 0 to 1. For fish-eating animals to choose where to feed.
    float densityAt(CellPos cell) const;
    // Something eats up to `wanted` fish out of the water at a cell. How many there were for it.
    int take(CellPos cell, int wanted);
    // How well a kind can be caught here and now: its number, the season, the hour, the depth at this spot.
    double bite(const WaterBody& body, size_t kind, float depth, int64_t second, FishGear gear) const;
    // Fish of a batch at yield 1.
    double batchFish(const WaterBody& body) const;
    // Shoals about at a moment: a pure function of the seed and the time.
    std::vector<FishShoal> shoals(int64_t second) const;
    double shoalFactor(float x, float y, int64_t second) const;

    // Lands one fish (or what else comes up) out of the water at a cell. `batch`: how much of a RimWorld batch it was, for the
    // odds of the bad and the rare.
    FishHaul land(CellPos water, FishGear gear, double batch, int64_t second);
    // Work (seconds at speed 1) until the next fish at this spot for a fisher with this yield; 0 when there are none to catch.
    double secondsPerFish(CellPos water, double yield, int64_t second) const;
    double yieldFor(int level, double manipulation) const;
    double speedFor(int level, double manipulation) const;

    // ---- Fishing grounds
    const std::vector<FishingZone>& zones() const { return zones_; }
    const FishingZone* zone(uint32_t id) const;
    uint32_t addZone(const CellRect& rect, std::string& error);  // 0 with the reason if there is no water to fish
    bool removeZone(uint32_t id);
    bool setZone(uint32_t id, bool on, double keep);
    // The smallest share of its most the water at a cell is to keep.
    double keepAt(CellPos cell) const;
    // Whether the ground is worth going to now: on, and with fish to spare.
    bool wants(const FishingZone& zone) const;
    // Where to stand to fish it from a bank or a jetty, in row order; the float's cell for each. Kept until buildings change.
    struct Spot {
        CellPos stand;
        CellPos water;
    };
    const std::vector<Spot>& spots(const FishingZone& zone) const;
    // The float's cell for somebody standing at a cell; false if there is no water to fish from there.
    bool floatFrom(CellPos stand, CellPos& water) const;

    // ---- Traps and set nets
    const TrapSpec& trapSpec(DefId def) const;
    std::string whyNotTrap(DefId def, const CellRect& rect) const;  // empty when it can stand there
    std::vector<std::pair<DefId, int>> emptyTrap(Entity trap);

    // ---- The player's own line
    bool cast(Entity pawn, float x, float y, int64_t step, std::string& error);
    // Pulls. A fish in time; nothing too early or too late (and the line is in again).
    bool strike(Entity pawn, int level, int64_t step, int64_t second, FishHaul& haul, std::string& error);
    void reel(Entity pawn);
    const PlayerLine* line(Entity pawn) const;
    const std::vector<PlayerLine>& lines() const { return lines_; }
    void stepLines(int64_t step);  // every step: a bite missed, a pawn gone

    // ---- Time
    void step(int64_t second);  // one calendar second

    int64_t landed() const { return landed_; }

    FishingSaved saved() const;
    bool restore(const FishingSaved& saved, std::string& error);
    void hashState(StateHasher& h) const;
    void hashThing(Entity e, StateHasher& h) const;

private:
    double unit();  // the next random number, 0 to 1
    void label(std::vector<WaterBody>& bodies, std::vector<int16_t>& labels) const;
    void stockUp(WaterBody& body) const;
    void grow(int64_t second);
    void stepTraps(int64_t second);
    float depthAt(CellPos c) const;

    const Map& map_;
    Things& things_;
    const DefDatabase& defs_;
    uint64_t seed_;
    std::function<float()> tempNow_;
    std::function<float()> tempMean_;
    FishingNumbers numbers_;
    std::vector<FishSpecies> species_;
    std::vector<TrapSpec> traps_;  // per def id
    std::vector<std::pair<DefId, std::pair<int, int>>> rare_;

    std::vector<WaterBody> bodies_;
    std::vector<int16_t> labels_;
    bool filled_ = false;
    std::vector<FishingZone> zones_;
    std::vector<PlayerLine> lines_;
    uint32_t nextZone_ = 1;
    uint64_t draws_ = 0;
    int64_t badAt_ = -1;
    int64_t rareAt_ = -1;
    int64_t landed_ = 0;

    mutable std::map<uint32_t, std::vector<Spot>> spots_;
    mutable uint64_t spotsAt_ = ~0ULL;
};

}  // namespace colony
