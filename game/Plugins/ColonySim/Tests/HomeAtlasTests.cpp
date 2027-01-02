// The home world set by hand (docs/design/home-atlas.md): every place, road and railway stop where the atlas puts it, and highways
// one can drive from side to side of a tile.
#include "ColonySim/CityGround.h"
#include "ColonySim/Defs.h"
#include "ColonySim/Highway.h"
#include "ColonySim/Map.h"
#include "ColonySim/OtherMaps.h"
#include "ColonySim/Railway.h"
#include "ColonySim/Roads.h"
#include "ColonySim/Sim.h"
#include "ColonySim/World.h"
#include "ColonySim/WorldMapMarks.h"

#include <doctest.h>

#include <algorithm>
#include <cmath>
#include <map>
#include <memory>
#include <queue>
#include <set>
#include <string>
#include <vector>

using namespace colony;

namespace {

std::shared_ptr<const DefDatabase> atlasDefs() {
    static std::shared_ptr<const DefDatabase> db;
    if (db == nullptr) {
        auto loaded = std::make_shared<DefDatabase>();
        std::vector<std::string> errors;
        DefDatabase::loadDirectory(COLONY_DATA_DIR, *loaded, errors);
        db = loaded;
    }
    return db;
}

const World& atlasWorld() {
    static const World w = World::generate(*atlasDefs(), 5, 0, 0, World::kHomeGenerator);
    return w;
}

int atlasPlace(const std::string& name) {
    for (const WorldSettlement& s : atlasWorld().settlements()) {
        if (s.name == name) {
            return s.tile;
        }
    }
    return -1;
}

}  // namespace

TEST_CASE("home atlas: every place stands where it was put, and nothing on the tiles kept free") {
    const World& w = atlasWorld();
    const Def* atlas = atlasDefs()->find("WorldGen", "HomeAtlas");
    CHECK(atlas != nullptr);
    if (!(atlas != nullptr)) {
        return;
    }
    CHECK(w.settlements().size() == atlas->count("places"));  // one dropped stands in the sea, or on another
    std::set<std::string> names;
    std::map<std::string, int> kinds;
    for (const WorldSettlement& s : w.settlements()) {
        CAPTURE(s.name);
        CHECK(names.insert(s.name).second);
        CHECK(atlasDefs()->find("Factions", s.faction) != nullptr);
        CHECK_FALSE(w.tile(s.tile).water);
        CHECK(w.nearSettlement(s.tile) < 0);  // never side by side
        ++kinds[placeKindName(s.kind)];
    }
    CHECK(kinds.at("City") >= 5);
    CHECK(kinds.at("Town") >= 20);
    CHECK(kinds.at("Village") >= 20);
    CHECK(kinds.at("Camp") >= 12);
    CHECK(w.cityTile() == atlasPlace("Thalassa"));
    CHECK(w.portTile() == atlasPlace("Saltreach"));
    const int kept = w.reservedTile("lizard village");
    CHECK(kept >= 0);
    if (!(kept >= 0)) {
        return;
    }
    CHECK(w.isReserved(kept));
    CHECK(w.reservedTile("nothing") == -1);
    for (const int tile : {w.homeTile(), kept}) {
        CHECK(w.tile(tile).settlement == kNoSettlement);
        CHECK(w.tile(tile).road == RoadKind::None);
        CHECK_FALSE(w.tile(tile).rail);
    }
    CHECK(w.canStartAt(w.homeTile()));
    // The first home world, for the games that were saved on it, is another one.
    const World before = World::generate(*atlasDefs(), 5, 0, 0, World::kFirstHomeGenerator);
    CHECK(before.homeTile() == before.index(77, 29));
    CHECK(w.homeTile() == w.index(78, 28));
    CHECK(before.hash() != w.hash());
    CHECK(before.routes().empty());
}

TEST_CASE("home atlas: the highways run unbroken between the towns they are named for, one of them past the start") {
    const World& w = atlasWorld();
    const Def* atlas = atlasDefs()->find("WorldGen", "HomeAtlas");
    std::map<int, std::vector<int>> by;
    for (const WorldRoad& r : w.roads()) {
        CHECK_FALSE(w.tile(r.tileA).water);
        if (r.kind == RoadKind::Highway) {
            by[r.tileA].push_back(r.tileB);
            by[r.tileB].push_back(r.tileA);
        }
    }
    std::set<int> seen{w.cityTile()};
    std::queue<int> open;
    open.push(w.cityTile());
    while (!open.empty()) {
        const int at = open.front();
        open.pop();
        for (const int n : by[at]) {
            if (seen.insert(n).second) {
                open.push(n);
            }
        }
    }
    int highways = 0;
    for (size_t i = 0; i < atlas->count("routes"); ++i) {
        const std::string base = "routes." + std::to_string(i) + ".";
        highways += atlas->text((base + "kind").c_str()) == "Highway" ? 1 : 0;
        const std::string through = base + "through";
        for (size_t k = 0; k < atlas->count(through.c_str()); ++k) {
            const std::string place = atlas->textAt(through.c_str(), k);
            CAPTURE(place);
            const int tile = place.find(',') == std::string::npos ? atlasPlace(place) : -2;
            CHECK(tile != -1);
            if (tile >= 0) {
                CHECK(w.tile(tile).road != RoadKind::None);
                if (atlas->text((base + "kind").c_str()) == "Highway") {
                    CHECK(seen.count(tile) == 1);  // all one net, from the city
                }
            }
        }
    }
    CHECK(highways >= 3);
    int beside = 0;
    for (int side = 0; side < 6; ++side) {
        beside += seen.count(w.hexNeighbour(w.homeTile(), side)) != 0 ? 1 : 0;
    }
    CHECK(beside >= 1);
    CHECK(w.railStops().size() == atlas->count("rail.stops"));
    // The side set by hand is the same place for both tiles beside it.
    CHECK(atlas->count("rail.sides") >= 1);
    const int west = w.neighbour(w.cityTile(), 5);
    const int centre = west >= 0 ? w.neighbour(west, 2) : -1;
    CHECK(w.railSideAt(west, centre) == doctest::Approx(0.68f));
    CHECK(w.siteFor(west).railCross[2] == doctest::Approx(0.68f));
    CHECK(w.siteFor(centre).railCross[6] == doctest::Approx(0.68f));
}

TEST_CASE("home atlas: the world map's lands, lines and names") {
    const World& w = atlasWorld();
    const WorldMapMarks m = worldMapMarks(w, *atlasDefs());
    CHECK(m.places.size() == w.settlements().size());
    CHECK(m.places.front().kind == PlaceKind::City);
    CHECK(m.signs.size() == w.routes().size());
    CHECK(m.owner.size() == static_cast<size_t>(w.tileCount()));
    if (!(m.owner.size() == static_cast<size_t>(w.tileCount()))) {
        return;
    }
    int owned = 0;
    for (int i = 0; i < w.tileCount(); ++i) {
        const int owner = m.owner[static_cast<size_t>(i)];
        owned += owner >= 0 ? 1 : 0;
        CHECK_FALSE((owner >= 0 && w.tile(i).water));
    }
    CHECK(owned * 5 > w.landTileCount());
    CHECK(owned < w.landTileCount());
    CHECK(m.factions[static_cast<size_t>(m.owner[static_cast<size_t>(w.cityTile())])].name == "Concord");
    CHECK(m.roads.back().kind == RoadKind::Highway);  // the big ones on top
    for (const WorldMapRoad& r : m.roads) {
        CHECK(r.line.size() >= 2);
    }
    WorldMapRoom room;
    float x = 0.0f;
    float y = 0.0f;
    CHECK(room.place(100, 100, 5, 40, 10, x, y));
    CHECK(y > 100);
    CHECK(room.place(100, 100, 5, 40, 10, x, y));
    CHECK(y < 100);
    CHECK_FALSE(room.placeAt(100, 110, 10, 4, x, y));
}

TEST_CASE("home atlas: a highway crosses a tile from side to side, level, wide and open all the way") {
    SimSettings s;
    s.seed = 42;
    s.mapSize = 128;
    s.scenario = "Crashlanded";
    s.world.enabled = true;
    s.world.generator = World::kHomeGenerator;
    s.checkpointEvery = 0;
    Sim sim(s, atlasDefs());
    CHECK(sim.world() != nullptr);
    if (!(sim.world() != nullptr)) {
        return;
    }
    const World& w = *sim.world();
    int country = -1;  // the highway beside the start
    for (int side = 0; side < 6; ++side) {
        const int n = w.hexNeighbour(w.homeTile(), side);
        country = w.tile(n).road == RoadKind::Highway && w.tile(n).settlement == kNoSettlement ? n : country;
    }
    CHECK(country >= 0);
    if (!(country >= 0)) {
        return;
    }
    const HighwayRules rules = HighwayRules::read(*atlasDefs());
    for (const int tile : {country, atlasPlace("Mossgate")}) {
        CAPTURE(tile);
        GodModeCommand go;
        go.action = GodModeAction::Travel;
        go.recipe = std::to_string(tile);
        sim.submit(go);
        sim.step();
        Sim* there = sim.otherMap(tile);
        CHECK(there != nullptr);
        if (!(there != nullptr)) {
            return;
        }
        there->step();
        const HighwayLayout* road = there->highway();
        CHECK(road != nullptr);
        if (!(road != nullptr)) {
            return;
        }
        const Map& map = there->map();
        const RailRoute& line = road->lines.front();
        CHECK(line.from >= 0);
        CHECK(line.to >= 0);
        int shut = 0;
        int bare = 0;
        int looked = 0;
        for (float at = 4.0f; at < line.length() - 4.0f; at += 2.0f) {
            for (const float side : {-5.5f, -2.0f, 2.0f, 5.5f}) {
                const RailPose p = line.at(at, side);
                const CellPos c{static_cast<int>(p.x), static_cast<int>(p.y), 0};
                if (!map.inBounds(c)) {
                    continue;
                }
                ++looked;
                shut += map.walkable(c) ? 0 : 1;
                bare += there->roads().zoneAt(c) == RoadZone::Carriageway || map.onRailway(c) ? 0 : 1;
                CAPTURE(at);
                CAPTURE(side);
                CHECK(std::fabs((map.hasDeck(c) ? map.deckHeight(c) : map.groundHeight(c)) - p.z) < 0.6f);
            }
        }
        CHECK(looked > 300);
        CHECK(shut == 0);
        CHECK(bare * 50 <= looked);
        for (size_t i = 1; i < line.z.size(); ++i) {
            CHECK(std::fabs(line.z[i] - line.z[i - 1]) <= rules.grade * kRailStepM * 1.8f);
        }
        for (const RoadSegment& seg : there->roads().segments()) {
            CHECK((seg.from < 0 || seg.complete()));
        }
        CHECK((road->town.x >= 0) == (w.tile(tile).settlement != kNoSettlement));
    }
}
