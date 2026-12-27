#include "ColonySim/TempleGen.h"

#include "ColonySim/Random.h"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <deque>
#include <map>
#include <set>
#include <utility>
#include <vector>

namespace colony {

namespace {

using TempleJson = nlohmann::json;

constexpr double kTemplePi = 3.14159265358979323846;
constexpr double kTempleBay = 6.0;       // the great order: one bay of wall, one step from column to column
constexpr double kTempleOrder = 15.0;    // how high its columns are, with base and capital
constexpr double kTempleBeam = 2.6;      // the beam on them
constexpr double kTempleRound = 23.0;    // the round hall's radius; the Pantheon's is 21.7
constexpr double kTempleSmall = 4.0;     // one bay of the lesser rooms
constexpr double kTempleTomb = -7.0;     // how deep the tombs lie
constexpr double kTemplePit = -10.0;     // the last guardian's hall
constexpr double kTempleWhite = -12.0;   // the white room
constexpr double kTempleWhiteRound = 13.0;

double templeRounded(double v) { return std::round(v * 1000.0) / 1000.0; }

enum TempleSide { kTempleSouth, kTempleEast, kTempleNorth, kTempleWest };

struct TempleDoorway {
    TempleSide side;
    double at;     // the coordinate along that side
    double width;  // clear
};

struct TempleRoom {
    std::string name;
    std::string role;
    char style = 'M';  // T: the great order, M: lesser rooms, C: the tombs
    double x0 = 0, y0 = 0, x1 = 0, y1 = 0, z = 0;
    int depth = 0;
    int tier = 0;
    std::vector<TempleDoorway> doors;
    TempleJson posts = TempleJson::array();
    TempleJson loot = TempleJson::array();

    double midX() const { return (x0 + x1) * 0.5; }
    double midY() const { return (y0 + y1) * 0.5; }
};

// Draws one temple. Everything is laid out with the tombs on the east; `flip` turns the finished plan over to the other side.
class TempleDrawing {
public:
    explicit TempleDrawing(uint64_t seed) : rng_(splitMix64(seed ^ 0x74656D706C65ULL)) {}

    TempleJson draw();

private:
    Rng rng_;
    bool flip_ = false;
    std::vector<TempleRoom> rooms_;
    TempleJson floors_ = TempleJson::array();
    TempleJson heights_ = TempleJson::array();
    TempleJson solids_ = TempleJson::array();
    TempleJson rounds_ = TempleJson::array();
    TempleJson walls_ = TempleJson::array();
    TempleJson pieces_ = TempleJson::array();
    TempleJson lamps_ = TempleJson::array();
    TempleJson gates_ = TempleJson::array();
    TempleJson uses_ = TempleJson::array();
    TempleJson traps_ = TempleJson::array();
    TempleJson clues_ = TempleJson::array();
    std::array<double, 2> arrival_{};

    int pick(int count) { return static_cast<int>(rng_.below(static_cast<uint32_t>(count))); }
    double some(double lo, double hi) { return lo + (hi - lo) * static_cast<double>(rng_.unit()); }
    bool chance(double p) { return static_cast<double>(rng_.unit()) < p; }

    double mx(double x) const { return flip_ ? static_cast<double>(kTempleMapSize) - x : x; }
    // Facing: 0 looks south (its front to -y), 90 east, 180 north, 270 west.
    double myaw(double yaw) const { return flip_ ? -yaw : yaw; }

    // `kind`: "" always drawn; "over" hidden with the ceilings when one looks from above; "small" only close by.
    void piece(const std::string& model, double x, double y, double z, double yaw, const char* kind = "", double sx = 1.0, double sy = 1.0, double sz = 1.0) {
        const double a = myaw(yaw) * kTemplePi / 180.0;
        const double c = std::cos(a);
        const double s = std::sin(a);
        TempleJson row;
        row["model"] = model;
        TempleJson at = TempleJson::array();
        for (const double v : {c * sx, -s * sy, 0.0, mx(x), s * sx, c * sy, 0.0, y, 0.0, 0.0, sz, z}) {
            at.push_back(templeRounded(v));
        }
        row["at"] = std::move(at);
        if (kind[0] != '\0') {
            row["kind"] = kind;
        }
        pieces_.push_back(std::move(row));
    }
    void box(double x0, double y0, double x1, double y1, double top) {
        solids_.push_back({templeRounded(std::min(mx(x0), mx(x1))), templeRounded(y0), templeRounded(std::max(mx(x0), mx(x1))), templeRounded(y1), templeRounded(top)});
    }
    void round(double x, double y, double r, double top) { rounds_.push_back({templeRounded(mx(x)), templeRounded(y), templeRounded(r), templeRounded(top)}); }
    void floor(double x0, double y0, double x1, double y1) {
        floors_.push_back({std::min(mx(x0), mx(x1)), y0, std::max(mx(x0), mx(x1)), y1});
    }
    // Level or sloping ground: `alongX` from (x0) za to (x1) zb, else from y0 to y1.
    void height(double x0, double y0, double x1, double y1, double za, double zb, bool alongX) {
        if (flip_ && alongX) {
            std::swap(za, zb);
        }
        heights_.push_back({std::min(mx(x0), mx(x1)), y0, std::max(mx(x0), mx(x1)), y1, za, zb, alongX ? 1 : 0});
    }
    // `kind`: fire (a bowl or torch that burns), candle, sky (the shaft under the eye), white (the white room's own light).
    void lamp(const char* kind, double x, double y, double z, double watts, double reach) {
        TempleJson row;
        row["kind"] = kind;
        row["at"] = {templeRounded(mx(x)), templeRounded(y), templeRounded(z)};
        row["watts"] = watts;
        row["reach"] = reach;
        lamps_.push_back(std::move(row));
    }
    TempleJson spot(double x, double y) const { return TempleJson::array({templeRounded(mx(x)), templeRounded(y)}); }
    void post(TempleRoom& room, double x, double y) { room.posts.push_back(spot(x, y)); }
    void loot(TempleRoom& room, const char* table, double x, double y) { room.loot.push_back({{"table", table}, {"at", spot(x, y)}}); }
    void clue(double x, double y) { clues_.push_back(spot(x, y)); }

    void use(const std::string& id, const std::string& thing, double x, double y, const char* face) {
        std::string f = face;
        if (flip_ && (f == "East" || f == "West")) {
            f = f == "East" ? "West" : "East";
        }
        // Its lowest cell: on a mirrored plan that is its other end. How wide it is across the map, as its def has it.
        const double front = thing == "GreatDoorInside" ? 4.0 : thing == "WhiteLatch" ? 1.0 : 2.0;
        const double wide = f == "East" || f == "West" ? 1.0 : front;
        uses_.push_back({{"id", id}, {"thing", thing}, {"cell", {templeRounded(flip_ ? mx(x) - wide : x), templeRounded(y)}}, {"face", f}});
    }
    void gate(const std::string& id, const std::string& thing, double x, double y, bool alongX, double width, double z, std::vector<std::string> keys, bool boss, const char* face) {
        TempleJson row;
        row["id"] = id;
        row["thing"] = thing;
        row["at"] = spot(x, y);
        row["along"] = alongX ? "x" : "y";
        row["width"] = width;
        row["z"] = z;
        row["keys"] = keys;
        row["guardian"] = boss;
        const std::string f = face;  // the side one comes from
        row["face"] = !flip_ ? f : f == "East" ? "West" : f == "West" ? "East" : f;
        gates_.push_back(std::move(row));
    }

    TempleRoom& room(const std::string& name, const std::string& role, char style, double x0, double y0, double x1, double y1, double z, int depth, int tier) {
        TempleRoom r;
        r.name = name;
        r.role = role;
        r.style = style;
        r.x0 = x0;
        r.y0 = y0;
        r.x1 = x1;
        r.y1 = y1;
        r.z = z;
        r.depth = depth;
        r.tier = tier;
        rooms_.push_back(std::move(r));
        floor(x0, y0, x1, y1);
        if (z != 0.0) {
            height(x0 - 1, y0 - 1, x1 + 1, y1 + 1, z, z, true);
        }
        return rooms_.back();
    }
    void doorway(size_t of, TempleSide side, double at, double width) { rooms_[of].doors.push_back(TempleDoorway{side, at, width}); }

    // The lined way through the rock between two rooms, a metre of lining at a time.
    void passage(double x0, double y0, double x1, double y1, bool alongX, double za, double zb, const char* style) {
        floor(x0, y0, x1, y1);
        height(x0, y0 - (alongX ? 1 : 0), x1, y1 + (alongX ? 1 : 0), za, zb, alongX);
        const double width = alongX ? y1 - y0 : x1 - x0;
        const int steps = static_cast<int>(std::lround(alongX ? x1 - x0 : y1 - y0));
        for (int i = 0; i < steps; ++i) {
            const double t = (i + 0.5) / steps;
            const double z = za + (zb - za) * t;
            std::string name = std::string(style) + std::to_string(static_cast<int>(std::lround(width)));
            if (style != std::string("GT_Way") && style != std::string("GT_WhiteWay")) {  // rough ways: three of each, either way round
                static const char* const kStates[] = {"", "_B", "_C"};
                name += kStates[pick(3)];
            }
            const double turn = chance(0.5) ? 180.0 : 0.0;
            if (alongX) {
                piece(name, x0 + i + 0.5, (y0 + y1) * 0.5, z, 90 + turn);
            } else {
                piece(name, (x0 + x1) * 0.5, y0 + i + 0.5, z, turn);
            }
        }
    }

    void skin(const TempleRoom& r);
    void statue(double x, double y, double z, double yaw, double size = 1.0);
    void bowl(double x, double y, double z, double size = 1.0);
    void rubble(const TempleRoom& r, int count);
    void porch(double a, double y0, double y1);
    void nave(TempleRoom& r, double a, int bays);
    void roundHall(TempleRoom& r, double a, double cy);
    void lesser(TempleRoom& r);
    void tomb(TempleRoom& r, bool seal);
    void guardianHall(TempleRoom& r);
    void whiteRoom(TempleRoom& r);
    bool clearOf(const TempleRoom& r, double x, double y, double by) const;
};

// Walls bay by bay along a room's four sides, looking inwards, with the right piece at every doorway.
void TempleDrawing::skin(const TempleRoom& r) {
    const double bay = r.style == 'T' ? kTempleBay : kTempleSmall;
    const std::string kit = r.style == 'T' ? "GT_WallT_" : r.style == 'M' ? "GT_WallM_" : "GT_WallC_";
    for (int s = 0; s < 4; ++s) {
        const bool alongX = s == kTempleSouth || s == kTempleNorth;
        const double from = alongX ? r.x0 : r.y0;
        const double to = alongX ? r.x1 : r.y1;
        const int bays = static_cast<int>(std::lround((to - from) / bay));
        for (int i = 0; i < bays; ++i) {
            const double at = from + (i + 0.5) * bay;
            std::string look;
            for (const TempleDoorway& d : r.doors) {
                if (d.side == s && d.width > 5.0 && std::abs(d.at - at) < bay) {  // the great arch takes two bays
                    look = at < d.at ? "Gate" : "None";
                } else if (d.side == s && d.width < 5.0 && std::abs(d.at - at) < bay * 0.5) {
                    look = "Door";
                }
            }
            if (look.empty()) {
                if (r.style == 'T') {
                    look = (i + s) % 3 == 1 ? "Niche" : "Plain";
                } else if (r.style == 'M') {
                    look = r.role == "scrolls" ? "Shelf" : i % 2 == 0 ? "Plain" : "Niche";
                } else {
                    static const char* const kStates[] = {"Loculi", "Loculi_B", "Loculi_C"};
                    look = r.role == "loculi" || chance(0.4) ? kStates[pick(3)] : "Plain";
                }
            }
            if (look == "None") {
                continue;
            }
            const double x = alongX ? at + (look == "Gate" ? bay * 0.5 : 0.0) : s == kTempleEast ? r.x1 : r.x0;
            const double y = alongX ? (s == kTempleNorth ? r.y1 : r.y0) : at;
            // The south wall looks north into the room, and so on round.
            const double yaw = s == kTempleSouth ? 180.0 : s == kTempleEast ? 270.0 : s == kTempleNorth ? 0.0 : 90.0;
            piece(kit + look, x, y, r.z, yaw);
            if (r.style == 'T' && look == "Niche" && chance(0.75)) {
                const double in = -0.35;  // in the niche, clear of the floor one walks on
                const double nx = alongX ? 0.0 : (s == kTempleEast ? -in : in);
                const double ny = alongX ? (s == kTempleNorth ? -in : in) : 0.0;
                statue(x + nx, y + ny, r.z + 1.5, yaw, 0.8);
            }
        }
    }
}

void TempleDrawing::statue(double x, double y, double z, double yaw, double size) {
    static const char* const kLooks[] = {"GT_Statue_A", "GT_Statue_B", "GT_Statue_C"};
    piece(kLooks[pick(3)], x, y, z, yaw, "", size, size, size);
}

void TempleDrawing::bowl(double x, double y, double z, double size) {
    piece("GT_Brazier", x, y, z, pick(8) * 45.0, "", size, size, size);
    round(x, y, 0.55 * size, 1.3 * size);
    lamp("fire", x, y, z + 1.55 * size, 900.0 * size, 17.0 * size);
}

bool TempleDrawing::clearOf(const TempleRoom& r, double x, double y, double by) const {
    if (x < r.x0 + by || x > r.x1 - by || y < r.y0 + by || y > r.y1 - by) {
        return false;
    }
    for (const TempleDoorway& d : r.doors) {  // the way in from each doorway to the middle stays open
        const bool alongX = d.side == kTempleSouth || d.side == kTempleNorth;
        const double off = alongX ? std::abs(x - d.at) : std::abs(y - d.at);
        if (off < d.width * 0.5 + by) {
            return false;
        }
    }
    return true;
}

// What has come down over the ages: against the walls, never in the way.
void TempleDrawing::rubble(const TempleRoom& r, int count) {
    static const char* const kLooks[] = {"GT_Rubble_A", "GT_Rubble_B", "GT_Rubble_C"};
    for (int i = 0, tries = 0; i < count && tries < 60; ++tries) {
        const bool alongX = chance(0.5);
        const double x = alongX ? some(r.x0 + 1.5, r.x1 - 1.5) : (chance(0.5) ? r.x0 + 1.1 : r.x1 - 1.1);
        const double y = alongX ? (chance(0.5) ? r.y0 + 1.1 : r.y1 - 1.1) : some(r.y0 + 1.5, r.y1 - 1.5);
        if (!clearOf(r, x, y, 1.0)) {
            continue;
        }
        piece(kLooks[pick(3)], x, y, r.z, some(0, 360), "small");
        ++i;
    }
}

void TempleDrawing::porch(double a, double y0, double y1) {
    for (double x = a - 9.0; x < a + 10.0; x += kTempleBay) {
        for (double y = y0 + 3.0; y < y1; y += kTempleBay) {
            piece("GT_Floor6_" + std::string(1, static_cast<char>('A' + pick(3))), x, y, 0, pick(4) * 90.0);
            piece("GT_CeilT", x, y, kTempleOrder + kTempleBeam, 0, "over");
        }
    }
    for (const double s : {-1.0, 1.0}) {
        bowl(a + s * 6.0, y0 + 2.5, 0);
        piece("GT_Column_A", a + s * 6.0, (y0 + y1) * 0.5, 0, pick(4) * 90.0);
        round(a + s * 6.0, (y0 + y1) * 0.5, 0.95, kTempleOrder);
    }
    use("way_back", "GreatDoorInside", a - 2.0, y0, "North");  // the doors one came in by
}

void TempleDrawing::nave(TempleRoom& r, double a, int bays) {
    const std::string order = chance(0.5) ? "GT_Column_A" : "GT_Column_B";
    const int fallen = 1 + pick(bays - 2);  // one of them came down long ago
    const double fallenSide = chance(0.5) ? 1.0 : -1.0;
    for (int i = 0; i < bays; ++i) {
        const double y = r.y0 + (i + 0.5) * kTempleBay;
        for (int k = 0; k < 6; ++k) {
            piece("GT_Floor6_" + std::string(1, static_cast<char>(k == 2 || k == 3 ? 'A' : 'B' + pick(2))), r.x0 + (k + 0.5) * kTempleBay, y, 0, pick(4) * 90.0);
        }
        piece("GT_Vault", a, y, kTempleOrder + kTempleBeam, 0, "over");
        for (const double s : {-1.0, 1.0}) {
            piece("GT_CeilAisle", a + s * 13.5, y, kTempleOrder + kTempleBeam, 0, "over");
            piece("GT_Beam", a + s * 9.0, y, kTempleOrder, 90, "over");
        }
    }
    for (int i = 0; i <= bays; ++i) {
        const double y = r.y0 + i * kTempleBay;
        for (const double s : {-1.0, 1.0}) {
            const double x = a + s * 9.0;
            if (i == 0 || i == bays) {
                continue;  // the beam ends in the wall
            }
            if (i == fallen && s == fallenSide) {
                piece("GT_ColumnStump", x, y, 0, pick(4) * 90.0);
                round(x, y, 0.95, 3.0);
                for (int d = 0; d < 3; ++d) {  // its drums, where they rolled
                    const double dx = x + s * (2.4 + 1.9 * d);
                    const double dy = y + some(-0.5, 0.5);
                    if (dx > r.x0 + 1.2 && dx < r.x1 - 1.2) {
                        piece("GT_Drum", dx, dy, 0, some(-25, 25));
                        box(dx - 0.85, dy - 0.8, dx + 0.85, dy + 0.8, 1.6);
                    }
                }
                continue;
            }
            piece(order, x, y, 0, pick(4) * 90.0);
            round(x, y, 0.95, kTempleOrder);
            if (i % 2 == 1) {
                bowl(x - s * 2.2, y, 0);
            }
        }
    }
    for (const double y : {r.y0, r.y1}) {  // the half moon over each end
        piece("GT_NaveEnd", a, y, kTempleOrder + kTempleBeam, y == r.y0 ? 180 : 0, "over");
    }
    rubble(r, 6);
}

void TempleDrawing::roundHall(TempleRoom& r, double a, double cy) {
    const double R = kTempleRound;
    const std::string order = chance(0.5) ? "GT_Column_A" : "GT_Column_B";
    for (int k = 0; k < 24; ++k) {  // bay 0 looks at the way in; 6 east, 12 north, 18 west
        const double way = -90.0 + 15.0 * k;
        const double c = std::cos(way * kTemplePi / 180.0);
        const double s = std::sin(way * kTemplePi / 180.0);
        const double yaw = way - 90.0;  // looking at the middle
        const bool door = k % 6 == 0;
        const bool niche = k % 6 == 3;
        const char* const look = k == 0 || k == 12 ? "GT_RoundOpen" : door ? "GT_RoundDoor" : niche ? "GT_RoundNiche" : (k % 6 == 1 || k % 6 == 5) ? "GT_RoundShrine" : "GT_RoundPlain";
        piece(look, a + R * c, cy + R * s, 0, yaw);
        piece("GT_RoundUpper", a + R * c, cy + R * s, kTempleOrder + kTempleBeam, yaw, "over");
        piece("GT_Dome", a, cy, R, yaw, "over");
        if (niche) {  // a god of the place, twice a man's height, behind two columns
            statue(a + (R + 1.8) * c, cy + (R + 1.8) * s, 1.2, yaw, 1.7);
        } else if (k % 6 == 1 || k % 6 == 5) {
            statue(a + (R - 0.1) * c, cy + (R - 0.1) * s, 1.75, yaw, 0.8);
            piece("GT_Candles", a + (R - 1.3) * c, cy + (R - 1.3) * s, 0, yaw, "small");
            lamp("candle", a + (R - 1.4) * c, cy + (R - 1.4) * s, 0.7, 36.0, 6.0);
        }
        // A ring of free columns a little way in front of the wall, open at the four ways.
        const double between = way + 7.5;
        const int next = k % 6;
        if (next == 1 || next == 2 || next == 3 || next == 4) {
            const double cc = std::cos(between * kTemplePi / 180.0);
            const double ss = std::sin(between * kTemplePi / 180.0);
            if (next == 2 || next == 3) {
                piece(order, a + (R - 0.6) * cc, cy + (R - 0.6) * ss, 0, between - 90.0);
                round(a + (R - 0.6) * cc, cy + (R - 0.6) * ss, 0.95, kTempleOrder);
            }
        }
        // The wall itself, as a chain of short straight pieces.
        if (!door) {
            const double half = 7.5 * kTemplePi / 180.0;
            const double w = way * kTemplePi / 180.0;
            const double out = R + 2.0;
            TempleJson quad = TempleJson::array();
            for (const auto& [rad, ang] : {std::pair{R, w - half}, std::pair{R, w + half}, std::pair{out, w + half}, std::pair{out, w - half}}) {
                quad.push_back(templeRounded(mx(a + rad * std::cos(ang))));
                quad.push_back(templeRounded(cy + rad * std::sin(ang)));
            }
            walls_.push_back({{"quad", std::move(quad)}, {"top", 20.0}});
        }
    }
    piece("GT_EyeRing", a, cy, R, 0, "over");
    for (double y = cy - 21.0; y < cy + 24.0; y += kTempleBay) {
        for (double x = a - 21.0; x < a + 24.0; x += kTempleBay) {
            if (std::hypot(std::abs(x - a) - 3.0, std::abs(y - cy) - 3.0) < R + 0.5 && std::hypot(x - a, y - cy) > 4.5) {
                piece("GT_Floor6_" + std::string(1, static_cast<char>((std::lround((x - a + 21.0) / 6.0) + std::lround((y - cy + 21.0) / 6.0)) % 2 == 0 ? 'A' : 'D')), x, y, 0, pick(4) * 90.0);
            }
        }
    }
    piece("GT_EyePool", a, cy, 0, 0);  // the rain has fallen through the eye for four thousand years
    round(a, cy, 4.4, 0.6);
    piece("GT_EyeGarden", a, cy, 0, some(0, 360));
    lamp("sky", a, cy, 46.0, 5200.0, 60.0);
    for (int k = 0; k < 8; ++k) {
        const double way = (22.5 + 45.0 * k) * kTemplePi / 180.0;
        bowl(a + 13.0 * std::cos(way), cy + 13.0 * std::sin(way), 0, 1.0);
    }
    piece("GT_EyeRoots", a, cy, R, some(0, 360), "over");
    rubble(r, 0);
}

// The lesser rooms: one job each.
void TempleDrawing::lesser(TempleRoom& r) {
    const int nx = static_cast<int>(std::lround((r.x1 - r.x0) / kTempleSmall));
    const int ny = static_cast<int>(std::lround((r.y1 - r.y0) / kTempleSmall));
    for (int i = 0; i < nx; ++i) {
        for (int j = 0; j < ny; ++j) {
            const double x = r.x0 + (i + 0.5) * kTempleSmall;
            const double y = r.y0 + (j + 0.5) * kTempleSmall;
            piece(chance(0.8) ? "GT_Floor4_A" : "GT_Floor4_B", x, y, r.z, pick(4) * 90.0);
            piece("GT_CeilM", x, y, r.z + 8.0, 0, "over");
        }
    }
    const double cx = r.midX();
    const double cy = r.midY();
    const auto corners = [&](double in, auto put) {
        for (const double sx : {-1.0, 1.0}) {
            for (const double sy : {-1.0, 1.0}) {
                put(cx + sx * ((r.x1 - r.x0) * 0.5 - in), cy + sy * ((r.y1 - r.y0) * 0.5 - in));
            }
        }
    };
    if (r.role == "shrine") {
        statue(cx, cy, r.z + 1.0, 90.0 * pick(4), 1.3);
        piece("GT_Plinth", cx, cy, r.z, 0);
        box(cx - 1.1, cy - 1.1, cx + 1.1, cy + 1.1, 4.0);
        corners(2.0, [&](double x, double y) { bowl(x, y, r.z, 0.8); });
    } else if (r.role == "scrolls") {
        for (const double s : {-1.0, 1.0}) {
            piece("GT_Desk", cx + s * 2.6, cy + 2.6, r.z, 0);
            box(cx + s * 2.6 - 0.9, cy + 2.2, cx + s * 2.6 + 0.9, cy + 3.0, 1.0);
        }
        corners(1.4, [&](double x, double y) { bowl(x, y, r.z, 0.7); });
    } else if (r.role == "water") {
        piece("GT_Basin", cx, cy, r.z, 0);
        round(cx, cy, 2.1, 0.9);
        corners(1.6, [&](double x, double y) { bowl(x, y, r.z, 0.7); });
    } else if (r.role == "bones") {
        corners(1.8, [&](double x, double y) {
            piece("GT_Ossuary", x, y, r.z, pick(4) * 90.0);
            box(x - 0.9, y - 0.9, x + 0.9, y + 0.9, 1.6);
        });
        lamp("candle", cx, cy, r.z + 0.7, 60.0, 9.0);
        piece("GT_Candles", cx, cy, r.z, 0, "small");
    } else {  // stores: jars and chests
        corners(1.8, [&](double x, double y) {
            piece(chance(0.5) ? "GT_Jars_A" : "GT_Jars_B", x, y, r.z, some(0, 360));
            round(x, y, 0.9, 1.3);
        });
        bowl(cx, cy, r.z, 0.7);
    }
    rubble(r, 2);
}

void TempleDrawing::tomb(TempleRoom& r, bool seal) {
    const int nx = static_cast<int>(std::lround((r.x1 - r.x0) / kTempleSmall));
    const int ny = static_cast<int>(std::lround((r.y1 - r.y0) / kTempleSmall));
    for (int i = 0; i < nx; ++i) {
        for (int j = 0; j < ny; ++j) {
            const double x = r.x0 + (i + 0.5) * kTempleSmall;
            const double y = r.y0 + (j + 0.5) * kTempleSmall;
            piece(chance(0.6) ? "GT_FloorC_A" : "GT_FloorC_B", x, y, r.z, pick(4) * 90.0);
            piece("GT_Groin", x, y, r.z, pick(4) * 90.0, "over");
        }
    }
    for (int i = 1; i < nx; ++i) {
        for (int j = 1; j < ny; ++j) {
            const double x = r.x0 + i * kTempleSmall;
            const double y = r.y0 + j * kTempleSmall;
            piece("GT_PillarC", x, y, r.z, pick(4) * 90.0);
            box(x - 0.45, y - 0.45, x + 0.45, y + 0.45, 4.4);
        }
    }
    const double cx = r.midX();
    const double cy = r.midY();
    if (r.role == "sarcophagi" || seal) {
        for (const double sx : {-1.0, 1.0}) {
            for (const double sy : {-1.0, 1.0}) {
                const double x = cx + sx * 4.1;
                const double y = cy + sy * 4.0;
                if (!clearOf(r, x, y, 1.0)) {
                    continue;
                }
                piece(chance(0.3) ? "GT_SarcophagusOpen" : "GT_Sarcophagus", x, y, r.z, 90.0);
                box(x - 0.65, y - 1.2, x + 0.65, y + 1.2, 1.25);
            }
        }
    }
    for (const double s : {-1.0, 1.0}) {  // little light down here
        if (chance(0.7)) {
            const double x = cx + s * 1.1;
            const double y = cy + s * 2.9;
            piece("GT_Candles", x, y, r.z, some(0, 360), "small");
            lamp("candle", x, y, r.z + 0.7, 70.0, 9.0);
        }
    }
    rubble(r, 3);
}

void TempleDrawing::guardianHall(TempleRoom& r) {
    const int nx = static_cast<int>(std::lround((r.x1 - r.x0) / kTempleBay));
    const int ny = static_cast<int>(std::lround((r.y1 - r.y0) / kTempleBay));
    for (int j = 0; j < ny; ++j) {
        const double y = r.y0 + (j + 0.5) * kTempleBay;
        for (int i = 0; i < nx; ++i) {
            piece("GT_Floor6_" + std::string(1, static_cast<char>('E' + pick(2))), r.x0 + (i + 0.5) * kTempleBay, y, r.z, pick(4) * 90.0);
        }
        for (int v = 0; v < 3; ++v) {  // three great vaults side by side
            piece("GT_Vault", r.x0 + 9.0 + 18.0 * v, y, r.z + kTempleOrder + kTempleBeam, 0, "over");
        }
        for (int c = 1; c < 3; ++c) {
            piece("GT_Beam", r.x0 + 18.0 * c, y, r.z + kTempleOrder, 90, "over");
        }
    }
    for (int v = 0; v < 3; ++v) {
        for (const double y : {r.y0, r.y1}) {
            piece("GT_NaveEnd", r.x0 + 9.0 + 18.0 * v, y, r.z + kTempleOrder + kTempleBeam, y == r.y0 ? 180 : 0, "over");
        }
    }
    // Columns to get behind when it looks at you; some have fallen.
    for (int c = 1; c < 3; ++c) {
        const int down = 1 + pick(ny - 1);
        for (int j = 1; j < ny; ++j) {
            const double x = r.x0 + 18.0 * c;
            const double y = r.y0 + j * kTempleBay;
            const bool broken = j == down;
            piece(broken ? "GT_ColumnStump" : "GT_Column_B", x, y, r.z, pick(4) * 90.0);
            round(x, y, 0.95, broken ? 3.0 : kTempleOrder);
        }
    }
    const double cx = r.midX();
    const double cy = r.midY();
    piece("GT_EyeFloor", cx, cy, r.z, 0);  // an eye of black and white stone, ten metres wide
    for (const double sx : {-1.0, 1.0}) {
        for (const double sy : {-1.0, 1.0}) {
            bowl(cx + sx * 21.0, cy + sy * 15.0, r.z, 1.2);
            bowl(cx + sx * 6.0, cy + sy * 16.0, r.z, 1.0);
        }
    }
    rubble(r, 8);
}

void TempleDrawing::whiteRoom(TempleRoom& r) {
    const double cx = r.midX();
    const double cy = r.midY();
    const double R = kTempleWhiteRound;
    for (int k = 0; k < 24; ++k) {  // what the round hall was copied from
        const double way = -90.0 + 15.0 * k;
        const double c = std::cos(way * kTemplePi / 180.0);
        const double s = std::sin(way * kTemplePi / 180.0);
        const bool door = k == 12 || k == 18;
        piece(door ? "GT_WhiteDoor" : k % 3 == 0 ? "GT_WhiteRack" : k == 5 || k == 14 || k == 19 ? "GT_WhiteWall_B" : "GT_WhiteWall", cx + R * c, cy + R * s, r.z, way - 90.0);
        piece("GT_WhiteDome", cx, cy, r.z, way - 90.0, "over");
        piece("GT_WhiteFloor", cx, cy, r.z, way - 90.0);
        if (!door) {
            const double half = 7.5 * kTemplePi / 180.0;
            const double w = way * kTemplePi / 180.0;
            TempleJson quad = TempleJson::array();
            for (const auto& [rad, ang] : {std::pair{R, w - half}, std::pair{R, w + half}, std::pair{R + 2.0, w + half}, std::pair{R + 2.0, w - half}}) {
                quad.push_back(templeRounded(mx(cx + rad * std::cos(ang))));
                quad.push_back(templeRounded(cy + rad * std::sin(ang)));
            }
            walls_.push_back({{"quad", std::move(quad)}, {"top", 8.0}});
        }
    }
    piece("GT_WhiteRing", cx, cy, r.z, 0, "over");
    // One light, up in the well over the dome's eye, all but shut: it falls on the middle of the room only. And a low one in each niche.
    lamp("white", cx, cy, r.z + 14.9, 26000.0, 30.0);
    for (int k = 0; k < 24; k += 3) {
        if (k != 12 && k != 18) {
            const double way = (-90.0 + 15.0 * k) * kTemplePi / 180.0;
            lamp("white", cx + (R + 0.3) * std::cos(way), cy + (R + 0.3) * std::sin(way), r.z + 0.95, 16.0, 5.0);
        }
    }
}

TempleJson TempleDrawing::draw() {
    flip_ = chance(0.5);
    const double a = 74.0;
    const int bays = chance(0.5) ? 9 : 12;
    const double naveFrom = 24.0;
    const double naveTo = naveFrom + kTempleBay * bays;
    const double cy = naveTo + 3.0 + kTempleRound;
    rooms_.reserve(64);

    // ---- The porch, the great hall, the round hall ------------------------------------------------------------------------------
    room("Porch", "porch", 'T', a - 12, 8, a + 12, 20, 0, 0, 0);
    doorway(0, kTempleNorth, a, 6);
    arrival_ = {a, 11.0};
    passage(a - 3, 20, a + 3, 24, false, 0, 0, "GT_Way");
    const size_t nave0 = rooms_.size();
    room("Great hall", "hall", 'T', a - 18, naveFrom, a + 18, naveTo, 0, 1, 0);
    doorway(nave0, kTempleSouth, a, 6);
    doorway(nave0, kTempleNorth, a, 6);
    passage(a - 3, naveTo, a + 3, cy - kTempleRound + 1, false, 0, 0, "GT_Way");
    const size_t round0 = rooms_.size();
    {
        TempleRoom r;
        r.name = "Round hall";
        r.role = "round";
        r.style = 'R';
        r.x0 = a - kTempleRound;
        r.x1 = a + kTempleRound;
        r.y0 = cy - kTempleRound;
        r.y1 = cy + kTempleRound;
        r.depth = 2;
        rooms_.push_back(r);
        // Rows of floor that fill the circle and a little of the wall's thickness; the wall's own shapes close the rest.
        for (double y = -24.0; y < 24.0; y += 1.0) {
            const double in = std::max(std::abs(y), std::abs(y + 1.0));
            const double half = std::floor(std::sqrt(std::max(0.0, (kTempleRound + 0.9) * (kTempleRound + 0.9) - in * in)));
            if (half >= 1.0) {
                floor(a - half, cy + y, a + half, cy + y + 1.0);
            }
        }
    }

    // ---- Side chapels off the great hall, one every three bays ------------------------------------------------------------------------
    std::vector<std::string> jobs{"shrine", "scrolls", "water", "bones", "stores", "shrine", "stores", "scrolls"};
    for (size_t i = jobs.size(); i > 1; --i) {
        std::swap(jobs[i - 1], jobs[rng_.below(static_cast<uint32_t>(i))]);
    }
    size_t job = 0;
    const int chapels = bays / 3;
    const int back = chapels - 2;  // the chapel the white room's stair comes up in
    size_t backRoom = 0;
    for (const double s : {-1.0, 1.0}) {
        for (int j = 0; j < chapels; ++j) {
            const double y = naveFrom + 18.0 * j + 9.0;
            const bool secret = s > 0.0 && j == back;
            if (!secret && chance(0.12)) {
                continue;  // walled up, or never dug
            }
            const double x0 = s < 0.0 ? a - 21.0 - 12.0 : a + 21.0;
            const size_t k = rooms_.size();
            room("Chapel", secret ? "shrine" : jobs[job++ % jobs.size()], 'M', x0, y - 6, x0 + 12, y + 6, 0, 2, 0);
            doorway(k, s < 0.0 ? kTempleEast : kTempleWest, y, 2);
            doorway(nave0, s < 0.0 ? kTempleWest : kTempleEast, y, 2);
            passage(s < 0.0 ? a - 21 : a + 18, y - 1, s < 0.0 ? a - 18 : a + 21, y + 1, true, 0, 0, "GT_Way");
            if (secret) {
                backRoom = k;
            }
        }
    }

    // ---- The two wings of the round hall, a seal in each ------------------------------------------------------------------------------
    for (const double s : {-1.0, 1.0}) {
        const double x0 = s < 0.0 ? a - kTempleRound - 4.0 - 16.0 : a + kTempleRound + 4.0;
        const size_t main = rooms_.size();
        room(s < 0.0 ? "West wing" : "East wing", jobs[job++ % jobs.size()], 'M', x0, cy - 10, x0 + 16, cy + 10, 0, 3, 1);
        doorway(main, s < 0.0 ? kTempleEast : kTempleWest, cy, 2);
        passage(s < 0.0 ? x0 + 16 : a + kTempleRound - 1, cy - 1, s < 0.0 ? a - kTempleRound + 1 : x0, cy + 1, true, 0, 0, "GT_Way");
        std::vector<size_t> ends;
        for (const double t : {-1.0, 1.0}) {
            const size_t k = rooms_.size();
            const double y0 = t < 0.0 ? cy - 24 : cy + 12;
            room("Vestry", jobs[job++ % jobs.size()], 'M', x0, y0, x0 + 12, y0 + 12, 0, 4, 1);
            doorway(k, t < 0.0 ? kTempleNorth : kTempleSouth, x0 + 6, 2);
            doorway(main, t < 0.0 ? kTempleSouth : kTempleNorth, x0 + 6, 2);
            passage(x0 + 5, t < 0.0 ? cy - 12 : cy + 10, x0 + 7, t < 0.0 ? cy - 10 : cy + 12, false, 0, 0, "GT_Way");
            ends.push_back(k);
        }
        const TempleRoom& at = rooms_[ends[static_cast<size_t>(pick(2))]];
        const bool north = at.y0 > cy;
        const std::string id = s < 0.0 ? "seal_west" : "seal_east";
        use(id, "GreatSeal", at.midX() - 1.0, north ? at.y1 - 1.0 : at.y0, north ? "South" : "North");
        clue(at.x1 - 1.5, at.midY() + 0.5);
    }

    // ---- The great gate and the way down ------------------------------------------------------------------------------------------------
    const double stairFrom = cy + kTempleRound + 4.0;
    passage(a - 3, cy + kTempleRound - 1, a + 3, stairFrom, false, 0, 0, "GT_Way");
    gate("great", "GreatGateStone", a, cy + kTempleRound + 2.0, true, 6, 0, {"seal_west", "seal_east"}, false, "South");
    const size_t stair = rooms_.size();
    room("The descent", "stair", 'S', a - 9, stairFrom, a + 9, stairFrom + 26, 0, 5, 2);
    height(a - 10, stairFrom + 4, a + 10, stairFrom + 18, 0, kTempleTomb, false);
    height(a - 10, stairFrom + 18, a + 10, stairFrom + 27, kTempleTomb, kTempleTomb, false);
    piece(flip_ ? "GT_StairHall_W" : "GT_StairHall_E", a, stairFrom, 0, 0);  // the tombs' door is on that side
    piece("GT_StairHallRoof", a, stairFrom, 0, 0, "over");
    for (const double s : {-1.0, 1.0}) {
        bowl(a + s * 7.5, stairFrom + 2.0, 0);
        bowl(a + s * 7.5, stairFrom + 24.0, kTempleTomb);
    }
    const double entryY = stairFrom + 22.0;

    // ---- The tombs: a maze of small halls, some of them missing ----------------------------------------------------------------------------
    constexpr int kCols = 5;
    constexpr int kRows = 3;
    const double tombX = a + 12.0;
    const double tombY = entryY - 6.0 - 14.0;
    const int start = kCols;                 // the middle row's first
    const int finish = kCols - 1;            // the south row's last: over the guardian's hall
    std::vector<uint8_t> there(static_cast<size_t>(kCols * kRows), 1);
    std::set<std::pair<int, int>> open;
    const auto beside = [&](int c) {
        std::vector<int> out;
        if (c % kCols > 0) out.push_back(c - 1);
        if (c % kCols < kCols - 1) out.push_back(c + 1);
        if (c / kCols > 0) out.push_back(c - kCols);
        if (c / kCols < kRows - 1) out.push_back(c + kCols);
        return out;
    };
    std::vector<int> far(static_cast<size_t>(kCols * kRows), 0);
    int sealTomb = start;
    for (int tries = 0; tries < 200; ++tries) {
        std::fill(there.begin(), there.end(), uint8_t{1});
        for (int n = 0; n < 3; ++n) {
            const int gone = pick(kCols * kRows);
            if (gone != start && gone != finish) {
                there[static_cast<size_t>(gone)] = 0;
            }
        }
        open.clear();
        std::set<int> seen{start};
        std::vector<int> trail{start};
        while (!trail.empty()) {
            std::vector<int> next;
            for (const int n : beside(trail.back())) {
                if (there[static_cast<size_t>(n)] != 0 && seen.count(n) == 0) {
                    next.push_back(n);
                }
            }
            if (next.empty() || trail.back() == finish) {  // nothing leads on from the last tomb but the way down
                trail.pop_back();
                continue;
            }
            const int n = next[rng_.below(static_cast<uint32_t>(next.size()))];
            open.insert(std::minmax(trail.back(), n));
            seen.insert(n);
            trail.push_back(n);
        }
        const auto all = std::count(there.begin(), there.end(), uint8_t{1});
        if (static_cast<int>(all) != static_cast<int>(seen.size())) {
            continue;
        }
        for (int extra = 0; extra < 2; ++extra) {  // a way round, so nobody can be cornered in one corridor
            const int c = pick(kCols * kRows);
            const std::vector<int> nb = beside(c);
            const int n = nb[rng_.below(static_cast<uint32_t>(nb.size()))];
            if (there[static_cast<size_t>(c)] != 0 && there[static_cast<size_t>(n)] != 0 && c != finish && n != finish) {
                open.insert(std::minmax(c, n));
            }
        }
        std::fill(far.begin(), far.end(), -1);
        std::deque<int> queue{start};
        far[static_cast<size_t>(start)] = 0;
        while (!queue.empty()) {
            const int c = queue.front();
            queue.pop_front();
            for (const int n : beside(c)) {
                if (open.count(std::minmax(c, n)) > 0 && far[static_cast<size_t>(n)] < 0) {
                    far[static_cast<size_t>(n)] = far[static_cast<size_t>(c)] + 1;
                    queue.push_back(n);
                }
            }
        }
        sealTomb = start;
        for (int c = 0; c < kCols * kRows; ++c) {
            if (c != finish && there[static_cast<size_t>(c)] != 0 && far[static_cast<size_t>(c)] > far[static_cast<size_t>(sealTomb)]) {
                sealTomb = c;
            }
        }
        if (far[static_cast<size_t>(finish)] >= 3 && far[static_cast<size_t>(sealTomb)] >= 4) {
            break;
        }
    }
    std::map<int, size_t> tombs;
    static const char* const kTombRoles[] = {"loculi", "sarcophagi", "sarcophagi", "bare"};
    for (int c = 0; c < kCols * kRows; ++c) {
        if (there[static_cast<size_t>(c)] == 0) {
            continue;
        }
        const double x0 = tombX + 14.0 * (c % kCols);
        const double y0 = tombY + 14.0 * (c / kCols);
        tombs[c] = rooms_.size();
        room("Tomb", kTombRoles[pick(4)], 'C', x0, y0, x0 + 12, y0 + 12, kTempleTomb, 6 + far[static_cast<size_t>(c)], 2);
    }
    passage(a + 9, entryY - 1, tombX, entryY + 1, true, kTempleTomb, kTempleTomb, "GT_Low");
    doorway(stair, kTempleEast, entryY, 2);
    doorway(tombs[start], kTempleWest, entryY, 2);
    for (const auto& [p, q] : open) {
        const TempleRoom u = rooms_[tombs[p]];
        if (q == p + 1) {
            doorway(tombs[p], kTempleEast, u.midY(), 2);
            doorway(tombs[q], kTempleWest, u.midY(), 2);
            passage(u.x1, u.midY() - 1, u.x1 + 2, u.midY() + 1, true, kTempleTomb, kTempleTomb, "GT_Low");
        } else {
            doorway(tombs[p], kTempleNorth, u.midX(), 2);
            doorway(tombs[q], kTempleSouth, u.midX(), 2);
            passage(u.midX() - 1, u.y1, u.midX() + 1, u.y1 + 2, false, kTempleTomb, kTempleTomb, "GT_Low");
        }
    }
    {  // the third seal, in the tomb farthest from the stair, against a wall without a door
        const TempleRoom& r = rooms_[tombs[sealTomb]];
        const auto free = [&](TempleSide side) { return std::none_of(r.doors.begin(), r.doors.end(), [&](const TempleDoorway& d) { return d.side == side; }); };
        if (free(kTempleNorth)) {
            use("seal_deep", "GreatSeal", r.midX() - 1.0, r.y1 - 1.0, "South");
        } else if (free(kTempleSouth)) {
            use("seal_deep", "GreatSeal", r.midX() - 1.0, r.y0, "North");
        } else if (free(kTempleEast)) {
            use("seal_deep", "GreatSeal", r.x1 - 1.0, r.midY() - 1.0, "West");
        } else {
            use("seal_deep", "GreatSeal", r.x0, r.midY() - 1.0, "East");
        }
        clue(r.midX() + 0.5, r.midY() + 0.5);
    }

    // ---- The last guardian's hall ------------------------------------------------------------------------------------------------------------
    const TempleRoom last = rooms_[tombs[finish]];
    const double hallTop = last.y0 - 10.0;
    const double gx = last.midX();
    doorway(tombs[finish], kTempleSouth, gx, 2);
    passage(gx - 1, hallTop, gx + 1, last.y0, false, kTemplePit, kTempleTomb, "GT_Low");
    gate("deep", "GreatGateBronze", gx, last.y0 - 1.0, true, 2, kTempleTomb, {"seal_deep"}, false, "North");
    const size_t guardian = rooms_.size();
    room("Hall of the open eye", "guardian", 'T', gx - 27, hallTop - 42, gx + 27, hallTop, kTemplePit, 20, 3);
    doorway(guardian, kTempleNorth, gx, 2);
    doorway(guardian, kTempleSouth, gx, 2);

    // ---- Where the stone ends, and the white room ----------------------------------------------------------------------------------------------
    const double whiteTop = hallTop - 42 - 12;
    // The stone's last steps, then two level metres of what lies behind it; the room's own floor reaches in through the wall.
    passage(gx - 1, whiteTop + 2, gx + 1, hallTop - 42, false, kTempleWhite, kTemplePit, "GT_Break");
    passage(gx - 1, whiteTop, gx + 1, whiteTop + 2, false, kTempleWhite, kTempleWhite, "GT_WhiteWay");
    floor(gx - 1, whiteTop - 1, gx + 1, whiteTop);
    gate("white", "GreatGateWhite", gx, hallTop - 42 - 9.0, true, 2, kTempleWhite, {}, true, "North");
    const double wy = whiteTop - kTempleWhiteRound;
    const size_t white = rooms_.size();
    {
        TempleRoom r;
        r.name = "White room";
        r.role = "white";
        r.style = 'W';
        r.x0 = gx - kTempleWhiteRound;
        r.x1 = gx + kTempleWhiteRound;
        r.y0 = wy - kTempleWhiteRound;
        r.y1 = whiteTop;
        r.z = kTempleWhite;
        r.depth = 22;
        r.tier = 4;
        rooms_.push_back(r);
        height(r.x0 - 2, r.y0 - 2, r.x1 + 2, r.y1, kTempleWhite, kTempleWhite, true);
        for (double y = -14.0; y < 14.0; y += 1.0) {
            const double in = std::max(std::abs(y), std::abs(y + 1.0));
            const double half = std::floor(std::sqrt(std::max(0.0, (kTempleWhiteRound + 0.9) * (kTempleWhiteRound + 0.9) - in * in)));
            if (half >= 1.0) {
                floor(gx - half, wy + y, gx + half, wy + y + 1.0);
            }
        }
    }
    use("cradle", "WhiteCradle", gx - 1.0, wy - 2.0, "South");  // two metres by four, the middle of the room
    use("way_out", "WhiteLatch", gx - kTempleWhiteRound + 2.0, wy + 3.0, "East");

    // ---- Straight back up: a stair to a chapel of the great hall, shut until the white room opens it ------------------------------------------------
    {
        const TempleRoom chapel = rooms_[backRoom];
        const double sy = chapel.midY();
        const double x0 = chapel.x1;
        const double x1 = gx - kTempleWhiteRound + 1.0;
        // The white room lies a few metres north or south of the chapel: a short leg across at the bottom.
        doorway(backRoom, kTempleEast, sy, 2);
        const double lo = std::min(sy, wy) - 1.0;
        const double hi = std::max(sy, wy) + 1.0;
        const double turn = x1 - 5.0;
        passage(x0, sy - 1, turn, sy + 1, true, 0, kTempleWhite, "GT_Break");
        floor(turn, lo, turn + 2, hi);
        height(turn, lo - 1, turn + 2, hi + 1, kTempleWhite, kTempleWhite, true);
        for (double y = lo + 0.5; y < hi; y += 1.0) {
            piece("GT_Break2", turn + 1.0, y, kTempleWhite, 0);
        }
        passage(turn + 2, wy - 1, x1 - 1, wy + 1, true, kTempleWhite, kTempleWhite, "GT_WhiteWay");
        floor(x1 - 1, wy - 1, x1, wy + 1);
        gate("back", "GreatGateHidden", x0 + 1.0, sy, false, 2, 0, {"way_out"}, false, "West");
    }

    // ---- What fills them ----------------------------------------------------------------------------------------------------------------------------
    for (size_t i = 0; i < rooms_.size(); ++i) {
        TempleRoom& r = rooms_[i];
        if (r.style == 'T' || r.style == 'M' || r.style == 'C') {
            skin(r);
        }
        const double cx = r.midX();
        const double my = r.midY();
        if (i == 0) {
            porch(a, r.y0, r.y1);
        } else if (i == nave0) {
            nave(r, a, bays);
            post(r, a - 4, naveFrom + 26);
            post(r, a + 4, naveFrom + 26);
            post(r, a - 13.5, naveTo - 10);
            post(r, a + 13.5, naveTo - 10);
            post(r, a, naveTo - 5);
            clue(a + 2.5, naveFrom + 8.5);
        } else if (i == round0) {
            roundHall(r, a, cy);
            for (int k = 0; k < 4; ++k) {
                const double way = (45.0 + 90.0 * k) * kTemplePi / 180.0;
                post(r, a + 9.0 * std::cos(way), my + 9.0 * std::sin(way));
            }
            post(r, a, my + 18);
            clue(a + 6.5, my - 4.5);
        } else if (r.style == 'M') {
            lesser(r);
            loot(r, r.role == "stores" ? "TempleStores" : r.role == "shrine" ? "TempleGifts" : "TempleSmall", cx + 2.5, r.y0 + 1.5);
            if (r.depth >= 3 || chance(0.35)) {
                post(r, cx - 4.0, my + 0.5);
            }
        } else if (r.style == 'C') {
            const bool holds = static_cast<int>(i) == static_cast<int>(tombs[sealTomb]);
            tomb(r, holds);
            if (r.role == "sarcophagi" || holds) {
                loot(r, "TempleGifts", cx - 0.5, my + 0.5);
            }
            if (static_cast<int>(i) != static_cast<int>(tombs[start]) && chance(0.7)) {
                post(r, cx - 0.5, my - 0.5);
            }
            if (chance(0.45)) {
                traps_.push_back(spot(cx + (chance(0.5) ? 0.5 : -0.5), my + (chance(0.5) ? 3.5 : -3.5)));
            }
        } else if (i == stair) {
            post(r, a + 3, r.y0 + 21);
        } else if (i == guardian) {
            guardianHall(r);
            post(r, cx - 14, my + 8);
            post(r, cx + 14, my + 8);
            post(r, cx - 14, my - 8);
            post(r, cx + 14, my - 8);
            post(r, cx, my);  // the last guardian
            loot(r, "TempleHoard", cx - 24.5, r.y0 + 4.5);
            loot(r, "TempleHoard", cx + 24.5, r.y0 + 4.5);
            clue(cx + 3.5, r.y1 - 3.5);
        } else if (i == white) {
            whiteRoom(r);
            loot(r, "TempleWhite", cx + 7.5, my - 6.5);
            clue(cx - 4.5, my - 5.5);
        }
    }

    TempleJson out;
    out["ship"] = "temple";
    out["size"] = kTempleMapSize;
    out["height"] = 20.0;
    out["arrival"] = spot(arrival_[0], arrival_[1]);
    out["seedling"] = 1;  // which generation of these rules drew it
    TempleJson list = TempleJson::array();
    for (const TempleRoom& r : rooms_) {
        TempleJson row;
        row["name"] = r.name;
        row["role"] = r.role;
        row["rect"] = {std::min(mx(r.x0), mx(r.x1)), r.y0, std::max(mx(r.x0), mx(r.x1)), r.y1};
        row["depth"] = r.depth;
        row["tier"] = r.tier;
        row["z"] = r.z;
        row["posts"] = r.posts;
        row["loot"] = r.loot;
        list.push_back(std::move(row));
    }
    out["rooms"] = std::move(list);
    out["floors"] = std::move(floors_);
    out["heights"] = std::move(heights_);
    out["solids"] = std::move(solids_);
    out["rounds"] = std::move(rounds_);
    out["walls"] = std::move(walls_);
    out["pieces"] = std::move(pieces_);
    out["lamps"] = std::move(lamps_);
    out["gates"] = std::move(gates_);
    out["uses"] = std::move(uses_);
    out["traps"] = std::move(traps_);
    out["clues"] = std::move(clues_);
    out["doors"] = TempleJson::array();
    return out;
}

}  // namespace

std::string templePlanText(uint64_t seed) {
    return TempleDrawing(seed).draw().dump();
}

bool templePlanSound(const std::string& text, std::string& why) {
    const TempleJson plan = TempleJson::parse(text, nullptr, false);
    if (!plan.is_object() || !plan.contains("floors") || !plan.contains("gates")) {
        why = "it is no plan";
        return false;
    }
    constexpr int n = kTempleMapSize;
    std::vector<uint8_t> ground(static_cast<size_t>(n * n), 0);  // 1: floor, 2: shut, 3 and up: a gate
    const auto at = [&](int x, int y) -> uint8_t& { return ground[static_cast<size_t>(y * n + x)]; };
    const auto inside = [](int x, int y) { return x > 0 && y > 0 && x < n - 1 && y < n - 1; };
    for (const TempleJson& f : plan["floors"]) {
        for (int y = static_cast<int>(f[1].get<double>()); y < static_cast<int>(f[3].get<double>()); ++y) {
            for (int x = static_cast<int>(f[0].get<double>()); x < static_cast<int>(f[2].get<double>()); ++x) {
                if (!inside(x, y)) {
                    why = "a floor off the map";
                    return false;
                }
                at(x, y) = 1;
            }
        }
    }
    const auto shut = [&](double x0, double y0, double x1, double y1) {
        for (int y = static_cast<int>(std::floor(y0)); y < static_cast<int>(std::ceil(y1)); ++y) {
            for (int x = static_cast<int>(std::floor(x0)); x < static_cast<int>(std::ceil(x1)); ++x) {
                if (inside(x, y)) {
                    at(x, y) = 2;
                }
            }
        }
    };
    for (const TempleJson& s : plan["solids"]) {
        shut(s[0], s[1], s[2], s[3]);
    }
    for (const TempleJson& r : plan["rounds"]) {
        const double x = r[0], y = r[1], rad = r[2];
        shut(x - rad, y - rad, x + rad, y + rad);
    }
    const TempleJson& gates = plan["gates"];
    for (size_t g = 0; g < gates.size(); ++g) {
        const double x = gates[g]["at"][0];
        const double y = gates[g]["at"][1];
        const int width = gates[g]["width"].get<int>();
        const bool alongX = gates[g]["along"] == "x";
        for (int i = 0; i < width; ++i) {  // `at` is its middle: a line between cells along it, a row's lower edge across
            const int along = static_cast<int>(std::floor((alongX ? x : y) - width * 0.5 + i + 0.01));
            uint8_t& c = at(alongX ? along : static_cast<int>(std::floor(x)), alongX ? static_cast<int>(std::floor(y)) : along);
            c = c == 1 ? static_cast<uint8_t>(3 + g) : c;
        }
    }
    std::set<std::string> used;
    std::vector<uint8_t> opened(gates.size(), 0);
    std::vector<uint8_t> seen;
    const auto flood = [&] {
        seen.assign(ground.size(), 0);
        std::deque<std::pair<int, int>> queue;
        queue.emplace_back(static_cast<int>(plan["arrival"][0].get<double>()), static_cast<int>(plan["arrival"][1].get<double>()));
        while (!queue.empty()) {
            const auto [x, y] = queue.front();
            queue.pop_front();
            const uint8_t k = at(x, y);
            if (k == 0 || k == 2 || seen[static_cast<size_t>(y * n + x)] != 0 || (k >= 3 && opened[static_cast<size_t>(k - 3)] == 0)) {
                continue;
            }
            seen[static_cast<size_t>(y * n + x)] = 1;
            for (const auto& [dx, dy] : {std::pair{1, 0}, std::pair{-1, 0}, std::pair{0, 1}, std::pair{0, -1}}) {
                queue.emplace_back(x + dx, y + dy);
            }
        }
    };
    const auto reached = [&](const TempleJson& spot, int by) {
        const int x = static_cast<int>(std::floor(spot[0].get<double>()));
        const int y = static_cast<int>(std::floor(spot[1].get<double>()));
        for (int j = -by; j <= by; ++j) {
            for (int i = -by; i <= by; ++i) {
                if (seen[static_cast<size_t>((y + j) * n + x + i)] != 0) {
                    return true;
                }
            }
        }
        return false;
    };
    for (size_t round = 0; round <= gates.size() + 1; ++round) {
        flood();
        for (const TempleJson& u : plan["uses"]) {
            if (reached(u["cell"], 2)) {
                used.insert(u["id"].get<std::string>());
            }
        }
        for (size_t g = 0; g < gates.size(); ++g) {
            bool can = opened[g] == 0;
            for (const TempleJson& k : gates[g]["keys"]) {
                can = can && used.count(k.get<std::string>()) > 0;
            }
            if (gates[g]["guardian"].get<bool>()) {
                can = can && reached(plan["rooms"][0]["rect"], 0);
                for (const TempleJson& r : plan["rooms"]) {
                    can = can && (r["role"] != "guardian" || reached(TempleJson::array({(r["rect"][0].get<double>() + r["rect"][2].get<double>()) * 0.5, (r["rect"][1].get<double>() + r["rect"][3].get<double>()) * 0.5}), 1));
                }
            }
            if (can) {
                opened[g] = 1;
            }
        }
        if (round == 0 && (opened[1] != 0 || opened[2] != 0 || opened[3] != 0)) {
            why = "a deeper gate opens from the first halls";
            return false;
        }
    }
    flood();
    for (size_t g = 0; g < gates.size(); ++g) {
        if (opened[g] == 0) {
            why = "the gate '" + gates[g]["id"].get<std::string>() + "' can never be opened";
            return false;
        }
    }
    for (const char* const key : {"traps", "clues"}) {
        for (const TempleJson& s : plan[key]) {
            if (!reached(s, 0)) {
                why = std::string("out of reach: one of the ") + key;
                return false;
            }
        }
    }
    for (const TempleJson& r : plan["rooms"]) {
        for (const TempleJson& p : r["posts"]) {
            if (!reached(p, 0)) {
                why = "a post in the " + r["name"].get<std::string>() + " is out of reach";
                return false;
            }
        }
        for (const TempleJson& l : r["loot"]) {
            if (!reached(l["at"], 0)) {
                why = "loot in the " + r["name"].get<std::string>() + " is out of reach";
                return false;
            }
        }
    }
    return true;
}

}  // namespace colony
