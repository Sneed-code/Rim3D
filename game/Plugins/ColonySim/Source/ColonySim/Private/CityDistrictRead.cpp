// Reads what the city generator and the highways module wrote into the input of the district rules.
#include <algorithm>
#include <cmath>
#include <numbers>
#include <string>
#include <vector>

#include <nlohmann/json.hpp>

#include "ColonySim/CityDistrict.h"
#include "ColonySim/Random.h"

namespace colony::district {

namespace {

std::vector<Vec2> readPoints(const nlohmann::json& j) {
    std::vector<Vec2> out;
    for (const nlohmann::json& p : j) {
        if (p.is_array() && p.size() >= 2) {
            out.push_back({p[0].get<double>(), p[1].get<double>()});
        }
    }
    return out;
}

}  // namespace

bool readLayoutTile(const std::string& text, Input& in) {
    const nlohmann::json t = nlohmann::json::parse(text, nullptr, false);
    if (!t.is_object() || !t.contains("streets") || !t.contains("plots")) {
        return false;
    }
    for (const auto& [id, s] : t["streets"].items()) {
        Street street;
        street.id = id;
        street.kind = s.value("kind", "Lane");
        street.district = s.value("district", "HA");
        street.width = s.value("width", 8.0);
        if (s.contains("points")) {
            street.points = readPoints(s["points"]);
        }
        if (street.points.size() >= 2) {
            in.streets.push_back(street);
        }
    }
    for (const auto& [id, p] : t["plots"].items()) {
        Plot q;
        q.id = id;
        q.type = p.value("type", "");
        q.x = p.value("x", 0.0);
        q.y = p.value("y", 0.0);
        q.w = p.value("w", 0.0);
        q.d = p.value("d", 0.0);
        q.yaw = p.value("yaw", 0.0);
        q.storeys = p.value("storeys", 0);
        q.access = p.value("access", "");
        if (p.contains("arcade") && p["arcade"].is_object()) {
            q.freeWidth = p["arcade"].value("freeWidth", 0.0);
        }
        in.plots.push_back(q);
    }
    if (t.contains("terrain") && t["terrain"].contains("water")) {
        for (const nlohmann::json& w : t["terrain"]["water"]) {
            in.water.push_back(readPoints(w));
        }
    }
    if (t.contains("venues") && t["venues"].is_array()) {
        for (const nlohmann::json& v : t["venues"]) {
            in.venues.push_back({v.value("id", ""), v.value("type", ""), v.value("x", 0.0), v.value("y", 0.0), v.value("yaw", 0.0)});
        }
    }
    return true;
}

bool readHighway(const std::string& text, Input& in) {
    const nlohmann::json j = nlohmann::json::parse(text, nullptr, false);
    if (!j.is_object() || !j.contains("pieces")) {
        return false;
    }
    for (const nlohmann::json& p : j["pieces"]) {
        const std::string mesh = p.value("meshId", "");
        const double x = p.value("x", 0.0);
        const double y = p.value("y", 0.0);
        if (mesh == "CT_X_Deck" || mesh == "CT_X_Joint" || mesh == "CT_X_Ramp") {
            in.decks.push_back({x, y, p.value("yawDeg", 0.0), p.value("lengthM", 8.0), p.value("widthM", 18.0), p.value("z", 0.0), p.value("routeId", ""),
                                mesh == "CT_X_Ramp"});
        } else if (mesh == "CT_X_MagTrack") {
            in.tracks.push_back({x, y, p.value("yawDeg", 0.0), p.value("lengthM", 8.0), p.value("widthM", 3.0), p.value("z", 0.0), p.value("routeId", ""), false});
        } else if (mesh == "CT_X_Pier" || mesh == "TC_Bent") {
            in.piers.push_back({x, y});
        }
    }
    return true;
}

namespace {

std::vector<Choice> readChoices(const nlohmann::json& j, const char* key) {
    std::vector<Choice> out;
    if (!j.contains(key)) {
        return out;
    }
    if (j[key].is_object()) {  // by weight
        for (const auto& [name, weight] : j[key].items()) {
            out.push_back({name, weight.is_number() ? weight.get<double>() : 1.0});
        }
    } else if (j[key].is_array()) {
        for (const nlohmann::json& name : j[key]) {
            out.push_back({name.is_string() ? name.get<std::string>() : std::string(), 1.0});
        }
    }
    return out;
}

std::vector<std::string> readNames(const nlohmann::json& j, const char* key) {
    std::vector<std::string> out;
    for (const Choice& c : readChoices(j, key)) {
        out.push_back(c.name);
    }
    return out;
}

BuildingRule readBuilding(const std::string& id, const nlohmann::json& j) {
    BuildingRule b;
    b.id = id;
    b.bay = std::max(1.0, j.value("bay", b.bay));
    b.storey = std::max(1.0, j.value("storey", b.storey));
    b.grow = j.value("grow", b.grow);
    b.roof = readChoices(j, "roof");
    b.roofGreen = readNames(j, "roofGreen");
    if (j.contains("finishes") && j["finishes"].is_array()) {
        for (const nlohmann::json& f : j["finishes"]) {
            b.finishes.push_back(f.is_number_integer() ? f.get<int>() : 0);
        }
    }
    if (j.contains("rings") && j["rings"].is_array()) {
        for (const nlohmann::json& r : j["rings"]) {
            BuildingRing g;
            g.high = std::max(1.0, r.value("high", g.high));
            if (r.contains("courses") && r["courses"].is_array() && r["courses"].size() >= 2) {
                g.least = r["courses"][0].get<int>();
                g.most = r["courses"][1].get<int>();
            } else if (r.value("fill", false)) {
                g.most = 0;
            }
            g.inset = r.value("inset", g.inset);
            g.side = r.value("side", g.side);
            g.cut = r.value("cut", g.cut);
            g.cutSteps = std::clamp(r.value("cutSteps", g.cutSteps), 1, 8);
            g.deep = r.value("deep", g.deep);
            g.faces = readChoices(r, "faces");
            g.corner = r.value("corner", std::string());
            g.rims = readChoices(r, "rims");
            b.rings.push_back(g);
        }
    }
    return b;
}

}  // namespace

bool readDistricts(const std::string& text, Rules& rules) {
    const nlohmann::json j = nlohmann::json::parse(text, nullptr, false);
    if (!j.is_object() || !j.contains("characters") || !j.contains("buildings")) {
        return false;
    }
    rules.buildings.clear();
    for (const auto& [id, b] : j["buildings"].items()) {
        rules.buildings[id] = readBuilding(id, b);
    }
    Character& c = rules.character;
    if (c.id.empty()) {
        return true;
    }
    if (!j["characters"].contains(c.id)) {
        return false;
    }
    const nlohmann::json& q = j["characters"][c.id];
    if (q.contains("plots")) {
        for (const auto& [type, building] : q["plots"].items()) {
            c.plots[type] = building.is_string() ? building.get<std::string>() : std::string();
        }
    }
    c.rows = readChoices(q, "rows");
    c.rowLeast = q.value("rowLeast", c.rowLeast);
    c.rowMost = std::max(c.rowLeast, q.value("rowMost", c.rowMost));
    c.rowDeep = q.value("rowDeep", c.rowDeep);
    c.pavement = q.value("pavement", c.pavement);
    c.alleyChance = q.value("alleyChance", c.alleyChance);
    c.street = q.value("street", c.street);
    c.trees = readNames(q, "trees");
    if (c.pavement > 0.0) {
        rules.pavement = c.pavement;
    }
    if (c.alleyChance >= 0.0) {
        rules.alleyChance = c.alleyChance;
    }
    const auto known = [&](const std::string& id) { return rules.buildings.count(id) > 0; };
    return std::all_of(c.rows.begin(), c.rows.end(), [&](const Choice& r) { return known(r.name); }) &&
           std::all_of(c.plots.begin(), c.plots.end(), [&](const auto& r) { return known(r.second) || r.second.rfind("ground:", 0) == 0; });
}

bool readScene(const std::string& text, Input& in, Rules& rules, std::uint64_t& seed) {
    if (!readLayoutTile(text, in) || !readHighway(text, in)) {
        return false;
    }
    const nlohmann::json j = nlohmann::json::parse(text, nullptr, false);
    if (!j.contains("focus") || !j["focus"].is_array() || j["focus"].size() < 2) {
        return false;
    }
    rules.focus = {j["focus"][0].get<double>(), j["focus"][1].get<double>()};
    rules.detailRadius = j.value("radius", rules.detailRadius);
    seed = j.value("seed", std::uint64_t{1});
    rules.character = Character{};
    rules.character.id = j.value("character", std::string());
    return true;
}

bool placeHighway(const std::string& text, std::uint64_t seed, Output& out) {
    const nlohmann::json j = nlohmann::json::parse(text, nullptr, false);
    if (!j.is_object() || !j.contains("pieces")) {
        return false;
    }
    std::vector<Vec2> rebuilt;
    if (const auto it = out.pieces.find("DX_RingPier"); it != out.pieces.end()) {
        for (const Instance& i : it->second) {
            rebuilt.push_back({i.x, i.y});
        }
    }
    Rng rng(seed);
    for (const nlohmann::json& p : j["pieces"]) {
        std::string mesh = p.value("meshId", "");
        const std::string route = p.value("routeId", "");
        if (mesh.empty() || std::find(out.closedRoutes.begin(), out.closedRoutes.end(), route) != out.closedRoutes.end()) {
            continue;
        }
        Instance i{};
        i.x = p.value("x", 0.0f);
        i.y = p.value("y", 0.0f);
        i.z = p.value("z", 0.0f);
        i.yaw = p.value("yawDeg", 0.0f);
        i.pitch = p.value("pitchDeg", 0.0f);
        i.roll = p.value("rollDeg", 0.0f);
        i.sx = 1.0f;
        i.sy = p.value("scaleY", 1.0f);
        i.sz = p.value("scaleZ", 1.0f);
        i.seed = std::fmod(static_cast<float>(p.value("index", 0)) * 0.377f, 1.0f);
        i.lit = 1.0f;
        const float length = p.value("lengthM", 8.0f);
        const float width = p.value("widthM", 18.0f);
        if (mesh == "TC_Bent" || mesh == "TC_Crosshead" || mesh == "CT_X_Pier" || mesh == "HW_PortalStraddle") {
            const bool gone = std::any_of(rebuilt.begin(), rebuilt.end(), [&](const Vec2& q) { return std::hypot(q.x - i.x, q.y - i.y) < 5.5; });
            if (gone) {
                continue;
            }
        }
        if (mesh == "RD_S_Barrier_Jersey" || mesh == "MsConcreteBarrier") {
            mesh = "DX_Barrier";
            i.sx = length;
        } else if (mesh == "HW_NoiseWallPanel") {
            i.sx = length / 4.0f;
        } else if (mesh.rfind("HW_", 0) == 0) {
            i.sx = length;
            i.sy = width;
            i.sz = p.value("heightM", 1.0f);
        }
        out.pieces[mesh].push_back(i);
        if (mesh != "CT_X_Deck" && mesh != "CT_X_Ramp") {
            continue;
        }
        if (mesh == "CT_X_Deck") {  // the traffic reads as streaks of light
            Instance trail = i;
            trail.pitch = trail.roll = 0.0f;
            trail.sx = length / 8.0f;
            trail.sy = trail.sz = 1.0f;
            out.pieces["DX_LightTrail"].push_back(trail);
        }
        const bool left = rng.below(2) == 0;
        const float aside = (left ? 1.0f : -1.0f) * rng.range(2.2f, 6.4f) * width / 18.0f;
        if (rng.unit() > 0.62f) {
            continue;
        }
        const float a = i.yaw * std::numbers::pi_v<float> / 180.0f;
        Instance car = i;
        car.x -= std::sin(a) * aside;
        car.y += std::cos(a) * aside;
        car.z += 0.02f;
        car.yaw += left ? 180.0f : 0.0f;
        car.pitch = car.roll = 0.0f;
        car.sy = car.sz = 1.0f;
        car.seed = rng.unit();
        car.style = static_cast<float>(rng.below(5));
        out.pieces["TR_Car"].push_back(car);
    }
    return true;
}

}  // namespace colony::district
