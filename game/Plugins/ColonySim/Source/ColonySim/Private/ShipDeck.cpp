#include "ColonySim/ShipDeck.h"

#include "ColonySim/CityGround.h"
#include "ColonySim/Defs.h"
#include "ColonySim/Map.h"
#include "ColonySim/Regions.h"
#include "ColonySim/SiteGen.h"
#include "ColonySim/Solids.h"
#include "ColonySim/World.h"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <fstream>
#include <iterator>
#include <utility>

namespace colony {

namespace {

constexpr int kShipDeckMinMap = 64;
constexpr int kShipDeckMaxMap = 512;

// The plan's file; not an object when it can't be read.
nlohmann::json shipDeckRead(const DefDatabase& defs, const std::string& plan) {
    if (plan.empty() || defs.dataRoot().empty()) {
        return nlohmann::json();
    }
    std::ifstream in(defs.dataRoot() + "/ships/" + plan + ".json", std::ios::binary);
    if (!in) {
        return nlohmann::json();
    }
    const std::string text{std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
    return nlohmann::json::parse(text, nullptr, false);
}

const nlohmann::json& shipDeckList(const nlohmann::json& j, const char* key) {
    static const nlohmann::json none = nlohmann::json::array();
    const auto it = j.is_object() ? j.find(key) : j.end();
    return j.is_object() && it != j.end() && it->is_array() ? *it : none;
}

// The numbers of an array; empty unless it is `count` of them.
std::vector<float> shipDeckNumbers(const nlohmann::json& j, std::size_t count) {
    std::vector<float> out;
    if (!j.is_array() || j.size() != count) {
        return out;
    }
    for (const nlohmann::json& v : j) {
        if (!v.is_number()) {
            return {};
        }
        out.push_back(v.get<float>());
    }
    return out;
}

std::string shipDeckText(const nlohmann::json& j, const char* key) {
    const auto it = j.is_object() ? j.find(key) : j.end();
    return j.is_object() && it != j.end() && it->is_string() ? it->get<std::string>() : std::string();
}

bool shipDeckCell(const nlohmann::json& j, const Map& map, CellPos& out) {
    const std::vector<float> at = shipDeckNumbers(j, 2);
    if (at.empty()) {
        return false;
    }
    out = CellPos{static_cast<int>(std::floor(at[0])), static_cast<int>(std::floor(at[1])), 0};
    return map.inBounds(out);
}

// The whole cells more than half inside a rectangle x0, y0, x1, y1 in metres.
CellRect shipDeckCells(const std::vector<float>& r) {
    const int x0 = static_cast<int>(std::floor(r[0] + 0.5f));
    const int y0 = static_cast<int>(std::floor(r[1] + 0.5f));
    const int x1 = static_cast<int>(std::floor(r[2] + 0.499f));
    const int y1 = static_cast<int>(std::floor(r[3] + 0.499f));
    return CellRect{x0, y0, std::max(1, x1 - x0), std::max(1, y1 - y0), 0};
}

SolidPlate shipDeckBox(const std::vector<float>& b) {
    SolidPlate p;
    p.building = kShipSolids;
    p.corners = 4;
    p.minX = b[0];
    p.minY = b[1];
    p.maxX = b[2];
    p.maxY = b[3];
    p.zMax = b[4];
    p.x[0] = p.x[3] = b[0];
    p.x[1] = p.x[2] = b[2];
    p.y[0] = p.y[1] = b[1];
    p.y[2] = p.y[3] = b[3];
    return p;
}

}  // namespace

ShipDeckRules ShipDeckRules::read(const DefDatabase& defs, const char* which) {
    ShipDeckRules r;
    const Def* rules = defs.find("Rules", which);
    if (rules == nullptr) {
        return r;
    }
    r.plan = rules->text("plan");
    r.name = rules->text("name");
    r.kind = rules->text("kind");
    r.door = rules->text("door");
    r.points = std::max(0.0f, static_cast<float>(rules->number("points", r.points)));
    r.glow = std::clamp(static_cast<float>(rules->number("glow", r.glow)), 0.0f, 1.0f);
    return r;
}

int shipDeckTile(const World& world, const DefDatabase& defs) {
    if (ShipDeckRules::read(defs).plan.empty()) {
        return -1;
    }
    const int city = cityTile(world, defs);
    for (int dir = 0; city >= 0 && dir < 8; ++dir) {
        const int n = world.neighbour(city, dir);
        if (n >= 0 && world.tile(n).water && !world.canVisit(n)) {
            return n;
        }
    }
    return -1;
}

int starshipDeckTile(const World& world, const DefDatabase& defs) {
    if (ShipDeckRules::read(defs, kStarshipDeck).plan.empty()) {
        return -1;
    }
    const int other = shipDeckTile(world, defs);
    for (int i = world.tileCount() - 1; i >= 0; --i) {
        if (i != other && world.tile(i).water && !world.canVisit(i)) {
            return i;
        }
    }
    return -1;
}

const char* shipDeckAt(const World& world, const DefDatabase& defs, int tile) {
    if (tile < 0 || tile >= world.tileCount() || !world.tile(tile).water) {
        return nullptr;
    }
    if (tile == shipDeckTile(world, defs)) {
        return kImperialDeck;
    }
    return tile == starshipDeckTile(world, defs) ? kStarshipDeck : nullptr;
}

int shipDeckMapSize(const DefDatabase& defs, const char* which) {
    const nlohmann::json j = shipDeckRead(defs, ShipDeckRules::read(defs, which).plan);
    const auto it = j.is_object() ? j.find("size") : j.end();
    if (!j.is_object() || it == j.end() || !it->is_number_integer()) {
        return 0;
    }
    const int size = it->get<int>();
    return size >= kShipDeckMinMap && size <= kShipDeckMaxMap ? size : 0;
}

bool stampShipDeck(const DefDatabase& defs, Map& map, ShipDeck& out, std::string& error, const char* which) {
    const ShipDeckRules rules = ShipDeckRules::read(defs, which);
    const nlohmann::json plan = shipDeckRead(defs, rules.plan);
    out = ShipDeck{};
    out.rules = which;
    out.plan = rules.plan;
    out.name = rules.name;
    if (!plan.is_object() || shipDeckMapSize(defs, which) != map.width() || map.width() != map.height()) {
        error = "the ship's deck plan can't be read, or is for another map (data/ships)";
        return false;
    }
    const int w = map.width();
    const int h = map.height();

    // ---- What is deck; everything else is hull and sky, where nobody can be -------------------------------------------------
    std::vector<uint8_t> deck(static_cast<std::size_t>(w) * static_cast<std::size_t>(h), 0);
    for (const nlohmann::json& row : shipDeckList(plan, "floors")) {
        const std::vector<float> r = shipDeckNumbers(row, 4);
        if (r.empty() || r[0] < 1.0f || r[1] < 1.0f || r[2] > static_cast<float>(w - 1) || r[3] > static_cast<float>(h - 1)) {
            error = "the ship's deck plan has a floor off the map";
            return false;
        }
        // Only cells whose middle is deck: a strip outside the panes would lead round the walls.
        for (int y = static_cast<int>(std::floor(r[1] + 0.499f)); y < static_cast<int>(std::ceil(r[3] - 0.5f)); ++y) {
            for (int x = static_cast<int>(std::floor(r[0] + 0.499f)); x < static_cast<int>(std::ceil(r[2] - 0.5f)); ++x) {
                deck[static_cast<std::size_t>(y * w + x)] = 1;
            }
        }
    }
    const float ceiling = plan.contains("height") && plan["height"].is_number() ? plan["height"].get<float>() : 3.0f;
    const auto block = [&](CellPos c, float top) {
        if (map.walkable(c)) {
            map.setBuilding(c, kNoEntity, Passage::Blocked, static_cast<uint8_t>(std::clamp(top * 10.0f, 1.0f, 254.0f)));
            return true;
        }
        return false;
    };
    for (int y = 0; y < h; ++y) {
        for (int x = 0; x < w; ++x) {
            const CellPos c{x, y, 0};
            map.setTerrain(c, Terrain::RoughStone);  // nothing grows on it
            if (deck[static_cast<std::size_t>(y * w + x)] == 0) {
                block(c, ceiling);
            }
        }
    }

    // How high the deck lies, for a ship with stairs: along y, each row from y to y with its height at both ends. Heights are the cells' corners.
    for (const nlohmann::json& row : shipDeckList(plan, "heights")) {
        const std::vector<float> r = shipDeckNumbers(row, 4);
        if (r.empty() || r[1] <= r[0]) {
            error = "the ship's deck plan has a height that is none";
            return false;
        }
        for (int y = std::max(0, static_cast<int>(std::ceil(r[0]))); y < h && static_cast<float>(y) <= r[1]; ++y) {
            const float up = r[2] + (r[3] - r[2]) * (static_cast<float>(y) - r[0]) / (r[1] - r[0]);
            for (int x = 0; x < w; ++x) {
                map.setGroundHeight(CellPos{x, y, 0}, up);
            }
        }
    }

    // ---- What one uses like the same thing in a base: its cells stay open here, the thing itself takes them -----------------------
    std::vector<uint8_t> used(deck.size(), 0);
    for (const nlohmann::json& row : shipDeckList(plan, "furniture")) {
        ShipDeckThing thing;
        thing.def = shipDeckText(row, "def");
        const std::string face = shipDeckText(row, "face");
        thing.face = face == "East" ? Rot4::East : face == "South" ? Rot4::South : face == "West" ? Rot4::West : Rot4::North;
        const Def* def = defs.find("Things", thing.def.c_str());
        if (def == nullptr || !row.contains("cell") || !shipDeckCell(row["cell"], map, thing.cell)) {
            error = "the ship's deck plan has furniture that is none: " + thing.def;
            return false;
        }
        const CellRect r = footprintRect(thing.cell, std::max(1, static_cast<int>(def->numberAt("size", 0, 1.0))),
                                         std::max(1, static_cast<int>(def->numberAt("size", 1, 1.0))), thing.face);
        for (int y = r.minY; y < r.minY + r.sizeY; ++y) {
            for (int x = r.minX; x < r.minX + r.sizeX; ++x) {
                const CellPos c{x, y, 0};
                if (!map.inBounds(c) || !map.walkable(c) || used[static_cast<std::size_t>(y * w + x)] != 0) {
                    error = "no room aboard for the " + def->label();
                    return false;
                }
                used[static_cast<std::size_t>(y * w + x)] = 1;
            }
        }
        out.furniture.push_back(std::move(thing));
    }

    // ---- Walls and furniture, as measured from the models ---------------------------------------------------------------------
    std::vector<SolidPlate> plates;
    for (const nlohmann::json& row : shipDeckList(plan, "solids")) {
        const std::vector<float> b = shipDeckNumbers(row, 5);
        if (b.empty() || b[2] <= b[0] || b[3] <= b[1] || b[0] < 0.0f || b[1] < 0.0f || b[2] > static_cast<float>(w) || b[3] > static_cast<float>(h)) {
            error = "the ship's deck plan has a shape that is none";
            return false;
        }
        plates.push_back(shipDeckBox(b));
        plates.back().piece = static_cast<uint16_t>(plates.size() & 0xFFFFu);
    }
    out.shapes = static_cast<int>(plates.size());
    for (int round = 0; round < 6; ++round) {  // blocking a cell takes room from its neighbours, so look again until nothing changes
        map.solids().set(kShipSolids, plates, map);
        bool changed = false;
        for (int y = 0; y < h; ++y) {
            for (int x = 0; x < w; ++x) {
                const CellPos c{x, y, 0};
                if (!map.walkable(c) || used[static_cast<std::size_t>(y * w + x)] != 0 || map.solids().cellState(c) != SolidCell::Full) {
                    continue;
                }
                float top = 0.0f;
                for (const int index : map.solids().platesInCell(c)) {
                    top = std::max(top, map.solids().plate(index).zMax);
                }
                changed = block(c, top) || changed;
            }
        }
        if (!changed) {
            break;
        }
    }

    // ---- Where one comes aboard; what can't be reached from there is no floor ---------------------------------------------------
    if (!plan.contains("arrival") || !shipDeckCell(plan["arrival"], map, out.arrival) || !map.walkable(out.arrival)) {
        error = "nobody can come aboard: the arrival spot isn't open deck";
        return false;
    }
    Regions& regions = map.regions();
    std::vector<CellPos> shut;
    for (int y = 0; y < h; ++y) {
        for (int x = 0; x < w; ++x) {
            const CellPos c{x, y, 0};
            if (map.walkable(c)) {
                ++out.openCells;
                if (used[static_cast<std::size_t>(y * w + x)] == 0 && !regions.canReach(out.arrival, c)) {
                    shut.push_back(c);
                }
            }
        }
    }
    for (const CellPos& c : shut) {
        block(c, ceiling);
        --out.openCells;
    }

    // ---- Doors, rooms, posts and loot ---------------------------------------------------------------------------------------------
    for (const nlohmann::json& row : shipDeckList(plan, "doors")) {
        ShipDeckDoor door;
        if (!row.is_object() || !row.contains("cell") || !shipDeckCell(row["cell"], map, door.cell) || !map.walkable(door.cell)) {
            error = "the ship's deck plan has a door in a wall";
            return false;
        }
        door.alongX = shipDeckText(row, "along") != "y";
        out.doors.push_back(door);
    }
    struct Post {
        int depth;
        CellPos cell;
    };
    std::vector<Post> posts;
    for (const nlohmann::json& row : shipDeckList(plan, "rooms")) {
        const std::vector<float> r = row.is_object() && row.contains("rect") ? shipDeckNumbers(row["rect"], 4) : std::vector<float>();
        if (r.empty()) {
            error = "the ship's deck plan has a room without a floor";
            return false;
        }
        ShipDeckRoom room;
        room.name = shipDeckText(row, "name");
        room.role = shipDeckText(row, "role");
        room.rect = shipDeckCells(r);
        room.depth = row.contains("depth") && row["depth"].is_number_integer() ? row["depth"].get<int>() : 0;
        for (const nlohmann::json& p : shipDeckList(row, "posts")) {
            CellPos c;
            if (!shipDeckCell(p, map, c) || !map.walkable(c)) {
                error = "a guard's post in the " + room.name + " isn't open deck";
                return false;
            }
            posts.push_back(Post{room.depth, c});
        }
        for (const nlohmann::json& l : shipDeckList(row, "loot")) {
            ShipDeckLoot spot;
            spot.table = shipDeckText(l, "table");
            if (!l.is_object() || !l.contains("at") || !shipDeckCell(l["at"], map, spot.cell) || !map.walkable(spot.cell)) {
                error = "a place for loot in the " + room.name + " isn't open deck";
                return false;
            }
            out.loot.push_back(std::move(spot));
        }
        out.rooms.push_back(std::move(room));
    }
    if (out.rooms.empty() || (posts.empty() && !rules.kind.empty())) {
        error = "the ship's deck plan has no rooms";
        return false;
    }
    std::stable_sort(out.rooms.begin(), out.rooms.end(), [](const ShipDeckRoom& a, const ShipDeckRoom& b) { return a.depth < b.depth; });
    std::stable_sort(posts.begin(), posts.end(), [](const Post& a, const Post& b) { return a.depth < b.depth; });
    for (const Post& p : posts) {
        out.posts.push_back(p.cell);
    }
    return true;
}

SitePlan shipDeckSite(const ShipDeck& deck, const Map& map) {
    SitePlan plan;
    plan.width = map.width();
    plan.height = map.height();
    plan.entrance = deck.arrival;
    plan.ringOpen = false;
    for (const ShipDeckRoom& r : deck.rooms) {
        SiteRoom room;
        room.rect = r.rect;
        room.role = r.role;
        room.depth = r.depth;
        plan.rooms.push_back(std::move(room));
    }
    for (const ShipDeckLoot& l : deck.loot) {
        plan.loot.push_back(SiteLootSpot{l.table, l.cell});
    }
    plan.posts = deck.posts;
    // A free cell of the deepest room: the middle-most that is walkable.
    const CellRect& last = deck.rooms.back().rect;
    CellPos best = deck.posts.back();
    int nearest = 1 << 30;
    for (int y = last.minY; y < last.minY + last.sizeY; ++y) {
        for (int x = last.minX; x < last.minX + last.sizeX; ++x) {
            const CellPos c{x, y, 0};
            const int d = std::abs(2 * (x - last.minX) - last.sizeX) + std::abs(2 * (y - last.minY) - last.sizeY);
            if (d < nearest && map.walkable(c)) {
                nearest = d;
                best = c;
            }
        }
    }
    plan.deep.push_back(best);
    return plan;
}

}  // namespace colony
