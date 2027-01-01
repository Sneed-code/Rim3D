#include "ColonySim/Loose.h"

#include "ColonySim/Map.h"
#include "ColonySim/Solids.h"

#include <algorithm>
#include <cmath>

// Where loose things can lie and what stops them on the colony's map (docs/design/loose-things.md).
namespace colony::loose {

namespace {

constexpr float kPlaceStepM = 0.45f;       // a floor this little over a thing is still the one it lies on
constexpr float kPlaceWallHalfM = 0.125f;  // half a drawn wall's thickness
constexpr float kPlaceTreeHighM = 4.0f;

Block placeBox(float minX, float minY, float maxX, float maxY, float low, float high) {
    Block b;
    b.outline = {{minX, minY}, {maxX, minY}, {maxX, maxY}, {minX, maxY}};
    b.low = low;
    b.high = high;
    return b;
}

// The level whose floor lies under a point at this height, and that floor's height.
int placeLevel(const Map& map, float x, float y, float z, float& floor) {
    const CellPos at{static_cast<int>(std::floor(x)), static_cast<int>(std::floor(y)), 0};
    if (map.inBounds(at)) {
        for (const int level : {static_cast<int>(Map::kSkyLevel), static_cast<int>(Map::kDeepLevel)}) {
            if (!map.levelThere(level)) continue;
            const CellPos c{at.x, at.y, level};
            if (!map.inBounds(c) || map.terrain(c) == Terrain::Air || map.terrain(c) == Terrain::Rock) continue;
            const float top = map.heightAt(x, y, level);
            // On a floating rock, not under it; in the lair, not on the hill over it.
            const bool here = level == Map::kSkyLevel ? z > top - kPlaceStepM : z < map.landHeight(x, y) - 1.0f;
            if (std::isfinite(top) && here) {
                floor = top;
                return level;
            }
        }
        for (int level = Map::kLevels - 1; level > 0; --level) {
            if (!map.upperFloor(CellPos{at.x, at.y, level})) continue;
            const float top = map.heightAt(x, y, level);
            if (z > top - kPlaceStepM) {
                floor = top;
                return level;
            }
        }
    }
    const float land = map.landHeight(x, y);
    const float deck = map.heightAt(x, y);
    floor = z > deck - kPlaceStepM ? deck : land;  // on a bridge, or fallen under it
    return 0;
}

}  // namespace

Place mapPlace(const Map& map, std::function<float(float, float)> raise, std::function<bool(Entity)> thin,
               std::function<float(Entity, float, float)> soft) {
    Place place;
    place.ground = [&map, raise](float x, float y, float z) {
        float floor = 0.0f;
        const int level = placeLevel(map, x, y, z, floor);
        return level == 0 && raise ? floor + raise(x, y) : floor;
    };
    place.blocks = [&map, thin, soft](float minX, float minY, float maxX, float maxY, float z, std::vector<Block>& out) {
        float floorHere = 0.0f;
        const int level = placeLevel(map, (minX + maxX) * 0.5f, (minY + maxY) * 0.5f, z, floorHere);
        const int x0 = std::max(static_cast<int>(std::floor(minX)), 0);
        const int y0 = std::max(static_cast<int>(std::floor(minY)), 0);
        const int x1 = std::min(static_cast<int>(std::floor(maxX)), map.width() - 1);
        const int y1 = std::min(static_cast<int>(std::floor(maxY)), map.height() - 1);
        std::vector<int> plates;
        for (int cy = y0; cy <= y1; ++cy) {
            for (int cx = x0; cx <= x1; ++cx) {
                const CellPos c{cx, cy, level};
                if (!map.inBounds(c)) continue;
                const float x = static_cast<float>(cx);
                const float y = static_cast<float>(cy);
                if (map.terrain(c) == Terrain::Rock) {
                    // Drawn a little inside its cells here and there: what lies against it may sink into the drawn face's
                    // hollows, never stick out of its far side.
                    out.push_back(placeBox(x, y, x + 1.0f, y + 1.0f, floorHere - 2.0f, floorHere + 6.0f));
                    continue;
                }
                float stemX = 0.0f;
                float stemY = 0.0f;
                float stem = 0.0f;
                if (map.trunkAt(c, stemX, stemY, stem)) {
                    Block trunk;
                    for (int i = 0; i < 8; ++i) {
                        const float turned = static_cast<float>(i) * 0.785398f;
                        trunk.outline.push_back({stemX + std::cos(turned) * stem, stemY + std::sin(turned) * stem});
                    }
                    trunk.low = floorHere - 1.0f;
                    trunk.high = floorHere + kPlaceTreeHighM;
                    out.push_back(std::move(trunk));
                }
                const Entity building = map.buildingAt(c);
                if (building != kNoEntity && soft && soft(building, x + 0.5f, y + 0.5f) >= 0.0f) {
                    // Bedding: a quarter of a metre at a time, each as high as it is there.
                    for (int part = 0; part < 16; ++part) {
                        const float px = x + 0.25f * static_cast<float>(part % 4);
                        const float py = y + 0.25f * static_cast<float>(part / 4);
                        if (px < maxX && px + 0.25f > minX && py < maxY && py + 0.25f > minY) {
                            const float top = soft(building, px + 0.125f, py + 0.125f);
                            if (top > 0.01f) {
                                out.push_back(placeBox(px, py, px + 0.25f, py + 0.25f, floorHere - 0.5f, floorHere + top));
                            }
                        }
                    }
                    continue;
                }
                const std::vector<int>& here = map.solids().platesInCell(c);
                for (const int index : here) {
                    if (std::find(plates.begin(), plates.end(), index) != plates.end()) continue;
                    plates.push_back(index);
                    const SolidPlate& plate = map.solids().plate(index);
                    const float foot = map.heightAt((plate.minX + plate.maxX) * 0.5f, (plate.minY + plate.maxY) * 0.5f, level);
                    Block block;
                    for (size_t i = 0; i < plate.corners; ++i) block.outline.push_back({plate.x[i], plate.y[i]});
                    // What stands on the ground reaches into it: nothing slips under a rug's edge or a sunk foot.
                    block.low = foot + (plate.zMin < 0.06f ? -0.5f : plate.zMin);
                    block.high = foot + plate.zMax;
                    out.push_back(std::move(block));
                }
                if (building == kNoEntity || !here.empty()) continue;
                const Passage passage = map.passage(c);
                const float tall = static_cast<float>(map.obstacleDm(c)) * 0.1f;
                if (passage == Passage::Open || (passage == Passage::Door && tall < 1.0f)) continue;  // an open door
                const float low = floorHere - 0.5f;
                const float high = floorHere + (tall > 0.05f ? tall : 1.0f);
                if (passage == Passage::Blocked && !(thin && thin(building))) {
                    out.push_back(placeBox(x + 0.04f, y + 0.04f, x + 0.96f, y + 0.96f, low, high));  // a big machine
                    continue;
                }
                // A wall or a door: a thin plate through the middle, towards each neighbour that goes on.
                const auto goesOn = [&map, level](int nx, int ny) {
                    const CellPos n{nx, ny, level};
                    return map.inBounds(n) && (map.passage(n) != Passage::Open || map.terrain(n) == Terrain::Rock);
                };
                const bool west = goesOn(cx - 1, cy);
                const bool east = goesOn(cx + 1, cy);
                const bool south = goesOn(cx, cy - 1);
                const bool north = goesOn(cx, cy + 1);
                const float midX = x + 0.5f;
                const float midY = y + 0.5f;
                const bool along = west || east;
                const bool across = south || north;
                if (along || !across) {
                    out.push_back(placeBox(west ? x : midX - kPlaceWallHalfM, midY - kPlaceWallHalfM, east ? x + 1.0f : midX + kPlaceWallHalfM,
                                           midY + kPlaceWallHalfM, low, high));
                }
                if (across && (passage != Passage::Door || !along)) {
                    out.push_back(placeBox(midX - kPlaceWallHalfM, south ? y : midY - kPlaceWallHalfM, midX + kPlaceWallHalfM,
                                           north ? y + 1.0f : midY + kPlaceWallHalfM, low, high));
                }
            }
        }
    };
    return place;
}

}  // namespace colony::loose
