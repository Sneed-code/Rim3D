#pragma once

#include "ColonySim/Api.h"
#include "ColonySim/Grid.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <string>
#include <utility>
#include <vector>

namespace colony {

class DefDatabase;

// The great insect lair under a map (docs/design/insect-lair.md): a crater in the ground, a tunnel mouth at its bottom, and
// below it an ant colony's spread of winding tunnels and chambers, down to the queen's hall. Made with the map from its
// seed. This class is the plan and the shape; Map keeps its floors as Map::kDeepLevel, LairSystem keeps who lives there.
enum class LairRoomKind : uint8_t {
    Gate,     // the guards' chamber behind the mouth
    Brood,    // eggs and grubs
    Larder,   // wrapped bodies, jelly
    Den,      // where the big ones sleep
    Midden,   // bones, husks and what the dead carried
    Pocket,   // a small blind chamber
    Nursery,  // next to the queen: the eggs she just laid
    Queen,
};
COLONY_API const char* lairRoomName(LairRoomKind kind);

struct LairRoom {
    int id = 0;
    LairRoomKind kind = LairRoomKind::Pocket;
    float x = 0.0f, y = 0.0f, z = 0.0f;  // its middle, on the floor
    float rx = 0.0f, ry = 0.0f;          // half its length and half its width
    float ux = 1.0f, uy = 0.0f;          // the way its length runs
    float highM = 0.0f;                  // floor to ceiling in the middle
    int steps = 0;                       // how many tunnels from the mouth
};

struct LairTunnel {
    int from = 0, to = 0;     // rooms; `from` -1 is the mouth
    bool main = false;        // on the way from the mouth to the queen
    std::vector<std::array<float, 4>> path;  // x, y, floor z, half its width
};

// Something that stands, lies or hangs in the lair. What it is drawn with is the hive's props (Hives.json).
enum class LairPropKind : uint8_t {
    Mound,        // where a brood mound grows (a real building, made by LairSystem)
    Eggs,         // a clutch
    Cocoon,       // a wrapped body
    Comb,         // jelly combs up a wall
    Resin,        // a resin rib or a column's foot
    Husks,        // shed shells
    Bones,
    Strand,       // resin strings from the ceiling
    Glow,         // a glowing pod: the light down there
    Column,       // rock or resin left standing from floor to ceiling
    Root,         // tree roots through the ceiling, near the top
    Loot,         // where something the dead carried lies
};
COLONY_API const char* lairPropName(LairPropKind kind);

struct LairProp {
    LairPropKind kind = LairPropKind::Eggs;
    int room = -1;  // -1: in a tunnel
    float x = 0.0f, y = 0.0f, z = 0.0f;
    float nx = 0.0f, ny = 0.0f;  // away from the wall it leans on (0, 0: free)
    float yawDeg = 0.0f, scale = 1.0f;
    uint32_t seed = 0;
    bool cold = false;          // a Glow: a sac of pale green light in the hide of a wall, `z` its own height
    bool gone = false;          // broken: nothing of it is left
    int firstSolid = 0, solidCount = 0;  // the cells it fills, in InsectLair::solids()
    float deep = 0.0f;          // how far in from the wall it stands
    bool held = false;          // it leans on that wall: dig it away and it falls
};

struct COLONY_API LairRules {
    bool on = false;
    int minMap = 384;
    // The hole.
    float awayMin = 170.0f, awayMax = 230.0f;  // from the middle of the map (where one lands)
    float edgeM = 24.0f;                       // no part nearer to the map's edge
    float dryM = 16.0f;                        // no water, rock or mountain this near the hole
    float holeRadius = 7.5f, holeFloor = 3.0f, holeDepth = 5.5f, rimM = 1.2f, rimOut = 15.0f, deadM = 24.0f;
    float mouthHalf = 2.5f;
    // The spread.
    float spreadM = 60.0f;                     // half its size
    float gapM = 5.0f;                         // earth left between two chambers
    int brood = 4, larder = 3, den = 3, midden = 2, nursery = 2, pocket = 9;
    float queenRadius = 14.0f, queenHigh = 11.0f;
    float loops = 0.35f;                       // tunnels more than it needs, as a share of the chambers
    float tunnelMin = 1.7f, tunnelMax = 2.3f, mainMin = 2.5f, mainMax = 3.1f;  // half widths
    float shallowM = 7.0f, deepM = 24.0f;      // floors under the ground at the hole
    float slopeMost = 0.34f;                   // metres down a metre
    // What is in it.
    int queenMounds = 5, broodMounds = 3, denMounds = 2, gateMounds = 1, larderMounds = 1;
    float eggsPer100M2 = 9.0f, glowPer100M2 = 2.6f, ribEveryM = 5.0f, strandPer100M2 = 3.0f, huskPer100M2 = 2.0f;

    // Who lives in it (LairSystem).
    float foundM = 32.0f;       // somebody this near the hole has found it
    float wakeM = 45.0f;        // and this near it is filled: its insects are chosen then
    float points = 3600.0f;     // worth of its insects by race.combatPower, until the quests say better
    int insectsMin = 26, insectsMost = 64;
    float noticeM = 15.0f;      // an insect goes for somebody it sees this near...
    float feelM = 6.0f;         // ...or feels walking this near, round a corner too
    float callM = 12.0f;        // and those this near it come along
    float outsideM = 40.0f;     // how far out of the hole they follow
    double hatchSeconds = 40.0; // the queen's brood, one at a time, while somebody is down there
    double regrowDays = 0.2;    // one more this often while nobody is, up to what it was
    float queenLeashM = 3.0f;   // how far from the middle of her hall she goes: she is too heavy to walk about
    float queenBodyM = 7.0f;    // her sac reaches this far behind her: no other insect hatches nearer
    float queenReachM = 8.5f;   // somebody this near the middle she strikes at herself; for the rest she calls
    std::vector<std::string> guards, tenders, sleepers;  // Things defs, more of one kind by naming it more than once
    std::string queen = "Chitinid_Queen";
    std::string loot = "AncientDanger", deadLoot = "RuinStash";  // LootTables: in the queen's hall, and elsewhere

    static LairRules read(const DefDatabase& defs);
};

class COLONY_API InsectLair {
public:
    // The ground a lair is dug under, as Map gives it.
    struct Land {
        int width = 0, height = 0;
        std::function<float(int, int)> ground;  // a cell's corner height
        std::function<bool(int, int)> open;     // dry ground without rock or mountain, where the hole may be
    };

    // Plans a lair. `entrance` in bounds: the hole is there, wherever that is; else it is looked for. False, and
    // empty(), if the map has no place for one.
    bool plan(const LairRules& rules, uint64_t seed, const Land& land, CellPos entrance);

    bool empty() const { return rooms_.empty(); }
    const std::vector<LairRoom>& rooms() const { return rooms_; }
    const std::vector<LairTunnel>& tunnels() const { return tunnels_; }
    const std::vector<LairProp>& props() const { return props_; }
    const LairRoom& queenRoom() const { return rooms_[static_cast<size_t>(queen_)]; }
    CellPos entrance() const { return entrance_; }        // the bottom of the hole, on the ground
    int mouthDx() const { return mouthX_; }               // the way in, one of the four directions of the grid
    int mouthDy() const { return mouthY_; }
    float groundAtHole() const { return groundM_; }
    float holeRadius() const { return holeRadius_; }
    float deadRadius() const { return deadM_; }

    // The ground at a corner with the hole and its rim cut in; `ground` as it was.
    float craterGround(int x, int y, float ground) const;
    // Boulders beside and over the tunnel mouth: these cells are rock on the ground.
    bool mouthRock(int x, int y) const;
    // Cells the ground keeps clear of plants, ruins and roads.
    bool clearsGround(float x, float y) const;
    // The cells where the ground and the lair are one place, two deep across the mouth's width (Map::levelAcross).
    const std::vector<CellPos>& seam() const { return seam_; }
    bool onSeam(int x, int y) const;
    // Metres past the line in the seam where one goes from the ground (negative) to the lair.
    float pastSeam(float x, float y) const;

    // The shape: sampled every half metre, smooth between. in: metres in from the wall (negative in the earth).
    float in(float x, float y) const { return sample(in_, x, y, -8.0f); }
    float floorAt(float x, float y) const { return sample(floor_, x, y, groundM_); }
    float ceilingAt(float x, float y) const;  // the floor's height where there is no room
    bool floorCell(int x, int y) const;       // a cell one can stand in
    CellRect bounds() const { return bounds_; }
    // Cells an egg clutch, a cocoon, a comb or a rib of resin fills, and how tall it is (Cover.h): nobody walks through them.
    const std::vector<std::pair<CellPos, uint8_t>>& solids() const { return solids_; }

    // What becomes of it in play (docs/design/insect-lair.md "Everything breaks"). Map and Mineables decide when; saves keep
    // what they did, and doing it again in any order gives the same lair.
    // A wall cell opened: the fields round it make way and one can stand there.
    void dig(int x, int y);
    bool dug(int x, int y) const;
    // Whether a wall cell may ever be opened: not at the plan's edge, nor beside the way in, which holds up the crater.
    bool canDig(int x, int y) const;
    void breakProp(size_t prop);
    bool wallGone(size_t prop) const;  // what it leaned on was dug away
    // The hive's hide on a cell torn off, 0 to 255.
    void setCut(int x, int y, uint8_t cut);
    uint8_t cutOf(int x, int y) const;
    float cutAt(float x, float y) const;  // smooth between cells, 0 to 1
    // Goes up when what is drawn of a block (LairMesh.h) changes, and when a prop is gone.
    uint32_t blockVersion(const CellRect& block) const;
    uint32_t propsVersion() const { return propsVersion_; }
    // Whether a point (metres; `z` in the ground's own heights) is in the lair's air, under the earth: what is heard there is
    // the nest, not the forest above it.
    bool under(float x, float y, float z) const {
        return !empty() && in(x, y) > 0.0f && z > floorAt(x, y) - 1.0f && z < ceilingAt(x, y) + 1.0f;
    }
    // The chamber a place is in, or -1.
    int roomAt(float x, float y) const;

    uint64_t contentHash() const;

private:
    float sample(const std::vector<float>& field, float x, float y, float outside) const;
    bool findHole(const LairRules& rules, uint64_t seed, const Land& land);
    bool holeFits(const LairRules& rules, const Land& land, int x, int y, int dx, int dy, bool strict) const;
    bool spread(const LairRules& rules, uint64_t seed);
    void joinRooms(const LairRules& rules, uint64_t seed);
    void digFields(const LairRules& rules, uint64_t seed);
    bool closeStray();
    void dress(const LairRules& rules, uint64_t seed);
    void fillSolids();

    std::vector<LairRoom> rooms_;
    std::vector<LairTunnel> tunnels_;
    std::vector<LairProp> props_;
    std::vector<CellPos> seam_;
    std::vector<std::pair<CellPos, uint8_t>> solids_;
    CellPos entrance_{-1, -1, 0};
    int mouthX_ = 1, mouthY_ = 0;
    int queen_ = 0;
    float groundM_ = 0.0f, holeRadius_ = 0.0f, holeFloor_ = 0.0f, holeDepth_ = 0.0f, rimM_ = 0.0f, rimOut_ = 0.0f, deadM_ = 0.0f;
    float mouthHalf_ = 2.5f;
    uint64_t seed_ = 0;
    int width_ = 0, height_ = 0;
    // The fields over `bounds_`, two samples a metre.
    CellRect bounds_{};
    int across_ = 0, down_ = 0;
    std::vector<float> in_, floor_, high_, half_;
    std::vector<uint8_t> cell_;  // over bounds_, 1 where one can stand, 2 where somebody dug to stand
    std::vector<uint8_t> cut_;   // over bounds_, empty while nothing is torn
    void touch(int x, int y);
    float behind(const LairProp& p) const;
    void easeEarth();
    std::vector<uint32_t> blocks_;  // versions, kLairBlock cells a side
    uint32_t propsVersion_ = 0;
};

}  // namespace colony
