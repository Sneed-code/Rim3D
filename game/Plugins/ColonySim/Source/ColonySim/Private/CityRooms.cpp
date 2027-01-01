// Rooms one can go into (docs/design/city-rooms.md). The houses of the city are closed blocks; a few of them, near the square, get an
// open ground floor: a shop, a bar, a surgery. By rule: every closed shopfront of the kit has an open twin (Rules::roomFronts), a trade
// says what stands inside (Rules::roomTrades), and the district says how many of which (Rules::roomAsks). Runs last, on the finished
// district, so that none of the rules that build houses knows about it.
#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <map>
#include <set>
#include <string>
#include <utility>
#include <vector>

#include "CityDistrictEmit.h"

namespace colony::district {

namespace {

constexpr double kRoomWall = 0.14;      // between the room and the solid house round it
constexpr double kRoomSide = 0.12;      // how far a house's own side walls reach in
constexpr double kRoomDeepest = 9.6;
constexpr double kRoomToStreet = 18.0;  // no yard before a door is deeper
constexpr double kRoomLong = 2.2;       // times its width: no shop is a tunnel
constexpr double kRoomSquare = 250.0;   // a square farther than this from the district's middle isn't its middle
constexpr double kRoomShrink = 0.5;     // a bay at the end of a house may lose this much to its side wall
constexpr double kRoomShelf = 0.5;      // how deep what stands along a wall is
constexpr double kRoomBefore = 3.0;     // a room before the one behind is at least this deep
constexpr double kRoomTall = 3.6;       // from here on a second row of pictures finds room over the first
constexpr double kRoomGang = 26.0;      // no gangway to a house in the water is longer

struct RoomHouse {                      // a lot or a block as an oblong round its middle
    std::string id;
    Frame f;
    double w, d;
    double rim;                         // of its sides, taken by the bays there
    std::string type;                   // the building rule's name
};

struct RoomBay {
    const RoomFront* front;
    std::string mesh;
    std::size_t at;                     // in the list of that mesh
    double x, y, yaw, wide;
    double away;
    bool used = false;
};

std::string roomBase(const std::string& mesh) { return mesh.substr(0, mesh.find('@')); }

double roomTurn(double deg) {  // -180..180
    const double t = std::fmod(deg, 360.0);
    return t > 180.0 ? t - 360.0 : t < -180.0 ? t + 360.0 : t;
}

Vec2 roomInside(const Frame& f, double x, double y) {
    return {(x - f.x) * f.c + (y - f.y) * f.s, -(x - f.x) * f.s + (y - f.y) * f.c};
}

// The room's floor as seen from another frame that is turned by quarters against it: x0, x1, y0, y1.
std::array<double, 4> roomRect(const Room& r, const Frame& f, double more) {
    const Frame own(r.x, r.y, r.yaw);
    std::array<double, 4> q{1.0e9, -1.0e9, 1.0e9, -1.0e9};
    for (const double x : {-r.w * 0.5 - more, r.w * 0.5 + more}) {
        for (const double y : {0.0, r.d + more}) {
            const Vec2 w = own.at(x, y);
            const Vec2 p = roomInside(f, w.x, w.y);
            q = {std::min(q[0], p.x), std::max(q[1], p.x), std::min(q[2], p.y), std::max(q[3], p.y)};
        }
    }
    return q;
}

Box roomBox(const Room& r, double more) {
    const Vec2 mid = Frame(r.x, r.y, r.yaw).at(0.0, r.d * 0.5);
    return Box::fromCentre(mid.x, mid.y, r.yaw, r.w * 0.5 + more, r.d * 0.5 + more);
}

// The small blocks in the yards between the lots (DX_House4x3: so many windows of 3 m wide, 12 m deep) can stand right before a back wall.
bool roomBehindShed(const Box& way, const Output& out) {
    constexpr double kDeep = 6.0;
    for (const auto& [mesh, list] : out.pieces) {
        if (mesh.rfind("DX_House", 0) != 0 || mesh.size() < 9 || mesh[8] < '1' || mesh[8] > '9') {
            continue;
        }
        const double half = 1.5 * static_cast<double>(mesh[8] - '0');
        for (const Instance& i : list) {
            if (Box::fromCentre(static_cast<double>(i.x), static_cast<double>(i.y), static_cast<double>(i.yaw), half * static_cast<double>(i.sx),
                                kDeep * static_cast<double>(i.sy)).overlaps(way, 0.0)) {
                return true;
            }
        }
    }
    return false;
}

bool roomIsCore(const std::string& mesh) { return mesh.rfind("DX_Shell", 0) == 0; }

// A core that is turned otherwise than by quarters (a round tower's) can't be cut open.
bool roomCoresFit(const Room& r, const Output& out) {
    const Box box = roomBox(r, kRoomWall);
    for (const auto& [mesh, list] : out.pieces) {
        if (!roomIsCore(mesh)) {
            continue;
        }
        for (const Instance& i : list) {
            const double turn = std::fabs(roomTurn(static_cast<double>(i.yaw) - r.yaw));
            const bool quarter = std::fabs(turn - 90.0 * std::round(turn / 90.0)) < 0.2;
            if (static_cast<double>(i.z) < r.h && !quarter &&
                Box::fromCentre(static_cast<double>(i.x), static_cast<double>(i.y), static_cast<double>(i.yaw), static_cast<double>(i.sx) * 0.5, static_cast<double>(i.sy) * 0.5).overlaps(box, 0.0)) {
                return false;
            }
        }
    }
    return true;
}

// The blank cores of the house make room: each becomes the parts of it beside, behind and over the room.
void roomCutCores(const Room& r, Output& out) {
    const Box box = roomBox(r, kRoomWall);
    const double top = r.h + kRoomWall;
    for (auto& [mesh, list] : out.pieces) {
        if (!roomIsCore(mesh)) {
            continue;
        }
        std::vector<Instance> kept;
        for (const Instance& i : list) {
            const Frame f(static_cast<double>(i.x), static_cast<double>(i.y), static_cast<double>(i.yaw));
            const double hx = static_cast<double>(i.sx) * 0.5;
            const double hy = static_cast<double>(i.sy) * 0.5;
            if (static_cast<double>(i.z) >= top || !Box::fromCentre(f.x, f.y, f.yaw, hx, hy).overlaps(box, 0.0)) {
                kept.push_back(i);
                continue;
            }
            const std::array<double, 4> q = roomRect(r, f, kRoomWall);
            const auto part = [&](double x0, double x1, double y0, double y1, double z0, double z1) {
                if (x1 - x0 < 0.05 || y1 - y0 < 0.05 || z1 - z0 < 0.05) {
                    return;
                }
                Instance p = i;
                const Vec2 mid = f.at((x0 + x1) * 0.5, (y0 + y1) * 0.5);
                p.x = static_cast<float>(mid.x);
                p.y = static_cast<float>(mid.y);
                p.z = static_cast<float>(z0);
                p.sx = static_cast<float>(x1 - x0);
                p.sy = static_cast<float>(y1 - y0);
                p.sz = static_cast<float>(z1 - z0);
                kept.push_back(p);
            };
            const double z0 = static_cast<double>(i.z);
            const double z1 = z0 + static_cast<double>(i.sz);
            const double x0 = std::clamp(q[0], -hx, hx);
            const double x1 = std::clamp(q[1], -hx, hx);
            const double y0 = std::clamp(q[2], -hy, hy);
            const double y1 = std::clamp(q[3], -hy, hy);
            const double lid = std::min(top, z1);
            part(-hx, hx, -hy, hy, lid, z1);
            part(-hx, x0, -hy, hy, z0, lid);
            part(x1, hx, -hy, hy, z0, lid);
            part(x0, x1, -hy, y0, z0, lid);
            part(x0, x1, y1, hy, z0, lid);
        }
        list = std::move(kept);
    }
}

bool roomOfTheStreet(const std::string& base) {  // lies flat, or belongs to the house itself
    for (const char* const p : {"DX_Pavement", "DX_Drain", "AV_Gutter", "DX_Column", "DX_Strip", "DX_Shell", "DX_Conduit", "SR_CableRun", "CC_Post", "RM_"}) {
        if (base.rfind(p, 0) == 0) {
            return true;
        }
    }
    return false;
}

// Nothing stands in the way in: stalls, crates, bollards, people.
void roomClearWay(const Room& r, const Rules& rules, Output& out) {
    const Frame f(r.x, r.y, r.yaw);
    const auto inWay = [&](double x, double y) {
        const Vec2 p = roomInside(f, x, y);
        return std::fabs(p.x - r.doorX) < r.halfDoor + 0.75 && p.y > -r.front - 2.2 && p.y < -0.4;
    };
    const auto within = [&](const Instance& i) {  // what stood in the house's yard or leant on its wall before the room was there
        const Vec2 p = roomInside(f, static_cast<double>(i.x), static_cast<double>(i.y));
        return std::fabs(p.x) < r.w * 0.5 - 0.2 && p.y > 0.2 && p.y < r.d - 0.2 && static_cast<double>(i.z) < r.h - 0.3;
    };
    const auto shuts = [&](const Instance& i) {  // a yard's fence before the door opens where one walks up to it
        const Vec2 p = roomInside(f, static_cast<double>(i.x), static_cast<double>(i.y));
        return std::fabs(p.x - r.doorX) < 2.4 && p.y > -r.front - 15.0 && p.y < -0.4 && i.z < 0.9f;
    };
    for (auto& [mesh, list] : out.pieces) {
        const std::string base = roomBase(mesh);
        if (base.find("_Fence") != std::string::npos) {
            std::erase_if(list, shuts);
        }
        const bool front = rules.roomFronts.count(base) > 0 || std::any_of(rules.roomFronts.begin(), rules.roomFronts.end(), [&](const auto& q) { return q.second.open == base; });
        if (front || roomOfTheStreet(base)) {
            continue;
        }
        if (base.rfind("DO_", 0) == 0) {  // yard machines and stacks as big as a house: none may reach in, or stand before the front
            std::erase_if(list, [&](const Instance& i) {
                const Vec2 p = roomInside(f, static_cast<double>(i.x), static_cast<double>(i.y));
                return std::fabs(p.x) < r.w * 0.5 + 6.5 && p.y > -r.front - 7.5 && p.y < r.d + 6.5;
            });
        }
        std::erase_if(list, [&](const Instance& i) { return (i.z < 0.9f && inWay(static_cast<double>(i.x), static_cast<double>(i.y))) || within(i); });
    }
    std::erase_if(out.people, [&](const Person& p) { return p.z < 0.9f && inWay(static_cast<double>(p.x), static_cast<double>(p.y)); });
}

// What stands in one room, y0 to y1 from the front: along its walls, a counter, the open floor; and who has something to do there.
void roomFill(const Room& r, const RoomPart& part, const Rules& rules, const RoomTrade& trade, double y0, double y1, double wayX, int closedBack, Emit& e, Output& out, Rng& rng) {
    const int nx = std::max(1, static_cast<int>(std::lround(r.w / kRoomCell)));
    const double cw = r.w / nx;
    const double sx = cw / kRoomCell;
    const double left = -r.w * 0.5;
    const auto put = [&](const std::string& what, double x, double y, double yaw, double wide) {
        e.piece(what, x, y, 0.0, rng, yaw, wide).lit = 2.0f;
        const auto uses = rules.roomUses.find(what);
        if (uses == rules.roomUses.end()) {
            return;
        }
        const double a = yaw / kDeg;
        for (const RoomUse& u : uses->second) {
            const double ux = u.x * wide;
            e.person(u.who, x + ux * std::cos(a) - u.y * std::sin(a), y + ux * std::sin(a) + u.y * std::cos(a), 0.02, yaw + u.yaw, rng);
            Person& p = out.people.back();
            p.seat = static_cast<float>(u.seat);
            p.act = u.act;
            const bool own = u.from == 0 && u.to == 0;
            p.from = own ? (u.who == "work" ? trade.from : 0) : u.from;
            p.to = own ? (u.who == "work" ? trade.to : 0) : u.to;
        }
    };

    const auto across = [&](double x, const std::string& from) {
        const double way = left + cw * (closedBack + 0.5);
        return from == "left" ? left + x : from == "right" ? -left - x : from == "way" && closedBack >= 0 ? way + (way > 0.0 ? -x : x) : x;
    };
    for (const RoomPiece& p : part.place) {
        const double y = p.y < 0.0 ? y1 + p.y : y0 + p.y;
        if (p.uses) {
            put(p.what, across(p.x, p.from), y, p.yaw, 1.0);
        } else {
            e.piece(p.what, across(p.x, p.from), y, 0.0, rng, p.yaw).lit = 2.0f;
        }
    }
    for (const RoomCast& c : part.cast) {  // the story's people have their own places, whatever else there is
        e.person(c.who.rfind("~", 0) == 0 ? c.who.substr(1) : "cast:" + c.who, across(c.x, c.from), c.y < 0.0 ? y1 + c.y : y0 + c.y, 0.02, c.yaw, rng);
        out.people.back().seat = static_cast<float>(c.seat);
        out.people.back().act = c.act;
    }

    const bool behindAll = !part.back.empty() || !part.backRow.empty();
    const double line = !part.counter.empty() ? y1 - part.counterOut : y1 - (behindAll && (nx > 1 || closedBack < 0) ? kRoomShelf : 0.0);  // where the customers' half ends
    std::size_t next = 0;
    for (int i = 0; i < nx && behindAll; ++i) {
        if (i == closedBack) {
            continue;  // a door there
        }
        const std::string what = next < part.backRow.size() ? part.backRow[next++] : part.back.empty() ? std::string() : choose(part.back, rng);
        if (!what.empty()) {
            put(what, left + cw * (i + 0.5), y1 - 0.1, 0.0, sx * 0.97);
        }
    }
    double inner[2] = {0.1, 0.1};  // what the side walls' things take of the floor
    const double first = y0 > 0.0 ? 0.25 : 0.7;
    for (int side = 0; side < 2 && !part.side.empty(); ++side) {
        const int most = static_cast<int>((line - y0 - first - 0.1) / kRoomCell + 0.1);
        for (int j = 0; j < most; ++j) {
            const std::size_t own = static_cast<std::size_t>(j == 0 ? side : 99);
            const std::string what = own < part.sideRow.size() ? part.sideRow[own] : choose(part.side, rng);
            const double y = y0 + first + kRoomCell * 0.98 * (j + 0.5);
            if (!what.empty()) {
                put(what, side == 0 ? left + 0.1 : -left - 0.1, y, side == 0 ? 90.0 : -90.0, 0.97);
                inner[side] = kRoomShelf + 0.1;
            } else if (!part.hang.empty()) {
                put(choose(part.hang, rng), side == 0 ? left + 0.055 : -left - 0.055, y, side == 0 ? 90.0 : -90.0, 1.0);
            }
            if (!part.high.empty() && r.h >= kRoomTall) {
                put(choose(part.high, rng), side == 0 ? left + 0.055 : -left - 0.055, y, side == 0 ? 90.0 : -90.0, 1.0);
            }
        }
    }

    // ---- The counter, and who works there ------------------------------------------------------------------------------------------
    if (!part.counter.empty()) {
        const int staff = std::max(1, part.staff);
        const double run = r.w - 1.15;  // the rest is the way behind it, on the side of the inner door
        const int most = static_cast<int>(part.counter.size());
        const int n = std::clamp(static_cast<int>(std::lround(run / kRoomCell)), 1, most);
        const double one = std::min(run / n, kRoomCell * 1.15);
        const double x0 = left + 0.05;
        for (int i = 0; i < n; ++i) {
            put(part.counter[static_cast<std::size_t>(i)], x0 + one * (i + 0.5), line, 0.0, one / kRoomCell);
        }
        const double stand = (line + 0.35 + y1 - (behindAll ? kRoomShelf + 0.1 : 0.1)) * 0.5;
        for (int i = 0; i < staff; ++i) {
            e.person("keeper", x0 + one * n * (i + 0.5) / staff, stand, 0.02, 0.0, rng);
            out.people.back().from = trade.from;
            out.people.back().to = trade.to;
        }
        for (int i = 0; i < n && !part.guests.empty(); ++i) {
            e.person(part.guests.front(), x0 + one * (i + 0.5) + 0.4 * (rng.unit() - 0.5), line - 0.95, 0.02, 180.0, rng);
        }
    }

    // ---- The open floor --------------------------------------------------------------------------------------------------------------
    if (part.middle.empty()) {
        return;
    }
    const double x0 = left + inner[0] + 1.35;  // a way round, then half a table
    const double x1 = -left - inner[1] - 1.35;
    const double from = y0 + 1.6;
    const double to = line - (part.counter.empty() ? 1.4 : 2.2);
    const int cols = x1 - x0 < 0.0 ? 0 : 1 + static_cast<int>((x1 - x0) / part.step);
    const int rows = to - from < 0.0 ? 0 : 1 + static_cast<int>((to - from) / part.step);
    for (int j = 0; j < rows; ++j) {
        for (int i = 0; i < cols; ++i) {
            const double x = cols == 1 ? (x0 + x1) * 0.5 : x0 + (x1 - x0) * i / (cols - 1);
            const double y = rows == 1 ? (from + to) * 0.5 : from + (to - from) * j / (rows - 1);
            if (std::fabs(x - wayX) < r.halfDoor + 0.5 && y < y0 + 2.6) {
                continue;  // one steps in there
            }
            const std::string what = choose(part.middle, rng);
            if (what.empty()) {
                continue;
            }
            put(what, x, y, chance(rng, 0.5) ? 180.0 : 0.0, 1.0);
            if (!part.guests.empty()) {
                const std::string& does = part.guests[static_cast<std::size_t>(pick(rng, static_cast<int>(part.guests.size())))];
                const double side = chance(rng, 0.5) ? 1.0 : -1.0;
                e.person(does, x + side * 1.15, y, 0.02, side > 0.0 ? -90.0 : 90.0, rng);
            }
        }
    }
}

void roomFurnish(const Room& r, const RoomTrade& trade, const Rules& rules, Output& out, std::uint64_t seed) {
    Rng rng(seedFor(seed, "room." + r.house + "." + r.trade + std::to_string(static_cast<int>(r.x)) + "." + std::to_string(static_cast<int>(r.y))));
    Emit e(out, Frame(r.x, r.y, r.yaw));
    const int nx = std::max(1, static_cast<int>(std::lround(r.w / kRoomCell)));
    const int ny = std::max(1, static_cast<int>(std::lround(r.d / kRoomCell)));
    const double cw = r.w / nx;
    const double cd = r.d / ny;
    const double sx = cw / kRoomCell;
    const double sy = cd / kRoomCell;
    const double high = r.h / 3.2;
    const double left = -r.w * 0.5;
    const std::string kind = "_" + r.style;
    const double kelvin = r.trade == "clinic" || r.trade == "workshop" ? 4100.0 : r.style == "fine" ? 3200.0 : 3500.0;
    const double watts = trade.watts > 0.0 ? trade.watts : r.style == "fine" ? 120.0 : 70.0;
    const std::string floor = trade.floor.empty() ? "RM_Floor" + kind : trade.floor;
    const std::string wall = trade.walls.empty() ? "RM_Wall" + kind : trade.walls[static_cast<std::size_t>(pick(rng, static_cast<int>(trade.walls.size())))];
    const std::string wallDoor = wall == "RM_Wall_shed" ? "RM_WallDoor_shed" : "RM_WallDoor" + kind;
    const RoomPart& last = r.split > 0.0 ? trade.behind : trade;

    // ---- The shell ------------------------------------------------------------------------------------------------------------
    int staffDoor = -1;
    if (r.bare) {
        const int lamps = std::max(1, static_cast<int>(std::lround(r.w / 5.0)));
        for (int i = 0; i < lamps; ++i) {
            const double x = left + r.w * (i + 0.5) / lamps;
            const double y = r.d * 0.5 - (lamps > 1 ? 1.2 : 0.0);  // a barn's posts stand in the middle
            e.piece("RM_LampHung", x, y, r.h, rng).lit = 2.0f;
            e.light("indoor", x, y, r.h - 0.62, kelvin, watts);
        }
    } else {
        const int before = r.split > 0.0 ? static_cast<int>(std::lround(r.split / cd)) : ny;
        for (int j = 0; j < ny; ++j) {
            for (int i = 0; i < nx; ++i) {
                const double x = left + cw * (i + 0.5);
                const double y = cd * (j + 0.5);
                e.piece(floor, x, y, 0.0, rng, 0.0, sx, sy);
                const bool lamp = (i + (j < before ? j : j - before)) % 2 == 0;
                e.piece((lamp ? "RM_CeilLamp" : "RM_Ceil") + kind, x, y, r.h, rng, 0.0, sx, sy).lit = lamp ? 2.0f : 0.0f;  // 2: burns by day too
                if (lamp) {
                    e.light("indoor", x, y, r.h - 0.45, kelvin, watts);
                }
            }
        }
        const bool inBack = trade.innerDoor && last.counter.empty();
        staffDoor = nx > 1 ? pick(rng, nx) : 0;
        for (int i = 0; i < nx; ++i) {
            e.piece(i == staffDoor && inBack ? wallDoor : wall, left + cw * (i + 0.5), r.d, 0.0, rng, 0.0, sx, 1.0, high).lit = 2.0f;
        }
        staffDoor = inBack ? staffDoor : -1;
        for (int j = 0; j < ny; ++j) {
            const double y = cd * (j + 0.5);
            const bool door = j + 1 == ny && trade.innerDoor && !last.counter.empty();  // behind the counter
            e.piece(wall, left, y, 0.0, rng, 90.0, sy, 1.0, high).lit = 2.0f;
            e.piece(door ? wallDoor : wall, -left, y, 0.0, rng, -90.0, sy, 1.0, high).lit = 2.0f;
        }
    }
    if (!trade.sign.empty()) {
        const double at = r.doorX + (r.doorX > 0.0 ? -1.0 : 1.0) * (r.halfDoor + 0.3);
        e.piece(trade.sign, at, r.front > 1.0 ? -0.42 : -r.front - 0.02, std::min(3.0, r.h - 0.2), rng).lit = 1.0f;
    }
    if (r.split <= 0.0) {
        roomFill(r, trade, rules, trade, 0.0, r.d, r.doorX, staffDoor, e, out, rng);
        return;
    }
    // The wall between the two, with its doorway as far from the way in as it can be; nothing stands against it.
    const int way = nx > 1 ? (r.doorX > 0.0 ? 0 : nx - 1) : 0;
    for (int i = 0; i < nx; ++i) {
        const double x = left + cw * (i + 0.5);
        e.piece(i == way ? "RM_PartDoor" + kind : trade.part.empty() ? "RM_Part" + kind : trade.part, x, r.split, 0.0, rng, 0.0, sx, 1.0, high).lit = 2.0f;
        for (const double side : {-1.0, 1.0}) {  // pictures on both its faces
            const RoomPart& part = side < 0.0 ? static_cast<const RoomPart&>(trade) : trade.behind;
            const bool taken = side < 0.0 && (!trade.back.empty() || !trade.backRow.empty());  // the front room's things stand along it
            if (i != way && !taken && !part.hang.empty()) {
                e.piece(choose(part.hang, rng), x, r.split + side * 0.1, 0.0, rng, side < 0.0 ? 0.0 : 180.0).lit = 2.0f;
            }
            if (i != way && !part.high.empty() && r.h >= kRoomTall) {
                e.piece(choose(part.high, rng), x, r.split + side * 0.1, 0.0, rng, side < 0.0 ? 0.0 : 180.0).lit = 2.0f;
            }
        }
    }
    roomFill(r, trade, rules, trade, 0.0, r.split - 0.1, r.doorX, way, e, out, rng);
    roomFill(r, trade.behind, rules, trade, r.split + 0.1, r.d, left + cw * (way + 0.5), staffDoor, e, out, rng);
}

// A gangway from the door of a house in the water, straight out or to either side, to the nearest walk: how far it goes from its first
// point, both seen from the room. False: none is near.
bool roomGang(const Room& r, const RoomFront& front, const Output& out, Vec2& from, Vec2& to) {
    const Frame f(r.x, r.y, r.yaw);
    double best = kRoomGang;
    for (const Vec2 dir : {Vec2{0.0, -1.0}, Vec2{-1.0, 0.0}, Vec2{1.0, 0.0}}) {
        const Vec2 start{r.doorX, -r.front - 0.8};
        for (const auto& [mesh, list] : out.pieces) {
            if (std::find(front.walks.begin(), front.walks.end(), roomBase(mesh)) == front.walks.end()) {
                continue;
            }
            for (const Instance& i : list) {
                const Vec2 p = roomInside(f, static_cast<double>(i.x), static_cast<double>(i.y));
                if (std::fabs(p.x - start.x) > kRoomGang + 4.0 || std::fabs(p.y - start.y) > kRoomGang + 4.0) {
                    continue;
                }
                const double a = (static_cast<double>(i.yaw) - r.yaw) / kDeg;
                for (double far = 0.0; far < best; far += 0.25) {
                    const double dx = start.x + dir.x * far - p.x;
                    const double dy = start.y + dir.y * far - p.y;
                    if (std::fabs(dx * std::cos(a) + dy * std::sin(a)) < 3.0 && std::fabs(-dx * std::sin(a) + dy * std::cos(a)) < 1.0) {
                        best = far;
                        from = start;
                        to = {start.x + dir.x * far, start.y + dir.y * far};
                    }
                }
            }
        }
    }
    return best < kRoomGang;
}

void roomLayGang(const Room& r, const RoomFront& front, Output& out, std::uint64_t seed) {
    Vec2 from;
    Vec2 to;
    if (!roomGang(r, front, out, from, to)) {
        return;
    }
    const Frame f(r.x, r.y, r.yaw);
    const auto lay = [&](Vec2 a, Vec2 b) {
        const double len = std::hypot(b.x - a.x, b.y - a.y);
        if (len < 0.3) {
            return;
        }
        Rng rng(seedFor(seed, "gang." + std::to_string(static_cast<int>(r.x)) + "." + std::to_string(static_cast<int>(r.y))));
        Emit e(out, f);
        const int n = std::max(1, static_cast<int>(std::lround(len / 3.0)));
        const double yaw = std::atan2(b.y - a.y, b.x - a.x) * kDeg;
        for (int k = 0; k < n; ++k) {
            const double t = (k + 0.5) / n;
            e.piece(front.gang, a.x + (b.x - a.x) * t, a.y + (b.y - a.y) * t, 0.0, rng, yaw, len / n / 3.0);
        }
        out.ribbons.push_back({"PLANKS", 1.9f, 1, {f.at(a.x, a.y), f.at(b.x, b.y)}});
        // Boats, trees and stakes that were in its way.
        for (auto& [mesh, list] : out.pieces) {
            const std::string base = roomBase(mesh);
            if (base == front.gang || base == front.open || base.rfind("RM_", 0) == 0 || std::find(front.walks.begin(), front.walks.end(), base) != front.walks.end()) {
                continue;
            }
            std::erase_if(list, [&](const Instance& i) {
                const Vec2 p = roomInside(f, static_cast<double>(i.x), static_cast<double>(i.y));
                const double along = ((p.x - a.x) * (b.x - a.x) + (p.y - a.y) * (b.y - a.y)) / len;
                const double across = std::fabs((p.y - a.y) * (b.x - a.x) - (p.x - a.x) * (b.y - a.y)) / len;
                return i.z < 0.9f && along > -1.0 && along < len + 1.0 && across < 2.2;
            });
        }
    };
    lay({r.doorX, -r.front + 0.4}, {from.x, from.y - 0.9});
    lay(from, to);
}

}  // namespace

void openRooms(const std::vector<Commons>& squares, const Rules& rules, Output& out, std::uint64_t seed) {
    if (rules.roomAsks.empty() || rules.roomFronts.empty()) {
        return;
    }
    Vec2 square = rules.focus;
    const Commons* at = nullptr;
    for (const Commons& c : squares) {
        if (std::hypot(c.x - rules.focus.x, c.y - rules.focus.y) < kRoomSquare) {
            at = at == nullptr || (c.ringway && !at->ringway) ? &c : at;
        }
    }
    if (at != nullptr) {
        square = {at->x, at->y};
    }

    // ---- What could be opened ------------------------------------------------------------------------------------------------------
    std::vector<RoomBay> bays;
    for (const auto& [mesh, list] : out.pieces) {
        const auto front = rules.roomFronts.find(roomBase(mesh));
        for (std::size_t i = 0; front != rules.roomFronts.end() && i < list.size(); ++i) {
            const Instance& p = list[i];
            const double away = std::hypot(static_cast<double>(p.x) - square.x, static_cast<double>(p.y) - square.y);
            if (p.z < 0.5f && away < std::max(rules.roomReach, rules.roomSpread)) {
                bays.push_back({&front->second, mesh, i, static_cast<double>(p.x), static_cast<double>(p.y), static_cast<double>(p.yaw), front->second.wide * std::fabs(static_cast<double>(p.sx)), away});
            }
        }
    }
    std::sort(bays.begin(), bays.end(), [](const RoomBay& a, const RoomBay& b) { return a.away != b.away ? a.away < b.away : a.x != b.x ? a.x < b.x : a.y < b.y; });
    std::vector<RoomHouse> houses;
    for (const Block& b : out.blocks) {
        houses.push_back({b.id, Frame(b.x, b.y, b.yaw), b.w, b.d, kArcadeDeep + 3.4, b.rule});
    }
    for (const Lot& l : out.lots) {
        if (l.kind != LotKind::Far && l.kind != LotKind::Estate) {  // a row's houses are among the blocks
            const Vec2 mid = Frame(l.x, l.y, l.yaw).at(l.w * 0.5, l.d * 0.5);
            houses.push_back({l.id, Frame(mid.x, mid.y, l.yaw), static_cast<double>(l.w), static_cast<double>(l.d), kRoomSide, l.building});
        }
    }
    const auto houseOf = [&](const Vec2& p) -> const RoomHouse* {
        for (const RoomHouse& h : houses) {
            const Vec2 q = roomInside(h.f, p.x, p.y);
            if (std::fabs(q.x) < h.w * 0.5 && std::fabs(q.y) < h.d * 0.5) {
                return &h;
            }
        }
        return nullptr;
    };

    // From its door one comes to a street: some houses of a works look on nothing but the back of the next.
    const auto toStreet = [&](const RoomBay& b) {
        const Frame f(b.x, b.y, b.yaw);
        for (double far = 1.5; far <= kRoomToStreet; far += 1.5) {
            const Vec2 p = f.at(0.0, -far);
            for (const Ribbon& r : out.ribbons) {
                for (std::size_t i = 1; i < r.points.size(); ++i) {
                    const Vec2 a = r.points[i - 1];
                    const Vec2 to{r.points[i].x - a.x, r.points[i].y - a.y};
                    const double t = std::clamp(((p.x - a.x) * to.x + (p.y - a.y) * to.y) / std::max(1.0e-6, to.x * to.x + to.y * to.y), 0.0, 1.0);
                    if (std::hypot(a.x + to.x * t - p.x, a.y + to.y * t - p.y) < static_cast<double>(r.width) * 0.5) {
                        return true;
                    }
                }
            }
            if (far > 3.0 && houseOf(p) != nullptr) {
                return false;
            }
        }
        return false;
    };

    // ---- One room after the other, the most important first ------------------------------------------------------------------------
    std::set<std::pair<std::string, std::size_t>> opened;
    // Its door, and whether it stands clear of the rooms there are.
    const auto clear = [&](const Room& room, const RoomTrade& trade) {
        const double apart = trade.apart > 0.0 ? trade.apart : rules.roomApart;
        const Box box = roomBox(room, kRoomWall);
        const Vec2 way = Frame(room.x, room.y, room.yaw).at(room.doorX, -room.front);
        const Vec2 step = Frame(room.x, room.y, room.yaw).at(room.doorX, -room.front - 2.5);
        if (roomBehindShed(Box::fromCentre(step.x, step.y, room.yaw, room.halfDoor + 0.6, 2.3), out)) {
            return false;
        }
        return std::none_of(out.rooms.begin(), out.rooms.end(), [&](const Room& r) {
            const Vec2 other = Frame(r.x, r.y, r.yaw).at(r.doorX, -r.front);
            return std::hypot(other.x - way.x, other.y - way.y) < apart || roomBox(r, kRoomWall).overlaps(box, 0.1);
        });
    };
    const auto fit = [&](const RoomTrade& trade, std::size_t first, Room& room, std::vector<std::size_t>& taken) {
        const RoomBay& from = bays[first];
        const Frame f(from.x, from.y, from.yaw);
        if (from.away > (trade.spread ? rules.roomSpread : rules.roomReach) ||
            (!from.front->trades.empty() && std::find(from.front->trades.begin(), from.front->trades.end(), room.trade) == from.front->trades.end())) {
            return false;
        }
        if (from.front->whole) {
            const RoomFront& own = *from.front;
            const Vec2 p = f.at(own.shift, own.back);
            taken = {first};
            room.house = roomBase(from.mesh) + "." + std::to_string(from.at);
            room.style = own.style;
            room.x = p.x;
            room.y = p.y;
            room.yaw = from.yaw;
            room.w = own.wide;
            room.d = own.deep;
            room.h = own.high;
            room.doorX = own.doorX;
            room.halfDoor = own.halfDoor;
            room.front = own.porch;
            room.bare = true;
            Vec2 a;
            Vec2 b;
            return own.wide >= trade.wide && own.deep >= trade.deep && clear(room, trade) && (own.gang.empty() || roomGang(room, own, out, a, b));
        }
        const RoomHouse* const house = houseOf(f.at(0.0, from.front->back + 1.0));
        if (house == nullptr || (trade.lot.empty() ? !toStreet(from) : house->type != trade.lot)) {  // a palace's forecourt is as good as a street
            return false;
        }
        const double turn = roomTurn(from.yaw - house->f.yaw);
        const double quarter = std::round(turn / 90.0);
        if (std::fabs(turn - 90.0 * quarter) > 0.2) {
            return false;
        }
        const bool along = std::fabs(std::fmod(quarter, 2.0)) < 0.5;  // it looks out of the front or the back
        const Vec2 mid = roomInside(f, house->f.x, house->f.y);       // the house's middle, seen from the bay
        const double halfW = (along ? house->w : house->d) * 0.5 - house->rim;
        const double halfD = (along ? house->d : house->w) * 0.5 - house->rim;
        taken = {first};
        double x0 = -from.wide * 0.5;
        double x1 = from.wide * 0.5;
        for (bool grew = true; grew && x1 - x0 < trade.wide + 0.3;) {
            grew = false;
            for (std::size_t k = 0; k < bays.size() && !grew; ++k) {
                const RoomBay& b = bays[k];
                const Vec2 p = roomInside(f, b.x, b.y);
                if (b.used || b.front->open != from.front->open || std::fabs(roomTurn(b.yaw - from.yaw)) > 0.2 || std::fabs(p.y) > 0.1 ||
                    std::find(taken.begin(), taken.end(), k) != taken.end()) {
                    continue;
                }
                const bool right = std::fabs(p.x - b.wide * 0.5 - x1) < 0.15 && x1 + b.wide < mid.x + halfW + kRoomShrink;
                const bool before = std::fabs(p.x + b.wide * 0.5 - x0) < 0.15 && x0 - b.wide > mid.x - halfW - kRoomShrink;
                if (right || before) {
                    (right ? x1 : x0) += right ? b.wide : -b.wide;
                    taken.push_back(k);
                    grew = true;
                }
            }
        }
        const double a = std::max(x0 + 0.06, mid.x - halfW);
        const double b = std::min(x1 - 0.06, mid.x + halfW);
        const double deep = std::min({kRoomDeepest, std::max(trade.deep, kRoomLong * (b - a)), mid.y + halfD - from.front->back});
        if (a - x0 > kRoomShrink || x1 - b > kRoomShrink || b - a < trade.wide || deep < trade.deep) {
            return false;
        }
        const Vec2 p = f.at((a + b) * 0.5, from.front->back);
        room.house = house->id;
        room.style = from.front->style;
        room.x = p.x;
        room.y = p.y;
        room.yaw = from.yaw;
        room.w = b - a;
        room.d = deep;
        room.h = from.front->high;
        room.front = from.front->back;
        // The way in is the middle bay's.
        double best = 1.0e9;
        for (const std::size_t k : taken) {
            const double door = roomInside(f, bays[k].x, bays[k].y).x + from.front->doorX - (a + b) * 0.5;
            if (std::fabs(door) < best) {
                best = std::fabs(door);
                room.doorX = door;
            }
        }
        room.halfDoor = from.front->halfDoor;
        if (trade.behindDeep > 0.0 && room.d >= trade.behindDeep + kRoomBefore) {  // the wall between the two stands on a line of the floor's squares
            const int ny = std::max(1, static_cast<int>(std::lround(room.d / kRoomCell)));
            const int behind = std::clamp(static_cast<int>(std::lround(trade.behindDeep * ny / room.d)), 1, ny);
            room.split = behind < ny ? room.d * (ny - behind) / ny : 0.0;
        }
        return clear(room, trade) && roomCoresFit(room, out);
    };
    std::vector<std::size_t> anyhow(bays.size());  // in no order, for what is spread over the district
    for (std::size_t i = 0; i < anyhow.size(); ++i) {
        anyhow[i] = i;
    }
    Rng shuffle(seedFor(seed, "rooms.spread"));
    for (std::size_t i = anyhow.size(); i > 1; --i) {
        std::swap(anyhow[i - 1], anyhow[static_cast<std::size_t>(pick(shuffle, static_cast<int>(i)))]);
    }
    int rounds = 0;
    for (const RoomAsk& q : rules.roomAsks) {
        rounds = std::max(rounds, q.count);
    }
    std::vector<std::pair<Room, const RoomTrade*>> made;
    for (int turn = 0; turn < 2 * rounds; ++turn) {
        const int round = turn % rounds;
        const bool late = turn >= rounds;
        for (const RoomAsk& q : rules.roomAsks) {
            const auto trade = rules.roomTrades.find(q.trade);
            if (round >= q.count || trade == rules.roomTrades.end() || trade->second.late != late) {
                continue;
            }
            for (std::size_t k = 0; k < bays.size(); ++k) {
                const std::size_t i = trade->second.spread ? anyhow[k] : k;
                Room room;
                room.trade = q.trade;
                std::vector<std::size_t> taken;
                if (bays[i].used || !fit(trade->second, i, room, taken)) {
                    continue;
                }
                for (const std::size_t t : taken) {
                    bays[t].used = true;
                    opened.insert({bays[t].mesh, bays[t].at});
                }
                out.rooms.push_back(room);
                made.push_back({room, &trade->second});
                break;
            }
        }
    }

    // ---- Build them ------------------------------------------------------------------------------------------------------------------
    std::map<std::string, std::vector<Instance>> fronts;
    for (const auto& [mesh, i] : opened) {
        const std::size_t cut = mesh.find('@');
        const std::string finish = cut == std::string::npos ? std::string() : mesh.substr(cut);
        Instance p = out.pieces[mesh][i];
        p.lit = 1.0f;
        fronts[rules.roomFronts.at(roomBase(mesh)).open + finish].push_back(p);
    }
    for (auto it = opened.rbegin(); it != opened.rend(); ++it) {  // from the back, so that the numbers stay right
        std::vector<Instance>& list = out.pieces[it->first];
        list.erase(list.begin() + static_cast<std::ptrdiff_t>(it->second));
    }
    for (auto& [mesh, list] : fronts) {
        std::vector<Instance>& to = out.pieces[mesh];
        to.insert(to.end(), list.begin(), list.end());
    }
    for (const auto& [room, trade] : made) {
        roomCutCores(room, out);
        roomClearWay(room, rules, out);
        roomFurnish(room, *trade, rules, out, seed);
        const auto whole = std::find_if(rules.roomFronts.begin(), rules.roomFronts.end(), [&](const auto& q) { return q.second.whole && room.house.rfind(q.first + ".", 0) == 0; });
        if (room.bare && whole != rules.roomFronts.end() && !whole->second.gang.empty()) {
            roomLayGang(room, whole->second, out, seed);
        }
    }
}

}  // namespace colony::district
