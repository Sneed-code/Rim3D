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

struct RoomHouse {                      // a lot or a block as an oblong round its middle
    std::string id;
    Frame f;
    double w, d;
    double rim;                         // of its sides, taken by the bays there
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
        std::erase_if(list, [&](const Instance& i) { return (i.z < 0.9f && inWay(static_cast<double>(i.x), static_cast<double>(i.y))) || within(i); });
    }
    std::erase_if(out.people, [&](const Person& p) { return p.z < 0.9f && inWay(static_cast<double>(p.x), static_cast<double>(p.y)); });
}

void roomFurnish(const Room& r, const RoomTrade& trade, Output& out, std::uint64_t seed) {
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

    // ---- The shell ------------------------------------------------------------------------------------------------------------
    for (int j = 0; j < ny; ++j) {
        for (int i = 0; i < nx; ++i) {
            const double x = left + cw * (i + 0.5);
            const double y = cd * (j + 0.5);
            e.piece("RM_Floor" + kind, x, y, 0.0, rng, 0.0, sx, sy);
            const bool lamp = (i + j) % 2 == 0;
            e.piece((lamp ? "RM_CeilLamp" : "RM_Ceil") + kind, x, y, r.h, rng, 0.0, sx, sy).lit = lamp ? 2.0f : 0.0f;  // 2: burns by day too
            if (lamp) {
                e.light("indoor", x, y, r.h - 0.45, r.trade == "clinic" ? 4100 : r.style == "fine" ? 3200 : 3500, r.style == "fine" ? 120 : 70);
            }
        }
    }
    const int staffDoor = nx > 1 ? pick(rng, nx) : 0;
    for (int i = 0; i < nx; ++i) {
        e.piece((i == staffDoor && trade.counter.empty() ? "RM_WallDoor" : "RM_Wall") + kind, left + cw * (i + 0.5), r.d, 0.0, rng, 0.0, sx, 1.0, high);
    }
    for (int j = 0; j < ny; ++j) {
        const double y = cd * (j + 0.5);
        const bool door = j + 1 == ny && !trade.counter.empty();  // behind the counter
        e.piece("RM_Wall" + kind, left, y, 0.0, rng, 90.0, sy, 1.0, high);
        e.piece((door ? "RM_WallDoor" : "RM_Wall") + kind, -left, y, 0.0, rng, -90.0, sy, 1.0, high);
    }
    if (!trade.sign.empty()) {
        const double at = r.doorX + (r.doorX > 0.0 ? -1.0 : 1.0) * (r.halfDoor + 0.3);
        e.piece(trade.sign, at, r.front > 1.0 ? -0.42 : -r.front - 0.02, std::min(3.0, r.h - 0.2), rng).lit = 1.0f;
    }

    // ---- Along the walls ----------------------------------------------------------------------------------------------------------
    const double line = trade.counter.empty() ? r.d - kRoomShelf : r.d - trade.counterOut;  // where the customers' half ends
    for (int i = 0; i < nx && !trade.back.empty(); ++i) {
        if (trade.counter.empty() && i == staffDoor) {
            continue;
        }
        const std::string what = choose(trade.back, rng);
        if (!what.empty()) {
            e.piece(what, left + cw * (i + 0.5), r.d - 0.1, 0.0, rng, 0.0, sx * 0.97).lit = 2.0f;
        }
    }
    double inner[2] = {0.1, 0.1};  // what the side walls' things take of the floor
    for (int side = 0; side < 2 && !trade.side.empty(); ++side) {
        const int most = static_cast<int>((line - 0.9) / kRoomCell + 0.15);
        for (int j = 0; j < most; ++j) {
            const std::string what = choose(trade.side, rng);
            const double y = 0.75 + kRoomCell * 0.98 * (j + 0.5);
            if (!what.empty()) {
                e.piece(what, side == 0 ? left + 0.1 : -left - 0.1, y, 0.0, rng, side == 0 ? 90.0 : -90.0, 0.97).lit = 2.0f;
                inner[side] = kRoomShelf + 0.1;
            }
        }
    }

    // ---- The counter, and who works there ------------------------------------------------------------------------------------------
    const int staff = std::max(1, trade.staff);
    if (!trade.counter.empty()) {
        const double run = r.w - 1.15;  // the rest is the way behind it, on the side of the inner door
        const int most = static_cast<int>(trade.counter.size());
        const int n = std::clamp(static_cast<int>(std::lround(run / kRoomCell)), 1, most);
        const double one = std::min(run / n, kRoomCell * 1.15);
        const double x0 = left + 0.05;
        for (int i = 0; i < n; ++i) {
            e.piece(trade.counter[static_cast<std::size_t>(i)], x0 + one * (i + 0.5), line, 0.0, rng, 0.0, one / kRoomCell).lit = 2.0f;
        }
        const double stand = (line + 0.35 + r.d - (trade.back.empty() ? 0.1 : kRoomShelf + 0.1)) * 0.5;
        for (int i = 0; i < staff; ++i) {
            e.person("keeper", x0 + one * n * (i + 0.5) / staff, stand, 0.02, 0.0, rng);
        }
        for (int i = 0; i < n && !trade.guests.empty(); ++i) {
            e.person(trade.guests.front(), x0 + one * (i + 0.5) + 0.4 * (rng.unit() - 0.5), line - 0.95, 0.02, 180.0, rng);
        }
    } else {
        for (int i = 0; i < staff; ++i) {
            e.person("keeper", left + r.w * (i + 0.5) / staff, r.d - kRoomShelf - 0.7, 0.02, 0.0, rng);
        }
    }

    // ---- The open floor --------------------------------------------------------------------------------------------------------------
    if (trade.middle.empty()) {
        return;
    }
    const double x0 = left + inner[0] + 1.35;  // a way round, then half a table
    const double x1 = -left - inner[1] - 1.35;
    const double y0 = 1.6;
    const double y1 = line - (trade.counter.empty() ? 1.4 : 2.2);
    const int cols = x1 - x0 < 0.0 ? 0 : 1 + static_cast<int>((x1 - x0) / trade.step);
    const int rows = y1 - y0 < 0.0 ? 0 : 1 + static_cast<int>((y1 - y0) / trade.step);
    for (int j = 0; j < rows; ++j) {
        for (int i = 0; i < cols; ++i) {
            const double x = cols == 1 ? (x0 + x1) * 0.5 : x0 + (x1 - x0) * i / (cols - 1);
            const double y = rows == 1 ? (y0 + y1) * 0.5 : y0 + (y1 - y0) * j / (rows - 1);
            if (std::fabs(x - r.doorX) < r.halfDoor + 0.5 && y < 2.6) {
                continue;  // one steps in there
            }
            const std::string what = choose(trade.middle, rng);
            if (what.empty()) {
                continue;
            }
            e.piece(what, x, y, 0.0, rng, chance(rng, 0.5) ? 180.0 : 0.0).lit = 2.0f;
            if (!trade.guests.empty()) {
                const std::string& does = trade.guests[static_cast<std::size_t>(pick(rng, static_cast<int>(trade.guests.size())))];
                const double side = chance(rng, 0.5) ? 1.0 : -1.0;
                e.person(does, x + side * 1.15, y, 0.02, side > 0.0 ? -90.0 : 90.0, rng);
            }
        }
    }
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
            if (p.z < 0.5f && away < rules.roomReach) {
                bays.push_back({&front->second, mesh, i, static_cast<double>(p.x), static_cast<double>(p.y), static_cast<double>(p.yaw), front->second.wide * std::fabs(static_cast<double>(p.sx)), away});
            }
        }
    }
    std::sort(bays.begin(), bays.end(), [](const RoomBay& a, const RoomBay& b) { return a.away != b.away ? a.away < b.away : a.x != b.x ? a.x < b.x : a.y < b.y; });
    std::vector<RoomHouse> houses;
    for (const Block& b : out.blocks) {
        houses.push_back({b.id, Frame(b.x, b.y, b.yaw), b.w, b.d, kArcadeDeep + 3.4});
    }
    for (const Lot& l : out.lots) {
        if (l.kind != LotKind::Far && l.kind != LotKind::Estate) {  // a row's houses are among the blocks
            const Vec2 mid = Frame(l.x, l.y, l.yaw).at(l.w * 0.5, l.d * 0.5);
            houses.push_back({l.id, Frame(mid.x, mid.y, l.yaw), static_cast<double>(l.w), static_cast<double>(l.d), kRoomSide});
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
    const auto fit = [&](const RoomTrade& trade, std::size_t first, Room& room, std::vector<std::size_t>& taken) {
        const RoomBay& from = bays[first];
        const Frame f(from.x, from.y, from.yaw);
        const RoomHouse* const house = houseOf(f.at(0.0, from.front->back + 1.0));
        if (house == nullptr || !toStreet(from)) {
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
        const Box box = roomBox(room, kRoomWall);
        const Vec2 way = Frame(room.x, room.y, room.yaw).at(room.doorX, -room.front);
        for (const Room& r : out.rooms) {
            const Vec2 other = Frame(r.x, r.y, r.yaw).at(r.doorX, -r.front);
            if (std::hypot(other.x - way.x, other.y - way.y) < rules.roomApart || roomBox(r, kRoomWall).overlaps(box, 0.1)) {
                return false;
            }
        }
        return roomCoresFit(room, out);
    };
    int rounds = 0;
    for (const RoomAsk& q : rules.roomAsks) {
        rounds = std::max(rounds, q.count);
    }
    std::vector<std::pair<Room, const RoomTrade*>> made;
    for (int round = 0; round < rounds; ++round) {
        for (const RoomAsk& q : rules.roomAsks) {
            const auto trade = rules.roomTrades.find(q.trade);
            if (round >= q.count || trade == rules.roomTrades.end()) {
                continue;
            }
            for (std::size_t i = 0; i < bays.size(); ++i) {
                Room room;
                room.trade = q.trade;
                std::vector<std::size_t> taken;
                if (bays[i].used || !fit(trade->second, i, room, taken)) {
                    continue;
                }
                for (const std::size_t k : taken) {
                    bays[k].used = true;
                    opened.insert({bays[k].mesh, bays[k].at});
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
        roomFurnish(room, *trade, out, seed);
    }
}

}  // namespace colony::district
