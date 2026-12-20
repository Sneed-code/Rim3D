#include "ColonySim/Aircraft.h"

#include "ColonySim/Clock.h"
#include "ColonySim/Combat.h"
#include "ColonySim/Hash.h"
#include "ColonySim/Random.h"
#include "ColonySim/Things.h"

#include <algorithm>
#include <cmath>

namespace colony {

namespace {

constexpr float kAirPi = 3.14159265358979f;
constexpr float kAirDt = 1.0f / static_cast<float>(kStepsPerRealSecondAt1x);
constexpr float kAirG = 9.81f;
constexpr int kAirInputSteps = 6;  // a rider's hands count for this many steps after the last PilotCommand

float airDeg(float rad) { return rad * 180.0f / kAirPi; }
float airRad(float deg) { return deg * kAirPi / 180.0f; }

// The shortest turn from angle a to angle b, radians in (-pi, pi].
float airAngleTo(float a, float b) {
    float d = std::fmod(b - a, 2.0f * kAirPi);
    if (d > kAirPi) {
        d -= 2.0f * kAirPi;
    } else if (d <= -kAirPi) {
        d += 2.0f * kAirPi;
    }
    return d;
}

float airApproach(float value, float target, float most) {
    if (value < target) {
        return std::min(target, value + most);
    }
    return std::max(target, value - most);
}

std::vector<float> airFloats(const Def& def, const char* path) {
    std::vector<float> out;
    const size_t n = def.count(path);
    for (size_t i = 0; i < n; ++i) {
        out.push_back(static_cast<float>(def.numberAt(path, i, 0.0)));
    }
    return out;
}

}  // namespace

const char* aircraftPhaseName(AircraftPhase phase) {
    switch (phase) {
        case AircraftPhase::Parked: return "Parked";
        case AircraftPhase::Spooling: return "Spooling";
        case AircraftPhase::Lifting: return "Lifting";
        case AircraftPhase::Flying: return "Flying";
        case AircraftPhase::Landing: return "Landing";
        case AircraftPhase::Settling: return "Settling";
        case AircraftPhase::Crashing: return "Crashing";
        case AircraftPhase::Wreck: return "Wreck";
        case AircraftPhase::Overturned: return "Overturned";
    }
    return "?";
}

AircraftSpec AircraftSpec::read(const Def& def, const DefDatabase& defs) {
    AircraftSpec s;
    if (!def.has("aircraft")) {
        return s;
    }
    s.valid = true;
    s.rideable = def.flag("aircraft.rideable", false);
    s.ground = def.flag("aircraft.ground", false);
    s.wheelBase = std::max(0.3f, static_cast<float>(def.number("aircraft.wheelBase", s.wheelBase)));
    s.maxSteer = std::clamp(static_cast<float>(def.number("aircraft.maxSteer", s.maxSteer)), 1.0f, 60.0f);
    s.rollG = std::max(0.1f, static_cast<float>(def.number("aircraft.rollG", s.rollG)));
    s.reverseSpeed = static_cast<float>(def.number("aircraft.reverseSpeed", s.reverseSpeed));
    s.lean = def.flag("aircraft.lean");
    s.walker = s.ground && def.flag("aircraft.walker");
    s.maxLean = std::clamp(static_cast<float>(def.number("aircraft.maxLean", s.maxLean)), 0.0f, 70.0f);
    s.parkRoll = std::clamp(static_cast<float>(def.number("aircraft.parkRoll", s.parkRoll)), -30.0f, 30.0f);
    s.brake = std::max(0.5f, static_cast<float>(def.number("aircraft.brake", s.brake)));
    s.stepUp = static_cast<float>(def.number("aircraft.stepUp", s.stepUp));
    s.crashSpeed = static_cast<float>(def.number("aircraft.crashSpeed", s.crashSpeed));
    s.wheelRadius = std::max(0.05f, static_cast<float>(def.number("aircraft.wheelRadius", s.wheelRadius)));
    s.passengers = static_cast<int>(def.number("aircraft.passengers", 0.0));
    s.maxHp = static_cast<float>(def.number("aircraft.maxHp", s.maxHp));
    s.armor = std::clamp(static_cast<float>(def.number("aircraft.armor", s.armor)), 0.0f, 0.9f);
    s.hoverSpeed = static_cast<float>(def.number("aircraft.hoverSpeed", s.hoverSpeed));
    s.cruiseSpeed = static_cast<float>(def.number("aircraft.cruiseSpeed", s.cruiseSpeed));
    s.maxSpeed = static_cast<float>(def.number("aircraft.maxSpeed", s.maxSpeed));
    s.boostSpeed = static_cast<float>(def.number("aircraft.boostSpeed", s.boostSpeed));
    s.accel = static_cast<float>(def.number("aircraft.accel", s.accel));
    s.climbRate = static_cast<float>(def.number("aircraft.climbRate", s.climbRate));
    s.tiltRate = static_cast<float>(def.number("aircraft.tiltRate", s.tiltRate));
    s.turnRate = static_cast<float>(def.number("aircraft.turnRate", s.turnRate));
    s.maxBank = static_cast<float>(def.number("aircraft.maxBank", s.maxBank));
    s.spoolSeconds = static_cast<float>(def.number("aircraft.spoolSeconds", s.spoolSeconds));
    s.spoolDownSeconds = static_cast<float>(def.number("aircraft.spoolDownSeconds", s.spoolDownSeconds));
    s.gearSeconds = static_cast<float>(def.number("aircraft.gearSeconds", s.gearSeconds));
    s.liftHeight = static_cast<float>(def.number("aircraft.liftHeight", s.liftHeight));
    s.gearUpHeight = static_cast<float>(def.number("aircraft.gearUpHeight", s.gearUpHeight));
    s.cruiseHeight = static_cast<float>(def.number("aircraft.cruiseHeight", s.cruiseHeight));
    s.attackHeight = static_cast<float>(def.number("aircraft.attackHeight", s.attackHeight));
    s.minClearance = static_cast<float>(def.number("aircraft.minClearance", s.minClearance));
    s.maxHeight = static_cast<float>(def.number("aircraft.maxHeight", s.maxHeight));
    s.orbitRadius = static_cast<float>(def.number("aircraft.orbitRadius", s.orbitRadius));
    s.sensorRange = static_cast<float>(def.number("aircraft.sensorRange", s.sensorRange));
    s.landSpeed = static_cast<float>(def.number("aircraft.landSpeed", s.landSpeed));
    s.gun = defs.idOf("Things", def.text("aircraft.gun"));
    s.groundGun = s.ground && s.gun.valid();
    s.gunEvery = std::max(1, static_cast<int>(def.integer("aircraft.gunEvery", s.gunEvery)));
    s.gunBurst = std::max(1, static_cast<int>(def.integer("aircraft.gunBurst", s.gunBurst)));
    s.gunRest = std::max(0, static_cast<int>(def.integer("aircraft.gunRest", s.gunRest)));
    s.gunRange = static_cast<float>(def.number("aircraft.gunRange", s.gunRange));
    s.gunSpread = static_cast<float>(def.number("aircraft.gunSpread", s.gunSpread));
    s.spinUpSteps = std::max(0, static_cast<int>(def.integer("aircraft.spinUpSteps", s.spinUpSteps)));
    s.gunSpreadMax = std::max(s.gunSpread, static_cast<float>(def.number("aircraft.gunSpreadMax", s.gunSpread)));
    s.heatPerShot = std::max(0.0f, static_cast<float>(def.number("aircraft.heatPerShot", s.heatPerShot)));
    s.coolPerStep = std::max(0.0f, static_cast<float>(def.number("aircraft.coolPerStep", s.coolPerStep)));
    s.turretYawMax = static_cast<float>(def.number("aircraft.turretYawMax", s.turretYawMax));
    s.gunPitchMin = static_cast<float>(def.number("aircraft.gunPitchMin", s.gunPitchMin));
    s.gunPitchMax = static_cast<float>(def.number("aircraft.gunPitchMax", s.gunPitchMax));
    s.muzzles = airFloats(def, "aircraft.muzzles");
    s.rocket = defs.idOf("Things", def.text("aircraft.rocket"));
    s.rocketSalvo = std::max(0, static_cast<int>(def.integer("aircraft.rocketSalvo", s.rocketSalvo)));
    s.rocketEvery = std::max(1, static_cast<int>(def.integer("aircraft.rocketEvery", s.rocketEvery)));
    s.rocketRange = static_cast<float>(def.number("aircraft.rocketRange", s.rocketRange));
    s.rocketCone = static_cast<float>(def.number("aircraft.rocketCone", s.rocketCone));
    s.rocketMuzzles = airFloats(def, "aircraft.rocketMuzzles");
    s.hitSpheres = airFloats(def, "aircraft.hitSpheres");
    if (def.count("aircraft.seat") == 3) {
        for (size_t i = 0; i < 3; ++i) {
            s.seat[i] = static_cast<float>(def.numberAt("aircraft.seat", i, s.seat[i]));
        }
    }
    s.mountReach = static_cast<float>(def.number("aircraft.mountReach", s.mountReach));
    s.crashBlastRadius = static_cast<float>(def.number("aircraft.crashBlast.radius", s.crashBlastRadius));
    s.crashBlastDamage = static_cast<float>(def.number("aircraft.crashBlast.damage", s.crashBlastDamage));
    s.crashBlastType = defs.idOf("DamageTypes", def.text("aircraft.crashBlast.damageDef", "Bomb"));
    s.wreckSeconds = static_cast<int>(def.integer("aircraft.wreckSeconds", s.wreckSeconds));
    if (s.walker && def.has("aircraft.suit")) {
        SuitSpec& u = s.suit;
        SuitWeapon& w = u.weapon;
        u.valid = true;
        u.enterSeconds = std::max(0.5f, static_cast<float>(def.number("aircraft.suit.enterSeconds", u.enterSeconds)));
        u.exitSeconds = std::max(0.5f, static_cast<float>(def.number("aircraft.suit.exitSeconds", u.exitSeconds)));
        u.ejectSpeed = std::max(0.0f, static_cast<float>(def.number("aircraft.suit.ejectSpeed", u.ejectSpeed)));
        u.entryBehind = std::max(0.5f, static_cast<float>(def.number("aircraft.suit.entryBehind", u.entryBehind)));
        w.name = def.text("aircraft.suit.weapon.name", "Sword");
        w.gun = defs.idOf("Things", def.text("aircraft.suit.weapon.gun"));
        w.melee = !w.gun.valid();
        w.damageType = defs.idOf("DamageTypes", def.text("aircraft.suit.weapon.damageDef", "Cut"));
        for (size_t i = 0; i < 3; ++i) {
            w.lightDamage[i] = static_cast<float>(def.numberAt("aircraft.suit.weapon.lightDamage", i, w.lightDamage[i]));
            w.lightSeconds[i] = std::max(0.2f, static_cast<float>(def.numberAt("aircraft.suit.weapon.lightSeconds", i, w.lightSeconds[i])));
            w.lightImpact[i] = std::clamp(static_cast<float>(def.numberAt("aircraft.suit.weapon.lightImpact", i, w.lightImpact[i])), 0.05f,
                                          w.lightSeconds[i]);
        }
        w.heavyDamage = static_cast<float>(def.number("aircraft.suit.weapon.heavyDamage", w.heavyDamage));
        w.heavySeconds = std::max(0.3f, static_cast<float>(def.number("aircraft.suit.weapon.heavySeconds", w.heavySeconds)));
        w.heavyImpact = std::clamp(static_cast<float>(def.number("aircraft.suit.weapon.heavyImpact", w.heavyImpact)), 0.05f, w.heavySeconds);
        w.penetration = std::clamp(static_cast<float>(def.number("aircraft.suit.weapon.penetration", w.penetration)), 0.0f, 1.0f);
        w.reach = std::max(0.5f, static_cast<float>(def.number("aircraft.suit.weapon.reach", w.reach)));
        w.arc = std::clamp(static_cast<float>(def.number("aircraft.suit.weapon.arc", w.arc)), 10.0f, 360.0f);
        w.heavyRadius = std::max(0.0f, static_cast<float>(def.number("aircraft.suit.weapon.heavyRadius", w.heavyRadius)));
        w.comboSeconds = std::max(0.0f, static_cast<float>(def.number("aircraft.suit.weapon.comboSeconds", w.comboSeconds)));
        if (def.count("aircraft.suit.weapon.muzzle") == 3) {
            for (size_t i = 0; i < 3; ++i) {
                w.muzzle[i] = static_cast<float>(def.numberAt("aircraft.suit.weapon.muzzle", i, w.muzzle[i]));
            }
        }
        w.fireEvery = std::max(1, static_cast<int>(def.integer("aircraft.suit.weapon.fireEvery", w.fireEvery)));
        w.magazine = std::max(1, static_cast<int>(def.integer("aircraft.suit.weapon.magazine", w.magazine)));
        w.reloadSeconds = std::max(0.1f, static_cast<float>(def.number("aircraft.suit.weapon.reloadSeconds", w.reloadSeconds)));
        w.chargeSeconds = std::max(0.0f, static_cast<float>(def.number("aircraft.suit.weapon.chargeSeconds", w.chargeSeconds)));
        w.spread = std::max(0.0f, static_cast<float>(def.number("aircraft.suit.weapon.spread", w.spread)));
        w.range = std::max(2.0f, static_cast<float>(def.number("aircraft.suit.weapon.range", w.range)));
    }
    if (s.muzzles.size() % 3 != 0) {
        s.muzzles.clear();
    }
    if (s.rocketMuzzles.size() % 3 != 0) {
        s.rocketMuzzles.clear();
    }
    if (s.hitSpheres.size() % 4 != 0) {
        s.hitSpheres.clear();
    }
    return s;
}

AircraftSystem::AircraftSystem(Things& things, CombatSystem& combat, const DefDatabase& defs, Rng& rng)
    : things_(things), combat_(combat), defs_(defs), rng_(rng) {}

const AircraftSpec* AircraftSystem::spec(DefId def) const {
    for (const auto& [id, s] : specs_) {
        if (id == def) {
            return &s;
        }
    }
    if (!def.valid()) {
        return nullptr;
    }
    specs_.emplace_back(def, AircraftSpec::read(defs_.get(def), defs_));
    return specs_.back().second.valid ? &specs_.back().second : nullptr;
}

Aircraft* AircraftSystem::get(uint32_t id) {
    for (Aircraft& a : aircraft_) {
        if (a.id == id) {
            return &a;
        }
    }
    return nullptr;
}

const Aircraft* AircraftSystem::find(uint32_t id) const {
    for (const Aircraft& a : aircraft_) {
        if (a.id == id) {
            return &a;
        }
    }
    return nullptr;
}

const Aircraft* AircraftSystem::ridden(Entity pawn) const {
    if (pawn == kNoEntity) {
        return nullptr;
    }
    for (const Aircraft& a : aircraft_) {
        if (a.rider == pawn) {
            return &a;
        }
    }
    return nullptr;
}

float AircraftSystem::groundAt(float x, float y) const { return ground_ ? ground_(x, y) : 0.0f; }

// The highest ground, roof or wall top under its body (its middle and four points a little out).
float AircraftSystem::clearanceGround(const Aircraft& a) const {
    float g = groundAt(a.x, a.y);
    const float r = 2.0f;
    g = std::max(g, groundAt(a.x + r, a.y));
    g = std::max(g, groundAt(a.x - r, a.y));
    g = std::max(g, groundAt(a.x, a.y + r));
    g = std::max(g, groundAt(a.x, a.y - r));
    return g;
}

void AircraftSystem::setPhase(Aircraft& a, AircraftPhase phase) {
    a.phase = phase;
    a.phaseStep = now_;
}

void AircraftSystem::bodyPoint(const Aircraft& a, float f, float l, float u, float& x, float& y, float& z) const {
    // Roll about the nose, then pitch about the wings, then yaw on the map.
    const float cr = std::cos(airRad(a.roll));
    const float sr = std::sin(airRad(a.roll));
    const float l1 = l * cr - u * sr;  // right wing down for positive roll: left side goes up
    const float u1 = l * sr + u * cr;
    const float cp = std::cos(airRad(a.pitch));
    const float sp = std::sin(airRad(a.pitch));
    const float f2 = f * cp - u1 * sp;
    const float u2 = f * sp + u1 * cp;
    const float cy = std::cos(a.yaw);
    const float sy = std::sin(a.yaw);
    x = a.x + f2 * cy - l1 * sy;
    y = a.y + f2 * sy + l1 * cy;
    z = a.z + u2;
}

void AircraftSystem::seatAt(const Aircraft& a, float& x, float& y, float& z) const {
    const AircraftSpec* s = spec(a.def);
    if (s == nullptr) {
        x = a.x;
        y = a.y;
        z = a.z;
        return;
    }
    bodyPoint(a, s->seat[0], s->seat[1], s->seat[2], x, y, z);
}

// ---- Commands -----------------------------------------------------------------------------------

bool AircraftSystem::spawn(DefId def, float x, float y, float yaw, uint32_t faction, uint32_t& id, std::string& error) {
    const AircraftSpec* s = spec(def);
    if (s == nullptr) {
        error = "that def has no aircraft block";
        return false;
    }
    if (!std::isfinite(x) || !std::isfinite(y) || !std::isfinite(yaw)) {
        error = "bad position";
        return false;
    }
    Aircraft a;
    a.id = nextId_++;
    a.def = def;
    a.faction = faction;
    a.x = x;
    a.y = y;
    a.z = groundAt(x, y);
    a.yaw = yaw;
    a.hp = s->maxHp;
    a.padX = x;
    a.padY = y;
    a.padYaw = yaw;
    a.cx = x;
    a.cy = y;
    a.phaseStep = now_;
    a.ammo = s->suit.valid ? s->suit.weapon.magazine : 0;
    aircraft_.push_back(a);
    id = a.id;
    return true;
}

bool AircraftSystem::depart(uint32_t id, float wayX, float wayY, std::string& error) {
    Aircraft* a = get(id);
    if (a == nullptr) {
        error = "no such aircraft";
        return false;
    }
    if (a->phase == AircraftPhase::Crashing || a->phase == AircraftPhase::Wreck) {
        error = "it is shot down";
        return false;
    }
    const float len = std::sqrt(wayX * wayX + wayY * wayY);
    if (!std::isfinite(len) || len < 1.0e-4f) {
        error = "no way to fly";
        return false;
    }
    a->order = AircraftOrder::Depart;
    a->cx = wayX / len;
    a->cy = wayY / len;
    if (a->phase == AircraftPhase::Parked || a->phase == AircraftPhase::Settling) {
        a->padX = a->x;
        a->padY = a->y;
        a->padYaw = a->yaw;
        setPhase(*a, AircraftPhase::Spooling);
    } else if (a->phase == AircraftPhase::Landing) {
        setPhase(*a, AircraftPhase::Flying);
    }
    return true;
}

bool AircraftSystem::arrive(DefId def, float x, float y, float padX, float padY, float hp, uint32_t faction, uint32_t& id,
                            std::string& error) {
    if (!spawn(def, x, y, std::atan2(padY - y, padX - x), faction, id, error)) {
        return false;
    }
    Aircraft& a = *get(id);
    const AircraftSpec& s = *spec(def);
    a.hp = std::min(hp > 0.0f ? hp : s.maxHp, s.maxHp);
    a.z = groundAt(x, y) + s.cruiseHeight;
    a.gear = 0.0f;
    a.spin = 1.0f;
    a.tilt = 1.0f;
    const float dx = padX - x;
    const float dy = padY - y;
    const float len = std::max(1.0f, std::sqrt(dx * dx + dy * dy));
    a.vx = dx / len * s.cruiseSpeed * 0.5f;
    a.vy = dy / len * s.cruiseSpeed * 0.5f;
    a.padX = padX;
    a.padY = padY;
    a.padYaw = a.yaw;
    a.order = AircraftOrder::Return;
    setPhase(a, AircraftPhase::Flying);
    return true;
}

bool AircraftSystem::order(uint32_t id, AircraftOrder order, float x, float y, std::string& error) {
    Aircraft* a = get(id);
    if (a == nullptr) {
        error = "no such aircraft";
        return false;
    }
    if (a->phase == AircraftPhase::Crashing || a->phase == AircraftPhase::Wreck) {
        error = "it is shot down";
        return false;
    }
    if (a->rider != kNoEntity) {
        error = "someone is flying it";
        return false;
    }
    a->order = order;
    if (order == AircraftOrder::Patrol) {
        a->cx = std::isfinite(x) ? x : a->x;
        a->cy = std::isfinite(y) ? y : a->y;
        if (a->phase == AircraftPhase::Parked || a->phase == AircraftPhase::Settling) {
            a->padX = a->x;
            a->padY = a->y;
            a->padYaw = a->yaw;
            setPhase(*a, AircraftPhase::Spooling);
        }
    } else if (order == AircraftOrder::Hold && a->phase == AircraftPhase::Flying) {
        // Hold in the air: set down where it is.
        a->padX = a->x;
        a->padY = a->y;
        a->padYaw = a->yaw;
        a->order = AircraftOrder::Return;
    }
    return true;
}

bool AircraftSystem::mount(uint32_t id, Entity pawn, std::string& error) {
    Aircraft* a = get(id);
    const entt::registry& reg = things_.registry();
    if (a == nullptr) {
        error = "no such aircraft";
        return false;
    }
    const AircraftSpec* s = spec(a->def);
    if (s == nullptr || !s->rideable) {
        error = "that can't be ridden";
        return false;
    }
    if (a->rider != kNoEntity) {
        error = "someone is on it already";
        return false;
    }
    if (ridden(pawn) != nullptr) {
        error = "that pawn is riding already";
        return false;
    }
    if (!reg.valid(pawn) || !reg.all_of<Position>(pawn) || (canRide_ && !canRide_(pawn))) {
        error = "that pawn can't ride";
        return false;
    }
    if (a->phase == AircraftPhase::Crashing || a->phase == AircraftPhase::Wreck) {
        error = "it is wrecked";
        return false;
    }
    const Position& pos = reg.get<Position>(pawn);
    if (s->ground) {
        const float gx = pos.x - a->x;
        const float gy = pos.y - a->y;
        if (gx * gx + gy * gy > s->mountReach * s->mountReach) {
            error = "too far from it";
            return false;
        }
        if (a->phase == AircraftPhase::Overturned) {
            // On its roof: the pawn tips it back onto its wheels (nobody gets on this time).
            a->roll = 0.0f;
            a->spinRoll = 0.0f;
            a->vx = a->vy = 0.0f;
            setPhase(*a, AircraftPhase::Parked);
            return true;
        }
        if (a->boardKind != SuitBoard::None) {
            error = "someone is climbing out of it";
            return false;
        }
        a->rider = pawn;
        a->input = AircraftInput{};
        setPhase(*a, AircraftPhase::Flying);
        if (s->suit.valid) {
            // Climbs in through the opening back; it stands still until the back is shut.
            a->boardKind = SuitBoard::Enter;
            a->boardSteps = a->boardLeft = std::max(1, static_cast<int>(std::lround(s->suit.enterSeconds * kStepsPerRealSecondAt1x)));
            a->act = SuitAct::None;
            a->actLeft = 0;
            a->vx = a->vy = 0.0f;
        }
        return true;
    }
    const float dx = pos.x - a->x;
    const float dy = pos.y - a->y;
    if (dx * dx + dy * dy > s->mountReach * s->mountReach || a->z - groundAt(a->x, a->y) > 2.5f) {
        error = "too far from it";
        return false;
    }
    a->rider = pawn;
    a->order = AircraftOrder::Hold;
    a->input = AircraftInput{};
    if (a->phase == AircraftPhase::Parked || a->phase == AircraftPhase::Settling) {
        a->padX = a->x;
        a->padY = a->y;
        a->padYaw = a->yaw;
        setPhase(*a, AircraftPhase::Spooling);
    } else if (a->phase == AircraftPhase::Landing) {
        setPhase(*a, AircraftPhase::Flying);
    }
    return true;
}

void AircraftSystem::letRiderOff(Aircraft& a) {
    const Entity rider = a.rider;
    a.rider = kNoEntity;
    a.input = AircraftInput{};
    a.boardKind = SuitBoard::None;
    a.boardLeft = 0;
    if (rider != kNoEntity && dropRider_) {
        const AircraftSpec* s = spec(a.def);
        if (s != nullptr && s->suit.valid) {
            // A warsuit's pilot steps down off its back.
            dropRider_(rider, a.x - std::cos(a.yaw) * s->suit.entryBehind, a.y - std::sin(a.yaw) * s->suit.entryBehind);
            return;
        }
        // Beside the seat, on the side away from the turret.
        const float sx = -std::sin(a.yaw);
        const float sy = std::cos(a.yaw);
        dropRider_(rider, a.x + sx * 1.4f, a.y + sy * 1.4f);
    }
}

bool AircraftSystem::dismount(Entity pawn, std::string& error) {
    for (Aircraft& a : aircraft_) {
        if (a.rider != pawn) {
            continue;
        }
        const AircraftSpec* gs = spec(a.def);
        if (gs != nullptr && gs->suit.valid && a.phase != AircraftPhase::Wreck) {
            // Climbs out of the back: the pilot stays aboard until the clip has them on the ground behind it.
            if (a.boardKind == SuitBoard::Exit) {
                return true;
            }
            a.boardKind = SuitBoard::Exit;
            a.boardSteps = a.boardLeft = std::max(1, static_cast<int>(std::lround(gs->suit.exitSeconds * kStepsPerRealSecondAt1x)));
            a.act = SuitAct::None;
            a.actLeft = 0;
            a.input = AircraftInput{};
            return true;
        }
        if (gs != nullptr && gs->ground) {
            // Hops off; the vehicle rolls to a stop on its own.
            letRiderOff(a);
            if (a.phase == AircraftPhase::Flying) {
                setPhase(a, AircraftPhase::Parked);
            }
            return true;
        }
        if (a.phase == AircraftPhase::Flying || a.phase == AircraftPhase::Lifting || a.phase == AircraftPhase::Spooling) {
            // Sets down first; the rider steps off on touching down.
            a.padX = a.x;
            a.padY = a.y;
            a.padYaw = a.yaw;
            if (a.phase == AircraftPhase::Spooling) {
                setPhase(a, AircraftPhase::Settling);
                letRiderOff(a);
            } else {
                setPhase(a, AircraftPhase::Landing);
            }
            return true;
        }
        letRiderOff(a);
        return true;
    }
    error = "that pawn isn't riding";
    return false;
}

bool AircraftSystem::pilot(Entity pawn, const AircraftInput& input, std::string& error) {
    for (Aircraft& a : aircraft_) {
        if (a.rider == pawn) {
            a.input = input;
            const float len = std::sqrt(a.input.fx * a.input.fx + a.input.fy * a.input.fy);
            if (!std::isfinite(len)) {
                a.input.fx = a.input.fy = 0.0f;
            } else if (len > 1.0f) {
                a.input.fx /= len;
                a.input.fy /= len;
            }
            a.input.up = std::isfinite(a.input.up) ? std::clamp(a.input.up, -1.0f, 1.0f) : 0.0f;
            a.input.hasAim = a.input.hasAim && std::isfinite(a.input.aimX) && std::isfinite(a.input.aimY) && std::isfinite(a.input.aimZ);
            // The look is kept even without right mouse: a ground gun's turret follows it (the drone reads it only when
            // steering).
            const bool lookOk = std::isfinite(a.input.steerYaw) && std::isfinite(a.input.steerPitch);
            a.input.steer = a.input.steer && lookOk;
            if (!lookOk) {
                a.input.steerYaw = 0.0f;
                a.input.steerPitch = 0.0f;
            }
            a.input.step = now_;
            return true;
        }
    }
    error = "that pawn isn't riding";
    return false;
}

bool AircraftSystem::remove(uint32_t id) {
    for (size_t i = 0; i < aircraft_.size(); ++i) {
        if (aircraft_[i].id == id) {
            if (aircraft_[i].rider != kNoEntity) {
                letRiderOff(aircraft_[i]);
            }
            aircraft_.erase(aircraft_.begin() + static_cast<std::ptrdiff_t>(i));
            return true;
        }
    }
    return false;
}

bool AircraftSystem::takeAway(uint32_t id) {
    for (size_t i = 0; i < aircraft_.size(); ++i) {
        if (aircraft_[i].id == id) {
            aircraft_.erase(aircraft_.begin() + static_cast<std::ptrdiff_t>(i));
            return true;
        }
    }
    return false;
}

// ---- Flying -------------------------------------------------------------------------------------

void AircraftSystem::pickTarget(Aircraft& a, const AircraftSpec& s) {
    if (--a.retargetIn > 0 && a.target != kNoEntity && enemy_ && enemy_(a.faction, a.target)) {
        return;
    }
    a.retargetIn = kStepsPerRealSecondAt1x;
    const Entity before = a.target;
    a.target = kNoEntity;
    if (!enemy_) {
        return;
    }
    const entt::registry& reg = things_.registry();
    float best = s.sensorRange * s.sensorRange;
    std::vector<Entity> pawns;
    for (const auto [e, pos] : reg.view<const Position>().each()) {
        (void)pos;
        pawns.push_back(e);
    }
    std::sort(pawns.begin(), pawns.end());
    for (const Entity e : pawns) {
        const Position& pos = reg.get<Position>(e);
        // Near its patrol spot, or near itself.
        const float dc = (pos.x - a.cx) * (pos.x - a.cx) + (pos.y - a.cy) * (pos.y - a.cy);
        const float dm = (pos.x - a.x) * (pos.x - a.x) + (pos.y - a.y) * (pos.y - a.y);
        float d = std::min(dc, dm);
        if (e == before) {
            d *= 0.6f;  // keeps on the one it has
        }
        if (d < best && enemy_(a.faction, e)) {
            best = d;
            a.target = e;
        }
    }
    if (a.target != before) {
        a.run = 0;
        a.rocketsLeft = s.rocketSalvo;
    }
}

void AircraftSystem::autopilot(Aircraft& a, const AircraftSpec& s, float& wantVx, float& wantVy, float& wantZ,
                               float& wantYaw, bool& cruise, float& wantSpeed) {
    const float ground = clearanceGround(a);
    wantYaw = a.yaw;
    cruise = false;
    wantSpeed = 0.0f;
    wantVx = 0.0f;
    wantVy = 0.0f;
    wantZ = a.z;
    const entt::registry& reg = things_.registry();
    if (a.order == AircraftOrder::Return || a.order == AircraftOrder::Hold) {
        // Home: fast while far, slowing to a hover over the pad; the rings come level as it slows.
        const float dx = a.padX - a.x;
        const float dy = a.padY - a.y;
        const float dist = std::sqrt(dx * dx + dy * dy);
        wantZ = std::max(groundAt(a.padX, a.padY), ground) + std::min(s.cruiseHeight, std::max(s.liftHeight, dist * 0.25f));
        if (dist < 3.0f && std::sqrt(a.vx * a.vx + a.vy * a.vy) < 2.0f) {
            setPhase(a, AircraftPhase::Landing);
            return;
        }
        const float speed = std::min(s.cruiseSpeed, std::max(1.5f, dist * 0.32f));
        wantSpeed = speed;
        wantVx = dist > 0.01f ? dx / dist * speed : 0.0f;
        wantVy = dist > 0.01f ? dy / dist * speed : 0.0f;
        cruise = speed > s.hoverSpeed * 1.4f;
        wantYaw = dist > 15.0f ? std::atan2(dy, dx) : a.padYaw;
        return;
    }
    // Patrol: orbit the spot, or gun runs on an enemy near it.
    pickTarget(a, s);
    const Position* tp = a.target != kNoEntity && reg.valid(a.target) ? reg.try_get<Position>(a.target) : nullptr;
    cruise = true;
    if (tp == nullptr) {
        const float ox = a.x - a.cx;
        const float oy = a.y - a.cy;
        const float angle = std::atan2(oy, ox);
        const float r = std::max(10.0f, s.orbitRadius);
        // A point a little ahead round the circle (anticlockwise), pulled in or out to the radius.
        const float lead = angle + 0.45f;
        const float px = a.cx + std::cos(lead) * r;
        const float py = a.cy + std::sin(lead) * r;
        const float dx = px - a.x;
        const float dy = py - a.y;
        const float d = std::max(0.01f, std::sqrt(dx * dx + dy * dy));
        wantSpeed = s.cruiseSpeed * 0.7f;
        wantVx = dx / d * wantSpeed;
        wantVy = dy / d * wantSpeed;
        wantYaw = std::atan2(dy, dx);
        wantZ = std::max(groundAt(a.cx, a.cy), ground) + s.cruiseHeight;
        return;
    }
    const float tz = groundAt(tp->x, tp->y) + 1.0f;
    const float dx = tp->x - a.x;
    const float dy = tp->y - a.y;
    const float dist = std::max(0.01f, std::sqrt(dx * dx + dy * dy));
    const float nose = std::fabs(airAngleTo(a.yaw, std::atan2(dy, dx)));
    if (a.run == 0) {
        // Coming in: at the enemy, down to attack height, firing as the guns bear; past it (or too close), break away.
        wantSpeed = s.cruiseSpeed;
        wantVx = dx / dist * wantSpeed;
        wantVy = dy / dist * wantSpeed;
        wantYaw = std::atan2(dy, dx);
        wantZ = std::max(ground, tz) + s.attackHeight;
        if (dist < 22.0f || (dist < 45.0f && nose > airRad(80.0f))) {
            a.run = 1;
        }
    } else {
        // Breaking away: straight on and up, then round for the next run.
        wantSpeed = s.cruiseSpeed;
        const float hx = std::cos(a.yaw);
        const float hy = std::sin(a.yaw);
        wantVx = hx * wantSpeed;
        wantVy = hy * wantSpeed;
        wantYaw = a.yaw;
        wantZ = std::max(ground, tz) + s.cruiseHeight;
        if (dist > s.orbitRadius * 1.4f) {
            a.run = 0;
            a.rocketsLeft = s.rocketSalvo;
        }
    }
    aimTurret(a, s, tp->x, tp->y, tz);
    const bool bear = turretOn(a, s, tp->x, tp->y, tz) && dist < s.gunRange;
    a.firing = false;
    if (bear) {
        fireGun(a, s, tp->x, tp->y, tz, false);
    }
    if (a.run == 0 && a.rocketsLeft > 0 && dist < s.rocketRange && nose < airRad(s.rocketCone)) {
        fireGun(a, s, tp->x, tp->y, tz, true);
    }
}

void AircraftSystem::flyTowards(Aircraft& a, const AircraftSpec& s, float wantVx, float wantVy, float wantZ, float wantYaw,
                                bool cruise, float wantSpeed) {
    const float oldVx = a.vx;
    const float oldVy = a.vy;
    const float speed = std::sqrt(a.vx * a.vx + a.vy * a.vy);
    // A way wanted far off the nose: slow into the turn (the rings come up and it pivots) rather than flying a wide
    // circle at speed.
    if (std::hypot(wantVx, wantVy) > 0.1f && std::fabs(airAngleTo(a.yaw, std::atan2(wantVy, wantVx))) > airRad(70.0f)) {
        wantSpeed = std::min(wantSpeed, s.hoverSpeed);
        cruise = false;
    }
    // The fan rings tilt forward with speed (and come level to slow and hover).
    const float wantTilt = cruise ? std::clamp((std::max(wantSpeed, speed) - s.hoverSpeed * 0.5f) / std::max(1.0f, s.cruiseSpeed - s.hoverSpeed * 0.5f), 0.0f, 1.0f)
                                  : std::clamp((std::min(wantSpeed, speed) - s.hoverSpeed) / std::max(1.0f, s.cruiseSpeed), 0.0f, 1.0f);
    a.tilt = airApproach(a.tilt, wantTilt, s.tiltRate * kAirDt);
    const float top = s.hoverSpeed + (s.maxSpeed - s.hoverSpeed) * a.tilt;
    const float maxTurn = airRad(s.turnRate) * kAirDt;
    if (a.tilt > 0.5f && speed > s.hoverSpeed) {
        // Wing-borne: the way it flies is the way it points; it turns by banking, no faster than the bank allows.
        const float bankTurn = kAirG * std::tan(airRad(s.maxBank)) / std::max(speed, 1.0f) * kAirDt;
        const float wantDir = std::atan2(wantVy, wantVx);
        const float turn = std::clamp(airAngleTo(a.yaw, std::hypot(wantVx, wantVy) > 0.1f ? wantDir : a.yaw), -std::min(maxTurn, bankTurn),
                                      std::min(maxTurn, bankTurn));
        a.yaw += turn;
        const float newSpeed = airApproach(speed, std::min(top, std::max(wantSpeed, 0.0f)), s.accel * kAirDt);
        a.vx = std::cos(a.yaw) * newSpeed;
        a.vy = std::sin(a.yaw) * newSpeed;
        const float yawRate = turn / kAirDt;
        a.roll = airApproach(a.roll, std::clamp(airDeg(std::atan(newSpeed * yawRate / kAirG)), -s.maxBank, s.maxBank), 40.0f * kAirDt);
    } else {
        // Fan-borne: it moves any way, its nose turned on its own.
        float ax = wantVx - a.vx;
        float ay = wantVy - a.vy;
        const float al = std::sqrt(ax * ax + ay * ay);
        const float most = s.accel * kAirDt;
        if (al > most) {
            ax = ax / al * most;
            ay = ay / al * most;
        }
        a.vx += ax;
        a.vy += ay;
        const float v = std::sqrt(a.vx * a.vx + a.vy * a.vy);
        if (v > top) {
            a.vx = a.vx / v * top;
            a.vy = a.vy / v * top;
        }
        a.yaw += std::clamp(airAngleTo(a.yaw, wantYaw), -maxTurn, maxTurn);
    }
    a.yaw = std::fmod(a.yaw + 4.0f * kAirPi, 2.0f * kAirPi);
    // Height: climbs or sinks at its rate toward the height it wants, never into the ground or a roof.
    const float ground = clearanceGround(a);
    const float floorZ = ground + s.minClearance;
    const float target = std::clamp(wantZ, floorZ, ground + s.maxHeight);
    const float wantVz = std::clamp((target - a.z) * 1.2f, -s.climbRate, s.climbRate);
    a.vz = airApproach(a.vz, wantVz, s.climbRate * 1.5f * kAirDt);
    a.x += a.vx * kAirDt;
    a.y += a.vy * kAirDt;
    a.z += a.vz * kAirDt;
    if (a.z < floorZ) {
        a.z = airApproach(a.z, floorZ, 4.0f * kAirDt);  // a roof came under it: up and over
        a.vz = std::max(a.vz, 0.0f);
    }
    // Pitch and roll from what it is doing: nose down to speed up, banked into a turn or a sideways push.
    const float cy = std::cos(a.yaw);
    const float sy = std::sin(a.yaw);
    const float axw = (a.vx - oldVx) / kAirDt;
    const float ayw = (a.vy - oldVy) / kAirDt;
    const float along = axw * cy + ayw * sy;
    const float across = -axw * sy + ayw * cy;  // to the left
    a.pitch = airApproach(a.pitch, std::clamp(-airDeg(std::atan(along / kAirG)) * 1.6f, -18.0f, 14.0f), 30.0f * kAirDt);
    if (!(a.tilt > 0.5f && speed > s.hoverSpeed)) {
        a.roll = airApproach(a.roll, std::clamp(-airDeg(std::atan(across / kAirG)) * 1.6f, -s.maxBank, s.maxBank), 40.0f * kAirDt);
    }
}

void AircraftSystem::aimTurret(Aircraft& a, const AircraftSpec& s, float tx, float ty, float tz) {
    float mx = a.x;
    float my = a.y;
    float mz = a.z;
    if (s.muzzles.size() >= 3) {
        bodyPoint(a, s.muzzles[0], 0.0f, s.muzzles[2], mx, my, mz);
    }
    const float dx = tx - mx;
    const float dy = ty - my;
    const float flat = std::max(0.01f, std::sqrt(dx * dx + dy * dy));
    const float wantYaw = std::clamp(airAngleTo(a.yaw, std::atan2(dy, dx)), -airRad(s.turretYawMax), airRad(s.turretYawMax));
    const float wantPitch = std::clamp(std::atan2(tz - mz, flat) - airRad(a.pitch), airRad(s.gunPitchMin), airRad(s.gunPitchMax));
    const float rate = airRad(120.0f) * kAirDt;
    a.turretYaw = airApproach(a.turretYaw, wantYaw, rate);
    a.gunPitch = airApproach(a.gunPitch, wantPitch, rate);
}

bool AircraftSystem::turretOn(const Aircraft& a, const AircraftSpec& s, float tx, float ty, float tz) const {
    (void)s;
    const float dx = tx - a.x;
    const float dy = ty - a.y;
    const float flat = std::max(0.01f, std::sqrt(dx * dx + dy * dy));
    const float yawOff = std::fabs(airAngleTo(a.yaw + a.turretYaw, std::atan2(dy, dx)));
    const float pitchOff = std::fabs(std::atan2(tz - a.z, flat) - airRad(a.pitch) - a.gunPitch);
    return yawOff < airRad(6.0f) && pitchOff < airRad(8.0f);
}

void AircraftSystem::fireGun(Aircraft& a, const AircraftSpec& s, float tx, float ty, float tz, bool rockets) {
    const std::vector<float>& muzzles = rockets ? s.rocketMuzzles : s.muzzles;
    const DefId weapon = rockets ? s.rocket : s.gun;
    if (!weapon.valid() || muzzles.size() < 3) {
        return;
    }
    if (rockets) {
        if (a.rocketCooldown > 0 || a.rocketsLeft <= 0) {
            return;
        }
        a.rocketCooldown = s.rocketEvery;
        --a.rocketsLeft;
    } else {
        if (a.gunCooldown > 0) {
            return;
        }
        if (a.burstLeft <= 0) {
            a.burstLeft = s.gunBurst;
        }
        --a.burstLeft;
        a.gunCooldown = a.burstLeft > 0 ? s.gunEvery : s.gunEvery + s.gunRest;
        a.firing = true;
    }
    const size_t n = muzzles.size() / 3;
    const size_t m = static_cast<size_t>(a.muzzleNext) % n;
    ++a.muzzleNext;
    float ox = 0.0f;
    float oy = 0.0f;
    float oz = 0.0f;
    bodyPoint(a, muzzles[m * 3], muzzles[m * 3 + 1], muzzles[m * 3 + 2], ox, oy, oz);
    // The gun shoots along the turret: at the point that far along its aim (the turret lags a moving target).
    float aimX = tx;
    float aimY = ty;
    float aimZ = tz;
    if (!rockets) {
        const float dist = std::sqrt((tx - ox) * (tx - ox) + (ty - oy) * (ty - oy) + (tz - oz) * (tz - oz));
        const float yaw = a.yaw + a.turretYaw;
        const float pitch = airRad(a.pitch) + a.gunPitch;
        aimX = ox + std::cos(yaw) * std::cos(pitch) * dist;
        aimY = oy + std::sin(yaw) * std::cos(pitch) * dist;
        aimZ = oz + std::sin(pitch) * dist;
    }
    const CellPos cell{static_cast<int>(std::floor(ox)), static_cast<int>(std::floor(oy)), 0};
    const Entity launcher = a.rider;
    if (combat_.fireFrom(launcher, weapon, ox, oy, oz, 0, cell, aimX, aimY, aimZ, rockets ? s.gunSpread * 0.5f : s.gunSpread, rng_) != kNoEntity) {
        ++a.shotsFired;
        ++shots_;
    }
}

void AircraftSystem::riderAim(const Aircraft& a, float& dx, float& dy, float& dz) {
    // Along the nose, turned by the turret (a ground gun's; a riding drone's turret stays straight ahead).
    const float p = airRad(a.aimPitch);
    const float yaw = a.yaw + a.turretYaw;
    dx = std::cos(yaw) * std::cos(p);
    dy = std::sin(yaw) * std::cos(p);
    dz = std::sin(p);
}

float AircraftSystem::riderSpread(const AircraftSpec& s, float heat) {
    return s.gunSpread + (std::max(s.gunSpreadMax, s.gunSpread) - s.gunSpread) * std::clamp(heat, 0.0f, 1.0f);
}

void AircraftSystem::riderGun(Aircraft& a, const AircraftSpec& s, bool trigger) {
    // A minigun on the nose (sneed 2026-12-03): winds up while the trigger is held, then a steady stream along the aim,
    // spreading as it heats; let go, it winds down and cools.
    a.spinUp = trigger ? std::min(a.spinUp + 1, s.spinUpSteps) : std::max(0, a.spinUp - 2);
    if (!trigger || a.spinUp < s.spinUpSteps || !s.gun.valid() || s.muzzles.size() < 3) {
        a.heat = std::max(0.0f, a.heat - s.coolPerStep);
        return;
    }
    if (a.gunCooldown > 0) {
        a.heat = std::max(0.0f, a.heat - s.coolPerStep * 0.25f);
        return;
    }
    a.gunCooldown = std::max(1, s.gunEvery);
    a.firing = true;
    const size_t n = s.muzzles.size() / 3;
    const size_t m = static_cast<size_t>(a.muzzleNext) % n;
    ++a.muzzleNext;
    float ox = 0.0f;
    float oy = 0.0f;
    float oz = 0.0f;
    bodyPoint(a, s.muzzles[m * 3], s.muzzles[m * 3 + 1], s.muzzles[m * 3 + 2], ox, oy, oz);
    float dx = 0.0f;
    float dy = 0.0f;
    float dz = 0.0f;
    riderAim(a, dx, dy, dz);
    // Aimed from the machine's middle so both muzzles converge on the crosshair's line at range.
    const float range = std::max(5.0f, s.gunRange);
    const float tx = a.x + dx * range;
    const float ty = a.y + dy * range;
    const float tz = a.z + dz * range;
    const CellPos cell{static_cast<int>(std::floor(ox)), static_cast<int>(std::floor(oy)), 0};
    if (combat_.fireFrom(a.rider, s.gun, ox, oy, oz, 0, cell, tx, ty, tz, riderSpread(s, a.heat), rng_) != kNoEntity) {
        ++a.shotsFired;
        ++shots_;
    }
    a.heat = std::min(1.0f, a.heat + s.heatPerShot);
}

void AircraftSystem::crash(Aircraft& a) {
    if (a.phase == AircraftPhase::Crashing || a.phase == AircraftPhase::Wreck) {
        return;
    }
    const AircraftSpec* gs = spec(a.def);
    if (gs != nullptr && gs->ground) {
        // A ground vehicle shot to pieces: the rider is thrown, the fuel goes up, the wreck stays where it is. A warsuit
        // blows its back open and throws its pilot out behind it.
        if (a.rider != kNoEntity) {
            if (gs->suit.valid) {
                ejectPilot(a, *gs);
            } else {
                throwRiderOff(a, std::sqrt(a.vx * a.vx + a.vy * a.vy));
            }
        }
        a.act = SuitAct::None;
        a.actLeft = 0;
        a.vx = a.vy = a.vz = 0.0f;
        a.spin = 0.0f;
        a.firing = false;
        if (gs->crashBlastRadius > 0.0f && gs->crashBlastType.valid()) {
            Explosion ex;
            ex.x = a.x;
            ex.y = a.y;
            ex.z = a.z + 0.5f;
            ex.level = 0;
            ex.radius = gs->crashBlastRadius;
            ex.damage = gs->crashBlastDamage;
            ex.damageType = gs->crashBlastType;
            ex.penetration = 0.1f;
            ex.seed = splitMix64(static_cast<uint64_t>(now_) * 0x9E3779B97F4A7C15ULL ^ a.id);
            combat_.explode(ex);
        }
        setPhase(a, AircraftPhase::Wreck);
        return;
    }
    if (a.rider != kNoEntity) {
        letRiderOff(a);  // thrown clear as it goes down
    }
    a.target = kNoEntity;
    a.firing = false;
    a.spinRoll = (rng_.unit() < 0.5f ? -1.0f : 1.0f) * (90.0f + 120.0f * rng_.unit());
    setPhase(a, AircraftPhase::Crashing);
}

void AircraftSystem::step(int64_t now) {
    now_ = now;
    std::vector<uint32_t> gone;
    for (Aircraft& a : aircraft_) {
        const AircraftSpec* sp = spec(a.def);
        if (sp == nullptr) {
            gone.push_back(a.id);
            continue;
        }
        const AircraftSpec& s = *sp;
        a.gunCooldown = std::max(0, a.gunCooldown - 1);
        a.rocketCooldown = std::max(0, a.rocketCooldown - 1);
        a.firing = false;
        // A rider who is knocked out, killed or gone falls off.
        if (a.rider != kNoEntity && (!things_.registry().valid(a.rider) || (canRide_ && !canRide_(a.rider)))) {
            letRiderOff(a);
            if (a.phase == AircraftPhase::Flying || a.phase == AircraftPhase::Lifting) {
                a.padX = a.x;
                a.padY = a.y;
                a.padYaw = a.yaw;
                setPhase(a, AircraftPhase::Landing);
            }
        }
        const float since = static_cast<float>(now - a.phaseStep) * kAirDt;
        const float ground = groundAt(a.x, a.y);
        if (s.ground && a.phase != AircraftPhase::Wreck) {
            drive(a, s, now);
            if (a.rider != kNoEntity && things_.registry().valid(a.rider)) {
                if (Position* pos = things_.registry().try_get<Position>(a.rider)) {
                    pos->x = a.x;
                    pos->y = a.y;
                }
            }
            continue;
        }
        switch (a.phase) {
            case AircraftPhase::Parked:
                a.spin = airApproach(a.spin, 0.0f, kAirDt / std::max(0.1f, s.spoolDownSeconds));
                a.vx = a.vy = a.vz = 0.0f;
                a.z = ground;
                a.pitch = airApproach(a.pitch, 0.0f, 20.0f * kAirDt);
                a.roll = airApproach(a.roll, 0.0f, 20.0f * kAirDt);
                a.tilt = airApproach(a.tilt, 0.0f, s.tiltRate * kAirDt);
                a.turretYaw = airApproach(a.turretYaw, 0.0f, airRad(60.0f) * kAirDt);
                a.gunPitch = airApproach(a.gunPitch, 0.0f, airRad(60.0f) * kAirDt);
                break;
            case AircraftPhase::Spooling:
                a.spin = airApproach(a.spin, 1.0f, kAirDt / std::max(0.1f, s.spoolSeconds));
                a.z = ground;
                if (a.spin >= 1.0f && since >= s.spoolSeconds) {
                    setPhase(a, AircraftPhase::Lifting);
                }
                break;
            case AircraftPhase::Lifting: {
                // Straight up off the pad, gear coming up once clear.
                a.spin = 1.0f;
                const float up = a.rider != kNoEntity ? std::min(s.liftHeight, 1.8f) : s.liftHeight;
                a.vz = airApproach(a.vz, std::min(s.climbRate, std::max(0.6f, (ground + up - a.z) * 1.2f)), s.climbRate * kAirDt);
                a.z += a.vz * kAirDt;
                a.vx = airApproach(a.vx, 0.0f, s.accel * kAirDt);
                a.vy = airApproach(a.vy, 0.0f, s.accel * kAirDt);
                a.x += a.vx * kAirDt;
                a.y += a.vy * kAirDt;
                if (a.z - ground > s.gearUpHeight) {
                    a.gear = airApproach(a.gear, 0.0f, kAirDt / std::max(0.1f, s.gearSeconds));
                }
                if (a.z >= ground + up - 0.2f) {
                    setPhase(a, AircraftPhase::Flying);
                }
                break;
            }
            case AircraftPhase::Flying: {
                a.spin = 1.0f;
                const float h = a.z - clearanceGround(a);
                a.gear = airApproach(a.gear, h > s.gearUpHeight ? 0.0f : 1.0f, kAirDt / std::max(0.1f, s.gearSeconds));
                if (a.order == AircraftOrder::Depart) {
                    // Off on a trip: away along its way at cruise height and speed, the rider's hands off.
                    const float wantSpeed = s.cruiseSpeed;
                    flyTowards(a, s, a.cx * wantSpeed, a.cy * wantSpeed, clearanceGround(a) + s.cruiseHeight, std::atan2(a.cy, a.cx), true,
                               wantSpeed);
                    a.turretYaw = airApproach(a.turretYaw, 0.0f, airRad(240.0f) * kAirDt);
                } else if (a.rider != kNoEntity) {
                    // The rider's hands: the way and the throttle, up and down, the turret on the aim.
                    const bool fresh = a.input.step >= 0 && now - a.input.step <= kAirInputSteps;
                    const float fx = fresh ? a.input.fx : 0.0f;
                    const float fy = fresh ? a.input.fy : 0.0f;
                    const float top = fresh && a.input.boost && s.boostSpeed > 0.0f ? s.boostSpeed : s.maxSpeed;
                    const float wantVx = fx * top;
                    const float wantVy = fy * top;
                    const float upIn = fresh ? a.input.up : 0.0f;
                    // Holds its height over the ground; up and down move that.
                    const float wantZ = a.z + upIn * s.climbRate * 0.6f;
                    // The heading stays where it was (sneed 2026-12-03: "mouse doesn't turn it when I ride") unless right
                    // mouse steers it: then the nose turns and pitches the way the rider looks, and let go it levels out
                    // as a quadcopter does, keeping the heading.
                    const bool steer = fresh && a.input.steer;
                    const float wantYaw = steer ? a.input.steerYaw : a.yaw;
                    const float wantAimPitch = steer ? std::clamp(a.input.steerPitch, s.gunPitchMin, s.gunPitchMax) : 0.0f;
                    a.aimPitch = airApproach(a.aimPitch, wantAimPitch, (steer ? 90.0f : 45.0f) * kAirDt);
                    flyTowards(a, s, wantVx, wantVy, upIn == 0.0f ? std::max(a.z, clearanceGround(a) + s.minClearance) : wantZ, wantYaw, false,
                               std::sqrt(wantVx * wantVx + wantVy * wantVy));
                    // The body tips with the aim (a third of it; the gun's mount takes the rest) on top of the tilt
                    // its speeding up gives; the gun points along the aim exactly.
                    a.pitch = std::clamp(a.pitch + a.aimPitch * 0.35f, -40.0f, 30.0f);
                    a.turretYaw = airApproach(a.turretYaw, 0.0f, airRad(240.0f) * kAirDt);
                    a.gunPitch = airRad(a.aimPitch - a.pitch);
                    riderGun(a, s, fresh && a.input.fire);
                } else {
                    float wantVx = 0.0f;
                    float wantVy = 0.0f;
                    float wantZ = a.z;
                    float wantYaw = a.yaw;
                    float wantSpeed = 0.0f;
                    bool cruise = false;
                    if (s.rideable && a.order != AircraftOrder::Patrol && a.order != AircraftOrder::Return) {
                        a.padX = a.x;  // an empty riding drone sets down where it is
                        a.padY = a.y;
                        a.padYaw = a.yaw;
                        setPhase(a, AircraftPhase::Landing);
                        break;
                    }
                    autopilot(a, s, wantVx, wantVy, wantZ, wantYaw, cruise, wantSpeed);
                    if (a.phase != AircraftPhase::Flying) {
                        break;
                    }
                    flyTowards(a, s, wantVx, wantVy, wantZ, wantYaw, cruise, wantSpeed);
                }
                break;
            }
            case AircraftPhase::Landing: {
                // Over the pad: the last of the speed off, nose round, gear down, straight down slowing near the ground.
                a.spin = 1.0f;
                const float dx = a.padX - a.x;
                const float dy = a.padY - a.y;
                a.vx = airApproach(a.vx, std::clamp(dx * 0.8f, -3.0f, 3.0f), s.accel * kAirDt);
                a.vy = airApproach(a.vy, std::clamp(dy * 0.8f, -3.0f, 3.0f), s.accel * kAirDt);
                a.x += a.vx * kAirDt;
                a.y += a.vy * kAirDt;
                a.yaw += std::clamp(airAngleTo(a.yaw, a.padYaw), -airRad(s.turnRate) * kAirDt, airRad(s.turnRate) * kAirDt);
                a.tilt = airApproach(a.tilt, 0.0f, s.tiltRate * 2.0f * kAirDt);
                a.pitch = airApproach(a.pitch, 0.0f, 15.0f * kAirDt);
                a.roll = airApproach(a.roll, 0.0f, 15.0f * kAirDt);
                const float hNow = a.z - groundAt(a.x, a.y);
                if (hNow < 12.0f) {
                    a.gear = airApproach(a.gear, 1.0f, kAirDt / std::max(0.1f, s.gearSeconds));
                }
                const float sink = hNow > 6.0f ? s.landSpeed * 1.6f : std::max(0.5f, s.landSpeed * hNow / 6.0f);
                a.vz = airApproach(a.vz, -sink, s.climbRate * kAirDt);
                a.z += a.vz * kAirDt;
                const float g = groundAt(a.x, a.y);
                if (a.z <= g + 0.02f) {
                    a.z = g;
                    a.vx = a.vy = a.vz = 0.0f;
                    a.gear = 1.0f;
                    if (a.rider != kNoEntity && a.input.step >= 0 && now - a.input.step <= kAirInputSteps &&
                        (a.input.up > 0.2f || a.input.fx * a.input.fx + a.input.fy * a.input.fy > 0.04f)) {
                        setPhase(a, AircraftPhase::Lifting);  // a rider still at the controls lifts off again
                        break;
                    }
                    if (a.rider != kNoEntity) {
                        letRiderOff(a);
                    }
                    a.order = AircraftOrder::Hold;
                    setPhase(a, AircraftPhase::Settling);
                }
                break;
            }
            case AircraftPhase::Settling:
                a.spin = airApproach(a.spin, 0.0f, kAirDt / std::max(0.1f, s.spoolDownSeconds));
                a.z = ground;
                if (a.spin <= 0.0f) {
                    setPhase(a, AircraftPhase::Parked);
                }
                break;
            case AircraftPhase::Crashing: {
                // Lift gone: it falls, rolling over, carrying on along its way, until it hits the ground.
                a.spin = airApproach(a.spin, 0.25f, 0.5f * kAirDt);
                a.vz -= kAirG * 0.8f * kAirDt;
                a.vx *= 0.995f;
                a.vy *= 0.995f;
                a.x += a.vx * kAirDt;
                a.y += a.vy * kAirDt;
                a.z += a.vz * kAirDt;
                a.roll = std::fmod(a.roll + a.spinRoll * kAirDt, 360.0f);
                a.pitch = airApproach(a.pitch, -25.0f, 12.0f * kAirDt);
                a.yaw += airRad(a.spinRoll * 0.3f) * kAirDt;
                const float g = clearanceGround(a);
                if (a.z <= g) {
                    a.z = g;
                    a.vx = a.vy = a.vz = 0.0f;
                    a.spin = 0.0f;
                    a.roll = a.roll > 90.0f || a.roll < -90.0f ? 180.0f : (a.roll >= 0.0f ? 20.0f : -20.0f);
                    a.pitch = -6.0f;
                    if (s.crashBlastRadius > 0.0f && s.crashBlastType.valid()) {
                        Explosion ex;
                        ex.x = a.x;
                        ex.y = a.y;
                        ex.z = a.z + 0.5f;
                        ex.level = 0;
                        ex.radius = s.crashBlastRadius;
                        ex.damage = s.crashBlastDamage;
                        ex.damageType = s.crashBlastType;
                        ex.penetration = 0.2f;
                        ex.seed = splitMix64(static_cast<uint64_t>(now) * 0x9E3779B97F4A7C15ULL ^ a.id);
                        combat_.explode(ex);
                    }
                    setPhase(a, AircraftPhase::Wreck);
                }
                break;
            }
            case AircraftPhase::Overturned:
                break;  // only ground vehicles turn over (drive)
            case AircraftPhase::Wreck:
                if (s.wreckSeconds > 0 && since >= static_cast<float>(s.wreckSeconds)) {
                    gone.push_back(a.id);
                }
                break;
        }
        // The rider sits on the seat wherever the machine goes.
        if (a.rider != kNoEntity && things_.registry().valid(a.rider)) {
            if (Position* pos = things_.registry().try_get<Position>(a.rider)) {
                pos->x = a.x;
                pos->y = a.y;
            }
        }
    }
    for (const uint32_t id : gone) {
        remove(id);
    }
}

// ---- Driving (ground vehicles) ------------------------------------------------------------------

void AircraftSystem::throwRiderOff(Aircraft& a, float speed) {
    const Entity rider = a.rider;
    a.rider = kNoEntity;
    a.input = AircraftInput{};
    if (rider == kNoEntity) {
        return;
    }
    // Flung out the way the vehicle tips (its roll side) and on along its travel.
    const float side = a.spinRoll >= 0.0f ? -1.0f : 1.0f;  // rolling right-side-down throws to the right
    const float lx = -std::sin(a.yaw) * side;
    const float ly = std::cos(a.yaw) * side;
    const float fx = std::cos(a.yaw);
    const float fy = std::sin(a.yaw);
    const float carry = std::min(2.5f, speed * 0.25f);
    const float x = a.x + lx * 1.5f + fx * carry;
    const float y = a.y + ly * 1.5f + fy * carry;
    if (throwRider_) {
        throwRider_(rider, x, y, a.x, a.y, speed);
    } else if (dropRider_) {
        dropRider_(rider, x, y);
    }
}

void AircraftSystem::overturn(Aircraft& a, float side) {
    // Tips over onto its side and roof, throwing the rider off that way.
    a.spinRoll = (side >= 0.0f ? 1.0f : -1.0f) * 420.0f;
    const float speed = std::sqrt(a.vx * a.vx + a.vy * a.vy);
    ++rollovers_;
    throwRiderOff(a, speed);
    a.spin = 0.0f;
    setPhase(a, AircraftPhase::Overturned);
}

void AircraftSystem::drive(Aircraft& a, const AircraftSpec& s, int64_t now) {
    const float cy = std::cos(a.yaw);
    const float sy = std::sin(a.yaw);
    float speed = a.vx * cy + a.vy * sy;  // along the nose; negative reversing
    const float g0 = groundAt(a.x, a.y);
    if (a.phase == AircraftPhase::Overturned) {
        // Rolls over onto its roof and scrapes to a stop.
        if (a.spinRoll != 0.0f) {
            a.roll += a.spinRoll * kAirDt;
            if (std::fabs(a.roll) >= 180.0f) {
                a.roll = a.roll > 0.0f ? 180.0f : -180.0f;
                a.spinRoll = a.spinRoll > 0.0f ? 0.001f : -0.001f;  // keeps the side it went over for the thrown rider
            }
        }
        speed = airApproach(speed, 0.0f, 7.0f * kAirDt);
        a.x += cy * speed * kAirDt;
        a.y += sy * speed * kAirDt;
        a.vx = cy * speed;
        a.vy = sy * speed;
        a.z = groundAt(a.x, a.y);
        a.pitch = airApproach(a.pitch, 0.0f, 30.0f * kAirDt);
        a.steer = airApproach(a.steer, 0.0f, 2.0f * kAirDt);
        a.spin = 0.0f;
        return;
    }
    // The rider's hands, if fresh.
    const bool fresh = a.rider != kNoEntity && a.input.step >= 0 && now - a.input.step <= kAirInputSteps;
    if (s.walker) {
        walk(a, s, fresh, speed);
        return;
    }
    const float fx = fresh ? a.input.fx : 0.0f;
    const float fy = fresh ? a.input.fy : 0.0f;
    const float throttle = std::min(1.0f, std::sqrt(fx * fx + fy * fy));
    const float maxSteer = airRad(s.maxSteer);
    float wantSpeed = 0.0f;
    float wantSteer = 0.0f;
    if (throttle > 0.1f) {
        const float wantYaw = std::atan2(fy, fx);
        const float off = airAngleTo(a.yaw, wantYaw);
        if (std::fabs(off) > airRad(120.0f) && speed < 2.0f) {
            // The way wanted is behind: back up on full lock, swinging the nose round toward it (a three-point turn),
            // until it is within 120 degrees and it can drive off forward. Dead behind, it swings left.
            wantSpeed = -throttle * s.reverseSpeed;
            const float backCap = std::min(maxSteer, std::atan(0.7f * s.rollG * kAirG * s.wheelBase / std::max(1.0f, speed * speed)));
            wantSteer = off >= 0.0f ? -backCap : backCap;
        } else {
            const float top = a.input.boost && s.boostSpeed > 0.0f ? s.boostSpeed : s.maxSpeed;
            wantSpeed = throttle * top;
            // A rider eases the bars at speed: a gentle line stays well inside what tips it, but yanking it round
            // (the way wanted more than 60 degrees off) at speed asks for more than the wheels can take: it rolls.
            // Only already going fast does that tip it; turning hard from slow, it keeps slow (a car's U-turn) until the
            // way wanted is ahead again.
            const bool sharp = std::fabs(off) > airRad(60.0f);
            const bool yank = sharp && speed > top * 0.5f;
            const float capG = (yank ? 1.15f : 0.7f) * s.rollG;
            const float v2 = std::max(1.0f, speed * speed);
            const float steerCap = std::min(maxSteer, std::atan(capG * kAirG * s.wheelBase / v2));
            wantSteer = std::clamp(off * 1.5f, -steerCap, steerCap);
            if (yank) {
                wantSpeed = std::min(wantSpeed, top * 0.6f);
            } else if (sharp) {
                // The fastest it takes full lock without leaning past 0.7 of what tips it.
                const float safe = std::sqrt(0.7f * s.rollG * kAirG * s.wheelBase / std::max(0.05f, std::tan(maxSteer)));
                wantSpeed = std::min(wantSpeed, safe);
            }
        }
    }
    a.steer = airApproach(a.steer, wantSteer, airRad(140.0f) * kAirDt);
    const bool speeding = (wantSpeed > 0.0f && speed >= 0.0f && wantSpeed > speed) || (wantSpeed < 0.0f && speed <= 0.0f && wantSpeed < speed);
    speed = airApproach(speed, wantSpeed, (speeding ? s.accel : s.brake) * kAirDt);
    // A car's turn: how fast the nose swings is the speed over the wheelbase times tan of the steer.
    const float yawRate = speed / s.wheelBase * std::tan(a.steer);
    a.yaw += yawRate * kAirDt;
    if (a.yaw > kAirPi) {
        a.yaw -= 2.0f * kAirPi;
    } else if (a.yaw < -kAirPi) {
        a.yaw += 2.0f * kAirPi;
    }
    const float ny = std::cos(a.yaw);
    const float nyy = std::sin(a.yaw);
    // The ground's slope under it: across (left higher than right tips it right) and along (pitch).
    const float half = s.wheelBase * 0.5f;
    const float leftX = -nyy;
    const float leftY = ny;
    const float gl = groundAt(a.x + leftX * 0.55f, a.y + leftY * 0.55f);
    const float gr = groundAt(a.x - leftX * 0.55f, a.y - leftY * 0.55f);
    const float gf = groundAt(a.x + ny * half, a.y + nyy * half);
    const float gb = groundAt(a.x - ny * half, a.y - nyy * half);
    // A wall's top or a rock in front is not a slope: only rises it could climb count.
    const float across = std::clamp(gl - gr, -0.6f, 0.6f);
    const float along = std::clamp(gf - gb, -0.8f, 0.8f);
    const float sideSlope = std::atan2(across, 1.1f);
    // Sideways force on it, in g, toward its right: thrown outward in a turn, pulled down the slope.
    const float rightG = speed * yawRate / kAirG + std::sin(sideSlope);
    if (std::fabs(rightG) > s.rollG) {
        a.vx = ny * speed;
        a.vy = nyy * speed;
        overturn(a, rightG);
        return;
    }
    if (s.lean) {
        // A two-wheeler leans into the turn (the bike's own lean balances the sideways pull: atan of it), and on its
        // stand when parked with nobody on it.
        const bool parked = a.rider == kNoEntity && std::fabs(speed) < 0.3f;
        const float wantRoll = parked ? s.parkRoll : std::clamp(-airDeg(std::atan(speed * yawRate / kAirG)), -s.maxLean, s.maxLean);
        a.roll = airApproach(a.roll, wantRoll, (parked ? 25.0f : 90.0f) * kAirDt);
    } else {
        a.roll = airApproach(a.roll, std::clamp(rightG * 14.0f + airDeg(sideSlope), -30.0f, 30.0f), 60.0f * kAirDt);
    }
    a.pitch = airApproach(a.pitch, airDeg(std::atan2(along, s.wheelBase)), 60.0f * kAirDt);
    // Moving on: a step too high stops it like a wall; a hard hit hurts it and throws the rider.
    const float nx = a.x + ny * speed * kAirDt;
    const float nyp = a.y + nyy * speed * kAirDt;
    const float ahead = speed >= 0.0f ? 1.0f : -1.0f;
    const float gAhead = groundAt(nx + ny * ahead * half, nyp + nyy * ahead * half);
    const bool offMap = boundW_ > 0.0f && (nx < 1.0f || nyp < 1.0f || nx > boundW_ - 1.0f || nyp > boundH_ - 1.0f);
    if (offMap) {
        speed = 0.0f;  // the map's edge stops it, gently
    } else if (gAhead - g0 > s.stepUp) {
        const float hit = std::fabs(speed);
        if (hit > s.crashSpeed) {
            damage(a.id, (hit - s.crashSpeed) * 12.0f, kNoEntity);
            if (a.rider != kNoEntity) {
                a.spinRoll = 0.001f;
                throwRiderOff(a, hit);
            }
        }
        speed = 0.0f;
    } else {
        a.x = nx;
        a.y = nyp;
    }
    a.z = groundAt(a.x, a.y);
    a.vx = ny * speed;
    a.vy = nyy * speed;
    a.vz = 0.0f;
    a.wheel = std::fmod(a.wheel + speed * kAirDt / s.wheelRadius, 2.0f * kAirPi);
    // The engine: idling with a rider on, revving with the throttle, off without one.
    a.spin = airApproach(a.spin, a.rider != kNoEntity ? 0.25f + 0.75f * throttle : 0.0f, 2.0f * kAirDt);
    groundTurret(a, s, fresh);
    if (a.rider == kNoEntity && a.phase == AircraftPhase::Flying) {
        setPhase(a, AircraftPhase::Parked);
    }
}

void AircraftSystem::groundTurret(Aircraft& a, const AircraftSpec& s, bool fresh) {
    if (!s.groundGun) {
        return;
    }
    // The turret follows the rider's look; the gun rises with it; the trigger fires along that line.
    const float lookYaw = fresh ? std::clamp(airAngleTo(a.yaw, a.input.steerYaw), -airRad(s.turretYawMax), airRad(s.turretYawMax)) : 0.0f;
    const float lookPitch = fresh ? std::clamp(a.input.steerPitch, s.gunPitchMin, s.gunPitchMax) : 0.0f;
    a.turretYaw = airApproach(a.turretYaw, lookYaw, airRad(120.0f) * kAirDt);
    a.aimPitch = airApproach(a.aimPitch, lookPitch, 60.0f * kAirDt);
    a.gunPitch = airRad(a.aimPitch - a.pitch);
    riderGun(a, s, fresh && a.input.fire);
}

// A walker's legs (the Goliath): turns on the spot toward the way wanted, walks once it faces it, never tips over.
void AircraftSystem::walk(Aircraft& a, const AircraftSpec& s, bool fresh, float speed) {
    // A warsuit stands still while its pilot climbs in or out, roots itself for a heavy blow, a charge or a shot and
    // slows for a light blow or a reload.
    const bool boarding = s.suit.valid && a.boardKind != SuitBoard::None;
    const bool rooted = s.suit.valid && (a.act == SuitAct::Heavy || a.act == SuitAct::Charge || a.act == SuitAct::Shot);
    const float actSlow = s.suit.valid && (a.act == SuitAct::Light || a.act == SuitAct::Reload) ? 0.35f : 1.0f;
    const float fx = fresh && !boarding && !rooted ? a.input.fx : 0.0f;
    const float fy = fresh && !boarding && !rooted ? a.input.fy : 0.0f;
    const float throttle = std::min(1.0f, std::sqrt(fx * fx + fy * fy)) * actSlow;
    const float most = airRad(s.turnRate);
    float wantSpeed = 0.0f;
    float wantTurn = 0.0f;
    if (throttle > 0.1f) {
        const float off = airAngleTo(a.yaw, std::atan2(fy, fx));
        wantTurn = std::clamp(off * 2.0f, -most, most);
        // Full stride facing the way, none 60 degrees or more off it (it turns on the spot first).
        const float facing = std::cos(off);
        const float top = a.input.boost && s.boostSpeed > 0.0f ? s.boostSpeed : s.maxSpeed;
        wantSpeed = facing > 0.5f ? throttle * top * (facing - 0.5f) * 2.0f : 0.0f;
    } else if (fresh && !boarding && (s.groundGun || s.suit.valid) && a.input.steer) {
        // Standing, looking past where the guns turn: the body turns after the look.
        const float off = airAngleTo(a.yaw, a.input.steerYaw);
        const float reach = airRad(s.turretYawMax) * 0.8f;
        if (std::fabs(off) > reach) {
            wantTurn = std::clamp((off - (off > 0.0f ? reach : -reach)) * 2.0f, -most, most);
        }
    }
    a.steer = airApproach(a.steer, wantTurn, most * 2.0f * kAirDt);
    speed = airApproach(speed, wantSpeed, (wantSpeed > speed ? s.accel : s.brake) * kAirDt);
    a.yaw += a.steer * kAirDt;
    if (a.yaw > kAirPi) {
        a.yaw -= 2.0f * kAirPi;
    } else if (a.yaw < -kAirPi) {
        a.yaw += 2.0f * kAirPi;
    }
    const float cy = std::cos(a.yaw);
    const float sy = std::sin(a.yaw);
    // Its legs keep it level; the body leans a little with the slope along it.
    const float half = s.wheelBase * 0.5f;
    const float along = std::clamp(groundAt(a.x + cy * half, a.y + sy * half) - groundAt(a.x - cy * half, a.y - sy * half), -0.8f, 0.8f);
    a.roll = airApproach(a.roll, 0.0f, 30.0f * kAirDt);
    a.pitch = airApproach(a.pitch, 0.5f * airDeg(std::atan2(along, s.wheelBase)), 30.0f * kAirDt);
    const float g0 = groundAt(a.x, a.y);
    const float nx = a.x + cy * speed * kAirDt;
    const float ny = a.y + sy * speed * kAirDt;
    const float ahead = speed >= 0.0f ? 1.0f : -1.0f;
    const float gAhead = groundAt(nx + cy * ahead * half, ny + sy * ahead * half);
    const bool offMap = boundW_ > 0.0f && (nx < 1.0f || ny < 1.0f || nx > boundW_ - 1.0f || ny > boundH_ - 1.0f);
    if (offMap || gAhead - g0 > s.stepUp) {
        speed = 0.0f;  // a wall or a cliff stops its stride; it doesn't crash into it
    } else {
        a.x = nx;
        a.y = ny;
    }
    a.z = groundAt(a.x, a.y);
    a.vx = cy * speed;
    a.vy = sy * speed;
    a.vz = 0.0f;
    a.wheel = std::fmod(a.wheel + speed * kAirDt / s.wheelRadius, 2.0f * kAirPi);
    a.spin = airApproach(a.spin, a.rider != kNoEntity ? 0.25f + 0.75f * throttle : 0.0f, 2.0f * kAirDt);
    if (s.suit.valid) {
        suitStep(a, s, fresh);
    } else {
        groundTurret(a, s, fresh);
    }
    if (a.rider == kNoEntity && a.phase == AircraftPhase::Flying) {
        setPhase(a, AircraftPhase::Parked);
    }
}

// ---- Warsuits (the Vanguard) --------------------------------------------------------------------

void AircraftSystem::suitStep(Aircraft& a, const AircraftSpec& s, bool fresh) {
    const SuitWeapon& w = s.suit.weapon;
    constexpr float kRate = static_cast<float>(kStepsPerRealSecondAt1x);
    // The pilot getting in or out.
    if (a.boardKind != SuitBoard::None) {
        a.boardLeft = std::max(0, a.boardLeft - 1);
        if (a.boardLeft == 0) {
            if (a.boardKind == SuitBoard::Exit) {
                letRiderOff(a);
            }
            a.boardKind = SuitBoard::None;
        }
        a.lastFire = a.lastHeavy = false;
        return;
    }
    // The torso turns with the pilot's look (up to turretYawMax either side); the arms raise the aim.
    const float lookYaw = fresh ? std::clamp(airAngleTo(a.yaw, a.input.steerYaw), -airRad(s.turretYawMax), airRad(s.turretYawMax)) : 0.0f;
    const float lookPitch = fresh ? std::clamp(a.input.steerPitch, s.gunPitchMin, s.gunPitchMax) : 0.0f;
    a.turretYaw = airApproach(a.turretYaw, lookYaw, airRad(90.0f) * kAirDt);
    a.aimPitch = airApproach(a.aimPitch, lookPitch, 60.0f * kAirDt);
    a.gunPitch = airRad(a.aimPitch - a.pitch);
    const bool fire = fresh && a.rider != kNoEntity && a.input.fire;
    const bool heavy = fresh && a.rider != kNoEntity && a.input.heavy;
    const bool reload = fresh && a.rider != kNoEntity && a.input.reload;
    const bool firePressed = fire && !a.lastFire;
    const bool heavyPressed = heavy && !a.lastHeavy;
    a.lastFire = fire;
    a.lastHeavy = heavy;
    a.comboLeft = std::max(0, a.comboLeft - 1);
    // The act under way.
    if (a.act != SuitAct::None) {
        --a.actLeft;
        const int done = a.actSteps - a.actLeft;
        if (a.act == SuitAct::Light || a.act == SuitAct::Heavy) {
            const bool isHeavy = a.act == SuitAct::Heavy;
            const float impact = isHeavy ? w.heavyImpact : w.lightImpact[std::clamp(a.combo, 0, 2)];
            if (!a.struck && done >= static_cast<int>(std::lround(impact * kRate))) {
                a.struck = true;
                suitBlow(a, s, isHeavy);
            }
        } else if (a.act == SuitAct::Charge) {
            if (!fire && a.actLeft > 0) {
                a.act = SuitAct::None;  // let go before it was charged: nothing fired
                a.actLeft = 0;
                return;
            }
        }
        if (a.actLeft > 0) {
            return;
        }
        const SuitAct was = a.act;
        a.act = SuitAct::None;
        if (was == SuitAct::Light) {
            a.comboLeft = static_cast<int>(std::lround(w.comboSeconds * kRate));
            a.combo = (a.combo + 1) % 3;
        } else if (was == SuitAct::Heavy) {
            a.combo = 0;
        } else if (was == SuitAct::Reload) {
            a.ammo = w.magazine;
        } else if (was == SuitAct::Charge) {
            suitShot(a, s);
            a.act = SuitAct::Shot;
            a.actSteps = a.actLeft = std::max(a.gunCooldown, w.fireEvery);
        }
        return;
    }
    if (a.comboLeft == 0 && w.melee) {
        a.combo = 0;
    }
    if (w.melee) {
        if (heavyPressed || firePressed) {
            const bool isHeavy = heavyPressed;
            a.act = isHeavy ? SuitAct::Heavy : SuitAct::Light;
            const float secs = isHeavy ? w.heavySeconds : w.lightSeconds[std::clamp(a.combo, 0, 2)];
            a.actSteps = a.actLeft = std::max(1, static_cast<int>(std::lround(secs * kRate)));
            a.struck = false;
        }
        return;
    }
    // A gun.
    if ((reload && a.ammo < w.magazine) || a.ammo <= 0) {
        a.act = SuitAct::Reload;
        a.actSteps = a.actLeft = std::max(1, static_cast<int>(std::lround(w.reloadSeconds * kRate)));
        return;
    }
    if (!fire || a.gunCooldown > 0) {
        return;
    }
    if (w.chargeSeconds > 0.0f) {
        a.act = SuitAct::Charge;
        a.actSteps = a.actLeft = std::max(1, static_cast<int>(std::lround(w.chargeSeconds * kRate)));
        return;
    }
    suitShot(a, s);
}

void AircraftSystem::suitShot(Aircraft& a, const AircraftSpec& s) {
    const SuitWeapon& w = s.suit.weapon;
    if (!w.gun.valid() || a.ammo <= 0) {
        return;
    }
    --a.ammo;
    a.gunCooldown = w.fireEvery;
    a.firing = true;
    float ox = 0.0f;
    float oy = 0.0f;
    float oz = 0.0f;
    bodyPoint(a, w.muzzle[0], w.muzzle[1], w.muzzle[2], ox, oy, oz);
    // Along the pilot's look: the torso's turn and the arms' raise, from the suit's chest so the shots meet the crosshair.
    const float p = airRad(a.aimPitch);
    const float yaw = a.yaw + a.turretYaw;
    const float tx = a.x + std::cos(yaw) * std::cos(p) * w.range;
    const float ty = a.y + std::sin(yaw) * std::cos(p) * w.range;
    const float tz = oz + std::sin(p) * w.range;
    const CellPos cell{static_cast<int>(std::floor(ox)), static_cast<int>(std::floor(oy)), 0};
    if (combat_.fireFrom(a.rider, w.gun, ox, oy, oz, 0, cell, tx, ty, tz, w.spread, rng_) != kNoEntity) {
        ++a.shotsFired;
        ++shots_;
    }
}

void AircraftSystem::suitBlow(Aircraft& a, const AircraftSpec& s, bool heavy) {
    // The blow lands: everyone hostile within reach in the arc ahead of the torso (a ground slam: all round the point it
    // lands) is struck, staggered, or knocked off their feet by a heavy blow; enemy machines in reach are hurt.
    const SuitWeapon& w = s.suit.weapon;
    const float facing = a.yaw + a.turretYaw;
    const float amount = heavy ? w.heavyDamage : w.lightDamage[std::clamp(a.combo, 0, 2)];
    const bool slam = heavy && w.heavyRadius > 0.0f;
    const float cx = slam ? a.x + std::cos(facing) * w.reach * 0.75f : a.x;
    const float cy = slam ? a.y + std::sin(facing) * w.reach * 0.75f : a.y;
    const float reach = slam ? w.heavyRadius : w.reach;
    const float halfArc = airRad(w.arc * 0.5f);
    const auto inReach = [&](float px, float py, float extra) {
        const float dx = px - cx;
        const float dy = py - cy;
        const float d = std::sqrt(dx * dx + dy * dy);
        if (d > reach + extra) {
            return false;
        }
        return slam || d < 0.6f || std::fabs(airAngleTo(facing, std::atan2(dy, dx))) <= halfArc;
    };
    entt::registry& reg = things_.registry();
    std::vector<Entity> struck;
    for (const auto [e, pos] : reg.view<const Position>().each()) {
        if (e == a.rider || !enemy_ || !enemy_(a.faction, e)) {
            continue;
        }
        if (inReach(pos.x, pos.y, 0.3f)) {
            struck.push_back(e);
        }
    }
    std::sort(struck.begin(), struck.end());
    HitFrom from;
    from.known = true;
    from.x = a.x;
    from.y = a.y;
    from.blow = true;
    for (const Entity e : struck) {
        combat_.strikePawn(e, w.damageType, amount, w.penetration, rng_, from);
        if (!reg.valid(e)) {
            continue;
        }
        if (heavy) {
            combat_.knockDown(e, from, amount);
        } else {
            combat_.stagger(e, from);
        }
        ++a.blowsLanded;
        ++suitBlows_;
    }
    for (Aircraft& other : aircraft_) {
        if (other.id == a.id || other.faction == a.faction || other.phase == AircraftPhase::Wreck || other.phase == AircraftPhase::Crashing) {
            continue;
        }
        if (inReach(other.x, other.y, 1.0f)) {
            damage(other.id, amount, a.rider);
            ++a.blowsLanded;
            ++suitBlows_;
        }
    }
}

void AircraftSystem::ejectPilot(Aircraft& a, const AircraftSpec& s) {
    // The back blows open and the pilot is flung out behind it, knocked down where they land.
    const Entity rider = a.rider;
    a.rider = kNoEntity;
    a.input = AircraftInput{};
    a.boardKind = SuitBoard::None;
    a.boardLeft = 0;
    if (rider == kNoEntity) {
        return;
    }
    ++ejections_;
    const float back = s.suit.entryBehind + std::min(4.0f, s.suit.ejectSpeed * 0.4f);
    const float x = a.x - std::cos(a.yaw) * back;
    const float y = a.y - std::sin(a.yaw) * back;
    if (throwRider_) {
        throwRider_(rider, x, y, a.x, a.y, s.suit.ejectSpeed);
    } else if (dropRider_) {
        dropRider_(rider, x, y);
    }
}

// ---- Combat -------------------------------------------------------------------------------------

bool AircraftSystem::hitTest(float x0, float y0, float z0, float x1, float y1, float z1, Entity launcher, float& t,
                             uint32_t& id) const {
    bool found = false;
    t = 2.0f;
    const float dx = x1 - x0;
    const float dy = y1 - y0;
    const float dz = z1 - z0;
    const float len2 = dx * dx + dy * dy + dz * dz;
    for (const Aircraft& a : aircraft_) {
        if (a.phase == AircraftPhase::Wreck) {
            continue;
        }
        const AircraftSpec* s = spec(a.def);
        if (s == nullptr || s->hitSpheres.empty()) {
            continue;
        }
        if (launcher != kNoEntity && launcher == a.rider) {
            continue;  // its own guns
        }
        // A shot that starts inside its body is its own (an empty gunship fires as nobody).
        float bound = 0.0f;
        for (size_t i = 0; i + 3 < s->hitSpheres.size(); i += 4) {
            bound = std::max(bound, std::sqrt(s->hitSpheres[i] * s->hitSpheres[i] + s->hitSpheres[i + 1] * s->hitSpheres[i + 1] +
                                              s->hitSpheres[i + 2] * s->hitSpheres[i + 2]) + s->hitSpheres[i + 3]);
        }
        const float sx = x0 - a.x;
        const float sy = y0 - a.y;
        const float sz = z0 - a.z;
        if (launcher == kNoEntity && sx * sx + sy * sy + sz * sz < (bound + 1.5f) * (bound + 1.5f)) {
            continue;
        }
        // Quick reject: the segment's nearest point to the middle.
        {
            const float tt = len2 > 1e-8f ? std::clamp(-(sx * dx + sy * dy + sz * dz) / len2, 0.0f, 1.0f) : 0.0f;
            const float cx = sx + dx * tt;
            const float cy = sy + dy * tt;
            const float cz = sz + dz * tt;
            if (cx * cx + cy * cy + cz * cz > bound * bound) {
                continue;
            }
        }
        for (size_t i = 0; i + 3 < s->hitSpheres.size(); i += 4) {
            float px = 0.0f;
            float py = 0.0f;
            float pz = 0.0f;
            bodyPoint(a, s->hitSpheres[i], s->hitSpheres[i + 1], s->hitSpheres[i + 2], px, py, pz);
            const float r = s->hitSpheres[i + 3];
            const float ox = x0 - px;
            const float oy = y0 - py;
            const float oz = z0 - pz;
            const float b = ox * dx + oy * dy + oz * dz;
            const float c = ox * ox + oy * oy + oz * oz - r * r;
            if (len2 < 1e-8f) {
                continue;
            }
            const float disc = b * b - len2 * c;
            if (disc < 0.0f) {
                continue;
            }
            const float hit = (-b - std::sqrt(disc)) / len2;
            if (hit >= 0.0f && hit <= 1.0f && hit < t) {
                t = hit;
                id = a.id;
                found = true;
            }
        }
    }
    return found;
}

void AircraftSystem::damage(uint32_t id, float amount, Entity by) {
    (void)by;
    Aircraft* a = get(id);
    if (a == nullptr || a->phase == AircraftPhase::Crashing || a->phase == AircraftPhase::Wreck || amount <= 0.0f) {
        return;
    }
    const AircraftSpec* s = spec(a->def);
    const float armor = s != nullptr ? s->armor : 0.0f;
    a->hp -= amount * (1.0f - armor);
    if (a->hp <= 0.0f) {
        a->hp = 0.0f;
        crash(*a);
    }
}

// ---- Saves --------------------------------------------------------------------------------------

AircraftSaved AircraftSystem::saved() const {
    AircraftSaved out;
    out.nextId = nextId_;
    out.aircraft = aircraft_;
    for (Aircraft& a : out.aircraft) {
        a.defName = defs_.get(a.def).defName();
    }
    return out;
}

bool AircraftSystem::restore(const AircraftSaved& saved, std::string& error) {
    std::vector<Aircraft> loaded = saved.aircraft;
    for (Aircraft& a : loaded) {
        if (!a.defName.empty()) {
            a.def = defs_.idOf("Things", a.defName);
        }
        if (!a.def.valid() || spec(a.def) == nullptr) {
            error = "the save file has an aircraft of an unknown def";
            return false;
        }
        a.defName.clear();
    }
    aircraft_ = std::move(loaded);
    nextId_ = saved.nextId;
    return true;
}

void AircraftSystem::hashState(StateHasher& h) const {
    h.add(nextId_);
    h.add(static_cast<uint64_t>(aircraft_.size()));
    for (const Aircraft& a : aircraft_) {
        h.add(a.id);
        h.add(static_cast<uint32_t>(a.def.value));
        h.add(a.faction);
        h.add(static_cast<int>(a.phase));
        h.add(a.phaseStep);
        h.add(a.x);
        h.add(a.y);
        h.add(a.z);
        h.add(a.vx);
        h.add(a.vy);
        h.add(a.vz);
        h.add(a.yaw);
        h.add(a.tilt);
        h.add(a.gear);
        h.add(a.hp);
        h.add(a.aimPitch);
        h.add(a.heat);
        h.add(static_cast<int32_t>(a.spinUp));
        h.add(static_cast<uint32_t>(entt::to_integral(a.rider)));
        h.add(static_cast<int>(a.order));
        h.add(static_cast<uint32_t>(entt::to_integral(a.target)));
        h.add(a.run);
        h.add(a.shotsFired);
        h.add(a.steer);
        h.add(a.roll);
        h.add(static_cast<int>(a.boardKind));
        h.add(static_cast<int32_t>(a.boardLeft));
        h.add(static_cast<int>(a.act));
        h.add(static_cast<int32_t>(a.actLeft));
        h.add(static_cast<int32_t>(a.combo));
        h.add(static_cast<int32_t>(a.ammo));
        h.add(a.blowsLanded);
    }
}

}  // namespace colony
