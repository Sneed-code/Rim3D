// What is in people's hands while they do something (Carried.h, docs/design/body-motion.md "What is in the hand").
#include "ColonySim/Carried.h"

#include "ColonySim/Defs.h"

#include <algorithm>
#include <cmath>

namespace colony::carried {

namespace {

using arm::add;
using arm::cross;
using arm::dot;
using arm::length;
using arm::mul;
using arm::sub;

constexpr double kCarriedGravity = 981.0;   // cm/s2
constexpr double kCarriedOut = 0.28;        // seconds from the belt into the hand, and back (ours)
constexpr double kCarriedPile = 0.12;       // out of a pile or into it
constexpr double kCarriedHand = 0.20;       // from hand to hand, or from hand to head
constexpr double kCarriedOver = 0.65;   // a load from the hands onto the head or the shoulders, and back
constexpr double kCarriedGap = 0.60;        // a big thing waits this long in the hands for the motion that carries it on
constexpr double kCarriedNear = 160.0;      // cm: what lies this near is what is picked up
constexpr double kCarriedFastest = 450.0;   // cm/s, as thrown out of a hand
constexpr double kCarriedTop = 0.6;         // of half its height
constexpr double kCarriedLow = 48.0;        // cm over the ground, of a body of 1.80 m: hands lower than this have a box by its sides
constexpr double kCarriedHigh = 78.0;       // and from here on by its lower edge
constexpr double kCarriedRaise = 6.0;       // what two carry goes this much higher than they were filmed with it: the arms stay bent (ours)
constexpr double kCarriedReach = 0.35;      // seconds the hands take to a thing before they lift it
constexpr double kCarriedRelease = 0.30;    // and back from it

// The middle of the palm.
V3 carriedPalm(const holds::Hand& h) { return mul(add(h.wrist, mul(add(h.index1, h.pinky1), 0.5)), 0.5); }

double carriedSmooth(double t) {
    const double s = std::clamp(t, 0.0, 1.0);
    return s * s * (3.0 - 2.0 * s);
}
// How far somebody is from having a box by its sides, bent down to the ground (0), to having both hands under it (1).
double carriedUnder(const Bearer& b, double floor) {
    const double high = ((carriedPalm(b.right).z + carriedPalm(b.left).z) * 0.5 - floor) / std::max(b.size, 0.1);
    return carriedSmooth((high - kCarriedLow) / (kCarriedHigh - kCarriedLow));
}

// Where the hands have a box by its edge, cm over its middle: near the top of its sides while it is low, by its lower edge from there up.
double carriedAt(const Kind& kind, double under) { return under * kind.grip.z + (1.0 - under) * kCarriedTop * kind.lies; }

V3 carriedUnit(const V3& v, const V3& otherwise) {
    const double l = length(v);
    return l > 1e-6 ? mul(v, 1.0 / l) : otherwise;
}

V3 carriedFlat(const V3& v, const V3& up, const V3& otherwise) {
    const V3 s = sub(v, mul(up, dot(v, up)));
    return length(s) > 1e-3 ? carriedUnit(s, otherwise) : otherwise;
}

// One unit way turned towards another, never through zero.
V3 carriedTurn(const V3& a, const V3& b, double t, const V3& spare) {
    const double c = std::clamp(dot(a, b), -1.0, 1.0);
    V3 side = sub(b, mul(a, c));
    side = length(side) > 1e-4 ? carriedUnit(side, spare) : carriedUnit(sub(spare, mul(a, dot(spare, a))), spare);
    const double angle = std::acos(c) * t;
    return carriedUnit(add(mul(a, std::cos(angle)), mul(side, std::sin(angle))), b);
}

Placed carriedMix(const Placed& a, const Placed& b, double t) {
    Placed out;
    out.at = add(mul(a.at, 1.0 - t), mul(b.at, t));
    out.x = carriedTurn(a.x, b.x, t, a.z);
    const V3 z = carriedTurn(a.z, b.z, t, a.x);
    out.z = carriedUnit(sub(z, mul(out.x, dot(z, out.x))), b.z);
    return out;
}

// The body's own axes, for what moves along with it: ahead, sideways and up from the middle of the hips.
struct CarriedFrame {
    V3 at, x, y, z;
};
CarriedFrame carriedFrame(const Bearer& body) {
    CarriedFrame f;
    f.at = mul(add(body.hipR, body.hipL), 0.5);
    f.z = carriedUnit(body.up, V3{0.0, 0.0, 1.0});
    f.x = carriedFlat(body.ahead, f.z, V3{1.0, 0.0, 0.0});
    f.y = cross(f.z, f.x);
    return f;
}
V3 carriedLocal(const CarriedFrame& f, const V3& v) { return V3{dot(v, f.x), dot(v, f.y), dot(v, f.z)}; }
V3 carriedWorld(const CarriedFrame& f, const V3& v) { return add(mul(f.x, v.x), add(mul(f.y, v.y), mul(f.z, v.z))); }

}  // namespace

std::vector<Kind> readKinds(const DefDatabase& defs) {
    std::vector<Kind> out;
    const Def* rules = defs.find("Rules", "WorkTools");
    for (const std::string& name : rules != nullptr ? rules->keys("motionTools") : std::vector<std::string>()) {
        const std::string at = "motionTools." + name + ".";
        if (!rules->has((at + "lies").c_str())) {
            continue;  // not one of ours
        }
        Kind k;
        k.name = name;
        k.hold = holds::holdFrom(rules->text((at + "hold").c_str()));
        k.thick = rules->number((at + "thickCm").c_str(), 1.0);
        k.big = rules->flag((at + "big").c_str());
        k.round = rules->flag((at + "round").c_str());
        const std::string up = rules->text((at + "lies.up").c_str());
        k.liesUp = up == "x" ? 0 : up == "y" ? 1 : 2;
        k.lies = rules->number((at + "lies.cm").c_str(), 1.0);
        k.tip = rules->number((at + "tipM").c_str(), 0.0) * 100.0;
        k.tail = rules->number((at + "tailM").c_str(), 0.0) * 100.0;
        k.shared = rules->flag((at + "shared").c_str());
        k.wide = rules->number((at + "wideCm").c_str(), 0.0);
        k.grip.on = rules->has((at + "grip").c_str());
        k.grip.bar = rules->flag((at + "grip.bar").c_str());
        k.grip.mouth = k.hold == Hold::Flute;
        k.grip.x = rules->number((at + "grip.x").c_str(), 0.0) * 100.0;
        k.grip.y = rules->number((at + "grip.y").c_str(), 0.0) * 100.0;
        k.grip.z = rules->number((at + "grip.z").c_str(), 0.0) * 100.0;
        k.grip.spread = rules->number((at + "grip.spread").c_str(), 0.0) * 100.0;
        out.push_back(std::move(k));
    }
    return out;
}

// ---- Nobody's any more ---------------------------------------------------------------------------------------------

Loose::Loose(const Kind& kind, const Placed& at, const V3& speed, bool placed) : kind_(kind), at_(at), speed_(speed), from_(at) {
    if (placed) {
        speed_ = V3{};
        bounced_ = true;
    }
}

void Loose::step(double dt, double floor) {
    if (still_ || dt <= 0.0) {
        return;
    }
    const V3 up{0.0, 0.0, 1.0};
    // Turned onto the side it lies on, the nearer way up; a long thing takes longer to go over.
    turned_ = std::min(1.0, turned_ + dt / (0.30 + std::max(kind_.tip, kind_.tail) / 300.0));
    Placed flat;
    if (kind_.liesUp == 0) {
        flat.x = mul(up, from_.x.z < 0.0 ? -1.0 : 1.0);
        flat.z = carriedFlat(from_.z, up, V3{1.0, 0.0, 0.0});
    } else if (kind_.liesUp == 1) {
        flat.x = carriedFlat(from_.x, up, V3{1.0, 0.0, 0.0});
        const V3 y = cross(from_.z, from_.x);
        flat.z = cross(flat.x, mul(up, y.z < 0.0 ? -1.0 : 1.0));
    } else {
        flat.x = carriedFlat(from_.x, up, carriedFlat(mul(from_.z, -1.0), up, V3{1.0, 0.0, 0.0}));
        flat.z = up;
    }
    const V3 where = at_.at;
    at_ = carriedMix(from_, flat, carriedSmooth(turned_));
    at_.at = where;
    speed_.z -= kCarriedGravity * dt;
    at_.at = add(at_.at, mul(speed_, dt));
    // On the ground with its lowest end, whichever way it is turned.
    const double lowest = std::max(kind_.lies, at_.x.z > 0.0 ? at_.x.z * kind_.tail : -at_.x.z * kind_.tip);
    if (at_.at.z <= floor + lowest) {
        at_.at.z = floor + lowest;
        const double down = speed_.z;
        speed_.z = !bounced_ && down < -120.0 ? -0.22 * down : 0.0;
        bounced_ = bounced_ || down < -120.0;
        const double keeps = std::exp(-(kind_.round ? 1.6 : 9.0) * dt);
        speed_.x *= keeps;
        speed_.y *= keeps;
        if (turned_ >= 1.0 && speed_.z == 0.0 && speed_.x * speed_.x + speed_.y * speed_.y < 9.0) {
            still_ = true;
        }
    }
}

// ---- In somebody's hands --------------------------------------------------------------------------------------------

const Carrier::Item* Carrier::has(const std::string& thing) const {
    for (const Item& i : items_) {
        if (i.kind.name == thing && !i.going && !i.into) {
            return &i;
        }
    }
    return nullptr;
}

bool Carrier::has(const std::string& thing, Placed& at) const {
    const Item* i = has(thing);
    if (i != nullptr) {
        at = i->at;
    }
    return i != nullptr;
}

bool Carrier::holds(bool right) const {
    return std::any_of(items_.begin(), items_.end(), [right](const Item& i) {
        return !i.going && i.stays && (i.by == By::Both || (i.by == By::Right) == right);
    });
}

Placed Carrier::held(const Item& item, const Ask& ask) const {
    Placed out = holds::bear(item.kind.hold, ask.body, item.by != By::Left, item.kind.thick);
    const double under = item.kind.grip.bar ? 1.0 : carriedUnder(ask.body, ask.floor);
    if (item.kind.shared && ask.partner != nullptr && ask.partner->drawn_) {
        const V3 line = sub(ask.partner->palms_, palms_);
        const V3 across = cross(out.z, line);
        const double far = length(across);
        if (far > 1.0) {
            const V3 x = mul(across, 1.0 / far);
            out.x = dot(x, item.at.x) < 0.0 ? mul(x, -1.0) : x;  // as it stood, never turned round
            out.at = add(mul(add(palms_, ask.partner->palms_), 0.5), mul(out.z, under * kCarriedRaise * ask.body.size - carriedAt(item.kind, under)));
        }
    }
    if (!item.kind.shared && item.kind.grip.on && item.kind.hold == Hold::Between) {
        // The hands as filmed are under its edge, not at its middle: it rides that much higher, or no arm would be long enough.
        out.at = add(out.at, mul(out.z, under * kCarriedRaise * ask.body.size - carriedAt(item.kind, under)));
    }
    if (item.kind.big && item.kind.hold == Hold::Between) {
        out.at.z = std::max(out.at.z, ask.floor + item.kind.lies);  // never into the ground
    }
    return out;
}

double Carrier::size(const Item& item, const Ask& ask) const {
    if (item.kind.wide <= 0.0) {
        return 1.0;
    }
    return std::clamp(length(sub(carriedPalm(ask.body.right), carriedPalm(ask.body.left))) / item.kind.wide, 0.85, 1.4);
}

// At the belt or in the pocket behind it: small, upright, half under the clothes.
Placed Carrier::belt(const Item& item, const Ask& ask) const {
    const bool right = item.by == By::Left ? false : item.ball != 1;
    const CarriedFrame f = carriedFrame(ask.body);
    Placed out;
    out.at = add(right ? ask.body.hipR : ask.body.hipL, mul(f.x, -4.0 * ask.body.size));
    out.x = mul(f.z, -1.0);
    out.z = f.x;
    return out;
}

void Carrier::start(Item& item, const Placed& from, double seconds, const Ask& ask) {
    const CarriedFrame f = carriedFrame(ask.body);
    item.offset.at = carriedLocal(f, sub(from.at, f.at));
    item.offset.x = carriedLocal(f, from.x);
    item.offset.z = carriedLocal(f, from.z);
    item.blend = 0.0;
    item.blendTime = std::max(0.01, seconds);
    item.scaleFrom = item.scale;
}

void Carrier::letGo(const Item& item, const Ask& ask, bool placed) {
    if (ask.lying == nullptr) {
        return;
    }
    V3 speed = mul(item.speed, 0.8);
    const double fast = length(speed);
    speed = fast > kCarriedFastest ? mul(speed, kCarriedFastest / fast) : speed;
    ask.lying->emplace_back(item.kind, item.at, speed, placed);
}

void Carrier::juggle(Item& item, const Span& span, const Ask& ask, Placed& out) const {
    const int n = static_cast<int>(span.throws.size());
    const double length1 = std::max(0.1, static_cast<double>(ask.length));
    const auto when = [&](int g) {
        const int round = g >= 0 ? g / n : (g - n + 1) / n;
        return static_cast<double>(round) * length1 + static_cast<double>(span.throws[static_cast<size_t>(g - round * n)]);
    };
    const auto rightThrows = [&](int g) { return ((g % n + n) % n % 2 == 0) == span.rightFirst; };
    const double now = static_cast<double>(rounds_) * length1 + static_cast<double>(ask.time);
    // The last throw that was this ball's.
    int last = -3 + item.ball;
    while (when(last + 3) <= now) {
        last += 3;
    }
    const double beat = length1 / static_cast<double>(n);
    const double caught = when(last + 3) - 1.25 * beat;  // it rests in the hand before it is thrown again
    const bool lands = rightThrows(last + 3);
    Item inHand = item;
    inHand.by = lands ? By::Right : By::Left;
    out = held(inHand, ask);
    if (last < 0 || now >= caught) {
        item.thrown = -1;
        return;
    }
    const double left = when(last);
    if (item.thrown != last) {
        item.thrown = last;
        item.thrownFrom = item.blend >= 1.0 ? item.at.at : out.at;
    }
    const double flight = std::max(0.05, caught - left);
    const double s = std::clamp((now - left) / flight, 0.0, 1.0);
    const V3 up = carriedUnit(ask.body.up, V3{0.0, 0.0, 1.0});
    out.at = add(add(mul(item.thrownFrom, 1.0 - s), mul(out.at, s)), mul(up, 0.5 * kCarriedGravity * flight * flight * s * (1.0 - s)));
}

void Carrier::come(const Span& span, const Kind& kind, int index, int ball, const Ask& ask) {
    Item item;
    item.id = nextId_++;
    item.kind = kind;
    if (span.hold != Hold::None) {
        item.kind.hold = span.hold;
    }
    item.by = span.by;
    item.span = index;
    item.end = span.end;
    item.ball = ball;
    item.claimed = true;
    Placed from = held(item, ask);
    double seconds = kCarriedPile;
    item.scale = 0.55;
    if (span.source == Source::Belt && !kind.big) {
        from = belt(item, ask);
        seconds = kCarriedOut + 0.05 * std::max(0, ball);
        item.scale = 0.3;
    } else if (span.source == Source::Partner && ask.partner != nullptr && ask.partner->has(span.thing) != nullptr) {
        from = ask.partner->has(span.thing)->at;
        seconds = kCarriedHand;
        item.scale = 1.0;
    } else if (span.source == Source::Ground && ask.lying != nullptr) {
        size_t best = ask.lying->size();
        double near = kCarriedNear;
        for (size_t i = 0; i < ask.lying->size(); ++i) {
            const double far = length(sub((*ask.lying)[i].at().at, from.at));
            if ((*ask.lying)[i].thing() == span.thing && far < near) {
                best = i;
                near = far;
            }
        }
        if (best < ask.lying->size()) {
            from = (*ask.lying)[best].at();
            ask.lying->erase(ask.lying->begin() + static_cast<std::ptrdiff_t>(best));
            seconds = 0.15 + near / 300.0;
            item.scale = 1.0;
        }
    }
    item.at = from;
    start(item, from, seconds, ask);
    items_.push_back(std::move(item));
}

void Carrier::step(const std::vector<Kind>& kinds, const Ask& ask) {
    const double dt = std::max(0.0, ask.dt);
    palms_ = mul(add(carriedPalm(ask.body.right), carriedPalm(ask.body.left)), 0.5);
    drawn_ = true;
    if (ask.spans != nullptr) {
        if (ask.serial != serial_) {
            serial_ = ask.serial;
            rounds_ = 0;
            for (Item& i : items_) {
                i.span = -1;
            }
        } else if (ask.time < lastTime_ - 0.01f) {
            ++rounds_;
        }
        lastTime_ = ask.time;
    }
    for (Item& i : items_) {
        i.claimed = false;
    }
    // What the clip has in the hands at this moment.
    for (size_t s = 0; ask.spans != nullptr && s < ask.spans->size(); ++s) {
        const Span& span = (*ask.spans)[s];
        const float end = span.to > 0.0f ? span.to : ask.length + 1.0f;
        const auto kind = std::find_if(kinds.begin(), kinds.end(), [&span](const Kind& k) { return k.name == span.thing; });
        if (ask.time < span.from || ask.time > end || kind == kinds.end()) {
            continue;
        }
        const Hold hold = span.hold != Hold::None ? span.hold : kind->hold;
        const int balls = span.throws.empty() ? 1 : 3;
        for (int b = 0; b < balls; ++b) {
            const int ball = balls > 1 ? b : -1;
            const auto mine = std::find_if(items_.begin(), items_.end(), [&](const Item& i) { return !i.claimed && !i.into && i.kind.name == span.thing && i.ball == ball; });
            if (mine == items_.end()) {
                come(span, *kind, static_cast<int>(s), ball, ask);
                continue;
            }
            mine->claimed = true;
            if (mine->going || mine->by != span.by || mine->kind.hold != hold) {
                mine->going = false;
                mine->by = span.by;
                const bool over = mine->kind.hold != hold && kind->big;  // up onto the head or down off the shoulders
                mine->kind = *kind;
                mine->kind.hold = hold;
                start(*mine, mine->at, over ? kCarriedOver : kCarriedHand, ask);
            }
            mine->span = static_cast<int>(s);
            mine->end = span.end;
            mine->stays = false;
            mine->gap = 0.0;
        }
    }
    // What it has no more.
    std::vector<Item> left;
    for (Item& i : items_) {
        if (!i.claimed && !i.going && !i.into) {
            const bool over = ask.spans != nullptr && i.span >= 0 && static_cast<size_t>(i.span) < ask.spans->size() && !i.stays &&
                              (*ask.spans)[static_cast<size_t>(i.span)].thing == i.kind.name;  // the clip goes on without it
            const bool falls = !over && (ask.leaves == Leaves::Loses || (ask.leaves == Leaves::Runs && i.kind.big));
            if (falls) {
                letGo(i, ask, false);
                continue;
            }
            const End end = over ? i.end : i.kind.big ? End::Ground : End::Belt;
            if (!over && i.kind.big && i.gap < kCarriedGap) {
                i.stays = true;  // the motion that carries it on comes in a moment
                i.gap += dt;
            } else if (end == End::Partner && i.gap < 0.5 && (ask.partner == nullptr || ask.partner->has(i.kind.name) == nullptr)) {
                i.gap += dt;
            } else if (end == End::Partner) {
                continue;
            } else if (end == End::Ground || (end == End::Belt && i.kind.big)) {
                letGo(i, ask, over);
                continue;
            } else if (end == End::Stay) {
                if (ask.lying != nullptr) {
                    Kind hangs = i.kind;
                    hangs.lies = i.at.at.z - ask.floor;
                    hangs.liesUp = 2;
                    ask.lying->emplace_back(hangs, i.at, V3{}, true);
                    ask.lying->back().rest();
                }
                continue;
            } else {
                i.going = end == End::Belt;
                i.into = end == End::Goods;
                start(i, i.at, i.going ? kCarriedOut : kCarriedPile, ask);
            }
        }
        left.push_back(std::move(i));
    }
    items_ = std::move(left);

    shown_.clear();
    const CarriedFrame f = carriedFrame(ask.body);
    std::vector<Item> kept;
    for (Item& i : items_) {
        const bool leaves = i.going || i.into;
        if (leaves && i.blend >= 1.0) {
            continue;  // away
        }
        Placed to = i.going ? belt(i, ask) : held(i, ask);
        const bool thrown = !leaves && i.ball >= 0 && ask.spans != nullptr && i.span >= 0 && static_cast<size_t>(i.span) < ask.spans->size();
        if (thrown) {
            juggle(i, (*ask.spans)[static_cast<size_t>(i.span)], ask, to);
        }
        i.blend = std::min(1.0, i.blend + dt / i.blendTime);
        const double t = carriedSmooth(i.blend);
        if (i.blend < 1.0) {
            Placed from;
            from.at = add(f.at, carriedWorld(f, i.offset.at));
            from.x = carriedWorld(f, i.offset.x);
            from.z = carriedWorld(f, i.offset.z);
            to = carriedMix(from, to, t);
        }
        i.scale = i.scaleFrom + ((leaves ? (i.going ? 0.3 : 0.55) : size(i, ask)) - i.scaleFrom) * t;
        if (dt > 1e-4) {
            i.speed = add(mul(i.speed, 0.4), mul(sub(to.at, i.at.at), 0.6 / dt));
        }
        i.at = to;
        shown_.push_back(Shown{i.id, i.kind.name, i.at, i.scale});
        kept.push_back(std::move(i));
    }
    items_ = std::move(kept);
}

// ---- The hands to the thing ------------------------------------------------------------------------------------------

V3 palmOf(const V3& wrist, const arm::HandFrame& frame, double size) { return add(wrist, add(mul(frame.fingers, 7.0 * size), mul(frame.palm, 2.0 * size))); }

namespace {

// The end of the thing this one has, as the way from its middle out to them: 1 or -1 along its x or y.
double carriedEnd(const Kind& kind, const Placed& at, const Bearer& body, V3& axis) {
    axis = kind.grip.y != 0.0 ? cross(at.z, at.x) : at.x;
    return dot(sub(carriedFrame(body).at, at.at), axis) < 0.0 ? -1.0 : 1.0;
}

// Sideways for this body, flat, to its right.
V3 carriedRight(const Bearer& body) {
    return carriedFlat(sub(body.shoulderR, body.shoulderL), carriedUnit(body.up, V3{0.0, 0.0, 1.0}), V3{0.0, 1.0, 0.0});
}

}  // namespace

V3 gripAt(const Kind& kind, const Placed& at, const Bearer& body, bool right, double floor) {
    const Grip& g = kind.grip;
    if (g.mouth) {
        return add(at.at, mul(at.x, (g.x + (right ? g.spread : 0.0)) * std::clamp(body.size, 0.85, 1.1)));
    }
    V3 axis;
    const V3 middle = add(at.at, mul(at.z, g.bar ? g.z : carriedAt(kind, carriedUnder(body, floor))));
    const double end = carriedEnd(kind, at, body, axis);
    const V3 side = carriedRight(body);
    if (kind.shared) {
        const V3 across = cross(at.z, axis);
        return add(middle, add(mul(axis, end * (g.x + g.y)), mul(across, (dot(across, side) < 0.0 ? -0.5 : 0.5) * (right ? g.spread : -g.spread))));
    }
    return add(middle, mul(axis, (dot(axis, side) < 0.0 ? -1.0 : 1.0) * (right ? 1.0 : -1.0) * (g.x + g.y)));
}

void Gripper::step(const std::vector<Kind>& kinds, const Ask& ask) {
    const double dt = std::max(0.0, ask.dt);
    const Kind* kind = nullptr;
    Placed at;
    bool there = false;
    for (size_t s = 0; ask.spans != nullptr && !ask.loses && !there && s < ask.spans->size(); ++s) {
        const Span& span = (*ask.spans)[s];
        const auto k = std::find_if(kinds.begin(), kinds.end(), [&span](const Kind& one) { return one.name == span.thing; });
        if (k == kinds.end() || !k->grip.on || span.by != By::Both || (ask.helps && !k->shared) || (span.hold != Hold::None && span.hold != k->hold) ||
            static_cast<double>(ask.time) < static_cast<double>(span.from) - kCarriedReach || (span.to > 0.0f && ask.time > span.to)) {
            continue;
        }
        kind = &*k;
        there = ask.holder != nullptr && ask.holder->has(span.thing, at);
        double near = kCarriedNear;
        for (size_t i = 0; !there && span.source == Source::Ground && ask.lying != nullptr && i < ask.lying->size(); ++i) {
            const double far = length(sub((*ask.lying)[i].at().at, carriedFrame(ask.body).at));
            if ((*ask.lying)[i].thing() == span.thing && far < near) {
                near = far;
                at = (*ask.lying)[i].at();
            }
        }
        there = there || near < kCarriedNear;
    }
    const CarriedFrame f = carriedFrame(ask.body);
    for (int side = 0; side < 2; ++side) {
        Want& w = now_[side];
        const bool right = side == 1;
        const holds::Hand& hand = right ? ask.body.right : ask.body.left;
        if (!there) {
            // Away from where it was, along with the body.
            come_[side] = std::max(0.0, come_[side] - dt / (ask.loses ? 0.5 * kCarriedRelease : kCarriedRelease));
            w.weight = carriedSmooth(come_[side]);
            w.wrist = add(f.at, carriedWorld(f, offset_[side]));
            continue;
        }
        bar_ = kind->grip.bar;
        come_[side] = std::min(1.0, come_[side] + dt / kCarriedReach);
        w.weight = carriedSmooth(come_[side]);
        const double size = ask.body.size;
        V3 goal = gripAt(*kind, at, ask.body, right, ask.floor);
        if (kind->grip.mouth) {
            // The pads of its first fingers on top of it, the hand turned as it was filmed.
            const V3 pads = mul(add(hand.index3, hand.middle2), 0.5);
            w.turned = false;
            w.wrist = add(hand.wrist, sub(add(goal, mul(at.z, kind->thick + 0.6 * size)), pads));
        } else {
            V3 axis;
            const double end = carriedEnd(*kind, at, ask.body, axis);
            const V3 side2 = carriedRight(ask.body);
            // From the thing out past this hand.
            const V3 out = kind->shared ? mul(axis, end) : mul(axis, (dot(axis, side2) < 0.0 ? -1.0 : 1.0) * (right ? 1.0 : -1.0));
            arm::HandFrame frame;
            if (kind->grip.bar) {
                // Over the bar and round it from the side of the thing: the knuckles towards it, the load in the bent fingers.
                frame.fingers = carriedUnit(add(mul(f.z, -0.85), mul(f.x, 0.53)), f.x);
                const V3 back = kind->shared ? out : mul(f.x, -1.0);
                frame.palm = carriedUnit(sub(back, mul(frame.fingers, dot(back, frame.fingers))), back);
            } else {
                // The fingers under its lower edge, the heel of the hand against its side; bent down to it, flat against the top of that side.
                const double off = carriedUnder(ask.body, ask.floor);
                const V3 in = mul(out, -1.0);
                const V3 under = kind->shared ? in : carriedUnit(add(f.x, mul(in, 0.55)), f.x);
                const V3 palmUnder = carriedUnit(add(f.z, mul(in, 0.35)), f.z);
                const V3 flat = carriedUnit(add(mul(f.z, -0.5), f.x), f.x);
                frame.palm = carriedTurn(in, palmUnder, off, f.x);
                const V3 fingers = carriedTurn(flat, under, off, in);
                frame.fingers = carriedUnit(sub(fingers, mul(frame.palm, dot(fingers, frame.palm))), f.x);
            }
            w.turned = true;
            w.frame = frame;
            const V3 palm = palmOf(V3{}, frame, size);
            w.wrist = sub(goal, palm);
        }
        offset_[side] = carriedLocal(f, sub(w.wrist, f.at));
    }
}

}  // namespace colony::carried
