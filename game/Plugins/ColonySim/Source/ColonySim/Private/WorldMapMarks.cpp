#include "ColonySim/WorldMapMarks.h"

#include "ColonySim/Defs.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdlib>
#include <functional>
#include <map>
#include <queue>
#include <utility>

namespace colony {

namespace {

constexpr float kMarkRow = 0.8660254f;    // rows lie sqrt(3)/2 apart
constexpr float kMarkCorner = 0.5773503f; // a hexagon's middle to its corner

WorldRailPoint markMiddle(const World& world, int tile) {
    return WorldRailPoint{static_cast<float>(world.tileX(tile)) + ((world.tileY(tile) & 1) != 0 ? 1.0f : 0.5f),
                          kMarkCorner + static_cast<float>(world.tileY(tile)) * kMarkRow};
}

WorldRailPoint markBetween(WorldRailPoint a, WorldRailPoint b, float t) {
    return WorldRailPoint{a.x + (b.x - a.x) * t, a.y + (b.y - a.y) * t};
}

// What a tile costs a town's reach: ranges are where countries end.
float markLandCost(const WorldTile& t) {
    switch (t.hilliness) {
        case Hilliness::Flat:
        case Hilliness::SmallHills: return 1.0f;
        case Hilliness::LargeHills: return 1.3f;
        case Hilliness::Mountainous: return 2.0f;
        case Hilliness::Impassable: return 3.5f;
    }
    return 1.0f;
}

float markReach(const Def* rules, PlaceKind kind) {
    static constexpr float kReach[] = {2.0f, 3.2f, 4.5f, 5.5f};  // camp, village, town, city
    const float fallback = kReach[static_cast<size_t>(kind)];
    return rules == nullptr ? fallback : static_cast<float>(rules->number((std::string("reach.") + placeKindName(kind)).c_str(), fallback));
}

void markLands(const World& world, const Def* rules, WorldMapMarks& out) {
    out.owner.assign(static_cast<size_t>(world.tileCount()), -1);
    // Every town spreads over the land at once; a tile goes to whoever is there first by the share of its own reach.
    struct Front {
        float share;
        int tile;
        int faction;
        float reach;
        bool operator>(const Front& o) const { return share != o.share ? share > o.share : tile != o.tile ? tile > o.tile : faction > o.faction; }
    };
    std::priority_queue<Front, std::vector<Front>, std::greater<Front>> open;
    for (const WorldMapPlace& p : out.places) {
        const WorldMapFaction& f = out.factions[static_cast<size_t>(p.faction)];
        if (rules != nullptr && rules->has(("factions." + f.name).c_str()) && !rules->flag(("factions." + f.name + ".land").c_str(), true)) {
            continue;
        }
        open.push(Front{0.0f, world.settlements()[static_cast<size_t>(p.settlement)].tile, p.faction, markReach(rules, p.kind)});
    }
    while (!open.empty()) {
        const Front at = open.top();
        open.pop();
        std::int16_t& owner = out.owner[static_cast<size_t>(at.tile)];
        if (owner >= 0) {
            continue;
        }
        owner = static_cast<std::int16_t>(at.faction);
        ++out.factions[static_cast<size_t>(at.faction)].tiles;
        for (int side = 0; side < 6; ++side) {
            const int to = world.hexNeighbour(at.tile, side);
            if (to < 0 || world.tile(to).water || out.owner[static_cast<size_t>(to)] >= 0 || std::abs(world.tileX(to) - world.tileX(at.tile)) > 1) {
                continue;
            }
            const float share = at.share + markLandCost(world.tile(to)) / at.reach;
            if (share <= 1.0f) {
                open.push(Front{share, to, at.faction, at.reach});
            }
        }
    }
    // Where it ends. The side towards a neighbour lies square to the line between the two middles, half way along it.
    for (int tile = 0; tile < world.tileCount(); ++tile) {
        const int owner = out.owner[static_cast<size_t>(tile)];
        if (owner < 0) {
            continue;
        }
        const WorldRailPoint c = markMiddle(world, tile);
        for (int side = 0; side < 6; ++side) {
            const int to = world.hexNeighbour(tile, side);
            if (to >= 0 && std::abs(world.tileX(to) - world.tileX(tile)) <= 1 && out.owner[static_cast<size_t>(to)] == owner) {
                continue;
            }
            if (to < 0 || std::abs(world.tileX(to) - world.tileX(tile)) > 1) {
                continue;  // the map's own edge
            }
            const WorldRailPoint n = markMiddle(world, to);
            const float dx = (n.x - c.x) * 0.46f;  // a hair inside, so two countries' lines lie side by side
            const float dy = (n.y - c.y) * 0.46f;
            const float along = kMarkCorner * 0.5f / 0.46f * 0.96f;  // half the side, by the length of dx, dy
            out.borders.push_back(WorldMapBorder{owner, WorldRailPoint{c.x + dx - dy * along, c.y + dy + dx * along},
                                                 WorldRailPoint{c.x + dx + dy * along, c.y + dy - dx * along}});
        }
    }
    // The middle of each one's largest stretch, for its name.
    std::vector<bool> seen(out.owner.size(), false);
    std::vector<int> most(out.factions.size(), 0);
    for (int first = 0; first < world.tileCount(); ++first) {
        const int owner = out.owner[static_cast<size_t>(first)];
        if (owner < 0 || seen[static_cast<size_t>(first)]) {
            continue;
        }
        std::vector<int> stretch{first};
        seen[static_cast<size_t>(first)] = true;
        WorldRailPoint sum;
        for (size_t i = 0; i < stretch.size(); ++i) {
            const WorldRailPoint c = markMiddle(world, stretch[i]);
            sum.x += c.x;
            sum.y += c.y;
            for (int side = 0; side < 6; ++side) {
                const int to = world.hexNeighbour(stretch[i], side);
                if (to >= 0 && !seen[static_cast<size_t>(to)] && out.owner[static_cast<size_t>(to)] == owner && std::abs(world.tileX(to) - world.tileX(stretch[i])) <= 1) {
                    seen[static_cast<size_t>(to)] = true;
                    stretch.push_back(to);
                }
            }
        }
        const int n = static_cast<int>(stretch.size());
        if (n > most[static_cast<size_t>(owner)]) {
            most[static_cast<size_t>(owner)] = n;
            out.factions[static_cast<size_t>(owner)].at = WorldRailPoint{sum.x / static_cast<float>(n), sum.y / static_cast<float>(n)};
        }
    }
}

void markRoads(const World& world, WorldMapMarks& out) {
    std::map<int, std::vector<size_t>> joins;  // in tile order: the same picture every time
    for (size_t i = 0; i < world.roads().size(); ++i) {
        const WorldRoad& r = world.roads()[i];
        if (std::abs(world.tileX(r.tileA) - world.tileX(r.tileB)) <= 1) {  // not across the map's seam
            joins[r.tileA].push_back(i);
            joins[r.tileB].push_back(i);
        }
    }
    constexpr int kParts = 8;
    for (const auto& [tile, edges] : joins) {
        const int here = tile;
        const WorldRailPoint c = markMiddle(world, tile);
        const auto side = [&](size_t edge) {
            const WorldRoad& r = world.roads()[edge];
            return markBetween(c, markMiddle(world, r.tileA == here ? r.tileB : r.tileA), 0.5f);
        };
        // The road that runs through: the best two of a kind, of one name if they can be, and the straightest. The rest join it.
        size_t throughA = 0;
        size_t throughB = 0;
        float best = -1.0f;
        for (size_t a = 0; a < edges.size(); ++a) {
            for (size_t b = a + 1; b < edges.size(); ++b) {
                const WorldRoad& ra = world.roads()[edges[a]];
                const WorldRoad& rb = world.roads()[edges[b]];
                const WorldRailPoint pa = side(edges[a]);
                const WorldRailPoint pb = side(edges[b]);
                const float straight = std::hypot(pa.x - pb.x, pa.y - pb.y);
                const float worth = 10.0f * static_cast<float>(std::min(ra.kind, rb.kind)) + (ra.route >= 0 && ra.route == rb.route ? 4.0f : 0.0f) + straight;
                if (worth > best) {
                    best = worth;
                    throughA = a;
                    throughB = b;
                }
            }
        }
        WorldRailPoint meet = c;
        if (best >= 0.0f) {
            const WorldRailPoint a = side(edges[throughA]);
            const WorldRailPoint b = side(edges[throughB]);
            WorldMapRoad road;
            road.kind = std::min(world.roads()[edges[throughA]].kind, world.roads()[edges[throughB]].kind);
            for (int i = 0; i <= kParts; ++i) {
                const float t = static_cast<float>(i) / static_cast<float>(kParts);
                road.line.push_back(markBetween(markBetween(a, c, t), markBetween(c, b, t), t));
            }
            meet = road.line[static_cast<size_t>(kParts / 2)];
            // The half that is the better road is drawn as what it is.
            for (const size_t end : {throughA, throughB}) {
                if (world.roads()[edges[end]].kind > road.kind) {
                    WorldMapRoad half;
                    half.kind = world.roads()[edges[end]].kind;
                    const auto middle = road.line.begin() + kParts / 2;
                    half.line = end == throughA ? std::vector<WorldRailPoint>(road.line.begin(), middle + 1) : std::vector<WorldRailPoint>(middle, road.line.end());
                    out.roads.push_back(std::move(half));
                }
            }
            out.roads.push_back(std::move(road));
        }
        for (size_t e = 0; e < edges.size(); ++e) {
            if (best >= 0.0f && (e == throughA || e == throughB)) {
                continue;
            }
            WorldMapRoad spur;
            spur.kind = world.roads()[edges[e]].kind;
            const WorldRailPoint a = side(edges[e]);
            for (int i = 0; i <= kParts / 2; ++i) {
                spur.line.push_back(markBetween(a, meet, static_cast<float>(i) / static_cast<float>(kParts / 2)));
            }
            out.roads.push_back(std::move(spur));
        }
    }
    std::stable_sort(out.roads.begin(), out.roads.end(), [](const WorldMapRoad& a, const WorldMapRoad& b) { return a.kind < b.kind; });

    // A plate for each named road, on the stretch furthest from any place.
    for (size_t route = 0; route < world.routes().size(); ++route) {
        float most = -1.0f;
        WorldRailPoint at;
        for (const WorldRoad& r : world.roads()) {
            if (r.route != static_cast<int>(route) || std::abs(world.tileX(r.tileA) - world.tileX(r.tileB)) > 1) {
                continue;
            }
            const WorldRailPoint m = markBetween(markMiddle(world, r.tileA), markMiddle(world, r.tileB), 0.5f);
            float least = 6.0f;
            for (const WorldMapPlace& p : out.places) {
                least = std::min(least, std::hypot(p.at.x - m.x, p.at.y - m.y));
            }
            for (const WorldMapSign& s : out.signs) {
                least = std::min(least, 0.5f * std::hypot(s.at.x - m.x, s.at.y - m.y));
            }
            if (least > most) {
                most = least;
                at = m;
            }
        }
        if (most >= 0.0f) {
            out.signs.push_back(WorldMapSign{world.routes()[route].name, world.routes()[route].kind, at});
        }
    }
}

}  // namespace

WorldMapMarks worldMapMarks(const World& world, const DefDatabase& defs) {
    WorldMapMarks out;
    const Def* rules = defs.find("Rules", "WorldMapRules");
    std::map<std::string, int> factionOf;
    static constexpr float kRadius[] = {0.11f, 0.15f, 0.20f, 0.27f};
    static constexpr float kNamed[] = {44.0f, 32.0f, 20.0f, 0.0f};
    for (size_t i = 0; i < world.settlements().size(); ++i) {
        const WorldSettlement& s = world.settlements()[i];
        const auto [it, fresh] = factionOf.emplace(s.faction, static_cast<int>(out.factions.size()));
        if (fresh) {
            WorldMapFaction f;
            f.name = s.faction;
            const Def* def = defs.find("Factions", s.faction);
            f.label = def != nullptr ? def->text("label") : s.faction;
            const std::string base = "factions." + s.faction + ".ink";
            if (rules != nullptr && rules->count(base.c_str()) == 3) {
                const auto part = [&](const char* n) { return static_cast<std::uint8_t>(std::clamp(static_cast<int>(rules->integer((base + n).c_str(), 128)), 0, 255)); };
                f.ink = WorldMapInk{part(".0"), part(".1"), part(".2")};
            }
            out.factions.push_back(std::move(f));
        }
        WorldMapPlace p;
        p.settlement = static_cast<int>(i);
        p.at = markMiddle(world, s.tile);
        p.kind = s.kind;
        p.faction = it->second;
        p.radius = kRadius[static_cast<size_t>(s.kind)];
        p.namedFrom = kNamed[static_cast<size_t>(s.kind)];
        out.places.push_back(p);
    }
    std::stable_sort(out.places.begin(), out.places.end(), [](const WorldMapPlace& a, const WorldMapPlace& b) { return a.kind > b.kind; });
    markLands(world, rules, out);
    markRoads(world, out);
    return out;
}

WorldMapRoadLook worldMapRoadLook(RoadKind kind) {
    switch (kind) {
        case RoadKind::Highway: return WorldMapRoadLook{{46, 24, 10}, {240, 168, 52}, 0.115f, 0.025f, true};
        case RoadKind::Asphalt: return WorldMapRoadLook{{34, 26, 20}, {236, 222, 178}, 0.070f, 0.020f, false};
        case RoadKind::Stone: return WorldMapRoadLook{{52, 38, 26}, {186, 160, 122}, 0.045f, 0.016f, false};
        case RoadKind::Dirt:
        case RoadKind::None: break;
    }
    return WorldMapRoadLook{{60, 40, 24}, {150, 112, 70}, 0.028f, 0.012f, false};
}

void WorldMapRoom::block(float x0, float y0, float x1, float y1) {
    taken_.push_back({x0, y0, x1, y1});
}

bool WorldMapRoom::isFree(const std::array<float, 4>& box) const {
    return std::none_of(taken_.begin(), taken_.end(), [&box](const std::array<float, 4>& t) { return box[0] < t[2] && box[2] > t[0] && box[1] < t[3] && box[3] > t[1]; });
}

bool WorldMapRoom::place(float x, float y, float gap, float w, float h, float& outX, float& outY) {
    const std::array<std::array<float, 2>, 6> spots{{{x - w * 0.5f, y + gap},
                                                     {x - w * 0.5f, y - gap - h},
                                                     {x + gap, y - h * 0.5f},
                                                     {x - gap - w, y - h * 0.5f},
                                                     {x + gap * 0.7f, y + gap * 0.5f},
                                                     {x + gap * 0.7f, y - gap * 0.5f - h}}};
    for (const std::array<float, 2>& s : spots) {
        const std::array<float, 4> box{s[0], s[1], s[0] + w, s[1] + h};
        if (isFree(box)) {
            taken_.push_back(box);
            outX = s[0];
            outY = s[1];
            return true;
        }
    }
    return false;
}

bool WorldMapRoom::placeAt(float x, float y, float w, float h, float& outX, float& outY) {
    const std::array<float, 4> box{x - w * 0.5f, y - h * 0.5f, x + w * 0.5f, y + h * 0.5f};
    if (!isFree(box)) {
        return false;
    }
    taken_.push_back(box);
    outX = box[0];
    outY = box[1];
    return true;
}

}  // namespace colony
