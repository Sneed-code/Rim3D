#pragma once

#include "ColonySim/Api.h"
#include "ColonySim/Defs.h"
#include "ColonySim/Entity.h"
#include "ColonySim/Grid.h"
#include "ColonySim/LavaField.h"
#include "ColonySim/VolcanoShape.h"

#include <cstdint>
#include <functional>
#include <memory>
#include <vector>

namespace colony {

class CombatSystem;
class Fire;
class Floors;
class Map;
class Plants;
class Rng;
class StateHasher;
class Things;
struct Event;
struct GameTime;

// A volcano that erupts, and lava wherever it comes from (sneed 2026-12-26, docs/design/volcano.md). The mountain is a shape
// (VolcanoShape.h), the lava a liquid (LavaField.h). This is what they do to the world: the warning, the eruption, the bombs it
// throws, what lava burns, what holds it back, and the new ground it leaves behind.

// Quiet; Restless: it rumbles and smokes, the warning; Erupting; Waning: the lake sinks back, the smoke thins out.
enum class VolcanoPhase : uint8_t { Quiet, Restless, Erupting, Waning };
COLONY_API const char* volcanoPhaseName(VolcanoPhase phase);

// How it goes this time. One volcano, whatever map one looks at it from: the colony's own keeps this.
struct VolcanoState {
    VolcanoPhase phase = VolcanoPhase::Quiet;
    int64_t left = 0;        // steps left of the phase
    int64_t erupts = 0;      // steps the eruption is to last
    float power = 1.0f;      // 0.3 a small one, 1 a proper one, 2 a great one: how high it throws, how thick the column is
    float lava = 90.0f;      // cubic metres a second out of the crater
    float bombs = 14.0f;     // thrown a minute
    float ash = 1.0f;        // 0..1: how much of its smoke is ash
    float smoke = 0.0f;      // what is seen of it now, 0..1, eased
    float fire = 0.0f;       // likewise the fountain and the glow
    uint32_t seed = 1;       // this eruption's own
    uint32_t count = 0;      // eruptions so far
};

// A crack in the ground that lava wells out of.
struct LavaVent {
    uint32_t id = 0;
    float x = 0.0f, y = 0.0f;       // its middle
    float dirX = 1.0f, dirY = 0.0f; // the way it runs
    float length = 8.0f;            // metres
    float rate = 6.0f;              // cubic metres a second
    int64_t left = 0;               // steps
    int64_t age = 0;
};

// A piece of the mountain in the air, still glowing.
struct LavaBomb {
    uint32_t id = 0;
    float x = 0.0f, y = 0.0f, z = 0.0f;     // metres, z above sea level
    float vx = 0.0f, vy = 0.0f, vz = 0.0f;  // metres a second
    float size = 0.5f;                      // its radius
};

// The mountain in the middle of a map this big.
COLONY_API VolcanoShape standingVolcano(int mapSize, uint64_t seed);

struct VolcanoRules {
    float restlessHours[2] = {3.0f, 6.0f};  // game hours of warning
    float eruptHours[2] = {5.0f, 9.0f};
    float waneHours = 6.0f;
    float lava = 90.0f;       // cubic metres a second at power 1
    float bombs = 14.0f;      // a minute at power 1
    float small = 0.45f;      // the event's ways: the power
    float great = 2.0f;
    float throwSpeed[2] = {28.0f, 62.0f};
    float bombSize[2] = {0.25f, 1.1f};
    float bombDamage = 40.0f; // of the biggest, bomb damage in the middle
    float bombBlast = 2.4f;   // metres, of the biggest
    int debris[2] = {8, 12};  // pieces that come down round the colony in a great eruption (RimWorld's volcanic debris)
    float debrisEveryHours = 2.0f;
    float flankFrom = 0.8f;   // from this power on a crack opens on the flank too
    float flankShare = 0.35f; // and gives this share of the crater's lava
    float ashDays[2] = {1.0f, 3.0f};
    float winterDays = 7.5f;  // after a great one
    float drain = 0.010f;     // the crater's lake sinks by this share a second when it is over
    LavaNumbers flow;
    // What lava does.
    float touchDamage = 14.0f;     // burns, each half second somebody stands in it
    float burnDamage = 14.0f;      // off a wall or a thing that can burn, each half second
    float stoneDamage = 0.5f;      // off one that can't: it holds the lava back for a while
    float igniteChance = 0.10f;    // of what can burn beside it, each half second
    float fleeRadius = 7.0f;       // metres: people this near to it get away...
    float safeRadius = 16.0f;      // ...to where it is this far
    // A crack that opens in the ground (RimWorld's lava flow).
    float fissureRate = 7.0f;
    float fissureLength = 14.0f;
    float fissureHours[2] = {2.0f, 4.0f};
};

class COLONY_API VolcanoSystem {
public:
    VolcanoSystem(Things& things, Map& map, CombatSystem& combat, Fire& fire, Plants& plants, Floors& floors, const DefDatabase& defs,
                  const GameTime& time);

    void setEventLog(std::vector<Event>* events) { events_ = events; }
    const VolcanoRules& rules() const { return rules_; }

    // The mountain in this map's metres; its middle may lie off the map. None (`on` false): only cracks bring lava here.
    void setShape(const VolcanoShape& shape) { shape_ = shape; }
    const VolcanoShape& shape() const { return shape_; }
    // The crater lies on this map.
    bool here() const;
    // On another map of the same world: the colony's keeps the state. It must outlive this.
    void setOwner(VolcanoSystem* owner) { owner_ = owner; }
    const VolcanoState& state() const { return owner_ != nullptr ? owner_->state_ : state_; }

    // It wakes up: `warn` steps of rumbling, then `last` steps of eruption. A number under 0 is the rules'. False with no volcano,
    // or while it erupts already.
    bool erupt(float power, int64_t warn, int64_t last, uint32_t seed);
    // Its lava, bombs and ash while it is awake; under 0 leaves that as it is.
    bool change(float power, float lava, float bombs, float ash);
    bool end();  // it dies down now
    bool awake() const { return state().phase == VolcanoPhase::Restless || state().phase == VolcanoPhase::Erupting; }

    // Lava wells up out of a crack. Returns its id, 0 if it can't (off the map, too many).
    uint32_t openVent(LavaVent vent);
    bool closeVent(uint32_t id);  // 0: all of them
    const std::vector<LavaVent>& vents() const { return vents_; }
    const std::vector<LavaBomb>& bombs() const { return bombs_; }
    // Pieces thrown so far that come down round (x, y) on this map from the volcano's side of the sky.
    void debris(float x, float y, int count, Rng& rng);
    // The mountain stands on a tile next to the colony's and nobody has been there yet: its lava runs all the same, over the land the
    // horizon draws (`floor`, asked once a square), so it is seen from home and is there when somebody comes. `x0`, `y0`: where that
    // tile's own cell (0, 0) lies on this map; `size`: its cells a side.
    void setFar(int x0, int y0, int size, std::function<LavaField::Floor(int, int)> floor);
    // Whether it does so now: not while that tile's own map is there, which keeps its lava itself.
    void setFarOn(bool on) { farOn_ = on; }
    const LavaField* farField() const { return far_.get(); }
    int farX() const { return farX_; }
    int farY() const { return farY_; }
    // That tile's map has been made: what has run so far is on it.
    void takeFar(VolcanoSystem& from);
    // All lava that still runs or glows is rock at once (the developer panel).
    void freeze();

    // Every step.
    void step(Rng& rng);

    // Null until there has been lava on this map.
    const LavaField* field() const { return field_.get(); }
    // Molten or glowing rock at a cell of the ground.
    bool hot(CellPos cell) const;
    // The same within `radius` metres of it.
    bool hotNear(CellPos cell, float radius) const;
    bool threatens(CellPos cell) const { return hotNear(cell, rules_.fleeRadius); }
    bool safe(CellPos cell) const { return !hotNear(cell, rules_.safeRadius); }

    void hashState(StateHasher& h) const;
    struct SavedChunk {
        int key = 0;
        bool awake = false;
        int still = 0;
        uint32_t version = 0;
    };
    struct SavedCell {
        int cell = 0;  // by map index
        LavaCell lava;
    };
    struct SavedField {
        int64_t updates = -1;  // under 0: there has been no lava
        double gone = 0.0;
        std::vector<SavedChunk> chunks;
        std::vector<SavedCell> cells;
    };
    struct Saved {
        VolcanoState state;
        std::vector<LavaVent> vents;
        std::vector<LavaBomb> bombs;
        uint32_t next = 1;
        SavedField lava;
        SavedField far;
    };
    Saved save() const;
    bool restore(const Saved& saved);

private:
    LavaField& lava();
    LavaField::Floor floorAt(int x, int y) const;
    void advance(Rng& rng);
    void say(const char* what, float x, float y, float amount);
    void pourAll();
    void pourCrater(LavaField& into, int x, int y) const;
    void stepFar();
    void throwBombs(Rng& rng);
    void fly(Rng& rng);
    void land(const LavaBomb& bomb, Rng& rng);
    void drain(LavaField& of, int x, int y) const;
    static SavedField saveField(const LavaField* f);
    static bool restoreField(LavaField& f, const SavedField& s);
    void touch(Rng& rng);
    void burnPawns(Rng& rng);
    void harden();
    void layMolten();

    Things& things_;
    Map& map_;
    CombatSystem& combat_;
    Fire& fire_;
    Plants& plants_;
    Floors& floors_;
    const DefDatabase& defs_;
    const GameTime& time_;
    VolcanoRules rules_;
    VolcanoShape shape_;
    VolcanoState state_;
    VolcanoSystem* owner_ = nullptr;
    std::unique_ptr<LavaField> field_;
    std::unique_ptr<LavaField> far_;
    std::function<LavaField::Floor(int, int)> farFloor_;
    int farX_ = 0, farY_ = 0, farSize_ = 0;
    bool farOn_ = false;
    std::vector<LavaVent> vents_;
    std::vector<LavaBomb> bombs_;
    std::vector<Event>* events_ = nullptr;
    uint32_t next_ = 1;
    DefId burn_, blast_;
};

}  // namespace colony
