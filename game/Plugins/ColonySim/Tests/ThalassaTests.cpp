// The main story's seventh chapter, "the count of Thalassa" (docs/design/story.md "In the city"): the call, the Count, her mission (a tower,
// one woman in it, the way back with her), and what the city does about somebody who brings company.
#include "ColonySim/Aircraft.h"
#include "ColonySim/CityGround.h"
#include "ColonySim/Colonist.h"
#include "ColonySim/Combat.h"
#include "ColonySim/Commands.h"
#include "ColonySim/Defs.h"
#include "ColonySim/Errands.h"
#include "ColonySim/Events.h"
#include "ColonySim/FastTravel.h"
#include "ColonySim/Fighters.h"
#include "ColonySim/Health.h"
#include "ColonySim/Jobs.h"
#include "ColonySim/Map.h"
#include "ColonySim/OtherMaps.h"
#include "ColonySim/PawnCarry.h"
#include "ColonySim/Quests.h"
#include "ColonySim/Raids.h"
#include "ColonySim/Regions.h"
#include "ColonySim/Riding.h"
#include "ColonySim/Save.h"
#include "ColonySim/Sim.h"
#include "ColonySim/Snapshot.h"
#include "ColonySim/TalkSight.h"
#include "ColonySim/Things.h"
#include "ColonySim/Trade.h"
#include "ColonySim/Water.h"
#include "ColonySim/World.h"

#include <doctest.h>

#include <algorithm>
#include <cmath>
#include <memory>
#include <string>
#include <vector>

using namespace colony;

#define THALASSA_NEED(...)                                      \
    do {                                                        \
        const bool thalassaOk = static_cast<bool>(__VA_ARGS__); \
        CHECK(thalassaOk);                                      \
        if (!thalassaOk) {                                      \
            return;                                             \
        }                                                       \
    } while (0)

namespace {

constexpr const char* kSignature = "Story_Signature";

std::shared_ptr<const DefDatabase> thalassaDefs() {
    static std::shared_ptr<const DefDatabase> defs = [] {
        auto db = std::make_shared<DefDatabase>();
        std::vector<std::string> errors;
        DefDatabase::loadDirectory(COLONY_DATA_DIR, *db, errors);
        return std::shared_ptr<const DefDatabase>(db);
    }();
    return defs;
}

struct ThalassaGame {
    std::unique_ptr<Sim> sim;

    explicit ThalassaGame(int generator = World::kHomeGenerator, bool joined = false) {
        SimSettings settings;
        settings.seed = 42;
        settings.mapSize = joined ? 256 : 64;
        settings.flatMap = true;
        settings.scenario = "Crashlanded";
        settings.world.enabled = true;
        settings.world.generator = generator;
        settings.world.joined = joined;
        settings.flatMap = !joined;
        sim = std::make_unique<Sim>(settings, thalassaDefs());
        run(2);
        std::string error;
        begun = sim->quests().beginStory(kSignature, error);
        run(11);
    }
    bool begun = false;

    void run(int seconds) {
        for (int i = 0; i < seconds; ++i) {
            sim->step();
            for (const Event& e : sim->events()) {
                if (e.type == EventType::StoryScene) {
                    scenes.push_back(e.message);
                    // Each room has a place for the camera: nobody's face is hidden from it.
                    for (const char* const scene : {"palatine", "docks"}) {
                        if (const Sim* there = map(scene); there != nullptr && there->talkStaging().scene == e.message) {
                            CAPTURE(e.message);
                            CHECK(there->talkStaging().unsure == 0);
                        }
                    }
                }
            }
        }
    }
    std::vector<std::string> scenes;  // what was played, in turn
    bool played(const char* name) const { return std::find(scenes.begin(), scenes.end(), name) != scenes.end(); }
    void god(GodModeAction action, const std::string& text = "") {
        GodModeCommand c;
        c.action = action;
        c.recipe = text;
        sim->submit(c);
        run(1);
    }
    void quest(const char* action, const std::string& kind = "") {
        QuestCommand c;
        c.action = action;
        c.kind = kind;
        c.quest = chapter() != nullptr ? chapter()->id : 0;
        sim->submit(c);
        run(1);
    }
    Quest* chapter() {
        for (Quest& q : sim->quests().state().quests) {
            if (q.kind == kSignature) {
                return &q;
            }
        }
        return nullptr;
    }
    // The id of the step under way; "done" after the last.
    std::string step() {
        const Def* def = thalassaDefs()->find("Quests", kSignature);
        const Quest* q = chapter();
        if (q == nullptr || q->state != QuestState::Active) {
            return "done";
        }
        for (size_t i = 0; i < def->count("steps"); ++i) {
            if (i >= q->stepsDone.size() || q->stepsDone[i] == 0) {
                return def->text(("steps." + std::to_string(i) + ".id").c_str());
            }
        }
        return "done";
    }
    void hoursPass(int hours) {
        chapter()->stepAt -= hours * static_cast<int64_t>(kSecondsPerHour);
        run(11);
    }
    bool log(const char* name) const {
        const auto& logs = sim->quests().state().logs;
        return std::any_of(logs.begin(), logs.end(), [&](const FoundLog& l) { return l.name == name; });
    }
    int tile(const char* scene) const { return sim->storyCityTile(scene); }
    Sim* map(const char* scene) { return sim->otherMap(tile(scene)); }
    static Entity person(const Sim& map, const std::string& key) { return map.storyPerson(key); }
    static Entity her(const Sim& map) {
        for (const auto [pawn, who] : map.things().registry().view<const Colonist>().each()) {
            if (who.protagonist) {
                return pawn;
            }
        }
        return kNoEntity;
    }
    // Stands her before somebody, where there is ground for it, and out of their sight for a moment first if they aren't there yet.
    bool before(const char* scene, const char* key) {
        Sim* const there = map(scene);
        const Entity who = there != nullptr ? person(*there, key) : kNoEntity;
        const Entity she = there != nullptr ? her(*there) : kNoEntity;
        if (who == kNoEntity || she == kNoEntity) {
            return false;
        }
        entt::registry& reg = there->things().registry();
        const Position at = reg.get<Position>(who);
        float best = 1e9f;
        CellPos spot;
        for (int dy = -3; dy <= 3; ++dy) {
            for (int dx = -3; dx <= 3; ++dx) {
                const CellPos c{static_cast<int>(std::floor(at.x)) + dx, static_cast<int>(std::floor(at.y)) + dy, at.level};
                const float away = std::hypot(static_cast<float>(c.x) + 0.5f - at.x, static_cast<float>(c.y) + 0.5f - at.y);
                // Whoever comes in from the square has to be able to get to where she stands.
                if (away > 1.0f && away < best && away < kStoryTalkM && there->map().walkable(c) && there->mapRules().regions().canReach(there->city()->arrival, c)) {
                    best = away;
                    spot = c;
                }
            }
        }
        if (best > kStoryTalkM) {
            return false;
        }
        reg.get<Position>(she).x = static_cast<float>(spot.x) + 0.5f;
        reg.get<Position>(she).y = static_cast<float>(spot.y) + 0.5f;
        reg.get<Position>(she).level = spot.level;
        return true;
    }
    // Speaks to somebody the way the player does: F at them. False if it wasn't taken.
    bool speak(const char* scene, const char* key) {
        if (!before(scene, key)) {
            return false;
        }
        Sim* const there = map(scene);
        const Entity who = person(*there, key);
        const Entity she = her(*there);
        const HandsOnPlan plan = there->jobs().planHandsOn(she, who, CellPos{});
        INFO(plan.error);
        CHECK(plan.ok());
        HandsOnCommand c;
        c.pawn = she;
        c.thing = who;
        there->submit(c);
        run(12);
        return plan.ok();
    }
    void go(const char* scene) {
        god(GodModeAction::Travel, std::to_string(tile(scene)));
        run(16);
    }
    // To the counter of the petition hall.
    void toTheCounter() {
        god(GodModeAction::SafeOn);
        hoursPass(10);
        quest("advanceStep");
        run(11);
        go("palatine");
        run(16);
    }
};

// Somebody of the colony beside her, as if they had come along.
Entity thalassaFriend(Sim& map, Entity she) {
    const Position at = map.things().registry().get<Position>(she);
    for (int d = 1; d < 6; ++d) {
        const CellPos c{static_cast<int>(at.x) + d, static_cast<int>(at.y), at.level};
        if (map.map().walkable(c)) {
            const Entity made = map.things().spawn("Human", c);
            (void)map.things().registry().get_or_emplace<Colonist>(made);
            map.jobs().addWorker(made, {}, false);
            return made;
        }
    }
    return kNoEntity;
}

}  // namespace

TEST_CASE("thalassa: a night's rest, the call, and a registrar who sends her on") {
    ThalassaGame game;
    THALASSA_NEED(game.begun);
    CHECK(game.step() == "wait");
    game.run(600);
    CHECK(game.step() == "wait");  // hours, not at once
    game.hoursPass(10);
    CHECK(game.step() == "call");
    CHECK_FALSE(game.log("Call_Stranger_5"));
    game.quest("advanceStep");
    game.run(11);
    CHECK(game.step() == "palace");
    CHECK(game.log("Call_Stranger_5"));
    THALASSA_NEED(game.tile("palatine") >= 0);
    CHECK(game.tile("docks") >= 0);
    CHECK(game.tile("docks") != game.tile("palatine"));
    game.god(GodModeAction::SafeOn);
    game.go("palatine");
    game.run(16);
    CHECK(game.step() == "clerk");
    Sim* const city = game.map("palatine");
    THALASSA_NEED(city != nullptr);
    for (const char* const key : {"hobday", "malpas", "count"}) {
        CAPTURE(key);
        const Entity who = ThalassaGame::person(*city, key);
        THALASSA_NEED(who != kNoEntity);
        CrowdPlace place;
        CHECK(city->storyPlace(key, place));
        CHECK(city->map().roof(place.cell) != Roof::None);  // each in the room made for them, not out on the square
        CHECK(cellOf(city->things().registry().get<Position>(who)) == place.cell);
        CHECK(game.before("palatine", key));
    }
    const Colonist& count = city->things().registry().get<Colonist>(ThalassaGame::person(*city, "count"));
    CHECK(count.female);
    CHECK(count.age == 61);
    CHECK(count.lastName == "Drummond");

    // Only who the step is about has anything to say, and F on them says so.
    THALASSA_NEED(game.before("palatine", "count"));
    CHECK_FALSE(city->jobs().planHandsOn(ThalassaGame::her(*city), ThalassaGame::person(*city, "count"), CellPos{}).ok());
    Snapshot shown;
    city->writeSnapshot(shown);
    int waits = 0;
    for (const ThingView& v : shown.things) {
        waits += v.storyWaits ? 1 : 0;
    }
    CHECK(waits == 1);
    CHECK(game.speak("palatine", "hobday"));
    CHECK(game.step() == "briefing");
    CHECK(game.log("Thalassa_Clerk"));

    // The colony's snapshot says where to go, and that it is hard and for one.
    game.sim->writeSnapshot(shown);
    const auto view = std::find_if(shown.quests.begin(), shown.quests.end(), [](const QuestView& q) { return q.kind == kSignature; });
    THALASSA_NEED(view != shown.quests.end());
    CHECK(view->partyMost == 1);
    CHECK(view->effort >= 4);
    CHECK(view->advice.find("level") != std::string::npos);
    CHECK(view->sitePlaced);
    CHECK(view->siteTile == game.tile("palatine"));
    CHECK_FALSE(view->siteHome);

    // A save in the middle of it, people and all.
    const SaveLoadResult loaded = loadSim(saveSim(*game.sim), thalassaDefs());
    INFO(loaded.error);
    THALASSA_NEED(loaded.sim != nullptr);
    CHECK(loaded.sim->stateHash() == game.sim->stateHash());
    const Sim* const again = loaded.sim->otherMap(game.tile("palatine"));
    THALASSA_NEED(again != nullptr);
    CHECK(ThalassaGame::person(*again, "count") != kNoEntity);
}

namespace {

// Everybody of the other side on that map.
std::vector<Entity> thalassaFoes(Sim& map, bool onlyUp = true) {
    std::vector<Entity> out;
    const FactionId side = map.raids().factionId("Regency");
    for (const auto [e, f] : map.things().registry().view<const Fighter>().each()) {
        (void)f;
        if (map.fighters().factionOf(e) == side && !(onlyUp && map.health().incapacitated(e))) {
            out.push_back(e);
        }
    }
    std::sort(out.begin(), out.end());
    return out;
}

bool thalassaBare(const entt::registry& reg, Entity who) {
    const Gear* const gear = reg.try_get<Gear>(who);
    return gear == nullptr || (gear->apparel.empty() && gear->weapon == kNoEntity);
}

void thalassaClear(Sim& map) {
    for (const Entity e : thalassaFoes(map, false)) {
        map.raids().leaveMap(e);
    }
}

void thalassaPut(Sim& map, Entity who, float x, float y, int level) {
    Position& at = map.things().registry().get<Position>(who);
    at.x = x;
    at.y = y;
    at.level = level;
}

}  // namespace

TEST_CASE("thalassa: the Count's mission, from her desk to the tower and back") {
    ThalassaGame game;
    THALASSA_NEED(game.begun);
    std::vector<std::string> kept;  // what one can go back to
    game.sim->setSaveKeeper([&](const Sim&, const std::string& text) { kept.push_back(text); });
    game.toTheCounter();
    THALASSA_NEED(game.speak("palatine", "hobday"));
    THALASSA_NEED(game.speak("palatine", "count"));
    THALASSA_NEED(game.step() == "tower");
    CHECK(game.played("Thalassa_Briefing"));

    // The tower: real storeys with armed people on each, at ease; the woman on the top one; the car at the kerb.
    game.go("lanterns");
    game.run(40);
    THALASSA_NEED(game.step() == "find");
    Sim* const tower = game.map("lanterns");
    THALASSA_NEED(tower != nullptr);
    entt::registry& reg = tower->things().registry();
    int on[4] = {0, 0, 0, 0};
    for (const Entity e : thalassaFoes(*tower)) {
        const int level = reg.get<Position>(e).level;
        THALASSA_NEED(level >= 0);
        THALASSA_NEED(level < 4);
        ++on[level];
        CHECK(reg.get<Gear>(e).weapon != kNoEntity);
    }
    for (const int n : on) {
        CHECK(n >= 5);
    }
    const Entity wren = ThalassaGame::person(*tower, "wren");
    THALASSA_NEED(wren != kNoEntity);
    CHECK(reg.get<Position>(wren).level == 3);
    CHECK(reg.get<Gear>(wren).apparel.size() == 3);
    CHECK(tower->mapRules().regions().canReach(tower->city()->arrival, cellOf(reg.get<Position>(wren))));
    uint32_t car = 0;
    for (const Aircraft& a : tower->aircraft().all()) {
        car = a.defName.empty() && thalassaDefs()->get(a.def).defName() == "Vehicle_Getaway" ? a.id : car;
    }
    THALASSA_NEED(car != 0);
    game.run(300);
    CHECK_FALSE(tower->health().incapacitated(wren));  // her own people leave her be
    CHECK(thalassaFoes(*tower).size() == static_cast<size_t>(on[0] + on[1] + on[2] + on[3]));

    // No word with her while a guard stands in the room.
    Entity she = ThalassaGame::her(*tower);
    THALASSA_NEED(she != kNoEntity);
    const Position hers = reg.get<Position>(wren);
    CHECK(game.before("lanterns", "wren"));
    const Entity guard = thalassaFoes(*tower).front();
    thalassaPut(*tower, guard, hers.x - 1.0f, hers.y + 1.0f, 3);
    CHECK_FALSE(tower->jobs().planHandsOn(she, wren, CellPos{}).ok());
    thalassaClear(*tower);
    THALASSA_NEED(game.speak("lanterns", "wren"));
    CHECK(game.played("Thalassa_Wren"));
    THALASSA_NEED(game.step() == "seize");

    // Tied and searched: her clothes are the player's, and she lies there awake.
    const size_t had = reg.get_or_emplace<Gear>(she).inventory.size();
    THALASSA_NEED(game.speak("lanterns", "wren"));
    game.run(30);
    CHECK(game.step() == "carry");
    THALASSA_NEED(reg.valid(wren));
    CHECK(thalassaBare(reg, wren));
    CHECK(reg.get<Gear>(she).inventory.size() == had + 3);
    CHECK(tower->health().incapacitated(wren));
    CHECK_FALSE(reg.get<Health>(wren).dead);

    // On her back, and nobody comes at once; then they do, and after the player.
    thalassaPut(*tower, she, hers.x + 0.8f, hers.y, 3);
    tower->submit(CarryPawnCommand{she, wren, false});
    game.run(60);
    CHECK(tower->pawnCarrier().carrying(she) == wren);
    CHECK(thalassaFoes(*tower).empty());
    {  // the game can be saved with her on it
        const SaveLoadResult loaded = loadSim(saveSim(*game.sim), thalassaDefs());
        INFO(loaded.error);
        THALASSA_NEED(loaded.sim != nullptr);
        CHECK(loaded.sim->stateHash() == game.sim->stateHash());
    }
    game.run(450);
    const std::vector<Entity> first = thalassaFoes(*tower);
    CHECK(first.size() >= 3);
    const auto nearest = [&] {
        float least = 1.0e9f;
        const Position at = reg.get<Position>(she);
        for (const Entity e : thalassaFoes(*tower)) {
            least = std::min(least, std::hypot(reg.get<Position>(e).x - at.x, reg.get<Position>(e).y - at.y));
        }
        return least;
    };
    const float far = nearest();
    CHECK(far > 20.0f);
    int top = 0;
    for (int i = 0; i < 90 && top < 2; ++i) {  // in at the door and up every stair
        game.run(30);
        for (const Entity e : thalassaFoes(*tower)) {
            top = std::max(top, reg.get<Position>(e).level);
        }
    }
    CHECK(top >= 2);
    thalassaClear(*tower);

    // Down in the street: into the car with her, then the wheel.
    const Aircraft* truck = tower->aircraft().find(car);
    THALASSA_NEED(truck != nullptr);
    thalassaPut(*tower, she, truck->x + 2.6f, truck->y, 0);
    game.run(2);
    RideCommand ride;
    ride.pawn = she;
    ride.craft = car;
    tower->submit(ride);
    game.run(60);
    THALASSA_NEED(reg.all_of<Rider>(wren));
    CHECK(reg.get<Rider>(wren).seat == 1);
    CHECK_FALSE(tower->health().incapacitated(wren));
    CHECK(game.step() == "drive");
    THALASSA_NEED(reg.all_of<Rider>(she));
    CHECK(reg.get<Rider>(she).seat == 0);

    // They come after her on wheels.
    game.run(900);
    int drivers = 0;
    for (const auto [e, r] : reg.view<const Rider>().each()) {
        drivers += r.craft != car && r.seat == 0 && tower->fighters().factionOf(e) == tower->raids().factionId("Regency") ? 1 : 0;
    }
    CHECK(drivers >= 1);  // one may have driven into something by now
    CHECK(thalassaFoes(*tower).size() >= 2);
    const float began = nearest();
    game.run(600);
    CHECK((nearest() < began || nearest() < 40.0f));
    CHECK(reg.all_of<Rider>(wren));  // she stays where she was put
    // Thrown out of it she lies tied again.
    tower->riding().throwOff(wren);
    game.run(20);
    CHECK(tower->health().incapacitated(wren));

    // This test's world has no road from tile to tile: the rest is in the test of the whole drive.
    game.go("palatine");
    game.run(200);
    CHECK(game.played("Thalassa_Verdict"));
    CHECK(game.step() == "done");
    CHECK(game.chapter()->state == QuestState::Completed);
    Sim* const city = game.map("palatine");
    THALASSA_NEED(city != nullptr);
    const Entity captive = ThalassaGame::person(*city, "captive");
    THALASSA_NEED(captive != kNoEntity);
    CHECK(thalassaBare(city->things().registry(), captive));
    CHECK(city->things().registry().get<Colonist>(captive).lastName == "Kessock");
    CHECK_FALSE(city->health().incapacitated(captive));
    she = ThalassaGame::her(*city);
    int punk = 0;
    for (const Entity item : city->things().registry().get<Gear>(she).inventory) {
        punk += thalassaDefs()->get(city->things().registry().get<Thing>(item).def).defName().rfind("Apparel_Punk", 0) == 0 ? 1 : 0;
    }
    CHECK(punk == 3);  // hers to keep
    for (const char* const text : {"before the tower", "after the capture", "before the chase"}) {
        CAPTURE(text);
        CHECK(std::count(kept.begin(), kept.end(), std::string(text)) == 1);
    }
}

namespace {

// The tiles from one to the other, each beside the last.
std::vector<int> thalassaWay(const World& world, int from, int to) {
    std::vector<std::pair<int, int>> seen{{from, -1}};  // tile, where in this list it was come to from
    for (size_t i = 0; i < seen.size() && i < 4000; ++i) {
        if (seen[i].first == to) {
            std::vector<int> way;
            for (int k = static_cast<int>(i); k >= 0; k = seen[static_cast<size_t>(k)].second) {
                way.insert(way.begin(), seen[static_cast<size_t>(k)].first);
            }
            return way;
        }
        for (int dir = 0; dir < 8; ++dir) {
            const int next = world.neighbour(seen[i].first, dir);
            if (World::kNeighbourDx[dir] * World::kNeighbourDy[dir] == 0 && next >= 0 && std::none_of(seen.begin(), seen.end(), [&](const auto& s) { return s.first == next; })) {
                seen.emplace_back(next, static_cast<int>(i));
            }
        }
    }
    return {};
}

bool thalassaLane(const Map& map, float x, float y, int dx, int dy, int from, int to) {
    for (int a = from; a <= to; ++a) {
        if (!swimmerFitsAt(map, x + static_cast<float>(dx * a), y + static_cast<float>(dy * a), 1.3f, 0)) {
            return false;
        }
    }
    return true;
}

void thalassaSet(Sim& map, uint32_t car, float x, float y, float yaw) {
    Aircraft* const a = const_cast<Aircraft*>(map.aircraft().find(car));
    a->x = x;
    a->y = y;
    a->z = map.map().heightAt(x, y);
    a->yaw = yaw;
    a->vx = a->vy = a->vz = 0.0f;
}

// Sets the car she drives down before the line to the next tile, where the way is clear on both sides, and drives it over.
bool thalassaDriveOver(ThalassaGame& game, int from, int to) {
    Sim* const here = game.sim->otherMap(from);
    int ax = 0, ay = 0, bx = 0, by = 0, size = 0, side = 0;
    if (here == nullptr || !game.sim->tilePlace(from, ax, ay, size) || !game.sim->tilePlace(to, bx, by, side)) {
        return false;
    }
    const Entity she = ThalassaGame::her(*here);
    const Aircraft* const ridden = she != kNoEntity ? here->aircraft().ridden(she) : nullptr;
    if (ridden == nullptr) {
        return false;
    }
    const uint32_t car = ridden->id;
    const int dx = bx >= ax + size ? 1 : (bx + side <= ax ? -1 : 0);
    const int dy = dx != 0 ? 0 : (by >= ay + size ? 1 : -1);
    const int low = dx != 0 ? std::max(ay, by) - ay : std::max(ax, bx) - ax;
    const int high = dx != 0 ? std::min(ay + size, by + side) - ay : std::min(ax + size, bx + side) - ax;
    for (int k = low + 20; k < high - 20; ++k) {
        const float edge = dx > 0 || dy > 0 ? static_cast<float>(size) : 0.0f;
        const float x = dx != 0 ? edge : static_cast<float>(k) + 0.5f;
        const float y = dx != 0 ? static_cast<float>(k) + 0.5f : edge;
        if (!thalassaLane(here->map(), x, y, dx, dy, -18, -2)) {
            continue;
        }
        thalassaSet(*here, car, x - 16.0f * static_cast<float>(dx), y - 16.0f * static_cast<float>(dy), std::atan2(static_cast<float>(dy), static_cast<float>(dx)));
        for (int i = 0; i < 60 && game.sim->otherMap(to) == nullptr; ++i) {
            game.run(1);
        }
        const Sim* const there = game.sim->otherMap(to);
        if (there == nullptr || !thalassaLane(there->map(), x + static_cast<float>(ax - bx), y + static_cast<float>(ay - by), dx, dy, 2, 18)) {
            continue;
        }
        for (int i = 0; i < 300; ++i) {
            PilotCommand p;
            p.pawn = she;
            p.fx = static_cast<float>(dx) * 0.8f;
            p.fy = static_cast<float>(dy) * 0.8f;
            here->submit(p);
            game.run(1);
            if (ThalassaGame::her(*there) != kNoEntity) {
                return true;
            }
        }
        return false;
    }
    return false;
}

}  // namespace

TEST_CASE("thalassa: the drive back through the joined city, hunted, and the Count's door") {
    ThalassaGame game(World::kHomeGenerator, true);
    THALASSA_NEED(game.begun);
    game.god(GodModeAction::SafeOn);
    for (int i = 0; i < 12 && game.step() != "tower"; ++i) {
        game.quest("advanceStep");
    }
    THALASSA_NEED(game.step() == "tower");
    game.go("lanterns");
    game.run(40);
    THALASSA_NEED(game.step() == "find");
    Sim* const tower = game.map("lanterns");
    THALASSA_NEED(tower != nullptr);
    thalassaClear(*tower);
    THALASSA_NEED(game.speak("lanterns", "wren"));
    THALASSA_NEED(game.speak("lanterns", "wren"));
    game.run(30);
    THALASSA_NEED(game.step() == "carry");
    entt::registry& reg = tower->things().registry();
    const Entity she = ThalassaGame::her(*tower);
    const Entity wren = ThalassaGame::person(*tower, "wren");
    uint32_t car = 0;
    for (const Aircraft& a : tower->aircraft().all()) {
        car = thalassaDefs()->get(a.def).defName() == "Vehicle_Getaway" ? a.id : car;
    }
    THALASSA_NEED(car != 0);
    reg.get<Position>(she) = reg.get<Position>(wren);
    tower->submit(CarryPawnCommand{she, wren, false});
    game.run(60);
    THALASSA_NEED(tower->pawnCarrier().carrying(she) == wren);
    thalassaPut(*tower, she, tower->aircraft().find(car)->x + 2.6f, tower->aircraft().find(car)->y, 0);
    game.run(2);
    RideCommand ride;
    ride.pawn = she;
    ride.craft = car;
    tower->submit(ride);
    game.run(60);
    THALASSA_NEED(game.step() == "drive");
    THALASSA_NEED(tower->aircraft().ridden(she) != nullptr);

    // From tile to tile, she and her prisoner in the one car, and somebody after them on the way.
    const std::vector<int> way = thalassaWay(*game.sim->world(), game.tile("lanterns"), game.tile("palatine"));
    THALASSA_NEED(way.size() >= 2);
    int hunted = 0;
    for (size_t i = 1; i < way.size(); ++i) {
        CAPTURE(i);
        game.run(i == 1 ? 260 : i == 2 ? 120 : 20);
        Sim* const last = game.sim->otherMap(way[i - 1]);
        THALASSA_NEED(last != nullptr);
        for (const auto [e, r] : last->things().registry().view<const Rider>().each()) {
            hunted += r.craft != 0 && r.seat == 0 && last->fighters().factionOf(e) == last->raids().factionId("Regency") ? 1 : 0;
        }
        THALASSA_NEED(thalassaDriveOver(game, way[i - 1], way[i]));
        const Sim& next = *game.sim->otherMap(way[i]);
        const Entity with = ThalassaGame::person(next, "wren");
        THALASSA_NEED(with != kNoEntity);
        CHECK(next.things().registry().all_of<Rider>(with));
        CHECK_FALSE(next.health().incapacitated(with));
        CHECK(next.things().registry().get<StoryPerson>(with).bound);
    }
    CHECK(hunted >= 1);
    CHECK(game.step() == "drive");  // over the line isn't at the door

    // At the Count's door: nothing while it still rolls up out of reach, then the scene in the street and the one inside.
    Sim* const city = game.map("palatine");
    CellPos kerb;
    THALASSA_NEED(city->storyKerb("malpas", kerb));
    const Entity home = ThalassaGame::her(*city);
    thalassaSet(*city, city->aircraft().ridden(home)->id, static_cast<float>(kerb.x) + 0.5f, static_cast<float>(kerb.y) + 0.5f, 0.0f);
    game.run(40);
    CHECK(game.played("Thalassa_Arrival"));
    CHECK(game.step() == "verdict");
    CHECK(thalassaFoes(*city).empty());
    game.run(200);
    CHECK(game.played("Thalassa_Verdict"));
    CHECK(game.step() == "done");
    CHECK(game.chapter()->state == QuestState::Completed);
}

TEST_CASE("thalassa: who comes with company is told, then shot at, and only the dead cost anything") {
    ThalassaGame game;
    THALASSA_NEED(game.begun);
    game.toTheCounter();
    Sim* const city = game.map("palatine");
    THALASSA_NEED(city != nullptr);
    const Entity she = ThalassaGame::her(*city);
    THALASSA_NEED(she != kNoEntity);
    game.run(200);
    CHECK_FALSE(game.log("Thalassa_Warning"));  // alone: nobody minds
    const Entity other = thalassaFriend(*city, she);
    THALASSA_NEED(other != kNoEntity);
    std::string error;
    CHECK((city->fighters().factionOf(other) == kPlayerFaction || city->fighters().setFaction(other, kPlayerFaction, error)));
    // The travel panel says it beforehand, of every point in the city: only to her who has somebody of her party with her.
    const auto warned = [&] {
        int points = 0;
        int words = 0;
        for (const TravelPoint& p : game.sim->fastTravel().points) {
            if (p.tile >= 0 && cityDistrictAt(*game.sim->world(), *thalassaDefs(), p.tile).any()) {
                ++points;
                words += game.sim->fastTravelWarning(p.id).empty() ? 0 : 1;
            }
        }
        CHECK(points > 0);
        return points > 0 && words == points;
    };
    CHECK_FALSE(warned());
    PartyCommand join;
    join.action = PartyAction::Join;
    join.pawns = {other};
    join.map = game.tile("palatine");
    game.sim->submit(join);
    game.run(31);
    CHECK(warned());
    CHECK(game.log("Thalassa_Warning"));
    CHECK_FALSE(city->trade().hostile("Concord"));
    game.run(600);
    CHECK_FALSE(city->trade().hostile("Concord"));  // time to send them out
    game.run(360);
    CHECK(game.log("Thalassa_Shooting"));
    CHECK(city->trade().hostile("Concord"));
    CHECK_FALSE(game.sim->trade().hostile("Concord"));  // on that map only
    CHECK(game.sim->trade().goodwill("Concord") == doctest::Approx(0.0f));

    // One of theirs dies: one point. Another: one more.
    int killed = 0;
    std::vector<Entity> theirs;
    for (const auto [e, v] : city->things().registry().view<const Visitor>().each()) {
        (void)v;
        if (city->trade().factionOf(e) == "Concord" && !city->things().registry().all_of<StoryPerson>(e) && !city->things().registry().get<Health>(e).dead) {
            theirs.push_back(e);
        }
    }
    std::sort(theirs.begin(), theirs.end());
    THALASSA_NEED(theirs.size() >= 2);
    for (size_t i = 0; i < 2; ++i) {
        for (int hits = 0; hits < 40 && !city->things().registry().get<Health>(theirs[i]).dead; ++hits) {
            city->submit(DamagePawnCommand{theirs[i], "Bullet", 60.0f, -1});
            game.run(1);
        }
        CHECK(city->things().registry().get<Health>(theirs[i]).dead);
        ++killed;
        CHECK(game.sim->trade().goodwill("Concord") == doctest::Approx(static_cast<float>(-killed)));
    }
    // The story's own people take no harm, and say nothing meanwhile.
    CHECK_FALSE(city->health().incapacitated(ThalassaGame::person(*city, "hobday")));

    // The company leaves: after a while it is over, and the registrar has a counter again.
    city->things().destroy(other);
    game.run(930);
    CHECK_FALSE(city->trade().hostile("Concord"));
    CHECK(game.log("Thalassa_Peace"));
    CHECK(game.speak("palatine", "hobday"));
    CHECK(game.step() == "briefing");
}

TEST_CASE("thalassa: only the chapter minds company, and a world without the city has no such chapter") {
    {
        ThalassaGame game;
        THALASSA_NEED(game.begun);
        CHECK(game.sim->companyWarning(game.tile("palatine")) != "");
        CHECK(game.sim->companyWarning(game.sim->world()->startTile()).empty());
        // Told by the travel panel: the words aren't said again when she gets there.
        game.sim->companyTold();
        CHECK(game.sim->quests().note(*game.chapter(), "company") == "told");
        game.chapter()->state = QuestState::Completed;
        CHECK(game.sim->companyWarning(game.tile("palatine")).empty());
        // Nobody can go there by fast travel who hasn't been there.
        for (const TravelPoint& p : game.sim->fastTravel().points) {
            CHECK_FALSE(cityDistrictAt(*game.sim->world(), *thalassaDefs(), p.tile).any());
        }
    }
    SimSettings settings;
    settings.seed = 42;
    settings.mapSize = 64;
    settings.flatMap = true;
    settings.scenario = "Crashlanded";
    Sim bare(settings, thalassaDefs());
    bare.step();
    std::string error;
    CHECK(bare.quests().beginStory("Story_OpenEye", error));
    QuestCommand over;
    over.action = "advanceStory";
    bare.submit(over);
    for (int i = 0; i < 40; ++i) {
        bare.step();
    }
    const auto& quests = bare.quests().state().quests;
    CHECK(std::none_of(quests.begin(), quests.end(), [](const Quest& q) { return q.kind == kSignature; }));
}

TEST_CASE("thalassa: a chapter that isn't finished never begins by itself") {
    SimSettings settings;
    settings.seed = 42;
    settings.mapSize = 64;
    settings.flatMap = true;
    settings.scenario = "Crashlanded";
    settings.world.enabled = true;
    settings.world.generator = World::kHomeGenerator;
    Sim sim(settings, thalassaDefs());
    sim.step();
    std::string error;
    CHECK(sim.quests().beginStory("Story_OpenEye", error));
    QuestCommand over;
    over.action = "advanceStory";
    sim.submit(over);
    for (int i = 0; i < 40; ++i) {
        sim.step();
    }
    CHECK(sim.quests().storyDone("Story_OpenEye"));
    const auto& quests = sim.quests().state().quests;
    const bool begun = std::any_of(quests.begin(), quests.end(), [](const Quest& q) { return q.kind == kSignature; });
    CHECK(begun != thalassaDefs()->find("Quests", kSignature)->flag("held"));
}
