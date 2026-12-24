// Executions of people on the ground (sneed 2026-12-24, docs/design/executions.md).
#include "ColonySim/BodyMotion.h"
#include "ColonySim/Colonist.h"
#include "ColonySim/Combat.h"
#include "ColonySim/Commands.h"
#include "ColonySim/Defs.h"
#include "ColonySim/Events.h"
#include "ColonySim/ExecutionFit.h"
#include "ColonySim/Executions.h"
#include "ColonySim/Fighters.h"
#include "ColonySim/Health.h"
#include "ColonySim/Jobs.h"
#include "ColonySim/Mood.h"
#include "ColonySim/Movement.h"
#include "ColonySim/Random.h"
#include "ColonySim/Save.h"
#include "ColonySim/Sim.h"
#include "ColonySim/Snapshot.h"
#include "ColonySim/Sound.h"
#include "ColonySim/Things.h"

#include <doctest.h>

#include <algorithm>
#include <cmath>
#include <memory>
#include <string>
#include <vector>

using namespace colony;

#define DOWNEX_REQUIRE(...)                                   \
    do {                                                    \
        const bool downExOk = static_cast<bool>(__VA_ARGS__); \
        CHECK_MESSAGE(downExOk, #__VA_ARGS__);                \
        if (!downExOk) {                                      \
            return;                                         \
        }                                                   \
    } while (0)

namespace {

std::shared_ptr<const DefDatabase> downExDefs() {
    static const std::shared_ptr<const DefDatabase> defs = [] {
        auto db = std::make_shared<DefDatabase>();
        std::vector<std::string> errors;
        DefDatabase::loadDirectory(COLONY_DATA_DIR, *db, errors);
        return std::shared_ptr<const DefDatabase>(db);
    }();
    return defs;
}

constexpr FactionId kDownExFoes = 77;

Entity downExPawn(Sim& sim, CellPos cell, FactionId side, int age = 30) {
    const Entity pawn = sim.things().spawn("Human", cell);
    Colonist who;
    who.age = age;
    sim.things().registry().emplace<Colonist>(pawn, who);
    std::string error;
    sim.fighters().setFaction(pawn, side, error);
    return pawn;
}

Entity downExPlayer(Sim& sim, CellPos cell) {
    const Entity pawn = sim.things().spawn("Human", cell);
    sim.things().registry().emplace<Colonist>(pawn);
    sim.jobs().addWorker(pawn);
    sim.submit(ControlPawnCommand{pawn});
    return pawn;
}

void downExBruise(Sim& sim, Entity pawn, bool down = true) {
    Rng rng(5);
    const std::vector<std::string> labels = sim.health().partLabels(sim.things().registry().get<Thing>(pawn).def);
    for (const char* part : {"torso", "left leg", "right leg", "left arm"}) {
        const auto it = std::find(labels.begin(), labels.end(), part);
        if (down || std::string(part) == "left arm") {
            sim.health().applyDamage(pawn, sim.health().damageTypeId("Blunt"), std::string(part) == "left leg" ? 60.0f : down ? 20.0f : 30.0f,
                                     static_cast<int>(it - labels.begin()), rng);
        }
    }
}

bool downExArm(Sim& sim, Entity pawn, const char* weapon) {
    return sim.combat().equip(pawn, sim.things().make(sim.defs().idOf("Things", weapon)));
}

struct DownExSeen {
    std::vector<std::string> cues;
    bool has(const char* cue) const { return std::find(cues.begin(), cues.end(), cue) != cues.end(); }
};

// Steps until the killer is done or `most` steps have gone; the furthest either body went in one step.
float downExRun(Sim& sim, Entity killer, Entity victim, int most, DownExSeen& seen) {
    const entt::registry& reg = sim.things().registry();
    float jump = 0.0f;
    for (int i = 0; i < most; ++i) {
        const Position k = reg.get<Position>(killer);
        const Position v = reg.get<Position>(victim);
        sim.step();
        for (const Event& e : sim.events()) {
            if (e.type == EventType::Execution && e.thing == killer) {
                seen.cues.push_back(e.message);
            }
        }
        if (reg.valid(killer) && reg.valid(victim)) {
            const Position& k2 = reg.get<Position>(killer);
            const Position& v2 = reg.get<Position>(victim);
            jump = std::max({jump, std::hypot(k2.x - k.x, k2.y - k.y), std::hypot(v2.x - v.x, v2.y - v.y)});
        }
        if (sim.executions().of(killer) == nullptr && i > 2) {
            break;
        }
    }
    return jump;
}

}  // namespace

TEST_CASE("Executions: every melee weapon, bare hands and guns have a quick and a long move, new ones by how they are held") {
    const ExecutionRules rules = executionRulesFrom(*downExDefs());
    DOWNEX_REQUIRE(rules.enabled);
    const auto kind = [&](const char* weapon, bool gun = false) {
        const Def* def = downExDefs()->find("Things", weapon);
        const int k = def != nullptr ? rules.kindOf(def, gun) : -2;
        return k >= 0 ? rules.kinds[static_cast<size_t>(k)].name : std::string("none");
    };
    CHECK(kind("Melee_Knife") == "Slash");
    CHECK(kind("Melee_Gladius") == "Slash");
    CHECK(kind("Melee_Plasmasword") == "Slash");
    CHECK(kind("Melee_ConcordCleaver") == "Slash");
    CHECK(kind("Melee_Longsword") == "TwoSlash");
    CHECK(kind("Melee_Monosword") == "TwoSlash");
    CHECK(kind("Melee_Mace") == "Blunt");
    CHECK(kind("Melee_Club") == "Blunt");
    CHECK(kind("Melee_Warhammer") == "TwoBlunt");
    CHECK(kind("Melee_Zeushammer") == "TwoBlunt");
    CHECK(kind("Melee_ConcordHammer") == "TwoBlunt");
    CHECK(kind("Melee_Spear") == "Spear");
    CHECK(kind("Melee_Ikwa") == "Spear");
    CHECK(kind("Gun_Pila", true) == "Spear");
    CHECK(kind("Melee_Axe") == "Axe");
    CHECK(kind("Melee_BreachAxe") == "TwoAxe");
    CHECK(kind("Gun_Revolver", true) == "Pistol");
    CHECK(kind("Gun_BoltActionRifle", true) == "Gun");
    CHECK(rules.fists >= 0);
    for (const ExecutionKind& k : rules.kinds) {
        CHECK_MESSAGE(k.quick >= 0, k.name);
        CHECK_MESSAGE(k.slow >= 0, k.name);
    }
    for (const ExecutionMove& m : rules.moves) {
        CHECK_MESSAGE(m.motion.valid(), m.name);
        CHECK_MESSAGE(std::count_if(m.beats.begin(), m.beats.end(), [](const ExecutionBeat& b) { return b.kill; }) == 1, m.name);
        CHECK_MESSAGE(m.killer.size() >= 2, m.name);
    }
}

TEST_CASE("Executions: a tap is quick, holding is long; the victim dies, and neither body ever jumps") {
    for (const char* weapon : {"Melee_Knife", "Melee_Longsword", "Melee_Mace", "Melee_Zeushammer", "Melee_Spear", "Melee_Axe", "Melee_BreachAxe", "Gun_Revolver", ""}) {
        for (const ExecuteMode mode : {ExecuteMode::Quick, ExecuteMode::Long}) {
            CAPTURE(weapon);
            CAPTURE(static_cast<int>(mode));
            Sim sim(SimSettings{7, 64, 0, 0, true}, downExDefs());
            const Entity me = downExPlayer(sim, {30, 30, 0});
            const Entity foe = downExPawn(sim, {31, 30, 0}, kDownExFoes);
            downExBruise(sim, foe);
            sim.step();
            DOWNEX_REQUIRE(sim.things().registry().get<Health>(foe).downed);
            if (*weapon != '\0') {
                DOWNEX_REQUIRE(downExArm(sim, me, weapon));
            }
            sim.step();
            Snapshot snap;
            sim.writeSnapshot(snap);
            CHECK(snap.find(me)->executable == foe);
            sim.submit(ExecuteCommand{me, kNoEntity, mode});
            DownExSeen seen;
            const float jump = downExRun(sim, me, foe, 900, seen);
            CHECK(seen.has("begin"));
            CHECK(seen.has("done"));
            CHECK(sim.things().registry().get<Health>(foe).dead);
            CHECK(jump < 0.12f);
            CHECK(seen.has("sever") == (mode == ExecuteMode::Long && *weapon != '\0' && std::string(weapon) != "Melee_Mace" && std::string(weapon) != "Melee_Zeushammer" &&
                                        std::string(weapon) != "Melee_Spear" && std::string(weapon) != "Gun_Revolver"));
        }
    }
}

TEST_CASE("Executions: nobody under eighteen, no friends, nobody on their feet, no prisoners of age unknown") {
    Sim sim(SimSettings{7, 64, 0, 0, true}, downExDefs());
    const Entity me = downExPlayer(sim, {30, 30, 0});
    const Entity young = downExPawn(sim, {31, 30, 0}, kDownExFoes, 17);
    const Entity friendly = downExPawn(sim, {30, 31, 0}, kPlayerFaction);
    const Entity standing = downExPawn(sim, {29, 30, 0}, kDownExFoes);
    const Entity unknown = downExPawn(sim, {30, 29, 0}, kDownExFoes);
    downExBruise(sim, young);
    downExBruise(sim, friendly);
    downExBruise(sim, unknown);
    sim.things().registry().remove<Colonist>(unknown);
    sim.step();
    std::string error;
    for (const Entity e : {young, friendly, standing, unknown}) {
        CHECK_FALSE(sim.executions().begin(me, e, false, error));
        CHECK_FALSE(sim.executions().begin(me, e, true, error));
    }
    CHECK(sim.executions().executable(me) == kNoEntity);
    // Nor may someone young do it.
    sim.things().registry().get<Colonist>(me).age = 16;
    const Entity grown = downExPawn(sim, {31, 31, 0}, kDownExFoes);
    downExBruise(sim, grown);
    sim.step();
    CHECK_FALSE(sim.executions().begin(me, grown, false, error));
    sim.things().registry().get<Colonist>(me).age = 30;
    CHECK(sim.executions().begin(me, grown, false, error));
}

TEST_CASE("Executions: someone only stunned must have a part at half or less") {
    Sim sim(SimSettings{7, 64, 0, 0, true}, downExDefs());
    const Entity me = downExPlayer(sim, {30, 30, 0});
    const Entity foe = downExPawn(sim, {31, 30, 0}, kDownExFoes);
    sim.step();
    sim.things().registry().emplace_or_replace<Stunned>(foe, Stunned{60});
    std::string error;
    CHECK_FALSE(sim.executions().begin(me, foe, false, error));
    downExBruise(sim, foe, false);
    DOWNEX_REQUIRE(!sim.things().registry().get<Health>(foe).downed);
    CHECK_MESSAGE(sim.executions().begin(me, foe, false, error), error);
    DownExSeen seen;
    downExRun(sim, me, foe, 600, seen);
    CHECK(sim.things().registry().get<Health>(foe).dead);
}

TEST_CASE("Executions: a hit breaks it off and both are free again; Stop does too") {
    Sim sim(SimSettings{7, 64, 0, 0, true}, downExDefs());
    const Entity me = downExPlayer(sim, {30, 30, 0});
    const Entity foe = downExPawn(sim, {31, 30, 0}, kDownExFoes);
    downExBruise(sim, foe);
    DOWNEX_REQUIRE(downExArm(sim, me, "Melee_Spear"));
    sim.step();
    sim.submit(ExecuteCommand{me, foe, ExecuteMode::Long});
    for (int i = 0; i < 40; ++i) {
        sim.step();
    }
    DOWNEX_REQUIRE(sim.executions().of(me) != nullptr);
    Rng rng(3);
    sim.health().applyDamage(me, sim.health().damageTypeId("Cut"), 4.0f, 0, rng);
    sim.step();
    CHECK(sim.executions().of(me) == nullptr);
    CHECK_FALSE(sim.executions().busy(foe));
    CHECK_FALSE(sim.things().registry().get<Health>(foe).dead);
    for (int i = 0; i < 6; ++i) {
        sim.step();
    }
    CHECK_FALSE(sim.things().registry().all_of<Stunned>(me));
    sim.submit(ExecuteCommand{me, foe, ExecuteMode::Quick});
    sim.step();
    DOWNEX_REQUIRE(sim.executions().of(me) != nullptr);
    sim.submit(ExecuteCommand{me, kNoEntity, ExecuteMode::Stop});
    sim.step();
    CHECK(sim.executions().of(me) == nullptr);
}

TEST_CASE("Executions: beside a wall the body is dragged clear first, and nobody goes into the wall") {
    int dragged = 0;
    int done = 0;
    for (int turn = 0; turn < 8; ++turn) {
        for (const ExecuteMode mode : {ExecuteMode::Quick, ExecuteMode::Long}) {
            Sim sim(SimSettings{7, 64, 0, 0, true}, downExDefs());
            for (int x = 20; x < 40; ++x) {
                sim.things().spawn("Wall", {x, 32, 0});
            }
            const Entity me = downExPlayer(sim, {30, 30, 0});
            const Entity foe = downExPawn(sim, {30, 31, 0}, kDownExFoes);
            downExBruise(sim, foe);
            DOWNEX_REQUIRE(downExArm(sim, me, "Melee_Longsword"));
            sim.step();
            const float a = static_cast<float>(turn) * 0.7854f;
            sim.submit(BodyLiesCommand{foe, std::cos(a), std::sin(a), false});
            sim.submit(ExecuteCommand{me, foe, mode});
            sim.step();
            CAPTURE(turn);
            if (sim.executions().of(me) == nullptr) {
                continue;  // no room at all: it says so
            }
            DownExSeen seen;
            bool clear = true;
            for (int i = 0; i < 1200 && sim.executions().of(me) != nullptr; ++i) {
                sim.step();
                for (const Event& e : sim.events()) {
                    if (e.type == EventType::Execution) {
                        seen.cues.push_back(e.message);
                    }
                }
                const Position& p = sim.things().registry().get<Position>(me);
                const Position& q = sim.things().registry().get<Position>(foe);
                clear = clear && p.y < 31.85f && q.y < 31.95f;
            }
            CHECK(clear);
            CHECK(seen.has("done"));
            done += seen.has("done") ? 1 : 0;
            dragged += seen.has("grab") ? 1 : 0;
        }
    }
    CHECK(done >= 14);
    CHECK(dragged >= 4);
    MESSAGE("beside a wall: " << done << " of 16 done, " << dragged << " dragged clear first");
}

TEST_CASE("Executions: the AI finishes those who hurt it, slowly and gladly, and never the player's own character") {
    int kills = 0;
    int slow = 0;
    for (uint64_t seed = 1; seed <= 12; ++seed) {
        Sim sim(SimSettings{seed, 64, 0, 0, true}, downExDefs());
        const Entity foe = downExPawn(sim, {30, 30, 0}, kDownExFoes);
        const Entity victim = downExPawn(sim, {32, 30, 0}, kPlayerFaction);
        DOWNEX_REQUIRE(downExArm(sim, foe, "Melee_Gladius"));
        std::string error;
        sim.things().registry().emplace_or_replace<Fighter>(foe);
        downExBruise(sim, victim);
        sim.executions().noteHurt(foe, victim);
        for (int i = 0; i < 700; ++i) {
            sim.step();
            for (const Event& e : sim.events()) {
                if (e.type == EventType::Execution && e.message == "begin") {
                    slow += e.count & 1;
                    CHECK((e.count & 2) != 0);
                }
            }
        }
        kills += sim.things().registry().valid(victim) && sim.things().registry().get<Health>(victim).dead ? 1 : 0;
    }
    MESSAGE("of 12: " << kills << " executed, " << slow << " of them slowly");
    CHECK(kills >= 6);
    CHECK(slow >= 4);

    Sim sim(SimSettings{3, 64, 0, 0, true}, downExDefs());
    const Entity me = downExPlayer(sim, {32, 30, 0});
    sim.things().registry().get<Colonist>(me).protagonist = true;
    const Entity foe = downExPawn(sim, {30, 30, 0}, kDownExFoes);
    sim.things().registry().emplace_or_replace<Fighter>(foe);
    DOWNEX_REQUIRE(downExArm(sim, foe, "Melee_Gladius"));
    sim.step();
    downExBruise(sim, me);
    sim.executions().noteHurt(foe, me);
    for (int i = 0; i < 200; ++i) {
        sim.step();
        CHECK_FALSE(sim.executions().busy(me));
    }
}

TEST_CASE("Executions: every moment is heard, the victim begs or defies in its own voice, and a head that is gone is silent") {
    const auto played = [](const char* message, int count, SoundGender gender, bool child = false) {
        Event e;
        e.type = EventType::Execution;
        e.thing = static_cast<Entity>(3);
        e.target = static_cast<Entity>(4);
        e.message = message;
        e.count = count;
        e.def = downExDefs()->idOf("Things", "Melee_Zeushammer");
        std::vector<SoundPlay> out;
        soundForEvent(*downExDefs(), e, [](Entity) { return DefId{}; }, out, [gender](Entity) { return gender; }, {}, {},
                      [child](Entity) {
                          SoundPerson p;
                          p.child = child;
                          return p;
                      });
        return out;
    };
    const ExecutionRules rules = executionRulesFrom(*downExDefs());
    for (const ExecutionMove& m : rules.moves) {
        for (const ExecutionBeat& b : m.beats) {
            CHECK_MESSAGE(!played(b.cue.c_str(), 0, SoundGender::Unknown).empty(), m.name << " " << b.cue);
        }
    }
    const auto voices = [](const std::vector<SoundPlay>& all) {
        return std::count_if(all.begin(), all.end(), [](const SoundPlay& p) { return p.voice != SoundVoice::None; });
    };
    for (const SoundGender g : {SoundGender::Female, SoundGender::Male}) {
        CHECK(voices(played("plead", 0, g)) == 1);
        CHECK(voices(played("defy", 0, g)) == 1);
        CHECK(voices(played("stab", 4, g)) == 1);
        CHECK(voices(played("sever", 4, g)) == 0);
        CHECK(voices(played("stab", 8, g)) == 0);  // dead already
        CHECK(voices(played("plead", 0, g, true)) == 0);
    }
    const std::vector<SoundPlay> zeus = played("crush", 4, SoundGender::Male);
    CHECK(std::any_of(zeus.begin(), zeus.end(), [](const SoundPlay& p) { return p.cue == "Zeus_Execute"; }));
}

TEST_CASE("Executions: revenge lifts the mood, killing a stranger doesn't") {
    for (const bool grudge : {true, false}) {
        Sim sim(SimSettings{7, 64, 0, 0, true}, downExDefs());
        const Entity me = downExPlayer(sim, {30, 30, 0});
        const Entity foe = downExPawn(sim, {31, 30, 0}, kDownExFoes);
        sim.things().registry().emplace_or_replace<Mood>(me);
        downExBruise(sim, foe);
        if (grudge) {
            sim.executions().noteHurt(me, foe);
        }
        sim.step();
        sim.submit(ExecuteCommand{me, foe, ExecuteMode::Quick});
        DownExSeen seen;
        downExRun(sim, me, foe, 900, seen);
        CHECK(seen.has("died"));
        for (int i = 0; i < 90; ++i) {
            sim.step();
        }
        CAPTURE(grudge);
        const Mood& mood = sim.things().registry().get<Mood>(me);
        const bool glad = std::any_of(mood.memories.begin(), mood.memories.end(),
                                      [](const Memory& m) { return m.def == "TookRevenge"; });
        CHECK(glad == grudge);
    }
}

TEST_CASE("Executions: half way through, a save carries on just the same") {
    Sim sim(SimSettings{7, 64, 0, 0, true}, downExDefs());
    const Entity me = downExPlayer(sim, {30, 30, 0});
    const Entity foe = downExPawn(sim, {31, 30, 0}, kDownExFoes);
    downExBruise(sim, foe);
    DOWNEX_REQUIRE(downExArm(sim, me, "Melee_Knife"));
    sim.step();
    sim.submit(ExecuteCommand{me, foe, ExecuteMode::Long});
    for (int i = 0; i < 90; ++i) {
        sim.step();
    }
    DOWNEX_REQUIRE(sim.executions().of(me) != nullptr);
    SaveLoadResult loaded = loadSim(saveSim(sim), downExDefs());
    DOWNEX_REQUIRE(loaded.sim != nullptr);
    Sim* const again = loaded.sim.get();
    CHECK(again->stateHash() == sim.stateHash());
    for (int i = 0; i < 300; ++i) {
        sim.step();
        again->step();
    }
    CHECK(again->stateHash() == sim.stateHash());
    CHECK(again->things().registry().get<Health>(foe).dead);
    // And with the body lying there: the cause of its death is one a save knows.
    SaveLoadResult after = loadSim(saveSim(sim), downExDefs());
    CAPTURE(after.error);
    DOWNEX_REQUIRE(after.sim != nullptr);
    CHECK(after.sim->stateHash() == sim.stateHash());
}

TEST_CASE("Execution fit: a blade lands on the neck as drawn, whatever the body's size and the weapon's length") {
    const execfit::Book book = execfit::Book::read(*downExDefs());
    const execfit::Track* track = book.find("ExecTwoSlashLong");
    DOWNEX_REQUIRE(track != nullptr);
    CHECK(book.find("ExecNothing") == nullptr);
    execfit::Frame f;
    f.ahead = {1, 0, 0};
    f.right = {0, 1, 0};
    f.up = {0, 0, 1};
    for (const double neckUp : {70.0, 95.0, 120.0}) {
        for (const double reach : {70.0, 110.0, 140.0}) {
            std::vector<execfit::V3> joints(book.bones.size(), execfit::V3{-40.0, 0.0, neckUp});
            const execfit::Weapon w = execfit::weaponAt(*track, 4.46, f, joints, reach);
            CHECK(w.on);
            CHECK(w.touching > 0.9);
            double nearest = 1.0e9;
            for (int i = 0; i <= 100; ++i) {
                const double u = reach * i / 100.0;
                nearest = std::min(nearest, std::sqrt(std::pow(w.grip.x + w.way.x * u + 40.0, 2) + std::pow(w.grip.y + w.way.y * u, 2) +
                                                      std::pow(w.grip.z + w.way.z * u - neckUp, 2)));
            }
            CHECK(nearest < 14.0);
        }
    }
    // Before the swing it is nowhere near held to the body.
    const std::vector<execfit::V3> joints(book.bones.size());
    CHECK(execfit::weaponAt(*track, 3.0, f, joints, 100.0).touching == 0.0);
}
