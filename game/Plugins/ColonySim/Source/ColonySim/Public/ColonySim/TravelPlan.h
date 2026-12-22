#pragma once

#include "ColonySim/Api.h"
#include "ColonySim/Commands.h"
#include "ColonySim/Entity.h"

#include <cstdint>
#include <string>
#include <vector>

namespace colony {

class Sim;

// What the travel window shows before the player sends anyone (docs/design/travel-screen.md): a dry run of the very
// commands it would send, by the sim's own checks, so the reason it can't be done is the sim's own. Nothing changes.
struct TravelPlan {
    std::string problem;        // why the command would be refused, in plain words; empty when it would be done
    double massKg = 0.0;        // what they carry (pods: the passengers' own weight too)
    double capacityKg = 0.0;
    int tiles = 0;              // caravans: tiles on the way; pods and shuttles: tiles as the crow flies
    double seconds = -1.0;      // game seconds from setting out to getting there, nights included; -1 unknown
    double foodDays = 0.0;      // caravans: days the packed food feeds those who go
    int people = 0;             // who goes
    double fuelNeeded = 0.0;    // pods: chemfuel each launcher burns
    double fuelHave = 0.0;      // pods: what the emptiest launcher holds
    bool ok() const { return problem.empty(); }
    // A caravan that would run out of food on the way.
    bool hungry() const { return seconds > 0.0 && foodDays * 86400.0 < seconds; }
};

// `CaravanCommand` Form (from the colony's map, or another with `map`), Move, Stop, Visit or Enter.
COLONY_API TravelPlan planCaravan(const Sim& sim, const CaravanCommand& command);
// `PodCommand` Load, Cancel or Launch.
COLONY_API TravelPlan planPods(const Sim& sim, const PodCommand& command);
// `AircraftCommand` Travel (`map`, `id`, `tile`); `pawn` takes the controls first when nobody is at them.
COLONY_API TravelPlan planShuttle(const Sim& sim, const AircraftCommand& command);

// Why a colonist can't go now (caravan or pod), or empty. `map` is the tile of the map they are on, -1 the colony's.
COLONY_API std::string caravanJoinProblem(const Sim& sim, int map, Entity pawn);
COLONY_API std::string podBoardProblem(const Sim& sim, Entity pawn);

}  // namespace colony
