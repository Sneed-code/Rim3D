// What stands along a district's streets and on its open grounds, by lists in data/city/districts.json ("things", "grounds"), and the
// covered ways between its tall houses. Nothing here knows any one district (docs/design/city-estates.md).
#include <algorithm>
#include <cmath>

#include "CityDistrictEmit.h"

namespace colony::district {

namespace {

constexpr double kDressPavement = 0.115;
constexpr double kDressGround = 0.03;
constexpr double kDressUnder = 0.2;  // what needs less room than this lies under the rest: grass, a quay

double dressBetween(Rng& rng, double a, double b) { return a + (b - a) * rng.unit(); }

bool dressStands(const Dressing& t, const Packer& packer, const Vec2& p) { return t.on.empty() || packer.onWater(p.x, p.y) == (t.on == "water"); }

}  // namespace

// The lamp and the steam of a stall that belongs to one race, and its keeper, each at the spot its model has for it.
void keepStall(Emit& e, const StallKeeper& own, double x, double y, double z, double way, Rng& rng) {
    const double c = std::cos(way / kDeg);
    const double s = std::sin(way / kDeg);
    const auto at = [&](double px, double py) { return Vec2{x + px * c - py * s, y + px * s + py * c}; };
    if (own.lamp[2] > 0.0) {
        const Vec2 p = at(own.lamp[0], own.lamp[1]);
        e.light("bulb", p.x, p.y, z + own.lamp[2], 2500, 34);
    }
    if (own.steam[2] > 0.0) {
        const Vec2 p = at(own.steam[0], own.steam[1]);
        e.piece("DX_Steam", p.x, p.y, z + own.steam[2], rng);
    }
    const Vec2 p = at(own.at.x, own.at.y);
    Person& keeper = e.person("keeper", p.x, p.y, z, way, rng);
    keeper.race = own.race;
    keeper.from = own.from;
    keeper.to = own.to;
}

void dressPut(Emit& e, const Dressing& t, double x, double y, double z, double turn, Rng& rng, const Rules& rules) {
    const std::string what = choose(t.what, rng);
    const double way = t.spin ? 360.0 * rng.unit() : turn + t.turn;
    if (!what.empty()) {
        const double size = dressBetween(rng, t.small, t.large);
        e.piece(what, x, y, z + t.z, rng, way, size, size, size).lit = t.lit ? 1.0f : 0.0f;
    }
    if (const auto own = rules.keepers.find(what); own != rules.keepers.end() && own->second.lamp[2] > 0.0) {
        keepStall(e, own->second, x, y, z, way, rng);
        return;
    }
    const double fx = std::sin(turn / kDeg);
    const double fy = -std::cos(turn / kDeg);
    if (!t.light.empty()) {
        e.light(t.light, x + fx * t.lightOut, y + fy * t.lightOut, z + t.lightZ, t.kelvin, t.watts);
    }
    for (std::size_t i = 0; i < t.people.size(); ++i) {
        if (!chance(rng, 0.7)) {
            continue;
        }
        const double aside = (static_cast<double>(i) - 0.5 * static_cast<double>(t.people.size() - 1)) * 0.9;
        const double out = t.people[i] == "vendor" ? -0.6 : t.room * 0.6 + 0.5;
        e.person(t.people[i], x + fx * out - fy * aside, y + fy * out + fx * aside, z, t.people[i] == "vendor" ? turn : turn + 180.0, rng);
    }
}

void dressThings(const Street& street, std::size_t k, const std::vector<Dressing>& things, const Rules& rules, const Packer& packer, int tag, Output& out,
                 std::uint64_t seed) {
    const Vec2 a = street.points[k - 1];
    const Vec2 b = street.points[k];
    const double len = std::hypot(b.x - a.x, b.y - a.y);
    const double kerb = street.width * 0.5;
    const bool track = rules.character.street == "track";
    Emit e(out, Frame(a.x, a.y, std::atan2(b.y - a.y, b.x - a.x) * kDeg));
    struct Taken {
        double s, y, room;
    };
    std::vector<Taken> taken;  // the list's order is its rank: what comes first gets its place
    for (std::size_t n = 0; n < things.size(); ++n) {
        const Dressing& t = things[n];
        if (street.width < t.narrowest || street.width > t.widest) {
            continue;
        }
        Rng rng(seedFor(seed, street.id + ".things" + std::to_string(k) + "." + std::to_string(n)));
        const bool middle = t.from == "middle";
        for (const double side : {1.0, -1.0}) {
            if (middle && t.at == 0.0 && side < 0.0) {
                continue;
            }
            const double y = side * (middle ? t.at : t.from == "wall" ? kerb + rules.pavement - t.at : kerb + t.at);
            for (double s = t.room + 1.0 + dressBetween(rng, 0.0, t.most); s < len - t.room - 1.0; s += dressBetween(rng, t.least, t.most)) {
                const Vec2 p = e.frame().at(s, y);
                if (detailAway(rules, p.x, p.y) > rules.detailRadius * t.reach || !chance(rng, t.share)) {
                    continue;
                }
                const Vec2 p0 = e.frame().at(s - t.room - 0.5, y);
                const Vec2 p1 = e.frame().at(s + t.room + 0.5, y);
                if (packer.streets().covers(p0.x, p0.y, tag) || packer.streets().covers(p1.x, p1.y, tag) || packer.gates().covers(p.x, p.y, -1) ||
                    packer.blocked().covers(p.x, p.y, -1) || packer.blocked().covers(p0.x, p0.y, -1) || packer.blocked().covers(p1.x, p1.y, -1) || (!track && packer.onWater(p.x, p.y)) || !dressStands(t, packer, p)) {
                    continue;
                }
                const bool under = t.room < kDressUnder;
                if (!under && std::any_of(taken.begin(), taken.end(), [&](const Taken& q) { return std::hypot(q.s - s, q.y - y) < q.room + t.room; })) {
                    continue;
                }
                if (!under) {
                    taken.push_back({s, y, t.room});
                }
                dressPut(e, t, s, y, track || middle ? 0.0 : kDressPavement, side > 0.0 ? 0.0 : 180.0, rng, rules);
            }
        }
    }
}

void dressGround(const Plot& plot, const GroundRule& rule, const Input& in, const Rules& rules, Output& out, std::uint64_t seed, int& order) {
    Rng rng(seedFor(seed, plot.id + ".ground"));
    const Frame f(plot.x, plot.y, plot.yaw);
    Emit e(out, f);
    const double hw = plot.w * 0.5;
    const double hd = plot.d * 0.5;
    if (!rule.floor.empty()) {
        out.ribbons.push_back({rule.floor, static_cast<float>(plot.d), order++, {f.at(-hw, 0.0), f.at(hw, 0.0)}});
    }
    struct Taken {
        double x, y, room;
    };
    std::vector<Taken> taken;
    const auto under = [&](double x, double y, double room) {  // a raised road's feet stand there
        const Vec2 p = f.at(x, y);
        return std::any_of(in.decks.begin(), in.decks.end(), [&](const DeckSpan& d) {
            const Frame q(d.x, d.y, d.yaw);
            const double along = (p.x - d.x) * q.c + (p.y - d.y) * q.s;
            const double across = -(p.x - d.x) * q.s + (p.y - d.y) * q.c;
            return std::fabs(along) < d.length * 0.5 + room && std::fabs(across) < d.width * 0.5 + room + 1.0;
        });
    };
    const auto free = [&](double x, double y, double room) {
        return !under(x, y, room) && std::none_of(taken.begin(), taken.end(), [&](const Taken& q) { return std::hypot(q.x - x, q.y - y) < q.room + room; });
    };
    const auto put = [&](const Dressing& t, double x, double y, double turn) {
        if (!free(x, y, t.room)) {
            return;
        }
        taken.push_back({x, y, t.room});
        if (!t.lit || detailAway(rules, plot.x, plot.y) < rules.detailRadius * 1.5) {
            dressPut(e, t, x, y, kDressGround, turn, rng, rules);
        }
    };
    for (const Dressing& t : rule.set) {
        put(t, t.x * hw, t.y * hd, 0.0);
    }
    const double ex = hw - rule.inset;
    const double ey = hd - rule.inset;
    if (rule.barrier && rule.gate * 0.5 + 0.6 < ex && detailAway(rules, plot.x, plot.y) < rules.detailRadius) {
        const double at = rule.gate * 0.5 - 1.6;  // its post stands 1.9 m beside its origin
        for (const double side : {1.0, -1.0}) {
            if (free(side * (at + 1.9), -ey, 0.4)) {
                e.piece("RD_Barrier_Arm", side * at, -ey, kDressGround, rng, side > 0.0 ? 0.0 : 180.0).lit = 1.0f;
                taken.push_back({side * (at + 1.9), -ey, 0.4});
            }
        }
    }
    for (const Dressing& t : rule.edge) {
        for (int side = 0; side < 4; ++side) {
            const double half = side % 2 == 0 ? ex : ey;
            const int count = std::max(1, static_cast<int>(std::floor(2.0 * half / dressBetween(rng, t.least, t.most))));
            const double step = 2.0 * half / count;
            for (int i = 0; i < count; ++i) {
                const double s = -half + step * (i + 0.5);
                if ((side == 0 && std::fabs(s) < rule.gate * 0.5) || !chance(rng, t.share)) {
                    continue;
                }
                const double x = side == 0 ? s : side == 1 ? ex : side == 2 ? -s : -ex;
                const double y = side == 0 ? -ey : side == 1 ? s : side == 2 ? ey : -s;
                put(t, x, y, 90.0 * side);
            }
        }
    }
    for (const Dressing& t : rule.rows) {
        const int across = std::max(1, static_cast<int>(2.0 * ex / t.least));
        const int deep = std::max(1, static_cast<int>(2.0 * ey / t.apart));
        for (int j = 0; j < deep; ++j) {
            for (int i = 0; i < across; ++i) {
                if (chance(rng, t.share)) {
                    put(t, (i - 0.5 * (across - 1)) * t.least, (j - 0.5 * (deep - 1)) * t.apart, 0.0);
                }
            }
        }
    }
    for (const Dressing& t : rule.fill) {
        const double wx = hw - rule.inset - t.room;
        const double wy = hd - rule.inset - t.room;
        if (wx <= 0.0 || wy <= 0.0) {
            continue;
        }
        const int tries = static_cast<int>(4.0 * wx * wy * t.share / (t.least * t.least));
        for (int i = 0; i < tries; ++i) {
            put(t, dressBetween(rng, -wx, wx), dressBetween(rng, -wy, wy), 90.0 * pick(rng, 4));
        }
    }
    const int folk = static_cast<int>(plot.w * plot.d * rule.folk / 100.0);
    for (int i = 0; i < folk; ++i) {
        const double x = dressBetween(rng, 2.0 - hw, hw - 2.0);
        const double y = dressBetween(rng, 2.0 - hd, hd - 2.0);
        if (free(x, y, 0.4)) {
            e.person(chance(rng, 0.6) ? "walk" : chance(rng, 0.5) ? "chat" : "stand", x, y, kDressGround, 360.0 * rng.unit(), rng);
        }
    }
}

// What stands along the water's edge: quays and cranes, a broken wall, hedges and lamps. Seen from the land its front is the water.
void dressShore(const Input& in, const Rules& rules, const Packer& packer, Output& out, std::uint64_t seed) {
    struct Taken {
        Vec2 at;
        double room;
    };
    std::vector<Taken> taken;
    for (std::size_t n = 0; n < rules.character.shore.size(); ++n) {
        const Dressing& t = rules.character.shore[n];
        const double reach = rules.detailRadius * t.reach;
        const bool under = t.room < kDressUnder;
        for (std::size_t ring = 0; ring < in.water.size(); ++ring) {
            const std::vector<Vec2>& pts = in.water[ring];
            for (std::size_t i = 0, j = pts.size() - 1; i < pts.size(); j = i++) {
                Vec2 a = pts[j];
                Vec2 b = pts[i];
                const double len = std::hypot(b.x - a.x, b.y - a.y);
                if (len < 2.0 * t.room) {
                    continue;
                }
                const Vec2 mid{(a.x + b.x) * 0.5, (a.y + b.y) * 0.5};
                const Vec2 left{-(b.y - a.y) / len, (b.x - a.x) / len};
                const bool wetLeft = packer.onWater(mid.x + left.x, mid.y + left.y);
                if (wetLeft == packer.onWater(mid.x - left.x, mid.y - left.y)) {
                    continue;  // where the plan only cut the water in two
                }
                if (wetLeft) {
                    std::swap(a, b);
                }
                Emit e(out, Frame(a.x, a.y, std::atan2(b.y - a.y, b.x - a.x) * kDeg));
                Rng rng(seedFor(seed, "shore" + std::to_string(n) + "." + std::to_string(ring) + "." + std::to_string(i)));
                for (double s = t.room + dressBetween(rng, 0.0, t.most - t.least); s <= len - t.room + 0.01; s += dressBetween(rng, t.least, t.most)) {
                    const Vec2 p = e.frame().at(s, t.at);
                    const Vec2 foot = e.frame().at(s, std::max(t.at, 1.0));
                    if (detailAway(rules, p.x, p.y) > reach || !chance(rng, t.share) || !dressStands(t, packer, p) ||
                        packer.blocked().covers(foot.x, foot.y, -1) || packer.streets().covers(foot.x, foot.y, -1) ||
                        (!under && std::any_of(taken.begin(), taken.end(), [&](const Taken& q) { return std::hypot(q.at.x - p.x, q.at.y - p.y) < q.room + t.room; }))) {
                        continue;
                    }
                    if (!under) {
                        taken.push_back({p, t.room});
                    }
                    dressPut(e, t, s, t.at, kDressGround, 0.0, rng, rules);
                }
            }
        }
    }
}

// The sea and the river as level strips, narrow ones where one stands beside them.
void layWater(const Input& in, const Rules& rules, Output& out, int& order) {
    const double reach = 1300.0;
    const double close = std::max(rules.detailRadius * 1.5, rules.wholeTile + 20.0);
    bool any = false;
    for (double y = rules.focus.y - reach; y < rules.focus.y + reach;) {
        const double away = std::fabs(y - rules.focus.y);
        const double step = away < close ? 1.0 : 8.0;
        const double mid = y + step * 0.5;
        for (const std::vector<Vec2>& ring : in.water) {
            std::vector<double> cuts;
            for (std::size_t i = 0, j = ring.size() - 1; i < ring.size(); j = i++) {
                if ((ring[i].y > mid) != (ring[j].y > mid)) {
                    cuts.push_back((ring[j].x - ring[i].x) * (mid - ring[i].y) / (ring[j].y - ring[i].y) + ring[i].x);
                }
            }
            std::sort(cuts.begin(), cuts.end());
            for (std::size_t i = 0; i + 1 < cuts.size(); i += 2) {
                const double x0 = std::max(cuts[i], rules.focus.x - reach);
                const double x1 = std::min(cuts[i + 1], rules.focus.x + reach);
                if (x1 - x0 > 0.5) {
                    out.ribbons.push_back({"WATER", static_cast<float>(step), order, {{x0, mid}, {x1, mid}}});
                    any = true;
                }
            }
        }
        y += step;
    }
    order += any ? 1 : 0;
}

void bridgeSites(const std::vector<Site>& sites, const Input& in, const Rules& rules, Output& out, std::uint64_t seed) {
    if (rules.character.bridge.empty()) {
        return;
    }
    constexpr double kPiece = 6.0;
    constexpr double kNearest = 6.0;
    constexpr double kFurthest = 40.0;
    for (std::size_t i = 0; i < sites.size(); ++i) {
        for (std::size_t j = i + 1; j < sites.size(); ++j) {
            const Site& a = sites[i];
            const Site& b = sites[j];
            const double skew = std::fabs(std::remainder(a.yaw - b.yaw, 90.0));
            if (skew > 1.0 || std::hypot(a.x - b.x, a.y - b.y) > 160.0) {
                continue;
            }
            const Frame f(a.x, a.y, a.yaw);
            const double dx = (b.x - a.x) * f.c + (b.y - a.y) * f.s;
            const double dy = -(b.x - a.x) * f.s + (b.y - a.y) * f.c;
            const bool crossed = std::fabs(std::remainder(a.yaw - b.yaw, 180.0)) > 45.0;
            const double bw = 0.5 * (crossed ? b.d : b.w);
            const double bd = 0.5 * (crossed ? b.w : b.d);
            const double gapX = std::fabs(dx) - a.w * 0.5 - bw;
            const double gapY = std::fabs(dy) - a.d * 0.5 - bd;
            const bool alongX = gapX > gapY;
            const double gap = std::max(gapX, gapY);
            const double half = alongX ? a.d * 0.5 : a.w * 0.5;
            const double other = alongX ? bd : bw;
            const double off = alongX ? dy : dx;
            const double lo = std::max(-half, off - other) + 5.0;
            const double hi = std::min(half, off + other) - 5.0;
            const double top = std::min(a.storeys, b.storeys) * 4.0 - 8.0;
            if (gap < kNearest || gap > kFurthest || hi < lo || top < 26.0) {
                continue;
            }
            Rng rng(seedFor(seed, a.id + b.id + ".bridge"));
            const int count = std::max(1, static_cast<int>(std::lround(gap / kPiece)));
            const double sign = (alongX ? dx : dy) > 0.0 ? 1.0 : -1.0;
            const double start = sign * (alongX ? a.w : a.d) * 0.5;
            const auto clear = [&](double at, double z) {  // never through the raised road or another house
                for (int n = 0; n <= count; ++n) {
                    const double s = start + sign * gap * n / count;
                    const Vec2 p = alongX ? f.at(s, at) : f.at(at, s);
                    if (z < 24.0 && std::any_of(in.decks.begin(), in.decks.end(), [&](const DeckSpan& d) { return std::hypot(d.x - p.x, d.y - p.y) < 20.0; })) {
                        return false;
                    }
                    for (const Site& s2 : sites) {
                        const Frame q(s2.x, s2.y, s2.yaw);
                        const double u = (p.x - s2.x) * q.c + (p.y - s2.y) * q.s;
                        const double v = -(p.x - s2.x) * q.s + (p.y - s2.y) * q.c;
                        if (&s2 != &a && &s2 != &b && std::fabs(u) < s2.w * 0.5 + 3.0 && std::fabs(v) < s2.d * 0.5 + 3.0) {
                            return false;
                        }
                    }
                }
                return true;
            };
            for (double z = 18.0; z < top; z += 12.0 * (1 + pick(rng, 3))) {
                const double at = dressBetween(rng, lo, hi);
                if (!chance(rng, 0.7) || !clear(at, z)) {
                    continue;
                }
                const std::string way = choose(rules.character.bridge, rng);
                for (int n = 0; n < count; ++n) {
                    const double s = start + sign * gap * (n + 0.5) / count;
                    const Vec2 p = alongX ? Vec2{s, at} : Vec2{at, s};
                    Emit e(out, f);
                    e.piece(way, p.x, p.y, z, rng, alongX ? 0.0 : 90.0, gap / count / kPiece).lit = 1.0f;
                }
            }
        }
    }
}

}  // namespace colony::district
