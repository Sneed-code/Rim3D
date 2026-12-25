#pragma once

#include "ColonySim/Api.h"
#include "ColonySim/Entity.h"
#include "ColonySim/Grid.h"

#include <cstdint>

namespace colony {

class Def;
class DefDatabase;
class FighterSystem;
class HealthSystem;
class Map;
class RaidSystem;
class Things;
struct GameTime;
struct IncidentFiring;

// Monsters that come by themselves (docs/design/haunts.md): with no people and no raid, in their own hours, out of the trees
// at the map's edge or up out of the water, and gone again when their hours are over. An Incidents def with a `haunt` block
// brings one, so the narrator chooses when; the monster's own def (`race.haunt`) says its hours and where it lives. Nothing
// is saved: whether it should be here follows from the clock, and when it came is the hunter's own `aloneSince`.
class COLONY_API HauntSystem {
public:
    HauntSystem(Things& things, Map& map, HealthSystem& health, FighterSystem& fighters, RaidSystem& raids, const DefDatabase& defs,
                const GameTime& time, uint64_t seed);

    // The incident's worker. False, with `f.error`, by day (unless it is forced), with too few points, or with no way in.
    bool come(const Def& incident, IncidentFiring& f);
    // Once a game second: those whose hours are over go home.
    void step();
    // Its hours: from `race.haunt.hours`' first to its second, over midnight or not.
    static bool awake(const Def& monster, int hour);

private:
    // Water it can stand in, near `at` and reachable from there, the nearest to `at` at least `clear` metres from every colonist.
    bool waterNear(CellPos at, float reach, float clear, uint64_t pick, CellPos& out) const;
    bool edge(CellPos to, uint64_t pick, int side, CellPos& out) const;

    Things& things_;
    Map& map_;
    HealthSystem& health_;
    FighterSystem& fighters_;
    RaidSystem& raids_;
    const DefDatabase& defs_;
    const GameTime& time_;
    uint64_t seed_;
};

}  // namespace colony
