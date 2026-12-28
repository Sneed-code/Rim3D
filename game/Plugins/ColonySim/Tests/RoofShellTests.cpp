// Roof and ceiling shapes (docs/design/roof-shell.md): nothing open on any room shape. Rays shot from inside a roof must
// hit something, decks must cover every wall that carries them, and L, T and crooked buildings must join up.

#include "ColonySim/Construction.h"
#include "ColonySim/Defs.h"
#include "ColonySim/Map.h"
#include "ColonySim/PitchedRoofs.h"
#include "ColonySim/Random.h"
#include "ColonySim/RoofShell.h"
#include "ColonySim/Sim.h"
#include "ColonySim/Things.h"
#include "ColonySim/UpperFloors.h"

#include <doctest.h>

#include <cmath>
#include <memory>
#include <string>
#include <vector>

using namespace colony;

namespace {

int shellPick(Rng& rng, int lo, int hi) { return lo + static_cast<int>(rng.below(static_cast<uint32_t>(hi - lo + 1))); }

using ShellPlan = std::vector<std::string>;

// Rows from north to south: '#' a wall, '.' a covered cell, ' ' outside.
RoofGrid shellGrid(const ShellPlan& rows) {
    const int h = static_cast<int>(rows.size());
    const int w = static_cast<int>(rows[0].size());
    RoofGrid g;
    g.reset(-2, -2, w + 4, h + 4);
    for (int r = 0; r < h; ++r) {
        for (int x = 0; x < w; ++x) {
            const char c = rows[static_cast<size_t>(r)][static_cast<size_t>(x)];
            if (c == '#') {
                g.add(x, h - 1 - r, RoofCell::kWallBelow);
            } else if (c == '.') {
                g.add(x, h - 1 - r, RoofCell::kCovered);
            }
        }
    }
    return g;
}

const std::vector<ShellPlan>& shellPlans() {
    static const std::vector<ShellPlan> plans = {
        {"#######", "#.....#", "#.....#", "#.....#", "#######"},
        {"####    ", "#..#    ", "#..#    ", "#..#####", "#......#", "#......#", "########"},
        {"###########", "#.........#", "#.........#", "####...####", "   #...#   ", "   #...#   ", "   #####   "},
        {"  ####  ", "  #..#  ", "###..###", "#......#", "#......#", "###..###", "  #..#  ", "  ####  "},
        {"##########    ", "#........#    ", "#........#    ", "#........#    ", "#........#####", "#............#", "#............#", "#######......#",
         "      #......#", "      ########"},
        {"   ####   ", " ##....## ", "##......##", "#........#", "#........#", "##......##", " ##....## ", "   ####   "},
        {"#########", "#.......#", "#.#####.#", "#.#   #.#", "#.#   #.#", "#.#####.#", "#.......#", "#########"},
        {"###", "#.#", "###"},
    };
    return plans;
}

float shellGround(float, float) { return 3.0f; }

struct ShellRay {
    double ox, oy, oz, dx, dy, dz;
};

// Whether the ray meets any triangle of the mesh's body, either side of it.
bool shellHits(const RoofMesh& mesh, const ShellRay& r) {
    for (const RoofSurface& s : mesh.body) {
        for (size_t i = 0; i + 2 < s.indices.size(); i += 3) {
            const RoofVertex& a = s.vertices[s.indices[i]];
            const RoofVertex& b = s.vertices[s.indices[i + 1]];
            const RoofVertex& c = s.vertices[s.indices[i + 2]];
            const double e1x = b.x - a.x, e1y = b.y - a.y, e1z = b.z - a.z;
            const double e2x = c.x - a.x, e2y = c.y - a.y, e2z = c.z - a.z;
            const double px = r.dy * e2z - r.dz * e2y, py = r.dz * e2x - r.dx * e2z, pz = r.dx * e2y - r.dy * e2x;
            const double det = e1x * px + e1y * py + e1z * pz;
            if (std::abs(det) < 1.0e-12) {
                continue;
            }
            const double tx = r.ox - a.x, ty = r.oy - a.y, tz = r.oz - a.z;
            const double u = (tx * px + ty * py + tz * pz) / det;
            if (u < -1.0e-6 || u > 1.0 + 1.0e-6) {
                continue;
            }
            const double qx = ty * e1z - tz * e1y, qy = tz * e1x - tx * e1z, qz = tx * e1y - ty * e1x;
            const double v = (r.dx * qx + r.dy * qy + r.dz * qz) / det;
            if (v < -1.0e-6 || u + v > 1.0 + 1.0e-6) {
                continue;
            }
            if ((e2x * qx + e2y * qy + e2z * qz) / det > 1.0e-6) {
                return true;
            }
        }
    }
    return false;
}

// Rays from inside the loft, all round and up: how many find a way out.
int shellEscapes(const RoofPitchedInput& in, int rays) {
    RoofMesh mesh;
    buildPitchedRoof(in, shellGround, mesh);
    Rng rng(91);
    int out = 0;
    std::vector<CellPos> inside;
    for (int y = in.grid.minY; y < in.grid.minY + in.grid.sizeY; ++y) {
        for (int x = in.grid.minX; x < in.grid.minX + in.grid.sizeX; ++x) {
            if (in.grid.at(x, y) == RoofCell::kCovered || in.grid.at(x, y) == (RoofCell::kCovered | RoofCell::kMissing)) {
                inside.push_back(CellPos{x, y, 0});
            }
        }
    }
    if (inside.empty()) {
        return 0;  // all walls: no loft to look out of
    }
    for (int i = 0; i < rays; ++i) {
        const CellPos c = inside[static_cast<size_t>(shellPick(rng, 0, static_cast<int>(inside.size()) - 1))];
        const double turn = static_cast<double>(rng.unit()) * 6.28318530718;
        const double tilt = static_cast<double>(rng.unit()) * 1.4;
        ShellRay ray{c.x + 0.1 + 0.8 * static_cast<double>(rng.unit()), c.y + 0.1 + 0.8 * static_cast<double>(rng.unit()), 3.05,
                     std::cos(turn) * std::cos(tilt), std::sin(turn) * std::cos(tilt), std::sin(tilt)};
        out += shellHits(mesh, ray) ? 0 : 1;
    }
    return out;
}

}  // namespace

TEST_CASE("Roof shell: a ceiling covers its room and the walls round it, and stops at their outer face") {
    for (const ShellPlan& plan : shellPlans()) {
        const RoofGrid g = shellGrid(plan);
        for (int y = g.minY; y < g.minY + g.sizeY; ++y) {
            for (int x = g.minX; x < g.minX + g.sizeX; ++x) {
                const uint16_t parts = roofParts(g, x, y);
                const uint8_t cell = g.at(x, y);
                if ((cell & RoofCell::kCovered) != 0) {
                    CHECK(parts == 0x1FF);
                } else if ((cell & RoofCell::kWallBelow) != 0) {
                    CHECK((parts & 0x10) != 0);  // over the wall's middle
                    // Towards every wall and room cell beside it, and not towards the outside.
                    CHECK(((parts & 0x20) != 0) == (g.at(x + 1, y) != 0));
                    CHECK(((parts & 0x08) != 0) == (g.at(x - 1, y) != 0));
                    CHECK(((parts & 0x80) != 0) == (g.at(x, y + 1) != 0));
                    CHECK(((parts & 0x02) != 0) == (g.at(x, y - 1) != 0));
                } else {
                    CHECK(parts == 0);
                }
            }
        }
        // The same cells whether or not the sim laid the ceiling over the walls themselves.
        RoofGrid ring = g;
        for (uint8_t& c : ring.cells) {
            c = c != 0 ? static_cast<uint8_t>(c | RoofCell::kCovered) : c;
        }
        RoofMesh a, b;
        buildRoofDeck(g, RoofDeck{}, shellGround, a);
        buildRoofDeck(ring, RoofDeck{}, shellGround, b);
        CHECK(a.triangles() == b.triangles());
        // Straight up from any point of the room or of a wall there is a ceiling.
        Rng rng(5);
        for (int i = 0; i < 200; ++i) {
            const double x = static_cast<double>(rng.unit()) * g.sizeX + g.minX;
            const double y = static_cast<double>(rng.unit()) * g.sizeY + g.minY;
            if ((g.at(static_cast<int>(std::floor(x)), static_cast<int>(std::floor(y))) & RoofCell::kCovered) != 0) {
                CHECK(shellHits(a, ShellRay{x, y, 1.0, 0.0, 0.0, 1.0}));
            }
        }
    }
}

TEST_CASE("Roof shell: chunks of a map meet without a seam or a second edge") {
    const RoofGrid g = shellGrid(shellPlans()[4]);
    RoofMesh whole, parts;
    buildRoofDeck(g, RoofDeck{}, shellGround, whole);
    for (int half = 0; half < 2; ++half) {
        RoofDeck deck;
        deck.onlyX = half == 0 ? g.minX : 5;
        deck.onlyY = g.minY;
        deck.onlySizeX = half == 0 ? 5 - g.minX : g.minX + g.sizeX - 5;
        deck.onlySizeY = g.sizeY;
        buildRoofDeck(g, deck, shellGround, parts);
    }
    CHECK(whole.triangles() == parts.triangles());
}

TEST_CASE("Roof shell: no light gets into a gable, wing, crooked or hipped roof from any side") {
    for (size_t i = 0; i < shellPlans().size(); ++i) {
        CAPTURE(i);
        RoofPitchedInput in;
        in.grid = shellGrid(shellPlans()[i]);
        in.pitch.slope = std::tan(35.0 * 3.14159265 / 180.0);
        CHECK(shellEscapes(in, 1500) == 0);
        in.cover = RoofCover::tiles();
        in.pitch.shed = true;
        in.pitch.slope = std::tan(18.0 * 3.14159265 / 180.0);
        for (int up = 0; up < 4; ++up) {
            CAPTURE(up);
            in.pitch.shedUp = up;
            CHECK(shellEscapes(in, 500) == 0);
        }
    }
}

TEST_CASE("Roof shell: random buildings close too") {
    Rng rng(2026);
    for (int round = 0; round < 40; ++round) {
        CAPTURE(round);
        RoofGrid g;
        g.reset(0, 0, 18, 18);
        const int boxes = shellPick(rng, 1, 4);
        for (int b = 0; b < boxes; ++b) {
            // Each box touches the middle, so they are one building.
            const int x0 = shellPick(rng, 2, 8), y0 = shellPick(rng, 2, 8), x1 = shellPick(rng, 9, 15), y1 = shellPick(rng, 9, 15);
            for (int y = y0; y <= y1; ++y) {
                for (int x = x0; x <= x1; ++x) {
                    g.add(x, y, RoofCell::kCovered);
                }
            }
        }
        for (int y = 1; y < 17; ++y) {
            for (int x = 1; x < 17; ++x) {
                bool edge = false;
                for (int dy = -1; dy <= 1; ++dy) {
                    for (int dx = -1; dx <= 1; ++dx) {
                        edge = edge || (g.at(x + dx, y + dy) & RoofCell::kCovered) == 0;
                    }
                }
                if (edge && (g.at(x, y) & RoofCell::kCovered) != 0) {
                    g.add(x, y, RoofCell::kWallBelow);
                }
            }
        }
        RoofPitchedInput in;
        in.grid = g;
        CHECK(shellEscapes(in, 400) == 0);
    }
}

TEST_CASE("Roof shell: an L-shaped roof has a gable for each wing and one valley; a blown-out tile leaves a hole") {
    RoofPlan plan;
    const RoofGrid g = shellGrid(shellPlans()[1]);
    std::vector<uint8_t> want;
    for (const uint8_t c : g.cells) {
        want.push_back(c != 0 ? 1 : 0);
    }
    plan.build(g.minX, g.minY, g.sizeX, g.sizeY, want, RoofPitch{});
    CHECK_FALSE(plan.hipped());
    CHECK(plan.pieces().size() == 2);
    CHECK(plan.heightAt(0.001, 5.0) < 0.01);
    CHECK(plan.rise() > 1.0);
    RoofPitchedInput in;
    in.grid = shellGrid(shellPlans()[0]);
    CHECK(shellEscapes(in, 300) == 0);
    in.grid.add(3, 2, RoofCell::kMissing);
    CHECK(shellEscapes(in, 300) > 0);
}

TEST_CASE("Roof shell: the sim hands over a roof with its walls, and shells burst where the wings really are") {
    auto db = std::make_shared<DefDatabase>();
    std::vector<std::string> errors;
    DefDatabase::loadDirectory(COLONY_DATA_DIR, *db, errors);
    Sim sim(SimSettings{11, 48, 0, 0, true}, std::shared_ptr<const DefDatabase>(db));
    // An L: 10..16 by 10..14 and 10..14 by 15..20.
    const auto in = [](int x, int y) { return (x >= 10 && x <= 16 && y >= 10 && y <= 14) || (x >= 10 && x <= 14 && y >= 10 && y <= 20); };
    const DefId gable = sim.defs().idOf("Things", "RoofGable");
    const DefId wood = sim.defs().idOf("Things", "WoodLog");
    for (int y = 10; y <= 20; ++y) {
        for (int x = 10; x <= 16; ++x) {
            if (!in(x, y)) {
                continue;
            }
            const bool edge = !in(x - 1, y) || !in(x + 1, y) || !in(x, y - 1) || !in(x, y + 1) || !in(x + 1, y + 1);
            if (edge) {
                sim.things().spawn("Wall", CellPos{x, y, 0});
            }
        }
    }
    int placed = 0;
    for (int y = 10; y <= 20; ++y) {
        for (int x = 10; x <= 16; ++x) {
            if (in(x, y)) {
                CHECK(sim.upperFloors().lay(CellPos{x, y, 1}));
            }
        }
    }
    for (int y = 10; y <= 20; ++y) {
        for (int x = 10; x <= 16; ++x) {
            std::string error;
            placed += in(x, y) && sim.construction().placeBlueprint(gable, wood, CellPos{x, y, 1}, Rot4::North, error) != kNoEntity ? 1 : 0;
        }
    }
    CHECK(placed == 65);
    CHECK(sim.pitchedRoofs().roofs().size() == 1);
    if (sim.pitchedRoofs().roofs().empty()) {
        return;
    }
    const PitchedRoofs& roofs = sim.pitchedRoofs();
    const RoofPitchedInput shell = roofs.shellOf(roofs.roofs()[0]);
    CHECK((shell.grid.at(10, 10) & RoofCell::kWallBelow) != 0);
    CHECK((shell.grid.at(12, 12) & RoofCell::kWallBelow) == 0);
    CHECK((shell.grid.at(12, 12) & RoofCell::kMissing) != 0);  // only planned yet
    CHECK(shell.grid.at(16, 18) == 0);
    // The long wing's ridge runs along y at x 12.5; its eave at x 15 carries no height, the short wing's end does.
    CHECK(roofs.shapeAt(CellPos{12, 18, 1}).peak);
    CHECK(roofs.shapeAt(CellPos{12, 18, 1}).slopeAlongX);
    CHECK_FALSE(roofs.shapeAt(CellPos{16, 12, 1}).slopeAlongX);
}
