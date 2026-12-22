#include "ColonySim/WorldPicture.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <string>

namespace colony {

namespace {

constexpr float kPicRowStep = 0.8660254f;  // sqrt(3) / 2
constexpr float kPicCorner = 0.5773503f;   // 1 / sqrt(3)
constexpr int kLooksPerTile = 6;

float picClamp(float v, float lo, float hi) { return v < lo ? lo : (v > hi ? hi : v); }

float picSmooth(float lo, float hi, float v) {
    const float t = picClamp((v - lo) / (hi - lo), 0.0f, 1.0f);
    return t * t * (3.0f - 2.0f * t);
}

float picMix(float a, float b, float t) { return a + (b - a) * t; }

float picHash(int x, int y, uint32_t seed) {
    uint32_t h = static_cast<uint32_t>(x) * 374761393u + static_cast<uint32_t>(y) * 668265263u + seed * 2246822519u;
    h = (h ^ (h >> 13)) * 1274126177u;
    h ^= h >> 16;
    return static_cast<float>(h & 0xFFFFFFu) * (1.0f / 16777215.0f);
}

float picNoise(float x, float y, uint32_t seed) {
    const float fx = std::floor(x);
    const float fy = std::floor(y);
    const int ix = static_cast<int>(fx);
    const int iy = static_cast<int>(fy);
    float tx = x - fx;
    float ty = y - fy;
    tx = tx * tx * (3.0f - 2.0f * tx);
    ty = ty * ty * (3.0f - 2.0f * ty);
    const float a = picMix(picHash(ix, iy, seed), picHash(ix + 1, iy, seed), tx);
    const float b = picMix(picHash(ix, iy + 1, seed), picHash(ix + 1, iy + 1, seed), tx);
    return picMix(a, b, ty);
}

float picFbm(float x, float y, uint32_t seed, int octaves) {
    float sum = 0.0f;
    float amp = 1.0f;
    float total = 0.0f;
    for (int o = 0; o < octaves; ++o) {
        sum += amp * picNoise(x, y, seed + static_cast<uint32_t>(o) * 101u);
        total += amp;
        amp *= 0.5f;
        const float rx = x * 1.62f - y * 1.22f + 17.1f;  // turned as it doubles, so the lattice never shows
        y = x * 1.22f + y * 1.62f - 9.3f;
        x = rx;
    }
    return sum / total;
}

// Sharp crests, 0..1.
float picRidges(float x, float y, uint32_t seed, int octaves) {
    float sum = 0.0f;
    float amp = 1.0f;
    float total = 0.0f;
    float weight = 1.0f;
    for (int o = 0; o < octaves; ++o) {
        float n = 1.0f - std::fabs(picNoise(x, y, seed + static_cast<uint32_t>(o) * 131u) * 2.0f - 1.0f);
        n = n * n * weight;
        weight = picClamp(n * 2.0f, 0.0f, 1.0f);
        sum += amp * n;
        total += amp;
        amp *= 0.5f;
        const float rx = x * 1.64f - y * 1.24f + 3.7f;
        y = x * 1.24f + y * 1.64f - 5.1f;
        x = rx;
    }
    return sum / total;
}

// Gullies running down a slope: waves across the direction (sx, sy) the ground falls in, blended from cells, -1..1.
float picGullies(float x, float y, float sx, float sy, uint32_t seed) {
    const float fx = std::floor(x);
    const float fy = std::floor(y);
    const int ix = static_cast<int>(fx);
    const int iy = static_cast<int>(fy);
    float sum = 0.0f;
    float total = 1e-4f;
    for (int dy = -1; dy <= 1; ++dy) {
        for (int dx = -1; dx <= 1; ++dx) {
            const float cx = static_cast<float>(dx) + picHash(ix + dx, iy + dy, seed) - (x - fx);
            const float cy = static_cast<float>(dy) + picHash(ix + dx, iy + dy, seed + 7u) - (y - fy);
            const float w = 1.0f - (cx * cx + cy * cy) / 1.6f;
            if (w > 0.0f) {
                const float across = (cx * -sy + cy * sx) * 1.35f;
                const float turn = across - std::floor(across);  // a cosine-like wave
                const float tri = std::fabs(turn * 2.0f - 1.0f);
                sum += w * w * (tri * tri * (3.0f - 2.0f * tri) * 2.0f - 1.0f);
                total += w * w;
            }
        }
    }
    return sum / total;
}

struct PicGround {
    const char* biome;
    float r, g, b;  // sRGB 0..255
    float green;    // forest cover
};

// Colours as they look from orbit: dark jungle, dusty green scrub, ochre sand.
constexpr PicGround kPicGrounds[] = {
    {"TropicalRainforest", 30, 74, 27, 1.0f},  {"TropicalSwamp", 47, 78, 47, 0.7f},   {"TemperateForest", 70, 98, 46, 0.8f},
    {"TemperateSwamp", 66, 88, 52, 0.6f},      {"BorealForest", 50, 74, 50, 0.8f},    {"ColdBog", 86, 92, 66, 0.4f},
    {"AridShrubland", 150, 138, 84, 0.25f},    {"Desert", 201, 168, 112, 0.0f},       {"ExtremeDesert", 222, 188, 132, 0.0f},
    {"Tundra", 128, 122, 98, 0.0f},            {"IceSheet", 236, 241, 247, 0.0f},     {"SeaIce", 214, 228, 238, 0.0f},
};

const PicGround& picGround(const std::string& biome) {
    static constexpr PicGround kOther{"", 120, 120, 96, 0.2f};
    for (const PicGround& g : kPicGrounds) {
        if (biome == g.biome) {
            return g;
        }
    }
    return kOther;
}

float picCentreU(int x, int y) { return static_cast<float>(x) + 0.5f + ((y & 1) != 0 ? 0.5f : 0.0f); }
float picCentreV(int y) { return kPicCorner + static_cast<float>(y) * kPicRowStep; }

}  // namespace

WorldPicture::WorldPicture(const World& world, int pixelsPerTile) {
    tilesW_ = world.width();
    tilesH_ = world.height();
    perTile_ = std::max(4, pixelsPerTile);
    seed_ = static_cast<uint32_t>(world.seed() ^ (world.seed() >> 32)) ^ 0x9E3779B9u;
    picW_ = static_cast<int>(std::ceil((static_cast<float>(tilesW_) + 0.5f) * static_cast<float>(perTile_)));
    picH_ = static_cast<int>(std::ceil((2.0f * kPicCorner + static_cast<float>(tilesH_ - 1) * kPicRowStep) * static_cast<float>(perTile_)));
    const size_t pixels = static_cast<size_t>(picW_) * static_cast<size_t>(picH_);
    river_.assign(pixels, 0.0f);
    lift_.assign(pixels, 0.0f);
    makeLooks(world);
    stampRivers(world);
}

int WorldPicture::tileAt(float u, float v, float& dx, float& dy) const {
    const int row0 = static_cast<int>(std::floor((v - kPicCorner) / kPicRowStep));
    int best = -1;
    float bestD = 1e9f;
    for (int y = std::max(0, row0); y <= std::min(tilesH_ - 1, row0 + 1); ++y) {
        const int x = static_cast<int>(std::floor(u - ((y & 1) != 0 ? 0.5f : 0.0f)));
        if (x < 0 || x >= tilesW_) {
            continue;
        }
        const float ax = u - picCentreU(x, y);
        const float ay = v - picCentreV(y);
        const float d = ax * ax + ay * ay;
        if (d < bestD) {
            bestD = d;
            best = y * tilesW_ + x;
            dx = ax;
            dy = ay;
        }
    }
    if (best < 0) {
        return -1;
    }
    const float ax = std::fabs(dx);
    return ax <= 0.5001f && std::fabs(dy) <= kPicCorner * (1.0f - ax) + 1e-4f ? best : -1;
}

void WorldPicture::makeLooks(const World& world) {
    const int count = world.tileCount();
    water_.assign(static_cast<size_t>(count), 0);
    lake_.assign(static_cast<size_t>(count), 0);
    for (int i = 0; i < count; ++i) {
        const WorldTile& t = world.tile(i);
        water_[static_cast<size_t>(i)] = t.water ? 1 : 0;
        lake_[static_cast<size_t>(i)] = t.water && t.elevation >= 0 ? 1 : 0;
    }
    const float step = 1.0f / static_cast<float>(kLooksPerTile);
    looksW_ = (tilesW_ + 1) * kLooksPerTile + 2;
    looksH_ = static_cast<int>(std::ceil((2.0f * kPicCorner + static_cast<float>(tilesH_ - 1) * kPicRowStep) / step)) + 2;
    looks_.assign(static_cast<size_t>(looksW_) * static_cast<size_t>(looksH_), Look{});
    constexpr float kReach = 1.3f;  // tiles whose middles are nearer count
    for (int gy = 0; gy < looksH_; ++gy) {
        const float v = static_cast<float>(gy) * step;
        const int rowMid = static_cast<int>(std::floor((v - kPicCorner) / kPicRowStep + 0.5f));
        for (int gx = 0; gx < looksW_; ++gx) {
            const float u = static_cast<float>(gx) * step;
            Look out;
            out.land = 0.0f;
            float total = 0.0f;
            float dry = 0.0f;
            float sea = 0.0f;
            for (int y = rowMid - 2; y <= rowMid + 2; ++y) {
                const int row = std::clamp(y, 0, tilesH_ - 1);  // past a pole: the last row again
                const float dv = v - picCentreV(y);
                const float odd = (y & 1) != 0 ? 0.5f : 0.0f;
                const int xMid = static_cast<int>(std::floor(u - odd));
                for (int x = xMid - 1; x <= xMid + 1; ++x) {
                    const float du = u - (static_cast<float>(x) + 0.5f + odd);
                    float w = 1.0f - (du * du + dv * dv) / (kReach * kReach);
                    if (w <= 0.0f) {
                        continue;
                    }
                    w = w * w * w;
                    const WorldTile& t = world.tile(row * tilesW_ + ((x % tilesW_) + tilesW_) % tilesW_);
                    total += w;
                    out.land += t.water ? -w : w;
                    out.warmth += w * t.temperature;
                    out.rain += w * t.rainfall;
                    if (t.water) {
                        sea += w;
                        out.depth += w * picClamp(static_cast<float>(-t.elevation) / 4000.0f, 0.0f, 1.0f);
                    } else {
                        dry += w;
                        // An ice-cold range is rock with snow on it, not an ice sheet.
                        static constexpr PicGround kCrag{"", 118, 110, 100, 0.0f};
                        const PicGround& biome = picGround(world.biomeName(t));
                        const PicGround& g = biome.r > 200.0f && biome.b > 200.0f && t.hilliness >= Hilliness::LargeHills ? kCrag : biome;
                        // Mixed as light, not as sRGB numbers.
                        out.r += w * g.r * g.r;
                        out.g += w * g.g * g.g;
                        out.b += w * g.b * g.b;
                        out.green += w * g.green;
                        out.metres += w * static_cast<float>(t.elevation);
                        out.hills += w * static_cast<float>(static_cast<int>(t.hilliness)) * 0.25f;
                    }
                }
            }
            if (total > 0.0f) {
                out.land /= total;
                out.warmth /= total;
                out.rain /= total;
            }
            if (sea > 0.0f) {
                out.depth /= sea;
            }
            if (dry > 0.0f) {
                out.r = std::sqrt(out.r / dry) / 255.0f;
                out.g = std::sqrt(out.g / dry) / 255.0f;
                out.b = std::sqrt(out.b / dry) / 255.0f;
                out.green /= dry;
                out.metres /= dry;
                out.hills /= dry;
            }
            looks_[static_cast<size_t>(gy) * static_cast<size_t>(looksW_) + static_cast<size_t>(gx)] = out;
        }
    }
}

WorldPicture::Look WorldPicture::lookAt(float u, float v) const {
    const float fx = picClamp(u * static_cast<float>(kLooksPerTile), 0.0f, static_cast<float>(looksW_ - 1) - 0.001f);
    const float fy = picClamp(v * static_cast<float>(kLooksPerTile), 0.0f, static_cast<float>(looksH_ - 1) - 0.001f);
    const int x = static_cast<int>(fx);
    const int y = static_cast<int>(fy);
    const float tx = fx - static_cast<float>(x);
    const float ty = fy - static_cast<float>(y);
    const Look* a = &looks_[static_cast<size_t>(y) * static_cast<size_t>(looksW_) + static_cast<size_t>(x)];
    const Look* c = a + looksW_;
    Look out;
    const auto mix = [&](float Look::*m) { out.*m = picMix(picMix(a[0].*m, a[1].*m, tx), picMix(c[0].*m, c[1].*m, tx), ty); };
    // A colour next to all sea is empty: weigh only the corners that have one.
    const float w[4] = {(1.0f - tx) * (1.0f - ty), tx * (1.0f - ty), (1.0f - tx) * ty, tx * ty};
    const Look* corner[4] = {a, a + 1, c, c + 1};
    float dry = 1e-5f;
    for (int k = 0; k < 4; ++k) {
        if (corner[k]->g > 0.0f) {
            dry += w[k];
            out.r += w[k] * corner[k]->r;
            out.g += w[k] * corner[k]->g;
            out.b += w[k] * corner[k]->b;
        }
    }
    out.r /= dry;
    out.g /= dry;
    out.b /= dry;
    mix(&Look::land);
    mix(&Look::metres);
    mix(&Look::depth);
    mix(&Look::hills);
    mix(&Look::warmth);
    mix(&Look::rain);
    mix(&Look::green);
    return out;
}

// The coastline: the tiles' own, frayed into bays and capes by noise, but a tile's middle always shows what the tile is.
float WorldPicture::coast(const Look& look, float u, float v) const {
    float c = look.land;
    if (std::fabs(c) < 0.95f) {
        c += (picFbm(u * 2.6f, v * 2.6f, seed_ + 41u, 5) - 0.5f) * 2.1f;
        float dx = 0.0f;
        float dy = 0.0f;
        const int tile = tileAt(u, v, dx, dy);
        if (tile >= 0) {
            const float own = picSmooth(0.46f, 0.14f, std::sqrt(dx * dx + dy * dy)) * 0.9f;
            const float side = water_[static_cast<size_t>(tile)] != 0 ? -1.0f : 1.0f;
            c = c * (1.0f - own) + side * own * 0.6f;
        }
    }
    return c;
}

void WorldPicture::stampLine(float u0, float v0, float u1, float v1, float width) {
    const float per = static_cast<float>(perTile_);
    const float x0 = u0 * per;
    const float y0 = v0 * per;
    const float x1 = u1 * per;
    const float y1 = v1 * per;
    const float half = std::max(0.55f, width * per * 0.5f);
    const float reach = half + 0.22f * per;  // the valley round it
    const float lx = x1 - x0;
    const float ly = y1 - y0;
    const float len2 = std::max(1e-6f, lx * lx + ly * ly);
    for (int y = std::max(0, static_cast<int>(std::min(y0, y1) - reach)); y <= std::min(picH_ - 1, static_cast<int>(std::max(y0, y1) + reach)); ++y) {
        for (int x = std::max(0, static_cast<int>(std::min(x0, x1) - reach)); x <= std::min(picW_ - 1, static_cast<int>(std::max(x0, x1) + reach)); ++x) {
            const float px = static_cast<float>(x) + 0.5f - x0;
            const float py = static_cast<float>(y) + 0.5f - y0;
            const float t = picClamp((px * lx + py * ly) / len2, 0.0f, 1.0f);
            const float d = std::sqrt((px - lx * t) * (px - lx * t) + (py - ly * t) * (py - ly * t));
            if (d >= reach) {
                continue;
            }
            // 1..0.5 over the water, 0.5..0 over the valley.
            const float value = d < half ? 1.0f - 0.5f * d / half : 0.5f * (1.0f - (d - half) / (reach - half));
            float& at = river_[static_cast<size_t>(y) * static_cast<size_t>(picW_) + static_cast<size_t>(x)];
            at = std::max(at, value);
        }
    }
}

// Rivers as winding curves through their tiles' middles, wider downstream.
void WorldPicture::stampRivers(const World& world) {
    static constexpr float kWide[5] = {0.0f, 0.030f, 0.050f, 0.085f, 0.13f};
    const auto wander = [&](float& u, float& v) {
        const float du = (picFbm(u * 1.9f, v * 1.9f, seed_ + 61u, 3) - 0.5f) * 0.55f;
        const float dv = (picFbm(u * 1.9f, v * 1.9f, seed_ + 67u, 3) - 0.5f) * 0.55f;
        u += du;
        v += dv;
    };
    const auto next = [&](int i) {
        const WorldTile& t = world.tile(i);
        return t.riverFlowsTo == kNoDirection || (t.river == RiverSize::None && !t.water) ? -1 : world.neighbour(i, t.riverFlowsTo);
    };
    std::vector<uint8_t> fed(static_cast<size_t>(world.tileCount()), 0);
    for (int i = 0; i < world.tileCount(); ++i) {
        if (const int to = next(i); to >= 0) {
            fed[static_cast<size_t>(to)] = 1;
        }
    }
    for (int i = 0; i < world.tileCount(); ++i) {
        const WorldTile& t = world.tile(i);
        const int to = next(i);
        if (to < 0 || (t.water && world.tile(to).water)) {
            continue;
        }
        const float u0 = picCentreU(world.tileX(i), world.tileY(i));
        const float v0 = picCentreV(world.tileY(i));
        const float v1 = picCentreV(world.tileY(to));
        float u1 = picCentreU(world.tileX(to), world.tileY(to));
        if (u1 - u0 > static_cast<float>(tilesW_) * 0.5f) {
            u1 -= static_cast<float>(tilesW_);
        } else if (u0 - u1 > static_cast<float>(tilesW_) * 0.5f) {
            u1 += static_cast<float>(tilesW_);
        }
        const float w0 = kWide[static_cast<size_t>(t.water ? world.tile(to).river : t.river)];
        const float w1 = world.tile(to).water ? w0 * 1.25f : kWide[static_cast<size_t>(world.tile(to).river)];
        const float mu = (u0 + u1) * 0.5f;
        const float mv = (v0 + v1) * 0.5f;
        // The far half of this link bends into the next one; the near half is the spring or the last one's bend.
        float cu = u1;
        float cv = v1;
        float eu = u1;
        float ev = v1;
        const int after = world.tile(to).water ? -1 : next(to);
        if (after >= 0) {
            float u2 = picCentreU(world.tileX(after), world.tileY(after));
            if (u2 - u1 > static_cast<float>(tilesW_) * 0.5f) {
                u2 -= static_cast<float>(tilesW_);
            } else if (u1 - u2 > static_cast<float>(tilesW_) * 0.5f) {
                u2 += static_cast<float>(tilesW_);
            }
            eu = (u1 + u2) * 0.5f;
            ev = (v1 + picCentreV(world.tileY(after))) * 0.5f;
        }
        const auto curve = [&](float au, float av, float bu, float bv, float du, float dv, float fromW, float toW) {
            constexpr int kSteps = 10;
            float lu = au;
            float lv = av;
            wander(lu, lv);
            for (int s = 1; s <= kSteps; ++s) {
                const float k = static_cast<float>(s) / static_cast<float>(kSteps);
                float pu = (1.0f - k) * (1.0f - k) * au + 2.0f * k * (1.0f - k) * bu + k * k * du;
                float pv = (1.0f - k) * (1.0f - k) * av + 2.0f * k * (1.0f - k) * bv + k * k * dv;
                wander(pu, pv);
                stampLine(lu, lv, pu, pv, picMix(fromW, toW, k));
                lu = pu;
                lv = pv;
            }
        };
        if (fed[static_cast<size_t>(i)] == 0 || t.water) {
            curve(u0, v0, (u0 + mu) * 0.5f, (v0 + mv) * 0.5f, mu, mv, t.water ? w0 : w0 * 0.4f, w0);
        }
        curve(mu, mv, cu, cv, eu, ev, w0, w1);
    }
}

// Ranges with crests, spurs and gullies running down them; `amount` is how mountainous the place is, 0..1.
float WorldPicture::mountain(float u, float v, float amount) const {
    const float wu = u + (picFbm(u * 0.9f, v * 0.9f, seed_ + 71u, 2) - 0.5f) * 0.9f;
    const float wv = v + (picFbm(u * 0.9f, v * 0.9f, seed_ + 73u, 2) - 0.5f) * 0.9f;
    const auto crest = [&](float a, float b) { return picRidges(a * 0.95f, b * 0.95f, seed_ + 31u, 3); };
    const float h = crest(wu, wv);
    constexpr float kE = 0.04f;
    const float gx = (crest(wu + kE, wv) - h) / kE;
    const float gy = (crest(wu, wv + kE) - h) / kE;
    const float slope = std::sqrt(gx * gx + gy * gy) + 1e-4f;
    const float sx = gx / slope;
    const float sy = gy / slope;
    const float steep = picSmooth(0.1f, 1.2f, slope);
    const float g1 = picGullies(wu * 4.2f, wv * 4.2f, sx, sy, seed_ + 81u);
    const float g2 = picGullies(wu * 9.0f, wv * 9.0f, sx, sy, seed_ + 83u);
    return amount * (0.30f + 0.70f * h + steep * (0.085f * g1 + 0.040f * g2));
}

void WorldPicture::liftRow(int row) {
    const float step = 1.0f / static_cast<float>(perTile_);
    const float v = (static_cast<float>(row) + 0.5f) * step;
    for (int x = 0; x < picW_; ++x) {
        const float u = (static_cast<float>(x) + 0.5f) * step;
        const Look look = lookAt(u, v);
        const size_t i = static_cast<size_t>(row) * static_cast<size_t>(picW_) + static_cast<size_t>(x);
        if (look.land < -0.98f) {
            lift_[i] = -0.02f;
            continue;
        }
        const float c = coast(look, u, v);
        if (c <= 0.0f) {
            lift_[i] = -0.02f;
            continue;
        }
        const float shore = picSmooth(0.0f, 0.35f, c);  // land comes up from the sea, no wall round it
        const float amount = look.hills * std::sqrt(look.hills);
        float h = look.metres / 4500.0f * 0.30f * shore;
        h += 0.030f * (picFbm(u * 2.4f, v * 2.4f, seed_ + 7u, 4) - 0.5f) * shore;
        if (amount > 0.01f) {
            h += 0.52f * mountain(u, v, amount) * (0.25f + 0.75f * shore);
        }
        // Rivers lie in valleys.
        const float valley = river_[i];
        if (valley > 0.0f) {
            h -= picSmooth(0.0f, 0.6f, valley) * (0.012f + 0.10f * amount);
        }
        lift_[i] = h;
    }
}

void WorldPicture::paintRow(int row, uint8_t* bgra, const uint8_t* dim) const {
    const float per = static_cast<float>(perTile_);
    const float step = 1.0f / per;
    const float v = (static_cast<float>(row) + 0.5f) * step;
    const auto lift = [&](int x, int y) {
        return lift_[static_cast<size_t>(std::clamp(y, 0, picH_ - 1)) * static_cast<size_t>(picW_) + static_cast<size_t>(std::clamp(x, 0, picW_ - 1))];
    };
    // Sun from the upper left, as maps are lit.
    constexpr float kSunX = -0.545f;
    constexpr float kSunY = -0.545f;
    constexpr float kSunZ = 0.637f;
    for (int x = 0; x < picW_; ++x) {
        uint8_t* out = bgra + static_cast<size_t>(x) * 4;
        const float u = (static_cast<float>(x) + 0.5f) * step;
        float dx = 0.0f;
        float dy = 0.0f;
        const int tile = tileAt(u, v, dx, dy);
        if (tile < 0) {
            out[0] = out[1] = out[2] = out[3] = 0;
            continue;
        }
        const Look near = lookAt(u, v);
        const float c = near.land < -0.98f ? near.land : coast(near, u, v);
        const float grain = picFbm(u * 7.0f, v * 7.0f, seed_ + 11u, 3);
        const float broad = picFbm(u * 0.8f, v * 0.8f, seed_ + 13u, 4);
        const bool lake = lake_[static_cast<size_t>(tile)] != 0;
        float r = 0.0f;
        float g = 0.0f;
        float b = 0.0f;
        if (c <= 0.0f) {
            // Water: pale over the shelf, clear turquoise in warm shallows, dark blue over the deep.
            const float off = picSmooth(0.0f, 1.0f, -c + (broad - 0.5f) * 0.5f);
            const float deep = picClamp(picSmooth(0.03f, 0.55f, near.depth + (broad - 0.5f) * 0.10f) * 0.65f + off * 0.35f, 0.0f, 1.0f);
            const float warm = picSmooth(15.0f, 24.0f, near.warmth);
            r = picMix(picMix(0.16f, 0.055f, off), 0.018f, deep);
            g = picMix(picMix(0.36f, 0.215f, off), 0.085f, deep);
            b = picMix(picMix(0.45f, 0.360f, off), 0.200f, deep);
            const float shallows = warm * picSmooth(0.85f, 0.10f, -c + (grain - 0.5f) * 0.5f) * picSmooth(0.35f, 0.05f, near.depth);
            r = picMix(r, 0.27f, shallows * 0.70f);
            g = picMix(g, 0.64f, shallows * 0.70f);
            b = picMix(b, 0.62f, shallows * 0.70f);
            // Reefs: a broken pale line where the warm shallows end.
            const float reef = warm * picSmooth(0.07f, 0.0f, std::fabs(-c - 0.52f + (broad - 0.5f) * 0.5f)) * picSmooth(0.50f, 0.62f, grain) *
                               picSmooth(0.30f, 0.08f, near.depth);
            r = picMix(r, 0.62f, reef * 0.55f);
            g = picMix(g, 0.84f, reef * 0.55f);
            b = picMix(b, 0.78f, reef * 0.55f);
            const float surf = picSmooth(0.05f, 0.0f, -c) * (0.35f + 0.5f * grain);
            r = picMix(r, 0.80f, surf * 0.6f);
            g = picMix(g, 0.88f, surf * 0.6f);
            b = picMix(b, 0.88f, surf * 0.6f);
            if (lake) {
                r = 0.050f + 0.02f * grain;
                g = 0.165f + 0.03f * grain;
                b = 0.235f + 0.03f * grain;
            }
            if (near.warmth < -5.0f) {
                // Pack ice, broken into floes at its edge.
                const float crack = picRidges(u * 2.2f, v * 2.2f, seed_ + 23u, 3);
                const float cover = picSmooth(-5.0f, -15.0f, near.warmth + (broad - 0.5f) * 10.0f);
                const float ice = picSmooth(1.0f - cover, 1.12f - cover, 1.0f - crack * 0.9f) * cover;
                r = picMix(r, 0.82f, ice);
                g = picMix(g, 0.88f, ice);
                b = picMix(b, 0.93f, ice);
            }
        } else {
            // Land, its biomes' colours running into each other along a ragged line.
            const float du = (picFbm(u * 2.2f, v * 2.2f, seed_ + 51u, 4) - 0.5f) * 0.9f;
            const float dv = (picFbm(u * 2.2f, v * 2.2f, seed_ + 53u, 4) - 0.5f) * 0.9f;
            const Look ground = lookAt(u + du, v + dv);
            const bool empty = ground.g <= 0.0f;
            r = empty ? near.r : ground.r;
            g = empty ? near.g : ground.g;
            b = empty ? near.b : ground.b;
            const float green = empty ? near.green : ground.green;
            // Dry and lush stretches within a biome.
            const float lush = (broad - 0.5f) * 0.9f + (grain - 0.5f) * 0.35f;
            r *= 1.0f - 0.22f * lush;
            g *= 1.0f - 0.10f * lush;
            b *= 1.0f - 0.20f * lush;
            const float crowns = picNoise(u * 21.0f, v * 21.0f, seed_ + 17u);
            const float canopy = 1.0f + green * 0.16f * (crowns - 0.55f);
            r *= canopy;
            g *= canopy;
            b *= canopy;
            const float height = lift(x, row);
            const float amount = near.hills * std::sqrt(near.hills);
            const float gx = (lift(x + 1, row) - lift(x - 1, row)) * 0.5f * per;
            const float gy = (lift(x, row + 1) - lift(x, row - 1)) * 0.5f * per;
            const float slope = std::sqrt(gx * gx + gy * gy);
            // Bare rock on steep high ground, less where forest holds the slopes.
            const float rock = picSmooth(0.30f, 0.75f, amount + 0.25f * slope - 0.18f * green + (grain - 0.5f) * 0.25f);
            r = picMix(r, 0.40f + 0.06f * broad, rock * 0.8f);
            g = picMix(g, 0.355f + 0.05f * broad, rock * 0.8f);
            b = picMix(b, 0.30f + 0.04f * broad, rock * 0.8f);
            // Snow where the crest is cold.
            const float cold = near.warmth - (height - near.metres / 4500.0f * 0.30f) * 42.0f + (grain - 0.5f) * 5.0f;
            const float snow = picSmooth(-1.0f, -11.0f, cold) * picSmooth(0.10f, 0.35f, amount) * picSmooth(1.5f, 0.35f, slope);
            r = picMix(r, 0.93f, snow);
            g = picMix(g, 0.95f, snow);
            b = picMix(b, 0.98f, snow);
            // Beaches: pale sand in the warm, grey shingle in the cold.
            const float beach = picSmooth(0.075f, 0.02f, c) * picSmooth(0.38f, 0.55f, picNoise(u * 2.7f, v * 2.7f, seed_ + 19u)) * (1.0f - rock);
            const float warm = picSmooth(4.0f, 18.0f, near.warmth);
            r = picMix(r, picMix(0.50f, 0.83f, warm), beach * 0.75f);
            g = picMix(g, picMix(0.49f, 0.76f, warm), beach * 0.75f);
            b = picMix(b, picMix(0.46f, 0.58f, warm), beach * 0.75f);
            // Rivers, green along their banks in dry country.
            const float river = river_[static_cast<size_t>(row) * static_cast<size_t>(picW_) + static_cast<size_t>(x)];
            if (river > 0.0f) {
                const float bank = picSmooth(0.18f, 0.5f, river) * (1.0f - green) * 0.55f * picSmooth(-2.0f, 8.0f, near.warmth);
                r = picMix(r, 0.27f, bank);
                g = picMix(g, 0.36f, bank);
                b = picMix(b, 0.17f, bank);
            }
            // Sun, sky light and the shadows ranges throw.
            const float nz = 1.0f / std::sqrt(1.0f + gx * gx + gy * gy);
            const float lit = (-gx * kSunX - gy * kSunY + kSunZ) * nz / kSunZ;
            float shade = 0.42f + 0.58f * picClamp(lit, 0.0f, 1.9f);
            if (amount > 0.03f) {
                float shadow = 0.0f;
                for (int s = 1; s <= 10; ++s) {
                    const float far = static_cast<float>(s) * 0.045f;
                    const int off = static_cast<int>(far * per * 0.7071f);
                    shadow = std::max(shadow, lift(x - off, row - off) - height - far * 0.80f);
                }
                shade *= 1.0f - 0.45f * picSmooth(0.0f, 0.05f, shadow);
            }
            r *= shade * 1.02f;
            g *= shade;
            b *= shade * (shade < 1.0f ? 1.06f : 0.97f);
            if (river > 0.0f) {
                const float water = picSmooth(0.44f, 0.60f, river);
                r = picMix(r, 0.085f, water * 0.92f);
                g = picMix(g, 0.225f, water * 0.92f);
                b = picMix(b, 0.305f, water * 0.92f);
            }
        }
        // The hexagon grid: there, but quiet.
        const float ax = std::fabs(dx);
        const float edge = 0.5f - std::max(ax, ax * 0.5f + std::fabs(dy) * kPicRowStep);
        const float line = picSmooth(1.5f * step, 0.3f * step, edge) * (c <= 0.0f ? 0.10f : 0.20f);
        r *= 1.0f - line;
        g *= 1.0f - line;
        b *= 1.0f - line;
        if (dim != nullptr && dim[tile] != 0) {
            const float grey = r * 0.3f + g * 0.59f + b * 0.11f;
            r = picMix(grey, r, 0.35f) * 0.55f;
            g = picMix(grey, g, 0.35f) * 0.55f;
            b = picMix(grey, b, 0.35f) * 0.55f;
        }
        out[0] = static_cast<uint8_t>(picClamp(b, 0.0f, 1.0f) * 255.0f + 0.5f);
        out[1] = static_cast<uint8_t>(picClamp(g, 0.0f, 1.0f) * 255.0f + 0.5f);
        out[2] = static_cast<uint8_t>(picClamp(r, 0.0f, 1.0f) * 255.0f + 0.5f);
        out[3] = 255;
    }
}

}  // namespace colony
