// The Concord's harbour garrison: a walled yard with a gatehouse, barracks in three set-back storeys under a sensor mast, an open
// armoury on the left, vehicle bays on the right, a drill square with the orbit star in its floor.
#include <cmath>
#include <string>

#include "CityVenueKit.h"

namespace colony::district {

void dressGarrison(VenueSite& s) {
    Rng rng = s.stream("walls");
    const double w = 28.0;          // to the middle of the curtain wall
    const double wing = 16.0;       // inner fronts of the two wings
    const double hall = 12.0;       // front of the barracks
    s.paving(-29.0, 29.0, -29.0, 0.0);
    s.paving(-29.0, 29.0, 0.0, 29.0);

    // ---- Curtain wall: four-metre panels between corner towers, the gatehouse in the middle of the front ------------------------
    const auto wall = [&](int i, int n) { return std::string(i == 0 || i == n - 1 || i % 3 != 1 ? "VN_GA_Wall" : "VN_GA_WallFin"); };
    s.run({-w + 4.0, -w}, {-8.0, -w}, 4.0, 0.0, rng, wall);
    s.run({8.0, -w}, {w - 4.0, -w}, 4.0, 0.0, rng, wall);
    s.run({w, -w + 4.0}, {w, w - 4.0}, 4.0, 0.0, rng, wall);
    s.run({w - 4.0, w}, {-w + 4.0, w}, 4.0, 0.0, rng, wall);
    s.run({-w, w - 4.0}, {-w, -w + 4.0}, 4.0, 0.0, rng, wall);
    for (int k = 0; k < 4; ++k) {
        const double x = k == 0 || k == 3 ? -w + 1.6 : w - 1.6;
        const double y = k < 2 ? -w + 1.6 : w - 1.6;
        s.e.piece("VN_GA_Tower", x, y, 0.0, rng, 90.0 * k).lit = 1.0f;
        s.e.piece(k < 2 ? "VN_GA_Gun" : "VN_GA_Dish", x, y, 8.6, rng, k == 0 ? -35.0 : k == 1 ? 35.0 : 90.0 * k);
        s.e.light("lamp", x + (x < 0 ? 2.6 : -2.6), y + (y < 0 ? 2.6 : -2.6), 6.4, 2600, 40);
    }
    s.e.piece("VN_GA_Gatehouse", 0.0, -w, 0.0, rng).lit = 0.6f;
    s.e.piece("VN_GA_GateLeaf", -3.6, -w + 1.6, 0.0, rng);   // the leaves stand open, slid into the gatehouse
    s.e.piece("VN_GA_GateLeaf", 3.6, -w + 1.6, 0.0, rng, 180.0);
    for (const int k : {-1, 1}) {
        s.e.piece("VN_GA_Panel", 4.85 * k, -w - 1.05, 3.9, rng);
        s.e.piece("VN_GA_Bollard", 3.6 * k, -w + 5.4, 0.0, rng).lit = 1.0f;
        s.e.light("lantern", 4.85 * k, -w - 1.9, 3.2, 1400, 60);
        s.e.light("lamp", 1.75 * k, -w - 2.1, 7.6, 1700, 70);
        s.e.person("guard", 3.3 * k, -w - 1.5, 0.0, 0.0, rng);
    }
    s.e.light("tube", 0.0, -w + 1.0, 5.2, 3000, 60);

    // ---- Barracks --------------------------------------------------------------------------------------------------------------
    Rng bars = s.stream("barracks");
    const double depth[] = {12.0, 12.0, 8.0};
    const double half[] = {22.0, 20.0, 18.0};
    const double floor[] = {0.0, 4.4, 8.0};
    const double tall[] = {4.4, 3.6, 3.6};
    const double back = hall + 12.0;
    for (int f = 0; f < 3; ++f) {
        const double y0 = back - depth[f];
        const std::string level = f == 0 ? "VN_GA_Ground" : "VN_GA_Upper";
        Instance& core = s.e.piece("VN_GA_Core", 0.0, back - depth[f] * 0.5, floor[f], bars, 0.0, 2.0 * half[f] - 0.6, depth[f] - 0.6, tall[f]);
        core.lit = 0.0f;
        const auto front = [&](int i, int n) {
            if (std::fabs((i + 0.5) - n * 0.5) * 4.0 < 7.0) {
                return std::string();  // the command block stands there
            }
            return level + (f == 0 && (i == 1 || i == n - 2) ? "Door" : "Bay");
        };
        s.run({-half[f] + 2.0, y0}, {half[f] - 2.0, y0}, 4.0, floor[f], bars, front);
        s.run({half[f] - 2.0, back}, {-half[f] + 2.0, back}, 4.0, floor[f], bars, [&](int, int) { return level + "Bay"; });
        s.run({half[f], y0 + 2.0}, {half[f], back - 2.0}, 4.0, floor[f], bars, [&](int, int) { return level + "Bay"; });
        s.run({-half[f], back - 2.0}, {-half[f], y0 + 2.0}, 4.0, floor[f], bars, [&](int, int) { return level + "Bay"; });
        for (int k = 0; k < 4; ++k) {  // corners cut at 45 degrees
            const double x = k == 0 || k == 3 ? -half[f] : half[f];
            s.e.piece(level + "Corner", x, k < 2 ? y0 : back, floor[f], bars, 90.0 * k);
        }
        s.e.piece("VN_GA_Deck", 0.0, back - depth[f] * 0.5, floor[f] + tall[f], bars, 0.0, 2.0 * half[f], depth[f], 1.0);
    }
    s.e.piece("VN_GA_Command", 0.0, hall, 0.0, bars).lit = 0.6f;
    s.e.piece("VN_GA_Mast", 0.0, hall + 6.5, 16.4, bars).lit = 1.0f;
    for (const int k : {-1, 1}) {
        s.e.piece("VN_GA_Panel", 5.6 * k, hall - 1.55, 5.4, bars);
        s.e.piece("VN_GA_Bollard", 3.4 * k, hall - 4.4, 0.0, bars).lit = 1.0f;
        s.e.light("lantern", 3.4 * k, hall - 4.9, 1.2, 1300, 30);
        s.e.light("lamp", 9.0 * k, hall - 1.4, 3.6, 1300, 40);
        s.e.light("lamp", 15.0 * k, hall - 1.4, 3.6, 1300, 40);
        s.e.piece("VN_GA_Roof", 13.0 * k, back - 4.9, 11.6, bars, 90.0 + 90.0 * k);
        s.e.person("guard", 2.6 * k, hall - 3.2, 0.0, 0.0, bars);
    }
    s.e.light("tube", 0.0, hall - 0.9, 3.8, 3000, 70);

    // ---- Wings: the armoury's open counter hall on the left, three vehicle bays on the right ---------------------------------------
    Rng wings = s.stream("wings");
    for (const int side : {-1, 1}) {
        const double x = side * wing;
        const Vec2 from = side < 0 ? Vec2{x, -20.0} : Vec2{x, 8.0};
        const Vec2 to = side < 0 ? Vec2{x, 8.0} : Vec2{x, -20.0};
        if (side < 0) {
            s.run(from, to, 4.0, 0.0, wings, [](int i, int) { return std::string(i % 7 == 3 ? "VN_GA_ArmouryDesk" : i % 2 == 0 ? "VN_GA_ArmouryRack" : "VN_GA_ArmourySuits"); });
        } else {
            s.run(from, to, 28.0 / 4.0, 0.0, wings, [](int i, int) { return std::string(i == 1 ? "VN_GA_BayOpen" : i == 2 ? "VN_GA_BayHalf" : "VN_GA_BayShut"); });
        }
        for (const double y : {-20.0, 8.0}) {
            s.e.piece("VN_GA_WingEnd", side * (wing + 4.4), y, 0.0, wings, y < 0.0 ? 0.0 : 180.0).lit = 1.0f;
        }
        for (int i = 0; i < 4; ++i) {
            s.e.piece(i % 2 == 0 ? "VN_GA_WingGearA" : "VN_GA_WingGearB", side * (wing + 3.6 + 1.2 * wings.unit()), -16.5 + 7.0 * i, 4.82, wings, wings.unit() < 0.5 ? 90.0 : -90.0);
            s.e.light("lamp", side * (wing + 2.4), -16.5 + 7.0 * i, 3.7, 1700, 46);
        }
    }

    // ---- Drill square ----------------------------------------------------------------------------------------------------------
    Rng yard = s.stream("yard");
    s.e.piece("VN_GA_Star", 0.0, -6.0, 0.0, yard);
    s.e.piece("VN_GA_Carrier", 10.8, -10.4, 0.0, yard, 8.0 + 4.0 * yard.unit());
    s.e.piece("VN_GA_Genset", -11.4, -20.9, 0.0, yard, 4.0);
    s.e.piece("VN_GA_Cart", 12.8, 0.9, 0.0, yard, -78.0);
    for (const int k : {-1, 1}) {
        s.e.piece("VN_GA_Sandbags", 5.6 * k, -20.6, 0.0, yard, 180.0 - 14.0 * k);
        s.e.piece("VN_GA_Flood", 9.2 * k, -22.4, 0.0, yard, 180.0 + 24.0 * k).lit = 1.0f;
        s.e.piece("VN_GA_Flood", 11.6 * k, 10.0, 0.0, yard, -28.0 * k).lit = 1.0f;
        s.e.light("lamp", 9.0 * k, -21.4, 7.0, 1500, 60);
        s.e.light("lamp", 11.4 * k, 9.0, 7.0, 1500, 60);
        for (int i = 0; i < 7; ++i) {
            s.e.piece("VN_GA_Drain", 13.5 * k, -18.0 + 4.0 * i, 0.0, yard);
        }
    }
    for (int r = 0; r < 3; ++r) {
        for (int c = 0; c < 5; ++c) {
            s.e.person("guard", -10.6 + 1.7 * c, -8.0 + 1.9 * r, 0.0, 0.0, yard);
        }
    }
    s.e.person("guard", -7.2, -11.4, 0.0, 180.0, yard);
    for (int i = 0; i < 3; ++i) {
        s.e.piece("VN_GA_Dummy", 7.4 + 2.6 * i, 4.6, 0.0, yard, 8.0 * (yard.unit() - 0.5));
    }
    s.e.person("guard", 7.6, 3.2, 0.0, 180.0, yard);
    s.e.person("guard", 12.7, 3.0, 0.0, 140.0, yard);
    s.e.person("guard", -11.4, 3.6, 0.0, 250.0, yard);
    s.e.piece("VN_GA_Rack", 13.6, 2.2, 0.0, yard, 90.0);
    s.e.piece("VN_GA_Rack", -13.6, 4.4, 0.0, yard, 90.0);
    for (int i = 0; i < 5; ++i) {
        s.e.piece("VN_GA_Crate", 12.2 + 1.3 * (i % 2) + 0.2 * yard.unit(), -17.0 + 1.5 * (i / 2), 0.0, yard, 12.0 * (yard.unit() - 0.5));
    }
    for (const int k : {-1, 1}) {
        for (const double y : {-20.5, -11.0, -1.5, 6.5}) {
            s.e.piece("VN_GA_Bollard", 14.4 * k, y, 0.0, yard).lit = 1.0f;
            s.e.light("lantern", 14.0 * k, y, 1.1, 1300, 16);
        }
        s.e.piece("VN_GA_Banner", 9.6 * k, 9.4, 0.0, yard);
    }
}

}  // namespace colony::district
