#include "ColonySim/FrostNova.h"
#include "ColonySim/Martial.h"

#include "ColonySim/BodyMotion.h"
#include "ColonySim/Clock.h"
#include "ColonySim/Combat.h"
#include "ColonySim/Fighters.h"
#include "ColonySim/Flung.h"
#include "ColonySim/Glide.h"
#include "ColonySim/Hash.h"
#include "ColonySim/Health.h"
#include "ColonySim/Levitate.h"
#include "ColonySim/Map.h"
#include "ColonySim/Melee.h"
#include "ColonySim/Movement.h"
#include "ColonySim/Parkour.h"
#include "ColonySim/Push.h"
#include "ColonySim/Random.h"
#include "ColonySim/Resonance.h"
#include "ColonySim/Riding.h"
#include "ColonySim/Snapshot.h"
#include "ColonySim/Surge.h"
#include "ColonySim/Things.h"
#include "ColonySim/Thrown.h"

#include <algorithm>
#include <cmath>

// Dash, heroic leap, whirlwind, steel wind strike: docs/design/martial-arts.md.

namespace colony {

namespace {

constexpr float kMartialSteps = 30.0f;
constexpr float kMartialTurn = 6.2831853f;
constexpr float kMartialAhead = 0.85f;     // metres the point is ahead of whoever dashes
constexpr float kMartialSide = 0.42f;      // half as wide as the lane they need
constexpr float kMartialSpent = 0.22f;     // with less than this share of its speed left it is over
constexpr int kMartialBackSteps = 5;
constexpr float kMartialAlong = 0.6f;  // which way a dash throws whoever it goes through
constexpr float kMartialAside = 0.8f;
constexpr const char* kMartialThrust = "Motion_SS_Riposte";  // the one thrust that is a straight one, a spear's
constexpr const char* kMartialDashTwo = "Motion_DashTwo";  // what a dash looks like, both hands on the weapon
constexpr const char* kMartialDashOne = "Motion_DashOne";
constexpr const char* kMartialWhirl = "Motion_Whirlwind";
constexpr const char* kMartialLeapTwo = "Motion_LeapTwo";  // down on them into a crouch, both hands on the weapon
constexpr const char* kMartialLeapOne = "Motion_LeapOne";
constexpr float kMartialGustTop = 14.0f;   // metres a second the wind of a dash gives at most

int martialSteps(float seconds) { return std::max(1, static_cast<int>(std::lround(seconds * kMartialSteps))); }

float martialWrap(float a) {
    while (a < 0.0f) {
        a += kMartialTurn;
    }
    while (a >= kMartialTurn) {
        a -= kMartialTurn;
    }
    return a;
}

}  // namespace

MartialSystem::MartialSystem(Things& things, Map& map, CombatSystem& combat, HealthSystem& health, MeleeSystem& melee, ParkourSystem& parkour,
                             FlungSystem& flung, AbilitySystem& abilities, PushSystem& push, const DefDatabase& defs, const GameTime& time)
    : things_(things), map_(map), combat_(combat), health_(health), melee_(melee), parkour_(parkour), flung_(flung), abilities_(abilities), push_(push),
      defs_(defs), time_(time) {
    readNumbers(defs);
}

void MartialSystem::readNumbers(const TunedDefs& defs) {
    numbers_.clear();
    flurry_ = FlurryRules{};
    if (const Def* rules = defs.find("Rules", "FlurryRules")) {
        const auto num = [&](const std::string& key, float& value) { value = static_cast<float>(rules->number(key.c_str(), static_cast<double>(value))); };
        flurry_.clip = rules->text("clip");
        num("seconds", flurry_.seconds);
        num("nearest", flurry_.nearest);
        num("back", flurry_.back);
        num("gains", flurry_.gains);
        num("late", flurry_.late);
        for (size_t i = 0; i < rules->count("blows"); ++i) {
            const std::string base = "blows." + std::to_string(i) + ".";
            FlurryBlow b;
            num(base + "at", b.at);
            num(base + "ahead", b.ahead);
            num(base + "into", b.into);
            num(base + "high", b.high);
            b.kick = rules->number((base + "kick").c_str(), 0.0) > 0.5;
            b.head = rules->number((base + "head").c_str(), 0.0) > 0.5;
            (void)soulsSwingFromName(rules->text((base + "swing").c_str(), "Thrust"), b.swing);
            b.reels = rules->number((base + "reels").c_str(), 0.0) > 0.5;
            flurry_.blows.push_back(b);
        }
    }
    for (const AbilityDef& a : abilities_.abilities()) {
        if (!abilityMartial(a.kind)) {
            continue;
        }
        const Def& def = defs.get(a.def);
        MartialNumbers n;
        const auto num = [&](const char* key, float& value) {
            value = std::max(0.0f, static_cast<float>(def.number((std::string("move.") + key).c_str(), static_cast<double>(value))));
        };
        n.range = a.range;
        num("seconds", n.seconds);
        num("windUp", n.windUp);
        num("recover", n.recover);
        num("speed", n.speed);
        num("force", n.force);
        num("damage", n.damage);
        num("poise", n.poise);
        num("guard", n.guard);
        num("push", n.push);
        num("stop", n.stop);
        num("radius", n.radius);
        num("landing", n.landing);
        num("far", n.far);
        num("around", n.around);
        num("rise", n.rise);
        num("wind", n.wind);
        num("wake", n.wake);
        num("turns", n.turns);
        num("pace", n.pace);
        num("strike", n.strike);
        n.strikes = std::clamp(static_cast<int>(std::lround(def.number("move.strikes", 5.0))), 1, 30);
        num("kick", n.kick);
        num("turn", n.turn);
        num("holds", n.holds);
        num("arc", n.arc);
        const auto mind = [&](const char* key, float& value) {
            value = std::max(0.0f, static_cast<float>(def.number((std::string("ai.") + key).c_str(), static_cast<double>(value))));
        };
        mind("stuck", n.mind.stuck);
        mind("least", n.mind.least);
        mind("heavy", n.mind.heavy);
        mind("hurt", n.mind.hurt);
        mind("soon", n.mind.soon);
        mind("many", n.mind.many);
        mind("behind", n.mind.behind);
        mind("dodge", n.mind.dodge);
        mind("think", n.mind.think);
        n.arc = std::clamp(n.arc, 5.0f, 180.0f);
        n.wake = std::min(6.0f, n.wake);
        n.speed = std::max(1.0f, n.speed);
        n.far = std::min(1.0f, n.far);
        n.radius = std::clamp(n.radius, 0.5f, 20.0f);
        numbers_.emplace_back(a.defName, n);
    }
}

const MartialNumbers* MartialSystem::numbers(const std::string& ability) const {
    for (const auto& [name, n] : numbers_) {
        if (name == ability) {
            return &n;
        }
    }
    return nullptr;
}

const MartialMove* MartialSystem::moveOf(Entity pawn) const {
    for (const MartialMove& m : moves_) {
        if (m.pawn == pawn) {
            return &m;
        }
    }
    return nullptr;
}

bool MartialSystem::carries(Entity pawn) const {
    const MartialMove* m = moveOf(pawn);
    const AbilityDef* a = m != nullptr ? abilities_.find(m->ability) : nullptr;
    return a != nullptr && a->kind != AbilityKind::Whirlwind;
}

bool MartialSystem::foe(Entity pawn, Entity other) const {
    return (foes_ && foes_(pawn, other)) || melee_.focusOf(pawn) == other;
}

bool MartialSystem::hits(Entity pawn, Entity other) const {
    return spares_ == nullptr || !(*spares_)(pawn, other);
}

bool MartialSystem::first(MartialMove& m, Entity thing) const {
    const auto at = std::lower_bound(m.met.begin(), m.met.end(), thing);
    if (at != m.met.end() && *at == thing) {
        return false;
    }
    m.met.insert(at, thing);
    return true;
}

void MartialSystem::face(Entity pawn, float dx, float dy) const {
    if (Posture* p = things_.registry().try_get<Posture>(pawn); p != nullptr && (dx != 0.0f || dy != 0.0f)) {
        p->facingX = dx;
        p->facingY = dy;
    }
}

void MartialSystem::tell(const MartialMove& m, const char* what, float x, float y, float z, float amount, Entity target) const {
    const AbilityDef* a = abilities_.find(m.ability);
    if (events_ == nullptr || a == nullptr) {
        return;
    }
    Event e;
    e.type = EventType::Martial;
    e.thing = m.pawn;
    e.target = target;
    e.def = a->def;
    e.x = x;
    e.y = y;
    e.z = z;
    const Position* at = things_.registry().valid(m.pawn) ? things_.registry().try_get<Position>(m.pawn) : nullptr;
    e.cell = CellPos{static_cast<int>(std::floor(x)), static_cast<int>(std::floor(y)), at != nullptr ? at->level : 0};
    e.amount = amount;
    e.message = what;
    events_->push_back(std::move(e));
}

void MartialSystem::play(MartialMove& m, const MotionClip* clip, int steps, bool feetFree) {
    entt::registry& reg = things_.registry();
    if (clip == nullptr || !combat_.motion().hasClips(m.pawn)) {
        return;
    }
    const Posture& p = reg.get<Posture>(m.pawn);
    combat_.motion().stop(m.pawn);
    if (!combat_.motion().playTimed(m.pawn, clip->def, clip->hitSeconds, steps, p.facingX, p.facingY, false)) {
        return;
    }
    combat_.motion().setLayers(m.pawn, false, feetFree);
    reg.get<BodyMotion>(m.pawn).scale = 0.0f;  // the move takes the body along, not the clip
}

void MartialSystem::hold(Entity pawn, bool on, float seconds) {
    BodyMotion* bm = things_.registry().try_get<BodyMotion>(pawn);
    const MotionClip* c = bm != nullptr ? combat_.motion().clip(bm->clip) : nullptr;
    if (c == nullptr) {
        return;
    }
    bm->rate = on ? 0.0f : std::clamp((c->seconds - bm->time) / std::max(0.05f, seconds), 0.1f, 8.0f);
}

void MartialSystem::begin(MartialMove& m, MartialPhase phase, float seconds) {
    m.phase = phase;
    m.step = 0;
    m.steps = martialSteps(seconds);
}

void MartialSystem::finish(MartialMove& m, const MartialNumbers& n) {
    begin(m, MartialPhase::End, n.recover);
    hold(m.pawn, false, n.recover);
    // Where it took them is where they stand now: a drafted one doesn't walk back to where it began.
    entt::registry& reg = things_.registry();
    if (Fighter* f = reg.try_get<Fighter>(m.pawn); f != nullptr && reg.all_of<Position>(m.pawn)) {
        f->anchor = cellOf(reg.get<Position>(m.pawn));
        f->spot = f->anchor;
        f->fireCell = f->anchor;
        f->walk = 0;
    }
    if (Mover* mover = reg.try_get<Mover>(m.pawn)) {
        mover->path.clear();  // found while they were under way: it leads back
        mover->vx = 0.0f;
        mover->vy = 0.0f;
    }
}

bool MartialSystem::clearWay(Entity pawn, float x0, float y0, float x1, float y1, int level) const {
    const float d = std::hypot(x1 - x0, y1 - y0);
    const int bits = std::max(1, static_cast<int>(std::ceil(d / 0.25f)));
    for (int i = 1; i <= bits; ++i) {
        const float u = static_cast<float>(i) / static_cast<float>(bits);
        if (!combat_.motion().fits(pawn, x0 + (x1 - x0) * u, y0 + (y1 - y0) * u, level)) {
            return false;
        }
    }
    return true;
}

// A place to strike it from: on the side they come from, else a little round.
bool MartialSystem::placeBy(Entity pawn, Entity target, float fromX, float fromY, float& x, float& y) const {
    const entt::registry& reg = things_.registry();
    if (!reg.valid(target) || !reg.all_of<Position>(target)) {
        return false;
    }
    const Position& t = reg.get<Position>(target);
    const float d = std::hypot(fromX - t.x, fromY - t.y);
    const float room = std::clamp(0.72f * melee_.reach(pawn), 0.75f, 1.6f) + std::max(0.0f, combat_.motion().bodyRadius(target) - 0.25f);
    if (d <= room) {
        x = fromX;
        y = fromY;
        return true;  // there already
    }
    const float ux = (fromX - t.x) / d, uy = (fromY - t.y) / d;
    for (const float turn : {0.0f, 0.5f, -0.5f, 1.0f, -1.0f, 1.6f, -1.6f}) {
        const float c = std::cos(turn), s = std::sin(turn);
        x = t.x + (ux * c - uy * s) * room;
        y = t.y + (ux * s + uy * c) * room;
        if (clearWay(pawn, fromX, fromY, x, y, t.level) && clearWay(pawn, x, y, t.x + (x - t.x) * 0.6f, t.y + (y - t.y) * 0.6f, t.level)) {
            return true;
        }
    }
    return false;
}

std::vector<Entity> MartialSystem::marks(Entity pawn, const AbilityDef& ability, Entity lock) const {
    std::vector<Entity> out;
    const entt::registry& reg = things_.registry();
    const MartialNumbers* n = numbers(ability.defName);
    if (n == nullptr || !reg.valid(pawn) || !reg.all_of<Position>(pawn)) {
        return out;
    }
    const Position at = reg.get<Position>(pawn);
    std::vector<Entity> near;
    for (const auto [e, p, posture] : reg.view<const Position, const Posture>().each()) {
        (void)posture;
        const Health* h = reg.try_get<Health>(e);
        if (e == pawn || p.level != at.level || std::hypot(p.x - at.x, p.y - at.y) > n->range || !things_.spawned(e) || h == nullptr || h->dead || h->downed ||
            reg.any_of<Thrown, Held>(e) || (e != lock && !foe(pawn, e))) {
            continue;
        }
        near.push_back(e);
    }
    std::sort(near.begin(), near.end());
    // From one to whoever is nearest to there, the one they are locked on to first.
    float x = at.x, y = at.y;
    while (static_cast<int>(out.size()) < n->strikes && !near.empty()) {
        size_t best = near.size();
        float least = 1.0e9f, bx = 0.0f, by = 0.0f;
        for (size_t i = 0; i < near.size(); ++i) {
            const Position& p = reg.get<Position>(near[i]);
            const float d = (near[i] == lock && out.empty() ? 0.0f : 1.0f) * std::hypot(p.x - x, p.y - y);
            float px = 0.0f, py = 0.0f;
            if (d < least && placeBy(pawn, near[i], x, y, px, py)) {
                least = d;
                best = i;
                bx = px;
                by = py;
            }
        }
        if (best == near.size()) {
            break;
        }
        out.push_back(near[best]);
        near.erase(near.begin() + static_cast<std::ptrdiff_t>(best));
        x = bx;
        y = by;
    }
    return out;
}

bool MartialSystem::start(Entity pawn, const std::string& ability, float ax, float ay, float az, bool open, Entity lock, std::string& why) {
    entt::registry& reg = things_.registry();
    const AbilityDef* a = abilities_.find(ability);
    const MartialNumbers* n = numbers(ability);
    if (a == nullptr || n == nullptr) {
        why = "that is no martial art";
        return false;
    }
    if (!abilities_.ready(pawn, *a, why)) {
        return false;
    }
    if (!std::isfinite(ax + ay + az)) {
        why = "aim somewhere first";
        return false;
    }
    MartialMove m;
    m.pawn = pawn;
    m.ability = ability;
    m.health = abilities_.hitPoints(pawn);
    const bool guard = a->kind == AbilityKind::Guard;
    const bool bare = abilityBareHands(a->kind);
    if (!abilities_.composed(pawn, 0.0f, m.health, guard && legsHeld_ && legsHeld_(pawn)) || !reg.all_of<Posture>(pawn)) {
        why = "they can't do that now";
        return false;
    }
    if (reg.any_of<Rider, Gliding, Casting, Levitating, Traverse, Hang>(pawn) || combat_.rollLocked(pawn) || (!bare && combat_.switching(pawn)) || moveOf(pawn) != nullptr || (held_ && held_(pawn)) ||
        melee_.soulsStunned(pawn)) {
        why = "not now";
        return false;
    }
    if (bare && reg.get<Posture>(pawn).stance == Stance::Prone) {
        why = "get up first";
        return false;
    }
    if (a->kind != AbilityKind::Guard && reg.all_of<FeetHeld>(pawn)) {  // (a guard stands still anyway)
        why = "their feet are frozen to the ground";
        return false;
    }
    if (!bare && !melee_.armed(pawn)) {
        why = "it takes a melee weapon in the hands";
        return false;
    }
    if (a->kind == AbilityKind::Whirlwind && !melee_.twoHander(pawn)) {
        why = "it takes a two-handed weapon";
        return false;
    }
    const Position at = reg.get<Position>(pawn);
    const Posture posture = reg.get<Posture>(pawn);
    if (lock == pawn || !things_.exists(lock) || !reg.all_of<Position>(lock) || reg.get<Position>(lock).level != at.level) {
        lock = kNoEntity;
    }
    if (lock != kNoEntity) {
        ax = reg.get<Position>(lock).x;
        ay = reg.get<Position>(lock).y;
        open = false;
    }
    m.dx = open ? ax : ax - at.x;
    m.dy = open ? ay : ay - at.y;
    float far = std::hypot(m.dx, m.dy);
    if (far < 0.05f) {
        m.dx = posture.facingX;
        m.dy = posture.facingY;
        far = std::max(1.0e-3f, std::hypot(m.dx, m.dy));
    }
    m.dx /= far;
    m.dy /= far;
    m.x = at.x;
    m.y = at.y;
    if (a->kind == AbilityKind::Flurry) {
        // Set on whoever they are locked on to, if near enough to get to, else on an enemy that way; with nobody there it goes that way.
        const Entity on = lock != kNoEntity && far <= n->range + combat_.motion().bodyRadius(lock) ? lock : flurryTarget(pawn, m.dx, m.dy, n->range, 0.4f, false);
        if (on != kNoEntity) {
            m.targets.push_back(on);
            m.dx = reg.get<Position>(on).x - at.x;
            m.dy = reg.get<Position>(on).y - at.y;
            const float l = std::max(1.0e-3f, std::hypot(m.dx, m.dy));
            m.dx /= l;
            m.dy /= l;
        }
    } else if (guard) {
        m.left = n->holds;
        m.x = m.dx;
        m.y = m.dy;
    }
    int whole = martialSteps(n->windUp) + martialSteps(n->recover);
    if (a->kind == AbilityKind::SteelWind) {
        m.targets = marks(pawn, *a, lock);
        if (m.targets.empty()) {
            why = "no enemy within reach of it";
            return false;
        }
        whole += static_cast<int>(m.targets.size()) * (martialSteps(n->strike) + 12);
    } else if (a->kind == AbilityKind::Leap) {
        JetJumpSpec spec;
        spec.range = n->range;
        spec.warmupSeconds = n->windUp;
        spec.speed = n->speed;
        spec.maxRise = n->rise;
        spec.minArc = std::min(1.4f, n->rise);
        spec.arcPerMetre = 0.24f;
        // Down in front of whoever it is aimed at, not on their head.
        const float reach = open ? n->range : std::max(1.2f, far - (lock != kNoEntity ? 0.75f * melee_.reach(pawn) : 0.0f));
        if (!parkour_.jetJump(pawn, at.x + m.dx * reach, at.y + m.dy * reach, spec, time_.steps, why)) {
            return false;
        }
        whole = reg.get<Traverse>(pawn).steps + martialSteps(n->recover);
    } else {
        whole += martialSteps(n->seconds);
    }
    abilities_.pay(pawn, *a);
    abilities_.rest(pawn, *a);
    melee_.holdAttacks(pawn, whole);
    if (Mover* mover = reg.try_get<Mover>(pawn)) {
        mover->path.clear();
        mover->vx = 0.0f;
        mover->vy = 0.0f;
    }
    if (bare) {
        const float wx = m.dx, wy = m.dy;  // they turn to it, they don't jump round
        const float len = std::max(1.0e-3f, std::hypot(posture.facingX, posture.facingY));
        m.dx = posture.facingX / len;
        m.dy = posture.facingY / len;
        turnTo(m, wx, wy, n->turn * kMartialTurn / 360.0f / kMartialSteps);
        handsAway(m, *a, *n);
    } else {
        face(pawn, m.dx, m.dy);
    }
    begin(m, MartialPhase::Wind, n->windUp);
    switch (a->kind) {
        case AbilityKind::Dash:
            m.left = n->range;
            // A straight thrust with every weapon: that of most is a leap with a whole turn in it, which a dash has no time for.
            {
                const MotionClip* own = melee_.moveClip(pawn, SoulsAttack::Thrust);
                const MotionClip* dash = own != nullptr && own == combat_.motion().clip(kMartialThrust) ? own : combat_.motion().clip(melee_.twoHander(pawn) ? kMartialDashTwo : kMartialDashOne);
                play(m, dash != nullptr && dash->hitSeconds > 0.0f ? dash : own, m.steps + 2, false);
            }
            break;
        case AbilityKind::Leap:
            m.steps = reg.get<Traverse>(pawn).steps;
            begin(m, MartialPhase::Go, static_cast<float>(m.steps) / kMartialSteps);
            {
                const MotionClip* land = combat_.motion().clip(melee_.twoHander(pawn) ? kMartialLeapTwo : kMartialLeapOne);
                play(m, land != nullptr && land->hitSeconds > 0.0f ? land : melee_.moveClip(pawn, SoulsAttack::JumpHeavy), m.steps, false);
            }
            break;
        case AbilityKind::Whirlwind:
            play(m, combat_.motion().clip(combat_.motion().clipId(kMartialWhirl)), m.steps, true);
            break;
        default: break;
    }
    moves_.insert(std::lower_bound(moves_.begin(), moves_.end(), pawn, [](const MartialMove& o, Entity e) { return o.pawn < e; }), m);
    tell(m, "begin", at.x, at.y, map_.heightAt(at.x, at.y, at.level) + 1.0f, static_cast<float>(whole) / kMartialSteps, lock);
    return true;
}

void MartialSystem::stop(Entity pawn) {
    for (MartialMove& m : moves_) {
        const AbilityDef* a = m.pawn == pawn ? abilities_.find(m.ability) : nullptr;
        const MartialNumbers* n = a != nullptr ? numbers(m.ability) : nullptr;
        if (n != nullptr && (a->kind == AbilityKind::Whirlwind || abilityBareHands(a->kind)) && m.phase != MartialPhase::End) {
            finish(m, *n);
            if (abilityBareHands(a->kind)) {
                melee_.freeAttacks(pawn);
                const Position& at = things_.registry().get<Position>(pawn);
                tell(m, "end", at.x, at.y, map_.heightAt(at.x, at.y, at.level) + 1.0f, 0.0f);
            }
        }
    }
}

void MartialSystem::strikeFar(Entity pawn, Entity met, float damage, Rng& rng) const {
    const DefId blunt = defs_.idOf("DamageTypes", "Blunt");
    if (!blunt.valid() || damage < 0.5f) {
        return;
    }
    HitFrom from;
    from.known = true;
    from.x = things_.registry().get<Position>(pawn).x;
    from.y = things_.registry().get<Position>(pawn).y;
    combat_.noteHurt(met, pawn);
    combat_.strikePawn(met, blunt, damage, 0.0f, rng, from);
}

// One step of the way: whoever and whatever stands in it is run into by the one rule (Push.h).
void MartialSystem::dash(MartialMove& m, const MartialNumbers& n, Rng& rng) {
    (void)rng;
    entt::registry& reg = things_.registry();
    const float full = n.range / static_cast<float>(martialSteps(n.seconds));
    float want = std::min(m.left, full * m.pace);
    PushMover mover;
    mover.kg = push_.massOf(m.pawn);
    mover.force = n.force;
    const auto slowed = [&](float keeps) {
        m.pace *= std::pow(std::clamp(keeps, 0.0f, 1.0f), 0.5f);
        want = std::min(want, full * m.pace);
    };
    // People first: the point is ahead of the body.
    struct Met {
        Entity who;
        float along;
    };
    std::vector<Met> met;
    const Position from = reg.get<Position>(m.pawn);
    for (const auto [e, at, posture] : reg.view<const Position, const Posture>().each()) {
        (void)posture;
        const float ox = at.x - from.x, oy = at.y - from.y;
        const float along = ox * m.dx + oy * m.dy;
        const float side = std::fabs(ox * m.dy - oy * m.dx);
        const float wide = combat_.motion().bodyRadius(e);
        if (e != m.pawn && at.level == from.level && along > -0.1f && along < want + kMartialAhead + wide && side < kMartialSide + wide && things_.spawned(e) &&
            !reg.any_of<Held>(e)) {
            met.push_back(Met{e, along});
        }
    }
    std::sort(met.begin(), met.end(), [](const Met& l, const Met& r) { return l.along != r.along ? l.along < r.along : l.who < r.who; });
    for (const Met& one : met) {
        if (!first(m, one.who) || !reg.valid(one.who)) {
            continue;
        }
        const Health* h = reg.try_get<Health>(one.who);
        if (h != nullptr && h->dead) {
            continue;  // over it
        }
        const Position at = reg.get<Position>(one.who);
        const float z = map_.heightAt(at.x, at.y, at.level) + 1.1f;
        mover.speed = full * m.pace * kMartialSteps;
        if (!hits(m.pawn, one.who)) {
            // Not one to hurt: shouldered aside, to the side they are on.
            const float side = (at.x - from.x) * -m.dy + (at.y - from.y) * m.dx >= 0.0f ? 1.0f : -1.0f;
            combat_.motion().push(one.who, -m.dy * side, m.dx * side, 0.7f, 8);
            continue;
        }
        const PushResult what = push_.tryPawn(mover, one.who);  // as it stands before the blow
        MoveBlow blow;
        blow.target = one.who;
        blow.kind = SoulsAttack::Thrust;
        blow.damage = n.damage;
        blow.poise = n.poise;
        blow.guard = n.guard;
        blow.push = 0.0f;
        blow.stop = n.stop;
        melee_.moveBlow(m.pawn, blow);
        if (what.outcome == PushOutcome::Stop) {
            m.stopped = true;
            tell(m, "stopped", at.x, at.y, z, mover.speed, one.who);
            return;
        }
        if (reg.valid(one.who) && things_.spawned(one.who)) {
            // Whoever is run through is thrown out of the way, to the side they stand on: nobody goes through a body.
            float px = m.dx, py = m.dy;
            if (what.outcome == PushOutcome::Through) {
                const float side = (at.x - from.x) * -m.dy + (at.y - from.y) * m.dx >= -0.02f ? 1.0f : -1.0f;
                px = m.dx * kMartialAlong - m.dy * side * kMartialAside;
                py = m.dy * kMartialAlong + m.dx * side * kMartialAside;
            }
            push_.pawn(m.pawn, mover, one.who, px, py);
        }
        tell(m, what.outcome == PushOutcome::Through ? "through" : "shove", at.x, at.y, z, what.speed, one.who);
        slowed(what.keeps);
    }
    // Then what stands: broken through, or it stands.
    for (int tries = 0; tries < 4 && want > 0.0f; ++tries) {
        const Position at = reg.get<Position>(m.pawn);
        float free = 0.0f;
        const float look = want + 0.15f;
        const int bits = std::max(1, static_cast<int>(std::ceil(look / 0.15f)));
        bool blocked = false;
        for (int i = 1; i <= bits && !blocked; ++i) {
            const float d = look * static_cast<float>(i) / static_cast<float>(bits);
            blocked = !combat_.motion().fits(m.pawn, at.x + m.dx * d, at.y + m.dy * d, at.level);
            free = blocked ? free : d;
        }
        if (!blocked) {
            break;
        }
        mover.speed = full * m.pace * kMartialSteps;
        Entity thing = kNoEntity;
        for (const float ahead : {0.2f, 0.45f, 0.7f}) {
            for (const float side : {0.0f, 0.25f, -0.25f}) {
                const float x = at.x + m.dx * (free + ahead) - m.dy * side, y = at.y + m.dy * (free + ahead) + m.dx * side;
                const CellPos c{static_cast<int>(std::floor(x)), static_cast<int>(std::floor(y)), at.level};
                const Entity e = map_.inBounds(c) ? map_.buildingAt(c) : kNoEntity;
                const Footprint* foot = e != kNoEntity && reg.valid(e) ? reg.try_get<Footprint>(e) : nullptr;
                if (thing == kNoEntity && foot != nullptr && (foot->blocksMovement || foot->isDoor)) {
                    thing = e;
                }
            }
        }
        const float x = at.x + m.dx * (free + 0.4f), y = at.y + m.dy * (free + 0.4f);
        const float z = map_.heightAt(at.x, at.y, at.level) + 1.1f;
        // Told to leave buildings alone, they stop short of one.
        const PushResult what = thing != kNoEntity && spares_ != nullptr && spares_->buildings(m.pawn) ? PushResult{} : thing != kNoEntity ? push_.built(m.pawn, mover, thing, m.dx, m.dy, z) : push_.tree(mover, x, y, at.level, m.dx, m.dy);
        if (what.outcome != PushOutcome::Through) {
            want = std::min(want, std::max(0.0f, free - 0.05f));
            m.stopped = true;
            tell(m, "stopped", x, y, z, mover.speed, thing);
            break;
        }
        tell(m, "through", x, y, z, mover.speed, thing);
        slowed(what.keeps);
    }
    // And whatever lies about loose.
    mover.speed = full * m.pace * kMartialSteps;
    const bool sparesBuilt = spares_ != nullptr && spares_->buildings(m.pawn);
    FlungSystem::Blow kick;
    kick.from = m.pawn;
    kick.by = m.pawn;
    kick.kg = mover.kg;
    kick.vx = m.dx * mover.speed * 0.5f;
    kick.vy = m.dy * mover.speed * 0.5f;
    kick.hardness = flung_.rules().bodyHardness;
    if (!sparesBuilt) {
        (void)flung_.shoveLoose(from.x + m.dx * 0.6f, from.y + m.dy * 0.6f, map_.heightAt(from.x, from.y, from.level) + 0.3f, from.level, 0.5f, kick);
    }
    if (want > 0.0f) {
        const float went = combat_.motion().sweep(m.pawn, m.dx * want, m.dy * want);
        m.left -= std::max(went, 0.35f * want);
        gust(m, n, went);
    }
    face(m.pawn, m.dx, m.dy);
}

void MartialSystem::slam(MartialMove& m, const MartialNumbers& n, Rng& rng) {
    entt::registry& reg = things_.registry();
    m.landed = true;
    const Position at = reg.get<Position>(m.pawn);
    const float floor = map_.heightAt(at.x, at.y, at.level);
    tell(m, "land", at.x, at.y, floor, n.radius);
    PushMover mover;
    mover.kg = push_.massOf(m.pawn);
    mover.force = n.force;
    std::vector<Entity> near;
    for (const auto [e, p, posture] : reg.view<const Position, const Posture>().each()) {
        (void)posture;
        if (e != m.pawn && p.level == at.level && std::hypot(p.x - at.x, p.y - at.y) < n.radius + combat_.motion().bodyRadius(e) && things_.spawned(e) &&
            hits(m.pawn, e)) {
            near.push_back(e);
        }
    }
    std::sort(near.begin(), near.end());
    for (const Entity e : near) {
        if (!reg.valid(e) || !things_.spawned(e)) {
            continue;
        }
        const Position p = reg.get<Position>(e);
        const float ox = p.x - at.x, oy = p.y - at.y;
        const float d = std::hypot(ox, oy);
        const TraceHit wall = combat_.trace(at.x, at.y, floor + 0.7f, p.x, p.y, map_.heightAt(p.x, p.y, p.level) + 0.7f, at.level, m.pawn, CellPos{-1, -1, 0}, false);
        if (wall.kind != ProjectileHitKind::None && wall.t < 0.95f) {
            continue;
        }
        const Health* h = reg.try_get<Health>(e);
        const bool lives = h != nullptr && !h->dead;
        const float force = 1.0f - (1.0f - n.far) * std::clamp(d / n.radius, 0.0f, 1.0f);
        const float ahead = d > 0.05f ? (ox * m.dx + oy * m.dy) / d : 1.0f;
        if (lives && d <= melee_.reach(m.pawn) + combat_.motion().bodyRadius(e) && ahead > 0.3f) {
            MoveBlow blow;
            blow.target = e;
            blow.kind = SoulsAttack::Heavy;
            blow.damage = n.damage;
            blow.poise = n.poise;
            blow.guard = n.guard;
            blow.push = 0.0f;
            blow.knocks = true;
            blow.stop = n.stop;
            melee_.moveBlow(m.pawn, blow);
        } else if (lives) {
            strikeFar(m.pawn, e, n.around * force, rng);
        }
        if (!reg.valid(e) || !things_.spawned(e)) {
            continue;
        }
        mover.speed = n.landing * force;
        push_.pawn(m.pawn, mover, e, d > 0.05f ? ox / d : m.dx, d > 0.05f ? oy / d : m.dy);
    }
    // The air it drives out goes on over the ground, to whom and what the blow itself didn't reach.
    if (surge_ == nullptr) {
        return;
    }
    const uint64_t seed = splitMix64((static_cast<uint64_t>(time_.steps) << 20) ^ uint64_t{entt::to_integral(m.pawn)});
    if (const uint32_t air = surge_->start(m.pawn, m.ability, at.x, at.y, floor, m.dx, m.dy, 0.0f, at.level, seed); air != 0) {
        for (const Entity e : near) {
            surge_->reached(air, e);
        }
    }
}

// The air a dash drags along: loose things beside its way are blown aside and after it, the light ones far.
void MartialSystem::gust(MartialMove& m, const MartialNumbers& n, float went) {
    if (n.wind <= 0.0f || n.wake <= 0.0f || (spares_ != nullptr && spares_->buildings(m.pawn))) {
        return;
    }
    const entt::registry& reg = things_.registry();
    const Position at = reg.get<Position>(m.pawn);
    const int r = static_cast<int>(n.wake + went) + 1;
    const int mx = static_cast<int>(std::floor(at.x)), my = static_cast<int>(std::floor(at.y));
    for (int cy = my - r; cy <= my + r; ++cy) {
        for (int cx = mx - r; cx <= mx + r; ++cx) {
            const CellPos c{cx, cy, at.level};
            if (!map_.inBounds(c)) {
                continue;
            }
            const float ox = static_cast<float>(cx) + 0.5f - at.x, oy = static_cast<float>(cy) + 0.5f - at.y;
            const float along = ox * m.dx + oy * m.dy;
            const float side = oy * m.dx - ox * m.dy;  // to their left
            if (along > 0.3f || along < -went - 0.7f || std::fabs(side) > n.wake) {
                continue;  // it comes behind them
            }
            std::vector<Entity> loose = things_.itemsAt(c);
            if (const Entity b = map_.buildingAt(c); b != kNoEntity && reg.valid(b) && reg.all_of<Position, Thing>(b)) {
                loose.push_back(b);
            }
            for (const Entity e : loose) {
                if (!reg.valid(e) || flung_.find(e) != nullptr || !flung_.loose(e) || !hits(m.pawn, e) || !first(m, e)) {
                    continue;
                }
                const float goes = std::min(kMartialGustTop, n.wind * m.pace * (1.0f - 0.5f * std::fabs(side) / n.wake) * std::pow(std::max(0.05f, flung_.massKg(e)), -0.36f));
                const float aside = side >= 0.0f ? kMartialAside : -kMartialAside;
                if (goes > flung_.rules().loose) {
                    (void)flung_.fling(e, (m.dx * kMartialAlong - m.dy * aside) * goes, (m.dy * kMartialAlong + m.dx * aside) * goes, 0.8f + 0.3f * goes, m.pawn);
                }
            }
        }
    }
}

void MartialSystem::whirl(MartialMove& m, const MartialNumbers& n, Rng& rng) {
    (void)rng;
    entt::registry& reg = things_.registry();
    const float turn = kMartialTurn * n.turns / static_cast<float>(std::max(1, m.steps));
    const float before = m.angle;
    m.angle += turn;
    if (static_cast<int>(m.angle / kMartialTurn) != static_cast<int>(before / kMartialTurn)) {
        m.met.clear();  // a new time round
        tell(m, "swing", reg.get<Position>(m.pawn).x, reg.get<Position>(m.pawn).y, map_.heightAt(reg.get<Position>(m.pawn).x, reg.get<Position>(m.pawn).y, reg.get<Position>(m.pawn).level) + 1.2f, n.turns);
    }
    const Position at = reg.get<Position>(m.pawn);
    const float zero = std::atan2(m.dy, m.dx);
    face(m.pawn, std::cos(zero + m.angle), std::sin(zero + m.angle));
    const float reach = melee_.reach(m.pawn);
    std::vector<Entity> near;
    for (const auto [e, p, posture] : reg.view<const Position, const Posture>().each()) {
        (void)posture;
        const float ox = p.x - at.x, oy = p.y - at.y;
        const float d = std::hypot(ox, oy);
        const float wide = combat_.motion().bodyRadius(e);
        if (e == m.pawn || p.level != at.level || d > reach + wide || !things_.spawned(e) || reg.any_of<Held>(e)) {
            continue;
        }
        const Health* h = reg.try_get<Health>(e);
        // The edge goes over them in this step.
        if (h != nullptr && !h->dead && martialWrap(std::atan2(oy, ox) - zero - before) < turn && hits(m.pawn, e)) {
            near.push_back(e);
        }
    }
    std::sort(near.begin(), near.end());
    for (const Entity e : near) {
        if (!first(m, e) || !reg.valid(e) || !things_.spawned(e)) {
            continue;
        }
        MoveBlow blow;
        blow.target = e;
        blow.kind = SoulsAttack::Heavy;
        blow.damage = n.damage;
        blow.poise = n.poise;
        blow.guard = n.guard;
        blow.push = n.push;
        blow.stop = n.stop;
        melee_.moveBlow(m.pawn, blow);
        if (reg.any_of<KnockedDown, Stunned>(m.pawn)) {
            return;  // it was turned against them
        }
    }
    // What stands in the way of the blade is struck once a time round.
    if (spares_ != nullptr && spares_->buildings(m.pawn)) {
        return;
    }
    const float way = zero + m.angle;
    const float z = map_.heightAt(at.x, at.y, at.level) + 1.0f;
    const TraceHit hit = combat_.trace(at.x, at.y, z, at.x + std::cos(way) * reach, at.y + std::sin(way) * reach, z, at.level, m.pawn, CellPos{-1, -1, 0}, false);
    if (hit.kind == ProjectileHitKind::Building && hit.thing != kNoEntity && reg.valid(hit.thing) && first(m, hit.thing)) {
        DefId type;
        float power = 0.0f, penetration = 0.0f;
        if (melee_.passingBlow(m.pawn, type, power, penetration)) {
            combat_.damageStruck(hit, power * n.damage, true);
            tell(m, "clang", hit.x, hit.y, hit.z, power, reg.valid(hit.thing) ? hit.thing : kNoEntity);
        }
    }
}

bool MartialSystem::nextMark(MartialMove& m, const MartialNumbers& n) {
    const entt::registry& reg = things_.registry();
    const Position at = reg.get<Position>(m.pawn);
    for (; m.at < static_cast<int>(m.targets.size()); ++m.at) {
        const Entity e = m.targets[static_cast<size_t>(m.at)];
        const Health* h = reg.valid(e) ? reg.try_get<Health>(e) : nullptr;
        if (h == nullptr || h->dead || !things_.spawned(e) || !reg.all_of<Position>(e) || reg.any_of<Held>(e) || reg.get<Position>(e).level != at.level ||
            !placeBy(m.pawn, e, at.x, at.y, m.x, m.y)) {
            continue;
        }
        const float d = std::hypot(m.x - at.x, m.y - at.y);
        begin(m, MartialPhase::Go, d / n.speed);
        const Position& to = reg.get<Position>(e);
        const float l = std::max(0.01f, std::hypot(to.x - at.x, to.y - at.y));
        m.dx = (to.x - at.x) / l;
        m.dy = (to.y - at.y) / l;
        m.left = d;
        face(m.pawn, m.dx, m.dy);
        const int until = m.steps + std::max(1, martialSteps(n.strike) / 3);
        // Two cuts of a string, then the next string: the third begins turned half away from where the second is broken off here.
        play(m, melee_.moveClip(m.pawn, SoulsAttack::Light, m.at < 2 ? m.at : m.at + 1), until, false);
        melee_.moveWarn(m.pawn, e, until);
        tell(m, "flash", at.x, at.y, map_.heightAt(at.x, at.y, at.level) + 1.0f, d, e);
        return true;
    }
    return false;
}

bool MartialSystem::stepOne(MartialMove& m, const AbilityDef& a, const MartialNumbers& n, Rng& rng) {
    entt::registry& reg = things_.registry();
    ++m.step;
    if (m.phase == MartialPhase::Wind) {
        if (abilityBareHands(a.kind)) {
            handsAway(m, a, n);
            if (a.kind == AbilityKind::Guard) {
                turnTo(m, m.x, m.y, n.turn * kMartialTurn / 360.0f / kMartialSteps);
            } else if (!m.targets.empty() && things_.exists(m.targets.front()) && reg.all_of<Position>(m.targets.front())) {
                const Position& to = reg.get<Position>(m.targets.front());
                turnTo(m, to.x - reg.get<Position>(m.pawn).x, to.y - reg.get<Position>(m.pawn).y, n.turn * kMartialTurn / 360.0f / kMartialSteps);
            }
            if (m.step < m.steps + 45 && !handsReady(m.pawn, a)) {
                return true;  // a big gun takes longer to put away
            }
        }
        if (m.step < m.steps) {
            return true;
        }
        m.met.clear();
        if (a.kind == AbilityKind::SteelWind) {
            if (!nextMark(m, n)) {
                finish(m, n);
            }
            return true;
        }
        begin(m, MartialPhase::Go, n.seconds);
        if (a.kind == AbilityKind::Flurry) {
            if (const MotionClip* clip = combat_.motion().clip(flurry_.clip); clip != nullptr && combat_.motion().hasClips(m.pawn)) {
                combat_.motion().stop(m.pawn);
                if (combat_.motion().play(m.pawn, clip->def, m.dx, m.dy, 0, false)) {
                    combat_.motion().setLayers(m.pawn, false, false);
                    reg.get<BodyMotion>(m.pawn).scale = 0.0f;
                }
            }
        }
        tell(m, "go", reg.get<Position>(m.pawn).x, reg.get<Position>(m.pawn).y, map_.heightAt(reg.get<Position>(m.pawn).x, reg.get<Position>(m.pawn).y, reg.get<Position>(m.pawn).level) + 1.0f, n.range);
        return true;
    }
    if (m.phase == MartialPhase::End) {
        if (a.kind == AbilityKind::Flurry && m.step < m.steps - 1) {
            handsAway(m, a, n);  // the weapon comes back once they stand
        }
        if (a.kind == AbilityKind::Flurry && m.goes != 0.0f) {
            m.goes = std::fabs(m.goes) < 0.012f ? 0.0f : m.goes * 0.6f;
            combat_.motion().sweep(m.pawn, m.dx * m.goes, m.dy * m.goes);
        }
        if (m.stopped && m.step <= kMartialBackSteps) {
            const float back = push_.rules().back / static_cast<float>(kMartialBackSteps);
            combat_.motion().sweep(m.pawn, -m.dx * back, -m.dy * back);
        }
        return m.step < m.steps;
    }
    switch (a.kind) {
        case AbilityKind::Dash:
            if (!m.stopped) {
                dash(m, n, rng);
            }
            if (const BodyMotion* bm = reg.try_get<BodyMotion>(m.pawn)) {
                // The point stays out in front for as long as it goes.
                const MotionClip* c = combat_.motion().clip(bm->clip);
                if (c != nullptr && bm->rate > 0.0f && bm->time >= c->hitSeconds - 1.0e-3f) {
                    hold(m.pawn, true, 0.0f);
                }
            }
            if (m.step >= m.steps || m.left <= 0.02f || m.pace < kMartialSpent || (m.stopped && m.step >= 4)) {
                finish(m, n);
            }
            break;
        case AbilityKind::Leap:
            if (const Traverse* flight = reg.try_get<Traverse>(m.pawn); flight == nullptr || flight->kind != TraverseKind::Jet) {
                reg.remove<Traverse>(m.pawn);  // the clip of the blow has the crouch they land in
                slam(m, n, rng);
                finish(m, n);
            } else if (m.step > m.steps + 60) {
                return false;
            }
            break;
        case AbilityKind::Whirlwind:
            if (BodyMotion* bm = reg.try_get<BodyMotion>(m.pawn)) {
                // One time through the clip is once round, and its last frame is its first.
                const MotionClip* c = combat_.motion().clip(bm->clip);
                if (c != nullptr && c->loop) {
                    bm->rate = c->seconds * n.turns / std::max(0.1f, n.seconds);
                    if (bm->time + bm->rate / kMartialSteps >= c->seconds - 1.0e-3f) {
                        bm->time -= c->seconds;
                    }
                }
            }
            whirl(m, n, rng);
            if (m.step >= m.steps) {
                finish(m, n);
            }
            break;
        case AbilityKind::Flurry:
            handsAway(m, a, n);
            flurry(m, n, rng);
            if (m.step >= m.steps) {
                finish(m, n);
            }
            break;
        case AbilityKind::Guard:
            handsAway(m, a, n);
            turnTo(m, m.x, m.y, n.turn * kMartialTurn / 360.0f / kMartialSteps);
            if (m.step >= m.steps || m.left <= 0.0f) {
                if (m.left > 0.0f) {
                    tell(m, "end", reg.get<Position>(m.pawn).x, reg.get<Position>(m.pawn).y, map_.heightAt(reg.get<Position>(m.pawn).x, reg.get<Position>(m.pawn).y, reg.get<Position>(m.pawn).level) + 1.0f, m.left);
                }
                finish(m, n);
                melee_.freeAttacks(m.pawn);
            }
            break;
        case AbilityKind::SteelWind: {
            if (m.phase == MartialPhase::Go) {
                Position& at = reg.get<Position>(m.pawn);
                const float share = 1.0f / static_cast<float>(std::max(1, m.steps - m.step + 1));
                const float nx = at.x + (m.x - at.x) * share, ny = at.y + (m.y - at.y) * share;
                if (combat_.motion().fits(m.pawn, nx, ny, at.level)) {
                    at.x = nx;
                    at.y = ny;
                }
                if (m.step >= m.steps) {
                    begin(m, MartialPhase::Strike, n.strike);
                    m.landed = false;
                }
                break;
            }
            const Entity e = m.targets[static_cast<size_t>(std::min(m.at, static_cast<int>(m.targets.size()) - 1))];
            if (!m.landed && m.step >= std::max(1, m.steps / 3)) {
                m.landed = true;
                if (reg.valid(e) && things_.spawned(e)) {
                    const Position& at = reg.get<Position>(m.pawn);
                    const Position to = reg.get<Position>(e);
                    const float l = std::max(0.01f, std::hypot(to.x - at.x, to.y - at.y));
                    m.dx = (to.x - at.x) / l;
                    m.dy = (to.y - at.y) / l;
                    face(m.pawn, m.dx, m.dy);
                    MoveBlow blow;
                    blow.target = e;
                    blow.kind = SoulsAttack::Heavy;
                    blow.damage = n.damage;
                    blow.poise = n.poise;
                    blow.guard = n.guard;
                    blow.push = n.push;
                    blow.noAnswer = true;  // sneed: it can be parried, but not answered
                    blow.stop = n.stop;
                    melee_.moveBlow(m.pawn, blow);
                    // The cut is followed through until they are on their way to the next.
                    hold(m.pawn, false, static_cast<float>(m.steps - m.step) / kMartialSteps + 0.3f);
                    tell(m, "cut", to.x, to.y, map_.heightAt(to.x, to.y, to.level) + 1.1f, static_cast<float>(m.at), e);
                }
            }
            if (m.step >= m.steps) {
                ++m.at;
                if (!nextMark(m, n)) {
                    finish(m, n);
                }
            }
            break;
        }
        default: return false;
    }
    return true;
}

void MartialSystem::step(Rng& rng) {
    if (moves_.empty()) {
        return;
    }
    entt::registry& reg = things_.registry();
    std::vector<MartialMove> now;
    now.swap(moves_);
    std::vector<MartialMove> kept;
    for (MartialMove& m : now) {
        if (things_.still(m.pawn)) {
            kept.push_back(std::move(m));  // time stands still for them (abilities.md "Time stop")
            continue;
        }
        const AbilityDef* a = abilities_.find(m.ability);
        const MartialNumbers* n = numbers(m.ability);
        const bool whole = a != nullptr && n != nullptr && abilities_.composed(m.pawn, a->breakBlow, m.health, a->kind == AbilityKind::Guard && legsHeld_ && legsHeld_(m.pawn)) &&
                           (!melee_.soulsStunned(m.pawn) || a->kind == AbilityKind::Flurry) &&
                           !reg.any_of<Rider>(m.pawn) && (m.phase == MartialPhase::End || abilityBareHands(a->kind) || melee_.armed(m.pawn));
        if (!whole) {
            if (reg.valid(m.pawn) && reg.all_of<Position>(m.pawn)) {
                const Position& at = reg.get<Position>(m.pawn);
                if (reg.all_of<BodyMotion>(m.pawn)) {
                    hold(m.pawn, false, 0.4f);  // what it was struck with has its own clip by now; a held one goes on
                }
                tell(m, "broken", at.x, at.y, map_.heightAt(at.x, at.y, at.level) + 1.0f, 0.0f);
            }
            continue;
        }
        if (stepOne(m, *a, *n, rng)) {
            kept.push_back(std::move(m));
        }
    }
    moves_ = std::move(kept);
}

void MartialSystem::gain(const std::vector<Event>& events, size_t from) {
    const float each = abilities_.rules().focusPerBlow;
    if (each <= 0.0f || abilities_.states().empty()) {
        return;
    }
    for (size_t i = from; i < events.size(); ++i) {
        const Event& e = events[i];
        if (e.type == EventType::MeleeHit && e.hit == ProjectileHitKind::Pawn && e.message == "hit" && moveOf(e.thing) == nullptr && !things_.still(e.thing)) {
            abilities_.addFocus(e.thing, each);
        }
    }
}

void MartialSystem::write(std::vector<MartialView>& out) const {
    out.clear();
    for (const MartialMove& m : moves_) {
        const AbilityDef* a = abilities_.find(m.ability);
        const MartialNumbers* n = numbers(m.ability);
        if (a == nullptr || n == nullptr) {
            continue;
        }
        MartialView v;
        v.pawn = m.pawn;
        v.ability = a->def;
        v.kind = static_cast<uint8_t>(a->kind);
        v.phase = static_cast<uint8_t>(m.phase);
        v.phaseT = std::clamp(static_cast<float>(m.step) / static_cast<float>(std::max(1, m.steps)), 0.0f, 1.0f);
        v.dx = m.dx;
        v.dy = m.dy;
        v.stopped = m.stopped;
        v.pace = a->kind == AbilityKind::Whirlwind ? n->pace : 0.0f;
        const bool goes = m.phase == MartialPhase::Go;
        if (a->kind == AbilityKind::Whirlwind) {
            v.angle = m.angle;
            v.turnsPerSecond = goes ? n->turns / std::max(0.1f, n->seconds) : 0.0f;
            v.fast = goes ? 0.6f : 0.0f;
        } else if (goes) {
            v.fast = a->kind == AbilityKind::Leap ? 0.35f : a->kind == AbilityKind::SteelWind ? 1.0f : m.stopped ? 0.0f : m.pace;
        } else if (m.phase == MartialPhase::Strike) {
            v.fast = 0.4f;
        }
        if (a->kind == AbilityKind::Flurry) {
            v.pace = m.phase == MartialPhase::End ? 0.0f : n->pace;
            v.fast = goes ? 0.25f : 0.0f;
            v.kick = m.kick;
            v.kicks = m.kick > 0.0f ? flurryKicks(m, *n) : 0.0f;
        } else if (a->kind == AbilityKind::Guard) {
            const GuardBall ball = guardBall(m.pawn);
            v.fast = 0.0f;
            v.arc = n->arc;
            v.left = std::clamp(m.left / std::max(1.0f, n->holds), 0.0f, 1.0f);
            v.radius = ball.radius;
            const Position* at = things_.registry().try_get<Position>(m.pawn);
            v.middle = at != nullptr ? ball.z - map_.heightAt(at->x, at->y, at->level) : 0.9f;
        }
        v.at = m.at;
        v.targets = m.targets;
        out.push_back(std::move(v));
    }
}

void MartialSystem::hashState(StateHasher& h) const {
    for (const MartialMove& m : moves_) {
        h.add(static_cast<uint64_t>(entt::to_integral(m.pawn)));
        h.add(m.ability.data(), m.ability.size());
        h.add(static_cast<int>(m.phase));
        h.add(m.step);
        h.add(m.steps);
        h.add(m.dx);
        h.add(m.dy);
        h.add(m.left);
        h.add(m.pace);
        h.add(m.angle);
        h.add(m.x);
        h.add(m.y);
        h.add(m.stopped);
        h.add(m.landed);
        h.add(m.at);
        h.add(m.goes);
        h.add(m.kick);
        for (const Entity e : m.targets) {
            h.add(static_cast<uint64_t>(entt::to_integral(e)));
        }
        for (const Entity e : m.met) {
            h.add(static_cast<uint64_t>(entt::to_integral(e)));
        }
    }
}

void MartialSystem::restore(std::vector<MartialMove> saved) {
    moves_.clear();
    for (MartialMove& m : saved) {
        if (things_.exists(m.pawn) && numbers(m.ability) != nullptr) {
            moves_.push_back(std::move(m));
        }
    }
    std::sort(moves_.begin(), moves_.end(), [](const MartialMove& a, const MartialMove& b) { return a.pawn < b.pawn; });
}

}  // namespace colony
