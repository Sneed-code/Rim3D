// The table of venue types and what they share: ground kept clear, streets cut, common furniture.
#include "ColonySim/CityVenues.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <string>
#include <utility>
#include <vector>

#include "CityVenueKit.h"

namespace colony::district {

namespace {

struct VenueRow {
    VenueInfo info;
    void (*dress)(VenueSite&);
};

const std::vector<VenueRow>& venueTable() {
    static const std::vector<VenueRow> rows = {
        {{"Stadium", 66.0, 64.0, 8.0}, dressStadium},
        {{"Garrison", 29.0, 29.0, 8.0}, dressGarrison},
        {{"Station", 75.0, 20.0, 12.0}, dressStation},
        {{"Preset", 16.0, 16.0, 8.0}, dressPreset},  // the ground is the blueprint's own (venueGround)
    };
    return rows;
}

Box venueBox(const Venue& v, const VenueInfo& info, double slack) {
    return Box::fromCentre(v.x, v.y, v.yaw, info.halfWidth + slack, info.halfDepth + slack);
}

constexpr double kApproach = 9.0;  // metres of street kept free before a gate

// Poles, parked cars, bins and plants out of the way in, with the wires and light of what goes.
void clearApproach(const Venue& v, const VenueInfo& info, Output& out) {
    const Vec2 mid = Frame(v.x, v.y, v.yaw).at(0.0, -info.halfDepth - 0.5 * kApproach);
    const Box way = Box::fromCentre(mid.x, mid.y, v.yaw, info.halfGate, 0.5 * kApproach);
    std::vector<Vec2> gone;
    for (auto& [name, list] : out.pieces) {
        if (name.rfind("DX_Pavement", 0) == 0 || name.rfind("DX_Drain", 0) == 0) {
            continue;
        }
        std::erase_if(list, [&](const Instance& p) {
            const bool inWay = p.z < 1.0f && way.contains(p.x, p.y);
            if (inWay) {
                gone.push_back({p.x, p.y});
            }
            return inWay;
        });
    }
    const auto near = [&](double x, double y, double r) {
        return std::any_of(gone.begin(), gone.end(), [&](const Vec2& g) { return std::hypot(g.x - x, g.y - y) < r; });
    };
    std::erase_if(out.cables, [&](const Cable& c) { return near(c.ax, c.ay, 1.4) || near(c.bx, c.by, 1.4); });
    std::erase_if(out.lights, [&](const Light& l) { return near(l.x, l.y, 2.6); });
}

constexpr double kElbowRoom = 1.8;  // metres round a guard that passers-by keep

// Passers-by of the street (the first `streetFolk` people) who would walk into a guard at the gate.
void keepOffGuards(Output& out, std::size_t streetFolk) {
    std::vector<Vec2> guards;
    for (std::size_t i = streetFolk; i < out.people.size(); ++i) {
        if (out.people[i].action == "guard") {
            guards.push_back({out.people[i].x, out.people[i].y});
        }
    }
    const auto end = out.people.begin() + static_cast<std::ptrdiff_t>(streetFolk);
    const auto kept = std::remove_if(out.people.begin(), end, [&](const Person& p) {
        return std::any_of(guards.begin(), guards.end(), [&](const Vec2& g) { return std::hypot(g.x - p.x, g.y - p.y) < kElbowRoom; });
    });
    out.people.erase(kept, end);
}

}  // namespace

const std::vector<VenueInfo>& venueTypes() {
    static const std::vector<VenueInfo> all = [] {
        std::vector<VenueInfo> list;
        for (const VenueRow& r : venueTable()) {
            list.push_back(r.info);
        }
        return list;
    }();
    return all;
}

const VenueInfo* findVenue(const std::string& type) {
    for (const VenueInfo& i : venueTypes()) {
        if (i.type == type) {
            return &i;
        }
    }
    return nullptr;
}

bool venueGround(const Venue& v, VenueInfo& info) {
    const VenueInfo* const type = findVenue(v.type);
    if (type == nullptr) {
        return false;
    }
    info = *type;
    if (!v.preset.empty()) {
        info.halfWidth = 0.5 * v.wide + 1.0;
        info.halfDepth = 0.5 * (v.deep + v.street) + 1.0;
        info.halfGate = 0.5 * v.wide;
    }
    return true;
}

void keepPresets(Input& in, const std::vector<std::string>& there) {
    std::erase_if(in.venues, [&](const Venue& v) { return v.type == "Preset" && std::find(there.begin(), there.end(), v.preset) == there.end(); });
}

bool onVenue(const Venue& v, double x, double y, double slack) {
    VenueInfo info;
    return venueGround(v, info) && venueBox(v, info, slack).contains(x, y);
}

void VenueSite::paving(double x0, double x1, double y0, double y1) {
    const Frame& f = e.frame();
    const double mid = 0.5 * (y0 + y1);
    out.ribbons.push_back({"commons", static_cast<float>(y1 - y0), static_cast<int>(out.ribbons.size()), {f.at(x0, mid), f.at(x1, mid)}});
}

bool VenueSite::clear(double x, double y, double r) const {
    const Vec2 w = e.frame().at(x, y);
    return std::none_of(in.piers.begin(), in.piers.end(), [&](const Vec2& p) { return std::hypot(p.x - w.x, p.y - w.y) < r + 2.5; });
}

void VenueSite::palm(double x, double y, Rng& rng) {
    if (!clear(x, y, 1.5)) {
        return;
    }
    const double s = 0.50 + 0.12 * rng.unit();
    const std::string kind = std::to_string(pick(rng, 2));
    const double turn = 360.0 * rng.unit();
    e.piece("SM_CoconutPalm_grown_" + kind, x, y, 0.25, rng, turn, s, s, s);
    e.piece("DX_TrunkLamps" + kind, x, y, 0.25, rng, turn, s, s, s).lit = 1.0f;
    e.piece("DX_PlanterRing", x, y, 0.0, rng, 360.0 * rng.unit());
    e.light("lantern", x, y, 1.5, 2200, 26);
}

void VenueSite::stringLamps(Vec2 a, double za, Vec2 b, double zb, double sag, Rng& rng) {
    const double len = std::hypot(b.x - a.x, b.y - a.y);
    e.cable(a.x, a.y, za, b.x, b.y, zb, sag, 0.008);
    const int n = static_cast<int>(len / 1.1);
    for (int i = 1; i < n; ++i) {
        const double t = static_cast<double>(i) / n;
        e.piece("DX_StringBulb", a.x + (b.x - a.x) * t, a.y + (b.y - a.y) * t, za + (zb - za) * t - 4.0 * sag * t * (1.0 - t), rng).lit = 1.0f;
        if (i % 6 == 3) {
            e.light("bulb", a.x + (b.x - a.x) * t, a.y + (b.y - a.y) * t, za + (zb - za) * t - 4.0 * sag * t * (1.0 - t) - 0.1, 2300, 9);
        }
    }
}

void clearVenues(Input& in) {
    if (in.venues.empty()) {
        return;
    }
    // Towers and far house fronts that would stand on the ground.
    std::erase_if(in.plots, [&](const Plot& p) {
        return std::any_of(in.venues.begin(), in.venues.end(), [&](const Venue& v) { return onVenue(v, p.x, p.y, 0.5 * std::min(p.w, p.d)); });
    });
    std::vector<Street> kept;
    for (const Street& s : in.streets) {
        if (s.kind == "Expressway" || s.kind == "Edge") {
            kept.push_back(s);
            continue;
        }
        // Walk along the street; every stretch outside all the venues' ground becomes a street of its own.
        std::vector<std::vector<Vec2>> parts(1);
        const auto outside = [&](const Vec2& p) {
            return std::none_of(in.venues.begin(), in.venues.end(), [&](const Venue& v) { return onVenue(v, p.x, p.y, 0.5 * s.width); });
        };
        for (std::size_t k = 0; k + 1 < s.points.size(); ++k) {
            const Vec2 a = s.points[k];
            const Vec2 b = s.points[k + 1];
            const int n = std::max(1, static_cast<int>(std::ceil(std::hypot(b.x - a.x, b.y - a.y))));
            for (int i = k == 0 ? 0 : 1; i <= n; ++i) {
                const double t = static_cast<double>(i) / n;
                const Vec2 p{a.x + (b.x - a.x) * t, a.y + (b.y - a.y) * t};
                std::vector<Vec2>& now = parts.back();
                if (outside(p)) {
                    // Only corners and ends count: a metre step in between moves the last point on.
                    if (now.size() >= 2 && i > 1) {
                        now.back() = p;
                    } else {
                        now.push_back(p);
                    }
                } else if (!now.empty()) {
                    parts.emplace_back();
                }
            }
        }
        if (parts.size() == 1) {
            kept.push_back(s);  // untouched, with its own points
            continue;
        }
        int index = 0;
        for (std::vector<Vec2>& pts : parts) {
            if (pts.size() >= 2 && std::hypot(pts.back().x - pts.front().x, pts.back().y - pts.front().y) > 8.0) {
                Street part = s;
                part.id += "." + std::to_string(index++);
                part.points = std::move(pts);
                kept.push_back(std::move(part));
            }
        }
    }
    in.streets = std::move(kept);
}

void dressVenues(const Input& in, Output& out, std::uint64_t seed) {
    // Wires strung from house to house don't cross the open middle of a venue.
    std::erase_if(out.cables, [&](const Cable& c) {
        return std::any_of(in.venues.begin(), in.venues.end(), [&](const Venue& v) {
            return onVenue(v, 0.5 * (c.ax + c.bx), 0.5 * (c.ay + c.by)) || onVenue(v, 0.75 * c.ax + 0.25 * c.bx, 0.75 * c.ay + 0.25 * c.by) ||
                   onVenue(v, 0.25 * c.ax + 0.75 * c.bx, 0.25 * c.ay + 0.75 * c.by);
        });
    });
    const std::size_t streetFolk = out.people.size();
    for (const Venue& v : in.venues) {
        VenueInfo info;
        for (const VenueRow& r : venueTable()) {
            if (r.info.type == v.type && venueGround(v, info)) {
                clearApproach(v, info, out);
                VenueSite site{v, info, in, out, Emit(out, Frame(v.x, v.y, v.yaw)), seed};
                r.dress(site);
            }
        }
    }
    keepOffGuards(out, streetFolk);
}

}  // namespace colony::district
