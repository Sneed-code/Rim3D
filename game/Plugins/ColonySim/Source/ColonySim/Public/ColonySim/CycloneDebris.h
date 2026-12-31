#pragma once

#include "ColonySim/CycloneWind.h"
#include "ColonySim/GravityWell.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <vector>

namespace colony {

// What a storm carries that is only seen (docs/design/cyclone.md "What flies"): roof sheets, boards, twigs and grit. Each is a flat
// box with a weight that the wind of CycloneWind.h pushes on every face of, so a sheet planes and flutters, a board spins about its
// length and a brick drops. Cosmetic: never saved, the sim never reads it. The same code runs in the game (UCycloneSubsystem) and in
// the clouds' films (tools/cyclone).
struct DebrisPiece {
    float x = 0.0f, y = 0.0f, z = 0.0f;  // metres
    float vx = 0.0f, vy = 0.0f, vz = 0.0f;
    float qw = 1.0f, qx = 0.0f, qy = 0.0f, qz = 0.0f;
    float wx = 0.0f, wy = 0.0f, wz = 0.0f;  // radians a second
    float hx = 0.5f, hy = 0.5f, hz = 0.02f;  // half its size
    float kg = 10.0f;
    float age = 0.0f;
    float still = 0.0f;   // seconds it has lain still
    float ground = 0.0f;  // 0 to 1: how much of it a singularity has ground to dust; all of it, and it is gone
    uint16_t kind = 0;    // whoever draws it says what
    uint16_t look = 0;
    uint32_t id = 0;
};

class CycloneDebris {
public:
    explicit CycloneDebris(size_t most = 400) : most_(most) {}

    const std::vector<DebrisPiece>& pieces() const { return pieces_; }
    void clear() { pieces_.clear(); }
    void setMost(size_t most) { most_ = most; }

    // Full: the one that has lain longest makes room, or it isn't taken.
    uint32_t add(DebrisPiece p) {
        if (pieces_.size() >= most_) {
            const auto old = std::max_element(pieces_.begin(), pieces_.end(), [](const DebrisPiece& a, const DebrisPiece& b) { return a.still < b.still; });
            if (old == pieces_.end() || old->still < 1.0f) {
                return 0;
            }
            pieces_.erase(old);
        }
        p.id = ++last_;
        pieces_.push_back(p);
        return p.id;
    }

    // `ground(x, y)`: the height there. `solid(x, y, z)`: something stands there. A frame of any length is taken in strides of at most
    // 1/60 s and at most `kStrides` of them, so ten frames a second look like sixty. `wells`: singularities that draw them in.
    template <typename Ground, typename Solid>
    void step(const std::vector<CycloneStorm>& storms, float seconds, Ground ground, Solid solid, float keep = 25.0f, const std::vector<GravityWell>& wells = {}) {
        const int n = std::clamp(static_cast<int>(std::ceil(seconds * 60.0f)), 1, kStrides);
        const float dt = std::min(seconds / static_cast<float>(n), 1.0f / 45.0f);
        for (DebrisPiece& p : pieces_) {
            for (int i = 0; i < n; ++i) {
                stride(p, storms, wells, dt, ground, solid);
            }
            p.age += seconds;
        }
        pieces_.erase(std::remove_if(pieces_.begin(), pieces_.end(), [&](const DebrisPiece& p) { return p.still > keep || p.ground >= 1.0f || !std::isfinite(p.x + p.y + p.z + p.qw); }), pieces_.end());
    }

    // Running water takes them along (Waves.h), before `step`: `water(x, y, depth, vx, vy)` says whether there is any, metres and m/s.
    // What is lighter than water floats on it, what is heavier is rolled along the ground, slower.
    template <typename Ground, typename Water>
    void wash(float seconds, Ground ground, Water water) {
        for (DebrisPiece& p : pieces_) {
            float depth = 0.0f, vx = 0.0f, vy = 0.0f;
            if (!water(p.x, p.y, depth, vx, vy) || depth < 0.02f) {
                continue;
            }
            const float half[3] = {p.hx, p.hy, p.hz};
            float reach = 0.0f;
            for (int i = 0; i < 3; ++i) {
                float a[3] = {i == 0 ? 1.0f : 0.0f, i == 1 ? 1.0f : 0.0f, i == 2 ? 1.0f : 0.0f};
                turn(p, a[0], a[1], a[2]);
                reach += std::fabs(a[2]) * half[i];
            }
            const float sunk = std::clamp((ground(p.x, p.y) + depth - p.z + reach) / std::max(0.02f, 2.0f * reach), 0.0f, 1.0f);
            if (sunk <= 0.0f) {
                continue;
            }
            const float heavy = std::max(0.05f, p.kg / std::max(1.0e-5f, 8.0f * p.hx * p.hy * p.hz) / 1000.0f);  // against water
            const float thin = std::max(0.02f, std::min({p.hx, p.hy, p.hz}));
            const float speed = std::sqrt((vx - p.vx) * (vx - p.vx) + (vy - p.vy) * (vy - p.vy));
            const float grip = 1.0f - std::exp(-seconds * sunk * (0.6f + 0.35f * speed / (heavy * std::max(0.1f, 4.0f * thin))));
            p.vx += (vx - p.vx) * grip;
            p.vy += (vy - p.vy) * grip;
            p.vz += 9.81f * std::min(2.5f, sunk / heavy) * seconds;
            p.vz *= std::exp(-3.0f * sunk * seconds);
            // It rolls over the way the water runs.
            const float roll = 0.4f * grip * std::min(speed, 8.0f);
            p.wx += -vy / std::max(1.0f, std::fabs(vx) + std::fabs(vy)) * roll;
            p.wy += vx / std::max(1.0f, std::fabs(vx) + std::fabs(vy)) * roll;
            const float calm = std::exp(-1.5f * sunk * seconds);
            p.wx *= calm;
            p.wy *= calm;
            p.wz *= calm;
            p.still = 0.0f;
        }
    }

    static void turn(const DebrisPiece& p, float& x, float& y, float& z) {
        const float tx = 2.0f * (p.qy * z - p.qz * y), ty = 2.0f * (p.qz * x - p.qx * z), tz = 2.0f * (p.qx * y - p.qy * x);
        const float ax = x + p.qw * tx + p.qy * tz - p.qz * ty, ay = y + p.qw * ty + p.qz * tx - p.qx * tz, az = z + p.qw * tz + p.qx * ty - p.qy * tx;
        x = ax;
        y = ay;
        z = az;
    }

private:
    static constexpr int kStrides = 12;

    template <typename Ground, typename Solid>
    static void stride(DebrisPiece& p, const std::vector<CycloneStorm>& storms, const std::vector<GravityWell>& wells, float dt, Ground& ground, Solid& solid) {
        const float floor = ground(p.x, p.y);
        float axis[3][3] = {{1.0f, 0.0f, 0.0f}, {0.0f, 1.0f, 0.0f}, {0.0f, 0.0f, 1.0f}};
        const float half[3] = {p.hx, p.hy, p.hz};
        float reach = 0.0f;  // how far down it goes from its middle
        for (int i = 0; i < 3; ++i) {
            turn(p, axis[i][0], axis[i][1], axis[i][2]);
            reach += std::fabs(axis[i][2]) * half[i];
        }
        const float over = p.z - reach - floor;
        float ux = 0.0f, uy = 0.0f, uz = 0.0f;
        for (const CycloneStorm& c : storms) {
            const CycloneWind w = cyclone::windAt(c, p.x, p.y, std::max(0.0f, over));
            ux += w.x;
            uy += w.y;
            uz += w.up * std::min(1.0f, 0.3f + 0.25f * std::max(0.0f, over));
        }
        // It lies there and the wind can't move it: nothing more to do.
        const float rx = ux - p.vx, ry = uy - p.vy, rz = uz - p.vz;
        const float rel = std::sqrt(rx * rx + ry * ry + rz * rz);
        float fx = 0.0f, fy = 0.0f, fz = 0.0f;  // newtons
        float tx = 0.0f, ty = 0.0f, tz = 0.0f;
        for (int i = 0; i < 3; ++i) {
            const float area = 4.0f * half[(i + 1) % 3] * half[(i + 2) % 3];
            const float square = rx * axis[i][0] + ry * axis[i][1] + rz * axis[i][2];
            const float push = cyclone::kAir * 1.2f * rel * area * square;
            fx += push * axis[i][0];
            fy += push * axis[i][1];
            fz += push * axis[i][2];
            // The wind takes hold nearer the edge it meets first, which is what makes a sheet flip over and over.
            const int far1 = half[(i + 1) % 3] > half[(i + 2) % 3] ? (i + 1) % 3 : (i + 2) % 3;
            const float ahead = (rx * axis[far1][0] + ry * axis[far1][1] + rz * axis[far1][2]) / std::max(0.1f, rel);
            const float arm = -0.16f * half[far1] * ahead;
            tx += arm * (axis[far1][1] * push * axis[i][2] - axis[far1][2] * push * axis[i][1]);
            ty += arm * (axis[far1][2] * push * axis[i][0] - axis[far1][0] * push * axis[i][2]);
            tz += arm * (axis[far1][0] * push * axis[i][1] - axis[far1][1] * push * axis[i][0]);
        }
        const float kg = std::max(0.02f, p.kg);
        // However light it is, never faster than the wind.
        const float grip = std::min(1.0f, 0.5f * rel / std::max(1.0e-3f, std::sqrt(fx * fx + fy * fy + fz * fz) / kg * dt));
        float pull = 0.0f, pulledUp = 0.0f;
        for (const GravityWell& w : wells) {
            const GravityPull g = gravity::pullAt(w, p.x, p.y, p.z);
            pull = std::max(pull, std::sqrt(g.x * g.x + g.y * g.y));
            pulledUp = std::max(pulledUp, g.z);
        }
        const bool drawn = pull > 0.35f * (9.81f - pulledUp);
        const bool lies = over < 0.03f && !drawn;
        if (lies && p.vx * p.vx + p.vy * p.vy + p.vz * p.vz < 0.09f && std::sqrt(fx * fx + fy * fy) < 0.55f * std::max(0.0f, kg * 9.81f - fz) && fz < kg * 9.81f) {
            p.vx = p.vy = p.vz = p.wx = p.wy = p.wz = 0.0f;
            settle(p, dt);
            p.still += dt;
            p.z = std::max(p.z, floor + reach);
            return;
        }
        p.still = 0.0f;
        p.vx += fx / kg * grip * dt;
        p.vy += fy / kg * grip * dt;
        p.vz += (fz / kg * grip - 9.81f) * dt;
        for (const GravityWell& w : wells) {
            const float strong = gravity::strength(w);
            gravity::draw(w, strong, 1.0f, p.x, p.y, p.z, dt, p.vx, p.vy, p.vz);
            const float dx = p.x - w.x, dy = p.y - w.y, dz = p.z - w.z;
            const float r = std::sqrt(dx * dx + dy * dy + dz * dz);
            if (r < 4.2f && strong > 0.1f) {
                // Each finds a ring of its own to go round in, big and small ones all over, and is slowly ground up; the nearer the faster.
                const float ring = 1.25f + 2.6f * static_cast<float>(p.id * 2654435761u >> 16 & 0xFFFFu) / 65535.0f;
                if (r < ring + 0.6f && r > 0.05f) {
                    const GravityPull g = gravity::pullAt(w, strong, p.x, p.y, p.z);
                    const float off = g.size() * std::clamp((ring + 0.6f - r) / 0.6f, 0.0f, 1.6f) / r * dt;
                    p.vx += dx * off;
                    p.vy += dy * off;
                    p.vz += dz * off * 0.4f;
                }
                p.ground += dt * (0.07f + std::max(0.0f, 1.8f - r) * 0.8f);
            }
        }
        const float size = p.hx * p.hx + p.hy * p.hy + p.hz * p.hz;
        const float inertia = std::max(1.0e-4f, kg * size / 3.0f);
        const float calm = 1.0f / (1.0f + 1.6f * dt);
        p.wx = (p.wx + tx / inertia * dt) * calm;
        p.wy = (p.wy + ty / inertia * dt) * calm;
        p.wz = (p.wz + tz / inertia * dt) * calm;
        const float most = std::min(26.0f, 7.0f / std::sqrt(size));
        const float fast = std::sqrt(p.wx * p.wx + p.wy * p.wy + p.wz * p.wz);
        if (fast > most) {
            p.wx *= most / fast;
            p.wy *= most / fast;
            p.wz *= most / fast;
        }
        const float nx = p.x + p.vx * dt, ny = p.y + p.vy * dt, nz = p.z + p.vz * dt;
        if (solid(nx, ny, nz) && !solid(p.x, p.y, p.z)) {
            // Off the face it met: whichever way it could still go.
            const bool byX = solid(nx, p.y, p.z), byY = solid(p.x, ny, p.z);
            p.vx *= byX || !byY ? -0.25f : 0.8f;
            p.vy *= byY || !byX ? -0.25f : 0.8f;
            p.vz *= 0.8f;
            p.wz = -p.wz;
        } else {
            p.x = nx;
            p.y = ny;
            p.z = nz;
        }
        const float ax = p.wx * 0.5f * dt, ay = p.wy * 0.5f * dt, az = p.wz * 0.5f * dt;
        const float w = p.qw - ax * p.qx - ay * p.qy - az * p.qz, x = p.qx + ax * p.qw + ay * p.qz - az * p.qy;
        const float y = p.qy + ay * p.qw + az * p.qx - ax * p.qz, z = p.qz + az * p.qw + ax * p.qy - ay * p.qx;
        const float len = std::sqrt(w * w + x * x + y * y + z * z);
        p.qw = w / len;
        p.qx = x / len;
        p.qy = y / len;
        p.qz = z / len;
        const float down = ground(p.x, p.y) + reach;
        if (p.z < down) {
            p.z = down;
            if (p.vz < 0.0f) {
                p.vz = p.vz < -1.5f ? -0.22f * p.vz : 0.0f;
            }
            const float slow = 1.0f / (1.0f + (drawn ? 1.2f : 5.5f) * dt);
            p.vx *= slow;
            p.vy *= slow;
            p.wx *= slow;
            p.wy *= slow;
            p.wz *= slow;
            settle(p, dt);
        }
    }

    // On the ground it goes over onto its flat side.
    static void settle(DebrisPiece& p, float dt) {
        const int thin = p.hz <= p.hx && p.hz <= p.hy ? 2 : p.hy <= p.hx ? 1 : 0;
        float n[3] = {thin == 0 ? 1.0f : 0.0f, thin == 1 ? 1.0f : 0.0f, thin == 2 ? 1.0f : 0.0f};
        turn(p, n[0], n[1], n[2]);
        const float up = n[2] < 0.0f ? -1.0f : 1.0f;
        // About the axis across both: n x up.
        const float ax = n[1] * up, ay = -n[0] * up;
        const float share = std::min(1.0f, 6.0f * dt) * 0.5f;
        const float w = p.qw - share * (ax * p.qx + ay * p.qy), x = p.qx + share * (ax * p.qw + ay * p.qz);
        const float y = p.qy + share * (ay * p.qw - ax * p.qz), z = p.qz + share * (ax * p.qy - ay * p.qx);
        const float len = std::sqrt(w * w + x * x + y * y + z * z);
        p.qw = w / len;
        p.qx = x / len;
        p.qy = y / len;
        p.qz = z / len;
    }

    size_t most_;
    uint32_t last_ = 0;
    std::vector<DebrisPiece> pieces_;
};

}  // namespace colony
