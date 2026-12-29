// The developer menu's fights, targets and weapons, in place of the gun range and the battle on the title (sneed 2026-12-29,
// docs/design/dev-events.md "Fights and targets", docs/design/god-mode.md "Any weapon").
#include "ColonySim/Colonist.h"
#include "ColonySim/Combat.h"
#include "ColonySim/Commands.h"
#include "ColonySim/Defs.h"
#include "ColonySim/DevEvents.h"
#include "ColonySim/Explosives.h"
#include "ColonySim/Fighters.h"
#include "ColonySim/Health.h"
#include "ColonySim/Jobs.h"
#include "ColonySim/Map.h"
#include "ColonySim/Raids.h"
#include "ColonySim/Replay.h"
#include "ColonySim/Save.h"
#include "ColonySim/Sim.h"
#include "ColonySim/Things.h"

#include <doctest.h>

#include <algorithm>
#include <cmath>
#include <memory>
#include <string>
#include <vector>

using namespace colony;

#define DEVFIGHT_REQUIRE(...)                                   \
    do {                                                        \
        const bool devFightOk = static_cast<bool>(__VA_ARGS__); \
        CHECK_MESSAGE(devFightOk, #__VA_ARGS__);                \
        if (!devFightOk) {                                      \
            return;                                             \
        }                                                       \
    } while (0)

namespace {

std::shared_ptr<const DefDatabase> devFightDefs() {
    static std::shared_ptr<const DefDatabase> defs = [] {
        auto db = std::make_shared<DefDatabase>();
        std::vector<std::string> errors;
        DefDatabase::loadDirectory(COLONY_DATA_DIR, *db, errors);
        return std::shared_ptr<const DefDatabase>(db);
    }();
    return defs;
}

std::unique_ptr<Sim> devFightSim(int size = 160) {
    SimSettings s;
    s.seed = 42;
    s.mapSize = size;
    s.scenario = "Crashlanded";
    s.world.enabled = true;
    auto sim = std::make_unique<Sim>(s, devFightDefs());
    sim->step();
    return sim;
}

std::string devFightWhy(const Sim& sim) {
    for (const Event& e : sim.events()) {
        if (e.type == EventType::CommandFailed) {
            return e.message.empty() ? "failed" : e.message;
        }
    }
    return std::string();
}

std::string devFightFire(Sim& sim, const char* key, float points = 0.0f, const std::string& faction = std::string(), const std::string& way = std::string()) {
    DevEventCommand c;
    c.key = key;
    c.points = points;
    c.wish.faction = faction;
    c.wish.way = way;
    sim.submit(c);
    sim.step();
    return devFightWhy(sim);
}

std::string devFightArm(Sim& sim, const std::string& weapon) {
    GodModeCommand c;
    c.action = GodModeAction::Arm;
    c.recipe = weapon;
    sim.submit(c);
    sim.step();
    return devFightWhy(sim);
}

template <typename Mark>
std::vector<Entity> devFightMarked(const Sim& sim) {
    std::vector<Entity> out;
    for (const auto [e, thing] : sim.things().registry().view<const Thing>().each()) {
        (void)thing;
        if (sim.things().registry().all_of<Mark>(e) && sim.things().spawned(e)) {
            out.push_back(e);
        }
    }
    std::sort(out.begin(), out.end());
    return out;
}

Entity devFightHero(const Sim& sim) {
    for (const auto [e, c] : sim.things().registry().view<const Colonist>().each()) {
        if (c.protagonist) {
            return e;
        }
    }
    return kNoEntity;
}

int devFightHurt(const Sim& sim, const std::vector<Entity>& who) {
    int n = 0;
    for (const Entity e : who) {
        const Health* h = sim.things().registry().valid(e) ? sim.things().registry().try_get<Health>(e) : nullptr;
        n += h == nullptr || h->dead || !h->injuries.empty() ? 1 : 0;
    }
    return n;
}

}  // namespace

TEST_CASE("DevFights: two sides fight each other, leave the colony alone, and the winners go") {
    auto sim = devFightSim();
    CHECK(devFightFire(*sim, kDevFightSides) == "");
    const std::vector<Entity> all = devFightMarked<DevApart>(*sim);
    DEVFIGHT_REQUIRE(all.size() == 30);
    std::vector<Entity> sides[2];
    for (const Entity e : all) {
        sides[sim->fighters().factionOf(e) == sim->fighters().factionOf(all.front()) ? 0 : 1].push_back(e);
    }
    CHECK(sides[0].size() == 15);
    CHECK(sides[1].size() == 15);
    int atColony = 0;
    for (int i = 0; i < 6000 && !devFightMarked<DevApart>(*sim).empty(); ++i) {
        sim->step();
        for (const Entity e : all) {
            const Fighter* f = sim->things().registry().valid(e) ? sim->things().registry().try_get<Fighter>(e) : nullptr;
            if (f != nullptr && f->target != kNoEntity && sim->things().exists(f->target) && sim->fighters().factionOf(f->target) == kPlayerFaction) {
                ++atColony;
            }
        }
    }
    CHECK(atColony == 0);
    CHECK(devFightHurt(*sim, sides[0]) >= 5);
    CHECK(devFightHurt(*sim, sides[1]) >= 5);
    int able = 0;
    for (const Entity e : devFightMarked<DevApart>(*sim)) {
        able += sim->health().incapacitated(e) ? 0 : 1;
    }
    MESSAGE("still here and able after the fight: " << able);
    CHECK(able == 0);
    DevEventCommand clear;
    clear.action = DevEventAction::Clear;
    clear.record = 1;
    sim->submit(clear);
    sim->step();
    CHECK(devFightMarked<DevApart>(*sim).empty());
    CHECK(sim->devEventRecords().empty());
}

TEST_CASE("DevFights: sides can be chosen and counted, one people doesn't fight itself, and peace stops it") {
    auto sim = devFightSim();
    CHECK(devFightFire(*sim, kDevFightSides, 4.0f, "Concord", "Pirate") == "");
    CHECK(devFightMarked<DevApart>(*sim).size() == 8);
    CHECK(devFightFire(*sim, kDevFightSides, 4.0f, "Pirate", "Pirate") != "");
    CHECK(devFightFire(*sim, kDevFightSides, 4.0f, "", "Pirate") == "");
    CHECK(devFightMarked<DevApart>(*sim).size() == 16);
    CHECK(devFightFire(*sim, kDevFightSides, 4.0f, "NoSuchPeople") != "");
    GodModeCommand peace;
    peace.action = GodModeAction::PeaceOn;
    sim->submit(peace);
    sim->step();
    CHECK(devFightFire(*sim, kDevFightSides).find("hostile") != std::string::npos);
    CHECK(devFightFire(*sim, kDevFightTargets) == "");  // targets are no danger to anybody
}

TEST_CASE("DevFights: targets stand where they are, hurt or not, and the colony isn't alarmed") {
    for (const char* way : {"", "Bare", "Clothes", "Armour", "Machines"}) {
        CAPTURE(std::string(way));
        auto sim = devFightSim();
        CHECK(devFightFire(*sim, kDevFightTargets, 0.0f, "", way) == "");
        const std::vector<Entity> targets = devFightMarked<DevStill>(*sim);
        DEVFIGHT_REQUIRE(targets.size() == 8);
        std::vector<Position> at;
        for (const Entity e : targets) {
            at.push_back(sim->things().registry().get<Position>(e));
        }
        for (int i = 0; i < 300; ++i) {
            sim->step();
        }
        const Entity hero = devFightHero(*sim);
        CHECK(devFightArm(*sim, "Gun_AssaultRifle") == "");
        ShootCommand shot;
        shot.pawn = hero;
        const Position aim = sim->things().registry().get<Position>(targets.front());
        shot.x = aim.x;
        shot.y = aim.y;
        shot.z = sim->map().landHeight(aim.x, aim.y) + 1.2f;
        for (int i = 0; i < 600; ++i) {
            sim->submit(shot);
            sim->step();
        }
        float worst = 0.0f;
        int attacking = 0;
        for (size_t i = 0; i < targets.size(); ++i) {
            if (!sim->things().spawned(targets[i]) || sim->health().incapacitated(targets[i])) {
                continue;
            }
            const Position& p = sim->things().registry().get<Position>(targets[i]);
            worst = std::max(worst, std::hypot(p.x - at[i].x, p.y - at[i].y));
            const Fighter* f = sim->things().registry().try_get<Fighter>(targets[i]);
            attacking += f != nullptr && f->target != kNoEntity ? 1 : 0;
        }
        CHECK(worst < 0.5f);
        CHECK(attacking == 0);
        MESSAGE(std::string(way) << ": hurt " << devFightHurt(*sim, targets));
        CHECK(devFightHurt(*sim, targets) >= 1);
    }
}

// The sim half of smoke `devevents`, phases devevents_armed to devevents_sides (SmokeTestDevEvents.cpp).
TEST_CASE("DevFights: what the automatic check of the menu asks for happens") {
    auto sim = devFightSim();
    ControlPawnCommand control;
    control.pawn = devFightHero(*sim);
    sim->submit(control);
    sim->step();
    CHECK(sim->controlledPawn() == control.pawn);
    CHECK(devFightArm(*sim, "Gun_AssaultRifle") == "");
    CHECK(sim->combat().roundsLeft(control.pawn) > 0);
    CHECK(devFightFire(*sim, kDevFightTargets) == "");
    CHECK(devFightMarked<DevStill>(*sim).size() == 8);
    sim->stepMany(180);
    DevEventCommand clear;
    clear.action = DevEventAction::Clear;
    clear.record = 1;
    sim->submit(clear);
    sim->step();
    CHECK(devFightMarked<DevStill>(*sim).empty());
    CHECK(devFightFire(*sim, kDevFightSides, 0.0f, "Pirate", "Concord") == "");
    const std::vector<Entity> people = devFightMarked<DevApart>(*sim);
    CHECK(people.size() == 30);
    sim->stepMany(25 * 15);  // half as fast as real time, for a slow PC
    MESSAGE("hurt after half the time: " << devFightHurt(*sim, people));
    CHECK(devFightHurt(*sim, people) >= 5);
    clear.record = 2;
    sim->submit(clear);
    sim->step();
    CHECK(devFightMarked<DevApart>(*sim).empty());
}

TEST_CASE("DevFights: a saved game goes on just as the one it was saved from") {
    for (const char* key : {kDevFightSides, kDevFightTargets}) {
        auto sim = devFightSim();
        CHECK(devFightFire(*sim, key, 6.0f) == "");
        for (int i = 0; i < 100; ++i) {
            sim->step();
        }
        const SaveLoadResult result = loadSim(saveSim(*sim), devFightDefs());
        const std::unique_ptr<Sim>& loaded = result.sim;
        CHECK_MESSAGE(loaded != nullptr, result.error);
        DEVFIGHT_REQUIRE(loaded != nullptr);
        CHECK(devFightMarked<DevApart>(*loaded).size() == devFightMarked<DevApart>(*sim).size());
        CHECK(devFightMarked<DevStill>(*loaded).size() == devFightMarked<DevStill>(*sim).size());
        for (int i = 0; i < 300; ++i) {
            sim->step();
            loaded->step();
        }
        CHECK(loaded->stateHash() == sim->stateHash());
    }
}

TEST_CASE("Any weapon: each one comes loaded into the hands, and what was there goes in the bag") {
    auto sim = devFightSim(96);
    const Entity hero = devFightHero(*sim);
    DEVFIGHT_REQUIRE(hero != kNoEntity);
    entt::registry& reg = sim->things().registry();
    // A gun of its own first.
    const Entity own = sim->things().spawn("Gun_Revolver", cellOf(reg.get<Position>(hero)));
    std::string why;
    DEVFIGHT_REQUIRE(sim->combat().equip(hero, own, &why));
    int guns = 0;
    int launchers = 0;
    int blades = 0;
    int grenades = 0;
    for (const DefId id : sim->defs().idsOfKind("Things")) {
        const std::string name = sim->defs().get(id).defName();
        if (sim->explosives().isThrown(id)) {
            ++grenades;
            const int had = sim->explosives().count(hero, id);
            const std::string said = devFightArm(*sim, name);
            CHECK((sim->explosives().count(hero, id) > had || said.find("belt") != std::string::npos));
            continue;
        }
        if (!sim->handWeapon(id)) {
            continue;
        }
        CAPTURE(name);
        CHECK(devFightArm(*sim, name) == "");
        const Gear& gear = reg.get<Gear>(hero);
        DEVFIGHT_REQUIRE(gear.weapon != kNoEntity);
        CHECK(reg.get<Thing>(gear.weapon).def == id);
        if (sim->combat().isGun(id)) {
            ++guns;
            CHECK_FALSE(sim->combat().outOfAmmo(hero));
            CHECK((sim->combat().magazineSize(hero) <= 0 || sim->combat().roundsLeft(hero) > 0));
            launchers += sim->combat().ammoOf(id).valid() ? 1 : 0;
        } else {
            ++blades;
        }
        CHECK(reg.valid(own));
        CHECK(std::count(gear.inventory.begin(), gear.inventory.end(), own) == 1);
    }
    MESSAGE(guns << " guns, " << launchers << " of them launchers, " << blades << " blades, " << grenades << " grenades");
    CHECK(guns > 20);
    CHECK(launchers > 0);
    CHECK(blades > 5);
    CHECK(grenades > 0);
    CHECK(devFightArm(*sim, "Gun_MiniShotgun") != "");  // a machine's own
    CHECK(devFightArm(*sim, "Steel") != "");
    CHECK(devFightArm(*sim, "NoSuchThing") != "");
    // Not one of them is left lying about.
    int lying = 0;
    for (const auto [e, thing] : reg.view<const Thing>().each()) {
        (void)thing;
        lying += reg.all_of<GodGift>(e) && !reg.all_of<EquippedBy>(e) ? 1 : 0;
    }
    CHECK(lying == 0);
    const SaveLoadResult result = loadSim(saveSim(*sim), devFightDefs());
    const std::unique_ptr<Sim>& loaded = result.sim;
    CHECK_MESSAGE(loaded != nullptr, result.error);
    DEVFIGHT_REQUIRE(loaded != nullptr);
    CHECK(loaded->stateHash() == sim->stateHash());
}
