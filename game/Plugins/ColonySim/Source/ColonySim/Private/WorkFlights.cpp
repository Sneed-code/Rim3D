#include "ColonySim/WorkFlights.h"

#include "ColonySim/AirTraffic.h"

#include "ColonySim/Colonist.h"
#include "ColonySim/Fighters.h"
#include "ColonySim/Flight.h"
#include "ColonySim/Hash.h"
#include "ColonySim/Health.h"
#include "ColonySim/Jobs.h"
#include "ColonySim/Map.h"
#include "ColonySim/Movement.h"
#include "ColonySim/Regions.h"
#include "ColonySim/SkyRocks.h"
#include "ColonySim/Snapshot.h"
#include "ColonySim/Things.h"

#include <entt/entity/registry.hpp>

#include <algorithm>
#include <cmath>
#include <cstdlib>

namespace colony {

namespace {

// All ours; steps are a thirtieth of a second.
constexpr int kCraftWaitUp = 240;          // it waits this long for others who set out for the same top...
constexpr int kCraftWaitMost = 2700;       // ...and for those already on their way to it, or called, at most this long
constexpr int kCraftWaitHome = 60;
constexpr int kCraftPadsEvery = 1800;      // how often the tops are looked over for places to set down
constexpr int kCraftPadGap = 6;            // metres between two of them
constexpr float kCraftPadFar = 60.0f;      // a place serves work this far round it
constexpr int kCraftGroundRings = 40;      // metres round a place on the ground
constexpr int kCraftStrandedEvery = 60;
constexpr int kCraftStrandedTell = 300;    // stuck this long, the player is told
constexpr int kCraftEmptyWait = 1800;      // an empty skyrider flies itself home after this long with nobody about
constexpr float kCraftOver = 8.0f;         // metres it keeps over the rocks it crosses
constexpr float kCraftHealthy = 0.4f;      // share of its hit points it must have
constexpr float kCraftFuelUp = 0.2f;       // share of its tank it must hold to be sent up: there, back, and some over
constexpr float kCraftFuelHome = 0.02f;    // ...and to be flown home
constexpr float kCraftSkyHigh = 1.0e6f;
constexpr float kCraftPi = 3.14159265f;

float craftLen(float x, float y) { return std::sqrt(x * x + y * y); }

}  // namespace

WorkFlights::WorkFlights(Things& things, Map& map, AircraftSystem& aircraft, HealthSystem& health, JobSystem& jobs, const GameTime& time)
    : things_(things), map_(map), aircraft_(aircraft), health_(health), jobs_(jobs), time_(time) {}

int64_t WorkFlights::now() const { return time_.steps; }

// ---- The machines ---------------------------------------------------------------------------

bool WorkFlights::suits(const Aircraft& a) const {
    const AircraftSpec* s = aircraft_.spec(a.def);
    // The starship is not for errands: it burns fuel to lift and needs a field to land on.
    return s != nullptr && s->rideable && !s->ground && !s->robot && s->landLength <= 0.0f && a.faction == 1;
}

bool WorkFlights::free(const Aircraft& a) const {
    const float fuel = aircraft_.fuelShare(a);  // below 0: it burns none
    if (fuel >= 0.0f && fuel < (levelOf(a) == Map::kSkyLevel ? kCraftFuelHome : kCraftFuelUp)) {
        return false;  // it would run dry on the way, or never lift, and people would get in and out of it for ever
    }
    return suits(a) && a.workUse && a.rider == kNoEntity && (a.phase == AircraftPhase::Parked || a.phase == AircraftPhase::Settling) &&
           a.hp >= kCraftHealthy * aircraft_.spec(a.def)->maxHp && !aircraft_.grounded(a.id);
}

int WorkFlights::places(const Aircraft& a) const {
    const AircraftSpec* s = aircraft_.spec(a.def);
    return s != nullptr ? 1 + static_cast<int>(s->seats.size() / 3) : 0;
}

int WorkFlights::radiusOf(const Aircraft& a) const {
    const AircraftSpec* s = aircraft_.spec(a.def);
    return s != nullptr ? std::clamp(static_cast<int>(std::ceil(s->hitBound)), 2, 12) : 2;
}

int WorkFlights::levelOf(const Aircraft& a) const {
    const CellPos top{static_cast<int>(std::floor(a.x)), static_cast<int>(std::floor(a.y)), Map::kSkyLevel};
    return map_.hasSkyLevel() && map_.inBounds(top) && map_.terrain(top) != Terrain::Air && std::fabs(map_.heightAt(a.x, a.y, Map::kSkyLevel) - a.z) < 5.0f
               ? Map::kSkyLevel
               : 0;
}

WorkFlight* WorkFlights::flightOf(uint32_t craft) {
    for (WorkFlight& f : saved_.flights) {
        if (f.craft == craft) {
            return &f;
        }
    }
    return nullptr;
}

const WorkFlight* WorkFlights::flightOf(uint32_t craft) const { return const_cast<WorkFlights*>(this)->flightOf(craft); }

int WorkFlights::aboard(uint32_t craft) const {
    int n = 0;
    for (const auto [e, fare] : things_.registry().view<const CraftFare>().each()) {
        n += fare.craft == craft && fare.seat != CraftFare::kNoSeat ? 1 : 0;
    }
    return n;
}

// Where one stands to get in: the walkable cell nearest the craft, in reach of it, that can be walked to from `from`.
bool WorkFlights::boardCell(const Aircraft& a, CellPos from, CellPos& out) const {
    const AircraftSpec* s = aircraft_.spec(a.def);
    const int level = levelOf(a);
    if (s == nullptr || from.level != level) {
        return false;
    }
    const int reach = std::max(1, static_cast<int>(std::floor(s->mountReach)));
    float best = s->mountReach;
    bool found = false;
    for (int dy = -reach; dy <= reach; ++dy) {
        for (int dx = -reach; dx <= reach; ++dx) {
            const CellPos c{static_cast<int>(std::floor(a.x)) + dx, static_cast<int>(std::floor(a.y)) + dy, level};
            const float d = craftLen(static_cast<float>(c.x) + 0.5f - a.x, static_cast<float>(c.y) + 0.5f - a.y);
            if (d < best && map_.walkable(c) && map_.regions().canWalk(from, c)) {
                best = d;
                out = c;
                found = true;
            }
        }
    }
    return found;
}

// ---- Where it can set down ------------------------------------------------------------------

bool WorkFlights::padFits(CellPos c, int radius, uint32_t self, bool stood) const {
    const SkyRocks& sky = map_.skyRocks();
    float low = 1.0e9f;
    float high = -1.0e9f;
    for (int dy = -radius; dy <= radius; ++dy) {
        for (int dx = -radius; dx <= radius; ++dx) {
            if (dx * dx + dy * dy > radius * radius) {
                continue;
            }
            const CellPos at{c.x + dx, c.y + dy, c.level};
            if (!map_.inBounds(at) || map_.roof(at) != Roof::None || map_.buildingAt(at) != kNoEntity || (c.level == 0 && map_.floorAbove(at)) ||
                (!stood && (!map_.walkable(at) || map_.obstacleDm(at) != 0))) {
                return false;
            }
            const float h = map_.groundHeight(at);
            low = std::min(low, h);
            high = std::max(high, h);
        }
    }
    const float x = static_cast<float>(c.x) + 0.5f;
    const float y = static_cast<float>(c.y) + 0.5f;
    if (!stood && high - low > 0.5f + 0.35f * static_cast<float>(radius)) {
        return false;
    }
    if (c.level == Map::kSkyLevel) {
        const float top = sky.topAt(x, y, kCraftSkyHigh);
        if (!(std::fabs(top - map_.heightAt(x, y, c.level)) < 1.0f)) {
            return false;  // another rock over it, or ground laid by hand it would sink into
        }
    }
    const float across = 2.0f * static_cast<float>(radius);
    if (traffic_ != nullptr && traffic_->occupied(CraftBox{x, y, 0.0f, across, across}, c.level, self)) {
        return false;
    }
    for (const WorkFlight& f : saved_.flights) {
        if (f.craft != self && f.pad.level == c.level && craftLen(static_cast<float>(f.pad.x - c.x), static_cast<float>(f.pad.y - c.y)) < static_cast<float>(2 * radius + 2)) {
            return false;  // another is bound for there
        }
    }
    return true;
}

void WorkFlights::lookForPads() {
    std::vector<int> radii;
    for (const Aircraft& a : aircraft_.all()) {
        if (suits(a)) {
            radii.push_back(radiusOf(a));
        }
    }
    if (radii.empty()) {
        saved_.pads.clear();
        saved_.padsAt = -1;
        return;
    }
    if (saved_.padsAt >= 0 && now() - saved_.padsAt < kCraftPadsEvery) {
        return;
    }
    std::sort(radii.begin(), radii.end());
    radii.erase(std::unique(radii.begin(), radii.end()), radii.end());
    saved_.padsAt = now();
    saved_.pads.clear();
    for (const int radius : radii) {
        for (const SkyRock& rock : map_.skyRocks().rocks()) {
            if (rock.kind == SkyRockKind::Fragment) {
                continue;
            }
            const int reach = static_cast<int>(rock.radiusM * 1.3f) + 1;
            const int mx = static_cast<int>(rock.x);
            const int my = static_cast<int>(rock.y);
            const size_t first = saved_.pads.size();
            for (int y = my - reach; y <= my + reach; y += 2) {
                for (int x = mx - reach; x <= mx + reach; x += 2) {
                    const CellPos c{x, y, Map::kSkyLevel};
                    if (!map_.inBounds(c) || !map_.walkable(c)) {
                        continue;
                    }
                    const bool close = std::any_of(saved_.pads.begin() + static_cast<std::ptrdiff_t>(first), saved_.pads.end(), [&](const CraftPad& p) {
                        return std::abs(p.cell.x - x) < kCraftPadGap && std::abs(p.cell.y - y) < kCraftPadGap;
                    });
                    if (!close && padFits(c, radius, 0)) {
                        saved_.pads.push_back(CraftPad{c, radius});
                    }
                }
            }
        }
    }
}

bool WorkFlights::padNear(const Aircraft& a, CellPos near, CellPos& pad) {
    Regions& regions = map_.regions();
    const int radius = radiusOf(a);
    if (askedAt_ != now()) {
        asked_.clear();
        askedAt_ = now();
    }
    if (near.level == 0) {
        // Home to where it stood, if one can walk on from there.
        for (const CraftBase& base : saved_.bases) {
            const CellPos c{static_cast<int>(std::floor(base.x)), static_cast<int>(std::floor(base.y)), 0};
            if (base.craft == a.id && map_.inBounds(c) && regions.canWalk(c, near) && padFits(c, radius, a.id, true)) {
                pad = c;
                return true;
            }
        }
    }
    const auto key = std::make_tuple(radius, regions.groupAt(near), near.level, near.x / 16, near.y / 16);
    if (const auto known = asked_.find(key); known != asked_.end()) {
        pad = known->second;
        return pad.x >= 0;
    }
    CellPos best{-1, -1, near.level};
    // From the middle of the block, so the answer is the same whoever asks first.
    const CellPos mid{near.x / 16 * 16 + 8, near.y / 16 * 16 + 8, near.level};
    if (near.level == Map::kSkyLevel) {
        std::vector<std::pair<int, const CraftPad*>> by;
        for (const CraftPad& p : saved_.pads) {
            const int dx = p.cell.x - mid.x;
            const int dy = p.cell.y - mid.y;
            if (p.radius == radius && static_cast<float>(dx * dx + dy * dy) < kCraftPadFar * kCraftPadFar) {
                by.emplace_back(dx * dx + dy * dy, &p);
            }
        }
        std::sort(by.begin(), by.end());
        for (const auto& [d, p] : by) {
            (void)d;
            if (regions.canWalk(p->cell, near) && padFits(p->cell, radius, a.id)) {
                best = p->cell;
                break;
            }
        }
    } else {
        for (int r = 0; r <= kCraftGroundRings && best.x < 0; r += 2) {
            for (int dy = -r; dy <= r && best.x < 0; dy += 2) {
                for (int dx = -r; dx <= r && best.x < 0; dx += std::abs(dy) == r ? 2 : std::max(2, 2 * r)) {
                    const CellPos c{mid.x + dx, mid.y + dy, 0};
                    if (map_.inBounds(c) && regions.canWalk(c, near) && padFits(c, radius, a.id)) {
                        best = c;
                    }
                }
            }
        }
    }
    asked_[key] = best;
    pad = best;
    return best.x >= 0;
}

// ---- The way through the air ----------------------------------------------------------------

bool WorkFlights::columnClear(float x, float y, float z, float radius) const {
    const SkyRocks& sky = map_.skyRocks();
    for (int k = 0; k <= 16; ++k) {
        const float r = k == 0 ? 0.0f : (k <= 8 ? radius : 0.5f * radius);
        const float a = 2.0f * kCraftPi * static_cast<float>(k) / 8.0f;
        const float px = x + r * std::cos(a);
        const float py = y + r * std::sin(a);
        if (px < 0.0f || py < 0.0f || px >= static_cast<float>(map_.width()) || py >= static_cast<float>(map_.height())) {
            continue;
        }
        if (sky.topAt(px, py, kCraftSkyHigh) > z + 3.0f) {  // false for none
            return false;
        }
    }
    return true;
}

// From under a rock: the nearest place beside it from which it is clear straight up, and clear to get to at height z.
bool WorkFlights::sideWay(float x, float y, float z, float radius, float& outX, float& outY) const {
    const SkyRocks& sky = map_.skyRocks();
    for (float r = 8.0f; r <= 260.0f; r += 8.0f) {
        for (int k = 0; k < 24; ++k) {
            const float a = 2.0f * kCraftPi * static_cast<float>(k) / 24.0f;
            const float px = x + r * std::cos(a);
            const float py = y + r * std::sin(a);
            if (px < 8.0f || py < 8.0f || px > static_cast<float>(map_.width() - 8) || py > static_cast<float>(map_.height() - 8) || !columnClear(px, py, z, radius)) {
                continue;
            }
            bool open = true;
            for (float d = 0.0f; d <= r && open; d += 3.0f) {
                const float qx = x + (px - x) * d / r;
                const float qy = y + (py - y) * d / r;
                open = !sky.solidAt(qx, qy, z) && !sky.solidAt(qx, qy, z + 5.0f);
            }
            if (open) {
                outX = px;
                outY = py;
                return true;
            }
        }
    }
    return false;
}

bool WorkFlights::planWay(const Aircraft& a, WorkFlight& f) const {
    const float radius = static_cast<float>(radiusOf(a)) + 5.0f;
    const float endX = static_cast<float>(f.pad.x) + 0.5f;
    const float endY = static_cast<float>(f.pad.y) + 0.5f;
    const float endZ = map_.heightAt(endX, endY, f.pad.level);
    float x = a.x;
    float y = a.y;
    f.way.clear();
    f.next = 0;
    if (!columnClear(x, y, a.z, radius)) {
        float ox = 0.0f;
        float oy = 0.0f;
        if (!sideWay(x, y, a.z + 8.0f, radius, ox, oy)) {
            return false;
        }
        f.way.push_back({x, y, a.z + 8.0f});
        f.way.push_back({ox, oy, a.z + 8.0f});
        x = ox;
        y = oy;
    }
    float downX = endX;
    float downY = endY;
    const bool under = !columnClear(endX, endY, endZ, radius);
    if (under && !sideWay(endX, endY, endZ + 8.0f, radius, downX, downY)) {
        return false;
    }
    // Over everything between, then straight down.
    float high = std::max(a.z, endZ) + 15.0f;
    const float len = craftLen(downX - x, downY - y);
    const float sx = len > 0.01f ? -(downY - y) / len : 0.0f;
    const float sy = len > 0.01f ? (downX - x) / len : 0.0f;
    for (float d = 0.0f; d <= len; d += 4.0f) {
        for (const float side : {-radius, 0.0f, radius}) {
            const float t = len > 0.01f ? d / len : 0.0f;
            const float top = map_.skyRocks().topAt(x + (downX - x) * t + sx * side, y + (downY - y) * t + sy * side, kCraftSkyHigh);
            if (std::isfinite(top)) {
                high = std::max(high, top + kCraftOver);
            }
        }
    }
    f.way.push_back({x, y, high});
    f.way.push_back({downX, downY, high});
    if (under) {
        f.way.push_back({downX, downY, endZ + 8.0f});
    }
    f.way.push_back({endX, endY, endZ + 8.0f});
    f.yaw = len > 1.0f ? std::atan2(downY - y, downX - x) : a.yaw;
    return true;
}

// ---- WayOver --------------------------------------------------------------------------------

bool WorkFlights::has(Entity pawn) {
    if (busy(pawn)) {
        return true;
    }
    const entt::registry& reg = things_.registry();
    if (aircraft_.all().empty() || !reg.valid(pawn) || !reg.all_of<Colonist, Position>(pawn) || health_.incapacitated(pawn)) {
        return false;
    }
    return std::any_of(aircraft_.all().begin(), aircraft_.all().end(), [&](const Aircraft& a) { return free(a); });
}

// Free now, or taking on people for the place wanted.
bool WorkFlights::usable(const Aircraft& a, CellPos at, CellPos to) {
    if (!free(a)) {
        return false;
    }
    CellPos cell;
    if (!boardCell(a, at, cell)) {
        return false;
    }
    if (const WorkFlight* f = flightOf(a.id)) {
        return f->stage == WorkFlightStage::Boarding && aboard(a.id) < places(a) && map_.regions().canWalk(f->pad, to);
    }
    CellPos pad;
    return levelOf(a) != to.level && padNear(a, to, pad);
}

const Aircraft* WorkFlights::pick(Entity pawn, CellPos from, CellPos to) {
    const CellPos at = cellOf(things_.registry().get<Position>(pawn));
    const Aircraft* best = nullptr;
    float bestD = 1.0e18f;
    for (const Aircraft& a : aircraft_.all()) {
        // Its feet take it to the craft, and the craft there; of something to carry from one to the other, the craft must
        // stand on one side and be able to land on the other.
        if (!suits(a)) {
            continue;
        }
        const int level = levelOf(a);
        const CellPos there = from.level == level ? to : from;
        const CellPos here = from.level == level ? from : to;
        if (there.level == level || here.level != level || !usable(a, at, there) || !map_.regions().canWalk(at, here)) {
            continue;
        }
        const float d = craftLen(a.x - static_cast<float>(at.x), a.y - static_cast<float>(at.y)) + (flightOf(a.id) != nullptr ? 0.0f : 20.0f);
        if (d < bestD) {
            bestD = d;
            best = &a;
        }
    }
    return best;
}

bool WorkFlights::reaches(Entity pawn, CellPos from, CellPos to) { return !busy(pawn) && pick(pawn, from, to) != nullptr; }

bool WorkFlights::setOut(Entity pawn, CellPos to, CellPos& walk) {
    entt::registry& reg = things_.registry();
    const CellPos at = cellOf(reg.get<Position>(pawn));
    const Aircraft* a = pick(pawn, at, to);
    const Worker* worker = reg.try_get<Worker>(pawn);
    CellPos cell;
    if (a == nullptr || worker == nullptr || !boardCell(*a, at, cell)) {
        return false;
    }
    CraftFare fare;
    fare.craft = a->id;
    fare.to = to;
    fare.since = now();
    fare.job = worker->job.startedAt;
    reg.emplace_or_replace<CraftFare>(pawn, fare);
    const Position& pos = reg.get<Position>(pawn);
    walk = craftLen(pos.x - a->x, pos.y - a->y) <= aircraft_.spec(a->def)->mountReach ? at : cell;
    return true;
}

bool WorkFlights::startFlight(const Aircraft& a, CellPos to) {
    WorkFlight f;
    f.craft = a.id;
    f.since = now();
    f.up = to.level == Map::kSkyLevel;
    if (!padNear(a, to, f.pad) || !planWay(a, f)) {
        return false;
    }
    if (f.up) {
        saved_.bases.erase(std::remove_if(saved_.bases.begin(), saved_.bases.end(), [&](const CraftBase& b) { return b.craft == a.id; }), saved_.bases.end());
        saved_.bases.push_back(CraftBase{a.id, a.x, a.y, a.yaw});
    } else {
        for (const CraftBase& b : saved_.bases) {
            if (b.craft == a.id && static_cast<int>(std::floor(b.x)) == f.pad.x && static_cast<int>(std::floor(b.y)) == f.pad.y) {
                f.yaw = b.yaw;  // back as it stood
            }
        }
    }
    saved_.flights.push_back(std::move(f));
    return true;
}

bool WorkFlights::travel(Entity pawn) {
    entt::registry& reg = things_.registry();
    CraftFare* fare = reg.try_get<CraftFare>(pawn);
    if (fare == nullptr) {
        return false;
    }
    if (fare->seat != CraftFare::kNoSeat) {
        return true;  // aboard: `step` flies it, and lets it out
    }
    const Aircraft* a = aircraft_.find(fare->craft);
    const Position& pos = reg.get<Position>(pawn);
    const auto giveUp = [&] {
        reg.remove<CraftFare>(pawn);
        return false;
    };
    if (a == nullptr || !free(*a) || pos.level != levelOf(*a) || craftLen(pos.x - a->x, pos.y - a->y) > aircraft_.spec(a->def)->mountReach + 0.8f) {
        return giveUp();
    }
    WorkFlight* f = flightOf(a->id);
    if (f == nullptr) {
        if (!startFlight(*a, fare->to)) {
            return giveUp();
        }
        f = flightOf(a->id);
    }
    if (f->stage != WorkFlightStage::Boarding || !map_.regions().canWalk(f->pad, fare->to)) {
        return giveUp();
    }
    // The first free seat, the controls first.
    std::vector<bool> taken(static_cast<size_t>(places(*a)), false);
    for (const auto [e, other] : reg.view<const CraftFare>().each()) {
        if (other.craft == a->id && other.seat != CraftFare::kNoSeat && other.seat < taken.size()) {
            taken[other.seat] = true;
        }
    }
    const auto seat = std::find(taken.begin(), taken.end(), false);
    if (seat == taken.end()) {
        return giveUp();
    }
    fare->seat = static_cast<uint8_t>(seat - taken.begin());
    if (Mover* mover = reg.try_get<Mover>(pawn)) {
        mover->path.clear();
        mover->next = 0;
        mover->vx = mover->vy = 0.0f;
    }
    return true;
}

bool WorkFlights::busy(Entity pawn) const {
    const entt::registry& reg = things_.registry();
    const CraftFare* fare = reg.valid(pawn) ? reg.try_get<CraftFare>(pawn) : nullptr;
    return fare != nullptr && fare->seat != CraftFare::kNoSeat;
}

// Its job is over: off again if they haven't left yet, else it goes along and gets off where they land.
void WorkFlights::comeDown(Entity pawn) {
    entt::registry& reg = things_.registry();
    const CraftFare* fare = reg.try_get<CraftFare>(pawn);
    if (fare == nullptr) {
        return;
    }
    const WorkFlight* f = flightOf(fare->craft);
    const Aircraft* a = aircraft_.find(fare->craft);
    if (f != nullptr && f->stage != WorkFlightStage::Boarding) {
        return;
    }
    reg.remove<CraftFare>(pawn);
    if (a != nullptr && putDown_) {
        const float r = std::max(1.4f, aircraft_.spec(a->def)->mountReach - 0.5f);
        putDown_(pawn, a->x - std::sin(a->yaw) * r, a->y + std::cos(a->yaw) * r, a->z);
    }
}

// ---- Calls ----------------------------------------------------------------------------------

std::vector<Entity> WorkFlights::people(int level) const {
    std::vector<Entity> out;
    const entt::registry& reg = things_.registry();
    for (const auto [e, pos, worker] : reg.view<const Position, const Worker>().each()) {
        (void)worker;
        if (pos.level == level && reg.all_of<Colonist>(e) && things_.spawned(e) && !busy(e) && !aloftNow(reg, e) && !health_.incapacitated(e)) {
            out.push_back(e);
        }
    }
    std::sort(out.begin(), out.end());
    return out;
}

bool WorkFlights::called(Entity pawn, CellPos& to) {
    const entt::registry& reg = things_.registry();
    const CellPos at = cellOf(reg.get<Position>(pawn));
    if (pawn == saved_.fetcher && saved_.fetched != kNoEntity && reg.valid(saved_.fetched) && reg.all_of<Position>(saved_.fetched)) {
        to = cellOf(reg.get<Position>(saved_.fetched));
        saved_.fetcher = kNoEntity;  // told once
        return at.level == 0 && to.level == Map::kSkyLevel && map_.regions().canReach(at, to);
    }
    if (at.level != Map::kSkyLevel || !reg.all_of<Colonist>(pawn)) {
        return false;
    }
    for (const WorkFlight& f : saved_.flights) {
        const Aircraft* a = f.up || f.stage != WorkFlightStage::Boarding ? nullptr : aircraft_.find(f.craft);
        if (a == nullptr || aboard(f.craft) >= places(*a)) {
            continue;
        }
        // Whoever can get home another way needn't stop work for it.
        for (WayOver* way : jobs_.ways()) {
            if (way != this && way->has(pawn) && way->reaches(pawn, at, f.pad)) {
                return false;
            }
        }
        if (reaches(pawn, at, f.pad)) {
            to = f.pad;
            return true;
        }
    }
    return false;
}

// Colonists up there with no way down, and what is done about it.
void WorkFlights::lookAfterStranded() {
    entt::registry& reg = things_.registry();
    std::vector<Entity> waiting;
    for (const auto [e, s] : reg.view<Stranded>().each()) {
        (void)s;
        waiting.push_back(e);
    }
    std::sort(waiting.begin(), waiting.end());
    for (const Entity e : waiting) {
        if (!things_.spawned(e) || !reg.all_of<Position>(e) || reg.get<Position>(e).level != Map::kSkyLevel) {
            reg.remove<Stranded>(e);
        }
    }
    waiting.clear();
    for (const Entity e : people(Map::kSkyLevel)) {
        CellPos home;
        if (reg.any_of<CraftFare>(e) || !jobs_.homeOf(e, home) || home.level == Map::kSkyLevel || jobs_.wayOver(e, home)) {
            reg.remove<Stranded>(e);
            continue;
        }
        Stranded& s = reg.get_or_emplace<Stranded>(e, Stranded{now(), false});
        waiting.push_back(e);
        if (!s.told && now() - s.since >= kCraftStrandedTell) {
            s.told = true;
            if (events_ != nullptr) {
                const Position& pos = reg.get<Position>(e);
                Event event;
                event.type = EventType::ColonistStranded;
                event.thing = e;
                event.def = reg.get<Thing>(e).def;
                event.x = pos.x;
                event.y = pos.y;
                event.z = map_.heightAt(pos.x, pos.y, pos.level);
                event.cell = cellOf(pos);
                events_->push_back(std::move(event));
            }
        }
    }
    if (!waiting.empty()) {
        sendForStranded(waiting);
    } else {
        saved_.fetcher = saved_.fetched = kNoEntity;
    }
}

void WorkFlights::sendForStranded(const std::vector<Entity>& waiting) {
    entt::registry& reg = things_.registry();
    for (const Entity who : waiting) {
        if (now() - reg.get<Stranded>(who).since < kCraftStrandedTell) {
            continue;
        }
        const CellPos at = cellOf(reg.get<Position>(who));
        bool coming = std::any_of(saved_.flights.begin(), saved_.flights.end(), [&](const WorkFlight& f) { return f.up && map_.regions().canWalk(f.pad, at); });
        for (const auto [e, fare] : reg.view<const CraftFare>().each()) {
            coming = coming || (fare.to.level == Map::kSkyLevel && map_.regions().canWalk(fare.to, at));  // on its way to the craft
        }
        if (coming) {
            continue;
        }
        // A machine that flies itself comes when it is called...
        for (const Aircraft& a : aircraft_.all()) {
            CellPos pad;
            if (aircraft_.spec(a.def) != nullptr && aircraft_.spec(a.def)->comesWhenCalled && free(a) && flightOf(a.id) == nullptr && levelOf(a) == 0 &&
                padNear(a, at, pad) && startFlight(a, at)) {
                return;
            }
        }
        // ...else somebody flies up in one with a seat to spare.
        if (saved_.fetcher != kNoEntity) {
            return;
        }
        Entity best = kNoEntity;
        for (const Entity e : people(0)) {
            const Worker& worker = reg.get<Worker>(e);
            if (reg.any_of<PlayerControl, Fighter, CraftFare>(e) || worker.job.type == JobType::LayDown || worker.job.type == JobType::BedRest || !jobs_.fitToWork(e)) {
                continue;
            }
            const Aircraft* a = has(e) ? pick(e, cellOf(reg.get<Position>(e)), at) : nullptr;
            const bool idle = worker.job.type == JobType::None || worker.job.type == JobType::Wait || worker.job.type == JobType::Recreate;
            if (a != nullptr && places(*a) > 1 && (idle || best == kNoEntity)) {
                best = e;
                if (idle) {
                    break;
                }
            }
        }
        if (best != kNoEntity) {
            saved_.fetcher = best;
            saved_.fetched = who;
            return;
        }
    }
}

// A machine that flies itself doesn't stay up there with nobody left to bring it back.
void WorkFlights::bringEmptyHome() {
    for (const Aircraft& a : aircraft_.all()) {
        const AircraftSpec* s = aircraft_.spec(a.def);
        if (s == nullptr || !s->comesWhenCalled || !free(a) || a.phase != AircraftPhase::Parked || flightOf(a.id) != nullptr || now() - a.phaseStep < kCraftEmptyWait || levelOf(a) == 0) {
            continue;
        }
        const auto base = std::find_if(saved_.bases.begin(), saved_.bases.end(), [&](const CraftBase& b) { return b.craft == a.id; });
        CellPos cell;
        const std::vector<Entity> near = people(Map::kSkyLevel);
        const entt::registry& reg = things_.registry();
        if (base != saved_.bases.end() && std::none_of(near.begin(), near.end(), [&](Entity e) { return boardCell(a, cellOf(reg.get<Position>(e)), cell); })) {
            startFlight(a, CellPos{static_cast<int>(std::floor(base->x)), static_cast<int>(std::floor(base->y)), 0});
            return;
        }
    }
}

// ---- Every step -----------------------------------------------------------------------------

void WorkFlights::finish(WorkFlight& f, const Aircraft* a) {
    entt::registry& reg = things_.registry();
    std::vector<Entity> out;
    for (const auto [e, fare] : reg.view<const CraftFare>().each()) {
        if (fare.craft == f.craft) {
            out.push_back(e);
        }
    }
    std::sort(out.begin(), out.end());
    for (size_t i = 0; i < out.size(); ++i) {
        const bool in = reg.get<CraftFare>(out[i]).seat != CraftFare::kNoSeat;
        reg.remove<CraftFare>(out[i]);
        if (!in || a == nullptr || !putDown_ || !things_.spawned(out[i])) {
            continue;
        }
        // Down both sides, one behind the other.
        const float r = std::max(1.4f, aircraft_.spec(a->def)->mountReach - 0.5f);
        const float side = i % 2 == 0 ? 1.0f : -1.0f;
        const float along = -1.2f * static_cast<float>(i / 2);
        const float cx = std::cos(a->yaw);
        const float cy = std::sin(a->yaw);
        putDown_(out[i], a->x - cy * r * side + cx * along, a->y + cx * r * side + cy * along, a->z);
    }
}

void WorkFlights::step() {
    if (!map_.hasSkyLevel()) {
        return;
    }
    entt::registry& reg = things_.registry();
    if (aircraft_.all().empty() && saved_.flights.empty() && saved_.pads.empty()) {
        if (now() % kCraftStrandedEvery == 0) {
            lookAfterStranded();
        }
        return;
    }
    lookForPads();
    // Those who set out for a craft and then did something else.
    std::vector<Entity> late;
    for (const auto [e, fare] : reg.view<const CraftFare>().each()) {
        const Worker* worker = reg.try_get<Worker>(e);
        if (fare.seat == CraftFare::kNoSeat && (worker == nullptr || worker->job.type == JobType::None || worker->job.startedAt != fare.job || now() - fare.since > kCraftWaitMost)) {
            late.push_back(e);
        }
    }
    for (const Entity e : late) {
        reg.remove<CraftFare>(e);
    }
    for (size_t i = 0; i < saved_.flights.size();) {
        WorkFlight& f = saved_.flights[i];
        const Aircraft* a = aircraft_.find(f.craft);
        const auto over = [&] {
            finish(f, a);
            saved_.flights.erase(saved_.flights.begin() + static_cast<std::ptrdiff_t>(i));
        };
        if (a == nullptr || a->phase == AircraftPhase::Crashing || a->phase == AircraftPhase::Wreck) {
            over();
            continue;
        }
        if (f.stage == WorkFlightStage::Boarding) {
            Entity pilot = kNoEntity;
            int in = 0;
            int coming = 0;
            for (const auto [e, fare] : reg.view<const CraftFare>().each()) {
                if (fare.craft != f.craft) {
                    continue;
                }
                in += fare.seat != CraftFare::kNoSeat ? 1 : 0;
                coming += fare.seat == CraftFare::kNoSeat ? 1 : 0;
                pilot = fare.seat == 0 ? e : pilot;
            }
            const bool unmanned = in == 0 && aircraft_.spec(a->def)->comesWhenCalled && coming == 0;
            if (in > 0 && pilot == kNoEntity) {
                // The one at the controls got out: the next one moves up.
                for (const auto [e, fare] : reg.view<CraftFare>().each()) {
                    if (fare.craft == f.craft && fare.seat != CraftFare::kNoSeat && (pilot == kNoEntity || reg.get<CraftFare>(pilot).seat > fare.seat)) {
                        pilot = e;
                    }
                }
                reg.get<CraftFare>(pilot).seat = 0;
            }
            if ((in == 0 && !unmanned) || !free(*a)) {
                over();
                continue;
            }
            const int64_t waited = now() - f.since;
            const bool full = in >= places(*a);
            if (unmanned || full || waited > kCraftWaitMost || (coming == 0 && waited > (places(*a) == 1 ? 0 : (f.up ? kCraftWaitUp : kCraftWaitHome)))) {
                std::string why;
                if (!planWay(*a, f) || !aircraft_.ferry(f.craft, pilot, why)) {
                    over();
                    continue;
                }
                f.stage = WorkFlightStage::Flying;
                f.since = now();
            }
        } else if (a->phase == AircraftPhase::Parked || a->phase == AircraftPhase::Settling) {
            ++flown_;  // down: at its pad, or wherever a player at the controls set it
            over();
            continue;
        } else if (a->rider != kNoEntity && reg.all_of<PlayerControl>(a->rider)) {
            aircraft_.takeOver(f.craft);  // the player has the controls now
        } else if (a->phase == AircraftPhase::Flying && a->order == AircraftOrder::Ferry && f.stage == WorkFlightStage::Flying) {
            const std::array<float, 3>& to = f.way[static_cast<size_t>(f.next)];
            const bool last = f.next + 1 >= static_cast<int>(f.way.size());
            if (craftLen(to[0] - a->x, to[1] - a->y) < (last ? 1.5f : 3.0f) && std::fabs(to[2] - a->z) < 3.0f && craftLen(a->vx, a->vy) < 3.0f) {
                if (last) {
                    f.stage = WorkFlightStage::Landing;
                    f.since = now();
                    aircraft_.setDown(f.craft, static_cast<float>(f.pad.x) + 0.5f, static_cast<float>(f.pad.y) + 0.5f, f.yaw);
                } else {
                    ++f.next;
                }
            }
            if (f.stage == WorkFlightStage::Flying) {
                const std::array<float, 3>& next = f.way[static_cast<size_t>(f.next)];
                aircraft_.ferryTo(f.craft, next[0], next[1], next[2]);
                aircraft_.keepPlace(f.craft, static_cast<float>(f.pad.x) + 0.5f, static_cast<float>(f.pad.y) + 0.5f, f.yaw, f.pad.level);
            }
        }
        ++i;
    }
    if (now() % kCraftStrandedEvery == 0) {
        lookAfterStranded();
        bringEmptyHome();
    }
}

void WorkFlights::sync() {
    entt::registry& reg = things_.registry();
    for (const auto [e, fare] : reg.view<CraftFare>().each()) {
        const Aircraft* a = fare.seat != CraftFare::kNoSeat ? aircraft_.find(fare.craft) : nullptr;
        Position* pos = a != nullptr ? reg.try_get<Position>(e) : nullptr;
        if (pos == nullptr) {
            continue;
        }
        const bool down = a->phase == AircraftPhase::Parked || a->phase == AircraftPhase::Settling || a->phase == AircraftPhase::Spooling ||
                          a->phase == AircraftPhase::Taxiing;
        pos->x = a->x;
        pos->y = a->y;
        pos->level = down ? levelOf(*a) : 0;
        fare.lift = std::max(0.0f, a->z - map_.heightAt(a->x, a->y, pos->level));
    }
}

void WorkFlights::writeView(Snapshot& out) const {
    const entt::registry& reg = things_.registry();
    for (const auto [e, s] : reg.view<const Stranded>().each()) {
        const auto it = std::lower_bound(out.things.begin(), out.things.end(), e, [](const ThingView& v, Entity value) { return v.id < value; });
        if (it != out.things.end() && it->id == e) {
            it->stranded = s.told;
        }
    }
    for (const auto [e, fare] : reg.view<const CraftFare>().each()) {
        const Aircraft* a = fare.seat != CraftFare::kNoSeat ? aircraft_.find(fare.craft) : nullptr;
        const AircraftSpec* s = a != nullptr ? aircraft_.spec(a->def) : nullptr;
        const auto it = std::lower_bound(out.things.begin(), out.things.end(), e, [](const ThingView& v, Entity value) { return v.id < value; });
        if (s == nullptr || it == out.things.end() || it->id != e) {
            continue;
        }
        const size_t at = fare.seat > 0 ? static_cast<size_t>(fare.seat - 1) * 3 : 0;
        if (fare.seat > 0 && at + 2 < s->seats.size()) {
            aircraft_.bodyPoint(*a, s->seats[at], -s->seats[at + 1], s->seats[at + 2], it->x, it->y, it->z);
        } else {
            aircraft_.seatAt(*a, it->x, it->y, it->z);
        }
        it->riding = a->id;
        it->rideSeat = fare.seat;
        it->vx = a->vx / static_cast<float>(kStepsPerRealSecondAt1x);
        it->vy = a->vy / static_cast<float>(kStepsPerRealSecondAt1x);
        it->posture = PawnPosture::Sit;
        it->facingX = std::cos(a->yaw);
        it->facingY = std::sin(a->yaw);
    }
}

void WorkFlights::hashState(StateHasher& h) const {
    h.add(static_cast<uint64_t>(saved_.flights.size()));
    for (const WorkFlight& f : saved_.flights) {
        h.add(f.craft);
        h.add(static_cast<uint64_t>(f.stage));
        h.add(f.since);
        h.add(f.pad.x);
        h.add(f.pad.y);
        h.add(f.next);
    }
    h.add(static_cast<uint64_t>(saved_.pads.size()));
    h.add(static_cast<uint64_t>(saved_.bases.size()));
}

void WorkFlights::hashThing(Entity e, StateHasher& h) const {
    const entt::registry& reg = things_.registry();
    if (const CraftFare* fare = reg.try_get<CraftFare>(e)) {
        h.add(fare->craft);
        h.add(static_cast<uint64_t>(fare->seat));
        h.add(fare->to.x);
        h.add(fare->to.y);
        h.add(fare->since);
        h.add(fare->lift);
    }
    if (const Stranded* s = reg.try_get<Stranded>(e)) {
        h.add(s->since);
        h.add(s->told);
    }
}

}  // namespace colony
