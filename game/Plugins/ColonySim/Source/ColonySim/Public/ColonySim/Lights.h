#pragma once

#include "ColonySim/Api.h"
#include "ColonySim/Clock.h"
#include "ColonySim/Defs.h"
#include "ColonySim/Entity.h"
#include "ColonySim/Grid.h"
#include "ColonySim/Windows.h"

#include <cstdint>
#include <functional>
#include <utility>
#include <vector>

namespace colony {

class DefDatabase;
class Map;
class Rooms;
class Things;
class Weather;

// Light and darkness. See docs/design/light.md.
//
// Every cell has a light level from 0 (pitch dark) to 1 (full light): the larger of the sun's and the
// lamps'. The sun lights every cell with no roof (thin or thick) by the time of day (`LightRules`
// `skyGlowByHour`). A building with `glower` (`radius` in metres, optional `glow` 0 to 1, default 1) lights the cells
// round it, falling off in a straight line to 0 at the radius and stopped by tall things (walls, rock)
// in the way. A window in a wall lets the sky's light into the roofed room behind it (windows.md). The lamp layer is rebuilt when a building or a roof changes; it is derived, not saved
// and not in the state hash. Dark cells slow work and walking (`workSpeedByGlow`, `moveSpeedByGlow`).
struct COLONY_API LightNumbers {
    // Pairs (x, factor) of a curve, x ascending; the factor is held flat outside the ends.
    using Curve = std::vector<std::pair<float, float>>;

    Curve skyGlowByHour;      // hour of day (0 to 24) -> sun glow
    Curve workSpeedByGlow;    // cell glow -> work speed factor
    Curve moveSpeedByGlow;    // cell glow -> walking speed factor
    float blockingHeightDm = 15;  // a thing this tall (decimetres) stops a lamp's light

    static LightNumbers read(const DefDatabase& defs);
    static float eval(const Curve& curve, float x);
};

// A building that gives light, or lamps built into a ceiling (a floor style with `glower`: the roof tiles with a lamp of the
// premade buildings, sneed 2026-12-25): those have no building of their own, so `building` is kNoEntity, `cell` is the cell
// under the ceiling and `spanX` x `spanY` cells round it are lamp (tiles side by side shine as one).
struct COLONY_API LightSource {
    Entity building = kNoEntity;
    DefId def;
    CellPos cell;        // the cell its position is in
    int spanX = 1;
    int spanY = 1;
    float radius = 0.0f;  // metres
    float glow = 1.0f;    // light at the source
};

// Glass that lets the day into a room besides the windows cut in plain walls (docs/design/light.md): a wall or a roof tile
// whose def has `building.daylight` (the share of the sky's light that comes through), with open sky on its other side.
struct COLONY_API Daylight {
    CellPos cell;        // the wall's, or the roof tile's (its level is the floor above the room)
    int8_t dx = 0;       // the way into the room; 0, 0 for a roof tile: straight down
    int8_t dy = 0;
    float share = 0.0f;
    int floorLevel = 0;  // the storey whose floor the light falls on (a hall open to the roof: 0)
};

class COLONY_API Lights {
public:
    Lights(Map& map, Things& things, const Rooms& rooms, const DefDatabase& defs, const GameTime& time);

    const LightNumbers& numbers() const { return numbers_; }

    // Rebuilds the lamp layer if a building or a roof changed since the last call (or after
    // markDirty). Cheap when nothing changed. The sim calls it at the end of every step, after
    // Rooms::update.
    void update();
    // Makes the next update rebuild the lamps: for a light that is switched on or off by something
    // that is not a building change (power, fuel, fire).
    void markDirty() { dirty_ = true; }

    // A building with `glower` shines only while this says it is active (power: a lamp with no power is
    // dark). Unset: every light shines. Call markDirty when an answer changes.
    void setActive(std::function<bool(Entity)> active) { active_ = std::move(active); }

    // Cloud, rain and fog dim the sun by the weather's `skyGlow` (docs/design/weather.md); null: they don't.
    void setWeather(const Weather* weather) { weather_ = weather; }
    // A glow the open sky never falls below, now (T2's aurora lights the night); null: none. Only the light on open
    // ground: the sun's own glow (skyGlow, solar power) is unchanged.
    void setSkyFloor(std::function<float()> floor) { skyFloor_ = std::move(floor); }
    // A roofed cell that daylight still reaches (a glass house's glass roof, docs/design/glass-houses.md): the share of
    // the sky's light, by ground cell index; 0 for none. Not saved.
    void setSkyThrough(std::function<float(size_t)> through) { skyThrough_ = std::move(through); }

    // A place whose lamps are part of itself, not things (the imperial ship's deck, ShipDeck.h): no roofed cell is darker than this.
    void setHouseGlow(float glow) { houseGlow_ = glow; }

    // The sun's glow now, from the time of day and the weather. 0 at night, 1 on a clear day.
    float skyGlow() const;
    // The sun's glow on a clear day at an hour of the day (0 to 24, fractions count), with no weather.
    float clearSkyGlowAtHour(float hour) const;
    // Light at a cell, 0 to 1; 0 outside the map. The cell's roof decides whether the sun reaches it.
    float lightAt(CellPos c) const;
    // Only the lamps' share, and whether the sun reaches the cell.
    float lampLightAt(CellPos c) const;
    // The share of the sky's light a roofed cell gets through windows (docs/design/windows.md), 0 to 1: the
    // light there is this times the sky's glow now. 0 under open sky and for cells no window reaches.
    float windowShareAt(CellPos c) const;
    bool underOpenSky(CellPos c) const;

    // Work speed and walking speed factors in a cell's light.
    float workSpeedAt(CellPos c) const;
    float moveSpeedAt(CellPos c) const;

    // Every building that gives light, in entity order, as of the last update.
    const std::vector<LightSource>& sources() const { return sources_; }
    // Every piece of glass that lets the day in, by cell, as of the last update.
    const std::vector<Daylight>& daylight() const { return daylight_; }
    uint64_t rebuilds() const { return rebuilds_; }

private:
    void rebuild();
    bool blocked(int x0, int y0, int x1, int y1, int level) const;
    void lightThroughWindows();
    void addLamp(const LightSource& s);
    void findCeilingLamps();
    void findDaylight();
    int openDownTo(CellPos c) const;
    void lightThroughGlass();

    Map& map_;
    Things& things_;
    const Rooms& rooms_;
    const GameTime& time_;
    std::function<float()> skyFloor_;
    std::function<float(size_t)> skyThrough_;
    const Weather* weather_ = nullptr;
    float houseGlow_ = 0.0f;
    LightNumbers numbers_;
    std::function<bool(Entity)> active_;
    std::vector<uint8_t> lightDef_;  // per def id: 1 if it has glower
    std::vector<float> glassDef_;    // per def id: its `building.daylight`
    std::vector<Daylight> daylight_;
    std::vector<float> lamp_;        // per cell (Map::surfaceIndex)
    std::vector<int> touched_;       // cells lamp_ is non-zero in, to clear
    WindowNumbers windowNumbers_;
    std::vector<float> window_;        // per cell: share of the sky let in by windows
    std::vector<int> windowTouched_;   // cells window_ is non-zero in, to clear
    std::vector<LightSource> sources_;
    bool built_ = false;
    bool dirty_ = false;
    uint64_t buildingChanges_ = 0;
    uint64_t roofChanges_ = 0;
    uint64_t regionChanges_ = 0;
    uint64_t rebuilds_ = 0;
};

}  // namespace colony
