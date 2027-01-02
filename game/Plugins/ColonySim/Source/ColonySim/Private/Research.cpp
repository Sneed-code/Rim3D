#include "ColonySim/Research.h"

#include "ColonySim/Events.h"
#include "ColonySim/Hash.h"
#include "ColonySim/Health.h"
#include "ColonySim/Colonist.h"
#include "ColonySim/Things.h"
#include "ColonySim/Traits.h"

#include <algorithm>

namespace colony {

namespace {

// Names are prefixed because Unreal's unity builds merge .cpp files together.

// The projects a def needs: `researchPrerequisite` is one name or a list of them.
std::vector<std::string> researchNeeded(const Def& def) {
    std::vector<std::string> out;
    if (const size_t n = def.count("researchPrerequisite")) {
        for (size_t i = 0; i < n; ++i) {
            out.push_back(def.textAt("researchPrerequisite", i));
        }
    } else if (def.has("researchPrerequisite")) {
        out.push_back(def.text("researchPrerequisite"));
    }
    return out;
}

}  // namespace

ResearchRules ResearchRules::read(const DefDatabase& defs) {
    ResearchRules r;
    const Def* rules = defs.find("Rules", "ResearchRules");
    if (rules == nullptr) {
        return r;
    }
    r.present = true;
    r.pointsPerTick = rules->number("pointsPerTick", r.pointsPerTick);
    r.secondsPerTick = std::max(1.0e-6, rules->number("secondsPerTick", r.secondsPerTick));
    r.skillSpeedBase = rules->number("skillSpeedBase", r.skillSpeedBase);
    r.skillSpeedPerLevel = rules->number("skillSpeedPerLevel", r.skillSpeedPerLevel);
    r.defaultSkillLevel = static_cast<int>(rules->integer("defaultSkillLevel", r.defaultSkillLevel));
    return r;
}

ResearchSystem::ResearchSystem(Things& things, const DefDatabase& defs) : things_(things), defs_(defs) {
    rules_ = ResearchRules::read(defs_);
    for (const DefId id : defs_.idsOfKind("Research")) {
        const Def& def = defs_.get(id);
        if (def.has("shelved")) {
            continue;  // hidden until what it leads to is built (docs/design/sources.md)
        }
        ResearchProject p;
        p.def = id;
        p.defName = def.defName();
        p.techLevel = def.text("techLevel");
        p.baseCost = def.number("baseCost");
        p.benchTier = std::max(1, static_cast<int>(def.integer("benchTier", 1)));
        p.requiredFacility = def.text("requiredFacility");
        for (const char* key : {"prerequisites", "hiddenPrerequisites"}) {
            for (size_t i = 0; i < def.count(key); ++i) {
                p.prerequisites.push_back(def.textAt(key, i));
            }
        }
        projects_.push_back(std::move(p));
    }
    for (const DefId id : defs_.idsOfKind("Things")) {
        const Def& def = defs_.get(id);
        if (def.has("researchBench")) {
            ResearchBenchInfo info;
            info.tier = std::max(1, static_cast<int>(def.integer("researchBench.tier", 1)));
            info.speedFactor = def.number("researchBench.speedFactor", 1.0);
            info.multiAnalyzerBonus = def.number("researchBench.multiAnalyzerBonus", 0.0);
            benches_[id.value] = info;
        }
    }
}

const ResearchProject* ResearchSystem::find(const std::string& defName) const {
    for (const ResearchProject& p : projects_) {
        if (p.defName == defName) {
            return &p;
        }
    }
    return nullptr;
}

bool ResearchSystem::isDone(const std::string& project) const {
    return std::binary_search(state().done.begin(), state().done.end(), project);
}

double ResearchSystem::progress(const std::string& project) const {
    if (const ResearchProject* p = find(project); p != nullptr && isDone(project)) {
        return cost(*p);
    }
    const auto it = state().progress.find(project);
    return it == state().progress.end() ? 0.0 : it->second;
}

double ResearchSystem::cost(const ResearchProject& project) const {
    double factor = 1.0;
    if (state().neolithicStart) {
        if (const Def* level = defs_.find("TechLevels", project.techLevel)) {
            factor = level->number("costFactorForNeolithicStart", 1.0);
        }
    }
    return project.baseCost * factor;
}

bool ResearchSystem::available(const ResearchProject& project) const {
    if (isDone(project.defName)) {
        return false;
    }
    return std::all_of(project.prerequisites.begin(), project.prerequisites.end(),
                       [this](const std::string& name) { return isDone(name); });
}

bool ResearchSystem::setCurrent(const std::string& project, std::string& error) {
    if (project.empty()) {
        state().current.clear();
        return true;
    }
    const ResearchProject* p = find(project);
    if (p == nullptr) {
        error = "no Research def '" + project + "'";
        return false;
    }
    if (isDone(project)) {
        error = p->defName + " is already researched";
        return false;
    }
    for (const std::string& need : p->prerequisites) {
        if (!isDone(need)) {
            error = p->defName + " needs " + need + " first";
            return false;
        }
    }
    state().current = project;
    return true;
}

bool ResearchSystem::unlock(const std::string& project, std::string& error) {
    if (find(project) == nullptr) {
        error = "no Research def '" + project + "'";
        return false;
    }
    if (!isDone(project)) {
        state().done.insert(std::upper_bound(state().done.begin(), state().done.end(), project), project);
    }
    state().progress.erase(project);
    if (state().current == project) {
        state().current.clear();
    }
    return true;
}

bool ResearchSystem::unlocked(const Def& def, std::string& error) const {
    // Without research defs (the test defs) nothing is gated.
    if (projects_.empty()) {
        return true;
    }
    std::vector<std::string> names;
    for (const DefId need : missing(def)) {
        names.push_back(defs_.get(need).label());
    }
    if (names.empty()) {
        return true;
    }
    error = def.label() + " needs the research ";
    for (size_t i = 0; i < names.size(); ++i) {
        error += (i == 0 ? "" : i + 1 == names.size() ? " and " : ", ") + names[i];
    }
    return false;
}

std::vector<DefId> ResearchSystem::missing(const Def& def, const std::string& assumeDone) const {
    std::vector<DefId> out;
    if (projects_.empty()) {
        return out;
    }
    for (const std::string& need : researchNeeded(def)) {
        if (const ResearchProject* p = find(need); p != nullptr && !isDone(need) && !leadsTo(need, assumeDone)) {
            out.push_back(p->def);
        }
    }
    return out;
}

bool ResearchSystem::leadsTo(const std::string& before, const std::string& project) const {
    if (before == project) {
        return true;
    }
    const ResearchProject* p = find(project);
    return p != nullptr && std::any_of(p->prerequisites.begin(), p->prerequisites.end(), [&](const std::string& need) { return leadsTo(before, need); });
}

bool ResearchSystem::takes(const Def& def, const std::string& item) {
    if (def.has(("costs." + item).c_str())) {
        return true;
    }
    for (size_t i = 0, n = def.count("ingredients"); i < n; ++i) {
        const std::string items = "ingredients." + std::to_string(i) + ".items";
        if (def.count(items.c_str()) == 1 && def.textAt(items.c_str(), 0) == item) {
            return true;
        }
    }
    return false;
}

bool ResearchSystem::unlocked(const Def& def) const {
    std::string ignored;
    return unlocked(def, ignored);
}

const ResearchBenchInfo* ResearchSystem::benchInfo(DefId thingDef) const {
    const auto it = benches_.find(thingDef.value);
    return it == benches_.end() ? nullptr : &it->second;
}

bool ResearchSystem::benchCanWork(const ResearchBenchInfo& bench) const {
    if (state().current.empty() || !rules_.present) {
        return false;
    }
    const ResearchProject* p = find(state().current);
    return p != nullptr && available(*p) && bench.tier >= p->benchTier;
}

double ResearchSystem::speedAt(Entity pawn, const ResearchBenchInfo& bench, double facilityBonus) const {
    int level = rules_.defaultSkillLevel;
    if (const Colonist* colonist = things_.registry().try_get<Colonist>(pawn)) {
        if (const SkillRecord* record = colonist->skill("Intellectual")) {
            level = record->level;
        }
    }
    const double skill = std::max(0.0, rules_.skillSpeedBase + rules_.skillSpeedPerLevel * level);
    return rules_.pointsPerSecond() * skill * (bench.speedFactor + facilityBonus) * (traits_ != nullptr ? traits_->of(pawn).workSpeed : 1.0f);
}

bool ResearchSystem::addProgress(double points, Entity pawn, std::vector<Event>& events) {
    const ResearchProject* p = find(state().current);
    if (p == nullptr || points <= 0.0) {
        return false;
    }
    double& have = state().progress[p->defName];
    have += points;
    const double need = cost(*p);
    if (have < need) {
        return false;
    }
    const std::string name = p->defName;
    std::string ignored;
    unlock(name, ignored);
    Event event;
    event.type = EventType::ResearchDone;
    event.thing = pawn;
    event.def = p->def;
    event.message = name;
    event.amount = static_cast<float>(need);
    events.push_back(std::move(event));
    return true;
}

void ResearchSystem::hashState(StateHasher& h) const {
    h.add(state_.current.data(), state_.current.size());
    h.add(state_.neolithicStart);
    h.add(static_cast<uint64_t>(state_.done.size()));
    for (const std::string& name : state_.done) {
        h.add(name.data(), name.size());
    }
    h.add(static_cast<uint64_t>(state_.progress.size()));
    for (const auto& [name, points] : state_.progress) {
        h.add(name.data(), name.size());
        h.add(points);
    }
}

}  // namespace colony
