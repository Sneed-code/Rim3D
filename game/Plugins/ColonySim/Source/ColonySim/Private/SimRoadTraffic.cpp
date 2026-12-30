// People on the roads, the Sim's side (docs/design/road-traffic.md): from map to map in one connected world, the colony's days in
// town, and what the player says about it.
#include "ColonySim/Aircraft.h"
#include "ColonySim/Caravans.h"
#include "ColonySim/Clock.h"
#include "ColonySim/Colonist.h"
#include "ColonySim/Commands.h"
#include "ColonySim/Defs.h"
#include "ColonySim/Economy.h"
#include "ColonySim/Events.h"
#include "ColonySim/Fighters.h"
#include "ColonySim/Health.h"
#include "ColonySim/Map.h"
#include "ColonySim/Mood.h"
#include "ColonySim/Movement.h"
#include "ColonySim/Needs.h"
#include "ColonySim/PawnCarry.h"
#include "ColonySim/Prisoners.h"
#include "ColonySim/Raids.h"
#include "ColonySim/Recreation.h"
#include "ColonySim/Riding.h"
#include "ColonySim/RoadTraffic.h"
#include "ColonySim/Sim.h"
#include "ColonySim/Things.h"
#include "ColonySim/Trade.h"
#include "ColonySim/World.h"

#include <entt/entity/registry.hpp>

#include <algorithm>
#include <cmath>
#include <string>
#include <utility>
#include <vector>

namespace colony {

namespace {

constexpr float kRoadLineM = 9.0f;  // so far short of the line a car or a rider is still on its way over it

}  // namespace

namespace {

constexpr float kRoadsOutingJoy = 0.45f;  // of the need, what a day in town gives back
constexpr int kRoadsLateHours = 20;       // later than this they stay the night and set out in the morning

}  // namespace

// The colony's sim only: those who stand at the edge of a map go on over the next one when it is there, or are gone.
void Sim::passRoads() {
    if (world_ == nullptr || settings_.world.visit) {
        return;
    }
    const int home = world_->startTile();
    std::vector<int> tiles{home};
    for (const OtherMap& m : otherMaps_) {
        tiles.push_back(m.tile);
    }
    for (const int tile : tiles) {
        Sim& from = *joinedMap(tile);
        std::vector<uint32_t> waiting;
        for (const RoadRun& run : from.traffic_->state().runs) {
            if (run.key != 0 && run.phase == RoadPhase::Edge) {
                waiting.push_back(run.id);
            }
        }
        for (const uint32_t id : waiting) {
            const RoadRun run = *from.traffic_->find(id);
            Sim* const to = joined() && run.nextTile >= 0 && run.nextTile != tile ? joinedMap(run.nextTile) : nullptr;
            if (to == nullptr || !to->traffic_->canTakeOver(run, tile) || !passRoad(from, tile, run, *to, run.nextTile)) {
                from.traffic_->leave(id);
            }
        }
    }
}

bool Sim::passRoad(Sim& from, int fromTile, const RoadRun& run, Sim& to, int toTile) {
    entt::registry& src = from.things_->registry();
    std::vector<Entity> group = run.people;
    std::erase_if(group, [&](Entity e) { return !from.things_->spawned(e) || src.any_of<HandCarried, Prisoner>(e); });
    if (group.empty()) {
        return false;
    }
    int fx = 0, fy = 0, tx = 0, ty = 0, side = 0;
    if (!tilePlace(fromTile, fx, fy, side) || !tilePlace(toTile, tx, ty, side)) {
        return false;
    }
    const Aircraft* const car = run.craft != 0 ? from.aircraft_->find(run.craft) : nullptr;
    const Position lead = src.get<Position>(group.front());
    const float x = (car != nullptr ? car->x : lead.x) + static_cast<float>(fx - tx);
    const float y = (car != nullptr ? car->y : lead.y) + static_cast<float>(fy - ty);
    // A way that had to go out by another side ends in sight of a tile that isn't theirs: they are gone, not set down far off.
    const float w = static_cast<float>(to.map_.width());
    const float h = static_cast<float>(to.map_.height());
    if (x < -kRoadLineM || y < -kRoadLineM || x > w + kRoadLineM || y > h + kRoadLineM) {
        return false;
    }
    const CellPos cell{std::clamp(static_cast<int>(std::floor(x)), 1, to.map_.width() - 2), std::clamp(static_cast<int>(std::floor(y)), 1, to.map_.height() - 2), 0};
    // The people, then the horses.
    const size_t people = group.size();
    std::vector<std::pair<size_t, size_t>> pairs;  // rider, horse: places in the group
    for (size_t i = 0; i < people; ++i) {
        const Rider* r = src.try_get<Rider>(group[i]);
        const Entity horse = r != nullptr && r->mount != kNoEntity ? r->mount : src.all_of<OwnRide>(group[i]) ? src.get<OwnRide>(group[i]).mount : kNoEntity;
        if (horse != kNoEntity && src.valid(horse) && from.things_->spawned(horse)) {
            pairs.emplace_back(i, group.size());
            group.push_back(horse);
        }
    }
    Aircraft body;
    if (car != nullptr) {
        body = *car;
    }
    const uint32_t visit = run.visit;
    const Visit* const was = from.trade_->convoy(visit);
    const int silver = was != nullptr ? was->silver : 0;
    const int town = was != nullptr ? was->range : 0;
    std::vector<Entity> seats(people, kNoEntity);
    for (const Entity e : group) {
        src.remove<Rider, Mount, GotOff, OwnRide, RoadDriver>(e);
        from.trade_->takeOut(e);
    }
    from.traffic_->drop(run.id);
    from.trade_->convoyOver(visit);
    if (body.id != 0) {
        from.aircraft_->takeAway(body.id);
    }
    CellPos at;
    std::string ignored;
    const std::vector<Entity> arrived = bringAcross(fromTile, group, toTile, cell, at, ignored);
    if (arrived.size() != group.size()) {
        return true;  // it is off this map either way
    }
    std::vector<Entity> crew(arrived.begin(), arrived.begin() + static_cast<std::ptrdiff_t>(people));
    uint32_t visitThere = 0;
    to.trade_->adoptConvoy(run.faction, to.traffic_->rules().traderKind, crew, silver, town, visitThere);
    uint32_t craft = 0;
    if (body.id != 0) {
        body.x = x;
        body.y = y;
        body.z += tileRise(fromTile) - tileRise(toTile);
        const float vx = body.vx;
        const float vy = body.vy;
        craft = to.aircraft_->bringOver(body);
        for (const Entity e : crew) {
            to.riding_->mountCraft(e, craft, 255, false, ignored);
        }
        to.aircraft_->keepRolling(craft, vx, vy);
    }
    for (const auto& [rider, horse] : pairs) {
        if (to.riding_->mount(arrived[rider], arrived[horse], false, ignored, true)) {
            to.things_->registry().emplace_or_replace<OwnRide>(arrived[rider], OwnRide{arrived[horse], 0});
        }
    }
    if (!to.traffic_->takeOver(run, crew, craft, fromTile, visitThere)) {
        for (const Entity e : crew) {
            to.raids_->leaveMap(e);
        }
        to.trade_->convoyOver(visitThere);
    }
    return true;
}

// Somebody with a day to spare takes a car and drives to the next town: a meal, other faces, home before dark (sneed 2026-12-30:
// people drive between towns by themselves).
void Sim::stepOutings(bool atOnce) {
    if (world_ == nullptr || settings_.world.visit || economy_ == nullptr || !traffic_->rules().present) {
        return;
    }
    RoadState& s = traffic_->state();
    const RoadTrafficRules& rules = traffic_->rules();
    entt::registry& reg = things_->registry();
    const auto tell = [&](const std::string& text, Entity who) {
        Event e;
        e.type = EventType::ConvoyNews;
        e.thing = who;
        e.message = text;
        e.amount = 1.0f;
        if (things_->spawned(who)) {
            e.cell = cellOf(reg.get<Position>(who));
        }
        events_.push_back(std::move(e));
    };
    const auto names = [&](const std::vector<Entity>& people) {
        std::string text;
        for (size_t i = 0; i < people.size(); ++i) {
            text += i == 0 ? "" : i + 1 == people.size() ? " and " : ", ";
            text += feedName(people[i]);
        }
        return text;
    };
    if (s.outing != 0) {
        const Caravan* c = caravans_->find(s.outing);
        if (c == nullptr) {  // home again, or called off
            s.outing = 0;
            return;
        }
        if (s.outingLeg == 0 && c->state == CaravanState::Waiting) {
            if (c->tile != s.outingTile) {
                s.outing = 0;  // the player has other plans for them
                return;
            }
            s.outingLeg = 1;
            s.outingUntil = time_.seconds + static_cast<int64_t>(rules.outingHours * static_cast<float>(kSecondsPerHour));
        } else if (s.outingLeg == 1) {
            if (c->state != CaravanState::Waiting || c->tile != s.outingTile) {
                s.outing = 0;
                return;
            }
            const int hour = time_.hourOfDay();
            if (time_.seconds < s.outingUntil || hour >= kRoadsLateHours || hour < 6) {
                return;
            }
            std::vector<Entity> people;
            for (const CaravanWalker& w : c->members) {
                people.push_back(w.pawn);
                if (Needs* n = reg.try_get<Needs>(w.pawn)) {
                    n->food = 1.0f;  // they ate there
                }
                if (Joy* j = reg.try_get<Joy>(w.pawn)) {
                    j->level = std::min(1.0f, j->level + kRoadsOutingJoy);
                }
                mood_->remember(w.pawn, "DayInTown", time_.seconds);
            }
            std::string ignored;
            s.outingLeg = 2;
            if (!caravans_->move(s.outing, world_->startTile(), ignored)) {
                s.outing = 0;
            }
        }
        return;
    }
    const int hour = time_.hourOfDay();
    if (!atOnce && (!s.outingsOn || !s.carsOn || time_.seconds < s.nextOuting || hour < rules.outingFrom || hour >= rules.outingTo || homeBusy())) {
        return;
    }
    // Where to: the nearest town of friends by road, and not only ever the same one.
    const int home = world_->startTile();
    std::vector<std::pair<int, int>> towns;
    for (int i = 0; i < economy_->orbit(); ++i) {
        const EconomyTown& t = economy_->state().towns[static_cast<size_t>(i)];
        if (t.gone || t.tile < 0 || t.tile == home || world_->tile(t.tile).settlement == kNoSettlement ||
            trade_->hostile(world_->settlements()[static_cast<size_t>(world_->tile(t.tile).settlement)].faction)) {
            continue;
        }
        int dx = std::abs(world_->tileX(t.tile) - world_->tileX(home));
        dx = std::min(dx, world_->width() - dx);
        const int d = std::max(dx, std::abs(world_->tileY(t.tile) - world_->tileY(home)));
        if (d <= rules.outingTiles) {
            towns.emplace_back(d, t.tile);
        }
    }
    std::sort(towns.begin(), towns.end());
    // Who: those who have had the least fun, once enough others stay.
    std::vector<std::pair<float, Entity>> bored;
    int able = 0;
    for (const auto [e, person, pos] : reg.view<const Colonist, const Position>().each()) {
        (void)pos;
        if (fighters_->factionOf(e) != kPlayerFaction || health_->incapacitated(e) || prisoners_->isSlave(e)) {
            continue;
        }
        ++able;
        std::string ignored;
        const Needs* n = reg.try_get<Needs>(e);
        if (person.protagonist || !caravans_->canJoin(e, ignored) || (n != nullptr && (n->rest < 0.4f || n->food < 0.3f))) {
            continue;
        }
        const Joy* j = reg.try_get<Joy>(e);
        bored.emplace_back(j != nullptr ? j->level : 0.5f, e);
    }
    std::sort(bored.begin(), bored.end());
    const int go = std::min({rules.outingPeople, able - rules.outingStayAtHome, static_cast<int>(bored.size())});
    if (towns.empty() || go <= 0) {
        s.nextOuting = atOnce ? s.nextOuting : time_.seconds + 6 * kSecondsPerHour;
        return;
    }
    std::vector<Entity> people;
    for (int i = 0; i < go; ++i) {
        people.push_back(bored[static_cast<size_t>(i)].second);
    }
    const Position& at = reg.get<Position>(people.front());
    while (!people.empty() && traffic_->carsFor(static_cast<int>(people.size()), at.x, at.y).size() != 1) {
        people.pop_back();  // together, in one car
    }
    s.nextOuting = time_.seconds + 2 * kSecondsPerHour;
    if (people.empty()) {
        return;
    }
    const size_t pick = towns.size() > 1 && rng_.unit() < 0.35f ? 1 : 0;
    int id = 0;
    std::string ignored;
    if (!caravans_->form(people, {}, towns[pick].second, id, ignored)) {
        return;
    }
    s.outing = id;
    s.outingTile = towns[pick].second;
    s.outingLeg = 0;
    s.nextOuting = time_.seconds + static_cast<int64_t>(rules.outingEveryDays * (0.7f + 0.6f * rng_.unit()) * static_cast<float>(kSecondsPerDay));
    tell(names(people) + (people.size() > 1 ? " are" : " is") + " taking a car to " + placeName(s.outingTile) + " for the day. Work can wait until tonight.", people.front());
}

bool Sim::trafficCommand(const TrafficCommand& command, std::string& error) {
    if (command.action == "cars") {
        traffic_->state().carsOn = command.on;
        return true;
    }
    if (command.action == "outings") {
        traffic_->state().outingsOn = command.on;
        return true;
    }
    if (command.action == "outing") {
        stepOutings(true);
        if (traffic_->state().outing == 0) {
            error = "nobody can go: it takes a parked car with fuel, a friendly town near by, and enough people who stay";
            return false;
        }
        return true;
    }
    if (command.action == "bring") {
        return traffic_->bring(command.key, error);
    }
    error = "nobody knows what to do";
    return false;
}

}  // namespace colony
