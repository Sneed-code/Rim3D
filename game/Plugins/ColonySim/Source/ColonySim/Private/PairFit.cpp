#include "ColonySim/PairFit.h"

#include <algorithm>
#include <cmath>

namespace colony::pairfit {

using namespace arm;

namespace {

constexpr double kFitPi = 3.14159265358979323846;

// Shares of a 1.80 m body, metres, measured on the creator's bodies (tools/mocap/pair_touch.py --measure).
constexpr double kFitFront = 0.160;       // the chest's skin before the spine's joint
constexpr double kFitBack = 0.055;        // the back's skin behind it
constexpr double kFitSide = 0.185;        // the upper arm hanging beside it
constexpr double kFitSitting = 0.52;      // between the hips of two who sit close, knees apart
constexpr double kFitWidest = 3.0;       // a giant and obese body stands out about three times as far as a heavy one (bodyGirth)
constexpr double kFitHuge = 0.055;         // how far apart two people stand or sit: more for every step past heavy (measured on the builds)
constexpr double kFitGirth = 0.018;       // more of each for a heavy body, less for a thin one
constexpr double kFitUpperArm = 0.050;
constexpr double kFitForearm = 0.038;
constexpr double kFitShoulderTop = 0.070; // the skin over the shoulder's joint
constexpr double kFitThigh = 0.085;
constexpr double kFitHalfPalm = 0.028;    // the palm's skin before the hand's bones
constexpr double kFitPalmLength = 0.080;  // the wrist to the palm's middle
constexpr double kFitStretch = 0.10;      // leaning and a shoulder brought forward give this much more reach
constexpr double kFitStrokeBeside = 0.15;  // a hand this far beside an animal still finds its side
constexpr double kFitSlideAside = 0.10;   // a sliding hand stays this near the spine: further out the back falls away
constexpr double kFitSlideOver = 0.020;   // ...and this far over the spot's own height: the shoulder blades stand out between the spots
constexpr double kFitHeadRadius = 0.115;
constexpr double kFitHeadHeight = 1.65;    // the head's joint over the floor
constexpr double kFitShoulderHeight = 1.43;

// Joints of a person, not of a clip.
constexpr double kFitLeanMost = 24.0;
constexpr double kFitStoop = 10.0;
constexpr double kFitNodMost = 28.0;
constexpr double kFitAsideMost = 22.0;
constexpr float kFitFade = 0.6f;   // seconds a hand takes to its spot and off it

V3 fitMix(const V3& a, const V3& b, double t) { return add(mul(a, 1.0 - t), mul(b, t)); }

// `v` without its part along the unit vector `n`.
V3 fitFlatten(const V3& v, const V3& n) { return sub(v, mul(n, dot(v, n))); }

V3 fitRight(const Body& b) { return normal(sub(b.shoulder[1], b.shoulder[0])); }

// The way the chest looks: square to the shoulders and the spine.
V3 fitFront(const Body& b) {
    const V3 square = normal(cross(sub(b.neck, b.pelvis), fitRight(b)));
    return dot(square, b.front) >= 0.0 ? square : mul(square, -1.0);
}

double fitClamp(double v, double most) { return std::clamp(v, -most, most); }

double fitDegrees(double radians) { return radians * 180.0 / kFitPi; }

const char* const kFitSpotNames[kSpots] = {"None", "Hand", "Forearm", "UpperArm", "Shoulder", "UpperBack", "LowerBack", "Chest", "Belly", "Thigh"};

bool fitLies(const Body& b, const V3& up) { return std::fabs(dot(normal(sub(b.neck, b.pelvis)), up)) < 0.5; }

// The place on `other`'s back under `palm`, between its lower end and the shoulders, no further off than the arm from
// `shoulder` reaches.
void fitUnderPalm(const Body& other, const V3& palm, const V3& shoulder, double reach, V3& at, V3& out) {
    const V3 spine = sub(other.neck, other.pelvis);
    const V3 right = fitRight(other);
    V3 low;
    V3 high;
    V3 side;
    spotOn(other, Spot::LowerBack, 0, low, side);
    spotOn(other, Spot::UpperBack, 0, high, side);
    out = mul(fitFront(other), -1.0);
    const double most = kFitSlideAside * other.size;
    const V3 axis = sub(high, low);
    const double up = std::clamp(dot(sub(palm, low), axis) / std::max(dot(axis, axis), 1.0e-9), -0.1, 1.35);
    const V3 along = add(low, mul(axis, up));
    const V3 middle = sub(along, mul(right, dot(sub(along, add(other.pelvis, mul(spine, 0.5))), right)));
    double aside = fitClamp(dot(sub(palm, middle), right), most);
    at = add(middle, mul(right, aside));
    const double missing = length(sub(at, shoulder)) - reach;
    if (missing > 0.0) {
        aside = fitClamp(aside + (dot(sub(shoulder, middle), right) > 0.0 ? missing : -missing), most);
        at = add(middle, mul(right, aside));
    }
    at = add(at, mul(out, kFitSlideOver * other.size));
}

}  // namespace

const char* spotName(Spot spot) { return kFitSpotNames[static_cast<int>(spot)]; }

Spot spotFrom(const std::string& name) {
    for (int i = 1; i < kSpots; ++i) {
        if (name == kFitSpotNames[i]) {
            return static_cast<Spot>(i);
        }
    }
    return Spot::None;
}

bool spotOn(const Body& body, Spot spot, int side, V3& at, V3& out) {
    const double m = body.size;
    const double more = kFitGirth * std::clamp(body.girth, -1.0, kFitWidest);
    const V3 right = fitRight(body);
    const V3 front = fitFront(body);
    const V3 mine = mul(right, side == 1 ? 1.0 : -1.0);
    const V3 spine = sub(body.neck, body.pelvis);
    // Outside of a limb: away from the body's own middle.
    const auto limb = [&](const V3& a, const V3& b, double along, double radius) {
        const V3 axis = normal(sub(b, a));
        out = normal(fitFlatten(add(mine, mul(front, 0.35)), axis));
        if (length(out) < 0.5) {
            out = mine;
        }
        at = add(fitMix(a, b, along), mul(out, (radius + more * 0.5) * m));
    };
    // On the trunk: so far up the spine, so far to that side, before or behind it.
    const auto trunk = [&](double upShare, double sideways, double way, double depth) {
        out = normal(add(mul(front, way), mul(mine, 0.25)));
        const V3 middle = add(body.pelvis, mul(spine, upShare));
        at = add(add(middle, mul(mine, sideways * m)), mul(front, way * (depth + more) * m));
    };
    switch (spot) {
        case Spot::Hand:
            out = mine;
            at = fitMix(body.wrist[side], body.knuckle[side], 0.75);
            return true;
        case Spot::Forearm:
            limb(body.elbow[side], body.wrist[side], 0.45, kFitForearm);
            return true;
        case Spot::UpperArm:
            limb(body.shoulder[side], body.elbow[side], 0.45, kFitUpperArm);
            return true;
        case Spot::Shoulder:
            out = normal(add(normal(spine), mul(mine, 0.45)));
            at = add(fitMix(body.shoulder[side], body.neck, 0.12), mul(out, (kFitShoulderTop + more) * m));
            return true;
        case Spot::UpperBack:
            trunk(0.74, 0.075, -1.0, kFitBack + 0.035);
            return true;
        case Spot::LowerBack:
            trunk(0.36, 0.065, -1.0, kFitBack + 0.035);
            return true;
        case Spot::Chest:
            trunk(0.80, 0.060, 1.0, kFitFront - 0.030);
            return true;
        case Spot::Belly:
            trunk(0.35, 0.050, 1.0, kFitFront - 0.020);
            return true;
        case Spot::Thigh:
            out = normal(add(front, mul(normal(spine), 0.6)));
            at = add(fitMix(body.hip[side], body.knee[side], 0.65), mul(out, (kFitThigh + more) * m));
            return true;
        case Spot::None:
            break;
    }
    return false;
}

float touchWeight(const Touch& touch, float time, float seconds, bool loop) {
    // A touch over a loop's seam runs past the clip's end.
    float t = time;
    if (loop && seconds > 0.0f && t < touch.from - kFitFade && t + seconds < touch.to + kFitFade) {
        t += seconds;
    }
    const float in = (t - touch.from) / kFitFade + 1.0f;
    const float gone = (touch.to - t) / kFitFade + 1.0f;
    float w = std::clamp(std::min(in, gone), 0.0f, 1.0f);
    return w * w * (3.0f - 2.0f * w);
}

Fit fitPair(const Body& mine, const Body& other, int me, const std::vector<Touch>& touches, float time, float seconds, bool loop, const V3& up,
            double share) {
    Fit fit;
    share = std::clamp(share, 0.0, 1.0);
    if (share <= 0.0 || mine.size <= 0.0 || other.size <= 0.0) {
        return fit;
    }
    double held = 0.0;   // how much the two hold each other's trunk
    double close = 0.0;  // ...or an arm lies round the other's shoulders: then nobody looks for the other's eyes
    for (const Touch& touch : touches) {
        const double w = static_cast<double>(touchWeight(touch, time, seconds, loop)) * share;
        const bool trunk = touch.on == Spot::UpperBack || touch.on == Spot::LowerBack;
        held = std::max(held, trunk && !touch.slides ? w : 0.0);
        close = std::max(close, trunk || touch.on == Spot::Shoulder ? w : 0.0);
        const int side = touch.hand == 1 ? 1 : 0;
        const int theirs = touch.side == 1 ? 1 : 0;
        const bool handToHand = touch.on == Spot::Hand;
        // Two hands that take each other: one touch says it for both.
        const bool taken = handToHand && touch.by != me;
        if (w <= 0.0 || (touch.by != me && !taken)) {
            continue;
        }
        const int my = taken ? theirs : side;
        const int their = taken ? side : theirs;
        HandGoal& goal = fit.hand[my];
        if (w <= goal.weight) {
            continue;
        }
        const V3 fingersNow = normal(sub(mine.knuckle[my], mine.wrist[my]));
        V3 at;
        V3 out;
        if (handToHand) {
            // Halfway, as far as either arm can go.
            const V3 a = fitMix(mine.wrist[my], mine.knuckle[my], 0.75);
            const V3 b = fitMix(other.wrist[their], other.knuckle[their], 0.75);
            const double sum = mine.size + other.size;
            at = add(mul(a, other.size / sum), mul(b, mine.size / sum));
            const V3 across = fitFlatten(sub(other.chest, mine.chest), up);
            // Palm on palm: the one who gave the hand holds it from above.
            out = mul(up, taken ? -1.0 : 1.0);
            goal.frame.fingers = normal(fitFlatten(across, out));
        } else if (touch.slides) {
            const double arm = length(sub(mine.elbow[my], mine.shoulder[my])) + length(sub(mine.wrist[my], mine.elbow[my]));
            fitUnderPalm(other, fitMix(mine.wrist[my], mine.knuckle[my], 0.85), mine.shoulder[my], arm, at, out);
            goal.frame.fingers = normal(fitFlatten(fingersNow, out));
        } else {
            if (!spotOn(other, touch.on, their, at, out)) {
                continue;
            }
            V3 along = fitFlatten(fingersNow, out);
            if (trunk) {
                // Short arms don't meet behind a big body: the hand stays lower and nearer to the side it came from.
                const double big = (other.size * (1.0 + 0.10 * std::clamp(other.girth, -1.0, kFitWidest))) / mine.size - 1.0;
                const double less = std::clamp(big / 0.20, 0.0, 1.0);
                const V3 right = fitRight(other);
                const double way = dot(sub(mine.shoulder[my], other.chest), right) >= 0.0 ? 1.0 : -1.0;
                const double off = dot(sub(at, other.pelvis), right);
                at = add(at, mul(right, less * (way * 0.11 * other.size - off)));
                at = sub(at, mul(sub(other.neck, other.pelvis), 0.25 * less));
                // Round the back: the fingers lie across it, the way the arm came.
                const V3 across = fitFlatten(mul(right, -way), out);
                along = add(mul(normal(across), 1.0), mul(normal(along), 0.4));
            }
            goal.frame.fingers = length(along) > 0.05 ? normal(along) : normal(fitFlatten(up, out));
        }
        goal.frame.palm = mul(out, -1.0);
        goal.wrist = sub(add(at, mul(out, kFitHalfPalm * mine.size)), mul(goal.frame.fingers, kFitPalmLength * mine.size));
        // Out of reach: the hand goes on with the clip rather than point at a place it can't get to.
        const double arm = length(sub(mine.elbow[my], mine.shoulder[my])) + length(sub(mine.wrist[my], mine.elbow[my]));
        const double missing = (length(sub(goal.wrist, mine.shoulder[my])) - arm) / (kFitStretch * mine.size);
        goal.weight = w * std::clamp(1.0 - missing, 0.0, 1.0);
    }

    // The two heights. What the same clip gives two of one size is the clip's own; only the rest is bent.
    const double mean = (mine.size + other.size) * 0.5;
    if (held > 0.0 && mine.size > other.size) {
        const double back = std::max(length(sub(mine.neck, mine.pelvis)), 0.01 * mine.size);
        const double drop = kFitShoulderHeight * (mine.size - other.size) * 0.5;  // half the shoulders' difference
        // From the little stoop people hold each other with already: straight up, the first centimetre would take 10 degrees.
        const double stoop = std::cos(kFitStoop * kFitPi / 180.0);
        fit.lean = held * std::min(kFitLeanMost, fitDegrees(std::acos(std::clamp(stoop - drop / back, 0.0, 1.0))) - kFitStoop);
    }
    const V3 to = sub(other.head, mine.head);
    const double flat = std::max(length(fitFlatten(to, up)), 0.30 * mean);
    const double height = dot(to, up);
    // Standing eye to eye if both were of one size.
    const double size = (mine.size - other.size) * kFitHeadHeight;
    const double looks = std::clamp(dot(normal(fitFlatten(to, up)), normal(fitFlatten(mine.front, up))) * 2.0, 0.0, 1.0);  // only at one before it
    fit.nod = share * looks * (1.0 - 0.7 * close) * fitClamp(fitDegrees(std::atan2(-height, flat) - std::atan2(-height - size, flat)), kFitNodMost);

    // Heads clear of each other: each tips half of what is missing to the side it is already on.
    const V3 eye = mul(up, 0.09);
    const V3 apart = sub(add(mine.head, mul(eye, mine.size)), add(other.head, mul(eye, other.size)));
    const double clear = kFitHeadRadius * (mine.size + other.size);
    const double gap = length(apart);
    if (gap < clear) {
        const V3 right = fitRight(mine);
        const double sideways = dot(apart, right);
        const double want = std::sqrt(std::max(0.0, clear * clear - (gap * gap - sideways * sideways))) - std::fabs(sideways);
        // Dead centre: both to their own right, so they pass each other.
        const double way = std::fabs(sideways) < 0.01 * mean ? 1.0 : (sideways > 0.0 ? 1.0 : -1.0);
        fit.aside = share * way * fitClamp(fitDegrees(std::atan2(want * 0.5, 0.22 * mine.size)), kFitAsideMost);
    }
    return fit;
}

bool topOf(const std::vector<unclip::Tube>& animal, const V3& over, double beside, const V3& up, V3& at, V3& out) {
    constexpr int kBeads = 12;  // round slices looked at along each tube
    bool found = false;
    bool on = false;
    double best = 0.0;
    for (const unclip::Tube& tube : animal) {
        for (int i = 0; i <= kBeads; ++i) {
            const double along = static_cast<double>(i) / kBeads;
            const V3 middle = fitMix(tube.a, tube.b, along);
            const double radius = tube.ra + (tube.rb - tube.ra) * along;
            const V3 aside = fitFlatten(sub(over, middle), up);
            const double off = length(aside);
            const bool here = off <= radius * 0.8;  // the rest of it is its flank, too steep for a palm
            if (radius <= 0.0 || (!here && (on || off - radius > beside))) {
                continue;
            }
            const double sideways = std::min(off, radius * 0.8);
            const V3 way = add(mul(normal(aside), off > 1.0e-6 ? sideways / radius : 0.0),
                               mul(up, std::sqrt(std::max(0.0, 1.0 - sideways * sideways / (radius * radius)))));
            const V3 top = add(middle, mul(way, radius));
            const double score = here ? dot(top, up) : radius - off;
            if (!found || (here && !on) || score > best) {
                found = true;
                on = here;
                best = score;
                at = top;
                out = way;
            }
        }
    }
    return found;
}

Fit strokeFit(const Body& mine, const std::vector<unclip::Tube>& animal, const std::vector<Touch>& strokes, float time, float seconds, bool loop,
              const V3& up) {
    Fit fit;
    if (mine.size <= 0.0 || animal.empty()) {
        return fit;
    }
    for (const Touch& stroke : strokes) {
        const double w = static_cast<double>(touchWeight(stroke, time, seconds, loop));
        const int my = stroke.hand == 1 ? 1 : 0;
        HandGoal& goal = fit.hand[my];
        V3 at;
        V3 out;
        const V3 palm = add(mine.wrist[my], mul(normal(sub(mine.knuckle[my], mine.wrist[my])), kFitPalmLength * mine.size));
        if (w <= goal.weight || !topOf(animal, palm, kFitStrokeBeside * mine.size, up, at, out)) {
            continue;
        }
        const V3 along = fitFlatten(sub(mine.knuckle[my], mine.wrist[my]), out);
        goal.frame.fingers = normal(length(along) > 0.01 * mine.size ? along : fitFlatten(fitFront(mine), out));
        goal.frame.palm = mul(out, -1.0);
        goal.wrist = sub(add(at, mul(out, kFitHalfPalm * mine.size)), mul(goal.frame.fingers, kFitPalmLength * mine.size));
        goal.weight = w;
        const V3 to = sub(goal.wrist, mine.shoulder[my]);
        const double arm = (length(sub(mine.elbow[my], mine.shoulder[my])) + length(sub(mine.wrist[my], mine.elbow[my]))) * 0.97;
        const double missing = length(to) - arm;
        if (missing > 0.0) {
            const double back = std::max(length(sub(mine.neck, mine.pelvis)), 0.01 * mine.size);
            fit.lean = std::max(fit.lean, w * std::min(kFitLeanMost, fitDegrees(missing / back)));
            goal.weight = w * std::clamp(1.0 - (missing - kFitStretch * mine.size) / (kFitStretch * mine.size), 0.0, 1.0);
        }
    }
    return fit;
}

void bodyTubes(const Body& body, Capsule (&tubes)[kBodyTubes]) {
    const double m = body.size;
    const double radius = (0.115 + kFitGirth * std::clamp(body.girth, -1.0, kFitWidest)) * m;
    const V3 right = fitRight(body);
    const V3 front = fitFront(body);
    const V3 spine = sub(body.neck, body.pelvis);
    for (int side = 0; side < 2; ++side) {
        const double way = side == 1 ? 1.0 : -1.0;
        tubes[side].a = add(add(body.pelvis, mul(right, way * 0.05 * m)), mul(front, 0.04 * m));
        tubes[side].b = add(add(sub(body.neck, mul(spine, 0.22)), mul(right, way * 0.06 * m)), mul(front, 0.02 * m));
        tubes[side].radius = radius;
    }
    tubes[2].a = body.head;
    tubes[2].b = add(body.head, mul(normal(sub(body.head, body.neck)), 0.12 * m));
    tubes[2].radius = 0.09 * m;
}

namespace {

constexpr double kFollowHand = 1.0 / 0.35;  // share a second a hand comes on or lets go at most
constexpr double kFollowGoal = 0.10;        // seconds: how far behind a hand's place runs
constexpr double kFollowBody = 0.22;        // ...and a back's or a head's bend
constexpr double kFollowElbow = 200.0;      // degrees a second an elbow swings round
constexpr double kFollowKeep = 3.0;         // cm deeper in the other's body before a resting elbow looks for a better way

double followShare(double deltaSeconds, double lag) { return 1.0 - std::exp(-std::max(0.0, deltaSeconds) / lag); }

double followTo(double from, double to, double most) { return from + std::clamp(to - from, -most, most); }

// `v` turned the way that takes `from` towards `to` (whichever hand the axes are of).
V3 fitTipped(const V3& v, const V3& from, const V3& to, double degrees) { return rotate(v, cross(from, to), degrees); }

}  // namespace

bool Follow::idle() const {
    return now_.hand[0].weight <= 0.0 && now_.hand[1].weight <= 0.0 && std::fabs(now_.lean) + std::fabs(now_.nod) + std::fabs(now_.aside) < 0.05;
}

void Follow::ease(const Fit& want, double deltaSeconds) {
    const double bend = followShare(deltaSeconds, kFollowBody);
    now_.lean += (want.lean - now_.lean) * bend;
    now_.nod += (want.nod - now_.nod) * bend;
    now_.aside += (want.aside - now_.aside) * bend;
    for (int h = 0; h < 2; ++h) {
        now_.hand[h].weight = followTo(now_.hand[h].weight, want.hand[h].weight, kFollowHand * deltaSeconds);
    }
}

const Fit& Follow::release(double deltaSeconds) {
    ease(Fit{}, deltaSeconds);
    return now_;
}

const Fit& Follow::stroke(const Body& mine, const std::vector<unclip::Tube>& animal, const std::vector<Touch>& strokes, float time, float seconds, bool loop,
                          const V3& up, double deltaSeconds) {
    const Fit want = strokeFit(mine, animal, strokes, time, seconds, loop, up);
    ease(want, deltaSeconds);
    const V3 right = fitRight(mine);
    const V3 front = fitFront(mine);
    for (int h = 0; h < 2; ++h) {
        HandGoal& hand = now_.hand[h];
        if (hand.weight <= 0.0) {
            pole_[h] = V3{};
            continue;
        }
        if (want.hand[h].weight > 0.0) {
            const bool fresh = length(pole_[h]) < 0.5;
            const double part = fresh ? 1.0 : followShare(deltaSeconds, kFollowGoal);
            hand.wrist = fitMix(hand.wrist, want.hand[h].wrist, part);
            hand.frame.fingers = normal(fitMix(hand.frame.fingers, want.hand[h].frame.fingers, part));
            hand.frame.palm = normal(fitFlatten(fitMix(hand.frame.palm, want.hand[h].frame.palm, part), hand.frame.fingers));
        }
        pole_[h] = naturalPole(mine.shoulder[h], hand.wrist, up, front, right, h == 1);
    }
    return now_;
}

const Fit& Follow::step(const Body& mine, const Body& other, int me, const std::vector<Touch>& touches, float time, float seconds, bool loop, const V3& up,
                        double share, double deltaSeconds) {
    // The head as the clip has it: what this tipped it by is taken back, or it would chase itself.
    Body clip = mine;
    const V3 right = fitRight(mine);
    const V3 front = fitFront(mine);
    const V3 spine = normal(sub(mine.neck, mine.pelvis));
    clip.head = add(mine.neck, fitTipped(fitTipped(sub(mine.head, mine.neck), right, spine, now_.aside * 0.5), front, spine, now_.nod * 0.5));
    const Fit want = fitPair(clip, other, me, touches, time, seconds, loop, up, share);
    ease(want, deltaSeconds);

    Capsule tubes[kBodyTubes];
    bodyTubes(other, tubes);
    const double cm = mine.size / 100.0;
    for (int h = 0; h < 2; ++h) {
        HandGoal& hand = now_.hand[h];
        const HandGoal& goal = want.hand[h];
        if (hand.weight <= 0.0) {
            pole_[h] = V3{};
            continue;
        }
        const bool fresh = length(pole_[h]) < 0.5;
        if (goal.weight > 0.0) {
            const V3 offset = sub(goal.wrist, other.chest);
            const double part = fresh ? 1.0 : followShare(deltaSeconds, kFollowGoal);
            offset_[h] = fitMix(offset_[h], offset, part);
            hand.frame.fingers = normal(fitMix(hand.frame.fingers, goal.frame.fingers, part));
            hand.frame.palm = normal(fitFlatten(fitMix(hand.frame.palm, goal.frame.palm, part), hand.frame.fingers));
        }
        hand.wrist = add(other.chest, offset_[h]);

        const bool bRight = h == 1;
        const V3& shoulder = mine.shoulder[h];
        const double upper = length(sub(mine.elbow[h], shoulder));
        const double lower = length(sub(mine.wrist[h], mine.elbow[h]));
        ArmObstacles round;
        round.items = tubes;
        round.count = kBodyTubes;
        round.upperRadius = 4.5 * cm;
        round.lowerRadius = 3.5 * cm;
        round.handFree = 8.0 * cm;
        round.shoulderFree = 8.0 * cm;
        round.skin = 1.0 * cm;
        const V3 base = naturalPole(shoulder, hand.wrist, up, front, right, bRight);
        const V3 axis = normal(sub(hand.wrist, shoulder));
        const SwivelChoice choice =
            chooseSwivel(shoulder, upper, lower, hand.wrist, base, hand.frame, up, front, right, bRight, Limits{}, 0.0, 0.0, 100.0, swivel_[h], round);
        if (fresh) {
            swivel_[h] = choice.swivel;
        } else {
            const ArmSolve kept = solveArm(shoulder, upper, lower, hand.wrist, rotate(base, axis, swivel_[h]));
            const double deeper = armClip(shoulder, kept.elbow, kept.wrist, round) - choice.clip;
            if (std::fabs(choice.swivel - swivel_[h]) < 25.0 || deeper > kFollowKeep * cm) {
                swivel_[h] = followTo(swivel_[h], choice.swivel, kFollowElbow * deltaSeconds);
            }
        }
        pole_[h] = normal(rotate(base, axis, swivel_[h]));
    }
    return now_;
}

namespace {

constexpr double kFitNear = 0.26;      // a hand this near a spot (share of a metre-man's size) means to touch it
constexpr double kFitNearHand = 0.20;  // ...and the other's hand
constexpr double kFitHolding = 0.55;   // chests this near face to face: they hold each other
constexpr float kFitShortest = 0.5f;   // seconds
constexpr double kFitStroke = 0.12;    // a hand on a back that goes this far up and down it strokes it

struct FitSpotAt {
    Spot spot = Spot::None;
    int side = 0;
};

double fitSpotAway(const Body& mine, int hand, const Body& other, const FitSpotAt& s) {
    V3 at;
    V3 out;
    spotOn(other, s.spot, s.side, at, out);
    return length(sub(fitMix(mine.wrist[hand], mine.knuckle[hand], 0.75), at)) / mine.size;
}

}  // namespace

double closerBy(const std::vector<Body>& lead, const std::vector<Body>& partner, const std::vector<Touch>& touches, float fps, const V3& up) {
    double nearest = 1.0e9;
    double hips = 1.0e9;
    double wanted = 0.0;
    const size_t frames = std::min(lead.size(), partner.size());
    for (const Touch& t : touches) {
        const bool back = t.on == Spot::UpperBack || t.on == Spot::LowerBack;
        if (t.slides) {
            return 0.0;  // the bed or table says where they are
        }
        if (!back && t.on != Spot::Shoulder) {
            continue;
        }
        for (size_t f = static_cast<size_t>(t.from * fps); f < frames && static_cast<float>(f) < t.to * fps; ++f) {
            nearest = std::min(nearest, length(fitFlatten(sub(lead[f].chest, partner[f].chest), up)) / lead[f].size);
            hips = std::min(hips, length(fitFlatten(sub(lead[f].pelvis, partner[f].pelvis), up)) / lead[f].size);
        }
        wanted = back ? 2.0 * kFitFront + 0.03 : 2.0 * kFitSide + 0.09;
    }
    if (wanted <= 0.0 || nearest > 1.0e8) {
        return 0.0;
    }
    // Side by side their hips and thighs touch first.
    const bool sideways = wanted > 2.0 * kFitSide;
    return sideways ? std::min(nearest - wanted, hips - kFitSitting) : nearest - wanted;
}

double pairApart(double apart, double leadSize, double partnerSize, double leadGirth, double partnerGirth) {
    const auto stands = [](double girth) {
        return kFitGirth * std::clamp(girth, -1.0, 1.0) + kFitHuge * std::clamp(girth - 1.0, 0.0, kFitWidest - 1.0);
    };
    return apart * (leadSize + partnerSize) * 0.5 + stands(leadGirth) * leadSize + stands(partnerGirth) * partnerSize;
}

std::vector<Touch> findTouches(const std::vector<Body>& lead, const std::vector<Body>& partner, float fps, bool loop, const V3& up) {
    std::vector<Touch> found;
    const size_t frames = std::min(lead.size(), partner.size());
    const size_t least = static_cast<size_t>(std::max(1.0f, kFitShortest * fps));
    const auto lies = [&](const Body& b) { return fitLies(b, up); };
    const auto holding = [&](size_t f) {
        const Body& a = lead[f];
        const Body& b = partner[f];
        return !lies(a) && !lies(b) && length(fitFlatten(sub(a.chest, b.chest), up)) < kFitHolding * a.size && dot(a.front, b.front) < -0.5;
    };
    const auto beside = [&](size_t f) { return dot(normal(lead[f].front), normal(partner[f].front)) > 0.3; };
    std::vector<FitSpotAt> all;
    for (int k = 1; k < kSpots; ++k) {
        for (int side = 0; side < 2; ++side) {
            all.push_back({static_cast<Spot>(k), side});
        }
    }
    const auto back = [](Spot s) { return s == Spot::UpperBack || s == Spot::LowerBack; };
    for (int by = 0; by < 2; ++by) {
        const std::vector<Body>& me = by == 0 ? lead : partner;
        const std::vector<Body>& other = by == 0 ? partner : lead;
        const auto allowed = [&](const FitSpotAt& s, size_t f) {
            if (holding(f)) {
                return back(s.spot);
            }
            const bool frontOf = s.spot == Spot::Chest || s.spot == Spot::Belly || s.spot == Spot::Thigh;
            return !frontOf || lies(other[f]);
        };
        std::vector<Touch> mine[2];
        for (int hand = 0; hand < 2; ++hand) {
            size_t f = 0;
            while (f < frames) {
                // As long as it stays near anything, and they go on holding each other or not.
                const bool held = holding(f);
                size_t end = f;
                while (end < frames && holding(end) == held) {
                    const bool atIt = held || std::any_of(all.begin(), all.end(), [&](const FitSpotAt& s) {
                        return allowed(s, end) && fitSpotAway(me[end], hand, other[end], s) < (s.spot == Spot::Hand ? kFitNearHand : kFitNear);
                    });
                    if (!atIt) {
                        break;
                    }
                    ++end;
                }
                if (end - f >= least) {
                    // The spot it is nearest to over the whole stay; the other hand's own stay is not taken twice.
                    double best = 1.0e9;
                    FitSpotAt spot;
                    for (const FitSpotAt& s : all) {
                        if (!allowed(s, (f + end) / 2)) {
                            continue;
                        }
                        double sum = 0.0;
                        for (size_t i = f; i < end; ++i) {
                            sum += fitSpotAway(me[i], hand, other[i], s);
                        }
                        sum /= static_cast<double>(end - f);
                        if (s.spot == Spot::Shoulder && beside(f)) {
                            const Body& o = other[f];
                            const bool nearOne = length(sub(o.shoulder[s.side], me[f].chest)) < length(sub(o.shoulder[1 - s.side], me[f].chest));
                            sum += nearOne ? 0.10 : 0.0;  // an arm round someone reaches the far shoulder
                        }
                        for (const Touch& t : mine[1 - hand]) {
                            if (held && t.on == s.spot && t.from * fps < static_cast<float>(end) && t.to * fps > static_cast<float>(f)) {
                                sum += t.side == s.side ? 10.0 : 0.0;
                            } else if (held && t.side == s.side && t.from * fps < static_cast<float>(end) && t.to * fps > static_cast<float>(f)) {
                                sum += 0.25;  // one hand on either side of the back
                            }
                        }
                        if (sum < best) {
                            best = sum;
                            spot = s;
                        }
                    }
                    Touch t;
                    t.by = by;
                    t.hand = hand;
                    t.on = spot.spot;
                    t.side = spot.side;
                    t.from = static_cast<float>(f) / fps;
                    t.to = static_cast<float>(end) / fps;
                    if (back(t.on) && lies(other[f])) {
                        double lowest = 1.0e9;
                        double most = -1.0e9;
                        for (size_t i = f; i < end; ++i) {
                            const Body& o = other[i];
                            const double at = dot(sub(me[i].wrist[hand], o.pelvis), normal(sub(o.neck, o.pelvis))) / o.size;
                            lowest = std::min(lowest, at);
                            most = std::max(most, at);
                        }
                        t.slides = most - lowest > kFitStroke;
                    }
                    // Two hands together are one touch, told by the one who leads.
                    const bool told = by == 1 && t.on == Spot::Hand && std::any_of(found.begin(), found.end(), [&](const Touch& o) {
                        return o.by == 0 && o.on == Spot::Hand && o.hand == t.side && o.side == t.hand && o.from < t.to && o.to > t.from;
                    });
                    if (!told) {
                        mine[hand].push_back(t);
                    }
                }
                f = std::max(end, f + 1);
            }
        }
        for (const std::vector<Touch>& list : mine) {
            found.insert(found.end(), list.begin(), list.end());
        }
    }
    if (loop && frames > 0) {
        // Over the seam of a loop: one touch, not two that let go in between.
        const float seconds = static_cast<float>(frames) / fps;
        for (Touch& late : found) {
            for (size_t i = 0; i < found.size(); ++i) {
                const Touch& early = found[i];
                if (&late != &early && late.to > seconds - 0.2f && early.from < 0.2f && late.by == early.by && late.hand == early.hand &&
                    late.on == early.on && late.side == early.side) {
                    late.to = seconds + early.to;
                    found.erase(found.begin() + static_cast<std::ptrdiff_t>(i));
                    return found;
                }
            }
        }
    }
    return found;
}

}  // namespace colony::pairfit
