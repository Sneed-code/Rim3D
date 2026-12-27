#include "ColonySim/Bills.h"
#include "ColonySim/Defs.h"
#include "ColonySim/Farming.h"
#include "ColonySim/Jobs.h"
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
#include "ColonySim/World.h"

#include <doctest.h>

#include <algorithm>
#include <map>
#include <memory>
#include <set>
#include <string>
#include <type_traits>
#include <vector>

using namespace colony;

// Towns step 2: a town stamped on a real map, its people walking the town brain's plans (docs/design/town-ai.md).

// Evaluates `cond` once (it may stamp a town), checks it and leaves the test case if it failed.
#define SIMTOWN_REQUIRE(cond)              \
    do {                              \
        const bool requireOk_ = (cond); \
        CHECK(requireOk_);            \
        if (!requireOk_) {            \
            return;                   \
        }                             \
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
    const Def* layout = simTownDefs()->find("TownLayouts", "modern_town_a");
    return layout != nullptr ? layout->json() : std::string();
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

// What lies on the map inside the town, by item.
std::map<std::string, int> simTownMapStock(const Sim& sim, const Town& t) {
    std::map<std::string, int> out;
    const CellRect area{t.mapX, t.mapY, t.mapW, t.mapH, 0};
    for (const auto [e, thing, stack, pos] : sim.things().registry().view<const Thing, const StackCount, const Position>().each()) {
        (void)e;
        const CellPos at = cellOf(pos);  // every storey: people carry goods upstairs too
        if (area.contains(CellPos{at.x, at.y, 0})) out[sim.defs().get(thing.def).defName()] += stack.count;
    }
    return out;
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
    int pawns = 0, workers = 0;
    for (const TownResident& r : t.residents) {
        if (r.pawn == 0) continue;
        ++pawns;
        const Entity e = simTownEntity(r.pawn);
        CHECK(sim->things().spawned(e));
        // Everybody takes real jobs (towns step 3), the guards, the trader and the leader their chores (TownLife.h).
        const bool worker = sim->things().registry().all_of<TownWorker, Worker>(e);
        CHECK(worker);
        workers += worker ? 1 : 0;
    }
    CHECK(pawns == t.alive());
    CHECK(workers > 15);
    const Visit* v = sim->trade().find(t.visit);
    SIMTOWN_REQUIRE(v != nullptr);
    CHECK(v->kind == VisitKind::Settlement);
    CHECK(static_cast<int>(v->members.size()) == t.alive());
}

TEST_CASE("town people are at work; the trader sells from the town's stores") {
    auto sim = simTownMap();
    uint32_t id = 0;
    std::string error;
    SIMTOWN_REQUIRE(sim->stampTown(simTownLayout(), "FrayCompact", CellPos{12, 12, 0}, 5, id, error));
    for (int i = 0; i < 1800; ++i) {
        sim->step();
    }
    const Town& t = *sim->towns()->town(id);
    const entt::registry& reg = sim->things().registry();
    int busy = 0, pawns = 0;
    for (const TownResident& r : t.residents) {
        if (!r.alive || r.pawn == 0) continue;
        const Entity e = simTownEntity(r.pawn);
        ++pawns;
        CHECK(r.shownActivity == r.now.activity);
        CHECK(!reg.all_of<Fighter>(e));  // the guards too: they walk their posts (TownLife.h)
        busy += reg.get<Worker>(e).job.type != JobType::None ? 1 : 0;
    }
    CHECK(pawns >= 20);
    CHECK(busy * 10 >= pawns * 9);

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
            CHECK(reg.all_of<Fighter>(e));  // workers too leave their jobs and run for shelter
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

TEST_CASE("town people do real jobs inside their town: cook, farm, haul, sleep in their own beds") {
    auto sim = simTownMap();
    uint32_t id = 0;
    std::string error;
    SIMTOWN_REQUIRE(sim->stampTown(simTownLayout(), "FrayCompact", CellPos{12, 12, 0}, 5, id, error));
    const Town& t = *sim->towns()->town(id);
    const entt::registry& reg = sim->things().registry();
    const CellRect area{t.mapX, t.mapY, t.mapW, t.mapH, 0};
    // The stores are real goods in the town.
    CHECK(simTownMapStock(*sim, t).at("Steel") == t.count("Steel"));
    CHECK(simTownMapStock(*sim, t).at("MealSimple") == t.count("MealSimple"));
    std::vector<Entity> workers;
    for (const TownResident& r : t.residents) {
        const Entity e = simTownEntity(r.pawn);
        if (r.pawn != 0 && reg.all_of<TownWorker>(e)) workers.push_back(e);
    }
    SIMTOWN_REQUIRE(workers.size() > 15);
    // Each worker owns a bed in its home.
    for (const Entity e : workers) {
        CHECK(sim->jobs().bedOf(e) != kNoEntity);
    }
    // The meals run out: the order puts a bill on the stove and the cooks cook.
    std::vector<Entity> meals;
    for (const auto [e, thing] : sim->things().registry().view<const Thing>().each()) {
        if (thing.def == sim->defs().idOf("Things", "MealSimple")) meals.push_back(e);
    }
    for (const Entity e : meals) sim->things().destroy(e);
    const uint64_t sownBefore = sim->farming().stats().sown + sim->farming().stats().harvested;
    std::set<JobType> seen;
    // A guard's round goes along the outside of the wall too.
    const CellRect around{area.minX - 2, area.minY - 2, area.sizeX + 4, area.sizeY + 4, 0};
    int samples = 0, inside = 0;
    for (int i = 0; i < 12 * kSecondsPerHour; ++i) {
        sim->step();
        if (i % 120 != 0) continue;
        for (const Entity e : workers) {
            if (!reg.valid(e) || !sim->things().spawned(e)) continue;
            ++samples;
            const CellPos stands = cellOf(reg.get<Position>(e));  // the hospital has storeys
            inside += around.contains(CellPos{stands.x, stands.y, 0}) ? 1 : 0;
            seen.insert(reg.get<Worker>(e).job.type);
        }
    }
    CHECK(inside == samples);  // they keep to their town
    CHECK(seen.count(JobType::DoBill) == 1);    // cooking at the stove
    CHECK(seen.count(JobType::HaulToCell) == 1);
    CHECK(sim->farming().stats().sown + sim->farming().stats().harvested > sownBefore);
    // The stove has the meals order as a bill, and right after the hour's work-out the brain's stores are what lies in
    // the town (less what pawns had in their hands then).
    while (sim->time().seconds % kSecondsPerHour != 0) sim->step();
    sim->step();
    const auto onMap = simTownMapStock(*sim, t);
    for (const auto& [thing, n] : t.stock) {
        INFO(thing);
        CHECK(n == (onMap.count(thing) != 0 ? onMap.at(thing) : 0));
    }
    bool billed = false;
    for (const auto [b, thing, owned] : reg.view<const Thing, const TownOwned>().each()) {
        (void)owned;
        if (thing.def == sim->defs().idOf("Things", "FueledStove") && sim->jobs().bills().billsOf(b) != nullptr) billed = true;
    }
    CHECK(billed);
}

TEST_CASE("the colony's pawns leave the town alone; the town's workers stay in it") {
    auto sim = simTownMap();
    uint32_t id = 0;
    std::string error;
    SIMTOWN_REQUIRE(sim->stampTown(simTownLayout(), "FrayCompact", CellPos{12, 12, 0}, 5, id, error));
    const Town& t = *sim->towns()->town(id);
    const Entity colonist = sim->things().spawn("Human", CellPos{5, 5, 0});
    SIMTOWN_REQUIRE(colonist != kNoEntity);
    sim->jobs().addWorker(colonist);
    const CellPos inTown{t.mapX + t.mapW / 2, t.mapY + t.mapH / 2, 0};
    const CellPos outside{5, 6, 0};
    CHECK(sim->jobs().avoiding(colonist, JobTarget{kNoEntity, inTown}));
    CHECK(!sim->jobs().avoiding(colonist, JobTarget{kNoEntity, outside}));
    Entity worker = kNoEntity;
    for (const TownResident& r : t.residents) {
        if (r.pawn != 0 && sim->things().registry().all_of<TownWorker>(simTownEntity(r.pawn))) worker = simTownEntity(r.pawn);
    }
    SIMTOWN_REQUIRE(worker != kNoEntity);
    CHECK(!sim->jobs().avoiding(worker, JobTarget{kNoEntity, inTown}));
    CHECK(sim->jobs().avoiding(worker, JobTarget{kNoEntity, outside}));
    // An item dropped in town is the town's.
    const Entity steel = sim->things().spawn("Steel", CellPos{inTown.x + 1, inTown.y + 1, 0}, 10);
    SIMTOWN_REQUIRE(steel != kNoEntity);
    CHECK(sim->jobs().avoiding(colonist, JobTarget{steel, CellPos{}}));
    CHECK(!sim->jobs().avoiding(worker, JobTarget{steel, CellPos{}}));
}

TEST_CASE("the Debug page's town scene: a town beside the start") {
    SimSettings s;
    s.seed = 11;
    s.mapSize = 320;
    s.flatMap = true;
    s.town = "modern_town_a";
    Sim sim(s, simTownDefs());
    CHECK(sim.setupErrors().empty());
    SIMTOWN_REQUIRE(sim.towns() != nullptr);
    SIMTOWN_REQUIRE(sim.towns()->towns().size() == 1);
    const Town& t = sim.towns()->towns().front();
    CHECK(t.onMap);
    CHECK(t.faction == sim.towns()->rules().debugFaction);
    CHECK(t.mapX + t.mapW <= 320);
}

TEST_CASE("towns on the world: 5 to 10 settlements, apart, picked by the world seed") {
    SimSettings s;
    s.seed = 3;
    s.mapSize = 64;
    s.flatMap = true;
    s.world.enabled = true;
    s.world.seed = 42;
    Sim a(s, simTownDefs());
    Sim b(s, simTownDefs());
    SIMTOWN_REQUIRE(a.world() != nullptr);
    const World& w = *a.world();
    std::vector<int> towns;
    for (int i = 0; i < static_cast<int>(w.settlements().size()); ++i) {
        const std::string layout = a.townLayoutOf(i);
        CHECK(layout == b.townLayoutOf(i));  // the same world gives the same towns
        if (!layout.empty()) {
            CHECK(a.defs().find("TownLayouts", layout) != nullptr);
            towns.push_back(i);
        }
    }
    CHECK(towns.size() >= 5);
    CHECK(towns.size() <= 10);
    for (size_t i = 0; i < towns.size(); ++i) {
        for (size_t j = i + 1; j < towns.size(); ++j) {
            const int ta = w.settlements()[static_cast<size_t>(towns[i])].tile;
            const int tb = w.settlements()[static_cast<size_t>(towns[j])].tile;
            int dx = std::abs(w.tileX(ta) - w.tileX(tb));
            dx = std::min(dx, w.width() - dx);
            const int dy = std::abs(w.tileY(ta) - w.tileY(tb));
            CHECK(std::max(dy, dx + dy / 2) >= 4);
        }
    }
}
