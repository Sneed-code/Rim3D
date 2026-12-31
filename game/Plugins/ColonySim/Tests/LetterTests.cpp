// Letters for what the narrator didn't start (docs/design/letters.md).
#include "ColonySim/Animals.h"
#include "ColonySim/Clock.h"
#include "ColonySim/Colonist.h"
#include "ColonySim/Commands.h"
#include "ColonySim/Defs.h"
#include "ColonySim/Events.h"
#include "ColonySim/Fighters.h"
#include "ColonySim/Letters.h"
#include "ColonySim/Narrator.h"
#include "ColonySim/Needs.h"
#include "ColonySim/Sim.h"
#include "ColonySim/Things.h"
#include "ColonySim/Weather.h"

#include <doctest.h>

#include <cstring>
#include <memory>
#include <string>
#include <vector>

using namespace colony;

#define LETTER_REQUIRE(...)    \
    do {                       \
        CHECK((__VA_ARGS__));  \
        if (!(__VA_ARGS__)) {  \
            return;            \
        }                      \
    } while (0)

namespace {

std::shared_ptr<const DefDatabase> letterDefs() {
    static const std::shared_ptr<const DefDatabase> defs = [] {
        auto db = std::make_shared<DefDatabase>();
        std::vector<std::string> errors;
        DefDatabase::loadDirectory(COLONY_DATA_DIR, *db, errors);
        return std::shared_ptr<const DefDatabase>(db);
    }();
    return defs;
}

std::unique_ptr<Sim> letterSim(uint64_t seed = 5) {
    SimSettings settings;
    settings.seed = seed;
    settings.mapSize = 128;
    settings.flatMap = true;
    settings.scenario = "Crashlanded";
    auto sim = std::make_unique<Sim>(settings, letterDefs());
    sim->setOutdoorOverride(20.0f);
    sim->weather().force("Clear", 4000.0);
    return sim;
}

std::vector<Entity> letterColonists(const Sim& sim) {
    std::vector<Entity> out;
    for (const auto [pawn, colonist] : sim.things().registry().view<const Colonist>().each()) {
        if (sim.fighters().factionOf(pawn) == kPlayerFaction && !colonist.protagonist) {
            out.push_back(pawn);
        }
    }
    return out;
}

// The letters the system adds for one step with these events.
std::vector<Event> letterStep(LetterSystem& letters, std::vector<Event> events) {
    const size_t before = events.size();
    letters.step(events, 0);
    events.erase(events.begin(), events.begin() + static_cast<std::ptrdiff_t>(before));
    return events;
}

EventType letterEventType(const std::string& name) {
    for (int i = 0; std::strcmp(eventTypeName(static_cast<EventType>(i)), "?") != 0; ++i) {
        if (name == eventTypeName(static_cast<EventType>(i))) {
            return static_cast<EventType>(i);
        }
    }
    return EventType::Letter;  // no Letters def names that one
}

Event letterEvent(EventType type, Entity thing = kNoEntity, const char* message = "") {
    Event e;
    e.type = type;
    e.thing = thing;
    e.message = message;
    return e;
}

std::string letterDefOf(const Event& letter) {
    return letterDefs()->get(letter.def).defName();
}

}  // namespace

TEST_CASE("Letters: every def names an event, and that event brings its letter with no gaps in the text") {
    auto sim = letterSim();
    const std::vector<Entity> people = letterColonists(*sim);
    LETTER_REQUIRE(people.size() >= 2);
    const std::vector<DefId> ids = letterDefs()->idsOfKind("Letters");
    CHECK(ids.size() > 40);
    for (const DefId id : ids) {
        const Def& def = letterDefs()->get(id);
        CAPTURE(def.defName());
        if (!def.has("event")) {  // written by a system of its own (customs, the caller); it still has a kind and a label
            CHECK(def.has("letter"));
            CHECK(!def.label().empty());
            continue;
        }
        const EventType type = letterEventType(def.text("event"));
        CHECK(type != EventType::Letter);
        LetterSystem letters(sim->things(), *letterDefs(), sim->time());
        letterStep(letters, {});  // it learns the colonists' names
        Event e = letterEvent(type, people[0], def.has("message") ? def.text("message").c_str() : "anything else");
        e.target = def.text("who") == "target" ? people[0] : people[1];
        e.def = letterDefs()->idOf("Things", "Steel");
        e.count = 3;
        e.amount = 2.5f;
        e.cell = CellPos{7, 9, 0};
        const std::vector<Event> sent = letterStep(letters, {e});
        CHECK(sent.size() == 1);
        if (sent.size() != 1) {
            continue;
        }
        CHECK(sent[0].type == EventType::Letter);
        CHECK(sent[0].def == id);
        CHECK(std::string(letterKindName(static_cast<LetterKind>(sent[0].count))) == def.text("letter"));
        CHECK(sent[0].cell == CellPos{7, 9, 0});
        CHECK(!sent[0].message.empty());
        CHECK(sent[0].message.find('{') == std::string::npos);
        CHECK(def.label() != def.defName());  // the letter's title
        if (def.has("who")) {
            const std::string& nick = sim->things().registry().get<Colonist>(people[0]).nickName;
            CHECK(sent[0].thing == people[0]);
            CHECK(sent[0].message.find(nick) != std::string::npos);
        }
    }
}

TEST_CASE("Letters: only our own colonists get one, also when they are gone by the end of the step") {
    auto sim = letterSim();
    const std::vector<Entity> people = letterColonists(*sim);
    LETTER_REQUIRE(people.size() >= 2);
    LetterSystem letters(sim->things(), *letterDefs(), sim->time());
    letterStep(letters, {});
    const Entity stranger = sim->things().spawn("Human", CellPos{20, 20, 0});
    sim->things().registry().emplace_or_replace<Faction>(stranger, Faction{kWildFaction});
    CHECK(letterStep(letters, {letterEvent(EventType::PawnMentalBreak, stranger, "Berserk")}).empty());

    const std::string nick = sim->things().registry().get<Colonist>(people[1]).nickName;
    Event gone = letterEvent(EventType::PawnKidnapped, stranger, "left the map");
    gone.target = people[1];
    sim->things().destroy(people[1]);
    const std::vector<Event> sent = letterStep(letters, {gone});
    LETTER_REQUIRE(sent.size() == 1);
    CHECK(letterDefOf(sent[0]) == "KidnapGone");
    CHECK(sent[0].message.find(nick) != std::string::npos);
}

TEST_CASE("Letters: the same news is one letter, and quiet for a while after") {
    auto sim = letterSim();
    const std::vector<Entity> people = letterColonists(*sim);
    LETTER_REQUIRE(people.size() >= 2);
    LetterSystem letters(sim->things(), *letterDefs(), sim->time());
    letterStep(letters, {});
    // Three cave-ins in one step are one letter; the next step's are none; an hour later one again.
    const Event roof = letterEvent(EventType::RoofCollapsed, kNoEntity, "roof");
    CHECK(letterStep(letters, {roof, roof, roof}).size() == 1);
    CHECK(letterStep(letters, {roof}).empty());
    // A litter is counted.
    Event born = letterEvent(EventType::AnimalBorn);
    born.def = letterDefs()->idOf("Things", "Cow");
    const std::vector<Event> litter = letterStep(letters, {born, born, born});
    LETTER_REQUIRE(litter.size() == 1);
    CHECK(litter[0].message.find("cow (3)") != std::string::npos);
    // Two people are two letters, each quiet for itself.
    CHECK(letterStep(letters, {letterEvent(EventType::PawnMentalBreak, people[0], "Berserk"),
                               letterEvent(EventType::PawnMentalBreak, people[1], "Berserk")}).size() == 2);
    CHECK(letterStep(letters, {letterEvent(EventType::PawnMentalBreak, people[0], "Berserk")}).empty());
    for (int64_t i = 0; i < kSecondsPerHour; ++i) {
        sim->step();
    }
    CHECK(letterStep(letters, {roof}).size() == 1);
}

TEST_CASE("Letters: what the narrator started has the narrator's letter only") {
    auto sim = letterSim();
    const std::vector<Entity> people = letterColonists(*sim);
    LETTER_REQUIRE(!people.empty());
    LetterSystem letters(sim->things(), *letterDefs(), sim->time());
    letterStep(letters, {});
    Event sick = letterEvent(EventType::PawnSick, people[0]);
    sick.def = letterDefs()->idOf("Hediffs", "Flu");
    CHECK(letterStep(letters, {sick, letterEvent(EventType::Letter)}).empty());
    CHECK(letterStep(letters, {letterEvent(EventType::PrisonBreak), letterEvent(EventType::Letter)}).empty());
    Event poisoned = sick;
    poisoned.def = letterDefs()->idOf("Hediffs", "FoodPoisoning");
    CHECK(letterStep(letters, {poisoned}).empty());  // an everyday thing (notDefs)
    CHECK(letterStep(letters, {sick}).size() == 1);  // the same illness caught from a wound or a meal
}

TEST_CASE("Letters: a colonist who snaps in the game sends one") {
    auto sim = letterSim();
    const std::vector<Entity> people = letterColonists(*sim);
    LETTER_REQUIRE(!people.empty());
    sim->step();
    sim->submit(StartMentalBreakCommand{people[0], "Berserk"});
    sim->step();
    int sent = 0;
    for (const Event& e : sim->events()) {
        if (e.type == EventType::Letter) {
            ++sent;
            CHECK(letterDefOf(e) == "Break_Berserk");
            CHECK(e.count == static_cast<int>(LetterKind::ThreatBig));
            CHECK(e.thing == people[0]);
        }
    }
    CHECK(sent == 1);
}

TEST_CASE("Letters: a few quiet days are not full of them") {
    // The narrator is off, so each letter is one of these. (A 60 day colony is measured in docs/design/letters.md.)
    auto sim = letterSim();
    int sent = 0;
    const int days = 3;
    for (int64_t i = 0; i < days * kSecondsPerDay; ++i) {
        if (sim->time().seconds % 600 == 0) {
            for (auto [pawn, needs] : sim->things().registry().view<Needs>().each()) {
                needs.food = 1.0f;
                needs.rest = 1.0f;
                needs.malnutrition = 0.0f;
            }
        }
        sim->step();
        for (const Event& e : sim->events()) {
            sent += e.type == EventType::Letter ? 1 : 0;
        }
    }
    CHECK(sent <= 3 * days);
}
