"""Renders the stump cut shader (game/Source/Rim3DEditor/GoreCutShader.h, M_GoreCut) without Unreal: the HLSL is compiled
as C++ with a few vector types and drawn on a flat cut through an arm (bone and marrow in the middle) and a neck (spine,
cord, windpipe), lit from above, to a PNG.
  python3 tools/gore_cut_preview.py out.png [radius_cm]"""
import os
import re
import subprocess
import sys
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
HEADER = os.path.join(HERE, "..", "game", "Source", "Rim3DEditor", "GoreCutShader.h")

SHIM = r"""
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <algorithm>
struct float2 { float x, y; float2() : x(0), y(0) {} float2(float a, float b) : x(a), y(b) {} };
struct float3 { float x, y, z; float3() : x(0), y(0), z(0) {} float3(float a, float b, float c) : x(a), y(b), z(c) {} };
static float2 operator+(float2 a, float2 b) { return float2(a.x + b.x, a.y + b.y); }
static float2 operator-(float2 a, float2 b) { return float2(a.x - b.x, a.y - b.y); }
static float2 operator*(float2 a, float2 b) { return float2(a.x * b.x, a.y * b.y); }
static float2 operator*(float2 a, float s) { return float2(a.x * s, a.y * s); }
static float2 operator*(float s, float2 a) { return float2(a.x * s, a.y * s); }
static float3 operator+(float3 a, float3 b) { return float3(a.x + b.x, a.y + b.y, a.z + b.z); }
static float3 operator-(float3 a, float3 b) { return float3(a.x - b.x, a.y - b.y, a.z - b.z); }
static float3 operator*(float3 a, float s) { return float3(a.x * s, a.y * s, a.z * s); }
static float3 operator*(float s, float3 a) { return float3(a.x * s, a.y * s, a.z * s); }
static float frac(float v) { return v - std::floor(v); }
static float2 frac(float2 v) { return float2(frac(v.x), frac(v.y)); }
static float2 floor(float2 v) { return float2(std::floor(v.x), std::floor(v.y)); }
static float dot(float2 a, float2 b) { return a.x * b.x + a.y * b.y; }
static float lerp(float a, float b, float t) { return a + (b - a) * t; }
static float3 lerp(float3 a, float3 b, float t) { return a + (b - a) * t; }
static float saturate(float v) { return std::min(1.0f, std::max(0.0f, v)); }
static float smoothstep(float a, float b, float v) { float t = saturate((v - a) / (b - a)); return t * t * (3 - 2 * t); }
static float3 normalize(float3 v) { float l = std::sqrt(v.x * v.x + v.y * v.y + v.z * v.z); return v * (1.0f / std::max(l, 1e-6f)); }
using std::sin; using std::sqrt; using std::max; using std::min;
static const float Px = 0.013f, Seed = 0.0f;   // the material's own inputs: a pixel's size in cm, the pawn's number
static float3 shade(float2 P, float2 T, float3 VC, float Out) {
float3 SK(0.62f, 0.42f, 0.33f);
BODY
}
static float lin2srgb(float c) { c = saturate(c); return c <= 0.0031308f ? 12.92f * c : 1.055f * std::pow(c, 1.0f / 2.4f) - 0.055f; }
int main(int argc, char** argv) {
  const int W = 1400, Hh = 700; float R = argc > 2 ? (float)atof(argv[2]) : 4.5f;
  FILE* f = fopen(argv[1], "wb"); fprintf(f, "P6 %d %d 255\n", W, Hh);
  const float3 skin(0.62f, 0.42f, 0.33f), bone(0.62f, 0.55f, 0.44f), cart(0.80f, 0.62f, 0.56f), cord(0.82f, 0.76f, 0.66f);
  const float3 L = normalize(float3(-0.4f, 0.5f, 0.75f));
  for (int y = 0; y < Hh; ++y) for (int x = 0; x < W; ++x) {
    int panel = x / 700; float px = (x % 700 - 350) / 350.0f * R * 1.15f; float py = (y - 350) / 350.0f * R * 1.15f;
    float r = std::sqrt(px * px + py * py); float3 c(0.04f, 0.04f, 0.045f);
    if (r < R) {
      float2 P(px, py); float part = 0, F = r / R; float3 vc = skin;
      if (panel == 0) {
        float rb = std::sqrt((px - 0.05f * R) * (px - 0.05f * R) + (py - 0.02f * R) * (py - 0.02f * R));
        if (rb < 0.17f * R) { part = 2; vc = bone; } else if (rb < 0.32f * R) { part = 1; vc = bone; }
      } else {
        float rs = std::sqrt((px + 0.36f * R) * (px + 0.36f * R) + py * py);
        float rc = std::sqrt((px + 0.66f * R) * (px + 0.66f * R) + py * py);
        float rw = std::sqrt((px - 0.46f * R) * (px - 0.46f * R) + py * py);
        if (rc < 0.09f * R) { part = 3; vc = cord; } else if (rs < 0.15f * R) { part = 2; vc = bone; } else if (rs < 0.27f * R) { part = 1; vc = bone; }
        else if (rw < 0.13f * R) { part = 5; } else if (rw < 0.2f * R) { part = 3; vc = cart; }
      }
      float3 col = shade(P, float2(part, F), vc, 0.0f);
      float rough = shade(P, float2(part, F), vc, 1.0f).x;
      float3 n = shade(P, float2(part, F), vc, 2.0f);
      float ndl = std::max(0.0f, n.x * L.x + n.y * L.y + n.z * L.z);
      float3 hv = normalize(L + float3(0, 0, 1)); float ndh = std::max(0.0f, n.x * hv.x + n.y * hv.y + n.z * hv.z);
      float a = rough * rough; float spec = std::pow(ndh, 2.0f / std::max(a * a, 1e-4f) - 2.0f) * (1.0f - rough) * 0.6f;
      c = col * (0.15f + 0.9f * ndl) + float3(spec, spec, spec);
    }
    unsigned char rgb[3] = {(unsigned char)(lin2srgb(c.x) * 255), (unsigned char)(lin2srgb(c.y) * 255), (unsigned char)(lin2srgb(c.z) * 255)};
    fwrite(rgb, 1, 3, f);
  }
  fclose(f); return 0;
}
"""


def main():
    out = sys.argv[1] if len(sys.argv) > 1 else "gore_cut.png"
    radius = sys.argv[2] if len(sys.argv) > 2 else "4.5"
    text = open(HEADER, encoding="utf-8").read()
    body = text.split('R"HLSL(', 1)[1].split(')HLSL"', 1)[0]
    body = re.sub(r"\bout float3\b", "float3&", body)
    body = re.sub(r"\bout float\b", "float&", body)
    work = tempfile.mkdtemp(prefix="gorecut_")
    src = os.path.join(work, "p.cpp")
    exe = os.path.join(work, "p")
    open(src, "w").write(SHIM.replace("BODY", body))
    subprocess.check_call(["g++", "-O2", "-std=c++17", "-fsingle-precision-constant", "-o", exe, src])
    ppm = os.path.join(work, "p.ppm")
    subprocess.check_call([exe, ppm, radius])
    try:
        from PIL import Image
        Image.open(ppm).save(out)
    except ImportError:
        os.replace(ppm, os.path.splitext(out)[0] + ".ppm")
    print("wrote", out)


if __name__ == "__main__":
    main()
