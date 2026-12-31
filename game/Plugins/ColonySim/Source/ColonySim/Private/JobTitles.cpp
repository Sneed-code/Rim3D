// Job titles beside names (docs/design/job-titles.md, sneed 2026-12-24).
#include "ColonySim/JobTitles.h"

#include "ColonySim/Clock.h"
#include "ColonySim/Colonist.h"
#include "ColonySim/Defs.h"
#include "ColonySim/Departments.h"
#include "ColonySim/Jobs.h"
#include "ColonySim/Things.h"

#include <algorithm>
#include <cmath>

namespace colony {

namespace {

constexpr float kTitleForgotten = 0.5f;  // minutes: less than this is dropped from the record

// The work a job is when no scanner gave it: the player ordered it, or does it with their own character's hands.
const char* titleOrderedWork(JobType type) {
    switch (type) {
        case JobType::Mine: return "Mining";
        case JobType::CutPlant: return "PlantCutting";
        case JobType::HarvestPlant:
        case JobType::SowCrop: return "Growing";
        case JobType::DeliverResources:
        case JobType::BuildFrame:
        case JobType::Deconstruct:
        case JobType::RemoveFloor:
        case JobType::Earthworks:
        case JobType::WindowWork:
        case JobType::RepairBuilding:
        case JobType::MoveBuilding:
        case JobType::AffectRoof:
        case JobType::UprightBuilding:
        case JobType::StringWire:
        case JobType::WireWork: return "Construction";
        case JobType::HaulToCell:
        case JobType::HaulCorpse:
        case JobType::LoadPod: return "Hauling";
        case JobType::CleanFilth: return "Cleaning";
        case JobType::Research: return "Research";
        case JobType::TendPatient:
        case JobType::Rescue:
        case JobType::Operate: return "Doctor";
        case JobType::Hunt: return "Hunting";
        default: return "";
    }
}

std::vector<std::pair<std::string, float>>::const_iterator titleFind(const WorkRecord& record, const std::string& workType) {
    const auto at = std::lower_bound(record.done.begin(), record.done.end(), workType,
                                     [](const std::pair<std::string, float>& one, const std::string& name) { return one.first < name; });
    return at != record.done.end() && at->first == workType ? at : record.done.end();
}

void titleAdd(WorkRecord& record, const std::string& workType) {
    const auto at = std::lower_bound(record.done.begin(), record.done.end(), workType,
                                     [](const std::pair<std::string, float>& one, const std::string& name) { return one.first < name; });
    if (at != record.done.end() && at->first == workType) {
        at->second += 1.0f;
    } else {
        record.done.insert(at, {workType, 1.0f});
    }
}

}  // namespace

JobTitles::JobTitles(Things& things, const JobSystem& jobs, const DepartmentSystem& departments, const DefDatabase& defs, const GameTime& time)
    : things_(things), jobs_(jobs), departments_(departments), defs_(defs), time_(time) {
    if (const Def* r = defs.find("Rules", "JobTitleRules")) {
        numbers_.halfLifeDays = std::max(0.01, r->number("halfLifeDays", numbers_.halfLifeDays));
        numbers_.checkMinutes = std::max(1, static_cast<int>(r->number("checkMinutes", numbers_.checkMinutes)));
        numbers_.changeBy = std::max(1.0f, static_cast<float>(r->number("changeBy", numbers_.changeBy)));
        for (size_t i = 0; i < numbers_.weight.size(); ++i) {
            numbers_.startMinutes[i] = static_cast<float>(r->numberAt("startMinutes", i, numbers_.startMinutes[i]));
            numbers_.weight[i] = static_cast<float>(r->numberAt("weight", i, numbers_.weight[i]));
        }
        numbers_.perLevel = static_cast<float>(r->number("perLevel", numbers_.perLevel));
        numbers_.perPassion = static_cast<float>(r->number("perPassion", numbers_.perPassion));
        numbers_.fillWeight = static_cast<float>(r->number("fillWeight", numbers_.fillWeight));
        for (size_t i = 0; i < r->count("fill"); ++i) {
            numbers_.fill.push_back(r->textAt("fill", i));
        }
    }
    for (const JobSystem::WorkType& type : jobs.workTypes()) {
        const Def& def = defs.get(type.def);
        Kind kind;
        kind.workType = type.defName;
        kind.title = def.text("title");
        kind.skill = def.textAt("relevantSkills", 0);
        kind.fill = std::find(numbers_.fill.begin(), numbers_.fill.end(), type.defName) != numbers_.fill.end();
        kinds_.push_back(std::move(kind));
    }
}

std::string JobTitles::titleOf(Entity pawn) const {
    const entt::registry& reg = things_.registry();
    const WorkRecord* record = reg.valid(pawn) ? reg.try_get<WorkRecord>(pawn) : nullptr;
    if (record == nullptr || record->title.empty()) {
        return std::string();
    }
    const Def* def = defs_.find("WorkTypes", record->title);
    return def != nullptr ? def->text("title") : std::string();
}

float JobTitles::minutesOn(Entity pawn, const std::string& workType) const {
    const entt::registry& reg = things_.registry();
    const WorkRecord* record = reg.valid(pawn) ? reg.try_get<WorkRecord>(pawn) : nullptr;
    if (record == nullptr) {
        return 0.0f;
    }
    const auto at = titleFind(*record, workType);
    return at != record->done.end() ? at->second : 0.0f;
}

int JobTitles::kindOf(const Job& job) const {
    if (job.workType.valid()) {
        return jobs_.workTypeIndex(job.workType);
    }
    if (!job.forced && job.handsOn == 0) {
        return -1;
    }
    const std::string name = titleOrderedWork(job.type);
    return name.empty() ? -1 : jobs_.workTypeIndex(defs_.idOf("WorkTypes", name));
}

float JobTitles::weigh(const WorkRecord& record, const Colonist& person, const WorkSettings& work, size_t kind) const {
    const Kind& k = kinds_[kind];
    if (k.title.empty() || kind >= work.entries.size() || work.entries[kind].disabled || work.entries[kind].priority == 0) {
        return 0.0f;
    }
    const size_t priority = std::min<size_t>(work.entries[kind].priority, numbers_.weight.size()) - 1;
    float start = numbers_.startMinutes[priority];
    if (const SkillRecord* skill = k.skill.empty() ? nullptr : person.skill(k.skill)) {
        start += numbers_.perLevel * static_cast<float>(skill->level) + numbers_.perPassion * static_cast<float>(skill->passion);
    }
    const auto at = titleFind(record, k.workType);
    const float done = at != record.done.end() ? at->second : 0.0f;
    const float all = start + done * numbers_.weight[priority];
    return k.fill && priority > 0 ? all * numbers_.fillWeight : all;
}

void JobTitles::look(WorkRecord& record, const Colonist& person, const WorkSettings& work) const {
    float most = 0.0f;
    float now = 0.0f;
    const Kind* best = nullptr;
    for (size_t i = 0; i < kinds_.size(); ++i) {
        const float weight = weigh(record, person, work, i);
        if (weight > most) {
            most = weight;
            best = &kinds_[i];
        }
        if (kinds_[i].workType == record.title) {
            now = weight;
        }
    }
    // Work they were taken off weighs nothing, so that title goes at once.
    if (now <= 0.0f || most > now * numbers_.changeBy) {
        record.title = best != nullptr ? best->workType : std::string();
    }
}

void JobTitles::step() {
    if (time_.seconds % 60 != 0) {
        return;
    }
    const bool fades = time_.seconds % kSecondsPerHour == 0;
    const bool looks = (time_.seconds / 60) % numbers_.checkMinutes == 0;
    const float left = fades ? static_cast<float>(std::pow(0.5, 1.0 / (24.0 * numbers_.halfLifeDays))) : 1.0f;
    entt::registry& reg = things_.registry();
    for (const Entity pawn : departments_.people()) {
        const bool known = reg.all_of<WorkRecord>(pawn);
        WorkRecord& record = reg.get_or_emplace<WorkRecord>(pawn);
        if (fades) {
            for (auto& one : record.done) {
                one.second *= left;
            }
            record.done.erase(std::remove_if(record.done.begin(), record.done.end(), [](const auto& one) { return one.second < kTitleForgotten; }),
                              record.done.end());
        }
        const Worker* worker = reg.try_get<Worker>(pawn);
        const int kind = worker != nullptr ? kindOf(worker->job) : -1;
        if (kind >= 0 && !kinds_[static_cast<size_t>(kind)].title.empty()) {
            titleAdd(record, kinds_[static_cast<size_t>(kind)].workType);
        }
        if (looks || !known) {
            look(record, reg.get<Colonist>(pawn), reg.get<WorkSettings>(pawn));
        }
    }
}

}  // namespace colony
