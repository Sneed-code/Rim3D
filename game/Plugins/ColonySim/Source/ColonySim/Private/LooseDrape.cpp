#include "ColonySim/Loose.h"

#include <algorithm>
#include <array>
#include <cmath>

// Worn cloth on a limp body (docs/design/loose-things.md, "Cloth on the dead").
namespace colony::loose {

namespace {

constexpr float kDrapeStep = 1.0f / 90.0f;
constexpr int kDrapePasses = 6;
constexpr float kDrapeFall = 9.8f;
constexpr float kDrapeAir = 1.6f;       // how fast the air stops it, per second
constexpr float kDrapeThick = 0.012f;   // over the ground it lies on, and over a limb in it
constexpr float kDrapeGives = 1.06f;    // how much wider than it was cut it can be pulled...
constexpr float kDrapeFolds = 0.35f;    // ...and how narrow it folds
constexpr float kDrapeLeash = 0.3f;    // how far off its legs' way it hangs and folds, as a share of how far it was from them
constexpr float kDrapePulls = 0.12f;    // how much longer or shorter than it was cut a leg may pull it
constexpr float kDrapeWeave = 0.085f;  // no hole in it is wider: a knee doesn't fit through
constexpr float kDrapeQuiet = 0.03f;    // metres a second: it lies

V3 drapeLess(const V3& a, const V3& b) { return {a.x - b.x, a.y - b.y, a.z - b.z}; }
V3 drapeAlong(const V3& a, const V3& b, float t) { return {a.x + b.x * t, a.y + b.y * t, a.z + b.z * t}; }
float drapeDot(const V3& a, const V3& b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
float drapeLong(const V3& a) { return std::sqrt(drapeDot(a, a)); }
V3 drapePut(const Pose& pose, const V3& p) { return drapeAlong(pose.at, turn(pose.turned, p), 1.0f); }

Quat drapeTimes(const Quat& a, const Quat& b) {
    return {a.w * b.x + a.x * b.w + a.y * b.z - a.z * b.y, a.w * b.y - a.x * b.z + a.y * b.w + a.z * b.x,
            a.w * b.z + a.x * b.y - a.y * b.x + a.z * b.w, a.w * b.w - a.x * b.x - a.y * b.y - a.z * b.z};
}

// The shortest turn from one direction to another (neither need be a unit).
Quat drapeSwing(const V3& from, const V3& to) {
    const float l = drapeLong(from) * drapeLong(to);
    if (l < 1e-9f) return {};
    const float along = drapeDot(from, to) / l;
    if (along < -0.9999f) {
        // Right about: over any side.
        const V3 side = std::fabs(from.x) < std::fabs(from.z) ? V3{0.0f, -from.z, from.y} : V3{-from.y, from.x, 0.0f};
        const float s = std::max(drapeLong(side), 1e-6f);
        return {side.x / s, side.y / s, side.z / s, 0.0f};
    }
    Quat q{(from.y * to.z - from.z * to.y) / l, (from.z * to.x - from.x * to.z) / l, (from.x * to.y - from.y * to.x) / l, 1.0f + along};
    const float n = std::sqrt(q.x * q.x + q.y * q.y + q.z * q.z + q.w * q.w);
    return {q.x / n, q.y / n, q.z / n, q.w / n};
}

V3 drapeNearest(const V3& p, const V3& a, const V3& b) {
    const V3 ab = drapeLess(b, a);
    const float t = std::clamp(drapeDot(drapeLess(p, a), ab) / std::max(drapeDot(ab, ab), 1e-9f), 0.0f, 1.0f);
    return drapeAlong(a, ab, t);
}

// Two lines at their nearest: how far along each (0 to 1), and the way from the first to the second.
struct DrapeNear {
    float s = 0.0f, t = 0.0f;
    V3 way;
};

DrapeNear drapeNearest(const V3& a, const V3& b, const V3& c, const V3& d) {
    const V3 u = drapeLess(b, a);
    const V3 v = drapeLess(d, c);
    const V3 w = drapeLess(a, c);
    const float uu = std::max(drapeDot(u, u), 1e-9f);
    const float vv = std::max(drapeDot(v, v), 1e-9f);
    const float uv = drapeDot(u, v);
    const float uw = drapeDot(u, w);
    const float vw = drapeDot(v, w);
    const float flat = uu * vv - uv * uv;
    DrapeNear r;
    r.s = flat > 1e-6f * uu * vv ? std::clamp((uv * vw - uw * vv) / flat, 0.0f, 1.0f) : 0.5f;
    r.t = std::clamp((uv * r.s + vw) / vv, 0.0f, 1.0f);
    r.s = std::clamp((uv * r.t - uw) / uu, 0.0f, 1.0f);
    r.way = drapeLess(drapeAlong(c, v, r.t), drapeAlong(a, u, r.s));
    return r;
}

}  // namespace

Drape::Drape(const std::vector<Bone>& bones, const Limbs& limbs, const std::vector<Pose>& drawn) {
    const size_t n = bones.size();
    strandOf_.assign(n, -1);
    if (limbs.drapes.size() != n || limbs.partOf.size() != n || drawn.size() != n) return;
    std::vector<int> depth;  // of each knot
    for (size_t i = 0; i < n; ++i) {
        if (limbs.drapes[i] == 0) continue;
        Strand s;
        s.bone = i;
        const int up = bones[i].parent;
        s.on = up >= 0 ? strandOf_[static_cast<size_t>(up)] : -1;
        // Where it ends: where the next one starts, else at the far end of its own skin.
        V3 end = bones[i].at;
        bool found = false;
        for (size_t k = i + 1; k < n && !found; ++k) {
            if (bones[k].parent == static_cast<int>(i) && limbs.drapes[k] != 0 && drapeLong(drapeLess(bones[k].at, bones[i].at)) > 0.01f) {
                end = bones[k].at;
                found = true;
            }
        }
        float far = 0.0f;
        for (const V3& p : bones[i].skin) {
            const float l = drapeLong(drapeLess(p, bones[i].at));
            if (!found && l > far) {
                far = l;
                end = p;
            }
        }
        if (drapeLong(drapeLess(end, bones[i].at)) < 0.01f) {
            const V3 on = up >= 0 ? drapeLess(bones[i].at, bones[static_cast<size_t>(up)].at) : V3{0.0f, 0.0f, -0.1f};
            end = drapeAlong(bones[i].at, on, drapeLong(on) > 0.01f ? 0.8f : 0.0f);
            if (drapeLong(on) <= 0.01f) end.z -= 0.1f;
        }
        const auto knot = [&](const V3& made, int over, int down) {
            Knot k;
            k.up = over;
            k.part = limbs.partOf[i];
            k.made = made;
            k.at = k.was = drapePut(drawn[i], made);
            if (over >= 0) k.length = drapeLong(drapeLess(made, knots_[static_cast<size_t>(over)].made));
            knots_.push_back(k);
            depth.push_back(down);
            return static_cast<int>(knots_.size()) - 1;
        };
        if (s.on >= 0) {
            s.from = strands_[static_cast<size_t>(s.on)].to;
        } else {
            s.from = knot(bones[i].at, -1, 0);
        }
        s.to = knot(end, s.from, depth[static_cast<size_t>(s.from)] + 1);
        s.now = drawn[i];
        strandOf_[i] = static_cast<int>(strands_.size());
        strands_.push_back(s);
    }
    if (knots_.empty()) return;
    // One cloth: each knot is sewn to its nearest two in the same row.
    for (size_t a = 0; a < knots_.size(); ++a) {
        int best[2] = {-1, -1};
        float near[2] = {1e9f, 1e9f};
        for (size_t b = 0; b < knots_.size(); ++b) {
            if (a == b || depth[a] != depth[b] || depth[a] == 0 || knots_[a].part != knots_[b].part) continue;  // (a sleeve is not sewn to the hem)
            const float d = drapeLong(drapeLess(knots_[a].made, knots_[b].made));
            if (d < near[0]) {
                near[1] = near[0];
                best[1] = best[0];
                near[0] = d;
                best[0] = static_cast<int>(b);
            } else if (d < near[1]) {
                near[1] = d;
                best[1] = static_cast<int>(b);
            }
        }
        for (int k = 0; k < 2; ++k) {
            if (best[k] < 0 || near[k] > 2.2f * knots_[a].length || near[k] > 1.8f * near[0]) continue;
            const Seam seam{std::min(static_cast<int>(a), best[k]), std::max(static_cast<int>(a), best[k]), near[k]};
            if (std::none_of(seams_.begin(), seams_.end(), [&seam](const Seam& s) { return s.a == seam.a && s.b == seam.b; })) seams_.push_back(seam);
        }
    }
    // What hangs from two that are sewn together is sewn together too, down to the hem.
    for (size_t at = 0; at < seams_.size(); ++at) {
        const Seam over = seams_[at];
        for (size_t a = 0; a < knots_.size(); ++a) {
            if (knots_[a].up != over.a) continue;
            for (size_t b = 0; b < knots_.size(); ++b) {
                if (knots_[b].up != over.b) continue;
                const Seam seam{static_cast<int>(std::min(a, b)), static_cast<int>(std::max(a, b)), drapeLong(drapeLess(knots_[a].made, knots_[b].made))};
                if (seam.wide > 3.0f * over.wide) continue;
                if (std::none_of(seams_.begin(), seams_.end(), [&seam](const Seam& s) { return s.a == seam.a && s.b == seam.b; })) seams_.push_back(seam);
            }
        }
    }
    // What is in it: each bone's flesh as a rounded rod.
    for (size_t i = 0; i < n; ++i) {
        const std::vector<V3>& skin = bones[i].skin;
        if (limbs.drapes[i] != 0) continue;
        if (skin.size() < 12) {
            // A leg nobody ever sees has no flesh: a rod as readLimbs gives it.
            for (size_t k = i + 1; k < n; ++k) {
                const float l = drapeLong(drapeLess(bones[k].at, bones[i].at));
                if (bones[k].parent != static_cast<int>(i) || limbs.drapes[k] != 0 || l < 0.2f) continue;
                limbs_.push_back({limbs.partOf[i], bones[i].at, bones[k].at, l * 0.15f, {}, {}, {}});
                break;
            }
            continue;
        }
        V3 middle;
        for (const V3& p : skin) middle = drapeAlong(middle, p, 1.0f / static_cast<float>(skin.size()));
        Limb limb;
        limb.part = limbs.partOf[i];
        limb.a = bones[i].at;
        limb.b = drapeAlong(bones[i].at, drapeLess(middle, bones[i].at), 1.8f);
        // It ends at its next joint, not past it: a knee that bends takes no piece of the thigh along.
        for (size_t k = i + 1; k < n; ++k) {
            if (bones[k].parent != static_cast<int>(i) || limbs.drapes[k] != 0) continue;
            const V3 way = drapeLess(bones[k].at, bones[i].at);
            const V3 mid = drapeLess(middle, bones[i].at);
            if (drapeLong(way) < 0.2f || drapeDot(way, mid) < 0.9f * drapeLong(way) * drapeLong(mid)) continue;
            limb.b = bones[k].at;
            break;
        }
        std::vector<float> off;
        off.reserve(skin.size());
        for (const V3& p : skin) off.push_back(drapeLong(drapeLess(p, drapeNearest(p, limb.a, limb.b))));
        std::nth_element(off.begin(), off.begin() + static_cast<std::ptrdiff_t>(off.size() * 2 / 5), off.end());
        limb.wide = off[off.size() * 2 / 5];
        if (limb.wide < 0.02f) continue;
        limbs_.push_back(limb);
    }
    for (Knot& k : knots_) {
        for (const Limb& limb : limbs_) {
            // Never farther than it was cut: a tight sleeve is not blown off its arm.
            k.room.push_back(std::min(limb.wide + kDrapeThick, drapeLong(drapeLess(k.made, drapeNearest(k.made, limb.a, limb.b)))));
        }
    }
    wear(bones, limbs);
    weave();
}

void Drape::weave() {
    const auto made = [this](int a, int b, float t) {
        const V3& from = knots_[static_cast<size_t>(a)].made;
        return drapeAlong(from, drapeLess(knots_[static_cast<size_t>(b)].made, from), t);
    };
    const auto thread = [&](const Thread& t) {
        for (const auto& ride : knots_[static_cast<size_t>(t.d)].rides) {
            const Limb& l = limbs_[static_cast<size_t>(ride.first)];
            const float far = drapeLong(drapeNearest(l.a, l.b, made(t.a, t.b, t.ab), made(t.c, t.d, t.cd)).way);
            passes_.push_back({static_cast<int>(threads_.size()), ride.first, std::min(l.wide + kDrapeThick, far), 0});
        }
        threads_.push_back(t);
    };
    for (const Strand& s : strands_) thread({s.from, s.from, s.to, s.to, 0.0f, 0.0f});
    for (const Seam& s : seams_) {
        thread({s.a, s.a, s.b, s.b, 0.0f, 0.0f});
        const int ua = knots_[static_cast<size_t>(s.a)].up;
        const int ub = knots_[static_cast<size_t>(s.b)].up;
        if (ua < 0 || ub < 0) continue;
        const int across = static_cast<int>(std::max(knots_[static_cast<size_t>(s.a)].length, knots_[static_cast<size_t>(s.b)].length) / kDrapeWeave);
        for (int k = 1; k <= across; ++k) {
            const float t = static_cast<float>(k) / static_cast<float>(across + 1);
            thread({ua, s.a, ub, s.b, t, t});
        }
        const int down = static_cast<int>(s.wide / kDrapeWeave);
        for (int k = 1; k <= down; ++k) {
            const float t = static_cast<float>(k) / static_cast<float>(down + 1);
            thread({ua, ub, s.a, s.b, t, t});
        }
    }
}

// Pushes the threads clear of the limbs that are in the cloth.
void Drape::part(const std::vector<float>& ground, bool look) {
    for (Pass& p : passes_) {
        if (look && p.rests > 0) --p.rests;
        if (p.rests > 0) continue;
        const Limb& l = limbs_[static_cast<size_t>(p.limb)];
        const Thread& t = threads_[static_cast<size_t>(p.thread)];
        const std::array<int, 4> of{t.a, t.b, t.c, t.d};
        const auto knot = [&](size_t k) -> Knot& { return knots_[static_cast<size_t>(of[k])]; };
        const V3 one = drapeAlong(knot(0).at, drapeLess(knot(1).at, knot(0).at), t.ab);
        const V3 two = drapeAlong(knot(2).at, drapeLess(knot(3).at, knot(2).at), t.cd);
        const DrapeNear now = drapeNearest(l.atA, l.atB, one, two);
        const float far = drapeLong(now.way);
        if (look) p.rests = static_cast<int>((far - p.room - 0.1f) / (18.0f * kDrapeStep));  // (each goes 9 m/s at the most)
        if (far < 1e-5f || far >= p.room) continue;
        std::array<float, 4> share{(1.0f - now.t) * (1.0f - t.ab), (1.0f - now.t) * t.ab, now.t * (1.0f - t.cd), now.t * t.cd};
        float all = 0.0f;
        float low = 1e9f;
        for (size_t k = 0; k < 4; ++k) {
            if (share[k] > 0.0f) low = std::min(low, knot(k).at.z - ground[static_cast<size_t>(of[k])]);
            if (knot(k).up < 0) share[k] = 0.0f;
            all += share[k] * share[k];
        }
        // Between a limb and the ground there is no room for it.
        if (all < 0.02f || (now.way.z < 0.0f && low < 0.02f)) continue;
        const float needs = std::min(p.room - far, 0.12f);
        for (size_t k = 0; k < 4; ++k) knot(k).at = drapeAlong(knot(k).at, now.way, needs * share[k] / (far * std::max(all, 0.15f)));
    }
}

// The limbs a cloth goes all the way round (the legs in a robe, the arm in a sleeve) take it along, as a trouser leg goes with its leg:
// there they are always in it, however they fall. It hangs and folds freely only so far from there that it can't come to their other side.
void Drape::wear(const std::vector<Bone>& bones, const Limbs& limbs) {
    const auto below = [&](int part, int top) {
        if (part == top) return false;
        size_t at = 0;
        while (at < bones.size() && limbs.partOf[at] != part) ++at;  // (its first bone)
        for (int up = at < bones.size() ? static_cast<int>(at) : -1; up >= 0; up = bones[static_cast<size_t>(up)].parent) {
            if (limbs.partOf[static_cast<size_t>(up)] == top) return true;
        }
        return false;
    };
    const auto away = [this](const Knot& k, size_t l) { return drapeLess(k.made, drapeNearest(k.made, limbs_[l].a, limbs_[l].b)); };
    for (size_t l = 0; l < limbs_.size(); ++l) {
        // Does the cloth beside it lie on all sides of it?
        const V3 along = drapeLess(limbs_[l].b, limbs_[l].a);
        V3 all;
        float count = 0.0f;
        for (const Knot& k : knots_) {
            if (k.up < 0 || !below(limbs_[l].part, k.part)) continue;
            const float t = drapeDot(drapeLess(k.made, limbs_[l].a), along) / std::max(drapeDot(along, along), 1e-9f);
            const V3 way = away(k, l);
            const float far = drapeLong(way);
            if (t < -0.2f || t > 1.2f || far < 1e-4f) continue;
            all = drapeAlong(all, way, 1.0f / far);
            count += 1.0f;
        }
        if (count < 3.0f || drapeLong(all) > 0.6f * count) continue;
        for (Knot& k : knots_) {
            if (k.up < 0 || !below(limbs_[l].part, k.part)) continue;
            const float far = drapeLong(away(k, l)) + 0.02f;
            k.rides.push_back({static_cast<int>(l), 1.0f / (far * far * far * far)});
        }
    }
    for (Knot& k : knots_) {
        float all = 0.0f;
        k.leash = 1e9f;
        for (const auto& [l, share] : k.rides) {
            all += share;
            k.leash = std::min(k.leash, kDrapeLeash * drapeLong(away(k, static_cast<size_t>(l))));
        }
        for (auto& ride : k.rides) ride.second /= all;
        k.extra = 1.0f;
    }
}

V3 Drape::worn(const Knot& knot) const {
    V3 to;
    for (const auto& [l, share] : knot.rides) to = drapeAlong(to, drapePut(limbs_[static_cast<size_t>(l)].now, knot.made), share);
    return to;
}

const Pose* Drape::bone(size_t index) const {
    return index < strandOf_.size() && strandOf_[index] >= 0 ? &strands_[static_cast<size_t>(strandOf_[index])].now : nullptr;
}

void Drape::tick(const Floor& floor) {
    const float keeps = std::exp(-kDrapeAir * kDrapeStep);
    float fastest = 0.0f;
    for (Knot& k : knots_) {
        if (k.up < 0) continue;
        const V3 went = drapeLess(k.at, k.was);
        k.was = k.at;
        k.at = drapeAlong(k.at, went, keeps);
        k.at.z -= kDrapeFall * kDrapeStep * kDrapeStep;
    }
    const auto low = [&floor](const V3& p) { return floor(p.x, p.y, p.z) + kDrapeThick; };
    for (Knot& k : knots_) {
        if (k.rides.empty()) continue;
        k.home = worn(k);
        k.extra = std::min(k.extra * 0.9f, std::max(drapeLong(drapeLess(k.at, k.home)) - k.leash, 0.0f));
    }
    std::vector<float> ground(knots_.size());
    for (size_t i = 0; i < knots_.size(); ++i) ground[i] = low(knots_[i].at);
    for (int pass = 0; pass < kDrapePasses; ++pass) {
        for (const Seam& s : seams_) {
            Knot& a = knots_[static_cast<size_t>(s.a)];
            Knot& b = knots_[static_cast<size_t>(s.b)];
            const V3 way = drapeLess(b.at, a.at);
            const float l = drapeLong(way);
            const float want = std::clamp(l, s.wide * kDrapeFolds, s.wide * kDrapeGives);
            if (l < 1e-5f || want == l) continue;
            const float each = 0.5f * (l - want) / l;
            a.at = drapeAlong(a.at, way, each);
            b.at = drapeAlong(b.at, way, -each);
        }
        for (size_t i = 0; i < knots_.size(); ++i) {
            Knot& k = knots_[i];
            if (k.up < 0) continue;
            for (size_t l = 0; l < limbs_.size(); ++l) {
                const V3 on = drapeNearest(k.at, limbs_[l].atA, limbs_[l].atB);
                V3 out = drapeLess(k.at, on);
                const float far = drapeLong(out);
                if (far >= k.room[l] || far < 1e-5f) continue;
                // Under a limb that lies on the ground there is no room: it comes out to the side.
                if (k.at.z < ground[i] + 0.02f && out.z < 0.0f) {
                    const float side = std::sqrt(out.x * out.x + out.y * out.y);
                    if (side > 1e-4f) {
                        const float needs = std::sqrt(std::max(k.room[l] * k.room[l] - out.z * out.z, 0.0f));
                        k.at.x = on.x + out.x * std::max(needs / side, 1.0f);
                        k.at.y = on.y + out.y * std::max(needs / side, 1.0f);
                    }
                    continue;
                }
                k.at = drapeAlong(on, out, k.room[l] / far);
            }
        }
        part(ground, pass == 0);
        // From the top down: it never gets longer than it was cut.
        for (size_t i = 0; i < knots_.size(); ++i) {
            Knot& k = knots_[i];
            if (k.up < 0) continue;
            k.at.z = std::max(k.at.z, ground[i]);
            const V3& up = knots_[static_cast<size_t>(k.up)].at;
            const V3 way = drapeLess(k.at, up);
            const float l = drapeLong(way);
            if (l > 1e-5f) k.at = drapeAlong(up, way, k.length / l);
            if (k.rides.empty()) continue;
            const V3& home = k.home;
            const V3 off = drapeLess(k.at, home);
            const float far = drapeLong(off);
            if (far <= k.leash + k.extra) continue;
            k.at = drapeAlong(home, off, (k.leash + k.extra) / far);
            const V3 pulled = drapeLess(k.at, up);
            const float now = drapeLong(pulled);
            const float most = std::clamp(now, k.length * (1.0f - kDrapePulls), k.length * (1.0f + kDrapePulls));
            if (now > 1e-5f && now != most) k.at = drapeAlong(up, pulled, most / now);
        }
    }
    for (size_t i = 0; i < knots_.size(); ++i) {
        Knot& k = knots_[i];
        if (k.up < 0) continue;
        if (k.at.z <= ground[i] + 0.004f) {
            // It lies on the ground and drags.
            k.at.z = std::max(k.at.z, ground[i]);
            k.was.x += (k.at.x - k.was.x) * 0.6f;
            k.was.y += (k.at.y - k.was.y) * 0.6f;
            k.was.z = k.at.z;
        }
        if (lain_ > 1.0f) k.was = drapeAlong(k.was, drapeLess(k.at, k.was), std::min(0.2f * (lain_ - 1.0f), 0.5f));
        // (No knot flies: where a limb was thrown through it, it is only pushed aside.)
        const V3 went = drapeLess(k.at, k.was);
        const float l = drapeLong(went);
        const float most = 9.0f * kDrapeStep;
        if (l > most) k.was = drapeAlong(k.at, went, -most / l);
        fastest = std::max(fastest, std::min(l, most) / kDrapeStep);
    }
    calm_ = fastest < kDrapeQuiet ? calm_ + kDrapeStep : 0.0f;
    lain_ += kDrapeStep;
}

void Drape::step(float seconds, const std::vector<Pose>& parts, const Floor& floor) {
    if (knots_.empty() || parts.empty() || !floor) return;
    const auto on = [&parts](int part) -> const Pose& { return parts[std::min(static_cast<size_t>(std::max(part, 0)), parts.size() - 1)]; };
    owed_ = std::min(owed_ + seconds, 0.1f);
    const int ticks = static_cast<int>(owed_ / kDrapeStep);
    owed_ -= static_cast<float>(ticks) * kDrapeStep;
    bool moved = false;
    // The body moves on evenly through the ticks of a frame.
    for (int t = 1; t <= ticks; ++t) {
        const float share = 1.0f / static_cast<float>(ticks - t + 1);
        for (Knot& k : knots_) {
            if (k.up >= 0) continue;
            const V3 way = drapeLess(drapePut(on(k.part), k.made), k.at);
            moved = moved || drapeLong(way) > 0.002f;
            k.at = drapeAlong(k.at, way, share);
        }
        for (Limb& l : limbs_) {
            l.now = on(l.part);
            const V3 a = drapePut(l.now, l.a);
            const V3 b = drapePut(l.now, l.b);
            l.atA = begun_ ? drapeAlong(l.atA, drapeLess(a, l.atA), share) : a;
            l.atB = begun_ ? drapeAlong(l.atB, drapeLess(b, l.atB), share) : b;
        }
        begun_ = true;
        tick(floor);
    }
    if (moved) calm_ = lain_ = 0.0f;
    turnBones(parts);
}

void Drape::turnBones(const std::vector<Pose>& parts) {
    for (Strand& s : strands_) {
        const Knot& from = knots_[static_cast<size_t>(s.from)];
        const Knot& to = knots_[static_cast<size_t>(s.to)];
        const Quat before = s.on >= 0 ? strands_[static_cast<size_t>(s.on)].now.turned
                                      : parts[std::min(static_cast<size_t>(std::max(from.part, 0)), parts.size() - 1)].turned;
        const V3 hung = turn(before, drapeLess(to.made, from.made));
        s.now.turned = drapeTimes(drapeSwing(hung, drapeLess(to.at, from.at)), before);
        s.now.at = drapeLess(from.at, turn(s.now.turned, from.made));
    }
}

}  // namespace colony::loose
