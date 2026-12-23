// The Harbour Bowl: forty bays round an oblong pit, two straight sides of five and two round ends of fifteen. Ground arcade with
// stalls, betting windows and four gates, an open gallery above, leaning ribs with patched sails, a forecourt in front.
#include <cmath>
#include <string>

#include "CityVenueKit.h"

namespace colony::district {

namespace {

constexpr double kBowlY = 19.0;      // the pit's middle, behind the middle of the ground: the forecourt lies in front
constexpr double kBay = 8.6;         // a bay's width at the outer wall
constexpr double kStraight = 21.5;   // half the straight side
constexpr double kPit = 18.0;        // from the long axis to the foot of the stands
constexpr double kOuter = 41.07;     // to the outer wall: there a twelfth part of 144 degrees is just as wide as a straight bay
constexpr int kRows = 20;
constexpr double kRowDeep = 0.88;
constexpr double kRowRise = 0.46;
constexpr double kFirstRow = 2.05;

struct StadiumBay {
    double cx, cy;    // what its radius starts from
    double yaw;       // its outer wall looks along local -Y
    bool round;
    int gate;         // 0 none, 1 the main gate, 2 a side gate
};

std::vector<StadiumBay> stadiumBays() {
    std::vector<StadiumBay> bays;
    for (int i = 0; i < 5; ++i) {  // front
        bays.push_back({-kStraight + kBay * (i + 0.5), kBowlY, 0.0, false, i == 2 ? 1 : 0});
    }
    for (int i = 0; i < 15; ++i) {  // right end, turning from the front to the back
        bays.push_back({kStraight, kBowlY, 12.0 * i + 6.0, true, i == 7 ? 2 : 0});
    }
    for (int i = 0; i < 5; ++i) {
        bays.push_back({kStraight - kBay * (i + 0.5), kBowlY, 180.0, false, i == 2 ? 2 : 0});
    }
    for (int i = 0; i < 15; ++i) {
        bays.push_back({-kStraight, kBowlY, 180.0 + 12.0 * i + 6.0, true, i == 7 ? 2 : 0});
    }
    return bays;
}

void stadiumCrowd(Emit& bay, const StadiumBay& b, Rng& rng) {
    const double full = 0.45 + 0.4 * rng.unit();  // some blocks are packed, some are not
    for (int row = 0; row < kRows; ++row) {
        const double r = kPit + 0.62 + kRowDeep * row;
        if (b.gate != 0 && row < 9) {
            continue;  // over the tunnel's mouth nobody sits
        }
        const double half = b.round ? r * std::tan(6.0 / kDeg) : 0.5 * kBay;
        for (double x = -half + 0.95; x < half - 0.35; x += 0.56) {
            if (!chance(rng, full * (row < 14 ? 1.0 : 0.75))) {
                continue;
            }
            Instance& p = bay.piece("VN_Fan" + std::to_string(pick(rng, 12)), x, -r, kFirstRow + kRowRise * row, rng, 180.0 + 16.0 * (rng.unit() - 0.5));
            p.sx = p.sy = p.sz = 0.94f + 0.12f * rng.unit();
        }
    }
}

void stadiumForecourt(VenueSite& s) {
    Rng rng = s.stream("forecourt");
    const double back = kBowlY - kOuter - 4.0;  // the ribs' feet
    // The way in: from the street straight to the main gate, ten metres wide, always free.
    const auto way = [](double x) { return std::fabs(x) < 5.5; };
    for (const int side : {-1, 1}) {
        for (int i = 0; i < 4; ++i) {
            s.e.piece("VN_ST_Banner", side * 7.0, -60.0 + 8.6 * i, 0.0, rng, side > 0 ? 0.0 : 180.0).style = static_cast<float>(i % 2);
        }
        s.palm(side * 15.5, -56.5, rng);
        s.palm(side * 28.0, -57.5, rng);
        s.palm(side * 46.0, -54.0, rng);
        s.palm(side * 58.5, -46.0, rng);
        s.palm(side * 58.0, -22.0, rng);
        for (const double x : {21.5, 39.0, 53.0}) {
            s.e.piece("DX_StreetLamp", side * x, -59.5, 0.0, rng, 0.0);
            s.e.light("lamp", side * x, -58.4, 5.4, 2600, 60);
        }
        // Food stalls in two curved rows, their counters to the way in.
        int index = side > 0 ? 3 : 11;
        for (int i = 0; i < 6; ++i) {
            const double x = side * (13.0 + 4.6 * i);
            const double y = -43.0 + 0.10 * i * i;
            if (!s.clear(x, y, 2.5)) {
                continue;
            }
            const double w = 3.1 + 0.9 * rng.unit();
            const Vec2 at = s.e.frame().at(x + w * 0.5, y);
            Emit st(s.e, Frame(at.x, at.y, s.venue.yaw + 90.0));
            marketStall(st, w, 2.6, index++, rng);
            for (int k = pick(rng, 3); k > 0; --k) {
                s.e.person("browse", x - 1.0 + 2.0 * rng.unit(), y - 1.0 - 0.6 * rng.unit(), 0.0, 180.0, rng);
            }
        }
        // Ticket booths beside the gate, with a queue at each.
        for (int i = 0; i < 2; ++i) {
            const double x = side * (9.5 + 4.2 * i);
            const double y = back - 3.4;
            s.e.piece("VN_ST_Booth", x, y, 0.0, rng, 0.0).lit = 1.0f;
            s.e.light("tube", x, y - 1.5, 2.45, 3000, 30);
            s.e.person("vendor", x, y + 0.35, 0.0, 0.0, rng);
            double q = y - 1.5;
            for (int k = 3 + pick(rng, 4); k > 0; --k) {
                s.e.person(k % 3 == 0 ? "chat" : "stand", x + 0.3 * (rng.unit() - 0.5), q, 0.0, 180.0 + 30.0 * (rng.unit() - 0.5), rng);
                q -= 0.75 + 0.3 * rng.unit();
            }
        }
        // Bulbs from palm to palm.
        s.stringLamps({side * 15.5, -56.5}, 4.2, {side * 28.0, -57.5}, 4.4, 0.8, rng);
        s.stringLamps({side * 28.0, -57.5}, 4.4, {side * 46.0, -54.0}, 4.3, 1.1, rng);
        s.stringLamps({side * 46.0, -54.0}, 4.3, {side * 58.5, -46.0}, 4.2, 0.9, rng);
    }
    // The champion stands to one side, so the gate is seen from the street.
    s.e.piece("VN_ST_Champion", 9.6, -50.0, 0.0, rng, -14.0);
    for (const int k : {-1, 1}) {
        s.e.light("lamp", 9.6 + 1.9 * k, -52.0, 0.5, 2600, 45);
    }
    // Turnstiles across the gate's mouth, with two lanes left open.
    for (int i = -3; i <= 3; ++i) {
        if (i != 0) {
            s.e.piece("VN_ST_Turnstile", 1.35 * i, back - 0.6, 0.0, rng);
        }
    }
    // The crowd on match night.
    for (int i = 0; i < 150; ++i) {
        const double x = -60.0 + 120.0 * rng.unit();
        const double y = -62.0 + (back + 60.0) * rng.unit();
        const bool centre = way(x);
        if (y > -46.5 && y < -37.0 && !centre) {
            continue;  // the stalls
        }
        if (std::hypot(x - 9.6, y + 50.0) < 2.6 || (std::fabs(x) > 6.0 && std::fabs(x) < 18.0 && y > back - 6.5) || !s.clear(x, y, 0.6)) {
            continue;
        }
        const bool walks = centre || chance(rng, 0.6);
        s.e.person(walks ? "walk" : chance(rng, 0.6) ? "chat" : "cheer", x, y, 0.0, walks ? (chance(rng, 0.8) ? 180.0 : 0.0) + 40.0 * (rng.unit() - 0.5) : 360.0 * rng.unit(), rng);
    }
}

}  // namespace

void dressStadium(VenueSite& s) {
    const double back = kBowlY - kOuter - 4.0;
    s.paving(-s.info.halfWidth, s.info.halfWidth, -s.info.halfDepth, back + 6.0);
    s.paving(-s.info.halfWidth, s.info.halfWidth, back + 6.0, s.info.halfDepth);
    Rng rng = s.stream("bowl");
    Rng fans = s.stream("fans");
    s.e.piece("VN_ST_Pit", 0.0, kBowlY, 0.0, rng);
    s.e.piece("VN_ST_Ring", 0.0, kBowlY, 0.0, rng).lit = 1.0f;
    const std::vector<StadiumBay> bays = stadiumBays();
    int n = 0;
    for (const StadiumBay& b : bays) {
        const Vec2 o = s.e.frame().at(b.cx, b.cy);
        Emit bay(s.e, Frame(o.x, o.y, s.venue.yaw + b.yaw));  // -Y looks outwards
        const std::string shape = b.round ? "_R" : "_S";
        bay.piece((b.gate != 0 ? "VN_ST_StandGate" : "VN_ST_Stand") + shape, 0.0, 0.0, 0.0, rng).style = static_cast<float>((n / 5) % 4);
        const char* const ground[] = {"Bar", "Bets", "Shutter", "Store", "Bar", "Stair"};
        const std::string kind = b.gate == 1 ? "Main" : b.gate == 2 ? "Gate" : ground[(n * 5 + pick(rng, 2)) % 6];
        bay.piece("VN_ST_Ground" + kind + shape, 0.0, 0.0, 0.0, rng).lit = kind == "Shutter" ? 0.2f : 1.0f;
        bay.piece("VN_ST_Gallery" + std::string(n % 3 == 1 ? "B" : "A") + shape, 0.0, 0.0, 5.2, rng).lit = 1.0f;
        // Ribs stand on the joints between bays, each on the bay's left edge.
        const double turn = b.round ? -6.0 : 0.0;
        const double left = b.round ? 0.0 : -0.5 * kBay;
        bay.piece("VN_ST_Rib", left, 0.0, 0.0, rng, turn);
        {   // a lamp in the ground behind each rib's foot washes the rib and the wall
            const double a = turn / kDeg;
            const double foot = kOuter + 2.2;
            bay.light("lantern", left + foot * std::sin(a), -foot * std::cos(a), 0.4, 2400, 60);
        }
        if (n % 4 == 2) {
            bay.piece("VN_ST_Lamps", left, 0.0, 0.0, rng, turn).lit = 1.0f;
            const double a = turn / kDeg;
            bay.light("lamp", left + 25.0 * std::sin(a), -25.0 * std::cos(a), 19.0, 4200, 900);
        }
        // Three sails in four still hang; of some only the ropes and rags are left.
        const int sail = pick(rng, 7);
        bay.piece((sail == 6 ? "VN_ST_SailTorn" : sail % 2 == 0 ? "VN_ST_SailA" : "VN_ST_SailB") + shape, 0.0, 0.0, 0.0, rng).style = static_cast<float>(pick(rng, 5));
        if (chance(rng, 0.35)) {
            hangingPlant(bay, left + 1.0, -kOuter - 0.35, 12.3, 0.0, 3.0 + 3.0 * rng.unit(), rng);
        }
        stadiumCrowd(bay, b, fans);
        // Under the arcade: lamps, and somebody at every window that is open.
        if (kind != "Shutter") {
            bay.light("bulb", 0.0, -kOuter + 1.1, 3.6, 2300, 50);
        }
        bay.light("tube", 0.0, -kOuter + 1.6, 8.6, 2700, 60);
        if (kind == "Bar" || kind == "Bets") {
            bay.person("vendor", -0.9 + 1.8 * rng.unit(), -kOuter + 1.9, 0.0, 0.0, rng);
            for (int k = 1 + pick(rng, 4); k > 0; --k) {
                bay.person(chance(rng, 0.5) ? "browse" : "chat", -2.8 + 5.6 * rng.unit(), -kOuter - 1.0 - 0.8 * rng.unit(), 0.0, 180.0, rng);
            }
        }
        for (int k = pick(rng, 3); k > 0; --k) {
            bay.person("lean", -3.4 + 6.8 * rng.unit(), -kOuter + 0.75, 5.22, 0.0, rng);
        }
        ++n;
    }
    // The four-sided screen over the pit hangs from the ribs.
    s.e.piece("VN_ST_Screen", 0.0, kBowlY, 0.0, rng).lit = 1.0f;
    for (const int sx : {-1, 1}) {
        for (const int sy : {-1, 1}) {
            s.e.cable(3.2 * sx, kBowlY + 2.4 * sy, 14.4, 12.9 * sx, kBowlY + 26.8 * sy, 19.6, 0.35, 0.03);
            s.e.cable(3.2 * sx, kBowlY + 2.4 * sy, 14.4, (kStraight + 21.0) * sx, kBowlY + 16.0 * sy, 19.6, 0.5, 0.03);
        }
    }
    for (const double x : {-26.0, -9.0, 9.0, 26.0}) {
        s.e.light("lamp", x, kBowlY, 16.5, 4300, 1300);
    }
    // Tonight's bout: two fighters in the ring, a judge, seconds in the corners.
    Rng bout = s.stream("bout");
    s.e.person("fight", -0.65, kBowlY, 1.05, 90.0, bout);
    s.e.person("fight", 0.65, kBowlY + 0.1, 1.05, 270.0, bout);
    s.e.person("stand", 0.4, kBowlY + 2.1, 1.05, 0.0, bout);
    for (const int k : {-1, 1}) {
        s.e.person("cheer", 5.6 * k, kBowlY - 3.0 * k, 0.0, k > 0 ? 270.0 : 90.0, bout);
        s.e.person("stand", 5.9 * k, kBowlY - 1.6 * k, 0.0, k > 0 ? 270.0 : 90.0, bout);
    }
    stadiumForecourt(s);
}

}  // namespace colony::district
