#include "ColonySim/BrowHairs.h"

#include "ColonySim/Random.h"

#include <algorithm>
#include <cmath>

namespace colony {

namespace {

constexpr float kBrowPi = 3.14159265f;

template <size_t N>
float browAt(const std::array<float, N>& values, float t) {
    const float at = std::clamp(t, 0.0f, 1.0f) * static_cast<float>(N - 1);
    const size_t i = std::min(static_cast<size_t>(at), N - 2);
    return values[i] + (values[i + 1] - values[i]) * (at - static_cast<float>(i));
}

// The same through uneven stops.
template <size_t N>
float browBetween(const std::array<float, N>& stops, const std::array<float, N>& values, float t) {
    if (t <= stops[0]) return values[0];
    for (size_t i = 1; i < N; ++i) {
        if (t < stops[i]) return values[i - 1] + (values[i] - values[i - 1]) * (t - stops[i - 1]) / (stops[i] - stops[i - 1]);
    }
    return values[N - 1];
}

float browGauss(Rng& rng) {
    const float u = std::max(rng.unit(), 1e-7f);
    return std::sqrt(-2.0f * std::log(u)) * std::cos(2.0f * kBrowPi * rng.unit());
}

BrowLine browLineRead(const Def& def, const std::string& key) {
    BrowLine line;
    for (size_t i = 0; i < kBrowStops; ++i) {
        line.x[i] = static_cast<float>(def.numberAt((key + ".x").c_str(), i, 0.0));
        line.y[i] = static_cast<float>(def.numberAt((key + ".y").c_str(), i, 0.0));
        line.half[i] = static_cast<float>(def.numberAt((key + ".half").c_str(), i, 0.0));
    }
    return line;
}

struct BrowCanvas {
    int size = 0;
    std::vector<float> tone;
    std::vector<float> cover;

    // One stretch of a hair, laid over what is there; finer than a texel it is fainter instead.
    void stroke(float ax, float ay, float bx, float by, float width, float strength, float light) {
        const float half = std::max(width, 1.0f) * 0.5f;
        strength *= std::min(1.0f, width);
        const int x0 = std::max(0, static_cast<int>(std::floor(std::min(ax, bx) - half - 1.0f)));
        const int x1 = std::min(size - 1, static_cast<int>(std::ceil(std::max(ax, bx) + half + 1.0f)));
        const int y0 = std::max(0, static_cast<int>(std::floor(std::min(ay, by) - half - 1.0f)));
        const int y1 = std::min(size - 1, static_cast<int>(std::ceil(std::max(ay, by) + half + 1.0f)));
        const float dx = bx - ax;
        const float dy = by - ay;
        const float along = std::max(dx * dx + dy * dy, 1e-6f);
        for (int y = y0; y <= y1; ++y) {
            for (int x = x0; x <= x1; ++x) {
                const float px = static_cast<float>(x) + 0.5f - ax;
                const float py = static_cast<float>(y) + 0.5f - ay;
                const float t = (px * dx + py * dy) / along;
                if (t < 0.0f || t >= 1.0f) continue;  // the next stretch has it
                const float ex = px - t * dx;
                const float ey = py - t * dy;
                const float a = std::clamp(half + 0.5f - std::sqrt(ex * ex + ey * ey), 0.0f, 1.0f) * strength;
                if (a <= 0.0f) continue;
                const size_t i = static_cast<size_t>(y) * static_cast<size_t>(size) + static_cast<size_t>(x);
                tone[i] = tone[i] * (1.0f - a) + light * a;
                cover[i] = 1.0f - (1.0f - cover[i]) * (1.0f - a);
            }
        }
    }
};

// One brow as it is worn: the base's line under the shape, the arch and the thickness.
BrowLine browWorn(const BrowRules& rules, bool female, const BrowLine& own, const BrowStyle& style) {
    const size_t s = female ? 0 : 1;
    BrowLine line = own;
    const float length = std::abs(own.x[kBrowStops - 1] - own.x[0]);
    BrowShape plain;
    plain.thick.fill(1.0f);
    const BrowShape& shape = rules.shapes.empty() ? plain : rules.shapes[static_cast<size_t>(style.shape)];
    for (size_t i = 0; i < kBrowStops; ++i) {
        const float t = static_cast<float>(i) / static_cast<float>(kBrowStops - 1);
        const float straight = own.y[0] + (own.y[kBrowStops - 1] - own.y[0]) * t;
        // The arch: highest two thirds of the way out, nothing at either end.
        const float bow = t < 0.66f ? 0.5f - 0.5f * std::cos(kBrowPi * t / 0.66f) : 0.5f + 0.5f * std::cos(kBrowPi * (t - 0.66f) / 0.34f);
        line.y[i] = straight + (own.y[i] - straight) * (1.0f - rules.straight[s]) - length * (browAt(shape.lift, t) + style.arch * rules.archReach * bow);
        line.half[i] = own.half[i] * rules.thickness[s] * browAt(shape.thick, t) * style.thickness;
    }
    return line;
}

void browDraw(BrowCanvas& canvas, const BrowLine& line, float fullness, float thickness, Rng& rng) {
    struct Layer {
        int hairs;
        float thick;
        float dark;
    };
    // The down under them, the brow itself, a few strong ones on top.
    constexpr Layer layers[] = {{620, 0.80f, 0.50f}, {600, 1.25f, 0.90f}, {150, 1.55f, 1.0f}};
    const float size = static_cast<float>(canvas.size);
    const float outward = line.x[kBrowStops - 1] > line.x[0] ? 1.0f : -1.0f;
    const float length = std::abs(line.x[kBrowStops - 1] - line.x[0]);
    const float widest = std::max(*std::max_element(line.half.begin(), line.half.end()), 1e-4f);
    // As full on a thick brow as on a thin one, and never so many that they close to a painted bar.
    const float many = fullness * std::pow(std::max(thickness, 0.1f), 0.7f);
    for (const Layer& layer : layers) {
        const int count = static_cast<int>(static_cast<float>(layer.hairs) * many);
        for (int h = 0; h < count; ++h) {
            const float t = std::pow(rng.unit(), 1.12f);
            if (t < 0.10f && rng.unit() < 0.55f) continue;  // the inner end is open, never a straight edge
            // The tail is narrow: as many hairs there as in the middle would lie on top of each other and read as a drawn line.
            if (rng.unit() > std::pow(browAt(line.half, t) / widest, 1.3f)) continue;
            const float across = std::clamp(0.52f * browGauss(rng), -1.25f, 1.25f);  // -1 lower edge, 1 upper edge
            float x = browAt(line.x, t) + 0.004f * browGauss(rng);
            float y = browAt(line.y, t) - across * browAt(line.half, t) * 0.80f;
            // Hairs of the lower half climb, those of the upper half come down to meet them; all lie flatter outwards.
            const float degree = kBrowPi / 180.0f;
            float lean = degree * browBetween<5>({0.0f, 0.12f, 0.35f, 0.75f, 1.0f}, {82.0f, 58.0f, 30.0f, 12.0f, 2.0f}, t);
            lean -= degree * browBetween<3>({0.0f, 0.3f, 1.0f}, {6.0f, 26.0f, 22.0f}, t) * std::max(across, 0.0f) + 0.12f * browGauss(rng);
            const float slope = std::atan2(browAt(line.y, t + 0.04f) - browAt(line.y, t - 0.04f), 0.08f * length);
            const float angle = lean - slope;
            const float reach = length * rng.range(0.085f, 0.15f) * browBetween<4>({0.0f, 0.15f, 0.7f, 1.0f}, {0.75f, 1.0f, 1.0f, 0.65f}, t)
                * std::pow(std::clamp(thickness, 0.5f, 1.2f), 0.5f);
            const float bend = -0.35f + 0.18f * browGauss(rng);
            const float shade = layer.dark * rng.range(0.7f, 1.0f) * browBetween<3>({0.0f, 0.6f, 1.0f}, {1.0f, 1.0f, 0.45f}, t);
            const float light = rng.range(0.55f, 1.0f);
            constexpr int steps = 9;
            for (int s = 0; s < steps; ++s) {
                const float share = static_cast<float>(s) / static_cast<float>(steps);
                const float a = angle + bend * static_cast<float>(s + 1) / static_cast<float>(steps);
                const float nx = x + reach / static_cast<float>(steps) * outward * std::cos(a);
                const float ny = y - reach / static_cast<float>(steps) * std::sin(a);
                const float width = layer.thick * size / 1024.0f * browBetween<3>({0.0f, 0.25f, 1.0f}, {0.8f, 1.0f, 0.25f}, share);
                const float strength = shade * browBetween<4>({0.0f, 0.1f, 0.6f, 1.0f}, {0.6f, 1.0f, 0.95f, 0.45f}, share);
                canvas.stroke(x * size, y * size, nx * size, ny * size, width, strength, light);
                x = nx;
                y = ny;
            }
        }
    }
}

}  // namespace

BrowRules BrowRules::read(const DefDatabase& defs) {
    BrowRules r;
    const Def* def = defs.find("Rules", "BrowShapes");
    if (def == nullptr) return r;
    const std::string sides[2] = {"women", "men"};
    for (size_t s = 0; s < 2; ++s) {
        r.lines[s][0] = browLineRead(*def, sides[s] + ".first");
        r.lines[s][1] = browLineRead(*def, sides[s] + ".second");
        r.thickness[s] = static_cast<float>(def->number((sides[s] + ".thickness").c_str(), 1.0));
        r.fullness[s] = static_cast<float>(def->number((sides[s] + ".fullness").c_str(), 1.0));
        r.straight[s] = static_cast<float>(def->number((sides[s] + ".straight").c_str(), 0.0));
    }
    r.archReach = static_cast<float>(def->number("archReach", 0.0));
    for (size_t i = 0; i < def->count("shapes"); ++i) {
        BrowShape shape;
        shape.name = def->textAt("shapes", i);
        for (size_t k = 0; k < kBrowSteps; ++k) {
            shape.lift[k] = static_cast<float>(def->numberAt(("lift." + shape.name).c_str(), k, 0.0));
            shape.thick[k] = static_cast<float>(def->numberAt(("thick." + shape.name).c_str(), k, 1.0));
        }
        for (size_t s = 0; s < 2; ++s) shape.wear[s] = std::max(0.0f, static_cast<float>(def->numberAt((sides[s] + ".wear").c_str(), i, 0.0)));
        r.shapes.push_back(std::move(shape));
    }
    return r;
}

BrowStyle ownBrows(const BrowRules& rules, bool female, uint32_t seed) {
    const size_t s = female ? 0 : 1;
    Rng rng(0xb7030000ull + seed, 23);
    BrowStyle style;
    float all = 0.0f;
    for (const BrowShape& shape : rules.shapes) all += shape.wear[s];
    float at = rng.unit() * all;
    for (size_t i = 0; i < rules.shapes.size(); ++i) {
        at -= rules.shapes[i].wear[s];
        if (at < 0.0f) {
            style.shape = static_cast<int>(i);
            break;
        }
    }
    const auto about = [&rng]() { return rng.unit() + rng.unit() - 1.0f; };
    style.thickness = 1.0f + 0.28f * about();
    style.fullness = 1.0f + 0.35f * about();
    style.arch = 0.6f * about();
    return tidyBrows(rules, style);
}

BrowStyle tidyBrows(const BrowRules& rules, BrowStyle style) {
    const auto steps = [](float v, float lo, float hi, float step) { return std::round(std::clamp(v, lo, hi) / step) * step; };
    style.shape = std::clamp(style.shape, 0, std::max(0, static_cast<int>(rules.shapes.size()) - 1));
    style.thickness = steps(style.thickness, kLeastBrow, kMostBrow, 0.05f);
    style.fullness = steps(style.fullness, 0.3f, 1.5f, 0.1f);
    style.arch = steps(style.arch, -1.0f, 1.0f, 0.1f);
    return style;
}

std::vector<uint8_t> drawBrows(const BrowRules& rules, bool female, const BrowStyle& style, uint32_t seed, int size) {
    size = std::clamp(size, 16, 4096);
    const BrowStyle worn = tidyBrows(rules, style);
    BrowCanvas canvas;
    canvas.size = size;
    const size_t texels = static_cast<size_t>(size) * static_cast<size_t>(size);
    canvas.tone.assign(texels, 0.0f);
    canvas.cover.assign(texels, 0.0f);
    Rng rng(0xb7040000ull + seed, 29);
    for (const BrowLine& line : rules.lines[female ? 0 : 1]) {
        browDraw(canvas, browWorn(rules, female, line, worn), worn.fullness * rules.fullness[female ? 0 : 1], worn.thickness, rng);
    }
    std::vector<uint8_t> out(texels * 2);
    for (size_t i = 0; i < texels; ++i) {
        // The hair material takes lightness times 3 as strand detail: up to 0.33 is its whole range. As sRGB.
        const float tone = canvas.cover[i] > 0.02f ? canvas.tone[i] / canvas.cover[i] : 0.6f;
        const float grey = 1.055f * std::pow(std::clamp(tone, 0.02f, 1.0f) * 0.30f, 1.0f / 2.4f) - 0.055f;
        out[2 * i] = static_cast<uint8_t>(std::clamp(grey, 0.0f, 1.0f) * 255.0f + 0.5f);
        out[2 * i + 1] = static_cast<uint8_t>(std::clamp(canvas.cover[i], 0.0f, 1.0f) * 255.0f + 0.5f);
    }
    return out;
}

}  // namespace colony
