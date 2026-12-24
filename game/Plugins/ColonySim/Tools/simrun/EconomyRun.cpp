#include "EconomyRun.h"

#include "ColonySim/Clock.h"
#include "ColonySim/Economy.h"
#include "ColonySim/Random.h"
#include "ColonySim/Trade.h"
#include "ColonySim/World.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <functional>
#include <string>
#include <vector>

namespace economyrun {

namespace {

using colony::Economy;

// What a trader pays and gets for goods worth 1, before the town's prices.
struct Terms {
    float buys = 1.4f;
    float sells = 0.6f;
};

Terms terms(const colony::TradeRules& rules, float improvement) {
    return Terms{rules.colonyBuysAt * (1.0f - improvement), std::min(rules.colonySellsAt * (1.0f + improvement), rules.colonyBuysAt * (1.0f - improvement))};
}

double buy(Economy& e, int town, int good, float worth, const Terms& t) {
    const double cost = static_cast<double>(e.factorOver(town, good, 0.0f, -worth)) * static_cast<double>(worth * t.buys);
    e.dealt(town, good, -worth);
    return cost;
}

double sell(Economy& e, int town, int good, float worth, const Terms& t) {
    const double gain = static_cast<double>(e.factorOver(town, good, 0.0f, worth)) * static_cast<double>(worth * t.sells);
    e.dealt(town, good, worth);
    return gain;
}

float tilesApart(const colony::World& w, int a, int b) {
    int dx = std::abs(w.tileX(a) - w.tileX(b));
    dx = std::min(dx, w.width() - dx);
    const int dy = w.tileY(a) - w.tileY(b);
    return std::sqrt(static_cast<float>(dx * dx + dy * dy));
}

// A caravan that never does anything but trade: from where it is, it looks at every pair of towns in reach (and knows all their
// prices, which no player does), loads what pays best for the days it takes, and goes. Returns silver a day, year by year.
std::vector<double> roundTrips(const colony::World& world, const colony::DefDatabase& defs, uint64_t seed, int days, const Terms& t, float load, float swing) {
    Economy e(world, defs, seed, 0);
    e.setSwing([swing] { return swing; });
    std::vector<double> years;
    double earned = 0.0;
    int at = e.townOf("", std::max(0, world.startTile()));
    int64_t day = 0;
    int64_t yearFrom = 0;
    while (day < days && at >= 0) {
        double best = 0.0;
        int from = -1;
        int to = -1;
        int what = -1;
        float much = 0.0f;
        int walk = 0;  // days to where it loads
        int bestDays = 1;
        const auto tileOf = [&e](int town) { return e.state().towns[static_cast<size_t>(town)].tile; };
        for (int i = 0; i < e.orbit(); ++i) {
            const float empty = tilesApart(world, tileOf(at), tileOf(i));
            if (empty > 30.0f) {
                continue;
            }
            const int first = i == at ? 0 : 1 + static_cast<int>(empty / 13.6f);
            for (int j = 0; j < e.orbit(); ++j) {
                const float far = tilesApart(world, tileOf(i), tileOf(j));
                if (j == i || far > 30.0f) {
                    continue;
                }
                const int trip = 1 + static_cast<int>(far / 13.6f);
                for (int g = 0; g < static_cast<int>(e.rules().goods.size()); ++g) {
                    if (e.fill(i, g) < e.fill(j, g)) {
                        continue;
                    }
                    for (const float part : {0.1f, 0.3f, 1.0f}) {
                        const float worth = load * part;
                        const double gain = static_cast<double>(e.factorOver(j, g, 0.0f, worth) * t.sells * worth) - static_cast<double>(e.factorOver(i, g, 0.0f, -worth) * t.buys * worth);
                        if (gain / (first + trip) > best) {
                            best = gain / (first + trip);
                            from = i;
                            to = j;
                            what = g;
                            much = worth;
                            walk = first;
                            bestDays = trip;
                        }
                    }
                }
            }
        }
        if (to < 0) {
            ++day;
            e.step(day, {}, false);
        } else {
            day += walk;
            e.step(day, {}, false);
            earned -= buy(e, from, what, much, t);
            day += bestDays;
            e.step(day, {}, false);
            earned += sell(e, to, what, much, t);
            at = to;
        }
        if (day - yearFrom >= colony::kDaysPerYear || day >= days) {
            years.push_back(earned / static_cast<double>(std::max<int64_t>(1, day - yearFrom)));
            earned = 0.0;
            yearFrom = day;
        }
    }
    return years;
}

// Somebody who sits in one town with a big purse, buys whatever is cheap there and sells it again when it is dear.
double sitting(const colony::World& world, const colony::DefDatabase& defs, uint64_t seed, int days, const Terms& t, float swing) {
    Economy e(world, defs, seed, 0);
    e.setSwing([swing] { return swing; });
    double best = 0.0;
    const int goods = static_cast<int>(e.rules().goods.size());
    const int towns = e.orbit();
    std::vector<float> held(static_cast<size_t>(towns * goods), 0.0f);
    std::vector<double> purse(static_cast<size_t>(towns), 0.0);
    std::vector<double> paid(static_cast<size_t>(towns * goods), 0.0);
    for (int d = 1; d <= days; ++d) {
        e.step(d, {}, false);
        for (int i = 0; i < towns; ++i) {
            for (int g = 0; g < goods; ++g) {
                float& have = held[static_cast<size_t>(i * goods + g)];
                double& cost = paid[static_cast<size_t>(i * goods + g)];
                const float now = e.factor(i, g);
                if (now < 0.8f && have < 4000.0f) {
                    const double price = buy(e, i, g, 500.0f, t);
                    cost += price;
                    purse[static_cast<size_t>(i)] -= price;
                    have += 500.0f;
                } else if (have > 0.0f && static_cast<double>(e.factorOver(i, g, 0.0f, 500.0f) * t.sells * have) > cost * 1.02) {
                    purse[static_cast<size_t>(i)] += sell(e, i, g, 500.0f, t);
                    cost -= cost * static_cast<double>(500.0f / have);
                    have -= 500.0f;
                }
            }
        }
    }
    for (int i = 0; i < towns; ++i) {
        for (int g = 0; g < goods; ++g) {  // what is left goes at half price, to nobody's harm
            purse[static_cast<size_t>(i)] += 0.5 * static_cast<double>(held[static_cast<size_t>(i * goods + g)]);
        }
        best = std::max(best, purse[static_cast<size_t>(i)] / days);
    }
    return best;
}

}  // namespace

int run(uint64_t seed, int days, bool verbose, std::shared_ptr<const colony::DefDatabase> defs) {
    if (defs == nullptr || !colony::EconomyRules::read(*defs).present) {
        std::fprintf(stderr, "--economy needs the game's defs\n");
        return 1;
    }
    const colony::TradeRules trade = colony::TradeRules::read(*defs);
    int bad = 0;
    const auto fail = [&bad](const std::string& what) {
        std::printf("  FAILED: %s\n", what.c_str());
        ++bad;
    };
    for (int w = 0; w < 3; ++w) {
        const uint64_t worldSeed = seed + static_cast<uint64_t>(w);
        const colony::World world = colony::World::generate(*defs, worldSeed, 0, 0, w == 0 ? colony::World::kHomeGenerator : colony::World::kPlanetGenerator);
        const auto began = std::chrono::steady_clock::now();
        Economy e(world, *defs, worldSeed, 0);
        const size_t goods = e.rules().goods.size();
        const int towns = e.orbit();
        std::printf("%s (seed %llu): %d trading towns\n", w == 0 ? "home world" : "made world", static_cast<unsigned long long>(worldSeed), towns);
        std::vector<std::vector<float>> prices(goods);
        std::vector<double> first(goods, 0.0);
        std::vector<int> dry(static_cast<size_t>(towns) * goods, 0);
        int dryest = 0;
        std::string dryWhere;
        double leastFood = 1000.0;
        long wagons = 0;
        long trains = 0;
        long moving = 0;
        long troubled = 0;
        size_t mostFreight = 0;
        for (int d = 1; d <= days; ++d) {
            e.step(d, {}, false);
            for (const colony::EconomyFreight& f : e.state().freight) {
                (f.train ? trains : wagons) += 1;
            }
            mostFreight = std::max(mostFreight, e.state().freight.size());
            troubled += static_cast<long>(e.state().troubles.size());
            for (int i = 0; i < towns; ++i) {
                for (size_t g = 0; g < goods; ++g) {
                    const int good = static_cast<int>(g);
                    prices[g].push_back(e.factor(i, good));
                    moving += e.arrow(i, good) != 0 ? 1 : 0;
                    if (e.rules().goods[g].mustHave) {
                        leastFood = std::min(leastFood, static_cast<double>(e.fill(i, good) * e.rules().goods[g].days));
                    }
                    int& run = dry[static_cast<size_t>(i) * goods + g];
                    run = e.fill(i, good) < 0.1f ? run + 1 : 0;
                    if (run > dryest) {
                        dryest = run;
                        dryWhere = e.rules().goods[g].label + " at " + e.townName(i);
                    }
                }
            }
        }
        const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - began).count();
        const double all = static_cast<double>(towns) * static_cast<double>(goods) * days;
        std::printf("  %.3f ms a game day (with these checks); %.1f loads on the road (%.1f by rail), most %zu; %.1f towns in trouble; an arrow on %.0f%% of prices\n", ms / (days + 120),
                    static_cast<double>(wagons + trains) / days, static_cast<double>(trains) / days, mostFreight, static_cast<double>(troubled) / days,
                    100.0 * static_cast<double>(moving) / all);
        std::printf("  price against usual          lowest  1 in 10  middle  9 in 10  highest   stores at the end\n");
        for (size_t g = 0; g < goods; ++g) {
            std::vector<float>& p = prices[g];
            std::sort(p.begin(), p.end());
            const auto at = [&p](double share) { return static_cast<double>(p[static_cast<size_t>(share * static_cast<double>(p.size() - 1))]); };
            double stock = 0.0;
            double usual = 0.0;
            for (int i = 0; i < towns; ++i) {
                stock += static_cast<double>(e.state().towns[static_cast<size_t>(i)].shelves[g].stock);
                usual += static_cast<double>(e.uses(i, static_cast<int>(g)) * e.rules().goods[g].days);
            }
            std::printf("  %-28s %6.2f  %7.2f  %6.2f  %7.2f  %7.2f   %.2f\n", e.rules().goods[g].label.c_str(), at(0.0), at(0.1), at(0.5), at(0.9), at(1.0), stock / usual);
            if (stock / usual > 2.0 || stock / usual < 0.4) {
                fail("the world's stores of " + e.rules().goods[g].label + " fill up or run dry");
            }
        }
        std::printf("  longest any town was nearly out of anything: %d days (%s)\n", dryest, dryWhere.c_str());
        if (dryest > 12) {
            fail("a town ran dry");
        }
        std::printf("  least food any town had: %.0f days of it\n", leastFood);
        if (leastFood < 2.0) {
            fail("a town starved");
        }

        if (verbose) {
            for (int i = 0; i < std::min(towns, 14); ++i) {
                std::printf("  %s:\n", e.townName(i).c_str());
                for (const Economy::Tip& tip : e.tips(i, 5)) {
                    std::printf("      %s %-26s x%.2f  %s\n", tip.arrow > 0 ? "dear " : "cheap", tip.label.c_str(), static_cast<double>(tip.factor), tip.reason.c_str());
                }
                for (const std::string& line : e.coming(i)) {
                    std::printf("      coming: %s\n", line.c_str());
                }
            }
            for (const colony::EconomyNews& n : e.state().news) {
                std::printf("  day %lld: %s\n", static_cast<long long>(n.day), n.text.c_str());
            }
        }

        // Buying and selling back at once never pays, however good the haggler and however far the slider is up.
        colony::Rng rng(worldSeed);
        const Terms sharpest = terms(trade, trade.improvementCap);
        for (const float swing : {1.0f, 1.5f}) {
            e.setSwing([swing] { return swing; });
            double worst = -1.0;
            for (int n = 0; n < 4000; ++n) {
                const int town = static_cast<int>(rng.below(static_cast<uint32_t>(towns + 1)));
                double purse = 0.0;
                double through = 0.0;
                const int g = static_cast<int>(rng.below(static_cast<uint32_t>(goods)));
                float held = 0.0f;
                for (int k = 0; k < 6; ++k) {
                    const float much = rng.range(50.0f, 5000.0f);
                    if (rng.below(2) == 0) {
                        purse -= buy(e, town, g, much, sharpest);
                        held += much;
                    } else {
                        purse += sell(e, town, g, much, sharpest);
                        held -= much;
                    }
                    through += static_cast<double>(much);
                }
                purse += held > 0.0f ? sell(e, town, g, held, sharpest) : -buy(e, town, g, -held, sharpest);
                worst = std::max(worst, purse / through);
            }
            std::printf("  going round in one town, best haggler, slider %.1f: at best %+.2f%% of what changed hands\n", static_cast<double>(swing), 100.0 * worst);
            if (worst > 0.0005) {
                fail("trading in circles in one town pays");
            }
        }

        struct Who {
            const char* name;
            float improvement;
            float load;
            float swing;
            double most;
        };
        for (const Who& who : {Who{"nobody's haggler, 3,000 a load", 0.0f, 3000.0f, 1.0f, 60.0}, Who{"a good haggler (Social 10), 3,000 a load", 0.17f, 3000.0f, 1.0f, 220.0},
                               Who{"the best there can be, 3,000 a load", 0.395f, 3000.0f, 1.0f, 700.0}, Who{"the best, 10,000 a load, slider full up", 0.395f, 10000.0f, 1.5f, 2500.0}}) {
            const std::vector<double> years = roundTrips(world, *defs, worldSeed, days, terms(trade, who.improvement), who.load, who.swing);
            std::printf("  round trips, %s: silver a day by year", who.name);
            double most = 0.0;
            for (const double y : years) {
                std::printf(" %.0f", y);
                most = std::max(most, y);
            }
            std::printf("\n");
            if (most > who.most) {
                fail("round trips pay too well");
            }
        }
        const double sat = sitting(world, *defs, worldSeed, days, sharpest, 1.0f);
        std::printf("  hoarding in one town, the best town and haggler: %.0f silver a day\n", sat);

        // A colony that brings the same goods to the same town, 500 worth every day.
        Economy f(world, *defs, worldSeed, 0);
        const int home = f.townOf("", std::max(0, world.startTile()));
        const int cloth = 1;
        std::printf("  500 of cloth to %s every day, price on day", f.townName(home).c_str());
        for (int d = 1; d <= 60; ++d) {
            f.step(d, {}, false);
            sell(f, home, cloth, 500.0f, Terms{});
            if (d == 1 || d == 10 || d == 30 || d == 60) {
                std::printf(" %d: %.2f", d, static_cast<double>(f.factor(home, cloth)));
            }
        }
        const float low = f.factor(home, cloth);
        for (int d = 61; d <= 90; ++d) {
            f.step(d, {}, false);
        }
        std::printf(", and 30 days after stopping: %.2f\n", static_cast<double>(f.factor(home, cloth)));
        if (low > 0.75f || f.factor(home, cloth) < low + 0.05f) {
            fail("flooding a market doesn't bring the price down, or it never comes back");
        }
    }
    std::printf(bad == 0 ? "economy: OK\n" : "economy: %d checks FAILED\n", bad);
    return bad == 0 ? 0 : 1;
}

}  // namespace economyrun
