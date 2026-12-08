#pragma once

#include "ColonySim/Api.h"
#include "ColonySim/Defs.h"
#include "ColonySim/Entity.h"

#include <cstdint>
#include <string>
#include <utility>
#include <vector>

namespace colony {

class Things;

// What a pawn cuts trees and breaks rock with (sneed 2026-11-30, docs/design/work-tools.md). RimWorld has no tools:
// its plant cutting and mining speeds stand for a colonist with a decent tool, so here that baseline is a melee weapon
// (factor 1). A pawn with nothing fit for it punches trees and knocks at rock with a stone it picks up (slower); a
// Mineaxe in its bag (an axe and a pick in one head, an item, never a weapon) does the job `mineaxeFactor` times as
// fast as a melee weapon of the same material. The material scales both.
enum class WorkToolKind : uint8_t {
    Hands,    // fists on a tree, a stone in the hand on rock
    Melee,    // the pawn's own melee weapon (in the hands or on the belt)
    Mineaxe,  // a Mineaxe from its bag: the axe side on trees, the pick side on rock
    Toolkit,  // the toolkit's hatchet on trees, its hammer on rock (better than hands or a poor weapon, never a Mineaxe)
};

// The tool a colonist takes out of its toolkit for the job in hand (sneed 2026-12-06, docs/design/work-tools.md
// "The toolkit"): the sim picks it, Unreal draws it in the right fist. Kept in this order (the snapshot sends the number).
enum class ToolkitTool : uint8_t {
    None,
    Hammer,
    Handsaw,
    Hacksaw,
    Hatchet,
    Chisel,
    Wrench,
    Blowtorch,
    TapeMeasure,
    SowingBag,
    WateringCan,
    Sickle,
    Shovel,
    Cleaver,
    Ladle,
    Shears,
    MedKit,
};
constexpr int kToolkitToolCount = 17;

// "Hammer" for ToolkitTool::Hammer ("" for None); and back (None for a name it doesn't know).
COLONY_API const char* toolkitToolName(ToolkitTool tool);
COLONY_API ToolkitTool toolkitToolFromName(const std::string& name);

COLONY_API const char* workToolKindName(WorkToolKind kind);

struct COLONY_API WorkToolRules {
    double handsFactor = 0.5;     // bare hands and a stone, against a melee weapon's 1
    double meleeFactor = 1.0;     // a melee weapon of a material with factor 1 (steel): RimWorld's own speeds
    double mineaxeFactor = 5.0;   // a Mineaxe: 400% faster than a melee weapon of the same material
    double weldFrom = 0.5;  // the share of a metal frame's work after which it is welded (cosmetic, sneed 2026-12-07)
    double toolkitFactor = 1.5;   // a toolkit in the bag: the matching job 50% faster (sneed 2026-12-06)
    double defaultMaterial = 1.0;  // a material the table doesn't name, or a weapon made of nothing
    std::vector<std::pair<std::string, double>> materials;  // by Things defName ("WoodLog", "Steel"; "Stone" for knapped stone)
    // Which toolkit tool a job type ("BuildFrame") or a work bench ("FueledSmithy") takes; a job or bench not named has none
    // and goes at its usual pace. A SowCrop names the first tool (seeds in) and `toolkitSowSecond` the second (watering).
    std::vector<std::pair<std::string, ToolkitTool>> toolkitJobs;
    std::vector<std::pair<std::string, ToolkitTool>> toolkitBenches;
    ToolkitTool toolkitSowSecond = ToolkitTool::None;
    double toolkitSowSecondFrom = 0.6;  // the share of the sowing work after which the second tool comes out
    bool loaded = false;  // the WorkTools rules were found (test defs may have none: then every tool is factor 1)

    static WorkToolRules read(const DefDatabase& defs);
    double materialFactor(const std::string& defName) const;
    ToolkitTool toolkitForJob(const std::string& jobType) const;
    ToolkitTool toolkitForBench(const std::string& benchDefName) const;
};

// The tool a pawn works trees and rock with, and how much faster than RimWorld's baseline it makes the job.
struct WorkToolChoice {
    WorkToolKind kind = WorkToolKind::Hands;
    Entity item = kNoEntity;  // the Mineaxe or the melee weapon; none for hands
    DefId def;                // its def
    double factor = 1.0;      // times the job's usual speed
};

// Whether a Things def is a Mineaxe (`workTool.kind` "Mineaxe").
COLONY_API bool isMineaxe(const DefDatabase& defs, DefId def);

// Whether a Things def is a toolkit (`workTool.kind` "Toolkit").
COLONY_API bool isToolkit(const DefDatabase& defs, DefId def);

// The toolkit in the pawn's bag, if it carries one.
COLONY_API Entity carriedToolkit(const Things& things, const DefDatabase& defs, Entity pawn);

// The best tool the pawn carries: a Mineaxe in its bag (the fastest if several), else its melee weapon (in the hands or
// stowed on the body), else a toolkit's hatchet or hammer (when it beats the weapon), else its hands. `meleeWeapon` is the weapon it carries in the melee slot or holds, if any (the
// combat system knows that). With no WorkTools rules loaded every choice has factor 1.
COLONY_API WorkToolChoice chooseWorkTool(const Things& things, const DefDatabase& defs, const WorkToolRules& rules, Entity pawn,
                                         Entity meleeWeapon);

}  // namespace colony
