// A town that is lived in (docs/design/town-ai.md "A town you can watch"): its people at their chores, an enemy's town that
// goes about its day until it sees the colony, repairs from the stores, and the town as numbers while nobody is there.
#include "ColonySim/Colonist.h"
#include "ColonySim/Construction.h"
#include "ColonySim/Defs.h"
#include "ColonySim/Fighters.h"
#include "ColonySim/Health.h"
#include "ColonySim/Jobs.h"
#include "ColonySim/Raids.h"
#include "ColonySim/Save.h"
#include "ColonySim/Sim.h"
#include "ColonySim/Social.h"
#include "ColonySim/Things.h"
#include "ColonySim/TownGen.h"
#include "ColonySim/TownLife.h"
#include "ColonySim/Towns.h"
#include "ColonySim/Snapshot.h"
#include "ColonySim/Trade.h"
#include "ColonySim/WorkMotions.h"

#include <doctest.h>

#include <algorithm>
#include <cmath>
#include <memory>
#include <set>
#include <string>
#include <type_traits>
#include <vector>

using namespace colony;

#define TOWNLIFE_REQUIRE(cond)          \
    do {                                \
        const bool lifeOk_ = (cond);    \
        CHECK(lifeOk_);                 \
        if (!lifeOk_) {                 \
            return;                     \
        }                               \
    } while (false)

namespace {

std::shared_ptr<const DefDatabase> lifeDefs() {
    static std::shared_ptr<const DefDatabase> defs = [] {
        auto db = std::make_shared<DefDatabase>();
        std::vector<std::string> errors;
        DefDatabase::loadDirectory(COLONY_DATA_DIR, *db, errors);
        return std::shared_ptr<const DefDatabase>(db);
    }();
    return defs;
}

Entity lifeEntity(uint64_t bits) { return static_cast<Entity>(static_cast<std::underlying_type_t<Entity>>(bits)); }

// A small town of `style` (its second size) with a border of open ground.
std::unique_ptr<Sim> lifeTown(const std::string& style, const std::string& faction, uint32_t& id, bool visit = false, int tier = 1) {
    const TownPlan plan = planTown(*lifeDefs(), style, tier, 5);
    SimSettings s;
    s.seed = 11;
    s.mapSize = plan.size + 120;
    s.flatMap = true;
    s.wildAnimals = 0;
    s.startSecond = 9 * kSecondsPerHour;
    s.world.visit = visit;
    auto sim = std::make_unique<Sim>(s, lifeDefs());
    std::string error;
    const bool ok = plan.size > 0 && sim->stampTown(plan.layout, faction, CellPos{60, 60, 0}, 5, id, error);
    CHECK(ok);
    CHECK(error == "");
    return ok ? std::move(sim) : nullptr;
}

Entity lifeColonist(Sim& sim, CellPos at) {
    const Entity e = sim.things().spawn("Human", at);
    if (e != kNoEntity) {
        sim.things().registry().emplace_or_replace<Colonist>(e);
        sim.things().registry().emplace_or_replace<Faction>(e, Faction{kPlayerFaction});
    }
    return e;
}

int lifeFighters(const Sim& sim, const Town& t) {
    return static_cast<int>(std::count_if(t.residents.begin(), t.residents.end(), [&](const TownResident& r) {
        return r.alive && r.pawn != 0 && sim.things().registry().all_of<Fighter>(lifeEntity(r.pawn));
    }));
}

// A wall of one of the town's houses.
Entity lifeWall(const Sim& sim, const Town& t) {
    Entity found = kNoEntity;
    for (const auto [e, thing, owned, print] : sim.things().registry().view<const Thing, const TownOwned, const Footprint>().each()) {
        if (owned.town != t.id || !sim.defs().get(thing.def).flag("building.holdsRoof")) continue;
        for (const TownSite& s : t.sites) {
            const CellRect r{t.mapX + s.x, t.mapY + s.y, s.w, s.h, 0};
            if (s.kind == TownSiteKind::Housing && r.contains(print.origin) && (found == kNoEntity || e < found)) found = e;
        }
    }
    return found;
}

// A day in a town: who was seen at what, and whether two who do something together are where they should be.
void lifeTwoBegin(const std::string& style) {
    INFO(style);
    uint32_t id = 0;
    auto sim = lifeTown(style, style, id);
    TOWNLIFE_REQUIRE(sim != nullptr);
    const Town& t = *sim->towns()->town(id);
    const entt::registry& reg = sim->things().registry();
    std::set<std::string> acts, twos, carried;
    Snapshot shot;
    int apartWrong = 0, tooSoon = 0;
    const MotionBook book = MotionBook::read(*lifeDefs());
    for (int i = 0; i < 8 * kSecondsPerHour; ++i) {
        sim->step();
        if (i < 600 || i % 40 != 0) continue;
        sim->writeSnapshot(shot);
        for (const ThingView& v : shot.things) {
            if (v.motion < 0 || !reg.all_of<TownWorker>(v.id)) continue;
            const MotionView& m = shot.motions[static_cast<size_t>(v.motion)];
            const WorkMotion* w = book.find(m.def);
            if (w == nullptr) continue;
            if (w->upper) carried.insert(w->name);
            else if (w->partner >= 0) twos.insert(w->name);
            else acts.insert(w->name);
            if (w->partner < 0 || !m.placed || w->name.rfind("PairTown", 0) != 0) continue;
            const auto other = std::find_if(shot.things.begin(), shot.things.end(), [&](const ThingView& o) { return o.id == m.with; });
            if (other == shot.things.end() || other->motion < 0) {
                ++tooSoon;
                continue;
            }
            const MotionView& n = shot.motions[static_cast<size_t>(other->motion)];
            const float d = std::hypot(m.x - n.x, m.y - n.y);
            apartWrong += n.def == m.def && std::fabs(n.sync - m.sync) < 1.0e-4f && d > 0.2f && d < 3.0f ? 0 : 1;
            apartWrong += std::hypot(m.x - v.x, m.y - v.y) < 0.8f ? 0 : 1;  // a step at most from where the town has them
        }
    }
    std::string seen;
    for (const auto* set : {&acts, &twos, &carried}) {
        for (const std::string& n : *set) seen += n + " ";
        seen += "| ";
    }
    MESSAGE(style, ": ", seen);
    CHECK(acts.size() > 15);
    CHECK(twos.size() >= 2);
    CHECK(carried.size() >= 2);
    CHECK(apartWrong == 0);
    CHECK(tooSoon == 0);
    // A shot by the edge of town.
    sim->towns()->startle(id, sim->time().seconds + 900);
    for (int i = 0; i < 60; ++i) sim->step();
    int calm = 0, hiding = 0;
    for (const TownResident& r : t.residents) {
        const Entity e = lifeEntity(r.pawn);
        if (!r.alive || r.pawn == 0 || !reg.valid(e)) continue;
        const Job& job = reg.get<Worker>(e).job;
        if (job.type != JobType::TownChore) continue;
        const TownChore& c = sim->townLife().rules().chores[static_cast<size_t>(job.count)];
        ((c.when & kChoreStartled) != 0 ? hiding : calm) += 1;
    }
    CHECK(calm == 0);
    CHECK(hiding > 3);
}

}  // namespace

TEST_CASE("town life: the rules are read, and every people's day has its hour") {
    const TownLifeRules rules = TownLifeRules::read(*lifeDefs());
    CHECK(rules.present);
    CHECK(rules.chores.size() > 60);
    std::set<std::string> ids;
    std::set<int> follows;  // these only ever come after another
    for (const TownChore& c : rules.chores) follows.insert(c.then);
    for (const TownChore& c : rules.chores) {
        INFO(c.id);
        CHECK(ids.insert(c.id).second);
        CHECK((c.weight > 0.0f || follows.count(static_cast<int>(&c - rules.chores.data())) == 1));
        if (c.place == ChorePlace::Thing) CHECK(!c.things.empty());
        if (c.place == ChorePlace::Beside) CHECK(c.needs >= 0);
    }
    CHECK(rules.builders != 0);
    const TownRules town = TownRules::read(*lifeDefs());
    CHECK(town.hoursLater.at("ThirdShift") == rules.hoursLater.at("ThirdShift"));
    CHECK(town.roleWork.count("Guard") == 1);
}

TEST_CASE("town life: everything the filmed chores name is there, and two who do something together have somebody to do it with") {
    const TownLifeRules rules = TownLifeRules::read(*lifeDefs());
    const MotionBook book = MotionBook::read(*lifeDefs());
    int pairs = 0, loads = 0, chained = 0;
    for (const TownChore& c : rules.chores) {
        INFO(c.id);
        if (c.place == ChorePlace::With) {
            ++pairs;
            CHECK(!c.with.empty());
            const WorkMotion* two = book.pairAct(c.act);
            CHECK(two != nullptr);
            CHECK((two == nullptr || two->partner >= 0));
        }
        if (!c.load.empty()) {
            ++loads;
            const WorkMotion* over = book.during(c.load.c_str());
            CHECK(over != nullptr);
            CHECK((over == nullptr || over->upper));
        }
        if (c.then >= 0) {
            ++chained;
            const uint32_t next = rules.chores[static_cast<size_t>(c.then)].roles;  // 0: anybody
            CHECK((next == 0 || (c.roles != 0 && (next & c.roles) == c.roles)));  // the same one goes on with it
        }
    }
    CHECK(pairs >= 11);
    CHECK(loads >= 8);
    CHECK(chained >= 8);
    CHECK(std::any_of(rules.chores.begin(), rules.chores.end(), [](const TownChore& c) { return (c.when & kChoreStartled) != 0; }));
}

TEST_CASE("town life: what is served over has room for one on both its long sides") {
    int seen = 0, blocked = 0;
    for (const char* style : {"ClanGentle", "Ropewalk"}) {
        uint32_t id = 0;
        auto sim = lifeTown(style, style, id);
        TOWNLIFE_REQUIRE(sim != nullptr);
        for (const auto [e, thing, owned, print] : sim->things().registry().view<const Thing, const TownOwned, const Footprint>().each()) {
            if (owned.town != id || !sim->defs().get(thing.def).flag("building.counter")) continue;
            ++seen;
            const CellRect r = print.rect();
            const bool along = r.sizeX >= r.sizeY;
            for (int side = 0; side < 2; ++side) {
                bool free = true;
                for (int i = 0; i < (along ? r.sizeX : r.sizeY); ++i) {
                    const CellPos c = along ? CellPos{r.minX + i, side == 0 ? r.minY - 1 : r.minY + r.sizeY, r.level} : CellPos{side == 0 ? r.minX - 1 : r.minX + r.sizeX, r.minY + i, r.level};
                    free = free && sim->map().buildingAt(c) == kNoEntity;
                }
                blocked += free ? 0 : 1;
            }
        }
    }
    CHECK(seen >= 2);
    CHECK(blocked == 0);
}

TEST_CASE("town life: two begin together, face to face, and a shot ends every chore among the clans") { lifeTwoBegin("ClanGentle"); }
TEST_CASE("town life: two begin together, face to face, and a shot ends every chore in an industrial town") { lifeTwoBegin("Ropewalk"); }

TEST_CASE("town life: people are seen at many trades, talk to each other and leave their posts by day only for that") {
    uint32_t id = 0;
    auto sim = lifeTown("ClanGentle", "ClanGentle", id);
    TOWNLIFE_REQUIRE(sim != nullptr);
    const Town& t = *sim->towns()->town(id);
    const Entity guest = lifeColonist(*sim, CellPos{t.mapX - 10, t.mapY - 10, 0});
    TOWNLIFE_REQUIRE(guest != kNoEntity);
    const entt::registry& reg = sim->things().registry();
    std::set<int> seen;
    int talking = 0, samples = 0, busy = 0;
    for (int i = 0; i < 6 * kSecondsPerHour; ++i) {
        sim->step();
        if (i < 600 || i % 60 != 0) continue;
        for (const TownResident& r : t.residents) {
            const Entity e = lifeEntity(r.pawn);
            if (!r.alive || r.pawn == 0 || !reg.valid(e)) continue;
            const Job& job = reg.get<Worker>(e).job;
            ++samples;
            busy += job.type != JobType::None && job.type != JobType::Wait ? 1 : 0;
            if (job.type == JobType::TownChore && job.step == 1) seen.insert(job.count);
            talking += reg.all_of<Talking>(e) ? 1 : 0;
        }
    }
    CHECK(seen.size() >= 12);
    CHECK(talking > 0);
    MESSAGE("chores seen " << seen.size() << ", talking " << talking << " of " << samples << ", busy " << busy);
    CHECK(busy * 10 >= samples * 7);  // hardly anybody just stands about
}

TEST_CASE("town life: an enemy's town goes about its day until it sees the colony") {
    uint32_t id = 0;
    auto sim = lifeTown("ClanSavage", "ClanSavage", id, true);
    TOWNLIFE_REQUIRE(sim != nullptr);
    const Town& t = *sim->towns()->town(id);
    TOWNLIFE_REQUIRE(sim->trade().hostile("ClanSavage"));
    const Entity far = lifeColonist(*sim, CellPos{3, 3, 0});
    TOWNLIFE_REQUIRE(far != kNoEntity);
    for (int i = 0; i < 600; ++i) sim->step();
    CHECK(t.hostile);
    CHECK(t.alarm == TownAlarm::Calm);
    CHECK(lifeFighters(*sim, t) == 0);
    CHECK(sim->assault().phase == AssaultPhase::None);
    const entt::registry& reg = sim->things().registry();
    for (const TownResident& r : t.residents) {
        if (r.pawn != 0) CHECK(!reg.all_of<Visitor>(lifeEntity(r.pawn)));  // nobody's guests
    }
    // Somebody of the colony in sight of the first houses.
    TOWNLIFE_REQUIRE(lifeColonist(*sim, CellPos{t.mapX - 20, t.mapY + t.mapH / 2, 0}) != kNoEntity);
    for (int i = 0; i < 12; ++i) sim->step();
    CHECK(t.alarm == TownAlarm::Alarm);
    CHECK(lifeFighters(*sim, t) == t.alive());
    for (int i = 0; i < 120; ++i) sim->step();
    CHECK(sim->assault().phase == AssaultPhase::UnderAttack);
}

TEST_CASE("town life: a broken wall is put back from the stores, and not without the goods") {
    for (const bool poor : {false, true}) {
        INFO(poor);
        uint32_t id = 0;
        auto sim = lifeTown("ClanGentle", "ClanGentle", id);
        TOWNLIFE_REQUIRE(sim != nullptr);
        Town& t = *sim->towns()->town(id);
        const Entity wall = lifeWall(*sim, t);
        TOWNLIFE_REQUIRE(wall != kNoEntity);
        const std::string what = sim->defs().get(sim->things().registry().get<Thing>(wall).def).defName();
        const CellPos at = sim->things().registry().get<Footprint>(wall).origin;
        if (poor) {
            // Nothing to build with, and nothing to buy it with.
            std::vector<Entity> goods;
            for (const auto [e, stack, pos] : sim->things().registry().view<const StackCount, const Position>().each()) {
                (void)stack;
                (void)pos;
                goods.push_back(e);
            }
            for (const Entity e : goods) {
                sim->jobs().forget(e);
                sim->things().destroy(e);
            }
            t.stock.clear();
        }
        sim->things().destroy(wall);
        TOWNLIFE_REQUIRE(t.lost.size() == 1);
        CHECK(t.lost.front().thing == what);
        for (int i = 0; i < 5 * kSecondsPerHour && !t.lost.empty() && !(poor && i > 2 * kSecondsPerHour); ++i) sim->step();
        if (poor) {
            CHECK(t.lost.size() == 1);
            CHECK(!t.needs.empty());
            CHECK(sim->towns()->wants(id).size() >= t.needs.size());
            continue;
        }
        CHECK(t.lost.empty());
        const Entity again = sim->map().buildingAt(at);
        TOWNLIFE_REQUIRE(again != kNoEntity);
        CHECK(again != wall);
        CHECK(sim->defs().get(sim->things().registry().get<Thing>(again).def).defName() == what);
        CHECK(sim->things().registry().all_of<TownOwned>(again));
        CHECK(sim->towns()->ownerOf(static_cast<uint64_t>(static_cast<std::underlying_type_t<Entity>>(again))) == id);
    }
}

TEST_CASE("town life: a town the colony's people are visiting stays awake") {
    uint32_t id = 0;
    auto sim = lifeTown("ClanGentle", "ClanGentle", id, true);
    TOWNLIFE_REQUIRE(sim != nullptr);
    // Most colonists carry no side at all; without one they are the colony's (FighterSystem::factionOf).
    entt::registry& reg = sim->things().registry();
    const Entity guest = sim->things().spawn("Human", CellPos{3, 3, 0}, 1);
    TOWNLIFE_REQUIRE(guest != kNoEntity);
    (void)reg.get_or_emplace<Colonist>(guest);
    reg.remove<Faction>(guest);
    for (int i = 0; i < 2 * kSecondsPerHour && !sim->townsAsleep(); ++i) sim->step();
    CHECK(!sim->townsAsleep());
}

TEST_CASE("town life: with nobody there a town goes on as numbers, and is as it should be on the return") {
    uint32_t id = 0;
    auto sim = lifeTown("ClanGentle", "ClanGentle", id, true);
    TOWNLIFE_REQUIRE(sim != nullptr);
    Town& t = *sim->towns()->town(id);
    sim->things().destroy(lifeWall(*sim, t));
    for (const TownSite& s : t.sites) {  // and a dent in every wall of one house
        if (s.kind != TownSiteKind::Housing) continue;
        const CellRect r{t.mapX + s.x, t.mapY + s.y, s.w, s.h, 0};
        for (auto [e, hp, print, owned] : sim->things().registry().view<HitPoints, const Footprint, const TownOwned>().each()) {
            (void)e;
            (void)owned;
            if (r.contains(print.origin)) hp.current = std::max(1, hp.max / 2);
        }
        break;
    }
    for (int i = 0; i < 2 * kSecondsPerHour && !sim->townsAsleep(); ++i) sim->step();
    TOWNLIFE_REQUIRE(sim->townsAsleep());
    // A save of it sleeps on.
    SaveLoadResult loaded = loadSim(saveSim(*sim), lifeDefs());
    TOWNLIFE_REQUIRE(loaded.sim != nullptr);
    CHECK(loaded.sim->townsAsleep());
    const int64_t before = sim->time().seconds;
    for (int i = 0; i < 4 * kSecondsPerDay; ++i) {
        sim->stepAsleep(true);
        loaded.sim->stepAsleep(true);
    }
    CHECK(sim->time().seconds == before + 4 * kSecondsPerDay);
    sim->wakeTowns();
    loaded.sim->wakeTowns();
    CHECK(!sim->townsAsleep());
    CHECK(loaded.sim->stateHash() == sim->stateHash());
    CHECK(t.lost.empty());
    CHECK(t.hour == sim->time().seconds / kSecondsPerHour);
    CHECK(t.alive() > 10);
    int hurt = 0;
    const entt::registry& reg = sim->things().registry();
    for (const auto [e, hp, owned] : reg.view<const HitPoints, const TownOwned>().each()) {
        (void)e;
        (void)owned;
        hurt += hp.current < hp.max ? 1 : 0;
    }
    CHECK(hurt == 0);
    const CellRect area{t.mapX, t.mapY, t.mapW, t.mapH, 0};
    for (const TownResident& r : t.residents) {
        if (r.alive && r.pawn != 0) CHECK(area.contains(cellOf(reg.get<Position>(lifeEntity(r.pawn)))));
    }
    // And it is acted out again, both the same.
    for (int i = 0; i < 1800; ++i) {
        sim->step();
        loaded.sim->step();
    }
    CHECK(loaded.sim->stateHash() == sim->stateHash());
}

TEST_CASE("town life: a town of sixty is cheap enough to stand in") {
    uint32_t id = 0;
    auto sim = lifeTown("ClanGentle", "ClanGentle", id, false, townTiers(*lifeDefs(), "ClanGentle") - 1);
    TOWNLIFE_REQUIRE(sim != nullptr);
    const Town& t = *sim->towns()->town(id);
    CHECK(t.alive() >= 50);
    TOWNLIFE_REQUIRE(lifeColonist(*sim, CellPos{t.mapX - 5, t.mapY - 5, 0}) != kNoEntity);
    for (int i = 0; i < 900; ++i) sim->step();
    CHECK(sim->townLife().rules().present);
}
