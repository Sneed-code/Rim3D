#include "BattleScenario.h"

#include "ColonySim/Allies.h"
#include "ColonySim/Battlefield.h"
#include "ColonySim/Combat.h"
#include "ColonySim/Commander.h"
#include "ColonySim/Commands.h"
#include "ColonySim/Cover.h"
#include "ColonySim/Events.h"
#include "ColonySim/Fighters.h"
#include "ColonySim/Health.h"
#include "ColonySim/Movement.h"
#include "ColonySim/Raids.h"
#include "ColonySim/Sim.h"
#include "ColonySim/Things.h"
#include "ColonySim/Trade.h"

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <map>
#include <string>
#include <utility>
#include <vector>

namespace battlescenario {

using namespace colony;

namespace {

constexpr int kSampleEvery = 15;   // the fighters are looked at this often
constexpr int kStuckSamples = 10;  // walking but under half a metre in this many samples: stuck
constexpr int kPeakSteps = 30;     // a real second at 1x: the dearest one is what a player feels
constexpr int kWarmUp = 30;        // the first steps, where everyone plans for the first time, are left out of the costs

struct Fight {
    int64_t steps = 0;
    int standing[2] = {0, 0};
    int left[2] = {0, 0};    // walked off the map
    int fallen[2] = {0, 0};  // down, dead or gone without walking off
    int downs = 0;
    int shots = 0;
    int64_t gunmen = 0;      // samples of a gunman standing still with an enemy known
    int64_t covered = 0;     // of them behind cover from the nearest enemy
    int64_t canFire = 0;     // of them with a shot planned
    int64_t roles[5] = {};   // samples of each part
    int64_t samples = 0;
    int64_t fallingBack = 0;
    int stuck = 0;
};

struct Seen {
    float x = 0.0f;
    float y = 0.0f;
    int samples = 0;
};

void look(Sim& sim, Fight& out, std::map<Entity, Seen>& seen) {
    const entt::registry& reg = sim.things().registry();
    std::vector<Entity> order;
    for (const Entity e : reg.view<const Fighter>()) {
        order.push_back(e);
    }
    for (const Entity e : order) {
        if (sim.health().incapacitated(e)) {
            seen.erase(e);
            continue;
        }
        const Fighter& f = reg.get<Fighter>(e);
        const Position& pos = reg.get<Position>(e);
        ++out.samples;
        ++out.roles[static_cast<int>(f.role)];
        out.fallingBack += f.fallingBack ? 1 : 0;
        // Standing to finish a shot or a burst before it goes on is no trouble (long guns take 3 s to aim, a minigun 5 s to
        // empty): only one that isn't shooting counts as stuck.
        const Shooter* gun = reg.try_get<Shooter>(e);
        const bool shooting = gun != nullptr && (gun->phase == ShotPhase::Aiming || gun->phase == ShotPhase::Firing);
        if (f.walk == 0 || shooting || reg.any_of<KnockedDown, Staggered>(e)) {
            seen.erase(e);
        } else {
            Seen& s = seen[e];
            const float dx = pos.x - s.x;
            const float dy = pos.y - s.y;
            if (s.samples == 0 || dx * dx + dy * dy >= 0.25f) {
                s = Seen{pos.x, pos.y, 1};
            } else if (++s.samples == kStuckSamples) {
                ++out.stuck;
            }
        }
        if (f.walk != 0 || f.known.empty() || sim.fighters().weaponRange(e) <= 0.0f) {
            continue;
        }
        float best = 1.0e9f;
        const KnownEnemy* near = nullptr;
        for (const KnownEnemy& k : f.known) {
            const float d = (k.x - pos.x) * (k.x - pos.x) + (k.y - pos.y) * (k.y - pos.y);
            if (d < best && !sim.health().incapacitated(k.pawn)) {
                best = d;
                near = &k;
            }
        }
        if (near != nullptr) {
            ++out.gunmen;
            out.covered += sim.cover().coverAgainst(cellOf(pos), Stance::Crouching, near->x, near->y) >= 0.5f ? 1 : 0;
            out.canFire += f.canFire ? 1 : 0;
        }
    }
}

double percent(int64_t part, int64_t whole) {
    return whole > 0 ? 100.0 * static_cast<double>(part) / static_cast<double>(whole) : 0.0;
}

// The average step of the dearest kPeakSteps in a row.
double dearestSecond(const std::vector<float>& stepMs) {
    double window = 0.0;
    double most = 0.0;
    for (size_t i = 0; i < stepMs.size(); ++i) {
        window += stepMs[i];
        if (i >= kPeakSteps) {
            window -= stepMs[i - kPeakSteps];
        }
        most = std::max(most, window / kPeakSteps);
    }
    return most;
}

}  // namespace

int run(uint64_t firstSeed, int seeds, int perSide, bool commanded, int allies, int commanders, const std::string& style, bool orders, int maxSteps, double budgetMs, std::shared_ptr<const DefDatabase> defs) {
    using Clock = std::chrono::steady_clock;
    std::vector<float> all;
    StepProfile profile;
    Fight sum;
    double peak = 0.0;
    int wins[2] = {0, 0};
    std::printf("seed  steps  avg ms  peak s  p99 ms  worst ms (system)        plans avg/most  standing   downs  shots  cover%%  shot%%  suppress/flank/push%%  back%%  stuck  path wait avg/most  hash\n");
    for (int k = 0; k < seeds; ++k) {
        const uint64_t seed = firstSeed + static_cast<uint64_t>(k);
        SimSettings settings;
        settings.seed = seed;
        settings.flatMap = true;
        settings.scenario = kBattlefieldScenario;
        settings.mapSize = std::max(battlefieldMapSize(*defs), perSide > 200 ? 256 : 0);
        Sim sim(settings, defs);
        BattlefieldCounts counts;
        if (const std::string error = setUpBattlefield(sim, seed, counts, perSide); !error.empty()) {
            std::fprintf(stderr, "battle: %s\n", error.c_str());
            return 2;
        }
        std::vector<Entity> sides[2];
        for (const Squad& s : sim.raids().state().squads) {
            for (int side = 0; side < 2; ++side) {
                if (s.id == counts.squads[side]) {
                    sides[side] = s.members;
                }
            }
        }
        // Whose raid has a commander (bit 1 the first side, bit 2 the second).
        for (int side = 0; side < 2; ++side) {
            if ((commanders & (1 << side)) == 0) {
                CommanderCommand off;
                off.action = CommanderAction::RaidsOff;
                off.side = sim.raids().factionId(counts.factions[side]);
                sim.submit(off);
            }
        }
        if (commanded) {
            // The west side is the player's: drafted colonists sent at the enemy in one attack-move (docs/design/squads.md).
            for (const Entity e : sides[0]) {
                sim.submit(SetFactionCommand{e, kPlayerFaction});
            }
            if ((commanders & 1) != 0) {
                CommanderCommand go;
                go.pawns = sides[0];
                go.cell = counts.centre[1];
                go.style = style;
                sim.submit(go);
            } else {
                SquadCommand on;
                on.action = SquadAction::Enable;
                sim.submit(on);
                SquadCommand go;
                go.pawns = sides[0];
                go.cell = counts.centre[1];
                sim.submit(go);
            }
        }
        if (allies > 0) {
            // A friendly faction comes to help the first side (docs/design/allies.md).
            std::string why;
            sim.trade().adjustGoodwill("FrayCompact", 200.0f, why);
            const Def* guard = defs->find("PawnKinds", "FrayGuard");
            const float each = guard != nullptr ? static_cast<float>(guard->number("combatPower", 100.0)) : 100.0f;
            AllyState answered = sim.allies().state();
            answered.seenSquad = sim.raids().state().nextSquad;  // only those brought here, no volunteers besides
            if (!sim.allies().restore(std::move(answered), why)) {
                return 2;
            }
            sim.step();  // they are on its side from now on
            if (!sim.raids().startRaid("FrayCompact", each * static_cast<float>(allies), -1, RaidStrategy::Assault, -1.0f, why)) {
                std::fprintf(stderr, "battle: no allies: %s\n", why.c_str());
                return 2;
            }
        }
        Contingent friends;  // as they were last seen
        int brought = 0;
        Fight fight;
        std::map<Entity, Seen> seen;
        std::vector<float> stepMs;
        float worst = 0.0f;
        uint64_t plans = 0;
        uint64_t mostPlans = 0;
        std::string worstSystem = "?";
        sim.setProfile(&profile);
        for (int64_t i = 0; i < maxSteps; ++i) {
            const std::vector<double> before = profile.ms;
            const uint64_t plansBefore = sim.fighters().plans();
            const auto start = Clock::now();
            sim.step();
            const float took = std::chrono::duration<float, std::milli>(Clock::now() - start).count();
            const uint64_t plansNow = sim.fighters().plans() - plansBefore;
            plans += plansNow;
            mostPlans = std::max(mostPlans, plansNow);
            if (i >= kWarmUp) {
                stepMs.push_back(took);
                if (took > worst) {
                    worst = took;
                    double most = 0.0;
                    for (size_t n = 0; n < profile.names.size(); ++n) {
                        const double spent = profile.ms[n] - (n < before.size() ? before[n] : 0.0);
                        if (std::string(profile.names[n]) != "total" && spent > most) {
                            most = spent;
                            worstSystem = profile.names[n];
                        }
                    }
                }
            }
            for (const Event& e : sim.events()) {
                fight.shots += e.type == EventType::ShotFired ? 1 : 0;
                if (e.type == EventType::CommandFailed) {
                    std::fprintf(stderr, "battle: a command failed: %s\n", e.message.c_str());
                    return 2;
                }
                fight.downs += e.type == EventType::PawnDowned ? 1 : 0;
                if (e.type == EventType::PawnLeftMap) {
                    for (int side = 0; side < 2; ++side) {
                        fight.left[side] += std::find(sides[side].begin(), sides[side].end(), e.thing) != sides[side].end() ? 1 : 0;
                    }
                }
                if (orders && e.type == EventType::AllyNews) {
                    std::printf("     %5.1f s  %s\n", static_cast<double>(i) / 30.0, e.message.c_str());
                }
                if (orders && e.type == EventType::ArmyOrder) {
                    std::printf("     %5.1f s  raid %u: %s (%d on their feet)\n", static_cast<double>(i) / 30.0, e.squad, e.message.c_str(), e.count);
                }
            }
            fight.steps = i + 1;
            if (i % kSampleEvery == 0) {
                look(sim, fight, seen);
                for (int side = 0; side < 2; ++side) {
                    fight.standing[side] = static_cast<int>(std::count_if(sides[side].begin(), sides[side].end(), [&](Entity e) {
                        return sim.things().exists(e) && !sim.health().incapacitated(e);
                    }));
                }
                if (allies > 0 && !sim.allies().state().contingents.empty()) {
                    friends = sim.allies().state().contingents.front();
                    brought = std::max(brought, friends.started);
                }
                if (allies > 0 ? sim.allies().state().contingents.empty() && brought > 0 : fight.standing[0] == 0 || fight.standing[1] == 0) {
                    break;
                }
            }
        }
        sim.setProfile(nullptr);
        for (int side = 0; side < 2; ++side) {
            fight.fallen[side] = static_cast<int>(sides[side].size()) - fight.standing[side] - fight.left[side];
            sum.fallen[side] += fight.fallen[side];
        }
        if (allies > 0) {
            int lying = 0;
            for (const auto [e, r] : sim.things().registry().view<const Raider>().each()) {
                const Health* h = sim.things().registry().try_get<Health>(e);
                lying += std::binary_search(friends.squads.begin(), friends.squads.end(), r.squad) && sim.things().spawned(e) && h != nullptr && !h->dead ? 1 : 0;
            }
            std::printf("     allies: %d came, %d dead (%d by the first side), %d still here, hit by the first side %d times, goodwill now %.0f\n", brought, friends.lost,
                        friends.lostToYou, lying, friends.accidents, static_cast<double>(sim.trade().goodwill("FrayCompact")));
        }
        const CommanderSystem::Stats& orderStats = sim.commander().stats();
        std::printf("     fallen %d v %d, left the map %d v %d; commander: %llu armies, helped %llu, committed %llu, rejoined %llu, pulled out %llu\n",
                    fight.fallen[0], fight.fallen[1], fight.left[0], fight.left[1], static_cast<unsigned long long>(orderStats.armies),
                    static_cast<unsigned long long>(orderStats.helped), static_cast<unsigned long long>(orderStats.committed),
                    static_cast<unsigned long long>(orderStats.rejoined), static_cast<unsigned long long>(orderStats.pulledOut));
        double total = 0.0;
        for (const float v : stepMs) {
            total += v;
        }
        std::vector<float> sorted = stepMs;
        std::sort(sorted.begin(), sorted.end());
        const double p99 = sorted.empty() ? 0.0 : static_cast<double>(sorted[sorted.size() * 99 / 100]);
        const PathStats& paths = sim.pathfinder().stats();
        std::printf("%4llu %6lld %7.2f %7.2f %7.2f %9.2f (%-12s)     %5.1f/%-4d %4d v %-4d %6d %6d %6.1f %6.1f     %5.1f/%4.1f/%4.1f     %5.1f %6d     %5.1f/%-5u  %016llx\n",
                    static_cast<unsigned long long>(seed), static_cast<long long>(fight.steps),
                    stepMs.empty() ? 0.0 : total / static_cast<double>(stepMs.size()), dearestSecond(stepMs), p99, static_cast<double>(worst), worstSystem.c_str(),
                    static_cast<double>(plans) / static_cast<double>(fight.steps), static_cast<int>(mostPlans),
                    fight.standing[0], fight.standing[1], fight.downs, fight.shots, percent(fight.covered, fight.gunmen),
                    percent(fight.canFire, fight.gunmen), percent(fight.roles[1], fight.samples), percent(fight.roles[2], fight.samples),
                    percent(fight.roles[3], fight.samples), percent(fight.fallingBack, fight.samples), fight.stuck,
                    static_cast<double>(paths.waitedSteps) / static_cast<double>(std::max<uint64_t>(1, paths.searches)), paths.maxWaitSteps,
                    static_cast<unsigned long long>(sim.stateHash()));
        std::fflush(stdout);
        peak = std::max(peak, dearestSecond(stepMs));
        all.insert(all.end(), stepMs.begin(), stepMs.end());
        wins[0] += fight.standing[0] > fight.standing[1] ? 1 : 0;
        wins[1] += fight.standing[1] > fight.standing[0] ? 1 : 0;
        sum.steps += fight.steps;
        sum.downs += fight.downs;
        sum.shots += fight.shots;
        sum.gunmen += fight.gunmen;
        sum.covered += fight.covered;
        sum.canFire += fight.canFire;
        sum.samples += fight.samples;
        sum.fallingBack += fight.fallingBack;
        sum.stuck += fight.stuck;
        for (int r = 0; r < 5; ++r) {
            sum.roles[r] += fight.roles[r];
        }
    }
    double total = 0.0;
    for (const float v : all) {
        total += v;
    }
    std::sort(all.begin(), all.end());
    const double avg = all.empty() ? 0.0 : total / static_cast<double>(all.size());
    std::vector<std::pair<double, const char*>> rows;
    for (size_t i = 0; i < profile.names.size(); ++i) {
        if (std::string(profile.names[i]) != "total") {
            rows.emplace_back(profile.ms[i] / static_cast<double>(std::max<int64_t>(1, profile.steps)), profile.names[i]);
        }
    }
    std::sort(rows.begin(), rows.end(), [](const auto& a, const auto& b) { return a.first > b.first; });
    std::printf("systems:");
    for (size_t i = 0; i < rows.size() && i < 10; ++i) {
        std::printf(" %s %.3f", rows[i].second, rows[i].first);
    }
    std::printf("\n{\"battle\":{\"perSide\":%d,\"commanded\":%s,\"seeds\":%d,\"avgMs\":%.3f,\"peakSecondMs\":%.2f,\"p99Ms\":%.2f,\"worstMs\":%.2f,\"wins\":[%d,%d],\"fallen\":[%d,%d],\"meanSteps\":%.0f,"
                "\"downs\":%d,\"shots\":%d,\"coverPercent\":%.1f,\"shotPercent\":%.1f,\"suppress\":%.1f,\"flank\":%.1f,\"push\":%.1f,"
                "\"fallBack\":%.1f,\"stuck\":%d}}\n",
                perSide, commanded ? "true" : "false", seeds, avg, peak, all.empty() ? 0.0 : static_cast<double>(all[all.size() * 99 / 100]),
                all.empty() ? 0.0 : static_cast<double>(all.back()), wins[0], wins[1], sum.fallen[0], sum.fallen[1], static_cast<double>(sum.steps) / std::max(1, seeds),
                sum.downs, sum.shots, percent(sum.covered, sum.gunmen), percent(sum.canFire, sum.gunmen), percent(sum.roles[1], sum.samples),
                percent(sum.roles[2], sum.samples), percent(sum.roles[3], sum.samples), percent(sum.fallingBack, sum.samples), sum.stuck);
    if (budgetMs > 0.0 && avg > budgetMs) {
        std::fprintf(stderr, "battle: the average step costs %.3f ms, over the budget of %.3f ms\n", avg, budgetMs);
        return 1;
    }
    return 0;
}

}  // namespace battlescenario
