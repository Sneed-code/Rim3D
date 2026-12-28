#include "ColonySim/ShipDeck.h"

#include "ColonySim/CityGround.h"
#include "ColonySim/Defs.h"
#include "ColonySim/Map.h"
#include "ColonySim/Regions.h"
#include "ColonySim/SiteGen.h"
#include "ColonySim/Solids.h"
#include "ColonySim/TempleGen.h"
#include "ColonySim/World.h"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <fstream>
#include <initializer_list>
#include <iterator>
#include <utility>

namespace colony {

namespace {

constexpr int kShipDeckMinMap = 64;
constexpr int kShipDeckMaxMap = 512;

// The plan's file; not an object when it can't be read.
std::string shipDeckFile(const DefDatabase& defs, const std::string& plan) {
    if (plan.empty() || defs.dataRoot().empty()) {
        return std::string();
    }
    std::ifstream in(defs.dataRoot() + "/ships/" + plan + ".json", std::ios::binary);
    if (!in) {
        return std::string();
    }
    return std::string{std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
}

nlohmann::json shipDeckRead(const DefDatabase& defs, const char* which, uint64_t worldSeed) {
    const std::string text = shipDeckPlanText(defs, which, worldSeed);
    return text.empty() ? nlohmann::json() : nlohmann::json::parse(text, nullptr, false);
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

Rot4 shipDeckFace(const nlohmann::json& row) {
    const std::string face = shipDeckText(row, "face");
    return face == "East" ? Rot4::East : face == "South" ? Rot4::South : face == "West" ? Rot4::West : Rot4::North;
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

// A solid with flat sides, its corners against the clock.
SolidPlate shipDeckShape(const std::vector<float>& xy, float top) {
    SolidPlate p;
    p.building = kShipSolids;
    const std::size_t n = std::min(xy.size() / 2, std::size(p.x));
    p.corners = static_cast<decltype(p.corners)>(n);
    p.minX = p.maxX = xy[0];
    p.minY = p.maxY = xy[1];
    for (std::size_t i = 0; i < n; ++i) {
        p.x[i] = xy[2 * i];
        p.y[i] = xy[2 * i + 1];
        p.minX = std::min(p.minX, p.x[i]);
        p.maxX = std::max(p.maxX, p.x[i]);
        p.minY = std::min(p.minY, p.y[i]);
        p.maxY = std::max(p.maxY, p.y[i]);
    }
    p.zMax = top;
    return p;
}

// Open water nobody can visit, from the far end of the world, that isn't one of `taken`.
int shipDeckWater(const World& world, std::initializer_list<int> taken) {
    for (int i = world.tileCount() - 1; i >= 0; --i) {
        if (std::find(taken.begin(), taken.end(), i) == taken.end() && world.tile(i).water && !world.canVisit(i)) {
            return i;
        }
    }
    return -1;
}

}  // namespace

std::string shipDeckPlanText(const DefDatabase& defs, const char* which, uint64_t worldSeed) {
    const std::string plan = ShipDeckRules::read(defs, which).plan;
    return plan == kDrawnTemple ? templePlanText(worldSeed) : shipDeckFile(defs, plan);
}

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
    r.trap = rules->text("trap");
    for (std::size_t i = 0; i < rules->count("kinds"); ++i) {
        r.kinds.push_back(rules->textAt("kinds", i));
    }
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
    return shipDeckWater(world, {shipDeckTile(world, defs)});
}

int templeDeckTile(const World& world, const DefDatabase& defs) {
    if (ShipDeckRules::read(defs, kTempleDeck).plan.empty()) {
        return -1;
    }
    return shipDeckWater(world, {shipDeckTile(world, defs), starshipDeckTile(world, defs)});
}

const char* shipDeckAt(const World& world, const DefDatabase& defs, int tile) {
    if (tile < 0 || tile >= world.tileCount() || !world.tile(tile).water) {
        return nullptr;
    }
    if (tile == shipDeckTile(world, defs)) {
        return kImperialDeck;
    }
    if (tile == starshipDeckTile(world, defs)) {
        return kStarshipDeck;
    }
    return tile == templeDeckTile(world, defs) ? kTempleDeck : nullptr;
}

int shipDeckMapSize(const DefDatabase& defs, const char* which) {
    if (ShipDeckRules::read(defs, which).plan == kDrawnTemple) {
        return kTempleMapSize;
    }
    const nlohmann::json j = shipDeckRead(defs, which, 0);
    const auto it = j.is_object() ? j.find("size") : j.end();
    if (!j.is_object() || it == j.end() || !it->is_number_integer()) {
        return 0;
    }
    const int size = it->get<int>();
    return size >= kShipDeckMinMap && size <= kShipDeckMaxMap ? size : 0;
}

bool stampShipDeck(const DefDatabase& defs, Map& map, ShipDeck& out, std::string& error, const char* which, uint64_t worldSeed) {
    const ShipDeckRules rules = ShipDeckRules::read(defs, which);
    const nlohmann::json plan = shipDeckRead(defs, which, worldSeed);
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
        // Or one rectangle: x0, y0, x1, y1, its height at both ends, and whether it climbs along x (1) or y (0).
        if (const std::vector<float> f = shipDeckNumbers(row, 7); !f.empty()) {
            const bool alongX = f[6] > 0.5f;
            const float from = alongX ? f[0] : f[1];
            const float to = alongX ? f[2] : f[3];
            if (f[2] <= f[0] || f[3] <= f[1]) {
                error = "the ship's deck plan has a height that is none";
                return false;
            }
            for (int y = std::max(0, static_cast<int>(std::ceil(f[1]))); y < h && static_cast<float>(y) <= f[3]; ++y) {
                for (int x = std::max(0, static_cast<int>(std::ceil(f[0]))); x < w && static_cast<float>(x) <= f[2]; ++x) {
                    const float t = (static_cast<float>(alongX ? x : y) - from) / (to - from);
                    map.setGroundHeight(CellPos{x, y, 0}, f[4] + (f[5] - f[4]) * t);
                }
            }
            continue;
        }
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
        thing.face = shipDeckFace(row);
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
    }
    for (const nlohmann::json& row : shipDeckList(plan, "rounds")) {  // columns and bowls: middle, radius, top
        const std::vector<float> c = shipDeckNumbers(row, 4);
        if (c.empty() || c[2] <= 0.0f || c[0] < c[2] || c[1] < c[2] || c[0] + c[2] > static_cast<float>(w) || c[1] + c[2] > static_cast<float>(h)) {
            error = "the ship's deck plan has a column that is none";
            return false;
        }
        std::vector<float> xy;
        const int corners = static_cast<int>(std::size(SolidPlate{}.x));
        for (int i = 0; i < corners; ++i) {
            const float a = (static_cast<float>(i) + 0.5f) * 6.2831853f / static_cast<float>(corners);
            xy.push_back(c[0] + c[2] * std::cos(a));
            xy.push_back(c[1] + c[2] * std::sin(a));
        }
        plates.push_back(shipDeckShape(xy, c[3]));
    }
    for (const nlohmann::json& row : shipDeckList(plan, "walls")) {  // walls that stand askew: four corners
        const std::vector<float> q = row.is_object() && row.contains("quad") ? shipDeckNumbers(row["quad"], 8) : std::vector<float>();
        if (q.empty() || std::any_of(q.begin(), q.end(), [&](float v) { return v < 0.0f || v > static_cast<float>(w); })) {
            error = "the ship's deck plan has a wall that is none";
            return false;
        }
        float area = 0.0f;
        for (std::size_t i = 0; i < 4; ++i) {
            const std::size_t k = (i + 1) % 4;
            area += q[2 * i] * q[2 * k + 1] - q[2 * k] * q[2 * i + 1];
        }
        const std::vector<float> turned{q[0], q[1], q[6], q[7], q[4], q[5], q[2], q[3]};
        plates.push_back(shipDeckShape(area > 0.0f ? q : turned, row.contains("top") && row["top"].is_number() ? row["top"].get<float>() : ceiling));
    }
    for (std::size_t i = 0; i < plates.size(); ++i) {
        plates[i].piece = static_cast<uint16_t>((i + 1) & 0xFFFFu);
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
        room.tier = row.contains("tier") && row["tier"].is_number_integer() ? row["tier"].get<int>() : 0;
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
    if (out.rooms.empty() || (posts.empty() && (!rules.kind.empty() || !rules.kinds.empty()))) {
        error = "the ship's deck plan has no rooms";
        return false;
    }
    std::stable_sort(out.rooms.begin(), out.rooms.end(), [](const ShipDeckRoom& a, const ShipDeckRoom& b) { return a.depth < b.depth; });
    std::stable_sort(posts.begin(), posts.end(), [](const Post& a, const Post& b) { return a.depth < b.depth; });
    for (const Post& p : posts) {
        out.posts.push_back(p.cell);
    }

    // ---- Gates, things to use, traps and records ----------------------------------------------------------------------------------
    for (const nlohmann::json& row : shipDeckList(plan, "gates")) {
        ShipDeckGate gate;
        gate.id = shipDeckText(row, "id");
        gate.def = shipDeckText(row, "thing");
        const Def* def = defs.find("Things", gate.def);
        const std::vector<float> at = row.is_object() && row.contains("at") ? shipDeckNumbers(row["at"], 2) : std::vector<float>();
        if (def == nullptr || at.empty()) {
            error = "the ship's deck plan has a gate that is none: " + gate.id;
            return false;
        }
        const int wide = std::max(1, static_cast<int>(def->numberAt("size", 0, 1.0)));
        const int thick = std::max(1, static_cast<int>(def->numberAt("size", 1, 1.0)));
        const bool alongX = shipDeckText(row, "along") != "y";
        gate.face = row.contains("face") ? shipDeckFace(row) : alongX ? Rot4::North : Rot4::East;  // where its front looks
        const float sx = static_cast<float>(alongX ? wide : thick);
        const float sy = static_cast<float>(alongX ? thick : wide);
        const CellPos low{static_cast<int>(std::floor(at[0] - sx * 0.5f + 0.01f)), static_cast<int>(std::floor(at[1] - sy * 0.5f + 0.01f)), 0};
        for (int y = low.y; y < low.y + static_cast<int>(sy); ++y) {
            for (int x = low.x; x < low.x + static_cast<int>(sx); ++x) {
                if (!map.inBounds(CellPos{x, y, 0}) || !map.walkable(CellPos{x, y, 0})) {
                    error = "the gate '" + gate.id + "' stands in a wall";
                    return false;
                }
            }
        }
        gate.cell = low;
        for (const nlohmann::json& key : shipDeckList(row, "keys")) {
            if (key.is_string()) {
                gate.keys.push_back(key.get<std::string>());
            }
        }
        gate.guardian = row.contains("guardian") && row["guardian"].is_boolean() && row["guardian"].get<bool>();
        out.gates.push_back(std::move(gate));
    }
    for (const nlohmann::json& row : shipDeckList(plan, "uses")) {
        ShipDeckUse use;
        use.id = shipDeckText(row, "id");
        use.def = shipDeckText(row, "thing");
        use.face = shipDeckFace(row);
        const Def* def = defs.find("Things", use.def);
        if (def == nullptr || !row.contains("cell") || !shipDeckCell(row["cell"], map, use.cell)) {
            error = "the ship's deck plan has nothing to use at " + use.id;
            return false;
        }
        const CellRect r = footprintRect(use.cell, std::max(1, static_cast<int>(def->numberAt("size", 0, 1.0))),
                                         std::max(1, static_cast<int>(def->numberAt("size", 1, 1.0))), use.face);
        for (int y = r.minY; y < r.minY + r.sizeY; ++y) {
            for (int x = r.minX; x < r.minX + r.sizeX; ++x) {
                if (!map.inBounds(CellPos{x, y, 0}) || !map.walkable(CellPos{x, y, 0})) {
                    error = "no room for '" + use.id + "'";
                    return false;
                }
            }
        }
        out.uses.push_back(std::move(use));
    }
    for (const auto& [key, into] : {std::pair{"traps", &out.traps}, std::pair{"clues", &out.clues}}) {
        for (const nlohmann::json& row : shipDeckList(plan, key)) {
            CellPos c;
            if (!shipDeckCell(row, map, c) || !map.walkable(c)) {
                error = std::string("the ship's deck plan has one of its ") + key + " in a wall";
                return false;
            }
            into->push_back(c);
        }
    }
    return true;
}

SitePlan shipDeckSite(const ShipDeck& deck, const Map& map, int tier) {
    SitePlan plan;
    plan.width = map.width();
    plan.height = map.height();
    plan.entrance = deck.arrival;
    plan.ringOpen = false;
    const auto inside = [](const CellRect& r, CellPos c) { return c.x >= r.minX && c.y >= r.minY && c.x < r.minX + r.sizeX && c.y < r.minY + r.sizeY; };
    // A spot in the thickness of a wall or in a passage belongs to nobody's tier but the first.
    const auto ours = [&](CellPos c) {
        if (tier < 0) {
            return true;
        }
        for (const ShipDeckRoom& r : deck.rooms) {
            if (inside(r.rect, c)) {
                return r.tier == tier;
            }
        }
        return tier == 0;
    };
    for (const ShipDeckRoom& r : deck.rooms) {
        if (tier >= 0 && r.tier != tier) {
            continue;
        }
        SiteRoom room;
        room.rect = r.rect;
        room.role = r.role;
        room.depth = r.depth;
        plan.rooms.push_back(std::move(room));
    }
    for (const ShipDeckLoot& l : deck.loot) {
        if (ours(l.cell)) {
            plan.loot.push_back(SiteLootSpot{l.table, l.cell});
        }
    }
    std::copy_if(deck.posts.begin(), deck.posts.end(), std::back_inserter(plan.posts), ours);
    std::copy_if(deck.clues.begin(), deck.clues.end(), std::back_inserter(plan.clues), ours);
    if (plan.rooms.empty()) {
        return plan;
    }
    // A free cell of the deepest room: the middle-most that is walkable.
    const CellRect& last = plan.rooms.back().rect;
    CellPos best = plan.posts.empty() ? deck.arrival : plan.posts.back();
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
