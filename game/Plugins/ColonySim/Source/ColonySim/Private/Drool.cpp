// Drool: beads, threads and drops (docs/design/drool.md).
#include "ColonySim/Drool.h"

#include <algorithm>
#include <cmath>

namespace colony::drool {

namespace {

constexpr float kDroolStep = 1.0f / 240.0f;
constexpr float kDroolPi = 3.14159265f;
constexpr float kDroolG = 9.81f;
constexpr size_t kDroolMost = 64;          // threads and drops of one mouth
constexpr float kDroolThreadShare = 0.55f; // of a hanging one's spittle is thread, the rest the drop on its end
constexpr float kDroolThickest = 0.0048f;  // half as wide as a thread gets
constexpr float kDroolTears = 1.9f;        // pulled so many times its own length it tears at once

V operator+(const V& a, const V& b) { return {a.x + b.x, a.y + b.y, a.z + b.z}; }
V operator-(const V& a, const V& b) { return {a.x - b.x, a.y - b.y, a.z - b.z}; }
V operator*(const V& a, float k) { return {a.x * k, a.y * k, a.z * k}; }
float droolDot(const V& a, const V& b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
float droolLength(const V& a) { return std::sqrt(droolDot(a, a)); }
V droolCross(const V& a, const V& b) { return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x}; }
V droolUnit(const V& a, const V& otherwise) {
    const float l = droolLength(a);
    return l > 1e-7f ? a * (1.0f / l) : otherwise;
}
// Half as wide as a ball of so many millilitres, metres.
float droolBall(float ml) { return std::cbrt(std::max(ml, 0.0f) * 1e-6f * 0.75f / kDroolPi); }

}  // namespace

void Mouth::begin(const std::vector<Place>& places, float size, uint64_t seed) {
    *this = Mouth();
    rng_ = Rng(seed);
    size_ = std::max(size, 0.05f);
    for (const Place& p : places) {
        Bead b;
        b.rule = p;
        b.full = rng_.range(0.5f, 2.0f);
        b.ml = p.wet > 0.0f ? rng_.unit() * 0.25f : 0.0f;
        b.dryFor = rng_.unit() * 0.6f;
        places_.push_back(b);
    }
}

float Mouth::width(const Thread& t) const {
    const float share = t.top >= 0 && t.low >= 0 ? 1.0f : kDroolThreadShare;
    const float r = std::sqrt(t.ml * share * 1e-6f / (kDroolPi * std::max(t.length, 0.004f)));
    return std::min(r, kDroolThickest * std::sqrt(size_)) * t.grown;
}

float Mouth::drop(const Thread& t) const {
    return t.top >= 0 && t.low >= 0 ? 0.0f : droolBall(t.ml * (1.0f - (t.top >= 0 || t.low >= 0 ? kDroolThreadShare : 0.1f)));
}

// The ends that hold on are where their teeth are.
void Mouth::hold(Thread& t) const {
    if (t.top >= 0) {
        t.at[0] = places_[static_cast<size_t>(t.top)].at;
    }
    if (t.low >= 0) {
        t.at[kNodes - 1] = places_[static_cast<size_t>(t.low)].at;
    }
}

// Two of one: what holds on above, what falls or holds on below.
void Mouth::snap(size_t which, float share) {
    Thread& whole = threads_[which];
    Thread upper = whole, lower = whole;
    const float cut = std::clamp(share, 0.08f, 0.92f) * static_cast<float>(kNodes - 1);
    const auto along = [](const V* of, float s) {
        const int i = std::clamp(static_cast<int>(s), 0, kNodes - 2);
        const float f = s - static_cast<float>(i);
        return of[i] * (1.0f - f) + of[i + 1] * f;
    };
    for (int k = 0; k < kNodes; ++k) {
        const float s = static_cast<float>(k) / static_cast<float>(kNodes - 1);
        upper.at[k] = along(whole.at, s * cut);
        upper.was[k] = along(whole.was, s * cut);
        lower.at[k] = along(whole.at, cut + s * (static_cast<float>(kNodes - 1) - cut));
        lower.was[k] = along(whole.was, cut + s * (static_cast<float>(kNodes - 1) - cut));
    }
    const bool both = whole.low >= 0;
    const float part = cut / static_cast<float>(kNodes - 1);
    if (!both && whole.top >= 0) {
        const Bead& b = places_[static_cast<size_t>(whole.top)];
        lower.stops = b.rule.free < 1.0f ? b.at.z - b.rule.free * size_ : -1.0e9f;
    }
    upper.low = -1;
    upper.length = whole.length * part;
    upper.ml = whole.ml * (both ? part : part * kDroolThreadShare);
    lower.top = -1;
    lower.length = whole.length * (1.0f - part);
    lower.ml = whole.ml - upper.ml;
    upper.back = lower.back = true;
    upper.age = lower.age = 0.0f;
    ++broke_;
    whole = upper;
    if (threads_.size() < kDroolMost) {
        threads_.push_back(lower);
    }
}

void Mouth::small(const Rules& rules, float dt, float wet, const V& wind) {
    const float bigger = size_ * size_;
    for (size_t i = 0; i < places_.size(); ++i) {
        Bead& b = places_[i];
        b.ml += rules.flowMl * bigger * wet * b.rule.wet * dt;
        b.dryFor -= dt * (0.25f + wet);
        const bool room = threads_.size() < kDroolMost;
        const float full = rules.dropMl * b.full * bigger;
        if (b.ml > full && b.rule.wet > 0.0f && room) {
            bool hangs = false;
            for (const Thread& t : threads_) {
                hangs = hangs || (t.top == static_cast<int>(i) && t.low < 0);
            }
            if (!hangs) {
                Thread t;
                t.top = static_cast<int>(i);
                t.ml = b.ml * 0.9f;
                b.ml -= t.ml;
                b.full = rng_.range(0.5f, 2.0f);
                t.length = droolBall(t.ml);
                t.breaks = std::min(rules.longest * size_ * rng_.range(0.33f, 1.0f), b.rule.free * 0.9f * size_);
                t.seed = rng_.unit();
                for (int k = 0; k < kNodes; ++k) {
                    t.at[k] = b.at - V{0.0f, 0.0f, t.length * static_cast<float>(k) / static_cast<float>(kNodes - 1)};
                    t.was[k] = t.at[k] - (b.at - b.was);
                }
                threads_.push_back(t);
            }
            b.ml = std::min(b.ml, full * 1.6f);
        }
        if (b.rule.with >= 0 && b.dryFor <= 0.0f && wet > 0.05f && threads_.size() < kDroolMost) {
            const Bead& other = places_[static_cast<size_t>(b.rule.with)];
            const float apart = droolLength(other.at - b.at);
            int have = 0;
            for (const Thread& t : threads_) {
                have += t.top == static_cast<int>(i) && t.low >= 0 ? 1 : 0;
            }
            if (apart < rules.touches * size_ && have < (wet > 0.7f ? 2 : 1)) {
                Thread t;
                t.top = static_cast<int>(i);
                t.low = b.rule.with;
                t.ml = rng_.range(0.25f, 1.60f) * (0.5f + 0.5f * wet) * bigger;
                t.length = std::max(apart * 1.02f, 0.004f);
                t.breaks = std::max(rules.longest * size_ * rng_.range(0.3f, 1.0f), apart * 1.3f);
                t.grown = 0.0f;
                t.seed = rng_.unit();
                for (int k = 0; k < kNodes; ++k) {
                    const float s = static_cast<float>(k) / static_cast<float>(kNodes - 1);
                    t.at[k] = b.at * (1.0f - s) + other.at * s;
                    t.was[k] = t.at[k] - (b.at - b.was);
                }
                threads_.push_back(t);
            }
            b.dryFor = rng_.range(0.4f, 3.5f);
        }
    }

    const float keeps = std::exp(-rules.airDamp * dt);
    for (size_t i = 0; i < threads_.size(); ++i) {
        Thread& t = threads_[i];
        const bool holds = t.top >= 0 || t.low >= 0, both = t.top >= 0 && t.low >= 0;
        t.age += dt;
        t.grown = std::min(1.0f, t.grown + dt * 3.0f);
        // How long it is of its own accord.
        if (t.back) {
            const float stub = holds ? 0.0f : droolBall(t.ml) * 0.6f;
            t.length += (stub - t.length) * (1.0f - std::exp(-(holds ? 6.5f : 9.0f) * dt));
        } else if (both) {
            const float apart = droolLength(t.at[kNodes - 1] - t.at[0]);
            t.length = std::max(t.length * (1.0f - 0.5f * dt), apart * 1.03f);
            t.ml *= 1.0f - 0.10f * dt;  // it runs down into the lower one, and thins
        } else if (holds) {
            // It feeds its own weight: slowly at first, then faster and faster.
            const float more = std::min(rules.flowMl * bigger * wet * 0.5f * dt, places_[static_cast<size_t>(t.top)].ml);
            t.ml += more;
            places_[static_cast<size_t>(t.top)].ml -= more;
            t.length += (0.008f * size_ + 0.36f * t.length) * (0.60f + 0.80f * wet) * dt;
        }
        const float piece = t.length / static_cast<float>(kNodes - 1);
        for (int k = 0; k < kNodes; ++k) {
            const V speed = (t.at[k] - t.was[k]) * (1.0f / dt);
            // A thread goes where the air goes far sooner than a drop.
            const float lets = holds && k < kNodes - 1 ? keeps : std::exp(-0.35f * rules.airDamp * dt);
            const V v = wind + (speed - wind) * lets;
            t.was[k] = t.at[k];
            t.at[k] = t.at[k] + v * dt + V{0.0f, 0.0f, -kDroolG * dt * dt};
        }
        hold(t);
        float pulled = 0.0f;
        for (int turn = 0; turn < 10; ++turn) {
            pulled = 0.0f;
            for (int k = 1; k < kNodes; ++k) {
                const V d = t.at[k] - t.at[k - 1];
                const float l = droolLength(d);
                pulled += l;
                if (l <= piece || l < 1e-7f) {
                    continue;
                }
                const float a = k == 1 && t.top >= 0 ? 0.0f : 1.0f;
                const float b = k == kNodes - 1 ? (t.low >= 0 ? 0.0f : 0.16f) : 1.0f;  // the drop on its end is heavy
                const V move = d * ((l - piece) / l / std::max(a + b, 1e-6f));
                t.at[k - 1] = t.at[k - 1] + move * a;
                t.at[k] = t.at[k] - move * b;
            }
            hold(t);
        }
        if (t.top >= 0 && !both && places_[static_cast<size_t>(t.top)].rule.free > 1.0f) {
            const Bead& b = places_[static_cast<size_t>(t.top)];
            for (int k = 1; k < kNodes; ++k) {
                const float in = droolDot(t.at[k] - b.at, b.out) - 0.002f;
                if (in < 0.0f) {
                    t.at[k] = t.at[k] - b.out * in;
                }
            }
        }
        const float strain = pulled / std::max(t.length, 0.004f);
        if (!t.back && t.length > 0.02f && strain > 1.08f) {
            t.length += t.length * (strain - 1.0f) * 3.0f * dt;  // pulled, it gives and stays given
        }
        if (t.back && holds) {
            if (t.length < 0.006f) {
                places_[static_cast<size_t>(std::max(t.top, t.low))].ml += t.top >= 0 ? t.ml : 0.0f;
                t.gone = true;
            }
        } else if (holds && (t.length > t.breaks || (t.length > 0.03f && (strain > kDroolTears || width(t) < rules.thinnest * t.grown)))) {
            const float at = both ? rng_.range(0.25f, 0.75f) : rng_.range(0.15f, 0.6f);
            snap(i, at);  // may move the threads
        }
    }
}

void Mouth::step(const Rules& rules, float seconds, const std::vector<V>& at, const std::vector<V>& out, float wet, const V& wind, const Ground& ground) {
    if (at.size() != places_.size() || out.size() != places_.size() || seconds <= 0.0f) {
        return;
    }
    if (placed_ && !at.empty() && droolLength(at[0] - places_[0].at) > 1.0f + 25.0f * seconds) {
        placed_ = false;  // put somewhere else: nothing swings after it
        threads_.clear();
    }
    std::vector<V> from(at.size());
    for (size_t i = 0; i < at.size(); ++i) {
        from[i] = placed_ ? places_[i].at : at[i];
        places_[i].out = out[i];
        if (!placed_) {
            places_[i].at = places_[i].was = at[i];
        }
    }
    // A jaw torn open, or a bite: what sits on the teeth flies.
    if (placed_ && wet > 0.05f) {
        for (size_t i = 0; i < places_.size(); ++i) {
            const int with = places_[i].rule.with;
            if (with < 0) {
                continue;
            }
            const size_t w = static_cast<size_t>(with);
            const float opens = (droolLength(at[w] - at[i]) - droolLength(from[w] - from[i])) / seconds;
            const float hard = std::fabs(opens) / (rules.spray * size_);
            if (hard > 1.0f && threads_.size() < kDroolMost / 2 && rng_.unit() < seconds * 9.0f * wet * std::min(hard, 3.0f)) {
                Thread t;
                t.ml = rng_.range(0.012f, 0.10f) * size_ * size_;
                t.length = droolBall(t.ml) * rng_.range(2.0f, 9.0f);
                t.back = true;
                t.seed = rng_.unit();
                const V carried = (at[i] - from[i]) * (1.0f / seconds);
                const V speed = carried + out[i] * rng_.range(0.6f, 3.2f) + V{rng_.range(-0.6f, 0.6f), rng_.range(-0.6f, 0.6f), rng_.range(-0.3f, 1.1f)};
                const V way = droolUnit(speed, out[i]);
                for (int k = 0; k < kNodes; ++k) {
                    t.at[k] = at[i] + way * (t.length * static_cast<float>(k) / static_cast<float>(kNodes - 1));
                    t.was[k] = t.at[k] - speed * (kDroolStep * (0.9f + 0.1f * static_cast<float>(k) / static_cast<float>(kNodes - 1)));
                }
                threads_.push_back(t);
                ++thrown_;
            }
        }
    }
    placed_ = true;
    left_ = std::min(left_ + seconds, 0.1f);
    const int steps = static_cast<int>(left_ / kDroolStep);
    left_ -= static_cast<float>(steps) * kDroolStep;
    for (int n = 1; n <= steps; ++n) {
        const float s = static_cast<float>(n) / static_cast<float>(steps);
        for (size_t i = 0; i < places_.size(); ++i) {
            places_[i].was = places_[i].at;
            places_[i].at = from[i] * (1.0f - s) + at[i] * s;
        }
        small(rules, kDroolStep, wet, wind);
    }
    if (steps == 0) {
        for (size_t i = 0; i < places_.size(); ++i) {
            places_[i].at = at[i];
        }
    }
    for (Thread& t : threads_) {
        hold(t);
        if (t.top >= 0 || t.low >= 0 || t.gone) {
            continue;
        }
        const V& tip = t.at[kNodes - 1];
        const float r = droolBall(t.ml);
        if (tip.z - r <= std::max(ground(tip), t.stops) || t.age > 6.0f) {
            t.gone = true;
            if (t.age <= 6.0f && tip.z - r > t.stops) {
                ++fell_;
                landings_.push_back({{tip.x, tip.y, ground(tip)}, r});
            }
        }
    }
    threads_.erase(std::remove_if(threads_.begin(), threads_.end(), [](const Thread& t) { return t.gone; }), threads_.end());
}

void Mouth::letGo() {
    for (Bead& b : places_) {
        if (b.ml > 0.01f && b.rule.free > 1.0f && threads_.size() < kDroolMost) {
            Thread t;
            t.ml = b.ml;
            t.length = droolBall(t.ml);
            for (int k = 0; k < kNodes; ++k) {
                t.at[k] = t.was[k] = b.at - V{0.0f, 0.0f, t.length * static_cast<float>(k) / static_cast<float>(kNodes - 1)};
            }
            threads_.push_back(t);
        }
        b.ml = 0.0f;
    }
    for (Thread& t : threads_) {
        if (t.top >= 0 || t.low >= 0) {
            t.top = t.low = -1;
            t.age = 0.0f;
        }
        t.back = true;
    }
}

std::vector<Landing> Mouth::landed() {
    std::vector<Landing> out;
    out.swap(landings_);
    return out;
}

Mouth::Count Mouth::count() const {
    Count c;
    c.broke = broke_;
    c.fell = fell_;
    c.thrown = thrown_;
    for (const Thread& t : threads_) {
        const bool both = t.top >= 0 && t.low >= 0;
        (both ? c.between : t.top >= 0 || t.low >= 0 ? c.hanging : c.falling)++;
        if (t.top >= 0 || t.low >= 0) {
            c.longest = std::max(c.longest, t.length);
        }
    }
    return c;
}

void Mouth::draw(Mesh& mesh, int sides) const {
    sides = std::max(sides, 3);
    constexpr int kAlong = 16, kRound = 9;
    // One tube: where its middle runs and how wide it is there.
    const auto tube = [&mesh, sides](const std::vector<V>& at, const std::vector<float>& wide) {
        const int first = static_cast<int>(mesh.points.size()), rings = static_cast<int>(at.size());
        V side{1.0f, 0.0f, 0.0f};
        for (int i = 0; i < rings; ++i) {
            const V& a = at[static_cast<size_t>(std::max(i - 1, 0))];
            const V& b = at[static_cast<size_t>(std::min(i + 1, rings - 1))];
            const V way = droolUnit(b - a, V{0.0f, 0.0f, -1.0f});
            side = side - way * droolDot(side, way);
            side = droolLength(side) > 0.05f ? droolUnit(side, side) : droolUnit(droolCross(way, V{0.0f, 1.0f, 0.1f}), V{0.0f, 1.0f, 0.0f});
            const V up = droolCross(way, side);
            const float run = std::max(droolLength(b - a), 1e-6f);
            const float slope = (wide[static_cast<size_t>(std::min(i + 1, rings - 1))] - wide[static_cast<size_t>(std::max(i - 1, 0))]) / run;
            for (int k = 0; k < sides; ++k) {
                const float turn = 2.0f * kDroolPi * static_cast<float>(k) / static_cast<float>(sides);
                const V round = side * std::cos(turn) + up * std::sin(turn);
                mesh.points.push_back(at[static_cast<size_t>(i)] + round * wide[static_cast<size_t>(i)]);
                mesh.normals.push_back(droolUnit(round - way * slope, round));
                if (i > 0) {
                    const int k1 = (k + 1) % sides, p = first + (i - 1) * sides, q = first + i * sides;
                    for (const int c : {p + k, p + k1, q + k, p + k1, q + k1, q + k}) {
                        mesh.triangles.push_back(c);
                    }
                }
            }
        }
    };
    std::vector<V> at;
    std::vector<float> wide;
    // A ball drawn out into the thread it hangs on.
    const auto ball = [&](const V& mid, const V& way, float r, float thread, float drawn) {
        for (int i = 0; i <= kRound; ++i) {
            const float a = kDroolPi * (0.10f + 0.90f * static_cast<float>(i) / static_cast<float>(kRound));
            const float c = -std::cos(a);
            at.push_back(mid + way * (r * c * (c < 0.0f ? drawn : 1.0f)));
            wide.push_back(std::max(r * std::sin(a) * (c < 0.0f ? 1.0f + 0.35f * c : 1.0f), i == kRound ? 0.0f : thread * 0.6f));
        }
    };
    for (const Bead& b : places_) {
        const float r = droolBall(b.ml);
        if (r > 0.0008f) {
            at.clear();
            wide.clear();
            ball(b.at - V{0.0f, 0.0f, r * 0.35f}, V{0.0f, 0.0f, -1.0f}, r, 0.0f, 1.5f);
            tube(at, wide);
        }
    }
    for (const Thread& t : threads_) {
        at.clear();
        wide.clear();
        const float r = width(t), tip = drop(t);
        const bool holds = t.top >= 0 || t.low >= 0;
        // What holds on below only is drawn from its loose end down to the tooth, the same way round.
        const bool hangs = t.low < 0;
        const float whole = static_cast<float>(kNodes - 1);
        float far = 0.0f;
        for (int k = 1; k < kNodes; ++k) {
            far += droolLength(t.at[k] - t.at[k - 1]);
        }
        const float root = std::min(r * 1.5f + 0.0006f, 0.004f * size_), foot = std::max(far * 0.16f, 0.004f);
        for (int i = 0; i <= kAlong; ++i) {
            const float s = whole * static_cast<float>(i) / static_cast<float>(kAlong);
            const int k = std::min(static_cast<int>(s), kNodes - 2);
            const float f = s - static_cast<float>(k);
            const V& p0 = t.at[std::max(k - 1, 0)];
            const V& p1 = t.at[k];
            const V& p2 = t.at[k + 1];
            const V& p3 = t.at[std::min(k + 2, kNodes - 1)];
            at.push_back((p1 * 2.0f + (p2 - p0) * f + (p0 * 2.0f - p1 * 5.0f + p2 * 4.0f - p3) * (f * f) + (p1 * 3.0f - p0 - p2 * 3.0f + p3) * (f * f * f)) * 0.5f);
            const float along = far * static_cast<float>(i) / static_cast<float>(kAlong);
            // Wider at each tooth it holds on to, and small beads along it, as spittle gathers.
            float w = r;
            w += t.top >= 0 ? root * std::exp(-along / foot * 2.5f) * t.grown : 0.0f;
            w += t.low >= 0 ? root * std::exp(-(far - along) / foot * 2.5f) * t.grown : 0.0f;
            const float bead = std::sin(along * 95.0f / size_ + t.seed * 40.0f);
            w += r * 0.75f * std::pow(std::max(bead, 0.0f), 8.0f) * std::min(1.0f, far / 0.06f);
            if (!holds || (t.top < 0 && i == 0)) {
                w *= static_cast<float>(i) / static_cast<float>(kAlong);  // a torn end runs out thin
            }
            wide.push_back(w);
        }
        if (hangs && tip > 0.0005f) {
            const V way = droolUnit(t.at[kNodes - 1] - t.at[kNodes - 3], V{0.0f, 0.0f, -1.0f});
            // The thread ends where the drop begins.
            while (at.size() > 1 && droolLength(at.back() - t.at[kNodes - 1]) < tip * 1.5f) {
                at.pop_back();
                wide.pop_back();
            }
            ball(t.at[kNodes - 1], way, tip, wide.back(), 1.5f + 0.5f * std::min(1.0f, far / 0.05f));
        } else {
            at.push_back(at.back());
            wide.push_back(0.0f);
        }
        tube(at, wide);
    }
}

}  // namespace colony::drool
