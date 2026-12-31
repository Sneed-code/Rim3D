#pragma once

#include "ColonySim/Api.h"
#include "ColonySim/Grid.h"
#include "ColonySim/TerrainRules.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace colony {

class Map;

struct TerrainPiece {
    uint16_t kind;
    uint8_t flags, moss, wet, weather, tint, pad;
    float x, y, z, yawDeg, sx, sy, sz;
    float leanDeg = 0;  // local X rotation in degrees before yaw
    bool operator==(const TerrainPiece&) const = default;
};

struct CellCover {
    uint8_t bareRock, scree, moss, fern, grass, wet;
    bool operator==(const CellCover&) const = default;
};

struct SurfaceBlend {
    static constexpr size_t kMaxVariants = 8;
    uint8_t count = 0;
    std::array<uint8_t, kMaxVariants> weights{};

    uint8_t dominant() const {
        uint8_t best = 0;
        for (uint8_t i = 1; i < count; ++i) {
            if (weights[i] > weights[best]) {
                best = i;
            }
        }
        return best;
    }

    int activeCount(uint8_t minWeight = 16) const {
        int active = 0;
        for (uint8_t i = 0; i < count; ++i) {
            if (weights[i] >= minWeight) {
                ++active;
            }
        }
        return active;
    }

    bool operator==(const SurfaceBlend&) const = default;
};

class COLONY_API TerrainDress {
public:
    static constexpr int kChunk = 32;
    // green: how thickly plants grow here (a biome's plantDensity, 0 to 1); it thins the plants on the rock.
    void build(const Map& map, const TerrainRules& rules, uint64_t seed, float green = 1.0f);
    void refresh(const Map& map);
    // True when this map is dressed (192 m or more, with the rules loaded); false leaves the land drawn as before.
    bool dressed() const { return !cover_.empty(); }
    int chunksX() const { return nx_; }
    int chunksY() const { return ny_; }
    const std::vector<TerrainPiece>& chunk(int cx, int cy) const { return chunks_[slot(cx, cy)].pieces; }
    uint32_t chunkVersion(int cx, int cy) const { return chunks_[slot(cx, cy)].version; }
    const std::vector<std::string>& pieceNames() const { return rules_.names; }
    CellCover cover(CellPos c) const;
    const std::vector<std::string>& surfaceVariants(TerrainSurface surface) const;
    SurfaceBlend surfaceBlend(TerrainSurface surface, CellPos c) const;
    TerrainSurface cellSurface(const Map& map, CellPos c) const;
    // How high the rock is drawn over a cell corner (metres, world height), where rock or a tunnel's roof touches it: the
    // rock's top, but climbing from a natural wall's foot as a steep slope behind the scanned cliffs instead of a sheer
    // face on the cell edges. NaN where no rock touches the corner. Looks only: what blocks stays the cells'.
    float rockSkin(int x, int y) const;
    // The rock's drawn top at a point of a rock cell (or over a tunnel): one smooth curve like the ground's (GroundCurve.h),
    // straight along the mass's edge, where its faces and the ground meet it. Works on maps with no dressing too.
    float rockTop(const Map& map, float x, float y) const;
    float rockCorner(const Map& map, int x, int y) const;  // the corner height it is made from
    // Whether the scanned cliffs dress this map's natural walls, and which rock they are of ("granite"): one per map,
    // inland and on the coast.
    bool naturalCliffs() const { return rock_ >= 0; }
    std::string rockName() const { return rock_ >= 0 ? rules_.cliffs.rocks[static_cast<size_t>(rock_)].first : std::string(); }
    // That rock's colour (linear red, green, blue) and how far the scans' own colours are pulled to it (0 to 1).
    std::array<float, 4> rockLook() const {
        return rock_ >= 0 ? rules_.cliffs.looks[static_cast<size_t>(rock_)] : std::array<float, 4>{0.3f, 0.3f, 0.3f, 0.0f};
    }
    int habitat(const std::string& plant) const;
    float commonality(int habitatIndex, CellCover weights) const;

private:
    struct Chunk {
        std::vector<TerrainPiece> pieces;
        uint32_t version = 0;
    };
    size_t slot(int cx, int cy) const { return static_cast<size_t>(cy * nx_ + cx); }
    void rebuild(const Map& map, int cx, int cy);
    void cliffs(const Map& map, int cx, int cy, std::vector<TerrainPiece>& out);
    TerrainRules rules_;
    int nx_ = 0, ny_ = 0, width_ = 0, height_ = 0;
    uint64_t seed_ = 0, revision_ = 0;
    std::vector<Chunk> chunks_;
    std::vector<CellCover> cover_;
    float green_ = 1.0f;
    int rock_ = -1;             // index into rules_.cliffs.rocks
    std::vector<float> skin_;  // (width_ + 1) x (height_ + 1)
};

} // namespace colony
