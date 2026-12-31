#include "WildlifeScenario.h"

#include "ColonySim/Animals.h"
#include "ColonySim/Clock.h"
#include "ColonySim/Health.h"
#include "ColonySim/Map.h"
#include "ColonySim/Plants.h"
#include "ColonySim/Sim.h"
#include "ColonySim/Things.h"
#include "ColonySim/Wildlife.h"

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <string>
#include <utility>
#include <vector>

namespace wildlifescenario {

namespace {

using namespace colony;

double wildScenarioNatural(WildlifeSystem& w, bool predators, bool now) {
    double heads = 0.0;
    for (size_t k = 0; k < w.kinds().size(); ++k) {
        if (w.kinds()[k].predator == predators) {
            heads += now ? w.heads(w.tile(), static_cast<int>(k)) : w.naturalHeads(w.tile(), static_cast<int>(k));
        }
    }
    return heads;
}

}  // namespace

int run(const Options& options, std::shared_ptr<const DefDatabase> defs) {
    if (!defs) {
        std::fprintf(stderr, "--wildlife needs the game's defs\n");
        return 2;
    }
    SimSettings settings;
    settings.seed = options.seed;
    settings.mapSize = options.numbers ? 64 : options.size;
    settings.wildAnimals = options.percent;
    settings.checkpointEvery = 0;
    settings.world.enabled = true;
    settings.world.generator = options.home ? World::kHomeGenerator : 0;
    Sim sim(settings, defs);
    WildlifeSystem& wild = sim.wildlife();
    if (!wild.active()) {
        std::fprintf(stderr, "no wild animals here\n");
        return 2;
    }
    StepProfile profile;
    sim.setProfile(&profile);
    const auto began = std::chrono::steady_clock::now();
    const int days = std::max(1, static_cast<int>(options.days));
    const int every = std::max(1, days / 24);
    const int64_t firstDay = sim.time().seconds / kSecondsPerDay;
    std::setvbuf(stdout, nullptr, _IOLBF, 4096);
    std::printf("day season | tile: plant eaters / natural, predators / natural | map: heads, plants | arrived left born kills carrion treks crops\n");
    for (int d = 0; d <= days; ++d) {
        if (d % every == 0) {
            const AnimalStats& s = sim.animals().stats();
            int onMap = 0;
            for (const WildRow& r : wild.rows()) {
                onMap += r.onMap;
            }
            std::printf("%4d %d | %6.1f /%6.1f  %5.1f /%5.1f | %4d %7zu | %llu %llu %llu %llu %llu %llu %llu\n", d,
                        static_cast<int>((firstDay + d) % kDaysPerYear / kDaysPerSeason), wildScenarioNatural(wild, false, true), wildScenarioNatural(wild, false, false),
                        wildScenarioNatural(wild, true, true), wildScenarioNatural(wild, true, false), onMap, sim.plants().count(),
                        static_cast<unsigned long long>(s.arrived), static_cast<unsigned long long>(s.left), static_cast<unsigned long long>(s.born),
                        static_cast<unsigned long long>(s.kills), static_cast<unsigned long long>(s.scavenged), static_cast<unsigned long long>(s.treks),
                        static_cast<unsigned long long>(s.crops));
        }
        if (options.numbers) {
            wild.step(firstDay + d);
            double all = 0.0;
            for (size_t k = 0; k < wild.kinds().size(); ++k) {
                all += wild.heads(wild.tile(), static_cast<int>(k));
            }
            for (size_t k = 0; k < wild.kinds().size() && all > 0.0; ++k) {
                const double heads = wild.heads(wild.tile(), static_cast<int>(k));
                wild.setHeads(wild.tile(), static_cast<int>(k), std::max(0.0, heads - options.hunted * heads / all));
            }
        } else {
            for (int hour = 0; hour < 24; ++hour) {
                sim.stepMany(kSecondsPerHour);
                if (hour >= options.hunted) {
                    continue;
                }
                std::vector<Entity> game;  // a hunter takes one an hour, whichever is first
                for (const auto [e, a] : sim.things().registry().view<const Animal>().each()) {
                    const Health* body = sim.things().registry().try_get<Health>(e);
                    if (a.wild && (body == nullptr || !body->dead)) {
                        game.push_back(e);
                    }
                }
                std::sort(game.begin(), game.end());
                if (!game.empty()) {
                    sim.things().destroy(game[static_cast<size_t>(d * 7 + hour * 13) % game.size()]);
                }
            }
        }
    }
    std::printf("\nkind                 on map   tile  natural  share  how\n");
    for (const WildRow& r : wild.rows()) {
        std::printf("%-20s %6d %6.1f  %7.1f  %5.2f  %s\n", sim.defs().get(r.def).defName().c_str(), r.onMap, r.heads,
                    wild.naturalHeads(wild.tile(), wild.kindIndex(r.def)), r.share, wildLevelName(r.level));
    }
    sim.setProfile(nullptr);
    std::vector<std::pair<double, const char*>> costs;
    for (size_t i = 0; i < profile.names.size(); ++i) {
        costs.emplace_back(profile.ms[i], profile.names[i]);
    }
    std::sort(costs.begin(), costs.end(), [](const auto& a, const auto& b) { return a.first > b.first; });
    for (size_t i = 0; i < costs.size() && i < 8; ++i) {
        std::printf("%-12s %9.1f us a step\n", costs[i].second, costs[i].first * 1000.0 / (static_cast<double>(days + 1) * static_cast<double>(kSecondsPerDay)));
    }
    std::printf("%d days in %.1f s\n", days, std::chrono::duration<double>(std::chrono::steady_clock::now() - began).count());
    return 0;
}

}  // namespace wildlifescenario
