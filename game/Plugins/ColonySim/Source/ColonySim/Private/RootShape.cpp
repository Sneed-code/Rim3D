#include "ColonySim/RootShape.h"

#include <algorithm>
#include <cmath>
#include <limits>
#include <utility>

// Roots that bind a body: docs/design/abilities.md "Entangling roots".

namespace colony::roots {

namespace {

constexpr float kRootPi = 3.14159265f;
constexpr float kRootManLitres = 134.0f;  // the room a clothed man takes up: size 1
constexpr int kRootCells = 520000;        // the most places the distances are worked out for
constexpr float kRootSnug = 0.985f;       // of its own thickness a root keeps off the skin: it presses into it by a hair

V3 operator+(const V3& a, const V3& b) { return {a.x + b.x, a.y + b.y, a.z + b.z}; }
V3 operator-(const V3& a, const V3& b) { return {a.x - b.x, a.y - b.y, a.z - b.z}; }
V3 operator*(const V3& a, float s) { return {a.x * s, a.y * s, a.z * s}; }
float dot(const V3& a, const V3& b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
V3 cross(const V3& a, const V3& b) { return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x}; }
float len(const V3& a) { return std::sqrt(dot(a, a)); }
V3 unit(const V3& a, const V3& other = {0, 0, 1}) {
    const float l = len(a);
    return l > 1.0e-6f ? a * (1.0f / l) : other;
}
V3 lerp(const V3& a, const V3& b, float u) { return a + (b - a) * u; }
float ease(float u) {
    u = std::clamp(u, 0.0f, 1.0f);
    return u * u * (3.0f - 2.0f * u);
}

struct Dice {
    uint32_t s;
    explicit Dice(uint32_t seed) : s((seed ^ 0x9e3779b9u) * 2654435761u | 1u) {
        for (int i = 0; i < 4; ++i) {
            next();
        }
    }
    float next() {
        s ^= s << 13;
        s ^= s >> 17;
        s ^= s << 5;
        return static_cast<float>(s & 0xffffffu) / 16777216.0f;
    }
    float between(float a, float b) { return a + (b - a) * next(); }
};

// A slow wander between -1 and 1, its own for each seed.
float wander(float t, uint32_t seed) {
    const float k = static_cast<float>(seed % 1009u) * 0.6180f;
    return 0.52f * std::sin(t + k) + 0.31f * std::sin(t * 2.17f + 2.3f * k) + 0.17f * std::sin(t * 4.31f + 4.1f * k);
}

// How far every place round a body is from it.
class Field {
public:
    bool build(const std::vector<Skin>& skin, float margin, const Ground& ground) {
        low_ = {1.0e9f, 1.0e9f, 1.0e9f};
        V3 high{-1.0e9f, -1.0e9f, -1.0e9f};
        for (const Skin& s : skin) {
            low_ = {std::min(low_.x, s.at.x), std::min(low_.y, s.at.y), std::min(low_.z, s.at.z)};
            high = {std::max(high.x, s.at.x), std::max(high.y, s.at.y), std::max(high.z, s.at.z)};
        }
        boxLow = low_;
        boxHigh = high;
        const V3 pad{margin, margin, margin};
        low_ = low_ - pad;
        high = high + pad;
        const V3 room = high - low_;
        cell_ = std::max(0.012f, std::cbrt(room.x * room.y * room.z / static_cast<float>(kRootCells)));
        nx_ = static_cast<int>(room.x / cell_) + 2;
        ny_ = static_cast<int>(room.y / cell_) + 2;
        nz_ = static_cast<int>(room.z / cell_) + 2;
        const size_t count = static_cast<size_t>(nx_) * static_cast<size_t>(ny_) * static_cast<size_t>(nz_);
        // The nearest point of the skin, for each place: first the cells that hold one, then handed on from neighbour to neighbour.
        near_.assign(count, -1);
        for (size_t i = 0; i < skin.size(); ++i) {
            const V3 g = (skin[i].at - low_) * (1.0f / cell_);
            const size_t c = index(static_cast<int>(g.x + 0.5f), static_cast<int>(g.y + 0.5f), static_cast<int>(g.z + 0.5f));
            if (near_[c] < 0 || gap(c, skin[i].at) < gap(c, skin[static_cast<size_t>(near_[c])].at)) {
                near_[c] = static_cast<int>(i);
            }
        }
        spread(skin);
        far_.resize(count);
        for (size_t c = 0; c < count; ++c) {
            far_[c] = near_[c] < 0 ? 9.0f : std::sqrt(gap(c, skin[static_cast<size_t>(near_[c])].at));
        }
        // What the outside air can't get to is the body. The air comes through no gap narrower than twice `wide` (a sleeve, the seam of
        // two plates), and from there a little farther, up to the skin itself.
        const float wide = std::max(0.030f, 1.7f * cell_);
        const float shut = std::max(0.013f, 0.95f * cell_);
        std::vector<uint8_t> air(count, 0);
        std::vector<int> open;
        const auto take = [&](int x, int y, int z) {
            if (x < 0 || y < 0 || z < 0 || x >= nx_ || y >= ny_ || z >= nz_) {
                return;
            }
            const size_t c = index(x, y, z);
            if (air[c] == 0 && far_[c] > wide) {
                air[c] = 1;
                open.push_back(static_cast<int>(c));
            }
        };
        take(0, 0, nz_ - 1);
        while (!open.empty()) {
            const int c = open.back();
            open.pop_back();
            const int x = c % nx_, y = (c / nx_) % ny_, z = c / (nx_ * ny_);
            take(x - 1, y, z);
            take(x + 1, y, z);
            take(x, y - 1, z);
            take(x, y + 1, z);
            take(x, y, z - 1);
            take(x, y, z + 1);
        }
        for (uint8_t round = 1; round <= 2; ++round) {
            for (int z = 1; z + 1 < nz_; ++z) {
                for (int y = 1; y + 1 < ny_; ++y) {
                    for (int x = 1; x + 1 < nx_; ++x) {
                        const size_t c = index(x, y, z);
                        const auto from = [&](size_t n) { return air[n] != 0 && air[n] <= round; };
                        if (air[c] == 0 && far_[c] > shut && (from(index(x - 1, y, z)) || from(index(x + 1, y, z)) || from(index(x, y - 1, z)) || from(index(x, y + 1, z)) || from(index(x, y, z - 1)) || from(index(x, y, z + 1)))) {
                            air[c] = static_cast<uint8_t>(round + 1);
                        }
                    }
                }
            }
        }
        size_t in = 0;
        for (size_t c = 0; c < count; ++c) {
            if (air[c] == 0 && far_[c] > shut) {
                far_[c] = -far_[c];
                ++in;
            } else if (air[c] == 0) {
                in += 1;
            }
        }
        litres = static_cast<float>(in) * cell_ * cell_ * cell_ * 1000.0f;
        (void)ground;
        return in > 0;
    }

    // The hull: the body with every hollow narrower than twice `reach` stretched over. What is thinner than twice `thin` (horns,
    // spikes, tufts of hair) doesn't hold it out: a root closes on what is under that, and only goes round the thin thing itself.
    // What it stands on counts whole, however thin: only the upper half is treated so.
    void tighten(float reach, float thin) {
        const size_t count = far_.size();
        // How deep each place lies in the body grown by `reach`, from the places just outside that.
        std::vector<int> from(count, -1);
        for (size_t c = 0; c < count; ++c) {
            if (far_[c] >= reach) {
                from[c] = static_cast<int>(c);
            }
        }
        std::swap(from, near_);
        spreadCells();
        std::swap(from, near_);
        hull_.resize(count);
        for (size_t c = 0; c < count; ++c) {
            if (far_[c] >= reach || from[c] < 0) {
                hull_[c] = far_[c];
                continue;
            }
            const float depth = std::sqrt(gap(c, place(static_cast<size_t>(from[c]))));
            // (The nearest place outside lies up to a cell past the true edge: its own distance says by how much.)
            hull_[c] = std::min(far_[c], far_[static_cast<size_t>(from[c])] - depth);
        }
        for (int i = 0; i < 2; ++i) {
            blur(hull_);
        }
        for (size_t c = 0; c < count; ++c) {
            hull_[c] = std::min(hull_[c], far_[c]);
        }
        std::vector<int> deep(count, -1);
        thin = std::max(thin, 1.05f * cell_);
        size_t held = 0;
        for (size_t c = 0; c < count; ++c) {
            if (hull_[c] <= -thin) {
                deep[c] = static_cast<int>(c);
                ++held;
            }
        }
        if (held > 0) {
            const std::vector<float> was = hull_;
            std::swap(deep, near_);
            spreadCells();
            std::swap(deep, near_);
            for (size_t c = 0; c < count; ++c) {
                const float upper = ease(((place(c).z - boxLow.z) / std::max(0.05f, boxHigh.z - boxLow.z) - 0.42f) / 0.13f);
                if (deep[c] >= 0 && upper > 0.0f) {
                    const float stout = std::max(was[c], std::sqrt(gap(c, place(static_cast<size_t>(deep[c])))) + was[static_cast<size_t>(deep[c])]);
                    hull_[c] = was[c] + (stout - was[c]) * upper;
                }
            }
        }
        blur(hull_);
        body_ = hull_;
    }

    // A root lies there now: later ones ride over it.
    void lay(const V3& a, const V3& b, float fat) {
        const float round = fat * 2.6f + 2.0f * cell_;
        const V3 lo{std::min(a.x, b.x) - round, std::min(a.y, b.y) - round, std::min(a.z, b.z) - round};
        const V3 hi{std::max(a.x, b.x) + round, std::max(a.y, b.y) + round, std::max(a.z, b.z) + round};
        const V3 l = (lo - low_) * (1.0f / cell_), h = (hi - low_) * (1.0f / cell_);
        const V3 ab = b - a;
        const float ll = std::max(1.0e-8f, dot(ab, ab));
        const float soft = fat * 1.6f;
        for (int z = std::max(0, static_cast<int>(l.z)); z <= std::min(nz_ - 1, static_cast<int>(h.z) + 1); ++z) {
            for (int y = std::max(0, static_cast<int>(l.y)); y <= std::min(ny_ - 1, static_cast<int>(h.y) + 1); ++y) {
                for (int x = std::max(0, static_cast<int>(l.x)); x <= std::min(nx_ - 1, static_cast<int>(h.x) + 1); ++x) {
                    const size_t c = index(x, y, z);
                    const V3 p = place(c);
                    const float u = std::clamp(dot(p - a, ab) / ll, 0.0f, 1.0f);
                    const float d = len(p - (a + ab * u)) - fat;
                    far_[c] = std::min(far_[c], d);
                    const float k = std::max(soft - std::fabs(hull_[c] - d), 0.0f) / soft;
                    hull_[c] = std::min(hull_[c], d) - k * k * soft * 0.25f;
                }
            }
        }
    }

    float far(const V3& p) const { return tap(far_, p); }
    float hull(const V3& p) const { return tap(hull_, p); }
    V3 slope(const V3& p) const {
        const float e = cell_ * 1.25f;
        return unit({hull({p.x + e, p.y, p.z}) - hull({p.x - e, p.y, p.z}), hull({p.x, p.y + e, p.z}) - hull({p.x, p.y - e, p.z}), hull({p.x, p.y, p.z + e}) - hull({p.x, p.y, p.z - e})});
    }
    // The body's own hull, without the roots.
    float body(const V3& p) const { return tap(body_, p); }
    V3 away(const V3& p) const {
        const float e = cell_ * 1.25f;
        return unit({body({p.x + e, p.y, p.z}) - body({p.x - e, p.y, p.z}), body({p.x, p.y + e, p.z}) - body({p.x, p.y - e, p.z}), body({p.x, p.y, p.z + e}) - body({p.x, p.y, p.z - e})});
    }
    V3 steep(const V3& p) const {
        const float e = cell_;
        return unit({far({p.x + e, p.y, p.z}) - far({p.x - e, p.y, p.z}), far({p.x, p.y + e, p.z}) - far({p.x, p.y - e, p.z}), far({p.x, p.y, p.z + e}) - far({p.x, p.y, p.z - e})});
    }
    // The point of the skin nearest to a place.
    int nearest(const V3& p) const {
        const V3 g = (p - low_) * (1.0f / cell_);
        return near_[index(std::clamp(static_cast<int>(g.x + 0.5f), 0, nx_ - 1), std::clamp(static_cast<int>(g.y + 0.5f), 0, ny_ - 1), std::clamp(static_cast<int>(g.z + 0.5f), 0, nz_ - 1))];
    }
    // Off the skin itself, not off the net of distances, which is coarse round a big body: how far `p` must move to be `fat` away.
    V3 clear(const V3& p, float fat, const std::vector<Skin>& skin) const {
        const V3 g = (p - low_) * (1.0f / cell_);
        const int x = static_cast<int>(g.x + 0.5f), y = static_cast<int>(g.y + 0.5f), z = static_cast<int>(g.z + 0.5f);
        int best = -1;
        float least = 1.0e9f;
        for (int k = std::max(0, z - 1); k <= std::min(nz_ - 1, z + 1); ++k) {
            for (int j = std::max(0, y - 1); j <= std::min(ny_ - 1, y + 1); ++j) {
                for (int i = std::max(0, x - 1); i <= std::min(nx_ - 1, x + 1); ++i) {
                    const int n = near_[index(i, j, k)];
                    if (n < 0 || n == best) {
                        continue;
                    }
                    const V3 d = p - skin[static_cast<size_t>(n)].at;
                    if (dot(d, d) < least) {
                        least = dot(d, d);
                        best = n;
                    }
                }
            }
        }
        const float gone = std::sqrt(least);
        if (best < 0 || gone >= fat) {
            return {};
        }
        const V3 out = steep(p);
        const V3 d = unit(p - skin[static_cast<size_t>(best)].at, out);
        return dot(d, out) > 0.0f ? d * (fat - gone) : out * (fat + gone);
    }
    // How much skin there is, square metres.
    float skinArea() const {
        size_t on = 0;
        for (const float d : hull_) {
            on += std::fabs(d - cell_) < 0.5f * cell_ ? 1u : 0u;
        }
        return static_cast<float>(on) * cell_ * cell_;
    }
    float cell() const { return cell_; }

    V3 boxLow, boxHigh;
    float litres = 0.0f;

private:
    size_t index(int x, int y, int z) const { return static_cast<size_t>(x) + static_cast<size_t>(nx_) * (static_cast<size_t>(y) + static_cast<size_t>(ny_) * static_cast<size_t>(z)); }
    V3 place(size_t c) const {
        const int i = static_cast<int>(c);
        return {low_.x + static_cast<float>(i % nx_) * cell_, low_.y + static_cast<float>((i / nx_) % ny_) * cell_, low_.z + static_cast<float>(i / (nx_ * ny_)) * cell_};
    }
    float gap(size_t c, const V3& to) const {
        const V3 d = place(c) - to;
        return dot(d, d);
    }
    template <typename Where>
    void sweep(const Where& where) {
        // Two passes over the whole block, there and back, each cell asking the neighbours that were done before it.
        static constexpr int kBefore[13][3] = {{-1, 0, 0}, {0, -1, 0}, {0, 0, -1}, {-1, -1, 0}, {1, -1, 0}, {-1, 0, -1}, {1, 0, -1}, {0, -1, -1}, {0, 1, -1}, {-1, -1, -1}, {1, -1, -1}, {-1, 1, -1}, {1, 1, -1}};
        for (int pass = 0; pass < 3; ++pass) {
            const int way = pass == 1 ? -1 : 1;
            for (int k = 0; k < nz_; ++k) {
                const int z = way > 0 ? k : nz_ - 1 - k;
                for (int j = 0; j < ny_; ++j) {
                    const int y = way > 0 ? j : ny_ - 1 - j;
                    for (int i = 0; i < nx_; ++i) {
                        const int x = way > 0 ? i : nx_ - 1 - i;
                        const size_t c = index(x, y, z);
                        const V3 p = place(c);
                        float best = near_[c] < 0 ? std::numeric_limits<float>::max() : dot(p - where(near_[c]), p - where(near_[c]));
                        for (const auto& b : kBefore) {
                            const int nx = x + b[0] * way, ny = y + b[1] * way, nz = z + b[2] * way;
                            if (nx < 0 || ny < 0 || nz < 0 || nx >= nx_ || ny >= ny_ || nz >= nz_) {
                                continue;
                            }
                            const int n = near_[index(nx, ny, nz)];
                            if (n < 0 || n == near_[c]) {
                                continue;
                            }
                            const V3 d = p - where(n);
                            const float g = dot(d, d);
                            if (g < best) {
                                best = g;
                                near_[c] = n;
                            }
                        }
                    }
                }
            }
        }
    }
    void spread(const std::vector<Skin>& skin) {
        sweep([&skin](int i) { return skin[static_cast<size_t>(i)].at; });
    }
    void spreadCells() {
        sweep([this](int i) { return place(static_cast<size_t>(i)); });
    }
    void blur(std::vector<float>& f) const {
        const std::vector<float> was = f;
        for (int z = 1; z + 1 < nz_; ++z) {
            for (int y = 1; y + 1 < ny_; ++y) {
                for (int x = 1; x + 1 < nx_; ++x) {
                    const size_t c = index(x, y, z);
                    f[c] = 0.4f * was[c] + 0.1f * (was[index(x - 1, y, z)] + was[index(x + 1, y, z)] + was[index(x, y - 1, z)] + was[index(x, y + 1, z)] + was[index(x, y, z - 1)] + was[index(x, y, z + 1)]);
                }
            }
        }
    }
    float tap(const std::vector<float>& f, const V3& at) const {
        const V3 g = (at - low_) * (1.0f / cell_);
        // Past the edge of the block: as far as the edge, and on from there.
        const float x = std::clamp(g.x, 0.0f, static_cast<float>(nx_) - 1.001f), y = std::clamp(g.y, 0.0f, static_cast<float>(ny_) - 1.001f), z = std::clamp(g.z, 0.0f, static_cast<float>(nz_) - 1.001f);
        const float past = len(V3{g.x - x, g.y - y, g.z - z}) * cell_;
        const int i = static_cast<int>(x), j = static_cast<int>(y), k = static_cast<int>(z);
        const float u = x - static_cast<float>(i), v = y - static_cast<float>(j), w = z - static_cast<float>(k);
        const auto row = [&](int b, int c) { return f[index(i, b, c)] * (1.0f - u) + f[index(i + 1, b, c)] * u; };
        return (row(j, k) * (1.0f - v) + row(j + 1, k) * v) * (1.0f - w) + (row(j, k + 1) * (1.0f - v) + row(j + 1, k + 1) * v) * w + past;
    }

    V3 low_;
    float cell_ = 0.02f;
    int nx_ = 0, ny_ = 0, nz_ = 0;
    std::vector<int> near_;
    std::vector<float> far_;   // from the skin, and from the roots laid so far
    std::vector<float> hull_;  // from the hull, the same
    std::vector<float> body_;  // from the hull, the body's alone
};

}  // namespace

float Ground::at(float px, float py) const {
    if (net < 2 || height.size() < static_cast<size_t>(net) * static_cast<size_t>(net)) {
        return 0.0f;
    }
    const float most = static_cast<float>(net) - 1.001f;
    const float gx = std::clamp((px - x) / step, 0.0f, most), gy = std::clamp((py - y) / step, 0.0f, most);
    const int i = static_cast<int>(gx), j = static_cast<int>(gy);
    const float u = gx - static_cast<float>(i), v = gy - static_cast<float>(j);
    const auto h = [&](int a, int b) { return height[static_cast<size_t>(b) * static_cast<size_t>(net) + static_cast<size_t>(a)]; };
    return (h(i, j) * (1 - u) + h(i + 1, j) * u) * (1 - v) + (h(i, j + 1) * (1 - u) + h(i + 1, j + 1) * u) * v;
}

Bundle Bundle::wrap(const Numbers& numbers, const std::vector<Skin>& skin, const Ground& ground) {
    Bundle b;
    b.numbers_ = numbers;
    b.ground_ = ground;
    if (skin.size() < 8) {
        return b;
    }
    V3 lo{1.0e9f, 1.0e9f, 1.0e9f}, hi{-1.0e9f, -1.0e9f, -1.0e9f}, mid;
    for (const Skin& s : skin) {
        lo = {std::min(lo.x, s.at.x), std::min(lo.y, s.at.y), std::min(lo.z, s.at.z)};
        hi = {std::max(hi.x, s.at.x), std::max(hi.y, s.at.y), std::max(hi.z, s.at.z)};
        mid = mid + s.at;
    }
    mid = mid * (1.0f / static_cast<float>(skin.size()));
    const float rough = std::max(0.2f, std::cbrt((hi.x - lo.x) * (hi.y - lo.y) * (hi.z - lo.z)) / 0.85f);  // about how big, before its room is known
    Field field;
    if (!field.build(skin, 0.13f * std::min(rough, 3.0f) + 0.03f, ground)) {
        return b;
    }
    const float size = std::clamp(std::cbrt(field.litres / kRootManLitres), 0.22f, 5.0f);
    b.size_ = size;
    field.tighten(0.045f * std::pow(size, 0.75f), 0.014f * std::pow(size, 0.8f));

    // The way it is longest, along the ground.
    float cxx = 0.0f, cyy = 0.0f, cxy = 0.0f;
    for (const Skin& s : skin) {
        const float dx = s.at.x - mid.x, dy = s.at.y - mid.y;
        cxx += dx * dx;
        cyy += dy * dy;
        cxy += dx * dy;
    }
    const float turn = 0.5f * std::atan2(2.0f * cxy, cxx - cyy);
    const V3 lengthwise{std::cos(turn), std::sin(turn), 0.0f};
    const V3 across{-lengthwise.y, lengthwise.x, 0.0f};
    float l0 = 1.0e9f, l1 = -1.0e9f, w0 = 1.0e9f, w1 = -1.0e9f;
    for (const Skin& s : skin) {
        const float l = dot(s.at - mid, lengthwise), w = dot(s.at - mid, across);
        l0 = std::min(l0, l);
        l1 = std::max(l1, l);
        w0 = std::min(w0, w);
        w1 = std::max(w1, w);
    }
    const float tall = std::max(0.05f, hi.z - lo.z);
    // Whoever stands upright is wound round and round; whoever is long is bound over the back as well, the longer the more.
    const float over = std::clamp((l1 - l0) / tall - 0.62f, 0.0f, 0.72f);

    const float arch = size > 1.0f ? std::pow(size, 0.45f) : size;  // how high the bow is in which they come over to it

    Dice dice(numbers.seed);
    const float thick = 0.022f * std::pow(size, 0.78f);
    const float stride = std::max(0.55f * thick * 2.0f, field.cell() * 1.1f) / std::clamp(0.55f + 0.45f * numbers.fine, 0.4f, 1.0f);
    const float skinArea = field.skinArea();
    const float longMost = std::clamp(3.1f * std::sqrt(skinArea / 1.9f), 0.5f, 14.0f);  // of one that goes round a man
    const int count = std::clamp(static_cast<int>(std::lround(numbers.cover * skinArea / (1.55f * thick * longMost))), 9, 30);

    // Goes on from `p` the way of `v` over the hull. `climb`: how steeply it winds upward; `loop`: over the back, round the long way.
    struct Course {
        V3 p, v;
        float fat0 = 0.02f, fat1 = 0.006f;
        float length = 1.0f;
        float climb = 0.4f;
        float side = 1.0f;
        float topZ = 1.0e9f;
        bool loop = false;
        bool free = false;   // still on its way to the body
        bool curls = false;  // its tip stands off
        uint32_t seed = 1;
    };
    const auto fatAt = [](const Course& c, float u, float along) {
        const float body = c.fat1 + (c.fat0 - c.fat1) * std::pow(std::max(0.0f, 1.0f - u), 0.72f);
        const float knobs = 1.0f + 0.13f * wander(along / (c.fat0 * 5.5f), c.seed) + 0.07f * wander(along / (c.fat0 * 1.9f), c.seed + 77u);
        return body * knobs * (1.0f - 0.55f * ease((u - 0.93f) / 0.07f));
    };
    const auto grow = [&](Course c, float pace) {
        std::vector<Knot> out;
        const float step = std::max(stride * std::clamp(c.fat0 / thick, 0.35f, 1.0f), 0.004f);
        float gone = 0.0f;
        bool buried = c.free;
        bool down = false;
        float touched = -1.0f;
        const float slack = std::max(0.10f * arch, 6.0f * thick);
        for (int i = 0; i < 900 && gone < c.length; ++i) {
            const float u = gone / c.length;
            const float fat = fatAt(c, u, gone);
            const float hull = field.hull(c.p);
            // Too far out on top of other roots, or still on its way: the body leads it, not they.
            const bool astray = (c.free && touched < 0.0f) || field.body(c.p) > 4.0f * thick;
            const V3 n = astray ? field.away(c.p) : field.slope(c.p);
            Knot k;
            k.at = c.p;
            k.out = n;
            k.fat = fat;
            k.along = gone;
            k.when = gone / pace;
            k.hold = touched < 0.0f ? 0.0f : 1.0f;
            out.push_back(k);
            const float floor = ground.at(c.p.x, c.p.y);
            buried = buried && c.p.z < floor + fat;
            V3 want;
            const float drift = wander(gone / (0.24f * std::max(size, 0.4f)), c.seed + 13u) + 0.55f * wander(gone / (4.2f * c.fat0), c.seed + 29u);
            if (c.free && touched < 0.0f) {
                // Out of the ground first, then over to it in a bow.
                const float bow = ease((gone - 0.12f * arch) / (0.42f * arch));
                const V3 round = unit(cross(V3{0, 0, 1}, n), across) * c.side;
                want = unit(V3{0, 0, 1} * (1.15f - 1.05f * bow) + n * (-0.35f - 1.1f * bow) + round * (0.25f + 0.35f * bow));
                if (hull < fat * 1.7f && field.body(c.p) < fat * 1.7f + 2.0f * thick) {
                    touched = gone;
                }
            } else {
                const V3 round = c.loop ? cross(lengthwise, n) * c.side : cross(V3{0, 0, 1}, n) * c.side;
                const V3 on = c.loop ? lengthwise - n * dot(lengthwise, n) : V3{0, 0, 1} - n * n.z;
                float rise = c.climb + 0.34f * drift;
                if (!c.loop && c.p.z > c.topZ) {
                    // High enough: down again on a slant, not round and round like the hoop of a barrel.
                    rise = std::min(rise, 0.45f * drift - 0.85f * std::min(1.0f, (c.p.z - c.topZ) / (0.14f * tall)));
                }
                // Where the surface gives no lead (the crown, a belly) it goes on as it went.
                want = unit(round * std::cos(rise) + on * std::sin(rise) + c.v * (0.35f + 0.9f * (1.0f - std::min(1.0f, len(round) * 1.4f))), c.v);
                want = unit(want - n * dot(want, n), c.v);
                // One that comes down to the ground on the far side goes back into it: that end is tied down too.
                if (c.loop && gone > c.length * 0.30f && c.p.z < floor + 0.30f * size && c.v.z < -0.25f) {
                    down = true;
                }
                if (down) {
                    want = unit(want * 0.5f + V3{0, 0, -1.0f} + n * 0.12f);
                }
            }
            const float bend = c.free && touched < 0.0f ? 0.34f : 0.42f;
            c.v = unit(lerp(c.v, want, bend), want);
            V3 p = c.p + c.v * step;
            const float stand = c.curls ? 2.2f * c.fat0 * ease((u - 0.80f) / 0.2f) + 0.9f * fat * ease((u - 0.88f) / 0.1f) * std::sin(gone / (2.2f * c.fat0)) : 0.0f;
            if ((!c.free || touched >= 0.0f) && !down) {
                // On the hull, its own thickness off it.
                for (int j = 0; j < 2; ++j) {
                    const float off = field.hull(p) - (fat * kRootSnug + std::max(0.0f, stand));
                    p = p - (astray && off > 0.0f ? field.away(p) : field.slope(p)) * std::clamp(off, -1.2f * step, 0.7f * step);
                }
            }
            for (int j = 0; j < 3; ++j) {
                // Never into the skin itself, or into a root that was there before.
                const float off = field.far(p) - fat * kRootSnug;
                if (off >= 0.0f) {
                    break;
                }
                p = p - field.steep(p) * (off - 0.0005f);
            }
            const float under = ground.at(p.x, p.y);
            if (!buried && !down && p.z < under + 0.6f * fat) {
                p.z = under + 0.6f * fat;
            }
            const float went = len(p - c.p);
            if (went < 0.15f * step) {
                break;  // nowhere to go
            }
            c.v = unit(lerp(c.v, (p - c.p) * (1.0f / went), 0.6f), c.v);
            c.p = p;
            gone += went;
            // One that lost its hold (past a toe, off the end of a horn) doesn't grow on into the air: it ends where it still lay on them.
            if (touched >= 0.0f && !down && field.body(p) > slack) {
                while (out.size() > 1 && field.body(out.back().at) > 0.5f * slack) {
                    out.pop_back();
                }
                break;
            }
            if (c.free && touched < 0.0f && gone > 2.2f * arch + 0.5f * tall) {
                out.clear();  // it never got to them
                break;
            }
            if (down && p.z < under - 2.0f * fat - 0.03f) {
                break;
            }
        }
        return std::make_pair(std::move(out), c);
    };
    // Smoothed, kept off the skin, tapered to the length it really got, and told which bone each place goes with.
    const auto finish = [&](Strand& s, const Course& c, float rate, float begins) {
        std::vector<Knot>& k = s.knots;
        for (int pass = 0; pass < 3; ++pass) {
            for (size_t i = 1; i + 1 < k.size(); ++i) {
                k[i].at = lerp(k[i].at, (k[i - 1].at + k[i + 1].at) * 0.5f, 0.45f);
            }
        }
        float all = 0.0f;
        for (size_t i = 0; i < k.size(); ++i) {
            all += i > 0 ? len(k[i].at - k[i - 1].at) : 0.0f;
            k[i].along = all;
        }
        for (size_t i = 0; i < k.size(); ++i) {
            Knot& o = k[i];
            o.fat = fatAt(c, all > 0.0f ? o.along / all : 0.0f, o.along);
            if (s.order == 0) {
                // It swells where it stands in the ground.
                o.fat *= 1.0f + 0.45f * std::exp(-o.along / (4.5f * c.fat0));
            }
            for (int j = 0; j < 8; ++j) {
                const float off = field.far(o.at) - o.fat * kRootSnug;
                if (off >= 0.0f) {
                    break;
                }
                o.at = o.at - field.steep(o.at) * (off - 0.0004f);
            }
            for (int j = 0; j < 3; ++j) {
                o.at = o.at + field.clear(o.at, o.fat * kRootSnug, skin);
            }
            // Last, out of the creases between two limbs, where getting off one skin led into the other: 4 seeds in 100 had a
            // fork's first places 3 to 5 cm deep.
            for (int j = 0; j < 8; ++j) {
                const float in = o.fat * kRootSnug - field.body(o.at);
                if (in <= 0.0f) {
                    break;
                }
                o.at = o.at + field.away(o.at) * (in + 0.0004f);
            }
            o.out = field.slope(o.at);
            const int n = field.nearest(o.at);
            o.bone = n >= 0 ? skin[static_cast<size_t>(n)].bone : 0;
            // From the ground it is let go of little by little.
            o.hold = s.order == 0 ? ease((field.hull(o.at) < 0.12f * size + o.fat ? 1.0f : 0.0f) * std::min(1.0f, o.along / (0.55f * size))) : 1.0f;
            o.when = begins + std::pow(all > 0.0f ? o.along / all : 0.0f, 0.82f) * (all / std::max(0.1f, rate));
        }
        for (int pass = 0; pass < 2; ++pass) {
            for (size_t i = 1; i + 1 < k.size(); ++i) {
                k[i].out = unit(k[i - 1].out + k[i].out * 2.0f + k[i + 1].out, k[i].out);
                k[i].hold = 0.25f * k[i - 1].hold + 0.5f * k[i].hold + 0.25f * k[i + 1].hold;
            }
        }
        for (size_t i = 0; i + 1 < k.size(); ++i) {
            field.lay(k[i].at, k[i + 1].at, 0.5f * (k[i].fat + k[i + 1].fat));
        }
        s.seed = c.seed;
        s.spin = c.side;
    };

    // The thick ones, out of the ground all round.
    const float starts = dice.between(0.0f, 2.0f * kRootPi);
    for (int i = 0; i < count; ++i) {
        Course c;
        c.seed = numbers.seed * 31u + static_cast<uint32_t>(i) * 7919u + 1u;
        c.loop = (static_cast<float>(i) + 0.5f) / static_cast<float>(count) < over;
        c.free = true;
        c.side = i % 2 == 0 ? 1.0f : -1.0f;
        c.fat0 = thick * (0.62f + 0.95f * dice.next() * dice.next() + 0.10f * dice.next());
        c.fat1 = c.fat0 * dice.between(0.16f, 0.26f);
        c.length = longMost * dice.between(0.72f, 1.18f) + 0.4f * size;
        V3 from, way;
        if (c.loop) {
            // Along both flanks, evenly, one leaning to the head and the next to the tail.
            const int loops = std::max(1, static_cast<int>(std::ceil(over * static_cast<float>(count))));
            const float at = (static_cast<float>(i) + dice.between(0.2f, 0.8f)) / static_cast<float>(loops);
            const float flank = c.side;
            from = mid + lengthwise * (l0 + (l1 - l0) * (0.10f + 0.80f * at)) + across * (flank > 0.0f ? w1 : w0);
            way = across * flank;
            c.climb = dice.between(0.10f, 0.42f) * (dice.next() < 0.5f ? 1.0f : -1.0f);
            // cross(lengthwise, n) on the flank whose n is `across`: straight up.
            c.side = flank;
        } else {
            const float a = starts + 2.0f * kRootPi * (static_cast<float>(i) * 0.381966f + dice.between(-0.05f, 0.05f));
            way = {std::cos(a), std::sin(a), 0.0f};
            from = mid + way * (0.5f * std::max(l1 - l0, w1 - w0) + 0.5f * size);
            c.climb = dice.next() < 0.28f ? dice.between(0.85f, 1.20f) : dice.between(0.22f, 0.66f);  // now and then one goes nearly straight up
            c.topZ = lo.z + tall * dice.between(0.50f - 0.22f * over, 0.90f - 0.45f * over);
        }
        // In to the foot of it: from outside until the hull is an arm or less away.
        const float off = dice.between(0.13f, 0.40f) * arch;
        from.z = ground.at(from.x, from.y) + std::min(0.06f * size, 0.3f * tall);
        for (int j = 0; j < 80; ++j) {
            const float d = field.hull(from);
            if (d <= off) {
                break;
            }
            const V3 in = V3{mid.x - from.x, mid.y - from.y, 0.0f};
            const V3 to = c.loop ? way * -1.0f : unit(in, way * -1.0f);
            if (len(in) < 0.05f * size) {
                break;
            }
            from = from + to * std::min(0.5f * (d - off) + 0.01f, 0.2f * size);
        }
        from.z = ground.at(from.x, from.y) - 0.05f * size - 2.0f * c.fat0;
        c.p = from;
        const V3 lean{dice.between(-0.35f, 0.35f), dice.between(-0.35f, 0.35f), 0.0f};
        c.v = unit(V3{0, 0, 1} + way * 0.22f + lean);
        Strand s;
        const Course begun = c;
        s.knots = grow(c, 1.0f).first;
        if (s.knots.size() < 6) {
            continue;
        }
        const float begins = 0.02f + 0.16f * dice.next();
        finish(s, begun, s.knots.back().along / dice.between(0.40f, 0.56f), begins);
        Burst up;
        for (const Knot& k : s.knots) {
            if (k.at.z >= ground.at(k.at.x, k.at.y)) {
                up.at = {k.at.x, k.at.y, ground.at(k.at.x, k.at.y)};
                up.when = k.when;
                up.fat = k.fat;
                break;
            }
        }
        up.way = way * 0.5f + lean;
        b.bound_ = std::max(b.bound_, s.knots.back().when);
        b.bursts_.push_back(up);
        b.strands_.push_back(std::move(s));
    }

    // Side roots, and hairs out of those.
    const size_t thickOnes = b.strands_.size();
    const auto branch = [&](size_t parent, int order, float share) {
        const Strand& p = b.strands_[parent];
        if (p.knots.size() < 8) {
            return;
        }
        const size_t at = std::min(p.knots.size() - 3, static_cast<size_t>(share * static_cast<float>(p.knots.size())));
        const Knot k = p.knots[at];
        if (k.at.z < ground.at(k.at.x, k.at.y) + k.fat || (order > 1 && k.hold < 0.5f)) {
            return;
        }
        Course c;
        c.seed = p.seed * 131u + static_cast<uint32_t>(at) * 977u + static_cast<uint32_t>(order);
        c.fat0 = order == 1 ? std::min(0.62f * k.fat, thick * dice.between(0.24f, 0.44f)) : thick * dice.between(0.055f, 0.10f);
        c.fat1 = c.fat0 * (order == 1 ? 0.22f : 0.35f);
        c.length = order == 1 ? size * dice.between(0.35f, 1.05f) : size * dice.between(0.08f, 0.24f);
        const V3 v = unit(p.knots[at + 1].at - k.at);
        const float off = dice.between(0.45f, 1.05f) * (dice.next() < 0.5f ? 1.0f : -1.0f);
        const V3 beside = unit(cross(k.out, v), v);
        c.v = unit(v * std::cos(off) + beside * std::sin(off));
        // It goes on winding its own way: the other way round as often as not.
        const V3 round = cross(V3{0, 0, 1}, k.out);
        c.side = dot(round, c.v) >= 0.0f ? 1.0f : -1.0f;
        c.climb = std::asin(std::clamp(c.v.z, -0.95f, 0.95f)) * 0.8f;
        c.topZ = lo.z + tall * 0.97f;
        c.curls = dice.next() < (order == 1 ? 0.45f : 0.7f);
        c.p = k.at + c.v * (0.35f * k.fat);
        Strand s;
        s.from = static_cast<int>(parent);
        s.order = order;
        s.knots = grow(c, 1.0f).first;
        if (s.knots.size() < 4) {
            return;
        }
        // Its root lies in the one it grew out of.
        Knot root = k;
        root.fat = c.fat0;
        root.along = 0.0f;
        const float back = 0.35f * k.fat;
        s.knots.insert(s.knots.begin(), root);
        finish(s, c, (s.knots.back().along + back) / (order == 1 ? dice.between(0.35f, 0.60f) : dice.between(0.20f, 0.45f)), k.when + (order == 1 ? 0.04f : 0.10f));
        s.knots.front().at = k.at;
        b.strands_.push_back(std::move(s));
    };
    const int sides = static_cast<int>(std::lround(static_cast<float>(thickOnes) * 3.2f * std::min(1.0f, numbers.fine)));
    for (int i = 0; i < sides; ++i) {
        branch(static_cast<size_t>(i) % thickOnes, 1, dice.between(0.10f, 0.92f));
    }
    const size_t bearing = b.strands_.size();
    const int hairs = static_cast<int>(std::lround(110.0f * std::clamp((numbers.fine - 0.5f) * 2.0f, 0.0f, 1.0f)));
    for (int i = 0; i < hairs; ++i) {
        branch(std::min(bearing - 1, static_cast<size_t>(dice.next() * static_cast<float>(bearing))), 2, dice.between(0.05f, 0.95f));
    }
    return b;
}

int Bundle::sidesOf(const Strand& s, float fine) {
    const int full = s.order == 0 ? 11 : s.order == 1 ? 7 : 4;
    return std::max(3, static_cast<int>(std::lround(static_cast<float>(full) * std::clamp(0.45f + 0.55f * fine, 0.45f, 1.0f))));
}

void Bundle::rings(const Strand& s, const Moment& now, const std::vector<Move>& moves, std::vector<Ring>& out) const {
    out.resize(s.knots.size());
    const float back = ease(now.wither);
    const float whole = s.knots.back().when;
    // They go the way they came, tips first, a good deal slower.
    const float age = now.wither <= 0.0f ? now.age : std::min(now.age, whole + 0.3f) * (1.0f - std::pow(std::max(0.0f, (now.wither - 0.18f) / 0.82f), 1.25f)) - 0.05f * now.wither;
    const float loose0 = 0.050f * std::min(size_, 2.5f) * (s.order == 2 ? 0.5f : 1.0f);
    for (size_t i = 0; i < s.knots.size(); ++i) {
        const Knot& k = s.knots[i];
        Ring& r = out[i];
        V3 at = k.at, away = k.out;
        if (k.hold > 0.0f && k.bone >= 0 && static_cast<size_t>(k.bone) < moves.size()) {
            const Move& m = moves[static_cast<size_t>(k.bone)];
            const V3 to = m.x * at.x + m.y * at.y + m.z * at.z + m.by;
            at = lerp(at, to, k.hold);
            away = unit(lerp(away, m.x * away.x + m.y * away.y + m.z * away.z, k.hold), away);
        }
        // It lashes in from outside and is pulled tight; a pull from within loosens nothing, it only stands out a little.
        const float here = age - k.when;
        const float loose = 1.0f - ease(here / 0.34f);
        const float lash = wander(k.along / (0.11f * size_) - now.age * 16.0f, s.seed + 5u) * loose * loose;
        const float tug = now.strain * 0.10f * k.fat * wander(now.age * 21.0f + k.along * 3.0f, s.seed);
        at = at + away * ((loose * loose0 + 0.4f * loose0 * std::max(0.0f, lash)) * std::max(0.25f, k.hold) + std::max(0.0f, tug));
        // Letting go it sags off the body and under its own weight.
        at = at + away * (0.030f * size_ * back * k.hold) + V3{0.0f, 0.0f, -0.035f * size_ * back * k.hold};
        r.at = at;
        r.out = away;
        // Thin right behind the tip, and thicker as it hardens; dried out it shrinks.
        const float young = std::clamp(here / 0.30f, 0.0f, 1.0f);
        r.shown = here <= 0.0f ? 0.0f : 1.0f;
        r.fat = here <= 0.0f ? 0.0f : k.fat * (0.30f + 0.70f * young) * std::min(1.0f, here / 0.05f) * (1.0f - 0.30f * back);
    }
    // What has not grown yet waits, as thin as nothing, in the tip.
    size_t tip = 0;
    while (tip + 1 < out.size() && out[tip + 1].shown > 0.0f) {
        ++tip;
    }
    V3 end = out[tip].at;
    if (tip + 1 < out.size()) {
        const float d = s.knots[tip + 1].when - s.knots[tip].when;
        const float u = d > 1.0e-5f ? std::clamp((age - s.knots[tip].when) / d, 0.0f, 1.0f) : 0.0f;
        end = lerp(out[tip].at, out[tip + 1].at, u);
    }
    for (size_t i = tip + 1; i < out.size(); ++i) {
        out[i].at = end;
        out[i].fat = 0.0f;
    }
    for (size_t i = 0; i < out.size(); ++i) {
        const V3 a = out[i > 0 ? i - 1 : 0].at, c = out[i + 1 < out.size() ? i + 1 : i].at;
        out[i].along = unit(c - a, i > 0 ? out[i - 1].along : V3{0, 0, 1});
    }
}

void Bundle::tube(const Strand& s, const std::vector<Ring>& rings, size_t from, size_t to, int sides, bool closed, Mesh& out) {
    const uint32_t first = static_cast<uint32_t>(out.vertices.size());
    V3 side{1, 0, 0};
    for (size_t i = from; i < to; ++i) {
        const Ring& r = rings[i];
        const Knot& k = s.knots[i];
        // Round it from the side away from the body, so that the bark doesn't turn as it moves.
        V3 up = r.out - r.along * dot(r.out, r.along);
        up = unit(up, unit(cross(side, r.along), V3{0, 0, 1}));
        side = unit(cross(r.along, up), side);
        const float twist = k.along / (14.0f * std::max(0.003f, s.knots.front().fat)) * s.spin;
        const float whole = std::max(0.01f, s.knots.back().along);
        for (int j = 0; j <= sides; ++j) {
            // (The bark's seam lies on the side of the body.)
            const float a = kRootPi + 2.0f * kRootPi * static_cast<float>(j % sides) / static_cast<float>(sides);
            // Never a pipe: ribs that wind along it, lumps, a flat side where it presses.
            const float rib = s.order > 1 ? 0.0f : 0.11f * std::sin(3.0f * a + 5.0f * twist) + 0.06f * std::sin(5.0f * a - 3.0f * twist + static_cast<float>(s.seed % 7u)) + 0.05f * wander(k.along / (0.6f * s.knots.front().fat + 0.004f) + a, s.seed + 31u);
            const float away = std::max(0.0f, -std::cos(a));
            const float wide = r.fat * (1.0f + rib * (1.0f - 0.85f * away));
            const V3 dir = up * std::cos(a) + side * std::sin(a);
            Vertex v;
            v.at = r.at + dir * wide;
            v.normal = dir;
            // (Each begins somewhere else in the bark: no two alike.)
            v.round = static_cast<float>(j) / static_cast<float>(sides) * 2.0f * kRootPi * k.fat + static_cast<float>(s.seed % 61u) * 0.083f;
            v.along = k.along + static_cast<float>(s.seed % 53u) * 0.117f;
            v.young = std::clamp((k.along / whole - 0.72f) / 0.28f, 0.0f, 1.0f) * (s.order == 0 ? 0.8f : 1.0f);
            v.earth = s.order == 0 ? std::clamp(1.0f - (k.along - 0.10f) / 0.55f, 0.0f, 1.0f) : 0.0f;
            out.vertices.push_back(v);
        }
    }
    const uint32_t row = static_cast<uint32_t>(sides + 1);
    const uint32_t rows = static_cast<uint32_t>(to - from);
    // The true slope of the ribs and lumps.
    for (uint32_t i = 0; i < rows; ++i) {
        for (uint32_t j = 0; j < row; ++j) {
            const auto at = [&](uint32_t a, uint32_t b) -> const V3& { return out.vertices[first + a * row + b].at; };
            const uint32_t ring = static_cast<uint32_t>(sides);
            const V3 round = at(i, (j + 1) % ring) - at(i, (j % ring + ring - 1) % ring);
            const V3 along = at(std::min(rows - 1, i + 1), j) - at(i > 0 ? i - 1 : 0, j);
            Vertex& v = out.vertices[first + i * row + j];
            const V3 n = unit(cross(round, along), v.normal);
            v.normal = dot(n, v.normal) > 0.1f ? n : v.normal;
        }
    }
    for (uint32_t i = 0; i + 1 < rows; ++i) {
        for (uint32_t j = 0; j + 1 < row; ++j) {
            const uint32_t a = first + i * row + j, b = a + 1, c = a + row, d = c + 1;
            for (const uint32_t t : {a, b, d, a, d, c}) {
                out.triangles.push_back(t);
            }
        }
    }
    if (closed && rows > 1) {
        for (const bool last : {false, true}) {
            const size_t at = last ? to - 1 : from;
            const V3 n = rings[at].along * (last ? 1.0f : -1.0f);
            // Torn, not sawn: the break runs up to a splintered point.
            const uint32_t middle = static_cast<uint32_t>(out.vertices.size());
            Vertex m;
            m.at = rings[at].at + n * (rings[at].fat * 0.55f);
            m.normal = n;
            m.along = s.knots[at].along + static_cast<float>(s.seed % 53u) * 0.117f;
            m.young = 1.0f;
            out.vertices.push_back(m);
            const uint32_t start = first + (last ? rows - 1 : 0) * row;
            for (uint32_t j = 0; j < row; ++j) {
                Vertex v = out.vertices[start + j];
                v.at = v.at + n * (rings[at].fat * 0.45f * wander(static_cast<float>(j % static_cast<uint32_t>(sides)) * 2.3f, s.seed + static_cast<uint32_t>(at)));
                out.vertices[start + j].at = v.at;
                v.normal = n;
                v.young = 1.0f;
                out.vertices.push_back(v);
            }
            for (uint32_t j = 0; j + 1 < row; ++j) {
                const uint32_t a = middle + 1 + j, b = a + 1;
                for (const uint32_t t : {middle, last ? a : b, last ? b : a}) {
                    out.triangles.push_back(t);
                }
            }
        }
    }
}

void Bundle::mesh(const Moment& now, const std::vector<Move>& moves, Mesh& out) const {
    out.vertices.clear();
    out.triangles.clear();
    std::vector<Ring> r;
    for (const Strand& s : strands_) {
        rings(s, now, moves, r);
        tube(s, r, 0, r.size(), sidesOf(s, numbers_.fine), false, out);
    }
}

void Bundle::mesh(const Moment& now, const std::vector<Move>& moves, const std::vector<int>& which, Mesh& out) const {
    out.vertices.clear();
    out.triangles.clear();
    std::vector<Ring> r;
    for (const int i : which) {
        const Strand& s = strands_[static_cast<size_t>(i)];
        rings(s, now, moves, r);
        tube(s, r, 0, r.size(), sidesOf(s, numbers_.fine), false, out);
    }
}

bool Bundle::tears(const Strand& s) { return s.order == 0 || (s.order == 1 && s.seed % 3u == 0u); }

std::vector<std::vector<int>> Bundle::lots(int parts, int& torn) const {
    std::vector<std::vector<int>> out;
    torn = 0;
    size_t room = 0;
    for (const Strand& s : strands_) {
        room += s.knots.size() * static_cast<size_t>(sidesOf(s, numbers_.fine) + 1);
    }
    const size_t each = room / static_cast<size_t>(std::max(1, parts)) + 1;
    for (const bool first : {true, false}) {
        size_t held = each;  // full: the next one begins a lot
        for (size_t i = 0; i < strands_.size(); ++i) {
            if (tears(strands_[i]) != first) {
                continue;
            }
            if (held >= each) {
                out.emplace_back();
                held = 0;
            }
            out.back().push_back(static_cast<int>(i));
            held += strands_[i].knots.size() * static_cast<size_t>(sidesOf(strands_[i], numbers_.fine) + 1);
        }
        torn = first ? static_cast<int>(out.size()) : torn;
    }
    return out;
}

std::vector<Piece> Bundle::tear(const Moment& now, const std::vector<Move>& moves) const {
    std::vector<Piece> out;
    std::vector<Ring> r;
    for (const Strand& s : strands_) {
        if (!tears(s)) {
            continue;
        }
        rings(s, now, moves, r);
        Dice dice(s.seed + 9u);
        size_t from = 0;
        while (from + 3 < r.size()) {
            const float lasts = dice.between(0.16f, 0.46f) * std::min(size_, 2.0f);
            size_t to = from + 3;
            while (to + 1 < r.size() && s.knots[to].along - s.knots[from].along < lasts) {
                ++to;
            }
            if (r.size() - to < 4) {
                to = r.size() - 1;
            }
            while (to > from + 1 && r[to].fat <= 0.0f) {
                --to;  // not grown yet
            }
            const float floor = ground_.at(r[from].at.x, r[from].at.y);
            if (r[to].fat > 0.0f && r[from].fat > 0.0f && std::max(r[from].at.z, r[to].at.z) > floor) {
                Piece p;
                float room = 0.0f;
                for (size_t i = from; i <= to; ++i) {
                    p.middle = p.middle + r[i].at * (1.0f / static_cast<float>(to - from + 1));
                    room += i > from ? kRootPi * r[i].fat * r[i].fat * len(r[i].at - r[i - 1].at) : 0.0f;
                }
                tube(s, r, from, to + 1, sidesOf(s, numbers_.fine), true, p.mesh);
                for (Vertex& v : p.mesh.vertices) {
                    v.at = v.at - p.middle;
                }
                p.litres = room * 1000.0f;
                p.when = s.knots[from].when;
                out.push_back(std::move(p));
            }
            from = to;
        }
    }
    return out;
}

}  // namespace colony::roots
