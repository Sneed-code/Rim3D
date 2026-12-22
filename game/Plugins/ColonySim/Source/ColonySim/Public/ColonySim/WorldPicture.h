#pragma once

#include "ColonySim/Api.h"
#include "ColonySim/World.h"

#include <cstdint>
#include <vector>

namespace colony {

// The planet as seen from orbit: natural coasts, shaded relief, forests, deserts, reefs and rivers, with a faint
// hexagon grid (docs/design/world-map.md "The picture"). One painter for the game's world screen and for simrun's
// previews. Looks only: nothing in the sim reads it, so it may use any float maths.
//
// Pointy-top hexagons one unit wide; a tile's middle is at (x + 0.5 + half a unit in odd rows, r + y * sqrt(3) / 2).
//
// Use: make it, call liftRow for every row, then paintRow for every row. Rows of one kind may run on many threads.
class COLONY_API WorldPicture {
public:
    WorldPicture(const World& world, int pixelsPerTile);

    int width() const { return picW_; }
    int height() const { return picH_; }

    void liftRow(int row);
    // Writes width() * 4 bytes, blue green red alpha; clear past the map's ragged edge. `dim`, when given, has a flag
    // per tile: tiles drawn greyed and dark (a new game's tiles that can't be settled).
    void paintRow(int row, uint8_t* bgra, const uint8_t* dim = nullptr) const;

private:
    struct Look {  // the tiles' values read smoothly at a point
        float land = -1.0f;   // 1 land .. -1 sea
        float metres = 0.0f;  // land height
        float depth = 0.0f;   // sea depth 0..1
        float hills = 0.0f;   // 0 flat .. 1 impassable
        float warmth = 0.0f;  // yearly mean, degrees C
        float rain = 0.0f;    // mm a year
        float r = 0.0f, g = 0.0f, b = 0.0f;
        float green = 0.0f;   // forest cover 0..1
    };
    Look lookAt(float u, float v) const;
    int tileAt(float u, float v, float& dx, float& dy) const;
    float coast(const Look& look, float u, float v) const;  // over 0: land
    float mountain(float u, float v, float amount) const;
    void makeLooks(const World& world);
    void stampRivers(const World& world);
    void stampLine(float u0, float v0, float u1, float v1, float width);

    int tilesW_ = 0;
    int tilesH_ = 0;
    int perTile_ = 0;
    int picW_ = 0;
    int picH_ = 0;
    int looksW_ = 0;
    int looksH_ = 0;
    uint32_t seed_ = 0;
    std::vector<uint8_t> water_;    // per tile
    std::vector<uint8_t> lake_;     // per tile
    std::vector<Look> looks_;       // kLooksPerTile samples a tile each way
    std::vector<float> river_;      // per pixel: 1 in the middle of a river .. 0 at its valley's edge
    std::vector<float> lift_;       // per pixel: height, in tile widths
};

}  // namespace colony
