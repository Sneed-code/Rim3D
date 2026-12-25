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

// A place in a def's `sites` that could not be made is asked for again this often (game seconds).
constexpr int64_t kStoryAskAgainSeconds = 3600;

}  // namespace

bool QuestSystem::isStory(const Quest& quest) const {
    const Def* def = defs_.find("Quests", quest.kind);
    return def != nullptr && def->flag("story");
}

int QuestSystem::countOrdinary(QuestState state) const {
    return static_cast<int>(std::count_if(state_.quests.begin(), state_.quests.end(),
                                          [&](const Quest& q) { return q.state == state && !isStory(q); }));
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
    return goal == "Build" || goal == "Crops" || goal == "Bedrooms" || goal == "Storage" ? std::max(1, static_cast<int>(def.integer(storyStepPath(step, "count").c_str(), 1))) : 1;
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
    if (goal == "Crops" || goal == "Bedrooms" || goal == "Storage") {
        return homeCounter_ ? homeCounter_(goal) : 0;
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

std::vector<StoryStepView> QuestSystem::storySteps(const Quest& quest) const {
    std::vector<StoryStepView> out;
    const Def* def = defs_.find("Quests", quest.kind);
    if (!storyIsChapter(def)) {
        return out;
    }
    const bool inOrder = def->flag("inOrder");
    for (size_t i = 0; i < quest.stepsDone.size(); ++i) {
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
    for (size_t i = 0; i < quest.stepsDone.size(); ++i) {
        if (quest.stepsDone[i] == 0) {
            quest.stepsHave[i] = stepHave(*def, i);
        }
        if (quest.stepsDone[i] == 0 && quest.stepsHave[i] >= stepNeed(*def, i)) {
            quest.stepsDone[i] = 1;
            quest.stepAt = now();
            if (events_ != nullptr) {
                Event e;
                e.type = EventType::StoryStepDone;
                e.count = static_cast<int>(quest.id);
                e.def = defs_.idOf("Quests", quest.kind);
                e.amount = static_cast<float>(i);
                e.message = def->text(storyStepPath(i, "label").c_str());
                events_->push_back(std::move(e));
            }
        }
        if (inOrder && quest.stepsDone[i] == 0) {
            break;
        }
    }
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

void QuestSystem::giveLog(const std::string& name) {
    const Def* def = defs_.find("StoryLogs", name);
    if (def == nullptr || std::any_of(state_.logs.begin(), state_.logs.end(), [&](const FoundLog& log) { return log.name == name; })) {
        return;
    }
    state_.logs.push_back(FoundLog{name, now(), false});
    if (events_ != nullptr) {
        Event e;
        e.type = EventType::StoryLogFound;
        e.def = defs_.idOf("StoryLogs", name);
        e.message = def->label();
        events_->push_back(std::move(e));
    }
}

void QuestSystem::giveLogs(const Def& def, const char* list) {
    for (size_t i = 0; i < def.count(list); ++i) {
        giveLog(def.textAt(list, i));
    }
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
            const bool begun = std::any_of(state_.quests.begin(), state_.quests.end(), [&](const Quest& q) { return q.kind == def.defName(); });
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
