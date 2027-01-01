// Riding, the Sim's side (docs/design/riding.md): the command, the mounts a raid brings, and riders in the snapshot.
#include "ColonySim/Aircraft.h"
#include "ColonySim/Animals.h"
#include "ColonySim/BodyMass.h"
#include "ColonySim/Combat.h"
#include "ColonySim/Commands.h"
#include "ColonySim/Defense.h"
#include "ColonySim/Defs.h"
#include "ColonySim/Fighters.h"
#include "ColonySim/Flight.h"
#include "ColonySim/Health.h"
#include "ColonySim/Map.h"
#include "ColonySim/MountCalls.h"
#include "ColonySim/Movement.h"
#include "ColonySim/Parkour.h"
#include "ColonySim/PawnCarry.h"
#include "ColonySim/Raids.h"
#include "ColonySim/Random.h"
#include "ColonySim/Regions.h"
#include "ColonySim/Riding.h"
#include "ColonySim/Sim.h"
#include "ColonySim/Snapshot.h"
#include "ColonySim/Solids.h"
#include "ColonySim/TakeCover.h"
#include "ColonySim/Things.h"
#include "ColonySim/Trains.h"
#include "ColonySim/Thrown.h"
#include "ColonySim/Topple.h"
#include "ColonySim/Trade.h"
#include "ColonySim/Water.h"
#include "ColonySim/Weather.h"

#include "MovementSystem.h"

#include <algorithm>
#include <cmath>
#include <string>
#include <utility>
#include <vector>

namespace colony {

void Sim::setUpRiding() {
    riding_ = std::make_unique<RidingSystem>(*things_, map_, *combat_, *health_, *fighters_, *animals_, *aircraft_, *defs_, time_);
    mountCalls_ = std::make_unique<MountCallSystem>(*things_, map_, *health_, *animals_, *aircraft_, *riding_, *defs_, time_);
    if (settings_.world.joined) {
        riding_->setOutside([this](float x, float y, float radius) {
            return outerLand_ != nullptr && swimmerFitsAt(map_, x, y, radius, 0) && !map_.solids().hits(x, y, radius, 0);
        });
    }
    riding_->setDefense(defense_.get());
    // Everyone flung through the air (docs/design/thrown-bodies.md).
    thrown_ = std::make_unique<ThrowSystem>(*things_, map_, *combat_, *health_, *aircraft_, *fighters_, *defs_, time_);
    thrown_->setEventLog(&events_);
    thrown_->setFalls(falls_.get());
    thrown_->setSettle([this](Entity body, float z) { parkour_->settleOnTop(body, z); });
    parkour_->setTumble([this](Entity pawn, float vx, float vy) {
        // Head over heels, clear of the edge it went over.
        return thrown_->fling(pawn, std::fabs(vx) + std::fabs(vy) > 0.1f ? vx : 1.0f, vy, 0.5f, 0.6f, ThrowCause::Flight, kNoEntity);
    });
    thrown_->setBump([this](Entity body, Entity building, float dx, float dy, float speed) {
        const Thing* thing = things_->registry().try_get<Thing>(body);
        if (thing != nullptr && things_->exists(building) && speed >= static_cast<float>(topple_->numbers().minBumpSpeed)) {
            topple_->bump(building, dx, dy, bodyMassKg(defs_->get(thing->def)), speed, time_.steps);
        }
    });
    animals_->setThrown(thrown_.get());
    fighters_->setThrown(thrown_.get());
    raids_->setThrown(thrown_.get());
    thrown_->setKeeper([this](Entity beast, Entity prey) { return raids_->takeAboard(beast, prey); },
                       [this](Entity prey) {
                           if (things_->registry().valid(prey)) {
                               things_->registry().remove<Kidnapped>(prey);
                           }
                       });
    setUpAbilities();
    setUpSpells();
    setUpTimeStop();
    setUpFlight();
    riding_->setPutDown([this](Entity pawn, float x, float y) { putRiderDown(pawn, x, y); });
    riding_->setThrow([this](Entity pawn, float x, float y, float fromX, float fromY, float vx, float vy) {
        throwRiderDown(pawn, x, y, fromX, fromY, vx, vy);
    });
    riding_->setBusy([this](Entity pawn) { return parkour_->busy(pawn) || pawnCarrier_->carrying(pawn) != kNoEntity; });
    riding_->setGround([this](CellPos cell) { return weather_->moveFactorAt(cell); });
    // The movement system already slows everyone for hills; a rider gathers speed at its mount's rate, a step at a time.
    movement_->setRiding([this](Entity pawn) { return riding_->movePace(pawn); },
                         riding_->rules().brake * 1.6f / static_cast<float>(kStepsPerRealSecondAt1x * kStepsPerRealSecondAt1x));
    riding_->setCalls(mountCalls_.get());
    fighters_->setRiding(riding_.get());
    trade_->setRides([this](const std::vector<Entity>& people, const std::string& faction) { giveRides(people, faction); });
    raids_->setMounts([this](const std::vector<Entity>& raiders, const std::string& faction, float points, uint32_t squad) {
        mountRaiders(raiders, faction, points, squad);
    });
    raids_->setLeaves([this](Entity pawn) {
        riding_->leaveWith(pawn);
        trade_->forget(pawn);  // no visit names it any more, or a game saved right now couldn't be loaded
    });
}

void Sim::applyRideCommand(const RideCommand& command, uint64_t id) {
    std::string error;
    bool ok = true;
    const Rider* const seated = riding_->of(command.pawn);
    if (command.action != RideAction::AutoTrips && (rideOnTrain(command.craft) || (seated != nullptr && rideOnTrain(seated->craft)))) {
        ok = command.action == RideAction::Mount ? boardTrain(command.pawn, command.craft, error) : leaveTrain(command.pawn, error);
        if (!ok) {
            commandFailed(id, "train: " + error);
        }
        return;
    }
    switch (command.action) {
        case RideAction::Mount:
            (void)storySeat(command.pawn, error);  // the prisoner first, then the wheel
            ok = riding_->orderMount(command.pawn, command.mount, command.craft, command.seat, error);
            if (ok && riding_->of(command.pawn) != nullptr) {
                coverTaker_->leave(command.pawn);
            }
            break;
        case RideAction::Dismount:
            ok = riding_->dismount(command.pawn, error);
            break;
        case RideAction::AutoTrips:
            riding_->setTrips(command.on);
            break;
    }
    if (!ok) {
        commandFailed(id, "riding: " + error);
    }
}

// Some raids come partly on horseback, and big ones on wheels, as the faction's `raidMounts` says. Picked by a hash of the
// game's seed and the squad, so the raid itself is made just as it was without them. The horses stay wild: one whose rider
// falls is there to be tamed.
void Sim::mountRaiders(const std::vector<Entity>& raiders, const std::string& faction, float points, uint32_t squad) {
    const Def* def = defs_->find("Factions", faction);
    if (def == nullptr || !def->has("raidMounts") || points < static_cast<float>(def->number("raidMounts.minPoints", 0.0))) {
        return;
    }
    uint64_t roll = splitMix64(settings_.seed ^ 0x726964657273ULL ^ (uint64_t{squad} << 32));
    const auto unit = [&roll] {
        roll = splitMix64(roll);
        return static_cast<float>(roll >> 40) / static_cast<float>(1ULL << 24);
    };
    if (unit() >= static_cast<float>(def->number("raidMounts.chance", 1.0))) {
        giveRides(raiders, faction);  // no riders among them, but the whole band may have ridden here
        return;
    }
    entt::registry& reg = things_->registry();
    std::string ignored;
    size_t next = 0;
    // The machines first, each with a crew.
    const size_t machines = def->count("raidMounts.vehicles");
    const float vehiclePoints = static_cast<float>(def->number("raidMounts.vehicleMinPoints", 1.0e9));
    if (machines > 0 && points >= vehiclePoints) {
        const int wanted = 1 + static_cast<int>((points - vehiclePoints) / std::max(1.0f, static_cast<float>(def->number("raidMounts.vehiclePointsEach", 1000.0))));
        for (int i = 0; i < std::min(wanted, 12) && next < raiders.size() / 2; ++i) {
            const std::string name = def->textAt("raidMounts.vehicles", static_cast<size_t>(unit() * static_cast<float>(machines)) % machines);
            const DefId craft = defs_->idOf("Things", name);
            const AircraftSpec* spec = craft.valid() ? aircraft_->spec(craft) : nullptr;
            if (spec == nullptr || !spec->ground) {
                continue;
            }
            // A spot by the raiders with room for it.
            const Position at = reg.get<Position>(raiders[next]);
            CellPos spot;
            const bool found = roomForMachine(cellOf(at), spot);
            uint32_t made = 0;
            const float midX = static_cast<float>(map_.width()) * 0.5f;
            const float midY = static_cast<float>(map_.height()) * 0.5f;
            const float x = static_cast<float>(spot.x) + 0.5f;
            const float y = static_cast<float>(spot.y) + 0.5f;
            if (!found || !aircraft_->spawn(craft, x, y, std::atan2(midY - y, midX - x), static_cast<uint32_t>(fighters_->factionOf(raiders[next])), made, ignored)) {
                break;
            }
            const size_t seats = 1 + spec->seats.size() / 3;
            for (size_t s = 0; s < seats && next < raiders.size(); ++s, ++next) {
                if (riding_->mountCraft(raiders[next], made, static_cast<uint8_t>(s), false, ignored)) {
                    reg.get<Rider>(raiders[next]).stay = true;  // the machine is their weapon
                }
            }
        }
    }
    const size_t kinds = def->count("raidMounts.animals");
    const float share = static_cast<float>(def->number("raidMounts.share", 0.0));
    if (kinds == 0) {
        return;
    }
    // A mounted attack stays in the saddle; the others rode here and fight on foot.
    const bool attack = unit() < static_cast<float>(def->number("raidMounts.attack", riding_->rules().mountedAttack));
    for (; next < raiders.size(); ++next) {
        if (unit() >= share) {
            continue;
        }
        const DefId animal = defs_->idOf("Things", def->textAt("raidMounts.animals", static_cast<size_t>(unit() * static_cast<float>(kinds)) % kinds));
        if (!animal.valid() || riding_->spec(animal) == nullptr) {
            continue;
        }
        const Entity horse = things_->spawn(animal, cellOf(reg.get<Position>(raiders[next])));
        if (horse == kNoEntity) {
            continue;
        }
        if (!riding_->mount(raiders[next], horse, false, ignored, true)) {
            things_->destroy(horse);
        } else if (attack) {
            reg.get<Rider>(raiders[next]).stay = true;
        } else {
            reg.emplace_or_replace<OwnRide>(raiders[next], OwnRide{horse, 0});
        }
    }
}

// The nearest open ground to `home` with room for a machine, clear of the others standing there.
bool Sim::roomForMachine(CellPos home, CellPos& spot) {
    for (int r = 0; r <= 14; ++r) {
        for (int dy = -r; dy <= r; ++dy) {
            for (int dx = -r; dx <= r; ++dx) {
                if (std::max(std::abs(dx), std::abs(dy)) != r) {
                    continue;
                }
                const CellPos c{home.x + dx, home.y + dy, 0};
                bool room = true;
                for (int oy = -2; oy <= 2 && room; ++oy) {
                    for (int ox = -2; ox <= 2 && room; ++ox) {
                        const CellPos n{c.x + ox, c.y + oy, 0};
                        room = riding_->openCell(n) && map_.obstacleDm(n) == 0;
                    }
                }
                for (const Aircraft& other : aircraft_->all()) {
                    const float ax = other.x - static_cast<float>(c.x);
                    const float ay = other.y - static_cast<float>(c.y);
                    room = room && ax * ax + ay * ay > 20.0f;
                }
                if (room && map_.regions().canReach(c, home)) {
                    spot = c;
                    return true;
                }
            }
        }
    }
    return false;
}

// People who come a long way come on something when their folk have it: horses, or motorcycles from Industrial times on. The whole
// party or nobody, so that they stay together; they get off when they are there or have to fight, and leave on it. Picked by a hash,
// so the visit itself is made just as it was without.
void Sim::giveRides(const std::vector<Entity>& people, const std::string& faction) {
    const RidingRules& rules = riding_->rules();
    const Def* def = defs_->find("Factions", faction);
    if (def == nullptr || people.empty() || people.size() > static_cast<size_t>(std::max(0, rules.travelMost)) ||
        std::min(map_.width(), map_.height()) < rules.travelMapMin) {
        return;
    }
    entt::registry& reg = things_->registry();
    for (const Entity e : people) {
        const Visitor* const guest = reg.try_get<Visitor>(e);
        if (!reg.all_of<Fighter, Mover>(e) || reg.all_of<Animal>(e) || (flight_ && flight_->canFly(e)) ||
            (guest != nullptr && guest->role == VisitorRole::Slave)) {
            return;  // those with wings fly, and nobody gives a slave a horse
        }
    }
    uint64_t roll = splitMix64(settings_.seed ^ 0x74726176656cULL ^ (static_cast<uint64_t>(entt::to_integral(people.front())) << 24) ^
                               static_cast<uint64_t>(time_.steps));
    const auto unit = [&roll] {
        roll = splitMix64(roll);
        return static_cast<float>(roll >> 40) / static_cast<float>(1ULL << 24);
    };
    if (unit() >= rules.travelChance) {
        return;
    }
    const std::string tech = def->text("techLevel");
    const bool machines = tech != "Animal" && tech != "Neolithic" && tech != "Medieval";
    const DefId wheels = machines && unit() < rules.travelWheels ? defs_->idOf("Things", "Vehicle_Motorcycle") : DefId{};
    const DefId horse = defs_->idOf("Things", "Horse");
    const float midX = static_cast<float>(map_.width()) * 0.5f;
    const float midY = static_cast<float>(map_.height()) * 0.5f;
    std::string ignored;
    for (const Entity e : people) {
        const Position at = reg.get<Position>(e);
        CellPos spot;
        uint32_t made = 0;
        if (wheels.valid() && roomForMachine(cellOf(at), spot)) {
            const float x = static_cast<float>(spot.x) + 0.5f;
            const float y = static_cast<float>(spot.y) + 0.5f;
            if (aircraft_->spawn(wheels, x, y, std::atan2(midY - y, midX - x), static_cast<uint32_t>(fighters_->factionOf(e)), made, ignored)) {
                if (riding_->mountCraft(e, made, 0, false, ignored)) {
                    reg.emplace_or_replace<OwnRide>(e, OwnRide{kNoEntity, made});
                    continue;
                }
                aircraft_->takeAway(made);
            }
        }
        if (!horse.valid() || riding_->spec(horse) == nullptr) {
            continue;
        }
        const Entity beast = things_->spawn(horse, cellOf(at));
        if (beast == kNoEntity) {
            continue;
        }
        if (riding_->mount(e, beast, false, ignored, true)) {
            reg.emplace_or_replace<OwnRide>(e, OwnRide{beast, 0});
        } else {
            things_->destroy(beast);
        }
    }
}

void Sim::writeRiders(Snapshot& out) const {
    const entt::registry& reg = things_->registry();
    const auto viewOf = [&out](Entity e) -> ThingView* {
        const auto it = std::lower_bound(out.things.begin(), out.things.end(), e, [](const ThingView& tv, Entity value) { return tv.id < value; });
        return it != out.things.end() && it->id == e ? &*it : nullptr;
    };
    for (const auto [e, off] : reg.view<const GotOff>().each()) {
        if (ThingView* view = viewOf(e)) {
            view->climbing = -1;
            view->climbSide = off.side;
            view->climbShare = 1.0f - static_cast<float>(off.left) / static_cast<float>(std::max(1, off.steps));
            view->climbMount = off.mount;
            view->climbCraft = off.craft;
            view->rideSeat = off.seat;
        }
    }
    for (const Entity e : reg.view<const Saddled>()) {
        if (ThingView* view = viewOf(e)) {
            view->tacked = true;
        }
    }
    for (const auto [e, r] : reg.view<const Rider>().each()) {
        ThingView* view = viewOf(e);
        if (view == nullptr) {
            continue;
        }
        view->rideSeat = r.seat;
        if (r.boarding > 0) {
            view->climbing = 1;
            view->climbSide = r.side;
            view->climbShare = 1.0f - static_cast<float>(r.boarding) / static_cast<float>(std::max(1, r.boardSteps));
            view->climbFromX = r.fromX;
            view->climbFromY = r.fromY;
        }
        view->posture = PawnPosture::Sit;
        const Posture* posture = reg.try_get<Posture>(e);
        if (posture != nullptr) {
            view->twist = std::atan2(r.headX * posture->facingY - r.headY * posture->facingX, r.headX * posture->facingX + r.headY * posture->facingY);
        }
        view->facingX = r.headX;
        view->facingY = r.headY;
        if (r.mount != kNoEntity) {
            view->mount = r.mount;
            view->rideWind = r.wind;
            if (ThingView* beast = viewOf(r.mount)) {
                beast->mountedBy = e;
                beast->facingX = r.headX;
                beast->facingY = r.headY;
                view->z = beast->z + r.lift + riding_->rules().hipHeight * combat_->hitboxScale(e);
            }
            continue;
        }
        view->riding = r.craft;
        if (rideOnTrain(r.craft)) {
            TrainSeat seat;
            if (trains_ && trains_->seatAt(r.craft, r.seat, seat)) {
                view->x = seat.pose.x;
                view->y = seat.pose.y;
                view->z = seat.pose.z;
            }
            continue;
        }
        const Aircraft* a = aircraft_->find(r.craft);
        const AircraftSpec* spec = a != nullptr ? aircraft_->spec(a->def) : nullptr;
        const size_t at = r.seat > 0 ? static_cast<size_t>(r.seat - 1) * 3 : 0;
        if (spec != nullptr && r.seat > 0 && at + 2 < spec->seats.size()) {
            aircraft_->bodyPoint(*a, spec->seats[at], -spec->seats[at + 1], spec->seats[at + 2], view->x, view->y, view->z);
        }
    }
}

}  // namespace colony
