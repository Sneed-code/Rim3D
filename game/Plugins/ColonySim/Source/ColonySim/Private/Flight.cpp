#include "ColonySim/Flight.h"
#include "ColonySim/FrostNova.h"
#include "ColonySim/Glide.h"

#include "ColonySim/Animals.h"
#include "ColonySim/BodyMass.h"
#include "ColonySim/BodyMotion.h"
#include "ColonySim/Clock.h"
#include "ColonySim/Combat.h"
#include "ColonySim/Genes.h"
#include "ColonySim/Hash.h"
#include "ColonySim/Health.h"
#include "ColonySim/Jobs.h"
#include "ColonySim/Levitate.h"
#include "ColonySim/Map.h"
#include "ColonySim/Melee.h"
#include "ColonySim/Movement.h"
#include "ColonySim/Raids.h"
#include "ColonySim/Random.h"
#include "ColonySim/Riding.h"
#include "ColonySim/SkyRocks.h"
#include "ColonySim/Things.h"
#include "ColonySim/Thrown.h"
#include "ColonySim/WallRun.h"
#include "ColonySim/WorkFlights.h"

#include <algorithm>
#include <cmath>
#include <utility>

// Creatures on their own wings: docs/design/flight.md.

namespace colony {

namespace {

constexpr float kFlightSteps = 30.0f;  // steps in a real second at 1x
constexpr float kFlightDt = 1.0f / kFlightSteps;
constexpr float kFlightG = 9.81f;
constexpr float kFlightPi = 3.14159265f;
constexpr float kFlightKickOff = 3.4f;  // m/s up it gets from kicking somebody
constexpr float kFlightHighest = 1.0e6f;
constexpr int kFlightDiveMost = 240;    // steps a dive may last
constexpr int kFlightLandMost = 1200;   // and a landing before it looks for another place
constexpr int kFlightSpotCells = 60;       // how far round a place open ground is looked for
constexpr float kFlightTripBreath = 0.6f;  // the least breath it sets out with on an errand: it may have to go round a rock
constexpr float kFlightLandFrom = 25.0f;  // metres off at which it picks its spot to come down
constexpr float kFlightBeside = 0.62f;    // metres from the middle of whom it gathers up it stands...
constexpr float kFlightArmsReach = 1.4f;  // ...and the furthest it takes hold of them from
constexpr float kFlightBodyUp = 0.9f;   // the middle of a body over its feet

float flightLen(float x, float y) { return std::sqrt(x * x + y * y); }

float flightWrap(float a) {
    while (a > kFlightPi) {
        a -= 2.0f * kFlightPi;
    }
    while (a < -kFlightPi) {
        a += 2.0f * kFlightPi;
    }
    return a;
}

float flightToward(float from, float to, float most) { return from + std::clamp(to - from, -most, most); }

// What it takes to stay up without flapping, at `v` metres a second bearing `n` times its weight: the height it loses a
// second, times gravity (power for each kilogram). `best` is the speed at which it glides furthest.
float flightDragPower(float v, float n, float best, float ratio) {
    const float s = std::max(0.1f, v / best);
    return kFlightG / (2.0f * ratio) * (s * s + n * n / (s * s)) * v;
}

struct FlightPower {
    float best = 0.0f;    // its best glide with this load, m/s
    float stall = 0.0f;
    float climb = 0.0f;   // m/s
    float full = 0.0f;    // all it can do, a kilogram
    float hover = 0.0f;   // what hovering takes
};

FlightPower flightPower(const FlightSpec& spec, const FlightRules& rules, float load) {
    FlightPower p;
    p.best = spec.glideSpeed * std::sqrt(1.0f + load / spec.bodyKg);
    p.stall = p.best * spec.stallShare;
    p.climb = spec.climb * std::max(0.0f, 1.0f - load / std::max(1.0f, spec.liftKg));
    const float level = flightDragPower(p.best, 1.0f, p.best, spec.glideRatio);
    p.full = level + kFlightG * p.climb;
    p.hover = rules.hoverShare * (flightDragPower(spec.glideSpeed, 1.0f, spec.glideSpeed, spec.glideRatio) + kFlightG * spec.climb);
    return p;
}

void readFlightSpec(const Def& def, FlightSpec& s) {
    const auto num = [&](const char* path, float& out) { out = static_cast<float>(def.number(path, static_cast<double>(out))); };
    num("flight.bodyKg", s.bodyKg);
    num("flight.glideSpeed", s.glideSpeed);
    num("flight.glideRatio", s.glideRatio);
    num("flight.stallShare", s.stallShare);
    num("flight.climb", s.climb);
    num("flight.maxSpeed", s.maxSpeed);
    num("flight.turnLoad", s.turnLoad);
    num("flight.liftKg", s.liftKg);
    num("flight.carryKg", s.carryKg);
    num("flight.tireSeconds", s.tireSeconds);
    num("flight.restSeconds", s.restSeconds);
    num("flight.cruiseHeight", s.cruiseHeight);
    num("flight.circleRadius", s.circleRadius);
    s.stones = static_cast<int>(def.number("flight.stones", s.stones));
    s.talons = def.has("flight.talons");
    s.talonDamage = def.text("flight.talons.damage", s.talonDamage);
    num("flight.talons.power", s.talonPower);
    num("flight.talons.penetration", s.talonPenetration);
    s.arms = !s.talons && def.has("flight.arms");
    num("flight.arms.up", s.armsUp);
    num("flight.arms.ahead", s.armsAhead);
    s.bodyKg = std::max(0.01f, s.bodyKg);
    s.glideSpeed = std::max(2.0f, s.glideSpeed);
    s.glideRatio = std::max(1.0f, s.glideRatio);
    s.stallShare = std::clamp(s.stallShare, 0.2f, 0.95f);
    s.turnLoad = std::max(1.05f, s.turnLoad);
    s.maxSpeed = std::max(s.glideSpeed, s.maxSpeed);
    s.tireSeconds = std::max(1.0f, s.tireSeconds);
    s.restSeconds = std::max(1.0f, s.restSeconds);
}

const char* const kFlightTalonParts[] = {"torso", "left arm", "right arm", "head"};
const char* const kFlightBlowParts[] = {"head", "torso", "right arm", "left arm"};

}  // namespace

bool aloftNow(const entt::registry& reg, Entity pawn) {
    if (!reg.valid(pawn)) {
        return false;
    }
    if (reg.all_of<Gliding>(pawn)) {
        return true;  // under a glider or a parachute (gliders.md)
    }
    if (reg.all_of<Levitating>(pawn)) {
        return true;  // by a spell (Levitate.h)
    }
    const Flight* f = reg.try_get<Flight>(pawn);
    if (f != nullptr && f->phase != FlightPhase::Ground) {
        return true;
    }
    if (const WallRunner* w = reg.try_get<WallRunner>(pawn); w != nullptr && w->move != WallMove::Ground) {
        return true;  // up a wall or on its way there (wall-running.md)
    }
    const CraftFare* fare = reg.try_get<CraftFare>(pawn);
    return fare != nullptr && fare->seat != CraftFare::kNoSeat;  // aboard a craft
}

FlightSystem::FlightSystem(Things& things, Map& map, CombatSystem& combat, MeleeSystem& melee, HealthSystem& health, ThrowSystem& thrown,
                           const DefDatabase& defs, const GameTime& time)
    : things_(things), map_(map), combat_(combat), melee_(melee), health_(health), thrown_(thrown), defs_(defs), time_(time) {
    if (const Def* d = defs.find("Rules", "FlightRules"); d != nullptr) {
        FlightRules& r = rules_;
        const auto num = [&](const char* path, float& out) { out = static_cast<float>(d->number(path, static_cast<double>(out))); };
        const auto whole = [&](const char* path, int& out) { out = static_cast<int>(std::lround(d->number(path, out))); };
        num("hoverShare", r.hoverShare);
        num("accel", r.accel);
        num("rollRate", r.rollRate);
        num("hoverTurn", r.hoverTurn);
        num("clear", r.clear);
        num("glideRest", r.glideRest);
        num("spentShare", r.spentShare);
        whole("crouchSteps", r.crouchSteps);
        num("leapUp", r.leapUp);
        num("leapAhead", r.leapAhead);
        num("airborne", r.airborne);
        num("slopeMost", r.slopeMost);
        num("tuckedDrag", r.tuckedDrag);
        num("strikeReach", r.strikeReach);
        num("passBeside", r.passBeside);
        whole("aimSteps", r.aimSteps);
        num("speedPower", r.speedPower);
        num("runSpeed", r.runSpeed);
        num("knockForce", r.knockForce);
        num("dropHeight", r.dropHeight);
        whole("dropSteps", r.dropSteps);
        whole("gripSteps", r.gripSteps);
        whole("armsSteps", r.armsSteps);
        whole("laySteps", r.laySteps);
        whole("gripSlowSteps", r.gripSlowSteps);
        num("gripSlow", r.gripSlow);
        r.gripSlow = std::clamp(r.gripSlow, 0.05f, 1.0f);
        num("struggle", r.struggle);
        num("letGo", r.letGo);
        num("falterDamage", r.falterDamage);
        whole("falterSteps", r.falterSteps);
        num("fallDamage", r.fallDamage);
        num("wingShareFolded", r.wingShareFolded);
        num("wingShareSpread", r.wingShareSpread);
        whole("cooldown", r.cooldown);
        whole("cooldownMore", r.cooldownMore);
        num("tired", r.tired);
        num("rested", r.rested);
        num("landClear", r.landClear);
        num("workBreath", r.workBreath);
        num("workTrip", r.workTrip);
        whole("preyMost", r.preyMost);
        whole("crowSteps", r.crowSteps);
        r.crowSteps = std::max(1, r.crowSteps);
        num("crowNear", r.crowNear);
        num("crowFar", r.crowFar);
        num("crowLow", r.crowLow);
        num("crowHigh", r.crowHigh);
        num("fireArc", r.fireArc);
        num("behindShare", r.behindShare);
        num("flankShare", r.flankShare);
        num("behindFrom", r.behindFrom);
        num("flankFrom", r.flankFrom);
        num("runOut", r.runOut);
        whole("roundSteps", r.roundSteps);
        num("dodgeBehind", r.dodgeBehind);
        r.stone = d->text("stone");
        r.cooldownMore = std::max(1, r.cooldownMore);
    }
    const auto collect = [&](const char* kind, const auto& keep) {
        for (const DefId id : defs.idsOfKind(kind)) {
            const Def& def = defs.get(id);
            if (!def.has("flight.glideSpeed")) {  // a hovering machine has only a height, and moves on the ground's paths
                continue;
            }
            FlightSpec s;
            readFlightSpec(def, s);
            keep(id, def, static_cast<uint32_t>(specs_.size()));
            specs_.push_back(std::move(s));
        }
    };
    collect("Things", [&](DefId id, const Def&, uint32_t at) { byRace_.emplace(id.value, at); });
    collect("Genes", [&](DefId, const Def& def, uint32_t at) { byGene_.emplace(def.defName(), at); });
}

int64_t FlightSystem::now() const { return time_.steps; }

const FlightSpec* FlightSystem::specOf(Entity pawn) const {
    const entt::registry& reg = things_.registry();
    if (!reg.valid(pawn)) {
        return nullptr;
    }
    if (const PawnGenes* genes = reg.try_get<PawnGenes>(pawn); genes != nullptr && !byGene_.empty()) {
        for (const std::string& gene : genes->genes) {
            if (const auto it = byGene_.find(gene); it != byGene_.end()) {
                return &specs_[it->second];
            }
        }
    }
    const Thing* thing = reg.try_get<Thing>(pawn);
    const auto it = thing != nullptr ? byRace_.find(thing->def.value) : byRace_.end();
    return it != byRace_.end() ? &specs_[it->second] : nullptr;
}

const Flight* FlightSystem::of(Entity pawn) const {
    const entt::registry& reg = things_.registry();
    return reg.valid(pawn) ? reg.try_get<Flight>(pawn) : nullptr;
}

bool FlightSystem::canFly(Entity pawn) const { return specOf(pawn) != nullptr && health_.wingsWhole(pawn); }

float FlightSystem::wingShare(Entity pawn) const {
    if (specOf(pawn) == nullptr) {
        return 0.0f;
    }
    const Flight* f = of(pawn);
    return rules_.wingShareFolded + (rules_.wingShareSpread - rules_.wingShareFolded) * (f != nullptr && f->phase != FlightPhase::Ground ? f->spread : 0.0f);
}

bool FlightSystem::aloft(Entity pawn) const {
    const Flight* f = of(pawn);
    return f != nullptr && f->phase != FlightPhase::Ground;
}

bool FlightSystem::carries(Entity pawn, Entity prey) const {
    const Flight* f = of(pawn);
    return f != nullptr && prey != kNoEntity && f->prey == prey;
}

bool FlightSystem::open(Entity target) const {
    const entt::registry& reg = things_.registry();
    return reg.valid(target) && reg.all_of<Health>(target) &&
           (health_.incapacitated(target) || reg.any_of<KnockedDown, Stunned>(target) || melee_.exposed(target));
}

bool FlightSystem::gripping(Entity pawn) const {
    const Flight* f = of(pawn);
    return f != nullptr && f->prey != kNoEntity && (now() < f->gripUntil || f->layAt > 0);
}

float FlightSystem::holdShare(Entity pawn) const {
    const Flight* f = of(pawn);
    if (f == nullptr || f->prey == kNoEntity) {
        return 0.0f;
    }
    const auto over = [this](int64_t from, int steps) {
        const float t = std::clamp(static_cast<float>(now() - from) / static_cast<float>(std::max(1, steps)), 0.0f, 1.0f);
        return t * t * (3.0f - 2.0f * t);
    };
    if (const FlightSpec* spec = specOf(pawn); spec != nullptr && spec->arms) {
        // Evenly: how it kneels, eases them flat and stands up has its own pace in it (ArmsHold.h).
        const int64_t taken = now() - (f->gripUntil - rules_.armsSteps);
        return f->layAt > 0 ? std::clamp(1.0f - static_cast<float>(now() - f->layAt) / static_cast<float>(std::max(1, rules_.laySteps)), 0.0f, 1.0f)
                            : std::clamp(static_cast<float>(taken) / static_cast<float>(std::max(1, rules_.armsSteps)), 0.0f, 1.0f);
    }
    return f->layAt > 0 ? 1.0f - over(f->layAt, rules_.laySteps) : over(f->gripUntil - rules_.gripSteps, rules_.gripSteps);
}

float FlightSystem::topAt(float x, float y, float under) const {
    const float cx = std::clamp(x, 0.01f, static_cast<float>(map_.width()) - 0.01f);
    const float cy = std::clamp(y, 0.01f, static_cast<float>(map_.height()) - 0.01f);
    return surface_ ? surface_(cx, cy, under) : map_.heightAt(cx, cy);
}

// On the ground, or on top of a floating rock: not in a room upstairs.
bool FlightSystem::underSky(const Position& pos) const {
    return pos.level == 0 || (pos.level == Map::kSkyLevel && map_.surface(cellOf(pos)) && map_.roof(cellOf(pos)) == Roof::None);
}

bool FlightSystem::openSky(float x, float y) const { return topAt(x, y, map_.heightAt(x, y) + 30.0f) <= map_.heightAt(x, y) + 0.4f; }

float FlightSystem::kgOf(Entity pawn) const { return bodyMassKg(defs_.get(things_.registry().get<Thing>(pawn).def)); }

float FlightSystem::hitPoints(Entity pawn) const {
    const size_t parts = health_.bodyParts(things_.registry().get<Thing>(pawn).def).size();
    float sum = health_.wingHitPoints(pawn);
    for (size_t i = 0; i < parts; ++i) {
        sum += health_.partHitPoints(pawn, static_cast<int>(i));
    }
    return sum;
}

void FlightSystem::phase(Flight& f, FlightPhase to) const {
    f.phase = to;
    f.step = 0;
}

void FlightSystem::tell(Entity pawn, Entity target, const char* what, float amount) const {
    if (events_ == nullptr) {
        return;
    }
    const entt::registry& reg = things_.registry();
    const Position& at = reg.get<Position>(pawn);
    const Flight* f = reg.try_get<Flight>(pawn);
    Event e;
    e.type = EventType::PawnFlew;
    e.thing = pawn;
    e.target = target;
    e.def = reg.get<Thing>(pawn).def;
    e.amount = amount;
    e.x = at.x;
    e.y = at.y;
    e.z = f != nullptr ? f->z : map_.heightAt(at.x, at.y, at.level);
    e.cell = cellOf(at);
    e.message = what;
    events_->push_back(std::move(e));
}

// ---- Orders ---------------------------------------------------------------------------------------------------------

bool FlightSystem::canTakeOff(Entity pawn) const {
    const entt::registry& reg = things_.registry();
    if (!canFly(pawn) || !things_.spawned(pawn) || !reg.all_of<Position, Mover, Posture, Health>(pawn) || health_.incapacitated(pawn) ||
        reg.any_of<Rider, Mount, Held, Thrown, KnockedDown, Stunned, FeetHeld>(pawn)) {
        return false;
    }
    const Flight* f = reg.try_get<Flight>(pawn);
    if (f != nullptr && (f->phase != FlightPhase::Ground || f->stamina < rules_.tired)) {
        return false;
    }
    if (f != nullptr && f->layAt > 0) {
        return false;
    }
    if (f != nullptr && f->prey != kNoEntity && now() + (specOf(pawn)->arms ? 0 : rules_.crouchSteps) < f->gripUntil) {
        return false;  // the crouch is the end of getting its hold
    }
    const Position& pos = reg.get<Position>(pawn);
    if (pos.level != 0) {
        return underSky(pos);
    }
    return openSky(pos.x, pos.y);
}

bool FlightSystem::takeOff(Entity pawn, float towardX, float towardY) {
    if (!canTakeOff(pawn)) {
        return false;
    }
    entt::registry& reg = things_.registry();
    const FlightSpec& spec = *specOf(pawn);
    if (!reg.all_of<Flight>(pawn)) {
        Flight fresh;
        fresh.stones = spec.stones;
        fresh.way = (entt::to_integral(pawn) & 1U) != 0U ? int8_t{1} : int8_t{-1};
        reg.emplace<Flight>(pawn, fresh);
    }
    combat_.cancelAim(pawn);
    combat_.motion().stop(pawn);
    Flight& f = reg.get<Flight>(pawn);
    const Position& pos = reg.get<Position>(pawn);
    phase(f, FlightPhase::TakeOff);
    f.z = map_.heightAt(pos.x, pos.y, pos.level);
    f.lift = 0.0f;
    f.vx = f.vy = f.vz = 0.0f;
    f.yaw = flightLen(towardX - pos.x, towardY - pos.y) > 0.5f ? std::atan2(towardY - pos.y, towardX - pos.x)
                                                               : std::atan2(reg.get<Posture>(pawn).facingY, reg.get<Posture>(pawn).facingX);
    f.bank = f.flap = f.spread = 0.0f;
    f.beat = 0.25f;  // the first stroke is down
    f.goalX = towardX;
    f.goalY = towardY;
    f.goalZ = topAt(towardX, towardY, f.z + 60.0f) + spec.cruiseHeight;
    f.speed = 0.0f;
    f.attack = FlightAttack::None;
    f.target = kNoEntity;
    f.hitPoints = hitPoints(pawn);
    f.falter = 0;
    f.heavyUntil = f.prey != kNoEntity ? now() + rules_.crouchSteps + rules_.gripSlowSteps : 0;
    ++takeOffs_;
    tell(pawn, kNoEntity, "take off", 0.0f);
    return true;
}

// The orders for one on the wing don't break into a take-off, a dive or the way out of one: those end by themselves.
void FlightSystem::flyTo(Entity pawn, float x, float y, float height, float speed) {
    Flight* f = things_.registry().try_get<Flight>(pawn);
    if (f == nullptr || f->phase == FlightPhase::Ground) {
        return;
    }
    f->goalX = x;
    f->goalY = y;
    f->goalZ = topAt(x, y, f->z + 60.0f) + height;
    f->speed = speed;
    if (f->phase == FlightPhase::Circle || f->phase == FlightPhase::Hover || f->phase == FlightPhase::Land) {
        phase(*f, FlightPhase::Fly);
    }
}

void FlightSystem::circle(Entity pawn, float x, float y, float height, float radius) {
    flyTo(pawn, x, y, height);
    Flight* f = things_.registry().try_get<Flight>(pawn);
    if (f != nullptr && f->phase == FlightPhase::Fly) {
        f->circle = radius;
        phase(*f, FlightPhase::Circle);
    }
}

void FlightSystem::hover(Entity pawn, float x, float y, float height) {
    flyTo(pawn, x, y, height);
    Flight* f = things_.registry().try_get<Flight>(pawn);
    if (f != nullptr && f->phase == FlightPhase::Fly) {
        phase(*f, FlightPhase::Hover);
    }
}

bool FlightSystem::land(Entity pawn, float x, float y, int level) {
    entt::registry& reg = things_.registry();
    Flight* f = reg.try_get<Flight>(pawn);
    if (f == nullptr || (f->phase != FlightPhase::Fly && f->phase != FlightPhase::Circle && f->phase != FlightPhase::Hover)) {
        return false;
    }
    // The nearest spot with the sky over it that a body fits on.
    for (int ring = 0; ring <= 10; ++ring) {
        const int around = ring == 0 ? 1 : 12;
        for (int k = 0; k < around; ++k) {
            const float a = 2.0f * kFlightPi * static_cast<float>(k) / static_cast<float>(around);
            const float px = x + static_cast<float>(ring) * 1.5f * std::cos(a);
            const float py = y + static_cast<float>(ring) * 1.5f * std::sin(a);
            const CellPos c{static_cast<int>(std::floor(px)), static_cast<int>(std::floor(py)), level};
            if (!map_.walkable(c) || map_.obstacleDm(c) != 0 || map_.isDoor(c) || !skyOver(c) || (level == 0 && !openSky(px, py)) ||
                !combat_.motion().fits(pawn, px, py, level)) {
                continue;
            }
            f->goalX = px;
            f->goalY = py;
            f->goalZ = map_.heightAt(px, py, level);
            f->goalLevel = level;
            phase(*f, FlightPhase::Land);
            return true;
        }
    }
    return false;
}

// ---- Errands of its own ---------------------------------------------------------------------------------------------

bool FlightSystem::skyOver(CellPos c) const {
    return map_.surface(c) && map_.roof(c) == Roof::None && (c.level != 0 || openSky(static_cast<float>(c.x) + 0.5f, static_cast<float>(c.y) + 0.5f));
}

bool FlightSystem::airReach(Entity pawn, AirReach& out) const {
    const FlightSpec* spec = specOf(pawn);
    if (spec == nullptr || !canFly(pawn)) {
        return false;
    }
    // As `spend` counts it: climbing is all it can do, level flight the share of that its glide costs it.
    const FlightPower p = flightPower(*spec, rules_, 0.0f);
    const float level = flightDragPower(p.best, 1.0f, p.best, spec->glideRatio) / std::max(1.0f, p.full);
    out.risePerM = 1.0f / std::max(1.0f, spec->climb * spec->tireSeconds);
    out.alongPerM = level * std::sqrt(level) / std::max(1.0f, p.best * spec->tireSeconds);
    out.breath = rules_.workBreath;
    out.mostM = rules_.workTrip;
    return true;
}

bool FlightSystem::reachesBy(const AirReach& reach, CellPos from, CellPos to) const {
    const float along = std::hypot(static_cast<float>(to.x - from.x), static_cast<float>(to.y - from.y));
    const float rise = std::max(0.0f, map_.groundHeight(to) - map_.groundHeight(from));
    return along <= reach.mostM && rise * reach.risePerM + along * reach.alongPerM <= reach.breath;
}

bool FlightSystem::reaches(Entity pawn, CellPos from, CellPos to) {
    AirReach reach;
    return airReach(pawn, reach) && reachesBy(reach, from, to);
}

bool FlightSystem::setOut(Entity pawn, CellPos to, CellPos& walk) {
    const CellPos at = cellOf(things_.registry().get<Position>(pawn));
    if (!planTrip(pawn, to)) {
        return false;
    }
    walk = at;
    if (!skyOver(at)) {
        CellPos open;
        if (!openSpot(at, open)) {
            return false;
        }
        walk = open;  // out from under the roof first
    }
    return true;
}

bool FlightSystem::openSpot(CellPos near, CellPos& out) const {
    if (!map_.surface(near)) {
        return false;
    }
    Regions& regions = map_.regions();
    for (int r = 0; r <= kFlightSpotCells; ++r) {
        float best = 1.0e9f;
        for (int dy = -r; dy <= r; ++dy) {
            const int stride = std::abs(dy) == r ? 1 : std::max(1, 2 * r);
            for (int dx = -r; dx <= r; dx += stride) {
                const CellPos c{near.x + dx, near.y + dy, near.level};
                const float d = static_cast<float>(dx * dx + dy * dy);
                if (d < best && map_.walkable(c) && map_.obstacleDm(c) == 0 && !map_.isDoor(c) && regions.canWalk(near, c) && skyOver(c)) {
                    best = d;
                    out = c;
                }
            }
        }
        if (best < 1.0e8f) {
            return true;
        }
    }
    return false;
}

bool FlightSystem::planTrip(Entity pawn, CellPos to) {
    entt::registry& reg = things_.registry();
    const FlightSpec* spec = specOf(pawn);
    CellPos spot;
    if (spec == nullptr || !things_.spawned(pawn) || aloft(pawn) || !openSpot(to, spot)) {
        return false;
    }
    if (!reg.all_of<Flight>(pawn)) {
        Flight fresh;
        fresh.stones = spec->stones;
        fresh.way = (entt::to_integral(pawn) & 1U) != 0U ? int8_t{1} : int8_t{-1};
        reg.emplace<Flight>(pawn, fresh);
    }
    reg.get<Flight>(pawn).trip = spot;
    return true;
}

bool FlightSystem::rockUnder(float x, float y, float z) const {
    const float top = map_.hasSkyLevel() ? map_.skyRocks().topAt(x, y, z + 1.0f) : std::nanf("");
    return std::isfinite(top) && top > map_.heightAt(x, y) + 10.0f;
}

bool FlightSystem::travel(Entity pawn) {
    entt::registry& reg = things_.registry();
    Flight* f = reg.try_get<Flight>(pawn);
    if (f == nullptr) {
        return false;
    }
    const Position& pos = reg.get<Position>(pawn);
    const CellPos to = f->trip;
    const float x = static_cast<float>(to.x) + 0.5f;
    const float y = static_cast<float>(to.y) + 0.5f;
    if (f->phase == FlightPhase::Ground) {
        if (map_.regions().canWalk(cellOf(pos), to)) {
            return false;  // down, and on its feet from here
        }
        const CellPos at = cellOf(pos);
        AirReach reach;
        if (!skyOver(at) || !airReach(pawn, reach)) {
            return false;
        }
        const float rise = std::max(0.0f, map_.groundHeight(to) - map_.groundHeight(at));
        const float need = rise * reach.risePerM + flightLen(x - pos.x, y - pos.y) * reach.alongPerM + rules_.tired;
        if (f->stamina < std::clamp(need, kFlightTripBreath, 0.97f)) {
            return true;  // gets its breath back first
        }
        return takeOff(pawn, x, y);
    }
    if (f->phase != FlightPhase::Fly && f->phase != FlightPhase::Circle && f->phase != FlightPhase::Hover) {
        return true;  // leaping, or coming down
    }
    const float ground = map_.heightAt(x, y, to.level);
    if (to.level == 0 && rockUnder(x, y, f->z)) {
        // Bound for a place under a rock it is over: out past the rock's side first, and down there.
        // The place chosen is kept until it is no longer good: this is worked out seldom.
        const auto clear = [&](float px, float py) {
            constexpr float kWide = 24.0f;  // room to turn while it goes down
            if (px < 2.0f || py < 2.0f || px > static_cast<float>(map_.width() - 2) || py > static_cast<float>(map_.height() - 2) || rockUnder(px, py, f->z)) {
                return false;
            }
            for (int k = 0; k < 8; ++k) {
                const float a = 2.0f * kFlightPi * static_cast<float>(k) / 8.0f;
                if (rockUnder(px + kWide * std::cos(a), py + kWide * std::sin(a), f->z)) {
                    return false;
                }
            }
            return true;
        };
        float overX = f->goalX;
        float overY = f->goalY;
        if (!clear(overX, overY)) {
            float best = 1.0e18f;
            for (int ring = 1; ring <= 28; ++ring) {
                for (int k = 0; k < 24; ++k) {
                    const float a = 2.0f * kFlightPi * static_cast<float>(k) / 24.0f;
                    const float px = x + 10.0f * static_cast<float>(ring) * std::cos(a);
                    const float py = y + 10.0f * static_cast<float>(ring) * std::sin(a);
                    const float d = flightLen(px - pos.x, py - pos.y) + 0.5f * 10.0f * static_cast<float>(ring);
                    if (d < best && clear(px, py)) {
                        best = d;
                        overX = px;
                        overY = py;
                    }
                }
            }
        }
        f->goalX = overX;
        f->goalY = overY;
        f->goalZ = map_.heightAt(overX, overY) + specOf(pawn)->cruiseHeight;
        // High enough for the hills of the rock it still has to cross.
        for (int i = 0; i <= 12; ++i) {
            const float t = static_cast<float>(i) / 12.0f;
            const float top = map_.skyRocks().topAt(pos.x + (overX - pos.x) * t, pos.y + (overY - pos.y) * t, f->z + 40.0f);
            if (std::isfinite(top) && rockUnder(pos.x, pos.y, f->z)) {
                f->goalZ = std::max(f->goalZ, top + 6.0f);
            }
        }
        f->speed = 0.0f;
        phase(*f, flightLen(overX - pos.x, overY - pos.y) < 15.0f ? FlightPhase::Hover : FlightPhase::Fly);  // over it: straight down
        return true;
    }
    if (flightLen(x - pos.x, y - pos.y) < kFlightLandFrom && f->z > ground - 0.5f && land(pawn, x, y, to.level)) {
        return true;
    }
    f->goalX = x;
    f->goalY = y;
    f->goalZ = ground + specOf(pawn)->cruiseHeight * 0.5f;
    f->speed = 0.0f;
    phase(*f, FlightPhase::Fly);
    return true;
}

void FlightSystem::settle(Entity pawn) {
    entt::registry& reg = things_.registry();
    Flight* f = reg.try_get<Flight>(pawn);
    if (f == nullptr || (f->phase != FlightPhase::Fly && f->phase != FlightPhase::Circle && f->phase != FlightPhase::Hover)) {
        return;
    }
    const Position& pos = reg.get<Position>(pawn);
    const CellPos rock{cellOf(pos).x, cellOf(pos).y, Map::kSkyLevel};
    const CellPos under{rock.x, rock.y, 0};
    if (map_.hasSkyLevel() && map_.walkable(rock) && map_.groundHeight(rock) < f->z + 0.5f && land(pawn, pos.x, pos.y, Map::kSkyLevel)) {
        return;
    }
    if (!rockUnder(pos.x, pos.y, f->z) && land(pawn, pos.x, pos.y, 0)) {
        return;
    }
    // Over a lake or a wood: on toward the nearest open ground.
    for (int r = 1; r <= kFlightSpotCells; ++r) {
        for (int k = 0; k < 16; ++k) {
            const float a = 2.0f * kFlightPi * static_cast<float>(k) / 16.0f;
            const CellPos c{under.x + static_cast<int>(std::lround(4.0f * static_cast<float>(r) * std::cos(a))), under.y + static_cast<int>(std::lround(4.0f * static_cast<float>(r) * std::sin(a))), 0};
            if (map_.walkable(c) && map_.obstacleDm(c) == 0 && skyOver(c) && !rockUnder(static_cast<float>(c.x), static_cast<float>(c.y), f->z)) {
                flyTo(pawn, static_cast<float>(c.x) + 0.5f, static_cast<float>(c.y) + 0.5f, 6.0f);
                return;
            }
        }
    }
}

int FlightSystem::hunters(Entity target) const {
    int n = 0;
    for (const auto [e, f] : things_.registry().view<const Flight>().each()) {
        (void)e;
        n += f.phase == FlightPhase::Dive && f.target == target ? 1 : 0;
    }
    return n;
}

int FlightSystem::strikeIn(Entity pawn) const {
    const Flight* f = of(pawn);
    if (f == nullptr || f->phase != FlightPhase::Dive || f->struck) {
        return 0;
    }
    const Position& pos = things_.registry().get<Position>(pawn);
    const float d = flightLen(f->aimX - pos.x, f->aimY - pos.y);
    return std::max(1, static_cast<int>(std::lround(d / std::max(2.0f, flightLen(f->vx, f->vy)) * kFlightSteps)));
}

float FlightSystem::pitchOf(const Flight& f, const FlightSpec& spec) {
    if (f.phase == FlightPhase::Ground) {
        return 0.0f;
    }
    // Upright while its wings hold it up by beating alone, flat out once they carry it.
    const float v = std::sqrt(f.vx * f.vx + f.vy * f.vy + f.vz * f.vz);
    const float s = std::clamp((v - 1.5f) / std::max(1.0f, spec.glideSpeed * 0.8f - 1.5f), 0.0f, 1.0f);
    return 0.22f + (1.42f - 0.22f) * s * s * (3.0f - 2.0f * s);
}

bool FlightSystem::dive(Entity pawn, Entity target, FlightAttack attack) {
    entt::registry& reg = things_.registry();
    Flight* f = reg.try_get<Flight>(pawn);
    const FlightSpec* spec = specOf(pawn);
    if (f == nullptr || spec == nullptr || (f->phase != FlightPhase::Fly && f->phase != FlightPhase::Circle && f->phase != FlightPhase::Hover) ||
        f->prey != kNoEntity || f->falter > 0 || !reg.valid(target) || !things_.spawned(target) || !reg.all_of<Position, Posture, Health>(target) ||
        reg.get<Health>(target).dead || reg.any_of<Held, Thrown>(target)) {
        return false;
    }
    if (!spec->talons && attack != FlightAttack::Weapon) {
        return false;  // a person's feet are no weapon, and arms gather nobody up at that speed (`fetch`)
    }
    if (attack == FlightAttack::Grab && (!open(target) || kgOf(target) > spec->carryKg || reg.any_of<Rider, Animal>(target))) {
        return false;
    }
    const Position& pos = reg.get<Position>(pawn);
    const Position& at = reg.get<Position>(target);
    if (!underSky(at)) {
        return false;
    }
    const float d = flightLen(at.x - pos.x, at.y - pos.y);
    const float h = f->z - map_.heightAt(at.x, at.y, at.level) - rideLift(reg, target) - 1.2f;
    if (h < 4.0f || d < h * 1.05f || d > h * 4.0f + 12.0f) {
        return false;
    }
    // Nothing in the way of the arc: a wall, a roof or a tree it would strike before them. (An arc of a circle, level at its end.)
    for (int i = 1; i < 10; ++i) {
        const float s = static_cast<float>(i) / 10.0f;
        const float rest = (1.0f - s) * d;
        const float radius = (d * d + h * h) / (2.0f * h);
        const float z = f->z - h + radius - std::sqrt(std::max(0.0f, radius * radius - rest * rest));
        const float x = pos.x + (at.x - pos.x) * s;
        const float y = pos.y + (at.y - pos.y) * s;
        if (topAt(x, y, z + 3.0f) > z - 0.3f || (trees_ && rest > 1.5f && trees_(x, y) > z)) {
            return false;
        }
    }
    phase(*f, FlightPhase::Dive);
    f->attack = attack;
    f->target = target;
    f->struck = false;
    f->aimX = at.x;
    f->aimY = at.y;
    f->aimZ = map_.heightAt(at.x, at.y, at.level) + 1.2f;
    ++f->attacks;
    tell(pawn, target, attack == FlightAttack::Grab ? "dive to grab" : (attack == FlightAttack::Weapon ? "dive with weapon" : "dive"), h);
    return true;
}

bool FlightSystem::dropStone(Entity pawn, Entity target, Rng& rng) {
    entt::registry& reg = things_.registry();
    Flight* f = reg.try_get<Flight>(pawn);
    const DefId stone = defs_.idOf("Things", rules_.stone);
    if (f == nullptr || f->stones <= 0 || !stone.valid() || (f->phase != FlightPhase::Fly && f->phase != FlightPhase::Circle) || f->prey != kNoEntity ||
        !reg.valid(target) || !reg.all_of<Position>(target) || !things_.spawned(target)) {
        return false;
    }
    const Position& pos = reg.get<Position>(pawn);
    const Position& at = reg.get<Position>(target);
    const float ground = map_.heightAt(at.x, at.y, at.level);
    const float h = f->z - 0.3f - ground - 1.2f;
    if (h < 4.0f || !underSky(at)) {
        return false;
    }
    // Where it would come down, let go now with the speed its thrower has; where they will be by then.
    const float t = (f->vz + std::sqrt(f->vz * f->vz + 2.0f * kFlightG * h)) / kFlightG;
    const Mover* mover = reg.try_get<Mover>(target);
    const float tx = at.x + (mover != nullptr ? mover->vx * kFlightSteps * t : 0.0f);
    const float ty = at.y + (mover != nullptr ? mover->vy * kFlightSteps * t : 0.0f);
    const float fallX = pos.x + f->vx * t;
    const float fallY = pos.y + f->vy * t;
    const float speed = flightLen(f->vx, f->vy);
    if (flightLen(fallX - tx, fallY - ty) > std::max(0.8f, speed * kFlightDt * 1.5f)) {
        return false;
    }
    --f->stones;
    const Entity shot = combat_.fireFrom(pawn, stone, pos.x, pos.y, f->z - 0.3f, 0, cellOf(pos), fallX, fallY, ground + 1.0f, 0.03f, rng);
    if (shot == kNoEntity) {
        return false;
    }
    ++f->attacks;
    f->readyAt = now() + rules_.cooldown / 2;
    tell(pawn, target, "stone", h);
    return true;
}

bool FlightSystem::take(Entity pawn, Entity body, bool keep) {
    entt::registry& reg = things_.registry();
    const FlightSpec* spec = specOf(pawn);
    if (spec == nullptr || !spec->holds() || !reg.valid(body) || !reg.all_of<Thing>(body) || kgOf(body) > spec->carryKg) {
        return false;
    }
    if (spec->arms && aloft(pawn)) {
        return false;  // it gathers them up off the ground, standing
    }
    if (!reg.all_of<Flight>(pawn)) {
        Flight fresh;
        fresh.stones = spec->stones;
        reg.emplace<Flight>(pawn, fresh);
    }
    if (reg.get<Flight>(pawn).prey != kNoEntity || !thrown_.seize(body, pawn, 0.35f)) {
        return false;
    }
    Flight& f = reg.get<Flight>(pawn);
    f.prey = body;
    f.gripHurt = 0.0f;
    f.hitPoints = hitPoints(pawn);
    f.dropAt = keep ? 0 : now() + rules_.dropSteps;
    f.gripUntil = now() + (spec->arms ? rules_.armsSteps : rules_.gripSteps);
    f.layAt = 0;
    f.heavyUntil = f.phase != FlightPhase::Ground ? f.gripUntil + rules_.gripSlowSteps : 0;
    if (spec->arms) {
        const Position& pos = reg.get<Position>(pawn);
        const Position& at = reg.get<Position>(body);
        if (flightLen(at.x - pos.x, at.y - pos.y) > 0.05f) {
            f.yaw = std::atan2(at.y - pos.y, at.x - pos.x);
        }
    }
    ++lifts_;
    return true;
}

bool FlightSystem::fetch(Entity pawn, Entity target) {
    entt::registry& reg = things_.registry();
    Flight* f = reg.try_get<Flight>(pawn);
    const FlightSpec* spec = specOf(pawn);
    if (f == nullptr || spec == nullptr || !spec->arms || (f->phase != FlightPhase::Fly && f->phase != FlightPhase::Circle && f->phase != FlightPhase::Hover) ||
        f->prey != kNoEntity || !reg.valid(target) || !things_.spawned(target) || !reg.all_of<Position, Health, Thing>(target) || reg.get<Health>(target).dead ||
        reg.any_of<Held, Thrown, Rider, Mount, Animal>(target) || !open(target) || kgOf(target) > spec->carryKg) {
        return false;
    }
    const Position& pos = reg.get<Position>(pawn);
    const Position at = reg.get<Position>(target);
    if (!underSky(at)) {
        return false;
    }
    // A place to stand beside them, on the side it comes from if there is room.
    const float from = std::atan2(pos.y - at.y, pos.x - at.x);
    for (int k = 0; k < 8; ++k) {
        const float a = from + static_cast<float>((k + 1) / 2) * (k % 2 == 0 ? 1.0f : -1.0f) * kFlightPi / 4.0f;
        const float px = at.x + kFlightBeside * std::cos(a);
        const float py = at.y + kFlightBeside * std::sin(a);
        const CellPos c{static_cast<int>(std::floor(px)), static_cast<int>(std::floor(py)), at.level};
        if (!map_.inBounds(c) || !map_.walkable(c) || map_.obstacleDm(c) != 0 || map_.isDoor(c) || !skyOver(c) || (at.level == 0 && !openSky(px, py)) ||
            !combat_.motion().fits(pawn, px, py, at.level)) {
            continue;
        }
        f->goalX = px;
        f->goalY = py;
        f->goalZ = map_.heightAt(px, py, at.level);
        f->goalLevel = at.level;
        phase(*f, FlightPhase::Land);
        f->attack = FlightAttack::Grab;
        f->target = target;
        ++f->attacks;
        tell(pawn, target, "down to fetch", f->lift);
        return true;
    }
    return false;
}

// On the ground beside whom it came down for: up into its arms with them, if they still can't help it.
void FlightSystem::gather(Entity pawn, Flight& f) {
    entt::registry& reg = things_.registry();
    const Entity target = std::exchange(f.target, kNoEntity);
    f.attack = FlightAttack::None;
    f.readyAt = now() + rules_.cooldown;
    if (!reg.valid(target) || !things_.spawned(target) || !reg.all_of<Position, Health>(target) || reg.get<Health>(target).dead || !open(target)) {
        return;
    }
    const Position& pos = reg.get<Position>(pawn);
    const Position& at = reg.get<Position>(target);
    if (at.level == pos.level && flightLen(at.x - pos.x, at.y - pos.y) <= kFlightArmsReach && take(pawn, target, false)) {
        tell(pawn, target, "lifted", 0.0f);
    }
}

bool FlightSystem::launch(Entity pawn, float x, float y, float z, float vx, float vy) {
    entt::registry& reg = things_.registry();
    const FlightSpec* spec = specOf(pawn);
    if (spec == nullptr || !canFly(pawn) || !things_.spawned(pawn) || !reg.all_of<Position, Mover, Posture, Health>(pawn) || health_.incapacitated(pawn)) {
        return false;
    }
    Flight& f = reg.get_or_emplace<Flight>(pawn);
    if (f.phase != FlightPhase::Ground || f.prey != kNoEntity) {
        return false;
    }
    Position& pos = reg.get<Position>(pawn);
    pos.x = x;
    pos.y = y;
    pos.level = 0;
    f.stones = spec->stones;
    phase(f, FlightPhase::Fly);
    f.z = z;
    f.lift = std::max(0.0f, z - map_.heightAt(x, y));
    f.vx = vx;
    f.vy = vy;
    f.vz = 0.0f;
    f.yaw = std::atan2(vy, vx);
    f.goalX = x + vx * 4.0f;
    f.goalY = y + vy * 4.0f;
    f.goalZ = topAt(x, y, z) + spec->cruiseHeight;
    f.speed = 0.0f;
    f.hitPoints = hitPoints(pawn);
    tell(pawn, kNoEntity, "take off", f.lift);
    return true;
}

void FlightSystem::putDown(Entity pawn) {
    Flight* f = things_.registry().try_get<Flight>(pawn);
    const FlightSpec* spec = specOf(pawn);
    if (f == nullptr || f->prey == kNoEntity) {
        return;
    }
    if (f->phase != FlightPhase::Ground || spec == nullptr || !spec->arms) {
        letGo(pawn);
    } else if (f->layAt == 0) {
        f->layAt = now();
    }
}

void FlightSystem::keep(Entity pawn) {
    Flight* f = things_.registry().try_get<Flight>(pawn);
    if (f != nullptr && f->prey != kNoEntity) {
        f->dropAt = 0;
    }
}

void FlightSystem::letGo(Entity pawn) {
    Flight* f = things_.registry().try_get<Flight>(pawn);
    if (f == nullptr || f->prey == kNoEntity) {
        return;
    }
    const Entity prey = std::exchange(f->prey, kNoEntity);
    f->dropAt = f->gripUntil = f->heavyUntil = f->layAt = 0;
    const float vx = f->vx;
    const float vy = f->vy;
    const float vz = f->vz;
    ++drops_;
    thrown_.release(prey, vx, vy, vz, pawn);
}

// ---- The flying itself ----------------------------------------------------------------------------------------------

// One step of ordinary flight toward a point, changing its speed only.
void FlightSystem::wing(Flight& f, const FlightSpec& spec, float load, const Position& pos, float wantX, float wantY, float wantZ,
                        float wantSpeed, bool slow) {
    const FlightPower p = flightPower(spec, rules_, load);
    const float strength = f.falter > 0 ? 0.0f : (f.stamina > 0.0f ? 1.0f : rules_.spentShare);
    const float dx = wantX - pos.x;
    const float dy = wantY - pos.y;
    const float d = flightLen(dx, dy);
    const float v = flightLen(f.vx, f.vy);
    float ahead = 0.0f;   // m/s each second gathered along its way
    float bears = 1.0f;   // times its weight
    float next = v;
    if (v > p.stall && !(slow && d < v * 1.6f)) {
        // On the wing: it rolls into its turn, and the turn follows from the roll.
        const float off = d > 0.5f ? flightWrap(std::atan2(dy, dx) - f.yaw) : 0.0f;
        const float most = std::min(spec.turnLoad, (v / p.stall) * (v / p.stall));
        const float side = kFlightG * std::sqrt(std::max(0.0f, most * most - 1.0f));
        const float want = std::clamp(off * v * 1.6f, -side, side);
        f.bank = flightToward(f.bank, std::atan(want / kFlightG), rules_.rollRate * kFlightDt);
        bears = 1.0f / std::max(0.2f, std::cos(f.bank));
        f.yaw = flightWrap(f.yaw + kFlightG * std::tan(f.bank) / v * kFlightDt);
        const float asked = slow ? std::min(wantSpeed, std::max(p.stall * 0.8f, std::sqrt(rules_.accel * 1.2f * d))) : wantSpeed;
        ahead = std::clamp((asked - v) * 1.5f, -rules_.accel, rules_.accel);
        next = v + ahead * kFlightDt;
        f.vx = next * std::cos(f.yaw);
        f.vy = next * std::sin(f.yaw);
    } else {
        // Slow: held up by its wings, it can go any way.
        const float asked = d < 0.05f ? 0.0f : std::min(wantSpeed, slow ? std::sqrt(rules_.accel * 1.0f * d) : wantSpeed);
        float ax = (d > 0.05f ? dx / d * asked : 0.0f) - f.vx;
        float ay = (d > 0.05f ? dy / d * asked : 0.0f) - f.vy;
        const float a = flightLen(ax, ay);
        const float take = std::min(1.0f, rules_.accel * kFlightDt / std::max(1.0e-4f, a));
        ax *= take;
        ay *= take;
        const float side = (-ax * std::sin(f.yaw) + ay * std::cos(f.yaw)) / kFlightDt;
        f.bank = flightToward(f.bank, std::atan(side / kFlightG), rules_.rollRate * kFlightDt);
        f.vx += ax;
        f.vy += ay;
        next = flightLen(f.vx, f.vy);
        if (next > 0.8f && d > 0.8f) {
            f.yaw = flightWrap(f.yaw + std::clamp(flightWrap(std::atan2(f.vy, f.vx) - f.yaw), -rules_.hoverTurn * kFlightDt, rules_.hoverTurn * kFlightDt));
        }
    }
    // Up or down, as fast as its strength allows after the rest.
    const float most = 7.0f * kFlightDt;
    const float climb = std::clamp((wantZ - f.z) * 0.9f, -5.0f, std::max(0.05f, p.climb));
    const float held = next >= p.stall ? flightDragPower(next, bears, p.best, spec.glideRatio)
                                       : p.hover + (flightDragPower(p.stall, bears, p.best, spec.glideRatio) - p.hover) * (next / p.stall);
    float up = flightToward(f.vz, climb, most);
    float need = held + kFlightG * up + next * ahead;
    const float can = p.full * strength;
    if (need > can) {
        const float sinks = (can - held - next * std::min(0.0f, ahead)) / kFlightG;
        up = flightToward(f.vz, std::max(-7.0f, std::min(climb, sinks)), most * 1.4f);
        need = can;
    }
    f.vz = up;
    const float flap = std::clamp(need / std::max(1.0f, p.full), 0.0f, 1.0f);
    f.flap += ((flap < 0.06f ? 0.0f : flap) - f.flap) * 0.18f;
    f.spread = flightToward(f.spread, 1.0f, 0.08f);
}

// Over whom it has just taken: it stops, its wings beating, until its feet have their hold.
void FlightSystem::hold(Flight& f, const Position& pos) const {
    const float slows = 1.0f - 4.5f * kFlightDt;
    f.vx *= slows;
    f.vy *= slows;
    // Its feet at their shoulders, whoever they stand or lie over.
    const float over = map_.heightAt(pos.x, pos.y, pos.level) + 0.8f;
    f.vz = flightToward(f.vz, std::clamp((over - f.z) * 4.0f, -3.0f, 2.0f), 14.0f * kFlightDt);
    f.bank = flightToward(f.bank, 0.0f, rules_.rollRate * kFlightDt);
    f.flap += (0.85f - f.flap) * 0.2f;
    f.spread = flightToward(f.spread, 1.0f, 0.08f);
}

// Getting away with somebody: up and on at `gripSlow` of what it could do with them, beating all it has, until it has its
// height or its time is up and it is on the wing again.
void FlightSystem::haul(Flight& f, const FlightSpec& spec, float load, const Position& pos, float wantX, float wantY, float wantZ) const {
    const FlightPower p = flightPower(spec, rules_, load);
    const float dx = wantX - pos.x;
    const float dy = wantY - pos.y;
    const float d = flightLen(dx, dy);
    const bool misses = f.falter > 0;
    const float strength = rules_.gripSlow * (f.stamina > 0.0f ? 1.0f : rules_.spentShare);
    const float asked = misses || d < 0.5f ? 0.0f : std::min(p.best * strength, std::sqrt(rules_.accel * d));
    const float off = d > 0.5f ? flightWrap(std::atan2(dy, dx) - f.yaw) : 0.0f;
    const float turn = std::clamp(off * 2.0f, -rules_.hoverTurn * rules_.gripSlow, rules_.hoverTurn * rules_.gripSlow);
    f.yaw = flightWrap(f.yaw + turn * kFlightDt);
    const float v = flightLen(f.vx, f.vy);
    const float next = flightToward(v, asked * std::max(0.0f, std::cos(off)), rules_.accel * rules_.gripSlow * kFlightDt);
    f.vx = next * std::cos(f.yaw);
    f.vy = next * std::sin(f.yaw);
    f.bank = flightToward(f.bank, std::atan(turn * next / kFlightG), rules_.rollRate * kFlightDt);
    const float climb = misses ? -1.0f : std::clamp((wantZ - f.z) * 0.9f, -1.5f, std::max(0.7f, p.climb) * strength);
    f.vz = flightToward(f.vz, climb, 4.0f * kFlightDt);
    f.flap += (1.0f - f.flap) * 0.18f;
    f.spread = flightToward(f.spread, 1.0f, 0.08f);
    if (f.z >= wantZ - 0.3f) {
        f.heavyUntil = 0;
    }
}

void FlightSystem::leap(Flight& f, const FlightSpec& spec, float load, const Position& pos) {
    const FlightPower p = flightPower(spec, rules_, load);
    f.spread = flightToward(f.spread, 1.0f, 1.2f / static_cast<float>(std::max(1, rules_.crouchSteps)));
    if (f.step < rules_.crouchSteps) {
        f.vx = f.vy = f.vz = 0.0f;
        return;
    }
    const bool heavy = now() < f.heavyUntil;
    const float light = p.climb / std::max(0.1f, spec.climb) * (heavy ? rules_.gripSlow : 1.0f);
    if (f.step == rules_.crouchSteps) {
        const float ahead = rules_.leapAhead * (heavy ? rules_.gripSlow : 1.0f);
        f.vx = std::cos(f.yaw) * ahead;
        f.vy = std::sin(f.yaw) * ahead;
        f.vz = rules_.leapUp * (0.4f + 0.6f * light);
        if (heavy) {
            f.vz *= rules_.gripSlow;
            f.flap = 1.0f;
            phase(f, FlightPhase::Fly);  // off the ground: the rest is hauling (haul)
            return;
        }
    }
    // The leap carries it off the ground, and all its strength into its wings after that.
    const float v = flightLen(f.vx, f.vy);
    const float faster = std::min(p.best, v + rules_.accel * 0.8f * kFlightDt);
    f.vx = std::cos(f.yaw) * faster;
    f.vy = std::sin(f.yaw) * faster;
    const float up = std::max(0.7f, p.climb) * (f.falter > 0 ? -1.0f : 1.0f);
    f.vz = f.vz > up ? std::max(up, f.vz - 4.5f * kFlightDt) : f.vz + std::min(up - f.vz, 4.0f * kFlightDt);
    f.flap += (1.0f - f.flap) * 0.3f;
    if (f.z + 0.01f >= map_.heightAt(pos.x, pos.y, pos.level) + rules_.airborne) {
        phase(f, FlightPhase::Fly);
    }
}

void FlightSystem::pullOut(Flight& f, const FlightSpec& spec, float load, const Position& pos) {
    const FlightPower p = flightPower(spec, rules_, load);
    const float s = std::max(0.5f, std::sqrt(f.vx * f.vx + f.vy * f.vy + f.vz * f.vz));
    if (s < p.best * 1.08f || f.lift >= spec.cruiseHeight || f.step > 120 || f.prey != kNoEntity) {
        phase(f, FlightPhase::Fly);
        wing(f, spec, load, pos, pos.x + 12.0f * std::cos(f.yaw), pos.y + 12.0f * std::sin(f.yaw), f.z + 4.0f, p.best, false);
        return;
    }
    // Speed back into height: up as steeply as its wings bear.
    float slope = std::asin(std::clamp(f.vz / s, -1.0f, 1.0f));
    slope = flightToward(slope, 0.6f, kFlightG * (spec.turnLoad - 1.0f) / s * kFlightDt);
    const float lost = kFlightG * std::sin(slope) + flightDragPower(s, 1.4f, p.best, spec.glideRatio) / s;
    const float left = std::max(p.stall, s - lost * kFlightDt);
    f.bank = flightToward(f.bank, 0.0f, rules_.rollRate * kFlightDt);
    f.vx = left * std::cos(slope) * std::cos(f.yaw);
    f.vy = left * std::cos(slope) * std::sin(f.yaw);
    f.vz = left * std::sin(slope);
    f.flap += (0.0f - f.flap) * 0.2f;
    f.spread = flightToward(f.spread, 1.0f, 0.09f);
}

void FlightSystem::comeDown(Flight& f, const FlightSpec& spec, float load, const Position& pos) {
    const float d = flightLen(f.goalX - pos.x, f.goalY - pos.y);
    const FlightPower p = flightPower(spec, rules_, load);
    // In on a slope, then the wings spread wide and beating it stops over the spot and lets itself down.
    float z = f.goalZ + std::max(0.0f, d - 0.6f) * 0.55f;
    if (d > 1.2f) {
        z = std::max(z, topAt(pos.x + f.vx * 0.5f, pos.y + f.vy * 0.5f, f.z + 1.0f) + 1.2f);
    }
    wing(f, spec, load, pos, f.goalX, f.goalY, d > 30.0f ? std::max(z, f.z - 3.0f) : z, d > 14.0f ? p.best : p.stall * 1.05f, true);
    const float over = f.z - f.goalZ;
    if (d < 2.5f) {
        const float gentle = -std::clamp(over * 1.1f, 0.5f, 3.0f);
        f.vz = std::max(f.vz, gentle);
        if (d < 0.9f && over < 3.0f) {
            f.vz = std::min(f.vz, -0.5f);  // it doesn't hang about over the spot, however tired
        }
    }
}

void FlightSystem::diveStep(Entity pawn, Flight& f, const FlightSpec& spec, float load, const Position& pos, Rng& rng) {
    entt::registry& reg = things_.registry();
    const Entity target = f.target;
    const bool there = reg.valid(target) && things_.spawned(target) && reg.all_of<Position, Health>(target) && !reg.get<Health>(target).dead &&
                       !reg.any_of<Held, Thrown>(target);
    const auto away = [&](const char* why) {
        if (why != nullptr) {
            tell(pawn, target, why, 0.0f);
        }
        phase(f, f.prey != kNoEntity ? FlightPhase::Fly : FlightPhase::PullOut);
        f.attack = FlightAttack::None;
        f.target = kNoEntity;
        f.readyAt = now() + rules_.cooldown + static_cast<int64_t>(rng.below(static_cast<uint32_t>(rules_.cooldownMore)));
    };
    if (!there || f.step > kFlightDiveMost || f.falter > 0) {
        away(nullptr);
        pullOut(f, spec, load, pos);
        return;
    }
    const FlightPower p = flightPower(spec, rules_, load);
    const Position at = reg.get<Position>(target);
    float d = flightLen(f.aimX - pos.x, f.aimY - pos.y);
    const float level = std::max(2.0f, flightLen(f.vx, f.vy));
    if (d / level * kFlightSteps > static_cast<float>(rules_.aimSteps)) {
        // It keeps its eyes on them, and aims at where they will be; from here on its way is set.
        const Mover* mover = reg.try_get<Mover>(target);
        const float t = std::min(1.5f, d / level);
        f.aimX = at.x + (mover != nullptr ? mover->vx * kFlightSteps * t : 0.0f);
        f.aimY = at.y + (mover != nullptr ? mover->vy * kFlightSteps * t : 0.0f);
        if (f.attack == FlightAttack::Weapon) {
            // Past them on her left, so that the hand with the weapon reaches them and her body doesn't fly through theirs.
            f.aimX += std::sin(f.yaw) * rules_.passBeside;
            f.aimY -= std::cos(f.yaw) * rules_.passBeside;
        }
        const bool lying = health_.incapacitated(target) || reg.all_of<KnockedDown>(target);
        // Talons go for the chest, a hand's weapon for the head with the feet passing beside it, a grab for the shoulders.
        const float up = lying ? 0.35f : (f.attack == FlightAttack::Grab ? 1.35f : (f.attack == FlightAttack::Weapon ? 0.95f : 1.05f));
        f.aimZ = map_.heightAt(at.x, at.y, at.level) + rideLift(reg, target) + up;
        d = flightLen(f.aimX - pos.x, f.aimY - pos.y);
    }
    float s = std::max(p.stall, std::sqrt(f.vx * f.vx + f.vy * f.vy + f.vz * f.vz));
    // The arc that ends level at the aim: its slope anywhere is twice the slope of the straight line there.
    const float h = f.z - f.aimZ;
    const float want = std::clamp(2.0f * std::atan2(h, std::max(d, 0.4f)), -0.35f, rules_.slopeMost);
    float slope = std::asin(std::clamp(-f.vz / s, -1.0f, 1.0f));
    slope = flightToward(slope, want, kFlightG * spec.turnLoad / s * kFlightDt);
    const float off = d > 1.0f ? flightWrap(std::atan2(f.aimY - pos.y, f.aimX - pos.x) - f.yaw) : 0.0f;
    const float turn = std::clamp(off * 5.0f, -kFlightG * spec.turnLoad / s, kFlightG * spec.turnLoad / s);
    f.yaw = flightWrap(f.yaw + turn * kFlightDt);
    f.bank = flightToward(f.bank, std::atan(turn * s / kFlightG) * 0.8f, rules_.rollRate * kFlightDt);
    const bool steep = slope > 0.3f;
    const float drag = flightDragPower(s, steep ? 0.6f : 1.5f, p.best, spec.glideRatio) / s * (steep ? rules_.tuckedDrag : 1.0f);
    s += (kFlightG * std::sin(slope) - drag + (s < p.best ? 3.0f : 0.0f)) * kFlightDt;
    s = std::clamp(s, p.stall, spec.maxSpeed);
    f.flap += ((s < p.best ? 0.7f : 0.0f) - f.flap) * 0.2f;
    f.spread = flightToward(f.spread, steep ? 0.35f : 0.9f, 0.06f);
    f.vx = s * std::cos(slope) * std::cos(f.yaw);
    f.vy = s * std::cos(slope) * std::sin(f.yaw);
    f.vz = -s * std::sin(slope);
    const float toX = at.x - pos.x;
    const float toY = at.y - pos.y;
    const float reach = rules_.strikeReach + flightLen(f.vx, f.vy) * kFlightDt * 0.5f;
    if (!f.struck && flightLen(toX, toY) <= reach && std::fabs(h) < 1.3f) {
        f.struck = true;
        f.blow = f.attack;
        f.blowAt = now();
        contact(pawn, f, spec, rng);
        if (!reg.valid(pawn) || !reg.all_of<Flight>(pawn) || f.phase != FlightPhase::Dive) {
            return;
        }
        away(nullptr);
        return;
    }
    const bool past = toX * std::cos(f.yaw) + toY * std::sin(f.yaw) < -0.4f && d < 6.0f;
    if (past || d < 0.4f) {
        away("miss");
    }
}

// The feet or the blade arrive.
void FlightSystem::contact(Entity pawn, Flight& f, const FlightSpec& spec, Rng& rng) {
    entt::registry& reg = things_.registry();
    const Entity target = f.target;
    const bool able = !health_.incapacitated(target) && !reg.any_of<KnockedDown, Stunned>(target);
    if (f.attack == FlightAttack::Grab && !open(target)) {
        f.attack = f.blow = FlightAttack::Talons;  // back on their feet since she set out: they are struck like anybody else
    }
    // Who never saw it coming seldom gets out of the way.
    float dodge = std::clamp(0.02f * static_cast<float>(melee_.meleeSkill(target)), 0.0f, 0.35f);
    if (const Posture* them = reg.try_get<Posture>(target); them != nullptr) {
        const float from = std::atan2(-f.vy, -f.vx);  // the way it came from
        dodge *= std::fabs(flightWrap(from - std::atan2(them->facingY, them->facingX))) >= rules_.behindFrom ? rules_.dodgeBehind : 1.0f;
    }
    if (combat_.rollLocked(target) || (able && f.attack != FlightAttack::Grab && rng.unit() < dodge)) {
        tell(pawn, target, "dodged", 0.0f);
        return;
    }
    const float s = std::sqrt(f.vx * f.vx + f.vy * f.vy + f.vz * f.vz);
    const float harder = 1.0f + rules_.speedPower * std::max(0.0f, s - rules_.runSpeed);
    ++strikes_;
    const DefId talons = health_.damageTypeId(spec.talonDamage);
    if (f.attack == FlightAttack::Weapon) {
        DefId type;
        float power = 0.0f;
        float penetration = 0.0f;
        if (melee_.passingBlow(pawn, type, power, penetration)) {
            strikeBlow(pawn, target, type, power * harder, penetration * harder, f.z + 0.8f, rng);
            f.vx *= 0.9f;
            f.vy *= 0.9f;
            return;
        }
    }
    if (!spec.talons) {
        return;  // the weapon was lost on the way down
    }
    if (f.attack == FlightAttack::Grab && !reg.any_of<Rider, Mount>(target) && kgOf(target) <= spec.carryKg) {
        strikeBlow(pawn, target, talons, spec.talonPower * 0.35f, spec.talonPenetration, f.z, rng);
        if (reg.valid(target) && reg.all_of<Health>(target) && !reg.get<Health>(target).dead && thrown_.seize(target, pawn, std::max(0.5f, f.lift - 0.7f))) {
            // One body now, going as fast as the two of them together do; it beats all it can to stay up.
            const float share = std::max(spec.bodyKg / (spec.bodyKg + kgOf(target)), 0.55f);
            f.vx *= share;
            f.vy *= share;
            f.vz = std::max(f.vz, 0.4f);
            f.prey = target;
            f.gripHurt = 0.0f;
            f.dropAt = now() + rules_.dropSteps;
            f.gripUntil = now() + rules_.gripSteps;
            f.heavyUntil = f.gripUntil + rules_.gripSlowSteps;
            ++lifts_;
            tell(pawn, target, "lifted", s);
        }
        return;
    }
    strikeBlow(pawn, target, talons, spec.talonPower * harder, spec.talonPenetration, f.z, rng);
    // The two of them share the speed she came with; her legs push her up and off them.
    const float kept = std::max(spec.bodyKg / (spec.bodyKg + kgOf(target)), 0.45f);
    f.vx *= kept;
    f.vy *= kept;
    f.vz = std::max(f.vz, kFlightKickOff);
    if (reg.valid(target) && reg.all_of<Health, Position>(target) && !health_.incapacitated(target) && !reg.any_of<Rider, KnockedDown>(target)) {
        // Her whole weight at that speed: whoever is not much heavier goes over.
        if (s * spec.bodyKg / (spec.bodyKg + kgOf(target)) > 4.5f) {
            const Position& pos = reg.get<Position>(pawn);
            combat_.knockDown(target, HitFrom{true, pos.x, pos.y, true}, rules_.knockForce * harder);
        }
    }
}

// A melee blow like any other: on a part, through its armour, with the wound, the blood and the sound those have.
bool FlightSystem::strikeBlow(Entity pawn, Entity target, DefId type, float power, float penetration, float z, Rng& rng) {
    entt::registry& reg = things_.registry();
    if (!type.valid() || power <= 0.0f) {
        return false;
    }
    const auto& parts = type == health_.damageTypeId(specOf(pawn)->talonDamage) ? kFlightTalonParts : kFlightBlowParts;
    int part = combat_.hitboxPart(target, parts[rng.below(4)]);
    if (part >= 0 && !health_.hasPart(target, part)) {
        part = combat_.hitboxPart(target, "torso");
    }
    const Position from = reg.get<Position>(pawn);
    const Position at = reg.get<Position>(target);
    const HitFrom way{true, from.x, from.y, true};
    Event e;
    e.type = EventType::MeleeHit;
    e.thing = pawn;
    e.def = reg.get<Thing>(pawn).def;
    e.target = target;
    e.hit = ProjectileHitKind::Pawn;
    e.x = at.x;
    e.y = at.y;
    e.z = z;
    e.cell = cellOf(at);
    e.message = "hit";
    e.amount = power;
    if (part < 0) {
        combat_.noteHurt(target, pawn);
        if (events_ != nullptr) {
            events_->push_back(std::move(e));
        }
        health_.applyDamage(target, type, power, -1, rng);
        return true;
    }
    const uint64_t seed = (static_cast<uint64_t>(rng.next()) << 32) ^ rng.next();
    const PawnHitResult result = combat_.hitPawn(target, part, type, power, penetration, seed, way);
    e.part = result.part;
    if (result.deflected) {
        e.hit = ProjectileHitKind::Armor;
        e.message = "deflected";
        e.stopped = power;
        e.amount = 0.0f;
    } else {
        e.amount = result.amount;
    }
    if (events_ != nullptr) {
        events_->push_back(std::move(e));
    }
    combat_.noteHurt(target, pawn);
    if (!result.deflected) {
        health_.applyHit(target, result.damageType, result.amount, result.part);
        if (reg.valid(target) && reg.all_of<Health>(target) && !reg.get<Health>(target).dead) {
            combat_.jolt(target, result.part, result.damageType, power, result.amount, way);
        }
    }
    combat_.wearApparel(target, result);
    return true;
}

// Whoever hangs from its feet goes where it goes.
void FlightSystem::carry(Entity pawn, Flight& f, const FlightSpec& spec, Rng& rng) {
    entt::registry& reg = things_.registry();
    const Entity prey = f.prey;
    const bool there = reg.valid(prey) && things_.spawned(prey) && reg.all_of<Position, Held>(prey) && reg.get<Held>(prey).by == pawn;
    if (!there) {
        f.prey = kNoEntity;
        f.dropAt = f.gripUntil = f.heavyUntil = f.layAt = 0;
        return;
    }
    const Position& pos = reg.get<Position>(pawn);
    Position& at = reg.get<Position>(prey);
    // On the ground its catch lies at its feet; in the air it trails a little behind them.
    const float held = holdShare(pawn);
    if (spec.arms) {
        // In its arms: from where they lay, up against its chest, and ahead of it wherever it turns.
        if (f.phase == FlightPhase::Ground) {
            Posture& posture = reg.get<Posture>(pawn);
            if (gripping(pawn)) {
                posture.facingX = std::cos(f.yaw);
                posture.facingY = std::sin(f.yaw);
            } else {
                f.yaw = std::atan2(posture.facingY, posture.facingX);
            }
        }
        const float ahead = kFlightBeside + (spec.armsAhead - kFlightBeside) * held;
        const float share = held < 1.0f ? 0.2f : 1.0f;
        at.x += (pos.x + std::cos(f.yaw) * ahead - at.x) * share;
        at.y += (pos.y + std::sin(f.yaw) * ahead - at.y) * share;
        reg.get<Held>(prey).z = f.lift + 0.3f + (spec.armsUp - 0.3f) * held;
    } else {
        const float behind = std::clamp(flightLen(f.vx, f.vy) * 0.03f, 0.0f, 0.35f);
        at.x = pos.x - std::cos(f.yaw) * behind;
        at.y = pos.y - std::sin(f.yaw) * behind;
        reg.get<Held>(prey).z = std::max(0.35f, f.lift - 0.7f);
    }
    at.level = pos.level;
    if (Mover* mover = reg.try_get<Mover>(prey)) {
        mover->path.clear();
        mover->next = 0;
        mover->vx = mover->vy = 0.0f;
    }
    if (f.layAt > 0 && now() >= f.layAt + rules_.laySteps) {
        f.vx = f.vy = f.vz = 0.0f;
        tell(pawn, prey, "laid down", 0.0f);
        letGo(pawn);
        return;
    }
    const bool kept = f.dropAt == 0;
    if (kept && !reg.all_of<Kidnapped>(prey) && f.layAt == 0) {
        putDown(pawn);  // the raid has given them up
        return;
    }
    if (f.gripHurt >= rules_.letGo) {
        tell(pawn, prey, "let go", f.gripHurt);
        letGo(pawn);
        return;
    }
    if (kept || f.phase == FlightPhase::Ground) {
        return;
    }
    if (now() % 30 == 0 && !health_.incapacitated(prey) && rng.unit() < rules_.struggle) {
        tell(pawn, prey, "kicked free", f.lift);
        letGo(pawn);
        return;
    }
    if (f.z - topAt(pos.x, pos.y, f.z + 1.0f) - (spec.arms ? -spec.armsUp : 0.7f) >= rules_.dropHeight || now() >= f.dropAt) {
        tell(pawn, prey, "dropped", f.lift);
        letGo(pawn);
    }
}

void FlightSystem::spend(Flight& f, const FlightSpec& spec, bool resting) const {
    if (resting) {
        f.stamina = std::min(1.0f, f.stamina + kFlightDt / spec.restSeconds);
        return;
    }
    if (f.flap < 0.12f) {
        f.stamina = std::min(1.0f, f.stamina + rules_.glideRest * kFlightDt / spec.restSeconds);
    } else {
        f.stamina = std::max(0.0f, f.stamina - f.flap * std::sqrt(f.flap) * kFlightDt / spec.tireSeconds);
    }
}

void FlightSystem::touchDown(Entity pawn, Flight& f) {
    entt::registry& reg = things_.registry();
    Position& pos = reg.get<Position>(pawn);
    pos.x = f.goalX;
    pos.y = f.goalY;
    pos.level = f.goalLevel;
    f.z = map_.heightAt(pos.x, pos.y, pos.level);
    f.lift = 0.0f;
    f.vx = f.vy = f.vz = 0.0f;
    f.bank = f.flap = f.spread = 0.0f;
    f.goalLevel = 0;
    f.stones = specOf(pawn)->stones;
    phase(f, FlightPhase::Ground);
    if (Mover* mover = reg.try_get<Mover>(pawn)) {
        mover->path.clear();
        mover->next = 0;
        mover->vx = mover->vy = 0.0f;
    }
    tell(pawn, kNoEntity, "landed", 0.0f);
    if (f.attack == FlightAttack::Grab) {
        gather(pawn, f);
    }
}

// Off its wings: from here it is a body in the air like any other.
void FlightSystem::fall(Entity pawn, Flight& f) {
    entt::registry& reg = things_.registry();
    letGo(pawn);
    const float up = f.lift + kFlightBodyUp;
    const bool high = f.lift > 0.35f;
    const float vx = f.vx;
    const float vy = f.vy;
    const float vz = f.vz;
    if (things_.spawned(pawn)) {
        tell(pawn, kNoEntity, "falls", f.lift);
    }
    f.bank = f.flap = f.spread = 0.0f;
    f.vx = f.vy = f.vz = 0.0f;
    f.lift = 0.0f;
    f.attack = FlightAttack::None;
    f.target = kNoEntity;
    phase(f, FlightPhase::Ground);
    if (high && things_.spawned(pawn) && reg.all_of<Position>(pawn) && !health_.gibbed(pawn)) {
        thrown_.fling(pawn, vx, vy, vz, up, ThrowCause::Flight, kNoEntity);
    }
}

void FlightSystem::move(Entity pawn, Flight& f, const FlightSpec& spec, float load, Rng& rng) {
    entt::registry& reg = things_.registry();
    const Position pos = reg.get<Position>(pawn);
    const FlightPower p = flightPower(spec, rules_, load);
    const bool still = f.phase == FlightPhase::TakeOff || f.phase == FlightPhase::Dive || f.phase == FlightPhase::PullOut || f.phase == FlightPhase::Land;
    if (f.phase == FlightPhase::TakeOff) {
        leap(f, spec, load, pos);
        if (f.step == rules_.crouchSteps && pos.level != 0) {
            reg.get<Position>(pawn).level = 0;  // off the rock it stood on
        }
    } else if (f.phase == FlightPhase::Dive) {
        diveStep(pawn, f, spec, load, pos, rng);
    } else if (f.phase == FlightPhase::PullOut) {
        pullOut(f, spec, load, pos);
    } else if (f.phase == FlightPhase::Land) {
        comeDown(f, spec, load, pos);
        // Whom it is coming down for is up again, or somebody else has them: back into the air.
        const Entity lost = f.attack == FlightAttack::Grab ? f.target : kNoEntity;
        const bool gone = lost != kNoEntity && (!reg.valid(lost) || !reg.all_of<Position>(lost) || reg.any_of<Held, Thrown>(lost) || !open(lost) ||
                                                flightLen(reg.get<Position>(lost).x - f.goalX, reg.get<Position>(lost).y - f.goalY) > kFlightArmsReach);
        if (gone && f.lift > 1.0f) {
            f.attack = FlightAttack::None;
            f.target = kNoEntity;
            f.readyAt = now() + rules_.cooldown;
        }
        if (f.step > kFlightLandMost || (gone && f.lift > 1.0f)) {
            phase(f, FlightPhase::Fly);
        }
    } else if (f.prey != kNoEntity && now() < f.gripUntil) {
        hold(f, pos);
    } else {
        float x = f.goalX;
        float y = f.goalY;
        float z = f.goalZ;
        bool slow = f.phase == FlightPhase::Hover;
        float speed = f.speed > 0.0f ? std::min(f.speed, spec.maxSpeed) : p.best;
        if (f.phase == FlightPhase::Circle) {
            const float a = std::atan2(pos.y - f.goalY, pos.x - f.goalX);
            const float r = flightLen(pos.y - f.goalY, pos.x - f.goalX);
            if (r < f.circle * 2.0f) {
                const float on = a + static_cast<float>(f.way) * 0.6f;
                x = f.goalX + f.circle * std::cos(on);
                y = f.goalY + f.circle * std::sin(on);
            }
        }
        // Over whatever lies ahead, and round a rock that hangs in the way.
        float least = topAt(pos.x, pos.y, f.z + 3.0f);
        const float bound = z;
        bool round = false;
        if (roofs_ && bound > f.z + 2.0f) {
            // Bound for higher up with a rock in between: never up into its belly, but round it, climbing past its edge.
            for (int i = 0; i <= 5 && !round; ++i) {
                const float t = 0.45f * static_cast<float>(i);
                float outX = 0.0f;
                float outY = 0.0f;
                if (roofs_(pos.x + f.vx * t, pos.y + f.vy * t, f.z + 1.0f, bound, outX, outY)) {
                    const float along = i == 0 ? 0.0f : (-outY * f.vx + outX * f.vy >= 0.0f ? 1.0f : -1.0f);
                    x = pos.x + (outX * 0.6f - outY * along) * 25.0f;
                    y = pos.y + (outY * 0.6f + outX * along) * 25.0f;
                    z = i == 0 ? std::min(z, f.z) : z;  // right under it: out first
                    slow = false;
                    round = true;
                }
            }
        }
        for (int i = 1; i <= 5; ++i) {
            const float t = 0.45f * static_cast<float>(i);
            const float px = pos.x + f.vx * t;
            const float py = pos.y + f.vy * t;
            least = std::max(least, topAt(px, py, f.z + 6.0f));
            if (trees_) {
                least = std::max(least, trees_(px, py) - 0.5f * rules_.clear);
            }
            float outX = 0.0f;
            float outY = 0.0f;
            if (!round && rocks_ && rocks_(px, py, f.z + 1.0f, outX, outY)) {
                // Along its side, the way it is already going, and out.
                const float along = -outY * f.vx + outX * f.vy >= 0.0f ? 1.0f : -1.0f;
                x = pos.x + (outX * 0.9f - outY * along) * 25.0f;
                y = pos.y + (outY * 0.9f + outX * along) * 25.0f;
                slow = false;
                break;
            }
        }
        z = std::max(z, least + rules_.clear);
        if (f.prey != kNoEntity && now() < f.heavyUntil) {
            haul(f, spec, load, pos, x, y, z);
        } else {
            wing(f, spec, load, pos, x, y, z, speed, slow);
        }
    }
    if (!reg.valid(pawn) || !reg.all_of<Flight>(pawn) || f.phase == FlightPhase::Ground) {
        return;
    }
    // The move itself. A wall, a roof's edge or a cliff stops it: it beats its way up the face instead.
    Position& at = reg.get<Position>(pawn);
    float nx = std::clamp(at.x + f.vx * kFlightDt, 1.0f, static_cast<float>(map_.width()) - 1.0f);
    float ny = std::clamp(at.y + f.vy * kFlightDt, 1.0f, static_cast<float>(map_.height()) - 1.0f);
    const float nz = f.z + f.vz * kFlightDt;
    const bool leaving = f.phase == FlightPhase::TakeOff && f.step < rules_.crouchSteps;
    float top = topAt(nx, ny, f.z + 2.5f);
    float ox = 0.0f;
    float oy = 0.0f;
    const bool rock = rocks_ && !leaving && f.phase != FlightPhase::Land && rocks_(nx, ny, nz + 0.8f, ox, oy);
    if (!leaving && (top > nz + 0.35f || rock) && topAt(at.x, at.y, f.z + 2.5f) <= nz + 0.35f) {
        nx = at.x + ox * 1.5f * kFlightDt;
        ny = at.y + oy * 1.5f * kFlightDt;
        f.vx *= 0.5f;
        f.vy *= 0.5f;
        f.vz = std::max(f.vz, 1.2f);
        float ux = 0.0f;
        float uy = 0.0f;
        if (rock && rocks_(nx, ny, f.z + f.vz * kFlightDt + 1.0f, ux, uy)) {
            // Under a lip of it: down and out instead of up into it.
            f.vz = -1.2f;
            nx = at.x + ox * 3.0f * kFlightDt;
            ny = at.y + oy * 3.0f * kFlightDt;
            if (rocks_(nx, ny, f.z + f.vz * kFlightDt + 1.0f, ux, uy)) {
                nx = at.x;
                ny = at.y;
            }
        }
        top = topAt(nx, ny, f.z + 2.5f);
        if (f.phase == FlightPhase::Dive || f.phase == FlightPhase::PullOut) {
            f.attack = FlightAttack::None;
            f.target = kNoEntity;
            f.readyAt = now() + rules_.cooldown;
            phase(f, FlightPhase::Fly);
        }
    }
    at.x = nx;
    at.y = ny;
    if (!leaving) {
        f.z += f.vz * kFlightDt;
    }
    if (f.phase == FlightPhase::Land && flightLen(f.goalX - at.x, f.goalY - at.y) < 0.9f && f.z <= f.goalZ + 0.12f) {
        touchDown(pawn, f);
        return;
    }
    const float least = top + (f.phase == FlightPhase::Dive || f.phase == FlightPhase::PullOut ? 0.25f : (still ? 0.05f : 0.3f));
    if (!leaving && f.z < least) {
        // Too low to stay up, or it skims the ground.
        f.z = least;
        f.vz = std::max(0.0f, f.vz);
        const bool spent = f.stamina <= 0.0f || f.falter > 0;
        if (!still && spent) {
            f.goalX = at.x;
            f.goalY = at.y;
            f.goalLevel = 0;
            f.goalZ = map_.heightAt(at.x, at.y);
            const CellPos rockCell{static_cast<int>(std::floor(at.x)), static_cast<int>(std::floor(at.y)), Map::kSkyLevel};
            if (map_.hasSkyLevel() && rockUnder(at.x, at.y, f.z)) {
                // On a floating rock: it stands there where it can, else clings to the slope until it has some breath.
                if (map_.walkable(rockCell) && combat_.motion().fits(pawn, at.x, at.y, Map::kSkyLevel)) {
                    f.goalLevel = Map::kSkyLevel;
                    touchDown(pawn, f);
                    return;
                }
                f.stamina = rules_.tired;
            } else if (openSky(at.x, at.y) && combat_.motion().fits(pawn, at.x, at.y, 0)) {
                touchDown(pawn, f);
                return;
            }
        }
    }
    f.lift = std::max(0.0f, f.z - map_.heightAt(at.x, at.y));
    if (at.level != 0) {
        f.lift = 0.0f;  // still on its rock, in the crouch
    }
    // Strokes: quicker the harder it works.
    if (f.flap > 0.05f || f.beat > 0.04f) {
        f.beat += (1.5f + 1.3f * f.flap) * kFlightDt;
        if (f.beat >= 1.0f) {
            f.beat = f.flap > 0.05f ? f.beat - 1.0f : 0.0f;
        }
    }
    if (Mover* mover = reg.try_get<Mover>(pawn)) {
        mover->path.clear();
        mover->next = 0;
        mover->vx = f.vx * kFlightDt;  // whoever aims at it leads it by this
        mover->vy = f.vy * kFlightDt;
    }
    Posture& posture = reg.get<Posture>(pawn);
    posture.stance = Stance::Standing;
    const Shooter* shooter = reg.try_get<Shooter>(pawn);
    if (shooter == nullptr || (shooter->phase != ShotPhase::Aiming && shooter->phase != ShotPhase::Firing)) {
        posture.facingX = std::cos(f.yaw);
        posture.facingY = std::sin(f.yaw);
    }
}

void FlightSystem::step(Rng& rng) {
    entt::registry& reg = things_.registry();
    if (reg.storage<Flight>().empty()) {
        return;
    }
    order_.clear();
    for (const Entity e : reg.view<Flight>()) {
        order_.push_back(e);
    }
    std::sort(order_.begin(), order_.end());
    for (const Entity e : order_) {
        if (!reg.valid(e) || !reg.all_of<Flight>(e)) {
            continue;
        }
        Flight& f = reg.get<Flight>(e);
        const FlightSpec* spec = specOf(e);
        if (!things_.spawned(e) || !reg.all_of<Position, Posture, Health>(e) || spec == nullptr) {
            if (f.prey != kNoEntity) {
                letGo(e);
            }
            continue;
        }
        ++f.step;
        f.falter = std::max(0, f.falter - 1);
        const bool aloftHere = f.phase != FlightPhase::Ground;
        if (aloftHere || f.prey != kNoEntity) {
            const float now2 = hitPoints(e);
            const float lost = std::max(0.0f, f.hitPoints - now2);
            f.hitPoints = now2;
            f.gripHurt += lost;
            const bool off = health_.incapacitated(e) || reg.any_of<Stunned, KnockedDown, Thrown, Held>(e) || lost >= rules_.fallDamage ||
                             !health_.wingsWhole(e);
            if (off) {
                if (aloftHere) {
                    fall(e, f);
                } else {
                    letGo(e);
                }
                continue;
            }
            if (lost >= rules_.falterDamage) {
                f.falter = rules_.falterSteps;
                f.stamina = std::max(0.0f, f.stamina - 0.08f);
            }
        }
        if (aloftHere) {
            float load = f.prey != kNoEntity && reg.valid(f.prey) ? kgOf(f.prey) : 0.0f;
            if (const Carrying* held = reg.try_get<Carrying>(e); held != nullptr && reg.valid(held->thing) && reg.all_of<Thing>(held->thing)) {
                const StackCount* stack = reg.try_get<StackCount>(held->thing);
                const double each = defs_.get(reg.get<Thing>(held->thing).def).number("stats.mass", 0.0);
                load += static_cast<float>(each) * static_cast<float>(stack != nullptr ? stack->count : 1);
                load = std::min(load, 0.75f * spec->liftKg);  // slow, but it gets off the ground
            }
            move(e, f, *spec, load, rng);
            if (!reg.valid(e) || !reg.all_of<Flight>(e)) {
                continue;
            }
        }
        spend(f, *spec, f.phase == FlightPhase::Ground);
        if (f.prey != kNoEntity) {
            carry(e, f, *spec, rng);
        }
    }
}

void FlightSystem::hashThing(Entity e, StateHasher& h) const {
    const Flight* f = things_.registry().try_get<Flight>(e);
    if (f == nullptr) {
        return;
    }
    h.add(static_cast<int>(f->phase));
    h.add(f->step);
    h.add(f->z);
    h.add(f->vx);
    h.add(f->vy);
    h.add(f->vz);
    h.add(f->yaw);
    h.add(f->bank);
    h.add(f->flap);
    h.add(f->beat);
    h.add(f->spread);
    h.add(f->stamina);
    h.add(f->goalX);
    h.add(f->goalY);
    h.add(f->goalZ);
    h.add(f->goalLevel);
    h.add(f->speed);
    h.add(f->circle);
    h.add(static_cast<int>(f->way));
    h.add(static_cast<int>(f->attack));
    h.add(static_cast<uint64_t>(entt::to_integral(f->target)));
    h.add(f->struck);
    h.add(static_cast<uint64_t>(f->blow));
    h.add(f->blowAt);
    h.add(static_cast<uint64_t>(entt::to_integral(f->prey)));
    h.add(f->hitPoints);
    h.add(f->gripHurt);
    h.add(f->readyAt);
    h.add(f->dropAt);
    h.add(f->gripUntil);
    h.add(f->layAt);
    h.add(f->heavyUntil);
    h.add(f->stones);
    h.add(f->falter);
    h.add(static_cast<uint64_t>(f->attacks));
    h.add(f->trip.x);
    h.add(f->trip.y);
    h.add(f->trip.level);
}

}  // namespace colony
