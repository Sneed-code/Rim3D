#include "ColonySim/Defs.h"
#include "ColonySim/Map.h"
#include "ColonySim/Replay.h"
#include "ColonySim/Save.h"
#include "ColonySim/Sim.h"
#include "ColonySim/World.h"
#include "ColonySim/WorldPicture.h"

#include <doctest.h>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <fstream>
#include <iterator>
#include <memory>
#include <string>
#include <vector>

using namespace colony;

// The planet generator (docs/design/world-map.md): chains, islands, wind and rain, rivers to the sea, the same river
// on both sides of a tile's edge, and the older worlds of saved games.

namespace {

std::shared_ptr<const DefDatabase> planetDefs() {
    static std::shared_ptr<const DefDatabase> db;
    if (db == nullptr) {
        auto loaded = std::make_shared<DefDatabase>();
        std::vector<std::string> errors;
        DefDatabase::loadDirectory(COLONY_DATA_DIR, *loaded, errors);
        db = loaded;
    }
    return db;
}

constexpr uint64_t kPlanetSeeds = 40;

const std::vector<World>& planetWorlds() {
    static std::vector<World> worlds;
    if (worlds.empty()) {
        for (uint64_t seed = 1; seed <= kPlanetSeeds; ++seed) {
            worlds.push_back(World::generate(*planetDefs(), seed));
        }
    }
    return worlds;
}

// Sizes of the patches of tiles `in` picks, joined across hexagon sides.
template <typename In>
std::vector<int> planetPatches(const World& w, const In& in) {
    std::vector<uint8_t> seen(static_cast<size_t>(w.tileCount()), 0);
    std::vector<int> sizes;
    for (int i = 0; i < w.tileCount(); ++i) {
        if (seen[static_cast<size_t>(i)] != 0 || !in(w.tile(i))) {
            continue;
        }
        std::vector<int> open{i};
        seen[static_cast<size_t>(i)] = 1;
        for (size_t k = 0; k < open.size(); ++k) {
            for (int side = 0; side < 6; ++side) {
                const int n = w.hexNeighbour(open[k], side);
                if (n >= 0 && seen[static_cast<size_t>(n)] == 0 && in(w.tile(n))) {
                    seen[static_cast<size_t>(n)] = 1;
                    open.push_back(n);
                }
            }
        }
        sizes.push_back(static_cast<int>(open.size()));
    }
    return sizes;
}

bool planetWet(Terrain t) { return t == Terrain::Water || t == Terrain::ShallowWater; }

}  // namespace

TEST_CASE("Planet: every river runs downhill across hexagon sides, never shrinks, and reaches the sea") {
    for (const World& w : planetWorlds()) {
        INFO("seed " << w.seed());
        int rivers = 0;
        int big = 0;
        int broken = 0;
        for (int i = 0; i < w.tileCount(); ++i) {
            if (w.tile(i).river == RiverSize::None) {
                continue;
            }
            ++rivers;
            big += w.tile(i).river >= RiverSize::LargeRiver ? 1 : 0;
            int at = i;
            int steps = 0;
            while (at >= 0 && w.tile(at).elevation >= 0 && steps < 1000) {
                ++steps;
                const WorldTile& t = w.tile(at);
                const int to = t.riverFlowsTo < 8 ? w.neighbour(at, t.riverFlowsTo) : -1;
                bool side = false;
                for (int k = 0; k < 6; ++k) {
                    side = side || w.hexNeighbour(at, k) == to;
                }
                if (to < 0 || !side || w.tile(to).elevation > t.elevation ||
                    (!w.tile(to).water && !t.water && w.tile(to).river < t.river)) {
                    at = -1;
                    break;
                }
                at = to;
            }
            broken += at < 0 || w.tile(at).elevation >= 0 ? 1 : 0;
        }
        CHECK(broken == 0);
        CHECK(rivers > 250);
        CHECK(big > 5);
    }
}

TEST_CASE("Planet: mountains stand in chains, not as scattered peaks") {
    double inChains = 0.0;
    double all = 0.0;
    for (const World& w : planetWorlds()) {
        for (const int size : planetPatches(w, [](const WorldTile& t) { return !t.water && t.hilliness >= Hilliness::Mountainous; })) {
            all += size;
            inChains += size >= 6 ? size : 0;
        }
    }
    CHECK(all > 0.0);
    CHECK(inChains / all > 0.7);
}

TEST_CASE("Planet: continents and plenty of islands, many of them tropical") {
    int tropicIslands = 0;
    for (const World& w : planetWorlds()) {
        INFO("seed " << w.seed());
        const std::vector<int> lands = planetPatches(w, [](const WorldTile& t) { return !t.water; });
        CHECK(*std::max_element(lands.begin(), lands.end()) > 500);
        CHECK(std::count_if(lands.begin(), lands.end(), [](int n) { return n <= 40; }) >= 8);
        for (const int n : planetPatches(w, [](const WorldTile& t) { return !t.water && t.temperature > 19.0f; })) {
            tropicIslands += n <= 40 ? 1 : 0;
        }
    }
    CHECK(tropicIslands > static_cast<int>(kPlanetSeeds) * 5);
}

TEST_CASE("Planet: every world has a good share of tropical land and all the climates") {
    double tropical = 0.0;
    for (const World& w : planetWorlds()) {
        INFO("seed " << w.seed());
        int wetTropics = 0;
        std::vector<int> per(w.biomeNames().size(), 0);
        for (int i = 0; i < w.tileCount(); ++i) {
            const WorldTile& t = w.tile(i);
            if (!t.water) {
                ++per[t.biome];
                wetTropics += w.biomeName(t) == "TropicalRainforest" || w.biomeName(t) == "TropicalSwamp" ? 1 : 0;
            }
        }
        const double share = static_cast<double>(wetTropics) / w.landTileCount();
        CHECK(share > 0.10);
        tropical += share;
        CHECK(std::count_if(per.begin(), per.end(), [](int n) { return n > 0; }) >= 8);
    }
    CHECK(tropical / static_cast<double>(kPlanetSeeds) > 0.20);
}

TEST_CASE("Planet: ranges cast rain shadows") {
    // In the trade wind belt the wind comes from the east: the land east of a range is wetter than the land west of it.
    double windward = 0.0;
    double lee = 0.0;
    int count = 0;
    for (const World& w : planetWorlds()) {
        for (int y = w.height() / 2 - 9; y <= w.height() / 2 + 9; ++y) {
            for (int x = 0; x < w.width(); ++x) {
                const WorldTile& peak = w.tile(w.index(x, y));
                const WorldTile& east = w.tile(w.index((x + 2) % w.width(), y));
                const WorldTile& west = w.tile(w.index((x + w.width() - 2) % w.width(), y));
                if (peak.water || east.water || west.water || peak.elevation < 1200 || east.elevation > peak.elevation / 2 ||
                    west.elevation > peak.elevation / 2) {
                    continue;
                }
                windward += east.rainfall;
                lee += west.rainfall;
                ++count;
            }
        }
    }
    CHECK(count > 50);
    CHECK(windward > lee * 1.5);
}

TEST_CASE("Planet: people settle by water more often than chance, and roads cross hexagon sides") {
    int settled = 0;
    int settledWet = 0;
    int land = 0;
    int landWet = 0;
    for (const World& w : planetWorlds()) {
        for (int i = 0; i < w.tileCount(); ++i) {
            const WorldTile& t = w.tile(i);
            if (t.water) {
                continue;
            }
            bool wet = t.river != RiverSize::None;
            for (int k = 0; k < 6; ++k) {
                const int n = w.hexNeighbour(i, k);
                wet = wet || (n >= 0 && w.tile(n).water);
            }
            ++land;
            landWet += wet ? 1 : 0;
            settled += t.settlement != kNoSettlement ? 1 : 0;
            settledWet += t.settlement != kNoSettlement && wet ? 1 : 0;
        }
        for (const WorldRoad& r : w.roads()) {
            bool side = false;
            for (int k = 0; k < 6; ++k) {
                side = side || w.hexNeighbour(r.tileA, k) == r.tileB;
            }
            CHECK(side);
        }
        CHECK(w.roads().size() > 100);
    }
    CHECK(static_cast<double>(settledWet) / settled > 1.25 * landWet / land);
}

TEST_CASE("Planet: both tiles beside an edge have the same river at the same place") {
    int checked = 0;
    for (const World& w : planetWorlds()) {
        for (int i = 0; i < w.tileCount(); ++i) {
            const WorldTile& t = w.tile(i);
            if (t.river == RiverSize::None) {
                continue;
            }
            const WorldSite a = w.siteFor(i);
            CHECK(a.riverFlowsTo == t.riverFlowsTo);
            CHECK(a.riverEdges[t.riverFlowsTo] == t.river);
            const int to = w.neighbour(i, t.riverFlowsTo);
            if (w.tile(to).water) {
                CHECK(a.waterEdges[t.riverFlowsTo]);
                continue;
            }
            const WorldSite b = w.siteFor(to);
            const size_t back = (static_cast<size_t>(t.riverFlowsTo) + 4) % 8;
            CHECK(b.riverEdges[back] == t.river);
            // A slanting side's crossing is near the corner: the other tile has the mirrored corner.
            const bool slant = t.riverFlowsTo % 2 == 1;
            CHECK(b.riverCross[back] == doctest::Approx(slant ? 1.0f - a.riverCross[t.riverFlowsTo] : a.riverCross[t.riverFlowsTo]));
            ++checked;
        }
    }
    CHECK(checked > 1000);
}

TEST_CASE("Planet: a tile's map has the world's river over the right sides, and none without one") {
    const World& w = planetWorlds()[0];
    const auto runs = [](const Map& map, CellPos c) {
        float vx = 0.0f;
        float vy = 0.0f;
        map.baseFlowAt(c, vx, vy);
        return vx * vx + vy * vy > 0.0f;
    };
    int rivers = 0;
    int dry = 0;
    int joins = 0;
    for (int i = 0; i < w.tileCount() && (rivers < 12 || dry < 4 || joins < 3); i += 1) {
        const WorldTile& t = w.tile(i);
        if (!w.canStartAt(i)) {
            continue;
        }
        const WorldSite s = w.siteFor(i);
        int sides = 0;
        for (const RiverSize r : s.riverEdges) {
            sides += r != RiverSize::None ? 1 : 0;
        }
        if (t.river == RiverSize::None ? dry >= 4 : (sides >= 3 ? joins >= 3 : rivers >= 12)) {
            continue;
        }
        MapSettings m{512, 512, s.mapSeed};
        m.worldRiver.on = true;
        m.worldRiver.out = s.riverFlowsTo == kNoDirection ? -1 : s.riverFlowsTo;
        m.worldRiver.cross = s.riverCross;
        for (size_t d = 0; d < 8; ++d) {
            m.worldRiver.size[d] = static_cast<uint8_t>(s.riverEdges[d]);
        }
        const Map map(m);
        int flowing = 0;
        int mill = 0;  // deep moving water, where a watermill can stand
        for (int y = 0; y < 512; ++y) {
            for (int x = 0; x < 512; ++x) {
                flowing += runs(map, CellPos{x, y, 0}) ? 1 : 0;
                mill += map.flowing(CellPos{x, y, 0}) ? 1 : 0;
            }
        }
        INFO("tile " << i);
        if (t.river == RiverSize::None) {
            CHECK(flowing == 0);
            ++dry;
            continue;
        }
        (sides >= 3 ? joins : rivers) += 1;
        CHECK(flowing > 400);
        CHECK((t.river >= RiverSize::LargeRiver ? mill > 1000 : mill < flowing));
        // Water at each crossing, all of it joined: a walk along the river's own cells gets from one to the others.
        std::vector<CellPos> ends;
        for (int d = 0; d < 8; ++d) {
            if (s.riverEdges[static_cast<size_t>(d)] == RiverSize::None) {
                continue;
            }
            const int at = std::clamp(static_cast<int>(s.riverCross[static_cast<size_t>(d)] * 512.0f), 0, 511);
            const CellPos c = d == 2 ? CellPos{511, at, 0} : d == 6 ? CellPos{0, at, 0} : (d == 0 || d == 1 || d == 7) ? CellPos{at, 0, 0} : CellPos{at, 511, 0};
            CHECK(planetWet(map.terrain(c)));
            CHECK(runs(map, c));
            ends.push_back(c);
        }
        std::vector<uint8_t> seen(512 * 512, 0);
        std::vector<CellPos> open{ends.front()};
        seen[static_cast<size_t>(ends.front().y * 512 + ends.front().x)] = 1;
        while (!open.empty()) {
            const CellPos c = open.back();
            open.pop_back();
            for (int dy = -1; dy <= 1; ++dy) {
                for (int dx = -1; dx <= 1; ++dx) {
                    const CellPos n{c.x + dx, c.y + dy, 0};
                    if (n.x < 0 || n.y < 0 || n.x > 511 || n.y > 511 || seen[static_cast<size_t>(n.y * 512 + n.x)] != 0 || !planetWet(map.terrain(n))) {
                        continue;
                    }
                    seen[static_cast<size_t>(n.y * 512 + n.x)] = 1;
                    open.push_back(n);
                }
            }
        }
        for (const CellPos c : ends) {
            CHECK(seen[static_cast<size_t>(c.y * 512 + c.x)] == 1);
        }
        // The middle, where a colony lands, is not under the river.
        CHECK_FALSE(map.flowing(CellPos{256, 256, 0}));
    }
    CHECK(rivers == 12);
    CHECK(joins == 3);
    CHECK(dry == 4);
}

TEST_CASE("Planet: a game saved before the planet generator loads on its old world and plays on") {
    // Written by the game as it was on 2026-12-21 (seed 42, Crashlanded, on a world), before this generator.
    std::ifstream in(std::string(COLONY_TEST_SAVES_DIR) + "/world-before-planet.save", std::ios::binary);
    const std::vector<uint8_t> bytes((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    CHECK(!bytes.empty());
    SaveLoadResult loaded = loadSim(bytes, planetDefs());
    INFO(loaded.error);
    CHECK(loaded.sim != nullptr);
    if (loaded.sim == nullptr) {
        return;
    }
    CHECK(loaded.sim->world()->generator() == World::kNoiseGenerator);
    loaded.sim->stepMany(200);
    // Saved again, it still remembers.
    SaveLoadResult again = loadSim(saveSim(*loaded.sim), planetDefs());
    CHECK(again.sim != nullptr);
    if (again.sim == nullptr) {
        return;
    }
    CHECK(again.sim->stateHash() == loaded.sim->stateHash());
    CHECK(again.sim->settings().world.generator == World::kNoiseGenerator);
}

TEST_CASE("Planet: a replay without a generator plays on the old world, a new one names its own") {
    Replay old;
    std::string error;
    CHECK(readReplay(R"({"format": "rim3d-replay", "version": 1, "settings": {"seed": 1, "mapSize": 32,
        "world": {"seed": 42}}})", old, error));
    CHECK(old.settings.world.generator == World::kNoiseGenerator);

    SimSettings s;
    s.seed = 42;
    s.mapSize = 64;
    s.world.enabled = true;
    const Sim sim(s, planetDefs());
    CHECK(sim.settings().world.generator == World::kPlanetGenerator);
    Replay read;
    CHECK(readReplay(writeReplay(recordReplay(sim)), read, error));
    CHECK(read.settings.world.generator == World::kPlanetGenerator);
}

TEST_CASE("Planet: the picture shows land where there is land and sea where there is sea") {
    const World w = World::generate(*planetDefs(), 42);
    WorldPicture picture(w, 8);
    std::vector<uint8_t> px(static_cast<size_t>(picture.width()) * static_cast<size_t>(picture.height()) * 4);
    for (int y = 0; y < picture.height(); ++y) {
        picture.liftRow(y);
    }
    for (int y = 0; y < picture.height(); ++y) {
        picture.paintRow(y, &px[static_cast<size_t>(y) * static_cast<size_t>(picture.width()) * 4]);
    }
    int wrong = 0;
    int checked = 0;
    for (int i = 0; i < w.tileCount(); ++i) {
        const WorldTile& t = w.tile(i);
        if (t.river != RiverSize::None || t.temperature < 0.0f || (t.water && t.elevation >= 0)) {
            continue;
        }
        const int x = static_cast<int>((static_cast<float>(w.tileX(i)) + ((w.tileY(i) & 1) != 0 ? 1.0f : 0.5f)) * 8.0f);
        const int y = static_cast<int>((0.5773503f + static_cast<float>(w.tileY(i)) * 0.8660254f) * 8.0f);
        const uint8_t* p = &px[(static_cast<size_t>(y) * static_cast<size_t>(picture.width()) + static_cast<size_t>(x)) * 4];
        CHECK(p[3] == 255);
        ++checked;
        const bool blue = p[0] > p[2] + 10;
        wrong += blue != t.water ? 1 : 0;
    }
    CHECK(checked > 3000);
    CHECK(wrong < checked / 50);
}
