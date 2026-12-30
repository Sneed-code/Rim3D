// Plans the town of a faction (docs/design/faction-towns.md):
//   townplan ClanFierce 7                  letters on the console
//   townplan ClanFierce 7 --tier 2 --json  the plan and everything it is dressed with, for the preview pictures (tools/towns)
//   townplan Pantiles 6 --tier 3 --island rock.bin   the mountain that town hangs on, for the same pictures
//   townplan all 1 --count 200             only checks: exit 1 if one of them is not sound
#include "ColonySim/Defs.h"
#include "ColonySim/SkyMesh.h"
#include "ColonySim/SkyRocks.h"
#include "ColonySim/Things.h"
#include "ColonySim/TownDress.h"
#include "ColonySim/TownGen.h"
#include "ColonySim/TownRooms.h"
#include "ColonySim/Towns.h"

#include <algorithm>
#include <array>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#include <memory>
#include <string>
#include <vector>

#ifndef JSON_NOEXCEPTION
#define JSON_NOEXCEPTION
#endif
#include "nlohmann/json.hpp"

namespace {

using Json = nlohmann::json;

struct Ground {
    int size = 0;
    std::vector<std::string> cells;  // letters: # wall, + door, . inside, = town wall, _ lane, o square, ~ field
    std::vector<std::string> walls;  // the wall def in each cell
    char at(int x, int y) const { return x < 0 || y < 0 || x >= size || y >= size ? ' ' : cells[static_cast<size_t>(y)][static_cast<size_t>(x)]; }
};

// The plan as it stands once Sim::stampTown has built it.
Ground groundOf(const Json& j, const colony::TownDressPlan& plan, const std::string& style) {
    Ground g;
    g.size = j["size"][0].get<int>();
    g.cells.assign(static_cast<size_t>(g.size), std::string(static_cast<size_t>(g.size), ' '));
    g.walls.assign(static_cast<size_t>(g.size * g.size), std::string());
    const auto put = [&](int x, int y, char c, const std::string& wall = {}) {
        if (x >= 0 && y >= 0 && x < g.size && y < g.size) {
            g.cells[static_cast<size_t>(y)][static_cast<size_t>(x)] = c;
            g.walls[static_cast<size_t>(y * g.size + x)] = wall;
        }
    };
    for (const Json& z : j["zones"]) {
        const Json& r = z["rect"];
        for (int y = 0; z["kind"] == "field" && y < r[3].get<int>(); ++y) {
            for (int x = 0; x < r[2].get<int>(); ++x) put(r[0].get<int>() + x, r[1].get<int>() + y, '~');
        }
    }
    for (const Json& c : j["paths"]) put(c[0].get<int>(), c[1].get<int>(), '_');
    for (const Json& c : j["squareCells"]) put(c[0].get<int>(), c[1].get<int>(), 'o');
    if (const std::string def = j["wall"]["def"].get<std::string>(); plan.wall.sizeX > 0 && !def.empty()) {
        for (int y = 0; y < plan.wall.sizeY; ++y) {
            for (int x = 0; x < plan.wall.sizeX; ++x) {
                const int cx = plan.wall.minX + x, cy = plan.wall.minY + y;
                const bool edge = x == 0 || y == 0 || x == plan.wall.sizeX - 1 || y == plan.wall.sizeY - 1;
                if (edge && !plan.gate.contains(colony::CellPos{cx, cy, 0})) put(cx, cy, '=', def);
            }
        }
    }
    for (const colony::TownDressHouse& h : plan.houses) {
        const std::string wall = colony::townWallOf(style, h.kind, plan.seed, h.id, h.purpose);
        const bool open = Json::parse(style, nullptr, false)["purposes"].value(h.purpose, Json::object()).value("open", false);
        const colony::CellRect& r = h.rect;
        for (int y = 0; y < r.sizeY; ++y) {
            for (int x = 0; x < r.sizeX; ++x) {
                const bool edge = !open && (x == 0 || y == 0 || x == r.sizeX - 1 || y == r.sizeY - 1);
                put(r.minX + x, r.minY + y, edge ? '#' : '.', edge ? wall : std::string());
            }
        }
        int dx = r.minX + r.sizeX / 2, dy = r.minY + r.sizeY / 2;
        if (h.facing == 'S') dy = r.minY;
        if (h.facing == 'N') dy = r.minY + r.sizeY - 1;
        if (h.facing == 'W') dx = r.minX;
        if (h.facing == 'E') dx = r.minX + r.sizeX - 1;
        if (!open) put(dx, dy, '+');
    }
    return g;
}

// What stands in the houses. `missing`: how many beds found no room.
Json insideOf(const colony::DefDatabase& defs, const Json& j, const colony::TownBrain& brain, int& missing) {
    std::string why;
    const uint64_t seed = std::strtoull(j["seed"].get<std::string>().c_str(), nullptr, 10);
    const std::string style = j["style"].get<std::string>();
    const std::string look = colony::townStyleJson(defs, style);
    const std::string bed = Json::parse(look, nullptr, false).value("bed", "Bed");
    Json out = Json::array();
    for (const colony::TownSite& s : brain.specFromLayout(j.dump(), seed, why).sites) {
        const auto info = brain.rules().presets.find(s.preset);
        if (s.preset.empty() || s.kind == colony::TownSiteKind::Gate || (info != brain.rules().presets.end() && info->second.open)) continue;
        const char facing = s.facing.empty() ? 'S' : s.facing[0];
        colony::CellPos door{s.x + s.w / 2, s.y + s.h / 2, 0};
        if (facing == 'S') door.y = s.y;
        if (facing == 'N') door.y = s.y + s.h - 1;
        if (facing == 'W') door.x = s.x;
        if (facing == 'E') door.x = s.x + s.w - 1;
        const int beds = info != brain.rules().presets.end() ? info->second.beds : 0;
        int placed = 0;
        for (const colony::TownRoomPiece& p : colony::furnishTownRoom(defs, colony::TownRoomAsk{style, colony::townSiteKindName(s.kind), s.plot, seed, colony::CellRect{s.x, s.y, s.w, s.h, 0}, {door}, beds, colony::townPurposeOf(s.preset), colony::townStoreysOf(look, colony::townPurposeOf(s.preset))})) {
            placed += p.thing == bed ? 1 : 0;
            out.push_back({{"thing", p.thing}, {"at", {p.cell.x, p.cell.y}}, {"rot", static_cast<int>(p.rot)}, {"house", s.plot}, {"storey", p.cell.level}, {"stairs", p.stairs}});
        }
        missing += std::max(0, beds - placed);
    }
    return out;
}

// The island and the rocks round it over flat land: where its middle is, how many there are, then each one's points and triangles.
bool writeIsland(const colony::DefDatabase& defs, float radius, uint64_t seed, const char* path) {
    colony::SkyRockRules rules = colony::SkyRockRules::read(defs);
    colony::SkyRocks rocks;
    colony::SkyRocks::Tops tops;
    colony::SkyRockPlan plan;
    plan.townRadius = radius;
    rocks.build(rules, seed, 384, 384, [](int, int) { return 0.0f; }, tops, plan);
    const colony::SkyRock* island = rocks.townIsland();
    std::FILE* f = island != nullptr ? std::fopen(path, "wb") : nullptr;
    if (f == nullptr) return false;
    const float middle[3] = {island->x, island->y, rocks.topAt(island->x, island->y, 1.0e6f)};
    const int32_t count = static_cast<int32_t>(rocks.rocks().size());
    std::fwrite(middle, sizeof(float), 3, f);
    std::fwrite(&count, sizeof(count), 1, f);
    for (const colony::SkyRock& r : rocks.rocks()) {
        const colony::SkyMesh mesh = colony::skyRockMesh(rocks, r.id, &r == island ? 1.0f : std::max(0.4f, r.radiusM / 14.0f));
        const int32_t sizes[2] = {static_cast<int32_t>(mesh.position.size()), static_cast<int32_t>(mesh.index.size())};
        std::fwrite(sizes, sizeof(int32_t), 2, f);
        std::fwrite(mesh.position.data(), sizeof(float) * 3, mesh.position.size(), f);
        std::fwrite(mesh.index.data(), sizeof(uint32_t), mesh.index.size(), f);
    }
    std::fclose(f);
    return true;
}

}  // namespace

int main(int argc, char** argv) {
    if (argc < 3) {
        std::fprintf(stderr, "usage: townplan <style or all> <seed> [--tier N] [--json] [--count N]\n");
        return 2;
    }
    bool json = false;
    int count = 1;
    int tier = -1;
    const char* island = nullptr;
    for (int i = 3; i < argc; ++i) {
        json = json || std::strcmp(argv[i], "--json") == 0;
        if (std::strcmp(argv[i], "--count") == 0 && i + 1 < argc) count = std::atoi(argv[++i]);
        if (std::strcmp(argv[i], "--island") == 0 && i + 1 < argc) island = argv[++i];
        if (std::strcmp(argv[i], "--tier") == 0 && i + 1 < argc) tier = std::atoi(argv[++i]);
    }
    const auto defs = std::make_shared<colony::DefDatabase>();
    std::vector<std::string> errors;
    if (!colony::DefDatabase::loadDirectory(COLONY_DATA_DIR, *defs, errors)) {
        std::fprintf(stderr, "%s\n", errors.empty() ? "no defs" : errors.front().c_str());
        return 2;
    }
    const colony::TownBrain brain(defs);
    int bad = 0;
    int made = 0;
    for (const std::string& style : colony::townStyles(*defs)) {
        if (std::strcmp(argv[1], "all") != 0 && style != argv[1]) continue;
        for (int i = 0; i < count; ++i) {
            const uint64_t seed = std::strtoull(argv[2], nullptr, 10) + static_cast<uint64_t>(i);
            const int size = tier >= 0 ? tier : count > 1 ? i % std::max(1, colony::townTiers(*defs, style)) : colony::townTierFor(*defs, style, seed);
            const colony::TownPlan plan = colony::planTown(*defs, style, size, seed);
            ++made;
            if (island != nullptr) {
                if (plan.island > 0.0f && writeIsland(*defs, plan.island, seed, island)) continue;
                std::fprintf(stderr, "%s has no island to write\n", style.c_str());
                ++bad;
                continue;
            }
            std::string why;
            if (!colony::townPlanSound(*defs, plan, why)) {
                std::fprintf(stderr, "%s size %d seed %llu: %s\n", style.c_str(), size, static_cast<unsigned long long>(seed), why.c_str());
                ++bad;
                if (count > 1) continue;
            }
            Json j = Json::parse(plan.layout, nullptr, false);
            int missing = 0;
            j["inside"] = insideOf(*defs, j, brain, missing);
            if (missing > 0) {
                std::fprintf(stderr, "%s size %d seed %llu: %d beds found no room\n", style.c_str(), size, static_cast<unsigned long long>(seed), missing);
                ++bad;
            }
            if (count > 1) continue;
            const colony::TownSpec spec = brain.specFromLayout(plan.layout, seed, why);
            colony::TownDressPlan dress;
            dress.style = style;
            dress.seed = std::strtoull(j["seed"].get<std::string>().c_str(), nullptr, 10);
            const Json& wall = j["wall"];
            if (!wall["def"].get<std::string>().empty() || j.contains("island")) {
                dress.wall = colony::CellRect{wall["rect"][0].get<int>(), wall["rect"][1].get<int>(), wall["rect"][2].get<int>(), wall["rect"][3].get<int>(), 0};
            }
            for (const colony::TownSite& s : spec.sites) {
                const colony::CellRect r{s.x, s.y, s.w, s.h, 0};
                if (s.kind == colony::TownSiteKind::Landing) {
                    dress.landings.push_back(r);
                } else if (s.kind == colony::TownSiteKind::Gate) {
                    dress.gate = r;
                } else if (!s.preset.empty()) {
                    dress.houses.push_back(colony::TownDressHouse{s.plot, colony::townSiteKindName(s.kind), r, s.facing.empty() ? 'S' : s.facing[0], colony::townPurposeOf(s.preset)});
                }
            }
            const std::string look = colony::townStyleJson(*defs, style);
            const Ground g = groundOf(j, dress, look);
            colony::TownDressSight sight;
            sight.wall = [&](int x, int y) { return g.at(x, y) == '#' || g.at(x, y) == '='; };
            sight.door = [&](int x, int y) { return g.at(x, y) == '+'; };
            sight.roofed = [&](int x, int y) { return g.at(x, y) == '.' || g.at(x, y) == '#' || g.at(x, y) == '+'; };
            sight.ground = [&](int x, int y) {
                for (const Json& t : j["things"]) {
                    if (t["at"][0].get<int>() == x && t["at"][1].get<int>() == y) return colony::TownGround::None;
                }
                const char c = g.at(x, y);
                return c == '_' ? colony::TownGround::Lane : c == 'o' ? colony::TownGround::Square : c == ' ' ? colony::TownGround::Bare : colony::TownGround::None;
            };
            // The storeys above the first, as Sim::stampTown puts them up: floors but for the holes over the stairs, walls all round.
            std::map<std::array<int, 3>, int> stairs, floors, upper;
            for (const Json& t : j["inside"]) {
                if (!t["stairs"].get<bool>()) continue;
                const colony::Def* def = defs->find("Things", t["thing"].get<std::string>());
                const int rot = t["rot"].get<int>();
                const colony::CellRect r = colony::footprintRect(colony::CellPos{t["at"][0].get<int>(), t["at"][1].get<int>(), 0}, static_cast<int>(def->numberAt("size", 0, 1.0)),
                                                                 static_cast<int>(def->numberAt("size", 1, 1.0)), static_cast<colony::Rot4>(rot));
                for (int y = r.minY; y < r.minY + r.sizeY; ++y) {
                    for (int x = r.minX; x < r.minX + r.sizeX; ++x) stairs[{x, y, t["storey"].get<int>() + 1}] = 1 + rot;
                }
            }
            Json upstairs = Json::array();
            for (const colony::TownDressHouse& h : dress.houses) {
                for (int f = 1; f < colony::townStoreysOf(look, h.purpose); ++f) {
                    for (int y = h.rect.minY; y < h.rect.minY + h.rect.sizeY; ++y) {
                        for (int x = h.rect.minX; x < h.rect.minX + h.rect.sizeX; ++x) {
                            const bool edge = x == h.rect.minX || y == h.rect.minY || x == h.rect.minX + h.rect.sizeX - 1 || y == h.rect.minY + h.rect.sizeY - 1;
                            if (!edge && stairs.count({x, y, f}) != 0) continue;
                            (edge ? upper : floors)[{x, y, f}] = 1;
                            upstairs.push_back({edge ? colony::townWallOf(look, h.kind, dress.seed, h.id, h.purpose) : std::string(), x, y, f});
                        }
                    }
                }
            }
            sight.wallUp = [&](int x, int y, int f) { return upper.count({x, y, f}) != 0; };
            sight.floorUp = [&](int x, int y, int f) { return floors.count({x, y, f}) != 0; };
            sight.roofedUp = [&](int x, int y, int f) { return upper.count({x, y, f}) != 0 || floors.count({x, y, f}) != 0 || stairs.count({x, y, f}) != 0; };
            sight.stairsUp = [&](int x, int y, int f) {
                const auto it = stairs.find({x, y, f});
                return it != stairs.end() ? it->second : 0;
            };
            const std::vector<colony::SiteDressPiece> pieces = colony::dressTown(*defs, dress, sight);
            if (json) {
                Json list = Json::array();
                for (const colony::SiteDressPiece& p : pieces) list.push_back({p.mesh, p.x, p.y, p.z, p.yaw, p.scale, p.tall, p.storey, p.overhead});
                j["dress"] = std::move(list);
                j["ground"] = g.cells;
                j["upstairs"] = upstairs;
                Json doors = Json::array();
                for (const colony::TownDressHouse& h : dress.houses) {
                    const colony::CellRect& r = h.rect;
                    for (int y = r.minY; y < r.minY + r.sizeY; ++y) {
                        for (int x = r.minX; x < r.minX + r.sizeX; ++x) {
                            if (g.at(x, y) == '+') doors.push_back({colony::townDoorOf(look, h.kind, h.purpose), x, y, y > r.minY && y < r.minY + r.sizeY - 1});
                        }
                    }
                }
                j["doors"] = std::move(doors);
                j["walls"] = g.walls;
                std::printf("%s\n", j.dump().c_str());
            } else {
                Ground show = g;
                for (const Json& t : j["things"]) {
                    const std::string name = t["thing"].get<std::string>();
                    show.cells[t["at"][1].get<size_t>()][t["at"][0].get<size_t>()] = name[name.rfind("TW_", 0) == 0 ? 3 : 0];
                }
                for (const Json& t : j["inside"]) {
                    if (t["storey"].get<int>() != 0) continue;
                    const std::string name = t["thing"].get<std::string>();
                    show.cells[t["at"][1].get<size_t>()][t["at"][0].get<size_t>()] = name[name.rfind("TW_", 0) == 0 ? 3 : 0];
                }
                for (size_t y = show.cells.size(); y > 0; --y) std::printf("%s\n", show.cells[y - 1].c_str());
                std::printf("%zu houses, %zu pieces\n", dress.houses.size(), pieces.size());
            }
        }
    }
    if (count > 1) std::printf("%d plans, %d not sound\n", made, bad);
    return bad > 0 || made == 0 ? 1 : 0;
}
