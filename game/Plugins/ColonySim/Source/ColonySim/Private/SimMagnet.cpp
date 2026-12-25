// The magnet gauntlets and the crash-landing pods, the Sim's side (sneed 2026-12-09; docs/design/magnet-gauntlets.md,
// docs/design/crash-landing.md). A gauntlet "shot" goes through CombatSystem's magnet hook to magnetShot: it flings
// the held thing, shocks a pawn at arm's reach, or pulls in a thing near the aim. magnetStep lands flung things, lets
// go when the wearer can't hold on, and counts the colonists out of their pods.
#include "ColonySim/Clock.h"
#include "ColonySim/Combat.h"
#include "ColonySim/Fighters.h"
#include "ColonySim/Health.h"
#include "ColonySim/Magnet.h"
#include "ColonySim/Sim.h"
#include "ColonySim/Things.h"

#include <algorithm>
#include <cmath>
#include <string>

namespace colony {

namespace {

// What a flung thing is made of, for its impact sound (MagnetImpact `message`).
std::string magnetMaterialOf(const Def& def) {
    const std::string name = def.defName();
    const auto has = [&](const char* part) { return name.find(part) != std::string::npos; };
    const std::string stuff = def.text("stuffProps.categories.0");
    if (stuff == "Metallic" || has("Steel") || has("Plasteel") || has("Uranium") || has("Gold") || has("Silver") ||
        has("Component") || has("Gun_") || has("Slag") || has("Copper")) {
        return "metal";
    }
    if (stuff == "Stony" || has("Chunk") || has("Blocks")) {
        return "stone";
    }
    if (stuff == "Woody" || has("Wood")) {
        return "wood";
    }
    if (stuff == "Fabric" || stuff == "Leathery" || has("Meat") || has("Leather") || has("Cloth") || has("Meal") ||
        has("Raw") || has("Corpse") || has("Wool") || has("Hay")) {
        return "soft";
    }
    return "crate";
}

}  // namespace

float Sim::magnetItemKg(Entity item) const {
    const entt::registry& reg = things_->registry();
    if (!reg.valid(item) || !reg.all_of<Thing>(item)) {
        return 0.0f;
    }
    const StackCount* stack = reg.try_get<StackCount>(item);
    return static_cast<float>(defs_->get(reg.get<Thing>(item).def).number("stats.mass", 0.0)) *
           static_cast<float>(stack != nullptr ? stack->count : 1);
}

bool Sim::magnetHolding(Entity pawn, Entity* item, float* kg) const {
    const MagnetHold* hold = things_->registry().valid(pawn) ? things_->registry().try_get<MagnetHold>(pawn) : nullptr;
    if (hold == nullptr || !things_->registry().valid(hold->item)) {
        return false;
    }
    if (item != nullptr) *item = hold->item;
    if (kg != nullptr) *kg = hold->kg;
    return true;
}

Entity Sim::magnetShot(Entity pawn, DefId weapon, float ox, float oy, float oz, int level, CellPos startCell, float x, float y,
                       float z, bool player) {
    entt::registry& reg = things_->registry();
    if (!reg.valid(pawn) || !reg.all_of<Position>(pawn)) {
        return kNoEntity;
    }
    const Position at = reg.get<Position>(pawn);

    // 1. A held thing is flung: the same energy whatever it weighs, so a light one flies fast and a heavy one is lobbed.
    if (MagnetHold* hold = reg.try_get<MagnetHold>(pawn); hold != nullptr && reg.valid(hold->item)) {
        const float top = combat_->bulletSpeed(weapon);  // metres per step: the lightest thing's speed
        const float speed = magnetLaunchSpeed(hold->kg) / static_cast<float>(kStepsPerRealSecondAt1x);
        const float scale = top > 0.0f ? std::clamp(speed / top, 0.01f, 1.0f) : 1.0f;
        const Entity shot = combat_->launchMagnet(pawn, weapon, ox, oy, oz, level, startCell, x, y, z, scale,
                                                  magnetDamageFactor(hold->kg), player, rng_);
        if (shot == kNoEntity) {
            return kNoEntity;
        }
        MagnetFlung flung;
        flung.projectile = shot;
        flung.x = ox;
        flung.y = oy;
        flung.z = oz;
        flung.level = level;
        flung.kg = hold->kg;
        reg.emplace_or_replace<MagnetFlung>(hold->item, flung);
        reg.remove<MagnetHold>(pawn);
        return shot;
    }

    // 2. A pawn at arm's reach toward the aim is shocked: a blunt jolt, and a machine's first one stuns it.
    {
        Entity best = kNoEntity;
        float bestD = kMagnetShockReach * kMagnetShockReach;
        const float ax = x - at.x;
        const float ay = y - at.y;
        const float aimLen = std::sqrt(ax * ax + ay * ay);
        for (const auto [other, pos, thing] : reg.view<const Position, const Thing>().each()) {
            if (other == pawn || thing.category != ThingCategory::Pawn || pos.level != at.level || !health_->tracks(other) ||
                reg.get<Health>(other).dead) {
                continue;
            }
            const float dx = pos.x - at.x;
            const float dy = pos.y - at.y;
            const float d = dx * dx + dy * dy;
            // In front, toward where it aims (within about 60 degrees of it).
            if (d > bestD || (aimLen > 0.3f && dx * ax + dy * ay < 0.5f * std::sqrt(d) * aimLen)) {
                continue;
            }
            // Only one it fights: the player's own aim decides, an AI shocks its target's kind (any other faction).
            const Faction* mine = reg.try_get<Faction>(pawn);
            const Faction* theirs = reg.try_get<Faction>(other);
            if (!player && mine != nullptr && theirs != nullptr && mine->id == theirs->id) {
                continue;
            }
            if (player && aimLen > 0.0f) {
                // The crosshair must be on or past it, not on the ground short of it.
                const float along = (dx * ax + dy * ay) / aimLen;
                if (aimLen + 0.6f < along) {
                    continue;
                }
            }
            best = other;
            bestD = d;
        }
        if (best != kNoEntity) {
            const Def& victim = defs_->get(reg.get<Thing>(best).def);
            const bool machine = victim.flag("race.mechanical") || victim.text("race.intelligence") == "Mechanoid";
            int stunned = 0;
            if (machine && !reg.all_of<MagnetAdapted>(best)) {
                reg.emplace_or_replace<Stunned>(best, Stunned{kMagnetStunSteps});
                reg.emplace<MagnetAdapted>(best);
                stunned = 1;
            } else if (machine) {
                stunned = 2;
            }
            const DefId blunt = defs_->idOf("DamageTypes", "Blunt");
            if (blunt.valid()) {
                combat_->hurtPawn(best, blunt, kMagnetShockDamage, rng_);
            }
            const Position& vp = reg.get<Position>(best);
            Event e;
            e.type = EventType::MagnetShock;
            e.thing = pawn;
            e.target = best;
            e.def = weapon;
            e.x = vp.x;
            e.y = vp.y;
            e.z = map_.heightAt(vp.x, vp.y, Map::footLevel(vp.level)) + 1.1f;
            e.cell = cellOf(vp);
            e.count = stunned;
            e.amount = kMagnetShockDamage;
            events_.push_back(e);
            return kNoEntity;
        }
    }

    // 3. Nothing held, nobody in reach: pull in a thing of 5 to 100 kg (a heavier stack gives up as many as it can). The
    // player's is the one nearest the crosshair; an AI's the nearest to it.
    Entity best = kNoEntity;
    float bestScore = 1e30f;
    const int r = static_cast<int>(std::ceil(kMagnetGrabReach));
    const CellPos c0 = cellOf(at);
    for (int dy = -r; dy <= r; ++dy) {
        for (int dx = -r; dx <= r; ++dx) {
            const CellPos cell{c0.x + dx, c0.y + dy, at.level};
            if (!map_.inBounds(cell) || static_cast<float>(dx * dx + dy * dy) > kMagnetGrabReach * kMagnetGrabReach) {
                continue;
            }
            for (const Entity item : things_->itemsAt(cell)) {
                const float unit = magnetItemKg(item) / static_cast<float>(std::max(1, reg.all_of<StackCount>(item) ? reg.get<StackCount>(item).count : 1));
                if (unit <= 0.0f || unit > kMagnetMaxKg || magnetItemKg(item) < kMagnetMinKg) {
                    continue;
                }
                const float cx = static_cast<float>(cell.x) + 0.5f;
                const float cy = static_cast<float>(cell.y) + 0.5f;
                float score = 0.0f;
                if (player) {
                    score = (cx - x) * (cx - x) + (cy - y) * (cy - y);
                    if (score > kMagnetAimSlack * kMagnetAimSlack) {
                        continue;
                    }
                } else {
                    score = (cx - at.x) * (cx - at.x) + (cy - at.y) * (cy - at.y);
                }
                if (score < bestScore) {
                    best = item;
                    bestScore = score;
                }
            }
        }
    }
    if (best == kNoEntity) {
        return kNoEntity;
    }
    const Position from = reg.get<Position>(best);
    const int count = reg.all_of<StackCount>(best) ? reg.get<StackCount>(best).count : 1;
    const float unit = magnetItemKg(best) / static_cast<float>(std::max(1, count));
    // Up to 100 kg, and never more than one stack holds (a split-off part is one stack).
    const int stackLimit = std::max(1, static_cast<int>(defs_->get(reg.get<Thing>(best).def).number("stackLimit", 75.0)));
    const int take = std::min({count, stackLimit, static_cast<int>(std::floor(kMagnetMaxKg / unit))});
    Entity item = best;
    if (take < count) {
        item = things_->splitOff(best, take);
        if (item == kNoEntity) {
            return kNoEntity;
        }
    } else {
        things_->despawn(best);
    }
    const float kg = magnetItemKg(item);
    reg.emplace_or_replace<MagnetHold>(pawn, MagnetHold{item, kg});
    Event e;
    e.type = EventType::MagnetGrabbed;
    e.thing = pawn;
    e.target = item;
    e.def = reg.get<Thing>(item).def;
    e.count = take;
    e.amount = kg;
    e.x = from.x;
    e.y = from.y;
    e.z = map_.heightAt(from.x, from.y, Map::footLevel(from.level));
    e.cell = cellOf(from);
    events_.push_back(e);
    return kNoEntity;
}

bool Sim::magnetPutDown(Entity item, float x, float y, int level) {
    // The nearest open ground to (x, y), out to 3 cells.
    const CellPos c0{static_cast<int>(std::floor(x)), static_cast<int>(std::floor(y)), level};
    for (int ring = 0; ring <= 3; ++ring) {
        for (int dy = -ring; dy <= ring; ++dy) {
            for (int dx = -ring; dx <= ring; ++dx) {
                if (std::max(std::abs(dx), std::abs(dy)) != ring) {
                    continue;
                }
                const CellPos cell{c0.x + dx, c0.y + dy, level};
                if (map_.walkable(cell) && things_->spawnAt(item, cell)) {
                    return true;
                }
            }
        }
    }
    return false;
}

void Sim::magnetStep() {
    entt::registry& reg = things_->registry();
    // Flung things: follow the projectile; when it is gone (it struck something or came down) the thing lies there.
    std::vector<Entity> flying;
    for (const Entity item : reg.view<MagnetFlung>()) {
        flying.push_back(item);
    }
    std::sort(flying.begin(), flying.end());
    for (const Entity item : flying) {
        MagnetFlung& f = reg.get<MagnetFlung>(item);
        if (reg.valid(f.projectile) && reg.all_of<Projectile>(f.projectile)) {
            const Projectile& p = reg.get<Projectile>(f.projectile);
            f.x = p.x;
            f.y = p.y;
            f.z = p.z;
            f.level = p.level;
            continue;
        }
        const MagnetFlung done = f;
        reg.remove<MagnetFlung>(item);
        if (!magnetPutDown(item, done.x, done.y, done.level)) {
            things_->destroy(item);  // nowhere to lie (off the map): gone
            continue;
        }
        const Position& lay = reg.get<Position>(item);
        Event e;
        e.type = EventType::MagnetImpact;
        e.target = item;
        e.def = reg.get<Thing>(item).def;
        e.x = done.x;
        e.y = done.y;
        e.z = std::max(done.z, map_.heightAt(done.x, done.y));
        e.cell = cellOf(lay);
        e.amount = magnetMomentum(done.kg);
        e.message = magnetMaterialOf(defs_->get(e.def));
        events_.push_back(e);
    }
    // Holders who can't hold on: downed, dead, off the map or no longer wearing the gauntlets in their hands.
    std::vector<Entity> holders;
    for (const Entity pawn : reg.view<MagnetHold>()) {
        holders.push_back(pawn);
    }
    std::sort(holders.begin(), holders.end());
    for (const Entity pawn : holders) {
        const MagnetHold hold = reg.get<MagnetHold>(pawn);
        const Gear* gear = reg.try_get<Gear>(pawn);
        const bool armed = gear != nullptr && gear->weapon != kNoEntity && reg.valid(gear->weapon) &&
                           combat_->isMagnet(reg.get<Thing>(gear->weapon).def);
        const Position* at = reg.try_get<Position>(pawn);
        if (armed && at != nullptr && !health_->incapacitated(pawn) && reg.valid(hold.item)) {
            continue;
        }
        reg.remove<MagnetHold>(pawn);
        if (!reg.valid(hold.item)) {
            continue;
        }
        if (at == nullptr || !magnetPutDown(hold.item, at->x, at->y, at->level)) {
            things_->destroy(hold.item);
            continue;
        }
        Event e;
        e.type = EventType::MagnetDropped;
        e.thing = pawn;
        e.target = hold.item;
        e.cell = cellOf(reg.get<Position>(hold.item));
        events_.push_back(e);
    }
}

void Sim::podStep() {
    entt::registry& reg = things_->registry();
    std::vector<Entity> inside;
    for (const Entity pawn : reg.view<InPod>()) {
        inside.push_back(pawn);
    }
    std::sort(inside.begin(), inside.end());
    for (const Entity pawn : inside) {
        InPod& p = reg.get<InPod>(pawn);
        if (p.waitSteps > 0) {
            --p.waitSteps;
            if (p.waitSteps == kPodHatchSteps && reg.valid(p.pod) && !reg.all_of<PodOpen>(p.pod)) {
                reg.emplace<PodOpen>(p.pod);
                Event e;
                e.type = EventType::PodOpened;
                e.thing = p.pod;
                if (const Position* at = reg.try_get<Position>(p.pod)) {
                    e.x = at->x;
                    e.y = at->y;
                    e.z = map_.heightAt(at->x, at->y, Map::footLevel(at->level));
                    e.cell = cellOf(*at);
                }
                events_.push_back(e);
            }
            if (p.waitSteps == 0) {
                p.stepSteps = kPodStepOutSteps;
            }
            continue;
        }
        // Down the ramp: the body walks at a steady pace from the seat to the ramp's foot (Unreal plays the walk).
        if (Position* pos = reg.try_get<Position>(pawn); pos != nullptr && p.stepSteps > 0) {
            const float vx = (p.exitX - pos->x) / static_cast<float>(p.stepSteps);
            const float vy = (p.exitY - pos->y) / static_cast<float>(p.stepSteps);
            pos->x += vx;
            pos->y += vy;
            if (Mover* mover = reg.try_get<Mover>(pawn)) {
                mover->vx = p.stepSteps > 1 ? vx : 0.0f;
                mover->vy = p.stepSteps > 1 ? vy : 0.0f;
            }
        }
        if (--p.stepSteps > 0) {
            continue;
        }
        const Entity pod = p.pod;
        reg.remove<InPod>(pawn);
        if (reg.valid(pod) && !reg.all_of<PodOpen>(pod)) {
            reg.emplace<PodOpen>(pod);
        }
        Event e;
        e.type = EventType::PodExited;
        e.thing = pawn;
        e.target = pod;
        if (const Position* at = reg.try_get<Position>(pawn)) {
            e.x = at->x;
            e.y = at->y;
            e.cell = cellOf(*at);
        }
        events_.push_back(e);
    }
}

float Sim::podStepOut(Entity pawn) const {
    const InPod* p = things_->registry().valid(pawn) ? things_->registry().try_get<InPod>(pawn) : nullptr;
    if (p == nullptr) {
        return 1.0f;
    }
    if (p->waitSteps > 0) {
        return -1.0f;
    }
    return 1.0f - static_cast<float>(p->stepSteps) / static_cast<float>(kPodStepOutSteps);
}

}  // namespace colony
