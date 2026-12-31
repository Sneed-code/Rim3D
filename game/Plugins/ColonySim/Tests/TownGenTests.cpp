#include "ColonySim/Animals.h"
#include "ColonySim/Colonist.h"
#include "ColonySim/Combat.h"
#include "ColonySim/Defense.h"
#include "ColonySim/Husbandry.h"
#include "ColonySim/Jobs.h"
#include "ColonySim/Fighters.h"
#include "ColonySim/Defs.h"
#include "ColonySim/Map.h"
#include "ColonySim/Needs.h"
#include "ColonySim/Save.h"
#include "ColonySim/Sim.h"
#include "ColonySim/Things.h"
#include "ColonySim/TownDress.h"
#include "ColonySim/TownGen.h"
#include "ColonySim/TownRooms.h"
#include "ColonySim/Towns.h"
#include "ColonySim/Trade.h"
#include "ColonySim/World.h"

#include <doctest.h>
#include <nlohmann/json.hpp>

#include <algorithm>
#include <cmath>
#include <map>
#include <memory>
#include <set>
#include <string>
#include <vector>

using namespace colony;

// Towns of each faction by rules (docs/design/faction-towns.md).

#define TOWNGEN_REQUIRE(cond)           \
    do {                                \
        const bool requireOk_ = (cond); \
        CHECK(requireOk_);              \
        if (!requireOk_) {              \
            return;                     \
        }                               \
    } while (false)

namespace {

std::shared_ptr<const DefDatabase> townGenDefs() {
    static std::shared_ptr<const DefDatabase> defs = [] {
        auto db = std::make_shared<DefDatabase>();
        std::vector<std::string> errors;
        DefDatabase::loadDirectory(COLONY_DATA_DIR, *db, errors);
        return std::shared_ptr<const DefDatabase>(db);
    }();
    return defs;
}

std::unique_ptr<Sim> townGenMap(const std::string& style, const std::string& faction, int tier, uint64_t seed, uint32_t& id, std::string& error) {
    SimSettings s;
    s.seed = 11;
    s.mapSize = 192;
    s.flatMap = true;
    s.startSecond = 9 * kSecondsPerHour;
    auto sim = std::make_unique<Sim>(s, townGenDefs());
    const TownPlan plan = planTown(*townGenDefs(), style, tier, seed);
    if (!sim->stampTown(plan.layout, faction, CellPos{20, 20, 0}, seed, id, error)) {
        return nullptr;
    }
    return sim;
}

int townGenCount(const Sim& sim, const std::string& def) {
    int n = 0;
    for (const auto [e, thing, owned] : sim.things().registry().view<const Thing, const TownOwned>().each()) {
        (void)e;
        (void)owned;
        n += sim.defs().get(thing.def).defName() == def ? 1 : 0;
    }
    return n;
}

// The buildings of a plan by what they are for: lean-tos are part of a building, and the ground without one doesn't count.
std::map<std::string, int> townGenBuildings(const TownPlan& plan) {
    std::map<std::string, int> out;
    const std::string key = "\"preset\"";
    for (size_t at = plan.layout.find(key); at != std::string::npos; at = plan.layout.find(key, at + 1)) {
        const size_t from = plan.layout.find('"', at + key.size()) + 1;
        const std::string preset = plan.layout.substr(from, plan.layout.find('"', from) - from);
        if (preset != "tp_lean") ++out[townPurposeOf(preset).empty() ? preset : townPurposeOf(preset)];
    }
    return out;
}

}  // namespace

TEST_CASE("faction towns: a town has buildings of every purpose its craft allows, more of them the larger it is") {
    // sneed 2026-12-24: a town is not a bunch of huts.
    const DefDatabase& defs = *townGenDefs();
    struct Want {
        const char* style;
        std::set<std::string> has;     // in its full town
        std::set<std::string> hasNot;  // beyond its craft
    };
    const std::set<std::string> all = {"home", "home_small", "home_long", "trader", "kitchen", "warehouse", "clinic", "barracks", "prison"};
    const Want wants[] = {
        {"ClanFierce", {"market", "tavern", "smithy", "tannery", "potter", "granary", "barn", "shrine", "elder"}, {"powerhouse", "laboratory", "machine_shop", "solar_field", "store_general"}},
        {"SluiceBoard", {"market", "tavern", "smithy", "potter", "granary", "shrine"}, {"powerhouse", "laboratory", "machine_shop"}},
        {"Stokehold", {"market", "tavern", "smithy", "store_general", "bakery", "machine_shop", "mill", "barn", "stable", "school", "powerhouse", "radio_hut", "home_tall"}, {"laboratory", "greenhouse"}},
        {"NinthDock", {"tavern", "smithy", "store_general", "machine_shop", "timber_shed", "powerhouse"}, {"laboratory", "greenhouse"}},
        {"PartyLine", {"smithy", "machine_shop", "powerhouse"}, {"tavern", "market", "shrine", "school"}},
        {"Concord", {"greenhouse", "laboratory", "machine_shop", "gym", "tavern"}, {"tannery", "butcher", "barn", "smithy"}},
    };
    for (const Want& w : wants) {
        std::set<std::string> want = all;
        want.insert(w.has.begin(), w.has.end());
        size_t last = 0;
        for (int tier = 0; tier < townTiers(defs, w.style); ++tier) {
            const std::map<std::string, int> town = townGenBuildings(planTown(defs, w.style, tier, 3));
            INFO(w.style, " size ", tier);
            CHECK(town.size() >= last);  // no kind is lost when it grows
            CHECK(town.size() >= 8);
            last = town.size();
            for (const std::string& no : w.hasNot) CHECK(town.count(no) == 0);
            if (tier + 1 < townTiers(defs, w.style)) continue;
            for (const std::string& yes : want) {
                INFO(yes);
                CHECK(town.count(yes) == 1);
            }
            int homes = 0, most = 0;
            for (const auto& [purpose, count] : town) {
                homes += purpose.rfind("home", 0) == 0 ? count : 0;
                most = std::max(most, count);
            }
            CHECK(homes <= 42);
            CHECK(most <= 16);  // nor all of one size
        }
    }
}

TEST_CASE("faction towns: houses side by side do not look the same") {
    for (const char* style : {"ClanFierce", "Stokehold", "NinthDock", "Pirate"}) {
        uint32_t id = 0;
        std::string error;
        const std::unique_ptr<Sim> sim = townGenMap(style, style, 1, 5, id, error);
        INFO(style, " ", error);
        TOWNGEN_REQUIRE(sim != nullptr);
        const Town& t = *sim->towns()->town(id);
        const std::vector<SiteDressPiece> pieces = dressTown(*sim, t);
        // What each house is covered with: its roof's pieces, how steep, and what its walls are.
        struct Seen {
            const TownSite* site;
            std::string look;
        };
        std::vector<Seen> seen;
        for (const TownSite& s : t.sites) {
            if (s.preset.empty() || s.kind == TownSiteKind::Gate) continue;
            std::set<std::string> parts;
            float top = 0.0f;
            for (const SiteDressPiece& p : pieces) {
                const float x = p.x - static_cast<float>(t.mapX + s.x), y = p.y - static_cast<float>(t.mapY + s.y);
                if (x < 0.0f || y < 0.0f || x > static_cast<float>(s.w) || y > static_cast<float>(s.h)) continue;
                if (p.mesh.find("_Slope") != std::string::npos || p.mesh.find("Wall") != std::string::npos) parts.insert(p.mesh.substr(0, p.mesh.rfind('_')));
                if (p.mesh.find("_Ridge") != std::string::npos) top = std::max(top, p.z);
            }
            std::string look = std::to_string(static_cast<int>(top * 10.0f)) + " " + std::to_string(s.w) + "x" + std::to_string(s.h);
            for (const std::string& part : parts) look += " " + part;
            seen.push_back({&s, look});
        }
        int pairs = 0, same = 0;
        for (size_t a = 0; a < seen.size(); ++a) {
            for (size_t b = a + 1; b < seen.size(); ++b) {
                const TownSite& p = *seen[a].site;
                const TownSite& q = *seen[b].site;
                if (p.x > q.x + q.w + 6 || q.x > p.x + p.w + 6 || p.y > q.y + q.h + 6 || q.y > p.y + p.h + 6) continue;
                ++pairs;
                same += seen[a].look == seen[b].look ? 1 : 0;
            }
        }
        INFO(same, " of ", pairs);
        CHECK(pairs > 10);
        CHECK(same * 12 <= pairs);
    }
    CHECK(townPurposeOf("tp_smithy") == "smithy");
    CHECK(townPurposeOf("clan_hall").empty());
}

TEST_CASE("faction towns: the smith's orders are for the smithy, and people sit in more places than one") {
    uint32_t id = 0;
    std::string error;
    const std::unique_ptr<Sim> sim = townGenMap("Stokehold", "Stokehold", 1, 5, id, error);
    INFO(error);
    TOWNGEN_REQUIRE(sim != nullptr);
    const Town& t = *sim->towns()->town(id);
    std::set<std::string> stands;
    for (const TownSite& s : t.sites) stands.insert(s.preset);
    CHECK(stands.count("tp_smithy") == 1);
    int own = 0;
    for (const TownOrder& o : t.orders) {
        if (o.preset.empty()) continue;
        ++own;
        INFO(o.thing, " in ", o.preset);
        CHECK(stands.count(o.preset) == 1);
        CHECK(sim->defs().find("Things", o.thing) != nullptr);
        CHECK(sim->defs().find("Recipes", o.recipe) != nullptr);
    }
    CHECK(own >= 1);
    // Saved and loaded they are still for it.
    SaveLoadResult loaded = loadSim(saveSim(*sim), townGenDefs());
    INFO(loaded.error);
    TOWNGEN_REQUIRE(loaded.sim != nullptr);
    const Town& u = *loaded.sim->towns()->town(id);
    TOWNGEN_REQUIRE(u.orders.size() == t.orders.size());
    for (size_t i = 0; i < t.orders.size(); ++i) CHECK(u.orders[i].preset == t.orders[i].preset);
    // A day goes by: people at work were seen in workshops and shops of its own, whatever is short just then.
    std::set<uint32_t> worked;
    const entt::registry& reg = sim->things().registry();
    for (int part = 0; part < 24 * 4; ++part) {
        for (int i = 0; i < static_cast<int>(kSecondsPerHour) / 4; ++i) sim->step();
        for (const TownResident& r : t.residents) {
            const Entity e = static_cast<Entity>(r.pawn);
            if (r.now.activity != TownActivity::Work || r.pawn == 0 || !reg.valid(e) || !sim->things().spawned(e)) continue;
            const CellPos at = cellOf(reg.get<Position>(e));
            for (const TownSite& s : t.sites) {
                if (CellRect{t.mapX + s.x, t.mapY + s.y, s.w, s.h, 0}.contains(at)) worked.insert(s.id);
            }
        }
    }
    int shops = 0;
    for (const TownSite& s : t.sites) {
        shops += worked.count(s.id) != 0 && s.kind != TownSiteKind::Housing && !townPurposeOf(s.preset).empty() ? 1 : 0;
    }
    MESSAGE(shops << " places of work in use");
    CHECK(shops >= 5);
}

TEST_CASE("faction towns: every style plans sound towns, the same ones every time") {
    const DefDatabase& defs = *townGenDefs();
    const std::vector<std::string> styles = townStyles(defs);
    CHECK(styles.size() >= 5);
    std::set<std::string> seen;
    for (const std::string& style : styles) {
        CHECK(townTiers(defs, style) == 4);  // three small sizes and the full town
        int last = 0;
        for (int tier = 0; tier < townTiers(defs, style); ++tier) {
            const bool full = tier + 1 == townTiers(defs, style);
            for (uint64_t seed = 1; seed <= (full ? 4U : 12U); ++seed) {
                const TownPlan plan = planTown(defs, style, tier, seed);
                std::string why;
                const bool sound = townPlanSound(defs, plan, why);
                INFO(style, " ", tier, " ", seed, ": ", why);
                CHECK(sound);
                if (seed == 1) CHECK(plan.layout == planTown(defs, style, tier, seed).layout);
                CHECK(seen.insert(plan.layout).second);  // no two alike
                if (full) {  // sneed 2026-12-24: a full town is about 60 buildings, whoever's it is
                    int houses = 0;
                    for (const auto& [purpose, count] : townGenBuildings(plan)) houses += count;
                    CHECK(houses >= 58);
                    CHECK(houses <= 64);
                }
                if (seed == 1) {
                    CHECK(plan.size > last);  // a larger tier is a larger town
                    last = plan.size;
                }
            }
        }
    }
    CHECK(planTown(defs, "Clan", 0, 1).size == 0);  // only the base of the clans' styles
    CHECK(planTown(defs, "NoSuchStyle", 0, 1).size == 0);
}

TEST_CASE("faction towns: clans, pirates and the Concord have a style, others don't") {
    const DefDatabase& defs = *townGenDefs();
    CHECK(townStyleOf(defs, "ClanGentle") == "ClanGentle");
    CHECK(townStyleOf(defs, "ClanSavage") == "ClanSavage");
    CHECK(townStyleOf(defs, "Pirate") == "Pirate");
    CHECK(townStyleOf(defs, "Concord") == "Concord");
    CHECK(townStyleOf(defs, "FrayCompact").empty());
    // Every def a style names exists: things, floors, presets, wall defs.
    for (const std::string& style : townStyles(defs)) {
        const std::string text = townStyleJson(defs, style);
        CHECK(!text.empty());
        for (uint64_t i = 0; i < 20; ++i) {
            const std::string wall = townWallOf(text, "Housing", i, "hut_1");
            CHECK(defs.find("Things", wall) != nullptr);
        }
    }
}

TEST_CASE("faction towns: each stands on the map in its own stuff, with its people, beds and guns") {
    struct Want {
        const char* style;
        const char* faction;
        std::vector<std::string> walls;
        const char* rampart;
        bool guns;
    };
    const std::vector<Want> wants = {{"ClanGentle", "ClanGentle", {"TW_WallMat", "TW_WallBamboo", "TW_WallMud", "TW_WallSilt"}, "", false},
                                     {"ClanFierce", "ClanFierce", {"TW_WallMat", "TW_WallBamboo", "TW_WallMud", "TW_WallSilt"}, "TW_Palisade", false},
                                     {"Pirate", "Pirate", {"TW_WallScrap", "TW_WallContainer", "TW_WallPlank", "TW_WallBrick"}, "TW_RampartScrap", true},
                                     {"Concord", "Concord", {"TW_WallConcord"}, "TW_RampartConcord", true}};
    for (const Want& w : wants) {
        INFO(w.style);
        uint32_t id = 0;
        std::string error;
        const std::unique_ptr<Sim> sim = townGenMap(w.style, w.faction, 1, 5, id, error);
        INFO(error);
        TOWNGEN_REQUIRE(sim != nullptr);
        const Town& t = *sim->towns()->town(id);
        CHECK(t.style == w.style);
        CHECK(t.alive() >= 8);
        int walls = 0;
        for (const std::string& wall : w.walls) walls += townGenCount(*sim, wall);
        CHECK(walls > 150);
        CHECK(townGenCount(*sim, "Wall") == 0);
        int doors = townGenCount(*sim, "Door");  // of the style's own make, or the plain one
        for (const char* door : {"TW_D_Clan", "TW_D_Hall", "TW_D_Scrap", "TW_D_Plank", "TW_D_Concord"}) doors += townGenCount(*sim, door);
        CHECK(doors >= 9);
        CHECK(townGenCount(*sim, "TW_BedClan") + townGenCount(*sim, "TW_BedPirate") + townGenCount(*sim, "TW_BedConcord") >= 10);
        // Its houses are furnished: tables with seats at them, and none of it in the rock of a wall.
        CHECK(townGenCount(*sim, "TW_TableClan") + townGenCount(*sim, "TW_TablePirate") + townGenCount(*sim, "TW_TableConcord") >= 2);
        CHECK(townGenCount(*sim, "TW_SeatClan") + townGenCount(*sim, "TW_SeatPirate") + townGenCount(*sim, "TW_SeatConcord") >= 8);
        if (w.rampart[0] != '\0') {
            CHECK(townGenCount(*sim, w.rampart) >= 4 * 40 - 10);
            CHECK(t.wallW > 0);
        } else {
            CHECK(t.wallW == 0);
        }
        // Its rooms are roofed and nobody of the town is without a pawn.
        int roofed = 0, rooms = 0;
        for (const TownSite& s : t.sites) {
            if (s.preset.empty() || s.kind == TownSiteKind::Gate) continue;
            ++rooms;
            INFO(s.preset);
            CHECK(sim->map().roof(CellPos{t.mapX + s.x + s.w / 2, t.mapY + s.y + s.h / 2, 0}) != Roof::None);
            roofed += sim->map().roof(CellPos{t.mapX + s.x + s.w / 2, t.mapY + s.y + s.h / 2, 0}) != Roof::None ? 1 : 0;
        }
        CHECK(rooms >= 9);
        CHECK(roofed == rooms);
        for (const TownResident& r : t.residents) CHECK(r.pawn != 0);
        // Its guns are its own: awake when it is at war with the colony, silent when it is not.
        for (int i = 0; i < 2 * sim->towns()->rules().hostileCheckSeconds; ++i) sim->step();
        int guns = 0, awake = 0;
        for (const auto [e, rig, gun] : sim->things().registry().view<const Rigged, const Turret>().each()) {
            (void)e;
            (void)gun;
            ++guns;
            awake += rig.source != kNoEntity ? 1 : 0;
        }
        CHECK((guns > 0) == w.guns);
        CHECK(awake == (sim->trade().hostile(w.faction) ? guns : 0));
        // Nobody takes their own town's guns for the enemy's.
        for (const auto [e, f] : sim->things().registry().view<const Fighter>().each()) {
            (void)e;
            for (const KnownEnemy& k : f.known) CHECK(!sim->things().registry().all_of<Turret>(k.pawn));
        }
    }
}

TEST_CASE("faction towns: the look follows the walls and roofs that stand, and comes back with a save") {
    uint32_t id = 0;
    std::string error;
    const std::unique_ptr<Sim> sim = townGenMap("ClanFierce", "ClanFierce", 1, 5, id, error);
    TOWNGEN_REQUIRE(sim != nullptr);
    const Town& t = *sim->towns()->town(id);
    const std::vector<SiteDressPiece> before = dressTown(*sim, t);
    CHECK(before.size() > 1000);
    std::map<std::string, int> kinds;
    for (const SiteDressPiece& p : before) ++kinds[p.mesh];
    CHECK(kinds["TR_Gate"] == 1);
    CHECK(kinds["TR_Palisade_Corner"] == 4);
    CHECK(kinds["TR_Ridge"] > 10);
    CHECK(kinds["TR_Door_A"] + kinds["TR_Door_B"] >= 9);
    CHECK(kinds.count("") == 0);
    // A house's wall goes: its face goes with it, everything else stays.
    const TownSite* house = nullptr;
    for (const TownSite& s : t.sites) {
        if (s.kind == TownSiteKind::Housing) house = &s;
    }
    TOWNGEN_REQUIRE(house != nullptr);
    // Beside a corner, not a door: doors stand in the middle.
    const CellPos wall{t.mapX + house->x + 1, t.mapY + house->y, 0};
    const Entity e = sim->map().buildingAt(wall);
    TOWNGEN_REQUIRE(e != kNoEntity);
    sim->things().destroy(e);
    const std::vector<SiteDressPiece> after = dressTown(*sim, t);
    CHECK(after.size() < before.size());
    CHECK(after.size() + 24 >= before.size());  // its face, what hung on it and what lay at its foot
    // Saved and loaded, it looks the same.
    SaveLoadResult loaded = loadSim(saveSim(*sim), townGenDefs());
    INFO(loaded.error);
    TOWNGEN_REQUIRE(loaded.sim != nullptr);
    const std::unique_ptr<Sim>& back = loaded.sim;
    CHECK(back->stateHash() == sim->stateHash());
    const Town& u = *back->towns()->town(id);
    CHECK(u.style == t.style);
    CHECK(u.styleSeed == t.styleSeed);
    CHECK(dressTown(*back, u).size() == after.size());
}

TEST_CASE("faction towns: no piece stands in anybody's way") {
    // A wall's pieces stay in the wall's own cell; what a gate has stands in the wall beside the opening.
    const DefDatabase& defs = *townGenDefs();
    for (const std::string& style : townStyles(defs)) {
        uint32_t id = 0;
        std::string error;
        const std::string faction = style;
        const std::unique_ptr<Sim> sim = townGenMap(style, faction, 0, 9, id, error);
        TOWNGEN_REQUIRE(sim != nullptr);
        const Town& t = *sim->towns()->town(id);
        for (const SiteDressPiece& p : dressTown(*sim, t)) {
            if (p.overhead || p.mesh.find("_Gate") != std::string::npos) continue;
            // Litter, kerbs and paving lie on the ground, low enough to step over.
            if (p.mesh.find("_G_") != std::string::npos || p.mesh.find("_E_") != std::string::npos || p.mesh.find("_Pave_") != std::string::npos || p.mesh.find("_Landing_") != std::string::npos) continue;
            const CellPos c{static_cast<int>(std::floor(p.x)), static_cast<int>(std::floor(p.y)), 0};
            INFO(style, " ", p.mesh, " at ", p.x, ", ", p.y);
            // In a wall's cell, or up on the wall over a lean-to's roof.
            CHECK((sim->map().buildingAt(c) != kNoEntity || p.z >= 1.9f));
        }
    }
}

TEST_CASE("faction towns: every town has its detail: litter, edges, porches, lines and doors of its own") {
    struct Want {
        const char* style;
        std::vector<std::string> doors;
        std::vector<std::string> parts;
    };
    const Want wants[] = {
        {"ClanFierce", {"TW_D_Clan", "TW_D_Hall"}, {"TR_G_", "TR_E_", "TR_Hang_", "TR_Beside_", "TR_Crown_", "TR_I_Wall_", "TR_I_Window", "TR_I_Corner", "TR_I_Shelf_", "TR_I_Beam_End", "TR_I_Hung_", "TR_I_G_Rug_"}},
        {"Pirate", {"TW_D_Scrap", "TW_D_Plank"}, {"PR_G_", "PR_E_", "PR_Hang_", "PR_Beside_", "PR_Awn_", "PR_Crown_", "PR_I_Wall_", "PR_I_Window", "PR_I_Corner", "PR_I_Shelf_", "PR_I_Beam_End", "PR_I_Hung_", "PR_I_G_Rug"}},
        {"Concord", {"TW_D_Concord"}, {"CR_G_", "CR_E_", "CR_Pave_", "CR_Hang_", "CR_Beside_", "CR_Under_", "CR_I_Wall_", "CR_I_Window", "CR_I_Corner", "CR_I_Shelf_", "CR_I_Beam_End", "CR_I_Ceil_", "CR_I_G_Runner"}},
    };
    for (const Want& w : wants) {
        uint32_t id = 0;
        std::string error;
        const std::unique_ptr<Sim> sim = townGenMap(w.style, w.style, 1, 5, id, error);
        TOWNGEN_REQUIRE(sim != nullptr);
        const std::vector<SiteDressPiece> pieces = dressTown(*sim, *sim->towns()->town(id));
        for (const std::string& part : w.parts) {
            INFO(w.style, " ", part);
            CHECK(std::count_if(pieces.begin(), pieces.end(), [&part](const SiteDressPiece& p) { return p.mesh.rfind(part, 0) == 0; }) > 0);
        }
        int doors = 0;
        for (const std::string& door : w.doors) doors += townGenCount(*sim, door);
        INFO(w.style, " doors ", doors);
        CHECK(doors > 4);
        // Lines hang from a wall and over everybody's head.
        for (const SiteDressPiece& p : pieces) {
            if (p.mesh.find("_Line_") != std::string::npos) CHECK(p.overhead);
        }
    }
}

TEST_CASE("faction towns: every room is furnished so that one can live in it") {
    const DefDatabase& defs = *townGenDefs();
    struct Want {
        const char* style;
        const char* bed;
    };
    for (const Want& w : {Want{"ClanGentle", "TW_BedClan"}, Want{"Pirate", "TW_BedPirate"}, Want{"Concord", "TW_BedConcord"}}) {
        for (const char* kind : {"Housing", "Barracks", "Seat", "Mess", "Workshop", "Storage", "Clinic"}) {
            for (int k = 0; k < 24; ++k) {
                TownRoomAsk ask;
                ask.style = w.style;
                ask.kind = kind;
                ask.plot = "house_" + std::to_string(k);
                ask.seed = static_cast<uint64_t>(k) * 7 + 1;
                ask.rect = CellRect{30 + k, 40, 6 + k % 4 * 2, 6 + k / 4 % 3 * 2, 0};
                ask.beds = k % 3 + 1;
                const CellRect& r = ask.rect;
                const CellPos sides[4] = {{r.minX + r.sizeX / 2, r.minY, 0}, {r.minX + r.sizeX - 1, r.minY + r.sizeY / 2, 0}, {r.minX + r.sizeX / 2, r.minY + r.sizeY - 1, 0}, {r.minX, r.minY + r.sizeY / 2, 0}};
                ask.doors = {sides[k % 4]};
                const std::vector<TownRoomPiece> room = furnishTownRoom(defs, ask);
                INFO(w.style, " ", kind, " ", k);
                CHECK(room.size() >= 2);
                std::set<std::pair<int, int>> taken;
                int beds = 0, wrong = 0;
                for (const TownRoomPiece& p : room) {
                    const Def* def = defs.find("Things", p.thing);
                    TOWNGEN_REQUIRE(def != nullptr);
                    beds += p.thing == w.bed ? 1 : 0;
                    const CellRect f = footprintRect(p.cell, std::max(1, static_cast<int>(def->numberAt("size", 0, 1.0))), std::max(1, static_cast<int>(def->numberAt("size", 1, 1.0))), p.rot);
                    for (int y = f.minY; y < f.minY + f.sizeY; ++y) {
                        for (int x = f.minX; x < f.minX + f.sizeX; ++x) {
                            const bool in = x > r.minX && y > r.minY && x < r.minX + r.sizeX - 1 && y < r.minY + r.sizeY - 1;
                            wrong += in && taken.insert({x, y}).second ? 0 : 1;
                        }
                    }
                }
                CHECK(wrong == 0);
                CHECK(beds == ask.beds);
                // On foot from the door: every cell that is left free can be reached.
                std::set<std::pair<int, int>> seen;
                std::vector<std::pair<int, int>> open{{ask.doors[0].x, ask.doors[0].y}};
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
                // The same house has the same room.
                const std::vector<TownRoomPiece> again = furnishTownRoom(defs, ask);
                CHECK(again.size() == room.size());
                CHECK(std::equal(room.begin(), room.end(), again.begin(), again.end(), [](const TownRoomPiece& a, const TownRoomPiece& b) { return a.thing == b.thing && a.cell == b.cell && a.rot == b.rot; }));
            }
        }
    }
}

TEST_CASE("faction towns: the world's clans, pirates and Concord live in them") {
    SimSettings s;
    s.seed = 42;
    s.mapSize = 64;
    s.scenario = "Crashlanded";
    s.world.enabled = true;
    Sim colony(s, townGenDefs());
    TOWNGEN_REQUIRE(colony.world() != nullptr);
    std::set<std::string> done;
    for (const WorldSettlement& w : colony.world()->settlements()) {
        const std::string style = townStyleOf(*townGenDefs(), w.faction);
        if (style.empty() || !done.insert(style).second) continue;
        INFO(style, " on tile ", w.tile);
        SimSettings v;
        v.seed = 7;
        v.mapSize = 200;
        v.world = colony.settings().world;
        v.world.startTile = w.tile;
        v.world.visit = true;
        v.startSecond = colony.time().seconds;
        Sim map(v, townGenDefs());
        map.trade().setGoodwillOwner(&colony.trade());
        std::string error;
        const bool built = map.buildSettlement(error);
        INFO(error);
        CHECK(built);
        TOWNGEN_REQUIRE(map.towns() != nullptr);
        TOWNGEN_REQUIRE(map.towns()->towns().size() == 1);
        CHECK(map.towns()->towns().front().style == style);
        CHECK(dressTown(map, map.towns()->towns().front()).size() > 600);
    }
    CHECK(done.size() >= 3);
}

namespace {

std::vector<Entity> townGenBeasts(const Sim& s) {
    std::vector<Entity> out;
    for (const auto [e, animal, owned] : s.things().registry().view<const Animal, const TownOwned>().each()) {
        (void)animal;
        (void)owned;
        out.push_back(e);
    }
    std::sort(out.begin(), out.end());
    return out;
}

}  // namespace

TEST_CASE("TownGen: every people's town keeps a few beasts, never more than its size allows") {
    for (const char* style : {"ClanGentle", "Pirate", "ThirdShift", "Stokehold", "PartyLine"}) {
        INFO(std::string(style));
        const TownPlan plan = planTown(*townGenDefs(), style, 2, 5);
        const nlohmann::json layout = nlohmann::json::parse(plan.layout, nullptr, false);
        TOWNGEN_REQUIRE((layout.is_object() && layout.contains("animals")));
        const nlohmann::json& beasts = layout["animals"];
        CHECK(beasts.size() >= 2);
        CHECK(beasts.size() <= 11);
        for (const auto& b : beasts) {
            const Def* kind = townGenDefs()->find("Things", b["kind"].get<std::string>());
            CHECK(kind != nullptr);
        }
    }
}

TEST_CASE("TownGen: a town's beasts stay in its yards, and taking or killing one costs goodwill once") {
    const std::string faction = "ClanGentle";
    uint32_t id = 0;
    std::string error;
    std::unique_ptr<Sim> sim;
    for (uint64_t seed = 5; seed < 15 && sim == nullptr; ++seed) {  // the first small town with three beasts or more
        sim = townGenMap(faction, faction, 1, seed, id, error);
        if (sim != nullptr && townGenBeasts(*sim).size() < 3) {
            sim.reset();
        }
    }
    INFO(error);
    TOWNGEN_REQUIRE(sim != nullptr);
    const std::vector<Entity> beasts = townGenBeasts(*sim);
    TOWNGEN_REQUIRE(beasts.size() >= 3);
    entt::registry& reg = sim->things().registry();
    std::vector<Position> from;
    for (const Entity e : beasts) {
        from.push_back(reg.get<Position>(e));
    }

    // An order over an area passes them by; hours later they are still in their yards.
    sim->submit(MarkAnimalsInAreaCommand{CellRect{0, 0, 192, 192}, "Hunt", true});
    sim->stepMany(4 * kSecondsPerHour);
    CHECK(townGenBeasts(*sim) == beasts);
    for (size_t i = 0; i < beasts.size(); ++i) {
        const Position& p = reg.get<Position>(beasts[i]);
        CHECK(std::hypot(p.x - from[i].x, p.y - from[i].y) < 16.0f);
        CHECK_FALSE(sim->husbandry().care(beasts[i])->markHunt);
    }

    SaveLoadResult loaded = loadSim(saveSim(*sim), townGenDefs());
    INFO(loaded.error);
    TOWNGEN_REQUIRE(loaded.sim != nullptr);
    CHECK(townGenBeasts(*loaded.sim).size() == beasts.size());

    // Killed by one of the colony's, and tamed away: the town minds each once.
    const Entity thief = sim->things().spawn("Human", CellPos{4, 4, 0});
    Colonist person;
    person.firstName = "Ada";
    SkillRecord skill;
    skill.def = "Animals";
    skill.level = 20;
    person.skills.push_back(skill);
    reg.emplace<Colonist>(thief, person);
    sim->jobs().addWorker(thief, {}, false);
    sim->step();
    const float before = sim->trade().goodwill(faction);
    sim->combat().noteHurt(beasts[0], thief);
    sim->submit(DamagePawnCommand{beasts[0], "Bullet", 5000.0f, 0});
    sim->stepMany(5);
    const float killed = sim->trade().goodwill(faction);
    CHECK(std::fabs(killed - (before - 12.0f)) < 0.1f);
    TOWNGEN_REQUIRE(sim->husbandry().markTame(beasts[1], true, error));
    for (int i = 0; i < 300 && !sim->husbandry().isTame(beasts[1]); ++i) {
        sim->husbandry().finishTame(thief, beasts[1], 20);
        sim->step();
    }
    TOWNGEN_REQUIRE(sim->husbandry().isTame(beasts[1]));
    sim->stepMany(5);
    const float stolen = sim->trade().goodwill(faction);
    CHECK(std::fabs(stolen - (killed - 12.0f)) < 0.1f);
    CHECK_FALSE(reg.all_of<TownOwned>(beasts[1]));
    // One that dies with nobody's hand in it costs nothing.
    sim->submit(DamagePawnCommand{beasts[2], "Bullet", 5000.0f, 0});
    sim->stepMany(5);
    CHECK(std::fabs(sim->trade().goodwill(faction) - stolen) < 0.1f);
    CHECK(townGenBeasts(*sim).size() == beasts.size() - 3);
}
