#include "ColonySim/FirstPersonView.h"

#include "ColonySim/Defs.h"

#include <algorithm>
#include <cmath>

namespace colony::fp {

using arm::add;
using arm::cross;
using arm::dot;
using arm::length;
using arm::normal;
using arm::sub;

namespace {

constexpr double kFpPi = 3.14159265358979323846;
constexpr double kFpRad = kFpPi / 180.0;
const V3 kFpAhead{1.0, 0.0, 0.0};
const V3 kFpRight{0.0, 1.0, 0.0};
const V3 kFpUp{0.0, 0.0, 1.0};

double fpClamp(double v, double lo, double hi) { return std::min(std::max(v, lo), hi); }
double fpSmooth(double t) {
    t = fpClamp(t, 0.0, 1.0);
    return t * t * (3.0 - 2.0 * t);
}
// Smoother still: no jolt where it starts and stops.
double fpGlide(double t) {
    t = fpClamp(t, 0.0, 1.0);
    return t * t * t * (t * (t * 6.0 - 15.0) + 10.0);
}
double fpToward(double from, double to, double rate, double dt) { return from + (to - from) * (1.0 - std::exp(-rate * dt)); }
V3 fpMix(const V3& a, const V3& b, double t) { return add(arm::mul(a, 1.0 - t), arm::mul(b, t)); }

// A damped spring towards `goal` (rate rad/s), in small steps so any frame rate gives the same motion.
void fpSpring(double& x, double& v, double goal, double rate, double damping, double dt) {
    double left = fpClamp(dt, 0.0, 0.25);
    while (left > 0.0) {
        const double h = std::min(left, 1.0 / 240.0);
        left -= h;
        v += (rate * rate * (goal - x) - 2.0 * damping * rate * v) * h;
        x += v * h;
    }
}
void fpSpring(V3& x, V3& v, const V3& goal, double rate, double damping, double dt) {
    fpSpring(x.x, v.x, goal.x, rate, damping, dt);
    fpSpring(x.y, v.y, goal.y, rate, damping, dt);
    fpSpring(x.z, v.z, goal.z, rate, damping, dt);
}

struct FpQuat {
    double w = 1.0, x = 0.0, y = 0.0, z = 0.0;
};

FpQuat fpQuat(const Mat& m) {
    const double a = m.x.x, b = m.y.y, c = m.z.z;
    FpQuat q;
    if (a + b + c > 0.0) {
        const double s = std::sqrt(a + b + c + 1.0) * 2.0;
        q = {0.25 * s, (m.y.z - m.z.y) / s, (m.z.x - m.x.z) / s, (m.x.y - m.y.x) / s};
    } else if (a > b && a > c) {
        const double s = std::sqrt(1.0 + a - b - c) * 2.0;
        q = {(m.y.z - m.z.y) / s, 0.25 * s, (m.y.x + m.x.y) / s, (m.z.x + m.x.z) / s};
    } else if (b > c) {
        const double s = std::sqrt(1.0 + b - a - c) * 2.0;
        q = {(m.z.x - m.x.z) / s, (m.y.x + m.x.y) / s, 0.25 * s, (m.z.y + m.y.z) / s};
    } else {
        const double s = std::sqrt(1.0 + c - a - b) * 2.0;
        q = {(m.x.y - m.y.x) / s, (m.z.x + m.x.z) / s, (m.z.y + m.y.z) / s, 0.25 * s};
    }
    return q;
}

Mat fpMat(const FpQuat& q) {
    Mat m;
    m.x = {1.0 - 2.0 * (q.y * q.y + q.z * q.z), 2.0 * (q.x * q.y + q.w * q.z), 2.0 * (q.x * q.z - q.w * q.y)};
    m.y = {2.0 * (q.x * q.y - q.w * q.z), 1.0 - 2.0 * (q.x * q.x + q.z * q.z), 2.0 * (q.y * q.z + q.w * q.x)};
    m.z = {2.0 * (q.x * q.z + q.w * q.y), 2.0 * (q.y * q.z - q.w * q.x), 1.0 - 2.0 * (q.x * q.x + q.y * q.y)};
    return m;
}

// Axes along a, towards b.
Mat fpFrame(const V3& a, const V3& b) {
    Mat m;
    m.x = normal(a);
    V3 side = sub(b, arm::mul(m.x, dot(b, m.x)));
    if (length(side) < 1e-6) {
        const V3 other = std::fabs(m.x.z) < 0.9 ? kFpUp : kFpAhead;
        side = sub(other, arm::mul(m.x, dot(other, m.x)));
    }
    m.y = normal(side);
    m.z = cross(m.x, m.y);
    return m;
}

V3 fpVec(const Def& def, const std::string& path, const V3& fallback) {
    if (def.count(path.c_str()) < 3) {
        return fallback;
    }
    return {def.numberAt(path.c_str(), 0), def.numberAt(path.c_str(), 1), def.numberAt(path.c_str(), 2)};
}

HandSpot fpSpot(const Def& def, const std::string& path) {
    HandSpot s;
    s.at = fpVec(def, path + ".at", s.at);
    s.fingers = fpVec(def, path + ".fingers", s.fingers);
    s.palm = fpVec(def, path + ".palm", s.palm);
    s.shape = def.text((path + ".shape").c_str(), "Open");
    s.swing = def.number((path + ".swing").c_str(), 0.0);
    return s;
}

// The same shape for other sizes of hand, `sizes`: rows of 26 (size, move, bend, aside, thumb).
constexpr size_t kFpSizeRow = 26;

// "bend": 12 numbers (index, middle, ring, little, three joints each), "aside": 4, "thumb": 6 (bend, aside a joint).
HandShape fpShape(const Def& def, const std::string& path) {
    HandShape s;
    for (int f = 0; f < 4; ++f) {
        for (int j = 0; j < 3; ++j) {
            s.bend[f][j] = def.numberAt((path + ".bend").c_str(), static_cast<size_t>(f * 3 + j), 0.0);
        }
        s.aside[f] = def.numberAt((path + ".aside").c_str(), static_cast<size_t>(f), 0.0);
    }
    for (int j = 0; j < 3; ++j) {
        s.thumb[j][0] = def.numberAt((path + ".thumb").c_str(), static_cast<size_t>(j * 2), 0.0);
        s.thumb[j][1] = def.numberAt((path + ".thumb").c_str(), static_cast<size_t>(j * 2 + 1), 0.0);
    }
    return s;
}

std::vector<HandShape> fpShapes(const Def& def, const std::string& path) {
    std::vector<HandShape> all{fpShape(def, path)};
    const std::string rows = path + ".sizes";
    for (size_t r = 0; (r + 1) * kFpSizeRow <= def.count(rows.c_str()); ++r) {
        size_t n = r * kFpSizeRow;
        const auto next = [&]() { return def.numberAt(rows.c_str(), n++, 0.0); };
        HandShape s;
        s.size = next();
        s.move.x = next();
        s.move.y = next();
        s.move.z = next();
        for (auto& finger : s.bend) {
            for (double& joint : finger) {
                joint = next();
            }
        }
        for (double& lean : s.aside) {
            lean = next();
        }
        for (auto& joint : s.thumb) {
            joint[0] = next();
            joint[1] = next();
        }
        all.push_back(s);
    }
    std::sort(all.begin(), all.end(), [](const HandShape& a, const HandShape& b) { return a.size < b.size; });
    return all;
}

HandShape fpMix(const HandShape& a, const HandShape& b, double t) {
    HandShape s;
    for (int f = 0; f < 4; ++f) {
        for (int j = 0; j < 3; ++j) {
            s.bend[f][j] = a.bend[f][j] + (b.bend[f][j] - a.bend[f][j]) * t;
        }
        s.aside[f] = a.aside[f] + (b.aside[f] - a.aside[f]) * t;
    }
    for (int j = 0; j < 3; ++j) {
        for (int k = 0; k < 2; ++k) {
            s.thumb[j][k] = a.thumb[j][k] + (b.thumb[j][k] - a.thumb[j][k]) * t;
        }
    }
    s.size = a.size + (b.size - a.size) * t;
    s.move = add(a.move, arm::mul(sub(b.move, a.move), t));
    return s;
}

// The reload's movement at a step count: a smooth curve through the keys that never swings past one.
GunKey fpKeyAt(const std::vector<GunKey>& keys, double step) {
    GunKey out;
    out.step = step;
    if (keys.empty()) {
        return out;
    }
    if (step <= keys.front().step || keys.size() == 1) {
        out.at = keys.front().at;
        out.turn = keys.front().turn;
        return out;
    }
    if (step >= keys.back().step) {
        out.at = keys.back().at;
        out.turn = keys.back().turn;
        return out;
    }
    size_t i = 0;
    while (i + 2 < keys.size() && step > keys[i + 1].step) {
        ++i;
    }
    const auto value = [&keys](size_t k, int c) {
        const V3& v = c < 3 ? keys[k].at : keys[k].turn;
        return c % 3 == 0 ? v.x : c % 3 == 1 ? v.y : v.z;
    };
    const auto width = [&keys](size_t k) { return std::max(1e-3, keys[k + 1].step - keys[k].step); };
    double got[6];
    for (int c = 0; c < 6; ++c) {
        const auto slope = [&](size_t k) { return (value(k + 1, c) - value(k, c)) / width(k); };
        const auto tangent = [&](size_t k) {
            if (k == 0 || k + 1 == keys.size()) {
                return 0.0;
            }
            const double a = slope(k - 1), b = slope(k);
            return a * b <= 0.0 ? 0.0 : 2.0 * a * b / (a + b);
        };
        const double w = width(i);
        const double t = fpClamp((step - keys[i].step) / w, 0.0, 1.0);
        const double t2 = t * t, t3 = t2 * t;
        got[c] = value(i, c) * (2 * t3 - 3 * t2 + 1) + tangent(i) * w * (t3 - 2 * t2 + t) + value(i + 1, c) * (-2 * t3 + 3 * t2) +
                 tangent(i + 1) * w * (t3 - t2);
    }
    out.at = {got[0], got[1], got[2]};
    out.turn = {got[3], got[4], got[5]};
    return out;
}

// A hand's place: palm centre, x along the fingers, y out of the palm.
Place fpHand(const HandSpot& spot, const HandShape& shape, const V3& base) {
    return Place{add(add(base, spot.at), shape.move), fpFrame(spot.fingers, spot.palm)};
}

// Of a body's own hand in its rest pose: the middle of the palm's skin, and its frame.
struct FpRestHand {
    V3 palm;
    Mat frame;
    V3 across;  // towards the index finger
};
FpRestHand fpRestHand(const Rest& rest, int side) {
    const V3& w = rest.wrist[side];
    const V3& index = rest.finger[side][0][0];
    const V3& middle = rest.finger[side][1][0];
    const V3& little = rest.finger[side][3][0];
    FpRestHand h;
    const V3 along = normal(sub(middle, w));
    h.across = normal(sub(index, little));
    // Out of the palm: the right hand's is the left's mirrored.
    V3 palm = cross(along, h.across);
    palm = arm::mul(normal(palm), side == 1 ? 1.0 : -1.0);
    // The frames are left-handed (x ahead, y right, z up), the algebra is not: a palm hanging at the side faces the body.
    const V3 inwards{0.0, side == 1 ? -1.0 : 1.0, 0.0};
    const V3 down{0.0, 0.0, -1.0};
    if (dot(palm, add(inwards, down)) < 0.0) {
        palm = arm::mul(palm, -1.0);
    }
    h.frame = fpFrame(along, palm);
    const double long_ = length(sub(middle, w));
    h.palm = add(add(w, arm::mul(h.frame.x, long_ * 0.72)), arm::mul(h.frame.y, long_ * 0.17));
    return h;
}

void fpFingers(const Rest& rest, int side, const HandShape& shape, const Mat& hand, const FpRestHand& r, Arm& out) {
    for (int f = 0; f < 4; ++f) {
        Mat turn = hand;
        for (int j = 0; j < 3; ++j) {
            const V3 along = normal(sub(rest.finger[side][f][j + 1], rest.finger[side][f][j]));
            Mat own = axisTurn(normal(cross(along, r.frame.y)), shape.bend[f][j]);
            if (j == 0) {
                own = mul(axisTurn(normal(cross(along, r.across)), shape.aside[f]), own);
            }
            turn = mul(turn, own);
            out.finger[f][j] = turn;
        }
    }
    Mat turn = hand;
    for (int j = 0; j < 3; ++j) {
        const V3 along = normal(sub(rest.thumb[side][j + 1], rest.thumb[side][j]));
        const Mat bend = axisTurn(normal(cross(along, arm::mul(r.across, -1.0))), shape.thumb[j][0]);
        const Mat aside = axisTurn(normal(cross(along, r.frame.y)), shape.thumb[j][1]);
        turn = mul(turn, mul(aside, bend));
        out.thumb[j] = turn;
    }
}

// One arm onto its hand's place.
void fpArm(const Rest& rest, int side, const V3& neck, const Mat& chest, const Place& hand, const HandShape& shape, double swing,
           const V3& give, const V3& up, const V3& ahead, double dt, bool fresh, double& swivel, Arm& out) {
    const bool right = side == 1;
    const V3 sideways = kFpRight;
    const FpRestHand r = fpRestHand(rest, side);
    const auto onChest = [&](const V3& p) { return add(neck, apply(chest, sub(p, rest.neck))); };
    const V3 clavicle = onChest(rest.clavicle[side]);
    V3 shoulder = add(onChest(rest.shoulder[side]), give);
    const double upper = length(sub(rest.elbow[side], rest.shoulder[side]));
    const double lower = length(sub(rest.wrist[side], rest.elbow[side]));
    Mat turn = mul(hand.turn, inverse(r.frame));
    const V3 toWrist = sub(rest.wrist[side], r.palm);
    const V3 want = add(hand.at, apply(turn, toWrist));
    // The shoulder comes along with a far hand, and draws back from a near one: seen from the eyes nobody misses the joint.
    {
        const V3 out_ = sub(want, shoulder);
        const double far_ = length(out_);
        const double reach = (upper + lower) * 0.955;
        const double near_ = (upper + lower) * 0.60;
        const double move = far_ > reach ? std::min(far_ - reach, 28.0 * rest.size) : far_ < near_ ? -std::min(near_ - far_, 14.0 * rest.size) : 0.0;
        shoulder = add(shoulder, arm::mul(normal(out_), move));
    }
    out.shoulder = shoulder;
    out.clavicle = mul(between(apply(chest, sub(rest.shoulder[side], rest.clavicle[side])), up, sub(shoulder, clavicle), up), chest);

    const V3 axis = normal(sub(want, shoulder));
    const V3 base = arm::rotate(arm::naturalPole(shoulder, want, up, ahead, sideways, right), axis, right ? -swing : swing);
    const V3 fingers = apply(turn, r.frame.x), palm = apply(turn, r.frame.y);
    arm::SwivelChoice choice = arm::chooseSwivel(shoulder, upper, lower, want, base, arm::HandFrame{fingers, palm}, up, ahead, sideways, right,
                                                 arm::Limits{}, 0.0, 0.0, 48.0, swivel);
    if (!fresh) {
        const double most = 420.0 * dt;
        choice.swivel = fpClamp(choice.swivel, swivel - most, swivel + most);
        choice.pole = arm::rotate(base, axis, choice.swivel);
    }
    swivel = choice.swivel;
    const arm::ArmSolve solve = arm::solveArm(shoulder, upper, lower, want, choice.pole);
    out.elbow = solve.elbow;
    out.wrist = solve.wrist;
    out.shortBy = solve.shortBy;
    out.bent = choice.excess;

    const V3 u0 = normal(sub(rest.elbow[side], rest.shoulder[side])), l0 = normal(sub(rest.wrist[side], rest.elbow[side]));
    const V3 u1 = normal(sub(out.elbow, shoulder)), l1 = normal(sub(out.wrist, out.elbow));
    const V3 bendAhead = normal(sub(kFpAhead, arm::mul(u0, dot(kFpAhead, u0))));
    const V3 hinge0 = arm::medialHinge(u0, bendAhead, kFpUp, kFpAhead, kFpRight, right);
    V3 hinge1 = arm::medialHinge(u1, l1, up, ahead, sideways, right);
    if (length(hinge1) < 0.5) {
        hinge1 = arm::medialHinge(u1, choice.pole, up, ahead, sideways, right);
    }
    out.upper = between(u0, hinge0, u1, hinge1);
    out.lower = between(l0, hinge0, l1, hinge1);
    // The hand stays closed on the gun a little past what a wrist likes: seen from the eyes a loose hand shows, a bent wrist doesn't.
    arm::Limits loose;
    loose.wristFlex += 22.0;
    loose.wristDeviation += 22.0;
    loose.forearmTwist += 22.0;
    const arm::HandFrame got = arm::clampHand(l1, hinge1, arm::HandFrame{fingers, palm}, loose);
    turn = between(r.frame.x, r.frame.y, got.fingers, got.palm);
    out.hand = turn;
    fpFingers(rest, side, shape, turn, r, out);
}

// Which of the holding hand's jobs this step is: on the bolt, 0 to 1 (as GunReloads::Evaluate has it).
constexpr double kFpSnapSeconds = 0.12;
double fpReach(const ReloadStep& s, double share) {
    const double takes = s.moves ? std::min(kFpSnapSeconds, s.seconds) : s.seconds;
    return fpSmooth(share * s.seconds / std::max(takes, 0.01));
}

}  // namespace

V3 apply(const Mat& m, const V3& v) { return add(add(arm::mul(m.x, v.x), arm::mul(m.y, v.y)), arm::mul(m.z, v.z)); }
V3 unapply(const Mat& m, const V3& v) { return {dot(m.x, v), dot(m.y, v), dot(m.z, v)}; }
Mat mul(const Mat& a, const Mat& b) { return Mat{apply(a, b.x), apply(a, b.y), apply(a, b.z)}; }
Mat inverse(const Mat& m) { return Mat{{m.x.x, m.y.x, m.z.x}, {m.x.y, m.y.y, m.z.y}, {m.x.z, m.y.z, m.z.z}}; }

Mat turnOf(const V3& t) {
    const double sp = std::sin(t.x * kFpRad), cp = std::cos(t.x * kFpRad);
    const double sy = std::sin(t.y * kFpRad), cy = std::cos(t.y * kFpRad);
    const double sr = std::sin(t.z * kFpRad), cr = std::cos(t.z * kFpRad);
    return Mat{{cp * cy, cp * sy, sp}, {sr * sp * cy - cr * sy, sr * sp * sy + cr * cy, -sr * cp}, {-(cr * sp * cy + sr * sy), cy * sr - cr * sp * sy, cr * cp}};
}

Mat axisTurn(const V3& axis, double degrees) {
    return Mat{arm::rotate(kFpAhead, axis, degrees), arm::rotate(kFpRight, axis, degrees), arm::rotate(kFpUp, axis, degrees)};
}

Mat between(const V3& a, const V3& b, const V3& c, const V3& d) { return mul(fpFrame(c, d), inverse(fpFrame(a, b))); }

Mat blend(const Mat& a, const Mat& b, double share) {
    const FpQuat p = fpQuat(a);
    FpQuat q = fpQuat(b);
    double c = p.w * q.w + p.x * q.x + p.y * q.y + p.z * q.z;
    if (c < 0.0) {
        q = {-q.w, -q.x, -q.y, -q.z};
        c = -c;
    }
    double s0 = 1.0 - share, s1 = share;
    if (c < 0.9995) {
        const double angle = std::acos(fpClamp(c, -1.0, 1.0));
        s0 = std::sin(angle * s0) / std::sin(angle);
        s1 = std::sin(angle * s1) / std::sin(angle);
    }
    FpQuat r{p.w * s0 + q.w * s1, p.x * s0 + q.x * s1, p.y * s0 + q.y * s1, p.z * s0 + q.z * s1};
    const double n = std::sqrt(r.w * r.w + r.x * r.x + r.y * r.y + r.z * r.z);
    r = {r.w / n, r.x / n, r.y / n, r.z / n};
    return fpMat(r);
}

Place operator*(const Place& outer, const Place& inner) { return Place{add(outer.at, apply(outer.turn, inner.at)), mul(outer.turn, inner.turn)}; }
Place inverse(const Place& p) {
    const Mat back = inverse(p.turn);
    return Place{arm::mul(apply(back, p.at), -1.0), back};
}
Place blend(const Place& a, const Place& b, double share) { return Place{fpMix(a.at, b.at, share), blend(a.turn, b.turn, share)}; }

double handSize(const Rest& rest, int side) {
    constexpr double kFpManHand = 21.73;  // cm, the 1.80 m man
    double cm = length(sub(rest.finger[side][1][0], rest.wrist[side]));
    for (int j = 0; j < 3; ++j) {
        cm += length(sub(rest.finger[side][1][j + 1], rest.finger[side][1][j]));
    }
    return cm / kFpManHand;
}

HandShape shapeFor(const GunHold& hold, const std::string& name, double size) {
    const auto it = hold.shapes.find(name);
    if (it == hold.shapes.end() || it->second.empty()) {
        return {};
    }
    const std::vector<HandShape>& all = it->second;
    size_t i = 0;
    while (i + 1 < all.size() && all[i + 1].size < size) {
        ++i;
    }
    if (i + 1 == all.size()) {
        return all[i];
    }
    return fpMix(all[i], all[i + 1], fpClamp((size - all[i].size) / std::max(1e-6, all[i + 1].size - all[i].size), 0.0, 1.0));
}

bool gunHoldFor(const DefDatabase& defs, const std::string& gun, const std::string& family, bool twoHanded, GunHold& out) {
    out = GunHold{};
    const Def* def = defs.find("FirstPerson", gun);
    if (def == nullptr && !family.empty()) {
        def = defs.find("FirstPerson", "FP_" + family);
    }
    if (def == nullptr) {
        def = defs.find("FirstPerson", twoHanded ? "FP_RifleMag" : "FP_Pistol");
    }
    if (def == nullptr) {
        return false;
    }
    out.name = def->defName();
    out.hipAt = fpVec(*def, "hip.at", out.hipAt);
    out.hipTurn = fpVec(*def, "hip.turn", out.hipTurn);
    out.aims = def->flag("aim.sights", true);
    out.eyeBack = def->number("aim.eyeBack", 0.0);
    out.dot = fpVec(*def, "aim.dot", V3{});
    out.scopeFov = def->number("aim.scopeFov", 0.0);
    out.zoom = fpClamp(def->number("aim.zoom", 1.0), 0.0, 1.0);
    out.ownSight = def->count("sight") == 3;
    out.sight = fpVec(*def, "sight", V3{});
    out.aimAt = fpVec(*def, "aim.at", out.aimAt);
    out.aimTurn = fpVec(*def, "aim.turn", out.aimTurn);
    out.sprintAt = fpVec(*def, "sprint.at", out.sprintAt);
    out.sprintTurn = fpVec(*def, "sprint.turn", out.sprintTurn);
    out.weight = def->number("weight", out.weight);
    out.rise = def->number("recoil.rise", out.rise);
    out.back = def->number("recoil.back", out.back);
    out.aside = def->number("recoil.aside", out.aside);
    out.shake = def->number("recoil.shake", out.shake);
    out.aimKick = def->number("recoil.aimed", out.aimKick);
    out.oneHand = def->flag("oneHand", false);
    out.main = fpSpot(*def, "main");
    out.off = fpSpot(*def, "off");
    out.pouch = fpSpot(*def, "pouch");
    for (const std::string& name : def->keys("points")) {
        out.points[name] = fpSpot(*def, "points." + name);
    }
    for (const std::string& name : def->keys("shapes")) {
        out.shapes[name] = fpShapes(*def, "shapes." + name);
    }
    out.draw = def->number("draw", 0.0);
    for (size_t i = 0; i < def->count("steps.hands"); ++i) {
        out.steps.push_back(ReloadStep{def->textAt("steps.hands", i, "grip"), def->numberAt("steps.seconds", i, 0.3), false, static_cast<int>(i), false});
    }
    for (const std::string& name : def->keys("marks")) {
        out.marks[name] = fpVec(*def, "marks." + name, V3{});
    }
    static const char* const plans[] = {"tactical", "empty", "cycle"};
    for (int p = 0; p < 3; ++p) {
        // Flat rows of seven: step, x, y, z, pitch, yaw, roll.
        const std::string path = std::string("reload.") + plans[p];
        const size_t rows = def->count(path.c_str()) / 7;
        for (size_t i = 0; i < rows; ++i) {
            const auto n = [&](size_t k) { return def->numberAt(path.c_str(), i * 7 + k); };
            out.keys[p].push_back(GunKey{n(0), {n(1), n(2), n(3)}, {n(4), n(5), n(6)}});
        }
    }
    return true;
}

void step(const GunHold& hold, const Rest& rest, const Input& in, State& s, Drawn& out) {
    const double dt = fpClamp(in.seconds, 0.0, 0.1);
    const bool fresh = !s.started;
    s.started = true;
    const double weight = fpClamp(hold.weight, 0.3, 3.0);
    const double motion = fpClamp(in.motion, 0.0, 2.0);
    const double aim = fpGlide(in.aim);
    const double hip = 1.0 - aim;
    const bool reloading = in.reload.plan >= 0 && in.reload.steps != nullptr && !in.reload.steps->empty();
    s.reloading = fpToward(s.reloading, reloading ? 1.0 : 0.0, 9.0, dt);

    // ---- Where the gun is held: at the hip, or its sights before the eye.
    const Mat hipTurn = turnOf(hold.hipTurn);
    const Place atHip{sub(hold.hipAt, apply(hipTurn, in.grip)), hipTurn};
    Place atEye;
    if (hold.aims) {
        atEye.at = arm::mul(sub(hold.ownSight ? hold.sight : in.sight, V3{hold.eyeBack, 0.0, 0.0}), -1.0);
    } else {
        const Mat up = turnOf(add(hold.hipTurn, hold.aimTurn));
        atEye = Place{sub(add(hold.hipAt, hold.aimAt), apply(up, in.grip)), up};
    }
    Place gun = blend(atHip, atEye, aim);
    // On its way up it swings a little under the straight line and leans into the shoulder.
    const double between_ = std::sin(kFpPi * aim);
    V3 moved{0.0, 0.0, -1.0 * between_};
    V3 turned{0.0, 0.0, -3.5 * between_};

    // ---- The walk, the run, the breath.
    s.going = fpToward(s.going, fpClamp(in.speed / 4.6, 0.0, 1.5), 8.0, dt);
    s.sprint = fpToward(s.sprint, in.sprint && in.speed > 0.5 && !reloading ? 1.0 : 0.0, 7.0 / std::sqrt(weight), dt);
    s.strafe = fpToward(s.strafe, fpClamp(in.strafe, -1.0, 1.0) * std::min(1.0, in.speed / 3.0), 6.0, dt);
    // Two steps a cycle; longer steps at speed, so the feet don't patter.
    s.stride += dt * kFpPi * (in.speed > 0.1 ? 1.45 + 0.23 * in.speed : 0.0);
    if (s.stride > 200.0 * kFpPi) {
        s.stride -= 200.0 * kFpPi;
    }
    s.breath += dt;
    const double sprint = fpSmooth(s.sprint) * hip;
    const double bob = std::min(s.going, 1.2) * (1.0 - 0.88 * aim) * (1.0 - 0.45 * s.reloading) * motion;
    const double side = std::sin(s.stride), beat = std::cos(2.0 * s.stride);
    moved = add(moved, V3{0.25 * beat * bob, (0.75 + 1.1 * sprint) * side * bob, (-0.45 - 0.55 * sprint) * beat * bob - 0.35 * bob});
    turned = add(turned, V3{0.35 * beat * bob, (0.45 + 1.3 * sprint) * side * bob, (0.8 + 1.6 * sprint) * side * bob});
    const double calm = (1.0 - 0.8 * aim) * motion;
    moved = add(moved, V3{0.0, 0.17 * std::sin(s.breath * 0.83) * calm, 0.27 * std::sin(s.breath * 1.57) * calm});
    turned = add(turned, V3{0.30 * std::sin(s.breath * 1.57 + 0.7) * calm, 0.26 * std::sin(s.breath * 0.71) * calm, 0.0});
    turned.z += 2.2 * s.strafe * hip * motion;
    moved.y -= 0.5 * s.strafe * hip * motion;
    moved = add(moved, arm::mul(hold.sprintAt, sprint));
    turned = add(turned, arm::mul(hold.sprintTurn, sprint));

    // ---- It trails the look a little and swings back: heavier guns further and slower.
    {
        const double most = 5.5 * std::sqrt(weight);
        const double share = 0.014 * weight * (1.0 - 0.8 * aim) * motion;
        const V3 goal{fpClamp(-in.pitchRate * share, -most, most), fpClamp(-in.yawRate * share, -most, most),
                      fpClamp(-in.yawRate * share * 0.8, -most, most)};
        fpSpring(s.lag, s.lagSpeed, goal, 13.0 / std::sqrt(weight), 0.72, dt);
        turned = add(turned, s.lag);
        moved.y += s.lag.y * 0.14;
        moved.z += s.lag.x * 0.12;
    }
    // ---- Landing drops it, a fall lifts it.
    s.sinkSpeed -= fpClamp(in.landed, 0.0, 9.0) * 16.0 * motion;
    fpSpring(s.sink, s.sinkSpeed, fpClamp(in.fall, -4.0, 8.0) * 0.28 * motion, 15.0 / std::sqrt(weight), 0.6, dt);
    moved.z += s.sink * (1.0 - 0.6 * aim);
    turned.x += s.sink * 0.9 * (1.0 - 0.7 * aim);

    // ---- Coming up from its holster, going away into it.
    const double away = 1.0 - fpGlide(in.drawn);
    moved = add(moved, V3{-6.0 * away, 5.0 * away, -30.0 * away});
    turned = add(turned, V3{-48.0 * away, -14.0 * away, 18.0 * away});

    // ---- The reload's own movement.
    {
        GunKey key;
        if (reloading) {
            const ReloadStep& now = (*in.reload.steps)[static_cast<size_t>(std::clamp(in.reload.step, 0, static_cast<int>(in.reload.steps->size()) - 1))];
            key = fpKeyAt(hold.keys[std::clamp(in.reload.plan, 0, 2)], now.source + fpClamp(in.reload.share, 0.0, 1.0));
        }
        fpSpring(s.keyAt, s.keyAtSpeed, key.at, 24.0, 0.95, dt);
        fpSpring(s.keyTurn, s.keyTurnSpeed, key.turn, 24.0, 0.95, dt);
        moved = add(moved, s.keyAt);
        turned = add(turned, s.keyTurn);
    }

    // All of that turns the gun about the holding hand (aimed: about the eye, so the sights stay in line).
    const auto swing = [&](const V3& pivot, const V3& turn, const V3& move) {
        const Mat m = turnOf(turn);
        gun = Place{add(add(pivot, apply(m, sub(gun.at, pivot))), move), mul(m, gun.turn)};
    };
    swing(arm::mul(add(gun.at, apply(gun.turn, in.grip)), hold.aims ? hip : 1.0), turned, moved);

    // ---- The kick: about the butt in the shoulder. A spring, braced against held fire (GunRecoil.h).
    stepGunRecoil(s.recoil, static_cast<float>(dt), in.shots, in.seed);
    {
        const double left = in.kick * (hip + hold.aimKick * aim);
        const GunRecoilPose kick = gunRecoilPose(s.recoil, 1.0f, 1.0f, 1.0f, in.seed);
        const double brace = s.recoil.brace;
        const double held = 0.35 * brace;  // what gunRecoilPose adds for the slow wander, less of it here
        const double t = s.recoil.firingFor;
        const double tremble = hold.shake * brace * std::exp(-6.0 * std::max(0.0, static_cast<double>(s.recoil.sinceShot) - 0.12)) * (0.35 + 0.65 * hip);
        const V3 up{s.recoil.rise * hold.rise * left + held * (kick.riseDeg - s.recoil.rise) * hip + 0.16 * tremble * std::sin(t * 71.0),
                    s.recoil.yaw * hold.aside * left + held * (kick.yawDeg - s.recoil.yaw) * hip + 0.13 * tremble * std::sin(t * 53.0 + 1.0),
                    s.recoil.yaw * hold.aside * 0.9 * left + 0.2 * tremble * std::sin(t * 61.0 + 2.0)};
        const double back = std::max(0.0, static_cast<double>(s.recoil.back)) * hold.back * left + 0.5 * brace * hip + 0.07 * tremble * std::sin(t * 83.0);
        swing(add(gun.at, apply(gun.turn, in.stock)), up, arm::mul(gun.turn.x, -back));
        out.recoilRise = up.x;
    }

    // ---- Something close in front: the gun comes back, then its muzzle goes up, so it is never in the wall.
    {
        const V3 grip = add(gun.at, apply(gun.turn, in.grip));
        const V3 muzzle = add(gun.at, apply(gun.turn, in.muzzle));
        const double needs = muzzle.x + 5.0 - in.room;
        double want = 0.0;
        if (needs > 0.0) {
            const double barrel = std::max(10.0, length(sub(muzzle, grip)));
            const double left = in.room - 5.0 - (grip.x - 9.0);
            want = needs <= 9.0 ? 0.1 * needs / 9.0 : 0.1 + 0.9 * std::acos(fpClamp(left / barrel, 0.1, 1.0)) / (0.5 * kFpPi);
        }
        s.wall = fpToward(s.wall, want, want > s.wall ? 16.0 : 8.0, dt);
        const double back = std::min(1.0, s.wall / 0.1), lift = std::max(0.0, (s.wall - 0.1) / 0.9);
        swing(grip, V3{90.0 * lift, -8.0 * lift, -10.0 * lift}, V3{-9.0 * back, -2.0 * lift, 2.0 * lift});
        out.wall = s.wall;
    }
    out.gun = gun;

    // ---- The body under it: upright, bowing half way with the look (looking up it leans back further, or the off hand
    // would not reach), the off shoulder ahead behind a long gun.
    const double lookUp = fpSmooth(in.pitch / 40.0);
    const double bow = 0.5 + 0.38 * lookUp;
    const Mat level = turnOf(V3{-in.pitch, 0.0, 0.0});  // the world's upright in the view
    const V3 up = apply(level, kFpUp), ahead = apply(level, kFpAhead);
    const double blade = (hold.draw > 0.0 ? 40.0 : hold.oneHand ? 4.0 : 16.0) + 14.0 * lookUp;
    const Mat stoop = turnOf(V3{-in.pitch * (1.0 - bow), 0.0, 0.0});
    out.chest = mul(stoop, turnOf(V3{-6.0, blade, 0.0}));
    // A sight brought close to the eye would leave the holding arm no room: the shoulders go back by what it came nearer.
    const double room = hold.aims ? fpClamp(25.0 - hold.eyeBack, 0.0, 13.0) * aim : 0.0;
    out.neck = add(apply(stoop, V3{-10.5 * rest.size, 0.0, -17.0 * rest.size}), V3{-room, 0.0, 0.0});

    // ---- The hands.
    const int holds = hold.draw > 0.0 ? 0 : 1;
    const double mainSize = handSize(rest, holds), offSize = handSize(rest, 1 - holds);
    HandShape mainShape = shapeFor(hold, hold.main.shape, mainSize);
    Place main = fpHand(hold.main, mainShape, in.grip);
    // The hand on a bow's string goes back with it.
    HandShape offShape = shapeFor(hold, hold.off.shape, offSize);
    const Place off = fpHand(hold.off, offShape, add(in.offAt, V3{-hold.draw * fpClamp(in.pull, 0.0, 1.0), 0.0, 0.0}));
    double offSwing = hold.off.swing, mainSwing = hold.main.swing;
    out.offOn = 1.0;
    out.offSpotInGun = off;
    Place offInView = gun * off;
    const Place pouch{hold.pouch.at, fpFrame(hold.pouch.fingers, hold.pouch.palm)};
    if (reloading) {
        const std::vector<ReloadStep>& steps = *in.reload.steps;
        const int i = std::clamp(in.reload.step, 0, static_cast<int>(steps.size()) - 1);
        const double share = fpClamp(in.reload.share, 0.0, 1.0);
        const auto spotOf = [&](int k) -> const HandSpot& {
            if (k < 0 || k >= static_cast<int>(steps.size()) || steps[static_cast<size_t>(k)].bolt) {
                return hold.off;
            }
            const auto it = hold.points.find(steps[static_cast<size_t>(k)].hand);
            return it == hold.points.end() ? hold.off : it->second;
        };
        const ReloadStep& now = steps[static_cast<size_t>(i)];
        const bool beforeAway = i > 0 && steps[static_cast<size_t>(i - 1)].hand == "away";
        if (now.hand == "away") {
            const HandSpot& spot = share > 0.5 ? spotOf(i + 1) : spotOf(i - 1);
            const HandShape closed = shapeFor(hold, spot.shape, offSize);
            const Place from = fpHand(spot, closed, in.reload.handAt);
            const double leave = share <= 0.5 ? fpGlide(share / 0.42) : 1.0 - fpGlide((share - 0.58) / 0.42);
            offInView = blend(gun * from, pouch, leave);
            // Not along a straight line: out to the side on the way.
            offInView.at = add(offInView.at, arm::mul(V3{1.5, -3.5, 0.5}, std::sin(kFpPi * leave)));
            offShape = fpMix(closed, shapeFor(hold, hold.pouch.shape, offSize), fpSmooth(leave * 1.4 - 0.2));
            offSwing = spot.swing + (hold.pouch.swing - spot.swing) * leave;
            out.offOn = 1.0 - leave;
            out.offSpotInGun = from;
        } else {
            const HandSpot& to = spotOf(i);
            const HandSpot& from = beforeAway ? to : spotOf(i - 1);
            const double e = beforeAway ? 1.0 : fpReach(now, share);
            const HandShape shapeA = shapeFor(hold, from.shape, offSize), shapeB = shapeFor(hold, to.shape, offSize);
            const Place a = fpHand(from, shapeA, in.reload.handAt), b = fpHand(to, shapeB, in.reload.handAt);
            Place there = blend(a, b, e);
            // Off the one place before it is on the other: a small lift away from the gun between them.
            const double hop = &to == &from ? 0.0 : std::sin(kFpPi * e);
            there.at = add(there.at, arm::mul(add(there.turn.y, V3{0.0, -0.4, 0.0}), -3.2 * hop));
            offInView = gun * there;
            offShape = fpMix(shapeA, shapeB, e);
            offSwing = from.swing + (to.swing - from.swing) * e;
            out.offSpotInGun = b;
        }
        // The holding hand works a bolt.
        const bool beforeBolt = i > 0 && steps[static_cast<size_t>(i - 1)].bolt;
        if (now.bolt || beforeBolt) {
            const double e = fpReach(now, share);
            double b = now.bolt && beforeBolt ? 1.0 : now.bolt ? e : 1.0 - e;
            if (i + 1 == static_cast<int>(steps.size())) {
                b *= 1.0 - fpSmooth((share - 0.8) / 0.2);
            }
            const auto it = hold.points.find("G_BoltHandle");
            const HandSpot& spot = it == hold.points.end() ? hold.main : it->second;
            const HandShape closed = shapeFor(hold, spot.shape, mainSize);
            main = blend(main, fpHand(spot, closed, in.reload.boltAt), b);
            main.at = add(main.at, arm::mul(V3{-1.0, 3.0, 0.5}, std::sin(kFpPi * b)));
            mainShape = fpMix(mainShape, closed, fpSmooth(b * 1.5));
            mainSwing += (spot.swing - mainSwing) * b;
        }
    }
    // A reload that ends (or is broken off) with the hand still at work: it comes back to its grip, it doesn't jump there.
    if (reloading) {
        s.offLeft = inverse(gun) * offInView;
        s.offLeftShape = offShape;
        s.offBack = 1.0;
    } else if (s.offBack > 0.0) {
        s.offBack = std::max(0.0, s.offBack - dt / 0.28);
        const double e = fpGlide(s.offBack);
        offInView = blend(offInView, gun * s.offLeft, e);
        offShape = fpMix(offShape, s.offLeftShape, e);
    }
    // The off hand comes to the gun a little after the other on the way up.
    if (away > 0.0) {
        const double late = fpSmooth(1.35 * away);
        offInView = blend(offInView, pouch, late);
        out.offOn *= 1.0 - late;
    }
    if (hold.oneHand && hold.off.shape.empty()) {
        offInView = pouch;
        out.offOn = 0.0;
    }
    out.offInGun = inverse(gun) * offInView;
    // Aimed, the gun is before the eye and not to the right of it: the supporting arm comes from further out and below, so its forearm
    // points along the way the hand lies. Nobody sees the shoulder.
    const V3 give = hold.draw > 0.0 || hold.oneHand ? V3{} : add(V3{room, 0.0, 0.0}, arm::mul(V3{-4.0, -18.0, -9.0}, aim * rest.size));
    const V3 holdGive = hold.draw > 0.0 ? V3{} : arm::mul(V3{-12.0, 6.0, -8.0}, aim * rest.size);
    fpArm(rest, holds, out.neck, out.chest, gun * main, mainShape, mainSwing, holdGive, up, ahead, dt, fresh, s.swivel[holds], out.arm[holds]);
    fpArm(rest, 1 - holds, out.neck, out.chest, offInView, offShape, offSwing, give, up, ahead, dt, fresh, s.swivel[1 - holds], out.arm[1 - holds]);
}

}  // namespace colony::fp
