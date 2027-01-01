#pragma once

#include "ColonySim/Api.h"
#include "ColonySim/Defs.h"
#include "ColonySim/Entity.h"
#include "ColonySim/Random.h"

#include <cstddef>
#include <cstdint>
#include <unordered_map>
#include <vector>

namespace colony {

class Sim;
struct Event;
struct Snapshot;
struct ThingView;

// The small movements that make a body look alive (docs/design/body-life.md), one rule for everybody: the eyes and
// then the head turn to what matters near by, a bang makes them duck and look, hard work and wounds make them breathe hard, and the body leans
// into a slope, the wind and a heavy load. Numbers: data/defs/Rules/BodyLife.json.
//
// Cosmetic: it is no part of the sim's state, only reads the sim, and has its own random numbers. Plain C++ so the rules
// are tested without Unreal; UBodyLifeSubsystem feeds it the bodies near the camera and USimPawnAnimInstance lays the
// angles over whatever animation plays.

// Why a head is turned, the strongest first.
enum class LookWhy : uint8_t {
    Ahead,   // nothing: it follows the animation
    View,    // the player's own character looks where the player looks
    Bang,    // a shot, a blast, a crash
    Threat,  // somebody fighting on another side, close by
    Talk,    // the one it talks with
    Suspect, // the spot where it thinks it heard or saw something
    Body,    // somebody dead or down
    Passer,  // somebody (or some big beast) going by
    Glance,  // just looking round
    Count,
};
COLONY_API const char* lookWhyName(LookWhy why);

struct BodyLifeRules {
    // Looking
    float headYawMax = 72.0f;     // degrees either side; the chest gives a little of it
    float headUpMax = 32.0f;
    float headDownMax = 38.0f;
    float loseBehind = 115.0f;    // further round than this it doesn't try (a bang and the player's view are clamped instead)
    float headSpring = 9.0f;      // how briskly the head follows, 1/s
    float bangSpring = 15.0f;
    float headRateMax = 330.0f;   // degrees a second
    float thinkEvery = 0.35f;     // seconds between choices
    float passerM = 6.0f;         // how near a passer-by is looked at; big beasts up to passerBigM
    float passerBigM = 16.0f;
    float passerAgain = 25.0f;    // seconds before the same one is looked at again
    float bodyM = 5.0f;
    float threatM = 25.0f;
    float talkAway = 0.25f;       // the share of a talk spent looking elsewhere
    float glanceStandMin = 4.0f, glanceStandMax = 11.0f;  // seconds between glances round
    float glanceWalkMin = 9.0f, glanceWalkMax = 20.0f;
    // Bangs
    float shotReachM = 28.0f;     // how far a shot startles
    float blastReachM = 30.0f;    // plus blastReachPerM for each metre of its radius
    float blastReachPerM = 8.0f;
    float crashReachM = 18.0f;    // a building coming down
    float duckDegrees = 17.0f;    // the back, at a bang right by them; the head goes down duckHead more
    float duckHead = 11.0f;
    float duckShoulders = 9.0f;
    float duckFighter = 0.3f;     // fighters and the drafted
    float duckMine = 0.0f;        // the body the player drives: it only looks
    float nerveLoss = 0.45f;      // each bang takes this share of the jump out of the next
    float nerveSeconds = 14.0f;   // and it comes back over this long
    // Breath
    float effortUp = 9.0f, effortDown = 17.0f;  // seconds to get out of breath, and to get it back
    float breathRest = 0.24f, breathHard = 0.78f;  // breaths a second
    float breathDegrees = 3.4f;   // the chest's rise and fall when spent
    float breathShoulders = 3.0f;
    float spentStoop = 9.0f;      // standing out of breath: bent forward
    // Leaning
    float slopeUp = 0.38f;        // degrees of lean per degree of slope climbed
    float slopeDown = 0.22f;
    float slopeMost = 11.0f;
    float windFrom = 6.0f;        // m/s
    float windDegrees = 0.8f;     // per m/s over it
    float windMost = 10.0f;
    float loadFrom = 0.45f;       // share of what it can carry
    float loadDegrees = 7.0f;     // at a full load
    float leanSeconds = 0.45f;
    float aimShare = 0.35f;       // how much of breath and lean is left while it holds an aim
    // Cold
    float shiverDegrees = 0.9f;
    float shiverAtC = 14.0f;      // degrees under its comfort at which it shivers most
    // An animal's tongue (docs/design/kin.md): panting to cool down, licking the lips and grooming
    float pantAtC = 9.0f;         // degrees over its comfort at which it pants most
    float pantFrom = 0.38f;       // how much out of breath it starts
    float pantHz = 2.7f;          // breaths a second while it pants
    float swallowMin = 5.0f, swallowMax = 13.0f;   // seconds between the moments the mouth shuts
    float lipMin = 35.0f, lipMax = 100.0f;         // seconds between licks of the lips; and one or two after a meal
    float lipSeconds = 1.3f;
    float groomMin = 90.0f, groomMax = 260.0f;     // seconds of standing about before it licks a hand
    float groomSeconds = 6.0f;
    float groomStroke = 1.05f;    // seconds a stroke of the tongue
    // Eyes (docs/design/eyes.md), for people and every kin alike
    float eyeYawMax = 30.0f, eyeUpMax = 20.0f, eyeDownMax = 21.0f;  // degrees from straight ahead in the head
    float eyeFirst = 9.0f;         // a look of this many degrees is shared half by the eyes and half by the head; less, mostly the eyes
    float eyeJumpBase = 0.021f;    // a jump of the eyes takes this long plus eyeJumpPerDegree for each degree
    float eyeJumpPerDegree = 0.0022f;
    float eyeFollow = 45.0f;       // degrees a second they can follow something smoothly; faster and they jump after it
    float faceMin = 0.35f, faceMax = 1.3f;     // seconds on one eye or the mouth of the one they talk with
    float restMin = 0.7f, restMax = 2.6f;      // seconds on one spot otherwise
    float awayMin = 2.5f, awayMax = 6.5f;      // seconds of a talk between brief looks away,
    float awayForMin = 0.45f, awayForMax = 1.4f;  // and how long each lasts
    float awayDegrees = 20.0f;
    float idleDegrees = 13.0f;     // how far the eyes wander with nothing to look at
    float handsDegrees = 15.0f;    // down at the hands while they work
    float blinkMin = 2.0f, blinkMax = 6.5f;    // seconds between blinks
    float blinkShut = 0.07f, blinkHeld = 0.03f, blinkOpen = 0.17f;
    float blinkWithTurn = 0.55f;   // the chance of a blink with a jump of the eyes over blinkTurn degrees
    float blinkTurn = 20.0f;
    float blinkAiming = 2.6f;      // this many times rarer over the sights
    float lidDown = 0.52f;         // how far the upper lid comes down with a look right down, as a share of a blink
    float lidUp = 0.55f;           // and opens with a look right up
    float lidFear = 0.45f;         // and with fear
    float fearSeconds = 4.0f;      // a fright's wide pupils go back over this long
    float foeTall = 0.88f;         // in a fight they hold the enemy here, as a share of its eyes' height: the chin and throat
    float squintAiming = 0.45f;    // how far the lids narrow over the sights
    float squintSeconds = 0.18f;
    float hitWide = 0.75f;         // a hit: a quick shut, then this wide open
    float hitSeconds = 0.45f;      // and back over this long
    float hitAgain = 0.6f;         // seconds before another hit shows
    // Its ears and tail: how far the ears lie back (1 flat, under 0 pricked forward) for each reason, the strongest wins
    float earsCross = 0.85f;
    float earsAfraid = 1.0f;
    float earsSad = 0.55f;
    float earsKeen = -0.45f;
    float earSeconds = 0.16f;     // how quickly they move
    float flickMin = 5.0f, flickMax = 22.0f;       // seconds between flicks of one ear
    // The frill of a lizard-kin woman: how far it spreads (0 folded flat, 1 right out) for each reason, the strongest wins
    float frillCross = 1.0f;
    float frillAfraid = 0.9f;
    float frillStartled = 0.8f;
    float frillKeen = 0.32f;
    float frillOpenSeconds = 0.11f;   // it snaps open and sinks back slowly
    float frillFoldSeconds = 0.75f;
    float frillQuiver = 0.05f;        // how far it trembles, most when half open
    float frillQuiverHz = 7.0f;

    COLONY_API static BodyLifeRules read(const DefDatabase& defs);
};

// One body near the camera, as it is drawn now. Metres and radians in the sim's frame (yaw 0 along +x, towards +y).
struct BodyLifeBody {
    Entity id = kNoEntity;
    float x = 0.0f, y = 0.0f, z = 0.0f;  // the feet
    float eyeM = 1.62f;                  // the eyes' height over them
    float yaw = 0.0f;                    // the way it is drawn facing
    float vx = 0.0f, vy = 0.0f;          // m/s
    bool off = false;                    // limp, or a whole-body clip has it: nothing is added
    bool eyesFree = false;               // ...but it is awake and only a clip has its body (a swing, a stagger, a roll): the eyes go on by themselves
    bool aiming = false;                 // the weapon is up: the head stays with the sights
    bool sights = false;                 // ...and it is a gun it looks along: the lids narrow
    bool mine = false;                   // the player drives it...
    bool hasView = false;                // ...and looks this way (yaw, and pitch up)
    float viewYaw = 0.0f, viewPitch = 0.0f;
    bool tongue = false;                 // an animal's head (a kin): it pants and licks
    bool handFree = false;               // its left hand holds nothing and does nothing
    float clipYaw = 0.0f, clipPitch = 0.0f;  // degrees the animation itself has the head turned: the eyes allow for it
    bool cat = false;                    // its tail lashes when it is cross and keeps still when it is glad; a dog's wags
    float angry = 0.0f, hurt = 0.0f;     // the fight faces it wears now, 0 to 1
};

// What to add to the animation, degrees.
struct BodyLifePose {
    float headYaw = 0.0f;    // towards +y from +x (Unreal's yaw): to its right
    float headPitch = 0.0f;  // up
    float lean = 0.0f;       // the back forward: slope, wind, load, duck, stoop
    float duck = 0.0f;       // the part of `lean` that is a duck: the head goes down with it instead of staying level
    float leanSide = 0.0f;   // to its right
    float breath = 0.0f;     // the chest: up and back while it breathes in
    float shoulders = 0.0f;  // up
    float shiver = 0.0f;     // a quick turn of the chest one way and back
    // An animal's tongue, 0 to 1 each and never more than 1 together: over the lip, hanging out, curled up to the nose.
    float tongueReach = 0.0f;
    float tongueHang = 0.0f;
    float tongueUp = 0.0f;
    float tongueSide = 0.0f;  // the tip to its left (1) or right (-1)
    float groom = 0.0f;       // 0 to 1: the left hand is up at the mouth to be licked
    // The eyes in the head: they jump to a thing before the head gets there and then stay on it while the head comes round.
    float eyeYaw = 0.0f;      // to its right
    float eyePitch = 0.0f;    // up
    float eyeVerge = 0.0f;    // each turned in towards the nose for something close
    float lidShut = 0.0f;     // 0 to 1: a blink, and the upper lid that goes down with the eye
    float lidWide = 0.0f;     // 0 to 1: open further, looking up, afraid or just hit
    float lidSquint = 0.0f;   // 0 to 1: narrowed over the sights
    float eyesOn = 0.0f;      // 0 to 1: how much of the eyes' own way of moving shows (0: whatever its face does)
    float pupilFear = 0.0f;   // 0 to 1: the pupils opened by fright, pain or a threat (the light does the rest by itself)
    // An animal's ears, each: 1 flat back, 0 as they stand, under 0 pricked forward. Its tail: wagging, and hanging, 0 to 1.
    float earLeft = 0.0f;
    float earRight = 0.0f;
    float tailWag = 0.0f;
    float tailLow = 0.0f;
    float frill = 0.0f;       // 0 folded flat against the head, 1 spread right out
    float braced = 0.0f;     // 0 to 1: somebody is on its back, which holds still as one piece: it leans from the hips only
                             // and the look is the neck's and the head's alone
};

// The ears that go with a made face, from ARKit's curves for it (0 to 1): the creator's expressions and the photo faces.
COLONY_API float animalEarsFor(float browDown, float browUp, float frown, float sneer, float eyeWide, float mouthStretch);
// And a frill: out for anger, fear and surprise, flat for the rest (0 to 1).
COLONY_API float animalFrillFor(float browDown, float browUp, float frown, float sneer, float eyeWide, float mouthStretch);

class COLONY_API BodyLife {
public:
    explicit BodyLife(const BodyLifeRules& rules = {}) : rules_(rules) {}

    void clear();
    // A bang makes everybody within reach look, and duck by how near it is.
    void hear(const Event& event, const Snapshot& snap);
    void bang(float x, float y, float z, float reachM, float strength, Entity by = kNoEntity);

    // A scene tells somebody where to look (docs/design/scenes.md "Talks"): at that person, or straight ahead for kNoEntity, whatever else
    // goes on round them and wherever the player's view points. `share`: how much of the way. Until undirect().
    void direct(Entity who, Entity at, float share = 1.0f) { directed_[who] = Told{at, share}; }
    void undirect() { directed_.clear(); }

    // Moves every body on by `seconds` of the time it is drawn in (0 while paused: nothing moves). Bodies left out are
    // forgotten after a few seconds.
    void update(const Sim& sim, const Snapshot& snap, const std::vector<BodyLifeBody>& bodies, float seconds);

    // Null for a body it does not know.
    const BodyLifePose* poseOf(Entity id) const;
    LookWhy whyOf(Entity id) const;
    // How much out of breath it is, 0 to 1.
    float effortOf(Entity id) const;
    float duckOf(Entity id) const;
    // Whether its eyes are held on the one it fights.
    bool eyesOnFoe(Entity id) const;
    // How hard it pants, 0 to 1 (an animal's head only).
    float pantOf(Entity id) const;
    size_t size() const { return states_.size(); }

private:
    struct Bang {
        float x, y, z, reach, strength;
        Entity by;
        float age;
    };
    struct Told {
        Entity at;
        float share;
    };
    struct Seen {
        Entity who;
        float left;
    };
    struct State {
        BodyLifePose pose;
        Rng rng{1};
        LookWhy why = LookWhy::Ahead;
        Entity at = kNoEntity;                  // whom it looks at (followed as it moves), or
        float px = 0.0f, py = 0.0f, pz = 0.0f;  // the spot, or
        float gYaw = 0.0f, gPitch = 0.0f;       // a glance's angles from straight ahead
        float hold = 0.0f;                      // seconds left before it lets go
        float think = 0.0f;
        float glanceIn = 0.0f;
        float yawRate = 0.0f, pitchRate = 0.0f;
        float effort = 0.0f, breathPhase = 0.0f, shiverPhase = 0.0f, cold = 0.0f;
        float slope = 0.0f, wind = 0.0f, windSide = 0.0f, load = 0.0f;
        float duck = 0.0f, duckWant = 0.0f, duckHold = 0.0f, nerve = 1.0f;
        float on = 0.0f;  // 0 to 1: how much of it all shows
        float braced = 0.0f;
        float unseen = 0.0f;
        float pant = 0.0f, pantPhase = 0.0f, swallowIn = 0.0f, swallow = 0.0f;
        float tongueLean = 0.0f;                // which side a panting tongue hangs over, and how far (-1 to 1)
        float lipIn = 0.0f, lipAt = -1.0f;      // the lick of the lips going on: seconds into it, under 0 for none
        float groomIn = 0.0f, groomLeft = 0.0f, groomShow = 0.0f, strokePhase = 0.0f;
        float ears = 0.0f, flickIn = 0.0f, flickAt = -1.0f;  // the flick going on: seconds into it, under 0 for none
        bool flickLeft = false;
        float frill = 0.0f, quiverPhase = 0.0f;
        bool ate = false;
        std::vector<Seen> seen;
        // The eyes. `toYaw`, `toPitch`, `toM`: the way to what it looks at, from its body's facing, and how far that is.
        Rng eyeRng{1};
        float toYaw = 0.0f, toPitch = 0.0f, toM = 0.0f;
        LookWhy eyeWhy = LookWhy::Ahead;
        float restYaw = 0.0f, restPitch = 0.0f, restIn = 0.0f;  // the spot on it (or, with nothing to look at, in the open)
        float awayIn = 0.0f, awayLeft = 0.0f;
        float gazeYaw = 0.0f, gazePitch = 0.0f;                 // the way it looks now
        float jumpYaw = 0.0f, jumpPitch = 0.0f, jumpAt = 1.0f, jumpFor = 0.0f, settled = 0.0f;
        float blinkIn = 0.0f, blinkAt = -1.0f, sinceBlink = 0.0f;
        float fright = 0.0f, fear = 0.0f, verge = 0.0f;
        bool foe = false, eyeFoe = false;                       // the eyes are on the one it fights (now, and last frame)
        float eyeOn = 0.0f, squint = 0.0f, sinceHit = 100.0f;
    };
    void choose(State& s, const BodyLifeBody& me, const ThingView& view, const Snapshot& snap, const std::vector<BodyLifeBody>& bodies);
    void moveTongue(State& s, const BodyLifeBody& me, const ThingView& view, bool out, float over, float speed, float seconds);
    void moveEyes(State& s, const BodyLifeBody& me, const ThingView& view, bool out, float speed, float seconds);
    void moveEars(State& s, const BodyLifeBody& me, const ThingView& view, float seconds);
    void turnHead(State& s, const BodyLifeBody& me, const ThingView& view, const Snapshot& snap, const std::vector<BodyLifeBody>& bodies, float seconds);

    BodyLifeRules rules_;
    std::unordered_map<Entity, State> states_;
    std::vector<Bang> bangs_;
    std::unordered_map<Entity, Told> directed_;
};

}  // namespace colony
