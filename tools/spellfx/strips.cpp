// Draws leaping lightning over a picture as the game does (ULightningBoltSubsystem: ColonySim/Lightning.h for its shape and its beat, Bolt of
// SpellFxShader.h for its look):
//   python3 tools/spellfx/strips.py <where to> builds it (it takes the shader's text out of the header first)
//   ./strips view.txt out.rgb depth.f32     out: w x h x 3 floats, to add; depth: metres along each ray, w x h floats
// view: w h | eye x y z | look x y z | lens (mm, 36 wide) | clock, in one row; then rows of
//   L seed age ax ay az bx by bz wide(m) strong    a leap that began `age` seconds ago, 1 the first and weaker after it
//   A seed bright wide(m) rough ax ay az bx by bz   a small arc
//   B seed age strong limbs then for each ax ay az bx by bz radius    what crawls over somebody it ran through
#include "hlsl.h"

#include "ColonySim/Lightning.h"

#include <cstdio>
#include <cstring>

#include "strips_look.inc"

struct Corner { float3 at; float u, along, shows, again; };

int main(int argc, char** argv) {
    if (argc < 4) return 1;
    FILE* f = fopen(argv[1], "r"); if (!f) return 1;
    float v[10]; for (float& x : v) if (fscanf(f, "%f", &x) != 1) return 1;
    const int w = int(v[0]), h = int(v[1]); const float3 eye(v[2], v[3], v[4]), to(v[5], v[6], v[7]); const float clock = v[9], k = 18.0f / v[8];
    const float3 F = normalize(to - eye), R = normalize(float3(F.y, -F.x, 0)), U = cross(R, F);
    std::vector<float> depth(size_t(w) * size_t(h)); FILE* z = fopen(argv[3], "rb"); if (!z || fread(depth.data(), 4, depth.size(), z) != depth.size()) return 1; fclose(z);
    std::vector<float3> out(depth.size());
    const auto draw = [&](const colony::BoltStrand& s, float wide, float bright, float lit, float branch, float cool, float hue, float again) {
        // ULightningBoltSubsystem::Build.
        std::vector<Corner> c; float along = 0; float3 last(0, 0, 0); const int n = int(s.points.size());
        const auto P = [&](int i) { const auto& p = s.points[size_t(i)]; return float3(p.x, p.y, p.z); };
        for (int i = 0; i < n; ++i) {
            const float3 at = P(i); along += i ? length(at - P(i - 1)) : 0; const float own = s.points[size_t(i)].width, least = length(at - eye) * 0.0036f * std::sqrt(max(own, 0.0f)), half = max(wide * own, least);
            int a = i, b = i; const auto near = [&](int q) { const float3 d = P(q) - at; return dot(d, d) < half * half * 2.56f; };
            while (a + 1 < n && (a == i || near(a))) ++a;
            while (b > 0 && (b == i || near(b))) --b;
            float3 side = cross(normalize(P(a) - P(b)), at - eye); const float l = length(side); side = l > 1e-5f ? side / l : last; if (dot(side, last) < 0) side = side * -1.0f; last = side;
            const float thin = clamp(wide * own / max(half, 1e-4f), 0.35f, 1.0f), shows = bright * thin * saturate(own * 2.5f);
            for (int j = 0; j < 2; ++j) c.push_back({at + side * (j ? half : -half), j ? 1.0f : -1.0f, along, shows, again});
        }
        const auto tri = [&](const Corner& A, const Corner& B, const Corner& C) {
            const Corner* q[3] = {&A, &B, &C}; float x[3], y[3], d[3];
            for (int i = 0; i < 3; ++i) { const float3 e = q[i]->at - eye; d[i] = dot(e, F); if (d[i] < 0.05f) return; x[i] = (dot(e, R) / d[i] / k + 1) * float(w) / 2; y[i] = (1 - dot(e, U) / d[i] / k * float(w) / float(h)) * float(h) / 2; }
            const float area = (x[1] - x[0]) * (y[2] - y[0]) - (x[2] - x[0]) * (y[1] - y[0]); if (std::fabs(area) < 1e-6f) return;
            const int x0 = max(0, int(std::floor(min(x[0], min(x[1], x[2]))))), x1 = min(w - 1, int(max(x[0], max(x[1], x[2])))), y0 = max(0, int(std::floor(min(y[0], min(y[1], y[2]))))), y1 = min(h - 1, int(max(y[0], max(y[1], y[2]))));
            for (int py = y0; py <= y1; ++py) for (int px = x0; px <= x1; ++px) {
                const float X = float(px) + 0.5f, Y = float(py) + 0.5f; float g[3];
                g[0] = ((x[1] - X) * (y[2] - Y) - (x[2] - X) * (y[1] - Y)) / area; g[1] = ((x[2] - X) * (y[0] - Y) - (x[0] - X) * (y[2] - Y)) / area; g[2] = 1 - g[0] - g[1];
                if (g[0] < 0 || g[1] < 0 || g[2] < 0) continue;
                const float iz = g[0] / d[0] + g[1] / d[1] + g[2] / d[2]; for (int i = 0; i < 3; ++i) g[i] = g[i] / d[i] / iz;
                const auto mix = [&](float Corner::*m) { return g[0] * (q[0]->*m) + g[1] * (q[1]->*m) + g[2] * (q[2]->*m); };
                const float a = (X / float(w) * 2 - 1) * k, b = (1 - Y / float(h) * 2) * k * float(h) / float(w); const size_t o = size_t(py) * size_t(w) + size_t(px); if (1 / iz * std::sqrt(1 + a * a + b * b) > depth[o]) continue;
                const float once = mix(&Corner::again); const float4 col = Bolt(float2(mix(&Corner::u), mix(&Corner::along)), mix(&Corner::shows), lerp(branch, lit, once), cool * once, clock, hue); out[o] += float3(col.x, col.y, col.z);
            }
        };
        for (int i = 2; i + 1 < int(c.size()); i += 2) { tri(c[size_t(i - 2)], c[size_t(i - 1)], c[size_t(i)]); tri(c[size_t(i - 1)], c[size_t(i + 1)], c[size_t(i)]); }
    };
    for (char what[4]; fscanf(f, "%3s", what) == 1;) {
        float q[10]; unsigned long long seed = 0; if (fscanf(f, "%llu", &seed) != 1) return 1;
        if (what[0] == 'L') {
            for (int i = 0; i < 9; ++i) if (fscanf(f, "%f", q + i) != 1) return 1;
            const colony::LeapBeat beat = colony::leapBeat(seed, q[0]); if (beat.stroke < 0) continue;
            const float hue = float(seed % 7) / 7.0f;
            for (const colony::BoltStrand& s : colony::lightningLeap(seed, beat.stroke, q[1], q[2], q[3], q[4], q[5], q[6], q[8])) draw(s, q[7], 0.35f + 0.65f * q[8], beat.lit, beat.side, beat.cool, hue, s.depth == 2 ? 0.0f : 1.0f);
        } else if (what[0] == 'B') {
            for (int i = 0; i < 3; ++i) if (fscanf(f, "%f", q + i) != 1) return 1;
            std::vector<colony::LeapLimb> limbs(static_cast<size_t>(q[2])); for (colony::LeapLimb& l : limbs) if (fscanf(f, "%f %f %f %f %f %f %f", &l.ax, &l.ay, &l.az, &l.bx, &l.by, &l.bz, &l.radius) != 7) return 1;
            for (const colony::LeapArc& a : colony::leapArcs(seed, q[0], q[1], limbs)) draw(colony::lightningArc(a.seed, a.ax, a.ay, a.az, a.bx, a.by, a.bz, 0.26f, 0.012f), a.wide, a.bright, 1.0f, 1.0f, 0.0f, 0.35f, 1.0f);
        } else {
            for (int i = 0; i < 9; ++i) if (fscanf(f, "%f", q + i) != 1) return 1;
            const float3 off(q[6] - q[3], q[7] - q[4], q[8] - q[5]); colony::BoltStrand s = colony::lightningArc(seed, q[3], q[4], q[5], q[6], q[7], q[8], q[2], max(0.006f, length(off) * 0.035f)); draw(s, q[1], q[0], 1.0f, 1.0f, 0.0f, 0.35f, 1.0f);
        }
    }
    fclose(f); f = fopen(argv[2], "wb"); if (!f) return 1; fwrite(out.data(), sizeof(float3), out.size(), f); fclose(f);
}
