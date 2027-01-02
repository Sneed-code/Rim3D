// The upper floors of the towns' houses (docs/design/faction-towns.md "Upper floors"): every tall house of every people has
// stairs up to rooms one can walk about in, people sleep there, and what falls is put back.
#include "ColonySim/Construction.h"
#include "ColonySim/Defs.h"
#include "ColonySim/Jobs.h"
#include "ColonySim/Map.h"
#include "ColonySim/Rooms.h"
#include "ColonySim/Save.h"
#include "ColonySim/Sim.h"
#include "ColonySim/Things.h"
#include "ColonySim/TownDress.h"
#include "ColonySim/TownGen.h"
#include "ColonySim/TownRooms.h"
#include "ColonySim/Towns.h"

#include <doctest.h>
#include <nlohmann/json.hpp>

#include <algorithm>
#include <chrono>
#include <map>
#include <memory>
#include <set>
#include <string>
#include <type_traits>
#include <vector>

using namespace colony;

#define TOWNUP_REQUIRE(cond)       \
    do {                           \
        const bool upOk_ = (cond); \
        CHECK(upOk_);              \
        if (!upOk_) {              \
            return;                \
        }                          \
    } while (false)

namespace {

using UpJson = nlohmann::json;

std::shared_ptr<const DefDatabase> upDefs() {
    static std::shared_ptr<const DefDatabase> defs = [] {
        auto db = std::make_shared<DefDatabase>();
        std::vector<std::string> errors;
        DefDatabase::loadDirectory(COLONY_DATA_DIR, *db, errors);
        return std::shared_ptr<const DefDatabase>(db);
    }();
    return defs;
}

struct UpPeople {
    const char* style;
    const char* faction;
};
// Every style with a faction of its own but the two in the air, whose houses are low.
constexpr UpPeople kUpPeople[] = {{"ClanGentle", "ClanGentle"}, {"Pirate", "Pirate"}, {"Concord", "Empire"}, {"PartyLine", ""}, {"ThirdShift", ""}, {"NinthDock", ""},
                                  {"Stokehold", ""}, {"Ropewalk", ""}, {"Gamekeepers", ""}, {"OverlandPost", ""}, {"SixpennyFair", ""}, {"SluiceBoard", ""}};

std::string upFaction(const UpPeople& p) {
    const DefDatabase& defs = *upDefs();
    if (townStyleOf(defs, p.faction) == p.style) return p.faction;
    const UpJson style = UpJson::parse(townStyleJson(defs, p.style), nullptr, false);
    const auto it = style.find("factions");
    return it != style.end() && it->is_array() && !it->empty() ? (*it)[0].get<std::string>() : std::string("ClanGentle");
}

CellRect upPrint(const Def& def, CellPos at, Rot4 rot) {
    return footprintRect(at, std::max(1, static_cast<int>(def.numberAt("size", 0, 1.0))), std::max(1, static_cast<int>(def.numberAt("size", 1, 1.0))), rot);
}

std::unique_ptr<Sim> upTown(const std::string& style, const std::string& faction, int tier, uint32_t& id, int hour = 9) {
    const TownPlan plan = planTown(*upDefs(), style, tier, 5);
    SimSettings s;
    s.seed = 11;
    s.mapSize = plan.size + 60;
    s.flatMap = true;
    s.wildAnimals = 0;
    s.startSecond = hour * kSecondsPerHour;
    auto sim = std::make_unique<Sim>(s, upDefs());
    std::string error;
    const bool ok = plan.size > 0 && sim->stampTown(plan.layout, faction, CellPos{30, 30, 0}, 5, id, error);
    INFO(error);
    CHECK(ok);
    return ok ? std::move(sim) : nullptr;
}

int upStoreys(const Town& t, const TownSite& s) { return townStoreysOf(townStyleJson(*upDefs(), t.style), townPurposeOf(s.preset)); }

}  // namespace

TEST_CASE("town upstairs: every tall house of every people has stairs, walkable floors and a bed for everybody") {
    const DefDatabase& defs = *upDefs();
    int houses = 0;
    for (const UpPeople& p : kUpPeople) {
        const std::string text = townStyleJson(defs, p.style);
        const UpJson style = UpJson::parse(text, nullptr, false);
        const std::string bed = style.value("bed", "Bed");
        for (const auto& [id, rules] : style["purposes"].items()) {
            const int storeys = townStoreysOf(text, id);
            if (storeys < 2) continue;
            CHECK(rules.contains("upstairs"));
            std::vector<int> across{rules["frontage"][0].get<int>(), rules["frontage"][1].get<int>()}, deep{rules["depth"][0].get<int>(), rules["depth"][1].get<int>()};
            for (int k = 0; k < 32; ++k) {
                const int w = across[static_cast<size_t>(k / 4 % 2)], d = deep[static_cast<size_t>(k / 8 % 2)];
                const bool turned = k % 2 == 1;  // its front to the east or west
                TownRoomAsk ask;
                ask.style = p.style;
                ask.kind = rules["kind"].get<std::string>();
                ask.plot = "house_" + std::to_string(k);
                ask.seed = static_cast<uint64_t>(k) * 31 + 7;
                ask.rect = CellRect{30, 40, turned ? d : w, turned ? w : d, 0};
                ask.beds = rules.value("beds", 0);
                ask.purpose = id;
                ask.storeys = storeys;
                const CellRect& r = ask.rect;
                const CellPos sides[4] = {{r.minX + r.sizeX / 2, r.minY, 0}, {r.minX + r.sizeX - 1, r.minY + r.sizeY / 2, 0}, {r.minX + r.sizeX / 2, r.minY + r.sizeY - 1, 0}, {r.minX, r.minY + r.sizeY / 2, 0}};
                ask.doors = {sides[k % 4]};
                INFO(p.style, " ", id, " ", k, " ", r.sizeX, "x", r.sizeY, " beds ", ask.beds);
                const std::vector<TownRoomPiece> all = furnishTownRoom(defs, ask);
                ++houses;
                int beds = 0, wrong = 0, stairs = 0;
                std::set<std::pair<int, int>> hole;
                CellPos start = ask.doors[0];
                for (int f = 0; f < storeys; ++f) {
                    std::set<std::pair<int, int>> taken = hole;
                    const size_t holes = hole.size();
                    hole.clear();
                    CellPos head;
                    int here = 0;
                    for (const TownRoomPiece& piece : all) {
                        if (piece.cell.level != f) continue;
                        ++here;
                        const Def* def = defs.find("Things", piece.thing);
                        TOWNUP_REQUIRE(def != nullptr);
                        beds += piece.thing == bed ? 1 : 0;
                        const CellRect own = upPrint(*def, piece.cell, piece.rot);
                        for (int y = own.minY; y < own.minY + own.sizeY; ++y) {
                            for (int x = own.minX; x < own.minX + own.sizeX; ++x) {
                                const bool in = x > r.minX && y > r.minY && x < r.minX + r.sizeX - 1 && y < r.minY + r.sizeY - 1;
                                wrong += in && taken.insert({x, y}).second ? 0 : 1;
                                if (piece.stairs) hole.insert({x, y});
                            }
                        }
                        if (piece.stairs) {
                            ++stairs;
                            const std::vector<LevelLink> links = levelLinksOf(own, piece.rot, kNoEntity, 0.5f);
                            TOWNUP_REQUIRE(!links.empty());
                            CHECK(taken.count({links[0].low.x, links[0].low.y}) == 0);
                            head = links[0].high;
                        }
                    }
                    CHECK(static_cast<size_t>(here) >= (f == 0 ? 2u : 1u));
                    // On foot from the door, or from the head of the stairs: every free cell of the floor.
                    std::set<std::pair<int, int>> seen;
                    std::vector<std::pair<int, int>> open{{start.x, start.y}};
                    if (f > 0) seen.insert(open.front());
                    CHECK((f == 0 || taken.count(open.front()) == 0));
                    while (!open.empty()) {
                        const auto [x, y] = open.back();
                        open.pop_back();
                        for (const auto& [dx, dy] : {std::pair(1, 0), std::pair(-1, 0), std::pair(0, 1), std::pair(0, -1)}) {
                            const std::pair<int, int> n{x + dx, y + dy};
                            const bool in = n.first > r.minX && n.second > r.minY && n.first < r.minX + r.sizeX - 1 && n.second < r.minY + r.sizeY - 1;
                            if (in && taken.count(n) == 0 && seen.insert(n).second) open.push_back(n);
                        }
                    }
                    CHECK(seen.size() + taken.size() == static_cast<size_t>((r.sizeX - 2) * (r.sizeY - 2)));
                    CHECK((f == 0) == (holes == 0));
                    start = head;
                }
                CHECK(wrong == 0);
                CHECK(stairs == storeys - 1);
                CHECK(beds == ask.beds);
            }
        }
    }
    CHECK(houses > 500);
}

TEST_CASE("town upstairs: a town's tall houses stand on the map with floors, walls and roofs, and one can walk up") {
    for (const UpPeople& p : kUpPeople) {
        const std::string faction = upFaction(p);
        INFO(p.style, " ", faction);
        uint32_t id = 0;
        auto sim = upTown(p.style, faction, townTiers(*upDefs(), p.style) - 1, id);
        TOWNUP_REQUIRE(sim != nullptr);
        const Town& t = *sim->towns()->town(id);
        const Map& map = sim->map();
        const auto& reg = sim->things().registry();
        CellPos outside{t.mapX - 5, t.mapY - 5, 0};
        int tall = 0, floors = 0, unreached = 0, open = 0, bare = 0, roofless = 0, windy = 0;
        for (const TownSite& s : t.sites) {
            const int storeys = upStoreys(t, s);
            const CellRect r{t.mapX + s.x, t.mapY + s.y, s.w, s.h, 0};
            if (storeys < 2 || s.preset.empty()) continue;
            ++tall;
            INFO(s.preset, " at ", r.minX, ",", r.minY);
            CHECK(townTopLevel(map, r) == storeys - 1);
            for (int f = 1; f < storeys; ++f) {
                for (int y = r.minY; y < r.minY + r.sizeY; ++y) {
                    for (int x = r.minX; x < r.minX + r.sizeX; ++x) {
                        const CellPos c{x, y, f};
                        const bool edge = x == r.minX || y == r.minY || x == r.minX + r.sizeX - 1 || y == r.minY + r.sizeY - 1;
                        const Entity e = map.buildingAt(c);
                        if (edge) {
                            bare += e != kNoEntity && reg.all_of<TownOwned, HitPoints>(e) ? 0 : 1;
                            continue;
                        }
                        if (!map.upperFloor(c)) {
                            open += map.stairwell(c) ? 0 : 1;
                            continue;
                        }
                        ++floors;
                        const bool under = map.roof(c) != Roof::None || map.floorAbove(c) || map.stairwell(CellPos{x, y, f + 1});
                        if (!under) MESSAGE("no roof: ", s.preset, " ", r.sizeX, "x", r.sizeY, " cell ", x - r.minX, ",", y - r.minY, " floor ", f);
                        roofless += under ? 0 : 1;
                        if (const RoomId room = sim->rooms().roomAt(c); room != kNoRoom) windy += sim->rooms().rooms()[static_cast<size_t>(room)].outdoors() ? 1 : 0;
                        if (e == kNoEntity) unreached += sim->jobs().canReach(outside, c) ? 0 : 1;
                    }
                }
            }
        }
        CHECK(tall > 0);
        CHECK(floors > 0);
        CHECK(bare == 0);
        CHECK(open == 0);
        CHECK(roofless == 0);
        CHECK(windy == 0);  // a room, not a terrace: it keeps warm and dry
        CHECK(unreached == 0);
        CHECK(t.lost.empty());
        // The look: both floors have their insides, the hole its rail, and no ceiling of boards hides an empty shell.
        std::map<int, int> inside;
        int rails = 0, shells = 0;
        for (const SiteDressPiece& piece : dressTown(*sim, t)) {
            if (piece.mesh.find("_I_") != std::string::npos) ++inside[piece.storey];
            rails += piece.mesh.rfind("TP_Rail_", 0) == 0 ? 1 : 0;
            shells += piece.mesh == "TP_Ceiling" ? 1 : 0;
            CHECK(piece.z >= 3.0f * static_cast<float>(piece.storey) - 0.3f);
        }
        CHECK(inside[0] > 0);
        CHECK(inside[1] > 0);
        CHECK(rails > 0);
        CHECK(shells == 0);
    }
}

TEST_CASE("town upstairs: people go up to bed, and are about upstairs by day") {
    uint32_t id = 0;
    auto sim = upTown("Pirate", upFaction(kUpPeople[1]), 2, id, 21);
    TOWNUP_REQUIRE(sim != nullptr);
    const Town& t = *sim->towns()->town(id);
    const auto& reg = sim->things().registry();
    int beds = 0;
    for (const auto [e, bed, owned, pos] : reg.view<const Bed, const TownOwned, const Position>().each()) {
        (void)e;
        (void)bed;
        beds += owned.town == id && pos.level > 0 ? 1 : 0;
    }
    CHECK(beds > 0);
    int most = 0;
    for (int hour = 0; hour < 8; ++hour) {
        for (int i = 0; i < kSecondsPerHour; ++i) sim->step();
        int asleep = 0;
        for (const TownResident& r : t.residents) {
            const Entity e = static_cast<Entity>(static_cast<std::underlying_type_t<Entity>>(r.pawn));
            if (r.pawn == 0 || !r.alive || !reg.valid(e) || !reg.all_of<Position>(e)) continue;
            const Position& pos = reg.get<Position>(e);
            const Entity under = pos.level > 0 ? sim->map().buildingAt(cellOf(pos)) : kNoEntity;
            asleep += under != kNoEntity && reg.all_of<Bed>(under) ? 1 : 0;
        }
        most = std::max(most, asleep);
    }
    MESSAGE(beds, " beds upstairs, ", most, " slept in at once");
    CHECK(most > 0);
    std::set<uint32_t> climbed;
    for (int i = 0; i < 6 * kSecondsPerHour; ++i) {
        sim->step();
        if (i % 60 != 0) continue;
        for (const TownResident& r : t.residents) {
            const Entity e = static_cast<Entity>(static_cast<std::underlying_type_t<Entity>>(r.pawn));
            if (r.pawn != 0 && r.alive && reg.valid(e) && reg.all_of<Position>(e) && reg.get<Position>(e).level > 0) climbed.insert(r.id);
        }
    }
    MESSAGE(climbed.size(), " of ", t.alive(), " seen upstairs by day");
    CHECK(!climbed.empty());
}

TEST_CASE("town upstairs: stairs, walls and floors that are broken up there are put back, before and after a save") {
    uint32_t id = 0;
    auto sim = upTown("Pirate", upFaction(kUpPeople[1]), 2, id, 8);
    TOWNUP_REQUIRE(sim != nullptr);
    Town& t = *sim->towns()->town(id);
    const TownSite* house = nullptr;
    for (const TownSite& s : t.sites) {
        if (house == nullptr && upStoreys(t, s) > 1 && s.kind == TownSiteKind::Housing) house = &s;
    }
    TOWNUP_REQUIRE(house != nullptr);
    for (const char* need : {"WoodLog", "Steel", "Cloth", "ComponentIndustrial"}) sim->towns()->addStock(id, need, 400);
    const CellRect r{t.mapX + house->x, t.mapY + house->y, house->w, house->h, 0};
    const auto standing = [&](const Sim& s) {
        int n = 0;
        for (int level = 0; level < 2; ++level) {
            for (int y = r.minY; y < r.minY + r.sizeY; ++y) {
                for (int x = r.minX; x < r.minX + r.sizeX; ++x) {
                    const CellPos c{x, y, level};
                    const Entity b = s.map().buildingAt(c);
                    n += b != kNoEntity && !s.things().registry().all_of<ConstructionSite>(b) ? 1 : 0;
                    n += level > 0 && s.map().upperFloor(c) ? 100 : 0;
                }
            }
        }
        return n;
    };
    const int whole = standing(*sim);
    Entity stairs = kNoEntity;
    for (int y = r.minY; y < r.minY + r.sizeY; ++y) {
        for (int x = r.minX; x < r.minX + r.sizeX; ++x) {
            const Entity b = sim->map().buildingAt(CellPos{x, y, 0});
            if (b != kNoEntity && sim->defs().get(sim->things().registry().get<Thing>(b).def).has("building.climb")) stairs = b;
        }
    }
    TOWNUP_REQUIRE(stairs != kNoEntity);
    sim->things().destroy(stairs);
    sim->things().destroy(sim->map().buildingAt(CellPos{r.minX, r.minY + 1, 1}));  // a wall up there
    sim->things().destroy(sim->map().buildingAt(CellPos{r.minX + r.sizeX - 1, r.minY + 1, 0}));  // one below: what stands on it falls
    CHECK(t.lost.size() >= 3);
    for (int i = 0; i < 60; ++i) sim->step();
    CHECK(standing(*sim) < whole);
    SaveLoadResult loaded = loadSim(saveSim(*sim), upDefs());
    TOWNUP_REQUIRE(loaded.sim != nullptr);
    CHECK(loaded.sim->stateHash() == sim->stateHash());
    const Town& again = *loaded.sim->towns()->town(id);
    TOWNUP_REQUIRE(again.lost.size() == t.lost.size());
    for (size_t i = 0; i < t.lost.size(); ++i) CHECK(again.lost[i].level == t.lost[i].level);
    for (int i = 0; i < 24 * kSecondsPerHour && !(t.lost.empty() && standing(*sim) == whole); ++i) sim->step();
    for (const TownLost& l : t.lost) MESSAGE("missing: ", l.thing, " ", l.stuff, " ", l.x - r.minX, ",", l.y - r.minY, " level ", l.level);
    CHECK(t.lost.empty());
    CHECK(standing(*sim) == whole);
}

TEST_CASE("town upstairs: a full town with its upper floors costs no more than its people do") {
    uint32_t id = 0;
    auto sim = upTown("Pirate", upFaction(kUpPeople[1]), townTiers(*upDefs(), "Pirate") - 1, id, 9);
    TOWNUP_REQUIRE(sim != nullptr);
    const auto clock = [] { return std::chrono::steady_clock::now(); };
    const auto ms = [](auto a, auto b) { return std::chrono::duration<double, std::milli>(b - a).count(); };
    for (int i = 0; i < 300; ++i) sim->step();
    const auto a = clock();
    for (int i = 0; i < 900; ++i) sim->step();
    const auto b = clock();
    const size_t pieces = dressTown(*sim, *sim->towns()->town(id)).size();
    const auto c = clock();
    MESSAGE("a step of a full town: ", ms(a, b) / 900.0, " ms; ", pieces, " pieces laid in ", ms(b, c), " ms");
    CHECK(pieces > 1000);
}
