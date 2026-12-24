// Draws the plan of a place to explore (docs/design/explore-sites.md):
//   siteplan Bunker 7              letters on the console
//   siteplan Bunker 7 --json       everything in it, for the preview pictures (tools/procgen/sites)
//   siteplan all 1 --count 200     only checks: exit 1 if one of them is not sound
#include "ColonySim/Defs.h"
#include "ColonySim/SiteDress.h"
#include "ColonySim/SiteGen.h"

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#include <string>
#include <vector>

namespace {

void printLetters(const colony::SitePlan& plan) {
    std::vector<std::string> rows(static_cast<size_t>(plan.height), std::string(static_cast<size_t>(plan.width), ' '));
    const auto put = [&](int x, int y, char c) { rows[static_cast<size_t>(y)][static_cast<size_t>(x)] = c; };
    for (int y = 0; y < plan.height; ++y) {
        for (int x = 0; x < plan.width; ++x) {
            const colony::SiteCell c = plan.at(x, y);
            put(x, y, c == colony::SiteCell::Wall ? '#' : c == colony::SiteCell::Door ? '+' : c == colony::SiteCell::Gap ? ',' : c == colony::SiteCell::Floor ? '.' : ' ');
        }
    }
    for (const colony::SiteProp& p : plan.props) {
        for (int y = p.cell.y; y < p.cell.y + p.sizeY; ++y) {
            for (int x = p.cell.x; x < p.cell.x + p.sizeX; ++x) {
                put(x, y, p.trap ? '^' : p.turret ? 'T' : p.def[0]);
            }
        }
    }
    for (const colony::SiteLootSpot& l : plan.loot) {
        put(l.cell.x, l.cell.y, '$');
    }
    for (const colony::CellPos& c : plan.clues) {
        put(c.x, c.y, '?');
    }
    for (const colony::CellPos& c : plan.deep) {
        put(c.x, c.y, '*');
    }
    put(plan.entrance.x, plan.entrance.y, '@');
    for (size_t y = rows.size(); y > 0; --y) {
        std::printf("%s\n", rows[y - 1].c_str());
    }
    for (const colony::SiteRoom& r : plan.rooms) {
        std::printf("%s (%d steps in)  ", r.role.c_str(), r.depth);
    }
    std::printf("\n");
}

// What lies about in it, its pipes, beams and ceilings.
std::vector<colony::SiteDressPiece> dressOf(const colony::DefDatabase& defs, const colony::SitePlan& plan, unsigned long long seed) {
    const auto propAt = [&plan](int x, int y) -> const colony::SiteProp* {
        for (const colony::SiteProp& p : plan.props) {
            if (!p.overhead && x >= p.cell.x && x < p.cell.x + p.sizeX && y >= p.cell.y && y < p.cell.y + p.sizeY) {
                return &p;
            }
        }
        return nullptr;
    };
    colony::SiteDressSight sight;
    const std::vector<uint8_t> sky = colony::siteOpenSky(plan);
    sight.roofed = [&](int x, int y) { return sky[static_cast<size_t>(y * plan.width + x)] == 0; };
    sight.cell = [&](int x, int y) {
        switch (plan.at(x, y)) {
            case colony::SiteCell::Wall: return colony::SiteDressCell::Wall;
            case colony::SiteCell::Door: return colony::SiteDressCell::Door;
            case colony::SiteCell::Floor: return propAt(x, y) != nullptr ? colony::SiteDressCell::Taken : colony::SiteDressCell::Floor;
            default: return colony::SiteDressCell::Outside;
        }
    };
    sight.thing = [&](int x, int y) {
        const colony::SiteProp* p = propAt(x, y);
        return p != nullptr ? p->def : std::string();
    };
    return colony::dressSite(defs, plan.kind, colony::CellRect{0, 0, plan.width, plan.height}, seed, sight);
}

void printJson(const colony::DefDatabase& defs, const colony::SitePlan& plan, unsigned long long seed) {
    std::printf("{\"kind\": \"%s\", \"seed\": %llu, \"width\": %d, \"height\": %d, \"wall\": \"%s\", \"wallStuff\": \"%s\", \"door\": \"%s\", \"doorStuff\": \"%s\",\n",
                plan.kind.c_str(), seed, plan.width, plan.height, plan.wall.c_str(), plan.wallStuff.c_str(), plan.door.c_str(), plan.doorStuff.c_str());
    std::printf("\"entrance\": [%d, %d], \"entranceSide\": %d,\n\"cells\": [", plan.entrance.x, plan.entrance.y, static_cast<int>(plan.entranceSide));
    for (int y = 0; y < plan.height; ++y) {
        std::printf("%s\"", y > 0 ? ", " : "");
        for (int x = 0; x < plan.width; ++x) {
            std::printf("%d", static_cast<int>(plan.at(x, y)));
        }
        std::printf("\"");
    }
    std::printf("],\n\"rooms\": [");
    for (size_t i = 0; i < plan.rooms.size(); ++i) {
        const colony::SiteRoom& r = plan.rooms[i];
        std::printf("%s{\"role\": \"%s\", \"rect\": [%d, %d, %d, %d], \"depth\": %d, \"inward\": %d}", i > 0 ? ", " : "", r.role.c_str(), r.rect.minX, r.rect.minY,
                    r.rect.sizeX, r.rect.sizeY, r.depth, static_cast<int>(r.inward));
    }
    std::printf("],\n\"sky\": [");
    const std::vector<uint8_t> sky = colony::siteOpenSky(plan);
    for (int y = 0; y < plan.height; ++y) {
        std::printf("%s\"", y > 0 ? ", " : "");
        for (int x = 0; x < plan.width; ++x) {
            std::printf("%d", static_cast<int>(sky[static_cast<size_t>(y * plan.width + x)]));
        }
        std::printf("\"");
    }
    std::printf("],\n\"props\": [");
    for (size_t i = 0; i < plan.props.size(); ++i) {
        const colony::SiteProp& p = plan.props[i];
        std::printf("%s{\"def\": \"%s\", \"at\": [%d, %d], \"size\": [%d, %d], \"rot\": %d, \"trap\": %d}", i > 0 ? ",\n" : "", p.def.c_str(), p.cell.x, p.cell.y, p.sizeX,
                    p.sizeY, static_cast<int>(p.rot), p.trap ? 1 : 0);
    }
    const auto cells = [](const char* name, const std::vector<colony::CellPos>& list) {
        std::printf("],\n\"%s\": [", name);
        for (size_t i = 0; i < list.size(); ++i) {
            std::printf("%s[%d, %d]", i > 0 ? ", " : "", list[i].x, list[i].y);
        }
    };
    cells("clues", plan.clues);
    cells("deep", plan.deep);
    std::printf("],\n\"loot\": [");
    for (size_t i = 0; i < plan.loot.size(); ++i) {
        std::printf("%s{\"table\": \"%s\", \"at\": [%d, %d]}", i > 0 ? ", " : "", plan.loot[i].table.c_str(), plan.loot[i].cell.x, plan.loot[i].cell.y);
    }
    std::printf("],\n\"dress\": [");
    bool first = true;
    for (const colony::SiteDressPiece& p : dressOf(defs, plan, seed)) {
        std::printf("%s[\"%s\", %.3f, %.3f, %.3f, %.1f, %.3f, %d]", first ? "" : ",\n", p.mesh.c_str(), static_cast<double>(p.x), static_cast<double>(p.y),
                    static_cast<double>(p.z), static_cast<double>(p.yaw), static_cast<double>(p.scale), p.overhead ? 1 : 0);
        first = false;
    }
    std::printf("]}\n");
}

}  // namespace

int main(int argc, char** argv) {
    if (argc < 3) {
        std::fprintf(stderr, "usage: siteplan <kind or all> <seed> [--json] [--count N]\n");
        return 2;
    }
    bool json = false;
    int count = 1;
    for (int i = 3; i < argc; ++i) {
        json = json || std::strcmp(argv[i], "--json") == 0;
        if (std::strcmp(argv[i], "--count") == 0 && i + 1 < argc) {
            count = std::atoi(argv[++i]);
        }
    }
    colony::DefDatabase defs;
    std::vector<std::string> errors;
    if (!colony::DefDatabase::loadDirectory(COLONY_DATA_DIR, defs, errors)) {
        std::fprintf(stderr, "%s\n", errors.empty() ? "no defs" : errors.front().c_str());
        return 2;
    }
    int bad = 0;
    int made = 0;
    for (const colony::DefId id : defs.idsOfKind("SiteKinds")) {
        const colony::Def& kind = defs.get(id);
        if (std::strcmp(argv[1], "all") != 0 && kind.defName() != argv[1]) {
            continue;
        }
        for (int i = 0; i < count; ++i) {
            const unsigned long long seed = std::strtoull(argv[2], nullptr, 10) + static_cast<unsigned long long>(i);
            const colony::SitePlan plan = colony::makeSitePlan(defs, kind, seed);
            std::string why;
            ++made;
            if (!colony::sitePlanSound(plan, why)) {
                std::fprintf(stderr, "%s %llu: %s\n", kind.defName().c_str(), seed, why.c_str());
                ++bad;
            } else if (json) {
                printJson(defs, plan, seed);
            } else if (count == 1) {
                printLetters(plan);
            }
        }
    }
    if (count > 1 && !json) {
        std::printf("%d plans, %d not sound\n", made, bad);
    }
    return bad > 0 || made == 0 ? 1 : 0;
}
