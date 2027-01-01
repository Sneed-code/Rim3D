#pragma once

#include "ColonySim/Api.h"
#include "ColonySim/Defs.h"
#include "ColonySim/Film.h"

#include <functional>
#include <string>
#include <vector>

namespace colony {

// Talk scenes that film themselves (docs/design/scenes.md "Talks"): a `Scenes` def with `talk` is only who says what and in
// which mood. From that, the bodies that stand there and what stands round them, `planTalk` makes an ordinary Film: which
// ready-made shot every line gets, where its camera stands so that nothing is between it and the face, when it cuts, and who
// looks where, moves and feels what. `stageTalk` finds the spots for the people first. No trigonometry and no randomness: the
// same talk in the same place is the same film on every machine.

struct TalkLine {
    std::string who;       // one of `people`, or a voice that isn't there (a radio, the narrator)
    std::string to;        // whom it is said to; empty: the other one
    std::string text;
    std::string voice;     // SoundCues def
    std::string mood;      // Rules/TalkScenes `moods`; empty: plain
    std::string answer;    // the mood of the one who listens
    std::string gesture;   // a clip of its own instead of the mood's; "none" for no gesture
    std::string shot;      // over, close, medium, two, wide, listener, or the name of one of the def's own `shots`
    float seconds = 0.0f;  // 0: as long as it takes to read
    float pause = -1.0f;   // quiet after it; -1: the usual
};

struct TalkScript {
    std::vector<std::string> people;  // who stands there: the first is the player's character
    std::vector<TalkLine> lines;
    bool enter = false;    // the player walks in
    bool opening = true;   // it begins with everybody in the picture
};

struct TalkMood {
    std::string name;
    std::string face;            // one of the face's feelings
    float amount = 0.5f;
    std::string feel;            // what it makes of the other one (lookFeelName in BodyLife.h); empty: nothing
    bool strong = false;         // goes close
    std::vector<std::string> gestures;
};

// Rules/TalkScenes. Ours (RimWorld has no such scenes).
struct TalkRules {
    float lettersPerSecond = 15.0f;
    float lineMinSeconds = 1.6f;
    float lineExtraSeconds = 0.6f;
    float pauseSeconds = 0.35f;
    float openingSeconds = 2.4f;
    float longLineSeconds = 7.5f;   // longer: a look at the listener in the middle
    float listenSeconds = 2.2f;
    float holdSeconds = 7.0f;       // one shot is not held longer than this if somebody begins a new line
    float fadeSeconds = 0.5f;
    float gestureSeconds = 2.8f;
    int twoEvery = 5;               // every so many cuts both are in the picture
    float walkSpeed = 1.35f;        // metres a second, walking in
    float personalM = 1.2f;         // between two average people, middle to middle
    float cameraClearM = 0.18f;     // free air round the lens
    float bodyClearM = 0.28f;       // and from the lens to anybody's skin
    float blockedShare = 0.3f;      // this much of the picture may be something in front
    float moveMaxM = 7.0f;          // as far as people are moved for a clear view
    std::vector<TalkMood> moods;

    COLONY_API const TalkMood& mood(const std::string& name) const;  // plain for one it doesn't know
};

// Somebody on the stage, as big as they are: what a shot frames and what stands in its way. Stage metres.
struct TalkBody {
    std::string key;           // empty: somebody who only stands about
    FilmVec feet;
    float toX = 1.0f;          // the way the body faces, a unit vector
    float toY = 0.0f;
    float height = 1.8f;
    float girth = 1.0f;        // times a slim body's width
    bool seated = false;
    bool fixed = false;        // isn't moved (seated, at its post)
    bool wings = false;
    bool tail = false;
    bool horns = false;
    FilmVec face;              // between the eyes; poseTalkBody sets both, Unreal measures them
    FilmVec chest;
};
COLONY_API void poseTalkBody(TalkBody& body);
COLONY_API float talkBodyRadius(const TalkBody& body);  // the room it takes on the floor

struct TalkShape {  // a capsule
    FilmVec a;
    FilmVec b;
    float r = 0.1f;
    int body = 0;
    bool head = false;
};
COLONY_API std::vector<TalkShape> talkShapes(const std::vector<TalkBody>& bodies);

struct TalkPlan {
    Film film;
    int unsure = 0;                  // shots for which no clear view was found
    float cost = 0.0f;
    std::vector<std::string> notes;  // which, and why
};

COLONY_API bool hasTalk(const Def& def);
COLONY_API TalkScript readTalk(const Def& def);
COLONY_API TalkRules readTalkRules(const DefDatabase& defs);
COLONY_API std::vector<std::string> talkProblems(const Film& base, const TalkScript& script, const TalkRules& rules);
COLONY_API float talkLineSeconds(const TalkLine& line, const TalkRules& rules);

// The film of a talk. `base` is readFilm of its def (speakers, its own shots). `bodies`: the people by key, and whoever else stands
// near. `from`: where the player walks in from, null if nobody does.
COLONY_API TalkPlan planTalk(const Film& base, const TalkScript& script, const std::vector<TalkBody>& bodies, const FilmSight& sight, const TalkRules& rules,
                             const FilmVec* from = nullptr);

// Whether somebody that wide can stand there (stage metres; `z` of the spot is filled in), asked by stageTalk.
using TalkStand = std::function<bool(FilmVec& at, float radius)>;
struct TalkStaged {
    bool ok = false;                // false: nobody was moved, for want of a spot
    std::vector<TalkBody> bodies;   // where everybody stands for it
    bool walk = false;
    FilmVec from;                   // where the player walks in from
    int unsure = 0;                 // as in the plan for these spots
};
// Finds the spots: the other one stays where they are if the view is clear there, else both go where it is. The player stands
// before them as far off as their sizes ask for.
COLONY_API TalkStaged stageTalk(const Film& base, const TalkScript& script, std::vector<TalkBody> bodies, const FilmSight& sight, const TalkStand& stand,
                                const TalkRules& rules);

}  // namespace colony
