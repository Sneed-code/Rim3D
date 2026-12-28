#include "ColonySim/WireRope.h"

#include <algorithm>
#include <cmath>

namespace colony {
namespace {

constexpr float kRopeGravity = 9.81f;
constexpr float kRopeStep = 1.0f / 120.0f;
constexpr int kRopeMostSteps = 8;    // a slow frame is not caught up with
constexpr int kRopeTightenings = 24;

float ropeDist(const WirePoint& a, const WirePoint& b) {
    return std::sqrt((a.x - b.x) * (a.x - b.x) + (a.y - b.y) * (a.y - b.y) + (a.z - b.z) * (a.z - b.z));
}

WirePoint ropeMix(const WirePoint& a, const WirePoint& b, float t) {
    return WirePoint{a.x + (b.x - a.x) * t, a.y + (b.y - a.y) * t, a.z + (b.z - a.z) * t};
}

}  // namespace

float wireBlowAngle(const WireRopeRules& rules, float acrossMs) {
    const float drag = 0.5f * 1.2f * acrossMs * acrossMs * rules.dragCd * 2.0f * rules.radiusM;
    return std::atan2(drag, rules.kgPerM * kRopeGravity);
}

float wireSwingSeconds(float sagM) {
    return 6.2831853f * std::sqrt(0.8f * std::max(0.02f, sagM) / kRopeGravity);
}

void WireRope::lay(const std::vector<WirePoint>& line, int parts, float length) {
    at_.clear();
    was_.clear();
    left_ = 0.0f;
    still_ = 0.0f;
    if (line.empty() || parts < 1) {
        return;
    }
    float whole = 0.0f;
    for (size_t i = 1; i < line.size(); ++i) {
        whole += ropeDist(line[i - 1], line[i]);
    }
    size_t from = 0;
    float before = 0.0f;  // the line's length up to line[from]
    for (int k = 0; k <= parts; ++k) {
        const float want = whole * static_cast<float>(k) / static_cast<float>(parts);
        while (from + 2 < line.size() && before + ropeDist(line[from], line[from + 1]) < want) {
            before += ropeDist(line[from], line[from + 1]);
            ++from;
        }
        if (from + 1 >= line.size()) {
            at_.push_back(line.back());
            continue;
        }
        const float here = std::max(1.0e-6f, ropeDist(line[from], line[from + 1]));
        at_.push_back(ropeMix(line[from], line[from + 1], std::clamp((want - before) / here, 0.0f, 1.0f)));
    }
    was_ = at_;
    setLength(length > 0.0f ? length : whole);
}

void WireRope::setLength(float length) {
    if (at_.size() > 1) {
        const float piece = std::max(0.01f, length / static_cast<float>(at_.size() - 1));
        if (std::abs(piece - piece_) > 0.001f) {
            still_ = 0.0f;
        }
        piece_ = piece;
    }
}

void WireRope::step(const WireRopeRules& rules, float seconds, WirePoint top, WirePoint end, WirePoint wind, const Ground& ground) {
    if (at_.size() < 2 || !(seconds > 0.0f)) {
        return;
    }
    if (ropeDist(at_.front(), top) > 0.001f || (endHeld_ && ropeDist(at_.back(), end) > 0.001f)) {
        still_ = 0.0f;
    }
    left_ = std::min(left_ + seconds, kRopeStep * static_cast<float>(kRopeMostSteps));
    const int steps = static_cast<int>(left_ / kRopeStep);
    if (steps <= 0) {
        return;
    }
    left_ -= static_cast<float>(steps) * kRopeStep;
    const WirePoint top0 = at_.front();
    const WirePoint end0 = at_.back();
    const std::vector<WirePoint> start = at_;
    for (int s = 1; s <= steps; ++s) {
        // The held ends glide to where they are now, so a fast frame is no jerk.
        const float t = static_cast<float>(s) / static_cast<float>(steps);
        at_.front() = was_.front() = ropeMix(top0, top, t);
        if (endHeld_) {
            at_.back() = was_.back() = ropeMix(end0, end, t);
        }
        small(rules, kRopeStep, wind, ground);
    }
    float moved = 0.0f;
    for (size_t i = 0; i < at_.size(); ++i) {
        moved = std::max(moved, ropeDist(start[i], at_[i]));
    }
    const float spent = static_cast<float>(steps) * kRopeStep;
    still_ = moved / spent < 0.03f ? still_ + spent : 0.0f;
}

void WireRope::small(const WireRopeRules& rules, float dt, const WirePoint& wind, const Ground& ground) {
    const size_t n = at_.size();
    const size_t last = endHeld_ ? n - 1 : n;
    const float keep = std::max(0.0f, 1.0f - rules.airDamp * dt);
    const float dragPerM = 0.5f * 1.2f * rules.dragCd * 2.0f * rules.radiusM / rules.kgPerM;  // times speed squared: m/s^2
    for (size_t i = 1; i < last; ++i) {
        const WirePoint v{(at_[i].x - was_[i].x) / dt, (at_[i].y - was_[i].y) / dt, (at_[i].z - was_[i].z) / dt};
        const WirePoint air{wind.x - v.x, wind.y - v.y, wind.z - v.z};
        const float push = std::min(dragPerM * std::sqrt(air.x * air.x + air.y * air.y + air.z * air.z), 0.5f / dt);
        const WirePoint next{at_[i].x + (v.x * keep + air.x * push * dt) * dt, at_[i].y + (v.y * keep + air.y * push * dt) * dt,
                             at_[i].z + (v.z * keep + (air.z * push - kRopeGravity) * dt) * dt};
        was_[i] = at_[i];
        at_[i] = next;
    }
    for (int pass = 0; pass < kRopeTightenings; ++pass) {
        for (size_t i = 1; i < n; ++i) {
            const float d = std::max(1.0e-6f, ropeDist(at_[i - 1], at_[i]));
            const float off = (d - piece_) / d;
            const bool fixedA = i == 1;
            const bool fixedB = endHeld_ && i == n - 1;
            if (fixedA && fixedB) {
                continue;
            }
            const float shareA = fixedA ? 0.0f : fixedB ? 1.0f : 0.5f;
            const WirePoint gap{at_[i].x - at_[i - 1].x, at_[i].y - at_[i - 1].y, at_[i].z - at_[i - 1].z};
            at_[i - 1].x += gap.x * off * shareA;
            at_[i - 1].y += gap.y * off * shareA;
            at_[i - 1].z += gap.z * off * shareA;
            at_[i].x -= gap.x * off * (1.0f - shareA);
            at_[i].y -= gap.y * off * (1.0f - shareA);
            at_[i].z -= gap.z * off * (1.0f - shareA);
        }
    }
    // Copper is stiff: a sharp corner opens a little.
    for (size_t i = 1; i + 1 < n; ++i) {
        const WirePoint mid = ropeMix(at_[i - 1], at_[i + 1], 0.5f);
        at_[i] = ropeMix(at_[i], mid, rules.bendDamp * 0.1f);
    }
    if (ground) {
        for (size_t i = 1; i < last; ++i) {
            const float floor = ground(at_[i].x, at_[i].y) + rules.radiusM;
            if (at_[i].z < floor) {
                at_[i].z = floor;
                was_[i].z = floor;
                was_[i].x = at_[i].x - (at_[i].x - was_[i].x) * rules.gripGround;
                was_[i].y = at_[i].y - (at_[i].y - was_[i].y) * rules.gripGround;
            }
        }
    }
}

}  // namespace colony
