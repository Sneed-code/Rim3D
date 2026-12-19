// Star ports: landing pads and the bench that builds and mends flying machines (docs/design/star-port.md).
#include "ColonySim/StarPorts.h"

#include "ColonySim/Aircraft.h"
#include "ColonySim/Bills.h"
#include "ColonySim/Construction.h"
#include "ColonySim/Fighters.h"
#include "ColonySim/Map.h"
#include "ColonySim/Things.h"

#include <algorithm>
#include <cmath>
#include <limits>
#include <vector>

namespace colony {

namespace {

constexpr float kStarPortDefaultReachM = 30.0f;

// Every pad on the map: groups of finished landing-pad buildings touching side by side.
std::vector<StarPad> starPortPads(const Things& things, const Map& map, const DefDatabase& defs) {
    const entt::registry& reg = things.registry();
    std::vector<Entity> slabs;
    reg.view<const Thing, const Footprint, const Position>().each([&](Entity e, const Thing& thing, const Footprint&, const Position& pos) {
        if (pos.level == 0 && !reg.all_of<ConstructionSite>(e) && thing.def.valid() && defs.get(thing.def).flag("building.landingPad")) {
            slabs.push_back(e);
        }
    });
    std::sort(slabs.begin(), slabs.end());  // a fixed order (deterministic)
    std::vector<int> group(slabs.size(), -1);
    std::vector<StarPad> pads;
    for (size_t i = 0; i < slabs.size(); ++i) {
        if (group[i] >= 0) {
            continue;
        }
        const int g = static_cast<int>(pads.size());
        pads.push_back(StarPad{});
        StarPad& pad = pads.back();
        pad.minX = pad.minY = std::numeric_limits<int>::max();
        pad.maxX = pad.maxY = std::numeric_limits<int>::min();
        double sx = 0.0;
        double sy = 0.0;
        std::vector<size_t> open{i};
        group[i] = g;
        while (!open.empty()) {
            const size_t k = open.back();
            open.pop_back();
            const CellRect r = reg.get<Footprint>(slabs[k]).rect();
            pad.minX = std::min(pad.minX, r.minX);
            pad.minY = std::min(pad.minY, r.minY);
            pad.maxX = std::max(pad.maxX, r.minX + r.sizeX - 1);
            pad.maxY = std::max(pad.maxY, r.minY + r.sizeY - 1);
            sx += (r.minX + r.sizeX * 0.5) * r.sizeX * r.sizeY;
            sy += (r.minY + r.sizeY * 0.5) * r.sizeX * r.sizeY;
            pad.cells += r.sizeX * r.sizeY;
            for (size_t m = 0; m < slabs.size(); ++m) {
                if (group[m] >= 0) {
                    continue;
                }
                const CellRect o = reg.get<Footprint>(slabs[m]).rect();
                // Touching along a side (not only at a corner).
                const bool besideX = (o.minX == r.minX + r.sizeX || r.minX == o.minX + o.sizeX) &&
                                     o.minY < r.minY + r.sizeY && r.minY < o.minY + o.sizeY;
                const bool besideY = (o.minY == r.minY + r.sizeY || r.minY == o.minY + o.sizeY) &&
                                     o.minX < r.minX + r.sizeX && r.minX < o.minX + o.sizeX;
                if (besideX || besideY) {
                    group[m] = g;
                    open.push_back(m);
                }
            }
        }
        pad.x = static_cast<float>(sx / pad.cells);
        pad.y = static_cast<float>(sy / pad.cells);
    }
    (void)map;
    return pads;
}

bool starPortMachineOn(const Aircraft& a, const StarPad& pad) {
    // Parked, starting up, lifting off, coming down or spooling down there; flying over it doesn't count.
    return a.phase != AircraftPhase::Wreck && a.phase != AircraftPhase::Crashing && a.phase != AircraftPhase::Flying &&
           pad.contains(a.x, a.y);
}

}  // namespace

StarPortSystem::StarPortSystem(Things& things, const Map& map, const DefDatabase& defs, AircraftSystem& aircraft)
    : things_(things), map_(map), defs_(defs), aircraft_(aircraft) {}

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
    if (def.count("starPort.yard") == 2 && reg.all_of<Footprint>(bench)) {
        // A vehicle yard (sneed 2026-12-15, docs/design/tank.md): the bench works for open ground under it, `yard` cells
        // across by deep (deep along the way it faces), centred on it: the gantry crane up over the vehicle workshop's bay,
        // the machine built on the bay floor below. No pad slabs needed.
        const Footprint& fp = reg.get<Footprint>(bench);
        const CellRect r = fp.rect();
        const int across = std::max(1, static_cast<int>(def.numberAt("starPort.yard", 0, 8.0)));
        const int deep = std::max(1, static_cast<int>(def.numberAt("starPort.yard", 1, 12.0)));
        const bool northSouth = fp.rotation == Rot4::North || fp.rotation == Rot4::South;
        const int sizeX = northSouth ? across : deep;
        const int sizeY = northSouth ? deep : across;
        pad.minX = r.minX + r.sizeX / 2 - sizeX / 2;
        pad.minY = r.minY + r.sizeY / 2 - sizeY / 2;
        pad.maxX = pad.minX + sizeX - 1;
        pad.maxY = pad.minY + sizeY - 1;
        pad.x = 0.5f * static_cast<float>(pad.minX + pad.maxX + 1);
        pad.y = 0.5f * static_cast<float>(pad.minY + pad.maxY + 1);
        pad.cells = across * deep;
        return map_.inBounds(CellPos{pad.minX, pad.minY, 0}) && map_.inBounds(CellPos{pad.maxX, pad.maxY, 0});
    }
    const float reach = static_cast<float>(def.number("starPort.reach", kStarPortDefaultReachM));
    const Position& at = reg.get<Position>(bench);
    float best = reach * reach;
    bool found = false;
    for (const StarPad& p : starPortPads(things_, map_, defs_)) {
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

bool StarPortSystem::serviced(float x, float y) const {
    const entt::registry& reg = things_.registry();
    for (const Entity e : reg.view<Thing, Footprint>()) {
        if (!defs_.get(reg.get<Thing>(e).def).flag("starPort.bench")) {
            continue;
        }
        StarPad pad;
        if (padOf(e, pad) && pad.contains(x, y)) {
            return true;
        }
    }
    return false;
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
    for (const StarPad& p : starPortPads(things_, map_, defs_)) {
        if (onPad(p) != nullptr) {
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

bool StarPortSystem::canWork(Entity bench, const Recipe& recipe, std::string* why) const {
    if (!recipe.aircraft.valid() && recipe.repairAircraft <= 0.0f) {
        return true;
    }
    StarPad pad;
    if (!padOf(bench, pad)) {
        if (why != nullptr) {
            *why = "no landing pad by the bench";
        }
        return false;
    }
    const Aircraft* there = onPad(pad);
    if (recipe.aircraft.valid()) {
        if (there != nullptr) {
            if (why != nullptr) {
                *why = "a machine is standing on the pad";
            }
            return false;
        }
        return true;
    }
    const AircraftSpec* spec = there != nullptr ? aircraft_.spec(there->def) : nullptr;
    if (there == nullptr || there->faction != kPlayerFaction || there->phase != AircraftPhase::Parked || spec == nullptr ||
        there->hp >= spec->maxHp - 0.01f) {
        if (why != nullptr) {
            *why = "no damaged machine of ours parked on the pad";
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
    StarPad pad;
    padOf(bench, pad);
    if (recipe.aircraft.valid()) {
        // Parked in the pad's middle, nose to the pad's long way (north on a square pad).
        const float yaw = (pad.maxX - pad.minX) > (pad.maxY - pad.minY) ? 0.0f : 1.5707964f;
        uint32_t id = 0;
        if (!aircraft_.spawn(recipe.aircraft, pad.x, pad.y, yaw, kPlayerFaction, id, error)) {
            return false;
        }
        ++made_;
        return true;
    }
    const Aircraft* there = onPad(pad);
    const AircraftSpec* spec = aircraft_.spec(there->def);
    aircraft_.repair(there->id, spec->maxHp * recipe.repairAircraft);
    ++mended_;
    return true;
}

}  // namespace colony
