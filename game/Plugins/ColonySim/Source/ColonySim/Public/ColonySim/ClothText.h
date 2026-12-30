#pragma once

#include "ColonySim/ClothMotion.h"

#include <cstdio>
#include <string>

// The constants and tables ClothShader.hlsl needs round it, written out of the cloth rules: by UClothArtCommandlet for the
// materials, and by nothing else; Tests/ClothTests.cpp gives the same numbers in its own way and checks these.
namespace colony::cloth {

// Room in the live picture. Its first two rows say what is in the slots, a point each: place (cm) and share, then size. Under them
// each slot has the motion's rows; the left half is now, the right half a frame ago (what moved, for the picture's own smoothing).
// The first few slots are for what people wear (ClothWorn.hlsl), the rest for what hangs.
constexpr int kLiveSlots = 24;
constexpr int kWornSlots = 6;
constexpr int kLiveTop = 2;

inline std::string shaderNumber(float value) {
    char text[32];
    std::snprintf(text, sizeof(text), "%.6ff", static_cast<double>(value));
    return text;
}

inline int hangKind(const Hang& hang) {
    return (hang.swivel ? 1 : 0) + (hang.mirror ? 2 : 0) + (hang.lie == Lie::Out ? 4 : 0) + (hang.lie == Lie::Over ? 8 : 0);
}

inline std::string shaderDefines(const MotionShape& shape) {
    std::string out;
    const auto add = [&out](const std::string& name, const std::string& value) { out += "#define " + name + " " + value + "\n"; };
    add("CLOTH_COLS", shaderNumber(static_cast<float>(shape.cols)));
    add("CLOTH_ROWS", shaderNumber(static_cast<float>(shape.rows)));
    add("CLOTH_FRAMES", shaderNumber(static_cast<float>(shape.frames)));
    add("CLOTH_PERIOD", shaderNumber(shape.period));
    add("CLOTH_LIVE_TOP", std::to_string(kLiveTop));
    for (size_t level = 0; level < 4; ++level) {
        add("CLOTH_STRONG" + std::to_string(level), shaderNumber(level < shape.strengths.size() ? shape.strengths[level] : 1.0f));
    }
    return out;
}

// ClothHang and ClothDrop: functions that pick by number, as a table inside a struct is not allowed everywhere.
inline std::string shaderTables(const Rules& rules) {
    std::string hangs = "float4 ClothHang(int i)\n{\n";
    std::string drops = "float2 ClothDrop(int i)\n{\n";
    for (size_t i = 0; i < rules.hangs.size(); ++i) {
        const Hang& hang = rules.hangs[i];
        const Fabric* fabric = rules.fabric(hang.fabric);
        const std::string pick = "\tif (i == " + std::to_string(i) + ") { return ";
        hangs += pick + "float4(" + shaderNumber(hang.width) + ", " + shaderNumber(hang.height) + ", " + shaderNumber(static_cast<float>(hangKind(hang))) + ", " +
                 shaderNumber(fabric ? fabric->soak : 0.0f) + "); }\n";
        if (hang.lie == Lie::Out) {
            drops += pick + "float2(" + shaderNumber(hang.drop) + ", " + shaderNumber(hang.valance) + "); }\n";
        }
    }
    return hangs + "\treturn float4(1.0f, 1.0f, 0.0f, 0.0f);\n}\n" + drops + "\treturn float2(0.0f, 0.0f);\n}\n";
}

// The whole text of the materials' point node: `shader` is ClothShader.hlsl, `body` ClothVertex.hlsl.
inline std::string vertexCode(const Rules& rules, const MotionShape& shape, const std::string& shader, const std::string& body) {
    const float wide = static_cast<float>((shape.frames + 1) * shape.cols), high = static_cast<float>(static_cast<int>(rules.hangs.size() * 4) * shape.rows);
    std::string out = shaderDefines(shape);
    out += "#undef CLOTH_PART\n#define CLOTH_PART 1\n" + shader + "\n#undef CLOTH_PART\n#define CLOTH_PART 2\n";
    out += "struct FClothSums\n{\nTexture2D Film;\nSamplerState FilmSampler;\nTexture2D Near;\nint Back;\n";
    out += "float3 ClothRow(float a, float b, float c) { return float3(a, b, c); }\n";
    out += "float3 ClothFilm(float x, float y) { return Film.SampleLevel(FilmSampler, float2((x + 0.5f) / " + shaderNumber(wide) + ", (y + 0.5f) / " + shaderNumber(high) + "), 0.0f).xyz; }\n";
    out += "float3 ClothNear(int x, int y) { return Near.Load(int3(x + Back, y, 0)).xyz; }\n";
    out += shaderTables(rules) + shader + "\n};\n" + body;
    return out;
}

// And of the garments' point node: `body` is ClothWorn.hlsl.
inline std::string wornCode(const MotionShape& shape, const std::string& body) { return shaderDefines(shape) + body; }

}  // namespace colony::cloth
