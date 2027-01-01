// Lugging a downed pawn by hand (sneed 2026-12-01, docs/design/pawn-carry.md).
#include "ColonySim/PawnCarry.h"

#include "ColonySim/Animals.h"
#include "ColonySim/Burials.h"
#include "ColonySim/Clock.h"
#include "ColonySim/Defs.h"
#include "ColonySim/Hash.h"
#include "ColonySim/Health.h"
#include "ColonySim/Jobs.h"
#include "ColonySim/PlayerParty.h"
#include "ColonySim/Prisoners.h"
#include "ColonySim/Things.h"

#include <algorithm>
#include <cmath>
#include <vector>

namespace colony {

namespace {

float pawnCarryDist(const Position& a, const Position& b) { return std::hypot(a.x - b.x, a.y - b.y); }

// A dead or broken-down machine. It is no longer carried (sneed 2026-12-10: "we no longer haul mechanoids for now, instead
// you access their core looting it"): F takes its core (PawnCarrier::canLootCore) and the wreck stays.
bool pawnCarryWreck(const Things& things, const entt::registry& reg, Entity e) {
    const Thing* thing = reg.try_get<Thing>(e);
    const Health* health = reg.try_get<Health>(e);
    return thing != nullptr && health != nullptr && (health->dead || health->downed) && thing->def.valid() &&
           things.defs().get(thing->def).flag("race.mechanical");
}

// How much further a wreck can be picked up from: it lies stretched out over its `race.wreckRadiusM` (sneed 2026-12-07,
// wrecks solid all over), so its middle is that far off when the carrier stands against it.
float pawnCarryWreckReach(const Things& things, const entt::registry& reg, Entity e) {
    if (!pawnCarryWreck(things, reg, e)) return 0.0f;
    return static_cast<float>(things.defs().get(reg.get<Thing>(e).def).number("race.wreckRadiusM", 0.0));
}

int pawnCarrySteps(float seconds) {
    return std::max(1, static_cast<int>(std::lround(seconds * static_cast<float>(kStepsPerRealSecondAt1x))));
}

}  // namespace

PawnCarryRules pawnCarryRulesFrom(const DefDatabase& defs) {
    PawnCarryRules r;
    const Def* def = defs.find("Rules", "PawnCarryRules");
    if (def == nullptr) {
        return r;
    }
    const auto num = [&](const char* key, float& out) { out = static_cast<float>(def->number(key, out)); };
    num("liftSeconds", r.liftSeconds);
    num("laySeconds", r.laySeconds);
    num("reachM", r.reachM);
    num("bedReachM", r.bedReachM);
    num("moveFactor", r.moveFactor);
    r.frontRescue = def->flag("frontRescue", r.frontRescue);
    r.frontInDanger = def->flag("frontInDanger", r.frontInDanger);
    r.frontCapture = def->flag("frontCapture", r.frontCapture);
    r.frontPlayer = def->flag("frontPlayer", r.frontPlayer);
    num("frontLiftSeconds", r.frontLiftSeconds);
    num("frontLaySeconds", r.frontLaySeconds);
    r.frontLiftSeconds = std::clamp(r.frontLiftSeconds, 0.1f, 10.0f);
    r.frontLaySeconds = std::clamp(r.frontLaySeconds, 0.1f, 10.0f);
    r.liftSeconds = std::clamp(r.liftSeconds, 0.1f, 10.0f);
    r.laySeconds = std::clamp(r.laySeconds, 0.1f, 10.0f);
    r.moveFactor = std::clamp(r.moveFactor, 0.05f, 1.0f);
    return r;
}

PawnCarrier::PawnCarrier(Things& things, HealthSystem& health, JobSystem& jobs) : things_(things), health_(health), jobs_(jobs) {}

int PawnCarrier::liftSteps(bool front) const { return pawnCarrySteps(front ? rules_.frontLiftSeconds : rules_.liftSeconds); }
int PawnCarrier::laySteps(bool front) const { return pawnCarrySteps(front ? rules_.frontLaySeconds : rules_.laySeconds); }

bool PawnCarrier::canCarry(Entity pawn, Entity target, std::string& error) const {
    const entt::registry& reg = things_.registry();
    if (!things_.spawned(target) || target == pawn || !reg.all_of<Health, Position>(target)) {
        error = "there is nobody there to carry";
        return false;
    }
    const Health& health = reg.get<Health>(target);
    if (pawnCarryWreck(things_, reg, target)) {
        error = "machines aren't carried: take the core out with the interact key";
        return false;
    }
    if (!health.downed && !health.dead) {
        error = "only a downed or dead person can be carried";
        return false;
    }
    const Thing* thing = reg.try_get<Thing>(target);
    if (reg.all_of<Animal>(target) || thing == nullptr || !thing->def.valid() ||
        things_.defs().get(thing->def).text("race.intelligence") != "Humanlike") {
        error = "only a person can be carried on the back";
        return false;
    }
    if (reg.all_of<HandCarried>(target) || (busy_ && busy_(target))) {
        error = "someone else has hold of them";
        return false;
    }
    if (jobs_.bedUnder(target) != kNoEntity) {
        error = "they are lying in a bed";
        return false;
    }
    const Position& at = reg.get<Position>(pawn);
    const Position& there = reg.get<Position>(target);
    if (at.level != there.level || pawnCarryDist(at, there) > rules_.reachM) {
        error = "too far away to pick up";
        return false;
    }
    return true;
}

bool PawnCarrier::canLootCore(Entity pawn, Entity wreck, DefId& core, std::string& error) const {
    const entt::registry& reg = things_.registry();
    if (!things_.spawned(pawn) || !reg.all_of<Position>(pawn) || !things_.spawned(wreck) || !reg.all_of<Position>(wreck) ||
        !pawnCarryWreck(things_, reg, wreck)) {
        error = "that is not a wrecked machine";
        return false;
    }
    if (!reg.get<Health>(wreck).dead) {
        error = "it isn't dead yet";
        return false;
    }
    if (reg.all_of<CoreTaken>(wreck)) {
        error = "its core has already been taken";
        return false;
    }
    core = things_.defs().idOf("Things", things_.defs().get(reg.get<Thing>(wreck).def).text("race.core"));
    if (!core.valid()) {
        error = "that machine has no core to take";
        return false;
    }
    const Position& at = reg.get<Position>(pawn);
    const Position& there = reg.get<Position>(wreck);
    if (at.level != there.level || pawnCarryDist(at, there) > rules_.reachM + pawnCarryWreckReach(things_, reg, wreck)) {
        error = "too far away to reach its core";
        return false;
    }
    return true;
}

Entity PawnCarrier::coreLootable(Entity pawn) const {
    const entt::registry& reg = things_.registry();
    if (!things_.spawned(pawn) || !reg.all_of<Position>(pawn) || reg.all_of<HandCarry>(pawn)) {
        return kNoEntity;
    }
    const Position& at = reg.get<Position>(pawn);
    std::vector<Entity> near;
    for (const auto [other, health, pos] : reg.view<const Health, const Position>().each()) {
        if (other != pawn && health.dead && pos.level == at.level && !reg.all_of<CoreTaken>(other) && pawnCarryWreck(things_, reg, other) &&
            pawnCarryDist(at, pos) <= rules_.reachM + pawnCarryWreckReach(things_, reg, other)) {
            near.push_back(other);
        }
    }
    std::sort(near.begin(), near.end());  // id order: the same pick after a load
    Entity best = kNoEntity;
    float bestD = 0.0f;
    for (const Entity other : near) {
        DefId core;
        std::string why;
        if (!canLootCore(pawn, other, core, why)) {
            continue;
        }
        const float d = pawnCarryDist(at, reg.get<Position>(other));
        if (best == kNoEntity || d < bestD) {
            best = other;
            bestD = d;
        }
    }
    return best;
}

bool PawnCarrier::pickUp(Entity pawn, Entity target, std::string& error) {
    entt::registry& reg = things_.registry();
    if (!things_.spawned(pawn) || !reg.all_of<Position>(pawn) || !(reg.all_of<PlayerControl>(pawn) || partyWith(reg, pawn))) {
        error = "that pawn isn't under direct control";
        return false;
    }
    if (health_.incapacitated(pawn)) {
        error = "that colonist is downed or dead";
        return false;
    }
    if (reg.all_of<HandCarry>(pawn)) {
        error = "already carrying someone";
        return false;
    }
    if (target == kNoEntity) {
        target = pickable(pawn);
        if (target == kNoEntity) {
            error = "nobody downed in reach";
            return false;
        }
    }
    if (!canCarry(pawn, target, error)) {
        return false;
    }
    if (Mover* mover = reg.try_get<Mover>(target)) {
        mover->path.clear();
        mover->next = 0;
        mover->vx = 0.0f;
        mover->vy = 0.0f;
    }
    if (Mover* own = reg.try_get<Mover>(pawn)) {
        own->vx = 0.0f;
        own->vy = 0.0f;
    }
    HandCarry c;
    c.carried = target;
    c.phase = CarryPhase::Lift;
    c.left = liftSteps(rules_.frontPlayer);
    reg.emplace_or_replace<HandCarry>(pawn, c);
    reg.emplace_or_replace<HandCarried>(target, HandCarried{pawn});
    return true;
}

Entity PawnCarrier::bedInReach(Entity pawn, CellPos* slot) const {
    const entt::registry& reg = things_.registry();
    const HandCarry* c = reg.valid(pawn) ? reg.try_get<HandCarry>(pawn) : nullptr;
    if (c == nullptr || !things_.spawned(c->carried) || !reg.all_of<Position>(pawn)) {
        return kNoEntity;
    }
    if (pawnCarryWreck(things_, reg, c->carried)) {
        return kNoEntity;  // a wreck goes on the ground
    }
    Entity bed = kNoEntity;
    CellPos cell;
    const bool own = !ownSide_ || ownSide_(c->carried);
    bool found = false;
    if (own) {
        found = jobs_.findPatientBed(c->carried, pawn, false, bed, cell);
    } else if (prisoners_ != nullptr) {
        found = prisoners_->findPrisonBed(c->carried, pawn, bed, cell);
    }
    if (!found) {
        return kNoEntity;
    }
    const Position& at = reg.get<Position>(pawn);
    const Position mid{static_cast<float>(cell.x) + 0.5f, static_cast<float>(cell.y) + 0.5f, cell.level};
    if (mid.level != at.level || pawnCarryDist(at, mid) > rules_.bedReachM) {
        return kNoEntity;
    }
    if (slot != nullptr) {
        *slot = cell;
    }
    return bed;
}

bool PawnCarrier::putDown(Entity pawn, std::string& error) {
    entt::registry& reg = things_.registry();
    HandCarry* c = reg.valid(pawn) ? reg.try_get<HandCarry>(pawn) : nullptr;
    if (c == nullptr) {
        error = "not carrying anyone";
        return false;
    }
    if (c->phase != CarryPhase::Carry) {
        error = "still lifting or laying them";
        return false;
    }
    CellPos slot;
    const Health* carried = reg.valid(c->carried) ? reg.try_get<Health>(c->carried) : nullptr;
    const Entity bed = carried != nullptr && carried->dead ? kNoEntity : bedInReach(pawn, &slot);
    c->bed = bed;
    c->cell = bed != kNoEntity ? slot : cellOf(reg.get<Position>(pawn));
    c->phase = CarryPhase::Lay;
    c->left = laySteps(rules_.frontPlayer);
    if (Mover* own = reg.try_get<Mover>(pawn)) {
        own->vx = 0.0f;
        own->vy = 0.0f;
    }
    return true;
}

void PawnCarrier::drop(Entity pawn) {
    entt::registry& reg = things_.registry();
    HandCarry* c = reg.valid(pawn) ? reg.try_get<HandCarry>(pawn) : nullptr;
    if (c == nullptr) {
        return;
    }
    if (reg.valid(c->carried)) {
        reg.remove<HandCarried>(c->carried);
    }
    reg.remove<HandCarry>(pawn);
}

Entity PawnCarrier::carrying(Entity pawn) const {
    const entt::registry& reg = things_.registry();
    const HandCarry* c = reg.valid(pawn) ? reg.try_get<HandCarry>(pawn) : nullptr;
    return c != nullptr ? c->carried : kNoEntity;
}

bool PawnCarrier::busy(Entity pawn) const {
    const entt::registry& reg = things_.registry();
    const HandCarry* c = reg.valid(pawn) ? reg.try_get<HandCarry>(pawn) : nullptr;
    return c != nullptr && c->phase != CarryPhase::Carry;
}

float PawnCarrier::moveFactor(Entity pawn) const {
    const entt::registry& reg = things_.registry();
    const HandCarry* c = reg.valid(pawn) ? reg.try_get<HandCarry>(pawn) : nullptr;
    if (c == nullptr) {
        return 1.0f;
    }
    return c->phase == CarryPhase::Carry ? rules_.moveFactor : 0.0f;
}

CarryView PawnCarrier::view(Entity pawn) const {
    CarryView v;
    const entt::registry& reg = things_.registry();
    const HandCarry* c = reg.valid(pawn) ? reg.try_get<HandCarry>(pawn) : nullptr;
    if (c == nullptr) {
        return v;
    }
    v.phase = c->phase;
    v.front = rules_.frontPlayer;
    if (c->phase == CarryPhase::Carry) {
        v.share = 1.0f;
    } else {
        const int total = c->phase == CarryPhase::Lift ? liftSteps(rules_.frontPlayer) : laySteps(rules_.frontPlayer);
        v.share = std::clamp(1.0f - static_cast<float>(c->left) / static_cast<float>(total), 0.0f, 1.0f);
    }
    if (c->phase == CarryPhase::Lay) {
        v.toX = static_cast<float>(c->cell.x) + 0.5f;
        v.toY = static_cast<float>(c->cell.y) + 0.5f;
        v.toBed = c->bed != kNoEntity;
    }
    return v;
}

Entity PawnCarrier::pickable(Entity pawn) const {
    const entt::registry& reg = things_.registry();
    if (!things_.spawned(pawn) || reg.all_of<HandCarry>(pawn)) {
        return kNoEntity;
    }
    const Position& at = reg.get<Position>(pawn);
    Entity best = kNoEntity;
    float bestD = 0.0f;
    std::vector<Entity> near;
    for (const auto [other, health, pos] : reg.view<const Health, const Position>().each()) {
        if (other != pawn && (health.downed || health.dead) && !pawnCarryWreck(things_, reg, other) && pos.level == at.level &&
            pawnCarryDist(at, pos) <= rules_.reachM) {
            near.push_back(other);
        }
    }
    std::sort(near.begin(), near.end());  // id order: the same pick after a load
    for (const Entity other : near) {
        std::string why;
        if (!canCarry(pawn, other, why)) {
            continue;
        }
        // Dead enemies all over a battlefield are not offered, unless the player gave an order for one (burials.md).
        if (reg.get<Health>(other).dead && ownSide_ && !ownSide_(other) && !reg.all_of<BodyMark>(other)) {
            continue;
        }
        // Someone who can still be helped before the dead.
        const float d = pawnCarryDist(at, reg.get<Position>(other)) + (reg.get<Health>(other).dead ? 1000.0f : 0.0f);
        if (best == kNoEntity || d < bestD) {
            best = other;
            bestD = d;
        }
    }
    return best;
}

void PawnCarrier::follow(Entity pawn, const HandCarry& c) {
    entt::registry& reg = things_.registry();
    if (c.phase == CarryPhase::Lift) {
        return;  // still on the ground until it is up
    }
    const Position& at = reg.get<Position>(pawn);
    Position& there = reg.get<Position>(c.carried);
    there = at;
}

void PawnCarrier::finishLay(Entity pawn, HandCarry& c) {
    entt::registry& reg = things_.registry();
    Position& there = reg.get<Position>(c.carried);
    if (c.bed != kNoEntity && things_.spawned(c.bed) && !jobs_.bedOccupied(c.cell, c.carried)) {
        there.x = static_cast<float>(c.cell.x) + 0.5f;
        there.y = static_cast<float>(c.cell.y) + 0.5f;
        there.level = c.cell.level;
        const bool own = !ownSide_ || ownSide_(c.carried);
        if (Health* health = reg.try_get<Health>(c.carried)) {
            health->rest = jobs_.isMedicalBed(c.bed) ? RestKind::HospitalBed : RestKind::Bed;
        }
        if (!own && prisoners_ != nullptr) {
            std::string error;
            prisoners_->imprison(c.carried, c.bed, pawn, error);  // a prison bed: now the colony's prisoner
        }
    } else {
        there = reg.get<Position>(pawn);  // on the ground where the carrier stands
    }
}

void PawnCarrier::step() {
    entt::registry& reg = things_.registry();
    std::vector<Entity> carriers(reg.view<HandCarry>().begin(), reg.view<HandCarry>().end());
    std::sort(carriers.begin(), carriers.end());
    things_.dropStill(carriers);
    for (const Entity pawn : carriers) {
        HandCarry& c = reg.get<HandCarry>(pawn);
        const bool carrierOk = things_.spawned(pawn) && !health_.incapacitated(pawn) &&
                               (reg.all_of<PlayerControl>(pawn) || partyWith(reg, pawn));
        const Health* body = things_.spawned(c.carried) ? reg.try_get<Health>(c.carried) : nullptr;
        // A body that got up lets go; one that died on the back is still carried (and laid down as a corpse).
        const bool bodyOk = body != nullptr && (body->downed || body->dead);
        if (!carrierOk || !bodyOk) {
            drop(pawn);
            continue;
        }
        follow(pawn, c);
        if (c.phase == CarryPhase::Carry) {
            continue;
        }
        if (--c.left > 0) {
            continue;
        }
        if (c.phase == CarryPhase::Lift) {
            c.phase = CarryPhase::Carry;
            follow(pawn, c);
        } else {
            const Entity laid = c.carried;
            finishLay(pawn, c);
            drop(pawn);
            if (bury_ && things_.spawned(laid) && reg.get<Health>(laid).dead) {
                bury_(pawn, laid);
            }
        }
    }
}

void PawnCarrier::hash(StateHasher& h) const {
    const entt::registry& reg = things_.registry();
    std::vector<Entity> carriers(reg.view<const HandCarry>().begin(), reg.view<const HandCarry>().end());
    std::sort(carriers.begin(), carriers.end());
    for (const Entity pawn : carriers) {
        const HandCarry& c = reg.get<HandCarry>(pawn);
        h.add(static_cast<uint32_t>(entt::to_integral(pawn)));
        h.add(static_cast<uint32_t>(entt::to_integral(c.carried)));
        h.add(static_cast<int>(c.phase));
        h.add(c.left);
        h.add(static_cast<uint32_t>(entt::to_integral(c.bed)));
        h.add(c.cell.x);
        h.add(c.cell.y);
    }
}

}  // namespace colony
