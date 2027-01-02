// Street walls: lots marched along both sides of every street so neighbours touch (District.h).
#include "CityDistrictLots.h"
#include "ColonySim/CityVenues.h"

#include <algorithm>
#include <cmath>

namespace colony::district {

namespace {

constexpr double kPi = 3.14159265358979323846;
constexpr double kCell = 40.0;

std::uint64_t hashText(const std::string& s, std::uint64_t h) {
    for (const char c : s) {
        h = splitMix64(h ^ static_cast<std::uint8_t>(c));
    }
    return h;
}

}  // namespace

double Lot::height() const { return kGroundStorey + kStorey * (storeys - 1); }

std::uint64_t seedFor(std::uint64_t seed, const std::string& id) { return hashText(id, splitMix64(seed)); }

Frame::Frame(double ox, double oy, double yawDeg)
    : x(ox), y(oy), yaw(yawDeg), c(std::cos(yawDeg * kPi / 180.0)), s(std::sin(yawDeg * kPi / 180.0)) {}

Vec2 Frame::at(double lx, double ly) const { return {x + lx * c - ly * s, y + lx * s + ly * c}; }

Box Box::fromCentre(double cx, double cy, double yawDeg, double halfX, double halfY) {
    Box b;
    const Frame f(cx, cy, yawDeg);
    b.cx = cx;
    b.cy = cy;
    b.ux = f.c;
    b.uy = f.s;
    b.hx = halfX;
    b.hy = halfY;
    return b;
}

bool Box::overlaps(const Box& o, double slack) const {
    const double dx = o.cx - cx;
    const double dy = o.cy - cy;
    const double ax[4] = {ux, -uy, o.ux, -o.uy};
    const double ay[4] = {uy, ux, o.uy, o.ux};
    for (int i = 0; i < 4; ++i) {
        const double gap = std::fabs(dx * ax[i] + dy * ay[i]);
        const double r = hx * std::fabs(ux * ax[i] + uy * ay[i]) + hy * std::fabs(-uy * ax[i] + ux * ay[i]) +
                         o.hx * std::fabs(o.ux * ax[i] + o.uy * ay[i]) + o.hy * std::fabs(-o.uy * ax[i] + o.ux * ay[i]);
        if (gap >= r - slack) {
            return false;
        }
    }
    return true;
}

bool Box::contains(double px, double py) const {
    const double dx = px - cx;
    const double dy = py - cy;
    return std::fabs(dx * ux + dy * uy) <= hx && std::fabs(-dx * uy + dy * ux) <= hy;
}

void BoxField::add(const Box& b, int tag) {
    const int index = static_cast<int>(boxes_.size());
    boxes_.push_back(b);
    tags_.push_back(tag);
    const double r = std::hypot(b.hx, b.hy);
    for (int gx = key(b.cx - r); gx <= key(b.cx + r); ++gx) {
        for (int gy = key(b.cy - r); gy <= key(b.cy + r); ++gy) {
            cells_[{gx, gy}].push_back(index);
        }
    }
}

int BoxField::key(double v) { return static_cast<int>(std::floor(v / kCell)); }

bool BoxField::hits(const Box& b, int ignoreTag, double slack) const {
    const double r = std::hypot(b.hx, b.hy);
    for (int gx = key(b.cx - r); gx <= key(b.cx + r); ++gx) {
        for (int gy = key(b.cy - r); gy <= key(b.cy + r); ++gy) {
            const auto it = cells_.find({gx, gy});
            if (it == cells_.end()) {
                continue;
            }
            for (const int i : it->second) {
                const auto k = static_cast<std::size_t>(i);
                if (tags_[k] != ignoreTag && b.overlaps(boxes_[k], slack)) {
                    return true;
                }
            }
        }
    }
    return false;
}

bool BoxField::covers(double x, double y, int ignoreTag) const {
    const auto it = cells_.find({key(x), key(y)});
    if (it == cells_.end()) {
        return false;
    }
    for (const int i : it->second) {
        const auto k = static_cast<std::size_t>(i);
        if (tags_[k] != ignoreTag && boxes_[k].contains(x, y)) {
            return true;
        }
    }
    return false;
}

Box lotBox(const Lot& l) {
    const Frame f(l.x, l.y, l.yaw);
    const Vec2 c = f.at(l.w * 0.5, l.d * 0.5);
    return Box::fromCentre(c.x, c.y, l.yaw, l.w * 0.5, l.d * 0.5);
}

bool lotsOverlap(const Lot& a, const Lot& b, double slack) { return lotBox(a).overlaps(lotBox(b), slack); }

double Packer::halfRoad(const Street& s) const {
    return s.kind == "Market" ? s.width * 0.5 : s.width * 0.5 + rules_.pavement;
}

Packer::Packer(const Input& in, const Rules& rules, std::uint64_t seed) : in_(in), rules_(rules), seed_(seed) {
    for (std::size_t i = 0; i < in.streets.size(); ++i) {
        const Street& s = in.streets[i];
        if (s.kind == "Expressway") {
            continue;
        }
        for (std::size_t k = 1; k < s.points.size(); ++k) {
            const Vec2 a = s.points[k - 1];
            const Vec2 b = s.points[k];
            const double len = std::hypot(b.x - a.x, b.y - a.y);
            if (len < 0.5) {
                continue;
            }
            const double yaw = std::atan2(b.y - a.y, b.x - a.x) * 180.0 / kPi;
            streets_.add(Box::fromCentre((a.x + b.x) * 0.5, (a.y + b.y) * 0.5, yaw, len * 0.5 + halfRoad(s), halfRoad(s) - 0.02),
                         static_cast<int>(i));
        }
    }
    for (const Commons& c : in.commons) {  // counts as street, so nothing is built on it and no kerb crosses it
        if (!c.ringway) {
            streets_.add(Box::fromCentre(c.x, c.y, c.yaw, c.halfLength, c.halfWidth), -7);
        }
        for (const Ground& g : c.ground) {
            streets_.add(Box::fromCentre(g.x, g.y, g.yaw, g.halfLength, g.halfWidth), -7);
        }
    }
    for (const DeckSpan& d : in.decks) {
        blocked_.add(Box::fromCentre(d.x, d.y, d.yaw, d.length * 0.5 + 1.0, d.width * 0.5 + 2.0), 0);
    }
    for (const Venue& v : in.venues) {
        if (VenueInfo info; venueGround(v, info)) {
            blocked_.add(Box::fromCentre(v.x, v.y, v.yaw, info.halfWidth, info.halfDepth), 0);
        }
    }
    for (const DeckSpan& d : in.tracks) {
        if (!rules.character.id.empty() || d.route == kLinkRailId) {
            blocked_.add(Box::fromCentre(d.x, d.y, d.yaw, d.length * 0.5 + 1.0, d.width * 0.5 + 2.5), d.route == kLinkRailId ? kUnderRailTag : 0);
        }
    }
    for (const Plot& p : in.plots) {
        const auto own = rules.character.plots.find(p.type);
        if (own != rules.character.plots.end() && own->second.rfind("ground:", 0) == 0) {
            blocked_.add(Box::fromCentre(p.x, p.y, p.yaw, p.w * 0.5, p.d * 0.5), 0);
            continue;
        }
        if (!rules.character.id.empty() && p.storeys >= 60) {  // a spire stands on its own ground
            blocked_.add(Box::fromCentre(p.x, p.y, p.yaw, p.w * 0.5, p.d * 0.5), 0);
            continue;
        }
        // Landmarks and open plots keep their ground; the market plot itself is re-cut by the lane.
        if (p.type == "FishMarket" || p.type == "Yard" || p.type == "Park" || p.type == "Commons") {
            blocked_.add(Box::fromCentre(p.x, p.y, p.yaw, p.w * 0.5, p.d * 0.5), 0);
        }
    }
}

bool Packer::onWater(double x, double y) const {
    for (const auto& ring : in_.water) {
        bool inside = false;
        for (std::size_t i = 0, j = ring.size() - 1; i < ring.size(); j = i++) {
            if ((ring[i].y > y) != (ring[j].y > y) &&
                x < (ring[j].x - ring[i].x) * (y - ring[i].y) / (ring[j].y - ring[i].y) + ring[i].x) {
                inside = !inside;
            }
        }
        if (inside) {
            return true;
        }
    }
    return false;
}

bool Packer::inWater(const Box& b) const {
    if (onWater(b.cx, b.cy)) {
        return true;
    }
    for (const auto& ring : in_.water) {
        for (std::size_t i = 0, j = ring.size() - 1; i < ring.size(); j = i++) {
            const Vec2 p{(ring[j].x - b.cx) * b.ux + (ring[j].y - b.cy) * b.uy, (ring[j].y - b.cy) * b.ux - (ring[j].x - b.cx) * b.uy};
            const Vec2 q{(ring[i].x - b.cx) * b.ux + (ring[i].y - b.cy) * b.uy, (ring[i].y - b.cy) * b.ux - (ring[i].x - b.cx) * b.uy};
            double from = 0.0;
            double to = 1.0;
            const auto cut = [&](double start, double step, double half) {
                if (std::fabs(step) < 1e-9) {
                    return std::fabs(start) <= half;
                }
                const double u = (-half - start) / step;
                const double v = (half - start) / step;
                from = std::max(from, std::min(u, v));
                to = std::min(to, std::max(u, v));
                return from <= to;
            };
            if (cut(p.x, q.x - p.x, b.hx) && cut(p.y, q.y - p.y, b.hy)) {
                return true;
            }
        }
    }
    return false;
}

int Packer::storeysNear(double x, double y, Rng& rng) const {
    double best = 1e18;
    int storeys = 3;
    for (const Plot& p : in_.plots) {
        const double q = (p.x - x) * (p.x - x) + (p.y - y) * (p.y - y);
        if (p.storeys > 0 && p.storeys <= 40 && q < best) {
            best = q;
            storeys = p.storeys;
        }
    }
    const int jitter = static_cast<int>(rng.below(4)) - 1;  // -1, 0, 1, 2: rooftops never line up
    return std::clamp(std::min(storeys, 14) + jitter, 2, 15);
}

// A market lane is a view as well as a street: whatever stands ahead of it stays under the raised road's edge line.
int Packer::sightCap(double x, double y) const {
    int cap = 99;
    for (const Street& s : in_.streets) {
        if (s.kind != "Market") {
            continue;
        }
        const Vec2 a = s.points.front();
        const Vec2 b = s.points.back();
        const double len = std::hypot(b.x - a.x, b.y - a.y);
        const double ux = (b.x - a.x) / len;
        const double uy = (b.y - a.y) / len;
        const double along = (x - b.x) * ux + (y - b.y) * uy;
        const double off = std::fabs(-(x - b.x) * uy + (y - b.y) * ux);
        if (along > 0.0 && along < 700.0 && off < 16.0 + 0.16 * along) {
            cap = std::min(cap, along < 160.0 ? 2 : 4);
        }
    }
    // Beyond a ringway commons the houses climb in ragged groups over the hall's roof, but stay low in front of the spires:
    // from the way in, one sees those down to their feet.
    for (const Commons& c : in_.commons) {
        if (!c.ringway) {
            continue;
        }
        const Frame f(c.x, c.y, c.yaw);
        const double along = (x - c.x) * f.c + (y - c.y) * f.s;
        const double off = c.inner * (-(x - c.x) * f.s + (y - c.y) * f.c);
        if (along > 60.0 && along < 900.0 && off > -0.36 * along && off < 0.42 * along + 4.0) {
            double slope = off < 0.0 ? 0.185 : 0.135;
            if (along > c.hallAhead + 50.0) {
                slope = 0.13;
                const double angle = std::atan2(off, along) * 180.0 / kPi;
                double gap = 99.0;
                for (const Plot& p : in_.plots) {
                    const double range = std::hypot(p.x - c.x, p.y - c.y);
                    if (p.storeys >= 60 && range > 400.0 && range < 1700.0) {
                        const double px = (p.x - c.x) * f.c + (p.y - c.y) * f.s;
                        const double py = c.inner * (-(p.x - c.x) * f.s + (p.y - c.y) * f.c);
                        gap = std::min(gap, std::fabs(std::atan2(py, px) * 180.0 / kPi - angle));
                    }
                }
                if (gap > 1.8) {
                    Rng group(seedFor(seed_, c.id + ".roofs" + std::to_string(static_cast<int>(std::floor(angle / 1.7)))));
                    slope = 0.14 + (gap > 3.6 ? 0.08 : 0.03) * group.unit();
                }
            }
            cap = std::min(cap, std::max(2, static_cast<int>((slope * along - kGroundStorey) / kStorey) + 1));
        }
    }
    return cap;
}

bool Packer::fits(const Lot& l, int streetTag) const {
    const Box b = lotBox(l);
    if (streets_.hits(b, streetTag, 0.05) || blocked_.hits(b, -1, 0.05) || taken_.hits(b, -1, 0.08)) {
        return false;
    }
    return !inWater(b);
}

bool Packer::claim(double w, double d, double gate, Vec2 from, double nearest, double furthest, Lot& out) {
    constexpr double kHouse = 13.0;  // the row that closes a square
    double best = furthest;
    int tagged = -1;
    for (std::size_t i = 0; i < in_.streets.size(); ++i) {
        const Street& s = in_.streets[i];
        if (s.kind != "Street" && s.kind != "Avenue") {
            continue;
        }
        for (std::size_t k = 1; k < s.points.size(); ++k) {
            const Vec2 a = s.points[k - 1];
            const Vec2 b = s.points[k];
            const double len = std::hypot(b.x - a.x, b.y - a.y);
            if (len < w) {
                continue;
            }
            const double ux = (b.x - a.x) / len;
            const double uy = (b.y - a.y) / len;
            const double half = halfRoad(s);
            for (const bool right : {false, true}) {
                for (double pos = 0.0; pos + w <= len; pos += 1.0) {
                    Lot l;
                    l.w = static_cast<int>(w);
                    l.d = static_cast<int>(d);
                    l.yaw = std::atan2(right ? -uy : uy, right ? -ux : ux) * 180.0 / kPi;
                    const double corner = right ? pos + w : pos;
                    l.x = a.x + ux * corner + (right ? uy : -uy) * half;
                    l.y = a.y + uy * corner + (right ? -ux : ux) * half;
                    const Vec2 door = Frame(l.x, l.y, l.yaw).at(w * 0.5, 0.0);
                    const double away = std::hypot(door.x - from.x, door.y - from.y);
                    if (away < nearest || away >= best || !fits(l, static_cast<int>(i))) {
                        continue;
                    }
                    const Box box = lotBox(l);
                    bool shows = false;
                    for (const Commons& c : in_.commons) {
                        for (const Ground& g : c.ground) {
                            shows = shows || Box::fromCentre(g.x, g.y, g.yaw, g.halfLength + kHouse, g.halfWidth + kHouse).overlaps(box, 0.05);
                        }
                    }
                    if (!shows) {
                        best = away;
                        out = l;
                        out.street = s.id;
                        tagged = static_cast<int>(i);
                    }
                }
            }
        }
    }
    if (tagged < 0) {
        return false;
    }
    blocked_.add(lotBox(out), 0);
    const Vec2 front = Frame(out.x, out.y, out.yaw).at(w * 0.5, -3.0);
    gates_.add(Box::fromCentre(front.x, front.y, out.yaw, gate * 0.5, 3.5), 0);
    return true;
}

void Packer::marchSide(const Street& s, int tag, Vec2 a, Vec2 b, bool rightSide, int segment, std::vector<Lot>& out) {
    const double len = std::hypot(b.x - a.x, b.y - a.y);
    const double ux = (b.x - a.x) / len;
    const double uy = (b.y - a.y) / len;
    const double half = halfRoad(s);
    const std::string side = s.id + (rightSide ? ".R" : ".L") + std::to_string(segment);
    Rng rng(seedFor(seed_, side));
    // Local +Y points away from the street; local +X then runs along -u on the right side, +u on the left.
    const double yaw = std::atan2(rightSide ? -uy : uy, rightSide ? -ux : ux) * 180.0 / kPi;
    const bool market = s.kind == "Market";
    double pos = 0.0;
    int order = 0;
    int previous = -1;
    double previousEnd = -10.0;
    while (pos < len - rules_.lotMin) {
        const double mx = a.x + ux * pos;
        const double my = a.y + uy * pos;
        const double away = std::hypot(mx - rules_.focus.x, my - rules_.focus.y);
        if (away > rules_.packRadius) {
            pos += 10.0;
            continue;
        }
        const int span = rules_.lotMax - rules_.lotMin + 1;
        int w = rules_.lotMin + static_cast<int>(rng.below(static_cast<std::uint32_t>(span)));
        if (market) {
            w = 9 + 3 * static_cast<int>(rng.below(3));  // 9, 12 or 15: whole 3 m bays
        }
        if (away > rules_.detailRadius * 1.6) {
            w += 5;
        }
        const bool estate = !rules_.character.rows.empty();
        if (estate) {
            w = 6 * (2 + static_cast<int>(rng.below(4)));  // two to five bays
        }
        Lot l;
        l.street = s.id;
        l.yaw = yaw;
        bool ok = false;
        for (int attempt = 0; attempt < 4 && !ok; ++attempt) {
            l.w = attempt < 2 ? w : rules_.lotMin;
            l.d = (attempt % 2 == 0) ? 12 : 8;
            if (estate) {
                l.w = std::max(12, w - 6 * attempt);
                l.d = rules_.character.rowDeep;
            }
            const double corner = rightSide ? pos + l.w : pos;
            l.x = a.x + ux * corner + (rightSide ? uy : -uy) * half;
            l.y = a.y + uy * corner + (rightSide ? -ux : ux) * half;
            ok = pos + l.w <= len + 0.01 && fits(l, tag);
        }
        if (!ok) {
            pos += 1.0;
            continue;
        }
        if (estate && rules_.character.rowShare < 1.0 && rng.unit() >= static_cast<float>(rules_.character.rowShare)) {
            pos += l.w;
            continue;
        }
        l.id = side + "." + std::to_string(order);
        l.order = order++;
        const Frame f(l.x, l.y, l.yaw);
        const Vec2 mid = f.at(l.w * 0.5, l.d * 0.5);
        l.storeys = market ? 5 + static_cast<int>(rng.below(4)) : storeysNear(mid.x, mid.y, rng);
        const int cap = sightCap(mid.x, mid.y);
        if (cap > 9 && cap < 99) {  // the view over a commons ends in a jagged band of tall houses, not in empty sky
            l.storeys = std::max(l.storeys, static_cast<int>(std::min(cap, 34) * (0.72 + 0.28 * rng.unit())));
        }
        l.storeys = std::min(l.storeys, cap);
        l.finish = static_cast<int>(rng.below(kFinishes));
        l.kind = market ? LotKind::Market : (l.storeys >= 5 || rng.unit() < 0.35f) ? LotKind::Frame : LotKind::Walkup;
        if (estate) {
            const Character& c = rules_.character;
            l.kind = LotKind::Estate;
            l.storeys = c.rowLeast + static_cast<int>(rng.below(static_cast<std::uint32_t>(c.rowMost - c.rowLeast + 1)));
            l.building = choose(c.rows, rng);
            const auto rule = rules_.buildings.find(l.building);
            l.walk = rule != rules_.buildings.end() && !rule->second.rings.empty() && !rule->second.rings[0].turn.empty() ? kArcadeDeep : 0.0;
        }
        if (detailAway(rules_, mid.x, mid.y) > rules_.detailRadius) {
            l.kind = LotKind::Far;
        }
        if (previous >= 0 && std::fabs(previousEnd - pos) < 0.02) {
            Lot& p = out[static_cast<std::size_t>(previous)];
            (rightSide ? p.joinLeft : p.joinRight) = true;
            (rightSide ? l.joinRight : l.joinLeft) = true;
            if (p.finish == l.finish) {
                l.finish = (l.finish + 1 + static_cast<int>(rng.below(kFinishes - 1))) % kFinishes;
            }
        }
        taken_.add(lotBox(l), static_cast<int>(out.size()));
        previous = static_cast<int>(out.size());
        out.push_back(l);
        pos += l.w;
        previousEnd = pos;
        if (rng.unit() < static_cast<float>(rules_.alleyChance)) {
            pos += market ? 2.0 : 1.5 + 0.9 * rng.unit();  // an alley
        }
    }
}

std::vector<Lot> Packer::pack() {
    std::vector<Lot> lots;
    std::vector<std::size_t> order(in_.streets.size());
    for (std::size_t i = 0; i < order.size(); ++i) {
        order[i] = i;
    }
    // The market claims its lane first, then wide streets, then lanes: the better address wins the corner.
    std::stable_sort(order.begin(), order.end(), [this](std::size_t a, std::size_t b) {
        const auto rank = [this](std::size_t i) {
            return in_.streets[i].kind == "Market" ? 1000.0 : in_.streets[i].width;
        };
        return rank(a) > rank(b);
    });
    for (const std::size_t i : order) {
        const Street& s = in_.streets[i];
        if (s.kind == "Expressway") {
            continue;
        }
        for (std::size_t k = 1; k < s.points.size(); ++k) {
            if (std::hypot(s.points[k].x - s.points[k - 1].x, s.points[k].y - s.points[k - 1].y) < rules_.lotMin || rules_.character.rowShare <= 0.0) {
                continue;
            }
            for (const bool right : {false, true}) {
                marchSide(s, static_cast<int>(i), s.points[k - 1], s.points[k], right, static_cast<int>(k), lots);
            }
        }
    }
    fillBlocks(lots);
    return lots;
}

// Back buildings: the inside of a block fills up with whatever still fits, one lane's width back.
void Packer::fillBlocks(std::vector<Lot>& lots) {
    const std::size_t front = lots.size();
    for (std::size_t i = 0; i < front; ++i) {
        const Lot base = lots[i];
        Rng rng(seedFor(seed_, base.id + ".back"));
        for (int row = 1; row <= 3; ++row) {
            Lot l = base;
            const Frame f(base.x, base.y, base.yaw);
            const Vec2 at = f.at(0.0, row * (base.d + 1.8));
            l.x = at.x;
            l.y = at.y;
            l.id = base.id + ".back" + std::to_string(row);
            l.joinLeft = false;
            l.joinRight = false;
            const Vec2 mid = Frame(l.x, l.y, l.yaw).at(l.w * 0.5, l.d * 0.5);
            l.storeys = std::max(2, std::min(base.storeys, sightCap(mid.x, mid.y)) - static_cast<int>(rng.below(4)));
            l.finish = static_cast<int>(rng.below(kFinishes));
            l.kind = detailAway(rules_, mid.x, mid.y) > rules_.detailRadius ? LotKind::Far : base.building.empty() ? LotKind::Frame : LotKind::Estate;
            if (rng.unit() < 0.8f && fits(l, -1)) {
                taken_.add(lotBox(l), static_cast<int>(lots.size()));
                lots.push_back(l);
            }
        }
    }
}

}  // namespace colony::district
