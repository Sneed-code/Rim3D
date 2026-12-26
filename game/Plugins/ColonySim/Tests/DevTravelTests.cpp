// Developer options for looking round the world (sneed 2026-12-22, docs/design/dev-travel.md): instant travel to any tile and
// home, "can't be hurt" and "nobody turns hostile".
#include "ColonySim/Animals.h"
#include "ColonySim/Colonist.h"
#include "ColonySim/Combat.h"
#include "ColonySim/Commands.h"
#include "ColonySim/Defs.h"
#include "ColonySim/Fighters.h"
#include "ColonySim/Health.h"
#include "ColonySim/Needs.h"
#include "ColonySim/OtherMaps.h"
#include "ColonySim/Raids.h"
#include "ColonySim/Replay.h"
#include "ColonySim/Save.h"
#include "ColonySim/Sim.h"
#include "ColonySim/Sites.h"
#include "ColonySim/Things.h"
#include "ColonySim/Trade.h"
#include "ColonySim/World.h"

#include <doctest.h>

#include <algorithm>
#include <memory>
#include <string>
#include <vector>

using namespace colony;

#define DEV_REQUIRE(...)       \
    do {                       \
        const bool devOk = static_cast<bool>(__VA_ARGS__); \
        CHECK(devOk);          \
        if (!devOk) {          \
            return;            \
        }                      \
    } while (0)

namespace {

std::shared_ptr<const DefDatabase> devDefs() {
    static std::shared_ptr<const DefDatabase> defs = [] {
        auto db = std::make_shared<DefDatabase>();
        std::vector<std::string> errors;
        DefDatabase::loadDirectory(COLONY_DATA_DIR, *db, errors);
        return std::shared_ptr<const DefDatabase>(db);
    }();
    return defs;
}

SimSettings devSettings() {
    SimSettings s;
    s.seed = 42;
    s.mapSize = 64;
    s.scenario = "Crashlanded";
    s.world.enabled = true;
    return s;
}

void devOrder(Sim& sim, GodModeAction action, const std::string& tile = std::string()) {
    GodModeCommand c;
    c.action = action;
    c.recipe = tile;
    sim.submit(c);
    sim.step();
}

std::string devWhy(const Sim& sim) {
    for (const Event& e : sim.events()) {
        if (e.type == EventType::CommandFailed) {
            return e.message;
        }
    }
    return std::string();
}

Entity devHero(const Sim& sim) {
    for (const auto [e, c] : sim.things().registry().view<const Colonist>().each()) {
        if (c.protagonist && sim.things().spawned(e)) {
            return e;
        }
    }
    return kNoEntity;
}

// The nearest settlement by tile number whose faction is (or isn't) the colony's enemy and has fighters.
int devSettlement(const Sim& sim, bool hostile) {
    for (const WorldSettlement& s : sim.world()->settlements()) {
        if (sim.trade().hostile(s.faction) == hostile && sim.defs().find("Factions", s.faction)->count("pawnKinds") > 0 &&
            sim.world()->canVisit(s.tile)) {
            return s.tile;
        }
    }
    return -1;
}

int devEmptyTile(const Sim& sim) {
    const World& w = *sim.world();
    for (int d = 0; d < 8; ++d) {
        const int tile = w.neighbour(w.startTile(), d);
        if (tile >= 0 && w.canVisit(tile) && w.tile(tile).settlement == kNoSettlement) {
            return tile;
        }
    }
    return -1;
}

const Visit* devTown(const Sim& map) {
    for (const Visit& v : map.trade().state().visits) {
        if (v.kind == VisitKind::Settlement) {
            return &v;
        }
    }
    return nullptr;
}

}  // namespace

TEST_CASE("Dev travel: at once to a town, on to another tile and home to the same spot, steered all the way") {
    Sim sim(devSettings(), devDefs());
    sim.stepMany(5);
    const Entity hero = devHero(sim);
    DEV_REQUIRE(hero != kNoEntity);
    sim.submit(ControlPawnCommand{hero});
    sim.step();
    const std::string name = sim.colonistOf(hero)->firstName;
    const CellPos left = cellOf(sim.things().registry().get<Position>(hero));
    const int town = devSettlement(sim, false);
    const int wild = devEmptyTile(sim);
    DEV_REQUIRE(town >= 0);
    DEV_REQUIRE(wild >= 0);

    devOrder(sim, GodModeAction::Travel, std::to_string(town));
    CHECK(devWhy(sim) == "");
    CHECK(devHero(sim) == kNoEntity);
    const Sim* there = sim.otherMap(town);
    DEV_REQUIRE(there != nullptr);
    const Entity away = devHero(*there);
    DEV_REQUIRE(away != kNoEntity);
    CHECK(there->colonistOf(away)->firstName == name);
    CHECK(there->controlledPawn() == away);  // third person goes straight on
    const Visit* visit = devTown(*there);
    DEV_REQUIRE(visit != nullptr);
    const CellPos at = cellOf(there->things().registry().get<Position>(away));
    CHECK(std::abs(at.x - visit->spot.x) <= 3);
    CHECK(std::abs(at.y - visit->spot.y) <= 3);

    // On from there: the town is dropped a while later, nobody of the colony being left in it.
    devOrder(sim, GodModeAction::Travel, std::to_string(wild));
    CHECK(devWhy(sim) == "");
    DEV_REQUIRE(sim.otherMap(wild) != nullptr);
    CHECK(devHero(*sim.otherMap(wild)) != kNoEntity);
    CHECK(sim.otherMap(town) != nullptr);
    sim.stepMany(DevOptions::kDropSteps + 2);
    CHECK(sim.otherMap(town) == nullptr);
    CHECK(sim.otherMap(wild) != nullptr);

    // It survives a save there, and both games go home alike.
    SaveLoadResult loaded = loadSim(saveSim(sim), devDefs());
    INFO(loaded.error);
    DEV_REQUIRE(loaded.sim != nullptr);
    CHECK(loaded.sim->stateHash() == sim.stateHash());
    for (Sim* game : {&sim, loaded.sim.get()}) {
        devOrder(*game, GodModeAction::Travel, std::to_string(game->world()->startTile()));
        CHECK(devWhy(*game) == "");
        CHECK(devHero(*game) == hero);  // the same colonist, in its own place
        CHECK(game->controlledPawn() == hero);
        const CellPos back = cellOf(game->things().registry().get<Position>(hero));
        CHECK(std::abs(back.x - left.x) <= 2);
        CHECK(std::abs(back.y - left.y) <= 2);
        game->stepMany(DevOptions::kDropSteps + 2);
        CHECK(game->otherMaps().empty());
        CHECK_FALSE(game->devOptions().any());
    }
    CHECK(loaded.sim->stateHash() == sim.stateHash());
}

TEST_CASE("A map with a quest's place on it is kept after dev travel leaves it") {
    Sim sim(devSettings(), devDefs());
    sim.stepMany(5);
    const Entity hero = devHero(sim);
    DEV_REQUIRE(hero != kNoEntity);
    sim.submit(ControlPawnCommand{hero});
    sim.step();
    const int wild = devEmptyTile(sim);
    DEV_REQUIRE(wild >= 0);
    SiteAsk ask;
    ask.key = "test:kept";
    ask.kind = "HiddenLab";
    ask.tile = wild;
    std::string error;
    const bool asked = sim.askSite(ask, error);
    INFO(error);
    DEV_REQUIRE(asked);

    devOrder(sim, GodModeAction::Travel, std::to_string(wild));
    CHECK(devWhy(sim) == "");
    DEV_REQUIRE(sim.otherMap(wild) != nullptr);
    const bool built = !sim.otherMap(wild)->sites().sites().empty();
    DEV_REQUIRE(built);
    devOrder(sim, GodModeAction::Travel, std::to_string(sim.world()->startTile()));
    CHECK(devWhy(sim) == "");
    sim.stepMany(DevOptions::kDropSteps + 2);
    CHECK(sim.otherMap(wild) != nullptr);
}

TEST_CASE("Dev travel is refused for no tile, sea, the same tile and a game with no world") {
    Sim sim(devSettings(), devDefs());
    sim.step();
    const int home = sim.world()->startTile();
    int sea = -1;
    for (int i = 0; i < sim.world()->tileCount() && sea < 0; ++i) {
        sea = sim.world()->canVisit(i) ? -1 : i;
    }
    for (const std::string& tile : {std::string("99999999"), std::string("-1"), std::string("x"), std::string(), std::to_string(sea), std::to_string(home)}) {
        devOrder(sim, GodModeAction::Travel, tile);
        INFO(tile);
        CHECK(devWhy(sim) != "");
        CHECK(devHero(sim) != kNoEntity);
    }
    CHECK(sim.otherMaps().empty());
    Sim flat(SimSettings{7, 48, 0, 0, true}, devDefs());
    devOrder(flat, GodModeAction::Travel, "3");
    CHECK(devWhy(flat) != "");
}

TEST_CASE("Can't be hurt: the main pawn takes no wound, sickness or death, others still do; off ends it") {
    Sim sim(devSettings(), devDefs());
    sim.stepMany(5);
    const Entity hero = devHero(sim);
    Entity other = kNoEntity;
    for (const auto [e, c, pos] : sim.things().registry().view<const Colonist, const Position>().each()) {
        other = c.protagonist ? other : e;
    }
    DEV_REQUIRE(hero != kNoEntity);
    DEV_REQUIRE(other != kNoEntity);
    const auto hurt = [&](Entity pawn) {
        DamagePawnCommand d;
        d.pawn = pawn;
        d.damageType = "Bullet";
        d.amount = 12.0f;
        sim.submit(d);
        sim.step();
    };
    hurt(hero);
    CHECK_FALSE(sim.things().registry().get<Health>(hero).injuries.empty());
    devOrder(sim, GodModeAction::SafeOn);
    CHECK(sim.things().registry().get<Health>(hero).injuries.empty());  // made well when it goes on
    for (int i = 0; i < 40; ++i) {
        hurt(hero);
    }
    CHECK(sim.things().registry().get<Health>(hero).injuries.empty());
    CHECK_FALSE(sim.health().contract(hero, sim.health().diseaseId("Flu")));
    CHECK_FALSE(sim.health().kill(hero, DeathCause::Starvation));
    sim.things().registry().get<Needs>(hero).malnutrition = 1.0f;
    sim.stepMany(3);
    CHECK_FALSE(sim.health().incapacitated(hero));
    CHECK(sim.things().registry().get<Needs>(hero).malnutrition < 0.01f);
    hurt(other);
    CHECK_FALSE(sim.things().registry().get<Health>(other).injuries.empty());
    // It goes along to another map.
    const int wild = devEmptyTile(sim);
    devOrder(sim, GodModeAction::Travel, std::to_string(wild));
    Sim* map = sim.otherMap(wild);
    DEV_REQUIRE(map != nullptr);
    CHECK_FALSE(map->health().kill(devHero(*map), DeathCause::BloodLoss));
    devOrder(sim, GodModeAction::SafeOff);
    CHECK(map->health().kill(devHero(*map), DeathCause::BloodLoss));
}

TEST_CASE("Nobody turns hostile: an enemy town receives you, raids don't come and raiders on the map leave without a shot") {
    Sim sim(devSettings(), devDefs());
    sim.stepMany(5);
    const int enemy = devSettlement(sim, true);
    DEV_REQUIRE(enemy >= 0);
    const std::string faction = sim.world()->settlements()[static_cast<size_t>(sim.world()->tile(enemy).settlement)].faction;
    // A raid is on when the option goes on.
    sim.submit(StartRaidCommand{"Pirate", 300.0f, 3});
    sim.step();
    DEV_REQUIRE(!sim.raids().state().squads.empty());
    devOrder(sim, GodModeAction::PeaceOn);
    CHECK_FALSE(sim.trade().hostile(faction));
    int shots = 0;
    for (int i = 0; i < 6000 && !sim.raids().state().squads.empty(); ++i) {
        sim.step();
        for (const auto projectile : sim.things().registry().view<const Projectile>()) {
            (void)projectile;
            ++shots;
        }
    }
    CHECK(shots == 0);
    CHECK(sim.raids().state().squads.empty());
    CHECK_FALSE(sim.raids().state().alarm);
    sim.submit(StartRaidCommand{"Pirate", 300.0f, 3});
    sim.step();
    CHECK(devWhy(sim) != "");

    // The enemy's town: its people go about as in any other, and stay calm while you stand among them.
    devOrder(sim, GodModeAction::Travel, std::to_string(enemy));
    CHECK(devWhy(sim) == "");
    Sim* town = sim.otherMap(enemy);
    DEV_REQUIRE(town != nullptr);
    DEV_REQUIRE(devTown(*town) != nullptr);
    CHECK(devTown(*town)->phase == VisitPhase::Staying);
    sim.stepMany(900);
    CHECK(town->things().registry().get<Health>(devHero(*town)).injuries.empty());
    CHECK(devTown(*town)->phase == VisitPhase::Staying);
    // Off again: they are the enemy they were.
    devOrder(sim, GodModeAction::PeaceOff);
    sim.stepMany(16);  // visits are looked at every 15 steps
    CHECK(sim.trade().hostile(faction));
    CHECK(devTown(*town)->phase == VisitPhase::Defending);
    // And on once more in the middle of it: they stop.
    devOrder(sim, GodModeAction::SafeOn);
    sim.stepMany(120);
    devOrder(sim, GodModeAction::PeaceOn);
    for (const auto [e, f] : town->things().registry().view<const Fighter>().each()) {
        (void)e;
        CHECK(f.target == kNoEntity);
    }
    sim.stepMany(60);
    for (const auto [e, f] : town->things().registry().view<const Fighter>().each()) {
        (void)e;
        CHECK(f.known.empty());
    }
}

TEST_CASE("Nobody turns hostile: a manhunting animal lets go") {
    Sim sim(devSettings(), devDefs());
    sim.stepMany(5);
    const Entity hero = devHero(sim);
    DEV_REQUIRE(hero != kNoEntity);
    const CellPos at = cellOf(sim.things().registry().get<Position>(hero));
    Entity beast = kNoEntity;
    for (int r = 6; r < 20 && beast == kNoEntity; ++r) {
        for (const CellPos c : {CellPos{at.x + r, at.y, 0}, CellPos{at.x - r, at.y, 0}, CellPos{at.x, at.y + r, 0}, CellPos{at.x, at.y - r, 0}}) {
            if (beast == kNoEntity && sim.map().inBounds(c) && sim.map().walkable(c)) {
                beast = sim.things().spawn("TimberWolf", c);
            }
        }
    }
    DEV_REQUIRE(beast != kNoEntity);
    sim.stepMany(5);
    DEV_REQUIRE(sim.animals().enrage(beast, AnimalTemper::Manhunter, hero));
    devOrder(sim, GodModeAction::PeaceOn);
    sim.stepMany(120);
    CHECK_FALSE(sim.animals().hostile(beast));
    CHECK_FALSE(sim.animals().enrage(beast, AnimalTemper::Manhunter, hero));
}

TEST_CASE("Weapons god mode gave go along on dev travel and are still taken back by turning it off") {
    Sim sim(devSettings(), devDefs());
    sim.stepMany(5);
    devOrder(sim, GodModeAction::On);
    const size_t gifts = sim.godModeState().gifts.size();
    DEV_REQUIRE(gifts > 0);
    const int wild = devEmptyTile(sim);
    devOrder(sim, GodModeAction::Travel, std::to_string(wild));
    const Sim* map = sim.otherMap(wild);
    DEV_REQUIRE(map != nullptr);
    CHECK(map->godModeState().gifts.size() == gifts);
    CHECK(sim.godModeState().gifts.empty());
    devOrder(sim, GodModeAction::Travel, std::to_string(sim.world()->startTile()));
    CHECK(sim.godModeState().gifts.size() == gifts);
    devOrder(sim, GodModeAction::Off);
    CHECK(sim.godModeState().gifts.empty());
    CHECK(sim.things().registry().view<const GodGift>().empty());
}

TEST_CASE("Dev travel commands replay to the same game") {
    Sim sim(devSettings(), devDefs());
    sim.stepMany(5);
    devOrder(sim, GodModeAction::SafeOn);
    devOrder(sim, GodModeAction::PeaceOn);
    devOrder(sim, GodModeAction::Travel, std::to_string(devEmptyTile(sim)));
    sim.stepMany(50);
    for (const GodModeAction action : {GodModeAction::SafeOn, GodModeAction::PeaceOff, GodModeAction::Travel}) {
        Command back;
        std::string error;
        CHECK(commandFromText(commandToText(GodModeCommand{action, kNoEntity, kNoEntity, "12"}), back, error));
        const GodModeCommand* c = std::get_if<GodModeCommand>(&back);
        DEV_REQUIRE(c != nullptr);
        CHECK(c->action == action);
        CHECK(c->recipe == "12");
    }
    Sim again(devSettings(), devDefs());
    again.stepMany(5);
    for (const LoggedCommand& logged : sim.commandLog()) {
        while (again.time().steps + 1 < logged.step) {
            again.step();
        }
        again.submit(logged.command);
        again.step();
    }
    while (again.time().steps < sim.time().steps) {
        again.step();
    }
    CHECK(again.stateHash() == sim.stateHash());
}
