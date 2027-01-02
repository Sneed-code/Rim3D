// The game's own brow drawing (BrowHairs.cpp) for pictures without Unreal:  brows <data/defs> <out.raw> f|m <shape> <thickness> <fullness> <arch> <seed>
#include "ColonySim/BrowHairs.h"
#include "ColonySim/Defs.h"
#include <cstdio>
#include <cstdlib>
#include <string>
#include <vector>
int main(int n, char** a) {
    if (n < 9) return 1;
    colony::DefDatabase defs;
    std::vector<std::string> errors;
    colony::DefDatabase::loadDirectory(a[1], defs, errors);
    const colony::BrowRules rules = colony::BrowRules::read(defs);
    colony::BrowStyle style;
    for (size_t i = 0; i < rules.shapes.size(); ++i) if (rules.shapes[i].name == a[4]) style.shape = static_cast<int>(i);
    style.thickness = std::strtof(a[5], nullptr);
    style.fullness = std::strtof(a[6], nullptr);
    style.arch = std::strtof(a[7], nullptr);
    const std::vector<uint8_t> out = colony::drawBrows(rules, a[3][0] == 'f', colony::tidyBrows(rules, style), static_cast<uint32_t>(std::atoi(a[8])), 1024);
    std::FILE* f = std::fopen(a[2], "wb");
    std::fwrite(out.data(), 1, out.size(), f);
    return std::fclose(f);
}
