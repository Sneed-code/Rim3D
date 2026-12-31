// The big city breaking by rule (docs/design/city-breaking.md): glass, holes, floors and whole houses, what is saved of it, and that a city nobody
// has touched is left alone.
#include "ColonySim/CityBreak.h"
#include "ColonySim/CityDistrict.h"

#include <doctest.h>

#include <algorithm>
#include <cmath>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>

using namespace colony::district;

#define CITYBREAK_NEED(...)                                 \
    do {                                                    \
        const bool needOk = static_cast<bool>(__VA_ARGS__); \
        CHECK(needOk);                                      \
        if (!needOk) {                                      \
            return;                                         \
        }                                                   \
    } while (0)

namespace {

std::string cityBreakText(const std::string& name) {
    std::ifstream in(std::string(COLONY_DATA_DIR) + "/city/" + name, std::ios::binary);
    std::stringstream all;
    all << in.rdbuf();
    return all.str();
}

struct CityBreakPlace {
    Output city;
    PieceBook book;
    Rules rules;
    BreakRules how;
    bool good = false;
};

const CityBreakPlace& cityBreakPlace() {
    static const CityBreakPlace place = [] {
        CityBreakPlace p;
        Input in;
        std::uint64_t seed = 0;
        std::string error;
        p.good = readScene(cityBreakText("scenes/harbourside.json"), in, p.rules, seed) && readDistricts(cityBreakText("districts.json"), p.rules) &&
                 readPieceBook(cityBreakText("district_pieces.json"), p.book) && readBreaking(cityBreakText("breaking.json"), p.how, error);
        if (p.good) {
            p.city = build(in, p.rules, seed);
        }
        return p;
    }();
    return place;
}

struct CityBreakFront {
    int house = -1;
    Vec3 at;    // the middle of its front, on the first floor
    Vec3 into;  // the way in
};

// A plain house of several storeys whose front looks over open ground.
CityBreakFront cityBreakFront(const Breaking& b, int storeys) {
    for (std::size_t n = 0; n < b.houses().size(); ++n) {
        const Breaking::House& h = b.houses()[n];
        if (h.ns < storeys || h.wide || h.whole >= 0 || h.w < 6.0) {
            continue;
        }
        CityBreakFront f;
        f.house = static_cast<int>(n);
        f.into = {-h.s, h.c, 0.0};
        const double out = h.d * 0.5;
        f.at = {h.x + h.s * out, h.y - h.c * out, h.first + 1.4};
        const Vec3 from{f.at.x - f.into.x * 7.0, f.at.y - f.into.y * 7.0, f.at.z};
        const Vec3 to{f.at.x + f.into.x * 3.0, f.at.y + f.into.y * 3.0, f.at.z};
        double t = 0.0;
        if (b.houseAt(from.x, from.y) < 0 && b.ray(from, to, t) && t > 0.35) {
            return f;
        }
    }
    return {};
}

int cityBreakCount(const Breaking& b, BreakOp::What what, std::size_t from = 0) {
    return static_cast<int>(std::count_if(b.ops().begin() + static_cast<std::ptrdiff_t>(from), b.ops().end(), [&](const BreakOp& o) { return o.what == what; }));
}

std::vector<BreakGround> cityBreakRun(Breaking& b, double from, double seconds) {
    std::vector<BreakGround> all;
    for (double t = from; t < from + seconds; t += 0.1) {
        b.step(t);
        for (BreakGround& g : b.takeGround()) {
            all.push_back(std::move(g));
        }
    }
    return all;
}

}  // namespace

TEST_CASE("city breaking: a city nobody touched stays as it was built") {
    const CityBreakPlace& p = cityBreakPlace();
    CITYBREAK_NEED(p.good);
    Breaking b;
    b.set(p.city, p.book, p.rules, p.how);
    CHECK(b.ready());
    b.step(1.0);
    CHECK(b.ops().empty());
    CHECK(b.marks().empty());
    CHECK(b.takeGround().empty());
    Output again = p.city;
    b.apply(again);
    std::size_t before = 0, after = 0;
    for (const auto& [mesh, list] : p.city.pieces) {
        before += list.size();
    }
    for (const auto& [mesh, list] : again.pieces) {
        after += list.size();
    }
    CHECK(before == after);
}

TEST_CASE("city breaking: bullets break glass, a shell makes a hole, more of them take the wall") {
    const CityBreakPlace& p = cityBreakPlace();
    CITYBREAK_NEED(p.good);
    Breaking b;
    b.set(p.city, p.book, p.rules, p.how);
    const CityBreakFront f = cityBreakFront(b, 3);
    CITYBREAK_NEED(f.house >= 0);
    const auto shoot = [&](double side, double up, float amount) {
        const Vec3 from{f.at.x - f.into.x * 6.0 + f.into.y * side, f.at.y - f.into.y * 6.0 - f.into.x * side, f.at.z + up};
        const Vec3 to{from.x + f.into.x * 9.0, from.y + f.into.y * 9.0, from.z};
        double t = 0.0;
        return b.ray(from, to, t) ? b.hit({from.x + (to.x - from.x) * t, from.y + (to.y - from.y) * t, from.z}, f.into, amount) : 0.0f;
    };
    shoot(0.0, 0.0, 6.0f);
    CHECK(b.standing(f.house) == doctest::Approx(1.0));
    for (int n = 0; n < 12 && cityBreakCount(b, BreakOp::What::Burst) == 0; ++n) {
        shoot(-2.0 + 0.4 * n, 0.0, 40.0f);
    }
    CHECK(cityBreakCount(b, BreakOp::What::Burst) > 0);
    int holes = 0;
    for (int n = 0; n < 8 && holes == 0; ++n) {
        shoot(0.0, -0.2, 260.0f);
        const std::vector<BreakMark> marks = b.marks();
        holes = static_cast<int>(std::count_if(marks.begin(), marks.end(), [](const BreakMark& m) { return m.what == 3; }));
    }
    CHECK(holes > 0);
    bool bites = false;
    for (const BreakOp& o : b.ops()) {
        bites = bites || !o.bites.empty();
        CHECK(o.bites.size() <= static_cast<std::size_t>(kMostBites));
    }
    CHECK(bites);
    CHECK(b.standing(f.house) > 0.9);  // one wall is no house
    // The whole bay out: a ragged hole and a heap under it, the walls round it cracked; the pieces in its corners go with the next blow.
    const auto added = [&](const char* name) {
        return std::count_if(b.ops().begin(), b.ops().end(), [&](const BreakOp& o) { return o.what == BreakOp::What::Add && o.mesh.rfind(name, 0) == 0; });
    };
    for (int n = 0; n < 12 && added("BR_Heap") == 0; ++n) {
        shoot(0.0, -0.2, 260.0f);
    }
    CHECK(added("BR_Heap") == 1);
    CHECK(added("BR_Edge") == 0);
    CHECK(std::any_of(b.ops().begin(), b.ops().end(), [](const BreakOp& o) { return o.mesh.rfind("BR_", 0) != 0 && o.bites.empty() && o.quiet && o.at.wear > 0.95f; }));
    b.hit(f.at, f.into, 1100.0f);
    CHECK(added("BR_Edge") == 1);
    CHECK(added("BR_Heap") == 1);
}

TEST_CASE("city breaking: enough of it brings the house down, and rubble lies there") {
    const CityBreakPlace& p = cityBreakPlace();
    CITYBREAK_NEED(p.good);
    for (const bool kept : {false, true}) {
        BreakRules how = p.how;
        Breaking b;
        b.set(p.city, p.book, p.rules, how);
        const CityBreakFront f = cityBreakFront(b, 4);
        CITYBREAK_NEED(f.house >= 0);
        if (kept) {  // one that is to stay up, whatever happens to it
            const Breaking::House h = b.houses()[static_cast<std::size_t>(f.house)];
            for (const Lot& l : p.city.lots) {
                if (std::fabs(l.x + h.c * l.w * 0.5 - h.s * l.d * 0.5 - h.x) + std::fabs(l.y + h.s * l.w * 0.5 + h.c * l.d * 0.5 - h.y) < 0.01) {
                    how.keep.push_back(l.id);
                }
            }
            CHECK_FALSE(how.keep.empty());
            b.set(p.city, p.book, p.rules, how);
        }
        const Breaking::House h = b.houses()[static_cast<std::size_t>(f.house)];
        std::vector<BreakGround> ground;
        double now = 1.0;
        for (int n = 0; n < 40 && b.standing(f.house) > (kept ? 0.75 : 0.0); ++n) {
            const double along = (n % 5 - 2) * h.w * 0.2, deep = (n / 5 % 4 - 1.5) * h.d * 0.25;
            b.blast({h.x + h.c * along - h.s * deep, h.y + h.s * along + h.c * deep, 1.5}, 5.0, 9000.0f, 9000.0f, 0.5f);
            for (BreakGround& g : cityBreakRun(b, now, 6.0)) {
                ground.push_back(std::move(g));
            }
            now += 6.0;
        }
        const auto count = [&](BreakGround::What what) { return std::count_if(ground.begin(), ground.end(), [&](const BreakGround& g) { return g.what == what && g.house == f.house; }); };
        INFO("kept ", kept, " standing ", b.standing(f.house));
        if (kept) {
            CHECK(count(BreakGround::What::Falls) == 0);
            CHECK(b.standing(f.house) > 0.3);
            continue;
        }
        CHECK(b.standing(f.house) == doctest::Approx(0.0));
        CHECK(count(BreakGround::What::Falls) > 0);  // it is seen to come
        CHECK(count(BreakGround::What::Landed) > 0);
        CHECK(cityBreakCount(b, BreakOp::What::Fall) > 0);
        CHECK_FALSE(b.falling());
        // Nothing of it hangs in the air.
        Output left;
        b.apply(left);
        int hanging = 0;
        for (const auto& [mesh, list] : left.pieces) {
            for (const Instance& i : list) {
                const double x = static_cast<double>(i.x) - h.x, y = static_cast<double>(i.y) - h.y;
                hanging += std::fabs(x * h.c + y * h.s) < h.w * 0.5 - 0.7 && std::fabs(y * h.c - x * h.s) < h.d * 0.5 - 0.7 && static_cast<double>(i.z) > h.first + 2.0 ? 1 : 0;
            }
        }
        CHECK(hanging == 0);
        // All of it is in the save, once: what was hit first and then went down with its house too.
        const std::vector<BreakMark> marks = b.marks();
        Breaking again;
        again.set(p.city, p.book, p.rules, how);
        again.restore(marks);
        const std::vector<BreakMark> back = again.marks();
        CHECK(back.size() == marks.size());
        CHECK(std::equal(marks.begin(), marks.end(), back.begin(), back.end(), [](const BreakMark& m, const BreakMark& o) {
            return m.what == o.what && m.kind == o.kind && m.day == o.day && std::fabs(m.x - o.x) + std::fabs(m.y - o.y) + std::fabs(m.z - o.z) + std::fabs(m.yaw - o.yaw) + std::fabs(m.taken - o.taken) + std::fabs(m.size - o.size) < 0.01f;
        }));
    }
}

TEST_CASE("city breaking: saved as a short list, back as it was, and mended by itself") {
    const CityBreakPlace& p = cityBreakPlace();
    CITYBREAK_NEED(p.good);
    Breaking b;
    b.set(p.city, p.book, p.rules, p.how);
    b.setDay(1000);
    const CityBreakFront f = cityBreakFront(b, 3);
    CITYBREAK_NEED(f.house >= 0);
    b.blast({f.at.x - f.into.x * 1.0, f.at.y - f.into.y * 1.0, 1.5}, 5.0, 1500.0f, 800.0f, 0.5f);
    b.hit(f.at, f.into, 700.0f);
    cityBreakRun(b, 1.0, 8.0);
    const std::vector<BreakMark> marks = b.marks();
    CHECK(marks.size() > 3);
    CHECK(marks.size() < 400);
    Breaking c;
    c.set(p.city, p.book, p.rules, p.how);
    c.setDay(5000);
    c.restore(marks);
    CHECK(cityBreakCount(c, BreakOp::What::Burst) == 0);  // no show
    const std::vector<BreakMark> again = c.marks();
    CHECK(again.size() == marks.size());
    for (std::size_t n = 0; n < std::min(marks.size(), again.size()); ++n) {
        const BreakMark& m = marks[n];
        const BreakMark& o = again[n];
        INFO(n, " ", static_cast<int>(m.what), " ", m.kind, " / ", static_cast<int>(o.what), " ", o.kind);
        CHECK((m.what == o.what && m.kind == o.kind && m.x == o.x && m.y == o.y && m.z == o.z && m.taken == o.taken && m.size == o.size && m.day == o.day));
    }
    // The same pieces are drawn after a load.
    Output one, two;
    b.apply(one);
    c.apply(two);
    for (const auto& [mesh, list] : one.pieces) {
        INFO(mesh);
        CHECK(list.size() == two.pieces[mesh].size());
    }
    CHECK(Breaking::mended(marks, p.how, 1000 + 86400LL * 400).empty());
    CHECK(Breaking::mended(marks, p.how, 1001).size() == marks.size());
    c.restore({});
    CHECK(c.marks().empty());
    CHECK(c.standing(f.house) == doctest::Approx(1.0));
}

TEST_CASE("city breaking: the same blows break the same things") {
    const CityBreakPlace& p = cityBreakPlace();
    CITYBREAK_NEED(p.good);
    std::vector<std::string> seen;
    for (int turn = 0; turn < 2; ++turn) {
        Breaking b;
        b.set(p.city, p.book, p.rules, p.how);
        const CityBreakFront f = cityBreakFront(b, 3);
        CITYBREAK_NEED(f.house >= 0);
        b.blast({f.at.x, f.at.y, 2.0}, 6.0, 4000.0f, 4000.0f, 0.5f);
        b.press({f.at.x, f.at.y}, 20.0, 9000.0, {1.0, 0.0}, 0.0, 40.0, 6);
        cityBreakRun(b, 1.0, 8.0);
        std::string all;
        for (const BreakOp& o : b.ops()) {
            all += o.mesh + std::to_string(static_cast<int>(o.what)) + std::to_string(o.at.x) + std::to_string(o.at.z) + ";";
        }
        seen.push_back(all);
    }
    CHECK(seen[0].size() > 100);
    CHECK(seen[0] == seen[1]);
}
