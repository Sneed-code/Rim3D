"""Turns game/Source/Rim3DEditor/LampShader.hlsl into a Blender (OSL) shader, so the pictures show what the game's own code draws.

    python3 tools/lamps/osl.py out.osl"""
import re
import sys
from pathlib import Path

SOURCE = Path(__file__).resolve().parents[2] / "game/Source/Rim3DEditor/LampShader.hlsl"

HEAD = """#define saturate(v) clamp(v, 0.0, 1.0)
#define lerp(a, b, t) mix(a, b, t)
float frac(float v) { return v - floor(v); }
float ramp(float a, float b, float v) { float t = clamp((v - a) / (b - a), 0.0, 1.0); return t * t * (3.0 - 2.0 * t); }  // may run downwards
shader RimLamp(float State = 0.0, float Broken = 0.0, float Seed = 0.3, float PxScale = 1.0, float Flip = 0.0,
  output color Base = 0.0, output color OutEmitC = 0.0, output float OutRough = 0.5, output float OutMetal = 0.0, output normal OutN = N)
{
  float U = u_in; float V = mix(v_in, 1.0 - v_in, Flip);  // Blender turns a GLB's V over when it reads one
"""


def convert(text):
    text = re.sub(r"//.*", "", text)
    text = re.sub(r"\bN\b", "LN", text)                       # N and P are the renderer's own names
    text = re.sub(r"\bfloat3\(", "vector(", text)
    text = re.sub(r"\bfloat3\b", "vector", text)
    for i, axis in enumerate("xyz"):
        text = re.sub(rf"\b([A-Za-z]\w*)\.{axis}\b", rf"\1[{i}]", text)
    text = re.sub(r"\bsmoothstep\b", "ramp", text)
    text = re.sub(r"\bround\b", "round_", text)
    text = re.sub(r"\bon\b", "on_", text)
    text = text.replace("OutEmit =", "vector OutEmit =").replace("OutNormal =", "vector OutNormal =")
    return text.replace("return base;", "")


def osl():
    return f"""{HEAD.replace('u_in', 'UVs[0]').replace('v_in', 'UVs[1]').replace('shader RimLamp(', 'shader RimLamp(point UVs = 0.0, vector AlongU = vector(1, 0, 0), ')}
  // the lens's own axes in the world, from the way U and V run over it
  vector du = Dx(P); vector dv = Dy(P);
  float a = Dx(U), b = Dy(U), c = Dx(V), e = Dy(V);
  float det = a * e - b * c;
  vector Tu = AlongU, Tv = cross(N, AlongU);
  if (abs(det) > 1e-20) {{ Tu = (du * e - dv * c) / det; Tv = (dv * a - du * b) / det; }}
  Tu = normalize(Tu - dot(Tu, N) * N); Tv = normalize(Tv - dot(Tv, N) * N - dot(Tv, Tu) * Tu);
  float Px = PxScale * max(max(abs(a), abs(b)), max(abs(c), abs(e)));
  vector To = dot(I, N) > 0 ? -I : I;  // Cycles gives it from the glass to the eye
  vector Eye = vector(dot(To, Tu), dot(To, Tv), dot(To, N));
  vector UpW = vector(0, 0, 1);
  vector Up = vector(dot(UpW, Tu), dot(UpW, Tv), dot(UpW, N));
  float On = State;
{convert(SOURCE.read_text())}
  Base = (color)base; OutEmitC = (color)OutEmit;
  OutN = normalize(OutNormal[0] * Tu + OutNormal[1] * Tv + OutNormal[2] * N);
}}
"""


if __name__ == "__main__":
    Path(sys.argv[1]).write_text(osl())
