// Fighters that cast (docs/design/abilities.md "Who casts by themselves"): whoever knows shadowbolt or frost nova and isn't led by the player
// uses them, by the same rules as the player: mana, waits, a weapon that is put away for it, and a blow that knocks them off it.
#include "ColonySim/Fighters.h"

#include "ColonySim/Abilities.h"
#include "ColonySim/Combat.h"
#include "ColonySim/FrostNova.h"
#include "ColonySim/Health.h"
#include "ColonySim/Movement.h"
#include "ColonySim/Spells.h"
#include "ColonySim/Things.h"

#include <algorithm>
#include <cmath>
#include <string>

namespace colony {

namespace {

constexpr int kCastEvery = 12;            // steps between two thoughts of it
constexpr int64_t kCastFresh = 12;        // steps since they saw whom it is for
constexpr float kCastNovaShare = 0.7f;    // of its radius: nearer than that they won't be out of it in time
constexpr float kCastNovaClose = 3.5f;    // metres: near enough to be a danger by themselves
constexpr float kCastBoltNear = 4.0f;     // metres: nearer there is no time for it
constexpr float kCastBoltShare = 0.8f;    // of its range

float castDist(float ax, float ay, float bx, float by) { return std::hypot(ax - bx, ay - by); }

}  // namespace

bool FighterSystem::spellStep(Entity pawn, Fighter& f) {
    entt::registry& reg = things_.registry();
    if (const SpellCast* cast = spells_->castOf(pawn)) {
        stop(pawn, f);
        combat_.cancelAim(pawn);
        if (cast->lock != kNoEntity) {
            const PawnInfo* at = info(cast->lock);
            if (at == nullptr || !at->able) {
                spells_->putOut(pawn);  // down already: it is kept for the next
            }
        }
        return true;
    }
    if ((now() + static_cast<int64_t>(entt::to_integral(pawn))) % kCastEvery != 0 || f.known.empty() || f.mode != FightMode::Fight || f.alert != Alert::Alerted || f.moveOrdered ||
        now() < f.panicUntil) {
        return false;
    }
    const PawnInfo* self = info(pawn);
    const Def& race = things_.defs().get(reg.get<Thing>(pawn).def);
    if (self == nullptr || self->animal || race.text("race.intelligence") != "Humanlike") {
        return false;
    }
    if (const Shooter* shooter = reg.try_get<Shooter>(pawn); shooter != nullptr && shooter->phase == ShotPhase::Firing) {
        return false;
    }
    const bool stranger = sideOf(pawn) != kPlayerFaction;
    if (stranger && !abilities_->foesCast) {
        return false;
    }
    std::string why;
    // The feet of whoever has come too near.
    for (const AbilityDef& a : abilities_->abilities()) {
        if (a.kind != AbilityKind::FrostNova && a.kind != AbilityKind::Shadowbolt) {
            continue;
        }
        if (stranger && !abilities_->knows(pawn, a.defName)) {
            abilities_->teach(pawn, a.defName);
        }
        why.clear();
        if (!abilities_->ready(pawn, a, why)) {
            continue;
        }
        if (a.kind == AbilityKind::FrostNova) {
            const NovaNumbers* n = nova_ != nullptr ? nova_->numbers(a.defName) : nullptr;
            if (n == nullptr) {
                continue;
            }
            int in = 0;
            bool close = false;
            for (const KnownEnemy& k : f.known) {
                const PawnInfo* p = info(k.pawn);
                if (p == nullptr || !p->able || p->turret || p->level != self->level || nova_->held(k.pawn) || nova_->holdFor(k.pawn, *n) <= 0.0f) {
                    continue;
                }
                const float d = castDist(self->x, self->y, p->x, p->y);
                in += d <= n->radius * kCastNovaShare ? 1 : 0;
                close = close || d <= kCastNovaClose;
            }
            // Two of them, or one that is on top of somebody who would rather have them far off.
            if ((in >= 2 || (in == 1 && close && (weaponRange(pawn) > 0.0f || badlyHurt(pawn)))) && spells_->cast(pawn, a.defName, self->x, self->y, 0.0f, false, kNoEntity, why)) {
                stop(pawn, f);
                combat_.cancelAim(pawn);
                return true;
            }
            continue;
        }
        const PawnInfo* target = info(f.target);
        const SpellNumbers* n = spells_->numbers(a.defName);
        if (target == nullptr || n == nullptr || !target->able) {
            continue;
        }
        const auto seen = std::find_if(f.known.begin(), f.known.end(), [&](const KnownEnemy& k) { return k.pawn == f.target; });
        const float d = castDist(self->x, self->y, target->x, target->y);
        if (seen == f.known.end() || now() - seen->seenAt > kCastFresh || d < kCastBoltNear || d > a.range * kCastBoltShare) {
            continue;
        }
        float x = 0.0f, y = 0.0f, z = 0.0f;
        if (!spells_->lockAt(f.target, x, y, z)) {
            continue;
        }
        // Only where it really gets to them: not into a wall, nor into a friend's back.
        if (spells_->path(pawn, *n, 1.0f, x, y, z, false, f.target).hit != f.target || !spells_->cast(pawn, a.defName, x, y, z, false, f.target, why)) {
            continue;
        }
        spells_->release(pawn, why);  // it goes as soon as it is ready
        stop(pawn, f);
        combat_.cancelAim(pawn);
        return true;
    }
    return false;
}

}  // namespace colony
