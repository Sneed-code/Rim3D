#include "MountedBattle.h"

#include "ColonySim/Aircraft.h"
#include "ColonySim/Animals.h"
#include "ColonySim/Clock.h"
#include "ColonySim/Combat.h"
#include "ColonySim/Commands.h"
#include "ColonySim/Events.h"
#include "ColonySim/Fighters.h"
#include "ColonySim/Health.h"
#include "ColonySim/Map.h"
#include "ColonySim/Movement.h"
#include "ColonySim/Riding.h"
#include "ColonySim/Sim.h"
#include "ColonySim/Things.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <string>
#include <utility>
#include <vector>

namespace mountedbattle {

using namespace colony;

namespace {

constexpr const char* kModes[3] = {"on foot", "horses", "wheels"};

// Free cells in rows, `gap` apart, from (x, y) outwards.
std::vector<CellPos> battleCells(Sim& sim, int x, int dir, int count, int gap) {
    std::vector<CellPos> cells;
    const int size = sim.map().height();
    for (int col = 0; static_cast<int>(cells.size()) < count && col < 40; ++col) {
        for (int k = 0; static_cast<int>(cells.size()) < count && k * gap < size * 2 / 3; ++k) {
            const CellPos c{x - dir * col * gap, size / 2 + (k % 2 == 0 ? k / 2 : -(k + 1) / 2) * gap, 0};
            if (sim.map().inBounds(c) && sim.riding().openCell(c) && sim.map().obstacleDm(c) == 0) {
                cells.push_back(c);
            }
        }
    }
    return cells;
}

}  // namespace

int run(uint64_t seed, int mapSize, int aSide, int steps, std::shared_ptr<const DefDatabase> defs) {
    using Clock = std::chrono::steady_clock;
    bool bad = false;
    for (int mode = 0; mode < 3; ++mode) {
        SimSettings settings{seed, mapSize, 0, 0};
        Sim sim(settings, defs);
        entt::registry& reg = sim.things().registry();
        std::string why;
        std::vector<Entity> riders;
        std::vector<Entity> all;
        for (int side = 0; side < 2; ++side) {
            const int dir = side == 0 ? 1 : -1;
            const int seatsEach = mode == 2 ? 2 : 1;
            const std::vector<CellPos> cells = battleCells(sim, mapSize / 2 - dir * 22, dir, aSide / seatsEach, mode == 2 ? 4 : 2);
            for (size_t i = 0; i < cells.size(); ++i) {
                uint32_t craft = 0;
                for (int s = 0; s < seatsEach; ++s) {
                    const Entity pawn = sim.things().spawn("Human", cells[i]);
                    sim.combat().equip(pawn, sim.things().make(sim.defs().idOf("Things", (i + static_cast<size_t>(s)) % 3 == 0 ? "Gun_Autopistol" : "Gun_AssaultRifle")));
                    sim.submit(SetFactionCommand{pawn, static_cast<uint32_t>(2 + side)});
                    all.push_back(pawn);
                    if (mode == 0) {
                        continue;
                    }
                    riders.push_back(pawn);
                    const float x = static_cast<float>(cells[i].x) + 0.5f;
                    const float y = static_cast<float>(cells[i].y) + 0.5f;
                    if (mode == 1) {
                        const Entity horse = sim.things().spawn("Horse", cells[i]);
                        sim.riding().mount(pawn, horse, false, why, true);
                    } else {
                        if (s == 0) {
                            sim.aircraft().spawn(sim.defs().idOf("Things", i % 2 == 0 ? "Vehicle_Motorcycle" : "Vehicle_Buggy"), x, y, side == 0 ? 0.0f : 3.14159f,
                                                 static_cast<uint32_t>(2 + side), craft, why);
                        }
                        sim.riding().mountCraft(pawn, craft, 255, false, why);
                    }
                    if (Rider* const up = sim.things().registry().try_get<Rider>(pawn)) {
                        up->stay = true;  // a mounted attack: they fight from up there
                    }
                }
            }
        }
        StepProfile profile;
        sim.setProfile(&profile);
        std::vector<float> stepMs;
        uint64_t shots = 0;
        uint64_t riderSteps = 0;
        uint64_t movingSteps = 0;
        uint64_t aimMoving = 0;
        std::vector<int> still(riders.size(), 0);  // steps in a row with an enemy, no way to shoot and no movement
        int stuckMost = 0;
        uint64_t stuckRiders = 0;
        for (int i = 0; i < steps; ++i) {
            const auto before = Clock::now();
            sim.step();
            stepMs.push_back(std::chrono::duration<float, std::milli>(Clock::now() - before).count());
            for (const Event& e : sim.events()) {
                shots += e.type == EventType::ShotFired ? 1 : 0;
            }
            for (size_t k = 0; k < riders.size(); ++k) {
                const Rider* r = reg.valid(riders[k]) ? sim.riding().of(riders[k]) : nullptr;
                const Fighter* f = r != nullptr ? reg.try_get<Fighter>(riders[k]) : nullptr;
                if (f == nullptr || r->seat > 0) {
                    still[k] = 0;
                    continue;
                }
                const bool moving = r->pace * static_cast<float>(kStepsPerRealSecondAt1x) > 1.0f;
                const Shooter* s = reg.try_get<Shooter>(riders[k]);
                const bool shooting = s != nullptr && s->phase != ShotPhase::Ready;
                ++riderSteps;
                movingSteps += moving ? 1 : 0;
                aimMoving += moving && shooting ? 1 : 0;
                // One that is hurt and well away from the fight waits there, as it should.
                still[k] = !moving && !shooting && !f->fallingBack && f->target != kNoEntity ? still[k] + 1 : 0;
                if (still[k] == 150) {
                    ++stuckRiders;
                }
                stuckMost = std::max(stuckMost, still[k]);
            }
        }
        sim.setProfile(nullptr);
        int up = 0;
        for (const Entity p : all) {
            up += reg.valid(p) && !sim.health().incapacitated(p) ? 1 : 0;
        }
        double total = 0.0;
        for (const float v : stepMs) {
            total += v;
        }
        std::sort(stepMs.begin(), stepMs.end());
        std::vector<std::pair<double, const char*>> rows;
        for (size_t i = 0; i < profile.names.size(); ++i) {
            if (std::string(profile.names[i]) != "total") {
                rows.emplace_back(profile.ms[i] / steps, profile.names[i]);
            }
        }
        std::sort(rows.begin(), rows.end(), [](const auto& a, const auto& b) { return a.first > b.first; });
        std::printf("%-8s %zu fighters: %.2f ms a step, p99 %.2f, worst %.2f |", kModes[mode], all.size(), total / steps,
                    static_cast<double>(stepMs[stepMs.size() * 99 / 100]), static_cast<double>(stepMs.back()));
        for (size_t i = 0; i < std::min<size_t>(5, rows.size()); ++i) {
            std::printf(" %s %.2f", rows[i].second, rows[i].first);
        }
        std::printf(" | shots %llu, still up %d", static_cast<unsigned long long>(shots), up);
        if (mode > 0) {
            const double each = static_cast<double>(std::max<uint64_t>(1, riderSteps));
            std::printf(" | drivers and riders moving %.0f%%, shooting on the move %.0f%%, thrown %llu, stood still over 5 s %llu (longest %.1f s)",
                        100.0 * static_cast<double>(movingSteps) / each, 100.0 * static_cast<double>(aimMoving) / each,
                        static_cast<unsigned long long>(sim.riding().thrown()), static_cast<unsigned long long>(stuckRiders), stuckMost / 30.0);
            bad = bad || aimMoving == 0 || stuckRiders * 10 > riders.size();
        }
        std::printf("\n");
        std::fflush(stdout);
    }
    return bad ? 1 : 0;
}

}  // namespace mountedbattle
