// The starship in the world (docs/design/starship.md): whether it may take off and has room to land, its guns, up to orbit
// and down again, and the jump to another star. What the ship is lives in Starship.h.
#include "ColonySim/Sim.h"

#include "ColonySim/AirTraffic.h"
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
#include "ColonySim/Save.h"
#include "ColonySim/ShipDeck.h"
#include "ColonySim/Snapshot.h"
#include "ColonySim/Starship.h"
#include "ColonySim/Things.h"
#include "ColonySim/TransportPods.h"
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
constexpr int kStarshipStores = 6;              // cells round the foot of the ramp whose stores go aboard
constexpr float kStarshipMaxStep = 1.5f;       // metres its ground may differ in height for the legs to stand
constexpr double kStarshipDescentSeconds = 90.0;  // from orbit to over the map (ours)
constexpr int kStarshipFreshSteps = 6;         // an older hand on the stick counts as none
constexpr float kStarshipHitBack = 2.5f;       // a shot meets the round shape a little before the plates: look from here...
constexpr double kStarshipHitDeep = 14.0;      // ... this far in
constexpr float kStarshipShotSpeed = 70.0f;    // metres a second a rifle's bullet does, to aim ahead of a flying ship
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

// Between the map and the ship's own frame (x to port, y aft from the bow, z up). The map's axes are Unreal's: looking along the
// nose at yaw 0 (+x), +y is to the right, so port is -y, and a positive roll puts the right side down.
struct StarshipFrame {
    float x, y, z, cy, sy, cp, sp, cr, sr;
    explicit StarshipFrame(const Aircraft& ship)
        : x(ship.x), y(ship.y), z(ship.z), cy(std::cos(ship.yaw)), sy(std::sin(ship.yaw)), cp(std::cos(ship.pitch * kStarshipPi / 180.0f)),
          sp(std::sin(ship.pitch * kStarshipPi / 180.0f)), cr(std::cos(ship.roll * kStarshipPi / 180.0f)), sr(std::sin(ship.roll * kStarshipPi / 180.0f)) {}
    ShipPoint turnIn(float dx, float dy, float dz) const {
        const float f2 = dx * cy + dy * sy;
        const float l1 = -dx * sy + dy * cy;
        const float f = f2 * cp + dz * sp;
        const float u1 = -f2 * sp + dz * cp;
        return ShipPoint{-(l1 * cr - u1 * sr), -f, l1 * sr + u1 * cr};
    }
    ShipPoint in(float px, float py, float pz) const {
        ShipPoint p = turnIn(px - x, py - y, pz - z);
        p.y += kStarshipBow;
        return p;
    }
    void out(const ShipPoint& p, float& ox, float& oy, float& oz) const {
        const float f = kStarshipBow - static_cast<float>(p.y);
        const float right = -static_cast<float>(p.x);
        const float up = static_cast<float>(p.z);
        const float r1 = right * cr + up * sr;
        const float u1 = -right * sr + up * cr;
        const float f2 = f * cp - u1 * sp;
        ox = x + f2 * cy - r1 * sy;
        oy = y + f2 * sy + r1 * cy;
        oz = z + f * sp + u1 * cp;
    }
};

CellPos starshipRampFoot(const Aircraft& ship) {
    const float back = kStarshipBow + 3.0f;
    return CellPos{static_cast<int>(std::floor(ship.x - back * std::cos(ship.yaw))), static_cast<int>(std::floor(ship.y - back * std::sin(ship.yaw))), 0};
}

}  // namespace

bool Sim::roomToLand(float x, float y, float yaw, float length, float width) const {
    if (airTraffic_ != nullptr && airTraffic_->occupied(CraftBox{x, y, yaw, length, width}, 0, starship_->state().craft)) {
        return false;  // others stand there, or are on their way down to it
    }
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
    const StarshipFrame frame(ship);
    const ShipPoint drift = frame.turnIn(-ship.vx / 30.0f, -ship.vy / 30.0f, -ship.vz / 30.0f);
    const auto target = [&](float x, float y, float z) {
        ShipTarget t;
        t.at = frame.in(x, y, z);
        t.velocity = drift;
        return t;
    };
    if (at.time_.steps % kStarshipLookEvery == 0 || pilotFires) {
        std::vector<ShipTarget> targets;
        if (powered && !state.holdFire) {
            const float range = starship_->sight();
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
        frame.out(shot.from, ox, oy, oz);
        frame.out(ShipPoint{shot.from.x + shot.direction.x * reach, shot.from.y + shot.direction.y * reach, shot.from.z + shot.direction.z * reach}, tx, ty, tz);
        const CellPos cell{static_cast<int>(std::floor(ox)), static_cast<int>(std::floor(oy)), 0};
        at.combat_->fireFrom(ship.rider, starship_->gunItem(shot.gun), ox, oy, oz, 0, cell, tx, ty, tz, 0.006f, at.rng_);
    }
}

// The starship's parts take what its hull takes, by the imperial cruiser's rules (ShipBattery): what is hit first in the shot's
// way, and off it comes when nothing is left of it. The hull's own harm is AircraftSystem::damage's.
void Sim::starshipStruck(Sim& at, const AirHit& hit) {
    const Sim* found = nullptr;
    const Aircraft* ship = starshipCraft(found);
    if (ship == nullptr || found != &at || ship->id != hit.id || hit.blast) {
        return;  // a rocket's blast comes by itself (starshipBlast)
    }
    const float speed = std::sqrt(hit.vx * hit.vx + hit.vy * hit.vy + hit.vz * hit.vz);
    if (speed <= 0.0f) {
        return;
    }
    const StarshipFrame frame(*ship);
    ShipPoint dir = frame.turnIn(hit.vx / speed, hit.vy / speed, hit.vz / speed);
    const ShipPoint from = frame.in(hit.x - hit.vx / speed * kStarshipHitBack, hit.y - hit.vy / speed * kStarshipHitBack, hit.z - hit.vz / speed * kStarshipHitBack);
    const float armor = at.aircraft_->spec(ship->def)->armor;
    const ShipHit met = starship_->battery().shootAt(from, dir, kStarshipHitDeep, static_cast<double>(hit.amount * (1.0f - armor)));
    if (met.broke) {
        starship_->partLost(met.part);
    }
}

void Sim::starshipBlast(Sim& at, const Explosion& ex) {
    if (starship_->state().craft == 0 || ex.damage <= 0.0f) {
        return;
    }
    const Sim* found = nullptr;
    const Aircraft* ship = starshipCraft(found);
    if (ship == nullptr || found != &at || std::hypot(ex.x - ship->x, ex.y - ship->y) > kStarshipBow + ex.radius + 5.0f) {
        return;
    }
    const float armor = at.aircraft_->spec(ship->def)->armor;
    for (const size_t part : starship_->battery().blast(StarshipFrame(*ship).in(ex.x, ex.y, ex.z), static_cast<double>(ex.radius),
                                                        static_cast<double>(ex.damage * (1.0f - armor)))) {
        starship_->partLost(part);
    }
}

// Somebody of `side` at (x, y) looks for something of the starship to shoot at: the nearest part they can hit, else its hull.
bool Sim::starshipInReach(Sim& at, FactionId side, float x, float y, float range, FighterMachine& out) {
    if (starship_ == nullptr || starship_->state().craft == 0 || at.dev_.peace) {
        return false;
    }
    const Sim* found = nullptr;
    const Aircraft* ship = starshipCraft(found);
    if (ship == nullptr || found != &at || side == static_cast<FactionId>(ship->faction) || at.fighters_->alliedWithPlayer(side) ||
        std::hypot(x - ship->x, y - ship->y) > range + kStarshipBow) {
        return false;
    }
    const StarshipFrame frame(*ship);
    ShipBattery& guns = starship_->battery();
    const float eye = at.map_.heightAt(x, y) + 1.5f;
    const ShipPoint from = frame.in(x, y, eye);
    double best = static_cast<double>(range);
    bool seen = false;
    const auto look = [&](const ShipPoint& p, int part) {
        const ShipPoint d{p.x - from.x, p.y - from.y, p.z - from.z};
        const double far = std::sqrt(d.x * d.x + d.y * d.y + d.z * d.z);
        if (far < 0.5 || far >= best) {
            return;
        }
        const ShipHit met = guns.shootAt(from, ShipPoint{d.x / far, d.y / far, d.z / far}, far + 1.0, 0.0);
        if (part >= 0 && (met.what != ShipHit::What::Part || met.part != static_cast<size_t>(part))) {
            return;  // the hull or something else is in the way
        }
        best = far;
        seen = true;
        const ShipPoint aim = part >= 0 ? p : met.what == ShipHit::What::Nothing ? p : met.at;
        frame.out(aim, out.x, out.y, out.z);
        const float lead = static_cast<float>(far) / kStarshipShotSpeed;
        out.x += ship->vx * lead;
        out.y += ship->vy * lead;
        out.z += ship->vz * lead;
        out.height = std::max(3.0f, out.z - at.map_.heightAt(x, y));  // it stands high over whatever cover there is
    };
    for (size_t i = 0; i < guns.partCount(); ++i) {
        if (!guns.part(i).broken()) {
            look(guns.partMiddle(i), static_cast<int>(i));
        }
    }
    if (!seen) {
        for (int i = 0; i < 6; ++i) {  // along the middle of the hull
            look(ShipPoint{0.0, 6.0 + 11.0 * i, 6.5}, -1);
        }
    }
    return seen;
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
            (s.fuel <= 0.0f || share < starship_->rules().limp || starship_->lostEngines() > 0)) {
            float x = 0.0f;
            float y = 0.0f;
            float yaw = 0.0f;
            if (at.findRoomToLand(ship->x, ship->y, spec.landLength, spec.landWidth, x, y, yaw)) {
                at.aircraft_->bringDown(ship->id, x, y, yaw);
                starship_->announce(s.fuel <= 0.0f ? "out of fuel" : "limping down");
            }
        }
    } else if (time_.tick) {
        if (time_.seconds % kSecondsPerHour == 0 && share < starship_->rules().grounded) {
            at.aircraft_->repair(ship->id, spec.maxHp * starship_->rules().patchPerHour);
        }
        starship_->refitStep(1.0f);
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
    const CellPos spot = starshipRampFoot(*ship);
    return starshipRamp(deckTile, pawn, starship_->state().craftMap, spot, error);
}

// Through the ramp between two maps (-1: the colony's); whoever the player steers is steered on.
// Stores up or down the ramp: the pawns carry within a map, this is the step between the two.
bool Sim::moveStarshipStores(bool up, std::string& error) {
    const Sim* found = nullptr;
    const Aircraft* ship = starshipCraft(found);
    if (ship == nullptr || ship->phase != AircraftPhase::Parked) {
        error = "it has to stand on the ground, its ramp down";
        return false;
    }
    const int deckTile = world_ != nullptr ? starshipDeckTile(*world_, *defs_) : -1;
    if (deckTile < 0) {
        error = "this game has no world to keep the ship's inside in";
        return false;
    }
    OtherMap* const deck = makeOtherMap(deckTile, error);
    if (deck == nullptr) {
        return false;
    }
    Sim& hold = *deck->sim;
    Sim& ground = const_cast<Sim&>(*found);
    if (hold.shipDeck_ == nullptr) {
        error = "the ship's inside can't be made";
        return false;
    }
    const CellPos foot = starshipRampFoot(*ship);
    // The hold's floor, nearest the ramp last in line, so that the way in stays open longest.
    const auto room = std::find_if(hold.shipDeck_->rooms.begin(), hold.shipDeck_->rooms.end(), [](const ShipDeckRoom& r) { return r.role == "hold"; });
    std::vector<CellPos> cells;
    if (room != hold.shipDeck_->rooms.end()) {
        for (int y = room->rect.minY; y < room->rect.minY + room->rect.sizeY; ++y) {
            for (int x = room->rect.minX; x < room->rect.minX + room->rect.sizeX; ++x) {
                const CellPos at{x, y, 0};
                if (hold.map_.walkable(at) && hold.map_.buildingAt(at) == kNoEntity && !(at == hold.shipDeck_->arrival)) {
                    cells.push_back(at);
                }
            }
        }
    }
    Sim& from = up ? ground : hold;
    Sim& to = up ? hold : ground;
    const entt::registry& reg = from.things_->registry();
    std::vector<CellPos> look = cells;
    if (up) {
        look.clear();
        for (int y = foot.y - kStarshipStores; y <= foot.y + kStarshipStores; ++y) {
            for (int x = foot.x - kStarshipStores; x <= foot.x + kStarshipStores; ++x) {
                if (ground.map_.inBounds(CellPos{x, y, 0})) {
                    look.push_back(CellPos{x, y, 0});
                }
            }
        }
        std::stable_sort(look.begin(), look.end(), [foot](CellPos a, CellPos b) {
            const auto far = [foot](CellPos p) { return (p.x - foot.x) * (p.x - foot.x) + (p.y - foot.y) * (p.y - foot.y); };
            return far(a) < far(b);
        });
        std::erase_if(cells, [&hold](CellPos p) { return !hold.things_->itemsAt(p).empty(); });
        if (cells.empty()) {
            error = "the hold is full";
            return false;
        }
    }
    std::vector<Entity> stores;
    for (const CellPos& at : look) {
        for (const Entity item : from.things_->itemsAt(at)) {
            if (reg.all_of<StackCount>(item) && !reg.all_of<Forbidden>(item) && (!up || stores.size() < cells.size())) {
                stores.push_back(item);
            }
        }
    }
    if (stores.empty()) {
        error = up ? "nothing lies at the foot of the ramp" : "the hold is empty";
        return false;
    }
    for (const Entity item : stores) {
        from.things_->despawn(item);
    }
    std::vector<Entity> made;
    if (!moveOffMapThings(from, stores, to, std::vector<Entity>(stores.size(), kNoEntity), true, made, error)) {
        from.pods_->landHere({}, stores, up ? foot : cells.front());
        return false;
    }
    if (up) {
        for (size_t i = 0; i < made.size(); ++i) {
            to.things_->spawnAt(made[i], cells[i]);
        }
    } else {
        to.pods_->landHere({}, made, foot);
    }
    starship_->announce(up ? "stores loaded" : "stores unloaded", static_cast<float>(made.size()));
    return true;
}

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
    if (c.action == "BreakPart") {
        if (c.tile < 0 || c.tile >= static_cast<int>(starship_->battery().partCount())) {
            error = "the starship has no such part";
            return false;
        }
        const size_t part = static_cast<size_t>(c.tile);
        if (!starship_->battery().part(part).broken()) {
            starship_->battery().setHealth(part, 0.0);
            starship_->partLost(part);
        }
        return true;
    }
    if (c.action == "LoadStores" || c.action == "UnloadStores") {
        return moveStarshipStores(c.action == "LoadStores", error);
    }
    if (c.action != "Land" && c.action != "Jump") {
        error = "no starship action '" + c.action + "' (StartReactor, HoldFire, FireAtWill, ToOrbit, Land, Jump, Board, Leave, LoadStores, UnloadStores, FinishWarmUp or BreakPart)";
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
    for (size_t i = 0; i < starship_->battery().partCount(); ++i) {
        const ShipHullPart& p = starship_->battery().part(i);
        v.parts.push_back(static_cast<float>(p.health / p.maxHealth));
    }
}

}  // namespace colony
