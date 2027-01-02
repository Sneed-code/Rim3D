// Hands-on work (task U10, docs/design/handson.md): the player's colonist does the sim's own jobs
// (mine, chop, pick, build, deliver, pick up) in place, while the player holds the interact key.
#include "ColonySim/Jobs.h"
#include "ColonySim/SpecialWork.h"

#include "ColonySim/Commands.h"
#include "ColonySim/Burials.h"
#include "ColonySim/Construction.h"
#include "ColonySim/Defs.h"
#include "ColonySim/Designations.h"
#include "ColonySim/Errands.h"
#include "ColonySim/Health.h"
#include "ColonySim/Husbandry.h"
#include "ColonySim/Map.h"
#include "ColonySim/Mineables.h"
#include "ColonySim/Needs.h"
#include "ColonySim/Plants.h"
#include "ColonySim/Things.h"

#include <algorithm>
#include <cmath>

namespace colony {

namespace {

// Names are prefixed because Unreal's unity builds merge .cpp files together.

// Metres from a dead animal's middle the player's colonist can butcher it from (a big animal is long).
constexpr float kHandsOnButcherReach = 2.6f;

DesignationKind handsOnMark(HandsOnKind kind) {
    switch (kind) {
        case HandsOnKind::Mine: return DesignationKind::Mine;
        case HandsOnKind::Chop:
        case HandsOnKind::Cut: return DesignationKind::CutPlant;
        case HandsOnKind::Harvest: return DesignationKind::HarvestPlant;
        default: return DesignationKind::None;
    }
}

}  // namespace

bool JobSystem::handsReach(float x, float y, int level, const CellRect& rect) {
    if (rect.level != level) {
        return false;
    }
    // In cells, from the one the colonist stands in to the nearest of the rect's, diagonals counting as one.
    const int cx = static_cast<int>(std::floor(x));
    const int cy = static_cast<int>(std::floor(y));
    const int dx = std::max({rect.minX - cx, 0, cx - (rect.minX + rect.sizeX - 1)});
    const int dy = std::max({rect.minY - cy, 0, cy - (rect.minY + rect.sizeY - 1)});
    return dx <= kHandsOnReachCells && dy <= kHandsOnReachCells;
}

HandsOnTarget JobSystem::nextHandsOn(Entity pawn, HandsOnKind kind, float viewX, float viewY) const {
    HandsOnTarget best;
    const entt::registry& reg = things_.registry();
    if (!reg.valid(pawn) || !reg.all_of<Position>(pawn)) {
        return best;
    }
    const bool cellWork = kind == HandsOnKind::Mine || kind == HandsOnKind::Chop || kind == HandsOnKind::Cut || kind == HandsOnKind::Harvest;
    if (!cellWork && kind != HandsOnKind::Build) {
        return best;
    }
    const Position& at = reg.get<Position>(pawn);
    const float viewLength = std::sqrt(viewX * viewX + viewY * viewY);
    const float vx = viewLength > 1.0e-4f ? viewX / viewLength : 0.0f;
    const float vy = viewLength > 1.0e-4f ? viewY / viewLength : 0.0f;
    // Off the way the player looks costs most; each metre away a little (so of two in the same way the nearer wins).
    const auto cost = [&](float tx, float ty) {
        const float dx = tx - at.x;
        const float dy = ty - at.y;
        const float distance = std::sqrt(dx * dx + dy * dy);
        const float along = distance < 0.05f ? 1.0f : (dx * vx + dy * vy) / distance;
        return (1.0f - along) + 0.15f * distance;
    };
    float bestCost = 0.0f;
    const CellPos here = cellOf(at);
    // Every cell in reach, in a fixed order (rows, then columns), so ties always go the same way.
    for (int y = here.y - kHandsOnReachCells; y <= here.y + kHandsOnReachCells; ++y) {
        for (int x = here.x - kHandsOnReachCells; x <= here.x + kHandsOnReachCells; ++x) {
            const CellPos cell{x, y, here.level};
            if (!map_.inBounds(cell)) {
                continue;
            }
            Entity thing = kNoEntity;
            if (!cellWork) {
                thing = construction_.siteAt(cell);
                if (thing == kNoEntity) {
                    continue;
                }
            }
            const HandsOnPlan plan = planHandsOn(pawn, thing, cell);
            if (!plan.ok() || plan.kind != kind) {
                continue;
            }
            const float c = cost(static_cast<float>(x) + 0.5f, static_cast<float>(y) + 0.5f);
            if (!best.found || c < bestCost) {
                best.found = true;
                best.thing = thing;
                best.cell = cell;
                bestCost = c;
            }
        }
    }
    return best;
}

bool JobSystem::handsOnInReach(Entity pawn, const Job& job) const {
    const entt::registry& reg = things_.registry();
    const Position& at = reg.get<Position>(pawn);
    CellRect rect{job.cell.x, job.cell.y, 1, 1, job.cell.level};
    if (job.type == JobType::BuildFrame || job.type == JobType::DeliverResources) {
        const Entity site = job.type == JobType::BuildFrame ? job.thing : job.site;
        const ConstructionSite* s = reg.valid(site) ? reg.try_get<ConstructionSite>(site) : nullptr;
        if (s == nullptr) {
            return true;  // gone: the fail check says so
        }
        rect = s->rect();
    } else if (job.type == JobType::GraveWork && things_.spawned(job.thing)) {
        rect = reg.get<Footprint>(job.thing).rect();
    }
    return handsReach(at.x, at.y, at.level, rect);
}

HandsOnPlan JobSystem::planHandsOn(Entity pawn, Entity thing, CellPos cell) const {
    HandsOnPlan plan;
    const entt::registry& reg = things_.registry();
    if (!reg.valid(pawn) || !reg.all_of<PlayerControl, Worker, Position>(pawn)) {
        plan.error = "you aren't controlling a colonist";
        return plan;
    }
    if (health_.incapacitated(pawn)) {
        plan.error = "you are down";
        return plan;
    }
    if (sleepingByHand(pawn)) {
        plan.error = "you are asleep";
        return plan;
    }
    if (!canUseHands(pawn)) {
        plan.error = "your hands can't do that";
        return plan;
    }
    const Position& at = reg.get<Position>(pawn);
    const Carrying* carrying = reg.try_get<Carrying>(pawn);
    const bool carries = carrying != nullptr && reg.valid(carrying->thing);
    const auto labelOf = [this](DefId def) { return defs_.get(def).label(); };

    if (thing != kNoEntity) {
        if (!things_.spawned(thing)) {
            plan.error = "that is gone";
            return plan;
        }
        if (const ConstructionSite* site = reg.try_get<ConstructionSite>(thing)) {
            const std::string name = labelOf(reg.get<Thing>(thing).def);
            plan.label = name;
            plan.inReach = handsReach(at.x, at.y, at.level, site->rect());
            if (carries) {
                const DefId held = reg.get<Thing>(carrying->thing).def;
                const bool needed = std::any_of(site->materials.begin(), site->materials.end(),
                                                [held](const MaterialCount& m) { return m.item == held && m.have < m.needed; });
                if (!needed) {
                    plan.error = "the " + name + " doesn't need that";
                    return plan;
                }
                plan.kind = HandsOnKind::Deliver;
                plan.label = "put " + labelOf(held) + " into the " + name;
                if (deliveryReservedByOther(thing, pawn)) {
                    plan.error = "another colonist is bringing materials there";
                }
                return plan;
            }
            if (construction_.canWork(*site, reg.get<Thing>(thing).def)) {
                plan.kind = HandsOnKind::Build;
                plan.label = "build the " + name;
                if (const int needed = construction_.skillNeeded(reg.get<Thing>(thing).def); construction_.skillLevelOf(pawn) < needed) {
                    plan.error = "building the " + name + " needs Construction " + std::to_string(needed);
                } else if (reservedByOther(JobTarget{thing, CellPos{}}, pawn)) {
                    plan.error = "another colonist is building it";
                }
                return plan;
            }
            plan.error = "the " + name + " needs materials: pick some up and bring them";
            return plan;
        }
        if (std::string label, why; usable_ && usable_(pawn, thing, label, why)) {
            plan.kind = HandsOnKind::Use;
            plan.label = label;
            if (const Footprint* foot = reg.try_get<Footprint>(thing)) {
                plan.inReach = handsReach(at.x, at.y, at.level, foot->rect());
            } else {  // somebody's body on the ground, or somebody of the story behind a counter or a desk
                const Position& lies = reg.get<Position>(thing);
                const float dx = lies.x - at.x;
                const float dy = lies.y - at.y;
                const float reach = reg.all_of<StoryPerson>(thing) ? kStoryTalkM : kHandsOnButcherReach;
                plan.inReach = lies.level == at.level && dx * dx + dy * dy <= reach * reach;
            }
            plan.error = !why.empty() ? why : carries ? std::string("your hands are full") : std::string();
            return plan;
        }
        if (reg.all_of<Bed, Footprint>(thing)) {
            plan.kind = HandsOnKind::Sleep;
            plan.label = "sleep till morning";
            plan.inReach = handsReach(at.x, at.y, at.level, reg.get<Footprint>(thing).rect());
            const int hour = time_.hourOfDay();
            const bool night = rules_.nightFromHour <= rules_.nightToHour ? (hour >= rules_.nightFromHour && hour < rules_.nightToHour)
                                                                          : (hour >= rules_.nightFromHour || hour < rules_.nightToHour);
            CellPos slot;
            if (!night) {
                plan.error = "you can sleep from " + std::to_string(rules_.nightFromHour) + ":00 to " + std::to_string(rules_.nightToHour) + ":00";
            } else if (!bedSlotCell(thing, pawn, slot) &&
                       static_cast<int>(reg.get<Bed>(thing).owners.size()) >=
                           std::max(1, static_cast<int>(defs_.get(reg.get<Thing>(thing).def).integer("building.sleepingSlots", 1)))) {
                plan.error = "that bed is someone else's";
            }
            return plan;
        }
        if (const GraveTask digging = burials_ != nullptr ? burials_->task(thing) : GraveTask::None; digging != GraveTask::None) {
            plan.kind = HandsOnKind::Grave;
            plan.label = digging == GraveTask::Fill ? "fill in the grave" : digging == GraveTask::DigUp ? "dig up the grave" : "light the pyre";
            plan.inReach = handsReach(at.x, at.y, at.level, reg.get<Footprint>(thing).rect());
            if (carries) {
                plan.error = "your hands are full";
            } else if (reservedByOther(JobTarget{thing, CellPos{}}, pawn)) {
                plan.error = "another colonist is at it";
            }
            return plan;
        }
        if (husbandry_ != nullptr && husbandry_->rules().fieldButcher && reg.all_of<Animal>(thing) && husbandry_->isCorpse(thing)) {
            // A dead animal: cut it up where it lies, meat and leather into the bag (sneed 2026-12-10, hunting.md).
            const Position& lies = reg.get<Position>(thing);
            const float dx = lies.x - at.x;
            const float dy = lies.y - at.y;
            plan.kind = HandsOnKind::Butcher;
            plan.label = "butcher " + labelOf(reg.get<Thing>(thing).def);
            plan.inReach = lies.level == at.level && dx * dx + dy * dy <= kHandsOnButcherReach * kHandsOnButcherReach;
            if (carries) {
                plan.error = "your hands are full";
            } else if (reservedByOther(JobTarget{thing, CellPos{}}, pawn)) {
                plan.error = "another colonist is butchering it";
            }
            return plan;
        }
        if (reg.all_of<StackCount>(thing)) {
            const CellPos where = cellOf(reg.get<Position>(thing));
            plan.kind = HandsOnKind::PickUp;
            plan.label = "pick up " + labelOf(reg.get<Thing>(thing).def);
            plan.inReach = handsReach(at.x, at.y, at.level, CellRect{where.x, where.y, 1, 1, where.level});
            if (carries) {
                plan.error = "your hands are full";
            } else if (reservedByOther(JobTarget{thing, CellPos{}}, pawn)) {
                plan.error = "another colonist is about to take it";
            }
            return plan;
        }
        plan.error = "nothing to do with that";
        return plan;
    }

    if (!map_.inBounds(cell)) {
        plan.error = "nothing there";
        return plan;
    }
    plan.inReach = handsReach(at.x, at.y, at.level, CellRect{cell.x, cell.y, 1, 1, cell.level});
    if (mineables_.has(cell)) {
        plan.kind = HandsOnKind::Mine;
        plan.label = (mineables_.isStanding(mineables_.defAt(cell)) ? "break up " : "mine ") + labelOf(mineables_.defAt(cell));
    } else if (plants_.has(cell)) {
        const DefId plant = plants_.defAt(cell);
        const bool tree = defs_.get(plant).flag("plant.isTree");
        plan.kind = !tree && harvestableNow(cell) ? HandsOnKind::Harvest : (tree ? HandsOnKind::Chop : HandsOnKind::Cut);
        plan.label = std::string(plan.kind == HandsOnKind::Harvest ? "pick " : (tree ? "chop " : "cut ")) + labelOf(plant);
    } else {
        plan.error = "nothing to work on there";
        return plan;
    }
    if (carries) {
        plan.error = "your hands are full";
    } else if (reservedByOther(JobTarget{kNoEntity, cell}, pawn)) {
        plan.error = "another colonist is working on it";
    }
    return plan;
}

bool JobSystem::handsOnPickUp(Entity pawn, Entity item, std::string& error) {
    entt::registry& reg = things_.registry();
    const DefId def = reg.get<Thing>(item).def;
    const int stack = reg.get<StackCount>(item).count;
    const int count = std::min(stack, carryLimit(pawn, def));
    if (count <= 0) {
        error = "you can't carry that";
        return false;
    }
    Entity carried = item;
    if (count < stack) {
        carried = things_.splitOff(item, count);
        if (carried == kNoEntity) {
            error = "you couldn't take part of the stack";
            return false;
        }
    } else {
        things_.despawn(item);
    }
    reg.emplace_or_replace<Carrying>(pawn, Carrying{carried});
    pawnDid(pawn, PawnAction::PickUp, carried);
    return true;
}

bool JobSystem::handsOn(Entity pawn, Entity thing, CellPos cell, std::string& error) {
    const HandsOnPlan plan = planHandsOn(pawn, thing, cell);
    if (plan.kind == HandsOnKind::None || !plan.error.empty()) {
        error = plan.error.empty() ? "nothing to do there" : plan.error;
        return false;
    }
    if (!plan.inReach) {
        error = "too far to " + plan.label;
        return false;
    }
    entt::registry& reg = things_.registry();
    const Job& running = reg.get<Worker>(pawn).job;
    if (plan.kind == HandsOnKind::Sleep) {
        error = "sleeping is SleepCommand";
        return false;
    }
    if (plan.kind == HandsOnKind::Use) {
        interrupt(pawn, "the player used something");
        return useThing_ && useThing_(pawn, thing, error);
    }
    if (plan.kind == HandsOnKind::PickUp) {
        interrupt(pawn, "the player picked something up");
        return handsOnPickUp(pawn, thing, error);
    }
    if (plan.kind == HandsOnKind::Butcher) {
        const Job& now = reg.get<Worker>(pawn).job;
        if (now.type == JobType::ButcherField && now.thing == thing) {
            return true;  // already at it
        }
        if (now.type != JobType::None) {
            endJob(pawn, JobEnd::Interrupted, "the player changed what it is doing");
        }
        Job cut;
        cut.handsOn = 1;
        cut.type = JobType::ButcherField;
        cut.step = 1;  // the player walked up: no walk
        cut.thing = thing;
        cut.cell = cellOf(reg.get<Position>(thing));
        startJob(pawn, std::move(cut));
        return true;
    }

    Job job;
    job.handsOn = 1;
    const CellPos here = cellOf(reg.get<Position>(pawn));
    switch (plan.kind) {
        case HandsOnKind::Mine: job.type = JobType::Mine; break;
        case HandsOnKind::Chop:
        case HandsOnKind::Cut: job.type = JobType::CutPlant; break;
        case HandsOnKind::Harvest: job.type = JobType::HarvestPlant; break;
        case HandsOnKind::Build:
            job.type = JobType::BuildFrame;
            job.thing = thing;
            job.cell = here;
            break;
        case HandsOnKind::Grave:
            job.type = JobType::GraveWork;
            job.thing = thing;
            job.cell = here;
            break;
        case HandsOnKind::Deliver:
            job.type = JobType::DeliverResources;
            job.thing = reg.get<Carrying>(pawn).thing;
            job.count = reg.get<StackCount>(job.thing).count;
            job.site = thing;
            job.cell = here;
            job.step = static_cast<uint8_t>(jobStepCount(JobType::DeliverResources) - 1);  // the material is in hand
            break;
        default: break;
    }
    if (jobIsGather(job.type)) {
        job.cell = cell;
    }
    // Already doing this: nothing to restart (the player pressed again, or the command repeated).
    if (running.type == job.type && running.handsOn != 0 &&
        (jobIsGather(job.type) ? running.cell == job.cell : (job.type == JobType::BuildFrame || job.type == JobType::GraveWork ? running.thing == job.thing : running.site == job.site))) {
        return true;
    }
    if (running.type != JobType::None) {
        endJob(pawn, JobEnd::Interrupted, "the player changed what it is doing");
    }
    if (jobIsGather(job.type)) {
        const DesignationKind mark = handsOnMark(plan.kind);
        if (designations_.at(cell) != mark) {
            // No mark yet (or another kind): the player marks it just for this, and it goes again if the work is dropped.
            designations_.set(cell, mark);
            job.handsOn = 2;
            Event changed;
            changed.type = EventType::DesignationsChanged;
            events_.push_back(std::move(changed));
        }
    }
    startJob(pawn, std::move(job));
    return true;
}

bool JobSystem::handsOnPutDown(Entity pawn, CellPos cell, std::string& error) {
    entt::registry& reg = things_.registry();
    const Carrying* carrying = reg.try_get<Carrying>(pawn);
    if (carrying == nullptr || !reg.valid(carrying->thing)) {
        error = "you carry nothing";
        return false;
    }
    const Position& at = reg.get<Position>(pawn);
    if (map_.inBounds(cell) && handsReach(at.x, at.y, at.level, CellRect{cell.x, cell.y, 1, 1, cell.level}) && placeCarriedAt(pawn, cell)) {
        return true;
    }
    dropCarried(pawn);
    return true;
}

void JobSystem::handsOnStop(Entity pawn) {
    const entt::registry& reg = things_.registry();
    if (reg.valid(pawn) && reg.all_of<Worker>(pawn) && reg.get<Worker>(pawn).job.handsOn != 0) {
        endJob(pawn, JobEnd::Interrupted, "the player let go");
    }
}

bool JobSystem::handsOnSleep(Entity pawn, Entity bed, std::string& error) {
    entt::registry& reg = things_.registry();
    if (!reg.valid(pawn) || !reg.all_of<PlayerControl, Worker, Position>(pawn)) {
        error = "you aren't controlling a colonist";
        return false;
    }
    if (health_.incapacitated(pawn)) {
        error = "you are down";
        return false;
    }
    if (sleepingByHand(pawn)) {
        error = "you are asleep already";
        return false;
    }
    Position& at = reg.get<Position>(pawn);
    Job job;
    job.type = JobType::LayDown;
    job.handsOn = 1;
    job.cell = cellOf(at);
    if (bed != kNoEntity) {
        if (!things_.spawned(bed) || !reg.all_of<Bed, Footprint>(bed)) {
            error = "that isn't a bed";
            return false;
        }
        if (!handsReach(at.x, at.y, at.level, reg.get<Footprint>(bed).rect())) {
            error = "get closer to the bed";
            return false;
        }
        CellPos slot;
        if (!bedSlotCell(bed, pawn, slot)) {
            if (reg.all_of<Needs>(pawn)) {
                if (!assignBed(bed, pawn, error)) {
                    return false;
                }
            } else {
                error = "you can't sleep in that bed";
                return false;
            }
            if (!bedSlotCell(bed, pawn, slot)) {
                error = "that bed is full";
                return false;
            }
        }
        if (reservedByOther(JobTarget{kNoEntity, slot}, pawn) || bedOccupied(slot, pawn)) {
            error = "someone is in that bed";
            return false;
        }
        job.thing = bed;
        job.cell = slot;
    }
    if (fireNear(job.cell, kFireBedRadius, pawn)) {
        error = "not beside a fire";
        return false;
    }
    interrupt(pawn, "the player went to sleep");
    dropCarried(pawn);
    // Into the bed (the walk is skipped, as for all hands-on work).
    if (job.thing != kNoEntity) {
        at.x = static_cast<float>(job.cell.x) + 0.5f;
        at.y = static_cast<float>(job.cell.y) + 0.5f;
        at.level = job.cell.level;
    }
    if (Mover* mover = reg.try_get<Mover>(pawn)) {
        mover->vx = 0.0f;
        mover->vy = 0.0f;
    }
    startJob(pawn, std::move(job));
    return true;
}

bool JobSystem::sleepingByHand(Entity pawn) const {
    const entt::registry& reg = things_.registry();
    const Worker* worker = reg.valid(pawn) ? reg.try_get<Worker>(pawn) : nullptr;
    return worker != nullptr && worker->job.type == JobType::LayDown && worker->job.handsOn != 0;
}

float JobSystem::jobProgress(Entity pawn) const {
    const entt::registry& reg = things_.registry();
    const Worker* worker = reg.valid(pawn) ? reg.try_get<Worker>(pawn) : nullptr;
    if (worker == nullptr) {
        return 0.0f;
    }
    const Job& job = worker->job;
    double fraction = 0.0;
    switch (job.type) {
        case JobType::Mine:
            fraction = static_cast<double>(job.progress) / gather_.hitSeconds;
            break;
        case JobType::CutPlant:
        case JobType::HarvestPlant:
            if (plants_.has(job.cell)) {
                fraction = static_cast<double>(job.progress) / std::max(1.0, defs_.get(plants_.defAt(job.cell)).number("plant.harvestWork", 1.0));
            }
            break;
        case JobType::BuildFrame: {
            const ConstructionSite* site = reg.valid(job.thing) ? reg.try_get<ConstructionSite>(job.thing) : nullptr;
            if (site != nullptr && site->workTotal > 0.0f) {
                fraction = static_cast<double>(site->workDone) / static_cast<double>(site->workTotal);
            }
            break;
        }
        case JobType::Deconstruct:
            if (reg.valid(job.thing) && reg.all_of<Thing>(job.thing)) {
                fraction = static_cast<double>(job.progress) / std::max(1.0, static_cast<double>(construction_.deconstructWork(job.thing)));
            }
            break;
        case JobType::ButcherField:
            if (husbandry_ != nullptr) {
                fraction = static_cast<double>(job.progress) / std::max(0.1, husbandry_->rules().fieldButcherSeconds);
            }
            break;
        case JobType::Special:
            if (special_ != nullptr) {
                const float needed = special_->needed(static_cast<SpecialKind>(job.bill), job.thing);
                fraction = needed > 0.0f ? static_cast<double>(job.progress / needed) : 0.0;
            }
            break;
        default: break;
    }
    return static_cast<float>(std::clamp(fraction, 0.0, 1.0));
}

}  // namespace colony
