// Star ports: landing pads and the bench that builds and mends flying machines (docs/design/star-port.md).
#include "ColonySim/StarPorts.h"

#include "ColonySim/Aircraft.h"
#include "ColonySim/Bills.h"
#include "ColonySim/Construction.h"
#include "ColonySim/Fighters.h"
#include "ColonySim/Map.h"
#include "ColonySim/Rooms.h"
#include "ColonySim/Things.h"

#include <algorithm>
#include <cmath>
#include <limits>
#include <string>
#include <unordered_map>
#include <vector>

namespace colony {

namespace {

constexpr float kStarPortDefaultReachM = 30.0f;
constexpr float kVehicleBayDefaultReachM = 18.0f;

// A machine that stands on the pad, or that the pad is kept for on its way down (AirTraffic.h).
bool starPortMachineOn(const Aircraft& a, const StarPad& pad) {
    // Parked, starting up, lifting off, coming down or spooling down there; flying over it doesn't count.
    if (a.phase == AircraftPhase::Flying && a.cleared && a.padLevel == pad.level && pad.contains(a.padX, a.padY)) {
        return true;
    }
    return a.phase != AircraftPhase::Wreck && a.phase != AircraftPhase::Crashing && a.phase != AircraftPhase::Flying &&
           pad.contains(a.x, a.y);
}

}  // namespace

StarPortSystem::StarPortSystem(Things& things, const Map& map, const DefDatabase& defs, AircraftSystem& aircraft)
    : things_(things), map_(map), defs_(defs), aircraft_(aircraft) {}

// Groups of finished landing-pad buildings touching side by side.
const std::vector<StarPad>& StarPortSystem::pads() const {
    if (padsAt_ == map_.buildingChanges()) {
        return pads_;
    }
    padsAt_ = map_.buildingChanges();
    pads_.clear();
    const entt::registry& reg = things_.registry();
    std::vector<Entity> slabs;
    reg.view<const Thing, const Footprint, const Position>().each([&](Entity e, const Thing& thing, const Footprint&, const Position&) {
        if (!reg.all_of<ConstructionSite>(e) && thing.def.valid() && defs_.get(thing.def).flag("building.landingPad")) {
            slabs.push_back(e);
        }
    });
    std::sort(slabs.begin(), slabs.end());  // a fixed order (deterministic)
    std::unordered_map<uint64_t, size_t> at;  // which slab covers a cell
    const auto key = [](int x, int y, int level) {
        return static_cast<uint64_t>(static_cast<uint32_t>(level)) << 48U | static_cast<uint64_t>(static_cast<uint32_t>(y) & 0xFFFFFFU) << 24U |
               (static_cast<uint32_t>(x) & 0xFFFFFFU);
    };
    std::vector<CellRect> rects;
    for (size_t i = 0; i < slabs.size(); ++i) {
        rects.push_back(reg.get<Footprint>(slabs[i]).rect());
        const CellRect& r = rects.back();
        for (int y = r.minY; y < r.minY + r.sizeY; ++y) {
            for (int x = r.minX; x < r.minX + r.sizeX; ++x) {
                at.emplace(key(x, y, r.level), i);
            }
        }
    }
    std::vector<bool> seen(slabs.size(), false);
    for (size_t i = 0; i < slabs.size(); ++i) {
        if (seen[i]) {
            continue;
        }
        StarPad pad;
        pad.minX = pad.minY = std::numeric_limits<int>::max();
        pad.maxX = pad.maxY = std::numeric_limits<int>::min();
        pad.level = rects[i].level;
        double sx = 0.0;
        double sy = 0.0;
        std::vector<size_t> open{i};
        seen[i] = true;
        while (!open.empty()) {
            const CellRect r = rects[open.back()];
            open.pop_back();
            pad.minX = std::min(pad.minX, r.minX);
            pad.minY = std::min(pad.minY, r.minY);
            pad.maxX = std::max(pad.maxX, r.minX + r.sizeX - 1);
            pad.maxY = std::max(pad.maxY, r.minY + r.sizeY - 1);
            sx += (r.minX + r.sizeX * 0.5) * r.sizeX * r.sizeY;
            sy += (r.minY + r.sizeY * 0.5) * r.sizeX * r.sizeY;
            pad.cells += r.sizeX * r.sizeY;
            const auto beside = [&](int x, int y) {
                const auto it = at.find(key(x, y, r.level));
                if (it != at.end() && !seen[it->second]) {
                    seen[it->second] = true;
                    open.push_back(it->second);
                }
            };
            for (int x = r.minX; x < r.minX + r.sizeX; ++x) {  // touching along a side, not only at a corner
                beside(x, r.minY - 1);
                beside(x, r.minY + r.sizeY);
            }
            for (int y = r.minY; y < r.minY + r.sizeY; ++y) {
                beside(r.minX - 1, y);
                beside(r.minX + r.sizeX, y);
            }
        }
        pad.x = static_cast<float>(sx / pad.cells);
        pad.y = static_cast<float>(sy / pad.cells);
        pads_.push_back(pad);
    }
    return pads_;
}

bool StarPortSystem::isPadBuilding(Entity e) const {
    const entt::registry& reg = things_.registry();
    return reg.valid(e) && reg.all_of<Thing>(e) && defs_.get(reg.get<Thing>(e).def).flag("building.landingPad");
}

bool StarPortSystem::padOf(Entity bench, StarPad& pad) const {
    const entt::registry& reg = things_.registry();
    if (!things_.spawned(bench) || !reg.all_of<Thing>(bench)) {
        return false;
    }
    const Def& def = defs_.get(reg.get<Thing>(bench).def);
    const float reach = static_cast<float>(def.number("starPort.reach", kStarPortDefaultReachM));
    const Position& at = reg.get<Position>(bench);
    float best = reach * reach;
    bool found = false;
    for (const StarPad& p : pads()) {
        if (p.level != at.level) {
            continue;
        }
        // From the bench to the pad's nearest cell.
        const float nx = std::clamp(at.x, static_cast<float>(p.minX), static_cast<float>(p.maxX + 1));
        const float ny = std::clamp(at.y, static_cast<float>(p.minY), static_cast<float>(p.maxY + 1));
        const float d = (nx - at.x) * (nx - at.x) + (ny - at.y) * (ny - at.y);
        if (d <= best) {
            best = d;
            pad = p;
            found = true;
        }
    }
    return found;
}

const Aircraft* StarPortSystem::onPad(const StarPad& pad) const {
    for (const Aircraft& a : aircraft_.all()) {
        if (starPortMachineOn(a, pad)) {
            return &a;
        }
    }
    return nullptr;
}

bool StarPortSystem::freePadNear(float x, float y, float maxM, StarPad& pad) const {
    float best = maxM > 0.0f ? maxM * maxM : std::numeric_limits<float>::max();
    bool found = false;
    for (const StarPad& p : pads()) {
        if (onPad(p) != nullptr || (taken_ && taken_(p.x, p.y))) {
            continue;
        }
        // No other machine already coming home to it.
        bool claimed = false;
        for (const Aircraft& a : aircraft_.all()) {
            claimed = claimed || (a.phase != AircraftPhase::Wreck && p.contains(a.padX, a.padY));
        }
        if (claimed) {
            continue;
        }
        const float d = (p.x - x) * (p.x - x) + (p.y - y) * (p.y - y);
        if (d < best) {
            best = d;
            pad = p;
            found = true;
        }
    }
    return found;
}

// A robotics facility's cell (robots.md) needs no pad: the finished robot stands at its `roboticsFacility.output` metres
// (forward, left) from its middle, on open floor.
bool StarPortSystem::robotOutput(Entity bench, float& x, float& y, float& yaw) const {
    const entt::registry& reg = things_.registry();
    if (!things_.spawned(bench) || !reg.all_of<Thing, Position, Footprint>(bench)) {
        return false;
    }
    const Def& def = defs_.get(reg.get<Thing>(bench).def);
    if (!def.has("roboticsFacility")) {
        return false;
    }
    const float f = static_cast<float>(def.numberAt("roboticsFacility.output", 0, 3.0));
    const float l = static_cast<float>(def.numberAt("roboticsFacility.output", 1, 0.0));
    // Forward is the way the building faces: north as built, turned clockwise.
    yaw = 1.5707964f - 1.5707964f * static_cast<float>(static_cast<int>(reg.get<Footprint>(bench).rotation));
    const Position& pos = reg.get<Position>(bench);
    x = pos.x + std::cos(yaw) * f - std::sin(yaw) * l;
    y = pos.y + std::sin(yaw) * f + std::cos(yaw) * l;
    return true;
}

// A slipway's foot (docs/design/boats.md): its def's `slipway.output` metres out over the water, where a new boat goes in and a
// damaged one is hauled up to be mended.
bool StarPortSystem::slipway(Entity bench, float& x, float& y, float& yaw) const {
    const entt::registry& reg = things_.registry();
    if (!things_.spawned(bench) || !reg.all_of<Thing, Position, Footprint>(bench)) {
        return false;
    }
    const Def& def = defs_.get(reg.get<Thing>(bench).def);
    if (!def.has("slipway")) {
        return false;
    }
    const float out = static_cast<float>(def.number("slipway.output", 6.0));
    yaw = 1.5707964f - 1.5707964f * static_cast<float>(static_cast<int>(reg.get<Footprint>(bench).rotation));
    const CellRect r = reg.get<Footprint>(bench).rect();
    x = static_cast<float>(r.minX) + static_cast<float>(r.sizeX) * 0.5f + std::cos(yaw) * out;
    y = static_cast<float>(r.minY) + static_cast<float>(r.sizeY) * 0.5f + std::sin(yaw) * out;
    return true;
}

const Aircraft* StarPortSystem::boatAt(float x, float y) const {
    for (const Aircraft& a : aircraft_.all()) {
        const AircraftSpec* s = aircraft_.spec(a.def);
        if (s != nullptr && s->boat && a.faction == kPlayerFaction && a.phase == AircraftPhase::Parked && aircraft_.hullGap(a, x, y) < 5.0f) {
            return &a;
        }
    }
    return nullptr;
}

// Where a new robot goes to stand guard: the first free place in rows of four before the output.
void StarPortSystem::robotPost(Entity bench, float& x, float& y, float yaw) const {
    const entt::registry& reg = things_.registry();
    const float radius = static_cast<float>(defs_.get(reg.get<Thing>(bench).def).number("roboticsFacility.outputRadius", 3.0));
    const float ox = x;
    const float oy = y;
    for (int i = 0; i < 24; ++i) {
        const float f = radius + 2.0f + 3.0f * static_cast<float>(i / 4);
        const float l = (static_cast<float>(i % 4) - 1.5f) * 3.0f;
        const float px = ox + std::cos(yaw) * f - std::sin(yaw) * l;
        const float py = oy + std::sin(yaw) * f + std::cos(yaw) * l;
        const CellPos cell{static_cast<int>(std::floor(px)), static_cast<int>(std::floor(py)), 0};
        if (!map_.inBounds(cell) || !map_.walkable(cell)) {
            continue;
        }
        const bool taken = std::any_of(aircraft_.all().begin(), aircraft_.all().end(), [&](const Aircraft& a) {
            return (a.padX - px) * (a.padX - px) + (a.padY - py) * (a.padY - py) < 4.0f || (a.cx - px) * (a.cx - px) + (a.cy - py) * (a.cy - py) < 4.0f;
        });
        if (!taken) {
            x = px;
            y = py;
            return;
        }
    }
}

// Whether a machine stands in a garage bench's bay: on the ground floor of the same room, within reach.
bool StarPortSystem::inBay(Entity bench, const Aircraft& machine, float reach) const {
    const Position& at = things_.registry().get<Position>(bench);
    if (!roomAt_ || at.level != 0 || (machine.x - at.x) * (machine.x - at.x) + (machine.y - at.y) * (machine.y - at.y) > reach * reach ||
        machine.z > map_.heightAt(machine.x, machine.y) + 0.6f * Map::kLevelHeightM) {
        return false;  // too far, or up on the roof
    }
    const auto roomOf = [&](float x, float y) { return roomAt_(CellPos{static_cast<int>(std::floor(x)), static_cast<int>(std::floor(y)), 0}); };
    const uint32_t room = roomOf(at.x, at.y);
    return room != kNoRoom && room == roomOf(machine.x, machine.y);
}

const Aircraft* StarPortSystem::mendable(Entity bench, std::string* why) const {
    const entt::registry& reg = things_.registry();
    if (!things_.spawned(bench) || !reg.all_of<Thing, Position>(bench)) {
        return nullptr;
    }
    const Def& def = defs_.get(reg.get<Thing>(bench).def);
    const bool bay = def.has("vehicleBay");
    const float reach = static_cast<float>(def.number("vehicleBay.reach", kVehicleBayDefaultReachM));
    StarPad pad;
    if (!bay && !padOf(bench, pad)) {
        if (why != nullptr) {
            *why = "no landing pad by the bench";
        }
        return nullptr;
    }
    const Aircraft* worst = nullptr;
    float worstShare = 1.0f;
    for (const Aircraft& a : aircraft_.all()) {
        const AircraftSpec* spec = aircraft_.spec(a.def);
        if (spec == nullptr || a.faction != kPlayerFaction || a.phase != AircraftPhase::Parked || a.hp >= spec->maxHp - 0.01f ||
            a.hp / spec->maxHp >= worstShare || !(bay ? inBay(bench, a, reach) : pad.contains(a.x, a.y))) {
            continue;
        }
        worst = &a;
        worstShare = a.hp / spec->maxHp;
    }
    if (worst == nullptr && why != nullptr) {
        *why = bay ? "no damaged vehicle of ours parked in this room" : "no damaged machine of ours parked on the pad";
    }
    return worst;
}

bool StarPortSystem::canWork(Entity bench, const Recipe& recipe, std::string* why) const {
    if (float wx = 0.0f, wy = 0.0f, wyaw = 0.0f; (recipe.aircraft.valid() || recipe.repairAircraft > 0.0f) && slipway(bench, wx, wy, wyaw)) {
        const Aircraft* moored = boatAt(wx, wy);
        if (recipe.aircraft.valid()) {
            const AircraftSpec* hull = aircraft_.spec(recipe.aircraft);
            const bool room = hull != nullptr && moored == nullptr && (aircraft_.boatFits(*hull, wx, wy, wyaw) || aircraft_.boatRoom(*hull, wx, wy, wyaw));
            if (!room && why != nullptr) {
                *why = moored != nullptr ? "a boat lies at the foot of the slipway" : "the water at its foot is too shallow or too narrow for that boat";
            }
            return room;
        }
        const AircraftSpec* hull = moored != nullptr ? aircraft_.spec(moored->def) : nullptr;
        const bool hurt = hull != nullptr && moored->rider == kNoEntity && (moored->hp < hull->maxHp - 0.01f || moored->tilt > 0.01f);
        if (!hurt && why != nullptr) {
            *why = "no damaged boat lies at the foot of the slipway";
        }
        return hurt;
    }
    if (!recipe.aircraft.valid() && recipe.repairAircraft <= 0.0f) {
        return true;
    }
    float ox = 0.0f;
    float oy = 0.0f;
    float oyaw = 0.0f;
    if (recipe.aircraft.valid() && robotOutput(bench, ox, oy, oyaw)) {
        for (const Aircraft& a : aircraft_.all()) {
            if (a.phase != AircraftPhase::Wreck && (a.x - ox) * (a.x - ox) + (a.y - oy) * (a.y - oy) < 4.0f) {
                if (why != nullptr) {
                    *why = "a machine is standing where the robot comes out";
                }
                return false;
            }
        }
        return true;
    }
    if (!recipe.aircraft.valid()) {
        return mendable(bench, why) != nullptr;
    }
    StarPad pad;
    if (!padOf(bench, pad)) {
        if (why != nullptr) {
            *why = "no landing pad by the bench";
        }
        return false;
    }
    if (onPad(pad) != nullptr || (taken_ && taken_(pad.x, pad.y))) {
        if (why != nullptr) {
            *why = "a machine is standing on the pad";
        }
        return false;
    }
    return true;
}

bool StarPortSystem::finish(Entity bench, const Recipe& recipe, std::string& error) {
    if (!canWork(bench, recipe, &error)) {
        return false;
    }
    if (!recipe.aircraft.valid() && recipe.repairAircraft <= 0.0f) {
        return true;
    }
    if (float wx = 0.0f, wy = 0.0f, wyaw = 0.0f; slipway(bench, wx, wy, wyaw)) {
        if (recipe.aircraft.valid()) {
            uint32_t id = 0;
            if (!aircraft_.launch(recipe.aircraft, wx, wy, wyaw, kPlayerFaction, id, error)) {
                return false;
            }
            ++made_;
            return true;
        }
        const Aircraft* moored = boatAt(wx, wy);
        aircraft_.repair(moored->id, aircraft_.spec(moored->def)->maxHp * recipe.repairAircraft);
        aircraft_.pumpOut(moored->id);
        ++mended_;
        return true;
    }
    if (float x = 0.0f, y = 0.0f, yaw = 0.0f; recipe.aircraft.valid() && robotOutput(bench, x, y, yaw)) {
        uint32_t id = 0;
        if (!aircraft_.spawn(recipe.aircraft, x, y, yaw, kPlayerFaction, id, error)) {
            return false;
        }
        robotPost(bench, x, y, yaw);  // out of the way of the next one, by itself
        std::string ignored;
        aircraft_.guard(id, x, y, yaw, ignored);
        ++made_;
        return true;
    }
    if (recipe.aircraft.valid()) {
        StarPad pad;
        padOf(bench, pad);
        // Parked in the pad's middle, nose to the pad's long way (north on a square pad).
        const float yaw = (pad.maxX - pad.minX) > (pad.maxY - pad.minY) ? 0.0f : 1.5707964f;
        uint32_t id = 0;
        if (!aircraft_.spawn(recipe.aircraft, pad.x, pad.y, yaw, kPlayerFaction, id, error)) {
            return false;
        }
        ++made_;
        return true;
    }
    const Aircraft* hurt = mendable(bench);
    aircraft_.repair(hurt->id, aircraft_.spec(hurt->def)->maxHp * recipe.repairAircraft);
    ++mended_;
    return true;
}

}  // namespace colony
