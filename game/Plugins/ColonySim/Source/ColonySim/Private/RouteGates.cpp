#include "ColonySim/RouteGates.h"

#include "ColonySim/CityGround.h"
#include "ColonySim/Defs.h"
#include "ColonySim/Highway.h"
#include "ColonySim/JoinedWorld.h"
#include "ColonySim/OuterLand.h"
#include "ColonySim/Railway.h"
#include "ColonySim/Sim.h"
#include "ColonySim/World.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <map>
#include <utility>

namespace colony {

namespace {

constexpr int kGradeSpread = 400;        // rounds at most until every point knows of the others; one is enough along a line
constexpr int kGradeSettle = 80;         // rounds of moving back towards the land

// Every point's value lowered (sign 1) or raised (-1) to what its neighbours' values reach at `grade`.
void gradeSpread(std::vector<float>& v, const std::vector<GradeLink>& links, float grade, float sign) {
    for (int round = 0; round < kGradeSpread; ++round) {
        bool moved = false;
        const auto pull = [&](const GradeLink& l) {
            const float rise = grade * l.metres;
            float& a = v[l.a];
            float& b = v[l.b];
            if (sign * (a - b) > rise + 1.0e-4f) {
                a = b + sign * rise;
                moved = true;
            } else if (sign * (b - a) > rise + 1.0e-4f) {
                b = a + sign * rise;
                moved = true;
            }
        };
        for (const GradeLink& l : links) {
            pull(l);
        }
        for (size_t i = links.size(); i-- > 0;) {
            pull(links[i]);
        }
        if (!moved) {
            return;
        }
    }
}

}  // namespace

static void gradePlan(std::vector<GradePoint>& points, const std::vector<GradeLink>& links, float grade, float lift, const std::vector<uint8_t>& below) {
    const size_t n = points.size();
    constexpr float kFar = 1.0e8f;
    // What the pinned heights leave open to each point.
    std::vector<float> top(n, kFar);
    std::vector<float> floor(n, -kFar);
    for (size_t i = 0; i < n; ++i) {
        if (points[i].pinned) {
            top[i] = floor[i] = points[i].land;
        }
    }
    gradeSpread(top, links, grade, 1.0f);
    gradeSpread(floor, links, grade, -1.0f);
    std::vector<uint8_t> torn(n, 0);  // the pinned heights lie too far apart here
    for (size_t i = 0; i < n; ++i) {
        torn[i] = floor[i] > top[i] + 1.0e-3f ? 1 : 0;
    }
    // Then what the water leaves open: over it, or well below it.
    std::vector<float> wet(n, -kFar);
    std::vector<float> deep(n, kFar);
    for (size_t i = 0; i < n; ++i) {
        const GradePoint& p = points[i];
        if (!p.pinned) {
            wet[i] = below[i] != 0 ? -kFar : p.least;
            deep[i] = below[i] != 0 ? p.under : kFar;
        }
    }
    gradeSpread(wet, links, grade, -1.0f);
    gradeSpread(deep, links, grade, 1.0f);
    for (size_t i = 0; i < n; ++i) {
        if (torn[i] == 0) {
            const float low = std::min(std::max(floor[i], wet[i]), top[i]);
            top[i] = std::max(std::min(top[i], deep[i]), floor[i]);
            floor[i] = std::min(low, top[i]);
        }
    }
    const auto within = [&](size_t i, float z) { return torn[i] != 0 ? 0.5f * (floor[i] + top[i]) : std::clamp(z, floor[i], top[i]); };
    // Between never over the land and never under it: nowhere too steep, and as near as that can be everywhere.
    std::vector<float> up(n);
    for (size_t i = 0; i < n; ++i) {
        up[i] = points[i].land;
    }
    std::vector<float> down = up;
    gradeSpread(up, links, grade, -1.0f);
    gradeSpread(down, links, grade, 1.0f);
    for (size_t i = 0; i < n; ++i) {
        points[i].z = points[i].pinned ? points[i].land : within(i, down[i] + lift * (up[i] - down[i]));
    }
    if (lift <= 0.0f) {
        return;  // never over its land
    }
    // One peak should not lift the line for miles: each point goes back towards its own land as far as its neighbours let it.
    std::vector<std::vector<std::pair<size_t, float>>> beside(n);
    for (const GradeLink& l : links) {
        beside[l.a].push_back({l.b, grade * l.metres});
        beside[l.b].push_back({l.a, grade * l.metres});
    }
    const auto settle = [&](size_t i) {
        if (points[i].pinned || torn[i] != 0) {
            return;
        }
        float lo = -kFar;
        float hi = kFar;
        for (const auto& [k, rise] : beside[i]) {
            lo = std::max(lo, points[k].z - rise);
            hi = std::min(hi, points[k].z + rise);
        }
        if (lo <= hi) {
            points[i].z = within(i, std::clamp(points[i].land, lo, hi));
        }
    };
    for (int round = 0; round < kGradeSettle; ++round) {
        for (size_t i = 0; i < n; ++i) {
            settle(i);
        }
        for (size_t i = n; i-- > 0;) {
            settle(i);
        }
    }
}

void planGrades(std::vector<GradePoint>& points, const std::vector<GradeLink>& links, float grade, float lift) {
    std::vector<uint8_t> below(points.size(), 0);
    bool water = false;
    for (size_t i = 0; i < points.size(); ++i) {
        const bool can = !points[i].pinned && points[i].under > kNoWayUnder;
        water = water || can;
        below[i] = can ? 2 : 0;
    }
    if (water) {  // where would it lie if the water were not there?
        std::vector<GradePoint> dry = points;
        for (GradePoint& p : dry) {
            p.least = p.under > kNoWayUnder ? -1.0e9f : p.least;
        }
        gradePlan(dry, links, grade, lift, std::vector<uint8_t>(points.size(), 0));
        for (size_t i = 0; i < points.size(); ++i) {
            below[i] = below[i] != 0 && dry[i].z < points[i].under + 3.0f ? 1 : 0;
        }
    }
    gradePlan(points, links, grade, lift, below);
}

// The net of railways and highways, from the world map: a point where a line goes over each side, and its way over the land between.
void Sim::planGates() {
    if (!world_ || !outerLand_ || !site_) {
        return;
    }
    constexpr double kSampleM = 50.0;       // the land is looked at this often on the way
    constexpr float kLevelM = 28.0f;        // of a tile's way this much is level: a carriage's length at either end
    constexpr float kSpare = 0.9f;          // the tile's own line gets a little more than this plan uses
    constexpr float kMeetM = 1.0f;          // where a highway crosses the railway
    const RailRules rail = RailRules::read(*defs_);
    const HighwayRules highway = HighwayRules::read(*defs_);
    const CityRules city = CityRules::read(*defs_);
    const double pitch = outerLand_->settings().tileSpanM;

    struct Sample {
        double x = 0.0, y = 0.0;
        size_t point = 0;
    };
    struct Way {
        std::vector<Sample> at;
        bool rail = false;
        bool town = false;
    };
    struct Gate {
        RouteGate gate;
        double inX = 0.0, inY = 0.0;  // the way into the tile
    };
    std::vector<GradePoint> points;
    std::vector<GradeLink> links;  // their `metres` are how far up or down one may come on them
    std::vector<RouteGate> gates;
    std::vector<Way> ways;
    std::map<std::pair<int, int>, size_t> known[2];  // by the two tiles, the smaller number first: which gate

    const auto landAt = [&](double x, double y, bool rails) {
        const OuterLandPoint p = outerLand_->at(x, y);
        GradePoint g;
        g.land = p.ground - p.rockTop * p.rock + (rails ? kRailOverBedM : 0.0f);
        if (p.hasWater() && p.waterLevel > p.ground) {
            const float over = p.waterLevel + (rails ? rail.bridgeLiftM : highway.bridgeLiftM);
            g.land = std::max(g.land, over);
            if (p.waterLevel <= outerLand_->seaLevel() + 0.01f) {
                g.least = over;  // the sea stays where it is; a river comes down with its valley
            }
        }
        return g;
    };
    // One smooth bow from (x, y, heading) to (x, y, heading), as the line itself will about go.
    const auto addWay = [&](const Gate& a, const Gate& b, bool toMiddle, bool rails, bool town) {
        const double far = std::hypot(b.gate.x - a.gate.x, b.gate.y - a.gate.y);
        const double pull = far * 0.4;
        const auto bow = [&](double t, double p0, double in0, double p1, double in1) {
            const double u = 1.0 - t;
            return u * u * u * p0 + 3.0 * u * u * t * (p0 + in0 * pull) + 3.0 * u * t * t * (p1 + in1 * pull) + t * t * t * p1;
        };
        const int parts = std::max(2, static_cast<int>(far / kSampleM));
        Way way;
        way.rail = rails;
        way.town = town;
        std::vector<GradePoint> land;
        double length = 0.0;
        for (int i = 0; i <= parts; ++i) {
            const double t = static_cast<double>(i) / parts;
            Sample s{bow(t, a.gate.x, a.inX, b.gate.x, b.inX), bow(t, a.gate.y, a.inY, b.gate.y, b.inY), 0};
            length += way.at.empty() ? 0.0 : std::hypot(s.x - way.at.back().x, s.y - way.at.back().y);
            way.at.push_back(s);
            land.push_back(landAt(s.x, s.y, rails));
        }
        // Over the small ups and downs, a brook's bed or a knoll: those are the tile's own bridges, banks and cuttings.
        for (int pass = 0; pass < 2; ++pass) {
            const std::vector<GradePoint> was = land;
            for (size_t i = 1; i + 1 < land.size(); ++i) {
                land[i].land = (was[i - 1].land + was[i].land + was[i + 1].land) / 3.0f;
            }
        }
        const float rise = kSpare * (rails ? rail.steepGrade : highway.grade) * std::max(60.0f, static_cast<float>(length) - kLevelM) / static_cast<float>(parts);
        for (int i = 0; i <= parts; ++i) {
            const size_t k = static_cast<size_t>(i);
            if (i == 0) {
                way.at[k].point = a.gate.point;
            } else if (i == parts && !toMiddle) {
                way.at[k].point = b.gate.point;
            } else {
                way.at[k].point = points.size();
                points.push_back(land[k]);
            }
            if (i > 0) {
                links.push_back(GradeLink{way.at[k - 1].point, way.at[k].point, rise});
            }
        }
        ways.push_back(std::move(way));
    };

    for (int tile = 0; tile < world_->tileCount(); ++tile) {
        const bool anyRail = world_->tile(tile).rail;
        const bool anyRoad = world_->tile(tile).road == RoadKind::Highway;
        int x = 0;
        int y = 0;
        int size = 0;
        if ((!anyRail && !anyRoad) || !tilePlace(tile, x, y, size)) {
            continue;
        }
        WorldSite here = world_->siteFor(tile);
        joinedRouteSides(*world_, tile, here);
        const bool home = tile == world_->startTile();
        const bool district = !home && cityDistrictAt(*world_, *defs_, tile).any();
        const bool town = world_->tile(tile).settlement != kNoSettlement;
        const double left = x + 0.5 * size - 0.5 * pitch;
        const double above = y + 0.5 * size - 0.5 * pitch;
        const size_t firstWay = ways.size();
        for (const bool rails : {true, false}) {
            std::vector<Gate> sides;
            for (int dir = 0; dir < 8; ++dir) {
                const size_t d = static_cast<size_t>(dir);
                const int next = world_->neighbour(tile, dir);
                if (next < 0 || (rails ? !here.railEdges[d] : here.roadEdges[d] != RoadKind::Highway)) {
                    continue;
                }
                const bool across = World::kNeighbourDy[dir] == 0;
                const float at = (rails ? here.railCross : here.roadCross)[d];
                const double share = static_cast<double>(at > 0.0f ? at : 0.5f) * pitch;
                Gate g;
                g.inX = across ? -World::kNeighbourDx[dir] : 0.0;
                g.inY = across ? 0.0 : -World::kNeighbourDy[dir];
                g.gate.rail = rails;
                g.gate.x = left + (across ? (g.inX < 0.0 ? pitch : 0.0) : share);
                g.gate.y = above + (across ? share : (g.inY < 0.0 ? pitch : 0.0));
                const auto [it, fresh] = known[rails ? 0 : 1].try_emplace({std::min(tile, next), std::max(tile, next)}, gates.size());
                if (fresh) {
                    g.gate.point = points.size();
                    points.push_back(landAt(g.gate.x, g.gate.y, rails));
                    gates.push_back(g.gate);
                }
                g.gate.point = gates[it->second].point;
                GradePoint& p = points[g.gate.point];
                if (district) {  // over the streets on its viaduct, or in them
                    p.pinned = true;
                    p.land = tileRise(tile) + (rails ? city.railHighM : 0.0f);
                }
                if (home) {  // a map made already: as its own line leaves it
                    const std::vector<RailRoute>* const lines = rails ? (railway_ ? &railway_->routes : nullptr) : (highway_ ? &highway_->lines : nullptr);
                    for (size_t k = 0; lines != nullptr && k < lines->size(); ++k) {
                        const RailRoute& r = (*lines)[k];
                        for (const size_t end : {size_t{0}, r.x.size() - 1}) {
                            if (std::hypot(r.x[end] - g.gate.x, r.y[end] - g.gate.y) < 6.0) {
                                p.pinned = true;
                                p.land = r.z[end];
                            }
                        }
                    }
                }
                sides.push_back(g);
            }
            if (district || home) {
                continue;  // no land of its own to plan
            }
            for (size_t i = 0; i < sides.size(); ++i) {
                for (size_t k = i + 1; k < sides.size(); ++k) {
                    addWay(sides[i], sides[k], false, rails, town);
                }
            }
            if (sides.size() == 1) {  // it ends here
                Gate middle;
                middle.gate.x = left + 0.5 * pitch;
                middle.gate.y = above + 0.5 * pitch;
                addWay(sides.front(), middle, true, rails, town);
            }
        }
        // Where the highway and the railway meet they lie level.
        for (size_t i = firstWay; i < ways.size(); ++i) {
            for (size_t k = firstWay; k < ways.size(); ++k) {
                if (!ways[i].rail || ways[k].rail) {
                    continue;
                }
                double least = 1.0e9;
                GradeLink meet;
                for (const Sample& a : ways[i].at) {
                    for (const Sample& b : ways[k].at) {
                        const double d = std::hypot(a.x - b.x, a.y - b.y);
                        if (d < least) {
                            least = d;
                            meet = GradeLink{a.point, b.point, kMeetM + highway.grade * static_cast<float>(d)};
                        }
                    }
                }
                links.push_back(meet);
            }
        }
    }
    planGrades(points, links, 1.0f, 0.0f);  // through the hills rather than over them
    for (RouteGate& g : gates) {
        g.z = points[g.point].z;
    }
    std::vector<RouteValley> valleys;
    for (const Way& way : ways) {
        const float over = way.rail ? kRailOverBedM : 0.0f;
        for (size_t i = 1; i < way.at.size(); ++i) {
            const Sample& a = way.at[i - 1];
            const Sample& b = way.at[i];
            RouteValley v;
            v.x0 = static_cast<float>(a.x);
            v.y0 = static_cast<float>(a.y);
            v.z0 = points[a.point].z - over;
            v.x1 = static_cast<float>(b.x);
            v.y1 = static_cast<float>(b.y);
            v.z1 = points[b.point].z - over;
            v.floor = way.town ? 180.0f : v.floor;  // room for the town
            // Through high mountains a wide valley, not a gorge.
            const float deep = 0.5f * (points[a.point].land - points[a.point].z + points[b.point].land - points[b.point].z);
            v.reach = std::clamp(1.6f * deep, way.town ? 700.0f : v.reach, 2000.0f);
            valleys.push_back(v);
        }
    }
    outerLand_->setGates(std::move(gates), std::move(valleys));
}

}  // namespace colony
