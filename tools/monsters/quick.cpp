// Draws a posed monster with its own baked pictures on plain ground, in a fraction of a second a picture on a processor alone, for films and for looking
// over every frame (docs/design/monster-making.md "A quick look"). Sun with shadows, sky light, the shade in corners, bumps, metal, glow with bloom.
// Not the game's picture: it has no bounced light, and flames are soft dots.
//   g++ -O3 -march=native -ffast-math -std=c++20 -pthread quick.cpp -o quick
//   quick <setup file> [deep] < frames > pictures (rgb, 8 bits; deep: then the light and the distances)     both written by quick.py
#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <string>
#include <thread>
#include <vector>

struct V {
    float x = 0, y = 0, z = 0;
    V operator+(V b) const { return {x + b.x, y + b.y, z + b.z}; }
    V operator-(V b) const { return {x - b.x, y - b.y, z - b.z}; }
    V operator*(float k) const { return {x * k, y * k, z * k}; }
    V operator*(V b) const { return {x * b.x, y * b.y, z * b.z}; }
};
static float dot(V a, V b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
static V cross(V a, V b) { return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x}; }
static V unit(V a) { return a * (1.0f / std::sqrt(std::max(1e-20f, dot(a, a)))); }
static V mix(V a, V b, float k) { return a * (1 - k) + b * k; }

template <class F>
static void rows(int n, F f) {
    std::atomic<int> next{0};
    std::vector<std::thread> t;
    for (int i = 0; i < 4; ++i) {
        t.emplace_back([&] {
            for (int y = next.fetch_add(8); y < n; y = next.fetch_add(8)) {
                for (int q = y; q < std::min(n, y + 8); ++q) f(q);
            }
        });
    }
    for (auto& q : t) q.join();
}

struct Sheet {  // a picture and its halves
    std::vector<std::vector<uint8_t>> at;
    std::vector<int> w, h;
    bool there() const { return !at.empty(); }
    void read(FILE* f) {
        int32_t s[2];
        if (fread(s, 4, 2, f) != 2 || s[0] == 0) return;
        at.emplace_back(size_t(s[0]) * s[1] * 3), w.push_back(s[0]), h.push_back(s[1]);
        if (fread(at[0].data(), 1, at[0].size(), f) != at[0].size()) return;
        while (w.back() > 4 && h.back() > 4) {
            const int W = w.back() / 2, H = h.back() / 2, O = w.back();
            std::vector<uint8_t> n(size_t(W) * H * 3);
            const auto& o = at.back();
            rows(H, [&](int y) {
                for (int x = 0; x < W; ++x)
                    for (int c = 0; c < 3; ++c) {
                        const size_t i = (size_t(y) * 2 * O + x * 2) * 3 + c;
                        n[(size_t(y) * W + x) * 3 + c] = uint8_t((o[i] + o[i + 3] + o[i + size_t(O) * 3] + o[i + size_t(O) * 3 + 3] + 2) / 4);
                    }
            });
            at.push_back(std::move(n)), w.push_back(W), h.push_back(H);
        }
    }
    V get(float u, float v, float lod) const {
        const int l = std::clamp(int(lod + 0.5f), 0, int(at.size()) - 1), W = w[l], H = h[l];
        u -= std::floor(u), v -= std::floor(v);
        const float x = u * W - 0.5f, y = (1 - v) * H - 0.5f;
        const int x0 = int(std::floor(x)), y0 = int(std::floor(y));
        const float a = x - x0, b = y - y0;
        const uint8_t* p = at[l].data();
        const auto q = [&](int i, int j) {
            const uint8_t* s = p + (size_t((j + H) % H) * W + (i + W) % W) * 3;
            return V{float(s[0]), float(s[1]), float(s[2])};
        };
        return mix(mix(q(x0, y0), q(x0 + 1, y0), a), mix(q(x0, y0 + 1), q(x0 + 1, y0 + 1), a), b) * (1 / 255.0f);
    }
};
struct Paint {
    Sheet base, orm, bump, glow;
};
struct Part {
    std::vector<V> P, N;
    std::vector<float> UV;
    std::vector<uint32_t> F;
    std::vector<int32_t> M;
};

static V linear(V c) { return {std::pow(c.x, 2.2f), std::pow(c.y, 2.2f), std::pow(c.z, 2.2f)}; }

int main(int argc, char** argv) {
    if (argc < 2) return 1;
    FILE* f = fopen(argv[1], "rb");
    if (!f) return 1;
    int32_t head[4];  // width, height, finer by, paints
    if (fread(head, 4, 4, f) != 4) return 1;
    const int W = head[0], H = head[1], S = head[2], SW = W * S, SH = H * S;
    std::vector<Paint> paint(head[3]);
    for (Paint& p : paint) p.base.read(f), p.orm.read(f), p.bump.read(f), p.glow.read(f);
    fclose(f);
    const int D = 2048;
    std::vector<float> depth(size_t(SW) * SH), shade(size_t(D) * D);
    std::vector<uint32_t> which(depth.size());
    std::vector<V> lit(depth.size()), out(size_t(W) * H);
    struct Tri {
        V p[3], n[3];
        float uv[6];
        V tu, tv;
        float per;  // texture this much finer than the picture where it is a metre off
        int m;
    };
    for (;;) {
        float cam[16];  // eye, to, lens (mm on 36), toward the sun, sun's strength, sky's, focus of the shadow, its reach, exposure
        int32_t many[2];
        if (fread(cam, 4, 16, stdin) != 16 || fread(many, 4, 2, stdin) != 2) return 0;
        std::vector<Tri> T;
        for (int k = 0; k < many[0]; ++k) {
            int32_t n[2];
            if (fread(n, 4, 2, stdin) != 2) return 1;
            Part q;
            q.P.resize(n[0]), q.N.resize(n[0]), q.UV.resize(size_t(n[0]) * 2), q.F.resize(size_t(n[1]) * 3), q.M.resize(n[1]);
            if (fread(q.P.data(), 12, n[0], stdin) != size_t(n[0]) || fread(q.N.data(), 12, n[0], stdin) != size_t(n[0]) || fread(q.UV.data(), 8, n[0], stdin) != size_t(n[0]) ||
                fread(q.F.data(), 12, n[1], stdin) != size_t(n[1]) || fread(q.M.data(), 4, n[1], stdin) != size_t(n[1]))
                return 1;
            for (int i = 0; i < n[1]; ++i) {
                Tri t;
                for (int c = 0; c < 3; ++c) {
                    const uint32_t v = q.F[i * 3 + c];
                    t.p[c] = q.P[v], t.n[c] = q.N[v], t.uv[c * 2] = q.UV[v * 2], t.uv[c * 2 + 1] = q.UV[v * 2 + 1];
                }
                t.m = q.M[i];
                const V a = t.p[1] - t.p[0], b = t.p[2] - t.p[0];
                const float u1 = t.uv[2] - t.uv[0], v1 = t.uv[3] - t.uv[1], u2 = t.uv[4] - t.uv[0], v2 = t.uv[5] - t.uv[1], det = u1 * v2 - u2 * v1;
                const float r = std::fabs(det) > 1e-14f ? 1 / det : 0;
                t.tu = (a * v2 - b * v1) * r, t.tv = (b * u1 - a * u2) * r;
                const float area = std::sqrt(dot(cross(a, b), cross(a, b)));
                t.per = std::sqrt(std::fabs(det) / std::max(area, 1e-12f)) * (paint[t.m].base.there() ? float(paint[t.m].base.w[0]) : 1.0f);
                T.push_back(t);
            }
        }
        std::vector<float> dots(size_t(many[1]) * 7);  // place, size, colour
        if (many[1] && fread(dots.data(), 28, many[1], stdin) != size_t(many[1])) return 1;
        const V eye{cam[0], cam[1], cam[2]}, ahead = unit(V{cam[3], cam[4], cam[5]} - eye), side = unit(cross(ahead, {0, 0, 1})), up = cross(side, ahead);
        const float zoom = cam[6] / 36.0f * SW;
        const V sun = unit({cam[7], cam[8], cam[9]}), focus{cam[12], cam[13], 0.8f}, s1 = unit(cross(sun, {0, 0, 1})), s2 = cross(s1, sun);
        const float reach = cam[14], sunny = cam[10], skylit = cam[11], expose = cam[15];
        std::fill(depth.begin(), depth.end(), 1e9f), std::fill(which.begin(), which.end(), 0u), std::fill(shade.begin(), shade.end(), 1e9f);
        // Both the eye's picture and the sun's: bands of rows, each its own thread's.
        const auto draw = [&](std::vector<float>& z, std::vector<uint32_t>* id, int w, int h, auto place) {
            struct Flat { float x[3], y[3], q[3]; bool on; };
            std::vector<Flat> L(T.size());
            rows(int(T.size() / 512 + 1), [&](int b) {
                for (size_t i = size_t(b) * 512; i < std::min(T.size(), size_t(b + 1) * 512); ++i) {
                    L[i].on = true;
                    for (int c = 0; c < 3; ++c) L[i].on &= place(T[i].p[c], L[i].x[c], L[i].y[c], L[i].q[c]);
                }
            });
            const int band = 32;
            rows((h + band - 1) / band * 8, [&](int eighth) {
                if (eighth % 8) return;
                const int y0 = eighth / 8 * band, y1 = std::min(h, y0 + band);
                for (size_t i = 0; i < L.size(); ++i) {
                    const Flat& t = L[i];
                    if (!t.on) continue;
                    const float ly = std::min({t.y[0], t.y[1], t.y[2]}), hy = std::max({t.y[0], t.y[1], t.y[2]});
                    if (hy < y0 || ly > y1) continue;
                    const float lx = std::min({t.x[0], t.x[1], t.x[2]}), hx = std::max({t.x[0], t.x[1], t.x[2]});
                    if (hx < 0 || lx > w) continue;
                    const float area = (t.x[1] - t.x[0]) * (t.y[2] - t.y[0]) - (t.x[2] - t.x[0]) * (t.y[1] - t.y[0]);
                    if (std::fabs(area) < 1e-9f) continue;
                    const float inv = 1 / area;
                    for (int y = std::max(y0, int(ly)); y < std::min(y1, int(hy) + 1); ++y)
                        for (int x = std::max(0, int(lx)); x < std::min(w, int(hx) + 1); ++x) {
                            const float px = x + 0.5f, py = y + 0.5f;
                            const float a = ((t.x[1] - px) * (t.y[2] - py) - (t.x[2] - px) * (t.y[1] - py)) * inv, b = ((t.x[2] - px) * (t.y[0] - py) - (t.x[0] - px) * (t.y[2] - py)) * inv, c = 1 - a - b;
                            if (a < 0 || b < 0 || c < 0) continue;
                            const float d = id ? 1 / (a / t.q[0] + b / t.q[1] + c / t.q[2]) : a * t.q[0] + b * t.q[1] + c * t.q[2];
                            const size_t k = size_t(y) * w + x;
                            if (d < z[k]) {
                                z[k] = d;
                                if (id) (*id)[k] = uint32_t(i + 1);
                            }
                        }
                }
            });
        };
        draw(shade, nullptr, D, D, [&](V p, float& x, float& y, float& q) {
            const V r = p - focus;
            x = (dot(r, s1) / reach * 0.5f + 0.5f) * D, y = (dot(r, s2) / reach * 0.5f + 0.5f) * D, q = -dot(r, sun);
            return true;
        });
        draw(depth, &which, SW, SH, [&](V p, float& x, float& y, float& q) {
            const V r = p - eye;
            q = dot(r, ahead);
            if (q < 0.1f) return false;
            x = SW * 0.5f + dot(r, side) / q * zoom, y = SH * 0.5f - dot(r, up) / q * zoom;
            return true;
        });
        const auto sky = [&](V d) {
            const float h = std::clamp(d.z, -1.0f, 1.0f);
            const V high{0.30f, 0.42f, 0.60f}, low{0.72f, 0.76f, 0.80f}, ground{0.20f, 0.185f, 0.165f};
            return h > 0 ? mix(low, high, std::pow(h, 0.45f)) : mix(low, ground, std::min(1.0f, -h * 6));
        };
        const float dusk = std::min(1.0f, skylit / 0.85f);  // with little light from the sky, the sky itself is dark
        rows(SH, [&](int y) {
            for (int x = 0; x < SW; ++x) {
                const size_t k = size_t(y) * SW + x;
                const V ray = unit(ahead + side * ((x + 0.5f - SW * 0.5f) / zoom) - up * ((y + 0.5f - SH * 0.5f) / zoom));
                if (!which[k]) {
                    lit[k] = sky(ray) * (1.15f * dusk);
                    continue;
                }
                const Tri& t = T[which[k] - 1];
                const V p = eye + ray * (depth[k] / dot(ray, ahead));
                const V e1 = t.p[1] - t.p[0], e2 = t.p[2] - t.p[0], g = cross(e1, e2), r = p - t.p[0];
                const float gg = std::max(1e-20f, dot(g, g)), b = std::clamp(dot(cross(r, e2), g) / gg, 0.0f, 1.0f), c = std::clamp(dot(cross(e1, r), g) / gg, 0.0f, 1.0f - b), a = 1 - b - c;
                V n = unit(t.n[0] * a + t.n[1] * b + t.n[2] * c);
                const float u = t.uv[0] * a + t.uv[2] * b + t.uv[4] * c, v = t.uv[1] * a + t.uv[3] * b + t.uv[5] * c;
                const Paint& q = paint[t.m];
                const float lod = std::log2(std::max(1.0f, t.per * depth[k] / zoom / std::max(0.35f, std::sqrt(std::fabs(dot(unit(g), ray))))));
                const V base = linear(q.base.get(u, v, lod));
                V orm{1, 0.8f, 0};
                if (q.orm.there()) orm = q.orm.get(u, v, lod);
                if (dot(n, ray) > 0) n = n * -1;
                if (q.bump.there()) {
                    const V m = q.bump.get(u, v, lod) * 2 - V{1, 1, 1};
                    const V tu = unit(t.tu - n * dot(n, t.tu)), tv = unit(t.tv - n * dot(n, t.tv));
                    n = unit(tu * m.x + tv * m.y + n * std::max(0.05f, m.z));
                }
                // The shade in corners: what stands before a few places round this one, near by.
                float open = 0;
                const float wide = std::clamp(0.35f / depth[k] * zoom, 3.0f, 60.0f);
                const float spin = float((x * 7 + y * 13) % 16) * 0.3927f;
                for (int i = 0; i < 10; ++i) {
                    const float w = wide * (i + 0.7f) / 10, an = spin + i * 2.4f;
                    const int qx = std::clamp(int(x + w * std::cos(an)), 0, SW - 1), qy = std::clamp(int(y + w * std::sin(an)), 0, SH - 1);
                    const V ray2 = ahead + side * ((qx + 0.5f - SW * 0.5f) / zoom) - up * ((qy + 0.5f - SH * 0.5f) / zoom);
                    const float d2 = depth[size_t(qy) * SW + qx];
                    const V to = eye + ray2 * d2 - p;
                    const float l = std::sqrt(dot(to, to));
                    open += l < 0.6f ? std::max(0.0f, dot(to, n) / std::max(l, 1e-4f) - 0.12f) * (1 - l / 0.6f) : 0;
                }
                const float ao = std::clamp(1 - open * 0.26f, 0.12f, 1.0f) * mix({orm.x, 0, 0}, {1, 0, 0}, 0.25f).x;
                float sunlit = 0;
                const V rs = p + n * 0.012f - focus;
                const float sx = (dot(rs, s1) / reach * 0.5f + 0.5f) * D, sy = (dot(rs, s2) / reach * 0.5f + 0.5f) * D, sq = -dot(rs, sun) - 0.02f;
                for (int i = -2; i <= 2; ++i)
                    for (int j = -2; j <= 2; ++j) {
                        const int qx = int(sx + i * 1.1f), qy = int(sy + j * 1.1f);
                        sunlit += qx < 0 || qy < 0 || qx >= D || qy >= D || shade[size_t(qy) * D + qx] > sq ? 0.04f : 0;
                    }
                const float metal = orm.z, rough = std::clamp(orm.y, 0.08f, 1.0f), al = rough * rough;
                const V f0 = mix({0.04f, 0.04f, 0.04f}, base, metal), eyeward = ray * -1, h = unit(sun + eyeward);
                const float nl = std::max(0.0f, dot(n, sun)), nv = std::max(0.05f, dot(n, eyeward)), nh = std::max(0.0f, dot(n, h)), vh = std::max(0.0f, dot(eyeward, h));
                const float dd = nh * nh * (al * al - 1) + 1, dist = al * al / (3.1416f * dd * dd), kk = al * 0.5f, vis = 1 / (4 * (nl * (1 - kk) + kk) * (nv * (1 - kk) + kk));
                const V fr = f0 + (V{1, 1, 1} - f0) * std::pow(1 - vh, 5.0f);
                const V sunC{1.0f * sunny, 0.93f * sunny, 0.82f * sunny};
                V col = (base * ((1 - metal) / 3.1416f) + fr * (dist * vis)) * sunC * (nl * sunlit);
                const V around = mix(sky({0, 0, -1}), sky({0, 0, 1}), 0.5f + 0.5f * n.z);
                const V back = ray - n * (2 * dot(n, ray));
                const V fa = f0 + (V{std::max(1 - rough, f0.x), std::max(1 - rough, f0.y), std::max(1 - rough, f0.z)} - f0) * std::pow(1 - nv, 5.0f);
                col = col + (base * (1 - metal) * around + fa * mix(sky(back), around, rough) * (1 - 0.45f * rough)) * (skylit * ao);
                if (q.glow.there()) col = col + linear(q.glow.get(u, v, lod)) * 7.0f;
                lit[k] = mix(col, sky({ray.x, ray.y, 0.02f}) * (1.05f * dusk), 1 - std::exp(-std::max(0.0f, depth[k] - 14) / 34));
            }
        });
        // Flames and sparks.
        for (int i = 0; i < many[1]; ++i) {
            const float* d = &dots[size_t(i) * 7];
            const V r = V{d[0], d[1], d[2]} - eye;
            const float z = dot(r, ahead);
            if (z < 0.2f) continue;
            const float x = SW * 0.5f + dot(r, side) / z * zoom, y = SH * 0.5f - dot(r, up) / z * zoom, w = std::max(0.8f, d[3] / z * zoom);
            for (int qy = std::max(0, int(y - w)); qy < std::min(SH, int(y + w) + 1); ++qy)
                for (int qx = std::max(0, int(x - w)); qx < std::min(SW, int(x + w) + 1); ++qx) {
                    const float l = ((qx - x) * (qx - x) + (qy - y) * (qy - y)) / (w * w);
                    const size_t k = size_t(qy) * SW + qx;
                    if (l < 1 && depth[k] > z - d[3] * 0.5f) lit[k] = lit[k] + V{d[4], d[5], d[6]} * ((1 - l) * (1 - l));
                }
        }
        rows(H, [&](int y) {
            for (int x = 0; x < W; ++x) {
                V s;
                for (int j = 0; j < S; ++j)
                    for (int i = 0; i < S; ++i) {
                        const V q = lit[size_t(y * S + j) * SW + x * S + i];
                        s = s + q * (1 / (1 + std::max({q.x, q.y, q.z}) * 0.3f));  // one bright grain doesn't spoil its edge
                    }
                s = s * (1.0f / (S * S));
                out[size_t(y) * W + x] = s * (1 / std::max(0.2f, 1 - std::max({s.x, s.y, s.z}) * 0.3f));
            }
        });
        // What is brighter than white runs over its edges.
        const int bw = W / 4, bh = H / 4;
        std::vector<V> soft(size_t(bw) * bh), other(soft.size());
        for (int y = 0; y < bh; ++y)
            for (int x = 0; x < bw; ++x) {
                V s;
                for (int j = 0; j < 4; ++j)
                    for (int i = 0; i < 4; ++i) {
                        const V q = out[size_t(y * 4 + j) * W + x * 4 + i];
                        const float m = std::max({q.x, q.y, q.z});
                        s = s + q * (std::max(0.0f, m - 1.3f) / std::max(m, 1e-3f) / 16);
                    }
                soft[size_t(y) * bw + x] = s;
            }
        for (int way = 0; way < 4; ++way) {
            const int step = way < 2 ? 1 : 3;
            rows(bh, [&](int y) {
                for (int x = 0; x < bw; ++x) {
                    V s;
                    for (int i = -3; i <= 3; ++i) {
                        const int qx = way % 2 ? x : std::clamp(x + i * step, 0, bw - 1), qy = way % 2 ? std::clamp(y + i * step, 0, bh - 1) : y;
                        s = s + soft[size_t(qy) * bw + qx] * (0.25f * std::exp(-i * i / 5.0f));
                    }
                    other[size_t(y) * bw + x] = s;
                }
            });
            soft.swap(other);
        }
        std::vector<uint8_t> pic(size_t(W) * H * 3);
        rows(H, [&](int y) {
            for (int x = 0; x < W; ++x) {
                const V glow = soft[size_t(std::min(bh - 1, y / 4)) * bw + std::min(bw - 1, x / 4)];
                const V c = (out[size_t(y) * W + x] + glow * 0.7f) * expose;
                const float v[3] = {c.x, c.y, c.z};
                for (int i = 0; i < 3; ++i) {  // a soft shoulder, as film has
                    const float q = v[i], w = (q * (2.2f * q + 0.03f)) / (q * (2.2f * q + 0.62f) + 0.18f);
                    pic[(size_t(y) * W + x) * 3 + i] = uint8_t(std::clamp(std::pow(std::max(0.0f, w), 1 / 2.2f), 0.0f, 1.0f) * 255 + 0.5f);
                }
            }
        });
        fwrite(pic.data(), 1, pic.size(), stdout);
        if (argc > 2) {  // for the game's own fire and lightning laid over it: the light itself, and how far each ray goes
            std::vector<float> ray(size_t(W) * H);
            for (int y = 0; y < H; ++y)
                for (int x = 0; x < W; ++x) {
                    const float a = ((x + 0.5f) * S - SW * 0.5f) / zoom, b = ((y + 0.5f) * S - SH * 0.5f) / zoom;
                    ray[size_t(y) * W + x] = std::min(900.0f, depth[size_t(y * S + S / 2) * SW + x * S + S / 2]) * std::sqrt(1 + a * a + b * b);
                }
            fwrite(out.data(), 12, out.size(), stdout), fwrite(ray.data(), 4, ray.size(), stdout);
        }
        fflush(stdout);
    }
}
