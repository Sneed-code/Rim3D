#include "ColonySim/Footfall.h"

#include "ColonySim/Floors.h"
#include "ColonySim/Map.h"
#include "ColonySim/Sim.h"
#include "ColonySim/Weather.h"

#include <algorithm>
#include <cmath>

namespace colony {

const char* footSprayName(FootSpray spray) {
    switch (spray) {
        case FootSpray::Dust: return "dust";
        case FootSpray::Sand: return "sand";
        case FootSpray::Mud: return "mud";
        case FootSpray::Snow: return "snow";
        case FootSpray::Water: return "water";
        default: return "none";
    }
}

Footfall footfall(const FootGround& ground, float speed, float massKg, float drop) {
    Footfall out;
    // A walk barely stirs the ground, a run does, a sprint or a hard landing throws it.
    const float weight = std::clamp(std::sqrt(std::max(massKg, 1.0f) / 70.0f), 0.3f, 3.0f);
    const float force = std::clamp((speed - 1.0f) / 6.0f, 0.0f, 1.2f) + std::clamp(drop / 6.0f, 0.0f, 1.5f);
    if (ground.water > 0.03f || ground.puddle > 0.35f) {
        // Wading deeper than the knee pushes the water, it doesn't splash.
        if (ground.water > 0.6f && drop < 1.0f) return out;
        out.spray = FootSpray::Water;
        out.strength = weight * (0.25f + force);
    } else if (ground.snow > 8.0f && !ground.indoors) {
        out.spray = FootSpray::Snow;
        out.strength = weight * (0.1f + force) * std::clamp(ground.snow / 40.0f, 0.35f, 1.0f);
    } else if (ground.kind == FootGround::Kind::Mud || (ground.kind == FootGround::Kind::Earth && ground.wet > 0.55f)) {
        out.spray = FootSpray::Mud;
        out.strength = weight * force * (ground.kind == FootGround::Kind::Mud ? 1.0f : 0.6f);
    } else if (ground.kind == FootGround::Kind::Hard) {
        // Swept floors and bare stone: only a hard landing knocks dust out of them.
        out.spray = FootSpray::Dust;
        out.strength = ground.wet < 0.3f && drop > 3.0f ? weight * force * 0.4f : 0.0f;
    } else {
        out.spray = ground.kind == FootGround::Kind::Sand ? FootSpray::Sand : FootSpray::Dust;
        out.strength = weight * force * (1.0f - std::clamp(ground.wet / 0.55f, 0.0f, 1.0f));
    }
    if (out.strength < 0.12f) return Footfall{};
    out.strength = std::min(out.strength, 3.0f);
    return out;
}

FootGround footGround(const Sim& sim, float x, float y, int level) {
    FootGround g;
    const Map& map = sim.map();
    const CellPos cell{static_cast<int>(std::floor(x)), static_cast<int>(std::floor(y)), level};
    if (!map.inBounds(cell)) return g;
    g.indoors = !sim.weather().outdoors(cell);
    g.wet = g.indoors ? 0.0f : sim.weather().effects().wetness;
    g.snow = sim.weather().snowDepth(cell);
    g.water = map.waterDepthAt(x, y, level);
    if (sim.floors().at(cell).valid()) {
        g.kind = FootGround::Kind::Hard;
        return g;
    }
    switch (map.terrain(cell)) {
        case Terrain::Sand: g.kind = FootGround::Kind::Sand; break;
        case Terrain::Marsh:
        case Terrain::Mud: g.kind = FootGround::Kind::Mud; break;
        case Terrain::Rock:
        case Terrain::RoughStone:
        case Terrain::UpperFloor: g.kind = FootGround::Kind::Hard; break;
        default: break;
    }
    return g;
}

}  // namespace colony
