// Fighters that hurt with a look (docs/design/onlooker.md "How it fights"): they hang back and look, then come in and bite, then hang back.
// The looking itself is GazeSystem's.
#include "ColonySim/Fighters.h"

#include "ColonySim/Combat.h"
#include "ColonySim/Gaze.h"
#include "ColonySim/Health.h"
#include "ColonySim/Hunter.h"
#include "ColonySim/Melee.h"
#include "ColonySim/Movement.h"
#include "ColonySim/Things.h"

#include <algorithm>
#include <cmath>
#include <vector>

namespace colony {

namespace {

constexpr float kGazeFightReach = 2.6f;  // metres: somebody this close it bites
constexpr float kGazeFightTurn = 0.10f;  // radians a step it turns to them
constexpr int64_t kGazeFightFresh = 45;  // steps since it last saw somebody that it still looks for them

}  // namespace

bool FighterSystem::gazeStep(Entity pawn, Fighter& f, Rng& rng) {
    const GazeSpec* spec = gaze_->specOf(pawn);
    if (spec == nullptr || f.alert != Alert::Alerted || f.mode != FightMode::Fight || now() < f.panicUntil) {
        return false;
    }
    entt::registry& reg = things_.registry();
    const PawnInfo* target = info(f.target);
    if (target == nullptr || (melee_ != nullptr && melee_->winding(pawn))) {
        return false;
    }
    const Position pos = reg.get<Position>(pawn);
    const float dx = target->x - pos.x;
    const float dy = target->y - pos.y;
    const float d = std::sqrt(dx * dx + dy * dy);
    const bool sees = target->level == pos.level && gaze_->sees(pawn, target->pawn);
    if (sees && d > kGazeFightReach) {
        std::vector<Entity> who{target->pawn};
        for (const KnownEnemy& k : f.known) {
            const PawnInfo* p = info(k.pawn);
            if (p != nullptr && p->able && p->pawn != target->pawn && p->level == pos.level && now() - k.seenAt <= kGazeFightFresh && who.size() < 6) {
                who.push_back(p->pawn);
            }
        }
        gaze_->lookAt(pawn, who, rng);
    }
    const Hunter* hunter = reg.try_get<Hunter>(pawn);
    if (f.drafted || f.onJob || f.moveOrdered || (hunter != nullptr && hunter->phase != HuntPhase::Strike)) {
        return false;  // it still creeps about: that is the hunt's
    }
    Gazer& g = gaze_->on(pawn);
    if (g.closeAt == 0 || now() >= g.farAt) {
        g.closeAt = now() + spec->farSteps / 2 + static_cast<int>(rng.below(static_cast<uint32_t>(std::max(1, spec->farSteps / 2))));
        g.farAt = g.closeAt + spec->nearSteps;
    }
    if (!sees || d < spec->keep || d > spec->range * 0.85f || now() >= g.closeAt) {
        return false;  // in, to where it sees them or can bite them
    }
    if (f.walk != 0 || f.hasSpot) {
        stop(pawn, f);
        f.hasSpot = false;
    }
    f.canFire = false;
    if (Posture* way = reg.try_get<Posture>(pawn); way != nullptr && d > 0.01f) {
        const float at = std::atan2(way->facingY, way->facingX);
        const float to = std::atan2(dy, dx);
        const float turn = std::clamp(std::remainder(to - at, 6.2831853f), -kGazeFightTurn, kGazeFightTurn);
        way->facingX = std::cos(at + turn);
        way->facingY = std::sin(at + turn);
    }
    if (now() >= f.nextPlan) {
        f.nextPlan = now() + rules_.planEvery;
        ridePlan(pawn, f);  // it goes on seeing and choosing, and leaves its place be
    }
    return true;
}

}  // namespace colony
