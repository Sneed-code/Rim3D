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
#include <map>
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
    CHECK(names > 50);  // which signs hang where is drawn anew with every change of the fronts
    CHECK_FALSE(district::addSkyline("{}", next, {}, there));
}

TEST_CASE("what lies about on the raised floor has its reason beside it, and nothing stands on an open hatch") {
    const LayersPlace p = layersBuild();
    LAYERS_NEED(p.good);
    const auto off = [&](const district::Instance& i, const std::vector<std::string>& causes) {  // to the nearest of them on the same floor
        double best = 1.0e9;
        for (const auto& [name, list] : p.out.pieces) {
            if (std::any_of(causes.begin(), causes.end(), [&](const std::string& c) { return name.rfind(c, 0) == 0; })) {
                for (const district::Instance& q : list) {
                    if (std::fabs(q.z - i.z) < 0.7f) {
                        best = std::min(best, static_cast<double>(std::hypot(q.x - i.x, q.y - i.y)));
                    }
                }
            }
        }
        return best;
    };
    const auto all = [&](const char* name, const std::vector<std::string>& causes, double reach) {
        CAPTURE(name);
        const auto found = p.out.pieces.find(name);
        LAYERS_NEED(found != p.out.pieces.end());
        double worst = 0.0;
        for (const district::Instance& i : found->second) {
            worst = std::max(worst, off(i, causes));
        }
        CHECK(worst < reach);
    };
    all("NC_DeckMend_C", {"NC_StreetStall", "NC_DeckKiosk", "NC_DeckMarket"}, 4.1);
    all("NC_DeckMend_A", {"NC_DeckSlab_Tree", "NC_DeckGrove"}, 3.8);
    all("NC_DeckStack", {"NC_StreetStall", "NC_DeckMarket"}, 4.0);
    all("NC_DeckTrough", {"HG_Hedge"}, 0.05);  // every trough is planted
    LAYERS_NEED(p.out.pieces.count("NC_DeckSlab_Hatch") == 1);
    const std::vector<district::Instance>& hatches = p.out.pieces.at("NC_DeckSlab_Hatch");
    CHECK(hatches.size() > 5);
    int on = 0;
    for (const auto& [name, list] : p.out.pieces) {
        for (const district::Instance& i : list) {
            if (name != "NC_DeckSlab_Hatch" && std::fabs(i.z - district::kRaisedZ) < 0.3) {
                on += std::any_of(hatches.begin(), hatches.end(), [&](const district::Instance& h) { return std::hypot(h.x - i.x, h.y - i.y) < 1.1f; }) ? 1 : 0;
            }
        }
    }
    CHECK(on == 0);
    for (const district::Person& q : p.out.people) {
        on += q.z > 8.0f && std::any_of(hatches.begin(), hatches.end(), [&](const district::Instance& h) { return std::hypot(h.x - q.x, h.y - q.y) < 1.0f; }) ? 1 : 0;
    }
    CHECK(on == 0);
}

TEST_CASE("mats, boards and pots stand before a shop's front, on its outer side") {
    const LayersPlace p = layersBuild();
    LAYERS_NEED(p.good);
    int fronts = 0;
    for (const char* name : {"NC_DeckMat_A", "NC_DeckSign_A", "NC_DeckPots_A", "NC_DeckTable_A"}) {
        CAPTURE(name);
        const auto found = p.out.pieces.find(name);
        LAYERS_NEED(found != p.out.pieces.end());
        int lost = 0;
        for (const district::Instance& i : found->second) {
            bool good = false;
            for (const auto& [wall, list] : p.out.pieces) {
                if (wall.rfind("NC_GlassLobby_Shop", 0) != 0) {
                    continue;
                }
                for (const district::Instance& w : list) {
                    const double yaw = static_cast<double>(w.yaw) * 3.14159265358979 / 180.0;
                    const double dx = static_cast<double>(i.x - w.x);
                    const double dy = static_cast<double>(i.y - w.y);
                    const double out = dx * std::sin(yaw) - dy * std::cos(yaw);
                    const double aside = dx * std::cos(yaw) + dy * std::sin(yaw);
                    good = good || (std::fabs(i.z - w.z) < 0.7f && out > 0.5 && out < 3.0 && std::fabs(aside) < 3.0);
                }
            }
            lost += good ? 0 : 1;
            ++fronts;
        }
        CHECK(lost == 0);
    }
    CHECK(fronts > 60);
    // and no two shops of a kind side by side up there
    std::set<std::string> kinds;
    int pairs = 0;
    for (const auto& [wall, list] : p.out.pieces) {
        if (wall.rfind("NC_GlassLobby_Shop", 0) != 0) {
            continue;
        }
        kinds.insert(wall.substr(0, wall.find('@')));
        for (const district::Instance& a : list) {
            for (const district::Instance& b : list) {
                pairs += &a < &b && std::fabs(a.z - b.z) < 0.1f && std::fabs(a.yaw - b.yaw) < 0.5f && std::hypot(a.x - b.x, a.y - b.y) < 6.5f ? 1 : 0;
            }
        }
    }
    CHECK(kinds.size() == 5);
    CHECK(pairs == 0);
}

TEST_CASE("what looks alike on every house is drawn as one, and nothing is lost by it") {
    LayersPlace p = layersBuild();
    LAYERS_NEED(p.good);
    LAYERS_NEED(district::readPieceBook(layersText("/city/district_pieces.json"), p.in.sizes));
    const district::Output joined = district::build(p.in, p.rules, p.seed);
    std::map<std::string, std::set<std::string>> finishes;
    for (const auto& [name, list] : joined.pieces) {
        finishes[name.substr(0, name.find('@'))].insert(name);
    }
    int seen = 0;
    for (const auto& [name, info] : p.in.sizes) {
        const auto found = finishes.find(name);
        if (found == finishes.end() || (info.wears && info.fitted < 0)) {
            continue;
        }
        CAPTURE(name);
        CHECK(found->second.size() == 1);
        ++seen;
    }
    CHECK(seen > 40);
    CHECK(finishes.at("NC_WallBase_Den").size() > 1);  // these still wear what the house is made of
    // the same fronts as before the joining, only sorted otherwise
    std::size_t before = 0;
    std::size_t after = 0;
    for (const auto& [name, list] : p.out.pieces) {
        before += name.rfind("NC_Corp", 0) == 0 ? list.size() : 0;
    }
    for (const auto& [name, list] : joined.pieces) {
        after += name.rfind("NC_Corp", 0) == 0 ? list.size() : 0;
    }
    CHECK(before == after);
}

TEST_CASE("a pavement ends in a curve that drops where another street comes in, and lies in no road") {
    const LayersPlace p = layersBuild();
    LAYERS_NEED(p.good);
    constexpr double kTurn = 3.14159265358979 / 180.0;
    const auto inRoad = [&](double x, double y, bool second) {  // how deep in the nearest road, or in the one after that
        double deep = -1.0e9;
        double next = -1.0e9;
        for (const district::Street& s : p.in.streets) {
            double own = -1.0e9;
            for (std::size_t i = 1; i < s.points.size(); ++i) {
                const double dx = s.points[i].x - s.points[i - 1].x;
                const double dy = s.points[i].y - s.points[i - 1].y;
                const double t = std::clamp(((x - s.points[i - 1].x) * dx + (y - s.points[i - 1].y) * dy) / std::max(1.0e-6, dx * dx + dy * dy), 0.0, 1.0);
                own = std::max(own, s.width * 0.5 - std::hypot(x - s.points[i - 1].x - dx * t, y - s.points[i - 1].y - dy * t));
            }
            next = std::max(next, std::min(own, deep));
            deep = std::max(deep, own);
        }
        return second ? next : deep;
    };
    int ends = 0;
    int atStreet = 0;
    double worst = -1.0e9;
    for (const char* name : {"DX_Pavement", "DX_PavementEnd_A", "DX_PavementEnd_B"}) {
        LAYERS_NEED(p.out.pieces.count(name) == 1);
        for (const district::Instance& i : p.out.pieces.at(name)) {
            const double c = std::cos(i.yaw * kTurn);
            const double s = std::sin(i.yaw * kTurn);
            const auto deep = [&](double lx, double ly, bool second) { return inRoad(i.x + lx * c - ly * s, i.y + lx * s + ly * c, second); };
            for (const double way : {-0.5, 0.5}) {
                worst = std::max(worst, deep(way * i.sx, 1.2, false));
            }
            if (std::string(name) != "DX_Pavement") {
                ++ends;
                atStreet += deep(name[15] == 'A' ? 0.5 * i.sx : -0.5 * i.sx, 1.2, true) > -p.rules.pavement - 0.3 ? 1 : 0;
            }
        }
    }
    CHECK(ends > 400);
    CHECK(atStreet > ends * 8 / 10);  // beside the other pavement; the rest are where a street simply ends
    CHECK(worst < 0.06);
}

TEST_CASE("cars and scooters come in many colours, and no old grey scooter is left") {
    const LayersPlace p = layersBuild();
    LAYERS_NEED(p.good);
    CHECK(p.out.pieces.count("SR_Scooter") == 0);
    for (const char* kind : {"NC_Car_", "NC_Scooter_"}) {
        CAPTURE(kind);
        std::set<int> paints;
        std::set<std::string> kinds;
        for (const auto& [name, list] : p.out.pieces) {
            if (name.rfind(kind, 0) == 0) {
                kinds.insert(name);
                for (const district::Instance& i : list) {
                    paints.insert(static_cast<int>(i.style));
                }
            }
        }
        CHECK(kinds.size() >= 4);
        CHECK(paints.size() >= 8);
    }
}
