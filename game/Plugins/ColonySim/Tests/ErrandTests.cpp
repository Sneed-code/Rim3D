#include "ColonySim/Animals.h"
#include "ColonySim/Caravans.h"
#include "ColonySim/Clock.h"
#include "ColonySim/Colonist.h"
#include "ColonySim/Construction.h"
#include "ColonySim/Defense.h"
#include "ColonySim/Defs.h"
#include "ColonySim/Errands.h"
#include "ColonySim/Events.h"
#include "ColonySim/Fighters.h"
#include "ColonySim/Fire.h"
#include "ColonySim/Health.h"
#include "ColonySim/Jobs.h"
#include "ColonySim/Map.h"
#include "ColonySim/Quests.h"
#include "ColonySim/Raids.h"
#include "ColonySim/Regions.h"
#include "ColonySim/Replay.h"
#include "ColonySim/Save.h"
#include "ColonySim/Sim.h"
#include "ColonySim/Sites.h"
#include "ColonySim/Snapshot.h"
#include "ColonySim/Things.h"
#include "ColonySim/Trade.h"
#include "ColonySim/World.h"

#include <doctest.h>

#include <algorithm>
#include <cctype>
#include <cmath>
#include <memory>
#include <optional>
#include <set>
#include <string>
#include <vector>

#define ERRAND_REQUIRE(...)                             \
    do {                                                \
        const bool ok = static_cast<bool>(__VA_ARGS__); \
        CHECK(ok);                                      \
        if (!ok) {                                      \
            return;                                     \
        }                                               \
    } while (false)

using namespace colony;

// Quests that use the world (docs/design/world-quests.md), and making a place the colony's own.

namespace {

std::shared_ptr<const DefDatabase> errandTestDefs() {
    static std::shared_ptr<const DefDatabase> db;
    if (db == nullptr) {
        auto loaded = std::make_shared<DefDatabase>();
        std::vector<std::string> errors;
        DefDatabase::loadDirectory(COLONY_DATA_DIR, *loaded, errors);
        db = loaded;
    }
    return db;
}

SimSettings errandTestSettings(uint64_t seed = 42) {
    SimSettings s;
    s.seed = seed;
    s.mapSize = 64;
    s.scenario = "Crashlanded";
    s.world.enabled = true;
    return s;
}

const std::vector<std::string>& errandTestJobs() {
    static const std::vector<std::string> jobs = {"Errand_Rescue", "Errand_Salvage", "Errand_Hunt", "Errand_Escort", "Errand_Investigate",
                                                  "Errand_Raid", "Errand_BreakTown", "Errand_Deliver", "Errand_Barter", "Errand_Defend"};
    return jobs;
}

// Draws an offer of one job, whatever the day or the size of the colony.
Quest errandTestDraw(Sim& sim, const std::string& kind, uint32_t id) {
    Quest q;
    q.id = id;
    q.kind = kind;
    ErrandSystem draws(sim);
    std::string error;
    const bool drawn = draws.draw(q, *sim.defs().find("Quests", kind), nullptr, error);
    INFO(kind << ": " << error);
    CHECK(drawn);
    return q;
}

// A colony with towns of several factions within reach, one of them its enemy.
SimSettings errandTestNeighbours() { return errandTestSettings(13); }

void errandTestFoes(Sim& sim) {
    std::string ignored;
    for (const char* side : {"FreeHold", "ClanFierce"}) {
        sim.trade().adjustGoodwill(side, -100.0f, ignored);
    }
}

// Puts a drawn offer in the list and takes it; nullptr if that fails.
Quest* errandTestTake(Sim& sim, const std::string& kind, const std::string& twist = std::string()) {
    QuestSystemState& state = sim.quests().state();
    Quest q = errandTestDraw(sim, kind, state.next++);
    q.errand.twist = twist;
    q.offeredAt = sim.time().seconds;
    q.expiresAt = sim.time().seconds + 10 * kSecondsPerDay;
    const uint32_t id = q.id;
    state.quests.push_back(std::move(q));
    std::string error;
    const bool taken = sim.quests().accept(id, error);
    INFO(kind << ": " << error);
    CHECK(taken);
    for (Quest& made : state.quests) {
        if (made.id == id && taken) {
            return &made;
        }
    }
    return nullptr;
}

const Quest* errandTestQuest(const Sim& sim, const std::string& kind) {
    const Quest* found = nullptr;
    for (const Quest& q : sim.quests().state().quests) {
        found = q.kind == kind ? &q : found;
    }
    return found;
}

std::vector<Entity> errandTestPeople(const Sim& sim) {
    std::vector<Entity> out;
    for (const auto [e, c, pos] : sim.things().registry().view<const Colonist, const Position>().each()) {
        (void)c;
        (void)pos;
        if (sim.fighters().factionOf(e) == kPlayerFaction && !sim.health().incapacitated(e)) {
            out.push_back(e);
        }
    }
    std::sort(out.begin(), out.end());
    return out;
}

void errandTestMove(Sim& sim, Entity pawn, CellPos cell) {
    Position& p = sim.things().registry().get<Position>(pawn);
    p.x = static_cast<float>(cell.x) + 0.5f;
    p.y = static_cast<float>(cell.y) + 0.5f;
    p.level = cell.level;
}

// A caravan of these people and things, waiting on that tile at once. 0 if it couldn't form.
int errandTestCaravan(Sim& sim, const std::vector<Entity>& pawns, std::vector<Entity> items, int tile) {
    CaravanCommand form;
    form.action = "Form";
    form.tile = tile;
    form.pawns = pawns;
    form.items = std::move(items);
    sim.submit(form);
    int id = 0;
    for (int i = 0; i < kSecondsPerDay && id == 0; ++i) {
        sim.step();
        for (const Event& e : sim.events()) {
            id = e.type == EventType::CaravanDeparted ? e.count : id;
        }
    }
    Caravan taken;
    if (id == 0 || !sim.caravans().release(id, taken)) {
        return 0;
    }
    taken.tile = tile;
    taken.state = CaravanState::Waiting;
    taken.path.clear();
    taken.destination = -1;
    taken.progress = 0.0;
    return sim.caravans().adopt(std::move(taken), true);
}

// Two of the colony's people on that tile's map; the first of them in `lead`.
Sim* errandTestVisit(Sim& sim, int tile, Entity& lead, std::vector<Entity> items = {}) {
    std::vector<Entity> who;
    for (const Entity e : errandTestPeople(sim)) {
        if (!sim.things().registry().get<Colonist>(e).protagonist && who.size() < 2) {
            who.push_back(e);
        }
    }
    CaravanCommand visit;
    visit.action = "Visit";
    visit.caravan = errandTestCaravan(sim, who, std::move(items), tile);
    if (visit.caravan == 0) {
        return nullptr;
    }
    sim.submit(visit);
    sim.step();
    Sim* map = sim.otherMap(tile);
    if (map == nullptr) {
        return nullptr;
    }
    const std::vector<Entity> there = errandTestPeople(*map);
    lead = there.empty() ? kNoEntity : there.front();
    return map;
}

const Site* errandTestSite(const Sim& map, const std::string& key) {
    for (const Site& s : map.sites().sites()) {
        if (s.key == key) {
            return &s;
        }
    }
    return nullptr;
}

// Steps with somebody held at a cell, until `done` or the time is up.
template <typename Done>
bool errandTestHold(Sim& sim, Sim& map, Entity pawn, CellPos cell, int steps, Done done) {
    for (int i = 0; i < steps; ++i) {
        if (done()) {
            return true;
        }
        if (map.things().registry().valid(pawn) && map.things().registry().all_of<Position>(pawn)) {
            errandTestMove(map, pawn, cell);
        }
        sim.step();
    }
    return done();
}

bool errandTestChoose(Sim& sim, uint32_t id, const std::string& option) {
    QuestCommand choose;
    choose.action = "choose";
    choose.quest = id;
    choose.kind = option;
    sim.submit(choose);
    sim.step();
    return std::none_of(sim.events().begin(), sim.events().end(), [](const Event& e) { return e.type == EventType::CommandFailed; });
}

bool errandTestSaves(Sim& sim) {
    SaveLoadResult loaded = loadSim(saveSim(sim), errandTestDefs());
    INFO(loaded.error);
    CHECK(loaded.sim != nullptr);
    if (loaded.sim == nullptr) {
        return false;
    }
    CHECK(loaded.sim->stateHash() == sim.stateHash());
    for (int i = 0; i < 40; ++i) {
        sim.step();
        loaded.sim->step();
    }
    CHECK(loaded.sim->stateHash() == sim.stateHash());
    return true;
}

bool errandTestFree(const Def& def, const std::string& effects) {
    // Can be chosen whatever happens: needs no silver, no goods, no unmanned place.
    for (size_t i = 0; i < def.count(effects.c_str()); ++i) {
        const std::string what = def.text((effects + "." + std::to_string(i) + ".do").c_str());
        if (what == "cost" || what == "cargo" || what == "guards" || what == "claim") {
            return false;
        }
    }
    return true;
}

}  // namespace

TEST_CASE("errands: every job, choice and twist has its words, and none of them says what it mustn't") {
    const DefDatabase& defs = *errandTestDefs();
    const Def* t = defs.find("QuestTexts", "QuestTexts");
    ERRAND_REQUIRE(t != nullptr);
    std::vector<std::string> lines;
    const auto wanted = [&](const std::string& path) {
        INFO(path);
        const size_t n = t->count(path.c_str());
        CHECK((n > 0 || !t->text(path.c_str()).empty()));
        for (size_t i = 0; i < n; ++i) {
            lines.push_back(t->textAt(path.c_str(), i));
            CHECK(!lines.back().empty());
        }
        if (n == 0) {
            lines.push_back(t->text(path.c_str()));
        }
    };
    const std::set<std::string> known = {"pay", "goodwill", "raid", "guards", "xp", "cost", "silver", "cargo", "guestLeaves", "guestStays", "newcomer",
                                         "sicken", "mark", "next", "days", "claim", "lose", "end"};
    const auto options = [&](const Def& def, const std::string& list, const std::string& words) {
        bool always = false;
        for (size_t i = 0; i < def.count(list.c_str()); ++i) {
            const std::string at = list + "." + std::to_string(i);
            const std::string id = def.text((at + ".id").c_str());
            wanted(words + id + ".label");
            wanted(words + id + ".told");
            always = always || errandTestFree(def, at + ".effects");
            for (size_t k = 0; k < def.count((at + ".effects").c_str()); ++k) {
                const std::string what = def.text((at + ".effects." + std::to_string(k) + ".do").c_str());
                INFO(what);
                CHECK(known.count(what) == 1);
            }
        }
        INFO(def.defName());
        CHECK(def.count(list.c_str()) >= 2);
        // A delivery is over only when the goods are there, so an ending about them is always possible.
        CHECK((always || def.textAt("steps", 0) == "CargoTown"));
    };
    int jobs = 0;
    for (const DefId id : defs.idsOfKind("Quests")) {
        const Def& def = defs.get(id);
        if (def.text("questType") != "Errand") {
            continue;
        }
        ++jobs;
        const std::string at = "jobs." + def.defName() + ".";
        wanted(at + "title");
        wanted(at + "offer");
        wanted(at + "ask");
        for (size_t i = 0; i < def.count("steps"); ++i) {
            wanted("steps." + def.textAt("steps", i));
        }
        for (size_t i = 0; i < def.count("foes"); ++i) {
            wanted("foes." + def.textAt("foes", i));
        }
        for (size_t i = 0; i < def.count("places"); ++i) {
            wanted("places." + def.textAt("places", i));
        }
        options(def, "endings", at + "endings.");
    }
    CHECK(jobs == static_cast<int>(errandTestJobs().size()));
    for (const DefId id : defs.idsOfKind("ErrandTwists")) {
        const Def& twist = defs.get(id);
        wanted("twists." + twist.defName() + ".ask");
        CHECK(twist.count("jobs") > 0);
        options(twist, "options", "twists." + twist.defName() + ".options.");
    }
    for (const DefId id : defs.idsOfKind("Factions")) {
        const Def& f = defs.get(id);
        if (f.flag("canVisit") && !f.flag("secret")) {
            wanted("givers." + f.defName());
            wanted("foes." + f.defName());  // when their town is the one to break
        }
    }
    for (const char* what : {"tells", "cannot", "failed"}) {
        for (const std::string& key : t->keys(what)) {
            wanted(std::string(what) + "." + key);
        }
    }
    for (size_t i = 0; i < t->count("jobs.Errand_Investigate.trails"); ++i) {
        wanted("jobs.Errand_Investigate.trails." + std::to_string(i));
        CHECK(t->count(("jobs.Errand_Investigate.trails." + std::to_string(i)).c_str()) == t->count("jobs.Errand_Investigate.trails.0"));
    }
    // The main story's secrets stay in the main story.
    for (std::string line : lines) {
        INFO(line);
        std::transform(line.begin(), line.end(), line.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
        for (const char* secret : {"vigil", "the subject", "still house", "long mercy", "cold deck", "pod 213", "amnesia", "archotech", "sleeper"}) {
            CHECK(line.find(secret) == std::string::npos);
        }
    }
}

TEST_CASE("errands: few rules make many quests, and no slot is left empty") {
    Sim sim(errandTestNeighbours(), errandTestDefs());
    ERRAND_REQUIRE(sim.setupErrors().empty());
    errandTestFoes(sim);
    ErrandSystem draws(sim);
    std::set<std::string> kinds;
    std::set<std::string> stories;
    std::set<std::string> offers;
    int all = 0;
    for (const std::string& kind : errandTestJobs()) {
        const Def& def = *sim.defs().find("Quests", kind);
        INFO(kind);
        CHECK(draws.canOffer(def));
        for (uint32_t i = 0; i < 40 && draws.canOffer(def); ++i) {
            Quest q = errandTestDraw(sim, kind, 1000 + i);
            const Errand& e = q.errand;
            kinds.insert(kind);
            stories.insert(kind + e.giver + "/" + e.foe + "/" + e.placeKind + "/" + e.twist);
            offers.insert(draws.offerText(q));
            ++all;
            std::string text = draws.title(q) + draws.offerText(q) + draws.giverName(q);
            for (size_t s = 0; s < def.count("steps"); ++s) {
                text += draws.stepLabel(q, s);
            }
            for (const char* decision : {"twist", "ending"}) {
                q.errand.decision = decision;
                text += draws.nowText(q);
                for (const ErrandOption& option : draws.options(q)) {
                    CHECK(!option.label.empty());
                    text += option.label + option.does + option.whyNot;
                }
            }
            INFO(text);
            CHECK(text.find('{') == std::string::npos);
            CHECK(!q.rewards.empty());
            CHECK(q.points >= 35.0f);
        }
    }
    CHECK(kinds.size() == errandTestJobs().size());
    INFO(stories.size() << " kinds of quest, " << offers.size() << " offers, of " << all);
    CHECK(static_cast<int>(stories.size()) * 10 > all * 6);
    CHECK(static_cast<int>(offers.size()) * 100 > all * 95);
}

TEST_CASE("errands: a rescue: into the place, home with whoever was held, and then whose they are") {
    Sim sim(errandTestSettings(), errandTestDefs());
    Quest* q = errandTestTake(sim, "Errand_Rescue");
    ERRAND_REQUIRE(q != nullptr);
    const uint32_t id = q->id;
    const std::string key = q->errand.placeKey;
    CHECK(sim.siteByKey(key).has_value());
    CHECK(!sim.errands().placeName(key).empty());
    CHECK(sim.changeSiteGuards(key, 0.0f));
    Entity lead = kNoEntity;
    Sim* map = errandTestVisit(sim, sim.siteByKey(key)->tile, lead);
    ERRAND_REQUIRE(map != nullptr);
    const Site* site = errandTestSite(*map, key);
    ERRAND_REQUIRE(site != nullptr);
    ERRAND_REQUIRE(site->captives.size() == 1);
    // The way in was fought clear: its turrets too, or they shoot whoever is led out.
    std::vector<Entity> turrets;
    for (const auto [e, turret] : map->things().registry().view<const Turret>().each()) {
        turrets.push_back(e);
    }
    for (const Entity e : turrets) {
        map->things().destroy(e);
    }
    errandTestHold(sim, *map, lead, site->entrance, 60, [&] { return site->captives[0].pawn != kNoEntity; });
    const Entity held = site->captives[0].pawn;
    ERRAND_REQUIRE(held != kNoEntity);
    CHECK(map->fighters().factionOf(held) != kPlayerFaction);
    CHECK(errandTestSaves(sim));
    map = sim.otherMap(sim.siteByKey(key)->tile);
    // Put away while nobody is near, and there again afterwards.
    errandTestHold(sim, *map, lead, site->captives[0].cell, 60, [&] { return site->captives[0].freed; });
    CHECK(site->captives[0].freed);
    sim.step();
    ErrandSystem::GuestAt at;
    ERRAND_REQUIRE(sim.errands().findGuest(id, at));
    CHECK(at.pawn == held);
    CHECK(map->fighters().factionOf(held) == kPlayerFaction);
    CHECK(map->things().registry().all_of<WorkSettings>(held));
    CHECK(errandTestSaves(sim));
    // Home in a caravan.
    const int home = sim.world()->startTile();
    CaravanCommand form;
    form.action = "Form";
    form.tile = home;
    form.pawns = {held};
    map->submit(form);
    const size_t away = sim.caravans().caravans().size();
    for (int i = 0; i < kSecondsPerDay && sim.caravans().caravans().size() == away; ++i) {
        if (i % 600 == 599 && map->caravans().caravans().empty()) {
            map->submit(form);  // it had a breakdown on the way out: off again once that is over
        }
        sim.step();  // it packs, walks off that map and is on the colony's world map
    }
    ERRAND_REQUIRE(!sim.caravans().caravans().empty());
    const int caravan = sim.caravans().caravans().back().id;
    Caravan taken;
    ERRAND_REQUIRE(sim.caravans().release(caravan, taken));
    taken.tile = home;
    taken.state = CaravanState::Waiting;
    taken.path.clear();
    taken.destination = -1;
    sim.caravans().adopt(std::move(taken), true);
    CaravanCommand enter;
    enter.action = "Enter";
    enter.caravan = caravan;
    sim.submit(enter);
    const Quest* now = errandTestQuest(sim, "Errand_Rescue");
    for (int i = 0; i < 400 && now->errand.decision.empty(); ++i) {
        sim.step();
        now = errandTestQuest(sim, "Errand_Rescue");
    }
    CHECK(now->errand.decision == "ending");
    ERRAND_REQUIRE(sim.errands().findGuest(id, at));
    const Entity guest = at.pawn;
    const size_t people = errandTestPeople(sim).size();
    CHECK(errandTestChoose(sim, id, "keep"));
    now = errandTestQuest(sim, "Errand_Rescue");
    CHECK(now->state == QuestState::Completed);
    CHECK(!sim.things().registry().all_of<QuestGuest>(guest));
    CHECK(errandTestPeople(sim).size() == people);
}

TEST_CASE("errands: a salvage job pays for the goods, and the choice of what to do with them counts") {
    for (const std::string choice : {"handOver", "half", "keep"}) {
        INFO(choice);
        Sim sim(errandTestSettings(), errandTestDefs());
        Quest* q = errandTestTake(sim, "Errand_Salvage");
        ERRAND_REQUIRE(q != nullptr);
        const uint32_t id = q->id;
        q->errand.cargo = "ComponentSpacer";  // none at the start, so what comes and goes can be counted
        q->errand.cargoCount = 5;
        q->errand.giver = "FrayCompact";
        q->errand.goodwill = 9.0f;
        q->rewards = {Quest::Reward{"MedicineLumen", 11}};
        const int before = sim.trade().colonyHas("MedicineLumen");
        const float liked = sim.trade().goodwill("FrayCompact");
        // The place itself is the rescue's test; here it is only marked as seen to.
        q->stepsDone[0] = 1;
        for (int i = 0; i < 30; ++i) {
            sim.step();
        }
        CHECK(errandTestQuest(sim, "Errand_Salvage")->errand.decision.empty());
        const CellPos spot = cellOf(sim.things().registry().get<Position>(errandTestPeople(sim).front()));
        CHECK(sim.things().spawn("ComponentSpacer", spot, 5) != kNoEntity);
        for (int i = 0; i < 30; ++i) {
            sim.step();
        }
        ERRAND_REQUIRE(errandTestQuest(sim, "Errand_Salvage")->errand.decision == "ending");
        CHECK(!errandTestChoose(sim, id, "nonsense"));
        CHECK(errandTestChoose(sim, id, choice));
        const Quest* now = errandTestQuest(sim, "Errand_Salvage");
        CHECK(now->state == QuestState::Completed);
        CHECK(!sim.errands().nowText(*now).empty());
        const int paid = sim.trade().colonyHas("MedicineLumen") - before;
        const int kept = sim.trade().colonyHas("ComponentSpacer");
        CHECK(paid == (choice == "handOver" ? 11 : choice == "half" ? 6 : 0));
        CHECK(kept == (choice == "handOver" ? 0 : choice == "half" ? 2 : 5));
        const float change = sim.trade().goodwill("FrayCompact") - liked;
        CHECK((choice == "handOver" ? change > 8.0f : choice == "keep" ? change < -19.0f : change <= 0.0f));
    }
}

TEST_CASE("errands: the goods taken in the deepest room, the papers read and the place cleared are all noticed") {
    for (const char* kind : {"Errand_Raid", "Errand_Investigate", "Errand_Hunt"}) {
        INFO(kind);
        Sim sim(errandTestSettings(), errandTestDefs());
        Quest* q = errandTestTake(sim, kind);
        ERRAND_REQUIRE(q != nullptr);
        const std::string key = q->errand.placeKey;
        sim.changeSiteGuards(key, 0.0f);
        Entity lead = kNoEntity;
        Sim* map = errandTestVisit(sim, sim.siteByKey(key)->tile, lead);
        ERRAND_REQUIRE(map != nullptr);
        const Site* site = errandTestSite(*map, key);
        ERRAND_REQUIRE(site != nullptr);
        errandTestHold(sim, *map, lead, site->entrance, 30, [&] { return site->stocked; });
        const std::vector<SiteClue> clues = site->clues;
        for (const SiteClue& c : clues) {
            errandTestHold(sim, *map, lead, c.cell, 40, [] { return false; });
        }
        if (!site->items.empty() && site->items[0].item != kNoEntity) {
            map->things().registry().get<Position>(site->items[0].item).x += 2.0f;  // somebody picked it up and put it down
        }
        errandTestHold(sim, *map, lead, site->deep, 40, [] { return false; });
        const Quest* now = errandTestQuest(sim, kind);
        ERRAND_REQUIRE(!now->stepsDone.empty());
        CHECK(now->stepsDone[0] == 1);
        CHECK((std::string(kind) == "Errand_Raid" ? now->stepsDone[1] == 1 && now->errand.decision.empty() : now->errand.decision == "ending"));
        CHECK(errandTestSaves(sim));
    }
}

TEST_CASE("errands: a delivery is dropped at the colony and counted in a caravan at the town") {
    Sim sim(errandTestSettings(), errandTestDefs());
    std::string ignored;
    Quest* q = errandTestTake(sim, "Errand_Deliver");
    ERRAND_REQUIRE(q != nullptr);
    const uint32_t id = q->id;
    const Errand drawn = q->errand;
    CHECK(sim.trade().colonyHas(drawn.cargo) >= drawn.cargoCount);
    CHECK(sim.world()->tile(drawn.town).settlement != kNoSettlement);
    std::vector<Entity> parcel;
    const DefId cargo = sim.defs().idOf("Things", drawn.cargo);
    for (const auto [e, thing, pos, stack] : sim.things().registry().view<const Thing, const Position, const StackCount>().each()) {
        (void)pos;
        (void)stack;
        if (thing.def == cargo) {
            parcel.push_back(e);
        }
    }
    const std::vector<Entity> people = errandTestPeople(sim);
    ERRAND_REQUIRE(people.size() >= 2);
    ERRAND_REQUIRE(errandTestCaravan(sim, {people[1]}, parcel, drawn.town) != 0);
    for (int i = 0; i < 30; ++i) {
        sim.step();
    }
    ERRAND_REQUIRE(errandTestQuest(sim, "Errand_Deliver")->errand.decision == "ending");
    const float liked = sim.trade().goodwill(drawn.giver);
    CHECK(errandTestChoose(sim, id, "handOver"));
    CHECK(errandTestQuest(sim, "Errand_Deliver")->state == QuestState::Completed);
    CHECK(sim.trade().goodwill(drawn.giver) > liked);
}

TEST_CASE("errands: an escort walks in, travels with a caravan and stays or goes") {
    Sim sim(errandTestSettings(), errandTestDefs());
    const size_t before = errandTestPeople(sim).size();
    Quest* q = errandTestTake(sim, "Errand_Escort");
    ERRAND_REQUIRE(q != nullptr);
    const uint32_t id = q->id;
    const int town = q->errand.town;
    CHECK(errandTestPeople(sim).size() == before + 1);
    ErrandSystem::GuestAt at;
    ERRAND_REQUIRE(sim.errands().findGuest(id, at));
    CHECK(sim.things().registry().get<Colonist>(at.pawn).firstName == q->errand.guest.first);
    errandTestMove(sim, at.pawn, cellOf(sim.things().registry().get<Position>(errandTestPeople(sim).front())));
    ERRAND_REQUIRE(errandTestCaravan(sim, {at.pawn}, {}, town) != 0);
    for (int i = 0; i < 30; ++i) {
        sim.step();
    }
    ERRAND_REQUIRE(errandTestQuest(sim, "Errand_Escort")->errand.decision == "ending");
    CHECK(errandTestChoose(sim, id, "handOver"));
    CHECK(errandTestQuest(sim, "Errand_Escort")->state == QuestState::Completed);
    CHECK(!sim.errands().findGuest(id, at));
    CHECK(errandTestPeople(sim).size() == before);
    CHECK(errandTestSaves(sim));
}

TEST_CASE("errands: a guest's death or a missed deadline fails the job, and giving up costs goodwill") {
    Sim sim(errandTestSettings(), errandTestDefs());
    Quest* q = errandTestTake(sim, "Errand_Escort");
    ERRAND_REQUIRE(q != nullptr);
    ErrandSystem::GuestAt at;
    ERRAND_REQUIRE(sim.errands().findGuest(q->id, at));
    sim.things().registry().get<Health>(at.pawn).dead = true;
    for (int i = 0; i < 20; ++i) {
        sim.step();
    }
    CHECK(errandTestQuest(sim, "Errand_Escort")->state == QuestState::Failed);

    Quest* late = errandTestTake(sim, "Errand_Hunt");
    ERRAND_REQUIRE(late != nullptr);
    late->deadline = sim.time().seconds + 5;
    for (int i = 0; i < 20; ++i) {
        sim.step();
    }
    CHECK(errandTestQuest(sim, "Errand_Hunt")->state == QuestState::Failed);

    Quest* dropped = errandTestTake(sim, "Errand_Deliver");
    ERRAND_REQUIRE(dropped != nullptr);
    const std::string giver = dropped->errand.giver;
    const float liked = sim.trade().goodwill(giver);
    QuestCommand abandon;
    abandon.action = "abandon";
    abandon.quest = dropped->id;
    sim.submit(abandon);
    sim.step();
    CHECK(errandTestQuest(sim, "Errand_Deliver")->state == QuestState::Failed);
    CHECK(sim.trade().goodwill(giver) < liked - 9.0f);
}

TEST_CASE("errands: a place is held against an attack that comes when somebody stands there") {
    Sim sim(errandTestSettings(), errandTestDefs());
    Quest* q = errandTestTake(sim, "Errand_Defend");
    ERRAND_REQUIRE(q != nullptr);
    const uint32_t id = q->id;
    const std::string key = q->errand.placeKey;
    q->points = 60.0f;
    Entity lead = kNoEntity;
    const int tile = sim.siteByKey(key)->tile;
    Sim* map = errandTestVisit(sim, tile, lead);
    ERRAND_REQUIRE(map != nullptr);
    const Site* site = errandTestSite(*map, key);
    ERRAND_REQUIRE(site != nullptr);
    CHECK(site->guards == "None");
    const auto now = [&] { return errandTestQuest(sim, "Errand_Defend"); };
    errandTestHold(sim, *map, lead, site->deep, 2 * kSecondsPerHour + 200, [&] { return now()->launched; });
    ERRAND_REQUIRE(now()->launched);
    CHECK(now()->squad != 0);
    CHECK(map->raids().state().squads.size() == 1);
    // They are beaten.
    std::vector<Entity> raiders;
    for (const auto [e, raider] : map->things().registry().view<const Raider>().each()) {
        (void)raider;
        raiders.push_back(e);
    }
    CHECK(!raiders.empty());
    for (const Entity e : raiders) {
        map->submit(DestroyThingCommand{e});
    }
    errandTestHold(sim, *map, lead, site->deep, 400, [&] { return !now()->errand.decision.empty(); });
    ERRAND_REQUIRE(now()->errand.decision == "ending");
    CHECK(errandTestChoose(sim, id, "claim"));
    CHECK(now()->state == QuestState::Completed);
    CHECK(sim.siteByKey(key)->claimed);
}

TEST_CASE("errands: a quest's own raid waits for what is under way, and comes when it is asked for") {
    Sim sim(errandTestSettings(), errandTestDefs());
    uint32_t id = 0;
    std::string error;
    ERRAND_REQUIRE(sim.quests().offerNow("RefugeesChased", id, error));
    ERRAND_REQUIRE(sim.quests().accept(id, error));
    Quest* quest = nullptr;
    for (Quest& q : sim.quests().state().quests) {
        quest = q.id == id ? &q : quest;
    }
    ERRAND_REQUIRE(quest != nullptr);
    CHECK(quest->launchAt > sim.time().seconds);
    // The main character is on another map: the raid that is due waits for them, and so does everything else.
    Entity main = kNoEntity;
    for (const Entity e : errandTestPeople(sim)) {
        main = sim.things().registry().get<Colonist>(e).protagonist ? e : main;
    }
    if (main == kNoEntity) {
        main = errandTestPeople(sim).front();
        sim.things().registry().get<Colonist>(main).protagonist = true;
    }
    CHECK_FALSE(sim.mainAway());
    quest->launchAt += 3 * kSecondsPerDay;
    quest->deadline += 3 * kSecondsPerDay;
    ERRAND_REQUIRE(errandTestCaravan(sim, {main}, {}, sim.world()->startTile()) != 0);
    CHECK(sim.mainAway());
    CHECK(sim.homeBusy());
    for (Quest& q : sim.quests().state().quests) {
        quest = q.id == id ? &q : quest;
    }
    const int64_t gap = quest->deadline - quest->launchAt;
    quest->launchAt = sim.time().seconds;
    quest->deadline = quest->launchAt + gap;
    sim.stepMany(30);
    CHECK_FALSE(quest->launched);
    CHECK(quest->launchAt > sim.time().seconds);
    CHECK(quest->deadline - quest->launchAt == gap);
}

TEST_CASE("errands: beating a hostile town down is noticed") {
    Sim sim(errandTestNeighbours(), errandTestDefs());
    errandTestFoes(sim);
    Quest* q = errandTestTake(sim, "Errand_BreakTown");
    ERRAND_REQUIRE(q != nullptr);
    const uint32_t id = q->id;
    const int town = q->errand.town;
    CHECK(sim.trade().hostile(q->errand.foe));
    CHECK(q->errand.giver != q->errand.foe);
    Entity lead = kNoEntity;
    Sim* map = errandTestVisit(sim, town, lead);
    ERRAND_REQUIRE(map != nullptr);
    for (int i = 0; i < 20; ++i) {
        sim.step();
    }
    CHECK(errandTestQuest(sim, "Errand_BreakTown")->errand.decision.empty());
    std::vector<Entity> residents;
    for (const Visit& v : map->trade().state().visits) {
        residents = v.kind == VisitKind::Settlement ? v.members : residents;
    }
    ERRAND_REQUIRE(residents.size() >= 3);
    residents.resize(residents.size() - residents.size() / 3);
    for (const Entity e : residents) {
        map->submit(DestroyThingCommand{e});
    }
    for (int i = 0; i < 40; ++i) {
        sim.step();
    }
    ERRAND_REQUIRE(errandTestQuest(sim, "Errand_BreakTown")->errand.decision == "ending");
    CHECK(errandTestChoose(sim, id, "mercy"));
    CHECK(sim.quests().state().errandsDue.size() == 1);  // they call again
}

TEST_CASE("errands: every twist of every job can come up, be saved and be answered each way") {
    const DefDatabase& defs = *errandTestDefs();
    Sim sim(errandTestNeighbours(), errandTestDefs());
    std::string ignored;
    errandTestFoes(sim);
    int answered = 0;
    for (const DefId twistId : defs.idsOfKind("ErrandTwists")) {
        const Def& twist = defs.get(twistId);
        INFO(twist.defName());
        // A twist about the guest needs one with the colony: the escort's walks in when the job is taken.
        const std::string kind = twist.text("when") == "guest" ? "Errand_Escort" : twist.textAt("jobs", 0);
        for (size_t i = 0; i < twist.count("options"); ++i) {
            const std::string option = twist.text(("options." + std::to_string(i) + ".id").c_str());
            INFO(option);
            Quest* q = errandTestTake(sim, kind, twist.defName());
            ERRAND_REQUIRE(q != nullptr);
            const uint32_t id = q->id;
            q->errand.twistAt = sim.time().seconds + 1;  // its time has come, whatever it waits for
            for (int s = 0; s < 12; ++s) {
                sim.step();
            }
            const Quest* now = sim.quests().find(id);
            ERRAND_REQUIRE(now != nullptr);
            INFO(std::string(questStateName(now->state)) << " out " << now->errand.guestOut << " done " << int(now->stepsDone[0]) << " twist '" << now->errand.twist << "'");
            CHECK(now->errand.decision == "twist");
            CHECK(!sim.errands().nowText(*now).empty());
            bool can = false;
            for (const ErrandOption& o : sim.errands().options(*now)) {
                can = can || (o.id == option && o.whyNot.empty());
            }
            if (can) {
                CHECK(errandTestChoose(sim, id, option));
                now = sim.quests().find(id);
                CHECK(now->errand.decision.empty());
                ++answered;
            }
            if (now->state == QuestState::Active) {
                std::string error;
                CHECK(sim.quests().abandon(id, error));
            }
            sim.trade().adjustGoodwill("FrayCompact", 60.0f, ignored);
            sim.trade().adjustGoodwill("ClanGentle", 60.0f, ignored);
            sim.trade().adjustGoodwill("Concord", 60.0f, ignored);
        }
    }
    INFO(answered);
    CHECK(answered >= 30);
    CHECK(errandTestSaves(sim));
}

TEST_CASE("errands: a choice nobody makes is made for them, and people who were pleased call again") {
    Sim sim(errandTestSettings(), errandTestDefs());
    Quest* q = errandTestTake(sim, "Errand_Deliver", "InTheBox");
    ERRAND_REQUIRE(q != nullptr);
    const uint32_t id = q->id;
    q->errand.twistAt = 1;
    for (int i = 0; i < 12; ++i) {
        sim.step();
    }
    ERRAND_REQUIRE(sim.quests().find(id)->errand.decision == "twist");
    sim.quests().state().quests.back().errand.decideBy = sim.time().seconds;
    for (int i = 0; i < 12; ++i) {
        sim.step();
    }
    CHECK(sim.quests().find(id)->errand.decision.empty());
    CHECK(sim.quests().find(id)->state == QuestState::Active);
    sim.quests().state().quests.clear();
    sim.quests().state().errandsDue.push_back(ErrandDue{"", "FrayCompact", -1, 2, sim.time().seconds});
    sim.quests().state().errandRaids.push_back(ErrandRaid{"Pirate", 0.5f, sim.time().seconds});
    const size_t squads = sim.raids().state().squads.size();
    for (int i = 0; i < 12; ++i) {
        sim.step();
    }
    CHECK(sim.quests().state().errandsDue.empty());
    CHECK(sim.quests().state().errandRaids.empty());
    CHECK(sim.raids().state().squads.size() == squads + 1);
}

TEST_CASE("errands: a trade: the colony brings its own goods and gets the prize") {
    Sim sim(errandTestSettings(), errandTestDefs());
    Quest* q = errandTestTake(sim, "Errand_Barter");
    ERRAND_REQUIRE(q != nullptr);
    CHECK(q->rewards.back().count == 1);
    const Def* prize = sim.defs().find("Things", q->rewards.back().thing);
    ERRAND_REQUIRE(prize != nullptr);
    CHECK(prize->number("stats.marketValue", 0.0) >= 900.0);
    CHECK(sim.errands().offerText(*q).find(prize->label()) != std::string::npos);
    // Nothing was put down at the colony: the ending can't come before the goods are at the town.
    for (int i = 0; i < 30; ++i) {
        sim.step();
    }
    CHECK(errandTestQuest(sim, "Errand_Barter")->errand.decision.empty());
}

TEST_CASE("quest tuning: every quest, twist, enemy, place and ending has a knob, and the text round trips") {
    Sim sim(errandTestSettings(), errandTestDefs());
    const QuestTuning& tuning = sim.quests().tuning();
    std::set<std::string> keys;
    for (const QuestKnob& k : tuning.knobs()) {
        INFO(k.key << " " << k.label);
        CHECK(keys.insert(k.key).second);
        CHECK(!k.label.empty());
        CHECK(k.label.find('{') == std::string::npos);
        CHECK(k.help.find('{') == std::string::npos);
        CHECK(!k.group.empty());
        CHECK(k.low < k.high);
        CHECK(k.usual >= k.low);
        CHECK(k.usual <= k.high);
        CHECK(k.step > 0.0f);
    }
    for (const char* kind : {"kind.Errand_Rescue", "kind.Newcomer_Joins", "newcomers.chance", "newcomers.cap", "kind.SupplyCache", "kind.HoldTheLine", "kind.RefugeesChased",
                             "kind.ArchotechRelicArm", "kind.ArchotechRelicLeg", "twist.Deserter", "foe.Pirate", "place.Bunker", "ending.Errand_Rescue.keep"}) {
        INFO(kind);
        CHECK(keys.count(kind) == 1);
    }
    CHECK(keys.count("kind.Story_PlaceToStand") == 0);
    CHECK(sim.quests().tuned("offers.gapDays") == doctest::Approx(3.0f));
    CHECK(sim.quests().tuned("enemies.most") == doctest::Approx(3000.0f));

    // Junk is dropped, values are held to their range, usual ones aren't kept, the last word counts.
    const std::vector<QuestTune> tidy = tuning.tidy({{"pay.factor", 2.0f}, {"nonsense", 1.0f}, {"pay.factor", 99.0f}, {"offers.gapDays", 3.0f}, {"foe.Pirate", 0.0f}});
    ERRAND_REQUIRE(tidy.size() == 2);
    CHECK(tidy[0].key == "pay.factor");
    CHECK(tidy[0].value == doctest::Approx(10.0f));
    std::vector<QuestTune> back;
    std::string error;
    CHECK(questTuningRead(questTuningText(tidy), back, error));
    ERRAND_REQUIRE(back.size() == 2);
    CHECK(back[1].key == tidy[1].key);
    CHECK(back[0].value == tidy[0].value);
    CHECK(!questTuningRead("pay.factor = lots", back, error));
    CHECK(!error.empty());
}

TEST_CASE("quest tuning: presets are known knobs, normal is the game as shipped, one click changes the threat") {
    Sim sim(errandTestSettings(), errandTestDefs());
    const QuestTuning& tuning = sim.quests().tuning();
    ERRAND_REQUIRE(tuning.presets().size() == 5);
    float last = 0.0f;
    for (const QuestPreset& p : tuning.presets()) {
        INFO(p.label);
        CHECK(!p.set.empty());
        for (const QuestTune& t : p.set) {
            INFO(t.key);
            const QuestKnob* knob = tuning.knob(t.key);
            ERRAND_REQUIRE(knob != nullptr);
            CHECK(t.value >= knob->low);
            CHECK(t.value <= knob->high);
        }
        CHECK(tuning.tidy(p.set).empty() == (p.label == "Normal"));
        CHECK(tuning.matches(tuning.tidy(p.set), p));
        CHECK(tuning.matches({}, p) == (p.label == "Normal"));
        sim.submit(QuestTuningCommand{p.set});
        sim.step();
        const float now = sim.raids().threat(false).difficulty;
        CHECK(now > last);
        last = now;
    }
}

TEST_CASE("quests: effort sets the enemies and the experience, and comes with the days") {
    Sim sim(errandTestSettings(), errandTestDefs());
    const QuestRules& rules = sim.quests().rules();
    ERRAND_REQUIRE(rules.efforts.size() == 5);
    const int xp[5] = {5, 10, 20, 40, 80};
    for (int e = 1; e <= 5; ++e) {
        CHECK(rules.efforts[static_cast<size_t>(e) - 1].xp == xp[e - 1]);
        CHECK((e == 1 || sim.quests().questPointsFor(e) >= sim.quests().questPointsFor(e - 1)));
    }
    CHECK(sim.quests().questPointsFor(5) > 2.0f * sim.quests().questPointsFor(2));
    // On the first day a hunt is quick or fair, whatever its kind allows.
    for (uint32_t i = 0; i < 10; ++i) {
        uint32_t id = 0;
        std::string error;
        ERRAND_REQUIRE(sim.quests().offerNow("Errand_Hunt", id, error));
        const Quest q = *sim.quests().find(id);
        CHECK(q.effort >= 1);
        CHECK(q.effort <= 2);
        CHECK(sim.quests().xpOf(q) == xp[q.effort - 1]);
    }
    uint32_t barter = 0;
    std::string why;
    ERRAND_REQUIRE(sim.quests().offerNow("Errand_Barter", barter, why));
    CHECK(sim.quests().find(barter)->effort == 1);
}

TEST_CASE("quest tuning: the settings do what they say") {
    Sim sim(errandTestSettings(), errandTestDefs());
    const auto tune = [&](std::vector<QuestTune> set) {
        sim.submit(QuestTuningCommand{std::move(set)});
        sim.step();
    };
    const auto draw = [&](const std::string& kind, int times, const auto& look) {
        for (int i = 0; i < times; ++i) {
            const Quest q = errandTestDraw(sim, kind, 5000 + static_cast<uint32_t>(i));
            look(q);
        }
    };
    // Only one kind left, from the first day; then none.
    std::vector<QuestTune> only = {{"offers.startFactor", 0.0f}, {"offers.maxWaiting", 9.0f}};
    for (const QuestKnob& k : sim.quests().tuning().knobs()) {
        if (k.key.rfind("kind.", 0) == 0 && k.key != "kind.Errand_Hunt") {
            only.push_back({k.key, 0.0f});
        }
    }
    // Those that come only when something asks for them by name have no setting: they are never drawn.
    const auto drawn = [&] {
        std::vector<std::string> kinds = sim.quests().available();
        std::erase_if(kinds, [&](const std::string& kind) { return sim.defs().find("Quests", kind)->flag("onlyAsked"); });
        return kinds;
    };
    tune(only);
    CHECK(drawn() == std::vector<std::string>{"Errand_Hunt"});
    only.push_back({"kind.Errand_Hunt", 0.0f});
    tune(only);
    CHECK(drawn().empty());
    // "Offer one now" works for a kind that is switched off and too early.
    uint32_t id = 0;
    std::string error;
    CHECK(sim.quests().offerNow("Errand_Hunt", id, error));
    CHECK(!sim.quests().offerNow("Story_PlaceToStand", id, error));

    // Harder and richer; only one enemy, one place, one twist.
    tune({{"enemies.factor", 1.0f}, {"enemies.least", 400.0f}});
    float usual = 0.0f;
    float usualPay = 0.0f;
    const auto silver = [](const Quest& q) {
        float n = 0.0f;
        for (const Quest::Reward& r : q.rewards) {
            n += r.thing == "Silver" ? static_cast<float>(r.count) : 0.0f;
        }
        return n;
    };
    tune({{"enemies.least", 400.0f}, {"pay.goodsChance", 0.0f}});
    draw("Errand_Hunt", 20, [&](const Quest& q) { usual += q.points; usualPay += silver(q); });
    tune({{"enemies.least", 400.0f}, {"pay.goodsChance", 0.0f}, {"enemies.factor", 2.0f}, {"enemies.most", 5000.0f}, {"pay.factor", 3.0f}, {"foe.Pirate", 0.0f}, {"foe.FreeHold", 0.0f}, {"foe.BlackBanner", 0.0f}, {"foe.RedLedger", 0.0f},
          {"place.Bunker", 0.0f}, {"place.HiddenLab", 0.0f}, {"place.Temple", 0.0f}, {"twists.chance", 1.0f}, {"twist.Deserter", 0.0f}, {"twist.Plea", 0.0f},
          {"twist.DoubleGuards", 0.0f}, {"twist.OldMap", 0.0f}});
    float hard = 0.0f;
    float hardPay = 0.0f;
    draw("Errand_Hunt", 20, [&](const Quest& q) {
        hard += q.points;
        hardPay += silver(q);
        CHECK(q.errand.foe == "ClanSavage");
        CHECK(q.errand.placeKind == "CrashedShip");
        CHECK(q.errand.twist == "ShortClock");
    });
    CHECK(hard > usual * 1.7f);
    CHECK(hardPay > usualPay * 3.0f);
    tune({{"enemies.most", 50.0f}});
    draw("Errand_Hunt", 5, [&](const Quest& q) { CHECK(q.points <= 50.0f); });

    // An ending switched off isn't offered; with all of them off they are all there again.
    Quest ended = errandTestDraw(sim, "Errand_Hunt", 6000);
    ended.errand.decision = "ending";
    const size_t all = sim.errands().options(ended).size();
    tune({{"ending.Errand_Hunt.brag", 0.0f}, {"goodwill.gain", 0.0f}});
    CHECK(sim.errands().options(ended).size() == all - 1);
    for (const ErrandOption& o : sim.errands().options(ended)) {
        CHECK(o.id != "brag");
    }
    tune({{"ending.Errand_Hunt.brag", 0.0f}, {"ending.Errand_Hunt.pay", 0.0f}, {"ending.Errand_Hunt.favour", 0.0f}});
    CHECK(sim.errands().options(ended).size() == all);

    // Kept in the save, and in a replay.
    CHECK(errandTestSaves(sim));
    Replay replay;
    CHECK(readReplay(writeReplay(recordReplay(sim)), replay, error));
    ERRAND_REQUIRE(!replay.commands.empty());
    const auto* last = std::get_if<QuestTuningCommand>(&replay.commands.back().command);
    ERRAND_REQUIRE(last != nullptr);
    CHECK(last->set.size() == 3);
    tune({});
    CHECK(sim.quests().state().tuning.empty());
}

TEST_CASE("errands: offers and answers replay to the same game") {
    const SimSettings settings = errandTestSettings(7);
    Sim sim(settings, errandTestDefs());
    QuestCommand offer;
    offer.action = "offer";
    offer.kind = "Errand_Investigate";
    sim.submit(offer);
    ClaimPlaceCommand claim;  // nothing there: refused, but kept in the log
    claim.cell = CellPos{3, 4, 0};
    sim.submit(claim);
    for (int i = 0; i < 50; ++i) {
        sim.step();
    }
    Replay replay;
    std::string error;
    const bool readBack = readReplay(writeReplay(recordReplay(sim)), replay, error);
    INFO(error);
    ERRAND_REQUIRE(readBack);
    ERRAND_REQUIRE(replay.commands.size() == 2);
    const auto* kept = std::get_if<ClaimPlaceCommand>(&replay.commands[1].command);
    ERRAND_REQUIRE(kept != nullptr);
    CHECK(kept->cell == CellPos{3, 4, 0});
    Sim again(settings, errandTestDefs());
    playReplay(replay, again, sim.time().steps);
    CHECK(again.stateHash() == sim.stateHash());
}

TEST_CASE("sites: a cleared place can be claimed and lived in, and shows on the maps") {
    SimSettings settings;
    settings.seed = 11;
    settings.mapSize = 256;
    Sim sim(settings, errandTestDefs());
    SiteAsk ask;
    ask.key = "test.claim";
    ask.kind = "Bunker";
    ask.guards = "Pirate";
    ask.points = 80.0f;
    ask.minDistanceM = 50.0f;
    ask.maxDistanceM = 110.0f;
    std::string error;
    ERRAND_REQUIRE(sim.askSite(ask, error));
    sim.changeSiteGuards(ask.key, 0.5f);
    const Site* site = errandTestSite(sim, ask.key);
    ERRAND_REQUIRE(site != nullptr);
    CHECK(site->points == doctest::Approx(40.0f));
    CHECK(!sim.sites().claim(site->deep, error));  // not cleared
    const Entity pawn = sim.things().spawn("Human", site->entrance);
    Colonist who;
    ERRAND_REQUIRE(generateColonist(sim.defs(), 7, false, who, error));
    sim.things().registry().emplace<Colonist>(pawn, std::move(who));
    errandTestHold(sim, sim, pawn, site->entrance, 6, [&] { return site->manned; });
    CHECK(!sim.changeSiteGuards(ask.key, 0.0f));  // they are there
    for (const SiteGuard& g : std::vector<SiteGuard>(site->guardList)) {
        sim.submit(DestroyThingCommand{g.pawn});
    }
    errandTestHold(sim, sim, pawn, site->deep, 30, [&] { return site->cleared; });
    ERRAND_REQUIRE(site->cleared);
    Snapshot shot;
    sim.writeSnapshot(shot);
    ERRAND_REQUIRE(shot.knownPlaces.size() >= 1);
    CHECK(shot.knownPlaces[0].canClaim);
    CHECK(shot.knownPlaces[0].state == KnownPlaceState::Cleared);
    const auto theirs = [&] {
        int n = 0;
        for (const auto [e, thing, pos] : sim.things().registry().view<const Thing, const Position>().each()) {
            const CellPos c = cellOf(pos);
            const bool in = c.x >= site->rect.minX && c.y >= site->rect.minY && c.x < site->rect.minX + site->rect.sizeX && c.y < site->rect.minY + site->rect.sizeY;
            n += in && sim.things().registry().any_of<Unowned, SiteStock, Rigged>(e) && sim.defs().get(thing.def).defName() != "SiteRecord" ? 1 : 0;
        }
        return n;
    };
    CHECK(theirs() > 10);
    const bool grows = sim.fire().autoHome();
    ClaimPlaceCommand claim;
    claim.cell = site->entrance;
    sim.submit(claim);
    sim.step();
    CHECK(site->claimed);
    CHECK(theirs() == 0);
    CHECK(sim.fire().autoHome() == grows);
    CHECK(sim.fire().home(site->deep));
    CHECK(std::any_of(sim.events().begin(), sim.events().end(), [](const Event& e) { return e.type == EventType::SiteClaimed; }));
    CHECK(!sim.sites().claim(site->deep, error));
    sim.writeSnapshot(shot);
    CHECK(shot.knownPlaces[0].state == KnownPlaceState::Claimed);
    SaveLoadResult loaded = loadSim(saveSim(sim), errandTestDefs());
    INFO(loaded.error);
    ERRAND_REQUIRE(loaded.sim != nullptr);
    CHECK(loaded.sim->stateHash() == sim.stateHash());
    CHECK(loaded.sim->siteByKey(ask.key)->claimed);

    // Whoever held it wants it back, but waits while another attack is under way.
    sim.sites().stateForAsks().sites[static_cast<size_t>(site - sim.sites().state().sites.data())].returnAt = sim.time().seconds;
    sim.submit(StartRaidCommand{"Pirate", 200.0f, 0});
    sim.step();
    ERRAND_REQUIRE(sim.homeAttacked());
    const size_t squads = sim.raids().state().squads.size();
    errandTestHold(sim, sim, pawn, site->entrance, 1, [&] { return false; });
    CHECK(site->returnAt > 0);
    CHECK(sim.raids().state().squads.size() == squads);
    for (const Squad& squad : std::vector<Squad>(sim.raids().state().squads)) {
        for (const Entity member : squad.members) {
            sim.submit(DestroyThingCommand{member});
        }
    }
    errandTestHold(sim, sim, pawn, site->entrance, 10, [&] { return site->returnAt == 0; });
    CHECK(site->returnAt == 0);
    CHECK(sim.homeAttacked());
}
