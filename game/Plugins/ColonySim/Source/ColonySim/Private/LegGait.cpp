#include "ColonySim/LegGait.h"

#include "ColonySim/ClimbOut.h"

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

bool setLegRule(LegGaitRules& rules, std::string_view name, float value) {
    static constexpr std::pair<std::string_view, float LegGaitRules::*> kRules[] = {
        {"reachShare", &LegGaitRules::reachShare}, {"restShare", &LegGaitRules::restShare},
        {"liftShare", &LegGaitRules::liftShare}, {"swayShare", &LegGaitRules::swayShare},
        {"dipShare", &LegGaitRules::dipShare}, {"swingMost", &LegGaitRules::swingMost},
        {"swingLeast", &LegGaitRules::swingLeast}, {"swingOfCycle", &LegGaitRules::swingOfCycle},
        {"tiltRate", &LegGaitRules::tiltRate}, {"tiltMostDeg", &LegGaitRules::tiltMostDeg},
        {"roughFull", &LegGaitRules::roughFull}, {"roughSlope", &LegGaitRules::roughSlope},
        {"roughReach", &LegGaitRules::roughReach}, {"roughLift", &LegGaitRules::roughLift},
        {"roughSlow", &LegGaitRules::roughSlow}, {"holdShare", &LegGaitRules::holdShare},
        {"slipSlope", &LegGaitRules::slipSlope}, {"slipShare", &LegGaitRules::slipShare},
        {"footShare", &LegGaitRules::footShare}, {"armShare", &LegGaitRules::armShare},
        {"girthShare", &LegGaitRules::girthShare}, {"reachFast", &LegGaitRules::reachFast},
        {"paceFast", &LegGaitRules::paceFast}, {"crouchShare", &LegGaitRules::crouchShare},
        {"overlapFrom", &LegGaitRules::overlapFrom}, {"footTiltDeg", &LegGaitRules::footTiltDeg}, {"roomShare", &LegGaitRules::roomShare},
        {"stretchMost", &LegGaitRules::stretchMost},
        {"lookAhead", &LegGaitRules::lookAhead}, {"clearMost", &LegGaitRules::clearMost},
        {"surgeRate", &LegGaitRules::surgeRate}, {"surgeDamp", &LegGaitRules::surgeDamp},
        {"surgePitchDeg", &LegGaitRules::surgePitchDeg}, {"leanDeg", &LegGaitRules::leanDeg},
    };
    if (name == "flatFoot") {
        rules.flatFoot = value != 0.0f;
        return true;
    }
    for (const auto& [own, member] : kRules) {
        if (own == name) {
            rules.*member = value;
            return true;
        }
    }
    return false;
}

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
        feet_[i] = LegFoot{};
        feet_[i].at = feet_[i].from = feet_[i].to = at;
        feet_[i].ahead = feet_[i].aheadFrom = feet_[i].aheadTo = body.forward;
    }
    last_ = body;
    drawn_ = body;
    pitch_ = roll_ = height_ = swayX_ = swayY_ = dip_ = dipSpeed_ = turn_ = rough_ = clear_ = 0.0f;
    surge_ = surgeSpeed_ = wasMoving_ = LegVec{};
    bow_ = bowSpeed_ = lean_ = crouch_ = nose_ = noseSpeed_ = 0.0f;
    speed_ = LegVec{};
    placed_ = true;
    climbs_ = false;
    climbed_ = 0.0f;
}

LegGait::Ground LegGait::overHole(const Ground& ground) const {
    return [this, &ground](LegVec near, LegVec& out) {
        const LegVec o = near - hole_.at;
        const float r = hole_.radius * 0.94f;
        return o.x * o.x + o.y * o.y > r * r && ground(near, out);
    };
}

void LegGait::climb(float share, const LegFrame& stand, const Hole& hole, const Ground& ground) {
    const float before = climbs_ ? climbed_ : share;
    if (share >= 1.0f) {
        reset(stand, ground);
        return;
    }
    if (!climbs_) {
        reset(stand, ground);
    }
    climbs_ = true;
    climbed_ = share;
    hole_ = hole;
    last_ = stand;
    const climb::Body b = climb::bodyAt(share, legs_.empty());
    const float p = b.pitchDeg * 0.0174533f;
    const float r = b.rollDeg * 0.0174533f;
    drawn_.forward = stand.forward * std::cos(p) + stand.up * std::sin(p);
    const LegVec up = stand.up * std::cos(p) - stand.forward * std::sin(p);
    drawn_.left = stand.left * std::cos(r) + up * std::sin(r);
    drawn_.up = up * std::cos(r) - stand.left * std::sin(r);
    drawn_.at = stand.at + stand.forward * (b.ahead * hole.way) + stand.up * (b.rise * hole.depth + hole.middle) - drawn_.up * hole.middle;
    int last = 0;
    for (const LegChain& leg : legs_) {
        last = std::max(last, leg.pair);
    }
    for (size_t i = 0; i < legs_.size(); ++i) {
        const LegVec rest = legs_[i].rest.back();
        const float row = last > 0 ? static_cast<float>(legs_[i].pair) / static_cast<float>(last) : 0.0f;
        const climb::Leg now = climb::legAt(share, row, !legs_[i].leftSide);
        const climb::Leg then = climb::legAt(before, row, !legs_[i].leftSide);
        // Drawn in under it in the dark; the edge of the hole, straight ahead of where it hangs; its own place.
        const LegVec hangs = drawn_.toWorld({rest.x * 0.55f, rest.y * 0.45f, rest.z + 0.30f * hole.middle});
        LegVec place = stand.toWorld({rest.x, rest.y, 0.0f});
        ground(place, place);
        const LegVec toHole = hole.at - stand.at;
        const float far = hole.radius + size_ * 0.20f;
        const float side = std::clamp(rest.y * 0.80f, -0.85f * far, 0.85f * far);
        LegVec edge = stand.at + stand.forward * (legDot(toHole, stand.forward) + std::sqrt(far * far - side * side)) + stand.left * (legDot(toHole, stand.left) + side);
        ground(edge, edge);
        // One that would only be set back by its own place stays there.
        if (legDot(edge - place, stand.forward) > 0.0f) {
            edge = place;
        }
        LegFoot& f = feet_[i];
        f.landed = now.at != then.at && (now.at == climb::Leg::At::Holds || now.at == climb::Leg::At::Stands);
        f.steps += f.landed ? 1 : 0;
        f.ahead = f.aheadFrom = f.aheadTo = stand.forward;
        f.swing = -1.0f;
        f.at = place;
        if (now.at == climb::Leg::At::Hangs) {
            f.at = hangs;
            f.swing = 0.0f;
        } else if (now.at == climb::Leg::At::Holds) {
            f.at = edge;
        } else if (now.at == climb::Leg::At::Reaches || now.at == climb::Leg::At::Steps) {
            // Up and over, then straight down on it.
            const bool out = now.at == climb::Leg::At::Reaches;
            const LegVec from = out ? hangs : edge;
            const LegVec to = out ? edge : place;
            const float t = now.part;
            const float level = out ? t * (2.0f - t) : t * t * (3.0f - 2.0f * t);
            LegVec over = (out ? to + (from - to) * 0.35f : (from + to) * 0.5f);
            over = over + stand.up * (std::max(legDot(to - over, stand.up), 0.0f) + size_ * (out ? 1.1f : 0.55f));
            f.at = from * ((1.0f - level) * (1.0f - level)) + over * (2.0f * level * (1.0f - level)) + to * (level * level);
            f.swing = t;
        }
        f.from = f.to = f.at;
    }
}

// A foot may lift while the legs next to it, on its side and across from it, are on the ground: any number of legs falls
// into its natural gait this way (three and three for six legs, a wave down a long body), and it never stands on air.
bool LegGait::mayLift(size_t leg) const {
    const LegChain& own = legs_[leg];
    for (size_t i = 0; i < legs_.size(); ++i) {
        if (i == leg || feet_[i].swing < 0.0f || feet_[i].swing >= rules_.overlapFrom) {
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
    f.slide = LegVec{};
    f.aheadFrom = f.aheadTo = f.ahead;
    ++f.steps;
}

// The best hold near `at`: the levelest spot that isn't much higher or lower than the place it meant, the nearer the better.
// Returns how far off it is.
LegVec LegGait::findHold(LegVec at, const LegFrame& now, const Ground& ground) const {
    if (rules_.flatFoot) {
        return findRoom(at, now, ground);
    }
    const float r = size_ * rules_.holdShare;
    const float e = r * 0.35f;
    LegVec best{};
    float least = 1e9f;
    for (int i = 0; i < 7; ++i) {
        const float a = 1.0471976f * static_cast<float>(i - 1);
        LegVec spot = i == 0 ? at : at + (now.forward * std::cos(a) + now.left * std::sin(a)) * r;
        LegVec ahead = spot + now.forward * e;
        LegVec aside = spot + now.left * e;
        if (!ground(spot, spot) || !ground(ahead, ahead) || !ground(aside, aside)) {
            continue;
        }
        const float slope = std::hypot(legDot(ahead - spot, now.up), legDot(aside - spot, now.up)) / e;
        const float off = std::fabs(legDot(spot - at, now.up)) / r;
        const float cost = slope + 0.5f * off + (i == 0 ? 0.0f : 0.22f);
        if (cost < least) {
            least = cost;
            best = spot - at;
        }
    }
    return best - now.up * legDot(best, now.up);
}

// The nearest place a whole hand lies level: not half on a crate, nor with its fingers in the side of one.
LegVec LegGait::findRoom(LegVec at, const LegFrame& now, const Ground& ground) const {
    const float hand = size_ * rules_.holdShare;
    LegVec best{};
    float least = 1e9f;
    for (int i = 0; i < 17; ++i) {
        const float a = 0.7853982f * static_cast<float>(i - 1);
        const float far = i == 0 ? 0.0f : i < 9 ? hand : 2.0f * hand;
        LegVec spot = at + (now.forward * std::cos(a) + now.left * std::sin(a)) * far;
        if (!ground(spot, spot)) {
            continue;
        }
        float uneven = 0.0f;
        for (int j = 0; j < 8; ++j) {
            const float b = 0.7853982f * static_cast<float>(j);
            LegVec rim = spot + (now.forward * std::cos(b) + now.left * std::sin(b)) * hand;
            const LegVec want = rim;
            uneven = ground(rim, rim) ? std::max(uneven, std::fabs(legDot(rim - want, now.up))) : uneven;
        }
        const float cost = std::max(0.0f, uneven / hand - 0.35f) * 3.0f + far / hand;
        if (cost < least) {
            least = cost;
            best = spot - at;
        }
        if (i == 0 && uneven < hand * 0.35f) {
            break;  // nearly always
        }
    }
    return best - now.up * legDot(best, now.up);
}

// Legs of one side never land across one another: `to`, held back behind where the next foot forward stands or is to land, and
// before the next one back. Setting off, stopping and turning would tangle a body with many legs close together.
LegVec LegGait::keepRoom(size_t leg, LegVec to, const LegFrame& now) const {
    if (rules_.roomShare <= 0.0f) {
        return to;
    }
    const float room = size_ * rules_.roomShare;
    const LegChain& own = legs_[leg];
    for (const int side : {1, -1}) {  // the one in front has the last word
        for (size_t i = 0; i < legs_.size(); ++i) {
            const LegChain& other = legs_[i];
            if (other.leftSide != own.leftSide || other.pair != own.pair + side) {
                continue;
            }
            const LegFoot& f = feet_[i];
            const float gap = legDot(to - (f.swing >= 0.0f ? f.to : f.at), now.forward) * static_cast<float>(side);
            if (gap < room) {
                to = to + now.forward * ((room - gap) * static_cast<float>(side));
            }
        }
    }
    return to;
}

// How far what stands between a foot's two places is over the straight way from one to the other.
float LegGait::stepCrest(const LegFoot& f, const LegFrame& now, const Ground& ground) const {
    float crest = 0.0f;
    const LegVec side = legCross(now.up, legUnit(f.to - f.from, now.forward)) * (size_ * rules_.footShare);
    for (int i = 1; i < 8; ++i) {
        const LegVec way = f.from + (f.to - f.from) * (static_cast<float>(i) * 0.125f);
        for (const float aside : {-1.0f, 1.0f}) {
            LegVec floor = way + side * aside;
            crest = ground(floor, floor) ? std::max(crest, legDot(floor - way, now.up)) : crest;
        }
    }
    return crest;
}

void LegGait::feelGround(float unevenness, float slope, float dt) {
    const float wanted = std::clamp(unevenness / std::max(1e-6f, size_ * rules_.roughFull) + slope / rules_.roughSlope - 0.12f, 0.0f, 1.0f);
    rough_ += (wanted - rough_) * legEase(wanted > rough_ ? 7.0f : 2.5f, dt);  // careful at once, bold again only after a while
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
        const float fast = std::min(1.0f, pace / (size_ * rules_.paceFast));
        const float walk = rules_.reachFast > 0.0f ? rules_.reachShare + (rules_.reachFast - rules_.reachShare) * fast : rules_.reachShare;
        const float reach = size_ * (moving ? walk * stride() : rules_.restShare);
        crouch_ += (rules_.crouchShare * fast - crouch_) * legEase(10.0f, dt);
        // The body covers a stride (twice the reach) in this long; a step takes a share of it, so a fast one steps fast.
        const float cycle = 2.0f * reach / std::max(pace, 1e-3f);
        const float slower = 1.0f + rules_.roughSlow * rough_;
        const float swing = std::clamp(rules_.swingOfCycle * slower * cycle, rules_.swingLeast, rules_.swingMost * slower);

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
            if (rules_.flatFoot && f.swing >= 0.0f && f.swing < 0.75f) {
                f.hold = careful_ ? findRoom(homes[i], now, ground) : LegVec{};
            }
            if (f.swing >= 0.0f) {
                homes[i] = keepRoom(i, homes[i] + f.hold, now);
            } else if (legDot(f.slide, f.slide) > 0.0f) {
                // The hold gives way: down it goes until it catches.
                const LegVec part = f.slide * std::min(1.0f, 16.0f * dt);
                f.at = f.at + part;
                ground(f.at, f.at);
                f.slide = legLength(f.slide) < size_ * 0.008f ? LegVec{} : f.slide - part;
            }
            const LegVec under = placeIn(0.0f);
            if (f.swing >= 0.0f) {
                // Under way: it still steers, less and less as it comes down.
                LegVec to = homes[i];
                if (ground(to, to) && f.swing < 0.75f) {
                    f.to = f.to + (to - f.to) * legEase(rules_.flatFoot ? 45.0f : 14.0f, dt);
                    ground(f.to, f.to);
                }
                f.swing += dt / f.seconds;
                if (rules_.flatFoot) {
                    // It turns on the way to how the body will stand over it.
                    const float later = turn_ * (moving ? left + stance : 0.0f);
                    f.aheadTo = legTurn(now.forward, now.up, std::sin(later), std::cos(later));
                    const float part = std::min(1.0f, f.swing * 1.25f);
                    f.ahead = legUnit(f.aheadFrom + (f.aheadTo - f.aheadFrom) * (part * part * (3.0f - 2.0f * part)), f.aheadTo);
                }
                if (f.swing >= 1.0f) {
                    f.at = f.to;
                    f.swing = -1.0f;
                    f.landed = true;
                    dipSpeed_ -= size_ * rules_.dipShare * 14.0f * (1.0f + rough_) / static_cast<float>(legs_.size());
                    if (careful_ && rough_ > 0.3f && moving) {
                        // A steep hold under a foot that came down hard gives way now and then: which one follows from its count.
                        const float e = size_ * 0.07f;
                        LegVec ahead = f.at + now.forward * e;
                        LegVec aside = f.at + now.left * e;
                        if (ground(ahead, ahead) && ground(aside, aside)) {
                            const float gx = legDot(ahead - f.at, now.up) / e;
                            const float gy = legDot(aside - f.at, now.up) / e;
                            const float steep = std::hypot(gx, gy);
                            if (steep > rules_.slipSlope && (f.steps * 5 + static_cast<int>(i) * 3) % 7 < 2) {
                                f.slide = (now.forward * gx + now.left * gy) * (-size_ * rules_.slipShare / steep);
                                dipSpeed_ -= size_ * 0.9f / std::sqrt(static_cast<float>(legs_.size()));
                                // It drops towards the leg that went.
                                const LegVec rest01 = legs_[i].rest.back();
                                pitch_ -= 0.05f * std::clamp(rest01.x / size_, -1.0f, 1.0f);
                                roll_ -= 0.09f * std::clamp(rest01.y / size_, -1.0f, 1.0f);
                                ++slips_;
                            }
                        }
                    }
                    continue;
                }
                // Up fast, over, down hard on the spot: not a sine.
                const float t = f.swing;
                const float crest = rules_.flatFoot ? stepCrest(f, now, ground) : 0.0f;
                const float over01 = std::min(1.0f, t * (1.0f + 0.3f * std::max(rough_, std::min(1.0f, crest / (0.2f * size_)))));  // on rough ground it is there early and feels its way down
                const float along = over01 * over01 * (3.0f - 2.0f * over01);
                const float high = std::sin(3.14159265f * std::pow(t, 0.75f));
                const float over = std::max(0.0f, legDot(f.to - f.from, now.up));  // higher when it climbs
                f.at = f.from + (f.to - f.from) * along + now.up * (high * (size_ * rules_.liftShare * (1.0f + rules_.roughLift * rough_) + 0.5f * over));
                if (rules_.flatFoot) {
                    f.at = f.at + now.up * (crest * std::pow(std::max(0.0f, std::sin(3.14159265f * t)), 0.35f));
                }
                LegVec floor = f.at;
                if ((rough_ > 0.05f || rules_.flatFoot) && ground(floor, floor)) {
                    // Over whatever stands in its way, not through it.
                    const float clear = legDot(f.at - floor, now.up) - size_ * 0.05f * std::min(1.0f, 6.0f * (1.0f - t));
                    if (clear < 0.0f) {
                        f.at = f.at - now.up * clear;
                    }
                }
                continue;
            }
            const LegVec off = under - f.at;
            const LegVec flat = off - now.up * legDot(off, now.up);
            const float error = legLength(flat);
            // Only a foot that trails, or stands far off: one just put down ahead is where it should be.
            const float ahead = moving ? legDot(flat, legUnit(placeIn(0.05f) - under, now.forward)) : error;
            float wanting = std::max(ahead, error - reach * 0.9f);
            if (rules_.flatFoot) {
                // A hand that has been turned over too far takes a step for that alone.
                const float twist = std::acos(std::clamp(legDot(f.ahead, now.forward), -1.0f, 1.0f));
                wanting = std::max(wanting, twist > 0.6f ? reach * twist / 0.6f : 0.0f);
                // And one its arm can hardly reach any more (the body went up over something) comes along at once.
                const std::vector<LegVec>& bones = legs_[i].rest;
                float whole = 0.0f;
                for (size_t j = 0; j + 1 < bones.size(); ++j) {
                    whole += legLength(bones[j + 1] - bones[j]);
                }
                LegFrame high = drawn_;
                high.at = high.at + (now.at - last_.at);
                if (legLength(high.toWorld(bones.front()) - f.at) > whole * rules_.stretchMost) {
                    wanting = std::max(wanting, reach * 2.0f);
                }
            }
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
                feet_[i].hold = careful_ && moving && (rough_ > 0.12f || rules_.flatFoot) ? findHold(to, now, ground) : LegVec{};
                to = keepRoom(i, to + feet_[i].hold, now);
                ground(to, to);
                lift(i, to, swing);
            }
        }

        std::vector<LegVec> stand(legs_.size());
        std::vector<bool> down(legs_.size());
        for (size_t i = 0; i < legs_.size(); ++i) {
            const LegFoot& f = feet_[i];
            // A foot in the air counts where it stands in between, not how high it is lifted.
            down[i] = f.swing < 0.0f;
            stand[i] = down[i] ? f.at : f.from + (f.to - f.from) * f.swing;
        }
        if (rules_.surgeRate > 0.0f) {
            swingBody(now, moved, turned, dt);
        }
        layBody(now, ground, stand, down, 1.0f, dt);
    }
    last_ = body;
}

// The body hangs in its legs on springs: when its pace or its way changes at once, the body carries on for a moment, then
// comes after and swings a little past.
void LegGait::swingBody(const LegFrame& now, LegVec moved, float turned, float dt) {
    const LegVec jump = moved - wasMoving_;
    wasMoving_ = moved;
    const float rate = rules_.surgeRate;
    const float damp = 2.0f * rules_.surgeDamp * rate;
    const LegVec by{legDot(jump, now.forward), legDot(jump, now.left), 0.0f};
    // It is the way the body has that changes, so in its own space what it had stays behind.
    surgeSpeed_ = surgeSpeed_ - by;
    // In turning its own axes turn away under it.
    const float s = std::sin(-turned * dt);
    const float c = std::cos(-turned * dt);
    surge_ = {surge_.x * c - surge_.y * s, surge_.x * s + surge_.y * c, 0.0f};
    surgeSpeed_ = {surgeSpeed_.x * c - surgeSpeed_.y * s, surgeSpeed_.x * s + surgeSpeed_.y * c, 0.0f};
    noseSpeed_ += by.x / size_ * rules_.surgePitchDeg * 0.0174533f * rate;
    const int parts = std::max(1, static_cast<int>(std::ceil(rate * dt / 0.12f)));
    const float h = dt / static_cast<float>(parts);
    for (int i = 0; i < parts; ++i) {
        surgeSpeed_ = surgeSpeed_ + (surge_ * (-rate * rate) + surgeSpeed_ * -damp) * h;
        surge_ = surge_ + surgeSpeed_ * h;
        noseSpeed_ += (-nose_ * rate * rate * 0.4f - noseSpeed_ * damp * 0.65f) * h;
        nose_ += noseSpeed_ * h;
        // The heading it had: it bows into the turn and whips straight.
        bowSpeed_ += ((turned * 0.16f - bow_) * rate * rate * 0.5f - bowSpeed_ * damp * 0.6f) * h;
        bow_ += bowSpeed_ * h;
    }
    const float most = size_ * 0.32f;
    const float off = legLength(surge_);
    surge_ = off > most ? surge_ * (most / off) : surge_;
    nose_ = std::clamp(nose_, -0.42f, 0.42f);
    bow_ = std::clamp(bow_, -0.7f, 0.7f);
    const float hard = std::atan(legLength(speed_) * turn_ / (9.81f * size_));  // as if it were a metre big: any length unit will do
    const float mostLean = rules_.leanDeg * 0.0174533f;
    lean_ += (std::clamp(hard, -mostLean, mostLean) - lean_) * legEase(9.0f, dt);
}

// The body lies to the plane its feet make: least squares of their height over it. `tilt`: how much of the slope it takes
// (one that stands on two legs keeps upright and lets its hips down to the lower foot instead).
void LegGait::layBody(const LegFrame& now, const Ground& ground, const std::vector<LegVec>& stand, const std::vector<bool>& down, float tilt, float dt) {
    float sxx = 0.0f, syy = 0.0f, sxz = 0.0f, syz = 0.0f, mx = 0.0f, my = 0.0f, mz = 0.0f;
    float carryX = 0.0f, carryY = 0.0f;
    float lowest = 1e9f;
    int carried = 0;
    const float n = static_cast<float>(legs_.size());
    std::vector<LegVec> own(legs_.size());
    for (size_t i = 0; i < legs_.size(); ++i) {
        own[i] = now.toBody(stand[i]);
        own[i].z -= legs_[i].rest.back().z;
        lowest = std::min(lowest, own[i].z);
        mx += own[i].x / n;
        my += own[i].y / n;
        mz += own[i].z / n;
        if (down[i]) {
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
    const float slopeX = sxz / std::max(sxx, 1e-6f + 0.01f * size_ * size_);
    const float slopeY = syz / std::max(syy, 1e-6f + 0.01f * size_ * size_);
    float off = 0.0f;
    for (const LegVec& p : own) {
        const float d = p.z - mz - slopeX * (p.x - mx) - slopeY * (p.y - my);
        off += d * d / n;
    }
    feelGround(std::sqrt(off), std::hypot(slopeX, slopeY), dt);
    const float most = rules_.tiltMostDeg * 3.14159265f / 180.0f;
    const float pitch = std::clamp(std::atan(slopeX), -most, most) * tilt;
    const float roll = std::clamp(std::atan(slopeY), -most, most) * tilt;
    const float follow = legEase(rules_.tiltRate, dt);
    pitch_ += (pitch - pitch_) * follow;
    roll_ += (roll - roll_) * follow;
    const float level = mz - std::tan(pitch) * mx - std::tan(roll) * my;
    height_ += ((tilt < 1.0f ? tilt * level + (1.0f - tilt) * lowest : level) - height_) * follow;
    // What stands up under its middle lifts it: the belly clears it.
    float rise = 0.0f;
    const int looks = rules_.lookAhead > 0.0f ? 5 : 1;
    for (int i = 0; i < looks; ++i) {
        LegVec under = now.at + now.up * height_ + speed_ * (rules_.lookAhead * static_cast<float>(i) * 0.25f);
        rise = std::max(rise, ground(under, under) ? legDot(under - now.at, now.up) - height_ : 0.0f);
    }
    clear_ += (std::clamp(rise, 0.0f, size_ * rules_.clearMost) - clear_) * follow;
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
    const float cp = std::cos(pitch_ + nose_);
    const float sp = std::sin(pitch_ + nose_);
    const LegVec forward = now.forward * cp + now.up * sp;
    const float cr = std::cos(roll_ + lean_);
    const float sr = std::sin(roll_ + lean_);
    const LegVec side = legUnit(now.left * cr + now.up * sr, now.left);
    drawn_.forward = legUnit(forward, now.forward);
    drawn_.up = legUnit(legCross(drawn_.forward, side), now.up);
    drawn_.left = legCross(drawn_.up, drawn_.forward);
    drawn_.at = now.at + now.up * (height_ + clear_ + dip_) + drawn_.forward * (swayX_ + surge_.x) + drawn_.left * (swayY_ + surge_.y) - now.up * (crouch_ * size_);
}

void LegGait::follow(float seconds, const LegFrame& body, const Ground& ground, const std::vector<LegVec>& clipFeet) {
    if (legs_.empty() || clipFeet.size() != legs_.size()) {
        return;
    }
    if (!placed_ || legLength(body.at - last_.at) > size_ * 4.0f) {
        reset(body, ground);
    }
    std::vector<LegVec> stand(legs_.size());
    std::vector<bool> down(legs_.size(), false);  // no sway: the clip has its own
    for (size_t i = 0; i < legs_.size(); ++i) {
        LegFoot& f = feet_[i];
        const LegVec rest = legs_[i].rest.back();
        LegVec c = clipFeet[i];
        c.x = rest.x + (c.x - rest.x) * stride();
        const LegVec even = body.toWorld({c.x, c.y, 0.0f});
        LegVec at = even;
        ground(at, at);
        const float high = std::max(0.0f, c.z - rest.z);
        const bool was = f.swing < 0.0f;
        f.swing = high > size_ * 0.04f ? 0.5f : -1.0f;
        f.landed = !was && f.swing < 0.0f;
        f.at = at + body.up * (c.z + high * rules_.roughLift * rough_);
        f.from = f.to = at;
        stand[i] = at + body.up * rest.z;
    }
    // One long frame is as good as many short ones here, but the springs want short ones.
    const int pieces = std::clamp(static_cast<int>(std::ceil(seconds / 0.03f)), 1, 8);
    for (int piece = 0; piece < pieces && seconds > 0.0f; ++piece) {
        layBody(body, ground, stand, down, legs_.size() > 2 ? 1.0f : 0.2f, seconds / static_cast<float>(pieces));
    }
    last_ = body;
}

LegVec LegGait::layFoot(size_t leg, LegVec ankleWay, float ankle, LegVec& tip, const Ground& ground) const {
    const LegVec up = last_.up;
    const auto over = [&](LegVec p, LegVec& floor) {
        floor = p;
        return ground(floor, floor) ? legDot(p - floor, up) : 1e9f;
    };
    // The floor under its toes, all round.
    const float e = size_ * rules_.footShare;
    LegVec mid, front, rear, left, right;
    const float high = over(tip, mid);
    if (high > size_ || over(tip + last_.forward * e, front) > 1e8f || over(tip - last_.forward * e, rear) > 1e8f ||
        over(tip + last_.left * e, left) > 1e8f || over(tip - last_.left * e, right) > 1e8f) {
        return ankleWay;
    }
    const float gx = std::clamp(legDot(front - rear, up) / (2.0f * e), -1.2f, 1.2f);
    const float gy = std::clamp(legDot(left - right, up) / (2.0f * e), -1.2f, 1.2f);
    // In a hollow the toes touch before the middle does.
    const float hollow = std::max(legDot(front + rear - mid * 2.0f, up), legDot(left + right - mid * 2.0f, up)) * 0.5f;
    tip = tip + up * std::max(0.0f, std::max(hollow, 0.0f) - high);
    const LegVec normal = legUnit(up - last_.forward * gx - last_.left * gy, up);
    // Standing it lies on the slope as it lies on even ground at rest; in the air it is the clip's.
    const LegChain& own = legs_[leg];
    const LegVec rest = own.rest[own.rest.size() - 2] - own.rest.back();
    const LegVec even = legUnit(last_.forward * rest.x + last_.left * rest.y + up * rest.z, ankleWay);
    LegVec axis = legCross(up, normal);
    const float s = legLength(axis);
    const LegVec laid = s > 1e-5f ? legTurn(even, axis * (1.0f / s), s, legDot(up, normal)) : even;
    const float slope = std::hypot(gx, gy);
    const float share = std::clamp(slope * 4.0f, 0.0f, 1.0f) * std::clamp(1.0f - high / (size_ * 0.12f), 0.0f, 1.0f);
    LegVec way = legUnit(ankleWay + (laid - ankleWay) * share, laid);
    // And no part of it goes through what is behind it.
    for (int i = 0; i < 8; ++i) {
        LegVec floor;
        const float girth = size_ * rules_.girthShare;
        if (over(tip + way * (ankle * 0.5f), floor) >= girth * 0.5f && over(tip + way * ankle, floor) >= girth) {
            break;
        }
        way = legUnit(way + normal * 0.3f, normal);
    }
    return way;
}

void LegGait::bend(size_t leg, std::vector<LegVec>& joints, const Ground* ground) const {
    if (leg >= feet_.size() || joints.size() < 3) {
        return;
    }
    Ground beside;
    if (climbs_ && ground != nullptr) {
        beside = overHole(*ground);
        ground = &beside;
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
    const auto solve = [&](const auto& foot, const auto& keep) {
        for (int pass = 0; pass < 14; ++pass) {
            if (pass > 0 && legLength(joints.back() - target) < whole * 0.0008f) {
                break;
            }
            joints.back() = target;
            for (size_t i = joints.size() - 1; i-- > 0;) {
                joints[i] = joints[i + 1] + legUnit(joints[i] - joints[i + 1], want * -1.0f) * lengths[i];
                if (i + 2 == joints.size()) {
                    foot(joints[i]);
                } else if (i > 0) {
                    keep(joints[i], joints[i + 1]);
                }
            }
            joints.front() = hip;
            for (size_t i = 0; i + 1 < joints.size(); ++i) {
                joints[i + 1] = joints[i] + legUnit(joints[i + 1] - joints[i], want) * lengths[i];
            }
        }
    };
    solve([](LegVec&) {}, [](LegVec&, LegVec) {});
    if (ground == nullptr || leg >= legs_.size()) {
        return;
    }
    const LegVec up = last_.up;
    const float ankle = lengths.back();
    const LegVec way2 = layFoot(leg, legUnit(joints[joints.size() - 2] - joints.back(), up), ankle, target, *ground);
    const float girth = size_ * rules_.girthShare;
    const auto short01 = [&](LegVec p, float room) {  // how far this place is short of its room over the ground
        LegVec floor = p;
        return (*ground)(floor, floor) ? room - legDot(p - floor, up) : 0.0f;
    };
    for (int go = 0; go < 3; ++go) {
        solve([&](LegVec& joint) { joint = target + way2 * ankle; },
              [&](LegVec& joint, LegVec below) {
                  // Every joint further up stays over the ground too, and so does the middle of the bone under it.
                  const float more = std::max(short01(joint, girth * 1.6f), 2.0f * short01((joint + below) * 0.5f, girth * 1.6f));
                  joint = more > 0.0f ? joint + up * more : joint;
              });
        // A leg pulled too long to go round a hump goes over it: the foot rather comes off a little than sinks in.
        float sunk = short01(joints.back(), 0.0f);
        for (size_t i = 1; i + 1 < joints.size(); ++i) {
            sunk = std::max({sunk, short01(joints[i], girth * (i + 2 == joints.size() ? 0.7f : 1.3f)), short01((joints[i] + joints[i + 1]) * 0.5f, girth * (i + 2 == joints.size() ? 0.35f : 1.2f))});
        }
        if (sunk < size_ * 0.004f) {
            break;
        }
        target = target + up * std::min(sunk, size_ * 0.2f);
    }
}

LegFrame LegGait::footFrame(size_t leg, const Ground& ground) const {
    const LegFoot& f = feet_[leg];
    LegFrame out = last_;
    out.at = f.at;
    LegVec normal = last_.up;
    const float e = size_ * rules_.footShare;
    const LegVec side = legCross(last_.up, f.ahead);
    LegVec mid = f.at;
    LegVec front = f.at + f.ahead * e, rear = f.at - f.ahead * e, left = f.at + side * e, right = f.at - side * e;
    if (ground(mid, mid) && ground(front, front) && ground(rear, rear) && ground(left, left) && ground(right, right)) {
        const float gx = std::clamp(legDot(front - rear, last_.up) / (2.0f * e), -1.0f, 1.0f);
        const float gy = std::clamp(legDot(left - right, last_.up) / (2.0f * e), -1.0f, 1.0f);
        const float high = std::max(0.0f, legDot(f.at - mid, last_.up));
        const float share = std::clamp(1.0f - high / (size_ * 0.10f), 0.0f, 1.0f);
        normal = legUnit(last_.up - (f.ahead * gx + side * gy) * share, last_.up);
        // In a hollow, or over an edge, what lies round it carries it.
        const float hump = std::max({0.0f, legDot(front + rear - mid * 2.0f, last_.up) * 0.5f, legDot(left + right - mid * 2.0f, last_.up) * 0.5f});
        out.at = out.at + last_.up * std::min(hump * share, e);
    }
    out.up = normal;
    out.forward = legUnit(f.ahead - normal * legDot(f.ahead, normal), f.ahead);
    out.left = legCross(out.up, out.forward);
    if (f.swing >= 0.0f && rules_.footTiltDeg > 0.0f) {
        // It leaves the ground wrist first and comes down flat.
        const float t = f.swing;
        const float a = rules_.footTiltDeg * 0.0174533f * std::sin(3.14159265f * std::pow(t, 0.7f)) * (1.0f - t * 0.35f);
        out.forward = legTurn(out.forward, out.left, std::sin(a), std::cos(a));
        out.up = legTurn(out.up, out.left, std::sin(a), std::cos(a));
    }
    return out;
}

float LegGait::toes(size_t leg) const {
    const float t = feet_[leg].swing;
    if (t < 0.0f) {
        return 0.0f;
    }
    // In quickly, then wide open just before it lands, and level with the ground as it does.
    return t < 0.55f ? std::sin(3.14159265f * t / 0.55f) : -0.8f * std::sin(3.14159265f * (t - 0.55f) / 0.45f);
}

void LegGait::bendTo(std::vector<LegVec>& joints, LegVec ankle, const Ground* ground) const {
    if (joints.size() < 3) {
        return;
    }
    Ground beside;
    if (climbs_ && ground != nullptr) {
        beside = overHole(*ground);
        ground = &beside;
    }
    const LegVec hip = joints.front();
    std::vector<float> lengths(joints.size() - 1);
    float whole = 0.0f;
    for (size_t i = 0; i + 1 < joints.size(); ++i) {
        lengths[i] = legLength(joints[i + 1] - joints[i]);
        whole += lengths[i];
    }
    const float far = legLength(ankle - hip);
    if (far > whole * 0.985f) {
        ankle = hip + (ankle - hip) * (whole * 0.985f / far);
    }
    const LegVec had = legUnit(joints.back() - hip, last_.up * -1.0f);
    const LegVec want = legUnit(ankle - hip, had);
    LegVec axis = legCross(had, want);
    const float s = legLength(axis);
    if (s > 1e-5f) {
        axis = axis * (1.0f / s);
        const float c = legDot(had, want);
        for (LegVec& j : joints) {
            j = hip + legTurn(j - hip, axis, s, c);
        }
    }
    const float girth = size_ * rules_.girthShare;
    for (int pass = 0; pass < 24; ++pass) {
        if (pass > 0 && legLength(joints.back() - ankle) < whole * 0.0004f) {
            break;
        }
        joints.back() = ankle;
        for (size_t i = joints.size() - 1; i-- > 1;) {
            joints[i] = joints[i + 1] + legUnit(joints[i] - joints[i + 1], want * -1.0f) * lengths[i];
            LegVec floor = joints[i];
            if (ground != nullptr && (*ground)(floor, floor)) {
                float more = girth * 1.6f - legDot(joints[i] - floor, last_.up);
                // And the bone under it: what a place part of the way along lacks, the joint makes up for.
                for (const float share : {0.35f, 0.65f}) {
                    const LegVec part = joints[i + 1] + (joints[i] - joints[i + 1]) * share;
                    floor = part;
                    if ((*ground)(floor, floor)) {
                        more = std::max(more, (girth - legDot(part - floor, last_.up)) / share);
                    }
                }
                joints[i] = more > 0.0f ? joints[i] + last_.up * more : joints[i];
            }
        }
        for (size_t i = 0; i + 1 < joints.size(); ++i) {
            joints[i + 1] = joints[i] + legUnit(joints[i + 1] - joints[i], want) * lengths[i];
        }
    }
}

void LegGait::turnClear(std::vector<LegVec>& joints, LegVec a, LegVec b, float room) {
    if (joints.size() < 3) {
        return;
    }
    const LegVec hip = joints.front();
    const LegVec axis = legUnit(joints.back() - hip, LegVec{0.0f, 0.0f, 1.0f});
    // How near it is with its joints turned by this much. The first quarter of the first bone is in the body anyway.
    const auto nearest = [&](float angle) {
        const float s = std::sin(angle);
        const float c = std::cos(angle);
        float least = 1e9f;
        LegVec was = hip;
        for (size_t i = 1; i < joints.size(); ++i) {
            const LegVec now = hip + legTurn(joints[i] - hip, axis, s, c);
            for (int j = i == 1 ? 2 : 0; j <= 8; ++j) {
                const LegVec p = was + (now - was) * (static_cast<float>(j) * 0.125f);
                const LegVec ab = b - a;
                const float t = std::clamp(legDot(p - a, ab) / std::max(1e-9f, legDot(ab, ab)), 0.0f, 1.0f);
                least = std::min(least, legLength(p - a - ab * t));
            }
            was = now;
        }
        return least;
    };
    float best = 0.0f;
    float most = nearest(0.0f);
    if (most >= room) {
        return;
    }
    for (int i = 1; i <= 24 && most < room; ++i) {
        for (const float side : {-1.0f, 1.0f}) {
            const float angle = side * 0.05f * static_cast<float>(i);
            const float gap = nearest(angle);
            if (gap > most) {
                most = gap;
                best = angle;
            }
        }
    }
    const float s = std::sin(best);
    const float c = std::cos(best);
    for (size_t i = 1; i + 1 < joints.size(); ++i) {
        joints[i] = hip + legTurn(joints[i] - hip, axis, s, c);
    }
}

void LegGait::keepUp(std::vector<LegVec>& joints, const Ground& ground) const {
    const LegVec up = last_.up;
    const float room = size_ * rules_.armShare;
    const auto sunk = [&](LegVec p, float girth) {
        LegVec floor = p;
        return ground(floor, floor) ? girth - legDot(p - floor, up) : 0.0f;
    };
    for (int pass = 0; pass < 4; ++pass) {
        bool moved = false;
        for (size_t i = 0; i + 1 < joints.size(); ++i) {
            // How far the rest of the limb has to come up: its joints, and along its bones.
            float worst = 0.0f;
            for (size_t k = i; k + 1 < joints.size(); ++k) {
                const LegVec bone = joints[k + 1] - joints[k];
                for (int part = 1; part <= 4; ++part) {
                    const float share = 0.25f * static_cast<float>(part);
                    // On its own bone a place part of the way along comes up by only that part.
                    // A claw or blade is curved: its belly hangs below the line from its joint to its point.
                    const float girth = k + 2 == joints.size() && part < 4 ? room * 3.4f : room;
                    worst = std::max(worst, sunk(joints[k] + bone * share, girth) / (k == i ? share : 1.0f));
                }
            }
            if (worst < size_ * 0.002f) {
                break;
            }
            const LegVec bone = joints[i + 1] - joints[i];
            const float length = legLength(bone);
            const float rise = legDot(bone, up);
            const float most = std::max(rise, length * 0.9f);
            const float now = std::min(rise + worst, most);
            const LegVec flat = legUnit(bone - up * rise, last_.forward);
            const LegVec end = joints[i] + flat * std::sqrt(std::max(0.0f, length * length - now * now)) + up * now;
            const LegVec by = end - joints[i + 1];
            for (size_t k = i + 1; k < joints.size(); ++k) {
                joints[k] = joints[k] + by;
            }
            moved = true;
        }
        if (!moved) {
            break;
        }
    }
}

std::vector<LegFound> findLegs(const std::vector<LegBone>& bones) {
    std::vector<LegFound> found;
    const int count = static_cast<int>(bones.size());
    if (count < 4) {
        return found;
    }
    float low = 1e9f;
    float high = -1e9f;
    std::vector<int> children(bones.size(), 0);
    for (const LegBone& b : bones) {
        high = std::max(high, b.at.z);
        if (b.parent >= 0) {
            ++children[static_cast<size_t>(b.parent)];
        }
    }
    // The ground is where its lowest ends are (a root bone lies at the file's origin, wherever that is).
    for (size_t i = 0; i < bones.size(); ++i) {
        low = children[i] == 0 ? std::min(low, bones[i].at.z) : low;
    }
    const float tall = std::max(high - low, 1e-6f);
    // The ends by the ground, on one side or the other (a tail's end hangs in the middle), and what each bone carries of them.
    std::vector<int> left(bones.size(), 0), right(bones.size(), 0);
    std::vector<int> ends;
    for (int i = 0; i < count; ++i) {
        const LegVec at = bones[static_cast<size_t>(i)].at;
        if (children[static_cast<size_t>(i)] > 0 || at.z > low + 0.16f * tall || std::fabs(at.y) < 0.04f * tall) {
            continue;
        }
        ends.push_back(i);
        for (int b = i, guard = 0; b >= 0 && guard < count; b = bones[static_cast<size_t>(b)].parent, ++guard) {
            ++(at.y > 0.0f ? left : right)[static_cast<size_t>(b)];
        }
    }
    const auto carries = [&](int b) { return left[static_cast<size_t>(b)] + right[static_cast<size_t>(b)]; };
    const auto parentOf = [&](int b) { return bones[static_cast<size_t>(b)].parent; };
    std::vector<bool> used(bones.size(), false);
    for (const int end : ends) {
        // Down from the first bone that carries both sides, or the ends of two legs, hangs the leg.
        int hip = end;
        while (parentOf(hip) >= 0) {
            const int up = parentOf(hip);
            const size_t u = static_cast<size_t>(up);
            if (left[u] > 0 && right[u] > 0) {
                break;
            }
            // Where it takes in more ends high up, those are other legs, not toes.
            if (carries(up) > carries(hip) && bones[u].at.z > low + 0.3f * tall) {
                break;
            }
            hip = up;
        }
        if (used[static_cast<size_t>(hip)] || bones[static_cast<size_t>(hip)].at.z < low + 0.22f * tall) {
            continue;
        }
        used[static_cast<size_t>(hip)] = true;
        // From an end up to where all this leg's toes meet: the foot.
        int foot = end;
        while (foot != hip && carries(foot) < carries(hip)) {
            foot = parentOf(foot);
        }
        LegFound leg;
        for (int b = foot;; b = parentOf(b)) {
            leg.bones.push_back(b);
            if (b == hip) {
                break;
            }
        }
        std::reverse(leg.bones.begin(), leg.bones.end());
        if (leg.bones.size() < 2) {
            continue;
        }
        const LegVec at = bones[static_cast<size_t>(foot)].at;
        leg.tip = {at.x, at.y, std::min(0.0f, low)};
        leg.leftSide = at.y > 0.0f;
        found.push_back(std::move(leg));
    }
    std::stable_sort(found.begin(), found.end(), [](const LegFound& a, const LegFound& b) { return a.tip.x > b.tip.x; });
    int pairs[2] = {0, 0};
    for (LegFound& leg : found) {
        leg.pair = pairs[leg.leftSide ? 0 : 1]++;
    }
    if (pairs[0] != pairs[1]) {
        found.clear();  // not a body with legs in pairs: better none than wrong ones
    }
    return found;
}

}  // namespace colony
