#include "doctest.h"

#include "ColonySim/Holes.h"
#include "ColonySim/Things.h"
#include "ColonySim/WallFracture.h"

#include <cmath>
#include <vector>

namespace wfx = colony::wallfx;

namespace {

// A straight east-west wall cell as the game draws it: base course, wall and cap, each a post and two arms (metres).
std::vector<wfx::Box> wallHolesStraight() {
    std::vector<wfx::Box> boxes;
    const auto add = [&](float cx, float hx, float hy, float z0, float z1) {
        wfx::Box b;
        b.centre = wfx::V3{cx, 0.0f, (z0 + z1) * 0.5f};
        b.half = wfx::V3{hx, hy, (z1 - z0) * 0.5f};
        boxes.push_back(b);
    };
    for (const float cx : {-0.375f, 0.0f, 0.375f}) {
        const float hx = cx == 0.0f ? 0.25f : 0.125f;
        add(cx, hx, 0.27f, 0.0f, 0.35f);
        add(cx, hx, 0.25f, 0.0f, 2.92f);
        add(cx, hx, 0.27f, 2.92f, 3.0f);
    }
    return boxes;
}

int wallHolesGone(const wfx::Carved& c) {
    int n = 0;
    for (const wfx::PieceState s : c.state) {
        n += s != wfx::PieceState::There ? 1 : 0;
    }
    return n;
}

}  // namespace

TEST_CASE("Wall holes: the log keeps each hit and repair closes the newest first") {
    entt::registry reg;
    const colony::Entity wall = reg.create();
    reg.emplace<colony::HitPoints>(wall, colony::HitPoints{300, 300});
    colony::Holes::note(reg, wall, 0.5f, 0.2f, 1.0f, 300, 40, colony::HoleKind::Shot);
    colony::Holes::note(reg, wall, 0.5f, 0.2f, 2.0f, 260, 60, colony::HoleKind::Blast);
    const colony::BuildingHoles& holes = reg.get<colony::BuildingHoles>(wall);
    CHECK(holes.hits.size() == 2);
    if (holes.hits.size() != 2) {
        return;
    }
    CHECK(colony::Holes::shown(holes.hits[0], 200) == 40);
    CHECK(colony::Holes::shown(holes.hits[1], 200) == 60);
    // Half mended: the blast's hole half closed, the shot's still there.
    CHECK(colony::Holes::shown(holes.hits[1], 230) == 30);
    CHECK(colony::Holes::shown(holes.hits[0], 230) == 40);
    colony::Holes::trim(reg, wall, 265, 300);
    CHECK(reg.all_of<colony::BuildingHoles>(wall));
    if (!reg.all_of<colony::BuildingHoles>(wall)) {
        return;
    }
    CHECK(reg.get<colony::BuildingHoles>(wall).hits.size() == 1);
    colony::Holes::trim(reg, wall, 300, 300);
    CHECK_FALSE(reg.all_of<colony::BuildingHoles>(wall));
    // No damage, no hit; never more than the building had.
    colony::Holes::note(reg, wall, 0, 0, 0, 10, 0, colony::HoleKind::Blow);
    CHECK_FALSE(reg.all_of<colony::BuildingHoles>(wall));
    colony::Holes::note(reg, wall, 0, 0, 0, 10, 50, colony::HoleKind::Blow);
    CHECK(reg.get<colony::BuildingHoles>(wall).hits[0].damage == 10);
}

TEST_CASE("Wall holes: a long fight's log stays small") {
    entt::registry reg;
    const colony::Entity wall = reg.create();
    int hp = 5000;
    for (int i = 0; i < 200; ++i) {
        colony::Holes::note(reg, wall, 0, 0, 1, hp, 5, colony::HoleKind::Shot);
        hp -= 5;
    }
    const colony::BuildingHoles& holes = reg.get<colony::BuildingHoles>(wall);
    CHECK(holes.hits.size() == colony::Holes::kMaxHits);
    int total = 0;
    for (const colony::HoleHit& h : holes.hits) {
        total += h.damage;
    }
    CHECK(total == 1000);
}

TEST_CASE("Wall holes: every pattern cuts the whole wall into pieces, the same each time") {
    for (const wfx::Pattern pattern : {wfx::Pattern::Masonry, wfx::Pattern::Concrete, wfx::Pattern::Frame, wfx::Pattern::Sheet}) {
        CAPTURE(static_cast<int>(pattern));
        const wfx::Kit a = wfx::makeKit(wallHolesStraight(), pattern, 7);
        const wfx::Kit b = wfx::makeKit(wallHolesStraight(), pattern, 7);
        CHECK(a.pieces.size() > 20);
        if (a.pieces.size() <= 20) {
            continue;
        }
        CHECK(a.pieces.size() == b.pieces.size());
        CHECK(a.triangles == b.triangles);
        // Post and arms joined into one box a layer.
        CHECK(a.boxes.size() == 3);
        if (pattern == wfx::Pattern::Masonry || pattern == wfx::Pattern::Concrete) {
            // Solid: the pieces fill the wall (1 x 0.5 x 2.57, plus base course and cap 0.54 wide).
            const float wall = 1.0f * 0.5f * (2.92f - 0.35f) + 1.0f * 0.54f * (0.35f + 0.08f);
            CHECK(a.volume == doctest::Approx(wall).epsilon(0.03));
        } else {
            CHECK(a.volume < 0.6f);  // hollow between the skins
        }
        CHECK(a.bars.empty() == (pattern != wfx::Pattern::Concrete));
        int anchors = 0;
        for (const wfx::Piece& p : a.pieces) {
            for (const wfx::Face& f : p.faces) {
                anchors += f.anchor ? 1 : 0;
            }
        }
        CHECK(anchors > 4);
        // Nothing hit: nothing gone.
        CHECK(wallHolesGone(wfx::carve(a, {}, 300)) == 0);
    }
}

TEST_CASE("Wall holes: more damage knocks out more, and mending puts it back in reverse") {
    const wfx::Kit kit = wfx::makeKit(wallHolesStraight(), wfx::Pattern::Concrete, 3);
    std::vector<wfx::Hit> hits;
    int hp = 400;
    for (int i = 0; i < 12; ++i) {
        wfx::Hit h;
        h.at = wfx::V3{-0.1f + 0.02f * static_cast<float>(i), 0.25f, 1.3f};
        h.damage = 12;
        h.hpBefore = hp;
        h.kind = 0;
        hp -= 12;
        hits.push_back(h);
    }
    const wfx::Carved all = wfx::carve(kit, hits, 400);
    std::vector<wfx::Hit> fewer(hits.begin(), hits.begin() + 6);
    const wfx::Carved half = wfx::carve(kit, fewer, 400);
    CHECK(wallHolesGone(all) > wallHolesGone(half));
    CHECK(wallHolesGone(half) > 0);
    // What the first hits knocked out is the same whatever came after (so repair takes the newest away first).
    for (std::size_t p = 0; p < kit.pieces.size(); ++p) {
        if (half.state[p] == wfx::PieceState::KnockedOut) {
            CHECK(all.state[p] == wfx::PieceState::KnockedOut);
        }
    }
    // Shots from the north chip the north face first: what went is on that side.
    float y = 0.0f;
    int n = 0;
    for (std::size_t p = 0; p < kit.pieces.size(); ++p) {
        if (half.state[p] == wfx::PieceState::KnockedOut) {
            y += kit.pieces[p].centre.y;
            ++n;
        }
    }
    CHECK(y / static_cast<float>(n) > 0.0f);
    CHECK(wfx::volumeGone(0.0f) == 0.0f);
    CHECK(wfx::volumeGone(0.1f) < 0.05f);
    CHECK(wfx::volumeGone(1.0f) == doctest::Approx(0.85f));
}

TEST_CASE("Wall holes: what nothing holds up falls, the bars show in the hole") {
    const wfx::Kit kit = wfx::makeKit(wallHolesStraight(), wfx::Pattern::Concrete, 11);
    // A blast that takes the whole lower half out.
    std::vector<wfx::Hit> hits;
    wfx::Hit h;
    h.at = wfx::V3{0.0f, 1.2f, 0.8f};
    h.damage = 380;
    h.hpBefore = 400;
    h.kind = 2;
    hits.push_back(h);
    const wfx::Carved c = wfx::carve(kit, hits, 400);
    CHECK(c.goneVolume > kit.volume * 0.5f);
    int runs = 0;
    for (const wfx::Bar& bar : kit.bars) {
        runs += static_cast<int>(wfx::barRuns(kit, bar, c, c.push[0]).size());
    }
    CHECK(runs > 0);
    // An island: every piece marked fell has an island number, every one knocked out a hit.
    for (std::size_t p = 0; p < kit.pieces.size(); ++p) {
        if (c.state[p] == wfx::PieceState::Fell) {
            CHECK(c.island[p] >= 0);
        }
        if (c.state[p] == wfx::PieceState::KnockedOut) {
            CHECK(c.by[p] == 0);
        }
    }
}
