// Bodies that come apart in lumps (game/Source/Rim3D/BodyShards.h, docs/design/golems.md "Coming apart"): every lump is closed, nothing of the
// skin is lost, laid stones stay whole, and nothing lets go before what hangs on it.
#include "doctest.h"

#include "../../../Source/Rim3D/BodyShards.h"

using namespace bodyshards;

namespace {

// A box of `n` by `n` quads a side.
void addBox(FSkin& skin, FPoint low, FPoint size, int n) {
    for (int axis = 0; axis < 3; ++axis) {
        for (int side = 0; side < 2; ++side) {
            const auto at = [&](int i, int j) {
                std::array<float, 3> p{};
                p[static_cast<size_t>(axis)] = static_cast<float>(side);
                p[static_cast<size_t>((axis + 1) % 3)] = static_cast<float>(i) / static_cast<float>(n);
                p[static_cast<size_t>((axis + 2) % 3)] = static_cast<float>(j) / static_cast<float>(n);
                return FPoint{low.X + size.X * p[0], low.Y + size.Y * p[1], low.Z + size.Z * p[2]};
            };
            for (int i = 0; i < n; ++i) {
                for (int j = 0; j < n; ++j) {
                    std::array<FPoint, 4> q{at(i, j), at(i + 1, j), at(i + 1, j + 1), at(i, j + 1)};
                    if (side == 0) std::swap(q[1], q[3]);
                    const uint32_t first = static_cast<uint32_t>(skin.Places.size());
                    for (const FPoint& p : q) {
                        skin.Places.push_back(p);
                        skin.Normals.push_back({0.0f, 0.0f, 1.0f});
                        skin.Uv.push_back({p.X, p.Y});
                    }
                    for (const uint32_t c : {0u, 1u, 2u, 0u, 2u, 3u}) skin.Corners.push_back(first + c);
                    skin.Paint.push_back(axis);
                    skin.Paint.push_back(axis);
                }
            }
        }
    }
}

double volume(const FSkin& skin) {
    double sum = 0.0;
    for (size_t i = 0; i + 2 < skin.Corners.size(); i += 3) {
        sum += static_cast<double>(Dot(skin.Places[skin.Corners[i]], Cross(skin.Places[skin.Corners[i + 1]], skin.Places[skin.Corners[i + 2]]))) / 6.0;
    }
    return sum;
}

bool closed(const FSkin& skin) {
    const std::vector<uint32_t> same = Weld(skin.Places, 0.01f);
    std::map<std::array<uint32_t, 2>, int> edges;
    for (size_t i = 0; i < skin.Corners.size(); ++i) {
        const uint32_t a = same[skin.Corners[i]], b = same[skin.Corners[i % 3 == 2 ? i - 2 : i + 1]];
        if (a != b) edges[{std::min(a, b), std::max(a, b)}] += a < b ? 1 : -1;
    }
    for (const auto& [edge, turns] : edges) {
        if (turns != 0) return false;
    }
    return true;
}

}  // namespace

TEST_CASE("body shards: one skin breaks into closed lumps that keep all of it") {
    FSkin skin;
    addBox(skin, {-50.0f, -40.0f, 0.0f}, {100.0f, 80.0f, 200.0f}, 12);
    const std::vector<FLump> lumps = Split(skin, 40.0f, 30, 7);
    CHECK(lumps.size() > 6);
    CHECK(lumps.size() <= 30);
    size_t outside = 0;
    for (const FLump& lump : lumps) {
        outside += lump.Raw;
        CHECK(lump.Skin.Corners.size() > lump.Raw);
        CHECK(closed(lump.Skin));
        CHECK(lump.Skin.Paint.size() * 3 == lump.Skin.Corners.size());
        CHECK(volume(lump.Skin) > 0.0);
    }
    CHECK(outside == skin.Corners.size());
    const std::vector<FLump> again = Split(skin, 40.0f, 30, 7);
    CHECK(again.size() == lumps.size());
    CHECK(again.back().Middle.X == lumps.back().Middle.X);
}

TEST_CASE("body shards: laid stones stay whole and pebbles stay on them") {
    FSkin skin;
    addBox(skin, {0.0f, 0.0f, 0.0f}, {40.0f, 40.0f, 40.0f}, 3);
    addBox(skin, {0.0f, 0.0f, 41.0f}, {42.0f, 38.0f, 40.0f}, 3);
    addBox(skin, {5.0f, 5.0f, 82.0f}, {5.0f, 5.0f, 5.0f}, 1);
    const std::vector<FLump> lumps = Split(skin, 46.0f, 40, 3);
    CHECK(lumps.size() == 2);
    for (const FLump& lump : lumps) CHECK(lump.Raw == lump.Skin.Corners.size());
    CHECK(Split(skin, 46.0f, 1, 3).size() == 1);
    CHECK(Split(FSkin{}, 46.0f, 4, 3).empty());
}

TEST_CASE("body shards: nothing lets go before what hangs on it") {
    //                         body  chest  head  arm   hand  leg
    const std::vector<float> high{1.0f, 1.6f, 2.0f, 1.7f, 0.6f, 0.5f};
    const std::vector<int> parents{-1, 0, 1, 1, 3, 0};
    for (const bool up : {false, true}) {
        const std::vector<float> order = Order(high, parents, up);
        for (size_t i = 1; i < order.size(); ++i) CHECK(order[i] <= order[static_cast<size_t>(parents[i])]);
    }
    CHECK(Order(high, parents, false)[2] == doctest::Approx(0.0f));
}

TEST_CASE("body shards: every stuff has a fall of its own") {
    for (const char* name : {"stone", "statue", "iron", "clay", "ice", "glass", "slag", "cask"}) {
        const FFall* fall = FindFall(name);
        CHECK(fall != nullptr);
        if (fall == nullptr) continue;
        CHECK(fall->Most <= 64);
        const FPoint v = Thrown(*fall, {0.0f, 100.0f, 0.0f}, {}, {0.0f, 0.0f, 0.0f});
        CHECK(v.Y >= fall->Slow);
        CHECK(Long(v) <= 1.5f * (fall->Fast + fall->Up));
    }
    CHECK(FindFall("china") == nullptr);
}
