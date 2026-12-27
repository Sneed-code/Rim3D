// Thalassa's railway station (docs/design/railway.md "The station in Thalassa"): a glazed train hall over a stretch of the boulevard.
// The two tracks run at street level along local x, a broad platform either side under one roof, open arcades to the streets, the
// head house with its clock on the front. Past the hall the rails lie in the boulevard's paving.
#include <algorithm>
#include <cmath>
#include <string>

#include "CityVenueKit.h"

namespace colony::district {

namespace {

constexpr double kStationBay = 8.0;
constexpr int kStationBays = 17;                                       // 136 m: a train of five cars and a bit
constexpr double kStationHalf = 0.5 * kStationBay * kStationBays;
constexpr double kStationWall = 14.0;                                  // the arcades' middle line
constexpr double kStationRails = 700.0;                                // the rails go on this far down the boulevard either way

}  // namespace

void dressStation(VenueSite& s) {
    // Nothing is parked on the rails, all along the boulevard, and nobody strolls on them.
    const Frame& f = s.e.frame();
    const auto onRails = [&](double x, double y) {
        const double c = std::cos(f.yaw / kDeg);
        const double n = std::sin(f.yaw / kDeg);
        const Vec2 o = f.at(0.0, 0.0);
        const double lx = (x - o.x) * c + (y - o.y) * n;
        const double ly = -(x - o.x) * n + (y - o.y) * c;
        return std::fabs(lx) < kStationRails && std::fabs(ly) < 5.4;
    };
    for (auto& [name, list] : s.out.pieces) {
        std::erase_if(list, [&](const Instance& p) { return p.z < 1.0f && onRails(p.x, p.y); });
    }
    std::erase_if(s.out.people, [&](const Person& p) { return p.z < 1.0f && onRails(p.x, p.y); });

    Rng hall = s.stream("hall");
    s.paving(-kStationHalf - 7.0, kStationHalf + 7.0, -20.0, -3.4);
    s.paving(-kStationHalf - 7.0, kStationHalf + 7.0, 3.4, 20.0);

    // ---- Rails: on ballast in the hall, in the paving outside ----------------------------------------------------------------
    for (int i = 0; i < kStationBays; ++i) {
        s.e.piece("VN_SN_Bed", -kStationHalf + kStationBay * (i + 0.5), 0.0, 0.0, hall);
    }
    // Where the world's railway runs through the city it leaves the street behind the hall and climbs (CityDistrictLinks.cpp).
    const bool climbs = std::any_of(s.in.tracks.begin(), s.in.tracks.end(), [](const DeckSpan& d) { return d.route == kLinkRailId; });
    const double rails = climbs ? kStationOwnM : kStationRails;
    for (double x = kStationHalf + 0.5 * kStationBay; x < rails; x += kStationBay) {
        for (const int side : {-1, 1}) {
            s.e.piece("VN_SN_StreetRails", side * x, 0.0, 0.0, hall, side < 0 ? 180.0 : 0.0);
        }
    }

    // ---- The hall: ribs, glass between them, arcades along both sides, a glazed screen over the tracks at each end --------------
    for (int i = 0; i <= kStationBays; ++i) {
        s.e.piece("VN_SN_Rib", -kStationHalf + kStationBay * i, 0.0, 0.0, hall);
    }
    for (int i = 0; i < kStationBays; ++i) {
        const double x = -kStationHalf + kStationBay * (i + 0.5);
        const int kind = pick(hall, 5);
        s.e.piece(kind == 0 ? "VN_SN_RoofPatched" : kind <= 2 ? "VN_SN_RoofB" : "VN_SN_RoofA", x, 0.0, 0.0, hall, chance(hall, 0.5) ? 0.0 : 180.0).lit = 1.0f;
        s.e.light("lamp", x, -8.0, 6.2, 2700, 46);
        s.e.light("lamp", x, 8.0, 6.2, 2700, 46);
        const bool head = std::abs(2 * i + 1 - kStationBays) <= 2;  // the head house's three bays
        for (const int side : {-1, 1}) {
            if (side < 0 && head) {
                continue;
            }
            const std::string piece = i % 3 == 1 ? "VN_SN_SideWay" : i % 3 == 0 ? "VN_SN_SideSeat" : "VN_SN_SideWindow";
            s.e.piece(piece, x, side * kStationWall, 0.0, hall, side < 0 ? 0.0 : 180.0).lit = 1.0f;
        }
    }
    s.e.piece("VN_SN_End", -kStationHalf, 0.0, 0.0, hall, -90.0).lit = 0.6f;
    s.e.piece("VN_SN_End", kStationHalf, 0.0, 0.0, hall, 90.0).lit = 0.6f;
    s.e.piece("VN_SN_Head", 0.0, -kStationWall, 0.0, hall).lit = 1.0f;
    for (const int k : {-1, 1}) {
        s.e.light("lantern", 5.2 * k, -kStationWall - 6.6, 3.4, 2400, 40);
        s.e.light("tube", 4.0 * k, -kStationWall - 1.0, 4.4, 3000, 44);
        s.e.person("guard", 6.0 * k, -kStationWall - 5.4, 0.0, 0.0, hall);
    }

    // ---- Platforms ----------------------------------------------------------------------------------------------------------------
    Rng on = s.stream("platforms");
    for (const int side : {-1, 1}) {
        s.run({side < 0 ? kStationHalf : -kStationHalf, side * 3.8}, {side < 0 ? -kStationHalf : kStationHalf, side * 3.8}, 4.0, 0.0, on,
              [&](int i, int) { return std::string(i % 5 == 2 ? "VN_SN_PlatformB" : "VN_SN_PlatformA"); });
        for (int i = 0; i < 6; ++i) {
            const double x = -57.0 + 22.8 * i + 2.0 * on.unit();
            s.e.piece("VN_SN_Bench", x, side * 10.4, 0.38, on, side < 0 ? 180.0 : 0.0);
            if (chance(on, 0.7)) {
                s.e.person("sit", x - 0.6, side * 10.3, 0.38, side < 0 ? 180.0 : 0.0, on);
            }
        }
        for (const double x : {-44.0, 0.0, 44.0}) {
            s.e.piece("VN_SN_Clock", x, side * 6.6, 0.0, on, 90.0).lit = 1.0f;
        }
        for (const double x : {-24.0, 24.0}) {
            s.e.piece("VN_SN_Board", x, side * 7.4, 0.0, on, 90.0).lit = 1.0f;
            s.e.light("sign", x, side * 7.4, 4.2, 6500, 14);
        }
        for (const double x : {-62.0, -33.0, 33.0, 62.0}) {
            s.e.piece("VN_SN_NameSign", x, side * 12.2, 0.38, on, side < 0 ? 180.0 : 0.0).lit = 1.0f;
        }
        s.e.piece("VN_SN_Kiosk", -14.0 * side, side * 10.6, 0.38, on, side < 0 ? 180.0 : 0.0).lit = 1.0f;
        s.e.light("bulb", -14.0 * side, side * 8.9, 2.6, 2500, 22);
        s.e.piece("VN_SN_Trolley", 17.0 + 24.0 * on.unit(), side * 8.6, 0.38, on, 80.0 + 20.0 * on.unit());
        s.e.piece("VN_SN_Trolley", -52.0 + 14.0 * on.unit(), side * 9.2, 0.38, on, -20.0 + 40.0 * on.unit());
        // People waiting: thickest near the way in, a step back from the edge.
        for (int i = 0; i < 26; ++i) {
            const double x = (on.unit() + on.unit() - 1.0) * 62.0;
            const double y = side * (5.4 + 3.2 * on.unit());
            const int what = pick(on, 5);
            s.e.person(what < 2 ? "stand" : what == 2 ? "chat" : what == 3 ? "lean" : "walk", x, y, 0.38, 360.0 * on.unit(), on);
        }
    }

    // ---- The forecourt ----------------------------------------------------------------------------------------------------------------
    Rng yard = s.stream("forecourt");
    for (const int k : {-1, 1}) {
        s.palm(16.5 * k, -17.6, yard);
        s.palm(29.0 * k, -17.4, yard);
        s.e.piece("VN_SN_Trolley", 13.4 * k, -16.4, 0.0, yard, 90.0 + 30.0 * k);
        for (const double x : {22.0, 40.0, 58.0}) {
            s.e.piece("VN_GA_Bollard", x * k, -17.8, 0.0, yard).lit = 1.0f;
            s.e.light("lantern", x * k, -17.8, 1.1, 2400, 9);
            s.e.piece("VN_GA_Bollard", x * k, 17.8, 0.0, yard).lit = 1.0f;
            s.e.light("lantern", x * k, 17.8, 1.1, 2400, 9);
        }
    }
    for (int i = 0; i < 14; ++i) {
        s.e.person(i % 3 == 0 ? "chat" : "walk", -26.0 + 52.0 * yard.unit(), -18.2 + 1.6 * yard.unit(), 0.0, 360.0 * yard.unit(), yard);
    }
}

}  // namespace colony::district
