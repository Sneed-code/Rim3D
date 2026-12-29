"""The lifelike eye without Unreal: runs the game's own shader text (game/Source/Rim3DEditor/EyeTurn.h, EyeLife.h) and lays it out as pictures over the
clear shell each eye is drawn on, as seen from one camera (docs/design/eyes.md "The lifelike eye"). For previews and for checking the text compiles.

    python3 tools/makehuman/eye_preview.py <folder of iris.png and sclera.png> [out.png]     (pip install slangpy opencv-python-headless)"""
import os
import re
import sys

import cv2
import numpy as np

if os.path.exists("/opt/lavapipe/lvp_icd.json"):       # the cloud has no graphics card: the processor stands in
    os.environ.setdefault("VK_ICD_FILENAMES", "/opt/lavapipe/lvp_icd.json")
HERE = os.path.dirname(os.path.abspath(__file__))
EDITOR = os.path.join(HERE, "..", "..", "game", "Source", "Rim3DEditor")
SHELL, SPAN = (0.9353, 0.9332), 0.0564 * 1.03       # where the shell lies in the texture, and how far it reaches
SIZE = 1024
LOOK = {"Colour": (0.10, 0.045, 0.014), "White": (0.56, 0.50, 0.45), "Pupil": 0.30, "Brightest": 0.36, "Warm": 0.7, "Limbus": 0.85, "Veins": 0.8, "Lid": 1.0,
        "Depth": 0.55, "Bulge": 0.35, "Size": 1.0, "Seed": 0.31, "Relief": 1.0,
        "Shy": 0.28, "Inner": (0.0, 0.0, 0.0), "Shape": (0.0, 0.0, 0.0, 0.0)}     # Shape: the pupil's half height, half width, lean, 1 to use them (else round)


def text(name, constant):
    """The shader text of one constant of a header: ordinary or raw strings."""
    s = open(os.path.join(EDITOR, name), encoding="utf-8").read().split("const " + constant, 1)[1]
    if 'R"HLSL(' in s[:40]:
        return s.split('R"HLSL(', 1)[1].split(')HLSL"', 1)[0]
    s = re.sub(r"(?m)^\s*//.*$", "", s.split(");", 1)[0] if constant != "EyeTurnCode" else s.split('} T;\\n"', 1)[0] + '} T;\\n"')
    return "".join(re.findall(r'"((?:[^"\\]|\\.)*)"', s)).replace("\\n", "\n")


def node(name):
    """The body of one of the commandlet's nodes: const TCHAR* const <name> = TEXT(R"HLSL(...)HLSL")."""
    return text("EyeLifeCommandlet.cpp", name)


def shader():
    turn, life = text("EyeTurn.h", "EyeTurnCode"), text("EyeLife.h", "EyeLifeCode")
    return f"""
struct Set {{ float3 Colour; float Pupil; float3 White; float Brightest; float3 Cam; float Warm; float4 Gaze; float Limbus; float Veins; float Lid; float Depth;
  float Bulge; float Size; float Seed; float Relief; float Side; float Pixel; float3 Inner; float Shy; float4 Shape; }};
Texture2D IrisTex; Texture2D WhiteTex; SamplerState IrisTexSampler; SamplerState WhiteTexSampler; RWStructuredBuffer<float4> Out; ConstantBuffer<Set> S;
{turn.replace('} T;', '};')}
static FEyeTurn T;
{life.replace('} L;', '};')}
static FEyeLife L;
#define ddx(x) DX_
#define ddy(x) DY_
float3 geo(float2 UV, float Side, float3 Cam, float Depth, float Bulge, float Size) {{ {node('EyeLifeGeo')} }}
void all(float2 RawUV, float2 UV, float3 Geo, float2 DX_, float2 DY_, out float3 colour, out float rough, out float open, out float3 lean) {{
  float Side = S.Side; float4 Gaze = S.Gaze; float3 IrisColour = S.Colour; float PupilNow = S.Pupil; float IrisMax = S.Brightest; float WarmZone = S.Warm; float Limbus = S.Limbus;
  float3 Inner = S.Inner; float Shy = S.Shy; float4 Shape = S.Shape; float Veins = S.Veins; float LidShade = S.Lid; float3 White = S.White; float Seed = S.Seed; float Size = S.Size; float Relief = S.Relief; float3 Cam = S.Cam;
  {node('EyeLifeLook')}
}}
[shader("compute")][numthreads(1, 1, 1)] void draw(uint3 id : SV_DispatchThreadID) {{
  const int N = {SIZE}; float2 raw = ((float2(id.xy) + 0.5) / N * 2.0 - 1.0) * {SPAN} + float2({SHELL[0]}, {SHELL[1]});
  float2 g = T.aim(S.Gaze, S.Side); float3 m = T.back(T.way(raw, S.Side), g); float2 uv = T.paint(m, S.Side);
  // The camera's way as the turned iris sees it (the commandlet's EyeTurnedCamera, from the head's frame instead of the shell's).
  float3 v = T.back(S.Cam, g); float s = max(length(m.xz), 1e-6); float2 o = m.xz / s; float2 w = float2(-o.y, o.x);
  float2 p = T.flat(o, S.Side) * dot(v, float3(o.x * m.y, -s, o.y * m.y)) + T.flat(w, S.Side) * dot(v, float3(w.x, 0.0, w.y));
  float3 q = geo(uv, S.Side, float3(p, max(dot(v, m), 0.05)), S.Depth, S.Bulge, S.Size);
  float3 c; float r; float a; float3 l; all(raw, uv, q, float2(S.Pixel, 0), float2(0, S.Pixel), c, r, a, l); int at = int(id.y * N + id.x); Out[at] = float4(c, r); Out[N * N + at] = float4(l, a);
}}"""


class Eye:
    def __init__(self, sheets):
        import slangpy as sp
        self.sp = sp
        self.device = sp.Device(type=sp.DeviceType.vulkan)
        module = self.device.load_module_from_source("eye", shader())
        self.kernel = self.device.create_compute_kernel(self.device.link_program([module], [module.entry_point("draw")]))
        self.tex = [self.picture(os.path.join(sheets, n)) for n in ("iris.png", "sclera.png")]
        self.smp = self.device.create_sampler(address_u=sp.TextureAddressingMode.wrap, address_v=sp.TextureAddressingMode.wrap, max_anisotropy=8)

    def picture(self, path):
        im = cv2.imread(path, cv2.IMREAD_UNCHANGED)[..., [2, 1, 0, 3]].astype("f4") / 255
        sp, h, w = self.sp, *im.shape[:2]
        levels = 1 + int(np.log2(min(h, w)))
        use = sp.TextureUsage.shader_resource | sp.TextureUsage.copy_destination
        t = self.device.create_texture(type=sp.TextureType.texture_2d, format=sp.Format.rgba32_float, width=w, height=h, mip_count=levels, usage=use)
        for i in range(levels):
            t.copy_from_numpy(np.ascontiguousarray(im), mip=i)
            im = cv2.resize(im, (max(im.shape[1] // 2, 1), max(im.shape[0] // 2, 1)), interpolation=cv2.INTER_AREA)
        return t

    def bake(self, side, cam, gaze=(0, 0, 0, 0), pixel=0.008, **look):
        """colour (linear), roughness, how open to the sky, which way the iris leans; laid over the shell (row 0 = v least). cam: from the eye to the camera,
        x to the person's left, y forwards, z up; pixel: how many iris radii one pixel of the final picture spans."""
        sp, k = self.sp, {**LOOK, **look}
        out = self.device.create_buffer(element_count=2 * SIZE * SIZE, struct_size=16, usage=sp.BufferUsage.unordered_access | sp.BufferUsage.copy_source | sp.BufferUsage.copy_destination)
        cam = np.asarray(cam, float) / np.linalg.norm(cam)
        s = {**{n: ((sp.float3 if len(v) == 3 else sp.float4)(*map(float, v)) if isinstance(v, tuple) else float(v)) for n, v in k.items()}, "Cam": sp.float3(*map(float, cam)), "Gaze": sp.float4(*map(float, gaze)), "Side": float(side), "Pixel": pixel}
        self.kernel.dispatch(sp.uint3(SIZE, SIZE, 1), vars={"IrisTex": self.tex[0], "WhiteTex": self.tex[1], "IrisTexSampler": self.smp, "WhiteTexSampler": self.smp, "Out": out, "S": s})
        a = out.to_numpy().view("f4").reshape(2, SIZE, SIZE, 4)
        return a[0, ..., :3], a[0, ..., 3], a[1, ..., 3], a[1, ..., :3]


if __name__ == "__main__":
    e, srgb = Eye(sys.argv[1]), lambda c: np.where(c < .0031308, c * 12.92, 1.055 * np.clip(c, 1e-9, None) ** (1 / 2.4) - .055)
    tone = {"brown": (0.10, 0.045, 0.014), "blue": (0.16, 0.24, 0.34), "green": (0.15, 0.17, 0.07), "dark": (0.03, 0.013, 0.005)}
    rows = []
    kinds = [dict(Colour=c) for c in tone.values()] + [dict(Colour=(0.30, 0.22, 0.03), Inner=(0.45, 0.28, 0.05), Shape=(0.62, 0.10, 0.1, 1.0), Shy=0.0, Size=1.5), dict(Colour=(0.10, 0.22, 0.06), Shape=(0.30, 0.55, 0, 1.0), Shy=0.1, Size=1.3)]
    for i, k in enumerate(kinds):
        a = SIZE // 4
        rows.append(np.vstack([srgb(e.bake(1, cam, Seed=0.17 + i * 0.23, **k)[0])[a:-a, a:-a] for cam in ((0, 1, 0), (0.8, 1, 0.2))]))
    cv2.imwrite(sys.argv[2] if len(sys.argv) > 2 else "eye.png", np.clip(np.hstack(rows)[..., ::-1] * 255, 0, 255))
