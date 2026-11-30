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
    }
    return "Hands";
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

bool isMineaxe(const DefDatabase& defs, DefId def) {
    return def.valid() && defs.get(def).text("workTool.kind") == "Mineaxe";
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
    return best;
}

}  // namespace colony
