// Puts the district rules together (District.h).
#include "District.h"

#include <algorithm>
#include <cmath>

#include "Emit.h"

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
        in.commons.push_back({p.id + ".commons", p.x + ahead.x * mid, p.y + ahead.y * mid, std::atan2(ahead.y, ahead.x) / kDegToRad,
                              rules.commonsLength * 0.5, rules.commonsHalfWidth, rules.commonsHallDepth});
        replaced.push_back(p.access);
    }
    in.plots = keep;
    in.streets.erase(std::remove_if(in.streets.begin(), in.streets.end(),
                                    [&](const Street& s) { return std::find(replaced.begin(), replaced.end(), s.id) != replaced.end(); }),
                     in.streets.end());
    in.streets.insert(in.streets.end(), lanes.begin(), lanes.end());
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

}  // namespace

Output build(const Input& source, const Rules& rules, std::uint64_t seed) {
    Input in = source;
    addMarketLanes(in, rules);
    Packer packer(in, rules, seed);
    Output out;
    out.lots = packer.pack();
    for (const Lot& l : out.lots) {
        composeFacade(l, out, seed);
    }
    int order = 0;
    for (const Street& s : in.streets) {
        if (s.kind == "Expressway") {
            continue;
        }
        const bool market = s.kind == "Market";
        out.ribbons.push_back({market ? "paving" : "asphalt", static_cast<float>(s.width), order++, s.points});
        if (market) {
            dressMarket(s, in, rules, packer, out, seed);
        } else {
            dressStreet(s, in, rules, packer, out, seed);
        }
    }
    for (const Commons& c : in.commons) {
        const Frame f(c.x, c.y, c.yaw);
        out.ribbons.push_back({"paving", static_cast<float>(c.halfWidth * 2.0), order++, {f.at(-c.halfLength, 0.0), f.at(c.halfLength, 0.0)}});
        dressCommons(c, in, out, seed);
    }
    alignVistas(in);
    // Skyline: towers keep their plot. Under about 60 storeys they are plain high-rises.
    for (const Plot& p : in.plots) {
        if (p.storeys <= 15) {
            continue;
        }
        Rng rng(seedFor(seed, p.id));
        Emit e(out, Frame(p.x, p.y, p.yaw));
        if (p.storeys >= 60) {
            const double h = 2.9 * p.storeys;
            const double r = std::clamp(h / 380.0, 0.45, 1.15);
            e.piece("DX_Tower" + std::to_string(pick(rng, 4)), 0, 0, 0, rng, 360.0 * rng.unit(), r, r, h / 380.0).lit = 1.0f;
        } else if (packer.sightCap(p.x, p.y) > 40) {
            const int volumes = 1 + pick(rng, 2);  // a slab and sometimes a lower one leaning on it
            for (int v = 0; v < volumes; ++v) {
                const double share = v == 0 ? 1.0 : 0.45 + 0.35 * rng.unit();
                e.piece("DX_Block" + std::to_string(pick(rng, 3)) + "@" + std::to_string(pick(rng, kFinishes)), v * p.w * 0.8, v * p.d * 0.3, 0, rng, 90.0 * pick(rng, 4),
                        p.w * 0.9, p.d * 0.9, 3.0 * p.storeys * share).lit = 0.6f;
            }
        }
    }
    return out;
}

}  // namespace colony::district
