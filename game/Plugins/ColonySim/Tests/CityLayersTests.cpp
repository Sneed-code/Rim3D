// The city's raised floor (docs/design/city-layers.md): a second level of streets, and everybody finds the way up and down.

#include "ColonySim/CityDistrict.h"
#include "ColonySim/CityGround.h"
#include "ColonySim/Commands.h"
#include "ColonySim/Defs.h"
#include "ColonySim/Map.h"
#include "ColonySim/Movement.h"
#include "ColonySim/Regions.h"
#include "ColonySim/Colonist.h"
#include "ColonySim/Save.h"
#include "ColonySim/Sim.h"
#include "ColonySim/Things.h"
#include "ColonySim/World.h"

#include <doctest.h>

#include <algorithm>
#include <cmath>
#include <fstream>
#include <iterator>
#include <memory>
#include <set>
#include <string>
#include <utility>
#include <vector>

using namespace colony;

#define LAYERS_NEED(...)                                      \
    do {                                                      \
        const bool layersOk = static_cast<bool>(__VA_ARGS__); \
        CHECK(layersOk);                                      \
        if (!layersOk) {                                      \
            return;                                           \
        }                                                     \
    } while (0)

namespace {

constexpr const char* kLayersScene = "lanterns";

std::shared_ptr<const DefDatabase> layersDefs() {
    static std::shared_ptr<const DefDatabase> defs = [] {
        auto db = std::make_shared<DefDatabase>();
        std::vector<std::string> errors;
        DefDatabase::loadDirectory(COLONY_DATA_DIR, *db, errors);
        return std::shared_ptr<const DefDatabase>(db);
    }();
    return defs;
}

std::string layersText(const std::string& path) {
    std::ifstream file(std::string(COLONY_DATA_DIR) + path);
    return std::string((std::istreambuf_iterator<char>(file)), std::istreambuf_iterator<char>());
}

struct LayersPlace {
    district::Input in;
    district::Rules rules;
    district::Output out;
    std::uint64_t seed = 0;
    bool good = false;
};

LayersPlace layersBuild() {
    LayersPlace p;
    p.good = district::readScene(layersText("/city/scenes/lanterns.json"), p.in, p.rules, p.seed) && district::readDistricts(layersText("/city/districts.json"), p.rules);
    if (p.good) {
        p.out = district::build(p.in, p.rules, p.seed);
    }
    return p;
}

// The middle of a stair's lane, `along` metres from its foot; past its length it is the floor behind it.
CellPos layersStep(const district::RaisedStair& s, const CityGround& city, double along, int level) {
    const double a = s.yaw * 3.14159265358979 / 180.0;
    const double k = along - district::kRaisedStairLong * 0.5;
    return CellPos{static_cast<int>(std::floor(s.x + static_cast<double>(city.originX) - k * std::sin(a))), static_cast<int>(std::floor(s.y + static_cast<double>(city.originY) + k * std::cos(a))), level};
}

}  // namespace

TEST_CASE("the raised floor lies between the towers, with a railing or a wall wherever it ends") {
    const LayersPlace p = layersBuild();
    LAYERS_NEED(p.good);
    CHECK(p.out.raised.size() > 1000);
    CHECK(p.out.stairs.size() == p.in.raised.stairs.size());
    std::set<std::pair<int, int>> squares;
    for (const district::Vec2& m : p.out.raised) {
        CHECK(squares.insert({static_cast<int>(std::floor(m.x / district::kRaisedTile)), static_cast<int>(std::floor(m.y / district::kRaisedTile))}).second);
    }
    // No square in a building that goes on above it, and none left out of a rule: open sides have a railing.
    int inside = 0;
    int bare = 0;
    std::vector<const district::Instance*> rails;
    for (const auto& [name, list] : p.out.pieces) {
        for (const district::Instance& i : list) {
            if (name.rfind("NC_DeckEdge", 0) == 0 && name != "NC_DeckEdge_Corner") {
                rails.push_back(&i);
            }
        }
    }
    const auto housed = [&](double x, double y) {
        return std::any_of(p.out.blocks.begin(), p.out.blocks.end(), [&](const district::Block& b) {
            const bool turned = std::fabs(std::sin(b.yaw * 3.14159265358979 / 180.0)) > 0.5;  // they all stand square to the axes
            return b.high > district::kRaisedZ + 0.1 && std::fabs(x - b.x) < (turned ? b.d : b.w) * 0.5 && std::fabs(y - b.y) < (turned ? b.w : b.d) * 0.5;
        });
    };
    for (const district::Vec2& m : p.out.raised) {
        inside += housed(m.x, m.y) ? 1 : 0;
        for (const auto& side : {std::pair<int, int>{0, -1}, {1, 0}, {0, 1}, {-1, 0}}) {
            const int kx = static_cast<int>(std::floor(m.x / district::kRaisedTile)) + side.first;
            const int ky = static_cast<int>(std::floor(m.y / district::kRaisedTile)) + side.second;
            const double ex = m.x + side.first * 3.5;
            const double ey = m.y + side.second * 3.5;
            if (squares.count({kx, ky}) != 0 || housed(ex + side.first, ey + side.second)) {
                continue;
            }
            const bool railed = std::any_of(rails.begin(), rails.end(), [&](const district::Instance* r) { return std::hypot(static_cast<double>(r->x) - ex, static_cast<double>(r->y) - ey) < 2.0; });
            const bool stair = std::any_of(p.out.stairs.begin(), p.out.stairs.end(), [&](const district::RaisedStair& s) { return std::hypot(s.x - ex, s.y - ey) < 9.0; });
            if (!railed && !stair) {
                ++bare;
                MESSAGE("no railing at " << ex << ", " << ey);
            }
        }
    }
    CHECK(inside == 0);
    CHECK(bare == 0);
    // Nothing tall of the street comes up through it.
    int through = 0;
    for (const auto& [name, list] : p.out.pieces) {
        if (name.rfind("NC_StreetLamp", 0) != 0 && name.rfind("SM_", 0) != 0) {
            continue;
        }
        for (const district::Instance& i : list) {
            through += i.z < 7.0f && squares.count({static_cast<int>(std::floor(static_cast<double>(i.x) / district::kRaisedTile)), static_cast<int>(std::floor(static_cast<double>(i.y) / district::kRaisedTile))}) != 0 ? 1 : 0;
        }
    }
    CHECK(through == 0);
}

TEST_CASE("one can walk to every place of the raised floor, and every stair is one even climb") {
    MapSettings settings;
    settings.width = settings.height = CityRules::read(*layersDefs()).mapSize;
    settings.flat = true;
    Map map(settings);
    CityGround city;
    std::string error;
    const bool stamped = stampCity(*layersDefs(), map, city, error, kLayersScene);
    CAPTURE(error);
    LAYERS_NEED(stamped);
    const LayersPlace p = layersBuild();
    int floor = 0;
    int reached = 0;
    for (int y = 0; y < map.height(); ++y) {
        for (int x = 0; x < map.width(); ++x) {
            const CellPos c{x, y, Map::kRaisedLevel};
            if (map.isRaised(c)) {
                ++floor;
                reached += map.walkable(c) && map.regions().canReach(city.arrival, c) ? 1 : 0;
                CHECK(map.heightAt(static_cast<float>(x) + 0.5f, static_cast<float>(y) + 0.5f, Map::kRaisedLevel) == doctest::Approx(map.groundHeight(0, 0) + 9.0f));
            }
        }
    }
    MESSAGE(reached << " of " << floor << " cells of the raised floor can be reached");
    CHECK(floor > 36000);
    CHECK(reached > floor * 85 / 100);  // the rest stands full of things
    int ways = 0;
    for (const district::RaisedStair& s : p.out.stairs) {
        const CellPos top = layersStep(s, city, district::kRaisedStairLong - 0.5, 0);
        const CellPos behind = layersStep(s, city, district::kRaisedStairLong + 0.5, Map::kRaisedLevel);
        ways += map.levelLinkBetween(top, behind) != nullptr ? 1 : 0;
        // Along the middle, 10 cm at a time, over the seam.
        const double a = s.yaw * 3.14159265358979 / 180.0;
        int level = 0;
        float last = map.groundHeight(0, 0);
        for (double along = 0.05; along < district::kRaisedStairLong + 2.0; along += 0.1) {
            const double k = along - district::kRaisedStairLong * 0.5;
            const float x = static_cast<float>(s.x + static_cast<double>(city.originX) - k * std::sin(a));
            const float y = static_cast<float>(s.y + static_cast<double>(city.originY) + k * std::cos(a));
            level = map.levelStanding(x, y, level);
            const float z = map.heightAt(x, y, level);
            CHECK(std::fabs(z - last) < 0.2f);  // no body pops
            last = z;
        }
        CHECK(level == Map::kRaisedLevel);
        CHECK(last == doctest::Approx(map.groundHeight(0, 0) + 9.0f));
    }
    CHECK(ways >= static_cast<int>(p.out.stairs.size()) / 2);  // the stairs; a moving one has its middle rail there
    // People are up there too.
    CHECK(std::count_if(city.places.begin(), city.places.end(), [](const CrowdPlace& q) { return q.cell.level == Map::kRaisedLevel; }) > 100);
}

TEST_CASE("somebody sent to the raised floor walks up the stair without a jump, and a save up there goes on alike") {
    SimSettings s;
    s.seed = 42;
    s.mapSize = 64;
    s.scenario = "Crashlanded";
    s.world.enabled = true;
    s.world.generator = World::kHomeGenerator;
    Sim colony(s, layersDefs());
    LAYERS_NEED(colony.world() != nullptr);
    const CityRules rules = CityRules::read(*layersDefs());
    const int home = cityTile(*colony.world(), *layersDefs());
    int tile = -1;
    for (const CityRules::District& d : rules.districts) {
        if (d.scene == kLayersScene) {
            tile = colony.world()->index(colony.world()->tileX(home) + d.east, colony.world()->tileY(home) + d.south);
        }
    }
    LAYERS_NEED(tile >= 0);
    LAYERS_NEED(cityDistrictAt(*colony.world(), *layersDefs(), tile).any());  // land, no town, and nobody else's
    for (const auto& [action, text] : std::vector<std::pair<GodModeAction, std::string>>{{GodModeAction::SafeOn, ""}, {GodModeAction::PeaceOn, ""}, {GodModeAction::Travel, std::to_string(tile)}}) {
        GodModeCommand c;
        c.action = action;
        c.recipe = text;
        colony.submit(c);
        colony.step();
    }
    Sim* const map = colony.otherMap(tile);
    LAYERS_NEED(map != nullptr);
    LAYERS_NEED(map->city() != nullptr);
    colony.stepMany(16);
    Entity hero = kNoEntity;
    for (const auto [e, colonist, pos] : map->things().registry().view<const Colonist, const Position>().each()) {
        (void)pos;
        hero = colonist.protagonist ? e : hero;
    }
    LAYERS_NEED(hero != kNoEntity);
    const LayersPlace p = layersBuild();
    const district::RaisedStair* stair = nullptr;
    for (const district::RaisedStair& q : p.out.stairs) {
        if (map->map().levelLinkBetween(layersStep(q, *map->city(), district::kRaisedStairLong - 0.5, 0), layersStep(q, *map->city(), district::kRaisedStairLong + 0.5, Map::kRaisedLevel)) != nullptr) {
            stair = &q;
            break;
        }
    }
    LAYERS_NEED(stair != nullptr);
    Position& pos = map->things().registry().get<Position>(hero);
    const CellPos foot = layersStep(*stair, *map->city(), -1.5, 0);
    pos.x = static_cast<float>(foot.x) + 0.5f;
    pos.y = static_cast<float>(foot.y) + 0.5f;
    pos.level = 0;
    const CellPos goal = layersStep(*stair, *map->city(), district::kRaisedStairLong + 4.5, Map::kRaisedLevel);
    LAYERS_NEED(map->map().walkable(goal));

    // Steered by hand: straight on, from the street to the floor.
    colony.submit(ControlPawnCommand{hero});
    colony.step();
    const double a = stair->yaw * 3.14159265358979 / 180.0;
    float z = map->map().heightAt(pos.x, pos.y, pos.level);
    float worst = 0.0f;
    for (int i = 0; i < 900 && !(pos.level == Map::kRaisedLevel && std::hypot(pos.x - static_cast<float>(goal.x), pos.y - static_cast<float>(goal.y)) < 2.0f); ++i) {
        map->submit(DirectMoveCommand{hero, pos.x - 0.06f * static_cast<float>(std::sin(a)), pos.y + 0.06f * static_cast<float>(std::cos(a))});
        colony.step();
        const float now = map->map().heightAt(pos.x, pos.y, pos.level);
        worst = std::max(worst, std::fabs(now - z));
        z = now;
    }
    CHECK(pos.level == Map::kRaisedLevel);
    CHECK(worst < 0.25f);

    const SaveLoadResult loaded = loadSim(saveSim(colony), layersDefs());
    CAPTURE(loaded.error);
    LAYERS_NEED(loaded.sim != nullptr);
    LAYERS_NEED(loaded.sim->otherMap(tile) != nullptr);
    CHECK(loaded.sim->otherMap(tile)->stateHash() == map->stateHash());
    CHECK(loaded.sim->otherMap(tile)->map().isRaised(goal));
}

TEST_CASE("the towers of the Lanterns show from the district next door, where they stand") {
    district::Output there;
    district::Instance house{};
    house.x = 1000.0f - 109.0f;
    there.pieces["DX_House4x6"].push_back(house);  // far from any tower or not, it must not stand inside one
    const district::LinkAsk::Next next{7, 1000.0, 0.0};
    LAYERS_NEED(district::addSkyline(layersText("/city/skylines/lanterns.json"), next, {}, there));
    std::size_t towers = 0;
    std::size_t names = 0;
    for (const auto& [mesh, list] : there.pieces) {
        towers += mesh.rfind("CC_FarTower", 0) == 0 ? list.size() : 0;
        names += mesh.rfind("NC_SignGiant", 0) == 0 ? list.size() : 0;
        for (const district::Instance& i : list) {
            CHECK(std::fabs(i.x - 1000.0f) <= 501.0f);
            CHECK(std::fabs(i.y) <= 501.0f);
        }
    }
    CHECK(towers > 30);
    CHECK(names > 60);
    CHECK_FALSE(district::addSkyline("{}", next, {}, there));
}
