// The city's named places one can fast travel to (Rules/CityLandmarks.json, docs/design/fast-travel.md): where each lies on its
// district's map, and the open ground before it that one arrives on.
#include "ColonySim/CityLandmarks.h"

#include "ColonySim/CityVenues.h"
#include "ColonySim/Defs.h"
#include "ColonySim/Map.h"
#include "ColonySim/Regions.h"

#include <algorithm>
#include <cmath>
#include <utility>

namespace colony {

namespace {

constexpr double kLandmarkDeg = 57.29577951308232;
constexpr double kLandmarkAhead = 4.0;     // metres before its front one arrives
constexpr double kLandmarkSearch = 60.0;   // and no further from there than this
constexpr double kLandmarkTrackM = 6.0;    // clear of the trains

double landmarkToLine(const std::vector<district::Vec2>& points, double x, double y) {
    double best = 1.0e9;
    for (std::size_t i = 1; i < points.size(); ++i) {
        const double dx = points[i].x - points[i - 1].x;
        const double dy = points[i].y - points[i - 1].y;
        const double t = std::clamp(((x - points[i - 1].x) * dx + (y - points[i - 1].y) * dy) / std::max(1.0e-6, dx * dx + dy * dy), 0.0, 1.0);
        best = std::min(best, std::hypot(points[i - 1].x + t * dx - x, points[i - 1].y + t * dy - y));
    }
    return best;
}

}  // namespace

float CityLandmark::distance(float px, float py) const {
    const float a = yaw / static_cast<float>(kLandmarkDeg);
    const float dx = px - x;
    const float dy = py - y;
    const float across = std::max(0.0f, std::fabs(dx * std::cos(a) + dy * std::sin(a)) - halfWidth);
    const float along = std::max(0.0f, std::fabs(dy * std::cos(a) - dx * std::sin(a)) - halfDepth);
    return std::hypot(across, along);
}

std::vector<CityLandmark> planCityLandmarks(const DefDatabase& defs, const std::string& scene, const district::Input& in, double ox, double oy) {
    std::vector<CityLandmark> marks;
    const Def* rules = defs.find("Rules", "CityLandmarks");
    for (std::size_t i = 0; rules != nullptr && i < rules->count("landmarks"); ++i) {
        const std::string at = "landmarks." + std::to_string(i) + ".";
        if (rules->text((at + "scene").c_str()) != scene) {
            continue;
        }
        CityLandmark mark;
        mark.id = rules->text((at + "id").c_str());
        mark.name = rules->text((at + "name").c_str(), mark.id);
        if (rules->flag((at + "square").c_str())) {  // where the district's square is, its map knows: placeCityLandmarks
            mark.cell = CellPos{-1, -1, -1};
            mark.halfWidth = mark.halfDepth = static_cast<float>(rules->number((at + "reach").c_str(), 25.0));
            marks.push_back(std::move(mark));
            continue;
        }
        const std::string venue = rules->text((at + "venue").c_str());
        const std::string plot = rules->text((at + "plot").c_str());
        const auto v = std::find_if(in.venues.begin(), in.venues.end(), [&](const district::Venue& o) { return !venue.empty() && o.id == venue; });
        const auto p = std::find_if(in.plots.begin(), in.plots.end(), [&](const district::Plot& o) { return !plot.empty() && o.id == plot; });
        double x = 0.0;
        double y = 0.0;
        if (district::VenueInfo ground; v != in.venues.end() && district::venueGround(*v, ground)) {
            x = v->x;
            y = v->y;
            mark.yaw = static_cast<float>(v->yaw);
            mark.halfWidth = static_cast<float>(ground.halfWidth);
            mark.halfDepth = static_cast<float>(ground.halfDepth);
        } else if (p != in.plots.end()) {
            x = p->x;
            y = p->y;
            mark.yaw = static_cast<float>(p->yaw);
            mark.halfWidth = static_cast<float>(p->w * 0.5);
            mark.halfDepth = static_cast<float>(p->d * 0.5);
        } else {
            continue;
        }
        const double a = static_cast<double>(mark.yaw) / kLandmarkDeg;
        const double ahead = static_cast<double>(mark.halfDepth) + kLandmarkAhead;  // its front looks along its own -Y
        mark.x = static_cast<float>(x + ox);
        mark.y = static_cast<float>(y + oy);
        mark.cell = CellPos{static_cast<int>(std::floor(x + ox + ahead * std::sin(a))), static_cast<int>(std::floor(y + oy - ahead * std::cos(a))), 0};
        marks.push_back(std::move(mark));
    }
    return marks;
}

void placeCityLandmarks(std::vector<CityLandmark> marks, const district::Input& in, Map& map, CityGround& out) {
    Regions& regions = map.regions();
    const auto open = [&](CellPos c) {
        if (!map.inBounds(c) || !map.walkable(c) || map.solids().cellState(c) != SolidCell::Clear || !regions.canReach(out.arrival, c)) {
            return false;
        }
        int round = 0;
        for (int dy = -1; dy <= 1; ++dy) {
            for (int dx = -1; dx <= 1; ++dx) {
                const CellPos n{c.x + dx, c.y + dy, 0};
                round += map.inBounds(n) && map.walkable(n) && map.solids().cellState(n) == SolidCell::Clear ? 1 : 0;
            }
        }
        if (round < 9) {
            return false;
        }
        const double x = c.x + 0.5;
        const double y = c.y + 0.5;
        for (const RailRoute& route : out.rail.routes) {
            for (std::size_t i = 0; i < route.x.size(); ++i) {
                if (std::hypot(static_cast<double>(route.x[i]) - x, static_cast<double>(route.y[i]) - y) < kLandmarkTrackM) {
                    return false;
                }
            }
        }
        for (const district::Room& room : out.rooms) {  // not in somebody's shop
            if (std::hypot(room.x - x, room.y - y) < 2.0 + room.d) {
                const double a = room.yaw / kLandmarkDeg;
                const double deep = -(x - room.x) * std::sin(a) + (y - room.y) * std::cos(a);
                if (deep > -0.5) {
                    return false;
                }
            }
        }
        return true;
    };
    const auto onRoad = [&](CellPos c) {
        return std::any_of(in.streets.begin(), in.streets.end(), [&](const district::Street& s) {
            return s.kind != "Market" && landmarkToLine(s.points, c.x + 0.5 - static_cast<double>(out.originX), c.y + 0.5 - static_cast<double>(out.originY)) < s.width * 0.5;
        });
    };
    for (CityLandmark& mark : marks) {
        if (mark.cell.level < 0) {  // the square
            mark.cell = out.arrival;
            mark.x = static_cast<float>(out.arrival.x) + 0.5f;
            mark.y = static_cast<float>(out.arrival.y) + 0.5f;
        }
        if (!map.inBounds(mark.cell)) {
            continue;  // off this map: an old save's smaller one
        }
        const CellPos want = mark.cell;
        const int reach = static_cast<int>(kLandmarkSearch);
        bool found = false;
        // Off the road if that is hardly further, else wherever there is room.
        for (const bool dry : {true, false}) {
            double best = dry ? 20.0 * 20.0 : kLandmarkSearch * kLandmarkSearch;
            for (int dy = -reach; dy <= reach && !(found && !dry); ++dy) {
                for (int dx = -reach; dx <= reach; ++dx) {
                    const double d = static_cast<double>(dx * dx + dy * dy);
                    const CellPos c{want.x + dx, want.y + dy, 0};
                    if (d < best && open(c) && !(dry && onRoad(c))) {
                        best = d;
                        mark.cell = c;
                        found = true;
                    }
                }
            }
            if (found) {
                break;
            }
        }
        if (found) {
            out.landmarks.push_back(std::move(mark));
        }
    }
}

}  // namespace colony
