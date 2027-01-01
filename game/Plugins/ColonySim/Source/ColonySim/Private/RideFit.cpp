#include "RideFit.h"

#include <algorithm>
#include <cmath>
#include <functional>
#include <limits>
#include <queue>
#include <utility>

namespace colony {

namespace {

constexpr int kRideFitM = 2;
constexpr int kRideFitMost = 130;   // squares along a side of the piece of ground looked at
constexpr int kRideFitRoomM = 50;   // metres round the two ends

}  // namespace

std::vector<CellPos> rideFitting(const RidingSystem& riding, const Map& map, const Rider& rider, float x, float y, CellPos goal) {
    const CellPos from = CellPos{static_cast<int>(std::floor(x)), static_cast<int>(std::floor(y)), 0};
    const int left = std::max(0, std::min(from.x, goal.x) - kRideFitRoomM);
    const int low = std::max(0, std::min(from.y, goal.y) - kRideFitRoomM);
    const int wide = std::min(kRideFitMost, (std::min(map.width(), std::max(from.x, goal.x) + kRideFitRoomM) - left) / kRideFitM);
    const int tall = std::min(kRideFitMost, (std::min(map.height(), std::max(from.y, goal.y) + kRideFitRoomM) - low) / kRideFitM);
    const int sx = (from.x - left) / kRideFitM;
    const int sy = (from.y - low) / kRideFitM;
    std::vector<CellPos> out;
    if (wide <= 0 || tall <= 0 || sx >= wide || sy >= tall) {
        return out;
    }
    const auto cellAt = [&](int i) { return CellPos{left + (i % wide) * kRideFitM + 1, low + (i / wide) * kRideFitM + 1, 0}; };
    const size_t all = static_cast<size_t>(wide) * static_cast<size_t>(tall);
    std::vector<int8_t> fits(all, -1);  // -1: not looked at yet
    const auto free = [&](int i) {
        int8_t& known = fits[static_cast<size_t>(i)];
        if (known < 0) {
            known = 1;
            const CellPos c = cellAt(i);
            for (int dy = -1; dy <= 1 && known == 1; ++dy) {
                for (int dx = -1; dx <= 1 && known == 1; ++dx) {
                    known = riding.openCell(CellPos{c.x + dx, c.y + dy, 0}) ? 1 : 0;
                }
            }
        }
        return known == 1;
    };
    std::vector<int> cost(all, std::numeric_limits<int>::max());
    std::vector<int> before(all, -1);
    std::priority_queue<std::pair<int, int>, std::vector<std::pair<int, int>>, std::greater<>> open;
    const int start = sy * wide + sx;
    cost[static_cast<size_t>(start)] = 0;
    open.emplace(0, start);
    const auto off = [&](int i) {
        const CellPos c = cellAt(i);
        return std::hypot(static_cast<float>(c.x - goal.x), static_cast<float>(c.y - goal.y));
    };
    int best = start;
    float nearest = off(start) - 4.0f;
    while (!open.empty() && nearest > 3.0f) {
        const auto [spent, i] = open.top();
        open.pop();
        if (spent > cost[static_cast<size_t>(i)]) {
            continue;
        }
        if (const float d = off(i); d < nearest) {
            nearest = d;
            best = i;
        }
        for (int dy = -1; dy <= 1; ++dy) {
            for (int dx = -1; dx <= 1; ++dx) {
                const int nx = i % wide + dx;
                const int ny = i / wide + dy;
                if ((dx == 0 && dy == 0) || nx < 0 || ny < 0 || nx >= wide || ny >= tall) {
                    continue;
                }
                const int n = ny * wide + nx;
                const int now = spent + (dx != 0 && dy != 0 ? 14 : 10);
                if (now < cost[static_cast<size_t>(n)] && free(n)) {
                    cost[static_cast<size_t>(n)] = now;
                    before[static_cast<size_t>(n)] = i;
                    open.emplace(now, n);
                }
            }
        }
    }
    if (best == start) {
        return out;
    }
    std::vector<CellPos> way;
    for (int i = best; i >= 0 && i != start; i = before[static_cast<size_t>(i)]) {
        way.push_back(cellAt(i));
    }
    std::reverse(way.begin(), way.end());
    // Straight on as far as it is clear.
    float fx = x;
    float fy = y;
    for (size_t i = 0; i < way.size();) {
        size_t to = i;
        for (size_t k = i + 1; k < way.size() && riding.straightClear(rider, fx, fy, static_cast<float>(way[k].x) + 0.5f, static_cast<float>(way[k].y) + 0.5f); ++k) {
            to = k;
        }
        out.push_back(way[to]);
        fx = static_cast<float>(way[to].x) + 0.5f;
        fy = static_cast<float>(way[to].y) + 0.5f;
        i = to + 1;
    }
    return out;
}

}  // namespace colony
