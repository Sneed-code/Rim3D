// Real rock over the ceilings and floors of dug-out tunnels, rooms and old mines (docs/design/cave-kit.md "Dug rock").
#include "ColonySim/Defs.h"
#include "ColonySim/DugRock.h"
#include "ColonySim/Floors.h"
#include "ColonySim/Map.h"
#include "ColonySim/Mineables.h"
#include "ColonySim/Plants.h"
#include "ColonySim/ProcDress.h"
#include "ColonySim/Procgen.h"
#include "ColonySim/TerrainDress.h"
#include "ColonySim/TerrainRules.h"

#include "ProcgenTestUtil.h"

#include <doctest.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <memory>
#include <string>
#include <vector>

using namespace colony;

namespace {

constexpr int kDugTestSize = 512;

// The generated mountains of one map, with their caves and mines.
struct DugTestLand {
    DefDatabase defs;
    TerrainRules rules;
    std::unique_ptr<Map> map;
    std::unique_ptr<TerrainDress> terrain;
    std::unique_ptr<Plants> plants;
    std::unique_ptr<Mineables> mineables;
    std::unique_ptr<Floors> floors;
    std::unique_ptr<Procgen> procgen;

    explicit DugTestLand(uint64_t seed) {
        std::vector<std::string> errors;
        DefDatabase::loadDirectory(COLONY_DATA_DIR, defs, errors);
        CHECK(errors.empty());
        rules = TerrainRules::read(defs);
        MapSettings settings;
        settings.width = settings.height = kDugTestSize;
        settings.seed = seed;
        settings.hills = 0.4f;
        settings.mountains = 0.15f;
        settings.terrainRules = &rules;
        map = std::make_unique<Map>(settings);
        terrain = std::make_unique<TerrainDress>();
        terrain->build(*map, rules, seed);
        plants = std::make_unique<Plants>(*map, defs, seed, "TropicalRainforest", terrain.get());
        mineables = std::make_unique<Mineables>(*map, defs, seed);
        floors = std::make_unique<Floors>(*map, defs);
        procgen = std::make_unique<Procgen>(defs, seed);
        CHECK(procgen->shapeLand(*map, *mineables, *plants, *terrain, "TropicalRainforest"));
        refresh();
    }

    void refresh() { procgen->dress().refreshAll(*map, *plants, *floors); }
    const std::string& name(const ProcPiece& p) const { return procgen->dress().kindNames()[p.kind]; }

    bool open(int x, int y) const {
        const CellPos c{x, y};
        return map->onGround(c) && map->terrain(c) != Terrain::Rock && map->roof(c) == Roof::Thick;
    }

    // The corner of the first w x h square of whole rock, a border of `edge` cells round it.
    CellPos solid(int w, int h, int edge, CellPos from = {0, 0}) const {
        for (int y = from.y; y + h + 2 * edge < kDugTestSize; y += 4) {
            for (int x = from.x; x + w + 2 * edge < kDugTestSize; x += 4) {
                bool good = true;
                for (int v = 0; v < h + 2 * edge && good; ++v) {
                    for (int u = 0; u < w + 2 * edge && good; ++u) {
                        good = map->terrain(CellPos{x + u, y + v}) == Terrain::Rock;
                    }
                }
                if (good) {
                    return {x + edge, y + edge};
                }
            }
        }
        return {-1, -1};
    }

    void dig(int x0, int y0, int w, int h) {
        for (int y = y0; y < y0 + h; ++y) {
            for (int x = x0; x < x0 + w; ++x) {
                map->setTerrain(CellPos{x, y}, Terrain::RoughStone);
            }
        }
    }

    std::vector<ProcPiece> pieces(ProcPiece::Hold hold) const {
        std::vector<ProcPiece> all;
        const ProcDress& dress = procgen->dress();
        for (int cy = 0; cy < dress.chunksY(); ++cy) {
            for (int cx = 0; cx < dress.chunksX(); ++cx) {
                for (const ProcPiece& p : dress.chunk(cx, cy)) {
                    if (p.hold == hold) {
                        all.push_back(p);
                    }
                }
            }
        }
        return all;
    }
};

// A piece's own point in the world: lean about x, then roll about y, then the turn.
std::array<float, 3> dugTestAt(const ProcPiece& p, float u, float v, float w) {
    const float k = 0.01745329f;
    const float x = u * p.sx, y0 = v * p.sy, z0 = w * p.sz;
    const float y = y0 * std::cos(p.leanDeg * k) - z0 * std::sin(p.leanDeg * k), z = y0 * std::sin(p.leanDeg * k) + z0 * std::cos(p.leanDeg * k);
    const float x2 = x * std::cos(p.rollDeg * k) + z * std::sin(p.rollDeg * k), z2 = z * std::cos(p.rollDeg * k) - x * std::sin(p.rollDeg * k);
    const float c = std::cos(p.yawDeg * k), s = std::sin(p.yawDeg * k);
    return {p.x + x2 * c - y * s, p.y + x2 * s + y * c, p.z + z2};
}

struct DugTestMeasure {
    int cells = 0, ceiled = 0, floored = 0;
    float head = 99.0f, floorUp = -99.0f, floorBuried = 99.0f, out = 0.0f, top = 99.0f;
};

// Everything that matters to somebody who walks there, over the whole map. `mine`: only pieces that DugRock laid.
DugTestMeasure dugTestMeasure(const DugTestLand& a, const std::vector<ProcPiece>& ceilings, const std::vector<ProcPiece>& floors) {
    DugTestMeasure m;
    std::vector<uint8_t> above(static_cast<size_t>(kDugTestSize) * kDugTestSize, 0), below = above;
    const auto each = [](const ProcPiece& p, float half, float w, const auto& fn) {
        for (int j = -8; j <= 8; ++j) {
            for (int i = -8; i <= 8; ++i) {
                const std::array<float, 3> q = dugTestAt(p, static_cast<float>(i) / 8.0f * half, static_cast<float>(j) / 8.0f * half, w);
                fn(q[0], q[1], q[2], CellPos{static_cast<int>(std::floor(q[0])), static_cast<int>(std::floor(q[1]))});
            }
        }
    };
    for (const ProcPiece& p : ceilings) {
        each(p, 1.7f, 0.0f, [&](float x, float y, float z, CellPos c) {
            if (!a.map->inBounds(c)) {
                return;
            }
            if (a.open(c.x, c.y)) {
                m.head = std::min(m.head, z - a.map->landHeight(x, y));
                above[static_cast<size_t>(a.map->index(c))] = 1;
            } else if (a.map->terrain(c) != Terrain::Rock && a.map->roof(c) != Roof::Thick) {
                float past = 1.0f;
                const auto mass = [&](int u, int v) { return a.map->terrain(CellPos{u, v}) == Terrain::Rock || a.map->roof({u, v}) == Roof::Thick; };
                past = mass(c.x - 1, c.y) ? std::min(past, x - static_cast<float>(c.x)) : past;
                past = mass(c.x + 1, c.y) ? std::min(past, static_cast<float>(c.x + 1) - x) : past;
                past = mass(c.x, c.y - 1) ? std::min(past, y - static_cast<float>(c.y)) : past;
                past = mass(c.x, c.y + 1) ? std::min(past, static_cast<float>(c.y + 1) - y) : past;
                m.out = std::max(m.out, past);
            }
        });
        each(p, 1.7f, 0.86f, [&](float x, float y, float z, CellPos c) {
            if (a.map->inBounds(c) && (a.open(c.x, c.y) || a.map->terrain(c) == Terrain::Rock)) {
                m.top = std::min(m.top, a.terrain->rockTop(*a.map, x, y) - z);
            }
        });
    }
    for (const ProcPiece& p : floors) {
        each(p, 1.6f, 0.09f, [&](float x, float y, float z, CellPos c) {
            if (a.map->inBounds(c) && a.open(c.x, c.y)) {
                const float up = z - a.map->landHeight(x, y);
                m.floorUp = std::max(m.floorUp, up);
                m.floorBuried = std::min(m.floorBuried, up);
                below[static_cast<size_t>(a.map->index(c))] = 1;
            }
        });
    }
    for (int i = 0; i < kDugTestSize * kDugTestSize; ++i) {
        const CellPos c = a.map->cellAt(i);
        if (a.open(c.x, c.y)) {
            ++m.cells;
            m.ceiled += above[static_cast<size_t>(i)];
            m.floored += below[static_cast<size_t>(i)];
        }
    }
    return m;
}

// The pieces with their middle in a box.
std::vector<ProcPiece> dugTestIn(const std::vector<ProcPiece>& all, float x0, float y0, float x1, float y1) {
    std::vector<ProcPiece> in;
    for (const ProcPiece& p : all) {
        if (p.x >= x0 && p.x < x1 && p.y >= y0 && p.y < y1) {
            in.push_back(p);
        }
    }
    return in;
}

int dugTestCovered(const DugTestLand& a, const std::vector<ProcPiece>& pieces, float half, int x0, int y0, int w, int h) {
    std::vector<uint8_t> hit(static_cast<size_t>(w) * static_cast<size_t>(h), 0);
    for (const ProcPiece& p : pieces) {
        for (int j = -8; j <= 8; ++j) {
            for (int i = -8; i <= 8; ++i) {
                const std::array<float, 3> q = dugTestAt(p, static_cast<float>(i) / 8.0f * half, static_cast<float>(j) / 8.0f * half, 0.0f);
                const int x = static_cast<int>(std::floor(q[0])) - x0, y = static_cast<int>(std::floor(q[1])) - y0;
                if (x >= 0 && y >= 0 && x < w && y < h && a.open(x + x0, y + y0)) {
                    hit[static_cast<size_t>(y * w + x)] = 1;
                }
            }
        }
    }
    return static_cast<int>(std::count(hit.begin(), hit.end(), uint8_t{1}));
}

}  // namespace

TEST_CASE("Dug rock: tunnels and rooms get a rock ceiling and floor that nobody bumps into") {
    DugTestLand a(11);
    const size_t before = a.pieces(ProcPiece::Hold::Ceiling).size();
    const CellPos at = a.solid(24, 14, 3);
    PROCGEN_REQUIRE(at.x >= 0);
    CHECK(dugTestIn(a.pieces(ProcPiece::Hold::Ceiling), static_cast<float>(at.x), static_cast<float>(at.y), static_cast<float>(at.x + 24), static_cast<float>(at.y + 14)).empty());
    // A tunnel one cell wide, one two cells wide and a room at the end.
    std::vector<uint8_t> walk(static_cast<size_t>(kDugTestSize) * kDugTestSize, 0);
    a.dig(at.x, at.y + 2, 14, 1);
    a.dig(at.x, at.y + 8, 14, 2);
    a.dig(at.x + 14, at.y, 10, 14);
    for (size_t i = 0; i < walk.size(); ++i) {
        walk[i] = a.map->groundWalkable(a.map->cellAt(static_cast<int>(i))) ? 1 : 0;
    }
    a.refresh();
    const std::vector<ProcPiece> ceilings = a.pieces(ProcPiece::Hold::Ceiling), floors = a.pieces(ProcPiece::Hold::DugFloor);
    CHECK(ceilings.size() > before);
    const auto covered = [&](const std::vector<ProcPiece>& p, float half, int x, int y, int w, int h) {
        const int n = dugTestCovered(a, p, half, at.x + x, at.y + y, w, h);
        MESSAGE(n, " of ", w * h, " cells");
        return static_cast<float>(n) / static_cast<float>(w * h);
    };
    CHECK(covered(ceilings, 1.7f, 0, 2, 14, 1) > 0.95f);
    CHECK(covered(ceilings, 1.7f, 0, 8, 14, 2) > 0.95f);
    CHECK(covered(ceilings, 1.7f, 14, 0, 10, 14) > 0.95f);
    CHECK(covered(floors, 1.6f, 0, 2, 14, 1) > 0.95f);
    CHECK(covered(floors, 1.6f, 0, 8, 14, 2) > 0.95f);
    CHECK(covered(floors, 1.6f, 14, 0, 10, 14) > 0.95f);

    const float x0 = static_cast<float>(at.x), y0 = static_cast<float>(at.y);
    const DugTestMeasure m = dugTestMeasure(a, dugTestIn(ceilings, x0, y0, x0 + 24, y0 + 14), dugTestIn(floors, x0, y0, x0 + 24, y0 + 14));
    MESSAGE("dug: head room ", m.head, " m, floor pieces ", m.floorBuried, " to ", m.floorUp, " m over the ground, ", m.top, " m of mountain over them");
    CHECK(m.head > 3.2f);
    CHECK(m.floorUp < 0.12f);  // under a boot's sole and laces, not a step
    CHECK(m.top > -0.05f);

    // Looks only: the way through is the same.
    for (size_t i = 0; i < walk.size(); ++i) {
        if ((a.map->groundWalkable(a.map->cellAt(static_cast<int>(i))) ? 1 : 0) != walk[i]) {
            FAIL_CHECK("dug rock changed where people can walk");
            break;
        }
    }
}

TEST_CASE("Dug rock: old mines and tunnel mouths all over a map keep their head room") {
    int mines = 0;
    for (const uint64_t seed : {11u, 777u}) {
        DugTestLand a(seed);
        // The caves' own ceilings hang level; ours lie along the floor's slope.
        std::vector<ProcPiece> mine;
        for (const ProcPiece& p : a.pieces(ProcPiece::Hold::Ceiling)) {
            if (p.leanDeg != 0.0f || p.rollDeg != 0.0f) {
                mine.push_back(p);
            }
        }
        const std::vector<ProcPiece> floors = a.pieces(ProcPiece::Hold::DugFloor);
        const DugTestMeasure m = dugTestMeasure(a, mine, floors);
        MESSAGE("seed ", seed, ": ", mine.size(), " ceiling pieces, ", floors.size(), " floor pieces in old mines, head room ", m.head, " m, floors ", m.floorBuried, " to ",
                m.floorUp, " m, ", m.out, " m out of a mouth, ", m.top, " m under the mountain's top");
        mines += static_cast<int>(mine.size());
        if (!mine.empty()) {
            CHECK(m.head > 3.2f);
            CHECK(m.out < 0.35f);
            CHECK(m.top > -0.05f);
        }
        if (!floors.empty()) {
            CHECK(m.floorUp < 0.16f);
        }
    }
    CHECK(mines > 20);
}

TEST_CASE("Dug rock: digging further on leaves the rock that is there alone, a built floor covers it") {
    DugTestLand a(11);
    const CellPos at = a.solid(24, 14, 3);
    PROCGEN_REQUIRE(at.x >= 0);
    a.dig(at.x, at.y + 4, 8, 4);
    a.refresh();
    const float x0 = static_cast<float>(at.x), y0 = static_cast<float>(at.y);
    const auto here = [&](ProcPiece::Hold hold) { return dugTestIn(a.pieces(hold), x0, y0 + 4, x0 + 4, y0 + 8); };
    const std::vector<ProcPiece> ceiling = here(ProcPiece::Hold::Ceiling), floor = here(ProcPiece::Hold::DugFloor);
    PROCGEN_REQUIRE(!ceiling.empty() && !floor.empty());
    a.dig(at.x + 8, at.y, 14, 14);
    a.refresh();
    CHECK(here(ProcPiece::Hold::Ceiling) == ceiling);
    CHECK(here(ProcPiece::Hold::DugFloor) == floor);

    // The same whether it is dug at once or bit by bit.
    DugTestLand b(11);
    b.dig(at.x, at.y + 4, 8, 4);
    b.dig(at.x + 8, at.y, 14, 14);
    b.refresh();
    CHECK(a.pieces(ProcPiece::Hold::Ceiling) == b.pieces(ProcPiece::Hold::Ceiling));
    CHECK(a.pieces(ProcPiece::Hold::DugFloor) == b.pieces(ProcPiece::Hold::DugFloor));

    // A room with a built floor keeps its rock overhead and has none coming up through the boards.
    const DefId plank = a.defs.idOf("Terrain", "WoodFloor");
    PROCGEN_REQUIRE(plank.valid());
    for (int y = at.y + 4; y < at.y + 8; ++y) {
        for (int x = at.x; x < at.x + 4; ++x) {
            CHECK(a.floors->set(CellPos{x, y}, plank));
        }
    }
    a.refresh();
    CHECK(here(ProcPiece::Hold::DugFloor).empty());
    const std::vector<ProcPiece> over = here(ProcPiece::Hold::Ceiling);
    CHECK(over.size() == ceiling.size());
    for (size_t i = 0; i < std::min(over.size(), ceiling.size()); ++i) {
        CHECK(over[i].kind == ceiling[i].kind);  // a built floor levels the ground a little, and the ceiling goes with it
        CHECK(std::fabs(over[i].z - ceiling[i].z) < 0.12f);
    }

    // Without the mountain's roof there is nothing to hang from.
    for (int y = at.y + 4; y < at.y + 8; ++y) {
        for (int x = at.x; x < at.x + 4; ++x) {
            a.map->setThickRoof({x, y}, false);
        }
    }
    a.refresh();
    CHECK(here(ProcPiece::Hold::Ceiling).empty());
}
