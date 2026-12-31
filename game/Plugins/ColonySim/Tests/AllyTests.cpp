#include "ColonySim/Allies.h"
#include "ColonySim/Artillery.h"
#include "ColonySim/Colonist.h"
#include "ColonySim/Combat.h"
#include "ColonySim/Commands.h"
#include "ColonySim/Defense.h"
#include "ColonySim/Defs.h"
#include "ColonySim/Events.h"
#include "ColonySim/Fighters.h"
#include "ColonySim/Health.h"
#include "ColonySim/Prisoners.h"
#include "ColonySim/Raids.h"
#include "ColonySim/Replay.h"
#include "ColonySim/Save.h"
#include "ColonySim/Sim.h"
#include "ColonySim/Snapshot.h"
#include "ColonySim/Things.h"
#include "ColonySim/Trade.h"

#include "FuelTestHelper.h"

#include <doctest.h>

#include <algorithm>
#include <memory>
#include <string>
#include <vector>

using namespace colony;

// Friendly factions that fight beside the colony (docs/design/allies.md).

#define ALLY_REQUIRE(...)      \
    do {                       \
        const bool allyOk_ = (__VA_ARGS__); \
        CHECK_MESSAGE(allyOk_, #__VA_ARGS__); \
        if (!allyOk_) {        \
            return;            \
        }                      \
    } while (0)

namespace {

constexpr const char* kFriend = "FrayCompact";

std::shared_ptr<const DefDatabase> allyDefs() {
    static const std::shared_ptr<const DefDatabase> defs = [] {
        auto db = std::make_shared<DefDatabase>();
        std::vector<std::string> errors;
        DefDatabase::loadDirectory(COLONY_DATA_DIR, *db, errors);
        CHECK(errors.empty());
        return db;
    }();
    return defs;
}

// The Crashlanded colonists on a flat map, a console that works, and the Fray Compact as good a friend as asked.
std::unique_ptr<Sim> allySim(float goodwill = 90.0f, uint64_t seed = 11, int size = 128) {
    SimSettings s;
    s.seed = seed;
    s.mapSize = size;
    s.flatMap = true;
    s.wildAnimals = false;
    s.scenario = "Crashlanded";
    auto sim = std::make_unique<Sim>(s, allyDefs());
    sim->trade().setRunning([](Entity) { return true; });
    sim->things().spawn("CommsConsole", CellPos{size / 2 + 12, size / 2 + 12, 0});
    std::string error;
    sim->trade().adjustGoodwill(kFriend, goodwill - sim->trade().goodwill(kFriend), error);
    sim->step();
    return sim;
}

struct AllyLog {
    std::vector<std::string> news;
    int horns = 0;     // RaidArrived
    int left = 0;      // PawnLeftMap
    int stolen = 0;    // ItemStolen or PawnKidnapped
    bool has(const std::string& words) const {
        return std::any_of(news.begin(), news.end(), [&](const std::string& n) { return n.find(words) != std::string::npos; });
    }
};

void allyNote(const Sim& sim, AllyLog& log) {
    for (const Event& e : sim.events()) {
        if (e.type == EventType::AllyNews) {
            log.news.push_back(e.message);
        }
        log.horns += e.type == EventType::RaidArrived ? 1 : 0;
        log.left += e.type == EventType::PawnLeftMap ? 1 : 0;
        log.stolen += e.type == EventType::ItemStolen || e.type == EventType::PawnKidnapped ? 1 : 0;
    }
}

// Steps until `done` says so. False if it never does.
template <typename Done>
bool allyRun(Sim& sim, int steps, AllyLog& log, Done done) {
    for (int i = 0; i < steps; ++i) {
        sim.step();
        allyNote(sim, log);
        if (done()) {
            return true;
        }
    }
    return false;
}

const Contingent* allyGroup(const Sim& sim, const std::string& faction = kFriend) {
    for (const Contingent& c : sim.allies().state().contingents) {
        if (c.faction == faction) {
            return &c;
        }
    }
    return nullptr;
}

std::vector<Entity> allyPawns(Sim& sim, const std::string& faction, bool up) {
    const FactionId id = sim.raids().factionId(faction);
    std::vector<Entity> out;
    for (const Entity e : sim.things().registry().view<const Raider>()) {
        if (sim.things().spawned(e) && sim.fighters().factionOf(e) == id && (!up || !sim.health().incapacitated(e))) {
            out.push_back(e);
        }
    }
    std::sort(out.begin(), out.end());
    return out;
}

Entity allyColonist(Sim& sim) {
    for (const Entity e : sim.things().registry().view<const Colonist>()) {
        if (sim.fighters().factionOf(e) == kPlayerFaction) {
            return e;
        }
    }
    return kNoEntity;
}

void allyKill(Sim& sim, const std::vector<Entity>& pawns) {
    for (const Entity e : pawns) {
        sim.health().kill(e, DeathCause::BloodLoss);
    }
}

// Shot in both legs: down, but not about to die of it.
void allyCripple(Sim& sim, Entity pawn, float blow = 6.0f) {
    const std::vector<std::string> parts = sim.health().partLabels(sim.things().registry().get<Thing>(pawn).def);
    Rng rng(5);
    const DefId blunt = sim.health().damageTypeId("Blunt");
    for (int round = 0; round < 40 && !sim.health().incapacitated(pawn); ++round) {
        for (int i = 0; i < static_cast<int>(parts.size()); ++i) {
            if (parts[static_cast<size_t>(i)].find("leg") != std::string::npos) {
                sim.health().applyDamage(pawn, blunt, blow, i, rng);
            }
        }
    }
}

// Pirates at the west edge, and friends asked for and here.
bool allyBring(Sim& sim, AllyLog& log, float raid = 500.0f, const char* pay = "goodwill", int size = 1) {
    std::string error;
    if (!sim.raids().startRaid("Pirate", raid, 3, RaidStrategy::Assault, -1.0f, error)) {
        MESSAGE(error);
        return false;
    }
    // No volunteers: they would come beside those asked for.
    AllyState state = sim.allies().state();
    state.seenSquad = sim.raids().state().nextSquad;
    CHECK(sim.allies().restore(state, error));
    AllyCommand ask;
    ask.action = "ask";
    ask.faction = kFriend;
    ask.pay = pay;
    ask.size = size;
    if (!sim.allyCommand(ask, error)) {
        MESSAGE(error);
        return false;
    }
    return allyRun(sim, 2 * static_cast<int>(kSecondsPerHour), log, [&] {
        const Contingent* c = allyGroup(sim);
        // Those who come by parachute (gliders.md) are all here once the last has jumped.
        return c != nullptr && c->phase == AllyPhase::Fighting &&
               std::none_of(sim.raids().state().squads.begin(), sim.raids().state().squads.end(), [&](const Squad& q) {
                   return q.aboard > 0 && std::find(c->squads.begin(), c->squads.end(), q.id) != c->squads.end();
               });
    });
}

}  // namespace

TEST_CASE("Allies: asking needs an ally, an enemy, a console, and costs goodwill once a day") {
    auto sim = allySim(30.0f);
    AllyTerms t = sim->allyTerms(kFriend, AllyPay::Goodwill, 1);
    CHECK_FALSE(t.can);
    CHECK(t.why.find("not the colony's allies") != std::string::npos);
    std::string error;
    CHECK(sim->trade().adjustGoodwill(kFriend, 60.0f, error));
    t = sim->allyTerms(kFriend, AllyPay::Goodwill, 1);
    CHECK_FALSE(t.can);
    CHECK(t.why.find("nobody to fight") != std::string::npos);
    CHECK_FALSE(sim->allyTerms("Pirate", AllyPay::Goodwill, 1).can);
    CHECK_FALSE(sim->allyTerms("OldCrews", AllyPay::Silver, 1).can);  // nobody who fights
    CHECK_FALSE(sim->allyTerms("NoSuchFaction", AllyPay::Goodwill, 1).can);

    ALLY_REQUIRE(sim->raids().startRaid("Pirate", 500.0f, 3, RaidStrategy::Assault, -1.0f, error));
    t = sim->allyTerms(kFriend, AllyPay::Goodwill, 1);
    CHECK_MESSAGE(t.can, t.why);
    CHECK(t.goodwill == doctest::Approx(31.0f));
    CHECK(t.people > 0);
    CHECK(sim->allyTerms(kFriend, AllyPay::Goodwill, 2).points > t.points);
    CHECK(sim->allyTerms(kFriend, AllyPay::Goodwill, 0).goodwill < t.goodwill);
    // Without a console nobody hears the call.
    sim->trade().setRunning([](Entity) { return false; });
    CHECK_FALSE(sim->allyTerms(kFriend, AllyPay::Goodwill, 1).can);
    sim->trade().setRunning([](Entity) { return true; });

    const float before = sim->trade().goodwill(kFriend);
    AllyCommand ask;
    ask.action = "ask";
    ask.faction = kFriend;
    CHECK(sim->allyCommand(ask, error));
    CHECK(sim->trade().goodwill(kFriend) == doctest::Approx(before - 31.0f));
    CHECK_FALSE(sim->allyCommand(ask, error));  // they are on their way
    // Sent back on the road; and not asked again the same day.
    ask.action = "dismiss";
    CHECK(sim->allyCommand(ask, error));
    CHECK(sim->allies().state().contingents.empty());
    CHECK_FALSE(sim->allyCommand(ask, error));
    CHECK(sim->trade().adjustGoodwill(kFriend, 60.0f, error));
    t = sim->allyTerms(kFriend, AllyPay::Goodwill, 1);
    CHECK_FALSE(t.can);
    CHECK(t.why.find("ask again") != std::string::npos);
    ask.action = "bribe";
    CHECK_FALSE(sim->allyCommand(ask, error));
}

TEST_CASE("Allies: a faction that is no enemy fights for silver, cheaper for a friend") {
    auto sim = allySim(10.0f);
    std::string error;
    ALLY_REQUIRE(sim->raids().startRaid("Pirate", 500.0f, 3, RaidStrategy::Assault, -1.0f, error));
    const AllyTerms cool = sim->allyTerms(kFriend, AllyPay::Silver, 0);
    CHECK(sim->trade().adjustGoodwill(kFriend, 60.0f, error));
    const AllyTerms warm = sim->allyTerms(kFriend, AllyPay::Silver, 0);
    CHECK(warm.silver > 0);
    CHECK(warm.silver < cool.silver);
    CHECK(sim->trade().adjustGoodwill(kFriend, -75.0f, error));
    CHECK_FALSE(sim->allyTerms(kFriend, AllyPay::Silver, 0).can);  // it doesn't like the colony
    CHECK(sim->trade().adjustGoodwill(kFriend, 25.0f, error));

    AllyCommand ask;
    ask.action = "ask";
    ask.faction = kFriend;
    ask.pay = "silver";
    ask.size = 2;
    const int price = sim->allyTerms(kFriend, AllyPay::Silver, 2).silver;
    while (sim->trade().silverOnMap() < price) {
        CHECK_FALSE(sim->allyCommand(ask, error));
        ALLY_REQUIRE(sim->things().spawn("Silver", CellPos{70 + sim->trade().silverOnMap() / 500, 70, 0}, 500) != kNoEntity);
    }
    const int had = sim->trade().silverOnMap();
    const float goodwill = sim->trade().goodwill(kFriend);
    CHECK(sim->allyCommand(ask, error));
    CHECK(sim->trade().silverOnMap() == had - price);
    CHECK(sim->trade().goodwill(kFriend) == doctest::Approx(goodwill));
    // Hired, not allied: on the colony's side all the same once here.
    AllyLog log;
    ALLY_REQUIRE(allyRun(*sim, 2 * static_cast<int>(kSecondsPerHour), log, [&] { return allyGroup(*sim) != nullptr && allyGroup(*sim)->phase == AllyPhase::Fighting; }));
    sim->step();
    CHECK(sim->trade().relation(kFriend) == Relation::Neutral);
    for (const Entity e : allyPawns(*sim, kFriend, false)) {
        CHECK(sim->fighters().sideOf(e) == kPlayerFaction);
    }
}

TEST_CASE("Allies: they fight the raid beside the colony, take nothing and go home") {
    auto sim = allySim();
    AllyLog log;
    ALLY_REQUIRE(allyBring(*sim, log, 600.0f, "goodwill", 2));
    CHECK(log.has("to fight beside you"));
    CHECK(log.horns <= 1);  // the pirates'; friends coming are no raid
    const std::vector<Entity> friends = allyPawns(*sim, kFriend, true);
    ALLY_REQUIRE(!friends.empty());
    sim->step();
    CHECK(sim->fighters().sideOf(friends.front()) == kPlayerFaction);
    CHECK_FALSE(sim->prisoners().capturable(friends.front()));

    // Told apart at a glance: the view says whose side they are on.
    Snapshot snap;
    sim->writeSnapshot(snap);
    int marked = 0;
    for (const ThingView& v : snap.things) {
        marked += v.ally ? 1 : 0;
        if (v.ally) {
            CHECK(v.faction == sim->raids().factionId(kFriend));
        }
    }
    CHECK(marked == static_cast<int>(friends.size()));

    // Nobody of the colony's shoots at them or they at the colony's.
    const float before = sim->trade().goodwill(kFriend);
    int foesDown = 0;
    int betrayals = 0;
    const bool gone = allyRun(*sim, 14 * static_cast<int>(kSecondsPerHour), log, [&] {
        for (const Event& e : sim->events()) {
            foesDown += e.type == EventType::PawnDowned && sim->things().exists(e.thing) && sim->fighters().sideOf(e.thing) != kPlayerFaction ? 1 : 0;
        }
        for (const auto [e, f] : sim->things().registry().view<const Fighter>().each()) {
            if (f.target != kNoEntity && sim->things().exists(f.target) && sim->fighters().sideOf(e) == sim->fighters().sideOf(f.target)) {
                ++betrayals;
            }
        }
        return allyGroup(*sim) == nullptr;
    });
    CHECK(gone);
    CHECK(foesDown > 0);
    CHECK(betrayals == 0);
    CHECK(allyPawns(*sim, kFriend, true).empty());
    CHECK(log.has("went home"));
    CHECK(log.stolen == 0);
    MESSAGE("goodwill ", before, " -> ", sim->trade().goodwill(kFriend));
    for (const std::string& n : log.news) {
        MESSAGE(n);
    }
}

TEST_CASE("Allies: when nobody is left to fight they carry their wounded home") {
    auto sim = allySim();
    AllyLog log;
    ALLY_REQUIRE(allyBring(*sim, log));
    allyKill(*sim, allyPawns(*sim, "Pirate", false));
    const std::vector<Entity> friends = allyPawns(*sim, kFriend, true);
    ALLY_REQUIRE(friends.size() >= 3);
    allyCripple(*sim, friends.front());
    ALLY_REQUIRE(sim->health().incapacitated(friends.front()));
    sim->things().registry().get<Raider>(friends[1]).cornered = true;  // one that had turned to fight to the death
    const float before = sim->trade().goodwill(kFriend);
    bool carried = false;
    CHECK(allyRun(*sim, 3 * static_cast<int>(kSecondsPerHour), log, [&] {
        carried = carried || (sim->things().exists(friends.front()) && sim->things().registry().all_of<Kidnapped>(friends.front()));
        return allyGroup(*sim) == nullptr;
    }));
    CHECK(carried);
    CHECK_FALSE(sim->things().exists(friends.front()));  // home, not left behind
    CHECK(allyPawns(*sim, kFriend, false).empty());
    CHECK(log.left == static_cast<int>(friends.size()));
    CHECK(log.stolen == 0);
    CHECK(log.has("pick up their wounded"));
    CHECK(log.has("all " + std::to_string(friends.size()) + " of them"));
    CHECK(sim->trade().goodwill(kFriend) >= before - 0.1f);
}

TEST_CASE("Allies: those too hurt to walk are fetched after the rest have run") {
    auto sim = allySim();
    AllyLog log;
    ALLY_REQUIRE(allyBring(*sim, log));
    allyKill(*sim, allyPawns(*sim, "Pirate", false));
    const std::vector<Entity> friends = allyPawns(*sim, kFriend, true);
    for (const Entity e : friends) {
        allyCripple(*sim, e, 100.0f);  // nobody on their feet, nor soon again
    }
    CHECK(allyRun(*sim, 6 * static_cast<int>(kSecondsPerHour), log, [&] { return allyGroup(*sim) == nullptr; }));
    for (const std::string& n : log.news) {
        MESSAGE(n);
    }
    CHECK(log.has("came back for their wounded"));
    CHECK(allyPawns(*sim, kFriend, true).empty());
}

TEST_CASE("Allies: their dead cost goodwill, and more when the colony killed them") {
    auto sim = allySim();
    AllyLog log;
    ALLY_REQUIRE(allyBring(*sim, log, 500.0f, "goodwill", 2));
    allyKill(*sim, allyPawns(*sim, "Pirate", false));
    std::vector<Entity> friends = allyPawns(*sim, kFriend, true);
    ALLY_REQUIRE(friends.size() >= 5);
    std::string error;
    CHECK(sim->trade().adjustGoodwill(kFriend, 80.0f, error));
    const auto die = [&](size_t i, Entity by) {
        Event e;  // the end of a step in which it died
        e.type = EventType::PawnDied;
        e.thing = friends[i];
        e.target = by;
        sim->health().kill(friends[i], DeathCause::BloodLoss);
        sim->allies().settle({e});
    };
    const Entity pirate = sim->things().spawn("Human", CellPos{20, 20, 0});
    sim->things().registry().emplace_or_replace<Faction>(pirate, Faction{sim->raids().factionId("Pirate")});
    const Entity colonist = allyColonist(*sim);
    ALLY_REQUIRE(sim->allies().colonysOwn(colonist));
    float was = sim->trade().goodwill(kFriend);
    die(0, pirate);
    const float beside = was - sim->trade().goodwill(kFriend);
    CHECK(beside == doctest::Approx(20.0f / static_cast<float>(allyGroup(*sim)->started)));
    was = sim->trade().goodwill(kFriend);
    die(1, colonist);
    CHECK(was - sim->trade().goodwill(kFriend) == doctest::Approx(15.0f));
    CHECK(allyGroup(*sim)->phase == AllyPhase::Fighting);
    die(2, colonist);
    CHECK(allyGroup(*sim)->phase != AllyPhase::Fighting);  // they have had enough
    CHECK(sim->allies().state().memory.front().lostToYou == 2);
    die(3, colonist);
    CHECK(sim->trade().hostile(kFriend));  // and now it is war
    CHECK(allyGroup(*sim) == nullptr);
    sim->step();
    for (const Entity e : allyPawns(*sim, kFriend, false)) {
        CHECK(sim->fighters().sideOf(e) != kPlayerFaction);
    }
    CHECK_FALSE(sim->allyTerms(kFriend, AllyPay::Silver, 1).can);
}

TEST_CASE("Allies: a stray shot is forgiven, a habit isn't, and an attack order is no accident") {
    auto sim = allySim();
    AllyLog log;
    ALLY_REQUIRE(allyBring(*sim, log));
    const std::vector<Entity> friends = allyPawns(*sim, kFriend, true);
    const Entity colonist = allyColonist(*sim);
    const auto hit = [&](Entity by) {
        for (int i = 0; i < sim->allies().rules().accidentGapSteps + 1; ++i) {
            sim->step();
        }
        const float was = sim->trade().goodwill(kFriend);
        sim->allies().hurt(friends.back(), by);
        sim->allies().hurt(friends.back(), by);  // a burst is one mistake
        sim->allies().settle({});
        return was - sim->trade().goodwill(kFriend);
    };
    allyKill(*sim, allyPawns(*sim, "Pirate", false));
    CHECK(hit(friends.front()) == doctest::Approx(0.0f));  // their own business
    CHECK(hit(colonist) == doctest::Approx(0.0f));
    CHECK(hit(colonist) == doctest::Approx(0.0f));
    CHECK(hit(colonist) == doctest::Approx(3.0f));
}

TEST_CASE("Allies: an attack order on one of them is no accident") {
    auto sim = allySim();
    AllyLog log;
    ALLY_REQUIRE(allyBring(*sim, log));
    const std::vector<Entity> friends = allyPawns(*sim, kFriend, true);
    const Entity colonist = allyColonist(*sim);
    std::string error;
    CHECK(sim->fighters().draft(colonist, true, error));
    sim->step();
    ALLY_REQUIRE(sim->things().registry().all_of<Fighter>(colonist));
    sim->things().registry().get<Fighter>(colonist).forcedTarget = friends.back();
    const float was = sim->trade().goodwill(kFriend);
    sim->allies().hurt(friends.back(), colonist);
    sim->allies().settle({});
    CHECK(sim->trade().goodwill(kFriend) < was - 5.0f);
}

TEST_CASE("Allies: the colony's guns and traps leave them alone") {
    for (const bool friendly : {true, false}) {
        SimSettings settings;
        settings.seed = 1;
        settings.mapSize = 96;
        settings.flatMap = true;
        settings.wildAnimals = false;
        Sim sim(settings, allyDefs());
        std::string error;
        sim.trade().adjustGoodwill(kFriend, (friendly ? 90.0f : -90.0f) - sim.trade().goodwill(kFriend), error);
        testFueled(sim, sim.things().spawn("WoodFiredGenerator", CellPos{10, 10, 0}));
        for (int x = 12; x <= 14; ++x) {
            sim.things().spawn("PowerConduit", CellPos{x, 10, 0});
        }
        const Entity turret = sim.things().spawn("Turret_Mini", CellPos{15, 10, 0});
        const Entity trap = sim.things().spawn("TrapSpike", CellPos{40, 40, 0});
        ALLY_REQUIRE(turret != kNoEntity && trap != kNoEntity);
        const Entity pawn = sim.things().spawn("Human", CellPos{25, 10, 0});
        sim.submit(SetFactionCommand{pawn, sim.raids().factionId(kFriend)});
        int shots = 0;
        for (int i = 0; i < 300; ++i) {
            sim.step();
            shots += static_cast<int>(std::count_if(sim.events().begin(), sim.events().end(), [&](const Event& e) { return e.type == EventType::ShotFired && e.thing == turret; }));
        }
        CHECK((shots == 0) == friendly);
        CHECK(sim.defense().knows(pawn, trap) == friendly);  // shown the way round, like the colony's own
    }
}

TEST_CASE("Allies: friends may come unasked, and every friendly raid goes home") {
    // Volunteers: with chance on the colony's side within a few raids.
    int came = 0;
    for (uint64_t seed = 1; seed <= 12 && came == 0; ++seed) {
        auto sim = allySim(95.0f, seed);
        std::string error;
        ALLY_REQUIRE(sim->raids().startRaid("Pirate", 600.0f, 3, RaidStrategy::Assault, -1.0f, error));
        sim->step();
        sim->step();
        if (const Contingent* c = allyGroup(*sim)) {
            ++came;
            CHECK(c->pay == AllyPay::Volunteer);
            CHECK(sim->trade().goodwill(kFriend) > 90.0f);  // free
        }
    }
    CHECK(came == 1);
    // A small raid brings nobody.
    for (uint64_t seed = 1; seed <= 6; ++seed) {
        auto sim = allySim(95.0f, seed);
        std::string error;
        ALLY_REQUIRE(sim->raids().startRaid("Pirate", 150.0f, 3, RaidStrategy::Assault, -1.0f, error));
        sim->step();
        sim->step();
        CHECK(allyGroup(*sim) == nullptr);
    }
    // An ally's thieves (a dev command) are friends too: no stealing, and home they go.
    auto sim = allySim(95.0f);
    std::string error;
    sim->things().spawn("Gold", CellPos{66, 66, 0}, 50);
    ALLY_REQUIRE(sim->raids().startRaid(kFriend, 300.0f, 1, RaidStrategy::Thieves, -1.0f, error));
    AllyLog log;
    CHECK(allyRun(*sim, 2 * static_cast<int>(kSecondsPerHour), log, [&] { return !log.news.empty() && allyGroup(*sim) == nullptr; }));
    CHECK(log.stolen == 0);
    CHECK(log.horns == 0);
    CHECK(allyPawns(*sim, kFriend, false).empty());
}

TEST_CASE("Allies: nobody comes while nobody is hostile, and those here go home") {
    auto sim = allySim();
    AllyLog log;
    ALLY_REQUIRE(allyBring(*sim, log));
    GodModeCommand peace;
    peace.action = GodModeAction::PeaceOn;
    sim->submit(peace);
    sim->step();
    CHECK_FALSE(sim->allyTerms(kFriend, AllyPay::Goodwill, 1).can);
    CHECK(allyRun(*sim, 3 * static_cast<int>(kSecondsPerHour), log, [&] { return allyPawns(*sim, kFriend, true).empty(); }));
    CHECK_FALSE(sim->trade().hostile(kFriend));
}

TEST_CASE("Allies: a save in the middle of it goes on the same, and the command replays") {
    auto sim = allySim();
    AllyLog log;
    ALLY_REQUIRE(allyBring(*sim, log));
    const std::vector<Entity> friends = allyPawns(*sim, kFriend, true);
    ALLY_REQUIRE(friends.size() >= 2);
    const auto same = [&](int steps) {
        const std::vector<uint8_t> bytes = saveSim(*sim);
        SaveLoadResult loaded = loadSim(bytes, allyDefs());
        CHECK_MESSAGE(loaded.sim != nullptr, loaded.error);
        if (loaded.sim == nullptr) {
            return;
        }
        CHECK(loaded.sim->stateHash() == sim->stateHash());
        for (int i = 0; i < steps; ++i) {
            sim->step();
            loaded.sim->step();
        }
        CHECK(loaded.sim->stateHash() == sim->stateHash());
        CHECK(loaded.sim->allies().state().contingents.size() == sim->allies().state().contingents.size());
    };
    same(300);
    // And while they pick up their wounded.
    allyKill(*sim, allyPawns(*sim, "Pirate", false));
    allyCripple(*sim, friends.front());
    ALLY_REQUIRE(allyRun(*sim, 1200, log, [&] { return allyGroup(*sim) == nullptr || allyGroup(*sim)->phase == AllyPhase::Gathering; }));
    ALLY_REQUIRE(allyGroup(*sim) != nullptr);
    same(300);

    Replay replay;
    AllyCommand ask;
    ask.map = 77;
    ask.action = "ask";
    ask.faction = kFriend;
    ask.pay = "silver";
    ask.size = 2;
    replay.commands.push_back(LoggedCommand{3, ask});
    Replay back;
    std::string error;
    CHECK_MESSAGE(readReplay(writeReplay(replay), back, error), error);
    ALLY_REQUIRE(back.commands.size() == 1);
    const AllyCommand* got = std::get_if<AllyCommand>(&back.commands.front().command);
    ALLY_REQUIRE(got != nullptr);
    CHECK(got->map == 77);
    CHECK(got->faction == kFriend);
    CHECK(got->pay == "silver");
    CHECK(got->size == 2);
}

TEST_CASE("allies: a loaded game knows its friends before its first step") {
    // Who is an ally isn't saved. A loaded game worked it out at the end of its first step, so friends who came in that
    // step went for the colonists as raiders do, and it played on differently from the game that was saved.
    const std::unique_ptr<Sim> sim = allySim(90.0f);
    const FactionId friends = sim->raids().factionId(kFriend);  // a faction the colony has met
    sim->step();
    ALLY_REQUIRE(sim->trade().relation(kFriend) == Relation::Ally);
    CHECK(sim->fighters().alliedWithPlayer(friends));
    const std::vector<uint8_t> bytes = saveSim(*sim);
    SaveLoadResult loaded = loadSim(bytes, allyDefs());
    ALLY_REQUIRE(loaded.sim != nullptr);
    CHECK(loaded.sim->fighters().allies() == sim->fighters().allies());
    CHECK(loaded.sim->fighters().alliedWithPlayer(friends));

    // Friendship that ends counts from the end of that step on, the same in a game loaded there.
    std::string error;
    sim->trade().adjustGoodwill(kFriend, -150.0f, error);
    sim->step();
    CHECK_FALSE(sim->fighters().alliedWithPlayer(friends));
}
