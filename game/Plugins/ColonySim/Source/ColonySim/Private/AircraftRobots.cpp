// Guard robots and gun drones (sneed 2026-12-22, docs/design/robots.md): machines with no rider and no mind that hold a
// post, watch it, and shoot what comes. They are Aircraft like the gunship; this file is how they drive and fly
// themselves. A drone is flown as a real multirotor is: it can only push the way its fans point, so it leans to speed up,
// leans back to stop, slides wide in its turns, and shakes and sinks once it is shot up.
#include "ColonySim/Aircraft.h"

#include "ColonySim/Clock.h"
#include "ColonySim/Combat.h"
#include "ColonySim/Health.h"
#include "ColonySim/Map.h"
#include "ColonySim/Random.h"
#include "ColonySim/Solids.h"
#include "ColonySim/Things.h"

#include <algorithm>
#include <cmath>

namespace colony {

namespace {

constexpr float kBotPi = 3.14159265358979f;
constexpr float kBotDt = 1.0f / static_cast<float>(kStepsPerRealSecondAt1x);
constexpr float kSolidFine = 50.0f;  // how much finer the starship's shape is laid than a robot's
constexpr float kBotG = 9.81f;
constexpr int kBotLookEvery = 5;        // they look round on these steps only, a quarter of them each time, sharing one list
constexpr int kBotSightTries = 3;       // the nearest few it checks its line to before it settles on one
constexpr float kBotBulletSpeed = 70.0f;  // m/s, what the guns' shots do: how far ahead of a runner to aim

float botDeg(float rad) { return rad * 180.0f / kBotPi; }
float botRad(float deg) { return deg * kBotPi / 180.0f; }

float botAngleTo(float a, float b) {
    float d = std::fmod(b - a, 2.0f * kBotPi);
    if (d > kBotPi) {
        d -= 2.0f * kBotPi;
    } else if (d <= -kBotPi) {
        d += 2.0f * kBotPi;
    }
    return d;
}

float botApproach(float value, float target, float most) {
    return value < target ? std::min(target, value + most) : std::max(target, value - most);
}

// 0 to 1, the same for the same machine and number every time.
float botHash(uint32_t id, uint64_t n) {
    return static_cast<float>(splitMix64((static_cast<uint64_t>(id) << 32) ^ (n * 0x9E3779B97F4A7C15ULL)) >> 40) /
           static_cast<float>(1ULL << 24);
}

// A slow unsteady push, -1 to 1: three waves that never line up, out of step from machine to machine.
float botSway(uint32_t id, int64_t now, float speed, int axis) {
    const float t = static_cast<float>(now % 216000) * kBotDt * speed;
    const float p = botHash(id, static_cast<uint64_t>(axis) + 11U) * 2.0f * kBotPi;
    return (std::sin(t * 1.3f + p) + 0.6f * std::sin(t * 2.9f + p * 2.3f) + 0.4f * std::sin(t * 5.3f + p * 3.7f)) * 0.5f;
}

}  // namespace

// ---- Watching -----------------------------------------------------------------------------------

const std::vector<Entity>& AircraftSystem::enemiesOf(uint32_t faction) {
    EnemyList* list = nullptr;
    for (EnemyList& l : enemyLists_) {
        if (l.faction == faction) {
            list = &l;
        }
    }
    if (list == nullptr) {
        enemyLists_.push_back(EnemyList{faction, -1, {}});
        list = &enemyLists_.back();
    }
    if (list->step != now_) {
        list->step = now_;
        list->pawns.clear();
        if (enemy_) {
            const entt::registry& reg = things_.registry();
            for (const auto [e, pos, health] : reg.view<const Position, const Health>().each()) {
                (void)pos;
                (void)health;
                if (enemy_(faction, e)) {
                    list->pawns.push_back(e);
                }
            }
            std::sort(list->pawns.begin(), list->pawns.end());
        }
    }
    return list->pawns;
}

void AircraftSystem::robotWatch(Aircraft& a, const AircraftSpec& s) {
    const entt::registry& reg = things_.registry();
    const bool good = a.target != kNoEntity && reg.valid(a.target) && enemy_ && enemy_(a.faction, a.target);
    if (now_ % kBotLookEvery != 0 || (now_ / kBotLookEvery + a.id) % 4 != 0) {
        if (!good) {
            a.target = kNoEntity;
        }
        return;
    }
    const Entity before = good ? a.target : kNoEntity;
    a.target = kNoEntity;
    Entity near[kBotSightTries];
    float dist[kBotSightTries];
    int count = 0;
    for (const Entity e : enemiesOf(a.faction)) {
        if (!reg.valid(e) || !reg.all_of<Position>(e)) {
            continue;
        }
        const Position& pos = reg.get<Position>(e);
        const float fromPost = (pos.x - a.cx) * (pos.x - a.cx) + (pos.y - a.cy) * (pos.y - a.cy);
        const float fromMe = (pos.x - a.x) * (pos.x - a.x) + (pos.y - a.y) * (pos.y - a.y);
        const float reach = s.leash + s.gunRange;
        if (std::min(fromPost, fromMe) > s.sensorRange * s.sensorRange || fromPost > reach * reach) {
            continue;
        }
        const float d = fromMe * (e == before ? 0.6f : 1.0f);  // keeps on the one it has
        int slot = count < kBotSightTries ? count++ : kBotSightTries;
        while (slot > 0 && dist[slot - 1] > d) {
            if (slot < kBotSightTries) {
                dist[slot] = dist[slot - 1];
                near[slot] = near[slot - 1];
            }
            --slot;
        }
        if (slot < kBotSightTries) {
            dist[slot] = d;
            near[slot] = e;
        }
    }
    // The nearest it has a clear line to. A drone goes to look for itself when it sees none of them.
    for (int i = 0; i < count && a.target == kNoEntity; ++i) {
        if (enemy_(a.faction, near[i]) && robotSees(a, s, near[i])) {
            a.target = near[i];
        }
    }
    if (a.target == kNoEntity && count > 0 && !s.ground && enemy_(a.faction, near[0])) {
        a.target = near[0];
    }
    if (a.target != before && a.target != kNoEntity) {
        a.rocketsLeft = s.rocketSalvo;
    }
}

bool AircraftSystem::robotSees(const Aircraft& a, const AircraftSpec& s, Entity target) const {
    if (!sees_) {
        return true;
    }
    const Position* pos = things_.registry().try_get<Position>(target);
    if (pos == nullptr) {
        return false;
    }
    const float up = s.muzzles.size() >= 3 ? s.muzzles[2] : 1.0f;
    return sees_(a.x, a.y, a.z + up, pos->x, pos->y, groundAt(pos->x, pos->y) + 1.0f);
}

// Turns the gun to the target, ahead of it if it runs, and fires when it bears and nothing stands between.
void AircraftSystem::robotFight(Aircraft& a, const AircraftSpec& s, float share) {
    const entt::registry& reg = things_.registry();
    const Position* tp = a.target != kNoEntity && reg.valid(a.target) ? reg.try_get<Position>(a.target) : nullptr;
    const float rate = botRad(s.turretRate) * share * kBotDt;
    float wantYaw = 0.0f;
    float wantPitch = 0.0f;
    float tx = 0.0f;
    float ty = 0.0f;
    float tz = 0.0f;
    float dist = 0.0f;
    if (tp != nullptr) {
        tx = tp->x;
        ty = tp->y;
        tz = groundAt(tx, ty) + 1.0f;
        float mx = a.x;
        float my = a.y;
        float mz = a.z;
        if (s.muzzles.size() >= 3) {
            bodyPoint(a, 0.0f, 0.0f, s.muzzles[2], mx, my, mz);
        }
        dist = std::sqrt((tx - mx) * (tx - mx) + (ty - my) * (ty - my));
        if (const Mover* mover = reg.try_get<Mover>(a.target)) {
            const float ahead = dist / kBotBulletSpeed * static_cast<float>(kStepsPerRealSecondAt1x);
            tx += mover->vx * ahead;
            ty += mover->vy * ahead;
        }
        // The way to it in the body's own frame, so a banking drone keeps its gun on it.
        const float cy = std::cos(a.yaw);
        const float sy = std::sin(a.yaw);
        const float dx = tx - mx;
        const float dy = ty - my;
        const float dz = tz - mz;
        const float f = dx * cy + dy * sy;
        const float l = -dx * sy + dy * cy;
        wantYaw = std::atan2(l, f);
        wantPitch = std::atan2(dz, std::max(0.05f, std::sqrt(f * f + l * l))) - botRad(a.pitch);
    } else if (s.ground) {
        // Nothing to shoot: it sweeps its arc, stopping at each end.
        const float sweep = std::sin(static_cast<float>(now_ % 216000) * kBotDt * 0.35f + static_cast<float>(a.id % 64U));
        wantYaw = std::clamp(sweep * 1.4f, -1.0f, 1.0f) * std::min(1.1f, botRad(s.turretYawMax));
    }
    const float most = botRad(s.turretYawMax);
    wantPitch = std::clamp(wantPitch, botRad(s.gunPitchMin), botRad(s.gunPitchMax));
    const float lazy = tp != nullptr ? 1.0f : 0.35f;
    if (s.turretYawMax >= 179.0f) {
        const float off = botAngleTo(a.turretYaw, wantYaw);  // all the way round: the short way
        a.turretYaw = botAngleTo(0.0f, a.turretYaw + std::clamp(off, -rate * lazy, rate * lazy));
    } else {
        a.turretYaw = botApproach(a.turretYaw, std::clamp(wantYaw, -most, most), rate * lazy);
    }
    a.gunPitch = botApproach(a.gunPitch, wantPitch, rate * lazy);
    const bool bears = tp != nullptr && dist < s.gunRange && std::fabs(botAngleTo(a.turretYaw, wantYaw)) < botRad(3.0f) &&
                       std::fabs(a.gunPitch - wantPitch) < botRad(4.0f);
    // A rotary gun winds up first, and keeps turning between bursts.
    a.spinUp = tp != nullptr && dist < s.gunRange * 1.1f ? std::min(a.spinUp + 1, s.spinUpSteps) : std::max(0, a.spinUp - 1);
    if (!bears || a.spinUp < s.spinUpSteps || a.gunCooldown > 0) {
        return;
    }
    if (a.burstLeft <= 0 && !robotSees(a, s, a.target)) {
        a.gunCooldown = kStepsPerRealSecondAt1x / 3;  // a wall between: looks again shortly, and doesn't waste the burst
        return;
    }
    fireGun(a, s, tx, ty, tz, false);
}

// ---- On the ground ------------------------------------------------------------------------------

// Whether it can roll from where it stands to a point: no step up it can't climb.
bool AircraftSystem::robotClear(const Aircraft& a, const AircraftSpec& s, float yaw, float far) const {
    const float half = s.trackWidth * 0.5f;
    const float cx = std::cos(yaw);
    const float sx = std::sin(yaw);
    // Every 0.8 m of the way, so a wall one cell thick isn't stepped over by the look.
    for (float at = 0.8f; at < far + 0.1f; at += 0.8f) {
        for (const float side : {-half, 0.0f, half}) {
            const float x = a.x + cx * at - sx * side;
            const float y = a.y + sx * at + cx * side;
            if (boundW_ > 0.0f && (x < 1.0f || y < 1.0f || x > boundW_ - 1.0f || y > boundH_ - 1.0f)) {
                return false;
            }
            if (rollGround(a, x, y, true) - a.z > s.stepUp + at * 0.35f) {
                return false;
            }
        }
    }
    return true;
}

void AircraftSystem::robotRoll(Aircraft& a, const AircraftSpec& s) {
    const float share = s.maxHp > 0.0f ? a.hp / s.maxHp : 1.0f;
    const float limp = share < 0.25f ? 0.45f : (share < 0.5f ? 0.75f : 1.0f);
    if (a.phase == AircraftPhase::Parked) {
        a.phase = AircraftPhase::Flying;  // switched on: a guard never sleeps
        a.phaseStep = now_;
        a.z = rollGround(a, a.x, a.y);
    }
    robotWatch(a, s);
    robotFight(a, s, limp);
    const entt::registry& reg = things_.registry();
    const Position* tp = a.target != kNoEntity && reg.valid(a.target) ? reg.try_get<Position>(a.target) : nullptr;
    // Where to: its post, or a little way toward an enemy out of the gun's reach, never past its leash.
    float goX = a.cx;
    float goY = a.cy;
    float faceYaw = a.padYaw;
    bool turns = false;
    if (tp != nullptr) {
        const float dx = tp->x - a.x;
        const float dy = tp->y - a.y;
        const float d = std::sqrt(dx * dx + dy * dy);
        const float out = std::sqrt((tp->x - a.cx) * (tp->x - a.cx) + (tp->y - a.cy) * (tp->y - a.cy));
        goX = a.x;
        goY = a.y;
        if (d > s.gunRange * 0.9f && out > 0.01f) {
            const float go = std::min(s.leash, std::max(0.0f, out - s.gunRange * 0.75f));
            goX = a.cx + (tp->x - a.cx) / out * go;
            goY = a.cy + (tp->y - a.cy) / out * go;
        }
        faceYaw = std::atan2(dy, dx);
        turns = std::fabs(botAngleTo(a.yaw, faceYaw)) > botRad(35.0f);  // its thick front toward the fire
    } else {
        turns = std::fabs(botAngleTo(a.yaw, faceYaw)) > botRad(2.0f);
    }
    const float gx = goX - a.x;
    const float gy = goY - a.y;
    const float goD = std::sqrt(gx * gx + gy * gy);
    float wantSpeed = 0.0f;
    float wantTurn = 0.0f;  // radians a second
    const float fast = std::sqrt(a.vx * a.vx + a.vy * a.vy);
    if (goD > (fast > 0.1f ? 0.35f : 1.0f)) {
        // The straight way, or the least turn off it that is clear, holding to the side it chose.
        const float straight = std::atan2(gy, gx);
        float way = straight;
        if (!robotClear(a, s, straight, 1.6f + fast * 0.4f)) {
            const float side = a.run == 0 ? 1.0f : -1.0f;
            bool found = false;
            // All of the side it is going round by before the other, or it would turn back half way along a wall.
            for (const float sd : {side, -side}) {
                for (int i = 1; i <= 6 && !found; ++i) {
                    const float tryYaw = straight + sd * botRad(25.0f * static_cast<float>(i));
                    if (robotClear(a, s, tryYaw, 1.6f)) {
                        way = tryYaw;
                        found = true;
                        a.run = sd > 0.0f ? 0 : 1;
                    }
                }
            }
            if (!found) {
                way = a.yaw;
                wantSpeed = -1.0f;  // boxed in: backs out
            }
        }
        const float off = botAngleTo(a.yaw, way);
        wantTurn = std::clamp(off * 2.5f, -1.0f, 1.0f) * botRad(s.turnRate) * limp;
        if (wantSpeed >= 0.0f) {
            const float line = std::max(0.0f, std::cos(off));
            wantSpeed = std::min(s.maxSpeed * limp, std::max(0.4f, goD * 0.9f)) * line * line;
        } else {
            wantSpeed = -s.reverseSpeed * limp * 0.6f;
        }
    } else if (turns) {
        wantTurn = std::clamp(botAngleTo(a.yaw, faceYaw) * 2.0f, -1.0f, 1.0f) * botRad(s.turnRate) * limp * 0.8f;
    }
    const float cy = std::cos(a.yaw);
    const float sy = std::sin(a.yaw);
    float speed = a.vx * cy + a.vy * sy;
    if (wantSpeed == 0.0f && wantTurn == 0.0f && std::fabs(speed) < 0.01f && std::fabs(a.steer) < 0.01f) {
        // Standing: nothing under it changes, so nothing is worked out (most robots, most of the time).
        a.vx = a.vy = a.vz = 0.0f;
        a.steer = 0.0f;
        a.pitch = botApproach(a.pitch, a.heat, 8.0f * kBotDt);  // settles off its last braking
        a.spin = botApproach(a.spin, 0.0f, 2.0f * kBotDt);
        return;
    }
    const float before = speed;
    speed = botApproach(speed, wantSpeed, (std::fabs(wantSpeed) > std::fabs(speed) ? s.accel : s.brake) * kBotDt);
    a.steer = botApproach(a.steer, wantTurn, botRad(s.turnRate) * 4.0f * kBotDt);  // how fast it swings round
    a.yaw = botAngleTo(0.0f, a.yaw + a.steer * kBotDt);
    const float nx = std::cos(a.yaw);
    const float ny = std::sin(a.yaw);
    const float x = a.x + nx * speed * kBotDt;
    const float y = a.y + ny * speed * kBotDt;
    const float half = s.wheelBase * 0.5f;
    const float ahead = speed >= 0.0f ? half : -half;
    const float gAhead = rollGround(a, x + nx * ahead, y + ny * ahead);
    const bool offMap = boundW_ > 0.0f && (x < 1.0f || y < 1.0f || x > boundW_ - 1.0f || y > boundH_ - 1.0f);
    if (offMap || (std::fabs(speed) > 0.01f && gAhead - a.z > s.stepUp)) {
        speed = 0.0f;
    } else {
        a.x = x;
        a.y = y;
    }
    // It rides over things: up and down at a rate, tipped by the ground and by its own starting and stopping.
    const float side = s.trackWidth * 0.5f;
    const float gf = rollGround(a, a.x + nx * half, a.y + ny * half);
    const float gb = rollGround(a, a.x - nx * half, a.y - ny * half);
    const float gl = rollGround(a, a.x - ny * side, a.y + nx * side);
    const float gr = rollGround(a, a.x + ny * side, a.y - nx * side);
    const float g = rollGround(a, a.x, a.y);
    a.z = botApproach(a.z, g, std::max(0.5f, std::fabs(a.z - g) * 6.0f) * kBotDt);
    const float slope = botDeg(std::atan2(std::clamp(gf - gb, -0.6f, 0.6f), s.wheelBase));
    const float surge = std::clamp((speed - before) / kBotDt * 0.9f, -5.0f, 5.0f);
    a.heat = slope;  // where its nose rests once it stops (robots have no use for the rider gun's heat)
    a.pitch = botApproach(a.pitch, slope + surge, 40.0f * kBotDt);
    a.roll = botApproach(a.roll, botDeg(std::atan2(std::clamp(gl - gr, -0.6f, 0.6f), s.trackWidth)), 40.0f * kBotDt);
    a.vx = nx * speed;
    a.vy = ny * speed;
    a.vz = 0.0f;
    a.wheel = std::fmod(a.wheel + speed * kBotDt / s.wheelRadius, 2.0f * kBotPi);
    a.spin = botApproach(a.spin, std::min(1.0f, std::fabs(speed) / std::max(0.1f, s.maxSpeed) + std::fabs(a.steer) * 0.3f), 3.0f * kBotDt);
}

// ---- In the air ---------------------------------------------------------------------------------

void AircraftSystem::droneFly(Aircraft& a, const AircraftSpec& s) {
    const float share = s.maxHp > 0.0f ? a.hp / s.maxHp : 1.0f;
    const float hurt = std::clamp((0.6f - share) / 0.6f, 0.0f, 1.0f);  // 0 sound, 1 about to go
    robotWatch(a, s);
    robotFight(a, s, 1.0f - 0.4f * hurt);
    const entt::registry& reg = things_.registry();
    const Position* tp = a.target != kNoEntity && reg.valid(a.target) ? reg.try_get<Position>(a.target) : nullptr;
    const bool fights = tp != nullptr && a.order != AircraftOrder::Return && a.order != AircraftOrder::Hold && a.order != AircraftOrder::Depart;
    const float t = static_cast<float>(now_ % 216000) * kBotDt;
    const float phase = botHash(a.id, 3U) * 2.0f * kBotPi;
    const float ground = clearanceGround(a);
    float goX = a.padX;
    float goY = a.padY;
    float wantZ = ground + s.cruiseHeight;
    float wantYaw = a.yaw;
    float most = s.cruiseSpeed;
    float vx = 0.0f;
    float vy = 0.0f;
    if (fights) {
        // Round the target, sliding sideways with the nose (or the gun's side) on it. It changes its mind about the way
        // round every few seconds, or when it is hit, and never holds its distance or height for long.
        const int64_t beat = now_ / (kStepsPerRealSecondAt1x * 4) + static_cast<int64_t>(a.id % 5U);
        const float dir = (botHash(a.id, static_cast<uint64_t>(beat)) < 0.35f) == (a.run == 0) ? -1.0f : 1.0f;
        const float ox = a.x - tp->x;
        const float oy = a.y - tp->y;
        const float d = std::max(0.1f, std::sqrt(ox * ox + oy * oy));
        const float ring = s.orbitRadius * (1.0f + 0.22f * std::sin(t * 0.55f + phase));
        const float lead = dir * std::clamp(0.55f * s.cruiseSpeed / std::max(4.0f, ring), 0.15f, 0.7f);
        const float angle = std::atan2(oy, ox) + (d < ring * 1.8f ? lead : 0.0f);
        goX = tp->x + std::cos(angle) * ring;
        goY = tp->y + std::sin(angle) * ring;
        const float bearing = std::atan2(-oy, -ox);
        // A gunship with rockets left points its nose to use them; with none it shows its side and lets the turret work.
        const bool run = s.rocketSalvo > 0 && a.rocketsLeft > 0 && d < s.rocketRange * 1.2f;
        wantYaw = bearing + (s.rocketSalvo > 0 && !run ? -dir * botRad(55.0f) : 0.0f);
        wantZ = std::max(ground + s.minClearance, groundAt(tp->x, tp->y) + s.attackHeight * (1.0f + 0.2f * std::sin(t * 0.4f + phase * 2.0f)));
        most = s.hoverSpeed;
        const float gx = goX - a.x;
        const float gy = goY - a.y;
        const float gd = std::max(0.01f, std::sqrt(gx * gx + gy * gy));
        const float want = std::min(most, d < ring * 1.8f ? std::max(s.cruiseSpeed * 0.55f, gd) : most);
        vx = gx / gd * want;
        vy = gy / gd * want;
        if (run && d < s.rocketRange && std::fabs(botAngleTo(a.yaw, bearing)) < botRad(s.rocketCone) && robotSees(a, s, a.target)) {
            fireGun(a, s, tp->x, tp->y, groundAt(tp->x, tp->y) + 0.5f, true);
        }
        if (a.rocketsLeft <= 0 && s.rocketSalvo > 0 && now_ % (kStepsPerRealSecondAt1x * 12) == static_cast<int64_t>(a.id % 60U)) {
            a.rocketsLeft = s.rocketSalvo;  // the next salvo is up
        }
    } else if (a.order == AircraftOrder::Depart) {
        vx = a.cx * s.cruiseSpeed;
        vy = a.cy * s.cruiseSpeed;
        wantYaw = std::atan2(vy, vx);
    } else if (a.order == AircraftOrder::Patrol) {
        // A lap round the spot, nose along the way it goes.
        const float ox = a.x - a.cx;
        const float oy = a.y - a.cy;
        const float ring = std::max(5.0f, s.orbitRadius);
        const float angle = std::atan2(oy, ox) + 0.5f;
        const float gx = a.cx + std::cos(angle) * ring - a.x;
        const float gy = a.cy + std::sin(angle) * ring - a.y;
        const float gd = std::max(0.01f, std::sqrt(gx * gx + gy * gy));
        vx = gx / gd * s.cruiseSpeed * 0.6f;
        vy = gy / gd * s.cruiseSpeed * 0.6f;
        wantYaw = std::atan2(vy, vx);
    } else {
        // Home to its post, and down.
        const bool waits = traffic_ != nullptr && !a.cleared;
        float waitZ = 0.0f;
        if (waits) {
            holdAt(a, s, goX, goY, waitZ, wantYaw);  // somebody stands on its post
        }
        const float gx = goX - a.x;
        const float gy = goY - a.y;
        const float gd = std::sqrt(gx * gx + gy * gy);
        const float fast = std::sqrt(a.vx * a.vx + a.vy * a.vy);
        wantZ = std::max(ground, groundAt(goX, goY)) + std::min(s.cruiseHeight, std::max(s.liftHeight, gd * 0.35f));
        if (waits) {
            wantZ = waitZ;
        } else if (gd < 0.8f && fast < 1.2f) {
            a.phase = AircraftPhase::Landing;
            a.phaseStep = now_;
            return;
        }
        const float want = std::min(s.cruiseSpeed, gd * 0.7f);
        if (gd > 0.01f) {
            vx = gx / gd * want;
            vy = gy / gd * want;
        }
        wantYaw = gd > 6.0f ? std::atan2(gy, gx) : a.padYaw;
    }
    // Room round each other: the nearer, the harder the push.
    for (const Aircraft& o : aircraft_) {
        if (o.id == a.id || (o.phase != AircraftPhase::Flying && o.phase != AircraftPhase::Lifting) || std::fabs(o.z - a.z) > 6.0f) {
            continue;
        }
        const float ox = a.x - o.x;
        const float oy = a.y - o.y;
        const float room = s.clearRadius * 4.0f + 1.0f;
        const float d2 = ox * ox + oy * oy;
        if (d2 < room * room && d2 > 1.0e-4f) {
            const float d = std::sqrt(d2);
            vx += ox / d * (room - d) * 2.0f;
            vy += oy / d * (room - d) * 2.0f;
        }
    }
    if (traffic_ != nullptr) {
        float speed = most;
        keepApart(a, s, vx, vy, wantZ, speed);
    }
    // Something tall ahead: up in time.
    const float soon = groundAt(a.x + a.vx * 0.9f, a.y + a.vy * 0.9f);
    wantZ = std::max(wantZ, soon + s.minClearance + 0.5f);

    // The push it wants, the lean that gives it, and the push the lean it really has gives. Rings that tilt give a good
    // part of the push themselves, so the body leans less.
    const float vector = s.tiltRate > 0.0f && s.tiltingFans ? 2.0f : 1.0f;
    const float steady = 1.0f - 0.45f * hurt;
    const float hold = 1.6f;  // how keenly it closes on the speed it wants, 1/s: lower slides more
    const float gustX = s.gust * botSway(a.id, now_, 0.7f, 0);
    const float gustY = s.gust * botSway(a.id, now_, 0.7f, 1);
    float ax = (vx - a.vx) * hold + a.vx * s.drag;
    float ay = (vy - a.vy) * hold + a.vy * s.drag;
    const float al = std::sqrt(ax * ax + ay * ay);
    const float top = std::min(s.accel, kBotG * std::tan(botRad(s.maxBank)) * vector) * steady;
    if (al > top) {
        ax = ax / al * top;
        ay = ay / al * top;
    }
    const float cy = std::cos(a.yaw);
    const float sy = std::sin(a.yaw);
    const float along = ax * cy + ay * sy;
    const float left = -ax * sy + ay * cy;
    const float shake = 11.0f * hurt * hurt;  // degrees, a bent rotor's shudder
    const float wantPitch = -botDeg(std::atan(along / (kBotG * vector))) + shake * botSway(a.id, now_, 4.0f, 2);
    const float wantRoll = -botDeg(std::atan(left / (kBotG * vector))) + shake * botSway(a.id, now_, 3.4f, 3);
    // Leaning is quick but not instant, and eases in: this lag is what makes it swing wide and rock back when it stops.
    const float rate = s.bodyRate * kBotDt;
    a.pitch += std::clamp((wantPitch - a.pitch) * 0.22f, -rate, rate);
    a.roll += std::clamp((wantRoll - a.roll) * 0.22f, -rate, rate);
    const float gotAlong = -kBotG * vector * std::tan(botRad(std::clamp(a.pitch, -70.0f, 70.0f)));
    const float gotLeft = -kBotG * vector * std::tan(botRad(std::clamp(a.roll, -70.0f, 70.0f)));
    a.vx += (gotAlong * cy - gotLeft * sy - a.vx * s.drag + gustX) * kBotDt;
    a.vy += (gotAlong * sy + gotLeft * cy - a.vy * s.drag + gustY) * kBotDt;
    const float fast = std::sqrt(a.vx * a.vx + a.vy * a.vy);
    const float limit = s.maxSpeed * (1.0f - 0.35f * hurt);
    if (fast > limit) {
        a.vx *= limit / fast;
        a.vy *= limit / fast;
    }
    // The nose comes round on its own, easing in and out; a hurt one hunts from side to side.
    const float turn = botAngleTo(a.yaw, wantYaw + hurt * 0.5f * botSway(a.id, now_, 1.7f, 4));
    const float spinWant = std::clamp(turn * 3.0f, -1.0f, 1.0f) * botRad(s.turnRate) * steady;
    a.steer = botApproach(a.steer, spinWant, botRad(s.turnRate) * 3.0f * kBotDt);
    a.yaw = std::fmod(a.yaw + a.steer * kBotDt + 4.0f * kBotPi, 2.0f * kBotPi);
    // Rings and ducts lean into the way it is pushed.
    const float vAlong = a.vx * cy + a.vy * sy;
    a.tilt = botApproach(a.tilt, std::clamp(vAlong / std::max(1.0f, s.maxSpeed) * 0.7f + along / std::max(1.0f, s.accel) * 0.5f, -0.6f, 1.0f),
                         s.tiltRate * kBotDt);
    // Up and down. Leaning hard spills lift: it dips in a tight turn and climbs out of it. A hurt one can't hold height.
    const float floorZ = ground + s.minClearance;
    const float target = std::clamp(wantZ, floorZ, ground + s.maxHeight);
    float wantVz = std::clamp((target - a.z) * 1.3f, -s.climbRate, s.climbRate * steady);
    const float leanCos = std::cos(botRad(a.pitch)) * std::cos(botRad(a.roll));
    wantVz -= (1.0f - leanCos) * 3.5f + hurt * (1.2f + 1.5f * botSway(a.id, now_, 1.1f, 5));
    wantVz += s.gust * 0.35f * botSway(a.id, now_, 0.9f, 6);
    a.vz = botApproach(a.vz, wantVz, s.climbRate * 2.0f * kBotDt);
    a.x += a.vx * kBotDt;
    a.y += a.vy * kBotDt;
    a.z += a.vz * kBotDt;
    if (a.z < floorZ) {
        a.z = botApproach(a.z, floorZ, std::max(4.0f, s.climbRate) * kBotDt);
        a.vz = std::max(a.vz, 0.0f);
    }
    a.spin = 1.0f;
}

// Shot out of the air. Three ways to go, picked as it dies: one side's lift gone (it whirls round and corkscrews down),
// all of it gone (it tumbles and drops), or most of it (it staggers down along its way, nose low).
void AircraftSystem::droneFall(Aircraft& a, const AircraftSpec& s) {
    const float since = static_cast<float>(now_ - a.phaseStep) * kBotDt;
    const float side = a.spinRoll >= 0.0f ? 1.0f : -1.0f;
    const float build = std::min(1.0f, since * 1.4f);
    float sink = 0.0f;  // how fast it falls at most
    if (a.run == 0) {
        a.yaw += side * botRad(460.0f) * build * kBotDt;
        a.roll = botApproach(a.roll, side * (24.0f + 10.0f * std::sin(since * 9.0f)), 90.0f * kBotDt);
        a.pitch = botApproach(a.pitch, -16.0f, 40.0f * kBotDt);
        // Its lean goes round with it, dragging it in a widening ring.
        a.vx += std::cos(a.yaw) * 7.0f * build * kBotDt;
        a.vy += std::sin(a.yaw) * 7.0f * build * kBotDt;
        sink = 5.0f + 5.0f * since;
        a.spin = botApproach(a.spin, 0.55f, 0.6f * kBotDt);
    } else if (a.run == 1) {
        a.roll = std::fmod(a.roll + a.spinRoll * build * kBotDt, 360.0f);
        a.pitch = botApproach(a.pitch, -50.0f, 70.0f * kBotDt);
        sink = 40.0f;
        a.spin = botApproach(a.spin, 0.1f, 1.2f * kBotDt);
    } else {
        a.roll = botApproach(a.roll, side * 18.0f + 14.0f * botSway(a.id, now_, 3.0f, 3), 60.0f * kBotDt);
        a.pitch = botApproach(a.pitch, -14.0f + 9.0f * botSway(a.id, now_, 2.2f, 2), 40.0f * kBotDt);
        a.yaw += side * botRad(35.0f) * build * kBotDt;
        sink = 3.5f + 3.0f * since;
        a.spin = botApproach(a.spin, 0.35f + 0.3f * std::fabs(std::sin(since * 5.0f)), 1.5f * kBotDt);
    }
    a.vz = std::max(-sink, a.vz - kBotG * (a.run == 1 ? 0.95f : 0.6f) * kBotDt);
    a.vx *= 1.0f - 0.25f * kBotDt;
    a.vy *= 1.0f - 0.25f * kBotDt;
    a.x += a.vx * kBotDt;
    a.y += a.vy * kBotDt;
    a.z += a.vz * kBotDt;
    a.gear = botApproach(a.gear, 0.3f, 0.4f * kBotDt);
    const float g = groundAt(a.x, a.y);
    if (a.z > g) {
        return;
    }
    a.z = g;
    a.vz = 0.0f;
    a.spin = 0.0f;
    a.roll = std::remainder(a.roll, 360.0f);
    a.roll = std::fabs(a.roll) > 100.0f ? 180.0f : std::clamp(a.roll, -28.0f, 28.0f);
    a.pitch = std::clamp(a.pitch, -9.0f, 6.0f);
    const float fast = std::sqrt(a.vx * a.vx + a.vy * a.vy);
    if (fast > 9.0f) {
        a.vx *= 9.0f / fast;
        a.vy *= 9.0f / fast;
    }
    blast(a, s, 0.2f);
    a.phase = AircraftPhase::Wreck;
    a.phaseStep = now_;
}

// What is left slides to a stop along the ground.
void AircraftSystem::wreckSlide(Aircraft& a) {
    const float fast = std::sqrt(a.vx * a.vx + a.vy * a.vy);
    if (fast <= 0.0f) {
        return;
    }
    const float next = std::max(0.0f, fast - 8.0f * kBotDt);
    const float x = a.x + a.vx * kBotDt;
    const float y = a.y + a.vy * kBotDt;
    const float g = groundAt(x, y);
    if (next <= 0.0f || g - a.z > 0.6f || (boundW_ > 0.0f && (x < 1.0f || y < 1.0f || x > boundW_ - 1.0f || y > boundH_ - 1.0f))) {
        a.vx = a.vy = 0.0f;
        return;
    }
    a.vx *= next / fast;
    a.vy *= next / fast;
    a.x = x;
    a.y = y;
    a.z = g;
}

void AircraftSystem::robotSolids() {
    if (map_ == nullptr) {
        return;
    }
    // A key no building ever has: the solids are kept by entity, and these machines aren't entities.
    const auto key = [](uint32_t id) { return static_cast<Entity>(0xFFEFFFFFu - (id & 0xFFFFu)); };
    std::map<uint32_t, std::array<int, 4>> now;
    for (const Aircraft& a : aircraft_) {
        const AircraftSpec* s = spec(a.def);
        const bool big = s != nullptr && s->landLength > 0.0f;  // the starship: people walk about under it, between its legs
        if (s == nullptr || (!s->robot && !big) ||
            (!s->ground && a.phase != AircraftPhase::Parked && a.phase != AircraftPhase::Spooling && a.phase != AircraftPhase::Settling &&
             a.phase != AircraftPhase::Wreck)) {
            continue;
        }
        // In steps of 0.2 m and 10 degrees, so a rolling machine moves its shape a few times a second, not every step. The starship
        // stands still and is 70 m long: fine steps, or its far legs would be metres off.
        const float steps = big ? kSolidFine : 1.0f;
        now[a.id] = {static_cast<int>(std::lround(a.x * 5.0f * steps)), static_cast<int>(std::lround(a.y * 5.0f * steps)),
                     static_cast<int>(std::lround(botDeg(botAngleTo(0.0f, a.yaw)) / 10.0f * steps)), static_cast<int>(a.def.value)};
    }
    for (const auto& [id, at] : solidAt_) {
        if (now.find(id) == now.end()) {
            map_->solids().clear(key(id), *map_);
        }
    }
    for (const auto& [id, at] : now) {
        if (const auto was = solidAt_.find(id); was != solidAt_.end() && was->second == at) {
            continue;
        }
        const DefId def{static_cast<decltype(DefId::value)>(at[3])};
        const Def* shape = defs_.find("Solids", defs_.get(def).defName());
        if (shape == nullptr) {
            continue;
        }
        const float step = spec(def)->landLength > 0.0f ? 1.0f / kSolidFine : 1.0f;
        const float yaw = botRad(static_cast<float>(at[2]) * 10.0f * step);
        const float fx = std::cos(yaw);
        const float fy = std::sin(yaw);
        std::vector<SolidPlate> plates;
        for (size_t h = 0, n = shape->count("hulls"); h < n; ++h) {
            const std::string path = "hulls." + std::to_string(h);
            std::vector<float> xyz;
            for (size_t v = 0, m = shape->count(path.c_str()); v + 2 < m; v += 3) {
                const float right = static_cast<float>(shape->numberAt(path.c_str(), v, 0.0));
                const float ahead = static_cast<float>(shape->numberAt(path.c_str(), v + 1, 0.0));
                xyz.push_back(static_cast<float>(at[0]) * 0.2f * step + fx * ahead + fy * right);
                xyz.push_back(static_cast<float>(at[1]) * 0.2f * step + fy * ahead - fx * right);
                xyz.push_back(static_cast<float>(shape->numberAt(path.c_str(), v + 2, 0.0)));
            }
            SolidPlate plate;
            if (solidPlateFromPoints(xyz.data(), xyz.size() / 3, plate)) {
                plate.building = key(id);
                plate.piece = static_cast<uint16_t>(h);
                plates.push_back(plate);
            }
        }
        map_->solids().set(key(id), std::move(plates), *map_);
    }
    solidAt_ = std::move(now);
}

void AircraftSystem::blast(const Aircraft& a, const AircraftSpec& s, float penetration) {
    if (s.crashBlastRadius <= 0.0f || !s.crashBlastType.valid()) {
        return;
    }
    Explosion ex;
    ex.x = a.x;
    ex.y = a.y;
    ex.z = a.z + 0.5f;
    ex.level = 0;
    ex.radius = s.crashBlastRadius;
    ex.damage = s.crashBlastDamage;
    ex.damageType = s.crashBlastType;
    ex.penetration = penetration;
    ex.seed = splitMix64(static_cast<uint64_t>(now_) * 0x9E3779B97F4A7C15ULL ^ a.id);
    combat_.explode(ex);
}

// ---- For the other side -------------------------------------------------------------------------

bool AircraftSystem::nearestHostile(uint32_t faction, float x, float y, float range, HostileMachine& out) const {
    float best = range * range;
    bool found = false;
    for (const Aircraft& a : aircraft_) {
        if (a.faction == faction || a.phase == AircraftPhase::Wreck || a.phase == AircraftPhase::Crashing) {
            continue;
        }
        const float d = (a.x - x) * (a.x - x) + (a.y - y) * (a.y - y);
        if (d >= best) {
            continue;
        }
        const AircraftSpec* s = spec(a.def);
        if (s == nullptr || !s->robot || s->hitSpheres.size() < 4) {
            continue;
        }
        best = d;
        found = true;
        out.id = a.id;
        bodyPoint(a, 0.0f, 0.0f, s->hitSpheres[2], out.x, out.y, out.z);
        const float lead = std::sqrt(d) / kBotBulletSpeed;
        out.x += a.vx * lead;
        out.y += a.vy * lead;
        out.z += a.vz * lead;
        out.height = a.z - groundAt(a.x, a.y);
    }
    return found;
}

}  // namespace colony
