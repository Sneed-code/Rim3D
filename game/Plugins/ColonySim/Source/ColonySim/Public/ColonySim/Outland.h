#pragma once

#include "ColonySim/Api.h"
#include "ColonySim/Entity.h"
#include "ColonySim/Grid.h"
#include "ColonySim/Pathfinder.h"

#include <cstdint>
#include <functional>
#include <string>
#include <vector>

namespace colony {

class DefDatabase;
class HealthSystem;
class Map;
class StateHasher;
class Things;

// Out past the map's edge (sneed 2026-12-04, docs/design/outland.md). The map is the home tile: building, work and
// events stay on it. The land round it (OuterLand, the same seed and world tile) can be walked: the player's colonist
// walks or rides out freely (DirectMove and the flying machines treat open outer land as open), and any colonist can be
// ordered out to a point there with OutingCommand and back again. A pawn out there keeps its Position, off the map;
// every system that reads cells checks the map's bounds. This system walks the colonists ordered out: to the map's edge
// along a path, then in a straight line over the outer land (stepping round trees and deep water), and back.
//
// Unreal does not include this header: it sends OutingCommand and reads ThingView::outside.

enum class OutingLeg : uint8_t {
    ToEdge,   // on the map, walking a path to the edge cell it leaves by
    Out,      // off the map, walking to the point it was sent to
    Waiting,  // off the map, standing at that point
    Home,     // off the map, walking back to the edge cell it comes in by
    ToCell,   // back on the map, walking a path to the cell it was sent to
};

// On a colonist the system walks out and back. The job system and the fighters leave such a pawn alone.
// Saved (section "outings"); a colonist found off the map with none (let go out there) is walked home (step).
struct Outing {
    OutingLeg leg = OutingLeg::ToEdge;
    float tx = 0.0f;           // where it is going off the map (Out), metres
    float ty = 0.0f;
    CellPos edge{-1, -1, 0};   // the edge cell it leaves or comes in by
    CellPos cell{-1, -1, 0};   // the map cell it was sent back to (ToCell); x -1: none, it just comes home
    uint8_t walk = 0;          // ToEdge/ToCell: 0 not yet asked for a path, 1 waiting for one, 2 walking it
    uint8_t repaths = 0;
    uint8_t blocked = 0;       // steps in a row it found no way forward out there
    bool byItself = false;     // it turned for home on its own (hungry, tired)
    PathTicket path;
    // Walking round something out there: along its side, until the way on is open from nearer than where it was met.
    int8_t follow = 0;     // 1 turning left with it on the right hand, -1 the other way, 0 going straight
    uint8_t turns = 0;     // times it turned back to try the other way round
    float heading = 0.0f;  // radians
    float hitM = 0.0f;     // metres left to go where it met the thing
    float followed = 0.0f;  // metres walked along it this way
};

// The numbers (OutlandRules in data/defs/Rules). All ours: RimWorld has no land past the map.
struct OutlandRules {
    float reachM = 3000.0f;       // how far past the edge anyone may go
    float arriveM = 1.2f;         // a walker is there within this
    float hungryAt = 0.2f;        // an undrafted colonist standing out there walks home when food falls under this
    float tiredAt = 0.15f;        // or rest under this
    static OutlandRules read(const DefDatabase& defs);
};

class COLONY_API OutlandSystem {
public:
    OutlandSystem(Things& things, Map& map, Pathfinder& pathfinder, HealthSystem& health, const DefDatabase& defs);

    // True when (x, y) is off the map (metres; any distance).
    static bool offMap(const Map& map, float x, float y);

    // Sends a colonist to (x, y): off the map (within reach, on open ground) it walks out there; on the map, a colonist
    // that is out walks back in to that cell. Fails for a pawn that isn't a living, free colonist (controlled by the player,
    // downed, riding, in a caravan...), a point past the reach or one nobody can stand on.
    bool order(Entity pawn, float x, float y, std::string& error);
    // Anybody else's walker off to (x, y) past the edge, whoever it is (an enemy after somebody who went over it).
    bool send(Entity pawn, float x, float y);
    // Every step, after the movement system. `now`: the game second.
    void step(int64_t now);
    // Moves a pawn one step (at its walking speed) toward (tx, ty) over the land out there or the map, stepping round
    // trees and deep water; false when it found no way on. For other systems' walkers (caravans leaving).
    bool walkToward(Entity pawn, float tx, float ty);
    // Called by the Sim: the player's colonist, a rider, a caravan member... nobody this system may walk.
    void setBusy(std::function<bool(Entity)> busy) { busy_ = std::move(busy); }
    // Food and rest of a colonist (0 to 1), for walking home by itself; unset: never.
    void setNeeds(std::function<bool(Entity, float&, float&)> needs) { needs_ = std::move(needs); }
    // In a mental break: whoever is out past the edge goes home at once.
    void setBreaking(std::function<bool(Entity)> breaking) { breaking_ = std::move(breaking); }
    void setDrafted(std::function<bool(Entity)> drafted) { drafted_ = std::move(drafted); }

    const OutlandRules& rules() const { return rules_; }
    void hashState(StateHasher& h) const;
    // A pawn the Sim takes over or that leaves the map another way.
    void forget(Entity pawn);

private:
    void walkOut(Entity pawn, Outing& o, float speed);
    void walkHome(Entity pawn, Outing& o, float speed);
    void walkPath(Entity pawn, Outing& o, CellPos goal, bool& arrived, bool& failed);
    // `home` on the map: on the map only over cells it can be walked to from (not into a pocket in the rock beside the way in).
    bool steer(Entity pawn, float tx, float ty, float speed, CellPos home = CellPos{-1, -1, 0});
    // The edge cell nearest (x, y) from which `inside` can be walked to, x < 0 if there is none; any walkable one with
    // `inside` off the map.
    CellPos edgeCellToward(float x, float y, CellPos inside) const;
    CellPos homeEdge(Entity pawn, const Outing& o, float x, float y) const;  // the way in, for somebody walking home
    CellPos heart(Entity pawn) const;  // where most of the other colonists can be walked to, x < 0 with nobody on the map
    void leavePockets();
    // As steer, for a walker with an errand of its own: round cliffs and lakes too, however long.
    bool guide(Entity pawn, Outing& o, float tx, float ty, float speed, CellPos home = CellPos{-1, -1, 0});
    bool free(float x, float y) const;
    void startHome(Entity pawn, Outing& o, CellPos cell);
    void finish(Entity pawn);

    Things& things_;
    Map& map_;
    Pathfinder& pathfinder_;
    HealthSystem& health_;
    OutlandRules rules_;
    std::function<bool(Entity)> busy_;
    std::function<bool(Entity, float&, float&)> needs_;
    std::function<bool(Entity)> drafted_;
    std::function<bool(Entity)> breaking_;
    std::vector<Entity> order_;
};

}  // namespace colony
