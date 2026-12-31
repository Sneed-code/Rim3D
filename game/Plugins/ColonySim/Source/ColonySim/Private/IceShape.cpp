#include "ColonySim/IceShape.h"

#include <algorithm>
#include <cmath>

// Ice as solid shapes: docs/design/abilities.md "Cone of cold".

namespace colony::ice {

namespace {

constexpr float kIceFar = 0.60f;   // metres from the thing at which its distance is no longer worked out
constexpr int kIceMostCells = 3'000'000;

V3 iceAdd(const V3& a, const V3& b, float s = 1.0f) { return {a.x + b.x * s, a.y + b.y * s, a.z + b.z * s}; }
V3 iceSub(const V3& a, const V3& b) { return {a.x - b.x, a.y - b.y, a.z - b.z}; }
float iceDot(const V3& a, const V3& b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
float iceLen(const V3& a) { return std::sqrt(iceDot(a, a)); }
V3 iceUnit(const V3& a) {
    const float l = iceLen(a);
    return l > 1.0e-6f ? V3{a.x / l, a.y / l, a.z / l} : V3{0.0f, 0.0f, 1.0f};
}
V3 iceCross(const V3& a, const V3& b) { return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x}; }

float iceHash(int x, int y, int z, uint32_t seed) {
    uint32_t h = static_cast<uint32_t>(x) * 374761393u + static_cast<uint32_t>(y) * 668265263u + static_cast<uint32_t>(z) * 2246822519u + seed * 1274126177u;
    h = (h ^ (h >> 13u)) * 1274126177u;
    h ^= h >> 16u;
    return static_cast<float>(h & 0xffffffu) / 16777215.0f;
}

float iceLumps(const V3& p, uint32_t seed) {
    const float fx = std::floor(p.x), fy = std::floor(p.y), fz = std::floor(p.z);
    const int x = static_cast<int>(fx), y = static_cast<int>(fy), z = static_cast<int>(fz);
    const auto ease = [](float t) { return t * t * (3.0f - 2.0f * t); };
    const float a = ease(p.x - fx), b = ease(p.y - fy), c = ease(p.z - fz);
    const auto mix = [](float u, float v, float t) { return u + (v - u) * t; };
    const float n0 = mix(mix(iceHash(x, y, z, seed), iceHash(x + 1, y, z, seed), a), mix(iceHash(x, y + 1, z, seed), iceHash(x + 1, y + 1, z, seed), a), b);
    const float n1 = mix(mix(iceHash(x, y, z + 1, seed), iceHash(x + 1, y, z + 1, seed), a), mix(iceHash(x, y + 1, z + 1, seed), iceHash(x + 1, y + 1, z + 1, seed), a), b);
    return mix(n0, n1, c);
}

// Crystals: the cells nearest to scattered seeds, each with a height of its own and flat sides that slope to its rim. 0 to 1.
float iceCrystals(const V3& p, uint32_t seed) {
    const int x = static_cast<int>(std::floor(p.x)), y = static_cast<int>(std::floor(p.y)), z = static_cast<int>(std::floor(p.z));
    float best = 9.0f, next = 9.0f, tall = 0.0f;
    for (int k = -1; k <= 1; ++k) {
        for (int j = -1; j <= 1; ++j) {
            for (int i = -1; i <= 1; ++i) {
                const int a = x + i, b = y + j, c = z + k;
                const V3 s{static_cast<float>(a) + iceHash(a, b, c, seed), static_cast<float>(b) + iceHash(a, b, c, seed + 1u), static_cast<float>(c) + iceHash(a, b, c, seed + 2u)};
                const float d = iceLen(iceSub(p, s));
                if (d < best) {
                    next = best;
                    best = d;
                    tall = iceHash(a, b, c, seed + 3u);
                } else if (d < next) {
                    next = d;
                }
            }
        }
    }
    return std::clamp((next - best) * 1.9f, 0.0f, 1.0f) * (0.35f + 0.65f * tall);
}

// Spikes: rooted where the wind struck or left the thing, drawn out along the wind, the lower ones hanging.
template <typename TFar>
std::vector<Spike> iceSpikes(const Numbers& numbers, const std::vector<Hit>& hits, const TFar& far) {
    std::vector<Spike> out;
    if (hits.empty() || numbers.spikes <= 0) {
        return out;
    }
    const auto slope = [&](const V3& p) {
        constexpr float e = 0.02f;
        return iceUnit(V3{far(V3{p.x + e, p.y, p.z}) - far(V3{p.x - e, p.y, p.z}), far(V3{p.x, p.y + e, p.z}) - far(V3{p.x, p.y - e, p.z}), far(V3{p.x, p.y, p.z + e}) - far(V3{p.x, p.y, p.z - e})});
    };
    const int tries = numbers.spikes * 3;
    int bundles = 0;
    for (int t = 0; t < tries && bundles < numbers.spikes; ++t) {
        const auto luck = [&](int what) { return iceHash(t, what, 77, numbers.seed + 5u); };
        const Hit& h = hits[static_cast<size_t>(luck(0) * 0.9999f * static_cast<float>(hits.size()))];
        V3 p = iceAdd(h.at, V3{luck(1) - 0.5f, luck(2) - 0.5f, luck(3) - 0.5f}, numbers.spread * 1.6f);
        // Along the wind past the thing, then back onto its skin: many come to sit on its lee edges.
        p = iceAdd(p, h.way, luck(4) * numbers.spread * 2.2f);
        for (int i = 0; i < 6; ++i) {
            p = iceAdd(p, slope(p), -far(p));
        }
        if (std::abs(far(p)) > 0.02f) {
            continue;
        }
        const V3 n = slope(p);
        const float lee = iceDot(n, h.way);
        // Bent over by the wind, never back into the thing.
        V3 goes = iceAdd(iceAdd(n, h.way, 1.55f + 0.5f * lee), V3{luck(5) - 0.5f, luck(6) - 0.5f, luck(7) - 0.5f}, 0.45f);
        if (n.z < -0.2f) {
            goes.z -= 1.1f;
        }
        const float into = iceDot(goes, n);
        if (into < 0.25f) {
            goes = iceAdd(goes, n, 0.25f - into);
        }
        goes = iceUnit(goes);
        const float big = luck(8);
        const float length = std::max(0.03f, numbers.spikeLong * (0.15f + 0.85f * big * big) * (0.45f + 0.55f * h.cold) * (lee < -0.3f ? 0.40f : 1.0f));
        Spike s;
        s.root = iceAdd(p, goes, -0.012f);
        s.tip = iceAdd(p, goes, length);
        s.fat = std::clamp(length * (0.060f + 0.085f * luck(9)), 0.004f, 0.036f);
        s.when = h.when;
        // A bundle: one long, some shorter ones leaning off it.
        out.push_back(s);
        ++bundles;
        const int more = 2 + static_cast<int>(luck(10) * 4.0f);
        for (int i = 0; i < more; ++i) {
            Spike q = s;
            const V3 lean = iceUnit(iceAdd(goes, V3{luck(11 + i * 3) - 0.5f, luck(12 + i * 3) - 0.5f, luck(13 + i * 3) - 0.5f}, 0.75f));
            q.root = iceAdd(s.root, V3{luck(31 + i * 3) - 0.5f, luck(32 + i * 3) - 0.5f, luck(33 + i * 3) - 0.5f}, 0.012f + s.fat * 2.4f);
            q.tip = iceAdd(q.root, lean, length * (0.25f + 0.55f * luck(51 + i)));
            q.fat = std::max(0.0035f, s.fat * (0.45f + 0.4f * luck(61 + i)));
            out.push_back(q);
        }
    }
    return out;
}

// One spike as it is seen: six uneven flat sides, stepped here and there as crystals are, and a broken point. Hard edges.
void iceDrawSpike(const Spike& s, uint32_t seed, Mesh& out) {
    const V3 d = iceSub(s.tip, s.root);
    const V3 along = iceUnit(d);
    const V3 side = iceUnit(iceCross(along, std::abs(along.z) > 0.9f ? V3{1.0f, 0.0f, 0.0f} : V3{0.0f, 0.0f, 1.0f}));
    const V3 other = iceCross(along, side);
    const float length = iceLen(d);
    constexpr int kSides = 6;
    constexpr int kRings = 5;
    static constexpr float kAt[kRings] = {0.0f, 0.34f, 0.62f, 0.86f, 1.0f};
    static constexpr float kWide[kRings] = {1.0f, 0.80f, 0.56f, 0.30f, 0.04f};
    const auto luck = [&](int a, int b) { return iceHash(a, b, 13, seed); };
    V3 at[kRings][kSides];
    for (int r = 0; r < kRings; ++r) {
        const float bend = kAt[r] * kAt[r] * length * 0.10f;
        const V3 mid = iceAdd(iceAdd(iceAdd(s.root, along, length * kAt[r]), side, bend * (luck(1, 1) - 0.5f)), other, bend * (luck(1, 2) - 0.5f));
        for (int k = 0; k < kSides; ++k) {
            const float a = 1.0471976f * (static_cast<float>(k) + 0.45f * (luck(k, 3) - 0.5f)) + 6.28f * luck(1, 4);
            const float w = s.fat * kWide[r] * (0.70f + 0.6f * luck(k, 5)) * (0.86f + 0.28f * luck(k, 20 + r));
            at[r][k] = iceAdd(iceAdd(iceAdd(mid, side, w * std::cos(a)), other, w * std::sin(a)), along, length * 0.05f * (luck(k, 30 + r) - 0.5f) * (r == 0 ? 0.0f : 1.0f));
        }
    }
    const auto face = [&](const V3& a, const V3& b, const V3& c, float ua, float ub, float uc) {
        const V3 n = iceUnit(iceCross(iceSub(b, a), iceSub(c, a)));
        int i = 0;
        const float u[3] = {ua, ub, uc};
        for (const V3& p : {a, b, c}) {
            Vertex v;
            v.at = p;
            v.normal = n;
            v.root = s.root;
            v.white = 0.30f * (1.0f - u[i]) + 0.10f * luck(2, 9);
            v.deep = s.fat * (1.0f - u[i]);
            v.when = s.when + 0.05f + 0.10f * u[i];
            out.triangles.push_back(static_cast<uint32_t>(out.vertices.size()));
            out.vertices.push_back(v);
            ++i;
        }
    };
    for (int r = 0; r + 1 < kRings; ++r) {
        for (int k = 0; k < kSides; ++k) {
            const int l = (k + 1) % kSides;
            face(at[r][k], at[r][l], at[r + 1][l], kAt[r], kAt[r], kAt[r + 1]);
            face(at[r][k], at[r + 1][l], at[r + 1][k], kAt[r], kAt[r + 1], kAt[r + 1]);
        }
    }
    for (int k = 1; k + 1 < kSides; ++k) {
        face(at[kRings - 1][0], at[kRings - 1][k], at[kRings - 1][k + 1], 1.0f, 1.0f, 1.0f);
        face(at[0][0], at[0][k + 1], at[0][k], 0.0f, 0.0f, 0.0f);
    }
}

}  // namespace

float Shape::tap(const std::vector<float>& f, const V3& p) const {
    const float x = std::clamp((p.x - low_.x) / numbers_.cell, 0.0f, static_cast<float>(nx_) - 1.001f);
    const float y = std::clamp((p.y - low_.y) / numbers_.cell, 0.0f, static_cast<float>(ny_) - 1.001f);
    const float z = std::clamp((p.z - low_.z) / numbers_.cell, 0.0f, static_cast<float>(nz_) - 1.001f);
    const int i = static_cast<int>(x), j = static_cast<int>(y), k = static_cast<int>(z);
    const float a = x - static_cast<float>(i), b = y - static_cast<float>(j), c = z - static_cast<float>(k);
    const auto row = [&](int jj, int kk) { return f[at(i, jj, kk)] * (1.0f - a) + f[at(i + 1, jj, kk)] * a; };
    return (row(j, k) * (1.0f - b) + row(j + 1, k) * b) * (1.0f - c) + (row(j, k + 1) * (1.0f - b) + row(j + 1, k + 1) * b) * c;
}

// How hard each place was struck and when, then how thick the ice is there.
void Shape::thicken(const std::vector<Hit>& hits, bool everywhere) {
    const size_t n = under_.size();
    white_.assign(n, 0.0f);
    when_.assign(n, 9.0f);
    const float cell = numbers_.cell;
    const float wide = numbers_.spread;
    for (const Hit& h : hits) {
        const int x0 = std::max(0, static_cast<int>((h.at.x - wide - low_.x) / cell)), x1 = std::min(nx_ - 1, static_cast<int>((h.at.x + wide - low_.x) / cell) + 1);
        const int y0 = std::max(0, static_cast<int>((h.at.y - wide - low_.y) / cell)), y1 = std::min(ny_ - 1, static_cast<int>((h.at.y + wide - low_.y) / cell) + 1);
        const int z0 = std::max(0, static_cast<int>((h.at.z - wide - low_.z) / cell)), z1 = std::min(nz_ - 1, static_cast<int>((h.at.z + wide - low_.z) / cell) + 1);
        for (int z = z0; z <= z1; ++z) {
            for (int y = y0; y <= y1; ++y) {
                for (int x = x0; x <= x1; ++x) {
                    const size_t c = at(x, y, z);
                    const V3 o = iceSub(place(static_cast<float>(x), static_cast<float>(y), static_cast<float>(z)), h.at);
                    // Drawn out along the wind.
                    const float s = iceDot(o, h.way);
                    const float far = std::sqrt(std::max(0.0f, iceDot(o, o) - s * s * (s > 0.0f ? 0.65f : 0.0f))) / wide;
                    if (far < 1.0f) {
                        const float in = (1.0f - far * far) * (1.0f - far * far);
                        white_[c] += in * h.cold * 0.55f;
                        when_[c] = std::min(when_[c], h.when + 0.10f * far);
                    }
                }
            }
        }
    }
    field_.resize(n);
    for (int z = 0; z < nz_; ++z) {
        for (int y = 0; y < ny_; ++y) {
            for (int x = 0; x < nx_; ++x) {
                const size_t c = at(x, y, z);
                const float struck = 1.0f - std::exp(-white_[c]);
                white_[c] = struck;
                if (under_[c] > numbers_.most * 2.5f || (!everywhere && struck <= 0.02f)) {
                    field_[c] = std::max(under_[c], cell * 0.5f);
                    continue;
                }
                const V3 p = place(static_cast<float>(x), static_cast<float>(y), static_cast<float>(z));
                const V3 q{p.x * 9.0f, p.y * 9.0f, p.z * 9.0f};
                const V3 fine{p.x * 21.0f, p.y * 21.0f, p.z * 21.0f};
                const float lumps = 0.35f + 1.3f * iceLumps(q, numbers_.seed) * iceLumps(V3{q.x * 0.37f, q.y * 0.37f, q.z * 0.37f}, numbers_.seed + 7u) * 1.6f;
                const float sharp = 0.55f * iceCrystals(q, numbers_.seed + 20u) + 0.45f * iceCrystals(fine, numbers_.seed + 30u);
                const float share = everywhere ? 0.25f + 0.75f * struck : struck;
                const float thick = (everywhere ? numbers_.least : -0.004f) + numbers_.most * share * (0.45f * lumps + 0.95f * sharp);
                field_[c] = under_[c] - thick;
            }
        }
    }
}

Shape Shape::onBody(const Numbers& numbers, const std::vector<Point>& skin, const std::vector<Hit>& hits, const V3& way) {
    Shape s;
    s.numbers_ = numbers;
    s.way_ = iceUnit(way);
    if (skin.empty()) {
        return s;
    }
    V3 lo = skin.front().at, hi = lo;
    for (const Point& p : skin) {
        lo = V3{std::min(lo.x, p.at.x - p.fat), std::min(lo.y, p.at.y - p.fat), std::min(lo.z, p.at.z - p.fat)};
        hi = V3{std::max(hi.x, p.at.x + p.fat), std::max(hi.y, p.at.y + p.fat), std::max(hi.z, p.at.z + p.fat)};
    }
    const float room = numbers.most * 1.6f + numbers.cell * 3.0f;
    const float reach = numbers.spikeLong * 0.9f;
    lo = V3{lo.x - room - std::max(0.0f, -s.way_.x) * reach - reach * 0.3f, lo.y - room - std::max(0.0f, -s.way_.y) * reach - reach * 0.3f, lo.z - room};
    hi = V3{hi.x + room + std::max(0.0f, s.way_.x) * reach + reach * 0.3f, hi.y + room + std::max(0.0f, s.way_.y) * reach + reach * 0.3f, hi.z + room + reach * 0.25f};
    // A thing too big for that many cells gets coarser ones.
    const float volume = (hi.x - lo.x) * (hi.y - lo.y) * (hi.z - lo.z);
    s.numbers_.cell = std::max(numbers.cell, std::cbrt(volume / static_cast<float>(kIceMostCells / 4)));
    const float cell = s.numbers_.cell;
    s.low_ = lo;
    s.nx_ = static_cast<int>((hi.x - lo.x) / cell) + 2;
    s.ny_ = static_cast<int>((hi.y - lo.y) / cell) + 2;
    s.nz_ = static_cast<int>((hi.z - lo.z) / cell) + 2;
    s.under_.assign(static_cast<size_t>(s.nx_) * static_cast<size_t>(s.ny_) * static_cast<size_t>(s.nz_), kIceFar);
    // The distance from the skin: each point tells the cells round it, then it is handed on from cell to cell.
    std::vector<int32_t> near(s.under_.size(), -1);
    for (size_t i = 0; i < skin.size(); ++i) {
        const Point& p = skin[i];
        const float r = p.fat + cell * 1.8f;
        const int x0 = std::max(0, static_cast<int>((p.at.x - r - lo.x) / cell)), x1 = std::min(s.nx_ - 1, static_cast<int>((p.at.x + r - lo.x) / cell) + 1);
        const int y0 = std::max(0, static_cast<int>((p.at.y - r - lo.y) / cell)), y1 = std::min(s.ny_ - 1, static_cast<int>((p.at.y + r - lo.y) / cell) + 1);
        const int z0 = std::max(0, static_cast<int>((p.at.z - r - lo.z) / cell)), z1 = std::min(s.nz_ - 1, static_cast<int>((p.at.z + r - lo.z) / cell) + 1);
        for (int z = z0; z <= z1; ++z) {
            for (int y = y0; y <= y1; ++y) {
                for (int x = x0; x <= x1; ++x) {
                    const float d = iceLen(iceSub(s.place(static_cast<float>(x), static_cast<float>(y), static_cast<float>(z)), p.at)) - p.fat;
                    const size_t c = s.at(x, y, z);
                    if (d < s.under_[c]) {
                        s.under_[c] = d;
                        near[c] = static_cast<int32_t>(i);
                    }
                }
            }
        }
    }
    const auto hand = [&](int x, int y, int z, int dx, int dy, int dz) {
        const int a = x + dx, b = y + dy, d = z + dz;
        if (a < 0 || b < 0 || d < 0 || a >= s.nx_ || b >= s.ny_ || d >= s.nz_) {
            return;
        }
        const int32_t i = near[s.at(a, b, d)];
        const size_t c = s.at(x, y, z);
        if (i >= 0 && i != near[c]) {
            const Point& p = skin[static_cast<size_t>(i)];
            const float far = iceLen(iceSub(s.place(static_cast<float>(x), static_cast<float>(y), static_cast<float>(z)), p.at)) - p.fat;
            if (far < s.under_[c]) {
                s.under_[c] = far;
                near[c] = i;
            }
        }
    };
    for (int z = 0; z < s.nz_; ++z) {
        for (int y = 0; y < s.ny_; ++y) {
            for (int x = 0; x < s.nx_; ++x) {
                hand(x, y, z, -1, 0, 0);
                hand(x, y, z, 0, -1, 0);
                hand(x, y, z, 0, 0, -1);
            }
        }
    }
    for (int z = s.nz_ - 1; z >= 0; --z) {
        for (int y = s.ny_ - 1; y >= 0; --y) {
            for (int x = s.nx_ - 1; x >= 0; --x) {
                hand(x, y, z, 1, 0, 0);
                hand(x, y, z, 0, 1, 0);
                hand(x, y, z, 0, 0, 1);
            }
        }
    }
    for (int z = s.nz_ - 1; z >= 0; --z) {
        for (int y = 0; y < s.ny_; ++y) {
            for (int x = s.nx_ - 1; x >= 0; --x) {
                hand(x, y, z, 1, 0, 0);
                hand(x, y, z, 0, -1, 0);
                hand(x, y, z, 0, 0, 1);
            }
        }
    }
    for (int z = 0; z < s.nz_; ++z) {
        for (int y = s.ny_ - 1; y >= 0; --y) {
            for (int x = 0; x < s.nx_; ++x) {
                hand(x, y, z, -1, 0, 0);
                hand(x, y, z, 0, 1, 0);
                hand(x, y, z, 0, 0, -1);
            }
        }
    }
    // The sim's bodies are plain upright rounds; the ice belongs on the real skin. Each hit goes on along the wind to the first of it.
    std::vector<Hit> on = hits;
    for (Hit& h : on) {
        float best = 1.0e9f;
        V3 to = h.at;
        for (const Point& p : skin) {
            const V3 o = iceSub(p.at, h.at);
            const float s1 = iceDot(o, h.way);
            const float off = std::max(0.0f, iceDot(o, o) - s1 * s1) * 9.0f + s1 * s1 * 0.35f;
            if (off < best) {
                best = off;
                to = p.at;
            }
        }
        h.at = to;
    }
    s.thicken(on, true);
    s.spikes_ = iceSpikes(s.numbers_, on, [&s](const V3& p) { return s.tap(s.under_, p); });
    return s;
}

Shape Shape::onWorld(const Numbers& numbers, const V3& low, const V3& high, const Solid& solid, const std::vector<Hit>& hits) {
    Shape s;
    s.numbers_ = numbers;
    const float cell = numbers.cell;
    if (hits.empty() || (high.x - low.x) * (high.y - low.y) * (high.z - low.z) / (cell * cell * cell) > static_cast<float>(kIceMostCells)) {
        return s;
    }
    s.way_ = hits.front().way;
    s.low_ = low;
    s.nx_ = static_cast<int>((high.x - low.x) / cell + 0.5f) + 1;
    s.ny_ = static_cast<int>((high.y - low.y) / cell + 0.5f) + 1;
    s.nz_ = static_cast<int>((high.z - low.z) / cell + 0.5f) + 1;
    s.under_.assign(static_cast<size_t>(s.nx_) * static_cast<size_t>(s.ny_) * static_cast<size_t>(s.nz_), kIceFar);
    for (int z = 0; z < s.nz_; ++z) {
        for (int y = 0; y < s.ny_; ++y) {
            for (int x = 0; x < s.nx_; ++x) {
                s.under_[s.at(x, y, z)] = std::min(kIceFar, solid(s.place(static_cast<float>(x), static_cast<float>(y), static_cast<float>(z))));
            }
        }
    }
    s.thicken(hits, false);
    return s;
}

// Every cell the surface goes through gets one point, in the middle of where it crosses the cell's edges; neighbours are joined up.
Mesh Shape::surface(const std::vector<float>& f, int x0, int y0, int z0, int x1, int y1, int z1) const {
    Mesh out;
    const int wx = x1 - x0, wy = y1 - y0, wz = z1 - z0;
    if (wx < 1 || wy < 1 || wz < 1) {
        return out;
    }
    std::vector<int32_t> which(static_cast<size_t>(wx) * static_cast<size_t>(wy) * static_cast<size_t>(wz), -1);
    const auto w = [&](int x, int y, int z) -> int32_t& { return which[static_cast<size_t>(x - x0) + static_cast<size_t>(wx) * (static_cast<size_t>(y - y0) + static_cast<size_t>(wy) * static_cast<size_t>(z - z0))]; };
    static constexpr int kEdge[12][2] = {{0, 1}, {2, 3}, {4, 5}, {6, 7}, {0, 2}, {1, 3}, {4, 6}, {5, 7}, {0, 4}, {1, 5}, {2, 6}, {3, 7}};
    for (int z = z0; z < z1; ++z) {
        for (int y = y0; y < y1; ++y) {
            for (int x = x0; x < x1; ++x) {
                float v[8];
                int in = 0;
                for (int i = 0; i < 8; ++i) {
                    v[i] = f[at(x + (i & 1), y + ((i >> 1) & 1), z + (i >> 2))];
                    in |= v[i] < 0.0f ? 1 << i : 0;
                }
                if (in == 0 || in == 255) {
                    continue;
                }
                V3 sum;
                int n = 0;
                for (const auto& e : kEdge) {
                    if (((in >> e[0]) & 1) == ((in >> e[1]) & 1)) {
                        continue;
                    }
                    const float t = v[e[0]] / (v[e[0]] - v[e[1]]);
                    const auto mix = [&](int bit) { return static_cast<float>((e[0] >> bit) & 1) * (1.0f - t) + static_cast<float>((e[1] >> bit) & 1) * t; };
                    sum = iceAdd(sum, V3{mix(0), mix(1), mix(2)});
                    ++n;
                }
                const V3 m{sum.x / static_cast<float>(n), sum.y / static_cast<float>(n), sum.z / static_cast<float>(n)};
                Vertex p;
                p.at = place(static_cast<float>(x) + m.x, static_cast<float>(y) + m.y, static_cast<float>(z) + m.z);
                p.normal = iceUnit(V3{(v[1] - v[0]) * (1 - m.y) * (1 - m.z) + (v[3] - v[2]) * m.y * (1 - m.z) + (v[5] - v[4]) * (1 - m.y) * m.z + (v[7] - v[6]) * m.y * m.z,
                                      (v[2] - v[0]) * (1 - m.x) * (1 - m.z) + (v[3] - v[1]) * m.x * (1 - m.z) + (v[6] - v[4]) * (1 - m.x) * m.z + (v[7] - v[5]) * m.x * m.z,
                                      (v[4] - v[0]) * (1 - m.x) * (1 - m.y) + (v[5] - v[1]) * m.x * (1 - m.y) + (v[6] - v[2]) * (1 - m.x) * m.y + (v[7] - v[3]) * m.x * m.y});
                const size_t c = at(x, y, z);
                p.white = white_[c];
                p.deep = std::max(0.0f, under_[c]);
                p.when = when_[c];
                const float e = numbers_.cell;
                const V3 n1 = iceUnit(V3{tap(under_, V3{p.at.x + e, p.at.y, p.at.z}) - tap(under_, V3{p.at.x - e, p.at.y, p.at.z}), tap(under_, V3{p.at.x, p.at.y + e, p.at.z}) - tap(under_, V3{p.at.x, p.at.y - e, p.at.z}),
                                         tap(under_, V3{p.at.x, p.at.y, p.at.z + e}) - tap(under_, V3{p.at.x, p.at.y, p.at.z - e})});
                p.root = iceAdd(p.at, n1, -tap(under_, p.at) - 0.006f);
                w(x, y, z) = static_cast<int32_t>(out.vertices.size());
                out.vertices.push_back(p);
            }
        }
    }
    const auto quad = [&](int32_t a, int32_t b, int32_t c, int32_t d, bool turn) {
        if (a < 0 || b < 0 || c < 0 || d < 0) {
            return;
        }
        if (turn) {
            std::swap(b, d);
        }
        for (const int32_t i : {a, b, c, a, c, d}) {
            out.triangles.push_back(static_cast<uint32_t>(i));
        }
    };
    for (int z = z0; z < z1; ++z) {
        for (int y = y0; y < y1; ++y) {
            for (int x = x0; x < x1; ++x) {
                const bool in = f[at(x, y, z)] < 0.0f;
                if (y > y0 && z > z0 && in != (f[at(x + 1, y, z)] < 0.0f)) {
                    quad(w(x, y - 1, z - 1), w(x, y, z - 1), w(x, y, z), w(x, y - 1, z), !in);
                }
                if (x > x0 && z > z0 && in != (f[at(x, y + 1, z)] < 0.0f)) {
                    quad(w(x - 1, y, z - 1), w(x - 1, y, z), w(x, y, z), w(x, y, z - 1), !in);
                }
                if (x > x0 && y > y0 && in != (f[at(x, y, z + 1)] < 0.0f)) {
                    quad(w(x - 1, y - 1, z), w(x, y - 1, z), w(x, y, z), w(x - 1, y, z), !in);
                }
            }
        }
    }
    return out;
}

Mesh Shape::mesh() const {
    if (field_.empty()) {
        return {};
    }
    Mesh out = surface(field_, 0, 0, 0, nx_ - 1, ny_ - 1, nz_ - 1);
    for (size_t i = 0; i < spikes_.size(); ++i) {
        iceDrawSpike(spikes_[i], numbers_.seed + static_cast<uint32_t>(i) * 7919u, out);
    }
    return out;
}

std::vector<Spike> Shape::spikesOn(const Numbers& numbers, const Solid& solid, const std::vector<Hit>& hits) { return iceSpikes(numbers, hits, solid); }

Mesh Shape::draw(const std::vector<Spike>& spikes, uint32_t seed) {
    Mesh out;
    for (size_t i = 0; i < spikes.size(); ++i) {
        iceDrawSpike(spikes[i], seed + static_cast<uint32_t>(i) * 7919u, out);
    }
    return out;
}

std::vector<Chunk> Shape::shatter(const V3& blow) const {
    std::vector<Chunk> out;
    if (field_.empty()) {
        return out;
    }
    // Only the ice itself: what is inside stays whole. A thin skin of it goes with the pieces, or there would be nothing to cut.
    const auto solidIce = [&](size_t c) { return std::max(field_[c], -(under_[c] + 0.004f)); };
    std::vector<int32_t> ice;
    for (size_t c = 0; c < field_.size(); ++c) {
        if (solidIce(c) < 0.0f) {
            ice.push_back(static_cast<int32_t>(c));
        }
    }
    if (ice.empty()) {
        return out;
    }
    const auto where = [&](int32_t c) { return place(static_cast<float>(c % nx_), static_cast<float>((c / nx_) % ny_), static_cast<float>(c / (nx_ * ny_))); };
    std::vector<V3> seeds;
    const int want = std::max(1, std::min(numbers_.chunks, static_cast<int>(ice.size() / 12)));
    for (int t = 0; t < want * 12 && static_cast<int>(seeds.size()) < want; ++t) {
        const V3 p = where(ice[static_cast<size_t>(iceHash(t, 1, 5, numbers_.seed + 91u) * 0.9999f * static_cast<float>(ice.size()))]);
        const float far = iceLen(iceSub(p, blow));
        const float apart = std::clamp(0.05f + 0.16f * far, 0.06f, 0.24f) * (t > want * 6 ? 0.5f : 1.0f);
        if (std::all_of(seeds.begin(), seeds.end(), [&](const V3& s) { return iceLen(iceSub(s, p)) > apart; })) {
            seeds.push_back(p);
        }
    }
    struct Room { int x0 = 1 << 30, y0 = 1 << 30, z0 = 1 << 30, x1 = -1, y1 = -1, z1 = -1, n = 0; };
    std::vector<Room> rooms(seeds.size());
    for (const int32_t c : ice) {
        const V3 p = where(c);
        size_t best = 0;
        float near = 1.0e9f;
        for (size_t i = 0; i < seeds.size(); ++i) {
            const V3 o = iceSub(p, seeds[i]);
            const float d = iceDot(o, o);
            if (d < near) {
                near = d;
                best = i;
            }
        }
        Room& r = rooms[best];
        const int x = c % nx_, y = (c / nx_) % ny_, z = c / (nx_ * ny_);
        r.x0 = std::min(r.x0, x); r.y0 = std::min(r.y0, y); r.z0 = std::min(r.z0, z);
        r.x1 = std::max(r.x1, x); r.y1 = std::max(r.y1, y); r.z1 = std::max(r.z1, z);
        ++r.n;
    }
    std::vector<std::vector<size_t>> with(seeds.size());
    for (size_t k = 0; k < spikes_.size(); ++k) {
        size_t best = 0;
        for (size_t i = 1; i < seeds.size(); ++i) {
            best = iceLen(iceSub(seeds[i], spikes_[k].root)) < iceLen(iceSub(seeds[best], spikes_[k].root)) ? i : best;
        }
        with[best].push_back(k);
    }
    std::vector<float> f(field_.size(), 1.0f);
    for (size_t i = 0; i < seeds.size(); ++i) {
        Room r = rooms[i];
        if (r.n < 2) {
            continue;
        }
        r.x0 = std::max(0, r.x0 - 2); r.y0 = std::max(0, r.y0 - 2); r.z0 = std::max(0, r.z0 - 2);
        r.x1 = std::min(nx_ - 1, r.x1 + 2); r.y1 = std::min(ny_ - 1, r.y1 + 2); r.z1 = std::min(nz_ - 1, r.z1 + 2);
        for (int z = r.z0; z <= r.z1; ++z) {
            for (int y = r.y0; y <= r.y1; ++y) {
                for (int x = r.x0; x <= r.x1; ++x) {
                    const size_t c = at(x, y, z);
                    float v = solidIce(c);
                    if (x == r.x0 || y == r.y0 || z == r.z0 || x == r.x1 || y == r.y1 || z == r.z1) {
                        v = std::max(v, numbers_.cell * 0.5f);
                    } else if (v < numbers_.cell) {
                        const V3 p = place(static_cast<float>(x), static_cast<float>(y), static_cast<float>(z));
                        for (size_t j = 0; j < seeds.size(); ++j) {
                            if (j != i) {
                                // Flat cracks halfway to each neighbour.
                                const V3 d = iceSub(seeds[j], seeds[i]);
                                const V3 mid = iceAdd(seeds[i], d, 0.5f);
                                v = std::max(v, iceDot(iceSub(p, mid), d) / std::max(1.0e-4f, iceLen(d)) + 0.002f);
                            }
                        }
                    }
                    f[c] = v;
                }
            }
        }
        Chunk k;
        k.mesh = surface(f, r.x0, r.y0, r.z0, r.x1, r.y1, r.z1);
        if (k.mesh.triangles.size() < 12) {
            continue;
        }
        for (const size_t j : with[i]) {
            iceDrawSpike(spikes_[j], numbers_.seed + static_cast<uint32_t>(j) * 7919u, k.mesh);
        }
        for (const Vertex& v : k.mesh.vertices) {
            k.middle = iceAdd(k.middle, v.at, 1.0f / static_cast<float>(k.mesh.vertices.size()));
        }
        float far = 0.0f;
        for (Vertex& v : k.mesh.vertices) {
            v.at = iceSub(v.at, k.middle);
            v.root = V3{};
            v.when = 0.0f;
            far += iceLen(v.at) / static_cast<float>(k.mesh.vertices.size());
        }
        k.size = std::max(0.015f, far);
        k.litres = static_cast<float>(r.n) * numbers_.cell * numbers_.cell * numbers_.cell * 1000.0f;
        out.push_back(std::move(k));
    }
    return out;
}

// ---------------------------------------------------------------------------------------------------------------------
// A place

namespace {

float iceBlockDistance(const FireBlock& b, const V3& p) {
    float inside = -1.0e9f, near = 1.0e9f;
    const int n = b.corners;
    for (int i = 0; i < n; ++i) {
        const size_t j = static_cast<size_t>(i), k = static_cast<size_t>((i + 1) % n);
        const float ex = b.x[k] - b.x[j], ey = b.y[k] - b.y[j], px = p.x - b.x[j], py = p.y - b.y[j];
        const float l = std::max(1.0e-6f, std::hypot(ex, ey));
        inside = std::max(inside, (px * ey - py * ex) / l);
        const float s = std::clamp((px * ex + py * ey) / (l * l), 0.0f, 1.0f);
        near = std::min(near, std::hypot(px - ex * s, py - ey * s));
    }
    const float flat = inside > 0.0f ? near : inside;
    const float high = std::max(b.zMin - p.z, p.z - b.zMax);
    return flat > 0.0f && high > 0.0f ? std::hypot(flat, high) : std::max(flat, high);
}

// What stands within `margin` of a box, and nothing else: each cell then asks only that.
Place iceNear(const Place& site, const V3& low, const V3& high, float margin) {
    Place out = site;
    out.blocks.clear();
    for (const FireBlock& b : site.blocks) {
        float x0 = 1.0e9f, y0 = 1.0e9f, x1 = -1.0e9f, y1 = -1.0e9f;
        for (size_t i = 0; i < b.corners; ++i) {
            x0 = std::min(x0, b.x[i]);
            x1 = std::max(x1, b.x[i]);
            y0 = std::min(y0, b.y[i]);
            y1 = std::max(y1, b.y[i]);
        }
        if (x0 < high.x + margin && x1 > low.x - margin && y0 < high.y + margin && y1 > low.y - margin && b.zMin < high.z + margin && b.zMax > low.z - margin) {
            out.blocks.push_back(b);
        }
    }
    return out;
}

void iceBounds(const std::vector<Hit>& hits, V3& low, V3& high) {
    low = V3{1.0e9f, 1.0e9f, 1.0e9f};
    high = V3{-1.0e9f, -1.0e9f, -1.0e9f};
    for (const Hit& h : hits) {
        low = V3{std::min(low.x, h.at.x), std::min(low.y, h.at.y), std::min(low.z, h.at.z)};
        high = V3{std::max(high.x, h.at.x), std::max(high.y, h.at.y), std::max(high.z, h.at.z)};
    }
}

constexpr float kIceBlock = 1.4f;
constexpr float kIceMargin = 0.45f;

}  // namespace

float distance(const Place& site, const V3& at) {
    float ground = 0.0f;
    if (site.net > 1) {
        const float most = static_cast<float>(site.net) - 1.001f;
        const float gx = std::clamp((at.x - site.x) / site.step, 0.0f, most), gy = std::clamp((at.y - site.y) / site.step, 0.0f, most);
        const int ix = static_cast<int>(gx), iy = static_cast<int>(gy);
        const float fx = gx - static_cast<float>(ix), fy = gy - static_cast<float>(iy);
        const auto height = [&site](int x, int y) { return site.ground[static_cast<size_t>(y * site.net + x)]; };
        ground = (height(ix, iy) * (1.0f - fx) + height(ix + 1, iy) * fx) * (1.0f - fy) + (height(ix, iy + 1) * (1.0f - fx) + height(ix + 1, iy + 1) * fx) * fy;
    }
    float d = at.z - ground;
    for (const FireBlock& b : site.blocks) {
        d = std::min(d, iceBlockDistance(b, at));
    }
    return d;
}

Numbers worldNumbers(uint32_t seed) {
    Numbers n;
    n.cell = 0.035f;
    n.most = 0.07f;
    n.spread = 0.26f;
    n.spikeLong = 0.30f;
    n.spikes = 150;
    n.seed = seed;
    return n;
}

Mesh onSite(const Numbers& numbers, const Place& site, const std::vector<Hit>& all) {
    Mesh out;
    // A lone stray gust leaves only frost, no patch of ice round it.
    std::vector<Hit> hits;
    for (const Hit& h : all) {
        int round = 0;
        for (const Hit& o : all) {
            const V3 d = iceSub(o.at, h.at);
            round += iceDot(d, d) < 0.45f * 0.45f ? 1 : 0;
        }
        if (round >= 4) {
            hits.push_back(h);
        }
    }
    if (hits.empty()) {
        return out;
    }
    const auto put = [&out](const Mesh& m) {
        const uint32_t first = static_cast<uint32_t>(out.vertices.size());
        out.vertices.insert(out.vertices.end(), m.vertices.begin(), m.vertices.end());
        for (const uint32_t i : m.triangles) {
            out.triangles.push_back(first + i);
        }
    };
    V3 low, high;
    iceBounds(hits, low, high);
    std::vector<Hit> near;
    for (float z = low.z - 0.15f; z < high.z + 0.3f; z += kIceBlock) {
        for (float y = low.y - 0.3f; y < high.y + 0.3f; y += kIceBlock) {
            for (float x = low.x - 0.3f; x < high.x + 0.3f; x += kIceBlock) {
                near.clear();
                for (const Hit& h : hits) {
                    if (h.at.x > x - kIceMargin && h.at.y > y - kIceMargin && h.at.z > z - kIceMargin && h.at.x < x + kIceBlock + kIceMargin && h.at.y < y + kIceBlock + kIceMargin &&
                        h.at.z < z + kIceBlock + kIceMargin) {
                        near.push_back(h);
                    }
                }
                if (near.size() < 3) {
                    continue;
                }
                const V3 to{x + kIceBlock + numbers.cell, y + kIceBlock + numbers.cell, z + kIceBlock + numbers.cell};
                const Place here = iceNear(site, V3{x, y, z}, to, 0.2f);
                put(Shape::onWorld(numbers, V3{x, y, z}, to, [&here](const V3& p) { return distance(here, p); }, near).mesh());
            }
        }
    }
    Numbers thorns = numbers;
    thorns.spread = 0.2f;
    const Place here = iceNear(site, low, high, 0.5f);
    put(Shape::draw(Shape::spikesOn(thorns, [&here](const V3& p) { return distance(here, p); }, hits), numbers.seed + 5u));
    return out;
}

Shape pieceOf(const Numbers& numbers, const Place& site, const std::vector<Hit>& hits) {
    if (hits.empty()) {
        return Shape();
    }
    V3 low, high;
    iceBounds(hits, low, high);
    // A door or a crate, never a whole house front: the field stays small.
    const V3 from{std::max(low.x - 0.15f, high.x - 2.6f), std::max(low.y - 0.15f, high.y - 2.6f), std::max(low.z - 0.15f, high.z - 3.0f)};
    const V3 to{high.x + 0.15f, high.y + 0.15f, high.z + 0.15f};
    const Place here = iceNear(site, from, to, 0.2f);
    return Shape::onWorld(numbers, from, to, [&here](const V3& p) { return distance(here, p); }, hits);
}

Shape onFeet(Numbers numbers, const std::vector<Point>& skin, const V3& from, float high, float size, const std::function<float(float x, float y)>& ground) {
    const uint32_t seed = numbers.seed;
    std::vector<Point> under;
    std::vector<V3> soles;
    for (const Point& p : skin) {
        const float over = p.at.z - ground(p.at.x, p.at.y);
        // How far up it has climbed: here a tongue, there hardly at all.
        const V3 q{p.at.x * 14.0f / size, p.at.y * 14.0f / size, p.at.z * 3.0f / size};
        if (over < high * (0.40f + 0.62f * iceLumps(q, seed + 3u))) {
            under.push_back(p);
        }
        if (over < 0.16f * high + p.fat) {
            soles.push_back(p.at);
        }
    }
    if (under.empty() || soles.empty()) {
        return Shape();
    }
    // The ground round the soles, as far as the sheet goes: its rim is torn.
    const float wide = 0.20f * size;
    const float step = std::max(numbers.cell * 1.5f, 0.02f * size);
    V3 low = soles.front(), top = low;
    for (const V3& p : soles) {
        low = V3{std::min(low.x, p.x), std::min(low.y, p.y), 0.0f};
        top = V3{std::max(top.x, p.x), std::max(top.y, p.y), 0.0f};
    }
    std::vector<Hit> hits;
    const auto away = [&from](const V3& p, float rise) {
        const V3 o = iceUnit(V3{p.x - from.x, p.y - from.y, 0.0f});
        return iceUnit(V3{o.x, o.y, rise});
    };
    const size_t every = std::max<size_t>(1, soles.size() / 260);
    int number = 0;
    for (float y = low.y - wide * 1.5f; y <= top.y + wide * 1.5f; y += step) {
        for (float x = low.x - wide * 1.5f; x <= top.x + wide * 1.5f; x += step) {
            float near = 1.0e9f;
            V3 sole;
            for (size_t i = 0; i < soles.size(); i += every) {
                const float dx = x - soles[i].x, dy = y - soles[i].y;
                if (dx * dx + dy * dy < near) {
                    near = dx * dx + dy * dy;
                    sole = soles[i];
                }
            }
            near = std::sqrt(near);
            const float rim = wide * (0.35f + 1.15f * iceLumps(V3{x * 7.0f / size, y * 7.0f / size, 1.5f}, seed + 9u));
            if (near > rim) {
                continue;
            }
            Point p;
            p.at = V3{x, y, ground(x, y) - step * 0.75f};
            p.fat = step * 0.95f;
            under.push_back(p);
            if (iceHash(number++, 1, 5, seed) < 0.16f) {
                // Out from the foot as much as from where the cold came: a crown round each.
                const V3 out = iceUnit(V3{x - sole.x, y - sole.y, 0.0f}), on = away(p.at, 0.0f);
                hits.push_back(Hit{V3{x, y, p.at.z + p.fat}, iceUnit(V3{out.x + 0.8f * on.x, out.y + 0.8f * on.y, 0.75f}), 0.55f + 0.45f * (1.0f - near / rim), 0.10f + 0.20f * near / wide});
            }
        }
    }
    const size_t climbs = std::max<size_t>(1, skin.size() / 90);
    for (size_t i = 0; i < under.size(); ++i) {
        const V3& p = under[i].at;
        const float over = p.z - ground(p.x, p.y);
        if (over > 0.0f && iceHash(static_cast<int>(i), 2, 6, seed) < 1.0f / static_cast<float>(climbs)) {
            const float up = std::clamp(over / high, 0.0f, 1.0f);
            hits.push_back(Hit{p, away(p, 0.5f), 1.0f - 0.65f * up, 0.05f + 0.32f * up});
        }
    }
    numbers.most *= 1.10f;
    numbers.spikes = std::min(numbers.spikes, 52);
    numbers.spikeLong *= 0.72f;
    return Shape::onBody(numbers, under, hits, away(V3{0.5f * (low.x + top.x), 0.5f * (low.y + top.y), 0.0f}, 0.25f));
}

Mesh onRing(uint32_t seed, float radius, float speed, const std::function<bool(float x, float y)>& free, const std::function<float(float x, float y)>& ground) {
    std::vector<Spike> spikes;
    // One spot for every so much ground, jittered, so that none stands on another and there are no rows.
    constexpr float kApart = 1.25f;
    const int half = static_cast<int>(std::ceil(radius / kApart));
    for (int j = -half; j <= half; ++j) {
        for (int i = -half; i <= half; ++i) {
            const auto luck = [&](int n) { return iceHash(i, j, n, seed); };
            const float x = kApart * (static_cast<float>(i) + 0.9f * (luck(1) - 0.5f)), y = kApart * (static_cast<float>(j) + 0.9f * (luck(2) - 0.5f));
            const float d = std::sqrt(x * x + y * y);
            const float out = d / std::max(0.1f, radius);
            // Few near the middle, a hedge of them where it ends.
            if (d < 1.1f || out > 0.97f || luck(3) > 0.14f + 0.80f * out * out || !free(x, y)) {
                continue;
            }
            const float wx = x / d, wy = y / d;
            const float tall = (0.34f + 0.46f * luck(4)) * (0.50f + 0.65f * out);
            const int many = 4 + static_cast<int>(3.99f * luck(5));
            for (int n = 0; n < many; ++n) {
                const float turn = 6.2831853f * iceHash(i * 31 + n, j, 6, seed), off = n == 0 ? 0.0f : 0.07f + 0.17f * iceHash(i * 31 + n, j, 7, seed);
                const float ox = off * std::cos(turn), oy = off * std::sin(turn);
                const float high = tall * (n == 0 ? 1.0f : 0.35f + 0.45f * iceHash(i * 31 + n, j, 8, seed));
                const float lean = 0.35f + 0.35f * iceHash(i * 31 + n, j, 9, seed);
                Spike s;
                s.root = V3{x + ox, y + oy, ground(x + ox, y + oy) - 0.03f};
                const V3 way = iceUnit(V3{lean * wx + 2.2f * ox, lean * wy + 2.2f * oy, 1.0f});
                s.tip = iceAdd(s.root, way, high + 0.03f);
                s.fat = 0.125f * high + 0.014f;
                s.when = kRingClock * (std::max(0.0f, d / std::max(1.0f, speed) - 0.13f) + 0.04f * iceHash(i * 31 + n, j, 10, seed));
                spikes.push_back(s);
            }
        }
    }
    Mesh out = Shape::draw(spikes, seed);
    for (Vertex& v : out.vertices) {
        v.white = std::min(1.0f, 0.42f + 1.5f * v.white);  // frosted all over, not clear: it is made of cold air
    }
    return out;
}

}  // namespace colony::ice
