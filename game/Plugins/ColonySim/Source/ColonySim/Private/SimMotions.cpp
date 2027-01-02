// Which everyday motion each pawn plays and where its body goes while it does (docs/design/mocap-clips.md "In the game"):
// up to its bench, over its chair, along its bed, face to face with the one it talks to. Only for drawing: worked out
// from the finished snapshot, and nothing in the sim reads it.
#include "ColonySim/CityGround.h"
#include "ColonySim/CityLife.h"
#include "ColonySim/Animals.h"
#include "ColonySim/Dread.h"
#include "ColonySim/Flight.h"
#include "ColonySim/Cover.h"
#include "ColonySim/Fighters.h"
#include "ColonySim/Gatherings.h"
#include "ColonySim/Grid.h"
#include "ColonySim/Fishing.h"
#include "ColonySim/Health.h"
#include "ColonySim/Jobs.h"
#include "ColonySim/Looks.h"
#include "ColonySim/Map.h"
#include "ColonySim/Needs.h"
#include "ColonySim/PawnCarry.h"
#include "ColonySim/PoolMoves.h"
#include "ColonySim/Pools.h"
#include "ColonySim/Prisoners.h"
#include "ColonySim/Recreation.h"
#include "ColonySim/Sim.h"
#include "ColonySim/Captives.h"
#include "ColonySim/Snapshot.h"
#include "ColonySim/Social.h"
#include "ColonySim/Things.h"
#include "ColonySim/TownLife.h"
#include "ColonySim/Water.h"
#include "ColonySim/WorkMotions.h"

#include <algorithm>
#include <cmath>
#include <utility>
#include <vector>

namespace colony {

namespace {

constexpr int64_t kMotionTune = 720;       // seconds of the game a tune lasts at a dance (ours): every second one is slow
constexpr float kMotionPairStep = 0.75f;    // a pair's two take at most this many metres to each other (ours)
constexpr float kMotionNearest = 0.28f;     // a body never goes nearer than this to the side of what it works at (ours)
constexpr float kMotionPetStep = 1.0f;     // the one who pets an animal steps at most this far up to it (ours)
constexpr float kMotionSeatM = 0.45f;       // a seat without `visual.seatHeight`: a chair's usual height
constexpr float kMotionMassageTurn = 300.0f;  // game seconds (10 real ones at 1x) at one part of the body before the next
constexpr float kMotionBedM = 0.45f;        // a bed without `visual.sleepHeight`: its mattress's height (as Unreal's PawnSleepLiftCm)
constexpr int64_t kMotionClockSteps = 720 * 185;  // a couch pair's clock starts over: whole loops of its 6.1667 s clip
// Job::progress of a town chore with nothing before it: the eight ways, from east on.
constexpr Dir8Step kMotionWays[] = {{1, 0}, {1, 1}, {0, 1}, {-1, 1}, {-1, 0}, {-1, -1}, {0, -1}, {1, -1}};
constexpr float kMotionStill = 1.0e-4f;     // metres per step

// Its body is its own: on its feet or in bed, and no fight, climb, swim or hurt under way.
bool motionUpright(const ThingView& v) {
    return !v.dead && !v.downed && !v.knockedDown && v.fightTarget == kNoEntity && !v.fighting && !v.cover.on && !v.hang.on &&
           !v.wallClimb && v.climb <= 0.0f && v.traverse.kind == TraverseKind::None && v.rollPhase == 0 && v.riding == 0 && !v.swimming &&
           v.carriedBy == kNoEntity && !v.motionClip.valid() && (!v.lovin || v.posture == PawnPosture::Lie) && v.stunnedFor <= 0;
}

// That, and it stands still.
bool motionAble(const ThingView& v) { return motionUpright(v) && std::fabs(v.vx) < kMotionStill && std::fabs(v.vy) < kMotionStill; }

// Fit to play an everyday motion: that, not called up and with nobody on its back.
bool motionFree(const ThingView& v) { return motionAble(v) && !v.drafted && v.carryingPawn == kNoEntity; }

// How much it has of a drug's high, a hangover or a disease, whichever a motion asks about.
float motionSeverity(const HealthSystem& health, Entity pawn, const std::vector<DefId>& hediffs) {
    float most = 0.0f;
    for (const DefId id : hediffs) {
        most = std::max({most, health.environmentSeverity(pawn, id), health.diseaseSeverity(pawn, id)});
    }
    return most;
}

void motionFace(MotionView& out, float dx, float dy) {
    const float d = std::sqrt(dx * dx + dy * dy);
    if (d > 0.01f) {
        out.faceX = dx / d;
        out.faceY = dy / d;
    }
}

// What a Motions def calls what this one does at a gathering.
const char* motionAct(const GatherPlace& place, GatherAct act) {
    switch (place.role) {
        case GatherRole::Musician: return place.faceX != 0.0f || place.faceY != 0.0f ? "Flute" : "Musician";  // on its feet, or on a chair
        case GatherRole::Juggler: return "Juggle";
        case GatherRole::Speaker: return "Speaker";
        case GatherRole::Watcher: return act == GatherAct::Dance || act == GatherAct::Throw ? "Cheer" : "Watch";
        case GatherRole::Guest:
        case GatherRole::Couple: break;
    }
    return gatherActName(act);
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

// How much further apart than their height says two people stand for their build, metres.
float motionGirth(const PawnLooks* a, const PawnLooks* b) {
    return a != nullptr && b != nullptr ? static_cast<float>(pairfit::pairApart(0.0, static_cast<double>(a->height), static_cast<double>(b->height),
                                                                                static_cast<double>(a->weight), static_cast<double>(b->weight)))
                                        : 0.0f;
}

}  // namespace

bool Sim::heldMotion(const HeldPawn& held, const ThingView& v, MotionView& out) const {
    const entt::registry& reg = things_->registry();
    if (looksOf(held.pawn) == nullptr || !motionUpright(v) || v.posture == PawnPosture::Lie || v.asleep || v.mentalBreak.valid() || reg.all_of<PlayerControl>(held.pawn)) {
        return false;  // hit, down, dead, asleep or in somebody's arms: the body is its own, and what binds it still does (Bound.h)
    }
    const Worker* worker = reg.try_get<Worker>(held.pawn);
    const bool idle = worker == nullptr || worker->job.type == JobType::None || worker->job.type == JobType::Wait || worker->job.type == JobType::Shackled;
    const bool walking = !motionAble(v);
    if (held.stumble < 0 && held.shackles == kNoEntity && ((!idle && !walking) || (v.talkWith != kNoEntity && v.talkSecondsLeft > 0))) {
        return false;  // it eats, or somebody talks to it
    }
    const HeldActing acting = captives_->acting(held, walking);
    const WorkMotion* motion = acting.when != nullptr ? motionBook_.during(acting.when) : nullptr;
    if (motion == nullptr) {
        return false;
    }
    out.def = motion->def;
    if (acting.since >= 0) {
        out.sync = static_cast<float>(acting.since) / static_cast<float>(kStepsPerRealSecondAt1x);
    }
    if (held.shackles != kNoEntity && reg.valid(held.shackles)) {
        const CaptiveSystem::Place at = captives_->hangAt(held.shackles);
        out.placed = true;
        out.x = at.x;
        out.y = at.y;
        out.faceX = at.faceX;
        out.faceY = at.faceY;
    }
    return true;
}

void Sim::addMotions(Snapshot& out) const {
    if (motionBook_.motions.empty()) {
        return;
    }
    const entt::registry& reg = things_->registry();
    const auto viewOf = [&out](Entity e) -> ThingView* {
        const auto it = std::lower_bound(out.things.begin(), out.things.end(), e, [](const ThingView& v, Entity value) { return v.id < value; });
        return it != out.things.end() && it->id == e ? &*it : nullptr;
    };
    const auto add = [&out, this](ThingView& v, const MotionView& motionView) {
        v.motion = static_cast<int32_t>(out.motions.size());
        const WorkMotion* motion = motionBook_.find(motionView.def);
        // Of a pair only the one who leads holds the tool.
        v.motionTool = motion != nullptr && !motion->work && !motion->tool.empty() &&
                       (motion->bothHold || (motionView.side != static_cast<uint8_t>(MotionSide::Partner)) == motionBook_.leadHolds(*motion, motionView.sync));
        out.motions.push_back(motionView);
    };
    const auto defOf = [&reg](Entity e) { return e != kNoEntity && reg.valid(e) && reg.all_of<Thing>(e) ? reg.get<Thing>(e).def : DefId{}; };

    // Who has an animal beside them that wants to be petted.
    std::vector<std::pair<Entity, Entity>> petting;
    const WorkMotion* petIt = motionBook_.during("petting");
    if (petIt != nullptr) {
        for (const auto [animal, a, at] : reg.view<const Animal, const Position>().each()) {
            if (a.mode == AnimalMode::Petted && a.enemy != kNoEntity) {
                petting.emplace_back(a.enemy, animal);
            }
        }
        std::sort(petting.begin(), petting.end());
    }
    // At a gathering: the pairs, and the guests, who aren't workers. Everybody else has their turn below.
    if (const Gathering* held = gatherings_->current(); held != nullptr && held->state == GatherState::Underway) {
        const GatherAct act = gatherings_->actNow();
        const auto settled = [&](const GatherPlace& p, ThingView*& v) {
            v = viewOf(p.who);
            return v != nullptr && v->motion < 0 && looksOf(p.who) != nullptr && motionAble(*v) && !reg.all_of<PlayerControl>(p.who) &&
                   v->carryingPawn == kNoEntity && (reg.all_of<Visitor>(p.who) ? cellOf(reg.get<Position>(p.who)) == p.cell : jobs_->atItsPlace(p.who));
        };
        for (const GatherPlace& p : held->places) {
            ThingView* v = nullptr;
            if (!settled(p, v)) {
                continue;
            }
            const GatherPlace* q = p.with != kNoEntity ? gatherings_->placeOf(p.with) : nullptr;
            const WorkMotion* pair = q != nullptr && q->with == p.who ? motionBook_.pairAct(gatherActName(act)) : nullptr;
            // Two who are together hold each other at every second tune.
            if (pair != nullptr && act == GatherAct::Dance && v->partner == p.with && (time_.seconds / kMotionTune) % 2 == 0) {
                const WorkMotion* slow = motionBook_.pairAct("SlowDance");
                pair = slow != nullptr ? slow : pair;
            }
            ThingView* o = nullptr;
            if (pair != nullptr && settled(*q, o)) {
                ThingView& lead = p.lead ? *v : *o;
                ThingView& partner = p.lead ? *o : *v;
                const float height = (bodyHeightM(lead.id) + bodyHeightM(partner.id)) * 0.5f;
                const PairPlace place = placePair(*pair, lead.x, lead.y, partner.x, partner.y, height / motionBook_.bodyHeightM, kMotionPairStep,
                                                  motionGirth(looksOf(lead.id), looksOf(partner.id)));
                if (place.ok) {
                    MotionView a;
                    a.def = pair->def;
                    a.with = partner.id;
                    a.side = static_cast<uint8_t>(MotionSide::Lead);
                    a.placed = true;
                    a.x = place.leadX;
                    a.y = place.leadY;
                    a.faceX = place.leadFaceX;
                    a.faceY = place.leadFaceY;
                    // Every pair somewhere else in the clip.
                    const int64_t shift = static_cast<int64_t>((static_cast<uint32_t>(lead.id) * 2654435761u) >> 20);
                    a.sync = static_cast<float>((time_.steps + shift) % kMotionClockSteps) / static_cast<float>(kStepsPerRealSecondAt1x);
                    MotionView b = a;
                    b.with = lead.id;
                    b.side = static_cast<uint8_t>(MotionSide::Partner);
                    b.x = place.partnerX;
                    b.y = place.partnerY;
                    b.faceX = place.partnerFaceX;
                    b.faceY = place.partnerFaceY;
                    add(lead, a);
                    add(partner, b);
                    continue;
                }
            }
            if (reg.all_of<Visitor>(p.who)) {
                MotionAsk ask;
                ask.job = JobType::Party;
                ask.working = true;
                ask.act = motionAct(p, act);
                ask.who = static_cast<uint32_t>(p.who);
                const WorkMotion* motion = motionBook_.solo(ask);
                MotionView m;
                m.def = motion != nullptr ? motion->def : DefId{};
                m.placed = true;
                m.x = v->x;
                m.y = v->y;
                m.faceX = p.faceX;
                m.faceY = p.faceY;
                add(*v, m);
            }
        }
    }

    // In irons or ropes (docs/design/captives.md): what they do while nothing else is asked of them, and the moment after they are let go.
    for (const HeldPawn& h : captives_->all()) {
        ThingView* v = viewOf(h.pawn);
        MotionView m;
        if (v != nullptr && v->motion < 0 && heldMotion(h, *v, m)) {
            add(*v, m);
        }
    }
    for (const auto [entity, markOf] : reg.view<const HeldMark>().each()) {
        ThingView* v = markOf.held ? nullptr : viewOf(entity);
        const WorkMotion* rub = v != nullptr && v->motion < 0 && looksOf(entity) != nullptr && motionUpright(*v) && v->posture == PawnPosture::Stand && !v->drafted &&
                                        v->carryingPawn == kNoEntity && !reg.all_of<PlayerControl>(entity)
                                    ? motionBook_.during("captive freed")
                                    : nullptr;
        if (rub != nullptr) {
            MotionView m;
            m.def = rub->def;
            m.sync = static_cast<float>(captives_->freedFor(entity)) / static_cast<float>(kStepsPerRealSecondAt1x);
            add(*v, m);
        }
    }

    // Out of their mind with fear (Dread.h): they are held, armed or not, whoever's they are.
    for (const auto [entity, terror] : reg.view<const Terrified>().each()) {
        ThingView* v = terror.cowers ? viewOf(entity) : nullptr;
        const WorkMotion* cower = v != nullptr && v->motion < 0 && looksOf(entity) != nullptr && !v->dead && !v->downed && !v->knockedDown && v->riding == 0 &&
                                          !v->swimming && v->carriedBy == kNoEntity && !v->motionClip.valid() && v->climb <= 0.0f && !v->wallClimb && !reg.all_of<Flight>(entity)
                                      ? motionBook_.during("terrified")
                                      : nullptr;
        if (cower != nullptr) {
            MotionView m;
            m.def = cower->def;
            add(*v, m);
        }
    }

    // The city's own at work, at table and in bed, and its guards (docs/design/city-rooms.md, garrison.md).
    for (const auto [entity, visitor] : reg.view<const Visitor>().each()) {
        (void)visitor;
        CityPose at;
        ThingView* v = cityLife_->pose(entity, at) || storyPose(entity, at) ? viewOf(entity) : nullptr;
        if (v == nullptr || v->motion >= 0 || looksOf(entity) == nullptr || !motionFree(*v)) {
            continue;
        }
        MotionAsk ask;
        ask.job = JobType::TownChore;
        ask.working = true;
        ask.act = at.act;
        ask.who = static_cast<uint32_t>(entity);
        ask.seated = at.act == "Sit" || at.act == "Sup";
        if (at.act == "Sleep") {
            ask.job = JobType::LayDown;
            ask.act.clear();
            ask.bed = true;
            ask.tight = true;  // between a bed and the wall there is seldom room for the clip that gets in
        }
        const WorkMotion* motion = at.act.empty() ? nullptr : motionBook_.solo(ask);
        MotionView m;
        m.def = motion != nullptr ? motion->def : DefId{};
        m.placed = true;
        m.x = at.x;
        m.y = at.y;
        m.faceX = at.faceX;
        m.faceY = at.faceY;
        m.seatM = at.seatM;
        if (motion != nullptr && motion->anchor == MotionAnchor::Feet) {
            m.x += at.faceX * motion->forward;
            m.y += at.faceY * motion->forward;
        }
        add(*v, m);
    }

    // A town's people at something for two (TownLife.h ChorePlace::With): first they stand to each other, then both begin as one.
    for (const auto [entity, worker] : reg.view<const Worker>().each()) {
        const TownChore* chore = worker.job.type == JobType::TownChore ? townLife_->chore(worker.job) : nullptr;
        if (chore == nullptr || chore->place != ChorePlace::With || !jobs_->atItsPlace(entity) || !reg.valid(worker.job.site)) {
            continue;
        }
        ThingView* comes = viewOf(entity);
        ThingView* stays = viewOf(worker.job.site);
        const WorkMotion* two = motionBook_.pairAct(chore->act);
        if (two == nullptr || comes == nullptr || stays == nullptr || comes->motion >= 0 || stays->motion >= 0 || looksOf(comes->id) == nullptr ||
            looksOf(stays->id) == nullptr || !motionFree(*comes) || !motionFree(*stays)) {
            continue;
        }
        ThingView& lead = chore->leads ? *comes : *stays;
        ThingView& partner = chore->leads ? *stays : *comes;
        const float height = (bodyHeightM(lead.id) + bodyHeightM(partner.id)) * 0.5f;
        const PairPlace place = placePair(*two, lead.x, lead.y, partner.x, partner.y, height / motionBook_.bodyHeightM, kMotionPairStep,
                                          motionGirth(looksOf(lead.id), looksOf(partner.id)));
        if (!place.ok) {
            continue;
        }
        // The one who was there stays put (over a counter each leans to it): the other steps up, kMotionPairStep at most. Where a crowd has
        // pushed the two further off than that, both step.
        const float off = std::hypot(chore->leads ? place.leadX - comes->x : place.partnerX - comes->x, chore->leads ? place.leadY - comes->y : place.partnerY - comes->y);
        const float keep = chore->across || off < 0.01f ? 0.0f : std::clamp(kMotionPairStep / off - 1.0f, 0.0f, 1.0f);
        const float shiftX = keep * (stays->x - (chore->leads ? place.partnerX : place.leadX));
        const float shiftY = keep * (stays->y - (chore->leads ? place.partnerY : place.leadY));
        const int64_t since = townLife_->since(worker.job);
        MotionView a;
        a.def = two->def;
        a.with = partner.id;
        a.side = static_cast<uint8_t>(MotionSide::Lead);
        a.placed = true;
        a.x = place.leadX + shiftX;
        a.y = place.leadY + shiftY;
        a.faceX = place.leadFaceX;
        a.faceY = place.leadFaceY;
        a.sync = static_cast<float>(std::max<int64_t>(0, since)) / static_cast<float>(kStepsPerRealSecondAt1x);
        MotionView b = a;
        b.with = lead.id;
        b.side = static_cast<uint8_t>(MotionSide::Partner);
        b.x = place.partnerX + shiftX;
        b.y = place.partnerY + shiftY;
        b.faceX = place.partnerFaceX;
        b.faceY = place.partnerFaceY;
        add(lead, a);
        add(partner, b);
    }

    for (const auto [entity, worker] : reg.view<const Worker>().each()) {
        ThingView* v = viewOf(entity);
        if (v == nullptr || v->motion >= 0 || looksOf(entity) == nullptr) {
            continue;
        }
        // What is carried to where a town's chore is done shows over the walk there (WorkMotion::upper).
        if (const TownChore* chore = worker.job.type == JobType::TownChore ? townLife_->chore(worker.job) : nullptr;
            chore != nullptr && !chore->load.empty() && worker.job.step == 0 && motionUpright(*v) && !v->drafted && v->carryingPawn == kNoEntity) {
            if (const WorkMotion* load = motionBook_.during(chore->load.c_str())) {
                MotionView m;
                m.def = load->def;
                add(*v, m);
                continue;
            }
        }
        if (swimIsMove(static_cast<SwimStroke>(v->swimStroke)) && !v->dead && !v->downed && !v->knockedDown && v->riding == 0 && !v->motionClip.valid()) {
            // Over the pool's edge or on its ladder: the clip stands at the edge, and the sim says how far it is.
            const Swim* swim = reg.try_get<Swim>(entity);
            const WorkMotion* over = motionBook_.during(swimStrokeName(static_cast<SwimStroke>(v->swimStroke)));
            const PoolMove* move = swim != nullptr ? swimPools_->moves().of(swim->move) : nullptr;
            if (over != nullptr && move != nullptr && swim->began >= 0) {
                MotionView m;
                m.def = over->def;
                m.placed = true;
                m.x = swim->edgeX;
                m.y = swim->edgeY;
                m.faceX = static_cast<float>(swim->outX * move->faces());
                m.faceY = static_cast<float>(swim->outY * move->faces());
                m.sync = std::max(0.0f, static_cast<float>(time_.steps - swim->began) / 30.0f - kPoolMoveLead);
                add(*v, m);
            }
            continue;
        }
        if (v->swimming && v->swimStroke != 0 && !v->dead && !v->downed && !v->knockedDown && v->riding == 0 && !v->motionClip.valid()) {
            // In the water: the stroke it swims, moving or not, called up or not (docs/design/pools.md).
            if (const WorkMotion* stroke = motionBook_.during(swimStrokeName(static_cast<SwimStroke>(v->swimStroke)))) {
                MotionView m;
                m.def = stroke->def;
                add(*v, m);
            }
            continue;
        }
        if (!motionAble(*v)) {
            continue;
        }
        if (v->carryingPawn != kNoEntity) {
            // Getting a body up onto the back, or down off it: the one clip, forwards or backwards, as far as the sim is.
            const bool lifting = v->carryPhase == static_cast<uint8_t>(CarryPhase::Lift);
            const WorkMotion* carry = v->carryFront ? nullptr : lifting || v->carryPhase == static_cast<uint8_t>(CarryPhase::Lay) ? motionBook_.during("carrying") : nullptr;
            if (carry != nullptr && !v->drafted) {
                const float end = carry->to > 0.0f ? carry->to : motionBook_.takes[static_cast<size_t>(carry->main)].seconds;
                const float share = std::clamp(v->carryShare, 0.0f, 1.0f);
                MotionView m;
                m.def = carry->def;
                m.sync = (lifting ? share : 1.0f - share) * (end - carry->from) / carry->rate;
                add(*v, m);
            }
            continue;
        }
        if (v->sheltering && !v->weapon.valid() && !reg.all_of<PlayerControl>(entity)) {
            if (const WorkMotion* cower = motionBook_.during("sheltering")) {
                MotionView m;
                m.def = cower->def;
                add(*v, m);
            }
            continue;
        }
        if (!motionFree(*v)) {
            continue;
        }
        const Job& job = worker.job;
        const bool rising = jobIsRising(job);
        // Looking after somebody with a motion for two shows as a talk between the two.
        const auto servedForTwo = [&](Entity who, DefId talk) -> const WorkMotion* {
            const Worker* serves = reg.valid(who) ? reg.try_get<Worker>(who) : nullptr;
            if (serves == nullptr || serves->job.type != JobType::Attend) {
                return motionBook_.pair(talk);
            }
            const Entity on = serves->job.thing;
            const Footprint* f = on != kNoEntity && reg.valid(on) ? reg.try_get<Footprint>(on) : nullptr;
            if (f == nullptr) {
                return motionBook_.pair(talk);
            }
            // On a table or bed the side counts: on the front with the other at one side, on the back at the other.
            const CellPos stands = cellOf(reg.get<Position>(who));
            float lx = 0.0f;
            float ly = 0.0f;
            footprintLocal(f->rect(), f->sizeX, f->sizeY, f->rotation, static_cast<float>(stands.x) + 0.5f, static_cast<float>(stands.y) + 0.5f, lx, ly);
            return motionBook_.pair(talk, defOf(on), reg.all_of<Bed>(on), lx > static_cast<float>(f->sizeX) * 0.5f ? 1 : -1,
                                    static_cast<int>(serves->job.progress / kMotionMassageTurn));
        };
        const auto serving = [&](Entity who) {
            const Worker* serves = reg.valid(who) ? reg.try_get<Worker>(who) : nullptr;
            return serves != nullptr && serves->job.type == JobType::Attend;
        };
        const bool forTwo = (serving(entity) || (v->talkSecondsLeft > 0 && serving(v->talkWith))) &&
                            servedForTwo(serving(entity) ? entity : v->talkWith, v->talkDef) != nullptr;
        const bool working = !rising && !forTwo && jobs_->atItsPlace(entity);
        const bool played = reg.all_of<PlayerControl>(entity);  // the body the player drives is never moved or turned
        if (played && fishing_->line(entity) != nullptr) {
            MotionAsk cast;  // the player's own line is out: the rod in hand (docs/design/fishing.md)
            cast.job = JobType::Fish;
            cast.working = true;
            if (const WorkMotion* rod = motionBook_.solo(cast)) {
                MotionView m;
                m.def = rod->def;
                m.x = v->x;
                m.y = v->y;
                const CellPos stand = cellOf(reg.get<Position>(entity));
                const PlayerLine* playerLine = fishing_->line(entity);
                const CellPos water{static_cast<int>(std::floor(playerLine->x)), static_cast<int>(std::floor(playerLine->y)), 0};
                m.seatM = map_.waterSurface(water) - (map_.hasDeck(stand) ? map_.deckHeight(stand) : map_.heightAt(v->x, v->y, stand.level));
                add(*v, m);
            }
            continue;
        }

        // A slave that an overseer has just seen to cowers a moment (docs/design/overseeing.md).
        if (v->cowering) {
            if (const WorkMotion* cower = motionBook_.during("cowering")) {
                MotionView m;
                m.def = cower->def;
                add(*v, m);
                continue;
            }
        }

        // Two who talk, both standing about: one motion for the pair, about the middle between them. An overseer's session
        // is its work, and shown the same way.
        // So do a town's people who stop at their chores for a word, but not those on a seat (docs/design/town-ai.md).
        const auto chats = [&](Entity who, const Job& at) {
            const CellPos c = cellOf(reg.get<Position>(who));
            return at.type == JobType::TownChore && (!map_.inBounds(c) || map_.buildingAt(c) == kNoEntity);
        };
        const bool overseen = v->talkWith != kNoEntity && prisoners_->isAct(v->talkDef);
        const bool session = overseen || chats(entity, job);
        if ((!working || session) && !rising && !played && v->talkWith != kNoEntity && v->talkSecondsLeft > 0 && !v->mentalBreak.valid()) {
            const Worker* otherWorker = reg.valid(v->talkWith) ? reg.try_get<Worker>(v->talkWith) : nullptr;
            ThingView* o = otherWorker != nullptr && looksOf(v->talkWith) != nullptr ? viewOf(v->talkWith) : nullptr;
            if (o != nullptr && o->motion < 0 && motionFree(*o) && o->level == v->level && o->talkWith == entity && o->talkSecondsLeft > 0 &&
                !o->mentalBreak.valid() && !jobIsRising(otherWorker->job) && (overseen || (otherWorker->job.type == JobType::Attend && otherWorker->job.chair == kNoEntity) ||
                 otherWorker->job.type == JobType::Party || chats(o->id, otherWorker->job) || !jobs_->atItsPlace(o->id)) &&
                !reg.all_of<PlayerControl>(o->id)) {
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
                const Job& leads = reg.get<Worker>(lead.id).job;
                const Entity seat = leads.type == JobType::Attend ? leads.thing : kNoEntity;
                const WorkMotion* pair = lead.talkOk ? servedForTwo(lead.id, lead.talkDef) : nullptr;
                const float height = (bodyHeightM(lead.id) + bodyHeightM(partner.id)) * 0.5f;
                const float girth = motionGirth(looksOf(lead.id), looksOf(partner.id));
                PairPlace place;
                if (pair != nullptr && seat != kNoEntity && reg.valid(seat) && reg.all_of<Footprint>(seat)) {
                    // The one on the seat in the middle of it, the other square to it from the side it stands on.
                    const Footprint& f = reg.get<Footprint>(seat);
                    const Def& seatDef = defs_->get(defOf(seat));
                    const CellPos theirs = cellOf(reg.get<Position>(partner.id));
                    float lx = 0.0f;
                    float ly = 0.0f;
                    footprintLocal(f.rect(), f.sizeX, f.sizeY, f.rotation, static_cast<float>(theirs.x) + 0.5f, static_cast<float>(theirs.y) + 0.5f, lx, ly);
                    if (const Bed* bed = reg.try_get<Bed>(seat); bed != nullptr) {  // as they sleep in it
                        const auto slot = std::find(bed->owners.begin(), bed->owners.end(), partner.id);
                        lx = slot != bed->owners.end() ? static_cast<float>(static_cast<int>(slot - bed->owners.begin()) % f.sizeX) + 0.5f : lx;
                    }
                    float sx = 0.0f;
                    float sy = 0.0f;
                    footprintPoint(f.rect(), f.sizeX, f.sizeY, f.rotation, lx, static_cast<float>(f.sizeY) * 0.5f, sx, sy);  // its own place across
                    float headX = 0.0f;
                    float headY = 0.0f;
                    motionAlong(f, 1.0f, headX, headY);
                    const float dx = sx - lead.x;
                    const float dy = sy - lead.y;
                    const bool onBed = pair->anchor == MotionAnchor::Bed;
                    const bool acrossX = !onBed ? std::fabs(dx) >= std::fabs(dy) : std::fabs(headX) < 0.5f;
                    place = placePairAt(*pair, sx, sy, acrossX ? std::copysign(1.0f, dx) : 0.0f, acrossX ? 0.0f : std::copysign(1.0f, dy), headX, headY,
                                        height / motionBook_.bodyHeightM, girth);
                    b.seatM = static_cast<float>(seatDef.number(onBed ? "visual.sleepHeight" : "visual.seatHeight",
                                                                static_cast<double>(onBed ? kMotionBedM : kMotionSeatM)));
                    a.seatM = pair->leadKneels ? b.seatM : 0.0f;
                    b.seatM += pair->shift[2];
                } else if (pair != nullptr) {
                    place = placePair(*pair, lead.x, lead.y, partner.x, partner.y, height / motionBook_.bodyHeightM, kMotionPairStep, girth);
                }
                if (place.ok) {
                    a.def = b.def = pair->def;
                    // A talk's moment comes off how long that kind is shown; a massage takes as long as its service does.
                    const float since = leads.type == JobType::Attend
                                            ? leads.progress
                                            : std::max(0.0f, social_->rules().showSeconds(lead.talkDef) - static_cast<float>(lead.talkSecondsLeft));
                    a.sync = b.sync = since / static_cast<float>(kStepsPerRealSecondAt1x);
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
        const bool idle = job.type == JobType::Wait && !v->mentalBreak.valid() && v->talkWith == kNoEntity && !played;
        if (!working && !rising && !idle && !v->mentalBreak.valid()) {
            continue;
        }

        // Two on one couch or bench, side by side as this motion has them, facing the way it does. False if they don't sit so.
        const auto sideBySide = [&](const WorkMotion& motion, ThingView& one, ThingView& other, float sync) {
            const CellPos mine = cellOf(reg.get<Position>(one.id));
            const CellPos theirs = cellOf(reg.get<Position>(other.id));
            const Entity couch = map_.inBounds(mine) ? map_.buildingAt(mine) : kNoEntity;
            const Footprint* f = couch != kNoEntity && map_.inBounds(theirs) && theirs != mine && map_.buildingAt(theirs) == couch
                                     ? reg.try_get<Footprint>(couch)
                                     : nullptr;
            const Def* seat = f != nullptr ? &defs_->get(defOf(couch)) : nullptr;
            if (seat != nullptr && seat->flag("building.isSittable")) {
                const auto placeOf = [&](CellPos c, float& x, float& y) {
                    float lx = 0.0f;
                    float ly = 0.0f;
                    footprintLocal(f->rect(), f->sizeX, f->sizeY, f->rotation, static_cast<float>(c.x) + 0.5f, static_cast<float>(c.y) + 0.5f, lx, ly);
                    footprintPoint(f->rect(), f->sizeX, f->sizeY, f->rotation, lx, static_cast<float>(f->sizeY) * 0.5f, x, y);
                };
                float vx = 0.0f;
                float vy = 0.0f;
                float ox = 0.0f;
                float oy = 0.0f;
                placeOf(mine, vx, vy);
                placeOf(theirs, ox, oy);
                float fx = 0.0f;
                float fy = 0.0f;
                motionAlong(*f, 1.0f, fx, fy);
                const float height = (bodyHeightM(one.id) + bodyHeightM(other.id)) * 0.5f / motionBook_.bodyHeightM;
                const float girth = motionGirth(looksOf(one.id), looksOf(other.id));
                // Whichever way round the clip's two look out from the couch.
                ThingView* lead = &one;
                ThingView* partner = &other;
                PairPlace place = placePair(motion, vx, vy, ox, oy, height, kMotionPairStep, girth);
                if (place.leadFaceX * fx + place.leadFaceY * fy < 0.0f) {
                    lead = &other;
                    partner = &one;
                    place = placePair(motion, ox, oy, vx, vy, height, kMotionPairStep, girth);
                }
                if (place.ok) {
                    MotionView a;
                    a.def = motion.def;
                    a.with = partner->id;
                    a.side = static_cast<uint8_t>(MotionSide::Lead);
                    a.placed = true;
                    a.x = place.leadX;
                    a.y = place.leadY;
                    a.faceX = place.leadFaceX;
                    a.faceY = place.leadFaceY;
                    a.seatM = static_cast<float>(seat->number("visual.seatHeight", static_cast<double>(kMotionSeatM)));
                    a.sync = sync;
                    MotionView b = a;
                    b.with = lead->id;
                    b.side = static_cast<uint8_t>(MotionSide::Partner);
                    b.x = place.partnerX;
                    b.y = place.partnerY;
                    b.faceX = place.partnerFaceX;
                    b.faceY = place.partnerFaceY;
                    add(*lead, a);
                    add(*partner, b);
                    return true;
                }
            }
            return false;
        };

        // Two who smoke side by side pass one between them, on their feet or on a bench (docs/design/smoking.md).
        if (working && !played && jobs_->drugUse(job) == "Smoke") {
            const Entity mate = motionBook_.during("sharing a smoke") != nullptr ? jobs_->smokesWith(entity) : kNoEntity;
            ThingView* o = mate != kNoEntity && looksOf(mate) != nullptr ? viewOf(mate) : nullptr;
            const bool both = o != nullptr && o->motion < 0 && motionFree(*o) && !reg.all_of<PlayerControl>(mate);
            const float burns = both ? static_cast<float>(std::min(jobs_->takingFor(v->id), jobs_->takingFor(o->id))) / static_cast<float>(kStepsPerRealSecondAt1x) : 0.0f;
            const WorkMotion* bench = both && job.chair != kNoEntity ? motionBook_.during("sharing a smoke on a seat") : nullptr;
            if (bench != nullptr && sideBySide(*bench, *v, *o, burns)) {
                continue;
            }
            if (both && job.chair == kNoEntity) {
                ThingView* first = v->id < o->id ? v : o;  // the same one leads whoever is asked first
                ThingView* second = v->id < o->id ? o : v;
                float sync = burns;
                const float height = (bodyHeightM(first->id) + bodyHeightM(second->id)) * 0.5f / motionBook_.bodyHeightM;
                const uint32_t pick = static_cast<uint32_t>(first->id) * 31u + static_cast<uint32_t>(second->id);
                const WorkMotion* share = motionBook_.together("giving a light", "sharing a smoke", pick, sync);
                // Who is given a light has the smoke, and is the one who begins with it.
                if (motionBook_.turnAbout(*share, sync) || share->when == "giving a light") {
                    std::swap(first, second);
                }
                ThingView& lead = *first;
                ThingView& partner = *second;
                const PairPlace place =
                    placePair(*share, lead.x, lead.y, partner.x, partner.y, height, kMotionPairStep, motionGirth(looksOf(lead.id), looksOf(partner.id)));
                if (place.ok) {
                    MotionView a;
                    a.def = share->def;
                    a.with = partner.id;
                    a.side = static_cast<uint8_t>(MotionSide::Lead);
                    a.placed = true;
                    a.x = place.leadX;
                    a.y = place.leadY;
                    a.faceX = place.leadFaceX;
                    a.faceY = place.leadFaceY;
                    a.sync = sync;
                    MotionView b = a;
                    b.with = lead.id;
                    b.side = static_cast<uint8_t>(MotionSide::Partner);
                    b.x = place.partnerX;
                    b.y = place.partnerY;
                    b.faceX = place.partnerFaceX;
                    b.faceY = place.partnerFaceY;
                    add(lead, a);
                    add(partner, b);
                    continue;
                }
            }
        }

        // Two who are together dance close, next to each other on the same side of what gives the light.
        if (working && !played && job.type == JobType::Recreate && v->partner != kNoEntity && motionBook_.pairAct("SlowDance") != nullptr &&
            defs_->get(job.activity).flag("couples")) {
            const Worker* otherWorker = reg.valid(v->partner) ? reg.try_get<Worker>(v->partner) : nullptr;
            ThingView* o = otherWorker != nullptr && looksOf(v->partner) != nullptr ? viewOf(v->partner) : nullptr;
            if (o != nullptr && o->motion < 0 && motionFree(*o) && otherWorker->job.type == JobType::Recreate && otherWorker->job.activity == job.activity &&
                otherWorker->job.thing == job.thing && jobs_->atItsPlace(o->id) && !reg.all_of<PlayerControl>(o->id) && o->level == v->level &&
                std::abs(job.cell.x - otherWorker->job.cell.x) + std::abs(job.cell.y - otherWorker->job.cell.y) == 1) {
                const Colonist* mine = reg.try_get<Colonist>(entity);
                const Colonist* theirs = reg.try_get<Colonist>(o->id);
                const bool follows = mine != nullptr && theirs != nullptr && mine->female != theirs->female ? mine->female : o->id < v->id;
                ThingView& lead = follows ? *o : *v;
                ThingView& partner = follows ? *v : *o;
                const WorkMotion* slow = motionBook_.pairAct("SlowDance");
                const PairPlace place = placePair(*slow, lead.x, lead.y, partner.x, partner.y, (bodyHeightM(lead.id) + bodyHeightM(partner.id)) * 0.5f / motionBook_.bodyHeightM,
                                                  kMotionPairStep, motionGirth(looksOf(lead.id), looksOf(partner.id)));
                if (place.ok) {
                    MotionView a;
                    a.def = slow->def;
                    a.with = partner.id;
                    a.side = static_cast<uint8_t>(MotionSide::Lead);
                    a.placed = true;
                    a.x = place.leadX;
                    a.y = place.leadY;
                    a.faceX = place.leadFaceX;
                    a.faceY = place.leadFaceY;
                    a.sync = static_cast<float>(time_.steps % kMotionClockSteps) / static_cast<float>(kStepsPerRealSecondAt1x);
                    MotionView b = a;
                    b.with = lead.id;
                    b.side = static_cast<uint8_t>(MotionSide::Partner);
                    b.x = place.partnerX;
                    b.y = place.partnerY;
                    b.faceX = place.partnerFaceX;
                    b.faceY = place.partnerFaceY;
                    add(lead, a);
                    add(partner, b);
                    continue;
                }
            }
        }

        // Two who are together sit close.
        if (working && !played && job.type == JobType::Recreate && v->partner != kNoEntity) {
            const Worker* otherWorker = reg.valid(v->partner) ? reg.try_get<Worker>(v->partner) : nullptr;
            ThingView* o = otherWorker != nullptr && looksOf(v->partner) != nullptr ? viewOf(v->partner) : nullptr;
            const WorkMotion* couple = motionBook_.during("couple");
            if (couple != nullptr && o != nullptr && o->motion < 0 && motionFree(*o) && otherWorker->job.type == JobType::Recreate &&
                jobs_->atItsPlace(o->id) && !reg.all_of<PlayerControl>(o->id) && o->level == v->level &&
                sideBySide(*couple, *v, *o, static_cast<float>(time_.steps % kMotionClockSteps) / static_cast<float>(kStepsPerRealSecondAt1x))) {
                continue;
            }
        }

        // A dog or cat has come to be petted: down on a knee beside it, a hand on its back.
        if (idle && petIt != nullptr) {
            const auto mine = std::lower_bound(petting.begin(), petting.end(), std::pair<Entity, Entity>{entity, Entity{0}});
            const Position* at = mine != petting.end() && mine->first == entity ? reg.try_get<Position>(mine->second) : nullptr;
            const CellPos stood = cellOf(reg.get<Position>(entity));
            const Entity seat = map_.inBounds(stood) ? map_.buildingAt(stood) : kNoEntity;
            const float dx = at != nullptr ? at->x - v->x : 0.0f;
            const float dy = at != nullptr ? at->y - v->y : 0.0f;
            const float apart = std::sqrt(dx * dx + dy * dy);
            const float reach = petIt->apart * bodyHeightM(entity) / motionBook_.bodyHeightM;
            if (at != nullptr && at->level == v->level && apart > 0.1f && std::fabs(apart - reach) <= kMotionPetStep &&
                (seat == kNoEntity || !defs_->get(defOf(seat)).flag("building.isSittable"))) {
                MotionView m;
                m.def = petIt->def;
                m.with = mine->second;
                m.placed = true;
                motionFace(m, dx, dy);
                m.x = at->x - m.faceX * reach;
                m.y = at->y - m.faceY * reach;
                const Animal& pet = reg.get<Animal>(mine->second);
                const int64_t gone = animals_->rules().pettedSeconds - (pet.until - time_.seconds);
                m.sync = static_cast<float>(std::max<int64_t>(0, gone)) / static_cast<float>(kStepsPerRealSecondAt1x);
                add(*v, m);
                continue;
            }
        }

        // What its body makes of it now and then: too much drink, a high, going without. Some of it only on a seat.
        const auto feels = [&](Entity who, bool seated) -> const WorkMotion* {
            for (const WorkMotion& w : motionBook_.motions) {
                if (!w.hediffs.empty() && w.main >= 0 && (w.seated == 1) == seated && motionSeverity(*health_, who, w.hediffs) >= std::max(0.001f, w.fromSeverity) &&
                    motionBook_.momentOf(w, static_cast<uint32_t>(who), time_.steps)) {
                    return &w;
                }
            }
            return nullptr;
        };

        // Standing about with too much drink or bad food in it: swaying, or sick now and then.
        if (idle) {
            if (const WorkMotion* ill = feels(entity, false); ill != nullptr) {
                MotionView m;
                m.def = ill->def;
                add(*v, m);
                continue;
            }
            if (!working) {
                continue;
            }
        }

        MotionAsk ask;
        ask.job = job.type;
        ask.working = working;
        ask.rising = rising;
        ask.mentalBreak = v->mentalBreak;
        ask.talk = job.type == JobType::Attend ? v->talkDef : DefId{};
        ask.activity = job.type == JobType::Recreate ? job.activity : DefId{};
        ask.high = v->workHigh;
        ask.talking = v->talkWith != kNoEntity && v->talkSecondsLeft > 0;
        ask.who = static_cast<uint32_t>(entity);
        ask.step = time_.steps;
        ask.use = working ? jobs_->drugUse(job) : std::string();
        const GatherPlace* party = working && job.type == JobType::Party ? gatherings_->placeOf(entity) : nullptr;
        if (const TownChore* chore = working && job.type == JobType::TownChore ? townLife_->chore(job) : nullptr) {
            ask.act = chore->act;
        }
        if (party != nullptr) {
            ask.act = motionAct(*party, gatherings_->actNow());
        }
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
        const bool laidOut = job.type == JobType::Party && under != kNoEntity && under == job.chair && underDef != nullptr &&
                             (reg.all_of<Bed>(under) || underDef->has("visual.sleepHeight"));  // waiting for a massage
        const bool lying = jobIsLyingDown(job) || rising || job.type == JobType::BedRest || laidOut;
        const bool patient = job.type == JobType::TendPatient || job.type == JobType::Operate || job.type == JobType::FeedPatient;

        if (lying) {
            // Along the bed: the hips over the middle of its own place in it, the head on the pillow.
            const Bed* bed = under != kNoEntity && (under == job.thing || laidOut) ? reg.try_get<Bed>(under) : nullptr;
            ask.bed = (bed != nullptr || laidOut) && underAt != nullptr;
            if (ask.bed) {
                static const std::vector<Entity> kNobody;
                const std::vector<Entity>& owners = bed != nullptr ? bed->owners : kNobody;
                const auto slot = std::find(owners.begin(), owners.end(), entity);
                float lx = 0.0f;
                float ly = 0.0f;
                const CellRect rect = underAt->rect();
                footprintLocal(rect, underAt->sizeX, underAt->sizeY, underAt->rotation, static_cast<float>(here.x) + 0.5f,
                               static_cast<float>(here.y) + 0.5f, lx, ly);
                const bool bunk = underDef->flag("building.bunk");
                const int column = slot != owners.end() ? static_cast<int>(slot - owners.begin()) % underAt->sizeX : static_cast<int>(lx);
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
            if (!ask.use.empty()) {
                ask.at = defOf(under);  // what it sits back in, not what it holds
            }
            float lx = 0.0f;
            float ly = 0.0f;
            const CellRect rect = underAt->rect();
            footprintLocal(rect, underAt->sizeX, underAt->sizeY, underAt->rotation, static_cast<float>(here.x) + 0.5f, static_cast<float>(here.y) + 0.5f,
                           lx, ly);
            footprintPoint(rect, underAt->sizeX, underAt->sizeY, underAt->rotation, lx, static_cast<float>(underAt->sizeY) * 0.5f, m.x, m.y);
            motionAlong(*underAt, 1.0f, m.faceX, m.faceY);
            if (underDef->flag("visual.seatAnyWay")) {
                if (target != kNoEntity && target != under && reg.all_of<Footprint>(target)) {
                    const CellRect r = reg.get<Footprint>(target).rect();  // what it watches, unless a table is beside it
                    motionFace(m, static_cast<float>(r.minX) + static_cast<float>(r.sizeX) * 0.5f - v->x,
                               static_cast<float>(r.minY) + static_cast<float>(r.sizeY) * 0.5f - v->y);
                } else if (target != kNoEntity && reg.all_of<Position>(target)) {
                    motionFace(m, reg.get<Position>(target).x - v->x, reg.get<Position>(target).y - v->y);  // whom it plays for
                }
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
            } else if (job.type == JobType::TownChore) {
                const Dir8Step way = kMotionWays[static_cast<size_t>(job.progress) % std::size(kMotionWays)];  // where it chose to look
                tx = v->x + static_cast<float>(way.dx);
                ty = v->y + static_cast<float>(way.dy);
            } else if (job.cell.level == here.level && job.type != JobType::Wait) {
                tx = static_cast<float>(job.cell.x) + 0.5f;
                ty = static_cast<float>(job.cell.y) + 0.5f;
            }
            int castX = 0;
            int castY = 0;
            if (((ask.activity.valid() && defs_->get(ask.activity).flag("waterside")) || (job.type == JobType::Fish && job.site == kNoEntity)) && fishingWay(map_, here, castX, castY)) {
                const CellPos water{here.x + castX * 2, here.y + castY * 2, here.level};
                const float feet = map_.hasDeck(here) ? map_.deckHeight(here) : map_.heightAt(v->x, v->y, here.level);
                tx = v->x + static_cast<float>(castX);
                ty = v->y + static_cast<float>(castY);
                m.seatM = map_.waterSurface(water) - feet;
            }
            motionFace(m, tx - v->x, ty - v->y);
            float railHigh = 0.0f;
            const Dir8Step rail = ask.use == "Smoke" || ask.act == "LeanRail" ? jobs_->railBefore(here, railHigh) : Dir8Step{0, 0};
            const float size = bodyHeightM(entity) / motionBook_.bodyHeightM;
            if (std::any_of(motionBook_.motions.begin(), motionBook_.motions.end(), [&](const WorkMotion& w) { return w.main >= 0 && w.railFits(railHigh, size); })) {
                ask.rail = true;
                m.faceX = static_cast<float>(rail.dx);
                m.faceY = static_cast<float>(rail.dy);
                m.seatM = railHigh;
            } else if (const Dir8Step back = !ask.use.empty() ? jobs_->wallBehind(here) : Dir8Step{0, 0}; back.dx != 0 || back.dy != 0) {
                ask.wall = true;  // its back to it, smoking or not
                m.faceX = static_cast<float>(-back.dx);
                m.faceY = static_cast<float>(-back.dy);
            }
            if (party != nullptr) {
                m.faceX = party->faceX;
                m.faceY = party->faceY;
            }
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
        // Nothing in its hands and nobody to talk to: somebody far gone nods off where it sits.
        if (motion != nullptr && ask.seated && working && !ask.talking && job.type == JobType::Recreate && motion->tool.empty()) {
            if (const WorkMotion* felt = feels(entity, true); felt != nullptr) {
                motion = felt;
            }
        }
        if (motion != nullptr) {
            m.def = motion->def;
            if (patient && !motion->touches.empty() && target != kNoEntity && looksOf(target) != nullptr) {
                m.with = target;  // its hands go to this body, wherever and however big it lies
            }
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
            if (motion->rail == 1 && m.placed) {
                // Up to it: a fence stands in the middle of its cell.
                const float off = 1.5f - motion->aheadM * bodyHeightM(entity) / motionBook_.bodyHeightM;
                m.x = m.faceX != 0.0f ? static_cast<float>(here.x) + (m.faceX > 0.0f ? off : 1.0f - off) : m.x;
                m.y = m.faceY != 0.0f ? static_cast<float>(here.y) + (m.faceY > 0.0f ? off : 1.0f - off) : m.y;
            }
            if (motion->wall == 1 && m.placed) {
                // The back against it: the wall's face is the cell's edge.
                const float off = motion->backM * bodyHeightM(entity) / motionBook_.bodyHeightM;
                m.x = m.faceX != 0.0f ? static_cast<float>(here.x) + (m.faceX > 0.0f ? off : 1.0f - off) : m.x;
                m.y = m.faceY != 0.0f ? static_cast<float>(here.y) + (m.faceY > 0.0f ? off : 1.0f - off) : m.y;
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
