// The travel window's dry runs (TravelPlan.h, docs/design/travel-screen.md): what it says before the click is what the
// command then does, and a whole trade trip runs on nothing but the commands the window sends.
#include "ColonySim/Aircraft.h"
#include "ColonySim/Caravans.h"
#include "ColonySim/Colonist.h"
#include "ColonySim/Commands.h"
#include "ColonySim/Construction.h"
#include "ColonySim/Defs.h"
#include "ColonySim/Fighters.h"
#include "ColonySim/Fuel.h"
#include "ColonySim/Jobs.h"
#include "ColonySim/Map.h"
#include "ColonySim/OtherMaps.h"
#include "ColonySim/Regions.h"
#include "ColonySim/Sim.h"
#include "ColonySim/Snapshot.h"
#include "ColonySim/Things.h"
#include "ColonySim/Trade.h"
#include "ColonySim/TransportPods.h"
#include "ColonySim/TravelPlan.h"
#include "ColonySim/World.h"

#include <doctest.h>

#include <algorithm>
#include <memory>
#include <string>
#include <vector>

using namespace colony;

#define TRAVEL_REQUIRE(cond)          \
    do {                              \
        const bool travelOk = (cond); \
        CHECK(travelOk);              \
        if (!travelOk) {              \
            return;                   \
        }                             \
    } while (false)

namespace {

std::shared_ptr<const DefDatabase> travelPlanDefs() {
    static std::shared_ptr<const DefDatabase> db;
    if (db == nullptr) {
        auto loaded = std::make_shared<DefDatabase>();
        std::vector<std::string> errors;
        DefDatabase::loadDirectory(COLONY_DATA_DIR, *loaded, errors);
        db = loaded;
    }
    return db;
}

SimSettings travelPlanSettings() {
    SimSettings s;
    s.seed = 42;
    s.mapSize = 64;
    s.scenario = "Crashlanded";
    s.world.enabled = true;
    s.wildAnimals = 0;
    return s;
}

std::vector<Entity> travelPlanPawns(const Sim& sim, size_t count) {
    std::vector<Entity> pawns;
    for (const auto [e, c, pos] : sim.things().registry().view<const Colonist, const Position>().each()) {
        (void)pos;
        if (!c.protagonist) {
            pawns.push_back(e);
        }
    }
    std::sort(pawns.begin(), pawns.end());
    pawns.resize(std::min(pawns.size(), count));
    return pawns;
}

// The biggest stack of `def` lying on the map.
Entity travelPlanStack(const Sim& sim, const char* def) {
    Entity best = kNoEntity;
    int most = 0;
    for (const auto [e, thing, pos, stack] : sim.things().registry().view<const Thing, const Position, const StackCount>().each()) {
        (void)pos;
        if (sim.defs().get(thing.def).defName() == def && stack.count > most) {
            most = stack.count;
            best = e;
        }
    }
    return best;
}

// An open cell without items that `pawn` can walk to, the nearest first (rock may stand in the middle of the map).
CellPos travelPlanOpen(Sim& sim, Entity pawn) {
    const CellPos from = cellOf(sim.things().registry().get<Position>(pawn));
    for (int ring = 1; ring < 30; ++ring) {
        for (int dy = -ring; dy <= ring; ++dy) {
            for (int dx = -ring; dx <= ring; ++dx) {
                const CellPos c{from.x + dx, from.y + dy, 0};
                if (sim.map().inBounds(c) && sim.map().walkable(c) && sim.things().itemsAt(c).empty() && sim.regions().canReach(from, c)) {
                    return c;
                }
            }
        }
    }
    return from;
}

// The nearest settlement that trades (or plain land) a caravan can walk to.
int travelPlanTile(const Sim& sim, bool settlement) {
    const World& w = *sim.world();
    int best = -1;
    double least = 0.0;
    for (int tile = 0; tile < w.tileCount(); ++tile) {
        if (tile == w.startTile() || !w.canVisit(tile) || (w.tile(tile).settlement != kNoSettlement) != settlement ||
            sim.pods().distance(w.startTile(), tile) > 12) {
            continue;
        }
        if (settlement) {  // one with a trader: not an enemy's, nor the Concord's, which sells to nobody
            const std::string& faction = w.settlements()[static_cast<size_t>(w.tile(tile).settlement)].faction;
            const Def* def = sim.defs().find("Factions", faction);
            if (def == nullptr || !def->flag("canTrade") || sim.trade().relation(faction) == Relation::Hostile) {
                continue;
            }
        }
        const double seconds = sim.caravans().travelSeconds(w.startTile(), tile, 1.0);
        if (seconds > 0.0 && (best < 0 || seconds < least)) {
            best = tile;
            least = seconds;
        }
    }
    return best;
}

std::string travelPlanRefusal(const Sim& sim, uint64_t id) {
    for (const Event& e : sim.events()) {
        if (e.type == EventType::CommandFailed && e.command == id) {
            return e.message;
        }
    }
    return std::string();
}

// The plan's reason is the command's own, and planning changed nothing.
template <typename C>
void travelPlanAgrees(Sim& sim, const C& command, const TravelPlan& plan, const char* part) {
    CAPTURE(plan.problem);
    CHECK_FALSE(plan.ok());
    CHECK(plan.problem.find(part) != std::string::npos);
    const uint64_t id = sim.submit(command);
    sim.step();
    CHECK(travelPlanRefusal(sim, id) == plan.problem);
}

bool travelPlanStepUntil(Sim& sim, EventType type, int limit, Event* out = nullptr) {
    for (int i = 0; i < limit; ++i) {
        sim.step();
        for (const Event& e : sim.events()) {
            if (e.type == type) {
                if (out != nullptr) {
                    *out = e;
                }
                return true;
            }
        }
    }
    return false;
}

}  // namespace

TEST_CASE("Travel plan: a caravan's load, food and time are what then happens") {
    Sim sim(travelPlanSettings(), travelPlanDefs());
    const std::vector<Entity> pawns = travelPlanPawns(sim, 2);
    TRAVEL_REQUIRE(pawns.size() == 2);
    const int tile = travelPlanTile(sim, false);
    TRAVEL_REQUIRE(tile >= 0);
    CaravanCommand form;
    form.action = "Form";
    form.pawns = pawns;
    form.tile = tile;
    const TravelPlan bare = planCaravan(sim, form);
    CHECK(bare.ok());
    CHECK(bare.people == 2);
    CHECK(bare.massKg == doctest::Approx(0.0));
    CHECK(bare.capacityKg == doctest::Approx(70.0));
    CHECK(bare.hungry());
    const Entity meals = travelPlanStack(sim, "MealSurvivalPack");
    TRAVEL_REQUIRE(meals != kNoEntity);
    form.items = {meals};
    const uint64_t before = sim.stateHash();
    const TravelPlan plan = planCaravan(sim, form);
    CHECK(sim.stateHash() == before);  // looking changes nothing
    CHECK(plan.ok());
    CHECK(plan.massKg > 0.0);
    CHECK(plan.foodDays > 1.0);
    CHECK_FALSE(plan.hungry());
    CHECK(plan.seconds > bare.seconds);  // the load slows it
    CHECK(plan.tiles >= 1);

    sim.submit(form);
    Event departed;
    TRAVEL_REQUIRE(travelPlanStepUntil(sim, EventType::CaravanDeparted, 13 * 3600, &departed));
    const Caravan* c = sim.caravans().find(departed.count);
    TRAVEL_REQUIRE(c != nullptr);
    CHECK(sim.caravans().massOf(*c) == doctest::Approx(plan.massKg));
    const double left = sim.caravans().travelSeconds(c->tile, tile, sim.caravans().speedFactor(*c));
    const int64_t from = sim.time().seconds;
    TRAVEL_REQUIRE(travelPlanStepUntil(sim, EventType::CaravanArrived, 6 * 86400));
    CHECK(static_cast<double>(sim.time().seconds - from) == doctest::Approx(left).epsilon(0.05));
}

TEST_CASE("Travel plan: a caravan that can't go says why, in the command's own words") {
    Sim sim(travelPlanSettings(), travelPlanDefs());
    const std::vector<Entity> pawns = travelPlanPawns(sim, 2);
    TRAVEL_REQUIRE(pawns.size() == 2);
    const int tile = travelPlanTile(sim, false);
    CaravanCommand form;
    form.action = "Form";
    form.tile = tile;
    travelPlanAgrees(sim, form, planCaravan(sim, form), "at least one colonist");
    form.pawns = pawns;
    form.tile = 1 << 30;
    travelPlanAgrees(sim, form, planCaravan(sim, form), "no such tile");
    int sea = -1;
    for (int t = 0; t < sim.world()->tileCount() && sea < 0; ++t) {
        sea = sim.world()->canVisit(t) ? -1 : t;
    }
    form.tile = sea;
    travelPlanAgrees(sim, form, planCaravan(sim, form), "no way to that tile");
    form.tile = tile;
    const Entity steel = sim.things().spawn("Steel", cellOf(sim.things().registry().get<Position>(pawns[0])), 75);
    const Entity more = sim.things().spawn("Steel", cellOf(sim.things().registry().get<Position>(pawns[1])), 75);
    const Entity most = sim.things().spawn("Steel", travelPlanOpen(sim, pawns[0]), 75);
    form.items = {steel, more, most};
    const TravelPlan heavy = planCaravan(sim, form);
    CHECK(heavy.massKg > heavy.capacityKg);
    CHECK(heavy.seconds == doctest::Approx(-1.0));
    travelPlanAgrees(sim, form, heavy, "too heavy");
    form.items.clear();
    sim.submit(DraftCommand{pawns[0], true});
    sim.step();
    CHECK(caravanJoinProblem(sim, -1, pawns[0]) == "undraft that colonist first");
    CHECK(caravanJoinProblem(sim, -1, pawns[1]).empty());
    travelPlanAgrees(sim, form, planCaravan(sim, form), "undraft");
    form.map = tile;
    travelPlanAgrees(sim, form, planCaravan(sim, form), "no caravan has been");
    CaravanCommand other;
    for (const char* action : {"Move", "Stop", "Visit", "Enter"}) {
        other.action = action;
        other.caravan = 99;
        travelPlanAgrees(sim, other, planCaravan(sim, other), "no such caravan");
    }
}

TEST_CASE("Travel plan: a trade trip to a settlement and home, on the window's commands alone") {
    Sim sim(travelPlanSettings(), travelPlanDefs());
    const std::vector<Entity> pawns = travelPlanPawns(sim, 2);
    TRAVEL_REQUIRE(pawns.size() == 2);
    const int tile = travelPlanTile(sim, true);
    TRAVEL_REQUIRE(tile >= 0);
    CaravanCommand form;
    form.action = "Form";
    form.pawns = pawns;
    form.tile = tile;
    const Entity meals = travelPlanStack(sim, "MealSurvivalPack");
    const Entity silver = travelPlanStack(sim, "Silver");
    TRAVEL_REQUIRE(meals != kNoEntity);
    TRAVEL_REQUIRE(silver != kNoEntity);
    form.items = {meals, silver};
    TRAVEL_REQUIRE(planCaravan(sim, form).ok());
    sim.submit(form);
    TRAVEL_REQUIRE(travelPlanStepUntil(sim, EventType::CaravanFormed, 2));
    const int id = sim.caravans().caravans().front().id;
    CaravanCommand order;
    order.caravan = id;
    order.action = "Stop";
    travelPlanAgrees(sim, order, planCaravan(sim, order), "hasn't left the map yet");
    TRAVEL_REQUIRE(travelPlanStepUntil(sim, EventType::CaravanDeparted, 13 * 3600));

    // On the road: visiting is refused, stopping and going on work.
    for (int i = 0; i < 86400 && sim.caravans().find(id)->state != CaravanState::Travelling; ++i) {
        sim.step();
    }
    order.action = "Visit";
    travelPlanAgrees(sim, order, planCaravan(sim, order), "stop it first");
    order.action = "Enter";
    if (sim.caravans().find(id)->tile != sim.world()->startTile()) {
        travelPlanAgrees(sim, order, planCaravan(sim, order), "not at the colony");
    }
    order.action = "Stop";
    CHECK(planCaravan(sim, order).ok());
    sim.submit(order);
    sim.step();
    CHECK(sim.caravans().find(id)->state == CaravanState::Waiting);
    order.action = "Move";
    order.tile = tile;
    const TravelPlan on = planCaravan(sim, order);
    CHECK(on.ok());
    CHECK(on.seconds > 0.0);
    sim.submit(order);
    TRAVEL_REQUIRE(travelPlanStepUntil(sim, EventType::CaravanArrived, 12 * 86400));
    order.action = "Visit";
    order.tile = -1;
    TRAVEL_REQUIRE(planCaravan(sim, order).ok());
    sim.submit(order);
    sim.step();
    const Sim* there = sim.otherMap(tile);
    TRAVEL_REQUIRE(there != nullptr);
    CHECK(sim.caravans().caravans().empty());

    // They walk in, then trade with the settlement's own trader.
    std::vector<Entity> visitors;
    for (int i = 0; i < 3600 && visitors.size() < 2; ++i) {
        sim.step();
        visitors.clear();
        for (const auto [e, c, pos] : there->things().registry().view<const Colonist, const Position>().each()) {
            (void)pos;
            if (!c.lastName.empty() && there->fighters().factionOf(e) == kPlayerFaction && !there->things().registry().all_of<Visitor>(e) &&
                caravanJoinProblem(sim, tile, e).empty()) {
                visitors.push_back(e);
            }
        }
    }
    TRAVEL_REQUIRE(visitors.size() == 2);
    const Visit* visit = nullptr;
    for (const Visit& v : there->trade().state().visits) {
        visit = v.kind == VisitKind::Settlement ? &v : visit;
    }
    TRAVEL_REQUIRE(visit != nullptr);
    TRAVEL_REQUIRE(visit->trader != kNoEntity);
    TradeCommand deal;
    deal.map = tile;
    deal.visit = visit->id;
    deal.negotiator = visitors[0];
    deal.sell.push_back(TradeLine{"MealSurvivalPack", 1});
    const int silverBefore = there->trade().silverOnMap();
    const uint64_t sold = sim.submit(deal);
    sim.step();
    CHECK(travelPlanRefusal(sim, sold).empty());
    CHECK(there->trade().silverOnMap() > silverBefore);

    // And home again with what they have.
    CaravanCommand home;
    home.action = "Form";
    home.map = tile;
    home.pawns = visitors;
    home.tile = sim.world()->startTile();
    const Entity earned = travelPlanStack(*there, "Silver");
    TRAVEL_REQUIRE(earned != kNoEntity);
    home.items = {earned};
    const TravelPlan back = planCaravan(sim, home);
    CAPTURE(back.problem);
    TRAVEL_REQUIRE(back.ok());
    CHECK(back.seconds > 0.0);
    sim.submit(home);
    TRAVEL_REQUIRE(travelPlanStepUntil(sim, EventType::OtherMapLeft, 13 * 3600));
    TRAVEL_REQUIRE(travelPlanStepUntil(sim, EventType::CaravanEntered, 12 * 86400));
    int onMap = 0;
    for (const Entity p : pawns) {
        onMap += sim.things().spawned(p) ? 1 : 0;
    }
    CHECK(onMap == 2);
    CHECK(sim.caravans().caravans().empty());
}

TEST_CASE("Travel plan: pods show weight, fuel and time, and the launch's own reasons") {
    Sim sim(travelPlanSettings(), travelPlanDefs());
    const std::vector<Entity> pawns = travelPlanPawns(sim, 1);
    TRAVEL_REQUIRE(pawns.size() == 1);
    // A launcher with a pod beside it on the first free ground.
    Entity launcher = kNoEntity;
    Entity pod = kNoEntity;
    for (int y = 6; y < 56 && launcher == kNoEntity; y += 3) {
        for (int x = 6; x < 56 && launcher == kNoEntity; x += 3) {
            bool free = sim.regions().canReach(cellOf(sim.things().registry().get<Position>(pawns[0])), CellPos{x, y, 0});
            for (int dy = 0; dy < 2; ++dy) {
                for (int dx = -1; dx < 3; ++dx) {
                    const CellPos c{x + dx, y + dy, 0};
                    free = free && sim.map().walkable(c) && sim.things().itemsAt(c).empty();
                }
            }
            if (free) {
                launcher = sim.things().spawn("PodLauncher", CellPos{x, y, 0});
                pod = sim.things().spawn("TransportPod", CellPos{x + 1, y, 0});
            }
        }
    }
    TRAVEL_REQUIRE(launcher != kNoEntity);
    TRAVEL_REQUIRE(pod != kNoEntity);
    sim.jobs().fuel().add(launcher, 20);
    PodCommand load;
    load.action = "Load";
    travelPlanAgrees(sim, load, planPods(sim, load), "at least one transport pod");
    load.pods = {pod};
    travelPlanAgrees(sim, load, planPods(sim, load), "nothing to load");
    load.pawns = pawns;
    const TravelPlan plan = planPods(sim, load);
    CHECK(plan.ok());
    CHECK(plan.capacityKg == doctest::Approx(150.0));
    CHECK(plan.massKg > 50.0);
    const Entity heavy = sim.things().spawn("Steel", cellOf(sim.things().registry().get<Position>(pawns[0])), 75);
    const Entity heavier = sim.things().spawn("Steel", travelPlanOpen(sim, pawns[0]), 75);
    const Entity heaviest = sim.things().spawn("Steel", travelPlanOpen(sim, pawns[0]), 75);
    load.items = {heavy, heavier, heaviest};
    travelPlanAgrees(sim, load, planPods(sim, load), "too heavy");
    load.items.clear();
    CHECK(podBoardProblem(sim, pawns[0]).empty());
    sim.submit(load);
    Event ready;
    TRAVEL_REQUIRE(travelPlanStepUntil(sim, EventType::PodsReady, 3 * 3600, &ready));

    const World& w = *sim.world();
    int far = -1;
    int near = -1;
    for (int t = 0; t < w.tileCount(); ++t) {
        const int d = sim.pods().distance(w.startTile(), t);
        if (w.canVisit(t) && w.tile(t).settlement == kNoSettlement) {
            far = far < 0 && d >= 12 ? t : far;
            near = near < 0 && d >= 1 && d <= 6 ? t : near;
        }
    }
    TRAVEL_REQUIRE(far >= 0);
    TRAVEL_REQUIRE(near >= 0);
    PodCommand launch;
    launch.action = "Launch";
    launch.group = ready.count;
    launch.tile = far;
    launch.arrival = "Caravan";
    const TravelPlan tooFar = planPods(sim, launch);
    CHECK(tooFar.fuelNeeded > tooFar.fuelHave);
    CHECK(tooFar.fuelHave == doctest::Approx(20.0));
    travelPlanAgrees(sim, launch, tooFar, "out of range");
    launch.tile = near;
    launch.arrival = "Land";
    travelPlanAgrees(sim, launch, planPods(sim, launch), "a map a caravan has been to");
    launch.arrival = "Gift";
    travelPlanAgrees(sim, launch, planPods(sim, launch), "only a settlement takes a gift");
    launch.arrival = "Caravan";
    const TravelPlan go = planPods(sim, launch);
    CHECK(go.ok());
    CHECK(go.seconds > 0.0);
    sim.submit(launch);
    TRAVEL_REQUIRE(travelPlanStepUntil(sim, EventType::PodsLaunched, 2));
    CHECK(sim.pods().flights().front().seconds == doctest::Approx(go.seconds));
    Event arrived;
    TRAVEL_REQUIRE(travelPlanStepUntil(sim, EventType::PodsArrived, 2 * 3600, &arrived));
    CHECK(arrived.message == "caravan");
    launch.group = 99;
    travelPlanAgrees(sim, launch, planPods(sim, launch), "no such pod group");
}

TEST_CASE("Travel plan: a shuttle trip shows who goes and needs a pilot beside it") {
    Sim sim(travelPlanSettings(), travelPlanDefs());
    sim.stepMany(5);
    const std::vector<Entity> pawns = travelPlanPawns(sim, 3);
    TRAVEL_REQUIRE(pawns.size() >= 2);
    const int tile = travelPlanTile(sim, false);
    TRAVEL_REQUIRE(tile >= 0);
    const Position at = sim.things().registry().get<Position>(pawns[0]);
    AircraftCommand spawn;
    spawn.action = AircraftAction::Spawn;
    spawn.def = "Shuttle_Flyer";
    spawn.x = at.x + 2.0f;
    spawn.y = at.y;
    sim.submit(spawn);
    sim.step();
    TRAVEL_REQUIRE(sim.aircraft().all().size() == 1);
    AircraftCommand travel;
    travel.action = AircraftAction::Travel;
    travel.id = sim.aircraft().all().front().id;
    travel.tile = tile;
    travelPlanAgrees(sim, travel, planShuttle(sim, travel), "has to be at the controls");
    travel.pawn = pawns[0];
    travel.tile = sim.world()->startTile();
    travelPlanAgrees(sim, travel, planShuttle(sim, travel), "on that tile already");
    travel.tile = tile;
    const TravelPlan plan = planShuttle(sim, travel);
    CAPTURE(plan.problem);
    TRAVEL_REQUIRE(plan.ok());
    CHECK(plan.seconds > 0.0);
    // The window sends both at once: the pilot climbs in and it takes off.
    AircraftCommand mount;
    mount.action = AircraftAction::Mount;
    mount.id = travel.id;
    mount.pawn = pawns[0];
    sim.submit(mount);
    const uint64_t go = sim.submit(travel);
    sim.step();
    CHECK(travelPlanRefusal(sim, go).empty());
    TRAVEL_REQUIRE(sim.shuttleTrips().size() == 1);
    CHECK(static_cast<int>(sim.shuttleTrips().front().pawns.size()) + 1 == plan.people);
    travelPlanAgrees(sim, travel, planShuttle(sim, travel), "on a trip already");
    TRAVEL_REQUIRE(travelPlanStepUntil(sim, EventType::ShuttleLanded, 20000));
    TRAVEL_REQUIRE(sim.otherMap(tile) != nullptr);
}
