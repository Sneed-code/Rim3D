// Shop row tenements from the Shop Row kit (ShopRow.h, docs/design/shop-row.md).

#include <doctest.h>

#include <cmath>
#include <map>
#include <set>
#include <string>
#include <tuple>
#include <vector>

#include "ColonySim/ShopRow.h"

using namespace colony;
using namespace colony::shoprow;

namespace {

bool srtSame(const Building& a, const Building& b) {
    if (a.pieces.size() != b.pieces.size()) {
        return false;
    }
    for (size_t i = 0; i < a.pieces.size(); ++i) {
        const Piece& p = a.pieces[i];
        const Piece& q = b.pieces[i];
        if (p.part != q.part || p.variant != q.variant || p.face != q.face || p.x != q.x || p.y != q.y || p.z != q.z ||
            p.parent != q.parent || p.tint != q.tint) {
            return false;
        }
    }
    return true;
}

int srtCount(const Building& b, Part part) {
    int n = 0;
    for (const Piece& p : b.pieces) {
        n += p.part == part ? 1 : 0;
    }
    return n;
}

bool srtIsCell(Part part) {
    return part == Part::Wall || part == Part::Window || part == Part::Corner || part == Part::PartyWall ||
           part == Part::Shop || part == Part::DoorStair || part == Part::DoorBack || part == Part::Plinth ||
           part == Part::Parapet || part == Part::ParapetCorner;
}

}  // namespace

TEST_CASE("shop row: the same lot and seed always give the same building") {
    Lot lot;
    lot.width = 10;
    lot.depth = 11;
    lot.storeys = 4;
    lot.openLeft = true;
    for (uint64_t seed : {1ull, 42ull, 977ull, 123456789ull}) {
        const Building a = generate(lot, seed);
        const Building b = generate(lot, seed);
        CHECK(srtSame(a, b));
        CHECK(a.pieces.size() > 200);
    }
    CHECK_FALSE(srtSame(generate(lot, 1), generate(lot, 2)));
}

TEST_CASE("shop row: every wall cell of every storey holds exactly one piece") {
    for (uint64_t seed = 1; seed <= 60; ++seed) {
        Lot lot;
        lot.width = 6 + static_cast<int>(seed % 11);
        lot.depth = 8 + static_cast<int>(seed % 7);
        lot.storeys = 2 + static_cast<int>(seed % 4);
        lot.openLeft = seed % 2 == 0;
        lot.openRight = seed % 3 == 0;
        const Building b = generate(lot, seed);
        std::map<std::tuple<int, int, int>, int> cells;  // (cell x, cell y, level) -> pieces
        for (const Piece& p : b.pieces) {
            if (!srtIsCell(p.part)) {
                continue;
            }
            const int cx = static_cast<int>(std::floor(p.x));
            const int cy = static_cast<int>(std::floor(p.y));
            ++cells[{cx, cy, p.level}];
            CHECK(cx >= 0);
            CHECK(cx < lot.width);
            CHECK(cy >= 0);
            CHECK(cy < lot.depth);
        }
        for (const auto& [key, n] : cells) {
            CHECK_MESSAGE(n == 1, "seed " << seed << " cell " << std::get<0>(key) << "," << std::get<1>(key) << " level "
                                          << std::get<2>(key));
        }
        // The whole ring of every storey is closed: 2 * (w + d) - 4 cells, less the setback's front rows on the top.
        for (int k = 0; k < lot.storeys; ++k) {
            const int fr = (b.setback > 0 && k == lot.storeys - 1) ? b.setback : 0;
            const int ring = 2 * lot.width + 2 * (lot.depth - fr) - 4;
            int have = 0;
            for (const auto& [key, n] : cells) {
                have += std::get<2>(key) == k && std::get<1>(key) >= fr ? 1 : 0;
            }
            CHECK_MESSAGE(have == ring, "seed " << seed << " level " << k);
        }
    }
}

TEST_CASE("shop row: ground floor has a stair door, shops and a back door; roofs are closed") {
    for (uint64_t seed = 1; seed <= 40; ++seed) {
        Lot lot;
        lot.width = 6 + static_cast<int>(seed % 10);
        lot.storeys = 2 + static_cast<int>(seed % 4);
        const Building b = generate(lot, seed);
        CHECK(srtCount(b, Part::DoorStair) == 1);
        CHECK(srtCount(b, Part::DoorBack) == 1);
        CHECK(srtCount(b, Part::Shop) == lot.width - 3);
        CHECK(srtCount(b, Part::Corner) >= 4 * lot.storeys);
        CHECK(srtCount(b, Part::Roof) > 0);
        for (const Piece& p : b.pieces) {
            CHECK(p.maxHp > 0);
            CHECK(p.hp == p.maxHp);
            CHECK(p.variant < partVariants(p.part));
            if (p.parent >= 0) {
                CHECK(static_cast<size_t>(p.parent) < b.pieces.size());
                CHECK(&b.pieces[static_cast<size_t>(p.parent)] < &p);  // parents come first
            }
        }
    }
}

TEST_CASE("shop row: window columns line up storey on storey") {
    Lot lot;
    lot.width = 12;
    lot.storeys = 5;
    for (uint64_t seed = 1; seed <= 30; ++seed) {
        const Building b = generate(lot, seed);
        std::map<int, std::set<int>> openAt;  // front column -> levels with a window or wall
        std::map<int, std::set<int>> windowCols;
        for (const Piece& p : b.pieces) {
            if (p.face == Face::Front && p.level >= 1 && (p.part == Part::Window || p.part == Part::Wall) &&
                p.level < lot.storeys - (b.setback > 0 ? 1 : 0)) {
                windowCols[p.level].insert(p.part == Part::Window ? static_cast<int>(std::floor(p.x)) : -1);
            }
        }
        std::set<int> first;
        for (int c : windowCols[1]) {
            if (c >= 0) {
                first.insert(c);
            }
        }
        for (const auto& [level, cols] : windowCols) {
            std::set<int> here;
            for (int c : cols) {
                if (c >= 0) {
                    here.insert(c);
                }
            }
            CHECK_MESSAGE(here == first, "seed " << seed << " level " << level);
        }
    }
}

TEST_CASE("shop row: hit points follow the game's walls and doors; broken walls drop what hangs on them") {
    CHECK(partHitPoints(Part::Wall) == doctest::Approx(240.0f));
    CHECK(partHitPoints(Part::DoorStair) == doctest::Approx(160.0f));
    CHECK(partHitPoints(Part::AC) == doctest::Approx(150.0f));
    CHECK(meshName(Part::Wall, 1) == "SR_Wall_B");
    CHECK(meshName(Part::Slab, 0) == "SR_Slab");

    Lot lot;
    lot.width = 10;
    lot.storeys = 4;
    Building b = generate(lot, 7);
    // Find a wall with something hanging on it.
    int host = -1;
    for (const Piece& p : b.pieces) {
        if (p.parent >= 0) {
            host = p.parent;
            break;
        }
    }
    CHECK(host >= 0);
    if (host < 0) {
        return;
    }
    const float max = b.pieces[static_cast<size_t>(host)].maxHp;
    CHECK(hit(b, static_cast<uint32_t>(host), max * 0.5f).empty());
    CHECK(b.pieces[static_cast<size_t>(host)].hp == doctest::Approx(max * 0.5f));
    const std::vector<uint32_t> broken = hit(b, static_cast<uint32_t>(host), max);
    CHECK(broken.size() >= 2);
    if (broken.size() < 2) {
        return;
    }
    CHECK(broken[0] == static_cast<uint32_t>(host));
    for (size_t i = 1; i < broken.size(); ++i) {
        CHECK(b.pieces[broken[i]].hp == 0.0f);
    }

    // The save keeps only the damage; laying the row again and restoring it gives the same state.
    const std::vector<Damage> saved = damageList(b);
    CHECK(saved.size() == broken.size());
    Building again = generate(lot, 7);
    restoreDamage(again, saved);
    for (size_t i = 0; i < b.pieces.size(); ++i) {
        CHECK(again.pieces[i].hp == b.pieces[i].hp);
    }
}

TEST_CASE("shop row: a row lays its lots side by side with party walls inside and open ends") {
    RowSpec spec;
    spec.lots = 5;
    const std::vector<Building> row = generateRow(spec, 2026);
    CHECK(row.size() == 5);
    float x = 0;
    for (size_t i = 0; i < row.size(); ++i) {
        CHECK(row[i].originX == doctest::Approx(x));
        x += static_cast<float>(row[i].lot.width);
        CHECK(row[i].lot.openLeft == (i == 0));
        CHECK(row[i].lot.openRight == (i == row.size() - 1));
        CHECK(srtCount(row[i], Part::PartyWall) > 0);
    }
    const std::string json = toJson(row);
    CHECK(json.find("\"mesh\":\"SR_Shop_") != std::string::npos);
    CHECK(json.rfind("]}", json.size()) == json.size() - 2);
    const std::vector<Building> again = generateRow(spec, 2026);
    CHECK(toJson(again) == json);
}
