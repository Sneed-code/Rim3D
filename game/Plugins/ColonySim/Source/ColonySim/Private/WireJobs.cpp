// Stringing, mending and taking down hanging wires (docs/design/power-wires.md). StringWire fetches the copper, climbs the
// first end and fastens it, walks to the other end paying the wire out, climbs that and pulls it tight. WireWork is the same
// without the copper: a torn wire is mended, a half-strung one finished, an unwanted one taken down.
#include "ColonySim/Clock.h"
#include "ColonySim/Construction.h"
#include "ColonySim/Health.h"
#include "ColonySim/Jobs.h"
#include "ColonySim/Things.h"
#include "ColonySim/Wires.h"

#include <algorithm>
#include <cmath>
#include <memory>
#include <string>

namespace colony {

namespace {

bool wireStand(JobSystem& jobs, const WireEnd& end, CellPos from, CellPos& stand) {
    if (!end.built) {
        return false;
    }
    if (end.ownRungs) {
        // The side with the step bolts, when it can be stood on; else any side, and round to it at the foot.
        bool found = false;
        float best = 0.0f;
        const CellRect& r = end.rect;
        const int dx = static_cast<int>(std::lround(end.rungX));
        const int dy = static_cast<int>(std::lround(end.rungY));
        const int n = dx != 0 ? r.sizeY : r.sizeX;
        for (int i = 0; i < n; ++i) {
            const CellPos c{dx > 0 ? r.minX + r.sizeX : dx < 0 ? r.minX - 1 : r.minX + i, dy > 0 ? r.minY + r.sizeY : dy < 0 ? r.minY - 1 : r.minY + i, r.level};
            if (!jobs.map().inBounds(c) || !jobs.map().walkable(c)) {
                continue;
            }
            const float d = static_cast<float>((c.x - from.x) * (c.x - from.x) + (c.y - from.y) * (c.y - from.y));
            if (!found || d < best) {
                found = true;
                best = d;
                stand = c;
            }
        }
        if (found && jobs.canReach(from, stand)) {
            return true;
        }
    }
    return jobs.construction().workCell(end.rect, from, stand);
}

class WireGiver final : public WorkGiver {
public:
    const char* task() const override { return "StringWires"; }

    void scan(JobSystem& jobs, Entity pawn, std::vector<WorkCandidate>& out) override {
        const Wires* wires = jobs.wires();
        if (wires == nullptr || wires->all().empty() || !jobs.canUseHands(pawn)) {
            return;
        }
        const entt::registry& reg = jobs.things().registry();
        const Position& at = reg.get<Position>(pawn);
        for (const Wire& w : wires->all()) {
            if (!wires->wantsWork(w)) {
                continue;
            }
            WireEnd e = wires->end(w, 0);
            if (!e.built) {
                e = wires->end(w, 1);  // its first end is gone: coiled up from the other
            }
            if (!e.built || jobs.deliveryReservedByOther(e.building, pawn)) {
                continue;
            }
            CellPos stand;
            if (!wireStand(jobs, e, cellOf(at), stand)) {
                continue;
            }
            const float dx = e.at.x - at.x;
            const float dy = e.at.y - at.y;
            // The wire goes with the candidate as its cell: two wires on one pole are two jobs.
            out.push_back(WorkCandidate{JobTarget{e.building, CellPos{static_cast<int>(w.id), 0, 0}}, dx * dx + dy * dy, 0, 0, true, stand});
        }
    }

    bool makeJob(JobSystem& jobs, Entity pawn, const WorkCandidate& candidate, Job& out) override {
        const Wires* wires = jobs.wires();
        const Wire* w = wires->find(static_cast<uint32_t>(candidate.target.cell.x));
        if (w == nullptr || !wires->wantsWork(*w) || jobs.deliveryReservedByOther(candidate.target.thing, pawn)) {
            return false;
        }
        const entt::registry& reg = jobs.things().registry();
        const Position& at = reg.get<Position>(pawn);
        const CellPos from = cellOf(at);
        const WireEnd a = wires->end(*w, 0);
        const WireEnd b = wires->end(*w, 1);
        CellPos standA;
        CellPos standB;
        const bool canA = wireStand(jobs, a, from, standA) && jobs.canReach(from, standA);
        const bool canB = wireStand(jobs, b, from, standB) && jobs.canReach(from, standB);
        const bool down = wires->takingDown(*w);
        if (down ? !((canA || !a.built) && (canB || !b.built)) : !(canA && canB)) {
            return false;
        }
        out = Job{};
        out.site = candidate.target.thing;
        out.bill = w->id;
        out.cell = a.built ? standA : standB;
        const int need = down ? 0 : wires->copperMissing(*w);
        if (need <= 0) {
            out.type = JobType::WireWork;
            return true;
        }
        // The nearest copper. Whoever carries what there is brings it; the wire goes up once it has it all.
        Entity best = kNoEntity;
        float bestDist = 0.0f;
        reg.view<const Thing, const Position, const StackCount>().each(
            [&](Entity stack, const Thing& thing, const Position& pos, const StackCount&) {
                if (thing.def != wires->material() || pos.level != at.level) {
                    return;
                }
                const float dist = (pos.x - at.x) * (pos.x - at.x) + (pos.y - at.y) * (pos.y - at.y);
                if (best != kNoEntity && (dist > bestDist || (dist == bestDist && stack > best))) {
                    return;
                }
                const JobTarget target{stack, CellPos{}};
                if (jobs.reservedByOther(target, pawn) || jobs.avoiding(pawn, target) || reg.all_of<Forbidden>(stack) ||
                    !jobs.canReach(from, cellOf(pos))) {
                    return;
                }
                best = stack;
                bestDist = dist;
            });
        if (best == kNoEntity) {
            return false;
        }
        out.type = JobType::StringWire;
        out.thing = best;
        out.count = std::min({need, jobs.carryLimit(pawn, wires->material()), reg.get<StackCount>(best).count});
        return out.count > 0;
    }
};

}  // namespace

void addWireWorkGivers(std::vector<std::unique_ptr<WorkGiver>>& givers) {
    givers.push_back(std::make_unique<WireGiver>());
}

int JobSystem::wireEndOf(const Job& job) {
    const int at = job.type == JobType::StringWire ? kWireFirstEndStep : 1;
    return job.step == at ? 0 : job.step == at + 2 ? 1 : -1;
}

bool JobSystem::failCheckWire(Entity pawn, Job& job, std::string& why) {
    const entt::registry& reg = things_.registry();
    const Wire* w = wires_ != nullptr ? wires_->find(job.bill) : nullptr;
    if (w == nullptr) {
        why = "the wire is gone";
        return false;
    }
    if (!canUseHands(pawn)) {
        why = "it can't use its hands";
        return false;
    }
    // Pulled tight, the builder still has to come down.
    if (!(w->state == WireState::Strung && wireEndOf(job) == 1 && job.walk != 0) && !wires_->wantsWork(*w)) {
        why = "the wire needs nothing now";
        return false;
    }
    if (job.type == JobType::StringWire && job.step <= kWireFirstEndStep) {
        if (job.step <= kRefuelPickUpStep) {
            if (!things_.spawned(job.thing)) {
                why = "the copper is gone";
                return false;
            }
        } else if (job.thing != kNoEntity) {
            const Carrying* carrying = reg.try_get<Carrying>(pawn);
            if (carrying == nullptr || carrying->thing != job.thing || !reg.valid(job.thing)) {
                why = "it lost what it carried";
                return false;
            }
        }
    }
    return true;
}

// At one end: up, fasten it (or loosen it), and down again. The hands work at the builder's pace, the climb is a climb.
JobSystem::StepResult JobSystem::wireWork(Entity pawn, Job& job, std::string& why) {
    entt::registry& reg = things_.registry();
    const Wire* w = wires_->find(job.bill);
    const int which = wireEndOf(job);
    if (w == nullptr || which < 0) {
        why = "the wire is gone";
        return StepResult::Failed;
    }
    const bool down = wires_->takingDown(*w);
    if (!wires_->end(*w, which).built || (which == 0 && !down && w->state == WireState::Hoisted)) {
        job.progress = 0.0f;
        return StepResult::Next;  // gone (coiled up from the other), or done before: its coil waits at the foot
    }
    if (cellOf(reg.get<Position>(pawn)) != job.cell) {
        why = "the pawn left its place at the wire's end";
        return StepResult::Failed;
    }
    if (job.walk == 0) {
        job.walk = 2;
        job.progress = 0.0f;
        if (job.type == JobType::StringWire && which == 0 && job.thing != kNoEntity) {
            // The copper goes into the wire at the foot of the pole.
            const Entity carried = job.thing;
            const int count = reg.get<StackCount>(carried).count;
            const int took = wires_->addCopper(job.bill, count);
            if (took == count) {
                reg.remove<Carrying>(pawn);
                things_.destroy(carried);
            } else {
                reg.get<StackCount>(carried).count -= took;
                dropCarried(pawn);
            }
            job.thing = kNoEntity;
            if (wires_->copperMissing(*w) > 0) {
                job.step = static_cast<uint8_t>(jobStepCount(job.type) - 1);  // more to fetch first
                return StepResult::Next;
            }
        }
        pawnDid(pawn, down ? PawnAction::Deconstruct : PawnAction::Build, wires_->end(*w, which).building);
    }
    const WireClimb before = wires_->climb(*w, which, job.progress);
    job.progress += before.working ? std::max(0.1f, constructionSpeed(pawn)) : 1.0f;
    if (before.working) {
        learnSkill(pawn, "Construction", gather_.constructionXpPerSecond * gather_.constructionSpeed);
        if (!wires_->climb(*w, which, job.progress).working) {
            // Done up there. Taken down at its last end the wire is gone, and the builder with it finished up there: it comes down
            // as anyone does who leaves a pole in a hurry.
            if (!(down && which == 1)) {
                wires_->fastened(job.bill, which);
            }
        }
    }
    if (!wires_->climb(*w, which, job.progress).done) {
        return StepResult::Running;
    }
    if (down && which == 1) {
        wires_->fastened(job.bill, which);
    }
    job.progress = 0.0f;
    return StepResult::Next;
}

// To the wire's other end, its free end in hand.
JobSystem::StepResult JobSystem::wireGoTo(Entity pawn, Job& job, std::string& why) {
    const Wire* w = wires_->find(job.bill);
    if (w == nullptr) {
        why = "the wire is gone";
        return StepResult::Failed;
    }
    if (job.walk == 0) {
        const WireEnd e = wires_->end(*w, 1);
        if (!e.built) {
            return StepResult::Next;
        }
        if (!construction_.workCell(e.rect, cellOf(things_.registry().get<Position>(pawn)), job.cell)) {
            why = "there is no way to the wire's other end";
            return StepResult::Failed;
        }
    }
    return walkTo(pawn, job, job.cell, why);
}

WirePose JobSystem::wirePose(Entity pawn) const {
    WirePose pose;
    const entt::registry& reg = things_.registry();
    const Worker* worker = reg.valid(pawn) ? reg.try_get<Worker>(pawn) : nullptr;
    if (worker == nullptr || wires_ == nullptr || (worker->job.type != JobType::StringWire && worker->job.type != JobType::WireWork)) {
        return pose;
    }
    const Job& job = worker->job;
    const Wire* w = wires_->find(job.bill);
    if (w == nullptr) {
        return pose;
    }
    pose.wire = job.bill;
    const int which = wireEndOf(job);
    pose.carrying = which != 0 && w->state == WireState::Hoisted;
    if (which < 0 || job.walk == 0) {
        return pose;
    }
    const WireEnd e = wires_->end(*w, which);
    const WireClimb c = wires_->climb(*w, which, job.progress);
    if (!e.built || c.done) {
        return pose;
    }
    pose.at = true;
    pose.climbing = c.climbing;
    pose.up = c.up;
    pose.working = c.working;
    pose.share = c.share;
    pose.lift = c.share * wires_->climbHeight(*w, which);
    pose.height = wires_->climbHeight(*w, which);
    pose.ladder = !e.ownRungs;
    // Against the pole, or on the ladder, on the side it came from; a pole's step bolts have a side of their own.
    const float cx = e.kind == WireEndKind::Wall && !w->a.high && which == 0   ? e.at.x
                     : e.kind == WireEndKind::Wall && !w->b.high && which == 1 ? e.at.x
                                                                               : static_cast<float>(e.rect.minX) + static_cast<float>(e.rect.sizeX) * 0.5f;
    const float cy = e.kind == WireEndKind::Wall && !w->a.high && which == 0   ? e.at.y
                     : e.kind == WireEndKind::Wall && !w->b.high && which == 1 ? e.at.y
                                                                               : static_cast<float>(e.rect.minY) + static_cast<float>(e.rect.sizeY) * 0.5f;
    const Position& pos = reg.get<Position>(pawn);
    float dx = pos.x - cx;
    float dy = pos.y - cy;
    const float d = std::sqrt(dx * dx + dy * dy);
    if (e.ownRungs) {
        dx = e.rungX;
        dy = e.rungY;
    } else if (d > 0.01f) {
        dx /= d;
        dy /= d;
    } else {
        dx = 1.0f;
        dy = 0.0f;
    }
    const float out = e.bodyFoot + (e.bodyTop - e.bodyFoot) * c.share;
    pose.x = cx + dx * out;
    pose.y = cy + dy * out;
    pose.faceX = -dx;
    pose.faceY = -dy;
    pose.footX = cx + dx * e.bodyFoot;
    pose.footY = cy + dy * e.bodyFoot;
    pose.topX = cx + dx * e.bodyTop;
    pose.topY = cy + dy * e.bodyTop;
    return pose;
}

}  // namespace colony
