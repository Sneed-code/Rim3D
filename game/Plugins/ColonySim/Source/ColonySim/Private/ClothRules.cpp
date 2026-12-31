#include "ColonySim/ClothMotion.h"

#include "ProcgenJson.h"

#include <cstring>

namespace colony::cloth {

namespace {

using ClothJson = nlohmann::json;

float clothNumber(const ClothJson& at, const char* name, float otherwise) {
    const auto it = at.find(name);
    return it != at.end() && it->is_number() ? it->get<float>() : otherwise;
}
bool clothYes(const ClothJson& at, const char* name, bool otherwise) {
    const auto it = at.find(name);
    return it != at.end() && it->is_boolean() ? it->get<bool>() : otherwise;
}
std::string clothText(const ClothJson& at, const char* name) {
    const auto it = at.find(name);
    return it != at.end() && it->is_string() ? it->get<std::string>() : std::string();
}

template <typename T, size_t N>
bool clothPick(const std::string& text, const char* const (&names)[N], T& out) {
    for (size_t n = 0; n < N; ++n) {
        if (text == names[n]) {
            out = static_cast<T>(n);
            return true;
        }
    }
    return false;
}

const ClothJson& clothList(const ClothJson& at, const char* name) {
    static const ClothJson none = ClothJson::array();
    const auto it = at.find(name);
    return it != at.end() && it->is_array() ? *it : none;
}

}  // namespace

bool readRules(const std::string& json, Rules& out, std::string& error) {
    out = {};
    const ClothJson root = procgen::parseDef(json, "ClothRules");
    if (!root.is_object()) {
        error = "no ClothRules";
        return false;
    }
    for (const ClothJson& one : clothList(root, "fabrics")) {
        Fabric f;
        f.name = clothText(one, "name");
        f.weight = clothNumber(one, "weight", f.weight);
        f.bend = clothNumber(one, "bend", f.bend);
        f.shear = clothNumber(one, "shear", f.shear);
        f.stretch = clothNumber(one, "stretch", f.stretch);
        f.air = clothNumber(one, "air", f.air);
        f.soak = clothNumber(one, "soak", f.soak);
        f.crease = clothNumber(one, "crease", f.crease);
        f.tear = clothNumber(one, "tear", f.tear);
        f.thickness = clothNumber(one, "thickness", f.thickness);
        if (f.name.empty() || f.weight <= 0.0f || f.bend <= 0.0f || f.shear <= 0.0f || f.stretch <= 0.0f) {
            error = "fabric '" + f.name + "' needs a name and weight, bend, shear and stretch above 0";
            return false;
        }
        out.fabrics.push_back(f);
    }
    for (const ClothJson& one : clothList(root, "hangs")) {
        Hang h;
        h.name = clothText(one, "name");
        h.fabric = clothText(one, "fabric");
        h.width = clothNumber(one, "width", 0.0f);
        h.height = clothNumber(one, "height", 0.0f);
        h.drop = clothNumber(one, "drop", 0.0f);
        h.slack = clothNumber(one, "slack", 0.0f);
        h.gather = clothNumber(one, "gather", 1.0f);
        h.sag = clothNumber(one, "sag", 0.0f);
        h.rod = clothNumber(one, "rod", 0.0f);
        h.valance = clothNumber(one, "valance", 0.0f);
        h.wall = clothNumber(one, "wall", -1.0f);
        h.tie = clothNumber(one, "tie", 0.0f);
        h.swivel = clothYes(one, "swivel", false);
        h.mirror = clothYes(one, "mirror", true);
        h.bulky = clothYes(one, "bulky", false);
        if (h.name.empty() || h.width <= 0.0f || h.height <= 0.0f || !out.fabric(h.fabric) || out.hang(h.name) >= 0) {
            error = "hang '" + h.name + "' needs a name of its own, a known fabric and a size";
            return false;
        }
        if (!clothPick(clothText(one, "lie"), {"Down", "Out", "Over"}, h.lie)) {
            error = "hang '" + h.name + "': lie is Down, Out or Over";
            return false;
        }
        for (const ClothJson& at : clothList(one, "holds")) {
            Hold hold;
            if (!clothPick(clothText(at, "side"), {"Top", "Bottom", "Left", "Right", "Line"}, hold.side)) {
                error = "hang '" + h.name + "': a hold's side is Top, Bottom, Left, Right or Line";
                return false;
            }
            hold.from = clothNumber(at, "from", 0.0f);
            hold.to = clothNumber(at, "to", 1.0f);
            hold.every = clothNumber(at, "every", 0.0f);
            hold.at = clothNumber(at, "at", 0.5f);
            h.holds.push_back(hold);
        }
        for (const ClothJson& at : clothList(one, "rips")) {
            Rip rip;
            rip.down = clothYes(at, "down", true);
            rip.at = clothNumber(at, "at", 0.5f);
            rip.from = clothNumber(at, "from", 0.0f);
            rip.to = clothNumber(at, "to", 0.2f);
            h.rips.push_back(rip);
        }
        for (const ClothJson& at : clothList(one, "boxes")) {
            if (at.is_array() && at.size() == 3 && at[0].is_number() && at[1].is_number() && at[2].is_number()) {
                h.boxes.push_back({at[0].get<float>(), at[1].get<float>(), at[2].get<float>()});
            }
        }
        if (h.holds.empty() && h.lie != Lie::Over) {
            error = "hang '" + h.name + "' is held by nothing";
            return false;
        }
        out.hangs.push_back(h);
    }
    if (out.hangs.empty()) {
        error = "no hangs";
        return false;
    }
    return true;
}

bool readMotionShape(const std::string& json, MotionShape& out) {
    const ClothJson root = procgen::parseDef(json, "ClothRules");
    const auto it = root.is_object() ? root.find("motion") : root.end();
    if (!root.is_object() || it == root.end() || !it->is_object()) {
        return false;
    }
    MotionShape shape;
    shape.cols = static_cast<int>(clothNumber(*it, "cols", 0.0f));
    shape.rows = static_cast<int>(clothNumber(*it, "rows", 0.0f));
    shape.frames = static_cast<int>(clothNumber(*it, "frames", 0.0f));
    shape.period = clothNumber(*it, "period", 0.0f);
    shape.strengths.clear();
    for (const ClothJson& s : clothList(*it, "strengths")) {
        shape.strengths.push_back(s.is_number() ? s.get<float>() : 0.0f);
    }
    if (shape.cols < 4 || shape.rows < 4 || shape.frames < 8 || shape.period <= 0.0f || shape.strengths.size() < 2 || shape.strengths[0] <= 0.0f) {
        return false;
    }
    for (size_t n = 1; n < shape.strengths.size(); ++n) {
        if (shape.strengths[n] <= shape.strengths[n - 1]) {
            return false;
        }
    }
    out = shape;
    return true;
}

}  // namespace colony::cloth
