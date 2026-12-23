#include "ColonySim/Defense.h"
#include "ColonySim/Fighters.h"
#include "ColonySim/Defs.h"
#include "ColonySim/Map.h"
#include "ColonySim/Needs.h"
#include "ColonySim/Save.h"
#include "ColonySim/Sim.h"
#include "ColonySim/Things.h"
#include "ColonySim/TownDress.h"
#include "ColonySim/TownGen.h"
#include "ColonySim/Towns.h"
#include "ColonySim/Trade.h"
#include "ColonySim/World.h"

#include <doctest.h>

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
    s.mapSize = 128;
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

}  // namespace

TEST_CASE("faction towns: every style plans sound towns, the same ones every time") {
    const DefDatabase& defs = *townGenDefs();
    const std::vector<std::string> styles = townStyles(defs);
    CHECK(styles.size() >= 5);
    std::set<std::string> seen;
    for (const std::string& style : styles) {
        CHECK(townTiers(defs, style) == 3);
        int last = 0;
        for (int tier = 0; tier < townTiers(defs, style); ++tier) {
            for (uint64_t seed = 1; seed <= 12; ++seed) {
                const TownPlan plan = planTown(defs, style, tier, seed);
                std::string why;
                const bool sound = townPlanSound(defs, plan, why);
                INFO(style, " ", tier, " ", seed, ": ", why);
                CHECK(sound);
                CHECK(plan.layout == planTown(defs, style, tier, seed).layout);
                CHECK(seen.insert(plan.layout).second);  // no two alike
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
    const std::vector<Want> wants = {{"ClanGentle", "ClanGentle", {"TW_WallMat", "TW_WallBamboo", "TW_WallMud"}, "", false},
                                     {"ClanFierce", "ClanFierce", {"TW_WallMat", "TW_WallBamboo", "TW_WallMud"}, "TW_Palisade", false},
                                     {"Pirate", "Pirate", {"TW_WallScrap", "TW_WallContainer", "TW_WallPlank"}, "TW_RampartScrap", true},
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
        CHECK(townGenCount(*sim, "Bed") + townGenCount(*sim, "Bedroll") >= 10);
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
            if (p.mesh.find("_G_") != std::string::npos || p.mesh.find("_E_") != std::string::npos || p.mesh.find("_Pave_") != std::string::npos) continue;
            const CellPos c{static_cast<int>(std::floor(p.x)), static_cast<int>(std::floor(p.y)), 0};
            INFO(style, " ", p.mesh, " at ", p.x, ", ", p.y);
            CHECK(sim->map().buildingAt(c) != kNoEntity);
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
        {"ClanFierce", {"TW_D_Clan", "TW_D_Hall"}, {"TR_G_", "TR_E_", "TR_Hang_", "TR_Beside_", "TR_Crown_"}},
        {"Pirate", {"TW_D_Scrap", "TW_D_Plank"}, {"PR_G_", "PR_E_", "PR_Hang_", "PR_Beside_", "PR_Awn_", "PR_Crown_"}},
        {"Concord", {"TW_D_Concord"}, {"CR_G_", "CR_E_", "CR_Pave_", "CR_Hang_", "CR_Beside_", "CR_Under_"}},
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
