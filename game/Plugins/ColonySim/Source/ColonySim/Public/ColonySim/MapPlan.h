#pragma once

#include "ColonySim/Api.h"

#include <array>
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

namespace colony {

class DefDatabase;

// What a hand-planned map is told about a place on it (docs/design/start-location.md). The generator still makes the
// ground from its noise; an area only leans the noise one way, so its edge wanders like any other.
enum class PlanKind : uint8_t {
    Open,    // flat meadow with few trees: room to build and farm
    Hills,   // rolling hills, their tops bare rock with ore
    Range,   // a mountain range
    Lake,    // a lake
    Jungle,  // flat, thick jungle
    Keep     // open, and nothing of the generator's stands on it: kept for something placed on purpose
};

struct PlanArea {
    std::string name;
    PlanKind kind = PlanKind::Open;
    float x = 0.0f, y = 0.0f;    // the middle, map metres
    float rx = 1.0f, ry = 1.0f;  // half the size each way, metres
    float slope = 0.0f;          // the ellipse leans: y rises by this much for each metre of x
    float soft = 0.4f;           // the lean fades out over this share of the size past the edge
    std::string holds;           // the key of the place to explore that is built here and nowhere else ("story.long_mercy")
    bool walled = false;         // hills round it stop short as a rock wall, not a slope down to it (the lair's bowl)
};

// A map drawn by hand in broad strokes: named areas and the way its river takes. Read from a MapPlans def, whose
// numbers are metres on a map `sizeM` across, and laid on a map of any size.
class COLONY_API MapPlan {
public:
    // Null when there is no such def.
    static std::shared_ptr<const MapPlan> read(const DefDatabase& defs, const std::string& name, int width, int height);

    const PlanArea* area(const std::string& name) const;
    const std::vector<PlanArea>& areas() const { return areas_; }
    // The river's way through the map, from where it comes in to where it leaves (neither end is in it).
    const std::vector<std::array<float, 2>>& river() const { return river_; }

    // How much an area leans a noise field up or down at a point.
    float hillLean(float x, float y) const;
    float mountainLean(float x, float y) const;
    float lakeLean(float x, float y) const;
    // 0..1: how much of a clearing the point is (1 no trees but the odd one).
    float openAt(float x, float y) const;
    // Metres the soil swells at a point: soft jungle hills to walk over, none on clearings, lakes or by the river.
    float rollAt(float x, float y) const;
    // 0..1: how much of a hill may stand at a point, easing down to 0 toward flat places (not walled ones).
    float hillShareAt(float x, float y) const;
    // 0..1: how overgrown level rock tops are at a point (looks only): soil, moss and grass gather on them in the wet heat.
    float greenTopAt(float x, float y) const;
    // True where nothing of the generator's may stand (a Keep area or the landing's own meadow).
    // `mine` is the area whose own place is being put down: it doesn't keep that out.
    bool keepClear(float x, float y, const PlanArea* mine = nullptr) const;
    // The area kept for the place with this key; null when there is none.
    const PlanArea* holding(const std::string& key) const;

    float hillShare = -1.0f;      // of the map, in place of the world tile's; under 0 leaves that
    float mountainShare = -1.0f;
    float marsh = -1.0f;
    float skyRocks = -1.0f;       // the chance of floating rocks, in place of the biome's
    float skyRockX = -1.0f;       // where the biggest hangs, map metres; under 0 the seed finds a place
    float skyRockY = -1.0f;

    // The sea on one side, drawn where this place wants it (docs/design/coast-farms.md has the shape's numbers); on a map with
    // none of its own the world tile and the TerrainRules decide. All of it goes with the map's size but the beach's width.
    struct Shore {
        bool on = false;
        float deg = -90.0f;     // which way the sea lies: 0 east, 90 south, -90 north
        float away = 0.0f;      // from the map's middle to the mean shoreline, metres
        float bayM = 0.0f, baySpanM = 1.0f;    // how far bays and headlands shift it, and how wide they are
        float coveM = 0.0f, coveSpanM = 1.0f;
        float beachMinM = 0.0f, beachMaxM = 0.0f;
        float rockyShare = 0.0f;  // of the shore that is rough stone, not sand
    } shore;

private:
    static float shareIn(const PlanArea& a, float x, float y);

    std::vector<PlanArea> areas_;
    std::vector<std::array<float, 2>> river_;
    float rollM_ = 0.0f;      // how high the swells stand
    float rollWide_ = 150.0f;  // how far apart they are, cells
    float size_ = 1000.0f;
    float greenTops_ = 0.0f;
};

}  // namespace colony
