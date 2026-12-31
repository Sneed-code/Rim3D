// data/city/breaking.json: what every kind of piece of the city is made of, and how much it bears.
#include <algorithm>
#include <string>

#include <nlohmann/json.hpp>

#include "ColonySim/CityBreak.h"

namespace colony::district {

int BreakRules::kindOf(const std::string& piece) const {
    int best = -1;
    std::size_t longest = 0;
    for (std::size_t k = 0; k < kinds.size(); ++k) {
        for (const std::string& start : kinds[k].match) {
            if (start.size() > longest && piece.compare(0, start.size(), start) == 0) {
                longest = start.size();
                best = static_cast<int>(k);
            }
        }
    }
    return best;
}

bool readBreaking(const std::string& text, BreakRules& rules, std::string& error) {
    const nlohmann::json j = nlohmann::json::parse(text, nullptr, false);
    if (!j.is_object() || !j.contains("kinds") || !j["kinds"].is_object() || !j.contains("made") || !j["made"].is_object() || !j.contains("numbers") || !j["numbers"].is_object()) {
        error = "data/city/breaking.json is damaged";
        return false;
    }
    const nlohmann::json& n = j["numbers"];
    const auto num = [&](const char* name, double& into) { into = n.contains(name) && n[name].is_number() ? n[name].get<double>() : into; };
    const auto numF = [&](const char* name, float& into) { into = n.contains(name) && n[name].is_number() ? n[name].get<float>() : into; };
    const auto numI = [&](const char* name, int& into) { into = n.contains(name) && n[name].is_number() ? static_cast<int>(n[name].get<double>()) : into; };
    numF("pane", rules.pane);
    numF("wallHole", rules.wallHole);
    numF("wallGone", rules.wallGone);
    numF("frame", rules.frame);
    num("holeLeastM", rules.holeLeast);
    num("holeMostM", rules.holeMost);
    num("cellM", rules.cell);
    num("wideCellM", rules.wideCell);
    num("wideStoreyM", rules.wideStorey);
    num("roomDeepM", rules.roomDeep);
    num("standShare", rules.standShare);
    numI("overhangStoreys", rules.overhang);
    numI("crushStoreys", rules.crush);
    num("creakSeconds", rules.creak);
    rules.keep.clear();
    if (const auto keep = n.find("standing"); keep != n.end() && keep->is_array()) {
        for (const auto& name : *keep) {
            if (name.is_string()) {
                rules.keep.push_back(name.get<std::string>());
            }
        }
    }
    num("pileShare", rules.pileShare);
    num("pileMostM", rules.pileMost);
    num("glassBlastReach", rules.glassReach);
    num("mendSmallDays", rules.mendSmall);
    num("mendWallDays", rules.mendWall);
    num("mendHouseDays", rules.mendHouse);
    rules.made.clear();
    for (const auto& [name, row] : j["made"].items()) {
        BreakMade m;
        m.chunk = row.value("chunk", std::string());
        m.dust = row.value("dust", 0.0f);
        m.bearsPa = row.value("bearsPa", m.bearsPa);
        m.sound = row.value("sound", std::string());
        rules.made[name] = std::move(m);
    }
    const struct {
        const char* name;
        BreakAct act;
    } acts[] = {{"none", BreakAct::None}, {"core", BreakAct::Core}, {"wall", BreakAct::Wall}, {"whole", BreakAct::Whole},
                {"holes", BreakAct::Holes}, {"part", BreakAct::Part}, {"topple", BreakAct::Topple}};
    rules.kinds.clear();
    for (const auto& [name, row] : j["kinds"].items()) {
        BreakKind k;
        k.name = name;
        const std::string act = row.value("act", std::string());
        const auto found = std::find_if(std::begin(acts), std::end(acts), [&](const auto& a) { return act == a.name; });
        if (found == std::end(acts) || !row.contains("match") || !row["match"].is_array()) {
            error = "data/city/breaking.json: kind " + name + " says neither what it does nor what belongs to it";
            return false;
        }
        k.act = found->act;
        for (const nlohmann::json& m : row["match"]) {
            k.match.push_back(m.get<std::string>());
        }
        k.made = row.value("made", std::string());
        if (k.act != BreakAct::None && rules.made.count(k.made) == 0) {
            error = "data/city/breaking.json: kind " + name + " is made of nothing known";
            return false;
        }
        k.hp = row.value("hp", 0.0f);
        k.glass = row.value("glass", 0.0f);
        k.tough = row.value("tough", 1.0f);
        k.house = row.value("house", false);
        k.lamp = row.value("lamp", false);
        k.thin = row.value("thin", false);
        k.stretch = row.value("stretch", std::string());
        if (row.contains("size") && row["size"].is_array() && row["size"].size() == 3) {
            for (std::size_t i = 0; i < 3; ++i) {
                k.size[i] = row["size"][i].get<double>();
            }
        }
        rules.kinds.push_back(std::move(k));
    }
    return !rules.kinds.empty();
}

}  // namespace colony::district
