#include "ColonySim/Narrator.h"

#include "ColonySim/Clock.h"
#include "ColonySim/Hash.h"
#include "ColonySim/Raids.h"
#include "ColonySim/Troops.h"

#include <algorithm>
#include <cmath>
#include <utility>

namespace colony {

namespace {

constexpr const char* kOfferIncident = "QuestOffer";
constexpr float kFirstRaidLate = 6.0f;  // days past its time the first raid may still come: a quest may have held it

float narratorCurve(const std::vector<NarratorRules::Point>& curve, float x) {
    if (curve.empty()) {
        return 0.0f;
    }
    if (x <= curve.front().x) {
        return curve.front().y;
    }
    for (size_t i = 1; i < curve.size(); ++i) {
        if (x <= curve[i].x) {
            const float span = curve[i].x - curve[i - 1].x;
            const float t = span > 0.0f ? (x - curve[i - 1].x) / span : 1.0f;
            return curve[i - 1].y + (curve[i].y - curve[i - 1].y) * t;
        }
    }
    return curve.back().y;
}

void narratorReadCurve(const Def& def, const char* key, std::vector<NarratorRules::Point>& out) {
    const size_t n = def.count(key);
    if (n == 0) {
        return;
    }
    out.clear();
    for (size_t i = 0; i < n; ++i) {
        const std::string base = std::string(key) + "." + std::to_string(i);
        out.push_back(NarratorRules::Point{static_cast<float>(def.number((base + ".0").c_str())),
                                           static_cast<float>(def.number((base + ".1").c_str()))});
    }
}

bool narratorCategoryFrom(const std::string& name, IncidentCategory& out) {
    for (int i = 0; i < kIncidentCategoryCount; ++i) {
        if (name == incidentCategoryName(static_cast<IncidentCategory>(i))) {
            out = static_cast<IncidentCategory>(i);
            return true;
        }
    }
    return false;
}

LetterKind narratorLetterFrom(const std::string& name) {
    for (int i = 0; i <= static_cast<int>(LetterKind::PositiveEvent); ++i) {
        if (name == letterKindName(static_cast<LetterKind>(i))) {
            return static_cast<LetterKind>(i);
        }
    }
    return LetterKind::NeutralEvent;
}

}  // namespace

const char* letterKindName(LetterKind kind) {
    switch (kind) {
        case LetterKind::ThreatBig: return "ThreatBig";
        case LetterKind::NegativeEvent: return "NegativeEvent";
        case LetterKind::NeutralEvent: return "NeutralEvent";
        case LetterKind::PositiveEvent: return "PositiveEvent";
    }
    return "NeutralEvent";
}

const char* incidentCategoryName(IncidentCategory category) {
    switch (category) {
        case IncidentCategory::ThreatBig: return "ThreatBig";
        case IncidentCategory::ThreatSmall: return "ThreatSmall";
        case IncidentCategory::Misc: return "Misc";
        case IncidentCategory::FactionArrival: return "FactionArrival";
        case IncidentCategory::OrbitalVisitor: return "OrbitalVisitor";
        case IncidentCategory::Disease: return "Disease";
        case IncidentCategory::Monster: return "Monster";
    }
    return "Misc";
}

NarratorSystem::NarratorSystem(RaidSystem& raids, const DefDatabase& defs, const GameTime& time, uint64_t seed)
    : raids_(raids), defs_(defs), time_(time), rng_(splitMix64(seed ^ 0x6E61727261746F72ULL)) {
    if (const Def* r = defs_.find("Rules", "NarratorRules")) {
        rules_.defaultNarrator = r->text("defaultNarrator", rules_.defaultNarrator);
        rules_.defaultDifficulty = r->text("defaultDifficulty", rules_.defaultDifficulty);
        narratorReadCurve(*r, "populationIntent", rules_.populationIntent);
        narratorReadCurve(*r, "populationIntentByDay", rules_.populationIntentByDay);
        rules_.minIncidentChanceFactor = static_cast<float>(r->number("minIncidentChanceFactor", rules_.minIncidentChanceFactor));
        rules_.checkSeconds = static_cast<int>(r->integer("checkSeconds", rules_.checkSeconds));
        rules_.checkSeconds = std::max(1, rules_.checkSeconds);
        const auto pace = [&](const char* key, float& out) { out = std::max(0.0f, static_cast<float>(r->number((std::string("pace.") + key).c_str(), out))); };
        pace("hostileDays", rules_.hostileDays);
        pace("friendlyDays", rules_.friendlyDays);
        pace("offerDays", rules_.offerDays);
        pace("overhang", rules_.overhang);
        pace("buildUpDays", rules_.buildUpDays);
        pace("breatherHours", rules_.breatherHours);
        pace("fightHoldHours", rules_.fightHoldHours);
        pace("fightLullHours", rules_.fightLullHours);
        pace("hostileHours", rules_.hostileHours);
        pace("friendlyHours", rules_.friendlyHours);
        pace("retryHours", rules_.retryHours);
    }
    if (const Def* r = defs_.find("Rules", "RaidRules")) {
        minPoints_ = static_cast<float>(r->number("minPoints", minPoints_));
        maxPoints_ = static_cast<float>(r->number("maxPoints", maxPoints_));
    }
    for (const DefId id : defs_.idsOfKind("Incidents")) {
        const Def& def = defs_.get(id);
        Incident inc;
        inc.def = id;
        inc.name = def.defName();
        inc.label = def.label();
        if (!narratorCategoryFrom(def.text("category"), inc.category)) {
            continue;
        }
        inc.letter = narratorLetterFrom(def.text("letter"));
        inc.baseChance = static_cast<float>(def.number("baseChance", 1.0));
        inc.earliestDay = static_cast<float>(def.number("earliestDay", 0.0));
        inc.cooldownDays = static_cast<float>(def.number("cooldownDays", 0.0));
        inc.minColonists = static_cast<int>(def.integer("minColonists", 0));
        inc.hasPoints = def.has("points");
        inc.pointsFactor = static_cast<float>(def.number("points.factor", 1.0));
        inc.pointsMax = static_cast<float>(def.number("points.max", 0.0));
        inc.pointsLeast = static_cast<float>(def.number("haunt.minPoints", def.number("rift.minPoints", 0.0)));
        inc.populationScaled = def.flag("populationScaled");
        incidents_.push_back(std::move(inc));
    }
    const Def* rulesDef = defs_.find("Rules", "NarratorRules");
    for (const DefId id : defs_.idsOfKind("Narrators")) {
        const Def& def = defs_.get(id);
        Narrator n;
        n.def = id;
        n.name = def.defName();
        n.firstThreatDay = static_cast<float>(def.number("threatCycle.firstThreatDay", 0.0));
        for (int c = 0; c < kIncidentCategoryCount; ++c) {
            const std::string key = std::string("mtbDays.") + incidentCategoryName(static_cast<IncidentCategory>(c));
            n.mtbDays[c] = static_cast<float>(def.number(key.c_str(), 0.0));
        }
        const double perCycle = 0.5 * (def.number("threatCycle.incidentsPerCycle.0", 0.0) + def.number("threatCycle.incidentsPerCycle.1", 0.0));
        if (perCycle > 0.0) {
            n.mtbDays[static_cast<size_t>(IncidentCategory::ThreatBig)] =
                static_cast<float>((def.number("threatCycle.onDays", 0.0) + def.number("threatCycle.offDays", 0.0)) / perCycle);
        }
        n.hostilePace = static_cast<float>(def.number("pace.hostile", 1.0));
        n.friendlyPace = static_cast<float>(def.number("pace.friendly", 1.0));
        n.spread = std::clamp(static_cast<float>(def.number("pace.spread", 0.25)), 0.0f, 0.95f);
        n.pointsFactor = static_cast<float>(def.number("pointsFactor", 1.0));
        n.randomPoints = def.count("randomPointsFactor") == 2;
        n.randomPointsMin = static_cast<float>(def.number("randomPointsFactor.0", 1.0));
        n.randomPointsMax = static_cast<float>(def.number("randomPointsFactor.1", 1.0));
        n.minChanceFactor = rules_.minIncidentChanceFactor;
        if (rulesDef != nullptr) {
            const std::string key = "minIncidentChanceFactorByNarrator." + n.name;
            n.minChanceFactor = static_cast<float>(rulesDef->number(key.c_str(), n.minChanceFactor));
        }
        narrators_.push_back(std::move(n));
    }
    if (defs_.find("Difficulties", rules_.defaultDifficulty) != nullptr) {
        state_.difficulty = rules_.defaultDifficulty;
    }
    setWorker("RaidEnemy", [this](IncidentFiring& f) { return raidWorker(f); });
    setWorker("FirstRaid", [this](IncidentFiring& f) { return firstRaidWorker(f); });
}

NarratorSystem::~NarratorSystem() = default;

int64_t NarratorSystem::now() const {
    return time_.seconds;
}

float NarratorSystem::day() const {
    return static_cast<float>(static_cast<double>(now()) / static_cast<double>(kSecondsPerDay));
}

void NarratorSystem::setWorker(const std::string& incident, IncidentWorker worker) {
    for (auto& [name, w] : workers_) {
        if (name == incident) {
            w = std::move(worker);
            return;
        }
    }
    workers_.emplace_back(incident, std::move(worker));
}

void NarratorSystem::setReady(const std::string& incident, IncidentReady ready) {
    for (auto& [name, r] : ready_) {
        if (name == incident) {
            r = std::move(ready);
            return;
        }
    }
    ready_.emplace_back(incident, std::move(ready));
}

bool NarratorSystem::ready(const Incident& inc, float points) const {
    if (inc.pointsLeast > 0.0f && std::clamp(points * inc.pointsFactor, minPoints_, maxPoints_) < inc.pointsLeast) {
        return false;
    }
    const auto it = std::find_if(ready_.begin(), ready_.end(), [&](const auto& r) { return r.first == inc.name; });
    return it == ready_.end() || !it->second || it->second();
}

bool NarratorSystem::hasWorker(const std::string& incident) const {
    return std::any_of(workers_.begin(), workers_.end(), [&](const auto& w) { return w.first == incident && w.second; });
}

const NarratorSystem::Narrator* NarratorSystem::narrator() const {
    for (const Narrator& n : narrators_) {
        if (n.name == state_.narrator) {
            return &n;
        }
    }
    return nullptr;
}

DefId NarratorSystem::narratorDef() const {
    const Narrator* n = narrator();
    return n != nullptr ? n->def : DefId{};
}

DefId NarratorSystem::difficultyDef() const {
    return state_.difficulty.empty() ? DefId{} : defs_.idOf("Difficulties", state_.difficulty);
}

const NarratorSystem::Incident* NarratorSystem::incident(const std::string& name) const {
    for (const Incident& inc : incidents_) {
        if (inc.name == name) {
            return &inc;
        }
    }
    return nullptr;
}

float NarratorSystem::threatScale() const {
    const Def* d = state_.difficulty.empty() ? nullptr : defs_.find("Difficulties", state_.difficulty);
    return d != nullptr ? static_cast<float>(d->number("threatScale", 1.0)) : 1.0f;
}

// The difficulty's say in how fast and how much the colony adapts (raid points).
void NarratorSystem::applyAdaptation() {
    const Def* d = state_.difficulty.empty() ? nullptr : defs_.find("Difficulties", state_.difficulty);
    raids_.setAdaptation(d != nullptr ? static_cast<float>(d->number("adaptationGrowth", 1.0)) : 1.0f,
                         d != nullptr ? static_cast<float>(d->number("adaptationImpact", 1.0)) : 1.0f);
    raids_.setQuestScale(threatScale());
}

float NarratorSystem::diseaseFrequency() const {
    const Def* d = state_.difficulty.empty() ? nullptr : defs_.find("Difficulties", state_.difficulty);
    return d != nullptr ? static_cast<float>(d->number("diseaseFrequency", 1.0)) : 1.0f;
}

void NarratorSystem::setBiome(const std::string& biome) {
    biome_ = defs_.find("Biomes", biome);
    diseaseMtbDays_ = 0.0f;
    if (biome_ == nullptr || !biome_->has("diseases")) {
        return;
    }
    // `diseases` is the wiki's table in percent, and the ones the game doesn't have (mechanites, organ decay, the animals'
    // own) are part of the 100: their share of the outbreaks doesn't come at all.
    float share = 0.0f;
    for (const Incident& inc : incidents_) {
        share += inc.category == IncidentCategory::Disease ? baseWeight(inc) : 0.0f;
    }
    const float days = static_cast<float>(biome_->number("diseaseMtbDays", 0.0));
    diseaseMtbDays_ = share > 0.0f && days > 0.0f ? days * 100.0f / share : 0.0f;
}

float NarratorSystem::baseWeight(const Incident& inc) const {
    if (inc.category != IncidentCategory::Disease || biome_ == nullptr || !biome_->has("diseases")) {
        return inc.baseChance;
    }
    return static_cast<float>(biome_->number(("diseases." + defs_.get(inc.def).text("hediff")).c_str(), 0.0));
}

float NarratorSystem::threatPoints() const {
    const Narrator* n = narrator();
    return raids_.threatPoints(threatScale() * (n != nullptr ? n->pointsFactor : 1.0f));
}

float NarratorSystem::populationFactor() const {
    const Narrator* n = narrator();
    const float floor = n != nullptr ? n->minChanceFactor : rules_.minIncidentChanceFactor;
    const float intent = narratorCurve(rules_.populationIntent, static_cast<float>(raids_.colonistCount()));
    // The push fades in over the first days: neutral (1) at the start, the whole curve later.
    const float fade = narratorCurve(rules_.populationIntentByDay, day());
    return std::max(floor, 1.0f + (intent - 1.0f) * fade);
}

int64_t NarratorSystem::lastFired(const std::string& name) const {
    for (const IncidentFired& f : state_.fired) {
        if (f.incident == name) {
            return f.at;
        }
    }
    return -1;
}

NarratorSystem::Pace NarratorSystem::paceOf(const Incident& inc) const {
    return inc.name == kOfferIncident && questPace_ ? questPace_() : Pace{inc.earliestDay, inc.cooldownDays, baseWeight(inc)};
}

bool NarratorSystem::canHappen(const Incident& inc) const {
    const Pace pace = paceOf(inc);
    if (!hasWorker(inc.name) || day() < pace.earliestDay || raids_.colonistCount() < inc.minColonists) {
        return false;
    }
    const int64_t last = lastFired(inc.name);
    const auto cooldown = static_cast<int64_t>(static_cast<double>(pace.cooldownDays) * static_cast<double>(kSecondsPerDay));
    return last < 0 || now() - last >= cooldown;
}

float NarratorSystem::weight(const std::string& name) const {
    const Incident* inc = incident(name);
    if (inc == nullptr || !canHappen(*inc)) {
        return 0.0f;
    }
    return std::max(0.0f, paceOf(*inc).baseChance * (inc->populationScaled ? populationFactor() : 1.0f) * tuned("incident." + name, 1.0f));
}

float NarratorSystem::pointsFor(const Incident& inc, float points, bool roll) {
    if (points > 0.0f) {
        return points;
    }
    if (!inc.hasPoints) {
        return 0.0f;
    }
    float p = threatPoints();
    const Narrator* n = narrator();
    if (roll && n != nullptr && n->randomPoints) {
        p *= rng_.range(n->randomPointsMin, n->randomPointsMax);
    }
    p = std::max(p * inc.pointsFactor, roll && threatPoints() * inc.pointsFactor >= inc.pointsLeast ? inc.pointsLeast : 0.0f);
    if (inc.pointsMax > 0.0f) {
        p = std::min(p, inc.pointsMax);
    }
    return std::clamp(p, minPoints_, maxPoints_);
}

bool NarratorSystem::happen(const Incident& inc, float points, bool forced, std::string& error) {
    if (peace_ && (inc.category == IncidentCategory::ThreatBig || inc.category == IncidentCategory::ThreatSmall || inc.category == IncidentCategory::Monster)) {
        error = "nobody turns hostile (Developer options), so no " + inc.label;
        return false;
    }
    IncidentWorker* worker = nullptr;
    for (auto& [name, w] : workers_) {
        if (name == inc.name && w) {
            worker = &w;
        }
    }
    if (worker == nullptr) {
        error = "nothing can make a " + inc.label + " happen yet";
        return false;
    }
    IncidentFiring firing;
    firing.incident = inc.name;
    firing.points = pointsFor(inc, points, true);
    firing.forced = forced;
    if (!(*worker)(firing)) {
        error = firing.error.empty() ? "the " + inc.label + " could not happen" : firing.error;
        return false;
    }
    bool found = false;
    for (IncidentFired& f : state_.fired) {
        if (f.incident == inc.name) {
            f.at = now();
            found = true;
        }
    }
    if (!found) {
        state_.fired.push_back(IncidentFired{inc.name, now()});
        std::sort(state_.fired.begin(), state_.fired.end(),
                  [](const IncidentFired& a, const IncidentFired& b) { return a.incident < b.incident; });
    }
    ++state_.incidents;
    if (events_ != nullptr && !firing.silent) {
        Event e;
        e.type = EventType::Letter;
        e.def = inc.def;
        e.message = firing.text.empty() ? inc.label : firing.text;
        e.count = static_cast<int>(inc.letter);
        e.amount = firing.points;
        e.squad = firing.squad;
        if (firing.hasCell) {
            e.cell = firing.cell;
        }
        events_->push_back(std::move(e));
    }
    return true;
}

bool NarratorSystem::isHostile(const Incident& inc) {
    return inc.category == IncidentCategory::ThreatBig || inc.category == IncidentCategory::ThreatSmall || inc.category == IncidentCategory::Disease ||
           inc.category == IncidentCategory::Monster ||
           inc.letter == LetterKind::ThreatBig || inc.letter == LetterKind::NegativeEvent;
}

float NarratorSystem::categoryRate(const Narrator& n, IncidentCategory category) const {
    float mtb = n.mtbDays[static_cast<size_t>(category)];
    if ((category == IncidentCategory::ThreatBig || category == IncidentCategory::Monster) && day() < n.firstThreatDay) {
        return 0.0f;
    }
    float often = 1.0f;
    if (category == IncidentCategory::Disease) {
        often = diseaseFrequency();
        mtb = diseaseMtbDays_ > 0.0f ? diseaseMtbDays_ : mtb;
    }
    return mtb > 0.0f ? often / mtb : 0.0f;
}

bool NarratorSystem::fireSide(const Narrator& n, bool hostile) {
    // A category's rate is shared out among all of it that can happen, whichever side: what is left for this side is its due.
    std::vector<float> each(incidents_.size(), 0.0f);
    float total[kIncidentCategoryCount] = {};
    const float points = hostile ? threatPoints() : 0.0f;
    for (size_t i = 0; i < incidents_.size(); ++i) {
        each[i] = incidents_[i].name == kOfferIncident ? 0.0f : weight(incidents_[i].name);  // offers have a clock of their own
        if (incidents_[i].category == IncidentCategory::Monster && each[i] > 0.0f && !ready(incidents_[i], points)) {
            each[i] = 0.0f;
        }
        total[static_cast<size_t>(incidents_[i].category)] += each[i];
    }
    std::vector<const Incident*> candidates;
    std::vector<float> weights;
    for (size_t i = 0; i < incidents_.size(); ++i) {
        const Incident& inc = incidents_[i];
        const float w = each[i] > 0.0f && isHostile(inc) == hostile
                            ? categoryRate(n, inc.category) * each[i] / total[static_cast<size_t>(inc.category)]
                            : 0.0f;
        if (w > 0.0f) {
            candidates.push_back(&inc);
            weights.push_back(w);
        }
    }
    // The monsters' due comes off bad luck (weather, sickness, a mad animal), never off raids and the other big threats: those
    // come as often as if there were no monsters, and the clock sees to it that there is no more trouble altogether.
    float monsters = 0.0f;
    float luck = 0.0f;
    const auto isLuck = [](const Incident& inc) { return inc.category != IncidentCategory::Monster && inc.category != IncidentCategory::ThreatBig; };
    for (size_t i = 0; i < candidates.size(); ++i) {
        monsters += candidates[i]->category == IncidentCategory::Monster ? weights[i] : 0.0f;
        luck += isLuck(*candidates[i]) ? weights[i] : 0.0f;
    }
    if (monsters > 0.0f && luck > 0.0f) {
        const float left = std::max(0.0f, 1.0f - monsters / luck);
        for (size_t i = 0; i < candidates.size(); ++i) {
            weights[i] *= isLuck(*candidates[i]) ? left : 1.0f;
        }
    }
    // By weight; one that can't happen after all is dropped and another drawn.
    for (;;) {
        float sum = 0.0f;
        for (const float w : weights) {
            sum += w;
        }
        if (sum <= 0.0f) {
            return false;
        }
        float r = rng_.unit() * sum;
        size_t pick = 0;
        for (size_t i = 0; i < weights.size(); ++i) {
            if (weights[i] <= 0.0f) {
                continue;
            }
            pick = i;
            if (r < weights[i]) {
                break;
            }
            r -= weights[i];
        }
        std::string error;
        if (happen(*candidates[pick], 0.0f, false, error)) {
            return true;
        }
        weights[pick] = 0.0f;
    }
}

double NarratorSystem::drawWait(const Narrator& n, bool hostile) {
    return drawDays(n, hostile ? rules_.hostileDays * n.hostilePace : rules_.friendlyDays * n.friendlyPace);
}

double NarratorSystem::drawDays(const Narrator& n, float days) {
    return static_cast<double>(days * rng_.range(1.0f - n.spread, 1.0f + n.spread)) * static_cast<double>(kSecondsPerDay);
}

float NarratorSystem::buildUp() const {
    const float full = rules_.buildUpDays * static_cast<float>(kSecondsPerDay);
    const float part = full > 0.0f ? std::min(1.0f, static_cast<float>(state_.held) / full) : (state_.held > 0.0 ? 1.0f : 0.0f);
    return std::max(0.0f, tuned("events.overhang", rules_.overhang)) * part;
}

int64_t NarratorSystem::dueAt(double left, const char* rate) const {
    const double tick = static_cast<double>(tuned(rate, 1.0f)) * (1.0 + static_cast<double>(buildUp()));
    if (narrator() == nullptr || state_.checkedAt < 0 || left < 0.0 || tick <= 0.0) {
        return -1;
    }
    return state_.checkedAt + static_cast<int64_t>(left / tick);
}

void NarratorSystem::checkIncidents() {
    const Narrator* n = narrator();
    if (n == nullptr) {
        return;
    }
    state_.wealth = raids_.colonyWealth();
    state_.points = threatPoints();
    state_.checkedAt = now();
    if (state_.hostileLeft < 0.0) {
        state_.hostileLeft = drawWait(*n, true);
        state_.friendlyLeft = drawWait(*n, false);
    }
    if (firstDaysQuiet()) {
        return;  // only the traveller, so far
    }
    checkOffer(*n);
    const auto passed = static_cast<double>(rules_.checkSeconds);
    if (hold_ && hold_()) {
        state_.held = std::min(static_cast<double>(rules_.buildUpDays) * static_cast<double>(kSecondsPerDay), state_.held + passed);
        state_.waiting = true;
        return;
    }
    const double faster = static_cast<double>(buildUp());
    const double hostileTick = static_cast<double>(std::max(0.0f, tuned("events.hostileRate", 1.0f))) * (1.0 + faster);
    const double friendlyTick = static_cast<double>(std::max(0.0f, tuned("events.friendlyRate", 1.0f))) * (1.0 + faster);
    if (state_.waiting) {
        state_.waiting = false;
        state_.restUntil = now() + static_cast<int64_t>(tuned("events.breatherHours", rules_.breatherHours) * static_cast<float>(kSecondsPerHour));
    }
    state_.held = std::max(0.0, state_.held - passed * faster);
    state_.hostileLeft = std::max(0.0, state_.hostileLeft - passed * hostileTick);
    state_.friendlyLeft = std::max(0.0, state_.friendlyLeft - passed * friendlyTick);
    if (eventFresh()) {
        return;  // the last one is hardly over: what is due waits for the next check
    }
    const auto retry = static_cast<double>(rules_.retryHours) * static_cast<double>(kSecondsPerHour);
    const auto fresh = [&](float hours) { state_.quietUntil = now() + static_cast<int64_t>(hours * static_cast<float>(kSecondsPerHour)); };
    if (hostileTick > 0.0 && now() >= state_.restUntil) {
        const bool first = checkFirstRaid();
        if (first || (state_.hostileLeft <= 0.0 && fireSide(*n, true))) {
            state_.hostileLeft = drawWait(*n, true);
            fresh(rules_.hostileHours);
            return;
        }
        if (state_.hostileLeft <= 0.0) {
            state_.hostileLeft = retry;
        }
    }
    if (friendlyTick > 0.0 && state_.friendlyLeft <= 0.0) {
        if (fireSide(*n, false)) {
            state_.friendlyLeft = drawWait(*n, false);
            fresh(rules_.friendlyHours);
        } else {
            state_.friendlyLeft = retry;
        }
    }
}

// Word of work comes by itself about every day and a half, more than the colony can do (sneed 2027-01-01: "you'd turn a few down
// even"). It takes nothing from the other friendly events, and being away or on a quest doesn't stop it.
void NarratorSystem::checkOffer(const Narrator& n) {
    const Incident* offer = incident(kOfferIncident);
    if (offer == nullptr || !hasWorker(kOfferIncident)) {
        return;
    }
    if (state_.offerLeft < 0.0) {
        state_.offerLeft = drawDays(n, rules_.offerDays);
    }
    const double rate = static_cast<double>(std::max(0.0f, paceOf(*offer).baseChance * tuned(std::string("incident.") + kOfferIncident, 1.0f)));
    state_.offerLeft = std::max(0.0, state_.offerLeft - static_cast<double>(rules_.checkSeconds) * rate);
    if (rate <= 0.0 || state_.offerLeft > 0.0 || !canHappen(*offer) || (offerHold_ && offerHold_())) {
        return;
    }
    std::string error;
    state_.offerLeft = happen(*offer, 0.0f, false, error) ? drawDays(n, rules_.offerDays)
                                                          : static_cast<double>(rules_.retryHours) * static_cast<double>(kSecondsPerHour) * rate;
}

// A fight that never ends (something stuck behind a wall, a mound beside a corridor) must not stop events for good.
void NarratorSystem::watchFight() {
    if (fight_ && fight_()) {
        state_.fightFrom = state_.fightFrom > 0 ? state_.fightFrom : std::max<int64_t>(1, now());
        state_.fightAt = now();
    } else if (state_.fightFrom > 0 && static_cast<double>(now() - state_.fightAt) >= static_cast<double>(rules_.fightLullHours) * static_cast<double>(kSecondsPerHour)) {
        state_.fightFrom = 0;
        state_.fightAt = 0;
    }
}

bool NarratorSystem::fightHolds() const {
    return fight_ && (state_.fightFrom == 0 || static_cast<double>(now() - state_.fightFrom) < static_cast<double>(rules_.fightHoldHours) * static_cast<double>(kSecondsPerHour)) &&
           fight_();
}

void NarratorSystem::step() {
    if (now() % rules_.checkSeconds == 0) {
        watchFight();
    }
    if (!state_.narrator.empty() && now() % rules_.checkSeconds == 0) {
        checkIncidents();
    }
}

void NarratorSystem::postpone(int64_t seconds) {
    if (seconds <= 0) {
        return;
    }
    if (state_.checkedAt >= 0) {
        state_.checkedAt += seconds;
    }
    state_.quietUntil += seconds;
    state_.restUntil += seconds;
    if (state_.fightFrom > 0) {
        state_.fightFrom += seconds;
        state_.fightAt += seconds;
    }
    for (IncidentFired& fired : state_.fired) {
        fired.at += seconds;
    }
}

bool NarratorSystem::setNarrator(const std::string& name, const std::string& difficulty, std::string& error) {
    if (!name.empty() && defs_.find("Narrators", name) == nullptr) {
        error = "there is no narrator called " + name;
        return false;
    }
    if (!difficulty.empty() && defs_.find("Difficulties", difficulty) == nullptr) {
        error = "there is no difficulty called " + difficulty;
        return false;
    }
    if (!difficulty.empty()) {
        state_.difficulty = difficulty;
    }
    if (name != state_.narrator) {
        state_.narrator = name;
        state_.hostileLeft = -1.0;  // the new narrator draws its own waits at its next check
        state_.friendlyLeft = -1.0;
        state_.offerLeft = -1.0;
    }
    applyAdaptation();
    if (!name.empty()) {
        state_.wealth = raids_.colonyWealth();
        state_.points = threatPoints();
    }
    return true;
}

bool NarratorSystem::fire(const std::string& name, float points, std::string& error) {
    const Incident* inc = incident(name);
    if (inc == nullptr) {
        error = "there is no incident called " + name;
        return false;
    }
    if (!(points >= 0.0f) || points > 1e6f) {
        error = "points must be 0 (from the colony) or more";
        return false;
    }
    return happen(*inc, points, true, error);
}

// Some peoples keep to their own country (Factions `biomes`: the feral harpies to the tropics); the rest go everywhere.
bool NarratorSystem::livesHere(const Def& faction) const {
    const size_t n = faction.count("biomes");
    for (size_t i = 0; i < n; ++i) {
        if (biome_ != nullptr && faction.textAt("biomes", i) == biome_->defName()) {
            return true;
        }
    }
    return n == 0;
}

// The very first raid is one ragged soul with a club, within the def's `days` (docs/design/difficulty.md): sooner or later in
// them by chance, and never in a game that has seen a raid already.
bool NarratorSystem::checkFirstRaid() {
    const Incident* first = incident("FirstRaid");
    if (first == nullptr || peace_ || lastFired("FirstRaid") >= 0 || lastFired("RaidEnemy") >= 0 || raids_.colonistCount() < first->minColonists) {
        return false;
    }
    const Def& def = defs_.get(first->def);
    const float from = static_cast<float>(def.numberAt("days", 0, 3.0));
    const float to = std::max(from, static_cast<float>(def.numberAt("days", 1, 6.0)));
    if (day() < from || day() > to + kFirstRaidLate) {
        return false;  // a game from before there was one, or one whose raid found no way in
    }
    const float left = to - day();
    const float checkDays = static_cast<float>(rules_.checkSeconds) / static_cast<float>(kSecondsPerDay);
    if (left <= checkDays || rng_.unit() < checkDays / left) {
        std::string error;
        return happen(*first, 0.0f, false, error);
    }
    return false;
}

// A new colony's first days (sneed 2026-12-23): one traveller comes on the first day, and no other chance event until
// `quietDays`. True while that lasts.
bool NarratorSystem::firstDaysQuiet() {
    const Incident* first = incident("TravellerArrives");
    if (first == nullptr || !hasWorker("TravellerArrives") || raids_.colonistCount() < first->minColonists) {
        return false;
    }
    const Def& def = defs_.get(first->def);
    if (day() >= static_cast<float>(def.number("quietDays", 0.0))) {
        return false;
    }
    if (lastFired("TravellerArrives") < 0 && !(hold_ && hold_())) {  // nobody comes while the main character is away
        const float hour = day() * 24.0f;
        const float left = static_cast<float>(def.numberAt("hours", 1, 15.0)) - hour;
        const float checkHours = static_cast<float>(rules_.checkSeconds) / static_cast<float>(kSecondsPerHour);
        if (hour >= static_cast<float>(def.numberAt("hours", 0, 9.0)) && (left <= checkHours || rng_.unit() < checkHours / left)) {
            std::string error;
            happen(*first, 0.0f, false, error);
        }
    }
    return true;
}

bool NarratorSystem::firstRaidWorker(IncidentFiring& f) {
    const Def* def = defs_.find("Incidents", "FirstRaid");
    const float points = rng_.range(static_cast<float>(def->numberAt("raidPoints", 0, 20.0)), static_cast<float>(def->numberAt("raidPoints", 1, 40.0)));
    if (!raids_.startRaid(def->text("faction", "Drifters"), points, -1, f.error)) {
        return false;
    }
    const Squad& squad = raids_.state().squads.back();
    f.points = points;
    f.squad = squad.id;
    f.hasCell = true;
    f.cell = squad.entry;
    f.text = squad.started == 1 ? def->text("one") : def->text("more");
    return true;
}

const SpawnWish* NarratorSystem::wish() const { return raids_.wish(); }

float NarratorSystem::usualPoints(const std::string& name) const {
    const Incident* inc = incident(name);
    if (inc == nullptr || !inc->hasPoints) {
        return 0.0f;
    }
    float p = threatPoints() * inc->pointsFactor;
    if (inc->pointsMax > 0.0f) {
        p = std::min(p, inc->pointsMax);
    }
    return std::clamp(p, minPoints_, maxPoints_);
}

// The way a raid was asked to come from the developer menu.
static RaidStrategy narratorRaidWay(const std::string& way) {
    for (const RaidStrategy strategy : {RaidStrategy::Sappers, RaidStrategy::DropPods, RaidStrategy::Thieves, RaidStrategy::Kidnappers, RaidStrategy::Siege,
                                        RaidStrategy::Saboteurs, RaidStrategy::Abductors, RaidStrategy::Frenzy}) {
        if (way == raidStrategyName(strategy)) {
            return strategy;
        }
    }
    return RaidStrategy::Assault;
}

bool NarratorSystem::raidWorker(IncidentFiring& f) {
    const SpawnWish* asked = raids_.wish();
    const bool wayAsked = asked != nullptr && !asked->way.empty();
    const int edge = asked == nullptr ? -1 : asked->way == "Landers" ? kRaidByLander : asked->edge;
    // A faction that is the colony's enemy (always, or by goodwill), has raiders to send and has shown itself by now
    // (docs/design/factions.md). One that can't be an enemy strikes back where it was hit, but sends no raids.
    std::vector<const Def*> factions;
    const double day = static_cast<double>(now()) / static_cast<double>(kSecondsPerDay);
    const float strong = std::max(f.points, raids_.threatPoints());
    for (const DefId id : defs_.idsOfKind("Factions")) {
        const Def& def = defs_.get(id);
        if ((def.flag("permanentEnemy") || (hostile_ && hostile_(def.defName()))) && def.flag("canRaid") && def.count("pawnKinds") > 0 &&
            !def.flag("neverHostile") && livesHere(def) && factionEmerged(def, day, strong)) {
            factions.push_back(&def);
        }
    }
    if (raidDays_ && !f.forced) {
        // A day some of them keep: they stay home, or are more likely to come than anybody else.
        std::vector<const Def*> weighed;
        bool any = false;
        for (const Def* def : factions) {
            const float days = raidDays_(def->defName());
            any = any || days != 1.0f;
            for (int i = 0; i < static_cast<int>(std::lround(days * 2.0f)); ++i) {
                weighed.push_back(def);
            }
        }
        if (any && !weighed.empty()) {
            factions = std::move(weighed);
        }
    }
    if (asked != nullptr && !asked->faction.empty()) {
        // Asked for by name: whatever it thinks of the colony.
        const Def* only = defs_.find("Factions", asked->faction);
        factions.clear();
        if (only == nullptr || only->count("pawnKinds") == 0) {
            f.error = "that faction has no fighters to send";
            return false;
        }
        factions.push_back(only);
    }
    while (!factions.empty()) {
        const size_t pick = rng_.below(static_cast<uint32_t>(factions.size()));
        const Def& faction = *factions[pick];
        std::string error;
        // F12: the way it comes is drawn by weight (sappers when walls shut the colony in, pods, thieves, kidnappers).
        RaidStrategy strategy = wayAsked ? narratorRaidWay(asked->way) : raids_.pickStrategy(f.points, faction.defName());
        // Those who come only at night wait for it, and nobody hears of it (cultists).
        if (!f.forced && faction.count("raidHours") >= 2) {
            const float from = static_cast<float>(faction.number("raidHours.0", 22.0));
            const float span = static_cast<float>(faction.number("raidHours.1", 3.0)) - from;
            const float hour = std::fmod(from + rng_.unit() * (span >= 0.0f ? span : span + 24.0f), 24.0f);
            if (raids_.startRaid(faction.defName(), f.points, -1, strategy, hour, error)) {
                f.silent = true;
                return true;
            }
        }
        if (uint32_t scouts = 0; !f.forced && raids_.scoutFirst(faction.defName(), f.points, scouts)) {
            f.silent = true;  // the player hears of them when somebody sees them
            f.squad = scouts;
            return true;
        }
        bool started = raids_.startRaid(faction.defName(), f.points, edge, strategy, -1.0f, error);
        if (!started && !wayAsked && strategy != RaidStrategy::Assault && strategy != RaidStrategy::Sappers) {
            // No room for a camp, nothing to steal or to blow up: they come straight in instead.
            strategy = RaidStrategy::Assault;
            started = raids_.startRaid(faction.defName(), f.points, edge, strategy, -1.0f, error);
        }
        if (started) {
            const Squad& squad = raids_.state().squads.back();
            f.squad = squad.id;
            f.hasCell = true;
            f.cell = squad.entry;
            f.text = raids_.describe(squad);
            f.silent = raids_.unseen(squad.id);
            return true;
        }
        f.error = error;
        factions.erase(factions.begin() + static_cast<std::ptrdiff_t>(pick));
    }
    if (f.error.empty()) {
        f.error = "no hostile faction can raid";
    }
    return false;
}

NarratorState NarratorSystem::state() const {
    NarratorState s = state_;
    s.rngState = rng_.state();
    s.rngIncrement = rng_.increment();
    return s;
}

bool NarratorSystem::restore(NarratorState s, std::string& error) {
    if (!s.narrator.empty() && defs_.find("Narrators", s.narrator) == nullptr) {
        error = "the save's narrator " + s.narrator + " is not in the data files";
        return false;
    }
    if (!s.difficulty.empty() && defs_.find("Difficulties", s.difficulty) == nullptr) {
        error = "the save's difficulty " + s.difficulty + " is not in the data files";
        return false;
    }
    for (const IncidentFired& f : s.fired) {
        if (incident(f.incident) == nullptr) {
            error = "the save names an incident the data files don't have: " + f.incident;
            return false;
        }
    }
    std::sort(s.fired.begin(), s.fired.end(), [](const IncidentFired& a, const IncidentFired& b) { return a.incident < b.incident; });
    rng_.restore(s.rngState, s.rngIncrement);
    state_ = std::move(s);
    if (!state_.narrator.empty()) {
        applyAdaptation();  // only setNarrator does this, so a game that never picked one keeps the full impact
    }
    return true;
}

void NarratorSystem::hashState(StateHasher& h) const {
    h.add(state_.narrator.data(), state_.narrator.size());
    h.add(state_.difficulty.data(), state_.difficulty.size());
    h.add(rng_.state());
    h.add(rng_.increment());
    h.add(state_.checkedAt);
    h.add(state_.hostileLeft);
    h.add(state_.friendlyLeft);
    h.add(state_.offerLeft);
    h.add(state_.held);
    h.add(state_.quietUntil);
    h.add(state_.restUntil);
    h.add(state_.waiting);
    if (state_.fightFrom != 0) {
        h.add(state_.fightFrom);
        h.add(state_.fightAt);
    }
    h.add(static_cast<uint64_t>(state_.fired.size()));
    for (const IncidentFired& f : state_.fired) {
        h.add(f.incident.data(), f.incident.size());
        h.add(f.at);
    }
    h.add(state_.incidents);
    h.add(state_.wealth);
    h.add(state_.points);
}

}  // namespace colony
