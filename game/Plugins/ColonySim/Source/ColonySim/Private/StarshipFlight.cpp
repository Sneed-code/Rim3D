// The starship in the world (docs/design/starship.md): whether it may take off and has room to land, its guns, up to orbit
// and down again, and the jump to another star. What the ship is lives in Starship.h.
#include "ColonySim/Sim.h"

#include "ColonySim/Aircraft.h"
#include "ColonySim/Colonist.h"
#include "ColonySim/Combat.h"
#include "ColonySim/Fighters.h"
#include "ColonySim/Health.h"
#include "ColonySim/Map.h"
#include "ColonySim/OtherMaps.h"
#include "ColonySim/Plants.h"
#include "ColonySim/PawnCarry.h"
#include "ColonySim/Raids.h"
#include "ColonySim/ShipDeck.h"
#include "ColonySim/Snapshot.h"
#include "ColonySim/Starship.h"
#include "ColonySim/Things.h"
#include "ColonySim/World.h"

#include <algorithm>
#include <cmath>
#include <functional>

namespace colony {

namespace {

constexpr int kStarshipLookEvery = 15;         // steps between looks for targets
constexpr float kStarshipBow = 35.0f;          // the bow's distance before the middle: the guns' y runs aft from the bow
constexpr float kStarshipSide = 14.0f;         // half its width
constexpr float kStarshipRampReach = 8.0f;     // metres round the hull from which one goes aboard
constexpr float kStarshipMaxStep = 1.5f;       // metres its ground may differ in height for the legs to stand
constexpr double kStarshipDescentSeconds = 90.0;  // from orbit to over the map (ours)
constexpr int kStarshipFreshSteps = 6;         // an older hand on the stick counts as none
constexpr float kStarshipPi = 3.14159265f;

// Calls `visit` for every cell under a ship standing at (x, y), once or more; stops when it says false.
bool starshipCells(float x, float y, float yaw, float length, float width, const std::function<bool(CellPos)>& visit) {
    const float c = std::cos(yaw);
    const float s = std::sin(yaw);
    for (float f = -length * 0.5f; f <= length * 0.5f; f += 0.7f) {
        for (float l = -width * 0.5f; l <= width * 0.5f; l += 0.7f) {
            const CellPos cell{static_cast<int>(std::floor(x + f * c - l * s)), static_cast<int>(std::floor(y + f * s + l * c)), 0};
            if (!visit(cell)) {
                return false;
            }
        }
    }
    return true;
}

}  // namespace

bool Sim::roomToLand(float x, float y, float yaw, float length, float width) const {
    float lowest = 1.0e9f;
    float highest = -1.0e9f;
    return starshipCells(x, y, yaw, length, width, [&](CellPos c) {
        if (!map_.walkable(c) || map_.roof(c) != Roof::None || !map_.openToSky(static_cast<float>(c.x) + 0.5f, static_cast<float>(c.y) + 0.5f)) {
            return false;  // off the map, water, rock, a building in the way or a roof over it
        }
        const float z = map_.heightAt(static_cast<float>(c.x) + 0.5f, static_cast<float>(c.y) + 0.5f);
        lowest = std::min(lowest, z);
        highest = std::max(highest, z);
        return highest - lowest <= kStarshipMaxStep;
    });
}

bool Sim::findRoomToLand(float x, float y, float length, float width, float& outX, float& outY, float& outYaw) const {
    // Rings outward from where it wants to be, eight ways round each, both ways of lying.
    const float most = static_cast<float>(std::max(map_.width(), map_.height()));
    for (float r = 0.0f; r < most; r += 6.0f) {
        const int around = r <= 0.0f ? 1 : std::max(8, static_cast<int>(r * 2.0f * kStarshipPi / 12.0f));
        for (int i = 0; i < around; ++i) {
            const float a = 2.0f * kStarshipPi * static_cast<float>(i) / static_cast<float>(around);
            const float px = x + std::cos(a) * r;
            const float py = y + std::sin(a) * r;
            for (const float yaw : {0.0f, kStarshipPi * 0.5f}) {
                if (roomToLand(px, py, yaw, length, width)) {
                    outX = px;
                    outY = py;
                    outYaw = yaw;
                    return true;
                }
            }
        }
    }
    return false;
}

const Aircraft* Sim::starshipCraft(const Sim*& at) const {
    const StarshipState& s = starship_->state();
    at = s.craftMap < 0 ? this : otherMap(s.craftMap);
    return at != nullptr && s.craft != 0 ? at->aircraft_->find(s.craft) : nullptr;
}

// Guns: the ones the pilot has fire where the pilot aims, the rest at the nearest enemies they can reach.
void Sim::stepStarshipGuns(Sim& at, const Aircraft& ship) {
    ShipBattery& guns = starship_->battery();
    const StarshipState& state = starship_->state();
    const bool powered = state.stage == StarshipStage::WarmingUp || state.stage == StarshipStage::Ready;
    const bool pilotFires = ship.rider != kNoEntity && ship.input.fire && ship.input.hasAim && at.time_.steps - ship.input.step <= kStarshipFreshSteps;
    // From the map into the ship's own frame (x to port, y aft from the bow, z up), and back. The map's axes are Unreal's:
    // looking along the nose at yaw 0 (+x), +y is to the right, so port is -y, and a positive roll puts the right side down.
    const float cy = std::cos(ship.yaw);
    const float sy = std::sin(ship.yaw);
    const float pitch = ship.pitch * kStarshipPi / 180.0f;
    const float roll = ship.roll * kStarshipPi / 180.0f;
    const auto inward = [&](float x, float y, float z) {
        const float dx = x;
        const float dy = y;
        const float f2 = dx * cy + dy * sy;
        const float l1 = -dx * sy + dy * cy;
        const float f = f2 * std::cos(pitch) + z * std::sin(pitch);
        const float u1 = -f2 * std::sin(pitch) + z * std::cos(pitch);
        const float right = l1 * std::cos(roll) - u1 * std::sin(roll);
        const float u = l1 * std::sin(roll) + u1 * std::cos(roll);
        return ShipPoint{-right, -f, u};
    };
    const ShipPoint drift = inward(-ship.vx / 30.0f, -ship.vy / 30.0f, -ship.vz / 30.0f);
    const auto target = [&](float x, float y, float z) {
        ShipTarget t;
        t.at = inward(x - ship.x, y - ship.y, z - ship.z);
        t.at.y += kStarshipBow;
        t.velocity = drift;
        return t;
    };
    if (at.time_.steps % kStarshipLookEvery == 0 || pilotFires) {
        std::vector<ShipTarget> targets;
        if (powered && !state.holdFire) {
            const float range = starship_->rules().gunRange;
            for (const auto [e, health, pos] : at.things_->registry().view<const Health, const Position>().each()) {
                (void)health;
                const float dx = pos.x - ship.x;
                const float dy = pos.y - ship.y;
                if (dx * dx + dy * dy > range * range || !at.aircraft_->hostile(ship.faction, e)) {
                    continue;
                }
                const float z = at.map_.heightAt(pos.x, pos.y, pos.level) + 1.0f;
                if (at.aircraft_->sees(ship.x, ship.y, ship.z + 12.0f, pos.x, pos.y, z)) {
                    targets.push_back(target(pos.x, pos.y, z));
                }
            }
            for (const Aircraft& other : at.aircraft_->all()) {
                const float dx = other.x - ship.x;
                const float dy = other.y - ship.y;
                if (other.faction != ship.faction && !at.fighters_->alliedWithPlayer(static_cast<FactionId>(other.faction)) &&
                    other.phase != AircraftPhase::Wreck && other.phase != AircraftPhase::Crashing && dx * dx + dy * dy <= range * range) {
                    targets.push_back(target(other.x, other.y, other.z + 1.0f));
                }
            }
        }
        const ShipTarget aim = target(ship.input.aimX, ship.input.aimY, ship.input.aimZ);
        for (size_t gun = 0; gun < guns.gunCount(); ++gun) {
            if (powered && ship.rider != kNoEntity && starship_->pilotGun(gun) && (pilotFires || !starship_->guardGun(gun))) {
                if (pilotFires && guns.canHit(gun, aim)) {
                    guns.aim(gun, aim);
                } else {
                    guns.ceaseFire(gun);
                }
            } else {
                guns.engage(gun, targets);
            }
        }
    }
    guns.step();
    if (guns.shots().empty() || at.starship_ == nullptr) {
        return;
    }
    ++starshipVolleys_;
    for (const ShipShot& shot : guns.shots()) {
        const ShipTarget& goal = guns.state(shot.gun).target;
        const double reach = std::max(8.0, std::sqrt((goal.at.x - shot.from.x) * (goal.at.x - shot.from.x) + (goal.at.y - shot.from.y) * (goal.at.y - shot.from.y) +
                                                    (goal.at.z - shot.from.z) * (goal.at.z - shot.from.z)));
        float ox = 0.0f;
        float oy = 0.0f;
        float oz = 0.0f;
        float tx = 0.0f;
        float ty = 0.0f;
        float tz = 0.0f;
        const auto outward = [&](const ShipPoint& p, float& x, float& y, float& z) {
            const float f = kStarshipBow - static_cast<float>(p.y);
            const float right = -static_cast<float>(p.x);
            const float up = static_cast<float>(p.z);
            const float r1 = right * std::cos(roll) + up * std::sin(roll);
            const float u1 = -right * std::sin(roll) + up * std::cos(roll);
            const float f2 = f * std::cos(pitch) - u1 * std::sin(pitch);
            x = ship.x + f2 * cy - r1 * sy;
            y = ship.y + f2 * sy + r1 * cy;
            z = ship.z + f * std::sin(pitch) + u1 * std::cos(pitch);
        };
        outward(shot.from, ox, oy, oz);
        outward(ShipPoint{shot.from.x + shot.direction.x * reach, shot.from.y + shot.direction.y * reach, shot.from.z + shot.direction.z * reach}, tx, ty, tz);
        const CellPos cell{static_cast<int>(std::floor(ox)), static_cast<int>(std::floor(oy)), 0};
        at.combat_->fireFrom(ship.rider, starship_->gunItem(shot.gun), ox, oy, oz, 0, cell, tx, ty, tz, 0.006f, at.rng_);
    }
}

void Sim::stepStarship() {
    StarshipState& s = starship_->state();
    if (s.stage < StarshipStage::Cold || s.stage == StarshipStage::Jumped || s.craft == 0) {
        return;
    }
    const Sim* found = nullptr;
    const Aircraft* ship = starshipCraft(found);
    if (ship == nullptr) {
        return;
    }
    Sim& at = const_cast<Sim&>(*found);
    const AircraftSpec& spec = *at.aircraft_->spec(ship->def);
    const float share = ship->hp / spec.maxHp;
    at.aircraft_->setGrounded(ship->id, starship_->groundedWhy(share));
    const bool inAir = ship->phase == AircraftPhase::Lifting || ship->phase == AircraftPhase::Flying || ship->phase == AircraftPhase::Landing;
    if (inAir) {
        s.fuel = std::max(0.0f, s.fuel - starship_->rules().fuelPerSecond / static_cast<float>(kStepsPerRealSecondAt1x));
        // Dry tanks or a hull in rags: it goes down by itself, on the nearest ground it fits on.
        if (ship->phase == AircraftPhase::Flying && ship->order != AircraftOrder::Return && ship->order != AircraftOrder::Depart &&
            (s.fuel <= 0.0f || share < starship_->rules().limp)) {
            float x = 0.0f;
            float y = 0.0f;
            float yaw = 0.0f;
            if (at.findRoomToLand(ship->x, ship->y, spec.landLength, spec.landWidth, x, y, yaw)) {
                at.aircraft_->bringDown(ship->id, x, y, yaw);
                starship_->announce(s.fuel <= 0.0f ? "out of fuel" : "limping down");
            }
        }
    } else if (time_.tick && time_.seconds % kSecondsPerHour == 0 && share < starship_->rules().grounded) {
        at.aircraft_->repair(ship->id, spec.maxHp * starship_->rules().patchPerHour);
    }
    // Its engines burn off whatever grew where it comes down.
    if (ship->phase == AircraftPhase::Settling && s.craftPhase == static_cast<uint8_t>(AircraftPhase::Landing)) {
        starshipCells(ship->x, ship->y, ship->yaw, spec.landLength, spec.landWidth, [&](CellPos c) {
            if (at.map_.inBounds(c) && at.plants_->has(c)) {
                at.plants_->remove(c);
            }
            return true;
        });
    }
    s.craftPhase = static_cast<uint8_t>(ship->phase);
    stepStarshipGuns(at, *ship);
}

// Up the ramp and in: the inside is a map of its own (ShipDeck.h) that goes wherever the ship goes.
bool Sim::boardStarship(Entity pawn, std::string& error) {
    const Sim* found = nullptr;
    const Aircraft* ship = starshipCraft(found);
    if (ship == nullptr || ship->phase != AircraftPhase::Parked) {
        error = ship == nullptr ? "there is no finished starship here" : "it has to stand on the ground, its ramp down";
        return false;
    }
    const int deckTile = world_ != nullptr ? starshipDeckTile(*world_, *defs_) : -1;
    if (deckTile < 0) {
        error = "this game has no world to keep the ship's inside in";
        return false;
    }
    const entt::registry& reg = found->things_->registry();
    if (!reg.valid(pawn) || !reg.all_of<Colonist, Position, Health>(pawn) || found->health_->incapacitated(pawn)) {
        error = "only a colonist on their feet can go up the ramp";
        return false;
    }
    if (found->pawnCarrier_->carrying(pawn) != kNoEntity || reg.all_of<HandCarried>(pawn) || found->aircraft_->ridden(pawn) != nullptr) {
        error = "put down who you carry, or get off, first";
        return false;
    }
    const Position& pos = reg.get<Position>(pawn);
    const float ahead = (pos.x - ship->x) * std::cos(ship->yaw) + (pos.y - ship->y) * std::sin(ship->yaw);
    const float aside = -(pos.x - ship->x) * std::sin(ship->yaw) + (pos.y - ship->y) * std::cos(ship->yaw);
    if (pos.level != 0 || std::abs(ahead) > kStarshipBow + kStarshipRampReach || std::abs(aside) > kStarshipSide + kStarshipRampReach) {
        error = "too far from the ship";
        return false;
    }
    OtherMap* const deck = makeOtherMap(deckTile, error);
    if (deck == nullptr) {
        return false;
    }
    if (deck->sim->shipDeck_ == nullptr) {
        error = "the ship's inside can't be made";
        return false;
    }
    return starshipRamp(starship_->state().craftMap, pawn, deckTile, deck->sim->shipDeck_->arrival, error);
}

bool Sim::leaveStarship(Entity pawn, std::string& error) {
    const int deckTile = world_ != nullptr ? starshipDeckTile(*world_, *defs_) : -1;
    const Sim* const deck = deckTile >= 0 ? otherMap(deckTile) : nullptr;
    if (deck == nullptr || !deck->things_->registry().valid(pawn) || !deck->things_->registry().all_of<Colonist, Position>(pawn)) {
        error = "nobody like that is aboard the starship";
        return false;
    }
    const Sim* found = nullptr;
    const Aircraft* ship = starshipCraft(found);
    if (ship == nullptr || ship->phase != AircraftPhase::Parked) {
        error = "nobody gets out up here: land first";
        return false;
    }
    if (deck->pawnCarrier_->carrying(pawn) != kNoEntity || deck->things_->registry().all_of<HandCarried>(pawn)) {
        error = "put down who you carry first";
        return false;
    }
    const float back = kStarshipBow + 3.0f;  // the foot of the ramp
    const CellPos spot{static_cast<int>(std::floor(ship->x - back * std::cos(ship->yaw))), static_cast<int>(std::floor(ship->y - back * std::sin(ship->yaw))), 0};
    return starshipRamp(deckTile, pawn, starship_->state().craftMap, spot, error);
}

// Through the ramp between two maps (-1: the colony's); whoever the player steers is steered on.
bool Sim::starshipRamp(int fromTile, Entity pawn, int toTile, CellPos spot, std::string& error) {
    const int from = fromTile < 0 ? world_->startTile() : fromTile;
    const int to = toTile < 0 ? world_->startTile() : toTile;
    Sim& left = from == world_->startTile() ? *this : *otherMap(from);
    Sim& there = to == world_->startTile() ? *this : *otherMap(to);
    const bool steered = left.things_->registry().all_of<PlayerControl>(pawn);
    CellPos at;
    const Entity arrived = walkAcross(from, pawn, to, spot, at, error);
    if (arrived == kNoEntity) {
        return false;
    }
    if (!steered) {
        return true;
    }
    there.applyCommand(ControlPawnCommand{arrived}, 0);
    Event e;
    e.type = EventType::OtherMapEntered;
    e.count = 0;  // no caravan
    e.amount = static_cast<float>(toTile);
    e.cell = at;
    e.message = toTile < 0 ? std::string() : placeName(toTile);
    events_.push_back(std::move(e));
    return true;
}

bool Sim::starshipCommand(const StarshipCommand& c, std::string& error) {
    StarshipState& s = starship_->state();
    if (c.action == "StartReactor") {
        return starship_->startReactor(error);
    }
    if (c.action == "FinishWarmUp") {
        return starship_->finishWarmUp(error);
    }
    if (c.action == "HoldFire" || c.action == "FireAtWill") {
        s.holdFire = c.action == "HoldFire";
        return true;
    }
    const auto trip = std::find_if(shuttleTrips_.begin(), shuttleTrips_.end(), [](const ShuttleTrip& t) { return t.stage == 3; });
    if (c.action == "ToOrbit") {
        const Sim* found = nullptr;
        const Aircraft* ship = starshipCraft(found);
        if (ship == nullptr) {
            error = s.orbit ? "it is in orbit already" : "there is no starship to fly";
            return false;
        }
        if (ship->rider == kNoEntity) {
            error = "a colonist has to be at the controls";
            return false;
        }
        if (ship->order == AircraftOrder::Depart) {
            error = "it is on its way already";
            return false;
        }
        if (s.fuel < starship_->rules().fuelOrbit) {
            error = "it takes " + std::to_string(static_cast<int>(starship_->rules().fuelOrbit)) + " chemfuel to reach orbit";
            return false;
        }
        Sim& at = const_cast<Sim&>(*found);
        ShuttleTrip t;
        t.fromMap = s.craftMap;
        t.to = kStarshipOrbit;
        t.aircraft = ship->id;
        t.def = defs_->get(ship->def).defName();
        t.hp = ship->hp;
        t.wayY = 1.0f;
        // Off the ground nobody can still climb in: only who went aboard before comes along.
        const bool stands = ship->phase == AircraftPhase::Parked || ship->phase == AircraftPhase::Spooling;
        const std::vector<Entity> inside = stands ? shuttlePassengers(ship->id, s.craftMap, kNoEntity) : std::vector<Entity>{};
        if (!at.aircraft_->ascend(ship->id, error)) {
            return false;
        }
        starship_->useFuel(starship_->rules().fuelOrbit);
        for (const Entity e : inside) {
            at.things_->despawn(e);
            t.pawns.push_back(e);
        }
        shuttleTrips_.push_back(std::move(t));
        return true;
    }
    if (c.action == "Board") {
        return boardStarship(c.pawn, error);
    }
    if (c.action == "Leave") {
        return leaveStarship(c.pawn, error);
    }
    if (c.action != "Land" && c.action != "Jump") {
        error = "no starship action '" + c.action + "' (StartReactor, HoldFire, FireAtWill, ToOrbit, Land, Jump, Board, Leave or FinishWarmUp)";
        return false;
    }
    if (trip == shuttleTrips_.end()) {
        error = "the starship isn't in orbit";
        return false;
    }
    if (c.action == "Land") {
        const int tile = c.tile < 0 ? (world_ != nullptr ? world_->startTile() : -1) : c.tile;
        if (world_ != nullptr && (tile >= world_->width() * world_->height() || (tile != world_->startTile() && !world_->canVisit(tile)))) {
            error = "there is no ground to land on there";
            return false;
        }
        trip->to = tile;
        trip->stage = 1;
        trip->progress = 0.0;
        trip->seconds = kStarshipDescentSeconds;
        s.orbit = false;
        starship_->useFuel(std::min(s.fuel, starship_->rules().fuelLanding));  // enough was kept when it went up, or it glides
        starship_->announce("coming down");
        return true;
    }
    // Away to another star: those aboard are gone from this world for good, and the colony carries on without them.
    Sim* from = trip->fromMap < 0 ? this : otherMap(trip->fromMap);
    s.escaped = static_cast<int>(trip->pawns.size());
    for (const Entity e : trip->pawns) {
        if (from != this) {
            std::vector<Entity> places;
            for (const auto [mine, away] : things_->registry().view<const AwayPawn>().each()) {
                if (away.tile == trip->fromMap && away.there == e) {
                    places.push_back(mine);
                }
            }
            for (const Entity mine : places) {
                things_->registry().destroy(mine);  // only the place kept for them, no pawn
            }
        }
        if (from != nullptr && from->things_->exists(e)) {
            from->raids_->removeForGood(e);
        }
    }
    // And those walking about inside.
    const int deckTile = world_ != nullptr ? starshipDeckTile(*world_, *defs_) : -1;
    if (Sim* const deck = deckTile >= 0 ? otherMap(deckTile) : nullptr; deck != nullptr) {
        std::vector<Entity> places;
        for (const auto [mine, away] : things_->registry().view<const AwayPawn>().each()) {
            if (away.tile == deckTile) {
                places.push_back(mine);
            }
        }
        for (const Entity mine : places) {
            things_->registry().destroy(mine);  // only the place kept for them, no pawn
        }
        std::vector<Entity> inside;
        for (const auto [e, colonist, pos] : deck->things_->registry().view<const Colonist, const Position>().each()) {
            (void)colonist;
            (void)pos;
            inside.push_back(e);
        }
        for (const Entity e : inside) {
            deck->raids_->removeForGood(e);
        }
        s.escaped += static_cast<int>(inside.size());
    }
    shuttleTrips_.erase(trip);
    s.stage = StarshipStage::Jumped;
    s.jumpedAt = time_.seconds;
    s.orbit = false;
    s.craft = 0;
    starship_->announce("jumped", static_cast<float>(s.escaped));
    return true;
}

void Sim::writeStarship(StarshipView& v) const {
    const StarshipState& s = starship_->state();
    const StarshipRules& r = starship_->rules();
    v = StarshipView{};
    v.stage = static_cast<uint8_t>(s.stage);
    v.dockX = s.dockX;
    v.dockY = s.dockY;
    v.dockYaw = s.dockYaw;
    for (size_t i = 0; i < r.sections.size(); ++i) {
        v.sections.push_back(StarshipView::Section{r.sections[i].name, r.sections[i].label, s.done[i], r.sections[i].units});
    }
    v.warmUpLeft = starship_->warmUpLeft();
    v.waves = s.waves;
    v.fuel = s.fuel;
    v.fuelMax = r.fuelMax;
    v.orbit = s.orbit;
    v.holdFire = s.holdFire;
    v.escaped = s.escaped;
    v.craft = s.craft;
    v.craftMap = s.craftMap;
    const Sim* at = nullptr;
    if (const Aircraft* ship = starshipCraft(at); ship != nullptr) {
        v.problem = starship_->groundedWhy(ship->hp / at->aircraft_->spec(ship->def)->maxHp);
    }
    for (size_t gun = 0; gun < starship_->battery().gunCount(); ++gun) {
        const ShipGunState& g = starship_->battery().state(gun);
        StarshipView::Gun out;
        out.yaw = static_cast<float>(g.yaw);
        out.pitch = static_cast<float>(g.pitch);
        for (const ShipBarrelState& b : g.barrels) {
            out.recoil.push_back(static_cast<float>(b.recoil));
        }
        v.guns.push_back(std::move(out));
    }
}

}  // namespace colony
