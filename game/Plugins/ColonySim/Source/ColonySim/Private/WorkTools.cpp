// Tools for felling and mining (docs/design/work-tools.md, sneed 2026-11-30).
#include "ColonySim/WorkTools.h"

#include "ColonySim/Apparel.h"
#include "ColonySim/Combat.h"
#include "ColonySim/Things.h"

#include <algorithm>

namespace colony {

const char* workToolKindName(WorkToolKind kind) {
    switch (kind) {
        case WorkToolKind::Hands: return "Hands";
        case WorkToolKind::Melee: return "Melee";
        case WorkToolKind::Mineaxe: return "Mineaxe";
        case WorkToolKind::Toolkit: return "Toolkit";
    }
    return "Hands";
}

namespace {

constexpr const char* kWorkToolsToolkitNames[kToolkitToolCount] = {
    "",      "Hammer",  "Handsaw",     "Hacksaw", "Hatchet", "Chisel", "Wrench", "Blowtorch", "TapeMeasure",
    "SowingBag", "WateringCan", "Sickle", "Shovel", "Cleaver", "Ladle", "Shears", "MedKit"};

}  // namespace

const char* toolkitToolName(ToolkitTool tool) {
    const int i = static_cast<int>(tool);
    return i >= 0 && i < kToolkitToolCount ? kWorkToolsToolkitNames[i] : "";
}

ToolkitTool toolkitToolFromName(const std::string& name) {
    for (int i = 1; i < kToolkitToolCount; ++i) {
        if (name == kWorkToolsToolkitNames[i]) {
            return static_cast<ToolkitTool>(i);
        }
    }
    return ToolkitTool::None;
}

WorkToolRules WorkToolRules::read(const DefDatabase& defs) {
    WorkToolRules r;
    const Def* def = defs.find("Rules", "WorkTools");
    if (def == nullptr || !def->has("handsFactor")) {
        return r;
    }
    r.loaded = true;
    r.handsFactor = std::max(0.01, def->number("handsFactor", r.handsFactor));
    r.meleeFactor = std::max(0.01, def->number("meleeFactor", r.meleeFactor));
    r.mineaxeFactor = std::max(0.01, def->number("mineaxeFactor", r.mineaxeFactor));
    r.toolkitFactor = std::max(0.01, def->number("toolkitFactor", r.toolkitFactor));
    r.weldFrom = std::clamp(def->number("weldFrom", r.weldFrom), 0.0, 1.0);
    for (const std::string& key : def->keys("toolkitJobs")) {
        const std::string path = "toolkitJobs." + key;
        r.toolkitJobs.emplace_back(key, toolkitToolFromName(def->text(path.c_str())));
    }
    for (const std::string& key : def->keys("toolkitBenches")) {
        const std::string path = "toolkitBenches." + key;
        r.toolkitBenches.emplace_back(key, toolkitToolFromName(def->text(path.c_str())));
    }
    r.toolkitSowSecond = toolkitToolFromName(def->text("toolkitSowSecond"));
    r.toolkitSowSecondFrom = std::clamp(def->number("toolkitSowSecondFrom", r.toolkitSowSecondFrom), 0.0, 1.0);
    r.defaultMaterial = std::max(0.01, def->number("defaultMaterial", r.defaultMaterial));
    for (const std::string& key : def->keys("materials")) {
        const std::string path = "materials." + key;
        r.materials.emplace_back(key, std::max(0.01, def->number(path.c_str(), r.defaultMaterial)));
    }
    return r;
}

double WorkToolRules::materialFactor(const std::string& defName) const {
    for (const auto& [name, factor] : materials) {
        if (name == defName) {
            return factor;
        }
    }
    return defaultMaterial;
}

ToolkitTool WorkToolRules::toolkitForJob(const std::string& jobType) const {
    for (const auto& [name, tool] : toolkitJobs) {
        if (name == jobType) {
            return tool;
        }
    }
    return ToolkitTool::None;
}

ToolkitTool WorkToolRules::toolkitForBench(const std::string& benchDefName) const {
    for (const auto& [name, tool] : toolkitBenches) {
        if (name == benchDefName) {
            return tool;
        }
    }
    return ToolkitTool::None;
}

bool isMineaxe(const DefDatabase& defs, DefId def) {
    return def.valid() && defs.get(def).text("workTool.kind") == "Mineaxe";
}

bool isToolkit(const DefDatabase& defs, DefId def) {
    return def.valid() && defs.get(def).text("workTool.kind") == "Toolkit";
}

Entity carriedToolkit(const Things& things, const DefDatabase& defs, Entity pawn) {
    const entt::registry& reg = things.registry();
    const Gear* gear = reg.valid(pawn) ? reg.try_get<Gear>(pawn) : nullptr;
    if (gear == nullptr) {
        return kNoEntity;
    }
    for (const Entity item : gear->inventory) {
        if (reg.valid(item) && reg.all_of<Thing>(item) && isToolkit(defs, reg.get<Thing>(item).def)) {
            return item;
        }
    }
    return kNoEntity;
}

namespace {

// What an item is made of for its work speed: a Mineaxe says (`workTool.material`), anything else by its stuff.
std::string workToolMaterialOf(const entt::registry& reg, const DefDatabase& defs, Entity item) {
    const DefId def = reg.get<Thing>(item).def;
    if (defs.get(def).has("workTool.material")) {
        return defs.get(def).text("workTool.material");
    }
    const MadeOf* made = reg.try_get<MadeOf>(item);
    return made != nullptr && made->stuff.valid() ? defs.get(made->stuff).defName() : std::string();
}

}  // namespace

WorkToolChoice chooseWorkTool(const Things& things, const DefDatabase& defs, const WorkToolRules& rules, Entity pawn,
                              Entity meleeWeapon) {
    WorkToolChoice best;
    const entt::registry& reg = things.registry();
    if (!reg.valid(pawn)) {
        return best;
    }
    const auto factorOf = [&](double kind, Entity item) {
        if (!rules.loaded) {
            return 1.0;
        }
        const std::string material = item != kNoEntity ? workToolMaterialOf(reg, defs, item) : std::string();
        return kind * (material.empty() ? rules.defaultMaterial : rules.materialFactor(material));
    };
    best.factor = rules.loaded ? rules.handsFactor : 1.0;
    if (meleeWeapon != kNoEntity && reg.valid(meleeWeapon) && reg.all_of<Thing>(meleeWeapon)) {
        best.kind = WorkToolKind::Melee;
        best.item = meleeWeapon;
        best.def = reg.get<Thing>(meleeWeapon).def;
        best.factor = factorOf(rules.meleeFactor, meleeWeapon);
    }
    if (const Gear* gear = reg.try_get<Gear>(pawn)) {
        for (const Entity item : gear->inventory) {
            if (!reg.valid(item) || !reg.all_of<Thing>(item) || !isMineaxe(defs, reg.get<Thing>(item).def)) {
                continue;
            }
            const double factor = factorOf(rules.mineaxeFactor, item);
            if (best.kind != WorkToolKind::Mineaxe || factor > best.factor) {
                best.kind = WorkToolKind::Mineaxe;
                best.item = item;
                best.def = reg.get<Thing>(item).def;
                best.factor = factor;
            }
        }
    }
    // No Mineaxe: the toolkit's steel hatchet (a tree) or hammer (rock) when it beats bare hands or the weapon.
    if (best.kind != WorkToolKind::Mineaxe && rules.loaded) {
        const Entity kit = carriedToolkit(things, defs, pawn);
        const double factor = rules.meleeFactor * rules.materialFactor("Steel") * rules.toolkitFactor;
        if (kit != kNoEntity && factor > best.factor) {
            best.kind = WorkToolKind::Toolkit;
            best.item = kit;
            best.def = reg.get<Thing>(kit).def;
            best.factor = factor;
        }
    }
    return best;
}

}  // namespace colony
