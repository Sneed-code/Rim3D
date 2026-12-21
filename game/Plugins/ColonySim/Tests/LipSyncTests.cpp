#include "doctest.h"

#include "ColonySim/LipSync.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <string>
#include <vector>

using colony::kLipCurves;
using colony::LipCurve;
using colony::LipTrack;
using colony::readLipSync;

namespace {

constexpr int kLipTestRate = 44100;

// Appends a synthetic vowel: a 120 Hz pulse train through three resonators (the formants).
void lipTestVowel(std::vector<float>& out, float seconds, float f1, float f2, float gain = 1.0f) {
    const std::size_t from = out.size();
    const int n = static_cast<int>(seconds * kLipTestRate);
    const float formants[3] = {f1, f2, 2600.0f};
    float y1[3] = {};
    float y2[3] = {};
    const double period = kLipTestRate / 120.0;
    double next = 0.0;
    for (int i = 0; i < n; ++i) {
        float x = 0.0f;
        if (i >= next) {
            x = 1.0f;
            next += period;
        }
        for (int k = 0; k < 3; ++k) {
            const double bw = 80.0;
            const double r = std::exp(-3.14159265358979 * bw / kLipTestRate);
            const double c = 2.0 * r * std::cos(2.0 * 3.14159265358979 * formants[k] / kLipTestRate);
            const float y = static_cast<float>((1.0 - r) * x + c * y1[k] - r * r * y2[k]);
            y2[k] = y1[k];
            y1[k] = y;
            x = y;
        }
        out.push_back(x);
    }
    // Peak `gain`.
    float peak = 1e-9f;
    for (std::size_t i = from; i < out.size(); ++i) {
        peak = std::max(peak, std::fabs(out[i]));
    }
    for (std::size_t i = from; i < out.size(); ++i) {
        out[i] *= gain / peak;
    }
}

void lipTestSilence(std::vector<float>& out, float seconds) {
    out.insert(out.end(), static_cast<std::size_t>(seconds * kLipTestRate), 0.0f);
}

// Appends hiss: white noise, high-passed (s-like).
void lipTestHiss(std::vector<float>& out, float seconds, float gain) {
    std::uint32_t state = 12345u;
    float last = 0.0f;
    const int n = static_cast<int>(seconds * kLipTestRate);
    for (int i = 0; i < n; ++i) {
        state = state * 1664525u + 1013904223u;
        const float white = static_cast<float>(state >> 8) / static_cast<float>(1u << 24) * 2.0f - 1.0f;
        out.push_back((white - last) * gain);
        last = white;
    }
}

LipTrack lipTestRead(const std::vector<float>& signal, int channels = 1) {
    float peak = 1e-6f;
    for (float x : signal) {
        peak = std::max(peak, std::fabs(x));
    }
    std::vector<std::int16_t> pcm;
    for (float x : signal) {
        const auto s = static_cast<std::int16_t>(std::lround(x / peak * 20000.0f));
        for (int ch = 0; ch < channels; ++ch) {
            pcm.push_back(s);
        }
    }
    return readLipSync(pcm.data(), pcm.size(), channels, kLipTestRate);
}

float lipTestAt(const LipTrack& track, float seconds, LipCurve c) {
    float out[kLipCurves];
    track.at(seconds, out);
    return out[static_cast<int>(c)];
}

}  // namespace

TEST_CASE("lip sync: silence leaves the mouth alone") {
    std::vector<float> signal;
    lipTestSilence(signal, 1.0f);
    const LipTrack track = lipTestRead(signal);
    CHECK(track.frames() >= 99);
    CHECK(track.frames() <= 102);
    for (float v : track.values) {
        CHECK(v == doctest::Approx(0.0f));
    }
}

TEST_CASE("lip sync: bad input gives an empty track") {
    const std::int16_t one = 0;
    CHECK(readLipSync(nullptr, 100, 1, kLipTestRate).frames() == 0);
    CHECK(readLipSync(&one, 1, 1, 0).frames() == 0);
    CHECK(readLipSync(&one, 1, 2, kLipTestRate).frames() == 0);
}

TEST_CASE("lip sync: formants are read from vowels") {
    std::vector<float> signal;
    lipTestSilence(signal, 0.2f);
    lipTestVowel(signal, 0.5f, 750.0f, 1200.0f);
    lipTestSilence(signal, 0.2f);
    const LipTrack track = lipTestRead(signal);
    const colony::LipFrame& mid = track.seen[45];
    CHECK(mid.voiced > 0.9f);
    CHECK(mid.f1 == doctest::Approx(750.0f).epsilon(0.15));
    CHECK(mid.f2 == doctest::Approx(1200.0f).epsilon(0.15));
    CHECK(mid.loudDb > -3.0f);
}

TEST_CASE("lip sync: open, spread and round vowels shape the mouth") {
    const auto vowel = [](float f1, float f2) {
        std::vector<float> signal;
        lipTestSilence(signal, 0.2f);
        // A quieter neighbour so the clip's loudness reference is not the vowel alone.
        lipTestVowel(signal, 0.3f, 500.0f, 1500.0f, 0.5f);
        lipTestVowel(signal, 0.5f, f1, f2);
        lipTestSilence(signal, 0.2f);
        return lipTestRead(signal);
    };
    const LipTrack a = vowel(750.0f, 1200.0f);
    const LipTrack i = vowel(280.0f, 2300.0f);
    const LipTrack u = vowel(300.0f, 800.0f);
    const float t = 0.75f;
    CHECK(lipTestAt(a, t, LipCurve::JawOpen) > lipTestAt(i, t, LipCurve::JawOpen) + 0.1f);
    CHECK(lipTestAt(a, t, LipCurve::JawOpen) > lipTestAt(u, t, LipCurve::JawOpen) + 0.1f);
    CHECK(lipTestAt(i, t, LipCurve::MouthStretch) > 0.2f);
    CHECK(lipTestAt(i, t, LipCurve::MouthStretch) > lipTestAt(i, t, LipCurve::MouthFunnel));
    CHECK(lipTestAt(u, t, LipCurve::MouthPucker) > 0.2f);
    CHECK(lipTestAt(u, t, LipCurve::MouthPucker) > lipTestAt(u, t, LipCurve::MouthStretch) + 0.1f);
    CHECK(lipTestAt(a, t, LipCurve::MouthPucker) < 0.1f);
    for (const LipTrack* track : {&a, &i, &u}) {
        for (float x : track->values) {
            CHECK(x >= 0.0f);
            CHECK(x <= 1.0f);
        }
    }
}

TEST_CASE("lip sync: a short stop between vowels shuts the lips, a long pause does not") {
    const auto gapped = [](float gap) {
        std::vector<float> signal;
        lipTestSilence(signal, 0.2f);
        lipTestVowel(signal, 0.3f, 700.0f, 1300.0f);
        lipTestSilence(signal, gap);
        lipTestVowel(signal, 0.3f, 700.0f, 1300.0f);
        lipTestSilence(signal, 0.2f);
        return lipTestRead(signal);
    };
    const LipTrack stop = gapped(0.08f);
    // The middle of the gap, less the lips' lead on the sound.
    const float mid = 0.2f + 0.3f + 0.04f - 0.03f;
    CHECK(lipTestAt(stop, mid, LipCurve::MouthPress) > 0.08f);
    // mouthClose matches what is left of the jaw (the lips meet) where the closure is likely the lips.
    CHECK(lipTestAt(stop, mid, LipCurve::MouthClose) > 0.4f * lipTestAt(stop, mid, LipCurve::JawOpen));
    CHECK(lipTestAt(stop, mid, LipCurve::JawOpen) < lipTestAt(stop, 0.35f, LipCurve::JawOpen));
    const LipTrack pause = gapped(0.6f);
    CHECK(lipTestAt(pause, 0.2f + 0.3f + 0.3f, LipCurve::MouthPress) < 0.01f);
}

TEST_CASE("lip sync: hiss shows the teeth") {
    std::vector<float> signal;
    lipTestSilence(signal, 0.2f);
    lipTestVowel(signal, 0.3f, 700.0f, 1300.0f);
    lipTestHiss(signal, 0.15f, 0.1f);
    lipTestVowel(signal, 0.3f, 700.0f, 1300.0f);
    lipTestSilence(signal, 0.2f);
    const LipTrack track = lipTestRead(signal);
    const int mid = static_cast<int>((0.2f + 0.3f + 0.075f) / track.frameSeconds);
    CHECK(track.seen[static_cast<std::size_t>(mid)].voiced < 0.3f);
    CHECK(track.seen[static_cast<std::size_t>(mid)].hiss > 0.6f);
    const float t = 0.2f + 0.3f + 0.075f;
    CHECK(lipTestAt(track, t, LipCurve::MouthStretch) > 0.1f);
    CHECK(lipTestAt(track, t, LipCurve::MouthPress) < 0.05f);
    CHECK(lipTestAt(track, t, LipCurve::JawOpen) < lipTestAt(track, 0.35f, LipCurve::JawOpen));
}

TEST_CASE("lip sync: stereo reads like mono; nothing outside the clip") {
    std::vector<float> signal;
    lipTestSilence(signal, 0.1f);
    lipTestVowel(signal, 0.4f, 700.0f, 1300.0f);
    lipTestSilence(signal, 0.1f);
    const LipTrack mono = lipTestRead(signal, 1);
    const LipTrack stereo = lipTestRead(signal, 2);
    CHECK(mono.values.size() == stereo.values.size());
    if (mono.values.size() != stereo.values.size()) {
        return;
    }
    for (std::size_t k = 0; k < mono.values.size(); ++k) {
        CHECK(mono.values[k] == doctest::Approx(stereo.values[k]).epsilon(0.01));
    }
    CHECK(lipTestAt(mono, -0.5f, LipCurve::JawOpen) == 0.0f);
    CHECK(lipTestAt(mono, mono.seconds() + 0.5f, LipCurve::JawOpen) == 0.0f);
    CHECK(lipTestAt(mono, 0.3f, LipCurve::JawOpen) > 0.2f);
    CHECK(mono.activity(-1.0f) == 0.0f);
    CHECK(mono.activity(0.3f) == doctest::Approx(1.0f));
    CHECK(mono.activity(mono.seconds() + 1.0f) == 0.0f);
    CHECK(std::string(colony::lipCurveName(LipCurve::JawOpen)) == "jawOpen");
    CHECK(colony::lipCurveSided(LipCurve::MouthSmile));
    CHECK_FALSE(colony::lipCurveSided(LipCurve::JawOpen));
}
