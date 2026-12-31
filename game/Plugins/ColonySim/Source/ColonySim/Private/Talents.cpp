#include "ColonySim/Talents.h"

#include "ColonySim/Colonist.h"
#include "ColonySim/Combat.h"
#include "ColonySim/Events.h"
#include "ColonySim/Hash.h"
#include "ColonySim/Health.h"
#include "ColonySim/JobType.h"
#include "ColonySim/Things.h"

#include <algorithm>
#include <cmath>

namespace colony {

namespace {

constexpr double kTalentStepsPerSecond = 30.0;

int talentSteps(double seconds) { return std::max(0, static_cast<int>(std::lround(seconds * kTalentStepsPerSecond))); }

// A toggle's charge is gone from here on: so many small shares never add up to exactly 1.
constexpr float kTalentEmpty = 0.9999f;

// What one step of a toggle uses up. The world goes at `worldSpeed`, so a second of the player's is that much fewer steps.
float talentDrain(const TalentMove& move) { return static_cast<float>(move.drain / (kTalentStepsPerSecond * move.worldSpeed)); }

std::vector<double> talentList(const Def& def, const std::string& path) {
    std::vector<double> out;
    for (size_t i = 0; i < def.count(path.c_str()); ++i) {
        out.push_back(def.number((path + "." + std::to_string(i)).c_str()));
    }
    return out;
}

}  // namespace

double TalentMove::at(const std::vector<double>& list, int rank) {
    return list.empty() || rank <= 0 ? 0.0 : list[std::min(list.size(), static_cast<size_t>(rank)) - 1];
}

TalentRules TalentRules::read(const TunedDefs& defs) {
    TalentRules r;
    const Def* rules = defs.find("Rules", "TalentRules");
    if (rules == nullptr) {
        return r;
    }
    r.present = true;
    r.xpFirstPoint = std::max<int64_t>(1, rules->integer("xpFirstPoint", r.xpFirstPoint));
    r.xpGrowthPerPoint = std::max<int64_t>(0, rules->integer("xpGrowthPerPoint", r.xpGrowthPerPoint));
    r.maxPoints = std::max(0, static_cast<int>(rules->integer("maxPoints", r.maxPoints)));
    r.hpPerLevel = std::max(0.0, rules->number("hpPerLevel", r.hpPerLevel));
    r.traitPointsPerLevel = std::max(0, static_cast<int>(rules->integer("traitPointsPerLevel", r.traitPointsPerLevel)));
    r.unlockedBy = rules->text("unlockedBy");
    r.lockedText = rules->text("lockedText", "You can't learn talents yet.");
    r.minFactor = rules->number("minFactor", r.minFactor);
    r.killSteps = talentSteps(rules->number("killSeconds", r.killSteps / kTalentStepsPerSecond));
    r.stillSteps = std::max(1, talentSteps(rules->number("stillSeconds", r.stillSteps / kTalentStepsPerSecond)));
    for (const std::string& job : rules->keys("jobXp")) {
        r.jobXp[job] = rules->integer(("jobXp." + job).c_str(), 0);
    }
    r.shotXp = rules->integer("combatXp.shot", 0);
    r.meleeHitXp = rules->integer("combatXp.meleeHit", 0);
    r.hurtBelow = rules->number("hurtBelow", r.hurtBelow);
    for (size_t i = 0; i < rules->count("trees"); ++i) {
        const std::string at = "trees." + std::to_string(i);
        Tree tree;
        tree.name = rules->text((at + ".name").c_str());
        tree.label = rules->text((at + ".label").c_str(), tree.name);
        tree.description = rules->text((at + ".description").c_str());
        r.trees.push_back(std::move(tree));
    }
    return r;
}

TalentSystem::TalentSystem(Things& things, const DefDatabase& defs) : things_(things), defs_(defs) {
    readNumbers(defs);
}

void TalentSystem::readNumbers(const TunedDefs& defs) {
    rules_ = TalentRules::read(defs);
    talents_.clear();
    for (const DefId id : defs.idsOfKind("Talents")) {
        const Def& def = defs.get(id);
        TalentDef t;
        t.def = id;
        t.defName = def.defName();
        t.tree = def.text("tree");
        if (const std::string stat = def.text("stat"); !stat.empty()) {
            t.stats.emplace_back(stat, def.number("perRank"));
        }
        for (const std::string& stat : def.keys("stats")) {
            t.stats.emplace_back(stat, def.number(("stats." + stat).c_str()));
        }
        t.maxRank = std::max(1, static_cast<int>(def.integer("maxRank", 1)));
        t.cost = std::max(1, static_cast<int>(def.integer("cost", 1)));
        t.story = def.text("story");
        t.treeRanks = std::max(0, static_cast<int>(def.integer("treeRanks", 0)));
        const std::string when = def.text("when");
        t.when = when == "kill" ? TalentWhen::Kill : when == "still" ? TalentWhen::Still : when == "hurt" ? TalentWhen::Hurt : TalentWhen::Always;
        t.move.toggle = def.has("toggle");
        t.isMove = def.has("move") || t.move.toggle;
        if (t.move.toggle) {
            t.move.drain = std::max(0.0, def.number("toggle.drain", t.move.drain));
            t.move.refill = std::max(0.1, def.number("toggle.refill", t.move.refill));
            t.move.worldSpeed = std::clamp(def.number("toggle.worldSpeed", t.move.worldSpeed), 0.05, 1.0);
        } else if (t.isMove) {
            t.move.cooldown = talentList(def, "move.cooldown");
            t.move.seconds = talentList(def, "move.seconds");
            t.move.heal = talentList(def, "move.heal");
            t.move.barrier = talentList(def, "move.barrier");
            t.move.radius = talentList(def, "move.radius");
            t.move.knockSeconds = talentList(def, "move.knockSeconds");
            for (const std::string& stat : def.keys("move.stats")) {
                t.move.stats.emplace_back(stat, talentList(def, "move.stats." + stat));
            }
            std::sort(t.move.stats.begin(), t.move.stats.end());
        }
        for (const std::string& key : def.keys("requires")) {
            t.needs.emplace_back(key, static_cast<int>(def.integer(("requires." + key).c_str(), 1)));
        }
        talents_.push_back(std::move(t));
    }
}

const TalentDef* TalentSystem::find(const std::string& defName) const {
    for (const TalentDef& t : talents_) {
        if (t.defName == defName) {
            return &t;
        }
    }
    return nullptr;
}

bool TalentSystem::eligible(Entity pawn) const {
    if (!things_.exists(pawn)) {
        return false;
    }
    const Colonist* colonist = things_.registry().try_get<Colonist>(pawn);
    return colonist != nullptr && colonist->protagonist;
}

const TalentState* TalentSystem::state(Entity pawn) const {
    const auto it = states_.find(pawn);
    return it == states_.end() ? nullptr : &it->second;
}

int64_t TalentSystem::xpForPoints(int n) const {
    if (n <= 0) {
        return 0;
    }
    // n points: first + (first + g) + ... = n x first + g x n (n - 1) / 2.
    return static_cast<int64_t>(n) * rules_.xpFirstPoint + rules_.xpGrowthPerPoint * (static_cast<int64_t>(n) * (n - 1) / 2);
}

int TalentSystem::pointsEarned(Entity pawn) const {
    const TalentState* s = state(pawn);
    if (s == nullptr) {
        return 0;
    }
    int n = 0;
    while (n < rules_.maxPoints && xpForPoints(n + 1) <= s->xp) {
        ++n;
    }
    return n;
}

int TalentSystem::bonusPoints(Entity pawn) const {
    const TalentState* s = state(pawn);
    return s != nullptr ? s->bonusPoints : 0;
}

int TalentSystem::pointsSpent(Entity pawn) const {
    const TalentState* s = state(pawn);
    int spent = 0;
    if (s != nullptr) {
        for (const auto& [name, rank] : s->ranks) {
            if (const TalentDef* t = find(name)) {
                spent += t->cost * rank;
            }
        }
    }
    return spent;
}

int TalentSystem::rank(Entity pawn, const std::string& talent) const {
    const TalentState* s = state(pawn);
    if (s == nullptr) {
        return 0;
    }
    const auto it = s->ranks.find(talent);
    return it == s->ranks.end() ? 0 : it->second;
}

int TalentSystem::treeRanks(Entity pawn, const std::string& tree) const {
    int sum = 0;
    if (const TalentState* s = state(pawn)) {
        for (const auto& [name, rank] : s->ranks) {
            if (const TalentDef* t = find(name); t != nullptr && t->tree == tree && (!t->isMove || t->move.toggle)) {
                sum += rank;
            }
        }
    }
    return sum;
}

bool TalentSystem::addXp(Entity pawn, int64_t amount, std::vector<Event>& events, std::string& error) {
    if (!eligible(pawn)) {
        error = "only the protagonist has talents";
        return false;
    }
    if (amount <= 0) {
        error = "talent XP must be more than zero";
        return false;
    }
    const int before = pointsEarned(pawn);
    TalentState& s = states_[pawn];
    s.xp += amount;
    const int after = pointsEarned(pawn);
    applyLevel(pawn);
    for (int p = before; p < after; ++p) {
        Event event;
        event.type = EventType::TalentPoint;
        event.thing = pawn;
        event.def = things_.registry().get<Thing>(pawn).def;
        event.amount = static_cast<float>(pointsFree(pawn));
        events.push_back(std::move(event));
    }
    return true;
}

bool TalentSystem::addPoints(Entity pawn, int count, std::vector<Event>& events, std::string& error) {
    if (!eligible(pawn)) {
        error = "only the protagonist has talents";
        return false;
    }
    if (count <= 0) {
        error = "talent points must be more than zero";
        return false;
    }
    TalentState& s = states_[pawn];
    for (int i = 0; i < count; ++i) {
        ++s.bonusPoints;
        Event event;
        event.type = EventType::TalentPoint;
        event.thing = pawn;
        event.def = things_.registry().get<Thing>(pawn).def;
        event.amount = static_cast<float>(pointsFree(pawn));
        events.push_back(std::move(event));
    }
    return true;
}

void TalentSystem::applyLevel(Entity pawn, bool mark) {
    if (Health* health = things_.registry().try_get<Health>(pawn)) {
        const float want = eligible(pawn) ? static_cast<float>(hpFactor(pawn)) : 1.0f;
        if (health->levelHp != want) {
            health->levelHp = want;
            health->dirty = health->dirty || mark;
        }
    }
}

bool TalentSystem::spend(Entity pawn, const std::string& talent, std::string& error) {
    if (!eligible(pawn)) {
        error = "only the protagonist has talents";
        return false;
    }
    if (shut()) {
        error = rules_.lockedText;
        return false;
    }
    const TalentDef* t = find(talent);
    if (t == nullptr) {
        error = "no talent '" + talent + "'";
        return false;
    }
    if (rank(pawn, talent) >= t->maxRank) {
        error = t->defName + " is at its top rank";
        return false;
    }
    if (storyLocked(*t)) {
        error = "you don't remember " + defs_.get(t->def).label() + " yet";
        return false;
    }
    for (const auto& [need, rankNeeded] : t->needs) {
        if (rank(pawn, need) < rankNeeded) {
            error = t->defName + " needs " + need + " at rank " + std::to_string(rankNeeded);
            return false;
        }
    }
    if (treeRanks(pawn, t->tree) < t->treeRanks) {
        error = t->defName + " needs " + std::to_string(t->treeRanks) + " ranks in its tree";
        return false;
    }
    if (pointsFree(pawn) < t->cost) {
        error = "not enough talent points for " + t->defName;
        return false;
    }
    states_[pawn].ranks[talent] += 1;
    if (Health* health = things_.registry().try_get<Health>(pawn)) {
        health->dirty = true;  // some talents change what its wounds do to it (badEffects)
    }
    return true;
}

bool TalentSystem::canAct(Entity pawn) const {
    const entt::registry& reg = things_.registry();
    const Health* health = reg.try_get<Health>(pawn);
    return things_.spawned(pawn) && !(health != nullptr && health->incapacitated()) && !reg.any_of<KnockedDown, Stunned>(pawn);
}

bool TalentSystem::holdsRanged(Entity pawn) const {
    const Gear* gear = things_.registry().try_get<Gear>(pawn);
    const Thing* weapon = gear != nullptr && gear->weapon != kNoEntity ? things_.registry().try_get<Thing>(gear->weapon) : nullptr;
    return weapon != nullptr && defs_.get(weapon->def).has("verbs");
}

bool TalentSystem::endMove(Entity pawn, const std::string& talent) {
    const TalentDef* t = find(talent);
    const auto s = states_.find(pawn);
    if (t == nullptr || !t->move.toggle || s == states_.end()) {
        return false;
    }
    const auto m = s->second.moves.find(talent);
    if (m == s->second.moves.end() || m->second.active <= 0) {
        return false;
    }
    m->second.active = 0;
    return true;
}

bool TalentSystem::useMove(Entity pawn, const std::string& talent, std::vector<Event>& events, std::string& error) {
    if (!eligible(pawn)) {
        error = "only the protagonist has talents";
        return false;
    }
    const TalentDef* t = find(talent);
    if (t == nullptr || !t->isMove) {
        error = "no talent move '" + talent + "'";
        return false;
    }
    const std::string& label = defs_.get(t->def).label();
    const int rankNow = rank(pawn, talent);
    if (rankNow <= 0) {
        error = "you haven't learned " + label;
        return false;
    }
    const entt::registry& reg = things_.registry();
    if (!canAct(pawn)) {
        error = "you can't do that now";
        return false;
    }
    TalentState& s = states_[pawn];
    if (t->move.toggle && !holdsRanged(pawn)) {
        error = label + " needs a gun or a bow in your hands";
        return false;
    }
    TalentMoveState& m = s.moves[talent];
    if (t->move.toggle) {
        if (m.active > 0) {
            return true;  // on already
        }
        if (m.spent + talentDrain(t->move) > kTalentEmpty) {
            error = label + " is used up";
            return false;
        }
        m.active = 1;
    } else {
        if (m.cooldown > 0) {
            error = label + " isn't ready yet";
            return false;
        }
        m.active = talentSteps(TalentMove::at(t->move.seconds, rankNow));
        m.cooldown = m.cooldownFrom = std::max(1, talentSteps(TalentMove::at(t->move.cooldown, rankNow) * statFactor(pawn, "moveCooldown")));
    }
    if (const double barrier = TalentMove::at(t->move.barrier, rankNow); barrier > 0.0) {
        s.barrier = static_cast<float>(barrier);
    }
    MoveEffect effect;
    effect.heal = static_cast<float>(TalentMove::at(t->move.heal, rankNow));
    effect.radius = static_cast<float>(TalentMove::at(t->move.radius, rankNow));
    effect.knockSteps = talentSteps(TalentMove::at(t->move.knockSeconds, rankNow));

    const Position& at = reg.get<Position>(pawn);
    Event event;
    event.type = EventType::TalentMoveUsed;
    event.thing = pawn;
    event.def = t->def;
    event.amount = effect.radius;
    event.count = m.active;
    event.x = at.x;
    event.y = at.y;
    event.cell = cellOf(at);
    events.push_back(std::move(event));
    if (moveHook_ && (effect.heal > 0.0f || effect.radius > 0.0f)) {
        moveHook_(pawn, effect);
    }
    return true;
}

bool TalentSystem::counts(const TalentState& s, TalentWhen when) const {
    switch (when) {
        case TalentWhen::Kill: return s.killLeft > 0;
        case TalentWhen::Still: return s.stillFor >= rules_.stillSteps;
        case TalentWhen::Hurt: return s.hurt;
        case TalentWhen::Always: break;
    }
    return true;
}

void TalentSystem::step() {
    const entt::registry& reg = things_.registry();
    for (auto& [pawn, s] : states_) {
        if (!things_.exists(pawn) || things_.still(pawn)) {
            continue;
        }
        for (auto it = s.moves.begin(); it != s.moves.end();) {
            TalentMoveState& m = it->second;
            const TalentDef* t = find(it->first);
            if (t != nullptr && t->move.toggle) {
                if (m.active > 0) {
                    m.spent += talentDrain(t->move);
                    if (m.spent >= kTalentEmpty) {
                        m.spent = 1.0f;
                    }
                    if (m.spent >= 1.0f || !canAct(pawn) || !holdsRanged(pawn)) {
                        m.active = 0;
                    }
                } else {
                    m.spent -= static_cast<float>(1.0 / (t->move.refill * kTalentStepsPerSecond * statFactor(pawn, "moveCooldown")));
                }
                it = m.active <= 0 && m.spent <= 1e-6f ? s.moves.erase(it) : std::next(it);
                continue;
            }
            if (m.active > 0 && --m.active == 0 && t != nullptr && !t->move.barrier.empty()) {
                s.barrier = 0.0f;
            }
            m.cooldown = std::max(0, m.cooldown - 1);
            it = m.active <= 0 && m.cooldown <= 0 ? s.moves.erase(it) : std::next(it);
        }
        s.killLeft = std::max(0, s.killLeft - 1);
        if (const Position* at = reg.try_get<Position>(pawn)) {
            const float dx = at->x - s.lastX;
            const float dy = at->y - s.lastY;
            s.stillFor = dx * dx + dy * dy > 1e-6f ? 0 : std::min(s.stillFor + 1, rules_.stillSteps);
            s.lastX = at->x;
            s.lastY = at->y;
        }
        applyLevel(pawn);
        const Health* health = reg.try_get<Health>(pawn);
        s.hurt = health != nullptr && !health->zones.empty() &&
                 *std::min_element(health->zones.begin(), health->zones.end()) < static_cast<float>(rules_.hurtBelow);
    }
}

void TalentSystem::noteKill(Entity killer) {
    if (const auto it = states_.find(killer); it != states_.end()) {
        it->second.killLeft = rules_.killSteps;
    }
}

float TalentSystem::absorb(Entity pawn, float amount) {
    const auto it = states_.find(pawn);
    if (it == states_.end() || it->second.barrier <= 0.0f) {
        return amount;
    }
    const float taken = std::min(it->second.barrier, amount);
    it->second.barrier -= taken;
    return amount - taken;
}

float TalentSystem::barrierFull(Entity pawn) const {
    const TalentState* s = state(pawn);
    if (s != nullptr && s->barrier > 0.0f) {
        for (const auto& [name, m] : s->moves) {
            if (const TalentDef* t = find(name); t != nullptr && m.active > 0 && !t->move.barrier.empty()) {
                return static_cast<float>(TalentMove::at(t->move.barrier, rank(pawn, name)));
            }
        }
    }
    return 0.0f;
}

void TalentSystem::awardJobXp(const std::vector<Event>& events, size_t from, std::vector<Event>& out) {
    if (!rules_.present) {
        return;
    }
    for (size_t i = from; i < events.size(); ++i) {
        const Event& e = events[i];
        if (!eligible(e.thing)) {
            continue;
        }
        int64_t xp = 0;
        if (e.type == EventType::JobEnded && e.message == "done") {
            const auto job = rules_.jobXp.find(jobTypeName(e.job));
            xp = job != rules_.jobXp.end() ? job->second : 0;
        } else if (e.type == EventType::ShotFired) {
            xp = rules_.shotXp;
        } else if (e.type == EventType::MeleeHit && (e.hit == ProjectileHitKind::Pawn || e.hit == ProjectileHitKind::Armor)) {
            xp = rules_.meleeHitXp;
        }
        std::string error;
        if (xp > 0) {
            addXp(e.thing, xp, out, error);
        }
    }
}

double TalentSystem::statFactor(Entity pawn, const char* stat) const {
    return state(pawn) == nullptr ? 1.0 : std::max(rules_.minFactor, 1.0 + statAdded(pawn, stat));
}

double TalentSystem::statAdded(Entity pawn, const char* stat) const {
    const TalentState* s = state(pawn);
    if (s == nullptr) {
        return 0.0;
    }
    double added = 0.0;
    for (const auto& [name, rank] : s->ranks) {
        const TalentDef* t = find(name);
        if (t == nullptr) {
            continue;
        }
        if (!t->isMove) {
            for (const auto& [changed, perRank] : t->stats) {
                if (changed == stat && counts(*s, t->when)) {
                    added += perRank * rank;
                }
            }
        } else if (const auto m = s->moves.find(name); m != s->moves.end() && m->second.active > 0) {
            for (const auto& [changed, byRank] : t->move.stats) {
                if (changed == stat) {
                    added += TalentMove::at(byRank, rank);
                }
            }
        }
    }
    return added;
}

void TalentSystem::prune() {
    for (auto it = states_.begin(); it != states_.end();) {
        it = things_.exists(it->first) ? std::next(it) : states_.erase(it);
    }
}

void TalentSystem::hashState(StateHasher& h) const {
    // Not a pawn that is gone (`prune` forgets it within the hour): a save leaves it out.
    h.add(static_cast<uint64_t>(std::count_if(states_.begin(), states_.end(), [&](const auto& entry) { return things_.exists(entry.first); })));
    for (const auto& [pawn, s] : states_) {
        if (!things_.exists(pawn)) {
            continue;
        }
        h.add(static_cast<uint64_t>(pawn));
        h.add(s.xp);
        h.add(s.bonusPoints);
        h.add(static_cast<uint64_t>(s.ranks.size()));
        for (const auto& [name, rank] : s.ranks) {
            h.add(name.data(), name.size());
            h.add(rank);
        }
        h.add(static_cast<uint64_t>(s.moves.size()));
        for (const auto& [name, m] : s.moves) {
            h.add(name.data(), name.size());
            h.add(m.active);
            h.add(m.cooldown);
            h.add(m.spent);
        }
        h.add(s.barrier);
        h.add(s.killLeft);
        h.add(s.stillFor);
        h.add(s.lastX);
        h.add(s.lastY);
        h.add(s.hurt);
    }
}

}  // namespace colony
