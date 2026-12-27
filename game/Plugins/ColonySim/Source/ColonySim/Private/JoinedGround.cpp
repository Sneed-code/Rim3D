// The ground and trees of a tile of the joined world (docs/design/joined-world.md): cut out of the land the colony's horizon
// draws, so walking onto it changes nothing underfoot or in view.
#include "ColonySim/Map.h"
#include "ColonySim/OuterLand.h"
#include "ColonySim/Plants.h"
#include "ColonySim/Random.h"

#include <algorithm>
#include <cmath>
#include <limits>
#include <vector>

namespace colony {

void Map::raiseVolcano(const VolcanoShape& shape) {
    volcano_ = shape;
    if (!shape.on) {
        return;
    }
    for (int y = 0; y < height_; ++y) {
        for (int x = 0; x < width_; ++x) {
            const VolcanoShape::Here h = shape.at(static_cast<float>(x), static_cast<float>(y));
            if (h.own <= 0.0f && h.rise <= 0.0f) {
                continue;
            }
            const size_t i = static_cast<size_t>(y) * static_cast<size_t>(width_) + static_cast<size_t>(x);
            groundHeight_[i] += (shape.ground - groundHeight_[i]) * h.own + h.rise;
            const bool wet = terrain_[i] == Terrain::Water || terrain_[i] == Terrain::ShallowWater || terrain_[i] == Terrain::Marsh;
            if (h.bare > 0.5f) {
                terrain_[i] = Terrain::RoughStone;
            } else if (h.own > 0.2f && (terrain_[i] == Terrain::Rock || wet || terrain_[i] == Terrain::Sand)) {
                terrain_[i] = Terrain::Soil;
            }
            if (h.own > 0.2f) {
                roof_[i] = Roof::None;
            }
        }
    }
}

void Map::cutFromLand(const OuterLand& land, int landX, int landY) {
    constexpr float kTable = 13.2f;  // the generator's water table (kWaterBelow of kMapGenMaxHeight)
    worldGenerated_ = true;
    volcano_ = land.settings().volcano;
    volcano_.x -= static_cast<float>(landX);
    volcano_.y -= static_cast<float>(landY);
    // This tile's own water table: its lowest water (the sea's, on the coast), or just under its lowest dry ground.
    float lowestWater = std::numeric_limits<float>::max();
    float lowestGround = std::numeric_limits<float>::max();
    std::vector<OuterLandPoint> points;
    points.reserve(groundHeight_.size());
    for (int y = 0; y < height_; ++y) {
        for (int x = 0; x < width_; ++x) {
            const OuterLandPoint p = land.at(landX + x, landY + y);
            lowestGround = std::min(lowestGround, p.ground);
            if (p.hasWater() && p.ground < p.waterLevel) {
                lowestWater = std::min(lowestWater, p.waterLevel);
            }
            points.push_back(p);
        }
    }
    waterTable_ = lowestWater < std::numeric_limits<float>::max() ? lowestWater : std::min(kTable, lowestGround - 1.0f);
    for (int y = 0; y < height_; ++y) {
        for (int x = 0; x < width_; ++x) {
            const size_t i = static_cast<size_t>(y) * static_cast<size_t>(width_) + static_cast<size_t>(x);
            // A cell's height is its corner's (heightAt), so the land is read there and the two meet to the millimetre.
            const OuterLandPoint& p = points[i];
            float ground = p.ground;
            Terrain t = Terrain::Soil;
            if (p.hasWater() && p.ground < p.waterLevel) {
                const bool deep = p.waterLevel - p.ground > kOuterDeepWaterM;
                t = deep ? Terrain::Water : Terrain::ShallowWater;
                if (std::fabs(p.waterLevel - waterTable_) > 0.02f) {
                    // Water off the table (a river running down from higher land): it stands a fixed depth over its bed here.
                    ground = p.waterLevel - (deep ? kHandDeepM : kHandShallowM);
                }
            } else if (p.rock > 0.5f && p.rockTop > 0.5f * kRockBlockM) {
                t = Terrain::Rock;
                roof_[i] = Roof::Thick;
                ground = p.ground - p.rockTop;
                if (p.rockTop > kRockBlockM) {
                    setRockHeight(CellPos{x, y, 0}, p.rockTop);
                }
            } else if (p.sand > 0.5f) {
                t = Terrain::Sand;
            } else if (p.gravel > 0.5f) {
                t = Terrain::RoughStone;
            }
            groundHeight_[i] = ground;
            terrain_[i] = t;
        }
    }
}

void Plants::followLand(const OuterLand& land, int landX, int landY) {
    std::vector<size_t> trees;
    double total = 0.0;
    for (size_t k = 0; k < kinds_.size(); ++k) {
        if (kinds_[k].isTree && kinds_[k].commonality > 0.0) {
            trees.push_back(k);
            total += kinds_[k].commonality;
        }
    }
    for (int y = 0; y < map_.height(); ++y) {
        for (int x = 0; x < map_.width(); ++x) {
            const CellPos c{x, y, 0};
            const size_t i = indexOf(c);
            uint32_t variant = 0;
            const bool tree = !trees.empty() && fertility_[i] > 0.0f && land.treeAt(landX + x, landY + y, &variant);
            if (!tree) {
                if (kind_[i] != 0 && kinds_[static_cast<size_t>(kind_[i]) - 1].isTree) {
                    set(i, 0, 0, 0);
                }
                continue;
            }
            // The kind and size from the same roll the far drawing picks its tree by.
            double pick = static_cast<double>(variant & 0xFFFFU) / 65536.0 * total;
            size_t chosen = trees.back();
            for (const size_t k : trees) {
                if (pick < kinds_[k].commonality) {
                    chosen = k;
                    break;
                }
                pick -= kinds_[k].commonality;
            }
            const uint32_t growth = kPlantFullGrowth / 2 + static_cast<uint32_t>((variant >> 16) % (kPlantFullGrowth / 2));
            const double hours = static_cast<double>(growth) / kinds_[chosen].growthPerHour * 24.0 / 13.0 / growthTuning_;
            const uint32_t age = std::min(static_cast<uint32_t>(hours), kinds_[chosen].lifespanHours / 2);
            set(i, static_cast<uint16_t>(chosen + 1), growth, age);
        }
    }
}

}  // namespace colony
