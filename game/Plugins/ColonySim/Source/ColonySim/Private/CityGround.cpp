#include "ColonySim/CityGround.h"

#include "ColonySim/Blueprints.h"
#include "ColonySim/CityDistrict.h"
#include "ColonySim/CityLandmarks.h"
#include "ColonySim/CityVenues.h"
#include "ColonySim/Defs.h"
#include "ColonySim/Map.h"
#include "ColonySim/Random.h"
#include "ColonySim/Regions.h"
#include "ColonySim/Solids.h"
#include "ColonySim/World.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <fstream>
#include <iterator>
#include <utility>

namespace colony {

namespace {

const std::string kCityHuman = "Baseline";  // the Lineages def of plain humans
constexpr double kCityGroundDeg = 57.29577951308232;

bool cityGroundRead(const std::string& path, std::string& text) {
    std::ifstream in(path, std::ios::binary);
    if (!in) {
        return false;
    }
    text.assign(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
    return !text.empty();
}

// One oblong of a house, in the house's own frame, as a solid shape.
bool cityGroundPlate(const district::Lot& lot, double ox, double oy, const std::array<double, 4>& foot, double z0, double z1, SolidPlate& plate) {
    const double c = std::cos(lot.yaw / kCityGroundDeg);
    const double s = std::sin(lot.yaw / kCityGroundDeg);
    std::vector<float> points;
    for (const double z : {z0, z1}) {
        for (const auto& p : {std::array<double, 2>{foot[0], foot[2]}, {foot[1], foot[2]}, {foot[1], foot[3]}, {foot[0], foot[3]}}) {
            points.push_back(static_cast<float>(ox + lot.x + p[0] * c - p[1] * s));
            points.push_back(static_cast<float>(oy + lot.y + p[0] * s + p[1] * c));
            points.push_back(static_cast<float>(z));
        }
    }
    return solidPlateFromPoints(points.data(), points.size() / 3, plate);
}

// The way behind a counter is narrow and most houses stand askew to the map: whoever works there takes the nearest free place of the room.
// Whoever has something to do at a piece of furniture (or sits or lies on it) has to stand right beside it, or there is no place for it.
bool cityGroundBehindCounter(Map& map, const CityGround& city, CrowdPlace& place) {
    const auto roomAt = [&](double x, double y, double& deep) -> const district::Room* {
        for (const district::Room& r : city.rooms) {
            const double c = std::cos(r.yaw / kCityGroundDeg);
            const double s = std::sin(r.yaw / kCityGroundDeg);
            deep = -(x - r.x) * s + (y - r.y) * c;
            if (std::fabs((x - r.x) * c + (y - r.y) * s) < r.w * 0.5 && deep > 0.0 && deep < r.d) {
                return &r;
            }
        }
        return nullptr;
    };
    double deep = 0.0;
    const district::Room* const mine = roomAt(static_cast<double>(place.x), static_cast<double>(place.y), deep);
    if (mine == nullptr) {
        return place.act.empty();
    }
    place.room = static_cast<int>(mine - city.rooms.data());
    const CellPos from = place.cell;
    double best = 1.0e9;
    for (int y = from.y - 4; y <= from.y + 4; ++y) {
        for (int x = from.x - 4; x <= from.x + 4; ++x) {
            const CellPos c{x, y, 0};
            double there = 0.0;
            if (!map.inBounds(c) || !map.walkable(c) || roomAt(x + 0.5, y + 0.5, there) != mine || !map.regions().canReach(city.arrival, c)) {
                continue;
            }
            // Before the counter counts as farther: better at its end than among the guests.
            const double off = std::hypot(x + 0.5 - static_cast<double>(place.x), y + 0.5 - static_cast<double>(place.y));
            if (!place.act.empty() && (off > (place.seatM > 0.0f ? 1.9 : 1.1) || map.solids().cellState(c) == SolidCell::Full)) {
                continue;
            }
            const double away = off + (place.act.empty() ? 3.0 * std::max(0.0, deep - 0.8 - there) : 0.0);
            if (c == from || away < best) {
                best = c == from ? -1.0 : away;
                place.cell = c;
            }
        }
    }
    if (best > 1.0e8) {
        return place.act.empty();
    }
    if (!(place.cell == from) && place.seatM <= 0.0f) {
        place.x = static_cast<float>(place.cell.x) + 0.5f;
        place.y = static_cast<float>(place.cell.y) + 0.5f;
    }
    return true;
}

// A building of the street walls: its whole floor plan is solid, whatever its facade is made of, but for the rooms one can go into.
void cityGroundLotPlates(const district::Lot& lot, const std::vector<district::Room>& rooms, double ox, double oy, std::vector<SolidPlate>& plates) {
    const double c = std::cos(lot.yaw / kCityGroundDeg);
    const double s = std::sin(lot.yaw / kCityGroundDeg);
    const auto put = [&](const std::array<double, 4>& foot, double z0, double z1) {
        SolidPlate p;
        if (foot[1] - foot[0] > 0.05 && foot[3] - foot[2] > 0.05 && z1 - z0 > 0.05 && cityGroundPlate(lot, ox, oy, foot, z0, z1, p)) {
            plates.push_back(p);
        }
    };
    const double walk = lot.kind == district::LotKind::Estate ? lot.walk : 0.0;  // one can go along under its front
    const double x0 = lot.joinLeft ? 0.0 : walk;
    const double x1 = lot.w - (lot.joinRight ? 0.0 : walk);
    const double y0 = walk;
    const double y1 = lot.d - walk;
    std::vector<std::array<double, 4>> feet{{x0, x1, y0, y1}};
    for (const district::Room& r : rooms) {
        if (r.house != lot.id) {
            continue;
        }
        // The room and the way in to it, seen from the house: turned by quarters against it.
        const double rc = std::cos(r.yaw / kCityGroundDeg);
        const double rs = std::sin(r.yaw / kCityGroundDeg);
        std::array<double, 4> q{1.0e9, -1.0e9, 1.0e9, -1.0e9};
        for (const double lx : {-r.w * 0.5, r.w * 0.5}) {
            for (const double ly : {-r.front - 0.5, r.d}) {
                const double wx = r.x + lx * rc - ly * rs - lot.x;
                const double wy = r.y + lx * rs + ly * rc - lot.y;
                q = {std::min(q[0], wx * c + wy * s), std::max(q[1], wx * c + wy * s), std::min(q[2], -wx * s + wy * c), std::max(q[3], -wx * s + wy * c)};
            }
        }
        std::vector<std::array<double, 4>> rest;
        for (const std::array<double, 4>& f : feet) {
            const std::array<double, 4> in{std::max(f[0], q[0]), std::min(f[1], q[1]), std::max(f[2], q[2]), std::min(f[3], q[3])};
            if (in[1] <= in[0] || in[3] <= in[2]) {
                rest.push_back(f);
                continue;
            }
            put(in, r.h, lot.height());
            for (const std::array<double, 4>& part : {std::array<double, 4>{f[0], in[0], f[2], f[3]}, {in[1], f[1], f[2], f[3]}, {in[0], in[1], f[2], in[2]}, {in[0], in[1], in[3], f[3]}}) {
                if (part[1] - part[0] > 0.02 && part[3] - part[2] > 0.02) {
                    rest.push_back(part);
                }
            }
        }
        feet = std::move(rest);
    }
    for (const std::array<double, 4>& f : feet) {
        put(f, 0.0, lot.height());
    }
}

bool cityGroundInside(const std::vector<district::Vec2>& ring, double x, double y) {
    bool in = false;
    for (std::size_t i = 0, j = ring.size() - 1; i < ring.size(); j = i++) {
        if ((ring[i].y > y) != (ring[j].y > y) && x < (ring[j].x - ring[i].x) * (y - ring[i].y) / (ring[j].y - ring[i].y) + ring[i].x) {
            in = !in;
        }
    }
    return in;
}

// A walk of boards, a quay: ground one can stand on though there is water under it.
bool cityGroundDecked(const std::vector<district::Ribbon>& ribbons, double x, double y) {
    for (const district::Ribbon& r : ribbons) {
        for (std::size_t i = 1; r.material != "WATER" && i < r.points.size(); ++i) {
            const district::Vec2 a = r.points[i - 1];
            const district::Vec2 b = r.points[i];
            const double len = std::max(0.01, std::hypot(b.x - a.x, b.y - a.y));
            const double along = ((x - a.x) * (b.x - a.x) + (y - a.y) * (b.y - a.y)) / len;
            const double across = ((y - a.y) * (b.x - a.x) - (x - a.x) * (b.y - a.y)) / len;
            if (along > 0.0 && along < len && std::fabs(across) < r.width * 0.5) {
                return true;
            }
        }
    }
    return false;
}

// Stairs and ledges: the ground under them is raised to their steps. A height is the corner four cells share, so the strip's own cells need
// the corners a little beyond its edge too; where two strips meet, the nearer one decides.
void cityGroundRaise(const std::vector<district::Slope>& slopes, double ox, double oy, Map& map) {
    constexpr double kEdge = 0.72;    // the farthest corner of a cell somebody can stand in the middle of
    constexpr double kSunk = 0.1;     // under the noses of the steps, so that no earth shows on them
    for (const district::Slope& s : slopes) {
        const double reach = s.half + 2.0;
        const int x0 = std::max(0, static_cast<int>(std::floor(std::min(s.a.x, s.b.x) + ox - reach)));
        const int x1 = std::min(map.width() - 1, static_cast<int>(std::ceil(std::max(s.a.x, s.b.x) + ox + reach)));
        const int y0 = std::max(0, static_cast<int>(std::floor(std::min(s.a.y, s.b.y) + oy - reach)));
        const int y1 = std::min(map.height() - 1, static_cast<int>(std::ceil(std::max(s.a.y, s.b.y) + oy + reach)));
        // How far a point lies outside a strip, and the strip's height there.
        const auto outside = [&](const district::Slope& q, double x, double y, double& z) {
            const double len = std::max(0.01, std::hypot(q.b.x - q.a.x, q.b.y - q.a.y));
            const double ux = (q.b.x - q.a.x) / len;
            const double uy = (q.b.y - q.a.y) / len;
            const double along = (x - q.a.x) * ux + (y - q.a.y) * uy;
            const double across = std::fabs((y - q.a.y) * ux - (x - q.a.x) * uy);
            z = std::max(0.0, q.za + (q.zb - q.za) * std::clamp(along / len, 0.0, 1.0) - (std::fabs(q.zb - q.za) > 0.1 ? kSunk : 0.03));
            return std::max({0.0, across - q.half, -along, along - len});
        };
        for (int y = y0; y <= y1; ++y) {
            for (int x = x0; x <= x1; ++x) {
                double z = 0.0;
                const double mine = outside(s, x - ox, y - oy, z);
                if (mine > kEdge) {
                    continue;
                }
                const bool nearest = std::none_of(slopes.begin(), slopes.end(), [&](const district::Slope& q) {
                    double other = 0.0;
                    return &q != &s && outside(q, x - ox, y - oy, other) < mine;
                });
                if (nearest) {
                    map.setGroundHeight(CellPos{x, y, 0}, static_cast<float>(z) + map.groundHeight(0, 0));
                }
            }
        }
    }
}

// Where the pre-made buildings go. Each stands on a slab a hand's breadth high: its own floors then lie over the city's paving.
void cityGroundPresets(const district::Input& in, double ox, double oy, Map& map, CityGround& out) {
    constexpr float kSlab = 0.07f;
    for (const district::Venue& v : in.venues) {
        if (v.type != "Preset") {
            continue;
        }
        const double a = v.yaw / kCityGroundDeg;
        const double back = 0.5 * v.street;  // its street lies before it, on the same ground
        const int quarter = static_cast<int>(std::lround(v.yaw / 90.0));
        CityPreset p;
        p.id = v.id;
        p.blueprint = v.preset;
        p.turns = (((2 - quarter) % 4) + 4) % 4;  // a blueprint's front looks along +Y
        p.sizeX = static_cast<int>(std::lround(p.turns % 2 == 0 ? v.wide : v.deep));
        p.sizeY = static_cast<int>(std::lround(p.turns % 2 == 0 ? v.deep : v.wide));
        p.corner = CellPos{static_cast<int>(std::lround(v.x + ox - back * std::sin(a) - 0.5 * p.sizeX)), static_cast<int>(std::lround(v.y + oy + back * std::cos(a) - 0.5 * p.sizeY)), 0};
        if (p.corner.x < 2 || p.corner.y < 2 || p.corner.x + p.sizeX > map.width() - 2 || p.corner.y + p.sizeY > map.height() - 2) {
            continue;  // off this map: an old save's smaller one
        }
        const float floor = map.groundHeight(0, 0) + kSlab;
        for (int y = p.corner.y; y <= p.corner.y + p.sizeY; ++y) {
            for (int x = p.corner.x; x <= p.corner.x + p.sizeX; ++x) {
                map.setGroundHeight(CellPos{x, y, 0}, floor);
            }
        }
        out.presets.push_back(std::move(p));
    }
}

// The railway through the station (CityVenueStation.cpp): straight along the boulevard at street level, on past the map at both ends.
// Trains leave to the one side; the other goes on to the sheds.
void cityGroundRail(const district::Input& in, const district::Links& links, double ox, double oy, const DefDatabase& defs, Map& map, RailLayout& out) {
    const auto at = std::find_if(in.venues.begin(), in.venues.end(), [](const district::Venue& v) { return v.type == "Station"; });
    if (at == in.venues.end()) {
        return;
    }
    const double x = at->x + ox;
    const double y = at->y + oy;
    const double dx = std::cos(at->yaw / kCityGroundDeg);
    const double dy = std::sin(at->yaw / kCityGroundDeg);
    const auto inside = [&](double t) {
        const double px = x + dx * t;
        const double py = y + dy * t;
        return px >= 0.0 && py >= 0.0 && px <= map.width() && py <= map.height() && (links.lines.empty() || std::fabs(t) <= district::kStationOwnM + 0.01);
    };
    if (!inside(0.0)) {
        return;
    }
    int back = 0;
    int ahead = 0;
    while (inside(-(back + 1) * static_cast<double>(kRailStepM))) {
        ++back;
    }
    while (inside((ahead + 1) * static_cast<double>(kRailStepM))) {
        ++ahead;
    }
    RailRoute line;
    line.to = 2;
    for (int i = -back; i <= ahead; ++i) {
        line.x.push_back(static_cast<float>(x + dx * i * static_cast<double>(kRailStepM)));
        line.y.push_back(static_cast<float>(y + dy * i * static_cast<double>(kRailStepM)));
        line.z.push_back(map.groundHeight(0, 0) + 0.2f);
        line.deck.push_back(0);
    }
    line.ownTo = static_cast<int>(line.x.size());
    line.stopAt = static_cast<float>(back) * kRailStepM;
    out.station = true;
    out.city = true;
    out.routes.push_back(std::move(line));
    RailRules rules = RailRules::read(defs);
    rules.platformM = 9.4f;  // up to the arcades
    shapeRailway(map, out, rules);
    if (!links.lines.empty()) {
        out.routes.front().to = -1;  // nothing leaves by the station's own piece alone
    }
}

// What the tile's world roads and railways ask of the district.
district::LinkAsk cityGroundAsk(const CityRules& rules, const WorldSite& site, int size, const district::Input& in) {
    district::LinkAsk ask;
    ask.size = size;
    ask.railHigh = static_cast<double>(rules.railHighM);
    ask.railOver = static_cast<double>(rules.railOverM);
    ask.railSlope = static_cast<double>(rules.railSlope);
    for (int dir = 0; dir < 8; ++dir) {
        const std::size_t d = static_cast<std::size_t>(dir);
        if (site.roadEdges[d] == RoadKind::None) {
            continue;
        }
        // Better than asphalt is a highway.
        const bool wide = static_cast<int>(site.roadEdges[d]) > static_cast<int>(RoadKind::Asphalt);
        ask.roads.push_back({dir, static_cast<double>(site.roadCross[d]), static_cast<double>(wide ? rules.highwayM : rules.roadM)});
    }
    const auto station = std::find_if(in.venues.begin(), in.venues.end(), [](const district::Venue& v) { return v.type == "Station"; });
    if (station != in.venues.end()) {  // up from its rails in the street, to each side a line leaves by
        std::array<bool, 8> asked{};
        for (const std::array<int8_t, 2>& way : site.railWays) {
            for (const int8_t to : way) {
                if (to < 0 || asked[static_cast<std::size_t>(to)]) {
                    continue;
                }
                asked[static_cast<std::size_t>(to)] = true;
                district::LinkAsk::Line line;
                line.to = to;
                line.toCross = static_cast<double>(site.railCross[static_cast<std::size_t>(to)]);
                line.station = true;
                line.middle = {station->x, station->y};
                line.yaw = station->yaw;
                ask.rails.push_back(line);
            }
        }
        return ask;
    }
    for (const std::array<int8_t, 2>& way : site.railWays) {
        if (way[0] >= 0 && way[1] >= 0) {
            district::LinkAsk::Line line;
            line.from = way[0];
            line.to = way[1];
            line.fromCross = static_cast<double>(site.railCross[static_cast<std::size_t>(way[0])]);
            line.toCross = static_cast<double>(site.railCross[static_cast<std::size_t>(way[1])]);
            ask.rails.push_back(line);
        }
    }
    return ask;
}

// The railway through a district without a station: over the streets, nothing of it on the ground but its piers.
void cityGroundViaduct(const district::Links& links, double ox, double oy, const Map& map, RailLayout& out) {
    const double floor = static_cast<double>(map.groundHeight(0, 0));
    for (const district::Links::Line& l : links.lines) {
        RailRoute line;
        if (l.station) {  // the station's own rails as far as its first pier, then this
            if (out.routes.empty()) {
                continue;
            }
            line = out.routes.front();
            if (l.back) {
                std::reverse(line.x.begin(), line.x.end());
                std::reverse(line.y.begin(), line.y.end());
                line.stopAt = line.length() - line.stopAt;
            }
            const std::size_t keep = std::min(line.x.size(), static_cast<std::size_t>(std::max(0.0f, line.stopAt + static_cast<float>(l.out)) / kRailStepM));
            line.x.resize(keep);
            line.y.resize(keep);
            line.z.resize(keep);
            line.deck.resize(keep);
        }
        const std::size_t before = line.x.size();
        line.from = l.from;
        line.to = l.to;
        line.ownFrom = static_cast<int>(before) + l.ownFrom;
        line.ownTo = static_cast<int>(before + l.points.size());
        for (std::size_t i = 0; i < l.points.size(); ++i) {
            line.x.push_back(static_cast<float>(l.points[i].x + ox));
            line.y.push_back(static_cast<float>(l.points[i].y + oy));
            line.z.push_back(static_cast<float>(l.z[i] + floor));
            line.deck.push_back(1);
        }
        out.routes.push_back(std::move(line));
    }
    for (const district::Vec2& p : links.piers) {
        out.piers.push_back({static_cast<float>(p.x + ox), static_cast<float>(p.y + oy)});
    }
    out.viaduct = !out.city && !out.routes.empty();
    out.width = map.width();
}

// Its piers as the rail pieces have them (railTrack), for their solid shapes.
district::Output cityGroundPiers(const district::Links& links) {
    district::Output out;
    for (const district::Links::Line& l : links.lines) {
        for (const int at : l.piers) {
            const std::size_t i = static_cast<std::size_t>(at);
            const district::Vec2 a = l.points[i - 1];
            const district::Vec2 b = l.points[i];
            district::Instance p{};
            p.x = static_cast<float>(b.x);
            p.y = static_cast<float>(b.y);
            p.z = static_cast<float>(l.z[i]) - 2.9f;
            p.yaw = static_cast<float>(std::atan2(b.y - a.y, b.x - a.x) * kCityGroundDeg);
            p.sx = p.sy = 1.0f;
            p.sz = p.z + 0.8f;  // its shape hangs a metre down from there
            out.pieces["VN_RW_Pier"].push_back(p);
        }
        for (std::size_t i = static_cast<std::size_t>(std::max(l.ownFrom, 1)); i < l.points.size() && l.z[i] < district::kLinkRampM; ++i) {  // a ramp: closed below
            const district::Vec2 a = l.points[i - 1];
            const district::Vec2 b = l.points[i];
            district::Instance p{};
            p.x = static_cast<float>(b.x);
            p.y = static_cast<float>(b.y);
            p.z = static_cast<float>(l.z[i]) - 0.15f;
            p.yaw = static_cast<float>(std::atan2(b.y - a.y, b.x - a.x) * kCityGroundDeg);
            p.sx = p.sy = 1.0f;
            p.sz = std::max(0.05f, p.z);
            out.pieces["VN_RW_Pier"].push_back(p);
        }
    }
    return out;
}

// The walk one storey over the streets (CityDistrictLayers.cpp): floor on the map's third level, a roof over what is under it, and the
// steps of its stairs. Returns what stands on it and round it, its heights counted from that floor.
std::vector<SolidPlate> cityGroundRaised(const district::Output& city, const district::PieceBook& book, double ox, double oy, Map& map) {
    if (city.raised.empty()) {
        return {};
    }
    const int half = static_cast<int>(district::kRaisedTile * 0.5);
    for (const district::Vec2& m : city.raised) {
        const int cx = static_cast<int>(std::lround(m.x + ox));
        const int cy = static_cast<int>(std::lround(m.y + oy));
        for (int y = cy - half; y < cy + half; ++y) {
            for (int x = cx - half; x < cx + half; ++x) {
                if (map.inBounds(CellPos{x, y, 0})) {
                    map.layRaised(CellPos{x, y, Map::kRaisedLevel});
                    map.setCovered(CellPos{x, y, 0});
                }
            }
        }
    }
    for (const district::RaisedStair& s : city.stairs) {
        const double c = std::cos(s.yaw / kCityGroundDeg);
        const double n = std::sin(s.yaw / kCityGroundDeg);
        for (int k = 0; k < static_cast<int>(district::kRaisedStairLong); ++k) {
            const double low = district::raisedStairHeight(k);
            const double high = district::raisedStairHeight(k + 1.0);
            const double along = k + 0.5 - district::kRaisedStairLong * 0.5;
            for (const double aside : {-1.0, 0.0, 1.0}) {
                const CellPos cell{static_cast<int>(std::floor(s.x + ox + aside * c - along * n)), static_cast<int>(std::floor(s.y + oy + aside * n + along * c)), 0};
                map.layStair(cell, static_cast<float>((low + high) * 0.5), static_cast<float>(-n * (high - low)), static_cast<float>(c * (high - low)));
            }
        }
    }
    district::Output up;
    for (const auto& [mesh, list] : city.pieces) {
        for (const district::Instance& i : list) {
            if (i.z > static_cast<float>(district::kRaisedZ) - 0.6f && i.z < static_cast<float>(district::kRaisedZ) + 1.2f) {
                up.pieces[mesh].push_back(i);
                up.pieces[mesh].back().z -= static_cast<float>(district::kRaisedZ);
            }
        }
    }
    std::vector<SolidPlate> plates = district::placedSolids(up, book, {map.width() * 0.5 - ox, map.height() * 0.5 - oy}, std::hypot(map.width(), map.height()) * 0.5);
    for (SolidPlate& p : plates) {
        for (std::size_t k = 0; k < p.corners; ++k) {
            p.x[k] += static_cast<float>(ox);
            p.y[k] += static_cast<float>(oy);
        }
        p.minX += static_cast<float>(ox);
        p.maxX += static_cast<float>(ox);
        p.minY += static_cast<float>(oy);
        p.maxY += static_cast<float>(oy);
    }
    std::erase_if(plates, [&](const SolidPlate& p) {
        return p.maxX <= 0.0f || p.maxY <= 0.0f || p.minX >= static_cast<float>(map.width()) || p.minY >= static_cast<float>(map.height());
    });
    return plates;
}

// When what stands in the way is known: the last step of a stair and the floor behind it are one walk.
void cityGroundJoinStairs(const district::Output& city, double ox, double oy, Map& map) {
    for (const district::RaisedStair& s : city.stairs) {
        const double c = std::cos(s.yaw / kCityGroundDeg);
        const double n = std::sin(s.yaw / kCityGroundDeg);
        for (const double aside : {-1.0, 0.0, 1.0}) {
            const auto cell = [&](double along, int level) {
                return CellPos{static_cast<int>(std::floor(s.x + ox + aside * c - along * n)), static_cast<int>(std::floor(s.y + oy + aside * n + along * c)), level};
            };
            const CellPos top = cell(district::kRaisedStairLong * 0.5 - 0.5, 0);
            const CellPos floor = cell(district::kRaisedStairLong * 0.5 + 0.5, Map::kRaisedLevel);
            if (map.inBounds(top) && map.inBounds(floor) && map.walkable(top) && map.walkable(floor)) {
                if (const CellPos under{floor.x, floor.y, 0}; map.walkable(under)) {
                    map.setBuilding(under, kNoEntity, Passage::Blocked, 25);
                }
                map.joinRaised(top, floor);
            }
        }
    }
}

}  // namespace

CityRules CityRules::read(const DefDatabase& defs) {
    CityRules r;
    const Def* rules = defs.find("Rules", "CityRules");
    if (rules == nullptr) {
        return r;
    }
    r.scene = rules->text("scene");
    r.name = rules->text("name");
    r.faction = rules->text("faction");
    for (std::size_t i = 0; i < rules->count("biomes"); ++i) {
        r.biomes.push_back(rules->textAt("biomes", i));
    }
    r.mapSize = std::clamp(static_cast<int>(rules->integer("mapSize", r.mapSize)), 256, 1024);
    r.railHighM = static_cast<float>(rules->number("railHighM", r.railHighM));
    r.railOverM = static_cast<float>(rules->number("railOverM", r.railOverM));
    r.railSlope = std::max(0.005f, static_cast<float>(rules->number("railSlope", r.railSlope)));
    r.highwayM = static_cast<float>(rules->number("highwayM", r.highwayM));
    r.roadM = static_cast<float>(rules->number("roadM", r.roadM));
    r.people = std::clamp(static_cast<int>(rules->integer("people", r.people)), 1, 400);
    for (std::size_t i = 0; i < rules->count("workAt"); ++i) {
        r.workAt.push_back(rules->textAt("workAt", i));
    }
    for (std::size_t i = 0; i < rules->count("workBehind"); ++i) {
        r.workBehind.push_back(rules->textAt("workBehind", i));
    }
    for (const std::string& scene : rules->keys("districts")) {
        const std::string at = "districts." + scene + ".";
        CityRules::District d;
        d.scene = scene;
        d.name = rules->text((at + "name").c_str(), scene);
        d.east = static_cast<int>(rules->integer((at + "east").c_str(), 0));
        d.south = static_cast<int>(rules->integer((at + "south").c_str(), 0));
        r.districts.push_back(std::move(d));
    }
    return r;
}

CityRules::Races cityRaces(const DefDatabase& defs, const std::string& scene) {
    CityRules::Races r;
    const Def* rules = defs.find("Rules", "CityRules");
    if (rules == nullptr || !rules->has("races")) {
        return r;
    }
    const auto own = [&](const std::string& path, double fallback) { return rules->number(path.c_str(), fallback); };
    r.human = std::clamp(static_cast<float>(own("races.humanByDistrict." + scene, own("races.human", 1.0))), 0.0f, 1.0f);
    for (const DefId id : defs.idsOfKind("Lineages")) {
        const std::string& name = defs.get(id).defName();
        const double weight = name == kCityHuman ? 0.0 : own("races.weights." + name, 1.0) * own("races.moreByDistrict." + scene + "." + name, 1.0);
        if (weight > 0.0) {
            r.others.push_back({name, static_cast<float>(weight)});
        }
    }
    return r;
}

const std::string& cityRace(const CityRules::Races& races, uint64_t roll) {
    Rng rng(roll, 23);
    if (rng.unit() < races.human || races.others.empty()) {
        return kCityHuman;
    }
    float left = 0.0f;
    for (const CityRules::Races::Share& s : races.others) {
        left += s.weight;
    }
    left *= rng.unit();
    for (const CityRules::Races::Share& s : races.others) {
        left -= s.weight;
        if (left < 0.0f) {
            return s.lineage;
        }
    }
    return races.others.back().lineage;
}

int cityTile(const World& world, const DefDatabase& defs) {
    const CityRules rules = CityRules::read(defs);
    if (rules.scene.empty() || defs.dataRoot().empty()) {
        return -1;  // no city, or defs made from texts with no data folder to read the scene from
    }
    if (world.cityTile() >= 0) {
        return world.cityTile();  // the world says where it stands
    }
    int best = -1;
    int bestScore = -1;
    for (const WorldSettlement& s : world.settlements()) {
        const Def* faction = defs.find("Factions", s.faction);
        if (faction == nullptr || !world.canVisit(s.tile) || faction->flag("permanentEnemy") || faction->count("visitorKinds") == 0) {
            continue;  // an enemy's for good, or nobody's: a faction with no people to live there
        }
        const WorldTile& t = world.tile(s.tile);
        bool coast = false;
        for (int dir = 0; dir < 8; ++dir) {
            const int n = world.neighbour(s.tile, dir);
            coast = coast || (n >= 0 && world.tile(n).water);
        }
        const bool biome = std::find(rules.biomes.begin(), rules.biomes.end(), world.biomeName(t)) != rules.biomes.end();
        const int score = (coast ? 8 : 0) + (biome ? 4 : 0) + (s.faction == rules.faction ? 2 : 0) + (t.hilliness == Hilliness::Flat ? 1 : 0);
        if (score > bestScore) {
            bestScore = score;
            best = s.tile;
        }
    }
    return best;
}

CityDistrictSpot cityDistrictAt(const World& world, const DefDatabase& defs, int tile) {
    const int home = tile >= 0 && tile < world.tileCount() ? cityTile(world, defs) : -1;
    if (home < 0) {
        return {};
    }
    const CityRules rules = CityRules::read(defs);
    if (tile == home) {
        return {rules.scene, rules.name};
    }
    if (world.tile(tile).settlement != kNoSettlement || world.tile(tile).water) {
        return {};  // somebody else's town, or the sea: worlds differ, and the city takes only land that is free
    }
    const int width = world.width();
    for (const CityRules::District& d : rules.districts) {
        const int x = ((world.tileX(home) + d.east) % width + width) % width;
        if (world.tileX(tile) == x && world.tileY(tile) == world.tileY(home) + d.south) {
            return {d.scene, d.name};
        }
    }
    return {};
}

std::vector<district::LinkAsk::Next> cityNeighbours(const World& world, const DefDatabase& defs, int tile) {
    std::vector<district::LinkAsk::Next> out;
    if (!cityDistrictAt(world, defs, tile).any()) {
        return out;
    }
    const int x = world.tileX(tile);
    const int y = world.tileY(tile);
    const double size = CityRules::read(defs).mapSize;
    for (int dy = -1; dy <= 1; ++dy) {
        if (y + dy < 0 || y + dy >= world.height()) {
            continue;
        }
        const double over = 0.5 * (((y + dy) & 1) - (y & 1));
        for (int dx = -1; dx <= 1; ++dx) {
            const double east = dx + over;
            if ((dy == 0 && dx == 0) || std::fabs(east) > (dy == 0 ? 1.1 : 0.6)) {
                continue;
            }
            const int other = world.index(((x + dx) % world.width() + world.width()) % world.width(), y + dy);
            if (world.canVisit(other) && cityDistrictAt(world, defs, other).any()) {
                out.push_back({other, east * size, dy * size});
            }
        }
    }
    return out;
}

bool stampCity(const DefDatabase& defs, Map& map, CityGround& out, std::string& error, const std::string& scene, const WorldSite* site, const World* world) {
    const CityRules rules = CityRules::read(defs);
    const std::string named = scene.empty() ? rules.scene : scene;
    std::string sceneText;
    std::string bookText;
    std::string districtText;
    if (named.empty() || !cityGroundRead(defs.dataRoot() + "/city/scenes/" + named + ".json", sceneText) ||
        !cityGroundRead(defs.dataRoot() + "/city/districts.json", districtText) ||
        !cityGroundRead(defs.dataRoot() + "/city/district_pieces.json", bookText)) {
        error = "the city's files can't be read (data/city)";
        return false;
    }
    district::Input in;
    district::Rules how;
    std::uint64_t seed = 0;
    district::PieceBook book;
    if (!district::readScene(sceneText, in, how, seed) || !district::readDistricts(districtText, how) || !district::readPieceBook(bookText, book)) {
        error = "the city's files are damaged (data/city)";
        return false;
    }
    // The pre-made buildings whose blueprints are there. Unreal builds the same ones: it is told by the links.
    std::vector<std::string> presets;
    for (const district::Venue& v : in.venues) {
        std::string text;
        SavedBlueprint plan;
        std::string why;
        if (v.type != "Preset" || !cityGroundRead(defs.dataRoot() + "/blueprints/" + v.preset + ".json", text) || !blueprintFromJson(text, plan, why) || plan.sizeX > v.wide ||
            plan.sizeY > v.deep) {
            continue;
        }
        presets.push_back(v.preset);
    }
    district::keepPresets(in, presets);
    std::vector<CityLandmark> landmarks = planCityLandmarks(defs, named, in, map.width() * 0.5 - how.focus.x, map.height() * 0.5 - how.focus.y);
    district::Links links;
    links.presets = presets;
    if (site != nullptr) {
        district::LinkAsk ask = cityGroundAsk(rules, *site, map.width(), in);
        ask.lean = how.character.id.empty();  // packed old houses: a whole tile of them in full is too much to draw
        if (world != nullptr && map.width() == rules.mapSize) {  // a smaller one was made before the districts met
            ask.next = cityNeighbours(*world, defs, site->tile);
        }
        links = district::planLinks(in, how, ask, book);
        links.presets = presets;
        district::addLinks(in, how, links);
    }
    district::Output city = district::build(in, how, seed);
    district::placeHighway(sceneText, seed, city);

    const int w = map.width();
    const int h = map.height();
    const double ox = w * 0.5 - how.focus.x;
    const double oy = h * 0.5 - how.focus.y;
    out = CityGround{};
    out.scene = named;
    out.links = links;
    out.originX = static_cast<float>(ox);
    out.originY = static_cast<float>(oy);

    std::string breakText;
    std::string breakWhy;
    district::BreakRules breaks;
    if (cityGroundRead(defs.dataRoot() + "/city/breaking.json", breakText) && district::readBreaking(breakText, breaks, breakWhy)) {
        out.breaking = std::make_shared<district::Breaking>();
        out.breaking->set(city, book, how, breaks);
    }

    // ---- Paving, and every solid shape ---------------------------------------------------------------------------------
    for (int y = 0; y < h; ++y) {
        for (int x = 0; x < w; ++x) {
            map.setTerrain(CellPos{x, y, 0}, Terrain::RoughStone);  // walked and built on, and nothing grows
        }
    }
    cityGroundRaise(city.slopes, ox, oy, map);
    cityGroundPresets(in, ox, oy, map, out);
    cityGroundRail(in, links, ox, oy, defs, map, out.rail);
    cityGroundViaduct(links, ox, oy, map, out.rail);
    std::vector<SolidPlate> plates = district::placedSolids(city, book, how.focus, std::hypot(w, h) * 0.5);
    if (!links.lines.empty()) {
        const std::vector<SolidPlate> piers = district::placedSolids(cityGroundPiers(links), book, how.focus, std::hypot(w, h) * 0.5);
        plates.insert(plates.end(), piers.begin(), piers.end());
    }
    for (SolidPlate& p : plates) {
        for (std::size_t k = 0; k < p.corners; ++k) {
            p.x[k] += out.originX;
            p.y[k] += out.originY;
        }
        p.minX += out.originX;
        p.maxX += out.originX;
        p.minY += out.originY;
        p.maxY += out.originY;
    }
    // The station's platforms are raised ground: what stands there counts from their top, and their own slabs are no walls.
    std::erase_if(plates, [&](SolidPlate& p) {
        const CellPos c{static_cast<int>((p.minX + p.maxX) * 0.5f), static_cast<int>((p.minY + p.maxY) * 0.5f), 0};
        if (!map.inBounds(c) || out.rail.groundAt(c) != RailGround::Platform) {
            return false;
        }
        const float up = map.groundHeight(c) - map.groundHeight(0, 0);
        p.zMin -= up;
        p.zMax -= up;
        return !p.blocksWalkers();
    });
    for (const district::Lot& lot : city.lots) {
        cityGroundLotPlates(lot, city.rooms, ox, oy, plates);
    }
    std::erase_if(plates, [&](const SolidPlate& p) {
        return p.maxX <= 0.0f || p.maxY <= 0.0f || p.minX >= static_cast<float>(w) || p.minY >= static_cast<float>(h);
    });
    std::erase_if(plates, [&](const SolidPlate& p) {  // what is under the steps of a stair is not in the way on them
        return std::any_of(city.stairs.begin(), city.stairs.end(), [&](const district::RaisedStair& stair) {
            const double px = (p.minX + p.maxX) * 0.5 - ox - stair.x;
            const double py = (p.minY + p.maxY) * 0.5 - oy - stair.y;
            const double c = std::cos(stair.yaw / kCityGroundDeg);
            const double n = std::sin(stair.yaw / kCityGroundDeg);
            const double along = -px * n + py * c + district::kRaisedStairLong * 0.5;
            return std::fabs(px * c + py * n) < 1.3 && along > 0.0 && along < district::kRaisedStairLong + 1.0 &&
                   static_cast<double>(p.zMax) < district::raisedStairHeight(along) + 0.3;
        });
    });
    const std::vector<SolidPlate> above = cityGroundRaised(city, book, ox, oy, map);
    const std::size_t below = plates.size();
    plates.insert(plates.end(), above.begin(), above.end());
    for (std::size_t i = 0; i < plates.size(); ++i) {
        plates[i].building = kCitySolids;
        plates[i].level = static_cast<int8_t>(i < below ? 0 : Map::kRaisedLevel);
        plates[i].piece = static_cast<uint16_t>(i & 0xFFFFu);
    }
    out.shapes = static_cast<int>(plates.size());

    // ---- The rooms one can go into have a roof -----------------------------------------------------------------------------
    for (district::Room r : city.rooms) {
        r.x += ox;
        r.y += oy;
        const double c = std::cos(r.yaw / kCityGroundDeg);
        const double s = std::sin(r.yaw / kCityGroundDeg);
        const int reach = static_cast<int>(std::ceil(std::hypot(r.w * 0.5, r.d)));
        for (int y = static_cast<int>(r.y) - reach; y <= static_cast<int>(r.y) + reach; ++y) {
            for (int x = static_cast<int>(r.x) - reach; x <= static_cast<int>(r.x) + reach; ++x) {
                const double lx = (x + 0.5 - r.x) * c + (y + 0.5 - r.y) * s;
                const double ly = -(x + 0.5 - r.x) * s + (y + 0.5 - r.y) * c;
                if (std::fabs(lx) < r.w * 0.5 && ly > 0.0 && ly < r.d && map.inBounds(CellPos{x, y, 0})) {
                    map.setCovered(CellPos{x, y, 0});
                }
            }
        }
        out.rooms.push_back(std::move(r));
    }

    // ---- Cells nobody fits in are walls to the paths, the regions and to sight; so is water, for now ----------------------
    const auto block = [&](CellPos c, float top) {
        if (map.walkable(c)) {
            map.setBuilding(c, kNoEntity, Passage::Blocked, static_cast<uint8_t>(std::clamp(top * 10.0f, 1.0f, 254.0f)));
            ++out.blockedCells;
            return true;
        }
        return false;
    };
    // A house in the water one can go into: its floor and its porch are ground like the walks.
    const auto floored = [&](double px, double py) {
        return std::any_of(city.rooms.begin(), city.rooms.end(), [&](const district::Room& r) {
            const double c = std::cos(r.yaw / kCityGroundDeg);
            const double s = std::sin(r.yaw / kCityGroundDeg);
            const double lx = (px - r.x) * c + (py - r.y) * s;
            const double ly = -(px - r.x) * s + (py - r.y) * c;
            return std::fabs(lx) < r.w * 0.5 + 0.5 && ly > -r.front - 1.5 && ly < r.d + 0.5;
        });
    };
    for (const std::vector<district::Vec2>& ring : in.water) {
        for (int y = 0; y < h && ring.size() > 2; ++y) {
            for (int x = 0; x < w; ++x) {
                const double px = x + 0.5 - ox;
                const double py = y + 0.5 - oy;
                if (cityGroundInside(ring, px, py) && !cityGroundDecked(city.ribbons, px, py) && !floored(px, py)) {
                    block(CellPos{x, y, 0}, 0.1f);
                }
            }
        }
    }
    // Blocking a cell takes room from its neighbours, so look again until nothing changes. The great first lot is blocked with the
    // shapes put away: each blocked cell works out the nine round it again, and a whole tile of houses took ten seconds that way.
    const auto full = [&] {
        std::vector<std::pair<CellPos, float>> cells;
        const int levels = city.raised.empty() ? 1 : 2;
        for (int y = 0; y < h * levels; ++y) {
            for (int x = 0; x < w; ++x) {
                const CellPos c{x, y % h, y < h ? 0 : Map::kRaisedLevel};
                if (map.solids().cellState(c) != SolidCell::Full || !map.walkable(c)) {
                    continue;
                }
                float top = 0.0f;
                for (const int index : map.solids().platesInCell(c)) {
                    const SolidPlate& p = map.solids().plate(index);
                    if (p.blocksWalkers()) {
                        top = std::max(top, p.zMax);
                    }
                }
                cells.emplace_back(c, top);
            }
        }
        return cells;
    };
    map.solids().set(kCitySolids, plates, map);
    std::vector<std::pair<CellPos, float>> cells = full();
    map.solids().set(kCitySolids, {}, map);
    for (const auto& [c, top] : cells) {
        block(c, top);
    }
    map.solids().set(kCitySolids, plates, map);
    for (cells = full(); !cells.empty(); cells = full()) {
        for (const auto& [c, top] : cells) {
            block(c, top);
        }
    }

    cityGroundJoinStairs(city, ox, oy, map);

    // ---- Where one arrives, and where people are ----------------------------------------------------------------------------
    const district::Commons* square = nullptr;
    for (const district::Commons& c : city.commons) {
        square = square == nullptr || (c.ringway && !square->ringway) ? &c : square;
    }
    const double ax = square != nullptr ? square->x + ox : w * 0.5;
    const double ay = square != nullptr ? square->y + oy : h * 0.5;
    out.arrivalYaw = square != nullptr ? static_cast<float>(square->yaw) : 0.0f;
    out.arrival = CellPos{-1, -1, 0};
    double nearest = 1.0e18;
    for (int y = 0; y < h; ++y) {
        for (int x = 0; x < w; ++x) {
            const double d = (x + 0.5 - ax) * (x + 0.5 - ax) + (y + 0.5 - ay) * (y + 0.5 - ay);
            const CellPos c{x, y, 0};
            if (d < nearest && map.walkable(c) && map.solids().cellState(c) == SolidCell::Clear) {
                nearest = d;
                out.arrival = c;
            }
        }
    }
    if (out.arrival.x < 0) {
        error = "the city has no open ground";
        return false;
    }
    // Closed yards nobody can get to are no ground at all: they would count as rooms waiting for a roof.
    Regions& regions = map.regions();
    std::vector<CellPos> shut;
    for (int y = 0; y < h; ++y) {
        for (int x = 0; x < w; ++x) {
            const CellPos c{x, y, 0};
            if (map.walkable(c) && !regions.canReach(out.arrival, c)) {
                shut.push_back(c);
            }
            const CellPos up{x, y, Map::kRaisedLevel};
            if (map.isRaised(up) && map.walkable(up) && !regions.canReach(out.arrival, up)) {
                shut.push_back(up);
            }
        }
    }
    for (const CellPos& c : shut) {
        block(c, 0.1f);
    }
    // Whoever stands in the slave market has a place of its own: the nearest cell one can stand on and walk to.
    const auto marketCell = [&](const district::Person& p, CellPos& cell) {
        const CellPos c{static_cast<int>(std::floor(p.x + ox)), static_cast<int>(std::floor(p.y + oy)), 0};
        double closest = 1.6 * 1.6;
        bool found = false;
        for (int dy = -1; dy <= 1; ++dy) {
            for (int dx = -1; dx <= 1; ++dx) {
                const CellPos n{c.x + dx, c.y + dy, 0};
                const double ax2 = n.x + 0.5 - p.x - ox;
                const double ay2 = n.y + 0.5 - p.y - oy;
                if (ax2 * ax2 + ay2 * ay2 < closest && map.inBounds(n) && map.walkable(n) && regions.canReach(out.arrival, n)) {
                    closest = ax2 * ax2 + ay2 * ay2;
                    cell = n;
                    found = true;
                }
            }
        }
        return found;
    };
    for (const district::GuardedArea& a : city.guarded) {
        out.guarded.push_back({a.name, a.x + ox, a.y + oy, a.w, a.d, a.yaw});
    }
    std::vector<CellPos> ring;     // where the two fighters of the arena meet
    std::vector<CellPos> corners;  // the judge and who waits for the next bout
    for (const district::Person& p : city.people) {
        if (p.action == "captive" || p.action == "dealer" || p.action == "warden") {
            CellPos cell;
            if (p.z < 0.5f && marketCell(p, cell)) {
                if (p.action == "dealer") {
                    out.market.dealer = cell;
                    out.hasMarket = true;
                } else {
                    (p.action == "captive" ? out.market.stalls : out.market.guards).push_back(cell);
                }
            }
            continue;
        }
        if (p.action == "fight" || p.action == "second") {  // the pit's own people (docs/design/arena.md)
            CellPos cell;
            if (p.z < 1.0f && marketCell(p, cell)) {
                (p.action == "fight" ? ring : corners).push_back(cell);
            }
            continue;
        }
        const bool works = p.action == "keeper" || p.action == "work";
        const bool lives = p.action == "home";
        const bool serves = p.action == "post" || p.action == "patrol" || p.action == "mess" || p.action == "drill" || p.action == "rest" || p.action == "bunk";
        CrowdPlace place;
        place.x = static_cast<float>(p.x + ox);
        place.y = static_cast<float>(p.y + oy);
        place.yaw = p.yaw;
        place.action = p.action;
        place.cell = CellPos{static_cast<int>(std::floor(place.x)), static_cast<int>(std::floor(place.y)), 0};
        place.act = p.act;
        place.seatM = p.seat;
        place.from = p.from;
        place.to = p.to;
        const bool plays = p.action.rfind("cast:", 0) == 0;
        if (!p.race.empty()) {  // behind a stall out on the street: seldom just on a cell of the map, so it is seen at its own spot
            place.race = p.race;
            const int level = std::fabs(p.z - static_cast<float>(district::kRaisedZ)) < 0.5f ? Map::kRaisedLevel : 0;
            double closest = 1.3;
            bool found = false;
            for (int dy = -1; dy <= 1; ++dy) {
                for (int dx = -1; dx <= 1; ++dx) {
                    const CellPos n{static_cast<int>(std::floor(place.x)) + dx, static_cast<int>(std::floor(place.y)) + dy, level};
                    const double off = std::hypot(n.x + 0.5 - static_cast<double>(place.x), n.y + 0.5 - static_cast<double>(place.y));
                    if (off < closest && map.inBounds(n) && map.walkable(n) && map.solids().cellState(n) != SolidCell::Full && regions.canReach(out.arrival, n)) {
                        closest = off;
                        place.cell = n;
                        found = true;
                    }
                }
            }
            if (found && (p.z < 1.0f || level != 0)) {
                out.stalls.push_back(std::move(place));
            }
            continue;
        }
        if ((works || lives || plays) && p.z < 1.0f && !cityGroundBehindCounter(map, out, place)) {
            continue;
        }
        if (plays) {
            place.action = p.action.substr(5);
            out.cast.push_back(std::move(place));
            continue;
        }
        if (serves) {  // the garrison's own (docs/design/garrison.md)
            double closest = p.seat > 0.0f ? 1.9 : 1.2;
            bool found = false;
            for (int dy = -2; dy <= 2; ++dy) {
                for (int dx = -2; dx <= 2; ++dx) {
                    const CellPos n{static_cast<int>(std::floor(place.x)) + dx, static_cast<int>(std::floor(place.y)) + dy, 0};
                    const double off = std::hypot(n.x + 0.5 - static_cast<double>(place.x), n.y + 0.5 - static_cast<double>(place.y));
                    const auto same = [&](const CrowdPlace& o) { return o.cell == n && o.action == p.action; };
                    if (off < closest && map.inBounds(n) && map.walkable(n) && map.solids().cellState(n) != SolidCell::Full &&
                        regions.canReach(out.arrival, n) && std::none_of(out.garrison.begin(), out.garrison.end(), same)) {
                        closest = off;
                        place.cell = n;
                        found = true;
                    }
                }
            }
            if (found) {
                if (p.seat <= 0.0f) {
                    place.x = static_cast<float>(place.cell.x) + 0.5f;
                    place.y = static_cast<float>(place.cell.y) + 0.5f;
                }
                out.garrison.push_back(std::move(place));
            }
            continue;
        }
        if (p.z > static_cast<float>(district::kRaisedZ) - 0.5f && p.z < static_cast<float>(district::kRaisedZ) + 0.5f) {
            place.cell.level = Map::kRaisedLevel;
        }
        if ((p.z < 1.0f || map.isRaised(place.cell)) && map.walkable(place.cell) && map.solids().cellState(place.cell) != SolidCell::Full && regions.canReach(out.arrival, place.cell)) {
            (works ? out.posts : lives ? out.homes : out.places).push_back(std::move(place));
        }
    }
    cityPresetPosts(defs, map, out);
    for (const auto& [piece, placed] : city.pieces) {
        if (piece.rfind("DX_Entry3", 0) != 0) {
            continue;  // the street doors of the houses, in whatever finish
        }
        for (const district::Instance& entry : placed) {
            const double a = entry.yaw / kCityGroundDeg;
            const double px = entry.x + ox + std::sin(a) * 1.3;  // the street is on its -Y side
            const double py = entry.y + oy - std::cos(a) * 1.3;
            const CellPos c{static_cast<int>(std::floor(px)), static_cast<int>(std::floor(py)), 0};
            if (entry.z < 1.0f && map.inBounds(c) && map.walkable(c) && map.solids().cellState(c) != SolidCell::Full && regions.canReach(out.arrival, c)) {
                out.doors.push_back(c);
            }
        }
    }
    if (ring.size() >= 2) {
        out.arena.centre = ring[0];
        for (const CellPos& c : corners) {
            if (std::hypot(c.x - ring[0].x, c.y - ring[0].y) >= 5.0) {
                out.arena.waiting.push_back(c);
            }
        }
    }
    if (out.places.empty()) {
        error = "the city has no place for its people";
        return false;
    }
    placeCityLandmarks(std::move(landmarks), in, map, out);
    return true;
}

}  // namespace colony
