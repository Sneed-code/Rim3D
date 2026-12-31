// The two arts of empty hands: flurry of blows and guard (sneed 2026-12-31, docs/design/martial-arts.md).
#include "ColonySim/BodyMotion.h"
#include "ColonySim/Combat.h"
#include "ColonySim/Health.h"
#include "ColonySim/Map.h"
#include "ColonySim/Martial.h"
#include "ColonySim/Melee.h"
#include "ColonySim/Movement.h"
#include "ColonySim/Push.h"
#include "ColonySim/Random.h"
#include "ColonySim/Spares.h"
#include "ColonySim/Things.h"
#include "ColonySim/Thrown.h"

#include <algorithm>
#include <cmath>

namespace colony {

namespace {

constexpr float kHandsApproach = 18.0f;  // steps at the most that a flurry's first fist is held back for
constexpr float kHandsLastPush = 2.2f;  // the last kick drives them out of reach, so nobody ends up nose to nose
constexpr float kHandsSwish = 0.115f;  // seconds before a blow lands that it is heard coming
constexpr float kHandsSteps = 30.0f;
constexpr float kHandsRadians = 3.14159265f / 180.0f;
constexpr float kHandsStrikeArc = 0.35f;   // of its cosine: whoever is further to the side isn't met
constexpr float kHandsAhead = 0.75f;       // a flurry with nobody in it looks this far (cosine) round where it goes
constexpr float kGuardSpare = 0.18f;       // metres round head and feet, as a shield belt's

bool handsLives(const entt::registry& reg, Entity e) {
    const Health* h = reg.valid(e) ? reg.try_get<Health>(e) : nullptr;
    return h != nullptr && !h->dead && !h->downed && reg.all_of<Position, Posture>(e) && !reg.any_of<Held>(e);
}

}  // namespace

const MartialMove* MartialSystem::mine(Entity pawn, AbilityKind kind) const {
    const MartialMove* m = moves_.empty() ? nullptr : moveOf(pawn);
    const AbilityDef* a = m != nullptr ? abilities_.find(m->ability) : nullptr;
    return a != nullptr && a->kind == kind ? m : nullptr;
}

void MartialSystem::walk(Entity pawn, float dx, float dy) {
    if (MartialMove* m = mine(pawn, AbilityKind::Flurry); m != nullptr && std::isfinite(dx + dy)) {
        m->walkX = dx;
        m->walkY = dy;
    }
}

void MartialSystem::aim(Entity pawn, float ax, float ay, bool open) {
    MartialMove* m = mine(pawn, AbilityKind::Guard);
    const Position* at = m != nullptr && std::isfinite(ax + ay) ? things_.registry().try_get<Position>(pawn) : nullptr;
    if (at == nullptr) {
        return;
    }
    const float dx = open ? ax : ax - at->x, dy = open ? ay : ay - at->y;
    if (const float len = std::hypot(dx, dy); len > 1.0e-3f) {
        m->x = dx / len;
        m->y = dy / len;
    }
}

bool MartialSystem::leave(Entity pawn) {
    if (mine(pawn, AbilityKind::Flurry) == nullptr && mine(pawn, AbilityKind::Guard) == nullptr) {
        return false;
    }
    const Position& at = things_.registry().get<Position>(pawn);
    tell(*moveOf(pawn), "end", at.x, at.y, map_.heightAt(at.x, at.y, at.level) + 1.0f, 0.0f);
    moves_.erase(std::find_if(moves_.begin(), moves_.end(), [pawn](const MartialMove& m) { return m.pawn == pawn; }));
    melee_.freeAttacks(pawn);
    return true;
}

bool MartialSystem::steady(Entity pawn) const {
    const MartialMove* m = mine(pawn, AbilityKind::Flurry);
    return m != nullptr && m->phase != MartialPhase::End;
}

bool MartialSystem::guarding(Entity pawn) const {
    const MartialMove* m = mine(pawn, AbilityKind::Guard);
    return m != nullptr && m->phase == MartialPhase::Go && m->left > 0.0f;
}

bool MartialSystem::turnsItself(Entity pawn) const {
    return mine(pawn, AbilityKind::Flurry) != nullptr || mine(pawn, AbilityKind::Guard) != nullptr;
}

bool MartialSystem::anyGuard() const {
    return std::any_of(moves_.begin(), moves_.end(), [this](const MartialMove& m) { return guarding(m.pawn); });
}

void MartialSystem::turnTo(MartialMove& m, float dx, float dy, float perStep) const {
    const float len = std::hypot(dx, dy);
    if (len < 1.0e-3f) {
        return;
    }
    const float turn = std::atan2(m.dx * dy - m.dy * dx, m.dx * dx + m.dy * dy);
    const float by = std::clamp(turn, -perStep, perStep);
    const float c = std::cos(by), s = std::sin(by);
    const float x = m.dx * c - m.dy * s, y = m.dx * s + m.dy * c;
    const float unit = std::max(1.0e-6f, std::hypot(x, y));
    m.dx = x / unit;
    m.dy = y / unit;
    face(m.pawn, m.dx, m.dy);
    if (BodyMotion* bm = things_.registry().try_get<BodyMotion>(m.pawn); bm != nullptr && bm->clip.valid()) {
        bm->faceX = m.dx;  // the clip goes round with them
        bm->faceY = m.dy;
    }
}

// Whatever is in the hands is put away for it and comes back after; what is worn on the fists stays there.
void MartialSystem::handsAway(const MartialMove& m, const AbilityDef& a, const MartialNumbers& n) {
    if (!abilityBareHands(a.kind) || (a.kind == AbilityKind::Flurry && melee_.fistWeapon(m.pawn))) {
        return;
    }
    combat_.needHands(m.pawn, std::max(1, static_cast<int>(std::lround(n.windUp * kHandsSteps)) - 1));
}

bool MartialSystem::handsReady(Entity pawn, const AbilityDef& a) const {
    return !abilityBareHands(a.kind) || (a.kind == AbilityKind::Flurry && melee_.fistWeapon(pawn)) || combat_.handsFree(pawn);
}

// Whoever it is for: the nearest that way, those straight ahead first.
Entity MartialSystem::flurryTarget(Entity pawn, float dx, float dy, float range, float half, bool anybody) const {
    const entt::registry& reg = things_.registry();
    const Position& at = reg.get<Position>(pawn);
    Entity best = kNoEntity;
    float least = 1.0e9f;
    for (const auto [e, p, posture] : reg.view<const Position, const Posture>().each()) {
        (void)posture;
        const float ox = p.x - at.x, oy = p.y - at.y, d = std::hypot(ox, oy);
        if (e == pawn || p.level != at.level || d > range + combat_.motion().bodyRadius(e) || !things_.spawned(e) || !handsLives(reg, e) ||
            reg.any_of<Thrown>(e) || !hits(pawn, e) || (!anybody && !foe(pawn, e))) {
            continue;
        }
        const float ahead = d > 0.05f ? (ox * dx + oy * dy) / d : 1.0f;
        const float score = d + 1.5f * (1.0f - ahead);
        if (ahead >= half && (score < least || (score == least && e < best))) {
            least = score;
            best = e;
        }
    }
    return best;
}

float MartialSystem::flurryRoom(const MartialMove& m, const FlurryBlow& b, Entity target) const {
    const float own = combat_.motion().bodyRadius(m.pawn), other = combat_.motion().bodyRadius(target);
    return std::max(own + other + flurry_.nearest, b.ahead * combat_.motion().sizeScale(m.pawn) + b.into * other);
}

void MartialSystem::flurry(MartialMove& m, const MartialNumbers& n, Rng& rng) {
    entt::registry& reg = things_.registry();
    const float fast = flurry_.seconds / std::max(0.2f, n.seconds);  // the clip's time in theirs
    // Somebody a few strides off: the first fist is slower on its way till they are near enough for it to land.
    bool waits = false;
    if (m.at == 0 && !m.targets.empty() && !flurry_.blows.empty() && m.left < kHandsApproach && things_.spawned(m.targets.front())) {
        const Position& to = reg.get<Position>(m.targets.front());
        const Position& own = reg.get<Position>(m.pawn);
        const float far = std::hypot(to.x - own.x, to.y - own.y) - flurryRoom(m, flurry_.blows.front(), m.targets.front());
        const float until = std::max(0.0f, flurry_.blows.front().at / fast * kHandsSteps - static_cast<float>(m.step));
        if (far > 0.8f * (until + 1.0f) * n.speed / kHandsSteps) {
            waits = until < 1.0f || static_cast<int>(m.left) % 3 != 2;
            m.left += 1.0f;
            m.step -= waits ? 1 : 0;
        }
    }
    BodyMotion* bm = reg.try_get<BodyMotion>(m.pawn);
    if (bm != nullptr && bm->clip.valid()) {
        bm->rate = waits ? 0.0f : fast;
        bm->scale = 0.0f;
    }
    const float time = static_cast<float>(m.step) / kHandsSteps * fast;
    // Whoever it was for is dead, down or gone: the rest is for the next one there, or for the air.
    Entity target = m.targets.empty() ? kNoEntity : m.targets.front();
    if (target != kNoEntity && (!handsLives(reg, target) || !things_.spawned(target) || reg.get<Position>(target).level != reg.get<Position>(m.pawn).level)) {
        target = flurryTarget(m.pawn, m.dx, m.dy, 0.5f * n.range, 0.0f, false);
        m.targets.clear();
        if (target != kNoEntity) {
            m.targets.push_back(target);
        }
    }
    const int count = static_cast<int>(flurry_.blows.size());
    const FlurryBlow* next = m.at < count ? &flurry_.blows[static_cast<size_t>(m.at)] : nullptr;
    const Position at = reg.get<Position>(m.pawn);
    const float most = n.speed / kHandsSteps;
    float want = 0.0f;
    if (target != kNoEntity) {
        const Position to = reg.get<Position>(target);
        const float ox = to.x - at.x, oy = to.y - at.y, d = std::hypot(ox, oy);
        turnTo(m, ox, oy, n.turn * kHandsRadians / kHandsSteps);
        // As far off as the next blow needs, there when it lands: after them when they give way, a little back when they come on.
        const FlurryBlow& b = next != nullptr ? *next : flurry_.blows.back();
        const float until = std::max(1.0f, (b.at - time) / fast * kHandsSteps + 1.0f);
        want = std::clamp((d - flurryRoom(m, b, target)) / until, -flurry_.back / kHandsSteps, most);
    } else {
        if (bm != nullptr && bm->clip.valid()) {
            const float size = combat_.motion().sizeScale(m.pawn);
            want = (combat_.motion().forwardAt(bm->clip, time) - combat_.motion().forwardAt(bm->clip, std::max(0.0f, time - fast / kHandsSteps))) * size;
        }
        if (std::hypot(m.walkX, m.walkY) > 1.0e-4f) {
            turnTo(m, m.walkX, m.walkY, 0.4f * n.turn * kHandsRadians / kHandsSteps);  // it goes where their feet go
        }
    }
    m.goes += std::clamp(want - m.goes, -2.0f * flurry_.gains, flurry_.gains);
    float gx = m.dx * m.goes + m.walkX * n.pace, gy = m.dy * m.goes + m.walkY * n.pace;
    m.walkX = 0.0f;
    m.walkY = 0.0f;
    if (target != kNoEntity) {
        // Never inside whoever it is, whatever the feet want.
        const Position& to = reg.get<Position>(target);
        const float room = combat_.motion().bodyRadius(m.pawn) + combat_.motion().bodyRadius(target) + flurry_.nearest;
        const float ox = to.x - at.x, oy = to.y - at.y, d = std::max(1.0e-3f, std::hypot(ox, oy));
        const float along = (gx * ox + gy * oy) / d, free = std::max(0.0f, d - room);
        if (along > free) {
            gx -= ox / d * (along - free);
            gy -= oy / d * (along - free);
        }
    }
    if (std::hypot(gx, gy) > 1.0e-4f) {
        (void)combat_.motion().sweep(m.pawn, gx, gy);
    }
    if (!waits && next != nullptr && time >= next->at - kHandsSwish && time - fast / kHandsSteps < next->at - kHandsSwish) {
        tell(m, "swish", at.x, at.y, map_.heightAt(at.x, at.y, at.level) + next->high * combat_.motion().sizeScale(m.pawn), next->head ? 3.0f : next->kick ? 2.0f : 1.0f, target);  // for the ear
    }
    // The last kick finds the head, high or low.
    if (next != nullptr && next->head) {
        const float size = combat_.motion().sizeScale(m.pawn);
        float high = next->high * size;
        std::vector<HitboxView> boxes;
        if (target != kNoEntity && combat_.hitboxesOf(target, boxes)) {
            const int head = combat_.hitboxPart(target, "head");
            const float floor = map_.heightAt(at.x, at.y, at.level);
            for (const HitboxView& box : boxes) {
                if (box.part == head && head >= 0) {
                    high = (box.box ? box.az : 0.5f * (box.az + box.bz)) - floor;
                    break;
                }
            }
        }
        high = std::clamp(high, 0.45f * size, 1.12f * next->high * size);
        m.kick = m.kick <= 0.0f ? high : m.kick + std::clamp(high - m.kick, -0.05f, 0.05f);
    }
    while (!waits && next != nullptr && time + 0.25f * fast / kHandsSteps >= next->at) {
        flurryBlow(m, n, *next, rng);
        ++m.at;
        next = m.at < count ? &flurry_.blows[static_cast<size_t>(m.at)] : nullptr;
        if (!reg.valid(m.pawn) || !reg.all_of<Position>(m.pawn)) {
            return;
        }
    }
}

float MartialSystem::flurryKicks(const MartialMove& m, const MartialNumbers& n) const {
    if (flurry_.blows.empty() || (m.phase != MartialPhase::Go && m.phase != MartialPhase::End)) {
        return 0.0f;
    }
    // Up with the leg, whole as it lands, and out of it again as the leg comes down.
    const float time = m.phase == MartialPhase::Go ? static_cast<float>(m.step) / kHandsSteps * flurry_.seconds / std::max(0.2f, n.seconds)
                                                   : flurry_.seconds + static_cast<float>(m.step) / kHandsSteps;
    const float lands = flurry_.blows.back().at;
    const float u = std::clamp(time < lands ? (time - lands + 0.17f) / 0.17f : (lands + 0.20f - time) / 0.20f, 0.0f, 1.0f);
    return u * u * (3.0f - 2.0f * u);
}

void MartialSystem::flurryBlow(MartialMove& m, const MartialNumbers& n, const FlurryBlow& b, Rng& rng) {
    (void)rng;
    entt::registry& reg = things_.registry();
    const Position at = reg.get<Position>(m.pawn);
    const float size = combat_.motion().sizeScale(m.pawn);
    const float floor = map_.heightAt(at.x, at.y, at.level);
    const float z = floor + (b.head && m.kick > 0.0f ? m.kick : b.high * size);
    const float reach = b.ahead * size;
    Entity target = m.targets.empty() ? kNoEntity : m.targets.front();
    if (target == kNoEntity) {
        target = flurryTarget(m.pawn, m.dx, m.dy, reach + 0.15f, kHandsAhead, true);  // whoever walks into it
    }
    tell(m, b.head ? "highkick" : b.kick ? "kick" : "punch", at.x + m.dx * reach, at.y + m.dy * reach, z, static_cast<float>(m.at), target);
    if (target != kNoEntity) {
        const Position to = reg.get<Position>(target);
        const float ox = to.x - at.x, oy = to.y - at.y, d = std::max(1.0e-3f, std::hypot(ox, oy));
        if (d > flurryRoom(m, b, target) + flurry_.late || (ox * m.dx + oy * m.dy) / d < kHandsStrikeArc) {
            return;  // past them
        }
        MoveBlow blow;
        blow.target = target;
        blow.kind = SoulsAttack::Light;
        blow.damage = n.damage * (b.kick ? n.kick : 1.0f);
        blow.poise = n.poise * (b.kick ? n.kick : 1.0f);
        blow.guard = n.guard;
        blow.push = n.push * (b.head ? kHandsLastPush : 1.0f);
        blow.stop = b.head ? n.stop : 0.0f;  // only the last, or five blows would stutter (docs/design/hitstop.md)
        blow.noAnswer = true;  // nothing takes them out of it
        blow.fists = b.kick || !melee_.fistWeapon(m.pawn);
        blow.part = b.head ? "head" : "torso";
        blow.swing = b.swing;
        blow.reels = b.reels;
        melee_.moveBlow(m.pawn, blow);
        return;
    }
    // Nobody there: what stands in the way gets it, as from any swing.
    if (spares_ != nullptr && spares_->buildings(m.pawn)) {
        return;
    }
    const TraceHit hit = combat_.trace(at.x, at.y, z, at.x + m.dx * (reach + 0.2f), at.y + m.dy * (reach + 0.2f), z, at.level, m.pawn, CellPos{-1, -1, 0}, false);
    DefId type;
    float power = 0.0f, penetration = 0.0f;
    if (hit.kind == ProjectileHitKind::Building && hit.thing != kNoEntity && reg.valid(hit.thing) && melee_.fistBlow(m.pawn, type, power, penetration)) {
        combat_.damageStruck(hit, power * n.damage * (b.kick ? n.kick : 1.0f), true);
        tell(m, "thud", hit.x, hit.y, hit.z, power, reg.valid(hit.thing) ? hit.thing : kNoEntity);
    }
}

GuardBall MartialSystem::guardBall(Entity pawn) const {
    GuardBall ball;
    const MartialMove* m = mine(pawn, AbilityKind::Guard);
    const MartialNumbers* n = m != nullptr ? numbers(m->ability) : nullptr;
    const entt::registry& reg = things_.registry();
    if (n == nullptr || !reg.valid(pawn) || !reg.all_of<Position>(pawn)) {
        return ball;
    }
    const Position& at = reg.get<Position>(pawn);
    const float tall = combat_.standsTall(pawn);
    ball.radius = std::max(0.8f, 0.5f * tall + kGuardSpare);
    ball.x = at.x;
    ball.y = at.y;
    ball.z = map_.heightAt(at.x, at.y, at.level) + combat_.carriedHigh(pawn) + 0.5f * tall;
    ball.dx = m->dx;
    ball.dy = m->dy;
    ball.arc = n->arc * kHandsRadians;
    ball.left = m->left;
    return ball;
}

bool MartialSystem::guardTakes(Entity pawn, float amount, float x, float y, float z) {
    MartialMove* m = mine(pawn, AbilityKind::Guard);
    if (m == nullptr || !guarding(pawn) || amount > m->left + 1.0e-3f) {
        return false;
    }
    m->left = std::max(0.0f, m->left - amount);
    tell(*m, m->left > 0.0f ? "guarded" : "burst", x, y, z, amount);
    return true;
}

float MartialSystem::pastGuard(Entity pawn, float amount, float fromX, float fromY) {
    if (moves_.empty() || !guarding(pawn)) {
        return amount;
    }
    const GuardBall ball = guardBall(pawn);
    const float ox = fromX - ball.x, oy = fromY - ball.y, d = std::hypot(ox, oy);
    if (d < 1.0e-3f || (ox * ball.dx + oy * ball.dy) / d < std::cos(ball.arc)) {
        return amount;
    }
    if (amount <= 0.0f) {
        return -1.0f;
    }
    MartialMove* m = mine(pawn, AbilityKind::Guard);
    const float takes = std::min(m->left, amount);
    m->left -= takes;
    tell(*m, m->left > 1.0e-3f ? "guarded" : "burst", ball.x + ox / d * ball.radius, ball.y + oy / d * ball.radius, ball.z + 0.2f * ball.radius, takes);
    return amount - takes;
}

Entity MartialSystem::guardAcross(float x0, float y0, float z0, float x1, float y1, float z1, Entity by, float maxT, float& t) const {
    Entity best = kNoEntity;
    t = maxT;
    const float dx = x1 - x0, dy = y1 - y0, dz = z1 - z0, a = dx * dx + dy * dy + dz * dz;
    if (a < 1.0e-8f) {
        return best;
    }
    for (const MartialMove& m : moves_) {
        if (m.pawn == by || !guarding(m.pawn)) {
            continue;
        }
        const GuardBall ball = guardBall(m.pawn);
        const float ox = x0 - ball.x, oy = y0 - ball.y, oz = z0 - ball.z;
        const float c = ox * ox + oy * oy + oz * oz - ball.radius * ball.radius, b = 2.0f * (ox * dx + oy * dy + oz * dz), disc = b * b - 4.0f * a * c;
        if (ball.radius <= 0.0f || c <= 0.0f || disc < 0.0f) {
            continue;  // from inside, or past it
        }
        const float in = (-b - std::sqrt(disc)) / (2.0f * a);
        if (in < 0.0f || in >= t) {
            continue;
        }
        const float hx = ox + dx * in, hy = oy + dy * in;
        if ((hx * ball.dx + hy * ball.dy) / ball.radius < std::cos(ball.arc)) {
            continue;  // where it is open
        }
        best = m.pawn;
        t = in;
    }
    return best;
}

}  // namespace colony
