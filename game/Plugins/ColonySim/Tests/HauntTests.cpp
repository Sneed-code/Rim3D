// The other three monsters (docs/design/haunts.md, party-line.md "The Cradle"): they grab, carry off, and come by night.

#include "ColonySim/Clock.h"
#include "ColonySim/Colonist.h"
#include "ColonySim/Combat.h"
#include "ColonySim/Defs.h"
#include "ColonySim/Events.h"
#include "ColonySim/Fighters.h"
#include "ColonySim/Fire.h"
#include "ColonySim/Gaze.h"
#include "ColonySim/Haunts.h"
#include "ColonySim/Health.h"
#include "ColonySim/Hunter.h"
#include "ColonySim/Map.h"
#include "ColonySim/Narrator.h"
#include "ColonySim/Raids.h"
#include "ColonySim/Save.h"
#include "ColonySim/Sim.h"
#include "ColonySim/Snapshot.h"
#include "ColonySim/Things.h"
#include "ColonySim/Thrown.h"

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

#define HAUNT_REQUIRE(...)                                   \
    do {                                                    \
        const bool hauntOk = static_cast<bool>(__VA_ARGS__); \
        CHECK_MESSAGE(hauntOk, #__VA_ARGS__);                \
        if (!hauntOk) {                                      \
            return;                                         \
        }                                                   \
    } while (0)

namespace {

std::shared_ptr<const DefDatabase> hauntDefs() {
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
        CHECK(DefDatabase::build(sources, tuning.str(), *db, errors));
        return db;
    }();
    return defs;
}

struct HauntWorld {
    std::unique_ptr<Sim> sim;

    explicit HauntWorld(float hour) {
        SimSettings s;
        s.seed = 5;
        s.mapSize = 128;
        s.flatMap = true;
        s.startSecond = 20 * kSecondsPerDay + static_cast<int64_t>(hour * static_cast<float>(kSecondsPerHour));
        sim = std::make_unique<Sim>(s, hauntDefs());
    }
    entt::registry& reg() { return sim->things().registry(); }
    // Standing still, unless `free`: a guard who fights back.
    Entity person(CellPos at, bool free = false) {
        const Entity p = sim->things().spawn("Human", at);
        (void)reg().get_or_emplace<Colonist>(p);
        if (free) {
            Fighter& f = sim->fighters().enlist(p, "drafted");
            f.drafted = true;
            f.anchor = at;
            f.leash = 1.0f;
        } else {
            reg().emplace_or_replace<Stunned>(p, Stunned{100000});
        }
        return p;
    }
    Entity monster(const char* def, const char* faction, CellPos at, Entity prey) {
        const Entity m = sim->things().spawn(def, at);
        reg().emplace_or_replace<Faction>(m, Faction{sim->raids().factionId(faction)});
        Fighter& f = sim->fighters().enlist(m, "hunting");
        f.advances = true;
        f.hasGoal = true;
        const Position& p = reg().get<Position>(prey);
        f.goal = CellPos{static_cast<int>(p.x), static_cast<int>(p.y), 0};
        Hunter h;
        h.aloneSince = std::max<int64_t>(1, sim->time().seconds);
        reg().emplace_or_replace<Hunter>(m, h);
        return m;
    }
    bool untilHeld(Entity prey, int steps = 2400) {
        for (int i = 0; i < steps && !sim->thrown().held(prey); ++i) {
            sim->step();
        }
        return sim->thrown().held(prey);
    }
    bool untilAboard(Entity beast, int steps = 300) {
        for (int i = 0; i < steps && sim->thrown().aboard(beast) == kNoEntity; ++i) {
            sim->step();
        }
        return sim->thrown().aboard(beast) != kNoEntity;
    }
    int told(EventType type, const std::string& what) const {
        int n = 0;
        for (const Event& e : sim->events()) {
            n += e.type == type && e.message == what ? 1 : 0;
        }
        return n;
    }
    Entity found(const char* def) {
        for (const auto [e, thing, health] : reg().view<const Thing, const Health>().each()) {
            if (thing.def == sim->defs().idOf("Things", def) && !health.dead && sim->things().spawned(e)) {
                return e;
            }
        }
        return kNoEntity;
    }
};

}  // namespace

TEST_CASE("Haunts: the Porch Light and the Undertow take hold of somebody and throw them down again") {
    for (const char* def : {"PorchLight", "Undertow"}) {
        CAPTURE(def);
        HauntWorld w(22.0f);
        const Entity prey = w.person(CellPos{64, 64, 0});
        const Entity beast = w.monster(def, "Haunts", CellPos{64, 50, 0}, prey);
        HAUNT_REQUIRE(w.untilHeld(prey));
        CHECK(w.sim->thrown().grabbing(beast));
        CHECK(w.sim->thrown().aboard(beast) == kNoEntity);
        bool flew = false;
        for (int i = 0; i < 200 && !flew; ++i) {
            w.sim->step();
            flew = w.sim->thrown().flying(prey);
        }
        CHECK(flew);
        CHECK_FALSE(w.reg().all_of<Kidnapped>(prey));
    }
}

TEST_CASE("The Cradle: it lays whoever it catches in its ribs and runs home with them, also after a save") {
    HauntWorld w(12.0f);
    const Entity prey = w.person(CellPos{64, 40, 0});
    w.person(CellPos{20, 100, 0});  // the colony goes on
    const Entity beast = w.monster("PartyCradle", "PartyLine", CellPos{64, 28, 0}, prey);
    HAUNT_REQUIRE(w.untilHeld(prey));
    int lifted = 0;
    for (int i = 0; i < 300 && w.sim->thrown().aboard(beast) == kNoEntity; ++i) {
        w.sim->step();
        lifted += w.told(EventType::PawnKidnapped, "lifted");
    }
    HAUNT_REQUIRE(w.sim->thrown().aboard(beast) == prey);
    CHECK(lifted == 1);
    HAUNT_REQUIRE(w.reg().all_of<Kidnapped>(prey));
    CHECK(w.reg().get<Kidnapped>(prey).by == beast);
    CHECK(w.reg().get<Fighter>(beast).mode == FightMode::Flee);
    w.sim->stepMany(20);
    // In its ribs all the way, and drawn as running, not as grabbing.
    const Position& a = w.reg().get<Position>(beast);
    const Position& b = w.reg().get<Position>(prey);
    CHECK(std::hypot(a.x - b.x, a.y - b.y) < 1.2f);
    Snapshot seen;
    w.sim->writeSnapshot(seen);
    const ThingView* view = seen.find(beast);
    HAUNT_REQUIRE(view != nullptr);
    CHECK(view->grabStep == 0);

    const std::vector<uint8_t> bytes = saveSim(*w.sim);
    SaveLoadResult again = loadSim(bytes, hauntDefs());
    HAUNT_REQUIRE(again.sim != nullptr);
    CHECK(saveSim(*again.sim) == bytes);
    int left = 0;
    for (int i = 0; i < 1500 && left == 0; ++i) {
        w.sim->step();
        again.sim->step();
        left += w.told(EventType::PawnKidnapped, "left the map");
    }
    CHECK(left == 1);
    CHECK(again.sim->stateHash() == w.sim->stateHash());
    CHECK((!w.reg().valid(prey) || !w.sim->things().spawned(prey)));
    CHECK((!w.reg().valid(beast) || !w.sim->things().spawned(beast)));
}

TEST_CASE("The Cradle: killed on the way, it lets them go") {
    HauntWorld w(12.0f);
    const Entity prey = w.person(CellPos{64, 64, 0});
    const Entity beast = w.monster("PartyCradle", "PartyLine", CellPos{64, 52, 0}, prey);
    HAUNT_REQUIRE(w.untilHeld(prey));
    HAUNT_REQUIRE(w.untilAboard(beast));
    w.sim->stepMany(10);
    HealthSystem& hs = w.sim->health();
    for (int i = 0; i < 200 && !w.reg().get<Health>(beast).dead; ++i) {
        (void)hs.applyHit(beast, hs.damageTypeId("Cut"), 60.0f, 0);
    }
    HAUNT_REQUIRE(w.reg().get<Health>(beast).dead);
    w.sim->stepMany(3);
    CHECK_FALSE(w.reg().all_of<Kidnapped>(prey));
    CHECK_FALSE(w.sim->thrown().held(prey));
    CHECK(w.sim->things().spawned(prey));
    CHECK_FALSE(w.reg().get<Health>(prey).dead);
}

TEST_CASE("The Cradle: it can't keep the one the story is about, and drops them") {
    HauntWorld w(12.0f);
    const Entity prey = w.person(CellPos{64, 64, 0});
    w.reg().get<Colonist>(prey).protagonist = true;
    const Entity beast = w.monster("PartyCradle", "PartyLine", CellPos{64, 52, 0}, prey);
    HAUNT_REQUIRE(w.untilHeld(prey));
    for (int i = 0; i < 200 && w.sim->thrown().held(prey); ++i) {
        w.sim->step();
        CHECK(w.sim->thrown().aboard(beast) == kNoEntity);
    }
    CHECK_FALSE(w.sim->thrown().held(prey));
    CHECK_FALSE(w.reg().all_of<Kidnapped>(prey));
}

TEST_CASE("The Cradle: it comes with the Party Line's middling raids, the Guess only with the biggest") {
    for (const float points : {600.0f, 1000.0f, 1700.0f}) {
        CAPTURE(points);
        HauntWorld w(12.0f);
        w.person(CellPos{64, 64, 0});
        std::string error;
        HAUNT_REQUIRE(w.sim->raids().startRaid("PartyLine", points, 0, RaidStrategy::Assault, -1.0f, error));
        bool cradle = false;
        bool guess = false;
        for (int i = 0; i < 1100; ++i) {
            w.sim->step();
            cradle = cradle || w.found("PartyCradle") != kNoEntity;
            guess = guess || w.found("PartyGuess") != kNoEntity;
        }
        CHECK(cradle == (points >= 800.0f));
        CHECK(guess == (points >= 1500.0f));
    }
}

TEST_CASE("Haunts: the hours run over midnight") {
    const Def& light = hauntDefs()->get(hauntDefs()->idOf("Things", "PorchLight"));
    CHECK(HauntSystem::awake(light, 20));
    CHECK(HauntSystem::awake(light, 0));
    CHECK(HauntSystem::awake(light, 3));
    CHECK_FALSE(HauntSystem::awake(light, 4));
    CHECK_FALSE(HauntSystem::awake(light, 12));
}

TEST_CASE("Haunts: the Porch Light comes in from the edge at night, and goes home by day") {
    HauntWorld w(3.7f);
    w.person(CellPos{64, 64, 0});
    const Def& incident = w.sim->defs().get(w.sim->defs().idOf("Incidents", "PorchLight"));
    IncidentFiring small;
    small.points = 50.0f;
    CHECK_FALSE(w.sim->haunts().come(incident, small));
    CHECK_FALSE(small.error.empty());
    std::string error;
    HAUNT_REQUIRE(w.sim->narrator().fire("PorchLight", 600.0f, error));
    const Entity light = w.found("PorchLight");
    HAUNT_REQUIRE(light != kNoEntity);
    const Position at = w.reg().get<Position>(light);
    CHECK(std::min({at.x, at.y, 128.0f - at.x, 128.0f - at.y}) < 4.0f);
    CHECK(w.sim->fighters().factionOf(light) == w.sim->raids().factionId("Haunts"));
    // Nobody to be found: it still leaves when it gets light.
    for (const auto [e, colonist] : w.reg().view<const Colonist>().each()) {
        (void)colonist;
        w.reg().get<Position>(e).x = 64.5f;
    }
    bool gone = false;
    for (int i = 0; i < 9000 && !gone; ++i) {
        w.sim->step();
        gone = !w.reg().valid(light) || !w.sim->things().spawned(light);
    }
    CHECK(gone);
    CHECK_FALSE(HauntSystem::awake(w.sim->defs().get(w.sim->defs().idOf("Things", "PorchLight")), w.sim->time().hourOfDay()));

    HauntWorld noon(12.0f);
    noon.person(CellPos{64, 64, 0});
    IncidentFiring byDay;
    byDay.points = 600.0f;
    CHECK_FALSE(noon.sim->haunts().come(incident, byDay));
    CHECK_FALSE(noon.sim->haunts().ready(incident));  // so the narrator doesn't draw it
    HauntWorld night(23.0f);
    CHECK_FALSE(night.sim->haunts().ready(incident));  // nobody there
    night.person(CellPos{64, 64, 0});
    CHECK(night.sim->haunts().ready(incident));
}

TEST_CASE("Haunts: the Undertow needs water, comes up out of it, and goes back under") {
    HauntWorld dry(23.0f);
    dry.person(CellPos{64, 64, 0});
    const Def& incident = dry.sim->defs().get(dry.sim->defs().idOf("Incidents", "Undertow"));
    IncidentFiring f;
    f.points = 600.0f;
    CHECK_FALSE(dry.sim->haunts().come(incident, f));
    CHECK(f.error == "there is no water near the colony for it to come out of");
    CHECK_FALSE(dry.sim->haunts().ready(incident));

    HauntWorld w(4.7f);
    for (int y = 90; y < 104; ++y) {
        for (int x = 40; x < 90; ++x) {
            w.sim->editMap().setTerrain(CellPos{x, y, 0}, Terrain::ShallowWater);
        }
    }
    w.sim->step();
    const Entity prey = w.person(CellPos{64, 40, 0});
    CHECK(w.sim->haunts().ready(incident));
    std::string error;
    const bool came = w.sim->narrator().fire("Undertow", 600.0f, error);
    CHECK_MESSAGE(came, error);
    const Entity heap = w.found("Undertow");
    HAUNT_REQUIRE(heap != kNoEntity);
    const auto wet = [&](Entity e) {
        const Position& p = w.reg().get<Position>(e);
        return w.sim->map().waterDepthAt(p.x, p.y) > 0.2f;
    };
    CHECK(wet(heap));
    w.reg().get<Position>(prey).y = 40.5f;
    bool left = false;
    bool wasWet = false;
    for (int i = 0; i < 9000 && !left; ++i) {
        wasWet = wet(heap);
        w.sim->step();
        left = !w.reg().valid(heap) || !w.sim->things().spawned(heap);
    }
    CHECK(left);
    CHECK(wasWet);  // under, not off over the land
}

// The dungeon monsters (docs/design/dungeon-monsters.md).
namespace {

int hauntCount(HauntWorld& w, const char* def) {
    int n = 0;
    for (const auto [e, thing, health] : w.reg().view<const Thing, const Health>().each()) {
        n += thing.def == w.sim->defs().idOf("Things", def) && !health.dead && w.sim->things().spawned(e) ? 1 : 0;
    }
    return n;
}

void hauntKill(HauntWorld& w, Entity e) {
    HealthSystem& hs = w.sim->health();
    for (int i = 0; i < 400 && !w.reg().get<Health>(e).dead; ++i) {
        (void)hs.applyHit(e, hs.damageTypeId("Cut"), 80.0f, 0);
    }
    // (It died between two steps here, so the step doesn't see it as its own.)
    const std::vector<Event> all = w.sim->events();
    size_t from = all.size();
    while (from > 0 && !(all[from - 1].type == EventType::PawnDied && all[from - 1].thing == e)) --from;
    HAUNT_REQUIRE(from > 0);
    w.sim->haunts().comeApart(all, from - 1);
    w.sim->haunts().letGo(all, from - 1);
}

}  // namespace

TEST_CASE("Dungeon monsters: each of the grown ones takes hold of somebody and lets them go again") {
    for (const char* def : {"SpiderHuntsman", "SpiderWidow", "SpiderPale", "MimicChest", "MimicCrate", "SlimeCube", "SlimeOoze", "SlimeTar", "Mindleech", "MindElder", "MindHusk"}) {
        CAPTURE(def);
        HauntWorld w(23.0f);
        const Entity prey = w.person(CellPos{64, 64, 0});
        w.monster(def, "Haunts", CellPos{64, 58, 0}, prey);
        HAUNT_REQUIRE(w.untilHeld(prey));
        int steps = 0;
        for (; steps < 400 && w.sim->thrown().held(prey); ++steps) {
            w.sim->step();
        }
        CHECK(steps < 200);
        CHECK(w.sim->things().spawned(prey));
    }
}

TEST_CASE("Slimes: a cube that is cut down gets up again as small ones, and those stay down") {
    HauntWorld w(23.0f);
    const Entity man = w.person(CellPos{64, 90, 0});
    const Entity cube = w.monster("SlimeCube", "Haunts", CellPos{64, 40, 0}, man);
    w.sim->stepMany(2);
    hauntKill(w, cube);
    HAUNT_REQUIRE(w.reg().get<Health>(cube).dead);
    w.sim->stepMany(2);
    const int small = hauntCount(w, "SlimeCubeSmall");
    CHECK(small >= 2);
    CHECK(small <= 3);
    const Entity one = w.found("SlimeCubeSmall");
    HAUNT_REQUIRE(one != kNoEntity);
    CHECK(w.sim->fighters().factionOf(one) == w.sim->raids().factionId("Haunts"));
    CHECK(w.reg().all_of<Hunter>(one));
    hauntKill(w, one);
    w.sim->stepMany(2);
    CHECK(hauntCount(w, "SlimeCubeSmall") == small - 1);
}

TEST_CASE("Slimes: one that dies burning leaves nothing to get up") {
    HauntWorld w(23.0f);
    const Entity man = w.person(CellPos{64, 90, 0});
    const Entity ooze = w.monster("SlimeOoze", "Haunts", CellPos{64, 40, 0}, man);
    w.sim->stepMany(2);
    w.reg().emplace_or_replace<Burning>(ooze, Burning{w.sim->time().seconds + 600});
    hauntKill(w, ooze);
    w.sim->stepMany(2);
    CHECK(hauntCount(w, "SlimeOozeSmall") == 0);
}

TEST_CASE("Mimics: a chest until somebody is close") {
    for (const char* def : {"MimicChest", "MimicCrate"}) {
        CAPTURE(def);
        HauntWorld w(12.0f);
        const Entity man = w.person(CellPos{64, 64, 0});
        std::string error;
        HAUNT_REQUIRE(w.sim->narrator().fire(def, 900.0f, error));
        const Entity chest = w.found(def);
        HAUNT_REQUIRE(chest != kNoEntity);
        const Position at = w.reg().get<Position>(chest);
        CHECK(std::hypot(at.x - 64.5f, at.y - 64.5f) > 12.0f);
        w.sim->stepMany(200);
        CHECK(w.sim->haunts().lurks(chest));
        Position& he = w.reg().get<Position>(man);
        he.x = at.x + 2.0f;
        he.y = at.y;
        w.sim->stepMany(40);
        CHECK_FALSE(w.sim->haunts().lurks(chest));
        CHECK(w.untilHeld(man));
    }
}

TEST_CASE("Haunts: young huntsmen come in a pack") {
    HauntWorld w(22.0f);
    (void)w.person(CellPos{64, 64, 0});
    std::string error;
    HAUNT_REQUIRE(w.sim->narrator().fire("SpiderHuntsmanYoung", 360.0f, error));
    CHECK(hauntCount(w, "SpiderHuntsmanYoung") == 6);
}

// ---- the troll, the lich, the wraith and the armoured dead (docs/design/troll.md, undead.md) ----

TEST_CASE("Trolls: takes hold of somebody and throws them") {
    HauntWorld w(23.0f);
    const Entity prey = w.person(CellPos{64, 64, 0});
    w.monster("Troll", "Haunts", CellPos{64, 57, 0}, prey);
    HAUNT_REQUIRE(w.untilHeld(prey));
    int steps = 0;
    for (; steps < 400 && w.sim->thrown().held(prey); ++steps) {
        w.sim->step();
    }
    CHECK(steps < 200);
    CHECK(w.sim->things().spawned(prey));
}

TEST_CASE("The dead: a heap of bones until somebody is close") {
    HauntWorld w(23.0f);
    const Entity man = w.person(CellPos{64, 64, 0});
    std::string error;
    HAUNT_REQUIRE(w.sim->narrator().fire("Skeleton", 500.0f, error));
    CHECK(hauntCount(w, "Skeleton") >= 3);
    const Entity one = w.found("Skeleton");
    HAUNT_REQUIRE(one != kNoEntity);
    const Position at = w.reg().get<Position>(one);
    CHECK(std::hypot(at.x - 64.5f, at.y - 64.5f) > 12.0f);
    w.sim->stepMany(200);
    CHECK(w.sim->haunts().lurks(one));
    Position& he = w.reg().get<Position>(man);
    he.x = at.x + 3.0f;
    he.y = at.y;
    w.sim->stepMany(40);
    CHECK_FALSE(w.sim->haunts().lurks(one));
    CHECK(w.sim->fighters().factionOf(one) == w.sim->raids().factionId("Haunts"));
}

TEST_CASE("The lich: calls the dead up while somebody is near, no more than it can hold, and they fall when it does") {
    HauntWorld w(23.0f);
    const Entity man = w.person(CellPos{64, 64, 0});
    const Entity lich = w.monster("Lich", "Haunts", CellPos{64, 50, 0}, man);
    bool called = false;
    int least = 5000;
    int many = 0;
    for (int k = 0; k < 1700; ++k) {
        w.sim->step();
        if (w.sim->haunts().raises(lich)) {
            called = true;
        }
        if (hauntCount(w, "Skeleton") > 0) {
            least = std::min(least, k);
        }
        many = std::max(many, hauntCount(w, "Skeleton"));
        w.reg().get<Health>(man).injuries.clear();  // he lasts as long as it takes
    }
    CHECK(called);
    CHECK(least < 900);
    CHECK(many >= 2);
    CHECK(many <= 9);
    CHECK(hauntCount(w, "Skeleton") > 0);
    hauntKill(w, lich);
    HAUNT_REQUIRE(w.reg().get<Health>(lich).dead);
    w.sim->stepMany(3);
    CHECK(hauntCount(w, "Skeleton") == 0);
}

TEST_CASE("The lich: calls nobody when there is nobody") {
    HauntWorld w(23.0f);
    const Entity man = w.person(CellPos{120, 120, 0});
    const Entity lich = w.monster("Lich", "Haunts", CellPos{10, 10, 0}, man);
    w.reg().emplace_or_replace<Stunned>(lich, Stunned{100000});
    w.sim->stepMany(900);
    CHECK(hauntCount(w, "Skeleton") == 0);
    CHECK_FALSE(w.sim->haunts().raises(lich));
}

TEST_CASE("The lich: its hand hurts from far off") {
    HauntWorld w(23.0f);
    const Entity man = w.person(CellPos{64, 64, 0});
    const Entity lich = w.monster("Lich", "Haunts", CellPos{64, 53, 0}, man);
    int looks = 0;
    for (int k = 0; k < 500 && looks == 0; ++k) {
        w.sim->step();
        const Gazer* g = w.sim->gaze().of(lich);
        looks = g != nullptr ? g->looks : 0;
    }
    CHECK(looks > 0);
}

TEST_CASE("The wraith, the guard and the knight come and land their blows") {
    for (const char* def : {"Wraith", "DeadGuard", "DeadKnight", "Skeleton", "Lich", "TrollYoung", "TrollWar", "TrollRiver"}) {
        CAPTURE(def);
        HauntWorld w(23.0f);
        const Entity man = w.person(CellPos{64, 64, 0});
        w.monster(def, "Haunts", CellPos{64, 56, 0}, man);
        bool hurt = false;
        for (int k = 0; k < 900 && !hurt; ++k) {
            w.sim->step();
            hurt = !w.reg().get<Health>(man).injuries.empty() || w.reg().get<Health>(man).dead;
        }
        CHECK(hurt);
    }
}

TEST_CASE("Haunts: a monster that is after the colony holds other events, one that lies in wait doesn't, and only so long") {
    HauntWorld w(22.0f);
    (void)w.person(CellPos{64, 64, 0});
    std::string why;
    CHECK_FALSE(w.sim->homeFought());
    CHECK_FALSE(w.sim->underWay(&why));
    const Entity prey = w.person(CellPos{70, 64, 0});
    const Entity beast = w.monster("Troll", "Haunts", CellPos{20, 20, 0}, prey);
    CHECK(w.sim->homeFought());
    CHECK(w.sim->underWay(&why));
    CHECK(why == "the colony is fighting something off");
    CHECK(w.sim->eventsHeld());
    w.reg().emplace<Lurker>(beast);
    CHECK_FALSE(w.sim->homeFought());
    w.reg().remove<Lurker>(beast);
    w.reg().get<Fighter>(beast).mode = FightMode::Flee;
    CHECK_FALSE(w.sim->homeFought());  // on its way out
    w.reg().get<Fighter>(beast).mode = FightMode::Fight;
    CHECK(w.sim->homeFought());
    w.sim->things().destroy(beast);
    CHECK_FALSE(w.sim->homeFought());
    CHECK_FALSE(w.sim->eventsHeld());
}
