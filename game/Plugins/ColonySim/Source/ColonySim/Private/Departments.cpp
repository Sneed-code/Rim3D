// Departments: groups of people with one set of orders, a head and shifts (docs/design/departments.md).
#include "ColonySim/Departments.h"

#include "ColonySim/Apparel.h"
#include "ColonySim/Caravans.h"
#include "ColonySim/Clock.h"
#include "ColonySim/Colonist.h"
#include "ColonySim/Defs.h"
#include "ColonySim/Drugs.h"
#include "ColonySim/Fighters.h"
#include "ColonySim/Health.h"
#include "ColonySim/Jobs.h"
#include "ColonySim/OtherMaps.h"
#include "ColonySim/Prisoners.h"
#include "ColonySim/Hash.h"
#include "ColonySim/Things.h"

#include <algorithm>
#include <cmath>
#include <iterator>

namespace colony {

namespace {

constexpr int kDeptPassionMinor = 3;  // a passion counts as this many levels when people are placed
constexpr int kDeptPassionMajor = 6;
constexpr int kDeptAnyoneFit = 4;     // how well anyone fits a department that asks for no skill
constexpr int kDeptMaxShare = 99;

// "Hauling:4" as a work type and its priority.
std::vector<DepartmentWork> deptReadWork(const Def& def, const char* key) {
    std::vector<DepartmentWork> out;
    for (size_t i = 0; i < def.count(key); ++i) {
        const std::string text = def.textAt(key, i);
        const size_t colon = text.find(':');
        DepartmentWork w;
        w.workType = text.substr(0, colon);
        w.priority = colon != std::string::npos && colon + 1 < text.size() ? static_cast<uint8_t>(std::clamp(text[colon + 1] - '0', 1, 4)) : uint8_t{1};
        out.push_back(std::move(w));
    }
    return out;
}

int deptPriorityIn(const std::vector<DepartmentWork>& list, const std::string& workType) {
    for (const DepartmentWork& w : list) {
        if (w.workType == workType) {
            return w.priority;
        }
    }
    return 0;
}

int deptSkillLevel(const Colonist& person, const std::string& skill) {
    const SkillRecord* record = person.skill(skill);
    return record != nullptr && !record->disabled ? record->level : 0;
}

void deptAdd(std::vector<Entity>& list, Entity pawn) {  // kept in id order
    const auto at = std::lower_bound(list.begin(), list.end(), pawn);
    if (at == list.end() || *at != pawn) {
        list.insert(at, pawn);
    }
}

void deptDrop(std::vector<Entity>& list, Entity pawn) {
    const auto at = std::lower_bound(list.begin(), list.end(), pawn);
    if (at != list.end() && *at == pawn) {
        list.erase(at);
    }
}

}  // namespace

DepartmentSystem::DepartmentSystem(Things& things, JobSystem& jobs, Areas& areas, ApparelSystem& apparel, DrugSystem& drugs, const HealthSystem& health,
                                   const DefDatabase& defs, const GameTime& time)
    : things_(things), jobs_(jobs), areas_(areas), apparel_(apparel), drugs_(drugs), health_(health), defs_(defs), time_(time) {
    if (const Def* r = defs.find("Rules", "DepartmentRules")) {
        numbers_.unlockAt = static_cast<int>(r->integer("unlockAt", numbers_.unlockAt));
        numbers_.headFrom = static_cast<int>(r->integer("headFrom", numbers_.headFrom));
        numbers_.spanBase = std::max(1, static_cast<int>(r->integer("spanBase", numbers_.spanBase)));
        numbers_.spanPerSocial = static_cast<int>(r->integer("spanPerSocial", numbers_.spanPerSocial));
        numbers_.headBonusPerLevel = static_cast<float>(r->number("headBonusPerLevel", numbers_.headBonusPerLevel));
        numbers_.headBonusMax = static_cast<float>(r->number("headBonusMax", numbers_.headBonusMax));
        numbers_.headCostPerMember = static_cast<float>(r->number("headCostPerMember", numbers_.headCostPerMember));
        numbers_.headCostMax = std::clamp(static_cast<float>(r->number("headCostMax", numbers_.headCostMax)), 0.0f, 0.9f);
        numbers_.checkHours = r->number("checkHours", numbers_.checkHours);
        numbers_.checkHoursPerLevel = r->number("checkHoursPerLevel", numbers_.checkHoursPerLevel);
        numbers_.checkHoursMin = std::max(1.0, r->number("checkHoursMin", numbers_.checkHoursMin));
        numbers_.maxShifts = std::clamp(static_cast<int>(r->integer("maxShifts", numbers_.maxShifts)), 1, 4);
        numbers_.maxDepartments = static_cast<int>(r->integer("maxDepartments", numbers_.maxDepartments));
        numbers_.uncoveredPriority = std::clamp(static_cast<int>(r->integer("uncoveredPriority", numbers_.uncoveredPriority)), 0, JobSystem::kMaxPriority);
        numbers_.everyone = deptReadWork(*r, "everyone");
        numbers_.helpWith = deptReadWork(*r, "helpWith");
    }
    if (const Def* r = defs.find("Rules", "AutoAssignRules")) {
        secondPriority_ = std::clamp(static_cast<int>(r->integer("secondPriority", secondPriority_)), 1, JobSystem::kMaxPriority);
        otherPriority_ = std::clamp(static_cast<int>(r->integer("otherPriority", otherPriority_)), 0, JobSystem::kMaxPriority);
        poorLevel_ = static_cast<int>(r->integer("poorLevel", poorLevel_));
        ratioMax_ = std::max(100, static_cast<int>(r->integer("ratioMax", ratioMax_)));
        ratioStep_ = std::max(1, static_cast<int>(r->integer("ratioStep", ratioStep_)));
        for (size_t i = 0; i < r->count("roles"); ++i) {
            const auto at = [&](const char* key) { return "roles." + std::to_string(i) + "." + key; };
            WorkRole role;
            role.name = r->text(at("name").c_str());
            role.skill = r->text(at("skill").c_str());
            role.work = deptReadWork(*r, at("work").c_str());
            role.ratio = std::max(0, static_cast<int>(r->integer(at("ratio").c_str(), role.ratio)));
            role.needed = r->flag(at("needed").c_str());
            role.skilled = r->flag(at("skilled").c_str());
            role.onCall = r->flag(at("onCall").c_str());
            role.when = r->text(at("when").c_str());
            if (!role.work.empty()) {
                roles_.push_back(std::move(role));
            }
        }
    }
}

// ---- Looking up -----------------------------------------------------------------------------------------------------

const Department* DepartmentSystem::find(uint32_t id) const {
    for (const Department& d : departments_) {
        if (d.id == id) {
            return &d;
        }
    }
    return nullptr;
}

Department* DepartmentSystem::findMutable(uint32_t id) {
    return const_cast<Department*>(find(id));
}

Department* DepartmentSystem::need(uint32_t id, std::string& error) {
    Department* d = findMutable(id);
    if (d == nullptr) {
        error = "there is no such department";
    }
    return d;
}

const Department* DepartmentSystem::named(const std::string& name) const {
    for (const Department& d : departments_) {
        if (d.name == name) {
            return &d;
        }
    }
    return nullptr;
}

const Department* DepartmentSystem::of(Entity pawn) const {
    const entt::registry& reg = things_.registry();
    const DepartmentMember* member = reg.valid(pawn) ? reg.try_get<DepartmentMember>(pawn) : nullptr;
    return member != nullptr && member->department != 0 ? find(member->department) : nullptr;
}

std::vector<Entity> DepartmentSystem::people() const {
    std::vector<Entity> out;
    const entt::registry& reg = things_.registry();
    for (const auto [pawn, colonist, work] : reg.view<const Colonist, const WorkSettings>().each()) {
        (void)colonist;
        (void)work;
        const Faction* side = reg.try_get<Faction>(pawn);
        const Health* health = reg.try_get<Health>(pawn);
        if (reg.all_of<Prisoner>(pawn) || (side != nullptr && side->id != kPlayerFaction) || (health != nullptr && health->dead)) {
            continue;
        }
        out.push_back(pawn);
    }
    std::sort(out.begin(), out.end());
    return out;
}

std::vector<Entity> DepartmentSystem::membersOf(uint32_t id) const {
    std::vector<Entity> out;
    const entt::registry& reg = things_.registry();
    for (const Entity pawn : people()) {
        const DepartmentMember* member = reg.try_get<DepartmentMember>(pawn);
        if (member != nullptr && member->department == id) {
            out.push_back(pawn);
        }
    }
    return out;
}

int DepartmentSystem::size(uint32_t id) const {
    return static_cast<int>(membersOf(id).size());
}

int DepartmentSystem::target(const Department& d) const {
    if (!d.joins || d.share <= 0) {
        return 0;
    }
    int shares = 0;
    int placed = 0;  // people in departments nobody joins by rule are not to be shared out
    for (const Department& other : departments_) {
        if (other.joins) {
            shares += other.share;
        } else {
            placed += size(other.id);
        }
    }
    const int all = std::max(0, static_cast<int>(people().size()) - placed);
    return shares > 0 ? std::max(1, (all * d.share + shares / 2) / shares) : 0;
}

bool DepartmentSystem::canLead(Entity pawn) const {
    const entt::registry& reg = things_.registry();
    if (!reg.valid(pawn) || !reg.all_of<Position, Colonist>(pawn) || health_.incapacitated(pawn) || reg.any_of<Prisoner, CaravanMember>(pawn)) {
        return false;
    }
    const Faction* side = reg.try_get<Faction>(pawn);
    return side == nullptr || side->id == kPlayerFaction;
}

int DepartmentSystem::headLevel(const Department& d) const {
    const Colonist* head = d.head != kNoEntity && things_.exists(d.head) ? things_.registry().try_get<Colonist>(d.head) : nullptr;
    if (head == nullptr) {
        return 0;
    }
    const int social = deptSkillLevel(*head, "Social");
    return d.skill.empty() ? social : (social + deptSkillLevel(*head, d.skill)) / 2;
}

int DepartmentSystem::headSpan(const Department& d) const {
    const Colonist* head = d.head != kNoEntity && things_.exists(d.head) ? things_.registry().try_get<Colonist>(d.head) : nullptr;
    return head == nullptr ? 0 : numbers_.spanBase + numbers_.spanPerSocial * deptSkillLevel(*head, "Social");
}

// What each head does for its people and what it costs the head, kept for the next minute (workFactor is asked all the time).
void DepartmentSystem::weighHeads() {
    for (Department& d : departments_) {
        const int people = size(d.id);
        d.lead = 0.0f;
        d.cost = 0.0f;
        if (d.head == kNoEntity || people < numbers_.headFrom || !canLead(d.head)) {
            continue;
        }
        // More people than the head can look after share its attention.
        d.lead = std::min(numbers_.headBonusMax, numbers_.headBonusPerLevel * static_cast<float>(headLevel(d))) *
                 std::min(1.0f, static_cast<float>(headSpan(d)) / static_cast<float>(std::max(1, people - 1)));
        d.cost = std::min(numbers_.headCostMax, numbers_.headCostPerMember * static_cast<float>(people - 1));
    }
}

float DepartmentSystem::workFactor(Entity pawn) const {
    if (departments_.empty()) {
        return 1.0f;
    }
    const Department* d = of(pawn);
    return d == nullptr ? 1.0f : d->head == pawn ? 1.0f - d->cost : 1.0f + d->lead;
}

const Department* DepartmentSystem::doing(const std::string& workType) const {
    const Department* best = nullptr;
    int bestPriority = 0;
    for (const Department& d : departments_) {
        const int priority = deptPriorityIn(d.work, workType);
        if (priority > 0 && (best == nullptr || priority < bestPriority)) {
            best = &d;
            bestPriority = priority;
        }
    }
    return best;
}

double DepartmentSystem::checkHours(const std::string& workType) const {
    const Department* d = doing(workType);
    if (d == nullptr || !canLead(d->head)) {
        return numbers_.checkHours;
    }
    return std::max(numbers_.checkHoursMin, numbers_.checkHours - numbers_.checkHoursPerLevel * headLevel(*d));
}

// ---- Handing on the orders ------------------------------------------------------------------------------------------

// Which work types some department's people do (in workTypes() order).
std::vector<bool> DepartmentSystem::coverage() const {
    const auto& types = jobs_.workTypes();
    std::vector<bool> covered(types.size(), false);
    const entt::registry& reg = things_.registry();
    for (const Entity pawn : people()) {
        const Department* d = of(pawn);
        if (d == nullptr) {
            continue;
        }
        const WorkSettings& own = reg.get<WorkSettings>(pawn);
        for (size_t w = 0; w < types.size() && w < own.entries.size(); ++w) {
            covered[w] = covered[w] || (!own.entries[w].disabled && deptPriorityIn(d->work, types[w].defName) > 0);
        }
    }
    return covered;
}

std::vector<uint8_t> DepartmentSystem::workIn(const Department& d, const DepartmentMember& member, const WorkSettings& now,
                                              const std::vector<bool>& covered) const {
    const auto& types = jobs_.workTypes();
    const int first = member.first.empty() ? -1 : roleFor(member.first);
    std::vector<uint8_t> out;
    for (size_t w = 0; w < types.size() && w < now.entries.size(); ++w) {
        if (now.entries[w].disabled) {
            out.push_back(now.entries[w].priority);
            continue;
        }
        int priority = deptPriorityIn(d.work, types[w].defName);
        if (first >= 0 && priority > 0) {
            const int his = deptPriorityIn(roles_[static_cast<size_t>(first)].work, types[w].defName);
            const int whose = roleFor(types[w].defName);
            const bool onCall = whose >= 0 && roles_[static_cast<size_t>(whose)].onCall;  // done when it comes up, whatever else they do
            priority = his > 0 ? his : onCall ? priority : std::max(priority, secondPriority_);
        }
        if (priority == 0) {
            priority = deptPriorityIn(numbers_.everyone, types[w].defName);
        }
        if (priority == 0 && types[w].defName == member.second) {
            priority = secondPriority_;
        }
        if (priority == 0 && d.helps) {
            priority = deptPriorityIn(numbers_.helpWith, types[w].defName);
        }
        if (priority == 0 && !covered[w]) {
            priority = numbers_.uncoveredPriority;  // no department does it: then it is everybody's
        }
        out.push_back(static_cast<uint8_t>(priority));
    }
    return out;
}

void DepartmentSystem::apply(Entity pawn, const std::vector<bool>& covered) {
    entt::registry& reg = things_.registry();
    const Department* d = of(pawn);
    const Colonist* person = reg.valid(pawn) ? reg.try_get<Colonist>(pawn) : nullptr;
    if (d == nullptr || person == nullptr || person->protagonist) {
        return;  // the player's own colonist does as the player likes
    }
    const DepartmentMember member = reg.get<DepartmentMember>(pawn);
    std::string ignored;
    if ((member.own & kOwnWork) == 0) {
        WorkSettings& own = reg.get<WorkSettings>(pawn);
        const std::vector<uint8_t> work = workIn(*d, member, own, covered);
        for (size_t w = 0; w < work.size(); ++w) {
            own.entries[w].priority = work[w];
        }
    }
    if ((member.own & kOwnHours) == 0) {
        if (Schedule* schedule = reg.try_get<Schedule>(pawn)) {
            const int moved = 24 / std::max(1, d->shifts) * member.shift;
            for (int hour = 0; hour < 24; ++hour) {
                schedule->hours[static_cast<size_t>((hour + moved) % 24)] = d->hours[static_cast<size_t>(hour)];
            }
        }
    }
    if ((member.own & kOwnArea) == 0 && areas_.areaOf(pawn) != d->area) {
        areas_.assign(pawn, d->area, ignored);
    }
    if ((member.own & kOwnOutfit) == 0 && d->outfit != 0) {
        const PawnOutfit* worn = reg.try_get<PawnOutfit>(pawn);
        if (worn == nullptr || worn->outfit != d->outfit) {
            apparel_.setOutfit(pawn, d->outfit, ignored);
        }
    }
    if ((member.own & kOwnDrugs) == 0 && !d->drugPolicy.empty()) {
        const DrugState* state = reg.try_get<DrugState>(pawn);
        if (state == nullptr || state->policy != d->drugPolicy) {
            drugs_.setPolicy(pawn, d->drugPolicy, ignored);
        }
    }
}

void DepartmentSystem::applyAll(uint32_t id) {
    const std::vector<bool> covered = coverage();
    for (const Entity pawn : membersOf(id)) {
        apply(pawn, covered);
    }
}

void DepartmentSystem::applyEveryone() {
    const std::vector<bool> covered = coverage();
    for (const Entity pawn : people()) {
        apply(pawn, covered);
    }
}

// ---- Who goes where -------------------------------------------------------------------------------------------------

// How well a person fits a department, or -1 when it isn't for them: too low a skill, or none of its first work is possible.
int DepartmentSystem::fit(const Colonist& person, const Department& d) const {
    bool any = d.work.empty();
    for (const DepartmentWork& w : d.work) {
        const int index = jobs_.workTypeIndex(defs_.idOf("WorkTypes", w.workType));
        if (index < 0) {
            continue;
        }
        const std::vector<std::string>& tags = jobs_.workTypes()[static_cast<size_t>(index)].workTags;
        const bool able = std::none_of(tags.begin(), tags.end(), [&](const std::string& tag) {
            return std::find(person.disabledWorkTags.begin(), person.disabledWorkTags.end(), tag) != person.disabledWorkTags.end();
        });
        any = any || (able && w.priority <= 2);
    }
    if (!any) {
        return -1;
    }
    if (d.skill.empty()) {
        return kDeptAnyoneFit;
    }
    const SkillRecord* record = person.skill(d.skill);
    if (record == nullptr || record->disabled || record->level < d.minLevel) {
        return -1;
    }
    return record->level + (record->passion == Passion::Major ? kDeptPassionMajor : record->passion == Passion::Minor ? kDeptPassionMinor : 0);
}

uint8_t DepartmentSystem::freeShift(const Department& d, Entity except) const {
    std::vector<int> on(static_cast<size_t>(std::max(1, d.shifts)), 0);
    for (const Entity pawn : membersOf(d.id)) {
        const size_t shift = things_.registry().get<DepartmentMember>(pawn).shift;
        if (pawn != except && shift < on.size()) {
            ++on[shift];
        }
    }
    return static_cast<uint8_t>(std::min_element(on.begin(), on.end()) - on.begin());
}

// A person nobody has placed goes where the most hands are missing for the size of the department, and they fit best.
void DepartmentSystem::place(Entity pawn) {
    const Colonist& person = things_.registry().get<Colonist>(pawn);
    const Department* best = nullptr;
    double bestScore = 0.0;
    for (const Department& d : departments_) {
        const int suits = d.joins && d.share > 0 ? fit(person, d) : -1;
        if (suits < 0) {
            continue;
        }
        const double want = std::max(1, target(d));
        const double score = suits + 20.0 * (want - size(d.id)) / want;
        if (best == nullptr || score > bestScore) {
            best = &d;
            bestScore = score;
        }
    }
    if (best != nullptr) {
        std::string ignored;
        enter(pawn, best->id, false, ignored);
    }
}

Entity DepartmentSystem::bestHead(const Department& d) const {
    Entity best = kNoEntity;
    int bestScore = -1;
    for (const Entity pawn : membersOf(d.id)) {
        const Colonist& person = things_.registry().get<Colonist>(pawn);
        if (person.protagonist || !canLead(pawn) || things_.registry().all_of<Slave>(pawn)) {
            continue;
        }
        const int score = deptSkillLevel(person, "Social") * 2 + (d.skill.empty() ? 0 : deptSkillLevel(person, d.skill));
        if (score > bestScore) {
            best = pawn;
            bestScore = score;
        }
    }
    return best;
}

// ---- Commands -------------------------------------------------------------------------------------------------------

bool DepartmentSystem::nameFree(const std::string& name, uint32_t except, std::string& error) const {
    if (name.empty() || name.size() > Colonist::kMaxWorkGroupLength) {
        error = "a department's name has 1 to 24 letters";
        return false;
    }
    const Department* same = named(name);
    if (same != nullptr && same->id != except) {
        error = "there is a department called " + name + " already";
        return false;
    }
    return true;
}

uint32_t DepartmentSystem::create(const std::string& name, std::string& error) {
    if (!nameFree(name, 0, error)) {
        return 0;
    }
    if (static_cast<int>(departments_.size()) >= numbers_.maxDepartments) {
        error = "there are as many departments as there can be";
        return 0;
    }
    Department d;
    d.id = nextId_++;
    d.name = name;
    d.joins = false;  // a department of the player's own fills by hand until a rule is set
    d.hours = jobs_.needRules().standardSchedule().hours;
    departments_.push_back(std::move(d));
    // People already in a work group of that name are its first members.
    const uint32_t id = departments_.back().id;
    std::string ignored;
    for (const Entity pawn : people()) {
        if (things_.registry().get<Colonist>(pawn).workGroup == name) {
            enter(pawn, id, true, ignored);
        }
    }
    applyEveryone();
    return id;
}

bool DepartmentSystem::setUp(std::string& error) {
    const std::vector<Entity> all = people();
    std::vector<const Def*> presets;
    for (const DefId id : defs_.idsOfKind("Departments")) {
        const Def& def = defs_.get(id);
        const int from = static_cast<int>(def.integer("from", 0));
        const int until = static_cast<int>(def.integer("until", 1 << 20));
        if (static_cast<int>(all.size()) >= from && static_cast<int>(all.size()) < until) {
            presets.push_back(&def);
        }
    }
    if (presets.empty()) {
        error = "the colony is too small for departments";
        return false;
    }
    std::stable_sort(presets.begin(), presets.end(), [](const Def* a, const Def* b) { return a->integer("order", 0) < b->integer("order", 0); });
    // The suggested departments that are not needed at this size any more (Food, once there are Farms and a Kitchen) go,
    // unless the player made them their own.
    std::vector<uint32_t> gone;
    for (const Department& d : departments_) {
        const bool still = std::any_of(presets.begin(), presets.end(), [&](const Def* p) { return p->defName() == d.preset; });
        if (!d.preset.empty() && !still) {
            gone.push_back(d.id);
        }
    }
    std::string ignored;
    for (const uint32_t id : gone) {
        for (const Entity pawn : membersOf(id)) {
            things_.registry().remove<DepartmentMember>(pawn);  // free to be placed again
            things_.registry().get<Colonist>(pawn).workGroup.clear();
        }
        remove(id, ignored);
    }
    for (const Def* preset : presets) {
        if (std::any_of(departments_.begin(), departments_.end(), [&](const Department& d) { return d.preset == preset->defName(); })) {
            continue;
        }
        const uint32_t id = create(preset->label(), ignored);
        Department* d = findMutable(id);
        if (d == nullptr) {
            continue;  // the player has one of that name
        }
        d->preset = preset->defName();
        d->work = deptReadWork(*preset, "work");
        d->joins = true;
        d->skill = preset->text("skill");
        d->share = std::clamp(static_cast<int>(preset->integer("share", 1)), 0, kDeptMaxShare);
        if (static_cast<int>(all.size()) >= preset->integer("shiftsFrom", 1 << 20)) {
            d->shifts = std::min(2, numbers_.maxShifts);
        }
    }
    placing_ = true;
    // Everyone without a place is given one, the clearest cases first: the doctor to the doctors, whoever is good at nothing last.
    struct Pair {
        int suits;
        Entity pawn;
        uint32_t department;
    };
    std::vector<Pair> pairs;
    for (const Entity pawn : all) {
        const Colonist& person = things_.registry().get<Colonist>(pawn);
        if (person.protagonist || things_.registry().all_of<DepartmentMember>(pawn)) {
            continue;
        }
        for (const Department& d : departments_) {
            const int suits = d.joins && d.share > 0 ? fit(person, d) : -1;
            if (suits >= 0) {
                pairs.push_back(Pair{suits, pawn, d.id});
            }
        }
    }
    std::stable_sort(pairs.begin(), pairs.end(), [](const Pair& a, const Pair& b) { return a.suits > b.suits; });
    for (const Pair& p : pairs) {
        const Department* d = find(p.department);
        if (!things_.registry().all_of<DepartmentMember>(p.pawn) && size(p.department) < target(*d)) {
            enter(p.pawn, p.department, false, ignored);
        }
    }
    for (const Entity pawn : all) {
        if (!things_.registry().all_of<DepartmentMember>(pawn) && !things_.registry().get<Colonist>(pawn).protagonist) {
            place(pawn);
        }
    }
    for (Department& d : departments_) {
        if (d.head == kNoEntity && !d.headChosen) {
            d.head = bestHead(d);
        }
    }
    applyEveryone();
    weighHeads();
    return true;
}

bool DepartmentSystem::rename(uint32_t id, const std::string& name, std::string& error) {
    Department* d = need(id, error);
    if (d == nullptr || !nameFree(name, id, error)) {
        return false;
    }
    d->name = name;
    for (const auto [pawn, member, person] : things_.registry().view<const DepartmentMember, Colonist>().each()) {
        (void)pawn;
        if (member.department == id) {
            person.workGroup = name;
        }
    }
    return true;
}

bool DepartmentSystem::remove(uint32_t id, std::string& error) {
    if (need(id, error) == nullptr) {
        return false;
    }
    std::vector<Entity> left;
    for (const auto [pawn, member] : things_.registry().view<const DepartmentMember>().each()) {
        if (member.department == id) {
            left.push_back(pawn);
        }
    }
    for (const Entity pawn : left) {
        things_.registry().remove<DepartmentMember>(pawn);
        if (Colonist* person = things_.registry().try_get<Colonist>(pawn)) {
            person->workGroup.clear();
        }
    }
    departments_.erase(std::remove_if(departments_.begin(), departments_.end(), [&](const Department& d) { return d.id == id; }), departments_.end());
    applyEveryone();  // its work may be nobody's now
    return true;
}

bool DepartmentSystem::setWork(uint32_t id, const std::string& workType, int priority, std::string& error) {
    Department* d = need(id, error);
    if (d == nullptr) {
        return false;
    }
    if (jobs_.workTypeIndex(defs_.idOf("WorkTypes", workType)) < 0) {
        error = "no WorkTypes def '" + workType + "'";
        return false;
    }
    if (priority < 0 || priority > JobSystem::kMaxPriority) {
        error = "a work priority is 0 (off) or 1 to 4";
        return false;
    }
    const auto at = std::find_if(d->work.begin(), d->work.end(), [&](const DepartmentWork& w) { return w.workType == workType; });
    if (priority == 0) {
        if (at != d->work.end()) {
            d->work.erase(at);
        }
    } else if (at != d->work.end()) {
        at->priority = static_cast<uint8_t>(priority);
    } else {
        d->work.push_back(DepartmentWork{workType, static_cast<uint8_t>(priority)});
    }
    applyEveryone();
    return true;
}

bool DepartmentSystem::setHelps(uint32_t id, bool on, std::string& error) {
    Department* d = need(id, error);
    if (d == nullptr) {
        return false;
    }
    d->helps = on;
    applyAll(id);
    return true;
}

bool DepartmentSystem::setHour(uint32_t id, int hour, ScheduleKind kind, std::string& error) {
    Department* d = need(id, error);
    if (d == nullptr) {
        return false;
    }
    if (hour < 0 || hour > 23 || kind > ScheduleKind::Sleep) {
        error = "an hour is 0 to 23";
        return false;
    }
    d->hours[static_cast<size_t>(hour)] = kind;
    applyAll(id);
    return true;
}

bool DepartmentSystem::setShifts(uint32_t id, int shifts, std::string& error) {
    Department* d = need(id, error);
    if (d == nullptr) {
        return false;
    }
    if (shifts < 1 || shifts > numbers_.maxShifts) {
        error = "a department has 1 to " + std::to_string(numbers_.maxShifts) + " shifts";
        return false;
    }
    d->shifts = shifts;
    int next = 0;
    for (const Entity pawn : membersOf(id)) {
        things_.registry().get<DepartmentMember>(pawn).shift = static_cast<uint8_t>(next++ % shifts);
    }
    applyAll(id);
    return true;
}

bool DepartmentSystem::setArea(uint32_t id, AreaId area, std::string& error) {
    Department* d = need(id, error);
    if (d == nullptr) {
        return false;
    }
    if (area != kNoArea && area != kHomeArea && areas_.find(area) == nullptr) {
        error = "no such area";
        return false;
    }
    d->area = area;
    applyAll(id);
    return true;
}

bool DepartmentSystem::setOutfit(uint32_t id, uint32_t outfit, std::string& error) {
    Department* d = need(id, error);
    if (d == nullptr) {
        return false;
    }
    if (outfit != 0 && apparel_.outfit(outfit) == nullptr) {
        error = "there is no such outfit";
        return false;
    }
    d->outfit = outfit;
    applyAll(id);
    return true;
}

bool DepartmentSystem::setDrugs(uint32_t id, const std::string& policy, std::string& error) {
    Department* d = need(id, error);
    if (d == nullptr) {
        return false;
    }
    if (!policy.empty() && drugs_.policyNamed(policy) == nullptr) {
        error = "no drug policy '" + policy + "'";
        return false;
    }
    d->drugPolicy = policy;
    applyAll(id);
    return true;
}

bool DepartmentSystem::setJoins(uint32_t id, bool on, const std::string& skill, int minLevel, std::string& error) {
    Department* d = need(id, error);
    if (d == nullptr) {
        return false;
    }
    if (!skill.empty() && defs_.find("Skills", skill) == nullptr) {
        error = "no Skills def '" + skill + "'";
        return false;
    }
    if (minLevel < 0 || minLevel > 20) {
        error = "a skill level is 0 to 20";
        return false;
    }
    d->joins = on;
    d->skill = skill;
    d->minLevel = minLevel;
    return true;
}

bool DepartmentSystem::setShare(uint32_t id, int share, std::string& error) {
    Department* d = need(id, error);
    if (d == nullptr) {
        return false;
    }
    if (share < 0 || share > kDeptMaxShare) {
        error = "a share is 0 to 99";
        return false;
    }
    d->share = share;
    return true;
}

bool DepartmentSystem::setHead(uint32_t id, Entity pawn, std::string& error) {
    Department* d = need(id, error);
    if (d == nullptr) {
        return false;
    }
    if (pawn == kNoEntity) {
        d->headChosen = false;
        d->head = bestHead(*d);
        return true;
    }
    const DepartmentMember* member = things_.exists(pawn) ? things_.registry().try_get<DepartmentMember>(pawn) : nullptr;
    if (member == nullptr || member->department != id) {
        error = "only someone in the department can be in charge of it";
        return false;
    }
    d->head = pawn;
    d->headChosen = true;
    return true;
}

bool DepartmentSystem::join(Entity pawn, uint32_t id, bool byPlayer, std::string& error) {
    if (!enter(pawn, id, byPlayer, error)) {
        return false;
    }
    applyOne(pawn);
    return true;
}

bool DepartmentSystem::enter(Entity pawn, uint32_t id, bool byPlayer, std::string& error) {
    entt::registry& reg = things_.registry();
    Colonist* person = things_.exists(pawn) ? reg.try_get<Colonist>(pawn) : nullptr;
    if (person == nullptr || !reg.all_of<WorkSettings>(pawn) || reg.all_of<Prisoner>(pawn)) {
        error = "only a colonist who works can be in a department";
        return false;
    }
    if (id != 0 && need(id, error) == nullptr) {
        return false;
    }
    if (const Department* before = of(pawn); before != nullptr && before->id != id && before->head == pawn) {
        Department* left = findMutable(before->id);
        left->head = kNoEntity;
        left->headChosen = false;
    }
    DepartmentMember member;
    if (const DepartmentMember* old = reg.try_get<DepartmentMember>(pawn)) {
        member.own = static_cast<uint8_t>(old->own & ~kOwnPlace);
        member.shift = old->department == id ? old->shift : uint8_t{0};
        if (old->department == id) {
            member.first = old->first;
            member.second = old->second;
        }
    }
    const bool moved = of(pawn) == nullptr || of(pawn)->id != id;
    member.department = id;
    member.own = static_cast<uint8_t>(member.own | (byPlayer ? kOwnPlace : 0));
    if (const Department* d = find(id); d != nullptr && moved) {
        member.shift = freeShift(*d, pawn);
    }
    reg.emplace_or_replace<DepartmentMember>(pawn, member);
    const Department* d = find(id);
    person->workGroup = d != nullptr ? d->name : std::string();
    return true;
}

bool DepartmentSystem::match(Entity pawn, std::string& error) {
    entt::registry& reg = things_.registry();
    if (of(pawn) == nullptr) {
        error = "that pawn is in no department";
        return false;
    }
    DepartmentMember& member = reg.get<DepartmentMember>(pawn);
    member.own = static_cast<uint8_t>(member.own & kOwnPlace);
    deptDrop(byHand_, pawn);
    applyOne(pawn);
    return true;
}

bool DepartmentSystem::setShift(Entity pawn, int shift, std::string& error) {
    const Department* d = of(pawn);
    if (d == nullptr || shift < 0 || shift >= d->shifts) {
        error = "that pawn's department has no such shift";
        return false;
    }
    things_.registry().get<DepartmentMember>(pawn).shift = static_cast<uint8_t>(shift);
    applyOne(pawn);
    return true;
}

int DepartmentSystem::evenOut() {
    entt::registry& reg = things_.registry();
    int moves = 0;
    const int most = static_cast<int>(people().size());
    std::string ignored;
    while (moves < most) {
        // The best person to move: from a department over its share to one under it, losing the least skill for it.
        Entity who = kNoEntity;
        uint32_t to = 0;
        int best = 0;
        std::vector<int> room(departments_.size(), 0);
        for (size_t i = 0; i < departments_.size(); ++i) {
            room[i] = departments_[i].joins ? target(departments_[i]) - size(departments_[i].id) : 0;
        }
        for (const Entity pawn : people()) {
            const Department* now = of(pawn);
            const Colonist& person = reg.get<Colonist>(pawn);
            if (now == nullptr || person.protagonist || now->head == pawn || (reg.get<DepartmentMember>(pawn).own & kOwnPlace) != 0 ||
                room[static_cast<size_t>(now - departments_.data())] >= 0) {
                continue;
            }
            for (size_t i = 0; i < departments_.size(); ++i) {
                const int suits = room[i] > 0 && departments_[i].joins ? fit(person, departments_[i]) : -1;
                const int gain = suits < 0 ? -1000 : suits - fit(person, *now);
                if (suits >= 0 && (who == kNoEntity || gain > best)) {
                    who = pawn;
                    to = departments_[i].id;
                    best = gain;
                }
            }
        }
        if (who == kNoEntity) {
            break;
        }
        enter(who, to, false, ignored);
        ++moves;
    }
    if (moves > 0) {
        applyEveryone();
    }
    return moves;
}

// ---- Called by the sim ----------------------------------------------------------------------------------------------

void DepartmentSystem::noteOwn(Entity pawn, uint8_t what) {
    entt::registry& reg = things_.registry();
    if ((what & kOwnWork) != 0) {
        deptAdd(byHand_, pawn);
    }
    if (of(pawn) != nullptr) {
        DepartmentMember& member = reg.get<DepartmentMember>(pawn);
        member.own = static_cast<uint8_t>(member.own | what);
    }
}

void DepartmentSystem::groupChanged(Entity pawn) {
    const std::string group = things_.registry().get<Colonist>(pawn).workGroup;
    const Department* d = named(group);
    std::string ignored;
    if (d != nullptr) {
        join(pawn, d->id, true, ignored);
    } else if (!departments_.empty()) {
        join(pawn, 0, true, ignored);  // out, or in a plain group of the player's: no rule moves them
        things_.registry().get<Colonist>(pawn).workGroup = group;
    }
}

void DepartmentSystem::areaRemoved(AreaId area) {
    for (Department& d : departments_) {
        if (d.area == area) {
            d.area = kNoArea;
        }
    }
}

void DepartmentSystem::outfitRemoved(uint32_t outfit) {
    for (Department& d : departments_) {
        if (d.outfit == outfit) {
            d.outfit = 0;
        }
    }
}

DepartmentSystem::Doing DepartmentSystem::doingNow(Entity pawn) const {
    const entt::registry& reg = things_.registry();
    const Worker* worker = reg.try_get<Worker>(pawn);
    if (worker == nullptr || !reg.all_of<Position>(pawn) || health_.incapacitated(pawn) || reg.any_of<Fighter, CaravanMember>(pawn) ||
        worker->job.type == JobType::BedRest) {
        return Doing::Unable;
    }
    if (worker->job.workType.valid() || worker->job.forced) {
        return Doing::Working;
    }
    if (worker->job.type == JobType::Wait) {
        return Doing::Idle;
    }
    if (worker->job.type == JobType::Recreate) {
        const Schedule* schedule = reg.try_get<Schedule>(pawn);
        const bool free = schedule == nullptr || schedule->hours[static_cast<size_t>(time_.hourOfDay())] == ScheduleKind::Joy;
        return free ? Doing::Off : Doing::Idle;  // playing in working hours: there was nothing to do
    }
    return Doing::Off;
}

void DepartmentSystem::count(int hour) {
    for (const Entity pawn : people()) {
        const Department* d = of(pawn);
        if (d == nullptr) {
            continue;
        }
        DepartmentHour& tally = findMutable(d->id)->day[static_cast<size_t>(hour)];
        switch (doingNow(pawn)) {
            case Doing::Working: ++tally.working; break;
            case Doing::Idle: ++tally.idle; break;
            case Doing::Unable: ++tally.unable; break;
            case Doing::Off: ++tally.off; break;
        }
    }
}

void DepartmentSystem::step() {
    if (time_.seconds % kSecondsPerHour == 0) {
        peak_ = std::max(peak_, static_cast<int>(people().size()));
    }
    if (!knowsPeople_ || (departments_.empty() && time_.seconds % kSecondsPerHour == 0)) {
        welcome();
    }
    if (departments_.empty() || time_.seconds % 60 != 0) {
        return;
    }
    const int hour = time_.hourOfDay();
    if (time_.seconds % kSecondsPerHour == 0) {
        for (Department& d : departments_) {
            d.day[static_cast<size_t>(hour)] = DepartmentHour{};
            const DepartmentMember* member = things_.exists(d.head) ? things_.registry().try_get<DepartmentMember>(d.head) : nullptr;
            const Health* health = member != nullptr ? things_.registry().try_get<Health>(d.head) : nullptr;
            const bool lost = member == nullptr || member->department != d.id || (health != nullptr && health->dead) ||
                              things_.registry().all_of<Prisoner>(d.head);
            if (d.head != kNoEntity && lost) {
                d.head = kNoEntity;
                d.headChosen = false;
            }
            if (d.head == kNoEntity) {
                d.head = bestHead(d);
            }
        }
        for (const Entity pawn : people()) {
            Colonist& person = things_.registry().get<Colonist>(pawn);
            if (things_.registry().all_of<DepartmentMember>(pawn) || person.protagonist) {
                continue;
            }
            // Back from another map with its group's name still on it, or new here.
            if (const Department* old = named(person.workGroup)) {
                std::string ignored;
                enter(pawn, old->id, false, ignored);
            } else if (placing_ && person.workGroup.empty()) {
                place(pawn);
            }
        }
        welcome();
        applyEveryone();
    }
    weighHeads();
    count(hour);
}

DepartmentsSaved DepartmentSystem::saved() const {
    DepartmentsSaved out;
    out.nextId = nextId_;
    out.peak = peak_;
    out.placing = placing_;
    out.departments = departments_;
    out.assignNew = assignNew_;
    out.knowsPeople = knowsPeople_;
    out.ratios = ratios_;
    // Those away on another map too: they come home to the work the player set for them.
    const auto stays = [&](Entity pawn) { return things_.registry().valid(pawn) && things_.registry().any_of<Colonist, AwayPawn>(pawn); };
    std::copy_if(known_.begin(), known_.end(), std::back_inserter(out.known), stays);
    std::copy_if(byHand_.begin(), byHand_.end(), std::back_inserter(out.byHand), stays);
    std::copy_if(undo_.begin(), undo_.end(), std::back_inserter(out.undo), [&](const AssignUndo& u) { return stays(u.pawn); });
    for (const auto [pawn, member] : things_.registry().view<const DepartmentMember>().each()) {
        out.members.emplace_back(pawn, member);
    }
    std::sort(out.members.begin(), out.members.end(), [](const auto& a, const auto& b) { return a.first < b.first; });
    return out;
}

bool DepartmentSystem::restore(const DepartmentsSaved& saved, std::string& error) {
    uint32_t last = 0;
    for (const Department& d : saved.departments) {
        if (d.id <= last || d.id >= saved.nextId || d.shifts < 1 || d.shifts > 4) {
            error = "the save file has a bad department";
            return false;
        }
        last = d.id;
    }
    departments_ = saved.departments;
    nextId_ = saved.nextId;
    peak_ = saved.peak;
    placing_ = saved.placing;
    assignNew_ = saved.assignNew;
    knowsPeople_ = saved.knowsPeople;
    ratios_ = saved.ratios;
    known_ = saved.known;
    byHand_ = saved.byHand;
    undo_ = saved.undo;
    for (Department& d : departments_) {
        if (d.head != kNoEntity && !things_.registry().valid(d.head)) {
            d.head = kNoEntity;
        }
    }
    for (const auto& [pawn, member] : saved.members) {
        if (!things_.registry().valid(pawn) || (member.department != 0 && find(member.department) == nullptr) || member.shift > 3) {
            error = "the save file has a bad department member";
            return false;
        }
        things_.registry().emplace_or_replace<DepartmentMember>(pawn, member);
    }
    return true;
}

void DepartmentSystem::hashState(StateHasher& h) const {
    if (!assignNew_ || !ratios_.empty() || !undo_.empty()) {  // a colony that never touched auto assign keeps the hash it had
        h.add(assignNew_ ? 1 : 0);
        for (const auto& [role, percent] : ratios_) {
            h.add(static_cast<uint64_t>(role.size()));
            h.add(percent);
        }
        h.add(static_cast<uint64_t>(undo_.size()));
    }
    if (departments_.empty()) {
        return;  // colonies without departments keep the hash they had
    }
    const DepartmentsSaved all = saved();
    h.add(static_cast<uint64_t>(all.nextId));
    h.add(all.placing ? 1 : 0);
    for (const Department& d : all.departments) {
        h.add(static_cast<uint64_t>(d.id));
        for (const DepartmentWork& w : d.work) {
            h.add(static_cast<int>(w.priority));
        }
        for (const ScheduleKind kind : d.hours) {
            h.add(static_cast<int>(kind));
        }
        h.add(d.shifts);
        h.add(d.lead);
        h.add(d.share);
        h.add(static_cast<uint64_t>(d.area));
        h.add(static_cast<uint64_t>(entt::to_integral(d.head)));
        for (const DepartmentHour& t : d.day) {
            h.add(static_cast<uint64_t>(t.working) * 1000003u + t.idle);
        }
    }
    for (const auto& [pawn, member] : all.members) {
        h.add(static_cast<uint64_t>(entt::to_integral(pawn)));
        h.add(static_cast<uint64_t>(member.department) * 65536u + member.shift * 256u + member.own);
        if (!member.first.empty()) {
            h.add(roleFor(member.first));
        }
    }
}

}  // namespace colony
