#pragma once

#include <cstdint>

namespace colony {

// One cell of the 1 m grid. Levels stack about 3 m apart for multi-storey buildings; level 0 is
// the ground. Every grid, region and path function takes a CellPos, even while only level 0 is
// stored, so stairs and upper floors come later without changing those interfaces.
struct CellPos {
    int x = 0;
    int y = 0;
    int level = 0;

    friend bool operator==(const CellPos&, const CellPos&) = default;
};

// Facing of a building, as RimWorld's Rot4. East and West swap a footprint's width and depth.
enum class Rot4 : uint8_t { North, East, South, West };

// A rectangle of cells on one level: minX..minX+sizeX-1 by minY..minY+sizeY-1.
struct CellRect {
    int minX = 0;
    int minY = 0;
    int sizeX = 1;
    int sizeY = 1;
    int level = 0;

    bool contains(CellPos c) const {
        return c.level == level && c.x >= minX && c.y >= minY && c.x < minX + sizeX && c.y < minY + sizeY;
    }
};

// The cells a building of `sizeX` by `sizeY` (its def's `size`, as placed facing North) covers
// when its footprint starts at `origin` (the corner with the lowest x and y) and faces `rot`.
inline CellRect footprintRect(CellPos origin, int sizeX, int sizeY, Rot4 rot) {
    const bool sideways = rot == Rot4::East || rot == Rot4::West;
    return CellRect{origin.x, origin.y, sideways ? sizeY : sizeX, sideways ? sizeX : sizeY, origin.level};
}

// A point given in a building's own frame (as placed facing North: `lx` across 0..sizeX, `ly` along 0..sizeY, metres from
// its lowest corner; the front is +y) in map metres once it stands at `rect` facing `rot`. Turned the way the game draws
// buildings (a quarter turn a step, (x, y) -> (-y, x), Unreal's yaw +90): a North pod's hatch faces +y, an East one -x,
// a South one -y, a West one +x (docs/design/landing-system.md).
inline void footprintPoint(const CellRect& rect, int sizeX, int sizeY, Rot4 rot, float lx, float ly, float& outX, float& outY) {
    float dx = lx - static_cast<float>(sizeX) * 0.5f;
    float dy = ly - static_cast<float>(sizeY) * 0.5f;
    for (int turn = 0; turn < static_cast<int>(rot); ++turn) {
        const float nx = -dy;
        dy = dx;
        dx = nx;
    }
    outX = static_cast<float>(rect.minX) + static_cast<float>(rect.sizeX) * 0.5f + dx;
    outY = static_cast<float>(rect.minY) + static_cast<float>(rect.sizeY) * 0.5f + dy;
}

// The other way: a map point in the building's own frame (as footprintPoint takes it).
inline void footprintLocal(const CellRect& rect, int sizeX, int sizeY, Rot4 rot, float x, float y, float& outLx, float& outLy) {
    float dx = x - (static_cast<float>(rect.minX) + static_cast<float>(rect.sizeX) * 0.5f);
    float dy = y - (static_cast<float>(rect.minY) + static_cast<float>(rect.sizeY) * 0.5f);
    for (int turn = 0; turn < static_cast<int>(rot); ++turn) {
        const float nx = dy;
        dy = -dx;
        dx = nx;
    }
    outLx = dx + static_cast<float>(sizeX) * 0.5f;
    outLy = dy + static_cast<float>(sizeY) * 0.5f;
}

// The map cell under a building's own cell (lx, ly), as footprintPoint turns it.
inline CellPos footprintCell(const CellRect& rect, int sizeX, int sizeY, Rot4 rot, int lx, int ly) {
    float x = 0.0f;
    float y = 0.0f;
    footprintPoint(rect, sizeX, sizeY, rot, static_cast<float>(lx) + 0.5f, static_cast<float>(ly) + 0.5f, x, y);
    const auto down = [](float v) { return static_cast<int>(v) - (v < static_cast<float>(static_cast<int>(v)) ? 1 : 0); };
    return CellPos{down(x), down(y), rect.level};
}

}  // namespace colony
