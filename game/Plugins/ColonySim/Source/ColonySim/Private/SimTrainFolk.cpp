// The towns' people on the trains (docs/design/railway.md "Inside a carriage"): when a train comes to a stop where the player is,
// real people sit in it. They ride on with the player from tile to tile, some get off at each stop and walk away, and the rest are
// gone with the train once nobody of the colony's is on it. The colony's sim does this for all maps of the one connected world.
#include "ColonySim/Sim.h"

#include "ColonySim/Clock.h"
#include "ColonySim/Combat.h"
#include "ColonySim/Fighters.h"
#include "ColonySim/Hash.h"
#include "ColonySim/Health.h"
#include "ColonySim/Movement.h"
#include "ColonySim/OtherMaps.h"
#include "ColonySim/Parkour.h"
#include "ColonySim/PawnCarry.h"
#include "ColonySim/Prisoners.h"
#include "ColonySim/Raids.h"
#include "ColonySim/Railway.h"
#include "ColonySim/Riding.h"
#include "ColonySim/RoadTraffic.h"
#include "ColonySim/TakeCover.h"
#include "ColonySim/Things.h"
#include "ColonySim/Trade.h"
#include "ColonySim/Trains.h"
#include "ColonySim/World.h"

#include <entt/entity/registry.hpp>

#include <algorithm>
#include <cmath>
#include <string>
#include <utility>
#include <vector>

namespace colony {

namespace {

constexpr int kTrainFolkEvery = 15;           // steps between two looks at who gets on and off
constexpr int kTrainFolkGroups = 3;           // they are of so many peoples at most
constexpr int kTrainFolkOffMost = 3;          // get off at one stop
constexpr int64_t kTrainFolkAgain = 7200;     // steps before a train that came by gets others: it is far away by then

}  // namespace

void Sim::hashTrainFolk(StateHasher& h) const {
    std::vector<Entity> all;
    const entt::registry& reg = things_->registry();
    for (const auto [e, folk] : reg.view<const TrainFolk>().each()) {
        (void)folk;
        all.push_back(e);
    }
    std::sort(all.begin(), all.end());
    for (const Entity e : all) {
        const TrainFolk& folk = reg.get<TrainFolk>(e);
        h.add(static_cast<uint64_t>(entt::to_integral(e)));
        h.add(folk.craft);
        h.add(folk.visit);
        h.add(folk.group);
    }
    for (const auto& [craft, until] : trainPeopled_) {
        h.add(craft);
        h.add(until);
    }
    for (const auto& [craft, tile] : trainStood_) {
        h.add(craft);
        h.add(tile);
    }
}

// Who gets on where nobody sees it: they are in their seats when the train comes in.
void Sim::fillTrain(uint32_t craft, int tile) {
    Sim& there = *joinedMap(tile);
    entt::registry& reg = there.things_->registry();
    const RailRules& rules = there.trains_->rules();
    std::vector<std::string> peoples;
    for (const RoadTraveller& t : traffic_->travellers()) {
        if (!trade_->hostile(t.faction) && std::find(peoples.begin(), peoples.end(), t.faction) == peoples.end()) {
            peoples.push_back(t.faction);
        }
    }
    std::vector<int> seats;
    TrainSeat at;
    for (int s = 1; s <= there.trains_->seats(); ++s) {
        if (there.trains_->seatAt(craft, s, at)) {
            seats.push_back(s);
        }
    }
    for (const auto [e, r] : reg.view<const Rider>().each()) {
        (void)e;
        if (r.craft == craft) {
            std::erase(seats, static_cast<int>(r.seat));
        }
    }
    const RailRoute* route = nullptr;
    for (const TrainView& v : there.trains_->trains()) {
        route = TrainSystem::craftOf(v) == craft ? &there.railway_->routes[static_cast<size_t>(v.route)] : route;
    }
    if (peoples.empty() || seats.empty() || route == nullptr) {
        return;
    }
    // Half the seats stay free, whatever the number.
    const int many = std::min(rules.passengers, static_cast<int>(seats.size()) / 2);
    const RailPose stop = route->at(std::max(0.0f, route->stopAt));
    const CellPos door{std::clamp(static_cast<int>(std::floor(stop.x)), 1, there.map_.width() - 2), std::clamp(static_cast<int>(std::floor(stop.y)), 1, there.map_.height() - 2), 0};
    const int groups = std::min({kTrainFolkGroups, static_cast<int>(peoples.size()), many});
    for (int g = 0; g < groups; ++g) {
        const size_t pick = static_cast<size_t>(there.rng_.below(static_cast<uint32_t>(peoples.size())));
        const std::string faction = peoples[pick];
        peoples.erase(peoples.begin() + static_cast<std::ptrdiff_t>(pick));
        const int size = many / groups + (g < many % groups ? 1 : 0);
        uint32_t visit = 0;
        std::string ignored;
        // Nobody of them carries a gun for a living: they are all of the kinds that deal and travel.
        if (!there.trade_->startConvoy(faction, there.traffic_->rules().traderKind, door, size, 0, {}, 15 + static_cast<int>(there.rng_.below(90)), 0, visit, ignored)) {
            continue;
        }
        const std::vector<Entity> people = there.trade_->convoy(visit)->members;
        for (const Entity e : people) {
            const size_t s = static_cast<size_t>(there.rng_.below(static_cast<uint32_t>(seats.size())));
            Rider r;
            r.craft = craft;
            r.seat = static_cast<uint8_t>(seats[s]);
            seats.erase(seats.begin() + static_cast<std::ptrdiff_t>(s));
            reg.remove<Perch, MountUp, GotOff>(e);
            reg.emplace_or_replace<Rider>(e, r);
            reg.emplace_or_replace<TrainFolk>(e, TrainFolk{craft, visit, g});
            there.combat_->setStance(e, Stance::Standing);
            if (there.trains_->seatAt(craft, r.seat, at)) {
                there.sitInTrain(e, at);
            }
        }
    }
}

// At a stop: a few get off, each party for itself, and walk away from the line.
void Sim::trainFolkOff(uint32_t craft, int tile) {
    Sim& there = *joinedMap(tile);
    entt::registry& reg = there.things_->registry();
    std::vector<Entity> aboard;
    for (const auto [e, folk, r] : reg.view<const TrainFolk, const Rider>().each()) {
        if (folk.craft == craft && r.craft == craft && !there.health_->incapacitated(e)) {
            aboard.push_back(e);
        }
    }
    std::sort(aboard.begin(), aboard.end());
    const int many = std::min(static_cast<int>(aboard.size()), static_cast<int>(there.rng_.below(kTrainFolkOffMost + 1)));
    for (int i = 0; i < many; ++i) {
        const size_t pick = static_cast<size_t>(there.rng_.below(static_cast<uint32_t>(aboard.size())));
        const Entity e = aboard[pick];
        aboard.erase(aboard.begin() + static_cast<std::ptrdiff_t>(pick));
        const uint32_t was = reg.get<TrainFolk>(e).visit;
        const Visit* const visit = there.trade_->convoy(was);
        const std::string faction = visit != nullptr ? visit->faction : std::string();
        std::string ignored;
        if (faction.empty() || !there.leaveTrain(e, ignored)) {
            continue;
        }
        reg.remove<TrainFolk>(e);
        there.trade_->takeOut(e);
        uint32_t own = 0;
        if (there.trade_->adoptConvoy(faction, there.traffic_->rules().traderKind, {e}, 0, 0, own)) {
            there.trade_->convoyRuns(own);
        }
    }
}

// Every step, after the player's own passengers: over the line in their seats while somebody of the colony's rides along, else gone.
void Sim::crossTrainFolk() {
    struct Going {
        int from;
        int to;  // -1: off the map for good
        Entity pawn;
    };
    const int home = world_->startTile();
    std::vector<int> tiles{home};
    for (const OtherMap& m : otherMaps_) {
        if (m.sim->settings_.world.joined) {
            tiles.push_back(m.tile);
        }
    }
    bool any = false;
    std::vector<uint32_t> carried;  // trains with somebody of the colony's aboard
    for (const int tile : tiles) {
        const entt::registry& reg = joinedMap(tile)->things_->registry();
        any = any || !reg.view<const TrainFolk>().empty();
        for (const auto [e, r] : reg.view<const Rider>().each()) {
            if (rideOnTrain(r.craft) && !reg.all_of<TrainFolk>(e)) {
                carried.push_back(r.craft);
            }
        }
    }
    if (!any) {
        return;
    }
    std::vector<Going> going;
    for (const int tile : tiles) {
        const Sim& sim = *joinedMap(tile);
        const entt::registry& reg = sim.things_->registry();
        for (const auto [e, folk] : reg.view<const TrainFolk>().each()) {
            const Rider* const r = reg.try_get<Rider>(e);
            TrainSeat seat;
            if (r == nullptr || !sim.trains_ || !sim.trains_->seatAt(r->craft, r->seat, seat)) {
                going.push_back({tile, tile, e});  // put off where the line is broken: on foot from here
                continue;
            }
            const RailRoute& route = sim.railway_->routes[static_cast<size_t>(seat.route)];
            if ((seat.speed < 0.0f ? seat.s : route.length() - seat.s) >= 0.0f) {
                continue;
            }
            const int dir = seat.speed < 0.0f ? route.from : route.to;
            const int next = dir >= 0 ? world_->neighbour(tile, dir) : -1;
            const bool on = next >= 0 && std::find(carried.begin(), carried.end(), folk.craft) != carried.end() && !sim.health_->incapacitated(e) &&
                            (next == home || world_->canVisit(next));
            going.push_back({tile, on ? next : -1, e});
        }
    }
    std::sort(going.begin(), going.end(), [](const Going& a, const Going& b) { return std::pair(a.from, a.pawn) < std::pair(b.from, b.pawn); });
    for (const Going& g : going) {
        Sim& from = *joinedMap(g.from);
        entt::registry& src = from.things_->registry();
        const TrainFolk folk = src.get<TrainFolk>(g.pawn);
        const auto over = [&](uint32_t visit) {
            if (const Visit* const v = from.trade_->convoy(visit); v != nullptr && v->members.empty()) {
                from.trade_->convoyOver(visit);
            }
        };
        const Visit* const was = from.trade_->convoy(folk.visit);
        const std::string faction = was != nullptr ? was->faction : std::string();
        if (g.to == g.from) {
            src.remove<TrainFolk>(g.pawn);
            uint32_t own = 0;
            from.trade_->takeOut(g.pawn);
            over(folk.visit);
            if (!faction.empty() && from.things_->spawned(g.pawn) && !from.health_->incapacitated(g.pawn) &&
                from.trade_->adoptConvoy(faction, from.traffic_->rules().traderKind, {g.pawn}, 0, 0, own)) {
                from.trade_->convoyRuns(own);
            }
            continue;
        }
        const Rider seat = src.get<Rider>(g.pawn);
        // Whoever sits in front of the player's people is the first of the train over there.
        Sim* const to = g.to < 0 ? nullptr : g.to == home ? this : letInMap(g.to);
        TrainSeat at;
        if (to != nullptr && to->trains_ && !to->trains_->seatAt(seat.craft, seat.seat, at)) {
            to->trains_->step(*to->thrown_, to->rng_);  // let in just now: its trains haven't been looked for yet
        }
        const bool goes = to != nullptr && to->trains_ && !faction.empty() && to->trains_->seatAt(seat.craft, seat.seat, at) && !src.any_of<HandCarry, HandCarried, Prisoner>(g.pawn);
        src.remove<TrainFolk, Rider, GotOff>(g.pawn);
        if (!goes) {
            from.raids_->leaveMap(g.pawn);
            over(folk.visit);
            continue;
        }
        from.trade_->takeOut(g.pawn);
        over(folk.visit);
        const CellPos cell{std::clamp(static_cast<int>(std::floor(at.pose.x)), 1, to->map_.width() - 2), std::clamp(static_cast<int>(std::floor(at.pose.y)), 1, to->map_.height() - 2), 0};
        CellPos put;
        std::string ignored;
        const std::vector<Entity> arrived = bringAcross(g.from, {g.pawn}, g.to, cell, put, ignored);
        if (arrived.empty()) {
            if (src.valid(g.pawn) && from.things_->spawned(g.pawn)) {
                from.raids_->leaveMap(g.pawn);
            }
            continue;
        }
        entt::registry& dst = to->things_->registry();
        const Entity e = arrived.front();
        // With those of its party who are over already.
        uint32_t visit = 0;
        for (const auto [other, their] : dst.view<const TrainFolk>().each()) {
            if (other != e && their.craft == folk.craft && their.group == folk.group) {
                visit = their.visit;
            }
        }
        if (visit == 0 || !to->trade_->joinVisit(visit, e)) {
            to->trade_->adoptConvoy(faction, to->traffic_->rules().traderKind, {e}, 15, 0, visit);
        }
        dst.emplace_or_replace<Rider>(e, seat);
        dst.emplace_or_replace<TrainFolk>(e, TrainFolk{folk.craft, visit, folk.group});
        to->sitInTrain(e, at);
    }
}

void Sim::stepTrainFolk() {
    if (time_.steps % kTrainFolkEvery != 0 || economy_ == nullptr || !traffic_->rules().present) {
        return;
    }
    std::erase_if(trainPeopled_, [&](const auto& p) { return p.second < time_.steps; });
    std::vector<int> tiles{world_->startTile()};
    for (const OtherMap& m : otherMaps_) {
        if (m.sim->settings_.world.joined) {
            tiles.push_back(m.tile);
        }
    }
    for (const int tile : tiles) {
        Sim& sim = *joinedMap(tile);
        if (!sim.trains_ || !sim.railway_ || sim.railway_->viaduct || sim.trains_->rules().passengers <= 0) {
            continue;
        }
        const entt::registry& reg = sim.things_->registry();
        struct Coming {
            uint32_t craft;
            bool standing;
            float x, y;
        };
        std::vector<Coming> trains;
        for (const TrainView& v : sim.trains_->trains()) {
            const RailRoute& route = sim.railway_->routes[static_cast<size_t>(v.route)];
            if (route.stopAt >= 0.0f) {
                const RailPose stop = route.at(route.stopAt);
                trains.push_back({TrainSystem::craftOf(v), v.standing, stop.x, stop.y});
            }
        }
        for (const Coming& t : trains) {
            bool aboard = false;
            for (const auto [e, folk] : reg.view<const TrainFolk>().each()) {
                (void)e;
                aboard = aboard || folk.craft == t.craft;
            }
            if (aboard) {
                if (t.standing && trainStood_[t.craft] != tile) {
                    trainStood_[t.craft] = tile;
                    trainFolkOff(t.craft, tile);
                } else if (!t.standing && trainStood_[t.craft] == tile) {
                    trainStood_[t.craft] = -1;
                }
                continue;
            }
            if (trainPeopled_.count(t.craft) != 0) {
                continue;
            }
            bool near = false;  // the player's own colonist, or people sent there
            for (const auto [e, f, pos] : reg.view<const Fighter, const Position>().each()) {
                near = near || ((reg.all_of<PlayerControl>(e) || f.drafted) && sim.fighters_->factionOf(e) == kPlayerFaction &&
                                std::hypot(pos.x - t.x, pos.y - t.y) < sim.trains_->rules().passengersNearM);
            }
            for (const auto [e, pos] : reg.view<const PlayerControl, const Position>().each()) {
                (void)e;
                near = near || std::hypot(pos.x - t.x, pos.y - t.y) < sim.trains_->rules().passengersNearM;
            }
            if (near) {
                trainPeopled_[t.craft] = time_.steps + kTrainFolkAgain;
                trainStood_[t.craft] = t.standing ? tile : -1;  // whoever wanted to get off here has done so
                fillTrain(t.craft, tile);
            }
        }
    }
}

}  // namespace colony
