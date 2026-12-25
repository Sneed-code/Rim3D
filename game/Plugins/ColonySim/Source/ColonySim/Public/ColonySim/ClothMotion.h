#pragma once

#include "ColonySim/BlastAir.h"
#include "ColonySim/Cloth.h"

#include <cstdint>
#include <functional>
#include <string>
#include <vector>

namespace colony::cloth {

// Far cloth (docs/design/cloth.md): each kind of hang is simulated once at four strengths of wind and kept as a short film
// that repeats. A piece plays the film that fits the wind passing it, stretched to its own size, at its own moment. The
// material does that on the graphics card (ClothShader.hlsl); `pose` here is the same sum, so near pieces can start from
// what is on the screen and go back to it with nothing to see. **Change one, change the other.**

struct MotionShape {
    int cols = 24, rows = 32, frames = 64;
    float period = 4.0f;
    std::vector<float> strengths{0.15f, 0.7f, 1.5f, 2.5f};
};

struct Motion {
    MotionShape shape;
    int hangs = 0;
    // How far a point is from where it is in the flat frame, metres at the hang's own size. Frame `frames` is the middle of the film.
    // Rows of the picture: hang, strength, grid row; columns: frame, grid column.
    std::vector<Vec> film;
    int width() const { return (shape.frames + 1) * shape.cols; }
    int height() const { return hangs * static_cast<int>(shape.strengths.size()) * shape.rows; }
    const Vec& at(int hang, int level, int frame, int i, int j) const {
        const int row = (hang * static_cast<int>(shape.strengths.size()) + level) * shape.rows + j;
        return film[static_cast<size_t>(row) * static_cast<size_t>(width()) + static_cast<size_t>(frame * shape.cols + i)];
    }
};

COLONY_API bool readMotionShape(const std::string& json, MotionShape& out);
// Simulates every hang (a few seconds each). `only` -1: all.
COLONY_API Motion makeMotion(const Rules& rules, const MotionShape& shape, int only = -1);
// The wind a hang is filmed in, in its own frame.
COLONY_API Vec filmWind(const Hang& hang, float strength);

// The weather's wind as UWindSubsystem has it, plus the cloth's own clock.
struct WeatherNow {
    float dirX = 0.0f, dirY = 1.0f;
    float strength = 0.6f;
    float gustWave = 0.2417f;  // radians a metre
    float gustShare = 0.8f;
    float gustPhase = 0.0f;
    float clock = 0.0f;        // seconds
    float wet = 0.0f;
    BlastAirs blasts;          // only cloth near the eye feels them
};

// One piece as it stands in the world.
struct Piece {
    int hang = 0;
    float width = 1.0f, height = 1.0f;  // its own size, in its model's metres
    float scale = 1.0f;                 // of the instance
    Vec pivot;                          // the instance's place, metres: which gust it feels
    Vec origin;                         // the middle of its own top edge, metres: only live cloth needs it, to know what is near
    float yaw = 0.0f;                   // its turn, radians
    float open = 1.0f;                  // how open to the sky it is, 0 to 1: still under a roof
    float seed = 0.0f;                  // tells cloths of one model apart
};

COLONY_API float gustAt(const WeatherNow& weather, float x, float y);
// How hard the wind works on this piece now (the weather's strength, with the gust, its side and the water in it), 0 to about 4.
COLONY_API float pushOn(const Rules& rules, const Piece& piece, const WeatherNow& weather);
// Where the point (u, v) of the cloth is, from its place in the flat frame; the piece's own metres.
COLONY_API Vec pose(const Rules& rules, const Motion& motion, const Piece& piece, const WeatherNow& weather, float u, float v);

// The same for a piece at rest in still air.
COLONY_API Vec restOf(const Rules& rules, const Motion& motion, const Piece& piece, float u, float v);

// Near cloth: the pieces closest to the eye are simulated as they hang, with the bodies about them. A slot holds one piece; its
// share eases in and out over the far film.
class COLONY_API Live {
public:
    struct Want {
        uint64_t key = 0;
        Piece piece;
        float distance = 0.0f;
    };
    struct Slot {
        uint64_t key = 0;  // 0: empty
        Piece piece;
        float share = 0.0f;      // 0 film, 1 live
        std::vector<Vec> off;    // as `pose` gives it, on the motion's grid
        bool wanted = false;
        Sheet sheet;
    };
    // Runs a piece of work for 0 .. count - 1, on as many threads as there are; empty: one after the other. Every slot is on its own.
    using Spread = std::function<void(int count, const std::function<void(int)>& work)>;
    void start(const Rules& rules, const Motion& motion, int slots);
    // `wants` nearest first; capsules are in the world. Pieces past the slots stay on the film.
    void update(const std::vector<Want>& wants, const std::vector<Capsule>& bodies, const WeatherNow& weather, float seconds, int substeps, const Spread& spread = {},
                const Stir& stir = {});
    void clear();
    const std::vector<Slot>& slots() const { return slots_; }

private:
    void enter(Slot& slot, const Want& want, const WeatherNow& weather);
    const Rules* rules_ = nullptr;
    const Motion* motion_ = nullptr;
    std::vector<Slot> slots_;
};

}  // namespace colony::cloth
