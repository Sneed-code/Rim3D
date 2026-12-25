#include "ColonySim/Assault.h"
#include "ColonySim/Colonist.h"
#include "ColonySim/Commands.h"
#include "ColonySim/Defs.h"
#include "ColonySim/Fighters.h"
#include "ColonySim/Raids.h"
#include "ColonySim/Save.h"
#include "ColonySim/Sim.h"
#include "ColonySim/Snapshot.h"
#include "ColonySim/Caravans.h"
#include "ColonySim/Things.h"
#include "ColonySim/Towns.h"
#include "ColonySim/Trade.h"
#include "ColonySim/World.h"

#include <doctest.h>

#include <algorithm>
#include <cstdlib>
#include <memory>
#include <string>
#include <type_traits>
#include <vector>

using namespace colony;

// The colony attacking a settlement (docs/design/assault.md).

// `cond` is evaluated once (some step the sim until something happens).
#define ASSAULT_REQUIRE(cond)              \
    do {                                   \
        const bool assaultOk_ = (cond);    \
        CHECK_MESSAGE(assaultOk_, #cond); \
        if (!assaultOk_) {                 \
            return;                        \
        }                                  \
    } while (false)

namespace {

std::shared_ptr<const DefDatabase> assaultDefs() {
    static std::shared_ptr<const DefDatabase> db;
    if (db == nullptr) {
        auto loaded = std::make_shared<DefDatabase>();
        std::vector<std::string> errors;
        DefDatabase::loadDirectory(COLONY_DATA_DIR, *loaded, errors);
        db = loaded;
    }
    return db;
}

SimSettings assaultColonySettings() {
    SimSettings s;
    s.seed = 42;
    s.mapSize = 64;
    s.scenario = "Crashlanded";
    s.world.enabled = true;
    return s;
}

// The tile of the first settlement of a faction at war with the colony that has fighters, or -1.
int assaultHostileTile(const Sim& colony, std::string* faction = nullptr) {
    for (const WorldSettlement& w : colony.world()->settlements()) {
        const Def* def = colony.defs().find("Factions", w.faction);
        if (colony.trade().hostile(w.faction) && def != nullptr && def->count("pawnKinds") > 0) {
            if (faction != nullptr) {
                *faction = w.faction;
            }
            return w.tile;
        }
    }
    return -1;
}

// That tile's map as the colony makes it (OtherMaps.cpp).
std::unique_ptr<Sim> assaultMap(Sim& colony, int tile) {
    SimSettings s;
    s.seed = 7;
    s.mapSize = 384;
    s.world = colony.settings().world;
    s.world.startTile = tile;
    s.world.visit = true;
    s.startSecond = colony.time().seconds;
    auto map = std::make_unique<Sim>(s, assaultDefs());
    map->trade().setGoodwillOwner(&colony.trade());
    std::string error;
    CHECK(map->buildSettlement(error));
    return map;
}

const Visit* assaultVisit(const Sim& map) {
    for (const Visit& v : map.trade().state().visits) {
        if (v.kind == VisitKind::Settlement) {
            return &v;
        }
    }
    return nullptr;
}

// Colonists of the colony walked onto the map: `count` drafted people at the west edge, level with the base.
std::vector<Entity> assaultAttackers(Sim& map, int count) {
    const Visit* v = assaultVisit(map);
    std::vector<Entity> out;
    const int y = v != nullptr ? v->spot.y : map.map().height() / 2;
    for (int i = 0; i < count; ++i) {
        for (int x = 4; x < 40; ++x) {
            const CellPos c{x, y + i * 2 - count, 0};
            if (!map.map().walkable(c)) {
                continue;
            }
            const Entity p = map.things().spawn("Human", c);
            if (p == kNoEntity) {
                continue;
            }
            Colonist person;
            person.firstName = "Raider" + std::to_string(i);
            map.things().registry().emplace_or_replace<Colonist>(p, std::move(person));
            map.submit(DraftCommand{p, true});
            out.push_back(p);
            break;
        }
    }
    return out;
}

bool assaultSawEvent(const Sim& sim, EventType type, const char* message = nullptr) {
    for (const Event& e : sim.events()) {
        if (e.type == type && (message == nullptr || e.message == message)) {
            return true;
        }
    }
    return false;
}

// Steps until the event comes (true) or `limit` steps pass.
bool assaultStepUntil(Sim& sim, EventType type, int limit, const char* message = nullptr) {
    for (int i = 0; i < limit; ++i) {
        sim.step();
        if (assaultSawEvent(sim, type, message)) {
            return true;
        }
    }
    return false;
}

void assaultSteps(Sim& sim, int n) {
    for (int i = 0; i < n; ++i) {
        sim.step();
    }
}

// Takes a defender off the map for good (as if it fell and was carried off).
void assaultRemove(Sim& map, Entity pawn) {
    map.submit(DestroyThingCommand{pawn});
}

// A settlement at war with the colony that has another of its faction within reinforcement range, or -1.
int assaultReinforcedTile(const Sim& colony) {
    const World& world = *colony.world();
    const AssaultRules rules = AssaultRules::read(colony.defs());
    for (const WorldSettlement& w : world.settlements()) {
        const Def* def = colony.defs().find("Factions", w.faction);
        if (!colony.trade().hostile(w.faction) || def == nullptr || def->count("pawnKinds") == 0) {
            continue;
        }
        for (const WorldSettlement& o : world.settlements()) {
            int dx = std::abs(world.tileX(o.tile) - world.tileX(w.tile));
            dx = std::min(dx, world.width() - dx);
            const int dy = std::abs(world.tileY(o.tile) - world.tileY(w.tile));
            if (o.tile != w.tile && o.faction == w.faction && std::max(dx, dy) <= rules.reinforceRangeTiles) {
                return w.tile;
            }
        }
    }
    return -1;
}

}  // namespace

TEST_CASE("Assault: colonists on a hostile settlement's map start an assault and the garrison takes up the wall") {
    Sim colony(assaultColonySettings(), assaultDefs());
    std::string faction;
    const int tile = assaultHostileTile(colony, &faction);
    ASSAULT_REQUIRE(tile >= 0);
    auto map = assaultMap(colony, tile);
    const Visit* visit = assaultVisit(*map);
    ASSAULT_REQUIRE(visit != nullptr);
    CHECK(map->assault().phase == AssaultPhase::None);

    const std::vector<Entity> attackers = assaultAttackers(*map, 4);
    ASSAULT_REQUIRE(attackers.size() == 4);
    CHECK(assaultStepUntil(*map, EventType::AssaultStarted, 30));
    const AssaultState& a = map->assault();
    CHECK(a.phase == AssaultPhase::UnderAttack);
    CHECK(a.faction == faction);
    CHECK(a.line == 0);
    CHECK(a.defendersAtStart == static_cast<int>(visit->members.size()));
    CHECK(a.attackEdge == 3);  // they came from the west

    // Hold points on all three lines, the wall's farthest out, the keep in the middle.
    int perLine[kAssaultLines] = {0, 0, 0};
    for (const AssaultHoldPoint& p : a.points) {
        ++perLine[p.line];
        CHECK(map->map().walkable(p.cell));
    }
    CHECK(perLine[0] >= 4);
    CHECK(perLine[1] >= 4);
    CHECK(perLine[2] >= 1);

    // Each defender is posted to a hold point of the wall, held there on a leash, and points facing the attackers come first.
    assaultSteps(*map, 1);
    ASSAULT_REQUIRE(!a.posts.empty());
    const entt::registry& reg = map->things().registry();
    float meanPostX = 0.0f;
    for (const AssaultPost& post : a.posts) {
        ASSAULT_REQUIRE(post.point >= 0 && post.point < static_cast<int>(a.points.size()));
        const AssaultHoldPoint& p = a.points[static_cast<size_t>(post.point)];
        CHECK(p.line == 0);
        const Fighter& f = reg.get<Fighter>(post.pawn);
        CHECK(f.hasGoal);
        CHECK(f.goal == p.cell);
        CHECK(f.leash > 0.0f);
        meanPostX += static_cast<float>(p.cell.x);
    }
    meanPostX /= static_cast<float>(a.posts.size());
    CHECK(meanPostX < static_cast<float>(a.centre.x));  // the west side is held
}

TEST_CASE("Assault: defenders fall back to the inner ring and the keep, then run, and the settlement is taken") {
    Sim colony(assaultColonySettings(), assaultDefs());
    const int tile = assaultHostileTile(colony);
    ASSAULT_REQUIRE(tile >= 0);
    auto map = assaultMap(colony, tile);
    ASSAULT_REQUIRE(assaultAttackers(*map, 3).size() == 3);
    ASSAULT_REQUIRE(assaultStepUntil(*map, EventType::AssaultStarted, 30));
    const AssaultState& a = map->assault();
    std::vector<Entity> garrison = assaultVisit(*map)->members;
    const int start = static_cast<int>(garrison.size());
    ASSAULT_REQUIRE(start >= 5);

    // Lose half of the garrison: the wall is given up for the inner ring.
    for (int i = 0; i < start / 2; ++i) {
        assaultRemove(*map, garrison[static_cast<size_t>(i)]);
    }
    CHECK(assaultStepUntil(*map, EventType::AssaultLineFell, 30, "thinned"));
    CHECK(a.line == 1);
    assaultSteps(*map, 1);
    for (const AssaultPost& post : a.posts) {
        CHECK(a.points[static_cast<size_t>(post.point)].line == 1);
    }

    // Lose most of the rest: they hold the keep, then break and run.
    const std::vector<Entity> left = assaultVisit(*map)->members;
    for (size_t i = 0; i + 1 < left.size(); ++i) {
        assaultRemove(*map, left[i]);
    }
    const bool helpComing = std::any_of(a.coming.begin(), a.coming.end(), [](const AssaultArrival& c) { return !c.ally; });
    if (!helpComing) {
        CHECK(assaultStepUntil(*map, EventType::AssaultLineFell, 30, "routed"));
        CHECK(a.routed);
        for (const Entity last : assaultVisit(*map)->members) {
            if (!map->things().spawned(last)) {
                continue;
            }
            const Fighter* f = map->things().registry().try_get<Fighter>(last);
            ASSAULT_REQUIRE(f != nullptr);
            CHECK(f->mode == FightMode::Flee);
            assaultRemove(*map, last);
        }
        CHECK(assaultStepUntil(*map, EventType::AssaultEnded, 30, "taken"));
        CHECK(a.phase == AssaultPhase::Taken);
    } else {
        // With reinforcements on the way they hold on in the keep instead of running.
        assaultSteps(*map, 25);
        CHECK(!a.routed);
        CHECK(a.line == 2);
    }
}

TEST_CASE("Assault: the colony's people all down or gone ends it as repelled or withdrawn") {
    Sim colony(assaultColonySettings(), assaultDefs());
    const int tile = assaultHostileTile(colony);
    ASSAULT_REQUIRE(tile >= 0);
    auto map = assaultMap(colony, tile);
    const std::vector<Entity> attackers = assaultAttackers(*map, 2);
    ASSAULT_REQUIRE(attackers.size() == 2);
    ASSAULT_REQUIRE(assaultStepUntil(*map, EventType::AssaultStarted, 30));
    for (const Entity p : attackers) {
        assaultRemove(*map, p);
    }
    CHECK(assaultStepUntil(*map, EventType::AssaultEnded, 30, "withdrawn"));
    CHECK(map->assault().phase == AssaultPhase::Withdrawn);
    CHECK(map->assault().posts.empty());

    // They come back: a new assault starts.
    ASSAULT_REQUIRE(assaultAttackers(*map, 2).size() == 2);
    CHECK(assaultStepUntil(*map, EventType::AssaultStarted, 30));
    CHECK(map->assault().phase == AssaultPhase::UnderAttack);
}

TEST_CASE("Assault: other settlements of the faction near on the world map send reinforcements") {
    // A world (from the first seed that has one) with a hostile settlement that has another of its faction within range.
    std::unique_ptr<Sim> made;
    int tile = -1;
    for (uint64_t seed = 42; seed < 62 && tile < 0; ++seed) {
        SimSettings settings = assaultColonySettings();
        settings.seed = seed;
        made = std::make_unique<Sim>(settings, assaultDefs());
        tile = assaultReinforcedTile(*made);
    }
    ASSAULT_REQUIRE(tile >= 0);
    Sim& colony = *made;
    const AssaultRules rules = AssaultRules::read(colony.defs());
    auto map = assaultMap(colony, tile);
    ASSAULT_REQUIRE(assaultAttackers(*map, 2).size() == 2);
    ASSAULT_REQUIRE(assaultStepUntil(*map, EventType::AssaultStarted, 30));
    const AssaultState& a = map->assault();
    ASSAULT_REQUIRE(!a.coming.empty());
    CHECK(a.reinforcementsCalled >= 1);
    CHECK(a.reinforcementsCalled <= rules.reinforceMaxGroups);
    const AssaultArrival first = a.coming.front();
    CHECK(!first.ally);
    CHECK(first.faction == a.faction);
    CHECK(first.at >= map->time().seconds + static_cast<int64_t>(rules.reinforceMinHours * kSecondsPerHour) - 40);
    CHECK(first.points == doctest::Approx(static_cast<float>(a.defendersAtStart) * rules.pointsPerDefender * rules.reinforceStrength));

    // In time they walk in as a raid squad of the faction.
    const int64_t wait = first.at - map->time().seconds + rules.thinkEverySeconds + 1;
    bool arrived = false;
    for (int64_t i = 0; i < wait && !arrived; ++i) {
        map->step();
        arrived = assaultSawEvent(*map, EventType::AssaultArrived);
    }
    CHECK(arrived);
    ASSAULT_REQUIRE(!a.squads.empty());
    const auto& squads = map->raids().state().squads;
    const auto squad = std::find_if(squads.begin(), squads.end(), [&](const Squad& s) { return s.id == a.squads.front(); });
    ASSAULT_REQUIRE(squad != squads.end());
    CHECK(squad->faction == a.faction);
    CHECK(!squad->members.empty());
}

TEST_CASE("Assault: an allied faction's military aid fights on the colony's side") {
    Sim colony(assaultColonySettings(), assaultDefs());
    const int tile = assaultHostileTile(colony);
    ASSAULT_REQUIRE(tile >= 0);
    auto map = assaultMap(colony, tile);
    // A faction that can fight and isn't at war with anyone: the colony's ally.
    std::string ally;
    for (const WorldSettlement& w : colony.world()->settlements()) {
        const Def* def = colony.defs().find("Factions", w.faction);
        if (ally.empty() && !colony.trade().hostile(w.faction) && def != nullptr && def->count("pawnKinds") > 0 &&
            !def->flag("permanentEnemy") && !colony.trade().neverHostile(w.faction)) {
            ally = w.faction;
        }
    }
    ASSAULT_REQUIRE(!ally.empty());
    std::string why;
    CHECK(colony.trade().adjustGoodwill(ally, 200.0f, why));
    ASSAULT_REQUIRE(colony.trade().relation(ally) == Relation::Ally);

    // Not before the assault.
    CHECK(!map->assaultCommand("allies", ally, why));
    ASSAULT_REQUIRE(assaultAttackers(*map, 3).size() == 3);
    ASSAULT_REQUIRE(assaultStepUntil(*map, EventType::AssaultStarted, 30));
    // Never the defenders' own faction, nor a faction that is no ally.
    CHECK(!map->assaultCommand("allies", map->assault().faction, why));

    const float goodwill = colony.trade().goodwill(ally);
    const AssaultRules rules = AssaultRules::read(colony.defs());
    CHECK(map->assaultCommand("allies", ally, why));
    CHECK(colony.trade().goodwill(ally) == doctest::Approx(goodwill - map->allies().rules().goodwillCost));
    CHECK(!map->assaultCommand("allies", ally, why));  // once each
    const auto aid = std::find_if(map->assault().coming.begin(), map->assault().coming.end(), [](const AssaultArrival& c) { return c.ally; });
    ASSAULT_REQUIRE(aid != map->assault().coming.end());
    CHECK(aid->edge == map->assault().attackEdge);

    // An hour later they walk in, on the player's side whatever their goodwill does now.
    CHECK(assaultStepUntil(*map, EventType::AssaultArrived, static_cast<int>(rules.allyArriveHours * kSecondsPerHour) + 30,
                           ("allies: " + ally).c_str()));
    CHECK(colony.trade().adjustGoodwill(ally, -60.0f, why));
    assaultSteps(*map, 2);
    const auto& squads = map->raids().state().squads;
    const Squad* theirs = nullptr;
    for (const Squad& s : squads) {
        if (s.faction == ally) {
            theirs = &s;
        }
    }
    ASSAULT_REQUIRE(theirs != nullptr);
    ASSAULT_REQUIRE(!theirs->members.empty());
    CHECK(map->fighters().alliedWithPlayer(theirs->side));
    CHECK(map->fighters().sideOf(theirs->members.front()) == kPlayerFaction);
    // They go for the defenders, not the colonists.
    const uint32_t theirId = theirs->id;
    assaultSteps(*map, 20);
    theirs = nullptr;
    for (const Squad& s : map->raids().state().squads) {
        theirs = s.id == theirId ? &s : theirs;
    }
    if (theirs != nullptr && theirs->hasTarget) {
        const entt::registry& reg = map->things().registry();
        bool onColonist = false;
        for (const auto [e, c, pos] : reg.view<const Colonist, const Position>().each()) {
            (void)c;
            onColonist = onColonist || (map->fighters().factionOf(e) == kPlayerFaction && cellOf(pos) == theirs->target);
        }
        CHECK(!onColonist);
    }
}

TEST_CASE("Assault: attacking a settlement at peace makes its faction an enemy") {
    Sim colony(assaultColonySettings(), assaultDefs());
    int tile = -1;
    std::string faction;
    for (const WorldSettlement& w : colony.world()->settlements()) {
        const Def* def = colony.defs().find("Factions", w.faction);
        if (tile < 0 && !colony.trade().hostile(w.faction) && def != nullptr && def->count("pawnKinds") > 0 &&
            !colony.trade().neverHostile(w.faction)) {
            tile = w.tile;
            faction = w.faction;
        }
    }
    ASSAULT_REQUIRE(tile >= 0);
    auto map = assaultMap(colony, tile);
    ASSAULT_REQUIRE(assaultAttackers(*map, 2).size() == 2);
    assaultSteps(*map, 20);
    CHECK(map->assault().phase == AssaultPhase::None);  // at peace: nobody fights
    std::string why;
    CHECK(map->assaultCommand("attack", "", why));
    CHECK(colony.trade().hostile(faction));
    CHECK(!map->assaultCommand("attack", "", why));
    CHECK(assaultStepUntil(*map, EventType::AssaultStarted, 60));
    CHECK(assaultVisit(*map)->phase == VisitPhase::Defending);
}

TEST_CASE("Assault: an assault under way comes back from a save the same") {
    Sim colony(assaultColonySettings(), assaultDefs());
    const int tile = assaultHostileTile(colony);
    ASSAULT_REQUIRE(tile >= 0);
    auto map = assaultMap(colony, tile);
    ASSAULT_REQUIRE(assaultAttackers(*map, 3).size() == 3);
    ASSAULT_REQUIRE(assaultStepUntil(*map, EventType::AssaultStarted, 30));
    assaultSteps(*map, 12);
    SaveLoadResult loaded = loadSim(saveSim(*map), assaultDefs());
    INFO(loaded.error);
    ASSAULT_REQUIRE(loaded.sim != nullptr);
    loaded.sim->trade().setGoodwillOwner(&colony.trade());
    CHECK(loaded.sim->stateHash() == map->stateHash());
    const AssaultState& a = map->assault();
    const AssaultState& b = loaded.sim->assault();
    CHECK(b.phase == a.phase);
    CHECK(b.points.size() == a.points.size());
    CHECK(b.posts.size() == a.posts.size());
    CHECK(b.coming.size() == a.coming.size());
    CHECK(b.defendersAtStart == a.defendersAtStart);
    for (int i = 0; i < 40; ++i) {
        map->step();
        loaded.sim->step();
    }
    CHECK(loaded.sim->stateHash() == map->stateHash());
}

TEST_CASE("Assault: a settlement the colony takes is razed on the world map, and the colony hears how it went") {
    Sim colony(assaultColonySettings(), assaultDefs());
    const World& world = *colony.world();
    // The settlement of a faction at peace, with fighters, with the shortest caravan route: the colony declares war on it.
    int tile = -1;
    size_t best = 0;
    for (const WorldSettlement& w : world.settlements()) {
        const Def* def = colony.defs().find("Factions", w.faction);
        if (colony.trade().hostile(w.faction) || def == nullptr || def->count("pawnKinds") == 0) {
            continue;
        }
        const std::vector<int> path = colony.caravans().findPath(world.startTile(), w.tile, 0);
        if (!path.empty() && (tile < 0 || path.size() < best)) {
            tile = w.tile;
            best = path.size();
        }
    }
    ASSAULT_REQUIRE(tile >= 0);
    std::vector<Entity> pawns;
    for (const auto [e, c, pos] : colony.things().registry().view<const Colonist, const Position>().each()) {
        (void)pos;
        if (!c.protagonist && pawns.size() < 2) {
            pawns.push_back(e);
        }
    }
    ASSAULT_REQUIRE(pawns.size() == 2);
    CaravanCommand form;
    form.action = "Form";
    form.pawns = pawns;
    form.tile = tile;
    colony.submit(form);
    ASSAULT_REQUIRE(assaultStepUntil(colony, EventType::CaravanArrived, 12 * static_cast<int>(kSecondsPerDay)));
    CaravanCommand visit;
    visit.action = "Visit";
    visit.caravan = colony.caravans().caravans().front().id;
    colony.submit(visit);
    colony.step();
    Sim* map = colony.otherMap(tile);
    ASSAULT_REQUIRE(map != nullptr);
    // At peace nobody fights; the colony attacks (by command through the colony): the assault starts there and the colony
    // hears of it.
    colony.submit(AssaultCommand{tile, "attack", ""});
    ASSAULT_REQUIRE(assaultStepUntil(colony, EventType::AssaultStarted, 600));
    bool tileNamed = false;
    for (const Event& e : colony.events()) {
        tileNamed = tileNamed || (e.type == EventType::AssaultStarted && static_cast<int>(e.amount) == tile);
    }
    CHECK(tileNamed);
    Snapshot snap;
    colony.writeSnapshot(snap);
    ASSAULT_REQUIRE(snap.otherMaps.size() == 1);
    CHECK(snap.otherMaps.front().assault == static_cast<uint8_t>(AssaultPhase::UnderAttack));

    // Military aid by command through the colony: refused, nobody is an ally.
    const uint64_t aid = colony.submit(AssaultCommand{tile, "allies", "NoSuchFaction"});
    colony.step();
    bool refused = false;
    for (const Event& e : colony.events()) {
        refused = refused || (e.type == EventType::CommandFailed && e.command == aid);
    }
    CHECK(refused);

    // Every defender falls (and no help is on the way): the settlement is taken and razed.
    const std::vector<Entity> garrison = assaultVisit(*map)->members;
    for (const Entity d : garrison) {
        map->submit(DestroyThingCommand{d});
    }
    bool taken = false;
    for (int i = 0; i < 12 * static_cast<int>(kSecondsPerHour) && !taken; ++i) {
        colony.step();
        for (const Event& e : colony.events()) {
            taken = taken || (e.type == EventType::AssaultEnded && e.message == "taken");
        }
    }
    // Reinforcements may have come and fallen too; with them still fighting the fight goes on.
    if (taken) {
        CHECK(colony.settlementRazed(tile));
        CHECK(map->settlementRazed(tile));
        colony.writeSnapshot(snap);
        CHECK(snap.otherMaps.front().razed);
        SaveLoadResult loaded = loadSim(saveSim(colony), assaultDefs());
        INFO(loaded.error);
        ASSAULT_REQUIRE(loaded.sim != nullptr);
        CHECK(loaded.sim->settlementRazed(tile));
        CHECK(loaded.sim->otherMap(tile)->assault().phase == AssaultPhase::Taken);
    } else {
        CHECK(map->assault().reinforcementsCalled > 0);
    }
}

TEST_CASE("Assault: a stamped town holds its own gate and towers, and its brain leaves the posted fighters alone") {
    Sim colony(assaultColonySettings(), assaultDefs());
    ASSAULT_REQUIRE(colony.world() != nullptr);
    int tile = -1;
    for (int i = 0; i < static_cast<int>(colony.world()->settlements().size()) && tile < 0; ++i) {
        if (!colony.townLayoutOf(i).empty()) {
            tile = colony.world()->settlements()[static_cast<size_t>(i)].tile;
        }
    }
    ASSAULT_REQUIRE(tile >= 0);
    auto map = assaultMap(colony, tile);
    ASSAULT_REQUIRE(map->towns() != nullptr);
    ASSAULT_REQUIRE(map->towns()->towns().size() == 1);
    int given[kAssaultLines] = {0, 0, 0};
    for (const AssaultHoldPoint& p : map->assault().extraPoints) {
        CHECK(map->map().walkable(p.cell));
        ++given[p.line];
    }
    CHECK(given[0] >= 2);  // the gatehouse at least
    CHECK(given[2] >= 2);  // the town hall
    ASSAULT_REQUIRE(assaultAttackers(*map, 4).size() == 4);
    const Visit* settlement = assaultVisit(*map);
    ASSAULT_REQUIRE(settlement != nullptr);
    if (!colony.trade().hostile(settlement->faction)) {
        std::string error;
        ASSAULT_REQUIRE(map->assaultCommand("attack", "", error));
    }
    // A town already at war arms itself when somebody sees the colony's people (Sim::townUnaware); these stand out of sight.
    map->towns()->reportHostiles(map->towns()->towns().front().id, 1);
    ASSAULT_REQUIRE(assaultStepUntil(*map, EventType::AssaultStarted, 1200));
    // Each guard lost makes the brain plan the hour again and share its guard posts out anew.
    std::vector<Entity> guards;
    for (const TownResident& person : map->towns()->towns().front().residents) {
        if (person.role == TownRole::Guard && person.pawn != 0) {
            guards.push_back(static_cast<Entity>(static_cast<std::underlying_type_t<Entity>>(person.pawn)));
        }
    }
    ASSAULT_REQUIRE(guards.size() >= 3);
    bool heldPosts = true;
    size_t most = 0;
    for (int i = 0; i < 600 && map->assault().phase == AssaultPhase::UnderAttack && !map->assault().routed; ++i) {
        if (i == 200 || i == 400) {
            assaultRemove(*map, guards[i == 200 ? 0 : 1]);
        }
        map->step();
        const AssaultState& a = map->assault();
        most = std::max(most, a.posts.size());
        for (const AssaultPost& p : a.posts) {
            const Fighter* f = map->things().registry().valid(p.pawn) ? map->things().registry().try_get<Fighter>(p.pawn) : nullptr;
            const AssaultHoldPoint& point = a.points[static_cast<size_t>(p.point)];
            // A pawn hurt or running since the commander's last look has left its post on its own.
            if (f != nullptr && f->mode == FightMode::Fight && !(f->anchor == point.cell)) {
                heldPosts = false;
            }
        }
    }
    CHECK(most > 0);
    CHECK(heldPosts);
}
