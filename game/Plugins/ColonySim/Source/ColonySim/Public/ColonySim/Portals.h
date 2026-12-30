#pragma once

#include "ColonySim/Api.h"
#include "ColonySim/Cover.h"
#include "ColonySim/Entity.h"
#include "ColonySim/Events.h"
#include "ColonySim/Map.h"
#include "ColonySim/PortalWay.h"

#include <cstdint>
#include <functional>
#include <string>
#include <vector>

namespace colony {

class CombatSystem;
class DefDatabase;
class Flood;
class FlungSystem;
class HealthSystem;
class LevitateSystem;
class ParkourSystem;
class Pathfinder;
class SpellSystem;
class StateHasher;
class Things;
struct GameTime;

// Dimensional doors (docs/design/abilities.md "Dimensional door"): where one can stand, who and what goes through, the water that runs
// through it, and the short cut it is for whoever walks. One pair at a time: a new one shuts the old one.
class COLONY_API PortalSystem {
public:
    // Everything it carries through belongs to somebody else.
    struct Parts {
        Things& things;
        Map& map;
        CombatSystem& combat;
        HealthSystem& health;
        LevitateSystem& levitate;
        ParkourSystem& parkour;
        FlungSystem& flung;
        SpellSystem& spells;
        Flood& flood;
        Pathfinder& pathfinder;
        const DefDatabase& defs;
        const GameTime& time;
    };
    explicit PortalSystem(const Parts& parts);

    void setEventLog(std::vector<Event>* events) { events_ = events; }
    // Something else moves their body for now (a carry, a finisher, a move of the martial arts, a climb).
    void setHeld(std::function<bool(Entity)> hook) { held_ = std::move(hook); }
    // Half as wide as a body is, and how tall it stands, metres.
    void setSize(std::function<float(Entity)> half, std::function<float(Entity)> tall) {
        half_ = std::move(half);
        tall_ = std::move(tall);
    }
    // Somebody is elsewhere now. `way`: they are walking a path that leads through it, and go on along it.
    void setMoved(std::function<void(Entity, bool way)> hook) { moved_ = std::move(hook); }
    // Riders are set on their seats again (a mount went through).
    void setSeats(std::function<void()> hook) { seats_ = std::move(hook); }

    const std::vector<PortalPair>& pairs() const { return pairs_; }
    const std::vector<PortalPass>& passes() const { return passes_; }  // of the last two seconds, for the eye alone

    // Where a door aimed there would open, both ends, else why not. The same for the aim display and the cast. `freeAir`: the point is the
    // middle of the far ball, wherever that is; else a place on the ground or a floor to stand it on. It is drawn back toward the caster as far
    // as it has to be to be clear of walls. False still leaves the far end in `out`, as near as it got.
    bool place(Entity caster, float range, float radius, float ax, float ay, float az, bool freeAir, PortalPair& out, std::string& why) const;
    // Opens it. The pair that was open shuts.
    uint32_t open(const PortalPair& pair, int life);
    bool shut(uint32_t id);  // draws shut now

    // A shot's stretch this step: it goes into an end before `most` of the way: then where it comes out of the other, on what level.
    bool carry(float& x, float& y, float& z, float nx, float ny, float nz, float most, int& level) const;
    // A place somebody was told to go to by one who had not yet seen them go through: the same place on this side.
    void follow(Entity pawn, float& x, float& y) const;
    // A way on foot between two places through an open door, for whoever has no other. The cells after `start`.
    bool wayThrough(CellPos start, CellPos goal, float pace, std::vector<CellPos>& out);
    // What eyes don't get past: nobody sees through a window whom they could not aim at.
    void addDarks(std::vector<DarkBall>& darks) const;

    void step();

    void hashState(StateHasher& h) const;
    struct Saved {
        std::vector<PortalPair> pairs;
        uint32_t next = 1;
    };
    Saved save() const { return Saved{pairs_, next_}; }
    void restore(Saved saved);

private:
    // The floor under an end, for whoever walks in or comes out there.
    struct Landing {
        bool in = false;    // can be walked into...
        bool out = false;   // ...and out of without a fall that hurts
        CellPos cell;
    };
    Landing landing(const PortalEnd& e, float radius) const;
    bool roomy(float x, float y, float z) const;
    bool entrance(Entity caster, float radius, PortalPair& out) const;
    float middleOf(Entity pawn, float& feet) const;
    bool tooBig(Entity pawn, float radius) const;
    void bodies(PortalPair& p);
    void loose(PortalPair& p);
    void water(const PortalPair& p);
    void guide(const PortalPair& p);
    void reroute(const PortalPair& p);  // whoever was on their way to it finds another way
    bool across(Entity pawn, const PortalPair& p, int from, float feet);
    bool joined(CellPos start, float x, float y, CellPos goal, const PortalPair& p, int from, bool smooth, std::vector<CellPos>& out);
    void note(Entity what, const PortalPair& p, int from);
    void tell(const char* what, Entity thing, const PortalPair& p, int end, float amount) const;

    Parts at_;
    std::vector<PortalPair> pairs_;
    std::vector<PortalPass> passes_;
    uint32_t next_ = 1;
    std::function<bool(Entity)> held_;
    std::function<float(Entity)> half_;
    std::function<float(Entity)> tall_;
    std::function<void(Entity, bool)> moved_;
    std::function<void()> seats_;
    std::vector<Event>* events_ = nullptr;
};

}  // namespace colony
