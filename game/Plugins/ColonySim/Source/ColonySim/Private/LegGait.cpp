#include "ColonySim/LegGait.h"

#include <algorithm>
#include <cmath>
#include <utility>

namespace colony {

namespace {

float legDot(LegVec a, LegVec b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
LegVec legCross(LegVec a, LegVec b) { return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x}; }
float legLength(LegVec a) { return std::sqrt(legDot(a, a)); }
LegVec legUnit(LegVec a, LegVec otherwise) {
    const float n = legLength(a);
    return n > 1e-6f ? a * (1.0f / n) : otherwise;
}

// `v` turned about the unit axis `k` by an angle with this sine and cosine.
LegVec legTurn(LegVec v, LegVec k, float s, float c) {
    return v * c + legCross(k, v) * s + k * (legDot(k, v) * (1.0f - c));
}

float legEase(float rate, float seconds) { return 1.0f - std::exp(-rate * seconds); }

}  // namespace

LegVec LegFrame::toBody(LegVec w) const {
    const LegVec d = w - at;
    return {legDot(d, forward), legDot(d, left), legDot(d, up)};
}

void LegGait::init(std::vector<LegChain> legs, const LegGaitRules& rules) {
    legs_.clear();
    for (LegChain& leg : legs) {
        if (leg.rest.size() >= 3) {
            legs_.push_back(std::move(leg));
        }
    }
    rules_ = rules;
    feet_.assign(legs_.size(), LegFoot{});
    placed_ = false;
    float sum = 0.0f;
    for (const LegChain& leg : legs_) {
        sum += std::hypot(leg.rest.back().x, leg.rest.back().y);
    }
    size_ = legs_.empty() ? 1.0f : std::max(1e-3f, sum / static_cast<float>(legs_.size()));
}

void LegGait::reset(const LegFrame& body, const Ground& ground) {
    for (size_t i = 0; i < legs_.size(); ++i) {
        const LegVec rest = legs_[i].rest.back();
        LegVec at = body.toWorld({rest.x, rest.y, 0.0f});
        ground(at, at);
        feet_[i] = LegFoot{at, at, at, -1.0f, 0.1f, false};
    }
    last_ = body;
    drawn_ = body;
    pitch_ = roll_ = height_ = swayX_ = swayY_ = dip_ = dipSpeed_ = turn_ = 0.0f;
    speed_ = LegVec{};
    placed_ = true;
}

// A foot may lift while the legs next to it, on its side and across from it, are on the ground: any number of legs falls
// into its natural gait this way (three and three for six legs, a wave down a long body), and it never stands on air.
bool LegGait::mayLift(size_t leg) const {
    const LegChain& own = legs_[leg];
    for (size_t i = 0; i < legs_.size(); ++i) {
        if (i == leg || feet_[i].swing < 0.0f) {
            continue;
        }
        const LegChain& other = legs_[i];
        const bool beside = other.leftSide == own.leftSide && std::abs(other.pair - own.pair) == 1;
        const bool across = other.leftSide != own.leftSide && other.pair == own.pair;
        if (beside || across) {
            return false;
        }
    }
    return true;
}

void LegGait::lift(size_t leg, LegVec to, float seconds) {
    LegFoot& f = feet_[leg];
    f.from = f.at;
    f.to = to;
    f.swing = 0.0f;
    f.seconds = seconds;
}

void LegGait::step(float seconds, const LegFrame& body, const Ground& ground, bool hold) {
    if (legs_.empty()) {
        return;
    }
    if (!placed_ || legLength(body.at - last_.at) > size_ * 4.0f) {
        reset(body, ground);
        return;
    }
    for (LegFoot& f : feet_) {
        f.landed = false;
    }
    if (seconds <= 0.0f) {
        return;
    }
    // A long frame goes in pieces: a fast walker takes several steps in it.
    const LegFrame start = last_;
    const int pieces = std::clamp(static_cast<int>(std::ceil(seconds / 0.02f)), 1, 12);
    const float dt = seconds / static_cast<float>(pieces);
    const LegVec moved = (body.at - start.at) * (1.0f / seconds);
    const float turned = std::atan2(legDot(legCross(start.forward, body.forward), body.up), legDot(start.forward, body.forward)) / seconds;
    for (int piece = 1; piece <= pieces; ++piece) {
        const float share = static_cast<float>(piece) / static_cast<float>(pieces);
        LegFrame now = body;
        now.at = start.at + (body.at - start.at) * share;
        const float back = turned * seconds * (share - 1.0f);
        now.forward = legTurn(body.forward, body.up, std::sin(back), std::cos(back));
        now.left = legTurn(body.left, body.up, std::sin(back), std::cos(back));
        const float ease = legEase(12.0f, dt);
        speed_ = speed_ + (moved - speed_) * ease;
        turn_ += (turned - turn_) * ease;
        const float pace = legLength(speed_) + std::fabs(turn_) * size_;
        const bool moving = pace > size_ * 0.08f;
        const float reach = size_ * (moving ? rules_.reachShare : rules_.restShare);
        // The body covers a stride (twice the reach) in this long; a step takes a share of it, so a fast one steps fast.
        const float cycle = 2.0f * reach / std::max(pace, 1e-3f);
        const float swing = std::clamp(rules_.swingOfCycle * cycle, rules_.swingLeast, rules_.swingMost);

        // Where each foot wants to come down: its place under the body, as far ahead as the body goes in half its time there.
        std::vector<std::pair<float, size_t>> due;
        std::vector<LegVec> homes(legs_.size());
        for (size_t i = 0; i < legs_.size(); ++i) {
            const LegVec rest = legs_[i].rest.back();
            const auto placeIn = [&](float later) {
                const float a = turn_ * later;
                LegFrame then = now;
                then.at = now.at + speed_ * later;
                then.forward = legTurn(now.forward, now.up, std::sin(a), std::cos(a));
                then.left = legTurn(now.left, now.up, std::sin(a), std::cos(a));
                return then.toWorld({rest.x, rest.y, 0.0f});
            };
            const float stance = moving ? std::max(0.0f, cycle - swing) * 0.5f : 0.0f;
            LegFoot& f = feet_[i];
            const float left = f.swing >= 0.0f ? f.seconds * (1.0f - f.swing) : swing;
            homes[i] = placeIn(moving ? left + stance : 0.0f);
            const LegVec under = placeIn(0.0f);
            if (f.swing >= 0.0f) {
                // Under way: it still steers, less and less as it comes down.
                LegVec to = homes[i];
                if (ground(to, to) && f.swing < 0.75f) {
                    f.to = f.to + (to - f.to) * legEase(14.0f, dt);
                    ground(f.to, f.to);
                }
                f.swing += dt / f.seconds;
                if (f.swing >= 1.0f) {
                    f.at = f.to;
                    f.swing = -1.0f;
                    f.landed = true;
                    dipSpeed_ -= size_ * rules_.dipShare * 14.0f / static_cast<float>(legs_.size());
                    continue;
                }
                // Up fast, over, down hard on the spot: not a sine.
                const float t = f.swing;
                const float along = t * t * (3.0f - 2.0f * t);
                const float high = std::sin(3.14159265f * std::pow(t, 0.75f));
                const float over = std::max(0.0f, legDot(f.to - f.from, now.up));  // higher when it climbs
                f.at = f.from + (f.to - f.from) * along + now.up * (high * (size_ * rules_.liftShare + 0.5f * over));
                continue;
            }
            const LegVec off = under - f.at;
            const LegVec flat = off - now.up * legDot(off, now.up);
            const float error = legLength(flat);
            // Only a foot that trails, or stands far off: one just put down ahead is where it should be.
            const float ahead = moving ? legDot(flat, legUnit(placeIn(0.05f) - under, now.forward)) : error;
            const float wanting = std::max(ahead, error - reach * 0.9f);
            if (wanting > reach * (hold ? 2.4f : 1.0f)) {
                due.emplace_back(wanting, i);
            }
        }
        std::sort(due.begin(), due.end(), [](const auto& a, const auto& b) { return a.first > b.first || (a.first == b.first && a.second < b.second); });
        for (const auto& [wanting, i] : due) {
            if (!mayLift(i) && wanting < reach * 2.0f) {
                continue;
            }
            LegVec to = homes[i];
            if (ground(to, to)) {
                lift(i, to, swing);
            }
        }

        // The body lies to the plane its feet make: least squares of their height over it.
        float sxx = 0.0f, syy = 0.0f, sxz = 0.0f, syz = 0.0f, mx = 0.0f, my = 0.0f, mz = 0.0f;
        float carryX = 0.0f, carryY = 0.0f;
        int carried = 0;
        const float n = static_cast<float>(legs_.size());
        std::vector<LegVec> own(legs_.size());
        for (size_t i = 0; i < legs_.size(); ++i) {
            const LegFoot& f = feet_[i];
            // A foot in the air counts where it stands in between, not how high it is lifted.
            const LegVec ground01 = f.swing < 0.0f ? f.at : f.from + (f.to - f.from) * f.swing;
            own[i] = now.toBody(ground01);
            own[i].z -= legs_[i].rest.back().z;
            mx += own[i].x / n;
            my += own[i].y / n;
            mz += own[i].z / n;
            if (f.swing < 0.0f) {
                carryX += own[i].x;
                carryY += own[i].y;
                ++carried;
            }
        }
        for (const LegVec& p : own) {
            sxx += (p.x - mx) * (p.x - mx);
            syy += (p.y - my) * (p.y - my);
            sxz += (p.x - mx) * (p.z - mz);
            syz += (p.y - my) * (p.z - mz);
        }
        const float most = rules_.tiltMostDeg * 3.14159265f / 180.0f;
        const float pitch = std::clamp(std::atan2(sxz, std::max(sxx, 1e-6f)), -most, most);
        const float roll = std::clamp(std::atan2(syz, std::max(syy, 1e-6f)), -most, most);
        const float follow = legEase(rules_.tiltRate, dt);
        pitch_ += (pitch - pitch_) * follow;
        roll_ += (roll - roll_) * follow;
        height_ += (mz - std::tan(pitch) * mx - std::tan(roll) * my - height_) * follow;
        // It leans over the feet that carry it, and gives a little as each comes down.
        const float leanX = carried > 0 ? carryX / static_cast<float>(carried) - mx : 0.0f;
        const float leanY = carried > 0 ? carryY / static_cast<float>(carried) - my : 0.0f;
        const float sway = size_ * rules_.swayShare;
        const float swayEase = legEase(7.0f, dt);
        swayX_ += (std::clamp(leanX * 0.35f, -sway, sway) - swayX_) * swayEase;
        swayY_ += (std::clamp(leanY * 0.35f, -sway, sway) - swayY_) * swayEase;
        dipSpeed_ += (-dip_ * 420.0f - dipSpeed_ * 26.0f) * dt;
        dip_ = std::clamp(dip_ + dipSpeed_ * dt, -size_ * 0.12f, size_ * 0.12f);

        drawn_ = now;
        const float cp = std::cos(pitch_);
        const float sp = std::sin(pitch_);
        const LegVec forward = now.forward * cp + now.up * sp;
        const float cr = std::cos(roll_);
        const float sr = std::sin(roll_);
        const LegVec side = legUnit(now.left * cr + now.up * sr, now.left);
        drawn_.forward = legUnit(forward, now.forward);
        drawn_.up = legUnit(legCross(drawn_.forward, side), now.up);
        drawn_.left = legCross(drawn_.up, drawn_.forward);
        drawn_.at = now.at + now.up * (height_ + dip_) + drawn_.forward * swayX_ + drawn_.left * swayY_;
    }
    last_ = body;
}

void LegGait::bend(size_t leg, std::vector<LegVec>& joints) const {
    if (leg >= feet_.size() || joints.size() < 3) {
        return;
    }
    const LegVec hip = joints.front();
    LegVec target = feet_[leg].at;
    std::vector<float> lengths(joints.size() - 1);
    float whole = 0.0f;
    for (size_t i = 0; i + 1 < joints.size(); ++i) {
        lengths[i] = legLength(joints[i + 1] - joints[i]);
        whole += lengths[i];
    }
    // Never quite straight, never folded shut.
    LegVec way = target - hip;
    const float far = legLength(way);
    if (far > whole * 0.985f) {
        target = hip + way * (whole * 0.985f / far);
        way = target - hip;
    }
    // Swing the leg as the clip has it so its foot points at the target: it keeps the way it bends.
    const LegVec had = legUnit(joints.back() - hip, LegVec{0.0f, 0.0f, -1.0f});
    const LegVec want = legUnit(way, had);
    LegVec axis = legCross(had, want);
    const float s = legLength(axis);
    const float c = legDot(had, want);
    if (s > 1e-5f) {
        axis = axis * (1.0f / s);
        for (LegVec& j : joints) {
            j = hip + legTurn(j - hip, axis, s, c);
        }
    }
    // Then fold or open it to the right length, a pass from the foot and one from the hip (FABRIK).
    for (int pass = 0; pass < 14; ++pass) {
        if (legLength(joints.back() - target) < whole * 0.0008f) {
            break;
        }
        joints.back() = target;
        for (size_t i = joints.size() - 1; i-- > 0;) {
            joints[i] = joints[i + 1] + legUnit(joints[i] - joints[i + 1], want * -1.0f) * lengths[i];
        }
        joints.front() = hip;
        for (size_t i = 0; i + 1 < joints.size(); ++i) {
            joints[i + 1] = joints[i] + legUnit(joints[i + 1] - joints[i], want) * lengths[i];
        }
    }
}

}  // namespace colony
