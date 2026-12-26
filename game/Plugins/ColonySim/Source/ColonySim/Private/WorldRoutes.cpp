#include "WorldRoutes.h"

#include "ColonySim/CityGround.h"
#include "ColonySim/Defs.h"
#include "ColonySim/Random.h"
#include "ColonySim/World.h"
#include "Planet.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <functional>
#include <initializer_list>
#include <limits>
#include <map>
#include <queue>
#include <set>
#include <string>
#include <utility>
#include <vector>

namespace colony {

namespace {

constexpr int kRouteFar = std::numeric_limits<int>::max();

// The hexagon's side (0..5, going round) a World direction (0..7) leaves by; -1 for the two that aren't sides on this row.
int routeSideOf(int odd, int dir) {
    for (int side = 0; side < 6; ++side) {
        if (planetHexDir(odd, side) == dir) {
            return side;
        }
    }
    return -1;
}

// How far round the hexagon two sides lie apart: 1 a hairpin, 3 straight on.
int routeTurn(int a, int b) {
    const int d = std::abs(a - b) % 6;
    return std::min(d, 6 - d);
}

}  // namespace

struct WorldRouter {
    World& w;
    const DefDatabase& defs;
    const Def& cfg;

    WorldTile& tile(int i) { return w.tiles_[static_cast<size_t>(i)]; }
    int num(const char* path, int fallback) const { return static_cast<int>(cfg.integer(path, fallback)); }

    // ---- Roads: every town that can be walked to has one -----------------------------------------------------------

    void addRoad(int a, int b, RoadKind kind, std::map<std::pair<int, int>, size_t>& known, int route = -1) {
        const std::pair<int, int> key{std::min(a, b), std::max(a, b)};
        const auto it = known.find(key);
        if (it == known.end()) {
            known[key] = w.roads_.size();
            w.roads_.push_back(WorldRoad{key.first, key.second, kind, route});
        } else if (w.roads_[it->second].kind < kind) {
            w.roads_[it->second].kind = kind;
            w.roads_[it->second].route = route;
        }
        for (const int t : {a, b}) {
            tile(t).road = std::max(tile(t).road, kind);
        }
    }

    // The cheapest way over land from any tile of `from` to the first tile `wanted` accepts; empty if none. `cost` below 0: closed.
    std::vector<int> cheapest(const std::vector<int>& from, const std::function<bool(int)>& wanted, const std::function<int(int, int)>& cost) {
        std::vector<int> dist(static_cast<size_t>(w.tileCount()), kRouteFar);
        std::vector<int> parent(static_cast<size_t>(w.tileCount()), -1);
        using Node = std::pair<int, int>;
        std::priority_queue<Node, std::vector<Node>, std::greater<Node>> open;
        for (const int t : from) {
            dist[static_cast<size_t>(t)] = 0;
            open.push({0, t});
        }
        while (!open.empty()) {
            const auto [d, at] = open.top();
            open.pop();
            if (d > dist[static_cast<size_t>(at)]) {
                continue;
            }
            if (wanted(at)) {
                std::vector<int> path;
                for (int i = at; i >= 0; i = parent[static_cast<size_t>(i)]) {
                    path.push_back(i);
                }
                std::reverse(path.begin(), path.end());
                return path;
            }
            for (int side = 0; side < 6; ++side) {
                const int to = w.hexNeighbour(at, side);
                const int step = to < 0 ? -1 : cost(at, to);
                if (step >= 0 && d + step < dist[static_cast<size_t>(to)]) {
                    dist[static_cast<size_t>(to)] = d + step;
                    parent[static_cast<size_t>(to)] = at;
                    open.push({d + step, to});
                }
            }
        }
        return {};
    }

    void joinTowns() {
        std::map<std::pair<int, int>, size_t> known;
        for (size_t i = 0; i < w.roads_.size(); ++i) {
            known[{std::min(w.roads_[i].tileA, w.roads_[i].tileB), std::max(w.roads_[i].tileA, w.roads_[i].tileB)}] = i;
        }
        // Which towns already hang together.
        std::vector<int> net(static_cast<size_t>(w.tileCount()));
        for (size_t i = 0; i < net.size(); ++i) {
            net[i] = static_cast<int>(i);
        }
        const auto find = [&](int i) {
            while (net[static_cast<size_t>(i)] != i) {
                net[static_cast<size_t>(i)] = net[static_cast<size_t>(net[static_cast<size_t>(i)])];
                i = net[static_cast<size_t>(i)];
            }
            return i;
        };
        for (const WorldRoad& r : w.roads_) {
            net[static_cast<size_t>(find(r.tileA))] = find(r.tileB);
        }
        std::set<int> hanging;  // towns in the air: no road goes to them, and past the foot of their rock only where there is no other way (docs/design/sky-towns.md)
        for (const WorldSettlement& s : w.settlements_) {
            if (const Def* f = defs.find("Factions", s.faction); f != nullptr && (f->flag("homes.air") || (w.generator() == World::kHomeGenerator && tile(s.tile).road == RoadKind::None))) hanging.insert(s.tile);
        }
        const auto cost = [&](int, int to) { return to == w.homeTile() || w.isReserved(to) ? -1 : hanging.count(to) != 0 ? 4000 : tile(to).road != RoadKind::None ? 4 : worldRoadStepCost(tile(to)); };
        std::set<int> alone;  // nets nothing on this land can be joined to: islands
        for (;;) {
            int root = -1;
            for (const WorldSettlement& s : w.settlements_) {
                if (alone.count(find(s.tile)) == 0 && hanging.count(s.tile) == 0) {
                    root = find(s.tile);
                    break;
                }
            }
            if (root < 0) {
                return;
            }
            std::vector<int> from;
            for (int i = 0; i < w.tileCount(); ++i) {
                if (find(i) == root && !tile(i).water) {
                    from.push_back(i);
                }
            }
            const std::vector<int> path =
                cheapest(from, [&](int i) { return tile(i).settlement != kNoSettlement && hanging.count(i) == 0 && find(i) != root; }, cost);
            if (path.empty()) {
                alone.insert(root);
                continue;
            }
            for (size_t i = 0; i + 1 < path.size(); ++i) {
                addRoad(path[i], path[i + 1], RoadKind::Dirt, known);
                net[static_cast<size_t>(find(path[i]))] = find(path[i + 1]);
            }
        }
    }

    // ---- The home world's roads, by name (WorldGen "HomeAtlas", docs/design/home-atlas.md) ---------------------------------

    int atlasTile(const std::string& place) const {  // a town's name, or "column,row"
        for (const WorldSettlement& s : w.settlements_) {
            if (s.name == place) {
                return s.tile;
            }
        }
        const size_t comma = place.find(',');
        return comma == std::string::npos ? -1 : w.index(std::atoi(place.c_str()), std::atoi(place.c_str() + comma + 1));
    }

    static RoadKind roadKindOf(const std::string& name, RoadKind fallback) {
        for (const RoadKind k : {RoadKind::Dirt, RoadKind::Stone, RoadKind::Asphalt, RoadKind::Highway}) {
            if (name == roadKindName(k)) {
                return k;
            }
        }
        return fallback;
    }

    void atlasRoads(const Def& atlas) {
        std::map<std::pair<int, int>, size_t> known;
        std::set<int> shut;  // no road comes here: towns in the air, and those who hide
        for (size_t i = 0; i < atlas.count("places"); ++i) {
            const std::string base = "places." + std::to_string(i) + ".";
            const Def* f = defs.find("Factions", atlas.text((base + "faction").c_str()));
            if (f != nullptr && (f->flag("homes.air") || f->has("hideouts") || atlas.flag((base + "hidden").c_str()))) {
                shut.insert(atlasTile(atlas.text((base + "name").c_str())));
            }
        }
        const auto closed = [&](int to) { return to == w.homeTile() || w.isReserved(to) || shut.count(to) != 0; };
        const auto edge = [&](int a, int b) {
            const auto it = known.find({std::min(a, b), std::max(a, b)});
            return it == known.end() ? RoadKind::None : w.roads_[it->second].kind;
        };
        // The named ones, the best first as the def lists them. A road goes along one that is there already for half the price.
        for (size_t i = 0; i < atlas.count("routes"); ++i) {
            const std::string base = "routes." + std::to_string(i) + ".";
            WorldRoute route;
            route.name = atlas.text((base + "name").c_str());
            route.kind = roadKindOf(atlas.text((base + "kind").c_str()), RoadKind::Asphalt);
            const int index = static_cast<int>(w.routes_.size());
            const std::string through = base + "through";
            for (size_t k = 0; k + 1 < atlas.count(through.c_str()); ++k) {
                const int from = atlasTile(atlas.textAt(through.c_str(), k));
                const int goal = atlasTile(atlas.textAt(through.c_str(), k + 1));
                if (from < 0 || goal < 0) {
                    continue;
                }
                const std::vector<int> path = cheapest({from}, [&](int t) { return t == goal; }, [&](int at, int to) {
                    const int step = worldRoadStepCost(tile(to));
                    if (step < 0 || closed(to)) {
                        return -1;
                    }
                    const int past = tile(to).settlement != kNoSettlement && to != goal ? 40 : 0;  // round a town it isn't for
                    return edge(at, to) != RoadKind::None ? step / 2 + past : step + past;
                });
                for (size_t p = 0; p + 1 < path.size(); ++p) {
                    addRoad(path[p], path[p + 1], route.kind, known, index);
                }
            }
            w.routes_.push_back(std::move(route));
        }
        // Everybody else by the shortest way to a road or a neighbour, the biggest places first, on a road that suits their size.
        for (const PlaceKind size : {PlaceKind::City, PlaceKind::Town, PlaceKind::Village, PlaceKind::Camp}) {
            const RoadKind kind = roadKindOf(atlas.text((std::string("joinBy.") + placeKindName(size)).c_str()), RoadKind::Dirt);
            for (const WorldSettlement& s : w.settlements_) {
                if (s.kind != size || shut.count(s.tile) != 0 || tile(s.tile).road != RoadKind::None) {
                    continue;
                }
                const std::vector<int> path = cheapest({s.tile}, [&](int t) {
                    return t != s.tile && (tile(t).road != RoadKind::None || (tile(t).settlement != kNoSettlement && shut.count(t) == 0));
                }, [&](int, int to) { return closed(to) ? -1 : worldRoadStepCost(tile(to)); });
                for (size_t p = 0; p + 1 < path.size(); ++p) {
                    addRoad(path[p], path[p + 1], kind, known);
                }
            }
        }
    }

    // The railway with the stops the def names, in its order; the first is the city.
    void atlasRailway(const Def& atlas) {
        for (size_t i = 0; i < atlas.count("rail.sides"); ++i) {
            const std::string base = "rail.sides." + std::to_string(i) + ".";
            const int a = atlasTile(atlas.text((base + "from").c_str()));
            const int b = atlasTile(atlas.text((base + "to").c_str()));
            w.railSides_.push_back({a, b, static_cast<float>(atlas.number((base + "at").c_str(), 0.5))});
        }
        const size_t stops = atlas.count("rail.stops");
        const int city = stops > 1 ? atlasTile(atlas.textAt("rail.stops", 0)) : -1;
        if (city < 0) {
            return;
        }
        cityward_.assign(static_cast<size_t>(w.tileCount()), -1);
        w.railStops_.push_back(WorldRailStop{city, true, false});
        tile(city).rail = true;
        const std::string port = atlas.text("rail.port");
        for (size_t i = 1; i < stops; ++i) {
            const std::string name = atlas.textAt("rail.stops", i);
            const int town = atlasTile(name);
            const Way way = town >= 0 && !tile(town).rail ? railTo(town) : Way{};
            if (!way.tiles.empty()) {
                lay(way.tiles, name == port);
            }
        }
        lines();
    }

    // The highway: the road from the city to each town on the railway is asphalt all the way.
    void highways() {
        std::map<std::pair<int, int>, size_t> known;
        for (size_t i = 0; i < w.roads_.size(); ++i) {
            known[{std::min(w.roads_[i].tileA, w.roads_[i].tileB), std::max(w.roads_[i].tileA, w.roads_[i].tileB)}] = i;
        }
        for (const WorldRailStop& stop : w.railStops_) {
            if (stop.city) {
                continue;
            }
            const std::vector<int> path = cheapest({w.railStops_.front().tile}, [&](int i) { return i == stop.tile; }, [&](int at, int to) {
                const auto it = known.find({std::min(at, to), std::max(at, to)});
                return it == known.end() ? -1 : (w.roads_[it->second].kind == RoadKind::Asphalt ? 6 : 10);
            });
            for (size_t i = 0; i + 1 < path.size(); ++i) {
                addRoad(path[i], path[i + 1], RoadKind::Asphalt, known);
            }
        }
    }

    // ---- The railway -------------------------------------------------------------------------------------------------

    int railStepCost(int i, int goal) {
        const WorldTile& t = tile(i);
        if (t.water || t.hilliness == Hilliness::Impassable || i == w.homeTile() || w.isReserved(i)) {  // the home world's start is wild land
            return -1;
        }
        int cost = 10;
        switch (t.hilliness) {
            case Hilliness::SmallHills: cost = 14; break;
            case Hilliness::LargeHills: cost = 30; break;
            case Hilliness::Mountainous: cost = 90; break;
            default: break;
        }
        switch (t.river) {
            case RiverSize::River: cost += 4; break;
            case RiverSize::LargeRiver: cost += 15; break;
            case RiverSize::HugeRiver: cost += 40; break;
            default: break;
        }
        if (t.settlement != kNoSettlement && i != goal) {
            cost += num("railway.pastTown", 60);  // round a town it doesn't stop at
        }
        return cost;
    }

    bool seaside(int i) {
        for (int side = 0; side < 6; ++side) {
            const int n = w.hexNeighbour(i, side);
            if (n >= 0 && tile(n).water && tile(n).elevation < 0) {
                return true;
            }
        }
        return false;
    }

    // The sides of a tile the railway already uses.
    std::vector<int> railSides(int i) {
        std::vector<int> sides;
        for (const WorldRail& r : w.rails_) {
            if (r.tileA == i || r.tileB == i) {
                sides.push_back(routeSideOf(w.tileY(i) & 1, w.directionTo(i, r.tileA == i ? r.tileB : r.tileA)));
            }
        }
        return sides;
    }

    struct Way {
        int cost = kRouteFar;
        std::vector<int> tiles;  // from a tile of the railway to the town
    };

    // The cheapest way for the railway from what is laid already to a town. No hairpins: a line never leaves a tile by the
    // side next to the one it came in by, and a branch leaves an older line the way a train can take.
    Way railTo(int town) {
        const int n = w.tileCount();
        // One state a tile and the side it was come in by (6: a start).
        std::vector<int> dist(static_cast<size_t>(n) * 7, kRouteFar);
        std::vector<int> parent(static_cast<size_t>(n) * 7, -1);
        using Node = std::pair<int, int>;
        std::priority_queue<Node, std::vector<Node>, std::greater<Node>> open;
        for (int i = 0; i < n; ++i) {
            if (tile(i).rail) {
                dist[static_cast<size_t>(i * 7 + 6)] = 0;
                open.push({0, i * 7 + 6});
            }
        }
        while (!open.empty()) {
            const auto [d, state] = open.top();
            open.pop();
            if (d > dist[static_cast<size_t>(state)]) {
                continue;
            }
            const int at = state / 7;
            const int in = state % 7;
            if (at == town) {
                Way way;
                way.cost = d;
                for (int s = state; s >= 0; s = parent[static_cast<size_t>(s)]) {
                    way.tiles.push_back(s / 7);
                }
                std::reverse(way.tiles.begin(), way.tiles.end());
                return way;
            }
            const std::vector<int> used = in == 6 ? railSides(at) : std::vector<int>();
            for (int side = 0; side < 6; ++side) {
                const int to = w.hexNeighbour(at, side);
                if (to < 0 || tile(to).rail) {
                    continue;
                }
                if (in != 6 && routeTurn(in, side) < 2) {
                    continue;
                }
                if (in == 6 && at != w.railStops_.front().tile) {
                    // Off an older line: away from the city's side of it, so that trains from the city can turn off here.
                    const int back = cityward_[static_cast<size_t>(at)];
                    if (back >= 0 && routeTurn(back, side) < 2) {
                        continue;
                    }
                }
                if (in == 6 && std::find(used.begin(), used.end(), side) != used.end()) {
                    continue;
                }
                const int step = railStepCost(to, town);
                if (step < 0) {
                    continue;
                }
                const int turn = in != 6 && routeTurn(in, side) == 2 ? 2 : 0;
                const int total = d + step + turn;
                // The far tile was come into by the side facing this one.
                const int back = routeSideOf(w.tileY(to) & 1, w.directionTo(to, at));
                const int next = to * 7 + back;
                if (total < dist[static_cast<size_t>(next)]) {
                    dist[static_cast<size_t>(next)] = total;
                    parent[static_cast<size_t>(next)] = state;
                    open.push({total, next});
                }
            }
        }
        return Way{};
    }

    std::vector<int> cityward_;  // of a tile on the railway: the side towards the city; -1 the city itself

    void lay(const std::vector<int>& tiles, bool port) {
        for (size_t i = 0; i + 1 < tiles.size(); ++i) {
            w.rails_.push_back(WorldRail{std::min(tiles[i], tiles[i + 1]), std::max(tiles[i], tiles[i + 1])});
            tile(tiles[i + 1]).rail = true;
            cityward_[static_cast<size_t>(tiles[i + 1])] =
                routeSideOf(w.tileY(tiles[i + 1]) & 1, w.directionTo(tiles[i + 1], tiles[i]));
        }
        w.railStops_.push_back(WorldRailStop{tiles.back(), false, port});
    }

    void railway() {
        const int wanted = num("railway.towns", 0);
        const int city = wanted > 0 ? cityTile(w, defs) : -1;
        if (city < 0) {
            return;
        }
        // Towns a railway would go to: people who build machines and aren't everybody's enemy. Not the races' own towns
        // (`homes`): whether they are friends is rolled anew each game, and the line was there before them.
        std::vector<int> towns;
        for (const WorldSettlement& s : w.settlements_) {
            const Def* f = defs.find("Factions", s.faction);
            if (s.tile != city && f != nullptr && !f->flag("permanentEnemy") && f->text("techLevel", "Industrial") != "Neolithic" &&
                f->count("visitorKinds") > 0 && !f->has("homes")) {
                towns.push_back(s.tile);
            }
        }
        cityward_.assign(static_cast<size_t>(w.tileCount()), -1);
        w.railStops_.push_back(WorldRailStop{city, true, false});
        tile(city).rail = true;
        const int reach = num("railway.reach", 260);
        const auto nearest = [&](bool port) {
            Way best;
            for (const int t : towns) {
                if (tile(t).rail || (port && !seaside(t))) {
                    continue;
                }
                const Way way = railTo(t);
                if (way.cost < best.cost) {
                    best = way;
                }
            }
            return best;
        };
        // The port first: the railway is there to carry its goods to the city.
        if (const Way port = nearest(true); !port.tiles.empty()) {
            lay(port.tiles, true);
        }
        while (static_cast<int>(w.railStops_.size()) <= wanted) {
            const Way next = nearest(false);
            if (next.tiles.empty() || (next.cost > reach && w.railStops_.size() > 2)) {  // two towns at least, however far
                break;
            }
            lay(next.tiles, false);
        }
        if (w.railStops_.size() < 2) {  // nowhere to go
            w.railStops_.clear();
            tile(city).rail = false;
            return;
        }
        lines();
    }

    // Each last town is the end of a line; the towns on the way are stops of it.
    void lines() {
        const auto cityStep = [&](int i) { return w.hexNeighbour(i, cityward_[static_cast<size_t>(i)]); };
        std::set<int> passed;
        for (const WorldRailStop& s : w.railStops_) {
            for (int i = s.tile; cityward_[static_cast<size_t>(i)] >= 0;) {
                i = cityStep(i);
                passed.insert(i);
            }
        }
        for (const WorldRailStop& s : w.railStops_) {
            if (s.city || passed.count(s.tile) != 0) {
                continue;
            }
            std::vector<int> line{s.tile};
            while (cityward_[static_cast<size_t>(line.back())] >= 0) {
                line.push_back(cityStep(line.back()));
            }
            std::reverse(line.begin(), line.end());
            w.railLines_.push_back(std::move(line));
        }
    }
};

void layWorldRoutes(World& world, const DefDatabase& defs, const Def& cfg) {
    if (world.empty() || world.settlements().empty()) {
        return;
    }
    WorldRouter router{world, defs, cfg, {}};
    if (const Def* atlas = world.generator() == World::kHomeGenerator ? defs.find("WorldGen", "HomeAtlas") : nullptr; atlas != nullptr) {
        router.atlasRoads(*atlas);
        router.joinTowns();
        router.atlasRailway(*atlas);
        return;
    }
    router.joinTowns();
    router.railway();
    router.highways();
}

int World::portTile() const {
    for (const WorldRailStop& s : railStops_) {
        if (s.port) {
            return s.tile;
        }
    }
    return -1;
}

int World::directionTo(int a, int b) const {
    for (int dir = 0; dir < 8; ++dir) {
        if (neighbour(a, dir) == b) {
            return dir;
        }
    }
    return -1;
}

namespace {

// Both tiles beside a side work out the same number for it.
float routeChance(uint64_t seed, int a, int b, uint64_t salt) {
    const uint64_t lo = static_cast<uint64_t>(std::min(a, b));
    const uint64_t hi = static_cast<uint64_t>(std::max(a, b));
    return static_cast<float>(splitMix64(seed ^ salt ^ splitMix64(lo * 0x9E3779B1ULL + hi)) >> 40) * (1.0f / 16777216.0f);
}

// Two tiles side by side and a railway over the side between them: which end of the side leaves `tile` the wider bend to where
// its lines go next. Over 0 the south end (they go north), under 0 the north end.
int railBend(const World& world, int tile, int other) {
    const int east = World::kNeighbourDx[world.directionTo(tile, other)];
    int bend = 0;
    for (const WorldRail& rail : world.rails()) {
        if (rail.tileA != tile && rail.tileB != tile) {
            continue;
        }
        const int dir = world.directionTo(tile, rail.tileA == tile ? rail.tileB : rail.tileA);
        const int far = World::kNeighbourDx[dir] == east ? 2 : 1;
        bend -= World::kNeighbourDy[dir] * far;
    }
    return bend;
}

}  // namespace

void worldRouteSides(const World& world, int index, WorldSite& site) {
    // A place along a side is measured from its west or north end; over a slanting side the two maps mirror it, as the rivers do.
    const auto put = [](int dir, float at) { return dir % 2 != 0 && World::kNeighbourDx[dir] > 0 ? 1.0f - at : at; };
    const auto river = [&](int dir) {  // as `at`, below 0 for none
        const size_t d = static_cast<size_t>(dir);
        return site.riverEdges[d] == RiverSize::None ? -1.0f : put(dir, site.riverCross[d]);
    };
    const auto clear = [](float at, std::initializer_list<float> taken, float gap) {
        for (const float t : taken) {
            if (t >= 0.0f && std::fabs(at - t) < gap) {
                return false;
            }
        }
        return true;
    };
    std::array<float, 8> roadAt{};
    for (int dir = 0; dir < 8; ++dir) {
        const size_t d = static_cast<size_t>(dir);
        roadAt[d] = -1.0f;
        if (site.roadEdges[d] == RoadKind::None) {
            continue;
        }
        const float r = routeChance(world.seed(), index, world.neighbour(index, dir), 0x726F6164ULL);
        float at = dir % 2 == 0 ? 0.35f + 0.30f * r : 0.28f + 0.06f * r;
        for (int k = 0; k < 6 && !clear(at, {river(dir)}, 0.12f); ++k) {
            at = river(dir) < 0.5f && at + 0.05f < 0.66f ? at + 0.05f : at - 0.09f;
        }
        roadAt[d] = at;
        site.roadCross[d] = put(dir, at);
    }
    if (!world.tile(index).rail) {
        return;
    }
    for (const WorldRail& rail : world.rails()) {
        if (rail.tileA != index && rail.tileB != index) {
            continue;
        }
        const int other = rail.tileA == index ? rail.tileB : rail.tileA;
        const int dir = world.directionTo(index, other);
        const size_t d = static_cast<size_t>(dir);
        site.railEdges[d] = true;
        // Straight sides: well to one side of the middle, so that a town has room beside the line.
        static constexpr float kStraight[5] = {0.20f, 0.80f, 0.14f, 0.86f, 0.70f};
        static constexpr float kSlant[4] = {0.44f, 0.16f, 0.50f, 0.22f};
        const int count = dir % 2 == 0 ? 5 : 4;
        const int bend = dir % 2 == 0 ? railBend(world, index, other) + railBend(world, other, index) : 0;
        const int first = dir % 2 == 0 && (bend > 0 || (bend == 0 && routeChance(world.seed(), index, other, 0x7261696CULL) >= 0.5f)) ? 1 : 0;
        float at = dir % 2 == 0 ? kStraight[first] : kSlant[0];
        for (int k = 0; k < count; ++k) {
            const float c = dir % 2 == 0 ? kStraight[(k ^ first) % 5] : kSlant[k];
            if (clear(c, {river(dir), roadAt[d]}, 0.11f)) {
                at = c;
                break;
            }
        }
        const float byHand = world.railSideAt(index, other);
        site.railCross[d] = put(dir, byHand >= 0.0f ? byHand : at);
    }
    for (const std::vector<int>& line : world.railLines()) {
        for (size_t i = 0; i < line.size(); ++i) {
            if (line[i] != index) {
                continue;
            }
            const std::array<int8_t, 2> way{static_cast<int8_t>(i > 0 ? world.directionTo(index, line[i - 1]) : -1),
                                            static_cast<int8_t>(i + 1 < line.size() ? world.directionTo(index, line[i + 1]) : -1)};
            if (std::find(site.railWays.begin(), site.railWays.end(), way) == site.railWays.end()) {
                site.railWays.push_back(way);
            }
        }
    }
    for (const WorldRailStop& s : world.railStops()) {
        site.railStop = site.railStop || s.tile == index;
    }
}

void joinedRouteSides(const World& world, int index, WorldSite& site) {
    site.joined = true;
    const int odd = world.tileY(index) & 1;
    for (int side = 0; side < 6; ++side) {
        const int dir = planetHexDir(odd, side);
        const size_t d = static_cast<size_t>(dir);
        const int other = world.neighbour(index, dir);
        if (World::kNeighbourDy[dir] == 0 || other < 0) {
            continue;  // side by side the whole way: already the same place for both
        }
        // The half of this side the other tile lies along, and the same spot of it for both.
        const bool right = World::kNeighbourDx[dir] == odd;
        const float rail = routeChance(world.seed(), index, other, 0x7261696CULL) < 0.5f ? 0.3f : 0.7f;
        site.railCross[d] = 0.5f * rail + (right ? 0.5f : 0.0f);
        site.roadCross[d] = 0.5f * (1.0f - rail) + (right ? 0.5f : 0.0f);
    }
}

}  // namespace colony
