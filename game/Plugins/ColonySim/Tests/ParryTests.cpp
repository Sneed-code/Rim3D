// The timed parry (docs/design/parry.md): when it works, what it does, who does it, and how it is drawn.
#include "ColonySim/Colonist.h"
#include "ColonySim/Combat.h"
#include "ColonySim/Commands.h"
#include "ColonySim/Defs.h"
#include "ColonySim/Health.h"
#include "ColonySim/Jobs.h"
#include "ColonySim/Melee.h"
#include "ColonySim/Parry.h"
#include "ColonySim/ParryArm.h"
#include "ColonySim/Replay.h"
#include "ColonySim/Save.h"
#include "ColonySim/Sim.h"
#include "ColonySim/Skills.h"
#include "ColonySim/Snapshot.h"
#include "ColonySim/Sound.h"
#include "ColonySim/Souls.h"
#include "ColonySim/Things.h"

#include <doctest.h>

#include <algorithm>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <memory>
#include <sstream>
#include <string>
#include <vector>

using namespace colony;

#define PARRY_REQUIRE(...)                                    \
    do {                                                      \
        const bool parryOk_ = static_cast<bool>(__VA_ARGS__); \
        CHECK_MESSAGE(parryOk_, #__VA_ARGS__);                \
        if (!parryOk_) {                                      \
            return;                                           \
        }                                                     \
    } while (0)

namespace {

std::shared_ptr<const DefDatabase> parryTestDefs() {
    static const std::shared_ptr<const DefDatabase> defs = [] {
        namespace fs = std::filesystem;
        const fs::path root = fs::path(COLONY_DATA_DIR);
        std::vector<fs::path> files;
        for (const auto& entry : fs::recursive_directory_iterator(root / "defs")) {
            if (entry.is_regular_file() && entry.path().extension() == ".json") {
                files.push_back(entry.path());
            }
        }
        std::sort(files.begin(), files.end());
        const auto read = [](const fs::path& file) {
            std::ifstream in(file, std::ios::binary);
            std::stringstream text;
            text << in.rdbuf();
            return text.str();
        };
        std::vector<DefSource> sources;
        for (const fs::path& file : files) {
            sources.push_back(DefSource{file.parent_path().filename().string(), file.filename().string(), read(file)});
        }
        auto db = std::make_shared<DefDatabase>();
        std::vector<std::string> errors;
        DefDatabase::build(sources, read(root / "tuning.json"), *db, errors);
        return db;
    }();
    return defs;
}

std::unique_ptr<Sim> parryTestSim(uint64_t seed) {
    SimSettings settings;
    settings.seed = seed;
    settings.mapSize = 64;
    settings.flatMap = true;
    return std::make_unique<Sim>(settings, parryTestDefs());
}

Entity parryTestPawn(Sim& sim, float x, float y, const char* weapon = nullptr) {
    const Entity pawn = sim.things().spawn("Human", CellPos{static_cast<int>(x), static_cast<int>(y), 0});
    Position& pos = sim.things().registry().get<Position>(pawn);
    pos.x = x;
    pos.y = y;
    if (weapon != nullptr) {
        sim.combat().equip(pawn, sim.things().make(sim.defs().idOf("Things", weapon)));
    }
    return pawn;
}

void parryTestFace(Sim& sim, Entity pawn, float x, float y) {
    Posture& p = sim.things().registry().get<Posture>(pawn);
    p.facingX = x;
    p.facingY = y;
}

// The player's colonist, facing east.
Entity parryTestHero(Sim& sim, float x, float y, const char* weapon) {
    const Entity hero = parryTestPawn(sim, x, y, weapon);
    sim.things().registry().emplace<Colonist>(hero);
    sim.jobs().addWorker(hero);
    sim.submit(ControlPawnCommand{hero});
    sim.step();
    parryTestFace(sim, hero, 1.0f, 0.0f);
    return hero;
}


SkillRecord parryTestSkill(int level) {
    SkillRecord skill;
    skill.def = "Melee";
    skill.level = level;
    return skill;
}

Melee& parryTestMelee(Sim& sim, Entity pawn) { return sim.things().registry().get_or_emplace<Melee>(pawn); }

float parryTestHurt(Sim& sim, Entity pawn) {
    float sum = 0.0f;
    if (const Health* body = sim.things().registry().try_get<Health>(pawn)) {
        for (const Injury& i : body->injuries) {
            sum += i.severity;
        }
        sum += 10.0f * static_cast<float>(body->missing.size());
    }
    return sum;
}

// Two people face to face; `foe` swings, `hero` (the player's) presses parry when `early` steps are left until the blow lands
// (-1: never). Everything about that one blow.
struct ParryTestBout {
    std::unique_ptr<Sim> sim;
    Entity hero = kNoEntity;
    Entity foe = kNoEntity;
    bool pressed = false;
    bool landed = false;
    std::string message;
    Event met;
    bool parried = false;
    float hurt = 0.0f;
    float staminaBefore = 0.0f;
    float staminaAfter = 0.0f;
};

struct ParryTestAsk {
    const char* mine = "Melee_Longsword";
    const char* theirs = "Melee_Gladius";
    int early = 4;
    bool heavy = false;
    float facing = 0.0f;  // degrees the hero looks away from the foe
    uint64_t seed = 5;
    std::vector<std::pair<const char*, double>> rules;
    void (*before)(ParryTestBout&) = nullptr;   // as the swing starts
    void (*atPress)(ParryTestBout&) = nullptr;  // just before the press
};

ParryTestBout parryTestBout(const ParryTestAsk& ask) {
    ParryTestBout b;
    b.sim = parryTestSim(ask.seed);
    Sim& sim = *b.sim;
    for (const auto& [name, value] : ask.rules) {
        CHECK(sim.melee().setParryRule(name, value));
    }
    b.hero = parryTestHero(sim, 30.5f, 30.5f, ask.mine);
    b.foe = parryTestPawn(sim, 31.8f, 30.5f, ask.theirs);
    sim.submit(SetFactionCommand{b.foe, 2});
    parryTestMelee(sim, b.hero).noDefendUntil = 1'000'000'000;  // nothing but the parry
    parryTestFace(sim, b.foe, -1.0f, 0.0f);
    MeleeCommand press;
    press.pawn = b.foe;
    press.target = b.hero;
    press.heavy = ask.heavy;
    sim.submit(press);
    sim.step();
    if (ask.before != nullptr) {
        ask.before(b);
    }
    for (int s = 0; s < 150 && !b.landed; ++s) {
        const float turn = ask.facing * 3.14159265f / 180.0f;
        if (ask.facing != 0.0f) {
            parryTestFace(sim, b.hero, std::cos(turn), std::sin(turn));
        }
        const Melee& swing = parryTestMelee(sim, b.foe);
        if (!b.pressed && ask.early >= 0 && swing.phase == MeleePhase::Windup && swing.stepsLeft <= ask.early) {
            if (ask.atPress != nullptr) {
                ask.atPress(b);
            }
            b.staminaBefore = sim.melee().stamina(b.hero);
            b.pressed = sim.melee().parry(b.hero);
            b.staminaAfter = sim.melee().stamina(b.hero);
        }
        sim.step();
        for (const Event& e : sim.events()) {
            if (e.type == EventType::MeleeParried && e.thing == b.hero) {
                b.parried = true;
                b.met = e;
            }
            if (e.type == EventType::MeleeHit && e.thing == b.foe) {
                b.landed = true;
                b.message = e.message;
            }
        }
    }
    b.hurt = parryTestHurt(sim, b.hero);
    return b;
}

}  // namespace

TEST_CASE("Parry: a press in the last moment before the blow lands stops it, costs stamina and makes the attacker reel") {
    for (const char* theirs : {"Melee_Gladius", "Melee_Longsword", "Melee_Club", "Melee_Spear", "Melee_Knife", "Melee_Zeushammer"}) {
        for (const char* mine : {"Melee_Gladius", "Melee_Longsword", "Melee_Spear"}) {
            CAPTURE(std::string(theirs));
            CAPTURE(std::string(mine));
            ParryTestAsk ask;
            ask.mine = mine;
            ask.theirs = theirs;
            ParryTestBout b = parryTestBout(ask);
            PARRY_REQUIRE(b.landed);
            CHECK(b.pressed);
            CHECK(b.parried);
            CHECK(b.met.count == 0);
            CHECK(b.message == "parried");
            CHECK(b.hurt == 0.0f);
            CHECK(b.staminaBefore - b.staminaAfter == doctest::Approx(b.sim->melee().parryRules().staminaCost));
            CHECK(b.sim->melee().soulsStunned(b.foe));
            // Briefly, and it opens no riposte.
            CHECK(parryTestMelee(*b.sim, b.foe).critImmuneUntil > parryTestMelee(*b.sim, b.foe).stunUntil - 1);
            for (int s = 0; s < b.sim->melee().parryRules().staggerSteps + 1; ++s) {
                b.sim->step();
            }
            CHECK_FALSE(b.sim->melee().soulsStunned(b.foe));
        }
    }
    // A knife (its base damage is halved in tuning.json) stops a sword its own size, and only softens the big ones.
    for (const auto& [theirs, soft] : {std::pair<const char*, int>{"Melee_Gladius", 0}, {"Melee_Longsword", 1}, {"Melee_Zeushammer", 1}}) {
        ParryTestAsk ask;
        ask.mine = "Melee_Knife";
        ask.theirs = theirs;
        ParryTestBout b = parryTestBout(ask);
        CHECK(b.parried);
        CHECK(b.met.count == soft);
    }
}

TEST_CASE("Parry: a move that can't be answered is stopped, but nobody reels and there is no counter") {
    for (const bool rule : {true, false}) {
        CAPTURE(rule);
        ParryTestAsk ask;
        ask.rules = {{"noAnswerMoves", rule ? 1.0 : 0.0}};
        ask.atPress = [](ParryTestBout& b) { parryTestMelee(*b.sim, b.foe).noAnswer = true; };
        ParryTestBout b = parryTestBout(ask);
        CHECK(b.parried);
        CHECK(b.message == "parried");
        CHECK(b.hurt == 0.0f);
        const int64_t now = parryTestMelee(*b.sim, b.hero).parry.metAt;
        CHECK((parryTestMelee(*b.sim, b.foe).stunUntil > now) == !rule);
        CHECK((parryTestMelee(*b.sim, b.hero).counterUntil > now) == !rule);
    }
}

TEST_CASE("Parry: only inside the window; too early or not at all, and the blow lands") {
    int window = 0;
    for (int early = 0; early <= 16; ++early) {
        CAPTURE(early);
        ParryTestAsk ask;
        ask.theirs = "Melee_Longsword";
        ask.heavy = true;  // (a wind-up long enough to be far too early)
        ask.early = early;
        const ParryTestBout b = parryTestBout(ask);
        PARRY_REQUIRE(b.landed);
        const int limit = b.sim->melee().parryRules().windowSteps;
        if (b.pressed && early <= limit) {
            CHECK(b.parried);
            CHECK(b.hurt == 0.0f);
            window += b.parried ? 1 : 0;
        }
        if (early > limit + 1) {
            CHECK(b.pressed);
            CHECK_FALSE(b.parried);
            CHECK(b.message == "hit");
            CHECK(b.hurt > 0.0f);
        }
    }
    CHECK(window >= 8);
    ParryTestAsk none;
    none.early = -1;
    const ParryTestBout b = parryTestBout(none);
    CHECK_FALSE(b.parried);
    CHECK(b.hurt > 0.0f);
}

TEST_CASE("Parry: a press that met nothing has to wait, one that met a blow does not; without stamina there is none") {
    auto sim = parryTestSim(6);
    const Entity hero = parryTestHero(*sim, 30.5f, 30.5f, "Melee_Gladius");
    std::string why;
    CHECK(sim->melee().parry(hero));
    CHECK_FALSE(sim->melee().parry(hero, &why));
    CHECK_FALSE(why.empty());
    int waited = 0;
    while (waited < 100 && !sim->melee().parry(hero)) {
        sim->step();
        ++waited;
    }
    CHECK(waited == sim->melee().parryRules().missSteps);

    ParryTestBout b = parryTestBout(ParryTestAsk{});
    PARRY_REQUIRE(b.parried);
    CHECK(b.sim->melee().parry(b.hero));

    ParryTestAsk tired;
    tired.atPress = [](ParryTestBout& t) { t.sim->melee().spendStamina(t.hero, 1000.0f); };
    const ParryTestBout worn = parryTestBout(tired);
    CHECK_FALSE(worn.pressed);
    CHECK_FALSE(worn.parried);
    CHECK(worn.hurt > 0.0f);
}

TEST_CASE("Parry: it takes a melee weapon, and a blow from in front") {
    for (const char* mine : {static_cast<const char*>(nullptr), "Gun_Revolver"}) {
        ParryTestAsk ask;
        ask.mine = mine;
        CHECK_FALSE(parryTestBout(ask).pressed);
    }
    for (const float facing : {-70.0f, 60.0f, 100.0f, -140.0f, 180.0f}) {
        CAPTURE(facing);
        ParryTestAsk ask;
        ask.facing = facing;
        const ParryTestBout b = parryTestBout(ask);
        CHECK(b.pressed);
        CHECK(b.parried == (std::fabs(facing) < 80.0f));
    }
    // Against bare fists it works just as well.
    ParryTestAsk fists;
    fists.theirs = nullptr;
    CHECK(parryTestBout(fists).parried);
}

TEST_CASE("Parry: a man who reels can still parry, and is free to strike the moment he does") {
    ParryTestAsk ask;
    ask.theirs = "Melee_Longsword";
    ask.atPress = [](ParryTestBout& b) {
        Melee& m = parryTestMelee(*b.sim, b.hero);
        m.stunUntil = b.sim->melee().soulsOn() ? 1'000'000 : 0;
    };
    ParryTestBout b = parryTestBout(ask);
    CHECK(b.parried);
    CHECK_FALSE(b.sim->melee().soulsStunned(b.hero));
    MeleeCommand strike;
    strike.pawn = b.hero;
    strike.target = b.foe;
    b.sim->submit(strike);
    b.sim->step();
    CHECK(parryTestMelee(*b.sim, b.hero).phase == MeleePhase::Windup);
    bool struck = false;
    for (int s = 0; s < 60 && !struck; ++s) {
        b.sim->step();
        for (const Event& e : b.sim->events()) {
            struck = struck || (e.type == EventType::MeleeHit && e.thing == b.hero && e.target == b.foe && e.message == "hit");
        }
    }
    CHECK(struck);

    ask.rules = {{"whileStaggered", 0.0}};
    CHECK_FALSE(parryTestBout(ask).pressed);
}

TEST_CASE("Parry: not in the middle of an own swing, but while it comes back; both can be set") {
    ParryTestAsk ask;
    ask.theirs = "Melee_Longsword";
    ask.atPress = [](ParryTestBout& b) {
        Melee& m = parryTestMelee(*b.sim, b.hero);
        m.phase = MeleePhase::Recovery;
        m.stepsLeft = 40;
    };
    ParryTestBout back = parryTestBout(ask);
    CHECK(back.parried);
    CHECK(parryTestMelee(*back.sim, back.hero).phase == MeleePhase::Ready);
    ask.rules = {{"duringRecovery", 0.0}};
    CHECK_FALSE(parryTestBout(ask).pressed);

    ParryTestAsk swing;
    swing.theirs = "Melee_Longsword";
    swing.mine = "Melee_Zeushammer";
    swing.heavy = true;
    swing.early = 5;
    swing.atPress = [](ParryTestBout& b) {
        Melee& m = parryTestMelee(*b.sim, b.hero);
        m.phase = MeleePhase::Windup;
        m.stepsLeft = 40;
        m.target = b.foe;
    };
    CHECK_FALSE(parryTestBout(swing).pressed);
    swing.rules = {{"duringWindup", 1.0}};
    ParryTestBout through = parryTestBout(swing);
    CHECK(through.parried);
    CHECK(parryTestMelee(*through.sim, through.hero).phase == MeleePhase::Windup);  // it goes on
}

TEST_CASE("Parry: a blow far too strong for the weapon is only softened, and the attacker goes on") {
    CHECK(parryGap(45.0f, 11.4f) > 3.0f);
    CHECK(parryGap(20.5f, 11.4f) < 3.0f);
    // The same blow with the gap set so that a gladius is too strong for a longsword.
    ParryTestAsk ask;
    ask.theirs = "Melee_Longsword";
    ask.early = -1;
    const ParryTestBout full = parryTestBout(ask);
    ask.early = 4;
    ask.rules = {{"gapFrom", 0.1}};
    const ParryTestBout part = parryTestBout(ask);
    CHECK(part.parried);
    CHECK(part.met.count == 1);
    CHECK(part.message == "hit");
    CHECK(part.hurt > 0.0f);
    CHECK(part.hurt < full.hurt);
    CHECK_FALSE(part.sim->melee().soulsStunned(part.foe));
    CHECK(part.sim->melee().parryView(part.hero).part);
    ask.rules = {{"gapFrom", 0.1}, {"gapTaken", 0.25}};
    CHECK(parryTestBout(ask).hurt < part.hurt);
    ask.rules = {{"gapFrom", 0.1}, {"gapStaggers", 1.0}};
    const ParryTestBout reels = parryTestBout(ask);
    CHECK(reels.sim->melee().soulsStunned(reels.foe));
}

TEST_CASE("Parry: switched off by the player or by the rule, there is none") {
    auto sim = parryTestSim(8);
    const Entity hero = parryTestHero(*sim, 30.5f, 30.5f, "Melee_Gladius");
    SetCombatOptionsCommand off;
    off.parry = false;
    sim->submit(off);
    sim->step();
    CHECK_FALSE(sim->combat().parryAllowed());
    CHECK_FALSE(sim->melee().parry(hero));
    sim->submit(SetCombatOptionsCommand{});
    sim->step();
    CHECK(sim->melee().parry(hero));
    ParryTestAsk ask;
    ask.rules = {{"enabled", 0.0}};
    CHECK_FALSE(parryTestBout(ask).pressed);
}

TEST_CASE("Parry: every number of the def can be read and set by its name, and is inside its own limits") {
    auto sim = parryTestSim(9);
    const Def* def = parryTestDefs()->find("Rules", "ParryRules");
    PARRY_REQUIRE(def != nullptr);
    int numbers = 0;
    for (const char* name : {"enabled", "windowSteps", "staminaCost", "missSteps", "facingDegrees", "staggerSteps", "staggerMaxSize", "opensRiposte",
                             "counterSteps", "whileStaggered", "duringRecovery", "duringWindup", "gapFrom", "gapCountsAttack", "gapTaken", "gapPoise",
                             "gapStaggers", "fullPoise", "ai", "aiChanceLow", "aiChanceHigh", "aiMissLow", "aiMissHigh", "raiseSteps", "returnSteps"}) {
        CAPTURE(name);
        double value = -1.0;
        CHECK(getParryRule(sim->melee().parryRules(), name, value));
        const std::string key(name);
        CHECK_FALSE(def->text((key + ".name").c_str()).empty());
        if (def->has((key + ".min").c_str())) {
            CHECK(value >= def->number((key + ".min").c_str(), 0.0));
            CHECK(value <= def->number((key + ".max").c_str(), 0.0));
        }
        CHECK(sim->melee().setParryRule(name, 1.0));
        CHECK(getParryRule(sim->melee().parryRules(), name, value));
        CHECK(value == 1.0);
        ++numbers;
    }
    CHECK(numbers == 25);
    CHECK_FALSE(sim->melee().setParryRule("noSuchNumber", 1.0));
    sim->melee().reloadParryRules(*parryTestDefs());
    CHECK(sim->melee().parryRules().windowSteps == 9);
}

TEST_CASE("Parry: computer fighters parry by skill, often enough and never always") {
    const auto share = [](int skill) {
        int parried = 0;
        int swings = 0;
        for (uint64_t seed = 1; seed <= 90; ++seed) {
            auto sim = parryTestSim(seed);
            const Entity man = parryTestPawn(*sim, 30.5f, 30.5f, "Melee_Longsword");
            entt::registry& reg = sim->things().registry();
            reg.emplace<Colonist>(man).skills.push_back(parryTestSkill(skill));
            const Entity foe = parryTestPawn(*sim, 31.8f, 30.5f, "Melee_Longsword");
            sim->submit(SetFactionCommand{foe, 2});
            parryTestFace(*sim, man, 1.0f, 0.0f);
            parryTestFace(*sim, foe, -1.0f, 0.0f);
            MeleeCommand press;
            press.pawn = foe;
            press.target = man;
            sim->submit(press);
            bool landed = false;
            for (int s = 0; s < 60 && !landed; ++s) {
                sim->step();
                for (const Event& e : sim->events()) {
                    landed = landed || (e.type == EventType::MeleeHit && e.thing == foe);
                }
            }
            ++swings;
            parried += sim->melee().parries() > 0 ? 1 : 0;
        }
        return static_cast<double>(parried) / swings;
    };
    const double novice = share(0);
    const double middling = share(10);
    const double master = share(20);
    MESSAGE("parried: skill 0 " << novice << ", 10 " << middling << ", 20 " << master);
    CHECK(novice == 0.0);
    CHECK(middling > 0.03);
    CHECK(master > middling);
    CHECK(master < 0.6);
}

TEST_CASE("Parry: the picture is told only of a press that works, and a while after it did") {
    ParryTestAsk ask;
    ask.early = 5;
    auto sim = parryTestSim(5);
    const Entity hero = parryTestHero(*sim, 30.5f, 30.5f, "Melee_Longsword");
    CHECK(sim->melee().parry(hero));
    CHECK(sim->melee().parryView(hero).in == -1);  // nobody swings

    ParryTestBout b = parryTestBout(ask);
    PARRY_REQUIRE(b.parried);
    static Snapshot view;
    b.sim->writeSnapshot(view);
    CHECK(view.find(b.hero)->parrySince >= 0);
    CHECK(view.find(b.hero)->parryFoe == b.foe);
    for (int s = 0; s < 20; ++s) {
        b.sim->step();
    }
    CHECK(b.sim->melee().parryView(b.hero).since == -1);
}

TEST_CASE("Parry: it sounds as one clash of the weapons, and a save and a replay hold it") {
    // Steel on steel, wood in it, a creature's own limb.
    const std::shared_ptr<const DefDatabase> defs = parryTestDefs();
    const auto cue = [&](const char* mine, const char* met) {
        Event e;
        e.type = EventType::MeleeParried;
        e.def = defs->idOf("Things", mine);
        e.struckDef = defs->idOf("Things", met);
        std::vector<SoundPlay> out;
        soundForEvent(*defs, e, SoundDefOf{}, out);
        return out.empty() ? std::string() : out.front().cue;
    };
    CHECK(cue("Melee_Longsword", "Melee_Gladius") == "Parry_Clash");
    CHECK(cue("Melee_Club", "Melee_Gladius") == "Parry_Wood");
    CHECK(cue("Melee_Longsword", "Melee_Club") == "Parry_Wood");
    CHECK(cue("Melee_Longsword", "Human") == "Parry_Body");
    ParryTestBout b = parryTestBout(ParryTestAsk{});
    PARRY_REQUIRE(b.parried);
    CHECK(b.sim->stateHash() == b.sim->stateHash());
    SaveLoadResult back = loadSim(saveSim(*b.sim), parryTestDefs());
    PARRY_REQUIRE(back.sim != nullptr);
    CHECK(back.sim->stateHash() == b.sim->stateHash());
    CHECK(back.sim->melee().parryView(b.hero).since == b.sim->melee().parryView(b.hero).since);

    auto sim = parryTestSim(12);
    const Entity hero = parryTestHero(*sim, 30.5f, 30.5f, "Melee_Gladius");
    MeleeCommand press;
    press.pawn = hero;
    press.mode = MeleeMode::Parry;
    SetCombatOptionsCommand off;
    off.parry = false;
    sim->submit(press);
    sim->step();
    CHECK(sim->melee().parryTries() == 1);
    sim->submit(off);
    sim->step();
    SaveLoadResult half = loadSim(saveSim(*sim), parryTestDefs());
    PARRY_REQUIRE(half.sim != nullptr);
    CHECK(half.sim->stateHash() == sim->stateHash());
    CHECK(half.sim->combat().parryAllowed());  // a setting of the player's, not of the save: the game sends it again
    Replay log;
    std::string error;
    PARRY_REQUIRE(readReplay(writeReplay(recordReplay(*sim)), log, error));
    bool pressFound = false;
    bool offFound = false;
    for (const auto& logged : log.commands) {
        if (const auto* m = std::get_if<MeleeCommand>(&logged.command)) {
            pressFound = pressFound || m->mode == MeleeMode::Parry;
        }
        if (const auto* o = std::get_if<SetCombatOptionsCommand>(&logged.command)) {
            offFound = offFound || !o->parry;
        }
    }
    CHECK(pressFound);
    CHECK(offFound);
}

// ---- The drawn parry (ParryArm.h) --------------------------------------------------------------

namespace {

using arm::V3;

// A man of 1.8 m facing +x (up +z, his right -y), his weapon held low; a blow at `height`, `aside` of his middle.
ParryArmIn parryTestArms(double height, double aside, double length, bool two) {
    ParryArmIn in;
    in.grip = {0.32, -0.22, 1.0};
    in.way = arm::normal({0.5, 0.1, 0.8});
    in.above = length;
    in.below = two ? 0.25 : 0.12;
    in.radius = 0.01;
    in.fingers = arm::normal({0.5, 0.7, -0.4});
    in.palm = {0.0, 0.0, 0.0};
    in.palm = arm::normal(arm::cross(in.fingers, in.way));
    in.twoHands = two;
    in.wrist = arm::sub(in.grip, arm::mul(in.fingers, 0.07));
    in.offFingers = arm::normal(arm::sub(in.fingers, arm::mul(in.way, arm::dot(in.fingers, in.way))));
    in.offPalm = arm::normal(arm::cross(in.offFingers, arm::mul(in.way, -1.0)));
    in.offWrist = arm::sub(arm::sub(in.grip, arm::mul(in.way, 0.17)), arm::mul(in.offFingers, 0.07));
    in.shoulder[0] = {0.0, 0.19, 1.47};
    in.shoulder[1] = {0.0, -0.19, 1.47};
    in.upper = 0.29;
    in.lower = 0.26;
    in.waist = {0.0, 0.0, 1.05};
    in.chest = {0.0, 0.0, 1.38};
    in.head = {0.02, 0.0, 1.62};
    in.up = {0.0, 0.0, 1.0};
    in.forward = {1.0, 0.0, 0.0};
    in.side = {0.0, -1.0, 0.0};
    in.foeShoulder = {1.2, 0.2, 1.47};
    in.foeFrom = {0.75, aside + 0.25, height + 0.05};
    in.foeTo = {0.05, aside - 0.3, height};
    in.foeRadius = 0.01;
    return in;
}

}  // namespace

TEST_CASE("ParryArm: the weapons meet before the body, within the arm's reach, and nothing jumps") {
    for (const double height : {0.9, 1.2, 1.45, 1.75}) {
        for (const double aside : {-0.3, 0.0, 0.3}) {
            for (const double length : {0.3, 0.72, 1.1}) {
                for (const bool two : {false, true}) {
                    for (const int press : {1, 3, 5}) {
                        CAPTURE(height);
                        CAPTURE(aside);
                        CAPTURE(length);
                        CAPTURE(two);
                        CAPTURE(press);
                        const ParryArmIn in = parryTestArms(height, aside, length, two && length > 1.0);
                        ParryArm drawn;
                        V3 last = in.grip;
                        double most = 0.0;
                        bool met = false;
                        for (int frame = 0; frame < 2 * (press + 20); ++frame) {
                            const double step = 0.5 * frame;
                            const double to = step < press ? press - step : -1.0;
                            const double since = step >= press && step - press <= 12.0 ? step - press : -1.0;
                            const ParryArmOut& out = drawn.step(in, 1.0 / 60.0, to, since, 12.0);
                            const V3 grip = drawn.active() ? out.weapon.at(in.grip) : in.grip;
                            const V3 way = drawn.active() ? out.weapon.turn(in.way) : in.way;
                            const V3 tip = arm::add(grip, arm::mul(way, in.above));
                            most = std::max(most, arm::length(arm::sub(grip, last)));
                            last = grip;
                            if (out.weight > 0.999 && since >= 1.0) {
                                met = true;
                                const V3 a = arm::add(out.foe.to, arm::rotate(arm::sub(in.foeFrom, out.foe.from), out.foe.axis, out.foe.degrees));
                                const V3 b = arm::add(out.foe.to, arm::rotate(arm::sub(in.foeTo, out.foe.from), out.foe.axis, out.foe.degrees));
                                CHECK(arm::segmentDistance(grip, tip, a, b) < 0.09);
                                CHECK(arm::length(arm::sub(grip, in.shoulder[1])) < 1.08 * (in.upper + in.lower));  // (its shoulder turns to it as well)
                                CHECK(grip.x > 0.04);
                                CHECK(std::fabs(arm::dot(way, arm::normal(arm::sub(b, a)))) < 0.85);
                                CHECK(arm::segmentDistance(grip, tip, in.waist, in.head) > 0.1);
                            }
                        }
                        CHECK(met);
                        CHECK(most < 0.25);  // a very fast hand (15 m/s): no jump
                        CHECK(arm::length(arm::sub(last, in.grip)) < 1e-6);
                        CHECK_FALSE(drawn.active());
                    }
                }
            }
        }
    }
}

// sneed 2026-12-30, of the first film: "the defenders arm goes all funny".
TEST_CASE("ParryArm: the hands meet the blow out before the chest, not folded against it, and come back round the shoulder") {
    const V3 forward{1.0, 0.0, 0.0};
    int bouts = 0;
    int wrapped = 0;
    int folded = 0;
    for (const double height : {1.0, 1.2, 1.45, 1.6}) {
        for (const double aside : {-0.3, 0.0, 0.3}) {
            for (const double length : {0.72, 1.1}) {
                CAPTURE(height);
                CAPTURE(aside);
                CAPTURE(length);
                ParryArmIn in = parryTestArms(height, aside, length, length > 1.0);
                in.offFree = !in.twoHands;
                in.offWrist = in.twoHands ? in.offWrist : arm::add(in.shoulder[0], V3{0.05, 0.0, -0.5});
                in.offFingers = in.twoHands ? in.offFingers : V3{0.0, 0.0, -1.0};
                in.offPalm = in.twoHands ? in.offPalm : forward;
                const V3 shoulder = in.shoulder[in.right ? 1 : 0];
                const double reach = in.upper + in.lower;
                ParryArm drawn;
                for (int frame = 0; frame < 60; ++frame) {
                    const double step = 0.5 * frame;
                    if (step > 9.0) {  // the animation goes on underneath: the hand is far back for the blow that answers
                        in.grip = arm::add(shoulder, V3{-0.4, 0.2, 0.1});
                    }
                    const ParryArmOut& out = drawn.step(in, 1.0 / 60.0, step < 5.0 ? 5.0 - step : -1.0, step >= 5.0 && step < 12.0 ? step - 5.0 : -1.0, 7.0);
                    if (!drawn.active()) {
                        continue;
                    }
                    const V3 hand = arm::sub(out.weapon.at(in.grip), shoulder);
                    if (step > 9.0) {
                        CHECK(arm::length(hand) > 0.4 * reach);  // never through its own shoulder
                    }
                    CHECK(out.guards == in.offFree);
                    if (step == 6.0) {
                        ++bouts;
                        folded += arm::dot(hand, forward) < 0.3 * reach ? 1 : 0;
                        const double across = arm::dot(hand, in.side) * (in.right ? 1.0 : -1.0);
                        wrapped += across < -0.6 * reach ? 1 : 0;
                        if (out.guards) {
                            const V3 fist = arm::sub(out.guard.at(in.offWrist), in.shoulder[in.right ? 0 : 1]);
                            CHECK(arm::dot(fist, forward) > 0.25 * reach);
                            CHECK(fist.z > -0.35 * reach);
                        }
                    }
                }
            }
        }
    }
    CHECK(bouts == 24);
    CHECK(folded == 0);
    CHECK(wrapped == 0);
}
