#include "ColonySim/Thrown.h"

#include "ColonySim/Aircraft.h"
#include "ColonySim/Animals.h"
#include "ColonySim/BodyMass.h"
#include "ColonySim/BodyMotion.h"
#include "ColonySim/Clock.h"
#include "ColonySim/Combat.h"
#include "ColonySim/Falls.h"
#include "ColonySim/Fighters.h"
#include "ColonySim/Hash.h"
#include "ColonySim/Health.h"
#include "ColonySim/InsectLair.h"
#include "ColonySim/Map.h"
#include "ColonySim/Movement.h"
#include "ColonySim/Prisoners.h"
#include "ColonySim/Random.h"
#include "ColonySim/Riding.h"
#include "ColonySim/SkyRocks.h"
#include "ColonySim/Things.h"
#include "ColonySim/Trade.h"

#include <algorithm>
#include <cmath>
#include <iterator>
#include <string>
#include <utility>

// Thrown bodies: docs/design/thrown-bodies.md.

namespace colony {

namespace {

constexpr float kThrowSteps = 30.0f;   // steps in a real second at 1x
constexpr float kThrowG = 9.81f;
constexpr int kThrowLongest = 450;     // a body still moving after this many steps is set down
constexpr int kThrowStillSteps = 4;
constexpr int kThrowSlideOff = 40;     // steps a body that came to rest on something has to slide off it

float throwLen(float x, float y) { return std::sqrt(x * x + y * y); }

void throwStop(entt::registry& reg, Entity pawn) {
    if (Mover* mover = reg.try_get<Mover>(pawn)) {
        mover->path.clear();
        mover->next = 0;
        mover->vx = 0.0f;
        mover->vy = 0.0f;
    }
}

float throwNumber(const Def& def, const char* path, float fallback) {
    return static_cast<float>(def.number(path, static_cast<double>(fallback)));
}

int throwInt(const Def& def, const char* path, int fallback) {
    return static_cast<int>(std::lround(def.number(path, static_cast<double>(fallback))));
}

std::vector<float> throwNumbers(const Def& def, const char* path) {
    std::vector<float> out;
    const size_t n = def.count(path);
    for (size_t i = 0; i < n; ++i) {
        out.push_back(static_cast<float>(def.numberAt(path, i, 0.0)));
    }
    return out;
}

// Where the jaws are at `step`, between the track's keys.
GrabSpec::Key throwJaws(const GrabSpec& s, float step) {
    if (s.track.empty()) {
        return GrabSpec::Key{step, 0.5f * (s.minRange + s.maxRange), 0.0f, 1.0f};
    }
    if (step <= s.track.front().step) {
        return s.track.front();
    }
    for (size_t i = 1; i < s.track.size(); ++i) {
        const GrabSpec::Key& a = s.track[i - 1];
        const GrabSpec::Key& b = s.track[i];
        if (step <= b.step) {
            const float t = b.step > a.step ? (step - a.step) / (b.step - a.step) : 1.0f;
            return GrabSpec::Key{step, a.ahead + (b.ahead - a.ahead) * t, a.left + (b.left - a.left) * t, a.up + (b.up - a.up) * t};
        }
    }
    return s.track.back();
}

// The jaws on the map: `left` is the beast's own left hand. The map's y runs to the right of its x as Unreal draws it (and the
// clip the track was read from), so left of the way it faces is (facingY, -facingX).
struct ThrowSpot {
    float x = 0.0f;
    float y = 0.0f;
};

ThrowSpot throwJawsAt(const Position& at, const Posture& facing, const GrabSpec::Key& jaws) {
    return ThrowSpot{at.x + facing.facingX * jaws.ahead + facing.facingY * jaws.left, at.y + facing.facingY * jaws.ahead - facing.facingX * jaws.left};
}

// The body parts a held person can be bitten in: the middle, which the grip is on, and what the shaking tears at.
constexpr float kThrowOnRock = 25.0f;  // metres over the land: what it lies on is a floating rock
constexpr const char* kThrowBiteParts[] = {"torso", "torso", "torso", "left arm", "right arm", "left leg", "right leg"};
constexpr float kThrowSink = 1.0f;       // metres a second a body sinks at...
constexpr float kThrowWaterKeep = 0.8f;  // ...and of its way ahead it keeps each step in the water
constexpr float kThrowDropMost = 3.0f;  // metres a second a body keeps of the jaws' own swing when it falls out of them

}  // namespace

ThrowSystem::ThrowSystem(Things& things, Map& map, CombatSystem& combat, HealthSystem& health, AircraftSystem& aircraft,
                         FighterSystem& fighters, const DefDatabase& defs, const GameTime& time)
    : things_(things), map_(map), combat_(combat), health_(health), aircraft_(aircraft), fighters_(fighters), defs_(defs), time_(time) {
    if (const Def* r = defs.find("Rules", "ThrowRules")) {
        ThrowRules& n = rules_;
        n.bodyRadius = throwNumber(*r, "bodyRadius", n.bodyRadius);
        n.wallBounce = std::clamp(throwNumber(*r, "wallBounce", n.wallBounce), 0.0f, 0.95f);
        n.wallKeep = std::clamp(throwNumber(*r, "wallKeep", n.wallKeep), 0.0f, 1.0f);
        n.groundBounce = std::clamp(throwNumber(*r, "groundBounce", n.groundBounce), 0.01f, 0.95f);
        n.groundFriction = std::clamp(throwNumber(*r, "groundFriction", n.groundFriction), 0.01f, 2.0f);
        n.safeSpeed = std::max(0.0f, throwNumber(*r, "safeSpeed", n.safeSpeed));
        n.hurtBase = std::max(0.0f, throwNumber(*r, "hurtBase", n.hurtBase));
        n.hurtPerMetre = std::max(0.0f, throwNumber(*r, "hurtPerMetre", n.hurtPerMetre));
        n.hurtMost = std::max(0.0f, throwNumber(*r, "hurtMost", n.hurtMost));
        n.restSteps = std::max(1, throwInt(*r, "restSteps", n.restSteps));
        n.restPerHurt = std::max(0.0f, throwNumber(*r, "restPerHurt", n.restPerHurt));
        n.restMost = std::max(n.restSteps, throwInt(*r, "restMost", n.restMost));
        n.knockSpeed = std::max(0.1f, throwNumber(*r, "knockSpeed", n.knockSpeed));
        n.hitSpeed = std::max(0.1f, throwNumber(*r, "hitSpeed", n.hitSpeed));
        n.give = std::clamp(throwNumber(*r, "give", n.give), 0.0f, 1.0f);
        n.lift = std::max(0.0f, throwNumber(*r, "lift", n.lift));
        n.liftMost = std::max(0.0f, throwNumber(*r, "liftMost", n.liftMost));
        n.throwSpeed = std::max(0.0f, throwNumber(*r, "throwSpeed", n.throwSpeed));
        n.runDownSteps = std::max(1, throwInt(*r, "runDownSteps", n.runDownSteps));
        n.runKg = std::max(1.0f, throwNumber(*r, "runKg", n.runKg));
        n.riderKeep = std::max(0.0f, throwNumber(*r, "riderKeep", n.riderKeep));
        n.riderUp = std::max(0.0f, throwNumber(*r, "riderUp", n.riderUp));
        n.riderSide = std::max(0.0f, throwNumber(*r, "riderSide", n.riderSide));
        n.catchKg = std::max(1.0f, throwNumber(*r, "catchKg", n.catchKg));
    }
    for (const DefId defId : defs.idsOfKind("Things")) {
        const Def& def = defs.get(defId);
        if (!def.has("grab")) {
            continue;
        }
        GrabSpec s;
        s.cooldown = static_cast<int64_t>(std::lround(throwNumber(def, "grab.cooldown", 25.0f) * kThrowSteps));
        s.missCooldown = static_cast<int64_t>(std::lround(throwNumber(def, "grab.missCooldown", 8.0f) * kThrowSteps));
        s.minRange = throwNumber(def, "grab.minRange", s.minRange);
        s.maxRange = throwNumber(def, "grab.maxRange", s.maxRange);
        s.maxKg = throwNumber(def, "grab.maxKg", s.maxKg);
        s.aimSteps = throwInt(def, "grab.aimSteps", s.aimSteps);
        s.closeStep = std::max(1, throwInt(def, "grab.closeStep", s.closeStep));
        s.flingStep = std::max(s.closeStep + 1, throwInt(def, "grab.flingStep", s.flingStep));
        s.endStep = std::max(s.flingStep + 1, throwInt(def, "grab.endStep", s.endStep));
        s.catchRadius = throwNumber(def, "grab.catchRadius", s.catchRadius);
        s.stepUp = throwNumber(def, "grab.stepUp", s.stepUp);
        s.bite = throwNumber(def, "grab.bite", s.bite);
        s.shakeDamage = throwNumber(def, "grab.shakeDamage", s.shakeDamage);
        s.penetration = std::max(0.0f, throwNumber(def, "grab.penetration", s.penetration));
        for (const float at : throwNumbers(def, "grab.shakes")) {
            s.shakes.push_back(static_cast<int>(std::lround(at)));
        }
        s.letGo = throwNumber(def, "grab.letGo", s.letGo);
        s.flingSpeed = throwNumber(def, "grab.flingSpeed", s.flingSpeed);
        s.flingUp = throwNumber(def, "grab.flingUp", s.flingUp);
        s.flingLeft = throwNumber(def, "grab.flingLeft", s.flingLeft);
        s.keep = def.flag("grab.keep");
        const std::vector<float> flat = throwNumbers(def, "grab.track");  // step, ahead, left, up, again and again
        for (size_t i = 0; i + 3 < flat.size(); i += 4) {
            s.track.push_back(GrabSpec::Key{flat[i], flat[i + 1], flat[i + 2], flat[i + 3]});
        }
        grabSpecs_.emplace(defId.value, std::move(s));
    }
}

float ThrowSystem::massKg(Entity pawn) const {
    return bodyMassKg(defs_.get(things_.registry().get<Thing>(pawn).def));
}

float ThrowSystem::impactDamage(float speed) const {
    if (speed <= rules_.safeSpeed) {
        return 0.0f;
    }
    // As a fall that ends in that speed: height = v^2 / 2g.
    const float over = (speed * speed - rules_.safeSpeed * rules_.safeSpeed) / (2.0f * kThrowG);
    return std::min(rules_.hurtMost, rules_.hurtBase + rules_.hurtPerMetre * over);
}

bool ThrowSystem::flying(Entity pawn) const {
    const entt::registry& reg = things_.registry();
    return reg.valid(pawn) && reg.all_of<Thrown>(pawn);
}

bool ThrowSystem::held(Entity pawn) const {
    const entt::registry& reg = things_.registry();
    return reg.valid(pawn) && reg.all_of<Held>(pawn);
}

void ThrowSystem::tell(Entity body, Entity target, const char* what, float speed, float z) {
    if (events_ == nullptr) {
        return;
    }
    const entt::registry& reg = things_.registry();
    const Position& at = reg.get<Position>(body);
    Event e;
    e.type = EventType::BodyImpact;
    e.thing = body;
    e.target = target;
    e.def = reg.get<Thing>(body).def;
    e.amount = speed;
    e.x = at.x;
    e.y = at.y;
    e.z = z;
    e.cell = cellOf(at);
    e.message = what;
    events_->push_back(std::move(e));
}

void ThrowSystem::hurt(Entity body, float amount, Entity by, Rng& rng) {
    entt::registry& reg = things_.registry();
    const DefId blunt = health_.damageTypeId("Blunt");
    if (amount <= 0.0f || !blunt.valid() || !reg.all_of<Health>(body) || reg.get<Health>(body).dead) {
        return;
    }
    if (by != kNoEntity && reg.valid(by) && by != body) {
        combat_.noteHurt(body, by);
    }
    // Over a few places: a body lands on more than one part of itself.
    for (int i = 0; i < 3 && !reg.get<Health>(body).dead; ++i) {
        health_.applyDamage(body, blunt, amount / 3.0f, -1, rng);
    }
}

// Down, and staying down until it has landed (CombatSystem::step leaves the time alone while it is held or flies).
void ThrowSystem::keepDown(Entity pawn) {
    entt::registry& reg = things_.registry();
    combat_.motion().stop(pawn);
    throwStop(reg, pawn);
    if (health_.incapacitated(pawn)) {
        return;
    }
    if (KnockedDown* k = reg.try_get<KnockedDown>(pawn)) {
        k->gettingUp = false;
        k->stepsLeft = std::max(1, k->stepsLeft);
        if (Posture* posture = reg.try_get<Posture>(pawn)) {
            posture->stance = Stance::Prone;
        }
        return;
    }
    combat_.knockDown(pawn, HitFrom{}, 0.0f, 1);
}

bool ThrowSystem::fling(Entity pawn, float vx, float vy, float vz, float up, ThrowCause cause, Entity by) {
    entt::registry& reg = things_.registry();
    if (!reg.valid(pawn) || !reg.all_of<Position, Thing, Posture>(pawn) || !things_.spawned(pawn) || reg.any_of<Rider, Mount, Held>(pawn) ||
        Map::footLevel(reg.get<Position>(pawn).level) != reg.get<Position>(pawn).level || !std::isfinite(vx + vy + vz)) {
        return false;
    }
    keepDown(pawn);
    const Position& at = reg.get<Position>(pawn);
    Thrown t;
    t.vx = vx / kThrowSteps;
    t.vy = vy / kThrowSteps;
    t.vz = vz / kThrowSteps;
    t.z = map_.heightAt(at.x, at.y, at.level) + std::max(0.05f, up);
    t.cause = cause;
    t.by = by;
    t.last = by;
    reg.emplace_or_replace<Thrown>(pawn, t);
    ++flings_;
    if (events_ != nullptr) {
        Event e;
        e.type = EventType::BodyThrown;
        e.thing = pawn;
        e.target = by;
        e.def = reg.get<Thing>(pawn).def;
        e.amount = std::sqrt(vx * vx + vy * vy + vz * vz);
        e.x = at.x;
        e.y = at.y;
        e.z = t.z;
        e.cell = cellOf(at);
        e.message = cause == ThrowCause::Beast ? "beast" : (cause == ThrowCause::Vehicle ? "vehicle" : (cause == ThrowCause::Rider ? "rider" : (cause == ThrowCause::Mind ? "mind" : (cause == ThrowCause::Blow ? "blow" : (cause == ThrowCause::Wind ? "wind" : "flight")))));
        events_->push_back(std::move(e));
    }
    return true;
}

bool ThrowSystem::seize(Entity prey, Entity by, float z) {
    entt::registry& reg = things_.registry();
    if (!reg.valid(prey) || !reg.all_of<Position, Thing, Posture>(prey) || !things_.spawned(prey) || reg.any_of<Rider, Mount, Held, Thrown>(prey)) {
        return false;
    }
    keepDown(prey);
    reg.emplace<Held>(prey, Held{by, z, true});
    tell(prey, by, "talons", 0.0f, map_.heightAt(reg.get<Position>(prey).x, reg.get<Position>(prey).y) + z);
    return true;
}

void ThrowSystem::release(Entity prey, float vx, float vy, float vz, Entity by, ThrowCause cause) {
    entt::registry& reg = things_.registry();
    if (!reg.valid(prey) || !reg.all_of<Held>(prey)) {
        return;
    }
    const float up = reg.get<Held>(prey).z;
    letGoOf(prey);
    if (things_.spawned(prey) && !health_.gibbed(prey)) {
        fling(prey, vx, vy, vz, up, cause, by);
    }
}

// ---- In the air -----------------------------------------------------------------------------------------------------

void ThrowSystem::flyStep(Entity body, Rng& rng) {
    entt::registry& reg = things_.registry();
    if (!things_.spawned(body) || !reg.all_of<Position>(body)) {
        reg.remove<Thrown>(body);
        return;
    }
    Thrown t = reg.get<Thrown>(body);  // a copy: hurting someone may move components about
    Position pos = reg.get<Position>(body);
    ++t.steps;
    // Over the top of a floating rock that top is its ground (sky-rocks.md); off the edge it is the land far below.
    if (map_.hasSkyLevel()) {
        pos.level = map_.levelNear(pos.x, pos.y, t.z, pos.level);
        if (pos.level != 0 && map_.heightAt(pos.x, pos.y, pos.level) < map_.heightAt(pos.x, pos.y) + kThrowOnRock) {
            pos.level = 0;
        }
    }
    const CellPos far{-1, -1, 0};
    BounceRules skin;
    skin.restitution = rules_.groundBounce;
    skin.friction = 0.0f;  // the ground's own hold on it: `grip`, below
    const float level = throwLen(t.vx, t.vy);
    bool walled = false;
    Entity met = kNoEntity;
    int metPart = -1;
    float hurtBy = 0.0f;
    bool killed = false;
    if (level > 1.0e-4f) {
        // The way ahead, as far as its own body reaches past its middle: a wall, a tree, furniture as high as it flies.
        const float reach = level + rules_.bodyRadius;
        float px = pos.x;
        float py = pos.y;
        float pz = std::max(t.z, map_.heightAt(pos.x, pos.y, pos.level) + 0.3f);
        float dx = t.vx / level * reach;
        float dy = t.vy / level * reach;
        float dz = 0.0f;
        const float wasX = dx;
        const float wasY = dy;
        TraceHit hit;
        float into = 0.0f;
        const BounceResult r = combat_.flyBouncing(px, py, pz, dx, dy, dz, pos.level, body, far, 0.0f, skin, hit, into);
        if (r == BounceResult::Pawn) {
            met = hit.thing;
            metPart = hit.part;
        } else if (r == BounceResult::Gone) {
            t.vx = t.vy = 0.0f;  // the map's edge
        }
        bool sideX = r == BounceResult::Bounced && hit.kind != ProjectileHitKind::Ground && dx * wasX < 0.0f;
        bool sideY = r == BounceResult::Bounced && hit.kind != ProjectileHitKind::Ground && dy * wasY < 0.0f;
        Entity struck = r == BounceResult::Bounced ? hit.thing : kNoEntity;
        if (!sideX && !sideY && t.z - map_.heightAt(pos.x, pos.y, pos.level) < 1.0f) {
            // Low down it meets the real shape of things, as walkers do (solids.md).
            const Entity solid = map_.solids().firstHitFrom(pos.x, pos.y, pos.x + t.vx, pos.y + t.vy, rules_.bodyRadius * kSolidBodyShare, pos.level);
            if (solid != kNoEntity) {
                struck = solid;
                sideX = std::fabs(t.vx) >= std::fabs(t.vy);
                sideY = !sideX;
            }
        }
        if (sideX || sideY) {
            walled = true;
            const float speed = throwLen(sideX ? t.vx : 0.0f, sideY ? t.vy : 0.0f) * kThrowSteps;
            if (struck != kNoEntity && bump_) {
                bump_(body, struck, t.vx, t.vy, speed);
            }
            t.vx = sideX ? -t.vx * rules_.wallBounce : t.vx * rules_.wallKeep;
            t.vy = sideY ? -t.vy * rules_.wallBounce : t.vy * rules_.wallKeep;
            ++t.bounces;
            if (speed > 1.5f) {
                ++impacts_;
                tell(body, struck, "wall", speed, t.z);
            }
            hurtBy = std::max(hurtBy, impactDamage(speed));
        }
    }
    if (met != kNoEntity && met != t.last && reg.valid(met) && !reg.any_of<Thrown, Held>(met)) {
        // Into somebody: they share the blow by their weight, and a light one is bowled over.
        t.last = met;
        const float mine = massKg(body);
        const float theirs = massKg(met);
        const float speed = std::sqrt(t.vx * t.vx + t.vy * t.vy + t.vz * t.vz) * kThrowSteps;
        const float share = theirs / (mine + theirs);
        ++impacts_;
        tell(body, met, "pawn", speed, t.z);
        hurtBy = std::max(hurtBy, impactDamage(speed * share));
        if (blow_) {
            const float keep = blow_(body, met, metPart, t, mine, rng);
            t.vx *= keep;
            t.vy *= keep;
        } else {
            if (speed * (1.0f - share) > rules_.knockSpeed && !reg.all_of<Rider>(met) && !combat_.rollLocked(met)) {
                combat_.knockDown(met, HitFrom{true, pos.x, pos.y, true}, impactDamage(speed));
            }
            hurt(met, impactDamage(speed * (1.0f - share)), t.by, rng);
            t.vx *= 1.0f - 0.6f * share;
            t.vy *= 1.0f - 0.6f * share;
        }
        if (!reg.valid(body) || !reg.all_of<Thrown>(body)) {
            return;
        }
    }
    if (shove_ && throwLen(t.vx, t.vy) * kThrowSteps > 2.0f && t.z - map_.heightAt(pos.x, pos.y, pos.level) < 0.9f) {
        const float keep = shove_(body, pos, t, massKg(body));  // what lies loose in its way goes flying too
        t.vx *= keep;
        t.vy *= keep;
    }
    // The move itself, and the ground or whatever top is under it.
    {
        float x = pos.x;
        float y = pos.y;
        float z = t.z;
        float vx = walled ? 0.0f : t.vx;
        float vy = walled ? 0.0f : t.vy;
        float vz = t.vz;
        TraceHit hit;
        float into = 0.0f;
        BounceResult r = combat_.flyBouncing(x, y, z, vx, vy, vz, pos.level, body, far, 1.0f, skin, hit, into);
        if (r == BounceResult::Pawn || r == BounceResult::Gone) {
            // Past them (the one it struck, or the jaws it left).
            const float g = combat_.gravity();
            const float nx = pos.x + (r == BounceResult::Gone ? 0.0f : vx);
            const float ny = pos.y + (r == BounceResult::Gone ? 0.0f : vy);
            x = nx;
            y = ny;
            z = t.z + t.vz - 0.5f * g;
            vz = t.vz - g;
            const float ground = map_.heightAt(x, y, pos.level) + 0.02f;
            if (z < ground) {
                z = ground;
                into = std::fabs(vz);
                vz = into * kThrowSteps > 1.5f ? into * rules_.groundBounce : 0.0f;
                r = BounceResult::Bounced;
            }
        }
        if (!walled) {
            t.vx = vx;
            t.vy = vy;
        }
        t.vz = vz;
        const float wasZ = t.z;
        pos.x = x;
        pos.y = y;
        t.z = z;
        if (r == BounceResult::Bounced) {
            const float speed = into * kThrowSteps;
            // The ground drags at it as hard as it presses on it: much when it lands, a little while it slides.
            const float along = throwLen(t.vx, t.vy);
            const float drag = rules_.groundFriction * std::max((1.0f + rules_.groundBounce) * into, combat_.gravity());
            const float keep = along > drag ? 1.0f - drag / along : 0.0f;
            t.vx *= keep;
            t.vy *= keep;
            if (speed > 1.5f) {
                ++t.bounces;
                ++impacts_;
                tell(body, kNoEntity, "ground", speed, wasZ);
                hurtBy = std::max(hurtBy, impactDamage(speed));
                killed = falls_ != nullptr && falls_->deadly(body, speed * speed / (2.0f * kThrowG));
            }
        }
        if (falls_ != nullptr && falls_->softAt(pos.x, pos.y, pos.level) && t.z < map_.heightAt(pos.x, pos.y) + map_.waterDepthAt(pos.x, pos.y)) {
            // Into deep water, which takes the whole fall: from there it only sinks.
            const float speed = std::fabs(t.vz) * kThrowSteps;
            if (speed > 2.0f * kThrowSink) {
                tell(body, kNoEntity, "water", speed, t.z);
            }
            t.vx *= kThrowWaterKeep;
            t.vy *= kThrowWaterKeep;
            t.vz = std::max(t.vz, -kThrowSink / kThrowSteps);
        }
    }
    const float moving = std::sqrt(t.vx * t.vx + t.vy * t.vy + t.vz * t.vz) * kThrowSteps;
    t.still = moving < 0.35f ? t.still + 1 : 0;
    if (t.still > 0 && pos.level == 0 && map_.hasSkyLevel() && t.z > map_.heightAt(pos.x, pos.y) + kThrowOnRock) {
        // On a ledge of bare rock nobody can stand on: it slides off, away from the rock's middle.
        const SkyRock* on = nullptr;
        for (const SkyRock& rock : map_.skyRocks().rocks()) {
            if (throwLen(pos.x - rock.x, pos.y - rock.y) <= rock.radiusM && t.z <= rock.topM + 3.0f && t.z >= rock.bottomM - 1.0f) {
                on = &rock;
                break;
            }
        }
        if (on != nullptr) {
            const float out = std::max(0.1f, throwLen(pos.x - on->x, pos.y - on->y));
            t.vx = (pos.x - on->x) / out * 1.6f / kThrowSteps;
            t.vy = (pos.y - on->y) / out * 1.6f / kThrowSteps;
            t.vz = 1.2f / kThrowSteps;
            t.still = 0;
        }
    }
    if (t.still > 0 && t.still <= kThrowSlideOff && !combat_.motion().fits(body, pos.x, pos.y, pos.level)) {
        // Lying on a table, a wall's top or against something: it slides off to the nearest open ground.
        float best = 1.0e9f;
        float bx = pos.x;
        float by = pos.y;
        for (int ring = 1; ring <= 12 && best > 1.0e8f; ++ring) {
            for (int k = 0; k < 16; ++k) {
                const float angle = 6.2831853f * static_cast<float>(k) / 16.0f;
                const float nx = pos.x + 0.25f * static_cast<float>(ring) * std::cos(angle);
                const float ny = pos.y + 0.25f * static_cast<float>(ring) * std::sin(angle);
                if (combat_.motion().fits(body, nx, ny, pos.level) && best > static_cast<float>(ring)) {
                    best = static_cast<float>(ring);
                    bx = nx;
                    by = ny;
                }
            }
        }
        const float d = throwLen(bx - pos.x, by - pos.y);
        if (d > 1.0e-3f) {
            const float go = std::min(d, 0.07f);
            pos.x += (bx - pos.x) / d * go;
            pos.y += (by - pos.y) / d * go;
            t.z = std::max(map_.heightAt(pos.x, pos.y, pos.level) + 0.02f, t.z - 0.08f);
        }
    } else if (t.still > 0) {
        t.still = std::max(t.still, kThrowSlideOff);
    }
    reg.get<Position>(body) = pos;
    reg.get<Thrown>(body) = t;
    if (hurtBy > 0.0f) {
        hurt(body, hurtBy, t.by, rng);
        if (killed && reg.valid(body)) {
            health_.kill(body, DeathCause::Wounds);
        }
        if (!reg.valid(body) || !reg.all_of<Thrown>(body)) {
            return;
        }
        if (KnockedDown* k = reg.try_get<KnockedDown>(body)) {
            k->stepsLeft = std::min(rules_.restMost, k->stepsLeft + static_cast<int>(hurtBy * rules_.restPerHurt));
        }
    }
    if (t.still >= kThrowSlideOff + kThrowStillSteps || t.steps > kThrowLongest) {
        land(body);
    }
}

void ThrowSystem::land(Entity body) {
    entt::registry& reg = things_.registry();
    const float z = reg.all_of<Thrown>(body) ? reg.get<Thrown>(body).z : 0.0f;
    reg.remove<Thrown>(body);
    if (settle_ && things_.spawned(body)) {
        settle_(body, z);
    }
    if (reg.all_of<Health>(body) && reg.get<Health>(body).dead) {
        return;
    }
    if (health_.incapacitated(body)) {
        reg.emplace_or_replace<BlastPunted>(body, BlastPunted{kBlastPuntRestSteps});  // it lies still a while before it crawls
        return;
    }
    if (KnockedDown* k = reg.try_get<KnockedDown>(body)) {
        k->stepsLeft = std::min(rules_.restMost, k->stepsLeft + rules_.restSteps);
        k->gettingUp = false;
        // On its back or its front, whichever way it tumbled last.
        k->side = static_cast<int>(splitMix64(static_cast<uint64_t>(time_.steps) ^ entt::to_integral(body)) & 1u);
    }
}

// ---- The grab -------------------------------------------------------------------------------------------------------

const GrabSpec* ThrowSystem::grabSpec(Entity beast) const {
    const entt::registry& reg = things_.registry();
    const Thing* thing = reg.valid(beast) ? reg.try_get<Thing>(beast) : nullptr;
    const auto found = thing != nullptr ? grabSpecs_.find(thing->def.value) : grabSpecs_.end();
    return found != grabSpecs_.end() ? &found->second : nullptr;
}

bool ThrowSystem::grabbing(Entity beast) const {
    const entt::registry& reg = things_.registry();
    const Grab* g = reg.valid(beast) ? reg.try_get<Grab>(beast) : nullptr;
    return g != nullptr && g->step > 0;
}

Entity ThrowSystem::aboard(Entity beast) const {
    const GrabSpec* s = grabSpec(beast);
    const Grab* g = s != nullptr && s->keep ? things_.registry().try_get<Grab>(beast) : nullptr;
    return g != nullptr && g->caught && g->step > s->endStep ? g->prey : Entity{kNoEntity};
}

float ThrowSystem::hitPointsOf(Entity pawn) const {
    const size_t parts = health_.bodyParts(things_.registry().get<Thing>(pawn).def).size();
    float sum = 0.0f;
    for (size_t i = 0; i < parts; ++i) {
        sum += health_.partHitPoints(pawn, static_cast<int>(i));
    }
    return sum;
}

bool ThrowSystem::startGrab(Entity beast, Entity prey) {
    entt::registry& reg = things_.registry();
    const GrabSpec* s = grabSpec(beast);
    if (s == nullptr || !reg.valid(prey) || !reg.all_of<Position, Posture, Thing>(prey) || !reg.all_of<Position, Posture>(beast) ||
        reg.any_of<Animal, Rider, Held, Thrown>(prey) || !things_.spawned(prey) || health_.incapacitated(prey)) {
        return false;
    }
    const Grab* was = reg.try_get<Grab>(beast);
    if (was != nullptr && (was->step > 0 || time_.steps < was->readyAt)) {
        return false;
    }
    const Position& a = reg.get<Position>(beast);
    const Position& b = reg.get<Position>(prey);
    const float dx = b.x - a.x;
    const float dy = b.y - a.y;
    const float d = throwLen(dx, dy);
    if (a.level != 0 || b.level != 0 || d < s->minRange || d > s->maxRange || massKg(prey) > s->maxKg) {
        return false;
    }
    for (float t = 0.5f; t < d; t += 0.25f) {
        if (!combat_.motion().fits(beast, a.x + dx * t / d, a.y + dy * t / d, 0)) {
            return false;  // its head would go through a wall
        }
    }
    Grab g;
    g.prey = prey;
    g.step = 1;
    reg.emplace_or_replace<Grab>(beast, g);
    ++grabs_;
    return true;
}

void ThrowSystem::letGoOf(Entity prey) {
    entt::registry& reg = things_.registry();
    if (reg.valid(prey) && reg.all_of<Held>(prey)) {
        reg.remove<Held>(prey);
    }
}

// The grip ends early (killed, burst, the beast struck down or hurt too much): what is left falls out of the jaws with a
// little of their swing. Nobody is flung.
void ThrowSystem::dropPrey(Entity beast, const GrabSpec& s, const Grab& g) {
    entt::registry& reg = things_.registry();
    if (!reg.valid(g.prey) || !reg.all_of<Held>(g.prey)) {
        return;
    }
    const float up = reg.get<Held>(g.prey).z;
    letGoOf(g.prey);
    if (freed_) {
        freed_(g.prey);
    }
    if (!things_.spawned(g.prey) || !reg.all_of<Position, Posture, Thing>(g.prey) || health_.gibbed(g.prey)) {
        return;  // nothing left to fall
    }
    float vx = 0.0f;
    float vy = 0.0f;
    float vz = 0.0f;
    if (reg.valid(beast) && reg.all_of<Position, Posture>(beast)) {
        const Position& at = reg.get<Position>(beast);
        const Posture& facing = reg.get<Posture>(beast);
        const GrabSpec::Key a = throwJaws(s, static_cast<float>(g.step - 1));
        const GrabSpec::Key b = throwJaws(s, static_cast<float>(g.step));
        const ThrowSpot from = throwJawsAt(at, facing, a);
        const ThrowSpot to = throwJawsAt(at, facing, b);
        vx = (to.x - from.x) * kThrowSteps;
        vy = (to.y - from.y) * kThrowSteps;
        vz = (b.up - a.up) * kThrowSteps;
        const float speed = std::sqrt(vx * vx + vy * vy + vz * vz);
        const float keep = speed > kThrowDropMost ? kThrowDropMost / speed : 1.0f;
        vx *= keep;
        vy *= keep;
        vz *= keep;
    }
    tell(g.prey, beast, "dropped", 0.0f, map_.heightAt(reg.get<Position>(g.prey).x, reg.get<Position>(g.prey).y, Map::footLevel(reg.get<Position>(g.prey).level)) + up);
    fling(g.prey, vx, vy, vz, up, ThrowCause::Beast, beast);
}

// The teeth go in: a melee blow like any other, on a part of the body, through its armour, with the wound, blood, sound and
// severed limbs those have (Health, MeleeHit).
void ThrowSystem::bite(Entity beast, Entity prey, const GrabSpec& s, float power, int nth, float z, Rng& rng) {
    entt::registry& reg = things_.registry();
    if (power <= 0.0f || !reg.all_of<Health>(prey)) {
        return;
    }
    const DefId teeth = health_.damageTypeId("Bite");
    const DefId type = teeth.valid() ? teeth : health_.damageTypeId("Blunt");
    if (!type.valid()) {
        return;
    }
    const uint64_t seed = splitMix64(static_cast<uint64_t>(time_.steps) * 0x9E3779B97F4A7C15ULL ^ (static_cast<uint64_t>(entt::to_integral(prey)) << 8) ^
                                     static_cast<uint64_t>(nth));
    const char* const where = nth == 0 ? kThrowBiteParts[0] : kThrowBiteParts[seed % std::size(kThrowBiteParts)];
    int part = combat_.hitboxPart(prey, where);
    if (part >= 0 && !health_.hasPart(prey, part)) {
        part = combat_.hitboxPart(prey, kThrowBiteParts[0]);  // that limb is off already
    }
    const Position& from = reg.get<Position>(beast);
    const Position& at = reg.get<Position>(prey);
    Event e;
    e.type = EventType::MeleeHit;
    e.thing = beast;
    e.def = reg.get<Thing>(beast).def;
    e.target = prey;
    e.hit = ProjectileHitKind::Pawn;
    e.x = at.x;
    e.y = at.y;
    e.z = z;
    e.cell = cellOf(at);
    e.message = "hit";
    e.amount = power;
    if (part < 0) {
        combat_.noteHurt(prey, beast);
        if (events_ != nullptr) {
            events_->push_back(std::move(e));
        }
        health_.applyDamage(prey, type, power, -1, rng);
        return;
    }
    const PawnHitResult result = combat_.hitPawn(prey, part, type, power, s.penetration, seed, HitFrom{true, from.x, from.y});
    e.part = result.part;
    if (result.deflected) {
        e.hit = ProjectileHitKind::Armor;
        e.message = "deflected";
        e.stopped = power;
        e.amount = 0.0f;
    } else {
        e.amount = result.amount;
    }
    if (events_ != nullptr) {
        events_->push_back(std::move(e));  // before the wound, as every blow's: what it kills or tears off comes after it
    }
    combat_.noteHurt(prey, beast);
    if (!result.deflected) {
        health_.applyHit(prey, result.damageType, result.amount, result.part);
    }
    combat_.wearApparel(prey, result);
}

void ThrowSystem::grabStep(Entity beast, Rng& rng) {
    entt::registry& reg = things_.registry();
    Grab g = reg.get<Grab>(beast);
    const GrabSpec* spec = grabSpec(beast);
    if (g.step <= 0 || spec == nullptr) {
        return;
    }
    const GrabSpec& s = *spec;
    const auto over = [&](int64_t wait) {
        g.step = 0;
        g.prey = kNoEntity;
        g.caught = false;
        g.readyAt = time_.steps + wait;
        reg.get<Grab>(beast) = g;
    };
    const bool gone = !reg.valid(g.prey) || !reg.all_of<Position, Posture, Thing>(g.prey) || !things_.spawned(g.prey);
    const bool stopped = !things_.spawned(beast) || !reg.all_of<Position, Posture>(beast) || health_.incapacitated(beast) || reg.any_of<Stunned, KnockedDown, Mount>(beast);
    const bool has = g.caught && (s.keep || g.step < s.flingStep);  // (flung, they are caught no longer)
    if (stopped || (gone && (has || g.step < s.flingStep))) {
        dropPrey(beast, s, g);
        over(s.cooldown);
        return;
    }
    const bool aboard = s.keep && g.caught && g.step > s.endStep;
    if (!aboard) {
        throwStop(reg, beast);
    }
    if (has && g.health - hitPointsOf(beast) >= s.letGo) {
        dropPrey(beast, s, g);  // hurt enough to open its mouth
        over(s.cooldown);
        return;
    }
    const auto finished = [&] { return !reg.valid(g.prey) || !reg.all_of<Health>(g.prey) || reg.get<Health>(g.prey).dead || health_.gibbed(g.prey); };
    if (has && finished()) {
        dropPrey(beast, s, g);  // killed as it hung there (a stray shot, blood loss)
        over(s.cooldown);
        return;
    }
    if (g.step <= s.closeStep && !g.caught) {
        const Position& a = reg.get<Position>(beast);
        const Position& b = reg.get<Position>(g.prey);
        const GrabSpec::Key jaws = throwJaws(s, static_cast<float>(s.closeStep));
        const float d = throwLen(b.x - a.x, b.y - a.y);
        Posture& posture = reg.get<Posture>(beast);
        if (g.step <= s.aimSteps && d > 0.1f) {
            posture.facingX = (b.x - a.x) / d;
            posture.facingY = (b.y - a.y) / d;
            const int left = std::max(1, s.closeStep - g.step);
            g.slide = std::clamp(d - jaws.ahead, -0.5f * s.stepUp, s.stepUp) / static_cast<float>(left);
        }
        if (std::fabs(g.slide) > 1.0e-4f) {
            combat_.motion().sweep(beast, posture.facingX * g.slide, posture.facingY * g.slide);
        }
    }
    const Position& at = reg.get<Position>(beast);
    const Posture facing = reg.get<Posture>(beast);
    const GrabSpec::Key jaws = throwJaws(s, static_cast<float>(g.step));
    const ThrowSpot spot = throwJawsAt(at, facing, jaws);
    const float jx = spot.x;
    const float jy = spot.y;
    if (g.step == s.closeStep) {
        const Position& b = reg.get<Position>(g.prey);
        const bool there = b.level == at.level && throwLen(b.x - jx, b.y - jy) <= s.catchRadius && !reg.any_of<Rider, Held, Thrown>(g.prey) &&
                           !combat_.rollLocked(g.prey);
        if (!there) {
            tell(beast, g.prey, "snap", 0.0f, map_.heightAt(jx, jy, Map::footLevel(at.level)) + jaws.up);  // the jaws close on air
            g.readyAt = time_.steps + s.missCooldown;
            g.prey = kNoEntity;
            g.step = 0;
            reg.get<Grab>(beast) = g;
            return;
        }
        g.caught = true;
        g.health = hitPointsOf(beast);
        keepDown(g.prey);
        reg.emplace_or_replace<Held>(g.prey, Held{beast, jaws.up});
        reg.get<Grab>(beast) = g;
        tell(g.prey, beast, "jaws", s.bite, map_.heightAt(jx, jy, Map::footLevel(at.level)) + jaws.up);
        bite(beast, g.prey, s, s.bite, 0, map_.heightAt(jx, jy, Map::footLevel(at.level)) + jaws.up, rng);
    }
    if (has && reg.valid(g.prey) && reg.all_of<Held>(g.prey)) {
        // Carried with the head; a wall beside it pulls the body in toward the beast, never through.
        float x = jx;
        float y = jy;
        for (int i = 0; i < 24 && !combat_.motion().fits(g.prey, x, y, at.level); ++i) {
            x += (at.x - x) * 0.12f;
            y += (at.y - y) * 0.12f;
        }
        Position& b = reg.get<Position>(g.prey);
        b.x = x;
        b.y = y;
        reg.get<Held>(g.prey).z = std::max(0.3f, jaws.up);
        throwStop(reg, g.prey);
        if (std::find(s.shakes.begin(), s.shakes.end(), g.step) != s.shakes.end()) {
            tell(g.prey, beast, "shake", s.shakeDamage, map_.heightAt(x, y, Map::footLevel(at.level)) + jaws.up);
            bite(beast, g.prey, s, s.shakeDamage, g.step, map_.heightAt(x, y, Map::footLevel(at.level)) + jaws.up, rng);
        }
        // Killed or torn apart by the teeth: there is nobody left to fling. What is left falls, and the beast goes on to
        // whatever it does next.
        if (finished()) {
            dropPrey(beast, s, g);
            over(s.cooldown);
            return;
        }
    }
    if (g.step == s.flingStep && g.caught && reg.valid(g.prey) && reg.all_of<Held>(g.prey) && !(s.keep && kept_ && kept_(beast, g.prey))) {
        const float turn = -s.flingLeft * 3.14159265f / 180.0f;  // its own left, as in throwJawsAt
        const float c = std::cos(turn);
        const float sn = std::sin(turn);
        const float dirX = facing.facingX * c - facing.facingY * sn;
        const float dirY = facing.facingY * c + facing.facingX * sn;
        const float easy = std::clamp(std::sqrt(rules_.catchKg / std::max(1.0f, massKg(g.prey))), 0.4f, 1.3f);
        const float up = reg.get<Held>(g.prey).z;
        letGoOf(g.prey);
        fling(g.prey, dirX * s.flingSpeed * easy, dirY * s.flingSpeed * easy, s.flingUp * easy, up, ThrowCause::Beast, beast);
        g.caught = false;
    }
    if (aboard) {
        reg.get<Grab>(beast) = g;
        return;
    }
    if (++g.step > s.endStep && !(s.keep && g.caught)) {
        over(s.cooldown);
        return;
    }
    reg.get<Grab>(beast) = g;
}

// ---- Vehicles -------------------------------------------------------------------------------------------------------

bool ThrowSystem::friends(Entity a, Entity b) const {
    const entt::registry& reg = things_.registry();
    if (const Animal* beast = reg.try_get<Animal>(a)) {
        // One without a rider: others of its kind and, a tame one, the colony; a wild one on the run minds no one.
        return reg.all_of<Animal>(b) || (!beast->wild && beast->temper == AnimalTemper::Calm && fighters_.factionOf(b) == kPlayerFaction);
    }
    if (const Animal* animal = reg.try_get<Animal>(b)) {
        return animal->temper == AnimalTemper::Calm;
    }
    return reg.any_of<Visitor, Prisoner>(b) || fighters_.factionOf(a) == fighters_.factionOf(b);
}

void ThrowSystem::near(const Ram& ram, float reach, Entity skip) {
    const entt::registry& reg = things_.registry();
    near_.clear();
    for (const Entity e : bodies_) {
        const Position& pos = reg.get<Position>(e);
        const float dx = pos.x - ram.x;
        const float dy = pos.y - ram.y;
        if (e == skip || e == ram.driver || dx * dx + dy * dy > reach * reach || reg.any_of<Rider, Held, Thrown>(e)) {
            continue;
        }
        const float r = std::min(1.0f, combat_.motion().bodyRadius(e));
        const float ahead = dx * ram.dirX + dy * ram.dirY;
        const float left = dy * ram.dirX - dx * ram.dirY;
        if (std::fabs(ahead) < ram.half + r && std::fabs(left) < ram.wide + 0.7f * r) {
            near_.push_back(e);
        }
    }
    std::sort(near_.begin(), near_.end());
}

void ThrowSystem::trainStep(const std::vector<TrainRam>& cars, Rng& rng) {
    if (cars.empty()) {
        return;
    }
    entt::registry& reg = things_.registry();
    bodies_.clear();
    for (const auto [e, pos, posture] : reg.view<const Position, const Posture>().each()) {
        (void)posture;
        if (pos.level == 0 && things_.spawned(e)) {
            bodies_.push_back(e);
        }
    }
    for (const TrainRam& car : cars) {
        Ram ram;
        ram.x = car.x;
        ram.y = car.y;
        ram.vx = car.dirX * car.speed;
        ram.vy = car.dirY * car.speed;
        ram.dirX = car.dirX;
        ram.dirY = car.dirY;
        ram.half = car.half;
        ram.wide = car.wide;
        ram.kg = car.kg;
        near(ram, ram.half + 1.5f, kNoEntity);
        const std::vector<Entity> met = near_;
        for (const Entity e : met) {
            if (reg.valid(e)) {
                strike(ram, e, rng);
            }
        }
    }
}

void ThrowSystem::vehicleStep(Rng& rng) {
    entt::registry& reg = things_.registry();
    std::vector<uint32_t> rolling;
    for (const Aircraft& a : aircraft_.all()) {
        const AircraftSpec* s = aircraft_.spec(a.def);
        if (s != nullptr && s->ground && a.phase != AircraftPhase::Wreck && throwLen(a.vx, a.vy) > 0.4f && !s->hitSpheres.empty()) {
            rolling.push_back(a.id);
        }
    }
    // Anything heavy that runs does as a vehicle: a beast that charges, a horse at the gallop with its rider, a big mech.
    std::vector<Entity> runners;
    for (const auto [e, pos, mover, posture] : reg.view<const Position, const Mover, const Posture>().each()) {
        (void)posture;
        if (pos.level != 0 || mover.vx * mover.vx + mover.vy * mover.vy < rules_.hitSpeed * rules_.hitSpeed / (kThrowSteps * kThrowSteps) ||
            reg.any_of<Mount, Held, Thrown, KnockedDown>(e)) {
            continue;
        }
        const Rider* r = reg.try_get<Rider>(e);
        if (r != nullptr && (r->mount == kNoEntity || !reg.valid(r->mount))) {
            continue;  // a vehicle's own rider: the vehicle does it
        }
        if (massKg(r != nullptr ? r->mount : e) >= rules_.runKg && things_.spawned(e)) {
            runners.push_back(e);
        }
    }
    if (rolling.empty() && runners.empty()) {
        return;
    }
    std::sort(runners.begin(), runners.end());
    bodies_.clear();
    for (const auto [e, pos, posture] : reg.view<const Position, const Posture>().each()) {
        (void)posture;
        if (pos.level == 0 && things_.spawned(e)) {
            bodies_.push_back(e);
        }
    }
    for (const uint32_t id : rolling) {
        const Aircraft* now = aircraft_.find(id);
        if (now == nullptr) {
            continue;
        }
        const AircraftSpec& s = *aircraft_.spec(now->def);
        Ram ram;
        for (size_t i = 0; i + 3 < s.hitSpheres.size(); i += 4) {
            ram.half = std::max(ram.half, std::fabs(s.hitSpheres[i]) + s.hitSpheres[i + 3]);
            ram.wide = std::max(ram.wide, std::fabs(s.hitSpheres[i + 1]) + s.hitSpheres[i + 3]);
        }
        const auto read = [&](const Aircraft& a) {
            ram.x = a.x;
            ram.y = a.y;
            ram.vx = a.vx;
            ram.vy = a.vy;
            ram.dirX = std::cos(a.yaw);
            ram.dirY = std::sin(a.yaw);
            ram.driver = a.rider;
            ram.alone = a.alone;
            ram.kg = std::max(50.0f, throwNumber(defs_.get(a.def), "stats.mass", 500.0f)) + (a.rider != kNoEntity ? rules_.catchKg : 0.0f);
        };
        read(*now);
        near(ram, ram.half + 1.5f, kNoEntity);
        const std::vector<Entity> met = near_;
        for (const Entity e : met) {
            const Aircraft* still = aircraft_.find(id);
            if (still == nullptr || !reg.valid(e)) {
                break;
            }
            read(*still);  // slower for each it has struck
            const float lost = strike(ram, e, rng);
            if (lost > 0.0f) {
                aircraft_.checkSpeed(id, lost);
            }
        }
    }
    for (const Entity runner : runners) {
        if (!reg.valid(runner)) {
            continue;
        }
        const Rider* rider = reg.try_get<Rider>(runner);
        const Entity beast = rider != nullptr ? rider->mount : runner;
        Ram ram;
        const Position& at = reg.get<Position>(runner);
        const Mover& mover = reg.get<Mover>(runner);
        ram.x = at.x;
        ram.y = at.y;
        ram.vx = mover.vx * kThrowSteps;
        ram.vy = mover.vy * kThrowSteps;
        const float speed = std::max(0.01f, throwLen(ram.vx, ram.vy));
        ram.dirX = ram.vx / speed;
        ram.dirY = ram.vy / speed;
        ram.driver = runner;
        ram.beast = true;
        ram.kg = massKg(beast) + (rider != nullptr ? rules_.catchKg : 0.0f);
        // As big as a body of its weight is: a horse of 500 kg is 0.8 m across and 2.2 m long.
        const float size = std::cbrt(ram.kg / 500.0f);
        ram.wide = 0.4f * size;
        ram.half = 1.1f * size;
        near(ram, ram.half + 1.5f, beast);
        const std::vector<Entity> met = near_;
        for (const Entity e : met) {
            if (!reg.valid(e) || !reg.valid(runner)) {
                break;
            }
            const float before = throwLen(ram.vx, ram.vy);
            const float lost = std::min(before, strike(ram, e, rng));
            if (lost <= 0.0f || before < 0.01f) {
                continue;
            }
            // Checked in its stride by the weight it ran into; it picks up its pace again.
            const float keep = (before - lost) / before;
            ram.vx *= keep;
            ram.vy *= keep;
            if (!reg.valid(runner)) {
                break;
            }
            if (Mover* m = reg.try_get<Mover>(runner)) {
                m->vx *= keep;
                m->vy *= keep;
            }
            if (Rider* r = reg.try_get<Rider>(runner)) {
                r->pace *= keep;
            } else {
                Checked& c = reg.get_or_emplace<Checked>(runner);
                c.keep *= keep;
            }
        }
    }
}

// One body struck by something heavy. Momentum is shared by weight: what it gives them, it loses. Returns the metres a second lost.
float ThrowSystem::strike(const Ram& a, Entity pawn, Rng& rng) {
    entt::registry& reg = things_.registry();
    const Position at = reg.get<Position>(pawn);
    float dx = at.x - a.x;
    float dy = at.y - a.y;
    const float c = a.dirX;
    const float sn = a.dirY;
    const float left = dy * c - dx * sn;
    const float d = std::max(0.01f, throwLen(dx, dy));
    dx /= d;
    dy /= d;
    const float speed = throwLen(a.vx, a.vy);
    // How fast it closes on them, against their own walking.
    const Mover* mover = reg.try_get<Mover>(pawn);
    const float theirX = mover != nullptr ? mover->vx * kThrowSteps : 0.0f;
    const float theirY = mover != nullptr ? mover->vy * kThrowSteps : 0.0f;
    const float closing = ((a.vx - theirX) * a.vx + (a.vy - theirY) * a.vy) / std::max(0.01f, speed);
    const bool toward = dx * a.vx + dy * a.vy > 0.0f;
    const bool dead = reg.all_of<Health>(pawn) && reg.get<Health>(pawn).dead;
    const bool down = dead || health_.incapacitated(pawn) || reg.all_of<KnockedDown>(pawn);
    const RunDown* was = reg.try_get<RunDown>(pawn);
    if (was != nullptr && time_.steps < was->until) {
        return 0.0f;
    }
    const float body = massKg(pawn);
    // Slow, or a driver of the computer's among its own: they are shoved out of the way, a step to the side.
    const Entity driver = a.driver;
    const bool enemies = driver != kNoEntity && reg.valid(driver) && fighters_.sideOf(driver) != fighters_.sideOf(pawn) && !reg.any_of<Visitor, Prisoner>(pawn);
    const bool minds = a.alone || (driver != kNoEntity && reg.valid(driver) && !reg.all_of<PlayerControl>(driver) &&
                                   (friends(driver, pawn) || (reg.all_of<Rider>(driver) && !reg.all_of<Animal>(pawn) && !(enemies && ridesDown(reg, driver)))));
    if (a.beast && (minds || down || a.kg < 2.0f * body)) {
        return 0.0f;  // on its feet it steps over and round, as ever
    }
    if (!toward || closing < rules_.hitSpeed || minds) {
        if (!down && !a.beast) {
            const float side = left >= 0.0f ? 1.0f : -1.0f;
            const float shove = std::min(0.22f, 0.03f + 0.012f * speed);
            combat_.motion().sweep(pawn, (-sn * side + 0.4f * dx) * shove, (c * side + 0.4f * dy) * shove);
        }
        return 0.0f;
    }
    const float push = (1.0f + rules_.give) * closing;
    const float given = push * a.kg / (a.kg + body);   // what the body gets...
    const float lost = push * body / (a.kg + body);    // ...and what struck it loses
    reg.emplace_or_replace<RunDown>(pawn, RunDown{time_.steps + rules_.runDownSteps});
    ++runDowns_;
    tell(pawn, driver, a.beast ? "beast" : "vehicle", closing, map_.heightAt(at.x, at.y, Map::footLevel(at.level)) + 0.8f);
    if (down) {
        hurt(pawn, 0.6f * impactDamage(closing), driver, rng);  // over them: crushed, not thrown
        return 0.3f * lost;
    }
    const float ux = a.vx / speed;
    const float uy = a.vy / speed;
    const float side = std::clamp(left, -1.0f, 1.0f);
    if (given > rules_.throwSpeed && !reg.all_of<Mount>(pawn)) {
        fling(pawn, ux * given - sn * side * 0.35f * given, uy * given + c * side * 0.35f * given, std::min(rules_.liftMost, rules_.lift * given), 0.9f,
              a.beast ? ThrowCause::Beast : ThrowCause::Vehicle, driver);
    }
    hurt(pawn, impactDamage(given), driver, rng);
    return lost;
}

// ---- Each step ------------------------------------------------------------------------------------------------------

void ThrowSystem::step(Rng& rng) {
    entt::registry& reg = things_.registry();
    const auto each = [&](auto&& go) {
        std::sort(order_.begin(), order_.end());
        things_.dropStill(order_);
        const std::vector<Entity> todo = order_;
        for (const Entity e : todo) {
            if (reg.valid(e)) {
                go(e);
            }
        }
    };
    if (things_.stopped()) {
        // Only whom the one time runs for has thrown, until they strike something (abilities.md "Time stop").
        order_.clear();
        for (const Entity e : reg.view<Thrown>()) {
            if (!things_.hangs(e)) {
                order_.push_back(e);
            }
        }
        each([&](Entity e) {
            if (!reg.all_of<Thrown>(e)) {
                return;
            }
            flyStep(e, rng);
            const Thrown* t = reg.valid(e) ? reg.try_get<Thrown>(e) : nullptr;
            if (t == nullptr || t->bounces > 0 || t->last != kNoEntity) {
                things_.hang(e);
            }
        });
        return;
    }
    order_.clear();
    for (const Entity e : reg.view<Grab>()) {
        if (reg.get<Grab>(e).step > 0) {
            order_.push_back(e);
        }
    }
    each([&](Entity e) { grabStep(e, rng); });
    // Held by a beast that is no longer there: let go.
    order_.clear();
    for (const auto [e, h] : reg.view<const Held>().each()) {
        if (h.flown) {
            continue;  // FlightSystem's
        }
        if (!grabbing(h.by) || reg.get<Grab>(h.by).prey != e) {
            order_.push_back(e);
        }
    }
    each([&](Entity e) {
        Grab lost;
        lost.prey = e;
        dropPrey(kNoEntity, GrabSpec{}, lost);
    });
    order_.clear();
    for (const auto [e, c] : reg.view<Checked>().each()) {
        c.keep += 1.0f / kThrowSteps;  // back to its pace within a second
        if (c.keep >= 1.0f) {
            order_.push_back(e);
        }
    }
    each([&](Entity e) { reg.remove<Checked>(e); });
    vehicleStep(rng);
    order_.clear();
    for (const auto [e, r] : reg.view<const RunDown>().each()) {
        if (time_.steps >= r.until) {
            order_.push_back(e);
        }
    }
    each([&](Entity e) { reg.remove<RunDown>(e); });
    order_.clear();
    for (const Entity e : reg.view<Thrown>()) {
        order_.push_back(e);
    }
    each([&](Entity e) {
        if (reg.all_of<Thrown>(e)) {
            flyStep(e, rng);
        }
    });
}

void ThrowSystem::hashThing(Entity e, StateHasher& h) const {
    const entt::registry& reg = things_.registry();
    if (const Thrown* t = reg.try_get<Thrown>(e)) {
        h.add(t->vx);
        h.add(t->vy);
        h.add(t->vz);
        h.add(t->z);
        h.add(static_cast<int>(t->cause));
        h.add(static_cast<uint64_t>(entt::to_integral(t->by)));
        h.add(static_cast<uint64_t>(entt::to_integral(t->last)));
        h.add(t->steps);
        h.add(t->still);
        h.add(t->bounces);
    }
    if (const Held* held = reg.try_get<Held>(e)) {
        h.add(static_cast<uint64_t>(entt::to_integral(held->by)));
        h.add(held->z);
        h.add(held->flown);
        h.add(held->mind);
    }
    if (const Grab* g = reg.try_get<Grab>(e)) {
        h.add(static_cast<uint64_t>(entt::to_integral(g->prey)));
        h.add(g->step);
        h.add(g->readyAt);
        h.add(g->caught);
        h.add(g->health);
        h.add(g->slide);
    }
    if (const RunDown* r = reg.try_get<RunDown>(e)) {
        h.add(r->until);
    }
    if (const Checked* c = reg.try_get<Checked>(e)) {
        h.add(c->keep);
    }
}

}  // namespace colony
