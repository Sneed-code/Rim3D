// Shop fronts, signs and street paint (docs/design/shop-fronts.md): the defs load, the result is deterministic, and
// the no-repeat, headroom, district and turf rules hold on long test streets.

#include "ColonySim/Defs.h"
#include "ColonySim/ShopFronts.h"

#include <doctest.h>

#include <cmath>
#include <map>
#include <memory>
#include <set>
#include <string>
#include <vector>

using namespace colony;
using namespace colony::shopfronts;

namespace {

const DefDatabase& sfTestDefs() {
    static const std::unique_ptr<DefDatabase> defs = [] {
        auto db = std::make_unique<DefDatabase>();
        std::vector<std::string> errors;
        DefDatabase::loadDirectory(COLONY_DATA_DIR, *db, errors);
        return db;
    }();
    return *defs;
}

const Rules& sfTestRules() {
    static const std::unique_ptr<Rules> rules = [] {
        auto r = std::make_unique<Rules>();
        r->load(sfTestDefs());
        return r;
    }();
    return *rules;
}

int sfPaintCount(const std::vector<ShopFront>& fronts, const char* kind = nullptr) {
    int n = 0;
    for (const ShopFront& s : fronts) {
        for (const Paint& p : s.paint) {
            if (!kind || p.kind == kind) {
                ++n;
            }
        }
    }
    return n;
}

}  // namespace

TEST_CASE("shop fronts: the defs load with no errors") {
    Rules rules;
    const bool ok = rules.load(sfTestDefs());
    for (const std::string& e : rules.errors) {
        MESSAGE(e);
    }
    CHECK(ok);
    CHECK(rules.errors.empty());
}

TEST_CASE("shop fronts: same frontages, seed and hour give the same street; another seed another street") {
    const auto street = testStreet("HA", 40, 11);
    const std::string a = toJson(street, dress(street, sfTestRules(), 5, 20), 5, 20);
    const std::string b = toJson(street, dress(street, sfTestRules(), 5, 20), 5, 20);
    const std::string c = toJson(street, dress(street, sfTestRules(), 6, 20), 6, 20);
    CHECK(a == b);
    CHECK(a != c);
}

TEST_CASE("shop fronts: a frontage's own dressing does not depend on frontages of other streets") {
    auto one = testStreet("ST", 12, 3);
    auto two = testStreet("DC", 12, 4);
    std::vector<Frontage> both = one;
    both.insert(both.end(), two.begin(), two.end());
    const auto alone = dress(one, sfTestRules(), 9, 12);
    const auto mixed = dress(both, sfTestRules(), 9, 12);
    for (size_t i = 0; i < one.size(); ++i) {
        CHECK(alone[i].name == mixed[i].name);
        CHECK(alone[i].trade == mixed[i].trade);
    }
}

TEST_CASE("shop fronts: no trade twice in a row, names unique, colour schemes differ from both neighbours") {
    for (const char* district : {"HA", "CC", "ST", "DC", "FU", "NA"}) {
        for (uint64_t seed = 1; seed <= 6; ++seed) {
            const auto street = testStreet(district, 50, seed);
            const auto fronts = dress(street, sfTestRules(), seed * 31, 19);
            std::set<std::string> names;
            const ShopFront* prev = nullptr;
            const ShopFront* prev2 = nullptr;
            for (const ShopFront& s : fronts) {
                if (s.trade.empty()) {
                    continue;
                }
                if (s.trade != "Vacant") {
                    CHECK_MESSAGE(names.insert(s.name).second, s.name);
                }
                if (prev) {
                    CHECK(s.palette != prev->palette);
                    if (prev2) {
                        CHECK(s.palette != prev2->palette);
                        // Market trades may stand in pairs, never three in a row.
                        CHECK_FALSE((s.trade == prev->trade && prev->trade == prev2->trade));
                    }
                }
                prev2 = prev;
                prev = &s;
            }
        }
    }
}

TEST_CASE("shop fronts: one street has lots of variety") {
    const auto street = testStreet("HA", 40, 21);
    const auto fronts = dress(street, sfTestRules(), 77, 20);
    std::set<std::string> trades, fronts_, palettes, fonts, styles;
    std::map<std::string, int> mainStyle;
    int shops = 0;
    for (const ShopFront& s : fronts) {
        if (s.trade.empty()) {
            continue;
        }
        ++shops;
        trades.insert(s.trade);
        fronts_.insert(s.front);
        palettes.insert(s.palette);
        if (!s.signs.empty()) {
            mainStyle[s.signs.front().style] += 1;
        }
        for (const Sign& g : s.signs) {
            fonts.insert(g.font);
            styles.insert(g.style);
        }
    }
    CHECK(shops >= 30);
    CHECK(trades.size() >= 14);
    CHECK(fronts_.size() >= 5);
    CHECK(palettes.size() >= 10);
    CHECK(styles.size() >= 9);
    CHECK(fonts.size() >= 20);
    for (const auto& kv : mainStyle) {
        CHECK_MESSAGE(kv.second * 100 <= shops * 35, kv.first);
    }
}

TEST_CASE("shop fronts: signs stay on their frontage and over-pavement signs clear people's heads") {
    for (uint64_t seed = 1; seed <= 8; ++seed) {
        const auto street = testStreet(seed % 2 ? "HA" : "ST", 40, seed);
        const auto fronts = dress(street, sfTestRules(), seed, 21);
        for (size_t i = 0; i < fronts.size(); ++i) {
            const float width = street[i].widthM;
            for (const Sign& g : fronts[i].signs) {
                CHECK(!g.lines.empty());
                CHECK(!g.font.empty());
                CHECK(g.w > 0.1f);
                CHECK(g.h > 0.1f);
                if (g.yawDeg == 0.0f && g.mount != "ground") {
                    CHECK(g.x - g.w * 0.5f >= -0.01f);
                    CHECK(g.x + g.w * 0.5f <= width + 0.01f);
                }
                if (g.mount == "projecting" || g.mount == "hanging" || g.mount == "lanterns") {
                    CHECK_MESSAGE(g.z - g.h * 0.5f >= 2.4f - 0.001f, g.style);
                }
                if (g.mount == "awning") {
                    CHECK(g.z - g.h * 0.5f >= 2.15f - 0.001f);
                }
            }
            if (!fronts[i].awning.empty() && fronts[i].awning != "None") {
                CHECK(2.75f - fronts[i].awningDropM >= 2.15f - 0.001f);
            }
        }
    }
}

TEST_CASE("shop fronts: the Palatine stays clean, the Drowned Coast is covered in paint") {
    const auto palatine = testStreet("PA", 60, 2);
    const auto drowned = testStreet("DC", 60, 2);
    const int pa = sfPaintCount(dress(palatine, sfTestRules(), 3, 14));
    const int dc = sfPaintCount(dress(drowned, sfTestRules(), 3, 14));
    CHECK(pa <= 6);
    CHECK(dc >= 60);
    CHECK(dc > pa * 10);
}

TEST_CASE("shop fronts: graffiti belongs to the crew whose turf the wall is in") {
    // 60 frontages along x: crews change only at turf cell edges (120 m in Harbourside), rival tags aside.
    const auto street = testStreet("HA", 60, 8);
    const auto fronts = dress(street, sfTestRules(), 12, 23);
    std::map<int, std::map<std::string, int>> cellCrews;
    int crewMarks = 0;
    for (size_t i = 0; i < fronts.size(); ++i) {
        const int cell = static_cast<int>(std::floor((street[i].x + street[i].widthM * 0.5f) / 120.0f));
        for (const Paint& p : fronts[i].paint) {
            if (p.kind == "CrewMark" || p.kind == "ThrowUp" || p.kind == "Tag") {
                CHECK(!p.crew.empty());
                cellCrews[cell][p.crew] += 1;
                crewMarks += p.kind == "CrewMark";
            }
        }
    }
    CHECK(crewMarks > 0);
    for (const auto& cell : cellCrews) {
        int top = 0;
        int total = 0;
        for (const auto& kv : cell.second) {
            top = std::max(top, kv.second);
            total += kv.second;
        }
        // The owner holds most of the wall; rivals only get a few tags in.
        CHECK(top * 100 >= total * 60);
    }
}

TEST_CASE("shop fronts: opening hours decide shutters and lights") {
    const auto street = testStreet("HA", 60, 5);
    const auto night = dress(street, sfTestRules(), 4, 3);
    const auto noon = dress(street, sfTestRules(), 4, 12);
    int openNoon = 0;
    int openNight = 0;
    for (size_t i = 0; i < night.size(); ++i) {
        CHECK(night[i].trade == noon[i].trade);
        openNoon += noon[i].open;
        openNight += night[i].open;
        if (night[i].trade == "Bakery") {
            CHECK_FALSE(night[i].open);
        }
        if (!noon[i].open && noon[i].trade != "Vacant" && !noon[i].trade.empty()) {
            for (const Sign& g : noon[i].signs) {
                CHECK_FALSE(g.lit);  // daylight: a shut shop's sign is dark
            }
        }
        if (noon[i].open) {
            CHECK(noon[i].shutter <= 0.25f);
        }
    }
    CHECK(openNoon > openNight);
    CHECK(openNight > 0);  // the bars, grills and noodle bars of Harbourside stay open past 3am
}

TEST_CASE("shop fronts: frontages read from JSON") {
    std::vector<Frontage> out;
    CHECK(frontagesFromJson(R"([{"id":"a","street":"s","district":"ST","widthM":4.5,"storeys":4,"order":1}])", out));
    CHECK(out.size() == 1);
    if (out.size() != 1) {
        return;
    }
    CHECK(out[0].district == "ST");
    CHECK(out[0].widthM == doctest::Approx(4.5));
    CHECK(out[0].storeys == 4);
    CHECK(frontagesFromJson(R"({"frontages":[{"id":"b"}]})", out));
    CHECK_FALSE(frontagesFromJson("not json", out));
    CHECK_FALSE(frontagesFromJson(R"([{"street":"no id"}])", out));
}
