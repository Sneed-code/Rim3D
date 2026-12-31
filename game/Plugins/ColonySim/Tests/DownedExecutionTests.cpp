// Executions of people on the ground (sneed 2026-12-24, docs/design/executions.md).
#include "ColonySim/BodyMotion.h"
#include "ColonySim/Abilities.h"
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
#include "ColonySim/Looks.h"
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
#include <utility>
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

// One of each kind, and the move it has.
const std::vector<std::pair<const char*, const char*>>& downExKinds() {
    static const std::vector<std::pair<const char*, const char*>> all = {
        {"Melee_Spear", "Spear"},   {"Melee_Longsword", "Slash2"}, {"Melee_BreachAxe", "Axe2"}, {"Melee_Zeushammer", "Blunt2"},
        {"Melee_Gladius", "Slash1"}, {"Melee_Axe", "Axe1"},         {"Melee_Mace", "Blunt1"},    {"", "Fists"}};
    return all;
}

// How the one on the ground lies there: out cold on its front or on its back, or crawling.
enum class DownExLies { Front, Back, Crawls };

struct DownExScene {
    std::unique_ptr<Sim> sim;
    Entity me = kNoEntity;
    Entity foe = kNoEntity;
    bool ok = false;
};

DownExScene downExScene(const char* weapon, DownExLies how, float angle, float mine = 0.0f, float theirs = 0.0f) {
    DownExScene s;
    s.sim = std::make_unique<Sim>(SimSettings{7, 64, 0, 0, true}, downExDefs());
    Sim& sim = *s.sim;
    entt::registry& reg = sim.things().registry();
    s.me = downExPlayer(sim, {30, 30, 0});
    s.foe = downExPawn(sim, {31, 30, 0}, kDownExFoes);
    for (const auto& [pawn, height] : {std::pair<Entity, float>{s.me, mine}, {s.foe, theirs}}) {
        if (height > 0.0f) {
            PawnLooks looks;
            looks.height = height;
            reg.emplace_or_replace<PawnLooks>(pawn, looks);
        }
    }
    if (how == DownExLies::Crawls) {
        downExBruise(sim, s.foe);
        sim.step();
        reg.get<Posture>(s.foe).facingX = std::cos(angle);
        reg.get<Posture>(s.foe).facingY = std::sin(angle);
    } else {
        if (!downExOutCold(sim, s.foe)) {
            return s;
        }
        sim.submit(BodyLiesCommand{s.foe, std::cos(angle), std::sin(angle), how == DownExLies::Back, 0.5f, 0.1f, 0.14f});
    }
    sim.step();
    s.ok = reg.get<Health>(s.foe).downed && reg.get<Health>(s.foe).crawls == (how == DownExLies::Crawls) &&
           (*weapon == '\0' || downExArm(sim, s.me, weapon));
    sim.step();
    return s;
}

}  // namespace

TEST_CASE("Executions: every kind of melee weapon has its own long one, bare hands too, and guns have none") {
    const ExecutionRules rules = executionRulesFrom(*downExDefs());
    DOWNEX_REQUIRE(rules.enabled);
    const auto moveFor = [&](const char* weapon) {
        const Def* def = *weapon != '\0' ? downExDefs()->find("Things", weapon) : nullptr;
        const int kind = *weapon != '\0' && def == nullptr ? -1 : rules.kindOf(def);
        const int move = kind >= 0 ? rules.kinds[static_cast<size_t>(kind)].move : -1;
        return move >= 0 ? rules.moves[static_cast<size_t>(move)].name : std::string();
    };
    for (const auto& [weapon, move] : downExKinds()) {
        CHECK_MESSAGE(moveFor(weapon) == move, std::string(weapon));
    }
    for (const auto& [weapon, move] : std::vector<std::pair<const char*, const char*>>{{"Melee_Monosword", "Slash2"},
                                                                                       {"Melee_Plasmasword", "Slash1"},
                                                                                       {"Melee_Knife", "Slash1"},
                                                                                       {"Melee_Club", "Blunt1"},
                                                                                       {"Melee_Warhammer", "Blunt1"},
                                                                                       {"Melee_Ikwa", "Spear"},
                                                                                       {"Gun_Pila", "Spear"},
                                                                                       {"Gun_Revolver", ""},
                                                                                       {"Gun_BoltActionRifle", ""}}) {
        CHECK_MESSAGE(moveFor(weapon) == move, std::string(weapon));
    }
    CHECK(rules.turn.victim.valid());
    for (const ExecutionMove& m : rules.moves) {
        CAPTURE(m.name);
        CHECK(m.clip.valid());
        CHECK(m.victim.valid());
        CHECK(m.push.valid() == (m.joinBack < 0.0f));  // someone on the back is pushed over, or comes in later: one of the two
        CHECK(std::count_if(m.beats.begin(), m.beats.end(), [](const ExecutionBeat& b) { return b.kill; }) == 1);
        CHECK(std::is_sorted(m.beats.begin(), m.beats.end(), [](const ExecutionBeat& a, const ExecutionBeat& b) { return a.at < b.at; }));
        CHECK(std::all_of(m.beats.begin(), m.beats.end(), [&](const ExecutionBeat& b) { return b.at < m.end; }));
    }
}

TEST_CASE("Executions: with every weapon, however the body lies, both play their parts from the right places and nobody jumps") {
    const ExecutionRules rules = executionRulesFrom(*downExDefs());
    float worst = 0.0f;
    int turn = 0;
    for (const auto& [weapon, moveName] : downExKinds()) {
        for (const DownExLies how : {DownExLies::Front, DownExLies::Back, DownExLies::Crawls}) {
            for (const auto& [mine, theirs] : {std::pair{0.0f, 0.0f}, {0.9f, 1.06f}, {1.06f, 0.9f}}) {
                const std::string name = moveName;
                const int lies = static_cast<int>(how);
                CAPTURE(name);
                CAPTURE(lies);
                CAPTURE(mine);
                DownExScene s = downExScene(weapon, how, static_cast<float>(++turn) * 0.77f, mine, theirs);
                DOWNEX_REQUIRE(s.ok);
                Sim& sim = *s.sim;
                entt::registry& reg = sim.things().registry();
                Snapshot snap;
                sim.writeSnapshot(snap);
                CHECK(snap.find(s.me)->executable == s.foe);
                sim.submit(ExecuteCommand{s.me, kNoEntity, ExecuteMode::Long});
                std::vector<std::string> cues;
                bool pushed = false;
                bool asOne = true;     // from its first moment to its death it is awake, and drawn from its clips
                bool limp = true;
                bool played = false;
                bool acted = false;
                float fast = 0.0f;
                float slid = 0.0f;
                float spun = 0.0f;
                float off = -1.0f;
                for (int i = 0; i < 1100; ++i) {
                    const Position k0 = reg.get<Position>(s.me);
                    const Position v0 = reg.get<Position>(s.foe);
                    const Posture f0 = reg.get<Posture>(s.foe);
                    const Posture g0 = reg.get<Posture>(s.me);
                    sim.step();
                    sim.writeSnapshot(snap);
                    const Position& k1 = reg.get<Position>(s.me);
                    const Position& v1 = reg.get<Position>(s.foe);
                    const Posture& f1 = reg.get<Posture>(s.foe);
                    const Posture& g1 = reg.get<Posture>(s.me);
                    fast = std::max(fast, std::hypot(k1.x - k0.x, k1.y - k0.y));
                    slid = std::max(slid, std::hypot(v1.x - v0.x, v1.y - v0.y));
                    const bool drawn = how == DownExLies::Crawls || acted;  // limp, only its body says how it lies
                    acted = reg.all_of<BodyMotion>(s.foe);
                    if (drawn) {
                        spun = std::max(spun, std::fabs(f0.facingX * f1.facingY - f0.facingY * f1.facingX));
                    }
                    spun = std::max(spun, std::fabs(g0.facingX * g1.facingY - g0.facingY * g1.facingX) - 0.18f);
                    const Executioner* e = sim.executions().of(s.me);
                    for (const Event& ev : sim.events()) {
                        if (ev.type == EventType::Execution) {
                            cues.push_back(ev.message);
                        }
                    }
                    const BodyMotion* m = reg.try_get<BodyMotion>(s.foe);
                    if (e != nullptr) {
                        const ExecutionMove& move = rules.moves[static_cast<size_t>(e->move)];
                        CHECK(move.name == name);
                        pushed = pushed || e->phase == ExecutionPhase::Turn;
                        if (rules.performs(*e)) {
                            played = true;
                            asOne = asOne && m != nullptr && snap.find(s.foe)->crawling && snap.find(s.foe)->downedAwake &&
                                    (m->clip == move.victim || m->clip == rules.turn.victim);
                            // Where the two stand to each other as the weapon comes down, against what the clips were made for.
                            const auto kill = std::find_if(move.beats.begin(), move.beats.end(), [](const ExecutionBeat& b) { return b.kill; });
                            const float t = static_cast<float>(e->steps) / 30.0f;
                            if (e->phase == ExecutionPhase::Strike && off < 0.0f && t > kill->at - 0.1f) {
                                const MotionClip* a = sim.combat().motion().clip(move.clip);
                                const MotionClip* b = sim.combat().motion().clip(move.victim);
                                float af = 0.0f, ar = 0.0f, bf = 0.0f, br = 0.0f, yaw = 0.0f;
                                a->sample(t, af, ar, yaw);
                                b->sample(t - move.victimFrom, bf, br, yaw);
                                const float ks = mine > 0.0f ? mine : 1.0f;
                                const float vs = theirs > 0.0f ? theirs : 1.0f;
                                const float turned = move.stand.turn * 3.14159265f / 180.0f;
                                const auto place = [&](float spot, float weaponAt, float at) { return spot * vs - weaponAt - (spot - weaponAt - at) * ks; };
                                const float ahead = place(move.stand.spot.ahead, move.stand.weapon.ahead, move.stand.at.ahead) +
                                                    (af * std::cos(turned) - ar * std::sin(turned)) * ks - bf * vs;
                                const float right = place(move.stand.spot.right, move.stand.weapon.right, move.stand.at.right) +
                                                    (af * std::sin(turned) + ar * std::cos(turned)) * ks - br * vs;
                                const float dx = k1.x - v1.x;
                                const float dy = k1.y - v1.y;
                                off = std::hypot(dx * f1.facingX + dy * f1.facingY - ahead, dy * f1.facingX - dx * f1.facingY - right);
                            }
                        } else if (played) {
                            limp = limp && m == nullptr && !snap.find(s.foe)->downedAwake;
                        }
                    }
                    if (e == nullptr && i > 2) {
                        break;
                    }
                }
                const auto has = [&](const char* cue) { return std::find(cues.begin(), cues.end(), cue) != cues.end(); };
                CHECK(played);
                CHECK(asOne);
                CHECK(limp);
                CHECK(has("begin"));
                CHECK(has("died"));
                CHECK(has("done"));
                CHECK(std::count(cues.begin(), cues.end(), "wake") == (how == DownExLies::Crawls ? 0 : 1));
                CHECK(pushed == (how == DownExLies::Back && name != "Blunt2" && name != "Fists"));
                CHECK(fast < 0.13f);
                CHECK(slid < 0.10f);
                CHECK(spun < 0.03f);  // nobody spins on the spot
                CHECK(off >= 0.0f);
                CHECK(off < 0.06f);
                worst = std::max(worst, off);
                CHECK(reg.get<Health>(s.foe).dead);
                CHECK_FALSE(reg.all_of<ExecutionVictim>(s.foe));
                CHECK_FALSE(sim.executions().busy(s.me));
            }
        }
    }
    MESSAGE("the killer stood " << worst << " m from its place at worst as the weapon came down");
}

TEST_CASE("Executions: let go before the wound that kills, the victim is again what it was; after it, too late") {
    for (const DownExLies how : {DownExLies::Front, DownExLies::Back, DownExLies::Crawls}) {
        for (const char* when : {"kneel", "stab"}) {
            const int lies = static_cast<int>(how);
            CAPTURE(lies);
            CAPTURE(std::string(when));
            DownExScene s = downExScene("Melee_Spear", how, 0.6f);
            DOWNEX_REQUIRE(s.ok);
            Sim& sim = *s.sim;
            entt::registry& reg = sim.things().registry();
            sim.submit(ExecuteCommand{s.me, s.foe, ExecuteMode::Long});
            bool let = false;
            for (int i = 0; i < 900 && (i < 3 || sim.executions().of(s.me) != nullptr); ++i) {
                sim.step();
                for (const Event& ev : sim.events()) {
                    if (ev.type == EventType::Execution && ev.message == when) {
                        sim.submit(ExecuteCommand{s.me, s.foe, ExecuteMode::Stop});
                        let = true;
                    }
                }
            }
            CHECK(let);
            CHECK(reg.get<Health>(s.foe).dead == (std::string(when) == "stab"));
            CHECK_FALSE(reg.all_of<BodyMotion>(s.foe));
            CHECK_FALSE(sim.executions().busy(s.foe));
            if (!reg.get<Health>(s.foe).dead) {
                Snapshot snap;
                sim.writeSnapshot(snap);
                CHECK(snap.find(s.foe)->crawling == (how == DownExLies::Crawls));
            }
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
        CHECK_FALSE(sim.executions().begin(me, e, error));
    }
    CHECK(sim.executions().executable(me) == kNoEntity);
    // Nor may someone young do it.
    sim.things().registry().get<Colonist>(me).age = 16;
    const Entity grown = downExPawn(sim, {31, 31, 0}, kDownExFoes);
    downExBruise(sim, grown);
    sim.step();
    CHECK_FALSE(sim.executions().begin(me, grown, error));
    sim.things().registry().get<Colonist>(me).age = 30;
    CHECK(sim.executions().begin(me, grown, error));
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
    CHECK_FALSE(sim.executions().begin(me, foe, error));
    downExBruise(sim, foe, false);
    DOWNEX_REQUIRE(!sim.things().registry().get<Health>(foe).downed);
    CHECK_MESSAGE(sim.executions().begin(me, foe, error), error);
    DownExSeen seen;
    downExRun(sim, me, foe, 900, seen);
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
    sim.submit(ExecuteCommand{me, foe, ExecuteMode::Long});
    sim.step();
    DOWNEX_REQUIRE(sim.executions().of(me) != nullptr);
    sim.submit(ExecuteCommand{me, kNoEntity, ExecuteMode::Stop});
    sim.step();
    CHECK(sim.executions().of(me) == nullptr);
}

TEST_CASE("Executions: beside a wall it needs room for the killer and the weapon, or says there is none") {
    int done = 0;
    int refused = 0;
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
        sim.submit(ExecuteCommand{me, foe, ExecuteMode::Long});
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
            clear = clear && sim.things().registry().get<Position>(me).y < 31.85f;
        }
        CHECK(clear);
        CHECK(ended);
        done += ended ? 1 : 0;
    }
    MESSAGE("beside a wall: " << done << " of 8 done, " << refused << " without room");
    CHECK(done >= 3);
}

TEST_CASE("Executions: the AI finishes those who hurt it, and never the player's own character") {
    int kills = 0;
    for (uint64_t seed = 1; seed <= 12; ++seed) {
        Sim sim(SimSettings{seed, 64, 0, 0, true}, downExDefs());
        const Entity foe = downExPawn(sim, {30, 30, 0}, kDownExFoes);
        const Entity victim = downExPawn(sim, {32, 30, 0}, kPlayerFaction);
        DOWNEX_REQUIRE(downExArm(sim, foe, "Melee_Longsword"));
        std::string error;
        sim.things().registry().emplace_or_replace<Fighter>(foe);
        downExBruise(sim, victim);
        sim.executions().noteHurt(foe, victim);
        for (int i = 0; i < 1000; ++i) {
            sim.step();
            for (const Event& e : sim.events()) {
                if (e.type == EventType::Execution && e.message == "begin") {
                    CHECK((e.count & 2) != 0);
                }
            }
        }
        kills += sim.things().registry().valid(victim) && sim.things().registry().get<Health>(victim).dead ? 1 : 0;
    }
    MESSAGE("of 12: " << kills << " executed");
    CHECK(kills >= 6);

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
            if (b.cue == "beg") {
                continue;  // plead or defy, below
            }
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
        CHECK(voices(played("fear", 0, g)) == 1);
        CHECK(voices(played("fall", 8, g)) == 0);
        CHECK(voices(played("out", 4, g)) == 1);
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
        sim.submit(ExecuteCommand{me, foe, ExecuteMode::Long});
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
    for (int i = 0; i < 360; ++i) {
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

TEST_CASE("Executions: nobody is executed in stopped time, and the offer is back when time goes on") {
    DownExScene s = downExScene("Melee_Longsword", DownExLies::Front, 0.0f);
    DOWNEX_REQUIRE(s.ok);
    Sim& sim = *s.sim;
    Snapshot snap;
    sim.writeSnapshot(snap);
    CHECK(snap.find(s.me)->executable == s.foe);
    AbilityCommand learn;
    learn.action = AbilityAction::Grant;
    learn.pawn = s.me;
    learn.key = "TimeStop";
    sim.submit(learn);
    sim.step();
    AbilityCommand cast = learn;
    cast.action = AbilityAction::Cast;
    cast.aimX = 30.5f;
    cast.aimY = 30.5f;
    sim.submit(cast);
    int still = 0, offered = 0, went = 0;
    for (int i = 0; i < 600 && (still == 0 || sim.things().stopped()); ++i) {
        if (still == 20) {
            sim.submit(ExecuteCommand{s.me, s.foe, ExecuteMode::Long});
        }
        sim.step();
        if (sim.things().stopped()) {
            ++still;
            sim.writeSnapshot(snap);
            offered += snap.find(s.me)->executable != kNoEntity ? 1 : 0;
            went += sim.executions().busy(s.me) ? 1 : 0;
        }
    }
    CHECK(still > 60);
    CHECK(offered == 0);
    CHECK(went == 0);
    sim.step();
    sim.writeSnapshot(snap);
    CHECK(snap.find(s.me)->executable == s.foe);
}
