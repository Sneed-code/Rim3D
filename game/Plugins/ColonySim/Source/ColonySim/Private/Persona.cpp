// The ship's persona (docs/design/persona.md): what it can say, when it speaks up by itself, and what it tells the player to do
// next. Methods of QuestSystem, which owns its state: nearly all it talks about is the story.
#include "ColonySim/Persona.h"

#include "ColonySim/Clock.h"
#include "ColonySim/Quests.h"

#include <algorithm>
#include <cstdlib>
#include <iterator>

namespace colony {

namespace {

// What `event:` conditions can name (Sim::personaHears).
constexpr const char* kPersonaNews[] = {"raid", "death", "remnant", "trader", "research", "slave", "executed", "keel"};

std::string personaPath(const char* list, size_t i, const char* field) {
    return std::string(list) + "." + std::to_string(i) + "." + field;
}

int personaFind(const Def& def, const char* list, const std::string& id) {
    for (size_t i = 0; i < def.count(list); ++i) {
        if (def.text(personaPath(list, i, "id").c_str()) == id) {
            return static_cast<int>(i);
        }
    }
    return -1;
}

// "step:Story_ColdDeck:0" in its three parts; the last two empty when they aren't there.
struct PersonaWhen {
    std::string kind;
    std::string name;
    int number = 0;
};

PersonaWhen personaRead(const std::string& text) {
    PersonaWhen out;
    const size_t first = text.find(':');
    out.kind = text.substr(0, first);
    if (first == std::string::npos) {
        return out;
    }
    const size_t second = text.find(':', first + 1);
    out.name = text.substr(first + 1, second == std::string::npos ? std::string::npos : second - first - 1);
    out.number = std::atoi(second == std::string::npos ? out.name.c_str() : text.c_str() + second + 1);
    return out;
}

}  // namespace

PersonaWords personaWords(const Def& persona, const std::string& id) {
    PersonaWords out;
    for (const char* list : {"topics", "comments"}) {
        if (const int at = personaFind(persona, list, id); at >= 0) {
            out.ask = persona.text(personaPath(list, static_cast<size_t>(at), "ask").c_str());
            out.text = persona.text(personaPath(list, static_cast<size_t>(at), "text").c_str());
            out.found = true;
            break;
        }
    }
    return out;
}

std::vector<std::string> personaProblems(const DefDatabase& defs, const Def& persona) {
    std::vector<std::string> out;
    std::vector<std::string> ids;
    const auto look = [&](const std::string& id, const std::string& when) {
        const PersonaWhen w = personaRead(when);
        bool good = false;
        if (w.kind == "start") {
            good = true;
        } else if (w.kind == "days") {
            good = w.number > 0;
        } else if (w.kind == "topic") {
            good = personaFind(persona, "topics", w.name) >= 0 && w.name != id;
        } else if (w.kind == "log") {
            good = defs.find("StoryLogs", w.name) != nullptr;
        } else if (w.kind == "event") {
            good = std::any_of(std::begin(kPersonaNews), std::end(kPersonaNews), [&](const char* n) { return w.name == n; });
        } else if (w.kind == "chapter" || w.kind == "done" || w.kind == "step") {
            const Def* quest = defs.find("Quests", w.name);
            good = quest != nullptr && (w.kind != "step" || (w.number >= 0 && static_cast<size_t>(w.number) < quest->count("steps")));
        }
        if (!good) {
            out.push_back("\"" + id + "\" waits for \"" + when + "\", which can't happen");
        }
    };
    for (const char* list : {"topics", "comments"}) {
        for (size_t i = 0; i < persona.count(list); ++i) {
            const std::string id = persona.text(personaPath(list, i, "id").c_str());
            if (id.empty() || std::find(ids.begin(), ids.end(), id) != ids.end()) {
                out.push_back(std::string(list) + " " + std::to_string(i) + " has no id of its own");
            }
            ids.push_back(id);
            if (persona.text(personaPath(list, i, "text").c_str()).empty()) {
                out.push_back("\"" + id + "\" says nothing");
            }
            const std::string needs = personaPath(list, i, "needs");
            for (size_t n = 0; n < persona.count(needs.c_str()); ++n) {
                look(id, persona.textAt(needs.c_str(), n));
            }
            if (std::string(list) == "comments") {
                look(id, persona.text(personaPath(list, i, "on").c_str()));
            }
            if (const std::string quest = persona.text(personaPath(list, i, "starts").c_str()); !quest.empty() && defs.find("Quests", quest) == nullptr) {
                out.push_back("\"" + id + "\" starts the quest \"" + quest + "\", which doesn't exist");
            }
        }
    }
    for (size_t i = 0; i < persona.count("guide"); ++i) {
        const std::string name = persona.text(personaPath("guide", i, "quest").c_str());
        const Def* quest = defs.find("Quests", name);
        if (quest == nullptr || quest->count("steps") != persona.count(personaPath("guide", i, "steps").c_str())) {
            out.push_back("the guide to \"" + name + "\" needs one line for each of its steps");
        }
    }
    if (persona.count("idle") == 0) {
        out.push_back("it has nothing to say when there is no quest");
    }
    return out;
}

const Def* QuestSystem::personaDef() const {
    return state_.persona.name.empty() ? nullptr : defs_.find("Personas", state_.persona.name);
}

bool QuestSystem::givePersona(const std::string& name) {
    if (!state_.persona.name.empty() || defs_.find("Personas", name) == nullptr) {
        return false;
    }
    state_.persona.name = name;
    state_.persona.since = now();
    stepPersona();
    return true;
}

bool QuestSystem::personaMet(const std::string& when) const {
    const PersonaWhen w = personaRead(when);
    const PersonaState& p = state_.persona;
    const auto quest = std::find_if(state_.quests.begin(), state_.quests.end(), [&](const Quest& q) { return q.kind == w.name; });
    if (w.kind == "start") {
        return true;
    }
    if (w.kind == "days") {
        return now() - p.since >= static_cast<int64_t>(w.number) * kSecondsPerDay;
    }
    if (w.kind == "topic") {
        return std::any_of(p.said.begin(), p.said.end(), [&](const PersonaSaid& s) { return s.id == w.name; });
    }
    if (w.kind == "log") {
        return std::any_of(state_.logs.begin(), state_.logs.end(), [&](const FoundLog& log) { return log.name == w.name; });
    }
    if (w.kind == "event") {
        return std::find(p.happened.begin(), p.happened.end(), w.name) != p.happened.end();
    }
    if (w.kind == "done") {
        return storyDone(w.name);
    }
    if (quest == state_.quests.end()) {
        return false;
    }
    if (w.kind == "step") {
        return w.number >= 0 && static_cast<size_t>(w.number) < quest->stepsDone.size() && quest->stepsDone[static_cast<size_t>(w.number)] != 0;
    }
    return w.kind == "chapter";
}

bool QuestSystem::personaOpen(const Def& def, const char* list, size_t i) const {
    const std::string id = def.text(personaPath(list, i, "id").c_str());
    if (std::any_of(state_.persona.said.begin(), state_.persona.said.end(), [&](const PersonaSaid& s) { return s.id == id; })) {
        return false;
    }
    const std::string needs = personaPath(list, i, "needs");
    for (size_t n = 0; n < def.count(needs.c_str()); ++n) {
        if (!personaMet(def.textAt(needs.c_str(), n))) {
            return false;
        }
    }
    return true;
}

std::vector<std::string> QuestSystem::personaTopics() const {
    std::vector<std::string> out;
    const Def* def = personaDef();
    for (size_t i = 0; def != nullptr && i < def->count("topics"); ++i) {
        if (personaOpen(*def, "topics", i)) {
            out.push_back(def->text(personaPath("topics", i, "id").c_str()));
        }
    }
    return out;
}

void QuestSystem::personaSays(const Def& def, const std::string& id, bool heard) {
    state_.persona.said.push_back(PersonaSaid{id, now(), heard});
    if (events_ != nullptr) {
        Event e;
        e.type = EventType::PersonaSpoke;
        e.def = def.id();
        e.message = id;
        e.count = heard ? 0 : 1;
        events_->push_back(std::move(e));
    }
}

bool QuestSystem::askPersona(const std::string& topic, std::string& error) {
    const Def* def = personaDef();
    if (def == nullptr) {
        error = "there is nobody to ask";
        return false;
    }
    const int at = personaFind(*def, "topics", topic);
    if (at < 0 || !personaOpen(*def, "topics", static_cast<size_t>(at))) {
        error = "'" + topic + "' can't be asked now";
        return false;
    }
    // It can hand out a quest: the player asked for it, so it begins at once.
    if (const std::string quest = def->text(personaPath("topics", static_cast<size_t>(at), "starts").c_str()); !quest.empty()) {
        if (!beginStory(quest, error)) {
            return false;
        }
    }
    personaSays(*def, topic, true);
    return true;
}

void QuestSystem::heardPersona() {
    for (PersonaSaid& s : state_.persona.said) {
        s.heard = true;
    }
}

void QuestSystem::personaNews(const std::string& what) {
    std::vector<std::string>& happened = state_.persona.happened;
    if (!state_.persona.name.empty() && std::find(happened.begin(), happened.end(), what) == happened.end()) {
        happened.push_back(what);
    }
}

// One comment at a time, in the order of the def; all but the urgent ones keep their distance from the last.
void QuestSystem::stepPersona() {
    const Def* def = personaDef();
    if (def == nullptr) {
        return;
    }
    for (size_t i = 0; i < def->count("comments"); ++i) {
        if ((now() < state_.persona.quietUntil && !def->flag(personaPath("comments", i, "now").c_str())) ||
            !personaMet(def->text(personaPath("comments", i, "on").c_str())) || !personaOpen(*def, "comments", i)) {
            continue;
        }
        state_.persona.quietUntil = now() + static_cast<int64_t>(def->number("gapMinutes", 20.0) * 60.0);
        personaSays(*def, def->text(personaPath("comments", i, "id").c_str()), false);
        return;
    }
}

std::string QuestSystem::personaNext(uint32_t& quest) const {
    quest = 0;
    const Def* def = personaDef();
    if (def == nullptr) {
        return std::string();
    }
    // The first quest under way it knows something about, the main story before what it asked for itself.
    for (size_t i = 0; i < def->count("guide"); ++i) {
        const std::string name = def->text(personaPath("guide", i, "quest").c_str());
        for (const Quest& q : state_.quests) {
            if (q.kind != name || q.state != QuestState::Active) {
                continue;
            }
            const std::string lines = personaPath("guide", i, "steps");
            for (size_t step = 0; step < q.stepsDone.size(); ++step) {
                if (q.stepsDone[step] == 0) {
                    quest = q.id;
                    return def->textAt(lines.c_str(), step);
                }
            }
        }
    }
    const size_t idle = def->count("idle");
    return idle > 0 ? def->textAt("idle", static_cast<size_t>((now() - state_.persona.since) / kSecondsPerDay) % idle) : std::string();
}

}  // namespace colony
