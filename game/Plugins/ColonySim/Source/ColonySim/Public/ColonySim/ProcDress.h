#pragma once

#include "ColonySim/Api.h"
#include "ColonySim/DugRock.h"
#include "ColonySim/PlantLibrary.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace colony {

class Floors;
class Map;
class Plants;
class TerrainDress;

// One piece the map generators put on the land for looks: a liana, a fallen log, rubble, a wreck's hull, a stalactite
// (docs/design/procgen.md). The frame is the map's: metres, z up. Turned about its own X (lean), then its own Y (roll),
// then Z (yaw).
struct ProcPiece {
    // What keeps the piece there.
    enum class Hold : uint8_t {
        Ground,    // lies in the open: gone while a building or floor is on its cell
        Tree,      // grows on or hangs from the tree in cell `holder`: gone with it
        Building,  // sits on the building in cell `holder` (rebar on a broken wall): gone with it
        Fixed,     // a solid wreck: gone only while a building is on its cell
        Column,    // dripstone standing in a cave: gone once it is broken (Map::hasStandingSolid)
        Cave,      // lies or hangs loose in a cave: gone with its roof, a building or floor on its cell, or a blast (Map::scar)
        Rock,      // the face of the rock in cell `holder`: gone with it
        Ceiling,   // rock overhead: stays over a room built under it, gone with the mountain's roof or a blast
        DugFloor,  // rough rock over several cells of a dug floor: gone where any of them gets a built floor
    };
    uint16_t kind = 0;
    Hold hold = Hold::Ground;
    uint8_t flags = 0;    // bit 0: mirrored in its own X
    uint8_t moss = 0;     // these four go to the material, 0 to 255
    uint8_t wet = 0;
    uint8_t weather = 0;  // rust, soot or wear
    uint8_t tint = 128;
    // A plant thing (a vine, a fern on a trunk, a log, litter): its forest group plus 1, 0 for anything else. The plant library
    // then picks the model for the spot (PlantLibrary, by dressDrawName); `kind` is what is drawn without it.
    uint8_t draw = 0;
    PlantAttach attach = PlantAttach::Ground;  // how it is held; TrunkSide faces outward along yawDeg
    int32_t holder = -1;  // cell index, for Tree, Building and Rock
    float x = 0.0f;
    float y = 0.0f;
    float z = 0.0f;
    float yawDeg = 0.0f;
    float leanDeg = 0.0f;
    float rollDeg = 0.0f;
    float sx = 1.0f;
    float sy = 1.0f;
    float sz = 1.0f;
    float reach = 0.0f;  // CanopyHang: metres from z up to where it hangs from
    bool operator==(const ProcPiece&) const = default;
};

// The name a piece's `draw` asks the plant library by ("Epiphyte"), or "" for a piece that is no plant.
COLONY_API const char* dressDrawName(uint8_t draw);

// The library's model for a piece, of a kind that is held the way the piece is (a hanging vine hangs, a climbing one climbs).
// Not valid() for what is no plant, or when nothing fits: draw the piece's own `kind`.
COLONY_API PlantPick dressPick(const PlantLibrary& library, const PlantSites& sites, const ProcPiece& piece, uint64_t seed);

// The cosmetic pieces of a generated map in chunks of 32 m, as TerrainDress keeps the rock kit's. Made again from the seed
// when a save is loaded, never saved and never in the state hash. Each step looks over some of the chunks, so a felled
// tree's vines and a torn-down wall's rubble go within a second or two.
class COLONY_API ProcDress {
public:
    static constexpr int kChunk = 32;

    void start(int width, int height);
    // A kind by name; the same name gives the same kind. `meshPath` is an Unreal object path.
    uint16_t kind(const std::string& name, const std::string& meshPath);
    void add(const ProcPiece& piece);  // pieces off the map are dropped
    // Real rock over the ceilings and floors of what is dug out, kept up with the digging (DugRock.h). `has`: DugRockHas, one a
    // ground cell. The terrain (null: none) must live as long as this.
    void setDugRock(const DugRockRules& rules, std::vector<uint8_t> has, uint64_t seed, const TerrainDress* terrain);

    // Works out which pieces show in every chunk, or in the next `chunks` chunks.
    void refreshAll(const Map& map, const Plants& plants, const Floors& floors);
    void refreshSome(const Map& map, const Plants& plants, const Floors& floors, int chunks);

    int chunksX() const { return nx_; }
    int chunksY() const { return ny_; }
    const std::vector<ProcPiece>& chunk(int cx, int cy) const { return chunks_[slot(cx, cy)].shown; }
    uint32_t chunkVersion(int cx, int cy) const { return chunks_[slot(cx, cy)].version; }
    const std::vector<std::string>& kindNames() const { return names_; }
    const std::vector<std::string>& meshPaths() const { return paths_; }
    size_t pieceCount() const;  // all of them, shown or not
    const std::vector<ProcPiece>& laid(int cx, int cy) const { return chunks_[slot(cx, cy)].all; }  // shown or not
    size_t shownCount() const;

private:
    struct Chunk {
        std::vector<ProcPiece> all;   // the generators' own, then the dug-out cells' rock
        size_t made = 0;              // how many are the generators'
        uint64_t dugAt = ~uint64_t{0};  // the map's terrain revision the rock was laid for
        std::vector<uint8_t> hidden;  // one a piece, as last worked out
        std::vector<ProcPiece> shown;
        uint32_t version = 0;
    };
    size_t slot(int cx, int cy) const { return static_cast<size_t>(cy * nx_ + cx); }
    void refresh(Chunk& chunk, const Map& map, const Plants& plants, const Floors& floors);
    bool dig(size_t slot, const Map& map);  // true when the chunk's dug rock changed

    int width_ = 0;
    int height_ = 0;
    int nx_ = 0;
    int ny_ = 0;
    size_t next_ = 0;
    std::vector<Chunk> chunks_;
    std::vector<std::string> names_;
    std::vector<std::string> paths_;
    DugRockRules dug_;
    std::vector<uint8_t> dugHas_;
    std::vector<uint16_t> dugKinds_;
    uint64_t dugSeed_ = 0;
    const TerrainDress* terrain_ = nullptr;
};

}  // namespace colony
