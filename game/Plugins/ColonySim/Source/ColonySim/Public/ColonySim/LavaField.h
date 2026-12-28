#pragma once

#include "ColonySim/Api.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <map>
#include <memory>
#include <vector>

namespace colony {

class StateHasher;

// Lava that flows (docs/design/volcano.md "How lava flows"). Each square metre of ground holds a depth of molten rock with a heat of
// its own. It runs to its eight neighbours as a thick liquid that needs a push before it moves at all (a Bingham fluid: the way MAGFLOW,
// the program volcanologists use on Etna, reckons it): fast and thin where it is hot and steep, slow and thick where it has cooled or the
// land is flat, and not at all under a depth that depends on both. So it finds the valleys, builds its own banks, ponds behind a ridge
// and stops with a steep front by itself. It cools from above, a crust closes over what stands still and tears where it runs; what gets
// too cold is rock, and the ground is that much higher from then on. Nothing here knows of the game: LavaSystem does.
struct LavaNumbers {
    int every = 2;              // sim steps between two updates (30 steps are a real second)
    float gravity = 9.81f;
    float runny = 0.30f;        // how thick a liquid it is as it comes out (kinematic viscosity, m2/s)...
    float stiffen = 5.5f;       // ...times e to this for all its heat lost
    float yield = 0.007f;       // the depth times the slope it takes to move it when hot, metres...
    float yieldStiffen = 6.0f;
    float fastest = 6.0f;       // metres a second
    float cool = 0.0030f;       // heat lost a second by a bare metre (1 is all it has)
    float crustKeeps = 0.72f;   // a closed crust keeps in this share of that
    float crustGrow = 0.055f;   // of a crust closes a second over what stands still
    float crustTear = 0.45f;    // and is torn a second for each metre a second it runs
    float solid = 0.30f;        // with less heat than this it is rock
    float rockCool = 0.0022f;   // the heat hot rock loses a second
    float quench = 14.0f;       // so many times faster under water
    float thin = 0.02f;         // metres: a film this thin clings to where it is
};

struct LavaCell {
    float melt = 0.0f;   // metres of molten rock
    float heat = 0.0f;   // 1 as it comes out; under `solid` it is rock; 0 cold
    float crust = 0.0f;  // 0..1: how much of its skin is closed
    float rock = 0.0f;   // metres that have gone hard here and aren't the map's ground yet
    float laid = 0.0f;   // metres of the map's ground here that were lava once
    float vx = 0.0f, vy = 0.0f;  // how it runs, metres a second (for the look and for what floats on it)
    bool over = false;   // what stood or grew here has been seen to (LavaSystem)
    bool any() const { return melt > 0.0f || heat > 0.0f || rock > 0.0f || laid > 0.0f; }
};

class COLONY_API LavaField {
public:
    static constexpr int kChunk = 16;
    static constexpr int kStill = 40;
    static constexpr int kLazy = 8;
    // What it runs over, asked once for a chunk and again after `noteCell` or `noteAll`.
    struct Floor {
        float height = 0.0f;   // metres; of what stands there too, if it can't run through
        float water = -1.0e9f; // the surface of water standing there
        bool solid = false;    // a wall: it has to get over `height`
    };
    struct Chunk {
        int cx = 0, cy = 0;
        bool awake = true;     // something in it is hot
        bool fresh = false;    // `floor` is up to date
        int still = 0;         // updates since anything in it moved: past kStill it only cools, one update in kLazy
        uint64_t version = 0;  // goes up when it looks different
        std::array<LavaCell, kChunk * kChunk> cells{};
        std::array<Floor, kChunk * kChunk> floor{};
        std::array<float, kChunk * kChunk> dMelt{};  // what an update moves
        std::array<float, kChunk * kChunk> dHeat{};
        std::array<float, kChunk * kChunk> dvx{};
        std::array<float, kChunk * kChunk> dvy{};
    };

    LavaField(int width, int height, std::function<Floor(int, int)> floor);

    LavaNumbers numbers;

    int width() const { return width_; }
    int height() const { return height_; }
    // Lava wells up in a square: `metres` more of it, at this heat.
    void pour(int x, int y, float metres, float heat);
    // One update of `seconds`. What runs off the map is gone.
    void update(float seconds);
    void noteCell(int x, int y);
    void noteAll();

    const LavaCell* at(int x, int y) const;
    LavaCell* edit(int x, int y);
    // The chunks there are, in order (row by row).
    const std::map<int, std::unique_ptr<Chunk>>& chunks() const { return chunks_; }
    std::map<int, std::unique_ptr<Chunk>>& chunks() { return chunks_; }
    const Chunk* chunk(int cx, int cy) const;
    Chunk& make(int cx, int cy);
    int chunksWide() const { return wide_; }
    bool anyAwake() const;
    size_t awake() const;
    double molten() const;  // cubic metres
    double hard() const;
    double gone() const { return gone_; }
    int64_t updates() const { return updates_; }
    void restoreCount(int64_t updates, double gone) {
        updates_ = updates;
        gone_ = gone;
    }
    void clear();
    void hashState(StateHasher& h) const;

private:
    void refresh(Chunk& c);
    int width_ = 0, height_ = 0, wide_ = 0, high_ = 0;
    std::function<Floor(int, int)> floor_;
    std::map<int, std::unique_ptr<Chunk>> chunks_;
    std::vector<Chunk*> grid_;  // the same by place
    double gone_ = 0.0;
    int64_t updates_ = 0;
};

}  // namespace colony
