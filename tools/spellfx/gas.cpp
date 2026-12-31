// Hot gas in a box, worked out step by step: what the fireball's burst and its tail are made of (docs/design/abilities.md, "The gas").
//
//   g++ -O3 -march=native -ffast-math -fopenmp -std=c++20 tools/spellfx/gas.cpp -o /tmp/gas/gas -lz
//   /tmp/gas/gas burst|flight <scale 0.5..1> <out.gas>
//
// The usual solver of film effects: air on a staggered grid, carried along by itself (MacCormack), pushed up by its heat, pushed apart
// where fuel burns, then made to keep its volume (a multigrid pressure solve). Fuel burns where it is hot and has air, makes heat and soot;
// heat goes by radiation (the fourth power) and by mixing. Nothing is placed by hand after the start: the roll, the stalk and the dark
// skin come out of the gas. Written: frames of two bytes a cell, heat and soot, each frame in a box of its own (it grows with the cloud).
#include "../../game/Source/Rim3D/SpellGasShape.h"
#include "../../game/Source/Rim3DEditor/SpellGas.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>
#include <zlib.h>

namespace {

using Grid = std::vector<float>;

float hash3(int x, int y, int z, int s) {
    uint32_t h = static_cast<uint32_t>(x) * 374761393u + static_cast<uint32_t>(y) * 668265263u + static_cast<uint32_t>(z) * 2147483647u + static_cast<uint32_t>(s) * 1274126177u;
    h = (h ^ (h >> 13)) * 1274126177u;
    h ^= h >> 16;
    return static_cast<float>(h & 0xffffffu) / 16777215.0f;
}

float noise(float x, float y, float z, int s) {
    const float fx = std::floor(x), fy = std::floor(y), fz = std::floor(z);
    const int i = static_cast<int>(fx), j = static_cast<int>(fy), k = static_cast<int>(fz);
    const auto e = [](float t) { return t * t * (3.0f - 2.0f * t); };
    const float u = e(x - fx), v = e(y - fy), w = e(z - fz);
    const auto l = [](float a, float b, float t) { return a + (b - a) * t; };
    return l(l(l(hash3(i, j, k, s), hash3(i + 1, j, k, s), u), l(hash3(i, j + 1, k, s), hash3(i + 1, j + 1, k, s), u), v),
             l(l(hash3(i, j, k + 1, s), hash3(i + 1, j, k + 1, s), u), l(hash3(i, j + 1, k + 1, s), hash3(i + 1, j + 1, k + 1, s), u), v), w);
}

float cloud(float x, float y, float z, int s) {
    return 0.52f * noise(x, y, z, s) + 0.27f * noise(x * 2.1f, y * 2.1f, z * 2.1f, s + 1) + 0.14f * noise(x * 4.3f, y * 4.3f, z * 4.3f, s + 2) + 0.07f * noise(x * 8.7f, y * 8.7f, z * 8.7f, s + 3);
}

// One level of the pressure solve. p is 0 outside the open sides; a closed side passes nothing.
struct Level {
    int nx, ny, nz;
    float ih2;
    Grid p, b, r;
};

struct Gas {
    int nx, ny, nz;
    float h;          // metres a cell
    bool ground;      // the floor is closed (else open)
    float wind = 0;   // metres a second along -z coming in at the top (the flight), 0 for none
    Grid u, v, w, heat, fuel, soot, spread;
    Grid tmp, back, fwd, nu, nv, nw;
    std::vector<Level> levels;

    size_t at(int i, int j, int k) const { return static_cast<size_t>(k) * static_cast<size_t>(ny) * static_cast<size_t>(nx) + static_cast<size_t>(j) * static_cast<size_t>(nx) + static_cast<size_t>(i); }

    Gas(int x, int y, int z, float cell, bool floor) : nx(x), ny(y), nz(z), h(cell), ground(floor) {
        const size_t n = static_cast<size_t>(nx) * static_cast<size_t>(ny) * static_cast<size_t>(nz);
        for (Grid* g : {&u, &v, &w, &heat, &fuel, &soot, &spread, &tmp, &back, &fwd, &nu, &nv, &nw}) g->assign(n, 0.0f);
        int a = nx, b = ny, c = nz;
        float s = h;
        for (;;) {
            Level l{a, b, c, 1.0f / (s * s), {}, {}, {}};
            const size_t m = static_cast<size_t>(a) * static_cast<size_t>(b) * static_cast<size_t>(c);
            l.p.assign(m, 0.0f); l.b.assign(m, 0.0f); l.r.assign(m, 0.0f);
            levels.push_back(std::move(l));
            if (a % 2 || b % 2 || c % 2 || std::min({a, b, c}) <= 6) break;
            a /= 2; b /= 2; c /= 2; s *= 2.0f;
        }
    }

    // A field at a place in cells, its samples at +ox,+oy,+oz of a cell.
    float sample(const Grid& g, float x, float y, float z, float* lo = nullptr, float* hi = nullptr) const {
        x = std::clamp(x, 0.0f, static_cast<float>(nx) - 1.001f);
        y = std::clamp(y, 0.0f, static_cast<float>(ny) - 1.001f);
        z = std::clamp(z, 0.0f, static_cast<float>(nz) - 1.001f);
        const int i = static_cast<int>(x), j = static_cast<int>(y), k = static_cast<int>(z);
        const float a = x - static_cast<float>(i), b = y - static_cast<float>(j), c = z - static_cast<float>(k);
        const size_t o = at(i, j, k), X = 1, Y = static_cast<size_t>(nx), Z = static_cast<size_t>(nx) * static_cast<size_t>(ny);
        const float q[8] = {g[o], g[o + X], g[o + Y], g[o + X + Y], g[o + Z], g[o + X + Z], g[o + Y + Z], g[o + X + Y + Z]};
        if (lo) { *lo = q[0]; *hi = q[0]; for (int m = 1; m < 8; ++m) { *lo = std::min(*lo, q[m]); *hi = std::max(*hi, q[m]); } }
        const float e = q[0] + (q[1] - q[0]) * a, f = q[2] + (q[3] - q[2]) * a, g1 = q[4] + (q[5] - q[4]) * a, h1 = q[6] + (q[7] - q[6]) * a;
        const float m0 = e + (f - e) * b, m1 = g1 + (h1 - g1) * b;
        return m0 + (m1 - m0) * c;
    }

    // u sits on the low x side of its cell, v on the low y side, w on the low z side; the rest in the middle.
    void speed(float x, float y, float z, float& a, float& b, float& c) const {  // x,y,z in cells with middles at whole numbers
        a = sample(u, x + 0.5f, y, z);
        b = sample(v, x, y + 0.5f, z);
        c = sample(w, x, y, z + 0.5f);
    }

    void carry(const Grid& from, Grid& to, float dt, float ox, float oy, float oz, float outside) {
        const float s = dt / h;
        const auto trace = [&](const Grid& g, Grid& out, float way, bool keep) {
#pragma omp parallel for schedule(static)
            for (int k = 0; k < nz; ++k) for (int j = 0; j < ny; ++j) for (int i = 0; i < nx; ++i) {
                const float x = static_cast<float>(i) - ox, y = static_cast<float>(j) - oy, z = static_cast<float>(k) - oz;
                float a, b, c;
                speed(x, y, z, a, b, c);
                float a2, b2, c2;
                speed(x - 0.5f * way * s * a, y - 0.5f * way * s * b, z - 0.5f * way * s * c, a2, b2, c2);
                const float px = x - way * s * a2 + ox, py = y - way * s * b2 + oy, pz = z - way * s * c2 + oz;
                const size_t o = at(i, j, k);
                if (keep) {
                    float lo, hi;
                    const bool off = px < 0 || py < 0 || pz < 0 || px > static_cast<float>(nx - 1) || py > static_cast<float>(ny - 1) || pz > static_cast<float>(nz - 1);
                    const float plain = sample(g, px, py, pz, &lo, &hi);
                    out[o] = off && !(ground && pz < 0) ? (pz > static_cast<float>(nz - 1) || !ground ? outside : outside) : plain;
                    if (!off) { tmp[o] = lo; back[o] = hi; } else { tmp[o] = 1e9f; back[o] = -1e9f; }
                } else {
                    out[o] = sample(g, px, py, pz);
                }
            }
        };
        trace(from, fwd, 1.0f, true);
        // There and back again: half of what that loses is put right, within what stood around the place it came from.
        static Grid again;
        again.resize(from.size());
        trace(fwd, again, -1.0f, false);
#pragma omp parallel for schedule(static)
        for (int64_t o = 0; o < static_cast<int64_t>(from.size()); ++o) {
            const size_t n = static_cast<size_t>(o);
            const float better = fwd[n];
            to[n] = tmp[n] > back[n] ? better : better;
        }
        // The correction is sampled where the piece came from, so it is applied there: from - again, carried along.
        static Grid miss;
        miss.resize(from.size());
#pragma omp parallel for schedule(static)
        for (int64_t o = 0; o < static_cast<int64_t>(from.size()); ++o) miss[static_cast<size_t>(o)] = 0.5f * (from[static_cast<size_t>(o)] - again[static_cast<size_t>(o)]);
#pragma omp parallel for schedule(static)
        for (int k = 0; k < nz; ++k) for (int j = 0; j < ny; ++j) for (int i = 0; i < nx; ++i) {
            const size_t o = at(i, j, k);
            if (tmp[o] > back[o]) continue;
            const float x = static_cast<float>(i) - ox, y = static_cast<float>(j) - oy, z = static_cast<float>(k) - oz;
            float a, b, c, a2, b2, c2;
            speed(x, y, z, a, b, c);
            speed(x - 0.5f * s * a, y - 0.5f * s * b, z - 0.5f * s * c, a2, b2, c2);
            to[o] = std::clamp(fwd[o] + sample(miss, x - s * a2 + ox, y - s * b2 + oy, z - s * c2 + oz), tmp[o], back[o]);
        }
    }

    void smooth(Level& l, int times) {
        const int X = l.nx, Y = l.ny, Z = l.nz;
        for (int t = 0; t < times * 2; ++t) {
#pragma omp parallel for schedule(static)
            for (int k = 0; k < Z; ++k) for (int j = 0; j < Y; ++j) for (int i = (j + k + t) & 1; i < X; i += 2) {
                const size_t o = (static_cast<size_t>(k) * static_cast<size_t>(Y) + static_cast<size_t>(j)) * static_cast<size_t>(X) + static_cast<size_t>(i);
                const size_t sy = static_cast<size_t>(X), sz = sy * static_cast<size_t>(Y);
                float n = 6.0f, q = 0.0f;
                if (i) q += l.p[o - 1];
                if (i < X - 1) q += l.p[o + 1];
                if (j) q += l.p[o - sy];
                if (j < Y - 1) q += l.p[o + sy];
                if (k) q += l.p[o - sz]; else if (ground) n -= 1.0f;
                if (k < Z - 1) q += l.p[o + sz]; else if (wind > 0) n -= 1.0f;
                l.p[o] = (q - l.b[o] / l.ih2) / n;
            }
        }
    }

    void cycle(size_t d) {
        Level& l = levels[d];
        if (d + 1 == levels.size()) { smooth(l, 40); return; }
        smooth(l, 3);
        const int X = l.nx, Y = l.ny, Z = l.nz;
        const size_t sy = static_cast<size_t>(X), sz = sy * static_cast<size_t>(Y);
#pragma omp parallel for schedule(static)
        for (int k = 0; k < Z; ++k) for (int j = 0; j < Y; ++j) for (int i = 0; i < X; ++i) {
            const size_t o = static_cast<size_t>(k) * sz + static_cast<size_t>(j) * sy + static_cast<size_t>(i);
            float n = 6.0f, q = 0.0f;
            if (i) q += l.p[o - 1];
            if (i < X - 1) q += l.p[o + 1];
            if (j) q += l.p[o - sy];
            if (j < Y - 1) q += l.p[o + sy];
            if (k) q += l.p[o - sz]; else if (ground) n -= 1.0f;
            if (k < Z - 1) q += l.p[o + sz]; else if (wind > 0) n -= 1.0f;
            l.r[o] = l.b[o] - (q - n * l.p[o]) * l.ih2;
        }
        Level& c = levels[d + 1];
        const size_t cy = static_cast<size_t>(c.nx), cz = cy * static_cast<size_t>(c.ny);
#pragma omp parallel for schedule(static)
        for (int k = 0; k < c.nz; ++k) for (int j = 0; j < c.ny; ++j) for (int i = 0; i < c.nx; ++i) {
            const size_t o = static_cast<size_t>(2 * k) * sz + static_cast<size_t>(2 * j) * sy + static_cast<size_t>(2 * i);
            const size_t q = static_cast<size_t>(k) * cz + static_cast<size_t>(j) * cy + static_cast<size_t>(i);
            c.b[q] = 0.125f * (l.r[o] + l.r[o + 1] + l.r[o + sy] + l.r[o + sy + 1] + l.r[o + sz] + l.r[o + sz + 1] + l.r[o + sz + sy] + l.r[o + sz + sy + 1]);
            c.p[q] = 0.0f;
        }
        cycle(d + 1);
#pragma omp parallel for schedule(static)
        for (int k = 0; k < Z; ++k) for (int j = 0; j < Y; ++j) for (int i = 0; i < X; ++i)
            l.p[static_cast<size_t>(k) * sz + static_cast<size_t>(j) * sy + static_cast<size_t>(i)] += c.p[static_cast<size_t>(k / 2) * cz + static_cast<size_t>(j / 2) * cy + static_cast<size_t>(i / 2)];
        smooth(l, 3);
    }

    void settle(float dt) {
        Level& l = levels[0];
        const size_t sy = static_cast<size_t>(nx), sz = sy * static_cast<size_t>(ny);
#pragma omp parallel for schedule(static)
        for (int k = 0; k < nz; ++k) for (int j = 0; j < ny; ++j) for (int i = 0; i < nx; ++i) {
            const size_t o = at(i, j, k);
            if (ground && k == 0) w[o] = 0.0f;
            const float right = i < nx - 1 ? u[o + 1] : u[o], far = j < ny - 1 ? v[o + sy] : v[o], top = k < nz - 1 ? w[o + sz] : (wind > 0 ? -wind : w[o]);
            const float low = ground && k == 0 ? 0.0f : w[o];
            l.b[o] = ((right - u[o] + far - v[o] + top - low) / h - spread[o]) / dt;
        }
        for (int t = 0; t < 2; ++t) cycle(0);
#pragma omp parallel for schedule(static)
        for (int k = 0; k < nz; ++k) for (int j = 0; j < ny; ++j) for (int i = 0; i < nx; ++i) {
            const size_t o = at(i, j, k);
            const float s = dt / h;
            u[o] -= s * (l.p[o] - (i ? l.p[o - 1] : 0.0f));
            v[o] -= s * (l.p[o] - (j ? l.p[o - sy] : 0.0f));
            if (k) w[o] -= s * (l.p[o] - l.p[o - sz]); else if (!ground) w[o] -= s * l.p[o];
        }
    }

    // Small whirls the grid would rub out are given back what they lost.
    void whirl(float dt, float strong) {
        const size_t sy = static_cast<size_t>(nx), sz = sy * static_cast<size_t>(ny);
#pragma omp parallel for schedule(static)
        for (int k = 1; k < nz - 1; ++k) for (int j = 1; j < ny - 1; ++j) for (int i = 1; i < nx - 1; ++i) {
            const size_t o = at(i, j, k);
            nu[o] = (w[o + sy] - w[o - sy] - v[o + sz] + v[o - sz]) * 0.5f / h;
            nv[o] = (u[o + sz] - u[o - sz] - w[o + 1] + w[o - 1]) * 0.5f / h;
            nw[o] = (v[o + 1] - v[o - 1] - u[o + sy] + u[o - sy]) * 0.5f / h;
            tmp[o] = std::sqrt(nu[o] * nu[o] + nv[o] * nv[o] + nw[o] * nw[o]);
        }
#pragma omp parallel for schedule(static)
        for (int k = 2; k < nz - 2; ++k) for (int j = 2; j < ny - 2; ++j) for (int i = 2; i < nx - 2; ++i) {
            const size_t o = at(i, j, k);
            float a = tmp[o + 1] - tmp[o - 1], b = tmp[o + sy] - tmp[o - sy], c = tmp[o + sz] - tmp[o - sz];
            const float l = std::sqrt(a * a + b * b + c * c) + 1e-4f;
            a /= l; b /= l; c /= l;
            const float hot = std::min(1.0f, heat[o] * 3.0f + soot[o] * 2.0f), e = strong * h * dt * hot;
            u[o] += e * (b * nw[o] - c * nv[o]);
            v[o] += e * (c * nu[o] - a * nw[o]);
            w[o] += e * (a * nv[o] - b * nu[o]);
        }
    }

    void move(float dt) {
        carry(u, nu, dt, 0.5f, 0, 0, 0.0f);
        carry(v, nv, dt, 0, 0.5f, 0, 0.0f);
        static Grid keep;
        keep.resize(w.size());
        carry(w, keep, dt, 0, 0, 0.5f, -wind);
        static Grid a, b, c;
        a.resize(w.size()); b.resize(w.size()); c.resize(w.size());
        carry(heat, a, dt, 0, 0, 0, 0.0f);
        carry(fuel, b, dt, 0, 0, 0, 0.0f);
        carry(soot, c, dt, 0, 0, 0, 0.0f);
        // nu and nv are also whirl's; carry never writes them.
        u.swap(nu); v.swap(nv); w.swap(keep); heat.swap(a); fuel.swap(b); soot.swap(c);
    }

    // Near the open sides the air comes to rest, or what flows out and in again there would feed on itself.
    void calm(float dt) {
        const int deep = 6;
#pragma omp parallel for schedule(static)
        for (int k = 0; k < nz; ++k) for (int j = 0; j < ny; ++j) for (int i = 0; i < nx; ++i) {
            int side = std::min({i, nx - 1 - i, j, ny - 1 - j});
            if (ground) side = std::min(side, nz - 1 - k);
            if (side >= deep) continue;
            const float keep = std::exp(-dt * 25.0f * static_cast<float>(deep - side) / static_cast<float>(deep));
            const size_t o = at(i, j, k);
            u[o] *= keep;
            v[o] *= keep;
            w[o] = -wind + (w[o] + wind) * keep;
        }
    }

    float fastest() const {
        float m = 0.0f;
#pragma omp parallel for reduction(max : m)
        for (int64_t o = 0; o < static_cast<int64_t>(u.size()); ++o) { const size_t n = static_cast<size_t>(o); m = std::max({m, std::abs(u[n]), std::abs(v[n]), std::abs(w[n])}); }
        return m;
    }
};

struct Burn { float rate, yield, soot, grow, cool, mix, lift, weight, fade; };

void burn(Gas& g, const Burn& b, float dt) {
#pragma omp parallel for schedule(static)
    for (int64_t q = 0; q < static_cast<int64_t>(g.heat.size()); ++q) {
        const size_t o = static_cast<size_t>(q);
        float& t = g.heat[o];
        float& f = g.fuel[o];
        // Rich in the middle, where no air gets to it, it burns slowly; at the ragged edges at once.
        const float lean = 1.0f / (1.0f + 2.5f * f);
        const float on = std::clamp((t - 0.12f) / 0.15f, 0.0f, 1.0f);
        const float gone = f * (1.0f - std::exp(-b.rate * lean * on * dt));
        f -= gone;
        t += b.yield * gone;
        g.soot[o] = (g.soot[o] + b.soot * gone) * std::exp(-b.fade * dt);
        g.spread[o] = b.grow * gone / dt;
        const float t2 = t * t;
        t = std::max(0.0f, t - (b.cool * t2 * t2 + b.mix * t) * dt);
    }
    const size_t sz = static_cast<size_t>(g.nx) * static_cast<size_t>(g.ny);
#pragma omp parallel for schedule(static)
    for (int64_t q = static_cast<int64_t>(sz); q < static_cast<int64_t>(g.w.size()); ++q) {
        const size_t o = static_cast<size_t>(q);
        const float t = 0.5f * (g.heat[o] + g.heat[o - sz]), s = 0.5f * (g.soot[o] + g.soot[o - sz]);
        g.w[o] += dt * (b.lift * std::min(t, 1.6f) - b.weight * s);
    }
}

struct Out {
    int x, y, z;
    std::vector<spellgas::Box> boxes;
    std::vector<uint8_t> heat, soot;
    // One frame: what lies in a box that wide and high, each cell the mean of what it covers.
    void frame(const Gas& g, float half, float low, float high, float time) {
        const size_t cells = static_cast<size_t>(x) * static_cast<size_t>(y) * static_cast<size_t>(z), from = heat.size();
        heat.resize(from + cells);
        soot.resize(from + cells);
        boxes.push_back({half, low, high, time});
        const float midX = 0.5f * static_cast<float>(g.nx), midY = 0.5f * static_cast<float>(g.ny);
        const float cx = 2.0f * half / static_cast<float>(x) / g.h, cz = (high - low) / static_cast<float>(z) / g.h;
        const int many = std::max(1, static_cast<int>(std::ceil(std::max(cx, cz) - 0.01f)));
#pragma omp parallel for schedule(static)
        for (int k = 0; k < z; ++k) for (int j = 0; j < y; ++j) for (int i = 0; i < x; ++i) {
            float t = 0, s = 0;
            for (int c = 0; c < many; ++c) for (int b = 0; b < many; ++b) for (int a = 0; a < many; ++a) {
                const auto off = [many](int m) { return (static_cast<float>(m) + 0.5f) / static_cast<float>(many); };
                const float px = midX + (static_cast<float>(i) + off(a) - 0.5f * static_cast<float>(x)) * cx - 0.5f;
                const float py = midY + (static_cast<float>(j) + off(b) - 0.5f * static_cast<float>(y)) * cx - 0.5f;
                const float pz = low / g.h + (static_cast<float>(k) + off(c)) * cz - 0.5f;
                if (px < 0 || py < 0 || pz < -0.5f || px > static_cast<float>(g.nx - 1) || py > static_cast<float>(g.ny - 1) || pz > static_cast<float>(g.nz - 1)) continue;
                t += g.sample(g.heat, px, py, pz);
                s += g.sample(g.soot, px, py, pz) + 0.25f * g.sample(g.fuel, px, py, pz);
            }
            const float n = static_cast<float>(many * many * many);
            const size_t o = from + (static_cast<size_t>(k) * static_cast<size_t>(y) + static_cast<size_t>(j)) * static_cast<size_t>(x) + static_cast<size_t>(i);
            // Sixty-four steps are more than the eye finds in fire, and pack into half the room.
            const auto byte = [](float q) { return static_cast<uint8_t>(std::lround(63.0f * std::sqrt(std::clamp(q, 0.0f, 1.0f))) * 4); };
            soot[o] = byte(s / n / 2.0f);
            if (soot[o] < 5) soot[o] = 0;            // nothing anyone could see
            heat[o] = soot[o] ? byte(t / n / 1.6f) : uint8_t{0};
        }
    }
    bool save(const char* name) const {
        std::vector<uint8_t> all(heat);
        all.insert(all.end(), soot.begin(), soot.end());
        uLongf n = compressBound(static_cast<uLong>(all.size()));
        std::vector<uint8_t> packed(n);
        if (compress2(packed.data(), &n, all.data(), static_cast<uLong>(all.size()), 9) != Z_OK) return false;
        FILE* f = fopen(name, "wb");
        if (!f) return false;
        const spellgas::Head h{{'G', 'A', 'S', '1'}, x, y, z, static_cast<int32_t>(boxes.size())};
        fwrite(&h, sizeof h, 1, f);
        fwrite(boxes.data(), sizeof(spellgas::Box), boxes.size(), f);
        fwrite(packed.data(), 1, n, f);
        return fclose(f) == 0;
    }
};

int round16(float x) { return std::max(16, static_cast<int>(std::lround(x / 16.0f)) * 16); }

void burst(float scale, const char* name) {
    // 16 m across and 20 up, for a fire that reaches 4.5 m from where it lands.
    const float h = 0.09f / scale;
    Gas g(round16(176 * scale), round16(176 * scale), round16(224 * scale), h, true);
    const int F = spellgas::BurstFrames;
    Out out{88, 88, 128, {}, {}, {}};
    // What lands: a ragged ball of burning liquid, spattering outward and up.
#pragma omp parallel for
    for (int k = 0; k < g.nz; ++k) for (int j = 0; j < g.ny; ++j) for (int i = 0; i < g.nx; ++i) {
        const float x = (static_cast<float>(i) + 0.5f - 0.5f * static_cast<float>(g.nx)) * h, y = (static_cast<float>(j) + 0.5f - 0.5f * static_cast<float>(g.ny)) * h, z = (static_cast<float>(k) + 0.5f) * h;
        const float r = std::sqrt(x * x + y * y + (z - 0.55f) * (z - 0.55f)), l = std::max(r, 0.05f);
        const float n = cloud(x / l * 2.6f + 9, y / l * 2.6f + 9, (z - 0.55f) / l * 2.6f + 9, 5) - 0.5f, n2 = cloud(x * 2.4f + 30, y * 2.4f + 30, z * 2.4f, 11) - 0.5f;
        const float edge = 1.30f * (1.0f + 1.5f * n);
        const size_t o = g.at(i, j, k);
        if (r < edge) {
            const float in = std::clamp((edge - r) / 0.25f, 0.0f, 1.0f);
            g.fuel[o] = in * (2.6f + 3.0f * n2);
            g.heat[o] = in * (1.05f + 0.9f * n2);
            // Low down it splashes out over the ground.
            const float out1 = 15.0f * (r / edge) * (1.0f + 2.8f * n) * (1.0f + 0.8f * std::exp(-z / 0.5f));
            g.u[o] = x / l * out1; g.v[o] = y / l * out1; g.w[o] = std::max(0.0f, (z - 0.3f) / l * out1);
        }
    }
    const Burn b{4.4f, 0.64f, 0.62f, 2.5f, 1.55f, 0.26f, 13.0f, 0.8f, 0.16f};
    float t = 0;
    int k = 0;
    int steps = 0;
    while (k < F) {
        const float next = spellgas::BurstTime(static_cast<float>(k));
        if (t >= next - 1e-5f) {
            // The box it is kept in: as wide as the cloud can be by then.
            const float half = std::min(0.5f * static_cast<float>(g.nx) * h, spellgas::BurstHalf(t)), high = std::min(static_cast<float>(g.nz) * h, spellgas::BurstTall(t));
            out.frame(g, half, 0.0f, high, t);
            ++k;
            continue;
        }
        float dt = std::min({1.0f / 40.0f, 3.2f * h / std::max(1.0f, g.fastest()), next - t + 1e-6f});
        g.move(dt);
        burn(g, b, dt);
        // The air is never still: slow eddies near the ground, or what is drawn up there hangs in straight strings.
#pragma omp parallel for schedule(static)
        for (int kk = 0; kk < g.nz; ++kk) for (int j = 0; j < g.ny; ++j) for (int i = 0; i < g.nx; ++i) {
            const float x = static_cast<float>(i) * h, y = static_cast<float>(j) * h, z = static_cast<float>(kk) * h;
            const float low = std::exp(-z / 2.0f) * 11.0f * std::min(1.0f, t) * dt;
            if (low < 0.02f * dt) continue;
            const size_t o = g.at(i, j, kk);
            g.u[o] += low * (noise(x * 1.3f, y * 1.3f, z * 1.6f - t * 2.0f, 41) + noise(x * 3.1f, y * 3.1f, z * 3.7f - t * 4.0f, 42) - 1.0f);
            g.v[o] += low * (noise(x * 1.3f, y * 1.3f, z * 1.6f - t * 2.0f, 43) + noise(x * 3.1f, y * 3.1f, z * 3.7f - t * 4.0f, 44) - 1.0f);
        }
        g.whirl(dt, 7.0f);
        g.calm(dt);
        g.settle(dt);
        t += dt;
        if (++steps % 20 == 0) { fprintf(stderr, "t %.2f  frame %d  fastest %.1f\n", static_cast<double>(t), k, static_cast<double>(g.fastest())); }
    }
    out.save(name);
}

void flight(float scale, const char* name) {
    // A ball of 0.4 m in a wind of 12 m/s from the front (up in the box): what tears off it is the tail, 8 m of it.
    const float h = 0.032f / scale;
    Gas g(round16(80 * scale), round16(80 * scale), round16(256 * scale), h, false);
    g.wind = spellgas::FlightSpeed;
    std::fill(g.w.begin(), g.w.end(), -g.wind);
    const int F = spellgas::FlightFrames, blend = 8;
    Out out{48, 48, 160, {}, {}, {}};
    const float ballZ = static_cast<float>(g.nz) * h - spellgas::FlightAhead, R = spellgas::FlightBall;
    const Burn b{11.0f, 0.75f, 1.2f, 0.6f, 4.6f, 3.0f, 0.0f, 0.0f, 0.7f};
    float t = -0.9f;
    int k = 0;
    while (k < F + blend) {
        const float next = static_cast<float>(k) / spellgas::FlightRate;
        if (t >= next - 1e-5f) { out.frame(g, 0.5f * static_cast<float>(g.nx) * h, 0.0f, static_cast<float>(g.nz) * h, t); ++k; continue; }
        const float dt = std::min({1.0f / 90.0f, 3.2f * h / std::max(g.wind, g.fastest()), next - t + 1e-6f});
        g.move(dt);
#pragma omp parallel for
        for (int kk = std::max(0, static_cast<int>((ballZ - 0.7f) / h)); kk < g.nz; ++kk) for (int j = 0; j < g.ny; ++j) for (int i = 0; i < g.nx; ++i) {
            const float x = (static_cast<float>(i) + 0.5f - 0.5f * static_cast<float>(g.nx)) * h, y = (static_cast<float>(j) + 0.5f - 0.5f * static_cast<float>(g.ny)) * h, z = (static_cast<float>(kk) + 0.5f) * h - ballZ;
            const float r = std::sqrt(x * x + y * y + z * z);
            if (r > R * 1.5f) continue;
            // The liquid turns over and over; its skin bulges and is dragged off backward.
            const float spin = t * 5.0f, cs = std::cos(spin), sn = std::sin(spin), qx = x * cs - z * sn, qz = x * sn + z * cs;
            const float n = cloud(qx * 6.0f + 20, y * 6.0f + 20 + t * 1.7f, qz * 6.0f + 20, 7) - 0.5f, edge = R * (1.0f + 1.5f * n);
            if (r > edge) continue;
            const size_t o = g.at(i, j, kk);
            const float in = std::clamp((edge - r) / 0.06f, 0.0f, 1.0f);
            g.fuel[o] = std::max(g.fuel[o], in * (1.0f + 2.4f * n));
            g.heat[o] = std::max(g.heat[o], in * (1.05f + 1.3f * n));
            const float hold = in * std::min(1.0f, dt * 45.0f);
            g.u[o] += hold * (-z * 5.0f + 15.0f * n - g.u[o]);
            g.v[o] += hold * (14.0f * (noise(qx * 7, y * 7, qz * 7 + 50, 3) - 0.5f) - g.v[o]);
            g.w[o] += hold * (x * 5.0f - g.w[o]);
        }
        burn(g, b, dt);
        g.whirl(dt, 6.0f);
        g.calm(dt);
        g.settle(dt);
        t += dt;
    }
    // It goes round and round: the frames past the end melt into the first ones.
    const size_t cells = out.heat.size() / static_cast<size_t>(F + blend);
    for (int n = 0; n < blend; ++n) for (size_t o = 0; o < cells; ++o) {
        const float s = static_cast<float>(n + 1) / static_cast<float>(blend + 1);
        for (std::vector<uint8_t>* g2 : {&out.heat, &out.soot}) {
            uint8_t& a = (*g2)[static_cast<size_t>(n) * cells + o];
            const uint8_t b2 = (*g2)[static_cast<size_t>(F + n) * cells + o];
            a = static_cast<uint8_t>(std::lround((static_cast<float>(b2) + (static_cast<float>(a) - static_cast<float>(b2)) * s) / 4.0f) * 4);
        }
    }
    out.heat.resize(cells * static_cast<size_t>(F));
    out.soot.resize(cells * static_cast<size_t>(F));
    out.boxes.resize(static_cast<size_t>(F));
    out.save(name);
}

}  // namespace

int main(int argc, char** argv) {
    if (argc < 4) return 1;
    const float scale = static_cast<float>(atof(argv[2]));
    if (std::string(argv[1]) == "flight") flight(scale, argv[3]); else burst(scale, argv[3]);
    return 0;
}
