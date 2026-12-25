// The colony's boats at work: holds, berths, courses, and a crew's day out fishing (docs/design/boats.md).
#include "ColonySim/Boats.h"

#include "ColonySim/Aircraft.h"
#include "ColonySim/Clock.h"
#include "ColonySim/Fighters.h"
#include "ColonySim/Fishing.h"
#include "ColonySim/Hash.h"
#include "ColonySim/Map.h"
#include "ColonySim/Random.h"
#include "ColonySim/Riding.h"
#include "ColonySim/Things.h"

#include <entt/entity/registry.hpp>

#include <algorithm>
#include <cmath>
#include <queue>

namespace colony {

namespace {

constexpr int kWayCell = 2;                 // metres a square of the grid the ways are found on
constexpr float kWayPi = 3.14159265358979f;
constexpr int kBoatStillSteps = 150;        // five seconds nowhere with the throttle open: back off
constexpr int kBoatBackSteps = 75;
constexpr int kBoatMaxTries = 6;
constexpr int64_t kBoatLongestWay = 9000;     // five minutes under way: it isn't getting there
constexpr int64_t kBoatRestSteps = 5400;    // after a trip that came to nothing
constexpr int kBoatUnloadSteps = 12;        // between two stacks going ashore
constexpr int kBoatFishFrom = 5;            // hours
constexpr int kBoatFishTo = 19;
constexpr int kBoatOutFrom = 16;            // no new trip from this hour

int boatHour(const GameTime& time) { return static_cast<int>((time.seconds % kSecondsPerDay) / kSecondsPerHour); }

void boatAdd(BoatGoods& goods, DefId item, int count) {
    for (auto& [def, n] : goods) {
        if (def == item) {
            n += count;
            return;
        }
    }
    goods.emplace_back(item, count);
}

}  // namespace

const char* boatTaskName(BoatTask task) {
    switch (task) {
        case BoatTask::None: return "None";
        case BoatTask::ToGround: return "ToGround";
        case BoatTask::Fishing: return "Fishing";
        case BoatTask::Home: return "Home";
        case BoatTask::SailTo: return "SailTo";
        case BoatTask::Leave: return "Leave";
        case BoatTask::ComeIn: return "ComeIn";
    }
    return "?";
}

BoatSystem::BoatSystem(const Map& map, Things& things, AircraftSystem& aircraft, RidingSystem& riding, FishingSystem& fishing,
                       const DefDatabase& defs, const GameTime& time)
    : map_(map), things_(things), aircraft_(aircraft), riding_(riding), fishing_(fishing), defs_(defs), time_(time) {}

BoatState* BoatSystem::get(uint32_t craft) {
    for (BoatState& b : boats_) {
        if (b.craft == craft) {
            return &b;
        }
    }
    return nullptr;
}

const BoatState* BoatSystem::find(uint32_t craft) const { return const_cast<BoatSystem*>(this)->get(craft); }

// One state for every boat of the colony's; what a lost boat carried is lost with it.
void BoatSystem::keepUp() {
    const auto afloat = [this](uint32_t craft) {
        const Aircraft* a = aircraft_.find(craft);
        return a != nullptr && a->phase != AircraftPhase::Wreck && a->phase != AircraftPhase::Crashing;
    };
    boats_.erase(std::remove_if(boats_.begin(), boats_.end(), [&](const BoatState& b) { return !afloat(b.craft); }), boats_.end());
    for (const Aircraft& a : aircraft_.all()) {
        const AircraftSpec* s = aircraft_.spec(a.def);
        if (s == nullptr || !s->boat || a.faction != kPlayerFaction || !afloat(a.id) || get(a.id) != nullptr) {
            continue;
        }
        BoatState b;
        b.craft = a.id;
        b.homeX = a.x;
        b.homeY = a.y;
        b.homeYaw = a.yaw;
        boats_.push_back(std::move(b));
    }
    std::sort(boats_.begin(), boats_.end(), [](const BoatState& l, const BoatState& r) { return l.craft < r.craft; });
}

// ---- The hold -----------------------------------------------------------------------------------

double BoatSystem::holdKg(const BoatState& b) const {
    double kg = 0.0;
    for (const auto& [item, count] : b.hold) {
        kg += defs_.get(item).number("stats.mass", 0.0) * count;
    }
    return kg;
}

bool BoatSystem::canStow(DefId item) const {
    if (!item.valid()) {
        return false;
    }
    const Def& d = defs_.get(item);
    return d.text("category") == "Item" && d.integer("stackLimit", 1) > 1;
}

int BoatSystem::roomFor(uint32_t craft, DefId item) const {
    const BoatState* b = find(craft);
    const Aircraft* a = b != nullptr ? aircraft_.find(craft) : nullptr;
    const AircraftSpec* s = a != nullptr ? aircraft_.spec(a->def) : nullptr;
    if (s == nullptr || !canStow(item)) {
        return 0;
    }
    const double each = std::max(0.001, defs_.get(item).number("stats.mass", 0.1));
    return std::max(0, static_cast<int>(std::floor((static_cast<double>(s->hold) - holdKg(*b)) / each + 1.0e-6)));
}

int BoatSystem::load(uint32_t craft, DefId item, int count) {
    BoatState* b = get(craft);
    const int in = std::min(count, roomFor(craft, item));
    if (b == nullptr || in <= 0) {
        return 0;
    }
    boatAdd(b->hold, item, in);
    for (size_t i = 0; i < b->wanted.size(); ++i) {
        if (b->wanted[i].first == item && (b->wanted[i].second -= in) <= 0) {
            b->wanted.erase(b->wanted.begin() + static_cast<std::ptrdiff_t>(i));
            break;
        }
    }
    return in;
}

bool BoatSystem::want(uint32_t craft, DefId item, int count, std::string& error) {
    BoatState* b = get(craft);
    if (b == nullptr) {
        error = "that is no boat of the colony's";
        return false;
    }
    if (!canStow(item) || count < 0 || count > 1000000) {
        error = "that can't go in a hold";
        return false;
    }
    b->wanted.erase(std::remove_if(b->wanted.begin(), b->wanted.end(), [&](const auto& w) { return w.first == item; }), b->wanted.end());
    if (count > 0) {
        b->wanted.emplace_back(item, count);
        b->unloading = false;
    }
    return true;
}

int BoatSystem::wantedOf(uint32_t craft, DefId item) const {
    const BoatState* b = find(craft);
    if (b == nullptr) {
        return 0;
    }
    for (const auto& [def, count] : b->wanted) {
        if (def == item) {
            return std::min(count, roomFor(craft, item));
        }
    }
    return 0;
}

void BoatSystem::setHold(uint32_t craft, BoatGoods goods) {
    keepUp();
    if (BoatState* b = get(craft)) {
        b->hold = std::move(goods);
    }
}

BoatGoods BoatSystem::emptyHold(uint32_t craft) {
    BoatGoods out;
    if (BoatState* b = get(craft)) {
        out.swap(b->hold);
    }
    return out;
}

bool BoatSystem::unload(uint32_t craft, std::string& error) {
    BoatState* b = get(craft);
    const Aircraft* a = b != nullptr ? aircraft_.find(craft) : nullptr;
    CellPos land;
    if (a == nullptr || b->hold.empty()) {
        error = "there is nothing in its hold";
        return false;
    }
    if (!aircraft_.boatLanding(*a, a->x, a->y, land)) {
        error = "bring it alongside a bank or a jetty first";
        return false;
    }
    b->unloading = true;
    b->wanted.clear();
    return true;
}

// ---- Orders -------------------------------------------------------------------------------------

void BoatSystem::begin(BoatState& b, BoatTask task) {
    b.task = task;
    b.still = 0;
    b.backing = 0;
    b.tries = 0;
    b.since = time_.steps;
    if (task == BoatTask::None) {
        b.route.clear();
        b.next = 0;
    }
}

bool BoatSystem::setWork(uint32_t craft, bool on) {
    BoatState* b = get(craft);
    if (b == nullptr) {
        return false;
    }
    b->work = on;
    if (!on && (b->task == BoatTask::ToGround || b->task == BoatTask::Fishing)) {
        const Aircraft* a = aircraft_.find(craft);
        goHome(*b, *a, *aircraft_.spec(a->def));
    }
    return true;
}

bool BoatSystem::sailTo(uint32_t craft, float x, float y, std::string& error) {
    keepUp();
    BoatState* b = get(craft);
    const Aircraft* a = b != nullptr ? aircraft_.find(craft) : nullptr;
    if (a == nullptr || a->rider == kNoEntity) {
        error = "nobody is at the helm";
        return false;
    }
    if (!std::isfinite(x) || !std::isfinite(y)) {
        error = "bad place";
        return false;
    }
    const AircraftSpec& s = *aircraft_.spec(a->def);
    if (!setCourse(*b, *a, s, x, y)) {
        error = "there is no way there by water";
        return false;
    }
    begin(*b, BoatTask::SailTo);
    return true;
}

bool BoatSystem::stop(uint32_t craft) {
    BoatState* b = get(craft);
    if (b == nullptr || b->task == BoatTask::Leave) {
        return false;
    }
    begin(*b, BoatTask::None);
    return true;
}

bool BoatSystem::openEdge(const AircraftSpec& s, float wayX, float wayY, float& x, float& y, float& yaw) const {
    const float w = static_cast<float>(map_.width());
    const float h = static_cast<float>(map_.height());
    const float in = s.length * 0.5f + 2.0f;
    const MapCoast& coast = map_.coast();
    if (!coast.on) {
        return false;  // no sea off this map
    }
    // Where a line from the middle that way meets the edge; the nearest open water to that, along the edge.
    const float len = std::max(1.0e-3f, std::sqrt(wayX * wayX + wayY * wayY));
    const float reach = std::min((w * 0.5f - in) / std::max(1.0e-3f, std::fabs(wayX / len)), (h * 0.5f - in) / std::max(1.0e-3f, std::fabs(wayY / len)));
    const float tx = w * 0.5f + wayX / len * reach;
    const float ty = h * 0.5f + wayY / len * reach;
    float best = 1.0e18f;
    const auto tryAt = [&](float px, float py, float inward) {
        const float d = (px - tx) * (px - tx) + (py - ty) * (py - ty);
        if (d < best && coast.at(px, py).s > 0.0f && aircraft_.boatFits(s, px, py, inward)) {
            best = d;
            x = px;
            y = py;
            yaw = inward;
        }
    };
    for (float t = in; t <= w - in; t += 3.0f) {
        tryAt(t, in, kWayPi * 0.5f);
        tryAt(t, h - in, -kWayPi * 0.5f);
    }
    for (float t = in; t <= h - in; t += 3.0f) {
        tryAt(in, t, 0.0f);
        tryAt(w - in, t, kWayPi);
    }
    return best < 1.0e17f;
}

bool BoatSystem::leave(uint32_t craft, std::string& error) {
    keepUp();
    BoatState* b = get(craft);
    const Aircraft* a = b != nullptr ? aircraft_.find(craft) : nullptr;
    if (a == nullptr || a->rider == kNoEntity) {
        error = "nobody is at the helm";
        return false;
    }
    const AircraftSpec& s = *aircraft_.spec(a->def);
    float x = 0.0f;
    float y = 0.0f;
    float yaw = 0.0f;
    const float midX = static_cast<float>(map_.width()) * 0.5f;
    const float midY = static_cast<float>(map_.height()) * 0.5f;
    if (!openEdge(s, a->x - midX, a->y - midY, x, y, yaw) || !setCourse(*b, *a, s, x, y)) {
        error = "there is no way out to sea from here";
        return false;
    }
    b->unloading = false;
    begin(*b, BoatTask::Leave);
    return true;
}

bool BoatSystem::comeIn(uint32_t craft, std::string& error) {
    keepUp();
    BoatState* b = get(craft);
    const Aircraft* a = b != nullptr ? aircraft_.find(craft) : nullptr;
    if (a == nullptr) {
        error = "no such boat";
        return false;
    }
    const AircraftSpec& s = *aircraft_.spec(a->def);
    // Every place it could lie with land beside it, the nearest to the middle of the map first.
    struct Berth {
        float d;
        float x;
        float y;
    };
    std::vector<Berth> berths;
    const float midX = static_cast<float>(map_.width()) * 0.5f;
    const float midY = static_cast<float>(map_.height()) * 0.5f;
    Aircraft probe = *a;
    for (int y = 1; y < map_.height(); y += 4) {
        for (int x = 1; x < map_.width(); x += 4) {
            if (!floats(s, x, y)) {
                continue;
            }
            // Land a hull's half and a step away, one of the four ways; the landing itself is looked for only then.
            const int out = static_cast<int>(std::ceil(s.beam * 0.5f)) + 2;
            bool near = false;
            for (const auto& [dx, dy] : {std::pair{out, 0}, std::pair{-out, 0}, std::pair{0, out}, std::pair{0, -out}}) {
                const CellPos c{x + dx, y + dy, 0};
                near = near || (map_.inBounds(c) && map_.walkable(c));
            }
            probe.x = static_cast<float>(x) + 0.5f;
            probe.y = static_cast<float>(y) + 0.5f;
            CellPos land;
            if (near && aircraft_.boatLanding(probe, probe.x, probe.y, land)) {
                const float dx = probe.x - midX;
                const float dy = probe.y - midY;
                berths.push_back(Berth{dx * dx + dy * dy, probe.x, probe.y});
            }
        }
    }
    std::sort(berths.begin(), berths.end(), [](const Berth& l, const Berth& r) { return l.d != r.d ? l.d < r.d : l.y != r.y ? l.y < r.y : l.x < r.x; });
    for (size_t i = 0, tried = 0; i < berths.size() && tried < 12; i += 1 + berths.size() / 40, ++tried) {
        if (setCourse(*b, *a, s, berths[i].x, berths[i].y)) {
            b->homeX = berths[i].x;
            b->homeY = berths[i].y;
            b->homeYaw = a->yaw;
            begin(*b, BoatTask::ComeIn);
            return true;
        }
    }
    error = "there is nowhere to land from the sea";
    return false;
}

// ---- Ways over the water ------------------------------------------------------------------------

// Whether a hull this wide can lie on a cell, whichever way it points along its course.
bool BoatSystem::floats(const AircraftSpec& s, int x, int y) const {
    const int r = static_cast<int>(std::ceil(s.beam * 0.5f + 0.3f));
    for (int dy = -r; dy <= r; ++dy) {
        for (int dx = -r; dx <= r; ++dx) {
            if (dx * dx + dy * dy > r * r) {
                continue;
            }
            const CellPos c{x + dx, y + dy, 0};
            if (!map_.inBounds(c) || map_.hasDeck(c) || map_.passage(c) == Passage::Blocked ||
                map_.waterDepthAt(static_cast<float>(c.x) + 0.5f, static_cast<float>(c.y) + 0.5f) < s.draft + 0.05f) {
                return false;
            }
        }
    }
    return true;
}

std::vector<CellPos> BoatSystem::findWay(const AircraftSpec& s, float x0, float y0, float x1, float y1) const {
    const int w = map_.width() / kWayCell;
    const int h = map_.height() / kWayCell;
    std::vector<CellPos> way;
    if (w <= 0 || h <= 0) {
        return way;
    }
    std::vector<int8_t> open(static_cast<size_t>(w * h), -1);
    const auto isOpen = [&](int x, int y) {
        if (x < 0 || y < 0 || x >= w || y >= h) {
            return false;
        }
        int8_t& o = open[static_cast<size_t>(y * w + x)];
        if (o < 0) {
            o = floats(s, x * kWayCell + 1, y * kWayCell + 1) ? 1 : 0;
        }
        return o == 1;
    };
    // The nearest open square to a point: a boat at its berth lies closer to the bank than its course may.
    const auto snap = [&](float px, float py, int& ox, int& oy) {
        const int cx = static_cast<int>(px) / kWayCell;
        const int cy = static_cast<int>(py) / kWayCell;
        for (int ring = 0; ring <= 5; ++ring) {
            float best = 1.0e9f;
            for (int dy = -ring; dy <= ring; ++dy) {
                for (int dx = -ring; dx <= ring; ++dx) {
                    if (std::max(std::abs(dx), std::abs(dy)) != ring || !isOpen(cx + dx, cy + dy)) {
                        continue;
                    }
                    const float d = static_cast<float>(dx * dx + dy * dy);
                    if (d < best) {
                        best = d;
                        ox = cx + dx;
                        oy = cy + dy;
                    }
                }
            }
            if (best < 1.0e8f) {
                return true;
            }
        }
        return false;
    };
    int sx = 0;
    int sy = 0;
    int gx = 0;
    int gy = 0;
    if (!snap(x0, y0, sx, sy) || !snap(x1, y1, gx, gy)) {
        return way;
    }
    // A* in whole tenths, ties by square: the same way every time.
    std::vector<int32_t> cost(open.size(), INT32_MAX);
    std::vector<int32_t> from(open.size(), -1);
    const auto guess = [&](int x, int y) {
        const int dx = std::abs(x - gx);
        const int dy = std::abs(y - gy);
        return 10 * std::max(dx, dy) + 4 * std::min(dx, dy);
    };
    using Node = std::pair<int32_t, int32_t>;
    std::priority_queue<Node, std::vector<Node>, std::greater<Node>> next;
    const int start = sy * w + sx;
    const int goal = gy * w + gx;
    cost[static_cast<size_t>(start)] = 0;
    next.push({guess(sx, sy), start});
    while (!next.empty()) {
        const auto [f, at] = next.top();
        next.pop();
        const int x = at % w;
        const int y = at / w;
        const int32_t here = cost[static_cast<size_t>(at)];
        if (f > here + guess(x, y)) {
            continue;
        }
        if (at == goal) {
            break;
        }
        for (int dy = -1; dy <= 1; ++dy) {
            for (int dx = -1; dx <= 1; ++dx) {
                if ((dx == 0 && dy == 0) || !isOpen(x + dx, y + dy) || (dx != 0 && dy != 0 && (!isOpen(x + dx, y) || !isOpen(x, y + dy)))) {
                    continue;
                }
                // Along a bank only where it must: every shut square beside it costs a little.
                int shut = 0;
                for (const auto& [ex, ey] : {std::pair{1, 0}, std::pair{-1, 0}, std::pair{0, 1}, std::pair{0, -1}}) {
                    shut += isOpen(x + dx + ex, y + dy + ey) ? 0 : 1;
                }
                const int32_t c = here + (dx != 0 && dy != 0 ? 14 : 10) + shut * 6;
                const int to = (y + dy) * w + x + dx;
                if (c < cost[static_cast<size_t>(to)]) {
                    cost[static_cast<size_t>(to)] = c;
                    from[static_cast<size_t>(to)] = at;
                    next.push({c + guess(x + dx, y + dy), to});
                }
            }
        }
    }
    if (cost[static_cast<size_t>(goal)] == INT32_MAX) {
        return way;
    }
    std::vector<CellPos> cells;
    for (int at = goal; at >= 0; at = from[static_cast<size_t>(at)]) {
        cells.push_back(CellPos{at % w * kWayCell + 1, at / w * kWayCell + 1, 0});
    }
    std::reverse(cells.begin(), cells.end());
    // Straight runs instead of steps: on to the furthest square seen with clear water all the way.
    const auto clear = [&](CellPos a, CellPos b) {
        const float dx = static_cast<float>(b.x - a.x);
        const float dy = static_cast<float>(b.y - a.y);
        const int n = static_cast<int>(std::ceil(std::sqrt(dx * dx + dy * dy)));
        for (int i = 1; i < n; ++i) {
            const float t = static_cast<float>(i) / static_cast<float>(n);
            const int px = static_cast<int>(static_cast<float>(a.x) + dx * t) / kWayCell;
            const int py = static_cast<int>(static_cast<float>(a.y) + dy * t) / kWayCell;
            if (!isOpen(px, py)) {
                return false;
            }
        }
        return true;
    };
    for (size_t i = 0; i < cells.size();) {
        way.push_back(cells[i]);
        size_t far = i + 1;
        for (size_t k = i + 2; k < cells.size() && k < i + 60; ++k) {
            if (clear(cells[i], cells[k])) {
                far = k;
            }
        }
        i = far;
    }
    return way;
}

bool BoatSystem::setCourse(BoatState& b, const Aircraft& a, const AircraftSpec& s, float x, float y) {
    std::vector<CellPos> way = findWay(s, a.x, a.y, x, y);
    if (way.empty()) {
        return false;
    }
    b.route = std::move(way);
    b.next = b.route.size() > 1 ? 1u : 0u;
    b.goalX = x;
    b.goalY = y;
    if (!aircraft_.boatFits(s, x, y, std::atan2(y - a.y, x - a.x))) {
        // The very spot is too near the bank: as near as its course goes.
        b.goalX = static_cast<float>(b.route.back().x) + 0.5f;
        b.goalY = static_cast<float>(b.route.back().y) + 0.5f;
    }
    return true;
}

// Holds still in the water with the engine idling.
void BoatSystem::hold(const Aircraft& a) {
    AircraftInput in;
    in.steerYaw = a.yaw;
    in.up = -1.0f;  // anchor down: a river would carry it off its ground while they fish
    in.step = time_.steps;
    std::string ignored;
    aircraft_.pilot(a.rider, in, ignored);
}

bool BoatSystem::follow(BoatState& b, const Aircraft& a, const AircraftSpec& s) {
    AircraftInput in;
    in.steerYaw = a.yaw;
    in.step = time_.steps;
    std::string ignored;
    if (b.backing > 0) {
        --b.backing;
        in.fx = -std::cos(a.yaw) * 0.8f;
        in.fy = -std::sin(a.yaw) * 0.8f;
        aircraft_.pilot(a.rider, in, ignored);
        return false;
    }
    const float near = std::max(1.6f, s.length * 0.35f);
    float x = b.goalX;
    float y = b.goalY;
    while (b.next + 1 < b.route.size()) {
        x = static_cast<float>(b.route[b.next].x) + 0.5f;
        y = static_cast<float>(b.route[b.next].y) + 0.5f;
        if ((x - a.x) * (x - a.x) + (y - a.y) * (y - a.y) > near * near) {
            break;
        }
        ++b.next;
    }
    const bool last = b.next + 1 >= b.route.size();
    if (last) {
        x = b.goalX;
        y = b.goalY;
    }
    const float dx = x - a.x;
    const float dy = y - a.y;
    const float d = std::sqrt(dx * dx + dy * dy);
    const float speed = std::sqrt(a.vx * a.vx + a.vy * a.vy);
    // The longer it circles its berth, the sooner near is near enough.
    const float patience = std::min(4.0f, 1.0f + static_cast<float>(time_.steps - b.since) / 900.0f);
    if (last && d < std::max(1.2f, s.length * 0.2f) * patience) {
        hold(a);
        return speed < 0.5f;
    }
    float throttle = 1.0f;
    if (last) {
        throttle = std::clamp(d / (speed * 2.0f + s.length * 0.5f), 0.25f, 1.0f);
    }
    float off = std::fabs(std::atan2(dy, dx) - a.yaw);
    off = off > kWayPi ? 2.0f * kWayPi - off : off;
    if (off > 0.8f) {
        throttle = std::min(throttle, 0.5f);  // round first, then on
    }
    in.fx = dx / std::max(0.01f, d) * throttle;
    in.fy = dy / std::max(0.01f, d) * throttle;
    aircraft_.pilot(a.rider, in, ignored);
    b.still = speed < 0.15f ? b.still + 1 : 0;
    if (b.still > kBoatStillSteps) {
        b.still = 0;
        ++b.tries;
        b.backing = kBoatBackSteps;
        const std::vector<CellPos> way = findWay(s, a.x, a.y, b.goalX, b.goalY);
        if (!way.empty()) {
            b.route = way;
            b.next = way.size() > 1 ? 1u : 0u;
        }
    }
    return false;
}

// ---- Fishing trips ------------------------------------------------------------------------------

bool BoatSystem::pickGround(const Aircraft& a, const AircraftSpec& s, float& x, float& y) const {
    const float deep = std::max(0.8f, s.draft + 0.25f);
    const auto good = [&](float px, float py) {
        const CellPos c{static_cast<int>(std::floor(px)), static_cast<int>(std::floor(py)), 0};
        return fishing_.bodyAt(c) >= 0 && map_.waterDepthAt(px, py) >= deep && static_cast<double>(fishing_.densityAt(c)) > fishing_.keepAt(c) &&
               floats(s, c.x, c.y);
    };
    const std::vector<FishShoal> shoals = fishing_.shoals(time_.seconds);
    float best = 1.0e18f;
    for (const FishingZone& z : fishing_.zones()) {
        if (!z.on) {
            continue;
        }
        for (const FishShoal& shoal : shoals) {
            const CellPos c{static_cast<int>(shoal.x), static_cast<int>(shoal.y), 0};
            const float d = (shoal.x - a.x) * (shoal.x - a.x) + (shoal.y - a.y) * (shoal.y - a.y);
            if (z.rect.contains(c) && d < best && good(shoal.x, shoal.y)) {
                best = d;
                x = shoal.x;
                y = shoal.y;
            }
        }
    }
    if (best < 1.0e17f) {
        return true;
    }
    for (const FishingZone& z : fishing_.zones()) {
        if (!z.on) {
            continue;
        }
        uint64_t h = splitMix64((static_cast<uint64_t>(a.id) << 32) ^ (static_cast<uint64_t>(z.id) << 16) ^
                                static_cast<uint64_t>(time_.seconds / (3 * kSecondsPerHour)));
        for (int i = 0; i < 48; ++i) {
            h = splitMix64(h);
            const float px = static_cast<float>(z.rect.minX + static_cast<int>((h >> 8) % static_cast<uint64_t>(z.rect.sizeX))) + 0.5f;
            const float py = static_cast<float>(z.rect.minY + static_cast<int>((h >> 36) % static_cast<uint64_t>(z.rect.sizeY))) + 0.5f;
            if (good(px, py)) {
                x = px;
                y = py;
                return true;
            }
        }
    }
    return false;
}

bool BoatSystem::wantsCrew(uint32_t craft) const {
    const BoatState* b = find(craft);
    const Aircraft* a = b != nullptr ? aircraft_.find(craft) : nullptr;
    const AircraftSpec* s = a != nullptr ? aircraft_.spec(a->def) : nullptr;
    if (s == nullptr || !b->work || b->task != BoatTask::None || b->unloading || !b->wanted.empty() || a->rider != kNoEntity ||
        a->phase != AircraftPhase::Parked || a->hp < 0.5f * s->maxHp || a->tilt > 0.15f) {
        return false;
    }
    const int hour = boatHour(time_);
    const float fuel = aircraft_.fuelShare(*a);
    if (hour < kBoatFishFrom || hour >= kBoatOutFrom || (fuel >= 0.0f && fuel < 0.3f) || holdKg(*b) > 0.5 * static_cast<double>(s->hold) ||
        (b->tries > 0 && time_.steps - b->since < kBoatRestSteps) || (links_.danger && links_.danger())) {
        return false;
    }
    float x = 0.0f;
    float y = 0.0f;
    return pickGround(*a, *s, x, y);
}

bool BoatSystem::startTrip(uint32_t craft) {
    keepUp();
    BoatState* b = get(craft);
    const Aircraft* a = b != nullptr ? aircraft_.find(craft) : nullptr;
    if (a == nullptr || a->rider == kNoEntity) {
        return false;
    }
    const AircraftSpec& s = *aircraft_.spec(a->def);
    float x = 0.0f;
    float y = 0.0f;
    b->homeX = a->x;
    b->homeY = a->y;
    b->homeYaw = a->yaw;
    if (!pickGround(*a, s, x, y) || !setCourse(*b, *a, s, x, y)) {
        begin(*b, BoatTask::None);
        b->tries = 1;  // not again for a while
        return false;
    }
    begin(*b, BoatTask::ToGround);
    return true;
}

std::vector<Entity> BoatSystem::crewOf(uint32_t craft) const {
    std::vector<Entity> crew;
    for (const auto [e, r] : things_.registry().view<const Rider>().each()) {
        if (r.craft == craft) {
            crew.push_back(e);
        }
    }
    std::sort(crew.begin(), crew.end());
    return crew;
}

bool BoatSystem::fishHere(uint32_t craft, std::string& error) {
    BoatState* b = get(craft);
    const Aircraft* a = b != nullptr ? aircraft_.find(craft) : nullptr;
    if (a == nullptr || a->rider == kNoEntity) {
        error = "nobody is at the helm";
        return false;
    }
    if (a->vx * a->vx + a->vy * a->vy > 2.25f) {
        error = "it goes too fast to fish from";
        return false;
    }
    const CellPos c{static_cast<int>(std::floor(a->x)), static_cast<int>(std::floor(a->y)), 0};
    if (fishing_.secondsPerFish(c, 1.0, time_.seconds) <= 0.0) {
        error = "nothing bites here";
        return false;
    }
    begin(*b, BoatTask::Fishing);
    return true;
}

void BoatSystem::fish(BoatState& b, const Aircraft& a, const AircraftSpec& s) {
    hold(a);
    const CellPos c{static_cast<int>(std::floor(a.x)), static_cast<int>(std::floor(a.y)), 0};
    const std::vector<Entity> crew = crewOf(b.craft);
    double rate = 0.0;
    for (const Entity e : crew) {
        const double each = links_.yield ? links_.yield(e) : 1.0;
        // Every half second is often enough to ask how they bite.
        const double seconds = fishing_.secondsPerFish(c, each, time_.seconds);
        if (seconds > 0.0) {
            rate += (links_.speed ? links_.speed(e) : 1.0) / seconds;
        }
        if (links_.learn) {
            links_.learn(e, fishing_.numbers().xpPerSecond * 15.0);
        }
    }
    const bool net = defs_.get(a.def).number("aircraft.boat.net", 0.0) > 0.0;
    const double haul = net ? defs_.get(a.def).number("aircraft.boat.net", 1.0) : 1.0;
    b.due += rate * haul * 15.0;
    const auto full = [&] { return holdKg(b) >= 0.95 * static_cast<double>(s.hold); };
    bool none = rate <= 0.0;
    while (b.due >= 1.0 && !full()) {
        b.due -= 1.0;
        const FishHaul got = fishing_.land(c, net ? FishGear::Net : FishGear::Line, 0.2, time_.seconds);
        if (!got.item.valid()) {
            none = true;
            break;
        }
        boatAdd(b.hold, got.item, got.count);
    }
    if (full() || none || static_cast<double>(fishing_.densityAt(c)) <= fishing_.keepAt(c)) {
        goHome(b, a, s);
    }
}

void BoatSystem::goHome(BoatState& b, const Aircraft& a, const AircraftSpec& s) {
    b.due = 0.0;
    if (things_.registry().all_of<PlayerControl>(a.rider)) {
        begin(b, BoatTask::None);  // the player steers it home, or not
        return;
    }
    if (setCourse(b, a, s, b.homeX, b.homeY)) {
        begin(b, BoatTask::Home);
    } else {
        begin(b, BoatTask::None);
    }
}

void BoatSystem::putAshore(BoatState& b, const Aircraft& a) {
    CellPos land;
    if (b.hold.empty() || !links_.drop || !aircraft_.boatLanding(a, a.x, a.y, land)) {
        b.unloading = false;
        return;
    }
    const auto [item, count] = b.hold.back();
    const int stack = std::max(1, static_cast<int>(defs_.get(item).integer("stackLimit", 75)));
    const int now = std::min(count, stack);
    links_.drop(item, now, land);
    if (now >= count) {
        b.hold.pop_back();
    } else {
        b.hold.back().second -= now;
    }
    b.unloading = !b.hold.empty();
}

// At its berth: the crew goes ashore and the catch after it.
void BoatSystem::arrive(BoatState& b, const Aircraft& a) {
    begin(b, BoatTask::None);
    b.unloading = !b.hold.empty();
    std::string ignored;
    for (const Entity e : crewOf(a.id)) {
        if (!things_.registry().all_of<PlayerControl>(e)) {
            riding_.dismount(e, ignored);
        }
    }
}

void BoatSystem::step() {
    keepUp();
    for (BoatState& b : boats_) {
        const Aircraft* a = aircraft_.find(b.craft);
        const AircraftSpec* s = a != nullptr ? aircraft_.spec(a->def) : nullptr;
        if (s == nullptr) {
            continue;
        }
        const bool turn = (time_.steps + b.craft * 7) % 15 == 0;
        if (b.unloading && (time_.steps + b.craft) % kBoatUnloadSteps == 0) {
            putAshore(b, *a);
        }
        if (b.task == BoatTask::None) {
            continue;
        }
        const entt::registry& reg = things_.registry();
        if (a->rider == kNoEntity || !reg.valid(a->rider)) {
            begin(b, BoatTask::None);
            continue;
        }
        const bool played = reg.all_of<PlayerControl>(a->rider);
        const bool steered = std::fabs(a->input.fx) > 0.05f || std::fabs(a->input.fy) > 0.05f;
        if (played && b.task != BoatTask::Leave && b.task != BoatTask::ComeIn && (b.task != BoatTask::Fishing || steered)) {
            begin(b, BoatTask::None);  // the player has the helm
            continue;
        }
        if (const Rider* r = reg.try_get<Rider>(a->rider); r == nullptr || r->boarding > 0) {
            continue;
        }
        const bool under = b.task == BoatTask::ToGround || b.task == BoatTask::Home;
        if (b.tries > kBoatMaxTries || (under && time_.steps - b.since > kBoatLongestWay)) {
            if (b.task == BoatTask::ToGround) {
                goHome(b, *a, *s);
            } else if (b.task != BoatTask::Leave) {
                // Stuck for good: ashore from where it lies, or swimming.
                arrive(b, *a);
                b.tries = 1;
                b.since = time_.steps;
                continue;
            } else {
                b.tries = 0;
            }
        }
        if (turn && !played && (b.task == BoatTask::ToGround || b.task == BoatTask::Fishing)) {
            bool back = boatHour(time_) >= kBoatFishTo || a->hp < 0.4f * s->maxHp || a->tilt > 0.3f || (links_.danger && links_.danger()) ||
                        (aircraft_.fuelShare(*a) >= 0.0f && aircraft_.fuelShare(*a) < 0.15f);
            for (const Entity e : crewOf(b.craft)) {
                back = back || (links_.wantsHome && links_.wantsHome(e));
            }
            if (back) {
                goHome(b, *a, *s);
                continue;
            }
        }
        switch (b.task) {
            case BoatTask::ToGround:
                if (follow(b, *a, *s)) {
                    begin(b, BoatTask::Fishing);
                }
                break;
            case BoatTask::Fishing:
                if (turn) {
                    fish(b, *a, *s);
                } else {
                    hold(*a);
                }
                break;
            case BoatTask::Home:
            case BoatTask::ComeIn:
                if (follow(b, *a, *s)) {
                    arrive(b, *a);
                }
                break;
            case BoatTask::SailTo:
                if (follow(b, *a, *s)) {
                    begin(b, BoatTask::None);
                }
                break;
            case BoatTask::Leave:
                if (!b.route.empty() && follow(b, *a, *s)) {
                    b.route.clear();  // at the edge: the sim takes it off the map
                } else if (b.route.empty()) {
                    hold(*a);
                }
                break;
            case BoatTask::None: break;
        }
    }
}

// ---- Saves --------------------------------------------------------------------------------------

std::vector<BoatSaved> BoatSystem::saved() const {
    std::vector<BoatSaved> out;
    for (const BoatState& b : boats_) {
        BoatSaved s;
        s.craft = b.craft;
        for (const auto& [item, count] : b.hold) {
            s.hold.emplace_back(defs_.get(item).defName(), count);
        }
        for (const auto& [item, count] : b.wanted) {
            s.wanted.emplace_back(defs_.get(item).defName(), count);
        }
        s.state = b;
        s.state.hold.clear();
        s.state.wanted.clear();
        out.push_back(std::move(s));
    }
    return out;
}

bool BoatSystem::restore(const std::vector<BoatSaved>& saved, std::string& error) {
    boats_.clear();
    for (const BoatSaved& s : saved) {
        BoatState b = s.state;
        b.craft = s.craft;
        const Aircraft* a = aircraft_.find(s.craft);
        const AircraftSpec* spec = a != nullptr ? aircraft_.spec(a->def) : nullptr;
        if (spec == nullptr || !spec->boat || get(s.craft) != nullptr || b.next > b.route.size()) {
            error = "the save file has a bad boat";
            return false;
        }
        for (const CellPos& c : b.route) {
            if (!map_.inBounds(c)) {
                error = "the save file has a boat's course off the map";
                return false;
            }
        }
        for (const auto& [name, count] : s.hold) {
            if (const DefId item = defs_.idOf("Things", name); item.valid() && count > 0) {
                boatAdd(b.hold, item, count);
            }
        }
        for (const auto& [name, count] : s.wanted) {
            if (const DefId item = defs_.idOf("Things", name); item.valid() && count > 0) {
                boatAdd(b.wanted, item, count);
            }
        }
        boats_.push_back(std::move(b));
    }
    return true;
}

void BoatSystem::hashState(StateHasher& h) const {
    h.add(static_cast<uint64_t>(boats_.size()));
    for (const BoatState& b : boats_) {
        h.add(b.craft);
        h.add(static_cast<int>(b.task));
        h.add(b.next);
        h.add(static_cast<uint64_t>(b.route.size()));
        h.add(static_cast<float>(b.due));
        h.add(b.work);
        h.add(b.unloading);
        for (const auto& [item, count] : b.hold) {
            h.add(static_cast<uint32_t>(item.value));
            h.add(count);
        }
        for (const auto& [item, count] : b.wanted) {
            h.add(static_cast<uint32_t>(item.value));
            h.add(count);
        }
    }
}

}  // namespace colony
