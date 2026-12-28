#include "ColonySim/InsideView.h"

#include "ColonySim/Burials.h"
#include "ColonySim/Defs.h"
#include "ColonySim/Facilities.h"
#include "ColonySim/Sim.h"
#include "ColonySim/Things.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>

namespace colony {
namespace {

// Where the liquid's floor is in the vat's model (metres, facing north); another vat says its own
// in visual.vatBodyAt, and how much bigger each weight of body is drawn in visual.vatBodyScale.
constexpr float kVatBodyY = 0.285f;
constexpr float kVatBodyZ = 0.45f;

constexpr int kPitRows = 3;
constexpr std::array<int, kPitRows> kPitRow = {5, 4, 3};  // twelve bodies, each layer lying in the gaps of the one below
constexpr float kPitFloor = 0.03f;
constexpr float kPitLayer = 0.20f;
constexpr float kPitStep = 0.40f;
constexpr float kPyreTop = 0.85f;
constexpr float kPyreStep = 0.46f;
constexpr int kPyreHolds = 4;

struct InsideSpot {
    float x = 0.0f;  // the building's own frame, facing north
    float y = 0.0f;
    float z = 0.0f;
    float yaw = 0.0f;
};

float insideTurn(Rot4 rotation) {
    switch (rotation) {
        case Rot4::East: return 90.0f;
        case Rot4::South: return 180.0f;
        case Rot4::West: return 270.0f;
        default: return 0.0f;
    }
}

InsidePiece insidePlace(Entity building, const Position& at, Rot4 rotation, std::string mesh, const InsideSpot& spot) {
    InsidePiece piece;
    piece.building = building;
    piece.mesh = std::move(mesh);
    float x = spot.x;
    float y = spot.y;
    if (rotation == Rot4::East) {
        x = -spot.y;
        y = spot.x;
    } else if (rotation == Rot4::South) {
        x = -spot.x;
        y = -spot.y;
    } else if (rotation == Rot4::West) {
        x = spot.y;
        y = -spot.x;
    }
    piece.x = at.x + x;
    piece.y = at.y + y;
    piece.z = spot.z;
    piece.yaw = insideTurn(rotation) + spot.yaw;
    if (piece.yaw >= 360.0f) {
        piece.yaw -= 360.0f;
    }
    return piece;
}

// Which of the four wrapped shapes, how it lies: steady for one body of one building, and no two neighbours alike.
std::string shroudMesh(Entity building, int index, bool burnt) {
    const uint32_t first = static_cast<uint32_t>(entt::to_integral(building)) * 7u;
    const char kind = static_cast<char>('A' + static_cast<int>((first + static_cast<uint32_t>(index) * 3u + static_cast<uint32_t>(index) / 4u) % 4u));
    return std::string("Shroud_") + kind + (burnt ? "_Burnt" : "");
}

float shroudLean(Entity building, int index) {
    const uint32_t mix = (static_cast<uint32_t>(entt::to_integral(building)) + 11u) * 2654435761u + static_cast<uint32_t>(index) * 40503u;
    return static_cast<float>((mix >> 8) % 100u) / 100.0f * 8.0f - 4.0f;  // degrees off straight
}

InsideSpot pitSpot(Entity building, int index) {
    int layer = 0;
    int place = index;
    while (layer + 1 < kPitRows && place >= kPitRow[static_cast<size_t>(layer)]) {
        place -= kPitRow[static_cast<size_t>(layer)];
        ++layer;
    }
    const int row = kPitRow[static_cast<size_t>(layer)];
    InsideSpot spot;
    spot.x = (static_cast<float>(place) - static_cast<float>(row - 1) * 0.5f) * kPitStep;
    spot.z = kPitFloor + kPitLayer * static_cast<float>(layer);
    spot.yaw = ((place + layer) % 2 == 0 ? 0.0f : 180.0f) + shroudLean(building, index);  // head by foot: they lie closer
    if (spot.yaw < 0.0f) {
        spot.yaw += 360.0f;
    }
    return spot;
}

InsideSpot pyreSpot(Entity building, int index) {
    InsideSpot spot;
    spot.y = (static_cast<float>(index) - static_cast<float>(kPyreHolds - 1) * 0.5f) * kPyreStep;  // across the poles
    spot.z = kPyreTop;
    spot.yaw = 90.0f + (index % 2 == 0 ? 0.0f : 180.0f) + shroudLean(building, index);
    return spot;
}

}  // namespace

int vatStage(double share) {
    return 1 + std::clamp(static_cast<int>(share * 4.0), 0, 3);
}

std::vector<InsidePiece> insidePieces(const Sim& sim) {
    std::vector<InsidePiece> out;
    const entt::registry& reg = sim.things().registry();
    std::vector<Entity> buildings;
    for (const auto [entity, facility, footprint, position] : reg.view<const Facility, const Footprint, const Position>().each()) {
        buildings.push_back(entity);
    }
    std::sort(buildings.begin(), buildings.end());
    for (const Entity building : buildings) {
        const Position& at = reg.get<Position>(building);
        const Rot4 rotation = reg.get<Footprint>(building).rotation;
        const FacilityKind kind = sim.facilities().kindOf(building);
        if (kind == FacilityKind::Vat) {
            const Facility& f = reg.get<Facility>(building);
            const std::string prefix = "MechBody";
            if (f.needed > 0.0 && f.mode.compare(0, prefix.size(), prefix) == 0) {
                InsideSpot spot;
                const Def& vat = sim.defs().get(reg.get<Thing>(building).def);
                spot.x = static_cast<float>(vat.number("visual.vatBodyAt.0", 0.0));
                spot.y = static_cast<float>(vat.number("visual.vatBodyAt.1", kVatBodyY));
                spot.z = static_cast<float>(vat.number("visual.vatBodyAt.2", kVatBodyZ));
                const std::string weight = f.mode.substr(prefix.size());
                out.push_back(insidePlace(building, at, rotation, "VatBody_" + weight + "_" + std::to_string(vatStage(f.progress / f.needed)), spot));
                out.back().scale = static_cast<float>(vat.number(("visual.vatBodyScale." + weight).c_str(), 1.0));
            }
            continue;
        }
        if (kind != FacilityKind::Burial) {
            continue;
        }
        const Grave* grave = sim.burials().grave(building);
        if (!grave) {
            continue;
        }
        const Def& def = sim.defs().get(reg.get<Thing>(building).def);
        const int holds = static_cast<int>(def.number("facility.capacity", 1.0));
        if (holds < 2) {
            continue;  // a grave of one's own is dug and filled in by its own model
        }
        const bool pyre = def.number("facility.burns", 0.0) > 0.0;
        if (!pyre && grave->closed) {
            out.push_back(insidePlace(building, at, rotation, "MassGraveFilled", InsideSpot{}));
            continue;  // nothing under the earth is drawn
        }
        if (pyre && grave->burning) {
            out.push_back(insidePlace(building, at, rotation, "PyreBurning", InsideSpot{}));
        }
        const int most = pyre ? kPyreHolds : kPitRow[0] + kPitRow[1] + kPitRow[2];
        const int lying = std::min({static_cast<int>(grave->dead.size()), holds, most});
        for (int i = 0; i < lying; ++i) {
            out.push_back(insidePlace(building, at, rotation, shroudMesh(building, i, pyre && grave->burning),
                                      pyre ? pyreSpot(building, i) : pitSpot(building, i)));
        }
    }
    return out;
}

}  // namespace colony
