// Changing clothes and stripping, as jobs (docs/design/apparel.md).
#include "ColonySim/Apparel.h"
#include "ColonySim/Colonist.h"
#include "ColonySim/Combat.h"
#include "ColonySim/Fighters.h"
#include "ColonySim/GearChoice.h"
#include "ColonySim/Glide.h"
#include "ColonySim/Health.h"
#include "ColonySim/Jobs.h"
#include "ColonySim/Prisoners.h"
#include "ColonySim/Raids.h"
#include "ColonySim/Repair.h"
#include "ColonySim/Things.h"
#include "ColonySim/Zones.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <vector>

namespace colony {

namespace {
// A weapon must deal this many times the damage per second of the one carried to be worth a swap (ours).
constexpr float kJobsWeaponGain = 1.05f;
// One of the player's own colonists (raiders carry a Colonist too, with their side's Faction; prisoners keep theirs).
bool jobsOwnColonist(const entt::registry& reg, Entity e) {
    const Faction* side = reg.try_get<Faction>(e);
    return reg.all_of<Colonist>(e) && (side == nullptr || side->id == kPlayerFaction) && !reg.any_of<Prisoner, Raider>(e);
}
// WearApparel's job.count: what it does with job.thing (docs/design/armour.md for the bag).
constexpr int kWearPutOn = 0;     // put it on from the ground
constexpr int kWearTakeOff = 1;   // take it off, onto the ground
constexpr int kWearStow = 2;      // take it off, into the bag (fight gear)
constexpr int kWearPickUp = 3;    // from the ground into the bag (fight gear)
// EquipWeapon's job.count for a Mineaxe: into the bag, not the hands (docs/design/work-tools.md).
constexpr int kJobsTakeTool = 4;
// EquipWeapon's job.count for ammo or grenades: into the launcher or onto the belt (docs/design/launcher-ammo.md).
constexpr int kJobsTakeAmmo = 5;
}  // namespace

// The think node: take off what the outfit doesn't allow, put fight gear in the bag, else put on the clothes that gain
// most (or pick up the fight gear that gains most).
// Once nothing is found a pawn doesn't look again for ApparelRules.checkEverySteps (it keeps looking
// while it keeps finding something, so it dresses in one go).
bool JobSystem::thinkApparel(Entity pawn, Job& out) {
    if (apparel_ == nullptr) {
        return false;
    }
    entt::registry& reg = things_.registry();
    if (!reg.all_of<PawnOutfit>(pawn)) {
        reg.emplace<PawnOutfit>(pawn, PawnOutfit{apparel_->outfitOf(pawn), 0});
    }
    PawnOutfit& own = reg.get<PawnOutfit>(pawn);
    if (now() < own.nextCheck) {
        return false;
    }
    const CellPos at = cellOf(reg.get<Position>(pawn));
    const Entity remove = apparel_->wornToRemove(pawn);
    if (remove != kNoEntity) {
        out = Job{};
        out.type = JobType::WearApparel;
        out.thing = remove;
        out.count = kWearTakeOff;
        out.cell = at;
        return true;
    }
    if (const Entity stow = apparel_->wornToBag(pawn); stow != kNoEntity) {
        out = Job{};
        out.type = JobType::WearApparel;
        out.thing = stow;
        out.count = kWearStow;
        out.cell = at;
        return true;
    }
    // The colony's own pick clothes only from stockpiles (sneed 2026-12-07); others take what lies about.
    const bool fromStockpiles = jobsOwnColonist(reg, pawn);
    const Entity best = apparel_->bestToWear(pawn, [&](Entity item) {
        const JobTarget target{item, CellPos{}};
        const CellPos cell = cellOf(reg.get<Position>(item));
        if ((fromStockpiles && !inStorage(cell)) || reservedByOther(target, pawn) || avoiding(pawn, target) ||
            !canReach(at, cell)) {
            return false;
        }
        // Fight gear goes in the bag: only as much as the pawn can carry.
        const DefId def = reg.get<Thing>(item).def;
        return !apparel_->bagged(pawn, def) || loadMass(pawn) + massFor(pawn, def) <= carryCapacity(pawn);
    });
    if (best != kNoEntity) {
        out = Job{};
        out.type = JobType::WearApparel;
        out.thing = best;
        out.count = apparel_->bagged(pawn, reg.get<Thing>(best).def) ? kWearPickUp : kWearPutOn;
        out.cell = cellOf(reg.get<Position>(best));
        return true;
    }
    if (thinkMendWorn(pawn, out)) {
        return true;
    }
    if (findAmmo(pawn, out)) {
        return true;
    }
    if (findLooseWeapon(pawn, out)) {
        return true;
    }
    if (findLooseTool(pawn, out) || findLooseGlider(pawn, out)) {
        return true;
    }
    own.nextCheck = now() + apparel_->rules().checkEverySteps;
    return false;
}

// Weapons by skill (docs/design/gear-choice.md, sneed 2026-12-07): a colonist picks up a weapon lying in a stockpile
// when it beats what it carries in that slot by damage per second (CombatSystem::weaponDps), unless a colonist with
// more skill for that slot (Shooting for guns, Melee for melee weapons) carries worse and should have it first. So
// the best weapons go to the best shots and fighters, and the weapon each one puts down (in the stockpile, where it
// picked the new one up) goes to the next. Slots the player locked, and kinds of weapon the pawn isn't allowed, are
// left alone. Rifles first, then sidearms, then melee weapons.
bool JobSystem::findLooseWeapon(Entity pawn, Job& out) {
    if (combat_ == nullptr) {
        return false;
    }
    entt::registry& reg = things_.registry();
    if (!jobsOwnColonist(reg, pawn) || health_.incapacitated(pawn) || reg.all_of<PlayerControl>(pawn)) {
        return false;  // the one the player plays picks its own weapons
    }
    const GearChoice none;
    const GearChoice* mine = reg.try_get<GearChoice>(pawn);
    const GearChoice& choice = mine != nullptr ? *mine : none;
    const auto skillFor = [&](Entity who, WeaponSlot slot) {
        return skillLevel(who, slot == WeaponSlot::Melee ? "Melee" : "Shooting");
    };
    const auto carriedDps = [&](Entity who, WeaponSlot slot) {
        const Entity held = combat_->weaponIn(who, slot);
        // An empty launcher with no ammo for it in store is worth nothing (docs/design/launcher-ammo.md).
        if (held == kNoEntity || (combat_->outOfAmmo(who, held) && !ammoStocked(combat_->ammoOf(reg.get<Thing>(held).def)))) {
            return 0.0f;
        }
        return combat_->weaponDps(held);
    };
    float have[kWeaponSlotCount];
    for (int slot = 0; slot < kWeaponSlotCount; ++slot) {
        have[slot] = carriedDps(pawn, static_cast<WeaponSlot>(slot));
    }
    // The other colonists who could want a weapon (in id order, for the same result every run).
    std::vector<Entity> others;
    for (const auto [other, colonist] : reg.view<const Colonist>().each()) {
        (void)colonist;
        if (other != pawn && jobsOwnColonist(reg, other) && !health_.incapacitated(other) && reg.all_of<Position>(other)) {
            others.push_back(other);
        }
    }
    std::sort(others.begin(), others.end());
    const CellPos at = cellOf(reg.get<Position>(pawn));
    Entity best = kNoEntity;
    int bestSlot = 0;
    float bestDps = 0.0f;
    float bestDist = 0.0f;
    for (const auto [item, thing, position] : reg.view<const Thing, const Position>().each()) {
        WeaponSlot slot = WeaponSlot::Primary;
        if (thing.category != ThingCategory::Item || reg.all_of<EquippedBy>(item) || !combat_->weaponSlot(thing.def, slot) ||
            choice.locked(slot) || !things_.spawned(item) || position.level != at.level ||
            reg.any_of<RepairMark, FitOrder>(item) ||  // marked for the bench: leave it for the crafter
            !combat_->biocodeAllows(pawn, item)) {
            continue;
        }
        const CellPos cell = cellOf(position);
        if (!inStorage(cell)) {
            continue;  // only what lies in a stockpile or on a rack (sneed 2026-12-07)
        }
        const WeaponKind kind = weaponKindOf(defs_.get(thing.def));
        if (!choice.allows(kind)) {
            continue;
        }
        if (combat_->ammoLeft(item) == 0 && !ammoStocked(combat_->ammoOf(thing.def))) {
            continue;  // an empty launcher, and nothing to fill it with
        }
        const float dps = combat_->weaponDps(item);
        const int s = static_cast<int>(slot);
        if (dps <= have[s] * kJobsWeaponGain + 1e-3f) {
            continue;
        }
        const float dx = position.x - (static_cast<float>(at.x) + 0.5f);
        const float dy = position.y - (static_cast<float>(at.y) + 0.5f);
        const float dist = dx * dx + dy * dy;
        if (best != kNoEntity && (s > bestSlot || (s == bestSlot && (dps < bestDps || (dps == bestDps && dist >= bestDist))))) {
            continue;
        }
        const JobTarget target{item, CellPos{}};
        if (reservedByOther(target, pawn) || avoiding(pawn, target)) {
            continue;
        }
        // A better hand who carries worse in this slot gets it first.
        const int skill = skillFor(pawn, slot);
        bool yield = false;
        for (const Entity other : others) {
            const GearChoice* theirs = reg.try_get<GearChoice>(other);
            if (theirs != nullptr && (theirs->locked(slot) || !theirs->allows(kind))) {
                continue;
            }
            const int otherSkill = skillFor(other, slot);
            if ((otherSkill > skill || (otherSkill == skill && other < pawn)) && dps > carriedDps(other, slot) * kJobsWeaponGain + 1e-3f) {
                yield = true;
                break;
            }
        }
        if (yield || !canReach(at, cell)) {
            continue;
        }
        best = item;
        bestSlot = s;
        bestDps = dps;
        bestDist = dist;
    }
    if (best == kNoEntity) {
        return false;
    }
    out = Job{};
    out.type = JobType::EquipWeapon;
    out.thing = best;
    out.cell = cellOf(reg.get<Position>(best));
    return true;
}

// A colonist that cuts trees or mines and has no Mineaxe takes the best one lying free on the map into its bag
// (docs/design/work-tools.md, sneed 2026-11-30): the fastest first, then the nearest. It is light (about a kilo) and
// is never a weapon, so it stays in the bag and only comes out for felling and mining. Ours.
bool JobSystem::findLooseTool(Entity pawn, Job& out) {
    entt::registry& reg = things_.registry();
    if (!reg.all_of<Colonist>(pawn) || health_.incapacitated(pawn)) {
        return false;
    }
    const WorkToolChoice have = workTool(pawn);
    if (have.kind == WorkToolKind::Mineaxe) {
        return false;
    }
    const CellPos at = cellOf(reg.get<Position>(pawn));
    Entity best = kNoEntity;
    double bestFactor = 0.0;
    float bestDist = 0.0f;
    for (const auto [item, thing, position] : reg.view<const Thing, const Position>().each()) {
        if (thing.category != ThingCategory::Item || !isMineaxe(defs_, thing.def) || reg.all_of<EquippedBy>(item) || !things_.spawned(item) ||
            position.level != at.level || reg.any_of<RepairMark, FitOrder>(item)) {
            continue;
        }
        const JobTarget target{item, CellPos{}};
        if (reservedByOther(target, pawn) || avoiding(pawn, target)) {
            continue;
        }
        const std::string material = defs_.get(thing.def).text("workTool.material");
        const double factor = workTools_.mineaxeFactor * workTools_.materialFactor(material);
        const float dx = position.x - (static_cast<float>(at.x) + 0.5f);
        const float dy = position.y - (static_cast<float>(at.y) + 0.5f);
        const float dist = dx * dx + dy * dy;
        if (best != kNoEntity && (factor < bestFactor || (factor == bestFactor && dist >= bestDist))) {
            continue;
        }
        if (loadMass(pawn) + massFor(pawn, thing.def) > carryCapacity(pawn) || !canReach(at, cellOf(position))) {
            continue;
        }
        best = item;
        bestFactor = factor;
        bestDist = dist;
    }
    if (best == kNoEntity) {
        return false;
    }
    out = Job{};
    out.type = JobType::EquipWeapon;
    out.thing = best;
    out.count = kJobsTakeTool;
    out.cell = cellOf(reg.get<Position>(best));
    return true;
}

bool JobSystem::ammoStocked(DefId ammo) const {
    for (const auto [item, thing, position] : things_.registry().view<const Thing, const Position>().each()) {
        if (thing.def == ammo && things_.spawned(item) && inStorage(cellOf(position))) {
            return true;
        }
    }
    return false;
}

// What has been fired or thrown is filled up again from the stockpile, the nearest crate first (docs/design/launcher-ammo.md).
bool JobSystem::findAmmo(Entity pawn, Job& out) {
    entt::registry& reg = things_.registry();
    if (combat_ == nullptr || !ammoWanted_ || !jobsOwnColonist(reg, pawn) || reg.all_of<PlayerControl>(pawn) || health_.incapacitated(pawn)) {
        return false;
    }
    const std::vector<DefId> wanted = ammoWanted_(pawn);
    if (wanted.empty()) {
        return false;
    }
    const CellPos at = cellOf(reg.get<Position>(pawn));
    Entity best = kNoEntity;
    float bestDist = 0.0f;
    for (const auto [item, thing, position] : reg.view<const Thing, const Position>().each()) {
        if (thing.category != ThingCategory::Item || std::find(wanted.begin(), wanted.end(), thing.def) == wanted.end() ||
            position.level != at.level || reg.all_of<EquippedBy>(item) || !things_.spawned(item)) {
            continue;
        }
        const CellPos cell = cellOf(position);
        const JobTarget target{item, CellPos{}};
        const float dx = static_cast<float>(cell.x - at.x);
        const float dy = static_cast<float>(cell.y - at.y);
        const float dist = dx * dx + dy * dy;
        if ((best != kNoEntity && dist >= bestDist) || !inStorage(cell) || reservedByOther(target, pawn) || avoiding(pawn, target) || !canReach(at, cell)) {
            continue;
        }
        best = item;
        bestDist = dist;
    }
    if (best == kNoEntity) {
        return false;
    }
    out = Job{};
    out.type = JobType::EquipWeapon;
    out.thing = best;
    out.count = kJobsTakeAmmo;
    out.cell = cellOf(reg.get<Position>(best));
    return true;
}

// Everyone of the colony carries a glider when there is one to spare in a stockpile (gliders.md): the furthest-gliding first. One
// who has one already takes another only when that goes twice as far.
bool JobSystem::findLooseGlider(Entity pawn, Job& out) {
    entt::registry& reg = things_.registry();
    if (glide_ == nullptr || !jobsOwnColonist(reg, pawn) || health_.incapacitated(pawn) || (combat_ != nullptr && combat_->winged(pawn))) {
        return false;
    }
    const float mine = glide_->ratioOf(glide_->gliderOf(pawn));
    const CellPos at = cellOf(reg.get<Position>(pawn));
    Entity best = kNoEntity;
    float bestRatio = std::max(0.99f, 2.0f * mine);
    float bestDist = 0.0f;
    for (const auto [item, thing, position] : reg.view<const Thing, const Position>().each()) {
        if (thing.category != ThingCategory::Item || !glide_->isGlider(thing.def) || reg.all_of<EquippedBy>(item) || !things_.spawned(item) ||
            glide_->tornOf(item) > 0.5f) {
            continue;
        }
        const CellPos cell = cellOf(position);
        const JobTarget target{item, CellPos{}};
        const float ratio = glide_->ratioOf(item);
        const float dx = static_cast<float>(cell.x - at.x);
        const float dy = static_cast<float>(cell.y - at.y);
        const float dist = dx * dx + dy * dy;
        if (ratio < bestRatio || (best != kNoEntity && ratio == bestRatio && dist >= bestDist) || !inStorage(cell) || reservedByOther(target, pawn) ||
            avoiding(pawn, target) || loadMass(pawn) + massFor(pawn, thing.def) > carryCapacity(pawn) || !canReach(at, cell)) {
            continue;
        }
        best = item;
        bestRatio = ratio;
        bestDist = dist;
    }
    if (best == kNoEntity) {
        return false;
    }
    out = Job{};
    out.type = JobType::EquipWeapon;
    out.thing = best;
    out.count = kJobsTakeTool;
    out.cell = cellOf(reg.get<Position>(best));
    return true;
}

bool JobSystem::failCheckApparel(Entity pawn, Job& job, std::string& why) {
    const entt::registry& reg = things_.registry();
    if (apparel_ == nullptr) {
        why = "there is no clothing system";
        return false;
    }
    if (job.type == JobType::EquipWeapon) {
        if (!things_.spawned(job.thing) || reg.all_of<EquippedBy>(job.thing)) {
            why = "the weapon is gone";
            return false;
        }
        if (job.count == kJobsTakeAmmo && (!ammoRoom_ || ammoRoom_(pawn, reg.get<Thing>(job.thing).def) <= 0)) {
            why = "there is no room for more ammo";
            return false;
        }
        if (!combat_->biocodeAllows(pawn, job.thing)) {
            why = "the weapon is locked to its owner";
            return false;
        }
        return true;
    }
    if (job.type == JobType::WearApparel) {
        if (job.count == kWearTakeOff || job.count == kWearStow) {
            const std::vector<Entity>& worn = apparel_->worn(pawn);
            if (std::find(worn.begin(), worn.end(), job.thing) == worn.end()) {
                why = "it isn't wearing that any more";
                return false;
            }
        } else if (!things_.spawned(job.thing)) {
            why = "the clothes are gone";
            return false;
        }
        return true;
    }
    // StripPawn
    if (!reg.valid(job.thing) || !reg.all_of<Position>(job.thing) || !apparel_->stripMarked(job.thing)) {
        why = "the strip order is gone";
        return false;
    }
    if (!health_.incapacitated(job.thing) || !apparel_->hasGear(job.thing)) {
        why = "there is nothing to take any more";
        return false;
    }
    return true;
}

JobSystem::StepResult JobSystem::apparelGoto(Entity pawn, Job& job, std::string& why) {
    if (job.type == JobType::WearApparel && (job.count == kWearTakeOff || job.count == kWearStow)) {
        return StepResult::Next;  // a worn piece comes off where the pawn stands
    }
    return walkTo(pawn, job, cellOf(things_.registry().get<Position>(job.thing)), why);
}

JobSystem::StepResult JobSystem::apparelWork(Entity pawn, Job& job, std::string& why) {
    entt::registry& reg = things_.registry();
    const bool fromGround = job.type != JobType::WearApparel || job.count == kWearPutOn || job.count == kWearPickUp;
    if (fromGround && cellOf(reg.get<Position>(pawn)) != cellOf(reg.get<Position>(job.thing))) {
        why = "the pawn isn't where the clothes lie";
        return StepResult::Failed;
    }
    // Clothing goes on at once, armour takes 4 seconds a piece and a hit stops it (docs/design/armour.md).
    const int steps = job.type != JobType::WearApparel ? apparel_->rules().wearSteps
                      : job.count == kWearPickUp     ? apparel_->rules().clothingWearSteps
                                                     : apparel_->wearStepsFor(job.thing);
    if (job.type == JobType::WearApparel && job.count == kWearPutOn && steps > apparel_->rules().clothingWearSteps) {
        const Health* health = reg.try_get<Health>(pawn);
        const int64_t injuries = health != nullptr ? static_cast<int64_t>(health->injuries.size()) : 0;
        if (job.until == 0) {
            job.until = injuries + 1;  // the injuries it had when it started, plus one
        } else if (injuries > job.until - 1) {
            why = "hit while putting on armour";
            return StepResult::Failed;
        }
    }
    job.progress += 1.0f;
    if (job.progress < static_cast<float>(steps)) {
        return StepResult::Running;
    }
    std::string error;
    if (job.type == JobType::EquipWeapon && job.count == kJobsTakeTool) {
        // A Mineaxe goes in the bag (docs/design/work-tools.md).
        if (loadMass(pawn) + massFor(pawn, reg.get<Thing>(job.thing).def) > carryCapacity(pawn)) {
            why = "it can't carry the tool";
            return StepResult::Failed;
        }
        forget(job.thing);
        const CellPos was = cellOf(reg.get<Position>(job.thing));
        things_.despawn(job.thing);
        std::vector<Entity>& bag = reg.get_or_emplace<Gear>(pawn).inventory;
        if (glide_ != nullptr && glide_->isGlider(reg.get<Thing>(job.thing).def)) {
            // The one it had stays here for somebody else.
            for (size_t i = 0; i < bag.size();) {
                const Entity old = bag[i];
                const GliderSpec* spec = reg.valid(old) ? glide_->spec(reg.get<Thing>(old).def) : nullptr;
                if (spec == nullptr || spec->canopy) {
                    ++i;
                    continue;
                }
                bag.erase(bag.begin() + static_cast<std::ptrdiff_t>(i));
                reg.remove<EquippedBy>(old);
                things_.spawnAt(old, was);
            }
        }
        bag.push_back(job.thing);
        reg.emplace_or_replace<EquippedBy>(job.thing, EquippedBy{pawn});
        return StepResult::Next;
    }
    if (job.type == JobType::EquipWeapon && job.count == kJobsTakeAmmo) {
        if (!takeAmmo_ || !takeAmmo_(pawn, job.thing, error)) {
            why = error;
            return StepResult::Failed;
        }
        return StepResult::Next;
    }
    if (job.type == JobType::EquipWeapon) {
        WeaponSlot slot = WeaponSlot::Primary;
        const bool primary = combat_->weaponSlot(reg.get<Thing>(job.thing).def, slot) && slot == WeaponSlot::Primary;
        if (!combat_->carryWeapon(pawn, job.thing, &error)) {
            why = error;
            return StepResult::Failed;
        }
        // The rifle in the hands, the sidearm on the belt, whichever came first.
        if (primary && combat_->weaponIn(pawn, WeaponSlot::Primary) == job.thing && reg.get<Gear>(pawn).weapon != job.thing) {
            combat_->switchWeapon(pawn, WeaponSlot::Primary);
        }
        return StepResult::Next;
    }
    const bool ok = job.count == kWearTakeOff ? apparel_->takeOff(pawn, job.thing, error)
                    : job.count == kWearStow  ? apparel_->stow(pawn, job.thing, error)
                    : job.count == kWearPickUp ? apparel_->pickUp(pawn, job.thing, error)
                                               : apparel_->putOn(pawn, job.thing, error);
    if (!ok) {
        why = error;
        return StepResult::Failed;
    }
    if (job.forced && job.count == kWearPutOn) {
        reg.emplace_or_replace<ForcedWear>(job.thing);  // the player's pick: the outfit leaves it on
    }
    return StepResult::Next;
}

bool JobSystem::orderWear(Entity pawn, CellPos cell, const std::string& task, std::string& error) {
    entt::registry& reg = things_.registry();
    if (apparel_ == nullptr || !reg.valid(pawn) || !reg.all_of<Worker, Position, Mover>(pawn)) {
        error = "that isn't a pawn who can dress";
        return false;
    }
    if (health_.incapacitated(pawn)) {
        error = "the pawn can't do that now (downed or dead)";
        return false;
    }
    if (reg.all_of<PlayerControl>(pawn)) {
        error = "the player is controlling that pawn";
        return false;
    }
    const std::string prefix = std::string(kWearTask) + " ";
    const std::string wanted = task.size() > prefix.size() ? task.substr(prefix.size()) : std::string();
    Entity item = kNoEntity;
    std::string why;
    for (const Entity there : things_.itemsAt(cell)) {
        const Thing* thing = reg.try_get<Thing>(there);
        if (thing != nullptr && apparel_->stats().isApparel(thing->def) && (wanted.empty() || defs_.get(thing->def).defName() == wanted)) {
            if (apparel_->wearableBy(pawn, there, &why)) {
                item = there;
                break;
            }
        }
    }
    if (item == kNoEntity) {
        error = why.empty() ? "there is nothing to wear there" : why;
        return false;
    }
    if (const Entity other = reservedBy(JobTarget{item, CellPos{}}); other != kNoEntity && other != pawn) {
        error = "another pawn is already using it";
        return false;
    }
    if (!canReach(cellOf(reg.get<Position>(pawn)), cell)) {
        error = "the pawn can't reach it";
        return false;
    }
    if (reg.get<Worker>(pawn).job.type != JobType::None) {
        endJob(pawn, JobEnd::Interrupted, "ordered to wear something");
    }
    Job job;
    job.type = JobType::WearApparel;
    job.thing = item;
    job.count = kWearPutOn;
    job.cell = cell;
    job.forced = true;
    startJob(pawn, std::move(job));
    return true;
}

bool JobSystem::orderLoad(Entity pawn, CellPos cell, const std::string& task, std::string& error) {
    entt::registry& reg = things_.registry();
    if (!ammoRoom_ || !reg.valid(pawn) || !reg.all_of<Worker, Position, Mover>(pawn)) {
        error = "that isn't a pawn who can do that";
        return false;
    }
    if (health_.incapacitated(pawn)) {
        error = "the pawn can't do that now (downed or dead)";
        return false;
    }
    if (reg.all_of<PlayerControl>(pawn)) {
        error = "the player is controlling that pawn";
        return false;
    }
    const std::string prefix = std::string(kLoadTask) + " ";
    const std::string wanted = task.size() > prefix.size() ? task.substr(prefix.size()) : std::string();
    Entity item = kNoEntity;
    for (const Entity there : things_.itemsAt(cell)) {
        const Thing* thing = reg.try_get<Thing>(there);
        if (thing != nullptr && ammoRoom_(pawn, thing->def) > 0 && (wanted.empty() || defs_.get(thing->def).defName() == wanted)) {
            item = there;
            break;
        }
    }
    if (item == kNoEntity) {
        error = "there is nothing it can load there";
        return false;
    }
    if (const Entity other = reservedBy(JobTarget{item, CellPos{}}); other != kNoEntity && other != pawn) {
        error = "another pawn is already using it";
        return false;
    }
    if (!canReach(cellOf(reg.get<Position>(pawn)), cell)) {
        error = "the pawn can't reach it";
        return false;
    }
    if (reg.get<Worker>(pawn).job.type != JobType::None) {
        endJob(pawn, JobEnd::Interrupted, "ordered to load up");
    }
    Job job;
    job.type = JobType::EquipWeapon;
    job.thing = item;
    job.count = kJobsTakeAmmo;
    job.cell = cell;
    job.forced = true;
    startJob(pawn, std::move(job));
    return true;
}

JobSystem::StepResult JobSystem::stripWork(Entity pawn, Job& job, std::string& why) {
    entt::registry& reg = things_.registry();
    const Position& at = reg.get<Position>(pawn);
    const Position& there = reg.get<Position>(job.thing);
    const float dx = at.x - there.x;
    const float dy = at.y - there.y;
    if (dx * dx + dy * dy > 4.0f) {
        why = "the pawn isn't beside the one it strips";
        return StepResult::Failed;
    }
    const Gear* gear = reg.try_get<Gear>(job.thing);
    const size_t pieces = gear == nullptr ? 0 : gear->apparel.size() + gear->stowed.size() + gear->inventory.size() + (gear->weapon != kNoEntity ? 1 : 0);
    job.progress += 1.0f;
    if (job.progress < static_cast<float>(pieces) * static_cast<float>(apparel_->rules().stripStepsPerPiece)) {
        return StepResult::Running;
    }
    apparel_->strip(job.thing);
    // A dead body gives up its artificial limbs too, broken or not (artificial-limbs.md).
    if (const Health* health = reg.try_get<Health>(job.thing); health != nullptr && health->dead) {
        for (const TakenPart& taken : health_.takeArtificialParts(job.thing)) {
            const Entity item = things_.spawn(taken.item, cellOf(there));
            if (HitPoints* hp = item != kNoEntity ? reg.try_get<HitPoints>(item) : nullptr) {
                hp->current = std::max(1, static_cast<int>(std::lround(static_cast<float>(hp->max) * taken.hpShare)));
            }
        }
    }
    std::string error;
    apparel_->markStrip(job.thing, false, error);
    return StepResult::Next;
}

}  // namespace colony
