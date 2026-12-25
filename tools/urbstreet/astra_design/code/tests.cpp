#include "UrbStreet.h"
#include <algorithm>
#include <array>
#include <cassert>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <set>
#include <string>
#include <string_view>
#include <tuple>
#include <vector>

namespace {
using namespace colony::urbstreet;
using UsCell = std::tuple<int, int, int>;

bool usNamed(const Piece& p, std::string_view name) {
    return p.part_ == name;
}
bool usDoor(const Piece& p) {
    return usNamed(p, "UR_Entry") || usNamed(p, "UR_Roller") || usNamed(p, "UR_FireDoor");
}

void usPlan(const Building& b, std::set<UsCell>& occupied) {
    int w = b.width_, d = b.depth_, levels = std::min(4, b.storeys_);
    int s = b.pieces_.front().position_.y_ > 0 ? 1 : -1;
    std::set<UsCell> floors, cells, blocked, holes, flights, shell;
    std::vector<std::pair<UsCell, UsCell>> links;
    UsCell start{-1, -1, -1};
    for (const auto& p : b.pieces_) {
        int l = p.level_;
        double dx = p.position_.x_ - b.originX_;
        int x = static_cast<int>(s == 1 ? dx : w - dx);
        int y = static_cast<int>(s * p.position_.y_ - 10 - b.setback_);
        UsCell loc{x, y, l};
        if (p.layer_ == Layer::Floor) {
            assert(floors.insert(loc).second);
            assert(l < levels && std::abs(p.position_.z_ + .2 - 3 * l) < 1e-6);
        }
        if (p.layer_ == Layer::Cell || p.layer_ == Layer::Flight) {
            assert(l >= 0 && l < levels && p.position_.z_ == l * 3);
            int extent = p.layer_ == Layer::Cell ? 0 : 1;
            for (int i = -extent; i <= extent; ++i) {
                int gx = static_cast<int>(p.position_.x_);
                int gy = static_cast<int>(std::floor(p.position_.y_)) + i;
                assert(occupied.emplace(gx, gy, l).second);
                assert(cells.emplace(x, y + i, l).second);
                if (!usDoor(p)) blocked.emplace(x, y + i, l);
                if (extent) assert(holes.emplace(x, y + i, l + 1).second);
            }
            if (extent) {
                flights.insert(loc);
                links.push_back({{x, y - 2, l}, {x, y + 2, l + 1}});
            }
            if (usDoor(p)) {
                assert(p.maxHp_ == 160);
                if (y == 0 && !l) start = loc;
            }
            if (usNamed(p, "UR_Render") || usNamed(p, "UR_Partition")) assert(p.maxHp_ == 240);
        }
        if (p.layer_ == Layer::Shell) {
            assert(l >= 4 && l < b.storeys_ && p.position_.z_ == l * 3);
            assert(p.maxHp_ == 300 || p.maxHp_ == 600);
            const int span = static_cast<int>(p.size_.x_);
            for (int i = 0; i < span; ++i) {
                int a = i - span / 2;
                assert(shell.emplace(x + (p.yaw_ % 180 == 0 ? a : 0), y + (p.yaw_ % 180 == 0 ? 0 : a), l)
                           .second);
            }
        }
        // Large floor furniture occupies the interior cells it covers at their centres.
        if (usNamed(p, "UR_Desk") || usNamed(p, "UR_Rack")) {
            for (int i = 0; i < w; ++i)
                for (int j = 0; j < d; ++j)
                    if (std::abs(i + .5 - dx) < p.size_.x_ * .5 &&
                        std::abs(j + .5 - (s * p.position_.y_ - 10 - b.setback_)) <= p.size_.y_ * .5)
                        blocked.emplace(s > 0 ? i : w - 1 - i, j, l);
        }
    }
    assert(static_cast<int>(flights.size()) == 2 * (levels - 1));
    assert(static_cast<int>(floors.size() + holes.size()) == w * d * levels);
    for (int l = 0; l < b.storeys_; ++l) {
        const int rim = w == 34 && l >= 6 ? (l >= 10 ? 8 : 4) : 0;
        for (int i = rim; i < w - rim; ++i)
            for (int j = rim; j < d - rim; ++j) {
                bool edge = i == rim || j == rim || i == w - 1 - rim || j == d - 1 - rim;
                UsCell loc{i, j, l};
                if (l < levels) {
                    if (edge) assert(cells.contains(loc));
                    assert(floors.contains(loc) != holes.contains(loc));
                    if (holes.contains(loc)) assert(!cells.contains(loc));
                } else if (edge)
                    assert(shell.erase(loc) == 1);
            }
    }
    assert(shell.empty());
    for (auto [a, bottom] : links) {
        assert(floors.contains(a) && !blocked.contains(a));
        assert(floors.contains(bottom) && !blocked.contains(bottom));
    }
    // Consume every open floor cell from one pavement door via horizontal steps and real stair links.
    for (auto cell : blocked) floors.erase(cell);
    assert(floors.contains(start));
    std::vector<UsCell> todo{start};
    while (!todo.empty()) {
        auto here = todo.back();
        todo.pop_back();
        if (!floors.erase(here)) continue;
        auto [x, y, l] = here;
        for (int k : {-1, 1}) {
            todo.emplace_back(x + k, y, l);
            todo.emplace_back(x, y + k, l);
        }
        for (auto [a, bottom] : links) {
            if (here == a) todo.push_back(bottom);
            if (here == bottom) todo.push_back(a);
        }
    }
    assert(floors.empty());
}

void usSample(std::uint64_t seed) {
    auto street = generate(seed);
    int towers = 0, index = 0;
    std::set<UsCell> occupied;
    assert(street.buildings_.size() == 10);
    for (const auto& b : street.buildings_) {
        if (b.width_ != 95) usPlan(b, occupied);
        if (b.storeys_ >= 12) {
            assert(b.width_ == 34 && b.storeys_ <= 60);
            ++towers;
        }
        for (const auto& p : b.pieces_) {
            assert(p.parent_ >= -1 && p.parent_ < index && p.otherSupport_ < index);
            assert(p.hp_ == p.maxHp_ && p.hp_ > 0);
            assert(p.yaw_ >= 0 && p.yaw_ < 360 && p.yaw_ % 90 == 0);
            assert(p.size_.x_ > 0 && p.size_.y_ > 0 && p.size_.z_ > 0);
            for (double c : {p.tint_.x_, p.tint_.y_, p.tint_.z_}) assert(c >= 0 && c <= 1);
            ++index;
        }
    }
    assert(towers == 1 && save(street).damage_.empty());
}

void usDestruction() {
    auto street = generate(31);
    std::vector<Piece*> flat;
    int office = -1, joint = -1;
    int bay = -1, arm = -1, lamp = -1, wire = -1, fly = -1;
    for (auto& b : street.buildings_)
        for (auto& p : b.pieces_) {
            int i = static_cast<int>(flat.size());
            flat.push_back(&p);
            if (usNamed(p, "UR_Spire") && p.level_ == 15) bay = i;
            if (usNamed(p, "UR_Office")) office = i;
            if (usNamed(p, "UR_GlassJoint")) joint = i;
            if (usNamed(p, "UR_Fly")) fly = i;
            if (usNamed(p, "UR_Arm")) arm = i;
            if (usNamed(p, "UR_Lamp")) lamp = i;
            if (usNamed(p, "UR_CrossWire")) wire = i;
        }
    assert(bay > 0 && wire > 0 && arm > 0 && lamp > 0);
    assert(!hit(street, -1, 1) && !hit(street, 0, -1));
    assert(hit(street, 0, 12) && flat[0]->hp_ == 288);
    assert(hit(street, flat[arm]->parent_, 150));
    assert(!flat[lamp]->hp_ && !flat[arm]->hp_);
    assert(hit(street, flat[wire]->otherSupport_, 150) && !flat[wire]->hp_);
    assert(fly > 0 && hit(street, flat[fly]->fourthSupport_, 150));
    assert(!flat[fly]->hp_ && !flat[fly + 1]->hp_);
    assert(office > 0 && joint > 0 && flammability(*flat[office]) == .4);
    assert(hit(street, office, 300) && std::string_view(flat[office]->mesh_) == "UR_Melt");
    assert(hit(street, joint, 300) && std::string_view(flat[joint]->mesh_) == "UR_Ruin");
    assert(hit(street, bay, 600));
    assert(std::string_view(flat[bay]->mesh_) == "UR_Burnt");
    assert(flammability(*flat[bay]) == .2);
    auto targets = fireTargets(street, bay);
    assert(!targets.empty() && flat[targets.front()]->level_ == 16);
    for (const auto* p : flat)
        if (p->parent_ == bay) assert(p->hp_ == 0);
    auto data = save(street);
    assert(data.damage_.size() > 6 && data.damage_.size() < 40);
    Street loaded{};
    assert(restore(data, loaded));
    assert(toJson(street) == toJson(loaded) && data.damage_ == save(loaded).damage_);
    data.damage_.push_back({0, 0});
    assert(!restore(data, loaded) && toJson(street) == toJson(loaded));
    Building sample{};
    for (int i = 0; i < 5; ++i) {
        sample.pieces_.push_back(*flat[bay]);
        sample.pieces_.back().hp_ = i < 2 ? 0 : 600;
    }
    assert(!burntOut(sample));
    sample.pieces_[2].hp_ = 0;
    assert(burntOut(sample));
}
}  // namespace

int main() {
    using namespace colony::urbstreet;
    for (std::uint64_t seed = 0; seed < 64; ++seed) usSample(seed);
    usSample(UINT64_MAX);
    for (std::uint64_t seed : {0u, 7u, 10u, 31u}) assert(toJson(seed) == toJson(generate(seed)));
    assert(toJson(7) != toJson(10));
    usDestruction();
    std::puts(
        "65 layouts passed: occupied cells, rings, shells, floor reachability, stairs, replay and damage.");
}
