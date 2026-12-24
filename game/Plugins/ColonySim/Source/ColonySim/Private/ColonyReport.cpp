// What is short, idle and stuck in the colony (docs/design/departments.md).
#include "ColonySim/ColonyReport.h"

#include "ColonySim/Bills.h"
#include "ColonySim/Colonist.h"
#include "ColonySim/Construction.h"
#include "ColonySim/Defs.h"
#include "ColonySim/Departments.h"
#include "ColonySim/Jobs.h"
#include "ColonySim/Map.h"
#include "ColonySim/Needs.h"
#include "ColonySim/Prisoners.h"
#include "ColonySim/Sim.h"
#include "ColonySim/StockKeeper.h"
#include "ColonySim/Things.h"
#include "ColonySim/Zones.h"

#include <algorithm>
#include <cstdio>
#include <map>
#include <utility>

namespace colony {

namespace {

constexpr int kReportMostWaiting = 200;       // more waiting jobs than this are not counted
constexpr int kReportBehindJobs = 15;         // jobs waiting before a department with everyone busy counts as behind
constexpr int kReportAddTarget = 200;  // what a press on "Add a target" asks for
constexpr float kReportIdleShare = 0.3f;      // of the hours they could have worked
constexpr uint32_t kReportIdleMinutes = 240;  // person-minutes watched before idling is judged
constexpr float kReportFoodDays = 3.0f;
constexpr int kReportLooseItems = 5;

std::string reportCount(int n, const char* one, const char* many) {
    return std::to_string(n) + " " + (n == 1 ? one : many);
}

DepartmentCommand reportFix(DepartmentAction action, uint32_t id = 0, int value = 0) {
    DepartmentCommand c;
    c.action = action;
    c.id = id;
    c.value = value;
    return c;
}

struct ReportOrderText {
    std::string text;
    std::string advice;
};

ReportOrderText reportOrder(const DefDatabase& defs, const StockOrder& order, int have, int want) {
    const std::string item = defs.get(order.item).label();
    const std::string about = order.about.valid() ? defs.get(order.about).label() : std::string();
    ReportOrderText out;
    out.text = item + ": " + std::to_string(have) + " of " + std::to_string(want);
    switch (order.state) {
        case StockState::NoBench:
            out.text += ", and there is nothing to make it at";
            out.advice = "Build a " + about + ".";
            break;
        case StockState::NoIngredient:
            out.text += ", and there is no " + (about.empty() ? std::string("material") : about) + " to make it from";
            break;
        case StockState::NobodyWorks:
            out.text += ", and nobody does that work or is skilled enough";
            out.advice = "Give the work to a department with a skilled person in it.";
            break;
        case StockState::Farmed:
            out.text += ", and it only comes from fields";
            out.advice = "Plant " + about + " in a growing zone.";
            break;
        case StockState::NoSource:
            out.text += ", and none can be found near the base";
            out.advice = "Trade for it, or look further away.";
            break;
        case StockState::Met:
        case StockState::Working:
        case StockState::Paused: break;
    }
    return out;
}

}  // namespace

ColonyReport colonyReport(Sim& sim) {
    ColonyReport out;
    const entt::registry& reg = sim.things().registry();
    const DefDatabase& defs = sim.defs();
    const DepartmentSystem& departments = sim.departments();
    JobSystem& jobs = sim.jobs();
    const std::vector<Entity> people = departments.people();
    const std::vector<JobSystem::WorkType>& types = jobs.workTypes();
    out.people = static_cast<int>(people.size());
    for (const Department& d : departments.departments()) {
        DepartmentReport r;
        r.id = d.id;
        r.target = departments.target(d);
        r.span = departments.headSpan(d);
        out.departments.push_back(r);
    }
    const auto rowOf = [&](Entity pawn) -> DepartmentReport* {
        const Department* d = departments.of(pawn);
        for (DepartmentReport& r : out.departments) {
            if (d != nullptr && r.id == d->id) {
                return &r;
            }
        }
        return nullptr;
    };

    // Who does what now.
    int bedless = 0;
    std::vector<int> doers(types.size(), 0);
    std::vector<Entity> asker(types.size(), kNoEntity);  // somebody to look for that work with: one who does it if there is one
    for (const Entity pawn : people) {
        DepartmentReport* row = rowOf(pawn);
        const Colonist& person = reg.get<Colonist>(pawn);
        out.noDepartment += row == nullptr && !person.protagonist ? 1 : 0;
        const DepartmentSystem::Doing doing = departments.doingNow(pawn);
        const auto tally = [&](auto& t) {
            ++(doing == DepartmentSystem::Doing::Working  ? t.working
               : doing == DepartmentSystem::Doing::Idle   ? t.idle
               : doing == DepartmentSystem::Doing::Unable ? t.unable
                                                          : t.off);
        };
        tally(out);
        if (row != nullptr) {
            ++row->people;
            tally(*row);
        }
        if (!reg.all_of<Position>(pawn)) {
            continue;
        }
        bedless += reg.all_of<Needs>(pawn) && jobs.bedOf(pawn) == kNoEntity ? 1 : 0;
        const WorkSettings& own = reg.get<WorkSettings>(pawn);
        for (size_t w = 0; w < types.size() && w < own.entries.size(); ++w) {
            if (own.entries[w].disabled) {
                continue;
            }
            const bool does = own.entries[w].priority > 0;
            if (asker[w] == kNoEntity || (does && doers[w] == 0)) {
                asker[w] = pawn;
            }
            doers[w] += does ? 1 : 0;
        }
    }

    // Work waiting.
    for (size_t w = 0; w < types.size(); ++w) {
        if (types[w].defName == "Patient" || types[w].defName == "PatientBedRest" || asker[w] == kNoEntity) {
            continue;
        }
        CellPos at;
        const int waiting = jobs.waitingWork(w, asker[w], kReportMostWaiting, at);
        if (waiting == 0) {
            continue;
        }
        const Department* in = departments.doing(types[w].defName);
        const std::string label = defs.get(types[w].def).label();
        DepartmentReport* row = nullptr;
        for (DepartmentReport& r : out.departments) {
            row = in != nullptr && r.id == in->id ? &r : row;
        }
        if (row != nullptr) {
            row->waiting += waiting;
        }
        ColonyIssue issue;
        issue.hasPlace = true;
        issue.place = at;
        const std::string jobsText = (waiting >= kReportMostWaiting ? "Over " + std::to_string(kReportMostWaiting) + " jobs" : reportCount(waiting, "job", "jobs"));
        if (doers[w] == 0) {
            issue.kind = ColonyIssue::Kind::Stuck;
            issue.weight = 2;
            issue.text = jobsText + " waiting for " + label + ", and nobody does that work";
            issue.advice = departments.departments().empty() ? "Switch it on for somebody in the Work tab." : "Add it to a department's work.";
            out.issues.push_back(std::move(issue));
        } else if (row != nullptr && waiting >= std::max(kReportBehindJobs, 3 * row->people) && row->idle * 4 <= row->people) {
            issue.kind = ColonyIssue::Kind::Short;
            issue.text = in->name + " can't keep up: " + jobsText + " waiting for " + label;
            issue.advice = "Give the department a bigger share of the people.";
            if (in->joins) {
                issue.fixLabel = "Bigger share";
                issue.fix = reportFix(DepartmentAction::Share, in->id, std::min(99, in->share + 1));
            }
            out.issues.push_back(std::move(issue));
        }
    }

    // Departments with too little to do, or too many people for their head. When many are, that is one thing to say, not many.
    bool uneven = false;
    std::vector<size_t> idlers;
    std::vector<size_t> crowded;
    for (size_t i = 0; i < out.departments.size(); ++i) {
        DepartmentReport& r = out.departments[i];
        uint32_t idle = 0;
        uint32_t worked = 0;
        for (const DepartmentHour& t : departments.departments()[i].day) {
            idle += t.idle;
            worked += t.working;
        }
        r.idleShare = idle + worked > 0 ? static_cast<float>(idle) / static_cast<float>(idle + worked) : 0.0f;
        if (r.idleShare >= kReportIdleShare && idle + worked >= kReportIdleMinutes && r.people > 1) {
            idlers.push_back(i);
        }
        if (r.span > 0 && r.people - 1 >= r.span * 3 / 2 + 1) {
            crowded.push_back(i);
        }
        uneven = uneven || (r.target > 0 && r.target - r.people >= std::max(2, r.target / 4));
    }
    const auto names = [&](const std::vector<size_t>& which) {
        std::string list;
        const size_t shown = which.size() > 4 ? 3 : which.size();
        for (size_t i = 0; i < shown; ++i) {
            const bool last = i + 1 == which.size();
            list += (i == 0 ? "" : last ? " and " : ", ") + departments.departments()[which[i]].name;
        }
        return which.size() > shown ? list + " and " + std::to_string(which.size() - shown) + " more" : list;
    };
    if (idlers.size() >= 3) {
        ColonyIssue issue;
        issue.kind = ColonyIssue::Kind::Idle;
        issue.text = names(idlers) + " had nothing to do for much of the working day";
        issue.advice = "Plan buildings, raise stock targets, open fields or start research.";
        out.issues.push_back(std::move(issue));
    } else {
        for (const size_t i : idlers) {
            const Department& d = departments.departments()[i];
            ColonyIssue issue;
            issue.kind = ColonyIssue::Kind::Idle;
            issue.text = d.name + " had nothing to do " + std::to_string(static_cast<int>(out.departments[i].idleShare * 100.0f + 0.5f)) + "% of the working day";
            if (!d.helps) {
                issue.advice = "Let them haul and clean when their own work is done.";
                issue.fixLabel = "Let them help";
                issue.fix = reportFix(DepartmentAction::Helps, d.id, 1);
            } else if (d.joins && d.share > 1) {
                issue.advice = "Give the department a smaller share of the people.";
                issue.fixLabel = "Smaller share";
                issue.fix = reportFix(DepartmentAction::Share, d.id, d.share - 1);
            } else {
                issue.advice = "Give them a second kind of work.";
            }
            out.issues.push_back(std::move(issue));
        }
    }
    if (!crowded.empty()) {
        ColonyIssue issue;
        issue.kind = ColonyIssue::Kind::Short;
        issue.text = names(crowded) + (crowded.size() == 1 ? " has" : " have") + " more people than one head can look after";
        issue.advice = "Split it, or put somebody with more Social skill in charge.";
        out.issues.push_back(std::move(issue));
    }
    if (uneven) {
        ColonyIssue issue;
        issue.kind = ColonyIssue::Kind::Short;
        issue.text = "Some departments have too few people and others too many";
        issue.advice = "People can be moved to where they are short, the best suited first.";
        issue.fixLabel = "Even out";
        issue.fix = reportFix(DepartmentAction::EvenOut);
        out.issues.push_back(std::move(issue));
    }

    // Stock orders that can't be met.
    for (const StockOrder& order : sim.stock().orders()) {
        const int have = sim.stock().stock(order);
        const int want = sim.stock().wanted(order);
        if (have >= want || order.state == StockState::Met || order.state == StockState::Working || order.state == StockState::Paused) {
            continue;
        }
        ReportOrderText said = reportOrder(defs, order, have, want);
        ColonyIssue issue;
        issue.kind = ColonyIssue::Kind::Short;
        issue.weight = 2;
        issue.text = std::move(said.text);
        issue.advice = std::move(said.advice);
        if (order.state == StockState::NoIngredient && order.about.valid()) {
            const std::vector<DefId> can = sim.stock().orderable();
            const bool ordered = std::any_of(sim.stock().orders().begin(), sim.stock().orders().end(), [&](const StockOrder& o) { return o.item == order.about; });
            if (ordered) {
                issue.advice = "It has a stock target of its own.";
            } else if (std::find(can.begin(), can.end(), order.about) != can.end()) {
                issue.advice = "Set a stock target for it as well, or trade for it.";
                issue.fixLabel = "Add a target";
                issue.fix = reportFix(DepartmentAction::OrderAdd, 0, kReportAddTarget);
                issue.fix.text = defs.get(order.about).defName();
            } else {
                issue.advice = "Trade for it.";
            }
        }
        out.issues.push_back(std::move(issue));
    }

    // The player's own bills that wait for something.
    std::map<std::pair<uint32_t, uint32_t>, std::pair<int, Entity>> waitingBills;  // recipe, missing item: how many, one bench
    for (const auto [bench, list, at] : reg.view<const BillList, const Position>().each()) {
        (void)at;
        for (const Bill& bill : list.bills) {
            const Recipe* recipe = jobs.bills().recipe(bill.recipe);
            const bool ordered = std::any_of(sim.stock().orders().begin(), sim.stock().orders().end(), [&, who = bench](const StockOrder& o) {
                return std::find(o.bills.begin(), o.bills.end(), std::make_pair(who, bill.id)) != o.bills.end();
            });
            if (recipe == nullptr || ordered || recipe->butcher || recipe->cremate || !jobs.bills().shouldDo(bill)) {
                continue;
            }
            const DefId missing = sim.stock().missingFor(*recipe);
            if (missing.valid()) {
                auto& entry = waitingBills[{bill.recipe.value, missing.value}];
                entry.first += 1;
                entry.second = bench;
            }
        }
    }
    for (const auto& [what, where] : waitingBills) {
        ColonyIssue issue;
        issue.kind = ColonyIssue::Kind::Stuck;
        issue.text = "The bill to " + jobs.bills().recipe(DefId{what.first})->label + " waits for " + defs.get(DefId{what.second}).label();
        issue.advice = "Get more of it, or take the bill off.";
        issue.hasPlace = true;
        issue.place = cellOf(reg.get<Position>(where.second));
        out.issues.push_back(std::move(issue));
    }

    // Building sites short of materials the colony doesn't have.
    std::map<uint32_t, std::pair<int, CellPos>> wantedByDef;
    int sites = 0;
    for (const auto [site, plan] : reg.view<const ConstructionSite>().each()) {
        (void)site;
        ++sites;
        for (const MaterialCount& m : plan.materials) {
            if (m.needed > m.have) {
                auto& entry = wantedByDef[m.item.value];
                entry.first += m.needed - m.have;
                entry.second = plan.origin;
            }
        }
    }
    for (const auto& [item, want] : wantedByDef) {
        const int lacking = want.first - jobs.bills().stockOf(DefId{item});
        if (lacking <= 0) {
            continue;
        }
        ColonyIssue issue;
        issue.kind = ColonyIssue::Kind::Stuck;
        issue.weight = 2;
        issue.text = "Building waits for " + std::to_string(lacking) + " more " + defs.get(DefId{item}).label();
        issue.advice = "Add a stock target for it below.";
        issue.hasPlace = true;
        issue.place = want.second;
        out.issues.push_back(std::move(issue));
    }

    // Food, beds and room to store things.
    double nutrition = 0.0;
    std::map<uint32_t, std::pair<int, CellPos>> loose;  // items no stockpile takes: how many stacks, where one is
    std::vector<uint8_t> edible(defs.size(), 2);
    for (const auto [item, thing, stack, at] : reg.view<const Thing, const StackCount, const Position>().each()) {
        const Def& def = defs.get(thing.def);
        uint8_t& eats = edible[thing.def.value];
        if (eats == 2) {
            const std::string type = def.text("ingestible.foodType");
            eats = jobs.bills().nutritionOf(thing.def) > 0.0 && type != "Plant" && type != "Kibble" ? uint8_t{1} : uint8_t{0};
        }
        if (reg.all_of<Forbidden>(item)) {
            continue;
        }
        if (eats == 1) {
            nutrition += jobs.bills().nutritionOf(thing.def) * stack.count;
        }
        if (thing.category != ThingCategory::Item || (thingNeedsHaulMark(def) && !reg.all_of<HaulMarked>(item)) ||
            sim.zones().stockpileAt(cellOf(at)) != nullptr) {
            continue;
        }
        const auto& piles = sim.zones().stockpiles();
        if (std::none_of(piles.begin(), piles.end(), [&, what = thing.def](const StockpileZone& z) { return z.allows(what); })) {
            auto& entry = loose[thing.def.value];
            entry.first += 1;
            entry.second = cellOf(at);
        }
    }
    const double perDay = static_cast<double>(jobs.needRules().defaultFoodPerDay) * std::max(1, out.people);
    out.foodDays = perDay > 0.0 ? static_cast<float>(nutrition / perDay) : 0.0f;
    if (jobs.needRules().present && out.people > 0 && out.foodDays < kReportFoodDays) {
        char days[16];
        std::snprintf(days, sizeof(days), "%.1f", static_cast<double>(out.foodDays));
        ColonyIssue issue;
        issue.kind = ColonyIssue::Kind::Short;
        issue.weight = 3;
        issue.text = std::string("Food for ") + days + " days";
        issue.advice = "Set a stock target for meals, plant more fields or hunt.";
        out.issues.push_back(std::move(issue));
    }
    int freeSlots = 0;
    for (const auto [bed, thing, owners, at] : reg.view<const Thing, const Bed, const Position>().each()) {
        (void)at;
        const Def& def = defs.get(thing.def);
        if (!reg.any_of<PrisonBed, ConstructionSite>(bed) && !def.flag("building.medical")) {
            freeSlots += std::max(0, static_cast<int>(def.integer("building.sleepingSlots", 1)) - static_cast<int>(owners.owners.size()));
        }
    }
    if (bedless > freeSlots) {
        ColonyIssue issue;
        issue.kind = ColonyIssue::Kind::Short;
        issue.weight = 3;
        issue.text = reportCount(bedless - freeSlots, "person has", "people have") + " no bed";
        issue.advice = "Build more beds.";
        out.issues.push_back(std::move(issue));
    }
    int stacks = 0;
    std::string kinds;
    int named = 0;
    CellPos looseAt;
    for (const auto& [item, where] : loose) {
        stacks += where.first;
        looseAt = where.second;
        if (named < 3) {
            kinds += (named > 0 ? ", " : "") + defs.get(DefId{item}).label();
        }
        ++named;
    }
    if (stacks >= kReportLooseItems) {
        ColonyIssue issue;
        issue.kind = ColonyIssue::Kind::Stuck;
        issue.text = reportCount(stacks, "stack lies", "stacks lie") + " about that no stockpile takes (" + kinds + (named > 3 ? " and more)" : ")");
        issue.advice = "Make a stockpile that takes them.";
        issue.hasPlace = true;
        issue.place = looseAt;
        out.issues.push_back(std::move(issue));
    }

    std::stable_sort(out.issues.begin(), out.issues.end(), [](const ColonyIssue& a, const ColonyIssue& b) { return a.weight > b.weight; });
    return out;
}

}  // namespace colony
