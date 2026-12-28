#pragma once

#include "ColonySim/Api.h"

#include <array>
#include <cstdint>
#include <functional>
#include <vector>

namespace colony {

// The shapes of roofs and ceilings (docs/design/roof-shell.md): plain triangles from the cells of a building, so what is
// drawn can be tested without Unreal and previewed in Blender from the very same code. Works on any room shape:
//
// - A **deck** (a ceiling, or the flat roof of a room) covers its cells and the walls that carry it, out to the wall's
//   outer face, with thickness, a fascia board round every edge and beams under it.
// - A **pitched roof** is split into rectangles; each is a gable, and where two meet the higher surface wins, so valleys
//   come by themselves. Very irregular shapes get a hipped roof instead. Its sides (gables, and the low strip over the
//   eaves) are walls that follow the roof's underside exactly, so nothing is left open.
//
// Units: metres, x and y in map cells, z up. Triangles face along cross(c - a, b - a) (Unreal's front side).

enum class RoofSlot : uint8_t {
    Shingle,  // the pitched roof's cover: wooden shingles
    Tile,     // the pitched roof's cover: terracotta tiles
    Timber,   // beams, rafters, fascia and barge boards (grain along u)
    Boards,   // laid boards: a ceiling's top and underside, the roof's underside
    Sheet,    // the corrugated sheet on a plain room roof
    Wall,     // the sides, in the building's own wall surface
    Metal,    // gutters, downpipes, valleys, vents
    Count,
};
constexpr int kRoofSlots = static_cast<int>(RoofSlot::Count);

struct RoofVertex {
    float x = 0.0f, y = 0.0f, z = 0.0f;
    float nx = 0.0f, ny = 0.0f, nz = 1.0f;
    float u = 0.0f, v = 0.0f;  // metres along and across the material's grain; the covers' own repeats (coverUv)
};

struct RoofSurface {
    std::vector<RoofVertex> vertices;
    std::vector<uint32_t> indices;
};

// `body` is always drawn; `trim` is the fine detail (gutters, ridge caps, rafter ends, vents), drawn up close only.
struct RoofMesh {
    std::array<RoofSurface, kRoofSlots> body;
    std::array<RoofSurface, kRoofSlots> trim;
    void clear();
    size_t triangles() const;
};

namespace RoofCell {
constexpr uint8_t kCovered = 1;     // a ceiling, a room's roof, or a roof tile belongs here
constexpr uint8_t kWallBelow = 2;   // a thin wall or door stands under it
constexpr uint8_t kMissing = 4;     // a roof tile belongs here but isn't there now (planned, or blown out)
constexpr uint8_t kWallBeside = 8;  // a wall stands here on the roof's own level: the roof ends at it
constexpr uint8_t kOther = 16;      // covered by something drawn elsewhere: no edge towards it, nothing drawn on it
}  // namespace RoofCell

// The cells of one building (or one chunk of the map), with at least one empty cell all round.
struct COLONY_API RoofGrid {
    int minX = 0;
    int minY = 0;
    int sizeX = 0;
    int sizeY = 0;
    std::vector<uint8_t> cells;

    void reset(int x, int y, int w, int h);
    uint8_t at(int x, int y) const;
    void add(int x, int y, uint8_t bits);
    // Covered, or the top of a wall that carries a covered cell beside it (also corner to corner).
    bool roofed(int x, int y) const;
};

// The part of a cell that is really covered, three by three: a wall's cell is covered over the wall and towards the
// covered cells beside it, but not past the wall's outer face. Bit y * 3 + x.
COLONY_API uint16_t roofParts(const RoofGrid& grid, int x, int y);
// Where the thirds of a wall's cell end (metres from the cell's edge).
constexpr double kRoofPartLow = 0.34;
constexpr double kRoofPartHigh = 0.66;

// The height of the deck's top, or of the ceiling a pitched roof stands on, at a point.
using RoofGround = std::function<float(float x, float y)>;

struct RoofDeck {
    float thickness = 0.2f;
    RoofSlot top = RoofSlot::Boards;
    bool beams = true;
    // Draw only the cells of this part of the grid (a chunk); the rest is there for its edges. sizeX 0: all of it.
    int onlyX = 0, onlyY = 0, onlySizeX = 0, onlySizeY = 0;
};
COLONY_API void buildRoofDeck(const RoofGrid& grid, const RoofDeck& deck, const RoofGround& ground, RoofMesh& out);

// One rectangle of a pitched roof: a gable of its own.
struct RoofPiece {
    double x0 = 0.0, y0 = 0.0, x1 = 0.0, y1 = 0.0;  // its cells' edges
    double from = 0.0, to = 0.0;                    // along the ridge, reaching into a higher neighbour's slope
    bool ridgeAlongX = true;
    double middle = 0.0;  // the ridge line, across
    double half = 0.0;    // ridge to eave, across
    double rise = 0.0;
    bool joinedFrom = false, joinedTo = false;  // that end meets another piece
    double height(double x, double y) const;    // over the ceiling, not limited to the piece's rectangle
    bool covers(double x, double y) const;
};

struct RoofPitch {
    bool shed = false;
    int shedUp = 0;             // a lean-to's high side: 0 north (+y), 1 east, 2 south, 3 west
    double slope = 0.7002;      // rise over run
    double maxRise = 3.0;
};

// How a pitched roof over these cells rises: rectangles with gables, a hipped roof (irregular shapes), or a lean-to.
class COLONY_API RoofPlan {
public:
    // `wanted`: row by row, 1 where the roof goes.
    void build(int minX, int minY, int sizeX, int sizeY, const std::vector<uint8_t>& wanted, const RoofPitch& pitch);
    bool wants(int x, int y) const;
    // Metres over the ceiling at a point; at the eaves 0. Outside the roof: the nearest eave's 0.
    double heightAt(double x, double y) const;
    double rise() const { return rise_; }
    bool hipped() const { return hipped_; }
    const std::vector<RoofPiece>& pieces() const { return pieces_; }
    const RoofPitch& pitch() const { return pitch_; }
    // The hipped roof's height at a corner of the half-cell grid.
    double hipAt(int halfX, int halfY) const;
    int minX() const { return minX_; }
    int minY() const { return minY_; }
    int sizeX() const { return sizeX_; }
    int sizeY() const { return sizeY_; }

private:
    void split();
    void hip();
    int minX_ = 0, minY_ = 0, sizeX_ = 0, sizeY_ = 0;
    std::vector<uint8_t> wanted_;
    std::vector<RoofPiece> pieces_;
    std::vector<int> hip_;
    RoofPitch pitch_;
    double rise_ = 0.0;
    bool hipped_ = false;
};

// The default is wooden shingles, laid to match the sheet tools/roofs/shingle_sheet.py makes.
struct RoofCover {
    RoofSlot slot = RoofSlot::Shingle;
    double course = 0.2;       // one row of shingles or tiles, along the slope
    double lap = 0.018;        // how far a row's lower edge stands off the one below
    int textureRows = 8;       // rows in one repeat of the cover's picture
    double textureWidth = 1.6; // metres across one repeat
    double textureShift = 0.0; // where the picture's first row ends, off an even share of it
    bool roundCaps = false;    // half-round ridge tiles instead of ridge boards
    bool aligned = false;      // every row goes on where the one below ends: a sheet's ribs run through from ridge to eaves

    static RoofCover tiles() {  // terracotta (Poly Haven clay_roof_tiles_03: 2.6 m, eight rows)
        RoofCover c;
        c.slot = RoofSlot::Tile;
        c.course = 0.325;
        c.lap = 0.022;
        c.textureWidth = 2.6;
        c.textureShift = -0.004;
        c.roundCaps = true;
        return c;
    }
    static RoofCover sheet() {  // corrugated steel in metre-long laps, its picture laid out in metres (RoofSlot::Sheet)
        RoofCover c;
        c.slot = RoofSlot::Sheet;
        c.course = 1.0;
        c.lap = 0.006;
        c.textureRows = 1;
        c.textureWidth = 1.0;
        c.aligned = true;
        return c;
    }
};

struct RoofPitchedInput {
    RoofGrid grid;      // kCovered for the roof's own cells
    RoofPitch pitch;
    RoofCover cover;
    float groundDrop = 3.0f;  // from the ceiling's top down to the ground, for the downpipes
};
COLONY_API void buildPitchedRoof(const RoofPitchedInput& in, const RoofGround& ground, RoofMesh& out);

}  // namespace colony
