// Boats (docs/design/boats.md): canoes, fishing boats and coasters. They are kept with the other machines (Aircraft) because they
// are ridden, steered, shot at, saved and drawn the same way; this file is how they lie on the water, move through it, take it
// in and go down. A boat floats where the water is deeper than its draft and nothing is built; it can't be driven ashore.
#include "ColonySim/Aircraft.h"

#include "ColonySim/Clock.h"
#include "ColonySim/Combat.h"
#include "ColonySim/Map.h"
#include "ColonySim/Things.h"
#include "ColonySim/Water.h"

#include <algorithm>
#include <cmath>

namespace colony {

namespace {

constexpr float kBoatPi = 3.14159265358979f;
constexpr float kBoatDt = 1.0f / static_cast<float>(kStepsPerRealSecondAt1x);
constexpr float kBoatLeakBelow = 0.35f;    // share of its hit points: under this it takes in water
constexpr float kBoatLeakPerSecond = 0.012f;  // of what sinks it, holed right through
constexpr float kBoatBailPerSecond = 0.006f;  // what a crew throws out again
constexpr float kBoatSinkSeconds = 14.0f;
constexpr float kBoatSinkSpeed = 0.9f;     // metres a second, once it lets go of the surface
constexpr float kBoatBumpKeep = 0.25f;     // speed kept, the other way, off a soft bank
constexpr float kBoatStepM = 2.6f;         // from the side to a bank or a jetty: a long step, or a plank
constexpr int kBoatInputSteps = 6;

float boatRad(float deg) { return deg * kBoatPi / 180.0f; }
float boatDeg(float rad) { return rad * 180.0f / kBoatPi; }
float boatTo(float value, float target, float most) { return value < target ? std::min(target, value + most) : std::max(target, value - most); }
float boatWrap(float a) {
    while (a > kBoatPi) {
        a -= 2.0f * kBoatPi;
    }
    while (a <= -kBoatPi) {
        a += 2.0f * kBoatPi;
    }
    return a;
}

}  // namespace

// Long swell from two ways and a short chop, metres up from still water. The same for the same place and step: what the boat rides
// is what Unreal draws when it asks (Snapshot::waves).
float boatWave(float x, float y, int64_t step, float height) {
    const float t = static_cast<float>(step % 5400000) * kBoatDt;
    const float a = std::sin(0.42f * x + 0.17f * y - 1.25f * t);
    const float b = std::sin(-0.23f * x + 0.51f * y - 1.61f * t + 1.3f);
    const float c = std::sin(1.13f * x - 0.87f * y - 3.1f * t + 0.4f);
    return height * (0.5f * a + 0.35f * b + 0.15f * c);
}

// How high the waves run at a place: by the wind, and by how much open water there is. The sea always has some swell.
float AircraftSystem::waveHeight(float x, float y) const {
    if (map_ == nullptr) {
        return 0.0f;
    }
    const CellPos c{static_cast<int>(std::floor(x)), static_cast<int>(std::floor(y)), 0};
    if (!map_->inBounds(c)) {
        return 0.0f;
    }
    const MapCoast& coast = map_->coast();
    const float s = coast.on ? coast.at(x, y).s : -1.0f;
    const float wind = std::sqrt(windX_ * windX_ + windY_ * windY_);
    const float depth = std::clamp(map_->waterDepthAt(x, y) / 2.0f, 0.2f, 1.0f);
    return s > 0.0f ? (0.10f + 0.16f * wind) * depth : 0.05f * wind * depth;
}

bool AircraftSystem::boatFits(const AircraftSpec& s, float x, float y, float yaw) const {
    if (map_ == nullptr) {
        return false;
    }
    const float cy = std::cos(yaw);
    const float sy = std::sin(yaw);
    const float half = s.length * 0.5f;
    const float side = s.beam * 0.42f;
    // Bow, stern, and points down both sides, no more than a metre apart: a pile or a rock can't slip between.
    const int along = std::max(2, static_cast<int>(std::ceil(s.length)));
    for (int i = 0; i <= along; ++i) {
        const float f = -half + s.length * static_cast<float>(i) / static_cast<float>(along);
        const float narrow = 1.0f - std::pow(std::fabs(f) / half, 3.0f);  // the hull comes to a point
        for (int k = -1; k <= 1; ++k) {
            const float l = static_cast<float>(k) * side * narrow;
            const float px = x + cy * f - sy * l;
            const float py = y + sy * f + cy * l;
            const CellPos c{static_cast<int>(std::floor(px)), static_cast<int>(std::floor(py)), 0};
            if (!map_->inBounds(c) || map_->hasDeck(c) || map_->waterDepthAt(px, py) < s.draft || map_->passage(c) == Passage::Blocked) {
                return false;
            }
        }
    }
    return true;
}

void AircraftSystem::setCondition(uint32_t id, float hp, float fuel) {
    if (Aircraft* a = get(id)) {
        a->hp = std::clamp(hp, 1.0f, spec(a->def)->maxHp);
        a->fuel = std::min(fuel, spec(a->def)->fuelTank);
    }
}

float AircraftSystem::hullGap(const Aircraft& a, float x, float y) const {
    const AircraftSpec* s = spec(a.def);
    if (s == nullptr) {
        return 1.0e9f;
    }
    const float dx = x - a.x;
    const float dy = y - a.y;
    const float half = std::max(0.0f, (s->length - s->beam) * 0.5f);
    const float f = std::clamp(dx * std::cos(a.yaw) + dy * std::sin(a.yaw), -half, half);
    const float ox = dx - std::cos(a.yaw) * f;
    const float oy = dy - std::sin(a.yaw) * f;
    return std::max(0.0f, std::sqrt(ox * ox + oy * oy) - s->beam * 0.5f);
}

bool AircraftSystem::boatLanding(const Aircraft& a, float x, float y, CellPos& out) const {
    const AircraftSpec* s = spec(a.def);
    if (s == nullptr || map_ == nullptr) {
        return false;
    }
    const int reach = static_cast<int>(std::ceil(s->length * 0.5f + kBoatStepM));
    const int cx = static_cast<int>(std::floor(a.x));
    const int cy = static_cast<int>(std::floor(a.y));
    float best = 1.0e9f;
    for (int dy = -reach; dy <= reach; ++dy) {
        for (int dx = -reach; dx <= reach; ++dx) {
            const CellPos c{cx + dx, cy + dy, 0};
            const float px = static_cast<float>(c.x) + 0.5f;
            const float py = static_cast<float>(c.y) + 0.5f;
            const float d = (px - x) * (px - x) + (py - y) * (py - y);
            if (d >= best || !map_->inBounds(c) || !map_->walkable(c) || hullGap(a, px, py) > kBoatStepM ||
                waterContactAt(*map_, px, py, 0, kPersonHeightM).swimming()) {
                continue;
            }
            best = d;
            out = c;
        }
    }
    return best < 1.0e8f;
}

bool AircraftSystem::boatClear(const Aircraft& a, const AircraftSpec& s, float x, float y, float yaw) const {
    if (!boatFits(s, x, y, yaw)) {
        return false;
    }
    for (const Aircraft& b : aircraft_) {
        const AircraftSpec* o = b.id != a.id ? spec(b.def) : nullptr;
        if (o == nullptr || !o->boat || b.phase == AircraftPhase::Wreck || b.phase == AircraftPhase::Crashing) {
            continue;
        }
        // Two hulls: each a row of circles as wide as itself.
        const float was = (a.x - b.x) * (a.x - b.x) + (a.y - b.y) * (a.y - b.y);
        const float far = (s.length + o->length) * 0.5f;
        const float now = (x - b.x) * (x - b.x) + (y - b.y) * (y - b.y);
        if (now > far * far || now > was) {  // moving apart is always allowed
            continue;
        }
        const float gap = (s.beam + o->beam) * 0.5f;
        const int mine = std::max(1, static_cast<int>(s.length / s.beam));
        const int its = std::max(1, static_cast<int>(o->length / o->beam));
        for (int i = 0; i <= mine; ++i) {
            const float f = (static_cast<float>(i) / static_cast<float>(mine) - 0.5f) * (s.length - s.beam);
            for (int k = 0; k <= its; ++k) {
                const float g = (static_cast<float>(k) / static_cast<float>(its) - 0.5f) * (o->length - o->beam);
                const float dx = x + std::cos(yaw) * f - b.x - std::cos(b.yaw) * g;
                const float dy = y + std::sin(yaw) * f - b.y - std::sin(b.yaw) * g;
                if (dx * dx + dy * dy < gap * gap) {
                    return false;
                }
            }
        }
    }
    return true;
}

void AircraftSystem::sail(Aircraft& a, const AircraftSpec& s, int64_t now) {
    if (a.phase == AircraftPhase::Crashing) {
        sink(a, s, now);
        return;
    }
    const bool crewed = a.rider != kNoEntity;
    const bool dry = a.fuel == 0.0f && burnsFuel(a);
    const bool fresh = crewed && !dry && a.input.step >= 0 && now - a.input.step <= kBoatInputSteps;
    const float fx = fresh ? a.input.fx : 0.0f;
    const float fy = fresh ? a.input.fy : 0.0f;
    const float throttle = std::min(1.0f, std::sqrt(fx * fx + fy * fy));
    const float cy = std::cos(a.yaw);
    const float sy = std::sin(a.yaw);
    // Its own way through the water (the current and the wind come on top): along the nose, and slipping sideways.
    float ahead = a.vx * cy + a.vy * sy;
    float across = -a.vx * sy + a.vy * cy;
    const float swamped = 1.0f - 0.6f * a.tilt;  // heavy with water it wallows
    float push = 0.0f;
    float wantTurn = 0.0f;
    if (throttle > 0.1f) {
        const float off = boatWrap(std::atan2(fy, fx) - a.yaw);
        const bool back = std::fabs(off) > boatRad(150.0f) && ahead < 1.0f;
        const float top = (a.input.boost && s.boostSpeed > 0.0f ? s.boostSpeed : s.maxSpeed) * swamped;
        // Turning away from its way it eases off, but keeps way on: a rudder needs water going past it.
        const float want = back ? -throttle * s.reverseSpeed : throttle * top * std::max(0.35f, std::cos(std::min(std::fabs(off), 1.4f)));
        push = boatTo(ahead, want, s.accel * swamped * kBoatDt) - ahead;
        const float bend = back ? boatWrap(off + kBoatPi) : off;
        wantTurn = std::clamp(bend * 1.6f, -1.0f, 1.0f);
    }
    ahead += push;
    // The water's drag: a hull runs on for a while ahead, hardly at all sideways.
    if (throttle <= 0.1f) {
        ahead -= ahead * std::min(1.0f, s.drag * (crewed ? 1.0f : 3.0f) * kBoatDt);
        ahead = std::fabs(ahead) < 0.02f ? 0.0f : ahead;
    }
    across -= across * std::min(1.0f, 3.5f * kBoatDt);
    // The rudder bites with speed; paddles and a prop turned hard over can also swing it on the spot, slowly.
    const float bite = std::max(s.pivot, std::min(1.0f, std::fabs(ahead) / std::max(0.5f, 0.35f * s.maxSpeed)));
    a.steer = boatTo(a.steer, wantTurn * boatRad(35.0f), boatRad(70.0f) * kBoatDt);
    const float turn = a.steer / boatRad(35.0f) * boatRad(s.turnRate) * bite * swamped;
    // Under way the current and the wind carry it; with nobody at the helm, or the helm held down, it lies at anchor.
    const bool anchored = !crewed || (fresh && throttle <= 0.1f && a.input.up < -0.5f);
    float driftX = 0.0f;
    float driftY = 0.0f;
    if (!anchored && map_ != nullptr) {
        map_->flowAt(CellPos{static_cast<int>(std::floor(a.x)), static_cast<int>(std::floor(a.y)), 0}, driftX, driftY);
        driftX += windX_ * s.windage;
        driftY += windY_ * s.windage;
    }
    const float yaw = boatWrap(a.yaw + turn * kBoatDt);
    const float ny = std::cos(yaw);
    const float nyy = std::sin(yaw);
    const float ownX = ny * ahead - nyy * across;
    const float ownY = nyy * ahead + ny * across;
    const float goX = ownX + driftX;
    const float goY = ownY + driftY;
    const float nx = a.x + goX * kBoatDt;
    const float nyp = a.y + goY * kBoatDt;
    a.vx = ownX;
    a.vy = ownY;
    if (boatClear(a, s, nx, nyp, yaw)) {
        a.x = nx;
        a.y = nyp;
        a.yaw = yaw;
    } else if (boatClear(a, s, a.x + ownX * kBoatDt, a.y + ownY * kBoatDt, yaw)) {
        a.x += ownX * kBoatDt;  // pressed against a bank by the current: it can still work its own way along
        a.y += ownY * kBoatDt;
        a.yaw = yaw;
    } else {
        // Aground, or against a jetty, a rock or another hull.
        const float hit = std::sqrt(ownX * ownX + ownY * ownY);
        if (hit > s.crashSpeed) {
            damage(a.id, (hit - s.crashSpeed) * 9.0f, kNoEntity);
        }
        a.vx = hit > 0.6f ? -ownX * kBoatBumpKeep : 0.0f;
        a.vy = hit > 0.6f ? -ownY * kBoatBumpKeep : 0.0f;
        if (boatClear(a, s, a.x, a.y, yaw)) {
            a.yaw = yaw;
        } else if (!boatFits(s, a.x, a.y, a.yaw)) {
            floatFree(a, s);  // the water fell, or somebody built where it lay
        }
        if (a.phase == AircraftPhase::Crashing) {
            return;
        }
    }
    // Holed low it takes in water; a crew bails, and keeps a small leak in check.
    const float whole = s.maxHp > 0.0f ? a.hp / s.maxHp : 1.0f;
    if (whole < kBoatLeakBelow) {
        a.tilt += (kBoatLeakBelow - whole) / kBoatLeakBelow * kBoatLeakPerSecond * kBoatDt;
    }
    if (crewed || whole >= kBoatLeakBelow) {
        a.tilt -= kBoatBailPerSecond * kBoatDt;
    }
    a.tilt = std::clamp(a.tilt, 0.0f, 1.0f);
    if (a.tilt >= 1.0f) {
        crash(a);
        return;
    }
    boatRide(a, s, now, turn, ahead);
    // The engine's note, or the paddles: 0.2 idling, up with the throttle. `wheel` is the shaft's or the stroke's turn.
    a.spin = boatTo(a.spin, crewed && !dry ? 0.2f + 0.8f * throttle : 0.0f, 1.5f * kBoatDt);
    a.wheel = std::fmod(a.wheel + (throttle > 0.1f ? a.spin : std::fabs(ahead) * 0.1f) * s.strokeRate * 2.0f * kBoatPi * kBoatDt, 2.0f * kBoatPi);
    a.vz = 0.0f;
    if (!crewed && a.phase == AircraftPhase::Flying) {
        setPhase(a, AircraftPhase::Parked);
    }
}

// Lies on the waves: up and down, pitching and rolling with the water under bow, stern and sides; heels out of a turn, lifts its
// bow with speed, and sits lower the more water it has in it.
void AircraftSystem::boatRide(Aircraft& a, const AircraftSpec& s, int64_t now, float turn, float ahead) {
    const float surface = boatSurface(a.x, a.y);
    const float high = waveHeight(a.x, a.y);
    const float cy = std::cos(a.yaw);
    const float sy = std::sin(a.yaw);
    const float half = s.length * 0.35f;
    const float side = s.beam * 0.4f;
    const float bow = boatWave(a.x + cy * half, a.y + sy * half, now, high);
    const float stern = boatWave(a.x - cy * half, a.y - sy * half, now, high);
    const float left = boatWave(a.x - sy * side, a.y + cy * side, now, high);
    const float right = boatWave(a.x + sy * side, a.y - cy * side, now, high);
    a.z = surface + 0.5f * (bow + stern) - a.tilt * s.freeboard * 0.75f;
    const float heel = std::clamp(boatDeg(ahead * turn / 9.81f) * 1.2f, -14.0f, 14.0f);
    const float wantRoll = boatDeg(std::atan2(left - right, 2.0f * side)) * 0.8f + heel + a.tilt * 9.0f;
    const float lift = s.maxSpeed > 0.0f ? std::clamp(ahead / s.maxSpeed, 0.0f, 1.5f) * s.bowLift : 0.0f;
    const float wantPitch = boatDeg(std::atan2(bow - stern, 2.0f * half)) + lift - a.tilt * 4.0f;
    a.roll = boatTo(a.roll, wantRoll, 40.0f * kBoatDt);
    a.pitch = boatTo(a.pitch, wantPitch, 30.0f * kBoatDt);
}

float AircraftSystem::boatSurface(float x, float y) const {
    if (map_ == nullptr) {
        return 0.0f;
    }
    return map_->heightAt(x, y) + map_->waterDepthAt(x, y);
}

// To the nearest water it floats on, if there is some within a few metres; else it stays, high and dry.
void AircraftSystem::floatFree(Aircraft& a, const AircraftSpec& s) {
    for (int ring = 1; ring <= 12; ++ring) {
        for (int i = 0; i < 16; ++i) {
            const float way = static_cast<float>(i) * kBoatPi / 8.0f;
            const float x = a.x + std::cos(way) * static_cast<float>(ring) * 0.5f;
            const float y = a.y + std::sin(way) * static_cast<float>(ring) * 0.5f;
            if (boatClear(a, s, x, y, a.yaw)) {
                a.x = x;
                a.y = y;
                a.vx = a.vy = 0.0f;
                return;
            }
        }
    }
}

// Fills, rolls to one side, lets go of the surface and settles on the bottom.
void AircraftSystem::sink(Aircraft& a, const AircraftSpec& s, int64_t now) {
    const float since = static_cast<float>(now - a.phaseStep) * kBoatDt;
    a.vx -= a.vx * std::min(1.0f, 1.2f * kBoatDt);
    a.vy -= a.vy * std::min(1.0f, 1.2f * kBoatDt);
    const float x = a.x + a.vx * kBoatDt;
    const float y = a.y + a.vy * kBoatDt;
    if (boatFits(s, x, y, a.yaw)) {
        a.x = x;
        a.y = y;
    }
    a.spin = boatTo(a.spin, 0.0f, 0.6f * kBoatDt);
    a.tilt = 1.0f;
    const float bed = map_ != nullptr ? map_->heightAt(a.x, a.y) : 0.0f;
    const float surface = boatSurface(a.x, a.y);
    const float filling = std::min(1.0f, since / (kBoatSinkSeconds * 0.4f));
    const float side = (a.id % 2 == 0 ? 1.0f : -1.0f);
    a.roll = boatTo(a.roll, side * (12.0f + 26.0f * filling), 9.0f * kBoatDt);
    a.pitch = boatTo(a.pitch, -14.0f * filling, 5.0f * kBoatDt);
    if (filling < 1.0f) {
        a.z = boatTo(a.z, surface - s.freeboard * (0.75f + 0.4f * filling), 0.5f * kBoatDt);
    } else {
        a.z = std::max(bed + s.draft * 0.5f, a.z - kBoatSinkSpeed * kBoatDt);
    }
    if (since >= kBoatSinkSeconds || (filling >= 1.0f && a.z <= bed + s.draft * 0.5f + 0.01f)) {
        a.vx = a.vy = a.vz = 0.0f;
        a.spin = 0.0f;
        setPhase(a, AircraftPhase::Wreck);
    }
}

bool AircraftSystem::boatRoom(const AircraftSpec& s, float& x, float& y, float& yaw) const {
    // As asked if it fits, else the nearest place and heading that does.
    Aircraft probe;
    probe.x = 1.0e6f;  // far off, so that the "moving apart" rule doesn't wave it through
    probe.y = 1.0e6f;
    for (int ring = 0; ring <= 20; ++ring) {
        const int ways = ring == 0 ? 1 : 16;
        for (int i = 0; i < ways; ++i) {
            const float way = static_cast<float>(i) * kBoatPi / 8.0f;
            const float px = x + std::cos(way) * static_cast<float>(ring);
            const float py = y + std::sin(way) * static_cast<float>(ring);
            for (int t = 0; t < 16; ++t) {
                const float turned = boatWrap(yaw + static_cast<float>((t + 1) / 2) * (t % 2 == 0 ? 1.0f : -1.0f) * kBoatPi / 8.0f);
                if (boatClear(probe, s, px, py, turned)) {
                    x = px;
                    y = py;
                    yaw = turned;
                    return true;
                }
            }
        }
    }
    return false;
}

bool AircraftSystem::launch(DefId def, float x, float y, float yaw, uint32_t faction, uint32_t& id, std::string& error) {
    const AircraftSpec* s = spec(def);
    if (s == nullptr || !s->boat) {
        error = "that is no boat";
        return false;
    }
    if (!std::isfinite(x) || !std::isfinite(y) || !std::isfinite(yaw) || !boatRoom(*s, x, y, yaw)) {
        error = "there is no open water deep enough for it there";
        return false;
    }
    if (!spawn(def, x, y, yaw, faction, id, error)) {
        return false;
    }
    aircraft_.back().z = boatSurface(x, y);
    return true;
}

void AircraftSystem::pumpOut(uint32_t id) {
    if (Aircraft* a = get(id)) {
        a->tilt = 0.0f;
    }
}

}  // namespace colony
