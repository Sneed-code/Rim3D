#include "ColonySim/BodyLife.h"

#include "ColonySim/Colonist.h"
#include "ColonySim/CorpseStage.h"
#include "ColonySim/Cover.h"
#include "ColonySim/Grime.h"
#include "ColonySim/Map.h"
#include "ColonySim/Sim.h"
#include "ColonySim/Snapshot.h"
#include "ColonySim/Social.h"

#include "BodyLifeMath.h"

#include <algorithm>
#include <cmath>

// Who looks at whom, and what the face makes of it (docs/design/looks-between-people.md). The head and the eyes themselves are
// moved in BodyLife.cpp.

namespace colony {

namespace {

bool lookTrait(const Sim& sim, Entity pawn, const char* trait) {
    const Colonist* person = sim.colonistOf(pawn);
    if (person == nullptr) return false;
    return std::any_of(person->traits.begin(), person->traits.end(), [&](const TraitRecord& t) { return t.def == trait; });
}

float lookBlood(const Sim& sim, Entity pawn) {
    const PawnGrime* grime = sim.grime().of(pawn);
    return grime != nullptr ? grime->blood : 0.0f;
}

// One of them stands against the other, whether they are at it yet or not. Visitors and prisoners are nobody's enemies.
bool lookFoes(const Sim& sim, Entity a, Entity b) {
    const Sim::KillSide mine = sim.killSideOf(a);
    const Sim::KillSide theirs = sim.killSideOf(b);
    return (mine == Sim::KillSide::Enemy && theirs == Sim::KillSide::Friendly) || (mine == Sim::KillSide::Friendly && theirs == Sim::KillSide::Enemy);
}

float& lookWant(float (&want)[kLookFeels], LookFeel feel) { return want[static_cast<size_t>(feel)]; }

}  // namespace

const char* lookFeelName(LookFeel feel) {
    static constexpr const char* kNames[] = {"warm", "love", "curious", "uneasy", "dislike", "afraid", "disgust", "concern"};
    static_assert(sizeof(kNames) / sizeof(kNames[0]) == static_cast<size_t>(LookFeel::Count));
    return feel < LookFeel::Count ? kNames[static_cast<size_t>(feel)] : "nothing";
}

bool lifeSociable(const ThingView& view) {
    return !view.fighting && !view.fleeing && !view.sheltering && !view.terror.on && !view.cowering && !view.mentalBreak.valid() && !view.socialFight && !view.lovin &&
           !view.hasSuspect && !(view.stance == Stance::Crouching && !view.atWork) && view.stance != Stance::Prone;
}

bool lifeBusy(const ThingView& view) { return view.atWork || view.drafted || view.carryingPawn != kNoEntity; }

bool lifeSees(const Sim& sim, const BodyLifeBody& me, const ThingView& view, const BodyLifeBody& them, const ThingView& other) {
    // Out past the map's edge there is nothing in the way; from one floor to another they don't look.
    const Map& map = sim.map();
    const auto cell = [&](const BodyLifeBody& b, int level) { return CellPos{static_cast<int>(std::floor(b.x)), static_cast<int>(std::floor(b.y)), level}; };
    if (!map.inBounds(cell(me, view.level)) || !map.inBounds(cell(them, other.level))) return true;
    if (view.level != other.level) return false;
    Viewpoint from;
    from.x = me.x;
    from.y = me.y;
    from.level = view.level;
    from.lift = std::max(0.0f, me.z - view.z);
    from.side = view.faction;
    Viewpoint to = from;
    to.x = them.x;
    to.y = them.y;
    to.lift = std::max(0.0f, them.z - other.z);
    return map.cover().lineOfSight(from, to);
}

bool BodyLife::looksAt(const BodyLifeBody& who, const ThingView& view, const BodyLifeBody& at) const {
    if (view.dead || view.downed || view.asleep) return false;
    if (!who.hasView) {
        const auto it = states_.find(who.id);
        return it != states_.end() && it->second.at == at.id && it->second.hold > 0.0f;
    }
    // The player: where the view goes, with the half metre a camera over the shoulder is off.
    const float dx = at.x - who.x;
    const float dy = at.y - who.y;
    const float off = std::fabs(lifeWrapDeg((std::atan2(dy, dx) - who.viewYaw) * kLifeDeg));
    return off < rules_.people.watchDegrees + std::atan2(0.5f, std::max(0.3f, std::hypot(dx, dy))) * kLifeDeg;
}

bool BodyLife::beingWatched(State& s, const BodyLifeBody& me, const ThingView& view, const Sim& sim, const Snapshot& snap, const std::vector<BodyLifeBody>& bodies, bool busy) {
    const LookSocialRules& p = rules_.people;
    const float passed = s.sinceThink;
    // Only the player can stand and stare: the others' looks are short, and answered by a short one (`back`).
    const BodyLifeBody* by = nullptr;
    const BodyLifeBody* looker = nullptr;
    float nearest = p.watchM;
    float nearestLook = p.companyM;
    for (const BodyLifeBody& other : bodies) {
        if (other.id == me.id) continue;
        const float d = std::hypot(other.x - me.x, other.y - me.y);
        if (d > p.companyM || std::fabs(other.z - me.z) > 3.0f) continue;
        const ThingView* them = snap.find(other.id);
        if (them == nullptr || them->id == view.talkWith || !looksAt(other, *them, me)) continue;
        if (other.hasView) {
            if (d < nearest && std::hypot(other.vx, other.vy) < p.watchSpeed && lifeSees(sim, me, view, other, *them)) {
                nearest = d;
                by = &other;
            }
        } else if (d < nearestLook) {
            nearestLook = d;
            looker = &other;
        }
    }
    s.watchRest -= passed;
    if (by != nullptr) {
        if (s.watcher != by->id) {
            s.watcher = by->id;
            s.watched = 0.0f;
            s.watchRest = 0.0f;
            s.nodded = false;
            s.watchNotice = s.rng.range(p.watchNoticeMin, p.watchNoticeMax) * (busy ? p.watchBusy : 1.0f) * (0.6f + 0.8f * nearest / p.watchM);
            s.watchTire = s.rng.range(p.watchTireMin, p.watchTireMax);
        }
        s.watched += passed;
        s.watchGone = 0.0f;
    } else if (s.watcher != kNoEntity) {
        s.watchGone += passed;
        if (s.why == LookWhy::Watcher && s.watchGone > 0.7f) s.hold = std::min(s.hold, 0.4f);  // they turned away
        if (s.watchGone > p.watchForget) s.watcher = kNoEntity;
    }
    // Somebody else's eyes on it: it looks back, once.
    const Entity was = s.back;
    s.back = looker != nullptr ? looker->id : kNoEntity;
    if (s.back == kNoEntity || s.back != was) {
        s.backFor = 0.0f;
        s.backAt = s.rng.range(p.backMin, p.backMax) * (busy ? 3.0f : 1.0f);
    } else {
        s.backFor += passed;
    }
    return by != nullptr && s.watched >= s.watchNotice && s.watchRest <= 0.0f;
}

void BodyLife::meetEyes(State& s, const BodyLifeBody& me, const ThingView& view, const Sim& sim, const Snapshot& snap, const std::vector<BodyLifeBody>& bodies, float seconds) {
    if ((s.why != LookWhy::Passer && s.why != LookWhy::Company) || s.at == kNoEntity || s.hold <= 0.0f) return;
    const BodyLifeBody* them = lifeBody(bodies, s.at);
    const ThingView* other = them != nullptr ? snap.find(s.at) : nullptr;
    if (other == nullptr || !looksAt(*them, *other, me)) return;
    const bool first = s.met <= 0.0f;
    s.met += seconds;
    const bool close = s.feelAt == s.at && (s.feelWant[static_cast<size_t>(LookFeel::Love)] > 0.0f || s.feelWant[static_cast<size_t>(LookFeel::Warm)] > rules_.people.warmOwn * 2.0f);
    if (close) {
        if (first) s.hold = std::max(s.hold, 1.2f);
    } else if (s.met > s.metFor && !(other->weapon.valid() && lookFoes(sim, me.id, other->id))) {
        avert(s, me, bodies, s.at, lifeBusy(view));
    }
}

void BodyLife::feelFor(State& s, const BodyLifeBody& me, const ThingView& view, const Sim& sim, const BodyLifeBody& them, const ThingView& other) const {
    const LookSocialRules& p = rules_.people;
    float (&want)[kLookFeels] = s.feelWant;
    std::fill(std::begin(want), std::end(want), 0.0f);
    const float blood = lifeEase((lookBlood(sim, other.id) - p.bloodFrom) / std::max(0.05f, p.bloodFull - p.bloodFrom));
    const bool cruel = lookTrait(sim, me.id, "Psychopath");
    const bool thirsty = lookTrait(sim, me.id, "Bloodlust");
    const float thin = view.drafted || cruel || thirsty || lookBlood(sim, me.id) > p.bloodFrom ? p.hardened : 1.0f;
    const bool foes = lookFoes(sim, me.id, other.id);
    const bool own = other.faction == view.faction || other.ally || view.ally;
    if (other.dead) {
        if (other.corpseStage == CorpseStage::Rotting) lookWant(want, LookFeel::Disgust) = p.disgust * std::max(thin, 0.5f);
        else if (own && !foes && !cruel) lookWant(want, LookFeel::Concern) = p.concern;
        else lookWant(want, LookFeel::Disgust) = 0.4f * p.disgust * thin;
        return;
    }
    if (foes) {
        // Armed and ready it glares; anybody else is afraid.
        lookWant(want, view.drafted || thirsty ? LookFeel::Dislike : LookFeel::Afraid) = other.downed || other.prisoner ? 0.3f * p.afraid : p.afraid;
        return;
    }
    if (other.onFire) {
        lookWant(want, LookFeel::Afraid) = p.afraid * std::max(thin, 0.5f);
        return;
    }
    const float opinion = sim.social().opinion(me.id, other.id);
    const bool mates = sim.social().mates(me.id, other.id);
    const bool rival = !mates && opinion <= -p.likes;
    const bool hurt = other.downed || other.bloodLoss > 0.12f || other.pain > 0.3f;
    float calm = 1.0f;  // what is left for an ordinary greeting
    if (hurt && !cruel && !rival && (own || opinion > 0.0f)) {
        const float how = p.concern * (mates || opinion >= p.likes ? 1.0f : 0.65f) * (other.downed ? 1.0f : std::clamp(other.bloodLoss * 2.0f + other.pain, 0.45f, 1.0f));
        lookWant(want, LookFeel::Concern) = how;
        calm = 1.0f - how;
    } else if (blood > 0.0f) {
        // Not its own blood. Somebody they know well frightens them less.
        const bool knows = mates || opinion >= p.likes;
        lookWant(want, LookFeel::Disgust) = p.disgust * blood * thin * (knows ? 0.5f : 1.0f);
        if (!knows) lookWant(want, LookFeel::Afraid) = (other.weapon.valid() ? 0.5f : 0.25f) * p.afraid * blood * thin;
        calm = 1.0f - blood * (knows ? 0.5f : 0.9f) * (thin < 1.0f ? 0.5f : 1.0f);
    }
    if (them.sights && view.drafted == false) {
        lookWant(want, LookFeel::Afraid) = std::max(lookWant(want, LookFeel::Afraid), 0.7f * p.afraid * std::max(thin, 0.5f));  // a gun pointed at it
        calm = 0.0f;
    }
    // A black mood smiles little, and pain less.
    const float spirits = (view.mood >= 0.0f && view.mood < 25.0f ? 0.35f : view.mood > 70.0f ? 1.15f : 1.0f) * (view.pain > 0.4f ? 0.4f : 1.0f);
    if (mates) lookWant(want, LookFeel::Love) = p.love * calm * spirits;
    else if (opinion >= p.likes) lookWant(want, LookFeel::Warm) = p.warm * calm * spirits;
    else if (rival) lookWant(want, LookFeel::Dislike) = p.dislike * calm;
    else if (view.prisoner && !other.prisoner) lookWant(want, LookFeel::Uneasy) = 0.45f * p.uneasy * calm;
    else if (own) lookWant(want, LookFeel::Warm) = p.warmOwn * calm * spirits * (lookTrait(sim, me.id, "Kind") ? 1.8f : 1.0f) * (1.0f + 0.05f * std::max(opinion, 0.0f));
    else lookWant(want, LookFeel::Curious) = p.curious * calm;
    if (s.why == LookWhy::Watcher) {
        const float from = mates ? 1e6f : opinion >= p.likes ? p.uneasyFriend : rival ? p.uneasyRival : p.uneasyFrom;
        const bool close = std::hypot(them.x - me.x, them.y - me.y) < p.uneasyNearM;
        const float uneasy = lifeEase((s.watched * (close ? p.uneasyNear : 1.0f) - from) / p.uneasyOver);
        lookWant(want, LookFeel::Uneasy) = std::max(lookWant(want, LookFeel::Uneasy), p.uneasy * uneasy);
        for (const LookFeel less : {LookFeel::Warm, LookFeel::Curious}) lookWant(want, less) *= 1.0f - uneasy;
    }
}

void BodyLife::moveFace(State& s, const BodyLifeBody& me, const ThingView& view, const Sim& sim, const Snapshot& snap, const std::vector<BodyLifeBody>& bodies, bool out, float seconds) {
    const LookSocialRules& p = rules_.people;
    const bool looks = s.why == LookWhy::Threat || s.why == LookWhy::Talk || s.why == LookWhy::Body || s.why == LookWhy::Watcher || s.why == LookWhy::Passer || s.why == LookWhy::Company;
    Entity who = looks && s.hold > 0.0f ? s.at : kNoEntity;
    if (me.hasView && !out) {
        // The player's own face: whoever stands before it in the middle of the view.
        who = s.feelAt;
        if (s.think <= 0.0f) {
            s.think = rules_.thinkEvery;
            who = kNoEntity;
            float nearest = p.nodM;
            for (const BodyLifeBody& other : bodies) {
                const float d = std::hypot(other.x - me.x, other.y - me.y);
                if (other.id == me.id || d >= nearest || std::fabs(other.z - me.z) > 3.0f || !looksAt(me, view, other)) continue;
                const ThingView* them = snap.find(other.id);
                if (them == nullptr || !lifeSees(sim, me, view, other, *them)) continue;
                nearest = d;
                who = other.id;
            }
        }
    }
    if (out || view.fighting || me.aiming || view.terror.on || view.mentalBreak.valid() || view.socialFight) who = kNoEntity;  // those faces are made elsewhere
    const BodyLifeBody* them = who != kNoEntity ? lifeBody(bodies, who) : nullptr;
    const ThingView* other = them != nullptr ? snap.find(who) : nullptr;
    if (other == nullptr) {
        s.feelAt = kNoEntity;
    } else {
        const bool fresh = s.feelAt != who;
        if (fresh) {
            s.feelAt = who;
            s.feelAge = 0.0f;
            s.feelAfter = s.rng.range(p.feelAfterMin, p.feelAfterMax);
        }
        s.feelAge += seconds;
        // Worked out again a few times a second, no more: it asks for opinions.
        if (fresh || std::floor(s.feelAge / 0.5f) != std::floor((s.feelAge - seconds) / 0.5f)) feelFor(s, me, view, sim, *them, *other);
        s.feelShare = s.why == LookWhy::Company ? p.feelGlance : s.why == LookWhy::Talk ? 0.7f : 1.0f;
    }
    const auto told = told_.find(me.id);
    const float stays = 1.0f - (1.0f - p.feelStays) * lifeEase((s.feelAge - p.feelHold) / 1.5f);
    for (size_t i = 0; i < static_cast<size_t>(kLookFeels); ++i) {
        float want = s.feelAt != kNoEntity && s.feelAge > s.feelAfter ? s.feelWant[i] * s.feelShare * s.expressive : 0.0f;
        const LookFeel feel = static_cast<LookFeel>(i);
        if (feel != LookFeel::Uneasy && feel != LookFeel::Afraid) want *= stays;
        // A fright shows whoever it looks at.
        if (feel == LookFeel::Afraid && !out && !view.fighting && !view.drafted && !me.mine) want = std::max(want, 0.7f * s.fright);
        if (told != told_.end() && !out) want = feel == told->second.first ? told->second.second : 0.0f;
        want = lifeClamp01(want);
        float& at = s.pose.feel[i];
        at += (want - at) * lifeFollow(seconds, out ? 0.1f : want > at ? p.feelIn : p.feelOut);
        if (want <= 0.0f && at < 0.004f) at = 0.0f;
    }
}

void BodyLife::feelsNow(Entity who, LookFeel feel, float amount) {
    if (feel == LookFeel::Count) told_.erase(who);
    else told_[who] = {feel, lifeClamp01(amount)};
}

Entity BodyLife::lookingAt(Entity id) const {
    const auto it = states_.find(id);
    return it != states_.end() && it->second.hold > 0.0f ? it->second.at : kNoEntity;
}

LookFeel BodyLife::feelOf(Entity id) const {
    const auto it = states_.find(id);
    if (it == states_.end()) return LookFeel::Count;
    size_t best = static_cast<size_t>(LookFeel::Count);
    float most = 0.08f;
    for (size_t i = 0; i < static_cast<size_t>(kLookFeels); ++i) {
        if (it->second.pose.feel[i] > most) {
            most = it->second.pose.feel[i];
            best = i;
        }
    }
    return static_cast<LookFeel>(best);
}

}  // namespace colony
