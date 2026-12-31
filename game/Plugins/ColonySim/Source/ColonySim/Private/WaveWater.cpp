// The water of a crushing wave: docs/design/abilities.md "Crushing wave".
#include "ColonySim/WaveWater.h"

namespace colony::wave {

namespace {

constexpr float kWaveFastest = 24.0f;  // metres a second
constexpr float kWaveCourant = 0.4f;
constexpr float kWaveRough = 0.012f;   // drag of the ground
constexpr float kWaveFeeds = 2.5f;      // how fast it gives back what the hump has lost, a second
constexpr float kWaveGrip = 7.0f;      // how fast the drive brings the water to its speed, a second

constexpr float kWavePiles = 1.35f;    // times its height it piles up before something that stops it...
constexpr float kWaveSprays = 14.0f;    // ...and how fast what is above that goes off as spray, a second

struct WaveFlux {
    float mass = 0.0f, along = 0.0f, side = 0.0f;
};

// HLL: what crosses a face between two states, (depth, speed across the face, speed along it).
WaveFlux waveHll(float hl, float ul, float vl, float hr, float ur, float vr) {
    WaveFlux f;
    if (hl <= kDry && hr <= kDry) {
        return f;
    }
    const float cl = std::sqrt(kG * hl), cr = std::sqrt(kG * hr);
    // Into the dry the edge runs at twice the speed of a ripple.
    const float sl = hl > kDry ? (hr > kDry ? std::min(ul - cl, ur - cr) : ul - cl) : ur - 2.0f * cr;
    const float sr = hr > kDry ? (hl > kDry ? std::max(ul + cl, ur + cr) : ur + cr) : ul + 2.0f * cl;
    const float ml = hl * ul, mr = hr * ur;
    const float pl = ml * ul + 0.5f * kG * hl * hl, pr = mr * ur + 0.5f * kG * hr * hr;
    if (sl >= 0.0f) {
        f.mass = ml;
        f.along = pl;
    } else if (sr <= 0.0f) {
        f.mass = mr;
        f.along = pr;
    } else {
        const float d = 1.0f / std::max(1.0e-6f, sr - sl);
        f.mass = (sr * ml - sl * mr + sl * sr * (hr - hl)) * d;
        f.along = (sr * pl - sl * pr + sl * sr * (mr - ml)) * d;
    }
    f.side = f.mass >= 0.0f ? f.mass * vl : f.mass * vr;
    return f;
}

float waveMinmod(float a, float b) { return a * b <= 0.0f ? 0.0f : (std::fabs(a) < std::fabs(b) ? a : b); }

}  // namespace

Pace paceAt(const Shape& s, float seconds) {
    Pace p;
    const float t = std::max(0.0f, seconds);
    p.risen = smooth(t / s.rise);
    // It rolls while it rises and is at its full speed 0.35 s after it stands.
    const float from = 0.35f * s.rise, takes = 0.65f * s.rise + 0.35f;
    const float k = std::clamp((t - from) / takes, 0.0f, 1.0f);
    p.speed = s.speed * smooth(k);
    p.at = s.speed * takes * (k * k * k - 0.5f * k * k * k * k) + s.speed * std::max(0.0f, t - from - takes);
    p.hold = 1.0f - smooth((p.at - 0.6f * s.reach) / (0.4f * s.reach));
    return p;
}

Drive driveAt(const Shape& s, float fromX, float fromY, float dx, float dy, float seconds) {
    Drive d;
    d.pace = paceAt(s, seconds);
    d.dx = dx;
    d.dy = dy;
    d.x = fromX + dx * (s.ahead + d.pace.at);
    d.y = fromY + dy * (s.ahead + d.pace.at);
    // First it only runs out; then the ground drinks it, and in the end the last of it quickly.
    const float runs = s.rise + 1.2f * s.reach / std::max(1.0f, s.speed);
    const float drinks = smooth((seconds - runs) / 3.0f), last = smooth((seconds - 0.7f * s.life) / (0.28f * s.life));
    d.drain = 0.0012f * drinks + 0.02f * last;
    d.share = 0.05f * drinks + 0.5f * last;
    return d;
}

void Field::clear(float cornerX, float cornerY) {
    x0 = cornerX;
    y0 = cornerY;
    const size_t n = static_cast<size_t>(kCells);
    for (std::vector<float>* v : {&h, &mx, &my, &bed, &foam}) {
        v->assign(n, 0.0f);
    }
    ground.assign(n, Open);
    source.assign(n, 1);
}

bool Field::cellAt(float x, float y, int& ix, int& iy) const {
    ix = static_cast<int>(std::floor((x - x0) / kCell));
    iy = static_cast<int>(std::floor((y - y0) / kCell));
    return ix >= 0 && iy >= 0 && ix < kSide && iy < kSide;
}

bool Field::sample(float x, float y, float& depth, float& vx, float& vy) const {
    int ix = 0, iy = 0;
    depth = vx = vy = 0.0f;
    if (!ready() || !cellAt(x, y, ix, iy)) {
        return false;
    }
    const size_t i = at(ix, iy);
    depth = h[i];
    if (depth <= kDry) {
        return false;
    }
    vx = mx[i] / depth;
    vy = my[i] / depth;
    return true;
}

double Field::volume() const {
    double sum = 0.0;
    for (const float d : h) {
        sum += static_cast<double>(d);
    }
    return sum * static_cast<double>(kCell * kCell);
}

bool Field::wetBox(int& ix0, int& iy0, int& ix1, int& iy1) const {
    ix0 = iy0 = kSide;
    ix1 = iy1 = -1;
    for (int iy = 0; iy < kSide; ++iy) {
        for (int ix = 0; ix < kSide; ++ix) {
            if (h[at(ix, iy)] > 0.0f) {
                ix0 = std::min(ix0, ix);
                ix1 = std::max(ix1, ix);
                iy0 = std::min(iy0, iy);
                iy1 = std::max(iy1, iy);
            }
        }
    }
    if (ix1 < 0) {
        return false;
    }
    ix0 = std::max(0, ix0 - 1);
    iy0 = std::max(0, iy0 - 1);
    ix1 = std::min(kSide - 1, ix1 + 1);
    iy1 = std::min(kSide - 1, iy1 + 1);
    return true;
}

void Field::flow(const Shape& s, const Drive& drive, float dt, int ix0, int iy0, int ix1, int iy1) {
    static thread_local std::vector<float> dh, dx, dy, vx, vy;
    const size_t all = static_cast<size_t>(kCells);
    for (std::vector<float>* v : {&dh, &dx, &dy, &vx, &vy}) {
        v->assign(all, 0.0f);
    }
    for (int iy = iy0; iy <= iy1; ++iy) {
        for (int ix = ix0; ix <= ix1; ++ix) {
            const size_t i = at(ix, iy);
            if (h[i] > kDry) {
                vx[i] = mx[i] / h[i];
                vy[i] = my[i] / h[i];
            }
        }
    }
    const float k = dt / kCell;
    // One row or column: each cell's water leans the way its neighbours' does (minmod), so the crest stays sharp on its way.
    struct Lean {
        float h0 = 0.0f, h1 = 0.0f, b0 = 0.0f, b1 = 0.0f, n0 = 0.0f, n1 = 0.0f, s0 = 0.0f, s1 = 0.0f;
        bool in = false;
    };
    const auto row = [&](int first, int last, int stride, size_t start, const std::vector<float>& vn, const std::vector<float>& vs, std::vector<float>& dn,
                         std::vector<float>& ds) {
        const auto index = [&](int n) { return start + static_cast<size_t>(n) * static_cast<size_t>(stride); };
        const auto in = [&](int n) { return n >= 0 && n < kSide && ground[index(n)] != Wall; };
        const auto lean = [&](int n) {
            Lean l;
            l.in = in(n);
            if (!l.in) {
                return l;
            }
            const size_t i = index(n);
            float sh = 0.0f, se = 0.0f, sn = 0.0f, ss = 0.0f;
            if (h[i] > kDry && in(n - 1) && in(n + 1)) {
                const size_t p = index(n - 1), q = index(n + 1);
                if (h[p] > kDry && h[q] > kDry) {
                    sh = waveMinmod(h[i] - h[p], h[q] - h[i]);
                    se = waveMinmod(h[i] + bed[i] - h[p] - bed[p], h[q] + bed[q] - h[i] - bed[i]);
                    sn = waveMinmod(vn[i] - vn[p], vn[q] - vn[i]);
                    ss = waveMinmod(vs[i] - vs[p], vs[q] - vs[i]);
                }
            }
            l.h0 = h[i] - 0.5f * sh;
            l.h1 = h[i] + 0.5f * sh;
            l.b0 = h[i] + bed[i] - 0.5f * se - l.h0;
            l.b1 = h[i] + bed[i] + 0.5f * se - l.h1;
            l.n0 = vn[i] - 0.5f * sn;
            l.n1 = vn[i] + 0.5f * sn;
            l.s0 = vs[i] - 0.5f * ss;
            l.s1 = vs[i] + 0.5f * ss;
            return l;
        };
        Lean before = lean(first - 1);
        for (int n = first; n <= last + 1; ++n) {
            const Lean here = lean(n);
            const bool offA = n - 1 < 0, offB = n >= kSide;
            if (before.in || here.in) {
                float hl = before.h1, ul = before.n1, vl = before.s1, bl = before.b1;
                float hr = here.h0, ur = here.n0, vr = here.s0, br = here.b0;
                if (!before.in) {
                    hl = hr, vl = vr, bl = br;
                    ul = offA ? ur : -ur;  // a wall: as much comes back as goes
                } else if (!here.in) {
                    hr = hl, vr = vl, br = bl;
                    ur = offB ? ul : -ul;
                }
                if (hl > kDry || hr > kDry) {
                    const float stand = std::max(bl, br);
                    const float fl = std::max(0.0f, hl + bl - stand), fr = std::max(0.0f, hr + br - stand);
                    const WaveFlux f = waveHll(fl, ul, vl, fr, ur, vr);
                    if (before.in) {
                        const size_t i = index(n - 1);
                        dh[i] -= k * f.mass;
                        dn[i] -= k * (f.along + 0.5f * kG * (hl * hl - fl * fl));
                        ds[i] -= k * f.side;
                    }
                    if (here.in) {
                        const size_t i = index(n);
                        dh[i] += k * f.mass;
                        dn[i] += k * (f.along + 0.5f * kG * (hr * hr - fr * fr));
                        ds[i] += k * f.side;
                    }
                }
            }
            if (here.in && n < kSide) {
                dn[index(n)] += k * 0.5f * kG * (here.h0 + here.h1) * (here.b0 - here.b1);  // the ground's slope within the cell
            }
            before = here;
        }
    };
    for (int iy = iy0; iy <= iy1; ++iy) {
        row(ix0, ix1, 1, at(0, iy), vx, vy, dx, dy);
    }
    for (int ix = ix0; ix <= ix1; ++ix) {
        row(iy0, iy1, kSide, at(ix, 0), vy, vx, dy, dx);
    }
    const float hold = drive.pace.hold;
    const float high = s.high * drive.pace.risen;
    for (int iy = iy0; iy <= iy1; ++iy) {
        for (int ix = ix0; ix <= ix1; ++ix) {
            const size_t i = at(ix, iy);
            float d = h[i] + dh[i];
            if (!(d > 0.0f) || ground[i] == Wall || ground[i] == Away) {
                h[i] = mx[i] = my[i] = 0.0f;
                continue;
            }
            float px = mx[i] + dx[i], py = my[i] + dy[i];
            if (hold > 0.0f) {
                // The hump's own slope and the ground's are borne for it, and its water is brought to its speed.
                const float ox = middleX(ix) - drive.x, oy = middleY(iy) - drive.y;
                const float along = ox * drive.dx + oy * drive.dy, across = ox * -drive.dy + oy * drive.dx;
                const float here = hump(s, along, across);
                if (here > 0.0f && d < 1.7f * s.high) {  // piled up against something it is let go
                    const float e = 0.25f;
                    const float ga = high * (hump(s, along + e, across) - hump(s, along - e, across)) / (2.0f * e);
                    const float gc = high * (hump(s, along, across + e) - hump(s, along, across - e)) / (2.0f * e);
                    const float bears = hold * std::min(1.0f, 1.4f * d / std::max(0.05f, high * here)) * dt * kG * d;
                    px += bears * (ga * drive.dx - gc * drive.dy);
                    py += bears * (ga * drive.dy + gc * drive.dx);
                    const float grips = hold * std::min(1.0f, 4.0f * here) * std::min(1.0f, kWaveGrip * dt);
                    px += (d * drive.pace.speed * drive.dx - px) * grips;
                    py += (d * drive.pace.speed * drive.dy - py) * grips;
                    // What it loses on the way magic gives it back, where it still stands.
                    const float wants = high * here;
                    if (d < wants && d > 0.4f * wants) {
                        const float more = (wants - d) * hold * std::min(1.0f, kWaveFeeds * dt);
                        d += more;
                        px += more * drive.pace.speed * drive.dx;
                        py += more * drive.pace.speed * drive.dy;
                    }
                }
            }
            // Piled up higher than any surf stands, it goes off as spray.
            if (const float most = kWavePiles * s.high; d > most) {
                const float stays = (most + (d - most) * std::max(0.0f, 1.0f - kWaveSprays * dt)) / d;
                d *= stays;
                px *= stays;
                py *= stays;
            }
            if (d <= kDry) {
                px = py = 0.0f;
            } else {
                const float v = std::sqrt(px * px + py * py) / d;
                float keep = 1.0f / (1.0f + dt * kWaveRough * v / std::max(0.02f, d));
                keep = v * keep > kWaveFastest ? kWaveFastest / v : keep;
                px *= keep;
                py *= keep;
            }
            const float gone = (drive.drain + drive.share * d + (ground[i] == Water ? 1.5f * d : 0.0f)) * dt;
            const float left = std::max(0.0f, d - gone);
            const float part = left / d;
            h[i] = left;
            mx[i] = px * part;
            my[i] = py * part;
        }
    }
}

void Field::step(const Shape& s, const Drive& drive, float dt) {
    if (!ready()) {
        return;
    }
    // It wells up where nothing keeps it out.
    if (drive.pace.risen > 0.0f && drive.pace.risen < 1.0f) {
        for (int iy = 0; iy < kSide; ++iy) {
            for (int ix = 0; ix < kSide; ++ix) {
                const size_t i = at(ix, iy);
                if (source[i] == 0 || ground[i] == Wall || ground[i] == Away) {
                    continue;
                }
                const float ox = middleX(ix) - drive.x, oy = middleY(iy) - drive.y;
                const float wants = s.high * drive.pace.risen * hump(s, ox * drive.dx + oy * drive.dy, ox * -drive.dy + oy * drive.dx);
                if (wants > h[i]) {
                    const float more = wants - h[i];
                    h[i] = wants;
                    mx[i] += more * drive.pace.speed * drive.dx;
                    my[i] += more * drive.pace.speed * drive.dy;
                }
            }
        }
    }
    int ix0 = 0, iy0 = 0, ix1 = 0, iy1 = 0;
    float left = dt;
    for (int turn = 0; turn < 12 && left > 1.0e-6f && wetBox(ix0, iy0, ix1, iy1); ++turn) {
        float fastest = 0.5f;
        for (int iy = iy0; iy <= iy1; ++iy) {
            for (int ix = ix0; ix <= ix1; ++ix) {
                const size_t i = at(ix, iy);
                if (h[i] > kDry) {
                    const float c = std::sqrt(kG * h[i]);
                    fastest = std::max(fastest, (std::fabs(mx[i]) + std::fabs(my[i])) / h[i] + c);
                }
            }
        }
        const float take = std::min(left, kWaveCourant * kCell / fastest);
        flow(s, drive, take, ix0, iy0, ix1, iy1);
        left -= take;
    }
    // Foam: where the water runs together or stands steep against its own way; it drifts with the water and dies away.
    static thread_local std::vector<float> was;
    was = foam;
    if (!wetBox(ix0, iy0, ix1, iy1)) {
        foam.assign(foam.size(), 0.0f);
        return;
    }
    const auto wetAt = [&](int ix, int iy) { return ix >= 0 && iy >= 0 && ix < kSide && iy < kSide && h[at(ix, iy)] > kDry; };
    const auto speed = [&](const std::vector<float>& m, int ix, int iy) { return m[at(ix, iy)] / h[at(ix, iy)]; };
    for (int iy = 0; iy < kSide; ++iy) {
        for (int ix = 0; ix < kSide; ++ix) {
            const size_t i = at(ix, iy);
            if (h[i] <= kDry) {
                foam[i] = std::max(0.0f, was[i] - 0.8f * dt);
                continue;
            }
            const float vx = mx[i] / h[i], vy = my[i] / h[i];
            const float fx = std::clamp(static_cast<float>(ix) - vx * dt / kCell, 0.0f, static_cast<float>(kSide - 1) - 0.001f);
            const float fy = std::clamp(static_cast<float>(iy) - vy * dt / kCell, 0.0f, static_cast<float>(kSide - 1) - 0.001f);
            const int jx = static_cast<int>(fx), jy = static_cast<int>(fy);
            const float tx = fx - static_cast<float>(jx), ty = fy - static_cast<float>(jy);
            const float old = (was[at(jx, jy)] * (1.0f - tx) + was[at(jx + 1, jy)] * tx) * (1.0f - ty) +
                              (was[at(jx, jy + 1)] * (1.0f - tx) + was[at(jx + 1, jy + 1)] * tx) * ty;
            float meets = 0.0f, falls = 0.0f;
            const float v = std::sqrt(vx * vx + vy * vy);
            if (wetAt(ix - 1, iy) && wetAt(ix + 1, iy) && wetAt(ix, iy - 1) && wetAt(ix, iy + 1)) {
                meets = -(speed(mx, ix + 1, iy) - speed(mx, ix - 1, iy) + speed(my, ix, iy + 1) - speed(my, ix, iy - 1)) / (2.0f * kCell);
                const float sx = (h[at(ix + 1, iy)] - h[at(ix - 1, iy)]) / (2.0f * kCell), sy = (h[at(ix, iy + 1)] - h[at(ix, iy - 1)]) / (2.0f * kCell);
                falls = v > 0.5f ? -(sx * vx + sy * vy) / v : 0.0f;
            }
            const float thin = v > 2.0f ? 1.0f - smooth(h[i] / 0.35f) : 0.0f;  // the torn edge
            const float makes = 0.5f * std::max(0.0f, meets - 1.0f) + 2.4f * std::max(0.0f, falls - 0.35f) * std::min(1.0f, v / 6.0f) + 0.4f * thin;
            foam[i] = std::clamp(old + dt * (makes - 0.55f * old), 0.0f, 1.0f);
        }
    }
}

}  // namespace colony::wave
