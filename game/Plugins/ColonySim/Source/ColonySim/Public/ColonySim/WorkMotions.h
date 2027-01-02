#pragma once

// Which everyday motion a pawn plays (docs/design/mocap-clips.md "In the game"). The Motions defs say what each captured
// clip is for (a job at a kind of building, a recreation, a talk, a mental break) and MotionTakes holds what was measured
// off the clips. The sim only names the motion and where the body goes; Unreal plays it. Nothing here changes the game:
// it is worked out afresh for every snapshot, never saved and never hashed.

#include "ColonySim/Api.h"
#include "ColonySim/Carried.h"
#include "ColonySim/Defs.h"
#include "ColonySim/JobType.h"
#include "ColonySim/PairFit.h"

#include <cstdint>
#include <string>
#include <vector>

namespace colony {

// What was measured off one clip (tools/mocap/game_prep.py writes data/defs/Motions/MotionTakes.json).
struct COLONY_API MotionTake {
    std::string name;      // /Game/Rim3D/Generated/Animations/<name>/A_<name>
    float seconds = 0.0f;
    bool loop = false;     // its last frame is its first: it may repeat without a seam
    // When what it holds is at the mouth, seconds into the clip (tools/mocap/draws.py measures it): draws on a smoke, sips.
    struct Draw {
        float from = 0.0f;
        float to = 0.0f;
    };
    std::vector<Draw> draws;
    // When the one filmed breathes out again, where the film shows it (the head goes back for it); else the rule chooses.
    std::vector<float> breaths;
    // What it holds: in the hand from when to when (`held`; both 0: all through the motion itself, and through a start or an end that
    // brings it to the mouth), lit from `litFrom` on. `drops`: let go of after that, it falls to the ground.
    Draw held;
    float litFrom = 0.0f;
    bool drops = false;
    // A second thing, in the other hand (WorkTools motionTools): a lighter, a mirror. There in `otherHeld` (both 0: all through),
    // at the far end of the first one in `otherAt`.
    std::string other;
    Draw otherHeld;
    Draw otherAt;
    // One of a pair who holds something else than the motion's `tool`, and when it is at the far end of the partner's thing: a lighter
    // at somebody else's smoke. Its other hand goes along, round the flame.
    std::string tool;
    Draw lights;
    bool inHand(bool main, float time) const;
    bool dropped(float time) const { return drops && time > held.to; }
    bool otherInHand(float time) const;
    float otherNear(float time) const;  // 0 by itself, 1 at the first one
    float lightsNear(float time) const;  // 0 by itself, 1 at the partner's
};

enum class MotionAnchor : uint8_t {
    Feet,  // stands, kneels or sits on the ground where the sim has the pawn (moved `forward` to its work)
    Seat,  // the hips go over the seat, at its height
    Bed,   // the hips go over the middle of the bed's sleeping place, at the mattress's height
    OnBed, // kneels on the mattress: the clip's own floor is the mattress
};

// Where a motion is played: pairs share one spot and one clock.
enum class MotionSide : uint8_t { Solo, Lead, Partner };

struct COLONY_API WorkMotion {
    DefId def;
    std::string name;
    // Clips (indices into MotionBook::takes, -1 none). A motion with no `main` only leads into what Unreal plays already
    // (the twelve sleeping poses).
    int enter = -1;
    int main = -1;
    int exit = -1;
    int partner = -1;       // the other one's main clip (a pair)
    float from = 0.0f;      // the part of the main clip that is played, seconds (`to` 0: to its end)
    float to = 0.0f;
    float rate = 1.0f;
    float fadeIn = 0.3f;    // seconds
    float fadeOut = 0.3f;
    bool once = false;      // played one time and its last moment held (getting up), instead of over and over
    bool pose = false;      // no main clip: one of the twelve sleeping poses (ASimPawnActor::PickEverydayMotion)
    MotionAnchor anchor = MotionAnchor::Feet;
    bool leadStands = false;  // of a pair only the partner is on the seat or bed; the lead stands beside it
    bool leadKneels = false;  // or kneels on the bed beside the one who lies on it
    float forward = 0.0f;   // metres towards the work
    bool work = false;      // UWorkToolSubsystem plays it with the tool in the fist
    std::string tool;       // a WorkTools toolkit tool drawn when the pawn has none out ("Shovel"), or empty
    uint8_t twoHands = 0;   // the tool lies along both fists: 1 its head beyond the right one, 2 beyond the left one
    // The pair's layout, for a body kPersonHeightM tall: how far apart (metres), and how far the lead and the partner are
    // turned from facing each other (degrees, to its own right).
    float apart = 0.0f;
    float leadTurn = 0.0f;
    float partnerTurn = 0.0f;
    // Found from the captured motion by tools/mocap/pair_touch.py (docs/design/pair-motions.md): how much nearer they stand
    // so that those who hold each other touch (metres), and which hand rests where on the other, when.
    float closer = 0.0f;
    std::vector<pairfit::Touch> touches;
    std::vector<pairfit::Touch> strokes;  // when a hand lies on an animal's back (pairfit::strokeFit); `on` stays None
    // When it applies. An empty list means any.
    std::vector<JobType> jobs;
    std::vector<DefId> at;          // Things: the building worked at
    std::vector<DefId> activities;  // RecreationActivities
    std::vector<DefId> talks;       // Interactions
    std::vector<DefId> breaks;      // MentalBreaks
    std::vector<std::string> acts;  // what it does at a gathering (GatherAct, or a GatherRole): "Eat", "Musician"
    int seated = -1;                // 1 only on a chair, 0 only without one
    int bed = -1;                   // 1 only with a bed under the pawn (or its patient), 0 only without one
    int high = -1;                  // 1 only on high work (ThingView::workHigh), 0 only on low work
    int rising = -1;                // 1 only while getting up
    int self = -1;                  // 1 only on its own body (tending itself), 0 only on something else
    int low = -1;                   // 1 only on a bedroll (or the ground), 0 only on a bed one sits down on
    int tight = -1;                 // 0 only where there is room to stand at `sideways`, 1 only where there is none
    float sideways = 0.0f;          // the clip begins or ends standing this far beside a bed's middle, metres to the body's left
    int side = 0;                   // a pair on a bed or table: the lead stands on the side of its local +x (1) or -x (-1); 0 no matter
    float alongHead = 0.0f;         // and this many metres nearer the head end than the lying one's hips
    // Where the lying one's hips are from the middle of the bed or table (metres at 1.80 m): nearer the lead, nearer the head end,
    // and higher than somebody on their back (a belly is deeper than a seat).
    float shift[3] = {0.0f, 0.0f, 0.0f};
    float rollOver = 0.0f;          // seconds the partner takes to turn over into it from lying on the back, and back again after
    int talking = -1;               // 1 only while it talks with someone, 0 only while it doesn't
    // Not picked by a job but by what the pawn is in: "sheltering" (cowering in an alarm's shelter), "terrified" (Dread.h), "carrying" (getting a
    // body onto its back; backwards when it lays one down), "couple" (two who are together on one couch), "petting"
    // (a dog or cat came to it for that; `apart` from its middle line), or the stroke it swims by its name
    // (swimStrokeName in Pools.h). Empty: none.
    std::string when;
    // Or by what it has in it, while it stands idle: one of these Hediffs at `fromSeverity` or more. `every` above 0: only
    // once in that many game seconds (being sick), each pawn at its own moment.
    std::vector<DefId> hediffs;
    float fromSeverity = 0.0f;
    int every = 0;                  // (for a job's motion too: a cough between two draws)
    std::vector<std::string> uses;  // how the drug in hand is taken (Things `drug.use`, docs/design/smoking.md): "Smoke", "Sip"
    int wall = -1;                  // 1 only with a wall right behind it to lean on, 0 only without one
    float backM = 0.0f;             // its middle this far from that wall, metres at 1.80 m
    int rail = -1;                  // 1 only with something before it to lean on with both forearms (a building's `leanM`)
    float railM = 0.0f;             // how high that was for the one filmed, metres at 1.80 m; `aheadM`: how far before the middle
    float aheadM = 0.0f;
    // How far the trunk comes up (degrees, below 0: down) for the forearms to lie on a rail this high, on a body of this size.
    float railBend(float height, float size) const;
    bool railFits(float height, float size) const;
    std::string smokes;             // it breathes smoke after each draw: "joint", "pipe" or "bong" (Exhale.h); empty: none
    bool bothHold = false;          // of a pair: each has one of these in hand
    std::vector<float> passes;      // of a pair: when the thing in hand goes to the other one, seconds into the clip
    // Everything it has in the hands, on the head or across the shoulders over the main clip, by the one rule for that
    // (Carried.h), and what the other one of a pair has.
    std::vector<carried::Span> things;
    std::vector<carried::Span> partnerThings;
    bool upper = false;             // only the upper body plays it, over the walk or the stand under it: a load that is carried
    bool older = false;             // no clip of its own: Unreal's older motions play on, but the pawn keeps its seat
    std::vector<int> variants;      // other motions that do as well: one is taken by pawn
};

// What the snapshot knows of a pawn when it asks.
struct MotionAsk {
    JobType job = JobType::None;
    bool working = false;   // on the working step of its job, standing at its place
    bool rising = false;    // sitting up in bed and getting out of it
    DefId at;               // the building it works at
    DefId activity;
    DefId talk;             // what it does for somebody while it works (JobType::Attend)
    DefId mentalBreak;
    std::string act;        // at a gathering: what it does there; empty anywhere else
    bool seated = false;
    bool bed = false;
    bool high = false;
    bool self = false;
    bool low = false;
    bool tight = false;
    bool talking = false;
    bool wall = false;      // a wall right behind it
    bool rail = false;      // a rail before it, as high as it can lean on
    std::string use;        // how the drug it is at is taken; empty for anything else
    int64_t step = 0;       // the sim's step, for a motion with `every`
    uint32_t who = 0;       // picks among variants
};

struct COLONY_API MotionBook {
    std::vector<MotionTake> takes;
    std::vector<WorkMotion> motions;  // by `order`, then as the defs are listed
    float bodyHeightM = 1.8f;         // the height the measures are for (kPersonHeightM)

    static MotionBook read(const DefDatabase& defs);

    int takeOf(const std::string& name) const;
    const WorkMotion* find(DefId def) const;
    // The first motion that fits, or null: Unreal goes on with what it played before.
    const WorkMotion* solo(const MotionAsk& ask) const;
    // The motion for a state (WorkMotion::when), or null.
    const WorkMotion* during(const char* when) const;
    // What two do together who stay at it for a while: `first` once (lighting one for the other), then one of the motions for
    // `when`, always the same for the same `pick`. `sync`, seconds since they began, is made seconds into that motion. Null if none is filmed.
    const WorkMotion* together(const char* first, const char* when, uint32_t pick, float& sync) const;
    // Whether `who` is in its moment of a motion played only once in `every` game seconds (always, for one without).
    bool momentOf(const WorkMotion& motion, uint32_t who, int64_t step) const;
    // Which of a pair has the thing in hand at `sync` real seconds: it changes hands at each of `passes`, loop after loop.
    bool leadHolds(const WorkMotion& motion, float sync) const;
    // Of two who pass a thing once in each round: whether they have changed parts (who got it last begins the next round), and `sync` within this round.
    bool turnAbout(const WorkMotion& motion, float& sync) const;
    // The one for two at a gathering's act, or null.
    const WorkMotion* pairAct(const std::string& act) const;
    // The two-person motion for a talk, or null. `at`: the seat, table or bed it is done on, if there is one; `onBed`: that is a
    // bed; `side`: where the lead stands beside it (WorkMotion::side); `turn`: where several do, they are taken one after another.
    const WorkMotion* pair(DefId talk, DefId at = {}, bool onBed = false, int side = 0, int turn = 0) const;
};

// Where the two of a pair stand: the middle of them stays, each takes at most `maxStep` metres. `scale`: their mean height
// over the motion's; `more`: metres added for heavy bodies, taken off for thin ones (pairfit::pairApart).
struct PairPlace {
    bool ok = false;
    float leadX = 0.0f, leadY = 0.0f, leadFaceX = 1.0f, leadFaceY = 0.0f;
    float partnerX = 0.0f, partnerY = 0.0f, partnerFaceX = -1.0f, partnerFaceY = 0.0f;
};
COLONY_API PairPlace placePair(const WorkMotion& motion, float leadX, float leadY, float partnerX, float partnerY, float scale,
                               float maxStep, float more = 0.0f);
// The same about a seat or table: the partner on it at `seat`, the lead square to it, `way` pointing from the lead to it. On a
// table or bed (MotionAnchor::Bed) the partner's hips are at `seat` and its head towards `head`.
COLONY_API PairPlace placePairAt(const WorkMotion& motion, float seatX, float seatY, float wayX, float wayY, float headX, float headY, float scale,
                                 float more = 0.0f);

// A long tool held in both fists and worked on the ground (a broom): its axis (unit, `z` up) tipped so the head, `reach`
// metres from the upper fist `gripZ` metres over the floor, comes down on it; at most `maxDegrees` off the fists' line.
COLONY_API void tipToolToFloor(float& x, float& y, float& z, float gripZ, float reach, float maxDegrees);

// Plays one pawn's motions in time: sitting down, the work itself, getting up. Unreal keeps one for each pawn drawn near
// and asks it every frame which clip to show, at what moment. All plain numbers, so the tests can run it.
class COLONY_API MotionTrack {
public:
    enum class Part : uint8_t { None, Enter, Main, Exit };

    struct Frame {
        Part part = Part::None;
        int take = -1;           // the clip to show, -1 none of ours
        float time = 0.0f;       // seconds into it
        float fade = 0.3f;       // how long to blend from what was shown before
        uint32_t serial = 0;     // a new number: start this clip afresh, blending over the last
    };

    // `wanted` null: no motion now. `mustLeave`: the pawn walks, fights, was hurt or is otherwise needed, so it leaves the
    // clip at once by a blend and plays no getting up. `syncSeconds` 0 or more: the moment is the sim's (a pair's shared clock,
    // how far a body is up on the back).
    // `who`: everybody at the same thing begins it elsewhere and goes at their own pace, a little (0: exactly as filmed).
    Frame step(const MotionBook& book, const WorkMotion* wanted, MotionSide side, float dt, bool mustLeave, float syncSeconds = -1.0f, uint32_t who = 0);
    // At the motion itself, neither sitting down to it nor getting up from it (what it holds is in its hands).
    bool atMain() const { return frame_.part == Part::Main; }
    void reset();
    const Frame& now() const { return frame_; }
    DefId playing() const { return def_; }
    // How the clip on show is placed (kept while the pawn gets up).
    MotionAnchor anchor() const { return anchor_; }

private:
    static MotionAnchor anchorOf(const WorkMotion& motion, MotionSide side) {
        if (side == MotionSide::Lead && (motion.leadStands || motion.leadKneels)) {
            return motion.leadKneels ? MotionAnchor::OnBed : MotionAnchor::Feet;
        }
        return motion.anchor;
    }
    void start(Part part, int take, float time, float fade);

    Frame frame_;
    DefId def_;
    int exitTake_ = -1;
    float exitFade_ = 0.25f;
    MotionAnchor anchor_ = MotionAnchor::Feet;
    bool drawnBefore_ = false;  // not the first frame it is asked: a pawn first seen at its work is simply at it
};

}  // namespace colony
