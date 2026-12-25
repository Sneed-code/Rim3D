#pragma once

#include "ColonySim/Api.h"
#include "ColonySim/Defs.h"
#include "ColonySim/Entity.h"
#include "ColonySim/Grid.h"

#include <entt/entity/fwd.hpp>

#include <cstdint>
#include <functional>
#include <string>
#include <unordered_map>
#include <vector>

namespace colony {

class CombatSystem;
class FallRule;
class HealthSystem;
class Map;
class ParkourSystem;
class StateHasher;
class Things;
class Weather;
struct Event;
struct GameTime;
struct Position;

// Gliders and parachutes (sneed 2026-12-23, docs/design/gliders.md). A Things def with a `glider` block is carried in the bag,
// never worn, and pulled out in the air. It stays open until its bearer is on the ground, on a roof or in the water, or folds
// it on purpose. Whoever hangs under one never dies of the fall.
//
// The flying is that of a wing without a motor: it moves through the AIR at its own speed and sinks at its own rate, and the
// air itself moves over the ground with the wind, its gusts and the lift along a slope. So the wind pushes everybody the same
// way, and whoever wants to get somewhere has to point into it.

enum class GlidePhase : uint8_t {
    Falling,  // jumped, nothing open yet
    Opening,  // the cloth is filling
    Open,
    Flare,    // the last metres: nose up, slowing down
};
inline constexpr int kGlidePhases = 4;

// On a pawn in the air under one (or about to be). Every field is saved. Off again as soon as it is down.
struct Gliding {
    GlidePhase phase = GlidePhase::Falling;
    int step = 0;           // steps in this phase
    Entity item = kNoEntity;  // the glider in its bag
    float z = 0.0f;         // its feet, metres above sea level
    float lift = 0.0f;      // the same over the ground under it
    float vx = 0.0f;        // over the ground, metres a second
    float vy = 0.0f;
    float vz = 0.0f;
    float air = 0.0f;       // its speed through the air, level
    float sink = 0.0f;      // and down through it
    float yaw = 0.0f;       // the way its nose points (radians, from x toward y)
    float bank = 0.0f;      // radians; positive: its right side down
    float lean = 0.0f;      // the bearer's weight: 1 forward (a dive), -1 back (the brake)
    float open = 0.0f;      // the cloth: 0 folded to 1 full
    float wantX = 0.0f;     // the way asked for by hand, a unit vector or nought (straight on)
    float wantY = 0.0f;
    float wantLean = 0.0f;
    bool byHand = false;    // steered by the player: it has no goal of its own
    bool hasGoal = false;
    float goalX = 0.0f;
    float goalY = 0.0f;
    float goalZ = 0.0f;     // the ground there, metres above sea level
    float openBelow = 0.0f;  // Falling: it opens this many metres over what is under it at the latest...
    int openAfter = 0;      // ...or after this many steps, if that comes first (0: only the height counts)
    int8_t way = 1;         // which way round it circles
    bool runs = false;      // Falling: over the brow on its feet yet, not in the air
};

// One kind of glider (a Things def's `glider`).
struct GliderSpec {
    DefId def;
    bool canopy = false;           // a parachute: round, hardly steers, and swings
    float forwardPerMetre = 1.5f;  // metres ahead for each metre down, in still air
    float sinkFactor = 1.0f;       // times GlideRules sinkMps
    float turnRate = 1.2f;         // radians a second at most
    float flareM = 1.5f;           // the last metres
    float windShare = 1.0f;        // how much of a gust it feels: a stiff wing less than a loose sheet
    float cloth = 1.0f;            // how easily it tears and burns
    float spanM = 4.0f;            // side to side...
    float chordM = 1.6f;           // ...and front to back
    float overM = 2.4f;            // the cloth is this far over its bearer's feet
};

// The shared numbers (Rules/GlideRules). Those marked * can be set in the developer settings while a game runs (`tune`).
struct GlideRules {
    float sinkMps = 3.0f;         // * every glider's rate of fall
    float farther = 1.0f;         // * times every glider's metres ahead for one down
    float minOpenM = 2.0f;        // * room it needs under the feet to be opened
    float openSeconds = 0.35f;    // * from the pull to full cloth
    float bite = 14.0f;           // m/s each second the opening cloth takes off a fall, at least; more when the ground is near
    float windMps = 2.5f;         // * metres a second for a wind strength of 1 (Weather::windStrength), at 10 m up
    float gusts = 0.45f;          // * of the wind's speed that comes and goes
    float gustM = 45.0f;          // from gust to gust
    float slopeLift = 0.8f;       // * of the wind's rise up a slope or a cliff that carries it
    float diveSpeed = 1.7f;       // * leaning right forward: times its speed...
    float diveSink = 2.6f;        // ...and times its sink
    float brakeSpeed = 0.6f;      // leaning right back
    float brakeSink = 0.85f;
    float bankMost = 0.65f;       // radians
    float bankRate = 1.8f;        // radians a second
    float speedSeconds = 0.8f;    // it settles to a new speed in about this long
    float flareSink = 1.0f;       // m/s in the last metres
    float flareSpeed = 0.42f;     // of its speed it touches down with
    float tearPerHit = 0.06f;     // * of its health a shot through the cloth costs
    float tearSink = 1.6f;        // a cloth in shreds sinks this much faster on top...
    float tearGlide = 0.6f;       // ...and glides this much less far
    float burnSeconds = 7.0f;     // a burning one lasts this long
    float lookSeconds = 2.4f;     // somebody of ours looks this far ahead for walls, trees and rocks
    int reactSteps = 12;          // from finding itself falling to pulling it out (nobody the player steers)
    float jumpAhead = 3.6f;       // m/s off the edge...
    float jumpUp = 1.6f;
    float tripM = 600.0f;         // nobody sets out for anything further than this under a glider
    float tripSpare = 0.8f;       // of what it could glide in still air it counts on
    float worthSeconds = 6.0f;    // * a glide has to save this much over walking
};

// A number of GlideRules that can be set while a game runs.
struct GlideKnob {
    const char* key;
    const char* label;
    const char* help;
    const char* unit;
    float low;
    float high;
    float step;
};
struct GlideTune {
    std::string key;
    float value = 0.0f;
};

struct WindHere {
    float x = 0.0f;  // metres a second
    float y = 0.0f;
    float z = 0.0f;  // up
};

class COLONY_API GlideSystem {
public:
    GlideSystem(Things& things, Map& map, CombatSystem& combat, HealthSystem& health, ParkourSystem& parkour, const Weather& weather,
                const DefDatabase& defs, const GameTime& time, uint64_t seed);

    void setEventLog(std::vector<Event>* events) { events_ = events; }
    // As FlightSystem's: the highest solid thing at or under a height, a floating rock's inside with the way out, tree tops.
    // Who has wings of their own: they hang under nothing else (flight.md "Nothing on the back").
    void setWinged(std::function<bool(Entity)> winged) { winged_ = std::move(winged); }
    void setSurface(std::function<float(float x, float y, float under)> surface) { surface_ = std::move(surface); }
    void setRocks(std::function<bool(float x, float y, float z, float& outX, float& outY)> rocks) { rocks_ = std::move(rocks); }
    void setTrees(std::function<float(float x, float y)> trees) { trees_ = std::move(trees); }
    void setFalls(const FallRule* falls) { falls_ = falls; }
    // Off its glider with nothing to hold it: a body in the air from here (Thrown.h), metres a second.
    void setTumble(std::function<bool(Entity, float vx, float vy, float vz, float up)> tumble) { tumble_ = std::move(tumble); }
    // Whether a body is burning now.
    void setBurning(std::function<bool(Entity)> burning) { burning_ = std::move(burning); }

    const GlideRules& rules() const { return rules_; }
    static const std::vector<GlideKnob>& knobs();
    float knob(const std::string& key) const;
    float usual(const std::string& key) const;
    bool tune(const std::string& key, float value);
    void resetTunes();
    // What was changed from the data's numbers, for the save.
    std::vector<GlideTune> tunes() const;

    bool isGlider(DefId def) const { return byDef_.count(def.value) != 0; }
    const GliderSpec* spec(DefId def) const;
    // The glider it would pull out: the furthest-gliding one in its bag that still holds; kNoEntity without one.
    Entity gliderOf(Entity pawn) const;
    const GliderSpec* specOf(Entity pawn) const;
    const Gliding* of(Entity pawn) const;
    // Metres ahead for one down and metres a second it does in still air, as whole as it is.
    float ratioOf(Entity item) const;
    float sinkOf(Entity item) const;
    // 0 whole to 1 in shreds: its lost hit points.
    float tornOf(Entity item) const;

    // Pulls it out. For one in the middle of a drop, a leap or a jump pack's flight, tumbling or free-falling. False with `error`.
    bool open(Entity pawn, std::string& error);
    // Folds it in the air: from here it falls.
    bool fold(Entity pawn, std::string& error);
    // By hand: the way to go, a unit vector or nought for straight on, and the lean.
    void steer(Entity pawn, float dirX, float dirY, float lean);
    // Its own way there; `z` the ground's height at the goal.
    void aimFor(Entity pawn, float x, float y, float z);

    // Off an edge or out of a craft at (x, y, z) with this speed over the ground (metres a second). With a glider it opens after
    // `openAfter` steps, or at `openBelow` metres over what is under it if that comes first. False if it can't be in the air.
    bool jump(Entity pawn, float x, float y, float z, float vx, float vy, float vz, int openAfter, float openBelow);
    // A few running steps off the edge under its feet that way, for (goalX, goalY), and out with it.
    bool leap(Entity pawn, float dirX, float dirY, float goalX, float goalY);

    // The wind at a place and height above sea.
    WindHere windAt(float x, float y, float z) const;
    // The highest solid thing at or under a height: ground, floors, roofs, tops of walls, floating rock.
    float solidUnder(float x, float y, float under) const { return topAt(x, y, under); }
    // Whether a glide from a height over (x, y) comes clear to the goal in still air with this many metres ahead for each one
    // down: over the ground, roofs and rocks all the way, and not more than tripM.
    bool clearTo(float x, float y, float z, float goalX, float goalY, float goalZ, float ratio) const;

    // Each step, after movement, parkour and the flyers.
    void step();

    void hashThing(Entity e, StateHasher& h) const;
    void hashState(StateHasher& h) const;

    uint64_t opened() const { return opened_; }
    uint64_t landed() const { return landed_; }
    uint64_t torn() const { return torn_; }

private:
    void letGoOfRest(Entity pawn);
    void pull(Entity pawn, Gliding& g);
    void fall(Entity pawn, Gliding& g);
    void fly(Entity pawn, Gliding& g, const GliderSpec& s);
    void choose(Entity pawn, Gliding& g, const GliderSpec& s, const Position& pos, const WindHere& wind, float& yaw, float& lean) const;
    bool blocked(float x, float y, float z) const;
    void collapse(Entity pawn, Gliding& g, const char* why);
    void touchDown(Entity pawn, Gliding& g, float x, float y);
    void shots();
    void hurtCloth(Entity item, float share);
    float topAt(float x, float y, float under) const;
    float noise(float x, float y, float t, uint64_t salt) const;
    void tell(Entity pawn, const char* what, float amount) const;

    Things& things_;
    Map& map_;
    CombatSystem& combat_;
    HealthSystem& health_;
    ParkourSystem& parkour_;
    const Weather& weather_;
    const DefDatabase& defs_;
    const GameTime& time_;
    uint64_t seed_ = 0;
    GlideRules rules_;
    GlideRules usual_;
    std::vector<GliderSpec> specs_;
    std::unordered_map<uint32_t, uint32_t> byDef_;
    const FallRule* falls_ = nullptr;
    std::function<float(float, float, float)> surface_;
    std::function<float(float, float)> trees_;
    std::function<bool(float, float, float, float&, float&)> rocks_;
    std::function<bool(Entity)> winged_;
    std::function<bool(Entity, float, float, float, float)> tumble_;
    std::function<bool(Entity)> burning_;
    std::vector<Event>* events_ = nullptr;
    std::vector<Entity> order_;
    uint64_t opened_ = 0;
    uint64_t landed_ = 0;
    uint64_t torn_ = 0;
};

}  // namespace colony
