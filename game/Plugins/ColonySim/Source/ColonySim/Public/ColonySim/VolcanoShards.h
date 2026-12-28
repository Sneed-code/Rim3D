#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <vector>

// What stands and lies about on a volcano (docs/design/volcano.md "Obsidian"): clusters of obsidian blades, lava boulders, splinters. The
// art step (SpellArtCommandlet -Lava) builds the game's models from these and tools/volcano/look.cpp draws the same ones. Metres, z up,
// z 0 is the ground. Obsidian is cut by flat planes, so its edges are as sharp as they are in life; nothing here is a scaled copy.
namespace colony::shards {

struct Vec {
    float x = 0.0f, y = 0.0f, z = 0.0f;
};
inline Vec operator+(Vec a, Vec b) { return {a.x + b.x, a.y + b.y, a.z + b.z}; }
inline Vec operator-(Vec a, Vec b) { return {a.x - b.x, a.y - b.y, a.z - b.z}; }
inline Vec operator*(Vec a, float k) { return {a.x * k, a.y * k, a.z * k}; }
inline float dot(Vec a, Vec b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
inline Vec cross(Vec a, Vec b) { return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x}; }
inline Vec unit(Vec a) { return a * (1.0f / std::sqrt(std::max(dot(a, a), 1e-20f))); }

struct Corner {
    Vec at, normal;
};
using Mesh = std::vector<Corner>;  // three a triangle, counter-clockwise seen from outside

struct Dice {
    uint64_t state = 1;
    float next() {  // 0..1
        state += 0x9E3779B97F4A7C15ULL;
        uint64_t v = state;
        v = (v ^ (v >> 30)) * 0xBF58476D1CE4E5B9ULL;
        v = (v ^ (v >> 27)) * 0x94D049BB133111EBULL;
        return static_cast<float>((v ^ (v >> 31)) >> 40) / 16777216.0f;
    }
    float next(float low, float high) { return low + (high - low) * next(); }
    Vec way() {
        const float z = next(-1.0f, 1.0f), a = next(0.0f, 6.2831853f), r = std::sqrt(std::max(0.0f, 1.0f - z * z));
        return {r * std::cos(a), r * std::sin(a), z};
    }
};

using Face = std::vector<Vec>;

inline std::vector<Face> box(float hx, float hy, float low, float high) {
    const auto at = [&](int i) { return Vec{i & 1 ? hx : -hx, i & 2 ? hy : -hy, i & 4 ? high : low}; };
    std::vector<Face> out;
    for (const std::array<int, 4>& f : {std::array<int, 4>{0, 2, 3, 1}, {4, 5, 7, 6}, {0, 1, 5, 4}, {2, 6, 7, 3}, {0, 4, 6, 2}, {1, 3, 7, 5}}) {
        out.push_back({at(f[0]), at(f[1]), at(f[2]), at(f[3])});
    }
    return out;
}

// Keeps what lies behind the plane (points p with dot(n, p) < d) and closes the cut.
inline void cut(std::vector<Face>& body, Vec n, float d) {
    std::vector<Face> out;
    Face rim;
    for (const Face& f : body) {
        Face kept;
        for (size_t i = 0; i < f.size(); ++i) {
            const Vec a = f[i], b = f[(i + 1) % f.size()];
            const float da = dot(n, a) - d, db = dot(n, b) - d;
            if (da <= 0.0f) kept.push_back(a);
            if ((da < 0.0f && db > 0.0f) || (da > 0.0f && db < 0.0f)) {
                const Vec p = a + (b - a) * (da / (da - db));
                kept.push_back(p);
                rim.push_back(p);
            }
        }
        if (kept.size() >= 3) out.push_back(kept);
    }
    if (rim.size() >= 3) {
        Vec middle;
        for (const Vec& p : rim) middle = middle + p * (1.0f / static_cast<float>(rim.size()));
        const Vec u = unit(cross(n, std::fabs(n.z) < 0.9f ? Vec{0.0f, 0.0f, 1.0f} : Vec{1.0f, 0.0f, 0.0f})), v = cross(n, u);
        std::sort(rim.begin(), rim.end(), [&](Vec a, Vec b) { return std::atan2(dot(a - middle, v), dot(a - middle, u)) < std::atan2(dot(b - middle, v), dot(b - middle, u)); });
        Face closed;  // every corner came from two faces
        for (const Vec& p : rim) {
            if (closed.empty() || dot(p - closed.back(), p - closed.back()) > 1e-9f) closed.push_back(p);
        }
        if (closed.size() >= 3) out.push_back(closed);
    }
    body = std::move(out);
}

// A splinter of glass from `root` along `way`: `tall` long, `thick` at its foot, cut to a point by planes that never repeat.
inline void blade(Mesh& out, Dice& dice, Vec root, Vec way, float tall, float thick, float flat = 0.6f) {
    std::vector<Face> body = box(thick * 0.5f, thick * 0.5f * flat, -0.25f * tall, tall);
    const int planes = 9 + static_cast<int>(dice.next() * 5.0f);
    for (int i = 0; i < planes; ++i) {
        const float a = (static_cast<float>(i) + dice.next(0.1f, 0.9f)) * 2.4f;
        const float up = i % 3 == 0 ? dice.next(0.35f, 1.1f) : dice.next(-0.02f, 0.22f);
        const Vec n = unit({std::cos(a), std::sin(a), up});
        const Vec through{std::cos(a) * thick * dice.next(0.22f, 0.44f), std::sin(a) * thick * flat * dice.next(0.22f, 0.44f), i % 3 == 0 ? tall * dice.next(0.62f, 0.96f) : tall * 0.3f};
        cut(body, n, dot(n, through));
    }
    const Vec z = unit(way), x = unit(cross(z, std::fabs(z.z) < 0.95f ? Vec{0.0f, 0.0f, 1.0f} : Vec{1.0f, 0.0f, 0.0f})), y = cross(z, x);
    const auto place = [&](Vec p) { return root + x * p.x + y * p.y + z * p.z; };
    for (const Face& f : body) {
        for (size_t i = 1; i + 1 < f.size(); ++i) {
            const Vec a = place(f[0]), b = place(f[i]), c = place(f[i + 1]);
            const Vec n = cross(b - a, c - a);
            if (dot(n, n) < 1e-14f) continue;
            for (const Vec p : {a, b, c}) out.push_back({p, unit(n)});
        }
    }
}

// Obsidian as it stands out of an old flow: blades that lean out from one foot, broken blocks round it, splinters on the ground. The solid
// part stays inside Mineables' kObsidianRadius up to the knee; above it the longest may lean a hand's width over.
inline Mesh obsidian(int which) {
    Mesh out;
    Dice dice{0x0B51D1A0ULL + static_cast<uint64_t>(which) * 977ULL};
    const int tall = 4 + static_cast<int>(dice.next() * 3.0f);
    const float first = dice.next(0.0f, 6.28f);
    for (int i = 0; i < tall; ++i) {
        const float a = first + static_cast<float>(i) * 2.399f, r = i == 0 ? 0.03f : dice.next(0.10f, 0.22f), lean = i == 0 ? dice.next(0.02f, 0.16f) : dice.next(0.12f, 0.42f);
        blade(out, dice, {std::cos(a) * r, std::sin(a) * r, 0.0f}, {std::cos(a) * lean, std::sin(a) * lean, 1.0f}, i == 0 ? dice.next(1.15f, 1.55f) : dice.next(0.5f, 1.1f), dice.next(0.24f, 0.40f), dice.next(0.45f, 0.8f));
    }
    for (int i = 0; i < 7; ++i) {
        const float a = first + 1.1f + static_cast<float>(i) * 0.93f, r = dice.next(0.20f, 0.34f);
        blade(out, dice, {std::cos(a) * r, std::sin(a) * r, -0.04f}, {std::cos(a) * dice.next(0.3f, 1.1f), std::sin(a) * dice.next(0.3f, 1.1f), 0.8f}, dice.next(0.16f, 0.42f), dice.next(0.16f, 0.30f), dice.next(0.6f, 0.95f));
    }
    for (int i = 0; i < 16; ++i) {
        const float a = dice.next(0.0f, 6.28f), r = dice.next(0.34f, 0.72f);
        const Vec way = dice.way();
        blade(out, dice, {std::cos(a) * r, std::sin(a) * r, 0.005f}, {way.x, way.y, 0.25f * way.z}, dice.next(0.05f, 0.16f), dice.next(0.03f, 0.09f), dice.next(0.3f, 0.8f));
    }
    return out;
}

// Splinters and small blocks that lie about, none higher than a boot: only to be looked at.
inline Mesh splinters(int which) {
    Mesh out;
    Dice dice{0x5B117ULL + static_cast<uint64_t>(which) * 131ULL};
    if (which % 2 == 0) {
        // One plate that broke off a face and lies nearly flat, most of it in the ground.
        const float a = dice.next(0.0f, 6.28f);
        blade(out, dice, {-0.35f * std::cos(a), -0.35f * std::sin(a), 0.01f}, {std::cos(a), std::sin(a), dice.next(0.02f, 0.14f)}, dice.next(0.6f, 0.9f), dice.next(0.42f, 0.6f), 0.32f);
    }
    for (int i = 0; i < 18; ++i) {
        const float a = dice.next(0.0f, 6.28f), r = 0.68f * std::sqrt(dice.next()), size = dice.next();
        const Vec way = dice.way();
        blade(out, dice, {std::cos(a) * r, std::sin(a) * r, 0.0f}, {way.x, way.y, 0.45f * way.z}, 0.05f + 0.26f * size * size, 0.04f + 0.17f * size * size, dice.next(0.35f, 0.9f));
    }
    return out;
}

// What a stack of mined obsidian looks like: a small heap of sharp pieces.
inline Mesh heap() {
    Mesh out;
    Dice dice{0x4EA9ULL};
    for (int i = 0; i < 22; ++i) {
        const float a = static_cast<float>(i) * 2.399f, r = 0.055f * std::sqrt(static_cast<float>(i)), h = 0.17f * std::max(0.0f, 1.0f - r / 0.25f);
        const Vec way = dice.way();
        blade(out, dice, {std::cos(a) * r, std::sin(a) * r, h * dice.next(0.3f, 1.0f) + 0.02f}, {way.x, way.y, 0.5f * way.z}, dice.next(0.10f, 0.20f), dice.next(0.07f, 0.13f), dice.next(0.5f, 0.9f));
    }
    return out;
}

// A boulder of rough lava rock: a ball that was pushed in here and there, broken flat on some sides, its foot in the ground.
// `half`: half as wide as it is. `rings`: how fine.
inline Mesh boulder(int which, float half = 0.5f, int rings = 26) {
    Dice dice{0xB07DE2ULL + static_cast<uint64_t>(which) * 613ULL};
    struct Dent {
        Vec way;
        float deep, wide;
    };
    std::array<Dent, 16> dents;
    for (Dent& d : dents) d = {dice.way(), dice.next(-0.20f, 0.20f), dice.next(3.0f, 14.0f)};
    std::array<Dent, 17> flats;
    for (Dent& d : flats) d = {dice.way(), dice.next(0.60f, 0.92f), 0.0f};
    const Vec stretch{dice.next(1.0f, 1.3f), dice.next(0.85f, 1.1f), dice.next(0.70f, 1.05f)};
    const auto at = [&](Vec w) {
        float r = 1.0f;
        for (const Dent& d : dents) r += d.deep * std::exp((dot(w, d.way) - 1.0f) * d.wide);
        for (const Dent& d : flats) {
            const float c = dot(w, d.way);
            if (c > 0.05f) r = std::min(r, d.deep / c);
        }
        // Lumps and pits, a hand and a finger across.
        const auto wave = [&](float k, float s) { return std::sin(w.x * k + s) * std::sin(w.y * k * 1.13f + 2.0f * s) * std::sin(w.z * k * 0.91f + 3.0f * s); };
        r += 0.045f * wave(9.0f, dents[0].deep * 30.0f) + 0.022f * wave(21.0f, dents[1].deep * 30.0f);
        return Vec{w.x * r * stretch.x * half, w.y * r * stretch.y * half, (w.z * r * stretch.z + 0.45f) * half};
    };
    const int around = rings * 2;
    const auto way = [&](int i, int j) {
        const float t = 3.14159265f * static_cast<float>(j) / static_cast<float>(rings), a = 6.2831853f * static_cast<float>(i % around) / static_cast<float>(around);
        return Vec{std::sin(t) * std::cos(a), std::sin(t) * std::sin(a), std::cos(t)};
    };
    const auto corner = [&](Vec w) {
        const Vec u = unit(cross(w, std::fabs(w.z) < 0.9f ? Vec{0.0f, 0.0f, 1.0f} : Vec{1.0f, 0.0f, 0.0f})), v = cross(w, u);
        const float e = 0.05f;
        const Vec n = cross(at(unit(w + u * e)) - at(unit(w - u * e)), at(unit(w + v * e)) - at(unit(w - v * e)));
        return Corner{at(w), dot(n, w) < 0.0f ? unit(n) * -1.0f : unit(n)};
    };
    Mesh out;
    for (int j = 0; j < rings; ++j) {
        for (int i = 0; i < around; ++i) {
            const Corner a = corner(way(i, j)), b = corner(way(i, j + 1)), c = corner(way(i + 1, j + 1)), d = corner(way(i + 1, j));
            if (j + 1 < rings) {
                for (const Corner& k : {a, b, c}) out.push_back(k);
            }
            if (j > 0) {
                for (const Corner& k : {a, c, d}) out.push_back(k);
            }
        }
    }
    return out;
}

constexpr int kObsidianModels = 6, kBoulderModels = 6, kSplinterModels = 8;

// One of those models, somewhere on the ground.
struct Lying {
    enum class What : uint8_t { Splinters, Stone };  // Stone: a small boulder
    What what = What::Stone;
    int model = 0;
    float x = 0.0f, y = 0.0f;  // in the map's metres
    float turn = 0.0f;         // radians
    float size = 1.0f;
};
// Loose pieces on the cell (cx, cy), never the same twice: only to be looked at, none so big that a leg would go through it. `rock`: how
// much of the ground there is the volcano's own (0..1); `glass`: 1 obsidian .. -1 cinder.
inline void lying(std::vector<Lying>& out, int cx, int cy, float rock, float glass) {
    if (rock < 0.35f) return;
    Dice dice{(static_cast<uint64_t>(static_cast<uint32_t>(cx)) << 32 | static_cast<uint32_t>(cy)) * 0x9E3779B97F4A7C15ULL + 77ULL};
    const auto put = [&](Lying::What what, int models, float low, float high) {
        const float s = dice.next();
        Lying l{what, static_cast<int>(dice.next() * 0.999f * static_cast<float>(models)), 0.0f, 0.0f, 0.0f, low + (high - low) * s * s * s};
        l.x = static_cast<float>(cx) + dice.next();
        l.y = static_cast<float>(cy) + dice.next();
        l.turn = dice.next(0.0f, 6.2831853f);
        out.push_back(l);
    };
    for (int i = 0; i < 2; ++i) {
        if (dice.next() < 1.3f * (glass - 0.35f)) put(Lying::What::Splinters, kSplinterModels, 0.7f, 1.4f);
    }
    const float stones = glass > 0.4f ? 0.25f : 1.0f;
    for (int i = 0; i < 6; ++i) {
        if (dice.next() < 0.6f * stones) put(Lying::What::Stone, kBoulderModels, 0.04f, 0.27f);
    }
}
// How the thing that stands on the cell (cx, cy) is turned and how big it is.
inline Lying standing(int cx, int cy, bool isGlass) {
    Dice dice{(static_cast<uint64_t>(static_cast<uint32_t>(cy)) << 32 | static_cast<uint32_t>(cx)) * 0x9E3779B97F4A7C15ULL + 5ULL};
    Lying l{isGlass ? Lying::What::Splinters : Lying::What::Stone, 0, static_cast<float>(cx) + 0.5f, static_cast<float>(cy) + 0.5f, 0.0f, 1.0f};
    l.model = static_cast<int>(dice.next() * 0.999f * static_cast<float>(isGlass ? kObsidianModels : kBoulderModels));
    l.turn = dice.next(0.0f, 6.2831853f);
    l.size = isGlass ? dice.next(0.85f, 1.25f) : dice.next(0.75f, 1.05f);
    return l;
}

}  // namespace colony::shards
