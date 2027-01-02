// Shield belts, the Sim's side (docs/design/shield-belts.md, ShieldBelt.h). CombatSystem asks beltStops for every shot,
// blast and flung thing that reaches a pawn; shieldBeltStep raises the fields and charges the belts; an EMP breaks them.
#include "ColonySim/Apparel.h"
#include "ColonySim/Clock.h"
#include "ColonySim/Combat.h"
#include "ColonySim/Explosives.h"
#include "ColonySim/Fighters.h"
#include "ColonySim/Flight.h"
#include "ColonySim/Health.h"
#include "ColonySim/Martial.h"
#include "ColonySim/ShieldBelt.h"
#include "ColonySim/Sim.h"
#include "ColonySim/Snapshot.h"
#include "ColonySim/Things.h"

#include <algorithm>
#include <cmath>
#include <string>
#include <vector>

namespace colony {

BeltModel::BeltModel(const DefDatabase& defs) {
    for (const DefId id : defs.idsOfKind("Things")) {
        const Def& def = defs.get(id);
        if (!def.has("shield.energyMax")) {
            continue;
        }
        if (belts_.size() <= id.value) {
            belts_.resize(id.value + 1);
        }
        BeltStats& b = belts_[id.value];
        b.valid = true;
        b.holds = static_cast<float>(def.number("shield.energyMax", 110.0) / std::max(0.01, def.number("shield.energyPerDamage", 3.3)));
        b.rechargeSteps = std::max(1, static_cast<int>(std::lround(def.number("shield.rechargeSeconds", 300.0) * kStepsPerRealSecondAt1x)));
        b.raiseSteps = std::max(0, static_cast<int>(std::lround(def.number("shield.raiseSeconds", 1.0) * kStepsPerRealSecondAt1x)));
        b.size = static_cast<float>(def.number("shield.size", 1.0));
    }
    const Def* rules = defs.find("Rules", "QualityRules");
    for (size_t i = 0; rules != nullptr && i < rules->count("levels"); ++i) {
        quality_.push_back(static_cast<float>(rules->number(("levels." + std::to_string(i) + ".shieldEnergy").c_str(), 1.0)));
    }
}

const BeltStats& BeltModel::stats(DefId def) const { return isBelt(def) ? belts_[def.value] : none_; }

float BeltModel::holds(DefId def, int quality) const {
    const float factor = quality >= 0 && quality < static_cast<int>(quality_.size()) ? quality_[static_cast<size_t>(quality)] : 1.0f;
    return stats(def).holds * factor;
}

const BeltModel& Sim::belts() const { return combat_->apparelStats().belts(); }

Entity Sim::beltWorn(Entity pawn) const {
    const entt::registry& reg = things_->registry();
    const Gear* gear = reg.valid(pawn) ? reg.try_get<Gear>(pawn) : nullptr;
    if (gear != nullptr) {
        for (const Entity worn : gear->apparel) {
            if (belts().isBelt(reg.get<Thing>(worn).def)) {
                return worn;
            }
        }
    }
    return kNoEntity;
}

bool Sim::beltMayBeUp(Entity pawn) const {
    const entt::registry& reg = things_->registry();
    const Health* health = reg.try_get<Health>(pawn);
    if (health == nullptr || health->dead || health_->incapacitated(pawn)) {
        return false;
    }
    if (reg.all_of<HandsFree>(pawn) && !martial_->standsGuard(pawn)) {
        return false;  // casting: nothing goes out through the field
    }
    if (const Thrower* arm = reg.try_get<Thrower>(pawn); arm != nullptr && arm->phase == ThrowPhase::Winding) {
        return false;
    }
    const Gear& gear = reg.get<Gear>(pawn);
    return gear.weapon == kNoEntity || !reg.valid(gear.weapon) || !combat_->isGun(reg.get<Thing>(gear.weapon).def);
}

bool Sim::beltUp(Entity pawn) const {
    const Entity belt = beltWorn(pawn);
    if (belt == kNoEntity) {
        return false;
    }
    const entt::registry& reg = things_->registry();
    const BeltCharge* charge = reg.try_get<BeltCharge>(belt);
    return charge != nullptr && !charge->broken && charge->fill > 0.0f &&
           charge->raise >= belts().stats(reg.get<Thing>(belt).def).raiseSteps && beltMayBeUp(pawn);
}

void Sim::beltEvent(EventType type, Entity pawn, Entity belt, float x, float y, float z, float amount) {
    const entt::registry& reg = things_->registry();
    Event e;
    e.type = type;
    e.thing = pawn;
    e.target = belt;
    e.def = reg.get<Thing>(belt).def;
    if (const Position* at = reg.try_get<Position>(pawn)) {
        e.cell = cellOf(*at);
    }
    e.x = x;
    e.y = y;
    e.z = z;
    e.amount = amount;
    events_.push_back(e);
}

BeltResult Sim::beltStops(const BeltHit& hit) {
    if (hit.damage <= 0.0f || !beltUp(hit.pawn)) {
        return BeltResult::None;
    }
    entt::registry& reg = things_->registry();
    const Entity belt = beltWorn(hit.pawn);
    BeltCharge& charge = reg.get<BeltCharge>(belt);
    const float holds = std::max(0.1f, belts().holds(reg.get<Thing>(belt).def, combat_->apparelStats().qualityOf(reg, belt)));
    const float left = charge.fill * holds;
    // It is stopped on the bubble, wherever on the body it was going.
    const BeltBubble ball = beltBubble(hit.pawn);
    float at[3] = {hit.x - ball.x, hit.y - ball.y, hit.z - ball.z};
    const float away = std::sqrt(at[0] * at[0] + at[1] * at[1] + at[2] * at[2]);
    const float out = away > 1e-3f ? ball.radius / away : 0.0f;
    at[0] = ball.x + at[0] * out;
    at[1] = ball.y + at[1] * out;
    at[2] = ball.z + at[2] * out;
    if (!hit.shock && hit.damage < left) {
        charge.fill = (left - hit.damage) / holds;
        beltEvent(EventType::BeltBlocked, hit.pawn, belt, at[0], at[1], at[2], hit.damage);
        events_.back().count = static_cast<int>(std::lround(charge.fill * 100.0f));
        return BeltResult::Stopped;
    }
    beltEvent(EventType::BeltBlocked, hit.pawn, belt, at[0], at[1], at[2], left);
    breakBelt(hit.pawn, at[0], at[1], at[2]);
    return BeltResult::Broke;
}

BeltBubble Sim::beltBubble(Entity pawn) const {
    BeltBubble ball;
    const entt::registry& reg = things_->registry();
    const Entity belt = beltWorn(pawn);
    const Position* at = belt != kNoEntity ? reg.try_get<Position>(pawn) : nullptr;
    if (at == nullptr) {
        return ball;
    }
    // Head and feet with a hand's breadth to spare, more round wings.
    constexpr float kSpare = 0.18f;
    constexpr float kWings = 0.20f;
    const float tall = combat_->standsTall(pawn);
    const bool wings = flight_ != nullptr && flight_->canFly(pawn);
    ball.radius = std::max(0.75f, 0.5f * tall + kSpare + (wings ? kWings : 0.0f)) * belts().stats(reg.get<Thing>(belt).def).size;
    ball.x = at->x;
    ball.y = at->y;
    ball.z = map_.heightAt(at->x, at->y, Map::footLevel(at->level)) + combat_->carriedHigh(pawn) + 0.5f * tall + 0.02f;
    return ball;
}

Entity Sim::beltAcross(float x0, float y0, float z0, float x1, float y1, float z1, Entity by, float maxT, float& t) const {
    const entt::registry& reg = things_->registry();
    const float dx = x1 - x0, dy = y1 - y0, dz = z1 - z0;
    const float a = dx * dx + dy * dy + dz * dz;
    Entity best = kNoEntity;
    if (a <= 1e-8f) {
        return best;
    }
    const bool sided = by != kNoEntity && reg.valid(by);
    const FactionId side = sided ? fighters_->factionOf(by) : kPlayerFaction;
    float bestT = maxT;
    for (const Entity pawn : beltWearers_) {
        const Position* at = reg.valid(pawn) ? reg.try_get<Position>(pawn) : nullptr;
        if (at == nullptr || pawn == by) {
            continue;
        }
        // Far from the line: nothing more to work out (no bubble is wider than 2.5 m).
        const float along = std::clamp(((at->x - x0) * dx + (at->y - y0) * dy) / std::max(1e-8f, dx * dx + dy * dy), 0.0f, 1.0f);
        const float sx = x0 + dx * along - at->x, sy = y0 + dy * along - at->y;
        if (sx * sx + sy * sy > 6.25f || !beltUp(pawn)) {
            continue;
        }
        if (sided && fighters_->factionOf(pawn) == side) {
            continue;
        }
        const BeltBubble ball = beltBubble(pawn);
        const float ox = x0 - ball.x, oy = y0 - ball.y, oz = z0 - ball.z;
        const float c = ox * ox + oy * oy + oz * oz - ball.radius * ball.radius;
        const float b = 2.0f * (ox * dx + oy * dy + oz * dz);
        const float disc = b * b - 4.0f * a * c;
        if (c <= 0.0f || disc < 0.0f) {
            continue;  // from inside, or past it
        }
        const float enter = (-b - std::sqrt(disc)) / (2.0f * a);
        if (enter >= 0.0f && enter < bestT) {
            best = pawn;
            bestT = enter;
        }
    }
    t = bestT;
    return best;
}

bool Sim::breakBelt(Entity pawn, float x, float y, float z) {
    entt::registry& reg = things_->registry();
    const Entity belt = beltWorn(pawn);
    if (belt == kNoEntity) {
        return false;
    }
    const bool up = beltUp(pawn);
    BeltCharge& charge = reg.get_or_emplace<BeltCharge>(belt);
    if (charge.broken) {
        return false;
    }
    charge.fill = 0.0f;
    charge.broken = true;
    if (up) {
        beltEvent(EventType::BeltBroken, pawn, belt, x, y, z, 0.0f);
    }
    return true;
}

void Sim::gatherBelts() {
    beltWearers_.clear();
    for (const auto [pawn, gear] : things_->registry().view<const Gear>().each()) {
        if (!gear.apparel.empty() && beltWorn(pawn) != kNoEntity) {
            beltWearers_.push_back(pawn);
        }
    }
    std::sort(beltWearers_.begin(), beltWearers_.end());
}

void Sim::shieldBeltStep() {
    entt::registry& reg = things_->registry();
    gatherBelts();
    for (const Entity pawn : beltWearers_) {
        const Entity belt = beltWorn(pawn);
        const BeltStats& stats = belts().stats(reg.get<Thing>(belt).def);
        BeltCharge& charge = reg.get_or_emplace<BeltCharge>(belt);
        const bool alive = reg.all_of<Health>(pawn) && !reg.get<Health>(pawn).dead;
        if (alive && charge.fill < 1.0f) {
            charge.fill = std::min(1.0f, charge.fill + 1.0f / static_cast<float>(stats.rechargeSteps));
        }
        const bool wasUp = beltUp(pawn);
        if (charge.broken && charge.fill >= 1.0f) {
            charge.broken = false;
        }
        charge.raise = beltMayBeUp(pawn) ? std::min(charge.raise + 1, stats.raiseSteps) : 0;
        if (!wasUp && beltUp(pawn)) {
            if (const Position* at = reg.try_get<Position>(pawn)) {
                beltEvent(EventType::BeltRaised, pawn, belt, at->x, at->y, map_.heightAt(at->x, at->y, at->level), charge.fill);
            }
        }
    }
}

void Sim::shieldBeltView(Entity pawn, ThingView& view) const {
    const Entity belt = beltWorn(pawn);
    if (belt == kNoEntity) {
        return;
    }
    const entt::registry& reg = things_->registry();
    const DefId def = reg.get<Thing>(belt).def;
    const BeltStats& stats = belts().stats(def);
    const BeltCharge* charge = reg.try_get<BeltCharge>(belt);
    view.belt = def;
    const BeltBubble ball = beltBubble(pawn);
    const Position& at = reg.get<Position>(pawn);
    view.beltRadius = ball.radius;
    view.beltMiddle = ball.z - map_.heightAt(at.x, at.y, Map::footLevel(at.level)) - combat_->carriedHigh(pawn);
    view.beltSize = stats.size;
    view.beltFill = charge != nullptr ? charge->fill : 1.0f;
    view.beltHolds = belts().holds(def, combat_->apparelStats().qualityOf(reg, belt));
    view.beltBroken = charge != nullptr && charge->broken;
    view.beltUp = beltUp(pawn);
    view.beltSeconds = (1.0f - view.beltFill) * static_cast<float>(stats.rechargeSteps) / static_cast<float>(kStepsPerRealSecondAt1x);
}

}  // namespace colony
