// The war machines' own moves, the Sim's side (docs/design/mech-moves.md, MechMoves.h). A machine in a move stands or
// springs as the move says; its fighter plan and its ordinary blows wait until it is over (FighterSystem::pouncing).
#include "ColonySim/Combat.h"
#include "ColonySim/BodyMotion.h"
#include "ColonySim/Binders.h"
#include "ColonySim/Clock.h"
#include "ColonySim/Defense.h"
#include "ColonySim/Facilities.h"
#include "ColonySim/Fighters.h"
#include "ColonySim/Fire.h"
#include "ColonySim/Hash.h"
#include "ColonySim/Health.h"
#include "ColonySim/MechClusters.h"
#include "ColonySim/MechMoves.h"
#include "ColonySim/Melee.h"
#include "ColonySim/PawnCarry.h"
#include "ColonySim/Raids.h"
#include "ColonySim/Sim.h"
#include "ColonySim/Snapshot.h"
#include "ColonySim/Things.h"

#include <algorithm>
#include <cmath>
#include <string>
#include <vector>

namespace colony {

namespace {

constexpr int kMoveLookEvery = 5;    // steps between two looks for a move to make
constexpr int kMoveRest = 40;        // after a move it fights as usual for this long
constexpr int kMoveStruckSteps = 90; // how long it counts as under attack after a hit

int moveSteps(double seconds) {
    return std::max(0, static_cast<int>(std::lround(seconds * kStepsPerRealSecondAt1x)));
}

MechMoveKind moveKindFrom(const std::string& name) {
    static constexpr const char* kNames[] = {"hit", "area", "grab", "ram", "leap", "away", "dodge", "parry", "shell", "brood", "raise"};
    for (size_t i = 0; i < std::size(kNames); ++i) {
        if (name == kNames[i]) {
            return static_cast<MechMoveKind>(i);
        }
    }
    return MechMoveKind::Hit;
}

FactionId moveSideOf(const entt::registry& reg, Entity e) {
    const Faction* f = reg.try_get<Faction>(e);
    return f != nullptr ? f->id : kPlayerFaction;
}

// Whether `o` is somebody the machine fights: one it knows as an enemy, or one that fights it.
bool moveFoe(const entt::registry& reg, Entity machine, const Fighter& f, Entity o) {
    if (o == machine || moveSideOf(reg, machine) == moveSideOf(reg, o)) {
        return false;
    }
    if (o == f.target || std::any_of(f.known.begin(), f.known.end(), [&](const KnownEnemy& k) { return k.pawn == o; })) {
        return true;
    }
    const Fighter* theirs = reg.try_get<Fighter>(o);
    return theirs != nullptr && theirs->target == machine;
}

MechMoveSet readMoves(const DefDatabase& defs, const Def& def) {
    MechMoveSet set;
    set.lifeSteps = moveSteps(def.number("race.lifeSeconds", 0.0));
    set.deathStunSteps = moveSteps(def.number("race.deathStunSeconds", 0.0));
    set.drone = static_cast<int>(def.integer("race.drone", -1));
    // Its best tool: what `power` is times of.
    double best = 0.0;
    double bestPen = 0.0;
    std::string bestType = "Blunt";
    for (size_t i = 0; i < def.count("tools"); ++i) {
        const std::string at = "tools." + std::to_string(i);
        const double power = def.number((at + ".power").c_str(), 0.0);
        if (power > best) {
            best = power;
            bestPen = def.number((at + ".armorPenetration").c_str(), 0.0);
            bestType = def.textAt((at + ".capacities").c_str(), 0, "Blunt");
        }
    }
    for (size_t i = 0; i < std::min(def.count("moves"), kMostMechMoves); ++i) {
        const std::string at = "moves." + std::to_string(i) + ".";
        const auto num = [&](const char* name, double fallback) { return def.number((at + name).c_str(), fallback); };
        MechMoveSpec m;
        m.clip = def.text((at + "clip").c_str());
        m.clipOther = def.text((at + "clipOther").c_str(), m.clip);
        m.kind = moveKindFrom(def.text((at + "kind").c_str()));
        m.minRange = static_cast<float>(num("minRange", 0.0));
        m.maxRange = static_cast<float>(num("maxRange", 1.0));
        m.steps = std::max(1, moveSteps(num("seconds", 1.0)));
        for (size_t s = 0; s < def.count((at + "strikes").c_str()); ++s) {
            m.strikes.push_back(std::clamp(moveSteps(def.numberAt((at + "strikes").c_str(), s, 0.0)), 1, m.steps));
        }
        m.cooldown = moveSteps(num("cooldownSeconds", 10.0));
        m.chance = static_cast<float>(num("chance", 1.0));
        m.damage = static_cast<float>(num("damage", best * num("power", 0.0)));
        m.penetration = static_cast<float>(num("penetration", bestPen));
        m.damageType = defs.idOf("DamageTypes", def.text((at + "damageDef").c_str(), bestType));
        m.radius = static_cast<float>(num("radius", 0.0));
        const double arc = num("arcDegrees", 360.0);
        m.arcCos = arc >= 360.0 ? -2.0f : static_cast<float>(std::cos(arc * 0.5 * 3.14159265358979 / 180.0));
        m.push = static_cast<float>(num("push", 0.0));
        m.down = def.flag((at + "down").c_str());
        m.foes = std::max(1, static_cast<int>(num("foes", 1.0)));
        m.ignites = def.flag((at + "ignites").c_str());
        m.speed = static_cast<float>(num("speed", 0.0)) / static_cast<float>(kStepsPerRealSecondAt1x);
        m.from = moveSteps(num("from", 0.0));
        m.to = moveSteps(num("to", 0.0));
        m.weapon = defs.idOf("Things", def.text((at + "weapon").c_str()));
        m.makes = defs.idOf("Things", def.text((at + "makes").c_str()));
        m.count = static_cast<int>(num("count", 0.0));
        m.charges = static_cast<int>(num("charges", -1.0));
        m.struckOnly = def.flag((at + "struckOnly").c_str());
        set.moves.push_back(std::move(m));
    }
    return set;
}

}  // namespace

const MechMoveSet& Sim::mechMovesOf(DefId def) const {
    if (moveSets_.empty()) {
        moveSets_.resize(defs_->size());
        for (const DefId id : defs_->idsOfKind("Things")) {
            const Def& d = defs_->get(id);
            if (d.has("moves") || d.has("race.lifeSeconds") || d.has("race.deathStunSeconds") || d.has("race.drone")) {
                moveSets_[id.value] = readMoves(*defs_, d);
            }
        }
    }
    static const MechMoveSet kNone;
    return def.value < moveSets_.size() ? moveSets_[def.value] : kNone;
}

float Sim::moveGap(Entity a, Entity b) const {
    const entt::registry& reg = things_->registry();
    const Position& pa = reg.get<Position>(a);
    const Position& pb = reg.get<Position>(b);
    if (pa.level != pb.level) {
        return 1e9f;
    }
    return std::max(0.0f, std::hypot(pb.x - pa.x, pb.y - pa.y) - combat_->motion().bodyRadius(a) - combat_->motion().bodyRadius(b));
}

std::vector<Entity> Sim::moveFoes(Entity machine, const Fighter& f, float reach, float arcCos, float dirX, float dirY) const {
    const entt::registry& reg = things_->registry();
    const Position& at = reg.get<Position>(machine);
    std::vector<Entity> out;
    for (const auto [o, thing, pos, health] : reg.view<const Thing, const Position, const Health>().each()) {
        if (thing.category != ThingCategory::Pawn || health.dead || pos.level != at.level || std::fabs(pos.x - at.x) > reach + 4.0f ||
            std::fabs(pos.y - at.y) > reach + 4.0f || !moveFoe(reg, machine, f, o) || moveGap(machine, o) > reach) {
            continue;
        }
        const float dx = pos.x - at.x;
        const float dy = pos.y - at.y;
        const float d = std::hypot(dx, dy);
        if (arcCos > -1.5f && d > 0.05f && (dx * dirX + dy * dirY) / d < arcCos) {
            continue;
        }
        out.push_back(o);
    }
    std::sort(out.begin(), out.end());
    return out;
}

// A blow of a move: damage through the armour, and the body thrown away from (or, for a throw, along) the machine.
void Sim::moveBlow(Entity machine, const MechMoveSpec& m, Entity victim, float dirX, float dirY, float push) {
    entt::registry& reg = things_->registry();
    if (!reg.valid(victim) || !things_->spawned(victim) || !reg.all_of<Position, Health>(victim)) {
        return;
    }
    const Position from = reg.get<Position>(machine);
    HitFrom blow;
    blow.known = true;
    blow.blow = true;
    blow.x = from.x;
    blow.y = from.y;
    if (m.damage > 0.0f && m.damageType.valid()) {
        Rng rng(splitMix64(static_cast<uint64_t>(time_.steps) * 0x9E3779B97F4A7C15ULL ^ (static_cast<uint64_t>(entt::to_integral(victim)) << 20) ^
                           entt::to_integral(machine)));
        combat_->strikePawn(victim, m.damageType, m.damage, m.penetration, rng, blow);
        fighters_->struck(victim, machine);
    }
    if (m.ignites) {
        fire_->setPawnAlight(victim, time_.steps);
    }
    if (!reg.valid(victim) || !things_->spawned(victim) || health_->incapacitated(victim)) {
        return;
    }
    // Something as heavy as itself only rocks; people and small machines fly.
    const float mine = std::max(0.1f, combat_->motion().bodyRadius(machine));
    const float theirs = combat_->motion().bodyRadius(victim);
    const float thrown = push * std::clamp(mine / std::max(0.1f, theirs), 0.2f, 1.0f);
    if (m.down && theirs < mine * 1.05f) {
        combat_->knockDown(victim, HitFrom{}, m.damage);
        if (thrown > 0.0f) {
            combat_->motion().blastThrow(victim, dirX, dirY, thrown, 18);
        }
    } else if (thrown > 0.0f) {
        combat_->motion().push(victim, dirX, dirY, thrown, 12);
    }
}

void Sim::startMechMove(Entity machine, MechMove& move, const MechMoveSet& set, int index, Entity target) {
    entt::registry& reg = things_->registry();
    const MechMoveSpec& m = set.moves[static_cast<size_t>(index)];
    const Position& at = reg.get<Position>(machine);
    move.move = index;
    move.step = 0;
    ++move.serial;
    move.target = target;
    move.other = false;
    if (reg.valid(target) && reg.all_of<Position>(target)) {
        const Position& to = reg.get<Position>(target);
        const float dx = to.x - at.x;
        const float dy = to.y - at.y;
        const float d = std::hypot(dx, dy);
        if (d > 0.01f) {
            move.dirX = dx / d;
            move.dirY = dy / d;
        }
        move.aimX = to.x;
        move.aimY = to.y;
        move.aimZ = map_.heightAt(to.x, to.y, to.level);
    }
    move.wait[static_cast<size_t>(index)] = m.cooldown + m.steps;
    fighters_->holdStill(machine);
    combat_->cancelAim(machine);
    if (Posture* posture = reg.try_get<Posture>(machine); posture != nullptr && m.kind != MechMoveKind::Brood) {
        posture->facingX = move.dirX;
        posture->facingY = move.dirY;
    }
    if (m.kind == MechMoveKind::Away || m.kind == MechMoveKind::Dodge) {
        // Back from it, or to the side that has room.
        const float bx = -move.dirX;
        const float by = -move.dirY;
        if (m.kind == MechMoveKind::Away) {
            move.dirX = bx;
            move.dirY = by;
        } else {
            move.other = (splitMix64(static_cast<uint64_t>(time_.steps) ^ entt::to_integral(machine)) & 1U) != 0U;
            const float far = m.speed * static_cast<float>(m.to - m.from);
            const auto room = [&](float side) { return combat_->motion().fits(machine, at.x + by * side * far, at.y - bx * side * far, at.level); };
            if (!room(move.other ? -1.0f : 1.0f)) {
                move.other = !move.other;
            }
            const float side = move.other ? -1.0f : 1.0f;
            move.dirX = by * side;
            move.dirY = -bx * side;
        }
    }
    if (m.kind == MechMoveKind::Parry) {
        // The blow on its way is beaten aside: its owner reels and has to begin again.
        if (Melee* theirs = reg.valid(target) ? reg.try_get<Melee>(target) : nullptr) {
            theirs->phase = MeleePhase::Recovery;
            theirs->stepsLeft = 36;
            theirs->noDefendUntil = time_.steps + 24;
        }
    }
}

void Sim::endMechMove(Entity machine, MechMove& move) {
    move.move = -1;
    move.step = 0;
    move.target = kNoEntity;
    move.rest = kMoveRest;
    if (Mover* mover = things_->registry().try_get<Mover>(machine)) {
        mover->vx = 0.0f;
        mover->vy = 0.0f;
    }
}

void Sim::noteMechMove(Entity machine, const MechMoveSpec& m, float x, float y, float amount) {
    const Position& at = things_->registry().get<Position>(machine);
    Event e;
    e.type = EventType::MechMoveStruck;
    e.thing = machine;
    e.def = things_->registry().get<Thing>(machine).def;
    e.message = m.clip;
    e.x = x;
    e.y = y;
    e.z = map_.heightAt(x, y, at.level);
    e.cell = CellPos{static_cast<int>(std::floor(x)), static_cast<int>(std::floor(y)), at.level};
    e.amount = amount;
    e.count = static_cast<int>(m.kind);
    events_.push_back(std::move(e));
}

void Sim::strikeMechMove(Entity machine, const MechMoveSpec& m, size_t blow) {
    entt::registry& reg = things_->registry();
    const MechMove move = reg.get<MechMove>(machine);
    const Fighter f = reg.get<Fighter>(machine);  // a copy: what follows makes pawns
    const Position at = reg.get<Position>(machine);
    const bool targetHere = move.target != kNoEntity && reg.valid(move.target) && things_->spawned(move.target) && reg.all_of<Position, Health>(move.target);
    const float ahead = combat_->motion().bodyRadius(machine);
    switch (m.kind) {
        case MechMoveKind::Hit:
        case MechMoveKind::Leap: {
            noteMechMove(machine, m, at.x + move.dirX * ahead, at.y + move.dirY * ahead, 1.0f);
            if (targetHere && moveGap(machine, move.target) <= std::max(m.maxRange, 1.0f) + 0.4f + (m.kind == MechMoveKind::Leap ? -m.maxRange + 1.0f : 0.0f)) {
                const bool last = blow + 1 >= m.strikes.size();
                MechMoveSpec one = m;
                one.down = m.down && last;
                moveBlow(machine, one, move.target, move.dirX, move.dirY, last ? m.push : 0.0f);
            }
            break;
        }
        case MechMoveKind::Area: {
            noteMechMove(machine, m, at.x, at.y, m.radius);
            for (const Entity o : moveFoes(machine, f, m.radius, m.arcCos, move.dirX, move.dirY)) {
                const Position& to = reg.get<Position>(o);
                const float d = std::max(0.05f, std::hypot(to.x - at.x, to.y - at.y));
                moveBlow(machine, m, o, (to.x - at.x) / d, (to.y - at.y) / d, m.push);
            }
            if (m.ignites) {
                fire_->ignite(CellPos{static_cast<int>(std::floor(at.x + move.dirX * m.radius * 0.5f)),
                                      static_cast<int>(std::floor(at.y + move.dirY * m.radius * 0.5f)), at.level});
            }
            break;
        }
        case MechMoveKind::Grab: {
            if (!targetHere || moveGap(machine, move.target) > m.maxRange + 0.5f) {
                break;  // it stepped out of the hands
            }
            if (blow == 0) {
                noteMechMove(machine, m, at.x + move.dirX * ahead, at.y + move.dirY * ahead, 1.0f);
                MechMoveSpec squeeze = m;
                squeeze.damage = m.damage * 0.4f;
                squeeze.down = false;
                moveBlow(machine, squeeze, move.target, move.dirX, move.dirY, 0.0f);
                if (reg.valid(move.target) && !health_->incapacitated(move.target)) {
                    Stunned& held = reg.get_or_emplace<Stunned>(move.target);
                    held.stepsLeft = std::max(held.stepsLeft, m.strikes.size() > 1 ? m.strikes[1] - m.strikes[0] + 1 : 1);
                }
            } else {
                // Thrown to its left or right, whichever way is open.
                float tx = -move.dirY;
                float ty = move.dirX;
                if (!combat_->motion().fits(move.target, at.x + tx * 3.0f, at.y + ty * 3.0f, at.level)) {
                    tx = -tx;
                    ty = -ty;
                }
                MechMoveSpec thrown = m;
                thrown.damage = m.damage * 0.6f;
                moveBlow(machine, thrown, move.target, tx, ty, m.push);
            }
            break;
        }
        case MechMoveKind::Shell: {
            if (!m.weapon.valid()) {
                break;
            }
            Rng rng(splitMix64(static_cast<uint64_t>(time_.steps) ^ (static_cast<uint64_t>(entt::to_integral(machine)) << 24)));
            combat_->fireFrom(machine, m.weapon, at.x + move.dirX * ahead, at.y + move.dirY * ahead, map_.heightAt(at.x, at.y, at.level) + 1.6f, at.level,
                              cellOf(at), move.aimX, move.aimY, move.aimZ + 0.2f, 0.0f, rng);
            noteMechMove(machine, m, move.aimX, move.aimY, 1.0f);
            break;
        }
        case MechMoveKind::Brood: {
            const bool ours = moveSideOf(reg, machine) == kPlayerFaction;
            const int steel = static_cast<int>(defs_->get(m.makes).number("race.broodSteel", 0.0)) * m.count;
            if (!m.makes.valid() || (ours && (facilities_->stored(defs_->idOf("Things", "Steel")) < steel))) {
                break;
            }
            int made = 0;
            for (int i = 0; i < 24 && made < m.count; ++i) {
                const float turn = static_cast<float>(i) * 0.785398f + static_cast<float>(i / 8) * 0.4f;
                const float far = ahead + 0.8f + static_cast<float>(i / 8) * 0.8f;
                const CellPos c{static_cast<int>(std::floor(at.x + std::cos(turn) * far)), static_cast<int>(std::floor(at.y + std::sin(turn) * far)), at.level};
                if (!map_.inBounds(c) || !map_.walkable(c) || map_.buildingAt(c) != kNoEntity) {
                    continue;
                }
                const Entity small = ours ? facilities_->makeMachine(m.makes, c) : clusters_->makeMachine(m.makes, c, 0);
                if (small == kNoEntity) {
                    continue;
                }
                ++made;
                if (!ours) {
                    reg.emplace_or_replace<Faction>(small, Faction{moveSideOf(reg, machine)});
                    Fighter& g = fighters_->enlist(small, "raiding");
                    g.advances = true;
                    g.leash = 0.0f;
                    g.hasGoal = true;
                    g.goal = f.hasGoal ? f.goal : cellOf(at);
                    g.known = f.known;
                    g.squad = 0;
                }
            }
            if (ours && made > 0) {
                facilities_->takeStored(defs_->idOf("Things", "Steel"), steel);
            }
            noteMechMove(machine, m, at.x, at.y, static_cast<float>(made));
            break;
        }
        case MechMoveKind::Raise: {
            noteMechMove(machine, m, move.aimX, move.aimY, m.radius);
            raiseWrecks(machine, m, move.move, move.aimX, move.aimY, f);
            break;
        }
        case MechMoveKind::Parry: {
            noteMechMove(machine, m, at.x + move.dirX * ahead, at.y + move.dirY * ahead, 1.0f);
            if (targetHere && moveGap(machine, move.target) <= 2.0f) {
                combat_->motion().throwBody(move.target, move.dirX, move.dirY, false, 1.0f);
            }
            break;
        }
        case MechMoveKind::Ram:
        case MechMoveKind::Away:
        case MechMoveKind::Dodge:
            break;
    }
}

int Sim::raiseCost(DefId machine) const {
    const Def& def = defs_->get(machine);
    if (!def.flag("race.mechanical") || def.flag("race.neverRaids") || !def.has("race.bandwidth") || def.text("race.core") == "MechCoreSuperheavy") {
        return 0;  // nothing to raise, or too big for it
    }
    const std::string core = def.text("race.core");
    return core == "MechCoreLight" ? 1 : core == "MechCoreMedium" ? 3 : 5;  // RimWorld's apocriton: 1 light, 3 medium, 5 heavy
}

std::vector<Entity> Sim::raisableWrecks(FactionId side, float x, float y, int level, float reach) const {
    const entt::registry& reg = things_->registry();
    std::vector<Entity> out;
    for (const auto [o, wreck, thing, pos, health] : reg.view<const MechWreck, const Thing, const Position, const Health>().each()) {
        // Fresh wrecks only: RimWorld's 3,600 ticks.
        if (health.dead && pos.level == level && time_.steps - wreck.fellAt < 1800 && moveSideOf(reg, o) == side && raiseCost(thing.def) > 0 &&
            !reg.all_of<CoreTaken>(o) && std::hypot(pos.x - x, pos.y - y) <= reach) {
            out.push_back(o);
        }
    }
    std::sort(out.begin(), out.end());
    return out;
}

void Sim::raiseWrecks(Entity machine, const MechMoveSpec& m, int index, float x, float y, const Fighter& f) {
    entt::registry& reg = things_->registry();
    const FactionId side = moveSideOf(reg, machine);
    for (const Entity wreck : raisableWrecks(side, x, y, reg.get<Position>(machine).level, m.radius)) {
        const DefId def = reg.get<Thing>(wreck).def;
        const int cost = raiseCost(def);
        int& left = reg.get<MechMove>(machine).charges[static_cast<size_t>(index)];
        if (left < cost) {
            continue;
        }
        const CellPos cell = cellOf(reg.get<Position>(wreck));
        if (!map_.walkable(cell)) {
            continue;
        }
        left -= cost;
        things_->destroy(wreck);
        const Entity up = side == kPlayerFaction ? facilities_->makeMachine(def, cell) : clusters_->makeMachine(def, cell, 0);
        if (up == kNoEntity || side == kPlayerFaction) {
            continue;
        }
        reg.emplace_or_replace<Faction>(up, Faction{side});
        Fighter& g = fighters_->enlist(up, "raiding");
        g.advances = true;
        g.leash = 0.0f;
        g.hasGoal = f.hasGoal;
        g.goal = f.goal;
        g.known = f.known;
    }
}

// Whether the machine may begin move `index` now, and at whom.
bool Sim::mechMoveFits(Entity machine, const MechMove& move, const MechMoveSet& set, size_t index, const Fighter& f, Entity& target) const {
    const entt::registry& reg = things_->registry();
    const MechMoveSpec& m = set.moves[index];
    if (move.wait[index] > 0 || move.charges[index] == 0 || (m.struckOnly && move.struck == 0)) {
        return false;
    }
    const Position& at = reg.get<Position>(machine);
    target = f.target;
    const bool here = f.target != kNoEntity && reg.valid(f.target) && things_->spawned(f.target) && reg.all_of<Position>(f.target) &&
                      reg.get<Position>(f.target).level == at.level && !health_->incapacitated(f.target);
    const auto clear = [&](float dx, float dy, float far) {
        for (float t = 0.4f; t < far; t += 0.4f) {
            if (!combat_->motion().fits(machine, at.x + dx * t, at.y + dy * t, at.level)) {
                return false;
            }
        }
        return true;
    };
    switch (m.kind) {
        case MechMoveKind::Hit:
        case MechMoveKind::Grab: {
            if (!here) {
                return false;
            }
            const float gap = moveGap(machine, f.target);
            if (m.kind == MechMoveKind::Grab && (combat_->motion().bodyRadius(f.target) > 0.7f * combat_->motion().bodyRadius(machine) ||
                                                 reg.all_of<KnockedDown>(f.target))) {
                return false;  // too big for its hands, or on the ground
            }
            return gap >= m.minRange && gap <= m.maxRange;
        }
        case MechMoveKind::Area:
            return static_cast<int>(moveFoes(machine, f, std::max(0.5f, m.maxRange), -2.0f, 1.0f, 0.0f).size()) >= m.foes;
        case MechMoveKind::Ram:
        case MechMoveKind::Leap: {
            if (!here) {
                return false;
            }
            const float gap = moveGap(machine, f.target);
            const Position& to = reg.get<Position>(f.target);
            const float d = std::max(0.05f, std::hypot(to.x - at.x, to.y - at.y));
            return gap >= m.minRange && gap <= m.maxRange && clear((to.x - at.x) / d, (to.y - at.y) / d, gap);
        }
        case MechMoveKind::Away: {
            // Somebody with hands on it: back to where its gun works.
            for (const Entity o : moveFoes(machine, f, m.maxRange, -2.0f, 1.0f, 0.0f)) {
                if (health_->incapacitated(o)) {
                    continue;
                }
                const Position& to = reg.get<Position>(o);
                const float d = std::max(0.05f, std::hypot(to.x - at.x, to.y - at.y));
                if (clear((at.x - to.x) / d, (at.y - to.y) / d, m.speed * static_cast<float>(m.to - m.from) * 0.7f)) {
                    target = o;
                    return true;
                }
            }
            return false;
        }
        case MechMoveKind::Dodge: {
            for (const KnownEnemy& k : f.known) {
                const Shooter* s = reg.valid(k.pawn) ? reg.try_get<Shooter>(k.pawn) : nullptr;
                if (s != nullptr && s->phase == ShotPhase::Aiming && s->target == machine && s->stepsLeft <= 8 && reg.all_of<Position>(k.pawn) &&
                    reg.get<Position>(k.pawn).level == at.level) {
                    target = k.pawn;
                    return true;
                }
            }
            return false;
        }
        case MechMoveKind::Parry: {
            for (const Entity o : moveFoes(machine, f, 2.5f, -2.0f, 1.0f, 0.0f)) {
                const Melee* theirs = reg.try_get<Melee>(o);
                if (theirs != nullptr && theirs->target == machine && theirs->phase == MeleePhase::Windup && theirs->stepsLeft <= 9 &&
                    combat_->motion().bodyRadius(o) <= 1.5f * combat_->motion().bodyRadius(machine)) {
                    target = o;
                    return true;
                }
            }
            return false;
        }
        case MechMoveKind::Shell: {
            if (!here) {
                return false;
            }
            const Position& to = reg.get<Position>(f.target);
            const float d = std::hypot(to.x - at.x, to.y - at.y);
            return d >= m.minRange && d <= m.maxRange && f.canFire;
        }
        case MechMoveKind::Brood:
            return moveSideOf(reg, machine) != kPlayerFaction ||
                   facilities_->stored(defs_->idOf("Things", "Steel")) >= static_cast<int>(defs_->get(m.makes).number("race.broodSteel", 0.0)) * m.count;
        case MechMoveKind::Raise: {
            const std::vector<Entity> wrecks = raisableWrecks(moveSideOf(reg, machine), at.x, at.y, at.level, m.maxRange);
            for (const Entity w : wrecks) {
                if (raiseCost(reg.get<Thing>(w).def) <= move.charges[index]) {
                    target = w;
                    return true;
                }
            }
            return false;
        }
    }
    return false;
}

void Sim::mechMovesStep(size_t eventsFrom) {
    entt::registry& reg = things_->registry();
    // Bullets that do more than wound: they set alight or poison whom they hit.
    const size_t eventsTo = events_.size();
    for (size_t i = eventsFrom; i < eventsTo; ++i) {
        const Event e = events_[i];
        if (e.type == EventType::ProjectileHit && e.target != kNoEntity && reg.valid(e.target) && e.def.valid()) {
            const Def& bullet = defs_->get(e.def);
            if (e.hit != ProjectileHitKind::Pawn || !bullet.has("onHit") || !reg.all_of<Health>(e.target)) {
                continue;
            }
            Rng rng(splitMix64(static_cast<uint64_t>(time_.steps) * 0x9E3779B97F4A7C15ULL ^ entt::to_integral(e.target) ^ (static_cast<uint64_t>(i) << 32)));
            if (rng.unit() < static_cast<float>(bullet.number("onHit.ignite", 0.0))) {
                fire_->setPawnAlight(e.target, time_.steps);
            }
            if (const double toxic = bullet.number("onHit.toxicPerDamage", 0.0) * static_cast<double>(e.amount); toxic > 0.0 && !defs_->get(reg.get<Thing>(e.target).def).flag("race.mechanical")) {
                const DefId buildup = defs_->idOf("Hediffs", "ToxicBuildup");
                health_->setEnvironmentSeverity(e.target, buildup, static_cast<float>(std::min(1.0, static_cast<double>(health_->environmentSeverity(e.target, buildup)) + toxic)));
            }
        }
    }

    // Machines that died since the last step, whatever killed them.
    std::vector<Entity> fallen;
    for (const auto [e, thing, health] : reg.view<const Thing, const Health>(entt::exclude<MechWreck>).each()) {
        if (health.dead && defs_->get(thing.def).flag("race.mechanical")) {
            fallen.push_back(e);
        }
    }
    std::sort(fallen.begin(), fallen.end());
    for (const Entity e : fallen) {
        reg.emplace<MechWreck>(e, MechWreck{time_.steps});
        if (const int stun = mechMovesOf(reg.get<Thing>(e).def).deathStunSteps; stun > 0) {
            // RimWorld's apocriton: its mind goes out of all of them at once.
            const FactionId side = moveSideOf(reg, e);
            std::vector<Entity> all;
            for (const auto [o, thing, health, faction] : reg.view<const Thing, const Health, const Faction>().each()) {
                if (faction.id == side && !health.dead && thing.category == ThingCategory::Pawn && defs_->get(thing.def).flag("race.mechanical")) {
                    all.push_back(o);
                }
            }
            std::sort(all.begin(), all.end());
            for (const Entity o : all) {
                Stunned& s = reg.get_or_emplace<Stunned>(o);
                s.stepsLeft = std::max(s.stepsLeft, stun);
            }
        }
        clusters_->bossFell(e);
    }

    std::vector<Entity> fresh;
    for (const auto [e, thing, health] : reg.view<const Thing, const Health>(entt::exclude<MechMove>).each()) {
        if (thing.category == ThingCategory::Pawn && !health.dead && mechMovesOf(thing.def).any()) {
            fresh.push_back(e);
        }
    }
    std::sort(fresh.begin(), fresh.end());
    for (const Entity e : fresh) {
        const MechMoveSet& set = mechMovesOf(reg.get<Thing>(e).def);
        MechMove& move = reg.emplace<MechMove>(e);
        move.rest = kMoveRest;
        for (size_t i = 0; i < set.moves.size(); ++i) {
            move.charges[i] = set.moves[i].charges;
        }
    }

    std::vector<Entity> machines;
    for (const Entity e : reg.view<MechMove>()) {
        machines.push_back(e);
    }
    std::sort(machines.begin(), machines.end());
    for (const Entity e : machines) {
        if (!reg.valid(e) || !reg.all_of<MechMove, Thing>(e)) {
            continue;
        }
        const MechMoveSet& set = mechMovesOf(reg.get<Thing>(e).def);
        {
            MechMove& move = reg.get<MechMove>(e);
            for (int& w : move.wait) {
                w = std::max(0, w - 1);
            }
            move.rest = std::max(0, move.rest - 1);
            move.struck = std::max(0, move.struck - 1);
            const Health* h = reg.try_get<Health>(e);
            if (h == nullptr || h->dead) {
                if (move.move >= 0) {
                    endMechMove(e, move);
                }
                continue;
            }
            if (set.lifeSteps > 0 && things_->spawned(e) && ++move.age >= set.lifeSteps) {
                health_->kill(e, DeathCause::VitalPartLost);  // it was only built to last this long
                continue;
            }
            const Fighter* f = reg.try_get<Fighter>(e);
            const bool cannot = !things_->spawned(e) || !reg.all_of<Position>(e) || f == nullptr || health_->incapacitated(e) ||
                                reg.any_of<KnockedDown, Stunned>(e) || clusterAsleep(reg, e);
            if (cannot) {
                if (move.move >= 0) {
                    endMechMove(e, move);
                }
                continue;
            }
            if (move.move < 0) {
                if (move.rest > 0 || set.moves.empty() || f->mode != FightMode::Fight || f->alert != Alert::Alerted || fighters_->pouncing(e) ||
                    (time_.steps + static_cast<int64_t>(entt::to_entity(e))) % kMoveLookEvery != 0) {
                    continue;
                }
                const Melee* own = reg.try_get<Melee>(e);
                const bool swinging = own != nullptr && own->phase == MeleePhase::Windup;
                for (size_t i = 0; i < set.moves.size(); ++i) {
                    Entity target = kNoEntity;
                    if (swinging && set.moves[i].kind != MechMoveKind::Parry) {
                        continue;  // the blow it has begun comes first
                    }
                    if (f->target == kNoEntity && f->known.empty()) {
                        break;
                    }
                    if (!mechMoveFits(e, move, set, i, *f, target)) {
                        continue;
                    }
                    const uint64_t roll = splitMix64(static_cast<uint64_t>(time_.steps) * 0x2545F4914F6CDD1DULL ^ (static_cast<uint64_t>(entt::to_integral(e)) << 8) ^ i);
                    if (static_cast<float>(roll % 1000U) * 0.001f >= set.moves[i].chance) {
                        continue;
                    }
                    startMechMove(e, move, set, static_cast<int>(i), target);
                    break;
                }
                if (move.move < 0) {
                    continue;
                }
            }
            ++move.step;
        }
        const MechMoveSpec& m = set.moves[static_cast<size_t>(reg.get<MechMove>(e).move)];
        const int step = reg.get<MechMove>(e).step;
        // The part of it that carries the body.
        if (m.speed > 0.0f && step > m.from && step <= m.to) {
            const MechMove move = reg.get<MechMove>(e);
            const bool toTarget = m.kind == MechMoveKind::Leap && reg.valid(move.target) && things_->spawned(move.target) && reg.all_of<Position>(move.target) &&
                                  moveGap(e, move.target) < 0.35f;
            const float got = toTarget ? 0.0f : combat_->motion().sweep(e, move.dirX * m.speed, move.dirY * m.speed);
            if (Mover* mover = reg.try_get<Mover>(e)) {
                mover->vx = move.dirX * got;
                mover->vy = move.dirY * got;
            }
            if (m.kind == MechMoveKind::Ram) {
                const Fighter f = reg.get<Fighter>(e);
                bool met = false;
                for (const Entity o : moveFoes(e, f, 0.35f, 0.0f, move.dirX, move.dirY)) {
                    if (reg.any_of<KnockedDown>(o) || health_->incapacitated(o)) {
                        continue;  // already on the ground
                    }
                    met = true;
                    moveBlow(e, m, o, move.dirX, move.dirY, m.push);
                    if (combat_->motion().bodyRadius(o) >= combat_->motion().bodyRadius(e)) {
                        reg.get<MechMove>(e).step = std::max(step, m.to);  // it ran into something its own size
                    }
                }
                const Position& at = reg.get<Position>(e);
                if (met) {
                    noteMechMove(e, m, at.x + move.dirX, at.y + move.dirY, 1.0f);
                }
                if (got < 0.4f * m.speed) {
                    reg.get<MechMove>(e).step = std::max(step, m.to);  // a wall: the run is over
                }
            }
        } else if (m.speed > 0.0f && step == m.to + 1) {
            if (Mover* mover = reg.try_get<Mover>(e)) {
                mover->vx = 0.0f;
                mover->vy = 0.0f;
            }
        }
        for (size_t s = 0; s < m.strikes.size(); ++s) {
            if (m.strikes[s] == step && reg.valid(e) && reg.all_of<MechMove, Fighter, Position>(e) && reg.get<MechMove>(e).move >= 0) {
                strikeMechMove(e, m, s);
                MechMove& move = reg.get<MechMove>(e);
                if (m.charges > 0 && m.kind == MechMoveKind::Brood && move.move >= 0) {
                    int& left = move.charges[static_cast<size_t>(move.move)];
                    left = std::max(0, left - m.count);
                }
            }
        }
        if (MechMove& move = reg.get<MechMove>(e); move.move >= 0 && move.step >= m.steps) {
            endMechMove(e, move);
        }
    }
}

int Sim::mechDrone() const {
    const entt::registry& reg = things_->registry();
    int level = -1;
    for (const auto [e, move, thing, health] : reg.view<const MechMove, const Thing, const Health>().each()) {
        (void)move;
        if (!health.dead && moveSideOf(reg, e) != kPlayerFaction && !clusterAsleep(reg, e)) {
            level = std::max(level, mechMovesOf(thing.def).drone);
        }
    }
    return level;
}

void Sim::mechMoveView(Entity entity, ThingView& view) const {
    const entt::registry& reg = things_->registry();
    const MechMove* move = reg.try_get<MechMove>(entity);
    if (move == nullptr) {
        return;
    }
    view.mechMoveSerial = move->serial;
    const MechMoveSet& set = mechMovesOf(reg.get<Thing>(entity).def);
    if (move->move >= 0 && static_cast<size_t>(move->move) < set.moves.size()) {
        const MechMoveSpec& m = set.moves[static_cast<size_t>(move->move)];
        view.mechMove = move->other ? m.clipOther : m.clip;
        view.mechMoveSteps = move->step;
        view.mechMoveX = move->aimX;
        view.mechMoveY = move->aimY;
    }
}

void Sim::hashMechMove(Entity e, StateHasher& h) const {
    const entt::registry& reg = things_->registry();
    if (const MechMove* m = reg.try_get<MechMove>(e)) {
        h.add(uint64_t{0x6D6F7665});
        h.add(m->move);
        h.add(m->step);
        h.add(m->serial);
        h.add(m->dirX);
        h.add(m->dirY);
        h.add(entt::to_integral(m->target));
        h.add(m->rest);
        h.add(m->age);
        for (const int w : m->wait) {
            h.add(w);
        }
        for (const int c : m->charges) {
            h.add(c);
        }
    }
    if (const MechWreck* w = reg.try_get<MechWreck>(e)) {
        h.add(w->fellAt);
    }
}

}  // namespace colony
