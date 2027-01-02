#pragma once

#include "ColonySim/Api.h"
#include "ColonySim/Defs.h"
#include "ColonySim/Entity.h"
#include "ColonySim/Events.h"
#include "ColonySim/Grid.h"
#include "RiverKit/RiverKit.h"

#include <array>
#include <cstdint>
#include <functional>
#include <map>
#include <memory>
#include <string>
#include <vector>

namespace colony {

class Map;
class StateHasher;
class Things;

// Flowing water (sneed 2026-12-14, docs/design/flood.md): water that moves. Rivers and lakes stay the map's fixed water
// (Map::waterSurface, one water table); this layer is every other litre: a burst tank or pool, a river let in through a
// dug bank, water poured down a stairwell. Each 1 m cell of each storey holds a depth of water that flows to its four
// neighbours by the difference of their water surfaces (the "virtual pipes" shallow-water model games use: a flux per
// edge, sped up by gravity, never taking more than the cell holds). It runs in real time, one real thirtieth of a second
// a step, so a wall of water moves the way it does in life (a metre-deep surge at about 3 m/s).
//
// - Rivers and lakes are sources and sinks: a cell of Water or ShallowWater keeps its surface whatever flows in or out,
//   so a bank dug below the water table lets the river in until the land fills to its level.
// - Walls, rock and solid buildings stop water; a closed door seeps (`doorSeep` of an open edge); a building with
//   `water.barrierM` (sandbags) holds water that high and lets the rest over the top; an open door lets it through.
// - A building with `water.holdsM` (a tank, a cistern, a pool) holds water inside its footprint: it comes full when
//   built and its sides hold the water while it stands. Destroyed or taken down, its water goes where the ground leads.
// - Water on an upper floor runs off the floor's edge and through holes to the storey below. Off the map's edge it is
//   gone. Ground of soil or sand soaks it up (`soak...`, millimetres a game hour), and open water dries slowly.
// - A powered pump (`water.pumpLitres`) takes that many litres a step from its cell and the eight round it.
// - Light, burnable things float (`floatMinDepth` deep or more) and drift with the current; carried into the deep water
//   of a river or off the map they are lost.
//
// Only the 16 m chunks with moving water cost anything: a chunk where nothing changed for `quietSteps` sleeps (its
// water stays, still) until something near it changes. Storeys are generic (any level the map has), so levels under
// the ground plug in by giving the map those levels: water falls to the level below wherever a level has no floor.

struct COLONY_API FloodNumbers {
    float gravity = 9.81f;          // m/s^2
    float stepSeconds = 1.0f / 30.0f;  // real seconds a step: 30 steps to the real second at 1x (as water.md's flow)
    float friction = 0.03f;         // share of an edge's flux lost each step (ours: settles a sloshing room in a few seconds)
    float doorSeep = 0.02f;         // a closed door passes this share of an open edge (ours: the gaps round a door)
    float minDepthM = 0.001f;       // thinner than this soaks in at once
    float wetDepthM = 0.01f;        // water this deep counts (drawn, waded, floats things)
    float quietDeltaM = 0.0003f;    // a chunk whose cells all changed less than this in a step is quiet
    int quietSteps = 60;            // and sleeps after this many quiet steps (2 real seconds)
    float soakSoilMmPerHour = 10.0f;   // loam soaks about 10 mm an hour (ours, real infiltration rates)
    float soakSandMmPerHour = 30.0f;   // sand about 30
    float soakGravelMmPerHour = 3.0f;  // rough stone and packed ground
    float evaporateMmPerDay = 5.0f;    // open water under the sky
    int soakEvery = 60;             // soaking and drying are applied once per this many steps
    float floatMinDepthM = 0.15f;   // a thing floats in water this deep
    float driftMinSpeed = 0.15f;    // and drifts in a current this fast (m/s)
    float fallSplashM = 0.05f;      // falling water this deep makes a splash event worth drawing

    static FloodNumbers read(const DefDatabase& defs);
};

// A cell's water as saved: depth and the four outflows (m^3 per real second toward +x, -x, +y, -y).
struct FloodRecord {
    CellPos cell;
    float depth = 0.0f;
    std::array<float, 4> flux{};
};

struct FloodChunkRecord {
    int key = 0;
    bool awake = false;
    int quiet = 0;
};

// A place water keeps coming from (sneed 2026-12-14: flash floods, burst pipes): `litresPerStep` into `cell` for `steps`
// more steps (-1: until stopped). Incidents and buildings add these; the flood keeps them and saves them.
struct FloodSource {
    int id = 0;
    CellPos cell;
    float litresPerStep = 0.0f;
    int64_t steps = -1;
};

struct FloodSaved {
    std::vector<FloodSource> sources;
    int nextSource = 1;
    std::vector<FloodChunkRecord> chunks;  // every chunk, in key order
    std::vector<FloodRecord> cells;        // every cell with water or a flux
    std::vector<CellPos> woken;            // cells changed since the last step (they wake the water near them)
    double lostM3 = 0.0;          // water gone off the map, soaked or pumped (for the tests and the doc's checks)
    uint64_t floatsLost = 0;
};

// The river model (docs/design/flood.md, River currents; RiverKit): the rivers' and lakes' fixed water over the box round
// every cell the map generator gave a current, with the current routed round whatever stands in it and the standing
// waves and churn that come of it. Derived from the map alone (not saved, not hashed): remade whenever a cell of the
// river changes, so a loaded game has the same one.
struct RiverModel {
    int x0 = 0;  // the box's corner cell on the map; field cell (i, j) is map cell (x0 + i, y0 + j)
    int y0 = 0;
    riverkit::Field field;      // depth, solid, the current (m per real second at 1x, to the centimetre)
    riverkit::Relief relief;    // standing waves (m above still water) and churn (0..1), for drawing
    uint64_t version = 0;       // goes up each time it is remade
    bool contains(CellPos c) const {
        return c.level == 0 && c.x >= x0 && c.y >= y0 && c.x < x0 + field.nx && c.y < y0 + field.ny;
    }
    size_t index(CellPos c) const { return field.at(c.x - x0, c.y - y0); }
};

// One chunk of water, as Unreal reads it to draw.
struct FloodChunkView {
    int level = 0;
    int chunkX = 0;  // in chunks (kChunk cells)
    int chunkY = 0;
    uint64_t version = 0;  // goes up when its water changed enough to draw again (1 cm, or wet/dry)
    bool awake = false;
};

class COLONY_API Flood {
public:
    static constexpr int kChunk = 16;
    static constexpr int kCells = kChunk * kChunk;

    Flood(Map& map, Things& things, const DefDatabase& defs);
    ~Flood();
    Flood(const Flood&) = delete;
    Flood& operator=(const Flood&) = delete;

    const FloodNumbers& numbers() const { return numbers_; }
    // Whether a building has power (pumps need it). Unset: pumps never run.
    void setPowered(std::function<bool(Entity)> powered) { powered_ = std::move(powered); }
    // Whether a cell has a roof over it (water under one doesn't dry). Unset: never roofed.
    void setRoofed(std::function<bool(CellPos)> roofed) { roofed_ = std::move(roofed); }

    // One step, `now` the step count: buildings that hold water and were built this step (ThingSpawned in `events` from
    // `from` on) fill, pumps pump, the water flows, falls, soaks and floats things.
    void step(int64_t now, const std::vector<Event>& events, size_t from = 0);

    // Pours `litres` into a cell (spread over the cells round it if it is a wall). False off the map or into rock.
    bool pour(CellPos cell, float litres);
    // A water source (FloodSource): returns its id, 0 if the cell is off the map. stopSource ends one early.
    int addSource(CellPos cell, float litresPerStep, int64_t steps = -1);
    bool stopSource(int id);
    const std::vector<FloodSource>& sources() const { return sources_; }
    // Fills a building's footprint to its `water.fillM` now (a tank or pool just built). False if it holds no water.
    bool fill(Entity building);

    // Takes up to `metres` of depth out of a cell (all of it by default) and gives back how much came out: a dug pool drained
    // or filled in (Pools.h).
    float take(CellPos cell, float metres = 1000.0f);

    // How high water stands in a cell (metres above sea level), a river's and a lake's own too; NaN where it is dry.
    float waterAt(CellPos cell) const;
    // Moves water from one cell to another at once (m^3; a dimensional door): no more than there is, but a river has no end. How much went.
    float pass(CellPos from, CellPos to, float m3);

    // The map tells the flood when a cell's ground, terrain, building or door changed (Map::setFlood).
    void noteCell(CellPos cell);
    // The map generator's river currents changed (Map::setFlow): the river model is made again.
    void noteRiver() { riverDirty_ = true; }

    // The river's current at a ground cell inside the river model (m per real second at 1x): its own current routed
    // round piers, walls and sandbags standing in it, 0 in a blocked cell. False outside the model (Map::flowAt then
    // gives the generator's current). Remakes the model first if the river changed.
    bool riverCurrent(CellPos cell, float& vx, float& vy) const;
    // The river model, remade first if the river changed; null on a map with no river current.
    const RiverModel* river() const;
    // Whether a thing of this def floats (water.floats, or light and burnable).
    bool floats(DefId def) const { return info(def).floats; }

    // Questions. Depth of moving water in a cell (metres; 0 for a river's or lake's own water, whose depth the map
    // knows), its surface height (NaN when dry) and its current (m per real second).
    float depth(CellPos cell) const;
    float surface(CellPos cell) const;
    void velocity(CellPos cell, float& vx, float& vy) const;
    // Water this deep in the cell would be drawn and waded (wetDepthM or more).
    bool wet(CellPos cell) const { return depth(cell) >= numbers_.wetDepthM; }
    // Whether water in this cell is inside a closed container (a tank): it is not drawn.
    bool hidden(CellPos cell) const;
    // Whether water standing in `from` could stand in `to` too (open ground or floor, inside the same tank or pool or
    // outside both): Unreal runs a flood's surface on past its last wet cell only into such cells.
    bool openTo(CellPos from, CellPos to) const;
    // The water held by a building that holds water (m^3), and how much it can hold.
    float heldBy(Entity building) const;
    float capacityOf(Entity building) const;

    // Every chunk that has water, in key order (Unreal remakes a chunk's surface when its version changes).
    std::vector<FloodChunkView> chunks() const;
    size_t awakeChunks() const;
    size_t wetCells() const;
    double totalM3() const;      // all the moving water on the map
    double lostM3() const { return lostM3_; }
    uint64_t floatsLost() const { return floatsLost_; }
    // Goes up whenever any chunk's drawn water changes.
    uint64_t changes() const { return changes_; }
    // Cells where water fell from a storey above or over a ledge this step, with how much (m^3 a real second): Unreal
    // puts splashes there.
    struct Fall {
        CellPos cell;
        float rate = 0.0f;
    };
    const std::vector<Fall>& falls() const { return falls_; }

    FloodSaved saved() const;
    bool restore(const FloodSaved& saved, std::string& error);
    void hashState(StateHasher& h) const;

    struct Chunk;
    struct DefInfo {
        float holdsM = 0.0f;
        float fillM = 0.0f;
        bool open = false;
        float barrierM = 0.0f;
        float pumpLitres = 0.0f;
        bool floats = false;
    };

private:
    int keyOf(int level, int chunkX, int chunkY) const;
    Chunk* find(CellPos c);
    const Chunk* find(CellPos c) const;
    Chunk& make(CellPos c);
    Chunk& makeKey(int key);
    void refresh(Chunk& chunk);
    void wakeAround(Chunk& chunk);
    void applyWoken();
    void fillBuilt(const std::vector<Event>& events, size_t from);
    void runSources();
    void findPumps();
    void pump();
    void flow();
    void soak();
    void drift(int64_t now);
    struct CellInfo {
        uint8_t kind = 0;  // CellKind in Flood.cpp
        float floor = 0.0f;
        float reservoir = 0.0f;
        float seep = 1.0f;
        Entity holder = kNoEntity;
        bool lined = false;   // a dug pool's tiles: nothing soaks into them
        bool spills = false;  // a reservoir fed by the water table; water put down by hand above it only takes water
    };
    CellInfo cellInfo(CellPos c) const;
    CellInfo infoAt(CellPos c) const;  // from the chunk's cache when it has one
    float levelAt(CellPos c, const CellInfo& ci) const;
    const DefInfo& info(DefId def) const;
    DefId defOf(Entity thing) const;

    Map& map_;
    Things& things_;
    const DefDatabase& defs_;
    FloodNumbers numbers_;
    std::vector<DefInfo> defInfo_;  // by Things DefId value
    std::function<bool(Entity)> powered_;
    std::function<bool(CellPos)> roofed_;
    void solveRiver() const;
    bool riverCell(CellPos c, float& depth) const;  // what the river model reads of a cell: how deep it is (0: no river), and whether it is blocked
    mutable std::unique_ptr<RiverModel> river_;
    mutable bool riverDirty_ = true;
    mutable std::vector<CellPos> riverNoted_;  // river cells something happened at: the model is remade only if one reads differently now
    mutable uint64_t riverVersion_ = 0;
    std::map<int, std::unique_ptr<Chunk>> chunks_;  // by key: level, then row, then column of chunks
    std::vector<CellPos> woken_;
    std::vector<Entity> pumps_;
    uint64_t pumpsAt_ = ~0ULL;  // the map's building changes when pumps_ was made
    std::vector<Fall> falls_;
    std::vector<FloodSource> sources_;
    int nextSource_ = 1;
    double lostM3_ = 0.0;
    uint64_t floatsLost_ = 0;
    uint64_t changes_ = 0;
    int chunksX_ = 0;
    int chunksY_ = 0;
};

}  // namespace colony
