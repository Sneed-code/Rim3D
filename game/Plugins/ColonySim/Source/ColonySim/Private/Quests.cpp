// Quests (task Q1, docs/design/quests.md): offers, answers, the four kinds that need no world travel, rewards.
#include "ColonySim/Quests.h"

#include "ColonySim/Newcomers.h"

#include "ColonySim/Clock.h"
#include "ColonySim/Colonist.h"
#include "ColonySim/Fighters.h"
#include "ColonySim/Hash.h"
#include "ColonySim/Health.h"
#include "ColonySim/Landing.h"
#include "ColonySim/Map.h"
#include "ColonySim/Raids.h"
#include "ColonySim/Random.h"
#include "ColonySim/Regions.h"
#include "ColonySim/Things.h"

#include <algorithm>
#include <set>

namespace colony {

namespace {

// The four kinds a Quests def can have (its "questType").
constexpr const char* kQuestRefugees = "Refugees";
constexpr const char* kQuestWanderer = "Wanderer";
constexpr const char* kQuestStash = "Stash";
constexpr const char* kQuestDefend = "Defend";
// The main story's chapters (Story.cpp), and how often their steps are looked at (game seconds).
constexpr const char* kStoryQuestType = "Story";
constexpr const char* kErrandQuestType = "Errand";
constexpr int64_t kStoryCheckSeconds = 10;
constexpr int64_t kStoryFoundSeconds = 60;

// A number between the def's two-number range `path` (inclusive), or `fallback` if it has none.
int questRollInt(const Def& def, const char* path, Rng& rng, int fallback) {
    const std::string base(path);
    if (def.count(path) < 2) {
        return fallback;
    }
    const int low = static_cast<int>(def.number((base + ".0").c_str(), fallback));
    const int high = std::max(low, static_cast<int>(def.number((base + ".1").c_str(), fallback)));
    return low + static_cast<int>(rng.below(static_cast<uint32_t>(high - low + 1)));
}

float questRollFloat(const Def& def, const char* path, Rng& rng, float fallback) {
    const std::string base(path);
    if (def.count(path) < 2) {
        return fallback;
    }
    const float low = static_cast<float>(def.number((base + ".0").c_str(), fallback));
    const float high = std::max(low, static_cast<float>(def.number((base + ".1").c_str(), fallback)));
    return low + rng.unit() * (high - low);
}

bool questIsOpen(QuestState state) {
    return state == QuestState::Offered || state == QuestState::Active;
}

}  // namespace

const char* questStateName(QuestState state) {
    switch (state) {
        case QuestState::Offered: return "Offered";
        case QuestState::Active: return "Active";
        case QuestState::Completed: return "Completed";
        case QuestState::Failed: return "Failed";
        case QuestState::Declined: return "Declined";
        case QuestState::Expired: return "Expired";
    }
    return "?";
}

QuestRules QuestRules::read(const DefDatabase& defs) {
    QuestRules r;
    const Def* rules = defs.find("Rules", "QuestRules");
    if (rules == nullptr) {
        return r;
    }
    r.present = true;
    const auto num = [&](const char* key, int& out) { out = static_cast<int>(rules->integer(key, out)); };
    num("maxOffered", r.maxOffered);
    num("maxActive", r.maxActive);
    num("historyKept", r.historyKept);
    num("rewardSpread", r.rewardSpread);
    num("deliverySearch", r.deliverySearch);
    num("edgeDepth", r.edgeDepth);
    for (size_t i = 0; i < rules->count("effort"); ++i) {
        const std::string at = "effort." + std::to_string(i) + ".";
        Effort e;
        e.label = rules->text((at + "label").c_str());
        e.who = rules->text((at + "who").c_str());
        e.least = static_cast<int>(rules->numberAt((at + "party").c_str(), 0, 0.0));
        e.most = std::max(e.least, static_cast<int>(rules->numberAt((at + "party").c_str(), 1, 0.0)));
        e.xp = static_cast<int>(rules->integer((at + "xp").c_str(), 0));
        e.enemies = static_cast<float>(rules->number((at + "enemies").c_str(), 1.0));
        e.fromDay = static_cast<int>(rules->integer((at + "fromDay").c_str(), 0));
        r.efforts.push_back(std::move(e));
    }
    r.pointsRoll = std::clamp(static_cast<float>(rules->number("pointsRoll", r.pointsRoll)), 0.0f, 0.9f);
    r.maxOffered = std::max(1, r.maxOffered);
    r.maxActive = std::max(1, r.maxActive);
    r.historyKept = std::max(0, r.historyKept);
    r.edgeDepth = std::max(0, r.edgeDepth);
    return r;
}

QuestSystem::QuestSystem(Things& things, Map& map, RaidSystem& raids, FighterSystem& fighters, HealthSystem& health,
                         const DefDatabase& defs, const GameTime& time, Rng& rng)
    : things_(things), map_(map), raids_(raids), fighters_(fighters), health_(health), defs_(defs), time_(time), rng_(rng), tuning_(defs) {
    rules_ = QuestRules::read(defs_);
}

int64_t QuestSystem::now() const {
    return time_.seconds;
}

const Quest* QuestSystem::find(uint32_t id) const {
    for (const Quest& q : state_.quests) {
        if (q.id == id) {
            return &q;
        }
    }
    return nullptr;
}

Quest* QuestSystem::findMutable(uint32_t id) {
    return const_cast<Quest*>(find(id));
}

int QuestSystem::count(QuestState state) const {
    return static_cast<int>(std::count_if(state_.quests.begin(), state_.quests.end(), [&](const Quest& q) { return q.state == state; }));
}

void QuestSystem::emit(EventType type, const Quest& quest, const char* message) const {
    if (events_ == nullptr) {
        return;
    }
    Event e;
    e.type = type;
    e.count = static_cast<int>(quest.id);
    e.squad = quest.squad;
    e.def = defs_.idOf("Quests", quest.kind);
    e.message = message != nullptr && message[0] != '\0' ? message : quest.kind;
    events_->push_back(std::move(e));
}

const QuestRules::Effort* QuestSystem::effortOf(const Quest& quest) const {
    return quest.effort >= 1 && quest.effort <= static_cast<int>(rules_.efforts.size()) ? &rules_.efforts[static_cast<size_t>(quest.effort) - 1] : nullptr;
}

QuestSystem::Advice QuestSystem::adviceOf(const Quest& quest) const {
    Advice out;
    if (const QuestRules::Effort* effort = effortOf(quest)) {
        out.who = effort->who;
        out.least = effort->least;
        out.most = effort->most;
    }
    if (const Def* def = defs_.find("Quests", quest.kind)) {
        out.text = def->text("advice");
        if (def->count("party") > 0) {
            out.least = std::max(1, static_cast<int>(def->numberAt("party", 0, 1.0)));
            out.most = std::max(out.least, static_cast<int>(def->numberAt("party", 1, out.least)));
            // In the words of the step of effort whose people are as many.
            for (const QuestRules::Effort& e : rules_.efforts) {
                if (e.most >= out.most) {
                    out.who = e.who;
                    break;
                }
            }
        }
    }
    return out;
}

int QuestSystem::xpOf(const Quest& quest) const {
    const QuestRules::Effort* effort = effortOf(quest);
    if (effort == nullptr) {
        return 0;
    }
    const float xp = tuned("xp.effort" + std::to_string(quest.effort), static_cast<float>(effort->xp));
    return static_cast<int>(std::lround(xp * (isStory(quest) ? 1.0f : tuned("xp.factor"))));
}

float QuestSystem::effortEnemies(int effort) const {
    return effort >= 1 && effort <= static_cast<int>(rules_.efforts.size())
               ? tuned("effort.enemies" + std::to_string(effort), rules_.efforts[static_cast<size_t>(effort) - 1].enemies)
               : 1.0f;
}

int QuestSystem::rollEffort(const Def& def) {
    if (def.count("effort") == 0) {
        return 0;
    }
    const int low = std::max(1, static_cast<int>(def.numberAt("effort", 0)));
    int high = std::max(low, static_cast<int>(def.numberAt("effort", def.count("effort") - 1)));
    high = std::min(high, std::max(low, static_cast<int>(rules_.efforts.size())));
    // The heavy ones come later; the lightest of the kind always can.
    while (high > low && high <= static_cast<int>(rules_.efforts.size()) &&
           static_cast<float>(time_.day()) < static_cast<float>(rules_.efforts[static_cast<size_t>(high) - 1].fromDay) * tuned("offers.startFactor")) {
        --high;
    }
    return low + static_cast<int>(rng_.below(static_cast<uint32_t>(high - low + 1)));
}

float QuestSystem::questPointsFor(int effort) const {
    return pointsFor(effort, 1.0f);
}

float QuestSystem::rollPoints(int effort) {
    return pointsFor(effort, rng_.range(1.0f - rules_.pointsRoll, 1.0f + rules_.pointsRoll));
}

float QuestSystem::pointsFor(int effort, float roll) const {
    const float points = std::max(raids_.questPoints() * effortEnemies(effort) * roll, tuned("enemies.least", 50.0f)) * tuned("enemies.factor");
    return std::clamp(points, 35.0f, std::max(35.0f, tuned("enemies.most", 3000.0f)));
}

void QuestSystem::finish(Quest& quest, QuestState state, const char* message) {
    const bool asked = quest.state == QuestState::Offered;
    quest.state = state;
    if (asked && travellers_ != nullptr && isTraveller(quest)) {
        travellers_->turnedAway(quest);
    }
    if (asked && newcomers_ != nullptr && isNewcomer(quest)) {
        newcomers_->turnedAway(quest, state == QuestState::Declined);
    }
    if (const int xp = state == QuestState::Completed && xpGiver_ ? xpOf(quest) : 0; xp > 0) {
        xpGiver_(xp);
    }
    switch (state) {
        case QuestState::Completed: emit(EventType::QuestCompleted, quest, message); break;
        case QuestState::Failed: emit(EventType::QuestFailed, quest, message); break;
        case QuestState::Declined: emit(EventType::QuestDeclined, quest, message); break;
        default: emit(EventType::QuestExpired, quest, message); break;
    }
}

bool QuestSystem::isTraveller(const Quest& quest) const {
    const Def* def = defs_.find("Quests", quest.kind);
    return def != nullptr && def->text("questType") == TravellerSystem::kQuestType;
}

bool QuestSystem::isNewcomer(const Quest& quest) const {
    const Def* def = defs_.find("Quests", quest.kind);
    return def != nullptr && def->text("questType") == NewcomerSystem::kQuestType;
}

bool QuestSystem::isMain(const Quest& quest) const {
    const Def* def = defs_.find("Quests", quest.kind);
    return def != nullptr && def->flag("story") && !def->flag("side");
}

bool QuestSystem::offerTraveller(const std::vector<std::string>& kinds, uint32_t& id, std::string& error) {
    std::vector<const Def*> defs;
    for (const DefId d : defs_.idsOfKind("Quests")) {
        const Def& def = defs_.get(d);
        if (def.text("questType") == TravellerSystem::kQuestType && tuned("kind." + def.defName()) > 0.0f &&
            (kinds.empty() || std::find(kinds.begin(), kinds.end(), def.defName()) != kinds.end())) {
            defs.push_back(&def);
        }
    }
    error = "there is no traveller's quest";
    while (!defs.empty()) {
        float total = 0.0f;
        for (const Def* def : defs) {
            total += tuned("kind." + def->defName());
        }
        float left = rng_.unit() * total;
        size_t pick = 0;
        while (pick + 1 < defs.size() && left >= tuned("kind." + defs[pick]->defName())) {
            left -= tuned("kind." + defs[pick]->defName());
            ++pick;
        }
        if (makeOffer(*defs[pick], nullptr, id, error)) {
            return true;
        }
        defs.erase(defs.begin() + static_cast<std::ptrdiff_t>(pick));
    }
    return false;
}

void QuestSystem::trim() {
    // The finished quests beyond the newest `historyKept` are dropped (the list stays in id order). The story's are kept for good.
    int finished = 0;
    for (const Quest& q : state_.quests) {
        finished += questIsOpen(q.state) || isStory(q) ? 0 : 1;
    }
    for (auto it = state_.quests.begin(); it != state_.quests.end() && finished > rules_.historyKept;) {
        if (!questIsOpen(it->state) && !isStory(*it)) {
            it = state_.quests.erase(it);
            --finished;
        } else {
            ++it;
        }
    }
}

bool QuestSystem::alive(Entity pawn) const {
    if (!things_.exists(pawn)) {
        return false;
    }
    const Health* health = things_.registry().try_get<Health>(pawn);
    return health != nullptr && !health->dead;
}

CellPos QuestSystem::colonyCentre() const {
    const entt::registry& reg = things_.registry();
    double sx = 0.0;
    double sy = 0.0;
    int n = 0;
    for (const auto [pawn, colonist, pos] : reg.view<const Colonist, const Position>().each()) {
        if (fighters_.factionOf(pawn) == kPlayerFaction && alive(pawn)) {
            sx += pos.x;
            sy += pos.y;
            ++n;
        }
    }
    if (n == 0) {
        return CellPos{map_.width() / 2, map_.height() / 2, 0};
    }
    return CellPos{static_cast<int>(sx / n), static_cast<int>(sy / n), 0};
}

bool QuestSystem::nearbyCells(CellPos around, size_t wanted, std::vector<CellPos>& out) const {
    out.clear();
    CellPos start = around;
    start.level = 0;
    if (!map_.inBounds(start)) {
        return false;
    }
    std::vector<CellPos> open{start};
    std::set<int> seen{map_.index(start)};
    for (size_t head = 0; head < open.size() && out.size() < wanted && static_cast<int>(open.size()) < rules_.deliverySearch; ++head) {
        const CellPos c = open[head];
        if (map_.walkable(c) && map_.obstacleDm(c) == 0 && !map_.isDoor(c)) {
            out.push_back(c);
        }
        const CellPos next[4] = {{c.x + 1, c.y, 0}, {c.x - 1, c.y, 0}, {c.x, c.y + 1, 0}, {c.x, c.y - 1, 0}};
        for (const CellPos& n : next) {
            if (map_.inBounds(n) && seen.insert(map_.index(n)).second) {
                open.push_back(n);
            }
        }
    }
    return out.size() >= wanted;
}

bool QuestSystem::edgeCells(size_t wanted, std::vector<CellPos>& out) const {
    // Cells just inside a map edge that can reach the colony; the people arrive together, so the cells come from one spot.
    out.clear();
    const int w = map_.width();
    const int h = map_.height();
    const CellPos centre = colonyCentre();
    Regions& regions = map_.regions();
    const int d = rules_.edgeDepth;
    const int firstSide = static_cast<int>(rng_.below(4));
    for (int attempt = 0; attempt < 160; ++attempt) {
        const int side = (firstSide + attempt / 40) % 4;
        const int along = static_cast<int>(rng_.below(static_cast<uint32_t>(side % 2 == 0 ? w : h)));
        const CellPos guess = side == 0 ? CellPos{along, h - 1 - d, 0}
                            : side == 1 ? CellPos{w - 1 - d, along, 0}
                            : side == 2 ? CellPos{along, d, 0}
                                        : CellPos{d, along, 0};
        std::vector<CellPos> cells;
        if (map_.walkable(guess) && regions.canReach(guess, centre) && nearbyCells(guess, wanted, cells)) {
            out = std::move(cells);
            return true;
        }
    }
    return false;
}

// A kind's own conditions: `needsResearch`, and nothing it names in `notWhileOwned` on the map (or in someone's hands).
bool QuestSystem::wantedNow(const Def& def) const {
    const std::string project = def.text("needsResearch");
    if (!project.empty() && (!researchDone_ || !researchDone_(project))) {
        return false;
    }
    for (size_t i = 0; i < def.count("notWhileOwned"); ++i) {
        const DefId owned = defs_.idOf("Things", def.textAt("notWhileOwned", i));
        for (const auto [e, thing] : things_.registry().view<const Thing>().each()) {
            if (thing.def == owned) {
                return false;
            }
        }
    }
    // `needsRelation`: {"faction": ..., "min": 0 to 2, "max": 0 to 2} (0 hostile, 1 neutral, 2 ally).
    if (const std::string faction = def.text("needsRelation.faction"); !faction.empty() && relation_) {
        const int now = relation_(faction);
        if (now < static_cast<int>(def.number("needsRelation.min", 0)) || now > static_cast<int>(def.number("needsRelation.max", 2))) {
            return false;
        }
    }
    return true;
}

bool QuestSystem::sendShuttle(const Quest& quest, const Def& def, int people) {
    const std::string craft = def.text("shuttle.craft");
    if (landing_ == nullptr || !landing_->available() || craft.empty()) {
        return false;
    }
    const CellPos centre = colonyCentre();
    ShuttleOrder order;
    order.craft = craft;
    order.faction = def.text("shuttle.faction");
    order.quest = quest.id;
    order.passengers.resize(static_cast<size_t>(std::max(0, people)));
    order.nearX = static_cast<float>(centre.x) + 0.5f;
    order.nearY = static_cast<float>(centre.y) + 0.5f;
    order.mustReach = true;
    order.reach = centre;
    order.stayS = landing_->rules().dropStayS;
    uint32_t id = 0;
    std::string why;
    return landing_->land(order, id, why);
}

void QuestSystem::shuttleLanded(uint32_t id, CellPos inside, CellPos door, int people) {
    Quest* quest = findMutable(id);
    if (quest == nullptr || quest->state != QuestState::Active) {
        return;
    }
    if (people > 0 && joinMaker_) {
        std::vector<CellPos> cells;
        if (!nearbyCells(inside, static_cast<size_t>(people), cells)) {
            nearbyCells(door, static_cast<size_t>(people), cells);
        }
        for (size_t i = 0; i < static_cast<size_t>(people) && i < cells.size(); ++i) {
            const uint64_t seed = (static_cast<uint64_t>(rng_.next()) << 32) ^ rng_.next();
            const Entity pawn = joinMaker_(cells[i], seed);
            if (pawn != kNoEntity) {
                quest->people.push_back(pawn);
            }
        }
        std::sort(quest->people.begin(), quest->people.end());
        return;
    }
    if (payAt(*quest, door)) {
        finish(*quest, QuestState::Completed, "delivered");
    } else {
        finish(*quest, QuestState::Failed, "there was no room for the goods");
    }
}

void QuestSystem::shuttleLost(uint32_t id) {
    Quest* quest = findMutable(id);
    if (quest != nullptr && quest->state == QuestState::Active) {
        finish(*quest, QuestState::Failed, "their shuttle was lost");
    }
}

std::vector<std::string> QuestSystem::available() const {
    std::vector<std::string> kinds;
    if (countOrdinary(QuestState::Offered) >= maxOffered()) {
        return kinds;
    }
    int colonists = 0;
    for (const auto [pawn, colonist] : things_.registry().view<const Colonist>().each()) {
        colonists += fighters_.factionOf(pawn) == kPlayerFaction && alive(pawn) ? 1 : 0;
    }
    for (const DefId id : defs_.idsOfKind("Quests")) {
        const Def& def = defs_.get(id);
        if (def.flag("story")) {
            continue;  // the main story's: never offered
        }
        if (def.text("questType") == TravellerSystem::kQuestType || def.text("questType") == NewcomerSystem::kQuestType) {
            continue;  // somebody has to walk up with it: offerTraveller, NewcomerSystem::come
        }
        if (tuned("kind." + def.defName()) <= 0.0f) {
            continue;  // switched off in the tuning menu
        }
        if (def.text("questType") == kErrandQuestType && (errands_ == nullptr || !errands_->canOffer(def))) {
            continue;
        }
        if (static_cast<float>(time_.day()) < static_cast<float>(def.integer("earliestDay", 0)) * tuned("offers.startFactor") || colonists < def.integer("minColonists", 1)) {
            continue;
        }
        const bool taken = std::any_of(state_.quests.begin(), state_.quests.end(),
                                       [&](const Quest& q) { return q.kind == def.defName() && questIsOpen(q.state); });
        if (!taken && wantedNow(def)) {
            kinds.push_back(def.defName());
        }
    }
    return kinds;
}

bool QuestSystem::offer(const std::string& kind, uint32_t& id, std::string& error) {
    return offerKind(kind, nullptr, id, error);
}

std::string QuestSystem::offerText(const Quest& quest) const {
    const Def* def = defs_.find("Quests", quest.kind);
    const std::string own = errands_ != nullptr && def != nullptr && def->text("questType") == kErrandQuestType ? errands_->offerText(quest) : std::string();
    if (travellers_ != nullptr && isTraveller(quest)) {
        return travellers_->words(quest, "text");
    }
    if (newcomers_ != nullptr && isNewcomer(quest)) {
        return newcomers_->words(quest, "text");
    }
    return !own.empty() || def == nullptr ? own : def->text("text");
}

std::string QuestSystem::titleOf(const Quest& quest) const {
    const Def* def = defs_.find("Quests", quest.kind);
    const std::string own = errands_ != nullptr && def != nullptr && def->text("questType") == kErrandQuestType ? errands_->title(quest) : std::string();
    if (newcomers_ != nullptr && isNewcomer(quest)) {
        return newcomers_->title(quest);
    }
    return !own.empty() ? own : def != nullptr ? def->label() : quest.kind;
}

bool QuestSystem::choose(uint32_t id, const std::string& option, std::string& error) {
    Quest* quest = findMutable(id);
    if (quest != nullptr && quest->state == QuestState::Active && isStory(*quest)) {
        return chooseStory(*quest, option, error);
    }
    if (quest == nullptr || quest->state != QuestState::Active || quest->errand.decision.empty() || errands_ == nullptr) {
        error = "that quest has no choice waiting";
        return false;
    }
    return errands_->choose(*quest, option, error);
}

bool QuestSystem::abandon(uint32_t id, std::string& error) {
    Quest* quest = findMutable(id);
    const Def* def = quest != nullptr ? defs_.find("Quests", quest->kind) : nullptr;
    if (def == nullptr || quest->state != QuestState::Active || def->text("questType") != kErrandQuestType || errands_ == nullptr) {
        error = "that quest can't be given up";
        return false;
    }
    return errands_->abandon(*quest, error);
}

bool QuestSystem::offerKind(const std::string& kind, const ErrandDue* again, uint32_t& id, std::string& error) {
    id = 0;
    const Def* def = defs_.find("Quests", kind);
    if (def == nullptr) {
        error = "there is no quest '" + kind + "'";
        return false;
    }
    const std::vector<std::string> kinds = available();
    if (std::find(kinds.begin(), kinds.end(), kind) == kinds.end()) {
        error = countOrdinary(QuestState::Offered) >= maxOffered() ? "too many quests are waiting for an answer"
                                                                : "the quest '" + kind + "' can't be offered now";
        return false;
    }
    return makeOffer(*def, again, id, error);
}

bool QuestSystem::offerNow(const std::string& kind, uint32_t& id, std::string& error) {
    id = 0;
    const Def* def = defs_.find("Quests", kind);
    const bool errand = def != nullptr && def->text("questType") == kErrandQuestType;
    if (def == nullptr || def->flag("story")) {
        error = "there is no side quest '" + kind + "'";
        return false;
    }
    if (newcomers_ != nullptr && def->text("questType") == NewcomerSystem::kQuestType) {
        return newcomers_->come(kind, id, error);
    }
    if (errand && (errands_ == nullptr || !errands_->canOffer(*def))) {
        error = "nobody within reach has work of that kind";
        return false;
    }
    return makeOffer(*def, nullptr, id, error);
}

int QuestSystem::maxOffered() const {
    return static_cast<int>(tuned("offers.maxWaiting", static_cast<float>(rules_.maxOffered)));
}

bool QuestSystem::makeOffer(const Def& kind, const ErrandDue* again, uint32_t& id, std::string& error) {
    const Def* def = &kind;
    Quest q;
    q.id = state_.next++;
    q.kind = kind.defName();
    q.offeredAt = now();
    q.expiresAt = now() + static_cast<int64_t>(questRollFloat(*def, "offerDays", rng_, 3.0f) * tuned("offers.answerFactor") * static_cast<float>(kSecondsPerDay));
    const std::string type = def->text("questType");
    q.effort = rollEffort(*def);
    if (type == kQuestRefugees || type == kQuestDefend) {
        q.faction = raids_.foeNow(def->text("faction", "Pirate"));
        q.points = rollPoints(q.effort);
    }
    q.count = type == kQuestRefugees ? questRollInt(*def, "people", rng_, 2) : type == kQuestWanderer ? 1 : 0;
    for (size_t i = 0; i < def->count("rewards"); ++i) {
        const std::string base = "rewards." + std::to_string(i);
        Quest::Reward r;
        r.thing = def->text((base + ".thing").c_str());
        r.count = static_cast<int>(std::lround(static_cast<float>(questRollInt(*def, (base + ".count").c_str(), rng_, 1)) * tuned("pay.factor")));
        if (r.thing == "Silver") {
            r.count = static_cast<int>(std::lround(static_cast<float>(r.count) * std::max(1.0f, effortEnemies(q.effort))));  // harder work, better pay
        }
        if (r.count > 0 && defs_.idOf("Things", r.thing).valid()) {
            q.rewards.push_back(std::move(r));
        }
    }
    if (type == kErrandQuestType && !errands_->draw(q, *def, again, error)) {
        return false;
    }
    if (type == TravellerSystem::kQuestType && (travellers_ == nullptr || !travellers_->offer(q, *def, error))) {
        return false;
    }
    if (type == NewcomerSystem::kQuestType && (newcomers_ == nullptr || !newcomers_->offer(q, *def, error))) {
        return false;
    }
    id = q.id;
    state_.quests.push_back(std::move(q));
    emit(EventType::QuestOffered, state_.quests.back(), nullptr);
    trim();
    return true;
}

bool QuestSystem::offerRandom(uint32_t& id, std::string& error) {
    id = 0;
    const std::vector<std::string> kinds = available();
    if (kinds.empty()) {
        error = "no quest can be offered now";
        return false;
    }
    float total = 0.0f;
    std::vector<float> weights;
    for (const std::string& kind : kinds) {
        const Def* def = defs_.find("Quests", kind);
        weights.push_back(def != nullptr && def->flag("onlyAsked") ? 0.0f : std::max(0.0f, tuned("kind." + kind)));
        total += weights.back();
    }
    if (total <= 0.0f) {
        error = "no quest can be offered now";
        return false;
    }
    float pick = rng_.unit() * total;
    size_t chosen = kinds.size() - 1;
    for (size_t i = 0; i < kinds.size(); ++i) {
        if (pick < weights[i]) {
            chosen = i;
            break;
        }
        pick -= weights[i];
    }
    return offer(kinds[chosen], id, error);
}

bool QuestSystem::peopleArrive(Quest& quest, int count) {
    if (!joinMaker_) {
        return false;
    }
    std::vector<CellPos> cells;
    if (!edgeCells(static_cast<size_t>(count) * 2, cells)) {
        return false;
    }
    for (int i = 0; i < count; ++i) {
        const uint64_t seed = (static_cast<uint64_t>(rng_.next()) << 32) ^ rng_.next();
        const Entity pawn = joinMaker_(cells[static_cast<size_t>(i) * 2], seed);
        if (pawn != kNoEntity) {
            quest.people.push_back(pawn);
        }
    }
    return !quest.people.empty();
}

bool QuestSystem::accept(uint32_t id, std::string& error) {
    Quest* quest = findMutable(id);
    if (quest == nullptr || quest->state != QuestState::Offered) {
        error = "that quest is not waiting for an answer";
        return false;
    }
    if (!isNewcomer(*quest) && countOrdinary(QuestState::Active) >= static_cast<int>(tuned("offers.maxActive", static_cast<float>(rules_.maxActive)))) {
        error = "too many quests are under way";
        return false;
    }
    const Def* def = defs_.find("Quests", quest->kind);
    if (def == nullptr) {
        error = "the quest's def is gone";
        return false;
    }
    const std::string type = def->text("questType");
    bool flown = false;  // the goods come by shuttle and the quest ends when they are here
    if (type == kQuestRefugees || type == kQuestWanderer) {
        if (!(type == kQuestRefugees && sendShuttle(*quest, *def, quest->count)) && !peopleArrive(*quest, quest->count)) {
            error = "nobody could reach the colony";
            return false;
        }
    } else if (type == kQuestStash && sendShuttle(*quest, *def, 0)) {
        flown = true;
    } else if (type == kQuestStash) {
        if (!pay(*quest)) {
            error = "there is no room to deliver the goods";
            return false;
        }
    } else if (type == kErrandQuestType) {
        if (errands_ == nullptr || !errands_->accept(*quest, error)) {
            return false;
        }
    } else if (type == TravellerSystem::kQuestType) {
        if (travellers_ == nullptr || !travellers_->accept(*quest, *def, error)) {
            return false;
        }
    } else if (type == NewcomerSystem::kQuestType) {
        if (newcomers_ == nullptr || !newcomers_->accept(*quest, *def, error)) {
            return false;
        }
    }
    quest->state = QuestState::Active;
    quest->acceptedAt = now();
    emit(EventType::QuestAccepted, *quest, nullptr);
    if (type == kQuestRefugees || type == kQuestDefend) {
        quest->launchAt = now() + static_cast<int64_t>(questRollFloat(*def, "delayHours", rng_, 2.0f) * static_cast<float>(kSecondsPerHour));
        quest->deadline = quest->launchAt + static_cast<int64_t>(def->number("deadlineHours", 24.0) * kSecondsPerHour);
    }
    if (type == kQuestWanderer) {
        pay(*quest);
        finish(*quest, QuestState::Completed, "joined");
    } else if (type == kQuestStash && !flown) {
        finish(*quest, QuestState::Completed, "delivered");
    } else if (type == NewcomerSystem::kQuestType && quest->launchAt == 0) {
        finish(*quest, QuestState::Completed, "joined");
    }
    return true;
}

bool QuestSystem::startNow(uint32_t id, std::string& error) {
    if (!accept(id, error)) {
        return false;
    }
    if (Quest* quest = findMutable(id); quest != nullptr && quest->state == QuestState::Active && quest->launchAt > now()) {
        quest->launchAt = now();
    }
    return true;
}

void QuestSystem::dropQuest(uint32_t id) {
    if (Quest* quest = findMutable(id); quest != nullptr && quest->state == QuestState::Active && errands_ != nullptr) {
        const Def* def = defs_.find("Quests", quest->kind);
        if (def != nullptr && def->text("questType") == kErrandQuestType) {
            errands_->drop(*quest);
        }
    }
    std::erase_if(state_.quests, [&](const Quest& q) { return q.id == id; });
}

bool QuestSystem::decline(uint32_t id, std::string& error) {
    Quest* quest = findMutable(id);
    if (quest == nullptr || quest->state != QuestState::Offered) {
        error = "that quest is not waiting for an answer";
        return false;
    }
    finish(*quest, QuestState::Declined, nullptr);
    trim();
    return true;
}

bool QuestSystem::pay(const Quest& quest) {
    CellPos at = colonyCentre();
    at.x = std::min(map_.width() - 1, at.x + rules_.rewardSpread / 2);
    if (landing_ != nullptr) {
        landing_->goodsSpot(at);  // the landing zone, if the player painted one
    }
    return payAt(quest, at);
}

bool QuestSystem::payAt(const Quest& quest, CellPos at) {
    size_t cellsNeeded = 0;
    std::vector<std::pair<DefId, int>> stacks;
    for (const Quest::Reward& r : quest.rewards) {
        const DefId item = defs_.idOf("Things", r.thing);
        if (!item.valid()) {
            continue;
        }
        const int limit = std::max(1, static_cast<int>(defs_.get(item).integer("stackLimit", 1)));
        for (int left = r.count; left > 0; left -= limit) {
            stacks.emplace_back(item, std::min(left, limit));
            ++cellsNeeded;
        }
    }
    if (stacks.empty()) {
        return true;
    }
    std::vector<CellPos> cells;
    // Round the colony's middle, a few metres out so the goods are not under anyone's feet.
    if (!nearbyCells(at, cellsNeeded, cells)) {
        return false;
    }
    for (size_t i = 0; i < stacks.size(); ++i) {
        things_.spawn(stacks[i].first, cells[i], stacks[i].second);
    }
    return true;
}

bool QuestSystem::holdLaunch(Quest& quest) const {
    if (!busy_ || !busy_()) {
        return false;
    }
    constexpr int64_t kQuestHeldSeconds = 600;
    const int64_t later = now() + kQuestHeldSeconds;
    quest.deadline += later - quest.launchAt;
    quest.launchAt = later;
    return true;
}

bool QuestSystem::launchRaid(Quest& quest) {
    std::string error;
    const size_t before = raids_.state().squads.size();
    quest.launched = true;
    const Def* def = defs_.find("Quests", quest.kind);
    const bool byLander = def != nullptr && def->flag("raidByLander");
    if (!raids_.startRaid(quest.faction, quest.points, byLander ? kRaidByLander : -1, error) || raids_.state().squads.size() <= before) {
        return false;
    }
    quest.squad = raids_.state().squads.back().id;
    return true;
}

void QuestSystem::step() {
    if (!story_.empty() && !state_.storyBegun) {
        std::string error;
        beginStory(story_, error);
        state_.storyBegun = true;
    }
    if (now() % kStoryFoundSeconds == 0) {
        foundPlaces();
    }
    if (now() % kStoryCheckSeconds == 0) {
        gatherLogs();
    }
    uint32_t finishedStory = 0;
    // Once a game second is plenty: every deadline here is minutes long at least.
    for (Quest& quest : state_.quests) {
        if (quest.state == QuestState::Offered) {
            if (now() >= quest.expiresAt) {
                finish(quest, QuestState::Expired, nullptr);
            }
            continue;
        }
        if (quest.state != QuestState::Active) {
            continue;
        }
        const Def* def = defs_.find("Quests", quest.kind);
        const std::string type = def != nullptr ? def->text("questType") : std::string();
        if (type == kErrandQuestType) {
            if (errands_ != nullptr) {
                errands_->step(quest);
            }
            continue;
        }
        if (type == TravellerSystem::kQuestType) {
            if (travellers_ != nullptr) {
                travellers_->step(quest, *def);
            }
            continue;
        }
        if (type == NewcomerSystem::kQuestType) {
            if (newcomers_ != nullptr) {
                newcomers_->step(quest, *def);
            }
            continue;
        }
        if (type == kStoryQuestType) {
            if (now() % kStoryCheckSeconds == 0) {
                stepStory(quest);
            }
            if (std::all_of(quest.stepsDone.begin(), quest.stepsDone.end(), [](uint8_t done) { return done != 0; })) {
                finishedStory = quest.id;  // after the loop: the next chapter joins the list
            }
            continue;
        }
        if (type == kQuestRefugees || type == kQuestDefend) {
            if (type == kQuestRefugees && !quest.people.empty() &&
                std::none_of(quest.people.begin(), quest.people.end(), [&](Entity p) { return alive(p); })) {
                finish(quest, QuestState::Failed, "the refugees died");
                continue;
            }
            if (!quest.launched && now() >= quest.launchAt) {
                if (holdLaunch(quest)) {
                    continue;
                }
                if (!launchRaid(quest)) {
                    // Nobody could be sent: the people are the colony's, and the quest ends without a fight.
                    finish(quest, type == kQuestRefugees ? QuestState::Completed : QuestState::Expired, "no raid came");
                    if (quest.state == QuestState::Completed) {
                        pay(quest);
                    }
                }
                continue;
            }
            if (quest.launched) {
                const auto& squads = raids_.state().squads;
                const bool over = std::none_of(squads.begin(), squads.end(), [&](const Squad& s) { return s.id == quest.squad; });
                if (over) {
                    pay(quest);
                    finish(quest, QuestState::Completed, "the raid is over");
                } else if (now() >= quest.deadline) {
                    finish(quest, QuestState::Failed, "the raid went on too long");
                }
            }
        }
    }
    if (finishedStory != 0) {
        finishStory(finishedStory);
    }
    stepPersona();
    if (errands_ != nullptr) {
        errands_->stepAll();  // may add an offer to the list
    }
    trim();
}

void QuestSystem::hashState(StateHasher& h) const {
    h.add(state_.next);
    h.add(static_cast<uint64_t>(state_.quests.size()));
    for (const QuestTune& t : state_.tuning) {
        h.add(t.key.data(), t.key.size());
        h.add(t.value);
    }
    for (const Quest& q : state_.quests) {
        h.add(q.id);
        h.add(q.kind.data(), q.kind.size());
        h.add(static_cast<int>(q.state));
        h.add(q.offeredAt);
        h.add(q.expiresAt);
        h.add(q.acceptedAt);
        h.add(q.launchAt);
        h.add(q.deadline);
        h.add(q.startedAt);
        h.add(q.seenAt);
        h.add(q.committed);
        h.add(q.launched);
        h.add(q.count);
        h.add(q.effort);
        h.add(q.points);
        h.add(q.squad);
        h.add(static_cast<uint64_t>(q.people.size()));
        for (const Entity p : q.people) {
            h.add(static_cast<uint32_t>(entt::to_integral(p)));
        }
        for (const Quest::Reward& r : q.rewards) {
            h.add(r.thing.data(), r.thing.size());
            h.add(r.count);
        }
        for (const uint8_t done : q.stepsDone) {
            h.add(static_cast<int>(done));
        }
        h.add(q.stepAt);
        const Errand& e = q.errand;
        if (e.seed == 0) {
            continue;
        }
        h.add(e.seed);
        for (const std::string* text : {&e.giver, &e.foe, &e.placeKey, &e.placeKind, &e.cargo, &e.twist, &e.decision, &e.ending}) {
            h.add(text->data(), text->size());
        }
        h.add(e.town);
        h.add(e.cargoCount);
        h.add(e.guestOut);
        h.add(e.twistAt);
        h.add(e.decideBy);
        h.add(e.payFactor);
    }
    for (const ErrandRaid& raid : state_.errandRaids) {
        h.add(raid.faction.data(), raid.faction.size());
        h.add(raid.share);
        h.add(raid.at);
    }
    for (const ErrandDue& due : state_.errandsDue) {
        h.add(due.job.data(), due.job.size());
        h.add(due.at);
    }
    h.add(state_.storyBegun);
    for (const FoundLog& log : state_.logs) {
        h.add(log.name.data(), log.name.size());
        h.add(log.at);
        h.add(log.read);
    }
    for (const QuestItem& item : state_.items) {
        h.add(item.name.data(), item.name.size());
        h.add(item.at);
    }
    for (const StoryVillage& v : state_.villages) {
        h.add(v.faction.data(), v.faction.size());
        h.add(v.tile);
        h.add(v.since);
        h.add(v.entered);
        h.add(v.chiefDead);
        h.add(v.headTaken);
        h.add(v.toldAway);
    }
    const PersonaState& persona = state_.persona;
    h.add(persona.name.data(), persona.name.size());
    h.add(persona.quietUntil);
    for (const PersonaSaid& s : persona.said) {
        h.add(s.id.data(), s.id.size());
        h.add(s.at);
        h.add(s.heard);
    }
    for (const std::string& what : persona.happened) {
        h.add(what.data(), what.size());
    }
}

}  // namespace colony
