#include "ColonySim/Highway.h"

#include "ColonySim/Defs.h"
#include "ColonySim/Floors.h"
#include "ColonySim/Map.h"
#include "ColonySim/Plants.h"
#include "ColonySim/Roads.h"
#include "ColonySim/Things.h"
#include "ColonySim/World.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <limits>

namespace colony {

namespace {

constexpr float kHighwayReach = 42.0f;     // metres from the middle its banks may go
constexpr int kHighwayMinMap = 256;        // as the other roads
constexpr float kHighwayPointM = 18.0f;    // the road is handed on as a point every so many metres: Roads draws the curve through them

bool highwayWater(const Map& map, CellPos c) {
    const Terrain t = map.terrain(c);
    return t == Terrain::Water || t == Terrain::ShallowWater;
}

// How far apart two sides of a tile lie, in eighths of a turn: 4 straight across.
int highwayApart(int a, int b) {
    const int d = std::abs(a - b) % 8;
    return std::min(d, 8 - d);
}

struct HighwayNear {
    float d = std::numeric_limits<float>::max();  // metres to the middle of the nearest line
    float z = 0.0f;                               // its height there
};

// For every point (x + offset, y + offset) of the map within reach of a line.
void highwayNearest(int w, int h, const HighwayLayout& layout, float offset, std::vector<HighwayNear>& out) {
    out.assign(static_cast<size_t>(w) * static_cast<size_t>(h), HighwayNear{});
    for (const RailRoute& r : layout.lines) {
        for (size_t i = 0; i + 1 < r.x.size(); ++i) {
            const float ax = r.x[i];
            const float ay = r.y[i];
            const float bx = r.x[i + 1] - ax;
            const float by = r.y[i + 1] - ay;
            const float len = std::max(1.0e-6f, bx * bx + by * by);
            const int x0 = std::max(0, static_cast<int>(ax - kHighwayReach));
            const int x1 = std::min(w - 1, static_cast<int>(ax + kHighwayReach));
            const int y0 = std::max(0, static_cast<int>(ay - kHighwayReach));
            const int y1 = std::min(h - 1, static_cast<int>(ay + kHighwayReach));
            for (int y = y0; y <= y1; ++y) {
                for (int x = x0; x <= x1; ++x) {
                    const float px = static_cast<float>(x) + offset - ax;
                    const float py = static_cast<float>(y) + offset - ay;
                    const float t = std::clamp((px * bx + py * by) / len, 0.0f, 1.0f);
                    const float dx = px - bx * t;
                    const float dy = py - by * t;
                    const float d = std::sqrt(dx * dx + dy * dy);
                    HighwayNear& n = out[static_cast<size_t>(y) * static_cast<size_t>(w) + static_cast<size_t>(x)];
                    if (d < n.d) {
                        n.d = d;
                        n.z = r.z[i] + (r.z[i + 1] - r.z[i]) * t;
                    }
                }
            }
        }
    }
}

}  // namespace

HighwayRules HighwayRules::read(const DefDatabase& defs) {
    HighwayRules r;
    const Def* d = defs.find("Rules", "HighwayRules");
    if (d == nullptr) {
        return r;
    }
    const auto num = [d](const char* key, float& value, float lo, float hi) { value = std::clamp(static_cast<float>(d->number(key, value)), lo, hi); };
    num("widthM", r.widthM, 4.0f, 24.0f);
    num("curveM", r.curveM, 40.0f, 400.0f);
    num("grade", r.grade, 0.01f, 0.12f);
    num("steepGrade", r.steepGrade, 0.01f, 0.15f);
    r.steepGrade = std::max(r.steepGrade, r.grade);
    num("shoulderM", r.shoulderM, 0.5f, 8.0f);
    num("clearM", r.clearM, 1.0f, 12.0f);
    num("bridgeLiftM", r.bridgeLiftM, 0.3f, 4.0f);
    num("bankRun", r.bankRun, 1.0f, 6.0f);
    num("townGapM", r.townGapM, 4.0f, 60.0f);
    r.mapSize = std::clamp(static_cast<int>(d->integer("mapSize", r.mapSize)), 256, 1024);
    return r;
}

RailRules HighwayRules::asLine() const {
    RailRules line;
    line.curveM = curveM;
    line.grade = grade;
    line.steepGrade = steepGrade;
    line.bedHalfM = widthM * 0.5f;
    line.clearHalfM = widthM * 0.5f + clearM;
    line.bridgeLiftM = bridgeLiftM;
    line.fieldM = 2.0f * (widthM * 0.5f + townGapM);
    return line;
}

HighwayLayout planHighway(const Map& map, const WorldSite& site, const HighwayRules& rules, int townSize, const RailLayout* rail,
                          const std::function<float(float, float)>& edgeZ) {
    HighwayLayout out;
    std::vector<int> sides;
    for (int d = 0; d < 8; ++d) {
        if (site.roadEdges[static_cast<size_t>(d)] == RoadKind::Highway) {
            sides.push_back(d);
        }
    }
    if (sides.empty() || std::min(map.width(), map.height()) < kHighwayMinMap) {
        return out;
    }
    const RailRules line = rules.asLine();
    // The two sides furthest from each other are the road that runs through.
    size_t a = 0;
    size_t b = 0;
    for (size_t i = 0; i < sides.size(); ++i) {
        for (size_t k = i + 1; k < sides.size(); ++k) {
            if (a == b || highwayApart(sides[i], sides[k]) > highwayApart(sides[a], sides[b])) {
                a = i;
                b = k;
            }
        }
    }
    const auto cross = [&](int side) {
        const float at = site.roadCross[static_cast<size_t>(side)];
        return at > 0.0f ? at : 0.5f;
    };
    // The town: where the railway left room for it, or the middle of the map if the road can go round it, or to a side.
    std::vector<CellPos> rooms;
    const bool station = rail != nullptr && rail->town.x >= 0;
    if (station) {
        rooms.push_back(rail->town);
        townSize = rail->townSize;
    }
    if (townSize > 0) {
        const auto overRails = [&](int x0, int y0) {
            for (int y = y0; y < y0 + townSize; y += 3) {
                for (int x = x0; x < x0 + townSize; x += 3) {
                    if (map.onRailBed(CellPos{x, y, 0})) {
                        return true;
                    }
                }
            }
            return false;
        };
        const int edge = 8;
        const int farX = map.width() - townSize - edge;
        const int farY = map.height() - townSize - edge;
        if (farX >= edge && farY >= edge) {
            for (const int y : {(edge + farY) / 2, edge, farY}) {
                for (const int x : {(edge + farX) / 2, edge, farX}) {
                    if (!overRails(x, y)) {
                        rooms.push_back(CellPos{x, y, 0});
                    }
                }
            }
        }
    }
    if (rooms.empty()) {
        rooms.push_back(CellPos{-1, -1, 0});
        townSize = 0;
    }
    // The other sides' roads, to the one that runs through.
    const auto spursTo = [&](const RailRoute& through, CellPos room, int roomSize, std::vector<RailRoute>& spurs) {
        spurs.clear();
        for (size_t i = 0; i < sides.size(); ++i) {
            RailRoute spur;
            if (i == a || i == b) {
                continue;
            }
            if (railLineTo(map, line, sides[i], cross(sides[i]), room, roomSize, &through, spur, edgeZ)) {
                spurs.push_back(std::move(spur));
            }
        }
        return spurs.size() + 2 == sides.size();
    };
    RailRoute first;
    std::vector<RailRoute> spurs;
    if (a != b) {
        int64_t best = std::numeric_limits<int64_t>::max();
        for (size_t k = 0; k < rooms.size(); ++k) {
            const CellPos room = rooms[k];
            RailRoute way;
            std::vector<RailRoute> more;
            int64_t cost = 0;
            if (!railLineAcross(map, line, sides[a], cross(sides[a]), sides[b], cross(sides[b]), room, townSize, townSize == 0, way, cost, edgeZ) ||
                !spursTo(way, room, townSize, more)) {
                continue;
            }
            for (int y = room.y; y < room.y + townSize; y += 4) {
                for (int x = room.x; x < room.x + townSize; x += 4) {
                    const CellPos c{x, y, 0};
                    cost += !map.groundWalkable(c) || highwayWater(map, c) ? 30 : 0;
                }
            }
            if (cost < best) {
                best = cost;
                first = std::move(way);
                spurs = std::move(more);
                out.town = room;
            }
            if (station && k == 0) {
                break;  // by the station, as the railway planned it
            }
        }
        if (first.x.empty()) {  // no room for a town beside it: the road goes, the town finds its own place
            int64_t cost = 0;
            if (!railLineAcross(map, line, sides[a], cross(sides[a]), sides[b], cross(sides[b]), CellPos{-1, -1, 0}, 0, true, first, cost, edgeZ)) {
                return out;
            }
            spursTo(first, CellPos{-1, -1, 0}, 0, spurs);
        }
    } else {
        // It ends here: at the town's edge, or in the middle of the map.
        out.town = rooms.front();
        if (!railLineTo(map, line, sides.front(), cross(sides.front()), out.town, townSize, nullptr, first, edgeZ)) {
            out.town = CellPos{-1, -1, 0};
            return out;
        }
        std::reverse(first.x.begin(), first.x.end());  // from the town outwards, as the railway's
        std::reverse(first.y.begin(), first.y.end());
        std::reverse(first.z.begin(), first.z.end());
        std::reverse(first.deck.begin(), first.deck.end());
        first.from = -1;
        first.to = sides.front();
    }
    out.townSize = out.town.x >= 0 ? townSize : 0;
    out.lines.push_back(std::move(first));
    for (RailRoute& spur : spurs) {
        out.lines.push_back(std::move(spur));
    }
    // Where the town's own road, and the smaller roads of the map, come to it: the point nearest to the town, else to the middle.
    const float tx = out.town.x >= 0 ? static_cast<float>(out.town.x) + 0.5f * static_cast<float>(out.townSize) : 0.5f * static_cast<float>(map.width());
    const float ty = out.town.x >= 0 ? static_cast<float>(out.town.y) + 0.5f * static_cast<float>(out.townSize) : 0.5f * static_cast<float>(map.height());
    float nearest = std::numeric_limits<float>::max();
    const RailRoute& main = out.lines.front();
    for (size_t i = 0; i < main.x.size(); ++i) {
        const float d = (main.x[i] - tx) * (main.x[i] - tx) + (main.y[i] - ty) * (main.y[i] - ty);
        const CellPos c{std::clamp(static_cast<int>(main.x[i]), 0, map.width() - 1), std::clamp(static_cast<int>(main.y[i]), 0, map.height() - 1), 0};
        if (d < nearest && !highwayWater(map, c) && !map.onRailway(c)) {
            nearest = d;
            out.joinX = main.x[i];
            out.joinY = main.y[i];
        }
    }
    return out;
}

void shapeHighway(Map& map, HighwayLayout& layout, const HighwayRules& rules) {
    if (!layout.any()) {
        return;
    }
    const int w = map.width();
    const int h = map.height();
    const float half = rules.widthM * 0.5f;
    const float level = half + rules.shoulderM;
    std::vector<HighwayNear> near;
    highwayNearest(w, h, layout, 0.0f, near);
    for (int y = 0; y < h; ++y) {
        for (int x = 0; x < w; ++x) {
            const HighwayNear& n = near[static_cast<size_t>(y) * static_cast<size_t>(w) + static_cast<size_t>(x)];
            if (n.d > kHighwayReach) {
                continue;
            }
            // A river's bed stays as it is, the banks under the road are built up to it; the railway's ground is the railway's.
            int water = 0;
            int rails = 0;
            for (int k = 0; k < 4; ++k) {
                const CellPos c{x - (k & 1), y - (k >> 1), 0};
                if (map.inBounds(c)) {
                    water += highwayWater(map, c) ? 1 : 0;
                    rails += map.onRailBed(c) ? 1 : 0;
                }
            }
            if (rails > 0 || water == 4 || (water > 0 && n.d > half + 1.6f)) {
                continue;
            }
            const CellPos c{x, y, 0};
            const float out = std::max(0.0f, n.d - level);
            const float here = map.groundHeight(c);
            float lowest = n.z - out / rules.bankRun;
            float highest = n.z + out / rules.bankRun;
            if (n.d > kHighwayReach - 8.0f) {  // the bank's end: no step at the edge of its reach
                const float fade = (n.d - (kHighwayReach - 8.0f)) / 8.0f;
                lowest = std::min(lowest, lowest + (here - lowest) * fade);
                highest = std::max(highest, highest + (here - highest) * fade);
            }
            const float want = std::clamp(here, std::min(lowest, highest), std::max(lowest, highest));
            if (want != here && !(want < here && water > 0 && n.d > level)) {
                map.setGroundHeight(c, want);
            }
        }
    }
    layout.ground.assign(static_cast<size_t>(w) * static_cast<size_t>(h), 0);
    highwayNearest(w, h, layout, 0.5f, near);
    for (int y = 0; y < h; ++y) {
        for (int x = 0; x < w; ++x) {
            const size_t i = static_cast<size_t>(y) * static_cast<size_t>(w) + static_cast<size_t>(x);
            const HighwayNear& n = near[i];
            if (n.d > half + rules.clearM) {
                continue;
            }
            const CellPos c{x, y, 0};
            if (highwayWater(map, c)) {
                if (n.d < half + 0.6f && !map.onRailway(c)) {
                    layout.ground[i] = static_cast<uint8_t>(HighwayGround::Paving);
                    map.setDeckHeight(c, n.z);
                }
                continue;
            }
            layout.ground[i] = static_cast<uint8_t>(n.d < half + 0.6f ? HighwayGround::Paving : HighwayGround::Shoulder);
            if (n.d < half + 0.6f && !map.onRailBed(c)) {  // on a river's bank: no corner of the paving hangs down to its bed
                for (int k = 0; k < 4; ++k) {
                    const CellPos corner{std::min(x + (k & 1), w - 1), std::min(y + (k >> 1), h - 1), 0};
                    if (map.groundHeight(corner) < n.z - 0.4f) {
                        map.setGroundHeight(corner, n.z);
                    }
                }
            }
            const Terrain t = map.terrain(c);
            if (t == Terrain::Rock) {
                map.setTerrain(c, Terrain::RoughStone);
                map.setThickRoof(c, false);  // a cutting, open to the sky
            } else if (n.d < level && (n.d < half + 1.0f || t == Terrain::Marsh || t == Terrain::Mud)) {
                map.setTerrain(c, Terrain::RoughStone);
            }
        }
    }
    map.setHighwayGround(layout.ground);
}

int layHighway(Map& map, Things& things, Plants& plants, Floors& floors, Roads& roads, const HighwayLayout& layout, std::string& error) {
    if (!layout.any() || layout.ground.empty()) {
        return 0;
    }
    const DefId kind = roads.kindByName("Highway");
    const DefId bridge = things.defs().idOf("Things", "HighwayBridge");
    if (!kind.valid() || !bridge.valid()) {
        error = "highway: no Roads def Highway or Things def HighwayBridge";
        return 0;
    }
    for (size_t k = 0; k < layout.lines.size(); ++k) {
        const RailRoute& r = layout.lines[k];
        std::vector<RoadVec> points;
        const int n = std::max(1, static_cast<int>(r.length() / kHighwayPointM + 0.5f));
        for (int i = 0; i <= n; ++i) {
            const RailPose p = r.at(r.length() * static_cast<float>(i) / static_cast<float>(n));
            points.push_back(RoadVec{std::clamp(p.x, 0.0f, static_cast<float>(map.width())), std::clamp(p.y, 0.0f, static_cast<float>(map.height()))});
        }
        std::string why;
        const int id = roads.add(kind, roads.defaultSurface(kind), DefId{}, points, why);
        if (id < 0) {
            error = "highway: " + why;
            continue;
        }
        roads.setAutoRepair(id, false);  // nobody's colonists mend it unasked
    }
    int laid = 0;
    for (int i = 0; i < map.width() * map.height(); ++i) {
        const CellPos c = map.cellAt(i);
        const bool road = roads.zoneAt(c) != RoadZone::None;
        if (layout.ground[static_cast<size_t>(i)] == 0 && !road) {
            continue;
        }
        if (plants.has(c)) {
            plants.remove(c);
        }
        if (highwayWater(map, c)) {
            laid += map.buildingAt(c) == kNoEntity && things.spawn(bridge, c) != kNoEntity ? 1 : 0;
        } else if (road) {
            DefId stuff;
            const DefId floor = roads.floorWanted(c, &stuff);
            if (floor.valid() && floors.at(c) != floor) {
                floors.set(c, DefId{});
                laid += floors.set(c, floor, stuff) ? 1 : 0;
            }
        }
    }
    return laid;
}

}  // namespace colony
