// Every command the gun tiles and the Defence window send (docs/design/defence-screen.md), and every reason they can be
// refused: the window's dry runs (checkMan, checkAim, checkRole, checkShelter) give the command's own words.
#include "ColonySim/Artillery.h"
#include "ColonySim/Colonist.h"
#include "ColonySim/Commands.h"
#include "ColonySim/Defs.h"
#include "ColonySim/Fighters.h"
#include "ColonySim/Fuel.h"
#include "ColonySim/Jobs.h"
#include "ColonySim/Map.h"
#include "ColonySim/Raids.h"
#include "ColonySim/Rooms.h"
#include "ColonySim/Sim.h"
#include "ColonySim/Snapshot.h"
#include "ColonySim/Things.h"

#include <doctest.h>

#include "TestPlants.h"

#include <cmath>
#include <memory>
#include <string>
#include <vector>

using namespace colony;

#define DEFPANEL_REQUIRE(cond)          \
    do {                                \
        const bool defPanelOk = (cond); \
        CHECK(defPanelOk);              \
        if (!defPanelOk) {              \
            return;                     \
        }                               \
    } while (false)

namespace {

std::shared_ptr<const DefDatabase> defPanelDefs() {
    static std::shared_ptr<const DefDatabase> db;
    if (db == nullptr) {
        auto loaded = std::make_shared<DefDatabase>();
        std::vector<std::string> errors;
        DefDatabase::loadDirectory(COLONY_DATA_DIR, *loaded, errors);
        db = loaded;
    }
    return db;
}

std::unique_ptr<Sim> defPanelSim() {
    SimSettings settings;
    settings.seed = 41;
    settings.mapSize = 160;
    settings.flatMap = true;
    return withoutPlants(std::make_unique<Sim>(settings, defPanelDefs()));
}

Entity defPanelColonist(Sim& sim, CellPos cell) {
    const Entity pawn = sim.things().spawn("Human", cell);
    Colonist c;
    c.skills.push_back(SkillRecord{"Shooting", 8});
    sim.things().registry().emplace<Colonist>(pawn, c);
    sim.jobs().addWorker(pawn, {}, false);
    return pawn;
}

// What the command came back with: empty when it was taken.
template <typename C>
std::string defPanelSend(Sim& sim, const C& command) {
    const uint64_t id = sim.submit(command);
    sim.step();
    for (const Event& e : sim.events()) {
        if (e.type == EventType::CommandFailed && e.command == id) {
            return e.message.empty() ? std::string("refused without a word") : e.message;
        }
    }
    return std::string();
}

// The dry run says no, in words with `part` in them, and the command says the same.
void defPanelMan(Sim& sim, Entity gun, Entity pawn, const char* part) {
    std::string error;
    CHECK_FALSE(sim.artillery().checkMan(gun, pawn, error));
    CAPTURE(error);
    CHECK(error.find(part) != std::string::npos);
    CHECK(defPanelSend(sim, ArtilleryCommand{"Man", gun, pawn, kNoEntity, 0.0f, 0.0f}) == error);
}

void defPanelAim(Sim& sim, Entity gun, Entity target, float x, float y, const char* part) {
    std::string error;
    CHECK_FALSE(sim.artillery().checkAim(gun, target, x, y, error));
    CAPTURE(error);
    CHECK(error.find(part) != std::string::npos);
    CHECK(defPanelSend(sim, ArtilleryCommand{"Aim", gun, kNoEntity, target, x, y}) == error);
}

void defPanelRole(Sim& sim, Entity pawn, DefenseRole role, bool hasSpot, CellPos spot, const char* part) {
    std::string error;
    CHECK_FALSE(sim.raids().checkRole(pawn, role, hasSpot, spot, error));
    CAPTURE(error);
    CHECK(error.find(part) != std::string::npos);
    CHECK(defPanelSend(sim, SetDefenseRoleCommand{pawn, static_cast<uint8_t>(role), hasSpot, spot}) == error);
}

}  // namespace

TEST_CASE("Defence panel: man, aim, hold fire, stop: one shell lands round the picked point, and the gun says why it is quiet") {
    auto sim = defPanelSim();
    const Entity mortar = sim->things().spawn("Turret_Mortar", CellPos{20, 20, 0});
    const Entity gunner = defPanelColonist(*sim, CellPos{12, 12, 0});
    sim->step();
    const ArtillerySystem& guns = sim->artillery();
    CHECK(guns.whyQuiet(mortar).find("it has no ") == 0);
    CHECK(sim->jobs().fuel().add(mortar, 1) == 1);
    CHECK(guns.whyQuiet(mortar) == "nobody mans it");

    // Drafted when the player picks it: the order to man the gun lets it go.
    CHECK(defPanelSend(*sim, DraftCommand{gunner, true}).empty());
    std::string error;
    CHECK(guns.checkMan(mortar, gunner, error));
    CHECK(defPanelSend(*sim, ArtilleryCommand{"Man", mortar, gunner, kNoEntity, 0.0f, 0.0f}).empty());
    CHECK(guns.whyQuiet(mortar) == "its crew is on the way");
    CHECK(defPanelSend(*sim, ArtilleryCommand{"HoldFire", mortar, kNoEntity, kNoEntity, 0.0f, 0.0f}).empty());
    sim->stepMany(120);
    DEFPANEL_REQUIRE(guns.manned(mortar));
    CHECK(guns.whyQuiet(mortar) == "it holds its fire");

    const float ax = 101.5f;
    const float ay = 21.5f;
    CHECK(guns.checkAim(mortar, kNoEntity, ax, ay, error));
    CHECK(defPanelSend(*sim, ArtilleryCommand{"Aim", mortar, kNoEntity, kNoEntity, ax, ay}).empty());
    CHECK(defPanelSend(*sim, ArtilleryCommand{"FireAtWill", mortar, kNoEntity, kNoEntity, 0.0f, 0.0f}).empty());
    CHECK(guns.whyQuiet(mortar).empty());
    const float circle = guns.missRadius(mortar, gunner);  // what the panel draws
    bool landed = false;
    for (int i = 0; i < 600 && !landed; ++i) {
        sim->step();
        for (const Event& e : sim->events()) {
            if (e.type == EventType::Explosion) {
                landed = true;
                CHECK(std::hypot(e.x - ax, e.y - ay) <= circle + 0.01f);
            }
        }
    }
    CHECK(landed);
    CHECK(guns.shotsFired() == 1);
    // Clearing the aim leaves it to pick for itself; stopping sends the crew away.
    CHECK(defPanelSend(*sim, ArtilleryCommand{"ClearAim", mortar, kNoEntity, kNoEntity, 0.0f, 0.0f}).empty());
    CHECK_FALSE(sim->things().registry().get<Artillery>(mortar).hasAim);
    CHECK(defPanelSend(*sim, ArtilleryCommand{"StopManning", mortar, kNoEntity, kNoEntity, 0.0f, 0.0f}).empty());
    CHECK_FALSE(guns.manned(mortar));
    CHECK(guns.whyQuiet(mortar).find("it has no ") == 0);  // fired its only shell
    // Nobody to send away any more, and a wall is no gun.
    CHECK_FALSE(defPanelSend(*sim, ArtilleryCommand{"StopManning", mortar, kNoEntity, kNoEntity, 0.0f, 0.0f}).empty());
    const Entity wall = sim->things().spawn("Wall", CellPos{5, 5, 0});
    for (const char* action : {"HoldFire", "FireAtWill", "ClearAim", "StopManning"}) {
        CHECK(defPanelSend(*sim, ArtilleryCommand{action, wall, kNoEntity, kNoEntity, 0.0f, 0.0f}) == "that isn't a mortar or rocket launcher");
    }
}

TEST_CASE("Defence panel: every refusal of Man and Aim is said beforehand in the command's words") {
    auto sim = defPanelSim();
    const Entity mortar = sim->things().spawn("Turret_Mortar", CellPos{20, 20, 0});
    const Entity wall = sim->things().spawn("Wall", CellPos{5, 5, 0});
    const Entity gunner = defPanelColonist(*sim, CellPos{12, 12, 0});
    const Entity gentle = defPanelColonist(*sim, CellPos{12, 14, 0});
    sim->things().registry().get<Colonist>(gentle).disabledWorkTags = {"Violent"};
    const Entity raider = sim->things().spawn("Human", CellPos{80, 80, 0});
    sim->submit(SetFactionCommand{raider, 2});
    sim->step();
    defPanelMan(*sim, wall, gunner, "isn't a mortar");
    defPanelMan(*sim, mortar, kNoEntity, "only a colonist");
    defPanelMan(*sim, mortar, raider, "only a colonist");
    defPanelMan(*sim, mortar, gentle, "incapable of violence");

    defPanelAim(*sim, wall, kNoEntity, 90.0f, 90.0f, "isn't a mortar");
    defPanelAim(*sim, mortar, kNoEntity, 30.0f, 21.0f, "too close");
    defPanelAim(*sim, mortar, kNoEntity, 500.0f, 21.0f, "off the map");
    defPanelAim(*sim, mortar, wall, 0.0f, 0.0f, "isn't a living pawn");
    const_cast<Map&>(sim->map()).setThickRoof(CellPos{100, 100, 0}, true);
    defPanelAim(*sim, mortar, kNoEntity, 100.5f, 100.5f, "under a mountain's roof");
    // Called up by the alarm: let go like a drafted one. Fighting for its own reasons: not the player's to order.
    entt::registry& reg = sim->things().registry();
    Fighter runaway;
    runaway.defending = true;
    reg.emplace_or_replace<Fighter>(gunner, runaway);
    std::string error;
    CHECK(sim->artillery().checkMan(mortar, gunner, error));
    reg.get<Fighter>(gunner).defending = false;
    CHECK_FALSE(sim->artillery().checkMan(mortar, gunner, error));
    CHECK(error == "the pawn is fighting: undraft it first");
    reg.remove<Fighter>(gunner);
    CHECK(sim->artillery().checkAim(mortar, raider, 0.0f, 0.0f, error));
    CHECK(defPanelSend(*sim, ArtilleryCommand{"Aim", mortar, kNoEntity, raider, 0.0f, 0.0f}).empty());
    CHECK(sim->things().registry().get<Artillery>(mortar).aimPawn == raider);
}

TEST_CASE("Defence panel: roles, posts and the shelter, taken and refused in the same words") {
    auto sim = defPanelSim();
    const Entity ash = defPanelColonist(*sim, CellPos{60, 60, 0});
    const Entity raider = sim->things().spawn("Human", CellPos{90, 90, 0});
    sim->submit(SetFactionCommand{raider, 2});
    for (int y = 70; y <= 76; ++y) {
        for (int x = 70; x <= 76; ++x) {
            if (x == 70 || y == 70 || x == 76 || y == 76) {
                sim->things().spawn(x == 70 && y == 73 ? "Door" : "Wall", CellPos{x, y, 0});
            }
        }
    }
    sim->step();
    const CellPos inside{73, 73, 0};
    const CellPos post{62, 60, 0};
    std::string error;
    for (const DefenseRole role : {DefenseRole::Shelter, DefenseRole::KeepWorking, DefenseRole::Medic, DefenseRole::Firefighter, DefenseRole::Defender}) {
        if (sim->raids().checkRole(ash, role, false, CellPos{}, error)) {
            CHECK(defPanelSend(*sim, SetDefenseRoleCommand{ash, static_cast<uint8_t>(role), false, CellPos{}}).empty());
            CHECK(sim->raids().roleOf(ash) == role);
        } else {
            CHECK(defPanelSend(*sim, SetDefenseRoleCommand{ash, static_cast<uint8_t>(role), false, CellPos{}}) == error);
        }
    }
    CHECK(sim->raids().roleOf(ash) == DefenseRole::Defender);
    // A post, moved and taken away.
    CHECK(defPanelSend(*sim, SetDefenseRoleCommand{ash, 0, true, post}).empty());
    CHECK(sim->things().registry().get<DefensePlan>(ash).hasSpot);
    CHECK(sim->things().registry().get<DefensePlan>(ash).spot == post);
    CHECK(defPanelSend(*sim, SetDefenseRoleCommand{ash, 0, false, CellPos{}}).empty());
    CHECK_FALSE(sim->things().registry().get<DefensePlan>(ash).hasSpot);

    defPanelRole(*sim, raider, DefenseRole::Defender, false, CellPos{}, "isn't one of the colony's");
    defPanelRole(*sim, ash, static_cast<DefenseRole>(9), false, CellPos{}, "no such");
    defPanelRole(*sim, ash, DefenseRole::Shelter, true, post, "only a Defender");
    defPanelRole(*sim, ash, DefenseRole::Defender, true, CellPos{70, 71, 0}, "nobody can stand there");
    WorkSettings& work = sim->things().registry().get<WorkSettings>(ash);
    for (WorkPriority& entry : work.entries) {
        entry.disabled = true;
    }
    defPanelRole(*sim, ash, DefenseRole::Medic, false, CellPos{}, "it can't do Doctor work");
    defPanelRole(*sim, ash, DefenseRole::Firefighter, false, CellPos{}, "it can't do Firefighter work");

    // The shelter: a room, not the open; cleared once, not twice.
    CHECK_FALSE(sim->raids().checkShelter(post, error));
    CHECK(defPanelSend(*sim, MarkShelterCommand{post, false}) == error);
    DEFPANEL_REQUIRE(sim->rooms().indoors(inside));
    CHECK(sim->raids().checkShelter(inside, error));
    CHECK(defPanelSend(*sim, MarkShelterCommand{inside, false}).empty());
    CHECK(sim->raids().state().hasShelter);
    CHECK(sim->raids().state().shelter == inside);
    CHECK(defPanelSend(*sim, MarkShelterCommand{CellPos{}, true}).empty());
    CHECK_FALSE(sim->raids().state().hasShelter);
    CHECK(defPanelSend(*sim, MarkShelterCommand{CellPos{}, true}) == "no shelter is marked");
}
