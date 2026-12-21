#pragma once

#include "ColonySim/Api.h"
#include "ColonySim/Defs.h"
#include "ColonySim/Random.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <string>
#include <vector>

namespace colony {

class Sim;
struct Snapshot;

// The living soundscape (docs/design/soundscape.md): which ambience layers play where the listener is, how loud, and
// when a frog, a gecko or a dripping leaf is heard on its own. The rules are the `Soundscape` def in
// data/defs/Rules/Soundscape.json; the listener's surroundings are read from the map, the plants and the weather.
//
// Cosmetic: it is no part of the sim's state, reads the sim only, and has its own random stream. Plain C++ so the rules
// are tested, and mixed into a WAV to check them, without Unreal (USoundSubsystem plays what it says).

// What a rule can ask about the place and the moment. The names in the data are soundscapeInputName().
enum class SoundscapeInput : uint8_t {
    Canopy,       // 0..1: how much of the ground within 30 m has trees, near ones counting most (1: dense forest)
    Leaves,       // 0..1: trees and bushes within 10 m (what rain and wind strike close by)
    River,        // 0..1: moving water within hearing, by how near, how much and how fast
    StillWater,   // 0..1: lakes and pools near by
    Marsh,        // 0..1: marsh and mud near by
    Sea,          // 0..1: open still water as far as the ear reaches (a coast, a big lake)
    Rain,         // the rain's rate, 0..1
    AfterRain,    // 1 as rain stops, falling to 0 over some minutes: leaves still drip
    Snow,         // the snow's rate, 0..1
    Wind,         // Weather::windStrength(): about 1 on a usual day, up to 2.6 in a storm
    Temperature,  // outdoors, Celsius
    Roofed,       // 1 under a built roof
    Cave,         // 1 under the mountain
    People,       // people awake within 45 m, near ones counting most
    Height,       // the ears' height over the ground, metres
    Count,
};
inline constexpr size_t kSoundscapeInputs = static_cast<size_t>(SoundscapeInput::Count);
COLONY_API const char* soundscapeInputName(SoundscapeInput input);
// Count for a name that is none of them.
COLONY_API SoundscapeInput soundscapeInputOf(const std::string& name);

// Where a layer or a call is heard from.
enum class SoundscapePlace : uint8_t {
    Around,  // all round (a layer: no direction; a call: somewhere round the ears)
    River,   // the nearest moving water
    Water,   // the nearest still water
    Marsh,   // the nearest marsh
    Crowd,   // the middle of the people near by
    Count,
};
inline constexpr size_t kSoundscapePlaces = static_cast<size_t>(SoundscapePlace::Count);

struct SoundscapePoint {
    bool there = false;
    float x = 0.0f;  // metres
    float y = 0.0f;
    float z = 0.0f;
};

// The listener's surroundings at one moment.
struct SoundscapeState {
    std::array<float, kSoundscapeInputs> values{};
    std::array<SoundscapePoint, kSoundscapePlaces> places{};
    SoundscapePoint ears;
    float hour = 12.0f;  // 0 to 24
    std::string biome;
    // The biome's own bed now (its day, night, indoor or cave slot); empty plays none.
    std::string bed;

    float value(SoundscapeInput i) const { return values[static_cast<size_t>(i)]; }
    float& value(SoundscapeInput i) { return values[static_cast<size_t>(i)]; }
    SoundscapePoint& place(SoundscapePlace p) { return places[static_cast<size_t>(p)]; }
};

// Reads the surroundings of a point (metres; `z` is the ears' height). AfterRain is the Soundscape's own and stays 0, and
// `bed` is left empty. Visits a few thousand cells: call it a few times a second, not every frame.
COLONY_API SoundscapeState sampleSoundscape(const Sim& sim, const Snapshot& snap, float x, float y, float z);

// One factor of a rule: 0 at `from`, 1 at `to`, eased between (from > to: the other way round).
struct SoundscapeFactor {
    SoundscapeInput of = SoundscapeInput::Canopy;
    float from = 0.0f;
    float to = 1.0f;
};

// A layer (a loop) or a call (a one-shot now and then).
struct SoundscapeRule {
    std::string id;
    std::string cue;
    SoundscapePlace place = SoundscapePlace::Around;
    float gain = 1.0f;
    bool insects = false;  // silent while the Insect sounds setting is off
    float hush = 0.0f;     // how far a gunshot near by silences it, 0 (not at all) to 1
    std::vector<std::string> biomes;                // empty: every biome
    std::vector<std::pair<float, float>> hours;     // (hour, gain) round the clock, straight lines between; empty: 1
    std::vector<SoundscapeFactor> by;               // all multiplied
    // Layers
    float drift = 0.0f;          // how far it swells and sinks by itself, 0 to 1
    float driftSeconds = 30.0f;  // about how long a swell lasts
    float takeMin = 40.0f;       // seconds before it crosses to another recording, or another part of the same one
    float takeMax = 90.0f;
    // Calls
    float everyMin = 20.0f;  // seconds between calls where the rule is at its fullest; rarer where it is weaker
    float everyMax = 60.0f;
    float nearM = 8.0f;  // how far from the ears, or from its place
    float farM = 30.0f;
    float upM = 0.0f;    // metres over the ground there
};

struct COLONY_API SoundscapeRules {
    std::vector<SoundscapeRule> layers;
    std::vector<SoundscapeRule> calls;
    float bedDrift = 0.25f;         // the biome bed's own drift and takes
    float bedDriftSeconds = 40.0f;
    float bedTakeMin = 30.0f;
    float bedTakeMax = 70.0f;
    float bedHush = 0.8f;
    float takeFade = 6.0f;          // seconds one take crosses into the next
    float settle = 2.5f;            // seconds a layer takes to follow a change of place
    float muffleRoof = 1.0f;        // walls' worth of muffling under a built roof, and under the mountain
    float muffleCave = 2.5f;
    float hushHold = 12.0f;         // seconds of silence after a shot, then the seconds the creatures take to start again
    float hushReturn = 45.0f;
    float dripSeconds = 240.0f;     // how long leaves drip after rain
    // Without the def the rules are empty and only the bed plays.
    static SoundscapeRules read(const DefDatabase& defs);
    // How much of a rule there is in a place now, 0 to its gain, before drift and hush.
    static float strength(const SoundscapeRule& rule, const SoundscapeState& at);
};

// A layer's recording playing now. `id` names it for as long as it plays; a new take has a new id.
struct SoundscapeVoice {
    uint64_t id = 0;
    std::string cue;
    uint32_t clip = 0;      // which of the cue's recordings
    float start = 0.0f;     // where in it to begin, 0 to 1
    float gain = 0.0f;      // 0 to 1, on top of the cue's volume
    float muffle = 0.0f;    // walls between (Around only: a placed one is muffled by the walls on its line)
    bool placed = false;    // heard from x, y, z; else all round
    float x = 0.0f;
    float y = 0.0f;
    float z = 0.0f;
};

// A one-shot to start now, at a place.
struct SoundscapeCall {
    std::string cue;
    uint32_t clip = 0;
    float gain = 1.0f;
    float x = 0.0f;
    float y = 0.0f;
    float z = 0.0f;
};

class COLONY_API Soundscape {
public:
    // How many recordings a cue has; 0 leaves its rules out.
    using ClipCount = std::function<int(const std::string&)>;

    Soundscape(SoundscapeRules rules, ClipCount clips, uint64_t seed);

    // `seconds` of real time go by at `at`; then voices() and calls() are what to play.
    void update(float seconds, const SoundscapeState& at, bool insects = true);
    const std::vector<SoundscapeVoice>& voices() const { return voices_; }
    const std::vector<SoundscapeCall>& calls() const { return calls_; }

    // A shot or a blast: `loudness` 0 to 1 at the ears. The creatures fall silent, and start again after a while.
    void disturb(float loudness);
    float hushed() const { return hush_; }
    const SoundscapeRules& rules() const { return rules_; }

private:
    struct Take {
        uint64_t id = 0;
        uint32_t clip = 0;
        float start = 0.0f;
        float age = 0.0f;
        float leaving = -1.0f;  // seconds since it began to fade, below 0 while it stays
    };
    struct Layer {
        float level = 0.0f;  // follows the rule's strength
        float phaseA = 0.0f;
        float phaseB = 0.0f;
        double clock = 0.0;
        float takeLeft = 0.0f;
        int lastClip = -1;
        std::vector<Take> takes;
        SoundscapePoint where;
    };
    struct BedLayer {
        std::string cue;
        Layer layer;
    };

    Layer makeLayer();
    int pickClip(const std::string& cue, int last);
    void runLayer(Layer& layer, const std::string& cue, float target, float hush, float drift, float driftSeconds,
                  float takeMin, float takeMax, bool placed, const SoundscapePoint& where, float muffle, float seconds);

    SoundscapeRules rules_;
    ClipCount clips_;
    Rng rng_;
    std::vector<Layer> layers_;
    std::vector<BedLayer> beds_;     // the bed now, and those fading out
    std::vector<float> nextCall_;    // share of the wait still to go, per call
    std::vector<int> lastCall_;
    std::vector<SoundscapeVoice> voices_;
    std::vector<SoundscapeCall> calls_;
    uint64_t nextId_ = 1;
    float hush_ = 0.0f;
    float hushHeld_ = 0.0f;
    float drip_ = 0.0f;
    float muffle_ = -1.0f;  // below 0 before the first update
};

}  // namespace colony
