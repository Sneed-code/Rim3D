#pragma once

#include "ColonySim/Api.h"
#include "ColonySim/Entity.h"
#include "ColonySim/Grid.h"

#include <cstddef>
#include <cstdint>
#include <vector>

namespace colony {

using FactionId = uint32_t;

class Def;
class DefDatabase;
class FighterSystem;
class HealthSystem;
class Map;
class RaidSystem;
class StateHasher;
class Things;
struct Event;
struct GameTime;
struct IncidentFiring;

// One that lies in wait (def `race.ambush`, docs/design/haunts.md "Lying in wait"): it stands there like part of the place, on
// nobody's side and seen for what it is by nobody, until somebody comes too near or hurts it. Saved (section "lurkers").
struct Lurker {
    int64_t until = 0;   // game seconds: unless it was woken it is gone some time after this, when nobody is about to see it go
    int64_t wakes = 0;   // it has noticed somebody, and moves at this second; 0: it hasn't
    FactionId side = 0;  // whose it is once it is awake
};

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
    // Whether it could come this moment: its hours, somebody out there, water if it lives in some.
    bool ready(const Def& incident) const;
    // Once a game second: those that lie in wait look about, those whose hours are over go home, and what comes apart when it
    // is killed (`race.splits`) does so for the deaths in `events` from `from` on.
    void step(const std::vector<Event>& events, size_t from);
    // Its hours: from `race.haunt.hours`' first to its second, over midnight or not.
    static bool awake(const Def& monster, int hour);
    // Whether it stands in wait, still.
    bool lurks(Entity e) const;
    // Whether it is calling the dead up out of the ground this very moment (`race.raises`, docs/design/undead.md).
    bool raises(Entity e) const;
    // Up and at whoever is near.
    void wake(Entity e);
    // Sends one just come at them: it hunts for `side`, toward `goal` first.
    void rouse(Entity made, FactionId side, CellPos goal);
    // Those of `race.splits` that died in these events get up again as smaller ones (step does this for each step's own).
    void comeApart(const std::vector<Event>& events, size_t from);
    // What one with `race.raises.held` called up falls down with it (step does this too).
    void letGo(const std::vector<Event>& events, size_t from);
    void hashThing(Entity e, StateHasher& h) const;

private:
    // Water it can stand in, near `at` and reachable from there, the nearest to `at` at least `clear` metres from every colonist.
    bool waterNear(CellPos at, float reach, float clear, uint64_t pick, CellPos& out) const;
    bool edge(CellPos to, uint64_t pick, int side, CellPos& out) const;
    // Where one lies in wait: among trees (`race.ambush.where` "trees"), or else on open ground.
    bool waitingPlace(const Def& monster, CellPos near, uint64_t pick, CellPos& out) const;
    void lookAbout();
    // Which step of its calling it is at, from the clock alone (0: it begins); -1 when it has no reason to call.
    int calls(Entity e) const;
    void raiseDead();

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
