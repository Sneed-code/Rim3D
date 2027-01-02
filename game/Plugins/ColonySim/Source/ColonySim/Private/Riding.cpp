// Riding animals and ground vehicles, and driving them without the player (docs/design/riding.md).
#include "ColonySim/Riding.h"

#include "ColonySim/Animals.h"
#include "ColonySim/Caravans.h"
#include "ColonySim/Clock.h"
#include "ColonySim/Combat.h"
#include "ColonySim/Defense.h"
#include "ColonySim/Defs.h"
#include "ColonySim/Errands.h"
#include "ColonySim/Fighters.h"
#include "ColonySim/Fire.h"
#include "ColonySim/Hash.h"
#include "ColonySim/Health.h"
#include "ColonySim/Jobs.h"
#include "ColonySim/Looks.h"
#include "ColonySim/Flight.h"
#include "ColonySim/Glide.h"
#include "ColonySim/Levitate.h"
#include "ColonySim/Map.h"
#include "ColonySim/MountCalls.h"
#include "ColonySim/Movement.h"
#include "ColonySim/Outland.h"
#include "ColonySim/Parkour.h"
#include "ColonySim/PlayerParty.h"
#include "ColonySim/Prisoners.h"
#include "ColonySim/Random.h"
#include "ColonySim/RoadTraffic.h"
#include "ColonySim/Things.h"
#include "ColonySim/Thrown.h"
#include "ColonySim/Trade.h"
#include "ColonySim/WorkFlights.h"
#include "ColonySim/WallRun.h"

#include <entt/entity/registry.hpp>

#include <algorithm>
#include <cmath>

namespace colony {

namespace {

constexpr float kRideStepsPerSecond = static_cast<float>(kStepsPerRealSecondAt1x);
constexpr float kRidePi = 3.14159265f;
constexpr float kRideGravity = 9.81f;
constexpr float kRideConvoySpeed = 4.4f;     // m/s: a truck with the towns' goods (Convoys.h)
constexpr int kRideInputSteps = 6;        // the player's hands count for this many steps after the last PilotCommand
constexpr float kRideMeetEveryM = 5.0f;     // places along somebody's way where a mount could meet them
constexpr float kRideMeetWorth = 0.6f;      // of tripMin that must be left to ride from there
constexpr float kRideWideEnd = 6.0f;        // metres from the end of the walk that a mount may stop at
constexpr float kRideOwnWorth = 0.35f;     // of tripMin that whoever came on a mount takes it for
constexpr float kRideMeetSpare = 60.0f;     // steps it should be there before them
constexpr float kRideCrawl = 1.0f / 30.0f;  // metres a step past somebody who doesn't move
constexpr int kRideHeldSteps = 60;          // waited behind them this long first
constexpr int kRideMountUpSteps = 1800;   // a pawn on its way to a mount forgets it after this long
constexpr int kRideStuckSteps = 60;       // a driver held up this long backs off...
constexpr int kRideBackSteps = 40;        // ...for this long
constexpr int kRideMaxBacks = 3;          // and gives the way up after so many
constexpr float kRideSampleM = 0.5f;      // how finely the way ahead is looked at
constexpr float kRideWadeM = 0.9f;        // water deeper than this stops a mount

float rideAngleTo(float from, float to) {
    float d = to - from;
    while (d > kRidePi) {
        d -= 2.0f * kRidePi;
    }
    while (d < -kRidePi) {
        d += 2.0f * kRidePi;
    }
    return d;
}

float rideApproach(float value, float to, float by) { return value < to ? std::min(to, value + by) : std::max(to, value - by); }

float rideDist(float ax, float ay, float bx, float by) { return std::sqrt((ax - bx) * (ax - bx) + (ay - by) * (ay - by)); }

// Turns the unit vector (hx, hy) toward the unit vector (ux, uy), by at most `most` radians. No trigonometry from the
// platform, so every machine rides the same (horses come with raids; as MovementSystem's kMoveDirs).
void rideTurnTo(float& hx, float& hy, float ux, float uy, float most) {
    float c = 1.0f;
    float s = 0.0f;
    rideSinCos(std::min(most, 1.5f), s, c);
    const float along = hx * ux + hy * uy;
    if (along >= c) {
        hx = ux;
        hy = uy;
        return;
    }
    const float side = hx * uy - hy * ux >= 0.0f ? s : -s;
    const float nx = hx * c - hy * side;
    const float ny = hy * c + hx * side;
    const float len = std::sqrt(nx * nx + ny * ny);
    hx = nx / len;
    hy = ny / len;
}

void rideClearRoute(Mover& mover, const Position& pos) {
    mover.path.clear();
    mover.next = 0;
    mover.fromX = pos.x;
    mover.fromY = pos.y;
}

// The speed (metres a second) from which it can still stop within `d` metres.
float rideStopSpeed(float brake, float d) { return std::sqrt(2.0f * brake * std::max(0.0f, d)); }

bool rideMachineRuns(const Aircraft& a) { return a.phase == AircraftPhase::Parked || a.phase == AircraftPhase::Flying; }

RidingRules ridingRulesFrom(const DefDatabase& defs) {
    RidingRules r;
    const Def* def = defs.find("Rules", "RidingRules");
    if (def == nullptr) {
        return r;
    }
    const auto num = [&](const char* key, float& out) { out = static_cast<float>(def->number(key, out)); };
    const auto count = [&](const char* key, int& out) { out = static_cast<int>(def->number(key, out)); };
    num("hipHeight", r.hipHeight);
    num("everyday", r.everyday);
    num("run", r.run);
    num("gallop", r.gallop);
    num("accel", r.accel);
    num("brake", r.brake);
    num("turnDegrees", r.turnDegrees);
    num("gallopSeconds", r.gallopSeconds);
    num("windBackSeconds", r.windBackSeconds);
    num("aimWalk", r.aimWalk);
    num("aimRun", r.aimRun);
    num("aimGallop", r.aimGallop);
    num("aimWalkBelow", r.aimWalkBelow);
    num("aimGallopAbove", r.aimGallopAbove);
    num("aimDriver", r.aimDriver);
    num("aimDriverTwoHands", r.aimDriverTwoHands);
    num("aimPassenger", r.aimPassenger);
    num("arcMounted", r.arcMounted);
    num("arcDriver", r.arcDriver);
    num("arcPassenger", r.arcPassenger);
    num("hurtSpeed", r.hurtSpeed);
    num("circleShare", r.circleShare);
    num("circleMin", r.circleMin);
    num("circleMax", r.circleMax);
    num("circleStride", r.circleStride);
    num("approachShare", r.approachShare);
    num("breakAway", r.breakAway);
    num("meleeOff", r.meleeOff);
    num("bodyRadius", r.bodyRadius);
    num("craftRadius", r.craftRadius);
    r.trips = def->flag("trips", r.trips);
    num("tripMin", r.tripMin);
    num("tripNear", r.tripNear);
    num("tripOff", r.tripOff);
    count("tripEvery", r.tripEvery);
    num("tripCall", r.tripCall);
    count("meetMost", r.meetMost);
    num("fightOff", r.fightOff);
    num("yieldRoom", r.yieldRoom);
    num("travelChance", r.travelChance);
    num("travelWheels", r.travelWheels);
    count("travelMost", r.travelMost);
    count("travelMapMin", r.travelMapMin);
    num("mountedAttack", r.mountedAttack);
    count("tripWaitSeconds", r.tripWaitSeconds);
    count("idleSteps", r.idleSteps);
    count("craftOnSteps", r.craftOnSteps);
    count("craftOffSteps", r.craftOffSteps);
    num("offSpeed", r.offSpeed);
    r.accel = std::max(0.5f, r.accel);
    r.brake = std::max(0.5f, r.brake);
    r.gallopSeconds = std::max(0.1f, r.gallopSeconds);
    r.windBackSeconds = std::max(0.1f, r.windBackSeconds);
    r.tripEvery = std::max(1, r.tripEvery);
    r.circleMin = std::max(3.0f, r.circleMin);
    r.circleMax = std::max(r.circleMin, r.circleMax);
    return r;
}

}  // namespace

void rideSinCos(float angle, float& s, float& c) {
    // Halved until small, a few terms of the series, then doubled back up.
    int halves = 0;
    while (angle > 0.25f || angle < -0.25f) {
        angle *= 0.5f;
        ++halves;
    }
    const float a2 = angle * angle;
    s = angle * (1.0f - a2 / 6.0f * (1.0f - a2 / 20.0f));
    c = 1.0f - a2 / 2.0f * (1.0f - a2 / 12.0f * (1.0f - a2 / 30.0f));
    for (; halves > 0; --halves) {
        const float s2 = 2.0f * s * c;
        c = c * c - s * s;
        s = s2;
    }
}

float rideLift(const entt::registry& reg, Entity pawn) {
    if (!reg.valid(pawn)) {
        return 0.0f;
    }
    if (const Held* held = reg.try_get<Held>(pawn)) {
        return held->z;  // in a beast's jaws (thrown-bodies.md)
    }
    if (const Flight* flight = reg.try_get<Flight>(pawn); flight != nullptr && flight->phase != FlightPhase::Ground) {
        return flight->lift;  // on the wing (flight.md)
    }
    if (const WallRunner* w = reg.try_get<WallRunner>(pawn); w != nullptr && w->move != WallMove::Ground) {
        return w->lift;  // on a wall (wall-running.md)
    }
    if (const Gliding* glide = reg.try_get<Gliding>(pawn)) {
        return glide->lift;  // under a glider (gliders.md)
    }
    if (const Levitating* levitating = reg.try_get<Levitating>(pawn)) {
        return levitating->lift;  // by a spell (Levitate.h)
    }
    if (const CraftFare* fare = reg.try_get<CraftFare>(pawn); fare != nullptr && fare->seat != CraftFare::kNoSeat) {
        return fare->lift;  // aboard a craft (WorkFlights.h)
    }
    const Rider* r = reg.try_get<Rider>(pawn);
    return r != nullptr ? r->lift : 0.0f;
}

RidingSystem::RidingSystem(Things& things, Map& map, CombatSystem& combat, HealthSystem& health, FighterSystem& fighters,
                           AnimalSystem& animals, AircraftSystem& aircraft, const DefDatabase& defs, const GameTime& time)
    : things_(things),
      map_(map),
      combat_(combat),
      health_(health),
      fighters_(fighters),
      animals_(animals),
      aircraft_(aircraft),
      defs_(defs),
      time_(time),
      rules_(ridingRulesFrom(defs)) {
    saved_.trips = rules_.trips;
}

int64_t RidingSystem::now() const { return time_.steps; }

bool ridesDown(const entt::registry& reg, Entity rider) {
    const Rider* const r = reg.valid(rider) ? reg.try_get<Rider>(rider) : nullptr;
    const Fighter* const f = r != nullptr ? reg.try_get<Fighter>(rider) : nullptr;
    return f != nullptr && (r->stay || f->drafted || f->fallingBack);
}

const RideSpec* RidingSystem::spec(DefId def) const {
    for (const auto& [id, s] : specs_) {
        if (id == def) {
            return s.valid ? &s : nullptr;
        }
    }
    if (!def.valid()) {
        return nullptr;
    }
    const Def& d = defs_.get(def);
    RideSpec s;
    s.valid = d.has("riding") && d.has("race");
    s.seatHeight = static_cast<float>(d.number("riding.seatHeight", s.seatHeight));
    s.reach = std::max(0.5f, static_cast<float>(d.number("riding.reach", s.reach)));
    s.caravanSpeed = static_cast<float>(d.number("riding.caravanSpeed", s.caravanSpeed));
    s.onSteps = std::max(0, static_cast<int>(d.number("riding.mountSteps", s.onSteps)));
    s.offSteps = std::max(0, static_cast<int>(d.number("riding.dismountSteps", s.offSteps)));
    specs_.emplace_back(def, s);
    return s.valid ? &specs_.back().second : nullptr;
}

const Rider* RidingSystem::of(Entity pawn) const {
    const entt::registry& reg = things_.registry();
    return reg.valid(pawn) ? reg.try_get<Rider>(pawn) : nullptr;
}

bool RidingSystem::onAnimal(Entity pawn) const {
    const Rider* r = of(pawn);
    return r != nullptr && r->mount != kNoEntity;
}

bool RidingSystem::drives(Entity pawn) const {
    const Rider* r = of(pawn);
    return r != nullptr && r->craft != 0 && r->seat == 0;
}

// ---- Getting on ------------------------------------------------------------------------------

bool RidingSystem::canRide(Entity pawn, Entity animal, bool any, std::string& error) const {
    const entt::registry& reg = things_.registry();
    if (!reg.valid(animal) || !reg.all_of<Animal, Thing, Position, Mover>(animal) || !things_.spawned(animal) ||
        spec(reg.get<Thing>(animal).def) == nullptr) {
        error = "nobody can ride that";
        return false;
    }
    if (health_.incapacitated(animal) || reg.any_of<KnockedDown, Stunned>(animal)) {
        error = "it can't carry anyone (hurt or dead)";
        return false;
    }
    if (!animals_.isAdult(animal)) {
        error = "it is too young to ride";
        return false;
    }
    if (reg.all_of<Mount>(animal) && !reg.all_of<Called>(animal)) {
        error = "someone is on it already";
        return false;
    }
    if (any) {
        return true;
    }
    const Animal& a = reg.get<Animal>(animal);
    if (a.wild) {
        error = "it is wild: tame it first";
        return false;
    }
    if (a.temper != AnimalTemper::Calm) {
        error = "it is maddened";
        return false;
    }
    const FactionId side = reg.all_of<Faction>(animal) ? reg.get<Faction>(animal).id : kPlayerFaction;
    if (side != fighters_.factionOf(pawn)) {
        error = "it isn't yours";
        return false;
    }
    return true;
}

bool RidingSystem::mount(Entity pawn, Entity animal, bool near, std::string& error, bool any) {
    entt::registry& reg = things_.registry();
    if (!things_.spawned(pawn) || !reg.all_of<Position, Mover, Posture>(pawn) || reg.all_of<Animal>(pawn) ||
        health_.incapacitated(pawn) || reg.any_of<KnockedDown, Stunned, Prisoner>(pawn)) {
        error = "that pawn can't ride";
        return false;
    }
    if (reg.all_of<Rider>(pawn) || aircraft_.ridden(pawn) != nullptr) {
        error = "that pawn is riding already";
        return false;
    }
    if (busy_ && busy_(pawn)) {
        error = "that pawn is busy";
        return false;
    }
    if (!canRide(pawn, animal, any, error)) {
        return false;
    }
    Position& pos = reg.get<Position>(pawn);
    const Position at = reg.get<Position>(animal);
    if (near && (pos.level != at.level || rideDist(pos.x, pos.y, at.x, at.y) > spec(reg.get<Thing>(animal).def)->reach)) {
        error = "too far from it";
        return false;
    }
    if (at.level != 0) {
        error = "not in here";
        return false;
    }
    const float stoodX = pos.x;
    const float stoodY = pos.y;
    pos.x = at.x;
    pos.y = at.y;
    pos.level = at.level;
    reg.remove<Perch>(pawn);
    reg.remove<MountUp>(pawn);
    reg.remove<GotOff>(pawn);
    Rider r;
    r.mount = animal;
    if (const Posture* p = reg.try_get<Posture>(animal)) {
        r.headX = p->facingX;
        r.headY = p->facingY;
    }
    r.way = (splitMix64(entt::to_integral(pawn) * 0x9E3779B97F4A7C15ULL) & 1u) != 0 ? 1 : -1;
    settle(pawn, r);
    if (near) {
        startOn(pawn, r, stoodX, stoodY);
    }
    animals_.wake(animal);
    reg.remove<Called>(animal);
    reg.emplace_or_replace<Saddled>(animal);
    Mover& beast = reg.get<Mover>(animal);
    rideClearRoute(beast, at);
    beast.hold = false;
    reg.emplace_or_replace<Mount>(animal, Mount{pawn});
    reg.emplace<Rider>(pawn, r);
    Mover& mover = reg.get<Mover>(pawn);
    mover.fromX = pos.x;
    mover.fromY = pos.y;
    combat_.setStance(pawn, Stance::Standing);
    ++mounts_;
    return true;
}

bool RidingSystem::mountCraft(Entity pawn, uint32_t craft, uint8_t seat, bool near, std::string& error) {
    entt::registry& reg = things_.registry();
    const Aircraft* a = aircraft_.find(craft);
    const AircraftSpec* s = a != nullptr ? aircraft_.spec(a->def) : nullptr;
    if (s == nullptr || !s->ground || !s->rideable) {
        error = "nobody can drive that";
        return false;
    }
    if (!things_.spawned(pawn) || !reg.all_of<Position, Mover, Posture>(pawn) || reg.all_of<Animal>(pawn) ||
        health_.incapacitated(pawn) || reg.any_of<KnockedDown, Stunned, Prisoner>(pawn)) {
        error = "that pawn can't ride";
        return false;
    }
    if (reg.all_of<Rider>(pawn) || aircraft_.ridden(pawn) != nullptr) {
        error = "that pawn is riding already";
        return false;
    }
    if (busy_ && busy_(pawn)) {
        error = "that pawn is busy";
        return false;
    }
    if (!rideMachineRuns(*a)) {
        error = a->phase == AircraftPhase::Overturned ? "it is on its roof: tip it back first" : "it is wrecked";
        return false;
    }
    const size_t seats = 1 + s->seats.size() / 3;
    const auto taken = [&](size_t i) {
        if (i == 0) {
            return a->rider != kNoEntity;
        }
        for (const auto [e, other] : reg.view<const Rider>().each()) {
            if (other.craft == craft && other.seat == i) {
                return true;
            }
        }
        return false;
    };
    size_t pick = seat;
    if (seat == 255) {
        for (pick = 0; pick < seats && taken(pick); ++pick) {
        }
    }
    if (pick >= seats || taken(pick)) {
        error = seat == 255 ? "it is full" : "that seat is taken";
        return false;
    }
    Position& pos = reg.get<Position>(pawn);
    if (near && (pos.level != 0 || rideDist(pos.x, pos.y, a->x, a->y) > s->mountReach)) {
        error = "too far from it";
        return false;
    }
    const float stoodX = pos.x;
    const float stoodY = pos.y;
    pos.x = a->x;
    pos.y = a->y;
    pos.level = 0;
    if (pick == 0 && !aircraft_.mount(craft, pawn, error)) {
        return false;
    }
    reg.remove<Perch>(pawn);
    reg.remove<MountUp>(pawn);
    reg.remove<GotOff>(pawn);
    Rider r;
    r.craft = craft;
    r.seat = static_cast<uint8_t>(pick);
    r.headX = std::cos(a->yaw);
    r.headY = std::sin(a->yaw);
    r.way = (splitMix64(static_cast<uint64_t>(craft) * 0x9E3779B97F4A7C15ULL) & 1u) != 0 ? 1 : -1;
    settle(pawn, r);
    if (near) {
        startOn(pawn, r, stoodX, stoodY);
    }
    reg.emplace<Rider>(pawn, r);
    Mover& mover = reg.get<Mover>(pawn);
    mover.fromX = pos.x;
    mover.fromY = pos.y;
    combat_.setStance(pawn, Stance::Standing);
    ++mounts_;
    return true;
}

// How high the seat holds the body: the hips of the standing hitboxes sit on it.
void RidingSystem::settle(Entity pawn, Rider& r) {
    const entt::registry& reg = things_.registry();
    const float hip = rules_.hipHeight * combat_.hitboxScale(pawn);
    if (r.mount != kNoEntity) {
        const PawnLooks* looks = reg.try_get<PawnLooks>(r.mount);
        const float size = looks != nullptr && looks->height > 0.0f ? std::clamp(looks->height, 0.7f, 1.4f) : 1.0f;
        const RideSpec* s = spec(reg.get<Thing>(r.mount).def);
        r.lift = (s != nullptr ? s->seatHeight * size : hip) - hip;
        return;
    }
    const Aircraft* a = aircraft_.find(r.craft);
    const AircraftSpec* s = a != nullptr ? aircraft_.spec(a->def) : nullptr;
    if (s == nullptr) {
        r.lift = 0.0f;
        return;
    }
    const size_t at = r.seat > 0 ? static_cast<size_t>(r.seat - 1) * 3 + 2 : 0;
    r.lift = (r.seat == 0 ? s->seat[2] : at < s->seats.size() ? s->seats[at] : hip) - hip;
}

void RidingSystem::startOn(Entity pawn, Rider& r, float fromX, float fromY) const {
    const entt::registry& reg = things_.registry();
    const Aircraft* a = r.craft != 0 ? aircraft_.find(r.craft) : nullptr;
    const Position& at = reg.get<Position>(r.mount != kNoEntity ? r.mount : pawn);
    const float x = a != nullptr ? a->x : at.x;
    const float y = a != nullptr ? a->y : at.y;
    const RideSpec* s = r.mount != kNoEntity ? spec(reg.get<Thing>(r.mount).def) : nullptr;
    r.boardSteps = r.boarding = s != nullptr ? s->onSteps : rules_.craftOnSteps;
    r.fromX = fromX;
    r.fromY = fromY;
    r.side = r.headX * (fromY - y) - r.headY * (fromX - x) >= 0.0f ? -1 : 1;  // on the map as drawn, y is to the right of x
}

void RidingSystem::startOff(Entity pawn, const Rider& r) {
    entt::registry& reg = things_.registry();
    if (!things_.spawned(pawn) || !reg.all_of<Position, Mover>(pawn) || health_.incapacitated(pawn) || reg.any_of<KnockedDown, Stunned>(pawn) ||
        r.pace * kRideStepsPerSecond > rules_.offSpeed || r.boarding > 0) {
        return;
    }
    float x = 0.0f;
    float y = 0.0f;
    int steps = rules_.craftOffSteps;
    if (r.mount != kNoEntity) {
        if (!reg.valid(r.mount) || !reg.all_of<Position, Thing>(r.mount) || health_.incapacitated(r.mount)) {
            return;
        }
        x = reg.get<Position>(r.mount).x;
        y = reg.get<Position>(r.mount).y;
        const RideSpec* s = spec(reg.get<Thing>(r.mount).def);
        steps = s != nullptr ? s->offSteps : steps;
        if (Animal* a = reg.try_get<Animal>(r.mount)) {  // it stands still for it
            a->until = a->nextThink = time_.seconds + steps;
        }
    } else {
        const Aircraft* a = aircraft_.find(r.craft);
        if (a == nullptr || !rideMachineRuns(*a)) {
            return;
        }
        x = a->x;
        y = a->y;
    }
    const Position& pos = reg.get<Position>(pawn);
    if (steps <= 0 || pos.level != 0 || rideDist(pos.x, pos.y, x, y) > 3.5f) {
        return;  // put down somewhere else
    }
    const int8_t side = r.headX * (pos.y - y) - r.headY * (pos.x - x) >= 0.0f ? -1 : 1;
    reg.emplace_or_replace<GotOff>(pawn, GotOff{r.mount, r.craft, r.seat, side, steps, steps});
}

bool RidingSystem::boarding(Entity pawn) const {
    const Rider* r = of(pawn);
    return r != nullptr && r->boarding > 0;
}

bool RidingSystem::gettingOff(Entity pawn) const {
    const entt::registry& reg = things_.registry();
    return reg.valid(pawn) && reg.all_of<GotOff>(pawn);
}

void RidingSystem::cutGettingOff(Entity pawn) {
    if (gettingOff(pawn)) {
        things_.registry().remove<GotOff>(pawn);
    }
}

bool RidingSystem::orderMount(Entity pawn, Entity animal, uint32_t craft, int seat, std::string& error) {
    entt::registry& reg = things_.registry();
    if (!things_.spawned(pawn) || !reg.all_of<Position, Mover>(pawn)) {
        error = "that isn't a pawn on the map";
        return false;
    }
    if (reg.all_of<Rider>(pawn) || aircraft_.ridden(pawn) != nullptr) {
        error = "that pawn is riding already";
        return false;
    }
    const uint8_t take = seat >= 0 && seat < 255 ? static_cast<uint8_t>(seat) : uint8_t{255};
    float x = 0.0f;
    float y = 0.0f;
    float reach = 0.0f;
    if (animal != kNoEntity) {
        if (!canRide(pawn, animal, false, error)) {
            return false;
        }
        const Position& at = reg.get<Position>(animal);
        x = at.x;
        y = at.y;
        reach = spec(reg.get<Thing>(animal).def)->reach;
    } else {
        const Aircraft* a = aircraft_.find(craft);
        const AircraftSpec* s = a != nullptr ? aircraft_.spec(a->def) : nullptr;
        if (s == nullptr || !s->ground || !s->rideable || !rideMachineRuns(*a)) {
            error = "nobody can drive that";
            return false;
        }
        x = a->x;
        y = a->y;
        reach = s->mountReach;
    }
    const Position& pos = reg.get<Position>(pawn);
    if (reg.all_of<PlayerControl>(pawn) || (pos.level == 0 && rideDist(pos.x, pos.y, x, y) <= reach)) {
        return animal != kNoEntity ? mount(pawn, animal, true, error) : mountCraft(pawn, craft, take, true, error);
    }
    const Fighter* f = reg.try_get<Fighter>(pawn);
    if (f == nullptr || !f->drafted) {
        error = "draft that pawn first";
        return false;
    }
    CellPos stand{static_cast<int>(std::floor(x)), static_cast<int>(std::floor(y)), 0};
    if (const Aircraft* boat = animal == kNoEntity ? aircraft_.find(craft) : nullptr;
        boat != nullptr && aircraft_.spec(boat->def)->boat && !aircraft_.boatLanding(*boat, pos.x, pos.y, stand)) {
        error = "it lies too far from land: swim to it, or have it brought in";
        return false;
    }
    if (!fighters_.orderMove(pawn, stand, error)) {
        return false;
    }
    reg.emplace_or_replace<MountUp>(pawn, MountUp{animal, craft, take, false, now() + kRideMountUpSteps});
    return true;
}

void RidingSystem::tryMountUp(Entity pawn, const MountUp& up) {
    if (rideOnTrain(up.craft)) {
        return;  // Sim::stepPassengers
    }
    entt::registry& reg = things_.registry();
    const Mover* mover = reg.try_get<Mover>(pawn);
    if (now() > up.until || !things_.spawned(pawn) || health_.incapacitated(pawn) || mover == nullptr || reg.all_of<Rider>(pawn) ||
        (up.trip && ((reg.all_of<Fighter>(pawn) && !walksFar(pawn)) || reg.all_of<PlayerControl>(pawn) || mover->arrived()))) {
        reg.remove<MountUp>(pawn);
        return;
    }
    float x = 0.0f;
    float y = 0.0f;
    float reach = 0.0f;
    std::string why;
    const OwnRide* const own = reg.try_get<OwnRide>(pawn);
    const bool any = own != nullptr && own->mount != kNoEntity && own->mount == up.mount;  // its own, though nobody tamed it here
    if (up.mount != kNoEntity) {
        if (!canRide(pawn, up.mount, any, why)) {
            reg.remove<MountUp>(pawn);
            return;
        }
        animals_.hold(up.mount, time_.seconds + 30);  // it waits for its rider
        const Position& at = reg.get<Position>(up.mount);
        x = at.x;
        y = at.y;
        reach = spec(reg.get<Thing>(up.mount).def)->reach;
    } else {
        const Aircraft* a = aircraft_.find(up.craft);
        const AircraftSpec* s = a != nullptr ? aircraft_.spec(a->def) : nullptr;
        if (s == nullptr || !rideMachineRuns(*a) || (up.trip && a->rider != kNoEntity)) {
            reg.remove<MountUp>(pawn);
            return;
        }
        x = a->x;
        y = a->y;
        reach = s->mountReach;
    }
    const Position& pos = reg.get<Position>(pawn);
    if (pos.level != 0 || rideDist(pos.x, pos.y, x, y) > reach) {
        return;
    }
    const MountUp take = up;  // getting on removes it
    const bool on = take.mount != kNoEntity ? mount(pawn, take.mount, true, why, any) : mountCraft(pawn, take.craft, take.seat, true, why);
    reg.remove<MountUp>(pawn);
    if (!on) {
        return;
    }
    if (take.trip && reg.all_of<Fighter>(pawn)) {
        fighters_.replan(pawn);  // a guest or a raider: how they ride on, and where they get off, is the fighters' business
        return;
    }
    reg.get<Rider>(pawn).trip = take.trip;
    if (take.trip) {
        ++tripCount_;
        Mover& m = reg.get<Mover>(pawn);
        if (!m.arrived() && rideDist(static_cast<float>(m.path[m.next].x) + 0.5f, static_cast<float>(m.path[m.next].y) + 0.5f, x, y) <= reach &&
            m.next + 1 < m.path.size()) {
            ++m.next;  // the corner of the way where the mount stood
        }
    } else if (Fighter* f = reg.try_get<Fighter>(pawn); f != nullptr) {
        fighters_.replan(pawn);
        f->anchor = cellOf(reg.get<Position>(pawn));
    }
}

// ---- Getting off -----------------------------------------------------------------------------

void RidingSystem::letGo(Entity pawn, const Rider& r) {
    entt::registry& reg = things_.registry();
    if (r.mount == kNoEntity || !reg.valid(r.mount)) {
        return;
    }
    const Mount* under = reg.try_get<Mount>(r.mount);
    if (under == nullptr || under->rider != pawn) {
        return;
    }
    reg.remove<Mount>(r.mount);
    if (Mover* beast = reg.try_get<Mover>(r.mount)) {
        rideClearRoute(*beast, reg.get<Position>(r.mount));
        beast->vx = 0.0f;
        beast->vy = 0.0f;
    }
    if (Animal* a = reg.try_get<Animal>(r.mount)) {
        a->mode = AnimalMode::Idle;
        a->until = time_.seconds;
        a->nextThink = time_.seconds;
        if (!a->wild) {
            animals_.hold(r.mount, time_.seconds + rules_.tripWaitSeconds);
        }
    }
}

bool RidingSystem::dismount(Entity pawn, std::string& error) {
    entt::registry& reg = things_.registry();
    const Rider* on = of(pawn);
    if (on == nullptr) {
        error = "that pawn isn't riding";
        return false;
    }
    const Rider r = *on;
    reg.remove<Rider>(pawn);
    letGo(pawn, r);
    if (r.craft != 0 && r.seat == 0) {
        std::string ignored;
        aircraft_.dismount(pawn, ignored);  // steps off beside it
    } else if (putDown_ && things_.spawned(pawn)) {
        const Position pos = reg.get<Position>(pawn);
        float side = -1.0f;  // to the left of an animal, the way it got on
        float out = 0.9f;
        if (r.craft != 0) {
            out = 1.4f;
            const Aircraft* a = aircraft_.find(r.craft);
            const AircraftSpec* s = a != nullptr ? aircraft_.spec(a->def) : nullptr;
            const size_t left = static_cast<size_t>(r.seat - 1) * 3 + 1;
            side = s != nullptr && left < s->seats.size() && s->seats[left] < 0.0f ? 1.0f : -1.0f;  // out on its own side
        }
        putDown_(pawn, pos.x - r.headY * out * side, pos.y + r.headX * out * side);
    }
    if (Mover* mover = reg.try_get<Mover>(pawn)) {
        const Position& pos = reg.get<Position>(pawn);
        mover->fromX = pos.x;
        mover->fromY = pos.y;
        mover->vx = 0.0f;
        mover->vy = 0.0f;
    }
    startOff(pawn, r);
    return true;
}

void RidingSystem::throwOff(Entity pawn) {
    entt::registry& reg = things_.registry();
    const Rider* on = of(pawn);
    if (on == nullptr) {
        return;
    }
    const Rider r = *on;
    const Aircraft* from = r.craft != 0 ? aircraft_.find(r.craft) : nullptr;
    const AircraftSpec* fromSpec = from != nullptr ? aircraft_.spec(from->def) : nullptr;
    if (health_.incapacitated(pawn) || reg.all_of<KnockedDown>(pawn) || !throw_ || (fromSpec != nullptr && fromSpec->boat)) {
        std::string ignored;
        dismount(pawn, ignored);  // it slides off as it is
        ++throws_;
        return;
    }
    reg.remove<Rider>(pawn);
    letGo(pawn, r);
    const Position pos = reg.get<Position>(pawn);
    if (r.craft != 0 && r.seat == 0) {
        std::string ignored;
        aircraft_.dismount(pawn, ignored);
    }
    const float side = (splitMix64(static_cast<uint64_t>(now()) ^ entt::to_integral(pawn)) & 1u) != 0 ? 1.0f : -1.0f;
    const float speed = r.pace * kRideStepsPerSecond;
    throw_(pawn, pos.x - r.headY * side, pos.y + r.headX * side, pos.x, pos.y, r.headX * speed, r.headY * speed);
    if (Mover* mover = reg.try_get<Mover>(pawn)) {
        rideClearRoute(*mover, reg.get<Position>(pawn));
        mover->gaveUp = true;  // whoever sent it on that way thinks again
    }
    ++throws_;
}

void RidingSystem::leaveWith(Entity pawn) {
    entt::registry& reg = things_.registry();
    const Rider* on = of(pawn);
    if (on == nullptr) {
        return;
    }
    const Rider r = *on;
    reg.remove<Rider>(pawn);
    if (r.mount != kNoEntity && reg.valid(r.mount)) {
        reg.remove<Mount>(r.mount);
        things_.destroy(r.mount);
        return;
    }
    for (const auto [e, other] : reg.view<const Rider>().each()) {
        if (e != pawn && other.craft == r.craft) {
            return;  // the others take it off the map
        }
    }
    aircraft_.takeAway(r.craft);
}

// ---- Questions ---------------------------------------------------------------------------------

bool RidingSystem::shootsOwnGun(Entity pawn) const {
    const Rider* r = of(pawn);
    if (r == nullptr || rideOnTrain(r->craft)) {
        return false;
    }
    if (r->mount != kNoEntity || r->seat > 0) {
        return true;
    }
    const Aircraft* a = aircraft_.find(r->craft);
    const AircraftSpec* s = a != nullptr ? aircraft_.spec(a->def) : nullptr;
    return s != nullptr && s->ground && !s->groundGun;
}

bool RidingSystem::inArc(Entity pawn, float x, float y) const {
    const Rider* r = of(pawn);
    if (r == nullptr) {
        return true;
    }
    const Position& pos = things_.registry().get<Position>(pawn);
    const float dx = x - pos.x;
    const float dy = y - pos.y;
    const float len = std::sqrt(dx * dx + dy * dy);
    if (len < 1.0e-3f) {
        return true;
    }
    const float arc = r->mount != kNoEntity ? rules_.arcMounted : r->seat == 0 ? rules_.arcDriver : rules_.arcPassenger;
    float c = 0.0f;
    float s = 0.0f;
    rideSinCos(std::min(arc, 180.0f) * kRidePi / 180.0f, s, c);
    return (dx * r->headX + dy * r->headY) / len >= c;
}

float RidingSystem::range(Entity pawn) const {
    if (drives(pawn) && !shootsOwnGun(pawn)) {
        const Aircraft* a = aircraft_.find(of(pawn)->craft);
        const AircraftSpec* s = a != nullptr ? aircraft_.spec(a->def) : nullptr;
        return s != nullptr ? s->gunRange : 0.0f;
    }
    return fighters_.weaponRange(pawn);
}

DefId RidingSystem::mountedGun(Entity pawn) const {
    const Aircraft* a = drives(pawn) ? aircraft_.find(of(pawn)->craft) : nullptr;
    const AircraftSpec* s = a != nullptr ? aircraft_.spec(a->def) : nullptr;
    return s != nullptr && s->groundGun ? s->gun : DefId{};
}

float RidingSystem::movePace(Entity pawn) const {
    const Rider* r = of(pawn);
    if (r == nullptr && gettingOff(pawn)) {
        return 0.0f;
    }
    return r == nullptr ? -1.0f : r->mount == kNoEntity ? 0.0f : r->pace;
}

bool RidingSystem::openCell(CellPos c) const {
    return c.level == 0 && map_.inBounds(c) && map_.walkable(c) && !map_.blocksAnimals(c) &&
           map_.waterDepthAt(static_cast<float>(c.x) + 0.5f, static_cast<float>(c.y) + 0.5f) <= kRideWadeM;
}

float RidingSystem::openWay(Entity pawn, const Mover& mover, float most, bool& ends) const {
    const Position& pos = things_.registry().get<Position>(pawn);
    float x = pos.x;
    float y = pos.y;
    float way = 0.0f;
    ends = true;
    CellPos last = cellOf(pos);
    for (size_t i = mover.next; i < mover.path.size(); ++i) {
        const CellPos wp = mover.path[i];
        if (wp.level != 0) {
            ends = false;
            return way;
        }
        const float tx = static_cast<float>(wp.x) + 0.5f;
        const float ty = static_cast<float>(wp.y) + 0.5f;
        const float len = rideDist(x, y, tx, ty);
        const int samples = std::max(1, static_cast<int>(std::ceil(len / kRideSampleM)));
        for (int s = 1; s <= samples; ++s) {
            const float t = static_cast<float>(s) / static_cast<float>(samples);
            const CellPos c{static_cast<int>(std::floor(x + (tx - x) * t)), static_cast<int>(std::floor(y + (ty - y) * t)), 0};
            if (c == last) {
                continue;
            }
            last = c;
            if (!openCell(c)) {
                ends = false;
                return way + len * (t - 1.0f / static_cast<float>(samples));
            }
            if (way + len * t >= most) {
                ends = false;
                return most;
            }
        }
        way += len;
        x = tx;
        y = ty;
    }
    return way;
}

bool RidingSystem::straightClear(const Rider& r, float x, float y, float toX, float toY) const {
    const float radius = bodyRadius(r);
    if (!openCell(CellPos{static_cast<int>(std::floor(toX)), static_cast<int>(std::floor(toY)), 0}) ||
        !straightWalkIsClear(map_, x, y, toX, toY, radius, 0) || !trunksClearOfLine(map_, x, y, toX, toY, radius, 0)) {
        return false;
    }
    const float len = rideDist(x, y, toX, toY);
    const int samples = std::max(1, static_cast<int>(std::ceil(len / (2.0f * kRideSampleM))));
    for (int s = 1; s < samples; ++s) {
        const float t = static_cast<float>(s) / static_cast<float>(samples);
        const CellPos c{static_cast<int>(std::floor(x + (toX - x) * t)), static_cast<int>(std::floor(y + (toY - y) * t)), 0};
        if (!openCell(c)) {
            return false;
        }
    }
    return true;
}

bool RidingSystem::pilot(Entity pawn, float fx, float fy, bool boost, std::string& error) {
    entt::registry& reg = things_.registry();
    Rider* r = reg.valid(pawn) ? reg.try_get<Rider>(pawn) : nullptr;
    if (r == nullptr || r->mount == kNoEntity) {
        error = "that pawn isn't riding";
        return false;
    }
    const float len = std::sqrt(fx * fx + fy * fy);
    if (!std::isfinite(len)) {
        fx = fy = 0.0f;
    } else if (len > 1.0f) {
        fx /= len;
        fy /= len;
    }
    r->fx = fx;
    r->fy = fy;
    r->boost = boost;
    r->inputAt = now();
    return true;
}

// ---- Riding to far jobs -----------------------------------------------------------------------

void RidingSystem::lookForTrips() {
    entt::registry& reg = things_.registry();
    order_.clear();
    for (const auto [e, worker, mover, pos] : reg.view<const Worker, const Mover, const Position>().each()) {
        (void)worker;
        if (saved_.trips && (now() + static_cast<int64_t>(entt::to_integral(e))) % rules_.tripEvery == 0 && !mover.arrived() && !mover.hold && pos.level == 0) {
            order_.push_back(e);
        }
    }
    for (const auto [e, own, mover, pos] : reg.view<const OwnRide, const Mover, const Position>(entt::exclude<Worker>).each()) {
        (void)own;
        if ((now() + static_cast<int64_t>(entt::to_integral(e))) % rules_.tripEvery == 0 && !mover.arrived() && !mover.hold && pos.level == 0) {
            order_.push_back(e);
        }
    }
    if (order_.empty()) {
        return;
    }
    std::sort(order_.begin(), order_.end());
    struct Offer {
        Entity animal;
        uint32_t craft;
        float x, y;
    };
    std::vector<Offer> offers;
    bool gathered = false;
    std::string ignored;
    const std::vector<Entity> walkers = order_;
    for (const Entity pawn : walkers) {
        if (!walksFar(pawn) || reg.any_of<Rider, MountUp, GotOff>(pawn) || (busy_ && busy_(pawn))) {
            continue;
        }
        const OwnRide* const own = reg.try_get<OwnRide>(pawn);
        Mover& mover = reg.get<Mover>(pawn);
        const Position pos = reg.get<Position>(pawn);
        bool ends = false;
        // Their own they don't leave behind, so a shorter way is worth it to them.
        const float least = own != nullptr ? kRideOwnWorth * rules_.tripMin : rules_.tripMin;
        if (openWay(pawn, mover, least, ends) < least) {
            continue;
        }
        if (!gathered && own == nullptr) {
            gathered = true;
            for (const auto [e, a, thing, at] : reg.view<const Animal, const Thing, const Position>().each()) {
                const OwnMount* const kept = reg.try_get<OwnMount>(e);
                if (!a.wild && (kept == nullptr || kept->former) && spec(thing.def) != nullptr && at.level == 0 && !animals_.asleep(e) && canRide(pawn, e, false, ignored)) {
                    offers.push_back(Offer{e, 0, at.x, at.y});
                }
            }
            std::sort(offers.begin(), offers.end(), [](const Offer& a, const Offer& b) { return a.animal < b.animal; });
            for (const Aircraft& a : aircraft_.all()) {
                const AircraftSpec* s = aircraft_.spec(a.def);
                if (s != nullptr && s->ground && !s->boat && s->rideable && !s->groundGun && a.rider == kNoEntity && a.phase == AircraftPhase::Parked &&
                    a.faction == kPlayerFaction && a.id != saved_.playersCraft && (a.own.mount == 0 || a.own.former) && a.hp > 0.4f * s->maxHp) {
                    offers.push_back(Offer{kNoEntity, a.id, a.x, a.y});
                }
            }
        }
        std::vector<Offer> theirs;
        if (own != nullptr) {
            const Aircraft* const a = own->craft != 0 ? aircraft_.find(own->craft) : nullptr;
            if (a != nullptr && a->rider == kNoEntity && a->phase == AircraftPhase::Parked) {
                theirs.push_back(Offer{kNoEntity, a->id, a->x, a->y});
            } else if (own->mount != kNoEntity && canRide(pawn, own->mount, true, ignored) && reg.get<Position>(own->mount).level == 0) {
                theirs.push_back(Offer{own->mount, 0, reg.get<Position>(own->mount).x, reg.get<Position>(own->mount).y});
            }
        }
        const std::vector<Offer>& open = own != nullptr ? theirs : offers;
        const Offer* best = nullptr;
        const Offer* far = nullptr;
        const Offer* tight = nullptr;  // one that can't take the way the walker is on
        float bestD = rules_.tripNear;
        float farD = rules_.tripCall;
        for (const Offer& o : open) {
            const float d = rideDist(pos.x, pos.y, o.x, o.y);
            if (d < bestD && calls_ != nullptr && calls_->runOf(o.animal, o.craft) != nullptr) {
                continue;  // still coming
            }
            if (d >= bestD) {
                if (d < farD && best == nullptr && calls_ != nullptr && !calls_->asked(pawn, o.animal, o.craft)) {
                    far = &o;
                    farD = d;
                }
                continue;
            }
            bool spoken = false;
            for (const auto [e, up] : reg.view<const MountUp>().each()) {
                (void)e;
                spoken = spoken || (o.animal != kNoEntity ? up.mount == o.animal : up.craft == o.craft);
            }
            Rider as;
            as.mount = o.animal;
            const CellPos to = mover.path[mover.next];
            const float tx = static_cast<float>(to.x) + 0.5f;
            const float ty = static_cast<float>(to.y) + 0.5f;
            if (spoken || !straightWalkIsClear(map_, pos.x, pos.y, o.x, o.y, kPawnRadius, 0)) {
                continue;
            }
            if (!straightClear(as, o.x, o.y, tx, ty)) {
                tight = &o;
                continue;
            }
            if (o.craft != 0) {
                // A machine needs more room than the way was made for: the legs ahead must have it.
                bool room = true;
                float x = tx;
                float y = ty;
                float way = 0.0f;
                for (size_t i = mover.next + 1; i < mover.path.size() && room && way < rules_.tripMin; ++i) {
                    const float nx = static_cast<float>(mover.path[i].x) + 0.5f;
                    const float ny = static_cast<float>(mover.path[i].y) + 0.5f;
                    room = straightClear(as, x, y, nx, ny);
                    way += rideDist(x, y, nx, ny);
                    x = nx;
                    y = ny;
                }
                if (!room) {
                    tight = &o;
                    continue;
                }
            }
            best = &o;
            bestD = d;
        }
        if (best == nullptr && tight != nullptr) {
            // A way of its own then, with room for it all along; the last of it is walked.
            const CellPos end = mover.path.back();
            std::vector<std::pair<float, float>> way;
            if (calls_ == nullptr || end.level != 0 || !calls_->mayLook() ||
                !calls_->wayTo(tight->craft != 0, tight->craft != 0 ? aircraft_.find(tight->craft)->def : reg.get<Thing>(tight->animal).def, tight->x, tight->y, end, kRideWideEnd, way)) {
                continue;
            }
            mover.path.clear();
            mover.next = 0;
            for (const auto& [wx, wy] : way) {
                mover.path.push_back(CellPos{static_cast<int>(std::floor(wx)), static_cast<int>(std::floor(wy)), 0});
            }
            mover.path.push_back(end);
            mover.fromX = pos.x;
            mover.fromY = pos.y;
            reg.emplace<MountUp>(pawn, MountUp{tight->animal, tight->craft, 0, true, now() + kRideMountUpSteps / 2});
            continue;
        }
        if (best == nullptr) {
            // One look in four: every one of them is a way to be found.
            const bool turn = (now() / rules_.tripEvery + static_cast<int64_t>(entt::to_integral(pawn))) % 4 == 0;
            if (far != nullptr && turn && calls_->meeting() < static_cast<size_t>(rules_.meetMost)) {
                askFor(pawn, far->animal, far->craft, far->x, far->y);
            }
            continue;
        }
        // By way of the mount: its cell goes in front of the rest of the route.
        mover.path.insert(mover.path.begin() + static_cast<std::ptrdiff_t>(mover.next),
                          CellPos{static_cast<int>(std::floor(best->x)), static_cast<int>(std::floor(best->y)), 0});
        mover.fromX = pos.x;
        mover.fromY = pos.y;
        reg.emplace<MountUp>(pawn, MountUp{best->animal, best->craft, 0, true, now() + kRideMountUpSteps / 2});
    }
}

// A colonist at work, or somebody who came to the map on a mount and isn't fighting now.
bool RidingSystem::walksFar(Entity pawn) const {
    const entt::registry& reg = things_.registry();
    if (!things_.spawned(pawn) || reg.any_of<Animal, PlayerControl, Prisoner, KnockedDown, Stunned>(pawn) || health_.incapacitated(pawn)) {
        return false;
    }
    const Fighter* const f = reg.try_get<Fighter>(pawn);
    if (reg.all_of<OwnRide>(pawn)) {
        return f == nullptr || (!f->drafted && f->known.empty() && f->target == kNoEntity && f->mode != FightMode::Shelter && f->mode != FightMode::Seize &&
                                f->mode != FightMode::Rescue);
    }
    return f == nullptr && !reg.any_of<Visitor, CaravanMember, Outing>(pawn) && fighters_.factionOf(pawn) == kPlayerFaction;
}

// Sends that mount to where the pawn's way and its own come together, if the ride after that is still worth it.
bool RidingSystem::askFor(Entity pawn, Entity animal, uint32_t craft, float x, float y) {
    const entt::registry& reg = things_.registry();
    const Mover& mover = reg.get<Mover>(pawn);
    const Position& pos = reg.get<Position>(pawn);
    const float walks = std::max(0.01f, mover.metresPerStep);
    const float comes = craft != 0 ? 8.0f / kRideStepsPerSecond : std::max(0.01f, reg.get<Mover>(animal).metresPerStep * rules_.run);
    bool ends = false;
    const float whole = openWay(pawn, mover, 3.0f * rules_.tripMin, ends);
    const float worth = (reg.all_of<OwnRide>(pawn) ? kRideOwnWorth : 1.0f) * kRideMeetWorth * rules_.tripMin;
    float px = pos.x;
    float py = pos.y;
    float way = 0.0f;
    for (size_t i = mover.next; i < mover.path.size(); ++i) {
        const float tx = static_cast<float>(mover.path[i].x) + 0.5f;
        const float ty = static_cast<float>(mover.path[i].y) + 0.5f;
        const float len = rideDist(px, py, tx, ty);
        const int parts = std::max(1, static_cast<int>(std::ceil(len / kRideMeetEveryM)));
        for (int k = 1; k <= parts; ++k) {
            const float t = static_cast<float>(k) / static_cast<float>(parts);
            const float mx = px + (tx - px) * t;
            const float my = py + (ty - py) * t;
            const float at = way + len * t;
            if (whole - at < worth) {
                return false;
            }
            const CellPos meet{static_cast<int>(std::floor(mx)), static_cast<int>(std::floor(my)), 0};
            if (at / walks >= 1.3f * rideDist(x, y, mx, my) / comes + kRideMeetSpare && openCell(meet) && map_.obstacleDm(meet) == 0) {
                return calls_->mayLook() && calls_->ask(pawn, animal, craft, meet);
            }
        }
        way += len;
        px = tx;
        py = ty;
    }
    return false;
}

// What other people came on waits where they left it, for as long as they are about.
void RidingSystem::keepOwnRides() {
    if (now() % rules_.tripEvery != 0) {
        return;
    }
    entt::registry& reg = things_.registry();
    order_.clear();
    for (const Entity e : reg.view<const OwnRide>()) {
        order_.push_back(e);
    }
    std::sort(order_.begin(), order_.end());
    for (const Entity e : order_) {
        const OwnRide own = reg.get<OwnRide>(e);
        const Health* const health = reg.try_get<Health>(e);
        const Aircraft* const a = own.craft != 0 ? aircraft_.find(own.craft) : nullptr;
        const bool there = own.craft != 0 ? a != nullptr && rideMachineRuns(*a)
                                          : things_.spawned(own.mount) && reg.all_of<Animal, Health>(own.mount) && !reg.get<Health>(own.mount).dead;
        if (!there || (health != nullptr && health->dead) || reg.all_of<Prisoner>(e) || fighters_.factionOf(e) == kPlayerFaction) {
            reg.remove<OwnRide>(e);
            continue;
        }
        if (own.mount != kNoEntity && !reg.all_of<Mount>(own.mount) && reg.get<Animal>(own.mount).temper == AnimalTemper::Calm &&
            reg.get<Animal>(own.mount).mode != AnimalMode::Flee) {
            animals_.hold(own.mount, time_.seconds + 4 * rules_.tripEvery);
        }
    }
    order_.clear();
}

void RidingSystem::gatherBodies() {
    if (bodiesAt_ == now()) {
        return;
    }
    bodiesAt_ = now();
    bodies_.clear();
    const entt::registry& reg = things_.registry();
    for (const auto [e, health, pos, mover] : reg.view<const Health, const Position, const Mover>(entt::exclude<Animal>).each()) {
        if (pos.level == 0 && !health.dead && things_.spawned(e)) {
            bodies_.push_back(Walker{pos.x, pos.y, mover.vx * kRideStepsPerSecond, mover.vy * kRideStepsPerSecond, e});
        }
    }
    std::sort(bodies_.begin(), bodies_.end(), [](const Walker& a, const Walker& b) { return a.x != b.x ? a.x < b.x : a.e < b.e; });
}

// The speed (metres a second) it may go at for whoever is in its way; a big number when nobody is.
float RidingSystem::roomFor(Entity driver, float speed, float brake) {
    const Rider* const r = of(driver);
    const Aircraft* const a = r != nullptr && r->craft != 0 ? aircraft_.find(r->craft) : nullptr;
    return a != nullptr ? yieldTo(driver, *r, a->x, a->y, std::cos(a->yaw), std::sin(a->yaw), speed, brake) : 0.0f;
}

float RidingSystem::yieldTo(Entity pawn, const Rider& r, float x, float y, float hx, float hy, float speed, float brake) {
    gatherBodies();
    const entt::registry& reg = things_.registry();
    const float look = speed * speed / (2.0f * brake) + rules_.yieldRoom + 3.0f;
    const float wide = bodyRadius(r) + 0.55f;
    const bool down = ridesDown(reg, pawn);
    float most = 1.0e6f;
    const auto first = std::lower_bound(bodies_.begin(), bodies_.end(), x - look, [](const Walker& a, float value) { return a.x < value; });
    for (auto it = first; it != bodies_.end() && it->x <= x + look; ++it) {
        const float dx = it->x - x;
        const float dy = it->y - y;
        const float ahead = dx * hx + dy * hy;
        if (it->e == pawn || ahead <= 0.0f || ahead > look || !reg.valid(it->e)) {
            continue;
        }
        // Where they will be when it gets there: somebody about to step into its way counts as well.
        const float in = std::min(1.0f, ahead / std::max(2.0f, speed));
        const float side = dx * hy - dy * hx;
        const float then = side + (it->vx * hy - it->vy * hx) * in;
        if (std::min(std::fabs(side), std::fabs(then)) > wide && side * then > 0.0f) {
            continue;
        }
        const Rider* const other = reg.try_get<Rider>(it->e);
        if (other != nullptr && r.craft != 0 && other->craft == r.craft) {
            continue;
        }
        if (down && fighters_.sideOf(it->e) != fighters_.sideOf(pawn) && !reg.any_of<Visitor, Prisoner>(it->e)) {
            continue;
        }
        most = std::min(most, rideStopSpeed(brake, ahead - rules_.yieldRoom) + std::max(0.0f, it->vx * hx + it->vy * hy));
    }
    return most;
}

// A colonist on its way to a job gets off where the ride ends: near the end of the way, or where a door, a wall or the
// stairs begin.
bool RidingSystem::endTrip(Entity pawn, Rider& r, const Mover& mover) {
    bool ends = false;
    if (mover.arrived() || mover.hold || mover.gaveUp || openWay(pawn, mover, rules_.tripOff + 1.0f, ends) <= rules_.tripOff) {
        if (r.pace * kRideStepsPerSecond > 5.0f && !mover.hold) {
            return false;  // slowing down first (wantedPace)
        }
        std::string ignored;
        dismount(pawn, ignored);
        return true;
    }
    return false;
}

// ---- Every step -------------------------------------------------------------------------------

void RidingSystem::prepare() {
    entt::registry& reg = things_.registry();
    keepOwnRides();
    lookForTrips();
    order_.clear();
    for (const auto [e, m] : reg.view<const Mount>(entt::exclude<Led, Called>).each()) {
        const Rider* up = of(m.rider);
        if (up == nullptr || up->mount != e) {
            order_.push_back(e);  // its rider is gone from the game (destroyed, not killed)
        }
    }
    std::sort(order_.begin(), order_.end());
    for (const Entity e : order_) {
        const Entity gone = reg.get<Mount>(e).rider;
        Rider was;
        was.mount = e;
        letGo(gone, was);
    }
    order_.clear();
    for (const auto [e, off] : reg.view<GotOff>().each()) {
        if (--off.left <= 0 || !things_.spawned(e) || health_.incapacitated(e) || reg.any_of<KnockedDown, Stunned>(e)) {
            order_.push_back(e);
        }
    }
    for (const Entity e : order_) {
        reg.remove<GotOff>(e);
    }
    order_.clear();
    for (const Entity e : reg.view<Saddled>()) {
        if (!reg.all_of<Mount>(e) && animals_.asleep(e)) {
            order_.push_back(e);  // unsaddled for the night
        }
    }
    for (const Entity e : order_) {
        reg.remove<Saddled>(e);
    }
    order_.clear();
    for (const Entity e : reg.view<MountUp>()) {
        order_.push_back(e);
    }
    std::sort(order_.begin(), order_.end());
    for (const Entity e : order_) {
        tryMountUp(e, reg.get<MountUp>(e));
    }
    order_.clear();
    for (const Entity e : reg.view<Rider>()) {
        order_.push_back(e);
    }
    std::sort(order_.begin(), order_.end());
    for (const Entity pawn : order_) {
        if (!reg.valid(pawn) || !reg.all_of<Rider>(pawn)) {
            continue;
        }
        Rider& r = reg.get<Rider>(pawn);
        if (!things_.spawned(pawn) || !reg.all_of<Position, Mover>(pawn)) {
            letGo(pawn, r);  // off the map some other way (a caravan, a pod)
            reg.remove<Rider>(pawn);
            continue;
        }
        if (rideOnTrain(r.craft)) {
            continue;
        }
        const bool out = health_.incapacitated(pawn);
        // A horse that is alight bolts and throws its rider; one that is alight itself jumps off to run about (fire.md).
        if ((r.mount != kNoEntity && reg.valid(r.mount) && reg.all_of<Burning>(r.mount)) ||
            (reg.all_of<Burning>(pawn) && !reg.all_of<PlayerControl>(pawn))) {
            throwOff(pawn);
            continue;
        }
        if (r.mount != kNoEntity) {
            const bool there = reg.valid(r.mount) && things_.spawned(r.mount) && reg.all_of<Mount>(r.mount) && reg.get<Mount>(r.mount).rider == pawn;
            if (out || !there || health_.incapacitated(r.mount) || reg.all_of<KnockedDown>(pawn) || reg.all_of<KnockedDown>(r.mount)) {
                throwOff(pawn);
                continue;
            }
        } else {
            const Aircraft* a = aircraft_.find(r.craft);
            const AircraftSpec* s = a != nullptr ? aircraft_.spec(a->def) : nullptr;
            if (r.seat == 0 && (a == nullptr || a->rider != pawn)) {
                const Rider was = r;  // the machine let it off, or threw it, itself
                reg.remove<Rider>(pawn);
                startOff(pawn, was);
                continue;
            }
            if (s == nullptr || !rideMachineRuns(*a) || (out && r.seat > 0) || (s->lean && reg.all_of<KnockedDown>(pawn))) {
                throwOff(pawn);
                continue;
            }
        }
        Mover& mover = reg.get<Mover>(pawn);
        if (r.boarding > 0) {
            --r.boarding;
            r.pace = 0.0f;
            r.idle = 0;
            mover.vx = 0.0f;
            mover.vy = 0.0f;
            mover.pace = 0.0f;
            continue;
        }
        const Fighter* f = reg.try_get<Fighter>(pawn);
        if (reg.all_of<RoadDriver>(pawn) && !reg.all_of<PlayerControl>(pawn) && (f == nullptr || reg.all_of<Visitor>(pawn))) {
            r.trip = false;  // RoadTraffic has the wheel
            r.idle = 0;
            continue;
        }
        const PartyMember* party = reg.try_get<PartyMember>(pawn);
        if (reg.all_of<PlayerControl>(pawn) || f != nullptr || (party != nullptr && party->with && party->ride)) {
            r.trip = false;
            r.idle = 0;
        } else if (r.trip) {
            if (endTrip(pawn, r, mover)) {
                continue;
            }
        } else {
            const Aircraft* a = r.craft != 0 ? aircraft_.find(r.craft) : nullptr;
            const bool driven = a != nullptr && a->input.step >= 0 && now() - a->input.step <= kRideInputSteps;
            r.idle = driven ? 0 : r.idle + 1;
            if (r.idle > rules_.idleSteps) {
                std::string ignored;
                dismount(pawn, ignored);
                continue;
            }
        }
        if (r.mount != kNoEntity) {
            rideAnimal(pawn, r);
        } else if (r.seat == 0) {
            drive(pawn, r);
        } else {
            passenger(pawn, r);
        }
    }
}

// The pace an animal is asked for now, metres a step.
float RidingSystem::wantedPace(Entity pawn, Rider& r, float own) const {
    const entt::registry& reg = things_.registry();
    const Mover& mover = reg.get<Mover>(pawn);
    if (mover.arrived()) {
        return 0.0f;
    }
    const Fighter* f = reg.try_get<Fighter>(pawn);
    const float speedNow = r.pace * kRideStepsPerSecond;
    // As far as it needs to see: where it could stop, and a little on.
    const float look = speedNow * speedNow / (2.0f * rules_.brake) + 14.0f;
    bool ends = false;
    const float way = openWay(pawn, mover, look, ends);
    float factor = rules_.everyday;
    if (r.trip || (f != nullptr && reg.all_of<OwnRide>(pawn) && f->known.empty() && (f->mode == FightMode::Fight || reg.all_of<Visitor>(pawn)))) {
        factor = rules_.run;
    } else if (f != nullptr && (!f->known.empty() || f->moveOrdered || f->fallingBack || f->mode == FightMode::Flee)) {
        const bool hurry = way > 12.0f || f->fallingBack || f->mode == FightMode::Flee || f->target != kNoEntity;
        factor = hurry && !r.blown ? rules_.gallop : rules_.run;
    } else if (const PartyMember* party = reg.try_get<PartyMember>(pawn); party != nullptr && party->with && party->hurry > 0) {
        factor = party->hurry > 1 && !r.blown ? rules_.gallop : rules_.run;
    }
    float want = own * factor;
    if (way < look) {
        const float stop = r.trip ? rules_.tripOff - 1.0f : 0.0f;
        want = std::min(want, std::max(0.8f, rideStopSpeed(rules_.brake, way - stop)) / kRideStepsPerSecond);
    }
    return want;
}

void RidingSystem::rideAnimal(Entity pawn, Rider& r) {
    entt::registry& reg = things_.registry();
    const Mover& beast = reg.get<Mover>(r.mount);
    const Health* health = reg.try_get<Health>(r.mount);
    const Position& pos = reg.get<Position>(pawn);
    const float own = beast.metresPerStep * (health != nullptr ? health->movingFactor : 1.0f) * (groundFactor_ ? groundFactor_(cellOf(pos)) : 1.0f);
    if (own <= 0.0f) {
        throwOff(pawn);  // it can't carry anyone any more
        return;
    }
    if (reg.all_of<PlayerControl>(pawn)) {
        handsOnReins(pawn, r);
    } else {
        float want = wantedPace(pawn, r, own);
        const float perStep = 1.0f / (kRideStepsPerSecond * kRideStepsPerSecond);
        const Mover& mover = reg.get<Mover>(pawn);
        if (want > 0.0f) {
            // Along the way it goes, not the way it looks.
            float hx = static_cast<float>(mover.path[mover.next].x) + 0.5f - pos.x;
            float hy = static_cast<float>(mover.path[mover.next].y) + 0.5f - pos.y;
            const float len = std::sqrt(hx * hx + hy * hy);
            hx = len > 0.5f ? hx / len : r.headX;
            hy = len > 0.5f ? hy / len : r.headY;
            const float room = yieldTo(pawn, r, pos.x, pos.y, hx, hy, r.pace * kRideStepsPerSecond, rules_.brake) / kRideStepsPerSecond;
            r.held = room < std::min(want, kRideCrawl) ? r.held + 1 : 0;
            want = std::min(want, r.held > kRideHeldSteps ? std::max(room, kRideCrawl) : room);  // long enough: it picks its way past
        }
        r.pace = rideApproach(r.pace, want, (want > r.pace ? rules_.accel : rules_.brake) * perStep);
    }
    // Wind: a gallop spends it, anything slower brings it back.
    if (r.pace > own * rules_.run * 1.05f) {
        r.wind = std::max(0.0f, r.wind - 1.0f / (rules_.gallopSeconds * kRideStepsPerSecond));
        r.blown = r.blown || r.wind <= 0.0f;
    } else {
        r.wind = std::min(1.0f, r.wind + 1.0f / (rules_.windBackSeconds * kRideStepsPerSecond));
        r.blown = r.blown && r.wind < 0.5f;
    }
}

// The player's horse: it gathers speed along the way it points and turns toward the way asked for, tighter when slow.
void RidingSystem::handsOnReins(Entity pawn, Rider& r) {
    entt::registry& reg = things_.registry();
    Position& pos = reg.get<Position>(pawn);
    Mover& mover = reg.get<Mover>(pawn);
    rideClearRoute(mover, pos);
    const Mover& beast = reg.get<Mover>(r.mount);
    const Health* health = reg.try_get<Health>(r.mount);
    const float own = beast.metresPerStep * (health != nullptr ? health->movingFactor : 1.0f) * (groundFactor_ ? groundFactor_(cellOf(pos)) : 1.0f);
    const bool fresh = r.inputAt >= 0 && now() - r.inputAt <= kRideInputSteps;
    const float throttle = fresh ? std::min(1.0f, std::sqrt(r.fx * r.fx + r.fy * r.fy)) : 0.0f;
    float want = 0.0f;
    if (throttle > 0.05f) {
        const float ux = r.fx / throttle;
        const float uy = r.fy / throttle;
        const float along = r.headX * ux + r.headY * uy;  // 1 the way it points, -1 behind it
        const float top = own * rules_.gallop;
        rideTurnTo(r.headX, r.headY, ux, uy,
                   rules_.turnDegrees * kRidePi / 180.0f / kRideStepsPerSecond * (1.0f - 0.55f * std::min(1.0f, r.pace / std::max(1.0e-4f, top))));
        want = throttle * own * (r.boost && !r.blown ? rules_.gallop : rules_.run);
        // Asked to go the other way, it slows and comes round.
        want *= std::clamp(0.45f + 0.75f * along, 0.15f, 1.0f);
    }
    const float perStep = 1.0f / (kRideStepsPerSecond * kRideStepsPerSecond);
    r.pace = rideApproach(r.pace, want, (want > r.pace ? rules_.accel : rules_.brake) * perStep);
    const float step = r.pace * walkSpeedFactor(map_, pos.x, pos.y, r.headX, r.headY) * footingSpeedFactor(map_, pos.x, pos.y, r.headX, r.headY);
    float vx = r.headX * step;
    float vy = r.headY * step;
    const float radius = rules_.bodyRadius * 0.8f;
    const auto fits = [&](float x, float y) {
        if (outside_ && (x < 1.0f || y < 1.0f || x > static_cast<float>(map_.width()) - 1.0f || y > static_cast<float>(map_.height()) - 1.0f)) {
            return outside_(x, y, radius);
        }
        return openCell(CellPos{static_cast<int>(std::floor(x)), static_cast<int>(std::floor(y)), 0}) && pawnFitsAt(map_, x, y, radius, 0) &&
               clearOfTrunks(map_, x, y, radius, 0);
    };
    if (step > 0.0f && fits(pos.x, pos.y)) {
        // A horse won't run into a tree or a wall: it swings to whichever side is open, a stride ahead, and only stops
        // where there is none.
        const float ahead = 0.6f + r.pace * kRideStepsPerSecond * 0.12f;
        const auto open = [&](float hx, float hy) {
            return fits(pos.x + hx * step, pos.y + hy * step) && fits(pos.x + hx * ahead * 0.5f, pos.y + hy * ahead * 0.5f) &&
                   fits(pos.x + hx * ahead, pos.y + hy * ahead);
        };
        if (!open(r.headX, r.headY)) {
            // The side the player asks for first.
            const float lean = r.headX * r.fy - r.headY * r.fx >= 0.0f ? 1.0f : -1.0f;
            static constexpr float kSwing[8] = {0.25f, -0.25f, 0.5f, -0.5f, 0.85f, -0.85f, 1.25f, -1.25f};
            bool found = false;
            for (const float swing : kSwing) {
                float s = 0.0f;
                float c = 1.0f;
                rideSinCos(swing * lean, s, c);
                const float hx = r.headX * c - r.headY * s;
                const float hy = r.headX * s + r.headY * c;
                if (open(hx, hy)) {
                    const float slow = std::fabs(swing) > 0.6f ? 0.6f : 1.0f;
                    vx = hx * step * slow;
                    vy = hy * step * slow;
                    rideTurnTo(r.headX, r.headY, hx, hy, 2.0f * rules_.turnDegrees * kRidePi / 180.0f / kRideStepsPerSecond);
                    found = true;
                    break;
                }
            }
            if (!found && !fits(pos.x + vx, pos.y + vy)) {
                vx = vy = 0.0f;
            }
            if (!found || step * step > vx * vx + vy * vy + 1.0e-8f) {
                r.pace = std::min(r.pace, std::max(0.8f / kRideStepsPerSecond, 0.9f * r.pace));
            }
        }
    }
    pos.x += vx;
    pos.y += vy;
    pos.level = 0;
    mover.vx = vx;
    mover.vy = vy;
    mover.pace = r.pace;
}

// A driver without the player: it follows its route like a driver, eyes a little ahead, slow into the corners.
void RidingSystem::drive(Entity pawn, Rider& r) {
    entt::registry& reg = things_.registry();
    const Fighter* f = reg.try_get<Fighter>(pawn);
    if (reg.all_of<PlayerControl>(pawn)) {
        saved_.playersCraft = r.craft;
        return;
    }
    if (f == nullptr && !r.trip) {
        return;
    }
    for (const auto [e, other] : reg.view<const Rider>().each()) {
        if (other.craft == r.craft && other.boarding > 0) {  // someone is still getting in
            std::string waits;
            AircraftInput still;
            still.steerYaw = aircraft_.find(r.craft)->yaw;
            aircraft_.pilot(pawn, still, waits);
            return;
        }
    }
    const Aircraft& a = *aircraft_.find(r.craft);
    const AircraftSpec& s = *aircraft_.spec(a.def);
    if (s.boat) {
        return;  // steered over the water by BoatSystem
    }
    Mover& mover = reg.get<Mover>(pawn);
    const float noseX = std::cos(a.yaw);
    const float noseY = std::sin(a.yaw);
    const float speed = a.vx * noseX + a.vy * noseY;
    const float reach = r.trip ? 2.0f : 2.5f;
    const auto spot = [&](size_t i, float& x, float& y) {
        x = static_cast<float>(mover.path[i].x) + 0.5f;
        y = static_cast<float>(mover.path[i].y) + 0.5f;
    };
    AircraftInput in;
    float wx = 0.0f;
    float wy = 0.0f;
    while (!mover.arrived() && mover.path[mover.next].level == 0) {
        spot(mover.next, wx, wy);
        const float legX = wx - mover.fromX;
        const float legY = wy - mover.fromY;
        const float leg = std::sqrt(legX * legX + legY * legY);
        const float along = leg > 1.0e-3f ? ((a.x - mover.fromX) * legX + (a.y - mover.fromY) * legY) / leg : leg;
        const bool passed = along >= leg - 0.5f && rideDist(a.x, a.y, wx, wy) < 6.0f;
        if (rideDist(a.x, a.y, wx, wy) > reach && !passed) {
            break;
        }
        mover.fromX = wx;
        mover.fromY = wy;
        ++mover.next;
    }
    float want = 0.0f;
    const float backing = -std::min(1.0f, s.reverseSpeed);
    if (!mover.arrived() && mover.path[mover.next].level == 0) {
        // The spot to steer at: on its leg, a little ahead, on round the corner.
        const float ahead = std::clamp(std::fabs(speed) * 0.7f, 3.0f, 12.0f);
        const float legX = wx - mover.fromX;
        const float legY = wy - mover.fromY;
        const float leg = std::max(1.0e-3f, std::sqrt(legX * legX + legY * legY));
        const float along = std::clamp(((a.x - mover.fromX) * legX + (a.y - mover.fromY) * legY) / leg, 0.0f, leg);
        float atX = wx;
        float atY = wy;
        if (along + ahead < leg) {
            atX = mover.fromX + legX / leg * (along + ahead);
            atY = mover.fromY + legY / leg * (along + ahead);
        } else if (mover.next + 1 < mover.path.size() && mover.path[mover.next + 1].level == 0) {
            float nx = 0.0f;
            float ny = 0.0f;
            spot(mover.next + 1, nx, ny);
            const float on = std::max(1.0e-3f, rideDist(wx, wy, nx, ny));
            const float over = std::min(on, along + ahead - leg) * 0.5f;
            atX = wx + (nx - wx) / on * over;
            atY = wy + (ny - wy) / on * over;
        }
        const float dx = atX - a.x;
        const float dy = atY - a.y;
        const float dist = std::max(0.1f, std::sqrt(dx * dx + dy * dy));
        const bool flat = f != nullptr && (f->fallingBack || f->mode == FightMode::Flee);
        want = flat && s.boostSpeed > 0.0f ? s.boostSpeed : s.maxSpeed;
        if (reg.all_of<Visitor>(pawn)) {
            want = std::min(want, kRideConvoySpeed);  // goods on the road, with others behind
        }
        const float brake = 0.6f * s.brake;
        const float off = std::fabs(rideAngleTo(a.yaw, std::atan2(dy, dx)));
        if (off > 0.15f) {
            const float round = dist / (2.0f * std::sin(std::min(off, kRidePi * 0.5f)));
            want = std::min(want, std::max(2.5f, std::sqrt(0.55f * s.rollG * kRideGravity * round)));
        }
        const float toCorner = rideDist(a.x, a.y, wx, wy);
        if (mover.next + 1 < mover.path.size() && mover.path[mover.next + 1].level == 0) {
            float nx = 0.0f;
            float ny = 0.0f;
            spot(mover.next + 1, nx, ny);
            const float bend = std::fabs(rideAngleTo(std::atan2(wy - a.y, wx - a.x), std::atan2(ny - wy, nx - wx)));
            const float corner = std::max(3.0f, s.maxSpeed * (1.0f - bend / 1.3f));
            want = std::min(want, std::sqrt(corner * corner + 2.0f * brake * std::max(0.0f, toCorner - 3.0f)));
        }
        const float look = speed * speed / (2.0f * brake) + 12.0f;
        bool ends = false;
        const float way = openWay(pawn, mover, look, ends);
        if (way < look) {
            const float stop = r.trip ? rules_.tripOff - 1.0f : 1.0f;
            want = std::min(want, std::max(1.5f, rideStopSpeed(brake, way - stop)));
        }
        const float room = yieldTo(pawn, r, a.x, a.y, noseX, noseY, std::max(0.0f, speed), brake);
        r.held = room < 0.6f ? r.held + 1 : 0;
        want = std::min(want, r.held > kRideHeldSteps ? std::max(room, 1.0f) : room);
        const bool waits = r.held > 0 && r.held <= kRideHeldSteps;
        const bool boost = want > s.maxSpeed && s.boostSpeed > s.maxSpeed;
        const float throttle = std::clamp(want / (boost ? s.boostSpeed : s.maxSpeed), 0.11f, 1.0f);
        in.fx = waits ? 0.0f : dx / dist * throttle;  // no throttle: it brakes
        in.fy = waits ? 0.0f : dy / dist * throttle;
        in.boost = boost;
        if (r.backing > 0) {
            --r.backing;
            in.fx = noseX * backing;
            in.fy = noseY * backing;
        } else if (std::fabs(speed) < 0.4f && !waits) {
            if (++r.stuck > kRideStuckSteps) {
                r.stuck = 0;
                r.backing = kRideBackSteps;
                if (++r.idle >= kRideMaxBacks) {
                    // No way through for it: it stops here, and whoever sent it thinks again.
                    r.idle = 0;
                    r.backing = 0;
                    rideClearRoute(mover, reg.get<Position>(pawn));
                    mover.gaveUp = true;
                }
            }
        } else if (std::fabs(speed) > 2.0f) {
            r.stuck = 0;
        }
    } else {
        r.stuck = 0;
        r.backing = 0;
    }
    if (s.groundGun && r.gunOn) {
        const float muzzle = s.muzzles.size() >= 3 ? s.muzzles[2] : 1.5f;
        in.steerYaw = std::atan2(r.gunY - a.y, r.gunX - a.x);
        in.steerPitch = std::atan2(r.gunZ - (a.z + muzzle), std::max(0.5f, rideDist(a.x, a.y, r.gunX, r.gunY))) * 180.0f / kRidePi;
        in.fire = r.trigger && std::fabs(rideAngleTo(a.yaw + a.turretYaw, in.steerYaw)) < 0.05f &&
                  std::fabs(a.aimPitch - std::clamp(in.steerPitch, s.gunPitchMin, s.gunPitchMax)) < 2.0f;
    } else {
        in.steerYaw = a.yaw;
    }
    r.gunOn = false;
    r.trigger = false;
    std::string ignored;
    aircraft_.pilot(pawn, in, ignored);
}

// Riding along. Nobody at the wheel of a machine that has stopped, in a fight or on the run: it slides over and drives.
void RidingSystem::passenger(Entity pawn, Rider& r) {
    entt::registry& reg = things_.registry();
    const Aircraft& a = *aircraft_.find(r.craft);
    if (a.rider != kNoEntity || reg.any_of<PlayerControl, StoryPerson>(pawn) || !reg.all_of<Fighter>(pawn) || a.vx * a.vx + a.vy * a.vy > 4.0f ||
        reg.any_of<KnockedDown, Stunned>(pawn)) {
        return;
    }
    const uint32_t craft = r.craft;
    const bool stay = r.stay;
    std::string ignored;
    reg.remove<Rider>(pawn);
    if (mountCraft(pawn, craft, 0, false, ignored)) {
        reg.get<Rider>(pawn).stay = stay;
    } else if (putDown_) {
        const Position pos = reg.get<Position>(pawn);
        putDown_(pawn, pos.x, pos.y);
    }
}

void RidingSystem::updateAim(Entity pawn, Rider& r) const {
    const entt::registry& reg = things_.registry();
    const float speed = r.pace * kRideStepsPerSecond;
    float moving = 1.0f;
    if (speed > 0.4f) {
        const float share = std::clamp((speed - rules_.aimWalkBelow) / std::max(0.1f, rules_.aimGallopAbove - rules_.aimWalkBelow), 0.0f, 1.0f);
        moving = speed < rules_.aimWalkBelow ? rules_.aimWalk
                 : share < 0.5f              ? rules_.aimWalk + (rules_.aimRun - rules_.aimWalk) * share * 2.0f
                                             : rules_.aimRun + (rules_.aimGallop - rules_.aimRun) * (share - 0.5f) * 2.0f;
    }
    float hands = 1.0f;
    if (r.craft != 0 && r.seat > 0) {
        hands = rules_.aimPassenger;
    } else if (r.craft != 0) {
        const Gear* gear = reg.try_get<Gear>(pawn);
        const bool two = gear != nullptr && reg.valid(gear->weapon) && combat_.needsBothHands(reg.get<Thing>(gear->weapon).def);
        hands = speed > 0.4f ? (two ? rules_.aimDriverTwoHands : rules_.aimDriver) : 1.0f;
    }
    r.aim = moving * hands;
}

void RidingSystem::sync() {
    entt::registry& reg = things_.registry();
    // Drivers the player or a command put at a wheel: riders like the rest.
    for (const Aircraft& a : aircraft_.all()) {
        const AircraftSpec* s = aircraft_.spec(a.def);
        if (a.rider == kNoEntity || s == nullptr || !s->ground || !reg.valid(a.rider) || reg.all_of<Rider>(a.rider)) {
            continue;
        }
        Rider r;
        r.craft = a.id;
        r.headX = std::cos(a.yaw);
        r.headY = std::sin(a.yaw);
        settle(a.rider, r);
        // It got on during this step; where it stood is where it last stood still or walked from.
        const Position& stood = reg.get<Position>(a.rider);
        startOn(a.rider, r, stood.x, stood.y);
        reg.emplace<Rider>(a.rider, r);
    }
    order_.clear();
    for (const Entity e : reg.view<Rider>()) {
        order_.push_back(e);
    }
    std::sort(order_.begin(), order_.end());
    for (const Entity pawn : order_) {
        Rider& r = reg.get<Rider>(pawn);
        Position* pos = reg.try_get<Position>(pawn);
        Mover* mover = reg.try_get<Mover>(pawn);
        Posture* posture = reg.try_get<Posture>(pawn);
        if (pos == nullptr || mover == nullptr || posture == nullptr) {
            continue;
        }
        if (r.mount != kNoEntity) {
            if (!reg.valid(r.mount) || !reg.all_of<Position, Mover, Posture>(r.mount)) {
                continue;  // prepare throws it off next step
            }
            const float speed = std::sqrt(mover->vx * mover->vx + mover->vy * mover->vy);
            if (!reg.all_of<PlayerControl>(pawn)) {
                if (speed > 0.01f) {
                    rideTurnTo(r.headX, r.headY, mover->vx / speed, mover->vy / speed,
                               2.0f * rules_.turnDegrees * kRidePi / 180.0f / kRideStepsPerSecond);
                }
                // Held up (others in the way): it doesn't come out of that at a gallop.
                r.pace = std::min(r.pace, speed + 2.0f / kRideStepsPerSecond);
            }
            reg.get<Position>(r.mount) = *pos;
            Mover& beast = reg.get<Mover>(r.mount);
            beast.vx = mover->vx;
            beast.vy = mover->vy;
            beast.pace = r.pace;
            Posture& stands = reg.get<Posture>(r.mount);
            stands.facingX = r.headX;
            stands.facingY = r.headY;
        } else {
            const Aircraft* a = aircraft_.find(r.craft);
            const AircraftSpec* s = a != nullptr ? aircraft_.spec(a->def) : nullptr;
            if (s == nullptr) {
                continue;
            }
            const size_t at = r.seat > 0 ? static_cast<size_t>(r.seat - 1) * 3 : 0;
            if (r.seat > 0 && at + 2 < s->seats.size()) {
                float z = 0.0f;
                aircraft_.bodyPoint(*a, s->seats[at], -s->seats[at + 1], s->seats[at + 2], pos->x, pos->y, z);
                pos->level = 0;
            }
            r.headX = std::cos(a->yaw);
            r.headY = std::sin(a->yaw);
            mover->vx = a->vx / kRideStepsPerSecond;
            mover->vy = a->vy / kRideStepsPerSecond;
            r.pace = std::sqrt(mover->vx * mover->vx + mover->vy * mover->vy);
            mover->pace = r.pace;
        }
        updateAim(pawn, r);
        // The rider looks the way it goes, twisted round to whoever it is shooting at.
        const Shooter* shooter = reg.try_get<Shooter>(pawn);
        const bool shooting = shooter != nullptr && (shooter->phase == ShotPhase::Aiming || shooter->phase == ShotPhase::Firing);
        const Fighter* f = reg.try_get<Fighter>(pawn);
        const Entity at = shooting && shooter->target != kNoEntity ? shooter->target : f != nullptr ? f->target : kNoEntity;
        const Position* mark = reg.valid(at) ? reg.try_get<Position>(at) : nullptr;
        if (mark != nullptr && shootsOwnGun(pawn) && inArc(pawn, mark->x, mark->y)) {
            const float dx = mark->x - pos->x;
            const float dy = mark->y - pos->y;
            const float len = std::sqrt(dx * dx + dy * dy);
            if (len > 0.1f) {
                posture->facingX = dx / len;
                posture->facingY = dy / len;
            }
        } else if (!(shooting && shooter->player) && !(reg.all_of<PlayerControl>(pawn) && shooter != nullptr && shooter->phase != ShotPhase::Ready)) {
            posture->facingX = r.headX;
            posture->facingY = r.headY;
        }
    }
}

// ---- Saves ------------------------------------------------------------------------------------

void RidingSystem::hashState(StateHasher& h) const {
    if (saved_.trips != rules_.trips || saved_.playersCraft != 0) {  // nothing while nobody rides, so older hashes stay
        h.add(saved_.trips);
        h.add(saved_.playersCraft);
    }
}

void RidingSystem::hashThing(Entity e, StateHasher& h) const {
    const entt::registry& reg = things_.registry();
    if (const Rider* r = reg.try_get<Rider>(e)) {
        h.add(static_cast<uint64_t>(entt::to_integral(r->mount)));
        h.add(r->craft);
        h.add(static_cast<int>(r->seat));
        h.add(r->headX);
        h.add(r->headY);
        h.add(r->pace);
        h.add(r->lift);
        h.add(r->aim);
        h.add(r->wind);
        h.add(r->blown);
        h.add(r->trip);
        h.add(static_cast<int>(r->way));
        h.add(r->idle);
        h.add(r->stuck);
        h.add(r->backing);
        h.add(r->fx);
        h.add(r->fy);
        h.add(r->boost);
        h.add(r->inputAt);
        if (r->boardSteps != 0) {
            h.add(r->boarding);
            h.add(r->boardSteps);
            h.add(static_cast<int>(r->side));
            h.add(r->fromX);
            h.add(r->fromY);
        }
        if (r->stay || r->held != 0) {
            h.add(r->stay);
            h.add(r->held);
        }
    }
    if (const Mount* m = reg.try_get<Mount>(e)) {
        h.add(static_cast<uint64_t>(entt::to_integral(m->rider)));
    }
    if (const OwnRide* own = reg.try_get<OwnRide>(e)) {
        h.add(static_cast<uint64_t>(entt::to_integral(own->mount)));
        h.add(own->craft);
    }
    if (const GotOff* off = reg.try_get<GotOff>(e)) {
        h.add(static_cast<uint64_t>(entt::to_integral(off->mount)));
        h.add(off->craft);
        h.add(static_cast<int>(off->seat));
        h.add(static_cast<int>(off->side));
        h.add(off->left);
        h.add(off->steps);
    }
    if (reg.all_of<Saddled>(e)) {
        h.add(true);
    }
    if (const MountUp* up = reg.try_get<MountUp>(e)) {
        h.add(static_cast<uint64_t>(entt::to_integral(up->mount)));
        h.add(up->craft);
        h.add(static_cast<int>(up->seat));
        h.add(up->trip);
        h.add(up->until);
    }
}

}  // namespace colony
