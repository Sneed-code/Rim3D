#pragma once

#include "ColonySim/Api.h"
#include "ColonySim/Defs.h"
#include "ColonySim/Entity.h"
#include "ColonySim/Facilities.h"
#include "ColonySim/Grid.h"

#include <cstdint>
#include <functional>
#include <string>
#include <vector>

namespace colony {

class FighterSystem;
class HealthSystem;
class StateHasher;
class Things;
struct GameTime;

// Binders (docs/design/binders.md), RimWorld's mechanitors: a person with a binder link commands more machines, raises
// dead Remnant machines to serve the colony and mends them by hand. The machine workshop (Facilities) owns the machines
// themselves (energy, charging, growing); this owns who may command them, each machine's own order, and what happens to
// the ones past the limit.

// On a person with a binder link.
struct Binder {};

// On a machine of the colony, added the first second it is seen.
struct MachineMind {
    uint8_t own = 0;         // its own order: 0 does what all of them do, else MechOrder + 1
    int64_t since = 0;       // game second it joined; past the limit the newest are lost first
    int64_t lostAt = -1;     // game second it slipped out of control, -1 while it obeys
    bool wasCharging = false;
    bool hasPost = false;    // where it was told to stand: it goes back there from the charger
    CellPos post;
};

struct BinderRules {
    int linkBandwidth = 6;
    float feralAfterDays = 1.0f;   // out of control this long, a machine may turn on everyone
    float feralMtbDays = 10.0f;
    float raiseSeconds = 3600.0f;  // real time, in steps, at 100% work speed
    float raisedEnergy = 0.25f;
    float speedBase = 0.8f;        // work speed at Crafting 0, and more for every level
    float speedPerLevel = 0.1f;
    float speedMax = 2.8f;
    float mendStepsPerPoint = 60.0f;  // steps to mend one hit point at 100% (RimWorld: 120 ticks)
    float mendMinEnergy = 0.02f;
    float missingPartPoints = 20.0f;  // work a lost part counts for
    float followGuardM = 15.0f;    // a following machine finishes a fight this close to its leader
    // By the machine's core (race.core).
    struct Class {
        std::string core;
        int steel = 25;
        float mendEnergy = 0.33f;  // energy spent mending 100 hit points
    };
    std::vector<Class> classes;
};
COLONY_API BinderRules binderRulesFrom(const DefDatabase& defs);

class COLONY_API BinderSystem {
public:
    BinderSystem(Things& things, HealthSystem& health, FighterSystem& fighters, Facilities& facilities, const DefDatabase& defs,
                 const GameTime& time, uint64_t seed);
    void setFeralFaction(std::function<uint32_t()> faction) { feralFaction_ = std::move(faction); }
    const BinderRules& rules() const { return rules_; }

    // One game second: links the machines to their minds, counts the limit, sends charged machines back to their post,
    // and turns the long lost ones wild.
    void step();

    // ---- People
    bool isBinder(Entity pawn) const;  // alive, ours, with a link
    bool link(Entity pawn, std::string& error);
    // What the binders and what they wear add to the workshop's bandwidth.
    int bandwidth() const;
    float workSpeed(int craftingLevel) const;

    // ---- Machines
    bool isMachine(Entity e) const;        // alive and the colony's
    bool controlled(Entity machine) const;
    // Its own order, or the colony's; Guard while it fights near the leader or has a target it was sent at.
    MechOrder orderFor(Entity machine, MechOrder colony, Entity leader) const;
    // "guard", "follow", "recharge" or "all" (do what all of them do).
    bool setOrder(Entity machine, const std::string& order, std::string& error);
    // The player gave it a move or attack order: it now guards where it ends up.
    bool commanded(Entity machine, bool move, CellPos cell, std::string& error);
    void clearOrders();  // an order to all of them replaces each one's own

    // ---- Raising a wreck and mending
    bool canRaise(Entity pawn, Entity wreck, std::string& why) const;
    int raiseSteel(DefId machine) const;
    Entity raise(Entity pawn, Entity wreck, std::string& error);
    bool canMend(Entity pawn, Entity machine, std::string& why) const;
    float damageOf(Entity machine) const;  // hit points still to mend
    // Mends `points` with the machine's own energy. True when nothing is left to mend.
    bool mend(Entity machine, float points);

    void hashThing(Entity e, StateHasher& h) const;

private:
    const BinderRules::Class& classOf(DefId machine) const;
    int bandwidthOf(DefId machine) const;
    void turnFeral(Entity machine);

    Things& things_;
    HealthSystem& health_;
    FighterSystem& fighters_;
    Facilities& facilities_;
    const DefDatabase& defs_;
    const GameTime& time_;
    uint64_t seed_ = 0;
    BinderRules rules_;
    std::function<uint32_t()> feralFaction_;
};

}  // namespace colony
