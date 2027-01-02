#include "ColonySim/Animals.h"

#include "ColonySim/Combat.h"
#include "ColonySim/Fighters.h"
#include "ColonySim/Health.h"
#include "ColonySim/Husbandry.h"
#include "ColonySim/Jobs.h"
#include "ColonySim/Map.h"
#include "ColonySim/Melee.h"
#include "ColonySim/Movement.h"
#include "ColonySim/Riding.h"
#include "ColonySim/Things.h"
#include "ColonySim/Thrown.h"

#include <algorithm>
#include <cmath>
#include <utility>

// Animals in fights (task N5, docs/design/animal-fights.md): running from a fight, hunting, fighting
// back, manhunters. Bites and claws are F8's melee; the colony shoots back through the fighter AI,
// which takes an animal that is not calm for an enemy.

namespace colony {

namespace {

constexpr int kFightFleeCheck = 6;     // steps between looks at a fleeing animal
constexpr int kFightFarCheck = 3;      // and at a chasing one that is still far from its enemy
constexpr float kFightFarMetres = 8.0f;
constexpr float kFightEatReach = 1.2f; // a predator eats a corpse from this close
constexpr float kFightRetarget = 0.5f; // a chaser sets off again when its enemy is this far from the goal
constexpr int kFightStalkCheck = 10;   // steps between looks of a creeping predator
constexpr int kFightGiveUpWait = 20;   // a chaser that cannot get to its enemy stops for this long

constexpr int64_t kFightSecondsPerYear = kDaysPerYear * kSecondsPerDay;

float fightDist2(float ax, float ay, float bx, float by) { return (ax - bx) * (ax - bx) + (ay - by) * (ay - by); }

// The stream of one decision, as animalRngFor in Animals.cpp but salted so the two never repeat each other.
Rng fightRngFor(uint64_t seed, Entity e, int64_t now) {
    return Rng(splitMix64(seed ^ 0x6E35466967687473ULL ^ (static_cast<uint64_t>(entt::to_integral(e)) * 0x9E3779B97F4A7C15ULL) ^
                          (static_cast<uint64_t>(now) << 19)),
               11);
}

bool fightDead(const entt::registry& reg, Entity e) {
    const Health* h = reg.try_get<Health>(e);
    return h != nullptr && h->dead;
}

bool fightPlayerSide(const entt::registry& reg, Entity e) {
    const Faction* f = reg.try_get<Faction>(e);
    return f == nullptr || f->id == kPlayerFaction;
}

void fightStop(Mover& mover) {
    mover.path.clear();
    mover.next = 0;
    mover.vx = 0.0f;
    mover.vy = 0.0f;
}

}  // namespace

// ---- Questions and commands ------------------------------------------------------------------

bool AnimalSystem::hostile(Entity animal) const {
    const entt::registry& reg = things_.registry();
    return reg.valid(animal) && reg.all_of<Animal>(animal) && reg.get<Animal>(animal).temper != AnimalTemper::Calm;
}

bool AnimalSystem::calm(Entity animal) {
    entt::registry& reg = things_.registry();
    Animal* a = reg.valid(animal) ? reg.try_get<Animal>(animal) : nullptr;
    if (a == nullptr || a->temper == AnimalTemper::Calm) {
        return false;
    }
    a->temper = AnimalTemper::Calm;
    a->enemy = kNoEntity;
    a->temperUntil = 0;
    if (a->mode == AnimalMode::Chase || a->mode == AnimalMode::Fight || a->mode == AnimalMode::Roar) {
        if (Mover* mover = reg.try_get<Mover>(animal)) {
            fightStop(*mover);
        }
        a->mode = AnimalMode::Idle;
        a->nextThink = time_.seconds;
    }
    return true;
}

bool AnimalSystem::enrage(Entity animal, AnimalTemper temper, Entity target) {
    entt::registry& reg = things_.registry();
    const Kind* kind = kindOf(animal);
    if (kind == nullptr || peace_ || temper == AnimalTemper::Calm || !reg.all_of<Mover, Position>(animal) || fightDead(reg, animal) ||
        !things_.spawned(animal)) {
        return false;
    }
    Animal& a = reg.get<Animal>(animal);
    const int64_t now = time_.seconds;
    if (temper == AnimalTemper::Manhunter) {
        a.temperUntil = now + rules_.manhunterSteps;
        ++saved_.stats.manhunters;
    } else if (temper == AnimalTemper::Revenge) {
        a.temperUntil = now + rules_.revengeSteps;
        ++saved_.stats.revenges;
    }
    if (target == kNoEntity || !reg.valid(target) || !reg.all_of<Position>(target)) {
        a.temper = temper;
        a.enemy = kNoEntity;
        a.mode = AnimalMode::Idle;
        a.nextThink = now;
        return true;
    }
    beginChase(animal, a, *kind, target, temper, std::max(a.temperUntil, now + rules_.huntChaseSteps));
    return true;
}

void AnimalSystem::beginChase(Entity e, Animal& a, const Kind& kind, Entity enemy, AnimalTemper temper, int64_t chaseUntil) {
    entt::registry& reg = things_.registry();
    const bool already = a.mode == AnimalMode::Chase || a.mode == AnimalMode::Fight || a.mode == AnimalMode::Roar;
    // A manhunter that picks a new target stays a manhunter; a prey chase keeps the animal calm.
    if (temper != AnimalTemper::Calm || a.temper == AnimalTemper::Calm) {
        a.temper = temper;
    }
    a.enemy = enemy;
    a.mode = AnimalMode::Chase;
    a.until = chaseUntil;
    a.nextThink = time_.seconds;
    a.feeding = false;
    if (Mover* mover = reg.try_get<Mover>(e)) {
        fightStop(*mover);
    }
    // A big hunter turning on a person some way off stands and roars at them first. A new blow or shot cuts it short: it
    // is hurt again, and that begins the chase at once.
    if (kind.roarSteps > 0 && !already && temper != AnimalTemper::Calm && a.burrow == BurrowPhase::None && !reg.all_of<Animal>(enemy) && isAdult(e)) {
        const Position& own = reg.get<Position>(e);
        const Position& at = reg.get<Position>(enemy);
        if (own.level == at.level && fightDist2(own.x, own.y, at.x, at.y) > rules_.roarBeyond * rules_.roarBeyond) {
            a.mode = AnimalMode::Roar;
            a.nextThink = time_.seconds + kind.roarSteps;
            faceToward(e, at.x, at.y);
        }
    }
}

// ---- Hurt, scared, running ---------------------------------------------------------------------

float AnimalSystem::manhunterChance(const Kind& kind) const {
    return kind.tusker ? rules_.manhunterChanceFlagged : (kind.predator ? rules_.manhunterChancePredator : rules_.manhunterChanceOther);
}

float AnimalSystem::manhunterChanceOf(Entity animal) const {
    const Kind* kind = kindOf(animal);
    return kind != nullptr ? manhunterChance(*kind) : 0.0f;
}

void AnimalSystem::hurt(Entity victim, Entity attacker) {
    entt::registry& reg = things_.registry();
    if (!reg.valid(victim) || !reg.valid(attacker) || victim == attacker || !reg.all_of<Animal, Position>(victim) ||
        !reg.all_of<Position>(attacker) || fightDead(reg, victim) || reg.all_of<Mount>(victim)) {
        return;
    }
    const Kind* kindPtr = kindOf(victim);
    Animal& a = reg.get<Animal>(victim);
    if (kindPtr == nullptr || !a.started) {
        return;
    }
    const Kind& kind = *kindPtr;
    const int64_t now = time_.seconds;
    const Position& ap = reg.get<Position>(attacker);
    const float ax = ap.x;
    const float ay = ap.y;
    wake(victim);
    Rng rng = fightRngFor(seed_, victim, now);

    // Its herd mates run.
    if (a.herd != 0) {
        std::vector<Entity> mates;
        for (const auto [mate, ma, mp] : reg.view<Animal, const Position>().each()) {
            if (mate == victim || reg.all_of<Mount>(mate) || ma.herd != a.herd || ma.temper != AnimalTemper::Calm || ma.mode == AnimalMode::Flee ||
                ma.mode == AnimalMode::Chase || ma.mode == AnimalMode::Fight || fightDead(reg, mate) ||
                fightDist2(mp.x, mp.y, reg.get<Position>(victim).x, reg.get<Position>(victim).y) > rules_.herdAlert * rules_.herdAlert) {
                continue;
            }
            const Kind* mk = kindOf(mate);
            if (mk != nullptr && ma.started && !mk->predator) {
                mates.push_back(mate);
            }
        }
        std::sort(mates.begin(), mates.end());  // they roll the same dice one after another
        for (const Entity mate : mates) {
            startFlee(mate, reg.get<Animal>(mate), *kindOf(mate), ax, ay, rng);
        }
    }

    const bool byAnimal = reg.all_of<Animal>(attacker);
    if (byAnimal) {
        // Prey runs from what bites it; a predator bitten by another does not run.
        if (!kind.predator && a.temper == AnimalTemper::Calm && a.mode != AnimalMode::Flee && a.mode != AnimalMode::Seized) {
            startFlee(victim, a, kind, ax, ay, rng, rules_.preyFleeSpeed);
        }
        return;
    }
    if (!a.wild) {
        return;  // a tame animal never turns on its people
    }
    if (a.temper == AnimalTemper::Manhunter) {
        if (a.enemy == kNoEntity || !reg.valid(a.enemy) || fightDead(reg, a.enemy)) {
            beginChase(victim, a, kind, attacker, AnimalTemper::Manhunter, a.temperUntil);
        } else if (a.mode == AnimalMode::Roar) {
            a.mode = AnimalMode::Chase;  // shot as it roars: it charges at once
            a.nextThink = now;
        }
        return;
    }
    const float chance = manhunterChance(kind);
    if (kind.tracker || rng.unit() < chance) {  // a hive insect always turns on them, and its nest with it (Nests.h)
        enrage(victim, AnimalTemper::Manhunter, attacker);
    } else if (kind.predator || kind.tusker) {
        // Fights back at the one who hurt it, for a while.
        if (a.temper == AnimalTemper::Revenge) {
            a.temperUntil = now + rules_.revengeSteps;
        } else {
            a.temperUntil = now + rules_.revengeSteps;
            ++saved_.stats.revenges;
        }
        beginChase(victim, a, kind, attacker, AnimalTemper::Revenge, a.temperUntil);
    } else if (a.mode != AnimalMode::Flee) {
        startFlee(victim, a, kind, ax, ay, rng);
    }
}

void AnimalSystem::scare(const std::vector<Event>& events, size_t from) {
    struct Point {
        float x, y;
        float run;   // metres within which an animal runs from it
        float hear;  // and within which it looks up
        int legs;    // how many more legs it runs
    };
    std::vector<Point> points;
    for (size_t i = from; i < events.size(); ++i) {
        const Event& ev = events[i];
        if (ev.type == EventType::ShotFired) {
            const float own = ev.def.valid() && ev.def.value < noise_.size() ? noise_[ev.def.value] : 0.0f;  // a bow is quiet
            const float run = own > 0.0f ? std::min(rules_.scareRadius, own * rules_.quietScare) : rules_.scareRadius;
            points.push_back(Point{ev.x, ev.y, run, own > 0.0f ? std::min(own, rules_.hearShot) : rules_.hearShot, own > 0.0f ? 0 : 1});
            addUnrest(ev.x, ev.y, own > 0.0f ? 6 : 20);
        } else if (ev.type == EventType::MeleeHit && (ev.hit == ProjectileHitKind::Pawn || ev.hit == ProjectileHitKind::Armor)) {
            points.push_back(Point{ev.x, ev.y, rules_.scareRadius, rules_.scareRadius, 0});
        } else if (ev.type == EventType::Explosion) {
            points.push_back(Point{ev.x, ev.y, std::max(rules_.scareRadius, rules_.blastScare), 2.0f * rules_.hearShot, 2});
            addUnrest(ev.x, ev.y, 150);
        }
    }
    if (points.empty()) {
        return;
    }
    entt::registry& reg = things_.registry();
    const int64_t now = time_.seconds;
    std::vector<Entity> scared;
    for (const auto [e, a, pos] : reg.view<Animal, const Position>().each()) {
        if (!a.started || a.temper != AnimalTemper::Calm || a.mode == AnimalMode::Flee || a.mode == AnimalMode::Chase ||
            a.mode == AnimalMode::Fight || a.mode == AnimalMode::Gorge || a.mode == AnimalMode::Feast || a.mode == AnimalMode::Leave ||
            a.mode == AnimalMode::Seized || reg.all_of<Mount>(e)) {
            continue;
        }
        bool near = false;
        for (const Point& p : points) {
            near = near || fightDist2(pos.x, pos.y, p.x, p.y) <= std::max(p.run, p.hear) * std::max(p.run, p.hear);
        }
        if (const Kind* own = near ? kindOf(e) : nullptr; own != nullptr && !own->tracker) {  // hive insects go for a noise (Nests.h)
            scared.push_back(e);
        }
    }
    std::sort(scared.begin(), scared.end());
    for (const Entity e : scared) {
        const Kind* kind = kindOf(e);
        Animal& a = reg.get<Animal>(e);
        if (kind == nullptr || kind->predator || fightDead(reg, e) || !things_.spawned(e)) {
            continue;
        }
        if (husbandry_ != nullptr) {
            const AnimalCare* care = reg.try_get<AnimalCare>(e);
            if (care != nullptr && care->heldUntil > now) {
                continue;  // a handler has it
            }
        }
        if (const Worker* worker = reg.try_get<Worker>(e); worker != nullptr && worker->job.type != JobType::None && worker->job.type != JobType::Wait) {
            continue;  // busy hauling
        }
        const Position& pos = reg.get<Position>(e);
        // The nearest it runs from, else the nearest it only hears.
        const Point* run = nullptr;
        const Point* heard = nullptr;
        for (const Point& p : points) {
            const float d2 = fightDist2(pos.x, pos.y, p.x, p.y);
            if (d2 <= p.run * p.run && (run == nullptr || d2 < fightDist2(pos.x, pos.y, run->x, run->y))) {
                run = &p;
            }
            if (d2 <= p.hear * p.hear && (heard == nullptr || d2 < fightDist2(pos.x, pos.y, heard->x, heard->y))) {
                heard = &p;
            }
        }
        if (run != nullptr) {
            Rng rng = fightRngFor(seed_, e, now);
            startFlee(e, a, *kind, run->x, run->y, rng, 1.0f, 0.0f, a.wild ? run->legs : 0);
        } else if (heard != nullptr && a.wild && now >= a.alertAfter) {
            lookUp(e, a, heard->x, heard->y, rules_.alertSeconds);
        }
    }
}

bool AnimalSystem::walkAt(Entity e, Animal& a, const Kind& kind, float x, float y, float speedShare, AnimalMode mode) {
    entt::registry& reg = things_.registry();
    const Position& pos = reg.get<Position>(e);
    const CellPos cell{static_cast<int>(std::floor(x)), static_cast<int>(std::floor(y)), pos.level};
    if (!map_.inBounds(cell) || !map_.walkable(cell)) {
        return false;
    }
    if (!straightWalkIsClear(map_, pos.x, pos.y, static_cast<float>(cell.x) + 0.5f, static_cast<float>(cell.y) + 0.5f, kPawnRadius, pos.level)) {
        return false;
    }
    // Doors and fences stop it, except an animal charging at its enemy: a manhunter breaks through a fence (RimWorld wiki).
    if (mode != AnimalMode::Chase &&
        animalLineCrossesDoor(map_, pos.x, pos.y, static_cast<float>(cell.x) + 0.5f, static_cast<float>(cell.y) + 0.5f, pos.level)) {
        return false;
    }
    Mover& mover = reg.get<Mover>(e);
    mover.gaveUp = false;
    mover.metresPerStep = kind.topSpeed * speedShare;
    mover.walkTo(pos.x, pos.y, std::vector<CellPos>{cell});
    a.goal = cell;
    a.mode = mode;
    return true;
}

// Runs from (fromX, fromY): the straight line away if it is clear, else the nearest turn from it that is.
void AnimalSystem::startFlee(Entity e, Animal& a, const Kind& kind, float fromX, float fromY, Rng& rng, float speedShare,
                             float distance, int legs) {
    const float reach = distance > 0.0f ? distance : rules_.fleeDistance;
    if (a.raider || a.trek == TrekWhy::Crops) {
        a.raider = false;  // chased out of the field
        a.trek = TrekWhy::None;
        a.trekUntil = time_.seconds;
    }
    entt::registry& reg = things_.registry();
    const Position pos = reg.get<Position>(e);
    float dx = pos.x - fromX;
    float dy = pos.y - fromY;
    const float len = std::sqrt(dx * dx + dy * dy);
    if (len < 0.01f) {
        const float angle = rng.range(0.0f, 6.2831853f);
        dx = std::cos(angle);
        dy = std::sin(angle);
    } else {
        dx /= len;
        dy /= len;
    }
    constexpr float kTurns[] = {0.0f, 0.785f, -0.785f, 1.571f, -1.571f, 2.356f, -2.356f, 3.1416f};
    for (const float share : {1.0f, 0.5f}) {
        for (const float turn : kTurns) {
            const float c = std::cos(turn);
            const float s = std::sin(turn);
            const float tx = pos.x + (dx * c - dy * s) * reach * share;
            const float ty = pos.y + (dx * s + dy * c) * reach * share;
            if (walkAt(e, a, kind, tx, ty, speedShare, AnimalMode::Flee)) {
                a.until = time_.seconds + rules_.fleeSteps;
                a.nextThink = time_.seconds + kFightFleeCheck;
                a.feeding = false;
                a.fleeX = fromX;
                a.fleeY = fromY;
                a.fleeLegs = static_cast<uint8_t>(std::clamp(legs, 0, 5));
                ++saved_.stats.scares;
                return;
            }
        }
    }
}

float AnimalSystem::frighten(Entity animal, float fromX, float fromY, float most, int steps) {
    entt::registry& reg = things_.registry();
    Animal* a = reg.valid(animal) ? reg.try_get<Animal>(animal) : nullptr;
    const Kind* kind = a != nullptr ? kindOf(animal) : nullptr;
    if (kind == nullptr || !reg.all_of<Position, Mover>(animal)) {
        return 0.0f;
    }
    wake(animal);
    Rng rng = fightRngFor(seed_, animal, time_.seconds);
    const AnimalMode before = a->mode;
    a->mode = AnimalMode::Idle;
    startFlee(animal, *a, *kind, fromX, fromY, rng, 1.0f, most);
    if (a->mode != AnimalMode::Flee) {
        a->mode = before;
        return 0.0f;
    }
    a->until = time_.seconds + steps;
    const Position& pos = reg.get<Position>(animal);
    return std::max(0.5f, std::hypot(static_cast<float>(a->goal.x) + 0.5f - pos.x, static_cast<float>(a->goal.y) + 0.5f - pos.y));
}

// ---- Each look at an animal in a fight ------------------------------------------------------------

std::vector<AnimalSystem::WildKind> AnimalSystem::wildKinds() const {
    std::vector<WildKind> out;
    for (const Kind& kind : kinds_) {
        if (kind.commonality > 0.0) {
            out.push_back(WildKind{kind.def, kind.bodySize, kind.predator, kind.commonality});
        }
    }
    return out;
}

int AnimalSystem::spawnManhunters(DefId def, int count, double hours, Entity target, CellPos& where) {
    entt::registry& reg = things_.registry();
    const Kind* kind = nullptr;
    for (const Kind& k : kinds_) {
        if (k.def == def) {
            kind = &k;
        }
    }
    CellPos edge;
    if (kind == nullptr || count <= 0 || !pickEdgeCell(rng_, edge)) {
        return 0;
    }
    const int64_t now = time_.seconds;
    const int64_t until = now + static_cast<int64_t>(hours * static_cast<double>(kSecondsPerHour));
    const uint32_t herd = count >= 2 ? saved_.nextHerd++ : 0;
    const double adultYears = static_cast<double>(kind->adultAgeSeconds) / static_cast<double>(kFightSecondsPerYear);
    std::vector<CellPos> used;
    int placed = 0;
    for (int i = 0; i < count; ++i) {
        for (int tries = 0; tries < 24; ++tries) {
            CellPos c = edge;
            c.x += static_cast<int>(rng_.below(7)) - 3;
            c.y += static_cast<int>(rng_.below(7)) - 3;
            if (!map_.walkable(c) || std::find(used.begin(), used.end(), c) != used.end()) {
                continue;
            }
            const Entity e = things_.spawn(kind->def, c);
            if (e == kNoEntity) {
                continue;
            }
            used.push_back(c);
            Animal& a = reg.get<Animal>(e);
            a.herd = herd;
            a.bornAt = now - static_cast<int64_t>((adultYears + 0.05 + static_cast<double>(rng_.unit()) * 0.5) * static_cast<double>(kFightSecondsPerYear));
            a.staysUntil = until;  // it does not walk off the edge again before the pack is done
            if (enrage(e, AnimalTemper::Manhunter, placed == 0 ? target : kNoEntity)) {
                a.temperUntil = until;
                if (a.mode == AnimalMode::Chase || a.mode == AnimalMode::Roar) {
                    a.until = std::max(a.until, until);
                }
            }
            if (placed == 0) {
                where = c;
            }
            ++placed;
            break;
        }
    }
    return placed;
}

Entity AnimalSystem::goMad(const std::vector<CellPos>& anchors, float range, double hours, Rng& rng) {
    entt::registry& reg = things_.registry();
    std::vector<Entity> candidates;
    for (const auto [e, thing, pos] : reg.view<const Thing, const Position>().each()) {
        if (thing.category != ThingCategory::Pawn || !reg.all_of<Animal>(e) || !things_.spawned(e) || fightDead(reg, e) ||
            reg.get<Animal>(e).temper != AnimalTemper::Calm || kindOf(e) == nullptr || !isAdult(e)) {
            continue;
        }
        for (const CellPos& anchor : anchors) {
            if (anchor.level == pos.level &&
                fightDist2(pos.x, pos.y, static_cast<float>(anchor.x) + 0.5f, static_cast<float>(anchor.y) + 0.5f) <= range * range) {
                candidates.push_back(e);
                break;
            }
        }
    }
    if (candidates.empty()) {
        return kNoEntity;
    }
    std::sort(candidates.begin(), candidates.end());
    const Entity pick = candidates[rng.below(static_cast<uint32_t>(candidates.size()))];
    if (!enrage(pick, AnimalTemper::Manhunter, kNoEntity)) {
        return kNoEntity;
    }
    reg.get<Animal>(pick).temperUntil = time_.seconds + static_cast<int64_t>(hours * static_cast<double>(kSecondsPerHour));
    return pick;
}

Entity AnimalSystem::nearestColonist(Entity e, float range) const {
    const entt::registry& reg = things_.registry();
    const Position& pos = reg.get<Position>(e);
    Entity best = kNoEntity;
    bool bestAble = false;
    float bestD = 0.0f;
    for (const auto [other, thing, op] : reg.view<const Thing, const Position>().each()) {
        if (thing.category != ThingCategory::Pawn || other == e || op.level != pos.level || reg.all_of<Animal>(other) ||
            !fightPlayerSide(reg, other) || !things_.spawned(other)) {
            continue;
        }
        const Health* h = reg.try_get<Health>(other);
        if (h != nullptr && h->dead) {
            continue;
        }
        const bool able = h == nullptr || !h->downed;
        const float d = fightDist2(pos.x, pos.y, op.x, op.y);
        if (d > range * range) {
            continue;
        }
        // The able before the downed, then the nearest, then the lower id.
        const bool better = best == kNoEntity || (able && !bestAble) ||
                            (able == bestAble && (d < bestD || (d == bestD && other < best)));
        if (better) {
            best = other;
            bestAble = able;
            bestD = d;
        }
    }
    return best;
}

bool AnimalSystem::thinkFight(Entity e, Animal& a, const Kind& kind, int64_t now) {
    entt::registry& reg = things_.registry();
    Mover& mover = reg.get<Mover>(e);
    // Nobody turns hostile (a developer option): it lets go of any person it is after.
    if (peace_ && (a.temper != AnimalTemper::Calm || a.mode == AnimalMode::Chase || a.mode == AnimalMode::Fight) &&
        (a.enemy == kNoEntity || !reg.valid(a.enemy) || !reg.all_of<Animal>(a.enemy))) {
        a.temper = AnimalTemper::Calm;
        if (a.mode == AnimalMode::Chase || a.mode == AnimalMode::Fight) {
            fightStop(mover);
            a.mode = AnimalMode::Idle;
        }
        a.enemy = kNoEntity;
    }
    // A temper that has run its time.
    if ((a.temper == AnimalTemper::Revenge || a.temper == AnimalTemper::Manhunter) && now >= a.temperUntil) {
        a.temper = AnimalTemper::Calm;
        if (a.mode == AnimalMode::Chase || a.mode == AnimalMode::Fight || a.mode == AnimalMode::Roar) {
            fightStop(mover);
            a.mode = AnimalMode::Idle;
        }
        a.enemy = kNoEntity;
    }
    if (kind.tracker && a.temper == AnimalTemper::Calm && searchStep(e, a, kind, now)) {
        return true;  // on its way to a noise (AnimalTrack.cpp)
    }
    switch (a.mode) {
        case AnimalMode::Flee:
            if (now < a.until && !mover.arrived() && !mover.gaveUp) {
                a.nextThink = now + kFightFleeCheck;
                return true;
            }
            mover.gaveUp = false;
            fightStop(mover);
            a.mode = AnimalMode::Idle;
            if (a.fleeLegs > 0) {
                // A long flight: on from the same place, then it stops and looks back.
                Rng rng = fightRngFor(seed_, e, now);
                const int legs = a.fleeLegs - 1;
                const float speed = mover.metresPerStep / std::max(0.001f, kind.topSpeed);
                a.fleeLegs = 0;
                startFlee(e, a, kind, a.fleeX, a.fleeY, rng, speed, 0.0f, legs);
                if (a.mode == AnimalMode::Flee) {
                    return true;
                }
            }
            if (a.wild && !kind.predator && a.temper == AnimalTemper::Calm) {
                lookUp(e, a, a.fleeX, a.fleeY, rules_.alertSeconds);
                return true;
            }
            return false;
        case AnimalMode::Stalk: return stalkStep(e, a, kind, now);
        case AnimalMode::Nuzzle:
        case AnimalMode::Petted: return nuzzleStep(e, a, kind, now);
        case AnimalMode::Chase:
        case AnimalMode::Roar:  // roared out: chaseStep sets off
        case AnimalMode::Fight: return chaseStep(e, a, kind, now);
        case AnimalMode::Feast:
        case AnimalMode::Gorge: return feastStep(e, a, kind, now);
        case AnimalMode::Seized:
            if (now < a.until) {
                fightStop(mover);
                a.nextThink = a.until;
                return true;
            }
            a.mode = AnimalMode::Idle;
            return false;
        default: break;
    }
    if (a.temper == AnimalTemper::Manhunter) {
        // Idle, but after the colony: takes the nearest colonist it can see.
        if (a.mode == AnimalMode::Sleep) {
            a.mode = AnimalMode::Idle;
        }
        const Entity target = now >= a.huntAfter ? nearestColonist(e, rules_.manhunterSight) : kNoEntity;
        if (target != kNoEntity) {
            beginChase(e, a, kind, target, AnimalTemper::Manhunter, a.temperUntil);
            return a.mode == AnimalMode::Roar || chaseStep(e, a, kind, now);
        }
    }
    return false;
}

// Animals charge in straight lines. A mad one with a wall, a tree or rock in its way goes a few metres to one side of the
// line and tries from there. It used to try again from the same spot: a squirrel stood in sight of a base for a day, and
// kept its alarm on (soak, temperate 256 seed 15 day 13).
void AnimalSystem::goRound(Entity e, Animal& a, const Kind& kind, int64_t now, Entity enemy) {
    const entt::registry& reg = things_.registry();
    const Position pos = reg.get<Position>(e);
    const Position target = reg.get<Position>(enemy);
    Rng rng = fightRngFor(seed_, e, now);
    const float ahead = std::atan2(target.y - pos.y, target.x - pos.x);
    const float side = rng.unit() < 0.5f ? 1.0f : -1.0f;
    for (const float turn : {0.6f, -0.6f, 1.2f, -1.2f, 1.8f, -1.8f, 2.6f, -2.6f}) {
        const float angle = ahead + side * turn;
        for (const float metres : {rng.range(6.0f, 14.0f), 3.0f}) {
            if (walkAt(e, a, kind, pos.x + std::cos(angle) * metres, pos.y + std::sin(angle) * metres, 1.0f, AnimalMode::Wander)) {
                // It looks for its enemy again once it is there.
                a.huntAfter = now + 2 + static_cast<int64_t>(metres / std::max(0.01f, kind.topSpeed));
                a.nextThink = now + 2;
                return;
            }
        }
    }
}

bool AnimalSystem::chaseStep(Entity e, Animal& a, const Kind& kind, int64_t now) {
    entt::registry& reg = things_.registry();
    Mover& mover = reg.get<Mover>(e);
    if (melee_ != nullptr && melee_->winding(e)) {
        fightStop(mover);  // mid-swing: it holds still
        a.nextThink = now + 1;
        return true;
    }
    if (a.burrow != BurrowPhase::None) {
        a.nextThink = now + 1;  // the burrow has it (AnimalBurrow.cpp)
        return true;
    }
    if (fighters_ != nullptr && fighters_->pouncing(e)) {
        a.nextThink = now + 1;  // in the air: FighterSystem::pounceStep has it
        return true;
    }
    if (thrown_ != nullptr && thrown_->grabbing(e)) {
        fightStop(mover);  // someone in its jaws, or about to be: ThrowSystem has it
        a.mode = AnimalMode::Fight;
        a.nextThink = now + 1;
        return true;
    }
    const Entity enemy = a.enemy;
    const bool valid = enemy != kNoEntity && reg.valid(enemy) && reg.all_of<Position, Posture>(enemy) && things_.spawned(enemy);
    const bool dead = valid && fightDead(reg, enemy);
    const bool enemyAnimal = valid && reg.all_of<Animal>(enemy);

    // A kill: a predator goes to eat it.
    if (valid && dead && enemyAnimal && kind.predator && a.temper != AnimalTemper::Manhunter) {
        ++saved_.stats.kills;
        fightStop(mover);
        a.mode = AnimalMode::Feast;
        a.temper = AnimalTemper::Calm;
        a.nextThink = now;
        return true;
    }
    // An insect follows into its lair and out of it (AnimalTrack.cpp); others lose whoever is on another level.
    const auto otherLevel = [&](int l0, int l1) {
        return l0 != l1 && !(kind.tracker && map_.hasDeepLevel() && (l0 == 0 || l0 == Map::kDeepLevel) && (l1 == 0 || l1 == Map::kDeepLevel));
    };
    bool lost = !valid || dead || otherLevel(reg.get<Position>(enemy).level, reg.get<Position>(e).level) || now >= a.until;
    if (!lost) {
        const Position& p = reg.get<Position>(e);
        const Position& q = reg.get<Position>(enemy);
        const float giveUp = a.temper == AnimalTemper::Revenge ? rules_.revengeGiveUp : rules_.chaseGiveUp;
        lost = map_.apart(p.x, p.y, p.level, q.x, q.y, q.level) > giveUp;
        const Health* h = reg.try_get<Health>(enemy);
        // Revenge is over once the one it fought can't fight on.
        lost = lost || (a.temper == AnimalTemper::Revenge && h != nullptr && h->downed);
    }
    const auto finish = [&](bool cannotReach) {
        fightStop(mover);
        a.mode = AnimalMode::Idle;
        a.enemy = kNoEntity;
        a.nextThink = now + (cannotReach ? kFightGiveUpWait : 2);
        if (kind.predator && a.temper != AnimalTemper::Manhunter) {
            a.huntAfter = now + rules_.huntCooldown;
        }
        if (cannotReach && a.temper == AnimalTemper::Manhunter) {
            goRound(e, a, kind, now, enemy);
        }
        if (a.temper == AnimalTemper::Hunting || a.temper == AnimalTemper::Revenge) {
            a.temper = AnimalTemper::Calm;
        }
    };
    if (lost) {
        finish(false);
        return true;
    }
    // A beast with a `grab` plunges at someone a few metres off, picks them up and flings them (thrown-bodies.md).
    const bool sameLevel = reg.get<Position>(e).level == reg.get<Position>(enemy).level;
    if (sameLevel && thrown_ != nullptr && isAdult(e) && (melee_ == nullptr || melee_->ready(e)) && thrown_->startGrab(e, enemy)) {
        fightStop(mover);
        a.mode = AnimalMode::Fight;
        a.nextThink = now + 1;
        return true;
    }
    if (reg.any_of<Held, Thrown>(enemy)) {
        fightStop(mover);  // in another's jaws, or still in the air: it waits
        a.nextThink = now + 2;
        return true;
    }
    const Position& pos = reg.get<Position>(e);
    const Position& target = reg.get<Position>(enemy);
    // Prey keeps running while it is hunted.
    if (enemyAnimal) {
        Animal& pa = reg.get<Animal>(enemy);
        const bool caught = melee_ != nullptr && melee_->inReach(e, enemy);
        if (caught && pa.temper == AnimalTemper::Calm && pa.started && !fightDead(reg, enemy)) {
            // In the predator's jaws: it freezes (and so can be bitten), for as long as the predator keeps at it.
            if (pa.mode != AnimalMode::Seized || pa.until < now + rules_.seizedSteps / 3) {
                Mover& pm = reg.get<Mover>(enemy);
                fightStop(pm);
                pa.mode = AnimalMode::Seized;
                pa.until = now + rules_.seizedSteps;
                pa.nextThink = pa.until;
            }
        } else if (pa.temper == AnimalTemper::Calm && pa.mode != AnimalMode::Flee && pa.mode != AnimalMode::Seized && pa.started) {
            if (const Kind* pk = kindOf(enemy)) {
                Rng rng = fightRngFor(seed_, enemy, now);
                wake(enemy);
                startFlee(enemy, pa, *pk, pos.x, pos.y, rng, rules_.preyFleeSpeed);
            }
        }
    }
    if (melee_ != nullptr && melee_->inReach(e, enemy)) {
        fightStop(mover);
        a.mode = AnimalMode::Fight;
        if (melee_->ready(e)) {
            melee_->attack(e, enemy, false);
        }
        a.nextThink = now + 1;
        return true;
    }
    // Out of reach: run at it. The goal is set again when it has moved or the last walk is over.
    const float d = std::sqrt(fightDist2(pos.x, pos.y, target.x, target.y));
    // A burrower far off digs in and comes up beside it instead (AnimalBurrow.cpp).
    if (kind.burrower && sameLevel && target.level == 0 && startDive(e, a, kind, d, now)) {
        return true;
    }
    // A raptor springs the last few metres (`pounce`, animal-fights.md): not the young, not at someone on a horse.
    if (kind.pounces && sameLevel && fighters_ != nullptr && isAdult(e) && !reg.all_of<Rider>(enemy) && fighters_->spring(e, enemy)) {
        a.mode = AnimalMode::Chase;
        a.nextThink = now + 1;
        return true;
    }
    // A hive insect goes round walls, and through a door it can't get past (AnimalTrack.cpp).
    if (kind.tracker && trackChase(e, a, kind, enemy, now)) {
        return true;
    }
    if (!sameLevel) {
        finish(true);  // no way there
        return true;
    }
    const bool moved = fightDist2(static_cast<float>(a.goal.x) + 0.5f, static_cast<float>(a.goal.y) + 0.5f, target.x, target.y) >
                       kFightRetarget * kFightRetarget;
    if (a.mode != AnimalMode::Chase || mover.arrived() || mover.gaveUp || moved) {
        mover.gaveUp = false;
        if (!walkAt(e, a, kind, target.x, target.y, 1.0f, AnimalMode::Chase)) {
            finish(true);
            return true;
        }
    }
    a.nextThink = now + (d > kFightFarMetres ? kFightFarCheck : 1);
    return true;
}

// ---- Predators ---------------------------------------------------------------------------------------

bool AnimalSystem::startHunt(Entity e, Animal& a, const Kind& kind, Rng& rng) {
    (void)rng;
    entt::registry& reg = things_.registry();
    const int64_t now = time_.seconds;
    const Position& pos = reg.get<Position>(e);
    const float myCap = capacity(kind, now - a.bornAt);
    const float maxSize = myCap * rules_.preyMaxRatio * (1.0f + rules_.packPrey * static_cast<float>(packSize(e, a) - 1));
    const float maxPerson = myCap * rules_.preyMaxRatio;
    const float r2 = rules_.huntRadius * rules_.huntRadius;
    struct Candidate {
        Entity pawn;
        float d2;       // the distance squared, less for easy prey (the young, the hurt, one on its own)
        bool colonist;
    };
    std::vector<Candidate> found;
    for (const auto [other, thing, op] : reg.view<const Thing, const Position>().each()) {
        if (thing.category != ThingCategory::Pawn || other == e || op.level != pos.level || !things_.spawned(other) ||
            fightDead(reg, other)) {
            continue;
        }
        const float d2 = fightDist2(pos.x, pos.y, op.x, op.y);
        if (d2 > r2) {
            continue;
        }
        if (const Animal* oa = reg.try_get<Animal>(other)) {
            const Kind* ok = kindOf(other);
            if (ok == nullptr || ok->predator || !oa->started || oa->mode == AnimalMode::Leave) {
                continue;
            }
            if (capacity(*ok, now - oa->bornAt) > maxSize) {
                continue;
            }
            const Health* oh = reg.try_get<Health>(other);
            const bool hurtPrey = oh != nullptr && !oh->injuries.empty();
            const bool young = stageAt(*ok, now - oa->bornAt) + 1 < static_cast<int>(ok->stages.size());
            found.push_back(Candidate{other, d2 * (young ? 0.5f : 1.0f) * (hurtPrey ? 0.5f : 1.0f) * (oa->herd == 0 ? 0.8f : 1.0f), false});
        } else if (fightPlayerSide(reg, other)) {
            if (defs_.get(thing.def).number("race.baseBodySize", 1.0) > static_cast<double>(maxPerson)) {
                continue;
            }
            // Alone: no other colonist who can fight within loneRadius.
            bool alone = true;
            for (const auto [friendPawn, ft, fp] : reg.view<const Thing, const Position>().each()) {
                if (friendPawn == other || ft.category != ThingCategory::Pawn || fp.level != op.level || reg.all_of<Animal>(friendPawn) ||
                    !fightPlayerSide(reg, friendPawn) || !things_.spawned(friendPawn)) {
                    continue;
                }
                const Health* fh = reg.try_get<Health>(friendPawn);
                if ((fh == nullptr || !fh->incapacitated()) && fightDist2(op.x, op.y, fp.x, fp.y) <= rules_.loneRadius * rules_.loneRadius) {
                    alone = false;
                    break;
                }
            }
            if (alone) {
                found.push_back(Candidate{other, d2, true});
            }
        }
    }
    std::sort(found.begin(), found.end(), [](const Candidate& x, const Candidate& y) {
        return x.d2 != y.d2 ? x.d2 < y.d2 : x.pawn < y.pawn;
    });
    for (size_t i = 0; i < found.size() && i < 3; ++i) {
        const Candidate& c = found[i];
        const Position& op = reg.get<Position>(c.pawn);
        const CellPos cell = cellOf(op);
        if (!map_.walkable(cell) ||
            !straightWalkIsClear(map_, pos.x, pos.y, static_cast<float>(cell.x) + 0.5f, static_cast<float>(cell.y) + 0.5f, kPawnRadius, pos.level)) {
            continue;
        }
        ++saved_.stats.hunts;
        // One that hunts in a pack runs its prey down over a long way; one that hunts alone has a short sprint in it.
        const int64_t chaseUntil = now + (kind.herdMax > 1 || c.colonist ? rules_.huntChaseSteps : std::min(rules_.sprintSteps, rules_.huntChaseSteps));
        const float dx = op.x - pos.x;
        const float dy = op.y - pos.y;
        const AnimalMode preyMode = c.colonist ? AnimalMode::Idle : reg.get<Animal>(c.pawn).mode;
        if (!c.colonist) {
            callPack(e, a, kind, c.pawn, now + rules_.stalkSteps);
            if (dx * dx + dy * dy > rules_.pounceRange * rules_.pounceRange && preyMode != AnimalMode::Flee && preyMode != AnimalMode::Alert) {
                // It creeps up first; the prey and its herd know nothing yet.
                ++saved_.stats.stalks;
                beginChase(e, a, kind, c.pawn, AnimalTemper::Calm, now + rules_.stalkSteps);
                a.mode = AnimalMode::Stalk;
                return true;
            }
        }
        beginChase(e, a, kind, c.pawn, c.colonist ? AnimalTemper::Hunting : AnimalTemper::Calm, chaseUntil);
        if (c.colonist) {
            a.temperUntil = now + rules_.huntChaseSteps;
        } else {
            // The herd of the prey runs too.
            Animal& pa = reg.get<Animal>(c.pawn);
            const uint32_t herd = pa.herd;
            if (herd != 0) {
                std::vector<Entity> mates;
                for (const auto [mate, ma, mp] : reg.view<Animal, const Position>().each()) {
                    if (ma.herd == herd && mate != c.pawn && ma.temper == AnimalTemper::Calm && ma.started &&
                        fightDist2(mp.x, mp.y, op.x, op.y) <= rules_.herdAlert * rules_.herdAlert && !fightDead(reg, mate)) {
                        mates.push_back(mate);
                    }
                }
                std::sort(mates.begin(), mates.end());
                for (const Entity mate : mates) {
                    if (const Kind* mk = kindOf(mate)) {
                        Rng mr = fightRngFor(seed_, mate, now);
                        startFlee(mate, reg.get<Animal>(mate), *mk, pos.x, pos.y, mr, rules_.preyFleeSpeed);
                    }
                }
            }
        }
        return true;
    }
    a.huntAfter = now + rules_.huntLook;
    return false;
}

float AnimalSystem::meatNutritionOf(Entity corpse) const {
    const entt::registry& reg = things_.registry();
    const Kind* kind = kindOf(corpse);
    if (kind == nullptr) {
        return 0.0f;
    }
    const Animal& a = reg.get<Animal>(corpse);
    const double meat = defs_.get(reg.get<Thing>(corpse).def).number("race.meatAmount", 0.0);
    const float growth = kind->bodySize > 0.0f ? capacity(*kind, a.diedAt >= 0 ? a.diedAt - a.bornAt : time_.seconds - a.bornAt) / kind->bodySize : 1.0f;
    return static_cast<float>(meat) * growth * rules_.meatNutrition;
}

bool AnimalSystem::feastStep(Entity e, Animal& a, const Kind& kind, int64_t now) {
    entt::registry& reg = things_.registry();
    Mover& mover = reg.get<Mover>(e);
    const Entity corpse = a.enemy;
    const bool here = corpse != kNoEntity && reg.valid(corpse) && reg.all_of<Position, Animal>(corpse) && fightDead(reg, corpse);
    if (!here) {
        fightStop(mover);
        a.mode = AnimalMode::Idle;
        a.enemy = kNoEntity;
        a.nextThink = now + 2;
        return true;
    }
    const Position& pos = reg.get<Position>(e);
    const Position& cp = reg.get<Position>(corpse);
    if (a.mode == AnimalMode::Gorge) {
        if (now < a.until) {
            a.nextThink = a.until;
            return true;
        }
        // Its pack mates at the kill have had their share.
        std::vector<Entity> mates;
        if (a.herd != 0) {
            for (const auto [mate, ma, mp] : reg.view<Animal, const Position>().each()) {
                if (mate != e && ma.herd == a.herd && ma.enemy == corpse && (ma.mode == AnimalMode::Feast || ma.mode == AnimalMode::Gorge) &&
                    fightDist2(mp.x, mp.y, cp.x, cp.y) <= rules_.packRange * rules_.packRange) {
                    mates.push_back(mate);
                }
            }
        }
        std::sort(mates.begin(), mates.end());  // with too little for all, who eats must not hang on the order they are kept in
        // Each eats what it can hold; what is left stays there for the next (wildlife.md).
        const float all = meatNutritionOf(corpse);
        Animal& body = reg.get<Animal>(corpse);
        float left = all * (1.0f - body.eaten);
        const auto eat = [&](Animal& eater, const Kind& ek) {
            const float room = capacity(ek, now - eater.bornAt);
            const float had = std::max(0.0f, eater.food - foodFallPerSecond(ek, now - eater.bornAt) * static_cast<float>(now - eater.foodAt));
            const float bite = std::clamp(room - had, 0.0f, left);
            eater.food = had + bite;
            eater.foodAt = now;
            left -= bite;
        };
        eat(a, kind);
        for (const Entity mate : mates) {
            Animal& ma = reg.get<Animal>(mate);
            if (const Kind* mk = kindOf(mate)) {
                eat(ma, *mk);
            }
            fightStop(reg.get<Mover>(mate));
            ma.mode = AnimalMode::Idle;
            ma.enemy = kNoEntity;
            ma.nextThink = now + 2;
        }
        a.feeding = false;
        ++saved_.stats.meals;
        fightStop(mover);
        a.mode = AnimalMode::Idle;
        a.enemy = kNoEntity;
        a.nextThink = now + 2;
        body.eaten = all > 0.0f ? 1.0f - left / all : 1.0f;
        if (body.eaten < 0.9f) {
            body.nextThink = now;  // it is looked at again: it rots sooner now
            return true;
        }
        // Last: destroying a thing moves the last component of each kind into its place, so `a` and
        // `mover` may point at nothing afterwards.
        things_.destroy(corpse);
        return true;
    }
    if (fightDist2(pos.x, pos.y, cp.x, cp.y) <= kFightEatReach * kFightEatReach) {
        fightStop(mover);
        a.mode = AnimalMode::Gorge;
        a.until = now + rules_.gorgeSteps;
        a.nextThink = a.until;
        return true;
    }
    if (mover.arrived() || mover.gaveUp || a.goal.x != static_cast<int>(std::floor(cp.x)) || a.goal.y != static_cast<int>(std::floor(cp.y))) {
        mover.gaveUp = false;
        if (!walkAt(e, a, kind, cp.x, cp.y, 0.8f, AnimalMode::Feast)) {
            fightStop(mover);
            a.mode = AnimalMode::Idle;
            a.enemy = kNoEntity;
            a.huntAfter = now + rules_.huntCooldown;
            a.nextThink = now + kFightGiveUpWait;
            return true;
        }
    }
    a.nextThink = now + kFightFarCheck;
    return true;
}

}  // namespace colony
