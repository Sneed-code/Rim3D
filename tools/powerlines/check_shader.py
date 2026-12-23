#!/usr/bin/env python3
"""Compiles game/Source/Rim3DEditor/WireShader.hlsl without Unreal, to find typing mistakes before the PC does.

    python3 tools/powerlines/check_shader.py       needs glslangValidator (apt install glslang-tools)

Then works the same sum out here and compares the wind's push with wireBlowAngle's (WireRope.cpp)."""
import math
import os
import subprocess
import sys
import tempfile

ROOT = os.path.join(os.path.dirname(os.path.abspath(__file__)), "../..")
INPUTS = [("float2", "UV"), ("float3", "P"), ("float3", "O"), ("float3", "N"), ("float3", "Side"), ("float3", "Cam"), ("float2", "Fov"), ("float2", "Screen"),
          ("float", "T"), ("float4", "A"), ("float4", "B"), ("float", "Sag"), ("float", "Sway"), ("float", "Seed")]


def main():
    code = open(os.path.join(ROOT, "game/Source/Rim3DEditor/WireShader.hlsl"), encoding="utf-8").read().replace("WIRE_RADIUS", "0.600")
    commandlet = open(os.path.join(ROOT, "game/Source/Rim3DEditor/WireArtCommandlet.cpp"), encoding="utf-8").read()
    missing = [n for _, n in INPUTS if 'WireArtInput(Shape, TEXT("%s")' % n not in commandlet]
    src = "".join("static %s g%s;\n" % i for i in INPUTS) + "float3 Node(%s) {\n%s\n}\n" % (", ".join("%s %s" % i for i in INPUTS), code)
    src += "float4 main(float4 at : SV_Position) : SV_Target { return float4(Node(%s), 1); }\n" % ", ".join("g" + n for _, n in INPUTS)
    with tempfile.NamedTemporaryFile("w", suffix=".frag", delete=False) as f:
        f.write(src)
    run = subprocess.run(["glslangValidator", "-D", "-V", "-S", "frag", "-e", "main", "-o", os.devnull, f.name], capture_output=True, text=True)
    os.unlink(f.name)
    print("WireShader.hlsl:", "ok" if run.returncode == 0 else run.stdout[-1500:])
    # drag over weight of a 12 mm stranded copper wire (WireRopeRules)
    k = 0.5 * 1.2 * 1.1 * 0.012 / (0.76 * 9.81)
    same = abs(k - 0.001062) < 2e-6 and "0.001062" in code
    print("wind push:", "same as the sim plugin's" if same else "differs from WireRope.cpp: %.6f" % k)
    print("a 14 m span (sag 0.54 m) in a breeze of 6 m/s hangs out %.1f degrees, in a storm of 24 m/s %.0f" % (
        math.degrees(math.atan(k * 36)), math.degrees(math.atan(k * 576))))
    if missing:
        print("not wired in the commandlet:", missing)
    return 1 if run.returncode or missing or not same else 0


if __name__ == "__main__":
    sys.exit(main())
