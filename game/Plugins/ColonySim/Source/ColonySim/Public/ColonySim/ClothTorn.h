#pragma once

#include "ColonySim/Cloth.h"
#include "ColonySim/ClothWorn.h"

#include <cstdint>
#include <vector>

namespace colony::cloth {

// The rag of a garment left on a torn piece of a body (docs/design/cloth.md "Torn cloth"): the same shell and the same solver as what is
// worn. It lies on the piece, its torn edges sag, fold over and settle on what is under them instead of standing off it, and it
// flutters while the piece flies. Everything in the piece's own space, metres; the piece may turn as it likes.
class COLONY_API TornCloth {
public:
    struct Start {
        std::vector<Vec> cloth;  // the garment's points
        std::vector<Vec> body;   // the points of the skin under it (not what hangs out of its cuts)
        std::vector<Vec> edge;   // points along its torn edges
        Vec up{0.0f, 0.0f, 1.0f};     // along the body, any length
        Vec front{0.0f, -1.0f, 0.0f};
        Fabric fabric;
        float scale = 1.0f;      // the body's size
        int cols = 32, rows = 14;
        uint32_t seed = 1;
    };
    // False where there is too little cloth to hang.
    bool start(const Start& in);

    // `down`: gravity less the piece's own speeding up, `air` the wind less its speed, both turned into its space. `ground` too.
    void step(float seconds, float time, const Vec& down, const Vec& air, const Plane* ground, float wet);
    void knock(const Vec& at, const Vec& speed, float radius) { sheet_.knock(at, speed, radius); still_ = lain_ = 0.0f; }
    // It has lain without moving for a while: no more steps until it is knocked.
    bool still() const { return still_ > 0.6f; }

    // How far a point of the garment, or of what hangs on its edges, moved from where it was cut, and how its normal turned.
    Vec moveOf(const Vec& at, Vec* turn = nullptr) const;
    // Works out the turns moveOf gives, once after stepping.
    void finish();

private:
    WornShell shell_;
    Sheet sheet_;
    Shapes shapes_;
    std::vector<Vec> off_, turns_;
    Vec down_;
    float still_ = 0.0f, lain_ = 0.0f;
};

}  // namespace colony::cloth
