// Where two districts of the city meet (docs/design/city-estates.md "From one district to the next"). Each district is cut from its
// own part of the city plan, so their streets can't line up. A boulevard runs along the line between their tiles instead, half of it
// in each: every street that comes to the line from either side ends on the same road.
#include "CityDistrictEmit.h"
#include "CityDistrictLots.h"

#include <algorithm>
#include <cmath>
#include <iterator>
#include <limits>
#include <set>

namespace colony::district {

namespace {

constexpr double kSeamHalf = kSeamWide * 0.5;
constexpr double kSeamOver = 20.0;       // metres past the line that are built in full: the houses across the boulevard
constexpr double kSeamBeside = 45.0;     // and on both sides of a way through a lean district
constexpr double kSeamStreet = 8.0;      // a street at least so wide is a way there
constexpr double kSeamDeckKeep = 6.0;    // the last piece of a raised road reaches out over the boulevard
constexpr double kSeamFrame = 1500.0;    // the square of bare ground under everything (DistrictSubsystem)

double seamFar(Vec2 a, Vec2 b) { return std::hypot(a.x - b.x, a.y - b.y); }

double seamToLine(Vec2 p, const std::vector<Vec2>& line) {
    double best = std::numeric_limits<double>::max();
    for (std::size_t i = 1; i < line.size(); ++i) {
        const Vec2 a = line[i - 1];
        const Vec2 b = line[i];
        const double len2 = (b.x - a.x) * (b.x - a.x) + (b.y - a.y) * (b.y - a.y);
        const double t = len2 > 0.0 ? std::clamp(((p.x - a.x) * (b.x - a.x) + (p.y - a.y) * (b.y - a.y)) / len2, 0.0, 1.0) : 0.0;
        best = std::min(best, seamFar(p, {a.x + (b.x - a.x) * t, a.y + (b.y - a.y) * t}));
    }
    return best;
}

// The piece of the tile's side that it shares with the next one, from corner to corner.
std::pair<Vec2, Vec2> seamLine(const LinkAsk::Next& n, double size, Vec2 focus) {
    const double half = size * 0.5;
    if (std::fabs(n.y) < half) {
        const double x = n.x > 0.0 ? half : -half;
        return {{focus.x + x, focus.y - half}, {focus.x + x, focus.y + half}};
    }
    const double y = n.y > 0.0 ? half : -half;
    return {{focus.x + std::max(-half, n.x - half), focus.y + y}, {focus.x + std::min(half, n.x + half), focus.y + y}};
}

bool seamGood(const Street& s) { return s.width >= kSeamStreet && s.kind != "Expressway" && s.kind != "Edge" && s.kind != "Market" && s.points.size() > 1; }

// The street over this line that comes nearest to the middle of the district, as far as it lies on the tile.
std::vector<Vec2> seamWay(const Input& in, const std::pair<Vec2, Vec2>& line, Vec2 focus, double size) {
    const Street* best = nullptr;
    double least = std::numeric_limits<double>::max();
    const bool upright = std::fabs(line.first.x - line.second.x) < 0.1;
    for (const Street& s : in.streets) {
        if (!seamGood(s)) {
            continue;
        }
        bool over = false;
        for (std::size_t i = 1; i < s.points.size() && !over; ++i) {
            const Vec2 a = s.points[i - 1];
            const Vec2 b = s.points[i];
            const double da = upright ? a.x - line.first.x : a.y - line.first.y;
            const double db = upright ? b.x - line.first.x : b.y - line.first.y;
            if ((da > 0.0) == (db > 0.0)) {
                continue;
            }
            const double t = da / (da - db);
            const double along = upright ? a.y + (b.y - a.y) * t : a.x + (b.x - a.x) * t;
            over = along > (upright ? line.first.y : line.first.x) && along < (upright ? line.second.y : line.second.x);
        }
        if (const double far = over ? seamToLine(focus, s.points) : least; far < least) {
            least = far;
            best = &s;
        }
    }
    std::vector<Vec2> way;
    if (best == nullptr) {
        return way;
    }
    const double most = size * 0.5 + 10.0;
    for (std::size_t i = 1; i < best->points.size(); ++i) {
        const Vec2 a = best->points[i - 1];
        const Vec2 b = best->points[i];
        const int steps = std::max(1, static_cast<int>(seamFar(a, b) / 20.0));
        for (int k = i == 1 ? 0 : 1; k <= steps; ++k) {
            const Vec2 p{a.x + (b.x - a.x) * k / steps, a.y + (b.y - a.y) * k / steps};
            if (std::fabs(p.x - focus.x) < most && std::fabs(p.y - focus.y) < most) {
                way.push_back(p);
            }
        }
    }
    return way;
}

bool seamInside(const LinkAsk::Next& n, Vec2 focus, double half, double x, double y, double deep = 0.0) {
    const double dx = x - focus.x - n.x;  // half open, so that everything is in exactly one tile
    const double dy = y - focus.y - n.y;
    return dx >= -half + deep && dx < half - deep && dy >= -half + deep && dy < half - deep;
}

bool seamDeck(const std::string& mesh) { return mesh.rfind("CT_X_", 0) == 0 || mesh.rfind("HW_", 0) == 0 || mesh.rfind("TC_", 0) == 0 || mesh == "DX_LightTrail"; }

}  // namespace

double detailAway(const Rules& rules, double x, double y) {
    double away = std::hypot(x - rules.focus.x, y - rules.focus.y);
    if (rules.wholeTile > 0.0) {
        const double off = std::max(std::fabs(x - rules.focus.x), std::fabs(y - rules.focus.y));
        away = std::min(away, off - rules.wholeTile - kSeamOver + rules.detailRadius);
    }
    for (const DetailWay& w : rules.ways) {
        if (away > rules.detailRadius - w.reach) {
            away = std::min(away, seamToLine({x, y}, w.points) - w.reach + rules.detailRadius);
        }
    }
    return away;
}

std::vector<LinkAsk::Next> lonelySeams(const Input& in, const Rules& rules, const LinkAsk& ask) {
    std::vector<LinkAsk::Next> out;
    for (const LinkAsk::Next& n : ask.next) {
        if (seamWay(in, seamLine(n, ask.size, rules.focus), rules.focus, ask.size).size() < 2) {
            out.push_back(n);
        }
    }
    return out;
}

void planSeams(const Input& in, const Rules& rules, const LinkAsk& ask, Links& out) {
    out.next = ask.next;
    out.size = ask.size;
    out.wholeTile = ask.lean || ask.size < 2.0 * rules.detailRadius ? 0.0 : ask.size * 0.5;
    std::vector<std::pair<Vec2, Vec2>> lines;
    for (const LinkAsk::Next& n : ask.next) {
        const std::pair<Vec2, Vec2> line = seamLine(n, ask.size, rules.focus);
        if (ask.lean) {
            if (std::vector<Vec2> way = seamWay(in, line, rules.focus, ask.size); way.size() > 1) {
                out.ways.push_back({std::move(way), kSeamBeside});
            }
        }
        const auto joins = std::find_if(lines.begin(), lines.end(), [&](const auto& l) {  // both halves of the north or south side
            return std::fabs(l.first.y - line.first.y) < 0.1 && std::fabs(line.first.y - line.second.y) < 0.1 && std::fabs(l.first.y - l.second.y) < 0.1;
        });
        if (joins != lines.end()) {
            joins->first.x = std::min(joins->first.x, line.first.x);
            joins->second.x = std::max(joins->second.x, line.second.x);
        } else {
            lines.push_back(line);
        }
    }
    for (std::pair<Vec2, Vec2>& l : lines) {
        const bool upright = std::fabs(l.first.x - l.second.x) < 0.1;
        (upright ? l.first.y : l.first.x) -= kSeamHalf;  // they fill the corners where three tiles meet
        (upright ? l.second.y : l.second.x) += kSeamHalf;
        if (ask.lean) {
            out.ways.push_back({{l.first, l.second}, kSeamBeside});
        }
        const std::string side = upright ? (l.first.x > rules.focus.x ? "east" : "west") : (l.first.y > rules.focus.y ? "south" : "north");
        out.roads.push_back({kLinkRoadId + side, "Avenue", "", kSeamWide, {l.first, l.second}});
    }
}

// No plot of the plan lies on a boulevard: those that would step aside, away from the line.
void clearSeams(Input& in, const Rules& rules, const Links& links) {
    if (links.next.empty()) {
        return;
    }
    for (const LinkAsk::Next& n : links.next) {
        const auto [from, to] = seamLine(n, links.size, rules.focus);
        const bool upright = std::fabs(from.x - to.x) < 0.1;
        for (Plot& p : in.plots) {
            const double a = p.yaw / kDeg;
            const double wide = p.storeys >= 60 ? std::max(p.w, p.d) : 0.0;  // a tower's foot is round
            const double hw = std::max(p.w, wide) * 0.5;
            const double hd = std::max(p.d, wide) * 0.5;
            const double reachX = std::fabs(std::cos(a)) * hw + std::fabs(std::sin(a)) * hd;
            const double reachY = std::fabs(std::sin(a)) * hw + std::fabs(std::cos(a)) * hd;
            double& at = upright ? p.x : p.y;
            const double line = upright ? from.x : from.y;
            const double along = upright ? p.y : p.x;
            const double least = kSeamHalf + rules.pavement + 0.5 + (upright ? reachX : reachY);
            const double other = upright ? reachY : reachX;
            if (std::fabs(at - line) < least && along + other > (upright ? from.y : from.x) - kSeamHalf && along - other < (upright ? to.y : to.x) + kSeamHalf) {
                at = at < line ? line - least : line + least;
            }
        }
    }
}

void endDecks(Input& in, const Rules& rules, const Links& links) {
    for (const LinkAsk::Next& n : links.next) {
        const auto [from, to] = seamLine(n, links.size, rules.focus);
        const bool upright = std::fabs(from.x - to.x) < 0.1;
        const double outward = (upright ? n.x : n.y) > 0.0 ? 1.0 : -1.0;
        for (const DeckSpan& d : in.decks) {
            const Vec2 along{std::cos(d.yaw / kDeg), std::sin(d.yaw / kDeg)};
            const double across = upright ? along.x : along.y;  // how straight it goes over the line
            const double past = outward * (upright ? d.x - from.x : d.y - from.y);
            const double reach = d.length * std::fabs(across);
            const double aside = upright ? d.y : d.x;
            if (std::fabs(across) < 0.4 || past > kSeamDeckKeep || past <= kSeamDeckKeep - reach || d.z < 2.0 || aside < (upright ? from.y : from.x) || aside > (upright ? to.y : to.x)) {
                continue;
            }
            const double front = (across * outward > 0.0 ? 1.0 : -1.0) * (d.length * 0.5 - 0.6);
            in.deckEnds.push_back({d.x + along.x * front, d.y + along.y * front, d.yaw, 0.0, d.width, d.z, d.route, d.ramp});
        }
    }
}

Output takeBeyond(Output& city, const Links& links, const LinkAsk::Next& next, Vec2 focus) {
    Output out;
    out.base = city.base;
    const double half = links.size * 0.5;
    const auto theirs = [&](double x, double y) { return seamInside(next, focus, half, x, y); };
    for (auto it = city.pieces.begin(); it != city.pieces.end();) {
        const double deep = seamDeck(it->first) ? kSeamDeckKeep : 0.0;
        const auto cut = std::stable_partition(it->second.begin(), it->second.end(), [&](const Instance& i) {
            return !seamInside(next, focus, half, static_cast<double>(i.x), static_cast<double>(i.y), deep);
        });
        if (cut != it->second.end()) {
            out.pieces[it->first].assign(std::make_move_iterator(cut), std::make_move_iterator(it->second.end()));
            it->second.erase(cut, it->second.end());
        }
        it = it->second.empty() ? city.pieces.erase(it) : std::next(it);
    }
    const auto move = [&](auto& from, auto& to, const auto& x, const auto& y) {
        const auto cut = std::stable_partition(from.begin(), from.end(), [&](const auto& one) { return !theirs(static_cast<double>(x(one)), static_cast<double>(y(one))); });
        to.assign(cut, from.end());
        from.erase(cut, from.end());
    };
    move(city.cables, out.cables, [](const Cable& c) { return (c.ax + c.bx) * 0.5f; }, [](const Cable& c) { return (c.ay + c.by) * 0.5f; });
    move(city.lights, out.lights, [](const Light& l) { return l.x; }, [](const Light& l) { return l.y; });
    move(city.people, out.people, [](const Person& p) { return p.x; }, [](const Person& p) { return p.y; });
    // Roads and water are cut at the line itself.
    std::vector<Ribbon> kept;
    for (Ribbon& r : city.ribbons) {
        Ribbon mine = r;
        Ribbon other = r;
        mine.points.clear();
        other.points.clear();
        const auto done = [](Ribbon& one, std::vector<Ribbon>& list) {
            if (one.points.size() > 1) {
                list.push_back(one);
            }
            one.points.clear();
        };
        for (std::size_t i = 1; i < r.points.size(); ++i) {
            const Vec2 a = r.points[i - 1];
            const Vec2 b = r.points[i];
            std::vector<double> cuts{0.0, 1.0};
            for (const double side : {-half, half}) {
                const double tx = (focus.x + next.x + side - a.x) / (std::fabs(b.x - a.x) > 1.0e-6 ? b.x - a.x : 1.0e-6);
                const double ty = (focus.y + next.y + side - a.y) / (std::fabs(b.y - a.y) > 1.0e-6 ? b.y - a.y : 1.0e-6);
                for (const double t : {tx, ty}) {
                    if (t > 0.0 && t < 1.0) {
                        cuts.push_back(t);
                    }
                }
            }
            std::sort(cuts.begin(), cuts.end());
            for (std::size_t k = 1; k < cuts.size(); ++k) {
                const Vec2 p{a.x + (b.x - a.x) * cuts[k - 1], a.y + (b.y - a.y) * cuts[k - 1]};
                const Vec2 q{a.x + (b.x - a.x) * cuts[k], a.y + (b.y - a.y) * cuts[k]};
                if (seamFar(p, q) < 0.01) {
                    continue;
                }
                // The boulevard itself lies on the line: both maps have it.
                const bool over = seamInside(next, focus, half, (p.x + q.x) * 0.5, (p.y + q.y) * 0.5, 0.5);
                Ribbon& to = over ? other : mine;
                done(over ? mine : other, over ? kept : out.ribbons);
                if (to.points.empty()) {
                    to.points.push_back(p);
                }
                to.points.push_back(q);
            }
        }
        done(mine, kept);
        done(other, out.ribbons);
    }
    city.ribbons = std::move(kept);
    return out;
}

std::vector<GroundPatch> groundPatches(const Links& links) {
    std::vector<GroundPatch> out;
    const double half = links.size * 0.5;
    std::set<double> xs{-kSeamFrame, kSeamFrame};
    std::set<double> ys{-kSeamFrame, kSeamFrame};
    for (const LinkAsk::Next& n : links.next) {
        for (const double side : {-half, half}) {
            xs.insert(std::clamp(n.x + side, -kSeamFrame, kSeamFrame));
            ys.insert(std::clamp(n.y + side, -kSeamFrame, kSeamFrame));
        }
    }
    for (auto y = ys.begin(); std::next(y) != ys.end(); ++y) {
        for (auto x = xs.begin(); std::next(x) != xs.end(); ++x) {
            GroundPatch p{*x, *y, *std::next(x), *std::next(y), -1};
            for (std::size_t i = 0; i < links.next.size(); ++i) {
                p.next = seamInside(links.next[i], {}, half, (p.x0 + p.x1) * 0.5, (p.y0 + p.y1) * 0.5) ? static_cast<int>(i) : p.next;
            }
            if (!out.empty() && out.back().next == p.next && out.back().y0 == p.y0 && out.back().y1 == p.y1) {
                out.back().x1 = p.x1;
            } else {
                out.push_back(p);
            }
        }
    }
    return out;
}

}  // namespace colony::district
