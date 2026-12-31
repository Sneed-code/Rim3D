#pragma once

#include "ColonySim/Api.h"
#include "ColonySim/Entity.h"
#include "ColonySim/Grid.h"
#include "ColonySim/WayOver.h"

namespace colony {

class GlideSystem;
class Map;
class Things;

// Down from somewhere high by one's own glider (sneed 2026-12-23: "pawns can too and it should be in their ai! they can go home
// quickly off a high place", docs/design/gliders.md section 4). As a WayOver it takes a pawn off a floating top to anywhere on
// the ground its glider carries it to the near of; and off a cliff or a mountain, when that saves enough walking (`shortcut`).
// It never goes up. Nothing is kept: it leaves the edge in `setOut` itself, and `travel` waits until it is down.
class COLONY_API GlideWay final : public WayOver {
public:
    GlideWay(Things& things, Map& map, GlideSystem& glide) : things_(things), map_(map), glide_(glide) {}

    bool has(Entity pawn) override;
    bool reaches(Entity pawn, CellPos from, CellPos to) override;
    bool setOut(Entity pawn, CellPos to, CellPos& walk) override;
    bool travel(Entity pawn) override;
    bool busy(Entity pawn) const override;
    void comeDown(Entity) override {}  // it is on its way down as it is

    // Whether going off an edge beats a walk of `walkM` metres to `to`. True: go to `walk` (its own cell: it has jumped).
    bool shortcut(Entity pawn, CellPos to, float walkM, float mps, CellPos& walk);

private:
    struct Launch {
        CellPos edge;          // from here...
        float dirX = 1.0f;     // ...this way
        float dirY = 0.0f;
        float landX = 0.0f;    // to about here
        float landY = 0.0f;
        float walkM = 0.0f;    // to the edge
        float glideM = 0.0f;
        float restM = 0.0f;    // from where it lands
    };
    // The best edge near `from` to leave for `to` with this glide ratio. `saveUnder`: only one that takes less than this many seconds.
    bool plan(CellPos from, CellPos to, float ratio, float sink, float mps, float saveUnder, Launch& out) const;
    bool leave(Entity pawn, const Launch& at);
    bool drops(float x, float y, float z, float ux, float uy) const;

    Things& things_;
    Map& map_;
    GlideSystem& glide_;
};

}  // namespace colony
