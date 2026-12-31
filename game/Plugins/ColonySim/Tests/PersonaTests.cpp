// The ship's persona (docs/design/persona.md): what it can be asked, when it speaks up, what it hands out, and that it is kept.
#include "ColonySim/Clock.h"
#include "ColonySim/Commands.h"
#include "ColonySim/Defs.h"
#include "ColonySim/Events.h"
#include "ColonySim/Persona.h"
#include "ColonySim/Quests.h"
#include "ColonySim/Research.h"
#include "ColonySim/Save.h"
#include "ColonySim/Sim.h"
#include "ColonySim/Snapshot.h"

#include <doctest.h>

#include <algorithm>
#include <memory>
#include <string>
#include <vector>

using namespace colony;

#define PERSONA_REQUIRE(x) \
    do {                   \
        CHECK(x);          \
        if (!(x)) return;  \
    } while (false)

namespace {

std::shared_ptr<const DefDatabase> personaDefs() {
    static const std::shared_ptr<const DefDatabase> defs = [] {
        auto db = std::make_shared<DefDatabase>();
        std::vector<std::string> errors;
        DefDatabase::loadDirectory(COLONY_DATA_DIR, *db, errors);
        return db;
    }();
    return defs;
}

// A small colony without a world whose story's places are only told of.
struct PersonaGame {
    std::unique_ptr<Sim> sim;
    std::vector<std::string> asked;
    std::vector<Event> seen;

    PersonaGame() {
        SimSettings settings;
        settings.seed = 7;
        settings.mapSize = 64;
        settings.flatMap = true;
        sim = std::make_unique<Sim>(settings, personaDefs());
        sim->quests().setSites(
            [this](const StorySiteAsk& ask, std::string&) {
                asked.push_back(ask.key);
                return true;
            },
            [](const std::string&, StorySiteState&) { return false; });
    }
    void run(int steps) {
        for (int i = 0; i < steps; ++i) {
            sim->step();
            seen.insert(seen.end(), sim->events().begin(), sim->events().end());
        }
    }
    void quest(const char* action, const char* kind) {
        QuestCommand c;
        c.action = action;
        c.kind = kind;
        sim->submit(c);
        run(1);
    }
    bool said(const char* id) const {
        const auto& list = sim->quests().state().persona.said;
        return std::any_of(list.begin(), list.end(), [&](const PersonaSaid& s) { return s.id == id; });
    }
    bool canAsk(const char* id) const {
        const std::vector<std::string> topics = sim->quests().personaTopics();
        return std::find(topics.begin(), topics.end(), id) != topics.end();
    }
    int failed() const {
        return static_cast<int>(std::count_if(seen.begin(), seen.end(), [](const Event& e) { return e.type == EventType::CommandFailed; }));
    }
};

}  // namespace

TEST_CASE("persona: every one in the data can be talked to: nothing waits for what can't happen") {
    int count = 0;
    for (const DefId id : personaDefs()->idsOfKind("Personas")) {
        ++count;
        for (const std::string& problem : personaProblems(*personaDefs(), personaDefs()->get(id))) {
            INFO(personaDefs()->get(id).defName() << ": " << problem);
            CHECK(false);
        }
    }
    CHECK(count == 1);
}

TEST_CASE("persona: found once, says hello, answers, opens new questions, and remembers what it said") {
    PersonaGame game;
    Sim& sim = *game.sim;
    game.run(2);
    Snapshot snapshot;
    sim.writeSnapshot(snapshot);
    CHECK_FALSE(snapshot.persona.def.valid());
    game.quest("ask", "what");
    CHECK(game.failed() == 1);

    game.quest("givePersona", "ShipPersona");
    CHECK(game.said("hello"));
    game.quest("givePersona", "ShipPersona");
    CHECK(game.failed() == 2);  // there is one already
    sim.writeSnapshot(snapshot);
    CHECK(snapshot.persona.def == personaDefs()->idOf("Personas", "ShipPersona"));
    CHECK(snapshot.persona.unheard == 1);
    CHECK_FALSE(snapshot.persona.next.empty());
    CHECK(snapshot.persona.nextQuest == 0);

    CHECK(game.canAsk("what"));
    CHECK_FALSE(game.canAsk("wipe"));
    game.quest("ask", "wipe");
    CHECK(game.failed() == 3);
    game.quest("ask", "what");
    CHECK(game.said("what"));
    CHECK_FALSE(game.canAsk("what"));  // it is on the page to read again
    CHECK(game.canAsk("wipe"));
    CHECK(game.canAsk("admin"));
    const PersonaWords words = personaWords(*sim.quests().personaDef(), "what");
    CHECK(words.found);
    CHECK(words.ask == "Ask what she is");
    CHECK(words.text.find(sim.quests().personaDef()->label()) != std::string::npos);
    CHECK_FALSE(personaWords(*sim.quests().personaDef(), "nothing").found);

    // What it can't know before the player has found it isn't offered.
    CHECK_FALSE(game.canAsk("count"));
    sim.quests().state().logs.push_back(FoundLog{"Log_LongMercy_Manifest", sim.time().seconds, false});
    CHECK(game.canAsk("count"));

    game.quest("heard", "");
    sim.writeSnapshot(snapshot);
    CHECK(snapshot.persona.unheard == 0);
    CHECK(snapshot.persona.said.size() == 2);

    const SaveLoadResult loaded = loadSim(saveSim(sim), personaDefs());
    INFO(loaded.error);
    PERSONA_REQUIRE(loaded.sim != nullptr);
    CHECK(loaded.sim->stateHash() == sim.stateHash());
    CHECK(loaded.sim->quests().state().persona.said.size() == 2);
}

TEST_CASE("persona: it speaks up by itself, one thing at a time, and says each only once") {
    PersonaGame game;
    Sim& sim = *game.sim;
    game.quest("givePersona", "ShipPersona");
    PERSONA_REQUIRE(game.said("hello"));
    // Something learned: it waits its turn after the hello. Raiders don't.
    sim.quests().personaNews("research");
    sim.quests().personaNews("research");
    sim.quests().personaNews("raid");
    game.run(2);
    CHECK(game.said("raid"));
    CHECK_FALSE(game.said("research"));
    game.run(20 * 60);
    CHECK(game.said("research"));
    CHECK(sim.quests().state().persona.happened.size() == 2);
    const size_t spoken = sim.quests().state().persona.said.size();
    sim.quests().personaNews("raid");
    game.run(20 * 60 + 5);
    CHECK(sim.quests().state().persona.said.size() == spoken);
    CHECK(std::count_if(game.seen.begin(), game.seen.end(), [](const Event& e) { return e.type == EventType::PersonaSpoke && e.count == 1; }) == static_cast<int>(spoken));

    // What the sim itself tells it.
    UnlockResearchCommand learn;
    learn.project = "Stonecutting";
    PersonaGame other;
    other.quest("givePersona", "ShipPersona");
    other.sim->submit(learn);
    other.run(1);
    const auto& happened = other.sim->quests().state().persona.happened;
    CHECK(std::find(happened.begin(), happened.end(), "research") != happened.end());
}

TEST_CASE("persona: it hands out the way to a data pack, guides to it, and the colony learns what is on it") {
    PersonaGame game;
    Sim& sim = *game.sim;
    game.quest("givePersona", "ShipPersona");
    game.quest("ask", "ship");
    game.quest("ask", "drawings");
    PERSONA_REQUIRE(game.canAsk("packs"));
    game.quest("ask", "packs");
    CHECK(game.failed() == 0);
    CHECK(std::find(game.asked.begin(), game.asked.end(), "side.data_pack") != game.asked.end());
    const auto& quests = sim.quests().state().quests;
    const auto quest = std::find_if(quests.begin(), quests.end(), [](const Quest& q) { return q.kind == "Side_DataPack"; });
    PERSONA_REQUIRE(quest != quests.end());
    const uint32_t id = quest->id;
    CHECK_FALSE(sim.quests().isMain(*quest));
    CHECK(sim.quests().storyQuest() == nullptr);  // no chapter of the main story

    uint32_t about = 0;
    const std::string first = sim.quests().personaNext(about);
    CHECK(about == id);
    sim.quests().state().quests[static_cast<size_t>(quest - quests.begin())].stepsDone[0] = 1;
    CHECK(sim.quests().personaNext(about) != first);
    game.run(2);
    CHECK(game.said("pack_in"));

    CHECK_FALSE(sim.research().isDone("Electricity"));
    sim.quests().state().quests[static_cast<size_t>(quest - quests.begin())].stepsDone[1] = 1;
    game.run(2);
    CHECK(sim.quests().storyDone("Side_DataPack"));
    CHECK(sim.research().isDone("Electricity"));
    game.run(45 * 60);
    CHECK(game.said("pack_done"));
    sim.quests().personaNext(about);
    CHECK(about == 0);
}

TEST_CASE("persona: a name is written down once, and a text that names nobody is an error") {
    const std::vector<DefSource> sources = {
        {"Personas", "defs/Personas/P.json", R"([{"defName": "Ship", "label": "Wren"}])"},
        {"Quests", "defs/Quests/Q.json", R"([{"defName": "Q", "label": "q", "text": "{persona:Ship} asks {persona:Ship}.", "lines": [{"text": "I'm {persona:Ship}"}]}])"}};
    DefDatabase db;
    std::vector<std::string> errors;
    CHECK(DefDatabase::build(sources, "", db, errors));
    PERSONA_REQUIRE(db.find("Quests", "Q") != nullptr);
    CHECK(db.find("Quests", "Q")->text("text") == "Wren asks Wren.");
    CHECK(db.find("Quests", "Q")->text("lines.0.text") == "I'm Wren");
    for (const char* wrong : {"{persona:Nobody} waves", "{persona:Ship"}) {
        const std::vector<DefSource> bad = {sources[0], {"Quests", "defs/Quests/Q.json", std::string(R"([{"defName": "Q", "label": "q", "text": ")") + wrong + "\"}]"}};
        errors.clear();
        DefDatabase none;
        CHECK_FALSE(DefDatabase::build(bad, "", none, errors));
        CHECK(errors.size() == 1);
    }

    // Nothing the player reads still has the placeholder in it.
    for (const char* kind : {"Personas", "Quests", "Scenes", "StoryLogs"}) {
        for (const DefId id : personaDefs()->idsOfKind(kind)) {
            for (const char* field : {"text", "doneText", "speakers.persona.name"}) {
                CHECK(personaDefs()->get(id).text(field).find("{persona:") == std::string::npos);
            }
        }
    }
}
