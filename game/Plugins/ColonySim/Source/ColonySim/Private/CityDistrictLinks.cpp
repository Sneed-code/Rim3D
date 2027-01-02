// Where the world's roads and railways come into a district, and the way they take through it (docs/design/city-estates.md
// "At the edge"). A road runs in to the nearest good street. A railway goes over the city on a viaduct: of many smooth bows
// between its two sides the one that costs the fewest buildings is taken, high enough over every raised road it crosses.
#include "CityDistrictEmit.h"
#include "ColonySim/CityVenues.h"
#include "CityDistrictLots.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <iterator>
#include <limits>

namespace colony::district {

namespace {

constexpr double kLinkDeg = 57.29577951308232;
constexpr double kLinkOutside = 40.0;     // a road is laid this far past the map, to be seen going on
constexpr double kLinkReach = 190.0;      // and looks for a street this far in
constexpr double kLinkSpire = 60.0;       // storeys: such a tower stands whatever crosses it
constexpr double kLinkSpireReach = 125.0; // metres from the middle of such a tower's model to its foot
constexpr double kLinkSpireNear = 200.0;  // from the middle: as far as one can walk, and a little
constexpr double kLinkSpireCost = 5000.0; // of a metre through it: no line goes there while there is any other way
constexpr double kLinkLandmark = 8.0;     // what a metre through a place with a hall or a great machine on it costs
constexpr double kLinkStep = 2.0;         // metres between two points of a line (kRailStepM)
constexpr double kLinkUnder = 1.6;        // metres of girder under the top of the rails
constexpr double kLinkTrain = 6.0;        // and of train and wires over it
constexpr double kLinkTooTight = 1.0e6;  // a metre of bend under the least: rather through anything
constexpr double kLinkNoWay = 1.0e9;
constexpr double kLinkNarrow = 7.5;       // a pier would close a street under this width
constexpr double kLinkStationEnd = kStationOwnM;  // from a station's middle to where its lines begin to climb
constexpr double kLinkStationZ = 0.2;     // its rails over the street
constexpr double kLinkLow = 1000.0;       // a metre too low over a raised road
constexpr double kLinkBend = 70.0;        // the radius below which a bend costs
constexpr const char* kLinkTall[] = {"_grown_", "Mangrove", "_Lamp", "StreetLamp", "StreetLight", "PedestrianLamp", "Pole_Utility", "SignalMast", "Sign_Overhead", "_Mast", "Flag"};  // kinds of pieces that reach a viaduct

struct LinkSide {
    Vec2 at;
    Vec2 in;  // straight into the map
};

double linkFar(Vec2 a, Vec2 b) { return std::hypot(a.x - b.x, a.y - b.y); }

// The sides as World::kNeighbourDx/Dy number them: 2 east, 6 west, 7 0 1 north, 3 4 5 south.
LinkSide linkSide(const LinkAsk& ask, Vec2 focus, int dir, double cross) {
    const double half = ask.size * 0.5;
    const double along = (std::clamp(cross, 0.04, 0.96) - 0.5) * ask.size;
    if (dir == 2 || dir == 6) {
        const double out = dir == 2 ? 1.0 : -1.0;
        return {{focus.x + out * half, focus.y + along}, {-out, 0.0}};
    }
    const double out = dir == 7 || dir == 0 || dir == 1 ? -1.0 : 1.0;
    return {{focus.x + along, focus.y + out * half}, {0.0, -out}};
}

// What a straight stretch of a way takes from the city.
class LinkCost {
public:
    LinkCost(const Input& in, const Rules& rules, double reach) : in_(in) {
        const Vec2 focus = rules.focus;
        for (const Plot& p : in.plots) {
            if (std::hypot(p.x - focus.x, p.y - focus.y) < reach) {
                const bool spire = p.storeys >= kLinkSpire;
                const double foot = spire ? kLinkSpireReach * spireScale(p, rules) : 0.0;
                const Box box = Box::fromCentre(p.x, p.y, p.yaw, std::max(foot, p.w * 0.5), std::max(foot, p.d * 0.5));
                plots_.push_back({box, spire ? kLinkSpireCost : 1.0 + 0.25 * p.storeys + (landmark(p, rules) ? kLinkLandmark : 0.0), std::hypot(box.hx, box.hy)});
            }
        }
    }
    double of(Vec2 a, Vec2 b, double halfWidth) const {
        const double len = linkFar(a, b);
        const Box strip = Box::fromCentre((a.x + b.x) * 0.5, (a.y + b.y) * 0.5, std::atan2(b.y - a.y, b.x - a.x) * kLinkDeg, len * 0.5, halfWidth);
        const double reach = std::hypot(len * 0.5, halfWidth);
        double cost = 0.0;
        for (const Taken& t : plots_) {
            if (std::hypot(t.box.cx - strip.cx, t.box.cy - strip.cy) < reach + t.radius && t.box.overlaps(strip, 0.0)) {
                cost += len * t.cost;
            }
        }
        return cost;
    }
    double piers(Vec2 a, Vec2 b, double halfWidth) const {
        const double len = linkFar(a, b);
        const Box strip = Box::fromCentre((a.x + b.x) * 0.5, (a.y + b.y) * 0.5, std::atan2(b.y - a.y, b.x - a.x) * kLinkDeg, len * 0.5, halfWidth + 1.2);
        double cost = 0.0;
        for (const Vec2& p : in_.piers) {
            cost += strip.contains(p.x, p.y) ? 150.0 : 0.0;
        }
        return cost;
    }

private:
    static bool landmark(const Plot& p, const Rules& rules) {
        const auto own = rules.character.plots.find(p.type);
        if (own == rules.character.plots.end() || own->second.rfind("ground:", 0) != 0) {
            return false;
        }
        const std::string kind = own->second.substr(7);
        const auto rule = rules.character.grounds.find(kind);
        return kind == "commons" || (rule != rules.character.grounds.end() && !rule->second.set.empty());
    }
    struct Taken {
        Box box;
        double cost = 0.0;    // of a metre through it
        double radius = 0.0;
    };
    const Input& in_;
    std::vector<Taken> plots_;
};

double linkWater(const Input& in, Vec2 a, Vec2 b) {
    const double len = linkFar(a, b);
    double wet = 0.0;
    for (double s = 2.0; s < len; s += 4.0) {
        const Vec2 p{a.x + (b.x - a.x) * s / len, a.y + (b.y - a.y) * s / len};
        bool inside = false;
        for (const std::vector<Vec2>& poly : in.water) {
            for (std::size_t i = 0, j = poly.size() - 1; i < poly.size(); j = i++) {
                if ((poly[i].y > p.y) != (poly[j].y > p.y) && p.x < (poly[j].x - poly[i].x) * (p.y - poly[i].y) / (poly[j].y - poly[i].y) + poly[i].x) {
                    inside = !inside;
                }
            }
        }
        wet += inside ? 4.0 : 0.0;
    }
    return wet;
}

bool linkGoodStreet(const Street& s, double least) { return s.width >= least && s.kind != "Expressway" && s.kind != "Edge" && s.kind != "Market" && s.points.size() > 1; }

// The road from one side of the map to a street at least so wide; empty when a street runs out right there already (`there`),
// or none is near.
std::vector<Vec2> linkRoad(const Input& in, const LinkCost& cost, const LinkSide& side, double width, double least, bool& there) {
    double best = std::numeric_limits<double>::max();
    std::vector<Vec2> way;
    const Vec2 out{side.at.x - side.in.x * kLinkOutside, side.at.y - side.in.y * kLinkOutside};
    for (const Street& s : in.streets) {
        if (!linkGoodStreet(s, least)) {
            continue;
        }
        for (std::size_t k = 0; k + 1 < s.points.size(); ++k) {
            const Vec2 a = s.points[k];
            const Vec2 b = s.points[k + 1];
            const double len = linkFar(a, b);
            if (len < 0.5) {
                continue;
            }
            const Vec2 u{(b.x - a.x) / len, (b.y - a.y) / len};
            const int steps = std::max(1, static_cast<int>(len / 6.0));
            for (int i = 0; i <= steps; ++i) {
                const Vec2 to{a.x + (b.x - a.x) * i / steps, a.y + (b.y - a.y) * i / steps};
                const double deep = (to.x - side.at.x) * side.in.x + (to.y - side.at.y) * side.in.y;
                const double aside = std::fabs(-(to.x - side.at.x) * side.in.y + (to.y - side.at.y) * side.in.x);
                const double along = std::fabs(u.x * side.in.x + u.y * side.in.y);
                if (std::fabs(deep) < 6.0 && aside < width * 0.5 + 2.0 && along > 0.8) {
                    there = true;
                    return {};
                }
                if (deep < 8.0 || deep > kLinkReach || aside > kLinkReach) {
                    continue;
                }
                for (const double straight : {0.0, 0.35, 0.7}) {  // in from the edge, then across to the street
                    const Vec2 bend{side.at.x + side.in.x * deep * straight, side.at.y + side.in.y * deep * straight};
                    const double slant = linkFar(bend, to);
                    double price = deep * straight + slant + 0.8 * aside + (1.0 - along) * 6.0;
                    if (price >= best) {
                        continue;
                    }
                    price += 6.0 * (linkWater(in, side.at, bend) + linkWater(in, bend, to));
                    if (price >= best) {
                        continue;
                    }
                    price += 0.5 * (cost.of(side.at, bend, width * 0.5) + cost.of(bend, to, width * 0.5)) + cost.piers(side.at, bend, width * 0.5) +
                             cost.piers(bend, to, width * 0.5);
                    if (price < best) {
                        best = price;
                        way = straight > 0.0 ? std::vector<Vec2>{out, side.at, bend, to} : std::vector<Vec2>{out, side.at, to};
                    }
                }
            }
        }
    }
    return way;
}

Vec2 linkBow(Vec2 a, Vec2 pullA, Vec2 pullB, Vec2 b, double t) {
    const double u = 1.0 - t;
    const double k0 = u * u * u;
    const double k1 = 3.0 * u * u * t;
    const double k2 = 3.0 * u * t * t;
    const double k3 = t * t * t;
    return {k0 * a.x + k1 * pullA.x + k2 * pullB.x + k3 * b.x, k0 * a.y + k1 * pullA.y + k2 * pullB.y + k3 * b.y};
}

double linkTightest(const std::vector<Vec2>& p) {  // the smallest radius of a bend
    double least = 1.0e9;
    for (std::size_t i = 1; i + 1 < p.size(); ++i) {
        const double ax = p[i].x - p[i - 1].x;
        const double ay = p[i].y - p[i - 1].y;
        const double bx = p[i + 1].x - p[i].x;
        const double by = p[i + 1].y - p[i].y;
        const double turn = std::fabs(std::atan2(ax * by - ay * bx, ax * bx + ay * by));
        if (turn > 1.0e-6) {
            least = std::min(least, std::hypot(bx, by) / turn);
        }
    }
    return least;
}

struct LinkBow {
    double cost = kLinkNoWay;
    std::vector<Vec2> points;
};

using LinkCurve = std::vector<std::array<Vec2, 4>>;  // one bow after another

std::vector<Vec2> linkSample(const LinkCurve& curve, int each) {
    std::vector<Vec2> p{curve.front()[0]};
    for (const std::array<Vec2, 4>& c : curve) {
        for (int i = 1; i <= each; ++i) {
            p.push_back(linkBow(c[0], c[1], c[2], c[3], static_cast<double>(i) / static_cast<double>(each)));
        }
    }
    return p;
}

LinkBow linkBestBow(const LinkCost& cost, const LinkSide& from, const LinkSide& to, double halfWidth) {
    double least = std::numeric_limits<double>::max();
    LinkCurve best;
    const double far = linkFar(from.at, to.at);
    const Vec2 u{(to.at.x - from.at.x) / std::max(far, 1.0), (to.at.y - from.at.y) / std::max(far, 1.0)};
    const auto weigh = [&](LinkCurve curve) {
        const std::vector<Vec2> p = linkSample(curve, 40 / static_cast<int>(curve.size()));
        const double tight = linkTightest(p);
        double price = tight < kLinkBend ? (kLinkBend - tight) * kLinkTooTight : 0.0;
        for (std::size_t i = 1; i < p.size() && price < least; ++i) {
            price += linkFar(p[i - 1], p[i]) * 0.5 + cost.of(p[i - 1], p[i], halfWidth);
        }
        if (price < least) {
            least = price;
            best = std::move(curve);
        }
    };
    const auto off = [](Vec2 a, Vec2 dir, double by) { return Vec2{a.x + dir.x * by, a.y + dir.y * by}; };
    for (const double pa : {0.2, 0.35, 0.5, 0.7, 0.9}) {  // one bow
        for (const double pb : {0.2, 0.35, 0.5, 0.7, 0.9}) {
            weigh({{from.at, off(from.at, from.in, far * pa), off(to.at, to.in, far * pb), to.at}});
        }
    }
    for (int side = -6; side <= 6; ++side) {  // two, by a place beside the straight line
        for (const double lean : {-0.8, -0.5, -0.2, 0.0, 0.2, 0.5, 0.8}) {
            const double by = side * 0.06 * far;
            const Vec2 mid{(from.at.x + to.at.x) * 0.5 - u.y * by, (from.at.y + to.at.y) * 0.5 + u.x * by};
            const Vec2 along{u.x * std::cos(lean) - u.y * std::sin(lean), u.x * std::sin(lean) + u.y * std::cos(lean)};
            for (const double pull : {0.16, 0.24}) {
                const double k = pull * far;
                weigh({{from.at, off(from.at, from.in, k), off(mid, along, -k), mid}, {mid, off(mid, along, k), off(to.at, to.in, k), to.at}});
            }
        }
    }
    LinkBow out;
    if (!best.empty()) {
        out.cost = least;
        out.points = linkSample(best, 200);
    }
    return out;
}

std::vector<Vec2> linkEven(const std::vector<Vec2>& p) {  // a point every kLinkStep, or a hair more or less
    std::vector<double> at{0.0};
    for (std::size_t i = 1; i < p.size(); ++i) {
        at.push_back(at.back() + linkFar(p[i - 1], p[i]));
    }
    const int count = std::max(1, static_cast<int>(std::lround(at.back() / kLinkStep)));
    std::vector<Vec2> out;
    std::size_t k = 1;
    for (int i = 0; i <= count; ++i) {
        const double s = at.back() * i / count;
        while (k + 1 < at.size() && at[k] < s) {
            ++k;
        }
        const double t = std::clamp((s - at[k - 1]) / std::max(1.0e-6, at[k] - at[k - 1]), 0.0, 1.0);
        out.push_back({p[k - 1].x + (p[k].x - p[k - 1].x) * t, p[k - 1].y + (p[k].y - p[k - 1].y) * t});
    }
    return out;
}

// Raises what lies beside a high place until it is nowhere too steep.
void linkEase(std::vector<double>& z, const LinkAsk& ask) {
    const double rise = ask.railSlope * kLinkStep;
    for (std::size_t i = 1; i < z.size(); ++i) {
        z[i] = std::max(z[i], z[i - 1] - rise);
    }
    for (std::size_t i = z.size() - 1; i > 0; --i) {
        z[i - 1] = std::max(z[i - 1], z[i] - rise);
    }
}

// Which points have a pier: one beat for the whole line, the one that puts the fewest in streets. None stands on a boardwalk or a
// lane, or goes through a raised road; the girders reach over it. In a wide street it may.
std::vector<int> linkPiers(const Input& in, const std::vector<Vec2>& p, std::size_t first) {
    std::vector<Box> never;
    std::vector<Box> rather;
    for (const Street& s : in.streets) {
        for (std::size_t k = 1; k < s.points.size() && s.kind != "Expressway" && s.kind != "Edge"; ++k) {
            const Vec2 a = s.points[k - 1];
            const Vec2 b = s.points[k];
            (s.width < kLinkNarrow ? never : rather).push_back(Box::fromCentre((a.x + b.x) * 0.5, (a.y + b.y) * 0.5, std::atan2(b.y - a.y, b.x - a.x) * kLinkDeg,
                                                                              linkFar(a, b) * 0.5 + 1.0, s.width * 0.5 + 0.5));
        }
    }
    for (const DeckSpan& d : in.decks) {
        never.push_back(Box::fromCentre(d.x, d.y, d.yaw, d.length * 0.5 + 0.5, d.width * 0.5 + 0.5));
    }
    const auto hit = [](const std::vector<Box>& list, const Box& pier) { return std::any_of(list.begin(), list.end(), [&](const Box& b) { return b.overlaps(pier, 0.0); }); };
    std::vector<int> best;
    double least = std::numeric_limits<double>::max();
    for (std::size_t beat = 1; beat <= kLinkPierEvery; ++beat) {
        double cost = 0.0;
        std::vector<int> stand;
        for (std::size_t i = first + beat; i < p.size(); i += kLinkPierEvery) {
            const Box pier = Box::fromCentre(p[i].x, p[i].y, std::atan2(p[i].y - p[i - 1].y, p[i].x - p[i - 1].x) * kLinkDeg, 0.8, 3.4);
            if (hit(never, pier)) {
                cost += 5.0;
                continue;
            }
            cost += hit(rather, pier) ? 1.0 : 0.0;
            stand.push_back(static_cast<int>(i));
        }
        if (cost < least) {
            least = cost;
            best = std::move(stand);
        }
    }
    return best;
}

// How high the rails are at every point: over the streets, and over each raised road or beam near by, never steeper than allowed.
std::vector<double> linkHeights(const Input& in, const std::vector<Vec2>& p, const LinkAsk& ask, double first) {
    std::vector<double> z(p.size(), ask.railHigh);
    z.front() = std::max(z.front(), first);
    for (const std::vector<DeckSpan>* list : {&in.decks, &in.tracks}) {
        for (const DeckSpan& d : *list) {
            const Box b = Box::fromCentre(d.x, d.y, d.yaw, d.length * 0.5 + ask.railWidth * 0.5, d.width * 0.5 + ask.railWidth * 0.5);
            for (std::size_t i = 0; i < p.size(); ++i) {
                if (b.contains(p[i].x, p[i].y)) {
                    z[i] = std::max(z[i], d.z + ask.railOver);
                }
            }
        }
    }
    linkEase(z, ask);
    for (int pass = 0; pass < 2; ++pass) {  // rounds the crests; railOver has the room for it
        const std::vector<double> was = z;
        for (std::size_t i = 0; i < z.size(); ++i) {
            double sum = 0.0;
            const std::size_t reach = std::min<std::size_t>({8, i, z.size() - 1 - i});
            for (std::size_t j = i - reach; j <= i + reach; ++j) {
                sum += was[j];
            }
            z[i] = sum / static_cast<double>(2 * reach + 1);
        }
    }
    return z;
}

// How many metres of a line are too low over a raised road when it may only climb from `from` at its beginning and must be down at
// the edge again.
double linkTooLow(const Input& in, const std::vector<Vec2>& p, const LinkAsk& ask, double from) {
    std::vector<double> at{0.0};
    for (std::size_t i = 1; i < p.size(); ++i) {
        at.push_back(at.back() + linkFar(p[i - 1], p[i]));
    }
    double low = 0.0;
    for (std::size_t i = 1; i < p.size(); ++i) {
        const double most = std::min(kLinkStationZ + ask.railSlope * (from + at[i]), ask.railHigh + ask.railSlope * (at.back() - at[i]));
        for (const DeckSpan& d : in.decks) {
            if (d.z + ask.railOver > most + 0.5 && Box::fromCentre(d.x, d.y, d.yaw, d.length * 0.5 + ask.railWidth * 0.5, d.width * 0.5 + ask.railWidth * 0.5).contains(p[i].x, p[i].y)) {
                low += at[i] - at[i - 1];
                break;
            }
        }
    }
    return low;
}

// From a station's rails in the street to a side of the map: first along that street, then off over the houses where that costs least.
bool linkFromStation(const Input& in, const LinkCost& cost, const LinkAsk& ask, const LinkAsk::Line& want, Vec2 focus, const LinkSide& to, double halfWidth, Links::Line& line) {
    double least = kLinkNoWay;
    LinkBow best;
    std::size_t along = 0;
    for (const bool back : {false, true}) {
        const double sign = back ? -1.0 : 1.0;
        const Vec2 dir{std::cos(want.yaw / kLinkDeg) * sign, std::sin(want.yaw / kLinkDeg) * sign};
        const auto at = [&](std::size_t i) {
            const double s = kLinkStationEnd + static_cast<double>(i) * kLinkStep;
            return Vec2{want.middle.x + dir.x * s, want.middle.y + dir.y * s};
        };
        for (std::size_t i = 0;; i += 10) {
            const Vec2 a = at(i);
            if (std::max(std::fabs(a.x - focus.x), std::fabs(a.y - focus.y)) > ask.size * 0.5 - 40.0) {
                break;
            }
            LinkBow one = linkBestBow(cost, {a, dir}, to, halfWidth);
            one.cost += static_cast<double>(i) * kLinkStep * 0.5;
            if (one.points.size() > 1 && one.cost < least) {
                one.cost += linkTooLow(in, one.points, ask, static_cast<double>(i) * kLinkStep) * kLinkLow;
            }
            if (one.points.size() > 1 && one.cost < least) {
                least = one.cost;
                best = std::move(one);
                along = i;
                line.back = back;
            }
        }
    }
    if (best.points.size() < 2) {
        return false;
    }
    const double sign = line.back ? -1.0 : 1.0;
    line.station = true;
    line.out = kLinkStationEnd;
    for (std::size_t i = 0; i < along; ++i) {
        const double s = (kLinkStationEnd + static_cast<double>(i) * kLinkStep) * sign;
        line.points.push_back({want.middle.x + std::cos(want.yaw / kLinkDeg) * s, want.middle.y + std::sin(want.yaw / kLinkDeg) * s});
    }
    const std::vector<Vec2> bow = linkEven(best.points);
    line.points.insert(line.points.end(), bow.begin(), bow.end());
    return true;
}

}  // namespace

Links planLinks(const Input& plan, const Rules& given, const LinkAsk& ask, const PieceBook& book) {
    Links out;
    planSeams(plan, given, ask, out);
    Rules rules = given;
    rules.wholeTile = out.wholeTile;
    Input in = plan;  // the boulevards are streets too: roads run into them, and no pier stands in their crossings
    in.streets.insert(in.streets.end(), out.roads.begin(), out.roads.end());
    clearSeams(in, rules, out);
    const LinkCost cost(in, rules, ask.size);
    for (const auto& [name, info] : book) {
        std::copy(std::begin(info.box), std::end(info.box), std::begin(out.sizes[name].box));
        std::copy(std::begin(info.foot), std::end(info.foot), std::begin(out.sizes[name].foot));
        out.sizes[name].wears = info.wears;
        out.sizes[name].fitted = info.fitted;
    }
    for (const LinkAsk::Line& want : ask.rails) {
        if ((want.from < 0 && !want.station) || want.to < 0 || want.from == want.to) {
            continue;  // no line ends in the open city: that takes a station (Venue "Station")
        }
        const double half = ask.railWidth * 0.5 + 2.0;
        const LinkSide from = linkSide(ask, rules.focus, std::max(want.from, 0), want.fromCross);
        const LinkSide to = linkSide(ask, rules.focus, want.to, want.toCross);
        Links::Line line;
        line.from = want.from;
        line.to = want.to;
        const auto shared = std::find_if(out.lines.begin(), out.lines.end(), [&](const Links::Line& l) { return l.from == want.from && !want.station; });
        LinkBow best;
        std::size_t cut = 0;
        if (want.station) {
            if (!linkFromStation(in, cost, ask, want, rules.focus, to, half, line)) {
                continue;
            }
        } else if (shared == out.lines.end()) {
            best = linkBestBow(cost, from, to, half);
        } else {  // the same way in, and off it at a switch
            for (const std::size_t at : {20u, 40u, 60u}) {
                if (at + 1 >= shared->points.size()) {
                    continue;
                }
                const Vec2 a = shared->points[at];
                const Vec2 b = shared->points[at + 1];
                const double len = std::max(linkFar(a, b), 1.0e-6);
                LinkBow one = linkBestBow(cost, {a, {(b.x - a.x) / len, (b.y - a.y) / len}}, to, half);
                if (cut == 0 || one.cost < best.cost) {
                    best = std::move(one);
                    cut = at;
                }
            }
        }
        if (!want.station) {
            if (best.points.size() < 2) {
                continue;
            }
            line.points = linkEven(best.points);
        }
        line.z = linkHeights(in, line.points, ask, cut > 0 ? shared->z[cut] : 0.0);
        if (want.station) {
            for (std::size_t i = 0; i < line.z.size(); ++i) {  // up from the street
                line.z[i] = std::min({line.z[i], kLinkStationZ + ask.railSlope * kLinkStep * static_cast<double>(i),
                                      ask.railHigh + ask.railSlope * kLinkStep * static_cast<double>(line.z.size() - 1 - i)});
            }
            for (const Links::Line& l : out.lines) {  // as long as it is another's way, that one lays it
                std::size_t same = 0;
                while (l.station && l.back == line.back && same < std::min(l.points.size(), line.points.size()) && linkFar(l.points[same], line.points[same]) < 0.05) {
                    ++same;
                }
                line.ownFrom = std::max(line.ownFrom, static_cast<int>(same));
            }
        }
        if (cut > 0) {
            shared->z[cut] = line.z.front();  // the way in comes up to it
            linkEase(shared->z, ask);
            line.points.insert(line.points.begin(), shared->points.begin(), shared->points.begin() + static_cast<std::ptrdiff_t>(cut));
            line.z.insert(line.z.begin(), shared->z.begin(), shared->z.begin() + static_cast<std::ptrdiff_t>(cut));
            line.ownFrom = static_cast<int>(cut);
        }
        const std::size_t first = static_cast<std::size_t>(line.ownFrom);
        for (std::size_t i = first; i + 1 < line.points.size(); i += 4) {  // houses keep clear of it
            const std::size_t j = std::min(i + 4, line.points.size() - 1);
            const Vec2 a = line.points[i];
            const Vec2 b = line.points[j];
            out.beams.push_back({(a.x + b.x) * 0.5, (a.y + b.y) * 0.5, std::atan2(b.y - a.y, b.x - a.x) * kLinkDeg, linkFar(a, b), ask.railWidth, line.z[i], kLinkRailId, false});
        }
        const auto goesOn = [&](const LinkSide& side, double z) {  // houses past the map's edge leave it room too
            out.beams.push_back({side.at.x - side.in.x * kLinkOutside * 0.5, side.at.y - side.in.y * kLinkOutside * 0.5, std::atan2(side.in.y, side.in.x) * kLinkDeg,
                                 kLinkOutside, ask.railWidth, z, kLinkRailId, false});
        };
        if (cut == 0 && !want.station) {
            goesOn(from, line.z.front());
        }
        goesOn(to, line.z.back());
        line.piers = linkPiers(in, line.points, first);
        std::erase_if(line.piers, [&](int i) { return line.z[static_cast<std::size_t>(i)] < kLinkRampM; });  // there it is a ramp
        for (std::size_t i = first; i < line.points.size() && line.z[i] < kLinkRampM; ++i) {
            out.ramp.push_back(line.points[i]);
        }
        for (const int i : line.piers) {
            out.piers.push_back(line.points[static_cast<std::size_t>(i)]);
        }
        out.lines.push_back(std::move(line));
    }
    const auto lay = [&](double width, std::vector<Vec2> way) {
        out.roads.push_back({kLinkRoadId + std::to_string(out.roads.size()), width >= 12.0 ? "Avenue" : "Street", "", width, std::move(way)});
    };
    std::vector<LinkAsk::Road> astray;
    std::vector<LinkAsk::Road> wanted = ask.roads;
    for (const LinkAsk::Next& n : lonelySeams(plan, given, ask)) {  // no street of the plan comes to that boulevard: one is laid
        const bool upright = std::fabs(n.y) < ask.size * 0.5;
        wanted.push_back({upright ? (n.x > 0.0 ? 2 : 6) : n.y > 0.0 ? 4 : 0, upright ? 0.5 : n.x > 0.0 ? 0.75 : 0.25, 9.0});
    }
    for (const LinkAsk::Road& want : wanted) {
        bool there = false;
        std::vector<Vec2> way = linkRoad(in, cost, linkSide(ask, rules.focus, want.dir, want.cross), want.width, 7.5, there);
        if (way.size() > 1) {
            lay(want.width, std::move(way));
        } else if (!there) {
            astray.push_back(want);
        }
    }
    // Where there are only boardwalks a road goes right through, on a causeway; one that is alone ends at a boardwalk.
    for (std::size_t i = 0; i < astray.size(); i += 2) {
        const LinkSide from = linkSide(ask, rules.focus, astray[i].dir, astray[i].cross);
        if (i + 1 == astray.size()) {
            bool there = false;
            if (std::vector<Vec2> way = linkRoad(in, cost, from, astray[i].width, 3.0, there); way.size() > 1) {
                lay(astray[i].width, std::move(way));
            }
            break;
        }
        const LinkSide to = linkSide(ask, rules.focus, astray[i + 1].dir, astray[i + 1].cross);
        const double width = std::min(astray[i].width, astray[i + 1].width);
        const std::vector<Vec2> fine = linkEven(linkBestBow(cost, from, to, width * 0.5 + 1.0).points);
        std::vector<Vec2> way;
        for (std::size_t k = 0; k + 1 < fine.size(); k += 4) {  // a strip of road every 8 m
            way.push_back(fine[k]);
        }
        way.push_back(fine.back());
        way.insert(way.begin(), {from.at.x - from.in.x * kLinkOutside, from.at.y - from.in.y * kLinkOutside});
        way.push_back({to.at.x - to.in.x * kLinkOutside, to.at.y - to.in.y * kLinkOutside});
        lay(width, std::move(way));
    }
    return out;
}

void addLinks(Input& in, Rules& rules, const Links& links) {
    rules.wholeTile = links.wholeTile;
    rules.ways = links.ways;
    keepPresets(in, links.presets);
    clearSeams(in, rules, links);
    endDecks(in, rules, links);
    in.streets.insert(in.streets.end(), links.roads.begin(), links.roads.end());
    in.tracks.insert(in.tracks.end(), links.beams.begin(), links.beams.end());
    in.piers.insert(in.piers.end(), links.piers.begin(), links.piers.end());
    in.piers.insert(in.piers.end(), links.ramp.begin(), links.ramp.end());
    in.sizes.insert(links.sizes.begin(), links.sizes.end());
}

double spireScale(const Plot& plot, const Rules& rules) {
    const double r = std::clamp(rules.spireStorey * plot.storeys / 380.0, 0.45, 1.08);
    const double off = std::max(std::fabs(plot.x - rules.focus.x), std::fabs(plot.y - rules.focus.y));
    if (rules.character.id.empty() || off - kLinkSpireReach * r > std::max(kLinkSpireNear, rules.wholeTile)) {
        return r;  // seen from afar: as broad as the skyline wants it
    }
    return std::min(r, 0.5 * std::min(plot.w, plot.d) / kLinkSpireReach);  // one walks past its foot: it keeps to its plot
}

bool underRailway(const Input& in, const Plot& plot) {
    const Box b = Box::fromCentre(plot.x, plot.y, plot.yaw, plot.w * 0.5, plot.d * 0.5);
    return std::any_of(in.tracks.begin(), in.tracks.end(), [&](const DeckSpan& d) {
        return d.route == kLinkRailId && b.overlaps(Box::fromCentre(d.x, d.y, d.yaw, d.length * 0.5 + 1.0, d.width * 0.5 + 2.5), 0.0);
    });
}

void dressUnderRailway(const Input& in, const Rules& rules, const Packer& packer, Output& out, std::uint64_t seed) {
    struct Taken {
        Vec2 at;
        double room = 0.0;
    };
    std::vector<Taken> taken;
    const auto free = [&](Vec2 p, double room) {
        for (const Vec2 q : {p, Vec2{p.x - room, p.y}, Vec2{p.x + room, p.y}, Vec2{p.x, p.y - room}, Vec2{p.x, p.y + room}}) {
            if (packer.streets().covers(q.x, q.y, -1) || packer.blocked().covers(q.x, q.y, kUnderRailTag) || packer.taken().covers(q.x, q.y, -1) || packer.gates().covers(q.x, q.y, -1)) {
                return false;
            }
        }
        const auto onPlot = [&](const Plot& plot) {  // open grounds have their own things
            return Box::fromCentre(plot.x, plot.y, plot.yaw, plot.w * 0.5 + room, plot.d * 0.5 + room).contains(p.x, p.y);
        };
        return std::none_of(in.plots.begin(), in.plots.end(), onPlot) &&
               std::none_of(in.piers.begin(), in.piers.end(), [&](const Vec2& q) { return linkFar(p, q) < room + 3.4; }) &&
               std::none_of(taken.begin(), taken.end(), [&](const Taken& q) { return linkFar(p, q.at) < q.room + room; });
    };
    for (std::size_t n = 0; n < rules.underRail.size(); ++n) {
        const Dressing& t = rules.underRail[n];
        Rng rng(seedFor(seed, "under." + std::to_string(n)));
        for (const double side : {1.0, -1.0}) {
            double next = static_cast<double>(rng.unit()) * t.most;
            double walked = 0.0;
            for (const DeckSpan& d : in.tracks) {
                if (d.route != kLinkRailId) {
                    continue;
                }
                if (d.z < kLinkRampM + 1.0) {
                    walked += d.length;
                    next = std::max(next, walked);
                    continue;
                }
                Emit e(out, Frame(d.x, d.y, d.yaw));
                for (; next < walked + d.length; next += t.least + (t.most - t.least) * static_cast<double>(rng.unit())) {
                    const double s = next - walked - d.length * 0.5;
                    const Vec2 p = e.frame().at(s, side * t.at);
                    if (!chance(rng, t.share) || detailAway(rules, p.x, p.y) > rules.detailRadius * t.reach || packer.onWater(p.x, p.y) || !free(p, t.room)) {
                        continue;
                    }
                    taken.push_back({p, t.room});
                    dressPut(e, t, s, side * t.at, 0.03, side > 0.0 ? 180.0 : 0.0, rng, rules);
                }
                walked += d.length;
            }
        }
    }
}

// Whether a placed piece reaches into the room a train takes.
bool linkInTheWay(const Input& in, const float (&box)[6], const Instance& i) {
    const Vec2 mid = Frame(i.x, i.y, i.yaw).at((box[0] + box[3]) * 0.5 * i.sx, (box[1] + box[4]) * 0.5 * i.sy);
    const Box b = Box::fromCentre(mid.x, mid.y, i.yaw, (box[3] - box[0]) * 0.5 * i.sx, (box[4] - box[1]) * 0.5 * i.sy);
    const double low = static_cast<double>(i.z + box[2] * i.sz);
    const double high = static_cast<double>(i.z + box[5] * i.sz);
    return std::any_of(in.tracks.begin(), in.tracks.end(), [&](const DeckSpan& d) {
        return d.route == kLinkRailId && high > d.z - kLinkUnder && low < d.z + kLinkTrain &&
               b.overlaps(Box::fromCentre(d.x, d.y, d.yaw, d.length * 0.5, d.width * 0.5), 0.0);
    });
}

void clearRailway(const Input& in, Output& out) {
    std::vector<Box> over;
    for (const DeckSpan& d : in.tracks) {
        if (d.route == kLinkRailId) {
            over.push_back(Box::fromCentre(d.x, d.y, d.yaw, d.length * 0.5 + 2.5, d.width * 0.5 + 2.5));
        }
    }
    if (over.empty()) {
        return;
    }
    for (auto& [name, list] : out.pieces) {
        const bool tall = name.find("Fern") == std::string::npos && std::any_of(std::begin(kLinkTall), std::end(kLinkTall), [&n = name](const char* part) { return n.find(part) != std::string::npos; });
        if (tall) {
            std::erase_if(list, [&](const Instance& i) {
                return std::any_of(over.begin(), over.end(), [&](const Box& b) { return b.contains(static_cast<double>(i.x), static_cast<double>(i.y)); });
            });
        }
        if (const auto measured = in.sizes.find(name.substr(0, name.find('@'))); measured != in.sizes.end()) {
            std::erase_if(list, [&, &box = measured->second.box](const Instance& i) { return linkInTheWay(in, box, i); });
        }
    }
}

void dressCauseway(const Street& street, const Input& in, const Rules& rules, const Packer& packer, Output& out, std::uint64_t seed) {
    const int tag = static_cast<int>(&street - in.streets.data());
    const double edge = street.width * 0.5 - 0.35;
    Rng rng(seedFor(seed, street.id + ".causeway"));
    double walked = 0.0;     // along the whole road, so that lamps and lines keep their beat round the bends
    double nextLamp = 8.0;
    double nextLine = 3.0;
    double nextCar = 14.0;
    for (std::size_t k = 1; k < street.points.size(); ++k) {
        const Vec2 a = street.points[k - 1];
        const Vec2 b = street.points[k];
        const double len = linkFar(a, b);
        if (len < 0.5) {
            continue;
        }
        Emit e(out, Frame(a.x, a.y, std::atan2(b.y - a.y, b.x - a.x) * kLinkDeg));
        const auto open = [&](double s, double y) {  // no boardwalk comes in here
            const Vec2 p = e.frame().at(s, y);
            return !packer.streets().covers(p.x, p.y, tag);
        };
        const int walls = std::max(1, static_cast<int>(std::lround(len / 4.0)));
        const double each = len / walls;
        for (int i = 0; i < walls; ++i) {
            const double s = (i + 0.5) * each;
            for (const double side : {1.0, -1.0}) {
                if (open(s - each * 0.5 - 0.6, side * edge) && open(s, side * edge) && open(s + each * 0.5 + 0.6, side * edge)) {
                    e.piece("DX_Barrier", s, side * edge, 0.0, rng).sx = static_cast<float>(each - 0.05);
                }
            }
        }
        for (; nextLine < walked + len; nextLine += 7.5) {
            if (open(nextLine - walked, 0.0)) {
                e.piece("AV_LaneMark", nextLine - walked, 0.0, 0.004, rng);
            }
        }
        for (; nextLamp < walked + len; nextLamp += 26.0) {
            const double side = std::fmod(nextLamp, 52.0) < 26.0 ? 1.0 : -1.0;
            const double s = nextLamp - walked;
            if (open(s, side * (edge - 0.8))) {
                e.piece("DX_StreetLamp", s, side * (edge - 0.6), 0.0, rng, side > 0.0 ? 0.0 : 180.0).lit = 1.0f;
                e.light("lamp", s, side * (edge - 2.6), 6.4, 2900, 120);
            }
        }
        for (; nextCar < walked + len; nextCar += 16.0 + 40.0 * rng.unit()) {
            const double side = rng.unit() < 0.5f ? 1.0 : -1.0;
            const Vec2 p = e.frame().at(nextCar - walked, side * 3.2);
            const bool pier = std::any_of(in.piers.begin(), in.piers.end(), [&](const Vec2& q) { return linkFar(p, q) < 5.0; });
            if (!pier && detailAway(rules, p.x, p.y) < rules.detailRadius * 1.6) {
                e.piece(rng.unit() < 0.5f ? "AV_CarA" : "AV_CarB", nextCar - walked, side * 3.2, 0.02, rng, side > 0.0 ? 180.0 : 0.0).lit = 1.0f;
            }
        }
        walked += len;
    }
}

}  // namespace colony::district
