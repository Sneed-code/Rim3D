#pragma once

#include "ColonySim/ClothMotion.h"

#include <cstdio>
#include <string>

// The constants and tables ClothShader.hlsl needs round it, written out of the cloth rules: by UClothArtCommandlet for the
// materials, and by nothing else; Tests/ClothTests.cpp gives the same numbers in its own way and checks these.
namespace colony::cloth {

// Room in the live picture. Its first row says what is in the slots, two points each: place and share, then size.
constexpr int kLiveSlots = 24;
constexpr int kLiveTop = 1;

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

}  // namespace colony::cloth
