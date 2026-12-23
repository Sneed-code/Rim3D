#include "ColonySim/LipSync.h"

#include <algorithm>
#include <cmath>
#include <complex>

namespace colony {

namespace {

constexpr float kLipPi = 3.14159265358979f;
constexpr float kLipHop = 0.01f;       // seconds between frames
constexpr float kLipWindow = 0.025f;   // seconds of sound each frame looks at
constexpr float kLipLpcRate = 11025.0f;  // formants are read from the sound brought down to about this rate
constexpr int kLipLpcOrder = 12;
constexpr float kLipLead = 0.03f;      // the lips move this far ahead of the sound they make

float lipSmooth(float edge0, float edge1, float x) {
    const float t = std::clamp((x - edge0) / (edge1 - edge0), 0.0f, 1.0f);
    return t * t * (3.0f - 2.0f * t);
}

// In-place radix-2 FFT (size a power of two).
void lipFft(std::vector<std::complex<float>>& a) {
    const std::size_t n = a.size();
    for (std::size_t i = 1, j = 0; i < n; ++i) {
        std::size_t bit = n >> 1;
        for (; j & bit; bit >>= 1) {
            j ^= bit;
        }
        j ^= bit;
        if (i < j) {
            std::swap(a[i], a[j]);
        }
    }
    for (std::size_t len = 2; len <= n; len <<= 1) {
        const float ang = -2.0f * kLipPi / static_cast<float>(len);
        const std::complex<float> wl(std::cos(ang), std::sin(ang));
        for (std::size_t i = 0; i < n; i += len) {
            std::complex<float> w(1.0f, 0.0f);
            for (std::size_t k = 0; k < len / 2; ++k) {
                const std::complex<float> u = a[i + k];
                const std::complex<float> v = a[i + k + len / 2] * w;
                a[i + k] = u + v;
                a[i + k + len / 2] = u - v;
                w *= wl;
            }
        }
    }
}

// Linear prediction coefficients a[1..order] (a[0] = 1) by Levinson-Durbin; false when the frame is silent.
bool lipLpc(const std::vector<float>& r, int order, std::vector<double>& a) {
    a.assign(static_cast<std::size_t>(order) + 1, 0.0);
    a[0] = 1.0;
    double err = r[0];
    if (err <= 1e-9) {
        return false;
    }
    std::vector<double> prev;
    for (int i = 1; i <= order; ++i) {
        double acc = r[static_cast<std::size_t>(i)];
        for (int j = 1; j < i; ++j) {
            acc += a[static_cast<std::size_t>(j)] * r[static_cast<std::size_t>(i - j)];
        }
        const double k = -acc / err;
        prev = a;
        for (int j = 1; j < i; ++j) {
            a[static_cast<std::size_t>(j)] = prev[static_cast<std::size_t>(j)] + k * prev[static_cast<std::size_t>(i - j)];
        }
        a[static_cast<std::size_t>(i)] = k;
        err *= 1.0 - k * k;
        if (err <= 1e-12) {
            return false;
        }
    }
    return true;
}

// The first two formants from the predictor's roots (Durand-Kerner): resonances sharper than 500 Hz above 180 Hz.
void lipFormants(const std::vector<double>& a, float rate, float& f1, float& f2) {
    const int n = static_cast<int>(a.size()) - 1;
    std::vector<std::complex<double>> z(static_cast<std::size_t>(n));
    const std::complex<double> seed(0.4, 0.9);
    std::complex<double> p(1.0, 0.0);
    for (auto& root : z) {
        root = p;
        p *= seed;
    }
    for (int iter = 0; iter < 80; ++iter) {
        double moved = 0.0;
        for (int i = 0; i < n; ++i) {
            std::complex<double> num(1.0, 0.0);
            for (int k = 1; k <= n; ++k) {
                num = num * z[static_cast<std::size_t>(i)] + a[static_cast<std::size_t>(k)];
            }
            std::complex<double> den(1.0, 0.0);
            for (int j = 0; j < n; ++j) {
                if (j != i) {
                    den *= z[static_cast<std::size_t>(i)] - z[static_cast<std::size_t>(j)];
                }
            }
            if (std::abs(den) < 1e-14) {
                continue;
            }
            const std::complex<double> step = num / den;
            z[static_cast<std::size_t>(i)] -= step;
            moved = std::max(moved, std::abs(step));
        }
        if (moved < 1e-9) {
            break;
        }
    }
    std::vector<float> found;
    for (const auto& root : z) {
        if (root.imag() <= 0.0) {
            continue;
        }
        const double mag = std::abs(root);
        const float hz = static_cast<float>(std::arg(root) * rate / (2.0 * 3.14159265358979));
        const float bw = mag > 0.0 ? static_cast<float>(-std::log(mag) * rate / 3.14159265358979) : 99999.0f;
        if (hz > 180.0f && hz < rate * 0.5f - 150.0f && bw < 500.0f) {
            found.push_back(hz);
        }
    }
    std::sort(found.begin(), found.end());
    f1 = found.size() > 0 ? found[0] : 0.0f;
    f2 = found.size() > 1 ? found[1] : 0.0f;
}

float lipMedian(std::vector<float> v, float fallback) {
    if (v.empty()) {
        return fallback;
    }
    std::nth_element(v.begin(), v.begin() + static_cast<std::ptrdiff_t>(v.size() / 2), v.end());
    return v[v.size() / 2];
}

// Eases a curve both ways in time (no lag): `rise` and `fall` are time constants in seconds.
void lipEase(std::vector<float>& values, int frames, int c, float rise, float fall) {
    const float up = 1.0f - std::exp(-kLipHop / rise);
    const float down = 1.0f - std::exp(-kLipHop / fall);
    const auto at = [&](int f) -> float& { return values[static_cast<std::size_t>(f) * kLipCurves + static_cast<std::size_t>(c)]; };
    std::vector<float> fwd(static_cast<std::size_t>(frames));
    float s = 0.0f;
    for (int f = 0; f < frames; ++f) {
        const float x = at(f);
        s += (x - s) * (x > s ? up : down);
        fwd[static_cast<std::size_t>(f)] = s;
    }
    s = 0.0f;
    for (int f = frames - 1; f >= 0; --f) {
        const float x = at(f);
        // Backwards, a rise is the mouth getting there early, so it eases in with `rise` too.
        s += (x - s) * (x > s ? up : down);
        at(f) = 0.5f * (fwd[static_cast<std::size_t>(f)] + s);
    }
}

}  // namespace

const char* lipCurveName(LipCurve c) {
    switch (c) {
        case LipCurve::JawOpen: return "jawOpen";
        case LipCurve::MouthClose: return "mouthClose";
        case LipCurve::MouthFunnel: return "mouthFunnel";
        case LipCurve::MouthPucker: return "mouthPucker";
        case LipCurve::MouthStretch: return "mouthStretch";
        case LipCurve::MouthSmile: return "mouthSmile";
        case LipCurve::MouthPress: return "mouthPress";
        case LipCurve::MouthLowerDown: return "mouthLowerDown";
        case LipCurve::MouthUpperUp: return "mouthUpperUp";
        case LipCurve::MouthRollLower: return "mouthRollLower";
        case LipCurve::MouthRollUpper: return "mouthRollUpper";
        case LipCurve::Count: break;
    }
    return "";
}

bool lipCurveSided(LipCurve c) {
    switch (c) {
        case LipCurve::MouthStretch:
        case LipCurve::MouthSmile:
        case LipCurve::MouthPress:
        case LipCurve::MouthLowerDown:
        case LipCurve::MouthUpperUp:
            return true;
        default:
            return false;
    }
}

void LipTrack::at(float atSeconds, float out[kLipCurves]) const {
    std::fill(out, out + kLipCurves, 0.0f);
    const int n = frames();
    const float pos = (atSeconds + kLipLead) / frameSeconds;
    if (n == 0 || pos < 0.0f || pos > static_cast<float>(n - 1)) {
        return;
    }
    const int f0 = static_cast<int>(pos);
    const int f1 = std::min(f0 + 1, n - 1);
    const float t = pos - static_cast<float>(f0);
    for (int c = 0; c < kLipCurves; ++c) {
        const float a = values[static_cast<std::size_t>(f0) * kLipCurves + static_cast<std::size_t>(c)];
        const float b = values[static_cast<std::size_t>(f1) * kLipCurves + static_cast<std::size_t>(c)];
        out[c] = a + (b - a) * t;
    }
}

float LipTrack::activity(float atSeconds) const {
    const float lead = 0.15f;  // the face's own mouth hands over a little before the first sound and after the last
    if (frames() == 0 || atSeconds < -lead || atSeconds > this->seconds() + lead) {
        return 0.0f;
    }
    const float in = lipSmooth(-lead, 0.0f, atSeconds);
    const float out = 1.0f - lipSmooth(this->seconds(), this->seconds() + lead, atSeconds);
    return std::min(in, out);
}

LipTrack readLipSync(const std::int16_t* samples, std::size_t sampleCount, int channels, int sampleRate) {
    LipTrack track;
    track.frameSeconds = kLipHop;
    if (!samples || channels <= 0 || sampleRate < 4000 || sampleCount < static_cast<std::size_t>(channels)) {
        return track;
    }
    // Mono.
    const std::size_t count = sampleCount / static_cast<std::size_t>(channels);
    std::vector<float> mono(count);
    for (std::size_t i = 0; i < count; ++i) {
        float sum = 0.0f;
        for (int ch = 0; ch < channels; ++ch) {
            sum += static_cast<float>(samples[i * static_cast<std::size_t>(channels) + static_cast<std::size_t>(ch)]);
        }
        mono[i] = sum / (32768.0f * static_cast<float>(channels));
    }
    const float rate = static_cast<float>(sampleRate);

    // Brought down to about 11 kHz for the formants (windowed-sinc low-pass first).
    const int decimate = std::max(1, static_cast<int>(std::lround(rate / kLipLpcRate)));
    const float lowRate = rate / static_cast<float>(decimate);
    std::vector<float> low;
    if (decimate == 1) {
        low = mono;
    } else {
        const int half = 8 * decimate;
        std::vector<float> taps(static_cast<std::size_t>(2 * half + 1));
        const float cut = 0.45f / static_cast<float>(decimate);
        float tapSum = 0.0f;
        for (int k = -half; k <= half; ++k) {
            const float x = static_cast<float>(k);
            const float sinc = k == 0 ? 2.0f * cut : std::sin(2.0f * kLipPi * cut * x) / (kLipPi * x);
            const float window = 0.54f + 0.46f * std::cos(kLipPi * x / static_cast<float>(half));
            taps[static_cast<std::size_t>(k + half)] = sinc * window;
            tapSum += sinc * window;
        }
        low.resize(count / static_cast<std::size_t>(decimate));
        for (std::size_t o = 0; o < low.size(); ++o) {
            const std::ptrdiff_t centre = static_cast<std::ptrdiff_t>(o) * decimate;
            float acc = 0.0f;
            for (int k = -half; k <= half; ++k) {
                const std::ptrdiff_t i = centre + k;
                if (i >= 0 && i < static_cast<std::ptrdiff_t>(count)) {
                    acc += taps[static_cast<std::size_t>(k + half)] * mono[static_cast<std::size_t>(i)];
                }
            }
            low[o] = acc / tapSum;
        }
    }

    const int frames = static_cast<int>(static_cast<float>(count) / rate / kLipHop) + 1;
    std::size_t fftSize = 1;
    while (static_cast<float>(fftSize) < kLipWindow * rate) {
        fftSize <<= 1;
    }
    const int lowWindow = static_cast<int>(kLipWindow * lowRate);
    const int lagMin = static_cast<int>(lowRate / 400.0f);
    const int lagMax = std::min(lowWindow - 2, static_cast<int>(lowRate / 80.0f));
    std::vector<std::complex<float>> spectrum(fftSize);
    std::vector<float> frame(static_cast<std::size_t>(lowWindow));
    std::vector<float> rms(static_cast<std::size_t>(frames));
    std::vector<float> autoc(kLipLpcOrder + 1);
    std::vector<double> lpc;
    track.seen.resize(static_cast<std::size_t>(frames));

    for (int f = 0; f < frames; ++f) {
        LipFrame& seen = track.seen[static_cast<std::size_t>(f)];
        const float centre = static_cast<float>(f) * kLipHop;
        // Spectrum at the full rate: loudness and hiss.
        const std::ptrdiff_t start = static_cast<std::ptrdiff_t>(centre * rate) - static_cast<std::ptrdiff_t>(fftSize / 2);
        double energy = 0.0;
        for (std::size_t i = 0; i < fftSize; ++i) {
            const std::ptrdiff_t s = start + static_cast<std::ptrdiff_t>(i);
            const float x = s >= 0 && s < static_cast<std::ptrdiff_t>(count) ? mono[static_cast<std::size_t>(s)] : 0.0f;
            const float w = 0.5f - 0.5f * std::cos(2.0f * kLipPi * static_cast<float>(i) / static_cast<float>(fftSize - 1));
            spectrum[i] = std::complex<float>(x * w, 0.0f);
            energy += static_cast<double>(x) * x;
        }
        rms[static_cast<std::size_t>(f)] = static_cast<float>(std::sqrt(energy / static_cast<double>(fftSize)));
        lipFft(spectrum);
        double total = 0.0;
        double high = 0.0;
        double highHz = 0.0;
        for (std::size_t k = 1; k < fftSize / 2; ++k) {
            const double power = std::norm(spectrum[k]);
            const double hz = static_cast<double>(k) * rate / static_cast<double>(fftSize);
            if (hz < 80.0) {
                continue;
            }
            total += power;
            if (hz > 2500.0) {
                high += power;
                highHz += power * hz;
            }
        }
        seen.hiss = total > 0.0 ? static_cast<float>(high / total) : 0.0f;
        seen.hissHz = high > 0.0 ? static_cast<float>(highHz / high) : 0.0f;

        // At the low rate: pitch (voicing) and formants.
        const std::ptrdiff_t lowStart = static_cast<std::ptrdiff_t>(centre * lowRate) - lowWindow / 2;
        for (int i = 0; i < lowWindow; ++i) {
            const std::ptrdiff_t s = lowStart + i;
            frame[static_cast<std::size_t>(i)] = s >= 0 && s < static_cast<std::ptrdiff_t>(low.size()) ? low[static_cast<std::size_t>(s)] : 0.0f;
        }
        double r0 = 0.0;
        for (float x : frame) {
            r0 += static_cast<double>(x) * x;
        }
        float best = 0.0f;
        if (r0 > 1e-10) {
            for (int lag = lagMin; lag <= lagMax; ++lag) {
                double acc = 0.0;
                double e1 = 0.0;
                double e2 = 0.0;
                for (int i = 0; i + lag < lowWindow; ++i) {
                    const double x = frame[static_cast<std::size_t>(i)];
                    const double y = frame[static_cast<std::size_t>(i + lag)];
                    acc += x * y;
                    e1 += x * x;
                    e2 += y * y;
                }
                if (e1 > 0.0 && e2 > 0.0) {
                    best = std::max(best, static_cast<float>(acc / std::sqrt(e1 * e2)));
                }
            }
        }
        seen.voiced = lipSmooth(0.35f, 0.7f, best);
        // Pre-emphasis and a Hamming window, then the predictor.
        for (int i = lowWindow - 1; i > 0; --i) {
            frame[static_cast<std::size_t>(i)] -= 0.97f * frame[static_cast<std::size_t>(i - 1)];
        }
        for (int i = 0; i < lowWindow; ++i) {
            frame[static_cast<std::size_t>(i)] *= 0.54f - 0.46f * std::cos(2.0f * kLipPi * static_cast<float>(i) / static_cast<float>(lowWindow - 1));
        }
        for (int lag = 0; lag <= kLipLpcOrder; ++lag) {
            double acc = 0.0;
            for (int i = 0; i + lag < lowWindow; ++i) {
                acc += static_cast<double>(frame[static_cast<std::size_t>(i)]) * frame[static_cast<std::size_t>(i + lag)];
            }
            // A slight lag window, so a single strong harmonic does not pass for a formant.
            const float g = 2.0f * kLipPi * 60.0f * static_cast<float>(lag) / lowRate;
            autoc[static_cast<std::size_t>(lag)] = static_cast<float>(acc) * std::exp(-0.5f * g * g);
        }
        autoc[0] *= 1.0001f;
        if (seen.voiced > 0.3f && lipLpc(autoc, kLipLpcOrder, lpc)) {
            lipFormants(lpc, lowRate, seen.f1, seen.f2);
        }
    }

    // Loudness against the clip's loud parts.
    std::vector<float> sorted = rms;
    std::sort(sorted.begin(), sorted.end());
    const float loudRef = std::max(sorted[static_cast<std::size_t>(0.95f * static_cast<float>(sorted.size() - 1))], 1e-4f);
    for (int f = 0; f < frames; ++f) {
        const float r = rms[static_cast<std::size_t>(f)];
        track.seen[static_cast<std::size_t>(f)].loudDb = r > 1e-7f ? 20.0f * std::log10(r / loudRef) : -99.0f;
    }

    // The speaker's own formant range (a woman's sit about 15% higher than a man's), within limits so a clip of one
    // vowel (a scream) is not read as the middle of the range.
    std::vector<float> f1s;
    std::vector<float> f2s;
    for (const LipFrame& seen : track.seen) {
        if (seen.voiced > 0.5f && seen.loudDb > -20.0f && seen.f1 > 0.0f && seen.f2 > 0.0f) {
            f1s.push_back(seen.f1);
            f2s.push_back(seen.f2);
        }
    }
    const float scale1 = std::clamp(520.0f / lipMedian(f1s, 520.0f), 0.85f, 1.2f);
    const float scale2 = std::clamp(1550.0f / lipMedian(f2s, 1550.0f), 0.85f, 1.2f);

    // The room's own noise (the quietest tenth) sets where speech starts, so a hissy recording does not keep the
    // mouth moving between words.
    std::vector<float> dbs;
    for (const LipFrame& seen : track.seen) {
        dbs.push_back(seen.loudDb);
    }
    std::sort(dbs.begin(), dbs.end());
    const float floorDb = std::max(dbs[dbs.size() / 10], -70.0f);
    const float speechFrom = std::clamp(floorDb + 6.0f, -42.0f, -24.0f);

    track.values.assign(static_cast<std::size_t>(frames) * kLipCurves, 0.0f);
    std::vector<float> closure(static_cast<std::size_t>(frames), 0.0f);
    std::vector<float> speech(static_cast<std::size_t>(frames), 0.0f);
    for (int f = 0; f < frames; ++f) {
        speech[static_cast<std::size_t>(f)] = lipSmooth(speechFrom, speechFrom + 16.0f, track.seen[static_cast<std::size_t>(f)].loudDb);
    }
    // Lips shut for p, b and m. Candidates: a dip of 20 to 200 ms at least 15 dB under the speech on both sides of
    // it (within 200 ms) that is not hiss (s, f and sh are dips too, but noisy): the near-silent hold of p and b, or
    // a nasal hum (m, n, ng: voiced, quiet, no hiss, the first formant very low). Which of them are the lips (p, b, m)
    // and not the tongue (t, d, n, k, g, ng) shows in the vowels beside them: the second formant bends down into a
    // lip closure and rises out of it.
    const int reach = static_cast<int>(0.2f / kLipHop);
    const auto dbAt = [&track](int f) { return track.seen[static_cast<std::size_t>(f)].loudDb; };
    std::vector<char> dip(static_cast<std::size_t>(frames), 0);
    for (int f = 0; f < frames; ++f) {
        float before = -99.0f;
        float after = -99.0f;
        for (int k = std::max(0, f - reach); k < f; ++k) {
            before = std::max(before, dbAt(k));
        }
        for (int k = f + 1; k <= std::min(frames - 1, f + reach); ++k) {
            after = std::max(after, dbAt(k));
        }
        const LipFrame& seen = track.seen[static_cast<std::size_t>(f)];
        const bool hiss = seen.loudDb > floorDb + 10.0f && (seen.hiss > 0.4f || (seen.voiced < 0.5f && seen.hiss > 0.2f));
        const bool sides = before > speechFrom + 12.0f && after > speechFrom + 12.0f;
        const bool hold = !hiss && seen.loudDb < std::min(before, after) - 15.0f;
        const bool hum = seen.voiced > 0.8f && seen.hiss < 0.05f && seen.f1 > 0.0f && seen.f1 < 290.0f &&
                         seen.loudDb < std::max(before, after) - 6.0f;
        dip[static_cast<std::size_t>(f)] = sides && (hold || hum) ? 1 : 0;
    }
    // The second formant's bend at the edge of a vowel next to frame `edge`, going `dir` (+1 into the vowel after,
    // -1 back into the vowel before): positive when it rises away from the closure. 0 when there is no vowel there.
    const auto bend = [&track, frames](int edge, int dir, bool& found) {
        found = false;
        float edgeF2 = 0.0f;
        int edgeCount = 0;
        float steadyF2 = 0.0f;
        int steadyCount = 0;
        for (int k = 0; k < 12; ++k) {
            const int f = edge + dir * k;
            if (f < 0 || f >= frames) {
                break;
            }
            const LipFrame& seen = track.seen[static_cast<std::size_t>(f)];
            if (seen.f2 <= 0.0f || seen.f1 < 290.0f) {
                if (edgeCount > 0) {
                    break;
                }
                continue;
            }
            if (edgeCount < 2) {
                edgeF2 += seen.f2;
                ++edgeCount;
            } else if (k >= 5) {
                steadyF2 += seen.f2;
                ++steadyCount;
            }
        }
        if (edgeCount < 2 || steadyCount < 2) {
            return 0.0f;
        }
        found = true;
        return steadyF2 / static_cast<float>(steadyCount) - edgeF2 / static_cast<float>(edgeCount);
    };
    for (int f = 0; f < frames;) {
        if (!dip[static_cast<std::size_t>(f)]) {
            ++f;
            continue;
        }
        int end = f;
        while (end < frames && dip[static_cast<std::size_t>(end)]) {
            ++end;
        }
        // A pause after s or sh longer than a stop is a breath, not the lips.
        int hissBefore = 0;
        for (int k = std::max(0, f - 3); k < f; ++k) {
            hissBefore += track.seen[static_cast<std::size_t>(k)].hiss > 0.3f ? 1 : 0;
        }
        const float gap = static_cast<float>(end - f) * kLipHop;
        if (gap >= 0.02f && gap <= (hissBefore >= 2 ? 0.12f : 0.2f)) {
            bool foundAfter = false;
            bool foundBefore = false;
            const float after = bend(end, 1, foundAfter);
            const float before = bend(f - 1, -1, foundBefore);
            const int sides = (foundAfter ? 1 : 0) + (foundBefore ? 1 : 0);
            const float rise = sides > 0 ? (after + before) / static_cast<float>(sides) : 0.0f;
            // Lips for sure: 1; the tongue's closures still bring the lips most of the way (the jaw comes up).
            const float lips = sides > 0 ? 0.35f + 0.65f * lipSmooth(-60.0f, 120.0f, rise) : 0.7f;
            for (int g = f; g < end; ++g) {
                closure[static_cast<std::size_t>(g)] = lips;
            }
        }
        f = end;
    }

    auto& v = track.values;
    const auto put = [&v](int f, LipCurve c, float x) {
        float& slot = v[static_cast<std::size_t>(f) * kLipCurves + static_cast<std::size_t>(c)];
        slot = std::max(slot, std::clamp(x, 0.0f, 1.0f));
    };
    for (int f = 0; f < frames; ++f) {
        const LipFrame& seen = track.seen[static_cast<std::size_t>(f)];
        const float on = speech[static_cast<std::size_t>(f)];
        if (closure[static_cast<std::size_t>(f)] > 0.0f) {
            continue;  // laid on after the easing, below
        }
        if (on <= 0.0f) {
            continue;
        }
        const float loud = lipSmooth(speechFrom + 8.0f, -3.0f, seen.loudDb);
        const float vowel = seen.voiced * on;
        // Hiss: s and z spread with the teeth together; sh, ch and j pushed forward and rounded; f, v and th soft and
        // low (the lower lip tucks under the upper teeth).
        const float fric = on * (1.0f - seen.voiced) * lipSmooth(0.25f, 0.6f, seen.hiss);
        if (fric > 0.0f) {
            const float sibilant = lipSmooth(3800.0f, 5200.0f, seen.hissHz) * lipSmooth(0.45f, 0.75f, seen.hiss);
            const float shush = (1.0f - lipSmooth(3800.0f, 5200.0f, seen.hissHz)) * lipSmooth(0.45f, 0.7f, seen.hiss);
            const float soft = std::max(0.0f, 1.0f - sibilant - shush);
            put(f, LipCurve::JawOpen, fric * 0.07f);
            put(f, LipCurve::MouthStretch, fric * sibilant * 0.4f);
            put(f, LipCurve::MouthSmile, fric * sibilant * 0.12f);
            put(f, LipCurve::MouthLowerDown, fric * (sibilant * 0.25f + shush * 0.2f));
            put(f, LipCurve::MouthUpperUp, fric * (sibilant * 0.25f + shush * 0.2f + soft * 0.3f));
            put(f, LipCurve::MouthFunnel, fric * shush * 0.55f);
            put(f, LipCurve::MouthPucker, fric * shush * 0.3f);
            put(f, LipCurve::MouthRollLower, fric * soft * 0.5f);
        }
        if (vowel <= 0.0f) {
            continue;
        }
        // Vowels: the first formant opens the jaw, the second spreads (high) or rounds (low) the lips. Without formants
        // (a hum, a scream too high to read) loudness alone opens it.
        float open = 0.35f * loud;
        float round = 0.0f;
        float spread = 0.0f;
        if (seen.f1 > 0.0f && seen.f2 > 0.0f) {
            const float f1 = seen.f1 * scale1;
            const float f2 = seen.f2 * scale2;
            const float byF1 = lipSmooth(280.0f, 820.0f, f1);
            open = 0.55f * byF1 + 0.45f * loud;
            round = 1.0f - lipSmooth(850.0f, 1350.0f, f2);
            spread = lipSmooth(1600.0f, 2200.0f, f2);
        }
        open *= vowel;
        put(f, LipCurve::JawOpen, 0.08f + 0.62f * open);
        put(f, LipCurve::MouthLowerDown, 0.35f * open * (1.0f - round));
        put(f, LipCurve::MouthUpperUp, 0.15f * open * (1.0f - round));
        put(f, LipCurve::MouthFunnel, vowel * round * (0.25f + 0.5f * open));
        put(f, LipCurve::MouthPucker, vowel * round * 0.75f * (1.0f - open));
        put(f, LipCurve::MouthStretch, vowel * spread * 0.45f);
        put(f, LipCurve::MouthSmile, vowel * spread * 0.18f);
    }
    // Movement: the jaw and lips take 30 to 60 ms to get somewhere; closing for p, b, m is quick and full.
    for (int c = 0; c < kLipCurves; ++c) {
        const LipCurve curve = static_cast<LipCurve>(c);
        lipEase(v, frames, c, curve == LipCurve::JawOpen ? 0.04f : 0.035f, 0.06f);
    }
    // The lips shut for p, b, m: quick and full (eased far less than the rest, and a frame early and late, so a short
    // stop still meets), the jaw comes up, and mouthClose, which shuts the lips over whatever jaw is left, is sized to
    // that jaw so the lips meet, not pass. Part way where it is more likely the tongue (t, d, n, k, g).
    std::vector<float> shut(static_cast<std::size_t>(frames), 0.0f);
    for (int f = 0; f < frames; ++f) {
        float c = closure[static_cast<std::size_t>(f)];
        if (f > 0) {
            c = std::max(c, closure[static_cast<std::size_t>(f - 1)]);
        }
        if (f + 1 < frames) {
            c = std::max(c, closure[static_cast<std::size_t>(f + 1)]);
        }
        shut[static_cast<std::size_t>(f)] = c;
    }
    {
        const float up = 1.0f - std::exp(-kLipHop / 0.012f);
        const float down = 1.0f - std::exp(-kLipHop / 0.02f);
        std::vector<float> fwd(shut.size());
        float e = 0.0f;
        for (std::size_t f = 0; f < shut.size(); ++f) {
            e += (shut[f] - e) * (shut[f] > e ? up : down);
            fwd[f] = e;
        }
        e = 0.0f;
        for (std::size_t f = shut.size(); f-- > 0;) {
            e += (shut[f] - e) * (shut[f] > e ? up : down);
            shut[f] = std::max(fwd[f], e);
        }
    }
    for (int f = 0; f < frames; ++f) {
        float* row = &v[static_cast<std::size_t>(f) * kLipCurves];
        const float c = shut[static_cast<std::size_t>(f)];
        float& jaw = row[static_cast<int>(LipCurve::JawOpen)];
        jaw *= 1.0f - 0.6f * c;
        row[static_cast<int>(LipCurve::MouthClose)] = std::clamp(c * jaw, 0.0f, 1.0f);
        row[static_cast<int>(LipCurve::MouthPress)] = std::max(row[static_cast<int>(LipCurve::MouthPress)], 0.4f * c * c);
        row[static_cast<int>(LipCurve::MouthRollLower)] = std::max(row[static_cast<int>(LipCurve::MouthRollLower)], 0.15f * c);
        row[static_cast<int>(LipCurve::MouthRollUpper)] = std::max(row[static_cast<int>(LipCurve::MouthRollUpper)], 0.1f * c);
        row[static_cast<int>(LipCurve::MouthLowerDown)] *= 1.0f - c;
        row[static_cast<int>(LipCurve::MouthUpperUp)] *= 1.0f - c;
    }
    return track;
}

}  // namespace colony
