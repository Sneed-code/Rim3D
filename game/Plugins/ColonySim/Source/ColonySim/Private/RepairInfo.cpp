#include "ColonySim/RepairInfo.h"

#include "ColonySim/Apparel.h"
#include "ColonySim/Bills.h"
#include "ColonySim/Colonist.h"
#include "ColonySim/Combat.h"
#include "ColonySim/Construction.h"
#include "ColonySim/Crafting.h"
#include "ColonySim/Designations.h"
#include "ColonySim/Fighters.h"
#include "ColonySim/Health.h"
#include "ColonySim/Jobs.h"
#include "ColonySim/Repair.h"
#include "ColonySim/Sim.h"
#include "ColonySim/Things.h"

#include <algorithm>
#include <cmath>
#include <cstdio>

namespace colony {

namespace {

// Names are prefixed because Unreal's unity builds merge .cpp files together.

constexpr float kRepairInfoReachSq = 2.0f * 2.0f + 0.01f;  // the inventory's reach (Inventory.cpp)

std::string repairInfoCapital(std::string text) {
    if (!text.empty() && text[0] >= 'a' && text[0] <= 'z') {
        text[0] = static_cast<char>(text[0] - 'a' + 'A');
    }
    return text;
}

// Everyone who has the item on them: the wearer, or whoever holds or carries it.
Entity repairInfoHolder(const entt::registry& reg, Entity item, bool& worn) {
    worn = false;
    for (const auto [pawn, gear] : reg.view<const Gear>().each()) {
        if (std::find(gear.apparel.begin(), gear.apparel.end(), item) != gear.apparel.end()) {
            worn = true;
            return pawn;
        }
        if (gear.weapon == item || std::find(gear.stowed.begin(), gear.stowed.end(), item) != gear.stowed.end() ||
            std::find(gear.inventory.begin(), gear.inventory.end(), item) != gear.inventory.end()) {
            return pawn;
        }
    }
    for (const auto [pawn, carrying] : reg.view<const Carrying>().each()) {
        if (carrying.thing == item) {
            return pawn;
        }
    }
    return kNoEntity;
}

// The level the work would be done on: the item's own, or its holder's.
int repairInfoLevel(const entt::registry& reg, Entity item, Entity holder) {
    if (const Position* pos = reg.try_get<Position>(item)) {
        return pos->level;
    }
    const Position* pos = holder != kNoEntity ? reg.try_get<Position>(holder) : nullptr;
    return pos != nullptr ? pos->level : 0;
}

struct RepairInfoWorker {
    Entity pawn = kNoEntity;
    std::string name;
    std::string blocker;  // when there is nobody
};

std::string repairInfoName(const Colonist& colonist) {
    return colonist.nickName.empty() ? colonist.firstName : colonist.nickName;
}

// The best colonist for the work type that holds `task`: up and about, not walked by the player, with that work switched
// on, and at least `minSkill` in the repair skill.
RepairInfoWorker repairInfoWorker(const Sim& sim, const char* task, int minSkill) {
    RepairInfoWorker out;
    const entt::registry& reg = sim.things().registry();
    const RepairNumbers& numbers = sim.repair().numbers();
    DefId work;
    for (const DefId id : sim.defs().idsOfKind("WorkTypes")) {
        const Def& def = sim.defs().get(id);
        for (size_t i = 0; i < def.count("tasks"); ++i) {
            work = def.textAt("tasks", i) == task ? id : work;
        }
    }
    const std::string workName = work.valid() ? repairInfoCapital(sim.defs().get(work).label()) : std::string("that");
    int best = -1;
    bool anyWithWork = false;
    bool onlyYou = false;
    for (const auto [pawn, colonist] : reg.view<const Colonist>().each()) {
        const Thing* thing = reg.try_get<Thing>(pawn);
        const Faction* faction = reg.try_get<Faction>(pawn);
        const WorkSettings* settings = reg.try_get<WorkSettings>(pawn);
        if (thing == nullptr || (faction != nullptr && faction->id != kPlayerFaction) || settings == nullptr || !sim.things().spawned(pawn) ||
            sim.health().incapacitated(pawn)) {
            continue;
        }
        bool does = false;
        for (const WorkPriority& entry : settings->entries) {
            does = does || (entry.workType == work && entry.priority > 0 && !entry.disabled);
        }
        if (!does) {
            continue;
        }
        if (reg.all_of<PlayerControl>(pawn)) {
            onlyYou = true;
            continue;
        }
        anyWithWork = true;
        const int level = sim.jobs().bills().skillLevel(pawn, numbers.skill);
        if (level >= minSkill && (level > best || (level == best && pawn < out.pawn))) {
            best = level;
            out.pawn = pawn;
            out.name = repairInfoName(colonist);
        }
    }
    if (out.pawn == kNoEntity) {
        out.blocker = anyWithWork ? "Nobody has " + numbers.skill + " " + std::to_string(minSkill) + ", which this needs"
                      : onlyYou   ? "Only you do " + workName + " work, and you do it when you let go of the controls"
                                  : "Nobody does " + workName + " work (switch it on in the Work tab)";
    }
    return out;
}

struct RepairInfoBench {
    Entity bench = kNoEntity;
    std::string label;
    int near = 0;
    std::string blocker;
};

// The bench for the work on a level: one that runs and has `count` of `material` round it, else the one with the most.
RepairInfoBench repairInfoBench(const Sim& sim, const std::string& kind, int level, DefId material, int count) {
    RepairInfoBench out;
    const RepairSystem& repair = sim.repair();
    const entt::registry& reg = sim.things().registry();
    const auto takes = [&](DefId def) { return kind.empty() ? repair.benchFits(def) : repair.benchRepairs(def, kind); };
    bool stands = false;
    for (const auto [bench, thing, footprint, pos] : reg.view<const Thing, const Footprint, const Position>().each()) {
        (void)footprint;
        if (pos.level != level || !takes(thing.def) || reg.any_of<ConstructionSite, MarkedForDeconstruct>(bench)) {
            continue;
        }
        const std::string label = sim.defs().get(thing.def).label();
        if (!stands) {
            stands = true;
            out.label = label;
        }
        if (!sim.jobs().buildingRuns(bench)) {
            continue;
        }
        const int near = material.valid() ? repair.stockNear(material, cellOf(pos), pos.level) : 0;
        if (out.bench == kNoEntity || near > out.near || (near == out.near && bench < out.bench)) {
            out.bench = bench;
            out.near = near;
            out.label = label;
        }
    }
    if (out.bench != kNoEntity) {
        if (material.valid() && out.near < count) {
            char text[200];
            const int radius = static_cast<int>(std::lround(repair.numbers().materialRadius));
            std::snprintf(text, sizeof(text), "Put %d %s within %d m of the %s (%d there now)", count, sim.defs().get(material).label().c_str(),
                          radius, out.label.c_str(), out.near);
            out.blocker = text;
        }
        return out;
    }
    if (stands) {
        out.blocker = "The " + out.label + " has no power";
        return out;
    }
    // None built: name the kinds that would do.
    std::string kinds;
    for (const DefId id : sim.defs().idsOfKind("Things")) {
        if (takes(id)) {
            kinds += (kinds.empty() ? "" : " or ") + sim.defs().get(id).label();
        }
    }
    out.label = kinds;
    out.blocker = "Build a bench for it: " + kinds;
    return out;
}

// Game minutes a pawn takes for so much work at a bench, as JobSystem::gearWork counts it (light left out).
float repairInfoMinutes(const Sim& sim, Entity pawn, Entity bench, float work) {
    if (pawn == kNoEntity) {
        return 0.0f;
    }
    const BillSystem& bills = sim.jobs().bills();
    const BillNumbers& numbers = bills.numbers();
    const int skill = bills.skillLevel(pawn, sim.repair().numbers().skill);
    const float benchFactor = bench != kNoEntity ? sim.crafting().benchSpeed(sim.things().registry().get<Thing>(bench).def) : 1.0f;
    const float speed = static_cast<float>(numbers.skillSpeedBase + numbers.skillSpeedPerLevel * skill) *
                        sim.health().capacityValue(pawn, "Manipulation") * benchFactor;
    return speed > 0.0f ? work / speed / 60.0f : 0.0f;
}

void repairInfoEffect(FitOutlook& out, float factor, const char* what, bool moreIsGood) {
    if (std::fabs(factor - 1.0f) < 0.005f) {
        return;
    }
    char text[96];
    std::snprintf(text, sizeof(text), "%+d%% %s", static_cast<int>(std::lround((factor - 1.0f) * 100.0f)), what);
    ((factor > 1.0f) == moreIsGood ? out.good : out.bad).push_back(text);
}

}  // namespace

std::vector<GearEntry> workshopGear(const Sim& sim, Entity pawn) {
    std::vector<GearEntry> out;
    const entt::registry& reg = sim.things().registry();
    const RepairSystem& repair = sim.repair();
    const auto entryOf = [&](Entity item, GearPlace place, GearEntry& entry) {
        const Thing* thing = reg.valid(item) ? reg.try_get<Thing>(item) : nullptr;
        if (thing == nullptr || !reg.all_of<HitPoints>(item) || repair.kindOf(thing->def).empty()) {
            return false;
        }
        entry.item = item;
        entry.def = thing->def;
        entry.place = place;
        const Quality* quality = reg.try_get<Quality>(item);
        entry.quality = quality != nullptr ? static_cast<int>(quality->level) : -1;
        entry.condition = std::clamp(ApparelStats::condition(reg, item), 0.0f, 1.0f);
        entry.gun = sim.combat().isGun(thing->def);
        entry.repairMarked = reg.all_of<RepairMark>(item);
        const FitOrder* order = reg.try_get<FitOrder>(item);
        entry.fitOrder = order != nullptr ? order->part : DefId{};
        return true;
    };
    const auto add = [&](Entity item, GearPlace place) {
        GearEntry entry;
        if (entryOf(item, place, entry)) {
            out.push_back(entry);
        }
    };
    if (const Gear* gear = reg.valid(pawn) ? reg.try_get<Gear>(pawn) : nullptr) {
        for (const Entity item : gear->apparel) {
            add(item, GearPlace::Worn);
        }
        if (gear->weapon != kNoEntity) {
            add(gear->weapon, GearPlace::Weapon);
        }
        for (const Entity item : gear->stowed) {
            if (item != gear->weapon) {
                add(item, GearPlace::Weapon);
            }
        }
        for (const Entity item : gear->inventory) {
            add(item, GearPlace::Bag);
        }
    }
    const Position* at = reg.valid(pawn) ? reg.try_get<Position>(pawn) : nullptr;
    std::vector<GearEntry> map;
    // At the bench: marked, wherever it lies, and also while a crafter carries it there.
    for (const auto [carrier, carrying] : reg.view<const Carrying>().each()) {
        (void)carrier;
        GearEntry entry;
        if (reg.valid(carrying.thing) && reg.any_of<RepairMark, FitOrder>(carrying.thing) && entryOf(carrying.thing, GearPlace::Bench, entry)) {
            map.push_back(entry);
        }
    }
    for (const auto [item, thing, pos] : reg.view<const Thing, const Position>().each()) {
        GearEntry entry;
        if (thing.category != ThingCategory::Item || !entryOf(item, GearPlace::Other, entry)) {
            continue;
        }
        const float dx = at != nullptr ? pos.x - at->x : 0.0f;
        const float dy = at != nullptr ? pos.y - at->y : 0.0f;
        const bool stored = sim.jobs().inStorage(cellOf(pos));
        if (entry.repairMarked || entry.fitOrder.valid()) {
            entry.place = GearPlace::Bench;
        } else if (!entry.gun && entry.condition >= 1.0f) {
            continue;
        } else if (stored) {
            entry.place = GearPlace::Storage;
        } else if (at != nullptr && pos.level == at->level && dx * dx + dy * dy <= kRepairInfoReachSq) {
            entry.place = GearPlace::Ground;
        } else {
            continue;
        }
        map.push_back(entry);
    }
    std::sort(map.begin(), map.end(), [](const GearEntry& a, const GearEntry& b) {
        if (a.place != b.place) {
            return a.place < b.place;
        }
        return a.condition != b.condition ? a.condition < b.condition : a.item < b.item;
    });
    out.insert(out.end(), map.begin(), map.end());
    return out;
}

RepairOutlook repairOutlook(const Sim& sim, Entity item) {
    RepairOutlook out;
    const entt::registry& reg = sim.things().registry();
    const RepairSystem& repair = sim.repair();
    if (!reg.valid(item) || !reg.all_of<Thing, HitPoints>(item)) {
        return out;
    }
    const std::string kind = repair.kindOf(reg.get<Thing>(item).def);
    if (kind.empty()) {
        return out;
    }
    out.repairable = true;
    out.condition = std::clamp(ApparelStats::condition(reg, item), 0.0f, 1.0f);
    if (out.condition >= 1.0f) {
        return out;
    }
    bool worn = false;
    const Entity holder = repairInfoHolder(reg, item, worn);
    // A worn piece is mended by its wearer, whatever work it does; anything else by whoever does that work.
    RepairInfoWorker worker;
    const Colonist* wearer = worn ? reg.try_get<Colonist>(holder) : nullptr;
    if (wearer != nullptr) {
        worker.pawn = holder;
        worker.name = repairInfoName(*wearer);
        if (reg.all_of<PlayerControl>(holder)) {
            worker.blocker = "You mend it at the bench yourself when you let go of the controls";
        }
    } else {
        worker = repairInfoWorker(sim, kind == "Apparel" ? "RepairApparel" : "RepairWeapons", repair.repairMinSkill());
    }
    const int cut = worker.pawn != kNoEntity ? sim.jobs().bills().skillLevel(worker.pawn, repair.numbers().costCutSkill) : 0;
    const RepairCost cost = repair.costOf(item, cut);
    out.material = cost.material;
    out.count = cost.count;
    const RepairInfoBench bench = repairInfoBench(sim, kind, repairInfoLevel(reg, item, holder), cost.material, cost.count);
    out.near = bench.near;
    out.bench = bench.label;
    out.worker = worker.name;
    out.minutes = repairInfoMinutes(sim, worker.pawn, bench.bench, cost.work);
    out.problem = !bench.blocker.empty() ? bench.blocker : worker.blocker;
    return out;
}

std::vector<FitOutlook> fitOutlooks(const Sim& sim, Entity gun) {
    std::vector<FitOutlook> out;
    const entt::registry& reg = sim.things().registry();
    const RepairSystem& repair = sim.repair();
    if (!reg.valid(gun) || !reg.all_of<Thing>(gun) || !sim.combat().isGun(reg.get<Thing>(gun).def)) {
        return out;
    }
    bool worn = false;
    const int level = repairInfoLevel(reg, gun, repairInfoHolder(reg, gun, worn));
    const FitOrder* order = reg.try_get<FitOrder>(gun);
    const std::vector<DefId>& fitted = repair.fitted(gun);
    for (const UpgradeSpec& spec : repair.upgrades()) {
        FitOutlook fit;
        fit.part = spec.part;
        fit.slot = spec.slot;
        fit.minSkill = spec.minSkill;
        fit.fitted = std::find(fitted.begin(), fitted.end(), spec.part) != fitted.end();
        fit.ordered = order != nullptr && order->part == spec.part;
        repairInfoEffect(fit, spec.range, "range", true);
        repairInfoEffect(fit, spec.accuracy, "accuracy", true);
        repairInfoEffect(fit, spec.magazine, "magazine", true);
        repairInfoEffect(fit, spec.recoil, "recoil", false);
        repairInfoEffect(fit, spec.cooldown, "wait between shots", false);
        repairInfoEffect(fit, spec.warmup, "aiming time", false);
        repairInfoEffect(fit, spec.reload, "reload time", false);
        fit.onMap = sim.jobs().bills().stockOf(spec.part);
        if (!fit.fitted) {
            fit.blocker = repairInfoCapital(repair.fitBlocker(gun, spec.part));
            const RepairInfoBench bench = repairInfoBench(sim, std::string(), level, spec.part, 1);
            const RepairInfoWorker worker = repairInfoWorker(sim, "RepairWeapons", spec.minSkill);
            fit.minutes = repairInfoMinutes(sim, worker.pawn, bench.bench, spec.work);
            fit.problem = bench.bench == kNoEntity ? bench.blocker
                          : fit.onMap == 0         ? "None made yet: add a bill for it at the " + bench.label
                          : !bench.blocker.empty() ? bench.blocker
                                                   : worker.blocker;
        }
        out.push_back(std::move(fit));
    }
    return out;
}

}  // namespace colony
