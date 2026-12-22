// Plays a short fight with the sim's own ship rules (ShipGuns.h) and writes what every gun and part did, for film.py.
//   P=game/Plugins/ColonySim; g++ -std=c++20 -O2 -I $P/Source/ColonySim/Public -isystem $P/ThirdParty tools/imperial/film_dump.cpp
//     $P/Source/ColonySim/Private/ShipGuns.cpp $P/Source/ColonySim/Private/Defs.cpp -o film_dump
//   ./film_dump data guns 6 > guns.json      ./film_dump data hurt 6 > hurt.json
#include "ColonySim/Defs.h"
#include "ColonySim/ShipGuns.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <vector>

using namespace colony;

namespace {

ShipPoint middleOf(const ShipPart& p) {
    const double mx = (p.lo.x + p.hi.x) * (p.mirror ? -0.5 : 0.5) * p.size;
    const double my = (p.lo.y + p.hi.y) * 0.5 * p.size;
    const double mz = (p.lo.z + p.hi.z) * 0.5 * p.size;
    return {p.at.x + p.turn[0][0] * mx + p.turn[0][1] * my + p.turn[0][2] * mz,
            p.at.y + p.turn[1][0] * mx + p.turn[1][1] * my + p.turn[1][2] * mz,
            p.at.z + p.turn[2][0] * mx + p.turn[2][1] * my + p.turn[2][2] * mz};
}

}  // namespace

int main(int argc, char** argv) {
    if (argc < 4) {
        return 1;
    }
    const bool hurt = std::string(argv[2]) == "hurt";
    const int steps = std::atoi(argv[3]) * 30;
    DefDatabase defs;
    std::vector<std::string> errors;
    ShipBattery ship;
    std::string error;
    if (!DefDatabase::loadDirectory(argv[1], defs, errors) || !ship.load(defs, "ImperialShip", error)) {
        std::fprintf(stderr, "%s\n", error.c_str());
        return 1;
    }
    std::vector<ShipTarget> enemies;
    if (hurt) {
        enemies = {{{170.0, 60.0, 75.0}, {-0.5, 0.6, 0.0}}, {{150.0, 150.0, 60.0}, {0.0, -0.5, 0.1}}};
    } else {
        enemies = {{{130.0, -150.0, 75.0}, {-0.5, 0.2, 0.05}}, {{60.0, -190.0, 60.0}, {0.4, 0.1, 0.0}}};
    }
    // Before the film: the guns load, then swing back for a moment so the film opens on them turning.
    const int before = hurt ? 90 : 75;
    std::vector<size_t> victims;
    for (size_t i = 0; i < ship.partCount(); ++i) {
        const ShipPart& p = ship.part(i);
        const bool gun = p.gun && ship.mount(i).name == "Shoulder2Port";
        if (gun || (!p.gun && p.at.x > 5.0 && p.at.x < 12.0 && (p.piece == "dome" || p.piece == "mast_small"))) {
            victims.push_back(i);
        }
    }
    std::printf("{\"guns\":[");
    for (size_t g = 0; g < ship.gunCount(); ++g) {
        std::printf("%s\"%s\"", g ? "," : "", ship.mount(g).name.c_str());
    }
    std::printf("],\"steps\":[");
    for (int i = -before; i < steps; ++i) {
        ship.engage(enemies);
        ship.step();
        for (ShipTarget& e : enemies) {
            e.at = {e.at.x + e.velocity.x, e.at.y + e.velocity.y, e.at.z + e.velocity.z};
        }
        if (i < 0) {
            continue;
        }
        std::printf("%s\n{\"pose\":[", i ? "," : "");
        for (size_t g = 0; g < ship.gunCount(); ++g) {
            const ShipGunState& s = ship.state(g);
            std::printf("%s[%.3f,%.3f", g ? "," : "", s.yaw, s.pitch);
            for (const ShipBarrelState& b : s.barrels) {
                std::printf(",%.3f", b.recoil);
            }
            std::printf("]");
        }
        std::printf("],\"shots\":[");
        bool first = true;
        for (const ShipShot& s : ship.shots()) {
            const ShipGunKind& k = ship.kindOf(s.gun);
            std::printf("%s{\"gun\":%zu,\"kind\":\"%s\",\"from\":[%.2f,%.2f,%.2f],\"way\":[%.4f,%.4f,%.4f],\"speed\":%.3f}", first ? "" : ",",
                        s.gun, k.defName.c_str(), s.from.x, s.from.y, s.from.z, s.direction.x, s.direction.y, s.direction.z, k.shellSpeed);
            first = false;
        }
        std::printf("],\"hits\":[");
        first = true;
        // The enemy's own autocannon: bursts at one victim after another.
        if (hurt && i >= 36 && i % 9 == 0) {
            for (const size_t v : victims) {
                if (ship.part(v).broken()) {
                    continue;
                }
                const ShipPoint to = middleOf(ship.part(v));
                const ShipPoint from = enemies[v % 2].at;
                ShipPoint d{to.x - from.x, to.y - from.y, to.z - from.z};
                const double length = std::sqrt(d.x * d.x + d.y * d.y + d.z * d.z);
                d = {d.x / length, d.y / length, d.z / length};
                const ShipHit hit = ship.shootAt(from, d, length + 20.0, 55.0);
                if (hit.what != ShipHit::What::Nothing) {
                    std::printf("%s{\"at\":[%.2f,%.2f,%.2f],\"way\":[%.3f,%.3f,%.3f],\"part\":%d,\"broke\":%s}", first ? "" : ",", hit.at.x, hit.at.y,
                                hit.at.z, d.x, d.y, d.z, hit.what == ShipHit::What::Part ? static_cast<int>(hit.part) : -1, hit.broke ? "true" : "false");
                    first = false;
                }
                break;
            }
        }
        std::printf("]}");
    }
    std::printf("],\"parts\":[");
    for (size_t i = 0; i < ship.partCount(); ++i) {
        const ShipPart& p = ship.part(i);
        const ShipPoint c = middleOf(p);
        std::printf("%s{\"piece\":\"%s\",\"at\":[%.2f,%.2f,%.2f],\"middle\":[%.2f,%.2f,%.2f],\"broken\":%s}", i ? "," : "", p.piece.c_str(), p.at.x, p.at.y,
                    p.at.z, c.x, c.y, c.z, p.broken() ? "true" : "false");
    }
    std::printf("]}\n");
    return 0;
}
