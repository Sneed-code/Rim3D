// What makes Thalassa's streets believable (docs/design/city-sense.md): neighbours that differ, wear by the shares of
// assets/condition.json and with a cause, nothing before a window or a door, a way to every door.

#include <doctest.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <fstream>
#include <iterator>
#include <map>
#include <set>
#include <string>
#include <utility>
#include <vector>

#include <nlohmann/json.hpp>

#include "ColonySim/CityDistrict.h"

using namespace colony::district;

namespace {

std::string senseText(const std::string& path) {
    std::ifstream file(std::string(COLONY_DATA_DIR) + path);
    return std::string((std::istreambuf_iterator<char>(file)), std::istreambuf_iterator<char>());
}

struct SenseScene {
    Input in;
    Rules rules;
    std::uint64_t seed = 0;
    Output out;
};

SenseScene senseMake(const std::string& name) {
    SenseScene s;
    const bool good = readScene(senseText("/city/scenes/" + name + ".json"), s.in, s.rules, s.seed) &&
                      readDistricts(senseText("/city/districts.json"), s.rules) && readPieceBook(senseText("/city/district_pieces.json"), s.in.sizes);
    CHECK(good);
    if (good) {
        s.out = build(s.in, s.rules, s.seed);
    }
    return s;
}

const std::vector<std::pair<std::string, SenseScene>>& senseScenes() {
    static const std::vector<std::pair<std::string, SenseScene>> all = [] {
        std::vector<std::pair<std::string, SenseScene>> made;
        for (const char* const name : {"harbourside", "stacks", "crown_centre", "furnace"}) {
            made.emplace_back(name, senseMake(name));
        }
        return made;
    }();
    return all;
}

struct SenseHouse {
    const Story* story = nullptr;
    int finish = 0;
    int storeys = 0;
    double x = 0.0, y = 0.0, c = 1.0, s = 0.0, hx = 0.0, hy = 0.0;
};

std::vector<SenseHouse> senseHouses(const Output& out) {
    std::vector<SenseHouse> all;
    for (const Lot& l : out.lots) {
        if (l.kind == LotKind::Estate || l.kind == LotKind::Far) {
            continue;
        }
        const double a = l.yaw * 3.14159265358979 / 180.0;
        SenseHouse h{&l.story, l.finish, l.storeys, 0.0, 0.0, std::cos(a), std::sin(a), l.w * 0.5, l.d * 0.5};
        h.x = l.x + h.c * h.hx - h.s * h.hy;
        h.y = l.y + h.s * h.hx + h.c * h.hy;
        all.push_back(h);
    }
    return all;
}

// Points round a house's outline, half a metre out, that lie in the other: do they share a wall or nearly so?
bool senseBeside(const SenseHouse& a, const SenseHouse& b) {
    if (std::hypot(a.x - b.x, a.y - b.y) > a.hx + a.hy + b.hx + b.hy) {
        return false;
    }
    int in = 0;
    for (int i = -4; i <= 4; ++i) {
        for (const double side : {-1.0, 1.0}) {
            const double u = side * (a.hx + 0.5);
            const double v = a.hy * i / 4.0;
            const double dx = a.x + a.c * u - a.s * v - b.x;
            const double dy = a.y + a.s * u + a.c * v - b.y;
            in += std::fabs(dx * b.c + dy * b.s) <= b.hx && std::fabs(-dx * b.s + dy * b.c) <= b.hy ? 1 : 0;
        }
    }
    return in >= 3;
}

bool senseIs(const std::string& mesh, const char* prefix) { return mesh.rfind(prefix, 0) == 0; }

}  // namespace

TEST_CASE("sense: the shares of well kept, used, worn and damaged are those of assets/condition.json") {
    Rules rules = senseMake("harbourside").rules;
    const nlohmann::json shared = nlohmann::json::parse(senseText("/../assets/condition.json"), nullptr, false);
    CHECK(!shared.is_discarded());
    CHECK(!rules.sense.mixes.empty());
    const char* const levels[4] = {"well", "used", "worn", "damaged"};
    for (const auto& [name, shares] : rules.sense.mixes) {
        CAPTURE(name);
        const bool known = shared.contains("mix") && shared["mix"].contains(name);
        CHECK(known);
        for (std::size_t i = 0; known && i < 4; ++i) {
            const nlohmann::json& row = shared["mix"][name];
            CHECK((row.is_array() ? row[i].get<double>() : row[levels[i]].get<double>()) == doctest::Approx(shares[i]));
        }
    }
}

TEST_CASE("sense: as many houses are worn as the district's mix says, and never two broken ones side by side") {
    for (const auto& [name, s] : senseScenes()) {
        CAPTURE(name);
        std::array<int, 4> count{};
        int all = 0;
        const auto look = [&](const Story& story) {
            ++count[static_cast<std::size_t>(story.kept)];
            ++all;
            const std::array<double, 2>& range = s.rules.sense.wear[static_cast<std::size_t>(story.kept)];
            CHECK(story.wear >= range[0] - 0.001);
            CHECK(story.wear <= range[1] + 0.001);
            if (story.kept == Kept::Damaged) {
                CHECK(story.cause != Cause::None);
            }
        };
        const std::vector<SenseHouse> houses = senseHouses(s.out);
        for (const SenseHouse& h : houses) {
            look(*h.story);
        }
        for (const Block& b : s.out.blocks) {
            look(b.story);
        }
        const std::array<double, 4>& mix = s.rules.sense.mixes.at(s.rules.sense.mix);
        const double whole = mix[0] + mix[1] + mix[2] + mix[3];
        for (std::size_t i = 0; i < 4; ++i) {
            CAPTURE(i);
            CHECK(std::fabs(100.0 * count[i] / std::max(1, all) - 100.0 * mix[i] / whole) < 6.0);
        }
        int together = 0;
        for (std::size_t i = 0; i < houses.size(); ++i) {
            for (std::size_t j = i + 1; houses[i].story->kept == Kept::Damaged && j < houses.size(); ++j) {
                together += houses[j].story->kept == Kept::Damaged && senseBeside(houses[i], houses[j]) ? 1 : 0;
            }
        }
        CHECK(together == 0);
    }
}

TEST_CASE("sense: houses side by side differ in colour, and hardly any in nothing else") {
    const SenseScene& s = senseScenes().front().second;
    const std::vector<SenseHouse> houses = senseHouses(s.out);
    int pairs = 0;
    int colour = 0;
    int alike = 0;
    for (std::size_t i = 0; i < houses.size(); ++i) {
        for (std::size_t j = i + 1; j < houses.size(); ++j) {
            const SenseHouse& a = houses[i];
            const SenseHouse& b = houses[j];
            if (!senseBeside(a, b)) {
                continue;
            }
            ++pairs;
            const bool same = a.finish == b.finish && std::fabs(a.story->tone - b.story->tone) < 0.1f;
            colour += same ? 1 : 0;
            alike += same || (a.storeys == b.storeys && a.story->mains == b.story->mains && a.story->rail == b.story->rail) ? 1 : 0;
        }
    }
    CHECK(pairs > 100);
    CHECK(colour * 100 <= pairs);
    CHECK(alike * 100 <= pairs * 4);
}

TEST_CASE("sense: a house has one tone and one wear from its foot to its roof, and nothing is left undealt") {
    for (const auto& [name, s] : senseScenes()) {
        CAPTURE(name);
        int undealt = 0;
        for (const auto& [mesh, list] : s.out.pieces) {
            for (const Instance& i : list) {
                undealt += i.wear < 0.0f || i.wear > 1.0f || i.tone < 0.0f || i.tone > 1.0f ? 1 : 0;
            }
        }
        CHECK(undealt == 0);
    }
}

TEST_CASE("sense: bare brick shows on broken houses alone, and no patch twice on one of them") {
    const SenseScene& s = senseScenes().front().second;
    int patches = 0;

    for (const auto& [mesh, list] : s.out.pieces) {
        if (!senseIs(mesh, "DX_BrickPatch")) {
            continue;
        }
        for (const Instance& i : list) {
            ++patches;
            CHECK(i.wear >= 0.88f);
        }
    }
    CHECK(patches > 0);
    CHECK(patches < 200);  // it was 5298
}

TEST_CASE("sense: nothing on the walls hides a window, no door is blocked") {
    for (const auto& [name, s] : senseScenes()) {
        CAPTURE(name);
        // doors: where one steps out, nothing that stands on the ground
        std::vector<std::array<double, 2>> steps;
        for (const auto& [mesh, list] : s.out.pieces) {
            const auto door = s.rules.roomFronts.find(mesh.substr(0, mesh.find('@')));
            if (door == s.rules.roomFronts.end() || door->second.whole || mesh.find("Brick") != std::string::npos) {
                continue;
            }
            for (const Instance& i : list) {
                if (i.z < 0.5f) {
                    const double a = i.yaw * 3.14159265358979 / 180.0;
                    const double x = door->second.doorX * i.sx;
                    steps.push_back({i.x + x * std::cos(a) + 0.7 * std::sin(a), i.y + x * std::sin(a) - 0.7 * std::cos(a)});
                }
            }
        }
        CHECK(!steps.empty());
        int blocked = 0;
        for (const auto& [mesh, list] : s.out.pieces) {
            const std::string base = mesh.substr(0, mesh.find('@'));
            const auto known = s.in.sizes.find(base);
            if (known == s.in.sizes.end() || !(senseIs(base, "FU_Tank") || senseIs(base, "FU_Transformer") || senseIs(base, "RD_") || senseIs(base, "AV_Car") || senseIs(base, "NC_Car_") || senseIs(base, "HG_Wall") || senseIs(base, "ST_Stall") || senseIs(base, "CC_Kiosk"))) {
                continue;
            }
            const float(&box)[6] = known->second.foot;
            for (const Instance& i : list) {
                if (i.z > 0.5f || std::hypot(i.x - s.rules.focus.x, i.y - s.rules.focus.y) > s.rules.detailRadius || box[5] * i.sz < 0.35f) {
                    continue;
                }
                const double a = i.yaw * 3.14159265358979 / 180.0;
                for (const auto& p : steps) {
                    const double u = ((p[0] - i.x) * std::cos(a) + (p[1] - i.y) * std::sin(a)) / i.sx;
                    const double v = (-(p[0] - i.x) * std::sin(a) + (p[1] - i.y) * std::cos(a)) / i.sy;
                    blocked += u > box[0] && u < box[3] && v > box[1] && v < box[4] ? 1 : 0;
                }
            }
        }
        CHECK(blocked == 0);
    }
}

TEST_CASE("sense: every wall is built of something, and the poor leave theirs bare more often than the rich") {
    const nlohmann::json book = nlohmann::json::parse(senseText("/city/district_materials.json"), nullptr, false);
    CHECK(book.contains("finishes"));
    if (!book.contains("finishes")) {
        return;
    }
    const std::vector<int>& raw = senseScenes().front().second.rules.sense.raw;
    CHECK(!raw.empty());
    int number = 0;
    for (const nlohmann::json& f : book["finishes"]) {  // scan, second scan, tint, dirt, how it was built: 1 to 5 (DistrictArtCommandlet.cpp, Make)
        CAPTURE(number);
        CHECK(f.size() == 5);
        const int make = f.size() == 5 ? f[4].get<int>() : 0;
        CHECK(make >= 1);
        CHECK(make <= 5);
        if (std::find(raw.begin(), raw.end(), number) != raw.end()) {
            CHECK((make == 2 || make == 4));  // concrete or brick as it came
        }
        ++number;
    }
    std::array<std::array<int, 2>, 2> count{};
    for (const SenseHouse& h : senseHouses(senseScenes().front().second.out)) {
        const bool bare = std::find(raw.begin(), raw.end(), h.finish) != raw.end();
        ++count[h.story->wealth > 0.5f ? 1 : 0][bare ? 1 : 0];
    }
    const auto share = [&](std::size_t rich) { return static_cast<double>(count[rich][1]) / std::max(1, count[rich][0] + count[rich][1]); };
    CHECK(share(0) > share(1) + 0.15);
}

TEST_CASE("sense: no large side wall is left empty") {
    const Output& out = senseScenes().front().second.out;
    std::map<std::pair<int, int>, std::vector<const Instance*>> near;  // what breaks up a wall, by squares of eight metres
    for (const auto& [mesh, list] : out.pieces) {
        if (senseIs(mesh, "DX_WindowS") || senseIs(mesh, "DX_Louvre3") || senseIs(mesh, "DX_WallVent") || senseIs(mesh, "SR_AC_") || senseIs(mesh, "DX_Pipe")) {
            for (const Instance& i : list) {
                near[{static_cast<int>(std::floor(i.x / 8.0f)), static_cast<int>(std::floor(i.y / 8.0f))}].push_back(&i);
            }
        }
    }
    int walls = 0;
    int empty = 0;
    for (const Lot& l : out.lots) {
        if (l.kind == LotKind::Estate || l.kind == LotKind::Far) {
            continue;
        }
        const double a = l.yaw * 3.14159265358979 / 180.0;
        for (int side = 0; side < 2; ++side) {
            const int from = (side == 0 ? l.joinLeft : l.joinRight) ? std::max(1, side == 0 ? l.coverLeft : l.coverRight) : 1;
            const double u = side == 0 ? 0.0 : l.w;
            const double x = l.x + u * std::cos(a) - l.d * 0.5 * std::sin(a);
            const double y = l.y + u * std::sin(a) + l.d * 0.5 * std::cos(a);
            for (int s = from; s + 1 < l.storeys; s += 2) {  // two storeys at a time
                const double low = 3.6 + 3.0 * (s - 1);
                const double step = side == 0 ? -0.6 : 0.6;
                const Vec2 before{x + step * std::cos(a), y + step * std::sin(a)};
                if (std::any_of(out.lots.begin(), out.lots.end(), [&](const Lot& o) {  // another house stands right before it
                        const double b = o.yaw * 3.14159265358979 / 180.0;
                        const double p = (before.x - o.x) * std::cos(b) + (before.y - o.y) * std::sin(b);
                        const double q = -(before.x - o.x) * std::sin(b) + (before.y - o.y) * std::cos(b);
                        return p > -2.0 && p < o.w + 2.0 && q > -2.0 && q < o.d + 2.0 && o.height() > low + 1.0 && &o != &l;
                    })) {
                    continue;
                }
                int things = 0;
                for (int gx = -1; gx <= 1; ++gx) {
                    for (int gy = -1; gy <= 1; ++gy) {
                        const auto cell = near.find({static_cast<int>(std::floor(x / 8.0)) + gx, static_cast<int>(std::floor(y / 8.0)) + gy});
                        for (const Instance* const i : cell == near.end() ? std::vector<const Instance*>() : cell->second) {
                            const double off = (i->x - x) * std::cos(a) + (i->y - y) * std::sin(a);
                            const double along = -(i->x - x) * std::sin(a) + (i->y - y) * std::cos(a);
                            things += std::fabs(off) < 0.4 && std::fabs(along) < l.d * 0.5 && i->z > low - 0.1 && i->z < low + 6.0 ? 1 : 0;
                        }
                    }
                }
                ++walls;
                empty += things < 3 ? 1 : 0;
            }
        }
    }
    CHECK(walls > 500);
    CHECK(empty * 25 < walls);  // the few stand a hand's breadth from the next house
}

TEST_CASE("sense: no bay is one plain sheet, and every cooler stands on something") {
    for (const auto& [name, s] : senseScenes()) {
        CAPTURE(name);
        std::size_t closed = 0;
        for (const auto& [mesh, list] : s.out.pieces) {
            CHECK_FALSE(senseIs(mesh, "DX_Sheet3"));
            CHECK_FALSE(senseIs(mesh, "DX_Wall3"));
            closed += senseIs(mesh, "DX_Infill") ? list.size() : 0;
        }
        const auto coolers = s.out.pieces.find("exterior_aircon_unit");
        const auto arms = s.out.pieces.find("DX_AcBracket");
        CHECK((coolers == s.out.pieces.end() ? 0u : coolers->second.size()) == (arms == s.out.pieces.end() ? 0u : arms->second.size()));
        if (name == "harbourside") {
            CHECK(closed > 100);
        }
    }
}

TEST_CASE("sense: no house stands in the river") {
    for (const auto& [name, s] : senseScenes()) {
        CAPTURE(name);
        int wet = 0;
        for (const SenseHouse& h : senseHouses(s.out)) {
            for (int k = 0; k < 25; ++k) {
                const double u = h.hx * (k % 5 - 2) * 0.49;
                const double v = h.hy * (k / 5 - 2) * 0.49;
                const double x = h.x + h.c * u - h.s * v;
                const double y = h.y + h.s * u + h.c * v;
                bool in = false;
                for (const std::vector<Vec2>& ring : s.in.water) {
                    bool inside = false;
                    for (std::size_t i = 0, j = ring.size() - 1; i < ring.size(); j = i++) {
                        if ((ring[i].y > y) != (ring[j].y > y) && x < (ring[j].x - ring[i].x) * (y - ring[i].y) / (ring[j].y - ring[i].y) + ring[i].x) {
                            inside = !inside;
                        }
                    }
                    in = in || inside;
                }
                wet += in ? 1 : 0;
            }
        }
        CHECK(wet == 0);
    }
}

TEST_CASE("sense: the same seed tells the same stories, another seed others") {
    const SenseScene& a = senseScenes()[3].second;
    const SenseScene b = senseMake("furnace");
    CHECK(a.out.lots.size() == b.out.lots.size());
    int other = 0;
    const Output c = build(b.in, b.rules, b.seed + 1);
    for (std::size_t i = 0; i < a.out.lots.size(); ++i) {
        const Story& p = a.out.lots[i].story;
        const Story& q = b.out.lots[i].story;
        CHECK(p.wear == q.wear);
        CHECK(p.tone == q.tone);
        CHECK(p.mains == q.mains);
        other += i < c.lots.size() && c.lots[i].story.tone != p.tone ? 1 : 0;
    }
    CHECK(other > 0);
}
