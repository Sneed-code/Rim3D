// Sea coasts on generated maps (docs/design/coast-farms.md): beach, dunes, lagoon, reef crest and fore reef, laid
// on the land along one side of the map from the TerrainRules "coast" numbers.
#include "ColonySim/Map.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>

namespace colony {

namespace {

uint64_t coastHash(uint64_t seed, int64_t x, int64_t y, uint64_t salt) {
    uint64_t h = seed ^ (salt * 0x9E3779B97F4A7C15ULL);
    h ^= static_cast<uint64_t>(x) * 0xBF58476D1CE4E5B9ULL;
    h = (h ^ (h >> 31)) * 0x94D049BB133111EBULL;
    h ^= static_cast<uint64_t>(y) * 0xD6E8FEB86659FD93ULL;
    h = (h ^ (h >> 29)) * 0xBF58476D1CE4E5B9ULL;
    return h ^ (h >> 32);
}

float coastLattice(uint64_t seed, int64_t x, int64_t y, uint64_t salt) {
    return static_cast<float>(coastHash(seed, x, y, salt) >> 40) / static_cast<float>(1ULL << 24);
}

constexpr float kCoastStackDepth = 0.25f;  // how far into a range (0..1) its rock must be to stand in the sea

float coastSmooth(float t) { return t * t * (3.0f - 2.0f * t); }

float coastClamp01(float v) { return std::clamp(v, 0.0f, 1.0f); }

// Value noise 0..1 with cells `span` metres wide.
float coastNoise(uint64_t seed, float x, float y, float span, uint64_t salt) {
    const float gx = x / span;
    const float gy = y / span;
    const float fx = std::floor(gx);
    const float fy = std::floor(gy);
    const auto x0 = static_cast<int64_t>(fx);
    const auto y0 = static_cast<int64_t>(fy);
    const float tx = coastSmooth(gx - fx);
    const float ty = coastSmooth(gy - fy);
    const float a = coastLattice(seed, x0, y0, salt);
    const float b = coastLattice(seed, x0 + 1, y0, salt);
    const float c = coastLattice(seed, x0, y0 + 1, salt);
    const float d = coastLattice(seed, x0 + 1, y0 + 1, salt);
    return (a + (b - a) * tx) + ((c + (d - c) * tx) - (a + (b - a) * tx)) * ty;
}

}  // namespace

MapCoast::Here MapCoast::at(float x, float y) const {
    Here h;
    if (!on) {
        h.s = -1.0e9f;
        return h;
    }
    const float px = x - midX;
    const float py = y - midY;
    const float along = -px * dirY + py * dirX;  // metres along the shore
    // Bays and headlands, then small coves, shift the shoreline in and out.
    const float bay = (coastNoise(seed, x, y, baySpanM, 11) - 0.5f) * 2.0f * bayM;
    const float cove = (coastNoise(seed, x, y, coveSpanM, 12) - 0.5f) * 2.0f * coveM;
    h.s = px * dirX + py * dirY - shoreAt + bay + cove;
    // Widths change slowly along the shore.
    const float wBeach = coastNoise(seed, along, 0.0f, widthSpanM, 13);
    const float wLagoon = coastNoise(seed, along, 0.0f, widthSpanM * 1.7f, 14);
    const float wReef = coastNoise(seed, along, 0.0f, widthSpanM * 0.8f, 15);
    // Rocky and reef stretches fade in and out over a short way along the shore, so the ground has no step.
    h.rockyAmt = rockyShare <= 0.0f ? 0.0f
                                    : coastSmooth(coastClamp01((coastNoise(seed, along, 0.0f, rockySpanM, 16) - (1.0f - rockyShare) + 0.05f) / 0.1f));
    h.rocky = h.rockyAmt > 0.5f;
    h.beachW = beachMinM + (beachMaxM - beachMinM) * wBeach;
    h.beachW += (std::max(2.0f, beachMinM * 0.35f) - h.beachW) * h.rockyAmt;
    h.lagoonW = lagoonMinM + (lagoonMaxM - lagoonMinM) * wLagoon;
    h.lagoonDepth = lagoonDepthMinM + (lagoonDepthMaxM - lagoonDepthMinM) * coastNoise(seed, x, y, 40.0f, 17);
    h.reefW = reefMinM + (reefMaxM - reefMinM) * wReef;
    h.dune = 0.25f + 0.75f * coastNoise(seed, along, h.s, duneSpanM, 20);
    h.reefAmt = h.reefW <= 0.0f ? 0.0f
                                : coastSmooth(coastClamp01((coastNoise(seed, along, 0.0f, reefPassSpanM, 18) - reefPassShare + 0.04f) / 0.08f));
    h.reef = h.reefAmt > 0.5f;
    const float s = h.s;
    if (s < -(h.beachW + backM)) {
        h.zone = CoastZone::Inland;
    } else if (s < -(h.beachW + duneWidthM)) {
        h.zone = CoastZone::Back;
    } else if (s < -h.beachW) {
        h.zone = h.rocky ? CoastZone::Back : CoastZone::Dune;
    } else if (s < 0.0f) {
        h.zone = s > -wrackM - 0.35f * h.beachW && s < -0.35f * h.beachW ? CoastZone::Wrack : CoastZone::Beach;
    } else if (s < h.lagoonW) {
        h.zone = CoastZone::Lagoon;
    } else if (h.reef && s < h.lagoonW + h.reefW) {
        h.zone = CoastZone::ReefCrest;
    } else {
        const float depth = h.reef ? reefDepthM + (s - h.lagoonW - h.reefW) * foreGrade : h.lagoonDepth + (s - h.lagoonW) * foreGrade;
        h.zone = h.reef && depth < seaDepthM * 0.85f ? CoastZone::ForeReef : CoastZone::Deep;
    }
    return h;
}

float MapCoast::ground(const Here& h, float land) const {
    if (!on || h.zone == CoastZone::Inland) {
        return land;
    }
    const float s = h.s;
    if (s < 0.0f) {
        const float in = -s;  // metres inland of the waterline
        const float steep = 1.0f + 1.2f * h.rockyAmt;
        // A straight foreshore through the waterline, eased up into the beach top.
        const float grade = std::min(foreshoreGrade * steep, 0.8f * beachTopM / h.beachW);
        const float beach = waterTable + grade * in + (beachTopM - grade * h.beachW) * coastSmooth(coastClamp01(steep * in / h.beachW));
        if (in <= h.beachW) {
            return beach;
        }
        const float past = in - h.beachW;
        float target = waterTable + beachTopM + past * backGrade;
        if (past < duneWidthM) {
            const float bump = std::sin(3.14159265f * past / duneWidthM);
            target += duneM * bump * h.dune * (1.0f - h.rockyAmt);
        }
        const float blend = coastSmooth(coastClamp01(past / backM));
        // Low ground behind the beach is lifted to the beach line, high ground eased down to it.
        return target + (land - target) * blend;
    }
    float depth = 0.0f;
    // Under the water the foreshore runs on at the same grade and levels out to the lagoon floor; `lagoonEnd` is the
    // depth where the lagoon ends, which the crest, pass and fore reef start from.
    const float settle = std::max(0.05f, h.lagoonDepth) / foreshoreGrade;
    const float lagoonEnd = h.lagoonDepth * (1.0f - std::exp(-std::max(0.0f, h.lagoonW) / settle));
    if (s < h.lagoonW) {
        depth = h.lagoonDepth * (1.0f - std::exp(-s / settle));
    } else if (s < h.lagoonW + h.reefW) {
        // The crest rises from the lagoon floor and falls off its sea side; in a pass the floor runs on and drops.
        const float u = (s - h.lagoonW) / h.reefW;
        const float edge = coastSmooth(coastClamp01(std::min(u, 1.0f - u) * 4.0f));
        const float crest = lagoonEnd + (reefDepthM - lagoonEnd) * edge;
        const float pass = std::min(seaDepthM, lagoonEnd + (s - h.lagoonW) * foreGrade);
        depth = pass + (crest - pass) * h.reefAmt;
    } else {
        const float foreStart = h.lagoonW + h.reefW;
        const float passDepth = std::min(seaDepthM, lagoonEnd + (s - h.lagoonW) * foreGrade);
        const float reefDepth = std::min(seaDepthM, reefDepthM + (s - foreStart) * foreGrade);
        depth = passDepth + (reefDepth - passDepth) * h.reefAmt;
    }
    return std::min(land, waterTable - depth);
}

MapCoast mapCoastFor(const MapCoast& shape, float deg, float share, float keepMiddleM, int width, int height, uint64_t seed,
                     bool reefs, float coolShelfShare) {
    MapCoast c = shape;
    c.on = shape.on && deg == deg && share > 0.0f;
    if (!c.on) {
        return c;
    }
    if (!reefs) {
        // Cool sea: no reef crest, no fore reef, and the lagoon shrinks to a wading shelf.
        c.reefMinM = 0.0f;
        c.reefMaxM = 0.0f;
        c.lagoonMinM *= coolShelfShare;
        c.lagoonMaxM *= coolShelfShare;
    }
    const float rad = deg * 3.14159265f / 180.0f;
    c.dirX = std::cos(rad);
    c.dirY = std::sin(rad);
    c.midX = static_cast<float>(width) * 0.5f;
    c.midY = static_cast<float>(height) * 0.5f;
    c.seed = seed ^ 0x636F617374ULL;
    // The middle's extent along dir; the shore sits so about `share` of the map is past it, never near the middle.
    const float extent = 0.5f * (static_cast<float>(width) * std::fabs(c.dirX) + static_cast<float>(height) * std::fabs(c.dirY));
    // On small maps the kept middle gives way so some sea is still on the map (55% of the way to the edge at most).
    const float keep = std::min(keepMiddleM + c.bayM + c.coveM + c.beachMaxM, 0.55f * extent);
    c.shoreAt = std::max(keep, extent * (1.0f - 2.0f * std::clamp(share, 0.0f, 0.45f)));
    return c;
}

// Lays the coast on the generated land: every cell but range rock gets the coast's ground and the terrain its height
// gives (deep water, shallows, sand; rough stone on rocky shores). Run after the land is shaped, before wetlands.
void Map::shapeCoast() {
    if (!coast_.on) {
        return;
    }
    const float deepBelow = waterTable_ - 1.5f;
    const float sandBelow = waterTable_ + 1.2f;
    for (int y = 0; y < height_; ++y) {
        for (int x = 0; x < width_; ++x) {
            const size_t i = static_cast<size_t>(y) * static_cast<size_t>(width_) + static_cast<size_t>(x);
            const MapCoast::Here h = coast_.at(static_cast<float>(x), static_cast<float>(y));
            if (h.zone == CoastZone::Inland) {
                continue;
            }
            if (terrain_[i] == Terrain::Rock) {
                // Range rock stands as headlands and sea stacks; a bare hilltop's rock is worn down with the land.
                // In the sea only the range's thick body stands; its thin fringes are worn away.
                if (!mountainDepth_.empty() && mountainDepth_[i] >= (h.s > 0.0f ? kCoastStackDepth : 0.0f)) {
                    continue;
                }
                terrain_[i] = Terrain::Soil;
                roof_[i] = Roof::None;
                if (!rockHeight_.empty()) {
                    rockHeight_[i] = kRockBlockM;
                }
            }
            // Rivers and lakes keep their beds through the beach, so a river still runs out to sea.
            const bool wet = terrain_[i] == Terrain::Water || terrain_[i] == Terrain::ShallowWater || terrain_[i] == Terrain::Marsh;
            const float shaped = coast_.ground(h, groundHeight_[i]);
            const float g = wet && h.s < 0.0f ? std::min(shaped, groundHeight_[i]) : shaped;
            groundHeight_[i] = g;
            if (g < deepBelow) {
                terrain_[i] = Terrain::Water;
            } else if (g < waterTable_) {
                terrain_[i] = Terrain::ShallowWater;
            } else if (h.s < 0.0f && h.s >= -h.beachW && h.rocky) {
                terrain_[i] = Terrain::RoughStone;
            } else if (wet && terrain_[i] == Terrain::Marsh) {
                // a marsh behind the beach stays marsh
            } else if (g < sandBelow) {
                terrain_[i] = Terrain::Sand;
            } else if (terrain_[i] == Terrain::Sand || terrain_[i] == Terrain::ShallowWater || terrain_[i] == Terrain::Water) {
                terrain_[i] = Terrain::Soil;  // a lake filled in behind the beach
            }
            if (!flow_.empty() && h.s > 0.0f) {
                flow_[i * 2] = 0;  // the sea is still; a river's current stops at its mouth
                flow_[i * 2 + 1] = 0;
            }
            if (!flowing_.empty() && h.s > 0.0f) {
                flowing_[i] = 0;  // no watermill in the still sea
            }
        }
    }
}

}  // namespace colony
