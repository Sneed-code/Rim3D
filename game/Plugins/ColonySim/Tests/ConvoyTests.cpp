#include "ColonySim/Colonist.h"
#include "ColonySim/Convoys.h"
#include "ColonySim/Commands.h"
#include "ColonySim/Defs.h"
#include "ColonySim/DevEvents.h"
#include "ColonySim/Economy.h"
#include "ColonySim/Fighters.h"
#include "ColonySim/Health.h"
#include "ColonySim/Raids.h"
#include "ColonySim/Railway.h"
#include "ColonySim/Riding.h"
#include "ColonySim/Save.h"
#include "ColonySim/Sim.h"
#include "ColonySim/Snapshot.h"
#include "ColonySim/Things.h"
#include "ColonySim/Trade.h"
#include "ColonySim/Trains.h"
#include "ColonySim/World.h"

#include <doctest.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <memory>
#include <string>
#include <vector>

using namespace colony;

// Goods on the road (docs/design/convoys.md).

#define CONVOY_NEED(...)                                      \
    do {                                                      \
        const bool convoyOk = static_cast<bool>(__VA_ARGS__); \
        INFO(#__VA_ARGS__);                                   \
        CHECK(convoyOk);                                      \
        if (!convoyOk) {                                      \
            return;                                           \
        }                                                     \
    } while (0)

namespace {

std::shared_ptr<const DefDatabase> convoyDefs() {
    static const std::shared_ptr<const DefDatabase> defs = [] {
        auto db = std::make_shared<DefDatabase>();
        std::vector<std::string> errors;
        DefDatabase::loadDirectory(COLONY_DATA_DIR, *db, errors);
        return std::shared_ptr<const DefDatabase>(db);
    }();
    return defs;
}

const World& convoyWorld() {
    static const World world = World::generate(*convoyDefs(), 42);
    return world;
}

// A colony on a tile some load passes through, on open ground, and that load.
struct ConvoyScene {
    std::unique_ptr<Sim> sim;
    uint32_t freight = 0;
    int tile = -1;
    std::vector<Entity> people;  // the colony's
};

// `tech`: of the faction that sends it, empty for any. `call`: the colony lives beside the road, not on it.
ConvoyScene convoyScene(const std::string& tech, bool call = false, bool hostile = false) {
    ConvoyScene out;
    const World& w = convoyWorld();
    const Economy plan(w, *convoyDefs(), 42, 0);
    int64_t best = -1;
    for (const EconomyFreight& f : plan.state().freight) {
        if (f.train) {
            continue;
        }
        const int home = w.tile(plan.state().towns[static_cast<size_t>(f.from)].tile).settlement;
        const Def* faction = home != kNoSettlement ? convoyDefs()->find("Factions", w.settlements()[static_cast<size_t>(home)].faction) : nullptr;
        if (faction == nullptr || (!tech.empty() && faction->text("techLevel") != tech)) {
            continue;
        }
        if ((faction->flag("hostile") || faction->number("startingGoodwill.0", 0.0) < 0.0) != hostile) {
            continue;  // enemies stop for nobody and keep away from a colony
        }
        const std::vector<int>& way = plan.route(f.from, f.to, false);
        for (size_t i = 1; i + 1 < way.size(); ++i) {
            int tile = way[i];
            if (call) {
                tile = -1;
                for (int d = 0; d < 8 && tile < 0; ++d) {
                    const int n = w.neighbour(way[i], d);
                    tile = n >= 0 && std::find(way.begin(), way.end(), n) == way.end() ? n : -1;
                }
            }
            if (tile < 0 || !w.canStartAt(tile) || w.tile(tile).hilliness != Hilliness::Flat ||
                w.siteFor(tile).river != RiverSize::None || w.siteFor(tile).waterEdges != std::array<bool, 8>{}) {
                continue;
            }
            const int64_t many = static_cast<int64_t>(f.goods.size());
            if (many > best) {
                best = many;
                out.freight = f.id;
                out.tile = tile;
            }
        }
    }
    if (out.tile < 0) {
        return out;
    }
    SimSettings s;
    s.seed = 42;
    s.mapSize = 256;  // the smallest that gets the world's roads
    s.scenario = "Crashlanded";
    s.world.enabled = true;
    s.world.startTile = out.tile;
    s.checkpointEvery = 0;
    out.sim = std::make_unique<Sim>(s, convoyDefs());
    out.sim->step();
    for (const auto [e, colonist, pos] : out.sim->things().registry().view<const Colonist, const Position>().each()) {
        (void)colonist;
        (void)pos;
        out.people.push_back(e);
    }
    std::sort(out.people.begin(), out.people.end());
    return out;
}

// Puts one of the colony's beside whoever leads it.
void convoyStandBy(Sim& sim, uint32_t visit, Entity pawn, float off = 6.0f) {
    const Convoy* c = sim.convoys().find(visit);
    float x = 0.0f;
    float y = 0.0f;
    if (c == nullptr || !sim.convoys().leaderAt(*c, x, y)) {
        return;
    }
    for (int r = static_cast<int>(off); r < 30; ++r) {
        for (int k = 0; k < 16; ++k) {
            const float a = static_cast<float>(k) * 0.3927f;
            const CellPos cell{static_cast<int>(x + std::cos(a) * static_cast<float>(r)), static_cast<int>(y + std::sin(a) * static_cast<float>(r)), 0};
            if (sim.map().inBounds(cell) && sim.map().walkable(cell)) {
                sim.things().registry().get<Position>(pawn) = Position{static_cast<float>(cell.x) + 0.5f, static_cast<float>(cell.y) + 0.5f, 0};
                Mover& m = sim.things().registry().get<Mover>(pawn);
                m.path.clear();
                m.next = 0;
                return;
            }
        }
    }
}

uint32_t convoyBring(ConvoyScene& scene) {
    std::string error;
    const bool ok = scene.sim->convoys().bring(scene.freight, error);
    CHECK_MESSAGE(ok, error);
    return ok ? scene.sim->convoys().state().convoys.back().visit : 0;
}

int convoyKinds(const Sim& sim, const char* thing) {
    int n = 0;
    const DefId def = convoyDefs()->idOf("Things", thing);
    for (const auto [e, t, stack] : sim.things().registry().view<const Thing, const StackCount>().each()) {
        (void)e;
        n += t.def == def ? stack.count : 0;
    }
    return n;
}

void convoyKillCrew(Sim& sim, uint32_t visit) {
    const std::vector<Entity> members = sim.trade().find(visit)->members;
    for (const Entity e : members) {
        sim.health().kill(e, DeathCause::BloodLoss);
    }
}

}  // namespace

TEST_CASE("Convoys: every load has a way over the world, and moves along it from day to day") {
    const Economy e(convoyWorld(), *convoyDefs(), 42, 0);
    int roads = 0;
    int rails = 0;
    int ships = 0;
    for (const EconomyFreight& f : e.state().freight) {
        const std::vector<int>& way = e.route(f.from, f.to, f.train);
        if (way.empty() && !f.train) {
            ships += 1;  // no way by land: it is on the water, and never on a map
            CHECK(e.placeOf(f, f.left * kSecondsPerDay) == -1);
            continue;
        }
        CONVOY_NEED(way.size() >= 2);
        CHECK(way.front() == e.state().towns[static_cast<size_t>(f.from)].tile);
        CHECK(way.back() == e.state().towns[static_cast<size_t>(f.to)].tile);
        for (size_t i = 1; i < way.size(); ++i) {
            CHECK(convoyWorld().directionTo(way[i - 1], way[i]) >= 0);
            CHECK((f.train || convoyWorld().canVisit(way[i])));
        }
        int last = -1;
        for (int64_t t = f.left * kSecondsPerDay; t <= f.arrives * kSecondsPerDay; t += kSecondsPerHour) {
            const int at = e.placeOf(f, t);
            CHECK(at >= last);
            last = at;
        }
        CHECK(last == static_cast<int>(way.size()) - 1);
        (f.train ? rails : roads) += 1;
    }
    CHECK(roads > 5);
    CHECK(rails > 0);
    CHECK(ships < roads);
}

TEST_CASE("Convoys: a load on its way over the map is people, animals and the goods themselves, and goes on as numbers") {
    ConvoyScene scene = convoyScene("");
    CONVOY_NEED(scene.sim != nullptr && scene.people.size() >= 2);
    Sim& sim = *scene.sim;
    const EconomyFreight before = *sim.economy()->freight(scene.freight);
    const uint32_t id = convoyBring(scene);
    CONVOY_NEED(id != 0);
    CHECK(sim.economy()->freight(scene.freight)->held == scene.tile);
    const Convoy* c = sim.convoys().find(id);
    const Visit* visit = sim.trade().find(id);
    CONVOY_NEED(c != nullptr && visit != nullptr);
    float worth = 0.0f;
    float sent = 0.0f;
    for (const TradeLine& l : visit->stock) {
        worth += static_cast<float>(convoyDefs()->find("Things", l.thing)->number("stats.marketValue")) * static_cast<float>(l.count);
    }
    for (const auto& g : before.goods) {
        sent += g.second;
    }
    CHECK(worth > 0.6f * sent);
    CHECK(worth < 1.6f * sent + 200.0f);
    CHECK(std::abs(worth - c->worth) < 1.0f);
    size_t most = 0;
    int steps = 0;
    float gap = 0.0f;
    for (; steps < 40000 && sim.convoys().find(id) != nullptr; ++steps) {
        sim.step();
        c = sim.convoys().find(id);
        if (c == nullptr || steps % 20 != 0) {
            continue;
        }
        size_t here = 0;
        for (size_t i = 0; i < c->carriers.size(); ++i) {
            float x = 0.0f;
            float y = 0.0f;
            if (!sim.convoys().carrierAt(*c, i, x, y)) {
                continue;
            }
            ++here;
            CHECK(x > -8.0f);  // a wagon's own middle rolls over the edge behind its team
            CHECK(y > -8.0f);
            CHECK(x < static_cast<float>(sim.map().width()) + 8.0f);
            CHECK(y < static_cast<float>(sim.map().height()) + 8.0f);
            const Entity beast = c->carriers[i].beast;
            if (sim.things().spawned(beast)) {
                CHECK(sim.map().walkable(cellOf(sim.things().registry().get<Position>(beast))));
            }
        }
        most = std::max(most, here);
        // Those who walk along stay with it.
        float x = 0.0f;
        float y = 0.0f;
        if (c->out <= 0.0f && steps > 1500 && c->way != ConvoyWay::Truck && c->phase == ConvoyPhase::Rolling && sim.convoys().leaderAt(*c, x, y)) {
            for (const Entity m : sim.trade().find(id)->members) {
                if (sim.things().spawned(m)) {
                    const Position& p = sim.things().registry().get<Position>(m);
                    gap = std::max(gap, std::sqrt((p.x - x) * (p.x - x) + (p.y - y) * (p.y - y)));
                }
            }
        }
        for (Entity e : c->gang) {
            CHECK(sim.things().spawned(e));
        }
    }
    MESSAGE("steps " << steps << " carriers " << most << " furthest walker " << gap);
    CHECK(steps < 40000);
    CHECK(most >= 1);
    CHECK(gap < 60.0f);
    CHECK(sim.trade().find(id) == nullptr);
    // The rest of the way it is numbers again, further on than before.
    const EconomyFreight* after = sim.economy()->freight(scene.freight);
    if (after != nullptr) {
        CHECK(after->held == -1);
        CHECK(after->met == scene.tile);
        CHECK(after->at > 0);
    }
    for (const Entity e : sim.things().registry().view<const Led>()) {
        FAIL_CHECK("an animal was left behind on its lead " << static_cast<uint32_t>(e));
    }
}

TEST_CASE("Convoys: an enemy's goods go over the map without a stop") {
    ConvoyScene scene = convoyScene("", false, true);
    CONVOY_NEED(scene.sim != nullptr);
    Sim& sim = *scene.sim;
    const uint32_t id = convoyBring(scene);
    CONVOY_NEED(id != 0);
    int steps = 0;
    for (; steps < 40000 && sim.convoys().find(id) != nullptr; ++steps) {
        sim.step();
    }
    CHECK(steps < 40000);
}

TEST_CASE("Convoys: waved down it stands, trades at the towns' prices, and goes on") {
    ConvoyScene scene = convoyScene("");
    CONVOY_NEED(scene.sim != nullptr && scene.people.size() >= 2);
    Sim& sim = *scene.sim;
    const uint32_t id = convoyBring(scene);
    CONVOY_NEED(id != 0);
    sim.stepMany(400);
    CONVOY_NEED(sim.convoys().find(id) != nullptr);
    const Entity pawn = scene.people[0];
    ConvoyCommand hail;
    hail.action = "hail";
    hail.visit = id;
    hail.pawn = pawn;
    // From far off nobody hears them.
    sim.things().registry().get<Position>(pawn) = Position{1.5f, 1.5f, 0};
    std::string error;
    float x = 0.0f;
    float y = 0.0f;
    sim.convoys().leaderAt(*sim.convoys().find(id), x, y);
    if (x * x + y * y > 60.0f * 60.0f) {
        CHECK_FALSE(sim.convoys().hail(id, pawn, error));
        CHECK_FALSE(error.empty());
    }
    convoyStandBy(sim, id, pawn);
    sim.submit(hail);
    sim.step();
    CONVOY_NEED(sim.convoys().find(id)->phase == ConvoyPhase::Halted);
    const Visit* visit = sim.trade().find(id);
    CHECK(sim.trade().townOf(*visit) == sim.convoys().find(id)->to);
    const TradeLine want{visit->stock.front().thing, 1};
    const int had = visit->stock.front().count;
    sim.things().spawn("Silver", cellOf(sim.things().registry().get<Position>(pawn)), 500);
    sim.things().spawn("Silver", CellPos{cellOf(sim.things().registry().get<Position>(pawn)).x + 1, cellOf(sim.things().registry().get<Position>(pawn)).y, 0}, 500);
    const float freight = sim.economy()->freight(scene.freight)->goods.front().second;
    const bool ok = sim.trade().trade(id, pawn, {want}, {}, error);
    CHECK_MESSAGE(ok, error);
    visit = sim.trade().find(id);
    CHECK((visit->stock.empty() || visit->stock.front().thing != want.thing || visit->stock.front().count == had - 1));
    CHECK(sim.economy()->freight(scene.freight)->goods.front().second == freight);  // the town's shelf took it: not twice
    // Waved on it goes.
    sim.submit(hail);
    sim.step();
    CHECK(sim.convoys().find(id)->phase == ConvoyPhase::Rolling);
    float x2 = 0.0f;
    float y2 = 0.0f;
    sim.convoys().leaderAt(*sim.convoys().find(id), x, y);
    sim.stepMany(400);
    CONVOY_NEED(sim.convoys().find(id) != nullptr);
    sim.convoys().leaderAt(*sim.convoys().find(id), x2, y2);
    CHECK(std::abs(x2 - x) + std::abs(y2 - y) > 8.0f);
}

TEST_CASE("Convoys: whoever guards it all the way is paid, whoever stays at home isn't") {
    for (const bool near : {true, false}) {
        ConvoyScene scene = convoyScene("");
        CONVOY_NEED(scene.sim != nullptr && scene.people.size() >= 2);
        Sim& sim = *scene.sim;
        const uint32_t id = convoyBring(scene);
        CONVOY_NEED(id != 0);
        sim.stepMany(100);
        const Entity pawn = scene.people[0];
        convoyStandBy(sim, id, pawn);
        const std::string faction = sim.convoys().find(id)->faction;
        const float liked = sim.trade().goodwill(faction);
        std::string error;
        CHECK(sim.convoys().guard(id, pawn, error));
        CHECK_FALSE(sim.convoys().guard(id, pawn, error));
        CHECK(sim.economy()->freight(scene.freight)->guarded);
        const int silver = convoyKinds(sim, "Silver");
        if (!near) {
            for (size_t i = 0; i < scene.people.size(); ++i) {
                sim.things().registry().get<Position>(scene.people[i]) = Position{4.5f + static_cast<float>(i), 4.5f, 0};
            }
        }
        bool fought = false;
        int paid = 0;
        for (int i = 0; i < 40000 && sim.convoys().find(id) != nullptr; ++i) {
            if (near && i % 60 == 0) {
                convoyStandBy(sim, id, pawn, 10.0f);
            }
            sim.step();
            for (const Event& e : sim.events()) {
                if (e.type == EventType::ConvoyNews) {
                    CHECK(e.message.find('{') == std::string::npos);
                    paid += e.count;
                }
            }
            fought = fought || (sim.convoys().find(id) != nullptr && !sim.convoys().find(id)->robbers.empty());
        }
        if (fought) {
            continue;  // the dice sent robbers: another test's business
        }
        if (near) {
            CHECK(paid > 0);
            CHECK(convoyKinds(sim, "Silver") >= silver + paid);
            CHECK(sim.trade().goodwill(faction) > liked);
        } else {
            CHECK(paid == 0);
        }
    }
}

TEST_CASE("Convoys: robbing one takes the goods from the town that waited, and its owner remembers") {
    ConvoyScene scene = convoyScene("");
    CONVOY_NEED(scene.sim != nullptr && scene.people.size() >= 2);
    Sim& sim = *scene.sim;
    const uint32_t id = convoyBring(scene);
    CONVOY_NEED(id != 0);
    sim.stepMany(600);
    const Convoy* c = sim.convoys().find(id);
    CONVOY_NEED(c != nullptr);
    const std::string faction = c->faction;
    const int to = c->to;
    const float liked = sim.trade().goodwill(faction);
    const Def* owner = convoyDefs()->find("Factions", faction);
    const bool reputation = owner != nullptr && !owner->flag("noReputation");  // the Survivors take each day as it comes
    const Entity pawn = scene.people[0];
    std::string error;
    convoyStandBy(sim, id, pawn);
    CHECK_FALSE(sim.convoys().unload(id, pawn, 0, error));  // its people are still with it
    const EconomyFreight load = *sim.economy()->freight(scene.freight);
    const float dear = sim.economy()->factor(to, load.goods.front().first);
    CHECK(sim.convoys().attack(id, pawn, error));
    CHECK(sim.convoys().find(id)->phase == ConvoyPhase::Fighting);
    CHECK((!reputation || sim.trade().goodwill(faction) < liked));
    convoyKillCrew(sim, id);
    sim.stepMany(16);
    c = sim.convoys().find(id);
    CONVOY_NEED(c != nullptr && c->phase == ConvoyPhase::Lost);
    CHECK(sim.economy()->freight(scene.freight) == nullptr);  // nothing of it will arrive
    CHECK(sim.economy()->factor(to, load.goods.front().first) >= dear);
    CHECK(sim.economy()->state().towns[static_cast<size_t>(to)].shelves[static_cast<size_t>(load.goods.front().first)].cause == PriceCause::Robbed);
    CHECK(sim.trade().goodwill(faction) <= liked - (reputation ? 20.0f : 10.0f));  // the goods themselves nobody forgets
    CONVOY_NEED(!c->spoils.empty());
    const std::vector<TradeLine> spoils = c->spoils;
    std::vector<int> before;
    for (const TradeLine& l : spoils) {
        before.push_back(convoyKinds(sim, l.thing.c_str()));
    }
    const size_t carriers = c->carriers.size();
    // A save in the middle of it loads and goes on alike.
    SaveLoadResult loaded = loadSim(saveSim(sim), convoyDefs());
    CHECK(loaded.error == "");
    CONVOY_NEED(loaded.sim != nullptr);
    CHECK(loaded.sim->stateHash() == sim.stateHash());
    for (size_t i = 0; i < carriers; ++i) {
        float x = 0.0f;
        float y = 0.0f;
        if (!sim.convoys().carrierAt(*sim.convoys().find(id), i, x, y)) {
            continue;
        }
        sim.things().registry().get<Position>(pawn) = Position{x + 1.5f, y, 0};
        ConvoyCommand take;
        take.action = "unload";
        take.visit = id;
        take.pawn = pawn;
        take.carrier = static_cast<int>(i);
        sim.submit(take);
        sim.step();
        c = sim.convoys().find(id);
        CHECK_FALSE(c->carriers[i].loaded);
        CHECK_FALSE(sim.convoys().unload(id, pawn, static_cast<int>(i), error));  // only once
    }
    for (size_t i = 0; i < spoils.size(); ++i) {
        CHECK_MESSAGE(convoyKinds(sim, spoils[i].thing.c_str()) >= before[i] + spoils[i].count, spoils[i].thing);
    }
    for (int i = 0; i < 3 * kSecondsPerHour && sim.convoys().find(id) != nullptr; ++i) {
        sim.step();
    }
    CHECK(sim.convoys().find(id) == nullptr);
}

TEST_CASE("Convoys: badly outnumbered they hand it over, else they fight") {
    ConvoyScene scene = convoyScene("");
    CONVOY_NEED(scene.sim != nullptr && scene.people.size() >= 2);
    Sim& sim = *scene.sim;
    const uint32_t id = convoyBring(scene);
    CONVOY_NEED(id != 0);
    sim.stepMany(600);
    const Entity pawn = scene.people[0];
    std::string error;
    // All but one of them are out of it.
    const std::vector<Entity> members = sim.trade().find(id)->members;
    for (size_t i = 0; i + 1 < members.size(); ++i) {
        sim.health().kill(members[i], DeathCause::BloodLoss);
    }
    for (const Entity e : scene.people) {
        convoyStandBy(sim, id, e);
    }
    const Convoy* c = sim.convoys().find(id);
    CONVOY_NEED(c != nullptr && c->phase == ConvoyPhase::Rolling);
    if (sim.convoys().odds(*c) >= sim.convoys().rules().demandOdds) {
        const std::string faction = c->faction;
        const float liked = sim.trade().goodwill(faction);
        CHECK(sim.convoys().demand(id, pawn, error));
        c = sim.convoys().find(id);
        CHECK(c->phase == ConvoyPhase::Rolling);
        CHECK(std::none_of(c->carriers.begin(), c->carriers.end(), [](const ConvoyCarrier& k) { return k.loaded; }));
        CHECK(sim.economy()->freight(scene.freight) == nullptr);
        CHECK(sim.trade().goodwill(faction) <= liked - 14.0f);
    } else {
        CHECK(sim.convoys().demand(id, pawn, error));
        CHECK(sim.convoys().find(id)->phase == ConvoyPhase::Fighting);
    }
}

TEST_CASE("Convoys: robbers come for it, and its people fight on the colony's side") {
    ConvoyScene scene = convoyScene("Neolithic");
    CONVOY_NEED(scene.sim != nullptr && scene.people.size() >= 2);
    Sim& sim = *scene.sim;
    const uint32_t id = convoyBring(scene);
    CONVOY_NEED(id != 0);
    sim.stepMany(800);
    std::string error;
    const bool came = sim.convoys().ambush(id, error);
    CHECK_MESSAGE(came, error);
    CONVOY_NEED(came);
    const Convoy* c = sim.convoys().find(id);
    CHECK(static_cast<int>(c->gang.size()) == c->gangSize);
    const std::string faction = c->faction;
    bool fought = false;
    int steps = 0;
    for (; steps < 60000; ++steps) {
        sim.step();
        c = sim.convoys().find(id);
        if (c == nullptr) {
            break;
        }
        if (c->phase == ConvoyPhase::Lost && c->freight == 0 && c->spoils.empty()) {
            // Gone on, or carried off. A robber lying knocked out doesn't hold it (it stood "on its way" for 17 hours here); one on
            // its feet runs.
            for (const Entity e : c->gang) {
                const Fighter* f = sim.things().registry().try_get<Fighter>(e);
                CHECK((sim.health().incapacitated(e) || f == nullptr || f->mode == FightMode::Flee));
            }
            break;
        }
        if (c->phase == ConvoyPhase::Fighting && !fought) {
            fought = true;
            CHECK(sim.convoys().beside(faction));
            CHECK(sim.fighters().alliedWithPlayer(sim.raids().factionId(faction)));
        }
    }
    MESSAGE("over after " << steps << " steps, load " << (sim.economy()->freight(scene.freight) != nullptr ? "saved" : "lost"));
    CHECK(fought);
    CHECK(steps < 60000);
    CHECK_FALSE(sim.convoys().beside(faction));
}

TEST_CASE("Convoys: robbers who can't catch a truck go home") {
    ConvoyScene scene = convoyScene("Spacer");
    CONVOY_NEED(scene.sim != nullptr);
    Sim& sim = *scene.sim;
    const uint32_t id = convoyBring(scene);
    CONVOY_NEED(id != 0);
    MESSAGE("way " << static_cast<int>(sim.convoys().find(id)->way));
    sim.stepMany(400);
    std::string error;
    CONVOY_NEED(sim.convoys().ambush(id, error));
    // Once it is over, only a robber who lies there knocked out is still remembered, so that he runs when he gets up.
    const auto over = [&]() {
        const Convoy* c = sim.convoys().find(id);
        return c == nullptr || (c->phase == ConvoyPhase::Lost && c->spoils.empty() &&
                                std::all_of(c->gang.begin(), c->gang.end(), [&](Entity e) { return !sim.things().spawned(e) || sim.health().incapacitated(e); }));
    };
    int steps = 0;
    while (steps < 30000 && !over()) {
        sim.step();
        ++steps;
    }
    CHECK(steps < 30000);  // it is off the map with its goods, or robbed, and nobody waits for it for good
}

TEST_CASE("Convoys: a save on the road goes on step for step, and a map that is gone lets its load go") {
    for (const char* tech : {"Neolithic", "Industrial", "Spacer"}) {
        ConvoyScene scene = convoyScene(tech);
        if (scene.sim == nullptr) {
            MESSAGE("nobody of that kind sends anything by road: " << tech);
            continue;
        }
        Sim& sim = *scene.sim;
        std::string error;
        if (!sim.convoys().bring(scene.freight, error)) {
            MESSAGE(tech << ": " << error);
            continue;
        }
        const uint32_t id = sim.convoys().state().convoys.back().visit;
        MESSAGE(tech << " come with " << convoyWayName(sim.convoys().find(id)->way));
        sim.stepMany(700);
        SaveLoadResult loaded = loadSim(saveSim(sim), convoyDefs());
        CHECK(loaded.error == "");
        CONVOY_NEED(loaded.sim != nullptr);
        CHECK(loaded.sim->stateHash() == sim.stateHash());
        sim.stepMany(900);
        loaded.sim->stepMany(900);
        CHECK(loaded.sim->stateHash() == sim.stateHash());
        Economy& e = *sim.economy();
        if (e.freight(scene.freight) != nullptr && e.freight(scene.freight)->held >= 0) {
            ConvoySystem::freeStranded(e, {scene.tile});
            CHECK(e.freight(scene.freight)->held == scene.tile);
            ConvoySystem::freeStranded(e, {});
            CHECK(e.freight(scene.freight)->held == -1);
        }
    }
}

TEST_CASE("Convoys: one that passes next door comes by the colony to trade") {
    ConvoyScene scene = convoyScene("", true);
    CONVOY_NEED(scene.sim != nullptr);
    Sim& sim = *scene.sim;
    sim.convoys().setPeace(true);  // no robbers this time
    const uint32_t id = convoyBring(scene);
    CONVOY_NEED(id != 0);
    CHECK(sim.convoys().find(id)->callAt > 0);
    bool stood = false;
    for (int i = 0; i < 40000 && sim.convoys().find(id) != nullptr; ++i) {
        sim.step();
        const Convoy* c = sim.convoys().find(id);
        stood = stood || (c != nullptr && c->phase == ConvoyPhase::Halted);
    }
    CHECK(stood);
    CHECK(sim.convoys().find(id) == nullptr);
}

TEST_CASE("Convoys: a colony far from every road is still called on") {
    ConvoyScene scene;
    SimSettings s;
    s.seed = 42;
    s.mapSize = 128;
    s.scenario = "Crashlanded";
    s.world.enabled = true;
    s.checkpointEvery = 0;
    scene.sim = std::make_unique<Sim>(s, convoyDefs());
    Sim& sim = *scene.sim;
    sim.convoys().setPeace(true);
    std::string error;
    int came = 0;
    for (const EconomyFreight& f : std::vector<EconomyFreight>(sim.economy()->state().freight)) {
        came += came == 0 && !f.train && sim.convoys().bring(f.id, error) ? 1 : 0;
    }
    CONVOY_NEED(came == 1);
    const Convoy& c = sim.convoys().state().convoys.front();
    CHECK(c.callAt > 0);
    CHECK(c.path.size() >= 2);
}

TEST_CASE("Convoys: the developer menu calls goods wagons onto any map") {
    SimSettings s;
    s.seed = 42;
    s.mapSize = 256;  // the smallest that gets the world's roads
    s.scenario = "Crashlanded";
    s.world.enabled = true;
    s.checkpointEvery = 0;
    Sim sim(s, convoyDefs());
    sim.step();
    const std::vector<DevEventInfo> list = sim.devEventList();
    CHECK(std::any_of(list.begin(), list.end(), [](const DevEventInfo& i) { return i.key == "road:goods"; }));
    DevEventCommand call;
    call.key = "road:goods";
    sim.submit(call);
    sim.step();
    CONVOY_NEED(!sim.convoys().state().convoys.empty());
    const uint32_t id = sim.convoys().state().convoys.front().visit;
    // The outermost metre of this map can't be walked on. The animal was to be made there, wasn't, and its whole load
    // was given up for lost (found by the smoke `convoys`, 2026-12-31).
    for (int i = 0; i < 300; ++i) {
        sim.step();
    }
    CONVOY_NEED(sim.convoys().find(id) != nullptr);
    float x = 0.0f;
    float y = 0.0f;
    CHECK(sim.convoys().carrierAt(*sim.convoys().find(id), 0, x, y));
    CHECK(sim.convoys().find(id)->carriers.front().loaded);
    CHECK(sim.convoys().find(id)->freight != 0);
    int steps = 0;
    for (; steps < 60000 && sim.convoys().find(id) != nullptr; ++steps) {
        sim.step();
    }
    MESSAGE("gone after " << steps << " steps");
    CHECK(steps < 60000);
}

TEST_CASE("Convoys: a goods train at a stop can be dealt with, held, robbed, and goes back") {
    const World& w = convoyWorld();
    const Economy plan(w, *convoyDefs(), 42, 0);
    CONVOY_NEED(!w.railStops().empty());
    SimSettings s;
    s.seed = 42;
    s.mapSize = 128;
    s.scenario = "Crashlanded";
    s.world.enabled = true;
    s.checkpointEvery = 0;
    Sim sim(s, convoyDefs());
    sim.step();
    // A stop some load goes through or to; the city's own station is a big map, so not that one.
    Sim* there = nullptr;
    int tile = -1;
    for (const WorldRailStop& stop : w.railStops()) {
        const bool used = std::any_of(sim.economy()->state().freight.begin(), sim.economy()->state().freight.end(), [&](const EconomyFreight& f) {
            const std::vector<int>& way = sim.economy()->route(f.from, f.to, true);
            return f.train && std::find(way.begin(), way.end(), stop.tile) != way.end();
        });
        if (!used || stop.city || tile >= 0) {
            continue;
        }
        tile = stop.tile;
    }
    CONVOY_NEED(tile >= 0);
    GodModeCommand go;
    go.action = GodModeAction::Travel;
    go.recipe = std::to_string(tile);
    GodModeCommand safe;
    safe.action = GodModeAction::SafeOn;
    sim.submit(safe);  // whoever lives at the stop may shoot at it: the train is looked for while somebody stands there
    sim.submit(go);
    sim.step();
    there = sim.otherMap(tile);
    CONVOY_NEED(there != nullptr);
    CONVOY_NEED(there->trains() != nullptr);
    int steps = 0;
    for (; steps < 60000 && there->convoys().state().convoys.empty(); ++steps) {
        sim.step();
    }
    MESSAGE("a goods train after " << steps << " steps");
    CONVOY_NEED(!there->convoys().state().convoys.empty());
    const Convoy first = there->convoys().state().convoys.front();
    CHECK(first.way == ConvoyWay::Train);
    CHECK(first.carriers.size() == 2);
    CHECK(sim.economy()->freight(first.freight)->held == tile);
    CHECK(there->trade().find(first.visit) != nullptr);
    Entity mine = kNoEntity;
    for (const auto [e, colonist] : there->things().registry().view<const Colonist>().each()) {
        (void)colonist;
        if (there->fighters().factionOf(e) == kPlayerFaction && there->things().spawned(e)) {
            mine = e;
            break;
        }
    }
    CONVOY_NEED(mine != kNoEntity);
    convoyStandBy(*there, first.visit, mine, 3.0f);
    std::string error;
    if (!there->trade().hostile(first.faction)) {
        const bool stays = there->convoys().hail(first.visit, mine, error);
        CHECK_MESSAGE(stays, error);
    }
    // Everybody with it falls: nobody is left to stop the colony.
    const std::vector<Entity> crew = there->trade().find(first.visit)->members;
    CHECK(there->convoys().attack(first.visit, mine, error));
    for (const Entity e : crew) {
        if (there->things().spawned(e)) {
            there->health().kill(e, DeathCause::BloodLoss);
        }
    }
    for (int i = 0; i < 120; ++i) {
        sim.step();
    }
    const Convoy* c = there->convoys().find(first.visit);
    CONVOY_NEED(c != nullptr);
    CHECK(c->phase == ConvoyPhase::Lost);
    float x = 0.0f;
    float y = 0.0f;
    CHECK(there->convoys().carrierAt(*c, 0, x, y));
    there->things().registry().get<Position>(mine).x = x + 4.0f;
    there->things().registry().get<Position>(mine).y = y;
    const bool taken = there->convoys().unload(first.visit, mine, 0, error);
    CHECK_MESSAGE(taken, error);
    CHECK(sim.economy()->freight(first.freight) == nullptr);
    // It doesn't stand there for ever.
    for (steps = 0; steps < 60000 && there->convoys().find(first.visit) != nullptr; ++steps) {
        sim.step();
    }
    MESSAGE("gone after " << steps << " steps");
    CHECK(there->convoys().find(first.visit) == nullptr);
    for (steps = 0; steps < 6000 && !there->trains()->held().empty(); ++steps) {
        sim.step();
    }
    CHECK(there->trains()->held().empty());
}
