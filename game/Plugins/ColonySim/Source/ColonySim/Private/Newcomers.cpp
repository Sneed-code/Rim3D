#include "ColonySim/Newcomers.h"

#include "ColonySim/Clock.h"
#include "ColonySim/Colonist.h"
#include "ColonySim/Defs.h"
#include "ColonySim/Fighters.h"
#include "ColonySim/Hash.h"
#include "ColonySim/Health.h"
#include "ColonySim/Jobs.h"
#include "ColonySim/Letters.h"
#include "ColonySim/Movement.h"
#include "ColonySim/Narrator.h"
#include "ColonySim/Prisoners.h"
#include "ColonySim/Quests.h"
#include "ColonySim/Raids.h"
#include "ColonySim/Random.h"
#include "ColonySim/Sim.h"
#include "ColonySim/Social.h"
#include "ColonySim/Things.h"
#include "ColonySim/Trade.h"

#include <algorithm>
#include <cmath>

namespace colony {

namespace {

constexpr int kNewcomerCheckSeconds = 60;

void newcomerReplace(std::string& text, const std::string& slot, const std::string& with) {
    for (size_t at = text.find(slot); at != std::string::npos; at = text.find(slot, at + with.size())) {
        text.replace(at, slot.size(), with);
    }
}

bool newcomerAlive(const entt::registry& reg, Entity pawn) {
    const Health* h = pawn != kNoEntity && reg.valid(pawn) ? reg.try_get<Health>(pawn) : nullptr;
    return h != nullptr && !h->dead;
}

std::string newcomerName(const entt::registry& reg, Entity pawn) {
    const Colonist* person = pawn != kNoEntity && reg.valid(pawn) ? reg.try_get<Colonist>(pawn) : nullptr;
    return person == nullptr ? std::string("The stranger") : !person->nickName.empty() ? person->nickName : person->firstName;
}

std::string newcomerCase(const Def& def) {
    return def.text("case", "Joins");
}

const Def* newcomerRules(const DefDatabase& defs) {
    return defs.find("Rules", "NewcomerRules");
}

// An entry of `races`, by weight; -1 for none.
int newcomerRace(const Def& rules, Rng& rng) {
    float total = 0.0f;
    const size_t n = rules.count("races");
    const auto weight = [&](size_t i) { return std::max(0.0f, static_cast<float>(rules.number(("races." + std::to_string(i) + ".weight").c_str(), 1.0))); };
    for (size_t i = 0; i < n; ++i) {
        total += weight(i);
    }
    float left = rng.unit() * total;
    for (size_t i = 0; i < n; ++i) {
        left -= weight(i);
        if (left < 0.0f) {
            return static_cast<int>(i);
        }
    }
    return static_cast<int>(n) - 1;
}

int newcomerRaceOf(const Def& rules, const std::string& lineage) {
    for (size_t i = 0; i < rules.count("races"); ++i) {
        if (rules.text(("races." + std::to_string(i) + ".lineage").c_str()) == lineage) {
            return static_cast<int>(i);
        }
    }
    return -1;
}

}  // namespace

const Def* NewcomerSystem::rules() const {
    return newcomerRules(*sim_.defs_);
}

double NewcomerSystem::rule(const char* path, double fallback) const {
    const Def* def = rules();
    return def != nullptr ? def->number(path, fallback) : fallback;
}

int64_t NewcomerSystem::now() const {
    return sim_.time_.seconds;
}

std::string NewcomerSystem::anyRace(const DefDatabase& defs, Rng& rng) {
    const Def* rules = newcomerRules(defs);
    const int race = rules != nullptr ? newcomerRace(*rules, rng) : -1;
    return race < 0 ? std::string() : rules->text(("races." + std::to_string(race) + ".lineage").c_str());
}

// ---- The chance -----------------------------------------------------------------------------------------------------------

int NewcomerSystem::wanted() const {
    const int cap = static_cast<int>(std::lround(sim_.quests_->tuned("newcomers.cap", static_cast<float>(rule("cap", 25.0)))));
    return std::min(cap, static_cast<int>(sim_.time_.day()) + 1);
}

int NewcomerSystem::size() const {
    return sim_.homeCount("People") + sim_.prisoners_->slaveCount();
}

float NewcomerSystem::chanceToday() const {
    const int missing = wanted() - size();
    if (missing <= 0 || rules() == nullptr) {
        return 0.0f;
    }
    const double chance = rule("chance.base", 0.35) + rule("chance.perMissing", 0.08) * (missing - 1);
    return static_cast<float>(std::min(chance, rule("chance.most", 0.9))) * sim_.quests_->tuned("newcomers.chance", 1.0f);
}

void NewcomerSystem::step() {
    if (now() % kNewcomerCheckSeconds != 0 || rules() == nullptr || sim_.home_ != nullptr) {
        return;
    }
    watchOffers();
    if (!sim_.narrator_->running()) {
        return;  // nothing comes by itself in this game
    }
    const int day = static_cast<int>(sim_.time_.day());
    Rng rng(splitMix64(seed_ ^ (static_cast<uint64_t>(day) * 0x9E3779B97F4A7C15ULL)), 29);
    const float from = static_cast<float>(rule("hours.0", 8.0));
    const float at = from + (static_cast<float>(rule("hours.1", 18.0)) - from) * rng.unit();
    const float hour = static_cast<float>(now() % kSecondsPerDay) / static_cast<float>(kSecondsPerHour);
    if (day <= state_.lastDay || hour < at || hour > static_cast<float>(rule("latestHour", 21.0))) {
        return;
    }
    // One thing at a time (narrator.md): while the colony is busy they wait, and if it is all day, nobody comes.
    const auto& quests = sim_.quests_->state().quests;
    const bool waiting = std::any_of(quests.begin(), quests.end(), [&](const Quest& q) { return (q.state == QuestState::Offered || q.state == QuestState::Active) && sim_.quests_->isNewcomer(q); });
    if (waiting || sim_.homeBusy() || sim_.eventsHeld()) {
        return;
    }
    state_.lastDay = day;
    if (stepSeekers() || rng.unit() >= chanceToday()) {
        return;
    }
    uint32_t id = 0;
    std::string ignored;
    come(std::string(), id, ignored);
}

bool NewcomerSystem::manHere() const {
    const entt::registry& reg = sim_.things_->registry();
    for (const auto [pawn, person, pos] : reg.view<const Colonist, const Position>(entt::exclude<Prisoner, Slave, HouseGuest>).each()) {
        if (!person.female && newcomerAlive(reg, pawn) && sim_.fighters_->factionOf(pawn) == kPlayerFaction) {
            return true;
        }
    }
    return false;
}

bool NewcomerSystem::canCome(const Def& def) const {
    const std::string what = newcomerCase(def);
    if (what == "Kin" || sim_.quests_->tuned("kind." + def.defName()) <= 0.0f || static_cast<double>(sim_.time_.day()) < def.number("earliestDay", 0.0)) {
        return false;
    }
    return what != "Mate" || (state_.seekers.empty() && manHere());
}

bool NewcomerSystem::come(const std::string& kind, uint32_t& id, std::string& error) {
    id = 0;
    std::vector<const Def*> kinds;
    for (const DefId d : sim_.defs_->idsOfKind("Quests")) {
        const Def& def = sim_.defs_->get(d);
        if (def.text("questType") == kQuestType && (kind.empty() ? canCome(def) : def.defName() == kind)) {
            kinds.push_back(&def);
        }
    }
    error = "nobody is on the way";
    Rng rng(splitMix64(seed_ ^ 0x6E6577636F6D65ULL ^ static_cast<uint64_t>(now())), 31);
    while (!kinds.empty()) {
        const auto weight = [&](const Def* def) { return kind.empty() ? sim_.quests_->tuned("kind." + def->defName()) : 1.0f; };
        float total = 0.0f;
        for (const Def* def : kinds) {
            total += weight(def);
        }
        float left = rng.unit() * total;
        size_t pick = 0;
        while (pick + 1 < kinds.size() && left >= weight(kinds[pick])) {
            left -= weight(kinds[pick]);
            ++pick;
        }
        const Def& def = *kinds[pick];
        const std::string what = newcomerCase(def);
        const bool came = what == "Slavers" ? slavers(def, error)
                        : what == "Pod"     ? sim_.narrator_->fire(def.text("incident", "RefugeePodCrash"), 0.0f, error)
                                            : sim_.quests_->makeOffer(def, nullptr, id, error);
        if (came) {
            return true;
        }
        kinds.erase(kinds.begin() + static_cast<std::ptrdiff_t>(pick));
    }
    return false;
}

// ---- Who comes, and why --------------------------------------------------------------------------------------------------

// Whose people they pass for until they are the colony's own: somebody it has no quarrel with.
std::string NewcomerSystem::host() const {
    const Def* def = rules();
    for (size_t i = 0; def != nullptr && i < def->count("hosts"); ++i) {
        const std::string name = def->textAt("hosts", i);
        const Def* side = sim_.defs_->find("Factions", name);
        if (side != nullptr && side->flag("canVisit") && sim_.trade_->relation(name) != Relation::Hostile) {
            return name;
        }
    }
    return std::string();
}

const Def* NewcomerSystem::pickTale(const std::string& what, const std::string& race, int room, Rng& rng) const {
    std::vector<const Def*> own;
    for (const DefId id : sim_.defs_->idsOfKind("NewcomerTales")) {
        const Def& def = sim_.defs_->get(id);
        const std::string whose = def.text("lineage");
        if (def.text("case", "Joins") == what && (whose.empty() || whose == race) && def.integer("people", 1) <= room) {
            own.push_back(&def);
        }
    }
    if (own.empty()) {
        return nullptr;
    }
    // The ones not told for the longest time first: of those never told any, else the oldest.
    const auto toldAt = [&](const Def* def) {
        const auto at = std::find(state_.told.rbegin(), state_.told.rend(), def->defName());
        return at == state_.told.rend() ? -1 : static_cast<int>(state_.told.rend() - at);
    };
    int oldest = toldAt(own.front());
    for (const Def* def : own) {
        oldest = std::min(oldest, toldAt(def));
    }
    std::erase_if(own, [&](const Def* def) { return toldAt(def) != oldest; });
    return own[rng.below(static_cast<uint32_t>(own.size()))];
}

bool NewcomerSystem::offer(Quest& quest, const Def& def, std::string& error) {
    const Def* all = rules();
    const std::string side = host();
    if (all == nullptr || side.empty()) {
        error = "nobody can come to the colony now";
        return false;
    }
    const std::string what = newcomerCase(def);
    Rng rng(splitMix64(seed_ ^ (static_cast<uint64_t>(quest.id) << 32) ^ static_cast<uint64_t>(now())), 37);
    const int room = std::max(1, wanted() - size());
    int race = -1;
    const Def* told = nullptr;
    for (int tries = 0; tries < 40 && told == nullptr; ++tries) {
        race = def.has("lineage") ? newcomerRaceOf(*all, def.text("lineage")) : newcomerRace(*all, rng);
        if (race >= 0) {
            told = pickTale(what, all->text(("races." + std::to_string(race) + ".lineage").c_str()), room, rng);
        }
    }
    if (told == nullptr) {
        error = "there is no story for anybody to tell";
        return false;
    }
    const std::string at = "races." + std::to_string(race);
    const std::string lineage = all->text((at + ".lineage").c_str());
    const bool strong = what == "Hunted";
    const std::string list = at + (strong ? ".strong" : ".kinds");
    int people = static_cast<int>(told->integer("people", 1));
    if (what == "Kin") {
        const int low = static_cast<int>(rule("mate.more.0", 1.0));
        people = std::min(room, low + static_cast<int>(rng.below(static_cast<uint32_t>(std::max(1, static_cast<int>(rule("mate.more.1", 2.0)) - low + 1)))));
    }
    const float hours = static_cast<float>(quest.expiresAt - now()) / static_cast<float>(kSecondsPerHour);
    for (int i = 0; i < people; ++i) {
        const std::string kind = all->textAt(list.c_str(), rng.below(static_cast<uint32_t>(std::max<size_t>(1, all->count(list.c_str())))));
        const Entity who = sim_.trade_->sendNewcomer(side, kind, lineage, strong, hours, error);
        if (who == kNoEntity) {
            break;
        }
        entt::registry& reg = sim_.things_->registry();
        if (Colonist* person = reg.try_get<Colonist>(who)) {
            Colonist named = *person;
            person->firstName.clear();  // not taken by itself
            person->nickName.clear();
            sim_.makeNameUnique(named, splitMix64(seed_ ^ quest.id ^ static_cast<uint64_t>(i)));
            *person = std::move(named);
        }
        quest.people.push_back(who);
    }
    if (quest.people.empty()) {
        return false;
    }
    if (strong) {
        quest.faction = sim_.raids_->foeNow(def.text("foe", "Pirate"));
        quest.points = sim_.quests_->rollPoints(std::max(1, quest.effort));
    }
    state_.tales.push_back(NewcomerState::Tale{quest.id, told->defName()});
    state_.told.push_back(told->defName());
    constexpr size_t kTalesKept = 200;
    if (state_.told.size() > kTalesKept) {
        state_.told.erase(state_.told.begin());
    }
    letter(quest, def, "text", static_cast<int>(LetterKind::PositiveEvent));
    return true;
}

// Slavers on their way through, with people to sell for little. An ordinary caravan: no answer needed.
bool NewcomerSystem::slavers(const Def& def, std::string& error) {
    const std::string side = host();
    if (side.empty()) {
        error = "nobody can come to the colony now";
        return false;
    }
    Rng rng(splitMix64(seed_ ^ 0x736C61766572ULL ^ static_cast<uint64_t>(now())), 41);
    const int first = static_cast<int>(rng.below(4));
    bool came = false;
    for (int i = 0; i < 4 && !came; ++i) {
        uint32_t visit = 0;
        came = sim_.trade_->startVisit(side, VisitKind::Caravan, def.text("trader", "PassingSlaver"), (first + i) % 4, visit, error);
    }
    if (!came) {
        return false;
    }
    if (const Def* told = pickTale("Slavers", std::string(), 1000, rng)) {
        state_.told.push_back(told->defName());
        sim_.quests_->letter(def, told->text("scene") + "\n\"" + told->text("said") + "\"", static_cast<int>(LetterKind::NeutralEvent), nullptr);
    }
    return true;
}

// ---- The answer ----------------------------------------------------------------------------------------------------------

bool NewcomerSystem::accept(Quest& quest, const Def& def, std::string& error) {
    entt::registry& reg = sim_.things_->registry();
    const std::string what = newcomerCase(def);
    int joined = 0;
    for (const Entity who : quest.people) {
        if (!newcomerAlive(reg, who) || !sim_.things_->spawned(who) || !reg.all_of<Visitor>(who)) {
            continue;
        }
        sim_.trade_->takeOut(who);
        sim_.fighters_->setFaction(who, kPlayerFaction, error);
        if (!reg.all_of<Worker>(who)) {
            const Colonist* person = reg.try_get<Colonist>(who);
            sim_.jobs_->addWorker(who, person != nullptr ? person->disabledWorkTags : std::vector<std::string>{});
        }
        if (what == "Mate" || what == "Kin") {
            state_.seekers.push_back(NewcomerState::Seeker{who, 0});
        }
        ++joined;
    }
    if (joined == 0) {
        error = "they are gone";
        return false;
    }
    if (what == "Hunted") {
        const double low = def.numberAt("foesInHours", 0, 0.5);
        const double high = std::max(low, def.numberAt("foesInHours", 1, 2.0));
        quest.launchAt = now() + static_cast<int64_t>((low + (high - low) * static_cast<double>(sim_.rng_.unit())) * static_cast<double>(kSecondsPerHour));
        quest.deadline = quest.launchAt + static_cast<int64_t>(def.number("deadlineHours", 24.0) * static_cast<double>(kSecondsPerHour));
    }
    letter(quest, def, "accepted", static_cast<int>(LetterKind::PositiveEvent));
    return true;
}

void NewcomerSystem::turnedAway(const Quest& quest, bool declined) {
    const entt::registry& reg = sim_.things_->registry();
    const Def* def = sim_.defs_->find("Quests", quest.kind);
    if (declined && def != nullptr) {
        letter(quest, *def, "declined", static_cast<int>(LetterKind::NeutralEvent));
    }
    for (const Entity who : quest.people) {
        if (reg.valid(who) && reg.all_of<Visitor>(who)) {
            sim_.trade_->sendHome(who);
        }
    }
}

void NewcomerSystem::step(Quest& quest, const Def& def) {
    if (!quest.launched) {
        if (now() < quest.launchAt || sim_.quests_->holdLaunch(quest)) {
            return;
        }
        if (!sim_.quests_->launchRaid(quest)) {
            sim_.quests_->finish(quest, QuestState::Expired, "nobody came after them");
            return;
        }
        letter(quest, def, "foesCome", static_cast<int>(LetterKind::ThreatBig));
        return;
    }
    const auto& squads = sim_.raids_->state().squads;
    if (std::none_of(squads.begin(), squads.end(), [&](const Squad& s) { return s.id == quest.squad; })) {
        letter(quest, def, "foesGone", static_cast<int>(LetterKind::PositiveEvent));
        sim_.quests_->finish(quest, QuestState::Completed, "the raid is over");
    } else if (now() >= quest.deadline) {
        sim_.quests_->finish(quest, QuestState::Expired, "the raid went on too long");
    }
}

// Somebody who waits for an answer can be killed, arrested or chased off; then there is nothing left to answer.
void NewcomerSystem::watchOffers() {
    const entt::registry& reg = sim_.things_->registry();
    auto& quests = sim_.quests_->state().quests;
    for (Quest& quest : quests) {
        if (quest.state != QuestState::Offered || !sim_.quests_->isNewcomer(quest)) {
            continue;
        }
        if (std::none_of(quest.people.begin(), quest.people.end(), [&](Entity p) { return newcomerAlive(reg, p) && reg.all_of<Visitor>(p); })) {
            sim_.quests_->finish(quest, QuestState::Expired, "they are gone");
        }
    }
    std::erase_if(state_.tales, [&](const NewcomerState::Tale& t) {
        return std::none_of(quests.begin(), quests.end(), [&](const Quest& q) { return q.id == t.quest; });
    });
    // A harpy's seven days run from the day she found him.
    for (NewcomerState::Seeker& seeker : state_.seekers) {
        if (seeker.dueAt > 0 || !newcomerAlive(reg, seeker.pawn)) {
            continue;
        }
        for (const Entity mate : sim_.social_->partners(seeker.pawn)) {
            const Colonist* person = reg.try_get<Colonist>(mate);
            if (person != nullptr && !person->female && newcomerAlive(reg, mate)) {
                seeker.dueAt = now() + static_cast<int64_t>(rule("mate.days", 7.0) * static_cast<double>(kSecondsPerDay));
                break;
            }
        }
    }
}

// Word gets round: more of them come, as soon as there is room in the colony for them.
bool NewcomerSystem::stepSeekers() {
    const entt::registry& reg = sim_.things_->registry();
    std::erase_if(state_.seekers, [&](const NewcomerState::Seeker& s) {
        return !newcomerAlive(reg, s.pawn) || sim_.fighters_->factionOf(s.pawn) != kPlayerFaction;
    });
    const auto due = std::find_if(state_.seekers.begin(), state_.seekers.end(), [&](const NewcomerState::Seeker& s) { return s.dueAt > 0 && now() >= s.dueAt; });
    if (due == state_.seekers.end() || size() >= wanted()) {
        return false;
    }
    for (const DefId d : sim_.defs_->idsOfKind("Quests")) {
        const Def& def = sim_.defs_->get(d);
        if (def.text("questType") != kQuestType || newcomerCase(def) != "Kin") {
            continue;
        }
        uint32_t id = 0;
        std::string ignored;
        if (sim_.quests_->makeOffer(def, nullptr, id, ignored)) {
            state_.seekers.erase(due);  // she has told them
            return true;
        }
        return false;
    }
    return false;
}

bool NewcomerSystem::seeking(Entity pawn) const {
    return std::any_of(state_.seekers.begin(), state_.seekers.end(), [&](const NewcomerState::Seeker& s) { return s.pawn == pawn && s.dueAt == 0; });
}

float NewcomerSystem::seekFactor() const {
    return static_cast<float>(rule("mate.asksMore", 4.0));
}

// ---- Words ---------------------------------------------------------------------------------------------------------------

const Def* NewcomerSystem::tale(const Quest& quest) const {
    const auto it = std::find_if(state_.tales.begin(), state_.tales.end(), [&](const NewcomerState::Tale& t) { return t.quest == quest.id; });
    return it != state_.tales.end() ? sim_.defs_->find("NewcomerTales", it->tale) : nullptr;
}

std::string NewcomerSystem::title(const Quest& quest) const {
    const Def* told = tale(quest);
    const Def* def = sim_.defs_->find("Quests", quest.kind);
    return told != nullptr ? told->label() : def != nullptr ? def->label() : quest.kind;
}

std::string NewcomerSystem::voice(const Quest& quest) const {
    const Def* told = tale(quest);
    return told != nullptr ? told->text("voice") : std::string();
}

std::string NewcomerSystem::race(const Quest& quest) const {
    const Def* told = tale(quest);
    const Def* lineage = told != nullptr ? sim_.defs_->find("Lineages", told->text("lineage")) : nullptr;
    return lineage == nullptr ? std::string() : lineage->defName() == "Baseline" ? std::string("human") : lineage->label();
}

// A text of the one who tells it, else of the quest's def, with {name}, {other}, {he}, {him}, {his} and {foe} put in.
std::string NewcomerSystem::words(const Quest& quest, const std::string& path) const {
    const Def* told = tale(quest);
    const Def* def = sim_.defs_->find("Quests", quest.kind);
    std::string text = told != nullptr ? told->text((path == "text" ? "scene" : path).c_str()) : std::string();
    if (path == "text" && told != nullptr) {
        text += "\n\"" + told->text("said") + "\"";  // on its own: what a voice would say
    }
    if (text.empty() && def != nullptr) {
        text = def->text(path.c_str());
    }
    const entt::registry& reg = sim_.things_->registry();
    const Entity who = quest.people.empty() ? kNoEntity : quest.people[0];
    const Colonist* person = who != kNoEntity && reg.valid(who) ? reg.try_get<Colonist>(who) : nullptr;
    newcomerReplace(text, "{name}", newcomerName(reg, who));
    newcomerReplace(text, "{other}", newcomerName(reg, quest.people.size() > 1 ? quest.people[1] : kNoEntity));
    const bool she = person != nullptr && person->female;
    newcomerReplace(text, "{he}", person == nullptr ? "they" : she ? "she" : "he");
    newcomerReplace(text, "{him}", person == nullptr ? "them" : she ? "her" : "him");
    newcomerReplace(text, "{his}", person == nullptr ? "their" : she ? "her" : "his");
    newcomerReplace(text, "{He}", person == nullptr ? "They" : she ? "She" : "He");
    newcomerReplace(text, "{His}", person == nullptr ? "Their" : she ? "Her" : "His");
    const Def* foe = sim_.defs_->find("Factions", quest.faction);
    newcomerReplace(text, "{foe}", foe != nullptr ? foe->label() : "raiders");
    return text;
}

bool NewcomerSystem::place(const Quest& quest, float& x, float& y, std::string& label) const {
    const entt::registry& reg = sim_.things_->registry();
    const Entity who = quest.people.empty() ? kNoEntity : quest.people[0];
    if (quest.state != QuestState::Offered || !newcomerAlive(reg, who) || !sim_.things_->spawned(who)) {
        return false;
    }
    const Position& at = reg.get<Position>(who);
    x = at.x;
    y = at.y;
    label = newcomerName(reg, who) + ", waiting for an answer";
    return true;
}

void NewcomerSystem::letter(const Quest& quest, const Def& def, const char* path, int kind) const {
    sim_.quests_->letter(def, words(quest, path), kind, nullptr);
}

void NewcomerSystem::hashState(StateHasher& h) const {
    h.add(state_.lastDay);
    for (const NewcomerState::Tale& t : state_.tales) {
        h.add(t.quest);
        h.add(t.tale.data(), t.tale.size());
    }
    h.add(static_cast<uint64_t>(state_.told.size()));
    for (const std::string& told : state_.told) {
        h.add(told.data(), told.size());
    }
    for (const NewcomerState::Seeker& s : state_.seekers) {
        h.add(static_cast<uint32_t>(entt::to_integral(s.pawn)));
        h.add(s.dueAt);
    }
}

}  // namespace colony
