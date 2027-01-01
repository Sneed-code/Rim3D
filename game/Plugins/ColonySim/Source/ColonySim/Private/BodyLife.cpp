#include "ColonySim/BodyLife.h"

#include "ColonySim/Events.h"
#include "ColonySim/Grime.h"
#include "ColonySim/Map.h"
#include "ColonySim/Sim.h"
#include "ColonySim/Snapshot.h"
#include "ColonySim/Social.h"
#include "ColonySim/Temperature.h"
#include "ColonySim/Weather.h"

#include "BodyLifeMath.h"

#include <algorithm>
#include <cmath>

namespace colony {

namespace {

// A critically damped spring, exact for a target that stands still over the step, with a cap on how fast it turns.
void lifeSpring(float& at, float& rate, float want, float omega, float rateMax, float seconds) {
    const float off = at - want;
    const float decay = std::exp(-omega * seconds);
    const float b = rate + omega * off;
    float next = want + (off + b * seconds) * decay;
    float nextRate = (rate - omega * b * seconds) * decay;
    const float most = rateMax * seconds;
    if (std::fabs(next - at) > most) {
        next = at + std::copysign(most, next - at);
        nextRate = std::copysign(rateMax, next - at);
    }
    at = next;
    rate = nextRate;
}

}  // namespace

const char* lookWhyName(LookWhy why) {
    static constexpr const char* kNames[] = {"ahead", "view", "bang", "threat", "talk", "suspect", "body", "watcher", "passer", "company", "glance"};
    static_assert(sizeof(kNames) / sizeof(kNames[0]) == static_cast<size_t>(LookWhy::Count));
    return why < LookWhy::Count ? kNames[static_cast<size_t>(why)] : "?";
}

BodyLifeRules BodyLifeRules::read(const DefDatabase& defs) {
    BodyLifeRules r;
    const Def* def = defs.find("Rules", "BodyLife");
    if (def == nullptr) return r;
    const auto num = [&](const char* key, float& value) { value = static_cast<float>(def->number(key, value)); };
    num("look.yawMax", r.headYawMax);
    num("look.upMax", r.headUpMax);
    num("look.downMax", r.headDownMax);
    num("look.loseBehind", r.loseBehind);
    num("look.spring", r.headSpring);
    num("look.bangSpring", r.bangSpring);
    num("look.rateMax", r.headRateMax);
    num("look.thinkEvery", r.thinkEvery);
    num("look.passerM", r.passerM);
    num("look.passerBigM", r.passerBigM);
    num("look.passerAgain", r.passerAgain);
    num("look.bodyM", r.bodyM);
    num("look.threatM", r.threatM);
    num("look.talkAway", r.talkAway);
    r.glanceStandMin = static_cast<float>(def->numberAt("look.glanceStanding", 0, r.glanceStandMin));
    r.glanceStandMax = static_cast<float>(def->numberAt("look.glanceStanding", 1, r.glanceStandMax));
    r.glanceWalkMin = static_cast<float>(def->numberAt("look.glanceWalking", 0, r.glanceWalkMin));
    r.glanceWalkMax = static_cast<float>(def->numberAt("look.glanceWalking", 1, r.glanceWalkMax));
    num("bang.shotReachM", r.shotReachM);
    num("bang.blastReachM", r.blastReachM);
    num("bang.blastReachPerM", r.blastReachPerM);
    num("bang.crashReachM", r.crashReachM);
    num("bang.duck", r.duckDegrees);
    num("bang.duckHead", r.duckHead);
    num("bang.duckShoulders", r.duckShoulders);
    num("bang.fighter", r.duckFighter);
    num("bang.mine", r.duckMine);
    num("bang.nerveLoss", r.nerveLoss);
    num("bang.nerveSeconds", r.nerveSeconds);
    num("breath.up", r.effortUp);
    num("breath.down", r.effortDown);
    num("breath.rest", r.breathRest);
    num("breath.hard", r.breathHard);
    num("breath.degrees", r.breathDegrees);
    num("breath.shoulders", r.breathShoulders);
    num("breath.stoop", r.spentStoop);
    num("lean.slopeUp", r.slopeUp);
    num("lean.slopeDown", r.slopeDown);
    num("lean.slopeMost", r.slopeMost);
    num("lean.windFrom", r.windFrom);
    num("lean.windDegrees", r.windDegrees);
    num("lean.windMost", r.windMost);
    num("lean.loadFrom", r.loadFrom);
    num("lean.loadDegrees", r.loadDegrees);
    num("lean.seconds", r.leanSeconds);
    num("lean.aiming", r.aimShare);
    num("cold.shiver", r.shiverDegrees);
    num("cold.mostAtC", r.shiverAtC);
    num("tongue.pantAtC", r.pantAtC);
    num("tongue.pantFrom", r.pantFrom);
    num("tongue.pantHz", r.pantHz);
    r.swallowMin = static_cast<float>(def->numberAt("tongue.swallow", 0, r.swallowMin));
    r.swallowMax = static_cast<float>(def->numberAt("tongue.swallow", 1, r.swallowMax));
    r.lipMin = static_cast<float>(def->numberAt("tongue.lips", 0, r.lipMin));
    r.lipMax = static_cast<float>(def->numberAt("tongue.lips", 1, r.lipMax));
    num("tongue.lipSeconds", r.lipSeconds);
    r.groomMin = static_cast<float>(def->numberAt("tongue.groom", 0, r.groomMin));
    r.groomMax = static_cast<float>(def->numberAt("tongue.groom", 1, r.groomMax));
    num("tongue.groomSeconds", r.groomSeconds);
    num("tongue.groomStroke", r.groomStroke);
    num("eyes.yawMax", r.eyeYawMax);
    num("eyes.upMax", r.eyeUpMax);
    num("eyes.downMax", r.eyeDownMax);
    num("eyes.first", r.eyeFirst);
    num("eyes.jumpBase", r.eyeJumpBase);
    num("eyes.jumpPerDegree", r.eyeJumpPerDegree);
    num("eyes.follow", r.eyeFollow);
    num("eyes.awayDegrees", r.awayDegrees);
    num("eyes.idleDegrees", r.idleDegrees);
    num("eyes.handsDegrees", r.handsDegrees);
    num("eyes.blinkShut", r.blinkShut);
    num("eyes.blinkHeld", r.blinkHeld);
    num("eyes.blinkOpen", r.blinkOpen);
    num("eyes.blinkWithTurn", r.blinkWithTurn);
    num("eyes.blinkTurn", r.blinkTurn);
    num("eyes.blinkAiming", r.blinkAiming);
    num("eyes.lidDown", r.lidDown);
    num("eyes.lidUp", r.lidUp);
    num("eyes.lidFear", r.lidFear);
    num("eyes.fearSeconds", r.fearSeconds);
    num("eyes.foeTall", r.foeTall);
    num("eyes.squintAiming", r.squintAiming);
    num("eyes.squintSeconds", r.squintSeconds);
    num("eyes.hitWide", r.hitWide);
    num("eyes.hitSeconds", r.hitSeconds);
    num("eyes.hitAgain", r.hitAgain);
    const auto span = [&](const char* key, float& low, float& high) {
        low = static_cast<float>(def->numberAt(key, 0, low));
        high = std::max(low, static_cast<float>(def->numberAt(key, 1, high)));
    };
    span("eyes.blinkEvery", r.blinkMin, r.blinkMax);
    span("eyes.onFace", r.faceMin, r.faceMax);
    span("eyes.onSpot", r.restMin, r.restMax);
    span("eyes.awayEvery", r.awayMin, r.awayMax);
    span("eyes.awayFor", r.awayForMin, r.awayForMax);
    LookSocialRules& p = r.people;
    num("people.notice", p.notice);
    num("people.noticeWalking", p.noticeWalking);
    num("people.noticeBusy", p.noticeBusy);
    num("people.busyM", p.busyM);
    num("people.passBusy", p.passBusy);
    num("people.standOut", p.standOut);
    num("people.headFullM", p.headFullM);
    num("people.headNoneM", p.headNoneM);
    num("people.turn.talk", p.turnTalk);
    num("people.turn.most", p.turnMost);
    num("people.turn.behind", p.turnBehind);
    num("people.turn.spring", p.turnSpring);
    num("people.turn.vary", p.turnVary);
    num("people.turn.view", p.viewSpring);
    num("people.turn.tilt", p.tilt);
    num("people.turn.tiltMost", p.tiltMost);
    num("people.watch.m", p.watchM);
    num("people.watch.degrees", p.watchDegrees);
    num("people.watch.speed", p.watchSpeed);
    num("people.watch.busy", p.watchBusy);
    num("people.watch.bored", p.watchBored);
    num("people.watch.forget", p.watchForget);
    num("people.uneasy.from", p.uneasyFrom);
    num("people.uneasy.friend", p.uneasyFriend);
    num("people.uneasy.rival", p.uneasyRival);
    num("people.uneasy.over", p.uneasyOver);
    num("people.uneasy.nearM", p.uneasyNearM);
    num("people.uneasy.near", p.uneasyNear);
    num("people.companyM", p.companyM);
    num("people.company", p.company);
    num("people.companyWalking", p.companyWalking);
    num("people.nod.friend", p.nodFriend);
    num("people.nod.own", p.nodOwn);
    num("people.nod.stranger", p.nodStranger);
    num("people.nod.m", p.nodM);
    num("people.nod.degrees", p.nodDegrees);
    num("people.nod.seconds", p.nodSeconds);
    num("people.face.in", p.feelIn);
    num("people.face.out", p.feelOut);
    num("people.face.hold", p.feelHold);
    num("people.face.stays", p.feelStays);
    num("people.face.glance", p.feelGlance);
    num("people.face.love", p.love);
    num("people.face.warm", p.warm);
    num("people.face.warmOwn", p.warmOwn);
    num("people.face.curious", p.curious);
    num("people.face.dislike", p.dislike);
    num("people.face.afraid", p.afraid);
    num("people.face.disgust", p.disgust);
    num("people.face.concern", p.concern);
    num("people.face.uneasy", p.uneasy);
    num("people.face.likes", p.likes);
    num("people.face.bloodFrom", p.bloodFrom);
    num("people.face.bloodFull", p.bloodFull);
    num("people.face.hardened", p.hardened);
    span("people.turn.share", p.turnMin, p.turnMax);
    span("people.passSeconds", p.passMin, p.passMax);
    span("people.metSeconds", p.metMin, p.metMax);
    span("people.averseSeconds", p.averseMin, p.averseMax);
    span("people.lookBack", p.backMin, p.backMax);
    span("people.watch.notice", p.watchNoticeMin, p.watchNoticeMax);
    span("people.watch.look", p.watchLookMin, p.watchLookMax);
    span("people.watch.rest", p.watchRestMin, p.watchRestMax);
    span("people.watch.busyLook", p.watchBusyLookMin, p.watchBusyLookMax);
    span("people.watch.busyRest", p.watchBusyRestMin, p.watchBusyRestMax);
    span("people.watch.tire", p.watchTireMin, p.watchTireMax);
    span("people.companySeconds", p.companyMin, p.companyMax);
    span("people.face.after", p.feelAfterMin, p.feelAfterMax);
    p.headNoneM = std::max(p.headNoneM, p.headFullM + 0.1f);
    p.nodSeconds = std::max(0.1f, p.nodSeconds);
    p.uneasyOver = std::max(0.1f, p.uneasyOver);
    r.eyeYawMax = std::max(1.0f, r.eyeYawMax);
    r.eyeUpMax = std::max(1.0f, r.eyeUpMax);
    r.eyeDownMax = std::max(1.0f, r.eyeDownMax);
    r.blinkShut = std::max(0.02f, r.blinkShut);
    r.blinkOpen = std::max(0.02f, r.blinkOpen);
    num("ears.cross", r.earsCross);
    num("ears.afraid", r.earsAfraid);
    num("ears.sad", r.earsSad);
    num("ears.keen", r.earsKeen);
    num("ears.seconds", r.earSeconds);
    r.flickMin = static_cast<float>(def->numberAt("ears.flick", 0, r.flickMin));
    r.flickMax = static_cast<float>(def->numberAt("ears.flick", 1, r.flickMax));
    num("frill.cross", r.frillCross);
    num("frill.afraid", r.frillAfraid);
    num("frill.startled", r.frillStartled);
    num("frill.keen", r.frillKeen);
    num("frill.openSeconds", r.frillOpenSeconds);
    num("frill.foldSeconds", r.frillFoldSeconds);
    num("frill.quiver", r.frillQuiver);
    num("frill.quiverHz", r.frillQuiverHz);
    r.thinkEvery = std::max(0.05f, r.thinkEvery);
    r.headSpring = std::max(0.5f, r.headSpring);
    r.bangSpring = std::max(0.5f, r.bangSpring);
    r.nerveSeconds = std::max(0.1f, r.nerveSeconds);
    r.shiverAtC = std::max(0.1f, r.shiverAtC);
    r.pantAtC = std::max(0.1f, r.pantAtC);
    r.pantFrom = std::clamp(r.pantFrom, 0.0f, 0.9f);
    r.lipSeconds = std::max(0.2f, r.lipSeconds);
    r.groomStroke = std::max(0.2f, r.groomStroke);
    return r;
}

void BodyLife::clear() {
    states_.clear();
    told_.clear();
    bangs_.clear();
}

void BodyLife::bang(float x, float y, float z, float reachM, float strength, Entity by) {
    if (reachM > 0.0f && strength > 0.0f && bangs_.size() < 64) {
        bangs_.push_back(Bang{x, y, z, reachM, strength, by, 0.0f});
    }
}

void BodyLife::hear(const Event& event, const Snapshot& snap) {
    switch (event.type) {
        case EventType::ShotFired:
            bang(event.x, event.y, event.z, rules_.shotReachM, 0.7f, event.thing);
            break;
        case EventType::Explosion:
            bang(event.x, event.y, event.z, rules_.blastReachM + rules_.blastReachPerM * event.amount, 1.0f);
            break;
        case EventType::LightningStrike:
            bang(event.x, event.y, event.z, rules_.blastReachM + rules_.blastReachPerM * 2.0f, 1.0f);
            break;
        case EventType::BuildingWrecked: {
            if (event.action == PawnAction::Deconstruct) {
                break;  // taken down by a builder: nobody ducks
            }
            const ThingView* view = snap.find(event.thing);
            bang(static_cast<float>(event.cell.x) + 0.5f, static_cast<float>(event.cell.y) + 0.5f, view != nullptr ? view->z + 1.0f : event.z, rules_.crashReachM, 0.6f);
            break;
        }
        case EventType::PawnInjured:
        case EventType::PawnPartLost: {
            // The eyes snap shut and come open wide. Many wounds at once are one hit.
            const auto it = states_.find(event.thing);
            if (it != states_.end() && it->second.sinceHit > rules_.hitAgain) {
                it->second.sinceHit = 0.0f;
                it->second.blinkIn = 0.0f;
            }
            break;
        }
        default:
            break;
    }
}

bool BodyLife::eyesOnFoe(Entity id) const {
    const auto it = states_.find(id);
    return it != states_.end() && it->second.foe;
}

const BodyLifePose* BodyLife::poseOf(Entity id) const {
    const auto it = states_.find(id);
    return it != states_.end() ? &it->second.pose : nullptr;
}

LookWhy BodyLife::whyOf(Entity id) const {
    const auto it = states_.find(id);
    return it != states_.end() ? it->second.why : LookWhy::Ahead;
}

float BodyLife::effortOf(Entity id) const {
    const auto it = states_.find(id);
    return it != states_.end() ? it->second.effort : 0.0f;
}

float BodyLife::duckOf(Entity id) const {
    const auto it = states_.find(id);
    return it != states_.end() ? it->second.duck : 0.0f;
}

void BodyLife::choose(State& s, const BodyLifeBody& me, const ThingView& view, const Sim& sim, const Snapshot& snap, const std::vector<BodyLifeBody>& bodies) {
    if (const auto told = directed_.find(me.id); told != directed_.end()) {
        s.why = told->second.at != kNoEntity ? LookWhy::Talk : LookWhy::Ahead;
        s.at = told->second.at;
        s.hold = 1.0f;
        return;
    }
    // A bang keeps the head until its time is up; anything stronger than what it looks at now takes it.
    if (s.why == LookWhy::Bang && s.hold > 0.0f) return;
    if (s.why == LookWhy::Glance && s.at == kNoEntity && s.hold > 0.0f && view.talkWith != kNoEntity) return;
    const LookSocialRules& people = rules_.people;
    const bool sociable = lifeSociable(view);
    const bool busy = lifeBusy(view);
    const bool watched = beingWatched(s, me, view, sim, snap, bodies, busy);
    LookWhy best = LookWhy::Count;
    Entity who = kNoEntity;
    float weighed = 0.0f;  // of everybody it could give a short look
    Entity somebody = kNoEntity;
    float nearest = 1e9f;
    const auto offYaw = [&](float x, float y) { return std::fabs(lifeWrapDeg((std::atan2(y - me.y, x - me.x) - me.yaw) * kLifeDeg)); };
    const auto offer = [&](LookWhy why, Entity id, float distance) {
        if (why < best || (why == best && distance < nearest)) {
            best = why;
            who = id;
            nearest = distance;
        }
    };
    const float speed = std::hypot(me.vx, me.vy);
    for (const BodyLifeBody& other : bodies) {
        if (other.id == me.id) continue;
        const float d = std::hypot(other.x - me.x, other.y - me.y);
        if (d > std::max(rules_.threatM, rules_.passerBigM) || std::fabs(other.z - me.z) > 6.0f) continue;
        const ThingView* them = snap.find(other.id);
        if (them == nullptr || them->mount == me.id || view.mount == other.id) continue;
        const float round = offYaw(other.x, other.y);
        if (round > rules_.loseBehind) continue;
        if (view.talkWith != other.id && std::any_of(s.hidden.begin(), s.hidden.end(), [&](const Seen& e) { return e.who == other.id; })) continue;
        if (them->faction != view.faction && !them->ally && !them->dead && !them->downed && (them->fighting || them->id == view.fightTarget) && d < rules_.threatM) {
            offer(LookWhy::Threat, other.id, d);
            continue;
        }
        if (round > people.turnBehind) continue;  // nobody cranes their neck for anything less
        if (view.talkWith == other.id) {
            // Nobody stares through a whole talk: now and then the eyes go elsewhere.
            if (s.hold > 0.0f) {
                if (s.why == LookWhy::Talk || s.why > LookWhy::Suspect || s.why == LookWhy::Ahead) offer(LookWhy::Talk, other.id, d);
            } else if (s.why != LookWhy::Talk || s.rng.unit() >= rules_.talkAway) {
                offer(LookWhy::Talk, other.id, d);
            } else {
                s.glanceIn = 0.0f;
            }
            continue;
        }
        if (sociable && watched && s.watcher == other.id) {
            offer(LookWhy::Watcher, other.id, d);
            continue;
        }
        const bool here = !them->dead && !them->downed && !them->asleep;
        const bool seenLately = std::any_of(s.seen.begin(), s.seen.end(), [&](const Seen& e) { return e.who == other.id; });
        // Whoever goes by has had its look: no second one right after.
        if (sociable && !busy && here && d < people.companyM && round < 75.0f && !(seenLately && std::hypot(other.vx, other.vy) > 0.6f)) {
            // Whom its eyes would rest on with nothing else going on: near rather than far, those who talk, its partner.
            const float weight = (them->talkWith != kNoEntity ? 2.5f : 1.0f) * (view.partner == other.id ? 2.5f : 1.0f) / (1.0f + d);
            weighed += weight;
            if (s.rng.unit() * weighed < weight) somebody = other.id;
        }
        if (seenLately && (s.at != other.id || s.hold <= 0.0f || s.why == LookWhy::Company)) continue;
        if ((them->dead || them->downed) && them->lifeStage < 0 && d < rules_.bodyM) {
            offer(LookWhy::Body, other.id, d);
            continue;
        }
        const bool big = them->bodySize > 1.6f || them->mount != kNoEntity || them->riding != 0;
        const float closing = std::hypot(other.vx - me.vx, other.vy - me.vy);
        if (!sociable || !here) continue;
        // Coming nearer, or right by it: nobody looks after a back that is going away. Busy people only see what is close.
        const bool nearing = (other.x - me.x) * (other.vx - me.vx) + (other.y - me.y) * (other.vy - me.vy) < 0.0f || d < 1.8f;
        const float reach = busy && !big ? people.busyM : big ? rules_.passerBigM : rules_.passerM;
        if (closing > 0.6f && nearing && d < reach) offer(LookWhy::Passer, other.id, d);
        else if (s.back == other.id && s.backFor >= s.backAt) offer(LookWhy::Passer, other.id, d);  // somebody looks at it: it looks back
    }
    if (view.hasSuspect && best > LookWhy::Suspect) {
        best = LookWhy::Suspect;
        who = kNoEntity;
    }
    const bool letGo = s.hold <= 0.0f;
    if (letGo && s.why == LookWhy::Watcher) {
        // It has looked back at them long enough, for now: on with its own things, or anywhere else. In the end it doesn't care any more.
        s.watchRest = busy ? s.rng.range(people.watchBusyRestMin, people.watchBusyRestMax) : s.rng.range(people.watchRestMin, people.watchRestMax);
        if (s.watched > s.watchTire) {
            s.watchRest = people.watchBored * s.rng.range(0.7f, 1.3f);
            s.watchTire = s.watched + s.watchRest;
        }
        if (best == LookWhy::Watcher) best = LookWhy::Count;
        s.at = kNoEntity;
        avert(s, me, bodies, s.watcher, busy);
        if (best == LookWhy::Count) return;
    }
    if (best != LookWhy::Count && (letGo || best < s.why || s.why == LookWhy::Ahead)) {
        const ThingView* other = who != kNoEntity ? snap.find(who) : nullptr;
        const BodyLifeBody* them = who != kNoEntity ? lifeBody(bodies, who) : nullptr;
        if (other != nullptr && them != nullptr && best != LookWhy::Talk && !lifeSees(sim, me, view, *them, *other)) {
            s.hidden.push_back(Seen{who, 0.8f});  // a wall is in between
            return;
        }
        float share = 1.0f;
        if (best == LookWhy::Passer && other != nullptr) {
            // Not everybody looks every time. What stands out always gets its look, and a longer one.
            const PawnGrime* grime = sim.grime().of(who);
            const bool standsOut = view.partner == who || other->onFire || other->bodySize > 1.6f || other->mount != kNoEntity || (grime != nullptr && grime->blood > people.bloodFrom);
            const float chance = standsOut ? (busy ? 0.6f : 1.0f) : busy ? people.noticeBusy : speed > 0.4f ? people.noticeWalking : people.notice;
            if (s.rng.unit() >= chance) {
                s.seen.push_back(Seen{who, rules_.passerAgain * s.rng.range(0.4f, 0.8f)});
                return;
            }
            share = (standsOut ? people.standOut : 1.0f) * (busy ? people.passBusy : 1.0f);
        }
        if (s.why != best || s.at != who) {
            s.met = 0.0f;
            s.metFor = s.rng.range(people.metMin, people.metMax);
        }
        s.why = best;
        s.at = who;
        s.hold = best == LookWhy::Passer ? s.rng.range(people.passMin, people.passMax) * share : best == LookWhy::Body ? s.rng.range(1.1f, 2.6f) : s.rng.range(1.5f, 4.5f);
        if (best == LookWhy::Watcher) {
            s.hold = busy ? s.rng.range(people.watchBusyLookMin, people.watchBusyLookMax) : s.rng.range(people.watchLookMin, people.watchLookMax) * std::max(0.35f, 1.0f - s.watched / 40.0f);
        }
        if (them != nullptr && other != nullptr && (best == LookWhy::Passer || (best == LookWhy::Watcher && !s.nodded))) greet(s, me, view, sim, *them, *other);
        if (best == LookWhy::Suspect) {
            s.px = view.suspectX;
            s.py = view.suspectY;
            s.pz = me.z + 1.0f;
        }
        if (best == LookWhy::Passer || best == LookWhy::Body) s.seen.push_back(Seen{who, s.hold + rules_.passerAgain * (best == LookWhy::Body ? 2.0f : 1.0f)});
        return;
    }
    if (!letGo) return;
    s.why = LookWhy::Ahead;
    s.at = kNoEntity;
    if (s.glanceIn <= 0.0f) {
        const bool walking = speed > 0.4f;
        const float after = walking ? s.rng.range(rules_.glanceWalkMin, rules_.glanceWalkMax) : s.rng.range(rules_.glanceStandMin, rules_.glanceStandMax);
        const ThingView* other = somebody != kNoEntity && s.rng.unit() < (walking ? people.companyWalking : people.company) ? snap.find(somebody) : nullptr;
        const BodyLifeBody* them = other != nullptr ? lifeBody(bodies, somebody) : nullptr;
        if (them != nullptr && lifeSees(sim, me, view, *them, *other)) {
            s.why = LookWhy::Company;
            s.at = somebody;
            s.hold = s.rng.range(people.companyMin, people.companyMax);
            s.glanceIn = s.hold + after;
            s.met = 0.0f;
            s.metFor = s.rng.range(people.metMin, people.metMax);
            return;
        }
        s.why = LookWhy::Glance;
        s.gYaw = s.rng.range(12.0f, walking ? 32.0f : 48.0f) * (s.rng.unit() < 0.5 ? -1.0f : 1.0f);
        s.gPitch = s.rng.range(-9.0f, 7.0f);
        s.hold = s.rng.range(0.8f, walking ? 1.6f : 2.8f);
        s.glanceIn = s.hold + after;
    }
}

// The eyes go off somebody: a little to the other side and down, for a moment.
void BodyLife::avert(State& s, const BodyLifeBody& me, const std::vector<BodyLifeBody>& bodies, Entity from, bool busy) {
    s.at = kNoEntity;
    s.why = LookWhy::Ahead;
    s.hold = 0.0f;
    if (busy) return;  // back to the work
    const LookSocialRules& p = rules_.people;
    const BodyLifeBody* them = lifeBody(bodies, from);
    const float side = them != nullptr ? lifeWrapDeg((std::atan2(them->y - me.y, them->x - me.x) - me.yaw) * kLifeDeg) : 0.0f;
    const float away = std::fabs(side) < 8.0f ? (s.rng.unit() < 0.5f ? -1.0f : 1.0f) : side > 0.0f ? -1.0f : 1.0f;
    s.why = LookWhy::Glance;
    s.gYaw = std::clamp(0.35f * side + away * s.rng.range(12.0f, 30.0f), -60.0f, 60.0f);
    s.gPitch = s.rng.range(-14.0f, 2.0f);
    s.hold = s.rng.range(p.averseMin, p.averseMax);
    s.glanceIn = std::max(s.glanceIn, s.hold + 1.5f);
}

// A small nod to somebody it knows, now and then to anybody.
void BodyLife::greet(State& s, const BodyLifeBody& me, const ThingView& view, const Sim& sim, const BodyLifeBody& them, const ThingView& other) {
    const LookSocialRules& p = rules_.people;
    s.nodded = true;
    if (lifeBusy(view) || std::hypot(them.x - me.x, them.y - me.y) > p.nodM || other.asleep) return;
    const float opinion = sim.social().opinion(me.id, other.id);
    const bool own = other.faction == view.faction || other.ally;
    const float chance = opinion <= -p.likes ? 0.0f : sim.social().mates(me.id, other.id) || opinion >= p.likes ? p.nodFriend : own ? p.nodOwn : p.nodStranger;
    if (s.nodAt < 0.0f && s.rng.unit() < chance) s.nodAt = 0.0f;
}

void BodyLife::turnHead(State& s, const BodyLifeBody& me, const ThingView& view, const Snapshot& snap, const std::vector<BodyLifeBody>& bodies, float seconds) {
    float yaw = 0.0f;
    float pitch = 0.0f;
    const LookSocialRules& p = rules_.people;
    float omega = rules_.headSpring;
    // A look that isn't a fright: the head goes gently, and only part of the way.
    const bool fright = s.why == LookWhy::Threat || s.why == LookWhy::Bang || s.why == LookWhy::Suspect;
    const bool easy = !me.aiming && !me.hasView && !fright;
    s.toM = 0.0f;
    const auto aimAt = [&](float x, float y, float z) {
        const float dx = x - me.x;
        const float dy = y - me.y;
        const float flat = std::max(0.3f, std::hypot(dx, dy));
        s.toM = flat;
        yaw = lifeWrapDeg((std::atan2(dy, dx) - me.yaw) * kLifeDeg);
        pitch = std::atan2(z - (me.z + me.eyeM), flat) * kLifeDeg;
    };
    const auto told = directed_.find(me.id);
    const bool isTold = told != directed_.end();
    if (isTold) {
        s.why = told->second.at != kNoEntity ? LookWhy::Talk : LookWhy::Ahead;
        s.at = told->second.at;
        if (const BodyLifeBody* them = lifeBody(bodies, s.at); them != nullptr) {
            aimAt(them->x, them->y, them->z + them->eyeM);
            yaw = std::clamp(yaw, -rules_.loseBehind, rules_.loseBehind) * told->second.share;
            pitch *= told->second.share;
        }
    } else if (me.aiming) {
        s.why = LookWhy::Ahead;  // the head is down on the sights: the animation has it
        s.hold = 0.0f;
    } else if (me.hasView) {
        s.why = LookWhy::View;
        s.hold = 0.0f;
        omega = p.viewSpring;
        yaw = lifeWrapDeg((me.viewYaw - me.yaw) * kLifeDeg);
        pitch = me.viewPitch * kLifeDeg;
        // Looking back past its own shoulder it gives up and faces ahead, easing over the last stretch, so the head never
        // whips from one side to the other as the view goes round behind it.
        const float back = lifeEase((std::fabs(yaw) - rules_.loseBehind) / 30.0f);
        yaw *= 1.0f - back;
        pitch *= 1.0f - back;
    } else {
        switch (s.why) {
            case LookWhy::Glance:
                yaw = s.gYaw;
                pitch = s.gPitch;
                break;
            case LookWhy::Bang:
                omega = rules_.bangSpring;
                aimAt(s.px, s.py, s.pz);
                break;
            case LookWhy::Suspect:
                aimAt(s.px, s.py, s.pz);
                break;
            case LookWhy::Threat:
            case LookWhy::Talk:
            case LookWhy::Body:
            case LookWhy::Watcher:
            case LookWhy::Company:
            case LookWhy::Passer: {
                const BodyLifeBody* them = lifeBody(bodies, s.at);
                if (them == nullptr) {
                    s.hold = 0.0f;
                    break;
                }
                aimAt(them->x, them->y, them->z + (s.why == LookWhy::Body ? 0.2f : them->eyeM));
                if (std::fabs(yaw) > (easy ? p.turnBehind : rules_.loseBehind) + 8.0f) {
                    s.hold = 0.0f;
                    yaw = 0.0f;
                    pitch = 0.0f;
                }
                break;
            }
            default:
                break;
        }
    }
    // Licking its hand it looks at that, nodding along with the tongue.
    const float raised = lifeEase(s.groomShow);
    yaw *= 1.0f - raised;
    pitch += (-9.0f - 16.0f * s.pose.tongueHang - pitch) * raised;
    s.toYaw = yaw;
    s.toPitch = pitch;
    // Weapon up, the head belongs to the swing or the sights, but the eyes stay on the enemy through all of it (over a raised guard, a
    // wind-up, a reload); with nobody to fight, the player's own body looks where it aims.
    s.foe = false;
    if (me.aiming && !isTold) {
        const Entity whom = view.meleePhase != MeleePhase::Ready && view.meleeTarget != kNoEntity ? view.meleeTarget : view.fightTarget;
        const ThingView* them = whom != kNoEntity && whom != me.id ? snap.find(whom) : nullptr;
        if (them != nullptr) {
            const BodyLifeBody* drawn = lifeBody(bodies, whom);
            const float headYaw = yaw;
            const float headPitch = pitch;
            if (drawn != nullptr) {
                aimAt(drawn->x, drawn->y, drawn->z + drawn->eyeM * rules_.foeTall * (them->downed || them->dead ? 0.15f : 1.0f));
            } else {
                aimAt(them->x, them->y, them->z + std::clamp(them->bodySize, 0.3f, 2.5f));
            }
            s.foe = std::fabs(yaw) < rules_.loseBehind;
            s.toYaw = s.foe ? yaw : 0.0f;
            s.toPitch = s.foe ? pitch : 0.0f;
            yaw = headYaw;
            pitch = headPitch;
        } else if (me.hasView) {
            const float round = lifeWrapDeg((me.viewYaw - me.yaw) * kLifeDeg);
            if (std::fabs(round) < rules_.loseBehind) {
                s.foe = true;
                s.toYaw = round;
                s.toPitch = me.viewPitch * kLifeDeg;
            }
        }
    }
    // The eyes take small looks nearly by themselves; the further round it is, the more of the way the head goes.
    const float eyesTake = rules_.eyeFirst * rules_.eyeFirst;
    yaw *= yaw * yaw / (yaw * yaw + eyesTake);
    const bool tilts = easy && raised <= 0.0f;
    if (tilts) {
        // No two looks alike: each goes its own share of the way, at its own pace.
        if (s.why != s.turnWhy || s.at != s.turnAt || (s.why == LookWhy::Glance && s.gYaw != s.turnTo)) {
            s.turnWhy = s.why;
            s.turnAt = s.at;
            s.turnTo = s.gYaw;
            s.turnShare = s.headRng.range(p.turnMin, p.turnMax);
            s.turnPace = s.headRng.range(1.0f - p.turnVary, 1.0f + p.turnVary);
        }
        omega = p.turnSpring * s.turnPace;
        yaw *= s.why == LookWhy::Talk ? std::max(s.turnShare, p.turnTalk) : s.turnShare;
        pitch *= p.tilt;
    } else {
        pitch *= pitch * pitch / (pitch * pitch + eyesTake);
    }
    // Somebody further off gets the eyes alone, and so do people looked at from work: the head only does what the eyes can't reach.
    float headShare = 1.0f;
    if (s.why == LookWhy::Passer || s.why == LookWhy::Company || s.why == LookWhy::Watcher) {
        headShare = 1.0f - lifeEase((s.toM - p.headFullM) / (p.headNoneM - p.headFullM));
        if (s.why == LookWhy::Company) headShare *= 0.75f;
        if (lifeBusy(view)) headShare *= s.why == LookWhy::Watcher ? 0.6f : 0.15f;
    }
    s.headShare = headShare;
    const auto shared = [&](float head, float whole, float eyeMax) {
        const float rest = std::max(0.0f, std::fabs(whole) - 0.8f * eyeMax);
        const float most = std::max(std::fabs(head) * headShare, tilts ? rest : std::min(std::fabs(head), rest));
        return std::copysign(most, head);
    };
    yaw = shared(yaw, s.toYaw, rules_.eyeYawMax);
    pitch = shared(pitch, s.toPitch, pitch > 0.0f ? rules_.eyeUpMax : rules_.eyeDownMax);
    if (tilts) pitch = p.tiltMost * std::tanh(pitch / p.tiltMost);
    // A nod, a third of a second after it has seen who it is.
    if (s.nodAt >= 0.0f) {
        s.nodAt += seconds;
        const float through = (s.nodAt - 0.3f) / p.nodSeconds;
        if (through > 0.0f) pitch -= p.nodDegrees * std::sin(kLifePi * lifeClamp01(through));
        if (through >= 1.0f || me.aiming) s.nodAt = -1.0f;
    }
    // Soft at the ends, so a target going round doesn't stop the head dead.
    const float most = tilts ? p.turnMost : rules_.headYawMax;
    yaw = most * std::tanh(yaw / most * 1.05f);
    pitch = std::clamp(pitch, -rules_.headDownMax, rules_.headUpMax);
    lifeSpring(s.pose.headYaw, s.yawRate, yaw * s.on, omega, rules_.headRateMax, seconds);
    lifeSpring(s.pose.headPitch, s.pitchRate, pitch * s.on, omega, rules_.headRateMax, seconds);
}

float BodyLife::pantOf(Entity id) const {
    const auto it = states_.find(id);
    return it == states_.end() ? 0.0f : it->second.pant;
}

// The tongue: `over` is how many degrees over its comfort it stands in.
void BodyLife::moveTongue(State& s, const BodyLifeBody& me, const ThingView& view, bool out, float over, float speed, float seconds) {
    const bool talking = view.talkDef.valid() && view.talkSecondsLeft > 0;
    const bool eating = view.job == JobType::Ingest;
    const bool busy = out || talking || eating || me.aiming || view.fighting;
    // Panting: out of breath or hot, whichever is more; a talk, a meal or a fight at arm's length shuts the mouth.
    const float want = out || talking || eating ? 0.0f : std::max(lifeEase((s.effort - rules_.pantFrom) / (0.95f - rules_.pantFrom)), lifeClamp01(over / rules_.pantAtC));
    s.pant += (want - s.pant) * lifeFollow(seconds, want > s.pant ? 1.2f : talking || eating || out ? 0.25f : 2.5f);
    s.pantPhase = std::fmod(s.pantPhase + seconds * rules_.pantHz * (0.8f + 0.35f * s.pant), 1.0f);
    s.swallowIn -= seconds;
    if (s.swallowIn <= 0.0f) {
        s.swallowIn = s.rng.range(rules_.swallowMin, rules_.swallowMax);
        s.swallow = 0.7f;  // seconds, the shutting and opening in it
    }
    const float swallowed = s.swallow;
    s.swallow = std::max(0.0f, s.swallow - seconds);
    // While the mouth is shut: the tongue comes out again over the teeth of one side, not always the same.
    if (s.tongueLean == 0.0f || (swallowed > 0.35f && s.swallow <= 0.35f)) s.tongueLean = (s.rng.unit() < 0.5 ? -1.0f : 1.0f) * s.rng.range(0.40f, 0.75f);
    const float shut = lifeEase(std::min(s.swallow, 0.7f - s.swallow) / 0.25f);

    // The lips: now and then, and after a meal.
    s.lipIn -= seconds;
    if (s.ate && !eating) s.lipIn = std::min(s.lipIn, 0.5f);
    s.ate = eating;
    if (s.lipAt >= 0.0f) {
        s.lipAt += busy ? 3.0f * seconds : seconds;
        if (s.lipAt >= rules_.lipSeconds) s.lipAt = -1.0f;
    } else if (s.lipIn <= 0.0f && !busy && s.groomShow <= 0.0f && s.pant < 0.25f) {
        s.lipAt = 0.0f;
        s.lipIn = s.rng.unit() < 0.3 ? s.rng.range(1.6f, 3.0f) : s.rng.range(rules_.lipMin, rules_.lipMax);
    }

    // Grooming: standing about with nothing in the left hand and nothing going on.
    const bool idle = !busy && me.handFree && !me.mine && !view.drafted && !view.atWork && speed < 0.1f && s.pant < 0.15f && s.duck < 0.05f && s.why != LookWhy::Bang &&
        s.why != LookWhy::Threat;
    if (!idle) {
        s.groomLeft = 0.0f;
        s.groomIn = std::max(s.groomIn, 6.0f);
    } else if (s.groomLeft > 0.0f) {
        s.groomLeft -= seconds;
    } else {
        s.groomIn -= seconds;
        if (s.groomIn <= 0.0f && s.lipAt < 0.0f) {
            s.groomIn = s.rng.range(rules_.groomMin, rules_.groomMax);
            s.groomLeft = rules_.groomSeconds * s.rng.range(0.7f, 1.4f);
            s.strokePhase = 0.0f;
        }
    }
    s.groomShow = std::clamp(s.groomShow + (s.groomLeft > 0.0f ? seconds / 0.9f : -seconds / 0.6f), 0.0f, 1.0f);
    const float raised = lifeEase(s.groomShow);

    float reach = 0.0f;
    float hang = 0.0f;
    float up = 0.0f;
    float side = 0.0f;
    if (s.pant > 0.02f) {
        // Out over the lip first, then down: in and out a little with each quick breath.
        const float beat = 0.5f + 0.5f * std::sin(s.pantPhase * 2.0f * kLifePi);
        const float level = lifeClamp01(s.pant * 1.15f) * (1.0f - 0.20f * beat) * (1.0f - shut);
        reach = level < 0.5f ? 2.0f * level : 2.0f - 2.0f * level;
        hang = std::max(0.0f, 2.0f * level - 1.0f);
        side = hang * (s.tongueLean + 0.12f * std::sin(s.shiverPhase * 0.45f));
    }
    if (s.lipAt >= 0.0f) {
        // Out at one corner, over the upper lip to the other, and in.
        const float t = lifeClamp01(s.lipAt / rules_.lipSeconds);
        const float show = lifeEase(std::min(t, 1.0f - t) / 0.24f);
        const float high = lifeEase(std::min(t - 0.10f, 0.90f - t) / 0.22f);
        up = show * high;
        reach = std::max(reach * (1.0f - show), show * (1.0f - high));
        hang *= 1.0f - show;
        side = (2.0f * lifeEase((t - 0.12f) / 0.76f) - 1.0f) * show;
    }
    if (raised > 0.0f) {
        // Strokes along the back of the hand held under the mouth: down on to it, drawn up along it, and in. Once it is there.
        if (s.groomLeft > 0.35f && s.groomShow >= 1.0f) s.strokePhase += seconds / rules_.groomStroke;
        else if (s.strokePhase != std::floor(s.strokePhase)) s.strokePhase = std::min(std::ceil(s.strokePhase), s.strokePhase + 1.6f * seconds / rules_.groomStroke);
        const float t = s.strokePhase - std::floor(s.strokePhase);
        const float show = lifeEase(std::min(t / 0.25f, (1.0f - t) / 0.30f)) * raised;
        const float high = lifeEase((t - 0.25f) / 0.45f);
        const float level = show * (0.90f - 0.42f * high);
        up = 0.0f;
        reach = level < 0.5f ? 2.0f * level : 2.0f - 2.0f * level;
        hang = std::max(0.0f, 2.0f * level - 1.0f);
        side = 0.0f;
    }
    s.pose.tongueReach = reach * s.on;
    s.pose.tongueHang = hang * s.on;
    s.pose.tongueUp = up * s.on;
    s.pose.tongueSide = side * s.on;
    s.pose.groom = raised * s.on;
}

// The eyes: they jump, rest, and jump again, and hold on to what they look at while the head comes round after them.
void BodyLife::moveEyes(State& s, const BodyLifeBody& me, const ThingView& view, bool out, float speed, float seconds) {
    Rng& rng = s.eyeRng;
    const bool talk = s.why == LookWhy::Talk || s.why == LookWhy::Watcher;
    // Near enough to see a face, the eyes go over it: one eye, the other, the mouth.
    const bool onFace = talk || ((s.why == LookWhy::Passer || s.why == LookWhy::Company) && s.toM < 4.0f);
    const bool grooming = s.groomShow > 0.0f;
    const bool at = (s.why != LookWhy::Ahead && s.toM > 0.0f) || s.why == LookWhy::View || s.why == LookWhy::Glance || grooming || s.foe;
    const float headYaw = s.pose.headYaw + me.clipYaw;
    const float headPitch = s.pose.headPitch + me.clipPitch;

    // Which spot to rest on: the one eye, the other or the mouth of whoever it talks with; round about on anything else;
    // somewhere ahead when there is nothing, down at its hands while it works.
    s.restIn -= seconds;
    s.awayIn -= seconds;
    s.awayLeft -= seconds;
    if (s.why != s.eyeWhy) {
        if (talk) s.awayIn = rng.range(rules_.awayMin, rules_.awayMax);
        s.eyeWhy = s.why;
        s.restIn = 0.0f;
        s.awayLeft = 0.0f;
    }
    if (s.foe != s.eyeFoe) s.restIn = 0.0f;
    s.eyeFoe = s.foe;
    // A clip that swings the head right round takes the eyes along when they have nothing to hold on to.
    if (!at && std::fabs(s.restYaw - me.clipYaw) > (me.aiming ? 4.0f : rules_.eyeYawMax * 0.8f)) s.restIn = 0.0f;
    if (talk && s.awayIn <= 0.0f && s.awayLeft <= 0.0f) {
        s.awayLeft = rng.range(rules_.awayForMin, rules_.awayForMax);
        s.awayIn = s.awayLeft + rng.range(rules_.awayMin, rules_.awayMax);
        s.restIn = s.awayLeft;
        s.restYaw = rng.range(0.55f, 1.15f) * rules_.awayDegrees * (rng.unit() < 0.5 ? -1.0f : 1.0f);
        s.restPitch = rng.range(-0.6f, 0.35f) * rules_.awayDegrees;
    } else if (s.restIn <= 0.0f) {
        if (onFace) {
            s.restIn = rng.range(rules_.faceMin, rules_.faceMax);
            const float reach = std::max(s.toM, 0.5f);
            const float spot = rng.range(0.0f, 1.0f);
            s.restYaw = (spot < 0.4f ? -1.0f : spot < 0.8f ? 1.0f : 0.0f) * std::atan2(0.032f, reach) * kLifeDeg;
            s.restPitch = (spot < 0.8f ? 0.0f : -std::atan2(0.07f, reach) * kLifeDeg);
        } else {
            s.restIn = rng.range(rules_.restMin, rules_.restMax);
            const float wide = me.aiming ? 0.8f : at ? 2.2f : view.atWork ? 0.4f * rules_.idleDegrees : rules_.idleDegrees;
            // Two throws, so that most spots are near the middle.
            s.restYaw = wide * (rng.range(-0.5f, 0.5f) + rng.range(-0.5f, 0.5f));
            s.restPitch = 0.5f * wide * (rng.range(-0.5f, 0.5f) + rng.range(-0.5f, 0.5f));
            if (!at) {
                // Round where the head is going to be, not where it still is on its way back.
                s.restYaw += me.clipYaw;
                s.restPitch += me.clipPitch - (me.aiming ? 0.0f : view.atWork ? rules_.handsDegrees : speed > 0.4f ? 5.0f : 2.0f);
            }
        }
    }
    const float wantYaw = (at ? s.toYaw : 0.0f) + s.restYaw;
    const float wantPitch = (at ? s.toPitch : 0.0f) + s.restPitch;

    // There: with something that moves they follow smoothly; when it is too far off to follow, they jump.
    s.sinceBlink += seconds;
    if (s.jumpAt >= 1.0f) {
        const float off = std::hypot(wantYaw - s.gazeYaw, wantPitch - s.gazePitch);
        s.settled += seconds;
        if (off > 1.2f && s.settled > (off > 6.0f ? 0.06f : 0.15f)) {
            s.jumpYaw = s.gazeYaw;
            s.jumpPitch = s.gazePitch;
            s.jumpAt = 0.0f;
            s.jumpFor = rules_.eyeJumpBase + rules_.eyeJumpPerDegree * off;
            s.settled = 0.0f;
            if (off > rules_.blinkTurn && s.sinceBlink > 0.8f && !me.aiming && rng.unit() < static_cast<double>(rules_.blinkWithTurn)) s.blinkIn = 0.0f;
        } else if (off > 1e-4f) {
            const float step = std::min(1.0f, rules_.eyeFollow * seconds / off);
            s.gazeYaw += (wantYaw - s.gazeYaw) * step;
            s.gazePitch += (wantPitch - s.gazePitch) * step;
        }
    }
    if (s.jumpAt < 1.0f) {
        s.jumpAt = std::min(1.0f, s.jumpAt + seconds / std::max(s.jumpFor, 0.001f));
        const float share = lifeEase(s.jumpAt);
        s.gazeYaw = s.jumpYaw + (wantYaw - s.jumpYaw) * share;
        s.gazePitch = s.jumpPitch + (wantPitch - s.jumpPitch) * share;
    }

    // In the head, as far as an eye turns there: past that it waits at the corner for the head.
    float yaw = s.gazeYaw - headYaw;
    float pitch = s.gazePitch - headPitch;
    const float tall = pitch > 0.0f ? rules_.eyeUpMax : rules_.eyeDownMax;
    const float round = std::hypot(yaw / rules_.eyeYawMax, pitch / tall);
    if (round > 1.0f) {
        yaw /= round;
        pitch /= round;
    }
    s.pose.eyesOn = s.eyeOn;
    s.pose.eyeYaw = yaw * s.eyeOn;
    s.pose.eyePitch = pitch * s.eyeOn;
    const float close = at && s.awayLeft <= 0.0f && s.toM > 0.0f ? std::min(7.0f, std::atan2(0.032f, s.toM) * kLifeDeg) : 0.0f;
    s.verge += (close - s.verge) * lifeFollow(seconds, 0.12f);
    s.pose.eyeVerge = s.verge * s.eyeOn;

    // Blinks: every few seconds, with a big jump of the eyes, rarely over the sights; now and then two in a row.
    const float whole = rules_.blinkShut + rules_.blinkHeld + rules_.blinkOpen;
    s.blinkIn -= seconds / (me.aiming ? rules_.blinkAiming : 1.0f);
    float shut = 0.0f;
    if (s.blinkAt < 0.0f && s.blinkIn <= 0.0f && !out) {
        const bool again = s.sinceBlink > 1.0f && rng.unit() < 0.12;
        s.blinkAt = 0.0f;
        s.sinceBlink = 0.0f;
        s.blinkIn = whole + (again ? 0.08f : rng.range(rules_.blinkMin, rules_.blinkMax));
    }
    if (s.blinkAt >= 0.0f) {
        s.blinkAt += seconds;
        const float opening = s.blinkAt - rules_.blinkShut - rules_.blinkHeld;
        shut = opening > 0.0f ? 1.0f - lifeEase(opening / rules_.blinkOpen) : lifeEase(s.blinkAt / rules_.blinkShut);
        if (s.blinkAt >= whole) {
            s.blinkAt = -1.0f;
            shut = 0.0f;
        }
    }

    // Fear: a bang's fright, bad pain, an enemy at hand while it cannot fight back.
    s.fright *= 1.0f - lifeFollow(seconds, rules_.fearSeconds);
    const float fear = std::max({s.fright, lifeClamp01((view.pain - 0.25f) * 1.6f), s.why == LookWhy::Threat && !view.fighting && !view.drafted ? 0.7f : 0.0f});
    s.fear += (fear - s.fear) * lifeFollow(seconds, fear > s.fear ? 0.35f : 1.2f);
    s.pose.pupilFear = s.fear * s.eyeOn;

    // The upper lid goes with the eye.
    const float down = lifeClamp01(-s.pose.eyePitch / rules_.eyeDownMax) * rules_.lidDown;
    s.pose.lidShut = (down + (1.0f - down) * shut) * s.eyeOn;
    // Hit: once the blink is over they stand wide open for a moment. Over the sights they narrow.
    s.sinceHit += seconds;
    const float hit = rules_.hitWide * (1.0f - lifeEase((s.sinceHit - rules_.blinkShut - rules_.blinkHeld) / std::max(rules_.hitSeconds, 0.01f)));
    s.squint += ((me.sights && !out && hit <= 0.0f ? rules_.squintAiming : 0.0f) - s.squint) * lifeFollow(seconds, rules_.squintSeconds);
    s.pose.lidSquint = s.squint * s.eyeOn * (1.0f - shut);
    s.pose.lidWide = lifeClamp01(std::max(lifeClamp01(s.pose.eyePitch / rules_.eyeUpMax) * rules_.lidUp + s.pose.pupilFear * rules_.lidFear, hit * s.eyeOn) - s.pose.lidSquint) * (1.0f - shut);
}

float animalEarsFor(float browDown, float browUp, float frown, float sneer, float eyeWide, float mouthStretch) {
    const float cross = 0.95f * browDown + 0.5f * sneer;
    const float afraid = 1.7f * std::min(eyeWide, mouthStretch);
    const float sad = 0.9f * frown;
    const float back = std::max({cross, afraid, sad});
    return std::clamp(back > 0.12f ? back : -0.5f * browUp, -0.5f, 1.0f);
}

float animalFrillFor(float browDown, float browUp, float frown, float sneer, float eyeWide, float mouthStretch) {
    const float cross = 1.3f * browDown + 0.5f * sneer;
    const float afraid = 1.7f * std::min(eyeWide, mouthStretch);
    const float startled = 1.5f * std::min(eyeWide, browUp);
    const float open = std::max({cross, afraid, startled}) - 0.6f * frown;
    return open > 0.12f ? std::min(open, 1.0f) : 0.0f;
}

// The ears and the tail say how it feels, long before the muzzle does (docs/design/kin.md).
void BodyLife::moveEars(State& s, const BodyLifeBody& me, const ThingView& view, float seconds) {
    const bool still = view.dead || view.asleep || (view.downed && !view.downedAwake);
    const float low = !still && view.mood >= 0.0f ? lifeClamp01((30.0f - view.mood) / 15.0f) : 0.0f;
    const auto feels = [&](LookFeel feel) { return s.pose.feel[static_cast<size_t>(feel)]; };
    const float glad = still ? 0.0f : std::max(view.mood > 65.0f ? lifeClamp01((view.mood - 65.0f) / 20.0f) : 0.0f, std::max(feels(LookFeel::Warm), feels(LookFeel::Love)));
    const bool talking = view.talkDef.valid() && view.talkSecondsLeft > 0;
    const float cross = still ? 0.0f : std::max(me.angry, view.mentalBreak.valid() || view.socialFight ? 1.0f : std::max(talking && !view.talkOk ? 0.6f : 0.0f, 0.7f * feels(LookFeel::Dislike)));
    const float afraid = still ? 0.0f : std::max({me.hurt, s.duck, view.downedAwake ? 1.0f : 0.0f, lifeClamp01((view.pain - 0.25f) / 0.3f), feels(LookFeel::Afraid), 0.5f * feels(LookFeel::Uneasy)});
    const bool keen = !still && (s.why == LookWhy::Bang || s.why == LookWhy::Suspect || s.why == LookWhy::Passer || s.why == LookWhy::Watcher || s.why == LookWhy::Company || s.why == LookWhy::Glance || (talking && view.talkOk));
    float want = std::max({cross * rules_.earsCross, afraid * rules_.earsAfraid, low * rules_.earsSad});
    if (still) want = view.dead ? 0.5f : 0.3f;
    else if (want < 0.12f) want = keen ? rules_.earsKeen : 0.0f;
    s.ears += (want - s.ears) * lifeFollow(seconds, want > s.ears && s.duck > 0.1f ? 0.05f : rules_.earSeconds);

    // Now and then one ear flicks back and up again by itself.
    s.flickIn -= seconds;
    if (s.flickAt >= 0.0f) {
        s.flickAt += seconds;
        if (s.flickAt > 0.26f) s.flickAt = -1.0f;
    } else if (s.flickIn <= 0.0f) {
        s.flickIn = s.rng.unit() < 0.25 ? 0.3f : s.rng.range(rules_.flickMin, rules_.flickMax);
        s.flickLeft = s.rng.unit() < 0.5;
        s.flickAt = view.dead ? -1.0f : 0.0f;
    }
    const float flick = s.flickAt >= 0.0f ? 0.55f * std::sin(kLifePi * lifeClamp01(s.flickAt / 0.26f)) : 0.0f;
    s.pose.earLeft = std::min(1.0f, s.ears + (s.flickLeft ? flick : 0.0f));
    s.pose.earRight = std::min(1.0f, s.ears + (s.flickLeft ? 0.0f : flick));

    // A frill does the opposite of ears: it spreads to look bigger when cross, afraid or startled, stands a little out when
    // curious or talking, and folds flat when calm, sad or asleep. Half open it trembles.
    const float startled = !still && (s.why == LookWhy::Bang || s.why == LookWhy::Threat) ? 1.0f : 0.0f;
    float spread = std::max({cross * rules_.frillCross, afraid * rules_.frillAfraid, startled * rules_.frillStartled});
    if (spread < 0.12f) spread = keen ? rules_.frillKeen * (1.0f - low) : 0.0f;
    s.frill += (spread - s.frill) * lifeFollow(seconds, spread > s.frill ? rules_.frillOpenSeconds : rules_.frillFoldSeconds);
    s.quiverPhase = std::fmod(s.quiverPhase + seconds * rules_.frillQuiverHz, 97.0f);
    const float tremble = std::sin(2.0f * kLifePi * s.quiverPhase) * (0.6f + 0.4f * std::sin(2.0f * kLifePi * s.quiverPhase * 0.137f));
    s.pose.frill = still && s.frill < 0.02f ? 0.0f : lifeClamp01(s.frill + rules_.frillQuiver * 4.0f * s.frill * (1.0f - s.frill) * tremble);

    // A dog's tail wags when it is glad, most with company; a cat's lashes when it is cross. Both hang when low or afraid.
    const float wag = still || me.aiming ? 0.0f : me.cat ? 0.7f * cross : glad * (talking || s.why == LookWhy::Passer || s.why == LookWhy::Watcher || s.why == LookWhy::Company || s.why == LookWhy::Talk ? 1.0f : 0.35f) * (1.0f - cross);
    const float hang = still ? 0.0f : std::max(low * 0.7f, afraid);
    s.pose.tailWag += (wag - s.pose.tailWag) * lifeFollow(seconds, 0.5f);
    s.pose.tailLow += (hang - s.pose.tailLow) * lifeFollow(seconds, 0.35f);
}

void BodyLife::update(const Sim& sim, const Snapshot& snap, const std::vector<BodyLifeBody>& bodies, float seconds) {
    if (!(seconds > 0.0f)) return;
    seconds = std::min(seconds, 0.5f);
    for (auto it = states_.begin(); it != states_.end();) {
        it->second.unseen += seconds;
        it = it->second.unseen > 4.0f ? states_.erase(it) : std::next(it);
    }
    const Weather& weather = sim.weather();
    const WindDirection windTo = weather.windDirection();
    const float blowX = static_cast<float>(windTo.x);
    const float blowY = static_cast<float>(windTo.y);
    const float windMps = 6.0f * static_cast<float>(weather.windStrength());  // 6 m/s at strength 1, as it is drawn (weather.md)
    for (const BodyLifeBody& me : bodies) {
        const ThingView* found = snap.find(me.id);
        if (found == nullptr) continue;
        const ThingView& view = *found;
        auto [it, isNew] = states_.try_emplace(me.id);
        State& s = it->second;
        if (isNew) {
            s.rng = Rng(static_cast<uint64_t>(me.id) * 2654435761u + 17u, 77);
            s.think = s.rng.range(0.0f, rules_.thinkEvery);
            s.glanceIn = s.rng.range(0.5f, rules_.glanceStandMax);
            s.breathPhase = s.rng.range(0.0f, 1.0f);
            s.pantPhase = s.breathPhase;
            s.swallowIn = s.rng.range(rules_.swallowMin, rules_.swallowMax);
            s.lipIn = s.rng.range(3.0f, rules_.lipMax);
            s.flickIn = s.rng.range(1.0f, rules_.flickMax);
            s.groomIn = s.rng.range(10.0f, rules_.groomMax);
            s.headRng = Rng(static_cast<uint64_t>(me.id) * 2654435761u + 133u, 79);
            s.eyeRng = Rng(static_cast<uint64_t>(me.id) * 2654435761u + 91u, 78);
            s.blinkIn = s.eyeRng.range(0.2f, rules_.blinkMax);
            s.expressive = s.eyeRng.range(0.65f, 1.1f);
        }
        s.unseen = 0.0f;
        const bool out = me.off || view.dead || view.downed || view.asleep;
        s.on += ((out ? 0.0f : 1.0f) - s.on) * lifeFollow(seconds, out ? 0.08f : 0.35f);
        const float speed = std::hypot(me.vx, me.vy);

        // Bangs heard since the last frame.
        s.nerve += (1.0f - s.nerve) * lifeFollow(seconds, rules_.nerveSeconds);
        for (const Bang& b : bangs_) {
            if (b.age > 0.0f || b.by == me.id) continue;
            const float d = std::sqrt((b.x - me.x) * (b.x - me.x) + (b.y - me.y) * (b.y - me.y) + (b.z - me.z) * (b.z - me.z));
            const float share = b.strength * (1.0f - d / b.reach);
            if (share <= 0.03f || out) continue;
            s.fright = std::max(s.fright, lifeClamp01(1.6f * share * s.nerve) * (view.fighting || view.drafted ? 0.4f : 1.0f));
            const float jump = share * s.nerve * (me.mine ? rules_.duckMine : view.fighting || view.drafted ? rules_.duckFighter : 1.0f);
            if (jump > s.duckWant) {
                s.duckWant = jump;
                s.duckHold = 0.12f + 0.4f * jump;
            }
            // Used to the noise they stop looking too; a fighter keeps its eyes on its own fight.
            if (!view.fighting && s.rng.unit() < 0.25 + s.nerve) {
                s.why = LookWhy::Bang;
                s.at = kNoEntity;
                s.px = b.x;
                s.py = b.y;
                s.pz = b.z;
                s.hold = s.rng.range(1.0f, 2.4f);
            }
            s.nerve *= 1.0f - rules_.nerveLoss;
        }
        s.duckHold -= seconds;
        if (s.duckHold <= 0.0f) s.duckWant = 0.0f;
        s.duck += (s.duckWant - s.duck) * lifeFollow(seconds, s.duckWant > s.duck ? 0.06f : 0.32f);

        // Looking.
        s.hold -= seconds;
        s.glanceIn -= seconds;
        for (Seen& e : s.seen) e.left -= seconds;
        for (Seen& e : s.hidden) e.left -= seconds;
        s.hidden.erase(std::remove_if(s.hidden.begin(), s.hidden.end(), [](const Seen& e) { return e.left <= 0.0f; }), s.hidden.end());
        s.seen.erase(std::remove_if(s.seen.begin(), s.seen.end(), [](const Seen& e) { return e.left <= 0.0f; }), s.seen.end());
        s.think -= seconds;
        s.sinceThink += seconds;
        meetEyes(s, me, view, sim, snap, bodies, seconds);
        if (s.think <= 0.0f && !out && !me.aiming && !me.hasView) {
            s.think = rules_.thinkEvery * s.rng.range(0.8f, 1.2f);
            choose(s, me, view, sim, snap, bodies);
            s.sinceThink = 0.0f;
        }
        turnHead(s, me, view, snap, bodies, seconds);
        const bool eyesOut = (me.off && !me.eyesFree) || view.dead || view.downed || view.asleep;
        moveFace(s, me, view, sim, snap, bodies, eyesOut, seconds);

        // Out of breath: hard running and work build it up, blood loss and pain keep it there.
        float want = view.sprinting ? 1.0f : speed > 2.6f ? 0.5f : speed > 0.3f ? 0.12f : view.atWork ? 0.3f : 0.0f;
        want = std::max({want, view.breathing ? 0.95f : 0.0f, view.stamina < 1.0f ? (1.0f - view.stamina) * 0.9f : 0.0f, view.pain * 0.55f, view.bloodLoss * 0.8f});
        want = lifeClamp01(want);
        s.effort += (want - s.effort) * lifeFollow(seconds, want > s.effort ? rules_.effortUp : rules_.effortDown);
        const float hard = lifeEase((s.effort - 0.15f) / 0.75f);
        s.breathPhase = std::fmod(s.breathPhase + seconds * (rules_.breathRest + (rules_.breathHard - rules_.breathRest) * s.effort), 1.0f);
        // In for the first two fifths, out for the rest.
        const float p = s.breathPhase;
        const float chest = p < 0.4f ? lifeEase(p / 0.4f) : 1.0f - lifeEase((p - 0.4f) / 0.6f);

        // Leaning.
        const float fx = std::cos(me.yaw);
        const float fy = std::sin(me.yaw);
        const float ease = lifeFollow(seconds, rules_.leanSeconds);
        float slopeWant = 0.0f;
        const Map& map = sim.map();
        const CellPos cell{static_cast<int>(std::floor(me.x)), static_cast<int>(std::floor(me.y)), view.level};
        const bool onMap = map.inBounds(cell);
        if (speed > 0.3f && onMap && (view.level == 0 || view.level == Map::kDeepLevel) && !view.outside) {
            const float ux = me.vx / speed;
            const float uy = me.vy / speed;
            const auto inside = [&](float x, float y) { return map.inBounds(CellPos{static_cast<int>(std::floor(x)), static_cast<int>(std::floor(y)), 0}); };
            if (inside(me.x + ux * 0.6f, me.y + uy * 0.6f) && inside(me.x - ux * 0.6f, me.y - uy * 0.6f)) {
                const float rise = map.heightAt(me.x + ux * 0.6f, me.y + uy * 0.6f, view.level) - map.heightAt(me.x - ux * 0.6f, me.y - uy * 0.6f, view.level);
                const float grade = std::atan2(rise, 1.2f) * kLifeDeg;
                const float facing = ux * fx + uy * fy;  // walking backwards up a slope leans the other way
                slopeWant = std::clamp(grade * (grade > 0.0f ? rules_.slopeUp : rules_.slopeDown), -rules_.slopeMost * 0.5f, rules_.slopeMost) * facing * lifeClamp01(speed / 1.4f);
            }
        }
        s.slope += (slopeWant - s.slope) * ease;
        const bool open = onMap ? weather.outdoors(cell) : true;
        const float push = open ? std::min(std::max(0.0f, windMps - rules_.windFrom) * rules_.windDegrees, rules_.windMost) : 0.0f;
        const float head = -(blowX * fx + blowY * fy);    // 1: straight in its face
        const float across = -(blowX * -fy + blowY * fx);  // 1: from its right
        s.wind += (push * (head > 0.0f ? head : head * 0.4f) - s.wind) * ease;
        s.windSide += (push * 0.5f * across - s.windSide) * ease;
        const float loadShare = view.capacityKg > 0.0f ? view.loadKg / view.capacityKg : 0.0f;
        s.load += (rules_.loadDegrees * lifeClamp01((loadShare - rules_.loadFrom) / std::max(0.05f, 1.0f - rules_.loadFrom)) - s.load) * ease;

        // Cold: under its comfort outdoors.
        float coldWant = 0.0f;
        float low = 0.0f;
        float high = 0.0f;
        if (open && view.lifeStage < 0 && sim.temperature().comfortRange(me.id, low, high)) coldWant = lifeClamp01((low - snap.outdoorTemperature) / rules_.shiverAtC);
        s.cold += (coldWant - s.cold) * lifeFollow(seconds, 3.0f);
        s.shiverPhase = std::fmod(s.shiverPhase + seconds, 1000.0f);
        // It comes in fits: a second or two of shaking, then a pause.
        const float fit = lifeEase(std::sin(s.shiverPhase * 1.7f) * 0.9f + 0.35f);

        if (me.tongue) {
            // Hot: over its comfort where it stands, a room's own warmth under a roof.
            float over = 0.0f;
            if (view.lifeStage < 0 && sim.temperature().comfortRange(me.id, low, high)) {
                over = (open || !onMap ? snap.outdoorTemperature : sim.temperature().roomTemperature(sim.rooms().roomAtLast(cell))) - high;
            }
            moveTongue(s, me, view, out, over, speed, seconds);
            moveEars(s, me, view, seconds);
        }

        s.eyeOn += ((eyesOut ? 0.0f : 1.0f) - s.eyeOn) * lifeFollow(seconds, eyesOut ? 0.08f : 0.35f);
        moveEyes(s, me, view, eyesOut, speed, seconds);

        // Somebody on its back: the two backs lie against each other as they were fitted (pawn-carry.md), so this one may not
        // round, twist or heave under the other. The lean for the weight is the carry's own bend.
        const bool carries = view.carryingPawn != kNoEntity;
        s.braced += ((carries ? 1.0f : 0.0f) - s.braced) * lifeFollow(seconds, carries ? 0.12f : 0.35f);
        const float free = 1.0f - s.braced;

        const float body = s.on * (me.aiming ? rules_.aimShare : 1.0f);
        const float standing = 1.0f - lifeClamp01(speed / 1.0f);
        const float duckShow = s.duck * s.on;
        // A panting animal's chest goes with its quick breaths, not with a person's deep ones.
        const float quick = s.pant * (0.5f + 0.5f * std::sin(s.pantPhase * 2.0f * kLifePi)) * 0.4f;
        s.pose.breath = rules_.breathDegrees * (hard * chest * (1.0f - 0.6f * s.pant) + quick) * body * free;
        s.pose.shoulders = (rules_.breathShoulders * hard * chest * free + 4.0f * s.cold) * body + rules_.duckShoulders * duckShow;
        s.pose.lean = (s.slope + s.wind + s.load * free + 4.0f * s.cold + (me.mine ? 0.5f : 1.0f) * rules_.spentStoop * lifeEase((s.effort - 0.55f) / 0.4f) * standing) * body +
            rules_.duckDegrees * duckShow;
        s.pose.duck = rules_.duckDegrees * duckShow;
        s.pose.leanSide = s.windSide * body;
        s.pose.shiver = rules_.shiverDegrees * s.cold * fit * std::sin(s.shiverPhase * 2.0f * kLifePi * 9.0f) * body * free;
        s.pose.braced = s.braced;
    }
    for (Bang& b : bangs_) b.age += seconds;
    bangs_.erase(std::remove_if(bangs_.begin(), bangs_.end(), [](const Bang& b) { return b.age > 0.0f; }), bangs_.end());
}

}  // namespace colony
