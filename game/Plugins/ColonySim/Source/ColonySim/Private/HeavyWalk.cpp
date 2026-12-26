#include "ColonySim/HeavyWalk.h"

#include <algorithm>
#include <cmath>
#include <cstddef>

namespace colony {

namespace {

constexpr double kStridePi = 3.14159265358979323846;

WalkVec strideAdd(const WalkVec& a, const WalkVec& b) { return {a[0] + b[0], a[1] + b[1], a[2] + b[2]}; }
WalkVec strideSub(const WalkVec& a, const WalkVec& b) { return {a[0] - b[0], a[1] - b[1], a[2] - b[2]}; }
WalkVec strideMul(const WalkVec& a, double k) { return {a[0] * k, a[1] * k, a[2] * k}; }
double strideDot(const WalkVec& a, const WalkVec& b) { return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]; }
WalkVec strideCross(const WalkVec& a, const WalkVec& b) {
    return {a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0]};
}
double strideLen(const WalkVec& a) { return std::sqrt(strideDot(a, a)); }

WalkTurn strideAbout(const WalkVec& axis, double radians) {
    const double s = std::sin(0.5 * radians);
    return {axis[0] * s, axis[1] * s, axis[2] * s, std::cos(0.5 * radians)};
}
WalkTurn strideJoin(const WalkTurn& a, const WalkTurn& b) {  // b first, then a
    return {a[3] * b[0] + a[0] * b[3] + a[1] * b[2] - a[2] * b[1], a[3] * b[1] - a[0] * b[2] + a[1] * b[3] + a[2] * b[0],
            a[3] * b[2] + a[0] * b[1] - a[1] * b[0] + a[2] * b[3], a[3] * b[3] - a[0] * b[0] - a[1] * b[1] - a[2] * b[2]};
}
WalkTurn strideBack(const WalkTurn& q) { return {-q[0], -q[1], -q[2], q[3]}; }
WalkVec strideRotate(const WalkTurn& q, const WalkVec& v) {
    const WalkVec u{q[0], q[1], q[2]};
    const WalkVec t = strideMul(strideCross(u, v), 2.0);
    return strideAdd(strideAdd(v, strideMul(t, q[3])), strideCross(u, t));
}

double strideEase(double t) {
    const double c = std::clamp(t, 0.0, 1.0);
    return c * c * c * (c * (c * 6.0 - 15.0) + 10.0);
}

struct StrideLeg {
    std::vector<int> joints;  // from the hip or shoulder down, without the foot
    std::vector<double> folds;  // which way each folds in the swing, -1 to 1
    int foot = -1;
    WalkVec rest{};           // of the foot
    double phase = 0.0;       // of the cycle: when it comes down
    bool fore = false;
};

}  // namespace

HeavyWalk makeHeavyWalk(const std::vector<WalkBone>& bones, WalkVec up, WalkVec ahead, double perMetre, const HeavyWalkRules& rules) {
    HeavyWalk out;
    const int n = static_cast<int>(bones.size());
    const auto fail = [&out](const char* why) {
        out.why = why;
        return out;
    };
    if (n < 10 || perMetre <= 0.0) {
        return fail("too few bones");
    }
    for (int b = 0; b < n; ++b) {
        if (bones[static_cast<size_t>(b)].parent >= b) {
            return fail("a bone comes before its parent");
        }
    }
    const WalkVec left = strideCross(up, ahead);
    const auto bone = [&bones](int b) -> const WalkBone& { return bones[static_cast<size_t>(b)]; };
    const auto high = [&](int b) { return strideDot(bone(b).at, up) / perMetre; };
    const auto along = [&](int b) { return strideDot(bone(b).at, ahead) / perMetre; };
    std::vector<std::vector<int>> under(static_cast<size_t>(n));
    for (int b = 1; b < n; ++b) {
        if (bone(b).parent >= 0) {
            under[static_cast<size_t>(bone(b).parent)].push_back(b);
        }
    }
    // The middle of the body, seen from the front: most bones of the spine, neck and tail lie on it.
    std::vector<double> sides;
    for (int b = 0; b < n; ++b) {
        sides.push_back(strideDot(bone(b).at, left) / perMetre);
    }
    double wide = 0.0;
    std::vector<double> sorted = sides;
    std::sort(sorted.begin(), sorted.end());
    const double middle = 0.5 * (sorted.front() + sorted.back());
    for (const double s : sides) {
        wide = std::max(wide, std::abs(s - middle));
    }
    const auto side = [&](int b) { return sides[static_cast<size_t>(b)] - middle; };
    // The ground is under the lowest bones off that middle (a trunk may hang lower), the feet are the first bones near it.
    double ground = 1.0e9;
    double top = -1.0e9;
    for (int b = 0; b < n; ++b) {
        if (std::abs(side(b)) > 0.12 * wide) {
            ground = std::min(ground, high(b));
            top = std::max(top, high(b));
        }
    }
    const double tall = top - ground;
    if (tall <= 0.05) {
        return fail("no legs found");
    }
    std::vector<int> low;
    for (int b = 1; b < n; ++b) {
        const int p = bone(b).parent;
        if (std::abs(side(b)) > 0.12 * wide && high(b) - ground < 0.17 * tall && p >= 0 && high(p) - ground >= 0.17 * tall) {
            low.push_back(b);
        }
    }
    if (low.size() < 4) {
        return fail("fewer than four feet found");
    }
    double front = -1.0e9;
    double back = 1.0e9;
    for (const int b : low) {
        front = std::max(front, along(b));
        back = std::min(back, along(b));
    }
    if (front - back < 0.2 * tall) {
        return fail("it doesn't stand on four legs");
    }
    std::array<StrideLeg, 4> legs;  // left hind, left fore, right hind, right fore
    std::array<int, 4> found{0, 0, 0, 0};
    for (const int b : low) {
        const size_t which = (side(b) > 0.0 ? 0u : 2u) + (along(b) > 0.5 * (front + back) ? 1u : 0u);
        ++found[which];
        // Several toes near the ground on one leg: the foot is what they hang on.
        legs[which].foot = found[which] == 1 ? b : bone(b).parent;
    }
    for (const int count : found) {
        if (count == 0) {
            return fail("a leg is missing");
        }
    }
    // A leg goes up from its foot to the last bone that carries no other foot and stands off the middle.
    std::vector<int> feetUnder(static_cast<size_t>(n), 0);
    for (const StrideLeg& leg : legs) {
        for (int b = leg.foot; b >= 0; b = bone(b).parent) {
            ++feetUnder[static_cast<size_t>(b)];
        }
    }
    int body = -1;  // the lowest bone that carries all four
    for (int b = 0; b < n; ++b) {
        if (feetUnder[static_cast<size_t>(b)] == 4) {
            body = b;
        }
    }
    if (body < 0) {
        return fail("the legs hang on no common bone");
    }
    out.body = body;
    double hip = 0.0;
    double hindAt = 0.0;
    double foreAt = 0.0;
    for (size_t l = 0; l < 4; ++l) {
        StrideLeg& leg = legs[l];
        leg.fore = l == 1 || l == 3;
        for (int b = bone(leg.foot).parent; b >= 0 && feetUnder[static_cast<size_t>(b)] == 1 && std::abs(side(b)) > 0.3 * std::abs(side(leg.foot)); b = bone(b).parent) {
            // A twist or helper bone at the same place as its child moves nothing.
            const int below = leg.joints.empty() ? leg.foot : leg.joints.back();
            if (strideLen(strideSub(bone(b).at, bone(below).at)) / perMetre > 0.05 * tall) {
                leg.joints.push_back(b);
            }
        }
        std::reverse(leg.joints.begin(), leg.joints.end());
        if (leg.joints.size() < 2) {
            return fail("a leg has no knee");
        }
        leg.rest = bone(leg.foot).at;
        hip += 0.25 * (high(leg.joints.front()) - ground);
        (leg.fore ? foreAt : hindAt) += 0.5 * along(leg.foot);
        // Joints in the middle fold the way they are bent at rest: a knee ahead, a wrist behind the line of the leg.
        const WalkVec line = strideSub(leg.rest, bone(leg.joints.front()).at);
        for (size_t j = 0; j < leg.joints.size(); ++j) {
            double way = 0.0;
            if (j > 0) {
                const WalkVec to = strideSub(bone(leg.joints[j]).at, bone(leg.joints.front()).at);
                const double share = strideDot(to, up) / strideDot(line, up);
                const double off = strideDot(strideSub(to, strideMul(line, share)), ahead) / perMetre;
                const bool last = j + 1 == leg.joints.size();
                // The wrist of a foreleg always folds the foot back under it, a hind knee always comes forward.
                way = leg.fore ? (last ? -1.0 : (off >= 0.0 ? -0.2 : 0.2)) : (j == 1 ? -1.0 : 0.35);
            }
            leg.folds.push_back(way);
        }
    }
    out.feet = {legs[0].foot, legs[1].foot, legs[2].foot, legs[3].foot};
    legs[0].phase = 0.0;
    legs[1].phase = rules.foreAfterHind;
    legs[2].phase = 0.5;
    legs[3].phase = 0.5 + rules.foreAfterHind;

    // The hind foot comes down where the forefoot of its side stood: that fixes the stride. Hind down at 0, the print was
    // made 1 - foreAfterHind of a cycle before by a foot standing `apart` further on.
    const double apart = std::max(0.1, foreAt - hindAt);
    // But no further than its legs reach with a little bend left in them.
    constexpr double kStrideLower = 0.035;  // of the hip's height: how much lower it walks than it stands
    double reach = 1.0e9;
    for (StrideLeg& leg : legs) {
        double length = 0.0;
        for (size_t j = 0; j < leg.joints.size(); ++j) {
            const int next = j + 1 < leg.joints.size() ? leg.joints[j + 1] : leg.foot;
            length += strideLen(strideSub(bone(next).at, bone(leg.joints[j]).at)) / perMetre;
        }
        const WalkVec line = strideSub(leg.rest, bone(leg.joints.front()).at);
        const double down = -strideDot(line, up) / perMetre - (kStrideLower - rules.bob) * hip;
        const double off = std::abs(strideDot(line, left)) / perMetre + rules.sway * hip;
        // It steps as far before its hip as behind, wherever it stands at rest.
        leg.rest = strideSub(leg.rest, strideMul(ahead, strideDot(line, ahead)));
        const double most = 0.995 * length;
        reach = std::min(reach, std::sqrt(std::max(0.0, most * most - down * down - off * off)));
    }
    if (reach < 0.1 * hip) {
        return fail("its legs are straight as posts at rest: no room to step");
    }
    out.strideM = std::min(apart / (1.0 - rules.foreAfterHind), 2.0 * reach / rules.onGround);
    out.metresPerSecond = rules.metresPerSecond > 0.0 ? rules.metresPerSecond : std::sqrt(rules.froude * 9.81 * hip);
    out.seconds = out.strideM / out.metresPerSecond;

    // The chains that only follow: the trunk (ahead, on the middle), the tail (behind), the ears (out to the sides, high).
    const auto chainTo = [&](int tip, const auto& stop) {
        std::vector<int> chain;
        for (int b = tip; b >= 0 && !stop(b); b = bone(b).parent) {
            chain.push_back(b);
        }
        std::reverse(chain.begin(), chain.end());
        return chain;
    };
    int nose = -1;
    int tailTip = -1;
    std::vector<int> ears;
    for (int b = 0; b < n; ++b) {
        if (!under[static_cast<size_t>(b)].empty() || feetUnder[static_cast<size_t>(b)] > 0) {
            continue;
        }
        bool onLeg = false;
        for (int p = b; p >= 0; p = bone(p).parent) {
            onLeg = onLeg || feetUnder[static_cast<size_t>(p)] == 1;
        }
        if (onLeg) {
            continue;
        }
        if (std::abs(side(b)) < 0.2 * wide) {
            if (along(b) > foreAt && (nose < 0 || high(b) < high(nose))) {
                nose = b;
            }
            if (along(b) < hindAt && (tailTip < 0 || high(b) < high(tailTip))) {
                tailTip = b;
            }
        } else if (along(b) > foreAt && high(b) > ground + 0.5 * tall) {
            ears.push_back(b);
        }
    }
    std::vector<int> neck;
    if (nose >= 0) {
        std::vector<int> all = chainTo(nose, [&](int b) { return feetUnder[static_cast<size_t>(b)] > 0; });
        // A trunk is a chain of four bones and more that all hang on each other alone.
        size_t root = all.size();
        while (root > 0 && under[static_cast<size_t>(all[root - 1])].size() <= 1) {
            --root;
        }
        if (all.size() - root >= 4) {
            out.trunk.assign(all.begin() + static_cast<std::ptrdiff_t>(root), all.end());
            neck.assign(all.begin(), all.begin() + static_cast<std::ptrdiff_t>(root));
        } else {
            neck = all;
        }
    }
    const std::vector<int> tail = tailTip >= 0 ? chainTo(tailTip, [&](int b) { return feetUnder[static_cast<size_t>(b)] > 0; }) : std::vector<int>{};

    const int frames = std::max(8, rules.frames);
    out.turns.assign(static_cast<size_t>(n), {});
    out.places.assign(static_cast<size_t>(n), {});
    out.points.assign(static_cast<size_t>(n), {});
    std::vector<WalkTurn> turned(static_cast<size_t>(n));   // each bone's turn away from its rest, in the model's space
    std::vector<WalkVec> at(static_cast<size_t>(n));
    std::vector<WalkTurn> own(static_cast<size_t>(n));      // the part of it this rule adds at that bone
    const double unit = hip * perMetre;
    const auto pose = [&](int from) {
        for (int b = from; b < n; ++b) {
            const size_t i = static_cast<size_t>(b);
            const int p = bone(b).parent;
            if (p < 0) {
                if (b != body) {
                    at[i] = bone(b).at;
                }
                turned[i] = own[i];
                continue;
            }
            const size_t q = static_cast<size_t>(p);
            if (b != body) {
                at[i] = strideAdd(at[q], strideRotate(turned[q], strideSub(bone(b).at, bone(p).at)));
            }
            turned[i] = strideJoin(own[i], turned[q]);
        }
    };
    // A trunk longer than its head is high is carried with the tip curled forward, off the ground.
    double curl = 0.0;
    const auto curled = [&](size_t k) {
        const double from = static_cast<double>(k + 1) / static_cast<double>(out.trunk.size());
        return strideAbout(left, -curl * from * from * from * from);
    };
    for (; !out.trunk.empty() && curl < 1.6; curl += 0.02) {
        WalkTurn q{0.0, 0.0, 0.0, 1.0};
        WalkVec p = bone(out.trunk.front()).at;
        double lowest = 1.0e9;
        for (size_t k = 0; k + 1 < out.trunk.size(); ++k) {
            q = strideJoin(curled(k), q);
            p = strideAdd(p, strideRotate(q, strideSub(bone(out.trunk[k + 1]).at, bone(out.trunk[k]).at)));
            lowest = std::min(lowest, strideDot(p, up) / perMetre);
        }
        if (lowest > ground + (kStrideLower + 0.07) * hip) {
            break;
        }
    }
    std::array<WalkVec, 4> print{};  // where each standing foot's print is, as the ground moves back
    for (int f = 0; f <= frames; ++f) {
        const double t = static_cast<double>(f % frames) / static_cast<double>(frames);
        const double w = 2.0 * kStridePi * t;
        for (WalkTurn& q : own) {
            q = {0.0, 0.0, 0.0, 1.0};
        }
        // The back: a little lower than it stands at rest (the legs reach out), lowest as a fore and a hind foot come down
        // together, shifted over the feet that carry it.
        const WalkVec shift = strideAdd(strideMul(up, unit * (-kStrideLower + rules.bob * std::cos(2.0 * w - 1.1))),
                                        strideMul(left, unit * rules.sway * std::sin(w + 0.35)));
        at[static_cast<size_t>(body)] = strideAdd(bone(body).at, shift);
        const double rad = kStridePi / 180.0;
        own[static_cast<size_t>(body)] = strideJoin(strideAbout(ahead, 0.7 * rad * std::sin(w + 0.35)), strideAbout(up, 1.1 * rad * std::sin(w + 1.2)));
        for (size_t k = 0; k < neck.size(); ++k) {
            const double share = 1.0 / static_cast<double>(neck.size());
            const double lag = 0.35 * static_cast<double>(k) * share;
            own[static_cast<size_t>(neck[k])] =
                strideJoin(strideAbout(left, share * rules.headNod * rad * std::sin(2.0 * w - 0.6 - lag)),
                           strideAbout(up, share * rules.headSway * rad * std::sin(w - 0.5 - lag)));
        }
        for (size_t k = 0; k < out.trunk.size(); ++k) {
            // A hanging rope: it swings once a cycle after the head, the tip last.
            const double share = 1.0 / static_cast<double>(out.trunk.size());
            const double lag = 1.7 * (static_cast<double>(k) + 1.0) * share;
            own[static_cast<size_t>(out.trunk[k])] =
                strideJoin(strideJoin(strideAbout(ahead, share * rules.trunkSwing * rad * std::sin(w - 0.6 - lag)), curled(k)),
                           strideAbout(left, 0.35 * share * rules.trunkSwing * rad * std::sin(2.0 * w - lag)));
        }
        for (size_t k = 0; k < tail.size(); ++k) {
            const double share = 1.0 / static_cast<double>(tail.size());
            own[static_cast<size_t>(tail[k])] = strideAbout(ahead, share * rules.tailSwing * rad * std::sin(w + 0.9 - 1.4 * static_cast<double>(k) * share));
        }
        for (const int ear : ears) {
            const double way = side(ear) > 0.0 ? 1.0 : -1.0;
            own[static_cast<size_t>(ear)] = strideAbout(up, way * rules.earFlap * rad * std::sin(w - 1.0 + (way > 0.0 ? 0.0 : 0.4)));
        }
        pose(0);
        for (size_t l = 0; l < 4; ++l) {
            const StrideLeg& leg = legs[l];
            double u = t - leg.phase;
            u -= std::floor(u);
            const double half = 0.5 * out.strideM * rules.onGround * perMetre;
            const bool stands = u < rules.onGround;
            const double s = stands ? u / rules.onGround : (u - rules.onGround) / (1.0 - rules.onGround);
            WalkVec goal = leg.rest;
            double roll = 0.0;  // degrees the foot tips on its toes
            double swing = 0.0;
            double rise = 0.0;
            if (stands) {
                goal = strideAdd(goal, strideMul(ahead, half * (1.0 - 2.0 * s)));
                // The heel comes up as the leg trails, the toes stay in the print.
                const double off = strideEase((s - 0.72) / 0.28);
                roll = 16.0 * off - 9.0 * (1.0 - strideEase(s / 0.16));  // (it lands on the heel)
                rise = 0.035 * off;
            } else {
                // Off slowly, quick through the middle, set down gently; still moving back with the ground at both ends.
                const double back0 = rules.onGround > 0.0 ? -2.0 * half / rules.onGround * (1.0 - rules.onGround) : 0.0;  // per unit s
                const double h00 = 2.0 * s * s * s - 3.0 * s * s + 1.0;
                const double h10 = s * s * s - 2.0 * s * s + s;
                const double h01 = -2.0 * s * s * s + 3.0 * s * s;
                const double h11 = s * s * s - s * s;
                goal = strideAdd(goal, strideMul(ahead, h00 * -half + h10 * back0 + h01 * half + h11 * back0));
                swing = std::sin(kStridePi * std::pow(s, 0.85));
                rise = 0.035 * (1.0 - strideEase(s * 1.6)) + rules.lift * swing * swing;
                roll = 16.0 * (1.0 - strideEase(s * 1.3)) + (leg.fore ? 22.0 : 10.0) * swing * swing * (1.0 - s) - 9.0 * strideEase((s - 0.6) / 0.4);
            }
            goal = strideAdd(goal, strideMul(up, rise * unit));
            // Fold the middle joints, then turn the chain about the hip and them until the foot is there.
            const size_t many = leg.joints.size();
            std::vector<double> turns(many + 1, 0.0);
            for (size_t j = 0; j < many; ++j) {
                turns[j] = leg.folds[j] * rules.fold * rad * swing * swing;
            }
            std::vector<WalkVec> joint(many + 1);
            std::vector<WalkVec> axis(many + 1);
            const WalkTurn above = turned[static_cast<size_t>(bone(leg.joints.front()).parent)];
            const WalkVec hipAt = at[static_cast<size_t>(leg.joints.front())];
            const auto reachOut = [&]() {
                WalkTurn q = strideJoin(strideAbout(ahead, turns[many]), above);
                WalkVec p = hipAt;
                for (size_t j = 0; j < many; ++j) {
                    joint[j] = p;
                    axis[j] = left;
                    q = strideJoin(strideAbout(left, turns[j]), q);
                    const int next = j + 1 < many ? leg.joints[j + 1] : leg.foot;
                    p = strideAdd(p, strideRotate(q, strideSub(bone(next).at, bone(leg.joints[j]).at)));
                }
                joint[many] = hipAt;
                axis[many] = ahead;
                return p;
            };
            for (int pass = 0; pass < 40; ++pass) {
                const WalkVec foot = reachOut();
                const WalkVec miss = strideSub(goal, foot);
                if (strideLen(miss) < 1.0e-5 * unit) {
                    break;
                }
                // Damped least squares: the miss shared out over the joints, the hip taking most.
                double m[3][3] = {{0.0, 0.0, 0.0}, {0.0, 0.0, 0.0}, {0.0, 0.0, 0.0}};
                std::vector<WalkVec> pull(many + 1);
                std::vector<double> weight(many + 1, 0.55);
                weight[0] = 1.0;
                weight[many] = 1.0;
                for (size_t j = 0; j <= many; ++j) {
                    pull[j] = strideCross(axis[j], strideSub(foot, joint[j]));
                    for (size_t r = 0; r < 3; ++r) {
                        for (size_t c = 0; c < 3; ++c) {
                            m[r][c] += weight[j] * pull[j][r] * pull[j][c];
                        }
                    }
                }
                const double damp = 1.0e-3 * unit * unit;
                for (size_t r = 0; r < 3; ++r) {
                    m[r][r] += damp;
                }
                const double det = m[0][0] * (m[1][1] * m[2][2] - m[1][2] * m[2][1]) - m[0][1] * (m[1][0] * m[2][2] - m[1][2] * m[2][0]) +
                                   m[0][2] * (m[1][0] * m[2][1] - m[1][1] * m[2][0]);
                if (std::abs(det) < 1.0e-30) {
                    break;
                }
                const WalkVec x{(miss[0] * (m[1][1] * m[2][2] - m[1][2] * m[2][1]) - m[0][1] * (miss[1] * m[2][2] - m[1][2] * miss[2]) +
                                 m[0][2] * (miss[1] * m[2][1] - m[1][1] * miss[2])) / det,
                                (m[0][0] * (miss[1] * m[2][2] - m[1][2] * miss[2]) - miss[0] * (m[1][0] * m[2][2] - m[1][2] * m[2][0]) +
                                 m[0][2] * (m[1][0] * miss[2] - miss[1] * m[2][0])) / det,
                                (m[0][0] * (m[1][1] * miss[2] - miss[1] * m[2][1]) - m[0][1] * (m[1][0] * miss[2] - miss[1] * m[2][0]) +
                                 miss[0] * (m[1][0] * m[2][1] - m[1][1] * m[2][0])) / det};
                for (size_t j = 0; j <= many; ++j) {
                    turns[j] += std::clamp(weight[j] * strideDot(pull[j], x), -0.2, 0.2);
                }
            }
            const WalkVec got = reachOut();
            out.worstReachM = std::max(out.worstReachM, strideLen(strideSub(got, goal)) / perMetre);
            for (size_t j = 0; j < many; ++j) {
                WalkTurn q = strideAbout(left, turns[j]);
                if (j == 0) {
                    q = strideJoin(q, strideAbout(ahead, turns[many]));
                }
                own[static_cast<size_t>(leg.joints[j])] = q;
            }
            pose(leg.joints.front());
            // The sole stays flat on the ground but for the roll onto the toes.
            const size_t foot = static_cast<size_t>(leg.foot);
            const WalkTurn flat = strideAbout(left, roll * rad);
            own[foot] = strideJoin(flat, strideBack(turned[static_cast<size_t>(bone(leg.foot).parent)]));
            // The toes stay flat while the heel lifts.
            for (const int toe : under[foot]) {
                own[static_cast<size_t>(toe)] = strideAbout(left, -std::max(0.0, roll) * rad * (stands ? 1.0 : 0.4));
            }
            pose(leg.foot);
            const WalkVec onGroundNow = strideSub(at[foot], strideMul(ahead, -out.strideM * perMetre * u));
            if (f == 0 || (stands && u < 1.0 / static_cast<double>(frames))) {
                print[l] = onGroundNow;
            } else if (stands) {
                const WalkVec slid = strideSub(onGroundNow, print[l]);
                const double flatSlide = std::hypot(strideDot(slid, ahead), strideDot(slid, left)) / perMetre;
                out.worstSlideM = std::max(out.worstSlideM, flatSlide);
            }
        }
        for (int b = 0; b < n; ++b) {
            const size_t i = static_cast<size_t>(b);
            const WalkTurn now = strideJoin(turned[i], bone(b).turn);
            const int p = bone(b).parent;
            if (p < 0) {
                out.turns[i].push_back(now);
                out.places[i].push_back(at[i]);
            } else {
                const size_t q = static_cast<size_t>(p);
                const WalkTurn parent = strideBack(strideJoin(turned[q], bone(p).turn));
                out.turns[i].push_back(strideJoin(parent, now));
                out.places[i].push_back(strideRotate(parent, strideSub(at[i], at[q])));
            }
            // The same way round as the key before, so an animation blends the short way.
            std::vector<WalkTurn>& keys = out.turns[i];
            if (keys.size() > 1) {
                WalkTurn& last = keys.back();
                const WalkTurn& before = keys[keys.size() - 2];
                if (last[0] * before[0] + last[1] * before[1] + last[2] * before[2] + last[3] * before[3] < 0.0) {
                    last = {-last[0], -last[1], -last[2], -last[3]};
                }
            }
            out.points[i].push_back(at[i]);
        }
    }
    out.ok = true;
    return out;
}

}  // namespace colony
