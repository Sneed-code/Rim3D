// How a hunting monster fights (def `race.hunter`; docs/design/monsters.md "Hunting"). It chooses prey by what it would
// cost to reach and to kill, stalks to a place near it that the guns can't see, strikes, breaks off when a strike goes
// badly, hides a while, and comes at them from another side. It breaks off only so many times: after that it stays in
// until it is dead. Everything it weighs is in metres, so the numbers in its def read as "worth walking this much
// further for". Part of the fighter system; paths keep out of fire and round guns by the pathfinder's own costs.
#include "ColonySim/Fighters.h"

#include "ColonySim/Animals.h"
#include "ColonySim/Colonist.h"
#include "ColonySim/Combat.h"
#include "ColonySim/Cover.h"
#include "ColonySim/Defs.h"
#include "ColonySim/Health.h"
#include "ColonySim/Hunter.h"
#include "ColonySim/Lights.h"
#include "ColonySim/Map.h"
#include "ColonySim/Melee.h"
#include "ColonySim/Movement.h"
#include "ColonySim/Raids.h"
#include "ColonySim/Regions.h"
#include "ColonySim/Things.h"

#include <algorithm>
#include <cmath>

namespace colony {

namespace {

// All ours: RimWorld has no such creature. Names are prefixed because Unreal's unity builds merge .cpp files together.
constexpr int kHuntSides = 16;              // directions looked in for a place to stalk to or hide in
constexpr float kHuntGunGround = 12.0f;     // metres one more gun on a place is worth
constexpr float kHuntSeenByPrey = 8.0f;     // metres: the prey can see the place
constexpr float kHuntLight = 8.0f;          // metres between full light and none
constexpr float kHuntDark = 0.3f;           // light below which prey counts as standing in the dark
constexpr float kHuntFacing = 5.0f;         // metres between before its prey and behind it
constexpr float kHuntKeepsLair = 6.0f;       // metres: nor a place it is already on its way to
constexpr float kHuntBeside = 14.0f;        // metres: somebody else of theirs right beside the place
constexpr float kHuntBesideRange = 7.0f;    // metres
constexpr float kHuntSameSide = 14.0f;      // metres: the side it came from last time
constexpr float kHuntHeight = 2.0f;         // metres for each metre above its prey
constexpr float kHuntKeepsPrey = 8.0f;      // metres: it doesn't change its mind for less
constexpr float kHuntAtHand = 20.0f;        // metres: prey it can lay hands on already
constexpr float kHuntNoWay = 1000.0f;       // metres: prey behind walls with no way in
constexpr float kHuntThere = 1.6f;          // metres from the place it was going to: it is there
constexpr float kHuntCrowd = 10.0f;         // metres round it in which enemies make a strike a bad one
constexpr float kHuntStepsPerSecond = 30.0f;

float huntDist(float ax, float ay, float bx, float by) {
    return std::hypot(ax - bx, ay - by);
}

float huntMiddle(int v) {
    return static_cast<float>(v) + 0.5f;
}

bool huntAlight(const Map& map, CellPos c) {
    const FireLayer* fires = c.level == 0 ? map.fireLayer() : nullptr;
    return fires != nullptr && fires->cost(static_cast<size_t>(c.y) * static_cast<size_t>(map.width()) + static_cast<size_t>(c.x)) > 0.0f;
}

const Def* huntDef(const Things& things, Entity pawn) {
    const Thing* thing = things.registry().try_get<Thing>(pawn);
    return thing != nullptr && thing->def.valid() ? &things.defs().get(thing->def) : nullptr;
}

}  // namespace

// How much it can still take: 1 unhurt, 0 with as much lost all told as its trunk holds, which is about what kills it.
float FighterSystem::huntWhole(Entity pawn) const {
    const Health* h = things_.registry().try_get<Health>(pawn);
    const float trunk = h != nullptr ? health_.partMaxHitPoints(pawn, 0) : 0.0f;
    if (trunk <= 0.0f) {
        return 1.0f;
    }
    float lost = 0.0f;
    for (const Injury& injury : h->injuries) {
        lost += injury.severity;
    }
    return std::clamp(1.0f - lost / trunk, 0.0f, 1.0f);
}

bool FighterSystem::fireBetween(const PawnInfo& self, float x, float y) const {
    if (map_.fireLayer() == nullptr) {
        return false;
    }
    const float len = huntDist(x, y, self.x, self.y);
    for (float t = 1.0f; t < len; t += 0.5f) {
        const CellPos c{static_cast<int>(std::floor(self.x + (x - self.x) * t / len)), static_cast<int>(std::floor(self.y + (y - self.y) * t / len)),
                        self.level};
        if (map_.inBounds(c) && huntAlight(map_, c)) {
            return true;
        }
    }
    return false;
}

// How far off an enemy is, as a hunter counts it: company and guns push it away, weakness and the dark bring it nearer.
float FighterSystem::huntMetres(Entity pawn, const KnownEnemy& known, const PawnInfo& enemy, const PawnInfo& self) const {
    const entt::registry& reg = things_.registry();
    float d = huntDist(known.x, known.y, self.x, self.y);
    const Def* def = huntDef(things_, pawn);
    if (def == nullptr) {
        return d;
    }
    const float companyRange = static_cast<float>(def->number("race.hunter.companyRange"));
    const float companyMetres = static_cast<float>(def->number("race.hunter.companyMetres"));
    const float gunMetres = static_cast<float>(def->number("race.hunter.gunMetres"));
    const float weakMetres = static_cast<float>(def->number("race.hunter.weakMetres"));
    for (const PawnInfo& p : pawns_) {
        if (p.pawn == enemy.pawn || p.faction != enemy.faction || !p.able || p.animal || p.level != known.level ||
            huntDist(p.x, p.y, known.x, known.y) > companyRange) {
            continue;
        }
        d += companyMetres + (p.turret || weaponRange(p.pawn) > 0.0f ? gunMetres : 0.0f);
    }
    const Gear* gear = reg.try_get<Gear>(enemy.pawn);
    if (weaponRange(enemy.pawn) > 0.0f) {
        d += gunMetres;
    } else if (gear == nullptr || gear->weapon == kNoEntity) {
        d -= weakMetres * 0.5f;  // empty hands
    }
    d -= weakMetres * (1.0f - huntWhole(enemy.pawn));
    const CellPos at = cellOf(Position{known.x, known.y, known.level});
    if (lights_ != nullptr && lights_->lightAt(at) < kHuntDark) {
        d -= static_cast<float>(def->number("race.hunter.darkMetres"));
    }
    if (huntDist(known.x, known.y, self.x, self.y) <= 3.0f) {
        d -= kHuntAtHand;
    }
    if (const Hunter* h = reg.try_get<Hunter>(pawn); h != nullptr && h->prey == enemy.pawn) {
        d -= h->phase == HuntPhase::Strike ? 3.0f * kHuntKeepsPrey : kHuntKeepsPrey;
    }
    if (!map_.regions().canReach(cellOf(Position{self.x, self.y, self.level}), at)) {
        d += kHuntNoWay;
    }
    return d;
}

bool FighterSystem::huntPlan(Entity pawn, Fighter& f, const PawnInfo& self) {
    entt::registry& reg = things_.registry();
    // (Raiders and colonists are people; looked at first because there are hundreds of them and the def is a slower look.)
    if (melee_ == nullptr || reg.any_of<Raider, Colonist, Animal>(pawn) || weaponRange(pawn) > 0.0f) {
        return false;
    }
    const Def* def = huntDef(things_, pawn);
    if (def == nullptr || !def->has("race.hunter")) {
        return false;
    }
    Hunter& h = reg.get_or_emplace<Hunter>(pawn);
    const PawnInfo* prey = info(f.target);
    if (prey == nullptr || prey->level != self.level || f.retreat || f.moveOrdered || f.forcedTarget != kNoEntity || f.leash > 0.0f) {
        h.phase = HuntPhase::Stalk;
        h.until = 0;
        h.hasLair = false;
        h.prey = kNoEntity;
        return false;  // under orders, or nothing to hunt
    }
    const auto number = [&](const char* path) { return static_cast<float>(def->number(path)); };
    const CellPos here = cellOf(Position{self.x, self.y, self.level});
    const FactionId side = sideOf(pawn);
    const auto guns = [&](CellPos c) { return danger_ != nullptr ? static_cast<float>(danger_->dangerAt(side, c)) / static_cast<float>(kDangerPerSource) : 0.0f; };
    const auto light = [&](CellPos c) { return lights_ != nullptr ? lights_->lightAt(c) : 0.0f; };
    const auto stands = [&](CellPos c) {
        return map_.inBounds(c) && map_.walkable(c) && map_.obstacleDm(c) == 0 && !map_.isDoor(c) && !huntAlight(map_, c) && map_.regions().canReach(here, c);
    };
    float px = prey->x;
    float py = prey->y;
    for (const KnownEnemy& k : f.known) {
        if (k.pawn == f.target) {
            px = k.x;  // where it last had it, not where it is
            py = k.y;
        }
    }
    const float away = huntDist(px, py, self.x, self.y);
    const float whole = huntWhole(pawn);
    const auto strike = [&]() {
        h.phase = HuntPhase::Strike;
        h.hasLair = false;
        h.wholeAtStrike = whole;
        h.fromX = self.x;
        h.fromY = self.y;
    };

    if (h.phase == HuntPhase::Away && now() >= h.until) {
        h.phase = HuntPhase::Stalk;
        h.until = 0;
        h.hasLair = false;
    }
    if (h.prey != f.target) {
        h.prey = f.target;
        if (h.phase == HuntPhase::Strike && away > number("race.hunter.strikeRange")) {
            h.phase = HuntPhase::Stalk;
            h.until = 0;
            h.hasLair = false;
        }
    }

    // A strike that costs it too much, with more than its prey about: off, to where no gun looks.
    if (h.phase == HuntPhase::Strike && h.wholeAtStrike - whole >= number("race.hunter.breakLoss") &&
        h.breaks < static_cast<int>(number("race.hunter.breaks"))) {
        int crowd = 0;
        float cx = 0.0f;
        float cy = 0.0f;
        for (const KnownEnemy& k : f.known) {
            const PawnInfo* p = info(k.pawn);
            if (p != nullptr && p->able && k.level == self.level && (weaponRange(k.pawn) > 0.0f || p->turret || huntDist(k.x, k.y, self.x, self.y) <= kHuntCrowd)) {
                ++crowd;
                cx += k.x;
                cy += k.y;
            }
        }
        if (crowd >= 2) {
            cx /= static_cast<float>(crowd);
            cy /= static_cast<float>(crowd);
            const float hideMin = number("race.hunter.hideMin");
            const float hideMax = number("race.hunter.hideMax");
            const float outNow = huntDist(self.x, self.y, cx, cy);
            float best = 0.0f;
            bool found = false;
            for (int i = 0; i < kHuntSides; ++i) {
                const float a = static_cast<float>(i) * 6.2831853f / static_cast<float>(kHuntSides);
                for (int ring = 0; ring < 3; ++ring) {
                    const float r = hideMin + (hideMax - hideMin) * 0.5f * static_cast<float>(ring);
                    const CellPos c = cellOf(Position{self.x + std::cos(a) * r, self.y + std::sin(a) * r, self.level});
                    if (!stands(c)) {
                        continue;
                    }
                    const float g = guns(c);
                    const float out = huntDist(huntMiddle(c.x), huntMiddle(c.y), cx, cy);
                    if (out < outNow + hideMin * 0.5f || g >= 1.0f) {
                        continue;  // seen there too: it had better go on biting
                    }
                    const float score = g * kHuntGunGround + light(c) * kHuntLight + r * 0.5f - out * 0.3f;
                    if (!found || score < best) {
                        found = true;
                        best = score;
                        h.lair = c;
                    }
                }
            }
            if (found) {
                h.phase = HuntPhase::Away;
                h.hasLair = true;
                ++h.breaks;
                h.until = now() + static_cast<int64_t>(number("race.hunter.hideSeconds") * kHuntStepsPerSecond);
            } else {
                h.wholeAtStrike = whole;  // nowhere to go: it goes on, and looks again after as much more
            }
        }
    }

    if (h.phase == HuntPhase::Stalk) {
        const float lairRange = number("race.hunter.lairRange");
        if (h.hasLair && huntDist(huntMiddle(h.lair.x), huntMiddle(h.lair.y), px, py) > lairRange * 1.6f) {
            h.hasLair = false;  // its prey has moved on
        }
        if (away > number("race.hunter.strikeRange")) {
            // Looked for again at every plan: what it knows of the guns changes as it goes.
            const bool going = h.hasLair;
            const CellPos was = h.lair;
            h.hasLair = false;
            const Posture* posture = reg.try_get<Posture>(f.target);
            const CellPos preyCell = cellOf(Position{px, py, self.level});
            const float preyHeight = map_.landHeight(px, py);
            const Viewpoint eye = Viewpoint::at(preyCell, Stance::Standing);
            const float back = h.breaks > 0 ? huntDist(h.fromX, h.fromY, px, py) : 0.0f;
            float best = 0.0f;
            for (int i = 0; i < kHuntSides; ++i) {
                const float a = static_cast<float>(i) * 6.2831853f / static_cast<float>(kHuntSides);
                const float dx = std::cos(a);
                const float dy = std::sin(a);
                for (int ring = 2; ring <= 4; ++ring) {
                    const float r = lairRange * 0.25f * static_cast<float>(ring);
                    const CellPos c = cellOf(Position{px + dx * r, py + dy * r, self.level});
                    if (!stands(c)) {
                        continue;
                    }
                    const float x = huntMiddle(c.x);
                    const float y = huntMiddle(c.y);
                    float score = guns(c) * kHuntGunGround + light(c) * kHuntLight + huntDist(x, y, self.x, self.y) * 0.35f;
                    score -= std::clamp(map_.landHeight(x, y) - preyHeight, -3.0f, 3.0f) * kHuntHeight;
                    if (posture != nullptr) {
                        score += (posture->facingX * dx + posture->facingY * dy) * kHuntFacing;
                    }
                    score -= going && std::abs(c.x - was.x) + std::abs(c.y - was.y) <= 3 ? kHuntKeepsLair : 0.0f;
                    for (const KnownEnemy& k : f.known) {
                        const PawnInfo* p = k.pawn != f.target ? info(k.pawn) : nullptr;
                        score += p != nullptr && p->able && k.level == self.level && huntDist(k.x, k.y, x, y) <= kHuntBesideRange ? kHuntBeside : 0.0f;
                    }
                    if (back > 0.1f) {
                        score += std::max(0.0f, ((h.fromX - px) * dx + (h.fromY - py) * dy) / back) * kHuntSameSide;
                    }
                    if ((!h.hasLair || score < best) && map_.cover().lineOfSight(eye, Viewpoint::at(c, Stance::Standing))) {
                        score += kHuntSeenByPrey;
                    }
                    if (!h.hasLair || score < best) {
                        h.hasLair = true;
                        best = score;
                        h.lair = c;
                    }
                }
            }
            if (h.until == 0) {
                h.until = now() + static_cast<int64_t>(number("race.hunter.stalkSeconds") * kHuntStepsPerSecond);
            }
        }
        // There, close enough already, or it has taken long enough about it: in.
        if (!h.hasLair || (h.until != 0 && now() >= h.until) || away <= number("race.hunter.lairRange") * 0.5f ||
            huntDist(huntMiddle(h.lair.x), huntMiddle(h.lair.y), self.x, self.y) <= kHuntThere) {
            strike();
        }
    }

    f.fallingBack = h.phase == HuntPhase::Away;
    planCharge(pawn, f, h.phase == HuntPhase::Strike ? chargeGoal(pawn, self, cellOf(Position{px, py, self.level}), px, py) : h.lair);
    return true;
}

// On its way round, or hiding: it passes up a fight, until somebody is at arm's length and it isn't running from them.
bool FighterSystem::huntHolds(Entity pawn, Fighter& f) {
    entt::registry& reg = things_.registry();
    Hunter* h = reg.try_get<Hunter>(pawn);
    if (h == nullptr || h->phase == HuntPhase::Strike || !h->hasLair) {
        return false;
    }
    const PawnInfo* self = info(pawn);
    if (self == nullptr) {
        return false;
    }
    if (h->phase == HuntPhase::Away && huntDist(huntMiddle(h->lair.x), huntMiddle(h->lair.y), self->x, self->y) > kHuntThere) {
        return true;
    }
    for (const PawnInfo& p : pawns_) {
        if (p.animal || p.faction == self->faction || !p.able || p.level != self->level || huntDist(p.x, p.y, self->x, self->y) > 6.0f ||
            !melee_->inReach(pawn, p.pawn)) {
            continue;
        }
        f.target = p.pawn;
        f.fallingBack = false;
        h->prey = p.pawn;
        h->phase = HuntPhase::Strike;
        h->hasLair = false;
        return false;
    }
    return true;
}

}  // namespace colony
