#pragma once

#include "ColonySim/Api.h"
#include "ColonySim/Defs.h"
#include "ColonySim/Grid.h"

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace colony {

class Map;
class StateHasher;

// Built city roads and pavements (docs/design/roads.md, sneed 2026-12-15): the player drags a road out on the 1 m grid
// and colonists build it; prebuilt city areas use the same network. A road is a network of nodes (ends, bends that join
// two roads, T junctions, crossroads) joined by segments, each a smooth curve through the points dragged. The road's
// kind (data/defs/Roads: track 4 m, street 7 m, road 10 m with shoulders, avenue 14 m with four lanes, footpath 2 m)
// sets its width, lanes and markings; its surface (asphalt, concrete, cobbles, gravel) and its pavement surface are the
// floors laid. Junctions are worked out from the roads that meet: every corner gets a kerb curve of the kinds' corner
// radius, the roads stop short of it (their trim) and the junction's own area fills the middle.
//
// From that shape each ground cell gets a zone: carriageway (where traffic drives), crossing (a zebra crossing on the
// carriageway), pavement (behind the kerb) or none. The zone sets the floor the cell wants (Sim plans those floors, and
// bridges over water, for colonists to lay) and what walking costs there: walkers keep to the pavements and cross at
// crossings unless the way round is much longer. Lanes are data: who drives where, which way (right-hand traffic).
//
// Damage (cosmetic but kept): a blast scorches the road round it and a big one leaves a crater (1, 3 or 5 cells) that
// takes the floor up and is rough to walk; wear (cracks) grows round blasts. With repair on (the default), a crater's
// cells are planned again at once and a colonist relays them; Repair on a road also relays its badly cracked cells.
// Unreal draws everything from this shape (URoadSubsystem): the sim and the picture always agree.
//
// All maths is + - * / and sqrt, so Linux and Windows lay the same cells.

struct RoadVec {
    float x = 0.0f;
    float y = 0.0f;
    friend bool operator==(const RoadVec&, const RoadVec&) = default;
};

enum class RoadZone : uint8_t { None, Carriageway, Crossing, Pavement };

// A Roads def of kind "kind" (data/defs/Roads/Roads.json).
struct RoadKindInfo {
    DefId def;
    float width = 7.0f;          // carriageway, kerb face to kerb face (or edge to edge)
    int lanes = 2;               // 1 for a track both ways share, 0 for a footpath
    float shoulder = 0.0f;       // each side, inside `width`, outside the edge line
    float pavement = 2.0f;       // each side, behind the kerb, when the road has pavements
    float cornerRadius = 6.0f;   // the kerb radius at junction corners
    float speedKmh = 50.0f;
    bool kerbs = true;
    bool footpath = false;       // the whole width is pavement (no traffic)
    bool autoCrossings = true;   // a zebra crossing on every arm of a junction (pavements both sides)
    std::string centreLine;      // "dashed", "double", "none"
    std::string laneLine;        // "dashed" between lanes going the same way, or "none"
    std::string edgeLine;        // "solid" (white edge line at the shoulder) or "none"
};

// A Roads def of kind "surface": a floor to lay and how it is drawn.
struct RoadSurfaceInfo {
    DefId def;
    DefId floor;                 // the Terrain floor def laid
    DefId stuff;                 // what it is made of, if the floor takes stuff
    bool pavement = false;       // a pavement surface (else a road surface)
    std::string look;            // the drawn material (Unreal: MI_Road_<look>)
};

struct RoadSegment {
    int id = -1;
    int from = -1;                    // node ids
    int to = -1;
    DefId kind;
    DefId surface;
    DefId pavement;                   // pavement surface; invalid: no pavements
    std::vector<RoadVec> control;     // the points dragged, from `from` to `to`
    std::vector<float> crossings;     // player crossings, metres along `line` from `from`
    bool autoRepair = true;
    // Worked out from the above (not saved).
    std::vector<RoadVec> line;        // the smooth centre line, node to node, about every 0.5 m
    std::vector<float> along;         // metres along `line` at each point
    std::vector<int> controlLine;     // the `line` point each control point is
    float trimStart = 0.0f;           // metres cut off at each end for the junctions
    float trimEnd = 0.0f;
    std::vector<float> autoCrossings; // crossings the junctions put in
    int cells = 0;                    // cells the segment gives a zone
    int built = 0;                    // of those, how many have their floor laid (or a bridge deck)
    bool complete() const { return cells > 0 && built >= cells; }
    float length() const { return along.empty() ? 0.0f : along.back(); }
};

// One corner of a junction: the kerb curve from one road's left edge to the next road's right edge (counter-clockwise).
struct RoadCorner {
    std::vector<RoadVec> kerb;        // the carriageway's edge round the corner
    std::vector<RoadVec> outer;       // the back of the pavement round it (empty without pavements)
};

struct RoadNode {
    int id = -1;
    RoadVec at;
    std::vector<int> segments;        // ids, in no order
    // Worked out (not saved).
    std::vector<RoadVec> area;        // the junction's carriageway outline, counter-clockwise (empty for a plain bend)
    std::vector<RoadCorner> corners;
    std::vector<int> arms;            // segment ids counter-clockwise, as the corners follow them
};

struct RoadCrater {
    CellPos cell;                     // the middle cell
    int size = 1;                     // 1, 3 or 5 cells across
    uint32_t seed = 0;                // which crater model and its turn
};

// Where a point is on a road, for drivers (lanes as data).
struct RoadLane {
    int segment = -1;                 // -1: not on a carriageway
    int lane = 0;                     // 0 is the lane nearest the centre line on this side
    bool forward = true;              // travelling from the segment's `from` to its `to`
    RoadVec heading;                  // the way traffic in this lane goes
    float speedKmh = 0.0f;
};

class COLONY_API Roads {
public:
    Roads(const Map& map, const DefDatabase& defs);

    // ---- Defs ----
    const RoadKindInfo* kindInfo(DefId kind) const;
    const RoadSurfaceInfo* surfaceInfo(DefId surface) const;
    DefId kindByName(const std::string& name) const;
    DefId surfaceByName(const std::string& name) const;
    const std::vector<RoadKindInfo>& kinds() const { return kinds_; }
    const std::vector<RoadSurfaceInfo>& surfaces() const { return surfaces_; }
    // The road's default surface and pavement (the kind's `surface` and `pavement`).
    DefId defaultSurface(DefId kind) const;
    DefId defaultPavement(DefId kind) const;

    // A point snapped to the grid a road of this kind is laid on: whole metres for even widths, cell middles for odd
    // ones, so the road covers exactly its width in cells.
    RoadVec snap(DefId kind, RoadVec p) const;

    // ---- Building the network ----
    // Adds a road through `points` (map metres, snapped here; at least two different ones). Each end joins an existing
    // node within reach (1.5 m), or the middle of an existing road it lands on (that road is split there into two), or
    // makes a new end. Returns the new segment's id, or -1 with `error` in plain words (unknown kind or surface, a
    // pavement surface for the road, under 2 m long, off the map).
    int add(DefId kind, DefId surface, DefId pavement, const std::vector<RoadVec>& points, std::string& error);
    // Takes a segment away (its ends go too if nothing else uses them; a bend left with two roads stays as a node).
    bool remove(int segment);
    bool addCrossing(int segment, RoadVec at, std::string& error);
    void setAutoRepair(int segment, bool on);

    const std::vector<RoadSegment>& segments() const { return segments_; }  // index = id; removed ones have from == -1
    const std::vector<RoadNode>& nodes() const { return nodes_; }           // index = id; removed ones have no segments
    const RoadSegment* segment(int id) const;
    const RoadNode* node(int id) const;
    bool any() const { return liveSegments_ > 0; }
    // Goes up when the network or its shape changes (Unreal rebuilds the roads).
    uint64_t changes() const { return changes_; }

    // ---- Cells ----
    RoadZone zoneAt(CellPos c) const;
    // The segment a cell belongs to (-1 for a junction's area or none) and the node (-1 if none).
    int segmentAt(CellPos c) const;
    int nodeAt(CellPos c) const;
    // The floor (and stuff) a road cell wants, or invalid for none.
    DefId floorWanted(CellPos c, DefId* stuff = nullptr) const;
    // Extra walking cost of a ground cell, in tenths of a metre (Pathfinder), or null when there are no roads.
    const uint8_t* walkCosts() const { return walkCost_.empty() ? nullptr : walkCost_.data(); }
    const std::vector<uint8_t>& walkCostLayer() const { return walkCost_; }
    // Every road cell (index on the ground), in index order.
    std::vector<int> cells() const;
    // The cells of a segment (with its share of the junction areas it ends in), in index order.
    std::vector<int> cellsOf(int segment) const;

    // Counts the built cells of every segment from what is laid: `laid(cellIndex)` says whether the cell has its
    // wanted floor (or a bridge deck). Called by the sim whenever floors change.
    template <typename Laid>
    void refreshBuilt(Laid laid) {
        for (RoadSegment& s : segments_) {
            s.built = 0;
        }
        for (size_t i = 0; i < zone_.size(); ++i) {
            if (zone_[i] == 0 || owner_[i] < 0) continue;
            // A broken cell (crater, dug up for repair) still counts: the road stays drawn round its hole.
            if ((!crater_.empty() && crater_[i] != 0) || laid(static_cast<int>(i))) ++segments_[static_cast<size_t>(owner_[i])].built;
        }
        ++builtChanges_;
    }
    uint64_t builtChanges() const { return builtChanges_; }
    // True when every road meeting at the node is built (Unreal draws the junction then).
    bool nodeComplete(int node) const;
    // True for a cell Unreal draws as finished road (its segment, and its junction if any, built; not broken):
    // the plain floor drawing leaves it alone.
    bool drawnAsRoad(CellPos c) const;
    // How far a finished cell's top stands over the ground, metres: kKerbHeight on a kerbed pavement, else 0. Unreal
    // stands walkers and buildings on it.
    float raiseAt(CellPos c) const;

    // ---- Lanes ----
    // The lane at a map point (on a carriageway), right-hand traffic.
    RoadLane laneAt(RoadVec p) const;
    // A lane's middle line along a whole segment, in the direction of travel.
    std::vector<RoadVec> lanePath(int segment, bool forward, int lane) const;
    // A drive from `from` to `to` (map points near roads) along the network, keeping to the right: the lane middle
    // lines one after another. False if either point is off the roads or no way joins them.
    bool route(RoadVec from, RoadVec to, std::vector<RoadVec>& out) const;

    // ---- Damage ----
    // A blast at (x, y) of `radius` metres: scorch round it; `cratering` (a bomb or shell, not fire or smoke) also leaves
    // a crater on a road cell at the middle (1, 3 or 5 cells by radius) and cracks round it. Returns the crater's cells
    // (their floors must go: the caller takes them up), empty if none.
    std::vector<CellPos> blast(float x, float y, float radius, bool cratering, uint32_t seed);
    uint8_t wearAt(CellPos c) const;
    uint8_t scorchAt(CellPos c) const;
    bool crateredAt(CellPos c) const;
    bool patchedAt(CellPos c) const;
    const std::vector<RoadCrater>& craters() const { return craters_; }
    // A cell's floor was laid again: its crater share, cracks and scorch go, and it shows a repair patch.
    void relaid(CellPos c);
    // A cell's floor was taken up to relay it (Repair on cracks): it counts as broken until laid again.
    void markDug(CellPos c);
    // Every cell whose floor is waiting to be laid again (crater or dug up), index on the ground.
    std::vector<int> brokenCells() const;
    // Cells of a segment that want relaying: cratered (floor gone), or cracked past `wear` (0..255).
    std::vector<int> needingRepair(int segment, int wear) const;
    // Scorch fades: called once a game hour.
    void weather();
    uint64_t damageChanges() const { return damageChanges_; }

    void hashState(StateHasher& h) const;

    // Saves: the network as the player made it, and the damage.
    struct SavedSegment {
        std::string kind, surface, pavement;
        int from = -1, to = -1;
        std::vector<RoadVec> control;
        std::vector<float> crossings;
        bool autoRepair = true;
    };
    struct Saved {
        std::vector<RoadVec> nodes;                  // index = node id (removed nodes saved too, with no roads)
        std::vector<SavedSegment> segments;          // index = segment id (removed: from -1)
        std::vector<std::pair<int, uint8_t>> wear, scorch;
        std::vector<int> patched;
        std::vector<std::pair<int, uint8_t>> broken;  // crater cells (1) and cells dug up to relay (2)
        std::vector<RoadCrater> craters;
    };
    Saved save() const;
    bool restore(const Saved& saved, std::string& error);

    // Kept for tests and the art: the shape's numbers.
    static constexpr float kNodeReach = 1.5f;        // a road end this near a node joins it
    static constexpr float kSampleStep = 0.5f;       // centre line points apart, metres
    static constexpr float kCrossingWidth = 3.0f;    // a zebra crossing, along the road
    static constexpr float kKerbHeight = 0.15f;      // a pavement over the road (a common city kerb, ours)
    static constexpr int kCarriagewayCost = 12;      // tenths of a metre extra to walk a carriageway cell (ours)
    static constexpr int kCraterCost = 20;           // tenths of a metre extra for a crater cell (rough ground, ours)

private:
    void loadDefs();
    int newNode(RoadVec at);
    int nodeNear(RoadVec at, float reach) const;
    // Splits segment `s` at the line point nearest `at` (a new node there); returns the node, or -1 if too near an end.
    int split(int s, RoadVec at);
    bool nearSegment(RoadVec at, float reach, int& seg) const;
    void rebuild();                 // every shape and every cell
    void buildLine(RoadSegment& s) const;
    void buildNode(RoadNode& n);
    void rasterise();
    float halfWidth(const RoadSegment& s) const;
    float pavementWidth(const RoadSegment& s) const;
    bool hasCell(CellPos c) const;
    int index(CellPos c) const;

    const Map& map_;
    const DefDatabase& defs_;
    std::vector<RoadKindInfo> kinds_;
    std::vector<RoadSurfaceInfo> surfaces_;
    std::vector<RoadNode> nodes_;
    std::vector<RoadSegment> segments_;
    int liveSegments_ = 0;
    std::vector<uint8_t> zone_;       // per ground cell, RoadZone (empty until the first road)
    std::vector<int32_t> owner_;      // per ground cell, the segment (junction cells: the arm nearest)
    std::vector<int32_t> nodeOf_;     // per ground cell, the junction node, or -1
    std::vector<uint8_t> walkCost_;
    std::vector<uint8_t> wear_, scorch_, crater_, patched_;  // per ground cell, empty until needed
    std::vector<RoadCrater> craters_;
    uint64_t changes_ = 0;
    uint64_t builtChanges_ = 0;
    uint64_t damageChanges_ = 0;
};

}  // namespace colony
