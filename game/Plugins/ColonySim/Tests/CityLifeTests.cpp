// The people in the big city's open rooms, and its garrison (docs/design/garrison.md): who is where at which hour, watches and patrols,
// what they do about strangers and enemies, and all of it after a save.
#include "ColonySim/CityLife.h"
#include "ColonySim/CityGround.h"
#include "ColonySim/Combat.h"
#include "ColonySim/Fighters.h"
#include "ColonySim/Raids.h"
#include "ColonySim/Commands.h"
#include "ColonySim/Colonist.h"
#include "ColonySim/Defs.h"
#include "ColonySim/Entity.h"
#include "ColonySim/Looks.h"
#include "ColonySim/Map.h"
#include "ColonySim/Regions.h"
#include "ColonySim/Replay.h"
#include "ColonySim/Save.h"
#include "ColonySim/Sim.h"
#include "ColonySim/Things.h"
#include "ColonySim/Trade.h"
#include "ColonySim/World.h"

#include <doctest.h>

#include <algorithm>
#include <cmath>
#include <map>
#include <memory>
#include <set>
#include <string>
#include <vector>

using namespace colony;

#define CITYLIFE_NEED(...)                                  \
    do {                                                    \
        const bool lifeOk = static_cast<bool>(__VA_ARGS__); \
        CHECK(lifeOk);                                      \
        if (!lifeOk) {                                      \
            return;                                         \
        }                                                   \
    } while (0)

namespace {

std::shared_ptr<const DefDatabase> cityLifeDefs() {
    static std::shared_ptr<const DefDatabase> defs = [] {
        auto db = std::make_shared<DefDatabase>();
        std::vector<std::string> errors;
        DefDatabase::loadDirectory(COLONY_DATA_DIR, *db, errors);
        return std::shared_ptr<const DefDatabase>(db);
    }();
    return defs;
}

struct CityLifeTown {
    std::unique_ptr<Sim> colony;
    Sim* map = nullptr;
    Entity hero = kNoEntity;
    int tile = -1;
};

CityLifeTown cityLifeTravel() {
    CityLifeTown t;
    SimSettings s;
    s.seed = 42;
    s.mapSize = 64;
    s.scenario = "Crashlanded";
    s.world.enabled = true;
    t.colony = std::make_unique<Sim>(s, cityLifeDefs());
    t.tile = t.colony->world() != nullptr ? cityTile(*t.colony->world(), *cityLifeDefs()) : -1;
    for (const auto& [action, text] : std::vector<std::pair<GodModeAction, std::string>>{{GodModeAction::SafeOn, ""}, {GodModeAction::PeaceOn, ""}, {GodModeAction::Travel, std::to_string(t.tile)}}) {
        GodModeCommand c;
        c.action = action;
        c.recipe = text;
        t.colony->submit(c);
        t.colony->step();
    }
    t.map = t.colony->otherMap(t.tile);
    if (t.map != nullptr) {
        t.colony->stepMany(16);
        for (const auto [e, colonist, pos] : t.map->things().registry().view<const Colonist, const Position>().each()) {
            (void)pos;
            t.hero = colonist.protagonist ? e : t.hero;
        }
    }
    return t;
}

void cityLifePut(Sim& map, Entity who, CellPos at) {
    Position& p = map.things().registry().get<Position>(who);
    p.x = static_cast<float>(at.x) + 0.5f;
    p.y = static_cast<float>(at.y) + 0.5f;
}

// The same people at another hour: a second CityLife over the same map with a clock of its own.
struct CityLifeClock {
    GameTime time;
    CityLife life;
    CityLifeClock(Sim& map, Map& ground) : life(map.things(), ground, map.trade(), map.fighters(), map.health(), *cityLifeDefs(), time) {
        life.setCity(*map.city());
        std::string error;
        CHECK(life.restore(map.cityLife().state(), error));
    }
    void at(int hour) {
        time.seconds = static_cast<int64_t>(hour) * kSecondsPerHour + 600;
        time.steps += 15 - time.steps % 15;
        life.step();
    }
};

}  // namespace

TEST_CASE("the big city's rooms have people in them, and its garrison a watch at its posts") {
    CityLifeTown t = cityLifeTravel();
    CITYLIFE_NEED(t.map != nullptr && t.map->city() != nullptr && t.hero != kNoEntity);
    const CityLife& life = t.map->cityLife();
    const CityLifeRules& rules = life.rules();
    const size_t stalls = t.map->city()->stalls.size();
    CHECK(life.state().people.size() == static_cast<size_t>(rules.workers) + std::min(stalls, static_cast<size_t>(rules.keepers)));
    size_t roster = 0;
    for (const CityLifeRules::Kind& k : rules.guards) {
        roster += static_cast<size_t>(k.count);
    }
    CITYLIFE_NEED(life.state().guards.size() == roster);
    const entt::registry& reg = t.map->things().registry();
    // No two are sent to one place, and each can walk there from the square.
    std::set<std::pair<int, int>> taken;
    int placed = 0;
    for (const Entity m : life.state().guards) {
        CITYLIFE_NEED(reg.valid(m));
        const CellPos at = cellOf(reg.get<Position>(m));
        CHECK(t.map->map().walkable(at));
        CHECK(t.map->regions().canReach(t.map->city()->arrival, at));
        placed += taken.insert({at.x, at.y}).second ? 1 : 0;
    }
    CHECK(placed >= static_cast<int>(roster) - 1);

    CityLifeClock clock(*t.map, const_cast<Map&>(t.map->map()));
    std::map<Entity, int> hours;
    for (int hour = 0; hour < 24; ++hour) {
        CAPTURE(hour);
        clock.at(hour);
        int duty = 0;
        int asleep = 0;
        int busy = 0;
        std::set<std::pair<int, int>> goals;
        for (const Entity m : life.state().guards) {
            const bool on = clock.life.onDuty(clock.life.watchOf(m), hour);
            duty += on ? 1 : 0;
            hours[m] += on ? 1 : 0;
            const Fighter& f = reg.get<Fighter>(m);
            goals.insert({f.goal.x, f.goal.y});
            cityLifePut(*t.map, m, f.goal);
            CityPose pose;
            if (clock.life.pose(m, pose)) {
                asleep += pose.act == "Sleep" ? 1 : 0;
                busy += pose.act.empty() ? 0 : 1;
                CHECK_FALSE((on && pose.act == "Sleep"));
            }
        }
        CHECK(duty == static_cast<int>(roster) / rules.watches);
        CHECK(asleep == static_cast<int>(roster) / rules.watches);
        CHECK(busy > asleep);
        CHECK(goals.size() >= roster - 1);  // a place each
    }
    for (const auto& [m, n] : hours) {
        (void)m;
        CHECK(n == 24 / rules.watches);
    }

    // Shops, offices and workshops by day, bed by night.
    const auto count = [&](int hour, const std::string& act) {
        clock.at(hour);
        int n = 0;
        for (const CityPerson& p : clock.life.state().people) {
            cityLifePut(*t.map, p.pawn, reg.get<Fighter>(p.pawn).goal);
            CityPose pose;
            n += clock.life.pose(p.pawn, pose) && (act.empty() ? pose.act != "Sleep" : pose.act == act) ? 1 : 0;
        }
        return n;
    };
    const int day = count(11, "");
    const int bed = count(2, "Sleep");
    MESSAGE(day << " at work at eleven, " << bed << " in bed at two");
    CHECK(day >= 15);
    CHECK(bed >= 8);
    CHECK(count(11, "Sleep") == 0);
}

TEST_CASE("the patrol goes its round, and rooms fill where the player is") {
    CityLifeTown t = cityLifeTravel();
    CITYLIFE_NEED(t.map != nullptr && t.map->city() != nullptr && t.hero != kNoEntity);
    CityLifeClock clock(*t.map, const_cast<Map&>(t.map->map()));
    const entt::registry& reg = t.map->things().registry();
    std::set<int> legs;
    for (int i = 0; i < 2000 && legs.size() < 9; ++i) {
        clock.at(10);
        legs.insert(clock.life.state().leg);
        for (const Entity m : clock.life.state().guards) {
            cityLifePut(*t.map, m, reg.get<Fighter>(m).goal);
        }
    }
    CHECK(legs.size() == 9);

    // Rooms far from the square that nobody has been given: they fill when the player comes near.
    CityLifeState few = clock.life.state();  // this district has more people than places: leave it a few
    few.people.resize(std::min<std::size_t>(few.people.size(), 8));
    std::string error;
    CHECK(clock.life.restore(few, error));
    const std::vector<CrowdPlace>& posts = t.map->city()->posts;
    const auto from = [](const district::Room& r) {  // across the street: nobody appears in a room one stands before
        const double a = r.yaw * 3.14159265 / 180.0;
        return CellPos{static_cast<int>(r.x + 60.0 * std::sin(a)), static_cast<int>(r.y - 60.0 * std::cos(a)), 0};
    };
    const auto places = [&](const district::Room& r, bool taken) {
        const CellPos c = from(r);
        int n = 0;
        for (std::size_t i = 0; i < posts.size(); ++i) {
            const CrowdPlace& p = posts[i];
            const bool open = p.from == p.to || (p.from <= 11 && p.to > 11);
            const double d = std::hypot(static_cast<double>(p.x) - c.x, static_cast<double>(p.y) - c.y);
            const std::vector<CityPerson>& all = clock.life.state().people;
            const bool held = std::any_of(all.begin(), all.end(), [&](const CityPerson& q) { return q.work == static_cast<int>(i); });
            n += open && d > 45.0 && d < 95.0 && held == taken ? 1 : 0;
        }
        return n;
    };
    const district::Room* far = nullptr;
    int most = 0;
    for (const district::Room& r : t.map->city()->rooms) {
        if (std::hypot(r.x - t.map->city()->arrival.x, r.y - t.map->city()->arrival.y) > 200.0 && places(r, false) > most) {
            most = places(r, false);
            far = &r;
        }
    }
    MESSAGE(clock.life.state().people.size() << " people, " << posts.size() << " places of work, " << most << " of them empty round one far room");
    CITYLIFE_NEED(far != nullptr);
    const int before = places(*far, true);
    cityLifePut(*t.map, t.hero, from(*far));
    for (int i = 0; i < 900; ++i) {
        clock.at(11);
    }
    CHECK(places(*far, true) > before);
}

TEST_CASE("strangers are told to leave the garrison's closed rooms, and pay for staying") {
    CityLifeTown t = cityLifeTravel();
    CITYLIFE_NEED(t.map != nullptr && t.map->city() != nullptr && t.hero != kNoEntity);
    CITYLIFE_NEED(!t.map->city()->guarded.empty());
    const Visit* fort = t.map->trade().find(t.map->cityLife().state().garrison);
    CITYLIFE_NEED(fort != nullptr);
    const std::string faction = fort->faction;
    const float before = t.map->trade().goodwill(faction);
    for (const district::GuardedArea& area : t.map->city()->guarded) {
        INFO(area.name);
        int free = 0;  // one can get into every one of them
        for (int dy = -3; dy <= 3; ++dy) {
            for (int dx = -3; dx <= 3; ++dx) {
                const CellPos c{static_cast<int>(area.x) + dx, static_cast<int>(area.y) + dy, 0};
                free += std::fabs(dx) < area.w * 0.5 - 0.5 && std::fabs(dy) < area.d * 0.5 - 0.5 && t.map->map().walkable(c) && t.map->regions().canReach(t.map->city()->arrival, c) ? 1 : 0;
            }
        }
        CHECK(free > 0);
    }
    const district::GuardedArea& room = t.map->city()->guarded.front();
    CellPos in{static_cast<int>(room.x), static_cast<int>(room.y), 0};
    for (int r = 0; r < 4 && !t.map->map().walkable(in); ++r) {
        for (int k = 0; k < 9; ++k) {
            const CellPos c{static_cast<int>(room.x) + (k % 3 - 1) * r, static_cast<int>(room.y) + (k / 3 - 1) * r, 0};
            in = t.map->map().walkable(c) ? c : in;
        }
    }
    CITYLIFE_NEED(t.map->map().walkable(in));
    cityLifePut(*t.map, t.hero, in);
    t.colony->stepMany(60);
    CHECK(t.map->cityLife().state().area >= 0);
    CHECK(t.map->cityLife().state().challenger != kNoEntity);
    t.colony->stepMany(700);
    CHECK(t.map->trade().goodwill(faction) < before);
    CHECK(t.map->cityLife().state().finedAt > 0);
    cityLifePut(*t.map, t.hero, t.map->city()->arrival);
    t.colony->stepMany(30);
    CHECK(t.map->cityLife().state().area < 0);
}

TEST_CASE("raiders near its walls call the garrison to arms, a save in the middle goes on alike, and peace sends it back") {
    CityLifeTown t = cityLifeTravel();
    CITYLIFE_NEED(t.map != nullptr && t.map->city() != nullptr && t.hero != kNoEntity);
    const std::vector<CrowdPlace>& places = t.map->city()->garrison;
    const auto gate = std::find_if(places.begin(), places.end(), [](const CrowdPlace& p) { return p.action == "post"; });
    CITYLIFE_NEED(gate != places.end());
    CellPos at = gate->cell;
    for (int r = 6; r < 22; ++r) {  // the street before the gate
        const float a = (gate->yaw - 90.0f) / 57.29578f;
        const CellPos c{static_cast<int>(gate->x + std::cos(a) * static_cast<float>(r)), static_cast<int>(gate->y + std::sin(a) * static_cast<float>(r)), 0};
        if (t.map->map().walkable(c) && t.map->regions().canReach(t.map->city()->arrival, c)) {
            at = c;
        }
    }
    GodModeCommand war;  // the journey here was made in peace
    war.action = GodModeAction::PeaceOff;
    t.colony->submit(war);
    t.colony->step();
    std::vector<Entity> raiders;
    for (int i = 0; i < 3; ++i) {
        const Entity e = t.map->things().spawn("Human", CellPos{at.x + i, at.y, 0});
        CITYLIFE_NEED(e != kNoEntity);
        t.map->things().registry().emplace_or_replace<Faction>(e, Faction{t.map->raids().factionId("Pirate")});
        Fighter f;
        f.mode = FightMode::Fight;
        f.anchor = at;
        t.map->things().registry().emplace_or_replace<Fighter>(e, f);
        raiders.push_back(e);
    }
    CITYLIFE_NEED(!raiders.empty());
    t.colony->stepMany(45);
    CHECK(t.map->cityLife().state().up.size() >= 5);
    CHECK(t.map->cityLife().state().alarmUntil > 0);
    int armed = 0;
    for (const CityGuardUp& u : t.map->cityLife().state().up) {
        armed += t.map->things().registry().get<Fighter>(u.pawn).mode == FightMode::Fight ? 1 : 0;
        CHECK_FALSE(t.map->fighters().foes(u.pawn, t.hero));  // on the player's side meanwhile
    }
    CHECK(armed >= 5);
    const SaveLoadResult loaded = loadSim(saveSim(*t.colony), cityLifeDefs());
    INFO(loaded.error);
    CITYLIFE_NEED(loaded.sim != nullptr);
    CHECK(loaded.sim->otherMap(t.tile)->stateHash() == t.map->stateHash());
    for (int i = 0; i < 300; ++i) {
        t.colony->step();
        loaded.sim->step();
    }
    CHECK(loaded.sim->stateHash() == t.colony->stateHash());
    for (const Entity e : raiders) {
        if (t.map->things().registry().valid(e)) {
            t.map->things().destroy(e);
        }
    }
    t.colony->stepMany(t.map->cityLife().rules().quietSeconds + 60);
    CHECK(t.map->cityLife().state().up.empty());
    for (const Entity m : t.map->cityLife().state().guards) {
        if (m != kNoEntity) {
            CHECK(t.map->things().registry().all_of<Visitor>(m));
        }
    }
}

TEST_CASE("the stalls of the other races are kept by people of that race, and a dead keeper's place is taken") {
    CityLifeTown t = cityLifeTravel();
    CITYLIFE_NEED(t.map != nullptr && t.map->city() != nullptr && t.hero != kNoEntity);
    entt::registry& reg = t.map->things().registry();
    const std::vector<CrowdPlace>& stalls = t.map->city()->stalls;
    const std::vector<CrowdPlace>& posts = t.map->city()->posts;
    CITYLIFE_NEED(!stalls.empty());
    const size_t enough = std::min(stalls.size(), static_cast<size_t>(t.map->cityLife().rules().keepers));
    CityLifeClock clock(*t.map, const_cast<Map&>(t.map->map()));
    const auto keepers = [&](bool seen) {
        std::vector<Entity> out;
        for (const CityPerson& p : clock.life.state().people) {
            if (p.work < static_cast<int>(posts.size())) {
                continue;  // at a desk or a counter of the rooms: anybody
            }
            const CrowdPlace& at = stalls[static_cast<size_t>(p.work) - posts.size()];
            CHECK(reg.get<PawnLooks>(p.pawn).lineage == at.race);
            out.push_back(p.pawn);
            if (seen) {
                CHECK(clock.life.kept(p.pawn));
                CHECK(reg.get<Fighter>(p.pawn).goal == at.cell);
                cityLifePut(*t.map, p.pawn, at.cell);
                CityPose pose;
                CHECK(clock.life.pose(p.pawn, pose));
                CHECK(pose.x == at.x);  // behind the counter, not on the middle of a cell
                CHECK(pose.y == at.y);
            }
        }
        return out;
    };
    clock.at(12);
    std::vector<Entity> who = keepers(true);
    CHECK(who.size() == enough);
    std::set<std::string> races;
    for (const Entity e : who) {
        races.insert(reg.get<PawnLooks>(e).lineage);
    }
    MESSAGE(stalls.size() << " places at other races' stalls, " << who.size() << " keepers of " << races.size() << " races");

    // One of them is gone for good: by the next morning somebody of the same race stands there, or at another such stall.
    t.map->things().despawn(who.front());
    const auto& visits = t.map->trade().state().visits;
    for (const Visit& v : visits) {
        if (v.id == clock.life.state().visit) {
            const_cast<std::vector<Entity>&>(v.members).erase(std::find(v.members.begin(), v.members.end(), who.front()));
        }
    }
    clock.at(13);
    CHECK(keepers(false).size() == enough - 1);
    for (int i = 0; i < 40; ++i) {
        clock.at(6);
    }
    CHECK(keepers(false).size() == enough);
}
