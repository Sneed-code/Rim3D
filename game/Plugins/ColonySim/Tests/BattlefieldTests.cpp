#include "ColonySim/Apparel.h"
#include "ColonySim/Battlefield.h"
#include "ColonySim/Colonist.h"
#include "ColonySim/Combat.h"
#include "ColonySim/Defs.h"
#include "ColonySim/Events.h"
#include "ColonySim/Fighters.h"
#include "ColonySim/Flight.h"
#include "ColonySim/Looks.h"
#include "ColonySim/Health.h"
#include "ColonySim/Raids.h"
#include "ColonySim/Sim.h"
#include "ColonySim/Things.h"

#include <doctest.h>

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <map>
#include <memory>
#include <set>
#include <sstream>
#include <string>
#include <vector>

using namespace colony;

#define BATTLE_REQUIRE(...)                                   \
    do {                                                      \
        const bool battleOk = static_cast<bool>(__VA_ARGS__); \
        CHECK_MESSAGE(battleOk, #__VA_ARGS__);                \
        if (!battleOk) {                                      \
            return;                                           \
        }                                                     \
    } while (0)

// The Debug battle (docs/design/battlefield.md).
namespace {

std::shared_ptr<const DefDatabase> battleDefs() {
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
        return db;
    }();
    return defs;
}

std::unique_ptr<Sim> battleSim(uint64_t seed) {
    SimSettings settings;
    settings.seed = seed;
    settings.flatMap = true;
    settings.scenario = kBattlefieldScenario;
    settings.mapSize = battlefieldMapSize(*battleDefs());
    return std::make_unique<Sim>(settings, battleDefs());
}

struct BattleGear {
    std::string weapon;
    std::vector<std::string> apparel;
};

std::map<Entity, BattleGear> battleGear(const Sim& sim) {
    std::map<Entity, BattleGear> out;
    const entt::registry& reg = sim.things().registry();
    for (const auto [item, by, thing] : reg.view<const EquippedBy, const Thing>().each()) {
        const std::string name = sim.defs().get(thing.def).defName();
        if (name.rfind("Apparel_", 0) == 0) {
            out[by.pawn].apparel.push_back(name);
        } else {
            out[by.pawn].weapon = name;
        }
    }
    return out;
}

}  // namespace

TEST_CASE("battlefield: two hostile sides of 30, half naked, different weapons, behind sandbags") {
    auto sim = battleSim(42);
    BATTLE_REQUIRE(sim->setupErrors().empty());
    BattlefieldCounts counts;
    const std::string error = setUpBattlefield(*sim, 42, counts, 30);
    MESSAGE(error);
    BATTLE_REQUIRE(error.empty());
    CHECK(counts.fighters[0] == 30);
    CHECK(counts.fighters[1] == 30);
    CHECK(counts.naked[0] == 15);
    CHECK(counts.naked[1] == 15);
    CHECK(counts.armoured[0] >= 5);
    CHECK(counts.grenadiers[0] == 4);  // the pirates' grenadiers (frag grenades); the clan has none, as in RimWorld
    CHECK(counts.grenadiers[1] == 0);
    CHECK(counts.sandbags >= 40);
    CHECK(counts.barricades >= 8);
    CHECK(counts.ruinWalls >= 20);

    const entt::registry& reg = sim->things().registry();
    const auto gear = battleGear(*sim);
    std::map<FactionId, std::set<std::string>> weapons;
    std::map<FactionId, int> people;
    std::map<FactionId, int> marines;
    for (const auto [pawn, raider] : reg.view<const Raider>().each()) {
        const FactionId side = sim->fighters().factionOf(pawn);
        ++people[side];
        const auto found = gear.find(pawn);
        BATTLE_REQUIRE(found != gear.end());
        CHECK(!found->second.weapon.empty());
        weapons[side].insert(found->second.weapon);
        const auto& worn = found->second.apparel;
        marines[side] += std::find(worn.begin(), worn.end(), "Apparel_MarineArmor") != worn.end() ? 1 : 0;
        CHECK(reg.all_of<Colonist>(pawn));
    }
    BATTLE_REQUIRE(people.size() == 2);
    for (const auto& [side, count] : people) {
        CHECK(side != kPlayerFaction);
        CHECK(count == 30);
        CHECK(weapons[side].size() == 30);  // every fighter on a side has a different weapon
        CHECK(marines[side] >= 1);
    }
}

// sneed 2026-12-26: "pawns of all races ... 100 vs 100".
TEST_CASE("battlefield: the scene itself is 100 against 100, every race the game has on both sides, winged people with every kind of weapon") {
    auto sim = battleSim(42);
    BATTLE_REQUIRE(sim->setupErrors().empty());
    BattlefieldCounts counts;
    const std::string error = setUpBattlefield(*sim, 42, counts);
    MESSAGE(error);
    BATTLE_REQUIRE(error.empty());
    size_t known = 0;
    for (const DefId id : sim->defs().idsOfKind("Lineages")) {
        known += id.valid() ? 1 : 0;
    }
    const entt::registry& reg = sim->things().registry();
    std::set<std::string> races[2];
    int shooters[2] = {0, 0};
    int blades[2] = {0, 0};
    int shields = 0;
    for (const auto [pawn, raider] : reg.view<const Raider>().each()) {
        const int side = raider.squad == counts.squads[0] ? 0 : 1;
        BATTLE_REQUIRE(reg.all_of<PawnLooks>(pawn));
        races[side].insert(reg.get<PawnLooks>(pawn).lineage);
        if (sim->flight().canFly(pawn)) {
            const bool ranged = sim->fighters().weaponRange(pawn) > 0.0f;
            shooters[side] += ranged ? 1 : 0;
            blades[side] += ranged ? 0 : 1;
            shields += sim->combat().apparelStats().shieldWorn(reg, pawn) != kNoEntity ? 1 : 0;
        }
    }
    for (int side = 0; side < 2; ++side) {
        CHECK(counts.fighters[side] == 100);
        CHECK(counts.races[side] == static_cast<int>(known));  // a new race belongs in BattlefieldRules' `lineages`
        CHECK(races[side].size() == known);
        CHECK(counts.winged[side] >= 15);
        CHECK(shooters[side] + blades[side] == counts.winged[side]);
        CHECK(shooters[side] >= 4);
        CHECK(blades[side] >= 3);
    }
    CHECK(shields == 0);
    // They fight: some from the air.
    int shotsAloft = 0;
    uint64_t most = 0;
    for (int step = 0; step < 1200; ++step) {
        sim->step();
        for (const Event& e : sim->events()) {
            shotsAloft += e.type == EventType::ShotFired && sim->flight().aloft(e.thing) ? 1 : 0;
        }
        most = std::max(most, sim->flight().strikes());
    }
    MESSAGE("shots from the air " << shotsAloft << ", dives struck home " << most);
    CHECK(shotsAloft >= 10);
    CHECK(most >= 3);
}

TEST_CASE("battlefield: a new seed is a new battle") {
    auto a = battleSim(1);
    auto b = battleSim(2);
    BattlefieldCounts ca;
    BattlefieldCounts cb;
    const bool madeA = setUpBattlefield(*a, 1, ca, 30).empty();
    const bool madeB = setUpBattlefield(*b, 2, cb, 30).empty();
    BATTLE_REQUIRE(madeA);
    BATTLE_REQUIRE(madeB);
    std::vector<std::string> wa;
    std::vector<std::string> wb;
    for (const auto& [pawn, g] : battleGear(*a)) {
        wa.push_back(g.weapon);
    }
    for (const auto& [pawn, g] : battleGear(*b)) {
        wb.push_back(g.weapon);
    }
    CHECK(wa != wb);
}

TEST_CASE("battlefield: the sides close in and fight") {
    auto sim = battleSim(7);
    BattlefieldCounts counts;
    const bool made = setUpBattlefield(*sim, 7, counts, 30).empty();
    BATTLE_REQUIRE(made);
    int shots = 0;
    int downed = 0;
    int blows = 0;
    for (int step = 0; step < 4800 && (shots < 60 || downed < 4); ++step) {
        sim->step();
        for (const Event& e : sim->events()) {
            shots += e.type == EventType::ShotFired ? 1 : 0;
            downed += e.type == EventType::PawnDowned || e.type == EventType::PawnDied ? 1 : 0;
            blows += e.type == EventType::MeleeHit ? 1 : 0;
        }
    }
    MESSAGE("shots " << shots << ", downed or dead " << downed << ", melee hits " << blows);
    CHECK(shots >= 60);
    CHECK(downed >= 4);
}

TEST_CASE("battlefield: debug trace" * doctest::skip()) {
    auto sim = battleSim(7);
    BattlefieldCounts counts;
    const bool made = setUpBattlefield(*sim, 7, counts, 30).empty();
    BATTLE_REQUIRE(made);
    const entt::registry& reg = sim->things().registry();
    int shots = 0, blows = 0;
    for (int step = 0; step <= 27000; ++step) {
        for (const Event& e : sim->events()) {
            shots += e.type == EventType::ShotFired ? 1 : 0;
            blows += e.type == EventType::MeleeHit ? 1 : 0;
        }
        if (step % 1800 == 0) {
            int standing[2] = {0, 0}, fleeing[2] = {0, 0}, down[2] = {0, 0}, gone[2] = {0, 0};
            float sx[2] = {0, 0};
            for (const auto [pawn, raider] : reg.view<const Raider>().each()) {
                const int s = raider.squad == counts.squads[0] ? 0 : 1;
                if (!sim->things().spawned(pawn)) { ++gone[s]; continue; }
                if (sim->health().incapacitated(pawn)) { ++down[s]; continue; }
                ++standing[s];
                sx[s] += reg.get<Position>(pawn).x;
                const Fighter* f = reg.try_get<Fighter>(pawn);
                fleeing[s] += f && f->mode == FightMode::Flee ? 1 : 0;
            }
            std::string states;
            for (const Squad& q : sim->raids().state().squads) states += std::string(squadStateName(q.state)) + " ";
            MESSAGE("min " << step / 1800 << " A stand " << standing[0] << " down " << down[0] << " gone " << gone[0] << " flee " << fleeing[0] << " x " << (standing[0] ? sx[0] / standing[0] : 0)
                    << " | B stand " << standing[1] << " down " << down[1] << " gone " << gone[1] << " flee " << fleeing[1] << " x " << (standing[1] ? sx[1] / standing[1] : 0)
                    << " | shots " << shots << " blows " << blows << " | " << states);
        }
        sim->step();
    }
}

// Combat AI audit (docs/design/team-play.md): per minute, what each side's standing fighters do, and who is stuck.
TEST_CASE("battlefield: AI audit" * doctest::skip()) {
    for (uint64_t seed : {7ull, 23ull}) {
        auto sim = battleSim(seed);
        BattlefieldCounts counts;
        const bool made = setUpBattlefield(*sim, seed, counts, 30).empty();
        BATTLE_REQUIRE(made);
        const entt::registry& reg = sim->things().registry();
        std::map<Entity, std::pair<float, float>> lastPos;
        std::map<Entity, int> stillFor;
        int shots = 0, blows = 0, throws = 0, swings = 0;
        MESSAGE("=== seed " << seed);
        for (int step = 0; step <= 6000; ++step) {
            for (const Event& e : sim->events()) {
                shots += e.type == EventType::ShotFired ? 1 : 0;
                blows += e.type == EventType::MeleeHit ? 1 : 0;
                swings += e.type == EventType::MeleeSwing ? 1 : 0;
                throws += e.type == EventType::GrenadeThrown ? 1 : 0;
            }
            if (step % 60 == 0) {
                for (const auto [pawn, raider] : reg.view<const Raider>().each()) {
                    if (!sim->things().spawned(pawn) || sim->health().incapacitated(pawn)) continue;
                    const Position& p = reg.get<Position>(pawn);
                    auto& lp = lastPos[pawn];
                    const float d = std::hypot(p.x - lp.first, p.y - lp.second);
                    stillFor[pawn] = d < 0.3f ? stillFor[pawn] + 60 : 0;
                    lp = {p.x, p.y};
                }
            }
            if (step % 400 == 0) {
                for (int s = 0; s < 2; ++s) {
                    int fleeStill = 0, n = 0, roles[5] = {}, modes[5] = {}, noFire = 0, stuck = 0, stuckNoFire = 0, melee = 0, meleeStuck = 0, noTarget = 0;
                    for (const auto [pawn, raider] : reg.view<const Raider>().each()) {
                        if ((raider.squad == counts.squads[0] ? 0 : 1) != s) continue;
                        if (!sim->things().spawned(pawn) || sim->health().incapacitated(pawn)) continue;
                        const Fighter* f = reg.try_get<Fighter>(pawn);
                        if (!f) continue;
                        ++n;
                        roles[int(f->role)]++;
                        modes[int(f->mode)]++;
                        const bool hasGun = sim->fighters().weaponRange(pawn) > 0.0f;
                        if (!hasGun) ++melee;
                        if (f->target == kNoEntity) ++noTarget;
                        if (!f->canFire && hasGun) ++noFire;
                        if (stillFor[pawn] >= 600) {
                            ++stuck;
                            if (!f->canFire && hasGun && f->mode == FightMode::Fight) ++stuckNoFire;
                            if (!hasGun) ++meleeStuck;
                            if (f->mode == FightMode::Flee) ++fleeStill;
                        }
                    }
                    MESSAGE("s " << step / 30 << (s ? " B" : " A") << " up " << n << " fight/flee " << modes[0] << "/" << modes[2]
                            << " roles N/S/F/P/B " << roles[0] << "/" << roles[1] << "/" << roles[2] << "/" << roles[3] << "/" << roles[4]
                            << " noTarget " << noTarget << " gunNoShot " << noFire << " still10s " << stuck << " stillNoShot " << stuckNoFire
                            << " fleeStill " << fleeStill << " melee " << melee << " meleeStill " << meleeStuck);
                }
                MESSAGE("   shots " << shots << " swings " << swings << " blows " << blows << " throws " << throws);
            }
            sim->step();
        }
    }
}


TEST_CASE("battlefield: you stand at the edge and nobody goes for you") {
    auto sim = battleSim(11);
    BattlefieldCounts counts;
    const bool made = setUpBattlefield(*sim, 11, counts, 30).empty();
    BATTLE_REQUIRE(made);
    const Entity player = addBattlefieldPlayer(*sim, 11, counts);
    BATTLE_REQUIRE(player != kNoEntity);
    const entt::registry& reg = sim->things().registry();
    CHECK(reg.all_of<Colonist>(player));
    CHECK(reg.all_of<NobodysTarget>(player));
    const Position& at = reg.get<Position>(player);
    CHECK(at.y > static_cast<float>(counts.middle.y));  // south of the middle, off the field's edge
    CHECK(std::abs(at.x - static_cast<float>(counts.middle.x)) < 4.0f);
    // A minute and a half of battle: no fighter ever knows you as an enemy, and nobody fights on.
    int knownAsEnemy = 0;
    int shots = 0;
    for (int step = 0; step < 2700; ++step) {
        sim->step();
        for (const Event& e : sim->events()) {
            shots += e.type == EventType::ShotFired ? 1 : 0;
        }
        if (step % 30 == 0) {
            for (const auto [pawn, fighter] : reg.view<const Fighter>().each()) {
                for (const KnownEnemy& k : fighter.known) {
                    knownAsEnemy += k.pawn == player ? 1 : 0;
                }
            }
        }
    }
    MESSAGE("shots " << shots << ", times a fighter knew you as an enemy " << knownAsEnemy);
    CHECK(shots > 20);
    CHECK(knownAsEnemy == 0);
}

TEST_CASE("Battle: a fighter with a one-handed melee weapon gets a shield on its arm, a gunner doesn't") {
    // sneed 2026-12-10: "the default will be for pawns to wield a shield with 1 hand melee weapon".
    SimSettings settings;
    settings.seed = 5;
    settings.flatMap = true;
    settings.mapSize = 64;
    Sim sim(settings, battleDefs());
    std::vector<RaidSystem::SkirmishFighter> fighters(3);
    fighters[0].weapon = "Melee_Mace";
    fighters[1].weapon = "Gun_AssaultRifle";
    fighters[2].weapon = "Melee_Gladius";
    fighters[2].apparel.push_back(RaidSystem::SkirmishWear{"Apparel_ShieldSmall", "WoodLog"});
    const std::vector<CellPos> cells = {CellPos{20, 20, 0}, CellPos{22, 20, 0}, CellPos{24, 20, 0}};
    std::string error;
    const uint32_t squad = sim.raids().startSkirmish("Pirate", fighters, cells, CellPos{40, 40, 0}, error);
    BATTLE_REQUIRE(squad != 0);
    const entt::registry& reg = sim.things().registry();
    std::vector<Entity> pawns;
    for (const auto [pawn, gear] : reg.view<Gear>().each()) {
        if (gear.weapon != kNoEntity) {
            pawns.push_back(pawn);
        }
    }
    BATTLE_REQUIRE(pawns.size() == 3);
    int maces = 0;
    int rifles = 0;
    int gladii = 0;
    for (const Entity pawn : pawns) {
        const Gear& gear = reg.get<Gear>(pawn);
        const std::string weapon = sim.defs().get(reg.get<Thing>(gear.weapon).def).defName();
        const Entity shield = sim.combat().apparelStats().shieldWorn(reg, pawn);
        const std::string shieldName = shield == kNoEntity ? std::string() : sim.defs().get(reg.get<Thing>(shield).def).defName();
        if (weapon == "Melee_Mace") {
            ++maces;
            CHECK(shieldName == "Apparel_ShieldMedium");
            CHECK(sim.combat().apparelStats().activeShield(reg, pawn) == shield);
            const MadeOf* made = shield == kNoEntity ? nullptr : reg.try_get<MadeOf>(shield);
            CHECK((made != nullptr && sim.defs().get(made->stuff).defName() == "Steel"));
        } else if (weapon == "Gun_AssaultRifle") {
            ++rifles;
            CHECK(shield == kNoEntity);
        } else if (weapon == "Melee_Gladius") {
            ++gladii;
            CHECK(shieldName == "Apparel_ShieldSmall");  // its own shield kept, no second one
        }
    }
    CHECK(maces == 1);
    CHECK(rifles == 1);
    CHECK(gladii == 1);
}
