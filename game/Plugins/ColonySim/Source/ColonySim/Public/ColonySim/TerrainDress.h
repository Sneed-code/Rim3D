#pragma once

#include "ColonySim/Api.h"
#include "ColonySim/Grid.h"
#include "ColonySim/TerrainRules.h"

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

class COLONY_API TerrainDress {
public:
    static constexpr int kChunk = 32;
    void build(const Map& map, const TerrainRules& rules, uint64_t seed);
    void refresh(const Map& map);
    // True when this map is dressed (192 m or more, with the rules loaded); false leaves the land drawn as before.
    bool dressed() const { return !cover_.empty(); }
    int chunksX() const { return nx_; }
    int chunksY() const { return ny_; }
    const std::vector<TerrainPiece>& chunk(int cx, int cy) const { return chunks_[slot(cx, cy)].pieces; }
    uint32_t chunkVersion(int cx, int cy) const { return chunks_[slot(cx, cy)].version; }
    const std::vector<std::string>& pieceNames() const { return rules_.names; }
    CellCover cover(CellPos c) const;
    int habitat(const std::string& plant) const;
    float commonality(int habitatIndex, CellCover weights) const;

private:
    struct Chunk {
        std::vector<TerrainPiece> pieces;
        uint32_t version = 0;
    };
    size_t slot(int cx, int cy) const { return static_cast<size_t>(cy * nx_ + cx); }
    void rebuild(const Map& map, int cx, int cy);
    TerrainRules rules_;
    int nx_ = 0, ny_ = 0, width_ = 0, height_ = 0;
    uint64_t seed_ = 0, revision_ = 0;
    std::vector<Chunk> chunks_;
    std::vector<CellCover> cover_;
};

} // namespace colony
