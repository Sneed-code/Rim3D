#pragma once

#include "ColonySim/ClothMotion.h"
#include "ColonySim/ClothWorn.h"

#include <cstdio>
#include <string>

// The constants and tables ClothShader.hlsl needs round it, written out of the cloth rules: by UClothArtCommandlet for the
// materials, and by nothing else; Tests/ClothTests.cpp gives the same numbers in its own way and checks these.
namespace colony::cloth {

// Room in the live picture. Its first rows say what is in the slots, a point each: what hangs has place (cm) and share, then size; what is
// worn has its shell (ClothWorn.hlsl). Under them each slot has the motion's rows; the left third is now, the middle one a frame ago
// (what moved, for the picture's own smoothing), the last how far worn cloth is pushed together (its wrinkles). The first slots are for what people wear, up to five a garment, the rest for what hangs.
constexpr int kLiveSides = 3;
constexpr int kLiveSlots = 58;  // at most the picture's width, kLiveSides x the motion's columns
constexpr int kWornSlots = 40;  // below 63: a garment's number holds its row of marks too, in 64s
constexpr int kLiveTop = 4;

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

// And of their wrinkle node, which gives the surface's direction: `damage` is ClothDamage.hlsl (its dice), `folds` ClothFolds.hlsl, `body`
// ClothWrinkle.hlsl. Inputs: Slot, Rest (cm), Near, P the world's place (cm), Nrm the normal in the tangent's space, Turn as the points gave it.
inline std::string wrinkleCode(const MotionShape& shape, const std::string& damage, const std::string& folds, const std::string& body) {
    const size_t from = damage.find("float DmgFrac"), to = damage.find("float DmgNoise");
    return shaderDefines(shape) + "struct FClothFolds\n{\n" + damage.substr(from, to - from) + folds + "\n};\n" + body;
}

// And of their surface node, which gives the colour and roughness with what tore and wore them: `shader` is ClothDamage.hlsl. Inputs: Slot as
// ClothWorn.hlsl has it; Rest the point unworn (cm); Base and Rough what it was; Tear its stuff (goreshape::TearKind); Marks T_ClothMarks.
inline std::string damageCode(const std::string& shader) {
    std::string out = "#undef CLOTH_MARKS\n#define CLOTH_MARKS " + std::to_string(kDamageMarks) + "\n";
    // Only a struct may hold functions inside a material's node, and what they return must stand before it.
    const size_t from = shader.find("struct FClothDamage"), to = shader.find("};", from) + 2;
    out += shader.substr(from, to - from) + "\nstruct FClothTears\n{\nTexture2D Marks;\n";
    out += "float3 DamageRow(float a, float b, float c) { return float3(a, b, c); }\n";
    out += "float4 DamageMark(int row, int n) { return Marks.Load(int3(n, row, 0)); }\n" + shader.substr(to) + "\n};\n";
    out += "int row = int(Slot + 0.5f) / 64 - 1;\n"
           "if (row < 0)\n{\n\treturn float4(Base, Rough);\n}\n"
           "FClothTears Tears;\nTears.Marks = Marks;\n"
           "FClothDamage Damage = Tears.ClothDamageAt(row, Rest * 0.01f, Base, max(Tear, 1.0f) - 1.0f, length(fwidth(Rest)) * 0.007f);\n"
           "return float4(Damage.Colour, saturate(Rough + Damage.Rough));\n";
    return out;
}

}  // namespace colony::cloth
