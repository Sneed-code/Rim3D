// People on the roads between the towns, and the colony's own cars on their way out and home (docs/design/road-traffic.md).
#include "ColonySim/RoadTraffic.h"

#include "ColonySim/Aircraft.h"
#include "ColonySim/Caravans.h"
#include "ColonySim/Clock.h"
#include "ColonySim/Colonist.h"
#include "ColonySim/Convoys.h"
#include "ColonySim/Defs.h"
#include "ColonySim/Economy.h"
#include "ColonySim/Fighters.h"
#include "ColonySim/Hash.h"
#include "ColonySim/Health.h"
#include "ColonySim/Map.h"
#include "ColonySim/MountCalls.h"
#include "ColonySim/Movement.h"
#include "ColonySim/Prisoners.h"
#include "ColonySim/Raids.h"
#include "ColonySim/Random.h"
#include "ColonySim/Regions.h"
#include "ColonySim/Riding.h"
#include "ColonySim/Things.h"
#include "ColonySim/Trade.h"
#include "ColonySim/World.h"

#include <entt/entity/registry.hpp>

#include <algorithm>
#include <cmath>
#include <limits>

namespace colony {

namespace {

// Names are prefixed because Unreal's unity builds merge .cpp files together.
constexpr float kRoadPi = 3.14159265f;
constexpr int kRoadStuckSteps = 60;
constexpr int kRoadBackSteps = 75;
constexpr float kRoadBackMps = 1.8f;
constexpr int kRoadRoundSteps = 200;      // back from whoever won't move, far enough to swing out round them
constexpr float kRoadBehindM = 4.2f;      // from the car's middle: it doesn't back into anybody nearer than this
constexpr int kRoadPatience = 240;       // steps behind somebody in the way before it goes round them
constexpr int kRoadBoardSteps = 900;      // half a minute to walk back to the car and get in
constexpr float kRoadOffM = 6.0f;        // so far from its lane a car is off the road
constexpr float kRoadOffMps = 3.5f;
constexpr float kRoadHardTurn = 0.12f;    // radians off its nose
constexpr float kRoadLongStepM = 5.0f;
constexpr int kRoadTries = 7;            // ways looked for before they leave the car and walk
constexpr int kRoadEdgeSteps = 90;       // it waits so long at the line for the next map to take it
constexpr float kRoadEdgeM = 3.5f;
constexpr float kRoadPastM = 4.0f;       // one connected world: its way goes on so far over the line
constexpr float kRoadPersonM = 0.6f;     // half a body and a little
constexpr float kRoadCarHalfM = 1.1f;
constexpr int64_t kRoadLongestLook = 240;  // game seconds of the calendar one look covers
constexpr float kRoadDoorM = 40.0f;      // nobody of the colony's this near: they go indoors
constexpr float kRoadGoneM = 70.0f;      // ...and here nobody sees a stranded one go

float roadDist(float ax, float ay, float bx, float by) { return std::sqrt((ax - bx) * (ax - bx) + (ay - by) * (ay - by)); }

float roadMid(int cell) { return static_cast<float>(cell) + 0.5f; }

float roadAngle(float from, float to) {
    float a = to - from;
    while (a > kRoadPi) {
        a -= 2.0f * kRoadPi;
    }
    while (a < -kRoadPi) {
        a += 2.0f * kRoadPi;
    }
    return a;
}

float roadStopSpeed(float brake, float room) { return room <= 0.0f ? 0.0f : std::sqrt(2.0f * brake * room); }

float roadShare(uint64_t& roll) {  // 0 to 1, the next of a traveller's own
    roll = splitMix64(roll);
    return static_cast<float>(static_cast<double>(roll >> 40) / static_cast<double>(1ull << 24));
}

// Metres along this line until a car so wide meets something solid, below 0 when it is clear. What stands where it starts doesn't
// count: it got there somehow.
float roadSolidAt(const Map& map, const RidingSystem& riding, float ax, float ay, float bx, float by, float half) {
    const float len = std::hypot(bx - ax, by - ay);
    if (len < 0.01f) {
        return -1.0f;
    }
    const float nx = (bx - ax) / len;
    const float ny = (by - ay) / len;
    for (float d = 1.0f; d <= len; d += 0.5f) {
        for (const float side : {0.0f, half, -half}) {
            const CellPos c{static_cast<int>(std::floor(ax + nx * d - ny * side)), static_cast<int>(std::floor(ay + ny * d + nx * side)), 0};
            if (map.inBounds(c) && (!riding.openCell(c) || map.obstacleDm(c) > 0)) {
                return d;
            }
        }
    }
    return -1.0f;
}

// Nobody and no machine right behind it.
bool roadClearBehind(const Things& things, const AircraftSystem& machines, const Aircraft& a) {
    const float nx = std::cos(a.yaw);
    const float ny = std::sin(a.yaw);
    const auto behind = [&](float x, float y, float wide) {
        const float back = -((x - a.x) * nx + (y - a.y) * ny);
        return back > 0.0f && back < kRoadBehindM && std::fabs((x - a.x) * ny - (y - a.y) * nx) < wide;
    };
    for (const auto [e, mover, pos] : things.registry().view<const Mover, const Position>(entt::exclude<Rider>).each()) {
        (void)mover;
        if (pos.level == 0 && things.spawned(e) && behind(pos.x, pos.y, kRoadCarHalfM + 0.6f)) {
            return false;
        }
    }
    return std::none_of(machines.all().begin(), machines.all().end(), [&](const Aircraft& other) {
        return other.id != a.id && std::fabs(other.z - a.z) < 2.5f && behind(other.x, other.y, 2.0f * kRoadCarHalfM);
    });
}

}  // namespace

const char* roadPhaseName(RoadPhase phase) {
    switch (phase) {
        case RoadPhase::Drive: return "on the road";
        case RoadPhase::Stay: return "parked";
        case RoadPhase::Board: return "getting in";
        case RoadPhase::Fight: return "fighting";
        case RoadPhase::Walk: return "on foot";
        case RoadPhase::Edge: return "leaving";
    }
    return "?";
}

RoadTrafficRules RoadTrafficRules::read(const DefDatabase& defs) {
    RoadTrafficRules r;
    const Def* d = defs.find("Rules", "RoadTrafficRules");
    if (d == nullptr) {
        return r;
    }
    r.present = true;
    const auto whole = [&](const char* name, int& v, int least) { v = std::max(least, static_cast<int>(d->number(name, v))); };
    const auto real = [&](const char* name, float& v) { v = std::max(0.0f, static_cast<float>(d->number(name, static_cast<double>(v)))); };
    whole("lookEverySeconds", r.lookEverySeconds, 1);
    whole("perTown", r.perTown, 0);
    whole("nearestTowns", r.nearestTowns, 1);
    whole("mostTiles", r.mostTiles, 1);
    whole("mostHere", r.mostHere, 0);
    whole("mapMin", r.mapMin, 0);
    real("secondsPerTileWheels", r.secondsPerTileWheels);
    real("secondsPerTileHorse", r.secondsPerTileHorse);
    r.secondsPerTileWheels = std::max(60.0f, r.secondsPerTileWheels);
    r.secondsPerTileHorse = std::max(60.0f, r.secondsPerTileHorse);
    real("awayHoursMin", r.awayHoursMin);
    real("awayHoursMax", r.awayHoursMax);
    real("restHoursMin", r.restHoursMin);
    real("restHoursMax", r.restHoursMax);
    real("homeMinutes", r.homeMinutes);
    real("replaceDays", r.replaceDays);
    real("speed", r.speed);
    real("townSpeed", r.townSpeed);
    real("townReach", r.townReach);
    real("laneM", r.laneM);
    real("strollM", r.strollM);
    real("strollMinutes", r.strollMinutes);
    real("sightM", r.sightM);
    real("dangerM", r.dangerM);
    real("quietSeconds", r.quietSeconds);
    r.speed = std::max(2.0f, r.speed);
    r.townSpeed = std::max(2.0f, r.townSpeed);
    for (size_t i = 0; i < d->count("machines"); ++i) {
        r.machines.push_back(d->textAt("machines", i));
    }
    for (size_t i = 0; i < d->count("machineTechs"); ++i) {
        r.machineTechs.push_back(d->textAt("machineTechs", i));
    }
    r.mount = d->text("mount", r.mount);
    r.traderKind = d->text("traderKind", r.traderKind);
    real("caravanFactor", r.caravanFactor);
    real("caravanThrottle", r.caravanThrottle);
    real("fuelLeft", r.fuelLeft);
    whole("outingPeople", r.outingPeople, 1);
    whole("outingStayAtHome", r.outingStayAtHome, 0);
    whole("outingTiles", r.outingTiles, 0);
    real("outingHours", r.outingHours);
    real("outingEveryDays", r.outingEveryDays);
    whole("outingFrom", r.outingFrom, 0);
    whole("outingTo", r.outingTo, 0);
    return r;
}

RoadTraffic::RoadTraffic(Things& things, Map& map, HealthSystem& health, FighterSystem& fighters, RaidSystem& raids, TradeSystem& trade, ConvoySystem& convoys,
                         AircraftSystem& aircraft, RidingSystem& riding, MountCallSystem& calls, CaravanSystem& caravans, const DefDatabase& defs,
                         const GameTime& time, Rng& rng)
    : things_(things),
      map_(map),
      health_(health),
      fighters_(fighters),
      raids_(raids),
      trade_(trade),
      convoys_(convoys),
      aircraft_(aircraft),
      riding_(riding),
      calls_(calls),
      caravans_(caravans),
      defs_(defs),
      time_(time),
      rng_(rng),
      rules_(RoadTrafficRules::read(defs)) {}

int64_t RoadTraffic::now() const { return time_.seconds; }

void RoadTraffic::setEconomy(Economy* economy, const World* world, int tile, bool home) {
    economy_ = economy != nullptr && economy->rules().present && rules_.present ? economy : nullptr;
    world_ = world;
    tile_ = tile;
    home_ = home;
    known_ = false;
}

// ---- Who goes where ------------------------------------------------------------------------------

const std::vector<RoadTraveller>& RoadTraffic::travellers() const {
    if (known_) {
        return travellers_;
    }
    known_ = true;
    travellers_.clear();
    here_.clear();
    if (economy_ == nullptr || world_ == nullptr) {
        return travellers_;
    }
    const int towns = economy_->orbit();  // the last one is the ships overhead
    const auto& list = economy_->state().towns;
    const auto apart = [&](int a, int b) {
        int dx = std::abs(world_->tileX(a) - world_->tileX(b));
        dx = std::min(dx, world_->width() - dx);
        return std::max(dx, std::abs(world_->tileY(a) - world_->tileY(b)));
    };
    std::vector<const Def*> people(static_cast<size_t>(std::max(0, towns)), nullptr);
    for (int i = 0; i < towns; ++i) {
        const int tile = list[static_cast<size_t>(i)].tile;
        const int settlement = tile >= 0 ? world_->tile(tile).settlement : kNoSettlement;
        const Def* faction = settlement != kNoSettlement ? defs_.find("Factions", world_->settlements()[static_cast<size_t>(settlement)].faction) : nullptr;
        people[static_cast<size_t>(i)] = faction != nullptr && faction->flag("canTrade") && faction->count("traderKinds") > 0 ? faction : nullptr;
    }
    for (int i = 0; i < towns; ++i) {
        const Def* faction = people[static_cast<size_t>(i)];
        if (faction == nullptr) {
            continue;
        }
        const int from = list[static_cast<size_t>(i)].tile;
        std::vector<std::pair<int, int>> near;
        for (int k = 0; k < towns; ++k) {
            if (k != i && people[static_cast<size_t>(k)] != nullptr && apart(from, list[static_cast<size_t>(k)].tile) * 3 <= rules_.mostTiles * 2) {
                near.emplace_back(apart(from, list[static_cast<size_t>(k)].tile), k);
            }
        }
        std::sort(near.begin(), near.end());
        if (near.empty()) {
            continue;
        }
        near.resize(std::min(near.size(), static_cast<size_t>(rules_.nearestTowns)));
        const std::string tech = faction->text("techLevel");
        const bool wheels = !rules_.machines.empty() && std::find(rules_.machineTechs.begin(), rules_.machineTechs.end(), tech) != rules_.machineTechs.end();
        for (int n = 0; n < rules_.perTown; ++n) {
            uint64_t roll = splitMix64(world_->seed() ^ (static_cast<uint64_t>(i + 1) * 0x9E3779B97F4A7C15ULL) ^ static_cast<uint64_t>(n + 1));
            RoadTraveller t;
            t.key = static_cast<uint32_t>(i * 64 + n + 1);
            t.home = i;
            t.to = near[static_cast<size_t>(roadShare(roll) * static_cast<float>(near.size())) % near.size()].second;
            t.faction = faction->defName();
            t.people = 1 + (roadShare(roll) < 0.5f ? 1 : 0);
            const float pick = roadShare(roll);
            if (wheels) {
                t.machine = rules_.machines[static_cast<size_t>(pick * static_cast<float>(rules_.machines.size())) % rules_.machines.size()];
                const DefId def = defs_.idOf("Things", t.machine);
                const AircraftSpec* spec = def.valid() ? aircraft_.spec(def) : nullptr;
                if (spec == nullptr || !spec->ground || !spec->rideable) {
                    t.machine.clear();
                } else {
                    t.people = std::min(t.people, 1 + static_cast<int>(spec->seats.size() / 3));
                }
            }
            t.leg = static_cast<int64_t>(t.machine.empty() ? rules_.secondsPerTileHorse : rules_.secondsPerTileWheels);
            const auto hours = [&](float a, float b) { return static_cast<int64_t>((a + (std::max(a, b) - a) * roadShare(roll)) * static_cast<float>(kSecondsPerHour)); };
            t.away = hours(rules_.awayHoursMin, rules_.awayHoursMax);
            t.rest = hours(rules_.restHoursMin, rules_.restHoursMax);
            roll = splitMix64(roll);
            t.offset = static_cast<int64_t>(roll % static_cast<uint64_t>(30 * kSecondsPerDay));
            travellers_.push_back(std::move(t));
        }
    }
    // Whose road goes over this tile: only those whose two towns lie round it are worth looking for their road.
    for (size_t k = 0; k < travellers_.size(); ++k) {
        const RoadTraveller& t = travellers_[k];
        const int a = list[static_cast<size_t>(t.home)].tile;
        const int b = list[static_cast<size_t>(t.to)].tile;
        if (tile_ < 0 || apart(a, tile_) + apart(tile_, b) > 2 * apart(a, b) + 8) {
            continue;
        }
        const std::vector<int>& way = routeOf(t);
        const auto on = std::find(way.begin(), way.end(), tile_);
        if (on != way.end() && way.size() >= 2 && static_cast<int>(way.size()) <= rules_.mostTiles) {
            here_.emplace_back(static_cast<uint32_t>(k), static_cast<int>(on - way.begin()));
        }
    }
    return travellers_;
}

const std::vector<int>& RoadTraffic::routeOf(const RoadTraveller& t) const { return economy_->route(t.home, t.to, false); }

int RoadTraffic::placeOf(const RoadTraveller& t, int64_t at, bool& outward, bool& standing) const {
    const auto n = static_cast<int64_t>(routeOf(t).size());
    const int64_t trip = n * t.leg;
    const int64_t round = 2 * trip + t.away + t.rest;
    int64_t s = (at + t.offset) % round;
    outward = true;
    standing = false;
    if (s < trip) {
        return static_cast<int>(s / t.leg);
    }
    s -= trip;
    if (s < t.away) {
        standing = true;
        return static_cast<int>(n - 1);
    }
    s -= t.away;
    outward = false;
    if (s < trip) {
        return static_cast<int>(n - 1 - s / t.leg);
    }
    standing = true;
    return 0;
}

int RoadTraffic::colonyNear(float x, float y, float reach) const {
    const entt::registry& reg = things_.registry();
    int n = 0;
    for (const auto [e, person, pos] : reg.view<const Colonist, const Position>().each()) {
        (void)person;
        if (roadDist(pos.x, pos.y, x, y) <= reach && fighters_.factionOf(e) == kPlayerFaction && !reg.all_of<Prisoner>(e)) {
            ++n;
        }
    }
    return n;
}

void RoadTraffic::middle(float& x, float& y) const {
    x = static_cast<float>(map_.width()) * 0.5f;
    y = static_cast<float>(map_.height()) * 0.5f;
    if (home_) {
        raids_.colonyMiddle(x, y);
    }
    for (const Visit& v : trade_.state().visits) {
        if (v.kind == VisitKind::Settlement && v.range > 0) {
            x = roadMid(v.spot.x);
            y = roadMid(v.spot.y);
        }
    }
}

void RoadTraffic::look() {
    const int64_t before = std::max(state_.lookedAt, now() - kRoadLongestLook);
    state_.lookedAt = now();
    if (economy_ == nullptr || world_ == nullptr || rules_.mostHere <= 0 || map_.width() < rules_.mapMin || map_.height() < rules_.mapMin || before >= now() ||
        colonyNear(0.0f, 0.0f, std::numeric_limits<float>::max()) == 0) {
        return;
    }
    travellers();
    int guests = static_cast<int>(std::count_if(state_.runs.begin(), state_.runs.end(), [](const RoadRun& r) { return r.key != 0; }));
    for (const auto& [k, at] : here_) {
        const RoadTraveller& t = travellers_[k];
        bool outward = false;
        bool standing = false;
        bool wasOut = false;
        bool wasStanding = false;
        const int was = placeOf(t, before, wasOut, wasStanding);
        const int is = placeOf(t, now(), outward, standing);
        if (is != at || standing || (was == is && wasOut == outward && wasStanding == standing) || guests >= rules_.mostHere) {
            continue;
        }
        if (std::any_of(state_.runs.begin(), state_.runs.end(), [&](const RoadRun& r) { return r.key == t.key; })) {
            continue;  // the one that is parked here drives home by itself
        }
        if (const auto it = busy().find(t.key); it != busy().end() && it->second > now()) {
            continue;
        }
        if (economy_->state().towns[static_cast<size_t>(t.home)].gone || economy_->state().towns[static_cast<size_t>(t.to)].gone) {
            continue;
        }
        const std::vector<int>& way = routeOf(t);
        const int last = static_cast<int>(way.size()) - 1;
        const auto side = [&](int i) { return i < 0 || i > last ? -1 : world_->directionTo(tile_, way[static_cast<size_t>(i)]); };
        Passage p;
        p.in = side(outward ? at - 1 : at + 1);
        p.out = side(outward ? at + 1 : at - 1);
        p.staying = p.out < 0;
        std::string ignored;
        guests += come(t, p, ignored) ? 1 : 0;
    }
    std::erase_if(busy(), [this](const auto& b) { return b.second <= now(); });
}

bool RoadTraffic::bring(uint32_t key, std::string& error) {
    if (economy_ == nullptr || world_ == nullptr) {
        error = "no towns here";
        return false;
    }
    travellers();
    for (const auto& [k, at] : here_) {
        const RoadTraveller& t = travellers_[k];
        if (key != 0 && t.key != key) {
            continue;
        }
        if (std::any_of(state_.runs.begin(), state_.runs.end(), [&](const RoadRun& r) { return r.key == t.key; })) {
            continue;
        }
        const std::vector<int>& way = routeOf(t);
        const int last = static_cast<int>(way.size()) - 1;
        Passage p;
        p.in = at > 0 ? world_->directionTo(tile_, way[static_cast<size_t>(at - 1)]) : -1;
        p.out = at < last ? world_->directionTo(tile_, way[static_cast<size_t>(at + 1)]) : -1;
        p.staying = p.out < 0;
        if (come(t, p, error)) {
            return true;
        }
    }
    if (error.empty()) {
        error = "nobody's road goes over this ground";
    }
    return false;
}

// ---- The way -------------------------------------------------------------------------------------

// From the corners of the road's middle to a lane: everybody keeps to the right.
void RoadTraffic::lay(const std::vector<CellPos>& path, int callAt, bool out, RoadRun& run) const {
    run.way.clear();
    run.next = 1;
    run.callAt = callAt;
    const bool wheels = run.craft != 0 || !run.leaving;
    const float w = static_cast<float>(map_.width());
    const float h = static_cast<float>(map_.height());
    struct Lane {
        float x, y, nx, ny, side;
    };
    std::vector<Lane> lanes;
    for (size_t i = 0; i < path.size(); ++i) {
        const float x = roadMid(path[i].x);
        const float y = roadMid(path[i].y);
        const CellPos a = path[i > 0 ? i - 1 : 0];
        const CellPos b = path[std::min(i + 1, path.size() - 1)];
        float dx = static_cast<float>(b.x - a.x);
        float dy = static_cast<float>(b.y - a.y);
        const float len = std::max(0.01f, std::sqrt(dx * dx + dy * dy));
        dx /= len;
        dy /= len;
        float side = wheels ? rules_.laneM : 0.0f;
        // Where they stop they pull over, off the road's middle.
        side = static_cast<int>(i) == callAt ? 2.0f * rules_.laneM : side;
        while (side > 0.2f) {  // y goes down the map: this is the right hand
            const CellPos c{static_cast<int>(std::floor(x - dy * side)), static_cast<int>(std::floor(y + dx * side)), 0};
            const CellPos on{static_cast<int>(std::floor(x - dy * (side + 0.9f))), static_cast<int>(std::floor(y + dx * (side + 0.9f))), 0};
            if (map_.inBounds(c) && riding_.openCell(c) && map_.obstacleDm(c) == 0 && map_.inBounds(on) && riding_.openCell(on)) {
                break;
            }
            side -= 0.4f;
        }
        lanes.push_back({x, y, -dy, dx, std::max(0.0f, side)});
    }
    // Between the corners too nothing stands in the lane: else nearer to the road's middle.
    for (size_t i = 0; i + 1 < lanes.size(); ++i) {
        Lane& a = lanes[i];
        Lane& b = lanes[i + 1];
        while (a.side + b.side > 0.0f &&
               roadSolidAt(map_, riding_, a.x + a.nx * a.side, a.y + a.ny * a.side, b.x + b.nx * b.side, b.y + b.ny * b.side, 0.9f) >= 0.0f) {
            a.side = std::max(0.0f, a.side - 0.4f);
            b.side = std::max(0.0f, b.side - 0.4f);
        }
    }
    for (const Lane& l : lanes) {
        run.way.emplace_back(l.x + l.nx * l.side, l.y + l.ny * l.side);
    }
    if (out && joined_ && run.way.size() >= 2) {
        // Straight on over the line.
        const auto [x, y] = run.way.back();
        const float left = x;
        const float right = w - x;
        const float top = y;
        const float low = h - y;
        const float least = std::min({left, right, top, low});
        run.way.emplace_back(least == left ? -kRoadPastM : least == right ? w + kRoadPastM : x,
                             least == left || least == right ? y : least == top ? -kRoadPastM : h + kRoadPastM);
    }
}

bool RoadTraffic::planWay(const RoadTraveller& t, const Passage& p, RoadRun& run) const {
    std::vector<CellPos> path;
    int callAt = -1;
    bool road = false;
    const bool wheels = !t.machine.empty();
    const AircraftSpec* spec = wheels ? aircraft_.spec(defs_.idOf("Things", t.machine)) : nullptr;
    if (!convoys_.wayOver(p.in, p.out, p.staying, wheels, spec, path, callAt, road) || path.size() < 2 || (wheels && !road)) {
        return false;
    }
    lay(path, callAt, true, run);
    return true;
}

bool RoadTraffic::come(const RoadTraveller& t, const Passage& p, std::string& error) {
    RoadRun run;
    run.key = t.key;
    run.faction = t.faction;
    run.cameAt = now();
    run.quietSince = now();
    if (p.in < 0 && p.out < 0) {
        error = "it goes nowhere";
        return false;
    }
    if (trade_.hostile(t.faction) && home_) {
        error = "they go round the colony";
        return false;
    }
    if (!planWay(t, p, run)) {
        error = "there is no road for them here";
        return false;
    }
    const auto [x, y] = run.way[0];
    if (p.in < 0 && colonyNear(x, y, kRoadDoorM) > 0) {
        error = "nobody comes out of nowhere in front of the colony's people";
        return false;
    }
    // Not into somebody who stands there.
    for (const Aircraft& other : aircraft_.all()) {
        if (roadDist(other.x, other.y, x, y) < 6.0f) {
            error = "something stands in their way";
            return false;
        }
    }
    CellPos entry{std::clamp(static_cast<int>(x), 0, map_.width() - 1), std::clamp(static_cast<int>(y), 0, map_.height() - 1), 0};
    if (!trade_.startConvoy(t.faction, rules_.traderKind, entry, 1, std::max(0, t.people - 1), {}, 20 + static_cast<int>(rng_.below(100)), t.to, run.visit, error)) {
        return false;
    }
    const std::vector<int>& way = routeOf(t);
    const auto next = [&](int dir) { return dir < 0 ? -1 : world_->neighbour(tile_, dir); };
    run.fromTile = next(p.in);
    run.nextTile = next(p.out >= 0 ? p.out : p.in);
    run.staying = p.staying;
    run.homecoming = p.staying && way.front() == tile_;
    const Visit* visit = trade_.convoy(run.visit);
    run.people = visit->members;
    if (const auto lead = std::find(run.people.begin(), run.people.end(), visit->trader); lead != run.people.end()) {
        std::rotate(run.people.begin(), lead, lead + 1);
    }
    const float yaw = std::atan2(run.way[1].second - y, run.way[1].first - x);
    std::string ignored;
    if (!t.machine.empty()) {
        const float in = 2.0f;  // its whole length on the map
        const float px = std::clamp(x, in, static_cast<float>(map_.width()) - in);
        const float py = std::clamp(y, in, static_cast<float>(map_.height()) - in);
        if (!aircraft_.spawn(defs_.idOf("Things", t.machine), px, py, yaw, visit->side, run.craft, ignored)) {
            run.craft = 0;
        }
        for (const Entity e : run.people) {
            if (run.craft != 0) {
                riding_.mountCraft(e, run.craft, 255, false, ignored);
            }
        }
    } else {
        const DefId horse = defs_.idOf("Things", rules_.mount);
        entt::registry& reg = things_.registry();
        for (const Entity e : run.people) {
            const Entity h = horse.valid() && riding_.spec(horse) != nullptr ? things_.spawn(horse, cellOf(reg.get<Position>(e))) : kNoEntity;
            if (h == kNoEntity) {
                continue;
            }
            if (riding_.mount(e, h, false, ignored, true)) {
                reg.emplace_or_replace<OwnRide>(e, OwnRide{h, 0});
            } else {
                things_.destroy(h);
            }
        }
    }
    run.phase = run.craft != 0 || t.machine.empty() ? RoadPhase::Drive : RoadPhase::Walk;
    run.id = state_.nextId++;
    tag(run, true);
    // On no other map until it is through here.
    busy()[t.key] = now() + 2 * t.leg;
    state_.runs.push_back(std::move(run));
    return true;
}

const RoadRun* RoadTraffic::find(uint32_t id) const {
    for (const RoadRun& r : state_.runs) {
        if (r.id == id) {
            return &r;
        }
    }
    return nullptr;
}

const RoadRun* RoadTraffic::runOf(uint32_t craft) const {
    for (const RoadRun& r : state_.runs) {
        if (craft != 0 && r.craft == craft) {
            return &r;
        }
    }
    return nullptr;
}

void RoadTraffic::tag(const RoadRun& run, bool on) {
    entt::registry& reg = things_.registry();
    for (const Entity e : run.people) {
        if (!reg.valid(e)) {
            continue;
        }
        if (on && run.craft != 0) {
            reg.emplace_or_replace<RoadDriver>(e, RoadDriver{run.id});
        } else {
            reg.remove<RoadDriver>(e);
        }
    }
}

void RoadTraffic::drop(uint32_t id) {
    std::erase_if(state_.runs, [&](const RoadRun& r) {
        if (r.id == id) {
            tag(r, false);
            return true;
        }
        return false;
    });
}

void RoadTraffic::forget(Entity thing) {
    for (RoadRun& r : state_.runs) {
        std::erase(r.people, thing);
    }
}

// ---- Once a game second --------------------------------------------------------------------------

void RoadTraffic::step() {
    if (now() - state_.lookedAt >= rules_.lookEverySeconds) {
        look();
    }
    std::vector<uint32_t> over;
    for (size_t i = 0; i < state_.runs.size(); ++i) {
        RoadRun& run = state_.runs[i];
        if (!(run.key != 0 ? think(run) : thinkOwn(run))) {
            over.push_back(run.id);
        }
    }
    for (const uint32_t id : over) {
        drop(id);
    }
}

bool RoadTraffic::aboard(const RoadRun& run, Entity e) const {
    const Rider* r = riding_.of(e);
    return r != nullptr && run.craft != 0 && r->craft == run.craft;
}

bool RoadTraffic::where(const RoadRun& run, float& x, float& y) const {
    if (const Aircraft* a = run.craft != 0 ? aircraft_.find(run.craft) : nullptr; a != nullptr) {
        x = a->x;
        y = a->y;
        return true;
    }
    const entt::registry& reg = things_.registry();
    for (const Entity e : run.people) {
        if (things_.spawned(e) && reg.all_of<Position>(e)) {
            x = reg.get<Position>(e).x;
            y = reg.get<Position>(e).y;
            return true;
        }
    }
    return false;
}

// Whether somebody comes for them: an enemy of their own who is out to fight, or the colony's when it is their enemy.
bool RoadTraffic::threatened(const RoadRun& run, float x, float y) const {
    const entt::registry& reg = things_.registry();
    const Visit* visit = trade_.convoy(run.visit);
    if (visit == nullptr) {
        return false;
    }
    const bool enemies = trade_.hostile(run.faction);
    for (const auto [e, f, pos] : reg.view<const Fighter, const Position>(entt::exclude<Visitor, Prisoner>).each()) {
        const float d = roadDist(pos.x, pos.y, x, y);
        if (d > rules_.dangerM || pos.level != 0 || f.mode == FightMode::Flee || health_.incapacitated(e)) {
            continue;
        }
        const FactionId side = fighters_.sideOf(e);
        if (side == visit->side) {
            continue;
        }
        if (std::find(run.people.begin(), run.people.end(), f.target) != run.people.end() && f.target != kNoEntity) {
            return true;
        }
        if (side == kPlayerFaction) {
            if (enemies && d <= rules_.sightM && f.drafted) {
                return true;
            }
        } else if (d <= rules_.sightM && aircraft_.hostile(visit->side, e)) {
            return true;
        }
    }
    return false;
}

bool RoadTraffic::think(RoadRun& run) {
    entt::registry& reg = things_.registry();
    Visit* visit = trade_.convoy(run.visit);
    // The dead and those who can't go on are left behind.
    for (size_t i = 0; i < run.people.size();) {
        const Entity e = run.people[i];
        const bool there = things_.spawned(e);
        const Health* h = there ? reg.try_get<Health>(e) : nullptr;
        if (there && !health_.incapacitated(e) && !reg.all_of<Prisoner>(e) && (h == nullptr || !h->dead)) {
            ++i;
            continue;
        }
        if (there) {
            reg.remove<RoadDriver>(e);
            if (run.phase != RoadPhase::Fight) {
                trade_.takeOut(e);
            }
        }
        run.people.erase(run.people.begin() + static_cast<std::ptrdiff_t>(i));
    }
    visit = trade_.convoy(run.visit);
    if (visit == nullptr || run.people.empty()) {
        // Nobody left. It is a while before somebody else has a reason to go that way.
        busy()[run.key] = now() + static_cast<int64_t>(rules_.replaceDays * static_cast<float>(kSecondsPerDay));
        if (visit != nullptr) {
            trade_.convoyOver(run.visit);
        }
        return false;
    }
    if (run.phase == RoadPhase::Edge) {
        ++run.atEdge;
        if (run.atEdge > kRoadEdgeSteps / 30) {
            finish(run, true);
            return false;
        }
        return true;
    }
    const Aircraft* const car = run.craft != 0 ? aircraft_.find(run.craft) : nullptr;
    if (run.craft != 0 && (car == nullptr || (car->phase != AircraftPhase::Parked && car->phase != AircraftPhase::Flying) ||
                           (car->rider != kNoEntity && std::find(run.people.begin(), run.people.end(), car->rider) == run.people.end()))) {
        // Wrecked, on its roof, or somebody has driven off in it.
        getOut(run);
        tag(run, false);
        run.craft = 0;
        if (run.phase != RoadPhase::Fight) {
            run.phase = RoadPhase::Walk;
        }
    }
    float x = 0.0f;
    float y = 0.0f;
    where(run, x, y);
    if (run.phase == RoadPhase::Fight) {
        bool busyFighting = threatened(run, x, y);
        for (const Entity e : run.people) {
            const Fighter* f = reg.try_get<Fighter>(e);
            busyFighting = busyFighting || (f != nullptr && f->target != kNoEntity);
        }
        if (busyFighting) {
            run.quietSince = now();
        }
        if (static_cast<float>(now() - run.quietSince) < rules_.quietSeconds) {
            return true;
        }
        trade_.convoyArms(run.visit, false);
        run.staying = false;  // they have had enough of this place
        run.held = 0;
        run.phase = run.craft != 0 ? RoadPhase::Board : reg.any_of<OwnRide>(run.people.front()) ? RoadPhase::Drive : RoadPhase::Walk;
        again(run);
        return true;
    }
    if (visit->phase == VisitPhase::Defending || threatened(run, x, y)) {
        getOut(run);
        run.phase = RoadPhase::Fight;
        run.quietSince = now();
        trade_.convoyArms(run.visit, true);
        return true;
    }
    switch (run.phase) {
        case RoadPhase::Drive:
            if (run.craft == 0) {
                walkOn(run);
            }
            break;
        case RoadPhase::Walk: walkOn(run); break;
        case RoadPhase::Stay: {
            if (run.homecoming) {
                if (now() >= run.until && colonyNear(x, y, kRoadDoorM) == 0) {
                    finish(run, true);
                    return false;
                }
                stroll(run);
                break;
            }
            // The calendar says when they go home.
            bool outward = false;
            bool standing = false;
            const auto t = std::find_if(travellers().begin(), travellers().end(), [&](const RoadTraveller& k) { return k.key == run.key; });
            if (t != travellers().end()) {
                placeOf(*t, now(), outward, standing);
            }
            // Whoever has come all this way stays a while, also when they were late.
            const auto least = static_cast<int64_t>((rules_.awayHoursMax + 1.0f - rules_.awayHoursMin) * static_cast<float>(kSecondsPerHour));
            const bool rested = now() >= run.until - least;
            if (t == travellers().end() || (rested && !outward && !standing) || now() >= run.until) {
                run.held = 0;
                run.phase = run.craft != 0 ? RoadPhase::Board : RoadPhase::Drive;
                run.staying = false;
                break;
            }
            stroll(run);
            break;
        }
        case RoadPhase::Board:
            if (allIn(run)) {
                run.phase = RoadPhase::Drive;
                run.held = 0;
                run.stuck = 0;
                run.backing = 0;
                run.tries = 0;
            } else if (++run.held > 4 * kRoadBoardSteps) {
                getOut(run);  // one of them can't get back to it: they all walk
                tag(run, false);
                run.craft = 0;
                run.held = 0;
                run.phase = RoadPhase::Walk;
            }
            break;
        default: break;
    }
    return true;
}

// Gets everybody who isn't in the car to it, and in.
bool RoadTraffic::allIn(RoadRun& run) {
    entt::registry& reg = things_.registry();
    const Aircraft* a = aircraft_.find(run.craft);
    if (a == nullptr) {
        return false;
    }
    bool all = true;
    std::string ignored;
    for (const Entity e : run.people) {
        if (aboard(run, e)) {
            all = all && riding_.of(e)->boarding == 0;
            continue;
        }
        all = false;
        if (riding_.of(e) != nullptr) {
            riding_.dismount(e, ignored);
            continue;
        }
        if (riding_.mountCraft(e, run.craft, 255, true, ignored)) {
            reg.emplace_or_replace<RoadDriver>(e, RoadDriver{run.id});
            continue;
        }
        const Position& pos = reg.get<Position>(e);
        // It stands so on a bank or by a wall that they can't come right up to it: a long step in, or nobody is there to see it.
        if (run.held > kRoadBoardSteps && (roadDist(pos.x, pos.y, a->x, a->y) < kRoadLongStepM || colonyNear(pos.x, pos.y, kRoadGoneM) == 0) &&
            riding_.mountCraft(e, run.craft, 255, false, ignored)) {
            reg.emplace_or_replace<RoadDriver>(e, RoadDriver{run.id});
            continue;
        }
        const CellPos goal = besideCar(run.craft, pos.x, pos.y);
        const Fighter* f = reg.try_get<Fighter>(e);
        if (goal.x >= 0 && f != nullptr && !(f->hasGoal && f->goal == goal)) {
            trade_.sendTo(e, goal);
        }
    }
    if (all && a->rider == kNoEntity) {  // everybody sits, nobody drives
        const Entity e = run.people.front();
        riding_.dismount(e, ignored);
        riding_.mountCraft(e, run.craft, 0, false, ignored);
        return false;
    }
    return all;
}

void RoadTraffic::getOut(RoadRun& run) {
    std::string ignored;
    entt::registry& reg = things_.registry();
    for (const Entity e : run.people) {
        if (reg.valid(e) && riding_.of(e) != nullptr) {
            riding_.dismount(e, ignored);
        }
        reg.remove<RoadDriver>(e);
        if (Fighter* f = reg.try_get<Fighter>(e); f != nullptr && things_.spawned(e) && reg.all_of<Visitor>(e)) {
            f->hasGoal = true;
            f->goal = cellOf(reg.get<Position>(e));
            fighters_.replan(e);
        }
    }
}

// There: they stretch their legs.
void RoadTraffic::arrive(RoadRun& run) {
    getOut(run);
    run.phase = RoadPhase::Stay;
    run.strollAt = now() + 20;
    const float hours = run.homecoming ? rules_.homeMinutes / 60.0f : rules_.awayHoursMax + 1.0f;
    run.until = now() + static_cast<int64_t>(hours * static_cast<float>(kSecondsPerHour));
}

void RoadTraffic::stroll(RoadRun& run) {
    if (now() < run.strollAt) {
        return;
    }
    run.strollAt = now() + static_cast<int64_t>(rules_.strollMinutes * 60.0f * (0.6f + 0.8f * rng_.unit()));
    float x = 0.0f;
    float y = 0.0f;
    where(run, x, y);
    float mx = 0.0f;
    float my = 0.0f;
    middle(mx, my);
    const entt::registry& reg = things_.registry();
    for (const Entity e : run.people) {
        const CellPos at = cellOf(reg.get<Position>(e));
        for (int tries = 0; tries < 12; ++tries) {
            // Round the car at first, then on toward the place itself.
            const float share = 0.5f * rng_.unit();
            const float cx = x + (mx - x) * share;
            const float cy = y + (my - y) * share;
            const CellPos c{static_cast<int>(cx + (rng_.unit() - 0.5f) * 2.0f * rules_.strollM), static_cast<int>(cy + (rng_.unit() - 0.5f) * 2.0f * rules_.strollM), 0};
            if (map_.inBounds(c) && map_.walkable(c) && !map_.isDoor(c) && map_.obstacleDm(c) == 0 && map_.roof(c) == Roof::None && map_.regions().canReach(at, c)) {
                trade_.sendTo(e, c);
                break;
            }
        }
    }
}

bool RoadTraffic::atEnd(const RoadRun& run, float x, float y) const {
    const float w = static_cast<float>(map_.width());
    const float h = static_cast<float>(map_.height());
    if (joined_ && run.key != 0) {
        return x < 0.2f || y < 0.2f || x > w - 0.2f || y > h - 0.2f;
    }
    const auto [ex, ey] = run.way.back();
    return (x < kRoadEdgeM || y < kRoadEdgeM || x > w - kRoadEdgeM || y > h - kRoadEdgeM) && roadDist(x, y, ex, ey) < 12.0f;
}

// Riders, and those whose car is gone: the first along the way, the others behind.
void RoadTraffic::walkOn(RoadRun& run) {
    entt::registry& reg = things_.registry();
    const Entity first = run.people.front();
    const Position& pos = reg.get<Position>(first);
    const int corners = static_cast<int>(run.way.size());
    while (run.next < corners - 1) {
        const auto [wx, wy] = run.way[static_cast<size_t>(run.next)];
        if (roadDist(pos.x, pos.y, wx, wy) > 3.0f) {
            break;
        }
        ++run.next;
        if (run.next - 1 == run.callAt && run.staying) {
            arrive(run);
            return;
        }
    }
    const float w = static_cast<float>(map_.width());
    const float h = static_cast<float>(map_.height());
    const auto [ex, ey] = run.way.back();
    if (run.next >= corners - 1 && (pos.x < kRoadEdgeM || pos.y < kRoadEdgeM || pos.x > w - kRoadEdgeM || pos.y > h - kRoadEdgeM) &&
        roadDist(pos.x, pos.y, ex, ey) < 14.0f) {
        run.phase = RoadPhase::Edge;
        run.atEdge = 0;
        return;
    }
    const auto cell = [&](float x, float y) {
        return CellPos{std::clamp(static_cast<int>(std::floor(x)), 1, map_.width() - 2), std::clamp(static_cast<int>(std::floor(y)), 1, map_.height() - 2), 0};
    };
    const auto [wx, wy] = run.way[static_cast<size_t>(run.next)];
    for (size_t i = 0; i < run.people.size(); ++i) {
        const Entity e = run.people[i];
        CellPos goal = cell(wx, wy);
        if (i > 0) {
            const auto [bx, by] = run.way[static_cast<size_t>(run.next - 1)];
            const float d = std::max(0.1f, roadDist(wx, wy, bx, by));
            const float back = 4.0f * static_cast<float>(i);
            goal = cell(pos.x + (wx - bx) / d * (10.0f - back), pos.y + (wy - by) / d * (10.0f - back));
            if (!map_.walkable(goal) || map_.isDoor(goal) || !map_.regions().canReach(cellOf(reg.get<Position>(e)), goal)) {
                goal = cell(wx, wy);
            }
        }
        const Fighter* f = reg.try_get<Fighter>(e);
        if (f != nullptr && (!f->hasGoal || std::abs(f->goal.x - goal.x) + std::abs(f->goal.y - goal.y) > (i > 0 ? 4 : 0))) {
            trade_.sendTo(e, goal);
        }
    }
}

// Off the map, or indoors: the people, what they rode and the visit.
void RoadTraffic::finish(RoadRun& run, bool gone) {
    tag(run, false);
    if (gone) {
        const std::vector<Entity> people = run.people;
        run.people.clear();
        for (const Entity e : people) {
            if (things_.spawned(e)) {
                raids_.leaveMap(e);
            }
        }
        if (run.craft != 0 && aircraft_.find(run.craft) != nullptr) {
            aircraft_.takeAway(run.craft);  // it stood empty at the door
        }
    }
    trade_.convoyOver(run.visit);
    const auto t = std::find_if(travellers().begin(), travellers().end(), [&](const RoadTraveller& k) { return k.key == run.key; });
    busy()[run.key] = now() + (t != travellers().end() ? t->leg / 2 : 0);
}

void RoadTraffic::leave(uint32_t id) {
    for (RoadRun& run : state_.runs) {
        if (run.id == id && run.key != 0) {
            finish(run, true);
            drop(id);
            return;
        }
    }
}

// From where it stands to the nearest corner still ahead of it.
void RoadTraffic::again(RoadRun& run) const {
    float x = 0.0f;
    float y = 0.0f;
    if (!where(run, x, y) || run.way.size() < 2) {
        return;
    }
    float best = std::numeric_limits<float>::max();
    int pick = run.next;
    for (int i = std::max(1, run.next - 3); i < static_cast<int>(run.way.size()); ++i) {
        const float d = roadDist(run.way[static_cast<size_t>(i)].first, run.way[static_cast<size_t>(i)].second, x, y);
        if (d < best && i <= run.next + 6) {
            best = d;
            pick = i;
        }
    }
    run.next = std::min(static_cast<int>(run.way.size()) - 1, pick);
}

// ---- Every step: the wheel -----------------------------------------------------------------------

void RoadTraffic::steer() {
    for (RoadRun& run : state_.runs) {
        if (run.craft != 0 && run.phase == RoadPhase::Drive) {
            drive(run);
        }
    }
}

// How far it is to the nearest thing it would hit: people it sees through RidingSystem's eyes, here other machines.
float RoadTraffic::roomAhead(const RoadRun& run, const Aircraft& a, float look, float brake, float& atX, float& atY) {
    const float nx = std::cos(a.yaw);
    const float ny = std::sin(a.yaw);
    float most = std::numeric_limits<float>::max();
    for (const Aircraft& other : aircraft_.all()) {
        if (other.id == run.craft || std::fabs(other.z - a.z) > 2.5f) {
            continue;
        }
        const float dx = other.x - a.x;
        const float dy = other.y - a.y;
        const float ahead = dx * nx + dy * ny;
        if (ahead <= 0.0f || ahead > look + 4.0f) {
            continue;
        }
        const float in = std::min(1.5f, ahead / std::max(2.0f, std::hypot(a.vx, a.vy)));
        const float side = dx * ny - dy * nx;
        const float then = side + (other.vx * ny - other.vy * nx) * in;
        const float wide = 2.0f * kRoadCarHalfM + 0.2f;
        if (std::min(std::fabs(side), std::fabs(then)) > wide && side * then > 0.0f) {
            continue;
        }
        const float v = roadStopSpeed(brake, ahead - 5.0f) + std::max(0.0f, other.vx * nx + other.vy * ny);
        if (v < most) {
            most = v;
            atX = other.x;
            atY = other.y;
        }
    }
    return most;
}

// Round something that stands in the way: out to the left of it and back.
void RoadTraffic::around(RoadRun& run, float x, float y) const {
    const Aircraft& a = *aircraft_.find(run.craft);
    const auto [wx, wy] = run.way[static_cast<size_t>(run.next)];
    float dx = wx - a.x;
    float dy = wy - a.y;
    const float len = std::max(0.1f, std::sqrt(dx * dx + dy * dy));
    dx /= len;
    dy /= len;
    for (const float side : {-3.4f, 3.4f, -4.6f, 4.6f}) {  // the left first
        std::vector<std::pair<float, float>> by;
        bool open = true;
        for (const float along : {-1.0f, 5.0f}) {
            const float px = x + dx * along - dy * side;
            const float py = y + dy * along + dx * side;
            for (int oy = -1; oy <= 1; ++oy) {
                for (int ox = -1; ox <= 1; ++ox) {
                    const CellPos c{static_cast<int>(std::floor(px)) + ox, static_cast<int>(std::floor(py)) + oy, 0};
                    open = open && map_.inBounds(c) && riding_.openCell(c) && map_.obstacleDm(c) == 0;
                }
            }
            by.emplace_back(px, py);
        }
        if (!open) {
            continue;
        }
        // What it passes on the way is done with, but never the place it stops at.
        while (run.next < static_cast<int>(run.way.size()) - 1 && run.next != run.callAt &&
               roadDist(run.way[static_cast<size_t>(run.next)].first, run.way[static_cast<size_t>(run.next)].second, x, y) < 6.0f) {
            ++run.next;
        }
        run.way.insert(run.way.begin() + run.next, by.begin(), by.end());
        if (run.callAt >= run.next) {
            run.callAt += 2;
        }
        return;
    }
}

void RoadTraffic::drive(RoadRun& run) {
    const Aircraft* const car = aircraft_.find(run.craft);
    const AircraftSpec* const spec = car != nullptr ? aircraft_.spec(car->def) : nullptr;
    if (spec == nullptr || car->rider == kNoEntity) {
        run.held = 0;
        run.phase = car != nullptr && run.phase == RoadPhase::Drive ? RoadPhase::Board : run.phase;
        return;
    }
    const Aircraft& a = *car;
    const AircraftSpec& s = *spec;
    const Entity driver = a.rider;
    const float noseX = std::cos(a.yaw);
    const float noseY = std::sin(a.yaw);
    const float speed = a.vx * noseX + a.vy * noseY;
    AircraftInput in;
    in.steerYaw = a.yaw;
    std::string ignored;
    for (const Entity e : run.people) {
        if (const Rider* r = riding_.of(e); r != nullptr && r->boarding > 0) {
            aircraft_.pilot(driver, in, ignored);  // somebody is still getting in
            return;
        }
    }
    const int corners = static_cast<int>(run.way.size());
    const int stop = run.staying && run.callAt >= run.next ? run.callAt : corners - 1;  // the corner it halts at
    while (run.next < corners) {
        const auto [cx, cy] = run.way[static_cast<size_t>(run.next)];
        const auto [bx, by] = run.way[static_cast<size_t>(run.next - 1)];
        const float leg = roadDist(bx, by, cx, cy);
        const float along = leg > 1.0e-3f ? ((a.x - bx) * (cx - bx) + (a.y - by) * (cy - by)) / leg : leg;
        const float d = roadDist(a.x, a.y, cx, cy);
        if (d > 1.8f && !(along >= leg - 0.4f && d < 6.0f)) {
            break;
        }
        if (run.next == stop && std::fabs(speed) > 0.5f && (!joined_ || run.staying || (run.key == 0 && !run.leaving))) {
            break;  // it has to stand first
        }
        ++run.next;
        if (run.next - 1 == run.callAt && run.staying) {
            run.phase = RoadPhase::Stay;  // think() lets them out
            break;
        }
    }
    const bool out = run.key != 0 || run.leaving;
    if (out && run.phase == RoadPhase::Drive && (atEnd(run, a.x, a.y) || run.next >= corners)) {
        run.phase = RoadPhase::Edge;
        run.atEdge = 0;
        return;
    }
    if (run.phase == RoadPhase::Stay || run.next >= corners) {
        aircraft_.pilot(driver, in, ignored);  // no throttle: it brakes
        if (std::fabs(speed) < 0.3f) {
            if (run.key != 0) {
                arrive(run);
            } else {
                run.phase = RoadPhase::Stay;
            }
        } else {
            run.phase = RoadPhase::Drive;
            run.next = std::min(run.next, corners);
        }
        return;
    }
    // The spot to steer at: on its leg, a little ahead, on round the corner.
    const auto [wx, wy] = run.way[static_cast<size_t>(run.next)];
    const auto [fx, fy] = run.way[static_cast<size_t>(run.next - 1)];
    const float leg = std::max(1.0e-3f, roadDist(fx, fy, wx, wy));
    const float along = std::clamp(((a.x - fx) * (wx - fx) + (a.y - fy) * (wy - fy)) / leg, 0.0f, leg);
    float ahead = std::clamp(std::fabs(speed) * 0.7f, 3.0f, 10.0f);
    float atX = wx;
    float atY = wy;
    if (along + ahead < leg) {
        atX = fx + (wx - fx) / leg * (along + ahead);
        atY = fy + (wy - fy) / leg * (along + ahead);
    } else {
        // Along as many short legs as it takes.
        ahead -= leg - along;
        for (int i = run.next + 1; i <= stop && ahead > 0.0f; ++i) {
            const auto [px, py] = run.way[static_cast<size_t>(i - 1)];
            const auto [nx, ny] = run.way[static_cast<size_t>(i)];
            const float on = std::max(1.0e-3f, roadDist(px, py, nx, ny));
            const float part = std::min(on, ahead);
            atX = px + (nx - px) / on * part;
            atY = py + (ny - py) / on * part;
            ahead -= on;
        }
    }
    const float dx = atX - a.x;
    const float dy = atY - a.y;
    const float dist = std::max(0.1f, std::sqrt(dx * dx + dy * dy));
    const float brake = 0.5f * s.brake;
    float mx = 0.0f;
    float my = 0.0f;
    middle(mx, my);
    const bool town = (home_ || !trade_.state().visits.empty()) && roadDist(a.x, a.y, mx, my) < rules_.townReach;
    float want = std::min(town ? rules_.townSpeed : rules_.speed, 0.8f * s.maxSpeed);
    const float off = std::fabs(roadAngle(a.yaw, std::atan2(dy, dx)));
    if (off > 0.12f) {
        const float round = dist / (2.0f * std::sin(std::min(off, kRoadPi * 0.5f)));
        want = std::min(want, std::max(2.2f, std::sqrt(0.45f * s.rollG * 9.81f * round)));
    }
    // Beside its road the ground is rough and may fall away: slowly, back to it.
    if (roadDist(a.x, a.y, fx + (wx - fx) / leg * along, fy + (wy - fy) / leg * along) > kRoadOffM) {
        want = std::min(want, kRoadOffMps);
    }
    // Slow for every bend it can't take at speed, as far ahead as it would have to brake for it.
    float far = roadDist(a.x, a.y, wx, wy);
    const float seen = speed * speed / (2.0f * brake) + 10.0f;
    for (int i = run.next; i < stop && far < seen; ++i) {
        const auto [px, py] = run.way[static_cast<size_t>(i - 1)];
        const auto [qx, qy] = run.way[static_cast<size_t>(i)];
        const auto [nx, ny] = run.way[static_cast<size_t>(i + 1)];
        const float bend = std::fabs(roadAngle(std::atan2(qy - py, qx - px), std::atan2(ny - qy, nx - qx)));
        const float corner = std::max(2.8f, rules_.speed * (1.0f - bend / 1.4f));
        want = std::min(want, std::sqrt(corner * corner + 2.0f * brake * std::max(0.0f, far - 3.0f)));
        far += roadDist(qx, qy, nx, ny);
    }
    if (!out || run.staying || !joined_) {
        float left = roadDist(a.x, a.y, wx, wy);
        for (int i = run.next + 1; i <= stop && left < seen; ++i) {
            left += roadDist(run.way[static_cast<size_t>(i - 1)].first, run.way[static_cast<size_t>(i - 1)].second, run.way[static_cast<size_t>(i)].first,
                             run.way[static_cast<size_t>(i)].second);
        }
        if (run.staying || !out) {
            want = std::min(want, std::max(1.2f, roadStopSpeed(brake, left - 0.5f)));
        }
    }
    // Whoever is in the way, on foot or on wheels: it waits, and never drives anybody down.
    float inX = a.x + noseX * 4.0f;
    float inY = a.y + noseY * 4.0f;
    const float people = riding_.roomFor(driver, std::max(0.0f, speed), brake);
    const float cars = roomAhead(run, a, speed * speed / (2.0f * brake) + 6.0f, brake, inX, inY);
    const float room = std::min(people, cars);
    want = std::min(want, room);
    // And whatever has been put on the road since: a wall, a crate, a wreck's pieces.
    float solid = std::numeric_limits<float>::max();
    {
        float px = a.x;
        float py = a.y;
        float gone = 0.0f;
        for (int i = run.next; i <= stop && gone < seen; ++i) {
            const auto [qx, qy] = run.way[static_cast<size_t>(i)];
            const float at = roadSolidAt(map_, riding_, px, py, qx, qy, 0.6f);
            if (at >= 0.0f) {
                solid = std::max(0.0f, gone + at - 2.8f);
                break;
            }
            gone += roadDist(px, py, qx, qy);
            px = qx;
            py = qy;
        }
        want = std::min(want, roadStopSpeed(brake, solid));
    }
    const bool shut = solid < 0.3f;
    const bool waits = room < 0.6f;
    run.held = waits ? run.held + 1 : 0;
    if (run.held > kRoadPatience) {
        run.held = 0;
        around(run, inX, inY);
        run.backing = kRoadRoundSteps;
    }
    if (run.backing > 0 && !roadClearBehind(things_, aircraft_, a)) {
        run.backing = 0;
    }
    if (run.backing > 0) {
        --run.backing;
        // At a walk, as anybody backs: at full speed it turned over on a slope.
        const float back = speed > -kRoadBackMps ? -std::min(1.0f, s.reverseSpeed) : 0.0f;
        in.fx = noseX * back;
        in.fy = noseY * back;
    } else if (waits) {
        run.stuck = 0;
    } else {
        const float throttle = shut ? 0.0f : std::clamp(want / s.maxSpeed, 0.11f, 1.0f);
        in.fx = dx / dist * throttle;
        in.fy = dy / dist * throttle;
        if (speed > want + 1.5f && off > kRoadHardTurn) {
            // Too fast for so sharp a turn: brake first, then turn in. It rolled over on a hillside.
            const float yaw = a.yaw + (roadAngle(a.yaw, std::atan2(dy, dx)) > 0.0f ? kRoadHardTurn : -kRoadHardTurn);
            in.fx = std::cos(yaw) * throttle;
            in.fy = std::sin(yaw) * throttle;
        }
        if (std::fabs(speed) < 0.4f) {
            if (++run.stuck > kRoadStuckSteps) {
                run.stuck = 0;
                const float w = static_cast<float>(map_.width());
                const float h = static_cast<float>(map_.height());
                if (out && !run.staying && (a.x < kRoadEdgeM || a.y < kRoadEdgeM || a.x > w - kRoadEdgeM || a.y > h - kRoadEdgeM) &&
                    roadDist(a.x, a.y, run.way.back().first, run.way.back().second) < 12.0f) {
                    run.phase = RoadPhase::Edge;  // a step in the ground right at the line: it is as good as over
                    run.atEdge = 0;
                    return;
                }
                run.backing = kRoadBackSteps;
                ++run.tries;
                // Another way to a corner a little further on.
                const int to = std::min(stop, run.next + 2 * run.tries);
                const auto [tx, ty] = run.way[static_cast<size_t>(to)];
                std::vector<std::pair<float, float>> way;
                const CellPos goal{std::clamp(static_cast<int>(tx), 1, map_.width() - 2), std::clamp(static_cast<int>(ty), 1, map_.height() - 2), 0};
                if (calls_.wayTo(true, a.def, a.x, a.y, goal, 3.0f, way) && way.size() >= 2) {
                    const int old = to - run.next;
                    run.way.erase(run.way.begin() + run.next, run.way.begin() + to);
                    run.way.insert(run.way.begin() + run.next, way.begin(), way.end());
                    if (run.callAt >= run.next) {
                        run.callAt += static_cast<int>(way.size()) - old;
                    }
                }
                if (run.tries > kRoadTries) {
                    if (run.key != 0) {
                        // They give the car up and go on foot; nobody sees it go when nobody is near.
                        if (colonyNear(a.x, a.y, kRoadGoneM) == 0) {
                            run.phase = RoadPhase::Edge;
                            run.nextTile = -1;
                            run.atEdge = kRoadEdgeSteps;
                        } else {
                            getOut(run);
                            tag(run, false);
                            run.craft = 0;
                            run.phase = RoadPhase::Walk;
                        }
                    } else {
                        run.phase = RoadPhase::Stay;  // this is as far as it goes
                    }
                    return;
                }
            }
        } else if (speed > 3.0f) {
            run.stuck = 0;
        }
    }
    aircraft_.pilot(driver, in, ignored);
}

// ---- The colony's own ----------------------------------------------------------------------------

int RoadTraffic::seatsOf(uint32_t craft) const {
    const Aircraft* a = aircraft_.find(craft);
    return a != nullptr ? seatsOf(*a) : 0;
}

CellPos RoadTraffic::besideCar(uint32_t craft, float x, float y) const {
    CellPos goal{-1, -1, 0};
    const Aircraft* a = aircraft_.find(craft);
    // Near enough to get in from anywhere in that cell.
    const AircraftSpec* const spec = a != nullptr ? aircraft_.spec(a->def) : nullptr;
    const float reach = spec != nullptr ? std::clamp(spec->mountReach - 0.6f, 1.5f, 2.6f) : 2.6f;
    const CellPos from{static_cast<int>(x), static_cast<int>(y), 0};
    float best = std::numeric_limits<float>::max();
    for (int i = 0; a != nullptr && i < 49; ++i) {
        const CellPos c{static_cast<int>(a->x) + i % 7 - 3, static_cast<int>(a->y) + i / 7 - 3, 0};
        const float off = map_.inBounds(c) ? roadDist(roadMid(c.x), roadMid(c.y), a->x, a->y) : 0.0f;
        const float d = roadDist(roadMid(c.x), roadMid(c.y), x, y);
        if (off >= 1.2f && off <= reach && d < best && map_.walkable(c) && map_.regions().canReach(from, c)) {
            best = d;
            goal = c;
        }
    }
    return goal;
}

bool RoadTraffic::getIn(Entity pawn, uint32_t craft) {
    std::string ignored;
    if (!riding_.mountCraft(pawn, craft, 255, true, ignored)) {
        return false;
    }
    things_.registry().emplace_or_replace<RoadDriver>(pawn, RoadDriver{});
    return true;
}

void RoadTraffic::letOut(Entity pawn) {
    std::string ignored;
    if (const Rider* r = riding_.of(pawn); r != nullptr && r->craft != 0 && things_.registry().all_of<RoadDriver>(pawn)) {
        riding_.dismount(pawn, ignored);
    }
    things_.registry().remove<RoadDriver>(pawn);
}

bool RoadTraffic::seated(Entity pawn) const {
    const Rider* r = riding_.of(pawn);
    return r != nullptr && r->boarding == 0;
}

double RoadTraffic::caravanFactor(const std::vector<uint32_t>& cars, const std::vector<Aircraft>& rides) const {
    double slowest = 0.0;
    const auto with = [&](const Aircraft& a) {
        const AircraftSpec* s = aircraft_.spec(a.def);
        const double top = s == nullptr || a.fuel == 0.0f ? 0.0 : static_cast<double>(s->maxSpeed * rules_.caravanFactor);
        slowest = top <= 0.0 ? -1.0 : slowest == 0.0 ? top : std::min(slowest, top);
    };
    for (const uint32_t id : cars) {
        if (const Aircraft* a = aircraft_.find(id); a != nullptr && slowest >= 0.0) {
            with(*a);
        }
    }
    for (const Aircraft& a : rides) {
        if (slowest >= 0.0) {
            with(a);
        }
    }
    return std::max(0.0, slowest);
}

void RoadTraffic::burn(std::vector<Aircraft>& rides, double rate) const {
    for (Aircraft& a : rides) {
        const AircraftSpec* s = aircraft_.spec(a.def);
        if (s == nullptr || !aircraft_.burnsFuel(a)) {
            continue;
        }
        a.fuel = a.fuel < 0.0f ? s->fuelTank : a.fuel;
        a.fuel = std::max(0.0f, a.fuel - s->fuelPerMinute * rules_.caravanThrottle * static_cast<float>(rate) / 1800.0f);
    }
}

Aircraft RoadTraffic::takeOff(uint32_t craft) {
    Aircraft body;
    if (const Aircraft* a = aircraft_.find(craft); a != nullptr) {
        body = *a;
    }
    if (const RoadRun* run = runOf(craft); run != nullptr) {
        const RoadRun copy = *run;
        for (const Entity e : copy.people) {
            things_.registry().remove<Rider>(e);
        }
        drop(copy.id);
    }
    aircraft_.takeAway(craft);
    body.defName = defs_.get(body.def).defName();  // for saves
    body.rider = kNoEntity;
    body.vx = body.vy = body.vz = 0.0f;
    body.input = AircraftInput{};
    return body;
}

int RoadTraffic::seatsOf(const Aircraft& body) const {
    const AircraftSpec* s = aircraft_.spec(body.def);
    return s != nullptr && s->ground && s->rideable ? 1 + static_cast<int>(s->seats.size() / 3) : 0;
}

bool RoadTraffic::usable(uint32_t craft) const {
    const Aircraft* a = aircraft_.find(craft);
    return a != nullptr && (a->phase == AircraftPhase::Parked || a->phase == AircraftPhase::Flying) && a->fuel != 0.0f;
}

std::vector<uint32_t> RoadTraffic::carsFor(int people, float x, float y) const {
    std::vector<uint32_t> out;
    if (!rules_.present || !state_.carsOn || (owner_ != nullptr && !owner_->state_.carsOn)) {
        return out;
    }
    const entt::registry& reg = things_.registry();
    std::vector<std::pair<float, uint32_t>> near;
    for (const Aircraft& a : aircraft_.all()) {
        const AircraftSpec* s = aircraft_.spec(a.def);
        // One the player calls its own, or has just driven, is left where it is.
        if (s == nullptr || !s->ground || !s->rideable || s->robot || s->boat || a.faction != static_cast<uint32_t>(kPlayerFaction) || a.phase != AircraftPhase::Parked ||
            a.rider != kNoEntity || a.own.mount != 0 || !a.workUse || a.id == riding_.saved().playersCraft || runOf(a.id) != nullptr ||
            (aircraft_.burnsFuel(a) && a.fuel >= 0.0f && aircraft_.fuelShare(a) < std::max(0.5f, rules_.fuelLeft))) {
            continue;
        }
        bool taken = false;
        for (const auto [e, r] : reg.view<const Rider>().each()) {
            taken = taken || r.craft == a.id;
        }
        for (const Caravan& c : caravans_.caravans()) {
            taken = taken || std::find(c.cars.begin(), c.cars.end(), a.id) != c.cars.end();
        }
        if (!taken) {
            near.emplace_back(roadDist(a.x, a.y, x, y), a.id);
        }
    }
    std::sort(near.begin(), near.end());
    // The one that takes them all, else the nearest ones until everybody sits.
    for (const auto& [d, id] : near) {
        if (seatsOf(id) >= people) {
            return {id};
        }
    }
    for (const auto& [d, id] : near) {
        if (people <= 0) {
            break;
        }
        out.push_back(id);
        people -= seatsOf(id);
    }
    if (people > 0) {
        out.clear();
    }
    return out;
}

bool RoadTraffic::sendOut(int caravan, uint32_t craft, const std::vector<Entity>& people, CellPos exit) {
    const Aircraft* a = aircraft_.find(craft);
    if (a == nullptr || people.empty()) {
        return false;
    }
    RoadRun run;
    run.caravan = caravan;
    run.leaving = true;
    run.craft = craft;
    run.people = people;
    run.cameAt = now();
    if (!calls_.wayTo(true, a->def, a->x, a->y, exit, 4.0f, run.way) || run.way.size() < 2) {
        return false;
    }
    if (home_) {
        aircraft_.setBase(craft, tile_);  // it comes back to where it stands
    }
    run.id = state_.nextId++;
    tag(run, true);
    state_.runs.push_back(std::move(run));
    return true;
}

bool RoadTraffic::bringIn(Aircraft body, const std::vector<Entity>& people, CellPos entry) {
    entt::registry& reg = things_.registry();
    float mx = 0.0f;
    float my = 0.0f;
    middle(mx, my);
    const float yaw = std::atan2(my - roadMid(entry.y), mx - roadMid(entry.x));
    CellPos spot = entry;
    const bool room = !room_ || room_(entry, spot);
    // Where it goes: back to its own place, else up to where people live, else off the way a little.
    CellPos park{static_cast<int>(body.baseX), static_cast<int>(body.baseY), 0};
    const bool own = body.baseTile == tile_ && map_.inBounds(park);
    if (own) {
        body.baseTile = -1;
    }
    body.x = roadMid(spot.x);
    body.y = roadMid(spot.y);
    body.defName.clear();
    const uint32_t craft = aircraft_.bringOver(body);
    aircraft_.place(craft, body.x, body.y, yaw);
    if (!room || !usable(craft)) {
        return true;  // it stands there, and they go on by foot
    }
    if (!own) {
        // As near as friends may come; before a place that is no friend's they stop well short of it.
        const Visit* folk = nullptr;
        for (const Visit& v : trade_.state().visits) {
            folk = v.kind == VisitKind::Settlement ? &v : folk;
        }
        const bool foes = folk != nullptr && trade_.hostile(folk->faction);
        const float far = roadDist(body.x, body.y, mx, my);
        const float go = foes || (folk == nullptr && !home_) ? std::min(30.0f, 0.3f * far) : std::max(0.0f, far - (folk != nullptr ? static_cast<float>(folk->range) + 6.0f : 18.0f));
        const float share = far > 1.0f ? go / far : 0.0f;
        const CellPos want{static_cast<int>(body.x + (mx - body.x) * share), static_cast<int>(body.y + (my - body.y) * share), 0};
        if (!room_ || !room_(want, park)) {
            return true;
        }
    }
    RoadRun run;
    run.craft = craft;
    run.cameAt = now();
    std::string ignored;
    for (const Entity e : people) {
        if (riding_.mountCraft(e, craft, 255, false, ignored)) {
            run.people.push_back(e);
        }
    }
    if (run.people.empty() || !calls_.wayTo(true, body.def, body.x, body.y, park, own ? 2.0f : 6.0f, run.way) || run.way.size() < 2) {
        for (const Entity e : run.people) {
            riding_.dismount(e, ignored);
        }
        return true;
    }
    for (const Entity e : run.people) {
        reg.emplace_or_replace<CaravanMember>(e, CaravanMember{0});  // no other work until they are there
    }
    run.id = state_.nextId++;
    tag(run, true);
    state_.runs.push_back(std::move(run));
    return true;
}

void RoadTraffic::callOff(uint32_t craft) {
    if (const RoadRun* run = runOf(craft); run != nullptr) {
        RoadRun copy = *run;
        getOut(copy);
        drop(copy.id);
    }
}

bool RoadTraffic::thinkOwn(RoadRun& run) {
    entt::registry& reg = things_.registry();
    const auto done = [&](bool off) {
        if (off) {
            getOut(run);
        }
        for (const Entity e : run.people) {
            reg.remove<RoadDriver>(e);
            if (const CaravanMember* m = reg.try_get<CaravanMember>(e); m != nullptr && m->caravan == 0) {
                reg.remove<CaravanMember>(e);
            }
        }
        return false;
    };
    if (run.leaving && caravans_.find(run.caravan) == nullptr) {
        return done(true);  // called off
    }
    std::erase_if(run.people, [&](Entity e) { return !things_.spawned(e); });
    if (run.people.empty() || !usable(run.craft)) {
        return done(true);
    }
    // The player's hand, a fight or a wound: they get out, and whoever is drafted does as told.
    for (const Entity e : run.people) {
        if (reg.any_of<PlayerControl, Fighter>(e) || health_.incapacitated(e) || !aboard(run, e)) {
            const Fighter* f = reg.try_get<Fighter>(e);
            return done(!reg.all_of<PlayerControl>(e) && !(f != nullptr && f->drafted));
        }
    }
    if (run.phase == RoadPhase::Stay && !run.leaving) {
        return done(true);
    }
    if (run.phase == RoadPhase::Stay) {
        return done(true);  // no way through: on foot from here
    }
    return true;  // at the edge the caravan takes it over (CaravanSystem::stepForming)
}

// ---- One connected world -------------------------------------------------------------------------

bool RoadTraffic::canTakeOver(const RoadRun& from, int fromTile) const {
    if (economy_ == nullptr || world_ == nullptr || from.key == 0) {
        return false;
    }
    const auto t = std::find_if(travellers().begin(), travellers().end(), [&](const RoadTraveller& k) { return k.key == from.key; });
    if (t == travellers().end()) {
        return false;
    }
    Passage p;
    RoadRun trial;
    return passageFrom(*t, fromTile, p) && planWay(*t, p, trial);  // asked before anybody is taken off their own map
}

// Where somebody who comes over from that tile goes on to, on this one.
bool RoadTraffic::passageFrom(const RoadTraveller& t, int fromTile, Passage& p) const {
    const std::vector<int>& way = routeOf(t);
    const auto here = std::find(way.begin(), way.end(), tile_);
    const auto there = std::find(way.begin(), way.end(), fromTile);
    if (here == way.end() || there == way.end()) {
        return false;
    }
    const int next = static_cast<int>(here - way.begin()) + (here > there ? 1 : -1);
    p.in = world_->directionTo(tile_, fromTile);
    p.out = next >= 0 && next < static_cast<int>(way.size()) ? world_->directionTo(tile_, way[static_cast<size_t>(next)]) : -1;
    p.staying = p.out < 0;
    return true;
}

bool RoadTraffic::takeOver(const RoadRun& from, const std::vector<Entity>& people, uint32_t craft, int fromTile, uint32_t visit) {
    const auto t = std::find_if(travellers().begin(), travellers().end(), [&](const RoadTraveller& k) { return k.key == from.key; });
    if (t == travellers().end()) {
        return false;
    }
    Passage p;
    if (!passageFrom(*t, fromTile, p)) {
        return false;
    }
    RoadRun run;
    run.key = from.key;
    run.faction = from.faction;
    run.visit = visit;
    run.craft = craft;
    run.people = people;
    run.cameAt = now();
    run.quietSince = now();
    if (!planWay(*t, p, run)) {
        return false;
    }
    run.fromTile = fromTile;
    run.nextTile = world_->neighbour(tile_, p.out >= 0 ? p.out : p.in);
    run.staying = p.staying;
    run.homecoming = p.staying && routeOf(*t).front() == tile_;
    run.phase = craft != 0 ? RoadPhase::Drive : RoadPhase::Walk;
    run.id = state_.nextId++;
    tag(run, true);
    busy()[run.key] = now() + 2 * t->leg;
    state_.runs.push_back(std::move(run));
    return true;
}

// ---- Saves ---------------------------------------------------------------------------------------

bool RoadTraffic::restore(RoadState state, std::string& error) {
    entt::registry& reg = things_.registry();
    for (const RoadRun& r : state.runs) {
        const int corners = static_cast<int>(r.way.size());
        if (static_cast<int>(r.phase) > static_cast<int>(RoadPhase::Edge) || corners < 2 || r.next < 1 || r.next > corners || r.callAt >= corners ||
            (r.key != 0 && defs_.find("Factions", r.faction) == nullptr)) {
            error = "the save has somebody on the road that doesn't fit";
            return false;
        }
    }
    state_ = std::move(state);
    for (RoadRun& r : state_.runs) {
        std::erase_if(r.people, [&](Entity e) { return !reg.valid(e); });
        const RoadPhase phase = r.phase;
        tag(r, phase == RoadPhase::Drive || phase == RoadPhase::Edge || r.key == 0);
        for (const Entity e : r.people) {
            if (r.key != 0 && phase == RoadPhase::Board && aboard(r, e)) {
                reg.emplace_or_replace<RoadDriver>(e, RoadDriver{r.id});
            }
            if (r.key == 0 && !r.leaving) {
                reg.emplace_or_replace<CaravanMember>(e, CaravanMember{0});
            }
        }
    }
    return true;
}

void RoadTraffic::hashState(StateHasher& h) const {
    for (const RoadRun& r : state_.runs) {
        h.add(r.id);
        h.add(r.key);
        h.add(r.craft);
        h.add(static_cast<uint64_t>(r.phase));
        h.add(r.next);
        h.add(r.until);
        h.add(r.stuck);
        h.add(r.backing);
        h.add(r.held);
        h.add(r.tries);
        h.add(static_cast<uint64_t>(r.way.size()));
        for (const Entity e : r.people) {
            h.add(static_cast<uint64_t>(entt::to_integral(e)));
        }
    }
    for (const auto& [key, until] : state_.busy) {
        h.add(key);
        h.add(until);
    }
    if (state_.outing != 0 || state_.nextOuting != 0) {
        h.add(state_.outing);
        h.add(static_cast<uint64_t>(state_.outingLeg));
        h.add(state_.outingUntil);
        h.add(state_.nextOuting);
    }
    if (!state_.carsOn || !state_.outingsOn) {
        h.add(state_.carsOn);
        h.add(state_.outingsOn);
    }
}

}  // namespace colony
