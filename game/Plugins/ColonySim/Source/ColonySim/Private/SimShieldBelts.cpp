// Shield belts, the Sim's side (docs/design/shield-belts.md, ShieldBelt.h). CombatSystem asks beltStops for every shot,
// blast and flung thing that reaches a pawn; shieldBeltStep raises the fields and charges the belts; an EMP breaks them.
#include "ColonySim/Apparel.h"
#include "ColonySim/Clock.h"
#include "ColonySim/Combat.h"
#include "ColonySim/Explosives.h"
#include "ColonySim/Health.h"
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
    if (reg.all_of<HandsFree>(pawn)) {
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
    if (!hit.shock && hit.damage < left) {
        charge.fill = (left - hit.damage) / holds;
        beltEvent(EventType::BeltBlocked, hit.pawn, belt, hit.x, hit.y, hit.z, hit.damage);
        events_.back().count = static_cast<int>(std::lround(charge.fill * 100.0f));
        return BeltResult::Stopped;
    }
    beltEvent(EventType::BeltBlocked, hit.pawn, belt, hit.x, hit.y, hit.z, left);
    breakBelt(hit.pawn, hit.x, hit.y, hit.z);
    return BeltResult::Broke;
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

void Sim::shieldBeltStep() {
    entt::registry& reg = things_->registry();
    beltScratch_.clear();
    for (const auto [pawn, gear] : reg.view<const Gear>().each()) {
        if (!gear.apparel.empty() && beltWorn(pawn) != kNoEntity) {
            beltScratch_.push_back(pawn);
        }
    }
    std::sort(beltScratch_.begin(), beltScratch_.end());
    for (const Entity pawn : beltScratch_) {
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
    view.beltSize = stats.size;
    view.beltFill = charge != nullptr ? charge->fill : 1.0f;
    view.beltHolds = belts().holds(def, combat_->apparelStats().qualityOf(reg, belt));
    view.beltBroken = charge != nullptr && charge->broken;
    view.beltUp = beltUp(pawn);
    view.beltSeconds = (1.0f - view.beltFill) * static_cast<float>(stats.rechargeSteps) / static_cast<float>(kStepsPerRealSecondAt1x);
}

}  // namespace colony
