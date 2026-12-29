// God mode for testing (sneed 2026-12-14, docs/design/god-mode.md): GodModeCommand and the plans that build themselves.
#include "ColonySim/Apparel.h"
#include "ColonySim/Bills.h"
#include "ColonySim/Colonist.h"
#include "ColonySim/Combat.h"
#include "ColonySim/Commands.h"
#include "ColonySim/Construction.h"
#include "ColonySim/Crafting.h"
#include "ColonySim/Designations.h"
#include "ColonySim/Explosives.h"
#include "ColonySim/Farming.h"
#include "ColonySim/Fire.h"
#include "ColonySim/Jobs.h"
#include "ColonySim/Map.h"
#include "ColonySim/Plants.h"
#include "ColonySim/Research.h"
#include "ColonySim/Sim.h"
#include "ColonySim/StarPorts.h"
#include "ColonySim/Starship.h"
#include "ColonySim/Things.h"

#include <algorithm>
#include <charconv>
#include <cstdlib>
#include <string>
#include <utility>
#include <vector>

namespace colony {

namespace {

// The ingredient a god-made product is "made of": a common stuff where the recipe takes one, else the first it accepts.
DefId godModeIngredient(const DefDatabase& defs, const RecipeIngredient& ingredient) {
    for (const char* preferred : {"Steel", "Cloth", "WoodLog", "Leather_Plain"}) {
        const DefId id = defs.idOf("Things", preferred);
        if (id.valid() && std::find(ingredient.items.begin(), ingredient.items.end(), id) != ingredient.items.end()) {
            return id;
        }
    }
    return ingredient.items.empty() ? DefId{} : ingredient.items.front();
}

// The most cells god mode plants or ripens in one step, so a huge zone fills over a moment instead of stopping the game.
constexpr int kGodModeCropsPerStep = 1000;

constexpr int kGodModeGrenades = 10;  // as many of one kind as the belt has room for, up to this

bool godModeTreeBeside(const Plants& plants, const Map& map, const DefDatabase& defs, CellPos c) {
    for (int dy = -1; dy <= 1; ++dy) {
        for (int dx = -1; dx <= 1; ++dx) {
            const CellPos n{c.x + dx, c.y + dy, c.level};
            if ((dx != 0 || dy != 0) && map.inBounds(n) && plants.has(n) && defs.get(plants.defAt(n)).flag("plant.isTree")) {
                return true;
            }
        }
    }
    return false;
}

// Every growing zone cell (planters are zone cells too) holds its crop fully grown at once, sown or not (sneed 2026-12-25).
// Season, temperature, light, power and poor soil don't matter; tree crops keep their open sky and their gaps.
void godModeCrops(const Farming& farming, Plants& plants, const Map& map, const DefDatabase& defs, const Construction& construction,
                  const Fire& fire, Designations& designations, std::vector<Event>& events) {
    int left = kGodModeCropsPerStep;
    for (const GrowingZone& zone : farming.zones()) {
        const bool treeCrop = defs.get(zone.crop).flag("plant.isTree");
        for (const CellPos c : zone.cells) {
            const bool sown = plants.has(c) && plants.defAt(c) == zone.crop;
            if ((sown && plants.mature(c)) || fire.burning(c)) {
                continue;
            }
            if (!sown) {
                if (plants.fertility(c) <= 0.0f || plants.underUpperFloor(c) || construction.siteAt(c) != kNoEntity ||
                    (map.buildingAt(c) != kNoEntity && farming.spotFertility(static_cast<size_t>(map.index(c))) <= 0.0f)) {
                    continue;
                }
                const bool wrongTree = plants.has(c) && defs.get(plants.defAt(c)).flag("plant.isTree");
                const bool room = !treeCrop || (map.roof(c) == Roof::None && !godModeTreeBeside(plants, map, defs, c));
                if (!room && !wrongTree) {
                    continue;
                }
                if (plants.has(c)) {  // a wild plant or the crop before goes, with any order on it
                    Event removed;
                    removed.type = EventType::PlantRemoved;
                    removed.cell = c;
                    removed.def = plants.defAt(c);
                    removed.message = "replaced";
                    events.push_back(std::move(removed));
                    plants.remove(c);
                    if (const DesignationKind order = designations.at(c); order == DesignationKind::CutPlant || order == DesignationKind::HarvestPlant) {
                        designations.set(c, DesignationKind::None);
                        Event changed;
                        changed.type = EventType::DesignationsChanged;
                        events.push_back(std::move(changed));
                    }
                }
                if (room) {
                    plants.place(c, zone.crop, 1.0f);
                }
            } else {
                plants.setGrowth(c, 1.0f);
            }
            if (plants.has(c)) {
                Event grown;
                grown.type = EventType::PlantSown;  // Unreal draws the cell again
                grown.cell = c;
                grown.def = zone.crop;
                events.push_back(std::move(grown));
            }
            if (--left <= 0) {
                return;  // the rest in the next steps
            }
        }
    }
}

}  // namespace

void Sim::applyGodModeCommand(const GodModeCommand& command, uint64_t id) {
    std::string error;
    switch (command.action) {
        case GodModeAction::On: {
            if (godMode_.on) {
                commandFailed(id, "god mode is on already");
                return;
            }
            Entity pawn = command.pawn;
            if (pawn == kNoEntity || !things_->exists(pawn)) {
                for (const auto [entity, colonist] : things_->registry().view<const Colonist>().each()) {
                    if (colonist.protagonist && things_->spawned(entity)) {
                        pawn = entity;
                        break;
                    }
                }
            }
            godMode_.on = true;
            // Every project done; the colony's own research is kept to come back to.
            ResearchState& research = research_->state();
            godMode_.researchCurrent = research.current;
            godMode_.researchDone = research.done;
            godMode_.researchProgress = research.progress;
            for (const ResearchProject& project : research_->projects()) {
                research_->unlock(project.defName, error);
            }
            if (pawn != kNoEntity && things_->spawned(pawn)) {
                godModeGiveWeapons(pawn);
            }
            return;
        }
        case GodModeAction::Off: {
            if (!godMode_.on) {
                commandFailed(id, "god mode is off already");
                return;
            }
            ResearchState& research = research_->state();
            research.current = godMode_.researchCurrent;
            research.done = godMode_.researchDone;
            research.progress = godMode_.researchProgress;
            godModeTakeWeapons();
            for (OtherMap& m : otherMaps_) {
                if (!m.sim->godMode_.on) {
                    m.sim->godModeTakeWeapons();  // carried there by dev travel (DevTravel.cpp)
                }
            }
            godMode_ = GodModeState{};
            return;
        }
        case GodModeAction::Make:
            if (!godMode_.on) {
                commandFailed(id, "god mode is off");
            } else if (!godModeMake(command.building, command.recipe, error)) {
                commandFailed(id, error);
            }
            return;
        case GodModeAction::SafeOn: setDevOptions(true, dev_.peace); return;
        case GodModeAction::SafeOff: setDevOptions(false, dev_.peace); return;
        case GodModeAction::PeaceOn: setDevOptions(dev_.safe, true); return;
        case GodModeAction::PeaceOff: setDevOptions(dev_.safe, false); return;
        case GodModeAction::Travel: {
            int tile = -1;
            const char* end = command.recipe.data() + command.recipe.size();
            const auto read = std::from_chars(command.recipe.data(), end, tile);
            if (read.ec != std::errc() || read.ptr != end) {
                commandFailed(id, "no such tile");
            } else if (!devTravel(tile, error)) {
                commandFailed(id, error);
            }
            return;
        }
        case GodModeAction::Arm:
            if (!godModeArm(command.pawn, command.recipe, error)) {
                commandFailed(id, error);
            }
            return;
    }
    commandFailed(id, "no such god mode action");
}

void Sim::godModeGiveWeapons(Entity pawn) {
    entt::registry& reg = things_->registry();
    // Every weapon a person can hold (no machine-only guns), lightest first so the most fit in the bag.
    std::vector<std::pair<double, DefId>> weapons;
    for (const DefId def : defs_->idsOfKind("Things")) {
        if (handWeapon(def)) {
            weapons.emplace_back(jobs_->massFor(pawn, def), def);
        }
    }
    std::sort(weapons.begin(), weapons.end(), [](const auto& a, const auto& b) { return a.first != b.first ? a.first < b.first : a.second.value < b.second.value; });
    for (const auto& [mass, def] : weapons) {
        if (jobs_->loadMass(pawn) + mass > jobs_->carryCapacity(pawn) + 1e-9) {
            continue;  // no room for this one; a lighter one may still fit
        }
        const Entity item = things_->make(def, 1);
        if (item == kNoEntity) {
            continue;
        }
        if (reg.get<Thing>(item).category != ThingCategory::Item) {
            things_->destroy(item);
            continue;
        }
        reg.get_or_emplace<Gear>(pawn).inventory.push_back(item);
        reg.emplace_or_replace<EquippedBy>(item, EquippedBy{pawn});
        reg.emplace<GodGift>(item);
        godMode_.gifts.push_back(item);
    }
}

bool Sim::godModeArm(Entity pawn, const std::string& weapon, std::string& error) {
    entt::registry& reg = things_->registry();
    if (pawn == kNoEntity) {
        pawn = controlledPawn();
    }
    for (const auto [entity, colonist] : reg.view<const Colonist>().each()) {
        if (pawn == kNoEntity && colonist.protagonist && things_->spawned(entity)) {
            pawn = entity;
        }
    }
    const Health* health = things_->spawned(pawn) ? reg.try_get<Health>(pawn) : nullptr;
    if (health == nullptr || health->dead) {
        error = "nobody here can take it";
        return false;
    }
    const DefId def = defs_->idOf("Things", weapon);
    if (!def.valid()) {
        error = "there is no weapon '" + weapon + "'";
        return false;
    }
    if (explosives_->isThrown(def)) {
        if (explosives_->give(pawn, def, kGodModeGrenades) == 0) {
            error = "no more grenades fit on the belt";
            return false;
        }
        return true;
    }
    if (!handWeapon(def)) {
        error = defs_->get(def).label() + " can't be held by a person";
        return false;
    }
    const Entity item = things_->spawn(def, cellOf(reg.get<Position>(pawn)));
    if (item == kNoEntity) {
        error = "it couldn't be made";
        return false;
    }
    // What is in the way goes in the bag first: equipping would drop it. If this one can't be held, all is as it was.
    const Gear before = reg.get_or_emplace<Gear>(pawn);
    Gear& gear = reg.get<Gear>(pawn);
    WeaponSlot slot = WeaponSlot::Primary;
    combat_->weaponSlot(def, slot);
    const Entity held = gear.weapon;
    if (held != kNoEntity) {
        gear.inventory.push_back(held);
        gear.weapon = kNoEntity;
    }
    std::erase_if(gear.stowed, [&](Entity other) {
        WeaponSlot otherSlot = WeaponSlot::Primary;
        const bool same = combat_->weaponSlot(reg.get<Thing>(other).def, otherSlot) && otherSlot == slot;
        if (same) {
            gear.inventory.push_back(other);
        }
        return same;
    });
    if (!combat_->equip(pawn, item, &error)) {
        reg.replace<Gear>(pawn, before);
        things_->destroy(item);
        return false;
    }
    if (WeaponSwitch* change = reg.try_get<WeaponSwitch>(pawn)) {
        *change = WeaponSwitch{};
    }
    reg.emplace_or_replace<GodGift>(item);
    godMode_.gifts.push_back(item);
    if (held != kNoEntity && reg.all_of<GodGift>(held)) {
        std::erase(reg.get<Gear>(pawn).inventory, held);  // given the same way: another try, not a pile of weapons
        std::erase(godMode_.gifts, held);
        reg.remove<EquippedBy>(held);
        jobs_->forget(held);
        things_->destroy(held);
    }
    if (const DefId ammo = combat_->ammoOf(def); ammo.valid()) {
        combat_->fillAmmo(pawn);
        if (jobs_->loadMass(pawn) + jobs_->massFor(pawn, ammo) <= jobs_->carryCapacity(pawn) + 1e-9) {
            const Entity crate = things_->make(ammo, std::max(1, jobs_->stackLimit(ammo)));
            if (crate != kNoEntity) {
                reg.get<Gear>(pawn).inventory.push_back(crate);
                reg.emplace_or_replace<EquippedBy>(crate, EquippedBy{pawn});
                reg.emplace_or_replace<GodGift>(crate);
                godMode_.gifts.push_back(crate);
            }
        }
    }
    return true;
}

bool Sim::handWeapon(DefId def) const {
    const Def& d = defs_->get(def);
    return (combat_->isGun(def) || combat_->isMeleeWeapon(def)) && !d.flag("mechOnly") && d.text("category", "Item") == "Item";
}

void Sim::godModeTakeWeapons() {
    entt::registry& reg = things_->registry();
    for (const Entity item : godMode_.gifts) {
        if (!reg.valid(item) || !reg.all_of<Thing, GodGift>(item)) {
            continue;  // used up or destroyed since (its id may be another thing's now)
        }
        if (const EquippedBy* owner = reg.try_get<EquippedBy>(item)) {
            const Entity pawn = owner->pawn;
            if (Gear* gear = reg.valid(pawn) ? reg.try_get<Gear>(pawn) : nullptr) {
                if (gear->offhand == item) {
                    gear->offhand = kNoEntity;
                }
                if (WeaponSwitch* change = reg.try_get<WeaponSwitch>(pawn); change != nullptr && change->to == item) {
                    *change = WeaponSwitch{};
                }
            }
            combat_->unequip(pawn, item);  // onto the ground, out of every list it was in
            if (reg.all_of<EquippedBy>(item)) {
                continue;  // couldn't be taken off (its pawn is off the map): left alone rather than leave a hole
            }
        }
        jobs_->forget(item);
        things_->destroy(item);
    }
    godMode_.gifts.clear();
}

bool Sim::godModeMake(Entity building, const std::string& recipeName, std::string& error) {
    entt::registry& reg = things_->registry();
    if (!things_->spawned(building) || !reg.all_of<Thing>(building)) {
        error = "that building isn't there";
        return false;
    }
    BillSystem& bills = jobs_->bills();
    const Recipe* recipe = bills.recipe(defs_->idOf("Recipes", recipeName));
    if (recipe == nullptr) {
        error = "no Recipes def '" + recipeName + "'";
        return false;
    }
    if (!bills.canMake(reg.get<Thing>(building).def, *recipe)) {
        error = "that building can't make " + recipe->label;
        return false;
    }
    if (recipe->aircraft.valid() || recipe->repairAircraft > 0.0f) {
        return starPorts_->finish(building, *recipe, error);  // the machine on the star port's pad (star-port.md)
    }
    if (StarshipSystem::isShipWork(*recipe)) {
        return starship_->finish(building, *recipe, error);  // a section of the starship (starship.md)
    }
    if (recipe->products.empty()) {
        error = recipe->label + " makes nothing to put down";
        return false;
    }
    std::vector<BillUsed> used;
    for (const RecipeIngredient& ingredient : recipe->ingredients) {
        const DefId item = godModeIngredient(*defs_, ingredient);
        if (item.valid()) {
            used.push_back(BillUsed{item, std::max(1, static_cast<int>(ingredient.amount))});
        }
    }
    // Beside the bench, at its work spot first, in the nearest free cells.
    CellPos centre = cellOf(reg.get<Position>(building));
    construction_->workSpotOf(building, centre);
    std::vector<Entity> made;
    for (const RecipeProduct& product : recipe->products) {
        const int limit = std::max(1, jobs_->stackLimit(product.item));
        for (int left = product.count; left > 0;) {
            const Entity item = things_->make(product.item, std::min(left, limit));
            if (item == kNoEntity) {
                break;
            }
            left -= reg.all_of<StackCount>(item) ? reg.get<StackCount>(item).count : 1;
            crafting_->finishProduct(item, *recipe, 20, used, 0);
            made.push_back(item);
        }
    }
    size_t next = 0;
    for (int r = 0; r <= 8 && next < made.size(); ++r) {
        for (int dy = -r; dy <= r && next < made.size(); ++dy) {
            for (int dx = -r; dx <= r && next < made.size(); ++dx) {
                if (std::max(std::abs(dx), std::abs(dy)) != r) {
                    continue;
                }
                const CellPos c{centre.x + dx, centre.y + dy, centre.level};
                if (!map_.walkable(c) || !things_->itemsAt(c).empty()) {
                    continue;
                }
                const Entity there = map_.buildingAt(c);
                if (there != kNoEntity && defs_->get(reg.get<Thing>(there).def).text("passability") != "Standable") {
                    continue;
                }
                if (things_->spawnAt(made[next], c)) {
                    ++next;
                }
            }
        }
    }
    for (; next < made.size(); ++next) {
        things_->destroy(made[next]);  // no room: what didn't fit is not made
    }
    Event event;
    event.type = EventType::RecipeDone;
    event.def = recipe->def;
    event.target = building;
    event.cell = centre;
    event.amount = static_cast<float>(recipe->productCount());
    event.message = "made instantly";
    events_.push_back(std::move(event));
    return true;
}

void Sim::stepGodMode() {
    if (!godMode_.on) {
        return;
    }
    godModeCrops(*farming_, *plants_, map_, *defs_, *construction_, *fire_, *designations_, events_);
    entt::registry& reg = things_->registry();
    std::vector<Entity> sites;
    for (const auto [site, plan] : reg.view<const ConstructionSite>().each()) {
        (void)plan;
        sites.push_back(site);
    }
    std::sort(sites.begin(), sites.end());
    for (const Entity site : sites) {
        if (!reg.valid(site) || !reg.all_of<ConstructionSite, Thing>(site)) {
            continue;
        }
        ConstructionSite& plan = reg.get<ConstructionSite>(site);
        const DefId def = reg.get<Thing>(site).def;
        // Plans that still wait for something under them wait as they would for builders.
        if (construction_->waitingForSupport(site) || construction_->waitingForFloorRemoval(site)) {
            continue;
        }
        if (plan.origin.level > 0 && construction_->stackedWall(def, plan.origin) &&
            !construction_->finishedWallAt(CellPos{plan.origin.x, plan.origin.y, plan.origin.level - 1})) {
            continue;
        }
        // A wall under a door's plan comes down at once.
        if (const Entity old = construction_->replacing(site); old != kNoEntity) {
            construction_->deconstruct(old);
            continue;
        }
        // Everything it needs is there from the first step: the frame goes up by itself.
        if (plan.stage == ConstructionStage::Blueprint) {
            plan.stage = ConstructionStage::Frame;
            Event event;
            event.type = EventType::FrameStarted;
            event.thing = site;
            event.def = def;
            event.cell = plan.origin;
            events_.push_back(std::move(event));
        }
        for (MaterialCount& m : plan.materials) {
            m.have = m.needed;
        }
        // The ground under it is dug flat first, as a builder would.
        if (const CellRect rect = plan.rect(); rect.level == 0 && map_.earthUnits(rect) > 0) {
            for (int y = rect.minY; y < rect.minY + rect.sizeY; ++y) {
                for (int x = rect.minX; x < rect.minX + rect.sizeX; ++x) {
                    const CellPos c{x, y, 0};
                    if (plants_->has(c)) {
                        plants_->remove(c);
                    }
                    for (int guard = 0; guard < 64 && map_.earthUnits(c) > 0 && map_.digEarth(c) >= 0; ++guard) {
                    }
                }
            }
        }
        plan.workDone += std::max(plan.workTotal, 1.0f) / static_cast<float>(GodModeState::kBuildSteps);
        if (plan.workDone + 1e-4f < plan.workTotal) {
            continue;
        }
        // Done: nothing was really delivered, so a plan that can't stand any more gives nothing back.
        for (MaterialCount& m : plan.materials) {
            m.have = 0;
        }
        jobs_->forget(site);
        construction_->complete(site);
    }
}

}  // namespace colony
