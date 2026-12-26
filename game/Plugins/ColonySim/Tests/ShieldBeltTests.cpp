// Shield belts (sneed 2026-12-26, docs/design/shield-belts.md).
#include "ColonySim/Apparel.h"
#include "ColonySim/Combat.h"
#include "ColonySim/Commands.h"
#include "ColonySim/Defs.h"
#include "ColonySim/Events.h"
#include "ColonySim/Fighters.h"
#include "ColonySim/Flung.h"
#include "ColonySim/Health.h"
#include "ColonySim/ItemInfo.h"
#include "ColonySim/Raids.h"
#include "ColonySim/Random.h"
#include "ColonySim/Save.h"
#include "ColonySim/ShieldBelt.h"
#include "ColonySim/Sim.h"
#include "ColonySim/Snapshot.h"
#include "ColonySim/Things.h"

#include <doctest.h>

#include <algorithm>
#include <cmath>
#include <memory>
#include <string>
#include <vector>

using namespace colony;

namespace {

std::shared_ptr<const DefDatabase> beltDefs() {
    static const std::shared_ptr<const DefDatabase> defs = [] {
        auto db = std::make_shared<DefDatabase>();
        std::vector<std::string> errors;
        DefDatabase::loadDirectory(COLONY_DATA_DIR, *db, errors);
        return db;
    }();
    return defs;
}

std::unique_ptr<Sim> beltSim(uint64_t seed = 5) {
    SimSettings settings;
    settings.seed = seed;
    settings.mapSize = 64;
    settings.flatMap = true;
    return std::make_unique<Sim>(settings, beltDefs());
}

// A person at a cell who doesn't act on its own, wearing a belt, with a weapon or none.
Entity beltPawn(Sim& sim, int x, int y, const char* belt, const char* weapon, int quality = -1) {
    const Entity pawn = sim.things().spawn("Human", CellPos{x, y, 0});
    if (belt != nullptr) {
        const Entity item = sim.apparel().make(sim.defs().idOf("Things", belt), DefId{}, quality, CellPos{x, y, 0});
        std::string why;
        CHECK_MESSAGE(sim.apparel().putOn(pawn, item, why), why);
    }
    if (weapon != nullptr) {
        CHECK(sim.combat().equip(pawn, sim.things().make(sim.defs().idOf("Things", weapon))));
    }
    return pawn;
}

void beltRun(Sim& sim, int steps) {
    for (int i = 0; i < steps; ++i) {
        sim.step();
    }
}

BeltHit beltShot(Entity pawn, float damage, bool shock = false) { return BeltHit{pawn, damage, 0.0f, 0.0f, 1.0f, shock}; }

const BeltCharge& beltCharge(const Sim& sim, Entity pawn) { return sim.things().registry().get<BeltCharge>(sim.beltWorn(pawn)); }

int beltInjuries(const Sim& sim, Entity pawn) {
    HealthReport report;
    return sim.healthReport(pawn, report) ? static_cast<int>(report.injuries.size()) : -1;
}

Explosion beltBlast(const Sim& sim, const char* type, float x, float y, float damage) {
    Explosion ex;
    ex.x = x;
    ex.y = y;
    ex.radius = 3.0f;
    ex.damage = damage;
    ex.damageType = sim.defs().idOf("DamageTypes", type);
    ex.seed = 9;
    return ex;
}

}  // namespace

TEST_CASE("Shield belts: RimWorld's charge for the ordinary one, sizes and quality scale it") {
    auto sim = beltSim();
    const BeltModel& belts = sim->belts();
    const DefId ordinary = sim->defs().idOf("Things", "Apparel_ShieldBelt");
    const DefId light = sim->defs().idOf("Things", "Apparel_ShieldBeltLight");
    const DefId heavy = sim->defs().idOf("Things", "Apparel_ShieldBeltHeavy");
    CHECK(belts.holds(ordinary, 2) == doctest::Approx(33.33f).epsilon(0.01));
    CHECK(belts.holds(ordinary, 0) == doctest::Approx(20.0f).epsilon(0.01));
    CHECK(belts.holds(ordinary, 6) == doctest::Approx(70.0f).epsilon(0.01));
    CHECK(belts.holds(light, 2) == doctest::Approx(20.0f).epsilon(0.01));
    CHECK(belts.holds(heavy, 2) == doctest::Approx(56.7f).epsilon(0.01));
    for (const DefId id : {ordinary, light, heavy}) {
        CHECK(belts.stats(id).rechargeSteps == 5 * 60 * 30);  // five real minutes at 1x
    }
    CHECK_FALSE(belts.isBelt(sim->defs().idOf("Things", "Apparel_SmokepopPack")));
    // Each has a sound for a hit, for breaking, for coming back and while it is up.
    for (const DefId id : {ordinary, light, heavy}) {
        for (const char* const slot : {"fieldHit", "fieldDown", "fieldUp", "fieldHum"}) {
            CHECK(sim->defs().find("SoundCues", sim->defs().get(id).text((std::string("visual.sound.") + slot).c_str())) != nullptr);
        }
    }
}

TEST_CASE("Shield belts: the field is up with a blade or bare hands, never with a gun in hand") {
    auto sim = beltSim();
    const Entity sword = beltPawn(*sim, 20, 20, "Apparel_ShieldBelt", "Melee_Longsword");
    const Entity bare = beltPawn(*sim, 24, 20, "Apparel_ShieldBelt", nullptr);
    const Entity gun = beltPawn(*sim, 28, 20, "Apparel_ShieldBelt", "Gun_Autopistol");
    const Entity none = beltPawn(*sim, 32, 20, nullptr, "Melee_Longsword");
    CHECK_FALSE(sim->beltUp(sword));  // it takes a second to come up
    beltRun(*sim, 40);
    CHECK(sim->beltUp(sword));
    CHECK(sim->beltUp(bare));
    CHECK_FALSE(sim->beltUp(gun));
    CHECK_FALSE(sim->beltUp(none));
    CHECK(sim->beltStops(beltShot(sword, 5.0f)) == BeltResult::Stopped);
    CHECK(sim->beltStops(beltShot(gun, 5.0f)) == BeltResult::None);
    CHECK(sim->beltStops(beltShot(none, 5.0f)) == BeltResult::None);
    // A gun drawn: down at once. Put away: up again a second later, with the charge it had.
    const float left = beltCharge(*sim, sword).fill;
    const Entity pistol = sim->things().make(sim->defs().idOf("Things", "Gun_Autopistol"));
    entt::registry& reg = sim->things().registry();
    const Entity blade = reg.get<Gear>(sword).weapon;
    reg.get<Gear>(sword).weapon = pistol;
    CHECK_FALSE(sim->beltUp(sword));
    beltRun(*sim, 1);
    reg.get<Gear>(sword).weapon = blade;
    CHECK_FALSE(sim->beltUp(sword));
    beltRun(*sim, 40);
    CHECK(sim->beltUp(sword));
    CHECK(beltCharge(*sim, sword).fill >= left);
    CHECK(beltCharge(*sim, sword).fill < 1.0f);
    sim->things().destroy(pistol);
}

TEST_CASE("Shield belts: it holds so much, stops the hit that breaks it, and is back after five minutes") {
    auto sim = beltSim();
    const Entity pawn = beltPawn(*sim, 20, 20, "Apparel_ShieldBelt", "Melee_Longsword");
    sim->things().registry().emplace_or_replace<Stunned>(pawn, Stunned{100000});
    beltRun(*sim, 40);
    CHECK(sim->beltStops(beltShot(pawn, 15.0f)) == BeltResult::Stopped);
    CHECK(sim->beltStops(beltShot(pawn, 15.0f)) == BeltResult::Stopped);
    CHECK(sim->beltStops(beltShot(pawn, 400.0f)) == BeltResult::Broke);
    CHECK(sim->beltStops(beltShot(pawn, 1.0f)) == BeltResult::None);
    CHECK(beltCharge(*sim, pawn).broken);
    beltRun(*sim, 8900);
    CHECK_FALSE(sim->beltUp(pawn));
    bool raised = false;
    for (int i = 0; i < 200; ++i) {
        sim->step();
        for (const Event& e : sim->events()) {
            raised = raised || (e.type == EventType::BeltRaised && e.thing == pawn);
        }
    }
    CHECK(raised);
    CHECK(sim->beltUp(pawn));
    CHECK(beltCharge(*sim, pawn).fill == doctest::Approx(1.0f));
}

TEST_CASE("Shield belts: bullets, a rocket's blast and flung things stop; blows, flames and gas don't; lightning bursts it") {
    auto sim = beltSim();
    const Entity pawn = beltPawn(*sim, 20, 20, "Apparel_ShieldBeltHeavy", "Melee_Longsword", 6);
    entt::registry& reg = sim->things().registry();
    reg.emplace_or_replace<Stunned>(pawn, Stunned{100000});
    beltRun(*sim, 40);
    const Entity shooter = beltPawn(*sim, 26, 20, nullptr, "Gun_AssaultRifle");
    reg.emplace_or_replace<Stunned>(shooter, Stunned{100000});
    float x = 0.0f, y = 0.0f, z = 0.0f;
    CHECK(sim->combat().aimPoint(pawn, x, y, z));
    Rng rng(3);
    CHECK(sim->combat().fire(shooter, x, y, z, 0.0f, rng) != kNoEntity);
    bool field = false, blocked = false;
    for (int i = 0; i < 20; ++i) {
        sim->step();
        for (const Event& e : sim->events()) {
            field = field || (e.type == EventType::ProjectileHit && e.hit == ProjectileHitKind::Field && e.target == pawn);
            blocked = blocked || (e.type == EventType::BeltBlocked && e.thing == pawn);
        }
    }
    CHECK(field);
    CHECK(blocked);
    CHECK(beltInjuries(*sim, pawn) == 0);
    const Position at = reg.get<Position>(pawn);
    sim->combat().explode(beltBlast(*sim, "Bomb", at.x + 1.0f, at.y, 30.0f));
    CHECK(beltInjuries(*sim, pawn) == 0);
    CHECK_FALSE(reg.all_of<KnockedDown>(pawn));
    CHECK(sim->beltUp(pawn));
    // Fire goes in.
    sim->combat().explode(beltBlast(*sim, "Burn", at.x + 1.0f, at.y, 12.0f));
    CHECK(beltInjuries(*sim, pawn) > 0);
    const int burnt = beltInjuries(*sim, pawn);
    // A blow goes in, and costs no charge.
    const float before = beltCharge(*sim, pawn).fill;
    sim->combat().strikePawn(pawn, sim->defs().idOf("DamageTypes", "Slash"), 8.0f, 0.0f, rng, HitFrom{true, at.x + 1.0f, at.y});
    CHECK(beltInjuries(*sim, pawn) > burnt);
    CHECK(beltCharge(*sim, pawn).fill == before);
    // Lightning, however weak, is stopped and bursts it.
    CHECK(sim->beltStops(beltShot(pawn, 2.0f, true)) == BeltResult::Broke);
    CHECK_FALSE(sim->beltUp(pawn));
}

TEST_CASE("Shield belts: the field is a ball round the whole person, and an enemy's shots stop on it") {
    auto sim = beltSim();
    entt::registry& reg = sim->things().registry();
    const Entity pawn = beltPawn(*sim, 20, 20, "Apparel_ShieldBeltHeavy", "Melee_Longsword", 6);
    const Entity foe = beltPawn(*sim, 30, 20, nullptr, "Gun_AssaultRifle");
    const Entity friendly = beltPawn(*sim, 30, 24, nullptr, "Gun_AssaultRifle");
    reg.emplace_or_replace<Faction>(foe, Faction{3});
    for (const Entity e : {pawn, foe, friendly}) {
        reg.emplace_or_replace<Stunned>(e, Stunned{100000});
    }
    beltRun(*sim, 40);
    const Position at = reg.get<Position>(pawn);
    const float ground = sim->map().heightAt(at.x, at.y);
    const BeltBubble ball = sim->beltBubble(pawn);
    CHECK(ball.x == at.x);
    CHECK(ball.z - ground > 0.6f);
    CHECK(ball.z + ball.radius > ground + sim->combat().standsTall(pawn) + 0.05f);  // the head is in it
    CHECK(ball.z - ball.radius < ground);                                           // and the feet
    CHECK(ball.radius < 1.6f);
    // Across the middle: in at the surface. From inside, past it, and from a friend: not.
    float t = 0.0f;
    CHECK(sim->beltAcross(ball.x + 5.0f, ball.y, ball.z, ball.x, ball.y, ball.z, foe, 1.0f, t) == pawn);
    CHECK(5.0f * (1.0f - t) == doctest::Approx(ball.radius).epsilon(0.01));
    CHECK(sim->beltAcross(ball.x + 5.0f, ball.y, ball.z, ball.x, ball.y, ball.z, foe, 0.3f, t) == kNoEntity);
    CHECK(sim->beltAcross(ball.x + 0.5f, ball.y, ball.z, ball.x + 5.0f, ball.y, ball.z, foe, 1.0f, t) == kNoEntity);
    CHECK(sim->beltAcross(ball.x + 5.0f, ball.y + ball.radius + 0.05f, ball.z, ball.x - 5.0f, ball.y + ball.radius + 0.05f, ball.z, foe, 1.0f, t) == kNoEntity);
    CHECK(sim->beltAcross(ball.x + 5.0f, ball.y, ball.z, ball.x, ball.y, ball.z, friendly, 1.0f, t) == kNoEntity);
    CHECK(sim->beltAcross(ball.x + 5.0f, ball.y, ball.z, ball.x, ball.y, ball.z, pawn, 1.0f, t) == kNoEntity);
    // Real shots: one at the chest and one that would only go past the shoulder, both stopped on the surface.
    Rng rng(3);
    for (const float aside : {0.0f, 0.75f}) {
        const float before = beltCharge(*sim, pawn).fill;
        CHECK(sim->combat().fire(foe, ball.x, ball.y + aside, ball.z, 0.0f, rng) != kNoEntity);
        int stopped = 0;
        for (int i = 0; i < 20; ++i) {
            sim->step();
            for (const Event& e : sim->events()) {
                if (e.type == EventType::BeltBlocked && e.thing == pawn) {
                    ++stopped;
                    const float dx = e.x - ball.x, dy = e.y - ball.y, dz = e.z - ball.z;
                    CHECK(std::sqrt(dx * dx + dy * dy + dz * dz) == doctest::Approx(ball.radius).epsilon(0.02));
                    CHECK(dx > 0.5f);
                }
            }
        }
        CHECK(stopped == 1);
        CHECK(beltCharge(*sim, pawn).fill < before);
    }
    CHECK(beltInjuries(*sim, pawn) == 0);
    // Cold air and shells from the sky go by; a rocket's body stops there and costs nothing, its blast will.
    const float charge = beltCharge(*sim, pawn).fill;
    CHECK_FALSE(sim->shieldStops(ball.x + 5.0f, ball.y, ball.z, ball.x, ball.y, ball.z, foe, 1.0f, 0.0f, t, FieldFlyer::Parcel));
    CHECK_FALSE(sim->shieldStops(ball.x + 5.0f, ball.y, ball.z, ball.x, ball.y, ball.z, foe, 1.0f, 0.0f, t, FieldFlyer::Shell));
    CHECK(sim->shieldStops(ball.x + 5.0f, ball.y, ball.z, ball.x, ball.y, ball.z, foe, 1.0f, 50.0f, t, FieldFlyer::Burst));
    CHECK(beltCharge(*sim, pawn).fill == charge);
}

TEST_CASE("Shield belts: something heavy hurled by an enemy drops at the field") {
    auto sim = beltSim();
    entt::registry& reg = sim->things().registry();
    const Entity pawn = beltPawn(*sim, 20, 20, "Apparel_ShieldBeltHeavy", "Melee_Longsword", 6);
    const Entity foe = beltPawn(*sim, 30, 20, nullptr, nullptr);
    reg.emplace_or_replace<Faction>(foe, Faction{3});
    reg.emplace_or_replace<Stunned>(pawn, Stunned{100000});
    reg.emplace_or_replace<Stunned>(foe, Stunned{100000});
    beltRun(*sim, 40);
    const BeltBubble ball = sim->beltBubble(pawn);
    const Entity club = sim->things().spawn("Melee_Mace", CellPos{23, 20, 0});
    CHECK(sim->flung().fling(club, -14.0f, 0.0f, 3.0f, foe));
    int stopped = 0;
    float nearest = 100.0f;
    for (int i = 0; i < 60; ++i) {
        sim->step();
        for (const Event& e : sim->events()) {
            stopped += e.type == EventType::BeltBlocked && e.thing == pawn ? 1 : 0;
        }
        if (reg.valid(club)) {
            if (const Position* p = reg.try_get<Position>(club)) {
                nearest = std::min(nearest, std::abs(p->x - ball.x));
            }
        }
    }
    CHECK(stopped == 1);
    CHECK(nearest > 0.6f * ball.radius);
    CHECK(beltInjuries(*sim, pawn) == 0);
}

TEST_CASE("Shield belts: an EMP bursts it") {
    auto sim = beltSim();
    const Entity near = beltPawn(*sim, 20, 20, "Apparel_ShieldBelt", "Melee_Longsword");
    const Entity far = beltPawn(*sim, 40, 40, "Apparel_ShieldBelt", "Melee_Longsword");
    beltRun(*sim, 40);
    CHECK(sim->beltUp(near));
    const Position at = sim->things().registry().get<Position>(near);
    sim->empBurst(at.x, at.y, 1.0f, 0, 5.0f, 30, kNoEntity, kPlayerFaction);
    CHECK_FALSE(sim->beltUp(near));
    CHECK(beltCharge(*sim, near).broken);
    CHECK(sim->beltUp(far));
}

TEST_CASE("Shield belts: the view, the tooltip and a save know its charge") {
    auto sim = beltSim();
    const Entity pawn = beltPawn(*sim, 20, 20, "Apparel_ShieldBeltLight", "Melee_Longsword");
    beltRun(*sim, 40);
    CHECK(sim->beltStops(beltShot(pawn, 10.0f)) == BeltResult::Stopped);
    beltRun(*sim, 1);
    Snapshot snap;
    sim->writeSnapshot(snap);
    bool seen = false;
    for (const ThingView& view : snap.things) {
        if (view.id == pawn) {
            seen = true;
            CHECK(view.beltUp);
            CHECK(view.beltRadius == doctest::Approx(sim->beltBubble(pawn).radius));
            CHECK(view.beltMiddle > 0.6f);
            CHECK_FALSE(view.beltBroken);
            CHECK(view.beltFill == doctest::Approx(0.5f).epsilon(0.02));
            CHECK(view.beltHolds == doctest::Approx(20.0f).epsilon(0.01));
            CHECK(view.beltSeconds == doctest::Approx(150.0f).epsilon(0.02));
        }
    }
    CHECK(seen);
    bool told = false;
    for (const TipLine& line : describeItem(*sim, sim->beltWorn(pawn)).lines) {
        told = told || line.left.find("Stops 20 ranged damage") != std::string::npos;
    }
    CHECK(told);
    const SaveLoadResult back = loadSim(saveSim(*sim), beltDefs());
    CHECK_MESSAGE(back.sim != nullptr, back.error);
    if (back.sim == nullptr) {
        return;
    }
    const Sim* loaded = back.sim.get();
    CHECK(loaded->stateHash() == sim->stateHash());
    int belts = 0;
    for (const auto [item, charge] : loaded->things().registry().view<const BeltCharge>().each()) {
        (void)item;
        ++belts;
        CHECK(charge.fill == doctest::Approx(beltCharge(*sim, pawn).fill));
    }
    CHECK(belts == 1);
}

TEST_CASE("Shield belts: colonists with a gun in hand leave one lying, those with a blade take the strongest") {
    auto sim = beltSim();
    const Entity blade = beltPawn(*sim, 20, 20, nullptr, "Melee_Longsword");
    const Entity gun = beltPawn(*sim, 21, 20, nullptr, "Gun_AssaultRifle");
    sim->apparel().make(sim->defs().idOf("Things", "Apparel_ShieldBelt"), DefId{}, -1, CellPos{23, 20, 0});
    const Entity heavy = sim->apparel().make(sim->defs().idOf("Things", "Apparel_ShieldBeltHeavy"), DefId{}, -1, CellPos{24, 20, 0});
    CHECK(sim->apparel().bestToWear(blade, nullptr) == heavy);
    CHECK(sim->apparel().bestToWear(gun, nullptr) == kNoEntity);
}

TEST_CASE("Shield belts: some raiders with blades wear one, none with guns, no clan warriors") {
    int blades = 0, belted = 0;
    for (uint64_t seed = 1; seed <= 6; ++seed) {
        for (const char* faction : {"Gorewired", "ClanAshmark", "Pirate"}) {
            auto sim = beltSim(seed);
            if (sim->defs().find("Factions", faction) == nullptr) {
                continue;
            }
            std::string error;
            if (sim->raids().startRaid(faction, 900.0f, -1, error) == 0) {
                continue;
            }
            beltRun(*sim, 5);
            const entt::registry& reg = sim->things().registry();
            for (const Entity pawn : reg.view<const Raider, const Gear>()) {
                const Entity weapon = reg.get<Gear>(pawn).weapon;
                const bool ranged = weapon != kNoEntity && sim->combat().isGun(reg.get<Thing>(weapon).def);
                const bool belt = sim->beltWorn(pawn) != kNoEntity;
                CHECK_FALSE((belt && ranged));
                blades += !ranged && weapon != kNoEntity && std::string(faction) == "Gorewired" ? 1 : 0;
                belted += belt ? 1 : 0;
            }
        }
    }
    MESSAGE("raiders with blades: ", blades, ", with a belt: ", belted);
    CHECK(belted > 0);
    CHECK(belted < blades);
}
