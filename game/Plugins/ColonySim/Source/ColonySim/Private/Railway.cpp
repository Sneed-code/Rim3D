#include "ColonySim/Railway.h"

#include "ColonySim/Defs.h"
#include "ColonySim/Floors.h"
#include "ColonySim/Map.h"
#include "ColonySim/Plants.h"
#include "ColonySim/RouteGates.h"
#include "ColonySim/Things.h"
#include "ColonySim/World.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <limits>
#include <memory>
#include <queue>
#include <string>
#include <utility>
#include <vector>

namespace colony {

namespace {

constexpr int kRailBlock = 4;          // metres: the ground is priced in blocks
constexpr int kRailCell = 8;           // metres: two places closer than this are one to the search
constexpr float kRailStub = 28.0f;     // the line runs straight in from a side for this long
constexpr int kRailClosed = -1;
constexpr int kRailMinMap = 128;
constexpr int kRailMaxCost = std::numeric_limits<int>::max();

// The search turns in steps of 22.5 degrees. Written out, so that every computer takes the same way.
constexpr int kRailHeadings = 16;
constexpr float kRailCos[kRailHeadings] = {1.0f, 0.92387953f, 0.70710678f, 0.38268343f, 0.0f, -0.38268343f, -0.70710678f, -0.92387953f,
                                           -1.0f, -0.92387953f, -0.70710678f, -0.38268343f, 0.0f, 0.38268343f, 0.70710678f, 0.92387953f};
constexpr float railCos(int h) { return kRailCos[((h % kRailHeadings) + kRailHeadings) % kRailHeadings]; }
constexpr float railSin(int h) { return railCos(h - 4); }
// Half a step, for the points on an arc.
constexpr float kRailCosHalf = 0.98078528f;
constexpr float kRailSinHalf = 0.19509032f;

struct RailPoint {
    float x = 0.0f;
    float y = 0.0f;
};

struct RailStart {
    RailPoint at;
    int heading = 0;
};

// Where the line crosses a side, and the way it heads there going INTO the map.
RailStart railEntry(const Map& map, int dir, float cross) {
    const float w = static_cast<float>(map.width());
    const float h = static_cast<float>(map.height());
    if (dir == 2 || dir == 6) {
        return dir == 2 ? RailStart{{w, h * cross}, 8} : RailStart{{0.0f, h * cross}, 0};
    }
    const bool north = World::kNeighbourDy[dir] < 0;  // map y grows to the south
    return north ? RailStart{{w * cross, 0.0f}, 4} : RailStart{{w * cross, h}, 12};
}

constexpr float kRailLevelM = 14.0f;          // a line that goes on over the next tile is level this far from the edge
constexpr float kUnderRail = kRailOverBedM;   // the ballast's top under the top of the rails

struct RailRect {
    int x = 0, y = 0, size = 0;
    bool holds(float px, float py, float grow) const {
        return size > 0 && px > static_cast<float>(x) - grow && py > static_cast<float>(y) - grow && px < static_cast<float>(x + size) + grow &&
               py < static_cast<float>(y + size) + grow;
    }
};

class RailSearch {
public:
    RailSearch(const Map& map, const RailRules& rules, bool keepMiddle, float share) : map_(map), rules_(rules) {
        nx_ = map.width() / kRailBlock;
        ny_ = map.height() / kRailBlock;
        radius_ = std::clamp(static_cast<float>(std::min(map.width(), map.height())) * 0.2f, 50.0f, rules.curveM) * share;
        std::vector<int> raw(static_cast<size_t>(nx_ * ny_), 0);
        for (int by = 0; by < ny_; ++by) {
            for (int bx = 0; bx < nx_; ++bx) {
                raw[static_cast<size_t>(by * nx_ + bx)] = price(bx, by, keepMiddle);
            }
        }
        // What the line's whole width meets counts, not only its middle.
        price_.assign(raw.size(), 0);
        for (int by = 0; by < ny_; ++by) {
            for (int bx = 0; bx < nx_; ++bx) {
                int sum = 0;
                int n = 0;
                for (int dy = -2; dy <= 2; ++dy) {
                    for (int dx = -2; dx <= 2; ++dx) {
                        if (dx * dx + dy * dy <= 5 && bx + dx >= 0 && by + dy >= 0 && bx + dx < nx_ && by + dy < ny_) {
                            sum += raw[static_cast<size_t>((by + dy) * nx_ + bx + dx)];
                            ++n;
                        }
                    }
                }
                price_[static_cast<size_t>(by * nx_ + bx)] = 10 + sum / n;
            }
        }
    }

    float radius() const { return radius_; }

    // From a pose to the first pose `there` accepts, never through `keep`. Empty when there is no way. `cost` of it, too.
    std::vector<RailPoint> run(const RailStart& from, const std::function<bool(RailPoint, int)>& there, const RailRect& keep, int& cost) const {
        const int cx = map_.width() / kRailCell + 1;
        const int cy = map_.height() / kRailCell + 1;
        const size_t states = static_cast<size_t>(cx * cy * kRailHeadings);
        std::vector<int> best(states, kRailMaxCost);
        std::vector<int> prev(states, -1);
        std::vector<RailPoint> at(states);
        std::vector<int8_t> how(states, 0);
        const auto stateOf = [&](RailPoint p, int h) {
            return (static_cast<int>(p.y) / kRailCell * cx + static_cast<int>(p.x) / kRailCell) * kRailHeadings + h;
        };
        using Item = std::pair<int, int>;
        std::priority_queue<Item, std::vector<Item>, std::greater<Item>> open;
        const int first = stateOf(from.at, from.heading);
        best[static_cast<size_t>(first)] = 0;
        at[static_cast<size_t>(first)] = from.at;
        open.push(Item{0, first});
        int end = -1;
        while (!open.empty()) {
            const Item top = open.top();
            open.pop();
            if (top.first != best[static_cast<size_t>(top.second)]) {
                continue;
            }
            const RailPoint p = at[static_cast<size_t>(top.second)];
            const int h = top.second % kRailHeadings;
            if (there(p, h)) {
                end = top.second;
                cost = top.first;
                break;
            }
            for (int turn = -1; turn <= 1; ++turn) {
                std::vector<RailPoint> way;
                const RailPoint q = move(p, h, turn, way);
                int64_t total = top.first;
                bool ok = true;
                RailPoint last = p;
                for (const RailPoint& s : way) {
                    const int c = priceAt(s, keep, from.at);
                    if (c == kRailClosed) {
                        ok = false;
                        break;
                    }
                    const float len = std::sqrt((s.x - last.x) * (s.x - last.x) + (s.y - last.y) * (s.y - last.y));
                    total += static_cast<int64_t>(static_cast<float>(c) * len * (turn == 0 ? 1.0f : 1.08f));
                    last = s;
                }
                if (!ok || total > kRailMaxCost / 2) {
                    continue;
                }
                const int nh = (h + turn + kRailHeadings) % kRailHeadings;
                const size_t next = static_cast<size_t>(stateOf(q, nh));
                if (static_cast<int>(total) < best[next]) {
                    best[next] = static_cast<int>(total);
                    prev[next] = top.second;
                    at[next] = q;
                    how[next] = static_cast<int8_t>(turn);
                    open.push(Item{static_cast<int>(total), static_cast<int>(next)});
                }
            }
        }
        std::vector<RailPoint> out;
        if (end < 0) {
            return out;
        }
        std::vector<int> chain;
        for (int s = end; s >= 0; s = prev[static_cast<size_t>(s)]) {
            chain.push_back(s);
        }
        std::reverse(chain.begin(), chain.end());
        out.push_back(from.at);
        for (size_t i = 1; i < chain.size(); ++i) {
            std::vector<RailPoint> way;
            move(at[static_cast<size_t>(chain[i - 1])], chain[i - 1] % kRailHeadings, how[static_cast<size_t>(chain[i])], way);
            out.insert(out.end(), way.begin(), way.end());
        }
        return out;
    }

private:
    // One move of the search: 12 m straight on, or an arc of 22.5 degrees. The points on the way, the last included.
    RailPoint move(RailPoint p, int h, int turn, std::vector<RailPoint>& way) const {
        if (turn == 0) {
            for (int k = 1; k <= 2; ++k) {
                way.push_back(RailPoint{p.x + railCos(h) * 6.0f * static_cast<float>(k), p.y + railSin(h) * 6.0f * static_cast<float>(k)});
            }
            return way.back();
        }
        // The middle of the circle lies to the side it turns to.
        const float side = static_cast<float>(turn);
        const float mx = p.x - railSin(h) * radius_ * side;
        const float my = p.y + railCos(h) * radius_ * side;
        const float ox = p.x - mx;
        const float oy = p.y - my;
        float c = kRailCosHalf;
        float s = kRailSinHalf * side;
        way.push_back(RailPoint{mx + ox * c - oy * s, my + ox * s + oy * c});
        c = kRailCos[1];
        s = railSin(1) * side;
        way.push_back(RailPoint{mx + ox * c - oy * s, my + ox * s + oy * c});
        return way.back();
    }

    int priceAt(RailPoint p, const RailRect& keep, RailPoint from) const {
        const float w = static_cast<float>(map_.width());
        const float h = static_cast<float>(map_.height());
        if (p.x < 1.0f || p.y < 1.0f || p.x > w - 1.0f || p.y > h - 1.0f || keep.holds(p.x, p.y, rules_.fieldM * 0.5f)) {
            return kRailClosed;
        }
        const int bx = std::min(nx_ - 1, static_cast<int>(p.x) / kRailBlock);
        const int by = std::min(ny_ - 1, static_cast<int>(p.y) / kRailBlock);
        int c = price_[static_cast<size_t>(by * nx_ + bx)];
        const float edge = std::min({p.x, p.y, w - p.x, h - p.y});
        const float dx = p.x - from.x;
        const float dy = p.y - from.y;
        if (edge < 24.0f && dx * dx + dy * dy > 60.0f * 60.0f) {
            c += 40;  // not along the map's edge
        }
        return c;
    }

    int price(int bx, int by, bool keepMiddle) const {
        int rock = 0;
        int deep = 0;
        int shallow = 0;
        int wet = 0;
        int rail = 0;  // laid already: another way crosses it square on and keeps off it otherwise
        float lo = 1.0e9f;
        float hi = -1.0e9f;
        for (int y = by * kRailBlock; y < (by + 1) * kRailBlock; ++y) {
            for (int x = bx * kRailBlock; x < (bx + 1) * kRailBlock; ++x) {
                const CellPos c{x, y, 0};
                switch (map_.terrain(c)) {
                    case Terrain::Rock: ++rock; break;
                    case Terrain::Water: ++deep; break;
                    case Terrain::ShallowWater: ++shallow; break;
                    case Terrain::Marsh:
                    case Terrain::Mud: ++wet; break;
                    default: break;
                }
                rail += map_.onRailway(c) ? 1 : 0;
                lo = std::min(lo, map_.groundHeight(c));
                hi = std::max(hi, map_.groundHeight(c));
            }
        }
        const int rise = hi > lo ? static_cast<int>((hi - lo) * 10.0f) : 0;
        int cost = std::min(rise * 2, 60) + rock * 7 + deep * 5 + shallow * 3 + wet / 2 + rail * 5;
        if (keepMiddle) {  // a colony lands in the middle of its map
            const float dx = (static_cast<float>(bx) + 0.5f) * kRailBlock - static_cast<float>(map_.width()) * 0.5f;
            const float dy = (static_cast<float>(by) + 0.5f) * kRailBlock - static_cast<float>(map_.height()) * 0.5f;
            const float r = 0.28f * static_cast<float>(std::min(map_.width(), map_.height()));
            const float d = std::sqrt(dx * dx + dy * dy);
            cost += d < r ? static_cast<int>(60.0f * (1.0f - d / r)) : 0;
        }
        return cost;
    }

    const Map& map_;
    const RailRules& rules_;
    int nx_ = 0;
    int ny_ = 0;
    float radius_ = 100.0f;
    std::vector<int> price_;
};

float railDistance(RailPoint a, RailPoint b) { return std::sqrt((a.x - b.x) * (a.x - b.x) + (a.y - b.y) * (a.y - b.y)); }

// A line that comes back over itself or beside itself: no railway does.
bool railCrosses(const std::vector<RailPoint>& line, float apart) {
    std::vector<RailPoint> p;
    for (const RailPoint& q : line) {
        if (p.empty() || railDistance(p.back(), q) >= 4.0f) {
            p.push_back(q);
        }
    }
    const size_t skip = static_cast<size_t>(apart) / 4 + 14;
    for (size_t i = 0; i < p.size(); ++i) {
        for (size_t k = i + skip; k < p.size(); ++k) {
            if (railDistance(p[i], p[k]) < apart) {
                return true;
            }
        }
    }
    return false;
}

// Points at even steps along a line, both ends kept (the step is stretched by a hair to fit).
std::vector<RailPoint> railEven(const std::vector<RailPoint>& in, float step) {
    if (in.size() < 2) {
        return in;
    }
    std::vector<float> along(in.size(), 0.0f);
    for (size_t i = 1; i < in.size(); ++i) {
        along[i] = along[i - 1] + railDistance(in[i - 1], in[i]);
    }
    const int n = std::max(1, static_cast<int>(along.back() / step + 0.5f));
    std::vector<RailPoint> out;
    size_t k = 0;
    for (int i = 0; i <= n; ++i) {
        const float s = along.back() * static_cast<float>(i) / static_cast<float>(n);
        while (k + 2 < in.size() && along[k + 1] < s) {
            ++k;
        }
        const float span = along[k + 1] - along[k];
        const float t = span > 0.0f ? std::clamp((s - along[k]) / span, 0.0f, 1.0f) : 0.0f;
        out.push_back(RailPoint{in[k].x + (in[k + 1].x - in[k].x) * t, in[k].y + (in[k + 1].y - in[k].y) * t});
    }
    return out;
}

// Eases every bend in and out, as real track does: the mean over a few metres either way, less near the two ends.
std::vector<RailPoint> railEase(const std::vector<RailPoint>& in, int reach, size_t from, size_t to) {
    std::vector<RailPoint> out = in;
    for (size_t i = from; i < to && i < in.size(); ++i) {
        const int r = std::min({reach, static_cast<int>(i), static_cast<int>(in.size() - 1 - i)});
        float x = 0.0f;
        float y = 0.0f;
        for (int k = -r; k <= r; ++k) {
            const RailPoint& p = in[static_cast<size_t>(static_cast<int>(i) + k)];
            x += p.x;
            y += p.y;
        }
        out[i] = RailPoint{x / static_cast<float>(2 * r + 1), y / static_cast<float>(2 * r + 1)};
    }
    return out;
}

// The end of `line` moved onto `to`, the difference shared out along it.
void railMeet(std::vector<RailPoint>& line, RailPoint to) {
    const float ex = to.x - line.back().x;
    const float ey = to.y - line.back().y;
    const float n = static_cast<float>(line.size() - 1);
    for (size_t i = 0; i < line.size(); ++i) {
        const float t = static_cast<float>(i) / n;
        const float s = t * t * (3.0f - 2.0f * t);
        line[i].x += ex * s;
        line[i].y += ey * s;
    }
}

bool railWater(const Map& map, CellPos c) {
    const Terrain t = map.terrain(c);
    return t == Terrain::Water || t == Terrain::ShallowWater;
}

CellPos railCellAt(const Map& map, float x, float y) {
    return CellPos{std::clamp(static_cast<int>(x), 0, map.width() - 1), std::clamp(static_cast<int>(y), 0, map.height() - 1), 0};
}

// How high the land stands at a cell, the rock over it included: what a line there would have to go through.
float railLandTop(const Map& map, CellPos c) { return map.groundHeight(c) + (map.terrain(c) == Terrain::Rock ? map.rockHeight(c) : 0.0f); }

// Where a line of this height lies on the ground, on piers and in a tunnel. A short dip or knoll changes nothing: that is a bank or a cutting.
void railWays(const Map& map, RailRoute& route, const RailRules& rules) {
    const size_t n = route.x.size();
    constexpr size_t kShortest = 12;  // points of a tunnel or viaduct
    constexpr size_t kGap = 10;       // and of the open line between two
    route.deck.assign(n, kRailOnGround);
    const auto cellOf = [&](size_t i) { return railCellAt(map, route.x[i], route.y[i]); };
    const auto runs = [&](uint8_t way, const std::vector<float>& by, float from, float hold) {
        size_t i = 0;
        size_t last = n;  // where the one before ended
        while (i < n) {
            if (by[i] < hold || route.deck[i] != kRailOnGround) {
                ++i;
                continue;
            }
            size_t to = i;
            float most = by[i];
            for (; to < n && by[to] >= hold && route.deck[to] == kRailOnGround; ++to) {
                most = std::max(most, by[to]);
            }
            const bool edge = i == 0 || to == n;  // it goes on over the next tile
            if (most >= from && (to - i >= kShortest || edge)) {
                const bool joined = last < i && i - last < kGap && std::all_of(by.begin() + static_cast<std::ptrdiff_t>(last), by.begin() + static_cast<std::ptrdiff_t>(i),
                                                                              [&](float v) { return v > 0.6f * hold; });
                std::fill(route.deck.begin() + static_cast<std::ptrdiff_t>(joined ? last : i), route.deck.begin() + static_cast<std::ptrdiff_t>(to), way);
                last = to;
            }
            i = to;
        }
    };
    std::vector<float> under(n);
    std::vector<float> over(n);
    for (size_t i = 0; i < n; ++i) {
        const CellPos c = cellOf(i);
        const bool wet = railWater(map, c);
        const float surface = wet ? map.waterSurface(c) : std::nanf("");
        // The lowest of the land across its width: a tunnel's roof has to hold there too.
        const RailPose p = route.at(static_cast<float>(i) * kRailStepM);
        float low = railLandTop(map, c);
        for (const float side : {-6.0f, 6.0f}) {
            low = std::min(low, railLandTop(map, railCellAt(map, p.x - p.dirY * side, p.y + p.dirX * side)));
        }
        under[i] = low - route.z[i];
        over[i] = route.z[i] - (std::isnan(surface) ? map.groundHeight(c) : surface);
    }
    runs(kRailTunnel, under, rules.tunnelM, rules.tunnelM);
    runs(kRailHigh, over, rules.viaductM, rules.viaductM);
    for (size_t i = 0; i < n; ++i) {
        if (route.deck[i] == kRailOnGround && railWater(map, cellOf(i))) {
            route.deck[i] = kRailBridged;
        }
    }
}

// The height of the rails along a route: the land's own, smoothed, no steeper than the rules allow, clear over water. `fixed`, when
// given, holds heights that are laid down already (another route's), NaN elsewhere. A `road` meets those exactly, as steep as it must.
void railHeights(const Map& map, RailRoute& route, const RailRules& rules, const std::vector<float>& fixed,
                 const std::function<float(float, float)>& edge, bool road = false) {
    const size_t n = route.x.size();
    std::vector<GradePoint> points(n);
    std::vector<float> z(n, 0.0f);
    std::vector<float> pin = fixed.empty() ? std::vector<float>(n, std::nanf("")) : fixed;
    for (size_t i = 0; i < n; ++i) {
        const CellPos c = railCellAt(map, route.x[i], route.y[i]);
        z[i] = map.groundHeight(c) + 0.5f;
        if (railWater(map, c)) {
            const float surface = map.waterSurface(c);
            points[i].least = (std::isnan(surface) ? map.groundHeight(c) : surface) + rules.bridgeLiftM;
            points[i].under = road ? kNoWayUnder : map.groundHeight(c) - rules.tunnelM;
            z[i] = std::max(z[i], points[i].least);
        }
    }
    // One connected world: where the line leaves the map it stands as high as the next tile's, whatever lies between.
    for (const size_t i : {size_t{0}, n - 1}) {
        const float inX = std::min(route.x[i], static_cast<float>(map.width()) - route.x[i]);
        const float inY = std::min(route.y[i], static_cast<float>(map.height()) - route.y[i]);
        const bool goesOn = (i == 0 ? route.from : route.to) >= 0;  // a line that ends here is cut off before it gets there
        if (edge && goesOn && std::min(inX, inY) < 2.0f) {
            // Right on the line both tiles share, so that both find the same height there.
            const auto onto = [](float v, float side) { return v < 2.0f ? 0.0f : v > side - 2.0f ? side : v; };
            const float shared = edge(onto(route.x[i], static_cast<float>(map.width())), onto(route.y[i], static_cast<float>(map.height())));
            // Level for a carriage's length on both sides of it, so that none tips as it goes over.
            const size_t level = std::min(static_cast<size_t>(kRailLevelM / kRailStepM), n / 4);
            for (size_t k = 0; k <= level; ++k) {
                const size_t at = i == 0 ? k : i - k;
                if (k == 0 || fixed.empty() || std::isnan(fixed[at])) {
                    pin[at] = shared;
                }
            }
        }
    }
    for (int pass = 0; pass < 2; ++pass) {
        std::vector<float> sum(n + 1, 0.0f);
        for (size_t i = 0; i < n; ++i) {
            sum[i + 1] = sum[i] + z[i];
        }
        for (size_t i = 0; i < n; ++i) {
            const size_t a = i >= 16 ? i - 16 : 0;
            const size_t b = std::min(n - 1, i + 16);
            z[i] = (sum[b + 1] - sum[a]) / static_cast<float>(b + 1 - a);
        }
    }
    std::vector<size_t> held;
    for (size_t i = 0; i < n; ++i) {
        points[i].land = std::isnan(pin[i]) ? z[i] : pin[i];
        points[i].pinned = !std::isnan(pin[i]);
        if (points[i].pinned) {
            held.push_back(i);
        }
    }
    std::vector<GradeLink> links;
    for (size_t i = 1; i < n; ++i) {
        links.push_back(GradeLink{i - 1, i, kRailStepM});
    }
    // As gentle as it may be; in hills, where that would take a great cutting or bank, steeper.
    constexpr float kMuchM = 4.0f;
    for (const float grade : {rules.grade, 0.5f * (rules.grade + rules.steepGrade), rules.steepGrade}) {
        planGrades(points, links, grade);
        float most = 0.0f;
        for (const GradePoint& p : points) {
            most = std::max(most, std::fabs(p.z - std::max(p.land, p.least)));
        }
        bool meets = true;
        for (size_t i = 1; i < n; ++i) {
            meets = meets && std::fabs(points[i].z - points[i - 1].z) <= grade * kRailStepM * 1.02f;
        }
        if (most <= kMuchM && meets) {
            break;
        }
    }
    for (size_t i = 0; i < n; ++i) {
        z[i] = points[i].z;
    }
    // Rounded where the slope changes, but for what is held.
    route.z = z;
    size_t at = 0;
    for (size_t i = 0; i < n; ++i) {
        while (at + 1 < held.size() && held[at + 1] <= i) {
            ++at;
        }
        size_t reach = std::min<size_t>({10, i, n - 1 - i});
        for (size_t k = at; k < std::min(at + 2, held.size()); ++k) {
            reach = std::min(reach, i > held[k] ? i - held[k] : held[k] - i);
        }
        float sum = 0.0f;
        for (size_t k = i - reach; k <= i + reach; ++k) {
            sum += z[k];
        }
        route.z[i] = sum / static_cast<float>(2 * reach + 1);
        if (points[i].least > -1.0e8f && z[i] >= points[i].least - 0.01f) {
            route.z[i] = std::max(route.z[i], points[i].least - 0.3f);
        }
    }
    railWays(map, route, rules);
    if (road) {  // a road has neither: it is banked up or cut in
        for (size_t i = 0; i < n; ++i) {
            route.deck[i] = railWater(map, railCellAt(map, route.x[i], route.y[i])) ? kRailBridged : kRailOnGround;
        }
    }
}

void railTake(RailRoute& route, const std::vector<RailPoint>& line) {
    route.x.clear();
    route.y.clear();
    for (const RailPoint& p : line) {
        route.x.push_back(p.x);
        route.y.push_back(p.y);
    }
}

// Where a train of this length stands best: the straightest stretch, not at an edge, near `want` of the way.
float railStopAt(const RailRoute& route, float train, float want) {
    const int n = static_cast<int>(route.x.size());
    const int half = static_cast<int>(train * 0.5f / kRailStepM) + 6;
    const auto bend = [&](int i) {
        if (i < 5 || i + 5 >= n) {
            return 0.0f;
        }
        const size_t a = static_cast<size_t>(i - 5);
        const size_t m = static_cast<size_t>(i);
        const size_t b = static_cast<size_t>(i + 5);
        const float ax = route.x[m] - route.x[a];
        const float ay = route.y[m] - route.y[a];
        const float bx = route.x[b] - route.x[m];
        const float by = route.y[b] - route.y[m];
        return std::fabs(ax * by - ay * bx) / 100.0f;
    };
    int best = n / 2;
    float bestCost = 1.0e9f;
    for (int i = half + 10; i + half + 10 < n; i += 2) {
        float cost = 0.02f * std::fabs(static_cast<float>(i) - want * static_cast<float>(n));
        for (int k = -half; k <= half; k += 2) {
            cost += 10.0f * bend(i + k) + (route.deck[static_cast<size_t>(i + k)] != kRailOnGround ? 20.0f : 0.0f);
        }
        if (cost < bestCost) {
            bestCost = cost;
            best = i;
        }
    }
    return static_cast<float>(best) * kRailStepM;
}

// Every ground cell near a route: how far it is from the middle, and which point is nearest.
struct RailNear {
    float d = 1.0e9f;
    int route = -1;
    int point = 0;
    float side = 0.0f;
};

void railNearest(int width, int height, const RailLayout& layout, float reach, float offset, std::vector<RailNear>& out) {
    out.assign(static_cast<size_t>(width) * static_cast<size_t>(height), RailNear{});
    const int r = static_cast<int>(reach) + 1;
    for (size_t k = 0; k < layout.routes.size(); ++k) {
        const RailRoute& route = layout.routes[k];
        for (int i = route.ownFrom; i < route.ownTo; ++i) {
            if (railOffGround(route.deck[static_cast<size_t>(i)])) {
                continue;  // nothing of it is on this ground
            }
            const float px = route.x[static_cast<size_t>(i)];
            const float py = route.y[static_cast<size_t>(i)];
            const RailPose pose = route.at(static_cast<float>(i) * kRailStepM);
            for (int y = std::max(0, static_cast<int>(py) - r); y <= std::min(height - 1, static_cast<int>(py) + r); ++y) {
                for (int x = std::max(0, static_cast<int>(px) - r); x <= std::min(width - 1, static_cast<int>(px) + r); ++x) {
                    const float dx = static_cast<float>(x) + offset - px;
                    const float dy = static_cast<float>(y) + offset - py;
                    const float ahead = dx * pose.dirX + dy * pose.dirY;
                    const float side = dy * pose.dirX - dx * pose.dirY;
                    // Beside this point rather than ahead of it: the distance to the line itself.
                    const float over = std::max(0.0f, std::fabs(ahead) - kRailStepM * 0.75f);
                    const float d = std::sqrt(side * side + over * over);
                    RailNear& now = out[static_cast<size_t>(y) * static_cast<size_t>(width) + static_cast<size_t>(x)];
                    if (d < now.d && d <= reach) {
                        now = RailNear{d, static_cast<int>(k), i, side};
                    }
                }
            }
        }
    }
}

// The shore for the quay: straight, deep enough to seaward, open ground behind, clear of the line and the town, near the station.
RailHarbour railHarbourOn(const Map& map, const RailLayout& layout, const RailRules& rules) {
    RailHarbour best;
    const RailRoute& line = layout.routes.front();
    if (line.stopAt < 0.0f) {
        return best;
    }
    const RailPose stop = line.at(line.stopAt);
    const RailRect town{layout.town.x, layout.town.y, layout.townSize};
    const float w = static_cast<float>(map.width());
    const float h = static_cast<float>(map.height());
    float bestCost = 1.0e9f;
    for (const float length : {rules.quayM, rules.quayM * 2.0f / 3.0f, rules.quayM * 0.5f}) {
        const float half = length * 0.5f;
        for (float cy = 24.0f; cy < h - 24.0f; cy += 6.0f) {
            for (float cx = 24.0f; cx < w - 24.0f; cx += 6.0f) {
                if (!railWater(map, railCellAt(map, cx, cy))) {
                    continue;
                }
                const float far = railDistance({cx, cy}, {stop.x, stop.y});
                if (far * 0.5f > bestCost) {
                    continue;
                }
                for (int heading = 0; heading < kRailHeadings; ++heading) {
                    const float dx = railCos(heading);
                    const float dy = railSin(heading);
                    int wet = 0;
                    int dry = 0;
                    int sea = 0;
                    int land = 0;
                    bool ok = true;
                    for (float v = -15.0f; v <= rules.quayDeepM + 1.0f && ok; v += 5.0f) {
                        for (float u = -half - 4.0f; u <= half + 4.0f; u += 8.0f) {
                            const float x = cx + dx * u - dy * v;
                            const float y = cy + dy * u + dx * v;
                            if (x < 3.0f || y < 3.0f || x > w - 3.0f || y > h - 3.0f || (v > -2.0f && town.holds(x, y, 6.0f))) {
                                ok = false;
                                break;
                            }
                            const CellPos c = railCellAt(map, x, y);
                            const bool water = railWater(map, c);
                            if (v < -1.0f) {
                                ++sea;
                                wet += water ? 1 : 0;
                            } else if (v > 9.0f) {
                                ++land;
                                dry += !water && map.terrain(c) != Terrain::Rock ? 1 : 0;
                            }
                        }
                    }
                    if (!ok || wet * 10 < sea * 9 || dry * 10 < land * 7) {
                        continue;
                    }
                    const float cost = far * 0.5f + 60.0f * (1.0f - static_cast<float>(dry) / static_cast<float>(land)) +
                                       60.0f * (1.0f - static_cast<float>(wet) / static_cast<float>(sea));
                    if (cost >= bestCost) {
                        continue;
                    }
                    RailHarbour q;
                    q.x = cx;
                    q.y = cy;
                    q.dirX = dx;
                    q.dirY = dy;
                    q.deepM = rules.quayDeepM;
                    for (const RailRoute& r : layout.routes) {  // not on the line, nor a ship over it
                        for (size_t i = 0; i < r.x.size() && ok; i += 2) {
                            float u = 0.0f;
                            float v = 0.0f;
                            q.at(r.x[i], r.y[i], u, v);
                            ok = std::fabs(u) > half + 14.0f || v < -30.0f || v > rules.quayDeepM + 14.0f;
                        }
                    }
                    if (ok) {
                        q.lengthM = length;
                        const float surface = map.waterSurface(railCellAt(map, cx, cy));
                        q.water = std::isnan(surface) ? map.groundHeight(railCellAt(map, cx, cy)) : surface;
                        q.z = q.water + rules.quayUpM;
                        best = q;
                        bestCost = cost;
                    }
                }
            }
        }
        if (best.any()) {
            break;
        }
    }
    return best;
}

// The quay's ground: paving at one height, water under its outer part, a deep berth before it.
void railShapeHarbour(Map& map, RailLayout& layout) {
    const RailHarbour& q = layout.harbour;
    const float half = q.lengthM * 0.5f;
    const int w = map.width();
    const int reach = static_cast<int>(half + q.deepM) + 12;
    const int x0 = std::max(0, static_cast<int>(q.x) - reach);
    const int y0 = std::max(0, static_cast<int>(q.y) - reach);
    const int x1 = std::min(w - 1, static_cast<int>(q.x) + reach);
    const int y1 = std::min(map.height() - 1, static_cast<int>(q.y) + reach);
    for (int y = y0; y <= y1; ++y) {
        for (int x = x0; x <= x1; ++x) {
            const CellPos c{x, y, 0};
            float u = 0.0f;
            float v = 0.0f;
            q.at(static_cast<float>(x), static_cast<float>(y), u, v);
            const float here = map.groundHeight(c);
            const float side = std::fabs(u) - half;
            if (v < 0.0f && v > -14.0f && side < 4.0f) {
                bool wet = false;
                for (int k = 0; k < 4; ++k) {
                    const CellPos n{x - (k & 1), y - (k >> 1), 0};
                    wet = wet || (map.inBounds(n) && railWater(map, n));
                }
                if (wet && here > q.water - 3.4f) {
                    map.setGroundHeight(c, q.water - 3.4f);
                }
                continue;
            }
            const float out = std::max({0.0f, side, v - q.deepM});
            int dry = 0;
            for (int k = 0; k < 4; ++k) {
                const CellPos n{x - (k & 1), y - (k >> 1), 0};
                dry += map.inBounds(n) && !railWater(map, n) ? 1 : 0;
            }
            if (v < -0.5f || out > 9.0f || dry == 0 || (out > 0.0f && here < q.water + 0.15f)) {
                continue;  // the sea's bed stays as it is, under the paving too
            }
            const float want = std::clamp(here, q.z - out / 1.6f, q.z + out / 1.6f);
            if (want != here) {
                map.setGroundHeight(c, want);
            }
        }
    }
    for (int y = y0; y <= y1; ++y) {
        for (int x = x0; x <= x1; ++x) {
            const CellPos c{x, y, 0};
            float u = 0.0f;
            float v = 0.0f;
            q.at(static_cast<float>(x) + 0.5f, static_cast<float>(y) + 0.5f, u, v);
            const size_t i = static_cast<size_t>(y) * static_cast<size_t>(w) + static_cast<size_t>(x);
            if (std::fabs(u) > half + 2.0f || v > q.deepM + 2.0f || layout.ground[i] != 0) {
                continue;
            }
            const bool wet = railWater(map, c);
            if (v < 0.0f) {
                if (wet && v > -13.0f) {
                    map.setTerrain(c, Terrain::Water);
                }
                continue;
            }
            const bool paved = std::fabs(u) <= half && v <= q.deepM;
            if (wet) {
                if (paved) {
                    layout.ground[i] = static_cast<uint8_t>(RailGround::Platform);
                    map.setDeckHeight(c, q.z);
                }
                continue;
            }
            layout.ground[i] = static_cast<uint8_t>(paved ? RailGround::Platform : RailGround::Slope);
            if (map.terrain(c) == Terrain::Rock) {
                map.setThickRoof(c, false);
            }
            map.setTerrain(c, Terrain::RoughStone);
        }
    }
}

}  // namespace

RailRules RailRules::read(const DefDatabase& defs) {
    RailRules r;
    const Def* d = defs.find("Rules", "RailRules");
    if (d == nullptr) {
        return r;
    }
    const auto num = [d](const char* key, float& value) { value = static_cast<float>(d->number(key, value)); };
    num("curveM", r.curveM);
    num("grade", r.grade);
    num("steepGrade", r.steepGrade);
    num("viaductM", r.viaductM);
    num("tunnelM", r.tunnelM);
    num("cutRun", r.cutRun);
    num("bedHalfM", r.bedHalfM);
    num("clearHalfM", r.clearHalfM);
    num("bridgeLiftM", r.bridgeLiftM);
    num("platformM", r.platformM);
    num("platformUpM", r.platformUpM);
    num("fieldM", r.fieldM);
    num("quayM", r.quayM);
    num("quayDeepM", r.quayDeepM);
    num("quayUpM", r.quayUpM);
    r.mapSize = std::clamp(static_cast<int>(d->integer("mapSize", r.mapSize)), 256, 1024);
    num("speed", r.speed);
    num("accel", r.accel);
    num("tileM", r.tileM);
    num("carM", r.carM);
    r.cars = std::clamp(static_cast<int>(d->integer("cars", r.cars)), 2, 12);
    num("carTonnes", r.carTonnes);
    r.passengers = std::clamp(static_cast<int>(d->integer("passengers", r.passengers)), 0, 60);
    num("passengersNearM", r.passengersNearM);
    r.headwayHours = std::max(0.5, d->number("headwayHours", r.headwayHours));
    r.dwellMinutes = std::max(1.0, d->number("dwellMinutes", r.dwellMinutes));
    r.speed = std::max(1.0f, r.speed);
    r.accel = std::max(0.05f, r.accel);
    r.curveM = std::max(40.0f, r.curveM);
    r.grade = std::clamp(r.grade, 0.002f, 0.1f);
    r.steepGrade = std::clamp(r.steepGrade, r.grade, 0.1f);
    r.viaductM = std::clamp(r.viaductM, 3.0f, 20.0f);
    r.tunnelM = std::clamp(r.tunnelM, 8.0f, 30.0f);
    r.cutRun = std::clamp(r.cutRun, 0.2f, 1.6f);
    return r;
}

RailPose RailRoute::at(float s, float side) const {
    RailPose p;
    const int n = static_cast<int>(x.size());
    if (n < 2) {
        return p;
    }
    const float k = s / kRailStepM;
    const int i = std::clamp(static_cast<int>(std::floor(k)), 0, n - 2);
    const float t = k - static_cast<float>(i);  // past the ends it runs on beyond 0..1
    const size_t a = static_cast<size_t>(i);
    // The direction turns evenly from point to point, so cars don't jerk round a bend.
    const auto dirAt = [&](int j, float& dx, float& dy) {
        const size_t p0 = static_cast<size_t>(std::max(0, j - 1));
        const size_t p1 = static_cast<size_t>(std::min(n - 1, j + 1));
        dx = x[p1] - x[p0];
        dy = y[p1] - y[p0];
        const float len = std::max(1.0e-6f, std::sqrt(dx * dx + dy * dy));
        dx /= len;
        dy /= len;
    };
    float ax = 0.0f, ay = 0.0f, bx = 0.0f, by = 0.0f;
    dirAt(i, ax, ay);
    dirAt(i + 1, bx, by);
    const float mix = std::clamp(t, 0.0f, 1.0f);
    p.dirX = ax + (bx - ax) * mix;
    p.dirY = ay + (by - ay) * mix;
    const float len = std::max(1.0e-6f, std::sqrt(p.dirX * p.dirX + p.dirY * p.dirY));
    p.dirX /= len;
    p.dirY /= len;
    p.x = x[a] + (x[a + 1] - x[a]) * t - p.dirY * side;
    p.y = y[a] + (y[a + 1] - y[a]) * t + p.dirX * side;
    p.slope = z.size() == x.size() ? (z[a + 1] - z[a]) / kRailStepM : 0.0f;
    if (t < 0.0f || t > 1.0f) {
        p.slope = 0.0f;  // off the map it runs level
    }
    p.z = z.size() == x.size() ? z[a] + (z[a + 1] - z[a]) * mix : 0.0f;
    return p;
}

uint8_t RailRoute::wayAt(float s) const {
    if (deck.empty()) {
        return kRailOnGround;
    }
    const float k = std::clamp(s / kRailStepM + 0.5f, 0.0f, static_cast<float>(deck.size() - 1));
    return deck[static_cast<size_t>(k)];
}

float RailRoute::openNear(float s, float half) const {
    const int n = static_cast<int>(deck.size());
    const int reach = static_cast<int>(half / kRailStepM);
    float best = s;
    float least = std::numeric_limits<float>::max();
    int open = 0;
    for (int i = 0; i < n; ++i) {
        open = railOffGround(deck[static_cast<size_t>(i)]) ? 0 : open + 1;
        const float middle = static_cast<float>(i - reach) * kRailStepM;
        if (open > 2 * reach && std::fabs(middle - s) < least) {
            least = std::fabs(middle - s);
            best = least < kRailStepM ? s : middle;
        }
    }
    return best;
}

void joinRailway(RailLayout& layout, int dir, float x, float y, float z, float dirX, float dirY,
                 const std::function<float(float, float)>& ground, const RailRules& rules) {
    if (layout.city && !layout.onward) {
        layout.routes.front().to = -1;  // the station's own: each line that leaves here gets a copy that runs on
    }
    layout.onward = true;
    if (layout.city && std::none_of(layout.routes.begin(), layout.routes.end(), [&](const RailRoute& r) { return r.to == dir; })) {
        RailRoute line = layout.routes.front();
        const auto off = [&](size_t i) { return railDistance(RailPoint{line.x[i], line.y[i]}, RailPoint{x, y}); };
        const size_t whole = static_cast<size_t>(std::min(line.ownTo, static_cast<int>(line.x.size())));
        line.x.resize(whole);
        line.y.resize(whole);
        line.z.resize(whole);
        line.deck.resize(whole);
        if (off(0) < off(whole - 1)) {  // out by the other end
            std::reverse(line.x.begin(), line.x.end());
            std::reverse(line.y.begin(), line.y.end());
            std::reverse(line.z.begin(), line.z.end());
            std::reverse(line.deck.begin(), line.deck.end());
            line.stopAt = line.length() - line.stopAt;
        }
        line.from = -1;
        line.to = dir;
        line.ownFrom = line.ownTo = static_cast<int>(whole);
        layout.routes.push_back(std::move(line));
    }
    for (RailRoute& r : layout.routes) {
        const bool out = r.to == dir;
        if ((!out && r.from != dir) || r.x.size() < 2) {
            continue;
        }
        const size_t n = r.x.size();
        const size_t end = out ? n - 1 : 0;
        const size_t before = out ? n - 2 : 1;
        const RailPoint a{r.x[end], r.y[end]};
        const RailPoint b{x, y};
        const float far = railDistance(a, b);
        if (far < 3.0f) {
            continue;  // the next tile's begins right here
        }
        const float step = std::max(0.01f, railDistance(a, RailPoint{r.x[before], r.y[before]}));
        const float ax = (a.x - r.x[before]) / step;
        const float ay = (a.y - r.y[before]) / step;
        // One smooth bow from the way it leaves the map to the way it leaves the tile.
        std::vector<RailPoint> bow;
        for (int i = 0; i <= 128; ++i) {
            const float t = static_cast<float>(i) / 128.0f;
            const float u = 1.0f - t;
            const float pull = far * 0.45f;
            const RailPoint p{a.x + ax * pull, a.y + ay * pull};
            const RailPoint q{b.x - dirX * pull, b.y - dirY * pull};
            bow.push_back(RailPoint{u * u * u * a.x + 3.0f * u * u * t * p.x + 3.0f * u * t * t * q.x + t * t * t * b.x,
                                    u * u * u * a.y + 3.0f * u * u * t * p.y + 3.0f * u * t * t * q.y + t * t * t * b.y});
        }
        std::vector<float> at{0.0f};
        for (size_t i = 1; i < bow.size(); ++i) {
            at.push_back(at.back() + railDistance(bow[i - 1], bow[i]));
        }
        const size_t count = static_cast<size_t>(std::max(1L, std::lround(at.back() / kRailStepM)));
        std::vector<float> xs, ys, zs;
        size_t k = 1;
        for (size_t i = 1; i <= count; ++i) {
            const float s = at.back() * static_cast<float>(i) / static_cast<float>(count);
            while (k + 1 < at.size() && at[k] < s) {
                ++k;
            }
            const float t = std::clamp((s - at[k - 1]) / std::max(1.0e-4f, at[k] - at[k - 1]), 0.0f, 1.0f);
            xs.push_back(bow[k - 1].x + (bow[k].x - bow[k - 1].x) * t);
            ys.push_back(bow[k - 1].y + (bow[k].y - bow[k - 1].y) * t);
        }
        // The same rule as on a map: no steeper than anywhere else, on piers over the land or in a tunnel under it.
        std::vector<GradePoint> points(count + 1);
        std::vector<GradeLink> links;
        for (size_t i = 0; i <= count; ++i) {
            points[i].pinned = i == 0 || i == count;
            points[i].land = i == 0 ? r.z[end] : i == count ? z : ground(xs[i - 1], ys[i - 1]) + kUnderRail;
            if (i > 0) {
                links.push_back(GradeLink{i - 1, i, kRailStepM});
            }
        }
        planGrades(points, links, rules.steepGrade);
        for (size_t i = 1; i <= count; ++i) {
            const size_t reach = std::min<size_t>({12, i, count - i});
            float sum = 0.0f;
            for (size_t j = i - reach; j <= i + reach; ++j) {
                sum += points[j].z;
            }
            zs.push_back(sum / static_cast<float>(2 * reach + 1));
        }
        std::vector<uint8_t> decks;
        for (size_t i = 0; i < count; ++i) {
            const float over = zs[i] - ground(xs[i], ys[i]);
            decks.push_back(over > 1.2f ? kRailHigh : over < -1.0f ? kRailTunnel : kRailOnGround);
        }
        if (out) {
            const bool owns = r.ownTo == static_cast<int>(n);
            r.x.insert(r.x.end(), xs.begin(), xs.end());
            r.y.insert(r.y.end(), ys.begin(), ys.end());
            r.z.insert(r.z.end(), zs.begin(), zs.end());
            r.deck.insert(r.deck.end(), decks.begin(), decks.end());
            r.ownTo = owns ? static_cast<int>(r.x.size()) : r.ownTo;
        } else {
            r.x.insert(r.x.begin(), xs.rbegin(), xs.rend());
            r.y.insert(r.y.begin(), ys.rbegin(), ys.rend());
            r.z.insert(r.z.begin(), zs.rbegin(), zs.rend());
            r.deck.insert(r.deck.begin(), decks.rbegin(), decks.rend());
            r.ownFrom += r.ownFrom > 0 ? static_cast<int>(count) : 0;
            r.ownTo += static_cast<int>(count);
            r.stopAt += r.stopAt >= 0.0f ? static_cast<float>(count) * kRailStepM : 0.0f;
        }
    }
}

RailLayout planRailway(const Map& map, const WorldSite& site, const RailRules& rules, int townSize,
                       const std::function<float(float, float)>& edgeZ) {
    RailLayout out;
    out.width = map.width();
    if (site.railWays.empty() || std::min(map.width(), map.height()) < kRailMinMap) {
        return out;
    }
    out.station = site.railStop;
    out.port = site.port;
    const float w = static_cast<float>(map.width());
    const float h = static_cast<float>(map.height());

    // The first way: right across, or to an end beside the town. An end is found by planning on to the far side and stopping short.
    const std::array<int8_t, 2> way = site.railWays.front();
    const int sideA = way[0] >= 0 ? way[0] : way[1];
    if (sideA < 0) {
        return out;
    }
    const bool ends = way[0] < 0 || way[1] < 0;
    const int sideB = ends ? (sideA + 4) % 8 : way[1];
    const RailStart in = railEntry(map, sideA, site.railCross[static_cast<size_t>(sideA)]);
    const float farCross = ends ? site.railCross[static_cast<size_t>(sideA)] : site.railCross[static_cast<size_t>(sideB)];
    const RailStart outAt = railEntry(map, sideB, farCross);
    const RailStart start{{in.at.x + railCos(in.heading) * kRailStub, in.at.y + railSin(in.heading) * kRailStub}, in.heading};
    const RailPoint goal{outAt.at.x + railCos(outAt.heading) * kRailStub, outAt.at.y + railSin(outAt.heading) * kRailStub};
    const int goalHeading = (outAt.heading + 8) % kRailHeadings;
    const auto there = [&](RailPoint p, int heading) {
        return heading == goalHeading && railDistance(p, goal) < static_cast<float>(kRailCell);
    };

    // Room for the town: of nine squares the one that costs the line least and has the most open ground.
    std::vector<RailRect> rooms;
    if (townSize > 0) {
        const int edge = 8;
        const int far = map.width() - townSize - edge;
        const int low = map.height() - townSize - edge;
        if (far >= edge && low >= edge) {
            for (const int y : {(edge + low) / 2, edge, low}) {
                for (const int x : {(edge + far) / 2, edge, far}) {
                    rooms.push_back(RailRect{x, y, townSize});
                }
            }
        }
    } else {
        rooms.push_back(RailRect{});
    }
    // Between two sides close to one corner a wide curve would have to loop: then the curves are tighter.
    std::unique_ptr<RailSearch> search;
    std::vector<RailPoint> line;
    for (const float share : {1.0f, 0.75f, 0.55f, 0.42f}) {
        search = std::make_unique<RailSearch>(map, rules, !site.railStop, share);
        line.clear();
        int64_t bestCost = std::numeric_limits<int64_t>::max();
        for (const RailRect& room : rooms) {
            if (room.holds(start.at.x, start.at.y, rules.fieldM * 0.5f) || room.holds(goal.x, goal.y, rules.fieldM * 0.5f)) {
                continue;
            }
            int cost = 0;
            std::vector<RailPoint> found = search->run(start, there, room, cost);
            if (found.empty()) {
                continue;
            }
            int64_t total = cost;
            for (int y = room.y; y < room.y + room.size; y += 4) {
                for (int x = room.x; x < room.x + room.size; x += 4) {
                    const CellPos c{x, y, 0};
                    total += !map.groundWalkable(c) || railWater(map, c) ? 30 : 0;
                }
            }
            if (total < bestCost) {
                bestCost = total;
                line = std::move(found);
                out.town = room.size > 0 ? CellPos{room.x, room.y, 0} : CellPos{-1, -1, 0};
                out.townSize = room.size;
            }
        }
        if (!line.empty() && !railCrosses(line, 26.0f)) {
            break;
        }
    }
    if (line.empty()) {
        // No way it likes: one wide bow from side to side, through whatever is there.
        const float reach = railDistance(start.at, goal) * 0.45f;
        const RailPoint a{start.at.x + railCos(start.heading) * reach, start.at.y + railSin(start.heading) * reach};
        const RailPoint b{goal.x - railCos(goalHeading) * reach, goal.y - railSin(goalHeading) * reach};
        for (int i = 0; i <= 64; ++i) {
            const float t = static_cast<float>(i) / 64.0f;
            const float u = 1.0f - t;
            line.push_back(RailPoint{u * u * u * start.at.x + 3.0f * u * u * t * a.x + 3.0f * u * t * t * b.x + t * t * t * goal.x,
                                     u * u * u * start.at.y + 3.0f * u * u * t * a.y + 3.0f * u * t * t * b.y + t * t * t * goal.y});
        }
    }
    railMeet(line, goal);
    line.insert(line.begin(), in.at);
    line.push_back(outAt.at);
    const int easeSteps = static_cast<int>(search->radius() * 0.16f / kRailStepM) + 1;
    line = railEven(line, kRailStepM);
    line = railEase(line, easeSteps, 0, line.size());
    line = railEase(line, easeSteps, 0, line.size());
    line = railEven(line, kRailStepM);
    RailRoute first;
    first.from = way[0];
    first.to = way[1];
    if (way[0] < 0) {
        std::reverse(line.begin(), line.end());
    }
    railTake(first, line);
    railHeights(map, first, rules, {}, edgeZ);
    if (site.railStop) {
        first.stopAt = railStopAt(first, rules.platformLengthM(), 0.5f);
    }
    if (ends) {
        // Buffers a little way past where the train stands.
        const int keep = static_cast<int>((first.stopAt < 0.0f ? first.length() * 0.6f : first.stopAt + rules.platformLengthM() * 0.5f + 10.0f) / kRailStepM);
        const size_t cut = static_cast<size_t>(std::clamp(keep, 2, static_cast<int>(first.x.size()) - 1));
        if (way[1] < 0) {
            first.x.resize(cut + 1);
            first.y.resize(cut + 1);
            first.z.resize(cut + 1);
            first.deck.resize(cut + 1);
        } else {
            const size_t drop = first.x.size() - 1 - cut;
            for (std::vector<float>* v : {&first.x, &first.y, &first.z}) {
                v->erase(v->begin(), v->begin() + static_cast<std::ptrdiff_t>(drop));
            }
            first.deck.erase(first.deck.begin(), first.deck.begin() + static_cast<std::ptrdiff_t>(drop));
            first.stopAt -= static_cast<float>(drop) * kRailStepM;
        }
    }
    first.ownFrom = 0;
    first.ownTo = static_cast<int>(first.x.size());
    out.routes.push_back(std::move(first));

    // Other ways turn off the first: planned from their own side back to it.
    const RailRect keep{out.town.x, out.town.y, out.townSize};
    for (size_t k = 1; k < site.railWays.size(); ++k) {
        const std::array<int8_t, 2> other = site.railWays[k];
        const RailRoute& main = out.routes.front();
        RailRoute route;
        route.from = other[0];
        route.to = other[1];
        if (other[1] < 0) {  // ends at the first way's stop: the same track as far as it goes
            route.x = main.x;
            route.y = main.y;
            route.z = main.z;
            route.deck = main.deck;
            route.stopAt = main.stopAt;
            out.routes.push_back(std::move(route));
            continue;
        }
        const RailStart back = railEntry(map, other[1], site.railCross[static_cast<size_t>(other[1])]);
        const RailStart from{{back.at.x + railCos(back.heading) * kRailStub, back.at.y + railSin(back.heading) * kRailStub}, back.heading};
        const int earliest = main.stopAt >= 0.0f ? static_cast<int>((main.stopAt + rules.platformLengthM() * 0.5f + 20.0f) / kRailStepM) : 12;
        int joined = -1;
        const auto onMain = [&](RailPoint p, int heading) {
            for (int i = earliest; i + 6 < static_cast<int>(main.x.size()); i += 2) {
                const size_t j = static_cast<size_t>(i);
                if (std::fabs(main.x[j] - p.x) > 5.0f || std::fabs(main.y[j] - p.y) > 5.0f) {
                    continue;
                }
                const RailPose pose = main.at(static_cast<float>(i) * kRailStepM);
                if (-(pose.dirX * railCos(heading) + pose.dirY * railSin(heading)) > 0.985f) {
                    joined = i;
                    return true;
                }
            }
            return false;
        };
        int cost = 0;
        std::vector<RailPoint> branch = search->run(from, onMain, keep, cost);
        if (branch.size() < 2) {
            continue;  // no room for it: its trains take the first way, as if it went there
        }
        railMeet(branch, RailPoint{main.x[static_cast<size_t>(joined)], main.y[static_cast<size_t>(joined)]});
        branch.insert(branch.begin(), back.at);
        branch = railEven(branch, kRailStepM);
        std::reverse(branch.begin(), branch.end());
        std::vector<RailPoint> whole;
        for (int i = 0; i < joined; ++i) {
            whole.push_back(RailPoint{main.x[static_cast<size_t>(i)], main.y[static_cast<size_t>(i)]});
        }
        whole.insert(whole.end(), branch.begin(), branch.end());
        const size_t easeFrom = static_cast<size_t>(std::max(0, joined - easeSteps));
        whole = railEase(whole, easeSteps, easeFrom, whole.size());
        whole = railEase(whole, easeSteps, easeFrom, whole.size());
        railTake(route, whole);
        std::vector<float> fixed(whole.size(), std::nanf(""));
        // Together until they are a track's width apart.
        size_t apart = 0;
        while (apart < whole.size() && apart < main.x.size() &&
               railDistance(whole[apart], RailPoint{main.x[apart], main.y[apart]}) < 2.0f * rules.bedHalfM) {
            fixed[apart] = main.z[apart];
            ++apart;
        }
        railHeights(map, route, rules, fixed, edgeZ);
        std::copy_n(main.deck.begin(), std::min(apart, main.deck.size()), route.deck.begin());
        size_t own = 0;
        while (own < apart && railDistance(whole[own], RailPoint{main.x[own], main.y[own]}) < 0.05f) {
            ++own;
        }
        route.ownFrom = static_cast<int>(own);
        route.ownTo = static_cast<int>(whole.size());
        route.stopAt = main.stopAt;
        out.routes.push_back(std::move(route));
    }
    if (site.port && site.railStop) {
        out.harbour = railHarbourOn(map, out, rules);
    }
    // Never off the map's own numbers.
    for (RailRoute& r : out.routes) {
        for (size_t i = 0; i < r.x.size(); ++i) {
            r.x[i] = std::clamp(r.x[i], 0.0f, w);
            r.y[i] = std::clamp(r.y[i], 0.0f, h);
        }
    }
    return out;
}

void shapeRailway(Map& map, RailLayout& layout, const RailRules& rules) {
    if (!layout.any() || layout.viaduct) {
        return;
    }
    const int w = map.width();
    const int h = map.height();
    layout.width = w;
    // Heights are corners: whole metres. The ballast is level across, then falls away to the land, one up to 1.6 out.
    constexpr float kReach = 34.0f;
    std::vector<RailNear> near;
    railNearest(w, h, layout, kReach, 0.0f, near);
    // A deep cutting has steeper sides, or it would be wider than the hill; more so towards a tunnel's mouth.
    constexpr float kEarthRun = 1.6f;  // metres out a metre up or down
    std::vector<std::vector<float>> runs(layout.routes.size());
    for (size_t k = 0; k < runs.size(); ++k) {
        const RailRoute& r = layout.routes[k];
        const int n = static_cast<int>(r.x.size());
        for (int i = 0; i < n; ++i) {
            float deep = 0.0f;
            for (int j = std::max(0, i - 6); j <= std::min(n - 1, i + 6); ++j) {
                const size_t p = static_cast<size_t>(j);
                deep = std::max(deep, r.deck[p] == kRailTunnel ? rules.tunnelM : map.groundHeight(railCellAt(map, r.x[p], r.y[p])) - r.z[p]);
            }
            const float t = std::clamp((deep - 4.0f) / (rules.tunnelM - 4.0f), 0.0f, 1.0f);
            runs[k].push_back(kEarthRun + (rules.cutRun - kEarthRun) * t);
        }
    }
    // Metres in behind a tunnel's mouth, below 0 in the open: there the hill stands on, over the tunnel.
    const auto behindMouth = [&](const RailNear& n, float px, float py) {
        const RailRoute& r = layout.routes[static_cast<size_t>(n.route)];
        const RailPose pose = r.at(static_cast<float>(n.point) * kRailStepM);
        const float ahead = (px - pose.x) * pose.dirX + (py - pose.y) * pose.dirY;
        const bool on = n.point + 1 < static_cast<int>(r.deck.size()) && r.deck[static_cast<size_t>(n.point) + 1] == kRailTunnel;
        const bool back = n.point > 0 && r.deck[static_cast<size_t>(n.point) - 1] == kRailTunnel;
        if (std::fabs(n.side) > kRailMouthHalfM || (!on && !back)) {
            return -1.0f;
        }
        return on && ahead > 0.0f ? ahead - kRailMouthM : back && ahead < 0.0f ? -ahead - kRailMouthM : -1.0f;
    };
    const auto stopping = [&](const RailNear& n, float grow) {
        const RailRoute& r = layout.routes[static_cast<size_t>(n.route)];
        return layout.station && r.stopAt >= 0.0f &&
               std::fabs(static_cast<float>(n.point) * kRailStepM - r.stopAt) < rules.platformLengthM() * 0.5f + grow;
    };
    const float platformOut = kRailPlatformM + rules.platformM;
    for (int y = 0; y < h; ++y) {
        for (int x = 0; x < w; ++x) {
            const RailNear& n = near[static_cast<size_t>(y) * static_cast<size_t>(w) + static_cast<size_t>(x)];
            if (n.route < 0) {
                continue;
            }
            // A river's bed stays as it is; the banks under the line are built up to it.
            int water = 0;
            for (int k = 0; k < 4; ++k) {
                const CellPos c{x - (k & 1), y - (k >> 1), 0};
                water += map.inBounds(c) && railWater(map, c) ? 1 : 0;
            }
            const bool wet = water == 4 || (water > 0 && n.d > rules.bedHalfM + 1.0f);
            if (wet) {
                continue;
            }
            const CellPos c{x, y, 0};
            const float rails = layout.routes[static_cast<size_t>(n.route)].z[static_cast<size_t>(n.point)];
            const bool raised = stopping(n, 0.0f) && n.d >= kRailPlatformM - 0.05f;  // the platform: paved ground, a step up
            const float top = rails - kUnderRail + (raised ? rules.platformUpM : 0.0f);
            const float level = stopping(n, 6.0f) ? platformOut + 1.0f : rules.bedHalfM;
            const float out = std::max(0.0f, n.d - level);
            const float shoulder = std::min(out, 1.0f) * 0.4f;  // the ballast's own edge
            const float here = map.groundHeight(c);
            if (const float behind = behindMouth(n, static_cast<float>(x), static_cast<float>(y)); behind > 0.0f) {
                const float roof = rails + kRailMouthHighM - 0.6f + behind / kEarthRun;  // no higher than the wall round the mouth
                if (here > roof) {
                    map.setGroundHeight(c, roof);
                }
                continue;
            }
            const float run = runs[static_cast<size_t>(n.route)][static_cast<size_t>(n.point)];
            const float lowest = top - shoulder - std::max(0.0f, out - 1.0f) / kEarthRun;
            const float highest = top - shoulder + std::max(0.0f, out - 2.5f) / run;
            const float want = std::clamp(here, lowest, highest);
            if (want != here) {
                map.setGroundHeight(c, want);
            }
        }
    }
    // Cells: what each is, rock cut away beside the line, firm ground under it.
    layout.ground.assign(static_cast<size_t>(w) * static_cast<size_t>(h), 0);
    layout.bridges.clear();
    railNearest(w, h, layout, kReach, 0.5f, near);
    for (int y = 0; y < h; ++y) {
        for (int x = 0; x < w; ++x) {
            const size_t i = static_cast<size_t>(y) * static_cast<size_t>(w) + static_cast<size_t>(x);
            const RailNear& n = near[i];
            if (n.route < 0) {
                continue;
            }
            const CellPos c{x, y, 0};
            if (behindMouth(n, static_cast<float>(x) + 0.5f, static_cast<float>(y) + 0.5f) > 0.0f) {
                continue;
            }
            const bool platform = stopping(n, 0.0f) && n.d >= kRailPlatformM && n.d < platformOut;
            const bool wet = railWater(map, c);
            const float free = stopping(n, 4.0f) ? platformOut + 3.0f : rules.clearHalfM;
            if (wet) {
                if (n.d < rules.bedHalfM || platform) {
                    layout.ground[i] = static_cast<uint8_t>(platform ? RailGround::Platform : RailGround::Bed);
                    layout.bridges.push_back(c);
                    map.setDeckHeight(c, layout.routes[static_cast<size_t>(n.route)].z[static_cast<size_t>(n.point)] - kUnderRail);
                }
                continue;
            }
            if (platform) {
                layout.ground[i] = static_cast<uint8_t>(RailGround::Platform);
            } else if (n.d < rules.bedHalfM) {
                layout.ground[i] = static_cast<uint8_t>(RailGround::Bed);
            } else if (n.d < free) {
                layout.ground[i] = static_cast<uint8_t>(RailGround::Slope);
            }
            if (n.d < free) {
                const Terrain t = map.terrain(c);
                if (t == Terrain::Rock) {
                    map.setTerrain(c, Terrain::RoughStone);
                    map.setThickRoof(c, false);  // a cutting, open to the sky
                } else if (n.d < rules.bedHalfM + 1.0f || platform || t == Terrain::Marsh || t == Terrain::Mud) {
                    map.setTerrain(c, Terrain::RoughStone);
                }
            }
        }
    }
    if (layout.harbour.any()) {
        railShapeHarbour(map, layout);
    }
    map.setRailGround(layout.ground);
    std::vector<MapRailExit> exits;
    for (const RailRoute& r : layout.routes) {
        for (const bool end : {false, true}) {
            if ((end ? r.to : r.from) < 0 || railOffGround(end ? r.deck.back() : r.deck.front())) {
                continue;  // under the ground or high over it, the land outside stays as it is
            }
            const RailPose p = r.at(end ? r.length() : 0.0f);
            const float s = end ? 1.0f : -1.0f;
            exits.push_back(MapRailExit{p.x, p.y, p.dirX * s, p.dirY * s, p.z - kUnderRail});
        }
    }
    map.setRailExits(std::move(exits));
}

std::vector<std::array<float, 2>> railRoadEnds(const RailLayout& layout, const RailRules& rules) {
    std::vector<std::array<float, 2>> out;
    if (!layout.station || layout.city || layout.town.x < 0 || layout.routes.empty() || layout.routes.front().stopAt < 0.0f) {
        return out;
    }
    const float tx = static_cast<float>(layout.town.x) + 0.5f * static_cast<float>(layout.townSize);
    const float ty = static_cast<float>(layout.town.y) + 0.5f * static_cast<float>(layout.townSize);
    const RailRoute& line = layout.routes.front();
    const float back = kRailPlatformM + rules.platformM + 4.0f;
    const RailPose a = line.at(line.stopAt, back);
    const RailPose b = line.at(line.stopAt, -back);
    const bool right = railDistance({a.x, a.y}, {tx, ty}) < railDistance({b.x, b.y}, {tx, ty});
    out.push_back(right ? std::array<float, 2>{a.x, a.y} : std::array<float, 2>{b.x, b.y});
    if (layout.harbour.any()) {
        const RailHarbour& q = layout.harbour;
        out.push_back({q.x - q.dirY * (q.deepM - 4.0f), q.y + q.dirX * (q.deepM - 4.0f)});
    }
    return out;
}

int layRailway(Map& map, Things& things, Plants& plants, Floors& floors, const RailLayout& layout) {
    if (!layout.any() || layout.viaduct || layout.ground.empty()) {
        return 0;
    }
    const DefDatabase& defs = things.defs();
    const DefId ballast = defs.idOf("Terrain", "RailBallast");
    const DefId bridge = defs.idOf("Things", "RailBridge");
    const DefId platform = defs.idOf("Terrain", "RailPlatform");
    int laid = 0;
    for (int i = 0; i < map.width() * map.height(); ++i) {
        const RailGround g = static_cast<RailGround>(layout.ground[static_cast<size_t>(i)]);
        if (g == RailGround::None) {
            continue;
        }
        const CellPos c = map.cellAt(i);
        if (plants.has(c)) {
            plants.remove(c);
        }
        if (g != RailGround::Slope && railWater(map, c)) {
            laid += bridge.valid() && map.buildingAt(c) == kNoEntity && things.spawn(bridge, c) != kNoEntity ? 1 : 0;
        } else if (g == RailGround::Platform) {
            laid += platform.valid() && floors.set(c, platform) ? 1 : 0;
        } else if (g == RailGround::Bed) {
            laid += ballast.valid() && floors.set(c, ballast) ? 1 : 0;
        }
    }
    return laid;
}

// ---- Ways planned like the railway's (Highway.h) ---------------------------------------------------------------------------

namespace {

// Even points, eased bends, heights that meet the railway's bed where they cross it.
void railFinish(const Map& map, const RailRules& rules, float radius, std::vector<RailPoint> line, float endZ, const std::function<float(float, float)>& edgeZ,
                RailRoute& out) {
    const int ease = static_cast<int>(radius * 0.16f / kRailStepM) + 1;
    line = railEven(line, kRailStepM);
    line = railEase(line, ease, 0, line.size());
    line = railEase(line, ease, 0, line.size());
    line = railEven(line, kRailStepM);
    for (RailPoint& p : line) {
        p.x = std::clamp(p.x, 0.0f, static_cast<float>(map.width()));
        p.y = std::clamp(p.y, 0.0f, static_cast<float>(map.height()));
    }
    railTake(out, line);
    std::vector<float> fixed(line.size(), std::nanf(""));
    for (size_t i = 0; i < line.size(); ++i) {
        size_t to = i;
        float bed = -1.0e9f;
        for (; to < line.size() && map.onRailway(railCellAt(map, line[to].x, line[to].y)); ++to) {
            bed = std::max(bed, map.groundHeight(railCellAt(map, line[to].x, line[to].y)));
        }
        std::fill(fixed.begin() + static_cast<std::ptrdiff_t>(i), fixed.begin() + static_cast<std::ptrdiff_t>(to), bed);  // level right across it
        i = to;
    }
    if (!std::isnan(endZ)) {
        for (size_t i = line.size() - std::min<size_t>(line.size(), 5); i < line.size(); ++i) {
            fixed[i] = endZ;
        }
    }
    railHeights(map, out, rules, fixed, edgeZ, true);
    out.ownFrom = 0;
    out.ownTo = static_cast<int>(out.x.size());
}

RailStart railInside(const RailStart& in) {
    return RailStart{{in.at.x + railCos(in.heading) * kRailStub, in.at.y + railSin(in.heading) * kRailStub}, in.heading};
}

}  // namespace

bool railLineAcross(const Map& map, const RailRules& rules, int fromSide, float fromCross, int toSide, float toCross, CellPos keep, int keepSize,
                    bool keepMiddle, RailRoute& out, int64_t& cost, const std::function<float(float, float)>& edgeZ) {
    const RailStart in = railEntry(map, fromSide, fromCross);
    const RailStart far = railEntry(map, toSide, toCross);
    const RailStart start = railInside(in);
    const RailPoint goal = railInside(far).at;
    const int goalHeading = (far.heading + 8) % kRailHeadings;
    const RailRect room{keep.x, keep.y, keep.x >= 0 ? keepSize : 0};
    if (room.holds(start.at.x, start.at.y, rules.fieldM * 0.5f) || room.holds(goal.x, goal.y, rules.fieldM * 0.5f)) {
        return false;
    }
    for (const float share : {1.0f, 0.75f, 0.55f, 0.42f}) {
        const RailSearch search(map, rules, keepMiddle, share);
        int spent = 0;
        std::vector<RailPoint> line =
            search.run(start, [&](RailPoint p, int heading) { return heading == goalHeading && railDistance(p, goal) < static_cast<float>(kRailCell); }, room, spent);
        if (line.empty() || railCrosses(line, 26.0f)) {
            continue;
        }
        railMeet(line, goal);
        line.insert(line.begin(), in.at);
        line.push_back(far.at);
        out.from = fromSide;
        out.to = toSide;
        railFinish(map, rules, search.radius(), std::move(line), std::nanf(""), edgeZ, out);
        cost = spent;
        return true;
    }
    return false;
}

bool railLineTo(const Map& map, const RailRules& rules, int fromSide, float fromCross, CellPos keep, int keepSize, const RailRoute* onto, RailRoute& out, const std::function<float(float, float)>& edgeZ) {
    const RailStart in = railEntry(map, fromSide, fromCross);
    const RailStart start = railInside(in);
    const RailRect room{keep.x, keep.y, keep.x >= 0 ? keepSize : 0};
    const RailPoint middle{0.5f * static_cast<float>(map.width()), 0.5f * static_cast<float>(map.height())};
    size_t met = 0;
    const auto there = [&](RailPoint p, int) {
        if (onto != nullptr) {
            for (size_t i = 20; i + 20 < onto->x.size(); i += 2) {  // never right at the map's edge
                if (railDistance(p, RailPoint{onto->x[i], onto->y[i]}) < 7.0f && onto->deck[i] == 0 && !map.onRailway(railCellAt(map, onto->x[i], onto->y[i]))) {
                    met = i;
                    return true;
                }
            }
            return false;
        }
        return room.size > 0 ? room.holds(p.x, p.y, rules.fieldM * 0.5f + 14.0f) : railDistance(p, middle) < 14.0f;
    };
    for (const float share : {1.0f, 0.75f, 0.55f, 0.42f}) {
        const RailSearch search(map, rules, false, share);
        int spent = 0;
        std::vector<RailPoint> line = search.run(start, there, room, spent);
        if (line.size() < 2 || railCrosses(line, 26.0f)) {
            continue;
        }
        if (onto != nullptr) {
            railMeet(line, RailPoint{onto->x[met], onto->y[met]});
        }
        line.insert(line.begin(), in.at);
        out.from = fromSide;
        out.to = -1;
        railFinish(map, rules, search.radius(), std::move(line), onto != nullptr ? onto->z[met] : std::nanf(""), edgeZ, out);
        return true;
    }
    return false;
}

}  // namespace colony
