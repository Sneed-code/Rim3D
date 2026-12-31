#include "JoinedScenario.h"

#include "ColonySim/Battlefield.h"
#include "ColonySim/Colonist.h"
#include "ColonySim/Commands.h"
#include "ColonySim/Events.h"
#include "ColonySim/Health.h"
#include "ColonySim/Movement.h"
#include "ColonySim/OtherMaps.h"
#include "ColonySim/OuterLand.h"
#include "ColonySim/PerfColony.h"
#include "ColonySim/Plants.h"
#include "ColonySim/Replay.h"
#include "ColonySim/Save.h"
#include "ColonySim/Sim.h"
#include "ColonySim/Things.h"
#include "ColonySim/Water.h"
#include "ColonySim/World.h"

#include <stb_image_write.h>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <thread>
#include <utility>
#include <vector>

#if defined(__linux__)
#include <malloc.h>
#include <unistd.h>
#endif

namespace joinedscenario {

using namespace colony;

namespace {

using Clock = std::chrono::steady_clock;

double msSince(Clock::time_point from) { return std::chrono::duration<double, std::milli>(Clock::now() - from).count(); }

// The process's memory in MB (0 where it can't be read).
double memoryMb() {
#if defined(__linux__)
    malloc_trim(0);
    long pages = 0;
    if (std::FILE* f = std::fopen("/proc/self/statm", "r")) {
        long size = 0;
        if (std::fscanf(f, "%ld %ld", &size, &pages) != 2) {
            pages = 0;
        }
        std::fclose(f);
    }
    return static_cast<double>(pages) * static_cast<double>(sysconf(_SC_PAGESIZE)) / 1048576.0;
#else
    return 0.0;
#endif
}

struct Cost {
    double avg = 0.0, p99 = 0.0, worst = 0.0;
};

Cost costOf(std::vector<double> ms) {
    Cost c;
    if (ms.empty()) {
        return c;
    }
    std::sort(ms.begin(), ms.end());
    for (const double v : ms) {
        c.avg += v / static_cast<double>(ms.size());
    }
    c.p99 = ms[ms.size() * 99 / 100];
    c.worst = ms.back();
    return c;
}

// `step` gives the milliseconds of its own work that aren't the game's.
template <typename Step>
Cost measure(int steps, const Step& step) {
    std::vector<double> ms;
    for (int i = 0; i < steps; ++i) {
        const auto start = Clock::now();
        const double own = step();
        ms.push_back(msSince(start) - own);
    }
    return costOf(std::move(ms));
}

struct Dot {
    float x, y;
};

// 2 m a pixel: the live maps where there are any, else the land the horizon draws. Hill shading; trees dark; the tiles' lines faint.
bool drawJoined(const Sim& sim, const std::vector<Dot>& way, int x0, int y0, int w, int h, const std::string& path) {
    const int pw = w / 2;
    const int ph = h / 2;
    std::vector<uint8_t> px(static_cast<size_t>(pw) * static_cast<size_t>(ph) * 3);
    struct Place {
        const Sim* sim;
        int x, y, size;
    };
    std::vector<Place> places{{&sim, 0, 0, sim.map().width()}};
    for (const OtherMap& m : sim.otherMaps()) {
        Place p{m.sim.get(), 0, 0, 0};
        if (sim.tilePlace(m.tile, p.x, p.y, p.size)) {
            places.push_back(p);
        }
    }
    const auto at = [&](int gx, int gy, float& height, int& kind) {
        for (const Place& p : places) {
            const CellPos c{gx - p.x, gy - p.y, 0};
            if (p.sim->map().inBounds(c)) {
                const Terrain t = p.sim->map().terrain(c);
                height = p.sim->map().groundHeight(c) + (t == Terrain::Rock ? p.sim->map().rockHeight(c) : 0.0f);
                kind = t == Terrain::Water || t == Terrain::ShallowWater ? 2 : t == Terrain::Rock ? 3 : t == Terrain::Sand ? 4 : p.sim->plants().isTree(c) ? 1 : 0;
                return;
            }
        }
        const OuterLandPoint o = sim.outerLand()->at(gx, gy);
        height = o.ground;
        kind = o.hasWater() ? 2 : o.rock > 0.5f ? 3 : o.sand > 0.5f ? 4 : sim.outerLand()->treeAt(gx, gy) ? 1 : 0;
    };
    static constexpr float kColours[5][3] = {{118, 132, 74}, {52, 84, 44}, {52, 106, 132}, {122, 116, 108}, {198, 178, 130}};
    for (int j = 0; j < ph; ++j) {
        for (int i = 0; i < pw; ++i) {
            const int gx = x0 + i * 2;
            const int gy = y0 + j * 2;
            float sum[3] = {0, 0, 0};
            float height = 0.0f;
            for (int k = 0; k < 4; ++k) {
                int kind = 0;
                float hh = 0.0f;
                at(gx + k % 2, gy + k / 2, hh, kind);
                height = k == 0 ? hh : height;
                for (int c = 0; c < 3; ++c) {
                    sum[c] += kColours[kind][c] * 0.25f;
                }
            }
            float right = 0.0f;
            float down = 0.0f;
            int unused = 0;
            at(gx + 2, gy, right, unused);
            at(gx, gy + 2, down, unused);
            const float shade = std::clamp(1.0f + (height - right) * 0.18f + (height - down) * 0.18f, 0.55f, 1.4f);
            const auto onLine = [&](const Place& p) {
                const bool alongX = gx >= p.x && gx <= p.x + p.size && (std::abs(gy - p.y) < 2 || std::abs(gy - p.y - p.size) < 2);
                const bool alongY = gy >= p.y && gy <= p.y + p.size && (std::abs(gx - p.x) < 2 || std::abs(gx - p.x - p.size) < 2);
                return (alongX || alongY) && ((gx + gy) / 12) % 2 == 0;
            };
            const bool line = std::any_of(places.begin(), places.end(), onLine);
            for (int c = 0; c < 3; ++c) {
                const float v = sum[c] * shade;
                px[(static_cast<size_t>(j) * static_cast<size_t>(pw) + static_cast<size_t>(i)) * 3 + static_cast<size_t>(c)] =
                    static_cast<uint8_t>(std::clamp(line ? v * 0.5f + 110.0f : v, 0.0f, 255.0f));
            }
        }
    }
    for (const Dot& d : way) {
        for (int dy = -2; dy <= 2; ++dy) {
            for (int dx = -2; dx <= 2; ++dx) {
                const int i = (static_cast<int>(d.x) - x0) / 2 + dx;
                const int j = (static_cast<int>(d.y) - y0) / 2 + dy;
                if (i >= 0 && j >= 0 && i < pw && j < ph && dx * dx + dy * dy <= 5) {
                    uint8_t* p = &px[(static_cast<size_t>(j) * static_cast<size_t>(pw) + static_cast<size_t>(i)) * 3];
                    p[0] = 255;
                    p[1] = 196;
                    p[2] = 40;
                }
            }
        }
    }
    return stbi_write_png(path.c_str(), pw, ph, 3, px.data(), pw * 3) != 0;
}

// The player's walker, wherever it is: its map's sim and tile (-1 home) and itself.
struct Walker {
    const Sim* sim = nullptr;
    int tile = -1;
    Entity pawn = kNoEntity;
};

Walker follow(const Sim& sim, Walker w) {
    for (const Event& e : sim.events()) {
        if (e.type == EventType::TileCrossed && e.target == w.pawn && e.count == w.tile) {
            w.pawn = e.thing;
            w.tile = static_cast<int>(e.amount);
            w.sim = w.tile < 0 ? &sim : sim.otherMap(w.tile);
        }
    }
    return w;
}

}  // namespace

int run(uint64_t seed, int mapSize, int perSide, double budgetMs, bool quick, const std::string& png, std::shared_ptr<const DefDatabase> defs) {
    SimSettings settings;
    settings.seed = seed;
    settings.mapSize = mapSize;
    settings.scenario = "PerfColony";
    settings.wildAnimals = 100;
    settings.world.enabled = true;
    settings.world.joined = true;
    settings.checkpointEvery = 0;  // as in the game (USimSubsystem): the hash of every map took 35 ms a map, once an hour
    const double before = memoryMb();
    auto start = Clock::now();
    Sim sim(settings, defs);
    std::printf("home map %d made in %.0f ms\n", mapSize, msSince(start));
    PerfColonyCounts counts;
    if (const std::string error = setUpPerfColony(sim, counts); !error.empty()) {
        std::fprintf(stderr, "joined: %s\n", error.c_str());
        return 2;
    }
    const World& world = *sim.world();
    const int home = world.startTile();
    double fedMs = 0.0;  // the tool's own work in a step (it feeds the animals every hour), not the game's
    const auto step = [&] {
        if (sim.time().seconds % kSecondsPerHour == 0) {
            const auto fed = Clock::now();
            feedPerfColonyAnimals(sim);
            fedMs = msSince(fed);
        } else {
            fedMs = 0.0;
        }
        sim.step();
        return fedMs;
    };
    measure(600, step);
    const auto line = [&](const char* what, const Cost& c) {
        start = Clock::now();
        const size_t bytes = saveSim(sim).size();
        const double saveMs = msSince(start);
        std::printf("%-26s step avg %6.2f  p99 %6.2f  worst %6.2f ms | memory %6.0f MB | save %6.2f MB in %5.0f ms\n", what, c.avg, c.p99, c.worst,
                    memoryMb() - before, static_cast<double>(bytes) / 1048576.0, saveMs);
        std::fflush(stdout);
    };
    line("home alone", measure(1800, step));

    // The neighbour to walk to: straight north, east, south or west, with open ground 60 m in to stand on.
    int target = -1;
    int ox = 0, oy = 0, size = 0;
    float gx = 0.0f, gy = 0.0f;
    for (const int dir : {2, 6, 0, 4, 1, 3, 5, 7}) {
        const int tile = world.neighbour(home, dir);
        if (tile < 0 || World::kNeighbourDx[dir] * World::kNeighbourDy[dir] != 0 || !world.canVisit(tile) || !sim.tilePlace(tile, ox, oy, size)) {
            continue;
        }
        const float mid = static_cast<float>(mapSize) * 0.5f;
        // From the middle of home to the near side of the next tile's map: more than half the home map where that is narrower
        // than a tile (plain land lies between).
        const float tileEdge = std::fabs(static_cast<float>(World::kNeighbourDx[dir] != 0 ? ox : oy) + static_cast<float>(size) * 0.5f - mid) -
                               static_cast<float>(size) * 0.5f;
        for (int k = 0; k < 80 && target < 0; ++k) {
            const float side = static_cast<float>((k % 2 == 0 ? k : -k) * 3);
            const float out = tileEdge + 60.0f;
            gx = std::floor(mid + static_cast<float>(World::kNeighbourDx[dir]) * out + (World::kNeighbourDx[dir] == 0 ? side : 0.0f)) + 0.5f;
            gy = std::floor(mid + static_cast<float>(World::kNeighbourDy[dir]) * out + (World::kNeighbourDy[dir] == 0 ? side : 0.0f)) + 0.5f;
            // Nothing in the way from 40 m short of home's edge to 60 m into the tile: people sent past the edge walk
            // straight and only feel their way round small things.
            bool clear = swimmerFitsAt(sim.map(), gx, gy, kPawnRadius, 0);
            int shut = 0;  // metres in a row: a tree is walked round, a cliff is not
            for (float back = 0.0f; back <= tileEdge - mid + 100.0f && clear; back += 1.0f) {
                const float px = gx - static_cast<float>(World::kNeighbourDx[dir]) * back;
                const float py = gy - static_cast<float>(World::kNeighbourDy[dir]) * back;
                shut = swimmerFitsAt(sim.map(), px, py, kPawnRadius, 0) ? 0 : shut + 1;
                clear = shut < 3;
            }
            if (clear) {
                target = tile;
            }
        }
        if (target >= 0) {
            break;
        }
    }
    if (target < 0) {
        std::fprintf(stderr, "joined: no neighbour to walk to\n");
        return 2;
    }
    sim.tilePlace(target, ox, oy, size);
    Walker w{&sim, -1, kNoEntity};
    for (const auto [e, c, pos] : sim.things().registry().view<const Colonist, const Position>().each()) {
        (void)c;
        (void)pos;
        w.pawn = std::max(w.pawn == kNoEntity ? e : w.pawn, e);
    }
    std::vector<Dot> way;
    const auto place = [&](const Walker& at, float& x, float& y) {
        const Position& p = at.sim->things().registry().get<Position>(at.pawn);
        int px = 0, py = 0, s = 0;
        sim.tilePlace(at.tile < 0 ? home : at.tile, px, py, s);
        x = p.x + static_cast<float>(px);
        y = p.y + static_cast<float>(py);
    };
    // One leg: until it is on `tile` and within 3 m of (x, y). The longest step, and the longest jump of place between steps.
    float jump = 0.0f;
    std::vector<double> legMs;
    const auto walk = [&](int tile, float x, float y) {
        float lx = 0.0f, ly = 0.0f;
        place(w, lx, ly);
        for (int i = 0; i < 16000; ++i) {
            const auto t = Clock::now();
            const double own = step();
            legMs.push_back(msSince(t) - own);
            for (const Event& e : sim.events()) {
                if (e.type == EventType::CommandFailed) {
                    std::fprintf(stderr, "joined: command refused: %s\n", e.message.c_str());
                    return false;
                }
            }
            w = follow(sim, w);
            float nx = 0.0f, ny = 0.0f;
            place(w, nx, ny);
            jump = std::max(jump, std::hypot(nx - lx, ny - ly));
            lx = nx;
            ly = ny;
            if (i % 10 == 0) {
                way.push_back({nx, ny});
            }
            if (w.tile == tile && std::hypot(nx - x, ny - y) < 3.0f) {
                return true;
            }
        }
        std::fprintf(stderr, "joined: the walker got stuck at %.1f, %.1f on tile %d\n", static_cast<double>(lx), static_cast<double>(ly), w.tile);
        return false;
    };
    float hx = 0.0f, hy = 0.0f;
    place(w, hx, hy);
    sim.submit(OutingCommand{w.pawn, gx, gy});
    if (!walk(target, gx, gy)) {
        return 1;
    }
    line("walked to the next tile", costOf(legMs));

    // How the two meet: the neighbour's ground and trees against the land the horizon draws there.
    {
        const Sim& there = *sim.otherMap(target);
        const OuterLand& land = *sim.outerLand();
        double sum = 0.0;
        float worst = 0.0f, worstEdge = 0.0f;
        int trees = 0, same = 0, over = 0;
        for (int y = 0; y < size; ++y) {
            for (int x = 0; x < size; ++x) {
                const CellPos c{x, y, 0};
                const float drawn = land.at(ox + x, oy + y).ground;
                const float real = there.map().groundHeight(c) + (there.map().terrain(c) == Terrain::Rock ? there.map().rockHeight(c) : 0.0f);
                const float off = std::fabs(drawn - real);
                sum += off;
                over += off > 0.05f ? 1 : 0;
                worst = std::max(worst, off);
                if (x == 0 || y == 0 || x == size - 1 || y == size - 1) {
                    worstEdge = std::max(worstEdge, off);
                }
                const bool a = land.treeAt(ox + x, oy + y);
                const bool b = there.plants().isTree(c);
                trees += a || b ? 1 : 0;
                same += a && b ? 1 : 0;
            }
        }
        std::printf("ground against the far view: mean %.3f m, over 5 cm in %.2f%% of cells, worst %.2f m, worst along the edge %.2f m; trees the same %.1f%%\n",
                    sum / (static_cast<double>(size) * size), 100.0 * over / (static_cast<double>(size) * size), static_cast<double>(worst),
                    static_cast<double>(worstEdge), trees > 0 ? 100.0 * same / trees : 100.0);
    }
    if (!png.empty() && !drawJoined(sim, way, std::min(0, ox) - 100, std::min(0, oy) - 100, std::max(mapSize, ox + size) - std::min(0, ox) + 200,
                                    std::max(mapSize, oy + size) - std::min(0, oy) + 200, png)) {
        std::fprintf(stderr, "could not write %s\n", png.c_str());
    }
    legMs.clear();
    sim.submit(MapCommand{target, commandToText(OutingCommand{w.pawn, hx - static_cast<float>(ox), hy - static_cast<float>(oy)})});
    if (!walk(-1, hx, hy)) {
        return 1;
    }
    line("walked home again", costOf(legMs));
    measure(600, step);
    size_t asleep = 0;
    for (const SleepingMap& m : sim.sleepingMaps()) {
        asleep += m.save.size();
    }
    line("home, the others asleep", measure(1800, step));
    const JoinedStats st = sim.joinedStats();
    std::printf("made %d ahead (%.0f ms each on another core), let in %.1f ms, crossing %.1f ms, longest jump %.2f m, waits %d (%.0f ms), slept %d (%.1f ms), dropped %d, asleep %.2f MB\n",
                st.made, st.workMs, st.joinMs, st.crossMs, static_cast<double>(jump), st.waits, st.waitMs, st.slept, st.sleepMs, st.dropped, static_cast<double>(asleep) / 1048576.0);
    std::fflush(stdout);
    const Cost legs = costOf(legMs);
    if (quick) {
        if (budgetMs > 0.0 && legs.p99 > budgetMs) {
            std::fprintf(stderr, "joined: a step on the way home took %.1f ms, over the budget of %.1f ms\n", legs.p99, budgetMs);
            return 1;
        }
        return 0;
    }

    int live = 0;
    // Which system on which map took the longest steps.
    std::vector<std::unique_ptr<StepProfile>> profiles;
    const auto watch = [&](Sim& map) {
        profiles.push_back(std::make_unique<StepProfile>());
        map.setProfile(profiles.back().get());
    };
    watch(sim);
    const auto watched = [&](int steps) {
        std::string worst;
        double most = 0.0;
        double worstIn = 0.0;
        const Cost c = measure(steps, [&] {
            std::vector<std::vector<double>> was;
            for (const auto& p : profiles) {
                was.push_back(p->ms);
            }
            const auto t = Clock::now();
            step();
            const double took = msSince(t) - fedMs;
            if (took <= most) {
                return fedMs;
            }
            most = took;
            double top = 0.0;
            for (size_t m = 0; m < profiles.size(); ++m) {
                for (size_t n = 0; n < profiles[m]->names.size(); ++n) {
                    const std::string name = profiles[m]->names[n];
                    const double spent = profiles[m]->ms[n] - (n < was[m].size() ? was[m][n] : 0.0);
                    if (name != "total" && name != "otherMaps" && spent > top) {
                        top = spent;
                        worstIn = spent;
                        worst = name + " on map " + std::to_string(m);
                    }
                }
            }
            return fedMs;
        });
        std::printf("    longest step %.1f ms: %.1f in %s\n", most, worstIn, worst.c_str());
        return c;
    };
    // One to four: where four tiles meet there are three besides the colony's.
    for (int dir = 0; dir < 8 && live < 4; ++dir) {
        const int tile = world.neighbour(home, dir);
        Sim* const held = tile >= 0 ? sim.holdJoinedMap(tile) : nullptr;
        if (held == nullptr) {
            continue;
        }
        watch(*held);
        ++live;
        measure(60, step);
        char what[64];
        std::snprintf(what, sizeof(what), "%d more live tile%s", live, live == 1 ? "" : "s");
        line(what, watched(900));
    }

    for (const OtherMap& m : sim.otherMaps()) {
        m.sim->setProfile(nullptr);
    }
    sim.setProfile(nullptr);

    // The worst case: a battle in a far town while the colony goes on with its work (never two events at once: sneed). The
    // battle is a map of its own, as a town's is.
    SimSettings field;
    field.seed = seed;
    field.flatMap = true;
    field.checkpointEvery = 0;
    field.scenario = kBattlefieldScenario;
    field.mapSize = battlefieldMapSize(*defs);
    Sim battle(field, defs);
    BattlefieldCounts fighters;
    if (const std::string error = setUpBattlefield(battle, seed, fighters, perSide); !error.empty()) {
        std::fprintf(stderr, "joined: %s\n", error.c_str());
        return 2;
    }
    std::vector<double> homeMs, battleMs, both, side;
    for (int i = 0; i < 1200; ++i) {
        // Turn and turn about: one after the other, then each on its own core.
        if (i % 2 == 0) {
            const auto t0 = Clock::now();
            const double own = step();
            const double a = msSince(t0) - own;
            battle.step();
            const double b = msSince(t0) - own;
            homeMs.push_back(a);
            battleMs.push_back(b - a);
            both.push_back(b);
        } else {
            const auto t0 = Clock::now();
            std::thread other([&] { battle.step(); });
            const double own = step();
            other.join();
            side.push_back(msSince(t0) - own);
        }
    }
    const auto row = [](const char* what, const Cost& c) {
        std::printf("%-26s step avg %6.2f  p99 %6.2f  worst %6.2f ms\n", what, c.avg, c.p99, c.worst);
    };
    std::printf("worst case: %d a side in the town, the colony at work, %d live tiles besides\n", perSide, live);
    row("home", costOf(homeMs));
    row("the town's battle", costOf(battleMs));
    row("one after the other", costOf(both));
    row("each on its own core", costOf(side));
    return 0;
}

}  // namespace joinedscenario
