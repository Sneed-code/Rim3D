// The colony's own starship (sneed 2026-12-23, docs/design/starship.md): built section by section at a dock, warmed up under
// siege, flown by hand with its guns, up to orbit, down again and away to another star.
#include "ColonySim/Aircraft.h"
#include "ColonySim/Bills.h"
#include "ColonySim/Blueprints.h"
#include "ColonySim/Clock.h"
#include "ColonySim/Colonist.h"
#include "ColonySim/Commands.h"
#include "ColonySim/Defs.h"
#include "ColonySim/Events.h"
#include "ColonySim/Jobs.h"
#include "ColonySim/Map.h"
#include "ColonySim/Raids.h"
#include "ColonySim/Regions.h"
#include "ColonySim/Replay.h"
#include "ColonySim/Save.h"
#include "ColonySim/ShipDeck.h"
#include "ColonySim/Sim.h"
#include "ColonySim/Snapshot.h"
#include "ColonySim/StarPorts.h"
#include "ColonySim/Starship.h"
#include "ColonySim/Things.h"
#include "ColonySim/World.h"

#include <doctest.h>

#include <algorithm>
#include <cmath>
#include <fstream>
#include <memory>
#include <sstream>
#include <string>
#include <vector>

using namespace colony;

#define HULL_REQUIRE(...)                                   \
    do {                                                    \
        const bool hullOk = static_cast<bool>(__VA_ARGS__); \
        CHECK_MESSAGE(hullOk, #__VA_ARGS__);                \
        if (!hullOk) {                                      \
            return;                                         \
        }                                                   \
    } while (0)

namespace {

std::shared_ptr<const DefDatabase> hullDefs() {
    static const std::shared_ptr<const DefDatabase> defs = [] {
        auto db = std::make_shared<DefDatabase>();
        std::vector<std::string> errors;
        DefDatabase::loadDirectory(COLONY_DATA_DIR, *db, errors);
        return std::shared_ptr<const DefDatabase>(db);
    }();
    return defs;
}

constexpr const char* kHullSections[] = {"Starship_Frame", "Starship_Reactor", "Starship_Engines", "Starship_Plating", "Starship_Inside", "Starship_Computer", "Starship_Drive"};

// A flat map with a dock of 9 x `rows` slabs from (30, 40) and its crane south of it.
struct HullYard {
    std::unique_ptr<Sim> sim;
    Entity crane = kNoEntity;

    explicit HullYard(int rows = 4, bool world = false) {
        SimSettings settings{11, 192, 0, 0, true};
        settings.world.enabled = world;
        sim = std::make_unique<Sim>(settings, hullDefs());
        for (int x = 0; x < 9; ++x) {
            for (int y = 0; y < rows; ++y) {
                sim->things().spawn("StarshipDockSlab", CellPos{30 + x * 8, 40 + y * 8, 0});
            }
        }
        crane = sim->things().spawn("StarshipCrane", CellPos{60, 34, 0});
    }
    StarshipState& state() { return sim->starship().state(); }
    bool work(const char* name, std::string& why) {
        const Recipe* recipe = sim->jobs().bills().recipe(sim->defs().idOf("Recipes", name));
        if (recipe == nullptr) {
            why = "no recipe";
            return false;
        }
        return sim->starship().finish(crane, *recipe, why);
    }
    void build() {
        std::string why;
        for (const char* name : kHullSections) {
            while (work(name, why)) {
            }
        }
    }
    const Aircraft* ship() const { return sim->aircraft().find(sim->starship().state().craft); }
    Entity person(CellPos cell) {
        const Entity pawn = sim->things().spawn("Human", cell);
        sim->things().registry().emplace<Colonist>(pawn);
        sim->jobs().addWorker(pawn);
        return pawn;
    }
    // Sends a command and steps once; empty when it was done, else why not.
    std::string order(Command command) {
        const uint64_t id = sim->submit(std::move(command));
        sim->step();
        for (const Event& e : sim->events()) {
            if (e.type == EventType::CommandFailed && e.command == id) {
                return e.message.empty() ? "failed" : e.message;
            }
        }
        return std::string();
    }
    std::string mount(Entity pawn) {
        AircraftCommand c;
        c.action = AircraftAction::Mount;
        c.id = state().craft;
        c.pawn = pawn;
        return order(c);
    }
    // Whole, warm and full, with `pilot` at the controls and the ship off the ground.
    bool fly(Entity& pilot) {
        build();
        state().stage = StarshipStage::Ready;
        state().fuel = 3000.0f;
        sim->step();
        pilot = person(CellPos{31, 56, 0});  // at the ramp: the nose points east
        sim->submit(ControlPawnCommand{pilot});
        sim->step();
        if (!mount(pilot).empty()) {
            return false;
        }
        for (int i = 0; i < 1500 && ship()->phase != AircraftPhase::Flying; ++i) {
            sim->step();
        }
        return ship()->phase == AircraftPhase::Flying;
    }
    bool until(const char* what, int limit) {
        for (int i = 0; i < limit; ++i) {
            sim->step();
            for (const Event& e : sim->events()) {
                if (e.type == EventType::StarshipChanged && e.message == what) {
                    return true;
                }
            }
        }
        return false;
    }
};

}  // namespace

TEST_CASE("Starship: the data hangs together") {
    const HullYard yard;
    const StarshipSystem& ship = yard.sim->starship();
    CHECK(ship.rules().sections.size() == 7);
    CHECK(ship.battery().gunCount() == 7);
    HULL_REQUIRE(ship.craftDef().valid());
    CHECK(yard.sim->aircraft().spec(ship.craftDef()) != nullptr);
    CHECK(yard.sim->aircraft().spec(ship.craftDef())->passengers == 19);
    // Every section has a recipe at the crane, and every recipe its section.
    size_t made = 0;
    for (const DefId id : yard.sim->defs().idsOfKind("Recipes")) {
        const Recipe* recipe = yard.sim->jobs().bills().recipe(id);
        if (recipe != nullptr && !recipe->starshipSection.empty()) {
            CHECK(ship.sectionIndex(recipe->starshipSection) >= 0);
            ++made;
        }
    }
    CHECK(made == ship.rules().sections.size());
    CHECK(ship.rules().warmUpDays == doctest::Approx(15.0));
    std::ifstream in(std::string(COLONY_DATA_DIR) + "/blueprints/StarshipDock.json", std::ios::binary);
    std::stringstream text;
    text << in.rdbuf();
    SavedBlueprint plan;
    std::string error;
    const bool planRead = blueprintFromJson(text.str(), plan, error);
    INFO(error);
    CHECK(planRead);
    CHECK(plan.parts.size() == 37);
}

TEST_CASE("Starship: built section by section, in order, and the last one makes it a ship") {
    HullYard yard;
    HULL_REQUIRE(yard.crane != kNoEntity);
    std::string why;
    CHECK_FALSE(yard.work("Starship_Plating", why));  // nothing to put plates on
    CHECK(yard.state().stage == StarshipStage::None);
    HULL_REQUIRE(yard.work("Starship_Frame", why));
    CHECK(yard.state().stage == StarshipStage::Building);
    CHECK(yard.state().dockX == doctest::Approx(66.0f));
    CHECK(yard.state().dockY == doctest::Approx(56.0f));
    CHECK_FALSE(yard.work("Starship_Reactor", why));
    CHECK(why.find("keel and frame") != std::string::npos);
    StarPad pad;
    CHECK_FALSE(yard.sim->starPorts().freePadNear(66.0f, 56.0f, 0.0f, pad));  // nobody lands on it
    yard.build();
    CHECK(yard.state().stage == StarshipStage::Cold);
    HULL_REQUIRE(yard.ship() != nullptr);
    CHECK(yard.ship()->phase == AircraftPhase::Parked);
    CHECK_FALSE(yard.work("Starship_Frame", why));  // only one
    CHECK(yard.sim->raids().state().squads.size() >= 1);  // word got round
    // It doesn't fly cold.
    const Entity pilot = yard.person(CellPos{31, 56, 0});
    yard.sim->step();
    CHECK(yard.mount(pilot).find("reactor") != std::string::npos);
    // Fuel goes in at the dock, up to the brim.
    int loads = 0;
    while (yard.work("Starship_Fuel", why)) {
        ++loads;
    }
    CHECK(loads == 10);
    Snapshot snap;
    yard.sim->writeSnapshot(snap);
    CHECK(snap.starship.stage == static_cast<uint8_t>(StarshipStage::Cold));
    CHECK(snap.starship.sections.size() == 7);
    CHECK(snap.starship.sections[0].done == snap.starship.sections[0].units);
}

TEST_CASE("Starship: a small dock won't do") {
    HullYard yard(2);
    std::string why;
    CHECK_FALSE(yard.work("Starship_Frame", why));
    CHECK(why.find("too small") != std::string::npos);
}

TEST_CASE("Starship: fifteen days of siege while the reactor warms up, the last raid the biggest") {
    HullYard yard;
    CHECK_FALSE(yard.order(StarshipCommand{"StartReactor"}).empty());
    yard.build();
    CHECK(yard.order(StarshipCommand{"StartReactor"}).empty());
    CHECK(yard.state().stage == StarshipStage::WarmingUp);
    CHECK_FALSE(yard.order(StarshipCommand{"StartReactor"}).empty());
    CHECK(yard.sim->starship().warmUpLeft() > 14 * kSecondsPerDay);
    yard.state().nextWave = yard.sim->time().seconds;
    yard.sim->step();
    yard.sim->step();
    CHECK(yard.state().waves == 1);
    yard.state().startedAt -= 15 * kSecondsPerDay - 6 * kSecondsPerHour;  // six hours to go
    HULL_REQUIRE(yard.until("last siege", 3));
    CHECK(yard.state().waves == 2);
    CHECK(yard.order(StarshipCommand{"FinishWarmUp"}).empty());
    yard.sim->step();
    CHECK(yard.state().stage == StarshipStage::Ready);
}

TEST_CASE("Starship: flown by hand, it burns fuel, shoots raiders and only lands where it fits") {
    HullYard yard;
    Entity pilot = kNoEntity;
    HULL_REQUIRE(yard.fly(pilot));
    const float fuel = yard.state().fuel;
    // Up and forward.
    PilotCommand hand;
    hand.pawn = pilot;
    hand.fx = 1.0f;
    hand.up = 1.0f;
    for (int i = 0; i < 300; ++i) {
        hand.fx = i < 150 ? 1.0f : i < 240 ? -1.0f : 0.0f;  // and stopped again, over the map
        hand.up = i < 150 ? 1.0f : 0.0f;
        yard.sim->submit(hand);
        yard.sim->step();
    }
    CHECK(yard.ship()->x > 70.0f);
    CHECK(yard.ship()->x < 190.0f);
    CHECK(yard.ship()->z > yard.sim->map().heightAt(yard.ship()->x, yard.ship()->y) + 12.0f);
    CHECK(yard.state().fuel < fuel);
    // Its own guns take on whoever attacks.
    CHECK(yard.order(StartRaidCommand{"Pirate", 400.0f, 1}).empty());
    const auto raiders = [&] {
        size_t n = 0;
        for (const Squad& squad : yard.sim->raids().state().squads) {
            n += squad.members.size();
        }
        return n;
    };
    const size_t before = raiders();
    HULL_REQUIRE(before > 0);
    CHECK(yard.order(StarshipCommand{"HoldFire"}).empty());
    yard.sim->stepMany(10);
    const uint64_t held = yard.sim->starshipVolleys();
    yard.sim->stepMany(100);
    CHECK(yard.sim->starshipVolleys() == held);
    yard.sim->submit(StarshipCommand{"FireAtWill"});
    yard.sim->stepMany(900);
    CHECK(yard.sim->starshipVolleys() > held);
    // The roof gun waits for the pilot's trigger.
    const ShipGunState& roof = yard.sim->starship().battery().state(0);
    CHECK_FALSE(roof.hasTarget);
    PilotCommand shoot;
    shoot.pawn = pilot;
    shoot.fire = true;
    shoot.hasAim = true;
    shoot.aimX = yard.ship()->x + 160.0f * std::cos(yard.ship()->yaw);
    shoot.aimY = yard.ship()->y + 160.0f * std::sin(yard.ship()->yaw);
    shoot.aimZ = yard.ship()->z + 25.0f;  // the roof gun looks up, not down past the bow
    for (int i = 0; i < 5; ++i) {
        yard.sim->submit(shoot);
        yard.sim->step();
    }
    CHECK(yard.sim->starship().battery().state(0).hasTarget);
    // Over the crane there is no room: a building stands there.
    CHECK_FALSE(yard.sim->roomToLand(62.0f, 36.0f, 0.0f, 70.0f, 28.0f));
    CHECK(yard.sim->roomToLand(66.0f, 56.0f, 0.0f, 70.0f, 28.0f));
    CHECK_FALSE(yard.sim->roomToLand(10.0f, 100.0f, 0.0f, 70.0f, 28.0f));  // over the edge
    float x = 0.0f;
    float y = 0.0f;
    float yaw = 0.0f;
    CHECK(yard.sim->findRoomToLand(62.0f, 36.0f, 70.0f, 28.0f, x, y, yaw));
    CHECK(yard.sim->roomToLand(x, y, yaw, 70.0f, 28.0f));
}

TEST_CASE("Starship: shot to rags it limps down, and is mended before it flies again") {
    HullYard yard;
    Entity pilot = kNoEntity;
    HULL_REQUIRE(yard.fly(pilot));
    yard.sim->aircraft().damage(yard.state().craft, 1.0e9f, kNoEntity);
    HULL_REQUIRE(yard.ship() != nullptr);
    CHECK(yard.ship()->hp >= 1.0f);
    for (int i = 0; i < 6000 && yard.ship()->phase != AircraftPhase::Parked; ++i) {
        yard.sim->step();
    }
    CHECK(yard.ship()->phase == AircraftPhase::Parked);
    CHECK(yard.sim->aircraft().ridden(pilot) == nullptr);
    CHECK(yard.sim->starship().groundedWhy(0.0f).find("hull") != std::string::npos);
    std::string why;
    HULL_REQUIRE(yard.sim->starship().canWork(yard.crane, *yard.sim->jobs().bills().recipe(yard.sim->defs().idOf("Recipes", "Starship_Mend")), &why));
    for (int i = 0; i < 4; ++i) {
        CHECK(yard.work("Starship_Mend", why));
    }
    yard.sim->step();
    CHECK(yard.sim->starship().groundedWhy(yard.ship()->hp / 40000.0f).empty());
}

TEST_CASE("Starship: up to orbit with whoever is near, saved there, down again, and at last to another star") {
    HullYard yard(4, true);
    std::string failed = yard.order(StarshipCommand{"ToOrbit"});
    CHECK_FALSE(failed.empty());
    yard.build();
    const Entity mate = yard.person(CellPos{60, 50, 0});
    const Entity stays = yard.person(CellPos{150, 150, 0});
    Entity pilot = kNoEntity;
    yard.state().stage = StarshipStage::Ready;
    yard.state().fuel = 3000.0f;
    yard.sim->step();
    pilot = yard.person(CellPos{31, 56, 0});
    yard.sim->submit(ControlPawnCommand{pilot});
    yard.sim->step();
    HULL_REQUIRE(yard.mount(pilot).empty());  // still on the ground: whoever stands near climbs in
    CHECK_FALSE(yard.order(StarshipCommand{"Jump"}).empty());  // not from down here
    const float fuel = yard.state().fuel;
    failed = yard.order(StarshipCommand{"ToOrbit"});
    INFO(failed);
    HULL_REQUIRE(failed.empty());
    CHECK(yard.state().fuel < fuel - 890.0f);
    CHECK_FALSE(yard.sim->things().spawned(mate));
    HULL_REQUIRE(yard.until("in orbit", 3000));
    CHECK(yard.state().orbit);
    CHECK(yard.sim->aircraft().all().empty());
    CHECK_FALSE(yard.sim->things().spawned(pilot));
    yard.sim->stepMany(50);
    {
        SaveLoadResult loaded = loadSim(saveSim(*yard.sim), hullDefs());
        INFO(loaded.error);
        HULL_REQUIRE(loaded.sim != nullptr);
        CHECK(loaded.sim->stateHash() == yard.sim->stateHash());
        CHECK(loaded.sim->starship().state().orbit);
        loaded.sim->stepMany(20);
        yard.sim->stepMany(20);
        CHECK(loaded.sim->stateHash() == yard.sim->stateHash());
    }
    // Down again, on its own dock.
    failed = yard.order(StarshipCommand{"Land", -1});
    INFO(failed);
    HULL_REQUIRE(failed.empty());
    for (int i = 0; i < 9000 && !(yard.ship() != nullptr && yard.ship()->phase == AircraftPhase::Parked); ++i) {
        yard.sim->step();
    }
    HULL_REQUIRE(yard.ship() != nullptr);
    CHECK(yard.ship()->phase == AircraftPhase::Parked);
    CHECK(std::hypot(yard.ship()->x - 66.0f, yard.ship()->y - 56.0f) < 1.0f);
    CHECK(yard.sim->things().spawned(pilot));
    CHECK(yard.sim->things().spawned(mate));
    // Up once more, and gone.
    HULL_REQUIRE(yard.sim->things().spawned(pilot));
    Position& at = yard.sim->things().registry().get<Position>(pilot);
    at.x = 31.5f;
    at.y = 56.5f;
    yard.state().fuel = 3000.0f;
    yard.sim->submit(ControlPawnCommand{pilot});
    yard.sim->step();
    failed = yard.mount(pilot);
    INFO(failed);
    HULL_REQUIRE(failed.empty());
    for (int i = 0; i < 1500 && yard.ship()->phase != AircraftPhase::Flying; ++i) {
        yard.sim->step();
    }
    failed = yard.order(StarshipCommand{"ToOrbit"});
    INFO(failed);
    HULL_REQUIRE(failed.empty());
    HULL_REQUIRE(yard.until("in orbit", 3000));
    CHECK(yard.order(StarshipCommand{"Jump"}).empty());
    CHECK(yard.state().stage == StarshipStage::Jumped);
    CHECK(yard.state().escaped >= 1);
    CHECK_FALSE(yard.sim->things().exists(pilot));
    CHECK(yard.sim->things().exists(stays));  // the colony carries on
    CHECK(yard.sim->shuttleTrips().empty());
    yard.sim->stepMany(200);
}

TEST_CASE("Starship: a fight in the air saves and loads to the same game") {
    HullYard yard;
    Entity pilot = kNoEntity;
    HULL_REQUIRE(yard.fly(pilot));
    yard.sim->submit(StartRaidCommand{"Pirate", 400.0f, 1});
    yard.sim->stepMany(700);
    SaveLoadResult loaded = loadSim(saveSim(*yard.sim), hullDefs());
    INFO(loaded.error);
    HULL_REQUIRE(loaded.sim != nullptr);
    CHECK(loaded.sim->stateHash() == yard.sim->stateHash());
    loaded.sim->stepMany(200);
    yard.sim->stepMany(200);
    CHECK(loaded.sim->stateHash() == yard.sim->stateHash());
}

TEST_CASE("Starship: its inside is three heights of deck, every room to be walked into") {
    MapSettings settings;
    settings.width = shipDeckMapSize(*hullDefs(), kStarshipDeck);
    settings.height = settings.width;
    settings.flat = true;
    HULL_REQUIRE(settings.width > 0);
    Map map(settings);
    ShipDeck deck;
    std::string error;
    const bool stamped = stampShipDeck(*hullDefs(), map, deck, error, kStarshipDeck);
    INFO(error);
    HULL_REQUIRE(stamped);
    CHECK(deck.rooms.size() == 10);
    CHECK(deck.doors.size() == 10);
    CHECK(deck.posts.empty());
    CHECK(deck.rooms.front().role == "hold");
    CHECK(deck.rooms.back().role == "bridge");
    for (const ShipDeckRoom& room : deck.rooms) {
        INFO(room.name);
        int open = 0;
        for (int y = room.rect.minY; y < room.rect.minY + room.rect.sizeY; ++y) {
            for (int x = room.rect.minX; x < room.rect.minX + room.rect.sizeX; ++x) {
                open += map.walkable(CellPos{x, y, 0}) && map.regions().canReach(deck.arrival, CellPos{x, y, 0}) ? 1 : 0;
            }
        }
        CHECK(open * 4 > room.rect.sizeX * room.rect.sizeY);
    }
    const auto height = [&](size_t room) {
        const CellRect& r = deck.rooms[room].rect;
        return map.heightAt(static_cast<float>(r.minX) + static_cast<float>(r.sizeX) * 0.5f, static_cast<float>(r.minY) + static_cast<float>(r.sizeY) * 0.5f);
    };
    CHECK(height(0) == doctest::Approx(0.0f));
    CHECK(height(deck.rooms.size() - 1) == doctest::Approx(4.65f));
    CHECK(height(4) == doctest::Approx(3.4f));
}

TEST_CASE("Starship: up the ramp, about inside, saved there, out again, and away with whoever is aboard") {
    HullYard yard(4, true);
    const Entity walker = yard.person(CellPos{29, 56, 0});
    const Entity far = yard.person(CellPos{150, 150, 0});
    StarshipCommand board{"Board"};
    board.pawn = walker;
    CHECK_FALSE(yard.order(board).empty());  // there is no ship yet
    yard.build();
    yard.sim->submit(ControlPawnCommand{walker});
    yard.sim->step();
    StarshipCommand tooFar{"Board"};
    tooFar.pawn = far;
    CHECK_FALSE(yard.order(tooFar).empty());
    std::string failed = yard.order(board);
    INFO(failed);
    HULL_REQUIRE(failed.empty());
    const int tile = starshipDeckTile(*yard.sim->world(), *hullDefs());
    HULL_REQUIRE(yard.sim->otherMap(tile) != nullptr);
    const Sim& inside = *yard.sim->otherMap(tile);
    HULL_REQUIRE(inside.shipDeck() != nullptr);
    CHECK(inside.shipDeck()->rules == kStarshipDeck);
    CHECK_FALSE(yard.sim->things().spawned(walker));  // its place is kept
    const auto aboard = [&]() {
        std::vector<Entity> out;
        for (const auto [e, colonist, pos] : yard.sim->otherMap(tile)->things().registry().view<const Colonist, const Position>().each()) {
            (void)colonist;
            (void)pos;
            out.push_back(e);
        }
        return out;
    };
    HULL_REQUIRE(aboard().size() == 1);
    yard.sim->stepMany(200);
    {
        SaveLoadResult loaded = loadSim(saveSim(*yard.sim), hullDefs());
        INFO(loaded.error);
        HULL_REQUIRE(loaded.sim != nullptr);
        CHECK(loaded.sim->stateHash() == yard.sim->stateHash());
        loaded.sim->stepMany(20);
        yard.sim->stepMany(20);
        CHECK(loaded.sim->stateHash() == yard.sim->stateHash());
    }
    StarshipCommand leave{"Leave"};
    leave.pawn = aboard().front();
    failed = yard.order(leave);
    INFO(failed);
    HULL_REQUIRE(failed.empty());
    CHECK(aboard().empty());
    HULL_REQUIRE(yard.sim->things().spawned(walker));  // back in its own place, at the foot of the ramp
    const Position& at = yard.sim->things().registry().get<Position>(walker);
    CHECK(std::hypot(at.x - 28.0f, at.y - 56.0f) < 6.0f);
    // In again, and off with the ship: up there nobody gets out.
    failed = yard.order(board);
    INFO(failed);
    HULL_REQUIRE(failed.empty());
    Entity pilot = kNoEntity;
    HULL_REQUIRE(yard.fly(pilot));
    HULL_REQUIRE(aboard().size() == 1);
    leave.pawn = aboard().front();
    CHECK_FALSE(yard.order(leave).empty());
    failed = yard.order(StarshipCommand{"ToOrbit"});
    INFO(failed);
    HULL_REQUIRE(failed.empty());
    HULL_REQUIRE(yard.until("in orbit", 3000));
    CHECK(yard.order(StarshipCommand{"Jump"}).empty());
    CHECK(yard.state().escaped == 2);
    CHECK(aboard().empty());
    CHECK_FALSE(yard.sim->things().exists(walker));
    yard.sim->stepMany(100);
}
