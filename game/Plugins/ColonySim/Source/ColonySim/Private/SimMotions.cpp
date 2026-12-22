// Which everyday motion each pawn plays and where its body goes while it does (docs/design/mocap-clips.md "In the game"):
// up to its bench, over its chair, along its bed, face to face with the one it talks to. Only for drawing: worked out
// from the finished snapshot, and nothing in the sim reads it.
#include "ColonySim/Grid.h"
#include "ColonySim/Jobs.h"
#include "ColonySim/Looks.h"
#include "ColonySim/Map.h"
#include "ColonySim/Needs.h"
#include "ColonySim/Sim.h"
#include "ColonySim/Snapshot.h"
#include "ColonySim/Social.h"
#include "ColonySim/Things.h"
#include "ColonySim/Water.h"
#include "ColonySim/WorkMotions.h"

#include <algorithm>
#include <cmath>
#include <vector>

namespace colony {

namespace {

constexpr float kMotionPairStep = 0.75f;    // a pair's two take at most this many metres to each other (ours)
constexpr float kMotionNearest = 0.28f;     // a body never goes nearer than this to the side of what it works at (ours)
constexpr float kMotionSeatM = 0.45f;       // a seat without `visual.seatHeight`: a chair's usual height
constexpr float kMotionBedM = 0.45f;        // a bed without `visual.sleepHeight`: its mattress's height (as Unreal's PawnSleepLiftCm)
constexpr float kMotionStill = 1.0e-4f;     // metres per step

// Fit to play an everyday motion: on its feet or in bed, and nothing more pressing under way.
bool motionFree(const ThingView& v) {
    return !v.dead && !v.downed && !v.knockedDown && !v.drafted && v.fightTarget == kNoEntity && !v.fighting && !v.cover.on && !v.hang.on &&
           !v.wallClimb && v.climb <= 0.0f && v.traverse.kind == TraverseKind::None && v.rollPhase == 0 && v.riding == 0 && !v.swimming &&
           v.carriedBy == kNoEntity && v.carryingPawn == kNoEntity && !v.motionClip.valid() && !v.lovin && v.stunnedFor <= 0 &&
           std::fabs(v.vx) < kMotionStill && std::fabs(v.vy) < kMotionStill;
}

void motionFace(MotionView& out, float dx, float dy) {
    const float d = std::sqrt(dx * dx + dy * dy);
    if (d > 0.01f) {
        out.faceX = dx / d;
        out.faceY = dy / d;
    }
}

// The way a building's own front (+y) or back looks on the map.
void motionAlong(const Footprint& f, float sign, float& outX, float& outY) {
    const CellRect rect = f.rect();
    float ax = 0.0f;
    float ay = 0.0f;
    float bx = 0.0f;
    float by = 0.0f;
    footprintPoint(rect, f.sizeX, f.sizeY, f.rotation, 0.0f, 0.0f, ax, ay);
    footprintPoint(rect, f.sizeX, f.sizeY, f.rotation, 0.0f, sign, bx, by);
    outX = bx - ax;
    outY = by - ay;
}

}  // namespace

void Sim::addMotions(Snapshot& out) const {
    if (motionBook_.motions.empty()) {
        return;
    }
    const entt::registry& reg = things_->registry();
    const auto viewOf = [&out](Entity e) -> ThingView* {
        const auto it = std::lower_bound(out.things.begin(), out.things.end(), e, [](const ThingView& v, Entity value) { return v.id < value; });
        return it != out.things.end() && it->id == e ? &*it : nullptr;
    };
    const auto add = [&out](ThingView& v, const MotionView& motion) {
        v.motion = static_cast<int32_t>(out.motions.size());
        out.motions.push_back(motion);
    };
    const auto defOf = [&reg](Entity e) { return e != kNoEntity && reg.valid(e) && reg.all_of<Thing>(e) ? reg.get<Thing>(e).def : DefId{}; };

    for (const auto [entity, worker] : reg.view<const Worker>().each()) {
        ThingView* v = viewOf(entity);
        if (v == nullptr || v->motion >= 0 || looksOf(entity) == nullptr || !motionFree(*v)) {
            continue;
        }
        const Job& job = worker.job;
        const bool rising = jobIsRising(job);
        const bool working = !rising && jobs_->atItsPlace(entity);
        const bool played = reg.all_of<PlayerControl>(entity);  // the body the player drives is never moved or turned

        // Two who talk, both standing about: one motion for the pair, about the middle between them.
        if (!working && !rising && !played && v->talkWith != kNoEntity && v->talkSecondsLeft > 0 && !v->mentalBreak.valid()) {
            const Worker* otherWorker = reg.valid(v->talkWith) ? reg.try_get<Worker>(v->talkWith) : nullptr;
            ThingView* o = otherWorker != nullptr && looksOf(v->talkWith) != nullptr ? viewOf(v->talkWith) : nullptr;
            if (o != nullptr && o->motion < 0 && motionFree(*o) && o->level == v->level && o->talkWith == entity && o->talkSecondsLeft > 0 &&
                !o->mentalBreak.valid() && !jobIsRising(otherWorker->job) && !jobs_->atItsPlace(o->id) && !reg.all_of<PlayerControl>(o->id)) {
                ThingView& lead = v->talkStarted ? *v : *o;
                ThingView& partner = v->talkStarted ? *o : *v;
                MotionView a;
                a.with = partner.id;
                a.side = static_cast<uint8_t>(MotionSide::Lead);
                a.placed = true;
                a.x = lead.x;
                a.y = lead.y;
                MotionView b = a;
                b.with = lead.id;
                b.side = static_cast<uint8_t>(MotionSide::Partner);
                b.x = partner.x;
                b.y = partner.y;
                motionFace(a, partner.x - lead.x, partner.y - lead.y);
                motionFace(b, lead.x - partner.x, lead.y - partner.y);
                const WorkMotion* pair = lead.talkOk ? motionBook_.pair(lead.talkDef) : nullptr;
                const float height = (bodyHeightM(lead.id) + bodyHeightM(partner.id)) * 0.5f;
                const PairPlace place = pair != nullptr
                                            ? placePair(*pair, lead.x, lead.y, partner.x, partner.y, height / motionBook_.bodyHeightM, kMotionPairStep)
                                            : PairPlace{};
                if (place.ok) {
                    a.def = b.def = pair->def;
                    a.sync = b.sync = std::max(0.0f, social_->rules().showSeconds(lead.talkDef) - static_cast<float>(lead.talkSecondsLeft)) /
                                      static_cast<float>(kStepsPerRealSecondAt1x);
                    a.x = place.leadX;
                    a.y = place.leadY;
                    a.faceX = place.leadFaceX;
                    a.faceY = place.leadFaceY;
                    b.x = place.partnerX;
                    b.y = place.partnerY;
                    b.faceX = place.partnerFaceX;
                    b.faceY = place.partnerFaceY;
                }
                add(lead, a);  // too far apart for a motion together, they still turn to each other
                add(partner, b);
                continue;
            }
        }
        if (!working && !rising && !v->mentalBreak.valid()) {
            continue;
        }

        MotionAsk ask;
        ask.job = job.type;
        ask.working = working;
        ask.rising = rising;
        ask.mentalBreak = v->mentalBreak;
        ask.activity = job.type == JobType::Recreate ? job.activity : DefId{};
        ask.high = v->workHigh;
        ask.who = static_cast<uint32_t>(entity);
        MotionView m;
        m.x = v->x;
        m.y = v->y;

        // What it works at: the building, body or cell.
        const Entity self = entity;
        Entity target = kNoEntity;
        for (const Entity e : {job.site, job.thing}) {
            if (e == self) {
                ask.self = true;
            } else if (target == kNoEntity && e != kNoEntity && reg.valid(e) && reg.any_of<Position, Footprint>(e)) {
                target = e;
            }
        }
        ask.at = defOf(target);
        const CellPos here = cellOf(reg.get<Position>(entity));
        const Entity under = map_.inBounds(here) ? map_.buildingAt(here) : kNoEntity;
        const Footprint* underAt = under != kNoEntity && reg.valid(under) ? reg.try_get<Footprint>(under) : nullptr;
        const Def* underDef = underAt != nullptr ? &defs_->get(defOf(under)) : nullptr;
        const bool lying = jobIsLyingDown(job) || rising || job.type == JobType::BedRest;
        const bool patient = job.type == JobType::TendPatient || job.type == JobType::Operate || job.type == JobType::FeedPatient;

        if (lying) {
            // Along the bed: the hips over the middle of its own place in it, the head on the pillow.
            const Bed* bed = under != kNoEntity && under == job.thing ? reg.try_get<Bed>(under) : nullptr;
            ask.bed = bed != nullptr && underAt != nullptr;
            if (ask.bed) {
                const auto slot = std::find(bed->owners.begin(), bed->owners.end(), entity);
                float lx = 0.0f;
                float ly = 0.0f;
                const CellRect rect = underAt->rect();
                footprintLocal(rect, underAt->sizeX, underAt->sizeY, underAt->rotation, static_cast<float>(here.x) + 0.5f,
                               static_cast<float>(here.y) + 0.5f, lx, ly);
                const bool bunk = underDef->flag("building.bunk");
                const int column = slot != bed->owners.end() ? static_cast<int>(slot - bed->owners.begin()) % underAt->sizeX : static_cast<int>(lx);
                lx = bunk ? static_cast<float>(underAt->sizeX) * 0.5f : static_cast<float>(column) + 0.5f;
                ly = static_cast<float>(underAt->sizeY) * 0.5f;
                footprintPoint(rect, underAt->sizeX, underAt->sizeY, underAt->rotation, lx, ly, m.x, m.y);
                float fx = 0.0f;
                float fy = 0.0f;
                motionAlong(*underAt, -1.0f, fx, fy);
                motionFace(m, fx, fy);
                m.placed = true;
                // One sits down on a bed's edge, not on a bedroll's, and nobody climbs to an upper bunk with a clip.
                m.seatM = underDef->count("visual.sleepHeights") > v->bunkTier
                              ? static_cast<float>(underDef->numberAt("visual.sleepHeights", v->bunkTier, 0.0))
                              : static_cast<float>(underDef->number("visual.sleepHeight", static_cast<double>(kMotionBedM)));
                ask.low = m.seatM < 0.25f;
                ask.tight = m.seatM > 0.75f;
            }
        } else if (underDef != nullptr && underDef->flag("building.isSittable")) {
            // On the seat: over the middle of its cell across, its back to the backrest. A stool is sat on facing the table.
            ask.seated = true;
            float lx = 0.0f;
            float ly = 0.0f;
            const CellRect rect = underAt->rect();
            footprintLocal(rect, underAt->sizeX, underAt->sizeY, underAt->rotation, static_cast<float>(here.x) + 0.5f, static_cast<float>(here.y) + 0.5f,
                           lx, ly);
            footprintPoint(rect, underAt->sizeX, underAt->sizeY, underAt->rotation, lx, static_cast<float>(underAt->sizeY) * 0.5f, m.x, m.y);
            motionAlong(*underAt, 1.0f, m.faceX, m.faceY);
            if (underDef->flag("visual.seatAnyWay")) {
                for (const Dir8 dir : {Dir8::N, Dir8::E, Dir8::S, Dir8::W}) {
                    const Dir8Step st = dir8Step(dir);
                    const CellPos c{here.x + st.dx, here.y + st.dy, here.level};
                    const Entity beside = map_.inBounds(c) ? map_.buildingAt(c) : kNoEntity;
                    if (beside != kNoEntity && (beside == target || defs_->get(defOf(beside)).flag("building.isTable"))) {
                        m.faceX = static_cast<float>(st.dx);
                        m.faceY = static_cast<float>(st.dy);
                        break;
                    }
                }
            }
            m.seatM = static_cast<float>(underDef->number("visual.seatHeight", static_cast<double>(kMotionSeatM)));
            m.placed = true;
        } else if (working && !ask.self) {
            // Turned to its work, and up to it if the motion says so.
            float tx = v->x;
            float ty = v->y;
            if (target != kNoEntity && reg.all_of<Footprint>(target)) {
                const CellRect r = reg.get<Footprint>(target).rect();
                tx = std::clamp(v->x, static_cast<float>(r.minX), static_cast<float>(r.minX + r.sizeX));
                ty = std::clamp(v->y, static_cast<float>(r.minY), static_cast<float>(r.minY + r.sizeY));
                if (tx == v->x && ty == v->y) {  // on it (a rug, a crop bed)
                    tx = static_cast<float>(r.minX) + static_cast<float>(r.sizeX) * 0.5f;
                    ty = static_cast<float>(r.minY) + static_cast<float>(r.sizeY) * 0.5f;
                }
            } else if (target != kNoEntity) {
                const Position& at = reg.get<Position>(target);
                tx = at.x;
                ty = at.y;
            } else if (job.cell.level == here.level && job.type != JobType::Wait) {
                tx = static_cast<float>(job.cell.x) + 0.5f;
                ty = static_cast<float>(job.cell.y) + 0.5f;
            }
            motionFace(m, tx - v->x, ty - v->y);
            m.placed = true;
            if (patient && target != kNoEntity) {
                ask.bed = jobs_->bedUnder(target) != kNoEntity;
            }
        }

        const WorkMotion* motion = motionBook_.solo(ask);
        if (motion != nullptr && motion->sideways != 0.0f && ask.bed && m.placed && !ask.tight) {
            // Room beside the bed to stand up in? The body faces the bed's foot; its left is a quarter turn on.
            const CellPos side{static_cast<int>(std::floor(m.x + m.faceY * motion->sideways)), static_cast<int>(std::floor(m.y - m.faceX * motion->sideways)),
                               here.level};
            if (!map_.walkable(side) || map_.buildingAt(side) != kNoEntity) {
                ask.tight = true;
                motion = motionBook_.solo(ask);
            }
        }
        if (motion != nullptr) {
            m.def = motion->def;
            if (motion->anchor == MotionAnchor::Feet && m.placed && motion->forward != 0.0f && (m.faceX != 0.0f || m.faceY != 0.0f)) {
                float go = motion->forward;
                if (target != kNoEntity && reg.all_of<Footprint>(target)) {
                    const CellRect r = reg.get<Footprint>(target).rect();
                    const float dx = std::clamp(v->x, static_cast<float>(r.minX), static_cast<float>(r.minX + r.sizeX)) - v->x;
                    const float dy = std::clamp(v->y, static_cast<float>(r.minY), static_cast<float>(r.minY + r.sizeY)) - v->y;
                    go = std::clamp(std::sqrt(dx * dx + dy * dy) - kMotionNearest, 0.0f, go);
                }
                m.x += m.faceX * go;
                m.y += m.faceY * go;
            }
        } else if (!m.placed || (m.faceX == 0.0f && m.faceY == 0.0f)) {
            continue;
        }
        if (played) {
            m.placed = false;
        }
        add(*v, m);
    }
}

}  // namespace colony
