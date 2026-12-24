#pragma once

#include "ColonySim/Api.h"
#include "ColonySim/Defs.h"
#include "ColonySim/Entity.h"
#include "ColonySim/Events.h"
#include "ColonySim/Grid.h"

#include <cstdint>
#include <functional>
#include <map>
#include <string>
#include <vector>

namespace colony {

class HealthSystem;
class Map;
class StateHasher;
class Things;

// Gas (docs/design/gas.md): RimWorld 1.4's per-cell gas layer for smoke and tox gas. A blast whose projectile def has
// `explosion.gas` ("Smoke" or "ToxGas") fills every open cell in its radius to full density; a toxbomb, a tox grenade or a
// smoke shell. Tox gas spreads (each cell averages with a thinner open neighbour every `diffuseEvery` steps while it is
// over `diffuseMin`); smoke does not. Both thin out (`toxFade` / `smokeFade` density every `fadeEvery` steps, slower under
// a roof). Walls, rock and closed doors stop it.
//
// A pawn standing in tox gas (not a machine, not behind a gas mask) has the ToxGasExposure hediff at the gas's density
// (pain, sight and breathing worse) and takes toxic buildup (ToxicBuildup) as it breathes it, cut by its toxic
// environment resistance (a gas mask: 80%). Animals take the buildup but not the irritation. Machines are immune.
//
// Only cells with gas cost anything. Ground level only (like fire). Unreal does not include this header: it draws the
// snapshot's gas cells (Snapshot::gas).

struct GasCell {
    uint8_t smoke = 0;  // density, 255 = 100%
    uint8_t tox = 0;
};

enum class GasKind : uint8_t { Smoke, Tox };

// The numbers (GasRules in data/defs/Rules/GasRules.json marks each as RimWorld's or ours). One step = one RimWorld tick,
// as combat counts its warm-ups and cooldowns.
struct COLONY_API GasNumbers {
    int diffuseEvery = 32;        // a cell spreads once per this many ticks (RimWorld: 1/32 of the map each tick)
    int diffuseMin = 17;          // and only while it is denser than this (6.66%)
    int fadeEvery = 64;           // a cell thins once per this many ticks (RimWorld: 1/64 of the map each tick)
    int toxFade = 3;              // density lost each time (1.18%)
    int smokeFade = 4;            // (1.57%)
    float roofedFadeFactor = 0.5f;  // under a roof gas thins this much as fast (ours: the wiki gives no figure)
    int effectEvery = 60;         // pawns in gas are checked once a RimWorld second
    float buildupPerTick = 0.00037f;  // toxic buildup per tick at 100% tox gas (100% in about 45 RimWorld seconds)
    float animalIrritation = 0.0f;    // animals feel none of the irritation (the wiki)
    float exposureFadePerCheck = 0.25f;  // exposure severity lost per check out of the gas (ours)
    int overflowReach = 40;       // a blast's gas that finds no room in its radius is pushed this many cells out at most

    static GasNumbers read(const DefDatabase& defs);
};

struct GasRecord {
    int cell = 0;
    GasCell gas;
};

// What the sim saves (the section "gas", docs/design/saves.md).
struct GasSaved {
    std::vector<GasRecord> cells;
    uint64_t releases = 0;
};

class COLONY_API Gas {
public:
    Gas(Map& map, Things& things, HealthSystem& health, const DefDatabase& defs, uint64_t seed);
    Gas(const Gas&) = delete;
    Gas& operator=(const Gas&) = delete;

    const GasNumbers& numbers() const { return numbers_; }
    // Set by the sim: whether a cell has a roof over it (gas thins slower there).
    void setRoofed(std::function<bool(CellPos)> roofed) { roofed_ = std::move(roofed); }

    // One step, `now` the step count. Explosions in `events` from `from` on whose projectile def has `explosion.gas`
    // release their gas; then the gas spreads, thins and hurts who breathes it.
    void step(int64_t now, const std::vector<Event>& events, size_t from = 0);

    // Fills every open cell within `radius` metres of a point (and reachable from it without crossing a wall) with
    // `density` of the gas; what doesn't fit (cells already full) is pushed out to the nearest open cells, up to
    // `overflowReach` away. Returns the cells that got gas.
    int release(GasKind kind, float x, float y, float radius, int density = 255);

    // Takes `amount` of every gas out of these cells (an oxygen pump).
    void clear(const std::vector<CellPos>& cells, int amount);

    // Questions.
    uint8_t density(CellPos cell, GasKind kind) const;
    bool blocks(CellPos cell) const;
    size_t count() const { return cells_.size(); }
    // Whether any cell holds smoke (sight checks skip the smoke walk without it).
    bool hasSmoke() const;
    // Every cell with gas by index, in cell order.
    const std::map<int, GasCell>& all() const { return cells_; }
    // Goes up whenever any density changes.
    uint64_t changes() const { return changes_; }
    uint64_t releases() const { return releases_; }
    // A pawn's toxic environment resistance, 0 to 1: its worn gear's `equippedStatOffsets.toxicEnvironmentResistance`.
    float toxicResistance(Entity pawn) const;

    GasSaved saved() const;
    bool restore(const GasSaved& saved, std::string& error);
    void hashState(StateHasher& h) const;

private:
    void diffuse(int64_t now);
    void fade(int64_t now);
    void affectPawns();
    uint8_t& field(GasCell& c, GasKind kind) const { return kind == GasKind::Tox ? c.tox : c.smoke; }
    uint64_t rngSeed(int64_t now, int index, uint64_t what) const;

    Map& map_;
    Things& things_;
    HealthSystem& health_;
    const DefDatabase& defs_;
    uint64_t seed_;
    GasNumbers numbers_;
    DefId exposure_;
    DefId buildup_;
    std::function<bool(CellPos)> roofed_;
    std::map<int, GasCell> cells_;
    uint64_t changes_ = 0;
    uint64_t releases_ = 0;
    mutable uint64_t smokeCheckedAt_ = ~0ULL;
    mutable bool smokeAny_ = false;
};

}  // namespace colony
