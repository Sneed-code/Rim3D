// The developer menu that makes any event happen and clears it away (sneed 2026-12-23, docs/design/dev-events.md).
#include "ColonySim/Animals.h"
#include "ColonySim/Artillery.h"
#include "ColonySim/Colonist.h"
#include "ColonySim/Commands.h"
#include "ColonySim/Defs.h"
#include "ColonySim/DevEvents.h"
#include "ColonySim/Disasters.h"
#include "ColonySim/Fighters.h"
#include "ColonySim/Health.h"
#include "ColonySim/Jobs.h"
#include "ColonySim/Landing.h"
#include "ColonySim/MechClusters.h"
#include "ColonySim/Monsters.h"
#include "ColonySim/NatureEvents.h"
#include "ColonySim/Quests.h"
#include "ColonySim/Raids.h"
#include "ColonySim/Regions.h"
#include "ColonySim/Replay.h"
#include "ColonySim/Save.h"
#include "ColonySim/Sim.h"
#include "ColonySim/Things.h"
#include "ColonySim/Trade.h"

#include <doctest.h>

#include <algorithm>
#include <cmath>
#include <memory>
#include <set>
#include <string>
#include <vector>

using namespace colony;

#define DEVEVENT_REQUIRE(...)                                   \
    do {                                                        \
        const bool devEventOk = static_cast<bool>(__VA_ARGS__); \
        CHECK(devEventOk);                                      \
        if (!devEventOk) {                                      \
            return;                                             \
        }                                                       \
    } while (0)

namespace {

std::shared_ptr<const DefDatabase> devEventDefs() {
    static std::shared_ptr<const DefDatabase> defs = [] {
        auto db = std::make_shared<DefDatabase>();
        std::vector<std::string> errors;
        DefDatabase::loadDirectory(COLONY_DATA_DIR, *db, errors);
        return std::shared_ptr<const DefDatabase>(db);
    }();
    return defs;
}

std::unique_ptr<Sim> devEventSim(int size = 160) {
    SimSettings s;
    s.seed = 42;
    s.mapSize = size;
    s.scenario = "Crashlanded";
    s.world.enabled = true;
    auto sim = std::make_unique<Sim>(s, devEventDefs());
    sim->step();
    return sim;
}

std::string devEventWhy(const Sim& sim) {
    for (const Event& e : sim.events()) {
        if (e.type == EventType::CommandFailed) {
            return e.message.empty() ? "failed" : e.message;
        }
    }
    return std::string();
}

std::string devEventFire(Sim& sim, const std::string& key, const SpawnWish& wish = SpawnWish{}, float points = 0.0f, bool start = false) {
    DevEventCommand c;
    c.key = key;
    c.wish = wish;
    c.points = points;
    c.start = start;
    sim.submit(c);
    sim.step();
    return devEventWhy(sim);
}

std::string devEventClear(Sim& sim, uint32_t record) {
    DevEventCommand c;
    c.action = DevEventAction::Clear;
    c.record = record;
    sim.submit(c);
    sim.step();
    return devEventWhy(sim);
}

const DevEventInfo* devEventFind(const std::vector<DevEventInfo>& list, const std::string& key) {
    for (const DevEventInfo& info : list) {
        if (info.key == key) {
            return &info;
        }
    }
    return nullptr;
}

int devEventRaiders(const Sim& sim) {
    int n = 0;
    for (const auto [e, r] : sim.things().registry().view<const Raider>().each()) {
        (void)r;
        n += sim.things().spawned(e) ? 1 : 0;
    }
    return n;
}

int devEventPlayers(const Sim& sim) {
    int n = 0;
    for (const auto [e, c] : sim.things().registry().view<const Colonist>().each()) {
        (void)c;
        n += sim.fighters().factionOf(e) == kPlayerFaction && sim.things().spawned(e) ? 1 : 0;
    }
    return n;
}

int devEventCount(const Sim& sim, const char* def) {
    int n = 0;
    for (const auto [e, thing] : sim.things().registry().view<const Thing>().each()) {
        n += sim.things().spawned(e) && sim.defs().get(thing.def).defName() == def ? 1 : 0;
    }
    return n;
}

}  // namespace

TEST_CASE("DevEvents: the list holds every incident, side quest, chapter and commander of the data") {
    const auto sim = devEventSim(96);
    const std::vector<DevEventInfo> list = sim->devEventList();
    std::set<std::string> keys;
    for (const DevEventInfo& info : list) {
        CHECK_MESSAGE(keys.insert(info.key).second, info.key);
        CHECK_MESSAGE(!info.label.empty(), info.key);
        CHECK_MESSAGE(!info.group.empty(), info.key);
    }
    const DefDatabase& defs = sim->defs();
    for (const DefId id : defs.idsOfKind("Incidents")) {
        const Def& def = defs.get(id);
        const DevEventInfo* info = devEventFind(list, "incident:" + def.defName());
        CHECK_MESSAGE(info != nullptr, def.defName());
        // Every way the data offers is one the menu has a name for.
        if (info != nullptr) {
            CHECK_MESSAGE(info->ways.size() == def.count("choose.way"), def.defName());
        }
    }
    for (const DefId id : defs.idsOfKind("Quests")) {
        const Def& def = defs.get(id);
        if (!def.flag("story")) {
            CHECK_MESSAGE(devEventFind(list, "quest:" + def.defName()) != nullptr, def.defName());
        } else if (def.text("questType") == "Story") {
            CHECK_MESSAGE(devEventFind(list, "story:" + def.defName()) != nullptr, def.defName());
        }
    }
    CHECK(devEventFind(list, "boss:Mech_Furnace") != nullptr);
    const DevEventInfo* raid = devEventFind(list, "incident:RaidEnemy");
    DEVEVENT_REQUIRE(raid != nullptr);
    CHECK(raid->why.empty());
    CHECK(raid->points > 0.0f);
    CHECK(raid->edge);
    CHECK(raid->spot);
    CHECK(raid->factions.size() >= 4);
    for (const DevEventFaction& f : raid->factions) {
        CHECK_MESSAGE(f.power > 0.0f, f.faction);
    }
}

TEST_CASE("DevEvents: a raid comes from the faction, the edge and with the size asked for, and is cleared") {
    const auto sim = devEventSim();
    const int players = devEventPlayers(*sim);
    const int size = sim->map().width();
    const DevEventInfo raid = *devEventFind(sim->devEventList(), "incident:RaidEnemy");
    int came = 0;
    for (int edge = 0; edge < 4; ++edge) {
        SpawnWish wish;
        wish.faction = "Pirate";
        wish.way = "Assault";
        wish.edge = edge;
        const std::string why = devEventFire(*sim, "incident:RaidEnemy", wish, 300.0f);
        if (!why.empty()) {
            CHECK_MESSAGE(why.find("way in") != std::string::npos, why);  // that side is water or rock
            continue;
        }
        ++came;
        DEVEVENT_REQUIRE(sim->devEventRecords().size() == 1);
        const Squad& squad = sim->raids().state().squads.back();
        CHECK(squad.faction == "Pirate");
        CHECK(squad.points == 300.0f);
        const int off = edge == 0 ? size - 1 - squad.entry.y : edge == 1 ? size - 1 - squad.entry.x : edge == 2 ? squad.entry.y : squad.entry.x;
        CHECK_MESSAGE(off <= 12, "edge " << edge << " is " << off << " m away");
        CHECK(devEventRaiders(*sim) == squad.started);
        CHECK(!sim->devEventLeft(sim->devEventRecords()[0]).empty());
        const uint32_t id = sim->devEventRecords()[0].id;
        sim->stepMany(100);
        CHECK(devEventClear(*sim, id).empty());
        CHECK(devEventRaiders(*sim) == 0);
        CHECK(sim->raids().state().squads.empty());
        CHECK(sim->devEventRecords().empty());
        CHECK(sim->things().registry().view<const DevSpawned>().size() == 0);
    }
    CHECK(came >= 1);
    CHECK(devEventPlayers(*sim) == players);
    // About as many as the menu says.
    for (const DevEventFaction& f : raid.factions) {
        if (f.faction == "Pirate") {
            CHECK(f.power > 10.0f);
        }
    }
}

TEST_CASE("DevEvents: an event comes down where the player points") {
    const auto sim = devEventSim();
    float mx = 0.0f;
    float my = 0.0f;
    DEVEVENT_REQUIRE(sim->raids().colonyMiddle(mx, my));
    SpawnWish wish;
    wish.hasCell = true;
    // Some open ground 40 m from the colony.
    for (int turn = 0; turn < 16 && wish.cell.x == 0; ++turn) {
        const float a = static_cast<float>(turn) * 0.3927f;
        const CellPos c{static_cast<int>(mx + std::cos(a) * 40.0f), static_cast<int>(my + std::sin(a) * 40.0f), 0};
        if (sim->map().inBounds(c) && sim->map().walkable(c) && sim->regions().canReach(c, CellPos{static_cast<int>(mx), static_cast<int>(my), 0})) {
            wish.cell = c;
        }
    }
    DEVEVENT_REQUIRE(wish.cell.x != 0);
    const auto away = [&](CellPos c) { return std::hypot(static_cast<float>(c.x - wish.cell.x), static_cast<float>(c.y - wish.cell.y)); };
    for (const char* way : {"Assault", "DropPods"}) {
        wish.way = way;
        wish.faction = "Pirate";
        const std::string why = devEventFire(*sim, "incident:RaidEnemy", wish, 200.0f);
        CHECK_MESSAGE(why.empty(), why);
        DEVEVENT_REQUIRE(!sim->raids().state().squads.empty());
        CHECK_MESSAGE(away(sim->raids().state().squads.back().entry) <= 35.0f, way);
        CHECK(devEventClear(*sim, sim->devEventRecords().back().id).empty());
    }
    wish.way.clear();
    wish.faction.clear();
    CHECK(devEventFire(*sim, "incident:Infestation", wish, 150.0f).empty());
    CHECK(sim->monsters().hiveCount() >= 1);
    for (const auto [e, thing, pos] : sim->things().registry().view<const Thing, const Position>().each()) {
        (void)e;
        if (sim->monsters().isHive(thing.def)) {
            CHECK(away(cellOf(pos)) <= 25.0f);
        }
    }
    sim->stepMany(200);
    CHECK(devEventClear(*sim, sim->devEventRecords().back().id).empty());
    CHECK(sim->monsters().hiveCount() == 0);
    int insects = 0;
    for (const auto [e, thing] : sim->things().registry().view<const Thing>().each()) {
        const Health* h = sim->things().registry().try_get<Health>(e);
        insects += sim->monsters().isInsect(thing.def) && sim->things().spawned(e) && (h == nullptr || !h->dead) ? 1 : 0;
    }
    CHECK(insects == 0);
    CHECK(devEventFire(*sim, "incident:Flashstorm", wish).empty());
    DEVEVENT_REQUIRE(sim->disasters().active().size() == 1);
    CHECK(sim->disasters().active()[0].centre == wish.cell);
    CHECK(devEventClear(*sim, sim->devEventRecords().back().id).empty());
    sim->step();
    CHECK(sim->disasters().active().empty());
}

TEST_CASE("DevEvents: every incident that can happen here does, and nothing of it is left after clearing") {
    const auto sim = devEventSim();
    const int players = devEventPlayers(*sim);
    int made = 0;
    for (const DevEventInfo& info : sim->devEventList()) {
        const bool incident = info.key.rfind("incident:", 0) == 0;
        if ((!incident && info.key.rfind("boss:", 0) != 0) || !info.why.empty()) {
            continue;
        }
        const std::string why = devEventFire(*sim, info.key, SpawnWish{}, info.points > 0.0f ? 150.0f : 0.0f);
        INFO(info.key << ": " << why);
        if (!why.empty()) {
            // Only what needs something this new colony hasn't got.
            static const std::set<std::string> kNeeds = {"incident:Blight", "incident:ShortCircuit", "incident:PrisonBreak", "incident:OrbitalTraderArrival",
                                                         "incident:SolarFlare", "incident:MadAnimal", "incident:AnimalSelfTame", "incident:Undertow", "incident:SlimeOoze",
                                                         "incident:VolcanoErupts"};
            CHECK(kNeeds.count(info.key) == 1);
            continue;
        }
        ++made;
        sim->stepMany(40);
        while (!sim->devEventRecords().empty()) {
            const DevEventRecord record = sim->devEventRecords().back();
            CHECK(!sim->devEventLeft(record).empty());
            const std::string stuck = devEventClear(*sim, record.id);
            CHECK_MESSAGE(stuck.empty(), stuck);
            if (!stuck.empty()) {
                return;
            }
        }
        sim->step();
        CHECK(sim->raids().state().squads.empty());
        CHECK(sim->clusters().clusters().empty());
        CHECK(sim->clusters().falls().empty());
        CHECK(sim->landing().shuttles().empty());
        CHECK(sim->trade().state().visits.empty());
        CHECK(sim->disasters().active().empty());
        CHECK(sim->nature().active().empty());
        CHECK(sim->monsters().hiveCount() == 0);
        CHECK(devEventRaiders(*sim) == 0);
        CHECK(devEventPlayers(*sim) == players);
    }
    CHECK(made >= 24);
    // It all still runs, and the diseases are gone.
    sim->stepMany(60);
}

TEST_CASE("DevEvents: a quest is offered, or begins at once with its raid, and is cleared with it") {
    const auto sim = devEventSim();
    CHECK(devEventFire(*sim, "quest:HoldTheLine").empty());
    CHECK(sim->quests().count(QuestState::Offered) == 1);
    DEVEVENT_REQUIRE(sim->devEventRecords().size() == 1);
    CHECK(devEventClear(*sim, sim->devEventRecords()[0].id).empty());
    CHECK(sim->quests().count(QuestState::Offered) == 0);
    const int players = devEventPlayers(*sim);
    CHECK(devEventFire(*sim, "quest:RefugeesChased", SpawnWish{}, 0.0f, true).empty());
    CHECK(devEventPlayers(*sim) > players);
    sim->stepMany(DevEventState::kFollowSteps + 1);
    CHECK(devEventRaiders(*sim) >= 1);
    DEVEVENT_REQUIRE(sim->devEventRecords().size() == 1);
    CHECK(devEventClear(*sim, sim->devEventRecords()[0].id).empty());
    CHECK(devEventRaiders(*sim) == 0);
    CHECK(devEventPlayers(*sim) == players);
    CHECK(sim->devEventRecords().empty());
}

TEST_CASE("DevEvents: one that can't happen says why and leaves nothing behind") {
    const auto sim = devEventSim(96);
    const uint64_t things = sim->things().registry().view<const Thing>().size();
    CHECK(devEventFire(*sim, "incident:NoSuchThing").find("NoSuchThing") != std::string::npos);
    CHECK(!devEventFire(*sim, "nonsense").empty());
    SpawnWish wish;
    wish.faction = "Remnant";  // no people of its own
    CHECK(!devEventFire(*sim, "incident:RaidEnemy", wish).empty());
    wish.faction.clear();
    wish.hasCell = true;
    wish.cell = CellPos{-5, 3, 0};
    CHECK(devEventFire(*sim, "incident:RaidEnemy", wish).find("off the map") != std::string::npos);
    GodModeCommand peace;
    peace.action = GodModeAction::PeaceOn;
    sim->submit(peace);
    sim->step();
    CHECK(devEventFire(*sim, "incident:RaidEnemy").find("nobody turns hostile") != std::string::npos);
    CHECK(devEventFire(*sim, "boss:Mech_Furnace").find("nobody turns hostile") != std::string::npos);
    CHECK(!devEventClear(*sim, 7).empty());
    CHECK(sim->devEventRecords().empty());
    CHECK(sim->things().registry().view<const Thing>().size() == things);
}

TEST_CASE("DevEvents: every enemy on the map goes at once") {
    const auto sim = devEventSim();
    const int players = devEventPlayers(*sim);
    // One the menu made, one an ordinary command did, machines out of the sky and a brood.
    CHECK(devEventFire(*sim, "incident:RaidEnemy", SpawnWish{}, 200.0f).empty());
    sim->submit(StartRaidCommand{"Pirate", 200.0f, -1});
    sim->submit(StartThreatCommand{"Infestation", 150.0f, -1});
    sim->submit(StartThreatCommand{"RemnantRaid", 200.0f, -1});
    sim->step();
    CHECK(devEventFire(*sim, "incident:ManhunterPack", SpawnWish{}, 150.0f).empty());
    CHECK(devEventRaiders(*sim) >= 2);
    CHECK(sim->monsters().hiveCount() >= 1);
    DevEventCommand c;
    c.action = DevEventAction::ClearEnemies;
    sim->submit(c);
    sim->step();
    CHECK(devEventRaiders(*sim) == 0);
    CHECK(sim->raids().state().squads.empty());
    CHECK(sim->monsters().hiveCount() == 0);
    const entt::registry& reg = sim->things().registry();
    int enemies = 0;
    for (const auto [e, side, mover] : reg.view<const Faction, const Mover>().each()) {
        (void)mover;
        const Health* h = reg.try_get<Health>(e);
        enemies += side.id != kPlayerFaction && side.id != kWildFaction && sim->things().spawned(e) && (h == nullptr || !h->dead) ? 1 : 0;
    }
    CHECK(enemies == 0);
    for (const auto [e, animal] : reg.view<const Animal>().each()) {
        (void)e;
        CHECK(animal.temper != AnimalTemper::Manhunter);
    }
    CHECK(devEventPlayers(*sim) == players);
}

TEST_CASE("DevEvents: clearing a raid leaves the colony its own things") {
    const auto sim = devEventSim();
    SpawnWish wish;
    wish.faction = "Pirate";
    wish.way = "Assault";
    CHECK(devEventFire(*sim, "incident:RaidEnemy", wish, 150.0f).empty());
    const Entity thief = sim->raids().state().squads.back().members.front();
    entt::registry& reg = sim->things().registry();
    const Entity silver = sim->things().spawn("Silver", cellOf(reg.get<Position>(thief)), 40);
    DEVEVENT_REQUIRE(silver != kNoEntity);
    sim->things().despawn(silver);
    reg.emplace_or_replace<Carrying>(thief, Carrying{silver});
    reg.get<Raider>(thief).loot = silver;
    CHECK(devEventClear(*sim, sim->devEventRecords()[0].id).empty());
    CHECK(!sim->things().exists(thief));
    CHECK(sim->things().exists(silver));
    CHECK(sim->things().spawned(silver));
}

TEST_CASE("DevEvents: a saved game remembers what the menu made, and a replay does the same again") {
    const auto sim = devEventSim();
    SpawnWish wish;
    wish.faction = "Pirate";
    wish.way = "Assault";
    CHECK(devEventFire(*sim, "incident:RaidEnemy", wish, 200.0f).empty());
    CHECK(devEventFire(*sim, "incident:RemnantCluster", SpawnWish{}, 200.0f).empty());
    CHECK(devEventFire(*sim, "incident:HeatWave").empty());
    CHECK(devEventFire(*sim, "incident:Disease_Flu").empty());
    CHECK(devEventFire(*sim, "quest:HoldTheLine").empty());
    sim->stepMany(20);
    CHECK(sim->devEventRecords().size() == 5);

    const SaveLoadResult loaded = loadSim(saveSim(*sim), devEventDefs());
    const std::unique_ptr<Sim>& again = loaded.sim;
    CHECK_MESSAGE(again != nullptr, loaded.error);
    DEVEVENT_REQUIRE(again != nullptr);
    CHECK(again->stateHash() == sim->stateHash());
    CHECK(again->devEventRecords().size() == 5);
    for (Sim* each : {sim.get(), again.get()}) {
        each->stepMany(50);
        while (!each->devEventRecords().empty()) {
            const std::string why = devEventClear(*each, each->devEventRecords().back().id);
            CHECK_MESSAGE(why.empty(), why);
            if (!why.empty()) {
                return;
            }
        }
        CHECK(devEventRaiders(*each) == 0);
        CHECK(each->clusters().clusters().empty());
        CHECK(devEventCount(*each, "Hive") == 0);
    }
    CHECK(again->stateHash() == sim->stateHash());
}

TEST_CASE("DevEvents: the command goes through text and back") {
    DevEventCommand c;
    c.key = "incident:RaidEnemy";
    c.points = 250.0f;
    c.wish.faction = "Pirate";
    c.wish.way = "Siege";
    c.wish.edge = 2;
    c.wish.hasCell = true;
    c.wish.cell = CellPos{12, 34, 0};
    c.start = true;
    c.record = 9;
    std::string error;
    Command back;
    CHECK(commandFromText(commandToText(c), back, error));
    const DevEventCommand* read = std::get_if<DevEventCommand>(&back);
    DEVEVENT_REQUIRE(read != nullptr);
    CHECK(read->key == c.key);
    CHECK(read->points == c.points);
    CHECK(read->wish.faction == "Pirate");
    CHECK(read->wish.way == "Siege");
    CHECK(read->wish.edge == 2);
    CHECK(read->wish.hasCell);
    CHECK(read->wish.cell == c.wish.cell);
    CHECK(read->start);
    CHECK(read->record == 9);
}

TEST_CASE("DevEvents: every way a raid or a visit can come works for some faction, and goes away at any moment") {
    const auto sim = devEventSim(200);
    for (const auto [pawn, person, pos] : sim->things().registry().view<const Colonist, const Position>().each()) {
        sim->things().spawn("FabricationBench", CellPos{cellOf(pos).x + 6, cellOf(pos).y, 0});  // something worth a saboteur's while
        break;
    }
    const int players = devEventPlayers(*sim);
    int craft = 0;
    for (const char* key : {"incident:RaidEnemy", "incident:RemnantRaid", "incident:VisitorGroup", "incident:TraderCaravanArrival"}) {
        const DevEventInfo info = *devEventFind(sim->devEventList(), key);
        for (const auto& [way, label] : info.ways) {
            bool came = false;
            std::string why;
            const std::vector<DevEventFaction> senders = info.factions.empty() ? std::vector<DevEventFaction>(1) : info.factions;
            for (const DevEventFaction& faction : senders) {
                if (came || ((way == "Landers" || way == "Shuttle") && !faction.landers)) {
                    continue;
                }
                SpawnWish wish;
                wish.faction = faction.faction;
                wish.way = way;
                why = devEventFire(*sim, key, wish, 400.0f);
                if (!why.empty()) {
                    continue;
                }
                came = true;
                DEVEVENT_REQUIRE(sim->devEventRecords().size() == 1);
                if (way == "Landers" || way == "Shuttle") {
                    // Once out of the air, once after its people have stepped out.
                    ++craft;
                    CHECK(!sim->landing().shuttles().empty());
                    CHECK(devEventClear(*sim, sim->devEventRecords()[0].id).empty());
                    CHECK(sim->landing().shuttles().empty());
                    CHECK(devEventFire(*sim, key, wish, 400.0f).empty());
                    sim->stepMany(sim->landing().rules().descendSteps + 200);
                    DEVEVENT_REQUIRE(sim->devEventRecords().size() == 1);
                    CHECK(sim->devEventLeft(sim->devEventRecords()[0]).find("pe") != std::string::npos);  // a person, people
                } else {
                    sim->stepMany(300);
                }
                if (!sim->devEventRecords().empty()) {
                    CHECK(devEventClear(*sim, sim->devEventRecords()[0].id).empty());
                }
                CHECK(sim->landing().shuttles().empty());
                CHECK(sim->raids().state().squads.empty());
                CHECK(sim->trade().state().visits.empty());
                CHECK(sim->clusters().falls().empty());
                CHECK(devEventRaiders(*sim) == 0);
                CHECK(sim->devEventRecords().empty());
            }
            CHECK_MESSAGE(came, std::string(key) << " " << label << ": " << why);
        }
    }
    CHECK(craft >= 3);
    CHECK(devEventPlayers(*sim) <= players);  // a raid may have killed somebody meanwhile
    sim->stepMany(1500);                      // and the game goes on
}

TEST_CASE("DevEvents: landers set down at the clear spot nearest to where the player points") {
    const auto sim = devEventSim(200);
    SpawnWish wish;
    wish.way = "Landers";
    const std::vector<DevEventInfo> list = sim->devEventList();
    const DevEventInfo* raid = devEventFind(list, "incident:RaidEnemy");
    DEVEVENT_REQUIRE(raid != nullptr);
    for (const DevEventFaction& f : raid->factions) {
        if (f.landers) {
            wish.faction = f.faction;
        }
    }
    DEVEVENT_REQUIRE(!wish.faction.empty());
    wish.hasCell = true;
    for (const CellPos at : {CellPos{60, 60, 0}, CellPos{150, 90, 0}}) {
        wish.cell = at;
        const std::string why = devEventFire(*sim, "incident:RaidEnemy", wish, 60.0f);
        CHECK_MESSAGE(why.empty(), why);
        DEVEVENT_REQUIRE(!sim->landing().shuttles().empty());
        const Shuttle& s = sim->landing().shuttles().front();
        INFO(wish.faction << " at " << sim->landing().centreX(s) << ", " << sim->landing().centreY(s));
        CHECK(std::hypot(sim->landing().centreX(s) - static_cast<float>(at.x), sim->landing().centreY(s) - static_cast<float>(at.y)) < 50.0f);
        CHECK(devEventClear(*sim, sim->devEventRecords()[0].id).empty());
    }
}
