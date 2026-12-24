// Auto assign: who does what first (docs/design/departments.md "Auto assign", sneed 2026-12-22). Everyone does what they are best
// at first; a needed role nobody has is filled before that by the best person for it, whose own best work then comes second.
#include "ColonySim/Departments.h"

#include "ColonySim/Colonist.h"
#include "ColonySim/Defs.h"
#include "ColonySim/Husbandry.h"
#include "ColonySim/Jobs.h"
#include "ColonySim/Prisoners.h"
#include "ColonySim/Things.h"

#include <algorithm>

namespace colony {

namespace {

constexpr int kAssignPassionMinor = 3;  // a passion counts as this many levels, as when departments are filled
constexpr int kAssignPassionMajor = 6;
constexpr int kAssignAnyoneFit = 4;     // how well anyone suits work that asks for no skill
constexpr int kAssignSwapPasses = 20;

// A post to fill: a role, in a department or (0) outside them.
struct AssignSlot {
    uint32_t department = 0;
    int role = -1;
    double want = 0.0;
    int have = 0;
    int left = 0;  // still to be given out in this plan
};

int assignPriorityIn(const std::vector<DepartmentWork>& list, const std::string& workType) {
    for (const DepartmentWork& w : list) {
        if (w.workType == workType) {
            return w.priority;
        }
    }
    return 0;
}

int assignLevel(const Colonist& person, const std::string& skill) {
    const SkillRecord* record = person.skill(skill);
    return record != nullptr && !record->disabled ? record->level : 0;
}

std::vector<uint8_t> assignWorkNow(const WorkSettings& own) {
    std::vector<uint8_t> out;
    for (const WorkPriority& entry : own.entries) {
        out.push_back(entry.priority);
    }
    return out;
}

}  // namespace

int DepartmentSystem::ratio(int role) const {
    if (role < 0 || static_cast<size_t>(role) >= roles_.size()) {
        return 0;
    }
    for (const auto& [name, percent] : ratios_) {
        if (name == roles_[static_cast<size_t>(role)].name) {
            return percent;
        }
    }
    return roles_[static_cast<size_t>(role)].ratio;
}

bool DepartmentSystem::setRatio(const std::string& role, int percent, std::string& error) {
    const auto it = std::find_if(roles_.begin(), roles_.end(), [&](const WorkRole& r) { return r.name == role; });
    if (it == roles_.end()) {
        error = "there is no role '" + role + "'";
        return false;
    }
    if (percent < 0 || percent > ratioMax_) {
        error = "a role's ratio is 0 to " + std::to_string(ratioMax_) + " percent";
        return false;
    }
    ratios_.erase(std::remove_if(ratios_.begin(), ratios_.end(), [&](const auto& r) { return r.first == role; }), ratios_.end());
    if (percent != it->ratio) {
        ratios_.emplace_back(role, percent);
        std::sort(ratios_.begin(), ratios_.end());
    }
    return true;
}

bool DepartmentSystem::roleOpen(int role) const {
    if (ratio(role) <= 0) {
        return false;
    }
    const std::string& when = roles_[static_cast<size_t>(role)].when;
    const entt::registry& reg = things_.registry();
    if (when == "prisoners") {
        const auto held = reg.view<const Prisoner>();
        return held.begin() != held.end();
    }
    if (when == "animals") {
        for (const auto [animal, care] : reg.view<const AnimalCare>().each()) {
            (void)animal;
            if (care.tamedAt >= 0) {
                return true;
            }
        }
        return false;
    }
    return true;
}

int DepartmentSystem::roleFor(const std::string& workType) const {
    for (size_t r = 0; r < roles_.size(); ++r) {
        if (roles_[r].work.front().workType == workType) {
            return static_cast<int>(r);
        }
    }
    return -1;
}

int DepartmentSystem::roleFit(const Colonist& person, int role) const {
    const WorkRole& r = roles_[static_cast<size_t>(role)];
    const int index = jobs_.workTypeIndex(defs_.idOf("WorkTypes", r.work.front().workType));
    if (index < 0) {
        return -1;
    }
    for (const std::string& tag : jobs_.workTypes()[static_cast<size_t>(index)].workTags) {
        if (std::find(person.disabledWorkTags.begin(), person.disabledWorkTags.end(), tag) != person.disabledWorkTags.end()) {
            return -1;
        }
    }
    if (r.skill.empty()) {
        return kAssignAnyoneFit;
    }
    const SkillRecord* record = person.skill(r.skill);
    if (record == nullptr || record->disabled) {
        return -1;
    }
    return record->level + (record->passion == Passion::Major ? kAssignPassionMajor : record->passion == Passion::Minor ? kAssignPassionMinor : 0);
}

int DepartmentSystem::bestRole(const Colonist& person) const {
    int best = -1;
    int most = 0;
    for (int r = 0; r < static_cast<int>(roles_.size()); ++r) {
        const int suits = roles_[static_cast<size_t>(r)].skill.empty() || !roleOpen(r) ? -1 : roleFit(person, r);
        if (suits > most) {
            best = r;
            most = suits;
        }
    }
    return best;
}

int DepartmentSystem::roleOf(Entity pawn) const {
    const entt::registry& reg = things_.registry();
    const Colonist* person = reg.valid(pawn) ? reg.try_get<Colonist>(pawn) : nullptr;
    const WorkSettings* own = person != nullptr ? reg.try_get<WorkSettings>(pawn) : nullptr;
    if (own == nullptr) {
        return -1;
    }
    int best = -1;
    int most = -1;
    for (int r = 0; r < static_cast<int>(roles_.size()); ++r) {
        const WorkRole& role = roles_[static_cast<size_t>(r)];
        const int index = jobs_.workTypeIndex(defs_.idOf("WorkTypes", role.work.front().workType));
        if (index < 0 || static_cast<size_t>(index) >= own->entries.size() || own->entries[static_cast<size_t>(index)].disabled ||
            own->entries[static_cast<size_t>(index)].priority != 1) {
            continue;
        }
        const int suits = std::max(0, roleFit(*person, r)) + (role.onCall ? 0 : 1000);  // on call beside other work: the other is theirs
        if (suits > most) {
            best = r;
            most = suits;
        }
    }
    return best;
}

bool DepartmentSystem::isOwnColonist(Entity pawn) const {
    const Colonist* person = things_.registry().try_get<Colonist>(pawn);
    return person != nullptr && person->protagonist;
}

bool DepartmentSystem::setByHand(Entity pawn) const {
    return std::binary_search(byHand_.begin(), byHand_.end(), pawn);
}

std::vector<AssignChange> DepartmentSystem::planAssign(Entity only, bool byHandToo) const {
    const entt::registry& reg = things_.registry();
    std::vector<AssignChange> out;
    std::vector<Entity> workers;  // everyone but the player's own colonist
    std::vector<const Colonist*> person;
    for (const Entity pawn : people()) {
        if (pawn != only && isOwnColonist(pawn)) {
            continue;
        }
        workers.push_back(pawn);
        const bool taken = only != kNoEntity ? pawn == only : byHandToo || !setByHand(pawn);
        if (taken) {
            AssignChange c;
            c.pawn = pawn;
            c.before = roleOf(pawn);
            const Department* d = of(pawn);
            c.departmentBefore = c.department = d != nullptr ? d->id : 0;
            out.push_back(std::move(c));
            person.push_back(&reg.get<Colonist>(pawn));
        }
    }
    if (out.empty() || roles_.empty()) {
        return {};
    }

    // The posts: each open role, in even parts or the player's ratios; inside a department, of the people it should have.
    std::vector<AssignSlot> slots;
    const auto firstOf = [](const Department& d) {
        int first = JobSystem::kMaxPriority + 1;
        for (const DepartmentWork& w : d.work) {
            first = std::min(first, static_cast<int>(w.priority));
        }
        return first;
    };
    // The roles of a department: its first work, and needed work it does second that no department does first (Works mines).
    const auto rolesIn = [&](const Department& d, int r) {
        const std::string& type = roles_[static_cast<size_t>(r)].work.front().workType;
        const int priority = assignPriorityIn(d.work, type);
        return priority > 0 && (priority == firstOf(d) || (roles_[static_cast<size_t>(r)].needed && std::none_of(departments_.begin(), departments_.end(), [&](const Department& other) {
                                   return assignPriorityIn(other.work, type) == firstOf(other) && !other.work.empty();
                               })));
    };
    const auto post = [&](const Department* d, double hands) {
        std::vector<int> roles;
        int parts = 0;
        for (int r = 0; r < static_cast<int>(roles_.size()); ++r) {
            if (roleOpen(r) && (d == nullptr || rolesIn(*d, r))) {
                roles.push_back(r);
                parts += ratio(r);
            }
        }
        for (const int r : roles) {
            slots.push_back(AssignSlot{d != nullptr ? d->id : 0, r, hands * ratio(r) / parts, 0, 0});
        }
        if (roles.empty()) {
            slots.push_back(AssignSlot{d != nullptr ? d->id : 0, -1, hands, 0, 0});
        }
    };
    int outside = 0;
    for (const Entity pawn : workers) {
        outside += of(pawn) == nullptr ? 1 : 0;
    }
    if (outside > 0) {
        post(nullptr, outside);
    }
    for (const Department& d : departments_) {
        post(&d, d.joins ? target(d) : size(d.id));
    }
    // Who keeps their work counts as having the post.
    std::vector<int> held(roles_.size(), 0);
    size_t next = 0;
    for (const Entity pawn : workers) {
        if (next < out.size() && out[next].pawn == pawn) {
            ++next;
            continue;
        }
        const int role = roleOf(pawn);
        const Department* d = of(pawn);
        const uint32_t in = d != nullptr ? d->id : 0;
        if (role >= 0) {
            ++held[static_cast<size_t>(role)];
        }
        for (AssignSlot& s : slots) {
            s.have += s.department == in && (s.role == role || s.role < 0) ? 1 : 0;
        }
    }
    const auto gap = [&](const AssignSlot& s) { return s.role >= 0 && roles_[static_cast<size_t>(s.role)].needed && held[static_cast<size_t>(s.role)] == 0; };
    // How well person `i` suits a post, or -1: levels, with a little in favour of where they are now.
    std::vector<uint8_t> stays(out.size(), 0);  // the head, those the player put there, and those in no department: they move nowhere
    for (size_t i = 0; i < out.size(); ++i) {
        const Department* d = of(out[i].pawn);
        const DepartmentMember* member = reg.try_get<DepartmentMember>(out[i].pawn);
        stays[i] = only != kNoEntity || d == nullptr || d->head == out[i].pawn || (member->own & kOwnPlace) != 0 ? 1 : 0;
    }
    const auto suits = [&](size_t i, const AssignSlot& s) {
        const bool here = s.department == out[i].departmentBefore;
        if (!here) {
            const Department* d = find(s.department);
            if (stays[i] != 0 || d == nullptr || !d->joins || fit(*person[i], *d) < 0) {
                return -1;
            }
        }
        const int level = s.role >= 0 ? roleFit(*person[i], s.role) : kAssignAnyoneFit;
        return level < 0 ? -1 : level * 4 + (here ? 2 : 0) + (here && s.role == out[i].before ? 1 : 0);
    };
    std::vector<int> place(out.size(), -1);
    // One person (or somebody no post was left for): a gap in needed work first, then what suits them and is short of hands.
    const auto placeOne = [&](size_t i) {
        double best = 0.0;
        for (size_t s = 0; s < slots.size(); ++s) {
            const int level = suits(i, slots[s]);
            if (level < 0) {
                continue;
            }
            const double want = std::max(1.0, slots[s].want);
            const double score = level / 4.0 + 20.0 * (slots[s].want - slots[s].have) / want + (gap(slots[s]) ? 1000.0 : 0.0);
            if (place[i] < 0 || score > best) {
                place[i] = static_cast<int>(s);
                best = score;
            }
        }
        if (place[i] >= 0) {
            AssignSlot& s = slots[static_cast<size_t>(place[i])];
            ++s.have;
            if (s.role >= 0) {
                ++held[static_cast<size_t>(s.role)];
            }
        }
    };
    if (only != kNoEntity) {
        placeOne(0);
    } else {
        // The posts to give out, one per person: gaps in needed work in their order, then wherever most is missing.
        for (size_t given = 0; given < out.size(); ++given) {
            size_t most = 0;
            for (size_t s = 1; s < slots.size(); ++s) {
                const bool a = gap(slots[s]);
                const bool b = gap(slots[most]);
                if (a != b ? a : !a && slots[s].want - slots[s].have > slots[most].want - slots[most].have) {
                    most = s;
                }
            }
            ++slots[most].have;
            ++slots[most].left;
            if (slots[most].role >= 0) {
                ++held[static_cast<size_t>(slots[most].role)];
            }
        }
        // The best at each first, then people change places as long as the colony is better off for it.
        struct Pair {
            int level;
            size_t who;
            size_t slot;
        };
        std::vector<Pair> pairs;
        for (size_t i = 0; i < out.size(); ++i) {
            for (size_t s = 0; s < slots.size(); ++s) {
                const int level = slots[s].left > 0 ? suits(i, slots[s]) : -1;
                if (level >= 0) {
                    pairs.push_back(Pair{level, i, s});
                }
            }
        }
        std::stable_sort(pairs.begin(), pairs.end(), [](const Pair& a, const Pair& b) { return a.level > b.level; });
        for (const Pair& p : pairs) {
            if (place[p.who] < 0 && slots[p.slot].left > 0) {
                place[p.who] = static_cast<int>(p.slot);
                --slots[p.slot].left;
            }
        }
        std::vector<std::vector<int>> table(out.size(), std::vector<int>(slots.size(), -1));
        for (size_t i = 0; i < out.size(); ++i) {
            for (size_t s = 0; s < slots.size(); ++s) {
                table[i][s] = suits(i, slots[s]);
            }
        }
        bool better = true;
        for (int pass = 0; better && pass < kAssignSwapPasses; ++pass) {
            better = false;
            for (size_t i = 0; i < out.size(); ++i) {
                for (size_t j = i + 1; j < out.size(); ++j) {
                    if (place[i] == place[j]) {
                        continue;
                    }
                    // A person with no post yet counts as nothing, so a swap that gives them one always helps.
                    const auto worth = [&](size_t who, int s) { return s < 0 ? -100 : table[who][static_cast<size_t>(s)]; };
                    const int a = worth(i, place[j]);
                    const int b = worth(j, place[i]);
                    if (a != -1 && b != -1 && a + b > worth(i, place[i]) + worth(j, place[j])) {
                        std::swap(place[i], place[j]);
                        better = true;
                    }
                }
            }
        }
        for (size_t s = 0; s < slots.size(); ++s) {  // posts nobody could take
            slots[s].have -= slots[s].left;
            if (slots[s].role >= 0) {
                held[static_cast<size_t>(slots[s].role)] -= slots[s].left;
            }
        }
        for (size_t i = 0; i < out.size(); ++i) {
            if (place[i] < 0) {
                placeOne(i);
            }
        }
    }

    // On-call work nobody has as their own: the best at it does it first when it comes up.
    std::vector<Entity> onCall(roles_.size(), kNoEntity);
    for (int r = 0; r < static_cast<int>(roles_.size()); ++r) {
        if (!roles_[static_cast<size_t>(r)].onCall || held[static_cast<size_t>(r)] > 0 || !roleOpen(r)) {
            continue;
        }
        int most = 0;
        bool somebody = false;  // one who keeps their work already does it first
        size_t at = 0;
        for (const Entity pawn : workers) {
            const bool planned = at < out.size() && out[at].pawn == pawn;
            at += planned ? 1 : 0;
            const int index = jobs_.workTypeIndex(defs_.idOf("WorkTypes", roles_[static_cast<size_t>(r)].work.front().workType));
            const std::vector<WorkPriority>& own = reg.get<WorkSettings>(pawn).entries;
            somebody = somebody || (!planned && static_cast<size_t>(index) < own.size() && own[static_cast<size_t>(index)].priority == 1);
            const int level = roleFit(reg.get<Colonist>(pawn), r);
            if (level > most) {
                most = level;
                onCall[static_cast<size_t>(r)] = pawn;
            }
        }
        if (somebody) {
            onCall[static_cast<size_t>(r)] = kNoEntity;
        }
    }

    const std::vector<bool> covered = coverage();
    const auto& types = jobs_.workTypes();
    for (size_t i = 0; i < out.size(); ++i) {
        AssignChange& c = out[i];
        const WorkSettings& own = reg.get<WorkSettings>(c.pawn);
        c.work = assignWorkNow(own);
        if (place[i] < 0) {
            continue;  // can do none of it: stays as they are
        }
        const AssignSlot& slot = slots[static_cast<size_t>(place[i])];
        c.department = slot.department;
        c.role = slot.role;
        const int best = bestRole(*person[i]);
        c.best = best != c.role && best >= 0 && (c.role < 0 || roleFit(*person[i], best) > roleFit(*person[i], c.role)) ? best : -1;
        if (const Department* d = find(c.department)) {
            DepartmentMember member;
            member.first = c.role >= 0 ? roles_[static_cast<size_t>(c.role)].work.front().workType : std::string();
            member.second = c.best >= 0 ? roles_[static_cast<size_t>(c.best)].work.front().workType : std::string();
            c.work = workIn(*d, member, own, covered);
        } else if (c.role >= 0) {
            for (size_t w = 0; w < types.size() && w < c.work.size(); ++w) {
                if (own.entries[w].disabled) {
                    continue;
                }
                const std::string& type = types[w].defName;
                int priority = assignPriorityIn(roles_[static_cast<size_t>(c.role)].work, type);
                if (priority == 0) {
                    priority = assignPriorityIn(numbers_.everyone, type);
                }
                if (priority == 0 && c.best >= 0 && assignPriorityIn(roles_[static_cast<size_t>(c.best)].work, type) == 1) {
                    priority = secondPriority_;
                }
                for (size_t r = 0; priority == 0 && r < roles_.size(); ++r) {
                    if (assignPriorityIn(roles_[r].work, type) == 0) {
                        continue;
                    }
                    const bool taken = held[r] > 0 || onCall[r] != kNoEntity;
                    if (onCall[r] == c.pawn) {
                        priority = 1;
                    } else if (roles_[r].skilled && taken && assignLevel(*person[i], roles_[r].skill) < poorLevel_) {
                        break;  // no raw cooks while there is a real one
                    } else {
                        priority = otherPriority_;
                    }
                    if (priority == 0) {
                        break;
                    }
                }
                for (size_t r = 0; r < roles_.size(); ++r) {  // on call goes before what they are best at too
                    priority = onCall[r] == c.pawn && roles_[r].work.front().workType == type ? 1 : priority;
                }
                c.work[w] = static_cast<uint8_t>(priority);
            }
        }
        c.changes = c.department != c.departmentBefore || c.work != assignWorkNow(own);
    }
    return out;
}

bool DepartmentSystem::autoAssign(Entity only, bool byHandToo, std::string& error) {
    entt::registry& reg = things_.registry();
    const std::vector<AssignChange> plan = planAssign(only, byHandToo);
    if (plan.empty()) {
        error = only != kNoEntity ? "only a colonist who works can be assigned" : "there is nobody to assign";
        return false;
    }
    if (std::none_of(plan.begin(), plan.end(), [](const AssignChange& c) { return c.changes; })) {
        error = only != kNoEntity ? "they already have the work that suits them and the colony best" : "everyone already has the work that suits them and the colony best";
        return false;
    }
    undo_.clear();
    std::string ignored;
    for (const AssignChange& c : plan) {
        if (!c.changes) {
            continue;
        }
        AssignUndo u;
        u.pawn = c.pawn;
        u.before = assignWorkNow(reg.get<WorkSettings>(c.pawn));
        u.departmentBefore = c.departmentBefore;
        u.department = c.department;
        u.byHand = setByHand(c.pawn);
        const DepartmentMember* old = reg.try_get<DepartmentMember>(c.pawn);
        if (old != nullptr) {
            u.shift = old->shift;
            u.own = old->own;
            u.first = old->first;
            u.second = old->second;
        }
        undo_.push_back(std::move(u));
        if (c.department != c.departmentBefore) {
            enter(c.pawn, c.department, false, ignored);
        }
        if (c.department != 0) {
            DepartmentMember& member = reg.get<DepartmentMember>(c.pawn);
            member.own = static_cast<uint8_t>(member.own & ~kOwnWork);
            member.first = c.role >= 0 ? roles_[static_cast<size_t>(c.role)].work.front().workType : std::string();
            member.second = c.best >= 0 ? roles_[static_cast<size_t>(c.best)].work.front().workType : std::string();
        }
        byHand_.erase(std::remove(byHand_.begin(), byHand_.end(), c.pawn), byHand_.end());
        std::vector<WorkPriority>& own = reg.get<WorkSettings>(c.pawn).entries;
        for (size_t w = 0; w < own.size() && w < c.work.size(); ++w) {
            own[w].priority = c.work[w];
        }
    }
    applyEveryone();
    for (AssignUndo& u : undo_) {
        u.after = assignWorkNow(reg.get<WorkSettings>(u.pawn));
    }
    return true;
}

bool DepartmentSystem::undoAssign(std::string& error) {
    if (undo_.empty()) {
        error = "there is no auto assign to take back";
        return false;
    }
    entt::registry& reg = things_.registry();
    std::string ignored;
    for (const AssignUndo& u : undo_) {
        if (!reg.valid(u.pawn) || !reg.all_of<Colonist, WorkSettings>(u.pawn)) {
            continue;
        }
        const Department* now = of(u.pawn);
        if ((now != nullptr ? now->id : 0) == u.department && (u.department == 0 || (reg.get<DepartmentMember>(u.pawn).own & kOwnPlace) == (u.own & kOwnPlace))) {
            if (u.department != u.departmentBefore && find(u.departmentBefore) != nullptr) {
                enter(u.pawn, u.departmentBefore, false, ignored);
                reg.get<DepartmentMember>(u.pawn).shift = static_cast<uint8_t>(std::min<int>(u.shift, find(u.departmentBefore)->shifts - 1));
            }
            if (DepartmentMember* member = reg.try_get<DepartmentMember>(u.pawn)) {
                member->own = static_cast<uint8_t>(member->own | u.own);
                member->first = u.first;
                member->second = u.second;
            }
        }
        if (u.byHand && !setByHand(u.pawn)) {
            byHand_.insert(std::lower_bound(byHand_.begin(), byHand_.end(), u.pawn), u.pawn);
        }
        std::vector<WorkPriority>& own = reg.get<WorkSettings>(u.pawn).entries;
        for (size_t w = 0; w < own.size() && w < u.before.size(); ++w) {
            if (own[w].priority == u.after[w]) {  // what the player changed since stays
                own[w].priority = u.before[w];
            }
        }
    }
    undo_.clear();
    applyEveryone();
    return true;
}

void DepartmentSystem::welcome() {
    entt::registry& reg = things_.registry();
    const std::vector<Entity> all = people();
    if (!knowsPeople_) {
        known_ = all;  // whoever is here from the start keeps the work they came with
        knowsPeople_ = !all.empty();
        return;
    }
    known_.erase(std::remove_if(known_.begin(), known_.end(), [&](Entity pawn) { return !reg.valid(pawn); }), known_.end());
    for (const Entity pawn : all) {
        if (std::binary_search(known_.begin(), known_.end(), pawn)) {
            continue;
        }
        known_.insert(std::lower_bound(known_.begin(), known_.end(), pawn), pawn);
        const std::vector<WorkPriority>& own = reg.get<WorkSettings>(pawn).entries;
        const bool fresh = std::all_of(own.begin(), own.end(), [](const WorkPriority& w) { return w.disabled || w.priority == JobSystem::kDefaultPriority; });
        if (!assignNew_ || !fresh || isOwnColonist(pawn) || setByHand(pawn)) {
            continue;
        }
        const std::vector<AssignUndo> kept = undo_;  // taking back is for what the player pressed
        std::string ignored;
        autoAssign(pawn, false, ignored);
        undo_ = kept;
    }
}

}  // namespace colony
