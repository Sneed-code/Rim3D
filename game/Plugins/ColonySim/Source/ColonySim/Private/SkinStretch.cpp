#include "ColonySim/SkinStretch.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <utility>

namespace colony::stretch {
namespace {

constexpr float kTick = 1.0f / 120.0f;
constexpr float kPi = 3.14159265f;

V3 stretchAdd(const V3& a, const V3& b, float k) { return {a.x + b.x * k, a.y + b.y * k, a.z + b.z * k}; }
V3 stretchLess(const V3& a, const V3& b) { return {a.x - b.x, a.y - b.y, a.z - b.z}; }
float stretchDot(const V3& a, const V3& b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
float stretchSize(const V3& a) { return std::sqrt(stretchDot(a, a)); }
V3 stretchUnit(const V3& a) {
    const float n = stretchSize(a);
    return n > 1e-9f ? V3{a.x / n, a.y / n, a.z / n} : V3{0.0f, 0.0f, 1.0f};
}
float stretchEase(float a, float b, float x) {
    const float t = std::clamp((x - a) / (b - a), 0.0f, 1.0f);
    return t * t * (3.0f - 2.0f * t);
}

struct StretchFoot {
    float s = 0.0f;      // nearest place on the path
    float past = 0.0f;   // how far beyond either end
    V3 on, way;
};

StretchFoot stretchFoot(const V3& p, const Path& path) {
    StretchFoot best;
    float nearest = 1e30f;
    std::size_t piece = 0;
    float share = 0.0f;
    for (std::size_t i = 0; i + 1 < path.points.size(); ++i) {
        const V3 d = stretchLess(path.points[i + 1], path.points[i]);
        const float long2 = std::max(stretchDot(d, d), 1e-12f);
        const float raw = stretchDot(stretchLess(p, path.points[i]), d) / long2;
        const float t = std::clamp(raw, 0.0f, 1.0f);
        const V3 q = stretchAdd(path.points[i], d, t);
        const V3 off = stretchLess(p, q);
        const float far2 = stretchDot(off, off);
        if (far2 < nearest) {
            nearest = far2;
            piece = i;
            share = t;
            best.on = q;
            const bool first = i == 0 && raw < 0.0f, last = i + 2 == path.points.size() && raw > 1.0f;
            best.past = first ? -raw * std::sqrt(long2) : last ? (raw - 1.0f) * std::sqrt(long2) : 0.0f;
        }
    }
    best.s = path.along[piece] + share * (path.along[piece + 1] - path.along[piece]);
    best.way = path.way(best.s);
    return best;
}

}  // namespace

float Patch::at(const V3& rest) const {
    const auto side = [](float x, float m, float h, float f) { return 1.0f - stretchEase(h, h + std::max(f, 1e-4f), std::fabs(x - m)); };
    return side(rest.x, middle.x, half.x, fade.x) * side(rest.y, middle.y, half.y, fade.y) * side(rest.z, middle.z, half.z, fade.z);
}

float Load::radiusAt(float along) const {
    const float u = half > 0.0f ? (along - at) / half : 2.0f;
    if (u <= -1.0f || u >= 1.0f) {
        return 0.0f;
    }
    // An ellipse whose widest place sits behind its middle by `tip`.
    return radius * std::sqrt(1.0f - u * u) * (1.0f - tip * u) / (1.0f + 0.5f * tip * tip);
}

Path Path::through(const std::vector<V3>& knots, int pieces) {
    Path line;
    if (knots.size() < 2 || pieces < 1) {
        return line;
    }
    const int spans = static_cast<int>(knots.size()) - 1;
    const auto knot = [&](int i) {
        if (i < 0) {
            return stretchAdd(knots[0], stretchLess(knots[0], knots[1]), 1.0f);
        }
        if (i > spans) {
            return stretchAdd(knots[spans], stretchLess(knots[spans], knots[spans - 1]), 1.0f);
        }
        return knots[i];
    };
    for (int k = 0; k <= pieces; ++k) {
        const float u = static_cast<float>(k) / static_cast<float>(pieces) * static_cast<float>(spans);
        const int i = std::min(static_cast<int>(u), spans - 1);
        const float t = u - static_cast<float>(i);
        const V3 a = knot(i - 1), b = knot(i), c = knot(i + 1), d = knot(i + 2);
        const auto blend = [t](float p0, float p1, float p2, float p3) {
            return 0.5f * (2.0f * p1 + (p2 - p0) * t + (2.0f * p0 - 5.0f * p1 + 4.0f * p2 - p3) * t * t +
                           (3.0f * p1 - p0 - 3.0f * p2 + p3) * t * t * t);
        };
        line.points.push_back({blend(a.x, b.x, c.x, d.x), blend(a.y, b.y, c.y, d.y), blend(a.z, b.z, c.z, d.z)});
        line.along.push_back(k == 0 ? 0.0f : line.along.back() + stretchSize(stretchLess(line.points[k], line.points[k - 1])));
    }
    return line;
}

V3 Path::at(float s) const {
    if (points.size() < 2) {
        return points.empty() ? V3{} : points[0];
    }
    const auto next = std::upper_bound(along.begin() + 1, along.end() - 1, s);
    const std::size_t i = static_cast<std::size_t>(next - along.begin());
    const float span = std::max(along[i] - along[i - 1], 1e-9f);
    // Beyond either end it runs straight on.
    return stretchAdd(points[i - 1], stretchLess(points[i], points[i - 1]), (s - along[i - 1]) / span);
}

V3 Path::way(float s) const {
    const float reach = 0.5f * length() / static_cast<float>(std::max<std::size_t>(points.size(), 2) - 1);
    return stretchUnit(stretchLess(at(s + reach), at(s - reach)));
}

float Path::givesAt(float s) const {
    if (gives.size() != points.size() || gives.size() < 2) {
        return 1.0f;
    }
    const auto next = std::upper_bound(along.begin() + 1, along.end() - 1, s);
    const std::size_t i = static_cast<std::size_t>(next - along.begin());
    const float t = std::clamp((s - along[i - 1]) / std::max(along[i] - along[i - 1], 1e-9f), 0.0f, 1.0f);
    return gives[i - 1] + (gives[i] - gives[i - 1]) * t;
}

Way Way::through(std::vector<Knot> knots, const Patch& patch) {
    Way way;
    way.knots = std::move(knots);
    way.patch = patch;
    std::vector<V3> rest;
    for (const Knot& knot : way.knots) {
        rest.push_back(knot.rest);
    }
    way.length = Path::through(rest, kPieces).length();
    return way;
}

Path Way::posed(const std::vector<V3>& points) const {
    Path path = Path::through(points, kPieces);
    if (points.size() != knots.size()) {
        return path;
    }
    const float spans = static_cast<float>(knots.size()) - 1.0f;
    for (std::size_t k = 0; k < path.points.size(); ++k) {
        const float u = static_cast<float>(k) / static_cast<float>(kPieces) * spans;
        const std::size_t i = std::min(static_cast<std::size_t>(u), knots.size() - 2);
        path.gives.push_back(knots[i].gives + (knots[i + 1].gives - knots[i].gives) * (u - static_cast<float>(i)));
    }
    return path;
}

Tube::Tube(float length, int nodes)
    : length_(std::max(length, 1e-3f)), swell_(static_cast<std::size_t>(std::max(nodes, 4)), 0.0f), speed_(swell_), slip_(swell_), slipSpeed_(swell_) {}

float Tube::read(const std::vector<float>& row, float s) const {
    const float u = std::clamp(s / length_, 0.0f, 1.0f) * static_cast<float>(row.size() - 1);
    const std::size_t i = std::min(static_cast<std::size_t>(u), row.size() - 2);
    const float t = u - static_cast<float>(i);
    // A smooth curve through the numbers, so no ring of the few dozen shows on the skin.
    const float a = row[i > 0 ? i - 1 : 0], b = row[i], c = row[i + 1], d = row[std::min(i + 2, row.size() - 1)];
    return b + 0.5f * t * (c - a + t * (2.0f * a - 5.0f * b + 4.0f * c - d + t * (3.0f * (b - c) + d - a)));
}

void Tube::step(float seconds, const std::vector<Load>& loads, const Skin& skin) {
    if (still_ && loads.empty()) {
        return;
    }
    const int ticks = std::clamp(static_cast<int>(std::ceil(seconds / kTick - 1e-3f)), 1, 30);
    for (int i = 0; i < ticks; ++i) {
        tick(seconds / static_cast<float>(ticks), loads, skin);
    }
    still_ = loads.empty();
    for (std::size_t i = 0; still_ && i < swell_.size(); ++i) {
        still_ = std::fabs(swell_[i]) < 2e-4f && std::fabs(speed_[i]) < 2e-3f && std::fabs(slip_[i]) < 2e-4f;
    }
    if (still_) {
        std::fill(swell_.begin(), swell_.end(), 0.0f);
        std::fill(speed_.begin(), speed_.end(), 0.0f);
        std::fill(slip_.begin(), slip_.end(), 0.0f);
        std::fill(slipSpeed_.begin(), slipSpeed_.end(), 0.0f);
    }
}

void Tube::tick(float dt, const std::vector<Load>& loads, const Skin& skin) {
    const float apart = length_ / static_cast<float>(swell_.size() - 1);
    const float pull = 2.0f * kPi * skin.hertz, brake = 2.0f * skin.damping * pull;
    const float wave = std::min((skin.ripple / apart) * (skin.ripple / apart), 0.25f / (dt * dt));
    const std::vector<float> before = swell_;
    for (std::size_t i = 0; i < swell_.size(); ++i) {
        const float s = apart * static_cast<float>(i);
        float want = 0.0f, hard = 0.0f, carry = 0.0f;
        for (const Load& load : loads) {
            // Taut skin does not follow the thing's outline down to its ends: it is lifted some way before and after.
            float lifted = 0.0f;
            for (int k = -4; k <= 4; ++k) {
                const float there = load.at + load.half * 0.235f * static_cast<float>(k);
                const float away = (s - there) / std::max(skin.spread, 1e-4f);
                lifted = std::max(lifted, load.radiusAt(there) * std::exp(-away * away));
            }
            const float forward = load.speed < 0.0f ? -1.0f : 1.0f;
            const float behind = (s - (load.at - forward * (load.half + 0.7f * skin.spread))) / std::max(0.6f * skin.spread, 1e-4f);
            const float ring = skin.squeeze * load.radius * std::exp(-behind * behind) * std::min(std::fabs(load.speed) / 0.04f, 1.0f);
            want = std::max(want, lifted) - ring;
            hard = std::max(hard, load.radiusAt(s));
            carry += forward * std::min(std::fabs(load.speed) / 0.08f, 1.0f) * skin.drag * skin.spread * lifted / std::max(load.radius, 1e-4f);
        }
        if (want > swell_[i]) {
            const float next = swell_[i] + (want - swell_[i]) * (1.0f - std::exp(-dt / std::max(skin.push, 1e-3f)));
            speed_[i] = 0.0f;
            swell_[i] = next;
        } else {
            const float left = before[i > 0 ? i - 1 : 0], right = before[std::min(i + 1, before.size() - 1)];
            speed_[i] += dt * (pull * pull * (want - swell_[i]) - brake * speed_[i] + wave * (left - 2.0f * before[i] + right));
            swell_[i] += dt * speed_[i];
        }
        if (hard > 0.0f && swell_[i] < hard) {     // never inside the thing
            swell_[i] = hard;
            speed_[i] = std::max(speed_[i], 0.0f);
        }
        slipSpeed_[i] += dt * (pull * pull * (carry - slip_[i]) - 2.0f * std::max(skin.damping, 0.5f) * pull * slipSpeed_[i]);
        slip_[i] += dt * slipSpeed_[i];
    }
}

Moved Tube::move(const V3& p, float soft, const Path& path, const Skin& skin) const {
    Moved out;
    out.p = p;
    if (still_ || soft <= 0.0f || path.points.size() < 2) {
        return out;
    }
    const StretchFoot foot = stretchFoot(p, path);
    out.wayAlong = foot.way;
    // Both ends run out softly. What the path has been bent or stretched by does not matter: places on it are shares of its length.
    const float share = length_ / std::max(path.length(), 1e-4f);
    const float s = foot.s * share;
    const float open = 1.0f - stretchEase(0.0f, 0.06f, foot.past);
    V3 off = stretchLess(p, foot.on);
    off = stretchAdd(off, foot.way, -stretchDot(off, foot.way));
    const float away = std::max(stretchSize(off), 1e-4f);
    // What was a disc of flesh is now a ring round the thing: its area stays, so skin near it moves far and skin across the neck hardly.
    const auto pushed = [&](float place) {
        const float r = read(swell_, place);
        const float size = std::fabs(r);
        const float kept = 1.0f - (1.0f - skin.keep) * stretchEase(size, 3.0f * size + 1e-4f, away);
        const float area = away * away + kept * r * size;
        return std::sqrt(std::max(area, 0.36f * away * away)) - away;
    };
    const float gives = soft * open * path.givesAt(foot.s), lift = pushed(s) * gives, dragged = read(slip_, s) * gives;
    const float d = 0.004f;
    const float slope = (pushed(s + d) - pushed(s - d)) * gives / (2.0f * d);
    const float pulled = (read(slip_, s + d) - read(slip_, s - d)) * gives / (2.0f * d);
    out.p = stretchAdd(stretchAdd(p, off, lift / away), foot.way, dragged);
    out.round = (away + lift) / away;
    out.along = std::sqrt((1.0f + pulled) * (1.0f + pulled) + slope * slope);
    return out;
}

V3 outOf(const V3& p, const Load& thing, const Path& path, float skin) {
    const V3 middle = path.at(thing.at), way = path.way(thing.at);
    const V3 off = stretchLess(p, middle);
    const float s = stretchDot(off, way);
    const V3 side = stretchAdd(off, way, -s);
    const float away = stretchSize(side);
    // As in a ball: scaled so the thing is round, moved out along the same line.
    const float wide = std::max(thing.radiusAt(thing.at + std::clamp(s, -0.95f * thing.half, 0.95f * thing.half)), 1e-4f);
    const float u = s / (thing.half + skin);
    const float round = wide / std::sqrt(std::max(1.0f - std::min(u * u, 0.9025f), 1e-3f)) + skin;
    const float v = away / round;
    const float in = std::sqrt(u * u + v * v);
    if (in >= 1.0f || in < 1e-4f) {
        return p;
    }
    return stretchAdd(stretchAdd(middle, way, s / in), side, 1.0f / in);
}

}  // namespace colony::stretch
