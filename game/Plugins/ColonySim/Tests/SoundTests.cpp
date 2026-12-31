#include "ColonySim/Defs.h"
#include "ColonySim/Sound.h"

#include <doctest.h>

#include <algorithm>
#include <map>
#include <string>
#include <vector>

using namespace colony;

namespace {

bool soundTestLoad(DefDatabase& db) {
    std::vector<std::string> errors;
    const bool ok = DefDatabase::loadDirectory(COLONY_DATA_DIR, db, errors);
    for (const std::string& e : errors) MESSAGE(e);
    return ok;
}

std::vector<SoundPlay> soundTestPlay(const DefDatabase& db, const Event& e, const SoundDefOf& defOf = {}) {
    std::vector<SoundPlay> out;
    soundForEvent(db, e, defOf, out);
    return out;
}

}  // namespace

// V20: cues in the defs and the event mapping (docs/design/sound.md).
TEST_CASE("sound: every cue a def names is a SoundCues def, with a placeholder tone") {
    DefDatabase db;
    if (!soundTestLoad(db)) { CHECK(false); return; }
    size_t named = 0;
    for (const std::string& kind : db.kinds()) {
        for (DefId id : db.idsOfKind(kind)) {
            const Def& def = db.get(id);
            for (const std::string& slot : def.keys("visual.sound")) {
                if (slot == "material" || slot == "impactSet" || slot == "feet") continue;  // what it is made of, a family, its feet: not cues
                const std::string cue = soundSlot(def, slot.c_str());
                if (cue.empty()) continue;  // an empty slot clears the parent's (a bow throws no spent case)
                const Def* c = db.find("SoundCues", cue);
                CHECK_MESSAGE(c != nullptr, def.defName() << " " << slot << " -> " << cue);
                ++named;
            }
        }
    }
    CHECK(named > 80);
    for (DefId id : db.idsOfKind("SoundCues")) {
        const Def& c = db.get(id);
        CHECK_MESSAGE(c.number("volume") > 0.0, c.defName());
        CHECK_MESSAGE((c.number("tone.hz") > 0.0 && c.number("tone.seconds") > 0.0), c.defName());
        CHECK_MESSAGE((c.number("priority", -1) >= 0 && c.number("priority") <= 3), c.defName());
        // A loop with no range is a bed heard everywhere; a one-shot with no range is a global chime.
        CHECK_MESSAGE(c.number("range") >= 0.0, c.defName());
    }
}

TEST_CASE("sound: guns, animals, melee weapons, terrain and doors have their slots") {
    DefDatabase db;
    if (!soundTestLoad(db)) { CHECK(false); return; }
    for (const char* gun : {"Gun_Revolver", "Gun_Autopistol", "Gun_BoltActionRifle", "Gun_PumpShotgun", "Gun_AssaultRifle", "Gun_MiniTurret"}) {
        const Def* d = db.find("Things", gun);
        if (d == nullptr) { CHECK_MESSAGE(false, gun); continue; }
        CHECK_MESSAGE(!soundSlot(*d, "shot").empty(), gun);
    }
    // Different guns, different shots.
    CHECK(soundSlot(*db.find("Things", "Gun_BoltActionRifle"), "shot") != soundSlot(*db.find("Things", "Gun_Revolver"), "shot"));
    CHECK(soundSlot(*db.find("Things", "Gun_Revolver"), "reload") == "Gun_Reload");  // inherited from GunBase
    for (DefId id : db.idsOfKind("Things")) {
        const Def& d = db.get(id);
        if (d.text("category") == "Pawn" && d.has("race.body") && d.defName() != "Human") {
            CHECK_MESSAGE((!soundSlot(d, "idle").empty() && !soundSlot(d, "hurt").empty() && !soundSlot(d, "death").empty()), d.defName());
        }
    }
    CHECK(soundSlot(*db.find("Things", "Melee_Spear"), "swing") == "Swing_Spear");
    CHECK(soundSlot(*db.find("Things", "Melee_Knife"), "swing") == "Swing_Blade");  // inherited
    CHECK(soundSlot(*db.find("Things", "Door"), "open") == "Door_Open");
    CHECK(soundSlot(*db.find("Things", "Door"), "close") == "Door_Close");
    // The door's mesh and parts are still there beside the sound.
    CHECK(db.find("Things", "Door")->has("visual.mesh"));
    CHECK(soundStepCue(db, db.idOf("Terrain", "WoodFloor")) == "Step_Wood");
    CHECK(soundStepCue(db, db.idOf("Terrain", "Granite_Rough")) == "Step_Stone");
    CHECK(soundStepCue(db, db.idOf("Terrain", "Soil")) == "Step_Grass");
    CHECK(soundStepCue(db, db.idOf("Terrain", "Sand")) == "Step_Sand");
    CHECK(soundStepCue(db, db.idOf("Terrain", "WaterShallow")) == "Step_Water");
    CHECK(soundStepCue(db, DefId{}) == "Step_Dirt");
    for (DefId id : db.idsOfKind("Terrain")) CHECK_MESSAGE(!soundStepCue(db, id).empty(), db.get(id).defName());
    for (DefId id : db.idsOfKind("Biomes")) {
        const Def& b = db.get(id);
        CHECK_MESSAGE((!soundSlot(b, "day").empty() && !soundSlot(b, "night").empty()), b.defName());
        // The Insect sounds setting (sneed 2026-11-29): every night bed has a quiet one without crickets.
        CHECK_MESSAGE(db.find("SoundCues", soundSlot(b, "nightNoInsects")) != nullptr, b.defName());
    }
    // The rainforest's cicadas by day give way to wind in the leaves; a day bed without insects keeps its own.
    CHECK(soundSlot(*db.find("Biomes", "TropicalRainforest"), "dayNoInsects") == "Amb_WindLeaves");
    CHECK(soundSlot(*db.find("Biomes", "TemperateForest"), "dayNoInsects").empty());
    CHECK(soundSlot(*db.find("Weathers", "RainyThunderstorm"), "thunder") == "Weather_Thunder");
    CHECK(soundSlot(*db.find("Weathers", "Clear"), "loop").empty());
}

TEST_CASE("sound: events turn into cues") {
    DefDatabase db;
    if (!soundTestLoad(db)) { CHECK(false); return; }

    Event shot;
    shot.type = EventType::ShotFired;
    shot.def = db.idOf("Things", "Gun_BoltActionRifle");
    shot.x = 10; shot.y = 20; shot.z = 1.5f;
    auto plays = soundTestPlay(db, shot);
    if (plays.size() != 1) { CHECK(plays.size() == 1); return; }
    CHECK(plays[0].cue == "AG_Shot_BoltActionRifle");
    CHECK(plays[0].hasPos);
    CHECK(plays[0].x == doctest::Approx(10.0f));
    CHECK(plays[0].z == doctest::Approx(1.5f));

    Event hit;
    hit.type = EventType::ProjectileHit;
    hit.def = db.idOf("Projectiles", "Bullet_Revolver");
    hit.hit = ProjectileHitKind::Pawn;
    CHECK(soundTestPlay(db, hit).at(0).cue == "Flesh_Bullet");
    hit.hit = ProjectileHitKind::Armor;
    CHECK(soundTestPlay(db, hit).at(0).cue == "Impact_Steel");
    hit.hit = ProjectileHitKind::Rock;
    CHECK(soundTestPlay(db, hit).at(0).cue == "Impact_Stone");
    hit.hit = ProjectileHitKind::Gone;
    CHECK(soundTestPlay(db, hit).empty());

    Event swing;
    swing.type = EventType::MeleeSwing;
    swing.def = db.idOf("Things", "Melee_Club");
    CHECK(soundTestPlay(db, swing).at(0).cue == "Swing_Blunt");
    Event mh;
    mh.type = EventType::MeleeHit;
    mh.def = db.idOf("Things", "Melee_Club");
    mh.message = "hit";
    mh.hit = ProjectileHitKind::Pawn;
    CHECK(soundTestPlay(db, mh).at(0).cue == "Hit_Blunt_Flesh");  // sneed 2026-12-07: meaty thuds for blunt on flesh
    mh.message = "deflected";
    mh.hit = ProjectileHitKind::Armor;
    CHECK(soundTestPlay(db, mh).at(0).cue == "Hit_Blunt_Steel");  // sneed 2026-11-23: sharp and blunt sets by surface
    mh.message = "missed";
    CHECK(soundTestPlay(db, mh).empty());
    mh.message = "hit";
    mh.hit = ProjectileHitKind::Pawn;
    mh.def = DefId{};
    mh.message = "left fist";
    CHECK(soundTestPlay(db, mh).at(0).cue == "Punch");

    Event boom;
    boom.type = EventType::Explosion;
    boom.def = db.idOf("DamageTypes", "Bomb");
    CHECK(soundTestPlay(db, boom).at(0).cue == "Explosion_Blast");
    boom.def = db.idOf("DamageTypes", "Burn");
    CHECK(soundTestPlay(db, boom).at(0).cue == "Explosion_Fire");

    // Fire starts a loop at its cell and ends it with the same identity.
    Event fire;
    fire.type = EventType::FireStarted;
    fire.cell = {4, 5, 0};
    plays = soundTestPlay(db, fire);
    CHECK(plays.size() == 2);
    CHECK(plays.at(1).mode == SoundMode::LoopStart);
    fire.type = EventType::FireOut;
    plays = soundTestPlay(db, fire);
    CHECK(plays.at(0).mode == SoundMode::LoopStop);
    CHECK(plays.at(0).cell == CellPos{4, 5, 0});

    // The colony alarm is silent (sneed 2026-11-28: no siren, it rang like a school drill in the duel).
    Event alarm;
    alarm.type = EventType::AlarmChanged;
    alarm.message = "on: raiders";
    CHECK(soundTestPlay(db, alarm).empty());
    alarm.message = "off: calm";
    CHECK(soundTestPlay(db, alarm).empty());

    // Events that name only an entity find its def through the callback; no callback, no sound.
    const Entity pawn = static_cast<Entity>(7);
    const DefId human = db.idOf("Things", "Human");
    const SoundDefOf defOf = [&](Entity e) { return e == pawn ? human : DefId{}; };
    Event hurt;
    hurt.type = EventType::PawnInjured;
    hurt.thing = pawn;
    CHECK(soundTestPlay(db, hurt, defOf).at(0).cue == "Pawn_Hurt");
    CHECK(soundTestPlay(db, hurt).empty());
    hurt.type = EventType::PawnDied;
    CHECK(soundTestPlay(db, hurt, defOf).at(0).cue == "Pawn_Death");

    // A smithy rings, a stove sizzles: the bench's `work` slot beats the default.
    Event act;
    act.type = EventType::PawnAction;
    act.action = PawnAction::Cook;
    act.thing = pawn;
    act.target = static_cast<Entity>(9);
    const DefId smithy = db.idOf("Things", "FueledSmithy");
    const SoundDefOf benchOf = [&](Entity e) { return e == act.target ? smithy : DefId{}; };
    CHECK(soundTestPlay(db, act, benchOf).at(0).cue == "Work_Smith");
    CHECK(soundTestPlay(db, act).at(0).cue == "Work_Cook");
    act.action = PawnAction::Mine;
    act.cell = {3, 3, 0};
    CHECK(soundTestPlay(db, act).at(0).cue == "Work_Mine");
    CHECK(soundTestPlay(db, act).at(0).hasPos);
    act.action = PawnAction::Roll;
    CHECK(soundTestPlay(db, act).at(0).cue == "Dodge");

    // Stealth: a sting when a fighter grows suspicious or is alerted, none when it calms down or is ordered.
    act.action = PawnAction::Alert;
    act.amount = 1.0f;
    act.message = "heard steps";
    CHECK(soundTestPlay(db, act).at(0).cue == "Alert_Suspicious");
    act.amount = 2.0f;
    act.message = "saw";
    CHECK(soundTestPlay(db, act).at(0).cue == "Alert_Spotted");
    act.message = "ordered";
    CHECK(soundTestPlay(db, act).empty());
    act.amount = 1.0f;
    act.message = "lost them";
    CHECK(soundTestPlay(db, act).empty());
    act.amount = 0.0f;
    act.message = "calm";
    CHECK(soundTestPlay(db, act).empty());
}

TEST_CASE("sound: same event, same cues") {
    DefDatabase db;
    if (!soundTestLoad(db)) { CHECK(false); return; }
    Event shot;
    shot.type = EventType::ShotFired;
    shot.def = db.idOf("Things", "Gun_Revolver");
    const auto a = soundTestPlay(db, shot);
    const auto b = soundTestPlay(db, shot);
    CHECK(a.size() == b.size());
    CHECK(a.at(0).cue == b.at(0).cue);
}

TEST_CASE("sound: a woman grunts at some hard melee hits and screams when downed or killed") {
    DefDatabase db;
    if (!soundTestLoad(db)) { CHECK(false); return; }
    const Entity woman = static_cast<Entity>(11);
    const Entity man = static_cast<Entity>(12);
    const Entity beast = static_cast<Entity>(13);
    const DefId human = db.idOf("Things", "Human");
    const SoundDefOf defOf = [&](Entity e) { return e == woman || e == man ? human : DefId{}; };
    const SoundGenderOf genderOf = [&](Entity e) {
        return e == woman ? SoundGender::Female : e == man ? SoundGender::Male : SoundGender::Unknown;
    };
    const auto voices = [&](const Event& e) {
        std::vector<SoundPlay> out;
        soundForEvent(db, e, defOf, out, genderOf);
        std::vector<SoundPlay> v;
        for (const SoundPlay& p : out) if (p.voice != SoundVoice::None) v.push_back(p);
        return v;
    };

    Event mh;
    mh.type = EventType::MeleeHit;
    mh.def = db.idOf("Things", "Melee_Club");
    mh.message = "hit";
    mh.hit = ProjectileHitKind::Pawn;
    mh.target = woman;
    mh.amount = 8.0f;
    // About half the hard hits, decided by the event alone (the same event always gives the same answer).
    int grunts = 0;
    for (int i = 0; i < 400; ++i) {
        mh.x = static_cast<float>(i) * 0.37f;
        mh.y = static_cast<float>(i % 17);
        const auto v = voices(mh);
        CHECK(v.size() == voices(mh).size());
        if (!v.empty()) {
            ++grunts;
            CHECK(v[0].cue == "Voice_FemHit");
            CHECK(v[0].voice == SoundVoice::Hit);
            CHECK(v[0].entity == woman);
            CHECK(v[0].hasPos);
        }
    }
    CHECK(grunts > 160);
    CHECK(grunts < 240);
    // The club's own hit sound (a meaty thud on flesh) still plays with it.
    CHECK(soundTestPlay(db, mh, defOf).at(0).cue == "Hit_Blunt_Flesh");

    // 3 damage or less, a blocked or deflected blow, an animal, or no gender callback: no grunt.
    bool any = false;
    for (int i = 0; i < 100; ++i) {
        mh.x = static_cast<float>(i);
        mh.amount = 3.0f;
        any = any || !voices(mh).empty();
        mh.amount = 8.0f;
        mh.target = beast;
        any = any || !voices(mh).empty();
        mh.target = woman;
        mh.message = "blocked";
        any = any || !voices(mh).empty();
        mh.message = "hit";
        std::vector<SoundPlay> out;
        soundForEvent(db, mh, defOf, out);
        for (const SoundPlay& p : out) any = any || p.voice != SoundVoice::None;
    }
    CHECK(!any);

    // Downed: always a scream, at the pawn and following it.
    Event down;
    down.type = EventType::PawnDowned;
    down.thing = woman;
    down.cell = {5, 6, 0};
    auto v = voices(down);
    if (v.size() != 1) { CHECK(v.size() == 1); return; }
    CHECK(v[0].cue == "Voice_FemScream");
    CHECK(v[0].voice == SoundVoice::Scream);
    CHECK(v[0].entity == woman);
    CHECK(v[0].x == doctest::Approx(5.5f));
    down.thing = man;  // men have recordings now too (2026-11-20)
    CHECK(voices(down).at(0).cue == "Voice_MaleScream");

    // Killed in a fight screams, bleeding out from it too; cold or illness do not.
    Event died;
    died.type = EventType::PawnDied;
    died.thing = woman;
    died.message = "a vital part destroyed";
    CHECK(voices(died).size() == 1);
    died.message = "executed";
    CHECK(voices(died).size() == 1);
    died.message = "blood loss";
    CHECK(voices(died).size() == 1);
    died.message = "hypothermia";
    CHECK(voices(died).empty());
    died.message = "illness";
    CHECK(voices(died).empty());

    // Killed while she lay downed (awake or knocked out): she screams again, every time.
    died.message = "a vital part destroyed";
    for (const float amount : {0.0f, 1.0f, 2.0f}) {
        died.amount = amount;
        CHECK(voices(died).size() == 1);
    }
}

TEST_CASE("sound: a woman grunts at some hard shots too") {
    DefDatabase db;
    if (!soundTestLoad(db)) { CHECK(false); return; }
    const Entity woman = static_cast<Entity>(21);
    const DefId human = db.idOf("Things", "Human");
    const SoundDefOf defOf = [&](Entity e) { return e == woman ? human : DefId{}; };
    const SoundGenderOf genderOf = [&](Entity e) { return e == woman ? SoundGender::Female : SoundGender::Unknown; };
    Event shot;
    shot.type = EventType::ProjectileHit;
    shot.def = db.idOf("Projectiles", "Bullet_Revolver");
    shot.hit = ProjectileHitKind::Pawn;
    shot.target = woman;
    int grunts = 0;
    bool weak = false;
    bool armour = false;
    for (int i = 0; i < 400; ++i) {
        shot.x = static_cast<float>(i) * 0.41f;
        shot.y = static_cast<float>(i % 13);
        const auto count = [&](float amount, ProjectileHitKind kind) {
            shot.amount = amount;
            shot.hit = kind;
            std::vector<SoundPlay> out;
            soundForEvent(db, shot, defOf, out, genderOf);
            int n = 0;
            for (const SoundPlay& p : out) {
                if (p.voice == SoundVoice::Hit) {
                    ++n;
                    CHECK(p.cue == "Voice_FemHit");
                    CHECK(p.entity == woman);
                }
            }
            return n;
        };
        grunts += count(12.0f, ProjectileHitKind::Pawn);
        weak = weak || count(3.0f, ProjectileHitKind::Pawn) != 0;
        armour = armour || count(12.0f, ProjectileHitKind::Armor) != 0;
    }
    CHECK(grunts > 160);
    CHECK(grunts < 240);
    CHECK(!weak);
    CHECK(!armour);
}

TEST_CASE("sound: voice cues carry their rules") {
    DefDatabase db;
    if (!soundTestLoad(db)) { CHECK(false); return; }
    const Def* hit = db.find("SoundCues", "Voice_FemHit");
    const Def* scream = db.find("SoundCues", "Voice_FemScream");
    if (hit == nullptr || scream == nullptr) { CHECK(false); return; }
    CHECK(hit->number("chance", 0.0) == doctest::Approx(0.5));
    CHECK(hit->number("minDamage", 0.0) == doctest::Approx(3.0));
    CHECK(hit->number("cooldown", 0.0) == doctest::Approx(5.0));
    CHECK(scream->number("cooldown", 0.0) == doctest::Approx(0.0));
    CHECK(scream->integer("priority", 3) == 0);
}

TEST_CASE("sound: lovin sounds by who is in the bed") {
    DefDatabase db;
    if (!soundTestLoad(db)) { CHECK(false); return; }
    using G = SoundGender;
    CHECK(soundLovinCue(G::Male, G::Female) == "Voice_LovinCouple");
    CHECK(soundLovinCue(G::Female, G::Male) == "Voice_LovinCouple");
    CHECK(soundLovinCue(G::Female, G::Female) == "Voice_LovinFem");
    CHECK(soundLovinCue(G::Female, G::Unknown) == "Voice_LovinFem");  // a woman alone
    CHECK(soundLovinCue(G::Male, G::Male).empty());
    CHECK(soundLovinCue(G::Male, G::Unknown).empty());
    CHECK(soundLovinCue(G::Unknown, G::Unknown).empty());
    for (const char* cue : {"Voice_LovinCouple", "Voice_LovinFem", "Amb_Birds_Tropical", "Amb_Tropical_Day", "Amb_Tropical_Night"}) {
        CHECK_MESSAGE(db.find("SoundCues", cue) != nullptr, cue);
    }
    // Through a closed room it must not carry far: a short range.
    CHECK(db.find("SoundCues", "Voice_LovinCouple")->number("range", 0.0) <= 15.0);
    const Def* rain = db.find("Biomes", "TropicalRainforest");
    if (rain == nullptr) { CHECK(false); return; }
    CHECK(soundSlot(*rain, "birds") == "Amb_Birds_Tropical");
    CHECK(soundSlot(*rain, "night") == "Amb_Tropical_Night");
}

TEST_CASE("sound: melee blows sound by what strikes what") {
    DefDatabase db;
    if (!soundTestLoad(db)) { CHECK(false); return; }
    const DefId club = db.idOf("Things", "Melee_Club");
    const DefId mace = db.idOf("Things", "Melee_Mace");
    const DefId knife = db.idOf("Things", "Melee_Knife");
    const DefId steel = db.idOf("Things", "Steel");
    const DefId wood = db.idOf("Things", "WoodLog");
    CHECK(soundMaterialOf(db, steel) == "Steel");
    CHECK(soundMaterialOf(db, wood) == "Wood");
    CHECK(soundMaterialOf(db, club) == "Wood");
    CHECK(soundMaterialOf(db, mace) == "Steel");
    Event e;
    e.type = EventType::MeleeHit;
    e.hit = ProjectileHitKind::Pawn;
    e.message = "hit";
        // sneed 2026-12-07: every blunt weapon in flesh is the meaty set, whatever it is made of.
    e.def = club;
    CHECK(soundMeleeCue(db, e) == "Hit_Blunt_Flesh");
    e.stuff = steel;
    CHECK(soundMeleeCue(db, e) == "Hit_Blunt_Flesh");
    e.stuff = DefId{};
    e.def = mace;
    CHECK(soundMeleeCue(db, e) == "Hit_Blunt_Flesh");
    // A light blade in flesh (sneed 2026-11-28): the knife, the gladius and the reaper's arms pick from sneed's own set;
    // a heavier blade sounds like itself.
    e.def = knife;
    CHECK(soundMeleeCue(db, e) == "Hit_Blade_Flesh");
    e.def = db.idOf("Things", "Melee_Gladius");
    CHECK(soundMeleeCue(db, e) == "Hit_Blade_Flesh");
    e.def = db.idOf("Things", "Mech_Scyther");
    CHECK(soundMeleeCue(db, e) == "Hit_Blade_Flesh");
    e.def = db.idOf("Things", "Melee_Longsword");
    CHECK(soundMeleeCue(db, e) == "Flesh_Cut");
    e.def = knife;
    // Parried by a wooden club, blocked by a steel shield, turned by armour, into a wall or rock.
    e.def = mace;
    e.message = "blocked";
    e.struckDef = club;
    e.struckStuff = wood;
    CHECK(soundMeleeCue(db, e) == "Hit_Blunt_Wood");  // the blunt set by what is struck (sneed 2026-11-23)
    e.def = club;
    e.struckStuff = steel;
    CHECK(soundMeleeCue(db, e) == "Hit_Blunt_Steel");
    e.message = "deflected";
    e.hit = ProjectileHitKind::Armor;
    e.struckDef = DefId{};
    e.struckStuff = DefId{};
    CHECK(soundMeleeCue(db, e) == "Hit_Blunt_Steel");
    e.message = "missed";
    e.hit = ProjectileHitKind::None;
    CHECK(soundMeleeCue(db, e).empty());  // a swing through air
    // Into rock or a wall the sim says "missed" (no pawn struck) with what it hit.
    e.hit = ProjectileHitKind::Rock;
    e.def = knife;
    e.stuff = steel;
    CHECK(soundMeleeCue(db, e) == "Hit_Sharp_Stone");  // a blade: the sharp set
    e.hit = ProjectileHitKind::Building;
    e.struckDef = db.idOf("Things", "Wall");
    e.struckStuff = wood;
    CHECK(soundMeleeCue(db, e) == "Hit_Sharp_Wood");
    // Every pairing has its cue.
    for (const char* w : {"Wood", "Steel"}) {
        for (const char* s2 : {"Flesh", "Wood", "Steel", "Stone"}) {
            CHECK_MESSAGE(db.find("SoundCues", std::string("Hit_") + w + "_" + s2) != nullptr, w << " " << s2);
        }
    }
    // Fists: a punch on a body, a clang on plate.
    e = Event();
    e.type = EventType::MeleeHit;
    e.def = db.idOf("Things", "Human");
    e.hit = ProjectileHitKind::Pawn;
    e.message = "hit";
    CHECK(soundMeleeCue(db, e) == "Punch");
    e.message = "deflected";
    e.hit = ProjectileHitKind::Armor;
    CHECK(soundMeleeCue(db, e) == "Melee_Clang");
}

TEST_CASE("sound: a sword on a raised shield is a short knock, not a ringing clash (sneed 2026-11-28)") {
    DefDatabase db;
    if (!soundTestLoad(db)) { CHECK(false); return; }
    Event e;
    e.type = EventType::MeleeHit;
    e.def = db.idOf("Things", "Melee_Gladius");
    e.stuff = db.idOf("Things", "Steel");
    e.message = "blocked";
    e.hit = ProjectileHitKind::Armor;
    e.struckDef = db.idOf("Things", "Apparel_ShieldMedium");
    e.struckStuff = db.idOf("Things", "Steel");
    CHECK(soundMeleeCue(db, e) == "Block_Shield");
    // Blade on blade (a weapon's guard) keeps the clash.
    e.struckDef = db.idOf("Things", "Melee_Gladius");
    CHECK(soundMeleeCue(db, e) != "Block_Shield");
}

TEST_CASE("sound: shots and blasts have a far layer and carry like real ones") {
    DefDatabase db;
    if (!soundTestLoad(db)) { CHECK(false); return; }
    for (const char* shot : {"AG_Shot_Revolver", "Shot_Pistol", "Shot_Rifle", "Shot_Shotgun", "AG_Shot_AssaultRifle", "Shot_Turret",
                             "Explosion_Blast", "Explosion_Fire"}) {
        const Def* c = db.find("SoundCues", shot);
        if (c == nullptr) { CHECK_MESSAGE(false, shot); continue; }
        CHECK_MESSAGE(db.find("SoundCues", c->text("far")) != nullptr, shot);
        CHECK_MESSAGE(c->number("farFrom") > 0.0, shot);
        CHECK_MESSAGE(c->number("range") >= 1000.0, shot);  // a gunshot carries a kilometre and more
    }
    CHECK(db.find("SoundCues", "Shot_Rifle")->number("range") > db.find("SoundCues", "Shot_Pistol")->number("range"));
    // Astra's gun sounds (sneed 2026-12-15, data/defs/SoundCues/GunsAstra.json): each shot turns into its own distant
    // version far off. Its files hold their own outdoor tail: `alsoPlays` would mix bare tails into the gun's shots.
    for (const DefId id : db.idsOfKind("SoundCues")) {
        const Def* c = &db.get(id);
        const std::string name = c->defName();
        if (name.rfind("AG_Shot_", 0) != 0) {
            continue;
        }
        const std::string gun = name.substr(8);
        CHECK_MESSAGE(c->text("far") == "AG_ShotDistant_" + gun, name);
        CHECK_MESSAGE(c->text("alsoPlays").empty(), name);
    }
    CHECK(db.find("SoundCues", "Explosion_Blast")->number("range") > db.find("SoundCues", "Shot_Rifle")->number("range"));
}

// sneed, 2026-11-20 (docs/design/sound.md "Every weapon, surface and job").
TEST_CASE("sound: every gun sounds like itself") {
    DefDatabase db;
    if (!soundTestLoad(db)) { CHECK(false); return; }
    const auto shotOf = [&](const char* gun) {
        Event shot;
        shot.type = EventType::ShotFired;
        shot.def = db.idOf("Things", gun);
        return soundTestPlay(db, shot).at(0).cue;
    };
    CHECK(shotOf("Gun_Autopistol") == "AG_Shot_Autopistol");
    CHECK(shotOf("Gun_MachinePistol") == "AG_Shot_MachinePistol");
    CHECK(shotOf("Gun_HeavySMG") == "AG_Shot_HeavySMG");
    CHECK(shotOf("Gun_AssaultRifle") == "AG_Shot_AssaultRifle");
    CHECK(shotOf("Gun_LMG") == "AG_Shot_LMG");
    CHECK(shotOf("Gun_Minigun") == "AG_Shot_Minigun");
    CHECK(shotOf("Gun_SniperRifle") == "AG_Shot_SniperRifle");
    CHECK(shotOf("Gun_ChainShotgun") == "AG_Shot_ChainShotgun");
    CHECK(shotOf("Gun_ChargeRifle") == "AG_Shot_ChargeRifle");
    CHECK(shotOf("Gun_ShortBow") == "Shot_Bow");
    CHECK(shotOf("Gun_Greatbow") == "Shot_Greatbow");
    CHECK(shotOf("Gun_Pila") == "Throw_Pila");
    CHECK(shotOf("Gun_TripleRocketLauncher") == "AG_Shot_TripleRocketLauncher");
    CHECK(shotOf("Gun_GrenadeLauncher") == "AG_Shot_GrenadeLauncher");
    CHECK(shotOf("Gun_AutocannonTurret") == "Shot_Autocannon");
    CHECK(shotOf("Gun_Mortar") == "Shot_Mortar");
    // No two hand guns of different kinds share a cue.
    std::vector<std::string> seen;
    for (const char* g : {"Gun_Revolver", "Gun_Autopistol", "Gun_MachinePistol", "Gun_HeavySMG", "Gun_BoltActionRifle", "Gun_PumpShotgun",
                          "Gun_AssaultRifle", "Gun_LMG", "Gun_Minigun", "Gun_SniperRifle", "Gun_ChainShotgun", "Gun_ChargeRifle",
                          "Gun_ShortBow", "Gun_Greatbow", "Gun_Pila"}) {
        const std::string cue = shotOf(g);
        CHECK_MESSAGE(std::find(seen.begin(), seen.end(), cue) == seen.end(), g << " shares " << cue);
        seen.push_back(cue);
    }

    // The tech shotgun: a tap has its own smaller shot, a charged one the full blast; both vent after.
    Event coil;
    coil.type = EventType::ShotFired;
    coil.thing = static_cast<Entity>(3);
    coil.def = db.idOf("Things", "Gun_TechShotgun");
    CHECK(soundTestPlay(db, coil).at(0).cue == "AG_ShotTap_TechShotgun");
    coil.amount = 1.0f;
    CHECK(soundTestPlay(db, coil).at(0).cue == "AG_Shot_TechShotgun");
    CHECK(soundTestPlay(db, coil).back().cue == "AG_TechShotgun_Vent");

    // A firearm's spent case tinkles half a second later; a bow throws none.
    Event shot;
    shot.type = EventType::ShotFired;
    shot.thing = static_cast<Entity>(3);
    shot.def = db.idOf("Things", "Gun_AssaultRifle");
    auto plays = soundTestPlay(db, shot);
    if (plays.size() != 2) { CHECK(plays.size() == 2); return; }
    CHECK(plays[1].cue == "Gun_Shell");
    CHECK(plays[1].delay > 0.2f);
    shot.def = db.idOf("Things", "Gun_RecurveBow");
    CHECK(soundTestPlay(db, shot).size() == 1);
    // The pump shotgun is racked after each shot (sneed 2026-11-24): heard with the pump's own motion (reloading.md).
    shot.def = db.idOf("Things", "Gun_PumpShotgun");
    const auto pumped = soundTestPlay(db, shot);
    if (pumped.size() != 2) { CHECK(pumped.size() == 2); return; }
    CHECK(pumped[0].cue == "AG_Shot_PumpShotgun");
}

TEST_CASE("sound: bullets and arrows sound by what they strike") {
    DefDatabase db;
    if (!soundTestLoad(db)) { CHECK(false); return; }
    Event hit;
    hit.type = EventType::ProjectileHit;
    hit.def = db.idOf("Projectiles", "Bullet_AssaultRifle");
    hit.hit = ProjectileHitKind::Ground;
    CHECK(soundImpactCue(db, hit) == "Impact_Dirt");
    const SoundStepAt water = [](CellPos) { return std::string("Step_Water"); };
    const SoundStepAt sand = [](CellPos) { return std::string("Step_Sand"); };
    const SoundStepAt floor = [](CellPos) { return std::string("Step_Wood"); };
    CHECK(soundImpactCue(db, hit, water) == "Impact_Water");
    CHECK(soundImpactCue(db, hit, sand) == "Impact_Sand");
    CHECK(soundImpactCue(db, hit, floor) == "Impact_Wood");
    // A wall by its stuff: wood, steel, stone; a wall that says nothing is stone.
    hit.hit = ProjectileHitKind::Building;
    hit.struckDef = db.idOf("Things", "Wall");
    hit.struckStuff = db.idOf("Things", "WoodLog");
    CHECK(soundImpactCue(db, hit) == "Impact_Wood");
    hit.struckStuff = db.idOf("Things", "Steel");
    {
        // A steel wall has its own (Codex Astra 6.3's): a clang, now and then a whine off it.
        const std::string steel = soundImpactCue(db, hit);
        CHECK((steel == "SteelWall_Bullet" || steel == "SteelWall_Ricochet"));
    }
    hit.struckDef = db.idOf("Things", "Door");
    CHECK(soundImpactCue(db, hit) == "Impact_Steel");
    hit.struckDef = db.idOf("Things", "Wall");
    hit.struckStuff = db.idOf("Things", "BlocksGranite");
    CHECK(soundImpactCue(db, hit) == "Impact_Stone");
    hit.struckStuff = DefId{};
    hit.struckDef = DefId{};
    CHECK(soundImpactCue(db, hit) == "Impact_Stone");
    // A tree trunk is wood.
    hit.hit = ProjectileHitKind::Plant;
    CHECK(soundImpactCue(db, hit) == "Impact_Wood");
    hit.hit = ProjectileHitKind::Pawn;
    CHECK(soundImpactCue(db, hit) == "Flesh_Bullet");

    // Arrows thunk into flesh and wood; steel rings like stone.
    hit.def = db.idOf("Projectiles", "Arrow_Recurve");
    CHECK(soundImpactCue(db, hit) == "Arrow_Flesh");
    hit.hit = ProjectileHitKind::Ground;
    CHECK(soundImpactCue(db, hit) == "Arrow_Dirt");
    hit.hit = ProjectileHitKind::Plant;
    CHECK(soundImpactCue(db, hit) == "Arrow_Wood");
    hit.hit = ProjectileHitKind::Ground;
    hit.hit = ProjectileHitKind::Armor;
    CHECK(soundImpactCue(db, hit) == "Arrow_Stone");
    hit.hit = ProjectileHitKind::Building;
    hit.struckStuff = db.idOf("Things", "WoodLog");
    CHECK(soundImpactCue(db, hit) == "Arrow_Wood");

    // A pila (sneed 2026-12-07): its steel point rings on plate (and a machine, struck as armour), drives into flesh, and
    // otherwise lands like an arrow.
    hit.def = db.idOf("Projectiles", "Spear_Pila");
    hit.struckStuff = DefId{};
    hit.hit = ProjectileHitKind::Armor;
    CHECK(soundImpactCue(db, hit) == "Pila_Steel");
    hit.hit = ProjectileHitKind::Pawn;
    CHECK(soundImpactCue(db, hit) == "Pila_Flesh");
    hit.hit = ProjectileHitKind::Plant;
    CHECK(soundImpactCue(db, hit) == "Arrow_Wood");

    // A bullet off rock whines away a quarter of the time, decided by the hit itself.
    hit.def = db.idOf("Projectiles", "Bullet_AssaultRifle");
    hit.hit = ProjectileHitKind::Rock;
    int ricochets = 0;
    for (int i = 0; i < 400; ++i) {
        hit.x = static_cast<float>(i) * 0.37f;
        hit.y = static_cast<float>(i % 17);
        const auto plays = soundTestPlay(db, hit);
        ricochets += (plays.size() == 2 && plays[1].cue == "Ricochet") ? 1 : 0;
    }
    CHECK(ricochets > 60);
    CHECK(ricochets < 140);
    // Never off flesh or an arrow.
    hit.hit = ProjectileHitKind::Pawn;
    CHECK(soundTestPlay(db, hit).size() == 1);
}

TEST_CASE("sound: blasts by what burst, with debris after a big one") {
    DefDatabase db;
    if (!soundTestLoad(db)) { CHECK(false); return; }
    Event boom;
    boom.type = EventType::Explosion;
    boom.def = db.idOf("DamageTypes", "Bomb");
    boom.amount = 1.9f;
    auto plays = soundTestPlay(db, boom);
    CHECK(plays.at(0).cue == "Explosion_Blast");
    CHECK(plays.size() == 1);  // a small one throws no debris
    boom.struckDef = db.idOf("Projectiles", "Bullet_Shell_HighExplosive");
    boom.amount = 2.9f;
    plays = soundTestPlay(db, boom);
    CHECK(plays.at(0).cue == "Explosion_Mortar");
    if (plays.size() != 2) { CHECK(plays.size() == 2); return; }
    CHECK(plays[1].cue == "Explosion_Debris");
    CHECK(plays[1].delay > 0.0f);
    boom.struckDef = db.idOf("Projectiles", "Rocket_Doomsday");
    boom.amount = 7.8f;
    CHECK(soundTestPlay(db, boom).at(0).cue == "Explosion_Large");
    boom.struckDef = DefId{};
    CHECK(soundTestPlay(db, boom).at(0).cue == "Explosion_Large");  // big by its size alone
    boom.struckDef = db.idOf("Projectiles", "Shell_EMP");
    boom.amount = 3.5f;
    plays = soundTestPlay(db, boom);
    CHECK(plays.at(0).cue == "Explosion_EMP");
    CHECK(plays.size() == 1);
    boom.struckDef = db.idOf("Projectiles", "Shell_Smoke");
    CHECK(soundTestPlay(db, boom).at(0).cue == "Explosion_Smoke");
}

TEST_CASE("sound: gore, a felled tree and the work by the job") {
    DefDatabase db;
    if (!soundTestLoad(db)) { CHECK(false); return; }
    const Entity pawn = static_cast<Entity>(7);
    const DefId human = db.idOf("Things", "Human");
    const SoundDefOf defOf = [&](Entity e) { return e == pawn ? human : DefId{}; };
    Event lost;
    lost.type = EventType::PawnPartLost;
    lost.thing = pawn;
    lost.message = "Leg";
    auto plays = soundTestPlay(db, lost, defOf);
    const auto has = [&](const char* cue) {
        return std::any_of(plays.begin(), plays.end(), [&](const SoundPlay& p) { return p.cue == cue; });
    };
    CHECK(has("Gore_Sever"));
    CHECK(has("Gore_Splat"));
    lost.message = "Head";
    plays = soundTestPlay(db, lost, defOf);
    CHECK(has("Gore_Decap"));

    Event felled;
    felled.type = EventType::PlantRemoved;
    felled.message = "felled";
    felled.cell = {2, 3, 0};
    CHECK(soundTestPlay(db, felled).at(0).cue == "Tree_Fall");
    felled.message = "cut";
    CHECK(soundTestPlay(db, felled).empty());

    Event act;
    act.type = EventType::PawnAction;
    act.thing = pawn;
    act.action = PawnAction::Cut;
    act.cell = {4, 4, 0};
    act.struckDef = db.idOf("Things", "Plant_TreeOak");
    CHECK(soundTestPlay(db, act).at(0).cue == "Work_Chop");
    act.struckDef = db.idOf("Things", "Plant_Grass");
    CHECK(soundTestPlay(db, act).at(0).cue == "Work_PlantCut_Small");  // by size (sneed 2026-12-03)
    act.struckDef = db.idOf("Things", "Plant_Bush");
    CHECK(soundTestPlay(db, act).at(0).cue == "Work_PlantCut_Medium");
    act.struckDef = db.idOf("Things", "Plant_Bamboo");
    CHECK(soundTestPlay(db, act).at(0).cue == "Work_Chop");  // bamboo is felled like a tree
    act.action = PawnAction::Build;
    act.message = "earth";
    CHECK(soundTestPlay(db, act).at(0).cue == "Work_Earthworks");
    act.message.clear();
    act.stuff = db.idOf("Things", "Steel");
    CHECK(soundTestPlay(db, act).at(0).cue == "Work_Build_Steel");  // no frame to name: by its stuff
    act.stuff = db.idOf("Things", "WoodLog");
    CHECK(soundTestPlay(db, act).at(0).cue == "Work_Build_Wood");
    act.stuff = colony::DefId{};
    act.action = PawnAction::Cut;
    act.action = PawnAction::Harvest;
    act.message = "sow";
    CHECK(soundTestPlay(db, act).at(0).cue == "Work_Sow");
    act.message.clear();
    CHECK(soundTestPlay(db, act).at(0).cue == "Work_Harvest");
    act.action = PawnAction::Deconstruct;
    CHECK(soundTestPlay(db, act).at(0).cue == "Work_Deconstruct");
    act.action = PawnAction::Repair;
    CHECK(soundTestPlay(db, act).at(0).cue == "Work_Repair");
    act.action = PawnAction::LieDown;
    CHECK(soundTestPlay(db, act).empty());  // on the ground: no creak
    act.target = static_cast<Entity>(11);
    CHECK(soundTestPlay(db, act).at(0).cue == "Bed_Creak");
}

TEST_CASE("sound: a man grunts and screams too") {
    DefDatabase db;
    if (!soundTestLoad(db)) { CHECK(false); return; }
    const Entity pawn = static_cast<Entity>(7);
    const DefId human = db.idOf("Things", "Human");
    const SoundDefOf defOf = [&](Entity e) { return e == pawn ? human : DefId{}; };
    const SoundGenderOf man = [](Entity) { return SoundGender::Male; };
    Event down;
    down.type = EventType::PawnDowned;
    down.thing = pawn;
    std::vector<SoundPlay> out;
    soundForEvent(db, down, defOf, out, man);
    CHECK(std::any_of(out.begin(), out.end(), [](const SoundPlay& p) { return p.cue == "Voice_MaleScream" && p.voice == SoundVoice::Scream; }));
}

TEST_CASE("sound: what a step says about the ground") {
    CHECK(soundSurfaceOfStep("Step_Grass") == "Dirt");
    CHECK(soundSurfaceOfStep("Step_Mud") == "Dirt");
    CHECK(soundSurfaceOfStep("Step_Sand") == "Sand");
    CHECK(soundSurfaceOfStep("Step_Water") == "Water");
    CHECK(soundSurfaceOfStep("Step_Tile") == "Stone");
    CHECK(soundSurfaceOfStep("Step_Wood") == "Wood");
}

TEST_CASE("sound: people lying downed beg and groan; mechanoids and chitinids have their own sounds") {
    DefDatabase db;
    if (!soundTestLoad(db)) { CHECK(false); return; }
    const Def* human = db.find("Things", "Human");
    if (human == nullptr) { CHECK(false); return; }
    CHECK(soundDownedVoice(*human, SoundGender::Female) == "Voice_FemDowned");
    CHECK(soundDownedVoice(*human, SoundGender::Male) == "Voice_MaleDowned");
    CHECK(soundDownedVoice(*human, SoundGender::Unknown).empty());
    for (const char* cue : {"Voice_FemDowned", "Voice_MaleDowned"}) {
        const Def* c = db.find("SoundCues", cue);
        if (c == nullptr) { CHECK_MESSAGE(false, cue); continue; }
        CHECK(c->number("every.0", 0.0) >= 3.0);  // now and then, not a constant drone
        CHECK(c->number("every.1", 0.0) > c->number("every.0", 0.0));
        CHECK(c->integer("priority", 3) == 1);
    }
    const Def* scyther = db.find("Things", "Mech_Scyther");
    const Def* spider = db.find("Things", "Megaspider");
    if (scyther == nullptr || spider == nullptr) { CHECK(false); return; }
    CHECK(soundSlot(*scyther, "idle") == "Animal_Mech_Idle");
    CHECK(soundSlot(*scyther, "hurt") == "Animal_Mech_Hurt");
    CHECK(soundSlot(*scyther, "death") == "Animal_Mech_Death");
    CHECK(soundSlot(*spider, "idle") == "Animal_Chitinid_Idle");
    CHECK(soundSlot(*spider, "death") == "Animal_Chitinid_Death");
    CHECK(soundDownedVoice(*scyther, SoundGender::Unknown).empty());
}

TEST_CASE("sound: the Guess uses its own voice once it is there, the hive insects' until then") {
    DefDatabase db;
    if (!soundTestLoad(db)) { CHECK(false); return; }
    const Def* guess = db.find("Things", "PartyGuess");
    if (guess == nullptr) { CHECK(false); return; }
    const bool own = db.find("SoundCues", "Guess_Idle") != nullptr;
    CHECK(soundSlot(*guess, "idle") == (own ? "Guess_Idle" : "Animal_Chitinid_Idle"));
    CHECK(soundSlot(*guess, "hurt") == (own ? "Guess_Hurt" : "Animal_Chitinid_Hurt"));
    CHECK(soundSlot(*guess, "downed") == (own ? "Guess_Pain" : "Animal_Chitinid_Hurt"));
    CHECK(soundSlot(*guess, "death") == (own ? "Guess_Death" : "Animal_Chitinid_Death"));
    const DefId guessId = guess->id();
    const SoundDefOf defOf = [guessId](Entity) { return guessId; };
    Event swing;
    swing.type = EventType::MeleeSwing;
    swing.thing = static_cast<Entity>(5);
    std::vector<SoundPlay> out;
    soundForEvent(db, swing, defOf, out);
    CHECK(std::any_of(out.begin(), out.end(), [](const SoundPlay& p) { return p.cue == "Guess_Effort"; }) == own);
}

TEST_CASE("sound: the hive queen has a voice of her own, and her call is heard") {
    DefDatabase db;
    if (!soundTestLoad(db)) { CHECK(false); return; }
    const Def* queen = db.find("Things", "Chitinid_Queen");
    const Def* hive = db.find("Things", "Hive");
    if (queen == nullptr || hive == nullptr) { CHECK(false); return; }
    CHECK(soundSlot(*queen, "idle") == "Queen_Idle");
    CHECK(soundSlot(*queen, "hurt") == "Queen_Hurt");
    CHECK(soundSlot(*queen, "death") == "Queen_Death");
    CHECK(soundSlot(*hive, "life") == "Hive_Hum");
    Event e;
    e.type = EventType::MoundNews;
    e.message = "queencall";
    e.def = queen->id();
    std::vector<SoundPlay> out;
    soundForEvent(db, e, {}, out);
    CHECK(out.size() == 1);
    if (!out.empty()) CHECK(out.front().cue == "Queen_Call");
    out.clear();
    e.message = "grown";
    soundForEvent(db, e, {}, out);
    CHECK(out.empty());
}

TEST_CASE("sound: a corpse makes no vocals when shot or hit, but the blow itself still sounds (sneed 2026-11-22)") {
    DefDatabase db;
    if (!soundTestLoad(db)) { CHECK(false); return; }
    const Entity woman = static_cast<Entity>(11);
    const DefId human = db.idOf("Things", "Human");
    const SoundDefOf defOf = [&](Entity e) { return e == woman ? human : DefId{}; };
    const SoundGenderOf genderOf = [&](Entity) { return SoundGender::Female; };
    bool alive = true;
    const SoundAliveOf aliveOf = [&](Entity) { return alive; };
    Event mh;
    mh.type = EventType::MeleeHit;
    mh.def = db.idOf("Things", "Melee_Club");
    mh.message = "hit";
    mh.hit = ProjectileHitKind::Pawn;
    mh.target = woman;
    mh.amount = 8.0f;
    int livingGrunts = 0;
    int deadGrunts = 0;
    int deadOther = 0;
    for (int i = 0; i < 100; ++i) {
        mh.x = static_cast<float>(i) * 0.37f;
        for (const bool a : {true, false}) {
            alive = a;
            std::vector<SoundPlay> out;
            soundForEvent(db, mh, defOf, out, genderOf, {}, aliveOf);
            for (const SoundPlay& p : out) {
                if (p.voice != SoundVoice::None) {
                    (a ? livingGrunts : deadGrunts) += 1;
                } else if (!a) {
                    ++deadOther;
                }
            }
        }
    }
    CHECK(livingGrunts > 20);
    CHECK(deadGrunts == 0);
    CHECK(deadOther >= 100);  // the club on flesh still sounds
    // A part torn off a corpse: the gore sounds, no hurt cry.
    Event lost;
    lost.type = EventType::PawnPartLost;
    lost.thing = woman;
    lost.message = "Arm";
    alive = false;
    std::vector<SoundPlay> out;
    soundForEvent(db, lost, defOf, out, genderOf, {}, aliveOf);
    for (const SoundPlay& p : out) {
        CHECK(p.voice == SoundVoice::None);
        CHECK(p.cue.rfind("Voice_", 0) != 0);
    }
}

TEST_CASE("sound: a machine struck rings like steel, by what struck it (sneed 2026-12-03)") {
    DefDatabase db;
    if (!soundTestLoad(db)) { CHECK(false); return; }
    const Entity machine = static_cast<Entity>(21);
    const Entity person = static_cast<Entity>(22);
    const DefId militor = db.idOf("Things", "Mech_Militor");
    const DefId human = db.idOf("Things", "Human");
    if (!militor.valid()) { CHECK(false); return; }
    const SoundDefOf defOf = [&](Entity e) { return e == machine ? militor : e == person ? human : DefId{}; };
    const auto cues = [&](const Event& e) {
        std::vector<std::string> out;
        for (const SoundPlay& p : soundTestPlay(db, e, defOf)) out.push_back(p.cue);
        return out;
    };
    const auto has = [](const std::vector<std::string>& v, const char* c) { return std::find(v.begin(), v.end(), c) != v.end(); };
    Event blow;
    blow.type = EventType::MeleeHit;
    blow.message = "hit";
    blow.hit = ProjectileHitKind::Pawn;
    blow.target = machine;
    blow.def = db.idOf("Things", "Melee_Mace");
    const auto mace = cues(blow);
    CHECK(has(mace, "Hit_Blunt_Steel"));
    CHECK(has(mace, "Melee_Clang"));
    blow.def = db.idOf("Things", "Melee_Longsword");
    CHECK(has(cues(blow), "Hit_Sharp_Steel"));
    blow.target = person;  // a person still sounds like flesh
    CHECK_FALSE(has(cues(blow), "Hit_Sharp_Steel"));
    Event shot;
    shot.type = EventType::ProjectileHit;
    shot.hit = ProjectileHitKind::Pawn;
    shot.target = machine;
    shot.def = db.idOf("Things", "Bullet_Revolver");
    CHECK(has(cues(shot), "Impact_Steel"));
}

TEST_CASE("sound: street props ring and break with their own sounds (sneed 2026-12-15)") {
    DefDatabase db;
    if (!soundTestLoad(db)) { CHECK(false); return; }
    // A bullet on a street light's pole rings like a pole, not a wall.
    Event hit;
    hit.type = EventType::ProjectileHit;
    hit.def = db.idOf("Projectiles", "Bullet_AssaultRifle");
    hit.hit = ProjectileHitKind::Building;
    hit.struckDef = db.idOf("Things", "StreetStreetLightSingle");
    CHECK(hit.struckDef.valid());
    CHECK(soundImpactCue(db, hit) == "Impact_Pole");
    // A plain wall keeps its stuff's sound.
    hit.struckDef = db.idOf("Things", "Wall");
    hit.struckStuff = db.idOf("Things", "BlocksGranite");
    CHECK(soundImpactCue(db, hit) == "Impact_Stone");
    // Wrecked, the lamp head bursts where it stood; a wall wrecked adds nothing of its own.
    Event wreck;
    wreck.type = EventType::BuildingWrecked;
    wreck.def = db.idOf("Things", "StreetStreetLightSingle");
    wreck.x = 10.0f;
    wreck.y = 12.0f;
    const auto plays = soundTestPlay(db, wreck);
    CHECK(plays.size() == 1);
    CHECK((!plays.empty() && plays[0].cue == "Lamp_Break"));
    wreck.def = db.idOf("Things", "Wall");
    CHECK(soundTestPlay(db, wreck).empty());
}

TEST_CASE("sound: steel walls ring, tear and crash with their own sounds") {
    DefDatabase db;
    if (!soundTestLoad(db)) { CHECK(false); return; }
    Event hit;
    hit.type = EventType::ProjectileHit;
    hit.def = db.idOf("Projectiles", "Bullet_AssaultRifle");
    hit.hit = ProjectileHitKind::Building;
    hit.struckDef = db.idOf("Things", "Wall");
    hit.struckStuff = db.idOf("Things", "Steel");
    int ricochets = 0;
    int bullets = 0;
    for (int i = 0; i < 200; ++i) {
        hit.x = 10.0f + static_cast<float>(i) * 0.37f;
        hit.amount = 12.0f;
        const std::string cue = soundImpactCue(db, hit);
        ricochets += cue == "SteelWall_Ricochet" ? 1 : 0;
        bullets += cue == "SteelWall_Bullet" ? 1 : 0;
    }
    CHECK(ricochets > 10);
    CHECK(ricochets < 80);
    CHECK(ricochets + bullets == 200);
    hit.amount = 40.0f;  // a heavy round goes through the 2 cm sheet
    CHECK(soundImpactCue(db, hit) == "SteelWall_Pierce");
    hit.def = db.idOf("Projectiles", "Arrow_Recurve");
    CHECK(soundImpactCue(db, hit) == "SteelWall_Blade");
    // A stone wall keeps the stone sounds.
    hit.def = db.idOf("Projectiles", "Bullet_AssaultRifle");
    hit.amount = 12.0f;
    hit.struckStuff = db.idOf("Things", "BlocksSandstone");
    CHECK(soundImpactCue(db, hit) == "Impact_Stone");

    // A wrecked steel wall tears, then crashes down.
    Event wreck;
    wreck.type = EventType::BuildingWrecked;
    wreck.def = db.idOf("Things", "Wall");
    wreck.message = "Steel";
    const auto plays = soundTestPlay(db, wreck);
    if (plays.size() != 2) { CHECK(plays.size() == 2); return; }
    CHECK(plays[0].cue == "SteelWall_Tear");
    CHECK(plays[1].cue == "SteelWall_Collapse");
    wreck.message = "BlocksGranite";
    CHECK(soundTestPlay(db, wreck).empty());
}

// The voices of the races (docs/design/voices.md).
TEST_CASE("voices: every lineage has a voice, every voice its cues") {
    DefDatabase db;
    if (!soundTestLoad(db)) { CHECK(false); return; }
    for (DefId id : db.idsOfKind("Lineages")) {
        const Def& race = db.get(id);
        for (const SoundGender gender : {SoundGender::Female, SoundGender::Male}) {
            if (gender == SoundGender::Male && race.flag("womenOnly")) continue;
            for (const char* kind : {"Hurt", "Pain", "Death", "Downed", "Anger", "Fear", "Attack", "Strong", "Vicious", "Block", "Plead", "Last"}) {
                CHECK_MESSAGE(!soundRaceCue(db, race.defName(), gender, kind).empty(), race.defName() << " " << kind);
                for (uint64_t who = 1; who <= 40; ++who) {
                    if (soundRaceCue(db, race.defName(), gender, kind, who).empty()) CHECK_MESSAGE(false, race.defName() << " " << kind << " of " << who);
                }
            }
        }
    }
    // A race nobody has given a voice sounds human; a thing with no gender has none.
    CHECK(soundRaceCue(db, "NoSuchRace", SoundGender::Male, "Pain") == "Voice_Baseline_M_Pain");
    CHECK(soundRaceCue(db, "", SoundGender::Female, "Pain") == "Voice_Baseline_F_Pain");
    CHECK(soundRaceCue(db, "Orcoid", SoundGender::Unknown, "Pain").empty());
}

TEST_CASE("voices: a race with several voices shares them out evenly, one each for life") {
    DefDatabase db;
    if (!soundTestLoad(db)) { CHECK(false); return; }
    std::map<std::string, int> heard;
    for (uint64_t id = 1; id <= 4000; ++id) {
        const std::string cue = soundRaceCue(db, "Harpy", SoundGender::Female, "Pain", id);
        ++heard[cue];
        CHECK(soundRaceCue(db, "Harpy", SoundGender::Female, "Pain", id) == cue);
        // The same woman in every kind of cry.
        CHECK(soundRaceCue(db, "Harpy", SoundGender::Female, "Anger", id) == cue.substr(0, cue.size() - 4) + "Anger");
    }
    CHECK(heard.size() == 4);  // sneed, 2026-12-24: A, B, D and E, an even chance
    for (const auto& [cue, times] : heard) CHECK_MESSAGE((times > 850 && times < 1150), cue << " " << times);
    CHECK(soundRaceCue(db, "Orcoid", SoundGender::Male, "Pain", 7) == "Voice_Orcoid_M_Pain");
}

TEST_CASE("voices: a race cries out in its own voice, a child never") {
    DefDatabase db;
    if (!soundTestLoad(db)) { CHECK(false); return; }
    const Entity pawn = static_cast<Entity>(21);
    const DefId human = db.idOf("Things", "Human");
    const SoundDefOf defOf = [&](Entity e) { return e == pawn ? human : DefId{}; };
    SoundPerson who;
    SoundGender gender = SoundGender::Male;
    const SoundGenderOf genderOf = [&](Entity) { return gender; };
    const SoundPersonOf personOf = [&](Entity) { return who; };
    const auto play = [&](const Event& e) {
        std::vector<SoundPlay> out;
        soundForEvent(db, e, defOf, out, genderOf, {}, {}, personOf);
        return out;
    };
    const auto voices = [&](const Event& e) {
        std::vector<SoundPlay> v;
        for (const SoundPlay& p : play(e)) if (p.voice != SoundVoice::None) v.push_back(p);
        return v;
    };
    const auto has = [](const std::vector<SoundPlay>& plays, const char* cue) {
        for (const SoundPlay& p : plays) if (p.cue == cue) return true;
        return false;
    };
    // The cue a hit of this size brings out, over many hits.
    const auto hit = [&](float amount) {
        Event wound;
        wound.type = EventType::PawnInjured;
        wound.thing = pawn;
        wound.amount = amount;
        std::string cue;
        for (int i = 0; i < 60; ++i) {
            wound.cell.x = i;
            for (const SoundPlay& p : voices(wound)) cue = p.cue;
        }
        return cue;
    };
    Event down;
    down.type = EventType::PawnDowned;
    down.thing = pawn;
    Event died;
    died.type = EventType::PawnDied;
    died.thing = pawn;
    died.message = "blood loss";
    Event hurt;
    hurt.type = EventType::PawnInjured;
    hurt.thing = pawn;
    hurt.amount = 8.0f;
    Event swing;
    swing.type = EventType::MeleeSwing;
    swing.thing = pawn;
    swing.def = db.idOf("Things", "Melee_Club");
    Event cornered;
    cornered.type = EventType::PawnAction;
    cornered.action = PawnAction::Cornered;
    cornered.thing = pawn;
    Event dive = cornered;
    dive.action = PawnAction::Dive;

    who.lineage = "Orcoid";
    CHECK(hit(8.0f) == "Voice_Orcoid_M_Hurt");
    CHECK(hit(20.0f) == "Voice_Orcoid_M_Pain");
    CHECK(has(voices(down), "Voice_Orcoid_M_Pain"));
    CHECK(has(voices(died), "Voice_Orcoid_M_Death"));
    CHECK(has(voices(cornered), "Voice_Orcoid_M_Anger"));
    CHECK(has(voices(dive), "Voice_Orcoid_M_Fear"));
    CHECK(!has(play(hurt), "Pawn_Hurt"));  // the general cry is a human's
    CHECK(!has(play(died), "Pawn_Death"));
    died.message = "hypothermia";
    CHECK(voices(died).empty());
    died.message = "blood loss";
    // A grunt at one blow in three (Unreal rolls), by how hard it is.
    const auto light = voices(swing);
    if (light.size() != 1) { CHECK(light.size() == 1); return; }
    CHECK(light[0].cue == "Voice_Orcoid_M_Attack");
    CHECK(light[0].voice == SoundVoice::Effort);
    CHECK(light[0].chance == doctest::Approx(1.0 / 3.0).epsilon(0.01));
    swing.count = 1;
    CHECK(voices(swing).at(0).cue == "Voice_Orcoid_M_Strong");
    CHECK(voices(swing).at(0).chance == light[0].chance);
    swing.count = 2;
    CHECK(voices(swing).at(0).cue == "Voice_Orcoid_M_Vicious");
    // A blow that fells somebody is roared at by the one who struck; one on a guard is grunted at by the one behind it.
    Event blow;
    blow.type = EventType::MeleeHit;
    blow.def = swing.def;
    blow.thing = pawn;
    blow.hit = ProjectileHitKind::Pawn;
    blow.message = "hit";
    CHECK(voices(blow).empty());
    blow.count = 4;
    CHECK(voices(blow).size() == 1);
    CHECK(has(voices(blow), "Voice_Orcoid_M_Vicious"));
    blow.count = 0;
    blow.thing = kNoEntity;
    blow.target = pawn;
    blow.message = "blocked";
    CHECK(has(voices(blow), "Voice_Orcoid_M_Block"));
    CHECK(voices(blow).at(0).voice == SoundVoice::Guard);
    Event shove;
    shove.type = EventType::ShieldShoved;
    shove.thing = pawn;
    CHECK(has(voices(shove), "Voice_Orcoid_M_Block"));
    // The waits: one for all three blows, the same length whichever was heard, and one for the guard.
    for (const char* kind : {"Attack", "Strong", "Vicious", "Block"}) {
        CHECK(db.find("SoundCues", std::string("Voice_Orcoid_M_") + kind)->number("cooldown", 0.0) == 10.0);
    }

    // Humans have a voice made from sneed's own recordings, and scream as they go down.
    who.lineage = "Baseline";
    gender = SoundGender::Female;
    CHECK(hit(8.0f) == "Voice_Baseline_F_Hurt");
    CHECK(hit(20.0f) == "Voice_Baseline_F_Pain");
    CHECK(has(voices(down), "Voice_Baseline_F_Death"));
    CHECK(has(voices(died), "Voice_Baseline_F_Death"));
    CHECK(!has(play(hurt), "Pawn_Hurt"));
    gender = SoundGender::Male;
    CHECK(has(voices(down), "Voice_Baseline_M_Death"));
    CHECK(has(voices(died), "Voice_Baseline_M_Death"));

    // A child is silent through all of it.
    who.child = true;
    const Def& body = db.get(human);
    for (const char* race : {"Baseline", "Orcoid"}) {
        who.lineage = race;
        CHECK(hit(8.0f).empty());
        CHECK(hit(20.0f).empty());
        for (const Event* e : {&down, &died, &hurt, &swing, &cornered, &dive, &blow, &shove}) CHECK(voices(*e).empty());
        CHECK(!has(play(hurt), "Pawn_Hurt"));
        CHECK(!has(play(died), "Pawn_Death"));
        CHECK(soundDownedVoice(db, body, SoundGender::Female, who).empty());
    }
    who.child = false;
    CHECK(soundDownedVoice(db, body, SoundGender::Female, who) == "Voice_Orcoid_F_Downed");
    CHECK(soundDownedVoice(db, body, SoundGender::Female, SoundPerson{}) == "Voice_Baseline_F_Downed");
}

TEST_CASE("voices: a bigger body speaks deeper, and nobody quite like the next") {
    DefDatabase db;
    if (!soundTestLoad(db)) { CHECK(false); return; }
    const SoundGender man = SoundGender::Male;
    for (uint64_t id = 1; id < 40; ++id) {
        const float small = soundVoicePitch(db, "Orcoid", man, 0.9f, id);
        const float usual = soundVoicePitch(db, "Orcoid", man, 1.0f, id);
        const float big = soundVoicePitch(db, "Orcoid", man, 1.15f, id);
        CHECK(small > usual);
        CHECK(usual > big);
        CHECK(usual == doctest::Approx(1.0f).epsilon(0.051));
        CHECK(usual == soundVoicePitch(db, "Orcoid", man, 1.0f, id));
        CHECK(soundVoicePitch(db, "Orcoid", man, 3.0f, id) > 0.7f);  // however big, still a voice
    }
    CHECK(soundVoicePitch(db, "Orcoid", man, 1.0f, 1) != soundVoicePitch(db, "Orcoid", man, 1.0f, 2));
    CHECK(soundVoicePitch(db, "Orcoid", SoundGender::Unknown, 1.0f, 1) == 1.0f);
}

// The whole world sounds (docs/design/sound.md, sneed 2026-12-27: "sounds we're missing too").
TEST_CASE("sound: every animal walks on its own kind of feet") {
    DefDatabase db;
    if (!soundTestLoad(db)) { CHECK(false); return; }
    const auto step = [&](const char* who, const char* ground) {
        const Def* d = db.find("Things", who);
        if (d == nullptr) { CHECK_MESSAGE(false, who); return std::string("?"); }
        return soundFeetCue(db, *d, ground);
    };
    CHECK(step("Human", "Step_Wood") == "Step_Wood");  // boots: the ground's own step
    CHECK(step("Horse", "Step_Asphalt") == "Step_Hoof_Hard");
    CHECK(step("Horse", "Step_Grass") == "Step_Hoof_Soft");
    CHECK(step("Horse", "Step_Mud") == "Step_Mud");
    CHECK(step("Husky", "Step_Tile") == "Step_Paw");
    CHECK(step("Raptor", "Step_Stone") == "Step_Claw_Hard");
    CHECK(step("Elephant", "Step_Grass") == "Step_Heavy");
    CHECK(step("TRex", "Step_Dirt") == "Step_Giant");
    CHECK(step("Megaspider", "Step_Stone") == "Step_Chitin");
    CHECK(step("Cobra", "Step_Dirt").empty());
    CHECK(soundHardGround("Step_Concrete"));
    CHECK(!soundHardGround("Step_Carpet"));
    // Whatever feet a def names have their cues.
    for (DefId id : db.idsOfKind("Things")) {
        const std::string feet = soundSlot(db.get(id), "feet");
        if (feet.empty() || feet == "None") continue;
        CHECK_MESSAGE(soundFeetCue(db, db.get(id), "Step_Stone") != "Step_Stone", db.get(id).defName());
        CHECK_MESSAGE(soundFeetCue(db, db.get(id), "Step_Grass") != "Step_Grass", db.get(id).defName());
    }
}

TEST_CASE("sound: bodies fall by their weight and the ground, whoever lay already does not") {
    DefDatabase db;
    if (!soundTestLoad(db)) { CHECK(false); return; }
    const Entity body = static_cast<Entity>(31);
    const auto fall = [&](const char* who, EventType type, float amount, const char* ground) {
        const DefId def = db.idOf("Things", who);
        Event e;
        e.type = type;
        e.thing = body;
        e.amount = amount;
        std::vector<SoundPlay> out;
        soundForEvent(db, e, [&](Entity t) { return t == body ? def : DefId{}; }, out, {}, [&](CellPos) { return std::string(ground); });
        for (const SoundPlay& p : out) {
            if (p.cue.rfind("Body_Fall", 0) == 0) {
                CHECK(p.delay > 0.0f);
                return p.cue;
            }
        }
        return std::string();
    };
    CHECK(fall("Human", EventType::PawnDowned, 0.0f, "Step_Grass") == "Body_Fall_Soft");
    CHECK(fall("Human", EventType::PawnKnockedDown, 0.0f, "Step_Concrete") == "Body_Fall_Hard");
    CHECK(fall("Human", EventType::PawnDied, 0.0f, "Step_Wood") == "Body_Fall_Hard");
    CHECK(fall("Human", EventType::PawnDied, 1.0f, "Step_Wood").empty());
    CHECK(fall("Elephant", EventType::PawnDied, 0.0f, "Step_Grass") == "Body_Fall_Giant");
    CHECK(fall("Squirrel", EventType::PawnDied, 0.0f, "Step_Grass").empty());
    CHECK(fall("Mech_Scyther", EventType::PawnDied, 0.0f, "Step_Tile").empty());  // machines have falls of their own
}

TEST_CASE("sound: letters and quests sound by what they bring, talents only once") {
    DefDatabase db;
    if (!soundTestLoad(db)) { CHECK(false); return; }
    const auto letter = [&](const char* def, int kind) {
        Event e;
        e.type = EventType::Letter;
        e.def = db.idOf("Letters", def);
        e.count = kind;
        const auto plays = soundTestPlay(db, e);
        if (plays.empty()) return std::string();
        CHECK(!plays[0].hasPos);  // no place: the player's own news
        return plays[0].cue;
    };
    const std::string threat = letter("", 0);
    CHECK((threat == "Letter_Threat" || threat == "Letter_Bad" || threat == "Letter_Good" || threat == "Letter_Plain"));
    std::map<std::string, int> kinds;
    for (int kind = 0; kind < 4; ++kind) ++kinds[letter("Break_Berserk", kind)];
    CHECK(kinds.size() >= 3);
    CHECK(kinds.count("Letter_Threat") == 1);
    CHECK(letter("TalentPoint", 0).empty());  // the point has its own sound
    CHECK(letter("CaravanDeath", 0) == "Letter_Death");
    Event quest;
    quest.type = EventType::QuestCompleted;
    CHECK(soundTestPlay(db, quest).at(0).cue == "Quest_Done");
}

TEST_CASE("sound: power, traps, drugs, clothes and caskets") {
    DefDatabase db;
    if (!soundTestLoad(db)) { CHECK(false); return; }
    const Entity thing = static_cast<Entity>(41);
    const auto power = [&](const char* who, const char* state) {
        const DefId def = db.idOf("Things", who);
        CHECK_MESSAGE(def.valid(), who);
        Event e;
        e.type = EventType::PowerChanged;
        e.thing = thing;
        e.message = state;
        return soundTestPlay(db, e, [&](Entity t) { return t == thing ? def : DefId{}; }).at(0).cue;
    };
    CHECK(power("Turret_Mini", "on") == "Turret_Wake");
    CHECK(power("Turret_Mini", "off") == "Power_Off");
    CHECK(power("StandingLamp", "on") == "Power_On");
    CHECK(power("Cooler", "on") == "Mach_StartUp");
    CHECK(power("Cooler", "off") == "Mach_WindDown");

    Event trap;
    trap.type = EventType::TrapSprung;
    trap.def = db.idOf("Things", "TrapIEDExplosive");
    CHECK(soundTestPlay(db, trap).at(0).cue == "Ied_Arm");
    trap.def = db.idOf("Things", "TrapSpike");
    CHECK(soundTestPlay(db, trap).at(0).cue == "Trap_Spring");

    Event drug;
    drug.type = EventType::PawnTookDrug;
    drug.thing = thing;
    drug.def = db.idOf("Things", "GoJuice");
    CHECK(soundTestPlay(db, drug).at(0).cue == "Drug_Inject");
    drug.def = db.idOf("Things", "Beer");
    CHECK(soundTestPlay(db, drug).at(0).cue == "Drink_Swallow");

    // Somebody lays a body down: a soft weight, not a dying cry.
    Event act;
    act.type = EventType::PawnAction;
    act.action = PawnAction::DropCorpse;
    CHECK(soundTestPlay(db, act).at(0).cue == "Body_Fall_Soft");

    const Entity piece = static_cast<Entity>(42);
    const auto wear = [&](const char* what, const char* how) {
        const DefId def = db.idOf("Things", what);
        CHECK_MESSAGE(def.valid(), what);
        Event e;
        e.type = EventType::JobEnded;
        e.job = JobType::WearApparel;
        e.thing = thing;
        e.target = piece;
        e.message = how;
        const auto plays = soundTestPlay(db, e, [&](Entity t) { return t == piece ? def : DefId{}; });
        return plays.empty() ? std::string() : plays[0].cue;
    };
    CHECK(wear("Apparel_FlakVest", "done") == "Gear_On");
    CHECK(wear("Apparel_TShirt", "done") == "Cloth_On");
    CHECK(wear("Apparel_TShirt", "cancelled").empty());

    Event pod;
    pod.type = EventType::FacilityNote;
    pod.thing = thing;
    const auto lid = soundTestPlay(db, pod, [&](Entity) { return db.idOf("Things", "CryptosleepCasket"); });
    if (lid.size() != 2) { CHECK(lid.size() == 2); return; }
    CHECK(lid[0].cue == "Cryo_Open");
    CHECK(lid[1].cue == "Cryo_Close");
    CHECK(lid[1].delay > lid[0].delay);
}

// sneed 2026-12-28: older recordings stay as another voice, "eating for louder eaters".
TEST_CASE("sound: about a third keep the older voice, and each keeps to their own") {
    DefDatabase db;
    if (!soundTestLoad(db)) { CHECK(false); return; }
    const Def* eat = db.find("SoundCues", "Work_Eat");
    if (eat == nullptr) { CHECK(false); return; }
    CHECK(eat->number("older", 0.0) == doctest::Approx(0.33));
    int loud = 0, booted = 0, both = 0;
    for (uint64_t who = 1; who <= 3000; ++who) {
        const bool eats = soundOlderTake("Work_Eat", who, 0.33);
        const bool steps = soundOlderTake("Step_Wood", who, 0.33);
        loud += eats ? 1 : 0;
        booted += steps ? 1 : 0;
        both += eats && steps ? 1 : 0;
        CHECK(soundOlderTake("Work_Eat", who, 0.33) == eats);
        CHECK(soundOlderTake("Step_Stone", who, 0.33) == steps);  // the same boots on every floor
        CHECK(soundOlderTake("Door_Open", who, 0.33) == soundOlderTake("Door_Close", who, 0.33));
        CHECK(!soundOlderTake("Work_Eat", who, 0.0));
    }
    CHECK(loud > 850);
    CHECK(loud < 1130);
    CHECK(booted > 850);
    CHECK(booted < 1130);
    CHECK(both < 450);  // a loud eater's boots are no louder for it
    // Shell feet are the hive's alone.
    for (DefId id : db.idsOfKind("Things")) {
        const Def& d = db.get(id);
        if (soundSlot(d, "feet") != "Chitin") continue;
        const std::string idle = soundSlot(d, "idle");
        CHECK_MESSAGE((idle == "Animal_Chitinid_Idle" || idle == "Queen_Idle"), d.defName());
    }
}
