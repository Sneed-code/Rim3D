#include "WorldMap.h"

#include "ColonySim/World.h"
#include "ColonySim/WorldPicture.h"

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

}  // namespace

int run(unsigned long long seed, int width, int height, const std::string& png, int pixelsPerTile, bool check,
        std::shared_ptr<const colony::DefDatabase> defs) {
    if (defs == nullptr) {
        std::fprintf(stderr, "--world needs the data folder\n");
        return 2;
    }
    colony::World world = colony::World::generate(*defs, seed, width, height);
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
        for (const colony::WorldRoad& r : world.roads()) {
            if (std::abs(world.tileX(r.tileA) - world.tileX(r.tileB)) > 1) {  // across the seam: skip
                continue;
            }
            const WorldRgb c = r.kind == colony::RoadKind::Asphalt ? WorldRgb{38, 34, 32}
                               : r.kind == colony::RoadKind::Stone ? WorldRgb{84, 68, 52} : WorldRgb{122, 88, 54};
            for (int s = 0; s <= pixelsPerTile; ++s) {
                const float k = static_cast<float>(s) / per;
                blend(centreX(r.tileA) * (1.0f - k) + centreX(r.tileB) * k, centreY(r.tileA) * (1.0f - k) + centreY(r.tileB) * k, per * 0.03f, c);
            }
        }
        for (const colony::WorldSettlement& s : world.settlements()) {
            blend(centreX(s.tile), centreY(s.tile), per * 0.20f, {20, 8, 8});
            blend(centreX(s.tile), centreY(s.tile), per * 0.15f, {214, 52, 44});
        }
        if (start >= 0) {
            blend(centreX(start), centreY(start), per * 0.28f, {20, 16, 4});
            blend(centreX(start), centreY(start), per * 0.22f, {255, 222, 40});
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
    expect(colony::World::generate(*defs, seed, width, height).hash() == world.hash(), "same seed, same world");
    return failures == 0 ? 0 : 1;
}

}  // namespace worldmap
