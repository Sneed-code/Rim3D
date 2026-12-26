// colony::highways second pass: the parts of a highway that must bend.
//
// Straight 8 m deck pieces leave wedge gaps and saw-tooth kerbs on a 44 m loop. A real viaduct is one continuous
// box girder, so the deck, its parapets and its paint are swept along the route here as plain triangle lists. Unreal
// feeds them to a procedural or dynamic mesh; no spline mesh components are needed. Piers, gantries, lamps, signs
// and everything under the deck stay ordinary instanced pieces from HighwayGen.
//
// Also here: lane centre lines for traffic, and which pieces fall when a pier is lost.

#pragma once

#include "HighwayGen.h"

#include <array>
#include <cstdint>
#include <string>
#include <vector>

namespace colony::highways {

enum class DeckMeshRole : std::uint8_t { Asphalt, Concrete, Barrier, Paint, Steel };
inline constexpr std::size_t kDeckMeshRoleCount = 5U;
const char *deckMeshRoleName(DeckMeshRole role);

struct DeckMesh {
    std::vector<float> positions;  // x, y, z in metres
    std::vector<float> uvs;        // metres along and across, so any scan tiles at its true size
    std::vector<std::uint32_t> indices;  // counter-clockwise seen from outside

    std::size_t triangleCount() const { return indices.size() / 3U; }
};

struct RouteMesh {
    std::string routeId;
    std::array<DeckMesh, kDeckMeshRoleCount> parts;

    const DeckMesh &part(DeckMeshRole role) const { return parts[static_cast<std::size_t>(role)]; }
};

struct HighwayLane {
    std::string routeId;
    int lane = 0;          // 0 is nearest the centre line
    bool forward = true;   // false: traffic runs against the route's chainage; points are already in driving order
    double widthM = 3.5;
    double speedKmh = 80.0;
    std::vector<Vec3> points;
};

// One continuous deck per route. Where two decks run into each other the parapets open, so a car can really merge.
std::vector<RouteMesh> buildRouteMeshes(const HighwayOutput &output, const HighwayRules &rules);

std::vector<HighwayLane> buildLanes(const HighwayOutput &output, const HighwayRules &rules);

// Pieces that come down when `pierIndex` is destroyed: both spans it carried, up to but not including the next piers,
// plus everything standing on them. Sorted, always contains the pier itself.
std::vector<int> collapseWithPier(const HighwayOutput &output, int pierIndex);

Json routeMeshesToJson(const std::vector<RouteMesh> &meshes);

}  // namespace colony::highways
