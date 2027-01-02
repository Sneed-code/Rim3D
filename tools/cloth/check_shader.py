"""Compiles the cloth materials' nodes the way Unreal wraps them, without Unreal (docs/design/cloth.md).

    python3 tools/cloth/check_shader.py <the cloth tool> <dxc>

dxc is Microsoft's shader compiler, the one Unreal uses: a release of github.com/microsoft/DirectXShaderCompiler."""
import os
import subprocess
import sys
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
PIXEL = os.path.join(HERE, "../../game/Plugins/ColonySim/Source/ColonySim/Public/ColonySim/ClothPixel.hlsl")
PLACE = "float2 C1, float2 C2, float2 C3, float3 P"
VERTEX_INPUTS = PLACE + """, float3 Pivot, float3 AxisX, float3 AxisY, float3 AxisZ, float4 WindA, float4 WindB, float Wet, float4 Map,
 Texture2D Cover, SamplerState CoverSampler, float4 Go, float Past, Texture2D Film, SamplerState FilmSampler, Texture2D Near, SamplerState NearSampler, inout float3 Turn"""
PIXEL_INPUTS = PLACE + ", float3 Base, float3 Nrm, float3 Turn, Texture2D Crease, SamplerState CreaseSampler, inout float3 OutNormal"
COMMON = """
#define Texture2DSampleLevel(t, s, uv, l) t.SampleLevel(s, uv, l)
struct FMaterialParameters { float3x3 TangentToWorld; float TwoSidedSign; };
cbuffer All { float4 A, B, M, G; float4 X, Y, Z, V; };
Texture2D Film, Cover, Near, Crease; SamplerState S;
"""


def compile_text(dxc, name, kind, text, card=False):
    """card: as in Lumen's card capture, where the cloth's sum must be left out (it crashed the graphics card there, 2027-01-02)."""
    with tempfile.TemporaryDirectory() as folder:
        path = os.path.join(folder, name + ".hlsl")
        with open(path, "w") as f:
            f.write(text)
        out = path + ".txt"
        run = subprocess.run([dxc, "-T", kind, "-E", "main", "-HV", "2021", "-Wno-conversion", *(["-D", "LUMEN_CARD_CAPTURE=1"] if card else []), "-Fc", out, path], capture_output=True, text=True)
        if run.returncode:
            print(name, "FAILED\n" + run.stderr[:4000])
            return False
        code = open(out).read()
        read = code.count("dx.op.sample") + code.count("dx.op.textureLoad")
        print("%s: fine; %d picture samples and %d loads, %d lines" % (name, code.count("dx.op.sample"), code.count("dx.op.textureLoad"), code.count("\n")))
        if card and read:
            print(name, "FAILED: reads pictures in Lumen's card capture")
            return False
        return True


def main():
    tool, dxc = sys.argv[1:3]
    with tempfile.TemporaryDirectory() as folder:
        path = os.path.join(folder, "v.hlsl")
        subprocess.run([tool, "--shader", path], check=True)
        vertex = open(path).read()
        worn = open(path + ".worn").read()
        damage = open(path + ".damage").read()
        wrinkle = open(path + ".wrinkle").read()
    points = (COMMON + "float3 Node(" + VERTEX_INPUTS + ")\n{\n" + vertex + """
}
void main(float2 C1 : TEXCOORD1, float2 C2 : TEXCOORD2, float2 C3 : TEXCOORD3, float3 P : POSITION, out float4 Out : SV_Position, out float3 Turn : TEXCOORD0)
{
    float3 T = 0;
    Out = float4(Node(C1, C2, C3, P, V.xyz, X.xyz, Y.xyz, Z.xyz, A, B, V.w, M, Cover, S, G, X.w, Film, S, Near, S, T), 1);
    Turn = T;
}
""")
    good = compile_text(dxc, "points", "vs_6_6", points)
    good &= compile_text(dxc, "points in Lumen's photographs", "vs_6_6", points, True)
    good &= compile_text(dxc, "points of what is worn", "vs_6_6", COMMON + "float3 Node(float Slot, float3 Rest, float Past, Texture2D Near, SamplerState NearSampler, inout float3 Turn)\n{\n" + worn + """
}
void main(float3 P : POSITION, out float4 Out : SV_Position, out float3 Turn : TEXCOORD0)
{
    float3 T = 0;
    Out = float4(Node(X.w, P, Y.w, Near, S, T), 1);
    Turn = T;
}
""")
    good &= compile_text(dxc, "holes and frays of what is worn", "ps_6_6", COMMON + "float4 Node(float Slot, float3 Rest, float3 Base, float Rough, float Tear, Texture2D Marks, SamplerState MarksSampler)\n{\n" + damage + """
}
void main(float3 P : POSITION, out float4 C : SV_Target0) { C = Node(X.w, P, A.xyz, B.x, B.y, Near, S); }
""")
    good &= compile_text(dxc, "wrinkles of what is worn", "ps_6_6", COMMON + "float3 Node(FMaterialParameters Parameters, float Slot, float3 Rest, float3 P, float3 Nrm, float3 Turn, Texture2D Near, SamplerState NearSampler, inout float Shade)\n{\n" + wrinkle + """
}
void main(float3 P : POSITION, float3 Rest : TEXCOORD0, float3 Turn : TEXCOORD1, out float4 C : SV_Target0)
{
    FMaterialParameters Parameters;
    Parameters.TangentToWorld = float3x3(X.xyz, Y.xyz, Z.xyz);
    Parameters.TwoSidedSign = X.w;
    float Shade = 1;
    C.xyz = Node(Parameters, X.w, Rest, P, A.xyz, Turn, Near, S, Shade);
    C.w = Shade;
}
""")
    pixel = open(PIXEL).read()
    for world in (0, 1):
        surface = (COMMON + "#define CLOTH_WORLD %d\n" % world +
            "float3 Node(FMaterialParameters Parameters, " + PIXEL_INPUTS + ")\n{\n" + pixel + """
}
void main(float2 C1 : TEXCOORD1, float2 C2 : TEXCOORD2, float2 C3 : TEXCOORD3, float3 P : POSITION, float3 Turn : TEXCOORD0, out float4 C : SV_Target0, out float4 N : SV_Target1)
{
    FMaterialParameters Parameters;
    Parameters.TangentToWorld = float3x3(X.xyz, Y.xyz, Z.xyz);
    Parameters.TwoSidedSign = X.w;
    float3 Out = 0;
    C = float4(Node(Parameters, C1, C2, C3, P, A.xyz, B.xyz, Turn, Crease, S, Out), 1);
    N = float4(Out, 1);
}
""")
        name = "surface, normals in " + ("the world" if world else "the tangent")
        good &= compile_text(dxc, name, "ps_6_6", surface)
        good &= compile_text(dxc, name + ", in Lumen's photographs", "ps_6_6", surface, True)
    sys.exit(0 if good else 1)


main()
