#pragma once

#include "ColonySim/Api.h"
#include "ColonySim/Random.h"
#include "ColonySim/WorkMotions.h"

#include <array>
#include <cstdint>
#include <functional>
#include <string>
#include <vector>

// Smoke that people breathe out, and that curls off what they hold (docs/design/smoking.md). Only looks: nothing in the game
// reads it. Every parcel keeps the smoke it was given: as it spreads it thins, so a breath is thick at the lips, a cloud a
// metre on, and a haze that hangs about in a still room for a good while but is gone with the wind outdoors.
// Metres, seconds, z up.
namespace colony::exhale {

struct V {
    float x = 0.0f, y = 0.0f, z = 0.0f;
};

enum class Kind : uint8_t { None, Joint, Pipe, Bong, Cough };
COLONY_API Kind kindFrom(const std::string& smokes);

// How one breath goes out: no two after another need be the same.
enum class Way : uint8_t { Ahead, Up, Aside, Nose, Slow, Rings, Cough, Count };

struct Rules {
    float mouthM = 0.011f;         // half the opening it comes out of
    float spread = 0.11f;          // a jet of breath widens by so much of the way it goes
    float stirStill = 0.0055f;      // and by itself in still air, metres a second
    float stirWind = 0.10f;        // and so much of the wind's speed on top
    float warm = 0.55f;            // how fast fresh breath, or the ember's smoke, is lifted (metres a second squared), until it has thinned out
    float curlM = 0.22f;           // the size of the swirls it is carried round by
    float curlStill = 0.035f;      // their speed in still air, metres a second
    float curlWind = 0.16f;        // and so much of the wind's speed on top
    float settles = 46.0f;         // seconds for a third of it to be left of itself (smoke is fine drops, which dry up)
    float seen = 0.006f;           // thinner than this nobody sees it: the parcel is gone
    float perSecond = 15.0f;       // parcels in a second of breath
    float wispPerSecond = 30.0f;   // and off the ember, close enough to be one thread
    int most = 900;                // parcels in all; the thinnest go first
};

// One parcel: a soft round of smoke.
struct COLONY_API Puff {
    V at;
    V blown;              // its own speed, over the air's
    float radius = 0.01f;
    float smoke = 0.0f;   // how much smoke is in it (its thickness is this over the radius squared)
    float heat = 0.0f;    // 1 fresh from the ember or the lungs, thins with it
    float age = 0.0f;
    float turn = 0.0f;    // drawn turned by this, radians
    float spin = 0.0f;
    uint32_t look = 0;    // picks its picture
    uint8_t warmth = 0;   // 0 breathed out (grey white), 1 straight off the ember (blue)
    // Of a smoke ring: round this middle, which goes its own way.
    bool ring = false;
    V middle, along;
    float round = 0.0f;   // where on the ring, radians
    float wide = 0.0f;    // the ring's radius
    // How thick it is through the middle, 0 to 1.
    float thickness() const;
};

// What one person's mouth and hand do this frame.
struct Person {
    Kind kind = Kind::None;
    const std::vector<MotionTake::Draw>* draws = nullptr;  // when the thing is at the mouth in the clip that plays
    const std::vector<float>* breaths = nullptr;           // when it is let out again in the clip, where that is known
    float time = 0.0f;       // seconds into that clip
    float length = 0.0f;     // of it
    bool loop = false;
    V mouth, ahead;          // between the lips, and the way the face looks
    V right;                 // to the face's right
    V tip, tipWay;           // the lit end
    bool lit = false;        // it is there and burns
    float size = 1.0f;       // of the body, against 1.80 m
    bool close = true;       // near enough for the wisp off the ember
};

// One person's breath and ember, from one draw to the next.
class COLONY_API Smoker {
public:
    void begin(uint64_t seed);
    bool begun() const { return begun_; }
    // One frame: adds what comes out of the mouth and off the ember to `out`.
    void step(const Rules& rules, const Person& person, float seconds, std::vector<Puff>& out);
    // How the ember glows, 0 dull to 1 bright.
    float ember() const { return ember_; }
    // How far the lips are open to let it out, 0 to 1 (0 while it goes out through the nose).
    float lips() const { return lips_; }
    bool breathingOut() const { return left_ > 0.0f && hold_ <= 0.0f; }
    Way way() const { return way_; }
    // The breath it holds goes on leaking out when it stops smoking.
    void stop() { stopping_ = true; }
    bool done() const { return stopping_ && left_ <= 0.0f && hold_ <= 0.0f; }

private:
    void drawn(const Person& person, float drew, float free, float ended);
    void breathe(const Rules& rules, const Person& person, float seconds, std::vector<Puff>& out);

    Rng rng_{1};
    bool begun_ = false;
    bool stopping_ = false;
    float last_ = -1.0f;     // the clip's moment the frame before
    float ember_ = 0.0f;
    float lips_ = 0.0f;
    float hold_ = 0.0f;      // seconds it still holds its breath
    float left_ = 0.0f;      // seconds of breath still to come
    float whole_ = 1.0f;     // of so many
    float amount_ = 0.0f;
    float owed_ = 0.0f;      // parts of parcels not let out yet
    float wispOwed_ = 0.0f;
    V tipWas_;               // the lit end the frame before, while there was one
    bool tipKnown_ = false;
    float side_ = 1.0f;
    int rings_ = 0;          // still to blow
    float ringIn_ = 0.0f;
    Way way_ = Way::Ahead;
};

// All the smoke in the air.
class COLONY_API Cloud {
public:
    using Air = std::function<V(const V& at)>;    // the wind there
    using Floor = std::function<float(const V& at)>;
    void step(const Rules& rules, float seconds, const Air& air, const Floor& floor);
    std::vector<Puff>& puffs() { return puffs_; }
    const std::vector<Puff>& puffs() const { return puffs_; }

private:
    std::vector<Puff> puffs_;
    float clock_ = 0.0f;
};

// How much the hand is brought to the mouth at this moment of the clip, 0 to 1: full while the thing is at the lips, in and out
// over `ease` seconds on both sides.
constexpr float kToLipsSeconds = 0.45f;
COLONY_API float atLips(const std::vector<MotionTake::Draw>& draws, float time, float length, bool loop, float ease);
// How far to move a hand so that what it holds meets the lips: all of the way at `weight` 1, but never more than `most` metres.
COLONY_API V toLips(const V& held, const V& lips, float weight, float most);

}  // namespace colony::exhale
