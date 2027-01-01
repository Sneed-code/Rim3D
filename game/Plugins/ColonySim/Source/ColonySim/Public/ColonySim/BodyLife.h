#pragma once

#include "ColonySim/Api.h"
#include "ColonySim/Defs.h"
#include "ColonySim/Entity.h"
#include "ColonySim/Random.h"

#include <cstddef>
#include <cstdint>
#include <unordered_map>
#include <utility>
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
    Watcher, // somebody who stands close by and watches it
    Passer,  // somebody (or some big beast) going by
    Company, // a short look at somebody near, with nothing going on
    Glance,  // just looking round
    Count,
};
COLONY_API const char* lookWhyName(LookWhy why);

// What the face says to whoever it looks at (docs/design/looks-between-people.md). Small, and gone a moment after the look.
enum class LookFeel : uint8_t {
    Warm,      // a friend, or a nod to one of their own
    Love,      // its partner
    Curious,   // a stranger: the brows lift a little
    Uneasy,    // stared at for too long
    Dislike,   // a rival
    Afraid,    // an enemy it can't fight, a gun pointed at it, somebody on fire, a fright
    Disgust,   // covered in blood, or rotting
    Concern,   // one of their own, hurt or dead
    Count,
};
inline constexpr int kLookFeels = static_cast<int>(LookFeel::Count);
COLONY_API const char* lookFeelName(LookFeel feel);

// Who looks at whom, how long, and what the face makes of it.
struct LookSocialRules {
    // Somebody going by
    float notice = 0.78f;         // the chance that it looks at all; walking itself, noticeWalking
    float noticeWalking = 0.6f;
    float noticeBusy = 0.14f;     // at work or drafted, and then only within busyM
    float busyM = 2.5f;
    float passMin = 0.75f, passMax = 1.55f;    // seconds; busy people passBusy of it
    float passBusy = 0.5f;
    float standOut = 1.6f;        // times that for a partner, somebody bloody, a big beast
    float headFullM = 3.0f;       // up to here the head turns along, past headNoneM only the eyes do (as far as they reach)
    float headNoneM = 5.0f;
    // How the head goes along with any look that isn't a fright: part of the way and in its own time, the eyes do the rest
    float turnMin = 0.6f, turnMax = 0.82f;     // the share of the way, drawn anew for each look
    float turnTalk = 0.86f;       // at least this much towards somebody it talks with
    float turnMost = 42.0f;       // degrees either side
    float turnBehind = 88.0f;     // further round than this they aren't followed
    float turnSpring = 4.6f;      // how briskly, 1/s; each look up to turnVary off it
    float turnVary = 0.2f;
    float viewSpring = 6.5f;      // the player's own body, after the camera
    float tilt = 0.42f;           // the share of the way up or down to whoever is taller, smaller, sitting or on a step
    float tiltMost = 13.0f;
    // Meeting its eye
    float metMin = 0.35f, metMax = 0.8f;       // seconds until somebody it doesn't know well looks away
    float averseMin = 0.6f, averseMax = 1.3f;  // and for how long
    float backMin = 0.4f, backMax = 1.1f;      // somebody looks at it this long before it looks back
    // Stood by and watched
    float watchM = 3.6f;
    float watchDegrees = 20.0f;   // how near to it the watcher has to look (and half a metre beside it)
    float watchSpeed = 1.2f;      // m/s: faster than this they are going by
    float watchNoticeMin = 0.5f, watchNoticeMax = 1.5f;  // seconds; busy people watchBusy times that
    float watchBusy = 2.5f;
    float watchLookMin = 3.0f, watchLookMax = 7.0f;      // looks back this long, shorter each time
    float watchRestMin = 1.6f, watchRestMax = 4.5f;      // and elsewhere in between
    float watchBusyLookMin = 0.8f, watchBusyLookMax = 1.8f;
    float watchBusyRestMin = 6.0f, watchBusyRestMax = 14.0f;
    float watchTireMin = 20.0f, watchTireMax = 40.0f;    // seconds of it and they don't care any more
    float watchBored = 45.0f;     // for this long
    float watchForget = 6.0f;     // seconds without it and it starts afresh
    float uneasyFrom = 6.0f;      // seconds until a stranger's stare is felt; a friend's uneasyFriend, a rival's uneasyRival
    float uneasyFriend = 15.0f;
    float uneasyRival = 2.5f;
    float uneasyOver = 7.0f;      // and it grows over this long
    float uneasyNearM = 1.3f;     // closer than this it goes uneasyNear times as fast
    float uneasyNear = 1.5f;
    // With nothing going on
    float companyM = 7.0f;
    float company = 0.55f;        // the share of glances round that go to somebody; walking, companyWalking
    float companyWalking = 0.25f;
    float companyMin = 0.7f, companyMax = 1.7f;
    // A nod
    float nodFriend = 0.45f, nodOwn = 0.16f, nodStranger = 0.06f;
    float nodM = 4.5f;
    float nodDegrees = 11.0f;
    float nodSeconds = 0.6f;
    // The face
    float feelIn = 0.18f, feelOut = 0.75f;     // seconds to come and to go
    float feelAfterMin = 0.12f, feelAfterMax = 0.35f;  // seconds from the look to the face
    float feelHold = 2.5f;        // it is strongest this long, then feelStays of it is left while the look lasts
    float feelStays = 0.4f;
    float feelGlance = 0.6f;      // a short look at company shows this much of it
    float love = 0.8f, warm = 0.7f, warmOwn = 0.22f, curious = 0.35f, dislike = 0.6f, afraid = 0.85f, disgust = 0.7f, concern = 0.75f, uneasy = 0.75f;
    float likes = 20.0f;          // opinion from which it is a friend, and (under minus it) a rival
    float bloodFrom = 0.3f, bloodFull = 0.75f;  // how bloody somebody has to be (grime.md) to be stared at
    float hardened = 0.25f;       // the share of disgust and fear left in the drafted, the bloody and the bloodthirsty
};

struct BodyLifeRules {
    // Looking
    float headYawMax = 55.0f;     // degrees either side; the chest gives a little of it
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
    LookSocialRules people;       // docs/design/looks-between-people.md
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
    float feel[kLookFeels] = {};  // 0 to 1 each, by LookFeel: what its face says to whoever it looks at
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
    // Everybody who was told where to look has its own looks and feelings again.
    void undirect() {
        for (const auto& [who, told] : directed_) {
            (void)told;
            told_.erase(who);
        }
        directed_.clear();
    }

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
    // A scene says how somebody feels (docs/design/looks-between-people.md): the face shows this, and nothing of its own, until it is
    // told otherwise. LookFeel::Count: back to its own feelings.
    void feelsNow(Entity who, LookFeel feel, float amount);
    // Whom it looks at (kNoEntity: nobody, or a spot), and the strongest thing its face says just now (Count: nothing).
    Entity lookingAt(Entity id) const;
    LookFeel feelOf(Entity id) const;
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
        // Between people.
        float sinceThink = 0.0f;
        Rng headRng{1};               // how far and how briskly the head goes, for the look going on
        LookWhy turnWhy = LookWhy::Count;
        Entity turnAt = kNoEntity;
        float turnTo = 0.0f, turnShare = 0.7f, turnPace = 1.0f;
        float headShare = 1.0f;       // how much of its part of a look the head does
        std::vector<Seen> hidden;     // behind a wall when it last wanted to look
        float met = 0.0f, metFor = 0.0f;            // seconds of meeting its eye, and how many it bears
        Entity back = kNoEntity;      // who looks at it, for how long, and when it looks back
        float backFor = 0.0f, backAt = 0.0f;
        Entity watcher = kNoEntity;
        float watched = 0.0f, watchGone = 0.0f, watchNotice = 0.0f, watchRest = 0.0f, watchTire = 0.0f;
        float nodAt = -1.0f;
        bool nodded = false;          // to this watcher already
        Entity feelAt = kNoEntity;
        float feelAge = 0.0f, feelAfter = 0.0f, feelShare = 1.0f;
        float feelWant[kLookFeels] = {};
        float expressive = 1.0f;      // some faces show more than others
    };
    void choose(State& s, const BodyLifeBody& me, const ThingView& view, const Sim& sim, const Snapshot& snap, const std::vector<BodyLifeBody>& bodies);
    // Somebody standing by who watches it: how long already, and whether it looks back now.
    bool beingWatched(State& s, const BodyLifeBody& me, const ThingView& view, const Sim& sim, const Snapshot& snap, const std::vector<BodyLifeBody>& bodies, bool busy);
    // Two whose eyes meet: those who like each other hold on a little longer, strangers look away.
    void meetEyes(State& s, const BodyLifeBody& me, const ThingView& view, const Sim& sim, const Snapshot& snap, const std::vector<BodyLifeBody>& bodies, float seconds);
    void avert(State& s, const BodyLifeBody& me, const std::vector<BodyLifeBody>& bodies, Entity from, bool busy);
    void greet(State& s, const BodyLifeBody& me, const ThingView& view, const Sim& sim, const BodyLifeBody& them, const ThingView& other);
    bool looksAt(const BodyLifeBody& who, const ThingView& view, const BodyLifeBody& at) const;
    void feelFor(State& s, const BodyLifeBody& me, const ThingView& view, const Sim& sim, const BodyLifeBody& them, const ThingView& other) const;
    void moveFace(State& s, const BodyLifeBody& me, const ThingView& view, const Sim& sim, const Snapshot& snap, const std::vector<BodyLifeBody>& bodies, bool out, float seconds);
    void moveTongue(State& s, const BodyLifeBody& me, const ThingView& view, bool out, float over, float speed, float seconds);
    void moveEyes(State& s, const BodyLifeBody& me, const ThingView& view, bool out, float speed, float seconds);
    void moveEars(State& s, const BodyLifeBody& me, const ThingView& view, float seconds);
    void turnHead(State& s, const BodyLifeBody& me, const ThingView& view, const Snapshot& snap, const std::vector<BodyLifeBody>& bodies, float seconds);

    BodyLifeRules rules_;
    std::unordered_map<Entity, State> states_;
    std::unordered_map<Entity, std::pair<LookFeel, float>> told_;  // what a scene says they feel
    std::vector<Bang> bangs_;
    std::unordered_map<Entity, Told> directed_;
};

}  // namespace colony
