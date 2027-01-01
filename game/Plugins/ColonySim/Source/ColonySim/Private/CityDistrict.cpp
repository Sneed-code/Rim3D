// Puts the district rules together (District.h).
#include "ColonySim/CityDistrict.h"

#include <algorithm>
#include <cmath>

#include "CityDistrictEmit.h"
#include "CityVenueKit.h"

namespace colony::district {

namespace {

constexpr double kDegToRad = 3.14159265358979323846 / 180.0;

// Every night market plot becomes a lane down its long axis. The lane keeps the view open: it runs on to the first
// raised road ahead (or 28 m past the plot), so the plots that stood across it give way.
void addMarketLanes(Input& in, const Rules& rules) {
    std::vector<Plot> keep;
    std::vector<Street> lanes;
    std::vector<std::string> replaced;
    for (const Plot& p : in.plots) {
        if (p.type != "NightMarket") {
            keep.push_back(p);
            continue;
        }
        const double yaw = p.yaw * kDegToRad;
        const Vec2 ahead{std::sin(yaw), -std::cos(yaw)};  // local -Y
        double reach = p.d * 0.5 + 28.0;
        for (const DeckSpan& d : in.decks) {
            const double dx = d.x - p.x;
            const double dy = d.y - p.y;
            const double along = dx * ahead.x + dy * ahead.y;
            const double off = std::fabs(-dx * ahead.y + dy * ahead.x);
            if (along > p.d * 0.5 && off < d.length * 0.5 + 2.0) {
                reach = std::min(reach, along - d.width * 0.5 - 8.0);
            }
        }
        Street s;
        s.id = p.id + ".lane";
        s.kind = "Market";
        s.district = "HA";
        const double walk = p.freeWidth > 0.0 ? p.freeWidth : 6.0;
        s.width = walk + 2.0 * (rules.marketStallDepth + rules.marketServiceGap);
        s.points = {{p.x - ahead.x * p.d * 0.5, p.y - ahead.y * p.d * 0.5}, {p.x + ahead.x * reach, p.y + ahead.y * reach}};
        lanes.push_back(s);
        const double mid = reach + 1.0 + rules.commonsLength * 0.5;
        Commons c;
        c.id = p.id + ".commons";
        c.x = p.x + ahead.x * mid;
        c.y = p.y + ahead.y * mid;
        c.yaw = std::atan2(ahead.y, ahead.x) / kDegToRad;
        c.halfLength = rules.commonsLength * 0.5;
        c.halfWidth = rules.commonsHalfWidth;
        c.hallDepth = rules.commonsHallDepth;
        in.commons.push_back(c);
        replaced.push_back(p.access);
    }
    in.plots = keep;
    in.streets.erase(std::remove_if(in.streets.begin(), in.streets.end(),
                                    [&](const Street& s) { return std::find(replaced.begin(), replaced.end(), s.id) != replaced.end(); }),
                     in.streets.end());
    in.streets.insert(in.streets.end(), lanes.begin(), lanes.end());
}

double wrap(double deg) {
    while (deg > 180.0) {
        deg -= 360.0;
    }
    while (deg < -180.0) {
        deg += 360.0;
    }
    return deg;
}

// The ground inside a bend of the ringway is a commons: one walks out from under the deck, the road sweeps round behind
// the stalls, the market hall closes the far side and the spires stand over it (concept "Rainlit Commons").
// One per district: the bend nearest to a night market. The market's own forecourt then has no hall.
void addRingwayCommons(Input& in, const Rules& rules) {
    if (in.commons.empty()) {
        return;
    }
    const Vec2 market{in.commons.front().x, in.commons.front().y};
    std::vector<DeckSpan> road;
    for (const DeckSpan& d : in.decks) {
        if (!d.ramp) {
            road.push_back(d);
        }
    }
    const auto linked = [&](std::size_t i) {
        return i + 1 < road.size() && road[i].route == road[i + 1].route && std::hypot(road[i + 1].x - road[i].x, road[i + 1].y - road[i].y) < 18.0;
    };
    int best = -1;
    double bestWay = 0.0;
    double bestInner = 0.0;
    double nearest = 260.0;
    for (const int way : {1, -1}) {  // the road may be read in either direction
        const int n = static_cast<int>(road.size());
        for (int i = 0; i < n; ++i) {
            double turn = 0.0;
            double run = 0.0;
            int k = i;
            while (k + way >= 0 && k + way < n && run < 230.0 && std::fabs(turn) < rules.bendTurn) {
                if (!linked(static_cast<std::size_t>(std::min(k, k + way)))) {
                    break;
                }
                const DeckSpan& a = road[static_cast<std::size_t>(k)];
                const DeckSpan& b = road[static_cast<std::size_t>(k + way)];
                turn += wrap(b.yaw - a.yaw);
                run += std::hypot(b.x - a.x, b.y - a.y);
                k += way;
            }
            if (std::fabs(turn) < rules.bendTurn || run < 90.0) {
                continue;
            }
            const DeckSpan& d = road[static_cast<std::size_t>(i)];
            const double far = std::hypot(d.x - market.x, d.y - market.y);
            // The last such spot before the bend begins in earnest gives the widest view.
            const double inner = turn > 0.0 ? 1.0 : -1.0;
            const double look = d.yaw + (way > 0 ? 0.0 : 180.0) + 23.0 * inner;
            int spires = 0;
            for (const Plot& p : in.plots) {
                const double range = std::hypot(p.x - d.x, p.y - d.y);
                if (p.storeys >= 60 && range > 400.0 && range < 1700.0 &&
                    std::fabs(wrap(std::atan2(p.y - d.y, p.x - d.x) / kDegToRad - look)) < 26.0) {
                    ++spires;
                }
            }
            if (spires < 2 || far > 260.0) {
                continue;  // no skyline, no ringway commons
            }
            const double score = far + 0.8 * std::fabs(run - 160.0) - 40.0 * std::min(spires, 5);
            if (score < nearest) {
                nearest = score;
                best = i;
                bestWay = way;
                bestInner = inner;
            }
        }
    }
    if (best < 0) {
        return;
    }
    const DeckSpan& start = road[static_cast<std::size_t>(best)];
    Commons c;
    c.id = in.commons.front().id + ".ringway";
    c.ringway = true;
    c.inner = bestInner;
    c.x = start.x;
    c.y = start.y;
    c.yaw = start.yaw + (bestWay > 0.0 ? 0.0 : 180.0) + 23.0 * bestInner;
    c.hallDepth = 15.0;
    // The way in passes a pier on its outer side: the pier frames the view and shelters the first stalls.
    const Frame way(c.x, c.y, c.yaw);
    double nearPier = 30.0;
    for (const Vec2& p : in.piers) {
        const double d = std::hypot(p.x - start.x, p.y - start.y);
        if (d < nearPier) {
            nearPier = d;
            c.x = p.x - 19.0 * way.c - 8.6 * bestInner * way.s;
            c.y = p.y - 19.0 * way.s + 8.6 * bestInner * way.c;
        }
    }
    const Frame f(c.x, c.y, c.yaw);
    const auto local = [&](double px, double py) {  // ahead, towards the inner side
        const double dx = px - c.x;
        const double dy = py - c.y;
        return Vec2{dx * f.c + dy * f.s, (-dx * f.s + dy * f.c) * bestInner};
    };
    // The hall stands as far out as the road allows.
    const auto hallClear = [&](double ahead, double aside) {
        for (const DeckSpan& d : road) {
            const Vec2 p = local(d.x, d.y);
            const double reach = d.width * 0.5 + 2.0;
            if (p.x > ahead - reach && p.x < ahead + c.hallDepth + reach && std::fabs(p.y - aside) < rules.hallWidth * 0.5 + reach) {
                return false;
            }
        }
        return true;
    };
    double bestHall = 0.0;
    for (double ahead = 135.0; ahead > 45.0; ahead -= 1.0) {
        for (double shift = 0.0; shift < 45.0; shift += 1.0) {  // far away is good, far aside is bad
            const double worth = ahead - 1.2 * shift;
            if (worth > bestHall && hallClear(ahead, 0.24 * ahead + shift)) {
                bestHall = worth;
                c.hallAhead = ahead;
                c.hallAside = 0.24 * ahead + shift;
            }
        }
    }
    if (bestHall <= 0.0) {
        return;  // the bend is too tight for a hall
    }
    const double x1 = c.hallAhead + 2.0;
    const auto edgeAt = [&](double a) {
        const double t = std::clamp((a - 6.0) / (x1 - 6.0), 0.0, 1.0);
        return 16.5 + (c.hallAside + rules.hallWidth * 0.5 + 3.0 - 16.5) * t;
    };
    for (double a = -15.0; a < c.hallAhead + c.hallDepth + 3.0; a += 6.0) {
        double outer = -13.0;  // open right across under the road
        for (const DeckSpan& d : road) {
            const Vec2 p = local(d.x, d.y);
            if (std::fabs(p.x - a) < 7.0 && p.y > -85.0 && p.y < 5.0) {
                outer = std::min(outer, p.y - d.width * 0.5);
            }
        }
        const double in1 = edgeAt(a);
        const Vec2 m = f.at(a, bestInner * 0.5 * (outer + in1));
        c.ground.push_back({m.x, m.y, c.yaw, 3.1, 0.5 * (in1 - outer)});
    }
    Street edge;
    edge.id = c.id + ".edge";
    edge.kind = "Edge";
    edge.district = "HA";
    edge.width = 5.0;
    edge.points = {f.at(6.0, bestInner * (edgeAt(6.0) - 5.0)), f.at(x1 - 4.0, bestInner * (edgeAt(x1 - 4.0) - 5.0))};
    c.edge = {f.at(6.0, bestInner * edgeAt(6.0)), f.at(x1 - 4.0, bestInner * edgeAt(x1 - 4.0))};
    in.streets.push_back(edge);
    in.commons.push_back(c);
    in.commons.front().hallDepth = 0.0;
}

// Ramps that would land on a commons are left out, whole.
std::vector<std::string> closeRamps(Input& in) {
    std::vector<std::string> closed;
    for (const DeckSpan& d : in.decks) {
        if (!d.ramp || d.z > 13.0) {
            continue;
        }
        for (const Commons& c : in.commons) {
            for (const Ground& g : c.ground) {
                if (Box::fromCentre(g.x, g.y, g.yaw, g.halfLength, g.halfWidth + 4.0).contains(d.x, d.y) &&
                    std::find(closed.begin(), closed.end(), d.route) == closed.end()) {
                    closed.push_back(d.route);
                }
            }
        }
    }
    in.decks.erase(std::remove_if(in.decks.begin(), in.decks.end(),
                                  [&](const DeckSpan& d) { return std::find(closed.begin(), closed.end(), d.route) != closed.end(); }),
                   in.decks.end());
    return closed;
}

// Over a ringway commons the spires stand apart: the tallest a little to the inner side of the way in, the others spread
// so each has its own piece of sky. Every one stays within 150 m of its plot.
void spreadSpires(Input& in) {
    for (const Commons& c : in.commons) {
        if (!c.ringway) {
            continue;
        }
        struct Spire {
            Plot* plot;
            double angle;
            double range;
            double home;
        };
        std::vector<Spire> sky;
        for (Plot& p : in.plots) {
            const double range = std::hypot(p.x - c.x, p.y - c.y);
            const double angle = c.inner * wrap(std::atan2(p.y - c.y, p.x - c.x) / kDegToRad - c.yaw);
            if (p.storeys >= 60 && range > 400.0 && range < 1700.0 && std::fabs(angle) < 32.0) {
                sky.push_back({&p, angle, range, angle});
            }
        }
        if (sky.empty()) {
            continue;
        }
        std::sort(sky.begin(), sky.end(), [](const Spire& a, const Spire& b) { return a.angle < b.angle; });
        std::size_t tallest = 0;
        for (std::size_t i = 1; i < sky.size(); ++i) {
            // Looks tallest, that is; a spire that is only close by does not count.
            if (sky[i].plot->storeys / sky[i].range > sky[tallest].plot->storeys / sky[tallest].range && std::fabs(sky[i].angle) < 20.0) {
                tallest = i;
            }
        }
        for (int round = 0; round < 60; ++round) {
            for (std::size_t i = 0; i < sky.size(); ++i) {
                Spire& s = sky[i];
                // The next one towards the ringway comes out from behind it.
                double pull = 0.15 * ((i == tallest ? 9.0 : i + 1 == tallest ? std::max(s.home, -2.0) : s.home) - s.angle);
                for (std::size_t k = 0; k < sky.size(); ++k) {
                    const double gap = s.angle - sky[k].angle;
                    if (k != i && std::fabs(gap) < 7.5) {
                        pull += (i > k ? 1.0 : -1.0) * 0.3 * (7.5 - std::fabs(gap));
                    }
                }
                const double most = 150.0 / s.range / kDegToRad;
                s.angle = std::clamp(s.angle + pull, s.home - most, s.home + most);
            }
        }
        for (const Spire& s : sky) {
            const double yaw = (c.yaw + c.inner * s.angle) * kDegToRad;
            s.plot->x = c.x + s.range * std::cos(yaw);
            s.plot->y = c.y + s.range * std::sin(yaw);
        }
    }
}

// Vistas: a market lane looks at the skyline, so the two spires nearest to its line of sight step onto it, each within
// its own block (under 150 m).
void alignVistas(Input& in) {
    for (const Street& s : in.streets) {
        if (s.kind != "Market") {
            continue;
        }
        const Vec2 a = s.points.front();
        const Vec2 b = s.points.back();
        const double len = std::hypot(b.x - a.x, b.y - a.y);
        const Vec2 u{(b.x - a.x) / len, (b.y - a.y) / len};
        const Vec2 right{u.y, -u.x};
        std::vector<std::pair<double, Plot*>> spires;
        for (Plot& p : in.plots) {
            const double along = (p.x - a.x) * u.x + (p.y - a.y) * u.y;
            const double off = (p.x - a.x) * right.x + (p.y - a.y) * right.y;
            if (p.storeys >= 60 && along > 500.0 && along < 1600.0 && std::fabs(off) < 0.2 * along) {
                spires.push_back({std::fabs(off) / along, &p});
            }
        }
        std::sort(spires.begin(), spires.end(), [](const auto& p, const auto& q) { return p.first < q.first; });
        const double aim[] = {-0.022, 0.062};  // the taller look left of centre, its neighbour right, as in the concept art
        for (std::size_t i = 0; i < spires.size() && i < 2; ++i) {
            Plot& p = *spires[i].second;
            const double along = (p.x - a.x) * u.x + (p.y - a.y) * u.y;
            const double off = (p.x - a.x) * right.x + (p.y - a.y) * right.y;
            const double move = std::clamp(aim[i] * along - off, -150.0, 150.0);
            p.x += right.x * move;
            p.y += right.y * move;
        }
    }
}

// Every finish of a piece is drawn by itself. A piece without a wall finish looks the same on every house, and one that is fitted out
// as a whole keeps its own: all of it is drawn as one.
void joinAlike(const PieceBook& book, Output& out) {
    std::vector<std::pair<std::string, std::string>> plain;
    for (const auto& [name, list] : out.pieces) {
        const std::string base = name.substr(0, name.find('@'));
        const auto known = book.find(base);
        if (base == name || known == book.end() || (known->second.wears && known->second.fitted < 0)) {
            continue;
        }
        const std::string one = known->second.fitted < 0 ? base : base + "@" + std::to_string(known->second.fitted);
        if (one != name) {
            plain.emplace_back(name, one);
        }
    }
    for (const auto& [name, one] : plain) {
        const std::vector<Instance> list = std::move(out.pieces.at(name));
        out.pieces.erase(name);
        std::vector<Instance>& all = out.pieces[one];
        all.insert(all.end(), list.begin(), list.end());
    }
}

}  // namespace

Output build(const Input& source, const Rules& rules, std::uint64_t seed) {
    Input in = source;
    addMarketLanes(in, rules);
    addRingwayCommons(in, rules);
    clearVenues(in);
    std::vector<std::vector<Vec2>> rings;  // the plan's tiles overlap: the same river comes with each of them
    for (std::vector<Vec2>& ring : in.water) {
        if (std::none_of(rings.begin(), rings.end(), [&](const std::vector<Vec2>& r) {
                return r.size() == ring.size() && std::equal(r.begin(), r.end(), ring.begin(), [](const Vec2& a, const Vec2& b) { return std::fabs(a.x - b.x) + std::fabs(a.y - b.y) < 0.01; });
            })) {
            rings.push_back(std::move(ring));
        }
    }
    in.water = std::move(rings);
    Output out;
    out.closedRoutes = closeRamps(in);
    const bool ringway = std::any_of(in.commons.begin(), in.commons.end(), [](const Commons& c) { return c.ringway; });
    if (ringway) {
        spreadSpires(in);  // before the houses, which leave the view of the spires free
    }
    Packer packer(in, rules, seed);
    for (const Commons& c : in.commons) {
        if (c.ringway && rules.slaveMarket && !out.slaveMarket.built) {
            Lot& yard = out.slaveMarket.lot;
            out.slaveMarket.built = packer.claim(kSlaveYardWide, kSlaveYardDeep, 7.0, Vec2{c.x, c.y}, rules.slaveMarketNear, rules.slaveMarketFar, yard);
            yard.id = "slavemarket";
            yard.finish = static_cast<int>(seedFor(seed, yard.id) % static_cast<std::uint64_t>(kFinishes));
        }
    }
    const bool grand = !rules.character.id.empty();
    std::vector<Site> sites = packer.estates();
    out.lots = packer.pack();
    packer.ring(out.lots);
    if (!grand) {
        overgrowLots(in, rules, out, seed);
    }
    planStories(sites, out.lots, in, rules, packer, seed);
    for (const Site& s : sites) {
        raiseBuilding(s, out, seed);
    }
    for (const Site& s : rowSites(out.lots, rules)) {
        raiseBuilding(s, out, seed);
    }
    bridgeSites(sites, in, rules, out, seed);
    dressShore(in, rules, packer, out, seed);
    for (const Lot& l : out.gardens) {
        dressGarden(l, out, seed);
    }
    for (const Lot& l : out.lots) {
        if (l.kind != LotKind::Estate) {
            composeFacade(l, rules, out, seed);
        }
    }
    if (out.slaveMarket.built) {
        dressSlaveMarket(out.slaveMarket.lot, out, seed);
    }
    int order = 0;
    if (grand || rules.wholeTile > 0.0 || !rules.ways.empty()) {  // of a small map nobody ever saw the river
        layWater(in, rules, out, order);
        if (!rules.character.base.empty()) {
            out.base = rules.character.base;
        }
    }
    for (const Street& s : in.streets) {
        if (s.kind == "Expressway" || s.kind == "Edge") {
            continue;
        }
        const bool market = s.kind == "Market";
        const bool highway = s.width >= 12.0 && s.id.rfind(kLinkRoadId, 0) == 0;  // asphalt whatever the district paves with
        out.ribbons.push_back({market ? "paving" : highway ? "ASPHALT" : grand && !rules.character.road.empty() ? rules.character.road : "asphalt", static_cast<float>(s.width), order++, s.points});
        if (market) {
            dressMarket(s, in, rules, packer, out, seed);
        } else if (highway && rules.character.street == "track") {
            dressCauseway(s, in, rules, packer, out, seed);
        } else if (!rules.character.street.empty()) {
            dressAvenue(s, in, rules, packer, out, seed);
        } else {
            dressStreet(s, in, rules, packer, out, seed);
        }
    }
    for (const Commons& c : in.commons) {
        if (c.ringway) {
            for (const Ground& g : c.ground) {
                const Frame f(g.x, g.y, g.yaw);
                out.ribbons.push_back({"commons", static_cast<float>(g.halfLength * 2.0), order++, {f.at(0.0, -g.halfWidth), f.at(0.0, g.halfWidth)}});
            }
            dressRingway(c, in, rules, out, seed);
            continue;
        }
        const Frame f(c.x, c.y, c.yaw);
        out.ribbons.push_back({"paving", static_cast<float>(c.halfWidth * 2.0), order++, {f.at(-c.halfLength, 0.0), f.at(c.halfLength, 0.0)}});
        dressCommons(c, in, rules, out, seed);
    }
    if (out.slaveMarket.built) {
        const Lot& yard = out.slaveMarket.lot;
        const Frame f(yard.x, yard.y, yard.yaw);
        const double mid = kSlaveYardWide * 0.5;
        out.ribbons.push_back({"commons", 8.0f, order++, {f.at(mid, 0.0), f.at(mid, 6.0)}});
        out.ribbons.push_back({"commons", static_cast<float>(kSlaveYardWide - 11.0), order++, {f.at(mid, 6.0), f.at(mid, kSlaveYardDeep - 6.0)}});
    }
    if (grand) {
        for (const Site& s : sites) {
            const auto court = rules.character.grounds.find(s.court.type);
            if (s.court.w > 0.0 && court != rules.character.grounds.end()) {
                dressGround(s.court, court->second, in, rules, out, seed, order);
            }
        }
        for (const Plot& p : in.plots) {
            auto own = rules.character.plots.find(p.type);
            if (own != rules.character.plots.end() && own->second.rfind("ground:", 0) != 0 && underRailway(in, p)) {
                own = rules.character.plots.find("Yard");  // the railway took the house: open ground, used as such
            }
            if (own != rules.character.plots.end() && own->second.rfind("ground:", 0) == 0 &&
                detailAway(rules, p.x, p.y) < rules.detailRadius * 1.35) {
                const std::string kind = own->second.substr(7);
                if (const auto rule = rules.character.grounds.find(kind); rule != rules.character.grounds.end()) {
                    dressGround(p, rule->second, in, rules, out, seed, order);
                } else {
                    dressSquare(p, kind, in, rules, out, seed, order);
                }
            }
        }
    } else {
        growGreen(in, rules, packer, out, seed);
    }
    dressVenues(in, out, seed);
    raiseOverVenues(in, rules, packer, out, seed);
    for (const DeckSpan& d : in.deckEnds) {
        if (std::find(out.closedRoutes.begin(), out.closedRoutes.end(), d.route) != out.closedRoutes.end()) {
            continue;
        }
        Rng rng(seedFor(seed, "deckend" + std::to_string(static_cast<int>(d.x)) + "." + std::to_string(static_cast<int>(d.y))));
        Emit e(out, Frame(d.x, d.y, d.yaw));
        const int walls = std::max(1, static_cast<int>(d.width / 4.0));
        for (int i = 0; i < walls; ++i) {
            e.piece("DX_Barrier", 0.0, ((i + 0.5) / walls - 0.5) * d.width, d.z, rng, 90.0).sx = static_cast<float>(d.width / walls - 0.05);
        }
    }
    if (!ringway) {
        alignVistas(in);
    }
    int spire = 0;
    // Skyline: towers keep their plot. Under about 60 storeys they are plain high-rises.
    for (const Plot& p : in.plots) {
        if (std::any_of(sites.begin(), sites.end(), [&](const Site& q) { return q.id == p.id; })) {
            continue;
        }
        if (p.storeys < 60 && underRailway(in, p)) {
            continue;
        }
        if (grand && p.storeys < 60 && detailAway(rules, p.x, p.y) < rules.detailRadius) {
            continue;  // no room for its own building: rather a gap than a picture of one where people walk
        }
        if (p.storeys <= 15) {  // the streets are lined with houses out to the ring's edge
            continue;
        }
        Rng rng(seedFor(seed, p.id));
        Emit e(out, Frame(p.x, p.y, p.yaw));
        if (p.storeys >= 60) {
            const double h = rules.spireStorey * p.storeys;
            const double r = spireScale(p, rules);
            e.piece("DX_Tower" + std::to_string(p.storeys >= 135 ? 0 : 1 + spire++ % 3), 0, 0, 0, rng, 360.0 * rng.unit(), r, r, std::min(h / 380.0, 2.0 * r)).lit = 1.0f;
        } else if (const int storeys = std::min(p.storeys, packer.sightCap(p.x, p.y)); storeys > 4) {
            farPlot(p, storeys, rules, out, seed);
        }
    }
    dressUnderRailway(in, rules, packer, out, seed);
    furnishStreets(in, rules, packer, out, seed);
    clearRailway(in, out);
    hangMainSigns(in, rules, out, seed);
    layRaisedFloor(in, rules, out, seed);
    tidyDistrict(in, rules, out);
    out.commons = in.commons;
    openRooms(out.commons, rules, out, seed);
    tidyKeepers(out);
    std::erase_if(out.pieces, [](const auto& one) { return one.second.empty(); });  // a front may have been the last of its kind
    joinAlike(in.sizes, out);
    ageThings(rules, out);
    return out;
}

}  // namespace colony::district
