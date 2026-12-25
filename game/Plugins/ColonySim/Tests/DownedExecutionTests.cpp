// Executions of people on the ground (sneed 2026-12-24, docs/design/executions.md).
#include "ColonySim/BodyMotion.h"
#include "ColonySim/Colonist.h"
#include "ColonySim/Combat.h"
#include "ColonySim/Commands.h"
#include "ColonySim/Defs.h"
#include "ColonySim/Events.h"
#include "ColonySim/Executions.h"
#include "ColonySim/Fighters.h"
#include "ColonySim/Health.h"
#include "ColonySim/Jobs.h"
#include "ColonySim/Mood.h"
#include "ColonySim/Map.h"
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

// Struck on the head until it is out cold: it lies there and doesn't crawl.
bool downExOutCold(Sim& sim, Entity pawn) {
    Rng rng(5);
    const std::vector<std::string> labels = sim.health().partLabels(sim.things().registry().get<Thing>(pawn).def);
    const int head = static_cast<int>(std::find(labels.begin(), labels.end(), "head") - labels.begin());
    for (int i = 0; i < 60; ++i) {
        const Health& health = sim.things().registry().get<Health>(pawn);
        if (health.dead || (health.downed && health.unconscious)) {
            return !health.dead;
        }
        sim.things().registry().emplace_or_replace<Stunned>(pawn, Stunned{6});
        sim.health().applyDamage(pawn, sim.health().damageTypeId("Blunt"), 2.0f, head, rng);
        sim.step();
    }
    return false;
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

TEST_CASE("Executions: two-handed swords and spears have theirs, nothing else has yet") {
    const ExecutionRules rules = executionRulesFrom(*downExDefs());
    DOWNEX_REQUIRE(rules.enabled);
    for (const char* weapon : {"Melee_Longsword", "Melee_Monosword", "Melee_Spear"}) {
        CHECK_MESSAGE(rules.kindOf(downExDefs()->find("Things", weapon)) >= 0, std::string(weapon));
    }
    for (const char* weapon : {"Melee_Knife", "Melee_Gladius", "Melee_Mace", "Melee_Zeushammer", "Melee_Ikwa", "Melee_Axe", "Melee_BreachAxe", "Gun_Revolver", "Gun_BoltActionRifle", "Gun_Pila"}) {
        CHECK_MESSAGE(rules.kindOf(downExDefs()->find("Things", weapon)) == -1, std::string(weapon));
    }
    CHECK(rules.kindOf(nullptr) == -1);
    for (const ExecutionMove& m : rules.moves) {
        CHECK_MESSAGE(m.clip.valid(), m.name);
        CHECK_MESSAGE(std::count_if(m.beats.begin(), m.beats.end(), [](const ExecutionBeat& b) { return b.kill; }) == 1, m.name);
        CHECK_MESSAGE(m.landings.size() >= (m.ribs ? 1u : 3u), m.name);
        CHECK_MESSAGE(!m.turns.empty(), m.name);
    }
}

TEST_CASE("Executions: the killer stands where the recorded blow lands on the neck, whichever way the body lies and whether it crawls") {
    const ExecutionRules rules = executionRulesFrom(*downExDefs());
    float worst = 0.0f;
    float crawled = 0.0f;
    for (const bool crawls : {false, true}) {
        for (int turn = 0; turn < 12; ++turn) {
            CAPTURE(crawls);
            CAPTURE(turn);
            Sim sim(SimSettings{7, 64, 0, 0, true}, downExDefs());
            entt::registry& reg = sim.things().registry();
            const Entity me = downExPlayer(sim, {30, 30, 0});
            const Entity foe = downExPawn(sim, {31, 30, 0}, kDownExFoes);
            if (crawls) {
                downExBruise(sim, foe);
                sim.step();
            } else {
                DOWNEX_REQUIRE(downExOutCold(sim, foe));
            }
            DOWNEX_REQUIRE(reg.get<Health>(foe).downed);
            CHECK(reg.get<Health>(foe).crawls == crawls);
            const float a = static_cast<float>(turn) * 0.5236f;
            if (crawls) {
                reg.get<Posture>(foe).facingX = std::cos(a);
                reg.get<Posture>(foe).facingY = std::sin(a);
            } else {
                sim.submit(BodyLiesCommand{foe, std::cos(a), std::sin(a), turn % 2 == 0, 0.5f, 0.1f, 0.14f});
            }
            sim.step();
            DOWNEX_REQUIRE(downExArm(sim, me, "Melee_Longsword"));
            sim.step();
            Snapshot snap;
            sim.writeSnapshot(snap);
            CHECK(snap.find(me)->executable == foe);
            const Position began = reg.get<Position>(foe);
            sim.submit(ExecuteCommand{me, kNoEntity, turn % 3 == 0 ? ExecuteMode::Long : ExecuteMode::Quick});
            bool struck = false;
            bool played = false;
            DownExSeen seen;
            float fast = 0.0f;
            float turned = 0.0f;
            for (int i = 0; i < 400; ++i) {
                const Executioner* e = sim.executions().of(me);
                const Executioner was = e != nullptr ? *e : Executioner{};
                const Position v0 = reg.get<Position>(foe);
                const Posture f0 = reg.get<Posture>(foe);
                const Position k0 = reg.get<Position>(me);
                sim.step();
                const Position& v1 = reg.get<Position>(foe);
                const Posture& f1 = reg.get<Posture>(foe);
                const Position& k1 = reg.get<Position>(me);
                fast = std::max(fast, std::hypot(k1.x - k0.x, k1.y - k0.y));
                turned = std::max(turned, std::fabs(f0.facingX * f1.facingY - f0.facingY * f1.facingX));
                played = played || (reg.all_of<BodyMotion>(me) && reg.get<BodyMotion>(me).clip == rules.moves[0].clip);
                for (const Event& ev : sim.events()) {
                    if (ev.type != EventType::Execution) {
                        continue;
                    }
                    seen.cues.push_back(ev.message);
                    if (ev.message == "sever") {
                        struck = true;
                        crawled = std::max(crawled, std::hypot(v1.x - began.x, v1.y - began.y));
                        // Where the blade is now, by the clip, and where the neck is.
                        const ExecutionLanding* near = &rules.moves[0].landings[0];
                        for (const ExecutionLanding& l : rules.moves[0].landings) {
                            near = std::fabs(l.at - was.hit) < std::fabs(near->at - was.hit) ? &l : near;
                        }
                        const float bx = was.standX + was.faceX * near->ahead - was.faceY * near->right;
                        const float by = was.standY + was.faceY * near->ahead + was.faceX * near->right;
                        const float off = std::hypot(ev.x - bx, ev.y - by);
                        CHECK(off < 0.09f);
                        worst = std::max(worst, off);
                    }
                }
                CHECK(std::hypot(v1.x - v0.x, v1.y - v0.y) < 0.03f);
                if (sim.executions().of(me) == nullptr && i > 2) {
                    break;
                }
            }
            CHECK(struck);
            CHECK(played);
            CHECK(seen.has("begin"));
            CHECK(seen.has("swing"));
            CHECK(seen.has("done"));
            CHECK(fast < 0.12f);
            CHECK(turned < 0.03f);  // nobody spins on the spot
            CHECK(reg.get<Health>(foe).dead);
            CHECK_FALSE(reg.all_of<ExecutionVictim>(foe));
        }
    }
    MESSAGE("the blade came down " << worst << " m from the neck at worst; a crawler got " << crawled << " m further meanwhile");
    CHECK(crawled > 0.05f);
}

TEST_CASE("Executions: the spear goes in where the back is, a crawler is held from the foot on, and it dies as the spear comes out") {
    const ExecutionRules rules = executionRulesFrom(*downExDefs());
    const int kind = rules.kindOf(downExDefs()->find("Things", "Melee_Spear"));
    DOWNEX_REQUIRE(kind >= 0);
    const auto move = std::find_if(rules.moves.begin(), rules.moves.end(), [](const ExecutionMove& m) { return m.ribs; });
    DOWNEX_REQUIRE(move != rules.moves.end());
    float worst = 0.0f;
    for (const bool crawls : {false, true}) {
        for (int turn = 0; turn < 6; ++turn) {
            CAPTURE(crawls);
            CAPTURE(turn);
            Sim sim(SimSettings{7, 64, 0, 0, true}, downExDefs());
            entt::registry& reg = sim.things().registry();
            const Entity me = downExPlayer(sim, {30, 30, 0});
            const Entity foe = downExPawn(sim, {31, 30, 0}, kDownExFoes);
            const float a = static_cast<float>(turn) * 1.0472f;
            if (crawls) {
                downExBruise(sim, foe);
                sim.step();
                reg.get<Posture>(foe).facingX = std::cos(a);
                reg.get<Posture>(foe).facingY = std::sin(a);
            } else {
                DOWNEX_REQUIRE(downExOutCold(sim, foe));
                sim.submit(BodyLiesCommand{foe, std::cos(a), std::sin(a), false, 0.5f, 0.1f, 0.14f});
            }
            sim.step();
            CHECK(reg.get<Health>(foe).crawls == crawls);
            DOWNEX_REQUIRE(downExArm(sim, me, "Melee_Spear"));
            sim.step();
            sim.submit(ExecuteCommand{me, foe, ExecuteMode::Quick});
            // On an odd turn the player lets go once the spear is in: too late for the victim.
            const bool letsGo = turn % 2 == 1;
            DownExSeen seen;
            Position held{};
            float slid = 0.0f;
            bool lay = true;
            for (int i = 0; i < 500; ++i) {
                const Executioner* e = sim.executions().of(me);
                const Executioner was = e != nullptr ? *e : Executioner{};
                sim.step();
                Snapshot snap;
                sim.writeSnapshot(snap);
                const Position& at = reg.get<Position>(foe);
                for (const Event& ev : sim.events()) {
                    if (ev.type != EventType::Execution) {
                        continue;
                    }
                    seen.cues.push_back(ev.message);
                    if (ev.message == "pin") {
                        held = at;
                    }
                    if (ev.message == "pin" || ev.message == "stab" || ev.message == "drive") {
                        CHECK_FALSE(reg.get<Health>(foe).dead);
                    }
                    if (ev.message == "stab") {
                        const ExecutionLanding& l = move->landings[0];
                        const float bx = was.standX + was.faceX * l.ahead - was.faceY * l.right;
                        const float by = was.standY + was.faceY * l.ahead + was.faceX * l.right;
                        const float off = std::hypot(ev.x - bx, ev.y - by);  // the spine there: the point goes in beside it
                        CHECK(off > 0.08f);
                        worst = std::max(worst, off);
                        if (letsGo) {
                            sim.submit(ExecuteCommand{me, foe, ExecuteMode::Stop});
                        }
                    }
                }
                if (seen.has("pin")) {
                    slid = std::max(slid, std::hypot(at.x - held.x, at.y - held.y));
                    lay = lay && !snap.find(foe)->crawling;
                }
                if (sim.executions().of(me) == nullptr && i > 2) {
                    break;
                }
            }
            CHECK(seen.has("pin"));
            CHECK(seen.has("stab"));
            CHECK(seen.has("pull") == !letsGo);
            CHECK(slid < 0.02f);
            CHECK(lay);
            CHECK(reg.get<Health>(foe).dead);
            CHECK_FALSE(reg.all_of<ExecutionVictim>(foe));
        }
    }
    MESSAGE("the point came down " << worst << " m from the spine at worst");
    CHECK(worst < 0.2f);
}

TEST_CASE("Executions: held down, the victim comes to and plays its own part under the foot, whatever state it was in") {
    const ExecutionRules rules = executionRulesFrom(*downExDefs());
    const int kind = rules.kindOf(downExDefs()->find("Things", "Melee_Spear"));
    DOWNEX_REQUIRE(kind >= 0);
    const ExecutionKind& spear = rules.kinds[static_cast<size_t>(kind)];
    DOWNEX_REQUIRE(spear.slow >= 0);
    CHECK_FALSE(rules.moves[static_cast<size_t>(spear.quick)].victim.valid());
    const ExecutionMove& move = rules.moves[static_cast<size_t>(spear.slow)];
    DOWNEX_REQUIRE(move.victim.valid());
    for (const bool crawls : {false, true}) {
        for (const bool letsGo : {false, true}) {
            CAPTURE(crawls);
            CAPTURE(letsGo);
            Sim sim(SimSettings{7, 64, 0, 0, true}, downExDefs());
            entt::registry& reg = sim.things().registry();
            const Entity me = downExPlayer(sim, {30, 30, 0});
            const Entity foe = downExPawn(sim, {31, 30, 0}, kDownExFoes);
            if (crawls) {
                downExBruise(sim, foe);
            } else {
                DOWNEX_REQUIRE(downExOutCold(sim, foe));
                sim.submit(BodyLiesCommand{foe, 0.6f, 0.8f, true, 0.4f, 0.15f, 0.14f});
            }
            sim.step();
            DOWNEX_REQUIRE(downExArm(sim, me, "Melee_Spear"));
            sim.step();
            sim.submit(ExecuteCommand{me, foe, ExecuteMode::Long});
            std::vector<std::string> cues;
            int played = 0;
            float jump = 0.0f;
            bool asOne = true;     // from its first step to its death it is awake, and drawn from its clip
            float foot = 1.0f;     // the spot under the spear from where the clip has it, once it has settled
            for (int i = 0; i < 700; ++i) {
                const Position was = reg.get<Position>(foe);
                sim.step();
                Snapshot snap;
                sim.writeSnapshot(snap);
                const Position& at = reg.get<Position>(foe);
                jump = std::max(jump, std::hypot(at.x - was.x, at.y - was.y));
                const Executioner* e = sim.executions().of(me);
                for (const Event& ev : sim.events()) {
                    if (ev.type == EventType::Execution) {
                        cues.push_back(ev.message);
                    }
                }
                const BodyMotion* m = reg.try_get<BodyMotion>(foe);
                if (e != nullptr && rules.performs(*e)) {
                    ++played;
                    asOne = asOne && m != nullptr && m->clip == move.victim && snap.find(foe)->crawling && snap.find(foe)->downedAwake;
                    if (played == 40) {
                        const ExecutionLanding& l = move.landings[0];
                        const float bx = e->standX + e->faceX * l.ahead - e->faceY * l.right;
                        const float by = e->standY + e->faceY * l.ahead + e->faceX * l.right;
                        const Posture& lies = reg.get<Posture>(foe);
                        foot = std::hypot(at.x + lies.facingX * 0.13f - bx, at.y + lies.facingY * 0.13f - by);
                        if (letsGo) {
                            sim.submit(ExecuteCommand{me, foe, ExecuteMode::Stop});
                        }
                    }
                } else if (played > 0) {
                    CHECK(m == nullptr);  // limp, or crawling on
                    CHECK(snap.find(foe)->crawling == (letsGo && crawls));
                }
                if (e == nullptr && i > 2) {
                    break;
                }
            }
            CHECK(std::count(cues.begin(), cues.end(), "wake") == (crawls ? 0 : 1));
            CHECK(asOne);
            CHECK(played > (letsGo ? 39 : 180));
            CHECK(jump < 0.08f);
            CHECK(foot > 0.05f);
            CHECK(foot < 0.2f);
            CHECK(reg.get<Health>(foe).dead == !letsGo);
        }
    }
}

TEST_CASE("Executions: nobody under eighteen, no friends, nobody on their feet, no prisoners of age unknown") {
    Sim sim(SimSettings{7, 64, 0, 0, true}, downExDefs());
    const Entity me = downExPlayer(sim, {30, 30, 0});
    DOWNEX_REQUIRE(downExArm(sim, me, "Melee_Longsword"));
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

TEST_CASE("Executions: someone only knocked down must have a part at half or less") {
    Sim sim(SimSettings{7, 64, 0, 0, true}, downExDefs());
    const Entity me = downExPlayer(sim, {30, 30, 0});
    const Entity foe = downExPawn(sim, {31, 30, 0}, kDownExFoes);
    DOWNEX_REQUIRE(downExArm(sim, me, "Melee_Longsword"));
    sim.step();
    KnockedDown down;
    down.stepsLeft = 60;
    sim.things().registry().emplace_or_replace<KnockedDown>(foe, down);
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
    DOWNEX_REQUIRE(downExArm(sim, me, "Melee_Longsword"));
    sim.step();
    sim.submit(ExecuteCommand{me, foe, ExecuteMode::Long});
    for (int i = 0; i < 15; ++i) {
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

TEST_CASE("Executions: beside a wall it finds a side with room for the blade, or says there is none") {
    int done = 0;
    int refused = 0;
    const ExecutionRules rules = executionRulesFrom(*downExDefs());
    for (int turn = 0; turn < 8; ++turn) {
        Sim sim(SimSettings{7, 64, 0, 0, true}, downExDefs());
        for (int x = 20; x < 40; ++x) {
            sim.things().spawn("Wall", {x, 32, 0});
        }
        const Entity me = downExPlayer(sim, {30, 30, 0});
        const Entity foe = downExPawn(sim, {30, 31, 0}, kDownExFoes);
        DOWNEX_REQUIRE(downExOutCold(sim, foe));
        DOWNEX_REQUIRE(downExArm(sim, me, "Melee_Longsword"));
        sim.step();
        const float a = static_cast<float>(turn) * 0.7854f;
        sim.submit(BodyLiesCommand{foe, std::cos(a), std::sin(a), false, 0.3f, 0.0f, 0.14f});
        sim.submit(ExecuteCommand{me, foe, ExecuteMode::Quick});
        sim.step();
        CAPTURE(turn);
        if (sim.executions().of(me) == nullptr) {
            ++refused;
            continue;
        }
        bool clear = true;
        bool ended = false;
        for (int i = 0; i < 600 && sim.executions().of(me) != nullptr; ++i) {
            sim.step();
                for (const Event& e : sim.events()) {
                ended = ended || (e.type == EventType::Execution && e.message == "done");
            }
            if (const Executioner* e = sim.executions().of(me); e != nullptr && e->phase == ExecutionPhase::Strike) {
                for (const ExecutionPoint& p : rules.moves[0].room) {
                    clear = clear && e->standY + e->faceY * p.ahead + e->faceX * p.right < 32.0f;
                }
            }
            clear = clear && sim.things().registry().get<Position>(me).y < 31.85f;
        }
        CHECK(clear);
        CHECK(ended);
        done += ended ? 1 : 0;
    }
    MESSAGE("beside a wall: " << done << " of 8 done, " << refused << " without room");
    CHECK(done >= 3);
}

TEST_CASE("Executions: the AI finishes those who hurt it, slowly and gladly, and never the player's own character") {
    int kills = 0;
    int slow = 0;
    for (uint64_t seed = 1; seed <= 12; ++seed) {
        Sim sim(SimSettings{seed, 64, 0, 0, true}, downExDefs());
        const Entity foe = downExPawn(sim, {30, 30, 0}, kDownExFoes);
        const Entity victim = downExPawn(sim, {32, 30, 0}, kPlayerFaction);
        DOWNEX_REQUIRE(downExArm(sim, foe, "Melee_Longsword"));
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
    DOWNEX_REQUIRE(downExArm(sim, foe, "Melee_Longsword"));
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
        e.def = downExDefs()->idOf("Things", "Melee_Longsword");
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
        CHECK(voices(played("wake", 0, g)) == 1);
        CHECK(voices(played("pull", 8, g)) == 0);
        CHECK(voices(played("sever", 4, g)) == 0);
        CHECK(voices(played("plead", 0, g, true)) == 0);
    }
}

TEST_CASE("Executions: revenge lifts the mood, killing a stranger doesn't") {
    for (const bool grudge : {true, false}) {
        Sim sim(SimSettings{7, 64, 0, 0, true}, downExDefs());
        const Entity me = downExPlayer(sim, {30, 30, 0});
        const Entity foe = downExPawn(sim, {31, 30, 0}, kDownExFoes);
        sim.things().registry().emplace_or_replace<Mood>(me);
        downExBruise(sim, foe);
        DOWNEX_REQUIRE(downExArm(sim, me, "Melee_Longsword"));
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
    DOWNEX_REQUIRE(downExArm(sim, me, "Melee_Longsword"));
    sim.step();
    sim.submit(ExecuteCommand{me, foe, ExecuteMode::Long});
    for (int i = 0; i < 70; ++i) {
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
