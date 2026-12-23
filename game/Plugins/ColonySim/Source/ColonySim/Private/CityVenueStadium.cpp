// The Harbour Bowl: forty bays round an oblong pit, two straight sides of five and two round ends of fifteen, eighty arches to a storey.
// Ground arcade with stalls, betting windows and four gates, two more storeys of arches, a closed fourth with masts whose spars carry
// patched sails; on one side the upper wall fell long ago. The governor's box over the back gate, hatches and cover on the sand, a
// forecourt in front.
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

// The upper wall fell from the front's right corner round the end, as far as this bay; the two bays beside the gap hold its broken ends.
constexpr int kFallFirst = 4;
constexpr int kFallLast = 13;

// The way up into the stands, the same numbers as WAY in venue_stadium.py: a stair in the main gate's mouth, a landing in the next bay, steps up
// through the rows to a terrace in place of the last two.
constexpr int kWayBay = 3;    // beside the main gate
constexpr double kWayFoot = 0.6;
constexpr double kWayNear = 19.62;    // the stair lies between these two radii
constexpr double kWayFar = 21.62;
constexpr double kWayLanding = 2.51;
constexpr double kWayWide = 2.2;
constexpr int kWayRows = 18;          // the terrace takes the place of this row and the last

void stadiumWay(VenueSite& s) {
    const Frame& f = s.e.frame();
    const auto strip = [&](double x0, double r0, double z0, double x1, double r1, double z1, double half) {
        s.out.slopes.push_back({f.at(x0, kBowlY - r0), f.at(x1, kBowlY - r1), z0, z1, half});
    };
    const double left = 0.5 * kBay;  // the walked bay's left edge
    const double mid = 0.5 * (kWayNear + kWayFar);
    const double top = kPit + kRowDeep * kWayRows;
    const double terrace = kFirstRow + kRowRise * kWayRows;
    strip(kWayFoot, mid, 0.0, left, mid, kWayLanding, 0.5 * (kWayFar - kWayNear));
    strip(left, mid, kWayLanding, left + kWayWide, mid, kWayLanding, 0.5 * (kWayFar - kWayNear));
    strip(left + 0.5 * kWayWide, kWayFar, kWayLanding, left + 0.5 * kWayWide, top, terrace, 0.5 * kWayWide);
    strip(left, top + kRowDeep, terrace, left + kBay, top + kRowDeep, terrace, kRowDeep);
}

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

void stadiumCrowd(Emit& bay, const StadiumBay& b, bool way, Rng& rng) {
    const double full = 0.45 + 0.4 * rng.unit();  // some blocks are packed, some are not
    int who = 0;
    for (int row = 0; row < kRows; ++row) {
        const double r = kPit + 0.62 + kRowDeep * row;
        if (b.gate != 0 && row < 9) {
            continue;  // over the tunnel's mouth nobody sits
        }
        const double half = b.round ? r * std::tan(6.0 / kDeg) : 0.5 * kBay;
        if (way && row >= kWayRows) {
            break;  // the terrace
        }
        for (double x = -half + (way ? kWayWide + 0.32 : 0.95); x < half - 0.35; x += 0.56) {
            if (!chance(rng, full * (row < 14 ? 1.0 : 0.75))) {
                continue;
            }
            who = (who + 1 + pick(rng, 11)) % 12;  // never the same figure twice side by side
            Instance& p = bay.piece("VN_Fan" + std::to_string(who), x, -r, kFirstRow + kRowRise * row, rng, 180.0 + 16.0 * (rng.unit() - 0.5));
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
        for (int i = 0; i < 3; ++i) {  // a fourth pair would hang before the name over the gate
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
    s.e.piece("VN_ST_Lift", 0.0, kBowlY + 8.2, 0.02, rng);  // the big hatch, clear of the ways in from the gates
    const std::vector<StadiumBay> bays = stadiumBays();
    stadiumWay(s);
    int n = 0;
    for (const StadiumBay& b : bays) {
        const Vec2 o = s.e.frame().at(b.cx, b.cy);
        Emit bay(s.e, Frame(o.x, o.y, s.venue.yaw + b.yaw));  // -Y looks outwards
        const std::string shape = b.round ? "_R" : "_S";
        const bool way = n == kWayBay;
        const char* const stand = way ? "VN_ST_StandWalk" : b.gate == 1 ? "VN_ST_StandGateUp" : b.gate != 0 ? "VN_ST_StandGate" : "VN_ST_Stand";
        bay.piece(stand + shape, 0.0, 0.0, 0.0, rng).style = static_cast<float>((n / 5) % 4);
        const char* const ground[] = {"Bar", "Bets", "Shutter", "Store", "Bar", "Stair"};
        const std::string kind = b.gate == 1 ? "Main" : b.gate == 2 ? "Gate" : ground[(n * 5 + pick(rng, 2)) % 6];
        bay.piece("VN_ST_Ground" + kind + shape, 0.0, 0.0, 0.0, rng).lit = kind == "Shutter" ? 0.2f : 1.0f;
        bay.piece("VN_ST_Gallery" + std::string(n % 3 == 1 ? "B" : "A") + shape, 0.0, 0.0, 5.2, rng).lit = 1.0f;
        const bool fallen = n > kFallFirst && n < kFallLast;
        if (fallen) {
            bay.piece((n % 2 == 0 ? "VN_ST_LowA" : "VN_ST_LowB") + shape, 0.0, 0.0, 10.4, rng).lit = 0.6f;
        } else if (n == kFallFirst || n == kFallLast) {
            bay.piece((n == kFallFirst ? "VN_ST_FallL" : "VN_ST_FallR") + shape, 0.0, 0.0, 10.4, rng);
        } else {
            const char* const upper[] = {"VN_ST_UpperA", "VN_ST_UpperB", "VN_ST_UpperA", "VN_ST_UpperC"};
            bay.piece(upper[b.gate == 1 ? 0 : pick(rng, 4)] + shape, 0.0, 0.0, 10.4, rng).lit = 1.0f;
            bay.piece((n % 2 == 0 ? "VN_ST_AtticA" : "VN_ST_AtticB") + shape, 0.0, 0.0, 15.6, rng);
        }
        // Spars stand on the joints between bays, each on the bay's left edge, where there is a wall to carry their masts.
        const double turn = b.round ? -6.0 : 0.0;
        const double left = b.round ? 0.0 : -0.5 * kBay;
        const double a = turn / kDeg;
        const auto across = [&](double r) { return Vec2{left + r * std::sin(a), -r * std::cos(a)}; };
        const bool spar = !fallen && n != kFallLast;
        if (spar) {
            bay.piece("VN_ST_Rib", left, 0.0, 0.0, rng, turn);
        }
        if (n % 4 == 0 && !fallen) {  // the steel that holds the old wall up
            bay.piece("VN_ST_Pylon", left, 0.0, 0.0, rng, turn).lit = 1.0f;
        }
        if (b.gate == 1) {
            bay.piece("VN_ST_Hoarding", 0.0, 0.0, 0.0, rng).lit = 1.0f;
            bay.light("tube", 0.0, -kOuter - 2.0, 17.2, 9000, 16);
        }
        if (n % 2 == 0) {  // a lamp in the ground washes the wall
            const Vec2 foot = across(kOuter + 2.4);
            bay.light("lantern", foot.x, foot.y, 0.4, 2400, 70);
        }
        if (n % 4 == 2 && spar) {
            bay.piece("VN_ST_Lamps", left, 0.0, 0.0, rng, turn).lit = 1.0f;
            const Vec2 tip = across(27.0);
            bay.light("lamp", tip.x, tip.y, 15.6, 4200, 900);
        }
        // Most sails still hang; of some only the ropes and rags are left. The last one before the gap has nothing to be tied to.
        const int sail = pick(rng, 7);
        if (spar && n != kFallFirst) {
            bay.piece((sail == 6 ? "VN_ST_SailTorn" : sail % 2 == 0 ? "VN_ST_SailA" : "VN_ST_SailB") + shape, 0.0, 0.0, 0.0, rng).style = static_cast<float>(pick(rng, 5));
        }
        if (chance(rng, 0.35)) {
            hangingPlant(bay, left + 1.6, -kOuter - 0.45, chance(rng, 0.5) ? 10.3 : 5.1, 0.0, 2.0 + 2.0 * rng.unit(), rng);
        }
        stadiumCrowd(bay, b, way, fans);
        if (way) {  // the terrace fills up from the back
            for (const double x : {-1.2, 0.3, 1.0, 2.9}) {
                bay.person(chance(fans, 0.5) ? "cheer" : "stand", x, -35.25, kFirstRow + kRowRise * kWayRows, 180.0, fans);
            }
        }
        // Under the arcade: lamps, and somebody at every window that is open.
        if (kind != "Shutter") {
            bay.light("bulb", 0.0, -kOuter + 1.1, 3.6, 2300, 50);
        }
        bay.light("tube", 0.0, -kOuter + 1.8, 8.4, 2700, 45);
        if (!fallen && n % 2 == 1) {
            bay.light("lantern", 0.0, -38.6, 14.6, 2400, 60);
        }
        if (kind == "Bar" || kind == "Bets") {
            bay.person("vendor", -0.9 + 1.8 * rng.unit(), -kOuter + 1.9, 0.0, 0.0, rng);
            for (int k = 1 + pick(rng, 4); k > 0; --k) {
                bay.person(chance(rng, 0.5) ? "browse" : "chat", -2.8 + 5.6 * rng.unit(), -kOuter - 1.0 - 0.8 * rng.unit(), 0.0, 180.0, rng);
            }
        }
        for (int k = pick(rng, 3); k > 0; --k) {
            bay.person("lean", -3.4 + 6.8 * rng.unit(), -kOuter + 0.75, 5.22, 0.0, rng);
        }
        for (int k = pick(rng, 4); k > 0 && !fallen; --k) {  // the cheapest places: standing behind the last row
            bay.person(chance(rng, 0.4) ? "cheer" : "stand", -3.6 + 7.2 * rng.unit(), -37.4, 10.43, 180.0, rng);
        }
        ++n;
    }
    // The four-sided screen over the pit hangs from the ribs.
    s.e.piece("VN_ST_Screen", 0.0, kBowlY, 0.0, rng).lit = 1.0f;
    for (const int sx : {-1, 1}) {
        for (const int sy : {-1, 1}) {
            s.e.cable(3.2 * sx, kBowlY + 2.4 * sy, 14.4, 12.9 * sx, kBowlY + 27.0 * sy, 17.4, 0.35, 0.03);
        }
    }
    for (const double x : {-26.0, -9.0, 9.0, 26.0}) {
        s.e.light("lamp", x, kBowlY, 16.5, 4300, 1300);
    }
    // The governor watches from over the back gate, between two of the guard.
    Rng court = s.stream("box");
    Emit box(s.e, Frame(s.e.frame().at(0.0, kBowlY).x, s.e.frame().at(0.0, kBowlY).y, s.venue.yaw + 180.0));
    box.piece("VN_ST_Box", 0.0, 0.0, 0.0, court).lit = 1.0f;
    box.light("lantern", 0.0, -22.6, 7.8, 2500, 90);
    for (const int k : {-1, 1}) {
        box.person("guard", 2.9 * k, -21.0, 5.47, 180.0, court);
    }
    // The sand: hatches in two rows, and what the fighters take cover behind. Clear lanes stay open from the gates to the middle.
    Rng sand = s.stream("sand");
    for (const int sx : {-1, 1}) {
        for (const int sy : {-1, 1}) {
            for (int i = 0; i < 3; ++i) {
                const bool open = chance(sand, 0.4);
                s.e.piece(open ? "VN_ST_TrapB" : "VN_ST_TrapA", (9.5 + 8.5 * i) * sx, kBowlY + 6.4 * sy, 0.02, sand, chance(sand, 0.5) ? 180.0 : 0.0).lit = 1.0f;
            }
            s.e.piece("VN_ST_CoverA", 13.6 * sx, kBowlY + 9.6 * sy, 0.0, sand, 360.0 * sand.unit());
            s.e.piece("VN_ST_CoverA", 26.5 * sx, kBowlY + 10.4 * sy, 0.0, sand, 360.0 * sand.unit());
            s.e.piece("VN_ST_CoverB", 20.0 * sx + sand.unit(), kBowlY + 10.8 * sy, 0.0, sand, 90.0 * sx + 50.0 * (sand.unit() - 0.5));
        }
        s.e.piece("VN_ST_CoverB", 8.6 * sx, kBowlY + 12.4 * sx, 0.0, sand, 30.0 * (sand.unit() - 0.5));
        const char* const litter[] = {"VN_ST_LitterA", "VN_ST_LitterB", "VN_ST_LitterA", "VN_ST_LitterC", "VN_ST_LitterB"};
        for (int i = 0; i < 5; ++i) {  // between the hatches and off the paths from the gates
            const double y = (3.0 + 1.0 * sand.unit()) * (i % 2 == 0 ? 1.0 : -1.0);
            s.e.piece(litter[i], (11.0 + 5.0 * i + 1.5 * sand.unit()) * sx, kBowlY + y, 0.05, sand, 360.0 * sand.unit());
        }
    }
    // Tonight's bout, on the open sand: two fighters (the ones on the screens, data/city/arena_bouts.json), a judge, their seconds well back.
    Rng bout = s.stream("bout");
    constexpr double kSand = 0.08;
    s.e.person("fight", -0.65, kBowlY, kSand, 90.0, bout);
    s.e.person("fight", 0.65, kBowlY + 0.1, kSand, 270.0, bout);
    s.e.person("second", 0.6, kBowlY + 3.1, kSand, 0.0, bout);
    for (const int k : {-1, 1}) {
        s.e.person("second", 6.6 * k, kBowlY - 3.0 * k, kSand, k > 0 ? 270.0 : 90.0, bout);
        s.e.person("second", 7.1 * k, kBowlY - 1.6 * k, kSand, k > 0 ? 270.0 : 90.0, bout);
    }
    stadiumForecourt(s);
}

}  // namespace colony::district
