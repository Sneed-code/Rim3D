// Danger-aware paths (docs/design/danger-paths.md): each side's shared danger map, drawn from the enemy guns its
// fighters know of. One map per side every kDangerRebuildSteps, never a check per pawn, so it stays cheap with
// hundreds of fighters.

#include "ColonySim/DangerMap.h"
#include "ColonySim/Defense.h"
#include "ColonySim/Fighters.h"
#include "ColonySim/Health.h"
#include "ColonySim/Hunter.h"
#include "ColonySim/Things.h"

#include <map>
#include <vector>

namespace colony {

FactionId FighterSystem::avoidFor(Entity pawn) const {
    if (danger_ == nullptr) {
        return 0;
    }
    if (weaponRange(pawn) <= 0.0f) {
        // A hunter goes round the guns on its way to its prey's side and when it breaks off; its strike goes straight in.
        const Hunter* h = things_.registry().try_get<Hunter>(pawn);
        if (h == nullptr || h->phase == HuntPhase::Strike || !h->hasLair) {
            return 0;
        }
    }
    return sideOf(pawn);  // an ally of the player shares the player's map
}

void FighterSystem::rebuildDanger() {
    if (danger_ == nullptr || now() % kDangerRebuildSteps != 0) {
        return;
    }
    const entt::registry& reg = things_.registry();
    // What each side knows: per enemy, the latest sighting among all its fighters. Maps keep it in a fixed order.
    std::map<FactionId, std::map<Entity, KnownEnemy>> known;
    for (const auto [pawn, f] : reg.view<const Fighter>().each()) {
        const Health* h = reg.try_get<Health>(pawn);
        if (h != nullptr && h->dead) {
            continue;
        }
        std::map<Entity, KnownEnemy>& side = known[sideOf(pawn)];
        for (const KnownEnemy& k : f.known) {
            const auto [it, added] = side.emplace(k.pawn, k);
            const KnownEnemy& had = it->second;
            if (!added && (k.seenAt > had.seenAt || (k.seenAt == had.seenAt && (k.x < had.x || (k.x == had.x && k.y < had.y))))) {
                it->second = k;
            }
        }
    }
    // Sides with a map but no fighters left lose it.
    for (const FactionId faction : danger_->factions()) {
        if (known.count(faction) == 0) {
            danger_->clear(faction);
        }
    }
    for (const auto& [faction, enemies] : known) {
        dangerSources_.clear();
        for (const auto& [enemy, k] : enemies) {
            if (k.level != 0 || !reg.valid(enemy)) {
                continue;
            }
            const Health* h = reg.try_get<Health>(enemy);
            if (h != nullptr && (h->dead || h->downed)) {
                continue;
            }
            float range = 0.0f;
            if (reg.all_of<Turret>(enemy)) {
                range = defense_ != nullptr ? defense_->turretRange(reg.get<Thing>(enemy).def) : 0.0f;
            } else {
                range = weaponRange(enemy);
            }
            if (range > 0.0f) {
                dangerSources_.push_back(DangerSource{k.x, k.y, range, 1});
            }
        }
        danger_->rebuild(faction, dangerSources_);
    }
}

}  // namespace colony
