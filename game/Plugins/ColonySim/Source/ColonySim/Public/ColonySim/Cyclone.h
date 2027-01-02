#pragma once

#include "ColonySim/AbilityTuning.h"
#include "ColonySim/Api.h"
#include "ColonySim/Spares.h"
#include "ColonySim/CycloneWind.h"
#include "ColonySim/Defs.h"
#include "ColonySim/Grid.h"
#include "ColonySim/Things.h"

#include <cstdint>
#include <functional>
#include <string>
#include <vector>

namespace colony {

class CombatSystem;
class FlungSystem;
class Map;
class Plants;
class Rng;
class Rooms;
class StateHasher;
class ThrowSystem;
class Weather;
struct Event;
struct GameTime;

// Twisters and cyclones (sneed 2026-12-26, docs/design/cyclone.md). One storm is a moving eye and one formula for the wind round
// it (CycloneWind.h). What breaks is reckoned, not simulated plank by plank: the wind's pressure on each side of a wall or a piece of
// roof against what it can bear. A piece that bears it isn't touched at all; one that doesn't gives way, and what stood behind it is
// then in the open.

// The numbers (Rules/CycloneRules). All ours: RimWorld's tornado grinds down whatever it passes over.
struct CycloneSize {
    float core = 6.0f;
    float outer = 30.0f;
    float peak = 55.0f;
    float travel = 4.0f;
    float seconds = 20.0f;    // a storm that doesn't cross the map
    float warnHours = 0.0f;   // game hours of warning
};
struct CycloneRules {
    CycloneSize twister;                                         // the event's: a warning of half an hour, across the map
    CycloneSize cyclone{45.0f, 350.0f, 62.0f, 3.0f, 0.0f, 3.0f};
    float small[2] = {0.55f, 0.8f};  // the event's ways "small" and "great": times the size, times the wind
    float great[2] = {1.6f, 1.3f};
    // What a wall bears: base + perHitPoint x its most hit points to the power of one and a half, pascals; a damaged one less.
    float wallBase = 50.0f;
    float wallPerHitPoint = 0.6f;
    float hurtShare = 0.6f;      // of that goes with its hit points
    float doorFactor = 0.9f;
    float openTop = 0.7f;        // of a wall with no roof left to tie it to the next
    float glass = 1050.0f;
    float roofShare = 0.55f;     // a roof bears this share of what the nearest wall does...
    float roofLeast = 1500.0f;   // ...within these
    float roofMost = 4200.0f;
    float tile = 1500.0f;        // a pitched roof's piece
    float tilePerHitPoint = 6.0f;
    float hurtLeast = 0.15f;     // over what it bears: this share of its hit points a time (every two seconds)...
    float hurtPerExcess = 0.8f;  // ...and this for each part over
    float treeSpeed = 38.0f;     // metres a second a sapling stands...
    float treePerRadius = 40.0f; // ...and more for each metre of trunk
    float cropSpeed = 40.0f;
    float friction = 0.6f;       // of a loose thing on the ground
    float staggerSpeed = 28.0f;
    float throwSpeed = 45.0f;    // a person on their feet of 70 kg
    float proneFactor = 1.35f;
    float slowSpeed = 10.0f;     // from this wind on (metres a second) walking against it gets hard...
    float slowMost = 0.65f;      // ...by this share of the pace at `throwSpeed`
    float boardKg = 4.0f;        // what comes off a house and hits people: its weight...
    float boardSpeed = 0.35f;    // ...its share of the wind's speed...
    float boardReach = 18.0f;    // ...how many metres downwind it strikes somebody...
    float boardChance = 0.12f;   // ...and how likely each piece is to hit whoever stands right in its way
    float bodyArea = 0.7f;       // drag times area, square metres
    float bodyTop = 13.0f;       // the wind lets go of a thrown body at this speed
    float shelterSpeed = 17.0f;  // where it blows this hard, people get indoors
    int breaks = 12;             // pieces that give way at once (every third of a second)
    int roofs = 16;
    int trees = 8;
    int flying = 24;             // loose things a storm keeps in the air
};

class COLONY_API CycloneSystem {
public:
    CycloneSystem(Things& things, Map& map, CombatSystem& combat, FlungSystem& flung, ThrowSystem& thrown, Plants& plants, Rooms& rooms,
                  const DefDatabase& defs, const GameTime& time);
    void readNumbers(const TunedDefs& defs);  // again, when the master menu changed some (AbilityTuning.h)

    void setEventLog(std::vector<Event>* events) { events_ = events; }
    void setSpares(const Spares* spares) { spares_ = spares; }  // whom and what it leaves alone (Spares.h)
    const CycloneRules& rules() const { return rules_; }
    const std::vector<CycloneStorm>& storms() const { return storms_; }
    const CycloneStorm* find(uint32_t id) const;

    // Starts a storm; its numbers are held within reason. Returns its id, 0 if there are too many already.
    uint32_t start(CycloneStorm storm);
    // Another size, wind, pace or course for one that is on. A number under 0 leaves that as it is; (0, 0) the course.
    bool change(uint32_t id, float core, float peak, float travel, float dirX, float dirY);
    // It dies down over a few seconds.
    bool end(uint32_t id);
    void endWeather();

    // All storms together at a point, `up` metres over the ground.
    CycloneWind windAt(float x, float y, float up) const;
    // The same where something at that cell stands: none under a roof, less behind something tall.
    CycloneWind windOn(float x, float y, int level, float up) const;
    // A place under the open sky that a storm of the weather is over or about to be.
    bool gale(CellPos cell) const;
    bool weatherOn() const;  // one that is dying down doesn't count

    // Every step, before what flies moves.
    void step(Rng& rng);

    // How fast a pawn gets on in the wind, times its pace: hard against it, a little faster with it; 1 out of it.
    float moveFactor(Entity pawn) const;

    void hashState(StateHasher& h) const;
    struct Saved {
        std::vector<CycloneStorm> storms;
        uint32_t next = 1;
    };
    Saved save() const { return Saved{storms_, next_}; }
    void restore(Saved saved);

    // What a piece bears and what presses on it now, pascals (tests, the hint in the developer panel).
    float bears(Entity building) const;
    float loadOn(Entity building) const;
    float roofBears(CellPos cell) const;

private:
    enum class Side : uint8_t { Open, Inside, Torn, Solid };
    void travel();
    void carry();
    void structures(int beat);
    void roofs(int beat);
    void plants(int64_t beat);
    void loose(int beat);
    void people();
    void boards(Rng& rng);
    bool near(float x, float y) const;
    Side sideOf(CellPos cell) const;
    float load(const CycloneWind& w, const CellRect& rect) const;
    float chance(uint64_t a, uint64_t salt) const;
    bool blown(Entity thing);

    Things& things_;
    Map& map_;
    CombatSystem& combat_;
    FlungSystem& flung_;
    ThrowSystem& thrown_;
    Plants& plants_;
    Rooms& rooms_;
    const DefDatabase& defs_;
    const GameTime& time_;
    CycloneRules rules_;
    std::vector<CycloneStorm> storms_;
    std::vector<Event>* events_ = nullptr;
    const Spares* spares_ = nullptr;
    // Every storm about is somebody's who spares it: nature spares nothing.
    bool spared(Entity thing) const;
    bool sparesBuilt() const;
    struct Shed {
        float x, y;
        int level;
    };
    std::vector<Shed> shed_;  // what broke off this step
    uint32_t next_ = 1;
};

}  // namespace colony
