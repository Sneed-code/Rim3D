#include "ColonySim/ShipGuns.h"

#include <algorithm>
#include <cmath>
#include <utility>

#include "ColonySim/Defs.h"

namespace colony {
namespace {

constexpr double kShipGunRadians = 3.14159265358979323846 / 180.0;
constexpr double kShipGunStepsPerSecond = 30.0;
constexpr double kShipGunOnTarget = 0.5;       // degrees off that still counts as aimed
constexpr double kShipGunRecoilReturn = 24.0;  // steps for a barrel to slide home

ShipPoint shipGunAdd(const ShipPoint& a, const ShipPoint& b) { return {a.x + b.x, a.y + b.y, a.z + b.z}; }
ShipPoint shipGunSub(const ShipPoint& a, const ShipPoint& b) { return {a.x - b.x, a.y - b.y, a.z - b.z}; }
ShipPoint shipGunTimes(const ShipPoint& a, double k) { return {a.x * k, a.y * k, a.z * k}; }
double shipGunLength(const ShipPoint& a) { return std::sqrt(a.x * a.x + a.y * a.y + a.z * a.z); }

ShipPoint shipGunRead(const Def& def, const std::string& path) {
    return {def.numberAt(path.c_str(), 0), def.numberAt(path.c_str(), 1), def.numberAt(path.c_str(), 2)};
}

ShipPoint shipGunToShip(const ShipGunMount& m, const ShipPoint& p) {
    return {m.turn[0][0] * p.x + m.turn[0][1] * p.y + m.turn[0][2] * p.z,
            m.turn[1][0] * p.x + m.turn[1][1] * p.y + m.turn[1][2] * p.z,
            m.turn[2][0] * p.x + m.turn[2][1] * p.y + m.turn[2][2] * p.z};
}

ShipPoint shipGunToMount(const ShipGunMount& m, const ShipPoint& p) {
    return {m.turn[0][0] * p.x + m.turn[1][0] * p.y + m.turn[2][0] * p.z,
            m.turn[0][1] * p.x + m.turn[1][1] * p.y + m.turn[2][1] * p.z,
            m.turn[0][2] * p.x + m.turn[1][2] * p.y + m.turn[2][2] * p.z};
}

// Turns about x (up is positive, so the barrel along -y rises) and then about z.
ShipPoint shipGunPitched(const ShipPoint& p, double degrees) {
    const double c = std::cos(degrees * kShipGunRadians);
    const double s = -std::sin(degrees * kShipGunRadians);
    return {p.x, p.y * c - p.z * s, p.y * s + p.z * c};
}

ShipPoint shipGunYawed(const ShipPoint& p, double degrees) {
    const double c = std::cos(degrees * kShipGunRadians);
    const double s = std::sin(degrees * kShipGunRadians);
    return {p.x * c - p.y * s, p.x * s + p.y * c, p.z};
}

// Degrees about x, then y, then z.
template <typename T>
void shipGunSetTurn(T& m, const ShipPoint& degrees) {
    const double cx = std::cos(degrees.x * kShipGunRadians);
    const double sx = std::sin(degrees.x * kShipGunRadians);
    const double cy = std::cos(degrees.y * kShipGunRadians);
    const double sy = std::sin(degrees.y * kShipGunRadians);
    const double cz = std::cos(degrees.z * kShipGunRadians);
    const double sz = std::sin(degrees.z * kShipGunRadians);
    const double r[3][3] = {{cz * cy, cz * sy * sx - sz * cx, cz * sy * cx + sz * sx},
                            {sz * cy, sz * sy * sx + cz * cx, sz * sy * cx - cz * sx},
                            {-sy, cy * sx, cy * cx}};
    for (int row = 0; row < 3; ++row) {
        for (int column = 0; column < 3; ++column) {
            m.turn[row][column] = r[row][column];
        }
    }
}

double shipGunToward(double from, double to, double most) { return from + std::clamp(to - from, -most, most); }

// A gun that can turn all the way round takes the short way.
double shipGunTurnTo(const ShipGunMount& m, double from, double to, double most) {
    if (m.yawMax - m.yawMin < 360.0) {
        return shipGunToward(from, to, most);
    }
    double gap = std::fmod(to - from, 360.0);
    gap = gap > 180.0 ? gap - 360.0 : (gap < -180.0 ? gap + 360.0 : gap);
    const double yaw = from + std::clamp(gap, -most, most);
    return yaw > 180.0 ? yaw - 360.0 : (yaw < -180.0 ? yaw + 360.0 : yaw);
}

double shipGunGap(double a, double b) {
    const double gap = std::fabs(std::fmod(a - b, 360.0));
    return std::min(gap, 360.0 - gap);
}

// Where a line enters a box: metres along it, or below 0 when it misses.
double shipGunEnter(const ShipPoint& from, const ShipPoint& direction, double length, const ShipPoint& low, const ShipPoint& high) {
    const double start[3] = {from.x, from.y, from.z};
    const double way[3] = {direction.x, direction.y, direction.z};
    const double lo[3] = {low.x, low.y, low.z};
    const double hi[3] = {high.x, high.y, high.z};
    double enter = 0.0;
    double leave = length;
    for (int a = 0; a < 3; ++a) {
        if (std::fabs(way[a]) < 1e-9) {
            if (start[a] < lo[a] || start[a] > hi[a]) {
                return -1.0;
            }
            continue;
        }
        const double t0 = (lo[a] - start[a]) / way[a];
        const double t1 = (hi[a] - start[a]) / way[a];
        enter = std::max(enter, std::min(t0, t1));
        leave = std::min(leave, std::max(t0, t1));
    }
    return enter <= leave ? enter : -1.0;
}

// A point or a way (`spot` false) from the ship's frame into a part's own.
ShipPoint shipGunIntoPart(const ShipHullPart& p, const ShipPoint& point, bool spot) {
    const ShipPoint d = spot ? shipGunSub(point, p.at) : point;
    ShipPoint out{(p.turn[0][0] * d.x + p.turn[1][0] * d.y + p.turn[2][0] * d.z) / p.size,
                  (p.turn[0][1] * d.x + p.turn[1][1] * d.y + p.turn[2][1] * d.z) / p.size,
                  (p.turn[0][2] * d.x + p.turn[1][2] * d.y + p.turn[2][2] * d.z) / p.size};
    out.x = p.mirror ? -out.x : out.x;
    return out;
}

double shipGunBody(const DefDatabase& defs, const Def& def, const std::string& row) {
    const Def* body = defs.find("Things", def.text((row + "body").c_str()));
    return body == nullptr ? 0.0 : body->number("stats.maxHitPoints") * def.number((row + "bodyTimes").c_str(), 1.0);
}

}  // namespace

bool ShipBattery::load(const DefDatabase& defs, const std::string& shipName, std::string& error) {
    *this = ShipBattery();
    const Def* ship = defs.find("Ships", shipName);
    if (ship == nullptr) {
        error = "no ship def " + shipName;
        return false;
    }
    std::vector<std::string> kindNames;
    for (size_t i = 0; i < ship->count("guns"); ++i) {
        const std::string row = "guns." + std::to_string(i) + ".";
        const std::string gunName = ship->text((row + "gun").c_str());
        size_t kind = 0;
        while (kind < kindNames.size() && kindNames[kind] != gunName) {
            ++kind;
        }
        if (kind == kindNames.size()) {
            const Def* gun = defs.find("ShipGuns", gunName);
            const Def* like = gun == nullptr ? nullptr : defs.find("Things", gun->text("like"));
            const Def* shell = like == nullptr ? nullptr : defs.find("Projectiles", like->text("verbs.0.defaultProjectile"));
            if (shell == nullptr) {
                error = "ship gun " + gunName + " or the gun or shell it is like is missing";
                return false;
            }
            ShipGunKind k;
            k.defName = gunName;
            k.projectile = shell->defName();
            k.shellSpeed = shell->number("projectile.speed", 1.0) * gun->number("speedTimes", 1.0);
            k.warmup = like->number("verbs.0.warmupTime");
            k.cooldown = like->number("stats.rangedWeaponCooldown");
            k.burstGap = like->number("verbs.0.secondsBetweenBurstShots");
            k.burst = std::max(1, static_cast<int>(like->integer("verbs.0.burstShotCount", 1)));
            k.turnSpeed = gun->number("turnSpeed") / kShipGunStepsPerSecond;
            k.tiltSpeed = gun->number("tiltSpeed") / kShipGunStepsPerSecond;
            k.recoil = gun->number("recoil");
            k.range = gun->number("range");
            k.yawPivot = shipGunRead(*gun, "yawPivot");
            k.pitchPivot = shipGunRead(*gun, "pitchPivot");
            for (size_t b = 0; b < gun->count("muzzles"); ++b) {
                k.muzzles.push_back(shipGunRead(*gun, "muzzles." + std::to_string(b)));
            }
            if (k.muzzles.empty() || k.shellSpeed <= 0.0) {
                error = "ship gun " + gunName + " has no barrel or its shell does not move";
                return false;
            }
            kindNames.push_back(gunName);
            kinds_.push_back(std::move(k));
        }
        ShipGunMount m;
        m.name = ship->text((row + "name").c_str());
        m.kind = kind;
        m.at = shipGunRead(*ship, row + "at");
        shipGunSetTurn(m, shipGunRead(*ship, row + "turn"));
        m.size = ship->number((row + "size").c_str(), 1.0);
        m.yawMin = ship->numberAt((row + "yaw").c_str(), 0);
        m.yawMax = ship->numberAt((row + "yaw").c_str(), 1);
        m.pitchMin = ship->numberAt((row + "pitch").c_str(), 0);
        m.pitchMax = ship->numberAt((row + "pitch").c_str(), 1);
        ShipGunState s;
        const ShipGunKind& own = kinds_[kind];
        s.barrels.resize(own.muzzles.size());
        // Barrels of one gun take turns: each starts a share of the whole loading time later than the one before.
        const double cycle = own.warmup + own.cooldown + own.burstGap * (own.burst - 1);
        for (size_t b = 0; b < s.barrels.size(); ++b) {
            s.barrels[b].wait = own.warmup + cycle * static_cast<double>(b) / static_cast<double>(s.barrels.size());
        }
        s.pitch = std::clamp(0.0, m.pitchMin, m.pitchMax);
        s.yaw = std::clamp(0.0, m.yawMin, m.yawMax);
        const Def& gunDef = *defs.find("ShipGuns", gunName);
        ShipHullPart part;
        part.piece = gunName;
        part.gun = true;
        part.at = m.at;
        std::copy(&m.turn[0][0], &m.turn[0][0] + 9, &part.turn[0][0]);
        part.size = m.size;
        part.lo = shipGunRead(gunDef, "box");
        part.hi = {gunDef.numberAt("box", 3), gunDef.numberAt("box", 4), gunDef.numberAt("box", 5)};
        part.health = part.maxHealth = shipGunBody(defs, gunDef, "");
        if (part.maxHealth <= 0.0) {
            error = "ship gun " + gunName + " has no body with hit points";
            return false;
        }
        parts_.push_back(std::move(part));
        mounts_.push_back(std::move(m));
        states_.push_back(std::move(s));
    }
    for (size_t kind = 0; kind < ship->count("loose"); ++kind) {
        const std::string of = "loose." + std::to_string(kind) + ".";
        ShipHullPart model;
        model.piece = ship->text((of + "piece").c_str());
        model.lo = shipGunRead(*ship, of + "box");
        const std::string box = of + "box";
        model.hi = {ship->numberAt(box.c_str(), 3), ship->numberAt(box.c_str(), 4), ship->numberAt(box.c_str(), 5)};
        model.health = model.maxHealth = shipGunBody(defs, *ship, of);
        if (model.maxHealth <= 0.0) {
            error = "ship part " + model.piece + " has no body with hit points";
            return false;
        }
        for (size_t i = 0; i < ship->count("pieces"); ++i) {
            const std::string row = "pieces." + std::to_string(i) + ".";
            if (ship->text((row + "piece").c_str()) != model.piece) {
                continue;
            }
            ShipHullPart part = model;
            part.at = shipGunRead(*ship, row + "at");
            shipGunSetTurn(part, shipGunRead(*ship, row + "turn"));
            part.size = ship->number((row + "size").c_str(), 1.0);
            part.mirror = ship->flag((row + "mirror").c_str());
            parts_.push_back(std::move(part));
        }
    }
    for (size_t i = 0; i < ship->count("blocks"); ++i) {
        const std::string row = "blocks." + std::to_string(i);
        Box box;
        box.lo = shipGunRead(*ship, row);
        box.hi = {ship->numberAt(row.c_str(), 3), ship->numberAt(row.c_str(), 4), ship->numberAt(row.c_str(), 5)};
        blocks_.push_back(box);
    }
    return true;
}

ShipShot ShipBattery::shotAt(size_t gun, size_t barrel, double yaw, double pitch) const {
    const ShipGunMount& m = mounts_[gun];
    const ShipGunKind& k = kinds_[m.kind];
    const ShipPoint tilted = shipGunAdd(shipGunPitched(k.muzzles[barrel], pitch), k.pitchPivot);
    const ShipPoint muzzle = shipGunAdd(shipGunYawed(tilted, yaw), k.yawPivot);
    ShipShot shot;
    shot.gun = gun;
    shot.barrel = barrel;
    shot.from = shipGunAdd(m.at, shipGunTimes(shipGunToShip(m, muzzle), m.size));
    shot.direction = shipGunToShip(m, shipGunYawed(shipGunPitched({0.0, -1.0, 0.0}, pitch), yaw));
    return shot;
}

ShipPoint ShipFrame::point(const ShipPoint& p) const {
    return {at.x + turn[0][0] * p.x + turn[0][1] * p.y + turn[0][2] * p.z, at.y + turn[1][0] * p.x + turn[1][1] * p.y + turn[1][2] * p.z,
            at.z + turn[2][0] * p.x + turn[2][1] * p.y + turn[2][2] * p.z};
}

ShipFrame ShipBattery::frameOf(size_t gun, ShipGunPiece piece, size_t barrel) const {
    const ShipGunMount& m = mounts_[gun];
    const ShipGunKind& k = kinds_[m.kind];
    const ShipGunState& s = states_[gun];
    // The same steps as shotAt, from the piece's own frame out to the ship's.
    const auto place = [&](ShipPoint p, bool pivots) {
        if (piece == ShipGunPiece::Barrel) {
            p.y += pivots ? s.barrels[barrel].recoil : 0.0;
        }
        if (piece == ShipGunPiece::Barrel || piece == ShipGunPiece::Pitch) {
            p = shipGunPitched(p, s.pitch);
            p = pivots ? shipGunAdd(p, k.pitchPivot) : p;
        }
        if (piece != ShipGunPiece::Base) {
            p = shipGunYawed(p, s.yaw);
            p = pivots ? shipGunAdd(p, k.yawPivot) : p;
        }
        return shipGunTimes(shipGunToShip(m, p), m.size);
    };
    ShipFrame out;
    const ShipPoint axes[3] = {place({1.0, 0.0, 0.0}, false), place({0.0, 1.0, 0.0}, false), place({0.0, 0.0, 1.0}, false)};
    for (int a = 0; a < 3; ++a) {
        out.turn[0][a] = axes[a].x;
        out.turn[1][a] = axes[a].y;
        out.turn[2][a] = axes[a].z;
    }
    out.at = shipGunAdd(m.at, place({}, true));
    return out;
}

ShipFrame ShipBattery::partFrame(size_t index) const {
    const ShipHullPart& p = parts_[index];
    ShipFrame out;
    out.at = p.at;
    for (int row = 0; row < 3; ++row) {
        for (int column = 0; column < 3; ++column) {
            out.turn[row][column] = p.turn[row][column] * (p.mirror && column == 0 ? -p.size : p.size);
        }
    }
    return out;
}

ShipPoint ShipBattery::partMiddle(size_t index) const {
    return partFrame(index).point(shipGunTimes(shipGunAdd(parts_[index].lo, parts_[index].hi), 0.5));
}

bool ShipBattery::solve(size_t gun, const ShipTarget& target, double& yaw, double& pitch) const {
    const ShipGunMount& m = mounts_[gun];
    const ShipGunKind& k = kinds_[m.kind];
    ShipPoint aimAt = target.at;
    // Where the target will be when the shell arrives; the flight time settles after a few rounds.
    for (int round = 0; round < 4; ++round) {
        const double flight = shipGunLength(shipGunSub(aimAt, m.at)) / k.shellSpeed;
        aimAt = shipGunAdd(target.at, shipGunTimes(target.velocity, flight));
    }
    const ShipPoint local = shipGunSub(shipGunTimes(shipGunToMount(m, shipGunSub(aimAt, m.at)), 1.0 / m.size), k.yawPivot);
    yaw = std::atan2(local.x, -local.y) / kShipGunRadians;
    // The pitch pivot sits ahead of the yaw pivot (along -y), so the gun reaches out by that much first.
    const double out = std::hypot(local.x, local.y) + k.pitchPivot.y;
    pitch = std::atan2(local.z - k.pitchPivot.z, out) / kShipGunRadians;
    const double slack = kShipGunOnTarget;
    if (yaw < m.yawMin - slack || yaw > m.yawMax + slack || pitch < m.pitchMin - slack || pitch > m.pitchMax + slack) {
        return false;
    }
    yaw = std::clamp(yaw, m.yawMin, m.yawMax);
    pitch = std::clamp(pitch, m.pitchMin, m.pitchMax);
    return shipGunLength(shipGunSub(aimAt, m.at)) <= k.range;
}

bool ShipBattery::hullInTheWay(const ShipPoint& from, const ShipPoint& direction, double length) const {
    return std::any_of(blocks_.begin(), blocks_.end(),
                       [&](const Box& box) { return shipGunEnter(from, direction, length, box.lo, box.hi) >= 0.0; });
}

ShipHit ShipBattery::shootAt(const ShipPoint& from, const ShipPoint& direction, double length, double damage) {
    ShipHit hit;
    double nearest = length;
    for (const Box& box : blocks_) {
        const double enter = shipGunEnter(from, direction, length, box.lo, box.hi);
        if (enter >= 0.0 && enter < nearest) {
            nearest = enter;
            hit.what = ShipHit::What::Hull;
        }
    }
    for (size_t i = 0; i < parts_.size(); ++i) {
        if (parts_[i].broken()) {
            continue;
        }
        // The way is shortened with the part's size, so distances along it stay metres of the ship.
        const double enter = shipGunEnter(shipGunIntoPart(parts_[i], from, true), shipGunIntoPart(parts_[i], direction, false), length,
                                          parts_[i].lo, parts_[i].hi);
        if (enter >= 0.0 && enter < nearest) {
            nearest = enter;
            hit.what = ShipHit::What::Part;
            hit.part = i;
        }
    }
    hit.at = shipGunAdd(from, shipGunTimes(direction, nearest));
    if (hit.what == ShipHit::What::Part) {
        setHealth(hit.part, parts_[hit.part].health - damage);
        hit.broke = parts_[hit.part].broken();
    }
    return hit;
}

std::vector<size_t> ShipBattery::blast(const ShipPoint& at, double radius, double damage) {
    std::vector<size_t> off;
    for (size_t i = 0; i < parts_.size(); ++i) {
        const ShipHullPart& p = parts_[i];
        if (p.broken()) {
            continue;
        }
        const ShipPoint q = shipGunIntoPart(p, at, true);
        const ShipPoint closest{std::clamp(q.x, p.lo.x, p.hi.x), std::clamp(q.y, p.lo.y, p.hi.y), std::clamp(q.z, p.lo.z, p.hi.z)};
        if (shipGunLength(shipGunSub(q, closest)) * p.size > radius) {
            continue;
        }
        setHealth(i, p.health - damage);
        if (p.broken()) {
            off.push_back(i);
        }
    }
    return off;
}

void ShipBattery::setHealth(size_t part, double health) {
    ShipHullPart& p = parts_[part];
    p.health = std::clamp(health, 0.0, p.maxHealth);
    if (p.gun && p.broken()) {
        states_[part].hasTarget = states_[part].turning = states_[part].onTarget = false;
    }
}

bool ShipBattery::canHit(size_t gun, const ShipTarget& target) const {
    double yaw = 0.0;
    double pitch = 0.0;
    if (parts_[gun].broken() || !solve(gun, target, yaw, pitch)) {
        return false;
    }
    const ShipGunKind& k = kindOf(gun);
    for (size_t b = 0; b < k.muzzles.size(); ++b) {
        const ShipShot shot = shotAt(gun, b, yaw, pitch);
        if (hullInTheWay(shot.from, shot.direction, k.range)) {
            return false;
        }
    }
    return true;
}

void ShipBattery::aim(size_t gun, const ShipTarget& target) {
    states_[gun].hasTarget = !parts_[gun].broken();
    states_[gun].target = target;
}

void ShipBattery::ceaseFire(size_t gun) { states_[gun].hasTarget = false; }

void ShipBattery::engage(const std::vector<ShipTarget>& targets) {
    for (size_t gun = 0; gun < mounts_.size(); ++gun) {
        engage(gun, targets);
    }
}

void ShipBattery::engage(size_t gun, const std::vector<ShipTarget>& targets) {
    const ShipTarget* best = nullptr;
    double bestDistance = 0.0;
    for (const ShipTarget& target : targets) {
        const double distance = shipGunLength(shipGunSub(target.at, mounts_[gun].at));
        if ((best == nullptr || distance < bestDistance) && canHit(gun, target)) {
            best = &target;
            bestDistance = distance;
        }
    }
    if (best != nullptr) {
        aim(gun, *best);
    } else {
        ceaseFire(gun);
    }
}

bool ShipBattery::restoreGuns(const std::vector<ShipGunState>& guns) {
    if (guns.size() != states_.size()) {
        return false;
    }
    for (size_t gun = 0; gun < guns.size(); ++gun) {
        if (guns[gun].barrels.size() != states_[gun].barrels.size()) {
            return false;
        }
    }
    states_ = guns;
    return true;
}

void ShipBattery::step() {
    shots_.clear();
    for (size_t gun = 0; gun < mounts_.size(); ++gun) {
        const ShipGunMount& m = mounts_[gun];
        const ShipGunKind& k = kinds_[m.kind];
        ShipGunState& s = states_[gun];
        if (parts_[gun].broken()) {
            continue;
        }
        double yaw = std::clamp(0.0, m.yawMin, m.yawMax);
        double pitch = std::clamp(0.0, m.pitchMin, m.pitchMax);
        const bool reachable = s.hasTarget && solve(gun, s.target, yaw, pitch);
        const double oldYaw = s.yaw;
        const double oldPitch = s.pitch;
        if (reachable || !s.hasTarget) {  // a target out of reach for a moment: hold still, don't swing home
            s.yaw = shipGunTurnTo(m, s.yaw, yaw, k.turnSpeed);
            s.pitch = shipGunToward(s.pitch, pitch, k.tiltSpeed);
        }
        s.turning = shipGunGap(s.yaw, oldYaw) > 1e-6 || std::fabs(s.pitch - oldPitch) > 1e-6;
        s.onTarget = reachable && shipGunGap(s.yaw, yaw) <= kShipGunOnTarget && std::fabs(s.pitch - pitch) <= kShipGunOnTarget;
        for (size_t b = 0; b < s.barrels.size(); ++b) {
            ShipBarrelState& barrel = s.barrels[b];
            barrel.recoil = std::max(0.0, barrel.recoil - k.recoil / kShipGunRecoilReturn);
            // Loading goes on whatever happens; the warm-up before a burst only runs while the gun is on target.
            if (barrel.left > 0 || barrel.wait > k.warmup || s.onTarget) {
                barrel.wait -= 1.0;
            } else {
                barrel.wait = k.warmup;
            }
            if (barrel.wait > 0.0 || !s.onTarget) {
                if (barrel.left > 0 && barrel.wait <= 0.0) {  // lost the target in the middle of a burst
                    barrel.left = 0;
                    barrel.wait += k.cooldown + k.warmup;
                }
                continue;
            }
            const ShipShot shot = shotAt(gun, b, s.yaw, s.pitch);
            if (hullInTheWay(shot.from, shot.direction, k.range)) {
                barrel.wait = 0.0;
                continue;
            }
            if (barrel.left == 0) {
                barrel.left = k.burst;
            }
            shots_.push_back(shot);
            barrel.recoil = k.recoil;
            --barrel.left;
            barrel.wait += barrel.left > 0 ? k.burstGap : k.cooldown + k.warmup;
        }
        s.target.at = shipGunAdd(s.target.at, s.target.velocity);
    }
}

}  // namespace colony
