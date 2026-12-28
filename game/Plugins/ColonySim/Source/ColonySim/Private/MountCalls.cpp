// Calling your own mount, the ways it comes and goes on one map (docs/design/mount-calls.md). Whose it is, where it is kept and
// what is asked for is SimMountCalls.cpp.
#include "ColonySim/MountCalls.h"

#include "ColonySim/Aircraft.h"
#include "ColonySim/Animals.h"
#include "ColonySim/Clock.h"
#include "ColonySim/Combat.h"
#include "ColonySim/Cover.h"
#include "ColonySim/Defs.h"
#include "ColonySim/Events.h"
#include "ColonySim/Hash.h"
#include "ColonySim/Health.h"
#include "ColonySim/Husbandry.h"
#include "ColonySim/Map.h"
#include "ColonySim/Movement.h"
#include "ColonySim/Regions.h"
#include "ColonySim/Riding.h"
#include "ColonySim/Things.h"

#include <algorithm>
#include <cmath>
#include <functional>
#include <limits>
#include <queue>
#include <string>
#include <utility>

namespace colony {

namespace {

constexpr float kCallStepsPerSecond = static_cast<float>(kStepsPerRealSecondAt1x);
constexpr float kCallPi = 3.14159265358979f;
constexpr float kCallFar = std::numeric_limits<float>::max();
constexpr int kCallMostLooked = 40000;  // cells, for a way to one place
constexpr int kCallLookEvery = 6;        // steps, for others than the player
constexpr float kCallNearCell = 4.0f;    // a mount stood in a tight spot starts from open ground this near
constexpr float kCallPersonM = 1.1f;     // room beside its middle that somebody in the way takes up
constexpr float kCallFlat = 0.7f;        // of what its wheels can climb, a machine's way stays under this share
constexpr int kCallEvery = 3;            // cells between the places looked at for it to come from
constexpr int kCallStuckSteps = 45;
constexpr int kCallBackSteps = 40;
constexpr int kCallCrawlAfter = 90;      // steps behind somebody before it squeezes past
constexpr int kCallMaxTries = 4;

bool callSame(const CallRun& r, Entity animal, uint32_t craft) { return craft != 0 ? r.craft == craft : r.craft == 0 && r.animal == animal; }

float callDist(float ax, float ay, float bx, float by) { return std::sqrt((ax - bx) * (ax - bx) + (ay - by) * (ay - by)); }

float callAngleTo(float from, float to) {
    float d = to - from;
    while (d > kCallPi) {
        d -= 2.0f * kCallPi;
    }
    while (d < -kCallPi) {
        d += 2.0f * kCallPi;
    }
    return d;
}

void callTurnTo(float& hx, float& hy, float ux, float uy, float most) {
    float s = 0.0f;
    float c = 1.0f;
    rideSinCos(std::min(most, 1.5f), s, c);
    if (hx * ux + hy * uy >= c) {
        hx = ux;
        hy = uy;
        return;
    }
    const float side = hx * uy - hy * ux >= 0.0f ? s : -s;
    const float nx = hx * c - hy * side;
    const float ny = hy * c + hx * side;
    const float len = std::sqrt(nx * nx + ny * ny);
    hx = nx / len;
    hy = ny / len;
}

// The speed from which it can still stop within `d` metres.
float callStopSpeed(float brake, float d) { return std::sqrt(2.0f * brake * std::max(0.0f, d)); }

float callMiddle(int cell) { return static_cast<float>(cell) + 0.5f; }

// Metres of way left from (x, y) over the points from `next` on.
float callWayLeft(const CallRun& run, float x, float y) {
    float left = 0.0f;
    for (size_t i = run.next; i < run.way.size(); ++i) {
        left += callDist(x, y, run.way[i].first, run.way[i].second);
        x = run.way[i].first;
        y = run.way[i].second;
    }
    return left;
}

}  // namespace

// The cells round where a way starts, how far each is by the ground, and the next one on the way back.
struct MountCallSystem::Flood {
    int x0 = 0;
    int y0 = 0;
    int w = 0;
    int h = 0;
    std::vector<float> far;
    std::vector<int> back;  // -1: it starts here

    int at(int x, int y) const { return x < x0 || y < y0 || x >= x0 + w || y >= y0 + h ? -1 : (y - y0) * w + (x - x0); }
    CellPos cell(int i) const { return CellPos{x0 + i % w, y0 + i / w, 0}; }
};

MountCallRules MountCallRules::read(const DefDatabase& defs) {
    MountCallRules r;
    const Def* d = defs.find("Rules", "MountCallRules");
    if (d == nullptr) {
        return r;
    }
    const auto read = [&](const char* key, float& value, float least) {
        value = std::max(least, static_cast<float>(d->number(key, static_cast<double>(value))));
    };
    read("respawnSeconds", r.respawnSeconds, 0.0f);
    read("nearM", r.nearM, 5.0f);
    read("comeFrom", r.comeFrom, 5.0f);
    read("comeMin", r.comeMin, 5.0f);
    read("comeMax", r.comeMax, r.comeMin + 5.0f);
    read("openMin", r.openMin, 5.0f);
    read("stopAt", r.stopAt, 1.5f);
    read("besideM", r.besideM, r.stopAt);
    read("goneM", r.goneM, 5.0f);
    read("goneSeconds", r.goneSeconds, 1.0f);
    read("giveUpSeconds", r.giveUpSeconds, 5.0f);
    read("again", r.again, 2.0f);
    read("bikeSpeed", r.bikeSpeed, 2.0f);
    read("restBelow", r.restBelow, 0.0f);
    r.waitGameSeconds = std::max(0, static_cast<int>(d->integer("waitGameSeconds", r.waitGameSeconds)));
    return r;
}

MountCallSystem::MountCallSystem(Things& things, Map& map, HealthSystem& health, AnimalSystem& animals, AircraftSystem& aircraft,
                                 RidingSystem& riding, const DefDatabase& defs, const GameTime& time)
    : things_(things),
      map_(map),
      health_(health),
      animals_(animals),
      aircraft_(aircraft),
      riding_(riding),
      defs_(defs),
      time_(time),
      rules_(MountCallRules::read(defs)) {}

bool MountCallSystem::callable(const Def& def) { return (def.has("riding") && def.has("race")) || def.flag("callable"); }

CallRecord* MountCallState::find(uint32_t id) {
    for (CallRecord& r : records) {
        if (r.id == id && id != 0) {
            return &r;
        }
    }
    return nullptr;
}

// ---- Ways --------------------------------------------------------------------------------------

bool MountCallSystem::fits(float x, float y, float radius) const {
    return riding_.openCell(CellPos{static_cast<int>(std::floor(x)), static_cast<int>(std::floor(y)), 0}) && pawnFitsAt(map_, x, y, radius, 0) &&
           clearOfTrunks(map_, x, y, radius, 0);
}

bool MountCallSystem::sees(Entity caller, float x, float y) const {
    const Position* at = things_.registry().valid(caller) ? things_.registry().try_get<Position>(caller) : nullptr;
    if (at == nullptr) {
        return false;
    }
    Viewpoint eye;
    eye.x = at->x;
    eye.y = at->y;
    eye.level = at->level;
    Viewpoint there;
    there.x = x;
    there.y = y;
    return map_.cover().lineOfSight(eye, there);
}

std::vector<CellPos> MountCallSystem::besideCaller(Entity caller, float radius) const {
    std::vector<CellPos> spots;
    const Position& at = things_.registry().get<Position>(caller);
    const int cx = static_cast<int>(std::floor(at.x));
    const int cy = static_cast<int>(std::floor(at.y));
    for (int y = cy - 5; y <= cy + 5; ++y) {
        for (int x = cx - 5; x <= cx + 5; ++x) {
            const float px = callMiddle(x);
            const float py = callMiddle(y);
            const float d = callDist(px, py, at.x, at.y);
            if (d >= 1.5f + radius && d <= 4.6f && map_.inBounds(CellPos{x, y, 0}) && fits(px, py, radius) &&
                straightWalkIsClear(map_, at.x, at.y, px, py, 0.3f, 0)) {
                spots.push_back(CellPos{x, y, 0});
            }
        }
    }
    return spots;
}

void MountCallSystem::flood(const std::vector<CellPos>& from, float radius, float climb, bool inward, float far, Flood& out,
                            const std::pair<float, float>* goal) const {
    if (from.empty()) {
        return;
    }
    int minX = from.front().x;
    int minY = from.front().y;
    int maxX = minX;
    int maxY = minY;
    for (const CellPos& c : from) {
        minX = std::min(minX, c.x);
        minY = std::min(minY, c.y);
        maxX = std::max(maxX, c.x);
        maxY = std::max(maxY, c.y);
    }
    const int reach = static_cast<int>(far) + 1;
    out.x0 = std::max(0, minX - reach);
    out.y0 = std::max(0, minY - reach);
    out.w = std::min(map_.width() - 1, maxX + reach) - out.x0 + 1;
    out.h = std::min(map_.height() - 1, maxY + reach) - out.y0 + 1;
    const auto left = [&](int x, int y) {  // never more than what is really left
        return goal != nullptr ? callDist(callMiddle(x), callMiddle(y), goal->first, goal->second) : 0.0f;
    };
    const size_t cells = static_cast<size_t>(out.w) * static_cast<size_t>(out.h);
    out.far.assign(cells, kCallFar);
    out.back.assign(cells, -1);
    std::vector<int8_t> open(cells, -1);
    std::vector<uint8_t> done(cells, 0);
    int looked = 0;
    const auto isOpen = [&](int x, int y, int i) {
        int8_t& known = open[static_cast<size_t>(i)];
        if (known < 0) {
            known = fits(callMiddle(x), callMiddle(y), radius) ? 1 : 0;
        }
        return known > 0;
    };
    using Next = std::pair<float, int>;  // the nearest first, ties by cell
    std::priority_queue<Next, std::vector<Next>, std::greater<Next>> queue;
    for (const CellPos& c : from) {
        const int i = out.at(c.x, c.y);
        if (i >= 0 && isOpen(c.x, c.y, i)) {
            out.far[static_cast<size_t>(i)] = 0.0f;
            queue.push({left(c.x, c.y), i});
        }
    }
    static constexpr int kDx[8] = {1, 0, -1, 0, 1, -1, -1, 1};
    static constexpr int kDy[8] = {0, 1, 0, -1, 1, 1, -1, -1};
    while (!queue.empty()) {
        const int i = queue.top().second;
        queue.pop();
        const float d = out.far[static_cast<size_t>(i)];
        if (done[static_cast<size_t>(i)] != 0 || d > far) {
            continue;
        }
        done[static_cast<size_t>(i)] = 1;
        const CellPos c = out.cell(i);
        if (goal != nullptr && (left(c.x, c.y) < 0.75f || ++looked > kCallMostLooked)) {
            break;
        }
        const float here = climb > 0.0f ? map_.heightAt(callMiddle(c.x), callMiddle(c.y)) : 0.0f;
        for (int k = 0; k < 8; ++k) {
            const int nx = c.x + kDx[k];
            const int ny = c.y + kDy[k];
            const int n = out.at(nx, ny);
            const float step = k < 4 ? 1.0f : 1.41421356f;
            if (n < 0 || d + step >= out.far[static_cast<size_t>(n)] || !isOpen(nx, ny, n)) {
                continue;
            }
            if (k >= 4 && (!isOpen(c.x, ny, out.at(c.x, ny)) || !isOpen(nx, c.y, out.at(nx, c.y)))) {
                continue;  // not over a corner
            }
            if (climb > 0.0f) {
                const float up = map_.heightAt(callMiddle(nx), callMiddle(ny)) - here;
                if ((inward ? -up : up) > climb * step) {
                    continue;
                }
            }
            out.far[static_cast<size_t>(n)] = d + step;
            out.back[static_cast<size_t>(n)] = i;
            queue.push({d + step + left(nx, ny), n});
        }
    }
}

// The way between that cell and where the flood started, in the direction it is travelled, its corners cut where the ground lets it.
bool MountCallSystem::backTo(const Flood& f, int cell, bool inward, bool machine, float climb, std::vector<std::pair<float, float>>& way) const {
    if (cell < 0 || f.far[static_cast<size_t>(cell)] == kCallFar) {
        return false;
    }
    std::vector<std::pair<float, float>> points;
    for (int i = cell; i >= 0; i = f.back[static_cast<size_t>(i)]) {
        const CellPos c = f.cell(i);
        points.emplace_back(callMiddle(c.x), callMiddle(c.y));
    }
    if (!inward) {
        std::reverse(points.begin(), points.end());
    }
    Rider body;  // for the room it needs
    body.craft = machine ? 1u : 0u;
    body.mount = machine ? kNoEntity : static_cast<Entity>(0u);
    const auto straight = [&](size_t a, size_t b) {
        const auto [ax, ay] = points[a];
        const auto [bx, by] = points[b];
        if (!riding_.straightClear(body, ax, ay, bx, by)) {
            return false;
        }
        if (climb > 0.0f) {  // as gentle as the cells it was found over
            const float len = callDist(ax, ay, bx, by);
            const int parts = std::max(1, static_cast<int>(std::ceil(len)));
            float was = map_.heightAt(ax, ay);
            for (int k = 1; k <= parts; ++k) {
                const float t = static_cast<float>(k) / static_cast<float>(parts);
                const float now = map_.heightAt(ax + (bx - ax) * t, ay + (by - ay) * t);
                if (now - was > climb) {
                    return false;
                }
                was = now;
            }
        }
        return true;
    };
    way.clear();
    way.push_back(points.front());
    size_t at = 0;
    while (at + 1 < points.size()) {
        size_t next = at + 1;
        while (next + 1 < points.size() && next - at < 24 && straight(at, next + 1)) {
            ++next;
        }
        way.push_back(points[next]);
        at = next;
    }
    if (way.size() == 1) {
        way.push_back(way.front());
    }
    return true;
}

namespace {

// What a machine climbs, metres a metre; 0 for an animal: anything it can walk.
float callClimb(const AircraftSystem& aircraft, bool machine, DefId def) {
    const AircraftSpec* s = machine ? aircraft.spec(def) : nullptr;
    return s != nullptr ? kCallFlat * s->stepUp : 0.0f;
}

}  // namespace

bool MountCallSystem::wayIn(bool machine, DefId def, Entity caller, float viewX, float viewY, std::vector<std::pair<float, float>>& way) const {
    const float climb = callClimb(aircraft_, machine, def);
    const float radius = machine ? riding_.rules().craftRadius : riding_.rules().bodyRadius;
    Flood f;
    flood(besideCaller(caller, radius), radius, climb, true, rules_.comeMax, f);
    if (f.far.empty()) {
        return false;
    }
    const Position at = things_.registry().get<Position>(caller);
    const float view = std::sqrt(viewX * viewX + viewY * viewY);
    struct Place {
        float score;
        int cell;
        float away;
        float ahead;  // 1 where the caller looks, -1 behind
    };
    std::vector<Place> places;
    for (int i = 0; i < static_cast<int>(f.far.size()); ++i) {
        const float d = f.far[static_cast<size_t>(i)];
        const CellPos c = f.cell(i);
        if (d < rules_.comeMin || d > rules_.comeMax || c.x % kCallEvery != 0 || c.y % kCallEvery != 0 || map_.roof(c) != Roof::None) {
            continue;
        }
        const float dx = callMiddle(c.x) - at.x;
        const float dy = callMiddle(c.y) - at.y;
        const float away = std::max(0.01f, std::sqrt(dx * dx + dy * dy));
        if (away < rules_.comeMin) {
            continue;
        }
        const float ahead = view > 1.0e-3f ? (dx * viewX + dy * viewY) / (away * view) : 0.0f;
        places.push_back(Place{std::fabs(d - rules_.comeFrom) + 30.0f * std::max(0.0f, ahead - 0.2f), i, away, ahead});
    }
    std::sort(places.begin(), places.end(), [](const Place& a, const Place& b) { return a.score != b.score ? a.score < b.score : a.cell < b.cell; });
    // Hidden first; else open ground behind the caller's back; else as far off as it goes.
    const Place* open = nullptr;
    int looked = 0;
    for (const Place& p : places) {
        if (looked >= 600) {
            break;
        }
        ++looked;
        const CellPos c = f.cell(p.cell);
        if (!sees(caller, callMiddle(c.x), callMiddle(c.y))) {
            return backTo(f, p.cell, true, machine, climb, way);
        }
        if (p.away >= rules_.openMin && (open == nullptr || (p.ahead < 0.0f && open->ahead >= 0.0f))) {
            open = &p;
        }
    }
    return open != nullptr && backTo(f, open->cell, true, machine, climb, way);
}

bool MountCallSystem::wayFrom(bool machine, DefId def, Entity caller, float x, float y, std::vector<std::pair<float, float>>& way) const {
    const float radius = machine ? riding_.rules().craftRadius : riding_.rules().bodyRadius;
    const Position at = things_.registry().get<Position>(caller);
    return wayInto(machine, def, besideCaller(caller, radius), x, y, 40.0f + 1.6f * callDist(x, y, at.x, at.y), way);
}

bool MountCallSystem::wayTo(bool machine, DefId def, float x, float y, CellPos to, float near, std::vector<std::pair<float, float>>& way) const {
    const float radius = machine ? riding_.rules().craftRadius : riding_.rules().bodyRadius;
    const float tx = callMiddle(to.x);
    const float ty = callMiddle(to.y);
    std::vector<CellPos> spots;
    const int reach = static_cast<int>(near) + 1;
    for (int py = to.y - reach; py <= to.y + reach; ++py) {
        for (int px = to.x - reach; px <= to.x + reach; ++px) {
            const CellPos c{px, py, 0};
            if (callDist(callMiddle(px), callMiddle(py), tx, ty) <= near && map_.inBounds(c) && fits(callMiddle(px), callMiddle(py), radius) &&
                straightWalkIsClear(map_, tx, ty, callMiddle(px), callMiddle(py), 0.3f, 0)) {
                spots.push_back(c);
            }
        }
    }
    return wayInto(machine, def, spots, x, y, 30.0f + 1.4f * callDist(x, y, tx, ty), way);
}

bool MountCallSystem::wayInto(bool machine, DefId def, const std::vector<CellPos>& spots, float x, float y, float far, std::vector<std::pair<float, float>>& way) const {
    const float climb = callClimb(aircraft_, machine, def);
    const float radius = machine ? riding_.rules().craftRadius : riding_.rules().bodyRadius;
    const std::pair<float, float> goal{x, y};
    Flood f;
    flood(spots, radius, climb, true, far, f, &goal);
    if (f.far.empty()) {
        return false;
    }
    int best = -1;
    float bestD = kCallNearCell;
    const int cx = static_cast<int>(std::floor(x));
    const int cy = static_cast<int>(std::floor(y));
    const int reach = static_cast<int>(kCallNearCell) + 1;
    for (int py = cy - reach; py <= cy + reach; ++py) {
        for (int px = cx - reach; px <= cx + reach; ++px) {
            const int i = f.at(px, py);
            if (i < 0 || f.far[static_cast<size_t>(i)] == kCallFar) {
                continue;
            }
            const float d = callDist(callMiddle(px), callMiddle(py), x, y);
            if (d < bestD && straightWalkIsClear(map_, x, y, callMiddle(px), callMiddle(py), 0.3f, 0)) {
                bestD = d;
                best = i;
            }
        }
    }
    if (!backTo(f, best, true, machine, climb, way)) {
        return false;
    }
    if (bestD > 0.75f) {
        way.insert(way.begin(), {x, y});
    } else {
        way.front() = {x, y};
    }
    return true;
}

bool MountCallSystem::wayOut(bool machine, DefId def, Entity caller, float x, float y, std::vector<std::pair<float, float>>& way) const {
    const float climb = callClimb(aircraft_, machine, def);
    const float radius = machine ? riding_.rules().craftRadius : riding_.rules().bodyRadius;
    std::vector<CellPos> from;
    const int cx = static_cast<int>(std::floor(x));
    const int cy = static_cast<int>(std::floor(y));
    for (int ring = 0; ring <= static_cast<int>(kCallNearCell) && from.empty(); ++ring) {
        for (int py = cy - ring; py <= cy + ring; ++py) {
            for (int px = cx - ring; px <= cx + ring; ++px) {
                if (std::max(std::abs(px - cx), std::abs(py - cy)) == ring && map_.inBounds(CellPos{px, py, 0}) &&
                    fits(callMiddle(px), callMiddle(py), radius) && straightWalkIsClear(map_, x, y, callMiddle(px), callMiddle(py), 0.3f, 0)) {
                    from.push_back(CellPos{px, py, 0});
                }
            }
        }
    }
    Flood f;
    flood(from, radius, climb, false, rules_.comeMax, f);
    if (f.far.empty()) {
        return false;
    }
    const Position* const at = things_.registry().valid(caller) ? things_.registry().try_get<Position>(caller) : nullptr;
    struct Place {
        float score;
        int cell;
    };
    std::vector<Place> places;
    int farthest = -1;
    float most = 6.0f;
    for (int i = 0; i < static_cast<int>(f.far.size()); ++i) {
        const float d = f.far[static_cast<size_t>(i)];
        const CellPos c = f.cell(i);
        if (d == kCallFar || d < 6.0f || c.x % kCallEvery != 0 || c.y % kCallEvery != 0 || map_.roof(c) != Roof::None) {
            continue;
        }
        const float away = at != nullptr ? callDist(callMiddle(c.x), callMiddle(c.y), at->x, at->y) : d;
        if (away > most) {
            most = away;
            farthest = i;
        }
        if (away >= rules_.goneM + 2.0f) {
            places.push_back(Place{d, i});
        }
    }
    std::sort(places.begin(), places.end(), [](const Place& a, const Place& b) { return a.score != b.score ? a.score < b.score : a.cell < b.cell; });
    int looked = 0;
    for (const Place& p : places) {
        const CellPos c = f.cell(p.cell);
        if (++looked > 600) {
            break;
        }
        if (!sees(caller, callMiddle(c.x), callMiddle(c.y))) {
            return backTo(f, p.cell, false, machine, climb, way);
        }
    }
    return backTo(f, farthest, false, machine, climb, way);
}

// ---- Coming and going --------------------------------------------------------------------------

void MountCallSystem::start(CallRun run) {
    if (const auto old = std::find_if(state_.runs.begin(), state_.runs.end(), [&](const CallRun& r) { return callSame(r, run.animal, run.craft); });
        old != state_.runs.end()) {
        const CallRun was = std::move(*old);
        state_.runs.erase(old);
        letGo(was);
    }
    entt::registry& reg = things_.registry();
    run.next = 1;
    run.since = time_.steps;
    run.planAt = time_.steps + static_cast<int64_t>(kCallStepsPerSecond);
    if (const Position* at = reg.valid(run.caller) ? reg.try_get<Position>(run.caller) : nullptr) {
        run.aimedX = at->x;
        run.aimedY = at->y;
    }
    if (run.animal != kNoEntity) {
        animals_.wake(run.animal);
        Mover& mover = reg.get<Mover>(run.animal);
        const Position& pos = reg.get<Position>(run.animal);
        mover.path.clear();
        mover.next = 0;
        mover.fromX = pos.x;
        mover.fromY = pos.y;
        mover.hold = false;
        mover.metresPerStep = static_cast<float>(defs_.get(reg.get<Thing>(run.animal).def).number("stats.moveSpeed", 0.15));  // not at an amble
        reg.emplace_or_replace<Mount>(run.animal, Mount{kNoEntity});
        reg.emplace_or_replace<Called>(run.animal);
    }
    state_.runs.push_back(std::move(run));
    std::sort(state_.runs.begin(), state_.runs.end(), [](const CallRun& a, const CallRun& b) { return a.craft != b.craft ? a.craft < b.craft : a.animal < b.animal; });
}

void MountCallSystem::letGo(const CallRun& run) {
    entt::registry& reg = things_.registry();
    if (run.craft != 0) {
        aircraft_.driveAlone(run.craft, AircraftInput{}, false);
        return;
    }
    if (!reg.valid(run.animal) || !reg.all_of<Called>(run.animal)) {
        return;  // somebody got on
    }
    reg.remove<Called, Mount>(run.animal);
    if (Mover* mover = reg.try_get<Mover>(run.animal)) {
        mover->vx = 0.0f;
        mover->vy = 0.0f;
        mover->pace = 0.0f;
    }
    if (Animal* a = reg.try_get<Animal>(run.animal); a != nullptr && !health_.incapacitated(run.animal)) {
        a->mode = AnimalMode::Idle;
        a->until = time_.seconds;
        a->nextThink = time_.seconds;
        animals_.hold(run.animal, time_.seconds + (run.mount != 0 ? rules_.waitGameSeconds : riding_.rules().tripWaitSeconds));
        if (run.mount == 0) {
            return;
        }
        if (AnimalCare* care = reg.try_get<AnimalCare>(run.animal)) {
            care->hasHome = true;  // and when it has waited long enough it grazes round here
            care->home = cellOf(reg.get<Position>(run.animal));
        }
    }
}

void MountCallSystem::stop(uint32_t mount) {
    const auto it = std::find_if(state_.runs.begin(), state_.runs.end(), [&](const CallRun& r) { return r.mount == mount && mount != 0; });
    if (it != state_.runs.end()) {
        const CallRun run = std::move(*it);
        state_.runs.erase(it);
        letGo(run);
    }
}

const CallRun* MountCallSystem::run(uint32_t mount) const {
    const auto it = std::find_if(state_.runs.begin(), state_.runs.end(), [&](const CallRun& r) { return r.mount == mount && mount != 0; });
    return it != state_.runs.end() ? &*it : nullptr;
}

const CallRun* MountCallSystem::runOf(Entity animal, uint32_t craft) const {
    const auto it = std::find_if(state_.runs.begin(), state_.runs.end(), [&](const CallRun& r) { return callSame(r, animal, craft); });
    return it != state_.runs.end() ? &*it : nullptr;
}

// ---- Meeting somebody on their way ---------------------------------------------------------------

bool MountCallSystem::mayLook() {
    if (time_.steps < state_.askAt) {
        return false;
    }
    state_.askAt = time_.steps + kCallLookEvery;
    return true;
}

bool MountCallSystem::ask(Entity pawn, Entity animal, uint32_t craft, CellPos meet) {
    const entt::registry& reg = things_.registry();
    const Aircraft* const a = craft != 0 ? aircraft_.find(craft) : nullptr;
    const bool free = craft != 0 ? a != nullptr && a->rider == kNoEntity && a->phase == AircraftPhase::Parked
                                 : things_.spawned(animal) && reg.all_of<Animal, Mover, Posture, Health, Position, Thing>(animal) &&
                                       !reg.any_of<Mount, KnockedDown, Stunned>(animal) && !health_.incapacitated(animal);
    if (!free) {
        return false;
    }
    const float x = a != nullptr ? a->x : reg.get<Position>(animal).x;
    const float y = a != nullptr ? a->y : reg.get<Position>(animal).y;
    CallRun run;
    run.animal = craft != 0 ? kNoEntity : animal;
    run.craft = craft;
    run.caller = pawn;
    if (!map_.regions().canReach(meet, CellPos{static_cast<int>(std::floor(x)), static_cast<int>(std::floor(y)), 0}) ||
        !wayTo(craft != 0, a != nullptr ? a->def : reg.get<Thing>(animal).def, x, y, meet, 3.5f, run.way)) {
        return false;
    }
    start(std::move(run));
    return true;
}

bool MountCallSystem::asked(Entity pawn, Entity animal, uint32_t craft) const {
    for (const CallRun& r : state_.runs) {
        if (r.caller == pawn || callSame(r, animal, craft)) {
            return true;
        }
    }
    return false;
}

size_t MountCallSystem::meeting() const {
    size_t n = 0;
    for (const CallRun& r : state_.runs) {
        n += r.mount == 0 ? 1 : 0;
    }
    return n;
}

void MountCallSystem::arrived(const CallRun& run, std::vector<Event>& events, bool gaveUp) {
    if (run.leaving || run.mount == 0) {
        return;
    }
    Event e;
    e.type = EventType::MountCall;
    e.thing = run.caller;
    e.target = run.animal;
    e.count = static_cast<int>(run.mount);
    e.part = gaveUp ? 2 : 1;
    if (gaveUp) {
        e.message = run.craft != 0 ? "your motorcycle can't get any nearer" : "your mount can't get any nearer";
    }
    events.push_back(std::move(e));
}

// Metres to the nearest body in its way, `look` when there is none.
float MountCallSystem::clearAhead(const CallRun& run, float x, float y, float hx, float hy, float look) const {
    const entt::registry& reg = things_.registry();
    float nearest = look;
    for (const auto [e, health, pos] : reg.view<const Health, const Position>().each()) {
        if (e == run.animal || pos.level != 0 || health.dead) {
            continue;
        }
        const float dx = pos.x - x;
        const float dy = pos.y - y;
        const float along = dx * hx + dy * hy;
        if (along > 0.0f && along < nearest && std::fabs(dx * hy - dy * hx) < kCallPersonM) {
            nearest = along;
        }
    }
    return nearest;
}

bool MountCallSystem::replan(CallRun& run) {
    const entt::registry& reg = things_.registry();
    float x = 0.0f;
    float y = 0.0f;
    DefId def;
    if (run.craft != 0) {
        const Aircraft& a = *aircraft_.find(run.craft);
        x = a.x;
        y = a.y;
        def = a.def;
    } else {
        const Position& pos = reg.get<Position>(run.animal);
        x = pos.x;
        y = pos.y;
        def = reg.get<Thing>(run.animal).def;
    }
    std::vector<std::pair<float, float>> way;
    run.planAt = time_.steps + static_cast<int64_t>(kCallStepsPerSecond);
    if (run.mount == 0) {
        ++run.tries;  // whoever it was to meet walks on
        return false;
    }
    const Position& at = reg.get<Position>(run.caller);
    if (at.level != 0 || !(run.leaving ? wayOut(run.craft != 0, def, run.caller, x, y, way) : wayFrom(run.craft != 0, def, run.caller, x, y, way))) {
        ++run.tries;
        return false;
    }
    run.way = std::move(way);
    run.next = 1;
    run.aimedX = at.x;
    run.aimedY = at.y;
    return true;
}

// False: it is over (it is there, or it is on the ground).
bool MountCallSystem::stepAnimal(CallRun& run, std::vector<Event>& events) {
    entt::registry& reg = things_.registry();
    if (health_.incapacitated(run.animal)) {
        return false;
    }
    Position& pos = reg.get<Position>(run.animal);
    Mover& mover = reg.get<Mover>(run.animal);
    Posture& posture = reg.get<Posture>(run.animal);
    const RidingRules& ride = riding_.rules();
    const auto stand = [&] {
        run.pace = 0.0f;
        mover.vx = 0.0f;
        mover.vy = 0.0f;
        mover.pace = 0.0f;
    };
    if (reg.any_of<KnockedDown, Stunned>(run.animal)) {
        stand();
        return true;
    }
    const Position& caller = reg.get<Position>(run.caller);
    const float toCaller = callDist(pos.x, pos.y, caller.x, caller.y);
    while (run.next < run.way.size() && callDist(pos.x, pos.y, run.way[run.next].first, run.way[run.next].second) < std::max(0.15f, run.pace)) {
        ++run.next;
    }
    if (run.next >= run.way.size() || (!run.leaving && toCaller <= rules_.stopAt && sees(run.caller, pos.x, pos.y))) {
        stand();
        if (run.leaving) {
            return true;  // it waits there until it isn't seen
        }
        arrived(run, events, false);
        return false;
    }
    const float tx = run.way[run.next].first - pos.x;
    const float ty = run.way[run.next].second - pos.y;
    const float len = std::max(1.0e-4f, std::sqrt(tx * tx + ty * ty));
    const float ux = tx / len;
    const float uy = ty / len;
    const float left = callWayLeft(run, pos.x, pos.y);
    const Health& health = reg.get<Health>(run.animal);
    const float own = mover.metresPerStep * health.movingFactor;
    float want = own * (left > 14.0f ? ride.gallop : ride.run);
    want = std::min(want, std::max(0.8f, callStopSpeed(ride.brake * 0.6f, run.leaving ? left + 3.0f : left)) / kCallStepsPerSecond);
    // Slower round a corner, so its feet go where it points.
    const float along = posture.facingX * ux + posture.facingY * uy;
    want *= std::clamp(0.35f + 0.65f * along, 0.2f, 1.0f);
    const float speedNow = run.pace * kCallStepsPerSecond;
    const float look = speedNow * speedNow / (2.0f * ride.brake) + 3.0f;
    const float room = clearAhead(run, pos.x, pos.y, ux, uy, look);
    if (room < look) {
        const float stop = callStopSpeed(ride.brake, room - 1.6f) / kCallStepsPerSecond;
        run.waited = stop < 0.02f ? run.waited + 1 : run.waited;
        want = std::min(want, run.waited > kCallCrawlAfter ? std::max(stop, 1.0f / kCallStepsPerSecond) : stop);
    } else {
        run.waited = 0;
    }
    const float most = (want > run.pace ? ride.accel : ride.brake) / (kCallStepsPerSecond * kCallStepsPerSecond);
    run.pace = want > run.pace ? std::min(want, run.pace + most) : std::max(want, run.pace - most);
    callTurnTo(posture.facingX, posture.facingY, ux, uy, 1.6f * ride.turnDegrees * kCallPi / 180.0f / kCallStepsPerSecond);
    const float step = std::min(len, run.pace * walkSpeedFactor(map_, pos.x, pos.y, ux, uy) * footingSpeedFactor(map_, pos.x, pos.y, ux, uy));
    const float nx = pos.x + ux * step;
    const float ny = pos.y + uy * step;
    const float radius = ride.bodyRadius * 0.8f;
    if (step > 0.0f && !fits(nx, ny, radius) && fits(pos.x, pos.y, radius)) {
        stand();  // somebody built there, or shut a gate
        if (time_.steps >= run.planAt) {
            replan(run);
        }
        return true;
    }
    pos.x = nx;
    pos.y = ny;
    pos.level = 0;
    mover.fromX = nx;
    mover.fromY = ny;
    mover.vx = ux * step;
    mover.vy = uy * step;
    mover.pace = run.pace;
    return true;
}

bool MountCallSystem::stepCraft(CallRun& run, std::vector<Event>& events) {
    const Aircraft& a = *aircraft_.find(run.craft);
    const AircraftSpec& s = *aircraft_.spec(a.def);
    if (a.phase != AircraftPhase::Parked && a.phase != AircraftPhase::Flying) {
        return false;  // wrecked, or on its side
    }
    const entt::registry& reg = things_.registry();
    const Position& caller = reg.get<Position>(run.caller);
    const float noseX = std::cos(a.yaw);
    const float noseY = std::sin(a.yaw);
    const float speed = a.vx * noseX + a.vy * noseY;
    const float toCaller = callDist(a.x, a.y, caller.x, caller.y);
    while (run.next < run.way.size()) {
        const auto [wx, wy] = run.way[run.next];
        const auto [fx, fy] = run.way[run.next - 1];
        const float leg = callDist(fx, fy, wx, wy);
        const float along = leg > 1.0e-3f ? ((a.x - fx) * (wx - fx) + (a.y - fy) * (wy - fy)) / leg : leg;
        const float d = callDist(a.x, a.y, wx, wy);
        if (d > 1.6f && !(along >= leg - 0.3f && d < 5.0f)) {
            break;
        }
        ++run.next;
    }
    const bool there = run.next >= run.way.size() || (!run.leaving && toCaller <= rules_.stopAt + 0.5f && sees(run.caller, a.x, a.y));
    AircraftInput in;
    in.steerYaw = a.yaw;
    if (there) {
        if (std::fabs(speed) > 0.3f) {
            aircraft_.driveAlone(run.craft, in, true);  // no throttle: it brakes
            return true;
        }
        if (run.leaving) {
            aircraft_.driveAlone(run.craft, in, true);
            return true;
        }
        arrived(run, events, false);
        return false;
    }
    // The spot to steer at: on its leg, a little ahead, on round the corner.
    const auto [wx, wy] = run.way[run.next];
    const auto [fx, fy] = run.way[run.next - 1];
    const float leg = std::max(1.0e-3f, callDist(fx, fy, wx, wy));
    const float along = std::clamp(((a.x - fx) * (wx - fx) + (a.y - fy) * (wy - fy)) / leg, 0.0f, leg);
    const float ahead = std::clamp(std::fabs(speed) * 0.6f, 2.5f, 9.0f);
    float atX = wx;
    float atY = wy;
    if (along + ahead < leg) {
        atX = fx + (wx - fx) / leg * (along + ahead);
        atY = fy + (wy - fy) / leg * (along + ahead);
    } else if (run.next + 1 < run.way.size()) {
        const auto [nx, ny] = run.way[run.next + 1];
        const float on = std::max(1.0e-3f, callDist(wx, wy, nx, ny));
        const float over = std::min(on, along + ahead - leg) * 0.5f;
        atX = wx + (nx - wx) / on * over;
        atY = wy + (ny - wy) / on * over;
    }
    const float dx = atX - a.x;
    const float dy = atY - a.y;
    const float dist = std::max(0.1f, std::sqrt(dx * dx + dy * dy));
    const float brake = 0.5f * s.brake;
    float want = std::min(rules_.bikeSpeed, s.maxSpeed);
    const float off = std::fabs(callAngleTo(a.yaw, std::atan2(dy, dx)));
    if (off > 0.15f) {
        const float round = dist / (2.0f * std::sin(std::min(off, kCallPi * 0.5f)));
        want = std::min(want, std::max(2.2f, std::sqrt(0.5f * s.rollG * 9.81f * round)));
    }
    if (run.next + 1 < run.way.size()) {
        const auto [nx, ny] = run.way[run.next + 1];
        const float bend = std::fabs(callAngleTo(std::atan2(wy - a.y, wx - a.x), std::atan2(ny - wy, nx - wx)));
        const float corner = std::max(2.8f, rules_.bikeSpeed * (1.0f - bend / 1.3f));
        want = std::min(want, std::sqrt(corner * corner + 2.0f * brake * std::max(0.0f, callDist(a.x, a.y, wx, wy) - 2.0f)));
    }
    want = std::min(want, std::max(1.5f, callStopSpeed(brake, callWayLeft(run, a.x, a.y) - 0.5f)));
    const float look = speed * speed / (2.0f * brake) + 4.0f;
    const float room = clearAhead(run, a.x, a.y, noseX, noseY, look);
    bool held = false;
    if (room < look) {
        const float stop = callStopSpeed(brake, room - 2.2f);
        held = stop < 0.6f;
        run.waited = held ? run.waited + 1 : run.waited;
        want = std::min(want, run.waited > kCallCrawlAfter ? std::max(stop, 1.0f) : stop);
    } else {
        run.waited = 0;
    }
    const float throttle = std::clamp(want / s.maxSpeed, 0.0f, 1.0f);
    if (run.backing > 0) {
        --run.backing;
        in.fx = -noseX;
        in.fy = -noseY;
    } else {
        // Under a tenth of its throttle it brakes, so somebody in the way stops it.
        in.fx = dx / dist * (held && run.waited <= kCallCrawlAfter ? 0.0f : std::max(0.11f, throttle));
        in.fy = dy / dist * (held && run.waited <= kCallCrawlAfter ? 0.0f : std::max(0.11f, throttle));
        if (std::fabs(speed) < 0.4f && !held) {
            if (++run.stuck > kCallStuckSteps) {
                run.stuck = 0;
                run.backing = kCallBackSteps;
                ++run.tries;
                replan(run);
            }
        } else if (std::fabs(speed) > 1.5f) {
            run.stuck = 0;
        }
    }
    aircraft_.driveAlone(run.craft, in, true);
    return true;
}

void MountCallSystem::step(std::vector<Event>& events, std::vector<uint32_t>& gone) {
    if (state_.runs.empty()) {
        return;
    }
    entt::registry& reg = things_.registry();
    std::vector<CallRun> on = std::move(state_.runs);
    state_.runs.clear();
    for (CallRun& run : on) {
        const Aircraft* const craft = run.craft != 0 ? aircraft_.find(run.craft) : nullptr;
        const bool ours = run.craft != 0 ? craft != nullptr && craft->rider == kNoEntity
                                         : things_.spawned(run.animal) && reg.all_of<Called, Animal, Mover, Posture, Health, Position>(run.animal);
        if (!ours || !things_.spawned(run.caller)) {
            letGo(run);  // somebody got on, it is gone, or whoever called is
            if (run.leaving && ours) {
                gone.push_back(run.mount);
            }
            continue;
        }
        const Position& caller = reg.get<Position>(run.caller);
        const float x = craft != nullptr ? craft->x : reg.get<Position>(run.animal).x;
        const float y = craft != nullptr ? craft->y : reg.get<Position>(run.animal).y;
        const float seconds = static_cast<float>(time_.steps - run.since) / kCallStepsPerSecond;
        if (run.leaving) {
            const float away = callDist(x, y, caller.x, caller.y);
            const bool look = time_.steps % 5 == 0 && (away > rules_.goneM || seconds > rules_.goneSeconds);
            if ((look && !sees(run.caller, x, y)) || seconds > 3.0f * rules_.goneSeconds) {
                letGo(run);
                gone.push_back(run.mount);
                continue;
            }
        } else {
            if (run.mount != 0 && time_.steps >= run.planAt && callDist(caller.x, caller.y, run.aimedX, run.aimedY) > rules_.again) {
                replan(run);
            }
            if (seconds > rules_.giveUpSeconds || run.tries > kCallMaxTries) {
                letGo(run);
                arrived(run, events, true);
                continue;
            }
        }
        if (run.craft != 0 ? stepCraft(run, events) : stepAnimal(run, events)) {
            state_.runs.push_back(std::move(run));
        } else {
            letGo(run);
        }
    }
}

// ---- Saves -------------------------------------------------------------------------------------

bool MountCallSystem::restore(MountCallState state, std::string& error) {
    entt::registry& reg = things_.registry();
    for (const CallRun& run : state.runs) {
        const bool good = run.craft != 0 ? aircraft_.find(run.craft) != nullptr
                                         : reg.valid(run.animal) && reg.all_of<Mount>(run.animal);
        if (!good) {
            error = "the save file has a called mount that isn't there";
            return false;
        }
        if (run.craft == 0 && reg.get<Mount>(run.animal).rider == kNoEntity) {
            reg.emplace_or_replace<Called>(run.animal);
        }
    }
    state_ = std::move(state);
    return true;
}

void MountCallSystem::hashState(StateHasher& h) const {
    for (const CallRecord& r : state_.records) {  // nothing while the player has none, so older hashes stay
        h.add(r.id);
        h.add(r.serial);
        h.add(r.out);
        h.add(r.lost);
        h.add(r.tile);
        h.add(r.hp);
        h.add(r.readyAt);
    }
    if (state_.nextId > 1) {
        h.add(state_.nextId);
        h.add(state_.last);
        h.add(state_.readyAt);
    }
    if (state_.askAt != 0) {
        h.add(state_.askAt);
    }
    for (const CallRun& r : state_.runs) {
        h.add(r.mount);
        h.add(static_cast<uint64_t>(entt::to_integral(r.animal)));
        h.add(r.craft);
        h.add(r.leaving);
        h.add(static_cast<uint64_t>(r.way.size()));
        h.add(static_cast<uint64_t>(r.next));
        h.add(r.pace);
        h.add(r.since);
    }
}

}  // namespace colony
