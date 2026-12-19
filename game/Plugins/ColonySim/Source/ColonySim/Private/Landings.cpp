#include "ColonySim/Landings.h"
#include "ColonySim/Solids.h"

#include "ColonySim/Map.h"
#include "ColonySim/Random.h"
#include "ColonySim/Things.h"

#include <algorithm>
#include <cmath>

namespace colony {

bool SkyLanding::read(const DefDatabase& defs, const std::string& name, SkyLanding& out, std::string& error) {
    const Def* def = defs.find("Landings", name);
    if (def == nullptr) {
        error = "no Landings def '" + name + "'";
        return false;
    }
    out = SkyLanding{};
    out.name = name;
    out.vehicle = def->text("vehicle");
    out.debris = def->text("debris");
    out.scatterM = static_cast<float>(def->number("scatter.radiusM", out.scatterM));
    out.gapCells = std::max(1, static_cast<int>(def->number("scatter.gapCells", out.gapCells)));
    out.anyTurn = def->flag("scatter.anyTurn", true);
    if (out.vehicle.empty() || defs.find("Things", out.vehicle) == nullptr) {
        error = "Landings '" + name + "': no Things def '" + out.vehicle + "'";
        return false;
    }
    return true;
}

namespace {

bool landingSpotFits(const Map& map, const Things& things, CellPos origin, int sizeX, int sizeY, Rot4 rot, const std::set<int>& used) {
    const CellRect rect = footprintRect(origin, sizeX, sizeY, rot);
    // The footprint and a ring of one cell round it (the ramp's foot is in the ring): open ground, nothing on it.
    for (int y = rect.minY - 1; y <= rect.minY + rect.sizeY; ++y) {
        for (int x = rect.minX - 1; x <= rect.minX + rect.sizeX; ++x) {
            const CellPos c{x, y, origin.level};
            if (!map.inBounds(c) || !map.walkable(c) || !things.itemsAt(c).empty()) {
                return false;
            }
            const bool inside = rect.contains(c);
            if (inside && used.count(map.index(c)) != 0) {
                return false;
            }
        }
    }
    return true;
}

void landingClaim(const Map& map, CellPos origin, int sizeX, int sizeY, Rot4 rot, int gap, std::set<int>& used) {
    const CellRect rect = footprintRect(origin, sizeX, sizeY, rot);
    for (int y = rect.minY - gap; y < rect.minY + rect.sizeY + gap; ++y) {
        for (int x = rect.minX - gap; x < rect.minX + rect.sizeX + gap; ++x) {
            const CellPos c{x, y, origin.level};
            if (map.inBounds(c)) {
                used.insert(map.index(c));
            }
        }
    }
}

}  // namespace

std::vector<LandingSpot> scatterLanding(const Map& map, const Things& things, const SkyLanding& kind, int sizeX, int sizeY,
                                        CellPos centre, int count, Rng& rng, std::set<int>& used,
                                        const std::vector<CellPos>& nearCells) {
    std::vector<LandingSpot> spots;
    constexpr int kTries = 160;
    for (int i = 0; i < count; ++i) {
        bool found = false;
        LandingSpot spot;
        for (int attempt = 0; attempt < kTries && !found; ++attempt) {
            // The first (the protagonist's) near the middle; the rest anywhere in the radius, evenly over its area.
            const float reach = kind.scatterM * (i == 0 ? 0.35f : 1.0f) * std::sqrt(rng.unit());
            const float angle = rng.range(0.0f, 6.2831853f);
            const Rot4 rot = kind.anyTurn ? static_cast<Rot4>(rng.below(4)) : Rot4::North;
            const bool sideways = rot == Rot4::East || rot == Rot4::West;
            const int w = sideways ? sizeY : sizeX;
            const int d = sideways ? sizeX : sizeY;
            const CellPos origin{static_cast<int>(std::floor(static_cast<float>(centre.x) + 0.5f + reach * std::cos(angle) - static_cast<float>(w) * 0.5f)),
                                 static_cast<int>(std::floor(static_cast<float>(centre.y) + 0.5f + reach * std::sin(angle) - static_cast<float>(d) * 0.5f)),
                                 centre.level};
            if (landingSpotFits(map, things, origin, sizeX, sizeY, rot, used)) {
                spot = LandingSpot{origin, rot};
                found = true;
            }
        }
        for (size_t n = 0; n < nearCells.size() && !found; ++n) {
            // No room at random: the nearest place that fits, facing whichever way does.
            const Rot4 first = kind.anyTurn ? static_cast<Rot4>(rng.below(4)) : Rot4::North;
            for (int t = 0; t < (kind.anyTurn ? 4 : 1) && !found; ++t) {
                const Rot4 rot = static_cast<Rot4>((static_cast<int>(first) + t) % 4);
                const bool sideways = rot == Rot4::East || rot == Rot4::West;
                const CellPos origin{nearCells[n].x - (sideways ? sizeY : sizeX) / 2, nearCells[n].y - (sideways ? sizeX : sizeY) / 2, nearCells[n].level};
                if (landingSpotFits(map, things, origin, sizeX, sizeY, rot, used)) {
                    spot = LandingSpot{origin, rot};
                    found = true;
                }
            }
        }
        if (!found) {
            break;
        }
        landingClaim(map, spot.origin, sizeX, sizeY, spot.rot, kind.gapCells, used);
        spots.push_back(spot);
    }
    return spots;
}

bool walkOnCell(const Def& def, int lx, int ly) {
    const size_t n = def.count("walkOn.cells");
    for (size_t i = 0; i < n; ++i) {
        const std::string path = "walkOn.cells." + std::to_string(i);
        if (static_cast<int>(def.numberAt(path.c_str(), 0, -1.0)) == lx && static_cast<int>(def.numberAt(path.c_str(), 1, -1.0)) == ly) {
            return true;
        }
    }
    return false;
}

float walkLiftAt(const Map& map, const Things& things, const DefDatabase& defs, float x, float y, int level) {
    const CellPos cell{static_cast<int>(std::floor(x)), static_cast<int>(std::floor(y)), level};
    if (!map.inBounds(cell)) {
        return 0.0f;
    }
    const Entity building = map.buildingAt(cell);
    const entt::registry& reg = things.registry();
    if (building == kNoEntity || !reg.valid(building)) {
        return 0.0f;
    }
    const Thing* thing = reg.try_get<Thing>(building);
    const Footprint* footprint = reg.try_get<Footprint>(building);
    if (thing == nullptr || footprint == nullptr || !thing->def.valid()) {
        return 0.0f;
    }
    const Def& def = defs.get(thing->def);
    float lx = 0.0f;
    float ly = 0.0f;
    footprintLocal(footprint->rect(), footprint->sizeX, footprint->sizeY, footprint->rotation, x, y, lx, ly);
    // Measured from the model itself (a Solids "walk" entry: docs/design/solids.md "Walk-in models"): the floor and ramp as
    // they are.
    const SolidShape& shape = things.solidShape(thing->def);
    if (!shape.floor.empty()) {
        return shape.floor.at(lx - static_cast<float>(footprint->sizeX) * 0.5f, ly - static_cast<float>(footprint->sizeY) * 0.5f);
    }
    if (def.count("walkOn.floor") < 3) {
        return 0.0f;
    }
    const float height = static_cast<float>(def.numberAt("walkOn.floor", 0, 0.0));
    const float top = static_cast<float>(def.numberAt("walkOn.floor", 1, 0.0));
    const float foot = static_cast<float>(def.numberAt("walkOn.floor", 2, 0.0));
    if (ly <= top) {
        return height;
    }
    if (ly >= foot || foot <= top) {
        return 0.0f;
    }
    return height * (foot - ly) / (foot - top);
}

}  // namespace colony
