#include "ColonySim/Topple.h"

#include "ColonySim/Construction.h"
#include "ColonySim/Defs.h"
#include "ColonySim/Map.h"
#include "ColonySim/Movement.h"
#include "ColonySim/Power.h"
#include "ColonySim/Things.h"

#include <algorithm>
#include <cmath>

namespace colony {

namespace {

double toppleNum(const Def& rules, const char* name, double fallback) {
    return rules.has(name) ? rules.number(name, fallback) : fallback;
}

}  // namespace

namespace {
// The share of a distance along one axis (0 for a zero distance).
float toppleDirOf(float d, float dist) {
    return dist > 1.0e-3f ? d / dist : 0.0f;
}
}  // namespace

ToppleNumbers readToppleNumbers(const DefDatabase& defs) {
    ToppleNumbers n;
    if (const Def* rules = defs.find("Rules", "ToppleRules")) {
        n.shoveShare = std::max(0.0, toppleNum(*rules, "shoveShare", n.shoveShare));
        n.minBumpSpeed = std::max(0.0, toppleNum(*rules, "minBumpSpeed", n.minBumpSpeed));
        n.groundFriction = std::max(0.01, toppleNum(*rules, "groundFriction", n.groundFriction));
        n.bodyPushHeightM = std::max(0.0, toppleNum(*rules, "bodyPushHeightM", n.bodyPushHeightM));
        n.blastJoulesPerDamage = std::max(0.0, toppleNum(*rules, "blastJoulesPerDamage", n.blastJoulesPerDamage));
        n.anchorMassKg = std::max(0.0, toppleNum(*rules, "anchorMassKg", n.anchorMassKg));
        n.maxFootprintCells = std::max(1, static_cast<int>(toppleNum(*rules, "maxFootprintCells", n.maxFootprintCells)));
        n.gravity = std::max(0.1, toppleNum(*rules, "gravity", n.gravity));
        n.minFallTurnSine = std::clamp(toppleNum(*rules, "minFallTurnSine", n.minFallTurnSine), 0.0, 1.0);
        n.uprightSecondsPerKg = std::max(0.0, toppleNum(*rules, "uprightSecondsPerKg", n.uprightSecondsPerKg));
        n.uprightMinSeconds = std::max(0.0, toppleNum(*rules, "uprightMinSeconds", n.uprightMinSeconds));
        n.uprightMaxSeconds = std::max(n.uprightMinSeconds, toppleNum(*rules, "uprightMaxSeconds", n.uprightMaxSeconds));
        n.defaultStuffMassKg = std::max(0.0, toppleNum(*rules, "defaultStuffMassKg", n.defaultStuffMassKg));
    }
    return n;
}

ToppleSystem::ToppleSystem(Things& things, Map& map, const DefDatabase& defs)
    : things_(things), map_(map), defs_(defs), numbers_(readToppleNumbers(defs)) {}

bool ToppleSystem::toppled(Entity building) const {
    const entt::registry& reg = things_.registry();
    return reg.valid(building) && reg.all_of<Toppled>(building);
}

bool ToppleSystem::toppleable(Entity building, std::string* why) const {
    const auto no = [why](const char* reason) {
        if (why != nullptr) {
            *why = reason;
        }
        return false;
    };
    const entt::registry& reg = things_.registry();
    if (!things_.spawned(building) || !reg.all_of<Thing, Footprint>(building) || reg.all_of<ConstructionSite>(building)) {
        return no("not a built building");
    }
    const Def& def = defs_.get(reg.get<Thing>(building).def);
    if (things_.solidShape(def.id()).hulls.empty()) {
        return no("it has no solid shape");
    }
    const std::string category = def.text("designationCategory");
    if (def.flag("building.anchored") || def.number("building.minifiable", 1.0) == 0.0 || category == "Structure" ||
        category == "Security" || category == "Ship" || def.has("turret") || def.has("artillery")) {
        return no("it is fixed in place");
    }
    const CellRect rect = reg.get<Footprint>(building).rect();
    if (rect.sizeX * rect.sizeY > numbers_.maxFootprintCells) {
        return no("it is too big to tip over");
    }
    if (massKg(building) > static_cast<float>(numbers_.anchorMassKg)) {
        return no("it is too heavy to tip over");
    }
    return true;
}

float ToppleSystem::massKg(Entity building) const {
    const entt::registry& reg = things_.registry();
    if (!reg.valid(building) || !reg.all_of<Thing>(building)) {
        return 0.0f;
    }
    const Def& def = defs_.get(reg.get<Thing>(building).def);
    if (def.has("stats.mass")) {
        return std::max(1.0f, static_cast<float>(def.number("stats.mass")));
    }
    double kg = 0.0;
    for (const std::string& item : def.keys("costs")) {
        const Def* material = defs_.find("Things", item);
        const double each = material != nullptr ? material->number("stats.mass", numbers_.defaultStuffMassKg) : numbers_.defaultStuffMassKg;
        kg += each * def.number(("costs." + item).c_str());
    }
    if (def.has("costStuffCount")) {
        double each = numbers_.defaultStuffMassKg;
        if (const BuiltOf* made = reg.try_get<BuiltOf>(building); made != nullptr && made->stuff.valid()) {
            each = defs_.get(made->stuff).number("stats.mass", each);
        }
        kg += each * def.number("costStuffCount");
    }
    return std::max(1.0f, static_cast<float>(kg));
}

bool ToppleSystem::standingHulls(Entity building, std::vector<std::vector<float>>& hulls, float& cx, float& cy) const {
    return things_.solidHullsOnMap(building, nullptr, hulls, cx, cy);
}

float ToppleSystem::tipEnergy(Entity building, float dirX, float dirY, Toppled* lies, float* lever, float* top) const {
    const float len = std::sqrt(dirX * dirX + dirY * dirY);
    if (len < 1.0e-6f || toppled(building) || !toppleable(building)) {
        return -1.0f;
    }
    dirX /= len;
    dirY /= len;
    std::vector<std::vector<float>> hulls;
    float cx = 0.0f;
    float cy = 0.0f;
    if (!standingHulls(building, hulls, cx, cy)) {
        return -1.0f;
    }
    // Where it stands on the ground: the outline of its corners within 5 cm of its lowest.
    float low = 1.0e30f;
    for (const auto& hull : hulls) {
        for (size_t i = 2; i < hull.size(); i += 3) {
            low = std::min(low, hull[i]);
        }
    }
    std::vector<float> feet;
    for (const auto& hull : hulls) {
        for (size_t i = 0; i + 2 < hull.size(); i += 3) {
            if (hull[i + 2] <= low + 0.05f) {
                feet.insert(feet.end(), {hull[i], hull[i + 1], 0.0f});
            }
        }
    }
    SolidPlate base;
    if (!solidPlateFromPoints(feet.data(), feet.size() / 3, base)) {
        // A single foot or a line of them: the outline of everything stands in for its footing.
        feet.clear();
        for (const auto& hull : hulls) {
            for (size_t i = 0; i + 2 < hull.size(); i += 3) {
                feet.insert(feet.end(), {hull[i], hull[i + 1], 0.0f});
            }
        }
        if (!solidPlateFromPoints(feet.data(), feet.size() / 3, base)) {
            return -1.0f;
        }
    }
    // The edge it tips over: the footing's edge whose outward side faces the push the most.
    float bestDot = -2.0f;
    float nx = 0.0f;
    float ny = 0.0f;
    float edge = 0.0f;
    for (int i = 0; i < base.corners; ++i) {
        const int j = i + 1 == base.corners ? 0 : i + 1;
        const float ex = base.x[j] - base.x[i];
        const float ey = base.y[j] - base.y[i];
        const float el = std::sqrt(ex * ex + ey * ey);
        if (el < 1.0e-4f) {
            continue;
        }
        const float ox = ey / el;  // outward of a counter-clockwise outline
        const float oy = -ex / el;
        const float dot = ox * dirX + oy * dirY;
        if (dot > bestDot) {
            bestDot = dot;
            nx = ox;
            ny = oy;
            edge = (base.x[i] - cx) * ox + (base.y[i] - cy) * oy;
        }
    }
    if (bestDot <= 0.0f) {
        return -1.0f;
    }
    // Centre of mass: the pieces' outlines times their heights.
    float volume = 0.0f;
    float mx = 0.0f;
    float my = 0.0f;
    float mz = 0.0f;
    for (const auto& hull : hulls) {
        SolidPlate plate;
        if (!solidPlateFromPoints(hull.data(), hull.size() / 3, plate)) {
            continue;
        }
        float px = 0.0f;
        float py = 0.0f;
        const float v = solidPlateArea(plate, px, py) * std::max(0.01f, plate.zMax - plate.zMin);
        volume += v;
        mx += px * v;
        my += py * v;
        mz += (plate.zMin + plate.zMax) * 0.5f * v;
    }
    if (volume <= 1.0e-6f) {
        return -1.0f;
    }
    mx /= volume;
    my /= volume;
    const float h = std::max(0.01f, mz / volume - low);
    const float d = std::max(0.01f, edge - ((mx - cx) * nx + (my - cy) * ny));
    // How far it turns: until the first corner ahead of the edge meets the ground, else onto its side.
    Toppled fall;
    fall.nx = nx;
    fall.ny = ny;
    fall.edge = edge;
    float bestRatio = 1.0e30f;
    for (const auto& hull : hulls) {
        for (size_t i = 0; i + 2 < hull.size(); i += 3) {
            const float ahead = (hull[i] - cx) * nx + (hull[i + 1] - cy) * ny - edge;
            const float up = hull[i + 2] - low;
            if (ahead > 1.0e-3f && up / ahead < bestRatio) {
                bestRatio = up / ahead;
                const float r = std::sqrt(ahead * ahead + up * up);
                fall.c = ahead / r;
                fall.s = up / r;
            }
        }
    }
    if (bestRatio >= 1.0e29f) {
        fall.c = 0.0f;
        fall.s = 1.0f;
    }
    if (fall.s < static_cast<float>(numbers_.minFallTurnSine)) {
        return -1.0f;  // its own overhang holds it up that way
    }
    if (lies != nullptr) {
        *lies = fall;
    }
    if (lever != nullptr) {
        *lever = d;
    }
    if (top != nullptr) {
        float high = low;
        for (const auto& hull : hulls) {
            for (size_t i = 2; i < hull.size(); i += 3) {
                high = std::max(high, hull[i]);
            }
        }
        *top = high - low;
    }
    const float g = static_cast<float>(numbers_.gravity);
    return massKg(building) * g * (std::sqrt(h * h + d * d) - h) / bestDot;
}

bool ToppleSystem::lyingClear(Entity building, const Toppled& lies) const {
    const std::vector<SolidPlate> plates = things_.solidPlatesOnMap(building, &lies);
    if (plates.empty()) {
        return false;
    }
    const SolidLayer& solids = map_.solids();
    for (const SolidPlate& p : plates) {
        const int x0 = static_cast<int>(std::floor(p.minX));
        const int y0 = static_cast<int>(std::floor(p.minY));
        const int x1 = static_cast<int>(std::floor(p.maxX));
        const int y1 = static_cast<int>(std::floor(p.maxY));
        for (int y = y0; y <= y1; ++y) {
            for (int x = x0; x <= x1; ++x) {
                if (!solidPlateOverlapsCell(p, x, y)) {
                    continue;
                }
                const CellPos c{x, y, p.level};
                if (!map_.inBounds(c)) {
                    return false;
                }
                const Entity on = map_.buildingAt(c);
                // A wall, rock or a door in the way: it leans there and stays up.
                if (on != building && (!map_.walkable(c) || map_.passage(c) == Passage::Door)) {
                    return false;
                }
                for (const int index : solids.platesInCell(c)) {
                    const SolidPlate& other = solids.plate(index);
                    if (other.building != building && solidPlatesOverlap(p, other)) {
                        return false;
                    }
                }
            }
        }
    }
    return true;
}

bool ToppleSystem::push(Entity building, float dirX, float dirY, float joules, uint64_t step, float height) {
    Toppled lies;
    float lever = 0.0f;
    float top = 0.0f;
    if (!things_.registry().valid(building)) {
        return false;  // a guard robot's shape, not a building
    }
    const float need = tipEnergy(building, dirX, dirY, &lies, &lever, &top);
    if (need < 0.0f || joules < need) {
        return false;
    }
    // Low and wide (a bed, a table): the push slides it before it could tip it.
    const float at = height > 0.0f ? std::min(height, top) : 0.5f * top;
    if (at * static_cast<float>(numbers_.groundFriction) < lever || !lyingClear(building, lies)) {
        return false;
    }
    lies.step = step;
    entt::registry& reg = things_.registry();
    // Switched off while it lies, and back on as it was when stood up (lies.c/s keep the turn; the switch is in PowerPart).
    if (PowerPart* power = reg.try_get<PowerPart>(building); power != nullptr && power->on) {
        power->on = false;
        reg.emplace_or_replace<ToppledWasOn>(building);
    }
    reg.emplace_or_replace<Toppled>(building, lies);
    things_.attachSolid(building);
    map_.noteBuildingChange();
    return true;
}

bool ToppleSystem::bump(Entity building, float dirX, float dirY, float massKg, float speed, uint64_t step) {
    if (!things_.registry().valid(building)) {
        return false;  // a city's wall (CityGround.h): no thing of the game
    }
    const float joules = 0.5f * massKg * speed * speed * static_cast<float>(numbers_.shoveShare);
    return push(building, dirX, dirY, joules, step, static_cast<float>(numbers_.bodyPushHeightM));
}

void ToppleSystem::upright(Entity building) {
    entt::registry& reg = things_.registry();
    if (!reg.valid(building)) {
        return;
    }
    reg.remove<UprightMarked>(building);
    if (!reg.all_of<Toppled>(building)) {
        return;
    }
    reg.remove<Toppled>(building);
    if (reg.all_of<ToppledWasOn>(building)) {
        if (PowerPart* power = reg.try_get<PowerPart>(building)) {
            power->on = true;
        }
        reg.remove<ToppledWasOn>(building);
    }
    if (things_.spawned(building)) {
        things_.attachSolid(building);
        map_.noteBuildingChange();
    }
}

float ToppleSystem::uprightWork(Entity building) const {
    const double seconds = numbers_.uprightSecondsPerKg * static_cast<double>(massKg(building));
    return static_cast<float>(std::clamp(seconds, numbers_.uprightMinSeconds, numbers_.uprightMaxSeconds));
}

void ToppleSystem::blast(float x, float y, int level, float radius, float damage, uint64_t step) {
    if (radius <= 0.0f || damage <= 0.0f || !map_.solids().any(level)) {
        return;
    }
    // Every building with a plate in reach, once each, in id order (the same every run).
    std::vector<Entity> near;
    const int x0 = static_cast<int>(std::floor(x - radius));
    const int x1 = static_cast<int>(std::floor(x + radius));
    const int y0 = static_cast<int>(std::floor(y - radius));
    const int y1 = static_cast<int>(std::floor(y + radius));
    for (int cy = y0; cy <= y1; ++cy) {
        for (int cx = x0; cx <= x1; ++cx) {
            for (const int index : map_.solids().platesInCell(CellPos{cx, cy, level})) {
                near.push_back(map_.solids().plate(index).building);
            }
        }
    }
    std::sort(near.begin(), near.end());
    near.erase(std::unique(near.begin(), near.end()), near.end());
    const entt::registry& reg = things_.registry();
    for (const Entity building : near) {
        if (!reg.valid(building) || !reg.all_of<Position>(building)) {
            continue;
        }
        const Position& pos = reg.get<Position>(building);
        const float dx = pos.x - x;
        const float dy = pos.y - y;
        const float dist = std::sqrt(dx * dx + dy * dy);
        if (dist > radius) {
            continue;
        }
        // Walls stand between: a blast in the next room doesn't reach it.
        if (dist > 0.75f && !straightWalkIsClear(map_, x, y, pos.x - toppleDirOf(dx, dist) * 0.5f, pos.y - toppleDirOf(dy, dist) * 0.5f, 0.05f, level,
                                                 /*solids=*/false)) {
            continue;
        }
        // RimWorld's blast falls off linearly to half at the edge; the push follows it.
        const float share = 1.0f - 0.5f * dist / radius;
        const float dirX = dist > 1.0e-3f ? dx / dist : 1.0f;
        const float dirY = dist > 1.0e-3f ? dy / dist : 0.0f;
        push(building, dirX, dirY, damage * share * static_cast<float>(numbers_.blastJoulesPerDamage), step);
    }
}

}  // namespace colony
