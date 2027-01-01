#include "ColonySim/Fighters.h"

#include "ColonySim/Facilities.h"
#include "ColonySim/Magnet.h"
#include "ColonySim/MechClusters.h"
#include "ColonySim/Outland.h"

#include "ColonySim/Animals.h"
#include "ColonySim/Apparel.h"
#include "ColonySim/BodyMotion.h"
#include "ColonySim/Clock.h"
#include "ColonySim/Combat.h"
#include "ColonySim/Construction.h"
#include "ColonySim/Defense.h"
#include "ColonySim/Defs.h"
#include "ColonySim/Dread.h"
#include "ColonySim/Explosives.h"
#include "ColonySim/Fire.h"
#include "ColonySim/Genes.h"
#include "ColonySim/Hash.h"
#include "ColonySim/Health.h"
#include "ColonySim/Hunter.h"
#include "ColonySim/Patch.h"
#include "ColonySim/PlayerParty.h"
#include "ColonySim/Random.h"
#include "ColonySim/Traits.h"
#include "ColonySim/Jobs.h"
#include "ColonySim/Lights.h"
#include "ColonySim/InsectLair.h"
#include "ColonySim/Flight.h"
#include "ColonySim/Glide.h"
#include "ColonySim/Map.h"
#include "ColonySim/Prisoners.h"
#include "ColonySim/Trade.h"
#include "ColonySim/MechMoves.h"
#include "ColonySim/Melee.h"
#include "ColonySim/MentalBreaks.h"
#include "ColonySim/Movement.h"
#include "ColonySim/Raids.h"
#include "ColonySim/Regions.h"
#include "ColonySim/Resonance.h"
#include "ColonySim/Riding.h"
#include "ColonySim/Things.h"
#include "ColonySim/Thrown.h"
#include "ColonySim/Weather.h"

#include <algorithm>
#include <cmath>
#include <initializer_list>
#include <utility>

namespace colony {

namespace {

// Names are prefixed because Unreal's unity builds merge .cpp files together.

constexpr int kFightMaxRepaths = 3;
constexpr float kFightRunDownRange = 15.0f;   // metres: a target running off this near is run straight at (ours, sneed 2026-12-02)
constexpr float kFightRunDownLeadSteps = 15.0f;  // steps of the target's pace led (half a second, ours)
constexpr uint16_t kFightHeldKeep = 5;  // steps held up on the way after which a walking fighter keeps its spot
constexpr size_t kFightEffortPool = 3;
// Blind fire into smoke (ours, sneed 2026-12-10): off by up to 0.8 m from where the target was last seen, 2 cm more for
// each step since (it may have moved), at most 3 m.
constexpr float kFightBlindMissM = 0.8f;
constexpr float kFightBlindDriftM = 0.02f;
constexpr float kFightBlindMaxM = 3.0f;
constexpr int kFightShotSearch = 16;    // more spots looked at for a shot when none of the best few has one (ours)
constexpr int kFightShotSearchGap = 2;  // cells: a spot this near one without a shot is skipped in that search (ours)  // times `refine` spots get their walk worked out by terrain and health
// Weights of the nearest threats a spot is scored against: the nearest counts most.
constexpr float kFightThreatWeights[] = {1.0f, 0.7f, 0.5f, 0.35f, 0.25f, 0.2f, 0.15f, 0.1f};
constexpr int kFightMaxThreats = static_cast<int>(sizeof kFightThreatWeights / sizeof kFightThreatWeights[0]);
constexpr float kFightShotClearance = 0.3f;  // metres below the chest the shot's line must still clear the ground (our number)
constexpr float kFightAimTopMargin = 0.15f;  // as Combat.cpp's kCombatAimTopMargin: the highest aim over a crest
constexpr float kFightFriendSpread = 0.3f;   // metres to either side of the target's chest a shot may stray and still miss a friend (ours)
constexpr float kFightFriendBody = 0.3f;      // metres: a friend's body about its centre, as a column, for the shot's line (ours)
constexpr float kFightFriendLurch = 0.4f;  // metres more round a friend a clip is moving (ours)
constexpr float kFightFriendMaxStray = 2.0f;  // metres: the most a shot's stray at the target is allowed for (ours)
constexpr float kFightFriendCorridor = 0.9f; // a friend this near the shot's line on the ground gets the exact check (ours)
constexpr float kFightFallBackCap = 40.0f;  // metres from the nearest enemy beyond which falling back gains nothing

// Another pawn's live centre within `bound` of `at` on the ground (a cheap cull before MeleeSystem::inReach).
bool fightWithin(const entt::registry& reg, const Position* at, Entity other, float bound) {
    const Position* o = reg.try_get<Position>(other);
    if (o == nullptr) {
        return true;  // let inReach decide
    }
    const float dx = o->x - at->x;
    const float dy = o->y - at->y;
    return dx * dx + dy * dy <= bound * bound;
}

bool fightRelentless(const Things& things, Entity pawn) {
    const entt::registry& reg = things.registry();
    const Thing* thing = reg.try_get<Thing>(pawn);
    return thing != nullptr && thing->def.valid() && !reg.all_of<Colonist>(pawn) && things.defs().get(thing->def).flag("race.tireless");
}

float fightDist(float ax, float ay, float bx, float by) {
    const float dx = ax - bx;
    const float dy = ay - by;
    return std::sqrt(dx * dx + dy * dy);
}

// Steps to wait before a new fighter's first plan, so a group drafted at once doesn't plan in the
// same step: spread over the plan interval by pawn id.
int64_t fightStagger(Entity pawn, int planEvery) {
    return static_cast<int64_t>(entt::to_integral(pawn) % static_cast<uint32_t>(planEvery));
}

float fightCentre(int v) {
    return static_cast<float>(v) + 0.5f;
}

bool fightAdjacent(CellPos a, CellPos b) {
    return a.level == b.level && a != b && std::abs(a.x - b.x) <= 1 && std::abs(a.y - b.y) <= 1;
}

// Better candidates first; ties to the lower cell (y, then x) so the order never depends on floats alone.
bool fightBetter(const auto& a, const auto& b) {
    if (a.score != b.score) return a.score > b.score;
    if (a.cell.y != b.cell.y) return a.cell.y < b.cell.y;
    return a.cell.x < b.cell.x;
}

void fightReadRules(const DefDatabase& defs, FighterRules& r) {
    const Def* def = defs.find("Rules", "FighterRules");
    if (def == nullptr) {
        return;
    }
    const auto num = [&](const char* key, float& out) { out = static_cast<float>(def->number(key, out)); };
    const auto whole = [&](const char* key, int& out) { out = static_cast<int>(def->integer(key, out)); };
    whole("planEvery", r.planEvery);
    whole("plansAtOnce", r.plansAtOnce);
    num("searchRadius", r.searchRadius);
    num("draftLeash", r.draftLeash);
    num("holdRadius", r.holdRadius);
    num("machineLeash", r.machineLeash);
    num("sightRange", r.sightRange);
    whole("memorySeconds", r.memorySeconds);
    whole("threats", r.threats);
    whole("refine", r.refine);
    num("coverWeight", r.coverWeight);
    num("exposedWeight", r.exposedWeight);
    num("noShotWeight", r.noShotWeight);
    num("travelWeight", r.travelWeight);
    num("rangeWeight", r.rangeWeight);
    num("tooClose", r.tooClose);
    num("crowdRadius", r.crowdRadius);
    num("crowdWeight", r.crowdWeight);
    num("stayBonus", r.stayBonus);
    num("advanceWeight", r.advanceWeight);
    num("fallBackWeight", r.fallBackWeight);
    num("standPenalty", r.standPenalty);
    num("stepOutPenalty", r.stepOutPenalty);
    num("outnumberedRatio", r.outnumberedRatio);
    num("countRadius", r.countRadius);
    num("hurtPain", r.hurtPain);
    num("hurtBloodLoss", r.hurtBloodLoss);
    num("hurtMoving", r.hurtMoving);
    whole("stepBackBelow", r.stepBackBelow);
    num("reloadBelow", r.reloadBelow);
    num("reloadDry", r.reloadDry);
    num("reloadCoverRadius", r.reloadCoverRadius);
    num("dodgeRadius", r.dodgeRadius);
    num("dodgeClearance", r.dodgeClearance);
    whole("dodgeHoldSteps", r.dodgeHoldSteps);
    num("diveMargin", r.diveMargin);
    num("diveSafe", r.diveSafe);
    whole("throwEvery", r.throwEvery);
    whole("throwMinEnemies", r.throwMinEnemies);
    whole("throwMemory", r.throwMemory);
    num("throwSelfMargin", r.throwSelfMargin);
    num("throwFriendMargin", r.throwFriendMargin);
    num("switchMeleeRange", r.switchMeleeRange);
    num("switchSidearmRange", r.switchSidearmRange);
    num("switchMargin", r.switchMargin);
    num("minWalkShare", r.minWalkShare);
    num("rangeMargin", r.rangeMargin);
    num("walkStayBonus", r.walkStayBonus);
    num("focusMetres", r.focusMetres);
    num("meleeThreatMetres", r.meleeThreatMetres);
    num("rescueMetres", r.rescueMetres);
    num("backpedalRange", r.backpedalRange);
    num("backpedalMetres", r.backpedalMetres);
    whole("backpedalSteps", r.backpedalSteps);
    r.backpedalSteps = std::max(1, r.backpedalSteps);
    num("ambushRange", r.ambushRange);
    num("helpRange", r.helpRange);
    num("fleeResponseSeconds", r.fleeResponseSeconds);
    num("fleeSightRange", r.fleeSightRange);
    num("sprintSpeedFactor", r.sprintSpeedFactor);
    num("sprintChargeMin", r.sprintChargeMin);
    num("sprintChargeMax", r.sprintChargeMax);
    num("helpReach", r.helpReach);
    // Team play (docs/design/team-play.md).
    r.teamPlay = def->flag("teamPlay", r.teamPlay);
    num("allyRadius", r.allyRadius);
    num("aggressionColonists", r.aggressionColonists);
    num("aggressionRaiders", r.aggressionRaiders);
    num("aggressionVariety", r.aggressionVariety);
    num("aggressionPerSkill", r.aggressionPerSkill);
    if (def->has("aggressionTraits")) {
        r.aggressionTraits.clear();
        for (const std::string& trait : def->keys("aggressionTraits")) {
            const std::string path = "aggressionTraits." + trait;
            r.aggressionTraits.emplace_back(trait, static_cast<float>(def->number(path.c_str(), 0.0)));
        }
    }
    whole("roleHoldSteps", r.roleHoldSteps);
    num("suppressStayBonus", r.suppressStayBonus);
    num("suppressNoShot", r.suppressNoShot);
    whole("maxFlankers", r.maxFlankers);
    num("flankWeight", r.flankWeight);
    num("flankTravel", r.flankTravel);
    num("flankDegrees", r.flankDegrees);
    num("flankOtherSide", r.flankOtherSide);
    num("flankExposeWeight", r.flankExposeWeight);
    num("pushWeight", r.pushWeight);
    num("pushExposed", r.pushExposed);
    num("pushTooClose", r.pushTooClose);
    whole("pushCooldownSteps", r.pushCooldownSteps);
    num("suppressRadius", r.suppressRadius);
    whole("suppressSteps", r.suppressSteps);
    num("suppressedCover", r.suppressedCover);
    whole("allyDownSteps", r.allyDownSteps);
    whole("calloutEvery", r.calloutEvery);
    num("calloutHearing", r.calloutHearing);
    num("surroundMin", r.surroundMin);
    num("pushCrowdRadius", r.pushCrowdRadius);
    whole("pushCrowd", r.pushCrowd);
    num("flushCover", r.flushCover);
    whole("flushAfterSteps", r.flushAfterSteps);
    r.colonistsHoldForFriends = def->flag("profiles.colonists.holdsForFriends", r.colonistsHoldForFriends);
    r.raidersHoldForFriends = def->flag("profiles.raiders.holdsForFriends", r.raidersHoldForFriends);
    r.throwEvery = std::max(1, r.throwEvery);
    r.planEvery = std::max(1, r.planEvery);
    r.plansAtOnce = std::max(1, r.plansAtOnce);
    r.threats = std::clamp(r.threats, 1, kFightMaxThreats);
    r.refine = std::max(1, r.refine);
}

}  // namespace

FighterSystem::FighterSystem(Things& things, Map& map, CombatSystem& combat, HealthSystem& health, JobSystem& jobs,
                             Pathfinder& pathfinder, const DefDatabase& defs, const GameTime& time)
    : things_(things),
      map_(map),
      combat_(combat),
      health_(health),
      jobs_(jobs),
      pathfinder_(pathfinder),
      defs_(defs),
      time_(time) {
    fightReadRules(defs_, rules_);
    stealth_ = stealthReadRules(defs_);
    noise_.assign(defs_.size(), 0.0f);
    for (const DefId id : defs_.idsOfKind("Things")) {
        noise_[id.value] = static_cast<float>(defs_.get(id).number("noiseRadius", 0.0));  // a quiet or loud weapon (stealth.md)
    }
    range_.assign(defs_.size(), 0.0f);
    for (const DefId id : defs_.idsOfKind("Things")) {
        const Def& def = defs_.get(id);
        if (def.has("verbs.0.defaultProjectile")) {
            range_[id.value] = static_cast<float>(def.number("verbs.0.range", 0.0));
        }
    }
}

FighterSystem::~FighterSystem() = default;

int64_t FighterSystem::now() const {
    return time_.steps;  // real time: aiming, dodging and planning keep their pace whatever the day length
}

FactionId FighterSystem::factionOf(Entity pawn) const {
    const entt::registry& reg = things_.registry();
    const Faction* f = reg.valid(pawn) ? reg.try_get<Faction>(pawn) : nullptr;
    if (f == nullptr && reg.valid(pawn)) {
        if (const Rigged* rig = reg.try_get<Rigged>(pawn)) {
            return rig->side;  // a turret or trap of some other side (Defense.h)
        }
    }
    return f != nullptr ? f->id : kPlayerFaction;
}

void FighterSystem::setAllies(std::vector<FactionId> allies) {
    std::sort(allies.begin(), allies.end());
    allies.erase(std::unique(allies.begin(), allies.end()), allies.end());
    allies.erase(std::remove(allies.begin(), allies.end(), kPlayerFaction), allies.end());
    allies_ = std::move(allies);
}

bool FighterSystem::alliedWithPlayer(FactionId faction) const {
    return faction == kPlayerFaction || std::binary_search(allies_.begin(), allies_.end(), faction);
}

FactionId FighterSystem::sideOf(Entity pawn) const {
    const FactionId faction = factionOf(pawn);
    return alliedWithPlayer(faction) ? kPlayerFaction : faction;
}

float FighterSystem::weaponRange(Entity pawn) const {
    const entt::registry& reg = things_.registry();
    const Gear* gear = reg.try_get<Gear>(pawn);
    if (gear == nullptr || gear->weapon == kNoEntity || !reg.valid(gear->weapon)) {
        return 0.0f;
    }
    if (combat_.outOfAmmo(pawn, gear->weapon)) {
        return 0.0f;  // a launcher with nothing left to fire (docs/design/launcher-ammo.md): it fights as if unarmed
    }
    const DefId def = reg.get<Thing>(gear->weapon).def;
    const WeaponMods* mods = reg.try_get<WeaponMods>(gear->weapon);  // upgrade parts (P4)
    return def.value < range_.size() ? range_[def.value] * (mods != nullptr ? mods->range : 1.0f) : 0.0f;
}

void FighterSystem::hurt(Entity victim, Entity attacker) {
    entt::registry& reg = things_.registry();
    Fighter* f = reg.valid(victim) ? reg.try_get<Fighter>(victim) : nullptr;
    if (f == nullptr || reg.all_of<PlayerControl>(victim) || !reg.valid(attacker) || sideOf(attacker) == sideOf(victim) ||
        now() < f->cowerUntil) {
        return;
    }
    // The Flee and FleeOnSight responses (docs/design/focus.md): attacked, it runs for fleeResponseSeconds and doesn't fight.
    if (melee_ != nullptr && fleeResponse(melee_->responseOf(victim))) {
        f->cowerUntil = now() + static_cast<int64_t>(std::lround(rules_.fleeResponseSeconds * 30.0f));
        f->nextPlan = now();
        return;
    }
    const TraitStats& traits = TraitBook(reg, defs_).of(victim);
    if (traits.fleeHurtMax <= 0.0f) {
        return;
    }
    // 12 to 20 real seconds, picked from the pawn, the attacker and the step (deterministic).
    const uint64_t roll = splitMix64((static_cast<uint64_t>(entt::to_integral(victim)) << 32) ^
                                     static_cast<uint64_t>(entt::to_integral(attacker)) ^ static_cast<uint64_t>(now()) ^ 0x57494D50ULL);
    const float t = static_cast<float>(roll >> 40) / static_cast<float>(1ULL << 24);
    const float seconds = traits.fleeHurtMin + (traits.fleeHurtMax - traits.fleeHurtMin) * t;
    f->cowerUntil = now() + static_cast<int64_t>(std::lround(seconds * 30.0f));
    f->nextPlan = now();  // re-plan at once: off to cover
}

bool FighterSystem::bleedingLow(Entity pawn) const {
    // Body zones (docs/design/body-health.md): bleeding under 1500 blood, it falls back to cover to patch.
    const Health* h = things_.registry().try_get<Health>(pawn);
    return h != nullptr && !h->zones.empty() && health_.blood(pawn) < health_.coverBlood() &&
           std::any_of(h->zoneBleeds.begin(), h->zoneBleeds.end(), [](uint8_t b) { return b > 0; });
}

bool FighterSystem::badlyHurt(Entity pawn) const {
    const Health* h = things_.registry().try_get<Health>(pawn);
    if (h == nullptr) {
        return false;
    }
    if (bleedingLow(pawn)) {
        return true;
    }
    return h->pain >= rules_.hurtPain || h->bloodLoss >= rules_.hurtBloodLoss || h->movingFactor <= rules_.hurtMoving;
}

const FighterSystem::PawnInfo* FighterSystem::info(Entity pawn) const {
    const size_t index = static_cast<size_t>(entt::to_entity(pawn));
    if (index >= slotOf_.size() || slotOf_[index] < 0) {
        return nullptr;
    }
    const PawnInfo& p = pawns_[static_cast<size_t>(slotOf_[index])];
    return p.pawn == pawn ? &p : nullptr;  // (another pawn may have had this index before)
}

void FighterSystem::clearPawns() {
    for (const PawnInfo& p : pawns_) {
        slotOf_[static_cast<size_t>(entt::to_entity(p.pawn))] = -1;
    }
    pawns_.clear();
}

void FighterSystem::indexPawns() {
    for (size_t i = 0; i < pawns_.size(); ++i) {
        const size_t index = static_cast<size_t>(entt::to_entity(pawns_[i].pawn));
        if (index >= slotOf_.size()) {
            slotOf_.resize(index + 1, -1);
        }
        slotOf_[index] = static_cast<int32_t>(i);
    }
}

// ---- Commands -------------------------------------------------------------------------------

bool FighterSystem::draft(Entity pawn, bool drafted, std::string& error) {
    entt::registry& reg = things_.registry();
    if (!things_.spawned(pawn) || !reg.all_of<Thing, Mover, Posture>(pawn)) {
        error = "that isn't a pawn on the map";
        return false;
    }
    if (factionOf(pawn) != kPlayerFaction) {
        error = "only the player's own pawns can be drafted";
        return false;
    }
    if (drafted && reg.all_of<Slave>(pawn)) {
        error = "a slave can't be drafted";
        return false;
    }
    Fighter* existing = reg.try_get<Fighter>(pawn);
    if (drafted) {
        if (existing != nullptr && !existing->drafted && (existing->defending || partyWith(reg, pawn))) {
            // Called up by the alarm: the player takes it over where it stands.
            stop(pawn, *existing);
            existing->drafted = true;
            existing->defending = false;
            existing->mode = FightMode::Fight;
            existing->hasGoal = false;
            existing->moveOrdered = false;
            existing->retreat = false;
            existing->hasSpot = false;
            existing->anchor = cellOf(reg.get<Position>(pawn));
            existing->leash = rules_.draftLeash;
            existing->advances = false;
            existing->onGuard = false;
            existing->nextPlan = now();
            return true;
        }
        if (existing != nullptr) {
            error = "that pawn is drafted already";
            return false;
        }
        if (health_.incapacitated(pawn)) {
            error = "that pawn is downed or dead";
            return false;
        }
        jobs_.interrupt(pawn, "drafted");
        Fighter f;
        f.drafted = true;
        f.anchor = cellOf(reg.get<Position>(pawn));
        f.leash = reg.all_of<ColonyMech>(pawn) ? rules_.machineLeash : rules_.draftLeash;
        f.nextPlan = now() + fightStagger(pawn, rules_.planEvery);
        reg.emplace<Fighter>(pawn, std::move(f));
        return true;
    }
    if (existing == nullptr || !existing->drafted) {
        error = "that pawn isn't drafted";
        return false;
    }
    stop(pawn, *existing);
    reg.remove<Fighter>(pawn);
    combat_.setStance(pawn, Stance::Standing);
    return true;
}

bool FighterSystem::orderMove(Entity pawn, CellPos cell, std::string& error) {
    entt::registry& reg = things_.registry();
    Fighter* f = things_.spawned(pawn) ? reg.try_get<Fighter>(pawn) : nullptr;
    if (f == nullptr) {
        error = "that pawn isn't drafted";
        return false;
    }
    if (!map_.walkable(cell)) {
        error = "nobody can stand there";
        return false;
    }
    if (!map_.regions().canReach(cellOf(reg.get<Position>(pawn)), cell)) {
        // No way on foot; through a dimensional door there may be one (Pathfinder::setDoorway answers at once).
        const PathTicket door = pathfinder_.request(cellOf(reg.get<Position>(pawn)), cell);
        const bool through = pathfinder_.status(door) == PathStatus::Found;
        pathfinder_.cancel(door);
        if (!through) {
            error = "the pawn can't get there";
            return false;
        }
    }
    if (f->onJob) {
        f->onJob = false;
        jobs_.interrupt(pawn, "ordered to move");
    }
    f->forcedBuilding = kNoEntity;
    f->anchor = cell;
    f->leash = reg.all_of<ColonyMech>(pawn) ? rules_.machineLeash : rules_.holdRadius;
    f->moveOrdered = true;
    f->nextPlan = now();
    return true;
}

void FighterSystem::beginJob(Entity pawn) {
    entt::registry& reg = things_.registry();
    if (Fighter* f = reg.valid(pawn) ? reg.try_get<Fighter>(pawn) : nullptr) {
        // The job system walks it now: its own route goes (stop clears the mover's path, so the job's walk starts afresh).
        if (f->walk == 1) {
            pathfinder_.cancel(f->path);
        }
        f->path = PathTicket{};
        f->walk = 0;
        f->hasSpot = false;
        f->onJob = true;
        f->forcedBuilding = kNoEntity;
        f->forcedTarget = kNoEntity;
        f->target = kNoEntity;
        combat_.setStance(pawn, Stance::Standing);
        if (melee_ != nullptr) {
            melee_->setAiFocus(pawn, kNoEntity);
        }
    }
}

bool FighterSystem::orderAttack(Entity pawn, Entity target, std::string& error) {
    entt::registry& reg = things_.registry();
    Fighter* f = things_.spawned(pawn) ? reg.try_get<Fighter>(pawn) : nullptr;
    if (f == nullptr) {
        error = "that pawn isn't drafted";
        return false;
    }
    Entity building = kNoEntity;
    if (target != kNoEntity) {
        const Health* h = reg.valid(target) ? reg.try_get<Health>(target) : nullptr;
        const HitPoints* hp = reg.valid(target) ? reg.try_get<HitPoints>(target) : nullptr;
        if (things_.spawned(target) && !reg.all_of<Posture>(target) && reg.all_of<Footprint>(target) && hp != nullptr && hp->current > 0) {
            if (!f->drafted) {
                error = "only a drafted pawn attacks buildings";
                return false;
            }
            building = target;
            target = kNoEntity;
        } else if (target == pawn || !things_.spawned(target) || !reg.all_of<Posture>(target) || (h != nullptr && h->dead)) {
            error = "the target isn't a living pawn or a building on the map";
            return false;
        }
    }
    if (f->onJob) {
        f->onJob = false;
        jobs_.interrupt(pawn, "ordered to attack");
    }
    if (building != kNoEntity && f->walk != 0) {
        stop(pawn, *f);
    }
    f->hasSpot = building != kNoEntity ? false : f->hasSpot;
    f->forcedBuilding = building;
    f->forcedTarget = target;
    f->nextPlan = now();
    return true;
}

bool FighterSystem::setFaction(Entity pawn, FactionId faction, std::string& error) {
    entt::registry& reg = things_.registry();
    if (faction == 0) {
        error = "faction 0 is no faction";
        return false;
    }
    if (!reg.valid(pawn) || !reg.all_of<Thing, Mover, Posture>(pawn)) {
        error = "that isn't a pawn";
        return false;
    }
    Fighter* f = reg.try_get<Fighter>(pawn);
    if (faction == kPlayerFaction) {
        reg.remove<Faction>(pawn);
        if (f != nullptr && !f->drafted) {
            stop(pawn, *f);
            reg.remove<Fighter>(pawn);
            combat_.setStance(pawn, Stance::Standing);
        }
        return true;
    }
    reg.emplace_or_replace<Faction>(pawn, Faction{faction});
    if (f != nullptr) {
        f->drafted = false;
        f->advances = true;
        f->leash = 0.0f;
        f->moveOrdered = false;
        return true;
    }
    jobs_.interrupt(pawn, "joined another faction");
    Fighter fighter;
    fighter.advances = true;
    fighter.anchor = things_.spawned(pawn) ? cellOf(reg.get<Position>(pawn)) : CellPos{};
    fighter.nextPlan = now() + fightStagger(pawn, rules_.planEvery);
    reg.emplace<Fighter>(pawn, std::move(fighter));
    return true;
}

Fighter& FighterSystem::enlist(Entity pawn, const char* why) {
    entt::registry& reg = things_.registry();
    if (Fighter* f = reg.try_get<Fighter>(pawn)) {
        return *f;
    }
    jobs_.interrupt(pawn, why);
    Fighter f;
    f.anchor = things_.spawned(pawn) ? cellOf(reg.get<Position>(pawn)) : CellPos{};
    f.nextPlan = now() + fightStagger(pawn, rules_.planEvery);
    return reg.emplace<Fighter>(pawn, std::move(f));
}

void FighterSystem::standDown(Entity pawn) {
    entt::registry& reg = things_.registry();
    if (Fighter* f = reg.valid(pawn) ? reg.try_get<Fighter>(pawn) : nullptr) {
        if (f->mode == FightMode::Rescue) {
            endRescue(pawn, *f, false);
        }
        if (!f->onJob) {  // the player's job for it goes on, and the walk is that job's
            stop(pawn, *f);
        }
        reg.remove<Fighter>(pawn);
        if (melee_ != nullptr) {
            melee_->setAiFocus(pawn, kNoEntity);
        }
        if (things_.spawned(pawn)) {
            combat_.setStance(pawn, Stance::Standing);
        }
    }
}

void FighterSystem::standDown() {
    entt::registry& reg = things_.registry();
    for (const auto [pawn, f] : reg.view<Fighter>().each()) {
        f.known.clear();
        f.target = f.forcedTarget;
        f.canFire = false;
        f.hasSuspect = false;
        f.suspect = kNoEntity;
        if (f.forcedTarget == kNoEntity && f.forcedBuilding == kNoEntity && !f.moveOrdered) {
            stop(pawn, f);
            f.hasSpot = false;
        }
        f.nextPlan = std::min(f.nextPlan, now());
    }
}

void FighterSystem::replan(Entity pawn) {
    entt::registry& reg = things_.registry();
    if (Fighter* f = reg.valid(pawn) ? reg.try_get<Fighter>(pawn) : nullptr) {
        stop(pawn, *f);
        f->hasSpot = false;
        f->nextPlan = std::min(f->nextPlan, now());
    }
}

// ---- Each step ------------------------------------------------------------------------------

FactionId FighterSystem::fightingSide(Entity e, bool& calm) const {
    const entt::registry& reg = things_.registry();
    const Animal* wildLife = reg.try_get<Animal>(e);
    // A hunting, manhunting or avenging animal is an enemy (N5); a prisoner is nobody's target (C22).
    // Visitors and traders (C23) are nobody's target either.
    calm = (wildLife != nullptr && wildLife->temper == AnimalTemper::Calm) || reg.all_of<Prisoner>(e) || reg.all_of<Visitor>(e) ||
           reg.all_of<NobodysTarget>(e) || (clusterAsleep(reg, e) && !reg.all_of<DevApart>(e)) || peace_;
    if (wildLife != nullptr && wildLife->temper != AnimalTemper::Calm) {
        // A mad animal is nobody's friend: the colony's own squirrel gone mad bit a colonist in bed to death while the
        // others, its side, never saw it as an enemy (seed 42 of the year run).
        return kWildFaction;
    }
    if (isBerserk(reg.try_get<MentalBreaker>(e))) {
        // Nor a colonist gone berserk: on the rainforest start one beat four colonists to death in the barracks while
        // the others stood by. Its friends fight it like any enemy now, and stop once it is down (the break ends).
        return kWildFaction;
    }
    if (ResonanceSystem::frenzied(reg, e)) {
        return kWildFaction;  // a frenzy power has it (resonance.md): friend and foe alike fight it
    }
    return sideOf(e);  // an ally of the player fights on its side
}

bool FighterSystem::foes(Entity one, Entity other) const {
    const entt::registry& reg = things_.registry();
    if (one == other || !reg.valid(one) || !reg.valid(other) || !reg.all_of<Thing>(other) || reg.all_of<Mount>(other)) {
        return false;
    }
    bool calm = false;
    const FactionId mine = sideOf(one);
    if (reg.get<Thing>(other).category == ThingCategory::Pawn) {
        const FactionId side = fightingSide(other, calm);
        return !calm && side != mine && reg.all_of<DevApart>(one) == reg.all_of<DevApart>(other);
    }
    if (!reg.all_of<Turret>(other) || reg.all_of<ConstructionSite>(other) || peace_) {
        return false;
    }
    if (const HitPoints* hp = reg.try_get<HitPoints>(other); hp != nullptr && hp->current <= 0) {
        return false;
    }
    const Rigged* rig = reg.try_get<Rigged>(other);
    if (rig != nullptr && (rig->source == kNoEntity || !things_.spawned(rig->source))) {
        return false;  // a dead or silent gun
    }
    return (rig == nullptr || alliedWithPlayer(rig->side) ? kPlayerFaction : rig->side) != mine;
}

void FighterSystem::step() {
    entt::registry& reg = things_.registry();
    // The lists of this step, emptied also when nobody fights: friendInLineNow asks them for a hunter or a colonist defending
    // itself, and an old list from the last fight made hunters hold fire at animals standing where a loaded game shot.
    clearPawns();
    incoming_.clear();
    blasts_.clear();
    flying_.clear();
    for (const Entity pawn : reg.view<GettingClear>()) {
        if (--reg.get<GettingClear>(pawn).stepsLeft <= 0) {
            reg.remove<GettingClear>(pawn);
        }
    }
    if (warnings_) {
        warnings_(blasts_, flying_);
    }
    if (!blasts_.empty()) {
        clearBystanders();
    }
    if (reg.view<Fighter>().empty()) {
        return;
    }
    for (const auto [e, thing, pos, posture] : reg.view<const Thing, const Position, const Posture>().each()) {
        if (thing.category != ThingCategory::Pawn) {
            continue;
        }
        const Health* h = reg.try_get<Health>(e);
        if (h != nullptr && h->dead) {
            continue;  // the dead are nobody's concern
        }
        if (reg.all_of<Mount>(e)) {
            continue;  // a horse under its rider: the rider is the one to fight, and stands just where it does
        }
        PawnInfo p;
        p.pawn = e;
        p.faction = fightingSide(e, p.animal);
        p.apart = reg.all_of<DevApart>(e);
        p.x = pos.x;
        p.y = pos.y;
        p.level = pos.level;
        p.able = h == nullptr || !h->downed;
        p.fighter = reg.all_of<Fighter>(e);
        p.stance = p.able ? posture.stance : Stance::Prone;
        if (const Mover* mover = reg.try_get<Mover>(e)) {
            p.speed = std::sqrt(mover->vx * mover->vx + mover->vy * mover->vy);
        }
        p.lift = aloftNow(reg, e) ? rideLift(reg, e) : 0.0f;
        pawns_.push_back(p);
    }
    // Turrets, the colony's and those of a town or an old place on their own side, stand among the enemies a raider sees and shoots at, as in RimWorld; a bullet
    // that hits one takes its hit points, and at none it is destroyed (docs/design/fighters.md "Turrets").
    for (const auto [e, turret, thing, pos] : reg.view<const Turret, const Thing, const Position>().each()) {
        (void)turret;
        const HitPoints* hp = reg.try_get<HitPoints>(e);
        if (!things_.spawned(e) || reg.all_of<ConstructionSite>(e) || (hp != nullptr && hp->current <= 0)) {
            continue;
        }
        const Rigged* rig = reg.try_get<Rigged>(e);
        if (rig != nullptr && (rig->source == kNoEntity || !things_.spawned(rig->source))) {
            continue;  // a gun of someone else's that is dead or silent (an old place's, a town's at peace, a sleeping cluster's)
        }
        PawnInfo p;
        p.pawn = e;
        p.faction = rig == nullptr || alliedWithPlayer(rig->side) ? kPlayerFaction : rig->side;
        p.x = pos.x;
        p.y = pos.y;
        p.level = pos.level;
        p.able = true;
        p.turret = true;
        p.stance = Stance::Crouching;  // about a metre tall
        pawns_.push_back(p);
    }
    std::sort(pawns_.begin(), pawns_.end(), [](const PawnInfo& a, const PawnInfo& b) { return a.pawn < b.pawn; });
    indexPawns();

    incoming_.clear();
    for (const auto [shot, p] : reg.view<const Projectile>().each()) {
        incoming_.push_back(Incoming{shot, p.launcher, p.x, p.y, p.z, p.vx, p.vy, p.vz, p.level, p.age, 0.0f, true});
    }
    std::sort(incoming_.begin(), incoming_.end(), [](const Incoming& a, const Incoming& b) { return a.shot < b.shot; });
    if (explosives_ != nullptr) {
        const std::vector<GrenadeDanger> charges = std::move(blasts_);
        explosives_->dangers(blasts_);
        blasts_.insert(blasts_.end(), charges.begin(), charges.end());
    }
    suppressionStep();  // team play: shots passing close keep heads down
    for (const FlyingThing& p : flying_) {  // whatever else flies is stepped aside from, but keeps nobody's head down
        incoming_.push_back(Incoming{p.thing, p.by, p.x, p.y, p.z, p.vx, p.vy, p.vz, p.level, p.age, p.half, p.falls});
    }

    order_.clear();
    for (const Entity pawn : reg.view<Fighter>()) {
        order_.push_back(pawn);
    }
    std::sort(order_.begin(), order_.end());
    spreadPlans();
    for (const Entity pawn : order_) {
        Fighter& f = reg.get<Fighter>(pawn);
        // Walked out past the map's edge or back (outland.md): that system walks it; it fights again once home.
        if (reg.all_of<Outing>(pawn)) {
            continue;
        }
        // The player walks this one (U9), or it can't act: it stops where it is.
        if (!things_.spawned(pawn) || reg.all_of<PlayerControl>(pawn) || health_.incapacitated(pawn)) {
            if (f.mode == FightMode::Rescue) {
                endRescue(pawn, f, false);  // it lets go of the friend it carried
            }
            if (f.walk != 0 || f.hasSpot) {
                stop(pawn, f);
                f.hasSpot = false;
            }
            continue;
        }
        if (reg.all_of<DevStill>(pawn)) {  // a target of the developer menu's
            if (f.walk != 0 || f.hasSpot) {
                stop(pawn, f);
                f.hasSpot = false;
            }
            continue;
        }
        // Doing a job the player gave it while drafted (DraftOrderCommand): the job system runs it.
        if (f.onJob) {
            continue;
        }
        // Thrown to the ground by a blast, stunned, or winding up a power (X2): nothing until it is over.
        if (reg.any_of<KnockedDown, Stunned, Casting, Patching, InPod, GotOff>(pawn) || (busy_ && busy_(pawn))) {  // or patching a wound, still in its landing pod, or climbing down from a horse
            if (f.walk != 0) {
                stop(pawn, f);
            }
            continue;
        }
        // Out of its mind with fear, it runs where DreadSystem sends it and does nothing else (abilities.md "Psychic scream").
        if (reg.all_of<Terrified>(pawn)) {
            if (f.mode == FightMode::Rescue) {
                endRescue(pawn, f, false);
            }
            combat_.cancelAim(pawn);
            f.nextPlan = now();
            continue;
        }
        // Alight, it runs about instead of fighting, drafted or not (wiki: "the effects of fire take precedence over
        // drafting"). A colony that burned at its posts shot on until it was dead (soak, swamp seed 6 day 5).
        if (fire_ != nullptr && reg.all_of<Burning>(pawn) && !reg.all_of<Rider>(pawn) && !pouncing(pawn)) {
            if (f.mode == FightMode::Rescue) {
                endRescue(pawn, f, false);
            }
            if (f.walk != 0 || f.hasSpot) {
                stop(pawn, f);
                f.hasSpot = false;
            }
            if (fire_->panicStep(pawn, time_.steps)) {
                combat_.cancelAim(pawn);
                f.nextPlan = now();  // out again, it looks round at once
                continue;
            }
        }
        if (reg.all_of<Gliding>(pawn)) {
            combat_.cancelAim(pawn);
            f.nextPlan = now();  // both hands full till it is down (gliders.md); then it looks round at once
            continue;
        }
        if (flight_ != nullptr && flyStep(pawn, f)) {
            continue;  // on the wing, or about to be (flight.md)
        }
        if (walls_ != nullptr && wallStep(pawn, f)) {
            continue;  // running up something, or over it (wall-running.md)
        }
        if (gaze_ != nullptr && gazeStep(pawn, f, *flyRng_)) {
            continue;  // hanging back, all eyes on them (onlooker.md)
        }
        if (reg.all_of<Rider>(pawn) && rideStep(pawn, f)) {
            continue;  // from the saddle, the wheel or a seat (riding.md)
        }
        if (pouncing(pawn)) {
            continue;  // in the air of a pounce: pounceStep carries it, and it strikes as it lands
        }
        if (thrown_ != nullptr && thrown_->grabbing(pawn) && thrown_->aboard(pawn) == kNoEntity) {
            continue;  // someone in its grip, or about to be: ThrowSystem has it
        }
        if (now() < f.dodgeUntil) {
            continue;  // out of the way of a shot: the plan waits until it has passed
        }
        // Skill tiers (sneed 2026-12-04): amateur and trained melee fighters just charge; they don't step out of a shot's
        // way or juke a gun aimed at them.
        const MeleeAiTier* tier = melee_ != nullptr && weaponRange(pawn) <= 0.0f ? melee_->aiTier(pawn) : nullptr;
        if (dive(pawn, f) || ((tier == nullptr || tier->dodgeShots) && dodge(pawn, f)) || (tier != nullptr && jukeAim(pawn, f))) {
            continue;
        }
        if (f.mode == FightMode::Rescue) {
            rescueStep(pawn, f);
        }
        if (f.forcedBuilding != kNoEntity && attackBuilding(pawn, f)) {
            continue;
        }
        // Hand to hand, a new enemy swinging at it is answered at once, not at the next plan (lock-on.md).
        const bool waits = awaitsPath(f);
        const bool attacked = (now() < f.nextPlan || waits) && f.mode == FightMode::Fight && attackedByOther(pawn, f);
        if (now() >= f.nextPlan ? !waits || attacked : attacked) {
            f.nextPlan = now() + rules_.planEvery;
            plan(pawn, f);
        }
        if (spells_ != nullptr && spellStep(pawn, f)) {
            continue;  // both hands and all of its mind on a spell
        }
        shieldAct(pawn, f);
        considerThrow(pawn, f);
        act(pawn, f);
        aiFocus(pawn, f);
    }
}

void FighterSystem::spreadPlans() {
    // Always room for everyone to plan in time, with some to spare.
    const size_t most = std::max(static_cast<size_t>(rules_.plansAtOnce), order_.size() * 3 / (2 * static_cast<size_t>(rules_.planEvery)) + 1);
    if (order_.size() <= most) {
        return;
    }
    entt::registry& reg = things_.registry();
    due_.clear();
    const auto fighters = reg.view<Fighter>();
    for (const Entity pawn : order_) {
        const Fighter& f = fighters.get<Fighter>(pawn);
        if (now() >= f.nextPlan && now() >= f.dodgeUntil && !awaitsPath(f) && !health_.incapacitated(pawn)) {
            due_.emplace_back(f.nextPlan, pawn);
        }
    }
    if (due_.size() <= most) {
        return;
    }
    std::sort(due_.begin(), due_.end());
    for (size_t i = most; i < due_.size(); ++i) {
        fighters.get<Fighter>(due_[i].second).nextPlan = now() + static_cast<int64_t>(i / most);
    }
}

// Focus (docs/design/focus.md): a fighter without a gun locks on to its target when it is near, so it faces it while it
// steps round it, back or after it; it lets go when it falls back, runs or loses the target.
void FighterSystem::aiFocus(Entity pawn, const Fighter& f) {
    if (melee_ == nullptr) {
        return;
    }
    const PawnInfo* self = info(pawn);
    const PawnInfo* target = info(f.target);
    const bool keep = self != nullptr && target != nullptr && !target->turret && f.mode == FightMode::Fight && !f.fallingBack &&
                      !panicked(pawn, f) && weaponRange(pawn) <= 0.0f && target->level == self->level &&
                      fightDist(target->x, target->y, self->x, self->y) <= melee_->rules().aiFocusRange;
    melee_->setAiFocus(pawn, keep ? f.target : kNoEntity);
}

// `enemy` is at `pawn` hand to hand: winding up a swing at it, or within its own reach of it while going for it.
bool FighterSystem::threatensInMelee(Entity enemy, Entity pawn) const {
    const entt::registry& reg = things_.registry();
    if (melee_ == nullptr || !reg.valid(enemy)) {
        return false;
    }
    const Melee* m = reg.try_get<Melee>(enemy);
    if (m != nullptr && m->phase == MeleePhase::Windup && m->target == pawn) {
        return true;
    }
    const Fighter* f = reg.try_get<Fighter>(enemy);
    return f != nullptr && f->target == pawn && weaponRange(enemy) <= 0.0f && melee_->inReach(enemy, pawn);
}

// A fighter without a gun has an enemy other than its target winding up a swing at it, nearer than its target.
bool FighterSystem::attackedByOther(Entity pawn, const Fighter& f) const {
    if (melee_ == nullptr || weaponRange(pawn) > 0.0f) {
        return false;
    }
    const entt::registry& reg = things_.registry();
    const PawnInfo* self = info(pawn);
    if (self == nullptr) {
        return false;
    }
    const PawnInfo* target = info(f.target);
    const float targetDist = target != nullptr ? fightDist(target->x, target->y, self->x, self->y) : 1e9f;
    const auto melees = reg.view<const Melee>();
    for (const PawnInfo& p : pawns_) {
        if (p.pawn == pawn || p.pawn == f.target || p.faction == self->faction || !p.able || p.level != self->level ||
            fightDist(p.x, p.y, self->x, self->y) >= targetDist || !melees.contains(p.pawn)) {
            continue;
        }
        const Melee& m = melees.get<const Melee>(p.pawn);
        if (m.phase == MeleePhase::Windup && m.target == pawn) {
            return true;
        }
    }
    return false;
}

bool FighterSystem::sprinting(Entity pawn) const {
    const entt::registry& reg = things_.registry();
    const Fighter* f = reg.valid(pawn) ? reg.try_get<Fighter>(pawn) : nullptr;
    if (f == nullptr || f->walk != 2 || reg.all_of<PlayerControl>(pawn)) {
        return false;
    }
    if (reg.all_of<Terrified>(pawn)) {
        return true;  // for its life
    }
    if (f->mode == FightMode::Flee || f->mode == FightMode::Shelter) {
        // Running from enemies it knows of, or routed; an ally going home when all is over just walks.
        return !f->known.empty() || (f->mode == FightMode::Flee && (factionOf(pawn) == kPlayerFaction || !alliedWithPlayer(factionOf(pawn))));
    }
    if (f->mode != FightMode::Fight) {
        return false;
    }
    if (f->fallingBack || panicked(pawn, *f)) {
        return !f->known.empty();
    }
    // Pushing in on a hurt or quiet enemy (team play): it runs to its new spot.
    if (f->role == TeamRole::Push && weaponRange(pawn) > 0.0f) {
        return !f->known.empty();
    }
    // Charging in to melee: no gun, after a target, not yet close.
    if (melee_ == nullptr || weaponRange(pawn) > 0.0f || !melee_->charges(pawn)) {
        return false;
    }
    const PawnInfo* self = info(pawn);
    const PawnInfo* target = info(f->target);
    // A target getting away is run after all the way in (sneed 2026-11-28: walking the last 3 m, the chaser never caught
    // one backing off).
    const bool gettingAway = melee_->soulsOn() && melee_->awaySpeed(pawn, f->target) > melee_->souls().lungeFleeSpeed;
    // Its spot is the target's cell, or one beside it (going round to the far side of a friend at it, team play). At one
    // running off the spot always trails behind it (sneed 2026-12-02: the chaser of a backpedalling player only ran,
    // never sprinted, so it never caught up): it sprints after it anyway.
    if (self == nullptr || target == nullptr ||
        (!gettingAway && fightDist(fightCentre(f->spot.x), fightCentre(f->spot.y), target->x, target->y) > 2.0f)) {
        return false;
    }
    const float d = fightDist(target->x, target->y, self->x, self->y);
    return (d > rules_.sprintChargeMin || (gettingAway && d > 0.5f * melee_->reach(pawn))) && d < rules_.sprintChargeMax;
}

bool FighterSystem::fleeResponse(FightResponse response) {
    return response == FightResponse::Flee || response == FightResponse::FleeOnSight;
}

bool FighterSystem::panicked(Entity pawn, const Fighter& f) const {
    return (now() < f.panicUntil) || (melee_ != nullptr && now() < f.cowerUntil && fleeResponse(melee_->responseOf(pawn)));
}

void FighterSystem::runAway(Entity pawn, float seconds) {
    entt::registry& reg = things_.registry();
    if (!reg.valid(pawn) || !things_.spawned(pawn) || health_.incapacitated(pawn) || reg.all_of<PlayerControl>(pawn)) {
        return;
    }
    const bool fresh = !reg.all_of<Fighter>(pawn);
    Fighter& f = enlist(pawn, "running from an animal");
    if (fresh) {
        f.defending = true;
        f.leash = 0.0f;
    }
    const int64_t until = now() + static_cast<int64_t>(std::lround(seconds * 30.0f));
    f.panicUntil = std::max(f.panicUntil, until);
    f.cowerUntil = std::max(f.cowerUntil, until);
    f.nextPlan = now();
}

FightResponse FighterSystem::responseOf(Entity pawn) const {
    return melee_ != nullptr ? melee_->responseOf(pawn) : FightResponse::Attack;
}

// What the fighter sees now, and what friends near it call out (docs/design/stealth.md). It sees an enemy that is in
// its sight cone (all round once alerted), near enough for the light on it and its stance, with a clear line. Far off
// and not yet alerted it is suspicious first and sure at a second look. Friends within `calloutRadius` of one who saw
// or heard an enemy for itself learn where it is; what was only called out is not passed on.
void FighterSystem::see(Entity pawn, Fighter& f, const PawnInfo& self) {
    const int64_t t = now();
    f.known.erase(std::remove_if(f.known.begin(), f.known.end(),
                                 [&](const KnownEnemy& k) {
                                     return info(k.pawn) == nullptr || t - k.seenAt > rules_.memorySeconds;
                                 }),
                  f.known.end());
    calmDown(pawn, f);
    // Friends' sightings go into this fighter's list, the newer one kept. In a crowd that is thousands of them a look, so
    // knownAt_ says where each enemy already is in the list; it is put back in pawn id order once at the end.
    bool news = false;
    if (++knownLook_ == 0) {
        knownAt_.clear();  // the count went round: no old marks
        knownLook_ = 1;
    }
    const auto mark = [&](Entity enemy, size_t at) {
        const size_t index = static_cast<size_t>(entt::to_entity(enemy));
        if (index >= knownAt_.size()) {
            knownAt_.resize(index + 1);
        }
        knownAt_[index] = {knownLook_, static_cast<uint32_t>(at)};
    };
    for (size_t i = 0; i < f.known.size(); ++i) {
        mark(f.known[i].pawn, i);
    }
    const size_t knewBefore = f.known.size();
    const auto calledOut = [&](const KnownEnemy& k) {
        const size_t index = static_cast<size_t>(entt::to_entity(k.pawn));
        if (index < knownAt_.size() && knownAt_[index].first == knownLook_) {
            KnownEnemy* mine = &f.known[knownAt_[index].second];
            if (mine->pawn != k.pawn) {  // two pawns that had the same index one after the other: look for the right one
                const auto it = std::find_if(f.known.begin(), f.known.end(), [&](const KnownEnemy& o) { return o.pawn == k.pawn; });
                mine = it != f.known.end() ? &*it : nullptr;
            }
            if (mine != nullptr) {
                if (k.seenAt > mine->seenAt) {
                    *mine = k;
                    mine->firsthand = false;
                    news = true;
                }
                return;
            }
        }
        mark(k.pawn, f.known.size());
        f.known.push_back(k);
        f.known.back().firsthand = false;
        news = true;
    };
    // What friends call out first: an enemy one of them saw this very step needs no look of its own.
    entt::registry& reg = things_.registry();
    const auto fighters = reg.view<const Fighter>();
    const float call2 = stealth_.calloutRadius * stealth_.calloutRadius;
    for (const PawnInfo& p : pawns_) {
        if (!p.fighter || p.pawn == pawn || p.faction != self.faction || p.level != self.level || !p.able) {
            continue;
        }
        if ((p.x - self.x) * (p.x - self.x) + (p.y - self.y) * (p.y - self.y) > call2) {
            continue;
        }
        const Fighter& friendly = fighters.get<const Fighter>(p.pawn);
        if (friendly.called && !stealth_.calledCanCall) {
            continue;
        }
        for (const KnownEnemy& k : friendly.known) {
            if (k.firsthand && t - k.seenAt <= rules_.memorySeconds) {
                calledOut(k);
            }
        }
    }
    if (f.known.size() != knewBefore) {
        std::sort(f.known.begin(), f.known.end(), [](const KnownEnemy& a, const KnownEnemy& b) { return a.pawn < b.pawn; });
    }
    if (news) {
        alertTo(pawn, f, Alert::Alerted, "called", true);
    }
    const bool wide = f.alert == Alert::Alerted;
    const float sightRange =
        rules_.sightRange * (weather_ != nullptr ? weather_->sightAt(CellPos{static_cast<int>(std::floor(self.x)), static_cast<int>(std::floor(self.y)), self.level}) : 1.0f);
    const float range2 = sightRange * sightRange;
    const Viewpoint eye{self.x, self.y, self.level, Stance::Standing, self.lift, self.faction};
    const Posture& posture = reg.get<Posture>(pawn);
    const float cone = wide ? stealth_.alertedConeDegrees : stealth_.coneDegrees;
    size_t next = 0;  // walks f.known alongside pawns_, both in id order
    const bool turrets = shootsTurrets(pawn);
    bool sawOne = false;         // an enemy it is sure of, by its own eyes
    bool suspectInView = false;  // the one it half saw is still there
    Entity glimpsed = kNoEntity; // the nearest enemy seen too far off to be sure of yet
    float glimpsed2 = 0.0f;
    float glimpsedX = 0.0f;
    float glimpsedY = 0.0f;
    bool steps = false;          // the nearest footsteps heard but not seen
    float steps2 = 0.0f;
    float stepsX = 0.0f;
    float stepsY = 0.0f;
    learned_.clear();
    for (const PawnInfo& p : pawns_) {
        if (p.faction == self.faction || p.animal || p.apart != self.apart || p.level != self.level || (p.turret && !turrets)) {
            continue;
        }
        const float dx = p.x - self.x;
        const float dy = p.y - self.y;
        const float d2 = dx * dx + dy * dy;
        if (d2 > range2) {
            continue;
        }
        while (next < f.known.size() && f.known[next].pawn < p.pawn) {
            ++next;
        }
        if (next < f.known.size() && f.known[next].pawn == p.pawn && f.known[next].seenAt == t) {
            continue;
        }
        // A turret's gun on its post shows over the barricades round it (the mini-turret's muzzle is 1.3 m up), as a
        // pawn behind sandbags shows itself standing up to shoot: it is known and shot at, and the barricades take the
        // shots aimed at its low body until they are broken down (docs/design/fighters.md "Turrets").
        const Stance shows = p.turret ? Stance::Standing : p.stance;
        const float light = lights_ != nullptr && !wide ? lights_->lightAt(CellPos{static_cast<int>(std::floor(p.x)), static_cast<int>(std::floor(p.y)), p.level}) : 1.0f;
        const float reach = sightRange * stealthSightShare(stealth_, light, shows, wide);
        const float close2 = stealth_.closeSense * stealth_.closeSense;
        bool seen = false;
        if (d2 <= reach * reach && (d2 <= close2 || stealthInCone(posture.facingX, posture.facingY, dx, dy, cone))) {
            ++sightChecks_;
            seen = map_.cover().lineOfSight(eye, Viewpoint{p.x, p.y, p.level, shows, p.lift});
        }
        if (!seen) {
            // Not seen, but near enough to hear it walk (a crouched pawn makes no sound).
            const float carry = p.turret ? 0.0f : stealthStepNoise(stealth_, p.speed, p.stance);
            if (!wide && d2 <= carry * carry && (!steps || d2 < steps2)) {
                steps = true;
                steps2 = d2;
                stepsX = p.x;
                stepsY = p.y;
            }
            continue;
        }
        const bool sure = wide || d2 <= stealth_.instantRange * stealth_.instantRange ||
                          (f.suspect == p.pawn && t - f.suspectAt >= stealth_.noticeSteps);
        if (sure) {
            learned_.push_back(KnownEnemy{p.pawn, p.x, p.y, p.level, t, true});
            sawOne = true;
        } else if (f.suspect == p.pawn) {
            suspectInView = true;
            glimpsedX = p.x;
            glimpsedY = p.y;
        } else if (glimpsed == kNoEntity || d2 < glimpsed2) {
            glimpsed = p.pawn;
            glimpsed2 = d2;
            if (!suspectInView) {
                glimpsedX = p.x;
                glimpsedY = p.y;
            }
        }
    }
    for (const KnownEnemy& k : learned_) {
        learnEnemy(f, k);
    }
    if (sawOne) {
        alertTo(pawn, f, Alert::Alerted, "saw", false);
    } else if (suspectInView) {
        noticePoint(pawn, f, glimpsedX, glimpsedY, "glimpsed");
    } else if (glimpsed != kNoEntity) {
        f.suspect = glimpsed;
        f.suspectAt = t;
        noticePoint(pawn, f, glimpsedX, glimpsedY, "glimpsed");
    } else {
        f.suspect = kNoEntity;
        if (steps) {
            noticePoint(pawn, f, stepsX, stepsY, "heard steps");
        }
    }
}

// The closest real threat; the downed only when nothing else is left (game design doc): nobody of the downed one's side
// still standing on the map. RimWorld's raiders never shoot the downed; ours did while another colonist fought on out of
// their sight, and a colonist downed in the year run's small raids was always shot dead (docs/design/colony-scenario.md).
// The colony's fighters focus fire as a player would: an enemy in range that friends are already shooting counts
// `focusMetres` nearer for each of them (itself included, so it doesn't flip between two).
Entity FighterSystem::chooseTarget(Entity pawn, const Fighter& f, const PawnInfo& self) const {
    if (f.forcedTarget != kNoEntity && info(f.forcedTarget) != nullptr && f.forcedTarget != pawn) {
        return f.forcedTarget;
    }
    Entity best = kNoEntity;
    int bestRank = 0;
    float bestDist = 0.0f;
    const entt::registry& reg = things_.registry();
    const Raider* raider = reg.try_get<Raider>(pawn);
    const bool focuses = self.faction == kPlayerFaction;
    const float range = focuses ? weaponRange(pawn) : 0.0f;
    const bool melee = melee_ != nullptr && weaponRange(pawn) <= 0.0f;
    const bool hunts = reg.all_of<Hunter>(pawn);
    // Both are worked out once a look, however many enemies it knows of.
    sidesUp_.clear();
    const auto standsOn = [&](FactionId side) {
        for (const auto& [known, up] : sidesUp_) {
            if (known == side) {
                return up;
            }
        }
        const bool up = std::any_of(pawns_.begin(), pawns_.end(), [&](const PawnInfo& p) { return p.faction == side && p.able && !p.animal; });
        sidesUp_.emplace_back(side, up);
        return up;
    };
    bool counted = false;
    const auto shootingAt = [&](const PawnInfo& enemy) {
        if (!counted) {
            counted = true;
            shootersAt_.assign(pawns_.size(), 0);
            const auto fighters = reg.view<const Fighter>();
            for (const PawnInfo& p : pawns_) {
                if (p.fighter && p.able && p.pawn != pawn && p.faction == self.faction) {
                    if (const PawnInfo* at = info(fighters.get<const Fighter>(p.pawn).target)) {
                        ++shootersAt_[static_cast<size_t>(at - pawns_.data())];
                    }
                }
            }
        }
        return shootersAt_[static_cast<size_t>(&enemy - pawns_.data())] + (f.target == enemy.pawn ? 1 : 0);
    };
    // A turret is shot at, never charged: only a fighter with a gun that isn't set on melee takes one on.
    const bool turrets = shootsTurrets(pawn);
    for (const KnownEnemy& k : f.known) {
        const PawnInfo* p = info(k.pawn);
        if (p == nullptr || (p->turret && !turrets)) {
            continue;
        }
        if (melee && p->lift > kFlyerOutOfReach && self.lift <= 0.0f) {
            continue;  // on the wing, over its head: it doesn't run about under them (flight.md)
        }
        // Kidnappers (F12) carry the downed off instead of shooting them, and nobody shoots a colonist being carried off.
        if (!p->able && raider != nullptr && (raider->sparesDowned || raider->goalThing == k.pawn || reg.all_of<Kidnapped>(k.pawn))) {
            continue;
        }
        if (const Kidnapped* taken = reg.try_get<Kidnapped>(k.pawn); taken != nullptr && factionOf(taken->by) == self.faction) {
            continue;  // one of theirs has them already
        }
        if (!p->able && standsOn(p->faction)) {
            continue;
        }
        // Able before downed, seen just now before remembered, then the nearest.
        // (A hunter goes by what is worth it: prey out of its sight for a moment is prey all the same.)
        const int rank = (p->able ? 0 : 2) + (k.seenAt == now() || hunts ? 0 : 1);
        float d = hunts ? huntMetres(pawn, k, *p, self) : fightDist(k.x, k.y, self.x, self.y);
        if (focuses && p->able && range > 0.0f && d <= range) {
            d -= rules_.focusMetres * static_cast<float>(shootingAt(*p));
        }
        // Hand to hand (sneed 2026-11-18, lock-on.md): a fighter without a gun doesn't let one enemy cut it down while it
        // goes for another further off. One swinging at it, or within reach of it, comes first.
        if (melee && p->able && threatensInMelee(k.pawn, pawn)) {
            d -= rules_.meleeThreatMetres;
        }
        // Whoever is carrying somebody off comes before all others, on foot or on the wing.
        if (p->able && captiveOf(reg, k.pawn) != kNoEntity) {
            d -= rules_.rescueMetres;
        }
        if (best == kNoEntity || rank < bestRank || (rank == bestRank && (d < bestDist || (d == bestDist && k.pawn < best)))) {
            best = k.pawn;
            bestRank = rank;
            bestDist = d;
        }
    }
    return best;
}

bool FighterSystem::seesFrom(CellPos cell, Stance stance, const PawnInfo& target, FactionId side) {
    ++sightChecks_;
    Viewpoint eye = Viewpoint::at(cell, stance);
    eye.side = side;
    return map_.cover().lineOfSight(eye, Viewpoint{target.x, target.y, target.level, target.stance, target.lift});
}

// The shot's own line clears the ground: from the muzzle to the target's chest, aimed kFightShotClearance low at
// the target for the spread. The eyes see from higher up than the muzzle and to the target's eyes, so over a crest
// between the two the eyes see and the shots go into the ground (the year run's fights on hillsides,
// docs/design/colony-scenario.md). Buildings are left to cover: a target behind sandbags is shot at all the same.
bool FighterSystem::shotClearsGround(Entity pawn, float x, float y, int level, Stance stance, const PawnInfo& target) const {
    float muzzle = 0.0f;
    float aim = 0.0f;
    float targetMuzzle = 0.0f;
    float targetAim = 0.0f;
    combat_.shotHeights(pawn, stance, muzzle, aim);
    combat_.shotHeights(target.pawn, target.stance, targetMuzzle, targetAim);
    const CellPos from{static_cast<int>(std::floor(x)), static_cast<int>(std::floor(y)), level};
    const float ground = map_.heightAt(target.x, target.y, Map::footLevel(target.level));
    const auto clears = [&](float z) {
        const TraceHit hit = combat_.trace(x, y, map_.heightAt(x, y, Map::footLevel(level)) + muzzle, target.x, target.y, ground + std::max(z, 0.1f), level, pawn,
                                           from, false);
        return hit.kind != ProjectileHitKind::Ground && hit.kind != ProjectileHitKind::Rock;
    };
    if (clears(targetAim - kFightShotClearance)) {
        return true;
    }
    // The shot's aim goes up over a crest to what shows of the target, at most to just under the top of its body
    // (CombatSystem::shoot): the shot is there if that line still clears the ground by the spread's margin.
    const float top = bodyHeight(target.stance) - kFightAimTopMargin;
    return top - kFightShotClearance > targetAim - kFightShotClearance && clears(top - kFightShotClearance);
}

// A friend in the way (C25): the shot's line from the muzzle at (x, y) in `stance` to the target's chest, or a line
// kFightFriendSpread to either side of it for the spread, meets a pawn of the shooter's side (or a pawn nobody fights:
// a visitor, a prisoner, a calm animal) before the target. In the year run a colonist with a revolver shot at a chitinid
// 2.6 m away through the colonist with a club fighting it, again and again, and downed it (seed 42, day 36).
bool FighterSystem::friendInLineNow(Entity shooter, Entity target) const {
    const entt::registry& reg = things_.registry();
    const Position* pos = reg.try_get<Position>(shooter);
    const Posture* posture = reg.try_get<Posture>(shooter);
    if (pos == nullptr || posture == nullptr || target == kNoEntity) {
        return false;
    }
    for (const PawnInfo& p : pawns_) {
        if (p.pawn == target) {
            PawnInfo now = p;
            if (const Position* tp = reg.try_get<Position>(target)) {
                now.x = tp->x;
                now.y = tp->y;
            }
            return friendInLine(shooter, pos->x, pos->y, pos->level, posture->stance, now, true);
        }
    }
    // Not in this step's list (no fighter planned this step: a colonist not drafted defending itself, a manhunter at it):
    // the target as it stands now.
    const Position* tp = reg.try_get<Position>(target);
    if (tp == nullptr) {
        return false;
    }
    PawnInfo now;
    now.pawn = target;
    now.faction = sideOf(target);
    now.x = tp->x;
    now.y = tp->y;
    now.level = tp->level;
    if (const Posture* tposture = reg.try_get<Posture>(target)) {
        now.stance = tposture->stance;
    }
    return friendInLine(shooter, pos->x, pos->y, pos->level, posture->stance, now, true);
}

bool FighterSystem::friendInLine(Entity pawn, float x, float y, int level, Stance stance, const PawnInfo& target, bool live) const {
    const FactionId side = sideOf(pawn);
    const float dx = target.x - x;
    const float dy = target.y - y;
    const float len2 = dx * dx + dy * dy;
    if (len2 <= 0.0f) {
        return false;
    }
    // How far a shot may stray at the target: the gun's spread for this shooter at this distance (a disc, CombatSystem::
    // launch), at least kFightFriendSpread. A long shot past a friend near the line strays across it (a routed raider
    // 21 m off shot at past the clubman standing 3 m ahead: the faster swings of 2026-11-23 showed it).
    const float len = std::sqrt(len2);
    float stray = kFightFriendSpread;
    if (const Gear* gear = things_.registry().try_get<Gear>(pawn); gear != nullptr && things_.registry().valid(gear->weapon)) {
        const DefId gun = things_.registry().get<Thing>(gear->weapon).def;
        stray = std::clamp(combat_.spread(gun, combat_.shootingSkill(pawn), len, false) * len, kFightFriendSpread, kFightFriendMaxStray);
    }
    const float corridor = kFightFriendCorridor + (stray - kFightFriendSpread);
    float muzzle = 0.0f;
    float aim = 0.0f;
    float targetMuzzle = 0.0f;
    float targetAim = 0.0f;
    combat_.shotHeights(pawn, stance, muzzle, aim);
    combat_.shotHeights(target.pawn, target.stance, targetMuzzle, targetAim);
    const float az = map_.heightAt(x, y, Map::footLevel(level)) + muzzle;
    const float bz = map_.heightAt(target.x, target.y, Map::footLevel(target.level)) + targetAim;
    bool near = false;  // the cheap test first: any friend near the line on the ground
    const float widest = std::max(corridor, kFightFriendBody + stray + kFightFriendLurch) + 0.01f;
    for (const PawnInfo& p : pawns_) {
        if (p.pawn == pawn || p.pawn == target.pawn || p.level != level || (p.faction != side && !p.animal)) {
            continue;
        }
        float px = p.x;
        float py = p.y;
        if (live) {  // mid-burst: where everyone stands this step, not at the last plan
            if (const Position* now = things_.registry().try_get<Position>(p.pawn)) {
                px = now->x;
                py = now->y;
            }
        }
        const float along = ((px - x) * dx + (py - y) * dy) / len2;
        const float s = std::clamp(along, 0.0f, 1.0f);
        const float ex = x + dx * s - px;
        const float ey = y + dy * s - py;
        const float off2 = ex * ex + ey * ey;
        if (off2 > widest * widest) {
            continue;  // nowhere near the line
        }
        // A friend's body as a solid column, not its hitboxes: a line between its legs is still a shot through it (a
        // stray hits a leg: the clubman at a manhunting megascarab, 2026-11-23).
        // A friend carried by a clip (a lunging blow, a stagger: souls-combat.md) may lurch into the line mid-flight.
        const float body = kFightFriendBody + stray * s + (things_.registry().all_of<BodyMotion>(p.pawn) ? kFightFriendLurch : 0.0f);
        if (along > 0.0f && along < 1.0f && off2 <= body * body) {
            const float z = az + (bz - az) * s - map_.heightAt(px, py, Map::footLevel(p.level));
            if (z > -kFightFriendSpread && z < bodyHeight(p.stance) + kFightFriendSpread) {
                return true;
            }
        }
        if (off2 <= corridor * corridor) {
            near = true;
        }
    }
    if (!near && !live) {  // (a live check, once a shot, always traces: the list may be from another step or empty)
        return false;
    }
    const float sideX = -dy / len;
    const float sideY = dx / len;
    const CellPos from{static_cast<int>(std::floor(x)), static_cast<int>(std::floor(y)), level};
    // Strays to either side, and up and down (a shot at a small animal low on the ground that strays up meets the legs
    // of a friend fighting it; cooldown bursts and halved damage made those fights long enough to show it).
    const float half = stray * 0.5f;
    // The nine lines stray at most `stray` from this one, so only pawns that near it can be on any of them: one cull
    // for all nine traces (a crowd fight's biggest cost, 2026-12-21; the result is the same).
    lineNear_.clear();
    const auto counts = [&](Entity other) {  // hitting this one is hitting a friend
        const PawnInfo* who = info(other);
        return who != nullptr ? (who->faction == side || who->animal) : (live && sideOf(other) == side);
    };
    bool friendNear = false;
    {
        const float cull = stray + combat_.traceReach();
        const float cull2 = cull * cull;
        const float tdx = target.x - x;
        const float tdy = target.y - y;
        const float tlen2 = tdx * tdx + tdy * tdy;
        const auto bodies = things_.registry().view<const Position, const Posture>();
        for (const Entity other : bodies) {
            const Position& where = bodies.get<const Position>(other);
            if (where.level != level || other == pawn) {
                continue;
            }
            const float lineS =
                tlen2 > 0.0f ? std::clamp(((where.x - x) * tdx + (where.y - y) * tdy) / tlen2, 0.0f, 1.0f) : 0.0f;
            const float offX = x + tdx * lineS - where.x;
            const float offY = y + tdy * lineS - where.y;
            if (offX * offX + offY * offY <= cull2) {
                lineNear_.push_back(other);
                friendNear = friendNear || (other != target.pawn && counts(other));
            }
        }
    }
    if (!friendNear) {
        return false;  // nobody any of the lines could wrongly hit
    }
    const float offsets[9][2] = {{0.0f, 0.0f}, {stray, 0.0f}, {-stray, 0.0f}, {half, 0.0f}, {-half, 0.0f},
                                 {0.0f, stray}, {0.0f, -stray}, {0.0f, half}, {0.0f, -half}};
    for (const auto& o : offsets) {
        const float off = o[0];
        const auto meetsFriend = [&](bool world) {
            const TraceHit hit = combat_.trace(x, y, az, target.x + sideX * off, target.y + sideY * off, bz + o[1], level, pawn, from, true,
                                               nullptr, false, &lineNear_, world);
            return hit.kind == ProjectileHitKind::Pawn && hit.thing != target.pawn && counts(hit.thing);
        };
        // The bodies alone first: only a line whose first body is a friend needs the walk over the ground, to see whether
        // a wall or a rise stops it before that.
        if (meetsFriend(false) && meetsFriend(true)) {
            return true;
        }
    }
    return false;
}

// How the fighter can shoot `target` (at its last known place tx, ty) from `cell`: crouched there,
// standing up there (over low cover), or from the cell beside it on either side (leaning out
// round a corner), crouched first. False if none of these sees it within range, or the shots from there
// would go into the ground.
bool FighterSystem::fireOption(Entity pawn, CellPos cell, const PawnInfo& target, float range, float tx, float ty,
                               Candidate& c) {
    if (range <= 0.0f) {
        return false;
    }
    const float dx = tx - fightCentre(cell.x);
    const float dy = ty - fightCentre(cell.y);
    if (dx == 0.0f && dy == 0.0f) {
        return false;
    }
    CellPos options[3] = {cell, cell, cell};
    int count = 1;
    const Dir8Step side = dir8Step(dir8Toward(-dy, dx));  // to the left of the line to the target
    for (const int sign : {1, -1}) {
        const CellPos n{cell.x + sign * side.dx, cell.y + sign * side.dy, cell.level};
        if (!map_.walkable(n) || map_.obstacleDm(n) > 0 || map_.isDoor(n) ||
            !straightWalkIsClear(map_, fightCentre(cell.x), fightCentre(cell.y), fightCentre(n.x), fightCentre(n.y),
                                 kPawnRadius, cell.level)) {
            continue;
        }
        if (std::find(friendSpots_.begin(), friendSpots_.end(), n) == friendSpots_.end()) {
            options[count++] = n;
        }
    }
    for (int i = 0; i < count; ++i) {
        // A little inside the range: the pawn stands anywhere in its cell, and a spot at the very edge is not one it can shoot from.
        if (fightDist(fightCentre(options[i].x), fightCentre(options[i].y), tx, ty) > range - rules_.rangeMargin) {
            continue;
        }
        for (const Stance stance : {Stance::Crouching, Stance::Standing}) {
            // Where the target shows itself: standing up to shoot or move. A target crouched behind
            // sandbags is shot at all the same; the sandbags take the hits until it stands.
            PawnInfo seen = target;
            seen.x = tx;
            seen.y = ty;
            seen.stance = target.able ? Stance::Standing : target.stance;
            // The shots go where it is, though: crouched behind a crest, the crest takes them (the year run, C25: 55 of
            // a rifle colonist's 64 shots at a raider crouched behind a rise), so the ground is judged by how it stands now.
            PawnInfo shot = seen;
            shot.stance = target.stance;
            if (seesFrom(options[i], stance, seen, factionOf(pawn)) &&
                shotClearsGround(pawn, fightCentre(options[i].x), fightCentre(options[i].y), options[i].level, stance, shot) &&
                !friendInLine(pawn, fightCentre(options[i].x), fightCentre(options[i].y), options[i].level, stance, seen)) {
                c.fireCell = options[i];
                c.fireStance = stance;
                c.canFire = true;
                return true;
            }
        }
    }
    return false;
}

void FighterSystem::plan(Entity pawn, Fighter& f) {
    ++plans_;
    entt::registry& reg = things_.registry();
    const PawnInfo* selfInfo = info(pawn);
    if (selfInfo == nullptr) {
        return;
    }
    const PawnInfo self = *selfInfo;
    if (f.mode != FightMode::Fight) {
        planGoal(pawn, f, self);
        return;
    }
    see(pawn, f, self);
    const Entity previous = f.target;
    f.target = chooseTarget(pawn, f, self);
    if (f.target != previous && f.target != kNoEntity) {
        f.reactUntil = now() + combat_.reactionSteps(pawn);  // a new target: it takes a moment to react
    }
    const PawnInfo* targetInfo = info(f.target);
    float tx = 0.0f;
    float ty = 0.0f;
    if (targetInfo != nullptr) {
        tx = targetInfo->x;
        ty = targetInfo->y;
        for (const KnownEnemy& k : f.known) {
            if (k.pawn == f.target) {
                tx = k.x;  // where it was last seen, not where it is
                ty = k.y;
            }
        }
    }
    if (huntPlan(pawn, f, self)) {
        return;
    }
    const float range = weaponRange(pawn);

    // The nearest able enemies it knows of are the threats a spot is scored against.
    struct Threat {
        float x, y, d;
        Entity pawn;
    };
    Threat threats[kFightMaxThreats];
    int threatCount = 0;
    int enemiesNear = 0;
    int enemiesPressing = 0;
    const bool turrets = shootsTurrets(pawn);  // one that can't take a turret on keeps to its fight as before
    for (const KnownEnemy& k : f.known) {
        const PawnInfo* p = info(k.pawn);
        if (p == nullptr || !p->able || k.level != self.level || (p->turret && !turrets)) {
            continue;
        }
        const Threat t{k.x, k.y, fightDist(k.x, k.y, self.x, self.y), k.pawn};
        enemiesNear += t.d <= rules_.countRadius ? 1 : 0;
        // An enemy that is itself falling back isn't pressing this fighter.
        const Fighter* theirs = things_.registry().try_get<Fighter>(k.pawn);
        enemiesPressing += t.d <= rules_.countRadius && !(theirs != nullptr && theirs->fallingBack) ? 1 : 0;
        int slot = threatCount < rules_.threats ? threatCount++ : rules_.threats;
        while (slot > 0 && (threats[slot - 1].d > t.d || (threats[slot - 1].d == t.d && threats[slot - 1].pawn > t.pawn))) {
            if (slot < rules_.threats) {
                threats[slot] = threats[slot - 1];
            }
            --slot;
        }
        if (slot < rules_.threats) {
            threats[slot] = t;
        }
    }
    float threatWeight = 0.0f;
    for (int i = 0; i < threatCount; ++i) {
        threatWeight += kFightThreatWeights[i];
    }
    // FleeOnSight (docs/design/focus.md): an enemy it sees now sends it running, for fleeResponseSeconds after the last.
    if (melee_ != nullptr && melee_->responseOf(pawn) == FightResponse::FleeOnSight) {
        for (const KnownEnemy& k : f.known) {
            const PawnInfo* p = info(k.pawn);
            if (p != nullptr && p->able && !p->turret && k.seenAt >= now() - rules_.planEvery &&
                fightDist(k.x, k.y, self.x, self.y) <= rules_.fleeSightRange) {
                f.cowerUntil = std::max(f.cowerUntil, now() + static_cast<int64_t>(std::lround(rules_.fleeResponseSeconds * 30.0f)));
                break;
            }
        }
    }
    const bool scared = panicked(pawn, f);

    // Outnumbered or badly hurt: fall back (game design doc).
    int friendsNear = 0;
    for (const PawnInfo& p : pawns_) {
        if (p.faction == self.faction && p.able && p.fighter && p.level == self.level &&
            fightDist(p.x, p.y, self.x, self.y) <= rules_.countRadius) {
            ++friendsNear;
        }
    }
    // A hurt fighter whose side outnumbers the enemies near as much as being outnumbered means presses on instead (a
    // bruised group of three against one doesn't back off, and the lone one backing off from them left a fight with
    // nobody coming on); one bleeding low still goes to patch.
    const bool overwhelming = static_cast<float>(friendsNear) >= rules_.outnumberedRatio * static_cast<float>(enemiesNear);
    // Team play: friends dropping round it shake it (a bold one takes more of that), unless its side is overwhelming.
    f.fallingBack = f.retreat || now() < f.cowerUntil || (enemiesNear > 0 && !overwhelming && shaken(f, pawn)) ||
                    (enemiesNear > 0 && (static_cast<float>(enemiesNear) >= rules_.outnumberedRatio * static_cast<float>(friendsNear) ||
                                         // Badly hurt, it backs off from enemies that press it, or to patch a bad bleed. When
                                         // every enemy near is backing off too there is nothing to back off from: two hurt
                                         // sides that both fell back stood looking at each other for ever (body-motion.md).
                                         (badlyHurt(pawn) && ((!overwhelming && enemiesPressing > 0) || bleedingLow(pawn)))));
    // With an enemy already at arm's length there is no getting away on foot: it stands and fights (F8).
    if (f.fallingBack && !scared && melee_ != nullptr && threatCount > 0 && threats[0].d <= melee_->reach(pawn) + melee_->rules().standGround) {
        f.fallingBack = false;
    }
    // Skill tiers (sneed 2026-12-04): an amateur or trained melee fighter has little self-preservation: it charges in
    // and keeps at it, hurt or outnumbered (an order to fall back, or a wimp's fright, still holds).
    if (melee_ != nullptr && weaponRange(pawn) <= 0.0f && !f.retreat && now() >= f.cowerUntil) {  // a wimp still runs
        if (const MeleeAiTier* tier = melee_->aiTier(pawn); tier != nullptr && !tier->selfPreservation) {
            f.fallingBack = false;
        }
    }
    // A cornered raider has nowhere left to go: it never backs off again (its last stand, real-time-combat.md).
    if (const Raider* raider = reg.try_get<Raider>(pawn); raider != nullptr && (raider->cornered || raider->frenzied) && !f.retreat) {
        f.fallingBack = false;
    }
    // Team play: its part, from what the friends near it are doing (docs/design/team-play.md).
    chooseRole(pawn, f, self, targetInfo, tx, ty, range);

    // Armed for melee, or a Brawler: it runs at its target instead of taking cover (F8). A drafted
    // one only as far as its leash allows, unless the player ordered the attack.
    // A defender armed for melee doesn't run across open ground at a gunman: it waits in cover (the scoring below, with
    // no range to get into) until the gunman is within `ambushRange`, then charges. In the year run a colonist with a club
    // charged two shotgun raiders from 10 m and was shot down on the way (docs/design/colony-scenario.md).
    // Nor at a lone club or spear far out: in the year run (ninth pass) a colonist with a club ran 20 m from the
    // others to two raiders with clubs and was beaten down, then the next one did the same. It waits with the others and
    // lets the enemy come to their guns.
    // Unless the enemy is at a friend already: then it runs in to help, so two or three beat one (a lone raider with a
    // club beat the colonists one at a time while the others stood off).
    const auto atFriend = [&]() {
        if (fightDist(tx, ty, self.x, self.y) > rules_.helpRange) {
            return false;
        }
        return std::any_of(pawns_.begin(), pawns_.end(), [&](const PawnInfo& p) {
            return p.pawn != pawn && p.faction == self.faction && p.able && !p.animal && !p.turret && p.level == self.level &&
                   fightDist(p.x, p.y, tx, ty) <= rules_.helpReach;
        });
    };
    // The combat profile (real-time-combat.md): colonists hold with the others whether the alarm called them up or the
    // player drafted them; an attack order still sends them.
    const bool frenzy = ResonanceSystem::frenzied(reg, pawn);  // it goes for whoever is nearest with what it has (resonance.md)
    const bool disciplined =
        !frenzy && !reg.all_of<ColonyMech>(pawn) &&  // a machine of the colony waits for nobody (docs/design/binders.md)
        (f.defending || (self.faction == kPlayerFaction ? rules_.colonistsHoldForFriends : rules_.raidersHoldForFriends));
    // A fighter fresh from a swing at the enemy follows it when it runs (sneed: "they move if enemies flee").
    // Pushing (team play), it doesn't wait: the target is hurt, backing off, quiet or a friend is at it.
    const bool lies = disciplined && f.role != TeamRole::Push && f.forcedTarget != f.target && targetInfo != nullptr && targetInfo->able &&
                      !(melee_ != nullptr && f.target != kNoEntity && melee_->engagedRecently(pawn)) &&
                      fightDist(tx, ty, self.x, self.y) > rules_.ambushRange && (weaponRange(f.target) > 0.0f || !atFriend());
    // A cornered raider with no gun goes at them with whatever it has, its fists if nothing (its last stand): an unarmed
    // one used to stop where it first saw a gunman 60 m off and stand there.
    const Raider* lastStand = reg.try_get<Raider>(pawn);
    const bool desperate = lastStand != nullptr && (lastStand->cornered || lastStand->frenzied) && range <= 0.0f && !scared;
    // The player's attack order with nothing to shoot (sneed 2026-12-05): it walks up and hits the target with what it has.
    const bool orderedIn = f.forcedTarget != kNoEntity && f.forcedTarget == f.target && range <= 0.0f;
    if (melee_ != nullptr && targetInfo != nullptr && !f.fallingBack && !lies && (melee_->charges(pawn) || desperate || orderedIn || (frenzy && range <= 0.0f))) {
        const CellPos targetCell = cellOf(Position{tx, ty, targetInfo->level});
        const CellPos goal = chargeGoal(pawn, self, targetCell, tx, ty);  // round to the far side of a friend at it
        if (frenzy || f.leash <= 0.0f || f.forcedTarget == f.target ||
            fightDist(fightCentre(goal.x), fightCentre(goal.y), fightCentre(f.anchor.x), fightCentre(f.anchor.y)) <=
                f.leash + melee_->reach(pawn) + 1.0f) {
            planCharge(pawn, f, goal);
            return;
        }
    }

    // Nothing to fear and nobody to shoot: stay put.
    const CellPos at = cellOf(Position{self.x, self.y, self.level});
    if (threatCount == 0 && targetInfo == nullptr) {
        // A raider with nowhere to go (a cornered one, or one whose squad is gone) hunts the nearest enemy still on its
        // feet instead of standing about for ever: the Debug battle's last two stood 33 m apart, neither in the other's
        // sight, until the battle timed out. RimWorld's raiders always know where the colonists are.
        if (!f.moveOrdered && !f.hasGoal && f.mode == FightMode::Fight && f.alert == Alert::Alerted && reg.all_of<Raider>(pawn)) {
            const PawnInfo* nearest = nullptr;
            float bestD = 0.0f;
            for (const PawnInfo& p : pawns_) {
                if (p.faction == self.faction || p.animal || p.apart != self.apart || !p.able || p.level != self.level) {
                    continue;
                }
                const float d = fightDist(p.x, p.y, self.x, self.y);
                if (nearest == nullptr || d < bestD) {
                    nearest = &p;
                    bestD = d;
                }
            }
            if (nearest != nullptr) {
                const CellPos there = cellOf(Position{nearest->x, nearest->y, nearest->level});
                // (Re-pathed only once the quarry has moved a few metres from where it was headed.)
                if (f.hasSpot && f.walk != 0 && std::abs(f.spot.x - there.x) + std::abs(f.spot.y - there.y) <= 3) {
                    return;
                }
                if (map_.regions().canReach(at, there)) {
                    setCourse(pawn, f, at, there);
                    return;
                }
            }
        }
        // A raider heads for its squad's target (F6); everyone else stays put or keeps to its order.
        const bool heads = f.moveOrdered || f.hasGoal;
        if (!f.hasSpot || heads) {
            setCourse(pawn, f, at, f.moveOrdered ? f.anchor : f.hasGoal ? f.goal : at);
        }
        return;
    }

    // A shooter with an enemy at arm's length that is as fast as it is stands where it is and shoots: running to a better
    // spot with a wolf on its heels only gets it bitten in the back (found by the year run, docs/design/colony-scenario.md).
    // A slower enemy (a boar) is still kited from spot to spot.
    const auto runSpeed = [&](Entity e) {
        const Thing* thing = reg.try_get<Thing>(e);
        return thing != nullptr ? things_.defs().get(thing->def).number("stats.moveSpeed", 0.0) : 0.0;
    };
    if (melee_ != nullptr && targetInfo != nullptr && range > 0.0f && threatCount > 0 &&
        threats[0].d <= melee_->reach(pawn) + melee_->rules().standGround && runSpeed(threats[0].pawn) >= runSpeed(pawn)) {
        Candidate here;
        here.cell = at;
        here.fireCell = at;
        if (fireOption(pawn, at, *targetInfo, range, tx, ty, here)) {
            const bool moved = !f.hasSpot || f.spot != at;
            f.hasSpot = true;
            f.spot = at;
            f.fireCell = here.fireCell;
            f.fireStance = here.fireStance;
            f.canFire = here.canFire;
            if (moved && f.walk != 0) {
                stop(pawn, f);
            }
            if (cellOf(reg.get<Position>(pawn)) != f.spot && !(fightAdjacent(cellOf(reg.get<Position>(pawn)), f.spot) && cellOf(reg.get<Position>(pawn)) == f.fireCell)) {
                walkToSpot(pawn, f);
            }
            return;
        }
    }

    // Where to look: around the pawn, or around the anchor when it is held there and far from it.
    const bool leashed = f.leash > 0.0f;
    CellPos centre = at;
    if (leashed && fightDist(fightCentre(at.x), fightCentre(at.y), fightCentre(f.anchor.x), fightCentre(f.anchor.y)) > f.leash) {
        centre = f.anchor;
    }
    const int radius = static_cast<int>(rules_.searchRadius);
    const float radius2 = rules_.searchRadius * rules_.searchRadius;
    Cover& cover = map_.cover();
    Regions& regions = map_.regions();

    // Friends' spots near enough to matter: one fighter to a cell, and some room between them.
    friendSpots_.clear();
    const int reach = radius + static_cast<int>(rules_.crowdRadius) + 2;
    const auto fighters = reg.view<const Fighter>();
    for (const PawnInfo& p : pawns_) {
        if (p.fighter && p.pawn != pawn && p.faction == self.faction) {
            const Fighter& other = fighters.get<const Fighter>(p.pawn);
            const CellPos spot = other.hasSpot ? other.spot : cellOf(Position{p.x, p.y, p.level});
            if (std::abs(spot.x - centre.x) <= reach && std::abs(spot.y - centre.y) <= reach) {
                friendSpots_.push_back(spot);
            }
        }
    }

    // How crowded each cell in the search is: every friend's spot adds to the cells round it.
    const int across = 2 * radius + 1;
    crowd_.assign(static_cast<size_t>(across * across), 0.0f);
    takenSpots_.assign(crowd_.size(), 0);
    const int crowdCells = static_cast<int>(std::ceil(rules_.crowdRadius));
    for (const CellPos& fr : friendSpots_) {
        const int ox = fr.x - centre.x + radius;
        const int oy = fr.y - centre.y + radius;
        for (int y = std::max(0, oy - crowdCells); y <= std::min(across - 1, oy + crowdCells); ++y) {
            for (int x = std::max(0, ox - crowdCells); x <= std::min(across - 1, ox + crowdCells); ++x) {
                const size_t i = static_cast<size_t>(y * across + x);
                if (x == ox && y == oy && fr.level == centre.level) {
                    takenSpots_[i] = 1;
                    continue;
                }
                const float d = fightDist(fightCentre(centre.x + x - radius), fightCentre(centre.y + y - radius), fightCentre(fr.x), fightCentre(fr.y));
                if (d < rules_.crowdRadius) {
                    crowd_[i] += (rules_.crowdRadius - d) / rules_.crowdRadius;
                }
            }
        }
    }
    const uint32_t myGroup = regions.groupAt(at);
    const float crouched = bodyHeight(Stance::Crouching);

    // Team play: the part's own terms, and a fighter under close fire minds cover more (a bold one less).
    const TeamTerms team = teamTerms(pawn, f, targetInfo, tx, ty);
    const float headDown =
        now() < f.suppressedUntil ? 1.0f + (rules_.suppressedCover - 1.0f) * (1.0f - aggression(pawn)) : 1.0f;
    candidates_.clear();
    for (int dy = -radius; dy <= radius; ++dy) {
        for (int dx = -radius; dx <= radius; ++dx) {
            if (static_cast<float>(dx * dx + dy * dy) > radius2) {
                continue;
            }
            const CellPos c{centre.x + dx, centre.y + dy, centre.level};
            const size_t local = static_cast<size_t>((dy + radius) * across + dx + radius);
            if (takenSpots_[local] != 0 || !map_.walkable(c) || map_.obstacleDm(c) > 0 || map_.isDoor(c)) {
                continue;
            }
            if (defense_ != nullptr && defense_->avoidsCell(self.faction, c)) {
                continue;  // a trap it knows of
            }
            const float cx = fightCentre(c.x);
            const float cy = fightCentre(c.y);
            if (leashed && fightDist(cx, cy, fightCentre(f.anchor.x), fightCentre(f.anchor.y)) > f.leash) {
                continue;
            }
            const float crowd = crowd_[local];
            if (myGroup == kNoGroup || regions.groupAt(c) != myGroup) {
                continue;  // it can't get there
            }
            Candidate cand;
            cand.cell = c;
            float s = 0.0f;
            if (threatCount > 0) {
                float covered = 0.0f;
                const uint8_t* around = cover.around(c);
                if (around != nullptr && std::any_of(around, around + kDir8Count, [](uint8_t dm) { return dm != 0; })) {
                    for (int i = 0; i < threatCount; ++i) {
                        if (threats[i].x != cx || threats[i].y != cy) {  // (Cover::coverAgainst, crouched)
                            const uint8_t dm = around[static_cast<size_t>(dir8Toward(threats[i].x - cx, threats[i].y - cy))];
                            covered += kFightThreatWeights[i] * std::min(1.0f, static_cast<float>(dm) * 0.1f / crouched);
                        }
                    }
                }
                // Falling back hurt, cover counts double: it gets out of the line of fire first, not just far away.
                s += (f.fallingBack ? 2.0f : 1.0f) * headDown * rules_.coverWeight * covered / threatWeight;
            }
            s -= rules_.travelWeight * fightDist(cx, cy, self.x, self.y);
            s -= rules_.crowdWeight * crowd;
            if (targetInfo != nullptr && range > 0.0f) {  // without a gun there is no range to get into (F8)
                const float dt = fightDist(cx, cy, tx, ty);
                if (dt > range) {
                    s -= rules_.rangeWeight * (dt - range);
                }
                if (dt < rules_.tooClose) {
                    s -= rules_.rangeWeight * (rules_.tooClose - dt);
                }
                if (f.advances && !f.fallingBack && dt > range * 0.7f) {
                    s -= rules_.advanceWeight * (dt - range * 0.7f);
                }
            }
            if (f.fallingBack) {
                float nearest = kFightFallBackCap;
                for (int i = 0; i < threatCount; ++i) {
                    nearest = std::min(nearest, fightDist(cx, cy, threats[i].x, threats[i].y));
                }
                s += rules_.fallBackWeight * nearest;
            }
            if (f.hasSpot && c == f.spot) {
                s += rules_.stayBonus + (f.walk != 0 ? rules_.walkStayBonus : 0.0f);  // more once on its way there
            }
            if (team.role != TeamRole::None && range > 0.0f) {
                s += teamScore(team, f, c, cx, cy);
            }
            cand.score = s;
            cand.fireCell = c;
            candidates_.push_back(cand);
        }
    }
    if (candidates_.empty()) {
        return;  // nowhere better to be: keep the old plan
    }

    // The walk is the straight line in the quick score. For the best of them it is worked out properly: up a
    // steep slope or on soft ground it takes longer, and a hurt pawn is slow everywhere, so it
    // prefers a spot close by on level ground.
    const size_t pool = std::min(candidates_.size(), static_cast<size_t>(rules_.refine) * kFightEffortPool);
    std::partial_sort(candidates_.begin(), candidates_.begin() + static_cast<std::ptrdiff_t>(pool), candidates_.end(),
                      [](const Candidate& a, const Candidate& b) { return fightBetter(a, b); });
    const Health* hurt = reg.try_get<Health>(pawn);
    const float walkShare = std::max(hurt != nullptr ? hurt->movingFactor : 1.0f, rules_.minWalkShare);
    for (size_t i = 0; i < pool; ++i) {
        Candidate& cand = candidates_[i];
        const float cx = fightCentre(cand.cell.x);
        const float cy = fightCentre(cand.cell.y);
        const float effort = walkEffort(map_, self.x, self.y, cx, cy) / walkShare;
        cand.score += rules_.travelWeight * (fightDist(cx, cy, self.x, self.y) - effort);
    }

    // The best few by that score get the line of sight checks: can the threats see it
    // crouched, and can it shoot the target from there.
    const size_t refine = std::min(pool, static_cast<size_t>(rules_.refine));
    std::partial_sort(candidates_.begin(), candidates_.begin() + static_cast<std::ptrdiff_t>(refine), candidates_.end(),
                      [](const Candidate& a, const Candidate& b) { return fightBetter(a, b); });
    const float exposedWeight = rules_.exposedWeight * (team.role == TeamRole::Push ? rules_.pushExposed : 1.0f);
    for (size_t i = 0; i < refine; ++i) {
        Candidate& cand = candidates_[i];
        if (threatCount > 0) {
            float exposed = 0.0f;
            const Viewpoint low = Viewpoint::at(cand.cell, Stance::Crouching);
            for (int t = 0; t < threatCount; ++t) {
                ++sightChecks_;
                if (cover.lineOfSight(Viewpoint{threats[t].x, threats[t].y, self.level, Stance::Standing}, low)) {
                    exposed += kFightThreatWeights[t];
                }
            }
            cand.score -= exposedWeight * exposed / threatWeight;
        }
        if (targetInfo != nullptr) {
            if (fireOption(pawn, cand.cell, *targetInfo, range, tx, ty, cand)) {
                cand.score -= (cand.fireStance == Stance::Standing ? rules_.standPenalty : 0.0f) +
                              (cand.fireCell != cand.cell ? rules_.stepOutPenalty : 0.0f);
            } else {
                cand.score -= f.fallingBack ? 1.0f : rules_.noShotWeight + (team.role == TeamRole::Suppress ? rules_.suppressNoShot : 0.0f);
            }
        }
    }
    Candidate best = *std::min_element(candidates_.begin(), candidates_.begin() + static_cast<std::ptrdiff_t>(refine),
                                       [](const Candidate& a, const Candidate& b) { return fightBetter(a, b); });
    // None of the best few has a shot (all behind the same crest or wall): the quick score knows nothing of shots, so the
    // best few are the cells round where it stands, and it stayed there for good. In the year run a rifle colonist held a
    // spot behind a rise for hours with a raider 23 m away (C25). It looks further: the other cells in score order, spread
    // out (none within kFightShotSearchGap of one already found without a shot), up to kFightShotSearch of them.
    if (!best.canFire && targetInfo != nullptr && range > 0.0f && !f.fallingBack && candidates_.size() > refine) {
        std::sort(candidates_.begin() + static_cast<std::ptrdiff_t>(refine), candidates_.end(),
                  [](const Candidate& a, const Candidate& b) { return fightBetter(a, b); });
        shotless_.clear();
        for (size_t i = 0; i < refine; ++i) {
            shotless_.push_back(candidates_[i].cell);
        }
        int looked = 0;
        for (size_t i = refine; i < candidates_.size() && looked < kFightShotSearch; ++i) {
            Candidate& cand = candidates_[i];
            if (cand.score <= best.score) {
                break;  // even with a shot and in cover it would be worse: the rest are worse still
            }
            const bool near = std::any_of(shotless_.begin(), shotless_.end(), [&](const CellPos& c) {
                return std::abs(c.x - cand.cell.x) < kFightShotSearchGap && std::abs(c.y - cand.cell.y) < kFightShotSearchGap;
            });
            if (near || fightDist(fightCentre(cand.cell.x), fightCentre(cand.cell.y), tx, ty) > range) {
                continue;
            }
            ++looked;
            if (!fireOption(pawn, cand.cell, *targetInfo, range, tx, ty, cand)) {
                shotless_.push_back(cand.cell);
                continue;
            }
            cand.score -= (cand.fireStance == Stance::Standing ? rules_.standPenalty : 0.0f) +
                          (cand.fireCell != cand.cell ? rules_.stepOutPenalty : 0.0f);
            if (threatCount > 0) {
                float exposed = 0.0f;
                const Viewpoint low = Viewpoint::at(cand.cell, Stance::Crouching);
                for (int t = 0; t < threatCount; ++t) {
                    ++sightChecks_;
                    if (cover.lineOfSight(Viewpoint{threats[t].x, threats[t].y, self.level, Stance::Standing}, low)) {
                        exposed += kFightThreatWeights[t];
                    }
                }
                cand.score -= rules_.exposedWeight * exposed / threatWeight;
            }
            if (fightBetter(cand, best)) {
                best = cand;
            }
            break;  // the first with a shot is the best of those with one (or near enough)
        }
    }
    // An advancing fighter with no spot in reach from which it can shoot, and its target out of range from the best of
    // them: scoring cells within 10 m can't see round a cliff or a wall, so it follows its squad's way to the colony
    // instead of settling where it is.
    if (f.advances && f.hasGoal && !f.fallingBack && targetInfo != nullptr && range > 0.0f && !best.canFire &&
        fightDist(fightCentre(best.cell.x), fightCentre(best.cell.y), tx, ty) > range) {
        setCourse(pawn, f, at, f.goal);
        return;
    }
    // Held up on the way (others in a narrow place): a new spot would start the walk again, and the movement's count of
    // steps held up with it, so the pawn would never get to walk through the others or give up. Keep the old one.
    const Mover* walking = reg.try_get<Mover>(pawn);
    if (f.walk != 0 && f.hasSpot && best.cell != f.spot && walking != nullptr && walking->heldSteps >= kFightHeldKeep &&
        std::find(friendSpots_.begin(), friendSpots_.end(), f.spot) == friendSpots_.end()) {
        return;
    }
    const bool moved = !f.hasSpot || best.cell != f.spot;
    f.hasSpot = true;
    f.spot = best.cell;
    f.fireCell = best.fireCell;
    f.fireStance = best.fireStance;
    f.canFire = best.canFire;
    if (moved) {
        if (f.walk != 0) {
            stop(pawn, f);
        }
        const CellPos here = cellOf(reg.get<Position>(pawn));
        if (here != f.spot && !(fightAdjacent(here, f.spot) && here == f.fireCell)) {
            walkToSpot(pawn, f);
        }
    }
}

// Heads for `goal` with no spot to shoot from, unless it is there or on its way already.
void FighterSystem::setCourse(Entity pawn, Fighter& f, CellPos at, CellPos goal) {
    if (f.hasSpot && f.spot == goal && (f.walk != 0 || at == goal)) {
        return;
    }
    f.hasSpot = true;
    f.spot = goal;
    f.fireCell = goal;
    f.canFire = false;
    if (f.walk != 0) {
        stop(pawn, f);
    }
    if (goal != at) {
        walkToSpot(pawn, f);
    }
}

// Shelter and Flee (F6): no enemies, no shots, just the nearest free cell to the goal (a shelter
// room, the way off the map).
void FighterSystem::planGoal(Entity pawn, Fighter& f, const PawnInfo& self) {
    f.known.clear();
    f.target = kNoEntity;
    f.forcedTarget = kNoEntity;
    f.canFire = false;
    f.fallingBack = false;
    const CellPos at = cellOf(Position{self.x, self.y, self.level});
    const CellPos goal = f.hasGoal ? f.goal : at;
    const auto nearGoal = [&](CellPos c) { return c.level == goal.level && std::abs(c.x - goal.x) <= kGoalSlack && std::abs(c.y - goal.y) <= kGoalSlack; };
    if (f.hasSpot && nearGoal(f.spot) && (f.walk != 0 || at == f.spot)) {
        return;
    }
    entt::registry& reg = things_.registry();
    friendSpots_.clear();
    for (const PawnInfo& p : pawns_) {
        if (p.fighter && p.pawn != pawn && p.faction == self.faction) {
            const Fighter& other = reg.get<Fighter>(p.pawn);
            if (other.hasSpot && nearGoal(other.spot)) {
                friendSpots_.push_back(other.spot);
            }
        }
    }
    // Rings out from the goal: the first free cell it can reach.
    Regions& regions = map_.regions();
    bool found = false;
    CellPos best = goal;
    for (int r = 0; r <= kGoalSlack && !found; ++r) {
        for (int dy = -r; dy <= r && !found; ++dy) {
            for (int dx = -r; dx <= r; ++dx) {
                if (std::max(std::abs(dx), std::abs(dy)) != r) {
                    continue;
                }
                const CellPos c{goal.x + dx, goal.y + dy, goal.level};
                if (!map_.walkable(c) || map_.obstacleDm(c) > 0 || map_.isDoor(c) ||
                    std::find(friendSpots_.begin(), friendSpots_.end(), c) != friendSpots_.end() || !regions.canReach(at, c) ||
                    (defense_ != nullptr && defense_->avoidsCell(self.faction, c))) {
                    continue;
                }
                best = c;
                found = true;
                break;
            }
        }
    }
    if (!found) {
        return;  // nowhere free: keep the old plan, try again next time
    }
    if (f.walk != 0) {
        stop(pawn, f);
    }
    f.hasSpot = true;
    f.spot = best;
    f.fireCell = best;
    if (best != at) {
        walkToSpot(pawn, f);
    }
}

// Several weapons (P1): a fighter with more than one picks by the distance to its target: a melee weapon
// when it is at arm's length, a sidearm in the middle distance, the rifle beyond. The weapon in its hands
// keeps its band a little longer (switchMargin) so a target on the edge does not make it flip back and forth,
// and a gun that can't reach is passed over. A switch takes a while (CombatRules weaponSwitchSteps), in which it
// neither shoots nor swings.
void FighterSystem::chooseWeapon(Entity pawn, const Fighter& f) {
    entt::registry& reg = things_.registry();
    const Gear* gear = reg.try_get<Gear>(pawn);
    if (gear == nullptr || gear->stowed.empty() || combat_.switching(pawn)) {
        return;
    }
    const PawnInfo* self = info(pawn);
    const PawnInfo* target = info(f.target);
    if (self == nullptr || target == nullptr || !target->able || target->level != self->level) {
        return;
    }
    const float d = fightDist(self->x, self->y, target->x, target->y);
    WeaponSlot hands = WeaponSlot::Primary;
    const bool armed = combat_.handsSlot(pawn, hands);
    const float meleeBand = rules_.switchMeleeRange + (armed && hands == WeaponSlot::Melee ? rules_.switchMargin : 0.0f);
    const float sidearmBand = rules_.switchSidearmRange + (armed && hands == WeaponSlot::Sidearm ? rules_.switchMargin : 0.0f);
    static constexpr WeaponSlot kClose[kWeaponSlotCount] = {WeaponSlot::Melee, WeaponSlot::Sidearm, WeaponSlot::Primary};
    static constexpr WeaponSlot kMiddle[kWeaponSlotCount] = {WeaponSlot::Sidearm, WeaponSlot::Primary, WeaponSlot::Melee};
    static constexpr WeaponSlot kFar[kWeaponSlotCount] = {WeaponSlot::Primary, WeaponSlot::Sidearm, WeaponSlot::Melee};
    const WeaponSlot* order = d <= meleeBand ? kClose : d <= sidearmBand ? kMiddle : kFar;

    const auto reach = [&](Entity item) {
        if (combat_.outOfAmmo(pawn, item)) {
            return 0.0f;
        }
        const DefId def = reg.get<Thing>(item).def;
        const WeaponMods* mods = reg.try_get<WeaponMods>(item);
        return def.value < range_.size() ? range_[def.value] * (mods != nullptr ? mods->range : 1.0f) : 0.0f;
    };
    bool found = false;
    WeaponSlot pick = WeaponSlot::Primary;
    for (int i = 0; i < kWeaponSlotCount && !found; ++i) {
        const Entity item = combat_.weaponIn(pawn, order[i]);
        if (item != kNoEntity && (order[i] == WeaponSlot::Melee || reach(item) >= d)) {
            pick = order[i];
            found = true;
        }
    }
    if (!found) {
        // Nothing reaches: keep a gun already in the hands, else take the one that reaches furthest.
        if (armed && hands != WeaponSlot::Melee && !combat_.outOfAmmo(pawn)) {
            return;
        }
        float best = 0.0f;
        for (int i = 0; i < kWeaponSlotCount; ++i) {
            const Entity item = combat_.weaponIn(pawn, order[i]);
            if (item != kNoEntity && order[i] != WeaponSlot::Melee && reach(item) > best) {
                best = reach(item);
                pick = order[i];
                found = true;
            }
        }
        if (!found) {
            return;
        }
    }
    if (!armed || hands != pick) {
        combat_.switchWeapon(pawn, pick);
    }
}

void FighterSystem::act(Entity pawn, Fighter& f) {
    entt::registry& reg = things_.registry();
    Mover& mover = reg.get<Mover>(pawn);
    const Position& pos = reg.get<Position>(pawn);
    const CellPos here = cellOf(pos);
    const Shooter* shooter = reg.try_get<Shooter>(pawn);
    const ShotPhase phase = shooter != nullptr ? shooter->phase : ShotPhase::Ready;
    if (phase == ShotPhase::Aiming && shooter->target != kNoEntity) {
        // Fighters step round each other now (docs/design/focus.md): a friend that came into the line while it aimed
        // ends the shot; it lines up again.
        const PawnInfo* aimedAt = info(shooter->target);
        if (aimedAt != nullptr && friendInLine(pawn, pos.x, pos.y, pos.level, reg.get<Posture>(pawn).stance, *aimedAt)) {
            combat_.cancelAim(pawn);
            f.nextPlan = std::min(f.nextPlan, now() + 1);
            return;
        }
    }
    if (phase == ShotPhase::Aiming && f.walk == 1 && (f.mode == FightMode::Flee || f.retreat)) {
        // Running for the edge, or its squad falls back: it doesn't stand there for seconds more to line up a shot.
        combat_.cancelAim(pawn);
    } else if (phase == ShotPhase::Aiming || phase == ShotPhase::Firing) {
        return;  // holds still and exposed until the burst is out, even if the plan has moved on
    }
    if (explosives_ != nullptr && explosives_->throwing(pawn)) {
        return;  // and the same through a throw's wind-up
    }
    chooseWeapon(pawn, f);
    if (meleeAct(pawn, f)) {
        return;  // swinging, or an enemy in reach to swing at (F8)
    }
    if (backpedal(pawn, f)) {
        return;  // backing off from one rushing in hand to hand, shooting as it goes
    }
    if (shootMachine(pawn, f, phase)) {
        return;  // a guard robot or a drone nearer than the enemy it is after (robots.md)
    }

    // Walking to the spot: upright, not shooting.
    if (f.walk == 1) {
        const PathStatus status = pathfinder_.status(f.path);
        if (status == PathStatus::Queued) {
            return;
        }
        std::vector<CellPos> route;
        const bool found = pathfinder_.takePath(f.path, route);
        f.path = PathTicket{};
        if (!found) {
            f.walk = 0;
            f.hasSpot = false;
            f.nextPlan = std::min(f.nextPlan, now() + 1);
            return;
        }
        smoothPath(map_, pos.x, pos.y, route, pos.level);
        if (defense_ != nullptr) {
            defense_->detour(factionOf(pawn), pos.x, pos.y, route);
        }
        mover.walkTo(pos.x, pos.y, std::move(route));
        f.walk = 2;
        if (now() >= f.nextPlan && f.mode == FightMode::Fight) {
            f.nextPlan = now() + rules_.planEvery / 2;  // its plan waited for this path (awaitsPath): it goes a little way first
        }
        combat_.setStance(pawn, Stance::Standing);
        return;
    }
    if (f.walk == 2) {
        if (mover.gaveUp) {
            mover.gaveUp = false;
            if (f.repaths >= kFightMaxRepaths) {
                f.walk = 0;
                f.hasSpot = false;
                f.nextPlan = std::min(f.nextPlan, now() + 1);
                return;
            }
            ++f.repaths;
            f.path = pathfinder_.request(here, f.spot, avoidFor(pawn));
            f.walk = 1;
            return;
        }
        if (!mover.arrived()) {
            combat_.setStance(pawn, Stance::Standing);
            return;
        }
        f.walk = 0;
    }
    if (!f.hasSpot || !mover.arrived()) {
        return;  // a step out or back is under way
    }
    if (here != f.spot && here != f.fireCell) {
        walkToSpot(pawn, f);  // pushed off its place
        return;
    }

    const PawnInfo* target = info(f.target);
    const bool canShoot = target != nullptr && f.canFire && !panicked(pawn, f);
    if (canShoot && phase == ShotPhase::Reloading &&
        static_cast<float>(combat_.roundsLeft(pawn)) >= rules_.reloadBelow * static_cast<float>(combat_.reloadTarget(pawn)) &&
        combat_.stopReload(pawn)) {
        return;  // shells loaded one at a time: enough of them in, and there is something to shoot at
    }
    if (canShoot && phase == ShotPhase::Ready && now() >= f.reactUntil) {
        if (here != f.fireCell) {
            stepTo(pawn, f.fireCell);  // lean out round the corner
            return;
        }
        combat_.setStance(pawn, f.fireStance);
        ++sightChecks_;
        // Checked from the middle of its cell, as the plan checked it: from where it happens to stand in the cell a
        // steep slope can hide what the middle sees, and the plan and this check then disagreed for good: a colonist
        // 6 m from a raider uphill held its fire for ten minutes with a shot planned at every plan (the year run, C25).
        Viewpoint eye = Viewpoint::at(here, f.fireStance);
        eye.side = sideOf(pawn);
        const Viewpoint targetEye{target->x, target->y, target->level, target->able ? Stance::Standing : target->stance, target->lift};
        const bool sees = map_.cover().lineOfSight(eye, targetEye);
        // Hidden only by smoke (sneed 2026-12-10: "pawns cannot see through it so they have to guess to shoot"): it fires
        // blind at where it last saw the target, give or take.
        const bool blind = !sees && map_.cover().lineOfSight(eye, targetEye, true);
        // The shot goes at the target as it stands now: crouched behind the crest, the crest is its cover.
        if ((sees || blind) && fightDist(pos.x, pos.y, target->x, target->y) <= weaponRange(pawn) &&
            shotClearsGround(pawn, fightCentre(here.x), fightCentre(here.y), here.level, f.fireStance, *target) &&
            !friendInLine(pawn, pos.x, pos.y, here.level, f.fireStance, *target) &&
            (sees ? fireAt(pawn, *target) : fireBlind(pawn, f, *target))) {
            return;
        }
        f.nextPlan = std::min(f.nextPlan, now() + 1);  // the shot isn't there any more: think again
    }
    // Between shots: back into cover, crouched. Stays out if the next shot is close.
    if (here != f.spot) {
        if (!canShoot || combat_.shotReadyIn(pawn) > rules_.stepBackBelow) {
            stepTo(pawn, f.spot);
        }
        return;
    }
    // Crouched behind cover with a gun; a blade (or bare hands) waits on its feet, its guard and stance up (PC 2026-11-28:
    // a drafted swordsman between blows crouched like a rifleman, and the drawn guard and ready stance went with it).
    combat_.setStance(pawn, f.known.empty() || weaponRange(pawn) <= 0.0f ? Stance::Standing : Stance::Crouching);
    if (phase == ShotPhase::Ready || phase == ShotPhase::Cooling) {
        tacticalReload(pawn, f, canShoot);
    }
}

// A gunman an enemy without a gun is rushing (sneed 2026-11-18, lock-on.md): between its shots it steps back away from
// it, and fires at it from where it stands as soon as its gun is ready, instead of walking out to its firing cell. Close
// enough to hit (switchMeleeRange) it takes up its melee weapon if it has one (chooseWeapon), and meleeAct fights.
bool FighterSystem::backpedal(Entity pawn, Fighter& f) {
    if (f.mode != FightMode::Fight || panicked(pawn, f) || weaponRange(pawn) <= 0.0f || combat_.rollLocked(pawn)) {
        return false;
    }
    if (combat_.motion().moving(pawn)) {
        return rules_.backpedalRange > 0.0f;  // a step under way: nothing else meanwhile
    }
    const PawnInfo* self = info(pawn);
    if (self == nullptr) {
        return false;
    }
    const PawnInfo* rusher = nullptr;
    float nearest = rules_.backpedalRange;
    for (const PawnInfo& p : pawns_) {
        if (p.pawn == pawn || !p.able || p.turret || p.faction == self->faction || p.level != self->level) {
            continue;
        }
        const float d = fightDist(p.x, p.y, self->x, self->y);
        if (d <= nearest && weaponRange(p.pawn) <= 0.0f && std::find_if(f.known.begin(), f.known.end(), [&](const KnownEnemy& k) { return k.pawn == p.pawn; }) != f.known.end()) {
            nearest = d;
            rusher = &p;
        }
    }
    if (rusher == nullptr) {
        return false;
    }
    if (combat_.shotReadyIn(pawn) <= 0 && now() >= f.reactUntil) {
        combat_.setStance(pawn, Stance::Standing);
        const Position& pos = things_.registry().get<Position>(pawn);
        const Viewpoint eye{pos.x, pos.y, pos.level, Stance::Standing, 0.0f, sideOf(pawn)};
        if (map_.cover().lineOfSight(eye, Viewpoint{rusher->x, rusher->y, rusher->level, rusher->stance, rusher->lift}) &&
            !friendInLine(pawn, pos.x, pos.y, pos.level, Stance::Standing, *rusher) && fireAt(pawn, *rusher)) {
            return true;
        }
        return false;
    }
    float dx = self->x - rusher->x;
    float dy = self->y - rusher->y;
    const float len = std::sqrt(dx * dx + dy * dy);
    if (len < 1e-4f) {
        return false;
    }
    dx /= len;
    dy /= len;
    if (!combat_.motion().push(pawn, dx, dy, rules_.backpedalMetres, rules_.backpedalSteps)) {
        return false;
    }
    combat_.setStance(pawn, Stance::Standing);
    f.nextPlan = std::max(f.nextPlan, now() + rules_.backpedalSteps);  // thinks again once it has stepped
    return true;
}

bool FighterSystem::shootsTurrets(Entity pawn) const {
    return weaponRange(pawn) > 0.0f && (melee_ == nullptr || !melee_->charges(pawn));
}

// Fires an aimed shot at the target: a pawn by its own aim point, a turret at its middle.
bool FighterSystem::fireAt(Entity pawn, const PawnInfo& target) {
    if (!target.turret) {
        return combat_.shoot(pawn, target.pawn, 0.0f, 0.0f, 0.0f, false);
    }
    float muzzle = 0.0f;
    float aim = 0.0f;
    combat_.shotHeights(target.pawn, target.stance, muzzle, aim);
    return combat_.shoot(pawn, kNoEntity, target.x, target.y, map_.heightAt(target.x, target.y, Map::footLevel(target.level)) + aim, false);
}

// A guard robot or gun drone of the other side in range and in sight, nearer than the enemy it is after (or with none to
// shoot): it stops where it is and shoots that. Its blades and bare hands leave machines alone.
bool FighterSystem::shootMachine(Entity pawn, Fighter& f, ShotPhase phase) {
    if (!machines_ || phase != ShotPhase::Ready || (now() + static_cast<int64_t>(entt::to_integral(pawn))) % 6 != 0 || panicked(pawn, f)) {
        return false;
    }
    const float range = weaponRange(pawn);
    if (range <= 0.0f || !shootsTurrets(pawn)) {
        return false;
    }
    entt::registry& reg = things_.registry();
    const Position pos = reg.get<Position>(pawn);
    float reach = range;
    if (const PawnInfo* target = info(f.target); target != nullptr && target->able && f.canFire) {
        reach = std::min(reach, fightDist(pos.x, pos.y, target->x, target->y));
    }
    FighterMachine machine;
    if (pos.level != 0 || !machines_(sideOf(pawn), pos.x, pos.y, reach, machine)) {
        return false;
    }
    ++sightChecks_;
    if (machine.height < 3.0f && !map_.cover().lineOfSight(Viewpoint{pos.x, pos.y, pos.level, Stance::Standing, 0.0f, sideOf(pawn)},
                                                           Viewpoint{machine.x, machine.y, 0, Stance::Standing})) {
        return false;
    }
    stop(pawn, f);
    f.hasSpot = false;
    f.nextPlan = std::max(f.nextPlan, now() + 6);
    combat_.setStance(pawn, Stance::Standing);
    return combat_.shoot(pawn, kNoEntity, machine.x, machine.y, machine.z, false);
}

// A shot into smoke (docs/design/gas.md "Smoke screens"): at the spot the target was last seen, off by up to kFightBlindMissM
// plus kFightBlindDriftM for each second since (it may have moved), at chest height. The bullet hits whoever is in its way.
bool FighterSystem::fireBlind(Entity pawn, const Fighter& f, const PawnInfo& target) {
    float x = target.x;
    float y = target.y;
    int64_t seenAt = now();
    for (const KnownEnemy& k : f.known) {
        if (k.pawn == target.pawn) {
            x = k.x;
            y = k.y;
            seenAt = k.seenAt;
            break;
        }
    }
    const float since = static_cast<float>(std::max<int64_t>(0, now() - seenAt));
    const float miss = std::min(kFightBlindMaxM, kFightBlindMissM + kFightBlindDriftM * since);
    Rng rng(splitMix64(seed_ ^ (static_cast<uint64_t>(now()) << 21) ^ (uint64_t{entt::to_integral(pawn)} * 0x9E3779B97F4A7C15ULL) ^ 0xB11DULL));
    // A random point in the circle (no trigonometry, so every platform agrees).
    float ox = 0.0f;
    float oy = 0.0f;
    for (int tries = 0; tries < 8; ++tries) {
        ox = rng.unit() * 2.0f - 1.0f;
        oy = rng.unit() * 2.0f - 1.0f;
        if (ox * ox + oy * oy <= 1.0f) {
            break;
        }
    }
    x += ox * miss;
    y += oy * miss;
    if (!map_.inBounds(CellPos{static_cast<int>(std::floor(x)), static_cast<int>(std::floor(y)), target.level})) {
        return false;
    }
    float muzzle = 0.0f;
    float aim = 0.0f;
    combat_.shotHeights(target.pawn, target.stance, muzzle, aim);
    ++blindShots_;
    return combat_.shoot(pawn, kNoEntity, x, y, map_.heightAt(x, y, Map::footLevel(target.level)) + aim, false);
}

// A charge (F8): the spot is the cell the target was last seen in, walked to by the usual path. Once
// the target is in reach meleeAct takes over.
void FighterSystem::planCharge(Entity pawn, Fighter& f, CellPos goal) {
    f.canFire = false;
    f.fireStance = Stance::Standing;
    const bool moved = !f.hasSpot || f.spot != goal;
    f.hasSpot = true;
    f.spot = goal;
    f.fireCell = goal;
    if (!moved) {
        return;
    }
    if (f.walk != 0) {
        // Keeps running along the old route while the pathfinder works out the new one, so a chase
        // doesn't stop each time the target moves.
        if (f.walk == 1) {
            pathfinder_.cancel(f.path);
        }
        f.path = pathfinder_.request(cellOf(things_.registry().get<Position>(pawn)), goal, avoidFor(pawn));
        f.walk = 1;
        f.repaths = 0;
        return;
    }
    walkToSpot(pawn, f);
}

// Melee (F8). Winding up a swing it holds still. Without a gun, with its target or another able enemy
// in reach, it stops, stands and swings whenever it is ready. A pawn with a gun shoots instead, even
// point blank.
bool FighterSystem::meleeAct(Entity pawn, Fighter& f) {
    if (melee_ == nullptr) {
        return false;
    }
    if (melee_->winding(pawn)) {
        return true;
    }
    if (weaponRange(pawn) > 0.0f) {
        return false;
    }
    if (huntHolds(pawn, f)) {
        return false;
    }
    if (panicked(pawn, f)) {
        return false;  // running from enemies by its fight response
    }
    if (f.mode == FightMode::Flee) {
        // Running off: no new swings. In the year run a routed raider beat two colonists down as it went: the alarm had
        // stopped (a fleeing raider is no threat) and they stood about it unarmed in their minds (ninth pass).
        return false;
    }
    // The running lunge (sneed 2026-11-28: "enemies chasing you while you back pedal never melee you, they have to stop
    // before attacking; make it so they run into you, a lunging attack while running"): at a target getting away, or
    // running in at one, it goes from its run straight into the blow. It doesn't stop first, and its path stays, so the
    // chase goes straight on after it.
    if (startSuicide(pawn, f)) {
        return true;  // a suicide drone close enough arms and dives in
    }
    if (const Suicide* armed = things_.registry().try_get<Suicide>(pawn); armed != nullptr && !armed->fired) {
        return true;  // armed: the fuse runs, no swings
    }
    if (startPounce(pawn, f)) {
        return true;  // a pouncing machine springs at its target from a few metres off
    }
    if (startGrab(pawn, f)) {
        return true;  // it reaches for its prey, to lift it and fling it or to take it home
    }
    if (melee_->soulsOn() && info(f.target) != nullptr && melee_->aiLunge(pawn, f.target)) {
        combat_.setStance(pawn, Stance::Standing);
        return true;
    }
    if (info(f.target) != nullptr && !melee_->inReach(pawn, f.target) && runDown(pawn, f)) {
        return true;  // after a target running off, straight at it
    }
    Entity victim = kNoEntity;
    if (info(f.target) != nullptr && melee_->inReach(pawn, f.target)) {
        victim = f.target;
    } else {
        // Any enemy in reach. Visitors, traders and prisoners are nobody's enemy and fight nobody (as in seeing,
        // above): a passing caravan's guards don't knife the colonists they stand beside.
        const entt::registry& reg = things_.registry();
        const PawnInfo* self = reg.all_of<Visitor>(pawn) || reg.all_of<Prisoner>(pawn) ? nullptr : info(pawn);
        float best = 0.0f;
        const float bound = self != nullptr ? melee_->reachBound(pawn) : 0.0f;
        const Position* at = reg.try_get<Position>(pawn);
        const bool hunts = reg.all_of<Hunter>(pawn);  // set on its prey: only somebody at its throat stops it
        for (const PawnInfo& p : pawns_) {
            if (hunts && info(f.target) != nullptr && !threatensInMelee(p.pawn, pawn)) {
                continue;
            }
            if (self == nullptr || at == nullptr || p.animal || p.apart != self->apart || p.faction == self->faction || !p.able || p.level != self->level ||
                !fightWithin(reg, at, p.pawn, bound) || !melee_->inReach(pawn, p.pawn)) {
                continue;
            }
            const float d = fightDist(p.x, p.y, self->x, self->y);
            if (victim == kNoEntity || d < best) {
                victim = p.pawn;
                best = d;
            }
        }
    }
    if (victim == kNoEntity) {
        // Elden Ring style (souls-combat.md): a charging fighter may leap in at its target from a few metres off.
        if (melee_->soulsOn() && info(f.target) != nullptr && melee_->charges(pawn) && melee_->aiLeap(pawn, f.target)) {
            stop(pawn, f);
            return true;
        }
        return false;
    }
    if (victim == f.target && melee_->soulsOn() && melee_->hasLunge(pawn) && !melee_->inOpening(pawn) &&
        melee_->awaySpeed(pawn, victim) > melee_->souls().lungeRunSpeed) {
        // A target running off (sneed 2026-12-02: "they run up to me, stop and prepare to attack; they are to keep running
        // into me, a running attack, so they actually hit me as I run backwards"): no stopping to wind up a standing blow it
        // would be gone from. The chase runs on and the next lunge (above) goes in from the run.
        return runDown(pawn, f);
    }
    const Mover* mover = things_.registry().try_get<Mover>(pawn);
    const bool stillWalking = f.walk == 1 || (mover != nullptr && mover->next < mover->path.size());
    if (victim == f.target && f.walk != 0 && stillWalking && melee_->charges(pawn)) {
        // A charge walks on until the target is well inside its reach, not just at the edge of it (but not once its path
        // has run out: then it stood in reach and never swung).
        const Position& a = things_.registry().get<Position>(pawn);
        const Position& b = things_.registry().get<Position>(victim);
        const float engage = melee_->engageDistance(pawn, victim);
        const float close = std::max({0.7f, engage - melee_->rules().closeIn, std::min(engage, melee_->firstBlowRoom(pawn))});
        if (fightDist(a.x, a.y, b.x, b.y) > close) {
            return false;
        }
    }
    if (f.walk != 0) {
        stop(pawn, f);
    }
    combat_.setStance(pawn, Stance::Standing);
    if (melee_->soulsOn() && melee_->hasMoveset(pawn)) {
        return melee_->aiSoulsTurn(pawn, victim);  // light combos, heavies, charges, guard counters, backing off to breathe
    }
    if (melee_->ready(pawn) && !melee_->holdSwing(pawn, victim)) {
        melee_->attack(pawn, victim, false);
    } else {
        // Between its swings, or waiting out a raised guard: footwork round the enemy, or back out of a blow it can't stop
        // (docs/design/focus.md). A reckless side presses and moves less.
        const FactionId side = factionOf(pawn);
        const bool disciplined = f.defending || (side == kPlayerFaction ? rules_.colonistsHoldForFriends : rules_.raidersHoldForFriends);
        melee_->footwork(pawn, victim, !disciplined);
    }
    return true;
}

bool FighterSystem::runDown(Entity pawn, Fighter& f) {
    entt::registry& reg = things_.registry();
    const PawnInfo* self = info(pawn);
    const PawnInfo* target = info(f.target);
    // `race.tireless` never waits for a plan with its prey in front of it (the Guess, party-line.md).
    const bool relentless = fightRelentless(things_, pawn);
    if (melee_ == nullptr || (!melee_->soulsOn() && !relentless) || self == nullptr || target == nullptr || !target->able || self->level != target->level ||
        weaponRange(pawn) > 0.0f || !melee_->charges(pawn) || f.mode != FightMode::Fight || f.fallingBack ||
        (!relentless && melee_->awaySpeed(pawn, f.target) <= melee_->souls().lungeRunSpeed)) {
        return false;
    }
    const float d = fightDist(target->x, target->y, self->x, self->y);
    if (d > kFightRunDownRange) {
        return false;  // far off: the planned path
    }
    const Mover* tm = reg.try_get<Mover>(f.target);
    Mover* mover = reg.try_get<Mover>(pawn);
    if (tm == nullptr || mover == nullptr) {
        return false;
    }
    // Where it is about to be: half a second on at its pace (a fresh straight line every step).
    const BodyMotionSystem& motion = combat_.motion();
    const auto clear = [&](float x, float y) {
        const float len = fightDist(x, y, self->x, self->y);
        if (relentless && fireBetween(*self, x, y)) {
            return false;  // round the flames: the planned path
        }
        for (float t = 0.5f; t < len; t += 0.5f) {
            if (!motion.fits(pawn, self->x + (x - self->x) * t / len, self->y + (y - self->y) * t / len, self->level)) {
                return false;
            }
        }
        return motion.fits(pawn, x, y, self->level);
    };
    float gx = target->x + tm->vx * kFightRunDownLeadSteps;
    float gy = target->y + tm->vy * kFightRunDownLeadSteps;
    if (!clear(gx, gy)) {
        gx = target->x;
        gy = target->y;
        if (!clear(gx, gy)) {
            return false;  // round a wall or a trunk: the planned path
        }
    }
    const CellPos goal = cellOf(Position{gx, gy, self->level});
    if (!map_.inBounds(goal)) {
        return false;
    }
    if (f.walk == 1) {
        pathfinder_.cancel(f.path);
    }
    f.path = PathTicket{};
    f.hasSpot = true;
    f.spot = goal;
    f.fireCell = goal;
    f.canFire = false;
    f.fireStance = Stance::Standing;
    f.walk = 2;
    if (mover->path.size() != 1 || mover->next != 0 || mover->path[0] != goal) {
        const Position& at = reg.get<Position>(pawn);
        mover->walkTo(at.x, at.y, std::vector<CellPos>{goal});
    }
    combat_.setStance(pawn, Stance::Standing);
    return true;
}

// Shields (docs/design/shields.md): a fighter with a shield on its arm raises it when it sees a shot being aimed or
// a swing wound up at it, and keeps it up `aiHoldSteps` after the last one, facing the attacker; it can walk and
// reload meanwhile. It lowers it as soon as it can strike itself: a gun ready with a shot to take, or a melee weapon
// ready with an enemy in reach. A shield the player raised is the player's to lower.
void FighterSystem::shieldAct(Entity pawn, Fighter& f) {
    entt::registry& reg = things_.registry();
    const ApparelStats& stats = combat_.apparelStats();
    if (stats.activeShield(reg, pawn) == kNoEntity) {
        return;  // the combat step lowers a shield that is gone or slung
    }
    Blocking* up = reg.try_get<Blocking>(pawn);
    if (up != nullptr && !up->ai) {
        return;
    }
    const PawnInfo* self = info(pawn);
    if (self == nullptr) {
        return;
    }
    // The nearest enemy whose shot or swing is coming at it.
    Entity threat = kNoEntity;
    bool swingComing = false;
    uint64_t swingSeed = 0;
    float nearest = 0.0f;
    for (const PawnInfo& p : pawns_) {
        if (p.pawn == pawn || p.faction == self->faction || p.animal || p.apart != self->apart || !p.able || p.level != self->level) {
            continue;
        }
        const Shooter* s = reg.try_get<Shooter>(p.pawn);
        const Melee* m = reg.try_get<Melee>(p.pawn);
        const bool coming = (s != nullptr && s->target == pawn && (s->phase == ShotPhase::Aiming || s->phase == ShotPhase::Firing)) ||
                            (m != nullptr && m->target == pawn && m->phase == MeleePhase::Windup);
        if (!coming) {
            continue;
        }
        const float d = fightDist(p.x, p.y, self->x, self->y);
        if (threat == kNoEntity || d < nearest) {
            threat = p.pawn;
            nearest = d;
            swingComing = m != nullptr && m->target == pawn && m->phase == MeleePhase::Windup;
            swingSeed = m != nullptr ? m->seed : 0;
        }
    }
    // Whether it would rather strike now.
    bool strike = false;
    const Shooter* own = reg.try_get<Shooter>(pawn);
    const ShotPhase phase = own != nullptr ? own->phase : ShotPhase::Ready;
    if (phase == ShotPhase::Aiming || phase == ShotPhase::Firing || (melee_ != nullptr && melee_->winding(pawn))) {
        strike = true;
    } else if (f.mode == FightMode::Flee) {
        strike = false;
    } else if (weaponRange(pawn) > 0.0f) {
        strike = phase == ShotPhase::Ready && f.canFire && info(f.target) != nullptr && !combat_.switching(pawn);
    } else if (melee_ != nullptr) {
        const Melee* m = reg.try_get<Melee>(pawn);
        if ((m == nullptr || m->phase == MeleePhase::Ready) && !combat_.switching(pawn)) {
            const float bound = melee_->reachBound(pawn);
            const Position* at = reg.try_get<Position>(pawn);
            for (const PawnInfo& p : pawns_) {
                if (p.faction != self->faction && !p.animal && p.apart == self->apart && p.able && p.level == self->level && !p.turret &&
                    at != nullptr && fightWithin(reg, at, p.pawn, bound) && melee_->inReach(pawn, p.pawn)) {
                    strike = true;
                    break;
                }
            }
        }
    }
    // Elden Ring style (souls-combat.md): a swing coming at it is usually met with the guard (its stamina pays for the
    // block) rather than a trade of blows; a reeling fighter can't raise it.
    if (melee_ != nullptr && melee_->soulsOn() && swingComing && strike && !melee_->winding(pawn) &&
        Rng(splitMix64(swingSeed ^ (uint64_t{entt::to_integral(pawn)} << 7) ^ 0x6A4DULL)).unit() < melee_->souls().aiGuardChance) {
        strike = false;
    }
    const int hold = stats.shieldRules().aiHoldSteps;
    if (threat != kNoEntity && !strike) {
        if (up == nullptr) {
            combat_.setBlocking(pawn, true, nullptr, true, threat);
        } else {
            up->threat = threat;
            up->holdSteps = hold;
        }
        return;
    }
    if (up == nullptr) {
        return;
    }
    if (strike || --up->holdSteps <= 0) {
        reg.remove<Blocking>(pawn);
    }
}

// Crouched behind its cover between shots (docs/design/reloading.md): it tops the magazine up rather than run dry in
// the open. With enemies about and no shot to take, below `reloadBelow` of a magazine; with a shot to take, only when
// what is left is less than a volley. Friends close by don't all reload at once: while one of them does, the others
// wait unless they are as good as dry.
void FighterSystem::tacticalReload(Entity pawn, const Fighter& f, bool canShoot) {
    const int size = combat_.reloadTarget(pawn);
    if (size <= 1) {
        return;
    }
    const int rounds = combat_.roundsLeft(pawn);
    if (rounds >= size) {
        return;
    }
    const float share = static_cast<float>(rounds) / static_cast<float>(size);
    if (!f.known.empty() && share >= (canShoot ? rules_.reloadDry : rules_.reloadBelow)) {
        return;
    }
    if (!f.known.empty() && share >= rules_.reloadDry && friendReloading(pawn)) {
        return;
    }
    combat_.reload(pawn);
}

bool FighterSystem::friendReloading(Entity pawn) const {
    const PawnInfo* self = info(pawn);
    if (self == nullptr) {
        return false;
    }
    for (const PawnInfo& p : pawns_) {
        if (p.pawn != pawn && p.faction == self->faction && p.able && !p.turret && p.level == self->level &&
            fightDist(p.x, p.y, self->x, self->y) <= rules_.reloadCoverRadius && combat_.reloading(p.pawn)) {
            return true;
        }
    }
    return false;
}

// A slow projectile coming at the pawn, noticed in time (its reaction time after it was fired) and
// far enough away to get clear: a one-cell sidestep away from its line. Bullets are far too fast
// for this at any range a gun reaches; arrows, grenades and rockets will not be.
bool FighterSystem::dodge(Entity pawn, Fighter& f) {
    if (incoming_.empty()) {
        return false;
    }
    entt::registry& reg = things_.registry();
    const Shooter* shooter = reg.try_get<Shooter>(pawn);
    if (shooter != nullptr && shooter->phase == ShotPhase::Firing) {
        return false;  // mid-burst
    }
    const Position pos = reg.get<Position>(pawn);
    Mover& mover = reg.get<Mover>(pawn);
    const Health* health = reg.try_get<Health>(pawn);
    const PawnGenes* genes = reg.try_get<PawnGenes>(pawn);
    const float geneSpeed = genes != nullptr ? genes->effects.moveSpeed / static_cast<float>(kStepsPerRealSecondAt1x) : 0.0f;
    const float speed = std::max(0.0f, mover.metresPerStep + geneSpeed) * (health != nullptr ? health->movingFactor : 1.0f);
    if (speed <= 0.0f) {
        return false;
    }
    const int reaction = combat_.reactionSteps(pawn);
    const float ground = map_.heightAt(pos.x, pos.y, Map::footLevel(pos.level));
    const float top = eyeHeight(reg.get<Posture>(pawn).stance) + 0.2f;
    const float g = combat_.gravity();
    const Incoming* threat = nullptr;
    float threatT = 0.0f;
    float awayX = 0.0f;
    float awayY = 0.0f;
    float threatMiss = 0.0f;
    for (const Incoming& p : incoming_) {
        if (p.launcher == pawn || p.level != pos.level || p.age < reaction) {
            continue;
        }
        const float v2 = p.vx * p.vx + p.vy * p.vy;
        if (v2 < 1e-8f) {
            continue;
        }
        // Closest approach on the ground, and the projectile's height there.
        const float t = ((pos.x - p.x) * p.vx + (pos.y - p.y) * p.vy) / v2;
        if (t <= 0.0f || (threat != nullptr && t >= threatT)) {
            continue;
        }
        const float cx = p.x + p.vx * t - pos.x;
        const float cy = p.y + p.vy * t - pos.y;
        const float miss = std::sqrt(cx * cx + cy * cy);
        const float z = p.z + p.vz * t - (p.falls ? 0.5f * g * t * t : 0.0f) - ground;
        if (miss > rules_.dodgeRadius + p.half || z < -0.2f - p.half || z > top + p.half) {
            continue;
        }
        if ((rules_.dodgeClearance + p.half - miss) / speed > t) {
            continue;  // too fast to get out of the way
        }
        threat = &p;
        threatT = t;
        threatMiss = miss;
        // Away from the line: from the closest point to the pawn, or to the left of the flight if dead on.
        const float len = std::sqrt(v2);
        awayX = miss > 0.05f ? -cx / miss : -p.vy / len;
        awayY = miss > 0.05f ? -cy / miss : p.vx / len;
    }
    if (threat == nullptr) {
        return false;
    }
    const CellPos here = cellOf(pos);
    for (const float sign : {1.0f, -1.0f}) {
        const Dir8Step d = dir8Step(dir8Toward(sign * awayX, sign * awayY));
        const CellPos n{here.x + d.dx, here.y + d.dy, here.level};
        if (!map_.walkable(n) || map_.obstacleDm(n) > 0 || map_.isDoor(n) ||
            !straightWalkIsClear(map_, pos.x, pos.y, fightCentre(n.x), fightCentre(n.y), kPawnRadius, here.level)) {
            continue;
        }
        // Far enough from the line once there, and there in time.
        const float mx = fightCentre(n.x) - pos.x;
        const float my = fightCentre(n.y) - pos.y;
        const float gain = mx * sign * awayX + my * sign * awayY;
        const float needed = rules_.dodgeClearance + threat->half - (sign > 0.0f ? threatMiss : -threatMiss);
        if (gain < needed || gain <= 0.0f) {
            continue;
        }
        const float steps = std::sqrt(mx * mx + my * my) * (needed / gain) / speed;
        if (steps > threatT) {
            continue;
        }
        stop(pawn, f);
        combat_.cancelAim(pawn);
        stepTo(pawn, n);
        f.dodgeUntil = now() + static_cast<int64_t>(std::ceil(threatT)) + rules_.dodgeHoldSteps;
        f.nextPlan = std::min(f.nextPlan, f.dodgeUntil);
        if (events_ != nullptr) {
            Event e;
            e.type = EventType::PawnAction;
            e.action = PawnAction::Dodge;
            e.thing = pawn;
            e.def = reg.get<Thing>(pawn).def;
            e.target = threat->shot;
            e.cell = n;
            events_->push_back(std::move(e));
        }
        return true;
    }
    return false;
}

bool FighterSystem::jukeAim(Entity pawn, Fighter& f) {
    entt::registry& reg = things_.registry();
    const MeleeAiTier* tier = melee_ != nullptr ? melee_->aiTier(pawn) : nullptr;
    if (tier == nullptr || tier->jukeAim <= 0.0f || f.mode != FightMode::Fight || melee_->winding(pawn) ||
        combat_.motion().moving(pawn) || combat_.rollLocked(pawn) || (reg.try_get<Health>(pawn) != nullptr && reg.get<Health>(pawn).downed)) {
        return false;
    }
    Melee& m = reg.get_or_emplace<Melee>(pawn);
    if (now() < m.nextFootworkAt) {
        return false;
    }
    const Position pos = reg.get<Position>(pawn);
    // The gunman aiming at it, nearest first; none within reach of a blow (that is footwork's business).
    Entity aimer = kNoEntity;
    float best = 0.0f;
    for (const auto [e, shooter, sp] : reg.view<const Shooter, const Position>().each()) {
        if (e == pawn || shooter.target != pawn || shooter.phase != ShotPhase::Aiming || sp.level != pos.level) {
            continue;
        }
        const float d = fightDist(sp.x, sp.y, pos.x, pos.y);
        if (d < 3.0f) {
            continue;
        }
        if (aimer == kNoEntity || d < best) {
            aimer = e;
            best = d;
        }
    }
    if (aimer == kNoEntity) {
        return false;
    }
    // One choice per aim: the next no sooner than a second and a half on.
    m.nextFootworkAt = now() + 45;
    Rng rng(splitMix64(seed_ ^ (static_cast<uint64_t>(now()) << 20) ^ (uint64_t{entt::to_integral(pawn)} * 0x9E3779B97F4A7C15ULL) ^ 0x10CEULL));
    if (rng.unit() >= tier->jukeAim) {
        return false;
    }
    const Position& sp = reg.get<Position>(aimer);
    const float lx = pos.x - sp.x;
    const float ly = pos.y - sp.y;
    const float first = rng.unit() < 0.5f ? 1.0f : -1.0f;
    const CellPos here = cellOf(pos);
    for (const float sign : {first, -first}) {
        // Across the gun's line, a little forward (it keeps closing in).
        const Dir8Step d = dir8Step(dir8Toward(-ly * sign - lx * 0.4f, lx * sign - ly * 0.4f));
        const CellPos n{here.x + d.dx, here.y + d.dy, here.level};
        if (!map_.walkable(n) || map_.obstacleDm(n) > 0 || map_.isDoor(n) ||
            !straightWalkIsClear(map_, pos.x, pos.y, fightCentre(n.x), fightCentre(n.y), kPawnRadius, here.level)) {
            continue;
        }
        stop(pawn, f);
        stepTo(pawn, n);
        f.dodgeUntil = now() + 12;
        f.nextPlan = std::min(f.nextPlan, f.dodgeUntil);
        ++jukes_;
        if (events_ != nullptr) {
            Event e;
            e.type = EventType::PawnAction;
            e.action = PawnAction::Dodge;
            e.thing = pawn;
            e.def = reg.get<Thing>(pawn).def;
            e.target = aimer;
            e.cell = n;
            events_->push_back(std::move(e));
        }
        return true;
    }
    return false;
}

namespace {

// How far round a body sees what is in front of it, degrees: enough to notice somebody swelling a ball of fire at them.
constexpr float kFightEyes = 200.0f;

// Sixteen directions, evenly round: the dive looks for a safe place along each.
constexpr float kFightRing[16][2] = {{1.0f, 0.0f},         {0.9239f, 0.3827f},   {0.7071f, 0.7071f},   {0.3827f, 0.9239f},
                                     {0.0f, 1.0f},         {-0.3827f, 0.9239f},  {-0.7071f, 0.7071f},  {-0.9239f, 0.3827f},
                                     {-1.0f, 0.0f},        {-0.9239f, -0.3827f}, {-0.7071f, -0.7071f}, {-0.3827f, -0.9239f},
                                     {0.0f, -1.0f},        {0.3827f, -0.9239f},  {0.7071f, -0.7071f},  {0.9239f, -0.3827f}};

}  // namespace

// A grenade about to go off close by, noticed in time (its reaction time after the throw): run to
// the nearest place outside the blast, or behind a wall the blast can't see through, that it can
// reach before the fuse is out; with none, lie flat. F5's sidestep grown into a dive.
bool FighterSystem::dive(Entity pawn, Fighter& f) {
    if (blasts_.empty() || (explosives_ != nullptr && explosives_->throwing(pawn))) {
        return false;
    }
    entt::registry& reg = things_.registry();
    const Shooter* shooter = reg.try_get<Shooter>(pawn);
    if (shooter != nullptr && shooter->phase == ShotPhase::Firing) {
        return false;  // mid-burst
    }
    const Position pos = reg.get<Position>(pawn);
    // Who only knows how to charge (melee.md "Skill tiers") doesn't step back from a blow it sees coming.
    const MeleeAiTier* tier = melee_ != nullptr && weaponRange(pawn) <= 0.0f ? melee_->aiTier(pawn) : nullptr;
    const GrenadeDanger* threat = dangerAt(pawn, combat_.reactionSteps(pawn), tier == nullptr || tier->dodgeShots);
    if (threat == nullptr) {
        return false;
    }
    const Mover& mover = reg.get<Mover>(pawn);
    const Health* health = reg.try_get<Health>(pawn);
    const float speed = mover.metresPerStep * (health != nullptr ? health->movingFactor : 1.0f);
    CellPos best = cellOf(pos);
    float distance = 0.0f;
    bool inTime = false;
    const bool out = wayOut(pawn, *threat, speed, best, distance, inTime);
    if (threat->blow && !inTime) {
        return false;  // no getting out from under it any more: it fights on
    }
    stop(pawn, f);
    combat_.cancelAim(pawn);
    // From a grenade it can't outrun it lies flat; from fire or lightning it runs all the same: every metre helps.
    if (out && (inTime || threat->charged)) {
        runTo(pawn, best, distance);
    } else {
        best = cellOf(pos);
        combat_.setStance(pawn, Stance::Prone);  // nowhere to go: lie flat and take it
    }
    // Once clear of a charge, it goes on with the fight: the charge may still be held for a while, or go elsewhere.
    const int busy = threat->charged && out ? std::max(4, static_cast<int>(std::ceil(distance / std::max(0.01f, speed)))) : threat->stepsToBlast;
    f.dodgeUntil = now() + busy + rules_.dodgeHoldSteps;
    f.nextPlan = std::min(f.nextPlan, f.dodgeUntil);
    if (events_ != nullptr) {
        Event e;
        e.type = EventType::PawnAction;
        e.action = PawnAction::Dive;
        e.thing = pawn;
        e.def = reg.get<Thing>(pawn).def;
        e.target = threat->grenade;
        e.cell = best;
        events_->push_back(std::move(e));
    }
    return true;
}

const GrenadeDanger* FighterSystem::dangerAt(Entity pawn, int reaction, bool blows) const {
    const Position& pos = things_.registry().get<Position>(pawn);
    const GrenadeDanger* threat = nullptr;
    for (const GrenadeDanger& b : blasts_) {
        if (b.level != pos.level || b.age < reaction || b.stepsToBlast < 1 || (b.charged && b.thrower == pawn) || (b.blow && !blows)) {
            continue;
        }
        if (fightDist(pos.x, pos.y, b.x, b.y) >= b.radius + rules_.diveMargin) {
            continue;
        }
        if (threat != nullptr && b.stepsToBlast >= threat->stepsToBlast) {
            continue;
        }
        if (b.mustSee && !seesCharge(pawn, b)) {
            continue;
        }
        threat = &b;
    }
    return threat != nullptr && !behindWall(*threat, pos.x, pos.y, pos.level) ? threat : nullptr;
}

// In front of its eyes with nothing between, or so near that it can't be missed.
bool FighterSystem::seesCharge(Entity pawn, const GrenadeDanger& b) const {
    const entt::registry& reg = things_.registry();
    const Position& pos = reg.get<Position>(pawn);
    const Posture& posture = reg.get<Posture>(pawn);
    const float dx = b.seeX - pos.x;
    const float dy = b.seeY - pos.y;
    if (dx * dx + dy * dy > stealth_.closeSense * stealth_.closeSense && !stealthInCone(posture.facingX, posture.facingY, dx, dy, kFightEyes)) {
        return false;
    }
    const float eyes = map_.heightAt(pos.x, pos.y, Map::footLevel(pos.level)) + eyeHeight(posture.stance);
    const TraceHit hit = combat_.trace(pos.x, pos.y, eyes, b.seeX, b.seeY, b.seeZ, pos.level, kNoEntity, CellPos{-100000, -100000, pos.level}, false);
    return hit.kind == ProjectileHitKind::None || hit.t > 0.97f;
}

// Cover from this blast: a wall between it and a chest here.
bool FighterSystem::behindWall(const GrenadeDanger& b, float px, float py, int level) const {
    const TraceHit hit = combat_.trace(b.x, b.y, b.z + 0.3f, px, py, map_.heightAt(px, py, Map::footLevel(level)) + 1.0f, level, kNoEntity,
                                       CellPos{-100000, -100000, level}, false);
    return hit.kind != ProjectileHitKind::None && hit.t < 0.97f;
}

bool FighterSystem::wayOut(Entity pawn, const GrenadeDanger& threat, float speed, CellPos& best, float& bestDistance, bool& inTime) const {
    const Position& pos = things_.registry().get<Position>(pawn);
    bestDistance = 1e30f;
    inTime = false;
    if (speed <= 0.0f) {
        return false;
    }
    const float left = static_cast<float>(threat.stepsToBlast - 1);
    for (const float extra : {rules_.diveSafe + 0.3f, rules_.diveSafe + 1.5f, rules_.diveSafe + 3.0f}) {
        for (const auto& dir : kFightRing) {
            const float r = threat.radius + extra;
            const CellPos c{static_cast<int>(std::floor(threat.x + dir[0] * r)), static_cast<int>(std::floor(threat.y + dir[1] * r)), pos.level};
            if (!map_.walkable(c) || map_.obstacleDm(c) > 0 || map_.isDoor(c)) {
                continue;
            }
            const float cx = fightCentre(c.x);
            const float cy = fightCentre(c.y);
            const float distance = fightDist(pos.x, pos.y, cx, cy);
            if (distance >= bestDistance || (!threat.charged && distance / speed > left) ||
                !straightWalkIsClear(map_, pos.x, pos.y, cx, cy, kPawnRadius, pos.level)) {
                continue;
            }
            // Safe from every grenade about to go off: outside its radius or behind a wall.
            bool safe = true;
            for (const GrenadeDanger& b : blasts_) {
                safe = safe && b.level == pos.level && (fightDist(cx, cy, b.x, b.y) >= b.radius + rules_.diveSafe || behindWall(b, cx, cy, pos.level));
            }
            if (safe) {
                best = c;
                bestDistance = distance;
            }
        }
        if (bestDistance < 1e29f) {
            break;  // the nearest ring that has a way out
        }
    }
    inTime = bestDistance / speed <= left;
    return bestDistance < 1e29f;
}

// A straight run: the cells along the line.
void FighterSystem::runTo(Entity pawn, CellPos best, float distance) {
    const Position pos = things_.registry().get<Position>(pawn);
    std::vector<CellPos> route;
    const CellPos here = cellOf(pos);
    const float tx = fightCentre(best.x);
    const float ty = fightCentre(best.y);
    const int pieces = std::max(1, static_cast<int>(std::ceil(distance * 2.0f)));
    for (int i = 1; i <= pieces; ++i) {
        const float t = static_cast<float>(i) / static_cast<float>(pieces);
        const CellPos c{static_cast<int>(std::floor(pos.x + (tx - pos.x) * t)), static_cast<int>(std::floor(pos.y + (ty - pos.y) * t)), pos.level};
        if (route.empty() ? !(c == here) : !(c == route.back())) {
            route.push_back(c);
        }
    }
    if (route.empty() || !(route.back() == best)) {
        route.push_back(best);
    }
    combat_.setStance(pawn, Stance::Standing);
    things_.registry().get<Mover>(pawn).walkTo(pos.x, pos.y, std::move(route));
}

void FighterSystem::shaken(Entity pawn, Entity by) {
    entt::registry& reg = things_.registry();
    Fighter* f = reg.valid(pawn) ? reg.try_get<Fighter>(pawn) : nullptr;
    if (f == nullptr) {
        return;
    }
    stop(pawn, *f);
    f->hasSpot = false;
    f->dodgeUntil = 0;
    if (!things_.spawned(by) || !reg.all_of<Position>(by) || !foes(pawn, by)) {
        return;
    }
    const Position& at = reg.get<Position>(by);
    const KnownEnemy seen{by, at.x, at.y, at.level, now(), true};
    const auto it = std::lower_bound(f->known.begin(), f->known.end(), by, [](const KnownEnemy& k, Entity e) { return k.pawn < e; });
    if (it != f->known.end() && it->pawn == by) {
        *it = seen;
    } else {
        f->known.insert(it, seen);
    }
}

float FighterSystem::bolt(Entity pawn, float fromX, float fromY, float most, float turn) {
    entt::registry& reg = things_.registry();
    if (!things_.spawned(pawn) || !reg.all_of<Position, Mover>(pawn)) {
        return 0.0f;
    }
    const Position pos = reg.get<Position>(pawn);
    const float away = std::atan2(pos.y - fromY, pos.x - fromX) + turn;
    for (const float share : {1.0f, 0.65f, 0.35f}) {
        for (const float aside : {0.0f, 0.4f, -0.4f, 0.8f, -0.8f, 1.25f, -1.25f}) {
            const CellPos c{static_cast<int>(std::floor(pos.x + std::cos(away + aside) * most * share)), static_cast<int>(std::floor(pos.y + std::sin(away + aside) * most * share)), pos.level};
            if (!map_.walkable(c) || map_.obstacleDm(c) > 0 || map_.isDoor(c)) {
                continue;
            }
            const float distance = fightDist(pos.x, pos.y, fightCentre(c.x), fightCentre(c.y));
            if (distance < 1.5f || !straightWalkIsClear(map_, pos.x, pos.y, fightCentre(c.x), fightCentre(c.y), kPawnRadius, pos.level)) {
                continue;
            }
            const bool fresh = !reg.all_of<Fighter>(pawn);
            Fighter& f = enlist(pawn, "out of their mind with fear");
            if (fresh) {
                f.defending = true;
                f.leash = 0.0f;
            }
            stop(pawn, f);
            combat_.cancelAim(pawn);
            runTo(pawn, c, distance);
            f.walk = 2;
            return distance;
        }
    }
    return 0.0f;
}

// People at work, not in the fight, get out of the way of a charged attack too; then they go back to what there is to do.
void FighterSystem::clearBystanders() {
    entt::registry& reg = things_.registry();
    std::vector<Entity> near;
    for (const auto [pawn, worker, pos, mover, posture] : reg.view<const Worker, const Position, const Mover, const Posture>().each()) {
        (void)worker;
        (void)mover;
        (void)posture;
        if (reg.any_of<Fighter, PlayerControl, KnockedDown, Stunned, Casting, Patching, InPod, Rider, Gliding, Outing>(pawn) || !things_.spawned(pawn)) {
            continue;
        }
        if (const GettingClear* clear = reg.try_get<GettingClear>(pawn); clear != nullptr && clear->stepsLeft > 0) {
            continue;
        }
        const bool in = std::any_of(blasts_.begin(), blasts_.end(), [&](const GrenadeDanger& b) {
            return b.level == pos.level && fightDist(pos.x, pos.y, b.x, b.y) < b.radius + rules_.diveMargin;
        });
        if (in && !health_.incapacitated(pawn)) {
            near.push_back(pawn);
        }
    }
    std::sort(near.begin(), near.end());
    for (const Entity pawn : near) {
        const GrenadeDanger* threat = dangerAt(pawn, combat_.reactionSteps(pawn), true);
        if (threat == nullptr) {
            continue;
        }
        const Health* health = reg.try_get<Health>(pawn);
        const float speed = reg.get<Mover>(pawn).metresPerStep * (health != nullptr ? health->movingFactor : 1.0f);
        CellPos best;
        float distance = 0.0f;
        bool inTime = false;
        if (!wayOut(pawn, *threat, speed, best, distance, inTime)) {
            continue;
        }
        jobs_.interrupt(pawn, "getting clear");
        runTo(pawn, best, distance);
        reg.emplace_or_replace<GettingClear>(pawn, GettingClear{static_cast<int>(std::ceil(distance / speed)) + rules_.dodgeHoldSteps});
    }
}

// A grenadier's look for a place to throw: at a group of enemies it knows (or at one it has no shot
// at), no closer to itself than the blast reaches, with no friend in it, and only where the arc
// really lands. The throw itself is the explosive system's (wind-up, release, flight).
bool FighterSystem::considerThrow(Entity pawn, const Fighter& f) {
    if (explosives_ == nullptr || f.known.empty() || (now() + static_cast<int64_t>(entt::to_integral(pawn))) % rules_.throwEvery != 0) {
        return false;
    }
    if (explosives_->count(pawn) <= 0 || explosives_->throwReadyIn(pawn) > 0) {
        return false;
    }
    const Shooter* shooter = things_.registry().try_get<Shooter>(pawn);
    if (shooter != nullptr && (shooter->phase == ShotPhase::Aiming || shooter->phase == ShotPhase::Firing)) {
        return false;
    }
    const PawnInfo* self = info(pawn);
    if (self == nullptr) {
        return false;
    }
    // What does harm first; an EMP grenade hurts nobody, so that is kept for machines.
    const DefDatabase& defs = things_.defs();
    DefId item;
    bool machinesOnly = false;
    for (const BeltStack& stack : explosives_->stacks(pawn)) {
        const DefId burst = defs.idOf("Projectiles", defs.get(stack.item).text("thrown.projectile"));
        const bool hurts = burst.valid() && defs.get(burst).number("explosion.damage") > 0.0;
        if (stack.count > 0 && (hurts || !item.valid())) {
            item = stack.item;
            machinesOnly = !hurts;
            if (hurts) {
                break;
            }
        }
    }
    const float range = explosives_->throwRange(item);
    const float radius = explosives_->blastRadius(item);
    if (range <= 0.0f || radius <= 0.0f) {
        return false;
    }
    struct Spot {
        Entity centre;
        float x, y;
        int enemies;
        float distance;
    };
    std::vector<Spot> spots;
    for (const KnownEnemy& k : f.known) {
        const PawnInfo* p = info(k.pawn);
        if (p == nullptr || !p->able || p->animal || p->turret || p->level != self->level || now() - k.seenAt > rules_.throwMemory) {
            continue;
        }
        if (machinesOnly && !defs.get(things_.registry().get<Thing>(k.pawn).def).flag("race.mechanical")) {
            continue;
        }
        const float distance = fightDist(self->x, self->y, p->x, p->y);
        if (distance > range * 0.95f || distance < radius + rules_.throwSelfMargin) {
            continue;
        }
        int enemies = 0;
        for (const KnownEnemy& other : f.known) {
            const PawnInfo* q = info(other.pawn);
            if (q != nullptr && q->able && !q->animal && q->level == self->level && now() - other.seenAt <= rules_.throwMemory &&
                fightDist(q->x, q->y, p->x, p->y) <= radius * 0.9f) {
                ++enemies;
            }
        }
        // Flushing one out (team-play.md "Grenades to flush"): a lone enemy dug in behind good cover against it, or
        // the one it has been working round for a while without getting the clear shot.
        bool flush = false;
        if (enemies >= 1 && enemies < rules_.throwMinEnemies && f.canFire) {
            flush = (k.pawn == f.target && f.role == TeamRole::Flank && now() - f.roleSince >= rules_.flushAfterSteps) ||
                    map_.cover().coverAgainst(cellOf(Position{p->x, p->y, p->level}), Stance::Crouching, self->x, self->y) >=
                        rules_.flushCover;
        }
        if (enemies < rules_.throwMinEnemies && !(enemies >= 1 && !f.canFire) && !flush) {
            continue;
        }
        bool friendly = false;
        for (const PawnInfo& r : pawns_) {
            friendly = friendly || (r.faction == self->faction && !r.animal && r.level == self->level &&
                                    fightDist(r.x, r.y, p->x, p->y) < radius + rules_.throwFriendMargin);
        }
        if (!friendly) {
            spots.push_back(Spot{k.pawn, p->x, p->y, enemies, distance});
        }
    }
    std::sort(spots.begin(), spots.end(), [](const Spot& a, const Spot& b) {
        return a.enemies != b.enemies ? a.enemies > b.enemies : (a.distance != b.distance ? a.distance < b.distance : a.centre < b.centre);
    });
    int tried = 0;
    for (const Spot& s : spots) {
        if (++tried > 3) {
            break;
        }
        ThrowPlan plan;
        if (explosives_->planThrow(pawn, item, s.x, s.y, plan) && plan.reaches) {
            return explosives_->throwAt(pawn, item, s.centre, s.x, s.y, false);
        }
    }
    return false;
}

void FighterSystem::walkToSpot(Entity pawn, Fighter& f) {
    const CellPos here = cellOf(things_.registry().get<Position>(pawn));
    if (here == f.spot) {
        f.walk = 0;
        return;
    }
    f.path = pathfinder_.request(here, f.spot, avoidFor(pawn));
    f.walk = 1;
    f.repaths = 0;
}

// A one-cell step (out to fire, or back into cover), checked clear when it was planned.
void FighterSystem::stepTo(Entity pawn, CellPos cell) {
    entt::registry& reg = things_.registry();
    const Position& pos = reg.get<Position>(pawn);
    reg.get<Mover>(pawn).walkTo(pos.x, pos.y, std::vector<CellPos>{cell});
}

void FighterSystem::stop(Entity pawn, Fighter& f) {
    if (f.walk == 1) {
        pathfinder_.cancel(f.path);
    }
    f.path = PathTicket{};
    f.walk = 0;
    if (Mover* mover = things_.registry().try_get<Mover>(pawn)) {
        mover->path.clear();
        mover->next = 0;
        mover->gaveUp = false;
    }
}

bool FighterSystem::attackBuilding(Entity pawn, Fighter& f) {
    entt::registry& reg = things_.registry();
    const Entity building = f.forcedBuilding;
    const Position& pos = reg.get<Position>(pawn);
    const HitPoints* hp = reg.valid(building) ? reg.try_get<HitPoints>(building) : nullptr;
    if (!things_.spawned(building) || hp == nullptr || hp->current <= 0 || !reg.all_of<Footprint>(building)) {
        // It is down (or gone): the pawn holds where it stands, as after a move order.
        f.forcedBuilding = kNoEntity;
        f.anchor = cellOf(pos);
        f.leash = rules_.holdRadius;
        f.nextPlan = now();
        return false;
    }
    const CellRect rect = reg.get<Footprint>(building).rect();
    // The nearest point of the building's footprint, and the point just outside its face toward the pawn (aimed at, so the
    // shot isn't "blocked" by the very wall it is meant to hit).
    const float x0 = static_cast<float>(rect.minX);
    const float y0 = static_cast<float>(rect.minY);
    const float x1 = x0 + static_cast<float>(rect.sizeX);
    const float y1 = y0 + static_cast<float>(rect.sizeY);
    const float nx = std::clamp(pos.x, x0, x1);
    const float ny = std::clamp(pos.y, y0, y1);
    const float dist = std::hypot(pos.x - nx, pos.y - ny);
    const float range = weaponRange(pawn);
    float faceX = nx;
    float faceY = ny;
    if (dist > 0.01f) {
        faceX += (pos.x - nx) / dist * 0.05f;
        faceY += (pos.y - ny) / dist * 0.05f;
    }
    const bool sameLevel = pos.level == rect.level;
    bool inPlace = false;
    if (sameLevel && range > 0.0f) {
        inPlace = dist <= range * 0.9f &&
                  map_.cover().lineOfSight(Viewpoint{pos.x, pos.y, pos.level, Stance::Standing}, Viewpoint{faceX, faceY, rect.level, Stance::Crouching});
    } else if (sameLevel) {
        inPlace = dist <= 0.9f;
    }
    Mover& mover = reg.get<Mover>(pawn);
    if (!inPlace) {
        // Walk to the nearest free cell beside it (once picked, kept while it walks).
        if (f.walk == 1) {
            const PathStatus status = pathfinder_.status(f.path);
            if (status != PathStatus::Queued) {
                std::vector<CellPos> route;
                const bool found = pathfinder_.takePath(f.path, route);
                f.path = PathTicket{};
                if (found) {
                    smoothPath(map_, pos.x, pos.y, route, pos.level);
                    mover.walkTo(pos.x, pos.y, std::move(route));
                    f.walk = 2;
                    combat_.setStance(pawn, Stance::Standing);
                } else {
                    f.walk = 0;
                    f.hasSpot = false;
                }
            }
            return true;
        }
        if (f.walk == 2 && !mover.gaveUp && mover.next < mover.path.size()) {
            return true;
        }
        if (f.walk == 2 && mover.gaveUp) {
            mover.gaveUp = false;
            f.hasSpot = false;
        }
        f.walk = 0;
        const CellPos here = cellOf(pos);
        if (!f.hasSpot || here == f.spot) {
            bool found = false;
            CellPos best;
            float bestD = 0.0f;
            for (int y = rect.minY - 1; y <= rect.minY + rect.sizeY; ++y) {
                for (int x = rect.minX - 1; x <= rect.minX + rect.sizeX; ++x) {
                    const CellPos c{x, y, rect.level};
                    if (rect.contains(c) || !map_.inBounds(c) || !map_.walkable(c) || !map_.regions().canReach(here, c)) {
                        continue;
                    }
                    const float d = std::hypot(static_cast<float>(x) + 0.5f - pos.x, static_cast<float>(y) + 0.5f - pos.y);
                    if (!found || d < bestD) {
                        found = true;
                        best = c;
                        bestD = d;
                    }
                }
            }
            if (!found || best == here) {
                // Nowhere to stand beside it (or already there and still not close enough): give the order up.
                f.forcedBuilding = kNoEntity;
                f.anchor = here;
                f.leash = rules_.holdRadius;
                f.nextPlan = now();
                return false;
            }
            f.hasSpot = true;
            f.spot = best;
        }
        walkToSpot(pawn, f);
        return true;
    }
    if (f.walk != 0) {
        stop(pawn, f);
        f.hasSpot = false;
    }
    combat_.setStance(pawn, Stance::Standing);
    Posture& posture = reg.get<Posture>(pawn);
    const float fx = faceX - pos.x;
    const float fy = faceY - pos.y;
    const float flen = std::hypot(fx, fy);
    if (flen > 0.01f) {
        posture.facingX = fx / flen;
        posture.facingY = fy / flen;
    }
    if (range > 0.0f) {
        const Shooter* shooter = reg.try_get<Shooter>(pawn);
        if (shooter == nullptr || shooter->phase == ShotPhase::Ready) {
            combat_.shoot(pawn, kNoEntity, faceX + (fx / std::max(flen, 0.01f)) * 0.1f, faceY + (fy / std::max(flen, 0.01f)) * 0.1f,
                          map_.heightAt(faceX, faceY, Map::footLevel(reg.get<Position>(pawn).level)) + 0.8f, false);
        }
    } else if (melee_ != nullptr) {
        // A swing at what is in front: the blow's trace meets the building and takes its hit points (structure damage).
        melee_->attack(pawn, kNoEntity, true);
    }
    return true;
}

void FighterSystem::forget(Entity thing) {
    entt::registry& reg = things_.registry();
    if (Fighter* f = reg.valid(thing) ? reg.try_get<Fighter>(thing) : nullptr) {
        if (f->walk == 1) {
            pathfinder_.cancel(f->path);
            f->path = PathTicket{};
            f->walk = 0;
        }
    }
}

bool FighterSystem::afterLoad(std::string& error) {
    const entt::registry& reg = things_.registry();
    for (const auto [pawn, f] : reg.view<const Fighter>().each()) {
        if (f.walk > 2 || !reg.all_of<Mover, Posture>(pawn)) {
            error = "the save has a fighter that can't fight";
            return false;
        }
        if (f.walk == 1 && pathfinder_.status(f.path) == PathStatus::Unknown) {
            error = "the save has a fighter waiting for a path nobody is looking for";
            return false;
        }
    }
    return true;
}

// ---- Pounce (sneed 2026-12-01: "a fast deadly predator robot") -------------------------------------------------------

void FighterSystem::holdStill(Entity pawn) {
    entt::registry& reg = things_.registry();
    if (Fighter* f = reg.try_get<Fighter>(pawn); f != nullptr && f->walk != 0) {
        stop(pawn, *f);
        f->hasSpot = false;
    }
    if (Mover* mover = reg.try_get<Mover>(pawn)) {
        mover->path.clear();
        mover->next = 0;
        mover->vx = 0.0f;
        mover->vy = 0.0f;
    }
    combat_.setStance(pawn, Stance::Standing);
}

bool FighterSystem::pouncing(Entity pawn) const {
    const Pounce* p = things_.registry().try_get<Pounce>(pawn);
    const MechMove* move = things_.registry().try_get<MechMove>(pawn);
    return (p != nullptr && p->stepsLeft > 0) || (move != nullptr && move->move >= 0);
}

// A machine whose def has `pounce` springs at its melee target from between minRange and maxRange metres, on a clear
// straight line on its own level, when its swing is ready and its last pounce was cooldown seconds ago.
bool FighterSystem::startPounce(Entity pawn, Fighter& f) {
    if (info(f.target) == nullptr || !spring(pawn, f.target)) {
        return false;
    }
    if (f.walk != 0) {
        stop(pawn, f);
    }
    return true;
}

// A monster whose def has `grab` (thrown-bodies.md "The grab"; an animal's chase asks for its own).
bool FighterSystem::startGrab(Entity pawn, Fighter& f) {
    if (thrown_ == nullptr || !things_.registry().all_of<Hunter>(pawn) || info(f.target) == nullptr || !melee_->ready(pawn) || !thrown_->startGrab(pawn, f.target)) {
        return false;
    }
    if (f.walk != 0) {
        stop(pawn, f);
    }
    combat_.setStance(pawn, Stance::Standing);
    return true;
}

bool FighterSystem::spring(Entity pawn, Entity target) {
    entt::registry& reg = things_.registry();
    const Thing* thing = reg.try_get<Thing>(pawn);
    if (thing == nullptr || melee_ == nullptr || !reg.valid(target) || !reg.all_of<Position>(target)) {
        return false;
    }
    const Def& def = defs_.get(thing->def);
    if (!def.has("pounce")) {
        return false;
    }
    const Pounce* was = reg.try_get<Pounce>(pawn);
    if ((was != nullptr && now() < was->readyAt) || !melee_->ready(pawn) || melee_->inReach(pawn, target)) {
        return false;
    }
    const Position& a = reg.get<Position>(pawn);
    const Position& b = reg.get<Position>(target);
    if (a.level != b.level) {
        return false;
    }
    const float dx = b.x - a.x;
    const float dy = b.y - a.y;
    const float d = std::sqrt(dx * dx + dy * dy);
    const float minRange = static_cast<float>(def.number("pounce.minRange", 2.5));
    const float maxRange = static_cast<float>(def.number("pounce.maxRange", 7.0));
    if (d < minRange || d > maxRange || d < 1e-3f) {
        return false;
    }
    const BodyMotionSystem& motion = combat_.motion();
    for (float t = 0.25f; t < d - 0.5f; t += 0.25f) {
        if (!motion.fits(pawn, a.x + dx * t / d, a.y + dy * t / d, a.level)) {
            return false;  // a wall or trunk on the line: it runs round instead
        }
    }
    const float perStep = static_cast<float>(def.number("pounce.speed", 12.0)) / static_cast<float>(kStepsPerRealSecondAt1x);
    Pounce& p = reg.get_or_emplace<Pounce>(pawn);
    p.dirX = dx / d;
    p.dirY = dy / d;
    p.perStep = std::max(0.05f, perStep);
    // Enough steps to cross the gap (a little over, the target moves); it lands as soon as the target is in reach.
    p.stepsLeft = std::clamp(static_cast<int>(std::ceil(d / p.perStep)) + 6, 1, 90);
    p.readyAt = now() + static_cast<int64_t>(std::lround(def.number("pounce.cooldown", 6.0) * kStepsPerRealSecondAt1x));
    if (Mover* mover = reg.try_get<Mover>(pawn)) {
        mover->path.clear();
        mover->next = 0;
    }
    if (Posture* posture = reg.try_get<Posture>(pawn)) {
        posture->facingX = p.dirX;
        posture->facingY = p.dirY;
    }
    combat_.setStance(pawn, Stance::Standing);
    return true;
}

// An animal comes down on its prey (`pounce.knockdownSteps`): a person no more than `pounce.knockdownSize` times its own
// size goes down under it, unless they roll clear or were knocked down a moment ago (the same rule as a broken poise:
// knockdowns can't be chained).
void FighterSystem::landPounce(Entity pawn, Entity target) {
    entt::registry& reg = things_.registry();
    const Def& def = defs_.get(reg.get<Thing>(pawn).def);
    const int steps = static_cast<int>(def.number("pounce.knockdownSteps", 0.0));
    if (steps <= 0 || reg.any_of<Animal, Rider>(target) || !reg.all_of<Thing, Position>(target) || combat_.rollLocked(target)) {
        return;
    }
    const double size = def.number("race.baseBodySize", 1.0) * def.number("pounce.knockdownSize", 1.5);
    if (defs_.get(reg.get<Thing>(target).def).number("race.baseBodySize", 1.0) > size) {
        return;
    }
    PoiseMeter& poise = reg.get_or_emplace<PoiseMeter>(target);
    if (now() < poise.knockdownImmuneUntil) {
        return;
    }
    const Position& at = reg.get<Position>(pawn);
    if (combat_.knockDown(target, HitFrom{true, at.x, at.y, true}, 0.0f, steps)) {
        poise.knockdownImmuneUntil = now() + melee_->souls().knockdownImmuneSteps;
    }
}

void FighterSystem::pounceStep() {
    entt::registry& reg = things_.registry();
    std::vector<Entity> springers;
    for (const auto [e, p] : reg.view<Pounce>().each()) {
        if (p.stepsLeft > 0) {
            springers.push_back(e);
        }
    }
    std::sort(springers.begin(), springers.end());
    BodyMotionSystem& motion = combat_.motion();
    for (const Entity e : springers) {
        Pounce& p = reg.get<Pounce>(e);
        const Fighter* f = reg.try_get<Fighter>(e);
        const Animal* hunter = f == nullptr ? reg.try_get<Animal>(e) : nullptr;
        const Entity target = f != nullptr ? f->target : hunter != nullptr ? hunter->enemy : Entity{kNoEntity};
        Mover* mover = reg.try_get<Mover>(e);
        const bool cannot = !things_.spawned(e) || health_.incapacitated(e) || reg.any_of<KnockedDown, Stunned, Mount>(e) ||
                            melee_ == nullptr || !reg.valid(target) || !things_.spawned(target);
        // A long-necked animal's mouth reaches far ahead of it: it comes down with its feet on its prey, not its jaws.
        bool landed = !cannot && melee_->inReach(e, target);
        if (landed && hunter != nullptr) {
            const Position& own = reg.get<Position>(e);
            const Position& at = reg.get<Position>(target);
            const float closer = static_cast<float>(defs_.get(reg.get<Thing>(e).def).number("pounce.landAt", 1.2));
            const float gapX = at.x - own.x;
            const float gapY = at.y - own.y;
            // There, or past it.
            landed = gapX * gapX + gapY * gapY <= closer * closer || gapX * p.dirX + gapY * p.dirY <= 0.0f;
        }
        if (cannot || landed) {
            p.stepsLeft = 0;  // landed on it (or lost it): the next step's swing strikes
            if (landed && hunter != nullptr) {
                landPounce(e, target);
            }
        } else {
            const float got = motion.sweep(e, p.dirX * p.perStep, p.dirY * p.perStep);
            if (mover != nullptr) {
                mover->vx = p.dirX * got;
                mover->vy = p.dirY * got;
            }
            p.stepsLeft = got < 0.5f * p.perStep ? 0 : p.stepsLeft - 1;  // ran into something: it stops there
        }
        if (p.stepsLeft == 0 && mover != nullptr) {
            mover->vx = 0.0f;
            mover->vy = 0.0f;
        }
    }
}

bool FighterSystem::startSuicide(Entity pawn, const Fighter& f) {
    entt::registry& reg = things_.registry();
    const Thing* thing = reg.try_get<Thing>(pawn);
    if (thing == nullptr || reg.all_of<Suicide>(pawn) || !reg.valid(f.target) || !reg.all_of<Position>(f.target)) {
        return false;
    }
    const Def& def = defs_.get(thing->def);
    if (!def.has("suicide")) {
        return false;
    }
    const Position& a = reg.get<Position>(pawn);
    const Position& b = reg.get<Position>(f.target);
    const float dx = b.x - a.x;
    const float dy = b.y - a.y;
    const float range = static_cast<float>(def.number("suicide.range", 2.0));
    if (a.level != b.level || dx * dx + dy * dy > range * range) {
        return false;
    }
    Suicide& s = reg.emplace<Suicide>(pawn);
    s.fuseAt = now() + std::max<int64_t>(1, std::lround(def.number("suicide.fuse", 0.5) * kStepsPerRealSecondAt1x));
    return true;
}

void FighterSystem::detonate(Entity pawn) {
    entt::registry& reg = things_.registry();
    Suicide& s = reg.get_or_emplace<Suicide>(pawn);
    if (s.fired || !reg.all_of<Thing, Position>(pawn)) {
        return;
    }
    s.fired = true;
    const DefId kind = reg.get<Thing>(pawn).def;
    const Def& def = defs_.get(kind);
    const Position pos = reg.get<Position>(pawn);
    Explosion ex;
    ex.sourceDef = kind;
    ex.x = pos.x;
    ex.y = pos.y;
    // Alive it goes off in its dive, at about half its flying height; a wreck goes off on the ground.
    const Health* life = reg.try_get<Health>(pawn);
    const bool dead = life != nullptr && life->dead;
    ex.z = map_.heightAt(pos.x, pos.y, Map::footLevel(pos.level)) + (dead ? 0.1f : 0.5f * static_cast<float>(def.number("flight.height", 0.0)));
    ex.level = pos.level;
    ex.radius = static_cast<float>(def.number("explosion.radius", 3.9));
    ex.damage = static_cast<float>(def.number("explosion.damage", 45.0));
    ex.penetration = static_cast<float>(def.number("explosion.armorPenetration", 0.1));
    ex.damageType = defs_.idOf("DamageTypes", def.text("explosion.damageDef", "Bomb"));
    ex.source = kNoEntity;
    ex.instigator = pawn;
    ex.seed = splitMix64(static_cast<uint64_t>(now()) * 0x9E3779B97F4A7C15ULL ^ entt::to_integral(pawn));
    combat_.explode(ex);
    if (const Health* after = reg.valid(pawn) ? reg.try_get<Health>(pawn) : nullptr; after != nullptr && !after->dead) {
        health_.kill(pawn, DeathCause::VitalPartLost);  // blown apart by its own charge
    }
}

void FighterSystem::suicideStep(const std::vector<Event>& events, size_t from) {
    entt::registry& reg = things_.registry();
    std::vector<Entity> due;
    for (const auto [e, s] : reg.view<Suicide>().each()) {
        if (!s.fired && now() >= s.fuseAt) {
            due.push_back(e);
        }
    }
    std::sort(due.begin(), due.end());
    for (const Entity e : due) {
        if (reg.valid(e)) {
            detonate(e);
        }
    }
    // Killed before it went off: the charge goes off where it fell. Its blast's own kills are seen too (a swarm goes up
    // together), so the list is read by index as it grows.
    for (size_t i = from; i < events.size(); ++i) {
        if (events[i].type != EventType::PawnDied) {
            continue;
        }
        const Entity pawn = events[i].thing;
        if (!reg.valid(pawn) || !reg.all_of<Thing>(pawn)) {
            continue;
        }
        const Suicide* s = reg.try_get<Suicide>(pawn);
        if ((s != nullptr && s->fired) || !defs_.get(reg.get<Thing>(pawn).def).flag("suicide.onDeath")) {
            continue;
        }
        detonate(pawn);
    }
}

void FighterSystem::hashThing(Entity e, StateHasher& h) const {
    const entt::registry& reg = things_.registry();
    const auto cell = [&h](CellPos c) {
        h.add(c.x);
        h.add(c.y);
        h.add(c.level);
    };
    if (const Faction* faction = reg.try_get<Faction>(e)) {
        h.add(uint64_t{0xFAC7});
        h.add(faction->id);
    }
    if (const Pounce* p = reg.try_get<Pounce>(e)) {
        h.add(uint64_t{0x90C3});
        h.add(p->stepsLeft);
        h.add(p->readyAt);
        h.add(p->dirX);
        h.add(p->dirY);
        h.add(p->perStep);
    }
    if (const Hunter* k = reg.try_get<Hunter>(e)) {
        h.add(uint64_t{0x4B17});
        h.add(static_cast<int>(k->phase));
        h.add(entt::to_integral(k->prey));
        h.add(k->hasLair);
        cell(k->lair);
        h.add(k->until);
        h.add(k->aloneSince);
        h.add(k->wholeAtStrike);
        h.add(k->breaks);
        h.add(k->fromX);
        h.add(k->fromY);
    }
    if (const Suicide* s = reg.try_get<Suicide>(e)) {
        h.add(uint64_t{0x5D1E});
        h.add(s->fuseAt);
        h.add(s->fired);
    }
    if (const Fighter* f = reg.try_get<Fighter>(e)) {
        h.add(uint64_t{0xF16E});
        h.add(f->drafted);
        h.add(f->advances);
        cell(f->anchor);
        h.add(f->leash);
        h.add(f->moveOrdered);
        h.add(entt::to_integral(f->forcedTarget));
        h.add(entt::to_integral(f->forcedBuilding));
        h.add(f->onJob);
        h.add(entt::to_integral(f->target));
        h.add(f->hasSpot);
        cell(f->spot);
        cell(f->fireCell);
        h.add(static_cast<int>(f->fireStance));
        h.add(f->canFire);
        h.add(f->fallingBack);
        if (f->cowerUntil > 0) {
            h.add(f->cowerUntil);
        }
        if (f->panicUntil > 0) {
            h.add(f->panicUntil);
        }
        h.add(f->nextPlan);
        h.add(static_cast<int>(f->walk));
        h.add(static_cast<int>(f->repaths));
        h.add(f->path.slot);
        h.add(f->path.serial);
        h.add(static_cast<uint64_t>(f->known.size()));
        for (const KnownEnemy& k : f->known) {
            h.add(entt::to_integral(k.pawn));
            h.add(k.x);
            h.add(k.y);
            h.add(k.level);
            h.add(k.seenAt);
            if (!k.firsthand) {
                h.add(7);  // only when set, as below
            }
        }
        h.add(f->reactUntil);
        h.add(f->dodgeUntil);
        h.add(static_cast<int>(f->mode));
        h.add(f->defending);
        h.add(f->squad);
        h.add(f->hasGoal);
        cell(f->goal);
        h.add(f->retreat);
        h.add(entt::to_integral(f->rescuing));
        h.add(f->lifted);
        cell(f->rescueTo);
        // Stealth: only away from a new fighter's values, so hashes recorded before it still hold.
        if (f->alert != Alert::Alerted || f->onGuard || f->called || f->hasSuspect || f->suspect != kNoEntity) {
            h.add(static_cast<int>(f->alert));
            h.add(f->onGuard);
            h.add(f->called);
            h.add(f->alertAt);
            h.add(f->hasSuspect);
            h.add(f->suspectX);
            h.add(f->suspectY);
            h.add(entt::to_integral(f->suspect));
            h.add(f->suspectAt);
        }
        // Team play: likewise only away from a new fighter's values.
        if (f->role != TeamRole::None || f->roleSince != 0 || f->flankSide != 0 || f->lastCall != Callout::None ||
            f->calloutAt != 0 || f->alliesDown != 0 || f->allyDownAt != 0 || f->suppressedUntil != 0) {
            h.add(uint64_t{0x7EA3});
            h.add(static_cast<int>(f->role));
            h.add(f->roleSince);
            h.add(static_cast<int>(f->flankSide));
            h.add(static_cast<int>(f->lastCall));
            h.add(f->calloutAt);
            h.add(static_cast<int>(f->alliesDown));
            h.add(f->allyDownAt);
            h.add(f->suppressedUntil);
        }
    }
}

}  // namespace colony
