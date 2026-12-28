#include "ColonySim/Apparel.h"
#include "ColonySim/Clock.h"
#include "ColonySim/Colonist.h"
#include "ColonySim/Combat.h"
#include "ColonySim/Commander.h"
#include "ColonySim/Commands.h"
#include "ColonySim/Construction.h"
#include "ColonySim/Defs.h"
#include "ColonySim/Fighters.h"
#include "ColonySim/Health.h"
#include "ColonySim/Raids.h"
#include "ColonySim/Save.h"
#include "ColonySim/Sim.h"
#include "ColonySim/Snapshot.h"
#include "ColonySim/Things.h"
#include "ColonySim/Trade.h"
#include "ColonySim/Troops.h"

#include <doctest.h>

#include <algorithm>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <map>
#include <memory>
#include <sstream>
#include <string>
#include <vector>

using namespace colony;

#define FCT_REQUIRE(...)                                   \
    do {                                                   \
        const bool fctOk = static_cast<bool>(__VA_ARGS__); \
        INFO(#__VA_ARGS__);                                \
        CHECK(fctOk);                                      \
        if (!fctOk) {                                      \
            return;                                        \
        }                                                  \
    } while (0)

// These tests check docs/design/factions.md.
namespace {

std::shared_ptr<const DefDatabase> fctDefs() {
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
        std::vector<DefSource> sources;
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

std::unique_ptr<Sim> fctSim(uint64_t seed = 11, int size = 128, bool people = true) {
    SimSettings settings;
    settings.seed = seed;
    settings.mapSize = size;
    settings.flatMap = true;
    if (people) {
        settings.scenario = "Crashlanded";
    }
    return std::make_unique<Sim>(settings, fctDefs());
}

std::vector<Entity> fctColonists(Sim& sim) {
    std::vector<Entity> out;
    for (const auto [pawn, colonist] : sim.things().registry().view<const Colonist>().each()) {
        if (sim.fighters().factionOf(pawn) == kPlayerFaction) {
            out.push_back(pawn);
        }
    }
    std::sort(out.begin(), out.end());
    return out;
}

bool fctRaid(Sim& sim, const std::string& faction, float points, RaidStrategy way) {
    std::string error;
    const bool ok = sim.raids().startRaid(faction, points, 0, way, -1.0f, error);
    INFO(error);
    CHECK(ok);
    return ok;
}

int fctDeeds(const Sim& sim, const std::string& what) {
    return static_cast<int>(std::count_if(sim.events().begin(), sim.events().end(),
                                          [&](const Event& e) { return e.type == EventType::RaidDeed && e.message == what; }));
}

// Nobody of the colony fights or sees anything: the raiders do what they came for.
void fctKnockOut(Sim& sim) {
    for (const Entity c : fctColonists(sim)) {
        sim.things().destroy(c);
    }
}

}  // namespace

TEST_CASE("Factions: the cast is what sneed asked for") {
    const DefDatabase& defs = *fctDefs();
    std::map<std::string, int> firstFriends;
    for (const DefId id : defs.idsOfKind("Factions")) {
        const Def& f = defs.get(id);
        INFO(f.defName());
        if (f.flag("firstFriend")) {
            ++firstFriends[f.text("techLevel")];
            CHECK_FALSE(f.flag("hostile"));
            CHECK(f.numberAt("startingGoodwill", 0, 0.0) == 10.0);
            CHECK(f.numberAt("startingGoodwill", 1, 0.0) == 10.0);
            const Def* rival = defs.find("Factions", f.text("rival"));
            FCT_REQUIRE(rival != nullptr);
            CHECK(rival->numberAt("startingGoodwill", 1, 0.0) <= -50.0);
            CHECK_FALSE(rival->flag("permanentEnemy"));
            CHECK(rival->text("techLevel") == f.text("techLevel"));
        }
        // Every raider and everybody it needs exist.
        for (size_t i = 0; i < f.count("pawnKinds"); ++i) {
            CHECK(defs.find("PawnKinds", f.text(("pawnKinds." + std::to_string(i) + ".kind").c_str())) != nullptr);
        }
        if (!f.text("beforeThen").empty()) {
            CHECK(defs.find("Factions", f.text("beforeThen")) != nullptr);
        }
    }
    CHECK(firstFriends["Neolithic"] == 1);
    CHECK(firstFriends["Medieval"] == 1);
    CHECK(firstFriends["Industrial"] == 1);
    for (const char* name : {"Pirate", "RedLedger", "Gorewired", "HollowChoir"}) {
        const Def* f = defs.find("Factions", name);
        FCT_REQUIRE(f != nullptr);
        CHECK(f->flag("permanentEnemy"));
        CHECK(f->text("techLevel") == "Modern");
        CHECK_FALSE(factionEmerged(*f, 1.0, 100.0f));
        CHECK(factionEmerged(*f, 60.0, 2000.0f));
        CHECK(factionStandIn(defs, name, 1.0, 100.0f) != name);
        CHECK(factionStandIn(defs, name, 60.0, 2000.0f) == name);
    }
    CHECK(defs.find("Factions", "Concord")->flag("neverHostile"));
    CHECK(defs.find("Factions", "SevenShores")->text("techLevel") == "Modern");
    CHECK(defs.find("Factions", "Survivors")->flag("noReputation"));
}

TEST_CASE("Factions: reputation runs to war at -50 and to an alliance at 50, and a war doesn't end by waiting") {
    auto sim = fctSim();
    TradeSystem& trade = sim->trade();
    std::string error;
    CHECK(trade.goodwill("ValeWardens") == 10.0f);
    CHECK(trade.relation("ValeWardens") == Relation::Neutral);
    CHECK(trade.adjustGoodwill("ValeWardens", 40.0f, error, "test"));
    CHECK(trade.relation("ValeWardens") == Relation::Ally);
    CHECK(trade.adjustGoodwill("ValeWardens", -99.0f, error, "test"));
    CHECK(trade.relation("ValeWardens") == Relation::Neutral);
    CHECK(trade.adjustGoodwill("ValeWardens", -1.0f, error, "test"));
    CHECK(trade.relation("ValeWardens") == Relation::Hostile);
    // The Concord never goes to war, survivors are nobody's friends or enemies.
    trade.adjustGoodwill("Concord", -100.0f, error, "test");
    CHECK(trade.goodwill("Concord") <= -50.0f);
    CHECK(trade.relation("Concord") == Relation::Neutral);
    CHECK_FALSE(trade.hostile("Concord"));
    CHECK(trade.relation("Survivors") == Relation::Neutral);
    CHECK(trade.relation("Pirate") == Relation::Hostile);
}

TEST_CASE("Factions: tech level isn't strength: skill and gear come from the faction") {
    auto sim = fctSim(5, 160, false);
    const auto average = [&](const char* faction, float& quality) {
        std::string error;
        CHECK(sim->raids().startRaid(faction, 1200.0f, -1, RaidStrategy::Assault, -1.0f, error));
        INFO(error);
        const std::vector<Entity> members = sim->raids().state().squads.back().members;
        float skill = 0.0f;
        quality = 0.0f;
        int pieces = 0;
        for (const Entity m : members) {
            const Colonist& who = sim->things().registry().get<Colonist>(m);
            int best = 0;
            for (const SkillRecord& s : who.skills) {
                best = std::max(best, s.def == "Shooting" || s.def == "Melee" ? s.level : 0);
            }
            skill += static_cast<float>(best);
            const Gear& gear = sim->things().registry().get<Gear>(m);
            if (const auto* q = sim->things().registry().valid(gear.weapon) ? sim->things().registry().try_get<colony::Quality>(gear.weapon) : nullptr) {
                quality += static_cast<float>(q->level);
                ++pieces;
            }
        }
        quality /= static_cast<float>(std::max(1, pieces));
        return skill / static_cast<float>(std::max<size_t>(1, members.size()));
    };
    float fierce = 0.0f;
    float savage = 0.0f;
    float banner = 0.0f;
    const float fierceSkill = average("ClanFierce", fierce);
    const size_t few = sim->raids().state().squads.back().members.size();
    const float savageSkill = average("ClanSavage", savage);
    const size_t many = sim->raids().state().squads.back().members.size();
    average("BlackBanner", banner);
    CHECK(fierceSkill > savageSkill + 4.0f);
    CHECK(fierce > savage + 1.5f);
    CHECK(many > few + few / 2);
}

TEST_CASE("Factions: saboteurs blow up one thing and leave") {
    auto sim = fctSim(21, 128);
    fctKnockOut(*sim);
    const Entity bench = sim->things().spawn("FabricationBench", CellPos{64, 64, 0});
    FCT_REQUIRE(bench != kNoEntity);
    FCT_REQUIRE(fctRaid(*sim, "RedLedger", 500.0f, RaidStrategy::Saboteurs));
    CHECK(sim->raids().state().squads.back().mission.thing == bench);
    CHECK(sim->raids().describe(sim->raids().state().squads.back()).find("blow up") != std::string::npos);
    int charges = 0;
    int blown = 0;
    for (int i = 0; i < 12000 && !sim->raids().state().squads.empty(); ++i) {
        sim->step();
        charges += fctDeeds(*sim, "charge");
        blown += fctDeeds(*sim, "blown");
    }
    CHECK(charges == 1);
    CHECK(blown == 1);
    CHECK_FALSE(sim->things().exists(bench));
    CHECK(sim->raids().state().squads.empty());
}

TEST_CASE("Factions: the Gorewired never run and eat who they catch") {
    auto sim = fctSim(22, 128);
    const std::vector<Entity> people = fctColonists(*sim);
    FCT_REQUIRE(!people.empty());
    FCT_REQUIRE(fctRaid(*sim, "Gorewired", 900.0f, RaidStrategy::Frenzy));
    const uint32_t id = sim->raids().state().squads.back().id;
    const std::vector<Entity> pack = sim->raids().state().squads.back().members;
    // Most of them drop at once: any other raid would run now.
    for (size_t i = 0; i + 2 < pack.size(); ++i) {
        sim->health().kill(pack[i], DeathCause::VitalPartLost);
    }
    int ate = 0;
    bool routed = false;
    for (int i = 0; i < 15000 && ate == 0; ++i) {
        sim->step();
        ate += fctDeeds(*sim, "ate");
        for (const Squad& s : sim->raids().state().squads) {
            routed = routed || (s.id == id && s.state == SquadState::Rout);
        }
        const bool left = std::any_of(pack.begin(), pack.end(), [&](Entity m) { return sim->things().spawned(m) && !sim->health().incapacitated(m); });
        if (!left) {
            break;
        }
    }
    CHECK_FALSE(routed);
}

TEST_CASE("Factions: a frenzied pack goes back to its meal when an order pulled it away") {
    auto sim = fctSim(23, 128);
    const std::vector<Entity> people = fctColonists(*sim);
    FCT_REQUIRE(!people.empty());
    for (const Entity c : people) {
        sim->health().kill(c, DeathCause::VitalPartLost);
    }
    FCT_REQUIRE(fctRaid(*sim, "Gorewired", 300.0f, RaidStrategy::Frenzy));
    entt::registry& reg = sim->things().registry();
    int ate = 0;
    for (int i = 0; i < 20000 && ate == 0; ++i) {
        sim->step();
        ate += fctDeeds(*sim, "ate");
        // An officer's order, again and again until they are near: it leaves them with no way to go.
        if (i < 600 && i % 90 == 0) {
            for (const Squad& s : sim->raids().state().squads) {
                for (const Entity m : s.members) {
                    if (sim->things().spawned(m) && reg.all_of<Fighter>(m)) {
                        reg.get<Fighter>(m).hasGoal = false;
                    }
                }
            }
        }
    }
    CHECK(ate > 0);
}

TEST_CASE("Factions: thieves leave the rags where they lie, and going home with loot disheartens nobody") {
    auto sim = fctSim(24, 128);
    fctKnockOut(*sim);
    for (const auto [item, thing, pos, stack] : sim->things().registry().view<const Thing, const Position, const StackCount>().each()) {
        if (thing.category == ThingCategory::Item) {
            sim->things().destroy(item);
        }
    }
    for (int i = 0; i < 6; ++i) {
        sim->things().spawn("Silver", CellPos{60 + 2 * i, 64, 0}, 300);
    }
    // Old clothes on their way in.
    for (int i = 0; i < 6; ++i) {
        sim->things().spawn("Apparel_TShirt", CellPos{64 + i, 100, 0});
        sim->things().spawn("Apparel_TShirt", CellPos{64 + i, 20, 0});
    }
    FCT_REQUIRE(fctRaid(*sim, "Pirate", 900.0f, RaidStrategy::Thieves));
    int rags = 0;
    int silver = 0;
    const DefId shirt = sim->defs().idOf("Things", "Apparel_TShirt");
    for (int i = 0; i < 6000 && !sim->raids().state().squads.empty(); ++i) {
        sim->step();
        for (const Event& e : sim->events()) {
            if (e.type == EventType::ItemStolen) {
                (e.def == shirt ? rags : silver) += 1;
            }
        }
        for (const Squad& s : sim->raids().state().squads) {
            // Nobody was hurt: they only leave once the job is done.
            CHECK_FALSE((s.state == SquadState::Rout && s.mission.stage != MissionStage::Done && silver < 3));
        }
    }
    CHECK(rags == 0);
    CHECK(silver >= 3);
}

TEST_CASE("Factions: the Hollow Choir comes unseen, and is noticed when it is close") {
    auto sim = fctSim(23, 128);
    FCT_REQUIRE(fctRaid(*sim, "HollowChoir", 500.0f, RaidStrategy::Abductors));
    const uint32_t id = sim->raids().state().squads.back().id;
    CHECK(sim->raids().unseen(id));
    sim->stepMany(60);
    CHECK_FALSE(sim->raids().state().alarm);  // nobody knows
    bool told = false;
    int spotted = 0;
    for (int i = 0; i < 9000 && spotted == 0; ++i) {
        sim->step();
        spotted += fctDeeds(*sim, "spotted");
        told = told || std::any_of(sim->events().begin(), sim->events().end(), [](const Event& e) { return e.type == EventType::Letter; });
    }
    CHECK(spotted == 1);
    CHECK(told);
    CHECK_FALSE(sim->raids().unseen(id));
}

TEST_CASE("Factions: attacking the Concord's people makes those here strike back, and it is not a war") {
    auto sim = fctSim(31, 128);
    std::string error;
    uint32_t visit = 0;
    FCT_REQUIRE(sim->trade().startVisit("Concord", VisitKind::Visitors, "", -1, visit, error));
    for (int i = 0; i < 600 && sim->trade().state().visits.front().members.empty(); ++i) {
        sim->step();
    }
    sim->stepMany(60);
    const std::vector<Entity> guests = sim->trade().state().visits.front().members;
    const std::vector<Entity> ours = fctColonists(*sim);
    FCT_REQUIRE(!guests.empty());
    FCT_REQUIRE(!ours.empty());
    const float before = sim->trade().goodwill("Concord");
    // Two strays are forgiven, the third isn't.
    for (int i = 0; i < 2; ++i) {
        sim->trade().hurt(guests.front(), ours.front());
        sim->stepMany(20);
    }
    CHECK(sim->trade().grudge("Concord") == nullptr);
    sim->trade().hurt(guests.front(), ours.front());
    sim->stepMany(20);
    const Grudge* grudge = sim->trade().grudge("Concord");
    FCT_REQUIRE(grudge != nullptr);
    CHECK(sim->trade().hostile("Concord"));
    CHECK(sim->trade().goodwill("Concord") < before - 10.0f);
    CHECK(sim->trade().state().visits.front().phase == VisitPhase::Defending);
    const int64_t until = grudge->until;

    // It saves, and the loaded game goes on the same.
    SaveLoadResult loaded = loadSim(saveSim(*sim), fctDefs());
    INFO(loaded.error);
    FCT_REQUIRE(loaded.sim != nullptr);
    FCT_REQUIRE(loaded.sim->trade().grudge("Concord") != nullptr);
    CHECK(loaded.sim->trade().grudge("Concord")->until == until);
    CHECK(loaded.sim->stateHash() == sim->stateHash());

    // Somebody is sent after whoever did it.
    bool justice = false;
    for (int i = 0; i < 4000 && !justice; ++i) {
        sim->step();
        justice = std::any_of(sim->raids().state().squads.begin(), sim->raids().state().squads.end(), [](const Squad& s) { return s.faction == "Concord"; });
    }
    CHECK(justice);
}

TEST_CASE("Factions: a raid that was beaten remembers where the guns stood, and comes from another side") {
    auto sim = fctSim(41, 160);
    CommanderState state;
    WarMemory memory;
    memory.faction = "RedLedger";
    memory.raids = 1;
    memory.beaten = 1;
    memory.lesson = WarLesson::Guns;
    memory.scoutedAt = sim->time().seconds;
    for (int i = 0; i < 6; ++i) {
        memory.spots.push_back(WarSpot{WarSpotKind::Gun, 65.0f + 6.0f * static_cast<float>(i), 60.0f, 1.0f, sim->time().seconds});
    }
    state.memories.push_back(memory);
    std::string error;
    FCT_REQUIRE(sim->commander().restore(state, error));
    const CommanderSystem& commander = sim->commander();
    CHECK(commander.danger("RedLedger", CellPos{80, 2, 0}, CellPos{80, 80, 0}) > commander.danger("RedLedger", CellPos{80, 157, 0}, CellPos{80, 80, 0}));
    CHECK(commander.danger("ClanSavage", CellPos{80, 2, 0}, CellPos{80, 80, 0}) == 0.0f);  // they never plan
    CHECK(commander.strategyFactor("RedLedger", static_cast<RaidStrategyId>(RaidStrategy::DropPods)) > 1.0f);
    CHECK(commander.strategyFactor("RedLedger", static_cast<RaidStrategyId>(RaidStrategy::Assault)) < 1.0f);

    // Same raid many times over: with the memory they mostly pick a way round the guns.
    int guns = 0;
    for (int i = 0; i < 12; ++i) {
        FCT_REQUIRE(sim->raids().startRaid("RedLedger", 300.0f, -1, RaidStrategy::Assault, -1.0f, error));
        guns += sim->raids().state().squads.back().entry.y < 40 ? 1 : 0;
    }
    CHECK(guns <= 3);

    // It saves.
    SaveLoadResult loaded = loadSim(saveSim(*sim), fctDefs());
    INFO(loaded.error);
    FCT_REQUIRE(loaded.sim != nullptr);
    FCT_REQUIRE(loaded.sim->commander().state().memories.size() == 1);
    CHECK(loaded.sim->commander().state().memories.front().spots.size() == 6);
    CHECK(loaded.sim->stateHash() == sim->stateHash());

    sim->submit(CommanderCommand{CommanderAction::PlansOff, {}, CellPos{}, std::string(), 0});
    sim->step();
    CHECK(commander.danger("RedLedger", CellPos{80, 2, 0}, CellPos{80, 80, 0}) == 0.0f);
}

TEST_CASE("Factions: scouts look, go home and tell; what they saw is known to the next raid") {
    auto sim = fctSim(42, 176);
    const Entity turret = sim->things().spawn("Turret_Mini", CellPos{100, 100, 0});
    FCT_REQUIRE(turret != kNoEntity);
    uint32_t squad = 0;
    bool sent = false;
    for (int i = 0; i < 20 && !sent; ++i) {
        sent = sim->raids().scoutFirst("RedLedger", 800.0f, squad);
    }
    FCT_REQUIRE(sent);
    CHECK(sim->raids().unseen(squad));
    CHECK(sim->raids().state().pending.size() == 1);
    for (int i = 0; i < 16000 && !sim->raids().state().squads.empty(); ++i) {
        sim->step();
    }
    CHECK(sim->raids().state().squads.empty());
    sim->stepMany(60);
    const WarMemory* known = sim->commander().memory("RedLedger");
    FCT_REQUIRE(known != nullptr);
    CHECK(known->scoutedAt >= 0);
    CHECK(std::any_of(known->spots.begin(), known->spots.end(), [](const WarSpot& s) { return s.kind == WarSpotKind::Gun; }));
    CHECK_FALSE(sim->raids().scoutFirst("RedLedger", 800.0f, squad));  // they know the place
}
