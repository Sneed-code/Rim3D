#pragma once

// What the Workshop page of the character profile says about gear (docs/design/workshop-screen.md): which pieces can go
// to the bench, what mending one or fitting a part takes, and in plain words what stands in the way. The sim works it
// all out with the same rules the RepairGear and MendWorn jobs use; Unreal only draws it.

#include "ColonySim/Api.h"
#include "ColonySim/Defs.h"
#include "ColonySim/Entity.h"

#include <string>
#include <vector>

namespace colony {

class Sim;

// Where a piece of gear is, seen from one pawn.
enum class GearPlace : uint8_t {
    Worn,     // apparel on the pawn
    Weapon,   // one of the pawn's weapons, in hand or on the body
    Bag,      // in the pawn's bag
    Bench,    // on the map (or in a crafter's hands), marked for repair or with a part ordered
    Storage,  // on the map in a stockpile or on a rack
    Ground,   // lying within reach of the pawn
    Other,    // somewhere else: other people's gear, or lying about far off
};

struct GearEntry {
    Entity item = kNoEntity;
    DefId def;
    GearPlace place = GearPlace::Other;
    int quality = -1;
    float condition = 1.0f;  // 1 like new, 0 worn out: the smaller of hit points and durability
    bool gun = false;        // takes upgrade parts
    bool repairMarked = false;
    DefId fitOrder;          // the part ordered fitted, invalid for none
};

// The gear the page lists, in its order: worn, weapons, bag, at the bench, in storage, within reach. Of what lies on
// the map only guns and damaged pieces are listed (nothing can be done with the rest), worst condition first.
COLONY_API std::vector<GearEntry> workshopGear(const Sim& sim, Entity pawn);

// What it takes to mend a piece. `problem` is empty when a colonist can start on it as things are.
struct RepairOutlook {
    bool repairable = false;  // apparel or a weapon with hit points
    float condition = 1.0f;
    DefId material;
    int count = 0;         // units of `material` the best free colonist needs
    float minutes = 0.0f;  // game minutes of work for that colonist (0: nobody)
    int near = 0;          // units lying near the best bench
    std::string bench;     // label of the bench it would be done at (or the kinds of bench that can)
    std::string worker;    // the best free colonist's name; empty for none
    std::string problem;
};
COLONY_API RepairOutlook repairOutlook(const Sim& sim, Entity item);

// What fitting a part to a gun takes, and what the part changes ("+25% range").
struct FitOutlook {
    DefId part;
    std::string slot;
    int minSkill = 0;
    float minutes = 0.0f;
    int onMap = 0;        // how many of the part lie on the map
    bool fitted = false;  // this very part is in the gun
    bool ordered = false;
    std::vector<std::string> good;  // what gets better
    std::vector<std::string> bad;   // what gets worse
    std::string blocker;  // why it can never go on this gun as it is (the slot is taken, rifles only); empty if it can
    std::string problem;  // what is missing just now: the part, a bench, someone skilled; empty if it can start
};
// One for every upgrade part in the game, in def order; empty for a thing that is not a gun.
COLONY_API std::vector<FitOutlook> fitOutlooks(const Sim& sim, Entity gun);

}  // namespace colony
