// The slave market: a walled yard behind a gate on a street near the square (docs/design/slave-market.md). Holding cells
// with galleries over them down both sides, a sale stage under a glass roof at the end, offices behind it, shops outside.
#include <cmath>
#include <string>

#include "CityDistrictEmit.h"

namespace colony::district {

namespace {

constexpr double kWingDeep = 6.0;    // the houses on the street, either side of the gate
constexpr double kGateHalf = 4.0;
constexpr double kSideDeep = 5.5;    // cells and the rooms over them
constexpr double kCellWide = 3.2;
constexpr int kCells = 5;            // each side
constexpr double kOfficeDeep = 6.0;
constexpr int kSideStoreys = 2;      // over the cells
constexpr double kMid = kSlaveYardWide * 0.5;

void slaveSide(Emit& e, int first, int finish, Rng& rng) {
    // Local x runs along the cells, the court is at -Y.
    const double len = kCellWide * kCells;
    const std::string f = "@" + std::to_string(finish);
    for (int i = 0; i < kCells; ++i) {
        const double x = kCellWide * (i + 0.5);
        e.piece("DX_HoldingCell", x, 0.0, 0.0, rng).lit = 1.0f;
        e.piece("DX_CellNumber" + std::to_string(first + i), x - 0.45, -0.15, 3.43, rng);
        e.light("bulb", x, 2.1, 2.7, 2500, 85);
        e.light("lantern", x + 0.74, -0.35, 3.3, 2300, 24);
        e.person("captive", x + 0.35, 1.4 + 0.5 * rng.unit(), 0.02, -25.0 + 50.0 * rng.unit(), rng);
        if (chance(rng, 0.4)) {
            const char* const wares[] = {"wooden_crate_01", "SR_PotGroup", "Barrel_01", "potted_plant_02"};
            e.piece(wares[pick(rng, 4)], x - 1.55, -0.55, 0.0, rng, 360.0 * rng.unit(), 0.8, 0.8, 0.8);
        }
    }
    const double z0 = kGroundStorey;
    const double top = kStorey * kSideStoreys;
    e.piece("DX_Shell" + f, len * 0.5, (1.45 + kSideDeep) * 0.5, z0, rng, 0, len, kSideDeep - 1.45, top);
    e.piece("DX_Shell" + f, len * 0.5, (4.6 + kSideDeep) * 0.5, 0.0, rng, 0, len, kSideDeep - 4.6, z0);
    const double margin = (len - 15.0) * 0.5;
    for (int s = 0; s < kSideStoreys; ++s) {
        const double z = z0 + kStorey * s;
        e.piece("DX_Beam", len * 0.5, 0.0, z, rng, 0, len, 1.0, 1.0);
        for (int b = 0; b < 5; ++b) {
            const double x = margin + 1.5 + 3.0 * b;
            const char* const fronts[] = {"DX_DoorWall3", "DX_LoggiaA3", "DX_WindowB3", "DX_LoggiaB3", "DX_WindowA3"};
            Instance& room = e.piece(fronts[(b + s * 2 + first) % 5] + f, x, 0.0, z, rng);
            room.lit = roomLight(rng);
            if (s == 0) {  // the gallery the guards walk
                e.piece("DX_BalconySlab3", x, 0.0, z, rng);
                for (int k = 0; k < 3; ++k) {
                    e.piece("DX_RailBars", x - 1.0 + k, -1.1, z, rng);
                }
            } else {
                for (int k = 0; k < 3; ++k) {
                    e.piece("DX_RailBars", x - 1.0 + k, 0.02, z, rng);
                }
                if (chance(rng, 0.5)) {
                    e.piece("DX_Hood3", x, 0.0, z + 2.5, rng, 0, 1.0, 0.8).style = static_cast<float>(pick(rng, 5));
                }
            }
        }
        for (const double x : {margin * 0.5, len - margin * 0.5}) {
            e.piece("DX_Strip" + f, x, 0.0, z, rng, 0, margin, 1.0, kStorey);
        }
    }
    for (int b = 0; b <= 5; ++b) {
        e.piece("DX_Column" + f, std::clamp(margin + 3.0 * b, 0.2, len - 0.2), 0.0, z0, rng, 0, 1.0, 1.0, top / 3.0);
    }
    const double roof = z0 + top;
    e.piece("DX_Roof", len * 0.5, kSideDeep * 0.5, roof, rng, 0, len, kSideDeep, 1.0);
    e.piece("DX_Parapet" + f, len * 0.5, 0.1, roof, rng, 0, len);
    e.piece("DX_Parapet" + f, len * 0.5, kSideDeep - 0.1, roof, rng, 180, len);
    e.piece("SR_WaterTank", 2.0 + 10.0 * rng.unit(), 3.6, roof, rng, 360.0 * rng.unit());
    e.piece("SR_Aerial", 1.0 + 12.0 * rng.unit(), 1.5, roof, rng, 360.0 * rng.unit());
    for (double x = 0.6 + rng.unit(); x < len - 0.3; x += 0.9 + 1.7 * rng.unit()) {
        hangingPlant(e, x, -0.06, roof + 0.95, 0.0, chance(rng, 0.3) ? 3.4 + 2.0 * rng.unit() : 1.1 + 1.6 * rng.unit(), rng);
        if (chance(rng, 0.16)) {
            hangingPlant(e, x + 0.4, -1.18, z0 + 0.2, 0.0, 0.6 + 0.8 * rng.unit(), rng);
        }
    }
    for (int i = 0; i < 3; ++i) {
        e.cable(0.0, -0.2, z0 - 0.12 - 0.05 * i, len, -0.2, z0 - 0.1 - 0.05 * i, 0.08 + 0.1 * rng.unit(), 0.012);
    }
}

}  // namespace

void dressSlaveMarket(const Lot& yard, Output& out, std::uint64_t seed) {
    Rng rng(seedFor(seed, yard.id));
    Emit e(out, Frame(yard.x, yard.y, yard.yaw));
    const Frame& f = e.frame();
    const double courtEnd = kSlaveYardDeep - kOfficeDeep;

    // ---- the houses: shops on the street, offices over the stage ----
    const auto house = [&](const char* name, double x, double y, double turn, int w, double d, int storeys, LotKind kind, int finish) {
        Lot l;
        l.id = yard.id + name;
        l.street = yard.street;
        l.kind = kind;
        const Vec2 at = f.at(x, y);
        l.x = at.x;
        l.y = at.y;
        l.yaw = yard.yaw + turn;
        l.w = w;
        l.d = static_cast<int>(d);
        l.storeys = storeys;
        l.finish = finish % kFinishes;
        l.joinLeft = l.joinRight = true;
        composeFacade(l, Rules{}, out, seed);
        out.lots.push_back(l);
    };
    const int wing = static_cast<int>(kMid - kGateHalf);
    house(".shopsA", 0.0, 0.0, 0.0, wing, kWingDeep, 3, LotKind::Frame, yard.finish);
    house(".shopsB", kMid + kGateHalf, 0.0, 0.0, wing, kWingDeep, 4, LotKind::Frame, yard.finish + 3);
    house(".office", 0.0, courtEnd, 0.0, static_cast<int>(kSlaveYardWide), kOfficeDeep, 5, LotKind::Office, yard.finish + 5);

    // ---- the gate ----
    e.piece("DX_MarketGate", kMid, 0.0, 0.0, rng).lit = 1.0f;
    // The Concord's emblem (docs/design/imperial-style.md): the medal over the gate and the woven star on its four banners.
    e.piece("IS_Medal", kMid, 0.1, 11.3, 0.0, 0.6, 0.6, 0.6);
    e.piece("IS_Medal", kMid, 4.9, 11.3, 180.0, 0.6, 0.6, 0.6);
    for (const double x : {-3.55, 3.55}) {
        e.piece("IS_EmblemCloth", kMid + x, -0.065, 3.2, 0.0, 0.27, 0.27, 0.27);
        e.piece("IS_EmblemCloth", kMid + x, 5.065, 3.2, 180.0, 0.27, 0.27, 0.27);
    }
    for (const double y : {1.2, 2.5, 3.8}) {
        e.light("lantern", kMid, y, 4.2, 2350, 42);
    }
    for (const double x : {-3.45, 3.45}) {
        for (const double y : {-0.26, 5.26}) {
            e.piece("DX_CageLamp", kMid + x, y, 4.44, rng).lit = 1.0f;
            e.light("lantern", kMid + x, y + (y < 0.0 ? -0.35 : 0.35), 4.1, 2350, 24);
        }
    }
    for (const double x : {-2.4, 0.0, 2.4}) {
        e.light("lantern", kMid + x, -0.85, 7.6, 2700, 26);
        e.light("lantern", kMid + x, 5.85, 7.6, 2700, 20);
    }

    // ---- the sides ----
    {
        const Vec2 a = f.at(kSideDeep, kWingDeep);
        Emit left(e, Frame(a.x, a.y, yard.yaw + 90.0));
        slaveSide(left, 0, (yard.finish + 1) % kFinishes, rng);
        const Vec2 b = f.at(kSlaveYardWide - kSideDeep, courtEnd - 1.0);
        Emit right(e, Frame(b.x, b.y, yard.yaw - 90.0));
        slaveSide(right, kCells, (yard.finish + 2) % kFinishes, rng);
    }

    // ---- the stage ----
    const double stage = courtEnd - 4.0;
    e.piece("DX_SaleStage", kMid, stage, 0.0, rng).lit = 1.0f;
    e.piece("DX_SaleCanopy", kMid, courtEnd - 5.1, 0.0, rng).lit = 1.0f;
    e.piece("DX_PriceBoard", kMid, courtEnd - 1.3, 6.5, rng).lit = 1.0f;
    for (int i = 0; i < 8; ++i) {
        e.light("bulb", kMid - 6.1 + 1.75 * i, courtEnd - 4.0, 4.1, 2600, 40);
    }
    for (const double x : {-2.4, 0.8}) {
        e.light("lantern", kMid + x, courtEnd - 2.2, 9.2, 2700, 6);
    }
    e.person("captive", kMid - 1.4, stage + 1.5, 0.9, 6.0, rng);
    e.person("stand", kMid + 3.9, stage + 1.35, 0.9, -12.0, rng);
    e.person("dealer", kMid, stage - 1.6, 0.0, 0.0, rng);
    for (const double x : {-8.0, 8.0}) {
        e.person("warden", kMid + x, stage - 0.9, 0.0, 0.0, rng);
    }
    for (const double x : {-3.6, 3.6}) {
        e.person("warden", kMid + x, kWingDeep + 0.7, 0.0, 180.0, rng);
    }

    // ---- the court ----
    e.piece("DX_ClerkBooth", kMid + 7.0, kWingDeep + 2.9, 0.0, rng, -90.0).lit = 1.0f;
    e.light("bulb", kMid + 7.8, kWingDeep + 3.5, 2.0, 2500, 20);
    e.person("vendor", kMid + 8.0, kWingDeep + 2.9, 0.12, -90.0, rng);
    for (int row = 0; row < 3; ++row) {
        const double y = stage - 3.6 - 1.75 * row;
        for (const double x : {-3.6, 3.6}) {
            e.piece("DX_MarketBench", kMid + x, y, 0.0, rng, 180.0);
            for (const double k : {-0.9, 0.1, 0.95}) {
                if (chance(rng, 0.45)) {
                    e.person("sit", kMid + x + k, y + 0.02, 0.0, 180.0 - 12.0 + 24.0 * rng.unit(), rng);
                }
            }
        }
    }
    const double buyers[][3] = {{-1.2, 11.2, 172.0}, {0.9, 12.6, 186.0}, {-0.4, 8.7, 180.0}, {-7.6, 12.4, 92.0}, {-7.9, 9.6, 78.0}, {7.9, 14.4, -96.0},
                                {7.3, 13.1, -80.0}, {5.4, 9.0, 150.0}, {-5.6, 7.8, 200.0}, {-5.0, 8.4, 20.0}, {0.6, 3.0, 184.0}, {-0.9, -0.8, 170.0}};
    for (const auto& b : buyers) {
        e.person(chance(rng, 0.5) ? "stand" : chance(rng, 0.5) ? "browse" : "chat", kMid + b[0], b[1], 0.0, b[2], rng);
    }
    for (const double x : {-1.0, 1.0}) {
        e.piece("DX_LanternPost", kMid + x * 4.6, kWingDeep + 0.6, 0.0, rng, 180.0).lit = 1.0f;
        e.light("lantern", kMid + x * 4.6, kWingDeep + 0.95, 0.75, 2200, 5);
        e.piece("DX_PlanterBox", kMid + x * 7.4, kWingDeep + 0.55, 0.0, rng);
        for (int i = 0; i < 8; ++i) {
            const char* const green[] = {"SM_ShrubRoundleaf_grown_0", "SM_SwordFern_grown_0", "calathea_orbifolia_01", "anthurium_botany_01", "SM_Banana_grown_0"};
            const double size = 0.5 + 0.4 * rng.unit();
            e.piece(green[i == 3 ? 4 : pick(rng, 4)], kMid + x * 7.4 - 0.95 + 0.27 * i, kWingDeep + 0.45 + 0.2 * rng.unit(), 0.6, rng, 360.0 * rng.unit(), size, size, size);
        }
    }
    // Bulbs on wires from gallery to gallery.
    for (int i = 0; i < 4; ++i) {  // over the front half, so they leave the board free
        const double y0 = kWingDeep + 1.4 + 1.9 * i;
        const double y1 = y0 + 0.8 - 1.6 * rng.unit();
        const double x0 = kSideDeep + 0.2;
        const double x1 = kSlaveYardWide - kSideDeep - 0.2;
        const double z = 7.0;
        const double sag = 1.0 + 0.35 * rng.unit();
        e.cable(x0, y0, z, x1, y1, z, sag, 0.009);
        const int n = 22;
        for (int k = 1; k < n; ++k) {
            const double t = static_cast<double>(k) / n;
            const double drop = 4.0 * sag * t * (1.0 - t);
            e.piece("DX_StringBulb", x0 + (x1 - x0) * t, y0 + (y1 - y0) * t, z - drop, rng).lit = 1.0f;
            if (k % 4 == 2) {
                e.light("bulb", x0 + (x1 - x0) * t, y0 + (y1 - y0) * t, z - drop - 0.2, 2450, 12);
            }
        }
    }
    e.piece("DX_Drain", kMid, 10.4, 0.0, rng);
    e.piece("water_manhole_cover", kMid + 1.6, 15.0, 0.012, rng);
}

}  // namespace colony::district
