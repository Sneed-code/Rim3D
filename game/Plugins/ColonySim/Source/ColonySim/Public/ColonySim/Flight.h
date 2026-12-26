#pragma once

#include "ColonySim/Api.h"
#include "ColonySim/Defs.h"
#include "ColonySim/Entity.h"
#include "ColonySim/Events.h"
#include "ColonySim/Grid.h"
#include "ColonySim/Regions.h"
#include "ColonySim/WayOver.h"

#include <cstdint>
#include <functional>
#include <string>
#include <unordered_map>
#include <vector>

namespace colony {

class CombatSystem;
class HealthSystem;
class Map;
class MeleeSystem;
class Rng;
class StateHasher;
class ThrowSystem;
class Things;
struct GameTime;
struct Position;

// Flight (sneed 2026-12-23, docs/design/flight.md): one rule for everything with wings of its own. A creature flies when its
// Things def or one of its lineage's genes has a `flight` block; nothing here knows what a harpy is.
//
// A flyer is a glider with a motor. Its speed, how hard it turns and how fast it sinks or climbs decide how much it has to
// beat its wings, and beating them tires it. Under its stalling speed the wings carry nothing by themselves and it has to
// hover, the dearest flying there is. A dive is an arc that ends level at its target, as a bird of prey's is, so its speed
// comes from the height it gives up. Whatever weight it carries costs climb and speed. Knocked out of the air it is a
// thrown body like any other (Thrown.h).

enum class FlightPhase : uint8_t {
    Ground,   // on its feet
    TakeOff,  // crouched, then leaping
    Fly,      // to `goal`, on the wing
    Circle,   // round `goal`
    Hover,    // held up by its wings alone at `goal`
    Dive,     // down the arc at its target
    PullOut,  // out of the dive, turning speed back into height
    Land,     // down to the ground at `goal`, on `goalLevel`
};
inline constexpr int kFlightPhases = 8;

enum class FlightAttack : uint8_t {
    None,
    Talons,  // feet first
    Weapon,  // a blow with what is in its hands as it sweeps past
    Grab,    // takes hold of them, lifts them and lets go
    Stones,  // from above
};
inline constexpr int kFlightAttacks = 5;

// On a pawn that has ever flown; it stays on it (its breath). Every field is saved.
struct Flight {
    FlightPhase phase = FlightPhase::Ground;
    int step = 0;          // steps in this phase
    float z = 0.0f;        // its feet, metres above sea level
    float lift = 0.0f;     // the same over the ground under it
    float vx = 0.0f;       // metres a second
    float vy = 0.0f;
    float vz = 0.0f;
    float yaw = 0.0f;      // the way it heads (radians, from x toward y)
    float bank = 0.0f;     // radians; positive: its right wing down
    float flap = 0.0f;     // how hard it beats its wings, 0 gliding to 1 all it has
    float beat = 0.0f;     // where in a beat it is, 0 to 1
    float spread = 0.0f;   // its wings: 0 folded to 1 full
    float stamina = 1.0f;
    float goalX = 0.0f;
    float goalY = 0.0f;
    float goalZ = 0.0f;    // metres above sea (Fly, Circle, Hover: worked out from a height over what lies under the goal)
    int goalLevel = 0;     // Land: the map level it comes down on (0 the ground; the top of a floating rock is a level of its own)
    float speed = 0.0f;    // the speed asked for; 0: its best glide
    float circle = 0.0f;   // the ring's radius...
    int8_t way = 1;        // ...and which way round
    FlightAttack attack = FlightAttack::None;
    Entity target = kNoEntity;
    float aimX = 0.0f;     // Dive: where its feet are to pass
    float aimY = 0.0f;
    float aimZ = 0.0f;
    bool struck = false;   // this dive's blow has fallen
    FlightAttack blow = FlightAttack::None;  // its last blow that did...
    int64_t blowAt = -1;                     // ...and the step it fell
    Entity prey = kNoEntity;  // whom it carries, in its feet or its arms
    float hitPoints = 0.0f;   // its own at the last step: what it lost since is how hard it was hit
    float gripHurt = 0.0f;    // lost since it took hold of its prey
    int64_t readyAt = 0;      // the step of its next attack
    int64_t dropAt = 0;       // the step it lets its prey go whatever the height (0: it keeps them)
    int64_t gripUntil = 0;    // with somebody in its feet: until this step it is still getting its hold and stays where it is...
    int64_t layAt = 0;        // in its arms: the step it began to lay them down (0: it doesn't)
    int64_t heavyUntil = 0;   // ...and until this one, or its height, it climbs slowly (0: it flies as it always does)
    int stones = 0;
    int falter = 0;           // steps its wings miss after a hard knock
    uint32_t attacks = 0;     // how many it has made: its rolls
    CellPos trip;             // where it is bound on its own errand (`travel`)
};

// A creature's own flying (def `flight`), over the shared rules' numbers.
struct FlightSpec {
    float bodyKg = 60.0f;       // what the numbers below are for
    float glideSpeed = 11.0f;   // m/s at which it glides furthest
    float glideRatio = 9.0f;    // metres forward for one down at that speed
    float stallShare = 0.62f;   // of the glide speed: slower than this its wings alone don't hold it
    float climb = 3.0f;         // m/s it climbs beating all it can
    float maxSpeed = 24.0f;     // in a dive
    float turnLoad = 2.4f;      // times its weight its wings bear in a turn or a pull-out
    float liftKg = 120.0f;      // a weight it could only just hold up; carries less than half as well at half of it
    float carryKg = 105.0f;     // it doesn't try to lift anyone heavier, gear and all
    float tireSeconds = 75.0f;  // beating all it can
    float restSeconds = 45.0f;  // on its feet, from spent to fresh
    float cruiseHeight = 15.0f;
    float circleRadius = 21.0f;
    int stones = 3;
    // The feet as a weapon, and to take hold of people with (def `flight.talons`). Without: a person's own feet, and it strikes
    // with what is in its hands, shoots or drops stones.
    bool talons = false;
    std::string talonDamage = "Cut";
    float talonPower = 13.0f;
    float talonPenetration = 0.2f;
    // Or it carries people in its arms (def `flight.arms`): it comes down beside them, gathers them up and leaps with them.
    bool arms = false;
    float armsUp = 1.08f;     // metres the middle of whom it carries is over its feet...
    float armsAhead = 0.36f;  // ...and ahead of them
    bool holds() const { return talons || arms; }
};

// The shared numbers (Rules/FlightRules).
struct FlightRules {
    float hoverShare = 0.85f;     // of all it can do, hovering takes
    float accel = 4.0f;           // m/s each second it gathers or sheds level speed at most
    float rollRate = 2.4f;        // radians a second it can roll
    float hoverTurn = 2.8f;       // radians a second it turns on the spot
    float clear = 2.5f;           // metres it keeps over whatever is under and ahead of it
    float glideRest = 0.25f;      // of the rest it would get on its feet, gliding
    float spentShare = 0.4f;      // of its strength it has left with no breath
    int crouchSteps = 9;          // before it leaps
    float leapUp = 4.2f;          // m/s
    float leapAhead = 3.5f;
    float airborne = 3.0f;        // metres up at which a take-off is over
    float slopeMost = 1.15f;      // radians: the steepest dive
    float tuckedDrag = 0.35f;     // of its drag with its wings drawn in
    float strikeReach = 1.0f;     // metres its feet or blade pass them within
    float passBeside = 0.6f;      // metres to the side it passes them with a hand's weapon
    int aimSteps = 9;             // steps before the blow its path is set: then it can be sidestepped
    float speedPower = 0.045f;    // a blow is this much harder for every m/s over a run
    float runSpeed = 5.0f;
    float knockForce = 14.0f;     // of a talon strike, to the balance
    float dropHeight = 7.0f;      // metres it lifts its prey before it lets go
    int dropSteps = 390;          // ...or after this long
    int gripSteps = 30;           // steps it stays over whom it has taken before it can leave with them
    int armsSteps = 78;           // the same for one that kneels and takes them up in its arms
    int laySteps = 48;            // steps it takes to lay down whom it carries in its arms
    int gripSlowSteps = 300;      // ...and then gets away at `gripSlow` of its speed and climb for this long, or until it has its height
    float gripSlow = 0.5f;
    float struggle = 0.10f;       // chance each second an able one kicks itself free
    float letGo = 14.0f;          // damage taken since it took hold that makes it open its feet
    float falterDamage = 10.0f;   // a blow or shot this hard makes its wings miss...
    int falterSteps = 24;         // ...for this long
    float wingShareFolded = 0.15f;  // of what strikes its trunk or arms meets a wing...
    float wingShareSpread = 0.55f;  // ...with them spread
    float fallDamage = 26.0f;     // and one this hard knocks it out of the air
    int cooldown = 150;           // steps between its attacks...
    int cooldownMore = 120;       // ...and up to this many more
    float tired = 0.22f;          // it breaks off to rest under this much breath
    float rested = 0.75f;         // and takes to the air again over this
    float landClear = 14.0f;      // metres from any enemy it comes down to rest
    float workBreath = 0.8f;      // of its breath: it sets out on no errand up a floating rock that takes more...
    float workTrip = 500.0f;      // ...or is further off, metres
    int preyMost = 2;             // flyers that go for the same one at once
    // How it moves about whom it fights (flight.md "Like crows"): never an even ring, but from place to place round and over them.
    int crowSteps = 80;           // about how long it makes for one place before it makes for the next
    float crowNear = 0.3f;        // how far from them such a place is, in circle radii: from...
    float crowFar = 1.25f;        // ...to
    float crowLow = 0.55f;        // and how high, in cruising heights: from...
    float crowHigh = 1.35f;       // ...to
    float fireArc = 1.75f;        // radians to either side of its heading its arms and chest can bring a weapon round
    // Where a dive comes from (flight.md "Round behind them"): the share of its attacks it wants to make from...
    float behindShare = 0.45f;    // ...behind them
    float flankShare = 0.35f;     // ...or their side; the rest come from wherever it is
    float behindFrom = 2.1f;      // radians off the way they face at which behind them begins...
    float flankFrom = 1.05f;      // ...and their side
    float runOut = 1.7f;          // metres it draws out for its run, for each metre it is up
    int roundSteps = 300;         // it gives up getting round them after this long and comes as it is
    float dodgeBehind = 0.3f;     // of their chance to dodge, when it comes from behind them
    std::string stone;            // the Things def it drops stones as
};

class COLONY_API FlightSystem : public WayOver {
public:
    FlightSystem(Things& things, Map& map, CombatSystem& combat, MeleeSystem& melee, HealthSystem& health, ThrowSystem& thrown,
                 const DefDatabase& defs, const GameTime& time);

    void setEventLog(std::vector<Event>* events) { events_ = events; }
    // The highest solid thing at (x, y) at or under `under`, metres above sea: the ground, a roof, the top of a floating rock.
    // Tree tops are `trees`.
    void setSurface(std::function<float(float x, float y, float under)> surface) { surface_ = std::move(surface); }
    // Whether (x, y, z) is inside a rock that hangs in the air, and the way out of it (a unit vector). Unset: there are none.
    void setRocks(std::function<bool(float x, float y, float z, float& outX, float& outY)> rocks) { rocks_ = std::move(rocks); }
    // Whether a floating rock hangs over (x, y) anywhere from `z` up to `upTo`, and the way out from under it.
    void setRoofs(std::function<bool(float x, float y, float z, float upTo, float& outX, float& outY)> roofs) { roofs_ = std::move(roofs); }
    void setTrees(std::function<float(float x, float y)> trees) { trees_ = std::move(trees); }

    const FlightRules& rules() const { return rules_; }
    // Its wings: null for a creature without any.
    const FlightSpec* specOf(Entity pawn) const;
    const Flight* of(Entity pawn) const;
    // With wings that bear it: one torn off or broken, and it walks (Health's Wings).
    bool canFly(Entity pawn) const;
    // How much of what strikes its trunk or arms meets a wing: little folded, much spread; 0 without wings.
    float wingShare(Entity pawn) const;
    bool aloft(Entity pawn) const;

    // Its own wings as a way over (WayOver.h).
    bool has(Entity pawn) override { return canFly(pawn); }
    bool reaches(Entity pawn, CellPos from, CellPos to) override;
    bool setOut(Entity pawn, CellPos to, CellPos& walk) override;
    bool busy(Entity pawn) const override { return aloft(pawn); }
    void comeDown(Entity pawn) override { settle(pawn); }
    // Under the open sky, with room to leave the ground, able and not worn out.
    bool canTakeOff(Entity pawn) const;
    bool carries(Entity pawn, Entity prey) const;
    // Whom its feet can take hold of: only one that is down, stunned or whose balance is broken (sneed 2026-12-23).
    bool open(Entity target) const;
    // Still getting its hold on whom it has just taken.
    bool gripping(Entity pawn) const;
    // How far whom it carries in its arms is up from the ground, 0 lying there to 1 held; 1 for feet, 0 for nobody.
    float holdShare(Entity pawn) const;

    // An errand of its own between the ground and a floating top (docs/design/flight.md "Up for work"). What it can reach
    // with a full breath; false without wings.
    bool airReach(Entity pawn, AirReach& out) const;
    bool reachesBy(const AirReach& reach, CellPos from, CellPos to) const;
    // Plans the trip to `to`: false if it can't walk there from any open spot near it, or has no way up now. Then, each step
    // until it is false: rests until it has the breath, leaps, flies and comes down (it may be a little beside the place).
    bool planTrip(Entity pawn, CellPos to);
    bool travel(Entity pawn) override;
    // The nearest walkable cell under the open sky from which `near` can be walked to. False if there is none about.
    bool openSpot(CellPos near, CellPos& out) const;
    bool skyOver(CellPos c) const;
    // Whether a floating rock lies between height z over a point and the ground there.
    bool rockUnder(float x, float y, float z) const;
    // With nothing left to do up there: down to the nearest open ground, or onto the rock under it.
    void settle(Entity pawn);

    // Orders. All but takeOff are for one in the air. Heights are over what lies under the goal.
    bool takeOff(Entity pawn, float towardX, float towardY);
    void flyTo(Entity pawn, float x, float y, float height, float speed = 0.0f);
    void circle(Entity pawn, float x, float y, float height, float radius);
    void hover(Entity pawn, float x, float y, float height);
    // Down at the open ground nearest (x, y). False if there is none near.
    bool land(Entity pawn, float x, float y, int level = 0);
    // Down the arc at `target`. False when it is too near, too far or too low for one, or can't take hold of them.
    bool dive(Entity pawn, Entity target, FlightAttack attack);
    // Lets a stone go if it would strike `target` from here. True when it did.
    bool dropStone(Entity pawn, Entity target, Rng& rng);
    // Down beside `target` to gather them up in its arms. False when it hasn't the arms for it, they are on their feet or too
    // heavy, or there is no room beside them.
    bool fetch(Entity pawn, Entity target);
    // In the air at once, with that speed (out of a craft). False without wings.
    bool launch(Entity pawn, float x, float y, float z, float vx, float vy);
    // Lays down gently whom it carries in its arms, on the ground; anybody else is let go.
    void putDown(Entity pawn);
    // Takes hold of a body it stands or hovers over (a raider's captive). `keep`: until it is told otherwise.
    bool take(Entity pawn, Entity body, bool keep);
    // It doesn't let go again of whom it carries now.
    void keep(Entity pawn);
    void letGo(Entity pawn);

    // Each step, after movement and before the thrown bodies.
    void step(Rng& rng);

    // How many flyers are after `target` now.
    int hunters(Entity target) const;
    // Steps until a dive's blow (0: none coming).
    int strikeIn(Entity pawn) const;
    // How the body lies, radians: 0 upright (hovering, landing) to about 1.4 prone (fast). Head-down angles are the path's.
    static float pitchOf(const Flight& f, const FlightSpec& spec);

    void hashThing(Entity e, StateHasher& h) const;

    uint64_t takeOffs() const { return takeOffs_; }
    uint64_t strikes() const { return strikes_; }
    uint64_t lifts() const { return lifts_; }
    uint64_t drops() const { return drops_; }

private:
    void move(Entity pawn, Flight& f, const FlightSpec& spec, float load, Rng& rng);
    void wing(Flight& f, const FlightSpec& spec, float load, const Position& pos, float wantX, float wantY, float wantZ, float wantSpeed,
              bool slow);
    void hold(Flight& f, const Position& pos) const;
    void haul(Flight& f, const FlightSpec& spec, float load, const Position& pos, float wantX, float wantY, float wantZ) const;
    void diveStep(Entity pawn, Flight& f, const FlightSpec& spec, float load, const Position& pos, Rng& rng);
    void contact(Entity pawn, Flight& f, const FlightSpec& spec, Rng& rng);
    bool strikeBlow(Entity pawn, Entity target, DefId type, float power, float penetration, float z, Rng& rng);
    void gather(Entity pawn, Flight& f);
    void carry(Entity pawn, Flight& f, const FlightSpec& spec, Rng& rng);
    void leap(Flight& f, const FlightSpec& spec, float load, const Position& pos);
    void pullOut(Flight& f, const FlightSpec& spec, float load, const Position& pos);
    void comeDown(Flight& f, const FlightSpec& spec, float load, const Position& pos);
    void touchDown(Entity pawn, Flight& f);
    void fall(Entity pawn, Flight& f);
    void spend(Flight& f, const FlightSpec& spec, bool resting) const;
    float topAt(float x, float y, float under) const;
    bool openSky(float x, float y) const;
    bool underSky(const Position& pos) const;
    float kgOf(Entity pawn) const;
    float hitPoints(Entity pawn) const;
    void phase(Flight& f, FlightPhase to) const;
    void tell(Entity pawn, Entity target, const char* what, float amount) const;
    int64_t now() const;

    Things& things_;
    Map& map_;
    CombatSystem& combat_;
    MeleeSystem& melee_;
    HealthSystem& health_;
    ThrowSystem& thrown_;
    const DefDatabase& defs_;
    const GameTime& time_;
    FlightRules rules_;
    std::vector<FlightSpec> specs_;
    std::unordered_map<uint32_t, uint32_t> byRace_;            // Things def id: index into specs_
    std::unordered_map<std::string, uint32_t> byGene_;         // Genes defName: the same
    std::function<float(float, float, float)> surface_;
    std::function<float(float, float)> trees_;
    std::function<bool(float, float, float, float&, float&)> rocks_;
    std::function<bool(float, float, float, float, float&, float&)> roofs_;
    std::vector<Event>* events_ = nullptr;
    std::vector<Entity> order_;
    uint64_t takeOffs_ = 0;
    uint64_t strikes_ = 0;
    uint64_t lifts_ = 0;
    uint64_t drops_ = 0;
};

// Whether a pawn is up in the air on its own wings or under a glider; for the systems that only mind those on the ground.
COLONY_API bool aloftNow(const entt::registry& reg, Entity pawn);

}  // namespace colony
