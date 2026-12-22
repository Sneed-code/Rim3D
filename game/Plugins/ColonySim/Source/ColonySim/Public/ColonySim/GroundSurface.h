#pragma once

// The ground's look after rain and feet: puddles that fill in hollows and ruts while it rains and dry after, and tracks
// worn in by walking (docs/design/ground-surface.md). Purely cosmetic: none of it is sim state, it is not saved and it
// changes nothing in the game. Unreal owns one, feeds it the rain, the temperature and where pawns step, and draws it
// through a small per-cell texture the terrain material reads. Plain C++ here so it is tested with the sim.

#include "ColonySim/Api.h"

#include <cstdint>
#include <vector>

namespace colony {

class Floors;
class Map;

// What a cell's ground does with water. None never holds any (open water, rock, walls); Hard (rough stone, laid floors)
// holds puddles but takes no tracks.
enum class SurfaceKind : uint8_t { None, Soil, Sand, Mud, Marsh, Hard };
inline constexpr int kSurfaceKindCount = 6;

// Numbers in data/look.json "groundSurface" (ours: RimWorld has no puddles or tracks). Defaults match the file.
struct GroundSurfaceTuning {
    // Rain at weather rainRate 1 (a thunderstorm), millimetres an hour. Rain (0.5) is half of it.
    float rainMmPerHour = 20.0f;
    // Hollows gather the rain that runs off the ground around them: a full-depth hollow fills this many times faster.
    float runoffGain = 3.0f;
    // The deepest a puddle gets, metres, and the small bumps of flat ground (value noise, metres either way, over
    // bumps of microCellM metres), so flat ground gets scattered puddles too.
    float maxHollowM = 0.12f;
    float microReliefM = 0.03f;
    float microCellM = 3.0f;
    // Worn tracks sink into ruts this deep at full wear, metres (they hold puddles like the reference photos).
    float rutDepthM = 0.03f;
    // Water soaking away into the ground, millimetres an hour, by SurfaceKind (None, Soil, Sand, Mud, Marsh, Hard).
    float soakMmPerHour[kSurfaceKindCount] = {0.0f, 4.0f, 25.0f, 0.6f, 0.3f, 1.5f};
    // Evaporation at 25 C, millimetres an hour; none at 0 C and below, more when hotter.
    float evaporateMmPerHour = 0.4f;
    // Wear one footstep adds to a cell (0 to 1), and the game days a fully worn track takes to grow back unwalked
    // (0 or less: it doesn't; whoever calls setWear says).
    float stepWear = 0.03f;
    float regrowDays = 6.0f;
};

class COLONY_API GroundSurface {
public:
    GroundSurface() = default;
    explicit GroundSurface(const GroundSurfaceTuning& tuning) : tuning_(tuning) {}

    void setTuning(const GroundSurfaceTuning& tuning) { tuning_ = tuning; }
    const GroundSurfaceTuning& tuning() const { return tuning_; }

    // Starts over for a map: no water, no tracks. `groundM` (metres) and `kinds` hold width x height cells, row by row;
    // `covered` (same size, or empty) is 1 under a roof or an upper floor, where no rain falls. `seed` places the bumps.
    void reset(int cellsX, int cellsY, const std::vector<float>& groundM, const std::vector<SurfaceKind>& kinds,
               const std::vector<uint8_t>& covered, uint64_t seed);
    // Ground height, kind and cover read from a map's ground level (roofs from Map::roof); `floors` may be null.
    void resetFrom(const Map& map, const Floors* floors, uint64_t seed);
    // How a cell of the sim's ground holds water (a laid floor is Hard); `floors` may be null.
    static SurfaceKind kindOf(const Map& map, const Floors* floors, int x, int y);

    // A cell changed (mined, built on, a roof put up or taken down). Its water stays if it can still hold some.
    void setKind(int x, int y, SurfaceKind kind);
    void setCovered(int x, int y, bool covered);

    // Lets `seconds` of game time pass on rows [rowBegin, rowEnd): rain fills, soak and evaporation empty, tracks grow
    // back. rainRate is the weather's (0 dry, 0.5 rain, 1 thunderstorm). Rows are independent, so callers may split the
    // map across threads or across frames.
    void stepRows(int rowBegin, int rowEnd, float seconds, float rainRate, float temperatureC);
    void step(float seconds, float rainRate, float temperatureC) { stepRows(0, height_, seconds, rainRate, temperatureC); }

    // A foot (or hoof, or wheel: weight 3) came down at x, y metres. Wears a track into soft ground (not Hard or None).
    void footstep(float x, float y, float weight = 1.0f);

    // The tracks as the sim keeps them (BaseWear::writePaths: one number a cell, row by row; saved, so paths outlive a
    // load). Water stays unless its rut grew back. The caller then lets the sim do the growing back: tuning regrowDays 0.
    void setWear(const std::vector<float>& wear);

    int width() const { return width_; }
    int height() const { return height_; }
    bool inside(int x, int y) const { return x >= 0 && y >= 0 && x < width_ && y < height_; }
    // Millimetres of standing water, and how much the cell holds before it spills.
    float waterMm(int x, int y) const;
    float capacityMm(int x, int y) const;
    // How full the cell's hollow is, 0 to 1 (the material spreads that much water over the lowest part of the cell).
    float puddle(int x, int y) const;
    // Wear from walking, 0 to 1.
    float wear(int x, int y) const;
    SurfaceKind kind(int x, int y) const;
    // Any standing water or wear anywhere (nothing to update or upload when false and it is dry).
    bool active() const { return wetCells() > 0 || wornCells() > 0; }
    int wetCells() const;
    int wornCells() const;

    // One texel per cell for the terrain material, 4 bytes, in B, G, R, A order (Unreal's PF_B8G8R8A8):
    // R puddle fill, G wear, B the ground's own mud (Mud 1, Marsh 0.7), A damp (water left in the cell).
    void writeTexels(uint8_t* out, int rowBegin, int rowEnd) const;

private:
    void updateCapacity(int i);
    int index(int x, int y) const { return y * width_ + x; }

    GroundSurfaceTuning tuning_;
    int width_ = 0;
    int height_ = 0;
    std::vector<float> water_;      // mm
    std::vector<float> hollowMm_;   // the ground's own hollow plus its bumps, mm
    std::vector<float> capacity_;   // hollow plus ruts, mm
    std::vector<float> wear_;       // 0 to 1
    std::vector<SurfaceKind> kind_;
    std::vector<uint8_t> covered_;
    // Per row, so rows can be stepped on different threads.
    std::vector<int> rowWet_;
    std::vector<int> rowWorn_;
};

}  // namespace colony
