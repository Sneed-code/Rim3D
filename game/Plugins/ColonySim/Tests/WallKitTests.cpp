// Photoreal wall kits: the layout (WallKit.h, docs/design/wall-kits.md).

#include <doctest.h>

#include <algorithm>
#include <cmath>
#include <map>
#include <set>
#include <utility>
#include <vector>

#include "ColonySim/WallKit.h"

using namespace colony;
using namespace colony::wallkit;

namespace {

struct WkBox {
    float x0, x1, y0, y1, z0, z1;
};

// A piece's bounds in whole-map metres (pieces are only ever turned in quarter turns).
WkBox wkBounds(const Piece& p, int cx, int cy) {
    const float c = std::fabs(std::cos(p.box.yaw));
    const float hx = c > 0.5f ? p.box.half.x : p.box.half.y;
    const float hy = c > 0.5f ? p.box.half.y : p.box.half.x;
    const float x = static_cast<float>(cx) + 0.5f + p.box.centre.x;
    const float y = static_cast<float>(cy) + 0.5f + p.box.centre.y;
    return WkBox{x - hx, x + hx, y - hy, y + hy, p.box.centre.z - p.box.half.z, p.box.centre.z + p.box.half.z};
}

float wkOverlap(const WkBox& a, const WkBox& b) {
    const float dx = std::min(a.x1, b.x1) - std::max(a.x0, b.x0);
    const float dy = std::min(a.y1, b.y1) - std::max(a.y0, b.y0);
    const float dz = std::min(a.z1, b.z1) - std::max(a.z0, b.z0);
    return dx > 1e-3f && dy > 1e-3f && dz > 1e-3f ? dx * dy * dz : 0.0f;
}

struct WkMap {
    std::set<std::pair<int, int>> walls;
    std::set<std::pair<int, int>> doors;
    std::map<std::pair<int, int>, Opening> windows;

    CellSides at(int x, int y) const {
        CellSides s;
        s.kit = walls.count({x, y}) > 0;
        const int dx[4] = {0, 1, 0, -1};
        const int dy[4] = {1, 0, -1, 0};
        for (int i = 0; i < 4; ++i) {
            const std::pair<int, int> n{x + dx[i], y + dy[i]};
            s.side[i] = walls.count(n) ? Side::Kit : (doors.count(n) ? Side::Other : Side::Open);
        }
        const auto w = windows.find({x, y});
        if (w != windows.end()) {
            s.window = w->second;
        }
        return s;
    }
    Query query() const {
        return [this](int x, int y) { return at(x, y); };
    }
};

Spec wkSpec(Style style) {
    Spec s;
    s.style = style;
    for (int& v : s.variants) {
        v = 2;
    }
    if (style == Style::Masonry) {
        s.course = 0.25f;
    } else if (style == Style::Plank) {
        s.course = 0.2f;
    } else if (style == Style::Log) {
        s.course = 0.25f;
    }
    return s;
}

struct WkLaid {
    Piece piece;
    WkBox bounds;
    int cx, cy;
};

std::vector<WkLaid> wkLayAll(const Spec& spec, const WkMap& map) {
    std::vector<WkLaid> out;
    const Query q = map.query();
    for (const auto& c : map.walls) {
        Cell cell;
        cell.x = c.first;
        cell.y = c.second;
        for (const Piece& p : layout(spec, cell, q)) {
            out.push_back(WkLaid{p, wkBounds(p, c.first, c.second), c.first, c.second});
        }
    }
    return out;
}

bool wkSolid(Kind k) { return k != Kind::Fill && k != Kind::CornerBoard && k != Kind::EndBoard && k != Kind::CornerAngle; }

}  // namespace

TEST_CASE("wall kits: a straight stone wall is bonded, toothed at its free ends and never doubled") {
    WkMap map;
    for (int x = 10; x < 14; ++x) {
        map.walls.insert({x, 5});
    }
    const Spec spec = wkSpec(Style::Masonry);
    const std::vector<WkLaid> laid = wkLayAll(spec, map);
    if (!(!laid.empty())) { CHECK(!laid.empty()); return; }
    // Per course: the blocks fill the run (4 m), every other course 0.25 short at each free end; no two overlap.
    for (int c = 0; c < 12; ++c) {
        float total = 0.0f;
        float lo = 1e9f, hi = -1e9f;
        for (const WkLaid& l : laid) {
            if (l.piece.kind == Kind::Fill || std::fabs(l.bounds.z0 - 0.25f * static_cast<float>(c)) > 1e-3f) {
                continue;
            }
            total += l.bounds.x1 - l.bounds.x0;
            lo = std::min(lo, l.bounds.x0);
            hi = std::max(hi, l.bounds.x1);
            CHECK(l.bounds.y1 - l.bounds.y0 == doctest::Approx(0.25f));
        }
        const float want = c % 2 == 0 ? 4.0f : 3.5f;
        CHECK(total == doctest::Approx(want).epsilon(0.001));
        CHECK(lo == doctest::Approx(c % 2 == 0 ? 10.0f : 10.25f));
        CHECK(hi == doctest::Approx(c % 2 == 0 ? 14.0f : 13.75f));
    }
    for (std::size_t i = 0; i < laid.size(); ++i) {
        for (std::size_t j = i + 1; j < laid.size(); ++j) {
            if (wkSolid(laid[i].piece.kind) && wkSolid(laid[j].piece.kind)) {
                CHECK(wkOverlap(laid[i].bounds, laid[j].bounds) == 0.0f);
            }
        }
    }
    // The same wall always lays the same.
    const std::vector<WkLaid> again = wkLayAll(spec, map);
    if (!(again.size() == laid.size())) { CHECK(again.size() == laid.size()); return; }
    for (std::size_t i = 0; i < laid.size(); ++i) {
        CHECK(again[i].piece.variant == laid[i].piece.variant);
        CHECK(again[i].bounds.x0 == laid[i].bounds.x0);
    }
}

TEST_CASE("wall kits: a lone stone wall is a toothed 1 m piece; a wall against a door ends flush") {
    WkMap map;
    map.walls.insert({0, 0});
    const Spec spec = wkSpec(Style::Masonry);
    std::vector<WkLaid> laid = wkLayAll(spec, map);
    float even = 0.0f, odd = 0.0f;
    for (const WkLaid& l : laid) {
        if (l.piece.kind == Kind::Fill) {
            continue;
        }
        if (std::fabs(l.bounds.z0) < 1e-3f) {
            even += l.bounds.x1 - l.bounds.x0;
        } else if (std::fabs(l.bounds.z0 - 0.25f) < 1e-3f) {
            odd += l.bounds.x1 - l.bounds.x0;
        }
    }
    CHECK(even == doctest::Approx(1.0f));
    CHECK(odd == doctest::Approx(0.5f));

    map.doors.insert({1, 0});
    laid = wkLayAll(spec, map);
    float hi = -1e9f;
    for (const WkLaid& l : laid) {
        if (l.piece.kind != Kind::Fill && std::fabs(l.bounds.z0 - 0.25f) < 1e-3f) {
            hi = std::max(hi, l.bounds.x1);
        }
    }
    CHECK(hi == doctest::Approx(1.0f));  // flush at the door on the toothed course too
}

TEST_CASE("wall kits: stone corners and T-joins interlock course by course without overlaps") {
    WkMap map;
    for (int x = 0; x < 5; ++x) {
        map.walls.insert({x, 0});
    }
    for (int y = 1; y < 4; ++y) {
        map.walls.insert({0, y});  // a corner at (0,0)
        map.walls.insert({2, y});  // a T at (2,0)
    }
    const Spec spec = wkSpec(Style::Masonry);
    const std::vector<WkLaid> laid = wkLayAll(spec, map);
    for (std::size_t i = 0; i < laid.size(); ++i) {
        for (std::size_t j = i + 1; j < laid.size(); ++j) {
            if (wkSolid(laid[i].piece.kind) && wkSolid(laid[j].piece.kind)) {
                const float o = wkOverlap(laid[i].bounds, laid[j].bounds);
                CHECK(o == 0.0f);
            }
        }
    }
    // The corner's post square (x 0.375..0.625, y 0.375..0.625) is filled in every course, by the east-west wall in even
    // courses and the north-south wall in odd ones.
    for (int c = 0; c < 12; ++c) {
        bool filled = false;
        bool byX = false;
        for (const WkLaid& l : laid) {
            if (l.piece.kind == Kind::Fill || std::fabs(l.bounds.z0 - 0.25f * static_cast<float>(c)) > 1e-3f) {
                continue;
            }
            if (l.bounds.x0 <= 0.38f && l.bounds.x1 >= 0.62f && l.bounds.y0 <= 0.38f && l.bounds.y1 >= 0.62f) {
                filled = true;
                byX = (l.bounds.x1 - l.bounds.x0) > (l.bounds.y1 - l.bounds.y0);
            }
        }
        CHECK(filled);
        CHECK(byX == (c % 2 == 0));
    }
}

TEST_CASE("wall kits: a window's opening stays clear in every kit") {
    for (Style style : {Style::Masonry, Style::Plank, Style::Log, Style::Steel}) {
        WkMap map;
        for (int x = 0; x < 3; ++x) {
            map.walls.insert({x, 0});
        }
        Opening w;
        w.on = true;
        map.windows[{1, 0}] = w;
        const Spec spec = wkSpec(style);
        const std::vector<WkLaid> laid = wkLayAll(spec, map);
        const WkBox opening{1.5f - 0.39f, 1.5f + 0.39f, 0.0f, 1.0f, w.sill + 0.01f, w.lintel - 0.01f};
        int inside = 0;
        for (const WkLaid& l : laid) {
            if (wkOverlap(l.bounds, opening) > 0.0f) {
                ++inside;
            }
        }
        CHECK(inside == 0);
    }
}

TEST_CASE("wall kits: steel sheets are sized by the run (1 m lone, bigger sheets on long runs)") {
    const Spec spec = wkSpec(Style::Steel);
    const auto sheetsOf = [&](int length) {
        WkMap map;
        for (int x = 0; x < length; ++x) {
            map.walls.insert({x, 0});
        }
        std::vector<float> widths;
        for (const WkLaid& l : wkLayAll(spec, map)) {
            if (l.piece.kind == Kind::Sheet1 || l.piece.kind == Kind::Sheet2 || l.piece.kind == Kind::Sheet3) {
                widths.push_back(l.bounds.x1 - l.bounds.x0);
                CHECK(l.bounds.y1 - l.bounds.y0 == doctest::Approx(0.02f));
                CHECK(l.bounds.z1 - l.bounds.z0 == doctest::Approx(3.0f));
            }
        }
        return widths;
    };
    std::vector<float> w = sheetsOf(1);
    if (!(w.size() == 1)) { CHECK(w.size() == 1); return; }
    CHECK(w[0] == doctest::Approx(1.0f));
    w = sheetsOf(4);
    if (!(w.size() == 2)) { CHECK(w.size() == 2); return; }
    CHECK(w[0] == doctest::Approx(2.0f));
    w = sheetsOf(9);
    if (!(w.size() == 3)) { CHECK(w.size() == 3); return; }
    CHECK(w[0] == doctest::Approx(3.0f));
    // A lone steel wall: posts at both sides and rails across, behind the sheet.
    WkMap lone;
    lone.walls.insert({0, 0});
    int posts = 0, rails = 0;
    for (const WkLaid& l : wkLayAll(spec, lone)) {
        posts += l.piece.kind == Kind::Post ? 1 : 0;
        rails += l.piece.kind == Kind::Rail ? 1 : 0;
    }
    CHECK(posts >= 2);
    CHECK(rails == 4);
}

TEST_CASE("wall kits: log walls cross at corners half a log apart, logs run past the corner") {
    WkMap map;
    for (int x = 0; x < 3; ++x) {
        map.walls.insert({x, 0});
    }
    for (int y = 1; y < 3; ++y) {
        map.walls.insert({0, y});
    }
    const Spec spec = wkSpec(Style::Log);
    const std::vector<WkLaid> laid = wkLayAll(spec, map);
    float minX = 1e9f, minY = 1e9f;
    bool halfLog = false;
    for (const WkLaid& l : laid) {
        if (l.piece.kind == Kind::Fill) {
            continue;
        }
        minX = std::min(minX, l.bounds.x0);
        minY = std::min(minY, l.bounds.y0);
        if (l.piece.kind == Kind::HalfLog && l.bounds.z0 < 1e-3f) {
            halfLog = true;
            CHECK(l.bounds.y1 - l.bounds.y0 > l.bounds.x1 - l.bounds.x0);  // the north-south wall's foot
        }
    }
    CHECK(halfLog);
    CHECK(minX == doctest::Approx(0.5f - 0.125f - 0.2f));
    CHECK(minY == doctest::Approx(0.5f - 0.125f - 0.2f));
}

TEST_CASE("wall kits: plank walls have studs, plates and boards on both faces; hole kits keep their source") {
    WkMap map;
    for (int x = 0; x < 2; ++x) {
        map.walls.insert({x, 0});
    }
    const Spec spec = wkSpec(Style::Plank);
    Cell cell;
    const std::vector<Piece> pieces = layout(spec, cell, map.query());
    int planksN = 0, planksS = 0, studs = 0, plates = 0, ends = 0;
    for (const Piece& p : pieces) {
        if (p.kind == Kind::Plank) {
            (p.box.centre.y > 0 ? planksN : planksS) += 1;
        }
        studs += p.kind == Kind::Stud ? 1 : 0;
        plates += p.kind == Kind::Plate ? 1 : 0;
        ends += p.kind == Kind::EndBoard ? 1 : 0;
    }
    CHECK(planksN >= 15);
    CHECK(planksS >= 15);
    CHECK(studs >= 2);
    CHECK(plates == 2);
    CHECK(ends == 1);
    std::vector<int> pieceOf;
    const std::vector<wallfx::Laid> boxes = holeBoxes(spec, pieces, pieceOf);
    CHECK(boxes.size() == pieceOf.size());
    const wallfx::Kit kit = wallfx::makeKitLaid(boxes, holePattern(spec.style), 7U);
    if (!(kit.source.size() == kit.pieces.size())) { CHECK(kit.source.size() == kit.pieces.size()); return; }
    for (int s : kit.source) {
        CHECK(s >= 0);
        CHECK(s < static_cast<int>(boxes.size()));
    }
    float laidVolume = 0.0f;
    for (const wallfx::Laid& l : boxes) {
        laidVolume += l.box.half.x * l.box.half.y * l.box.half.z * 8.0f;
    }
    CHECK(kit.volume == doctest::Approx(laidVolume).epsilon(0.05));
}
