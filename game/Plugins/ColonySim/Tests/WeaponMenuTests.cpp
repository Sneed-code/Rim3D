// The master menu's weapons (docs/design/ability-tuning.md, "Weapons"): what is changed counts at once, a swing's clip and its blow stay
// together at any speed, and with nothing changed everything is as the defs say. That every number is read is in AbilityMenuTests.cpp.

#include "ColonySim/AbilityTuning.h"
#include "ColonySim/BodyMotion.h"
#include "ColonySim/Colonist.h"
#include "ColonySim/Combat.h"
#include "ColonySim/Commands.h"
#include "ColonySim/Defs.h"
#include "ColonySim/ItemInfo.h"
#include "ColonySim/Map.h"
#include "ColonySim/Melee.h"
#include "ColonySim/Save.h"
#include "ColonySim/Sim.h"
#include "ColonySim/Souls.h"
#include "ColonySim/Things.h"

#include <doctest.h>

#include <algorithm>
#include <cmath>
#include <memory>
#include <string>
#include <vector>

using namespace colony;

namespace {

std::shared_ptr<const DefDatabase> weaponMenuDefs() {
    static const std::shared_ptr<const DefDatabase> defs = [] {
        auto db = std::make_shared<DefDatabase>();
        std::vector<std::string> errors;
        DefDatabase::loadDirectory(COLONY_DATA_DIR, *db, errors);
        return std::shared_ptr<const DefDatabase>(db);
    }();
    return defs;
}

void weaponMenuTune(Sim& sim, std::vector<AbilityTune> set) {
    AbilityTuningCommand c;
    c.set = std::move(set);
    sim.submit(std::move(c));
    sim.step();
}

Entity weaponMenuPerson(Sim& sim, int x, const char* weapon) {
    const Entity pawn = sim.things().spawn("Human", CellPos{x, 30, 0}, 1);
    (void)sim.things().registry().get_or_emplace<Colonist>(pawn);
    sim.submit(DraftCommand{pawn, true});
    if (weapon != nullptr) {
        sim.combat().equip(pawn, sim.things().make(sim.defs().idOf("Things", weapon)));
    }
    sim.step();
    return pawn;
}

struct WeaponMenuSwing {
    int windup = 0;
    int whole = 0;
    float clipAtBlow = 0.0f;  // how far into its clip the body is as the blow falls
    float clipHit = 0.0f;     // where the clip's own blow is
};

WeaponMenuSwing weaponMenuSwing(const char* weapon, float speed, SoulsAttack kind) {
    Sim sim(SimSettings{5, 64, 0, 0, true}, weaponMenuDefs());
    if (speed != 1.0f) {
        weaponMenuTune(sim, {{std::string("Things/") + weapon + "/swingSpeed", speed}});
    }
    const Entity hero = weaponMenuPerson(sim, 30, weapon);
    entt::registry& reg = sim.things().registry();
    SoulsPress press;
    press.heavy = kind == SoulsAttack::Heavy;
    std::string why;
    WeaponMenuSwing out;
    CHECK_MESSAGE(sim.melee().soulsAttack(hero, kNoEntity, true, press, &why), why);
    const Melee& m = reg.get<Melee>(hero);
    out.windup = m.windupSteps;
    out.whole = m.windupSteps + m.recoverySteps;
    for (int i = 0; i < 400 && reg.get<Melee>(hero).phase == MeleePhase::Windup; ++i) {
        if (const BodyMotion* body = reg.try_get<BodyMotion>(hero); body != nullptr && body->clip.valid()) {
            out.clipAtBlow = body->time;
            const std::string name = sim.defs().get(body->clip).defName();
            const MotionClip* clip = sim.combat().motion().clip(name);
            out.clipHit = clip != nullptr ? clip->hitSeconds : 0.0f;
        }
        sim.step();
    }
    return out;
}

}  // namespace

TEST_CASE("the weapon menu: a swing's speed moves what is seen and the blow together") {
    for (const char* weapon : {"Melee_Longsword", "Melee_Gladius", "Melee_Spear", "Melee_Zeushammer"}) {
        for (const SoulsAttack kind : {SoulsAttack::Light, SoulsAttack::Heavy}) {
            CAPTURE(weapon);
            CAPTURE(soulsAttackName(kind));
            const WeaponMenuSwing usual = weaponMenuSwing(weapon, 1.0f, kind);
            for (const float speed : {0.5f, 2.0f}) {
                CAPTURE(speed);
                const WeaponMenuSwing now = weaponMenuSwing(weapon, speed, kind);
                CHECK(std::fabs(static_cast<float>(now.windup) - static_cast<float>(usual.windup) / speed) <= 1.5f);
                CHECK(std::fabs(static_cast<float>(now.whole) - static_cast<float>(usual.whole) / speed) <= 3.0f);
                CHECK(now.clipHit == doctest::Approx(usual.clipHit));
                CHECK(now.clipHit > 0.0f);
                // The blow falls where the clip has it, within two steps of the clip's own pace.
                const float step = now.clipHit / static_cast<float>(std::max(1, now.windup));
                CHECK(std::fabs(now.clipAtBlow - now.clipHit) <= 2.0f * step + 0.01f);
            }
        }
    }
}

TEST_CASE("the weapon menu: a gun takes its magazine, pace and shot at once, and gives them back") {
    Sim sim(SimSettings{5, 64, 0, 0, true}, weaponMenuDefs());
    const Entity hero = weaponMenuPerson(sim, 30, "Gun_AssaultRifle");
    const DefId rifle = sim.defs().idOf("Things", "Gun_AssaultRifle");
    GunStats before;
    REQUIRE(sim.combat().gunStats(rifle, before));
    const int rounds = sim.combat().magazineSize(hero);
    const float speed = sim.combat().bulletSpeed(rifle);
    const std::string tip = describeItem(sim, sim.things().registry().get<Gear>(hero).weapon).lines.at(1).left;
    weaponMenuTune(sim, {{"Things/Gun_AssaultRifle/magazineSize", 12.0f},
                         {"Things/Gun_AssaultRifle/verbs.0.range", 50.0f},
                         {"Rules/CombatRules/cooldownBursts.gapFactor", 2.0f},
                         {"Projectiles/Bullet_AssaultRifle/projectile.speed", 3.0f},
                         {"Projectiles/Bullet_AssaultRifle/projectile.damageAmountBase", 20.0f}});
    GunStats now;
    REQUIRE(sim.combat().gunStats(rifle, now));
    CHECK(sim.combat().magazineSize(hero) == 12);
    CHECK(sim.combat().roundsLeft(hero) <= 12);
    CHECK(now.range == doctest::Approx(50.0f).epsilon(0.01));
    CHECK(now.burstGap > before.burstGap);
    CHECK(sim.combat().bulletSpeed(rifle) == doctest::Approx(3.0f).epsilon(0.02));
    CHECK(describeItem(sim, sim.things().registry().get<Gear>(hero).weapon).lines.at(1).left != tip);

    // A game saved like this and loaded again plays with the same numbers (the game itself then takes the menu's own file).
    const SaveLoadResult loaded = loadSim(saveSim(sim), weaponMenuDefs());
    REQUIRE(loaded.sim != nullptr);
    GunStats after;
    REQUIRE(loaded.sim->combat().gunStats(rifle, after));
    CHECK(after.range == now.range);
    CHECK(after.burstGap == now.burstGap);

    weaponMenuTune(sim, {});
    REQUIRE(sim.combat().gunStats(rifle, now));
    CHECK(sim.combat().magazineSize(hero) == rounds);
    CHECK(now.range == before.range);
    CHECK(now.burstGap == before.burstGap);
    CHECK(sim.combat().bulletSpeed(rifle) == speed);
}

TEST_CASE("the weapon menu: every weapon has a page, and what it says is usual is what the weapon does") {
    Sim sim(SimSettings{5, 64, 0, 0, true}, weaponMenuDefs());
    const AbilityTuning& t = sim.abilityTuning();
    const Entity hero = weaponMenuPerson(sim, 30, nullptr);
    int melee = 0;
    int guns = 0;
    for (const DefId id : sim.defs().idsOfKind("Things")) {
        const Def& def = sim.defs().get(id);
        CAPTURE(def.defName());
        if (sim.combat().isMeleeWeapon(id)) {
            ++melee;
            CHECK(t.value("Things/" + def.defName() + "/swingSpeed", -1.0f) == 1.0f);
            sim.combat().equip(hero, sim.things().make(id));
            const float reach = sim.melee().reach(hero);
            const float said = t.value("Things/" + def.defName() + "/reach", -1.0f);
            weaponMenuTune(sim, {{"Things/" + def.defName() + "/reach", said + 1.0f}});
            CHECK(sim.melee().reach(hero) > reach + 0.5f);
            weaponMenuTune(sim, {{"Things/" + def.defName() + "/reach", said}});
            CHECK(sim.melee().reach(hero) == doctest::Approx(reach));
        } else if (GunStats g; sim.combat().gunStats(id, g)) {
            ++guns;
            CHECK(t.value("Things/" + def.defName() + "/verbs.0.range", -1.0f) == doctest::Approx(g.range));
        }
    }
    CHECK(melee >= 17);
    CHECK(guns >= 55);
}

TEST_CASE("the weapon menu: a game where everything was changed and put back goes on like one where nothing was") {
    Sim plain(SimSettings{5, 64, 0, 0, true}, weaponMenuDefs());
    Sim touched(SimSettings{5, 64, 0, 0, true}, weaponMenuDefs());
    std::vector<AbilityTune> all;
    for (const AbilityKnob& k : touched.abilityTuning().knobs()) {
        if (k.group == "Melee weapons" || k.group == "Guns and bows" || k.group == "Rules of fighting") {
            all.push_back(AbilityTune{k.key, k.high});
        }
    }
    CHECK(all.size() > 700);
    weaponMenuTune(touched, all);
    weaponMenuTune(touched, {});
    weaponMenuTune(plain, {});
    weaponMenuTune(plain, {});
    for (Sim* sim : {&plain, &touched}) {
        const Entity a = weaponMenuPerson(*sim, 30, "Melee_Longsword");
        const Entity b = weaponMenuPerson(*sim, 34, "Gun_AssaultRifle");
        sim->submit(SetFactionCommand{b, 3});
        (void)a;
        for (int i = 0; i < 300; ++i) {
            sim->step();
        }
    }
    CHECK(plain.stateHash() == touched.stateHash());
}
