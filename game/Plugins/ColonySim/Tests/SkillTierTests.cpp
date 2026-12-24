// Skill tiers for the computer's fighters (sneed 2026-12-04, docs/design/real-time-combat.md "Skill tiers"):
// shooting hits a standing man 33/50/66/80/100% of the time at Shooting 1-4/5-8/9-12/13-16/17+, and the melee AI goes
// from amateurs that never dodge, through trained fighters that roll straight back at least once in 30 s and skilled
// ones that roll aside at least three times, to experts and masters that move well.
#include "ColonySim/Colonist.h"
#include "ColonySim/Combat.h"
#include "ColonySim/Commands.h"
#include "ColonySim/Defs.h"
#include "ColonySim/Health.h"
#include "ColonySim/Jobs.h"
#include "ColonySim/Melee.h"
#include "ColonySim/Souls.h"
#include "ColonySim/Snapshot.h"
#include "ColonySim/Sim.h"
#include "ColonySim/Things.h"

#include "TestPlants.h"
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

namespace {

std::shared_ptr<const DefDatabase> tierTestDefs() {
    static const std::shared_ptr<const DefDatabase> defs = [] {
        namespace fs = std::filesystem;
        const fs::path root = fs::path(COLONY_DATA_DIR);
        std::vector<DefSource> sources;
        std::vector<fs::path> files;
        for (const auto& entry : fs::recursive_directory_iterator(root / "defs")) {
            if (entry.is_regular_file() && entry.path().extension() == ".json") {
                files.push_back(entry.path());
            }
        }
        std::sort(files.begin(), files.end());
        for (const fs::path& file : files) {
            std::ifstream in(file, std::ios::binary);
            std::stringstream text;
            text << in.rdbuf();
            sources.push_back(DefSource{file.parent_path().filename().string(), file.filename().string(), text.str()});
        }
        std::ifstream tuningFile(root / "tuning.json", std::ios::binary);
        std::stringstream tuning;
        tuning << tuningFile.rdbuf();
        auto db = std::make_shared<DefDatabase>();
        std::vector<std::string> errors;
        DefDatabase::build(sources, tuning.str(), *db, errors);
        for (const std::string& e : errors) {
            MESSAGE(e);
        }
        return db;
    }();
    return defs;
}

std::unique_ptr<Sim> tierTestSim(uint64_t seed, int size = 96) {
    SimSettings settings;
    settings.seed = seed;
    settings.mapSize = size;
    settings.flatMap = true;
    return withoutPlants(std::make_unique<Sim>(settings, tierTestDefs()));
}

Entity tierTestPawn(Sim& sim, float x, float y, const char* weapon) {
    const Entity pawn = sim.things().spawn("Human", CellPos{static_cast<int>(x), static_cast<int>(y), 0});
    Position& pos = sim.things().registry().get<Position>(pawn);
    pos.x = x;
    pos.y = y;
    if (weapon != nullptr) {
        sim.combat().equip(pawn, sim.things().make(sim.defs().idOf("Things", weapon)));
    }
    return pawn;
}

void tierTestSkill(Sim& sim, Entity pawn, const char* skill, int level) {
    Colonist& c = sim.things().registry().get_or_emplace<Colonist>(pawn);
    c.skills.clear();
    c.skills.push_back(SkillRecord{skill, level});
    c.traits.clear();
}

void tierTestHeal(Sim& sim, Entity pawn) {
    sim.things().registry().replace<Health>(pawn, Health{});
    sim.health().refresh(pawn);
    sim.things().registry().remove<Stamina, PoiseMeter>(pawn);
}

// The share of shots a computer-run shooter of this skill puts into a man standing side on 20 m off.
double tierTestHitRate(int skill, int shots) {
    auto sim = tierTestSim(23);
    const Entity shooter = tierTestPawn(*sim, 20.5f, 40.5f, "Gun_Autopistol");
    const Entity target = tierTestPawn(*sim, 40.5f, 40.5f, nullptr);
    tierTestSkill(*sim, shooter, "Shooting", skill);
    // The player holds the target still.
    sim->things().registry().emplace<Colonist>(target);
    sim->jobs().addWorker(target);
    sim->submit(ControlPawnCommand{target});
    sim->step();
    sim->things().registry().get<Posture>(target) = Posture{Stance::Standing, 0.0f, 1.0f};
    int fired = 0;
    int hits = 0;
    for (int i = 0; i < 200000 && fired < shots; ++i) {
        if (sim->combat().shotReadyIn(shooter) == 0 && !sim->combat().reloading(shooter)) {
            sim->submit(ShootCommand{shooter, target, 0.0f, 0.0f, 0.0f, false});
        }
        sim->step();
        for (const Event& e : sim->events()) {
            fired += e.type == EventType::ShotFired && e.thing == shooter ? 1 : 0;
            if (e.type == EventType::ProjectileHit && e.hit == ProjectileHitKind::Pawn && e.target == target) {
                ++hits;
                tierTestHeal(*sim, target);
            }
        }
    }
    return static_cast<double>(hits) / static_cast<double>(std::max(1, fired));
}

struct TierMeleeRun {
    int swings = 0;
    int rolls = 0;
    int dodges = 0;     // PawnAction Dodge (steps) and rolls
    int dodged = 0;     // blows that missed for it
    int back = 0;       // rolls that went mostly straight away from the attacker
    int side = 0;       // rolls that went mostly across
    int worstWindow = 1000;  // the fewest dodges in any full 30 s window
};

// A skill 10 spearman swings at a drafted unarmed defender of this skill for `seconds`, the two put back side by side
// after every blow.
TierMeleeRun tierTestMelee(int defenderSkill, int seconds) {
    auto sim = tierTestSim(61, 64);
    const Entity attacker = tierTestPawn(*sim, 30.5f, 30.5f, "Melee_Spear");
    const Entity defender = tierTestPawn(*sim, 31.5f, 30.5f, nullptr);
    tierTestSkill(*sim, attacker, "Melee", 10);
    tierTestSkill(*sim, defender, "Melee", defenderSkill);
    sim->submit(DraftCommand{defender, true});
    sim->step();
    TierMeleeRun run;
    const int64_t start = sim->time().steps;
    const int64_t end = start + static_cast<int64_t>(seconds) * 30;
    std::vector<int> windows(static_cast<size_t>(seconds / 30 + 1), 0);
    entt::registry& reg = sim->things().registry();
    while (sim->time().steps < end) {
        for (int s = 0; s < 80 && sim->combat().rollLocked(defender); ++s) {
            sim->step();
        }
        // On his feet and facing the spear again: a man left staggered, down or turned away is only stabbed where he is,
        // and no blow like that can be dodged.
        for (int s = 0; s < 300 && (sim->melee().soulsStunned(defender) || reg.any_of<Stunned, KnockedDown>(defender)); ++s) {
            sim->step();
        }
        reg.remove<PoiseMeter>(defender);
        reg.get<Posture>(defender).facingX = -1.0f;
        reg.get<Posture>(defender).facingY = 0.0f;
        Position& a = reg.get<Position>(attacker);
        Position& d = reg.get<Position>(defender);
        a.x = 30.5f;
        a.y = 30.5f;
        d.x = 31.5f;
        d.y = 30.5f;
        reg.get<Mover>(defender).path.clear();
        reg.get<Mover>(defender).next = 0;
        tierTestHeal(*sim, attacker);
        tierTestHeal(*sim, defender);
        sim->submit(MeleeCommand{attacker, defender, MeleeMode::Attack});
        for (int s = 0; s < 120; ++s) {
            sim->step();
            bool rolled = false;
            for (const Event& e : sim->events()) {
                run.swings += e.type == EventType::MeleeSwing && e.thing == attacker ? 1 : 0;
                run.dodged += e.type == EventType::MeleeHit && e.thing == attacker && e.message == "dodged" ? 1 : 0;
                const bool dodge = e.type == EventType::PawnAction && e.thing == defender &&
                                   (e.action == PawnAction::Dodge || e.action == PawnAction::Roll);
                if (dodge) {
                    ++run.dodges;
                    const size_t w = static_cast<size_t>((sim->time().steps - start) / 900);
                    if (w < windows.size()) {
                        ++windows[w];
                    }
                }
                rolled = rolled || (e.type == EventType::PawnAction && e.thing == defender && e.action == PawnAction::Roll);
            }
            if (rolled) {
                ++run.rolls;
                const Position before = reg.get<Position>(defender);
                for (int r = 0; r < 80 && sim->combat().rollLocked(defender); ++r) {
                    sim->step();
                }
                const Position& after = reg.get<Position>(defender);
                const float away = after.x - before.x;  // the attacker stands to the west
                const float across = std::fabs(after.y - before.y);
                run.back += away > 0.3f && away > across * 1.5f ? 1 : 0;
                run.side += across > 0.3f && across > std::fabs(away) ? 1 : 0;
                break;
            }
            if (sim->melee().ready(attacker)) {
                break;
            }
        }
    }
    for (size_t w = 0; w + 1 < windows.size(); ++w) {
        run.worstWindow = std::min(run.worstWindow, windows[w]);
    }
    MESSAGE("defender skill " << defenderSkill << ": swings " << run.swings << ", dodges " << run.dodges << " (rolls " << run.rolls
                              << ": back " << run.back << ", side " << run.side << "), dodged " << run.dodged
                              << ", fewest in a 30 s window " << run.worstWindow);
    return run;
}

}  // namespace

TEST_CASE("Skill tiers: the data puts each skill in its tier, for computer-run people only") {
    auto sim = tierTestSim(5, 48);
    const Entity pawn = tierTestPawn(*sim, 10.5f, 10.5f, nullptr);
    const auto tierAt = [&](int level) {
        tierTestSkill(*sim, pawn, "Melee", level);
        const MeleeAiTier* tier = sim->melee().aiTier(pawn);
        return tier != nullptr ? tier->label : std::string("none");
    };
    CHECK(tierAt(0) == "amateur");
    CHECK(tierAt(4) == "amateur");
    CHECK(tierAt(5) == "trained");
    CHECK(tierAt(8) == "trained");
    CHECK(tierAt(9) == "skilled");
    CHECK(tierAt(13) == "expert");
    CHECK(tierAt(16) == "expert");
    CHECK(tierAt(17) == "master");
    CHECK(tierAt(20) == "master");
    const auto hitAt = [&](int level) { return sim->combat().skillTierHit(pawn, level); };
    CHECK(hitAt(1) == doctest::Approx(0.33));
    CHECK(hitAt(6) == doctest::Approx(0.5));
    CHECK(hitAt(12) == doctest::Approx(0.66));
    CHECK(hitAt(13) == doctest::Approx(0.8));
    CHECK(hitAt(17) == doctest::Approx(1.0));
    // An animal or a machine (no skills) keeps the old behaviour, and so does a person the player runs.
    const Entity animal = sim->things().spawn("Muffalo", CellPos{20, 20, 0});
    if (animal != kNoEntity) {
        CHECK(sim->melee().aiTier(animal) == nullptr);
        CHECK(sim->combat().skillTierHit(animal, 10) < 0.0f);
    }
    sim->jobs().addWorker(pawn);
    sim->submit(ControlPawnCommand{pawn});
    sim->step();
    CHECK(sim->melee().aiTier(pawn) == nullptr);
    CHECK(sim->combat().skillTierHit(pawn, 10) < 0.0f);
}

TEST_CASE("Skill tiers: a computer-run shooter hits about as often as its tier says") {
    const double low = tierTestHitRate(2, 150);
    const double trained = tierTestHitRate(6, 150);
    const double skilled = tierTestHitRate(10, 150);
    const double expert = tierTestHitRate(14, 150);
    const double master = tierTestHitRate(18, 100);
    MESSAGE("hit rates at 20 m: skill 2 " << low << ", 6 " << trained << ", 10 " << skilled << ", 14 " << expert << ", 18 " << master);
    CHECK(low == doctest::Approx(0.33).epsilon(0.3));
    CHECK(trained == doctest::Approx(0.5).epsilon(0.2));
    CHECK(skilled == doctest::Approx(0.66).epsilon(0.15));
    CHECK(expert == doctest::Approx(0.8).epsilon(0.12));
    CHECK(master >= 0.95);
    CHECK(low < trained);
    CHECK(trained < skilled);
    CHECK(skilled < expert);
    CHECK(expert < master);
}

TEST_CASE("Skill tiers: amateurs never dodge, trained fighters roll back, skilled ones roll aside, masters dodge most") {
    const TierMeleeRun amateur = tierTestMelee(3, 120);
    CHECK(amateur.swings >= 20);
    CHECK(amateur.dodges == 0);
    CHECK(amateur.rolls == 0);

    const TierMeleeRun trained = tierTestMelee(6, 120);
    CHECK(trained.worstWindow >= 1);       // at least once every 30 s
    CHECK(trained.rolls == trained.dodges);  // only rolls, no steps aside
    CHECK(trained.back == trained.rolls);  // and straight back

    const TierMeleeRun skilled = tierTestMelee(10, 120);
    CHECK(skilled.worstWindow >= 3);       // at least three times every 30 s
    CHECK(skilled.side * 2 >= skilled.rolls);  // mostly aside, to stay in the fight
    CHECK(skilled.dodges > trained.dodges);

    const TierMeleeRun master = tierTestMelee(18, 120);
    CHECK(master.worstWindow >= 5);
    CHECK(master.dodged > skilled.dodged / 2);
    CHECK(master.dodges >= skilled.dodges);
}
