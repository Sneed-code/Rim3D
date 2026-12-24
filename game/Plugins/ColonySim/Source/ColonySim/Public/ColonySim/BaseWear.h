#pragma once

#include "ColonySim/Api.h"
#include "ColonySim/Defs.h"
#include "ColonySim/Entity.h"
#include "ColonySim/Grid.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <map>
#include <string>
#include <vector>

namespace colony {

class Fire;
class Floors;
class FuelSystem;
class Map;
class StateHasher;
class Things;

// How a base ages (docs/design/base-wear.md): rain streaks and rust, moss and damp, scuffs where people pass and work,
// soot near flames, floors and paths worn by feet. Looks only: nothing in the game reads it back. It is sim state all the
// same (seeded, saved, hashed), because it has to be there after a load and follows what the sim knows: roofs, rain,
// shade, stuff, damage, doors, jobs, fires.
//
// Every number is 0 (new) to 1. Growth is towards 1 and slower the closer it gets, so it never jumps and never ends.

// The marks on the piece of a building that stands in one cell.
struct WearMarks {
    uint32_t thing = 0;  // the building's entity id: another one in the cell starts new
    float stain = 0.0f;  // weather: streaks under roof edges, mud splashed up, rust on metal
    float moss = 0.0f;
    float touch = 0.0f;  // hands, boots and tools
    float soot = 0.0f;
};

// What feet and fires leave on the ground, or the floor, of one cell.
struct GroundWear {
    float tread = 0.0f;
    float soot = 0.0f;
};

enum class WearStuff : uint8_t { Wood, Stone, Metal, Other };
inline constexpr int kWearStuffCount = 4;

// The numbers from the BaseWearRules def (these values when it is missing). Rates marked "a day" are shares of what is
// left to go, so 0.034 a day is 40% after a season of 15 days and 87% after a year of 60.
struct COLONY_API BaseWearNumbers {
    float stainPerDay = 0.012f;          // dust and sun on a face under the open sky, dry days too
    float stainPerRainDay = 0.18f;       // a day of thunderstorm rain (rainRate 1)
    float damagedStainFactor = 1.0f;     // a building at no hit points stains this much faster again
    float wetMemoryDays = 4.0f;          // how long the damp of a wet spell lingers
    float dampPerWetShare = 4.0f;        // share of the time it rained x this = how damp the shade is, at most 1
    float mossPerDay = 0.022f;
    float mossDiesPerDay = 0.004f;
    float mossMinC = 5.0f;               // no growth under this, full growth from mossFullC
    float mossFullC = 20.0f;
    std::array<float, kWearStuffCount> stainStuff{1.0f, 0.75f, 1.1f, 0.7f};  // Wood, Stone, Metal, Other
    std::array<float, kWearStuffCount> mossStuff{0.85f, 1.0f, 0.15f, 0.4f};
    float openShade = 0.3f;              // shade in the open (0 blazing sun, 1 never dries)
    float sunSideShade = 0.4f;           // more where something stands on the sunny (south) side
    float besideShade = 0.12f;           // more for each of the east and west sides that is blocked
    float treeShade = 0.2f;              // more with a tree within 2 cells
    float waterShade = 0.3f;             // more with water, marsh or mud within 3 cells
    float shadeVary = 0.12f;             // and up to this either way by cell, so no two walls match
    float floorTread = 0.00015f;          // one step on a laid floor
    float groundTread = 0.03f;           // one step on soft ground (adds, up to 1), grown back over groundRegrowDays
    float groundRegrowDays = 6.0f;
    float doorTouch = 0.0003f;           // one pass through a door, on the door
    float jambTouch = 0.0002f;           // and on what stands beside it
    float passTouch = 0.00005f;           // one pass by a wall or a piece of furniture
    float workTouch = 0.00006f;          // a game minute of work at a bench, on the bench and the floor before it
    float fireSoot = 0.02f;              // a game minute beside a fire of size 1; the floor under it twice that
    float flameSootPerHour = 0.008f;     // beside a lit torch, campfire, stove...: towards the def's cap (`soot`)
    float sootWashPerRainDay = 0.5f;     // rain on a face under the open sky
    float cleanTouch = 0.9f;             // what a cleaner's pass leaves of scuffs and soot on what stands beside
    float cleanSoot = 0.6f;
    float mendFactor = 2.5f;             // repairing a share h of the hit points takes h x this share of the marks off
    float mendedKeeps = 0.4f;            // and what is left of them once it is whole again
    float ruinStain = 0.75f;             // ruins and wreckage are old already, more or less this much
    float ruinMoss = 0.7f;
    static BaseWearNumbers read(const DefDatabase& defs);
};

// Everything saved (docs/design/saves.md, section "baseWear").
struct BaseWearState {
    struct Piece {
        int32_t key = 0;
        WearMarks marks;
    };
    struct Ground {
        int32_t key = 0;
        GroundWear wear;
    };
    struct RoofAge {
        int32_t key = 0;
        float age = 0.0f;
    };
    struct Walker {
        uint32_t pawn = 0;
        int32_t key = -1;
    };
    std::vector<Piece> pieces;
    std::vector<Ground> ground;
    std::vector<RoofAge> roofs;
    std::vector<Walker> walkers;
    float wetSpell = 0.0f;
};

class COLONY_API BaseWear {
public:
    BaseWear(const Map& map, Things& things, const Floors& floors, const DefDatabase& defs, uint64_t seed);

    const BaseWearNumbers& numbers() const { return numbers_; }
    // Where the flames are; without them nothing gets sooty.
    void setFlames(const Fire* fire, const FuelSystem* fuel) {
        fire_ = fire;
        fuel_ = fuel;
    }

    // One game second, `now` the game second it ends with: feet every second, work and fires every minute, weather and
    // growth every hour.
    void step(int64_t now, float rainRate, float outdoorC);
    // The hour's part of step on its own (tests, simrun's previews).
    void hour(float rainRate, float outdoorC);

    // A colonist cleaned the cell's floor: its soot goes, and some of the scuffs on what stands beside it.
    void cleaned(CellPos c);
    // A colonist put `hp` of `maxHp` hit points back on a building; `whole` when that was the last of it.
    void mended(Entity building, int hp, int maxHp, bool whole);

    // Someone stepped into a cell: treads its floor or ground, brushes past what stands beside it. `step` calls it for
    // every pawn that did (tests and previews call it themselves).
    void passed(CellPos c);

    // ---- Looking up
    // The marks on what stands in a cell; null for nothing there, or something so new that nothing has marked it yet.
    const WearMarks* marksAt(CellPos c) const;
    GroundWear groundAt(CellPos c) const;
    float roofAgeAt(CellPos c) const;
    // How damp the open air in a cell is, 0 to 1: shade x how much it rained lately; 0 under a roof.
    float dampAt(CellPos c) const;
    float shadeAt(CellPos c) const;
    float wetSpell() const { return wetSpell_; }
    // Bare ground feet wear a path into (soil, sand, mud, marsh with nothing laid or built on it).
    bool softGround(CellPos c) const;
    size_t pieceCount() const { return pieces_.size(); }
    size_t groundCount() const { return ground_.size(); }
    // Goes up when the marks changed enough to draw again: every hour, and on cleaning and mending.
    uint64_t changes() const { return changes_; }
    WearStuff stuffOf(Entity building) const;

    // ---- For drawing
    // One texel a cell of a level, B, G, R, A, `width` x `height` cells row by row (Unreal's PF_B8G8R8A8):
    //   pieces: R stain, G moss, B touch, A soot. Cells beside a piece with none of their own take the average of it, so
    //           the marks run on to the end of a wall when the texture is blended;
    //   ground: R tread of a laid or upper floor, G damp of a cell in the open beside something built, B soot, A roof age (over the eaves too).
    // False (nothing written) on a level with nothing marked, for an upper level.
    bool writeTexels(int level, std::vector<uint8_t>& pieces, std::vector<uint8_t>& ground) const;
    // What each cell of a level is made of, for the surface detail new builds have from the start: a byte a cell, the kind of
    // the building there (0 none, 1 wood, 2 stone, 3 metal, 4 anything else) plus 8 times the kind of its floor. False
    // (nothing written) on an upper level with nothing on it.
    bool writeKinds(int level, std::vector<uint8_t>& out) const;
    // The worn paths of the bare ground, one number a cell of the ground level.
    void writePaths(std::vector<float>& out) const;

    void hashState(StateHasher& h) const;
    BaseWearState state() const;
    // Loading a save; false, with `error`, on a cell that is off the map.
    bool restore(const BaseWearState& state, std::string& error);

private:
    int keyOf(CellPos c) const;
    CellPos cellOfKey(int key) const;
    bool open(CellPos c) const;
    void syncPieces();
    void walk();
    void minute();
    WearMarks* piece(CellPos c);
    uint8_t floorKind(CellPos c) const;

    const Map& map_;
    Things& things_;
    const Floors& floors_;
    const DefDatabase& defs_;
    BaseWearNumbers numbers_;
    uint64_t seed_;
    const Fire* fire_ = nullptr;
    const FuelSystem* fuel_ = nullptr;
    std::vector<WearStuff> stuff_;   // by def id: what a stuff is
    std::vector<uint8_t> floorKind_;  // by def id: a floor of no stuff, by the sound of a step on it
    std::vector<float> sootCap_;     // by def id: how sooty a lit one makes what is beside it (BaseWearRules `soot`)
    std::map<int, WearMarks> pieces_;
    std::map<int, GroundWear> ground_;
    std::map<int, float> roofs_;
    std::map<uint32_t, int> walkers_;
    float wetSpell_ = 0.0f;
    uint64_t changes_ = 0;
};

}  // namespace colony
