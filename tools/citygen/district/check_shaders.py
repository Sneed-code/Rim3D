#!/usr/bin/env python3
"""Compiles the HLSL inside DistrictArtCommandlet.cpp without Unreal, to find typing mistakes before the PC does.

    python3 check_shaders.py            needs glslangValidator (apt install glslang-tools)

Each Custom node's text is put into a function with the node's inputs, as Unreal does. This finds syntax errors, unknown names
and wrong types; Unreal's own compiler can still object to other things."""
import os
import re
import subprocess
import sys
import tempfile

SOURCE = os.path.join(os.path.dirname(os.path.abspath(__file__)), "../../../game/Source/Rim3DEditor/DistrictArtCommandlet.cpp")
TYPES = {"Position": "float3", "Own": "float3", "T": "float", "Normal": "float3", "Vertex": "float3", "View": "float3", "UV": "float2", "Time": "float", "Age": "float", "Pixel": "float2", "Frame": "float"}
SIZES = {"CMOT_Float1": "float", "CMOT_Float2": "float2", "CMOT_Float3": "float3", "CMOT_Float4": "float4"}
HEAD = """struct FMaterialPixelParameters { float TwoSidedSign; };
float4 Texture2DSample(Texture2D t, SamplerState s, float2 uv) { return t.Sample(s, uv); }
float4 Texture2DSampleGrad(Texture2D t, SamplerState s, float2 uv, float2 x, float2 y) { return t.SampleGrad(s, uv, x, y); }
float4 Texture2DSampleLevel(Texture2D t, SamplerState s, float2 uv, float level) { return t.SampleLevel(s, uv, level); }
"""


def text(block):
    """The C++ string pieces of a TEXT(...) block, comments left out, joined."""
    lines = [re.sub(r'^((?:[^"/]|"(?:\\.|[^"\\])*"|/(?!/))*)//.*$', r"\1", line) for line in block.splitlines()]
    return "".join(re.findall(r'"((?:\\.|[^"\\])*)"', "\n".join(lines))).replace("\\n", "\n").replace('\\"', '"')


def main():
    cpp = open(SOURCE, encoding="utf-8").read()
    noise = text(re.search(r"#define DISTRICT_ART_NOISE \\\n((?:.*\\\n)*.*)", cpp).group(1).replace("\\\n", "\n"))
    # glslang trips over functions inside a struct, which is how the game has them: here they stand alone.
    noise = re.sub(r"\b(Hash|Value|Rough)\(", r"Noise\1(", noise.replace("struct FDistrictNoise {", "").replace("};\nFDistrictNoise Noise;", ""))
    codes = {}
    for m in re.finditer(r"const TCHAR\* const (DistrictArt\w+Code) = TEXT\((.*?)\);\n\n", cpp, re.S):
        codes[m.group(1)] = re.sub(r"\bNoise\.", "Noise", text(m.group(2)))
    bad = 0
    found = list(re.finditer(r"FDistrictArtCode Code\(Material, TEXT\(\"([^\"]+)\"\), (\w+), .*?\);(.*?)Code\.Finish\(\);", cpp, re.S))
    for m in found:
        name, code, body = m.groups()
        args = ["FMaterialPixelParameters Parameters"]
        body = body.replace("Code.Night();", 'Code.Scalar(TEXT("Night"), 1.0f);')
        for kind, what, rest in re.findall(r"Code\.(Add|Scalar|Vector|Data|Texture|Output)\((?:TEXT\(\"(\w+)\"\)|\*FString::Printf\(TEXT\(\"Paint%d\"\), I\)), ?(.*?)\);", body):
            if kind == "Vector" and not what:
                args += ["float3 Paint%d" % i for i in range(10)]
            elif kind == "Texture":
                args += ["Texture2D %s, SamplerState %sSampler" % (what, what)]
            elif kind == "Output":
                args.append("inout %s %s" % (SIZES[rest.strip()], what))
            else:
                args.append("%s %s" % ("float3" if kind == "Vector" else TYPES[what] if kind == "Add" else "float", what))
        if "{A0, A1" in codes[code]:   # the bites are named in a loop
            args += ["float3 %s%d" % (k, i) for k in "AS" for i in range(6)]
        # The main function calls it, so that nothing is thrown away unread.
        names = [a.split()[-1] for a in ", ".join(args).split(", ")]
        kinds = [a.split()[-2] for a in ", ".join(args).split(", ")]
        decl = "".join("%s g%s;\n" % (k, n) if k in ("Texture2D", "SamplerState") else "static %s g%s;\n" % (k, n) for k, n in zip(kinds, names))
        src = HEAD + noise + "float3 Node(%s) {\n%s\n}\n%sfloat4 main(float4 at : SV_Position) : SV_Target { return float4(Node(%s), 1); }\n" % (
            ", ".join(args), codes[code], decl, ", ".join("g" + n for n in names))
        with tempfile.NamedTemporaryFile("w", suffix=".frag", delete=False) as f:
            f.write(src)
        run = subprocess.run(["glslangValidator", "-D", "-V", "-S", "frag", "-e", "main", "--auto-map-bindings", "--auto-map-locations", "-o", os.devnull, f.name], capture_output=True, text=True)
        errors = [line for line in run.stdout.splitlines() if "ERROR" in line]
        if run.returncode and not errors:
            errors = ["no reason given, code %d %s" % (run.returncode, run.stderr[-200:])]
        print("%s: %s" % (name, "ok" if run.returncode == 0 else "does not compile"))
        for line in errors[:4]:
            at = re.search(r":(\d+):", line)
            print("   ", line, "\n       ", src.splitlines()[int(at.group(1)) - 1][:200] if at else "")
        bad += run.returncode != 0
        os.unlink(f.name)
    sys.exit(1 if bad else 0)


if __name__ == "__main__":
    main()
