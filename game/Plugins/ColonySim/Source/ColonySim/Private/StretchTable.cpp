#include "ColonySim/StretchTable.h"

#include <cstddef>

namespace colony::stretch {

std::array<float, static_cast<std::size_t>(kTexels) * 4> texels(const Tube& tube, const Path& path, const Way& way, const Skin& skin, const Frame& frame) {
    std::array<float, static_cast<std::size_t>(kTexels) * 4> out{};
    const auto put = [&out](int at, float x, float y, float z, float w) {
        const std::size_t i = static_cast<std::size_t>(at) * 4;
        out[i] = x, out[i + 1] = y, out[i + 2] = z, out[i + 3] = w;
    };
    const Patch& patch = way.patch;
    put(0, frame.middle.x, frame.middle.y, frame.middle.z, frame.size);
    put(1, patch.middle.x, -patch.middle.y, patch.middle.z, way.length);
    put(2, patch.half.x, patch.half.y, patch.half.z, skin.keep);
    put(3, patch.fade.x, patch.fade.y, patch.fade.z, 0.0f);
    put(4, frame.back[0], frame.back[1], frame.back[2], frame.back[3]);
    const float share = path.length() / static_cast<float>(kNodes - 1);
    for (int i = 0; i < kNodes; ++i) {
        const float s = way.length * static_cast<float>(i) / static_cast<float>(kNodes - 1);
        put(kHeads + i, tube.swell(s), tube.slip(s), path.givesAt(share * static_cast<float>(i)), 0.0f);
    }
    for (std::size_t k = 0; k < path.points.size() && k <= static_cast<std::size_t>(kPieces); ++k) {
        const V3& p = path.points[k];
        put(kHeads + kNodes + static_cast<int>(k), p.x, p.y, p.z, path.along[k]);
    }
    return out;
}

std::string pointCode(const std::string& shader) {
    std::string out = "#undef STRETCH_NODES\n#undef STRETCH_PIECES\n#define STRETCH_NODES " + std::to_string(kNodes) + "\n#define STRETCH_PIECES " + std::to_string(kPieces) + "\n";
    out += "Turn = float3(0.0f, 0.0f, 0.0f);\n"
           "if (Row < 0.5f)\n{\n\treturn float3(0.0f, 0.0f, 0.0f);\n}\n";
    // Only a struct may hold functions inside a material's node, and what they return must stand before it.
    const std::size_t from = shader.find("struct FStretchSkin"), to = from == std::string::npos ? from : shader.find("};", from);
    const std::size_t pixels = shader.find("// ---- Pixels ----");   // they read the slope from pixel to pixel, which points can't
    if (to == std::string::npos || pixels == std::string::npos) {
        return {};
    }
    out += shader.substr(from, to + 2 - from) + "\nstruct FStretchSums\n{\nTexture2D Tab;\nint Line;\n";
    out += "float4 StretchNode(int i) { return Tab.Load(int3(" + std::to_string(kHeads) + " + i, Line, 0)); }\n";
    out += "float4 StretchPath(int i) { return Tab.Load(int3(" + std::to_string(kHeads + kNodes) + " + i, Line, 0)); }\n";
    // How much of the body gives at a place on the body at rest (Patch::at).
    out += "float StretchGives(float3 rest)\n{\n"
           "\tfloat3 m = Tab.Load(int3(1, Line, 0)).xyz;\n\tfloat3 h = Tab.Load(int3(2, Line, 0)).xyz;\n\tfloat3 f = Tab.Load(int3(3, Line, 0)).xyz;\n"
           "\tfloat3 t = saturate((abs(rest - m) - h) / max(f, 0.0001f));\n\tt = 1.0f - t * t * (3.0f - 2.0f * t);\n\treturn t.x * t.y * t.z;\n}\n";
    out += shader.substr(to + 2, pixels - to - 2) + "\n};\n";
    out += "FStretchSums S;\nS.Tab = Tab;\nS.Line = int(Row + 0.5f) - 1;\n"
           "float4 where = Tab.Load(int3(0, S.Line, 0));\n"
           "float size = 100.0f * max(where.w, 0.01f);\n"
           "float3 rest = Rest * 0.01f;\n"
           "float soft = S.StretchGives(rest);\n"
           "if (soft <= 0.0f)\n{\n\treturn float3(0.0f, 0.0f, 0.0f);\n}\n"
           "FStretchSkin skin;\nskin.Length = Tab.Load(int3(1, S.Line, 0)).w;\nskin.Keep = Tab.Load(int3(2, S.Line, 0)).w;\nskin.Most = 1.0f;\n"
           "float3 at = (P - where.xyz) / size;\n"
           "float3 now = S.StretchMove(at, soft, skin);\n"
           // The new normal: where two points beside it on the skin go.
           "float4 q = Tab.Load(int3(4, S.Line, 0));\n"
           "float3 n = normalize(N);\n"
           "float3 u = normalize(cross(n, abs(n.z) < 0.9f ? float3(0.0f, 0.0f, 1.0f) : float3(1.0f, 0.0f, 0.0f)));\n"
           "float3 v = cross(n, u);\n"
           "float3 ru = u + 2.0f * cross(q.xyz, cross(q.xyz, u) + q.w * u);\n"
           "float3 rv = v + 2.0f * cross(q.xyz, cross(q.xyz, v) + q.w * v);\n"
           "float3 a = S.StretchMove(at + u * 0.004f, S.StretchGives(rest + ru * 0.004f), skin) - now;\n"
           "float3 b = S.StretchMove(at + v * 0.004f, S.StretchGives(rest + rv * 0.004f), skin) - now;\n"
           "Turn = normalize(cross(a, b)) - n;\n"
           "return (now - at) * size;\n";
    return out;
}

}  // namespace colony::stretch
