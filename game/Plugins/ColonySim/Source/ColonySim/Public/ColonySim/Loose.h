#pragma once

#include "ColonySim/Api.h"
#include "ColonySim/Entity.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <memory>
#include <string>
#include <utility>
#include <vector>

namespace colony {
class Def;
class DefDatabase;
class Map;
}

// The one rule for everything loose (docs/design/loose-things.md): a severed head, a gib, a dropped gun, a crate, a lump of
// a broken wall. A thing is its weight, its own shape (the hull of its model) and what it is made of; everything else
// follows: it falls, tips over its edges, rolls, slides and comes to rest on the side its weight puts it on. Nothing here
// is about one kind of thing, so a new model needs a weight and nothing more.
//
// Cosmetic: the sim never reads any of it back. Plain C++, no Unreal, so it is tested and filmed without Unreal.
// Metres, seconds, kilograms, newton seconds. Works in a left- or right-handed frame alike, z up.
namespace colony::loose {

struct V3 {
    float x = 0.0f, y = 0.0f, z = 0.0f;
};
struct Quat {
    float x = 0.0f, y = 0.0f, z = 0.0f, w = 1.0f;
};
COLONY_API V3 turn(const Quat& q, const V3& v);
COLONY_API V3 unturn(const Quat& q, const V3& v);

inline constexpr int kMaxCorners = 40;

// A thing's shape: the hull of its model, about its centre of mass.
struct Shape {
    struct Face {
        V3 out;                       // unit, outwards
        float at = 0.0f;              // corners lie at dot(out, p) == at
        std::vector<uint8_t> round;   // its corners in order round it
    };
    std::vector<V3> corners;  // from the centre of mass
    std::vector<Face> faces;
    V3 centre;                // the centre of mass, in the model's own frame
    std::array<float, 6> spread{};  // inertia per kilogram: xx yy zz xy xz yz
    float volume = 0.0f;      // of the hull, cubic metres
    float solid = 0.0f;       // of the thing itself, to weigh it by: its closed skin's, else the hull's less what a long bent thing leaves empty
    float reach = 0.0f;       // the farthest corner
    float inner = 0.0f;       // the nearest face: half its thickness
};
// `points`: the model's vertices. `triangles`: its index triples, or none; from a closed model they give the true centre of
// mass, so a hammer is heavy at its head. Always makes a shape (a flat or tiny model gets a little thickness).
COLONY_API Shape makeShape(const V3* points, size_t count, const uint32_t* triangles = nullptr, size_t indices = 0);

// The same thing bigger, smaller or squeezed: cheap, no points looked at again.
COLONY_API Shape scaled(const Shape& shape, const V3& by);

// What it is made of (data/defs/Rules/LooseRules.json, `kinds`).
struct Stuff {
    float friction = 0.6f;
    float bounce = 0.2f;
    float rolls = 1.5f;       // how fast rolling dies out on the ground, per second
    float grips = 0.0f;       // the slope (rise over run) a round one lies still on: soft things flatten under their own weight
    float density = 700.0f;   // kg per cubic metre of its hull, for a thing nobody weighed
    float squash = 0.0f;      // how far it gives at a 3 m/s landing, share of its size; 0: hard
    float wobbleHz = 6.0f;
    float wobbleFade = 5.0f;  // per second
    float flop = 0.0f;        // radians a limp end swings out at a hard knock (forearm, ear, tail)
};
enum class Kind : uint8_t { Hard, Wood, Metal, Stone, Glass, Flesh, Cloth, Count };
COLONY_API Kind kindFromName(const std::string& name);
// What a Things def is made of: its `looseKind`, else by what it is (its stuff, a weapon, apparel, meat, a block of stone).
COLONY_API Kind kindOf(const Def& def);

// How far a kind of joint goes (LooseRules.json, `joints`), found by the words in its bone's name.
struct JointKind {
    enum class Way : uint8_t { Ball, Hinge, Finger, Fixed, Drape };  // Drape: cloth, it holds nothing up (class Drape)
    std::vector<std::string> words;
    Way way = Way::Ball;
    float bend = 0.6f;   // radians: a hinge from straight, a ball to every side of how it hangs
    float twist = 0.3f;  // to either side, about its own length
};

// What hangs limp on a thing and is too light to move it: a jaw, a tongue, an ear (LooseRules.json, `hangs`). Found, as joints
// are, by the words in the names of the shapes (or bones) that move it.
struct HangKind {
    struct Way {
        std::vector<std::string> words;
        float low = 0.0f, high = 1.0f;  // how far its shape goes
        float rest = 0.0f;              // where dead flesh leaves it when nothing pulls
        float hold = 2.0f;              // how stiffly it is held there: swings a second
        float fade = 4.0f;              // how fast a swing dies, per second
        float needs = 0.0f;             // how far what it rides on must stand open for it (a tongue between the teeth)
    };
    std::string name;
    std::string on;                     // it rides on this one: a tongue on its jaw
    std::vector<Way> ways;
};

struct Rules {
    std::array<Stuff, static_cast<size_t>(Kind::Count)> stuff{};
    int fullAwake = 24;         // worked out in full at once...
    int maxAwake = 64;          // ...in a plainer way up to this; more fly a worked-out arc to their rest
    int maxThings = 900;        // most known at once; the oldest at rest are forgotten first
    float fullMetres = 14.0f;   // farther from the eye: the plainer way
    float nearMetres = 45.0f;   // farther: the arc
    float maxSpeed = 14.0f;     // no knock gives more, metres a second
    float shotNs = 0.55f;       // newton seconds per point of a bullet's damage
    float shotMaxNs = 40.0f;
    float blowNs = 1.6f;        // ...of a blow's
    float kickNs = 14.0f;       // a foot meant for it
    float blastNs = 1300.0f;    // per square metre, at the middle of a blast 3 m wide
    float footForce = 260.0f;   // newtons a walker's legs give to what is in the way; a bigger body more
    float leash = 0.36f;        // how far from its place a thing the sim owns may lie, metres
    int jointedFull = 48;       // limbs' and bodies' parts worked out in full at once...
    int jointedAwake = 120;     // ...and in the plainer way; more fly as one piece
    float sink = 0.2f;          // how deep a wheel sinks into flesh, share of what lies under it
    std::vector<JointKind> joints;
    std::vector<HangKind> hangs;
};
COLONY_API Rules readRules(const DefDatabase& defs);

// How it comes to lie when it is let go as it is now: turned over its edges until its weight is over the side it lies on.
COLONY_API Quat restTurn(const Shape& shape, const Quat& now, const V3& groundUp);
// How high its centre of mass is over the ground, turned like this.
COLONY_API float restHeight(const Shape& shape, const Quat& turned, const V3& groundUp);

// Something solid that stands: a convex outline (counter-clockwise) and its foot and top, in the world's own metres.
struct Block {
    std::vector<std::array<float, 2>> outline;
    float low = 0.0f;
    float high = 0.0f;
};
// The world it lies in.
struct Place {
    std::function<float(float x, float y, float z)> ground;  // the floor under a point at about this height
    std::function<void(float minX, float minY, float maxX, float maxY, float z, std::vector<Block>& out)> blocks;
};

// The colony's map as such a world: the ground, floors, bridges, caves and floating rocks; rock, tree trunks, walls, closed
// doors and every building's measured solids. `raise`: how far a pavement stands over the ground at a point (none: not at
// all). `thin`: the building is a wall, drawn 0.25 m thick in the middle of its cells (none: every one without a measured
// shape fills them). `soft`: how high over the floor one lies on that building at x, y (a bed's bedding), below 0: it is no
// bed; things come to rest on that, not on the outline of its frame, posts and canopy. It reads the map each time it is asked, so it must not outlive it.
COLONY_API Place mapPlace(const Map& map, std::function<float(float x, float y)> raise = {}, std::function<bool(Entity)> thin = {},
                          std::function<float(Entity, float x, float y)> soft = {});

// Something that moves by its own rules and knocks loose things about: a walker's legs, a vehicle's body or wheel.
struct Pusher {
    V3 at;                      // the middle of its foot
    V3 speed;                   // metres a second
    float facing = 0.0f;        // radians
    float half = 0.2f;          // its size ahead and behind, to each side, and its height
    float wide = 0.2f;
    float high = 0.5f;
    float kg = 12.0f;
    float force = 260.0f;       // the most it pushes with, newtons
    // A wheel: `at` is where it stands, `half` its radius, `wide` half its width. It rolls onto what is low enough to be drawn
    // under it and shoves the rest. `key` tells it from the others from one frame to the next.
    bool wheel = false;
    uint64_t key = 0;
};

// A joint, in the model's own frame as the model is posed when it is taken up. How it stands then is turn nought.
struct Joint {
    int parent = -1;            // the part it hangs from; the first part has none
    V3 at;
    V3 axis{0.0f, 0.0f, 1.0f};  // a hinge's pin, a ball's own length
    float low = 0.0f, high = 0.0f;  // how far it turns about the axis, radians
    float swing = 0.0f;         // how far the axis itself leans, radians
};
struct Part {
    std::shared_ptr<const Shape> shape;
    Joint joint;
};
// A skeleton: each bone, where it starts, and the skin that moves with it most. Parents come before their children.
struct Bone {
    std::string name;
    int parent = -1;
    V3 at;
    std::vector<V3> skin;
};
struct Limbs {
    std::vector<Part> parts;
    std::vector<int> partOf;    // each bone's part
    std::vector<uint8_t> drapes;  // 1: a bone of worn cloth. It has no part of its own and its skin is in none: a Drape hangs it on its part
};
// The one way to find where a thing bends: parts and joints read from its own bones. The bone's name says what kind of joint it
// is and its pose which way that bends; an unknown one bends a little every way. What is small for the thing's size stays one with its
// parent, so a loose hand has fingers and a whole body has hands. `most`: no more parts than this.
COLONY_API Limbs readLimbs(const std::vector<Bone>& bones, const Rules& rules, int most = 18);

struct Pose {
    V3 at;     // where the model's own origin is
    Quat turned;
    // Soft things: how much longer (or, below zero, shorter) it is along its own axes just now, share; and how far a limp end
    // hangs behind, radians about its own axes.
    V3 swell;
    V3 flop;
};

// Something that hangs limp on a thing. It is moved by shapes of the model (or by bones, which come to the same): the rule needs
// to know where its tip is and which way each of them takes the tip, and nothing else about it. How far each is on is what
// gravity, the thing's own movement, the ground and its hold make of it.
struct Hang {
    struct Way {
        V3 moves;              // where the tip goes when the shape is fully on, metres, the model's own frame
        HangKind::Way kind;
    };
    int part = 0;              // of a thing with joints: the part it hangs on
    V3 tip;                    // as the model stands with none of its ways on
    std::vector<Way> ways;
    int on = -1;               // it rides on this one of the thing's hangs (an earlier one)...
    V3 carried;                // ...whose first way, fully on, takes its tip along so far
    std::vector<std::array<V3, 2>> edges;  // more of it than its tip that must stay out of the ground: where, and how far its first way takes it
};
// One shape of a model that can be put on by degrees: its name and what it does to the point it moves most.
struct ShapeMove {
    std::string name;
    V3 tip;
    V3 moves;
    int part = 0;
    std::vector<std::array<V3, 2>> skin;  // the points that go with it and how far each goes, or none: a jaw is wide
};
// A thing's hangs, found among its model's shapes by their names. `of`: for each shape which hang and which way of it it shows (as
// many shapes may show one way: a face's and its muzzle's), hang -1: it is none.
struct Hangs {
    std::vector<Hang> hangs;
    std::vector<std::array<int, 2>> of;
};
// Which hang of the rules, and which way of it, a shape's name says it is; {-1, 0}: none.
COLONY_API std::array<int, 2> hangWay(const std::string& shape, const Rules& rules);
COLONY_API Hangs readHangs(const std::vector<ShapeMove>& shapes, const Rules& rules);
// How a jaw that is a bone opens: the axis it turns about at its hinge, from where its own skin is and the rest of the head's.
COLONY_API V3 openingAxis(const V3& hinge, const V3& jawMiddle, const V3& headMiddle);

// Worn cloth on a limp body: a robe's hem, a cape, a sleeve. It weighs nothing on the body and holds nothing up; it falls over the
// limbs in it, onto the ground, and keeps its length and its width. Its bones run down in chains (`Limbs::drapes`); chains side by side
// are one cloth. Cosmetic, and only worked out until it lies.
class COLONY_API Drape {
public:
    using Floor = std::function<float(float x, float y, float z)>;
    // `drawn`: what moves each bone's skin now (as Pose is meant: where the model's own origin is). It starts from just there.
    Drape(const std::vector<Bone>& bones, const Limbs& limbs, const std::vector<Pose>& drawn);
    // `parts`: where the body's parts are now (LooseWorld::partPose).
    void step(float seconds, const std::vector<Pose>& parts, const Floor& floor);
    bool any() const { return !knots_.empty(); }
    bool still() const { return calm_ > 0.6f || lain_ > 2.5f; }
    // What moves this bone's skin now; null: it is no cloth.
    const Pose* bone(size_t index) const;

private:
    struct Knot {
        int up = -1;            // the knot it hangs from; -1: it is sewn on, and moves with its part
        int part = 0;
        V3 made;                // as the model was made
        V3 at, was;
        float length = 0.0f;    // to `up`
        std::vector<float> room;  // to each limb: how near its middle it may come
        std::vector<std::pair<int, float>> rides;  // the limbs that are in the cloth, and how much of its way it has from each, were it a trouser leg
        V3 home;                // where that way has it now
        float leash = 0.0f;     // it never gets farther than this from that way: so no leg gets out through it
        float extra = 0.0f;     // as it begins it may be farther off; that is soon over
    };
    struct Strand {
        size_t bone = 0;
        int from = 0, to = 0;   // its knots
        int on = -1;            // the strand it hangs from
        Pose now;
    };
    struct Limb {
        int part = 0;
        V3 a, b;                // as the model was made
        float wide = 0.0f;
        V3 atA, atB;
        Pose now;
    };
    struct Seam {
        int a = 0, b = 0;
        float wide = 0.0f;
    };
    // A line across the cloth: its chains, its seams and enough lines between those that no knee fits through. An end lies between two knots.
    struct Thread {
        int a = 0, b = 0;       // the knots of its one end
        int c = 0, d = 0;       // and of its other
        float ab = 0.0f, cd = 0.0f;
    };
    struct Pass {
        int thread = 0, limb = 0;
        float room = 0.0f;      // how near they may come
        int rests = 0;          // ticks until they can meet
    };
    void tick(const Floor& floor);
    void weave();
    void part(const std::vector<float>& ground, bool look);
    void wear(const std::vector<Bone>& bones, const Limbs& limbs);
    V3 worn(const Knot& knot) const;
    void turnBones(const std::vector<Pose>& parts);
    std::vector<Knot> knots_;
    std::vector<Strand> strands_;
    std::vector<Limb> limbs_;
    std::vector<Seam> seams_;
    std::vector<Thread> threads_;
    std::vector<Pass> passes_;
    std::vector<int> strandOf_;  // by bone
    float owed_ = 0.0f;
    float calm_ = 0.0f;
    float lain_ = 0.0f;         // seconds since the body under it last moved: cloth jammed between limbs tires of trembling, as joints do
    bool begun_ = false;
};

enum class How : uint8_t { Rest, Arc, Plain, Full };

using Id = uint32_t;  // 0: none

struct Lump {
    std::shared_ptr<const Shape> shape;
    Kind kind = Kind::Hard;
    float kg = 1.0f;
    V3 at;          // the model's origin
    Quat turned;
    bool leashed = false;  // it stays within Rules::leash of (homeX, homeY)
    float homeX = 0.0f, homeY = 0.0f;
    float leash = 0.0f;    // 0: Rules::leash
};

struct Counts {
    int things = 0, full = 0, plain = 0, arcs = 0;
    int contacts = 0;       // in the last step
    uint64_t knocks = 0;    // so far
    uint64_t settled = 0;   // so far
};

class COLONY_API LooseWorld {
public:
    explicit LooseWorld(const Rules& rules = Rules{});
    ~LooseWorld();
    LooseWorld(const LooseWorld&) = delete;
    LooseWorld& operator=(const LooseWorld&) = delete;

    void setPlace(Place place);
    void setEye(const V3& eye) { eye_ = eye; }
    // The floor under a point at about this height.
    float floorAt(float x, float y, float z) const { return place_.ground(x, y, z); }
    const Rules& rules() const { return rules_; }
    Rules& rules() { return rules_; }

    // A thing that lies still where it is, until something knocks it.
    Id add(const Lump& thing);
    // The same for a thing with joints (readLimbs): `thing.shape` is not looked at. Everything below takes its one id; a knock goes to
    // the part it strikes and runs through the joints from there.
    // `posed`: where each part is now, if the thing is not taken up as its model stands (a body lying dead): the joints and their
    // limits stay the model's own. `thing`'s place is not looked at then.
    Id addJointed(const std::vector<Part>& parts, const Lump& thing, const std::vector<Pose>* posed = nullptr);
    int parts(Id id) const;  // 1: a single piece
    // Where one of its parts has the model's own origin: the bones of that part are where the model had them, moved so.
    bool partPose(Id id, int part, Pose& out) const;
    // What hangs limp on it from now on. It never moves the thing itself.
    void hang(Id id, std::vector<Hang> hangs);
    // How far one of its ways is on now; false: it has no such.
    bool hung(Id id, size_t which, size_t way, float& on) const;
    void remove(Id id);
    bool has(Id id) const { return find(id) != nullptr; }
    void clear();

    // Lets go of it with this speed (metres a second) and spin (radians a second).
    void fling(Id id, const V3& speed, const V3& spin);
    // A knock of `ns` newton seconds at a point: heavy things move little, off its middle it spins.
    void knock(Id id, const V3& ns, const V3& at);
    // A bullet's line: the first thing its hull stops takes it. Returns it, or 0.
    Id shot(const V3& from, const V3& to, float ns);
    // Everything near a blast, each by how much of the wave it catches.
    int blast(const V3& at, float metres, float strength = 1.0f);
    // Everything in a blow's or a kick's reach.
    int blow(const V3& at, float metres, const V3& way, float ns);

    // A storm (cyclone.md): `air` says how the air moves at a place, metres a second. Every thing it can move is pushed by it for this
    // long, by its size and its weight; what is too heavy for it lies on. Returns how many it moved.
    int gale(const std::function<V3(const V3&)>& air, float seconds);

    // What stood here is gone (a wall fell): things that leaned on it look for their rest again.
    int stir(const V3& at, float metres);
    // The ground changed somewhere (a floor taken up, a hole dug): whatever lies where it is no longer the same falls.
    int recheck();
    // Held up from where it lies by this much, before it is let go of (fling): what falls out of a mined rock.
    void lift(Id id, const V3& by);

    void step(float seconds, const std::vector<Pusher>& pushers = {});

    How how(Id id) const;
    bool still(Id id) const { return how(id) == How::Rest; }
    bool pose(Id id, Pose& out) const;
    V3 middle(Id id) const;  // its centre of mass
    V3 speed(Id id) const;
    float kg(Id id) const;
    // How hard it last struck something since this was last asked, metres a second (a sound, a splat); 0: it did not.
    float takeStrike(Id id, V3* where = nullptr);
    // How far a wheel (Pusher::key) stands over the ground just now on what lies under it, metres.
    float wheelLift(uint64_t key) const;
    Counts counts() const;
    // Calls for each thing that moved, or came to rest, in the last step.
    void moved(const std::function<void(Id)>& each) const;

private:
    struct Body;
    struct Touch;
    struct Whole;
    struct Wheel {
        uint64_t key = 0;
        float lift = 0.0f, falls = 0.0f;
        bool seen = false;
    };
    Body* make(const Lump& thing, const std::shared_ptr<const Shape>& shape, float kg);
    void drop(Id id);
    void hit(Body& body, const V3& ns, const V3& at);
    Body* struckPart(Body& body, const V3& at) const;
    void solveJoints(Whole& whole);
    void readyJoints(Whole& whole, float h);
    void settleWhole(Whole& whole);
    void leaveArc(Body& body);
    void wholeArc(Whole& whole);
    void spreadArc(Whole& whole);
    void liftWheels(const std::vector<Pusher>& pushers, float h);
    bool climbs(const Pusher& wheel, float lift, Body& body, float& needs) const;
    void posed(const Body& body, Pose& out) const;
    Body* find(Id id);
    const Body* find(Id id) const;
    void wake(Body& body);
    void rank();
    void look(Body& body) const;
    void advance(const std::vector<Body*>& live, const std::vector<Pusher>& pushers, float h, bool plain);
    void gather(Body& body, const std::vector<Pusher>& pushers, float h, bool plain);
    void quieten(Body& body, float h);
    void restrain(Body& body) const;
    void startArc(Body& body);
    void stepArc(Body& body, float seconds);
    void settle(Body& body);
    void soften(Body& body, float seconds) const;
    void swing(Body& body, float seconds) const;
    void strike(Body& body, float speed, const V3& where, const V3& out) const;

    Rules rules_;
    Place place_;
    V3 eye_;
    std::vector<std::unique_ptr<Body>> bodies_;
    std::vector<uint32_t> index_;   // by the low half of the id
    std::vector<uint16_t> turns_;
    std::vector<uint32_t> free_;
    std::vector<Touch> touches_;
    std::vector<Id> moved_;
    std::vector<Wheel> wheels_;
    float owed_ = 0.0f;
    uint64_t knocks_ = 0;
    uint64_t settled_ = 0;
    uint64_t clock_ = 0;
    int contacts_ = 0;
    int wholes_ = 0;       // jointed things, and all their parts
    int wholeParts_ = 0;
};

// How a vehicle's body rides on its wheels: springs over whatever they roll onto, so it rocks by its weight and its speed.
// Any number of wheels anywhere. Cosmetic like the rest: the sim drives it.
struct Ride {
    struct Leg {
        float x = 0.0f, y = 0.0f;  // ahead, to the left, metres
    };
    std::vector<Leg> legs;
    float kg = 900.0f;
    float rise = 0.0f, pitch = 0.0f, roll = 0.0f;  // metres up; radians, nose up, left side up
    float riseSpeed = 0.0f, pitchSpeed = 0.0f, rollSpeed = 0.0f;
    COLONY_API bool still() const;
    // Where the body is over a wheel: what is drawn between the two is the spring.
    float over(const Leg& leg) const { return rise + pitch * leg.x + roll * leg.y; }
};
// `lifts`: how high each wheel stands.
COLONY_API void stepRide(Ride& ride, const std::vector<float>& lifts, float seconds);

}  // namespace colony::loose
