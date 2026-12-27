// Runs the game's own volcano on its own tile and writes what is to be seen of it (tools/volcano/look.cpp draws it):
//   film_sim <data> <out folder> <power> <steps before the first frame> <frames> <steps a frame>
// ground.bin: size, water table, then ground height (float) and kind (byte: Terrain, +128 a tree), then four bytes (how much is the volcano's own rock, 127 obsidian .. -127
// cinder, sulphur, what stands there) of every cell. NNNN.bin: the state, bombs, vents
// and every cell with lava on it.
#include "ColonySim/Defs.h"
#include "ColonySim/Map.h"
#include "ColonySim/Plants.h"
#include "ColonySim/Sim.h"
#include "ColonySim/Volcano.h"
#include "ColonySim/World.h"

#include <cstdio>
#include <cstdlib>
#include <memory>
#include <string>

using namespace colony;

int main(int argc, char** argv) {
    if (argc < 7) return 2;
    auto defs = std::make_shared<DefDatabase>();
    std::vector<std::string> errors;
    DefDatabase::loadDirectory(argv[1], *defs, errors);
    const std::string out = argv[2];
    SimSettings home{42, 500, 0, 0};
    home.scenario = "Crashlanded";
    home.world.enabled = true;
    home.world.joined = true;
    home.world.generator = World::kHomeGenerator;
    Sim sim(home, defs);
    const Sim* there = sim.holdJoinedMap(sim.world()->reservedTile("volcano"));
    if (there == nullptr) return 3;
    const Map& map = there->map();
    const VolcanoShape shape = there->volcano().shape();
    std::printf("tile %d, crater at %.0f %.0f, on ground at %.1f\n", map.width(), double(shape.x), double(shape.y), double(shape.ground));
    const auto ground = [&](const std::string& name) {
        std::FILE* f = std::fopen((out + "/" + name).c_str(), "wb");
        const int n = map.width();
        const float water = map.waterTable();
        std::fwrite(&n, 4, 1, f);
        std::fwrite(&water, 4, 1, f);
        std::fwrite(&shape.x, 4, 6, f);
        for (int i = 0; i < n * n; ++i) {
            const float z = map.groundHeight(map.cellAt(i));
            std::fwrite(&z, 4, 1, f);
        }
        for (int i = 0; i < n * n; ++i) {
            const CellPos c = map.cellAt(i);
            std::fputc(static_cast<int>(map.terrain(c)) | (there->plants().isTree(c) ? 128 : 0), f);
        }
        for (int i = 0; i < n * n; ++i) {
            const CellPos c = map.cellAt(i);
            const VolcanoShape::Here here = shape.at(static_cast<float>(c.x) + 0.5f, static_cast<float>(c.y) + 0.5f);
            const bool rock = map.terrain(c) == Terrain::RoughStone;
            std::fputc(rock ? static_cast<int>(here.own * std::max(here.bare, here.flow) * 255.0f) : 0, f);
            std::fputc(static_cast<int>((here.glass - here.cinder) * 127.0f) & 255, f);
            std::fputc(static_cast<int>(here.stain * 255.0f), f);
            std::fputc(rock ? shape.stands(c.x, c.y) : 0, f);
        }
        std::fclose(f);
    };
    const float power = static_cast<float>(std::atof(argv[3]));
    const int before = std::atoi(argv[4]), frames = std::atoi(argv[5]), each = std::atoi(argv[6]);
    sim.volcano().erupt(power, 30, 200000, 11);
    for (int i = 0; i < before; ++i) sim.step();
    ground("ground.bin");
    for (int k = 0; k < frames; ++k) {
        for (int i = 0; i < each && k > 0; ++i) sim.step();
        const VolcanoSystem& v = there->volcano();
        char name[16];
        std::snprintf(name, sizeof name, "/%04d.bin", k);
        std::FILE* f = std::fopen((out + name).c_str(), "wb");
        const float head[6] = {static_cast<float>(before + k * each) / 30.0f, v.state().smoke, v.state().fire, v.state().power, 0.0f, 0.0f};
        std::fwrite(head, 4, 6, f);
        const int nb = static_cast<int>(v.bombs().size());
        std::fwrite(&nb, 4, 1, f);
        for (const LavaBomb& b : v.bombs()) std::fwrite(&b.x, 4, 7, f);
        std::vector<float> cells;
        for (const auto& [key, chunk] : v.field()->chunks()) {
            for (int i = 0; i < 256; ++i) {
                const LavaCell& c = chunk->cells[static_cast<size_t>(i)];
                const int x = chunk->cx * 16 + i % 16, y = chunk->cy * 16 + i / 16;
                if (c.any() && x < map.width() && y < map.height()) {
                    for (const float q : {static_cast<float>(y * map.width() + x), map.groundHeight(x, y) + c.rock, c.melt, c.heat, c.crust, c.vx, c.vy}) cells.push_back(q);
                }
            }
        }
        const int nc = static_cast<int>(cells.size() / 7);
        std::fwrite(&nc, 4, 1, f);
        std::fwrite(cells.data(), 4, cells.size(), f);
        std::fclose(f);
        if (k == 0 || k == frames - 1) std::printf("frame %d: %d lava cells, %d bombs, %.0f m3 molten\n", k, nc, nb, v.field()->molten());
    }
}
