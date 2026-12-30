#pragma once

#include "ColonySim/Api.h"
#include "ColonySim/Cloth.h"

#include <cstdint>
#include <memory>
#include <string>
#include <vector>

namespace colony::cloth {

// The cloth of a glider or a parachute as it is drawn (docs/design/gliders.md section 7). While it opens, once it is torn, and
// when it comes down and is put away it is the game's own cloth (Cloth.h), on a coarse grid that carries the fine one; the rest of
// the time only a ripple runs through it, which costs next to nothing. Cosmetic: the sim never reads it. Plain C++, so it is tested
// and filmed without Unreal. Metres and seconds; the points lie round the hands that hold it, in the world's directions, z up.

enum class SailKind : uint8_t {
    Poled,  // on poles: front edge, keel and battens
    Wing,   // two skins on lines, sewn into cells
    Round,  // a parachute: its rows run round and meet
};

struct SailRest {
    SailKind kind = SailKind::Poled;
    std::string fabric = "linen";
    int rows = 0, columns = 0;      // rows along the span (Round: round it, the last row on the first), columns front to back
    std::vector<Vec> points;        // rows * columns, at rest, in the model's own frame
    std::vector<float> battens;     // Poled: where along the span (0 to 1) it is tied down, besides the front edge
    bool valid() const { return rows >= 3 && columns >= 3 && points.size() == static_cast<size_t>(rows) * static_cast<size_t>(columns); }
};

// Where its frame is and what it flies through, now.
struct SailPose {
    Vec across{1.0f, 0.0f, 0.0f}, ahead{0.0f, 1.0f, 0.0f}, up{0.0f, 0.0f, 1.0f};  // the model's x, y and z in the world
    float span = 1.0f, chord = 1.0f, high = 1.0f;  // how far it is opened out, each way
    Vec air;                   // the air that meets it, m/s: the wind less its own way through it
    float torn = 0.0f;         // 0 whole to 1 in shreds
    float ground = -1000.0f;   // how high the ground is here (below 0: under the hands)
    Vec moved;                 // how far the hands went since the last time
    float seconds = 0.0f;
    bool real = true;          // near enough for the real thing; else only the ripple
};

// How it is put away once its flier stands: 0 as it flew to 1 in the bag.
struct FoldPose {
    float span = 1.0f, chord = 1.0f, high = 1.0f;
    float down = 0.0f;         // how far the hands' end has sunk, metres
    float tip = 0.0f;          // nose down, degrees
    float gather = 0.0f;       // Wing, Round: how far the cloth has been pulled in
};
COLONY_API float foldSeconds(SailKind kind);
COLONY_API FoldPose foldPose(SailKind kind, float part);

class COLONY_API Sail {
public:
    void start(const SailRest& rest, const Fabric& fabric, uint32_t seed);
    // In the air, or while it opens. `opening`: its cloth still has to unfold.
    void fly(const SailPose& pose, float open);
    // On the ground. `part` as in foldPose; the pose is the frame's as that says.
    void fold(const SailPose& pose, float part);

    // The drawn cloth, one skin: points and normals; the picture place of point n is that of corner source()[n] moved by aside()[n]
    // of a row. The first rows * columns are the rest's own; torn edges follow.
    const std::vector<Vec>& points() const { return out_; }
    const std::vector<Vec>& normals() const { return normal_; }
    const std::vector<int>& triangles() const { return triangles_; }
    const std::vector<int>& source() const { return source_; }
    const std::vector<float>& aside() const { return aside_; }
    // Goes up when the triangles have changed: it tore.
    int version() const { return version_; }
    // Where its lines are sewn on (Wing, Round), for drawing them slack.
    std::vector<Vec> lineEnds() const;
    bool real() const { return share_ > 0.0f; }
    // How far its rips run, 0 to 1 of the chord each.
    const std::vector<Rip>& rips() const { return rips_; }
    float worstStretch() const { return sheet_ ? sheet_->worstStretch(0.98f) : 1.0f; }

private:
    struct Tear {
        float at = 0.0f;       // along the span
        float most = 0.0f;     // how far it runs in the end
        float after = 0.0f;    // from how torn on
        float now = 0.0f;
        int line = 0;          // the coarse column it runs along
        int row = 0;           // the fine row before it
        bool top = false;      // Wing: from the back edge over the top
    };
    Vec placed(const Vec& rest, const SailPose& pose) const;
    Vec coarseRest(int i, int j) const;
    std::vector<Vec> coarseWorn(const SailPose& pose) const;
    std::vector<float> reaches(float loose) const;
    void wake(const SailPose& pose, float open);
    void run(const SailPose& pose, const Shapes& shapes);
    void tear(const SailPose& pose);
    void shape();
    void draw(const SailPose& pose);
    bool gone(const Tear& tear, int column) const;
    float looseAt(float along, float back) const;

    SailRest rest_;
    Fabric fabric_;
    uint32_t seed_ = 1;
    int cols_ = 0, lines_ = 0;             // the coarse grid: along the span, front to back
    std::unique_ptr<Sheet> sheet_;
    std::vector<Vec> atRest_;                // the coarse grid as the frame alone would have it
    std::vector<Tear> tears_;
    std::vector<Rip> rips_;
    std::vector<Vec> out_, normal_;
    std::vector<int> triangles_, source_;
    std::vector<float> aside_;
    std::vector<uint8_t> half_;            // torn edge points: 0 not one, 1 before the rip, 2 after it
    float share_ = 0.0f;                   // how much of what is drawn is the real cloth
    float settled_ = 0.0f;                 // seconds since it was all open
    float clock_ = 0.0f, over_ = 0.0f;
    bool down_ = false;                    // it has been let go of
    int version_ = 0;
};

}  // namespace colony::cloth
