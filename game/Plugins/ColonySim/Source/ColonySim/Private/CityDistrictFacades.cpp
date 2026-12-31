// Facade composer: one lot becomes a lived-in building front made of kit pieces (docs/design/city-district-rules.md).
// Local frame: x 0..w along the pavement, y 0 at the building line, -y towards the street.
// SR_* pieces are the shop row kit (1 m), UR_* the urban kit, DX_* the district kit (tools/citygen/district/kit.py).
#include <algorithm>
#include <array>
#include <cmath>
#include <utility>

#include "CityDistrictEmit.h"

namespace colony::district {

namespace {

enum class Bay { Loggia, Balcony, Window, Louvre };

const char* const kRails[] = {"DX_RailBars", "DX_RailMesh", "DX_RailSheet", "DX_RailConcrete"};

struct WallSpot {              // a stretch of bare wall between the windows: where render can come off
    double x, y, z, wide, high, yaw;
};

// One household's taste for the whole front, from its story: the same railing, hoods and shutters from the street to the roof.
struct FrontHouse {
    const Story& story;
    int finish;
    double poor;
    bool empty;                // given up: nobody lives there, nothing burns, some of it is nailed shut
    const char* rail;
    const char* window;
    const char* loggia;
    double coolX;              // where its air conditioners hang under the windows, floor above floor
    double cools;              // how many flats have one
    bool hoods;
    int vents;                 // every so many bays a kitchen, with its vent at one height
    std::vector<WallSpot> spots;

    FrontHouse(const Lot& lot, Rng& rng)
        : story(lot.story), finish(lot.finish), poor(1.0 - static_cast<double>(lot.story.wealth)), empty(lot.story.cause == Cause::Empty), rail(kRails[lot.story.rail % 4]),
          window(chance(rng, 0.5) ? "DX_WindowA3" : "DX_WindowB3"), loggia(chance(rng, 0.5) ? "DX_LoggiaA3" : "DX_LoggiaB3"), coolX(chance(rng, 0.5) ? -0.78 : 0.78),
          cools(empty ? 0.0 : 0.18 + 0.4 * (1.0 - poor)), hoods(chance(rng, 0.35 + 0.4 * poor)), vents(2 + pick(rng, 3)) {}

    float lamp(Rng& rng) const {
        const float light = roomLight(rng);
        return empty ? 0.0f : light;
    }
};

std::string finished(const char* mesh, int finish) { return std::string(mesh) + "@" + std::to_string(finish); }

// Backs and free sides mix three windows; only the lower storeys have grilles. No dice: the same bay always gets the same one.
const char* plainWindow(int storey, int bay) {
    const int k = (storey * 7 + bay * 13 + storey * bay * 3) % 9;
    return k < 2 ? "DX_WindowS1" : k < 5 && storey < 5 ? "DX_WindowS2" : "DX_WindowS";
}

// A free stretch of wall: a kitchen's vent, always at the same height, and a place where render could come off.
// x is the middle of a stretch `wide` metres across, z its foot.
void bareWall(Emit& e, FrontHouse& house, double x, double y, double z, double wide, double high, double yaw, int bay, Rng& rng) {
    if (house.vents > 0 && bay % house.vents == house.vents - 1) {
        const double off = std::max(0.0, wide * 0.5 - 0.3);
        const double along = yaw == 0.0 ? off : 0.0;
        e.piece("DX_WallVent", x + along, y + (yaw == 0.0 ? 0.0 : off), z + high * 0.55, rng, yaw);
    }
    house.spots.push_back({x, y, z, wide, high, yaw});
}

// Only a broken house shows its bricks, and only where something broke it: under the gutter that leaks, low down where they fought,
// or here and there where nobody mends anything any more. Never twice the same patch on one house.
void breakWall(Emit& e, const Lot& lot, const Rules& rules, FrontHouse& house, Rng& rng) {
    const bool raw = std::find(rules.sense.raw.begin(), rules.sense.raw.end(), lot.finish) != rules.sense.raw.end();  // no render on it to come off
    if (raw || house.story.kept != Kept::Damaged || house.spots.empty()) {
        return;
    }
    const double from = house.story.cause == Cause::Leak ? 0.25 : lot.w * (0.2 + 0.6 * rng.unit());
    std::vector<std::pair<double, WallSpot>> by;
    for (const WallSpot& s : house.spots) {
        const double down = house.story.cause == Cause::Leak ? lot.height() - s.z : s.z;  // water comes from above
        by.push_back({std::fabs(s.x - from) + std::fabs(s.y) * 0.5 + 0.35 * down + 1.5 * rng.unit(), s});
    }
    std::sort(by.begin(), by.end(), [](const auto& a, const auto& b) { return a.first < b.first; });
    struct Patch {
        const char* mesh;
        double wide, high;
    };
    const Patch patches[] = {{"DX_BrickPatch0", 1.04, 0.84}, {"DX_BrickPatch1", 0.72, 1.18}, {"DX_BrickPatch2", 1.42, 0.61}};
    const int first = pick(rng, 3);
    const int most = house.story.cause == Cause::Empty ? 2 : 3;
    int made = 0;
    for (const auto& [cost, s] : by) {
        const Patch& p = patches[(first + made) % 3];
        const double size = std::min({0.7 + 0.8 * rng.unit(), (s.high - 0.1) / p.high, (s.wide - 0.3) / p.wide});
        if (made == most) {
            break;
        }
        if (size < 0.55) {
            continue;
        }
        const double off = std::max(0.0, (s.wide - 0.3 - p.wide * size) * 0.5) * (2.0 * rng.unit() - 1.0);
        e.piece(p.mesh, s.x + (s.yaw == 0.0 ? off : 0.0), s.y + (s.yaw == 0.0 ? 0.0 : off), s.z + s.high * 0.5, rng, s.yaw, chance(rng, 0.5) ? size : -size, 1.0, size);
        ++made;
    }
}

// What a household keeps on its rail: washing, plants, itself.
void balconyLife(Emit& e, const FrontHouse& house, double x, double y, double z, Rng& rng, bool market, int floor) {
    if (house.empty) {
        return;
    }
    if (chance(rng, 0.2 + 0.55 * house.poor)) {
        const int n = 1 + pick(rng, 3);
        for (int i = 0; i < n; ++i) {
            Instance& c = e.piece("DX_Cloth" + std::to_string(pick(rng, 8)), x - 1.0 + i * 0.75 + 0.2 * rng.unit(),
                                  y - 0.06, z + 1.08, rng, 180.0 * pick(rng, 2));
            c.style = static_cast<float>(pick(rng, 10));
        }
    }
    if (chance(rng, 0.6 - 0.35 * house.poor)) {
        hangingPlant(e, x - 0.6 + 1.2 * rng.unit(), y - 0.03, z + 1.0, 0.0, 0.9 + 1.6 * rng.unit(), rng);
    }
    if (chance(rng, 0.65 - 0.4 * house.poor)) {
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
        e.piece(units[k], x, -0.23, z + 0.02, rng);  // it has no arms of its own: tidyDistrict puts a bracket under it where it ends up
    } else {
        e.piece(units[k], x, 0.0, z, rng);
    }
}

void frameCell(Emit& e, FrontHouse& house, Bay bay, double x, double z, int column, int floor, bool market, bool shallow, Rng& rng) {
    const int finish = house.finish;
    const auto lit = [&] { return house.lamp(rng); };
    const double mood = rng.unit();
    // Somebody closed a bay in to have one more room, with what the street had: a wall of parts, always with a window or louvres in it.
    if (mood < (house.empty ? 0.35 : 0.13 * house.poor * house.poor)) {
        const int rough[] = {1, 3, 2, 1};
        const int neat[] = {0, 4, 2, 3};
        const int kind = house.empty || chance(rng, house.poor) ? rough[pick(rng, 4)] : neat[pick(rng, 4)];
        Instance& closed = e.piece("DX_Infill" + std::to_string(kind) + "@" + std::to_string(kind == 2 ? 1 : finish), x, 0.0, z, rng);
        closed.style = static_cast<float>(house.story.paint);
        closed.lit = lit();
        if (kind == 2 && chance(rng, 1.2 * house.cools)) {  // only brick carries a cooler
            airConditioner(e, x + 1.0, z + 0.75, rng);
        }
        return;
    }
    switch (bay) {
        case Bay::Loggia: {
            Instance& l = e.piece(finished(house.loggia, finish), x, 0.0, z, rng);
            l.lit = lit();
            if (l.lit > 0.0f && market && floor < 6) {
                e.light("room", x + 0.3, 0.8, z + 2.2, 2500, 9.0 * l.lit);
            }
            if (floor < 4 && mood > 1.0 - 0.3 * house.poor) {  // against thieves, so low down
                e.piece("DX_Cage3", x, -0.02, z, rng);
            } else {
                railRun(e, x - 1.5, 3.0, 0.02, z, house.rail, rng);
            }
            balconyLife(e, house, x, 0.0, z, rng, market, floor);
            break;
        }
        case Bay::Balcony: {
            Instance& b = e.piece(finished("DX_DoorWall3", finish), x, 0.0, z, rng);
            b.lit = lit();
            if (b.lit > 0.0f && market && floor < 6) {
                e.light("room", x + 0.05, -0.35, z + 2.1, 2500, 9.0 * b.lit);
            }
            const double out = shallow ? 0.8 : 1.15;
            e.piece("DX_BalconySlab3", x, 0.0, z, rng, 0, 1.0, out / 1.15);
            railRun(e, x - 1.5, 3.0, -out + 0.05, z, house.rail, rng);
            e.piece("DX_RailSide", x - 1.46, 0.0, z, 0, 1.0, out / 1.15);
            e.piece("DX_RailSide", x + 1.46, 0.0, z, 0, 1.0, out / 1.15);
            balconyLife(e, house, x, -out + 0.05, z, rng, market, floor);
            if (house.hoods && !house.empty) {
                e.piece("DX_Hood3", x, 0.0, z + 2.55, rng, 0, 0.78, out).style = static_cast<float>(house.story.paint);
            }
            break;
        }
        case Bay::Window: {
            Instance& w = e.piece(finished(house.window, finish), x, 0.0, z, rng);
            w.lit = lit();
            if (chance(rng, house.cools)) {
                airConditioner(e, x + house.coolX, z + 0.02, rng);
            } else {
                bareWall(e, house, x, 0.0, z, 2.6, 0.85, 0.0, column, rng);
            }
            if (floor < 3 && chance(rng, 0.15 + 0.5 * house.poor)) {
                e.piece("DX_Grille3", x, 0.0, z + 0.9, rng);
            }
            if (house.hoods) {
                e.piece("DX_Hood3", x, 0.0, z + 2.45, rng, 0, 0.78, 0.7).style = static_cast<float>(house.story.paint);
            }
            if (!house.empty && chance(rng, 0.4 * house.poor)) {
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
            break;
    }
}

void groundFloor(const Lot& lot, FrontHouse& house, Emit& e, Rng& rng, double x0, int bays, bool market) {
    const std::string f = std::to_string(lot.finish);
    const int door = lot.story.enclosed ? -1 : lot.story.rhythm % 4 == 0 ? 0 : lot.story.rhythm % 4 == 1 ? bays / 2 : lot.story.rhythm % 4 == 2 ? bays - 1 : pick(rng, bays);
    int before = -1;
    for (int b = 0; b < bays; ++b) {
        const double x = x0 + 1.5 + 3.0 * b;
        if ((lot.kind == LotKind::Office || lot.story.enclosed) && b != door) {  // no street, no shop
            const char* const closed[] = {"DX_WindowB3@", "DX_Louvre3@", "DX_WindowA3@"};
            const int k = pick(rng, 3);
            e.piece(closed[k] + f, x, 0.0, 0.0, rng, 0, 1.0, 1.0, kGroundStorey / 3.0).lit = house.lamp(rng);
            if (k != 1) {
                e.piece("DX_Grille3", x, 0.0, 1.05, rng, 0, 1.0, 1.0, 1.15);
            }
            continue;
        }
        if (b == door) {
            e.piece("DX_Entry3@" + f, x, 0.0, 0.0, rng).lit = house.empty ? 0.0f : 0.8f;
            e.piece("SR_MeterBank", x + 1.05, 0.0, 0.8, rng);
            continue;
        }
        const double roll = rng.unit();
        if (!house.empty && roll < (market ? 0.62 : 0.58)) {
            int trade = pick(rng, 4);
            trade = trade == before ? (trade + 1 + pick(rng, 3)) % 4 : trade;
            before = trade;
            Instance& s = e.piece("DX_ShopOpen" + std::to_string(trade) + "@" + f, x, 0.0, 0.0, rng);
            s.lit = 0.6f + 0.4f * rng.unit();
            e.light("tube", x, 1.2, 2.6, chance(rng, 0.35) ? 5200 : 2900, 26);
        } else {
            e.piece("DX_Shutter3@" + f, x, 0.0, 0.0, rng, 0, 1.0, 1.0, 1.0).style = static_cast<float>(house.story.paint);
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
            const double px = x + 0.18 * r - 0.12;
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
    // One thing beside the other, each with room to walk round it.
    std::vector<std::array<double, 4>> taken;
    const auto place = [&](double hx, double hy, double x0, double x1, double y0, double y1, double& x, double& y) {
        for (int again = 0; again < 8 && x1 - x0 > 2.0 * hx && y1 - y0 > 2.0 * hy; ++again) {
            x = x0 + hx + rng.unit() * (x1 - x0 - 2.0 * hx);
            y = y0 + hy + rng.unit() * (y1 - y0 - 2.0 * hy);
            if (std::none_of(taken.begin(), taken.end(), [&](const std::array<double, 4>& q) { return std::fabs(q[0] - x) < q[2] + hx + 0.25 && std::fabs(q[1] - y) < q[3] + hy + 0.25; })) {
                taken.push_back({x, y, hx, hy});
                return true;
            }
        }
        return false;
    };
    const double poor = 1.0 - static_cast<double>(lot.story.wealth);
    const bool empty = lot.story.cause == Cause::Empty;
    double px = 0.0;
    double py = 0.0;
    const bool deep = chance(rng, 0.5);
    if (place(deep ? 1.2 : 1.7, deep ? 1.7 : 1.2, 0.4, w - 0.4, 1.4, d - 0.4, px, py)) {  // the stairs come up here
        e.piece("SR_RoofHut" + f, px, py, z, rng, (deep ? 0.0 : 90.0) + 180.0 * pick(rng, 2));
    }
    if (chance(rng, 0.05 + 0.6 * poor) && w > 7) {  // the rooftop room nobody asked permission for
        const double sw = std::min(3.0 + pick(rng, 3), w - 1.2);
        if (place(sw * 0.5625, 1.95, 0.3, w - 0.3, 1.2, d - 0.4, px, py)) {
            Instance& s = e.piece("DX_Shack", px, py, z, rng, 0, sw / 4.0, 1.0, 0.9 + 0.2 * rng.unit());
            s.style = static_cast<float>(lot.story.paint);
            s.lit = empty ? 0.0f : roomLight(rng);
        }
    }
    const int tanks = std::clamp(lot.w * lot.storeys / 45 + pick(rng, 2), 1, 3);  // as many as there are people to drink from them
    for (int i = 0; i < tanks && place(1.1, 1.1, 0.3, w - 0.3, 0.45 * d, d - 0.3, px, py); ++i) {
        const double size = 0.8 + 0.15 * rng.unit();
        e.piece("SR_WaterTank", px, py, z, rng, 90.0 * pick(rng, 4), size, size, 0.85 + 0.25 * rng.unit());
    }
    for (int i = 0; i < 2; ++i) {
        if (chance(rng, 0.6) && place(0.85, 0.85, 0.3, w - 0.3, 0.5, 0.6 * d, px, py)) {
            e.piece("SR_Aerial", px, py, z, rng, 90.0 * pick(rng, 4));
        }
    }
    // The roof edge is the building's garden: shrubs behind the parapet, long curtains over it (concept A2).
    const bool lush = chance(rng, 0.55);
    for (px = 0.5 + 1.5 * rng.unit(); px < w - 0.3; px += (lush ? 0.9 : 2.6) + 1.8 * rng.unit()) {
        const char* const shrubs[] = {"SM_ShrubRoundleaf_grown_0", "SM_ShrubRoundleaf_grown_1", "SM_SwordFern_grown_0", "SM_Bougainvillea_grown_0", "SM_Banana_grown_0"};
        if (chance(rng, 0.62)) {
            hangingPlant(e, px, -0.06, z + 0.95, 0.0, chance(rng, 0.35) ? 3.5 + 4.0 * rng.unit() : 1.2 + 2.0 * rng.unit(), rng);
        }
        if (chance(rng, 0.7)) {
            const double size = 0.55 + 0.5 * rng.unit();
            const int kind = chance(rng, 0.86) ? pick(rng, 3) : 3 + pick(rng, 2);
            e.piece(shrubs[kind], px, 0.75, z, rng, 360.0 * rng.unit(), size, size, size);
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
    if (!empty && chance(rng, 0.25 + 0.6 * poor) && place(w * 0.5 - 0.7, 0.3, 0.3, w - 0.3, 0.3 * d, 0.7 * d, px, py)) {
        e.cable(0.6, py, z + 2.3, w - 0.6, py, z + 2.3, 0.12, 0.008);
        for (px = 1.0; px < w - 1.6; px += 0.8 + 0.7 * rng.unit()) {
            e.piece("DX_Cloth" + std::to_string(pick(rng, 8)), px, py, z + 2.25, rng).style = static_cast<float>(pick(rng, 10));
        }
        for (const double at : {0.6, w - 0.6}) {
            e.piece("DX_PipeV", at, py, z, rng, 0, 0.5, 0.5, 0.78);
        }
    }
    if (!empty && chance(rng, 0.45) && place(w * 0.3, 0.5, 0.4, w - 0.4, 0.6 * d, d - 0.3, px, py)) {
        const double from = px - w * 0.3 + 0.4;
        for (double at = from; at < px + w * 0.3 - 0.3; at += 0.75) {
            const char* const pots[] = {"potted_plant_01", "potted_plant_02", "potted_plant_04", "fern_02", "calathea_orbifolia_01"};
            const double size = 0.9 + 0.3 * rng.unit();
            e.piece(pots[pick(rng, 5)], at, py + 0.3 * (rng.unit() - 0.5), z, rng, 360.0 * rng.unit(), size, size, size);
        }
    }
    if (!empty && chance(rng, 0.5) && place(0.95, 0.6, 0.4, w - 0.4, 1.2, d - 0.4, px, py)) {
        e.piece("plastic_monobloc_chair_01", px - 0.45, py - 0.12, z, rng, 360.0 * rng.unit());
        e.piece("plastic_monobloc_chair_01", px + 0.45, py + 0.15, z, rng, 360.0 * rng.unit());
        e.piece("DX_Bulb", px, py, z + 2.3, rng);
        e.light("bulb", px, py, z + 2.0, 2500, 25);
    }
}

void composeFrame(const Lot& lot, FrontHouse& house, Emit& e, Rng& rng) {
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
    // One kind of bay makes the front; the other stands where the row wants a beat, and a tall house has its services in one column.
    const auto bayOf = [](const std::vector<std::string>& kinds, Bay usual) {
        return kinds.empty() ? usual : kinds.front() == "loggia" ? Bay::Loggia : kinds.front() == "balcony" ? Bay::Balcony : Bay::Window;
    };
    std::vector<Bay> pattern(static_cast<std::size_t>(bays), bayOf(lot.story.mains, Bay::Window));
    const Bay other = bayOf(lot.story.accents, Bay::Balcony);
    const int beat = lot.story.rhythm % 4;
    for (int b = 0; b < bays && bays > 2; ++b) {
        if (beat == 0 ? b == 0 || b + 1 == bays : beat == 1 ? b == bays / 2 : beat == 2 ? b % 3 == 1 : b + 1 == bays) {
            pattern[static_cast<std::size_t>(b)] = other;
        }
    }
    if (bays > 3 && !market && chance(rng, 0.45)) {
        pattern[static_cast<std::size_t>(beat == 0 ? bays / 2 : 0)] = Bay::Louvre;  // stairs or machines
    }
    const bool shallow = chance(rng, 0.3);
    const bool gallery = market && chance(rng, 0.45);  // an unbroken access balcony on the first floor
    groundFloor(lot, house, e, rng, margin, bays, market);
    for (int s = 1; s < lot.storeys; ++s) {
        const double z = kGroundStorey + kStorey * (s - 1);
        for (int b = 0; b < bays; ++b) {
            Bay bay = gallery && s == 1 ? Bay::Balcony : pattern[static_cast<std::size_t>(b)];
            if (chance(rng, 0.04)) {  // one flat had it changed
                bay = other;
            }
            frameCell(e, house, bay, margin + 1.5 + 3.0 * b, z, b, s, market, shallow, rng);
        }
    }
    servicePipes(e, lot, lines, rng);
}

void composeWalkup(const Lot& lot, FrontHouse& house, Emit& e, Rng& rng) {
    const std::string f = "@" + std::to_string(lot.finish);
    std::vector<int> column;  // 0 wall, 1..3 window kinds, 4 balcony
    const int kind = 1 + pick(rng, 3);
    for (int i = 0; i < lot.w; ++i) {
        const bool edge = i == 0 || i == lot.w - 1;
        column.push_back(edge ? 0 : (i % 2 == 1) ? (i % 6 == 3 && lot.story.rhythm % 2 == 0 ? 4 : kind) : 0);
    }
    const int bays = std::max(1, lot.w / 3);
    const double margin = (lot.w - 3.0 * bays) * 0.5;
    groundFloor(lot, house, e, rng, margin, bays, false);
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
            e.piece(windows[w] + f, x, 0.13, z, rng).lit = house.lamp(rng);
            if (c == 4) {
                e.piece(lot.story.rail % 2 == 0 ? "SR_Balcony_A" : "SR_Balcony_B", x, 0.0, z + 0.2, rng);
            } else if (s < 3 && chance(rng, 0.2 + 0.4 * house.poor)) {  // where one could climb in
                e.piece(lot.story.rail / 2 == 0 ? "SR_Grille_A" : "SR_Grille_B", x, 0.0, z + 0.9, rng);
            } else if (!house.empty && chance(rng, 0.45)) {
                e.piece(chance(rng, 0.4) ? "SR_Sill_B" : "SR_Sill_A", x, 0.0, z + 0.95, rng);
            } else if (chance(rng, house.cools)) {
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
    for (int s = 1; s < lot.storeys && lot.story.age > 0.55f; s += 2) {  // an old one's iron rods tie every second floor to its wall
        for (double x = 2.5; x < lot.w - 0.4; x += 4.0) {  // between two windows
            e.piece("DX_TiePlate", x, 0.0, kGroundStorey + kStorey * s - 0.12, rng);
        }
    }
    servicePipes(e, lot, {0.62 + 2.0 * (lot.w / 4)}, rng);  // between two columns of windows
}

// One bay of a free side, what it is from the ground to the roof: a room's windows, the stairs behind louvres, bathrooms, or a wall
// for machines and vents. The row says which, so a floor plan can be read from the outside.
void sideRow(Emit& e, const Lot& lot, FrontHouse& house, double wall, double y, double z, double yaw, int storey, int row, bool street, Rng& rng) {
    const double out = yaw < 0.0 ? -1.0 : 1.0;  // away from the house
    const std::string window = storey == 0 ? "DX_WindowS2" : plainWindow(storey, static_cast<int>(y) + (yaw < 0.0 ? 0 : 1));
    if (street) {  // a second front: a window in every bay, some with a hood
        e.piece(window, wall, y, z, rng, yaw).lit = house.lamp(rng);
        if (house.hoods && storey > 0) {
            e.piece("DX_Hood3", wall, y, z + 2.45, rng, yaw, 0.5, 0.6).style = static_cast<float>(house.story.paint);
        }
        if (chance(rng, 0.5 * house.cools)) {
            e.piece("SR_AC_A", wall, y + 1.35, z + 0.1, rng, yaw);
        }
        return;
    }
    const int blind = (row + lot.story.rhythm) % 3;
    if (blind != 0) {
        if (chance(rng, 0.9) || (storey + row) % 2 == 0) {
            e.piece(window, wall, y, z, rng, yaw).lit = house.lamp(rng);
        } else {
            bareWall(e, house, wall, y, z, 2.0, 2.6, yaw, row, rng);
        }
        return;
    }
    switch ((row / 3 + lot.story.rhythm / 3 + (yaw < 0.0 ? 0 : 1)) % 3) {
        case 0:  // the stairs: louvres on every landing
            if (storey > 0) {
                e.piece(finished("DX_Louvre3", lot.finish), wall + 0.17 * out, y, z, rng, yaw, 0.55, 1.0, 1.0);
            }
            break;
        case 1:  // bathrooms
            e.piece("DX_WindowS", wall, y - 0.55, z + 0.75, rng, yaw, 0.5, 1.0, 0.55).lit = house.lamp(rng);
            e.piece("DX_WallVent", wall, y + 0.35, z + 1.95, rng, yaw);
            break;
        default:  // kitchens: their coolers and vents
            if (storey > 0 && chance(rng, 0.35 + 0.5 * house.cools)) {
                e.piece("SR_AC_A", wall, y, z + 1.0, rng, yaw);
            } else if (chance(rng, 0.12)) {
                hangingPlant(e, wall + 0.03 * out, y, z + 2.6, yaw, 2.5 + 2.5 * rng.unit(), rng);
            }
            e.piece("DX_WallVent", wall, y + 0.95, z + 2.1, rng, yaw);
            break;
    }
    house.spots.push_back({wall, y, z, 2.0, 2.6, yaw});
}

}  // namespace

void composeFacade(const Lot& lot, const Rules& rules, Output& out, std::uint64_t seed) {
    Rng rng(seedFor(seed, lot.id));
    Emit e(out, Frame(lot.x, lot.y, lot.yaw));
    e.belongs(lot.story);
    const std::string f = "@" + std::to_string(lot.finish);
    const double h = lot.height();
    if (lot.kind == LotKind::Far) {
        farLot(lot, rules, e, rng);
        return;
    }
    FrontHouse house(lot, rng);
    // The shell stands behind the dressed front: loggias are 1.4 m deep, shops 3 m.
    const double front = lot.kind == LotKind::Walkup ? 0.5 : 1.45;  // behind the walk-up's window panes, not in front of them
    e.piece("DX_Shell" + f, lot.w * 0.5, (front + lot.d) * 0.5, kGroundStorey, rng, 0, lot.w, lot.d - front, h - kGroundStorey);
    e.piece("DX_Shell" + f, lot.w * 0.5, (3.1 + lot.d) * 0.5, 0.0, rng, 0, lot.w, lot.d - 3.1, kGroundStorey);
    for (const double x : {0.05, lot.w - 0.05}) {  // party walls closing the front zone, a finger proud of the shell: no two faces in one plane
        e.piece("DX_Shell" + f, x, 1.6, 0.0, rng, 0, 0.12, 3.1, h);
    }
    // The back and the free sides: plain windows floor over floor, and no stretch of wall without a purpose (`sideRow`).
    const bool banded = lot.kind != LotKind::Walkup;  // the slabs of a concrete frame show all round
    std::vector<bool> blank(static_cast<std::size_t>(lot.w / 3) + 2, false);
    for (int s = 0; s < lot.storeys; ++s) {
        const double z = s == 0 ? 0.35 : kGroundStorey + kStorey * (s - 1);
        for (int b = 0; b * 3 + 3 <= lot.w; ++b) {
            const bool last = (b > 0 && blank[static_cast<std::size_t>(b)]) || blank[static_cast<std::size_t>(b) + 1];  // never two blanks beside or above each other
            blank[static_cast<std::size_t>(b) + 1] = !last && !chance(rng, s == 0 ? 0.6 : 0.85);
            if (!blank[static_cast<std::size_t>(b) + 1]) {
                e.piece(s == 0 ? "DX_WindowS2" : plainWindow(s, b), 1.5 + 3.0 * b, lot.d, z, rng, 180).lit = house.lamp(rng);
            } else {
                bareWall(e, house, 1.5 + 3.0 * b, lot.d, z, 2.0, 2.6, 180.0, b, rng);
            }
        }
        if (banded && s > 0) {
            e.piece("DX_Beam", lot.w * 0.5, lot.d, z, rng, 180, lot.w, 1.0, 1.0);
        }
        for (int side = 0; side < 2; ++side) {
            if ((side == 0 ? lot.joinLeft : lot.joinRight) && s < (side == 0 ? lot.coverLeft : lot.coverRight)) {
                continue;  // the house next door stands before it
            }
            const double wall = side == 0 ? 0.0 : lot.w;
            const double yaw = side == 0 ? -90.0 : 90.0;
            const bool street = side == 0 ? lot.streetLeft : lot.streetRight;
            if (s > 0 && (banded || street)) {
                e.piece("DX_Beam", wall, lot.d * 0.5, z, rng, yaw, lot.d, 1.0, 1.0);
            }
            if (s == 1 && !street && lot.story.rhythm % 2 == 0) {
                for (double y = 2.0; y < lot.d - 0.6; y += 1.0) {  // the wires come in at the first floor
                    e.piece("SR_CableRun", wall, y, z + 0.4, rng, yaw);
                }
            }
            int row = side;
            for (double y = 3.2; y < lot.d - 1.5; y += 3.4, ++row) {
                sideRow(e, lot, house, wall, y, z, yaw, s, row, street, rng);
            }
        }
    }
    for (int side = 0; side < 2; ++side) {  // soil pipes down the free sides
        if (!(side == 0 ? lot.joinLeft : lot.joinRight)) {
            for (int k = 0; k < ((side == 0 ? lot.streetLeft : lot.streetRight) ? 1 : 2); ++k) {
                const double y = 4.8 + 3.4 * k + 0.2 * rng.unit();  // between two rows of windows
                for (double z = 0.0; z < h - 0.1; z += 3.0) {
                    e.piece(k == 0 ? "DX_PipeBig" : "DX_PipeV", side == 0 ? -0.16 : lot.w + 0.16, y, z, rng, side == 0 ? -90 : 90, 1, 1, std::min(1.0, (h - z) / 3.0));
                }
            }
        }
    }
    if (lot.kind == LotKind::Walkup) {
        composeWalkup(lot, house, e, rng);
    } else {
        composeFrame(lot, house, e, rng);
    }
    breakWall(e, lot, rules, house, rng);
    roof(lot, e, rng);
    // Shop fronts: one trade per 5 to 8 m, handed to ColonySim/ShopFronts for its sign, awning and paint.
    if (lot.kind == LotKind::Office || lot.story.enclosed || house.empty || lot.id.find(".back") != std::string::npos) {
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
            l.coverLeft = l.coverRight = l.joinLeft ? l.storeys : 0;
            const char* const bays[] = {"window", "loggia", "balcony"};
            l.story.mains = {bays[finish % 3]};
            l.story.accents = {bays[(finish + 1 + finish / 3) % 3]};
            l.story.rhythm = finish;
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
