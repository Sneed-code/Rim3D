// The great temple's plan (docs/design/great-temple.md).
//   templeplan <seed>            letters: . floor, # solid thing, digits a gate
//   templeplan <seed> --json     the plan itself, for tools/temple
//   templeplan <seed> --count n  checks n seeds from there; fails if one can't be finished
#include "ColonySim/TempleGen.h"

#include <nlohmann/json.hpp>

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

int main(int argc, char** argv) {
    const uint64_t seed = argc > 1 ? std::strtoull(argv[1], nullptr, 10) : 1;
    const std::string how = argc > 2 ? argv[2] : "";
    if (how == "--json") {
        std::puts(colony::templePlanText(seed).c_str());
        return 0;
    }
    if (how == "--count") {
        const int count = argc > 3 ? std::atoi(argv[3]) : 100;
        int bad = 0;
        for (int i = 0; i < count; ++i) {
            std::string why;
            if (!colony::templePlanSound(colony::templePlanText(seed + static_cast<uint64_t>(i)), why)) {
                std::printf("seed %llu: %s\n", static_cast<unsigned long long>(seed + static_cast<uint64_t>(i)), why.c_str());
                ++bad;
            }
        }
        std::printf("%d of %d can't be finished\n", bad, count);
        return bad == 0 ? 0 : 1;
    }
    const nlohmann::json plan = nlohmann::json::parse(colony::templePlanText(seed));
    const int n = colony::kTempleMapSize;
    std::vector<std::string> rows(static_cast<size_t>(n), std::string(static_cast<size_t>(n), ' '));
    const auto fill = [&](double x0, double y0, double x1, double y1, char c) {
        for (int y = static_cast<int>(std::floor(y0)); y < static_cast<int>(std::ceil(y1)); ++y) {
            for (int x = static_cast<int>(std::floor(x0)); x < static_cast<int>(std::ceil(x1)); ++x) {
                rows[static_cast<size_t>(y)][static_cast<size_t>(x)] = c;
            }
        }
    };
    for (const auto& f : plan["floors"]) fill(f[0], f[1], f[2], f[3], '.');
    for (const auto& s : plan["solids"]) fill(s[0], s[1], s[2], s[3], '#');
    for (const auto& r : plan["rounds"]) {
        const double x = r[0], y = r[1], rad = r[2];
        fill(x - rad, y - rad, x + rad, y + rad, '#');
    }
    for (const auto& r : plan["rooms"]) {
        for (const auto& p : r["posts"]) fill(p[0], p[1], p[0].get<double>() + 0.1, p[1].get<double>() + 0.1, 'g');
        for (const auto& l : r["loot"]) fill(l["at"][0], l["at"][1], l["at"][0].get<double>() + 0.1, l["at"][1].get<double>() + 0.1, '$');
    }
    for (const auto& u : plan["uses"]) fill(u["cell"][0], u["cell"][1], u["cell"][0].get<double>() + 0.1, u["cell"][1].get<double>() + 0.1, 'U');
    int g = 1;
    for (const auto& u : plan["gates"]) fill(u["at"][0], u["at"][1], u["at"][0].get<double>() + 0.1, u["at"][1].get<double>() + 0.1, static_cast<char>('0' + g++));
    for (int y = n - 1; y >= 0; --y) {
        if (rows[static_cast<size_t>(y)].find_first_not_of(' ') != std::string::npos) std::puts(rows[static_cast<size_t>(y)].c_str());
    }
    return 0;
}
