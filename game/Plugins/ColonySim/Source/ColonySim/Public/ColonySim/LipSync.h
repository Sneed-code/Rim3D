#pragma once

#include "ColonySim/Api.h"

#include <cstddef>
#include <cstdint>
#include <vector>

namespace colony {

// Lip sync from sound (docs/design/faces-mocap.md "Lip sync"). Cosmetic only, never sim state: it lives in the sim
// plugin so it builds and is tested without Unreal. Unreal reads each voice clip a pawn plays once, keeps the track,
// and lays the track's mouth on the pawn's face while the clip plays.
//
// sneed 2026-12-14: "the lip sync thing ... do it well". Unreal 5.8's own audio-to-face (MetaHuman Speech2Face) runs
// only in the editor, so this reads the sound itself, the way a lip reader would: how loud it is, whether it is voiced,
// where its first two formants sit (how open the jaw is and how round or spread the lips are), hiss for s and sh,
// and the short silences of p, b and m, where the lips close. The mouth shapes are ARKit's, so they drive every face
// mode (our own ARKit shapes, MetaHuman's face shapes and MetaHuman's full rig).

// The mouth shapes, ARKit's names without Left/Right (Unreal sets both sides).
enum class LipCurve : std::uint8_t {
    JawOpen,
    MouthClose,
    MouthFunnel,
    MouthPucker,
    MouthStretch,
    MouthSmile,
    MouthPress,
    MouthLowerDown,
    MouthUpperUp,
    MouthRollLower,
    MouthRollUpper,
    Count,
};
inline constexpr int kLipCurves = static_cast<int>(LipCurve::Count);

// ARKit's curve names, `Left`/`Right` appended where `lipCurveSided` says so.
COLONY_API const char* lipCurveName(LipCurve c);
COLONY_API bool lipCurveSided(LipCurve c);

// What a lip reader sees in one moment of sound (kept for tests and tuning).
struct LipFrame {
    float loudDb = -99.0f;  // loudness against the clip's loud parts (0: as loud as its loudest 5%)
    float voiced = 0.0f;    // 0..1, how strongly it has a pitch
    float hiss = 0.0f;      // 0..1, share of the sound above 2.5 kHz
    float hissHz = 0.0f;    // where that hiss is centred
    float f1 = 0.0f;        // first formant, Hz (0: none found)
    float f2 = 0.0f;        // second formant, Hz
};

struct LipTrack {
    float frameSeconds = 0.01f;
    std::vector<float> values;  // frames x kLipCurves, 0..1
    std::vector<LipFrame> seen;

    int frames() const { return static_cast<int>(values.size() / kLipCurves); }
    float seconds() const { return static_cast<float>(frames()) * frameSeconds; }
    // The curves at a time into the clip (eased between frames); all 0 before it and after it.
    COLONY_API void at(float atSeconds, float out[kLipCurves]) const;
    // How much the mouth is speaking then, 0..1 (how far the track's mouth replaces the face's own mouth).
    COLONY_API float activity(float atSeconds) const;
};

// Reads a clip: 16-bit samples, interleaved when it has more than one channel.
COLONY_API LipTrack readLipSync(const std::int16_t* samples, std::size_t sampleCount, int channels, int sampleRate);

}  // namespace colony
