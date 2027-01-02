#include "ColonySim/Apparel.h"
#include "ColonySim/Bound.h"
#include "ColonySim/Captives.h"
#include "ColonySim/Colonist.h"
#include "ColonySim/Commands.h"
#include "ColonySim/Defs.h"
#include "ColonySim/Errands.h"
#include "ColonySim/Fighters.h"
#include "ColonySim/Health.h"
#include "ColonySim/Jobs.h"
#include "ColonySim/Map.h"
#include "ColonySim/Movement.h"
#include "ColonySim/Newcomers.h"
#include "ColonySim/Prisoners.h"
#include "ColonySim/Rooms.h"
#include "ColonySim/Save.h"
#include "ColonySim/Sim.h"
#include "ColonySim/Snapshot.h"
#include "ColonySim/Things.h"
#include "ColonySim/Trade.h"
#include "ColonySim/Raids.h"

#include <doctest.h>

#include <algorithm>
#include <cmath>
#include <map>
#include <memory>
#include <string>
#include <vector>

using namespace colony;

// Who is held and in what (docs/design/captives.md). Exceptions are off, so a failed need leaves the test.
#define CAPTIVE_REQUIRE(...)   \
    do {                       \
        CHECK((__VA_ARGS__));  \
        if (!(__VA_ARGS__)) {  \
            return;            \
        }                      \
    } while (0)

namespace {

std::shared_ptr<const DefDatabase> captiveDefs() {
    static const std::shared_ptr<const DefDatabase> defs = [] {
        auto db = std::make_shared<DefDatabase>();
        std::vector<std::string> errors;
        DefDatabase::loadDirectory(COLONY_DATA_DIR, *db, errors);
        return std::shared_ptr<const DefDatabase>(db);
    }();
    return defs;
}

Entity captivePerson(Sim& sim, CellPos cell, FactionId faction) {
    const Entity pawn = sim.things().spawn("Human", cell);
    sim.jobs().addWorker(pawn);
    std::string error;
    sim.fighters().setFaction(pawn, faction, error);
    (void)sim.things().registry().get_or_emplace<Colonist>(pawn);
    (void)sim.things().registry().get_or_emplace<PawnLooks>(pawn);  // somebody the game can draw a motion on
    return pawn;
}

const ThingView* captiveView(Sim& sim, Snapshot& shot, Entity pawn) {
    sim.writeSnapshot(shot);
    return shot.find(pawn);
}

// A body of this size standing up, arms hanging or flung wide, in metres.
pairfit::Body captiveBody(double size, double armsOut) {
    pairfit::Body b;
    b.size = size;
    b.pelvis = {0.0, 0.0, 0.95 * size};
    b.chest = {0.0, 0.0, 1.25 * size};
    b.neck = {0.0, 0.0, 1.48 * size};
    b.head = {0.0, 0.0, 1.58 * size};
    b.front = {1.0, 0.0, 0.0};
    for (int s = 0; s < 2; ++s) {
        const double side = (s == 1 ? -1.0 : 1.0) * size;
        b.shoulder[s] = {0.0, 0.18 * side, 1.43 * size};
        b.elbow[s] = {0.0, (0.18 + 0.28 * armsOut) * side, (1.43 - 0.28 * (1.0 - armsOut)) * size};
        b.wrist[s] = {0.03 * size, (0.18 + 0.53 * armsOut) * side, (1.43 - 0.53 * (1.0 - armsOut)) * size};
        b.knuckle[s] = {0.04 * size, (0.18 + 0.62 * armsOut) * side, (1.43 - 0.62 * (1.0 - armsOut)) * size};
        b.hip[s] = {0.0, 0.09 * side, 0.92 * size};
        b.knee[s] = {0.02 * size, 0.10 * side, 0.50 * size};
    }
    return b;
}

double captiveApart(const arm::V3& a, const arm::V3& b) { return arm::length(arm::sub(a, b)); }

// A colony that passing slavers with at least two people on the chain have come to.
std::unique_ptr<Sim> captiveCaravan(std::vector<Entity>& line) {
    const std::shared_ptr<const DefDatabase> defs = captiveDefs();
    std::unique_ptr<Sim> sim;
    for (uint64_t seed = 12; seed < 24 && line.size() < 2; ++seed) {
        line.clear();
        SimSettings s;
        s.seed = seed;
        s.mapSize = 96;
        s.scenario = "Crashlanded";
        sim = std::make_unique<Sim>(s, defs);
        sim->submit(SetNarratorCommand{"", ""});
        sim->step();
        uint32_t id = 0;
        std::string error;
        if (!sim->newcomers().come("Newcomer_Slavers", id, error) || sim->trade().state().visits.empty()) {
            continue;
        }
        for (const Entity member : sim->trade().state().visits[0].members) {
            const Visitor* v = sim->things().registry().try_get<Visitor>(member);
            if (v != nullptr && v->role == VisitorRole::Slave) {
                line.push_back(member);
            }
        }
    }
    return sim;
}

}  // namespace

TEST_CASE("captives: wrists and ankles are never further apart than what holds them, whatever the clip and the size") {
    const bound::Lengths lengths;
    for (const double size : {0.6, 0.75, 1.0, 1.25, 2.4}) {
        for (const double arms : {0.0, 0.5, 1.0}) {
            const pairfit::Body body = captiveBody(size, arms);
            bound::Feet feet;
            for (int s = 0; s < 2; ++s) {
                feet.ankle[s] = {(s == 1 ? 0.45 : -0.35) * size, (s == 1 ? -0.1 : 0.1) * size, (s == 1 ? 0.2 : 0.08) * size};
            }
            for (const bound::Wrists wrists : {bound::Wrists::Front, bound::Wrists::Behind}) {
                for (const bool rope : {false, true}) {
                    bound::Holds holds;
                    holds.wrists = wrists;
                    holds.ankles = true;
                    holds.rope = rope;
                    const bound::Pose pose = bound::solve(body, feet, holds, nullptr, arm::V3{0.0, 0.0, 1.0}, 1.0);
                    INFO(bound::wristsName(wrists) << " size " << size << " arms " << arms << " rope " << rope);
                    CHECK(captiveApart(pose.wrist[0].at, pose.wrist[1].at) <= (rope ? lengths.wristsTied : lengths.wrists) * size + 0.03 * size);
                    CHECK(captiveApart(pose.ankle[0].at, pose.ankle[1].at) <= lengths.ankles * size + 1.0e-6);
                    // The foot on the ground stays; the one in the air gives way.
                    CHECK(captiveApart(pose.ankle[0].at, feet.ankle[0]) < 0.01 * size);
                    const double ahead = 0.5 * (pose.wrist[0].at.x + pose.wrist[1].at.x);
                    CHECK((wrists == bound::Wrists::Front ? ahead > 0.0 : ahead < 0.0));
                }
            }
            // Let go by halves: nothing of it is left at the end, and the weight runs evenly.
            bound::Holds cuffed;
            cuffed.wrists = bound::Wrists::Front;
            CHECK(bound::solve(body, feet, cuffed, nullptr, arm::V3{0.0, 0.0, 1.0}, 0.5).wrist[0].weight == doctest::Approx(0.5));
            CHECK(bound::solve(body, feet, cuffed, nullptr, arm::V3{0.0, 0.0, 1.0}, 0.0).wrist[0].weight == 0.0);
        }
        CHECK(bound::chainWalkSpeed(size) > 0.3);
        CHECK(bound::chainWalkSpeed(size) < 1.2);
    }
}

TEST_CASE("captives: people for sale are grown, have nothing on, wear irons, and dress themselves once they are bought") {
    auto sim = std::make_unique<Sim>(SimSettings{7, 64, 0, 0, true}, captiveDefs());
    sim->setOutdoorOverride(21.0f);  // in real cold they get something warm, like anybody the game brings in
    SlaveMarketSpots spots;
    spots.dealer = CellPos{30, 30, 0};
    spots.guards = {CellPos{26, 30, 0}};
    for (int i = 0; i < 6; ++i) {
        spots.stalls.push_back(CellPos{24 + 2 * i, 34, 0});
    }
    sim->trade().setMarketSpots(spots);
    uint32_t id = 0;
    std::string error;
    const bool open = sim->trade().startSlaveMarket("Concord", id, error);
    CAPTIVE_REQUIRE(open);
    sim->step();
    const Visit* visit = sim->trade().find(id);
    CAPTIVE_REQUIRE(visit != nullptr);
    const std::vector<Entity> people = sim->trade().peopleForSale(*visit);
    CAPTIVE_REQUIRE(people.size() == 6);
    const entt::registry& reg = sim->things().registry();
    Snapshot shot;
    for (const Entity pawn : people) {
        CHECK(sim->apparel().worn(pawn).empty());
        const Colonist* who = reg.try_get<Colonist>(pawn);
        CAPTIVE_REQUIRE(who != nullptr);
        CHECK(who->age >= kAdultAge);
        const HeldPawn* held = sim->captives().held(pawn);
        CAPTIVE_REQUIRE(held != nullptr);
        CHECK(held->as == HeldAs::ForSale);
        CHECK(held->holds.wrists != bound::Wrists::Free);
        CHECK(held->holds.ankles);
        CHECK(held->holds.collar);
        CHECK(held->ahead == kNoEntity);
        const ThingView* view = captiveView(*sim, shot, pawn);
        CAPTIVE_REQUIRE(view != nullptr);
        CHECK(view->bound.any());
        CHECK(view->motion >= 0);
    }
    CHECK(sim->captives().held(visit->trader) == nullptr);

    const Entity buyer = captivePerson(*sim, CellPos{30, 26, 0}, kPlayerFaction);
    for (int i = 0; i < 20; ++i) {
        sim->things().spawn("Silver", CellPos{20 + i, 22, 0}, 500);
    }
    for (int i = 0; i < 2; ++i) {  // the buyer has nothing on either
        sim->things().spawn("Apparel_TShirt", CellPos{28, 37 + i, 0});
        sim->things().spawn("Apparel_Pants", CellPos{29, 37 + i, 0});
    }
    sim->jobs().zones().createStockpile(CellRect{27, 37, 4, 3, 0});  // the colony takes its clothes from its stores
    const Entity bought = people.front();
    sim->submit(TradePersonCommand{id, buyer, bought, true});
    sim->step();
    CAPTIVE_REQUIRE(sim->prisoners().isSlave(bought));
    sim->step();
    CHECK(sim->captives().held(bought) == nullptr);
    CHECK(sim->captives().freedFor(bought) >= 0);
    const ThingView* freed = captiveView(*sim, shot, bought);
    CAPTIVE_REQUIRE(freed != nullptr);
    CHECK(!freed->bound.any());
    // By the colony's own rules for clothes, like anybody of the colony who finds some.
    bool dressed = false;
    for (int i = 0; i < 24 * 3600 && !dressed; ++i) {
        sim->step();
        dressed = sim->apparel().worn(bought).size() >= 2;
    }
    CHECK(dressed);
}

TEST_CASE("captives: a caravan's people walk chained neck to neck at the pace of their irons, and wait for one who stumbles") {
    std::vector<Entity> line;
    const std::unique_ptr<Sim> sim = captiveCaravan(line);
    CAPTIVE_REQUIRE(line.size() >= 2);
    const entt::registry& reg = sim->things().registry();
    const CaptiveRules& rules = sim->captives().rules();
    std::map<Entity, Position> before;
    int chained = 0;
    int moved = 0;
    int stumbles = 0;
    float furthest = 0.0f;
    float fastest = 0.0f;
    Snapshot shot;
    bool shown = false;
    for (int i = 0; i < 30 * 200; ++i) {
        before.clear();
        for (const Entity pawn : line) {
            before[pawn] = reg.get<Position>(pawn);
        }
        sim->step();
        bool anyStumbles = false;
        for (const Entity pawn : line) {
            const HeldPawn* held = reg.valid(pawn) ? sim->captives().held(pawn) : nullptr;
            CAPTIVE_REQUIRE(held != nullptr);
            CHECK(held->holds.collar);
            const Position& at = reg.get<Position>(pawn);
            const float went = std::hypot(at.x - before[pawn].x, at.y - before[pawn].y);
            fastest = std::max(fastest, went * 30.0f / held->pace);
            moved += went > 0.0f ? 1 : 0;
            anyStumbles = anyStumbles || held->stumble >= 0;
            if (held->ahead != kNoEntity) {
                ++chained;
                const Position& to = reg.get<Position>(held->ahead);
                furthest = std::max(furthest, std::hypot(at.x - to.x, at.y - to.y));
                if (!shown && went > 0.0f) {
                    const ThingView* view = captiveView(*sim, shot, pawn);
                    CAPTIVE_REQUIRE(view != nullptr);
                    CHECK(view->bound.ahead == held->ahead);
                    CHECK(view->motion >= 0);
                    shown = true;
                }
            }
        }
        stumbles += anyStumbles ? 1 : 0;
    }
    CHECK(shown);
    CHECK(moved > 500);
    CHECK(chained > 1000);
    CHECK(stumbles > 0);
    CHECK(furthest <= rules.joinM + 0.1f);
    CHECK(fastest <= rules.catchUp + 0.05f);
}

TEST_CASE("captives: an arrested colonist is cuffed, hangs in the shackles of the cell for some hours, and is free of all of it when let go") {
    Sim sim(SimSettings{7, 64, 0, 0, true}, captiveDefs());
    for (int y = 17; y <= 25; ++y) {
        for (int x = 17; x <= 25; ++x) {
            if (x == 17 || x == 25 || y == 17 || y == 25) {
                sim.things().spawn(x == 20 && y == 25 ? "Door" : "Wall", CellPos{x, y, 0});
            }
        }
    }
    sim.rooms().update();
    const Entity bed = sim.things().spawn("Bed", CellPos{19, 19, 0});
    sim.submit(SetPrisonBedCommand{bed, true});
    const Entity frame = sim.things().spawn("ShackleFrame", CellPos{22, 21, 0});
    sim.things().spawn("MealSurvivalPack", CellPos{14, 14, 0}, 30);
    const Entity warden = captivePerson(sim, CellPos{12, 12, 0}, kPlayerFaction);
    const Entity taken = captivePerson(sim, CellPos{14, 30, 0}, kPlayerFaction);
    (void)warden;
    CHECK(sim.captives().isShackles(frame));
    sim.step();
    CHECK(sim.captives().held(taken) == nullptr);
    sim.submit(ArrestCommand{taken, true});
    int64_t left = 6000;
    while (left-- > 0 && !sim.prisoners().isPrisoner(taken)) {
        sim.step();
    }
    CAPTIVE_REQUIRE(sim.prisoners().isPrisoner(taken));
    sim.step();
    const HeldPawn* held = sim.captives().held(taken);
    CAPTIVE_REQUIRE(held != nullptr);
    CHECK(held->as == HeldAs::Prisoner);
    CHECK(held->holds.wrists == bound::Wrists::Front);
    sim.submit(SetPrisonerModeCommand{taken, "NoInteraction"});
    bool hung = false;
    for (int i = 0; i < 24 * 3600 && !hung; ++i) {
        sim.step();
        held = sim.captives().held(taken);
        hung = held != nullptr && held->shackles == frame;
    }
    CAPTIVE_REQUIRE(hung);
    CHECK(held->holds.wrists == bound::Wrists::Spread);
    for (int i = 0; i < 5; ++i) {
        sim.step();
    }
    Snapshot shot;
    const ThingView* view = captiveView(sim, shot, taken);
    CAPTIVE_REQUIRE(view != nullptr);
    CHECK(view->bound.shackles == frame);
    CAPTIVE_REQUIRE(view->motion >= 0);
    const MotionView& hangs = shot.motions[static_cast<size_t>(view->motion)];
    CHECK(hangs.placed);
    const CaptiveSystem::Place place = sim.captives().hangAt(frame);
    CHECK(hangs.x == doctest::Approx(place.x));
    CHECK(hangs.y == doctest::Approx(place.y));
    CHECK(std::hypot(view->x - place.x, view->y - place.y) < 1.0f);
    // They eat and sleep all the same: never more than a few hours in them at a time.
    int longest = 0;
    int now = 0;
    for (int i = 0; i < 24 * 3600; ++i) {
        sim.step();
        held = sim.captives().held(taken);
        now = held != nullptr && held->shackles != kNoEntity ? now + 1 : 0;
        longest = std::max(longest, now);
    }
    CHECK(longest <= (sim.captives().rules().shackleHours + 1) * 3600);
    sim.submit(SetPrisonerModeCommand{taken, "Release"});
    left = 24 * 3600;
    while (left-- > 0 && sim.prisoners().isPrisoner(taken)) {
        sim.step();
    }
    CHECK(!sim.prisoners().isPrisoner(taken));
    sim.step();
    CHECK(sim.captives().held(taken) == nullptr);
}

TEST_CASE("captives: people held in an enemy's base are tied with rope, some hogtied, and free when somebody comes for them") {
    Sim sim(SimSettings{7, 64, 0, 0, true}, captiveDefs());
    entt::registry& reg = sim.things().registry();
    std::vector<Entity> people;
    for (int i = 0; i < 24; ++i) {
        const Entity pawn = sim.things().spawn("Human", CellPos{10 + i, 20, 0});
        reg.emplace<QuestGuest>(pawn);
        reg.emplace<Visitor>(pawn);
        people.push_back(pawn);
    }
    sim.step();
    int hogtied = 0;
    for (const Entity pawn : people) {
        const HeldPawn* held = sim.captives().held(pawn);
        CAPTIVE_REQUIRE(held != nullptr);
        CHECK(held->as == HeldAs::Taken);
        CHECK(held->holds.rope);
        CHECK(held->holds.wrists == bound::Wrists::Behind);
        CHECK(sim.captives().paceLimit(pawn) == 0.0f);
        hogtied += held->holds.hogtied ? 1 : 0;
    }
    CHECK(hogtied > 0);
    CHECK(hogtied < 24);
    reg.remove<Visitor>(people[0]);
    sim.step();
    CHECK(sim.captives().held(people[0]) == nullptr);
    CHECK(sim.captives().paceLimit(people[0]) < 0.0f);
    CHECK(sim.captives().freedFor(people[0]) >= 0);
}

TEST_CASE("captives: a game saved with a chained line under way goes on the same when it is loaded") {
    std::vector<Entity> line;
    const std::unique_ptr<Sim> sim = captiveCaravan(line);
    CAPTIVE_REQUIRE(line.size() >= 2);
    sim->stepMany(900);
    SaveLoadResult game = loadSim(saveSim(*sim), captiveDefs());
    INFO(game.error);
    CAPTIVE_REQUIRE(game.sim != nullptr);
    // In irons at once, for the picture of a game that is loaded and stands still.
    CHECK(game.sim->captives().all().size() == sim->captives().all().size());
    for (int i = 0; i < 6; ++i) {
        sim->stepMany(500);
        game.sim->stepMany(500);
        CHECK(game.sim->stateHash() == sim->stateHash());
    }
}

TEST_CASE("captives: nobody under adult age is ever chained, roped, carried tied or put on a line, whoever holds them") {
    Sim sim(SimSettings{7, 64, 0, 0, true}, captiveDefs());
    entt::registry& reg = sim.things().registry();
    // One grown and one not of each way to be held. No maker or save gives a pawn such an age: here it is set by hand.
    for (const int age : {kAdultAge, kAdultAge - 1}) {
        const bool grown = age >= kAdultAge;
        const int y = grown ? 20 : 30;
        std::vector<Entity> people;
        for (int i = 0; i < 4; ++i) {
            const Entity pawn = sim.things().spawn("Human", CellPos{10 + 3 * i, y, 0});
            reg.get_or_emplace<Colonist>(pawn).age = age;
            people.push_back(pawn);
        }
        reg.emplace<Prisoner>(people[0]);
        reg.emplace<Visitor>(people[1]).role = VisitorRole::Slave;
        reg.emplace<QuestGuest>(people[2]);
        reg.emplace<Visitor>(people[2]);
        reg.emplace<Kidnapped>(people[3]);
        sim.step();
        for (const Entity pawn : people) {
            CAPTURE(age);
            CHECK((sim.captives().held(pawn) != nullptr) == grown);
        }
    }
}
