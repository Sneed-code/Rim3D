// Facade composer: one lot becomes a lived-in building front made of kit pieces (docs/design/city-district-rules.md).
// Local frame: x 0..w along the pavement, y 0 at the building line, -y towards the street.
// SR_* pieces are the shop row kit (1 m), UR_* the urban kit, DX_* the district kit (tools/citygen/district/kit.py).
#include <cmath>

#include "CityDistrictEmit.h"

namespace colony::district {

namespace {

enum class Bay { Loggia, Balcony, Window, Louvre, Blank };

const char* const kRails[] = {"DX_RailBars", "DX_RailBars", "DX_RailMesh", "DX_RailSheet", "DX_RailConcrete"};

std::string finished(const char* mesh, int finish) { return std::string(mesh) + "@" + std::to_string(finish); }

// Backs and free sides mix three windows; only the lower storeys have grilles. No dice: the same bay always gets the same one.
const char* plainWindow(int storey, int bay) {
    const int k = (storey * 7 + bay * 13 + storey * bay * 3) % 9;
    return k < 2 ? "DX_WindowS1" : k < 5 && storey < 5 ? "DX_WindowS2" : "DX_WindowS";
}

// What the years leave on a wall: render fallen off the bricks, vents, wiring, the iron plates of the rods that hold it.
// x is the middle of a free stretch `wide` metres across, z its foot.
void wallYears(Emit& e, double x, double y, double z, double wide, double high, double yaw, Rng& rng) {
    const auto spread = [&](double keep) { return std::max(0.0, wide * 0.5 - keep) * (2.0 * rng.unit() - 1.0); };
    const double along = yaw == 0.0 ? 1.0 : 0.0;  // the free sides run front to back
    const auto put = [&](const char* mesh, double off, double up, double size) {
        e.piece(mesh, x + off * along, y + off * (1.0 - along), z + up, rng, yaw, size, 1.0, size);
    };
    if (chance(rng, 0.24)) {
        const char* const patches[] = {"DX_BrickPatch0", "DX_BrickPatch1", "DX_BrickPatch2"};
        const int kind = high < 1.2 ? 2 * pick(rng, 2) : pick(rng, 3);
        const double size = high < 1.2 ? 0.75 + 0.3 * rng.unit() : 0.9 + 0.9 * rng.unit();
        put(patches[kind], spread(0.7 * size), high * (0.4 + 0.2 * rng.unit()), size);
    }
    if (chance(rng, 0.22)) {
        put("DX_WallVent", spread(0.3), high * 0.55, 1.0);
    }
    if (chance(rng, 0.1)) {
        put("DX_TiePlate", spread(0.3), high * 0.5, 1.0);
    }
}

// What a household keeps on its rail: washing, plants, itself.
void balconyLife(Emit& e, double x, double y, double z, Rng& rng, bool market, int floor) {
    if (chance(rng, 0.52)) {
        const int n = 1 + pick(rng, 3);
        for (int i = 0; i < n; ++i) {
            Instance& c = e.piece("DX_Cloth" + std::to_string(pick(rng, 8)), x - 1.0 + i * 0.75 + 0.2 * rng.unit(),
                                  y - 0.06, z + 1.08, rng, 180.0 * pick(rng, 2));
            c.style = static_cast<float>(pick(rng, 10));
        }
    }
    if (chance(rng, 0.42)) {
        hangingPlant(e, x - 0.6 + 1.2 * rng.unit(), y - 0.03, z + 1.0, 0.0, 0.9 + 1.6 * rng.unit(), rng);
    }
    if (chance(rng, 0.45)) {
        const char* const pots[] = {"potted_plant_01", "potted_plant_02", "potted_plant_04", "SR_PotGroup", "calathea_orbifolia_01",
                                    "anthurium_botany_01", "fern_02", "pachira_aquatica_01"};
        e.piece(pots[pick(rng, 8)], x - 1.0 + 2.0 * rng.unit(), y + 0.3, z + 0.02, rng, 360.0 * rng.unit());
    }
    const double watching = floor > 3 ? 0.04 : market ? 0.42 : 0.10;
    if (chance(rng, watching)) {
        e.person("lean", x - 0.7 + 0.5 * rng.unit(), y + 0.34, z + 0.02, -12.0 + 24.0 * rng.unit(), rng);
        if (chance(rng, 0.45)) {
            e.person(chance(rng, 0.5) ? "lean" : "stand", x + 0.35 + 0.4 * rng.unit(), y + 0.36, z + 0.02, -35.0 + 50.0 * rng.unit(), rng);
        }
    }
}

void railRun(Emit& e, double x0, double w, double y, double z, const std::string& mesh, Rng& rng) {
    const int n = static_cast<int>(std::lround(w));
    for (int i = 0; i < n; ++i) {
        e.piece(mesh, x0 + 0.5 + i, y, z, rng);
    }
}

void airConditioner(Emit& e, double x, double z, Rng& rng) {
    const char* const units[] = {"SR_AC_A", "SR_AC_B", "exterior_aircon_unit"};
    const int k = pick(rng, 3);
    if (k == 2) {
        e.piece(units[k], x, -0.22, z, rng);
    } else {
        e.piece(units[k], x, 0.0, z, rng);
    }
    if (chance(rng, 0.6)) {
        e.piece("SR_CableDrop", x + 0.3, 0.0, z, rng);
    }
}

void frameCell(Emit& e, Bay bay, double x, double z, int finish, int floor, bool market, bool shallow, Rng& rng) {
    const auto lit = [&rng] { return roomLight(rng); };
    const double mood = rng.unit();
    if (mood < 0.10) {  // somebody closed the bay in with sheet iron
        e.piece("DX_Sheet3", x, 0.0, z, rng).style = static_cast<float>(pick(rng, 4));
        if (chance(rng, 0.7)) {
            airConditioner(e, x + 0.6, z + 1.3, rng);
        }
        return;
    }
    switch (bay) {
        case Bay::Loggia: {
            Instance& l = e.piece(finished(chance(rng, 0.5) ? "DX_LoggiaA3" : "DX_LoggiaB3", finish), x, 0.0, z, rng);
            l.lit = lit();
            if (l.lit > 0.0f && market && floor < 6) {
                e.light("room", x + 0.3, 0.8, z + 2.2, 2500, 9.0 * l.lit);
            }
            if (mood < 0.24) {
                e.piece("DX_Cage3", x, -0.02, z, rng);
            } else {
                railRun(e, x - 1.5, 3.0, 0.02, z, kRails[pick(rng, 5)], rng);
            }
            balconyLife(e, x, 0.0, z, rng, market, floor);
            break;
        }
        case Bay::Balcony: {
            Instance& b = e.piece(finished("DX_DoorWall3", finish), x, 0.0, z, rng);
            b.lit = lit();
            if (chance(rng, 0.3)) {
                e.piece("DX_Conduit3", x - 1.3, 0.0, z, rng);
            }
            if (b.lit > 0.0f && market && floor < 6) {
                e.light("room", x + 0.05, -0.35, z + 2.1, 2500, 9.0 * b.lit);
            }
            const double out = shallow ? 0.8 : 1.15;
            e.piece("DX_BalconySlab3", x, 0.0, z, rng, 0, 1.0, out / 1.15);
            railRun(e, x - 1.5, 3.0, -out + 0.05, z, kRails[pick(rng, 5)], rng);
            e.piece("DX_RailSide", x - 1.46, 0.0, z, 0, 1.0, out / 1.15);
            e.piece("DX_RailSide", x + 1.46, 0.0, z, 0, 1.0, out / 1.15);
            balconyLife(e, x, -out + 0.05, z, rng, market, floor);
            if (chance(rng, 0.3)) {
                e.piece("DX_Hood3", x, 0.0, z + 2.55, rng, 0, 1.0, out).style = static_cast<float>(pick(rng, 5));
            }
            break;
        }
        case Bay::Window: {
            Instance& w = e.piece(finished(chance(rng, 0.5) ? "DX_WindowA3" : "DX_WindowB3", finish), x, 0.0, z, rng);
            w.lit = lit();
            wallYears(e, x, 0.0, z, 2.6, 0.85, 0.0, rng);
            if (chance(rng, 0.45)) {
                airConditioner(e, x - 0.9 + 1.7 * rng.unit(), z + 0.05, rng);
            }
            if (chance(rng, 0.35)) {
                e.piece("DX_Grille3", x, 0.0, z + 0.9, rng);
            }
            if (chance(rng, 0.3)) {
                e.piece("DX_Hood3", x, 0.0, z + 2.45, rng, 0, 0.9, 0.7).style = static_cast<float>(pick(rng, 5));
            }
            if (chance(rng, 0.3)) {
                for (int i = 0; i < 3; ++i) {
                    e.piece("DX_Cloth" + std::to_string(pick(rng, 8)), x - 0.8 + 0.7 * i, -0.45, z + 0.95, rng).style =
                        static_cast<float>(pick(rng, 10));
                }
                e.piece("DX_Pole3", x, -0.45, z + 0.97, rng);
            }
            break;
        }
        case Bay::Louvre:
            e.piece(finished("DX_Louvre3", finish), x, 0.0, z, rng);
            if (chance(rng, 0.6)) {
                airConditioner(e, x + 0.9 * (rng.unit() - 0.5), z + 1.2, rng);
            }
            break;
        case Bay::Blank:
            e.piece(finished("DX_Wall3", finish), x, 0.0, z, rng);
            wallYears(e, x, 0.0, z, 2.8, 2.6, 0.0, rng);
            if (chance(rng, 0.4)) {
                e.piece("DX_Conduit3", x - 0.9, 0.0, z, rng);
            }
            break;
    }
}

void groundFloor(const Lot& lot, Emit& e, Rng& rng, double x0, int bays, bool market) {
    const std::string f = std::to_string(lot.finish);
    const int door = pick(rng, bays);
    for (int b = 0; b < bays; ++b) {
        const double x = x0 + 1.5 + 3.0 * b;
        if (lot.kind == LotKind::Office && b != door) {
            const char* const closed[] = {"DX_WindowB3@", "DX_Louvre3@", "DX_WindowA3@", "DX_Wall3@"};
            const int k = pick(rng, 4);
            e.piece(closed[k] + f, x, 0.0, 0.0, rng, 0, 1.0, 1.0, kGroundStorey / 3.0).lit = roomLight(rng);
            if (k != 1) {
                e.piece("DX_Grille3", x, 0.0, 1.05, rng, 0, 1.0, 1.0, 1.15);
            }
            continue;
        }
        if (b == door) {
            e.piece("DX_Entry3@" + f, x, 0.0, 0.0, rng).lit = 0.8f;
            e.piece("SR_MeterBank", x + 1.05, 0.0, 0.8, rng);
            continue;
        }
        const double roll = rng.unit();
        if (roll < (market ? 0.62 : 0.58)) {
            Instance& s = e.piece("DX_ShopOpen" + std::to_string(pick(rng, 4)) + "@" + f, x, 0.0, 0.0, rng);
            s.lit = 0.6f + 0.4f * rng.unit();
            e.light("tube", x, 1.2, 2.6, chance(rng, 0.35) ? 5200 : 2900, 26);
        } else {
            e.piece("DX_Shutter3@" + f, x, 0.0, 0.0, rng, 0, 1.0, 1.0, 1.0).style = static_cast<float>(pick(rng, 6));
        }
    }
}

void servicePipes(Emit& e, const Lot& lot, const std::vector<double>& lines, Rng& rng) {
    const double top = lot.height();
    for (const double x : lines) {
        if (!chance(rng, 0.42)) {
            continue;
        }
        const bool big = chance(rng, 0.35);
        const int runs = 1 + pick(rng, 3);
        for (int r = 0; r < runs; ++r) {
            const double px = x + 0.24 * r - 0.12;
            const char* const mesh = big && r == 0 ? "DX_PipeBig" : "DX_PipeV";
            const double from = r == 0 ? 0.0 : kGroundStorey + kStorey * pick(rng, 2);
            for (double z = from; z < top - 0.1; z += 3.0) {
                e.piece(mesh, px, -0.16, z, rng, 0, 1.0, 1.0, std::min(1.0, (top - z) / 3.0));
            }
        }
    }
    // One fat service run across the first floor, and a cable bundle at another height.
    if (chance(rng, 0.6)) {
        const double z = kGroundStorey + 0.05;
        for (int i = 0; i < lot.w; ++i) {
            e.piece(chance(rng, 0.5) ? "SR_PipeRun" : "DX_PipeH", 0.5 + i, -0.30, z, rng);
        }
    }
    // Green gets in everywhere it can hold on: slab edges, pipe brackets, broken gutters.
    const int tufts = lot.w * lot.storeys / 9;
    for (int i = 0; i < tufts; ++i) {
        const double z = kGroundStorey + kStorey * pick(rng, std::max(1, lot.storeys - 1)) + (chance(rng, 0.5) ? 0.0 : 2.85);
        hangingPlant(e, 0.3 + rng.unit() * (lot.w - 0.6), -0.16, z, 0.0, 0.8 + 2.2 * rng.unit(), rng);
    }
    const int bundles = 1 + pick(rng, 3);
    for (int b = 0; b < bundles; ++b) {
        const double z = kGroundStorey + 2.7 + kStorey * pick(rng, std::max(1, lot.storeys - 1));
        for (int i = 0; i < 3; ++i) {
            e.cable(0.0, -0.28 - 0.05 * i, z + 0.06 * i, lot.w, -0.28, z + 0.1 - 0.05 * i, 0.12 + 0.35 * rng.unit(), 0.012 + 0.012 * rng.unit());
        }
    }
}

void roof(const Lot& lot, Emit& e, Rng& rng) {
    const double z = lot.height();
    const double w = lot.w;
    const double d = lot.d;
    e.piece("DX_Roof", w * 0.5, d * 0.5, z, rng, 0, w, d, 1.0);
    const std::string f = "@" + std::to_string(lot.finish);
    e.piece("DX_Parapet" + f, w * 0.5, 0.1, z, rng, 0, w, 1.0, 1.0);
    e.piece("DX_Parapet" + f, w * 0.5, d - 0.1, z, rng, 180, w, 1.0, 1.0);
    e.piece("DX_Parapet" + f, 0.1, d * 0.5, z, rng, -90, d, 1.0, 1.0);
    e.piece("DX_Parapet" + f, w - 0.1, d * 0.5, z, rng, 90, d, 1.0, 1.0);
    if (chance(rng, 0.6) && w > 7) {  // the rooftop room nobody asked permission for
        const double sw = 3.0 + pick(rng, 3);
        const double x = 0.4 + sw * 0.5 + rng.unit() * (w - sw - 0.8);
        Instance& s = e.piece("DX_Shack", x, 2.2 + rng.unit() * 2.0, z, rng, 0, sw / 4.0, 1.0, 0.9 + 0.2 * rng.unit());
        s.style = static_cast<float>(pick(rng, 4));
        s.lit = roomLight(rng);
    } else {
        e.piece("SR_RoofHut", w * 0.5, d * 0.6, z, rng, 90.0 * pick(rng, 4));
    }
    const int tanks = 1 + pick(rng, 3);
    for (int i = 0; i < tanks; ++i) {
        e.piece(chance(rng, 0.6) ? "SR_WaterTank" : "UR_Tank", 1.4 + rng.unit() * (w - 2.8), d - 1.5 - 2.5 * rng.unit(), z, rng, 360.0 * rng.unit());
    }
    for (int i = 0; i < 2; ++i) {
        if (chance(rng, 0.6)) {
            e.piece("SR_Aerial", 0.8 + rng.unit() * (w - 1.6), 0.9 + rng.unit() * 2.0, z, rng, 360.0 * rng.unit());
        }
    }
    // The roof edge is the building's garden: shrubs behind the parapet, long curtains over it (concept A2).
    const bool lush = chance(rng, 0.55);
    for (double x = 0.5 + 1.5 * rng.unit(); x < w - 0.3; x += (lush ? 0.9 : 2.6) + 1.8 * rng.unit()) {
        const char* const shrubs[] = {"SM_ShrubRoundleaf_grown_0", "SM_ShrubRoundleaf_grown_1", "SM_SwordFern_grown_0", "SM_Bougainvillea_grown_0", "SM_Banana_grown_0"};
        if (chance(rng, 0.62)) {
            hangingPlant(e, x, -0.06, z + 0.95, 0.0, chance(rng, 0.35) ? 3.5 + 4.0 * rng.unit() : 1.2 + 2.0 * rng.unit(), rng);
        }
        if (chance(rng, 0.7)) {
            const double size = 0.55 + 0.5 * rng.unit();
            const int kind = chance(rng, 0.86) ? pick(rng, 3) : 3 + pick(rng, 2);
            e.piece(shrubs[kind], x, 0.75, z, rng, 360.0 * rng.unit(), size, size, size);
        }
    }
    for (int side = 0; side < 2; ++side) {
        if (!(side == 0 ? lot.joinLeft : lot.joinRight) && chance(rng, 0.6)) {
            for (double y = 1.0; y < d - 1.0; y += 1.6 + 2.2 * rng.unit()) {
                hangingPlant(e, side == 0 ? -0.06 : w + 0.06, y, z + 0.95, side == 0 ? -90.0 : 90.0, 1.5 + 4.0 * rng.unit() * rng.unit(), rng);
            }
        }
    }
    // People live up here: washing lines, a vegetable bed, a second hut at the back, a lamp over the chairs.
    if (chance(rng, 0.6)) {
        const double y = d * (0.35 + 0.25 * rng.unit());
        e.cable(0.6, y, z + 2.3, w - 0.6, y, z + 2.3, 0.12, 0.008);
        for (double x = 1.0; x < w - 1.6; x += 0.8 + 0.7 * rng.unit()) {
            e.piece("DX_Cloth" + std::to_string(pick(rng, 8)), x, y, z + 2.25, rng).style = static_cast<float>(pick(rng, 10));
        }
        for (const double x : {0.6, w - 0.6}) {
            e.piece("DX_PipeV", x, y, z, rng, 0, 0.5, 0.5, 0.78);
        }
    }
    if (chance(rng, 0.45)) {
        const double y = d - 1.0;
        for (double x = 0.8; x < w * 0.7; x += 0.7) {
            e.piece(chance(rng, 0.6) ? "UR_Plant" : "UR_Weed", x, y - 0.8 * rng.unit(), z, rng, 360.0 * rng.unit(), 1.3, 1.3, 1.3);
        }
    }
    if (d > 10 && chance(rng, 0.35)) {
        Instance& hut = e.piece("DX_Shack", w * (0.3 + 0.4 * rng.unit()), d - 3.0, z, rng, 180, 0.8, 1.0, 0.9);
        hut.style = static_cast<float>(pick(rng, 4));
        hut.lit = roomLight(rng);
    }
    if (chance(rng, 0.5)) {
        const double x = 1.0 + rng.unit() * (w - 2.0);
        e.piece("plastic_monobloc_chair_01", x, d * 0.4, z, rng, 360.0 * rng.unit());
        e.piece("plastic_monobloc_chair_01", x + 0.9, d * 0.4 + 0.3, z, rng, 360.0 * rng.unit());
        e.piece("DX_Bulb", x + 0.4, d * 0.4 + 0.2, z + 2.3, rng);
        e.light("bulb", x + 0.4, d * 0.4 + 0.2, z + 2.0, 2500, 25);
    }
}

void composeFrame(const Lot& lot, Emit& e, Output& out, Rng& rng) {
    const bool market = lot.kind == LotKind::Market;
    const int bays = std::max(1, lot.w / 3);
    const double margin = (lot.w - 3.0 * bays) * 0.5;
    const std::string f = "@" + std::to_string(lot.finish);
    const double top = lot.height();
    // The frame: one column line per bay edge, one beam per floor.
    std::vector<double> lines;
    for (int b = 0; b <= bays; ++b) {
        lines.push_back(margin + 3.0 * b);
    }
    for (const double x : lines) {
        const double cx = std::min(std::max(x, 0.2), lot.w - 0.2);
        e.piece("DX_Column" + f, cx, 0.0, 0.0, rng, 0, 1.0, 1.0, top / 3.0);
    }
    for (int s = 1; s < lot.storeys; ++s) {
        e.piece("DX_Beam", lot.w * 0.5, 0.0, kGroundStorey + kStorey * (s - 1), rng, 0, lot.w, 1.0, 1.0);
    }
    if (margin > 0.05) {
        for (const double x : {margin * 0.5, lot.w - margin * 0.5}) {
            e.piece("DX_Strip" + f, x, 0.0, 0.0, rng, 0, margin, 1.0, top);
        }
    }
    std::vector<Bay> pattern;
    for (int b = 0; b < bays; ++b) {
        const double r = rng.unit();
        pattern.push_back(market ? (r < 0.34 ? Bay::Loggia : r < 0.76 ? Bay::Balcony : r < 0.92 ? Bay::Window : Bay::Louvre)
                                 : (r < 0.28 ? Bay::Loggia : r < 0.50 ? Bay::Balcony : r < 0.86 ? Bay::Window : r < 0.95 ? Bay::Louvre : Bay::Blank));
    }
    const bool shallow = chance(rng, 0.3);
    const bool gallery = market && chance(rng, 0.45);  // an unbroken access balcony on the first floor
    groundFloor(lot, e, rng, margin, bays, market);
    for (int s = 1; s < lot.storeys; ++s) {
        const double z = kGroundStorey + kStorey * (s - 1);
        for (int b = 0; b < bays; ++b) {
            const Bay bay = gallery && s == 1 ? Bay::Balcony : pattern[static_cast<std::size_t>(b)];
            frameCell(e, bay, margin + 1.5 + 3.0 * b, z, lot.finish, s, market, shallow, rng);
        }
    }
    servicePipes(e, lot, lines, rng);
    (void)out;
}

void composeWalkup(const Lot& lot, Emit& e, Rng& rng) {
    const std::string f = "@" + std::to_string(lot.finish);
    std::vector<int> column;  // 0 wall, 1..3 window kinds, 4 balcony
    const int kind = 1 + pick(rng, 3);
    for (int i = 0; i < lot.w; ++i) {
        const bool edge = i == 0 || i == lot.w - 1;
        column.push_back(edge ? 0 : (i % 2 == 1) ? (chance(rng, 0.22) ? 4 : kind) : 0);
    }
    const int bays = std::max(1, lot.w / 3);
    const double margin = (lot.w - 3.0 * bays) * 0.5;
    groundFloor(lot, e, rng, margin, bays, false);
    if (margin > 0.05) {
        for (const double x : {margin * 0.5, lot.w - margin * 0.5}) {
            e.piece("DX_Strip" + f, x, 0.0, 0.0, rng, 0, margin, 1.0, kGroundStorey);
        }
    }
    const char* const walls[] = {"SR_Wall_A", "SR_Wall_B", "SR_Wall_C"};
    const char* const windows[] = {"SR_Window_A", "SR_Window_B", "SR_Window_C"};
    for (int s = 1; s < lot.storeys; ++s) {
        const double z = kGroundStorey + kStorey * (s - 1);
        for (int i = 0; i < lot.w; ++i) {
            const int c = column[static_cast<std::size_t>(i)];
            const double x = 0.5 + i;
            if (c == 0) {
                const double flip = chance(rng, 0.5) ? -1.0 : 1.0;
                e.piece(walls[pick(rng, 3)] + f, x, 0.13, z, rng, 0, flip);
                continue;
            }
            // C is a window somebody bricked up: one here and there, never a whole house of them.
            const bool bricked = c == 3 && (i * 5 + s * 3) % 13 == 0;
            const int w = c == 4 ? 0 : bricked ? 2 : c == 3 ? (i / 2) % 2 : c - 1;
            e.piece(windows[w] + f, x, 0.13, z, rng).lit = roomLight(rng);
            if (c == 4) {
                e.piece(chance(rng, 0.6) ? "SR_Balcony_A" : "SR_Balcony_B", x, 0.0, z + 0.2, rng);
            } else if (chance(rng, 0.3)) {
                e.piece(chance(rng, 0.5) ? "SR_Grille_A" : "SR_Grille_B", x, 0.0, z + 0.9, rng);
            } else if (chance(rng, 0.35)) {
                e.piece(chance(rng, 0.4) ? "SR_Sill_B" : "SR_Sill_A", x, 0.0, z + 0.95, rng);
            } else if (chance(rng, 0.3)) {
                airConditioner(e, x, z + 0.1, rng);
            }
        }
        if (chance(rng, 0.5)) {
            for (int i = 0; i < lot.w; ++i) {
                e.piece("SR_CableRun", 0.5 + i, 0.0, z + 0.05, rng);
            }
        }
    }
    for (int i = 0; i < lot.w; ++i) {
        e.piece("SR_SlabEdge_A", 0.5 + i, 0.05, kGroundStorey + 0.05, rng);
    }
    for (double z = 0.0; z < lot.height() - 0.2; z += 3.0) {
        e.piece("SR_Downpipe", 0.25, 0.0, z, rng, 0, 1, 1, std::min(1.0, (lot.height() - z) / 3.0));
    }
    e.piece("DX_RainHead", 0.25, 0.0, lot.height() - 0.42, rng);
    for (int s = 1; s < lot.storeys; s += 2) {  // iron rods tie every second floor to its wall
        for (double x = 1.5; x < lot.w; x += 4.0) {
            e.piece("DX_TiePlate", x, 0.0, kGroundStorey + kStorey * s - 0.12, rng);
        }
    }
    servicePipes(e, lot, {lot.w * 0.5}, rng);
}

}  // namespace

void composeFacade(const Lot& lot, const Rules& rules, Output& out, std::uint64_t seed) {
    Rng rng(seedFor(seed, lot.id));
    Emit e(out, Frame(lot.x, lot.y, lot.yaw));
    const std::string f = "@" + std::to_string(lot.finish);
    const double h = lot.height();
    if (lot.kind == LotKind::Far) {
        farLot(lot, rules, e, rng);
        return;
    }
    // The shell stands behind the dressed front: loggias are 1.4 m deep, shops 3 m.
    const double front = lot.kind == LotKind::Walkup ? 0.5 : 1.45;  // behind the walk-up's window panes, not in front of them
    e.piece("DX_Shell" + f, lot.w * 0.5, (front + lot.d) * 0.5, kGroundStorey, rng, 0, lot.w, lot.d - front, h - kGroundStorey);
    e.piece("DX_Shell" + f, lot.w * 0.5, (3.1 + lot.d) * 0.5, 0.0, rng, 0, lot.w, lot.d - 3.1, kGroundStorey);
    for (const double x : {0.05, lot.w - 0.05}) {  // party walls closing the front zone, a finger proud of the shell: no two faces in one plane
        e.piece("DX_Shell" + f, x, 1.6, 0.0, rng, 0, 0.12, 3.1, h);
    }
    // The back and the free sides get plain windows, so no wall ever reads as a cardboard box.
    for (int s = 1; s < lot.storeys; ++s) {
        const double z = kGroundStorey + kStorey * (s - 1);
        for (int b = 0; b * 3 + 3 <= lot.w; ++b) {
            if (chance(rng, 0.8)) {
                e.piece(plainWindow(s, b), 1.5 + 3.0 * b, lot.d, z, rng, 180).lit = roomLight(rng);
            }
        }
        for (int side = 0; side < 2; ++side) {
            if ((side == 0 ? lot.joinLeft : lot.joinRight) && s < 4) {
                continue;
            }
            for (double y = 3.2; y < lot.d - 1.5; y += 3.4) {
                if (chance(rng, 0.4)) {
                    e.piece(plainWindow(s, static_cast<int>(y) + side), side == 0 ? 0.0 : lot.w, y, z, rng, side == 0 ? -90 : 90).lit = roomLight(rng);
                } else if (chance(rng, 0.3)) {
                    e.piece(chance(rng, 0.5) ? "SR_AC_A" : "SR_AC_B", side == 0 ? 0.0 : lot.w, y, z + 1.0, rng, side == 0 ? -90 : 90);
                } else if (chance(rng, 0.35)) {
                    hangingPlant(e, side == 0 ? -0.03 : lot.w + 0.03, y, z + 2.6, side == 0 ? -90.0 : 90.0, 2.5 + 2.5 * rng.unit(), rng);
                } else {
                    wallYears(e, side == 0 ? 0.0 : lot.w, y, z, 2.8, 2.6, side == 0 ? -90.0 : 90.0, rng);
                }
            }
        }
    }
    for (int side = 0; side < 2; ++side) {  // soil pipes down the free sides
        if (!(side == 0 ? lot.joinLeft : lot.joinRight)) {
            for (int k = 0; k < 2; ++k) {
                const double y = 2.2 + 4.5 * k + rng.unit();
                for (double z = 0.0; z < h - 0.1; z += 3.0) {
                    e.piece(k == 0 ? "DX_PipeBig" : "DX_PipeV", side == 0 ? -0.16 : lot.w + 0.16, y, z, rng, side == 0 ? -90 : 90, 1, 1, std::min(1.0, (h - z) / 3.0));
                }
            }
        }
    }
    if (lot.kind == LotKind::Walkup) {
        composeWalkup(lot, e, rng);
    } else {
        composeFrame(lot, e, out, rng);
    }
    roof(lot, e, rng);
    // Shop fronts: one trade per 5 to 8 m, handed to ColonySim/ShopFronts for its sign, awning and paint.
    if (lot.kind == LotKind::Office || lot.id.find(".back") != std::string::npos) {
        return;
    }
    const int fronts = std::max(1, lot.w / 6);
    for (int i = 0; i < fronts; ++i) {
        const double width = static_cast<double>(lot.w) / fronts;
        const Vec2 p = e.frame().at(width * i, 0.0);
        out.frontages.push_back({lot.id + ".f" + std::to_string(i), lot.street, "HA", p.x, p.y, 0.0, lot.yaw,
                                 static_cast<float>(width), lot.storeys, lot.order * 10 + i});
    }
}

Output wallSheet(std::uint64_t seed) {
    Output out;
    for (int finish = 0; finish < kFinishes; ++finish) {
        const double y = 60.0 * finish;
        const auto house = [&](const char* id, LotKind kind, double x, double back, double yaw, int w) {
            Lot l;
            l.id = std::string("sheet.") + id;  // the same for every finish, so one mesh fits all eight
            l.kind = kind;
            l.x = x;
            l.y = y + back;
            l.yaw = yaw;
            l.w = w;
            l.d = 12;
            l.storeys = 4;
            l.finish = finish;
            l.joinLeft = l.joinRight = yaw == 0.0;
            composeFacade(l, Rules{}, out, seed);
        };
        house("frame", LotKind::Frame, 0.0, 0.0, 0.0, 24);
        house("market", LotKind::Market, 24.0, 0.0, 0.0, 15);
        house("walkup", LotKind::Walkup, 39.0, 0.0, 0.0, 12);
        house("side", LotKind::Frame, 63.0, 0.0, 90.0, 12);
        house("back", LotKind::Frame, 75.0, 12.0, 180.0, 12);
    }
    return out;
}

}  // namespace colony::district
