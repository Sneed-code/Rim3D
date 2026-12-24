#include "ColonySim/FootPlant.h"

#include <algorithm>
#include <cmath>

namespace colony {

namespace {

float plantFlat(const LegVec& v) { return std::sqrt(v.x * v.x + v.y * v.y); }

float plantEase(float t) { return t * t * (3.0f - 2.0f * t); }

float plantDot(const LegVec& a, const LegVec& b) { return a.x * b.x + a.y * b.y + a.z * b.z; }

LegVec plantUnit(const LegVec& v, const LegVec& otherwise) {
    const float len = std::sqrt(plantDot(v, v));
    return len > 1e-5f ? v * (1.0f / len) : otherwise;
}

// The knee's way across the leg's line once the leg is swung from the clip's line to the drawn one.
LegVec plantKnee(const LegVec& hip, const LegVec& knee, const LegVec& ankle, const LegVec& ball, const LegVec& hipNow, const LegVec& ankleNow, float size) {
    const LegVec down{0.0f, 0.0f, -1.0f};
    const LegVec was = plantUnit(ankle - hip, down);
    const LegVec is = plantUnit(ankleNow - hipNow, down);
    LegVec toes = ball - ankle;
    toes.z = 0.0f;
    toes = plantUnit(toes, LegVec{0.0f, 1.0f, 0.0f});
    LegVec side = (knee - hip) + toes * (0.06f * size);
    side = side - was * plantDot(side, was);
    // Turned by the smallest turn that takes the one line to the other: what lies across the one lies across the other.
    const float with = 1.0f + plantDot(was, is);
    if (with > 1e-3f) {
        const LegVec sum = was + is;
        side = side - sum * (plantDot(side, is) / with);
    }
    side = side - is * plantDot(side, is);
    return plantUnit(side, toes);
}

LegVec plantLerp(const LegVec& a, const LegVec& b, float t) { return a + (b - a) * t; }

}  // namespace

void FootPlant::begin(const FootPlantIn& in, const LegVec* shown) {
    for (int s = 0; s < 2; ++s) {
        Foot& f = foot_[s];
        f = Foot{};
        f.was = in.ankle[s];
        f.toe = in.ball[s] - in.ankle[s];
        f.shown = shown != nullptr ? shown[s] : in.ankle[s];
        f.plant = f.shown;
        f.mode = Mode::Held;
    }
    drop_ = 0.0f;
    active_ = true;
}

// The clip's foot is off the ground: it is the clip's again, the gap closing from the speed the held foot had (none).
void FootPlant::release(Foot& f, const LegVec& want) {
    f.gap = f.shown - want;
    f.gapSpeed = f.speed * -1.0f;
    const float gap = plantFlat(f.gap);
    const float speed = plantFlat(f.gapSpeed);
    const float most = 2.0f * gap / rules.releaseSeconds + 1e-4f;  // a small gap must not swing out wide
    if (speed > most) {
        f.gapSpeed = f.gapSpeed * (most / speed);
    }
    f.gapSpeed.z = 0.0f;
    f.fade = 1.0f;
    f.mode = Mode::Clip;
}

void FootPlant::step(const FootPlantIn& in, float dt, bool on) {
    if (!active_ || dt <= 0.0f) {
        return;
    }
    const float size = in.size;
    bool down[2];
    float up[2];
    for (int s = 0; s < 2; ++s) {
        Foot& f = foot_[s];
        const float heel = in.ankle[s].z - in.flatAnkle[s];
        const float ball = in.ball[s].z - in.flatBall[s];
        const float near = rules.contactShare * size;
        up[s] = std::min(heel, ball);
        down[s] = up[s] <= near;
        // On the ball with the heel up the ball is what stays: the ankle swings over it.
        const LegVec toe = in.ball[s] - in.ankle[s];
        if (f.mode == Mode::Held) {
            const float over = std::clamp((heel - ball) / near, 0.0f, 1.0f);
            f.plant.x += (f.toe.x - toe.x) * over;
            f.plant.y += (f.toe.y - toe.y) * over;
        }
        f.toe = toe;
        // How fast the clip's foot goes over the ground, eased over two frames of the clip (an unsteady frame rate must not
        // aim a step wide).
        LegVec v = (in.ankle[s] - f.was) * (1.0f / dt);
        v.z = 0.0f;
        const float share = 1.0f - std::exp(-dt / 0.05f);
        f.speed = plantLerp(f.speed, v, share);
        f.was = in.ankle[s];
    }
    if (!down[0] && !down[1]) {
        // Somebody carries the body: with neither foot quite down (a blend between two clips, a heel lifting as the other
        // lands) the lower one does, unless both are well up, which is a leap.
        const int low = up[1] < up[0] ? 1 : 0;
        down[low] = up[low] <= rules.leapShare * size;
    }

    // Which held foot steps now: the one furthest from its place, the leading one when they are even. Never both.
    int next = -1;
    if (on && foot_[0].mode != Mode::Step && foot_[1].mode != Mode::Step) {
        float most = 0.0f;
        for (int s = 0; s < 2; ++s) {
            const Foot& f = foot_[s];
            const Foot& o = foot_[1 - s];
            if (f.mode != Mode::Held || !down[s] || (o.mode == Mode::Clip && !down[1 - s])) {
                continue;  // the other foot is in the air: this one carries the body
            }
            const LegVec gap = in.ankle[s] - f.plant;
            const float off = plantFlat(gap);
            const float pace = plantFlat(f.speed);
            const float fast = std::clamp(pace / (rules.fastShare * size), 0.0f, 1.0f);
            const float at = size * (rules.stepShare + (rules.stepShareFast - rules.stepShare) * fast);
            if (off < at) {
                continue;
            }
            const LegVec apart = in.ankle[s] - in.ankle[1 - s];
            const float ahead = off > 1e-4f ? (apart.x * gap.x + apart.y * gap.y) / off : 0.0f;
            const float want = off + 0.25f * std::max(-size, std::min(ahead, size)) + size;
            if (want > most) {
                most = want;
                next = s;
            }
        }
    }
    if (next >= 0) {
        Foot& f = foot_[next];
        const float pace = plantFlat(f.speed);
        f.mode = Mode::Step;
        f.from = f.shown;
        f.t = 0.0f;
        f.seconds = std::max(rules.strideLeast, rules.strideSeconds / (1.0f + 0.25f * pace / size));
        const float far = plantFlat(in.ankle[next] - f.plant) + pace * f.seconds;
        f.lift = rules.liftShare * size * std::clamp(far / (0.33f * size), 0.35f, 1.0f);
        ++steps_;
    }

    bool any = false;
    for (int s = 0; s < 2; ++s) {
        Foot& f = foot_[s];
        const LegVec want = in.ankle[s];
        if (f.mode == Mode::Held && (!down[s] || !on)) {
            release(f, want);
        } else if (f.mode == Mode::Clip && down[s] && on && (f.fade <= 0.35f || foot_[1 - s].mode == Mode::Clip)) {
            f.mode = Mode::Held;
            f.plant = f.shown + f.speed * std::min(dt, 0.02f);
            f.fade = 0.0f;
        }
        if (f.mode == Mode::Step) {
            f.t += dt / f.seconds;
            if (f.t >= 1.0f || !on) {
                if (on) {
                    f.mode = Mode::Held;
                    f.plant = f.shown;
                } else {
                    release(f, want);
                }
            } else {
                // Aimed where the clip will have the foot as it lands and a little beyond, so the body comes over it.
                const float left = (1.0f - f.t) * f.seconds;
                LegVec to = want + f.speed * (left + rules.leadShare * 0.5f * f.seconds);
                to.z = want.z;
                const float e = plantEase(f.t);
                f.shown = plantLerp(f.from, to, e);
                const float arc = 4.0f * f.t * (1.0f - f.t);
                f.shown.z = std::max(want.z, f.from.z + (want.z - f.from.z) * e) + f.lift * arc;
                any = true;
                continue;
            }
        }
        if (f.mode == Mode::Held) {
            LegVec gap = want - f.plant;
            gap.z = 0.0f;
            const float off = plantFlat(gap);
            const float most = rules.dragShare * size;
            if (off > most) {
                f.plant = f.plant + gap * ((off - most) / off);
            }
            f.shown = f.plant;
            f.shown.z = want.z;
            any = true;
        } else {
            f.fade = std::max(0.0f, f.fade - dt / rules.releaseSeconds);
            // A cubic from the gap and its speed to nothing at all.
            const float u = 1.0f - f.fade;
            const float h0 = (1.0f + 2.0f * u) * (1.0f - u) * (1.0f - u);
            const float h1 = u * (1.0f - u) * (1.0f - u);
            f.shown = want + f.gap * h0 + f.gapSpeed * (h1 * rules.releaseSeconds);
            any = any || f.fade > 0.0f;
        }
    }

    // The hips sink so that both legs reach; a leg the clip itself has straight stays as it is.
    float need = 0.0f;
    for (int s = 0; s < 2; ++s) {
        const LegVec to = foot_[s].shown;
        const LegVec clip = in.ankle[s] - in.hip[s];
        const LegVec leg = to - in.hip[s];
        const float has = std::sqrt(clip.x * clip.x + clip.y * clip.y + clip.z * clip.z);
        const float reach = std::max(rules.reachShare * in.leg[s], std::min(has, in.leg[s] * 0.999f));
        const float flat = plantFlat(leg);
        const float tall = std::sqrt(std::max(0.0f, reach * reach - flat * flat));
        need = std::max(need, -leg.z - tall);
    }
    need = std::min(need, rules.dropShare * size);
    drop_ += (need - drop_) * (1.0f - std::exp(-dt * rules.dropRate));
    for (int s = 0; s < 2; ++s) {
        LegVec hip = in.hip[s];
        hip.z -= drop_;
        foot_[s].knee = plantKnee(in.hip[s], in.knee[s], in.ankle[s], in.ball[s], hip, foot_[s].shown, size);
    }
    active_ = on || any || drop_ > 0.002f * size;
}

}  // namespace colony
