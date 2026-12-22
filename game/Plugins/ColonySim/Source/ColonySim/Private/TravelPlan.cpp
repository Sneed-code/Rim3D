#include "ColonySim/TravelPlan.h"

#include "ColonySim/Aircraft.h"
#include "ColonySim/Caravans.h"
#include "ColonySim/Colonist.h"
#include "ColonySim/Fuel.h"
#include "ColonySim/OtherMaps.h"
#include "ColonySim/Sim.h"
#include "ColonySim/Things.h"
#include "ColonySim/TransportPods.h"
#include "ColonySim/World.h"

#include <algorithm>
#include <cmath>

namespace colony {

namespace {

const Sim* travelPlanMap(const Sim& sim, int map) { return map < 0 ? &sim : sim.otherMap(map); }

// The food, the load and the way of a caravan (made or only thought of) going from its tile to `to`.
void travelPlanFill(const CaravanSystem& caravans, const Caravan& c, int to, TravelPlan& plan) {
    plan.massKg = caravans.massOf(c);
    plan.capacityKg = caravans.capacityOf(c);
    plan.foodDays = caravans.foodDays(c);
    plan.people = static_cast<int>(c.members.size());
    if (to >= 0 && c.tile >= 0) {
        plan.tiles = static_cast<int>(caravans.findPath(c.tile, to, caravans.season()).size());
        plan.seconds = caravans.travelSeconds(c.tile, to, caravans.speedFactor(c));
    }
}

}  // namespace

TravelPlan planCaravan(const Sim& sim, const CaravanCommand& command) {
    TravelPlan plan;
    if (command.action == "Form") {
        const Sim* map = travelPlanMap(sim, command.map);
        if (map == nullptr) {
            plan.problem = "no caravan has been to that tile";
            return plan;
        }
        const CaravanSystem& caravans = map->caravans();
        Caravan made;
        caravans.checkForm(command.pawns, command.items, command.tile, made, plan.problem);
        // The numbers are shown even when it is refused, for those who could go and what is really there.
        made.members.clear();
        for (const Entity pawn : command.pawns) {
            std::string why;
            if (caravans.canJoin(pawn, why)) {
                CaravanWalker w;
                w.pawn = pawn;
                made.members.push_back(w);
            }
        }
        made.items = command.items;
        made.tile = map->world() != nullptr ? map->world()->startTile() : -1;
        travelPlanFill(caravans, made, command.tile, plan);
        return plan;
    }
    const CaravanSystem& caravans = sim.caravans();
    const Caravan* c = caravans.find(command.caravan);
    if (c == nullptr) {
        plan.problem = "no such caravan";
        return plan;
    }
    const int home = sim.world() != nullptr ? sim.world()->startTile() : -1;
    if (c->state == CaravanState::Forming) {
        plan.problem = "the caravan hasn't left the map yet";
    } else if (command.action == "Move") {
        if (sim.world() == nullptr || command.tile < 0 || command.tile >= sim.world()->tileCount()) {
            plan.problem = "there is no such tile";
        } else if (command.tile != c->tile && caravans.findPath(c->tile, command.tile, caravans.season()).empty()) {
            plan.problem = "there is no way to that tile";
        }
    } else if (command.action == "Visit") {
        if (c->state == CaravanState::Travelling) {
            plan.problem = "the caravan is on its way: stop it first";
        } else if (c->tile == home) {
            plan.problem = "the caravan is at the colony: use Enter";
        } else if (!sim.world()->canVisit(c->tile)) {
            plan.problem = "there is no ground to walk on there";
        }
    } else if (command.action == "Enter" && c->tile != home) {
        plan.problem = "the caravan is not at the colony";
    }
    travelPlanFill(caravans, *c, command.action == "Move" ? command.tile : c->destination, plan);
    return plan;
}

TravelPlan planPods(const Sim& sim, const PodCommand& command) {
    TravelPlan plan;
    const TransportPodSystem& pods = sim.pods();
    if (command.action == "Load") {
        PodGroup made;
        pods.checkLoad(command.pods, command.pawns, command.items, made, plan.problem);
        made.pods = command.pods;
        made.wanted = command.items;
        made.passengers.clear();
        for (const Entity pawn : command.pawns) {
            PodWalker w;
            w.pawn = pawn;
            made.passengers.push_back(w);
        }
        plan.massKg = pods.massOf(made);
        plan.capacityKg = pods.capacityOf(made);
        plan.people = static_cast<int>(command.pawns.size());
        return plan;
    }
    const PodGroup* group = pods.find(command.group);
    if (group == nullptr) {
        plan.problem = "no such pod group";
        return plan;
    }
    plan.massKg = pods.massOf(*group);
    plan.capacityKg = pods.capacityOf(*group);
    plan.people = static_cast<int>(group->passengers.size());
    if (command.action != "Launch") {
        return plan;
    }
    const int from = sim.world() != nullptr ? sim.world()->startTile() : -1;
    plan.tiles = pods.distance(from, command.tile < 0 ? from : command.tile);
    plan.seconds = pods.flightSeconds(plan.tiles);
    plan.fuelNeeded = std::max(pods.rules().minFuel, pods.rules().fuelPerTile * static_cast<double>(plan.tiles));
    const entt::registry& reg = sim.things().registry();
    double least = -1.0;
    for (const Entity pod : group->pods) {
        const Entity launcher = pods.launcherOf(pod);
        const Fuel* fuel = launcher != kNoEntity ? reg.try_get<Fuel>(launcher) : nullptr;
        const double amount = fuel != nullptr ? static_cast<double>(fuel->amount) : 0.0;
        least = least < 0.0 ? amount : std::min(least, amount);
    }
    plan.fuelHave = std::max(0.0, least);
    sim.checkLaunchPods(command, plan.problem);
    return plan;
}

TravelPlan planShuttle(const Sim& sim, const AircraftCommand& command) {
    TravelPlan plan;
    const Sim* map = travelPlanMap(sim, command.map);
    if (!sim.checkShuttleTrip(command.id, command.map, command.tile, command.pawn, plan.problem) || map == nullptr) {
        return plan;
    }
    const Aircraft* a = map->aircraft().find(command.id);
    if (a != nullptr && a->rider == kNoEntity) {
        // Somebody has to be able to climb in from where they stand.
        const AircraftSpec* spec = map->aircraft().spec(a->def);
        const Position* at = map->things().registry().try_get<Position>(command.pawn);
        const float dx = at != nullptr ? at->x - a->x : 0.0f;
        const float dy = at != nullptr ? at->y - a->y : 0.0f;
        if (at == nullptr || spec == nullptr || dx * dx + dy * dy > spec->mountReach * spec->mountReach) {
            plan.problem = "whoever flies it has to stand beside it first";
        }
    }
    const int from = command.map < 0 ? sim.world()->startTile() : command.map;
    plan.tiles = sim.pods().distance(from, command.tile);
    plan.seconds = sim.shuttleTripSeconds(from, command.tile);
    plan.people = 1 + static_cast<int>(sim.shuttlePassengers(command.id, command.map, command.pawn).size());
    return plan;
}

std::string caravanJoinProblem(const Sim& sim, int map, Entity pawn) {
    std::string why;
    const Sim* there = travelPlanMap(sim, map);
    if (there == nullptr) {
        return "no caravan has been to that tile";
    }
    there->caravans().canJoin(pawn, why);
    return why;
}

std::string podBoardProblem(const Sim& sim, Entity pawn) {
    std::string why;
    sim.pods().canBoard(pawn, why);
    return why;
}

}  // namespace colony
