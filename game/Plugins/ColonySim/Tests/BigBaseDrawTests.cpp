// What keeps big bases cheap to draw (docs/design/big-bases.md): walls laid again only where they changed, their light
// stand-ins, merged floors, and the lamps that get the real lights.

#include <doctest.h>

#include <algorithm>
#include <cmath>
#include <map>
#include <memory>
#include <set>
#include <string>
#include <utility>
#include <vector>

#include "ColonySim/BigBase.h"
#include "ColonySim/Defs.h"
#include "ColonySim/DrawBudget.h"
#include "ColonySim/Lights.h"
#include "ColonySim/Map.h"
#include "ColonySim/Random.h"
#include "ColonySim/Sim.h"
#include "ColonySim/WallKit.h"

using namespace colony;
using namespace colony::wallkit;

namespace {

using BbCell = std::pair<int, int>;

struct BbMap {
    std::set<BbCell> walls;
    std::set<BbCell> doors;
    std::set<BbCell> windows;

    CellSides at(int x, int y) const {
        CellSides s;
        s.kit = walls.count({x, y}) > 0;
        const int dx[4] = {0, 1, 0, -1};
        const int dy[4] = {1, 0, -1, 0};
        for (int i = 0; i < 4; ++i) {
            const BbCell n{x + dx[i], y + dy[i]};
            s.side[i] = walls.count(n) ? Side::Kit : (doors.count(n) ? Side::Other : Side::Open);
        }
        s.window.on = s.kit && windows.count({x, y}) > 0;
        return s;
    }
};

Spec bbSpec(Style style) {
    Spec s;
    s.style = style;
    for (int& v : s.variants) {
        v = 3;
    }
    s.course = style == Style::Plank ? 0.2f : 0.25f;
    return s;
}

std::vector<Piece> bbLay(const Spec& spec, const BbMap& map, const BbCell& c) {
    Cell cell;
    cell.x = c.first;
    cell.y = c.second;
    return layout(spec, cell, [&map](int x, int y) { return map.at(x, y); });
}

bool bbSame(const std::vector<Piece>& a, const std::vector<Piece>& b) {
    if (a.size() != b.size()) {
        return false;
    }
    for (std::size_t i = 0; i < a.size(); ++i) {
        const Piece& p = a[i];
        const Piece& q = b[i];
        if (p.kind != q.kind || p.variant != q.variant || p.attach != q.attach || p.box.yaw != q.box.yaw || p.box.centre.x != q.box.centre.x ||
            p.box.centre.y != q.box.centre.y || p.box.centre.z != q.box.centre.z || p.box.half.x != q.box.half.x || p.box.half.y != q.box.half.y ||
            p.box.half.z != q.box.half.z) {
            return false;
        }
    }
    return true;
}

bool bbSidesSame(const CellSides& a, const CellSides& b) {
    return a.kit == b.kit && a.window.on == b.window.on && std::equal(a.side, a.side + 4, b.side);
}

}  // namespace

TEST_CASE("big bases: laying only the affected walls again gives the same walls as laying them all") {
    for (const Style style : {Style::Masonry, Style::Plank, Style::Log, Style::Steel}) {
        const Spec spec = bbSpec(style);
        BbMap map;
        // Rooms sharing walls, 6 x 8 cells each.
        for (int y = 0; y <= 24; ++y) {
            for (int x = 0; x <= 24; ++x) {
                if (x % 6 == 0 || y % 8 == 0) {
                    map.walls.insert({x, y});
                }
            }
        }
        std::map<BbCell, std::vector<Piece>> laid;
        for (const BbCell& c : map.walls) {
            laid[c] = bbLay(spec, map, c);
        }
        Rng rng(77);
        for (int edit = 0; edit < 60; ++edit) {
            const BbMap before = map;
            const BbCell c{static_cast<int>(rng.below(25)), static_cast<int>(rng.below(25))};
            switch (rng.below(4)) {
                case 0: map.walls.erase(c); map.windows.erase(c); break;
                case 1: map.walls.insert(c); map.doors.erase(c); break;
                case 2: map.walls.erase(c); map.windows.erase(c); map.doors.insert(c); break;
                default: if (map.walls.count(c)) { map.windows.insert(c); } break;
            }
            std::vector<CellXY> changed;
            for (int y = -1; y <= 26; ++y) {
                for (int x = -1; x <= 26; ++x) {
                    const CellSides was = before.at(x, y);
                    const CellSides is = map.at(x, y);
                    if ((was.kit || is.kit) && !bbSidesSame(was, is)) {
                        changed.push_back({x, y});
                    }
                }
            }
            const std::vector<CellXY> affected = affectedCells(changed, [&map](int x, int y) { return map.walls.count({x, y}) > 0; });
            for (const CellXY& a : affected) {
                laid.erase({a.x, a.y});
                if (map.walls.count({a.x, a.y})) {
                    laid[{a.x, a.y}] = bbLay(spec, map, {a.x, a.y});
                }
            }
            CHECK(laid.size() == map.walls.size());
            for (const BbCell& w : map.walls) {
                CHECK(bbSame(laid.at(w), bbLay(spec, map, w)));
            }
        }
    }
}

TEST_CASE("big bases: a wall's light stand-in is a few boxes inside the wall, open at windows and holes") {
    for (const Style style : {Style::Masonry, Style::Plank, Style::Log, Style::Steel}) {
        CAPTURE(static_cast<int>(style));
        const Spec spec = bbSpec(style);
        BbMap map;
        for (int x = 0; x < 12; ++x) {
            map.walls.insert({x, 0});
        }
        std::vector<Slab> slabs;
        std::size_t pieceCount = 0;
        const auto gather = [&]() {
            slabs.clear();
            pieceCount = 0;
            for (const BbCell& c : map.walls) {
                const std::vector<Piece> pieces = bbLay(spec, map, c);
                pieceCount += pieces.size();
                for (Slab s : lightSlabs(spec, Cell{}, map.at(c.first, c.second), pieces, {})) {
                    s.min.x += static_cast<float>(c.first) + 0.5f;
                    s.max.x += static_cast<float>(c.first) + 0.5f;
                    s.min.y += static_cast<float>(c.second) + 0.5f;
                    s.max.y += static_cast<float>(c.second) + 0.5f;
                    slabs.push_back(s);
                }
            }
            slabs = joinSlabs(slabs, 0.03f);
        };
        gather();
        CHECK(slabs.size() == 1);
        CHECK(slabs.size() * 10 < pieceCount);
        CHECK(slabs[0].min.x < 0.3f);
        CHECK(slabs[0].max.x > 11.7f);
        CHECK(slabs[0].min.y >= 0.5f - 0.125f);
        CHECK(slabs[0].max.y <= 0.5f + 0.125f);
        CHECK(slabs[0].max.y > slabs[0].min.y);
        CHECK(slabs[0].max.z > 2.9f);

        // A window: nothing stands in its opening.
        map.windows.insert({5, 0});
        gather();
        CHECK(slabs.size() >= 3);
        CHECK(slabs.size() <= 6);
        for (const Slab& s : slabs) {
            const bool inside = s.min.x < 5.5f && s.max.x > 5.5f && s.min.z < 1.5f && s.max.z > 1.5f;
            CHECK_FALSE(inside);
        }

        // A wall with a big hole has no stand-in, one with a chip keeps it.
        const std::vector<Piece> pieces = bbLay(spec, map, {8, 0});
        if (pieces.size() >= 8) {
            std::vector<bool> gone(pieces.size(), true);
            CHECK(lightSlabs(spec, Cell{}, map.at(8, 0), pieces, gone).empty());
            std::fill(gone.begin(), gone.end(), false);
            CHECK(lightSlabs(spec, Cell{}, map.at(8, 0), pieces, gone).size() <= 1);
        }
    }
}

TEST_CASE("big bases: floors merge into rectangles that cover every cell once") {
    std::vector<draw::Tile> tiles;
    Rng rng(5);
    std::map<BbCell, uint64_t> look;
    for (int y = -20; y < 40; ++y) {
        for (int x = -20; x < 40; ++x) {
            if (rng.below(10) == 0) {
                continue;
            }
            look[{x, y}] = rng.below(12) == 0 ? 2U : 1U;
        }
    }
    for (const auto& [cell, l] : look) {
        tiles.push_back({cell.first, cell.second, l});
    }
    const std::vector<draw::TileRect> rects = draw::mergeTiles(tiles, 16);
    std::map<BbCell, int> covered;
    for (const draw::TileRect& r : rects) {
        CHECK(std::floor(r.x / 16.0) == std::floor((r.x + r.w - 1) / 16.0));
        CHECK(std::floor(r.y / 16.0) == std::floor((r.y + r.h - 1) / 16.0));
        for (int y = r.y; y < r.y + r.h; ++y) {
            for (int x = r.x; x < r.x + r.w; ++x) {
                ++covered[{x, y}];
                CHECK(look.count({x, y}) == 1);
                CHECK(look.at({x, y}) == r.look);
            }
        }
    }
    CHECK(covered.size() == look.size());
    CHECK(std::all_of(covered.begin(), covered.end(), [](const auto& c) { return c.second == 1; }));
    CHECK(rects.size() < tiles.size() * 2 / 3);

    // A plain hall: one rectangle a block, whatever order its cells come in.
    std::vector<draw::Tile> hall;
    for (int i = 32 * 32 - 1; i >= 0; --i) {
        hall.push_back({i % 32, i / 32, 7});
    }
    CHECK(draw::mergeTiles(hall, 16).size() == 4);
    CHECK(draw::mergeTiles({}, 16).empty());
}

TEST_CASE("big bases: lamps keep their lights, fade in and out, and never use more than there are") {
    draw::LightBudget budget;
    budget.reset(12);
    // A row of lamps 4 m apart, the camera flying along it.
    const auto wantsAt = [](float camera) {
        std::vector<draw::LightWant> wants;
        for (int i = 0; i < 40; ++i) {
            wants.push_back({static_cast<uint64_t>(i + 1), std::fabs(static_cast<float>(i) * 4.0f - camera) + 3.0f, true, true});
        }
        return wants;
    };
    budget.update(wantsAt(0.0f), 8, 2, 0.016f);
    int lit = 0;
    for (const draw::LightSlot& s : budget.slots()) {
        lit += s.want >= 0 ? 1 : 0;
        if (s.want >= 0) {
            CHECK(s.shown == 1.0f);  // a game that just loaded has its lights at once
            CHECK(s.want < 8);
        }
    }
    CHECK(lit == 8);
    std::vector<draw::LightSlot> last = budget.slots();
    for (int frame = 1; frame < 900; ++frame) {
        const float camera = static_cast<float>(frame) * 0.15f;
        budget.update(wantsAt(camera), 8, 2, 0.016f);
        int shadows = 0;
        int kept = 0;
        std::set<uint64_t> keys;
        for (std::size_t i = 0; i < budget.slots().size(); ++i) {
            const draw::LightSlot& s = budget.slots()[i];
            if (s.want < 0) {
                CHECK(last[i].shown < 0.06f);  // gone only once it had faded out
                continue;
            }
            CHECK(keys.insert(s.key).second);
            shadows += s.shadows ? 1 : 0;
            kept += s.leaving ? 0 : 1;
            if (last[i].want >= 0 && last[i].key == s.key) {
                CHECK(std::fabs(s.shown - last[i].shown) < 0.06f);
            } else {
                CHECK(s.shown < 0.06f);  // a new lamp in the slot starts dark
                CHECK(last[i].shown < 0.06f);
            }
        }
        CHECK(kept == 8);  // the rest are only fading out
        CHECK(shadows <= 6);  // 2, and those of lamps still fading out
        // The lamp the camera is over always shines.
        const uint64_t nearest = static_cast<uint64_t>(std::lround(camera / 4.0f)) + 1;
        const bool shines = std::any_of(budget.slots().begin(), budget.slots().end(), [nearest](const draw::LightSlot& s) { return s.key == nearest && s.shown > 0.9f; });
        CHECK(shines);
        last = budget.slots();
    }
    // Standing still, nothing changes hands; a lamp that is destroyed goes dark at once.
    std::vector<draw::LightWant> wants = wantsAt(80.0f);
    for (int frame = 0; frame < 60; ++frame) {
        budget.update(wants, 8, 2, 0.016f);
    }
    last = budget.slots();
    for (draw::LightWant& w : wants) {
        w.distance += w.key % 2 ? 0.3f : -0.3f;  // the camera sways
    }
    budget.update(wants, 8, 2, 0.016f);
    for (std::size_t i = 0; i < last.size(); ++i) {
        CHECK(budget.slots()[i].key == last[i].key);
        CHECK(budget.slots()[i].shadows == last[i].shadows);
    }
    budget.update({}, 8, 2, 0.016f);
    CHECK(std::all_of(budget.slots().begin(), budget.slots().end(), [](const draw::LightSlot& s) { return s.want < 0; }));

    // Lamps behind the camera give way to those in view.
    budget.reset(6);
    wants.clear();
    for (int i = 0; i < 20; ++i) {
        wants.push_back({static_cast<uint64_t>(i + 1), 10.0f + static_cast<float>(i) * 0.1f, i >= 10, true});
    }
    budget.update(wants, 4, 1, 0.016f);
    for (const draw::LightSlot& s : budget.slots()) {
        CHECK((s.want < 0 || s.want >= 10));
    }
}

// What the layout costs, for docs/design/big-bases.md: run with --no-skip.
TEST_CASE("big bases: layout cost" * doctest::skip()) {
    for (const Style style : {Style::Masonry, Style::Plank, Style::Log, Style::Steel}) {
        const Spec spec = bbSpec(style);
        BbMap map;
        for (int y = 0; y <= 96; ++y) {
            for (int x = 0; x <= 96; ++x) {
                if (x % 6 == 0 || y % 8 == 0) {
                    map.walls.insert({x, y});
                }
            }
        }
        std::size_t pieces = 0;
        std::vector<Slab> slabs;
        for (const BbCell& c : map.walls) {
            const std::vector<Piece> laid = bbLay(spec, map, c);
            pieces += laid.size();
            for (Slab s : lightSlabs(spec, Cell{}, map.at(c.first, c.second), laid, {})) {
                s.min.x += static_cast<float>(c.first);
                s.max.x += static_cast<float>(c.first);
                s.min.y += static_cast<float>(c.second);
                s.max.y += static_cast<float>(c.second);
                slabs.push_back(s);
            }
        }
        MESSAGE("style " << static_cast<int>(style) << ": " << map.walls.size() << " walls, " << pieces << " pieces, " << joinSlabs(slabs, 0.03f).size() << " stand-ins, one edit lays "
                         << affectedCells({{6, 8}, {7, 8}, {5, 8}}, [&map](int x, int y) { return map.walls.count({x, y}) > 0; }).size() << " walls");
    }
}

TEST_CASE("big bases: the test base stands, is roofed and lit, comes out the same every time, and its walls come and go") {
    auto defs = std::make_shared<DefDatabase>();
    std::vector<std::string> errors;
    CHECK(DefDatabase::loadDirectory(COLONY_DATA_DIR, *defs, errors));
    SimSettings settings{42, 128, 0, 0};
    settings.flatMap = true;
    BigBaseSpec spec;
    spec.corner = CellPos{20, 20, 0};
    spec.roomsX = 6;
    spec.roomsY = 6;
    uint64_t hashes[2] = {};
    for (int run = 0; run < 2; ++run) {
        Sim sim(settings, defs);
        const BigBaseCounts counts = setUpBigBase(sim, spec);
        MESSAGE("rooms " << counts.rooms << ", walls " << counts.walls << ", doors " << counts.doors << ", windows " << counts.windows << ", floors " << counts.floors << ", furniture "
                         << counts.furniture << ", lamps " << counts.lamps << ", stacks " << counts.stacks);
        CHECK(counts.rooms == 36);
        CHECK(counts.walls + counts.doors == bigBaseSizeX(spec) * 7 + bigBaseSizeY(spec) * 7 - 49);
        CHECK(counts.doors == 36);
        CHECK(counts.windows >= 30);
        CHECK(counts.floors == 36 * 35);
        CHECK(counts.furniture >= 36 * 3);
        CHECK(counts.lamps == 36);
        CHECK(counts.stacks >= 36);
        for (int i = 0; i < 120; ++i) {
            sim.step();
        }
        int roofed = 0;
        for (int ry = 0; ry < 6; ++ry) {
            for (int rx = 0; rx < 6; ++rx) {
                roofed += sim.map().roof(CellPos{20 + rx * 8 + 4, 20 + ry * 6 + 3, 0}) != Roof::None ? 1 : 0;
            }
        }
        CHECK(roofed == 36);
        CHECK(sim.lights().sources().size() == 36);
        const CellPos wall = editBigBase(sim, spec, 0);
        CHECK(sim.map().buildingAt(wall) == kNoEntity);
        editBigBase(sim, spec, 1);
        CHECK(sim.map().buildingAt(wall) != kNoEntity);
        for (int edit = 2; edit < 40; ++edit) {
            editBigBase(sim, spec, edit);
        }
        sim.step();
        hashes[run] = sim.stateHash();
    }
    CHECK(hashes[0] == hashes[1]);
}
