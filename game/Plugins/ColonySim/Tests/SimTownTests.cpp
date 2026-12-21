#include "ColonySim/Defs.h"
#include "ColonySim/Fighters.h"
#include "ColonySim/Floors.h"
#include "ColonySim/Needs.h"
#include "ColonySim/Plants.h"
#include "ColonySim/Raids.h"
#include "ColonySim/Save.h"
#include "ColonySim/Sim.h"
#include "ColonySim/Things.h"
#include "ColonySim/Towns.h"
#include "ColonySim/Trade.h"

#include <doctest.h>

#include <filesystem>
#include <fstream>
#include <memory>
#include <sstream>
#include <string>
#include <type_traits>
#include <vector>

using namespace colony;

// Towns step 2: a town stamped on a real map, its people walking the town brain's plans (docs/design/town-ai.md).

#define SIMTOWN_REQUIRE(cond) \
    do {                      \
        CHECK((cond));        \
        if (!(cond)) {        \
            return;           \
        }                     \
    } while (false)

namespace {

std::shared_ptr<const DefDatabase> simTownDefs() {
    static std::shared_ptr<const DefDatabase> defs = [] {
        auto db = std::make_shared<DefDatabase>();
        std::vector<std::string> errors;
        DefDatabase::loadDirectory(COLONY_DATA_DIR, *db, errors);
        return std::shared_ptr<const DefDatabase>(db);
    }();
    return defs;
}

std::string simTownLayout() {
    std::ifstream in(std::filesystem::path(COLONY_DATA_DIR) / "towns" / "modern_town_a.json", std::ios::binary);
    std::stringstream ss;
    ss << in.rdbuf();
    return ss.str();
}

std::unique_ptr<Sim> simTownMap() {
    SimSettings s;
    s.seed = 11;
    s.mapSize = 264;
    s.flatMap = true;
    s.startSecond = 9 * kSecondsPerHour;  // 9:00 on the first day
    return std::make_unique<Sim>(s, simTownDefs());
}

Entity simTownEntity(uint64_t bits) { return static_cast<Entity>(static_cast<std::underlying_type_t<Entity>>(bits)); }

int simTownOwnedOf(const Sim& sim, const char* def) {
    const DefId id = sim.defs().idOf("Things", def);
    int n = 0;
    for (const auto [e, thing, owned] : sim.things().registry().view<const Thing, const TownOwned>().each()) {
        (void)e;
        (void)owned;
        n += thing.def == id ? 1 : 0;
    }
    return n;
}

}  // namespace

TEST_CASE("a town is stamped on the map: wall, buildings, beds, roads, fields and its people") {
    auto sim = simTownMap();
    uint32_t id = 0;
    std::string error;
    SIMTOWN_REQUIRE(sim->stampTown(simTownLayout(), "FrayCompact", CellPos{12, 12, 0}, 5, id, error));
    CHECK(error.empty());
    SIMTOWN_REQUIRE(sim->towns() != nullptr);
    const Town& t = *sim->towns()->town(id);
    CHECK(t.onMap);
    CHECK(t.live);
    CHECK(simTownOwnedOf(*sim, "Wall") > 900);  // the town wall alone is 950 cells less the gate
    CHECK(simTownOwnedOf(*sim, "Door") >= 21);
    CHECK(simTownOwnedOf(*sim, "Bed") >= 35);  // 39 beds; a few small rooms may fit fewer
    CHECK(simTownOwnedOf(*sim, "FueledStove") >= 1);
    // Every thing it built is the town's (T0).
    CHECK(sim->towns()->owned().size() > 1000);
    // The square is paved and the fields are sown.
    const TownSite* square = nullptr;
    const TownSite* field = nullptr;
    for (const TownSite& s : t.sites) {
        if (s.plot == "square") square = &s;
        if (s.kind == TownSiteKind::Field && field == nullptr) field = &s;
    }
    SIMTOWN_REQUIRE(square != nullptr);
    SIMTOWN_REQUIRE(field != nullptr);
    CHECK(sim->floors().at(CellPos{12 + square->x + 3, 12 + square->y + 3, 0}) == sim->defs().idOf("Terrain", "Flagstone"));
    CHECK(sim->plants().defAt(CellPos{12 + field->x + 2, 12 + field->y + 2, 0}) == sim->defs().idOf("Things", field->plant));
    // Everyone has a pawn of the town's faction, in its visit.
    int pawns = 0;
    for (const TownResident& r : t.residents) {
        if (r.pawn == 0) continue;
        ++pawns;
        const Entity e = simTownEntity(r.pawn);
        CHECK(sim->things().spawned(e));
        CHECK(sim->things().registry().all_of<Fighter>(e));
    }
    CHECK(pawns == t.alive());
    const Visit* v = sim->trade().find(t.visit);
    SIMTOWN_REQUIRE(v != nullptr);
    CHECK(v->kind == VisitKind::Settlement);
    CHECK(static_cast<int>(v->members.size()) == t.alive());
}

TEST_CASE("town people walk to their plans; the trader sells from the town's stores") {
    auto sim = simTownMap();
    uint32_t id = 0;
    std::string error;
    SIMTOWN_REQUIRE(sim->stampTown(simTownLayout(), "FrayCompact", CellPos{12, 12, 0}, 5, id, error));
    for (int i = 0; i < 1800; ++i) {
        sim->step();
    }
    const Town& t = *sim->towns()->town(id);
    const entt::registry& reg = sim->things().registry();
    int inPlace = 0, pawns = 0;
    for (const TownResident& r : t.residents) {
        if (!r.alive || r.pawn == 0) continue;
        const Entity e = simTownEntity(r.pawn);
        const Fighter* f = reg.try_get<Fighter>(e);
        const TownSite* s = t.site(r.now.site);
        if (f == nullptr || s == nullptr) continue;
        ++pawns;
        CHECK(r.shownActivity == r.now.activity);
        const CellRect rect{t.mapX + s->x, t.mapY + s->y, s->w, s->h, 0};
        inPlace += f->hasGoal && rect.contains(f->goal) ? 1 : 0;
    }
    CHECK(pawns > 20);
    CHECK(inPlace == pawns);  // each pawn heads into its plan's site

    // The next hour the trader's stock is the town's spare goods; buying from it takes them out of the stores.
    while (sim->time().seconds % kSecondsPerHour != 0) sim->step();
    sim->step();
    const Visit* v = sim->trade().find(t.visit);
    SIMTOWN_REQUIRE(v != nullptr);
    int meals = 0;
    for (const TradeLine& line : v->stock) meals += line.thing == "MealSimple" ? line.count : 0;
    CHECK(meals == t.offered.at("MealSimple"));
    CHECK(v->silver == t.count("Silver"));
    const int storedMeals = t.count("MealSimple");
    const int silver = t.count("Silver");
    std::vector<TradeLine> after = v->stock;
    for (TradeLine& line : after) {
        if (line.thing == "MealSimple") line.count -= 5;  // the player buys 5 meals for 105 silver
    }
    sim->trade().setVisitStock(t.visit, after, v->silver + 105);
    while (sim->time().seconds % kSecondsPerHour != 0) sim->step();
    sim->step();
    CHECK(t.count("Silver") == silver + 105);
    CHECK(t.count("MealSimple") <= storedMeals - 5 + 10);  // 5 sold; cooks may have made a few since
}

TEST_CASE("raiders in town raise the alarm: guards fight, the rest shelter") {
    auto sim = simTownMap();
    uint32_t id = 0;
    std::string error;
    SIMTOWN_REQUIRE(sim->stampTown(simTownLayout(), "FrayCompact", CellPos{12, 12, 0}, 5, id, error));
    for (int i = 0; i < 30; ++i) sim->step();
    // A pirate walks in at the square.
    const Town& t = *sim->towns()->town(id);
    const TownSite* square = nullptr;
    for (const TownSite& s : t.sites) {
        if (s.plot == "square") square = &s;
    }
    SIMTOWN_REQUIRE(square != nullptr);
    const Entity pirate = sim->things().spawn("Human", CellPos{12 + square->x + 4, 12 + square->y + 4, 0});
    SIMTOWN_REQUIRE(pirate != kNoEntity);
    sim->things().registry().emplace_or_replace<Faction>(pirate, Faction{sim->raids().factionId("Pirate")});
    for (int i = 0; i < 120; ++i) sim->step();
    CHECK(t.alarm == TownAlarm::Alarm);
    const entt::registry& reg = sim->things().registry();
    int guards = 0, fighting = 0;
    for (const TownResident& r : t.residents) {
        if (!r.alive || r.pawn == 0) continue;
        const Entity e = simTownEntity(r.pawn);
        const Fighter* f = reg.try_get<Fighter>(e);
        if (r.role == TownRole::Guard) {
            ++guards;
            fighting += f != nullptr && f->mode == FightMode::Fight && !reg.all_of<Visitor>(e) ? 1 : 0;
        } else {
            CHECK(r.now.activity == TownActivity::Shelter);
            CHECK(reg.all_of<Visitor>(e));
        }
    }
    CHECK(guards >= 2);
    CHECK(fighting == guards);
}

TEST_CASE("a town comes back from a save, owned things and all, and goes on the same") {
    auto sim = simTownMap();
    uint32_t id = 0;
    std::string error;
    SIMTOWN_REQUIRE(sim->stampTown(simTownLayout(), "FrayCompact", CellPos{12, 12, 0}, 5, id, error));
    for (int i = 0; i < 600; ++i) sim->step();
    SaveLoadResult loaded = loadSim(saveSim(*sim), simTownDefs());
    SIMTOWN_REQUIRE(loaded.sim != nullptr);
    SIMTOWN_REQUIRE(loaded.sim->towns() != nullptr);
    CHECK(loaded.sim->stateHash() == sim->stateHash());
    CHECK(loaded.sim->towns()->saveText() == sim->towns()->saveText());
    CHECK(simTownOwnedOf(*loaded.sim, "Bed") == simTownOwnedOf(*sim, "Bed"));
    for (int i = 0; i < 4000; ++i) {
        sim->step();
        loaded.sim->step();
    }
    CHECK(loaded.sim->stateHash() == sim->stateHash());
    CHECK(loaded.sim->towns()->saveText() == sim->towns()->saveText());
}

TEST_CASE("a colony game has no towns and saves none") {
    auto sim = simTownMap();
    for (int i = 0; i < 10; ++i) sim->step();
    CHECK(sim->towns() == nullptr);
    CHECK(saveToJson(*sim).find("\"towns\"") == std::string::npos);
}
