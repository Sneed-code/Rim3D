// RiverKit: river water physics for games (see RiverKit.h and README.md).
// Ideas ported from "Sierra Water" by Rehan (https://patch.gg/rehan/sierra-water, MIT); see LICENSE.md.

#include "RiverKit.h"

#include <algorithm>
#include <cmath>

namespace riverkit {

namespace {

constexpr float kRiverKitTau = 6.28318531f;

float riverKitClamp(float v, float lo, float hi) { return v < lo ? lo : (v > hi ? hi : v); }

float riverKitSmooth(float a, float b, float v) {
    const float t = riverKitClamp((v - a) / (b - a), 0.0f, 1.0f);
    return t * t * (3.0f - 2.0f * t);
}

// Whether a cell stops water as an obstacle would: on the grid and not wet.
bool riverKitBlocked(const Field& f, int x, int y) { return f.inside(x, y) && !f.wet(x, y); }

constexpr int kRiverKitDx[4] = {1, -1, 0, 0};
constexpr int kRiverKitDy[4] = {0, 0, 1, -1};

}  // namespace

void Field::resize(int width, int height, float cellMetres) {
    nx = std::max(0, width);
    ny = std::max(0, height);
    cell = cellMetres > 0.0f ? cellMetres : 1.0f;
    depth.assign(size(), 0.0f);
    solid.clear();
    vx.assign(size(), 0.0f);
    vy.assign(size(), 0.0f);
}

bool Field::wet(int x, int y) const {
    if (!inside(x, y)) {
        return false;
    }
    const size_t i = at(x, y);
    if (!solid.empty() && solid[i] != 0) {
        return false;
    }
    return depth[i] > 0.0f;
}

void Field::currentAt(float x, float y, float& outVx, float& outVy) const {
    outVx = 0.0f;
    outVy = 0.0f;
    if (nx <= 0 || ny <= 0 || vx.size() != size()) {
        return;
    }
    const float gx = x / cell - 0.5f;
    const float gy = y / cell - 0.5f;
    const int x0 = static_cast<int>(std::floor(gx));
    const int y0 = static_cast<int>(std::floor(gy));
    const float sx = gx - static_cast<float>(x0);
    const float sy = gy - static_cast<float>(y0);
    float wsum = 0.0f;
    for (int j = 0; j < 2; ++j) {
        for (int i = 0; i < 2; ++i) {
            if (!wet(x0 + i, y0 + j)) {
                continue;  // no flow through dry or solid cells: their weight goes to the wet ones
            }
            const float w = (i != 0 ? sx : 1.0f - sx) * (j != 0 ? sy : 1.0f - sy);
            const size_t k = at(x0 + i, y0 + j);
            outVx += w * vx[k];
            outVy += w * vy[k];
            wsum += w;
        }
    }
    if (wsum > 1e-6f) {
        outVx /= wsum;
        outVy /= wsum;
    }
}

// ---------------------------------------------------------------------------------------------------------------------
// 1. Currents

void solveCurrents(Field& f, const std::vector<float>& baseVx, const std::vector<float>& baseVy, const CurrentOptions& o,
                   const std::vector<float>* roughness) {
    const size_t n = f.size();
    f.vx.assign(n, 0.0f);
    f.vy.assign(n, 0.0f);
    if (n == 0 || baseVx.size() != n || baseVy.size() != n || f.depth.size() != n) {
        return;
    }
    const int nx = f.nx;
    const int ny = f.ny;
    // Each wet cell's depth and conveyance. Sierra uses Manning's h^(5/3); Chezy's h^(3/2) needs only sqrt, which every
    // platform rounds the same, so the current is bit-identical everywhere.
    std::vector<float> h(n, 0.0f), cond(n, 0.0f);
    std::vector<int> wetList;
    for (int y = 0; y < ny; ++y) {
        for (int x = 0; x < nx; ++x) {
            if (!f.wet(x, y)) {
                continue;
            }
            const size_t i = f.at(x, y);
            const float d = std::max(f.depth[i], o.minDepth);
            const float r = roughness && roughness->size() == n ? std::max(0.05f, (*roughness)[i]) : 1.0f;
            h[i] = d;
            cond[i] = d * std::sqrt(d) / r;
            wetList.push_back(static_cast<int>(i));
        }
    }
    // Base discharge (per metre of width) and conductance on every face. x faces: (nx + 1) per row, face x lies between
    // cells x - 1 and x. y faces: nx per row, (ny + 1) rows.
    const size_t sx = static_cast<size_t>(nx + 1);
    std::vector<float> qx(sx * static_cast<size_t>(ny), 0.0f), kx(qx.size(), 0.0f);
    std::vector<float> qy(static_cast<size_t>(nx) * static_cast<size_t>(ny + 1), 0.0f), ky(qy.size(), 0.0f);
    const auto face = [&](int ax, int ay, int bx, int by, bool alongX, float& q, float& k) {
        const bool wa = f.wet(ax, ay);
        const bool wb = f.wet(bx, by);
        const std::vector<float>& base = alongX ? baseVx : baseVy;
        if (wa && wb) {
            const size_t a = f.at(ax, ay);
            const size_t b = f.at(bx, by);
            q = 0.5f * (h[a] * base[a] + h[b] * base[b]);
            k = 2.0f * cond[a] * cond[b] / (cond[a] + cond[b]);
        } else if (o.openEdges && wb && !f.inside(ax, ay)) {
            // The grid's edge: where the river comes in its discharge is given (a fixed flux), where it leaves it is free
            // (the potential is held at 0), so an obstacle never chokes the river's discharge.
            const size_t b = f.at(bx, by);
            q = h[b] * base[b];
            k = q > 0.0f ? 0.0f : cond[b];
        } else if (o.openEdges && wa && !f.inside(bx, by)) {
            const size_t a = f.at(ax, ay);
            q = h[a] * base[a];
            k = q < 0.0f ? 0.0f : cond[a];
        }
    };
    for (int y = 0; y < ny; ++y) {
        for (int x = 0; x <= nx; ++x) {
            const size_t i = static_cast<size_t>(y) * sx + static_cast<size_t>(x);
            face(x - 1, y, x, y, true, qx[i], kx[i]);
        }
    }
    for (int y = 0; y <= ny; ++y) {
        for (int x = 0; x < nx; ++x) {
            const size_t i = static_cast<size_t>(y) * static_cast<size_t>(nx) + static_cast<size_t>(x);
            face(x, y - 1, x, y, false, qy[i], ky[i]);
        }
    }
    // The potential: sum over faces of K (phi_i - phi_j) = -(net base outflow). Off-grid neighbours hold phi = 0.
    std::vector<float> phi(n, 0.0f), sumK(n, 0.0f), source(n, 0.0f);
    for (const int ci : wetList) {
        const int x = ci % nx;
        const int y = ci / nx;
        const size_t l = static_cast<size_t>(y) * sx + static_cast<size_t>(x);
        const size_t d = static_cast<size_t>(y) * static_cast<size_t>(nx) + static_cast<size_t>(x);
        const size_t u = d + static_cast<size_t>(nx);
        sumK[static_cast<size_t>(ci)] = kx[l] + kx[l + 1] + ky[d] + ky[u];
        source[static_cast<size_t>(ci)] = (qx[l + 1] - qx[l]) + (qy[u] - qy[d]);
    }
    const auto phiAt = [&](int x, int y) { return f.inside(x, y) ? phi[f.at(x, y)] : 0.0f; };
    for (int it = 0; it < o.iterations; ++it) {
        for (const int ci : wetList) {
            const size_t c = static_cast<size_t>(ci);
            if (sumK[c] <= 0.0f) {
                continue;
            }
            const int x = ci % nx;
            const int y = ci / nx;
            const size_t l = static_cast<size_t>(y) * sx + static_cast<size_t>(x);
            const size_t d = static_cast<size_t>(y) * static_cast<size_t>(nx) + static_cast<size_t>(x);
            const size_t u = d + static_cast<size_t>(nx);
            const float acc = kx[l] * phiAt(x - 1, y) + kx[l + 1] * phiAt(x + 1, y) + ky[d] * phiAt(x, y - 1) +
                              ky[u] * phiAt(x, y + 1);
            const float next = (acc - source[c]) / sumK[c];
            phi[c] += o.overRelax * (next - phi[c]);
        }
    }
    // Corrected face discharge, then each cell's current from its two faces each way.
    const float maxSq = o.maxSpeed * o.maxSpeed;
    for (const int ci : wetList) {
        const size_t c = static_cast<size_t>(ci);
        const int x = ci % nx;
        const int y = ci / nx;
        const size_t l = static_cast<size_t>(y) * sx + static_cast<size_t>(x);
        const size_t d = static_cast<size_t>(y) * static_cast<size_t>(nx) + static_cast<size_t>(x);
        const size_t u = d + static_cast<size_t>(nx);
        const float me = phi[c];
        const float left = qx[l] + kx[l] * (phiAt(x - 1, y) - me);
        const float right = qx[l + 1] + kx[l + 1] * (me - phiAt(x + 1, y));
        const float down = qy[d] + ky[d] * (phiAt(x, y - 1) - me);
        const float up = qy[u] + ky[u] * (me - phiAt(x, y + 1));
        float vx = 0.5f * (left + right) / h[c];
        float vy = 0.5f * (down + up) / h[c];
        const float sq = vx * vx + vy * vy;
        if (sq > maxSq) {
            const float s = o.maxSpeed / std::sqrt(sq);
            vx *= s;
            vy *= s;
        }
        f.vx[c] = vx;
        f.vy[c] = vy;
    }
}

void solveCurrentsAround(Field& f, const std::vector<float>& baseVx, const std::vector<float>& baseVy, const CurrentOptions& o,
                         const std::vector<float>* roughness) {
    const size_t n = f.size();
    if (f.solid.size() != n) {
        f.solid.assign(n, 0);
    }
    // Nothing stands in the water: the current is the base, and there is nothing to solve.
    bool any = baseVx.size() != n || baseVy.size() != n || f.depth.size() != n;
    for (size_t i = 0; i < n && !any; ++i) {
        any = f.solid[i] != 0 && f.depth[i] > 0.0f;
    }
    Field open = f;
    std::fill(open.solid.begin(), open.solid.end(), static_cast<uint8_t>(0));
    if (any) {
        solveCurrents(open, baseVx, baseVy, o, roughness);
        solveCurrents(f, baseVx, baseVy, o, roughness);
    } else {
        f.vx.assign(n, 0.0f);
        f.vy.assign(n, 0.0f);
        open.vx = f.vx;
        open.vy = f.vy;
    }
    if (baseVx.size() != n || baseVy.size() != n) {
        return;
    }
    const float maxSq = o.maxSpeed * o.maxSpeed;
    for (size_t i = 0; i < n; ++i) {
        if (f.solid[i] != 0 || f.depth[i] <= 0.0f) {
            f.vx[i] = 0.0f;
            f.vy[i] = 0.0f;
            continue;
        }
        float vx = baseVx[i] + (f.vx[i] - open.vx[i]);
        float vy = baseVy[i] + (f.vy[i] - open.vy[i]);
        const float sq = vx * vx + vy * vy;
        if (sq > maxSq) {
            const float sc = o.maxSpeed / std::sqrt(sq);
            vx *= sc;
            vy *= sc;
        }
        f.vx[i] = vx;
        f.vy[i] = vy;
    }
}

// ---------------------------------------------------------------------------------------------------------------------
// 2. Relief

void surfaceRelief(const Field& f, Relief& out, const ReliefOptions& o) {
    const size_t n = f.size();
    out.height.assign(n, 0.0f);
    out.churn.assign(n, 0.0f);
    if (f.vx.size() != n || f.vy.size() != n) {
        return;
    }
    for (int y = 0; y < f.ny; ++y) {
        for (int x = 0; x < f.nx; ++x) {
            if (!f.wet(x, y)) {
                continue;
            }
            const size_t i = f.at(x, y);
            const float speed = std::sqrt(f.vx[i] * f.vx[i] + f.vy[i] * f.vy[i]);
            // The oncoming water: the fastest cell round this one (in front of or behind an obstacle the water itself is
            // slack, but the bow wave and the lee dip are made by the stream going past).
            float ref = speed;
            float ux = 0.0f, uy = 0.0f;
            for (int dy = -1; dy <= 1; ++dy) {
                for (int dx = -1; dx <= 1; ++dx) {
                    if (!f.wet(x + dx, y + dy)) {
                        continue;
                    }
                    const size_t k = f.at(x + dx, y + dy);
                    const float sp = std::sqrt(f.vx[k] * f.vx[k] + f.vy[k] * f.vy[k]);
                    if (sp >= ref && sp > 1e-3f) {
                        ref = sp;
                        ux = f.vx[k] / sp;
                        uy = f.vy[k] / sp;
                    }
                }
            }
            if (ref < 1e-3f) {
                continue;
            }
            const float h = std::max(f.depth[i], 0.05f);
            const float head = ref * ref / (2.0f * kGravity);  // stagnation head of the stream going past, metres
            const float froude2 = speed * speed / (kGravity * h);
            // Look one and two cells down the current for something in the way (a bow wave) and up to three cells up it
            // for something the water has just passed (its lee).
            const auto blockedAt = [&](float steps) {
                const int cx = static_cast<int>(std::floor(static_cast<float>(x) + 0.5f + ux * steps));
                const int cy = static_cast<int>(std::floor(static_cast<float>(y) + 0.5f + uy * steps));
                return riverKitBlocked(f, cx, cy);
            };
            float bow = blockedAt(1.0f) ? 1.0f : (blockedAt(2.0f) ? 0.5f : 0.0f);
            float lee = blockedAt(-1.0f) ? 1.0f : (blockedAt(-2.0f) ? 0.6f : (blockedAt(-3.0f) ? 0.3f : 0.0f));
            const float strong = std::min(1.0f, ref);
            float rise = bow * std::min(o.maxRise, o.bowScale * head) - lee * std::min(o.maxDip, o.leeScale * head);
            // Standing waves over fast shallow water: fixed in place, crests across the current, wavelength 2 pi U^2 / g
            // (a gravity wave that travels upstream as fast as the water runs down), Sierra's height min(.245, .18 Fr^2,
            // .35 h), only once the Froude number is up.
            const float lambda = std::max(o.minWavelength * f.cell, kRiverKitTau * speed * speed / kGravity);
            const float along = (static_cast<float>(x) + 0.5f) * f.cell * ux + (static_cast<float>(y) + 0.5f) * f.cell * uy;
            const float standing = o.standingScale * std::min({0.245f, 0.18f * froude2, 0.35f * h}) *
                                   riverKitSmooth(0.08f, 0.5f, froude2);
            rise += standing * std::cos(kRiverKitTau * along / lambda);
            out.height[i] = riverKitClamp(rise, -o.maxDip, o.maxRise);
            // Sierra's turbulence: Froude-number boils plus wake and bow roughness.
            const float boil = std::min(1.0f, 0.36f * froude2);
            const float rough = 0.016f + (0.58f * lee + 0.48f * bow) * strong;
            out.churn[i] = std::min(1.0f, 0.39f * boil + rough);
        }
    }
}

// ---------------------------------------------------------------------------------------------------------------------
// 3. Shedding

void Shedding::build(const Field& f) {
    obstacles_.clear();
    const size_t n = f.size();
    if (n == 0 || f.vx.size() != n) {
        return;
    }
    std::vector<uint8_t> seen(n, 0);
    std::vector<int> stack, cells;
    for (int y0 = 0; y0 < f.ny; ++y0) {
        for (int x0 = 0; x0 < f.nx; ++x0) {
            const size_t i0 = f.at(x0, y0);
            if (seen[i0] || f.wet(x0, y0)) {
                continue;
            }
            // One island of dry or solid cells.
            cells.clear();
            stack.assign(1, static_cast<int>(i0));
            seen[i0] = 1;
            bool edge = false;
            bool big = false;
            while (!stack.empty()) {
                const int c = stack.back();
                stack.pop_back();
                if (!big) {
                    cells.push_back(c);
                }
                big = big || static_cast<int>(cells.size()) > maxCells;
                const int cx = c % f.nx;
                const int cy = c / f.nx;
                for (int k = 0; k < 4; ++k) {
                    const int ax = cx + kRiverKitDx[k];
                    const int ay = cy + kRiverKitDy[k];
                    if (!f.inside(ax, ay)) {
                        edge = true;
                        continue;
                    }
                    const size_t a = f.at(ax, ay);
                    if (!seen[a] && !f.wet(ax, ay)) {
                        seen[a] = 1;
                        stack.push_back(static_cast<int>(a));
                    }
                }
            }
            if (edge || big) {
                continue;  // a bank or a big island: the shore, not something the river flows round
            }
            // The water round it, two cells out (slack in front and behind, jets beside): its mean is the oncoming flow.
            float mx = 0.0f, my = 0.0f, cxs = 0.0f, cys = 0.0f;
            int around = 0;
            int bx0 = f.nx, by0 = f.ny, bx1 = -1, by1 = -1;
            for (const int c : cells) {
                const int cx = c % f.nx;
                const int cy = c / f.nx;
                cxs += (static_cast<float>(cx) + 0.5f) * f.cell;
                cys += (static_cast<float>(cy) + 0.5f) * f.cell;
                bx0 = std::min(bx0, cx);
                by0 = std::min(by0, cy);
                bx1 = std::max(bx1, cx);
                by1 = std::max(by1, cy);
            }
            for (int ay = by0 - 2; ay <= by1 + 2; ++ay) {
                for (int ax = bx0 - 2; ax <= bx1 + 2; ++ax) {
                    if (f.wet(ax, ay)) {
                        const size_t a = f.at(ax, ay);
                        mx += f.vx[a];
                        my += f.vy[a];
                        ++around;
                    }
                }
            }
            if (around == 0) {
                continue;
            }
            mx /= static_cast<float>(around);
            my /= static_cast<float>(around);
            const float speed = std::sqrt(mx * mx + my * my);
            if (speed < minSpeed) {
                continue;
            }
            Obstacle ob;
            ob.x = cxs / static_cast<float>(cells.size());
            ob.y = cys / static_cast<float>(cells.size());
            ob.ux = mx / speed;
            ob.uy = my / speed;
            ob.speed = speed;
            float lo = 1e30f, hi = -1e30f;
            for (const int c : cells) {
                const float px = (static_cast<float>(c % f.nx) + 0.5f) * f.cell;
                const float py = (static_cast<float>(c / f.nx) + 0.5f) * f.cell;
                const float across = -(px - ob.x) * ob.uy + (py - ob.y) * ob.ux;
                lo = std::min(lo, across);
                hi = std::max(hi, across);
            }
            ob.diameter = hi - lo + f.cell;
            // Different obstacles start out of step (a fixed spread, so the result is repeatable).
            ob.phase = static_cast<double>(obstacles_.size()) * 0.618;
            obstacles_.push_back(ob);
        }
    }
}

void Shedding::advance(float dt) {
    for (Obstacle& ob : obstacles_) {
        const double perSecond = 2.0 * static_cast<double>(strouhal * ob.speed / ob.diameter);  // two swirls a period
        ob.phase += perSecond * static_cast<double>(dt);
        if (ob.phase > 1e6) {
            ob.phase -= 2e5;  // stays even, so the sides keep alternating
        }
    }
}

void Shedding::swirls(std::vector<Swirl>& out) const {
    out.clear();
    for (const Obstacle& ob : obstacles_) {
        const double perSecond = 2.0 * static_cast<double>(strouhal * ob.speed / ob.diameter);
        const float maxDist = lifeDiameters * ob.diameter;
        const long long newest = static_cast<long long>(std::floor(ob.phase));
        for (long long k = newest; k >= 0 && newest - k < 16; --k) {
            const float age = static_cast<float>((ob.phase - static_cast<double>(k)) / perSecond);
            const float dist = 0.5f * ob.diameter + carry * ob.speed * age;
            if (dist > maxDist) {
                break;
            }
            const int side = (k & 1) ? -1 : 1;
            const float offset = static_cast<float>(side) * (0.25f * ob.diameter + 0.04f * dist);
            Swirl s;
            s.x = ob.x + ob.ux * dist - ob.uy * offset;
            s.y = ob.y + ob.uy * dist + ob.ux * offset;
            s.radius = 0.3f * ob.diameter * (1.0f + 0.12f * dist / ob.diameter);
            s.strength = (1.0f - dist / maxDist) * std::min(1.0f, age * 4.0f) * std::min(1.0f, ob.speed);
            s.spin = -side;
            out.push_back(s);
        }
    }
}

void Shedding::velocityAt(float x, float y, float& dvx, float& dvy) const {
    dvx = 0.0f;
    dvy = 0.0f;
    std::vector<Swirl> list;
    swirls(list);
    for (const Swirl& s : list) {
        const float dx = x - s.x;
        const float dy = y - s.y;
        const float r2 = dx * dx + dy * dy;
        const float core = s.radius * s.radius;
        if (r2 > 16.0f * core) {
            continue;
        }
        // A Rankine-like swirl whose edge runs at about half the current.
        const float spinRate = 0.5f * s.strength * s.radius / (r2 + core) * static_cast<float>(s.spin);
        dvx += -dy * spinRate;
        dvy += dx * spinRate;
    }
}

// ---------------------------------------------------------------------------------------------------------------------
// 4. Ripples

void Ripples::reset(const Field& f) {
    const size_t n = f.size();
    height_.assign(n, 0.0f);
    rate_.assign(n, 0.0f);
    tempHeight_.assign(n, 0.0f);
    tempRate_.assign(n, 0.0f);
    clock_ = 0.0f;
    first_ = f.ny;
    last_ = -1;
}

bool Ripples::disturb(const Field& f, float x0, float y0, float strength, float radius) {
    if (height_.size() != f.size() || !f.wet(static_cast<int>(std::floor(x0 / f.cell)), static_cast<int>(std::floor(y0 / f.cell)))) {
        return false;
    }
    const float r = std::max(radius, 0.65f * f.cell);
    const int lo = std::max(0, static_cast<int>(std::floor((y0 - 3.0f * r) / f.cell)));
    const int hi = std::min(f.ny - 1, static_cast<int>(std::floor((y0 + 3.0f * r) / f.cell)));
    const int xl = std::max(0, static_cast<int>(std::floor((x0 - 3.0f * r) / f.cell)));
    const int xh = std::min(f.nx - 1, static_cast<int>(std::floor((x0 + 3.0f * r) / f.cell)));
    float mass = 0.0f, volume = 0.0f;
    for (int y = lo; y <= hi; ++y) {
        for (int x = xl; x <= xh; ++x) {
            const size_t k = f.at(x, y);
            const float dx = ((static_cast<float>(x) + 0.5f) * f.cell - x0) / r;
            const float dy = ((static_cast<float>(y) + 0.5f) * f.cell - y0) / r;
            const float d2 = dx * dx + dy * dy;
            const float w = d2 < 9.0f && f.wet(x, y) ? std::exp(-0.5f * d2) * riverKitSmooth(0.02f, 0.35f, f.depth[k]) : 0.0f;
            tempHeight_[k] = w;
            tempRate_[k] = w * (1.0f - 0.5f * d2);
            mass += w;
            volume += tempRate_[k];
        }
    }
    if (mass < 1e-6f) {
        return false;
    }
    // A Mexican hat: the dip and its rim hold the same water, so a splash never raises the river.
    for (int y = lo; y <= hi; ++y) {
        for (int x = xl; x <= xh; ++x) {
            const size_t k = f.at(x, y);
            const float eta = strength * (tempRate_[k] - tempHeight_[k] * volume / mass);
            height_[k] = riverKitClamp(height_[k] + eta, -maxHeight, maxHeight);
            tempHeight_[k] = tempRate_[k] = 0.0f;
        }
    }
    first_ = std::min(first_, lo);
    last_ = std::max(last_, hi);
    return true;
}

void Ripples::advance(const Field& f, float dt, const std::vector<float>* churn) {
    if (height_.size() != f.size() || first_ > last_ || dt <= 0.0f) {
        return;
    }
    const float step = 1.0f / stepHz;
    const bool hasCurrent = f.vx.size() == f.size();
    const bool hasChurn = churn && churn->size() == f.size();
    // Keep the wave speed under 0.6 of a cell a step (Sierra's Courant limit).
    const float limit = 0.6f * f.cell / step;
    const float maxDepth = limit * limit / kGravity;
    const auto depthOf = [&](int x, int y) { return f.wet(x, y) ? std::min(f.depth[f.at(x, y)], maxDepth) : 0.0f; };
    const float scale = 1.0f / (f.cell * f.cell);
    clock_ = std::min(clock_ + dt, 0.25f);
    while (clock_ + 1e-6f >= step && first_ <= last_) {
        clock_ -= step;
        const int lo = std::max(first_ - 2, 0);
        const int hi = std::min(last_ + 2, f.ny - 1);
        for (int y = lo; y <= hi; ++y) {
            for (int x = 0; x < f.nx; ++x) {
                const size_t k = f.at(x, y);
                const float a = depthOf(x, y);
                if (a < 0.02f) {
                    tempHeight_[k] = tempRate_[k] = 0.0f;
                    continue;
                }
                const float v = height_[k];
                float lap = 0.0f;
                const int nxs[4] = {x - 1, x + 1, x, x};
                const int nys[4] = {y, y, y - 1, y + 1};
                for (int s = 0; s < 4; ++s) {
                    const float b = depthOf(nxs[s], nys[s]);
                    if (b > 0.0f) {
                        lap += b * (height_[f.at(nxs[s], nys[s])] - v) / (a + b);  // harmonic face depth; banks closed
                    }
                }
                const float accel = 2.0f * kGravity * a * lap * scale;
                const float c = hasChurn ? (*churn)[k] : 0.0f;
                const float damp = 1.0f / (1.0f + step * (drag + churnDrag * c));
                tempRate_[k] = (rate_[k] + step * accel) * damp;
                tempHeight_[k] = v + step * tempRate_[k];
            }
        }
        // Carried by the current (semi-Lagrangian), only rows with waves.
        first_ = f.ny;
        last_ = -1;
        for (int y = lo; y <= hi; ++y) {
            bool any = false;
            for (int x = 0; x < f.nx; ++x) {
                const size_t k = f.at(x, y);
                float eta = tempHeight_[k];
                float vel = tempRate_[k];
                if (hasCurrent && depthOf(x, y) >= 0.02f) {
                    const float sxp = riverKitClamp(static_cast<float>(x) - f.vx[k] * step / f.cell, 0.0f, static_cast<float>(f.nx) - 1.000001f);
                    const float syp = riverKitClamp(static_cast<float>(y) - f.vy[k] * step / f.cell, static_cast<float>(lo),
                                                    static_cast<float>(hi) - 0.000001f);
                    const int ix = static_cast<int>(sxp);
                    const int iy = static_cast<int>(syp);
                    const int jx = std::min(ix + 1, f.nx - 1);
                    const int jy = std::min(iy + 1, hi);
                    const float u = sxp - static_cast<float>(ix);
                    const float w = syp - static_cast<float>(iy);
                    const size_t p00 = f.at(ix, iy), p10 = f.at(jx, iy), p01 = f.at(ix, jy), p11 = f.at(jx, jy);
                    const float A = (1 - u) * (1 - w), B = u * (1 - w), C = (1 - u) * w, D = u * w;
                    eta = A * tempHeight_[p00] + B * tempHeight_[p10] + C * tempHeight_[p01] + D * tempHeight_[p11];
                    vel = A * tempRate_[p00] + B * tempRate_[p10] + C * tempRate_[p01] + D * tempRate_[p11];
                }
                const bool live = depthOf(x, y) >= 0.02f && std::fabs(eta) + step * std::fabs(vel) > 1e-4f;
                height_[k] = live ? riverKitClamp(eta, -maxHeight, maxHeight) : 0.0f;
                rate_[k] = live ? riverKitClamp(vel, -5.0f, 5.0f) : 0.0f;
                any = any || live;
            }
            if (any) {
                first_ = std::min(first_, y);
                last_ = y;
            }
        }
    }
    if (first_ > last_) {
        clock_ = 0.0f;
    }
}

float Ripples::heightAt(float x, float y, const Field& f) const {
    if (height_.size() != f.size() || f.nx == 0 || f.ny == 0) {
        return 0.0f;
    }
    const float gx = riverKitClamp(x / f.cell - 0.5f, 0.0f, static_cast<float>(f.nx) - 1.000001f);
    const float gy = riverKitClamp(y / f.cell - 0.5f, 0.0f, static_cast<float>(f.ny) - 1.000001f);
    const int ix = static_cast<int>(gx);
    const int iy = static_cast<int>(gy);
    const int jx = std::min(ix + 1, f.nx - 1);
    const int jy = std::min(iy + 1, f.ny - 1);
    const float u = gx - static_cast<float>(ix);
    const float w = gy - static_cast<float>(iy);
    return (1 - u) * (1 - w) * height_[f.at(ix, iy)] + u * (1 - w) * height_[f.at(jx, iy)] + (1 - u) * w * height_[f.at(ix, jy)] +
           u * w * height_[f.at(jx, jy)];
}

// ---------------------------------------------------------------------------------------------------------------------
// 5. Hull ride

float DampedAxis::step(float position, float target, float dt) {
    if (dt <= 0.0f) {
        previous_ = target;
        velocity_ = 0.0f;
        return target;
    }
    // y'' + 2 d y' + w^2 (y - target) = 0 solved exactly for a target moving at a steady rate since the last call: the
    // particular solution follows the ramp 2 d / w^2 seconds behind, the rest decays freely.
    const float k = omega_ * omega_;
    const float d = std::min(damping_, 0.999f * omega_);
    const float fr = std::sqrt(k - d * d);
    const float rate = (target - previous_) / dt;
    const float lag = 2.0f * d * rate / k;
    const float q = position - previous_ + lag;
    const float v = velocity_ - rate;
    const float decay = std::exp(-d * dt);
    const float s = decay * std::sin(fr * dt) / fr;
    const float c = decay * std::cos(fr * dt);
    previous_ = target;
    velocity_ = rate + (c - d * s) * v - k * s * q;
    return target - lag + (c + d * s) * q + s * v;
}

HullRide::HullRide() : HullRide(9.5f, 6.7f, 9.1f, 6.4f, 7.25f, 5.45f) {}

HullRide::HullRide(float heaveOmega, float heaveDamping, float pitchOmega, float pitchDamping, float rollOmega, float rollDamping)
    : heave_(heaveOmega, heaveDamping), pitch_(pitchOmega, pitchDamping), roll_(rollOmega, rollDamping) {}

HullPose HullRide::update(const HullShape& hull, float x, float y, float yaw, float dt, Surface surface, void* user) {
    const float fx = std::cos(yaw);
    const float fy = std::sin(yaw);
    const float a = std::max(hull.halfLength, 0.05f);
    const float b = std::max(hull.quarter, 0.03f);
    const float r = std::max(hull.halfBeam, 0.03f);
    const auto at = [&](float along, float side) { return surface(user, x + fx * along - fy * side, y + fy * along + fx * side); };
    const float bow = at(a, 0.0f), stern = at(-a, 0.0f);
    const float fore = at(b, 0.0f), aft = at(-b, 0.0f);
    const float port = at(0.0f, r), starboard = at(0.0f, -r);
    const float mid = at(0.0f, 0.0f);
    const float mean = 0.24f * mid + 0.095f * (bow + stern) + 0.16f * (fore + aft) + 0.125f * (port + starboard);
    const float pitch = riverKitClamp(std::atan((bow - stern) * 0.354f / a + (fore - aft) * 0.143f / b), -0.19f, 0.19f);
    // A crest bears more of the weight while the trough unloads: height above the mean plane once its tilt is removed.
    const float high = std::max({bow - a * pitch, stern + a * pitch, fore - b * pitch, aft + b * pitch, mid});
    const float lift = mean + 0.39f * riverKitClamp(high - mean - 0.011f, 0.0f, 0.156f);
    const float roll = riverKitClamp(0.61f * std::atan((port - starboard) / (2.0f * r)), -0.2f, 0.2f);
    pose_.heave = heave_.step(pose_.heave, lift + hull.freeboard, dt);
    pose_.pitch = pitch_.step(pose_.pitch, pitch, dt);
    pose_.roll = roll_.step(pose_.roll, roll, dt);
    return pose_;
}

// ---------------------------------------------------------------------------------------------------------------------
// Wind chop

float windChop(float x, float y, float time, float windX, float windY) {
    const float wind = std::sqrt(windX * windX + windY * windY);
    if (wind < 0.05f) {
        return 0.0f;
    }
    const float base = std::atan2(windY, windX);
    constexpr float kTurn[3] = {-0.35f, 0.0f, 0.42f};
    constexpr float kLength[3] = {2.1f, 3.4f, 5.3f};
    constexpr float kShare[3] = {0.5f, 0.8f, 1.0f};
    // Short fetch chop grows with the wind and saturates (ours: about 2 cm at 5 m/s).
    const float amp = 0.004f * std::min(wind, 12.0f);
    float h = 0.0f;
    for (int i = 0; i < 3; ++i) {
        const float dir = base + kTurn[i];
        const float k = kRiverKitTau / kLength[i];
        const float omega = std::sqrt(kGravity * k);  // deep water
        const float a = amp * kShare[i];
        const float theta = k * (x * std::cos(dir) + y * std::sin(dir)) - omega * time + static_cast<float>(i) * 1.7f;
        h += a * std::cos(theta) + 0.5f * k * a * a * std::cos(2.0f * theta);  // Stokes: sharp crests, flat troughs
    }
    return h;
}

}  // namespace riverkit
