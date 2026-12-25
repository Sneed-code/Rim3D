#include "ColonySim/Looks.h"
#include "ColonySim/Attendants.h"
#include "ColonySim/Colonist.h"
#include "ColonySim/Combat.h"
#include "ColonySim/Commands.h"
#include "ColonySim/Defs.h"
#include "ColonySim/Drugs.h"
#include "ColonySim/Events.h"
#include "ColonySim/Health.h"
#include "ColonySim/Jobs.h"
#include "ColonySim/MentalBreaks.h"
#include "ColonySim/Mood.h"
#include "ColonySim/Needs.h"
#include "ColonySim/Prisoners.h"
#include "ColonySim/Save.h"
#include "ColonySim/Sim.h"
#include "ColonySim/Snapshot.h"
#include "ColonySim/Social.h"
#include "ColonySim/Things.h"
#include "ColonySim/WorkMotions.h"

#include <doctest.h>

#include <algorithm>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <memory>
#include <sstream>
#include <string>
#include <utility>
#include <vector>

using namespace colony;

// docs/design/concubines.md: free adults only, both choose, either may leave, a no costs nothing.

#define CONC_REQUIRE(...)                       \
    do {                                        \
        const bool concChecked = (__VA_ARGS__); \
        CHECK(concChecked);                     \
        if (!concChecked) {                     \
            return;                             \
        }                                       \
    } while (0)

namespace {

std::shared_ptr<const DefDatabase> concDefs() {
    static std::shared_ptr<const DefDatabase> defs = [] {
        auto db = std::make_shared<DefDatabase>();
        std::vector<std::string> errors;
        DefDatabase::loadDirectory(COLONY_DATA_DIR, *db, errors);
        return std::shared_ptr<const DefDatabase>(db);
    }();
    return defs;
}

// The same, as if the clips still to be filmed (MotionTakes of 0 seconds) were in: the bed and table massages need no code then.
std::shared_ptr<const DefDatabase> concFilmedDefs() {
    static const std::shared_ptr<const DefDatabase> defs = [] {
        namespace fs = std::filesystem;
        const auto textOf = [](const fs::path& file) {
            std::ifstream in(file, std::ios::binary);
            std::stringstream text;
            text << in.rdbuf();
            return text.str();
        };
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
            std::string body = textOf(file);
            const std::string unfilmed = "\"seconds\": 0,";
            for (size_t at = body.find(unfilmed); file.filename() == "MotionTakes.json" && at != std::string::npos; at = body.find(unfilmed)) {
                body.replace(at, unfilmed.size(), "\"seconds\": 8,");
            }
            sources.push_back(DefSource{file.parent_path().filename().string(), file.filename().string(), body});
        }
        auto db = std::make_shared<DefDatabase>();
        std::vector<std::string> errors;
        DefDatabase::build(sources, textOf(root / "tuning.json"), *db, errors);
        return std::shared_ptr<const DefDatabase>(db);
    }();
    return defs;
}

// A man and two women side by side, awake, who chat only when a test says so.
struct ConcWorld {
    Sim sim;
    Entity man = kNoEntity, woman = kNoEntity, second = kNoEntity;

    Entity add(CellPos cell, bool female, int age = 25) {
        const Entity pawn = sim.things().spawn("Human", cell);
        sim.jobs().addWorker(pawn);
        Colonist colonist;
        colonist.age = age;
        colonist.female = female;
        sim.things().registry().emplace<Colonist>(pawn, std::move(colonist));
        for (int h = 0; h < 24; ++h) {
            sim.submit(SetScheduleCommand{pawn, h, ScheduleKind::Joy});
        }
        return pawn;
    }
    explicit ConcWorld(int herAge = 25, std::shared_ptr<const DefDatabase> defs = concDefs()) : sim(SimSettings{5, 48, 0, 0, true}, std::move(defs)) {
        man = add(CellPos{20, 20, 0}, false);
        woman = add(CellPos{21, 20, 0}, true, herAge);
        second = add(CellPos{22, 20, 0}, true);
        quiet();
        like(man, woman);
        like(man, second);
    }
    Social& of(Entity pawn) { return sim.things().registry().get<Social>(pawn); }
    void quiet() {
        sim.step();
        for (const Entity pawn : {man, woman, second}) {
            of(pawn).nextTalk = sim.time().seconds + 100 * kSecondsPerDay;
            of(pawn).libido = 0.8f;
        }
    }
    void like(Entity a, Entity b, float much = 60.0f) {
        const int64_t until = sim.time().seconds + 50 * kSecondsPerDay;
        of(a).memories.push_back(OpinionMemory{b, "test", much, until});
        of(b).memories.push_back(OpinionMemory{a, "test", much, until});
    }
    // Everyone who may say yes does (the sim has no way to force one).
    void sure() {
        for (SocialInteraction& i : sim.social().rules().interactions) {
            if (i.bond == "Concubine") {
                i.successBase = 100.0f;
            }
        }
        sim.social().rules().concubineRetryDays = 0.0f;
    }
    bool ask(Entity a, Entity b) {
        // At most 95% however sure: a few tries.
        std::string error;
        for (int i = 0; i < 40 && !sim.social().concubines(a, b); ++i) {
            if (!sim.social().interact(a, b, "AskConcubine", -1, error)) {
                return false;
            }
            sim.step();
        }
        return sim.social().concubines(a, b);
    }
    bool thinks(Entity pawn, const std::string& def) {
        for (const ThoughtView& t : sim.mood().thoughts(pawn, sim.time().seconds)) {
            if (t.def == def) {
                return true;
            }
        }
        return false;
    }
};

}  // namespace

TEST_CASE("Concubines: both agree, both are glad of it, and a man may have more than one") {
    ConcWorld w;
    w.sure();
    CONC_REQUIRE(w.ask(w.man, w.woman));
    CHECK(w.sim.social().concubines(w.woman, w.man));
    CHECK(w.sim.social().mates(w.man, w.woman));
    CHECK(w.sim.social().partner(w.woman) == w.man);
    for (const Entity pawn : {w.man, w.woman}) {
        CHECK(w.thinks(pawn, "NewConcubine"));
        CHECK(w.thinks(pawn, "HasConcubine"));
        CHECK_FALSE(w.thinks(pawn, "WantToSleepWithPartner"));
    }
    CHECK_FALSE(w.thinks(w.second, "HasConcubine"));
    CONC_REQUIRE(w.ask(w.second, w.man));  // she may be the one who asks
    CHECK(w.sim.social().partners(w.man).size() == 2);
    CHECK(w.sim.social().stats().cheats == 0);
    w.of(w.man).lastLovin = w.sim.time().seconds;
    w.of(w.man).lastManLovin = -1;
    CHECK_FALSE(w.sim.social().haremJealous(w.woman));
}

TEST_CASE("Concubines: never anyone who is not a free adult") {
    SUBCASE("under 18, whatever the data says") {
        ConcWorld w(17);
        w.sure();
        w.sim.social().rules().adultAge = 10;
        CHECK_FALSE(w.sim.social().freeAdult(w.woman));
        CHECK_FALSE(w.ask(w.man, w.woman));
        CHECK_FALSE(w.ask(w.woman, w.man));
        CHECK(w.sim.social().concubineChance(w.woman, w.man) == 0.0f);
    }
    SUBCASE("an age nobody knows") {
        ConcWorld w;
        w.sure();
        w.sim.things().registry().remove<Colonist>(w.woman);
        CHECK_FALSE(w.ask(w.man, w.woman));
    }
    SUBCASE("a slave, on either side; freed, it is a free choice again") {
        ConcWorld w;
        w.sure();
        w.sim.things().registry().emplace<Slave>(w.woman);
        CHECK_FALSE(w.ask(w.man, w.woman));
        CHECK_FALSE(w.ask(w.woman, w.man));
        std::string error;
        CHECK_FALSE(w.sim.social().suggestConcubine(w.man, w.woman, error));
        CHECK_FALSE(error.empty());
        // Nor is a slave courted.
        CHECK_FALSE(w.sim.social().interact(w.man, w.woman, "RomanceAttempt", 1, error));
        CONC_REQUIRE(w.sim.prisoners().slaveOrder(w.woman, "Emancipate", error));
        CHECK(w.ask(w.man, w.woman));
    }
    SUBCASE("a prisoner, and one about to be arrested") {
        ConcWorld w;
        w.sure();
        w.sim.things().registry().emplace<ArrestOrder>(w.second);
        CHECK_FALSE(w.sim.social().freeAdult(w.second));
        w.sim.things().registry().emplace<Prisoner>(w.woman);
        CHECK_FALSE(w.sim.social().freeAdult(w.woman));
        CHECK(w.sim.social().concubineChance(w.woman, w.man) == 0.0f);
        std::string error;
        CHECK_FALSE(w.sim.social().interact(w.man, w.woman, "AskConcubine", 1, error));
    }
    SUBCASE("drunk, or in a mental break") {
        ConcWorld w;
        w.sure();
        const DefId high = concDefs()->idOf("Hediffs", concDefs()->find("Things", "Beer")->text("drug.high"));
        CONC_REQUIRE(high.valid());
        w.sim.health().setEnvironmentSeverity(w.woman, high, 0.3f);
        CHECK_FALSE(w.sim.social().soundMind(w.woman));
        CHECK_FALSE(w.ask(w.man, w.woman));
        w.sim.health().setEnvironmentSeverity(w.woman, high, 0.0f);
        CHECK(w.sim.social().soundMind(w.woman));
        MentalBreaker broken;
        broken.active = true;
        w.sim.things().registry().emplace_or_replace<MentalBreaker>(w.woman, broken);
        CHECK_FALSE(w.sim.social().soundMind(w.woman));
    }
}

TEST_CASE("Concubines: the one asked decides, a no costs nothing, and nobody can force a yes") {
    ConcWorld w;
    std::string error;
    SUBCASE("low libido or a low opinion is always a no, whatever is forced") {
        w.sure();
        w.of(w.woman).libido = 0.1f;
        CHECK(w.sim.social().concubineChance(w.woman, w.man) == 0.0f);
        const float before = w.sim.social().opinion(w.man, w.woman);
        const float hers = w.sim.social().opinion(w.woman, w.man);
        CONC_REQUIRE(w.sim.social().interact(w.man, w.woman, "AskConcubine", 1, error));
        CHECK_FALSE(w.sim.social().concubines(w.man, w.woman));
        CHECK(w.sim.social().opinion(w.man, w.woman) == before);
        CHECK(w.sim.social().opinion(w.woman, w.man) == hers);
        for (const ThoughtView& t : w.sim.mood().thoughts(w.man, w.sim.time().seconds)) {
            CHECK(t.def.find("Reject") == std::string::npos);
        }
        w.of(w.woman).libido = 0.8f;
        w.like(w.man, w.woman, -80.0f);
        CHECK(w.sim.social().concubineChance(w.woman, w.man) == 0.0f);
    }
    SUBCASE("after a no they are left in peace about it") {
        CONC_REQUIRE(w.sim.social().interact(w.man, w.woman, "AskConcubine", 0, error));
        CHECK_FALSE(w.sim.social().concubines(w.man, w.woman));
        CHECK_FALSE(w.sim.social().suggestConcubine(w.man, w.woman, error));
        CHECK(w.of(w.woman).nextAsk > w.sim.time().seconds);
    }
    SUBCASE("more libido and a better opinion make a yes likelier") {
        const float some = w.sim.social().concubineChance(w.woman, w.man);
        w.of(w.woman).libido = 0.4f;
        const float less = w.sim.social().concubineChance(w.woman, w.man);
        CHECK(some > less);
        CHECK(less > 0.0f);
    }
}

TEST_CASE("Concubines: either ends it at any time without a penalty, and it ends if one is not free any more") {
    ConcWorld w;
    w.sure();
    CONC_REQUIRE(w.ask(w.man, w.woman));
    SUBCASE("ended") {
        w.sim.submit(SuggestConcubineCommand{w.woman, w.man, true});
        w.sim.step();
        CHECK_FALSE(w.sim.social().mates(w.man, w.woman));
        CHECK(w.sim.social().bondBetween(w.man, w.woman) == nullptr);  // no "ex" and its bad opinion
        CHECK_FALSE(w.thinks(w.man, "BrokeUp"));
        CHECK_FALSE(w.thinks(w.woman, "BrokeUp"));
        CHECK_FALSE(w.thinks(w.man, "HasConcubine"));
    }
    SUBCASE("enslaved") {
        w.sim.things().registry().emplace<Slave>(w.woman);
        w.sim.step();
        CHECK_FALSE(w.sim.social().concubines(w.man, w.woman));
    }
    SUBCASE("she takes another man as her lover: nobody is betrayed") {
        const Entity other = w.add(CellPos{20, 21, 0}, false);
        w.sim.step();
        w.like(w.woman, other);
        std::string error;
        CONC_REQUIRE(w.sim.social().interact(other, w.woman, "RomanceAttempt", 1, error));
        CHECK(w.sim.social().mates(other, w.woman));
        CHECK_FALSE(w.sim.social().mates(w.man, w.woman));
        CHECK(w.sim.social().stats().cheats == 0);
        CHECK_FALSE(w.thinks(w.man, "CheatedOnMe"));
    }
}

TEST_CASE("Concubines: a suggestion sends the asker over, and a woman with a man is not asked") {
    ConcWorld w;
    const Entity far = w.add(CellPos{36, 20, 0}, true);
    w.sim.step();
    w.of(far).nextTalk = w.sim.time().seconds + 100 * kSecondsPerDay;
    w.of(far).libido = 0.8f;
    w.like(w.man, far);
    const uint64_t asks = w.sim.social().stats().concubineAsks;
    w.sim.submit(SuggestConcubineCommand{w.man, far, false});
    w.sim.step();
    CHECK(w.sim.things().registry().all_of<ConcubineAsk>(w.man));
    CHECK(w.sim.social().stats().concubineAsks == asks);
    // The walk is kept in a save.
    std::string error;
    const SaveLoadResult result = loadSim(saveSim(w.sim), concDefs());
    CONC_REQUIRE(result.sim != nullptr);
    Sim* const loaded = result.sim.get();
    CHECK(loaded->stateHash() == w.sim.stateHash());
    for (int i = 0; i < 600 && w.sim.social().stats().concubineAsks == asks; ++i) {
        w.sim.step();
        loaded->step();
    }
    CHECK(w.sim.social().stats().concubineAsks == asks + 1);
    CHECK_FALSE(w.sim.things().registry().all_of<ConcubineAsk>(w.man));
    CHECK(loaded->stateHash() == w.sim.stateHash());

    w.of(w.man).bonds.push_back(Bond{BondKind::Lover, w.woman, 0});
    w.of(w.woman).bonds.push_back(Bond{BondKind::Lover, w.man, 0});
    const Entity rival = w.add(CellPos{21, 21, 0}, false);
    w.sim.step();
    w.like(rival, w.woman);
    CHECK_FALSE(w.sim.social().suggestConcubine(rival, w.woman, error));
}

TEST_CASE("Concubine role: offered to a free adult woman, who decides, and given up at any time") {
    ConcWorld w;
    AttendantSystem& a = w.sim.attendants();
    const int work = w.sim.jobs().workTypeIndex(concDefs()->idOf("WorkTypes", "Concubine"));
    CONC_REQUIRE(work >= 0);
    const auto entry = [&](Entity e) { return w.sim.things().registry().get<WorkSettings>(e).entries[static_cast<size_t>(work)]; };
    CHECK(entry(w.woman).disabled);
    std::string error;
    CHECK_FALSE(a.offer(w.man, error));
    w.sim.things().registry().emplace<Slave>(w.second);
    CHECK_FALSE(a.offer(w.second, error));
    w.sim.things().registry().remove<Slave>(w.second);
    // Her mood and what she thinks of the others count.
    const float content = a.acceptChance(w.woman);
    w.like(w.woman, w.second, -90.0f);
    w.like(w.woman, w.man, -90.0f);
    CHECK(a.acceptChance(w.woman) < content);
    // A no is a no for a while, and closes nothing else.
    a.rules().acceptBase = -5.0f;
    w.sim.submit(ConcubineRoleCommand{w.woman, true});
    w.sim.step();
    CHECK_FALSE(a.hasRole(w.woman));
    CHECK_FALSE(a.offer(w.woman, error));
    // The other says yes.
    a.rules().acceptBase = 50.0f;
    a.rules().askAgainDays = 0.0f;
    for (int i = 0; i < 40 && !a.hasRole(w.second); ++i) {
        w.sim.submit(ConcubineRoleCommand{w.second, true});
        w.sim.step();
    }
    CONC_REQUIRE(a.hasRole(w.second));
    CHECK_FALSE(entry(w.second).disabled);
    CHECK(entry(w.second).priority > 0);
    // The role brings nobody a partner, and no lovin.
    CHECK(w.sim.social().partners(w.second).empty());
    w.sim.submit(ConcubineRoleCommand{w.second, false});
    w.sim.step();
    CHECK_FALSE(a.hasRole(w.second));
    CHECK(entry(w.second).disabled);
}

TEST_CASE("Concubine role: a massage makes work 10% faster for seven days, renews and never adds up") {
    ConcWorld w;
    AttendantSystem& a = w.sim.attendants();
    entt::registry& reg = w.sim.things().registry();
    reg.emplace<ConcubineRole>(w.woman);
    w.sim.jobs().setWorkAllowed(w.woman, "Concubine", true);
    for (int h = 0; h < 24; ++h) {
        w.sim.submit(SetScheduleCommand{w.woman, h, ScheduleKind::Work});
    }
    const uint64_t lovins = w.sim.social().stats().lovins;
    Entity client = kNoEntity;
    for (int i = 0; i < 8000 && client == kNoEntity; ++i) {
        w.sim.step();
        if (i == 60) {  // on her way or at it: the save keeps it
            const SaveLoadResult result = loadSim(saveSim(w.sim), concDefs());
            CONC_REQUIRE(result.sim != nullptr);
            CHECK(result.sim->stateHash() == w.sim.stateHash());
        }
        for (const Entity e : {w.man, w.second}) {
            client = a.workSpeedFactor(e) > 1.0f ? e : client;
        }
    }
    CONC_REQUIRE(client != kNoEntity);
    CHECK(a.workSpeedFactor(client) == doctest::Approx(1.1f));
    CHECK((w.thinks(client, "LookedAfter") || w.thinks(client, "LookedAfterWell") || w.thinks(client, "LookedAfterBeautifully")));
    const Attended first = reg.get<Attended>(client);
    CHECK(first.until - w.sim.time().seconds > 7 * kSecondsPerDay - 60);
    CHECK(first.nextMassage > w.sim.time().seconds + 5 * kSecondsPerDay);
    int massage = -1;
    int drink = -1;
    for (size_t i = 0; i < a.rules().services.size(); ++i) {
        massage = a.rules().services[i].name == "ServeMassage" ? static_cast<int>(i) : massage;
        drink = a.rules().services[i].name == "ServeDrink" ? static_cast<int>(i) : drink;
    }
    a.finish(w.woman, client, drink);  // a small lift doesn't take the place of the great one
    CHECK(a.workSpeedFactor(client) == doctest::Approx(1.1f));
    CHECK(reg.get<Attended>(client).until == first.until);
    w.sim.stepMany(100);
    a.finish(w.woman, client, massage);
    CHECK(a.workSpeedFactor(client) == doctest::Approx(1.1f));
    CHECK(reg.get<Attended>(client).until > first.until);
    CHECK(w.sim.social().stats().lovins == lovins);
    CHECK(w.sim.social().partners(w.woman).empty());
}

TEST_CASE("Concubines: slaves may be a couple among themselves, never with a free colonist") {
    ConcWorld w;
    entt::registry& reg = w.sim.things().registry();
    reg.emplace<Slave>(w.woman);
    CHECK_FALSE(w.sim.social().equalStanding(w.man, w.woman));
    reg.emplace<Slave>(w.man);
    CHECK(w.sim.social().equalStanding(w.man, w.woman));
    reg.emplace<Prisoner>(w.man);
    CHECK_FALSE(w.sim.social().equalStanding(w.man, w.woman));
}

TEST_CASE("Concubine role: a massage is given on a stool, she stands behind") {
    ConcWorld w;
    for (const Entity pawn : {w.man, w.woman, w.second}) {
        w.sim.things().registry().emplace_or_replace<PawnLooks>(pawn);  // without looks nobody plays a motion
    }
    AttendantSystem& a = w.sim.attendants();
    entt::registry& reg = w.sim.things().registry();
    w.sim.things().spawn("Stool", CellPos{26, 24, 0});
    reg.emplace<ConcubineRole>(w.woman);
    w.sim.jobs().setWorkAllowed(w.woman, "Concubine", true);
    for (int h = 0; h < 24; ++h) {
        w.sim.submit(SetScheduleCommand{w.woman, h, ScheduleKind::Work});
    }
    const DefId rub = concDefs()->idOf("Motions", "ShoulderRub");
    CONC_REQUIRE(rub.valid());
    Snapshot snap;
    const ThingView* hers = nullptr;
    for (int i = 0; i < 3000 && (hers == nullptr || hers->motion < 0 || snap.motions[static_cast<size_t>(hers->motion)].def != rub); ++i) {
        w.sim.step();
        w.sim.writeSnapshot(snap);
        hers = snap.find(w.woman);
    }
    CONC_REQUIRE(hers != nullptr && hers->motion >= 0);
    const MotionView lead = snap.motions[static_cast<size_t>(hers->motion)];
    CHECK(lead.def == rub);
    CHECK(lead.side == static_cast<uint8_t>(MotionSide::Lead));
    CHECK(lead.seatM == 0.0f);
    const ThingView* his = snap.find(lead.with);
    CONC_REQUIRE(his != nullptr && his->motion >= 0);
    const MotionView on = snap.motions[static_cast<size_t>(his->motion)];
    CHECK(on.def == rub);
    CHECK(on.seatM == doctest::Approx(0.45f));
    CHECK(on.x == doctest::Approx(26.5f));
    CHECK(on.y == doctest::Approx(24.5f));
    // An arm's length behind the one sitting, both looking the same way.
    const float apart = std::hypot(on.x - lead.x, on.y - lead.y);
    CHECK(apart > 0.4f);
    CHECK(apart < 0.75f);
    CHECK(lead.faceX * (on.x - lead.x) + lead.faceY * (on.y - lead.y) > 0.4f);
    CHECK(lead.faceX * on.faceX + lead.faceY * on.faceY > 0.95f);
    // A save in the middle of it goes on the same.
    const SaveLoadResult result = loadSim(saveSim(w.sim), concDefs());
    CONC_REQUIRE(result.sim != nullptr);
    CHECK(result.sim->stateHash() == w.sim.stateHash());
    const Entity client = lead.with;
    for (int i = 0; i < 2000 && a.workSpeedFactor(client) <= 1.0f; ++i) {
        w.sim.step();
    }
    CHECK(a.workSpeedFactor(client) == doctest::Approx(1.1f));
    w.sim.stepMany(5);
    CHECK(reg.get<Worker>(client).job.type != JobType::Party);  // free to go
}

TEST_CASE("Concubine role: she plays the ukulele on a free chair nearby") {
    ConcWorld w;
    for (const Entity pawn : {w.man, w.woman, w.second}) {
        w.sim.things().registry().emplace_or_replace<PawnLooks>(pawn);  // without looks nobody plays a motion
    }
    AttendantSystem& a = w.sim.attendants();
    std::vector<AttendantService>& services = a.rules().services;
    services.erase(std::remove_if(services.begin(), services.end(), [](const AttendantService& s) { return s.name != "ServeMusic"; }), services.end());
    CONC_REQUIRE(services.size() == 1);
    CHECK(services[0].sits);
    w.sim.things().spawn("Stool", CellPos{22, 24, 0});
    w.sim.things().spawn("Stool", CellPos{22, 26, 0});
    w.sim.things().spawn("Stool", CellPos{25, 24, 0});
    w.sim.things().registry().emplace<ConcubineRole>(w.woman);
    w.sim.jobs().setWorkAllowed(w.woman, "Concubine", true);
    for (int h = 0; h < 24; ++h) {
        w.sim.submit(SetScheduleCommand{w.woman, h, ScheduleKind::Work});
    }
    const DefId play = concDefs()->idOf("Motions", "PlayForThem");
    CONC_REQUIRE(play.valid());
    Snapshot snap;
    bool played = false;
    for (int i = 0; i < 6000 && !played; ++i) {
        w.sim.step();
        w.sim.writeSnapshot(snap);
        const ThingView* hers = snap.find(w.woman);
        played = hers != nullptr && hers->motion >= 0 && snap.motions[static_cast<size_t>(hers->motion)].def == play;
        if (played) {
            CHECK(snap.motions[static_cast<size_t>(hers->motion)].seatM == doctest::Approx(0.45f));
            const Entity chair = w.sim.map().buildingAt(cellOf(w.sim.things().registry().get<Position>(w.woman)));
            CONC_REQUIRE(chair != kNoEntity);
            CHECK(concDefs()->get(w.sim.things().registry().get<Thing>(chair).def).defName() == "Stool");
        }
    }
    CHECK(played);
}

namespace {

// The world stepped until `giver` shows the motion for two; then what each of them shows.
bool concMassageShows(ConcWorld& w, Entity giver, MotionView& lead, MotionView& on, int steps = 1500) {
    Snapshot snap;
    for (int i = 0; i < steps; ++i) {
        w.sim.step();
        w.sim.writeSnapshot(snap);
        const ThingView* hers = snap.find(giver);
        if (hers == nullptr || hers->motion < 0) {
            continue;
        }
        lead = snap.motions[static_cast<size_t>(hers->motion)];
        const ThingView* his = lead.with != kNoEntity && lead.def.valid() ? snap.find(lead.with) : nullptr;
        if (his != nullptr && his->motion >= 0) {
            on = snap.motions[static_cast<size_t>(his->motion)];
            return true;
        }
    }
    return false;
}

}  // namespace

TEST_CASE("Massage: two free friends, no role and no romance, on a stool") {
    ConcWorld w;
    AttendantSystem& a = w.sim.attendants();
    entt::registry& reg = w.sim.things().registry();
    for (const Entity pawn : {w.man, w.woman, w.second}) {
        reg.emplace_or_replace<PawnLooks>(pawn);
    }
    std::string error;
    CHECK_FALSE(w.sim.social().interact(w.man, w.woman, "FriendlyMassage", -1, error));  // nowhere to sit
    w.sim.things().spawn("Stool", CellPos{24, 22, 0});
    CONC_REQUIRE(w.sim.social().interact(w.man, w.woman, "FriendlyMassage", -1, error));  // a man may give one as well
    CHECK(reg.get<Worker>(w.man).job.type == JobType::Attend);
    MotionView lead;
    MotionView on;
    CONC_REQUIRE(concMassageShows(w, w.man, lead, on));
    CHECK(lead.def == concDefs()->idOf("Motions", "ShoulderRub"));
    const float began = lead.sync;
    w.sim.stepMany(60);
    CONC_REQUIRE(concMassageShows(w, w.man, lead, on));
    CHECK(lead.sync > began + 1.5f);  // the hands move all through it
    const SaveLoadResult result = loadSim(saveSim(w.sim), concDefs());
    CONC_REQUIRE(result.sim != nullptr);
    CHECK(result.sim->stateHash() == w.sim.stateHash());
    for (int i = 0; i < 2000 && a.workSpeedFactor(w.woman) <= 1.0f; ++i) {
        w.sim.step();
    }
    CHECK(a.workSpeedFactor(w.woman) == doctest::Approx(1.1f));
    CHECK(reg.get<Attended>(w.woman).until - w.sim.time().seconds > 7 * kSecondsPerDay - 60);
    CHECK(w.sim.social().partners(w.woman).empty());
    // Not again while it lasts, from nobody.
    w.sim.stepMany(5);
    CHECK_FALSE(w.sim.jobs().massageFits(w.man, w.woman));
    CHECK_FALSE(w.sim.jobs().massageFits(w.second, w.woman));
    CHECK(a.workSpeedFactor(w.man) == doctest::Approx(1.0f));
}

TEST_CASE("Massage: free adults who get on, nobody else") {
    ConcWorld w;
    entt::registry& reg = w.sim.things().registry();
    w.sim.things().spawn("Stool", CellPos{24, 22, 0});
    const auto fits = [&w] { return w.sim.jobs().massageFits(w.man, w.woman) || w.sim.jobs().massageFits(w.woman, w.man); };
    CHECK(fits());
    reg.emplace<Slave>(w.woman);
    CHECK_FALSE(fits());
    reg.remove<Slave>(w.woman);
    reg.emplace<Prisoner>(w.woman);
    CHECK_FALSE(fits());
    reg.remove<Prisoner>(w.woman);
    reg.get<Colonist>(w.woman).age = 17;
    CHECK_FALSE(fits());
    reg.get<Colonist>(w.woman).age = 25;
    CHECK(fits());
    w.of(w.woman).memories.clear();
    w.of(w.woman).memories.push_back(OpinionMemory{w.man, "test", -30.0f, w.sim.time().seconds + kSecondsPerDay});
    CHECK_FALSE(fits());  // one of them would rather not
    CHECK(w.sim.jobs().massageFits(w.man, w.second));
    reg.emplace<ConcubineRole>(w.second);
    CHECK_FALSE(w.sim.jobs().massageFits(w.second, w.man));  // that is her work, and better there
    CHECK(w.sim.jobs().massageFits(w.man, w.second));
}

TEST_CASE("Massage: whoever does it as their work does it better than a friend") {
    ConcWorld w;
    const AttendantRules& rules = w.sim.attendants().rules();
    const AttendantService* work = nullptr;
    const AttendantService* friendly = nullptr;
    for (const AttendantService& s : rules.services) {
        work = s.name == "ServeMassage" ? &s : work;
        friendly = s.name == "FriendlyMassage" ? &s : friendly;
    }
    CONC_REQUIRE(work != nullptr && friendly != nullptr);
    CHECK(friendly->casual);
    CHECK_FALSE(work->casual);
    CHECK(friendly->quality < work->quality);
    CHECK(friendly->rest < work->rest);
    CHECK(friendly->workSpeed == work->workSpeed);
    CHECK(friendly->liftHours == 168.0f);
    // The table has its clip for lying on the front; beds wait for theirs.
    for (const AttendantService* s : {work, friendly}) {
        CHECK(s->seats.size() == 3);
        for (const AttendantSeat& seat : s->seats) {
            const bool table = seat.kind == concDefs()->idOf("Things", "MassageTable");
            CHECK(seat.sides[1]);
            CHECK(seat.sides[0] != table);
        }
        CHECK(std::all_of(s->seats.begin(), s->seats.end(), [](const AttendantSeat& seat) { return seat.kind.valid(); }));
    }
}

TEST_CASE("Massage: at a chair with a back the other stands behind it") {
    for (const int turned : {0, 1, 2, 3}) {
        ConcWorld w;
        for (const Entity pawn : {w.man, w.woman}) {
            w.sim.things().registry().emplace_or_replace<PawnLooks>(pawn);
        }
        const Entity chair = w.sim.things().spawn("DiningChair", CellPos{24, 22, 0}, 1, static_cast<Rot4>(turned));
        CONC_REQUIRE(chair != kNoEntity);
        CONC_REQUIRE(w.sim.jobs().startMassage(w.woman, w.man));
        MotionView lead;
        MotionView on;
        CONC_REQUIRE(concMassageShows(w, w.woman, lead, on));
        CHECK(lead.def == concDefs()->idOf("Motions", "ShoulderRub"));
        const Footprint& f = w.sim.things().registry().get<Footprint>(chair);
        float x = 0.0f;
        float y = 0.0f;
        footprintPoint(f.rect(), 1, 1, f.rotation, 0.5f, -0.5f, x, y);
        CHECK((x - on.x) * (lead.x - on.x) + (y - on.y) * (lead.y - on.y) > 0.4f);
        CHECK(lead.faceX * on.faceX + lead.faceY * on.faceY > 0.95f);
    }
}

TEST_CASE("Massage: on their own bed or the table, front or back, as soon as the clips are there") {
    const std::shared_ptr<const DefDatabase> defs = concFilmedDefs();
    const MotionBook book = MotionBook::read(*defs);
    for (const char* kind : {"Bed", "DoubleBed", "MassageTable"}) {
        for (int turned = 0; turned < 4; ++turned) {
            for (const bool front : {true, false}) {
                CAPTURE(kind);
                CAPTURE(turned);
                CAPTURE(front);
                ConcWorld w(25, defs);
                entt::registry& reg = w.sim.things().registry();
                for (const Entity pawn : {w.man, w.woman, w.second}) {
                    reg.emplace_or_replace<PawnLooks>(pawn);
                }
                const Entity bed = w.sim.things().spawn(kind, CellPos{25, 24, 0}, 1, static_cast<Rot4>(turned));
                CONC_REQUIRE(bed != kNoEntity);
                const Footprint f = reg.get<Footprint>(bed);
                if (reg.all_of<Bed>(bed)) {
                    if (f.sizeX == 2 && front) {
                        w.sim.submit(AssignBedCommand{bed, w.second});  // his place is then the other one
                    }
                    w.sim.submit(AssignBedCommand{bed, w.man});
                    w.sim.step();
                }
                // A wall along the side that would show the other of the two.
                for (int k = 0; k < f.sizeY; ++k) {
                    float x = 0.0f;
                    float y = 0.0f;
                    footprintPoint(f.rect(), f.sizeX, f.sizeY, f.rotation, front ? -0.5f : static_cast<float>(f.sizeX) + 0.5f,
                                   static_cast<float>(k) + 0.5f, x, y);
                    w.sim.things().spawn("Wall", CellPos{static_cast<int>(std::floor(x)), static_cast<int>(std::floor(y)), 0});
                }
                CAPTURE(jobTypeName(reg.get<Worker>(w.man).job.type));
                CAPTURE(jobTypeName(reg.get<Worker>(w.woman).job.type));
                CAPTURE(w.sim.attendants().casualFor(w.woman, w.man));
                CAPTURE(reg.get<Position>(w.man).x);
                CAPTURE(reg.get<Position>(w.man).y);
                CONC_REQUIRE(w.sim.jobs().startMassage(w.woman, w.man));
                MotionView lead;
                MotionView on;
                CONC_REQUIRE(concMassageShows(w, w.woman, lead, on));
                const WorkMotion* motion = book.find(lead.def);
                CONC_REQUIRE(motion != nullptr);
                CHECK(motion->side == (front ? 1 : -1));
                CHECK(on.def == lead.def);
                const bool table = kind == std::string("MassageTable");
                CHECK(motion->leadStands == table);
                CHECK(motion->leadKneels != table);
                CHECK(on.seatM > 0.3f);
                CHECK(lead.seatM == doctest::Approx(table ? 0.0f : on.seatM));
                float hx = 0.0f;
                float hy = 0.0f;
                float mx = 0.0f;
                float my = 0.0f;
                footprintPoint(f.rect(), f.sizeX, f.sizeY, f.rotation, 0.5f, static_cast<float>(f.sizeY), hx, hy);
                footprintPoint(f.rect(), f.sizeX, f.sizeY, f.rotation, 0.5f, 0.0f, mx, my);
                const float headX = (hx - mx) / static_cast<float>(f.sizeY);
                const float headY = (hy - my) / static_cast<float>(f.sizeY);
                // Their hips are turned as a sleeper's are, to the foot of the bed; the other is at their own left.
                CHECK(on.faceX * headX + on.faceY * headY < -0.95f);
                const float toX = lead.x - on.x;
                const float toY = lead.y - on.y;
                const float across = headX * toY - headY * toX;
                CHECK(std::fabs(across) == doctest::Approx(motion->apart).epsilon(0.05));
                CHECK((across < 0.0f) == front);
                CHECK(w.sim.map().inBounds(CellPos{static_cast<int>(lead.x), static_cast<int>(lead.y), 0}));
                // Another part of the body after a while, still the same side up.
                if (!table) {
                    const DefId first = lead.def;
                    w.sim.stepMany(330);
                    CONC_REQUIRE(concMassageShows(w, w.woman, lead, on));
                    CHECK(lead.def != first);
                    CHECK(book.find(lead.def)->side == (front ? 1 : -1));
                }
                for (int i = 0; i < 2000 && w.sim.attendants().workSpeedFactor(w.man) <= 1.0f; ++i) {
                    w.sim.step();
                }
                CHECK(w.sim.attendants().workSpeedFactor(w.man) == doctest::Approx(1.1f));
            }
        }
    }
}

TEST_CASE("Massage: waiting for it they lie down on the bed") {
    const std::shared_ptr<const DefDatabase> defs = concFilmedDefs();
    ConcWorld w(25, defs);
    entt::registry& reg = w.sim.things().registry();
    for (const Entity pawn : {w.man, w.woman}) {
        reg.emplace_or_replace<PawnLooks>(pawn);
    }
    const Entity bed = w.sim.things().spawn("Bed", CellPos{21, 23, 0});
    w.sim.submit(AssignBedCommand{bed, w.man});
    w.sim.step();
    CONC_REQUIRE(w.sim.jobs().startMassage(w.woman, w.man));
    const DefId waits = defs->idOf("Motions", "LieAndWait");
    Snapshot snap;
    bool lay = false;
    for (int i = 0; i < 300 && !lay; ++i) {
        w.sim.step();
        if (reg.get<Worker>(w.woman).job.walk == 0) {
            reg.get<Worker>(w.woman).job.progress = 0.0f;
        }
        w.sim.writeSnapshot(snap);
        const ThingView* his = snap.find(w.man);
        lay = his != nullptr && his->motion >= 0 && snap.motions[static_cast<size_t>(his->motion)].def == waits;
    }
    CHECK(lay);
    // Not in a bed someone sleeps in, nor a bedroll on the floor.
    ConcWorld low(25, defs);
    const Entity roll = low.sim.things().spawn("Bedroll", CellPos{25, 24, 0});
    low.sim.submit(AssignBedCommand{roll, low.man});
    low.sim.step();
    CHECK_FALSE(low.sim.jobs().massageFits(low.woman, low.man));
}
