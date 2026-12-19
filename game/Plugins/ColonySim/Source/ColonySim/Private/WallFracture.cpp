// Holes and chunks knocked out of walls: the kits and the carving (WallFracture.h, docs/design/wall-holes.md).

#include "ColonySim/WallFracture.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <vector>

namespace colony {
namespace wallfx {

namespace {

// ---- Small vector sums ---------------------------------------------------------------------------------------------

V3 wfxAdd(const V3& a, const V3& b) { return V3{a.x + b.x, a.y + b.y, a.z + b.z}; }
V3 wfxSub(const V3& a, const V3& b) { return V3{a.x - b.x, a.y - b.y, a.z - b.z}; }
V3 wfxMul(const V3& a, float s) { return V3{a.x * s, a.y * s, a.z * s}; }
float wfxDot(const V3& a, const V3& b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
V3 wfxCross(const V3& a, const V3& b) { return V3{a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x}; }
float wfxLen(const V3& a) { return std::sqrt(wfxDot(a, a)); }
V3 wfxNorm(const V3& a) {
    const float l = wfxLen(a);
    return l > 1.0e-9f ? wfxMul(a, 1.0f / l) : V3{0.0f, 0.0f, 1.0f};
}
V3 wfxLerp(const V3& a, const V3& b, float t) { return wfxAdd(a, wfxMul(wfxSub(b, a), t)); }

// ---- Hashes and noise (all deterministic) -------------------------------------------------------------------------

uint32_t wfxMix(uint32_t h) {
    h ^= h >> 16;
    h *= 0x7feb352dU;
    h ^= h >> 15;
    h *= 0x846ca68bU;
    h ^= h >> 16;
    return h;
}

uint32_t wfxHash3(int x, int y, int z, uint32_t seed) {
    uint32_t h = seed * 0x9E3779B9U;
    h = wfxMix(h ^ static_cast<uint32_t>(x) * 0x85EBCA6BU);
    h = wfxMix(h ^ static_cast<uint32_t>(y) * 0xC2B2AE35U);
    h = wfxMix(h ^ static_cast<uint32_t>(z) * 0x27D4EB2FU);
    return h;
}

// -1 to 1.
float wfxUnitSigned(uint32_t h) { return static_cast<float>(h & 0xFFFFFFU) / static_cast<float>(0xFFFFFF) * 2.0f - 1.0f; }
float wfxUnit(uint32_t h) { return static_cast<float>(h & 0xFFFFFFU) / static_cast<float>(0xFFFFFF); }

// A small deterministic random stream.
struct WfxRand {
    uint32_t state;
    float next() {
        state = wfxMix(state + 0x6D2B79F5U);
        return wfxUnit(state);
    }
    float range(float lo, float hi) { return lo + (hi - lo) * next(); }
};

float wfxSmooth(float t) { return t * t * (3.0f - 2.0f * t); }

// Value noise, -1 to 1, smooth.
float wfxValueNoise(const V3& p, uint32_t seed) {
    const float fx = std::floor(p.x), fy = std::floor(p.y), fz = std::floor(p.z);
    const int ix = static_cast<int>(fx), iy = static_cast<int>(fy), iz = static_cast<int>(fz);
    const float tx = wfxSmooth(p.x - fx), ty = wfxSmooth(p.y - fy), tz = wfxSmooth(p.z - fz);
    float c[2][2][2];
    for (int dz = 0; dz < 2; ++dz) {
        for (int dy = 0; dy < 2; ++dy) {
            for (int dx = 0; dx < 2; ++dx) {
                c[dz][dy][dx] = wfxUnitSigned(wfxHash3(ix + dx, iy + dy, iz + dz, seed));
            }
        }
    }
    const auto lerp = [](float a, float b, float t) { return a + (b - a) * t; };
    const float x00 = lerp(c[0][0][0], c[0][0][1], tx), x10 = lerp(c[0][1][0], c[0][1][1], tx);
    const float x01 = lerp(c[1][0][0], c[1][0][1], tx), x11 = lerp(c[1][1][0], c[1][1][1], tx);
    return lerp(lerp(x00, x10, ty), lerp(x01, x11, ty), tz);
}

// Two octaves of vector noise, about -1 to 1 each way.
V3 wfxVectorNoise(const V3& p, uint32_t seed) {
    const V3 q = wfxMul(p, 2.13f);
    return V3{wfxValueNoise(p, seed) * 0.7f + wfxValueNoise(q, seed + 11U) * 0.3f,
              wfxValueNoise(p, seed + 1U) * 0.7f + wfxValueNoise(q, seed + 12U) * 0.3f,
              wfxValueNoise(p, seed + 2U) * 0.7f + wfxValueNoise(q, seed + 13U) * 0.3f};
}

// ---- Boxes ---------------------------------------------------------------------------------------------------------

// A box's three axes in the wall's frame.
void wfxAxes(const Box& b, V3& ax, V3& ay, V3& az) {
    const float c = std::cos(b.yaw), s = std::sin(b.yaw);
    ax = V3{c, s, 0.0f};
    ay = V3{-s, c, 0.0f};
    az = V3{0.0f, 0.0f, 1.0f};
}

V3 wfxToBox(const Box& b, const V3& p) {
    V3 ax, ay, az;
    wfxAxes(b, ax, ay, az);
    const V3 d = wfxSub(p, b.centre);
    return V3{wfxDot(d, ax), wfxDot(d, ay), wfxDot(d, az)};
}

V3 wfxFromBox(const Box& b, const V3& local) {
    V3 ax, ay, az;
    wfxAxes(b, ax, ay, az);
    return wfxAdd(b.centre, wfxAdd(wfxMul(ax, local.x), wfxAdd(wfxMul(ay, local.y), wfxMul(az, local.z))));
}

bool wfxInBox(const Box& b, const V3& p, float grow) {
    const V3 l = wfxToBox(b, p);
    return std::fabs(l.x) <= b.half.x + grow && std::fabs(l.y) <= b.half.y + grow && std::fabs(l.z) <= b.half.z + grow;
}

bool wfxStraight(const Box& b) { return std::fabs(b.yaw) < 1.0e-3f; }

// Boxes in line (same width and height, touching end to end) become one; a narrower box standing in a wider one starts
// on its top (the wall standing in its base course).
std::vector<Box> wfxJoin(std::vector<Box> boxes) {
    const float eps = 0.004f;
    bool joined = true;
    while (joined) {
        joined = false;
        for (std::size_t i = 0; i < boxes.size() && !joined; ++i) {
            for (std::size_t j = i + 1; j < boxes.size() && !joined; ++j) {
                Box& a = boxes[i];
                const Box& b = boxes[j];
                if (!wfxStraight(a) || !wfxStraight(b) || std::fabs(a.centre.z - b.centre.z) > eps || std::fabs(a.half.z - b.half.z) > eps) {
                    continue;
                }
                // Along x: same y span, touching in x.
                if (std::fabs(a.centre.y - b.centre.y) < eps && std::fabs(a.half.y - b.half.y) < eps &&
                    std::fabs(std::fabs(a.centre.x - b.centre.x) - (a.half.x + b.half.x)) < eps) {
                    const float lo = std::min(a.centre.x - a.half.x, b.centre.x - b.half.x);
                    const float hi = std::max(a.centre.x + a.half.x, b.centre.x + b.half.x);
                    a.centre.x = (lo + hi) * 0.5f;
                    a.half.x = (hi - lo) * 0.5f;
                    boxes.erase(boxes.begin() + static_cast<std::ptrdiff_t>(j));
                    joined = true;
                } else if (std::fabs(a.centre.x - b.centre.x) < eps && std::fabs(a.half.x - b.half.x) < eps &&
                           std::fabs(std::fabs(a.centre.y - b.centre.y) - (a.half.y + b.half.y)) < eps) {
                    const float lo = std::min(a.centre.y - a.half.y, b.centre.y - b.half.y);
                    const float hi = std::max(a.centre.y + a.half.y, b.centre.y + b.half.y);
                    a.centre.y = (lo + hi) * 0.5f;
                    a.half.y = (hi - lo) * 0.5f;
                    boxes.erase(boxes.begin() + static_cast<std::ptrdiff_t>(j));
                    joined = true;
                }
            }
        }
    }
    // A box whose foot stands inside a wider box: start it on that box's top.
    for (Box& a : boxes) {
        if (!wfxStraight(a)) {
            continue;
        }
        for (const Box& b : boxes) {
            if (&a == &b || !wfxStraight(b)) {
                continue;
            }
            const bool covers = b.centre.x - b.half.x <= a.centre.x - a.half.x + eps && b.centre.x + b.half.x >= a.centre.x + a.half.x - eps &&
                                b.centre.y - b.half.y <= a.centre.y - a.half.y + eps && b.centre.y + b.half.y >= a.centre.y + a.half.y - eps;
            const float aLo = a.centre.z - a.half.z, aHi = a.centre.z + a.half.z;
            const float bLo = b.centre.z - b.half.z, bHi = b.centre.z + b.half.z;
            const bool wider = b.half.x * b.half.y > a.half.x * a.half.y + 1.0e-4f;
            if (covers && wider && bLo <= aLo + eps && bHi > aLo + eps && bHi < aHi - eps) {
                a.centre.z = (bHi + aHi) * 0.5f;
                a.half.z = (aHi - bHi) * 0.5f;
            }
        }
    }
    return boxes;
}

// ---- Convex cells --------------------------------------------------------------------------------------------------

struct WfxPlane {
    V3 n;
    float d = 0.0f;  // inside: n . p <= d
};

struct WfxPoly {
    std::vector<V3> pts;  // counter-clockwise seen from outside
    V3 n;
    int tag = -1;  // < 0: a face of its sub-box; >= 0 a cut against another site
};

std::vector<WfxPoly> wfxBoxPolys(const Box& b) {
    V3 ax, ay, az;
    wfxAxes(b, ax, ay, az);
    const auto corner = [&](float sx, float sy, float sz) {
        return wfxFromBox(b, V3{sx * b.half.x, sy * b.half.y, sz * b.half.z});
    };
    std::vector<WfxPoly> out;
    const auto face = [&](V3 n, V3 a, V3 bb, V3 c, V3 d, int tag) {
        WfxPoly p;
        p.pts = {a, bb, c, d};
        p.n = n;
        p.tag = tag;
        out.push_back(p);
    };
    // Each face counter-clockwise seen from outside.
    face(ax, corner(1, -1, -1), corner(1, 1, -1), corner(1, 1, 1), corner(1, -1, 1), -1);
    face(wfxMul(ax, -1.0f), corner(-1, 1, -1), corner(-1, -1, -1), corner(-1, -1, 1), corner(-1, 1, 1), -2);
    face(ay, corner(1, 1, -1), corner(-1, 1, -1), corner(-1, 1, 1), corner(1, 1, 1), -3);
    face(wfxMul(ay, -1.0f), corner(-1, -1, -1), corner(1, -1, -1), corner(1, -1, 1), corner(-1, -1, 1), -4);
    face(az, corner(-1, -1, 1), corner(1, -1, 1), corner(1, 1, 1), corner(-1, 1, 1), -5);
    face(wfxMul(az, -1.0f), corner(-1, 1, -1), corner(1, 1, -1), corner(1, -1, -1), corner(-1, -1, -1), -6);
    return out;
}

std::vector<WfxPlane> wfxBoxPlanes(const Box& b) {
    V3 ax, ay, az;
    wfxAxes(b, ax, ay, az);
    std::vector<WfxPlane> planes;
    const V3 axes[3] = {ax, ay, az};
    const float halves[3] = {b.half.x, b.half.y, b.half.z};
    for (int k = 0; k < 3; ++k) {
        const float c = wfxDot(axes[k], b.centre);
        planes.push_back(WfxPlane{axes[k], c + halves[k]});
        planes.push_back(WfxPlane{wfxMul(axes[k], -1.0f), -c + halves[k]});
    }
    return planes;
}

// Cuts the convex cell to n . p <= d; the cut face gets `tag`. False if nothing is left.
bool wfxClip(std::vector<WfxPoly>& cell, const V3& n, float d, int tag) {
    const float eps = 1.0e-6f;
    std::vector<V3> capPts;
    std::vector<WfxPoly> kept;
    bool any = false;
    for (const WfxPoly& poly : cell) {
        WfxPoly out;
        out.n = poly.n;
        out.tag = poly.tag;
        const std::size_t m = poly.pts.size();
        for (std::size_t i = 0; i < m; ++i) {
            const V3& a = poly.pts[i];
            const V3& b = poly.pts[(i + 1) % m];
            const float da = wfxDot(n, a) - d;
            const float db = wfxDot(n, b) - d;
            if (da <= eps) {
                out.pts.push_back(a);
                if (std::fabs(da) <= eps) {
                    capPts.push_back(a);
                }
            }
            if ((da < -eps && db > eps) || (da > eps && db < -eps)) {
                const V3 x = wfxLerp(a, b, da / (da - db));
                out.pts.push_back(x);
                capPts.push_back(x);
            }
            if (da > eps) {
                any = true;
            }
        }
        if (out.pts.size() >= 3) {
            kept.push_back(out);
        }
    }
    if (!any) {
        return true;  // wholly inside: nothing cut
    }
    cell.swap(kept);
    if (cell.empty()) {
        return false;
    }
    // The cap: the points on the plane, in order round their middle.
    std::vector<V3> uniq;
    for (const V3& p : capPts) {
        bool seen = false;
        for (const V3& q : uniq) {
            if (wfxLen(wfxSub(p, q)) < 1.0e-5f) {
                seen = true;
                break;
            }
        }
        if (!seen) {
            uniq.push_back(p);
        }
    }
    if (uniq.size() >= 3) {
        V3 mid{};
        for (const V3& p : uniq) {
            mid = wfxAdd(mid, p);
        }
        mid = wfxMul(mid, 1.0f / static_cast<float>(uniq.size()));
        const V3 u = wfxNorm(wfxSub(uniq[0], mid));
        const V3 v = wfxCross(n, u);
        std::sort(uniq.begin(), uniq.end(), [&](const V3& a, const V3& b) {
            const V3 da = wfxSub(a, mid), db = wfxSub(b, mid);
            return std::atan2(wfxDot(da, v), wfxDot(da, u)) < std::atan2(wfxDot(db, v), wfxDot(db, u));
        });
        WfxPoly cap;
        cap.pts = uniq;
        cap.n = n;
        cap.tag = tag;
        cell.push_back(cap);
    }
    return cell.size() >= 4;
}

float wfxPolyArea(const WfxPoly& p, V3& centroid) {
    V3 sum{};
    float area = 0.0f;
    for (std::size_t i = 1; i + 1 < p.pts.size(); ++i) {
        const float a = wfxLen(wfxCross(wfxSub(p.pts[i], p.pts[0]), wfxSub(p.pts[i + 1], p.pts[0]))) * 0.5f;
        const V3 c = wfxMul(wfxAdd(p.pts[0], wfxAdd(p.pts[i], p.pts[i + 1])), 1.0f / 3.0f);
        sum = wfxAdd(sum, wfxMul(c, a));
        area += a;
    }
    centroid = area > 0.0f ? wfxMul(sum, 1.0f / area) : (p.pts.empty() ? V3{} : p.pts[0]);
    return area;
}

// ---- Sub-boxes: how each pattern is built --------------------------------------------------------------------------

struct WfxSub {
    Box box;
    std::vector<V3> sites;
    uint8_t role = 0;
    float amp = 0.02f;   // how far the jagging moves a point, m
    float freq = 14.0f;  // its noise's features per metre
    V3 grain{};          // the grain's way (wood), zero for none
    float stretch = 1.0f;
    float seg = 0.035f;  // the longest stretch of edge left straight
    int source = -1;     // makeKitLaid: the laid box
};

// Sites on a jittered grid filling the box, about `spacing` apart.
void wfxGridSites(WfxSub& sub, float spacing, float jitter, WfxRand& rnd, bool flatV) {
    const int nx = std::max(1, static_cast<int>(std::lround(sub.box.half.x * 2.0f / spacing)));
    const int ny = flatV ? 1 : std::max(1, static_cast<int>(std::lround(sub.box.half.y * 2.0f / spacing)));
    const int nz = std::max(1, static_cast<int>(std::lround(sub.box.half.z * 2.0f / spacing)));
    for (int k = 0; k < nz; ++k) {
        for (int j = 0; j < ny; ++j) {
            for (int i = 0; i < nx; ++i) {
                const float u = (-1.0f + (2.0f * static_cast<float>(i) + 1.0f) / static_cast<float>(nx)) * sub.box.half.x;
                const float v = (-1.0f + (2.0f * static_cast<float>(j) + 1.0f) / static_cast<float>(ny)) * sub.box.half.y;
                const float w = (-1.0f + (2.0f * static_cast<float>(k) + 1.0f) / static_cast<float>(nz)) * sub.box.half.z;
                const float jx = sub.box.half.x / static_cast<float>(nx) * jitter;
                const float jy = flatV ? 0.0f : sub.box.half.y / static_cast<float>(ny) * jitter;
                const float jz = sub.box.half.z / static_cast<float>(nz) * jitter;
                sub.sites.push_back(wfxFromBox(sub.box, V3{u + rnd.range(-jx, jx), v + rnd.range(-jy, jy), w + rnd.range(-jz, jz)}));
            }
        }
    }
}

// A box made from its own frame: centre and halves in the parent box's local axes.
Box wfxChild(const Box& parent, const V3& localCentre, const V3& half, bool swapUV) {
    Box b;
    b.centre = wfxFromBox(parent, localCentre);
    b.half = swapUV ? V3{half.y, half.x, half.z} : half;
    b.yaw = parent.yaw;
    return b;
}

// Lays one wall box out as the pattern builds it.
void wfxLayOut(const Box& box, Pattern pattern, uint32_t seed, std::vector<WfxSub>& out) {
    WfxRand rnd{wfxMix(seed ^ 0xB0A7U)};
    // Along: the longer way across the floor (the box's local x or y); v: through the wall.
    const bool alongX = box.half.x >= box.half.y;
    const float halfU = alongX ? box.half.x : box.half.y;
    const float halfV = alongX ? box.half.y : box.half.x;
    const float halfZ = box.half.z;
    const V3 uAxis = alongX ? V3{std::cos(box.yaw), std::sin(box.yaw), 0.0f} : V3{-std::sin(box.yaw), std::cos(box.yaw), 0.0f};
    // Where this box starts along the wall in the wall's frame, so courses line up across boxes.
    const float worldU = wfxDot(box.centre, uAxis);
    const auto local = [&](float u, float v, float z) { return alongX ? V3{u, v, z} : V3{v, u, z}; };
    const auto child = [&](float u, float v, float z, float hu, float hv, float hz) {
        return wfxChild(box, local(u, v, z), V3{hu, hv, hz}, !alongX);
    };
    const bool thin = halfZ < 0.2f;  // a base course or a cap: always solid

    if (pattern == Pattern::Masonry || (thin && pattern != Pattern::Concrete)) {
        const float course = thin ? halfZ * 2.0f : 0.25f;
        const int courses = std::max(1, static_cast<int>(std::lround(halfZ * 2.0f / course)));
        const float h = halfZ * 2.0f / static_cast<float>(courses);
        const int wythes = halfV * 2.0f >= 0.3f && !thin ? 2 : 1;
        const float blockLen = pattern == Pattern::Masonry ? 0.5f : 0.6f;
        for (int c = 0; c < courses; ++c) {
            for (int w = 0; w < wythes; ++w) {
                const float vLo = -halfV + 2.0f * halfV * static_cast<float>(w) / static_cast<float>(wythes);
                const float vHi = -halfV + 2.0f * halfV * static_cast<float>(w + 1) / static_cast<float>(wythes);
                // Running bond, the second wythe a quarter block off, aligned in the wall's frame.
                const float shift = ((c & 1) ? blockLen * 0.5f : 0.0f) + (w == 1 ? blockLen * 0.25f : 0.0f);
                const float start = std::floor((worldU - halfU - shift) / blockLen) * blockLen + shift - worldU;
                for (float u0 = start; u0 < halfU - 1.0e-4f; u0 += blockLen) {
                    float lo = std::max(u0, -halfU);
                    float hi = std::min(u0 + blockLen, halfU);
                    if (hi - lo < 0.06f) {
                        continue;  // a sliver: its neighbour takes it (below)
                    }
                    if (lo - (-halfU) < 0.06f && lo > -halfU) {
                        lo = -halfU;
                    }
                    if (halfU - hi < 0.06f && hi < halfU) {
                        hi = halfU;
                    }
                    WfxSub sub;
                    sub.box = child((lo + hi) * 0.5f, (vLo + vHi) * 0.5f, -halfZ + h * (static_cast<float>(c) + 0.5f), (hi - lo) * 0.5f,
                                    (vHi - vLo) * 0.5f, h * 0.5f);
                    sub.role = 0;
                    sub.amp = pattern == Pattern::Frame ? 0.012f : 0.02f;
                    sub.freq = 13.0f;
                    sub.seg = 0.035f;
                    const float vol = (hi - lo) * (vHi - vLo) * h;
                    const int n = std::clamp(static_cast<int>(std::lround(vol / 0.0075f)), 1, 4);
                    for (int s = 0; s < n; ++s) {
                        sub.sites.push_back(wfxFromBox(sub.box, V3{rnd.range(-0.7f, 0.7f) * sub.box.half.x, rnd.range(-0.6f, 0.6f) * sub.box.half.y,
                                                                    rnd.range(-0.6f, 0.6f) * sub.box.half.z}));
                    }
                    out.push_back(sub);
                }
            }
        }
        return;
    }
    if (pattern == Pattern::Concrete) {
        WfxSub sub;
        sub.box = box;
        sub.role = 0;
        sub.amp = 0.024f;
        sub.freq = 12.0f;
        sub.seg = 0.035f;
        wfxGridSites(sub, 0.2f, 0.7f, rnd, false);
        out.push_back(sub);
        return;
    }
    // Frame and sheet: skins on both faces and both ends over studs, hollow between.
    const bool wood = pattern == Pattern::Frame;
    const float skin = wood ? 0.03f : 0.02f;
    const float studW = wood ? 0.05f : 0.04f;
    const float studGap = wood ? 0.4f : 0.5f;
    for (int side = -1; side <= 1; side += 2) {
        const float v = static_cast<float>(side) * (halfV - skin * 0.5f);
        if (wood) {
            const int planks = std::max(1, static_cast<int>(std::lround(halfZ * 2.0f / 0.18f)));
            const float ph = halfZ * 2.0f / static_cast<float>(planks);
            for (int p = 0; p < planks; ++p) {
                WfxSub sub;
                sub.box = child(0.0f, v, -halfZ + ph * (static_cast<float>(p) + 0.5f), halfU, skin * 0.5f, ph * 0.5f);
                sub.role = 1;
                sub.amp = 0.01f;
                sub.freq = 18.0f;
                sub.grain = uAxis;
                sub.stretch = 7.0f;
                sub.seg = 0.025f;
                const int n = std::max(1, static_cast<int>(std::lround(halfU * 2.0f / 0.3f)));
                for (int s = 0; s < n; ++s) {
                    const float u = (-1.0f + (2.0f * static_cast<float>(s) + 1.0f) / static_cast<float>(n)) * halfU + rnd.range(-0.08f, 0.08f);
                    sub.sites.push_back(wfxFromBox(sub.box, alongX ? V3{u, 0.0f, rnd.range(-0.3f, 0.3f) * ph * 0.5f}
                                                                   : V3{0.0f, u, rnd.range(-0.3f, 0.3f) * ph * 0.5f}));
                }
                out.push_back(sub);
            }
        } else {
            WfxSub sub;
            sub.box = child(0.0f, v, 0.0f, halfU, skin * 0.5f, halfZ);
            sub.role = 1;
            sub.amp = 0.018f;
            sub.freq = 9.0f;
            sub.seg = 0.03f;
            const int nu = std::max(1, static_cast<int>(std::lround(halfU * 2.0f / 0.32f)));
            const int nz = std::max(1, static_cast<int>(std::lround(halfZ * 2.0f / 0.32f)));
            for (int k = 0; k < nz; ++k) {
                for (int i = 0; i < nu; ++i) {
                    const float u = (-1.0f + (2.0f * static_cast<float>(i) + 1.0f) / static_cast<float>(nu)) * halfU + rnd.range(-0.1f, 0.1f);
                    const float z = (-1.0f + (2.0f * static_cast<float>(k) + 1.0f) / static_cast<float>(nz)) * halfZ + rnd.range(-0.1f, 0.1f);
                    sub.sites.push_back(wfxFromBox(sub.box, alongX ? V3{u, 0.0f, z} : V3{0.0f, u, z}));
                }
            }
            out.push_back(sub);
        }
    }
    // The two ends, between the skins.
    const float inner = halfV - skin;
    for (int end = -1; end <= 1; end += 2) {
        WfxSub sub;
        sub.box = child(static_cast<float>(end) * (halfU - skin * 0.5f), 0.0f, 0.0f, skin * 0.5f, inner, halfZ);
        sub.role = 1;
        sub.amp = 0.01f;
        sub.freq = 14.0f;
        sub.seg = 0.03f;
        sub.grain = wood ? V3{0.0f, 0.0f, 1.0f} : V3{};
        sub.stretch = wood ? 5.0f : 1.0f;
        const int n = std::max(1, static_cast<int>(std::lround(halfZ * 2.0f / 0.4f)));
        for (int s = 0; s < n; ++s) {
            const float z = (-1.0f + (2.0f * static_cast<float>(s) + 1.0f) / static_cast<float>(n)) * halfZ;
            sub.sites.push_back(wfxFromBox(sub.box, V3{0.0f, 0.0f, z}));
        }
        out.push_back(sub);
    }
    // Studs across the cavity.
    const int studs = static_cast<int>(std::floor((halfU * 2.0f - 0.1f) / studGap));
    for (int s = 0; s < studs; ++s) {
        const float u = -halfU + studGap * (static_cast<float>(s) + 0.5f) + (halfU * 2.0f - studGap * static_cast<float>(studs)) * 0.5f;
        WfxSub sub;
        sub.box = child(u, 0.0f, 0.0f, studW * 0.5f, inner, halfZ);
        sub.role = 2;
        sub.amp = 0.008f;
        sub.freq = 16.0f;
        sub.seg = 0.035f;
        sub.grain = V3{0.0f, 0.0f, 1.0f};
        sub.stretch = wood ? 5.0f : 1.0f;
        const int n = std::max(1, static_cast<int>(std::lround(halfZ * 2.0f / 0.7f)));
        for (int k = 0; k < n; ++k) {
            const float z = (-1.0f + (2.0f * static_cast<float>(k) + 1.0f) / static_cast<float>(n)) * halfZ + rnd.range(-0.1f, 0.1f);
            sub.sites.push_back(wfxFromBox(sub.box, V3{0.0f, 0.0f, z}));
        }
        out.push_back(sub);
    }
}

// ---- Jagging -------------------------------------------------------------------------------------------------------

// Where a point of a piece of `sub` is drawn: moved by the noise, but only along the sub-box's faces where it lies on
// them (and less the nearer it is to one), so faces stay flat and only the cut is ragged.
V3 wfxJag(const WfxSub& sub, const std::vector<WfxPlane>& planes, const V3& p, uint32_t seed) {
    V3 q = wfxMul(p, sub.freq);
    const bool grain = wfxDot(sub.grain, sub.grain) > 0.5f && sub.stretch > 1.0f;
    if (grain) {
        // Long features along the grain: the noise changes slowly that way, and moves points further that way.
        const float along = wfxDot(q, sub.grain);
        q = wfxAdd(q, wfxMul(sub.grain, along * (1.0f / sub.stretch - 1.0f)));
    }
    V3 d = wfxMul(wfxVectorNoise(q, seed), sub.amp);
    if (grain) {
        d = wfxAdd(d, wfxMul(sub.grain, wfxDot(d, sub.grain) * (sub.stretch * 0.6f - 1.0f)));
    }
    for (const WfxPlane& pl : planes) {
        const float inside = pl.d - wfxDot(pl.n, p);
        const float keep = std::clamp(inside / (sub.amp * 1.5f + 1.0e-4f), 0.0f, 1.0f);
        if (keep < 1.0f) {
            d = wfxSub(d, wfxMul(pl.n, wfxDot(d, pl.n) * (1.0f - keep)));
        }
    }
    return wfxAdd(p, d);
}

// The face as triangles: its edges cut every `seg` (the same points from either side of an edge), a ring inside a cut
// face for more jag, then every point jagged.
void wfxTriangulate(const WfxPoly& poly, const WfxSub& sub, const std::vector<WfxPlane>& planes, uint32_t seed, std::vector<V3>& tris) {
    std::vector<V3> rim;
    const std::size_t m = poly.pts.size();
    for (std::size_t i = 0; i < m; ++i) {
        const V3& a = poly.pts[i];
        const V3& b = poly.pts[(i + 1) % m];
        const int n = std::max(1, static_cast<int>(std::ceil(wfxLen(wfxSub(b, a)) / sub.seg - 1.0e-3f)));
        for (int k = 0; k < n; ++k) {
            rim.push_back(wfxLerp(a, b, static_cast<float>(k) / static_cast<float>(n)));
        }
    }
    V3 mid;
    wfxPolyArea(poly, mid);
    const std::size_t r = rim.size();
    std::vector<V3> jr(r);
    for (std::size_t i = 0; i < r; ++i) {
        jr[i] = wfxJag(sub, planes, rim[i], seed);
    }
    const V3 jm = wfxJag(sub, planes, mid, seed);
    const auto tri = [&tris](const V3& a, const V3& b, const V3& c) {
        tris.push_back(a);
        tris.push_back(b);
        tris.push_back(c);
    };
    if (poly.tag < 0) {
        for (std::size_t i = 0; i < r; ++i) {
            tri(jm, jr[i], jr[(i + 1) % r]);
        }
        return;
    }
    std::vector<V3> ring(r);
    for (std::size_t i = 0; i < r; ++i) {
        ring[i] = wfxJag(sub, planes, wfxLerp(mid, rim[i], 0.55f), seed);
    }
    for (std::size_t i = 0; i < r; ++i) {
        const std::size_t j = (i + 1) % r;
        tri(jr[i], jr[j], ring[j]);
        tri(jr[i], ring[j], ring[i]);
        tri(jm, ring[i], ring[j]);
    }
}

bool wfxInsidePlanes(const std::vector<WfxPlane>& planes, const V3& p, float eps) {
    for (const WfxPlane& pl : planes) {
        if (wfxDot(pl.n, p) > pl.d + eps) {
            return false;
        }
    }
    return true;
}

}  // namespace

// ---- The kit -------------------------------------------------------------------------------------------------------

namespace {
void wfxBuild(Kit& kit, const std::vector<WfxSub>& subs, Pattern pattern, uint32_t seed);
}  // namespace

Kit makeKit(const std::vector<Box>& boxesIn, Pattern pattern, uint32_t seed) {
    Kit kit;
    kit.pattern = pattern;
    kit.boxes = wfxJoin(boxesIn);
    std::vector<WfxSub> subs;
    for (std::size_t b = 0; b < kit.boxes.size(); ++b) {
        wfxLayOut(kit.boxes[b], pattern, wfxMix(seed + static_cast<uint32_t>(b) * 7919U), subs);
    }
    wfxBuild(kit, subs, pattern, seed);
    return kit;
}

Kit makeKitLaid(const std::vector<Laid>& laid, Pattern pattern, uint32_t seed) {
    Kit kit;
    kit.pattern = pattern;
    std::vector<WfxSub> subs;
    for (std::size_t i = 0; i < laid.size(); ++i) {
        const Laid& l = laid[i];
        kit.boxes.push_back(l.box);
        WfxRand rnd{wfxMix(seed ^ (0x1A1DU + static_cast<uint32_t>(i) * 2654435761U))};
        WfxSub sub;
        sub.box = l.box;
        sub.role = l.role;
        sub.source = static_cast<int>(i);
        sub.grain = l.grain;
        const float lenX = l.box.half.x * 2.0f;
        const float lenZ = l.box.half.z * 2.0f;
        const bool wood = wfxLen(l.grain) > 0.5f;
        if (l.role == 0) {
            // A block: a few jagged lumps by its size.
            sub.amp = 0.02f;
            sub.freq = 13.0f;
            sub.seg = 0.035f;
            const float vol = lenX * l.box.half.y * 2.0f * lenZ;
            const int n = std::clamp(static_cast<int>(std::lround(vol / 0.0075f)), 1, 4);
            for (int s = 0; s < n; ++s) {
                sub.sites.push_back(wfxFromBox(sub.box, V3{rnd.range(-0.7f, 0.7f) * sub.box.half.x, rnd.range(-0.6f, 0.6f) * sub.box.half.y,
                                                            rnd.range(-0.6f, 0.6f) * sub.box.half.z}));
            }
        } else if (wood) {
            // A plank, log or stud: long splinters along the grain.
            sub.amp = l.role == 2 ? 0.008f : 0.01f;
            sub.freq = 18.0f;
            sub.stretch = 6.0f;
            sub.seg = 0.025f;
            const bool alongZ = std::fabs(l.grain.z) > 0.5f;
            const float len = alongZ ? lenZ : lenX;
            const int n = std::max(1, static_cast<int>(std::lround(len / 0.3f)));
            for (int s = 0; s < n; ++s) {
                const float t = (-1.0f + (2.0f * static_cast<float>(s) + 1.0f) / static_cast<float>(n)) + rnd.range(-0.15f, 0.15f) / static_cast<float>(n);
                const V3 at = alongZ ? V3{rnd.range(-0.3f, 0.3f) * sub.box.half.x, 0.0f, t * sub.box.half.z}
                                     : V3{t * sub.box.half.x, rnd.range(-0.2f, 0.2f) * sub.box.half.y, rnd.range(-0.3f, 0.3f) * sub.box.half.z};
                sub.sites.push_back(wfxFromBox(sub.box, at));
            }
        } else {
            // A sheet or a frame member: ragged panels on a grid.
            sub.amp = l.role == 2 ? 0.008f : 0.018f;
            sub.freq = 9.0f;
            sub.seg = 0.03f;
            const int nu = std::max(1, static_cast<int>(std::lround(lenX / 0.32f)));
            const int nz = std::max(1, static_cast<int>(std::lround(lenZ / 0.32f)));
            for (int k = 0; k < nz; ++k) {
                for (int j = 0; j < nu; ++j) {
                    const float u = (-1.0f + (2.0f * static_cast<float>(j) + 1.0f) / static_cast<float>(nu)) * sub.box.half.x + rnd.range(-0.1f, 0.1f);
                    const float z = (-1.0f + (2.0f * static_cast<float>(k) + 1.0f) / static_cast<float>(nz)) * sub.box.half.z + rnd.range(-0.1f, 0.1f);
                    sub.sites.push_back(wfxFromBox(sub.box, V3{std::clamp(u, -sub.box.half.x * 0.98f, sub.box.half.x * 0.98f), 0.0f,
                                                                std::clamp(z, -sub.box.half.z * 0.98f, sub.box.half.z * 0.98f)}));
                }
            }
        }
        subs.push_back(std::move(sub));
    }
    wfxBuild(kit, subs, pattern, seed);
    return kit;
}

namespace {
void wfxBuild(Kit& kit, const std::vector<WfxSub>& subs, Pattern pattern, uint32_t seed) {
    // Each sub-box's sites cut it into convex cells.
    std::vector<std::vector<WfxPlane>> piecePlanes;
    std::vector<std::vector<WfxPoly>> pieceCells;
    std::vector<int> pieceSub;
    for (std::size_t s = 0; s < subs.size(); ++s) {
        const WfxSub& sub = subs[s];
        for (std::size_t i = 0; i < sub.sites.size(); ++i) {
            std::vector<WfxPoly> cell = wfxBoxPolys(sub.box);
            std::vector<WfxPlane> planes = wfxBoxPlanes(sub.box);
            bool ok = true;
            for (std::size_t j = 0; j < sub.sites.size() && ok; ++j) {
                if (i == j) {
                    continue;
                }
                const V3 n = wfxNorm(wfxSub(sub.sites[j], sub.sites[i]));
                const float d = wfxDot(n, wfxMul(wfxAdd(sub.sites[i], sub.sites[j]), 0.5f));
                if (wfxLen(wfxSub(sub.sites[j], sub.sites[i])) < 1.0e-4f) {
                    continue;
                }
                ok = wfxClip(cell, n, d, static_cast<int>(j));
                planes.push_back(WfxPlane{n, d});
            }
            if (!ok || cell.size() < 4) {
                continue;
            }
            pieceCells.push_back(std::move(cell));
            piecePlanes.push_back(std::move(planes));
            pieceSub.push_back(static_cast<int>(s));
        }
    }
    const std::size_t count = pieceCells.size();
    kit.pieces.resize(count);
    // Bounds and volumes from the plain cells.
    for (std::size_t p = 0; p < count; ++p) {
        Piece& piece = kit.pieces[p];
        piece.role = subs[static_cast<std::size_t>(pieceSub[p])].role;
        if (subs[static_cast<std::size_t>(pieceSub[p])].source >= 0) {
            kit.source.push_back(subs[static_cast<std::size_t>(pieceSub[p])].source);
        }
        V3 lo{1.0e9f, 1.0e9f, 1.0e9f}, hi{-1.0e9f, -1.0e9f, -1.0e9f};
        V3 sum{};
        int n = 0;
        float volume = 0.0f;
        for (const WfxPoly& poly : pieceCells[p]) {
            V3 c;
            const float area = wfxPolyArea(poly, c);
            volume += wfxDot(c, poly.n) * area / 3.0f;
            for (const V3& v : poly.pts) {
                lo = V3{std::min(lo.x, v.x), std::min(lo.y, v.y), std::min(lo.z, v.z)};
                hi = V3{std::max(hi.x, v.x), std::max(hi.y, v.y), std::max(hi.z, v.z)};
                sum = wfxAdd(sum, v);
                ++n;
            }
        }
        piece.lo = lo;
        piece.hi = hi;
        piece.centre = n > 0 ? wfxMul(sum, 1.0f / static_cast<float>(n)) : V3{};
        piece.volume = std::max(volume, 0.0f);
        kit.volume += piece.volume;
    }
    const auto pieceAt = [&](const V3& q) -> int {
        for (std::size_t p = 0; p < count; ++p) {
            const Piece& piece = kit.pieces[p];
            if (q.x < piece.lo.x - 1.0e-4f || q.y < piece.lo.y - 1.0e-4f || q.z < piece.lo.z - 1.0e-4f || q.x > piece.hi.x + 1.0e-4f ||
                q.y > piece.hi.y + 1.0e-4f || q.z > piece.hi.z + 1.0e-4f) {
                continue;
            }
            if (wfxInsidePlanes(piecePlanes[p], q, 1.0e-5f)) {
                return static_cast<int>(p);
            }
        }
        return -1;
    };
    const auto inWall = [&](const V3& q) {
        for (const Box& b : kit.boxes) {
            if (wfxInBox(b, q, 0.0f)) {
                return true;
            }
        }
        return false;
    };
    float zMin = 1.0e9f;
    for (const Box& b : kit.boxes) {
        zMin = std::min(zMin, b.centre.z - b.half.z);
    }
    kit.neighbours.assign(count, {});
    for (std::size_t p = 0; p < count; ++p) {
        const WfxSub& sub = subs[static_cast<std::size_t>(pieceSub[p])];
        const std::vector<WfxPlane> subPlanes = wfxBoxPlanes(sub.box);
        const uint32_t jagSeed = wfxMix(seed ^ 0x51AB5U);
        for (const WfxPoly& poly : pieceCells[p]) {
            Face face;
            face.normal = poly.n;
            V3 c;
            wfxPolyArea(poly, c);
            // What lies just outside it, at its middle and toward each corner.
            std::vector<V3> probes{c};
            for (const V3& v : poly.pts) {
                probes.push_back(wfxLerp(c, v, 0.8f));
            }
            bool open = false;
            for (const V3& at : probes) {
                const int other = pieceAt(wfxAdd(at, wfxMul(poly.n, 0.006f)));
                if (other == static_cast<int>(p)) {
                    continue;
                }
                if (other < 0) {
                    open = true;
                } else if (std::find(face.across.begin(), face.across.end(), other) == face.across.end()) {
                    face.across.push_back(other);
                }
            }
            if (open) {
                face.across.push_back(-1);
            }
            face.outer = !inWall(wfxAdd(c, wfxMul(poly.n, 0.01f)));
            if (face.outer) {
                const bool bottom = poly.n.z < -0.9f && c.z < zMin + 0.01f;
                const bool edgeX = std::fabs(c.x) > 0.49f && poly.n.x * c.x > 0.0f && std::fabs(poly.n.x) > 0.6f;
                const bool edgeY = std::fabs(c.y) > 0.49f && poly.n.y * c.y > 0.0f && std::fabs(poly.n.y) > 0.6f;
                face.anchor = bottom || edgeX || edgeY;
            }
            wfxTriangulate(poly, sub, subPlanes, jagSeed, face.tris);
            kit.triangles += static_cast<int>(face.tris.size() / 3);
            for (int other : face.across) {
                if (other >= 0) {
                    std::vector<int>& mine = kit.neighbours[p];
                    if (std::find(mine.begin(), mine.end(), other) == mine.end()) {
                        mine.push_back(other);
                    }
                    std::vector<int>& theirs = kit.neighbours[static_cast<std::size_t>(other)];
                    if (std::find(theirs.begin(), theirs.end(), static_cast<int>(p)) == theirs.end()) {
                        theirs.push_back(static_cast<int>(p));
                    }
                }
            }
            kit.pieces[p].faces.push_back(std::move(face));
        }
    }
    for (std::vector<int>& list : kit.neighbours) {
        std::sort(list.begin(), list.end());
    }
    // Concrete's steel: two mats of bars 20 cm apart, 5 cm in from each face, in every box at least 20 cm thick.
    if (pattern == Pattern::Concrete) {
        for (const Box& b : kit.boxes) {
            const bool alongX = b.half.x >= b.half.y;
            const float halfU = alongX ? b.half.x : b.half.y;
            const float halfV = alongX ? b.half.y : b.half.x;
            if (halfV < 0.1f || b.half.z < 0.3f) {
                continue;
            }
            const auto at = [&](float u, float v, float z) { return wfxFromBox(b, alongX ? V3{u, v, z} : V3{v, u, z}); };
            for (int side = -1; side <= 1; side += 2) {
                const float v = static_cast<float>(side) * (halfV - 0.05f);
                const int nu = std::max(1, static_cast<int>(std::floor(halfU * 2.0f / 0.2f)));
                for (int i = 0; i <= nu; ++i) {
                    const float u = -halfU + 0.04f + (halfU * 2.0f - 0.08f) * static_cast<float>(i) / static_cast<float>(nu);
                    kit.bars.push_back(Bar{at(u, v, -b.half.z + 0.04f), at(u, v, b.half.z - 0.04f), {}});
                }
                const int nz = std::max(1, static_cast<int>(std::floor(b.half.z * 2.0f / 0.2f)));
                for (int k = 0; k <= nz; ++k) {
                    const float z = -b.half.z + 0.06f + (b.half.z * 2.0f - 0.12f) * static_cast<float>(k) / static_cast<float>(nz);
                    kit.bars.push_back(Bar{at(-halfU + 0.01f, v + 0.017f * static_cast<float>(-side), z), at(halfU - 0.01f, v + 0.017f * static_cast<float>(-side), z), {}});
                }
            }
        }
        for (Bar& bar : kit.bars) {
            const float len = wfxLen(wfxSub(bar.to, bar.from));
            const int n = std::max(2, static_cast<int>(std::ceil(len / kBarStep)) + 1);
            bar.pieceAt.resize(static_cast<std::size_t>(n));
            for (int i = 0; i < n; ++i) {
                bar.pieceAt[static_cast<std::size_t>(i)] = pieceAt(wfxLerp(bar.from, bar.to, static_cast<float>(i) / static_cast<float>(n - 1)));
            }
        }
    }
}
}  // namespace

// ---- Carving -------------------------------------------------------------------------------------------------------

float volumeGone(float lost) {
    const float l = std::clamp(lost, 0.0f, 1.0f);
    return 0.85f * l * std::sqrt(l);
}

namespace {

// The point on the wall's boxes nearest `p`, and the outward way there.
void wfxNearestSurface(const Kit& kit, const V3& p, V3& at, V3& out) {
    float best = 1.0e9f;
    at = p;
    out = V3{0.0f, 1.0f, 0.0f};
    for (const Box& b : kit.boxes) {
        V3 ax, ay, az;
        wfxAxes(b, ax, ay, az);
        const V3 l = wfxToBox(b, p);
        const V3 clamped{std::clamp(l.x, -b.half.x, b.half.x), std::clamp(l.y, -b.half.y, b.half.y), std::clamp(l.z, -b.half.z, b.half.z)};
        const bool inside = clamped.x == l.x && clamped.y == l.y && clamped.z == l.z;
        if (!inside) {
            const V3 q = wfxFromBox(b, clamped);
            const float d = wfxLen(wfxSub(p, q));
            if (d < best) {
                best = d;
                at = q;
                out = wfxNorm(wfxSub(p, q));
            }
            continue;
        }
        // Inside: the nearest face (not the top or bottom unless much nearer).
        const float dx = b.half.x - std::fabs(l.x), dy = b.half.y - std::fabs(l.y), dz = (b.half.z - std::fabs(l.z)) * 3.0f;
        V3 local = l;
        V3 n{};
        float d = 0.0f;
        if (dx <= dy && dx <= dz) {
            local.x = l.x >= 0.0f ? b.half.x : -b.half.x;
            n = wfxMul(ax, l.x >= 0.0f ? 1.0f : -1.0f);
            d = dx;
        } else if (dy <= dz) {
            local.y = l.y >= 0.0f ? b.half.y : -b.half.y;
            n = wfxMul(ay, l.y >= 0.0f ? 1.0f : -1.0f);
            d = dy;
        } else {
            local.z = l.z >= 0.0f ? b.half.z : -b.half.z;
            n = wfxMul(az, l.z >= 0.0f ? 1.0f : -1.0f);
            d = dz / 3.0f;
        }
        if (d < best) {
            best = d;
            at = wfxFromBox(b, local);
            out = n;
        }
    }
}

}  // namespace

Carved carve(const Kit& kit, const std::vector<Hit>& hits, int maxHp) {
    Carved result;
    const std::size_t count = kit.pieces.size();
    result.state.assign(count, PieceState::There);
    result.by.assign(count, -1);
    result.island.assign(count, -1);
    if (count == 0 || maxHp <= 0) {
        return result;
    }
    const float hp = static_cast<float>(maxHp);
    std::vector<std::pair<float, int>> order(count);
    for (std::size_t h = 0; h < hits.size(); ++h) {
        const Hit& hit = hits[h];
        V3 origin, out;
        wfxNearestSurface(kit, hit.at, origin, out);
        result.push.push_back(wfxMul(out, -1.0f));  // into the wall, away from the shooter or the blast
        if (hit.damage <= 0) {
            continue;
        }
        const float lostBefore = std::clamp((hp - static_cast<float>(hit.hpBefore)) / hp, 0.0f, 1.0f);
        const float lostAfter = std::clamp((hp - static_cast<float>(hit.hpBefore - hit.damage)) / hp, 0.0f, 1.0f);
        const float want = (volumeGone(lostAfter) - volumeGone(lostBefore)) * kit.volume;
        // How far each piece is from where it landed: through the wall counts more for a shot, much more for a blow.
        const float depthWeight = hit.kind == 2 ? 1.0f : (hit.kind == 1 ? 2.6f : 1.7f);
        const uint32_t jitterSeed = wfxMix(static_cast<uint32_t>(h) * 0x2545F491U + 17U);
        for (std::size_t p = 0; p < count; ++p) {
            const V3 d = wfxSub(kit.pieces[p].centre, origin);
            const float depth = -wfxDot(d, out);
            const V3 lateral = wfxAdd(d, wfxMul(out, depth));
            const float metric = std::sqrt(wfxDot(lateral, lateral) + depth * depth * depthWeight * depthWeight);
            const float jitter = 1.0f + 0.25f * wfxUnitSigned(wfxMix(jitterSeed ^ static_cast<uint32_t>(p) * 0x9E3779B1U));
            order[p] = {metric * jitter, static_cast<int>(p)};
        }
        std::sort(order.begin(), order.end());
        float took = 0.0f;
        for (const auto& [metric, index] : order) {
            const std::size_t p = static_cast<std::size_t>(index);
            if (result.state[p] != PieceState::There) {
                continue;
            }
            const float vol = kit.pieces[p].volume;
            if (took >= want || (took > 0.0f && took + vol * 0.5f > want)) {
                break;
            }
            if (took == 0.0f && vol * 0.3f > want) {
                break;  // too little for even its nearest piece: a scuff
            }
            result.state[p] = PieceState::KnockedOut;
            result.by[p] = static_cast<int>(h);
            took += vol;
            result.goneVolume += vol;
        }
    }
    // What is still held up: joined, through pieces left, to a piece resting on the ground or the wall beside.
    std::vector<uint8_t> held(count, 0);
    std::vector<int> stack;
    for (std::size_t p = 0; p < count; ++p) {
        if (result.state[p] != PieceState::There) {
            continue;
        }
        for (const Face& f : kit.pieces[p].faces) {
            if (f.anchor) {
                held[p] = 1;
                stack.push_back(static_cast<int>(p));
                break;
            }
        }
    }
    while (!stack.empty()) {
        const int p = stack.back();
        stack.pop_back();
        for (const int q : kit.neighbours[static_cast<std::size_t>(p)]) {
            const std::size_t uq = static_cast<std::size_t>(q);
            if (!held[uq] && result.state[uq] == PieceState::There) {
                held[uq] = 1;
                stack.push_back(q);
            }
        }
    }
    int islands = 0;
    for (std::size_t p = 0; p < count; ++p) {
        if (result.state[p] != PieceState::There || held[p]) {
            continue;
        }
        // A new loose lump: everything joined to it that isn't held.
        result.state[p] = PieceState::Fell;
        result.island[p] = islands;
        result.goneVolume += kit.pieces[p].volume;
        stack.push_back(static_cast<int>(p));
        while (!stack.empty()) {
            const int a = stack.back();
            stack.pop_back();
            for (const int q : kit.neighbours[static_cast<std::size_t>(a)]) {
                const std::size_t uq = static_cast<std::size_t>(q);
                if (result.state[uq] == PieceState::There && !held[uq]) {
                    result.state[uq] = PieceState::Fell;
                    result.island[uq] = islands;
                    result.goneVolume += kit.pieces[uq].volume;
                    stack.push_back(q);
                }
            }
        }
        ++islands;
    }
    return result;
}

std::vector<std::vector<V3>> barRuns(const Kit& kit, const Bar& bar, const Carved& carved, const V3& bend) {
    std::vector<std::vector<V3>> runs;
    const int n = static_cast<int>(bar.pieceAt.size());
    if (n < 2) {
        return runs;
    }
    const auto exposed = [&](int i) {
        const int p = bar.pieceAt[static_cast<std::size_t>(i)];
        return p >= 0 && static_cast<std::size_t>(p) < kit.pieces.size() && carved.state[static_cast<std::size_t>(p)] != PieceState::There;
    };
    const auto point = [&](int i) { return wfxLerp(bar.from, bar.to, static_cast<float>(i) / static_cast<float>(n - 1)); };
    const float step = wfxLen(wfxSub(bar.to, bar.from)) / static_cast<float>(n - 1);
    const V3 way = wfxNorm(wfxAdd(wfxNorm(bend), V3{0.0f, 0.0f, -0.7f}));
    int i = 0;
    while (i < n) {
        if (!exposed(i)) {
            ++i;
            continue;
        }
        int j = i;
        while (j + 1 < n && exposed(j + 1)) {
            ++j;
        }
        // From one sample into the solid at each end (where there is solid).
        const bool heldStart = i > 0;
        const bool heldEnd = j < n - 1;
        const int a = std::max(0, i - 1);
        const int b = std::min(n - 1, j + 1);
        const float length = static_cast<float>(b - a) * step;
        const uint32_t h = wfxMix(static_cast<uint32_t>(a) * 7919U + static_cast<uint32_t>(b) * 104729U +
                                  static_cast<uint32_t>(std::lround(bar.from.x * 1000.0f + bar.from.z * 37.0f)));
        const auto stub = [&](int from, int to) {
            // From the held end `from` to the free end `to`, bending more the further out.
            std::vector<V3> pts;
            const int dir = to >= from ? 1 : -1;
            const float stubLen = static_cast<float>(std::abs(to - from)) * step;
            for (int k = from;; k += dir) {
                const float s = static_cast<float>(std::abs(k - from)) * step;
                const float t = stubLen > 0.0f ? s / stubLen : 0.0f;
                pts.push_back(wfxAdd(point(k), wfxMul(way, stubLen * 0.45f * t * t)));
                if (k == to) {
                    break;
                }
            }
            if (pts.size() >= 2) {
                runs.push_back(std::move(pts));
            }
        };
        if (!heldStart && !heldEnd) {
            // Nothing holds it: it fell with the wall.
        } else if (!heldStart || !heldEnd) {
            stub(heldStart ? a : b, heldStart ? b : a);
        } else if (length > 0.4f) {
            // Too wide to span: snapped somewhere in the middle, both ends bent away.
            const float at = 0.3f + 0.4f * wfxUnit(h);
            const int snap = a + std::clamp(static_cast<int>(std::lround(at * static_cast<float>(b - a))), 1, b - a - 1);
            stub(a, snap);
            stub(b, std::min(b, snap + 1));
        } else {
            // Spans the hole, sagging a little.
            std::vector<V3> pts;
            for (int k = a; k <= b; ++k) {
                const float t = static_cast<float>(k - a) / static_cast<float>(std::max(1, b - a));
                pts.push_back(wfxAdd(point(k), wfxMul(way, length * 0.12f * std::sin(t * 3.14159265f))));
            }
            runs.push_back(std::move(pts));
        }
        i = j + 1;
    }
    return runs;
}

}  // namespace wallfx
}  // namespace colony
