// War machines' energy domes, EMP and hacking, the Sim's side (sneed 2026-12-15; docs/design/mech-warfare.md,
// MechWarfare.h). CombatSystem asks shieldStops for every projectile's step and calls empFromBlast for every explosion;
// mechWarfareStep puts domes up, recharges them, and lets disruptors pulse and hack.
#include "ColonySim/Animals.h"
#include "ColonySim/Clock.h"
#include "ColonySim/Combat.h"
#include "ColonySim/Defense.h"
#include "ColonySim/Fighters.h"
#include "ColonySim/Health.h"
#include "ColonySim/Martial.h"
#include "ColonySim/MechClusters.h"
#include "ColonySim/MechWarfare.h"
#include "ColonySim/Raids.h"
#include "ColonySim/Sim.h"
#include "ColonySim/Snapshot.h"
#include "ColonySim/Things.h"

#include <algorithm>
#include <cmath>
#include <vector>

namespace colony {

namespace {

int mechWarSteps(double seconds) {
    return std::max(0, static_cast<int>(std::lround(seconds * kStepsPerRealSecondAt1x)));
}

bool mechWarIsMachine(const Def& def) {
    return def.flag("race.mechanical") || def.text("race.intelligence") == "Mechanoid";
}

FactionId mechWarFactionOf(const entt::registry& reg, Entity e) {
    const Faction* f = reg.try_get<Faction>(e);
    if (const Rigged* rig = f == nullptr ? reg.try_get<Rigged>(e) : nullptr) {
        return rig->side;  // another side's turret
    }
    return f != nullptr ? f->id : kPlayerFaction;  // buildings and pawns without one are the player's
}

}  // namespace

bool Sim::shieldStops(float x0, float y0, float z0, float x1, float y1, float z1, Entity launcher, float maxT, float damage,
                      float& t, FieldFlyer flyer) {
    entt::registry& reg = things_->registry();
    const bool shell = flyer == FieldFlyer::Shell;
    const auto domes = reg.view<EnergyShield, Position, Thing>();
    const bool belts = !beltWearers_.empty() && (flyer == FieldFlyer::Shot || flyer == FieldFlyer::Burst);
    const bool guards = !shell && martial_->anyGuard();
    if (domes.begin() == domes.end() && !belts && !guards) {
        return false;
    }
    // A beam goes through (`projectile.passesDomes`: the searer's and the gazer's).
    if (const Entity gun = !shell && launcher != kNoEntity && reg.valid(launcher) ? combat_->weaponIn(launcher, WeaponSlot::Primary) : kNoEntity;
        gun != kNoEntity && reg.valid(gun)) {
        const std::string bullet = defs_->get(reg.get<Thing>(gun).def).text("verbs.0.defaultProjectile");
        const DefId id = bullet.empty() ? DefId{} : defs_->idOf("Projectiles", bullet);
        if (id.valid() && defs_->get(id).flag("projectile.passesDomes")) {
            return false;
        }
    }
    Entity best = kNoEntity;
    float bestT = maxT;
    float bestX = 0.0f, bestY = 0.0f, bestZ = 0.0f;
    const float dx = x1 - x0, dy = y1 - y0, dz = z1 - z0;
    const float a = dx * dx + dy * dy + dz * dz;
    if (a <= 1e-8f) {
        return false;
    }
    for (const Entity owner : domes) {
        if (owner == launcher) {
            continue;
        }
        const EnergyShield& dome = domes.get<EnergyShield>(owner);
        if (dome.downLeft > 0 || dome.hp <= 0.0f || health_->incapacitated(owner) || reg.all_of<Stunned>(owner)) {
            continue;
        }
        const Def& def = defs_->get(domes.get<Thing>(owner).def);
        const float r = static_cast<float>(def.number("energyShield.radius", 0.0));
        // `energyShield.stops` (a building's): "ground" lets shells through from above, "sky" stops nothing else.
        const std::string stops = def.text("energyShield.stops");
        if (r <= 0.0f || (shell ? stops != "sky" : stops == "sky")) {
            continue;
        }
        if (!stops.empty() && launcher != kNoEntity && reg.valid(launcher) && mechWarFactionOf(reg, launcher) != kPlayerFaction &&
            reg.all_of<ClusterPart>(owner)) {
            const Faction* f = reg.try_get<Faction>(launcher);
            const Rigged* rig = reg.try_get<Rigged>(launcher);
            const FactionId remnant = raids_->factionId("Remnant");
            if ((f != nullptr && f->id == remnant) || (rig != nullptr && rig->side == remnant) || reg.all_of<ClusterPart>(launcher)) {
                continue;  // its own machines shoot through it
            }
        }
        const Position& at = domes.get<Position>(owner);
        const float cz = map_.heightAt(at.x, at.y, at.level);
        const float ox = x0 - at.x, oy = y0 - at.y, oz = z0 - cz;
        const float c = ox * ox + oy * oy + oz * oz - r * r;
        if (c <= 0.0f) {
            continue;  // fired from inside the dome: it goes out
        }
        const float b = 2.0f * (ox * dx + oy * dy + oz * dz);
        const float disc = b * b - 4.0f * a * c;
        if (disc < 0.0f) {
            continue;
        }
        const float enter = (-b - std::sqrt(disc)) / (2.0f * a);
        if (enter < 0.0f || enter >= bestT) {
            continue;
        }
        const float hz = z0 + dz * enter;
        if (hz < cz - 0.05f) {
            continue;  // the lower half is under the ground
        }
        best = owner;
        bestT = enter;
        bestX = x0 + dx * enter;
        bestY = y0 + dy * enter;
        bestZ = hz;
    }
    // A guard held up (martial-arts.md "Guard"), before any dome. What is too much for it goes on, for less (CombatSystem::armorPass).
    float guardT = bestT;
    if (const Entity keeper = guards ? martial_->guardAcross(x0, y0, z0, x1, y1, z1, launcher, bestT, guardT) : kNoEntity; keeper != kNoEntity) {
        if (flyer == FieldFlyer::Burst || martial_->guardTakes(keeper, damage, x0 + dx * guardT, y0 + dy * guardT, z0 + dz * guardT)) {
            t = guardT;
            return true;
        }
    }
    // A shield belt's bubble before any dome.
    float beltT = bestT;
    if (const Entity wearer = belts ? beltAcross(x0, y0, z0, x1, y1, z1, launcher, bestT, beltT) : kNoEntity; wearer != kNoEntity) {
        const BeltHit hit{wearer, std::max(0.1f, damage), x0 + dx * beltT, y0 + dy * beltT, z0 + dz * beltT, false};
        if (flyer == FieldFlyer::Burst) {
            beltEvent(EventType::BeltBlocked, wearer, beltWorn(wearer), hit.x, hit.y, hit.z, 0.0f);
        } else if (beltStops(hit) == BeltResult::None) {
            return false;
        }
        t = beltT;
        return true;
    }
    if (best == kNoEntity) {
        return false;
    }
    EnergyShield& dome = reg.get<EnergyShield>(best);
    const float soaked = std::min(dome.hp, std::max(0.0f, damage));
    if (!defs_->get(reg.get<Thing>(best).def).flag("energyShield.endless")) {
        dome.hp = std::max(0.0f, dome.hp - std::max(0.0f, damage));
    }
    Event e;
    e.type = EventType::DomeBlocked;
    e.thing = best;
    e.target = launcher;
    e.def = reg.get<Thing>(best).def;
    e.cell = cellOf(reg.get<Position>(best));
    e.x = bestX;
    e.y = bestY;
    e.z = bestZ;
    e.amount = soaked;
    e.count = static_cast<int>(std::ceil(dome.hp));
    events_.push_back(e);
    if (dome.hp <= 0.0f) {
        collapseShield(best);
    }
    t = bestT;
    return true;
}

void Sim::collapseShield(Entity pawn) {
    entt::registry& reg = things_->registry();
    EnergyShield* dome = reg.valid(pawn) ? reg.try_get<EnergyShield>(pawn) : nullptr;
    if (dome == nullptr || dome->downLeft > 0) {
        return;
    }
    const Def& def = defs_->get(reg.get<Thing>(pawn).def);
    dome->hp = 0.0f;
    dome->downLeft = std::max(1, mechWarSteps(def.number("energyShield.rechargeSeconds", 20.0)));
    Event e;
    e.type = EventType::DomeBroken;
    e.thing = pawn;
    e.def = reg.get<Thing>(pawn).def;
    if (const Position* at = reg.try_get<Position>(pawn)) {
        e.cell = cellOf(*at);
        e.x = at->x;
        e.y = at->y;
        e.z = map_.heightAt(at->x, at->y, at->level);
    }
    events_.push_back(e);
}

int Sim::empBurst(float x, float y, float z, int level, float radius, int stunSteps, Entity source, FactionId sourceFaction, bool quiet) {
    entt::registry& reg = things_->registry();
    const bool anyFaction = source == kNoEntity;  // a shell or grenade stuns every machine in reach, friend or foe
    std::vector<Entity> hit;
    for (const auto [e, thing, pos] : reg.view<const Thing, const Position>().each()) {
        if (e == source || pos.level != level) {
            continue;
        }
        const bool turret = reg.all_of<Turret>(e);
        const bool dome = thing.category == ThingCategory::Building && reg.all_of<EnergyShield>(e);  // a shield building
        if (!turret && !dome && (thing.category != ThingCategory::Pawn || !mechWarIsMachine(defs_->get(thing.def)))) {
            continue;
        }
        if (!anyFaction && mechWarFactionOf(reg, e) == sourceFaction) {
            continue;
        }
        const float ddx = pos.x - x, ddy = pos.y - y;
        if (ddx * ddx + ddy * ddy > radius * radius) {
            continue;
        }
        if (!turret) {
            const Health* h = reg.try_get<Health>(e);
            if (h != nullptr && h->dead) {
                continue;
            }
        }
        hit.push_back(e);
    }
    std::sort(hit.begin(), hit.end());
    // Shield belts in reach burst (RimWorld's EMP does the same).
    std::vector<Entity> belted;
    for (const auto [e, gear, pos] : reg.view<const Gear, const Position>().each()) {
        const float ddx = pos.x - x, ddy = pos.y - y;
        if (e != source && pos.level == level && ddx * ddx + ddy * ddy <= radius * radius && beltWorn(e) != kNoEntity &&
            (anyFaction || mechWarFactionOf(reg, e) != sourceFaction)) {
            belted.push_back(e);
        }
    }
    std::sort(belted.begin(), belted.end());
    for (const Entity e : belted) {
        breakBelt(e, x, y, z);
    }
    for (const Entity e : hit) {
        Stunned& s = reg.get_or_emplace<Stunned>(e);
        s.stepsLeft = std::max(s.stepsLeft, stunSteps);
        collapseShield(e);
    }
    if (quiet) {
        return static_cast<int>(hit.size());  // the lightning that did it is loud enough
    }
    Event ev;
    ev.type = EventType::EmpBlast;
    ev.thing = source;
    ev.x = x;
    ev.y = y;
    ev.z = z;
    ev.cell = CellPos{static_cast<int>(std::floor(x)), static_cast<int>(std::floor(y)), level};
    ev.amount = radius;
    ev.count = static_cast<int>(hit.size());
    events_.push_back(ev);
    return static_cast<int>(hit.size());
}

void Sim::empFromBlast(const Explosion& ex) {
    if (!ex.sourceDef.valid()) {
        return;
    }
    const Def& def = defs_->get(ex.sourceDef);
    if (!def.flag("explosion.emp")) {
        return;
    }
    const int stun = mechWarSteps(def.number("explosion.empStunSeconds", kEmpDefaultStunSeconds));
    empBurst(ex.x, ex.y, ex.z, ex.level, ex.radius, stun, kNoEntity, kPlayerFaction);
}

void Sim::mechWarfareStep() {
    entt::registry& reg = things_->registry();
    // Machines whose def has a dome or abilities get their parts when they first show up (spawned, loaded or tamed).
    std::vector<Entity> fresh;
    for (const Entity e : reg.view<const Thing, const Position, const Health>(entt::exclude<EnergyShield>)) {
        const Thing& thing = reg.get<Thing>(e);
        if (thing.category == ThingCategory::Pawn && defs_->get(thing.def).has("energyShield") && !clusterAsleep(reg, e)) {
            fresh.push_back(e);
        }
    }
    for (const Entity e : fresh) {
        reg.emplace<EnergyShield>(e, EnergyShield{static_cast<float>(defs_->get(reg.get<Thing>(e).def).number("energyShield.hp", 300.0)), 0});
    }
    fresh.clear();
    for (const Entity e : reg.view<const Thing, const Position, const Health>(entt::exclude<MechAbilityWait>)) {
        const Thing& thing = reg.get<Thing>(e);
        const Def& def = defs_->get(thing.def);
        if (thing.category == ThingCategory::Pawn && (def.has("empPulse") || def.has("hack"))) {
            fresh.push_back(e);
        }
    }
    for (const Entity e : fresh) {
        // The first pulse and hack come a little after it arrives, not on its first step.
        reg.emplace<MechAbilityWait>(e, MechAbilityWait{mechWarSteps(3.0), mechWarSteps(5.0), kNoEntity, 0});
    }
    // Domes: a collapsed one comes back full; a stunned or downed owner's goes down.
    std::vector<Entity> owners;
    for (const Entity e : reg.view<EnergyShield>()) {
        owners.push_back(e);
    }
    std::sort(owners.begin(), owners.end());
    for (const Entity e : owners) {
        EnergyShield& dome = reg.get<EnergyShield>(e);
        if (dome.downLeft > 0) {
            if (--dome.downLeft == 0) {
                dome.hp = static_cast<float>(defs_->get(reg.get<Thing>(e).def).number("energyShield.hp", 300.0));
                if (!reg.all_of<Position>(e)) {
                    continue;
                }
                const Position& at = reg.get<Position>(e);
                Event ev;
                ev.type = EventType::DomeRestored;
                ev.thing = e;
                ev.def = reg.get<Thing>(e).def;
                ev.cell = cellOf(at);
                ev.x = at.x;
                ev.y = at.y;
                ev.z = map_.heightAt(at.x, at.y, at.level);
                events_.push_back(ev);
            }
            continue;
        }
        if (reg.all_of<Position>(e) && (health_->incapacitated(e) || reg.all_of<Stunned>(e))) {
            collapseShield(e);
        }
    }
    // Disruptors: pulse when an enemy machine or turret is close, hack the nearest one in range.
    owners.clear();
    for (const Entity e : reg.view<MechAbilityWait>()) {
        owners.push_back(e);
    }
    std::sort(owners.begin(), owners.end());
    for (const Entity e : owners) {
        MechAbilityWait& w = reg.get<MechAbilityWait>(e);
        if (w.pulseLeft > 0) --w.pulseLeft;
        if (w.hackLeft > 0) --w.hackLeft;
        if (w.hackBeamLeft > 0 && --w.hackBeamLeft == 0) {
            w.hackTarget = kNoEntity;
        }
        if (w.hackTarget != kNoEntity && !reg.valid(w.hackTarget)) {
            w.hackTarget = kNoEntity;
            w.hackBeamLeft = 0;
        }
        if (!reg.all_of<Position>(e) || health_->incapacitated(e) || reg.all_of<Stunned>(e) || clusterAsleep(reg, e)) {
            continue;
        }
        const Def& def = defs_->get(reg.get<Thing>(e).def);
        const Position& at = reg.get<Position>(e);
        const FactionId mine = mechWarFactionOf(reg, e);
        // The nearest enemy machine or turret not already shut down, and whether any enemy pawn is close.
        const float hackRange = static_cast<float>(def.number("hack.range", 0.0));
        const float trigger = static_cast<float>(def.number("empPulse.triggerRange", 0.0));
        Entity nearest = kNoEntity;
        float nearestD = hackRange * hackRange;
        bool foeClose = false;
        for (const auto [o, thing, pos] : reg.view<const Thing, const Position>().each()) {
            if (o == e || pos.level != at.level || clusterAsleep(reg, o)) {
                continue;
            }
            const bool turret = reg.all_of<Turret>(o);
            if (!turret && thing.category != ThingCategory::Pawn) {
                continue;
            }
            if (mechWarFactionOf(reg, o) == mine) {
                continue;
            }
            if (!turret) {
                const Health* h = reg.try_get<Health>(o);
                if (h == nullptr || h->dead || health_->incapacitated(o)) {
                    continue;
                }
                if (const Animal* animal = reg.try_get<Animal>(o); animal != nullptr && animal->wild) {
                    continue;
                }
            }
            const float ddx = pos.x - at.x, ddy = pos.y - at.y;
            const float d = ddx * ddx + ddy * ddy;
            if (d <= trigger * trigger) {
                foeClose = true;
            }
            const bool machine = turret || mechWarIsMachine(defs_->get(thing.def));
            if (machine && !reg.all_of<Stunned>(o) && d < nearestD) {
                nearest = o;
                nearestD = d;
            }
        }
        if (def.has("empPulse") && w.pulseLeft == 0 && foeClose) {
            const float radius = static_cast<float>(def.number("empPulse.radius", 6.0));
            empBurst(at.x, at.y, map_.heightAt(at.x, at.y, at.level) + 1.5f, at.level, radius,
                     mechWarSteps(def.number("empPulse.stunSeconds", kEmpDefaultStunSeconds)), e, mine);
            w.pulseLeft = mechWarSteps(def.number("empPulse.cooldownSeconds", 20.0));
        }
        if (def.has("hack") && w.hackLeft == 0 && nearest != kNoEntity) {
            const double seconds = def.number("hack.stunSeconds", 10.0);
            Stunned& s = reg.get_or_emplace<Stunned>(nearest);
            s.stepsLeft = std::max(s.stepsLeft, mechWarSteps(seconds));
            collapseShield(nearest);
            w.hackTarget = nearest;
            w.hackBeamLeft = kHackBeamSteps;
            w.hackLeft = mechWarSteps(def.number("hack.cooldownSeconds", 15.0));
            Event ev;
            ev.type = EventType::MechHacked;
            ev.thing = e;
            ev.target = nearest;
            ev.def = reg.get<Thing>(e).def;
            ev.cell = cellOf(reg.get<Position>(nearest));
            const Position& tp = reg.get<Position>(nearest);
            ev.x = tp.x;
            ev.y = tp.y;
            ev.z = map_.heightAt(tp.x, tp.y, tp.level);
            ev.amount = static_cast<float>(seconds);
            events_.push_back(ev);
        }
    }
}

void Sim::mechWarfareView(Entity entity, ThingView& view) const {
    const entt::registry& reg = things_->registry();
    view.stunned = reg.all_of<Stunned>(entity);
    if (const ClusterPart* part = reg.try_get<ClusterPart>(entity)) {
        view.clusterPart = true;
        view.clusterAsleep = part->asleep;
        view.clusterWorking = part->on;
        view.clusterNote = clusters_->statusOf(entity);
    }
    if (const EnergyShield* dome = reg.try_get<EnergyShield>(entity)) {
        const Def& def = defs_->get(reg.get<Thing>(entity).def);
        view.domeRadius = static_cast<float>(def.number("energyShield.radius", 0.0));
        const float full = static_cast<float>(def.number("energyShield.hp", 300.0));
        view.domeFill = full > 0.0f ? std::clamp(dome->hp / full, 0.0f, 1.0f) : 0.0f;
        view.domeUp = dome->downLeft == 0 && dome->hp > 0.0f && !view.stunned && !health_->incapacitated(entity);
    }
    if (const MechAbilityWait* w = reg.try_get<MechAbilityWait>(entity)) {
        view.hackTarget = w->hackTarget;
        view.pulseWait = w->pulseLeft;
    }
}

}  // namespace colony
