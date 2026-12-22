#include <cstdio>
#include <vector>
#include "ColonySim/BuildStages.h"
#include "ColonySim/WallKit.h"
using namespace colony; namespace bs = colony::stages; namespace wk = colony::wallkit;
static bool first = true;
static void site(const char* row, int col, float cx, float cy, const std::vector<bs::Placed>& v) {
    for (const auto& p : v) { printf("%s[\"%s\",%d,\"%s\",%f,%f,%f,%f,%f,%f,%f]", first ? "" : ",\n", row, col, bs::pieceName(p.piece), cx + p.x, cy + p.y, p.z, p.yaw, p.sx, p.sy, p.sz); first = false; }
}
int main() {
    const float mat[4] = {1, 1, 1, 1}, work[4] = {0.0f, 0.36f, 0.7f, 1.0f};
    printf("[");
    for (int c = 0; c < 4; ++c) {
        const bs::Look look = bs::lookOf(mat[c], work[c]);
        fprintf(stderr, "%d stage %d frame %.2f cover %.2f pile %.2f\n", c, (int)look.stage, look.frame, look.cover, look.pile);
        for (int w = 0; w < 2; ++w) {
            wk::Spec s; s.style = w ? wk::Style::Steel : wk::Style::Plank; for (int& v : s.variants) v = 2; if (!w) s.course = 0.2f;
            const auto q = [](int x, int y) { wk::CellSides r; auto k = [](int a, int b) { return b == 0 && a >= 0 && a < 4; }; r.kit = k(x, y);
                const int dx[4] = {0, 1, 0, -1}, dy[4] = {1, 0, -1, 0}; for (int i = 0; i < 4; ++i) r.side[i] = k(x + dx[i], y + dy[i]) ? wk::Side::Kit : wk::Side::Open; return r; };
            for (int x = 0; x < 4; ++x) {
                wk::Cell cell; cell.x = x; cell.y = 0;
                bs::Subject sub; sub.kind = w ? bs::Kind::Steel : bs::Kind::Timber; sub.shape = bs::Shape::Wall; sub.height = 3.0f; sub.ownFrame = true; sub.seed = 11u + 7u * x;
                sub.arms = (x < 3 ? bs::kEast : 0) | (x > 0 ? bs::kWest : 0); sub.freeSides = 5 | (x == 3 ? 2 : 0) | (x == 0 ? 8 : 0);
                const char* row = w ? "steel" : "wood";
                site(row, c, x - 1.5f, 0, c == 3 ? bs::leftovers(sub, 0.1f) : bs::dress(sub, look));
                if (work[c] <= 0) continue;
                for (const auto& p : wk::laidSoFar(wk::layout(s, cell, q), c == 3 ? 1.0f : bs::stepped(work[c]))) {
                    printf(",\n[\"%s\",%d,\"#%s\",%f,%f,%f,%f,%f,%f,%f]", row, c, wk::kindName(p.kind), x - 1.5f + p.box.centre.x, p.box.centre.y, p.box.centre.z, p.box.yaw, p.box.half.x * 2, p.box.half.y * 2, p.box.half.z * 2);
                }
            }
        }
        bs::Subject m; m.kind = bs::Kind::Steel; m.shape = bs::Shape::Block; m.sizeX = 3; m.sizeY = 2; m.height = 2.6f; m.ownFrame = true; m.machine = true; m.seed = 5; m.freeSides = 15;
        site("machine", c, 0, 0, c == 3 ? bs::leftovers(m, 0.1f) : bs::dress(m, look));
        for (int x = 0; x < 3; ++x) for (int y = 0; y < 3; ++y) {
            bs::Subject r; r.kind = bs::Kind::Steel; r.shape = bs::Shape::Slab; r.height = 0.38f; r.foot = 3.1f; r.ownFrame = true; r.seed = 3u + x + 5u * y;
            site("roof", c, x - 1.0f, y - 1.0f, c == 3 ? bs::leftovers(r, 0.1f) : bs::dress(r, look));
        }
    }
    printf("]\n");
}
