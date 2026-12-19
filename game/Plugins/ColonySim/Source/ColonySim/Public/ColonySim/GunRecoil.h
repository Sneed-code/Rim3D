#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>

namespace colony {

// How a drawn gun moves when it fires (docs/design/shooter-feel-draw.md "Drawn recoil"). Cosmetic only, never sim
// state (the shot's direction is the sim's): it lives in the sim plugin so it builds and is tested without Unreal.
// Unreal's weapon drawing steps it each frame with the shots the pawn fired and turns its numbers into the gun's kick.
//
// sneed 2026-12-08 (the minigun, the heavy blaster, every automatic): "the recoil is bad, it just flicks up and down
// rapidly rather than being more realistic with resisted moving as it fires; when you stop it naturally moves back to the
// position, but as you fire your pawn tries to resist the spray pattern movement". So each shot is an impulse into a
// damped spring (the gun kicks up, back and a little aside and settles), not a pose snapped to full kick and back.
// Firing on, the shots' impulses add up into a held climb with a small shudder, and the shooter braces: the spring
// stiffens and soaks up more of each kick, while the gun wanders slowly (the spray pattern) and is held against it. Let
// off the trigger, the brace and the wander ease away and the gun swings smoothly back to the aim.
//
// Units: a gun's "kick" is its full single-shot kick (1 = as far as one shot of that gun throws it); seconds.

struct GunRecoilState {
    float rise = 0.0f;  // the muzzle's lift, in kicks
    float riseVel = 0.0f;
    float back = 0.0f;  // back into the shoulder, in kicks
    float backVel = 0.0f;
    float yaw = 0.0f;   // aside (right positive), in kicks
    float yawVel = 0.0f;
    float brace = 0.0f;       // 0 relaxed to 1 braced against sustained fire
    float sinceShot = 99.0f;  // seconds since the last shot
    float interval = 0.5f;    // the time between shots lately (seconds)
    float firingFor = 0.0f;   // seconds of fire so far (it drives the slow wander; held when not firing)
    std::uint32_t shots = 0;
};

// What to draw: the muzzle lift and the turn aside (degrees) and the push back (cm), for a gun whose single kick lifts
// it `riseDeg`, pushes it `backCm` and turns it `yawDeg`.
struct GunRecoilPose {
    float riseDeg = 0.0f;
    float backCm = 0.0f;
    float yawDeg = 0.0f;
};

namespace recoil {

// The spring relaxed: its natural frequency (rad/s) and damping ratio. A single shot peaks about 1 / kSpringRate
// seconds after it (a fifth of a tenth) and has settled in about a third of a second.
inline constexpr float kSpringRate = 18.0f;
inline constexpr float kSpringDamping = 0.8f;
// Braced: this much stiffer and better damped, and this share of each kick soaked up.
inline constexpr float kBraceStiffer = 0.7f;
inline constexpr float kBraceDamping = 0.25f;
inline constexpr float kBraceSoak = 0.35f;
// Shots this close together (seconds) are sustained fire: the shooter braces over about half a second and lets go a
// little faster once the shots stop.
inline constexpr float kSustainedInterval = 0.3f;
inline constexpr float kBraceUpPerSecond = 2.0f;
inline constexpr float kBraceDownPerSecond = 2.5f;
// A shot's impulse is a whole kick for a gun fired this slowly or slower, less for a faster one (its shots are lighter),
// never below kLeastShare of one.
inline constexpr float kFullKickInterval = 0.25f;
inline constexpr float kLeastShare = 0.12f;
// The spray's slow wander while braced (degrees at full brace, whatever the gun): the muzzle climbs a little and drifts
// side to side, held by the shooter.
inline constexpr float kWanderRiseDeg = 1.8f;
inline constexpr float kWanderYawDeg = 2.4f;
// Braced, the stock is held this much harder into the shoulder (cm).
inline constexpr float kBraceBackCm = 0.6f;
// The spring never throws the gun past this many kicks.
inline constexpr float kMostKicks = 1.8f;

inline float clampf(float v, float lo, float hi) { return v < lo ? lo : (v > hi ? hi : v); }

// A number from -1 to 1 for shot `n` of a gun with `seed` (which way it kicks aside): a hash, not the sim's Rng, as
// nothing here is sim state.
inline float side(std::uint32_t seed, std::uint32_t n) {
    std::uint32_t h = seed * 0x9E3779B1u ^ (n + 0x7F4A7C15u) * 0x85EBCA77u;
    h ^= h >> 15;
    h *= 0x2C1B3C6Du;
    h ^= h >> 12;
    h *= 0x297A2D39u;
    h ^= h >> 15;
    return static_cast<float>(h & 0xFFFFu) / 32767.5f - 1.0f;
}

}  // namespace recoil

// Steps `s` by `dt` seconds, `shots` shots having been fired at the start of the step. `seed` tells guns apart (which
// way their kicks go aside).
inline void stepGunRecoil(GunRecoilState& s, float dt, int shots, std::uint32_t seed) {
    using namespace recoil;
    dt = clampf(dt, 0.0f, 0.25f);
    for (int k = 0; k < shots; ++k) {
        const float gap = k == 0 ? s.sinceShot : 0.0f;
        // Quicker shots are taken at once (the second shot of a burst is already a light one), slower ones eased in.
        s.interval = gap >= 1.0f ? 0.5f : (gap < s.interval ? gap : s.interval * 0.6f + gap * 0.4f);
        const float share = clampf(s.interval / kFullKickInterval, kLeastShare, 1.0f) * (1.0f - kBraceSoak * s.brace);
        // Critically damped, an impulse of the spring's rate times e peaks at one kick.
        const float impulse = kSpringRate * (1.0f + kBraceStiffer * s.brace) * 2.71828f * share;
        s.riseVel += impulse;
        s.backVel += impulse;
        s.yawVel += impulse * 0.6f * side(seed, s.shots);
        s.sinceShot = 0.0f;
        ++s.shots;
    }
    const bool firing = s.shots > 0 && s.sinceShot < std::max(0.25f, 2.5f * s.interval);
    const bool sustained = firing && s.interval < kSustainedInterval;
    s.brace = sustained ? std::min(1.0f, s.brace + kBraceUpPerSecond * dt) : std::max(0.0f, s.brace - kBraceDownPerSecond * dt);
    if (firing) {
        s.firingFor += dt;
    }
    s.sinceShot = std::min(99.0f, s.sinceShot + dt);
    // The spring, in small steps (semi-implicit Euler stays steady at any frame rate).
    const float rate = kSpringRate * (1.0f + kBraceStiffer * s.brace);
    const float damping = kSpringDamping + kBraceDamping * s.brace;
    float left = dt;
    while (left > 0.0f) {
        const float h = std::min(left, 1.0f / 240.0f);
        left -= h;
        const auto spring = [rate, damping, h](float& x, float& v) {
            v += (-rate * rate * x - 2.0f * damping * rate * v) * h;
            x += v * h;
            if (x > kMostKicks || x < -kMostKicks) {
                x = clampf(x, -kMostKicks, kMostKicks);
                v = 0.0f;
            }
        };
        spring(s.rise, s.riseVel);
        spring(s.back, s.backVel);
        spring(s.yaw, s.yawVel);
    }
}

// The pose to draw for a gun whose one kick lifts it `riseDeg`, pushes it back `backCm` and turns it `yawDeg`.
inline GunRecoilPose gunRecoilPose(const GunRecoilState& s, float riseDeg, float backCm, float yawDeg, std::uint32_t seed) {
    using namespace recoil;
    // The wander: two slow swings each way at odd rates (so it never repeats soon), from where this gun's fire began.
    const float phase = static_cast<float>(seed % 1000u) * 0.0063f;
    const float t = s.firingFor;
    const float wanderRise = 0.7f + 0.3f * std::sin(t * 1.7f + phase);
    const float wanderYaw = 0.6f * std::sin(t * 1.1f + phase * 2.0f) + 0.4f * std::sin(t * 2.6f + phase * 3.0f);
    const float brace = s.brace * s.brace * (3.0f - 2.0f * s.brace);  // eased
    GunRecoilPose out;
    // No lift requested (the minigun): bracing can still shake and push back, but mustn't add a climb.
    out.riseDeg = riseDeg == 0.0f ? 0.0f : s.rise * riseDeg + kWanderRiseDeg * brace * wanderRise;
    out.backCm = std::max(0.0f, s.back) * backCm + kBraceBackCm * brace;
    out.yawDeg = s.yaw * yawDeg + kWanderYawDeg * brace * wanderYaw;
    return out;
}

}  // namespace colony
