// The main story (docs/design/story.md): Story quests, a chain of chapters made of steps, the places they need, what is
// written there, and what follows when one is done. Methods of QuestSystem; the everyday quests are in Quests.cpp.
#include "ColonySim/Quests.h"

#include "ColonySim/Clock.h"
#include "ColonySim/Construction.h"
#include "ColonySim/Fighters.h"
#include "ColonySim/Map.h"
#include "ColonySim/Narrator.h"
#include "ColonySim/Raids.h"
#include "ColonySim/Random.h"
#include "ColonySim/Things.h"

#include <algorithm>
#include <cmath>

namespace colony {

namespace {

std::string storyStepPath(size_t step, const char* field) {
    return "steps." + std::to_string(step) + "." + field;
}

bool storyHas(const std::vector<std::string>& list, const std::string& value) {
    return std::find(list.begin(), list.end(), value) != list.end();
}

// The Quests def is a chapter (a Story quest with steps), not an event that follows one.
bool storyIsChapter(const Def* def) {
    return def != nullptr && def->text("questType") == "Story";
}

// A step that is done at the chapter's village.
bool storyAtVillage(const std::string& goal) {
    return goal == "Reach" || goal == "Kill" || goal == "Head";
}

// A step in the big city (StoryCity.cpp).
bool storyInCity(const std::string& goal) {
    return goal == "Visit" || goal == "Talk" || goal == "Choose" || goal == "Leave" || goal == "Seize" || goal == "Carry" || goal == "Deliver";
}

constexpr const char* kStoryPick = "pick";

// A place in a def's `sites` that could not be made is asked for again this often (game seconds).
constexpr int64_t kStoryAskAgainSeconds = 3600;

}  // namespace

bool QuestSystem::isStory(const Quest& quest) const {
    const Def* def = defs_.find("Quests", quest.kind);
    return def != nullptr && def->flag("story");
}

int QuestSystem::countOrdinary(QuestState state) const {
    return static_cast<int>(std::count_if(state_.quests.begin(), state_.quests.end(),
                                          [&](const Quest& q) { return q.state == state && !isStory(q) && !isNewcomer(q); }));
}

bool QuestSystem::storyDone(const std::string& kind) const {
    return std::any_of(state_.quests.begin(), state_.quests.end(),
                       [&](const Quest& q) { return q.kind == kind && q.state == QuestState::Completed && isStory(q); });
}

const Quest* QuestSystem::storyQuest() const {
    for (const Quest& q : state_.quests) {
        const Def* def = defs_.find("Quests", q.kind);
        if (q.state == QuestState::Active && storyIsChapter(def) && !def->has("whenFound") && !def->flag("side")) {
            return &q;
        }
    }
    return nullptr;
}

// ---- Places -----------------------------------------------------------------------------------

bool QuestSystem::askSites(const Def& def, bool onlyFromStart) const {
    if (!siteMaker_) {
        return false;
    }
    bool all = true;
    for (size_t i = 0; i < def.count("sites"); ++i) {
        const std::string base = "sites." + std::to_string(i) + ".";
        const auto text = [&](const char* field) { return def.text((base + field).c_str()); };
        const auto number = [&](const char* field, double fallback) { return def.number((base + field).c_str(), fallback); };
        if (onlyFromStart && !def.flag((base + "fromStart").c_str())) {
            continue;
        }
        StorySiteAsk ask;
        ask.key = text("key");
        std::vector<StorySiteAsk::Use> uses;
        for (size_t n = 0; n < def.count((base + "uses").c_str()); ++n) {
            const std::string use = base + "uses." + std::to_string(n) + ".";
            uses.push_back(StorySiteAsk::Use{def.text((use + "id").c_str()), def.text((use + "thing").c_str()), def.text((use + "room").c_str())});
        }
        StorySiteState known;
        // A place from before the quest had something to use there is asked for again, which puts it in (Sim::askSite).
        const bool there = siteReader_ && siteReader_(ask.key, known) && (!known.placed || std::all_of(uses.begin(), uses.end(), [&](const StorySiteAsk::Use& u) {
                                                                                 return storyHas(known.uses, u.id);
                                                                             }));
        if (there || def.flag((base + "ofTheMap").c_str())) {
            continue;  // there already, or not a place that can be asked for
        }
        ask.kind = text("kind");
        ask.label = text("label");
        ask.bare = def.flag((base + "bare").c_str());
        ask.guards = text("guards");
        // A place that has been there from the start is manned when somebody first comes near it, for how strong the colony
        // is then; one asked for now is as strong as the chapter's effort says.
        if (const int effort = static_cast<int>(def.integer("effort", 0)); effort > 0 && !def.flag((base + "fromStart").c_str())) {
            ask.threatPoints = questPointsFor(effort);
        }
        ask.home = text("where") == "home";
        ask.minDistance = static_cast<float>(number("minDistanceM", 0.0));
        ask.maxDistance = static_cast<float>(number("maxDistanceM", 0.0));
        ask.minHops = static_cast<int>(number("minHops", 1));
        ask.maxHops = static_cast<int>(number("maxHops", 3));
        for (size_t n = 0; n < def.count((base + "items").c_str()); ++n) {
            const std::string item = base + "items." + std::to_string(n) + ".";
            ask.items.push_back(StorySiteAsk::Item{def.text((item + "id").c_str()), def.text((item + "thing").c_str()),
                                                   static_cast<int>(def.integer((item + "count").c_str(), 1))});
        }
        for (size_t n = 0; n < def.count((base + "clues").c_str()); ++n) {
            const std::string name = def.textAt((base + "clues").c_str(), n);
            if (const Def* log = defs_.find("StoryLogs", name)) {
                // A pad is only told of when it is picked up, and read in the log book by those who care to.
                const bool pad = log->text("kind") == "pad";
                ask.clues.push_back(StorySiteAsk::Clue{name, log->label(), pad ? std::string("It is in your log book now.") : log->text("text"), pad});
            }
        }
        ask.uses = std::move(uses);
        std::string error;
        all = siteMaker_(ask, error) && all;
    }
    return all;
}

void QuestSystem::prepareStory() {
    if (story_.empty()) {
        return;
    }
    for (const DefId id : defs_.idsOfKind("Quests")) {
        const Def& def = defs_.get(id);
        if (storyIsChapter(&def)) {
            askSites(def, true);
        }
    }
}

bool QuestSystem::storySite(const Quest& quest, StorySiteState& out, std::string& label) const {
    const Def* def = defs_.find("Quests", quest.kind);
    if (!storyIsChapter(def) || quest.state != QuestState::Active || !siteReader_) {
        return false;
    }
    if (const int step = currentStep(quest, *def); step >= 0 && storyAtVillage(def->text(storyStepPath(static_cast<size_t>(step), "goal").c_str()))) {
        const StoryVillage* v = village(quest.kind);
        if (v == nullptr || v->tile < 0) {
            return false;
        }
        out = StorySiteState{};
        out.tile = v->tile;
        out.entered = v->entered;
        label = v->name;
        return true;
    }
    if (const int step = currentStep(quest, *def); step >= 0) {
        const size_t at = static_cast<size_t>(step);
        if (const std::string goal = def->text(storyStepPath(at, "goal").c_str()); storyInCity(goal)) {
            const StoryCityState city = cityState(*def, at);
            if (!city.exists || goal == "Leave") {
                return false;
            }
            out = StorySiteState{};
            out.tile = city.tile;
            out.placed = city.placed;
            out.x = city.x;
            out.y = city.y;
            out.radius = 1.0f;
            label = def->text(storyStepPath(at, "place").c_str());
            return true;
        }
    }
    // The newest unfinished step that names a place.
    std::string key;
    for (size_t i = 0; i < quest.stepsDone.size() && key.empty(); ++i) {
        if (quest.stepsDone[i] == 0) {
            key = def->text(storyStepPath(i, "site").c_str());
            if (def->flag("inOrder")) {
                break;
            }
        }
    }
    if (key.empty() || !siteReader_(key, out)) {
        return false;
    }
    for (size_t i = 0; i < def->count("sites"); ++i) {
        const std::string base = "sites." + std::to_string(i) + ".";
        if (def->text((base + "key").c_str()) == key) {
            label = def->text((base + "label").c_str());
        }
    }
    return true;
}

void QuestSystem::setStory(std::string first) {
    story_ = std::move(first);
    storyPlaceNames_.clear();
    for (const DefId id : defs_.idsOfKind("Quests")) {
        const Def& def = defs_.get(id);
        for (size_t i = 0; storyIsChapter(&def) && i < def.count("sites"); ++i) {
            const std::string base = "sites." + std::to_string(i) + ".";
            const std::string key = def.text((base + "key").c_str());
            if (storyPlaceName(key).empty()) {  // two chapters may use the same place
                storyPlaceNames_.emplace_back(key, def.text((base + "label").c_str()));
            }
        }
    }
}

std::string QuestSystem::storyPlaceName(const std::string& key) const {
    for (const auto& [name, label] : storyPlaceNames_) {
        if (name == key) {
            return label;
        }
    }
    return std::string();
}

std::vector<QuestSystem::StoryPlace> QuestSystem::storyPlaces() const {
    std::vector<StoryPlace> out;
    for (const auto& [key, label] : storyPlaceNames_) {
        StoryPlace place{key, label, {}};
        if (siteReader_ && siteReader_(key, place.state)) {
            out.push_back(std::move(place));
        }
    }
    return out;
}

// ---- Steps ------------------------------------------------------------------------------------

int QuestSystem::stepNeed(const Def& def, size_t step) const {
    const std::string goal = def.text(storyStepPath(step, "goal").c_str());
    if (goal == "Read") {
        return std::max(1, static_cast<int>(def.count(storyStepPath(step, "clues").c_str())));
    }
    if (goal == "Bedrooms" && !def.has(storyStepPath(step, "count").c_str())) {
        return std::max(1, raids_.colonistCount());  // one for everybody
    }
    return goal == "Build" || goal == "Crops" || goal == "Bedrooms" || goal == "Storage" || goal == "People" ? std::max(1, static_cast<int>(def.integer(storyStepPath(step, "count").c_str(), 1))) : 1;
}

int QuestSystem::stepHave(const Def& def, size_t step) const {
    const std::string goal = def.text(storyStepPath(step, "goal").c_str());
    if (goal == "Build") {
        // Finished buildings of the player's: any of `things`, or any whose def has the flag `having`; under a roof if it says
        // so. Each counts for its def's number `countAs` (a double bed for two sleepers), else for one.
        const entt::registry& reg = things_.registry();
        const std::string having = def.text(storyStepPath(step, "having").c_str());
        const std::string countAs = def.text(storyStepPath(step, "countAs").c_str());
        const std::string listPath = storyStepPath(step, "things");
        std::vector<std::string> wanted;
        for (size_t i = 0; i < def.count(listPath.c_str()); ++i) {
            wanted.push_back(def.textAt(listPath.c_str(), i));
        }
        const bool roofed = def.flag(storyStepPath(step, "roofed").c_str());
        int have = 0;
        for (const auto [building, thing, foot] : reg.view<const Thing, const Footprint>().each()) {
            if (!thing.def.valid() || reg.any_of<Unowned, ConstructionSite>(building)) {
                continue;
            }
            const Def& what = defs_.get(thing.def);
            const bool fits = storyHas(wanted, what.defName()) || (!having.empty() && what.flag(having.c_str()));
            const CellRect rect = foot.rect();
            if (fits && (!roofed || map_.roof(CellPos{rect.minX, rect.minY, rect.level}) != Roof::None)) {
                have += countAs.empty() ? 1 : std::max(1, static_cast<int>(what.integer(countAs.c_str(), 1)));
            }
        }
        return have;
    }
    if (goal == "Crops" || goal == "Bedrooms" || goal == "Storage" || goal == "People") {
        return homeCounter_ ? homeCounter_(goal) : 0;
    }
    if (storyInCity(goal)) {
        return goal != "Choose" && cityState(def, step).done ? 1 : 0;
    }
    if (goal == "Ask") {
        return personaMet("topic:" + def.text(storyStepPath(step, "topic").c_str())) ? 1 : 0;
    }
    StorySiteState site;
    const std::string key = def.text(storyStepPath(step, "site").c_str());
    if (key.empty() || !siteReader_ || !siteReader_(key, site)) {
        return 0;
    }
    if (goal == "Enter") {
        return site.entered || !site.cluesRead.empty() ? 1 : 0;
    }
    if (goal == "Use") {
        return storyHas(site.used, def.text(storyStepPath(step, "use").c_str())) ? 1 : 0;
    }
    if (goal == "Clear") {
        return site.cleared ? 1 : 0;
    }
    if (goal == "Read") {
        const std::string path = storyStepPath(step, "clues");
        int have = 0;
        for (size_t i = 0; i < def.count(path.c_str()); ++i) {
            have += storyHas(site.cluesRead, def.textAt(path.c_str(), i)) ? 1 : 0;
        }
        return have;
    }
    return 0;
}

int QuestSystem::currentStep(const Quest& quest, const Def& def) const {
    if (!def.flag("inOrder")) {
        return -1;
    }
    const auto open = std::find(quest.stepsDone.begin(), quest.stepsDone.end(), static_cast<uint8_t>(0));
    return open == quest.stepsDone.end() ? -1 : static_cast<int>(open - quest.stepsDone.begin());
}

int QuestSystem::stepNamed(const Quest& quest, const Def& def, const std::string& id) const {
    for (size_t i = 0; !id.empty() && i < def.count("steps"); ++i) {
        if (def.text(storyStepPath(i, "id").c_str()) == id) {
            return static_cast<int>(i);
        }
    }
    return id.empty() && quest.state == QuestState::Active ? currentStep(quest, def) : -1;
}

std::vector<StoryStepView> QuestSystem::storySteps(const Quest& quest) const {
    std::vector<StoryStepView> out;
    const Def* def = defs_.find("Quests", quest.kind);
    if (!storyIsChapter(def)) {
        return out;
    }
    const bool inOrder = def->flag("inOrder");
    for (size_t i = 0; i < quest.stepsDone.size(); ++i) {
        if (!stepOpen(quest, *def, i)) {
            continue;
        }
        StoryStepView view;
        view.label = def->text(storyStepPath(i, "label").c_str());
        view.done = quest.stepsDone[i] != 0;
        view.need = stepNeed(*def, i);
        view.have = view.done ? view.need : i < quest.stepsHave.size() ? std::min(view.need, quest.stepsHave[i]) : 0;
        out.push_back(std::move(view));
        if (inOrder && quest.stepsDone[i] == 0) {
            break;
        }
    }
    return out;
}

void QuestSystem::stepStory(Quest& quest) {
    const Def* def = defs_.find("Quests", quest.kind);
    if (def == nullptr) {
        return;
    }
    if (now() % kStoryAskAgainSeconds == 0) {
        askSites(*def, false);
    }
    const bool inOrder = def->flag("inOrder");
    quest.stepsDone.resize(def->count("steps"), 0);  // a save from before the chapter's steps changed
    quest.stepsHave.resize(quest.stepsDone.size(), 0);
    passSteps(quest, *def);
    for (size_t i = 0; i < quest.stepsDone.size(); ++i) {
        if (quest.stepsDone[i] == 0) {
            const std::string goal = def->text(storyStepPath(i, "goal").c_str());
            if (goal == "Wait") {
                // Between `hours.0` and `hours.1` after the step before it: which, by the moment that one was done.
                const float low = static_cast<float>(def->numberAt(storyStepPath(i, "hours").c_str(), 0, 12.0));
                const float high = std::max(low, static_cast<float>(def->numberAt(storyStepPath(i, "hours").c_str(), 1, low)));
                const float roll = static_cast<float>(splitMix64(static_cast<uint64_t>(quest.stepAt) ^ (static_cast<uint64_t>(quest.id) << 40)) % 1000U) / 1000.0f;
                quest.stepsHave[i] = now() >= quest.stepAt + static_cast<int64_t>((low + (high - low) * roll) * static_cast<float>(kSecondsPerHour)) ? 1 : 0;
            } else if (storyAtVillage(goal)) {
                stepVillage(quest, *def, i);
            } else if (goal == "Fight") {
                // What its `fight` says comes at whoever is there; done when nothing of it is left.
                const std::string path = storyStepPath(i, "");
                if (!quest.launched) {
                    quest.launched = fightSender_ && fightSender_(quest, *def, path);
                } else if (fightOver_ && fightOver_(quest, *def, path)) {
                    quest.stepsHave[i] = 1;
                    quest.launched = false;
                }
            } else if (goal == "Return") {
                quest.stepsHave[i] = !returner_ || returner_(quest, *def) ? 1 : 0;
            } else {
                quest.stepsHave[i] = stepHave(*def, i);
            }
        }
        // `afterHours`: however ready the colony is, it takes this long from the step before.
        const auto soonest = quest.stepAt + static_cast<int64_t>(def->number(storyStepPath(i, "afterHours").c_str(), 0.0) * static_cast<double>(kSecondsPerHour));
        if (quest.stepsDone[i] == 0 && quest.stepsHave[i] >= stepNeed(*def, i) && now() >= soonest) {
            completeStep(quest, *def, i);
            if (inOrder && (def->has(storyStepPath(i, "logs").c_str()) || def->has(storyStepPath(i, "doneText").c_str()))) {
                break;  // something is said: the next one opens at the next look, so that it comes one thing at a time
            }
        }
        if (inOrder && quest.stepsDone[i] == 0) {
            break;
        }
    }
}

// What comes of a finished step: what it gives, what is said and written.
void QuestSystem::completeStep(Quest& quest, const Def& def, size_t step) {
    quest.stepsDone[step] = 1;
    quest.stepsHave.resize(quest.stepsDone.size(), 0);
    quest.stepsHave[step] = stepNeed(def, step);
    quest.stepAt = now();
    const std::string goal = def.text(storyStepPath(step, "goal").c_str());
    if ((goal == "Talk" || goal == "Deliver") && cityReader_) {
        (void)cityReader_("Heard", def.text(storyStepPath(step, "who").c_str()), std::string());  // the next talk with them is another one
    }
    if (def.text(storyStepPath(step, "goal").c_str()) == "Choose" && note(quest, kStoryPick + std::to_string(step)).empty()) {
        // Passed over by a tool: the first answer. (chooseStory has written hers down already.)
        const std::string first = storyStepPath(step, "options.0");
        quest.errand.words.emplace_back(kStoryPick + std::to_string(step), def.text((first + ".id").c_str()));
        giveLogs(def, (first + ".logs").c_str());
    }
    passSteps(quest, def);
    if (events_ != nullptr) {
        Event e;
        e.type = EventType::StoryStepDone;
        e.count = static_cast<int>(quest.id);
        e.def = defs_.idOf("Quests", quest.kind);
        e.amount = static_cast<float>(step);
        e.message = def.text(storyStepPath(step, "label").c_str());
        events_->push_back(std::move(e));
    }
    if (const std::string item = def.text(storyStepPath(step, "gives").c_str()); !item.empty()) {
        giveItem(item);
    }
    const bool played = (goal == "Talk" || goal == "Deliver") && playTalk(def, storyStepPath(step, "scene"), step);
    giveLogs(def, storyStepPath(step, "logs").c_str(), played);
    letter(def, def.text(storyStepPath(step, "doneText").c_str()), static_cast<int>(LetterKind::NeutralEvent), &quest);
}

// ---- In the big city (docs/design/story.md "In the city"; the sim's half is StoryCity.cpp) ----------------------------------

std::string QuestSystem::note(const Quest& quest, const std::string& name) const {
    for (const auto& [slot, text] : quest.errand.words) {
        if (slot == name) {
            return text;
        }
    }
    return std::string();
}

void QuestSystem::setNote(const std::string& kind, const std::string& name, const std::string& value) {
    for (Quest& quest : state_.quests) {
        if (quest.kind == kind) {
            std::erase_if(quest.errand.words, [&](const auto& w) { return w.first == name; });
            if (!value.empty()) {
                quest.errand.words.emplace_back(name, value);
            }
        }
    }
}

// A step with `if` belongs to one way of doing it: the answer with that id, given to any question before it.
bool QuestSystem::stepOpen(const Quest& quest, const Def& def, size_t step) const {
    const std::string needs = def.text(storyStepPath(step, "if").c_str());
    return needs.empty() || std::any_of(quest.errand.words.begin(), quest.errand.words.end(), [&](const auto& w) {
               return w.first.rfind(kStoryPick, 0) == 0 && w.second == needs;
           });
}

void QuestSystem::passSteps(Quest& quest, const Def& def) const {
    if (!def.flag("inOrder")) {
        return;
    }
    for (size_t i = 0; i < quest.stepsDone.size(); ++i) {
        if (quest.stepsDone[i] != 0) {
            continue;
        }
        if (stepOpen(quest, def, i)) {
            return;
        }
        quest.stepsDone[i] = 1;
        quest.stepsHave.resize(quest.stepsDone.size(), 0);
        quest.stepsHave[i] = 1;
    }
}

StoryCityState QuestSystem::cityState(const Def& def, size_t step) const {
    if (!cityReader_) {
        return StoryCityState{};
    }
    const std::string who = def.text(storyStepPath(step, "who").c_str());
    std::string scene = def.text(storyStepPath(step, "district").c_str());
    for (size_t i = 0; scene.empty() && !who.empty() && i < def.count("cast"); ++i) {
        const std::string base = "cast." + std::to_string(i) + ".";
        if (def.text((base + "key").c_str()) == who) {
            scene = def.text((base + "district").c_str());
        }
    }
    return cityReader_(def.text(storyStepPath(step, "goal").c_str()), who, scene);
}

std::string QuestSystem::wantsPerson(const std::string& who) const {
    const Quest* quest = storyQuest();
    const Def* def = quest != nullptr ? defs_.find("Quests", quest->kind) : nullptr;
    const int step = def != nullptr ? currentStep(*quest, *def) : -1;
    if (step < 0 || def->text(storyStepPath(static_cast<size_t>(step), "who").c_str()) != who) {
        return std::string();
    }
    return def->text(storyStepPath(static_cast<size_t>(step), "goal").c_str());
}

// Somebody of the cast is in the city from the step `from` of the chapter until the one named `until` is done (the last one for none):
// steps are named by their `id`.
std::vector<size_t> QuestSystem::castNow(const Quest& quest, const Def& def) const {
    std::vector<size_t> out;
    const int step = currentStep(quest, def);
    const auto named = [&](const std::string& id, int fallback) {
        for (size_t i = 0; !id.empty() && i < def.count("steps"); ++i) {
            if (def.text(storyStepPath(i, "id").c_str()) == id) {
                return static_cast<int>(i);
            }
        }
        return fallback;
    };
    for (size_t i = 0; step >= 0 && i < def.count("cast"); ++i) {
        const std::string base = "cast." + std::to_string(i) + ".";
        if (step >= named(def.text((base + "from").c_str()), 0) && step <= named(def.text((base + "until").c_str()), static_cast<int>(def.count("steps")))) {
            out.push_back(i);
        }
    }
    return out;
}

std::vector<StoryOption> QuestSystem::storyOptions(const Quest& quest, std::string& asks) const {
    std::vector<StoryOption> out;
    const Def* def = defs_.find("Quests", quest.kind);
    const int step = storyIsChapter(def) && quest.state == QuestState::Active ? currentStep(quest, *def) : -1;
    if (step < 0 || def->text(storyStepPath(static_cast<size_t>(step), "goal").c_str()) != "Choose") {
        return out;
    }
    const size_t at = static_cast<size_t>(step);
    asks = def->text(storyStepPath(at, "asks").c_str());
    const StoryCityState city = cityState(*def, at);
    const std::string list = storyStepPath(at, "options");
    for (size_t i = 0; i < def->count(list.c_str()); ++i) {
        const std::string base = list + "." + std::to_string(i) + ".";
        StoryOption option;
        option.id = def->text((base + "id").c_str());
        option.label = def->text((base + "label").c_str());
        option.does = def->text((base + "does").c_str());
        const int silver = static_cast<int>(def->integer((base + "silver").c_str(), 0));
        option.here = city.near;
        if (!city.near) {
            option.whyNot = def->text(storyStepPath(at, "far").c_str(), "You have to stand in front of them.");
        } else if (silver > 0 && (!silverTaker_ || !silverTaker_(silver, false))) {
            option.whyNot = "You don't have " + std::to_string(silver) + " silver.";
        }
        out.push_back(std::move(option));
    }
    return out;
}

bool QuestSystem::chooseStory(Quest& quest, const std::string& option, std::string& error) {
    std::string asks;
    const std::vector<StoryOption> options = storyOptions(quest, asks);
    for (size_t i = 0; i < options.size(); ++i) {
        if (options[i].id != option) {
            continue;
        }
        if (!options[i].whyNot.empty()) {
            error = options[i].whyNot;
            return false;
        }
        const Def& def = *defs_.find("Quests", quest.kind);
        const size_t step = static_cast<size_t>(currentStep(quest, def));
        const std::string base = storyStepPath(step, "options") + "." + std::to_string(i) + ".";
        if (const int silver = static_cast<int>(def.integer((base + "silver").c_str(), 0)); silver > 0 && !silverTaker_(silver, true)) {
            error = "the silver is gone";
            return false;
        }
        quest.errand.words.emplace_back(kStoryPick + std::to_string(step), option);
        completeStep(quest, def, step);
        giveLogs(def, (base + "logs").c_str(), playTalk(def, base + "scene", step));
        return true;
    }
    error = options.empty() ? "that quest has no choice waiting" : "there is no such answer";
    return false;
}

void QuestSystem::tell(const std::string& kind, const std::string& text, bool bad) {
    if (const Def* def = defs_.find("Quests", kind)) {
        letter(*def, text, static_cast<int>(bad ? LetterKind::ThreatBig : LetterKind::NeutralEvent), nullptr);
    }
}

// ---- A village of the story ---------------------------------------------------------------------

StoryVillage* QuestSystem::villageOf(const std::string& kind) {
    return const_cast<StoryVillage*>(village(kind));
}

const StoryVillage* QuestSystem::village(const std::string& kind) const {
    for (const StoryVillage& v : state_.villages) {
        if (v.quest == kind) {
            return &v;
        }
    }
    return nullptr;
}

bool QuestSystem::chiefAlive(const std::string& faction) const {
    return std::any_of(state_.villages.begin(), state_.villages.end(), [&](const StoryVillage& v) { return v.faction == faction && !v.chiefDead; });
}

bool QuestSystem::headWanted(const std::string& faction) const {
    return std::any_of(state_.villages.begin(), state_.villages.end(), [&](const StoryVillage& v) { return v.faction == faction && !v.headTaken; });
}

// The steps at the village: get there before its people come to the colony, kill who leads them, take the head. Whatever goes
// wrong, the next look at it finds a way on: a chief who got away is back home, and a body that is lost has been seen to.
void QuestSystem::stepVillage(Quest& quest, const Def& def, size_t step) {
    StoryVillage* v = villageOf(quest.kind);
    if (v == nullptr) {
        StoryVillage made;
        made.quest = quest.kind;
        made.faction = def.text("village.faction");
        made.name = def.text("village.name");
        made.preferX = static_cast<int>(def.numberAt("village.prefer", 0, -1.0));
        made.preferY = static_cast<int>(def.numberAt("village.prefer", 1, -1.0));
        made.since = now();
        made.tile = villageMaker_ ? villageMaker_(made, static_cast<int>(def.integer("village.minHops", 1)), static_cast<int>(def.integer("village.maxHops", 2))) : -1;
        quest.faction = made.faction;
        quest.points = std::max(static_cast<float>(def.number("village.points", 0.0)), questPointsFor(quest.effort));
        quest.launchAt = now() + static_cast<int64_t>(def.number("village.days", 3.0) * static_cast<double>(kSecondsPerDay));
        quest.deadline = quest.launchAt;
        quest.launched = false;
        state_.villages.push_back(std::move(made));
        v = &state_.villages.back();
    }
    const StoryChiefState chief = chiefReader_ ? chiefReader_(*v) : StoryChiefState{};
    v->chiefDead = v->chiefDead || chief.dead || chief.gone;
    v->headTaken = v->headTaken || chief.headTaken || (v->chiefDead && (chief.lost || chief.gone || !chief.known));
    if (!v->entered && villageReader_ && villageReader_(*v)) {
        v->entered = true;
        quest.launchAt = 0;  // they have other things to do now
        quest.deadline = 0;
    }
    // The three days are up: they come, and their chief with them.
    if (!v->entered && !v->chiefDead && !quest.launched && quest.launchAt > 0 && now() >= quest.launchAt && !holdLaunch(quest)) {
        if (launchRaid(quest)) {
            const Def* faction = defs_.find("Factions", v->faction);
            raids_.joinSquad(quest.squad, faction != nullptr ? faction->text("chief.kind") : std::string());
            quest.deadline = 0;
            letter(def, def.text("village.raidText"), static_cast<int>(LetterKind::NeutralEvent), nullptr);
        } else {
            quest.launched = false;  // nobody could get here: they try again
            quest.launchAt = now() + kSecondsPerHour;
        }
    }
    const auto& squads = raids_.state().squads;
    const bool over = std::none_of(squads.begin(), squads.end(), [&](const Squad& s) { return s.id == quest.squad; });
    if (quest.launched && over && !v->chiefDead && !v->toldAway && !chief.known) {
        v->toldAway = true;
        letter(def, def.text("village.awayText"), static_cast<int>(LetterKind::NeutralEvent), nullptr);
    }
    const std::string goal = def.text(storyStepPath(step, "goal").c_str());
    quest.stepsHave[step] = (goal == "Reach" ? v->entered || quest.launched || v->chiefDead : goal == "Kill" ? v->chiefDead : v->headTaken) ? 1 : 0;
}

// ---- Things of the story ------------------------------------------------------------------------

bool QuestSystem::hasItem(const std::string& name) const {
    return std::any_of(state_.items.begin(), state_.items.end(), [&](const QuestItem& i) { return i.name == name; });
}

void QuestSystem::giveItem(const std::string& name) {
    if (!hasItem(name) && defs_.find("QuestItems", name) != nullptr) {
        state_.items.push_back(QuestItem{name, now()});
    }
}

std::string QuestSystem::sceneOf(const Quest& quest, std::string& label) const {
    const Def* def = defs_.find("Quests", quest.kind);
    if (!storyIsChapter(def) || quest.state != QuestState::Active) {
        return std::string();
    }
    const int step = currentStep(quest, *def);
    if (step < 0 || def->text(storyStepPath(static_cast<size_t>(step), "goal").c_str()) != "Scene") {
        return std::string();
    }
    label = def->text(storyStepPath(static_cast<size_t>(step), "button").c_str());
    return def->text(storyStepPath(static_cast<size_t>(step), "scene").c_str());
}

int QuestSystem::checkpointStep(const Quest& quest, std::string& text) const {
    const Def* def = defs_.find("Quests", quest.kind);
    if (!storyIsChapter(def) || quest.state != QuestState::Active) {
        return -1;
    }
    for (size_t i = 0; i < quest.stepsDone.size(); ++i) {
        if (quest.stepsDone[i] != 0) {
            continue;
        }
        if (def->flag(storyStepPath(i, "checkpoint").c_str())) {
            text = def->text(storyStepPath(i, "checkpointText").c_str(), def->label());
            return static_cast<int>(i);
        }
        if (def->flag("inOrder")) {
            break;
        }
    }
    return -1;
}

bool QuestSystem::takeCall(uint32_t id, std::string& scene, std::string& error) {
    Quest* quest = findMutable(id);
    std::string label;
    scene = quest != nullptr ? sceneOf(*quest, label) : std::string();
    if (scene.empty()) {
        error = "nobody is waiting for an answer";
        return false;
    }
    const Def& def = *defs_.find("Quests", quest->kind);
    completeStep(*quest, def, static_cast<size_t>(currentStep(*quest, def)));
    return true;
}

// ---- Logs and letters -------------------------------------------------------------------------

// What has been read at the story's places goes into the log book, whichever chapter is open.
void QuestSystem::gatherLogs() {
    if (!siteReader_) {
        return;
    }
    for (const DefId id : defs_.idsOfKind("Quests")) {
        const Def& def = defs_.get(id);
        for (size_t i = 0; storyIsChapter(&def) && i < def.count("sites"); ++i) {
            const std::string base = "sites." + std::to_string(i) + ".";
            StorySiteState site;
            if (!siteReader_(def.text((base + "key").c_str()), site) || site.cluesRead.empty()) {
                continue;
            }
            for (size_t n = 0; n < def.count((base + "clues").c_str()); ++n) {
                if (const std::string name = def.textAt((base + "clues").c_str(), n); storyHas(site.cluesRead, name)) {
                    giveLog(name);
                }
            }
        }
    }
}

void QuestSystem::giveLog(const std::string& name, bool played) {
    const Def* def = defs_.find("StoryLogs", name);
    if (def == nullptr || std::any_of(state_.logs.begin(), state_.logs.end(), [&](const FoundLog& log) { return log.name == name; })) {
        return;
    }
    state_.logs.push_back(FoundLog{name, now(), false});
    if (events_ != nullptr) {
        Event e;
        e.type = EventType::StoryLogFound;
        e.count = played ? 1 : 0;
        e.def = defs_.idOf("StoryLogs", name);
        e.message = def->label();
        events_->push_back(std::move(e));
    }
}

void QuestSystem::giveLogs(const Def& def, const char* list, bool played) {
    for (size_t i = 0; i < def.count(list); ++i) {
        giveLog(def.textAt(list, i), played);
    }
}

bool QuestSystem::playTalk(const Def& def, const std::string& scenePath, size_t step) {
    const std::string scene = def.text(scenePath.c_str());
    std::string who = def.text(storyStepPath(step, "who").c_str());
    const std::string with = storyStepPath(step, "with");  // more than one of them, in the order of the scene's `people`
    for (size_t i = 0; i < def.count(with.c_str()); ++i) {
        who = (i == 0 ? std::string() : who + ",") + def.textAt(with.c_str(), i);
    }
    return !scene.empty() && talker_ && talker_(scene, who);
}

bool QuestSystem::readLog(const std::string& name, std::string& error) {
    for (FoundLog& log : state_.logs) {
        if (log.name == name) {
            log.read = true;
            return true;
        }
    }
    error = "no log '" + name + "' has been found";
    return false;
}

void QuestSystem::letter(const Def& def, const std::string& text, int kind, const Quest* quest) {
    if (events_ == nullptr || text.empty()) {
        return;
    }
    Event e;
    e.type = EventType::Letter;
    e.def = defs_.idOf("Quests", def.defName());
    e.message = text;
    e.count = kind;
    StorySiteState site;
    std::string label;
    if (quest != nullptr && storySite(*quest, site, label) && site.home && site.placed) {
        e.cell = CellPos{static_cast<int>(std::floor(site.x)), static_cast<int>(std::floor(site.y)), 0};
    }
    events_->push_back(std::move(e));
}

// ---- Chapters ---------------------------------------------------------------------------------

bool QuestSystem::beginStory(const std::string& kind, std::string& error) {
    const Def* def = defs_.find("Quests", kind);
    if (!storyIsChapter(def) || !def->flag("story")) {
        error = "there is no story chapter '" + kind + "'";
        return false;
    }
    if (std::any_of(state_.quests.begin(), state_.quests.end(), [&](const Quest& q) { return q.kind == kind; })) {
        error = "the chapter '" + kind + "' has been started already";
        return false;
    }
    state_.storyBegun = true;
    Quest q;
    q.id = state_.next++;
    q.kind = kind;
    q.state = QuestState::Active;
    q.offeredAt = now();
    q.acceptedAt = now();
    q.stepAt = now();
    q.effort = static_cast<int>(def->integer("effort", 0));
    q.stepsDone.assign(def->count("steps"), 0);
    state_.quests.push_back(q);
    askSites(*def, false);
    emit(EventType::QuestAccepted, state_.quests.back(), nullptr);
    giveLogs(*def, "logs");
    letter(*def, def->text("text"), static_cast<int>(LetterKind::NeutralEvent), &state_.quests.back());
    return true;
}

bool QuestSystem::advanceStory(std::string& error) {
    const Quest* open = storyQuest();
    if (open == nullptr) {
        error = "no story chapter is under way";
        return false;
    }
    Quest* quest = findMutable(open->id);
    std::fill(quest->stepsDone.begin(), quest->stepsDone.end(), static_cast<uint8_t>(1));
    // Everything written at its places counts as found.
    const Def* def = defs_.find("Quests", quest->kind);
    for (size_t i = 0; i < def->count("sites"); ++i) {
        giveLogs(*def, ("sites." + std::to_string(i) + ".clues").c_str());
    }
    return true;
}

bool QuestSystem::advanceStep(std::string& error) {
    const Quest* open = storyQuest();
    const Def* def = open != nullptr ? defs_.find("Quests", open->kind) : nullptr;
    const int step = def != nullptr ? currentStep(*open, *def) : -1;
    if (step < 0) {
        error = "no story step is under way";
        return false;
    }
    Quest* quest = findMutable(open->id);
    if (StoryVillage* v = villageOf(quest->kind)) {
        const std::string goal = def->text(storyStepPath(static_cast<size_t>(step), "goal").c_str());
        v->chiefDead = v->chiefDead || goal == "Kill";
        v->headTaken = v->headTaken || goal == "Head";
    }
    completeStep(*quest, *def, static_cast<size_t>(step));
    return true;
}

// Quests that begin by themselves once somebody comes upon the place they are about (`whenFound`: its key).
void QuestSystem::foundPlaces() {
    if (!siteReader_ || story_.empty()) {
        return;
    }
    for (const DefId id : defs_.idsOfKind("Quests")) {
        const Def& def = defs_.get(id);
        const std::string key = def.text("whenFound");
        StorySiteState place;
        if (!key.empty() && std::none_of(state_.quests.begin(), state_.quests.end(), [&](const Quest& q) { return q.kind == def.defName(); }) &&
            siteReader_(key, place) && place.found) {
            std::string error;
            beginStory(def.defName(), error);
        }
    }
    beginNext();
}

void QuestSystem::finishStory(uint32_t id) {
    Quest* quest = findMutable(id);
    const Def* def = quest != nullptr ? defs_.find("Quests", quest->kind) : nullptr;
    if (def == nullptr) {
        return;
    }
    const std::string kind = quest->kind;
    pay(*quest);
    finish(*quest, QuestState::Completed, "done");
    if (const int points = static_cast<int>(def->integer("talentPoints", 0)); points > 0 && pointGiver_) {
        pointGiver_(points);
    }
    giveLogs(*def, "doneLogs");
    for (size_t i = 0; i < def->count("itemsTurn"); ++i) {  // what one of the story's things has become: {"from", "to"}
        const std::string at = "itemsTurn." + std::to_string(i) + ".";
        std::erase_if(state_.items, [&](const QuestItem& item) { return item.name == def->text((at + "from").c_str()); });
        giveItem(def->text((at + "to").c_str()));
    }
    for (size_t i = 0; teacher_ && researchDone_ && i < def->count("teaches"); ++i) {
        if (const std::string project = def->textAt("teaches", i); !researchDone_(project)) {
            teacher_(project);
            break;
        }
    }
    if (const std::string persona = def->text("persona"); !persona.empty()) {
        givePersona(persona);
    }
    letter(*def, def->text("doneText"), static_cast<int>(LetterKind::PositiveEvent), nullptr);
    // `quest` may move from here on: the list grows.
    for (size_t i = 0; i < def->count("then"); ++i) {
        startFollowUp(def->textAt("then", i));
    }
    beginNext();
}

// Every chapter whose turn has come. Also looked at now and then by itself: a save from before a chapter was put in between
// two others gets it as well.
void QuestSystem::beginNext() {
    for (const DefId next : defs_.idsOfKind("Quests")) {
        const Def& def = defs_.get(next);
        const std::string after = def.text("after");
        if (def.flag("held")) {
            continue;  // not finished: only tests and the developer menu begin it
        }
        if (def.flag("inCity") && (!cityReader_ || !cityReader_("Visit", std::string(), std::string()).exists)) {
            continue;  // this world has no such city: the story waits
        }
        if (!after.empty() && storyIsChapter(&def) && storyDone(after) &&
            std::none_of(state_.quests.begin(), state_.quests.end(), [&](const Quest& q) { return q.kind == def.defName(); })) {
            std::string error;
            beginStory(def.defName(), error);
        }
    }
}

std::string QuestSystem::whyNotUse(const std::string& site, const std::string& use) const {
    for (const DefId id : defs_.idsOfKind("Quests")) {
        const Def& def = defs_.get(id);
        for (size_t i = 0; storyIsChapter(&def) && i < def.count("steps"); ++i) {
            if (def.text(storyStepPath(i, "goal").c_str()) != "Use" || def.text(storyStepPath(i, "site").c_str()) != site ||
                def.text(storyStepPath(i, "use").c_str()) != use) {
                continue;
            }
            const bool begun = std::any_of(state_.quests.begin(), state_.quests.end(), [&](const Quest& q) {
                // Its turn has come: every step before it is done, where they go in order.
                return q.kind == def.defName() && (!def.flag("inOrder") || std::all_of(q.stepsDone.begin(), q.stepsDone.begin() + static_cast<std::ptrdiff_t>(std::min(i, q.stepsDone.size())),
                                                                                        [](uint8_t done) { return done != 0; }));
            });
            return begun ? std::string() : def.text(storyStepPath(i, "notYet").c_str(), "it does nothing yet");
        }
    }
    return std::string();
}

void QuestSystem::startFollowUp(const std::string& kind) {
    // A raid that comes of the story (a Defend quest nobody is asked about): its size follows its effort, and is never under
    // its own least.
    const Def* def = defs_.find("Quests", kind);
    if (def == nullptr || def->text("questType") != "Defend") {
        return;
    }
    Quest q;
    q.id = state_.next++;
    q.kind = kind;
    q.state = QuestState::Active;
    q.offeredAt = now();
    q.acceptedAt = now();
    q.faction = raids_.foeNow(def->text("faction", "Pirate"));
    const auto between = [&](const char* low, const char* high, float fallback) {
        const float a = static_cast<float>(def->number(low, fallback));
        const float b = std::max(a, static_cast<float>(def->number(high, a)));
        return a + rng_.unit() * (b - a);
    };
    q.effort = static_cast<int>(def->integer("effort", 0));
    q.points = std::max(between("points.0", "points.1", 100.0f), questPointsFor(q.effort));
    q.launchAt = now() + static_cast<int64_t>(between("delayHours.0", "delayHours.1", 48.0f) * static_cast<float>(kSecondsPerHour));
    q.deadline = q.launchAt + static_cast<int64_t>(def->number("deadlineHours", 24.0) * static_cast<double>(kSecondsPerHour));
    state_.quests.push_back(q);
    emit(EventType::QuestAccepted, state_.quests.back(), nullptr);
    letter(*def, def->text("text"), static_cast<int>(LetterKind::NegativeEvent), nullptr);
}

}  // namespace colony
