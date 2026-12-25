#include "WorldMap.h"

#include "ColonySim/World.h"
#include "ColonySim/WorldMapMarks.h"
#include "ColonySim/WorldPicture.h"
#include "ColonySim/WorldRailMap.h"

#include <stb_image_write.h>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <thread>
#include <vector>

namespace worldmap {

namespace {

struct WorldRgb {
    unsigned char r, g, b;
};

WorldRgb inkOf(colony::WorldMapInk c) {
    return WorldRgb{c.r, c.g, c.b};
}

// The names, for tools/world_map_picture.py to write over the picture (simrun has no letters).
void writeNames(const colony::World& world, const colony::WorldMapMarks& marks, const std::string& file) {
    std::FILE* f = std::fopen(file.c_str(), "wb");
    if (f == nullptr) {
        return;
    }
    std::fprintf(f, "{\"places\": [");
    for (size_t i = 0; i < marks.places.size(); ++i) {
        const colony::WorldMapPlace& p = marks.places[i];
        std::fprintf(f, "%s[\"%s\", %.3f, %.3f, \"%s\", %.2f, %.0f, %d]", i > 0 ? ", " : "", world.settlements()[static_cast<size_t>(p.settlement)].name.c_str(),
                     static_cast<double>(p.at.x), static_cast<double>(p.at.y), colony::placeKindName(p.kind), static_cast<double>(p.radius), static_cast<double>(p.namedFrom), p.faction);
    }
    std::fprintf(f, "],\n\"signs\": [");
    for (size_t i = 0; i < marks.signs.size(); ++i) {
        const colony::WorldMapSign& s = marks.signs[i];
        std::fprintf(f, "%s[\"%s\", %.3f, %.3f, \"%s\"]", i > 0 ? ", " : "", s.text.c_str(), static_cast<double>(s.at.x), static_cast<double>(s.at.y), colony::roadKindName(s.kind));
    }
    std::fprintf(f, "],\n\"landmarks\": [");
    for (size_t i = 0; i < world.landmarks().size(); ++i) {
        const colony::WorldLandmark& m = world.landmarks()[i];
        std::fprintf(f, "%s[\"%s\", %.3f, %.3f, \"%s\", %.1f]", i > 0 ? ", " : "", m.name.c_str(), static_cast<double>(m.x), static_cast<double>(m.y), m.kind.c_str(), static_cast<double>(m.span));
    }
    std::fprintf(f, "],\n\"factions\": [");
    for (size_t i = 0; i < marks.factions.size(); ++i) {
        const colony::WorldMapFaction& c = marks.factions[i];
        std::fprintf(f, "%s[\"%s\", %d, %d, %d, %d, %.3f, %.3f]", i > 0 ? ", " : "", c.label.c_str(), c.ink.r, c.ink.g, c.ink.b, c.tiles, static_cast<double>(c.at.x), static_cast<double>(c.at.y));
    }
    std::fprintf(f, "],\n\"start\": %d, \"width\": %d}\n", world.homeTile(), world.width());
    std::fclose(f);
}

}  // namespace

int run(unsigned long long seed, int width, int height, const std::string& png, int pixelsPerTile, bool check,
        std::shared_ptr<const colony::DefDatabase> defs, bool home) {
    if (defs == nullptr) {
        std::fprintf(stderr, "--world needs the data folder\n");
        return 2;
    }
    colony::World world = colony::World::generate(*defs, seed, width, height, home ? colony::World::kHomeGenerator : colony::World::kPlanetGenerator);
    if (world.empty()) {
        std::fprintf(stderr, "no WorldGen def\n");
        return 2;
    }
    const int land = world.landTileCount();
    int rivers = 0;
    int lakes = 0;
    int peaks = 0;
    std::vector<int> perBiome(world.biomeNames().size(), 0);
    for (int i = 0; i < world.tileCount(); ++i) {
        const colony::WorldTile& t = world.tile(i);
        lakes += t.water && t.elevation >= 0 ? 1 : 0;
        rivers += t.river != colony::RiverSize::None ? 1 : 0;
        peaks += t.hilliness == colony::Hilliness::Mountainous ? 1 : 0;
        if (!t.water && t.biome < perBiome.size()) {
            ++perBiome[t.biome];
        }
    }
    colony::StartCriteria want;
    want.biome = "TemperateForest";
    want.needRiver = true;
    want.seed = seed;
    const int start = world.suggestStartTile(want);
    std::printf("world seed %llu  %dx%d tiles  land %d (%.0f%%)  river tiles %d  lakes %d  mountain tiles %d  settlements %zu  road edges %zu  hash %016llx\n",
                seed, world.width(), world.height(), land, 100.0 * land / world.tileCount(), rivers, lakes, peaks,
                world.settlements().size(), world.roads().size(), static_cast<unsigned long long>(world.hash()));
    for (size_t b = 0; b < perBiome.size(); ++b) {
        std::printf("  %-20s %d\n", world.biomeNames()[b].c_str(), perBiome[b]);
    }
    std::printf("railway: %zu stretches, %zu lines\n", world.rails().size(), world.railLines().size());
    for (const colony::WorldRailStop& s : world.railStops()) {
        const int32_t n = world.tile(s.tile).settlement;
        std::printf("  stop %s tile %d (%d,%d)%s%s\n", n >= 0 ? world.settlements()[static_cast<size_t>(n)].name.c_str() : "?", s.tile, world.tileX(s.tile),
                    world.tileY(s.tile), s.city ? "  the city" : "", s.port ? "  port" : "");
    }
    if (start >= 0) {
        const colony::WorldSite site = world.siteFor(start);
        std::printf("suggested start: tile %d (%d,%d) %s, %s, %.1f C, %.0f mm, river %s\n", start, world.tileX(start), world.tileY(start),
                    site.biome.c_str(), colony::hillinessName(site.hilliness), site.temperature, site.rainfall,
                    colony::riverSizeName(site.river));
    }

    if (!png.empty()) {
        // The game's own painter (WorldPicture), with the roads, settlements and suggested start over it.
        colony::WorldPicture picture(world, pixelsPerTile);
        const int w = picture.width();
        const int h = picture.height();
        const size_t stride = static_cast<size_t>(w) * 4;
        std::vector<uint8_t> bgra(stride * static_cast<size_t>(h));
        const auto rows = [&](const auto& work) {
            const int threads = std::max(1, static_cast<int>(std::thread::hardware_concurrency()));
            std::vector<std::thread> pool;
            for (int k = 0; k < threads; ++k) {
                pool.emplace_back([&, k] {
                    for (int y = k; y < h; y += threads) {
                        work(y);
                    }
                });
            }
            for (std::thread& t : pool) {
                t.join();
            }
        };
        rows([&](int y) { picture.liftRow(y); });
        rows([&](int y) { picture.paintRow(y, &bgra[static_cast<size_t>(y) * stride]); });
        std::vector<unsigned char> px(static_cast<size_t>(w) * static_cast<size_t>(h) * 3);
        for (size_t i = 0; i < px.size() / 3; ++i) {
            px[i * 3] = bgra[i * 4 + 2];
            px[i * 3 + 1] = bgra[i * 4 + 1];
            px[i * 3 + 2] = bgra[i * 4];
        }
        const auto blend = [&](float x, float y, float radius, WorldRgb c) {  // a soft-edged dot
            for (int yy = static_cast<int>(y - radius - 1.0f); yy <= static_cast<int>(y + radius + 1.0f); ++yy) {
                for (int xx = static_cast<int>(x - radius - 1.0f); xx <= static_cast<int>(x + radius + 1.0f); ++xx) {
                    if (xx < 0 || yy < 0 || xx >= w || yy >= h) {
                        continue;
                    }
                    const float dx = static_cast<float>(xx) + 0.5f - x;
                    const float dy = static_cast<float>(yy) + 0.5f - y;
                    const float a = std::clamp(radius + 0.5f - std::sqrt(dx * dx + dy * dy), 0.0f, 1.0f);
                    unsigned char* p = &px[(static_cast<size_t>(yy) * static_cast<size_t>(w) + static_cast<size_t>(xx)) * 3];
                    p[0] = static_cast<unsigned char>(static_cast<float>(p[0]) * (1.0f - a) + static_cast<float>(c.r) * a);
                    p[1] = static_cast<unsigned char>(static_cast<float>(p[1]) * (1.0f - a) + static_cast<float>(c.g) * a);
                    p[2] = static_cast<unsigned char>(static_cast<float>(p[2]) * (1.0f - a) + static_cast<float>(c.b) * a);
                }
            }
        };
        const float per = static_cast<float>(pixelsPerTile);
        const auto centreX = [&](int tile) { return (static_cast<float>(world.tileX(tile)) + ((world.tileY(tile) & 1) != 0 ? 1.0f : 0.5f)) * per; };
        const auto centreY = [&](int tile) { return (0.5773503f + static_cast<float>(world.tileY(tile)) * 0.8660254f) * per; };
        const colony::WorldMapMarks marks = colony::worldMapMarks(world, *defs);
        // Whose land it is: a wash of their colour, and a line where it ends.
        for (int y = 0; y < h; ++y) {
            for (int x = 0; x < w; ++x) {
                const float v = (static_cast<float>(y) + 0.5f) / per;
                const float u = (static_cast<float>(x) + 0.5f) / per;
                const int row = static_cast<int>(std::floor((v - 0.5773503f) / 0.8660254f));
                float least = 1e9f;
                int tile = -1;
                for (int r = std::max(row, 0); r <= std::min(row + 1, world.height() - 1); ++r) {
                    const int c = std::clamp(static_cast<int>(std::floor(u - ((r & 1) != 0 ? 0.5f : 0.0f))), 0, world.width() - 1);
                    const float dx = u - centreX(world.index(c, r)) / per;
                    const float dy = v - centreY(world.index(c, r)) / per;
                    if (dx * dx + dy * dy < least) {
                        least = dx * dx + dy * dy;
                        tile = world.index(c, r);
                    }
                }
                const int owner = tile < 0 ? -1 : marks.owner[static_cast<size_t>(tile)];
                if (owner < 0) {
                    continue;
                }
                const WorldRgb c = inkOf(marks.factions[static_cast<size_t>(owner)].ink);
                unsigned char* p = &px[(static_cast<size_t>(y) * static_cast<size_t>(w) + static_cast<size_t>(x)) * 3];
                p[0] = static_cast<unsigned char>(static_cast<float>(p[0]) * 0.80f + static_cast<float>(c.r) * 0.20f);
                p[1] = static_cast<unsigned char>(static_cast<float>(p[1]) * 0.80f + static_cast<float>(c.g) * 0.20f);
                p[2] = static_cast<unsigned char>(static_cast<float>(p[2]) * 0.80f + static_cast<float>(c.b) * 0.20f);
            }
        }
        const auto stroke = [&](colony::WorldRailPoint a, colony::WorldRailPoint b, float width, WorldRgb c) {
            const int n = std::max(1, static_cast<int>(std::hypot(b.x - a.x, b.y - a.y) * per / std::max(0.5f, width * per * 0.25f)));
            for (int i = 0; i <= n; ++i) {
                const float k = static_cast<float>(i) / static_cast<float>(n);
                blend((a.x + (b.x - a.x) * k) * per, (a.y + (b.y - a.y) * k) * per, width * per * 0.5f, c);
            }
        };
        for (const colony::WorldMapBorder& b : marks.borders) {
            stroke(b.a, b.b, 0.05f, inkOf(marks.factions[static_cast<size_t>(b.faction)].ink));
        }
        // Per kind of road, first the edges, then the roads, so none is cut by its own kind.
        for (const colony::RoadKind kind : {colony::RoadKind::Dirt, colony::RoadKind::Stone, colony::RoadKind::Asphalt, colony::RoadKind::Highway}) {
            const colony::WorldMapRoadLook look = colony::worldMapRoadLook(kind);
            for (int pass = 0; pass < (look.middle ? 3 : 2); ++pass) {
                for (const colony::WorldMapRoad& r : marks.roads) {
                    for (size_t i = 0; r.kind == kind && i + 1 < r.line.size(); ++i) {
                        stroke(r.line[i], r.line[i + 1], pass == 0 ? look.width + 2.0f * look.rim : pass == 1 ? look.width : look.width * 0.16f,
                               inkOf(pass == 1 ? look.fill : look.edge));
                    }
                }
            }
        }
        // The railway: a dark line with light sleepers' gaps, as maps draw them.
        const std::vector<std::vector<colony::WorldRailPoint>> rails = colony::worldRailCurves(world);
        for (int pass = 0; pass < 2; ++pass) {
            for (const std::vector<colony::WorldRailPoint>& line : rails) {
                const int n = static_cast<int>(line.size()) * 12;
                for (int s = 0; s <= n; ++s) {
                    const float k = static_cast<float>(s) / static_cast<float>(n) * static_cast<float>(line.size() - 1);
                    const size_t i = std::min(static_cast<size_t>(k), line.size() - 2);
                    const float u = k - static_cast<float>(i);
                    if (pass == 1 && (i & 1U) != 0) {
                        continue;
                    }
                    blend((line[i].x + (line[i + 1].x - line[i].x) * u) * per, (line[i].y + (line[i + 1].y - line[i].y) * u) * per,
                          per * (pass == 0 ? 0.055f : 0.022f), pass == 0 ? WorldRgb{16, 16, 20} : WorldRgb{236, 232, 220});
                }
            }
        }
        for (auto it = marks.places.rbegin(); it != marks.places.rend(); ++it) {  // the big ones on top
            const float x = it->at.x * per;
            const float y = it->at.y * per;
            blend(x, y, per * (it->radius + 0.045f), {20, 16, 14});
            blend(x, y, per * it->radius, {250, 244, 232});
            blend(x, y, per * it->radius * 0.76f, inkOf(marks.factions[static_cast<size_t>(it->faction)].ink));
            if (it->kind == colony::PlaceKind::City) {
                blend(x, y, per * it->radius * 0.30f, {250, 244, 232});
            }
        }
        writeNames(world, marks, png + ".names.json");
        for (const colony::WorldRailStop& s : world.railStops()) {
            const colony::WorldRailPoint p = colony::worldRailSign(world, s.tile);
            const float x = (p.x + 0.27f) * per;
            const float y = (p.y - 0.10f) * per;
            blend(x, y, per * 0.17f, {16, 16, 20});
            blend(x, y, per * 0.13f, s.port ? WorldRgb{150, 196, 232} : WorldRgb{240, 236, 226});
            blend(x, y, per * 0.05f, {16, 16, 20});
        }
        const int shown = world.homeTile() >= 0 ? world.homeTile() : start;
        if (shown >= 0) {
            blend(centreX(shown), centreY(shown), per * 0.30f, {20, 16, 4});
            blend(centreX(shown), centreY(shown), per * 0.24f, {255, 222, 40});
        }
        if (stbi_write_png(png.c_str(), w, h, 3, px.data(), w * 3) == 0) {
            std::fprintf(stderr, "could not write %s\n", png.c_str());
            return 1;
        }
    }

    if (!check) {
        return 0;
    }
    int failures = 0;
    const auto expect = [&](bool ok, const char* what) {
        if (!ok) {
            std::fprintf(stderr, "WORLD CHECK FAILED: %s\n", what);
            ++failures;
        }
    };
    const double landShare = static_cast<double>(land) / world.tileCount();
    expect(landShare > 0.2 && landShare < 0.6, "land share between 20% and 60%");
    expect(rivers > 0, "some rivers");
    expect(!world.settlements().empty(), "some settlements");
    expect(!world.roads().empty(), "some roads");
    expect(start >= 0, "a temperate forest start tile beside a river exists");
    int biomesUsed = 0;
    for (const int n : perBiome) {
        biomesUsed += n > 0 ? 1 : 0;
    }
    expect(biomesUsed >= 6, "at least 6 different biomes");
    expect(colony::World::generate(*defs, seed, width, height, home ? colony::World::kHomeGenerator : colony::World::kPlanetGenerator).hash() == world.hash(), "same seed, same world");
    return failures == 0 ? 0 : 1;
}

}  // namespace worldmap
