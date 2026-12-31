// Internal: where one can walk to from the streets, half a metre a square (CityDistrictStory.cpp, CityDistrictTidy.cpp).
#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <vector>

#include "CityDistrictLots.h"

namespace colony::district {

class WalkGrid {
public:
    WalkGrid(Vec2 low, Vec2 high)
        : low_(low), wide_(std::max(1, static_cast<int>((high.x - low.x) * 2.0) + 1)), deep_(std::max(1, static_cast<int>((high.y - low.y) * 2.0) + 1)),
          cells_(static_cast<std::size_t>(wide_) * static_cast<std::size_t>(deep_), 0) {}

    void streets(const Input& in) {
        for (const Street& s : in.streets) {
            for (std::size_t k = 1; s.kind != "Expressway" && k < s.points.size(); ++k) {
                const Vec2 a = s.points[k - 1];
                const Vec2 b = s.points[k];
                stamp(Box::fromCentre((a.x + b.x) * 0.5, (a.y + b.y) * 0.5, std::atan2(b.y - a.y, b.x - a.x) * 180.0 / 3.14159265358979323846, std::hypot(b.x - a.x, b.y - a.y) * 0.5, s.width * 0.5), kStreet);
            }
        }
    }
    void block(const Box& b) { stamp(b, kBlocked); }
    void open(const Box& b) { stamp(b, 0); }

    void flood() {
        std::vector<int> todo;
        for (std::size_t i = 0; i < cells_.size(); ++i) {
            cells_[i] = static_cast<std::uint8_t>(cells_[i] == kReached ? 0 : cells_[i]);
            if (cells_[i] == kStreet) {
                todo.push_back(static_cast<int>(i));
            }
        }
        while (!todo.empty()) {
            const int at = todo.back();
            todo.pop_back();
            const int x = at % wide_;
            const int y = at / wide_;
            const auto go = [&](int nx, int ny) {
                if (nx >= 0 && ny >= 0 && nx < wide_ && ny < deep_ && cells_[index(nx, ny)] == 0) {
                    cells_[index(nx, ny)] = kReached;
                    todo.push_back(ny * wide_ + nx);
                }
            };
            go(x - 1, y);
            go(x + 1, y);
            go(x, y - 1);
            go(x, y + 1);
        }
    }

    bool reached(const Vec2& p) const {
        const int x = static_cast<int>(std::floor((p.x - low_.x) * 2.0));
        const int y = static_cast<int>(std::floor((p.y - low_.y) * 2.0));
        return x >= 0 && y >= 0 && x < wide_ && y < deep_ && cells_[index(x, y)] >= kReached;
    }

private:
    static constexpr std::uint8_t kBlocked = 1;
    static constexpr std::uint8_t kReached = 2;
    static constexpr std::uint8_t kStreet = 3;

    std::size_t index(int x, int y) const { return static_cast<std::size_t>(y) * static_cast<std::size_t>(wide_) + static_cast<std::size_t>(x); }

    void stamp(const Box& b, std::uint8_t value) {
        const double r = std::hypot(b.hx, b.hy);
        const int x0 = std::max(0, static_cast<int>(std::floor((b.cx - r - low_.x) * 2.0)));
        const int x1 = std::min(wide_ - 1, static_cast<int>(std::floor((b.cx + r - low_.x) * 2.0)));
        const int y0 = std::max(0, static_cast<int>(std::floor((b.cy - r - low_.y) * 2.0)));
        const int y1 = std::min(deep_ - 1, static_cast<int>(std::floor((b.cy + r - low_.y) * 2.0)));
        for (int y = y0; y <= y1; ++y) {
            for (int x = x0; x <= x1; ++x) {
                if (b.contains(low_.x + (x + 0.5) * 0.5, low_.y + (y + 0.5) * 0.5)) {
                    cells_[index(x, y)] = value;
                }
            }
        }
    }

    Vec2 low_;
    int wide_;
    int deep_;
    std::vector<std::uint8_t> cells_;
};

}  // namespace colony::district
