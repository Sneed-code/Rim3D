#pragma once

#include "ColonySim/Api.h"
#include "ColonySim/Defs.h"
#include "ColonySim/Entity.h"
#include "ColonySim/Grid.h"

#include <cstdint>
#include <functional>
#include <string>

namespace colony {

class DefDatabase;
class HealthSystem;
class JobSystem;
class PrisonerSystem;
class StateHasher;
class Things;

// Lugging a downed pawn (sneed 2026-12-01, docs/design/pawn-carry.md): the player's colonist stands over a downed person
// and presses X; it bends, hooks the body onto its back, back to back, and walks off with it, slowed. X again sets it
// down: in the bed beside it if there is one that fits (a medical or free bed for its own people, a prison bed for anyone
// else, who becomes a prisoner), else on the ground behind it. The AI's rescues and captures (JobSystem's LiftPawn and
// LayPawn steps) take the same lift and lay times, so every carry looks the same. Unreal draws it (UBodyCarrySubsystem).

// The numbers (Rules/PawnCarryRules). RimWorld carries a downed pawn at once and at full pace: all ours.
struct PawnCarryRules {
    float liftSeconds = 1.4f;  // real seconds to get the body up onto the back (the carrier stands still)
    float laySeconds = 1.1f;   // and to set it down
    float reachM = 1.8f;       // the downed body's middle at most this far from the carrier's to pick it up
    float bedReachM = 2.6f;    // a bed's slot this close when X sets it down: it goes into that bed
    float moveFactor = 0.6f;   // the carrier's pace with a body on its back
    // Who carries in both arms before the chest instead of on the back (sneed 2026-12-25; whoever has wings always does): a
    // rescuer with no enemy near, one in the middle of a fight, whoever makes a captive or an arrest, and the player's colonist.
    bool frontRescue = true;
    bool frontInDanger = false;
    bool frontCapture = false;
    bool frontPlayer = false;
    float frontLiftSeconds = 2.6f;  // kneel, ease them flat, take them up...
    float frontLaySeconds = 1.6f;   // ...and lay them down
};

COLONY_API PawnCarryRules pawnCarryRulesFrom(const DefDatabase& defs);

enum class CarryPhase : uint8_t { None, Lift, Carry, Lay };

// On the player's colonist while it carries someone.
struct HandCarry {
    Entity carried = kNoEntity;
    CarryPhase phase = CarryPhase::Lift;
    int left = 0;               // steps of the lift or lay still to go
    Entity bed = kNoEntity;     // laying: the bed it goes into, or none (the ground)
    CellPos cell;               // laying: the bed's slot, or the ground cell it goes to
};

// On the body being carried by hand.
struct HandCarried {
    Entity by = kNoEntity;
};

// What Unreal draws for a carrier (ThingView::carryPhase and the rest).
struct CarryView {
    CarryPhase phase = CarryPhase::None;
    float share = 0.0f;  // 0 to 1 through a lift or lay; 1 while carrying
    float toX = 0.0f;    // laying: where the body goes (metres)
    float toY = 0.0f;
    bool toBed = false;
    bool front = false;  // in both arms before the chest, not on the back
};

// A dead machine whose core has been taken (sneed 2026-12-10: "we no longer haul mechanoids ... you access their core
// looting it (the corpse remains the same)"). The wreck stays where it lies; F gets nothing more from it.
struct CoreTaken {
    uint8_t set = 1;
};

class COLONY_API PawnCarrier {
public:
    PawnCarrier(Things& things, HealthSystem& health, JobSystem& jobs);
    void setRules(const PawnCarryRules& rules) { rules_ = rules; }
    const PawnCarryRules& rules() const { return rules_; }
    void setPrisoners(PrisonerSystem* prisoners) { prisoners_ = prisoners; }
    // Lays a dead person that was put down beside an open grave into it (Burials.h). False if there is none.
    void setBury(std::function<bool(Entity pawn, Entity body)> bury) { bury_ = std::move(bury); }
    // Whether someone else holds this body now (a job's carrier, a fighter dragging it, a kidnapper).
    void setBusyCheck(std::function<bool(Entity)> busy) { busy_ = std::move(busy); }
    // Says whether a pawn is the player's side (it goes to a patient's bed) or not (a prison bed).
    void setOwnSide(std::function<bool(Entity)> own) { ownSide_ = std::move(own); }

    // X with nothing on the back: lifts `target` (kNoEntity: the nearest downed body in reach). False with `error`.
    bool pickUp(Entity pawn, Entity target, std::string& error);
    // X with a body on the back: sets it down (in a bed in reach, else on the ground). False with `error`.
    bool putDown(Entity pawn, std::string& error);
    // Lets go at once, where it stands (a roll, the carrier downed, control lost). Nothing if not carrying.
    void drop(Entity pawn);

    // The body on `pawn`'s back (lifting, carrying or laying it), or kNoEntity.
    Entity carrying(Entity pawn) const;
    bool busy(Entity pawn) const;  // lifting or laying: it can't move or act
    // The carrier's pace: 0 lifting or laying, moveFactor carrying, else 1.
    float moveFactor(Entity pawn) const;
    CarryView view(Entity pawn) const;
    // The nearest downed body `pawn` could pick up now, or kNoEntity (for the prompt).
    Entity pickable(Entity pawn) const;
    // The nearest dead machine in reach whose core `pawn` could take now (F), or kNoEntity.
    Entity coreLootable(Entity pawn) const;
    // Whether `wreck` is a dead machine in `pawn`'s reach with its core still in it, and which core def it gives
    // (`race.core`). False with `error` otherwise.
    bool canLootCore(Entity pawn, Entity wreck, DefId& core, std::string& error) const;
    // The bed X would lay the carried body in now, or kNoEntity (the ground).
    Entity bedInReach(Entity pawn, CellPos* slot = nullptr) const;

    // Lifts and lays go on, the body follows its carrier; a carrier downed or a body that got up or is gone lets go.
    void step();
    void hash(StateHasher& h) const;

    // Steps for a lift or lay (AI jobs use them too).
    int liftSteps(bool front = false) const;
    int laySteps(bool front = false) const;

private:
    bool canCarry(Entity pawn, Entity target, std::string& error) const;
    void follow(Entity pawn, const HandCarry& c);
    void finishLay(Entity pawn, HandCarry& c);

    Things& things_;
    HealthSystem& health_;
    JobSystem& jobs_;
    PrisonerSystem* prisoners_ = nullptr;
    std::function<bool(Entity)> busy_;
    std::function<bool(Entity, Entity)> bury_;
    std::function<bool(Entity)> ownSide_;
    PawnCarryRules rules_;
};

}  // namespace colony
