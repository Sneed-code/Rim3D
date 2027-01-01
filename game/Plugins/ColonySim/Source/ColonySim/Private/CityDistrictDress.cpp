// Ground life: the market lane with its stalls and lanterns, and ordinary shop streets (District.h).
#include <cmath>

#include "CityDistrictEmit.h"

namespace colony::district {

namespace {

constexpr int kCarPaints = 7;  // materials.py, CARS

const char* const kFruit[] = {"food_apple_01", "food_lime_01", "lemon", "food_avocado_01", "food_pomegranate_01",
                              "sweet_potato", "yellow_onion", "food_kiwi_01", "food_lime_01", "food_lychee_01", "bananas"};

constexpr double kGoodsWide = 1.02;  // metres of counter one set of loose goods takes (rs_set.py)

// Goods on a counter. Local stall frame: x along the lane, -y towards the walkway, counter top at `top`.
void fillCounter(Emit& e, const std::string& trade, double x, double w, double top, Rng& rng) {
    if (trade == "fish") {
        for (double u = -w * 0.5 + 0.45; u < w * 0.5 - 0.2; u += 0.88) {
            e.piece("DX_FishTray" + std::to_string(pick(rng, 3)), x + u, -0.05, top, rng, 0);
        }
    } else if (trade == "produce") {
        for (double u = -w * 0.5 + 0.28; u < w * 0.5 - 0.1; u += 0.5) {
            for (int row = 0; row < 2; ++row) {
                const double y = -0.24 + 0.48 * row;
                const double z = top + 0.10 * row;
                const double yaw = -8.0 + 16.0 * rng.unit();
                e.piece("DX_ProduceBox", x + u, y, z, rng, yaw);
                e.piece("DX_Heap_" + std::string(kFruit[pick(rng, 11)]), x + u, y, z + 0.06, rng, yaw + 180.0 * pick(rng, 2));
            }
        }
    } else if (trade == "noodle") {
        const char* const pots[] = {"brass_pot_01", "brass_pot_02", "pot_enamel_01", "TC_Stockpot"};
        for (double u = -w * 0.5 + 0.4; u < w * 0.5 - 0.2; u += 0.62) {
            e.piece(pots[pick(rng, 4)], x + u, 0.22, top, rng, 360.0 * rng.unit());
            e.piece(chance(rng, 0.5) ? "wooden_bowl_01" : "wooden_bowl_02", x + u + 0.2, -0.22, top, rng, 360.0 * rng.unit());
        }
        e.piece("tea_set_01", x + w * 0.3, -0.1, top, rng, 40);
        e.piece("wine_bottles_01", x - w * 0.42, 0.1, top, rng, 0);
        e.piece("DX_Steam", x - w * 0.12, 0.15, top + 0.3, rng);
        e.piece("DX_Steam", x + w * 0.25, 0.2, top + 0.3, rng);
    } else if (trade == "pots") {
        const char* const wares[] = {"ceramic_vase_02", "jug_01", "wooden_bucket_01", "wicker_basket_01", "wicker_basket_02",
                                     "brass_pan_01", "planter_pot_clay", "Lantern_01"};
        for (double u = -w * 0.5 + 0.25; u < w * 0.5 - 0.1; u += 0.42) {
            e.piece(wares[pick(rng, 8)], x + u, -0.2, top, rng, 360.0 * rng.unit());
            e.piece(wares[pick(rng, 8)], x + u, 0.2, top, rng, 360.0 * rng.unit());
        }
    } else {  // cloth
        for (double u = -w * 0.5 + 0.35; u < w * 0.5 - 0.1; u += 0.55) {
            Instance& b = e.piece("DX_FoldedCloth", x + u, -0.1, top, rng, -10 + 20 * rng.unit());
            b.style = static_cast<float>(pick(rng, 10));
        }
        for (double u = -w * 0.5 + 0.3; u < w * 0.5; u += 0.7) {
            e.piece("DX_Cloth" + std::to_string(pick(rng, 8)), x + u, 0.75, 2.25, rng).style = static_cast<float>(pick(rng, 10));
        }
    }
}

// The goods of another race on this counter, if it is one of those (Rules::traders): one row of sets along it, whose race keeps the stall. Drawn from
// where the stall stands, so that every other stall is as it was.
const StallKeeper* raceTrader(Emit& e, const Rules* rules, double w, double y, double top) {
    if (rules == nullptr || rules->traders.what.empty()) {
        return nullptr;
    }
    const Vec2 o = e.frame().at(0.0, 0.0);
    Rng own(seedFor(6650, "trader" + std::to_string(std::lround(o.x * 4.0)) + "." + std::to_string(std::lround(o.y * 4.0))));
    if (!chance(own, rules->traders.share)) {
        return nullptr;
    }
    const auto keeper = rules->keepers.find(choose(rules->traders.what, own));
    if (keeper == rules->keepers.end()) {
        return nullptr;
    }
    std::vector<std::string> sets;
    for (const Choice& c : rules->traders.what) {
        if (const auto other = rules->keepers.find(c.name); other != rules->keepers.end() && other->second.race == keeper->second.race) {
            sets.push_back(c.name);
        }
    }
    const int count = std::max(1, static_cast<int>(w * 0.94 / kGoodsWide));
    const double step = w * 0.94 / count;
    for (int i = 0; i < count; ++i) {
        e.piece(sets[static_cast<std::size_t>(i) % sets.size()], (i - 0.5 * (count - 1)) * step, y, top, own, 0.0);
    }
    return &keeper->second;
}

}  // namespace

void marketStall(Emit& e, double w, double depth, int index, Rng& rng, const Rules* rules) {
    const char* const trades[] = {"fish", "produce", "noodle", "produce", "pots", "noodle", "cloth", "fish"};
    const std::string trade = trades[(index + pick(rng, 3)) % 8];
    const double back = depth;
    e.piece("DX_StallFrame", 0.0, 0.0, 0.0, rng, 0, w / 3.0, depth / 2.5, 0.94 + 0.12 * rng.unit());
    Instance& tarp = e.piece("DX_Tarp" + std::to_string(pick(rng, 5)), 0.0, 0.0, 2.35 + 0.15 * rng.unit(), rng, 0, w / 3.0 * 1.08, depth / 2.5, 1.0);
    const int hues[] = {0, 1, 2, 4, 0, 2, 1, 3};  // neighbours never share a colour
    tarp.style = static_cast<float>(hues[index % 8]);
    const bool bar = trade == "noodle";
    const double counterY = bar ? 0.55 : 0.42;
    const double top = bar ? 0.98 : 0.80;
    e.piece(bar ? "DX_Bar" : trade == "fish" ? "DX_MetalTable" : "DX_PlankTable", 0.0, counterY, 0.0, rng, 0, w / 3.0 * 0.95);
    const Vec2 at = e.frame().at(0.0, counterY);
    const StallKeeper* const other = bar ? nullptr : raceTrader(e, rules, w, counterY, top);
    Output unused;  // its own goods are drawn all the same, so that the draws after them stay as they were
    Emit counter = other != nullptr ? Emit(unused, Frame(at.x, at.y, e.frame().yaw)) : Emit(e, Frame(at.x, at.y, e.frame().yaw));
    fillCounter(counter, trade, 0.0, w * 0.92, top, rng);
    if (bar) {
        for (double u = -w * 0.5 + 0.45; u < w * 0.5 - 0.2; u += 0.72) {
            const double yaw = -20 + 40 * rng.unit();
            e.piece(chance(rng, 0.7) ? "wooden_stool_01" : "wooden_stool_02", u, -0.12, 0.0, rng, yaw);
            if (chance(rng, 0.72)) {
                e.person("sit", u, -0.12, 0.0, 180.0 + yaw, rng);  // facing the counter
            }
        }
        e.person("cook", -0.3 + 0.6 * rng.unit(), 1.25, 0.0, 0.0, rng);
    } else {
        Person& seller = e.person("vendor", -0.6 + 1.2 * rng.unit(), 1.12, 0.0, -15 + 30 * rng.unit(), rng);
        if (other != nullptr) {
            seller.action = "keeper";
            seller.race = other->race;
            seller.from = other->from;
            seller.to = other->to;
        }
        const int buyers = pick(rng, 3);
        for (int i = 0; i < buyers; ++i) {
            e.person("browse", -w * 0.35 + w * 0.35 * i + 0.4 * rng.unit(), -0.38 - 0.15 * rng.unit(), 0.0, 180.0 - 25 + 50 * rng.unit(), rng);
        }
    }
    // Light: bare bulbs on a wire under the tarp, sometimes a big woven shade.
    const int bulbs = 1 + pick(rng, 2);
    for (int i = 0; i < bulbs; ++i) {
        const double x = (bulbs == 1 ? 0.0 : -w * 0.25 + w * 0.5 * i) + 0.2 * rng.unit();
        e.piece("DX_Bulb", x, 0.45, 2.30, rng);
        e.light("bulb", x, 0.45, 1.94, 2350, 34);
    }
    if (bar && chance(rng, 0.7)) {
        e.piece("DX_HangingMeat", -0.5 + rng.unit(), 0.95, 2.30, rng, 0.0);
    }
    if (chance(rng, 0.5)) {
        const double x = -w * 0.4 + w * 0.8 * rng.unit();
        e.piece("DX_CageLantern", x, 0.05, 2.3, rng, 360.0 * rng.unit(), 0.8 + 0.3 * rng.unit()).lit = 1.0f;
        e.light("lantern", x, 0.0, 1.8, 2250, 24);
    } else if (chance(rng, 0.45)) {
        const double x = -w * 0.35 + w * 0.7 * rng.unit();
        e.piece("DX_BasketLamp", x, -0.05, 2.25, rng, 360.0 * rng.unit(), 0.8 + 0.5 * rng.unit());
        e.light("basket", x, -0.05, 1.75, 2200, 22);
    }
    // What spills onto the walkway.
    const char* const floorGoods[] = {"wicker_basket_01", "wicker_basket_02", "wooden_crate_01", "wooden_crate_02", "plastic_crate_01",
                                      "plastic_crate_02", "plastic_crate_03", "wooden_bucket_01", "industrial_pastic_container", "cardboard_box_01",
                                      "plastic_jerrycan", "UR_Crates"};
    const int spill = 1 + pick(rng, 3);
    for (int i = 0; i < spill; ++i) {
        const int k = pick(rng, 12);
        const double x = -w * 0.5 + 0.3 + rng.unit() * (w - 0.6);
        e.piece(floorGoods[k], x, 0.12 + 0.12 * rng.unit(), 0.0, rng, 360.0 * rng.unit());
        if (k < 2) {
            e.piece("DX_Heap_" + std::string(kFruit[pick(rng, 11)]), x, 0.14, 0.12, rng, 0, 0.7, 0.7, 0.8);
        }
    }
    for (int i = 0; i < 2; ++i) {
        e.piece(floorGoods[pick(rng, 12)], -w * 0.45 + w * 0.9 * rng.unit(), back - 0.35, 0.0, rng, 360.0 * rng.unit());
    }
    if (chance(rng, 0.2)) {
        for (int i = 0; i < 3; ++i) {
            e.piece("DX_Cloth" + std::to_string(pick(rng, 8)), -w * 0.5 + 0.05, 0.4 + 0.6 * i, 2.15, rng, 90).style =
                static_cast<float>(pick(rng, 10));
        }
    }
}

void hangingPlant(Emit& e, double x, double y, double z, double yaw, double length, Rng& rng) {
    const char* const small[] = {"SM_VineCurtain_grown_0", "SM_VineCurtain_grown_1", "SM_VineCurtain_grown_2"};
    const char* const large[] = {"SM_VineCurtain_old_0", "SM_VineCurtain_old_1", "SM_VineCurtain_old_2"};
    const bool big = length > 3.4;
    const double s = length / (big ? 4.8 : 2.8);
    const double wide = std::clamp(s, 0.45, 1.3);
    e.piece(big ? large[pick(rng, 3)] : small[pick(rng, 3)], x, y, z, rng, yaw, wide, wide, s);
}

void dressMarket(const Street& lane, const Input& in, const Rules& rules, const Packer& packer, Output& out, std::uint64_t seed) {
    const Vec2 a = lane.points.front();
    const Vec2 b = lane.points.back();
    const double len = std::hypot(b.x - a.x, b.y - a.y);
    const double yaw = std::atan2(b.y - a.y, b.x - a.x) * kDeg;
    const int tag = static_cast<int>(&lane - in.streets.data());
    const double half = lane.width * 0.5;
    const double walk = half - rules.marketServiceGap - rules.marketStallDepth;
    Emit e(out, Frame(a.x, a.y, yaw));  // x along the lane, +y is its left side
    for (const double side : {1.0, -1.0}) {
        Rng rng(seedFor(seed, lane.id + (side > 0 ? ".stallsL" : ".stallsR")));
        int index = 0;
        for (double s = 2.0; s < len - 3.0;) {
            const double w = 2.8 + 1.3 * rng.unit();
            const Vec2 c = e.frame().at(s + w * 0.5, side * (walk + 1.2));
            if (packer.streets().covers(c.x, c.y, tag)) {
                s += 1.0;  // side streets stay open
                continue;
            }
            // Stall frame: -y faces the walkway.
            const Vec2 o = e.frame().at(s + w * 0.5, side * walk);
            Emit st(out, Frame(o.x, o.y, side > 0 ? yaw : yaw + 180.0));
            marketStall(st, w, rules.marketStallDepth, index++, rng, &rules);
            s += w + (chance(rng, 0.16) ? 1.5 : 0.12);
        }
    }
    // Blade signs down both fronts: some painted by a trade, many just a coloured light, as in the concept art.
    for (const double side : {1.0, -1.0}) {
        Rng rng(seedFor(seed, lane.id + (side > 0 ? ".bladesL" : ".bladesR")));
        for (double s = 5.0 + 4.0 * rng.unit(); s < len - 3.0; s += 7.5 + 6.0 * rng.unit()) {
            const Vec2 wall = e.frame().at(s, side * (half + 2.0));
            if (!packer.taken().covers(wall.x, wall.y, -1)) {
                continue;
            }
            const double tall = 2.4 + 1.6 * rng.unit();
            Instance& sign = e.piece("DX_BladeSign", s, side * (half - 0.05), 4.3 + 3.2 * rng.unit(), rng, side > 0 ? 0 : 180, 1.0,
                                     0.85 + 0.3 * rng.unit(), tall / 3.0);
            sign.style = static_cast<float>(pick(rng, 5));
            sign.lit = chance(rng, 0.9) ? 1.0f : 0.0f;
        }
    }
    // Overhead: lantern strings, power cables and washing lines from wall to wall.
    Rng rng(seedFor(seed, lane.id + ".overhead"));
    for (double s = 3.0; s < len - 2.0; s += 4.5 + 3.0 * rng.unit()) {
        const double z0 = 5.2 + 2.6 * rng.unit();
        const double z1 = 5.2 + 2.6 * rng.unit();
        const double s1 = s - 2.5 + 5.0 * rng.unit();
        const double sag = 0.5 + 0.5 * rng.unit();
        e.cable(s, half, z0, s1, -half, z1, sag, 0.012);
        const int n = 2 + pick(rng, 3);
        for (int i = 0; i < n; ++i) {
            const double t = (i + 0.35 + 0.5 * rng.unit()) / n;
            const double z = z0 + (z1 - z0) * t - 4.0 * sag * t * (1.0 - t);
            const double size = 0.8 + 0.5 * rng.unit();
            const double y = half - 2.0 * half * t;
            e.piece("DX_PaperLantern", s + (s1 - s) * t, y, z, rng, 360.0 * rng.unit(), size, size, size).style = static_cast<float>(pick(rng, 4));
            e.light("lantern", s + (s1 - s) * t, y, z - 0.35 * size, 2150, 14);
        }
    }
    for (double s = 1.0; s < len; s += 1.1 + 1.7 * rng.unit()) {
        const double z = 7.0 + 11.0 * rng.unit();
        const double s1 = s - 5.0 + 10.0 * rng.unit();
        const double z1 = z - 2.0 + 4.0 * rng.unit();
        const int strands = 1 + pick(rng, 3);
        const double sag = 0.5 + 1.0 * rng.unit();
        for (int i = 0; i < strands; ++i) {
            e.cable(s, half, z + 0.1 * i, s1, -half, z1, sag + 0.15 * i, 0.009 + 0.014 * rng.unit());
        }
        if (chance(rng, 0.22)) {
            for (int i = 0; i < 6; ++i) {
                const double t = (i + 1.0) / 7.5;
                e.piece("DX_Cloth" + std::to_string(pick(rng, 8)), s + (s1 - s) * t, half - 2.0 * half * t,
                        z + (z1 - z) * t - 4.0 * sag * t * (1.0 - t), rng, 90).style = static_cast<float>(pick(rng, 10));
            }
        }
    }
    // The crowd thickens towards the middle of the lane and keeps right, loosely.
    for (double s = 1.0; s < len - 1.0; s += 0.62) {
        const double middle = 1.0 - std::fabs(s / len - 0.5);
        if (!chance(rng, 0.75 * middle + 0.12)) {
            continue;
        }
        // Most keep to the stalls; the middle of the lane stays passable and shows its wet stones.
        const double edge = chance(rng, 0.72) ? 0.45 + 0.55 * rng.unit() : rng.unit();
        const double y = (chance(rng, 0.5) ? 1.0 : -1.0) * edge * (walk - 0.5);
        const bool forward = chance(rng, y < 0 ? 0.75 : 0.3);
        if (chance(rng, 0.78)) {
            // People look along local -Y, so walking along +x is a quarter turn left.
            e.person("walk", s, y, 0.0, (forward ? 90.0 : -90.0) - 14.0 + 28.0 * rng.unit(), rng);
        } else {
            const double turn = 360.0 * rng.unit();
            const double r = turn / kDeg;
            e.person("chat", s, y, 0.0, turn, rng);
            e.person("chat", s + 0.85 * std::sin(r), y - 0.85 * std::cos(r), 0.0, turn + 180.0, rng);
        }
    }
    for (double s = 6.0; s < len; s += 13.0) {
        e.piece("water_manhole_cover", s, 0.4, 0.004, rng, 360.0 * rng.unit());
        e.piece("DX_Drain", s + 5.0, walk - 0.5, 0.004, rng, 0);
    }
}

// The commons under the raised road: stalls gather in its shade, palms and lamps line the open part, people cross.
void dressCommons(const Commons& g, const Input& in, const Rules& rules, Output& out, std::uint64_t seed) {
    Emit e(out, Frame(g.x, g.y, g.yaw));  // x ahead, +y left
    Rng rng(seedFor(seed, g.id));
    const auto cover = [&](double x, double y) {  // is this spot under a deck?
        const Vec2 p = e.frame().at(x, y);
        for (const DeckSpan& d : in.decks) {
            if (Box::fromCentre(d.x, d.y, d.yaw, d.length * 0.5, d.width * 0.5 + 2.0).contains(p.x, p.y)) {
                return true;
            }
        }
        return false;
    };
    const double end = g.halfLength - g.hallDepth;  // the open part stops at the hall's steps
    if (g.hallDepth > 0.0) {
        e.piece("DX_MarketHall", end + 1.0, 0.0, 0.0, rng, -90);
        for (int i = -5; i <= 5; ++i) {
            e.light("lantern", end + 2.8, i * 3.8, 3.6, 2400, 60);
            e.light("lantern", end + 2.8, i * 3.8, 8.8, 2400, 45);
        }
        e.light("under", end - 9.0, -5.7, 3.0, 2700, 1500);  // floods the tower and the front
        e.light("under", end - 9.0, 13.0, 3.0, 2700, 900);
        e.light("under", end - 9.0, -16.0, 3.0, 2700, 700);
    }
    int index = 0;
    for (const double side : {1.0, -1.0}) {
        for (double s = -g.halfLength + 6.0; s < end - 12.0;) {
            const double w = 3.0 + 1.2 * rng.unit();
            const double x = s + w * 0.5;
            const bool shade = cover(x, side * 11.0);
            for (const double row : {9.0, 15.5}) {
                if (chance(rng, shade ? 0.92 : row > 12.0 ? 0.6 : 0.12)) {
                    const Vec2 o = e.frame().at(x, side * row);
                    Emit st(out, Frame(o.x, o.y, side > 0 ? g.yaw : g.yaw + 180.0));
                    marketStall(st, w, 2.5, index++, rng, &rules);
                }
            }
            s += w + (chance(rng, 0.2) ? 2.0 : 0.3);
        }
        for (double s = -g.halfLength + 8.0; s < end - 3.0; s += 9.0) {
            if (cover(s, side * 6.6) || cover(s - 5.0, side * 6.6) || cover(s + 5.0, side * 6.6)) {  // the crown needs room
                continue;
            }
            e.piece("DX_Palm" + std::to_string(pick(rng, 4)), s, side * 6.6, 0.3, rng, 360.0 * rng.unit());
            e.piece("DX_Planter", s, side * 6.6, 0.0, rng);
            if (index % 2 == 0) {
                e.light("lantern", s, side * 5.6, 0.6, 2300, 30);
            }
        }
        for (double s = -g.halfLength + 12.0; s < end - 3.0; s += 18.0) {
            if (!cover(s, side * 5.0) && !cover(s + 2.0, side * 5.0)) {
                e.piece("DX_StreetLamp", s + 4.0, side * 7.2, 0.0, rng, side > 0 ? 0.0 : 180.0);
                e.light("lamp", s + 4.0, side * 5.4, 6.3, 2700, 220);
            }
        }
    }
    for (const DeckSpan& d : in.decks) {  // work lamps hung from the underside
        const Vec2 p{d.x, d.y};
        if (std::hypot(p.x - g.x, p.y - g.y) < g.halfLength + 30.0) {
            const double yaw = d.yaw / kDeg;
            for (const double off : {-5.5, 0.0, 5.5}) {
                const double lx = d.x - std::sin(yaw) * off;
                const double ly = d.y + std::cos(yaw) * off;
                Emit lamp(out, Frame(lx, ly, d.yaw));
                lamp.piece("DX_CageLamp", 0, 0, d.z - 2.1, rng);
                lamp.light("under", 0, 0, d.z - 2.9, 2450, 90);
            }
        }
    }
    for (int i = 0; i < 230; ++i) {
        const double x = -g.halfLength + rng.unit() * (g.halfLength + end - 2.0);
        const double y = (rng.unit() * 2.0 - 1.0) * 7.6;
        if (chance(rng, 0.75)) {
            const double along = chance(rng, 0.8) ? (chance(rng, 0.5) ? 90.0 : -90.0) : 360.0 * rng.unit();
            e.person("walk", x, y, 0.0, along - 18.0 + 36.0 * rng.unit(), rng);
        } else {
            const double turn = 360.0 * rng.unit();
            e.person("chat", x, y, 0.0, turn, rng);
            e.person("chat", x + 0.85 * std::sin(turn / kDeg), y - 0.85 * std::cos(turn / kDeg), 0.0, turn + 180.0, rng);
        }
    }
    for (double s = -g.halfLength + 5.0; s < end - 3.0; s += 14.0) {
        e.piece("DX_Drain", s, 2.5, 0.004, rng, 90);
    }
}

void dressStreet(const Street& street, const Input& in, const Rules& rules, const Packer& packer, Output& out, std::uint64_t seed) {
    const int tag = static_cast<int>(&street - in.streets.data());
    for (std::size_t k = 1; k < street.points.size(); ++k) {
        const Vec2 a = street.points[k - 1];
        const Vec2 b = street.points[k];
        const double len = std::hypot(b.x - a.x, b.y - a.y);
        if (len < 4.0) {
            continue;
        }
        const double yaw = std::atan2(b.y - a.y, b.x - a.x) * kDeg;
        Emit e(out, Frame(a.x, a.y, yaw));
        Rng rng(seedFor(seed, street.id + ".dress" + std::to_string(k)));
        const double kerb = street.width * 0.5;
        const auto near = [&](double s, double limit) {
            const Vec2 p = e.frame().at(s, 0.0);
            return detailAway(rules, p.x, p.y) < limit;
        };
        const auto open = [&](double s, double y) {
            const Vec2 p = e.frame().at(s, y);
            return !packer.streets().covers(p.x, p.y, tag);
        };
        const auto clear = [&](double s, double y) {  // nothing stands in front of a gate
            const Vec2 p = e.frame().at(s, y);
            return open(s, y) && !packer.gates().covers(p.x, p.y, -1);
        };
        for (const double side : {1.0, -1.0}) {
            const double turn = side > 0 ? 0.0 : 180.0;  // local -Y of a piece faces the road
            layPavement(e, rng, len, side, kerb, 1.0, k == 1, k + 1 == street.points.size(),
                        [&](double s) { return near(s, rules.packRadius * 0.55); }, [&](double s) { return open(s, side * (kerb + 1.2)); });
            for (double s = 6.0 + 6.0 * rng.unit(); s < len - 3.0; s += 22.0) {
                const double at = std::fabs(std::remainder(s - 3.0, 27.0)) < 1.4 ? s + 1.6 : s;  // beside a pole, not in it
                if (near(at, rules.detailRadius * 1.5) && clear(at, side * (kerb + 0.6))) {
                    e.piece("DX_StreetLamp", at, side * (kerb + 0.45), 0.12, rng, turn);
                    e.light("lamp", at, side * (kerb - 1.3), 6.3, 2900, 260);
                }
            }
            double previous = -100.0;
            for (double s = 3.0; s < len - 3.0; s += 27.0) {
                if (!near(s, rules.detailRadius) || !clear(s, side * (kerb + 0.6))) {
                    continue;
                }
                e.piece("DX_UtilityPole", s, side * (kerb + 0.3), 0.12, rng, turn);
                if (s - previous < 40.0) {
                    for (int i = 0; i < 5; ++i) {
                        const double y = side * (kerb + 0.3) - 0.7 + 0.35 * i;
                        e.cable(previous, y, 7.6 - 0.35 * (i % 2), s, y, 7.6 - 0.35 * (i % 2), 0.5 + 0.35 * rng.unit(), 0.010 + 0.006 * (i % 3));
                    }
                }
                for (int i = 0; i < 4; ++i) {  // drops to the buildings
                    e.cable(s, side * (kerb + 0.3), 7.2, s - 9.0 + 18.0 * rng.unit(), side * (kerb + rules.pavement), 5.0 + 5.0 * rng.unit(),
                            0.4 + 0.5 * rng.unit(), 0.010);
                }
                previous = s;
            }
            for (double s = 1.5; s < len - 1.0; s += 1.4 + 2.6 * rng.unit()) {
                if (!near(s, rules.detailRadius) || !clear(s, side * (kerb + 1.0))) {
                    continue;
                }
                const double inner = side * (kerb + 1.95 + 0.25 * rng.unit());
                const double outer = side * (kerb + 0.5);
                const double r = rng.unit();
                const double yawAny = 360.0 * rng.unit();
                if (r < 0.26) {
                    const char* const clutter[] = {"SR_Crates", "SR_BagPile", "trashbag", "UR_Bags", "wooden_crate_01", "plastic_crate_03",
                                                   "SR_GasCage", "small_lpg_tank", "propane_tank", "Barrel_01", "cardboard_box_01", "wooden_barrels_01",
                                                   "industrial_pastic_container", "power_box_01", "utility_box_01"};
                    e.piece(clutter[pick(rng, 15)], s, inner, 0.12, rng, turn + 10.0 * (rng.unit() - 0.5));
                } else if (r < 0.42) {
                    const char* const green[] = {"SR_PotGroup", "potted_plant_01", "potted_plant_02", "potted_plant_04", "pachira_aquatica_01",
                                                 "UR_Weed", "UR_Plant", "anthurium_botany_01"};
                    e.piece(green[pick(rng, 8)], s, inner, 0.12, rng, yawAny);
                } else if (r < 0.50) {
                    e.piece("SR_Scooter", s, outer, 0.12, rng, 70.0 + 40.0 * rng.unit() + turn);
                } else if (r < 0.55) {
                    e.piece("plastic_monobloc_chair_01", s, inner, 0.12, rng, turn + 60.0 * (rng.unit() - 0.5));
                } else if (r < 0.60) {
                    e.piece("UR_Palm", s, outer, 0.10, rng, yawAny, 0.9, 0.9, 0.8 + 0.4 * rng.unit());
                } else if (r < 0.82) {
                    e.person(chance(rng, 0.7) ? "walk" : "browse", s, side * (kerb + 1.2), 0.12, chance(rng, 0.5) ? 90.0 : -90.0, rng);
                }
            }
            // Parked cars: no two alike one behind the other, and only here and there one under its cover.
            int before = -1;
            int uncovered = pick(rng, 4);
            for (double s = 8.0 + 9.0 * rng.unit(); s < len - 6.0; s += 11.0 + 26.0 * rng.unit()) {
                if (street.width >= 11.5 && near(s, rules.detailRadius) && clear(s, side * (kerb - 1.0))) {
                    if (uncovered >= 4 && chance(rng, 0.6)) {
                        e.piece("covered_car", s, side * (kerb - 1.15), 0.02, rng, 90.0 + 180.0 * pick(rng, 2)).style = static_cast<float>(pick(rng, 5));
                        uncovered = 0;
                        continue;
                    }
                    ++uncovered;
                    const char* const cars[] = {"AV_CarA", "AV_CarB", "AV_Van"};
                    const int paint = before < 0 ? pick(rng, kCarPaints) : (before + 1 + pick(rng, kCarPaints - 1)) % kCarPaints;
                    before = paint;
                    const double roll = rng.unit();
                    Instance& car = e.piece(cars[roll < 0.45 ? 0 : roll < 0.85 ? 1 : 2], s, side * (kerb - 1.2), 0.02, rng, side > 0.0 ? 180.0 : 0.0);
                    car.style = static_cast<float>(paint);
                    car.lit = 0.0f;
                }
            }
        }
        for (double s = 2.0; s < len - 2.0; s += 0.6 + 2.4 * rng.unit()) {  // hardly any cars, so people walk in the road
            if (!near(s, rules.detailRadius)) {
                continue;
            }
            const double y = (rng.unit() * 2.0 - 1.0) * (kerb - 1.2);
            const double way = chance(rng, 0.5) ? 90.0 : -90.0;
            e.person("walk", s, y, 0.0, way + 24.0 * (rng.unit() - 0.5), rng);
            if (chance(rng, 0.35)) {  // in pairs
                e.person("walk", s + 0.15, y + 0.75, 0.0, way + 8.0 * (rng.unit() - 0.5), rng);
            }
        }
        for (double s = 9.0; s < len; s += 31.0) {
            if (near(s, rules.detailRadius)) {
                e.piece("water_manhole_cover", s, 1.1, 0.012, rng, yaw);
            }
        }
    }
}

}  // namespace colony::district
