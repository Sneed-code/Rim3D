// Jump packs and flying machines, the Sim's side (docs/design/aircraft.md): the commands, refuelling packs from carried
// chemfuel, and setting a rider down.
#include "ColonySim/Aircraft.h"
#include "ColonySim/Combat.h"
#include "ColonySim/Commands.h"
#include "ColonySim/Fighters.h"
#include "ColonySim/Health.h"
#include "ColonySim/Map.h"
#include "ColonySim/Parkour.h"
#include "ColonySim/PawnCarry.h"
#include "ColonySim/Sim.h"
#include "ColonySim/SkyRocks.h"
#include "ColonySim/TakeCover.h"
#include "ColonySim/Riding.h"
#include "ColonySim/Things.h"
#include "ColonySim/Thrown.h"

#include <algorithm>
#include <cmath>
#include <string>
#include <vector>

namespace colony {

namespace {

constexpr int kFlightRefuelEvery = 30;  // steps between refuels from carried chemfuel

JetJumpSpec flightJetSpec(const Def& pack) {
    JetJumpSpec spec;
    spec.range = static_cast<float>(pack.number("jumpPack.range", spec.range));
    spec.warmupSeconds = static_cast<float>(pack.number("jumpPack.warmupSeconds", spec.warmupSeconds));
    spec.speed = static_cast<float>(pack.number("jumpPack.speed", spec.speed));
    spec.maxRise = static_cast<float>(pack.number("jumpPack.maxRise", spec.maxRise));
    spec.minArc = static_cast<float>(pack.number("jumpPack.minArc", spec.minArc));
    spec.clearance = static_cast<float>(pack.number("jumpPack.clearance", spec.clearance));
    spec.arcPerMetre = static_cast<float>(pack.number("jumpPack.arcPerMetre", spec.arcPerMetre));
    return spec;
}

}  // namespace

Entity Sim::wornJumpPack(Entity pawn) const {
    const entt::registry& reg = things_->registry();
    const Gear* gear = reg.valid(pawn) ? reg.try_get<Gear>(pawn) : nullptr;
    if (gear == nullptr) {
        return kNoEntity;
    }
    for (const Entity worn : gear->apparel) {
        if (reg.valid(worn) && reg.all_of<Thing>(worn) && defs_->get(reg.get<Thing>(worn).def).has("jumpPack")) {
            return worn;
        }
    }
    return kNoEntity;
}

void Sim::putRiderDown(Entity pawn, float x, float y, float fromZ) {
    entt::registry& reg = things_->registry();
    if (!reg.valid(pawn) || !reg.all_of<Position>(pawn)) {
        return;
    }
    Position& pos = reg.get<Position>(pawn);
    pos.x = x;
    pos.y = y;
    int level = 0;
    float z = 0.0f;
    bool floor = true;
    const float rock = map_.hasSkyLevel() ? map_.skyRocks().topAt(x, y, fromZ + 1.0f) : std::nanf("");
    const float over = map_.hasSkyLevel() ? map_.heightAt(x, y) + 30.0f : 1.0e6f;  // every storey, under the floating rocks
    if (rock == rock && fromZ - rock < 5.0f) {
        pos.level = Map::kSkyLevel;
    } else if (parkour_->surfaceBelow(x, y, over, level, z, floor) && floor) {
        pos.level = level;
    } else {
        pos.level = 0;
    }
    reg.remove<Perch>(pawn);
    // Off a boat: onto the bank or the jetty beside it, or over the side into the water.
    for (const Aircraft& a : aircraft_->all()) {
        const AircraftSpec* hull = aircraft_->spec(a.def);
        if (hull == nullptr || !hull->boat || a.phase == AircraftPhase::Wreck || aircraft_->hullGap(a, x, y) > 2.0f) {
            continue;
        }
        CellPos land;
        if (aircraft_->boatLanding(a, x, y, land)) {
            pos.x = static_cast<float>(land.x) + 0.5f;
            pos.y = static_cast<float>(land.y) + 0.5f;
        }
        pos.level = 0;
        return;
    }
    std::string why;
    unstuckPawn(pawn, why);  // onto the nearest clear spot (the cell itself if it is clear)
}

bool Sim::magFieldUp(Entity pawn) const {
    const entt::registry& reg = things_->registry();
    if (!reg.valid(pawn) || !reg.all_of<Thing, Health>(pawn) || reg.get<Health>(pawn).dead) {
        return false;
    }
    const Def& def = defs_->get(reg.get<Thing>(pawn).def);
    if (!def.has("magField")) {
        return false;
    }
    const int64_t on = std::max<int64_t>(1, static_cast<int64_t>(def.number("magField.onSeconds", 8.0) * kStepsPerRealSecondAt1x));
    const int64_t off = std::max<int64_t>(0, static_cast<int64_t>(def.number("magField.offSeconds", 12.0) * kStepsPerRealSecondAt1x));
    const int64_t offset = static_cast<int64_t>(splitMix64(static_cast<uint64_t>(entt::to_integral(pawn))) % static_cast<uint64_t>(on + off));
    return (time_.steps + offset) % (on + off) < on;
}

void Sim::throwRiderDown(Entity pawn, float x, float y, float fromX, float fromY, float vx, float vy) {
    putRiderDown(pawn, x, y);
    entt::registry& reg = things_->registry();
    if (!reg.valid(pawn) || !reg.all_of<Position>(pawn)) {
        return;
    }
    const Rider* riding = reg.try_get<Rider>(pawn);
    const uint32_t craft = riding != nullptr ? riding->craft : 0;
    reg.remove<Rider>(pawn);  // off the wheel already: RidingSystem would only notice next step
    // Whoever sat behind goes too, off the other side.
    if (craft != 0) {
        std::vector<Entity> behind;
        for (const auto [other, seat] : reg.view<const Rider>().each()) {
            if (seat.craft == craft) {
                behind.push_back(other);
            }
        }
        std::sort(behind.begin(), behind.end());
        for (const Entity other : behind) {
            if (reg.all_of<Rider>(other)) {
                throwRiderDown(other, 2.0f * fromX - x, 2.0f * fromY - y, fromX, fromY, vx, vy);
            }
        }
    }
    // Over the bars or out of the saddle at the speed it had, and a little to the side it came off (thrown-bodies.md).
    const ThrowRules& rules = thrown_->rules();
    const float sx = x - fromX;
    const float sy = y - fromY;
    const float d = std::max(0.01f, std::sqrt(sx * sx + sy * sy));
    if (thrown_->fling(pawn, vx * rules.riderKeep + sx / d * rules.riderSide, vy * rules.riderKeep + sy / d * rules.riderSide, rules.riderUp, 1.0f,
                       ThrowCause::Rider, kNoEntity)) {
        return;
    }
    HitFrom from;
    from.known = true;
    from.x = fromX;
    from.y = fromY;
    from.blow = true;
    combat_->knockDown(pawn, from, 4.0f);
}

void Sim::applyFlightCommand(const Command& command, uint64_t id) {
    std::string error;
    entt::registry& reg = things_->registry();
    if (const auto* glider = std::get_if<GliderCommand>(&command)) {
        applyGliderCommand(*glider, id);
        return;
    }
    if (const auto* jet = std::get_if<JetJumpCommand>(&command)) {
        if (!things_->exists(jet->pawn) || !reg.all_of<PlayerControl>(jet->pawn)) {
            commandFailed(id, "that pawn isn't under direct control");
            return;
        }
        if (aircraft_->ridden(jet->pawn) != nullptr) {
            commandFailed(id, "that pawn is riding");
            return;
        }
        const Entity pack = wornJumpPack(jet->pawn);
        if (pack == kNoEntity) {
            commandFailed(id, "no jump pack on");
            return;
        }
        const Def& packDef = defs_->get(reg.get<Thing>(pack).def);
        const float cap = static_cast<float>(packDef.number("jumpPack.fuel", 100.0));
        // Fuel is air time (sneed 2026-12-07: "200 sec of fuel, air time = fuel use"); a pack with fuelPerJump keeps the
        // old per-burst cost.
        const float perSecond = static_cast<float>(packDef.number("jumpPack.fuelPerSecond", 0.0));
        const float cost = static_cast<float>(packDef.number("jumpPack.fuelPerJump", perSecond > 0.0f ? 0.0 : 20.0));
        JumpPackFuel& fuel = reg.get_or_emplace<JumpPackFuel>(pack, JumpPackFuel{cap});
        if (fuel.fuel + 1.0e-3f < std::max(cost, perSecond * 0.6f)) {
            commandFailed(id, "the jump pack is out of fuel");
            return;
        }
        JetJumpSpec spec = flightJetSpec(packDef);
        if (perSecond > 0.0f) {
            spec.maxSeconds = (fuel.fuel - cost) / perSecond;
        }
        if (!parkour_->jetJump(jet->pawn, jet->x, jet->y, spec, time_.steps, error)) {
            commandFailed(id, error);
            return;
        }
        float used = cost;
        if (const Traverse* flight = reg.try_get<Traverse>(jet->pawn); flight != nullptr && perSecond > 0.0f) {
            used += perSecond * static_cast<float>(flight->steps - flight->catchSteps) / static_cast<float>(kStepsPerRealSecondAt1x);
        }
        fuel.fuel = std::max(0.0f, fuel.fuel - used);
        coverTaker_->leave(jet->pawn);
        return;
    }
    if (const auto* air = std::get_if<AircraftCommand>(&command)) {
        bool ok = true;
        const Aircraft* flown = aircraft_->find(air->id);
        if (flown != nullptr && flown->order == AircraftOrder::Ferry && air->action != AircraftAction::Spawn && air->action != AircraftAction::Remove &&
            air->action != AircraftAction::Dismount && air->action != AircraftAction::WorkUse) {
            commandFailed(id, "it is taking people to work");  // there are people in it (WorkFlights.h)
            return;
        }
        switch (air->action) {
            case AircraftAction::Spawn: {
                uint32_t made = 0;
                ok = aircraft_->spawn(defs_->idOf("Things", air->def), air->x, air->y, air->yaw, air->faction, made, error);
                break;
            }
            case AircraftAction::Patrol:
                ok = aircraft_->order(air->id, AircraftOrder::Patrol, air->x, air->y, error);
                break;
            case AircraftAction::Return:
                ok = aircraft_->order(air->id, AircraftOrder::Return, air->x, air->y, error);
                break;
            case AircraftAction::Hold:
                ok = aircraft_->order(air->id, AircraftOrder::Hold, air->x, air->y, error);
                break;
            case AircraftAction::Mount:
                if (parkour_->busy(air->pawn) || pawnCarrier_->carrying(air->pawn) != kNoEntity) {
                    error = "that pawn is busy";
                    ok = false;
                } else {
                    ok = aircraft_->mount(air->id, air->pawn, error);
                    if (ok) {
                        coverTaker_->leave(air->pawn);
                        reg.remove<Perch>(air->pawn);
                    }
                }
                break;
            case AircraftAction::Dismount:
                ok = aircraft_->dismount(air->pawn, error);
                break;
            case AircraftAction::Remove:
                ok = aircraft_->remove(air->id);
                if (!ok) {
                    error = "no such aircraft";
                }
                break;
            case AircraftAction::Guard:  // a robot's post, facing `yaw` (robots.md)
                ok = aircraft_->guard(air->id, air->x, air->y, air->yaw, error);
                break;
            case AircraftAction::WorkUse:  // colonists may take it to get to work: `yaw` 1 yes, 0 no
                ok = aircraft_->setWorkUse(air->id, air->yaw != 0.0f);
                if (!ok) {
                    error = "no such aircraft";
                }
                break;
            case AircraftAction::Travel:
                ok = startShuttleTrip(air->id, air->map, air->tile, error);
                break;
        }
        if (!ok) {
            commandFailed(id, error);
        }
        return;
    }
    if (const auto* pilot = std::get_if<PilotCommand>(&command)) {
        AircraftInput in;
        in.fx = pilot->fx;
        in.fy = pilot->fy;
        in.up = pilot->up;
        in.aimX = pilot->aimX;
        in.aimY = pilot->aimY;
        in.aimZ = pilot->aimZ;
        in.hasAim = pilot->hasAim;
        in.fire = pilot->fire;
        in.boost = pilot->boost;
        in.steer = pilot->steer;
        in.steerYaw = pilot->steerYaw;
        in.steerPitch = pilot->steerPitch;
        if (!aircraft_->pilot(pilot->pawn, in, error)) {
            commandFailed(id, error);
        }
        return;
    }
}

// Jump packs fill up from chemfuel their wearer carries, one unit a unit (RimWorld: 100 chemfuel fills the tank), while
// it stands on the ground.
void Sim::jumpPackStep() {
    if (time_.steps % kFlightRefuelEvery != 0) {
        return;
    }
    entt::registry& reg = things_->registry();
    const DefId chemfuel = defs_->idOf("Things", "Chemfuel");
    if (!chemfuel.valid()) {
        return;
    }
    std::vector<Entity> pawns;
    for (const Entity pawn : reg.view<Gear, Position>()) {
        pawns.push_back(pawn);
    }
    std::sort(pawns.begin(), pawns.end());
    for (const Entity pawn : pawns) {
        if (reg.any_of<Traverse>(pawn)) {
            continue;
        }
        const Entity pack = wornJumpPack(pawn);
        if (pack == kNoEntity) {
            continue;
        }
        const Def& packDef = defs_->get(reg.get<Thing>(pack).def);
        const float cap = static_cast<float>(packDef.number("jumpPack.fuel", 100.0));
        JumpPackFuel* fuel = reg.try_get<JumpPackFuel>(pack);
        if (fuel == nullptr || fuel->fuel >= cap - 0.5f) {
            continue;
        }
        Gear& gear = reg.get<Gear>(pawn);
        for (size_t i = 0; i < gear.inventory.size() && fuel->fuel < cap - 0.5f;) {
            const Entity item = gear.inventory[i];
            if (!reg.valid(item) || !reg.all_of<Thing>(item) || reg.get<Thing>(item).def != chemfuel) {
                ++i;
                continue;
            }
            StackCount* stack = reg.try_get<StackCount>(item);
            const int have = stack != nullptr ? stack->count : 1;
            const int want = static_cast<int>(std::ceil(cap - fuel->fuel));
            const int take = std::min(have, want);
            fuel->fuel = std::min(cap, fuel->fuel + static_cast<float>(take));
            if (take >= have) {
                gear.inventory.erase(gear.inventory.begin() + static_cast<std::ptrdiff_t>(i));
                things_->destroy(item);
            } else {
                stack->count -= take;
                ++i;
            }
        }
    }
}

}  // namespace colony
