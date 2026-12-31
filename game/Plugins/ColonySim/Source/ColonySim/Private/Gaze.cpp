// Creatures that hurt with a look: docs/design/onlooker.md "What its eyes do".
#include "ColonySim/Gaze.h"

#include "ColonySim/BodyMass.h"
#include "ColonySim/Clock.h"
#include "ColonySim/ColdFlow.h"
#include "ColonySim/Combat.h"
#include "ColonySim/Defs.h"
#include "ColonySim/Events.h"
#include "ColonySim/Explosives.h"
#include "ColonySim/Fire.h"
#include "ColonySim/Frost.h"
#include "ColonySim/Hash.h"
#include "ColonySim/Health.h"
#include "ColonySim/Map.h"
#include "ColonySim/Movement.h"
#include "ColonySim/Random.h"
#include "ColonySim/Resonance.h"
#include "ColonySim/Riding.h"
#include "ColonySim/Things.h"
#include "ColonySim/Thrown.h"

#include <algorithm>
#include <cmath>
#include <utility>

namespace colony {

namespace {

constexpr float kGazeSteps = static_cast<float>(kStepsPerRealSecondAt1x);
constexpr float kGazeWide = 0.55f;    // metres round where it looks that anybody warned of it wants to be out of
constexpr float kGazeTurn = 0.35f;    // cosine: it doesn't look at what is behind its back
constexpr CellPos kGazeNowhere{-1, -1, 0};
constexpr const char* kGazeRays[kRayKinds] = {"burn", "cold", "shove", "rot"};

float gazeLen(float x, float y, float z) { return std::sqrt(x * x + y * y + z * z); }

bool gazeDead(const entt::registry& reg, Entity who) {
    const Health* h = reg.try_get<Health>(who);
    return h != nullptr && h->dead;
}

// Goes no further than `most` towards a place.
void gazeFollow(GazeEye& e, float x, float y, float z, float most) {
    const float dx = x - e.x;
    const float dy = y - e.y;
    const float dz = z - e.z;
    const float d = gazeLen(dx, dy, dz);
    const float k = d > most ? most / d : 1.0f;
    e.x += dx * k;
    e.y += dy * k;
    e.z += dz * k;
}

}  // namespace

const char* rayName(RayKind kind) { return kGazeRays[static_cast<int>(kind)]; }

int64_t GazeSystem::now() const { return time_.steps; }

GazeSystem::GazeSystem(Things& things, Map& map, CombatSystem& combat, HealthSystem& health, Fire& fire, FrostSystem& frost, ThrowSystem& thrown,
                       const DefDatabase& defs, const GameTime& time)
    : things_(things), map_(map), combat_(combat), health_(health), fire_(fire), frost_(frost), thrown_(thrown), defs_(defs), time_(time) {
    for (const DefId id : defs.idsOfKind("Things")) {
        const Def& d = defs.get(id);
        if (!d.has("gaze")) {
            continue;
        }
        GazeSpec s;
        const auto num = [&](const char* path, float& out) { out = static_cast<float>(d.number(path, static_cast<double>(out))); };
        const auto steps = [&](const char* path, int& out) {
            out = std::max(1, static_cast<int>(std::lround(d.number(path, static_cast<double>(out) / static_cast<double>(kGazeSteps)) * static_cast<double>(kGazeSteps))));
        };
        num("gaze.range", s.range);
        num("gaze.keep", s.keep);
        num("gaze.follow", s.follow);
        num("gaze.sweep", s.sweep);
        steps("gaze.aimSeconds", s.aimSteps);
        steps("gaze.beamSeconds", s.beamSteps);
        steps("gaze.coolLeast", s.coolLeast);
        steps("gaze.coolMost", s.coolMost);
        steps("gaze.farSeconds", s.farSteps);
        steps("gaze.nearSeconds", s.nearSteps);
        s.coolMost = std::max(s.coolMost, s.coolLeast);
        s.atOnce = std::max(1, static_cast<int>(d.integer("gaze.atOnce", s.atOnce)));
        for (size_t i = 0; i + 2 < d.count("gaze.eyes"); i += 3) {
            s.eyes.push_back(GazeSpec::Eye{static_cast<float>(d.numberAt("gaze.eyes", i)), static_cast<float>(d.numberAt("gaze.eyes", i + 1)), static_cast<float>(d.numberAt("gaze.eyes", i + 2))});
        }
        for (int k = 0; k < kRayKinds; ++k) {
            const std::string at = std::string("gaze.") + kGazeRays[k];
            if (!d.has(at.c_str())) {
                continue;
            }
            GazeSpec::Ray r;
            r.kind = static_cast<RayKind>(k);
            r.power = static_cast<float>(d.number((at + ".power").c_str()));
            r.penetration = static_cast<float>(d.number((at + ".penetration").c_str()));
            r.damage = defs.idOf("DamageTypes", d.text((at + ".damage").c_str(), r.kind == RayKind::Rot ? "Acid" : "Burn"));
            s.rays.push_back(r);
        }
        if (!s.eyes.empty() && !s.rays.empty()) {
            specs_.emplace(id.value, std::move(s));
        }
    }
}

const GazeSpec* GazeSystem::specOf(Entity pawn) const {
    if (specs_.empty() || !things_.registry().valid(pawn)) {
        return nullptr;
    }
    const Thing* thing = things_.registry().try_get<Thing>(pawn);
    const auto it = thing != nullptr ? specs_.find(thing->def.value) : specs_.end();
    return it != specs_.end() ? &it->second : nullptr;
}

const Gazer* GazeSystem::of(Entity pawn) const {
    return things_.registry().valid(pawn) ? things_.registry().try_get<Gazer>(pawn) : nullptr;
}

Gazer& GazeSystem::on(Entity pawn) { return things_.registry().get_or_emplace<Gazer>(pawn); }

bool GazeSystem::eyeAt(Entity pawn, const GazeSpec& spec, int stalk, float& x, float& y, float& z) const {
    const entt::registry& reg = things_.registry();
    if (!reg.valid(pawn) || !reg.all_of<Position, Posture>(pawn) || stalk < 0 || stalk >= static_cast<int>(spec.eyes.size())) {
        return false;
    }
    const Position& at = reg.get<Position>(pawn);
    const Posture& way = reg.get<Posture>(pawn);
    const GazeSpec::Eye& e = spec.eyes[static_cast<size_t>(stalk)];
    x = at.x + e.ahead * way.facingX - e.left * way.facingY;
    y = at.y + e.ahead * way.facingY + e.left * way.facingX;
    z = map_.heightAt(at.x, at.y, Map::footLevel(at.level)) + combat_.liftOf(pawn) + e.up;
    return true;
}

bool GazeSystem::sees(Entity pawn, Entity target) const {
    const GazeSpec* spec = specOf(pawn);
    const entt::registry& reg = things_.registry();
    float tx = 0.0f, ty = 0.0f, tz = 0.0f;
    if (spec == nullptr || !reg.valid(target) || !reg.all_of<Position>(target) || !things_.spawned(target) || gazeDead(reg, target) || !combat_.aimPoint(target, tx, ty, tz)) {
        return false;
    }
    const Position& at = reg.get<Position>(pawn);
    if (reg.get<Position>(target).level != at.level || gazeLen(tx - at.x, ty - at.y, 0.0f) > spec->range) {
        return false;
    }
    // From the first of its eyes, the highest: somebody behind a low wall isn't safe from it.
    float x = 0.0f, y = 0.0f, z = 0.0f;
    if (!eyeAt(pawn, *spec, 0, x, y, z)) {
        return false;
    }
    return combat_.trace(x, y, z, tx, ty, tz, at.level, pawn, kGazeNowhere, false).kind == ProjectileHitKind::None;
}

bool GazeSystem::lookAt(Entity pawn, const std::vector<Entity>& who, Rng& rng) {
    const GazeSpec* spec = specOf(pawn);
    if (spec == nullptr || who.empty()) {
        return false;
    }
    Gazer& g = on(pawn);
    if (now() < g.nextAt || static_cast<int>(g.eyes.size()) >= spec->atOnce) {
        return false;
    }
    // Two eyes on one, if there is one; the second looks at somebody else when there are more.
    const Entity target = who[g.eyes.empty() || who.size() == 1 ? 0 : 1 + rng.below(static_cast<uint32_t>(who.size() - 1))];
    const entt::registry& reg = things_.registry();
    const Position& at = reg.get<Position>(pawn);
    const Posture& way = reg.get<Posture>(pawn);
    float tx = 0.0f, ty = 0.0f, tz = 0.0f;
    if (!sees(pawn, target) || !combat_.aimPoint(target, tx, ty, tz)) {
        return false;
    }
    const float d = std::max(0.01f, gazeLen(tx - at.x, ty - at.y, 0.0f));
    if (((tx - at.x) * way.facingX + (ty - at.y) * way.facingY) / d < kGazeTurn) {
        return false;
    }
    GazeEye e;
    // Any eye that is free, on the side they are on when there is a side to it.
    const int n = static_cast<int>(spec->eyes.size());
    const int first = static_cast<int>(rng.below(static_cast<uint32_t>(n)));
    e.stalk = first;
    for (int k = 0; k < n; ++k) {
        const int i = (first + k) % n;
        if (std::none_of(g.eyes.begin(), g.eyes.end(), [i](const GazeEye& o) { return o.stalk == i; })) {
            e.stalk = i;
            break;
        }
    }
    int kind = static_cast<int>(rng.below(static_cast<uint32_t>(spec->rays.size())));
    if (static_cast<int>(spec->rays[static_cast<size_t>(kind)].kind) == g.lastKind && spec->rays.size() > 1) {
        kind = (kind + 1) % static_cast<int>(spec->rays.size());  // never the same twice running
    }
    e.kind = spec->rays[static_cast<size_t>(kind)].kind;
    e.target = target;
    e.x = tx;
    e.y = ty;
    e.z = tz;
    e.endX = tx;
    e.endY = ty;
    e.endZ = tz;
    g.lastKind = static_cast<int>(e.kind);
    ++g.looks;
    ++looks_;
    g.eyes.push_back(e);
    // The second follows close on the first; then it rests its eyes.
    g.nextAt = now() + (static_cast<int>(g.eyes.size()) < spec->atOnce
                            ? 6 + static_cast<int>(rng.below(12))
                            : spec->aimSteps + spec->beamSteps + spec->coolLeast + static_cast<int>(rng.below(static_cast<uint32_t>(spec->coolMost - spec->coolLeast + 1))));
    tell(pawn, e, "aim", target, static_cast<float>(spec->aimSteps) / kGazeSteps);
    return true;
}

void GazeSystem::tell(Entity pawn, const GazeEye& eye, const char* what, Entity target, float amount) {
    if (events_ == nullptr) {
        return;
    }
    Event e;
    e.type = EventType::Gaze;
    e.thing = pawn;
    e.def = things_.registry().get<Thing>(pawn).def;
    e.target = target;
    e.count = eye.stalk;
    e.part = static_cast<int>(eye.kind);
    e.amount = amount;
    e.x = eye.endX;
    e.y = eye.endY;
    e.z = eye.endZ;
    e.cell = CellPos{static_cast<int>(std::floor(eye.endX)), static_cast<int>(std::floor(eye.endY)), things_.registry().get<Position>(pawn).level};
    e.message = what;
    events_->push_back(std::move(e));
}

void GazeSystem::step(Rng& rng) {
    if (specs_.empty()) {
        return;
    }
    entt::registry& reg = things_.registry();
    std::vector<Entity> all;
    for (const auto [e, g] : reg.view<Gazer>().each()) {
        if (!g.eyes.empty()) {
            all.push_back(e);
        }
    }
    std::sort(all.begin(), all.end());
    for (const Entity pawn : all) {
        const GazeSpec* spec = specOf(pawn);
        if (spec == nullptr || !things_.spawned(pawn) || health_.incapacitated(pawn) || reg.any_of<KnockedDown, Stunned, Held>(pawn) || thrown_.flying(pawn)) {
            reg.get<Gazer>(pawn).eyes.clear();  // its eyes are its own no longer
            continue;
        }
        std::vector<GazeEye> eyes = std::move(reg.get<Gazer>(pawn).eyes);  // what a ray does may move components about
        for (GazeEye& eye : eyes) {
            ++eye.step;
            float tx = eye.x, ty = eye.y, tz = eye.z;
            const bool there = reg.valid(eye.target) && things_.spawned(eye.target) && !gazeDead(reg, eye.target) && combat_.aimPoint(eye.target, tx, ty, tz);
            if (eye.phase == GazePhase::Aim) {
                gazeFollow(eye, tx, ty, tz, spec->follow / kGazeSteps);
                eye.endX = eye.x;
                eye.endY = eye.y;
                eye.endZ = eye.z;
                if (!there) {
                    eye.step = spec->beamSteps + 1;
                    eye.phase = GazePhase::Beam;  // nobody there any more: it lets go
                    continue;
                }
                if (eye.step >= spec->aimSteps) {
                    eye.phase = GazePhase::Beam;
                    eye.step = 0;
                    tell(pawn, eye, "beam", eye.target, static_cast<float>(spec->beamSteps) / kGazeSteps);
                }
                continue;
            }
            if (there) {
                gazeFollow(eye, tx, ty, tz, spec->sweep / kGazeSteps);
            }
            if (eye.step <= spec->beamSteps) {
                burn(pawn, *spec, eye, rng);
            }
        }
        std::erase_if(eyes, [spec](const GazeEye& e) { return e.phase == GazePhase::Beam && e.step > spec->beamSteps; });
        if (Gazer* g = reg.try_get<Gazer>(pawn)) {
            g->eyes = std::move(eyes);
        }
    }
}

void GazeSystem::burn(Entity pawn, const GazeSpec& spec, GazeEye& eye, Rng& rng) {
    float x = 0.0f, y = 0.0f, z = 0.0f;
    if (!eyeAt(pawn, spec, eye.stalk, x, y, z)) {
        return;
    }
    float dx = eye.x - x;
    float dy = eye.y - y;
    float dz = eye.z - z;
    const float d = std::max(0.05f, gazeLen(dx, dy, dz));
    dx /= d;
    dy /= d;
    dz /= d;
    const float far = spec.range + 4.0f;
    const int level = things_.registry().get<Position>(pawn).level;
    const auto ray = std::find_if(spec.rays.begin(), spec.rays.end(), [&eye](const GazeSpec::Ray& r) { return r.kind == eye.kind; });
    if (ray == spec.rays.end()) {
        return;
    }
    const TraceHit hit = combat_.trace(x, y, z, x + dx * far, y + dy * far, z + dz * far, level, pawn, kGazeNowhere, true, nullptr, true);
    float t = hit.kind != ProjectileHitKind::None ? hit.t : 1.0f;
    float dome = 1.0f;
    if (domes_ && domes_(x, y, z, x + dx * far * t, y + dy * far * t, z + dz * far * t, pawn, eye.struck ? 0.0f : ray->power, dome)) {
        t *= dome;
        eye.struck = true;  // it spends itself on the field
        eye.endX = x + dx * far * t;
        eye.endY = y + dy * far * t;
        eye.endZ = z + dz * far * t;
        return;
    }
    eye.endX = x + dx * far * t;
    eye.endY = y + dy * far * t;
    eye.endZ = z + dz * far * t;
    if (hit.kind == ProjectileHitKind::Pawn && hit.thing != kNoEntity) {
        if (!eye.struck && !combat_.rollLocked(hit.thing)) {
            eye.struck = true;
            touch(pawn, *ray, eye, hit.thing, hit.part, dx, dy, rng);
        }
        return;
    }
    if (hit.kind != ProjectileHitKind::None && !eye.landed) {
        eye.landed = true;
        tell(pawn, eye, "land");
        if (eye.kind == RayKind::Burn) {
            fire_.ignite(CellPos{static_cast<int>(std::floor(eye.endX - dx * 0.1f)), static_cast<int>(std::floor(eye.endY - dy * 0.1f)), level});
        }
    }
}

void GazeSystem::touch(Entity pawn, const GazeSpec::Ray& ray, GazeEye& eye, Entity who, int part, float dx, float dy, Rng& rng) {
    entt::registry& reg = things_.registry();
    ++hits_;
    combat_.noteHurt(who, pawn);
    tell(pawn, eye, "hit", who, ray.power);
    if (eye.kind == RayKind::Cold) {
        frost_.touch(who, ray.power, cold::Vec{dx, dy, 0.0f});
        return;
    }
    if (eye.kind == RayKind::Shove) {
        const float kg = std::max(5.0f, bodyMassKg(defs_.get(reg.get<Thing>(who).def)));
        const float speed = ray.power * std::clamp(std::sqrt(75.0f / kg), 0.25f, 1.25f);
        thrown_.fling(who, dx * speed, dy * speed, 0.42f * speed, 0.9f, ThrowCause::Mind, pawn);
        return;
    }
    const Position from = reg.get<Position>(pawn);
    if (part < 0 || !health_.hasPart(who, part)) {
        part = combat_.hitboxPart(who, "torso");
    }
    if (part < 0) {
        health_.applyDamage(who, ray.damage, ray.power, -1, rng);
        return;
    }
    const uint64_t seed = (static_cast<uint64_t>(rng.next()) << 32) ^ rng.next();
    const PawnHitResult result = combat_.hitPawn(who, part, ray.damage, ray.power, ray.penetration, seed, HitFrom{true, from.x, from.y, true});
    if (!result.deflected) {
        health_.applyHit(who, result.damageType, result.amount, result.part);
    }
    combat_.wearApparel(who, result);
}

void GazeSystem::warn(std::vector<GrenadeDanger>& out) const {
    const entt::registry& reg = things_.registry();
    for (const auto [pawn, g, at] : reg.view<const Gazer, const Position>().each()) {
        const GazeSpec* spec = specOf(pawn);
        if (spec == nullptr) {
            continue;
        }
        for (const GazeEye& e : g.eyes) {
            if (e.phase != GazePhase::Aim) {
                continue;
            }
            GrenadeDanger d;
            d.grenade = pawn;
            d.thrower = pawn;
            d.charged = true;
            d.mustSee = true;
            d.x = e.x;
            d.y = e.y;
            d.z = e.z;
            d.level = at.level;
            d.radius = kGazeWide;
            d.stepsToBlast = std::max(1, spec->aimSteps - e.step);
            d.age = e.step;
            eyeAt(pawn, *spec, e.stalk, d.seeX, d.seeY, d.seeZ);
            out.push_back(d);
        }
    }
}

void GazeSystem::hashThing(Entity e, StateHasher& h) const {
    const Gazer* g = things_.registry().try_get<Gazer>(e);
    if (g == nullptr) {
        return;
    }
    h.add(static_cast<int>(g->eyes.size()));
    for (const GazeEye& eye : g->eyes) {
        h.add(eye.stalk);
        h.add(static_cast<int>(eye.kind) * 2 + static_cast<int>(eye.phase));
        h.add(eye.step);
        h.add(eye.x);
        h.add(eye.y);
        h.add(eye.z);
    }
    h.add(g->nextAt);
    h.add(g->closeAt);
    h.add(g->farAt);
    h.add(g->looks);
}

}  // namespace colony
