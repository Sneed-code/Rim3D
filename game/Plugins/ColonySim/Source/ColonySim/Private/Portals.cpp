// Dimensional doors (sneed 2026-12-30): two balls of air that are the same place. Docs: docs/design/abilities.md "Dimensional door".
#include "ColonySim/Portals.h"

#include "ColonySim/Clock.h"
#include "ColonySim/Combat.h"
#include "ColonySim/Defs.h"
#include "ColonySim/Explosives.h"
#include "ColonySim/Flight.h"
#include "ColonySim/Flood.h"
#include "ColonySim/Flung.h"
#include "ColonySim/Glide.h"
#include "ColonySim/Hash.h"
#include "ColonySim/Health.h"
#include "ColonySim/Levitate.h"
#include "ColonySim/Movement.h"
#include "ColonySim/Parkour.h"
#include "ColonySim/Pathfinder.h"
#include "ColonySim/Regions.h"
#include "ColonySim/Riding.h"
#include "ColonySim/Spells.h"
#include "ColonySim/Things.h"
#include "ColonySim/Thrown.h"

#include <algorithm>
#include <cmath>
#include <utility>

namespace colony {

namespace {

constexpr float kPortalAhead[] = {2.3f, 2.0f, 1.75f};              // metres before the caster it opens...
constexpr float kPortalAside[] = {0.0f, 0.52f, -0.52f, 1.05f, -1.05f};  // ...and as many radians off the way they look, where that is full
constexpr float kPortalReach = 0.75f;       // metres round its middle that must be free, for a body to walk out of
constexpr float kPortalApart = 4.5f;        // between the two, at least
constexpr float kPortalBack = 0.25f;        // it is drawn back toward the caster by this much at a time...
constexpr int kPortalBacks = 14;            // ...so many times at most
constexpr float kPortalStep = 0.6f;         // metres the floor may be off where somebody comes out: they stand on it all the same
constexpr float kPortalTall = 2.9f;         // what is taller than this, or wider than its middle, walks on as if there was nothing
constexpr float kPortalWide = 1.25f;        // half
constexpr int kPortalSeen = 60;             // steps a passage is told to the screen
constexpr int kPortalAsk = 12;              // steps between looks of one walker whether it is a short cut...
constexpr int kPortalSearches = 2;          // ...and how many ways are looked for in one step
constexpr float kPortalGain = 6.0f;         // metres it must save...
constexpr float kPortalGainShare = 0.2f;    // ...and this share of the way
constexpr float kPortalDetour = 1.2f;       // a way on foot over the straight line, as guessed before it is looked for
constexpr float kPortalSafeDrop = 2.2f;     // metres anybody jumps down without harm
constexpr float kPortalOrifice = 0.6f;      // share of the ideal flow that gets through a round hole
constexpr float kPortalPace = 0.12f;        // metres a step, of somebody whose pace isn't known

CellPos portalCell(float x, float y, int level) { return CellPos{static_cast<int>(std::floor(x)), static_cast<int>(std::floor(y)), level}; }

bool portalListed(const std::vector<Entity>& list, Entity e) { return std::binary_search(list.begin(), list.end(), e); }

void portalList(std::vector<Entity>& list, Entity e) {
    const auto at = std::lower_bound(list.begin(), list.end(), e);
    if (at == list.end() || *at != e) {
        list.insert(at, e);
    }
}

}  // namespace

PortalSystem::PortalSystem(const Parts& parts) : at_(parts) {}

void PortalSystem::tell(const char* what, Entity thing, const PortalPair& p, int end, float amount) const {
    if (events_ == nullptr) {
        return;
    }
    const PortalEnd& at = p.end[end];
    Event e;
    e.type = EventType::Spell;
    e.thing = thing;
    e.def = at_.defs.idOf("Abilities", "DimensionalDoor");
    e.x = at.x;
    e.y = at.y;
    e.z = at.z;
    e.cell = portalCell(at.x, at.y, at.level);
    e.amount = amount;
    e.message = what;
    events_->push_back(std::move(e));
}

// ---- Where it opens -------------------------------------------------------------------------------------------------

// A body fits standing in the middle of it and a step to every side.
bool PortalSystem::roomy(float x, float y, float z) const {
    if (!std::isfinite(x + y + z)) {
        return false;
    }
    const float feet = z - 0.9f;
    return at_.levitate.fits(x, y, feet) && at_.levitate.fits(x + kPortalReach, y, feet) && at_.levitate.fits(x - kPortalReach, y, feet) &&
           at_.levitate.fits(x, y + kPortalReach, feet) && at_.levitate.fits(x, y - kPortalReach, feet);
}

bool PortalSystem::entrance(Entity caster, float radius, PortalPair& out) const {
    const entt::registry& reg = at_.things.registry();
    const Position& at = reg.get<Position>(caster);
    float ex = 0.0f, ey = 0.0f, ez = 0.0f;
    if (!at_.combat.aimPoint(caster, ex, ey, ez)) {
        return false;
    }
    float feet = 0.0f;
    middleOf(caster, feet);
    const bool aloft = aloftNow(reg, caster);
    float dx = out.end[1].x - at.x, dy = out.end[1].y - at.y;
    float far = std::hypot(dx, dy);
    if (far < 0.5f) {  // straight over or under them: the way they look
        const Posture* posture = reg.try_get<Posture>(caster);
        dx = posture != nullptr ? posture->facingX : 1.0f;
        dy = posture != nullptr ? posture->facingY : 0.0f;
        far = std::max(1.0e-3f, std::hypot(dx, dy));
    }
    const float way = std::atan2(dy / far, dx / far);
    for (const float aside : kPortalAside) {
        for (const float ahead : kPortalAhead) {
            PortalEnd e;
            e.x = at.x + std::cos(way + aside) * ahead;
            e.y = at.y + std::sin(way + aside) * ahead;
            e.z = feet + 0.9f;
            e.level = at.level;
            if (!aloft) {
                float floor = 0.0f;
                bool stand = false;
                if (!at_.parkour.surfaceBelow(e.x, e.y, feet + 0.8f, e.level, floor, stand) || std::fabs(floor - feet) > 0.9f) {
                    continue;
                }
                e.z = floor + portal::kSits * radius;
            }
            if (!roomy(e.x, e.y, e.z) || portal::away(out.end[1], e.x, e.y, e.z) < kPortalApart) {
                continue;
            }
            const TraceHit wall = at_.combat.trace(at.x, at.y, std::max(ez, feet + 0.5f), e.x, e.y, e.z, at.level, caster, CellPos{-1, -1, 0}, false);
            if (wall.kind != ProjectileHitKind::None && wall.t < 0.98f) {
                continue;
            }
            out.end[0] = e;
            return true;
        }
    }
    return false;
}

bool PortalSystem::place(Entity caster, float range, float radius, float ax, float ay, float az, bool freeAir, PortalPair& out, std::string& why) const {
    const entt::registry& reg = at_.things.registry();
    out = PortalPair{};
    out.caster = caster;
    out.radius = radius;
    float ex = 0.0f, ey = 0.0f, ez = 0.0f;
    if (!reg.valid(caster) || !at_.things.spawned(caster) || !reg.all_of<Position>(caster) || !std::isfinite(ax + ay + az) || !at_.combat.aimPoint(caster, ex, ey, ez)) {
        why = "not here";
        return false;
    }
    const Position& at = reg.get<Position>(caster);
    const float lift = freeAir ? 0.0f : portal::kSits * radius;
    PortalEnd& end = out.end[1];
    end = PortalEnd{ax, ay, az + lift, at.level};
    if (!at_.map.inBounds(portalCell(ax, ay, 0))) {
        why = "nothing there";
        return false;
    }
    // Back along the look, away from the wall it was aimed at, until there is room for it.
    float bx = ex - ax, by = ey - ay, bz = freeAir ? ez - az : 0.0f;
    const float back = std::max(1.0e-3f, std::sqrt(bx * bx + by * by + bz * bz));
    bx /= back;
    by /= back;
    bz /= back;
    bool found = false;
    for (int i = 0; i < kPortalBacks && !found; ++i) {
        const float drawn = static_cast<float>(i) * kPortalBack;
        if (drawn > back) {
            break;
        }
        PortalEnd e{ax + bx * drawn, ay + by * drawn, az + bz * drawn, at.level};
        float floor = 0.0f;
        bool stand = false;
        int level = at.level;
        if (!at_.parkour.surfaceBelow(e.x, e.y, freeAir ? e.z : az + 0.5f, level, floor, stand)) {
            continue;
        }
        e.level = level;
        if (!freeAir) {
            const CellPos cell = portalCell(e.x, e.y, level);
            const float water = at_.map.inBounds(cell) && level < Map::kLevels ? std::max(0.0f, at_.map.waterDepthAt(e.x, e.y, level)) : 0.0f;
            e.z = floor + (water > 0.9f ? water : 0.0f) + lift;  // on deep water it floats, in the shallows it stands
        } else {
            e.z = std::max(e.z, floor + portal::kSits * radius);  // no deeper in the ground than one that stands on it
        }
        found = roomy(e.x, e.y, e.z);
        if (found) {
            end = e;
        }
    }
    if (!found) {
        why = "there is no room for it there";
        return false;
    }
    if (portal::away(end, ex, ey, ez) > range) {
        why = "out of range";
        return false;
    }
    const TraceHit wall = at_.combat.trace(ex, ey, ez, end.x, end.y, end.z, at.level, caster, portalCell(at.x, at.y, at.level), false);
    if (wall.kind != ProjectileHitKind::None && wall.t < 0.97f) {
        why = "something is in the way";
        return false;
    }
    if (portal::away(end, ex, ey, ez) < kPortalApart) {
        why = "too close to you";
        return false;
    }
    if (!entrance(caster, radius, out)) {
        why = "there is no room for it in front of you";
        return false;
    }
    return true;
}

uint32_t PortalSystem::open(const PortalPair& pair, int life) {
    if (!std::isfinite(pair.end[0].x + pair.end[0].y + pair.end[0].z + pair.end[1].x + pair.end[1].y + pair.end[1].z) || pair.radius <= 0.0f || life < 1) {
        return 0;
    }
    for (PortalPair& p : pairs_) {
        shut(p.id);
    }
    PortalPair p = pair;
    p.id = next_++;
    p.age = 0;
    p.life = life;
    p.within.clear();
    pairs_.push_back(std::move(p));
    tell("open", pairs_.back().caster, pairs_.back(), 0, static_cast<float>(life) / portal::kStepsASecond);
    tell("opens", pairs_.back().caster, pairs_.back(), 1, static_cast<float>(life) / portal::kStepsASecond);
    return pairs_.back().id;
}

bool PortalSystem::shut(uint32_t id) {
    for (PortalPair& p : pairs_) {
        if (p.id == id) {
            const int left = static_cast<int>(portal::kShuts * portal::kStepsASecond);
            p.life = std::min(p.life, p.age + left);
            return true;
        }
    }
    return false;
}

// ---- Who and what goes through --------------------------------------------------------------------------------------

float PortalSystem::middleOf(Entity pawn, float& feet) const {
    const entt::registry& reg = at_.things.registry();
    if (const Thrown* t = reg.try_get<Thrown>(pawn)) {
        feet = t->z - 0.3f;
        return t->z;
    }
    if (const Levitating* l = reg.try_get<Levitating>(pawn)) {
        feet = l->z;
    } else if (const Gliding* g = reg.try_get<Gliding>(pawn)) {
        feet = g->z;
    } else if (const Flight* f = reg.try_get<Flight>(pawn); f != nullptr && f->phase != FlightPhase::Ground) {
        feet = f->z;
    } else {
        feet = at_.parkour.feetZ(pawn);
    }
    const Posture* posture = reg.try_get<Posture>(pawn);
    const float share = posture != nullptr && posture->stance == Stance::Prone ? 0.15f : 0.5f;
    return feet + share * (tall_ ? tall_(pawn) : 1.8f);
}

bool PortalSystem::tooBig(Entity pawn, float radius) const {
    const float k = radius / 1.5f;
    return (tall_ && tall_(pawn) > kPortalTall * k) || (half_ && half_(pawn) > kPortalWide * k);
}

void PortalSystem::note(Entity what, const PortalPair& p, int from) {
    PortalPass pass;
    pass.what = what;
    pass.step = at_.time.steps;
    pass.from = from;
    pass.dx = p.end[1 - from].x - p.end[from].x;
    pass.dy = p.end[1 - from].y - p.end[from].y;
    pass.dz = p.end[1 - from].z - p.end[from].z;
    passes_.push_back(pass);
    tell("through", what, p, from, static_cast<float>(from));
}

// Puts somebody on the other side, as they were. False: there is no standing there after all.
bool PortalSystem::across(Entity pawn, const PortalPair& p, int from, float feet) {
    entt::registry& reg = at_.things.registry();
    Position& at = reg.get<Position>(pawn);
    const PortalEnd& a = p.end[from];
    const PortalEnd& b = p.end[1 - from];
    const float x = at.x + b.x - a.x, y = at.y + b.y - a.y, dz = b.z - a.z;
    const float z = feet + dz;
    int level = b.level;
    float floor = 0.0f;
    bool stand = false;
    if (!at_.parkour.surfaceBelow(x, y, z + kPortalStep, level, floor, stand)) {
        return false;
    }
    if (Thrown* t = reg.try_get<Thrown>(pawn)) {
        at.x = x;
        at.y = y;
        at.level = level;
        t->z = std::max(t->z + dz, floor + 0.2f);
        return true;
    }
    if (reg.all_of<Levitating>(pawn)) {
        if (!at_.levitate.fits(x, y, std::max(z, floor + 0.05f))) {
            return false;
        }
        at.level = level;
        at_.levitate.put(pawn, x, y, std::max(z, floor + 0.05f));
        return true;
    }
    if (Gliding* g = reg.try_get<Gliding>(pawn)) {
        at.x = x;
        at.y = y;
        at.level = level;
        g->z = std::max(z, floor);
        return true;
    }
    Flight* f = reg.try_get<Flight>(pawn);
    if (f != nullptr && f->phase != FlightPhase::Ground) {
        at.x = x;
        at.y = y;
        f->z = std::max(z, floor);
        return true;
    }
    // On their feet, or in the middle of a jump or a fall.
    float ux = 0.0f, uy = 0.0f, mps = 0.0f;
    if (const Traverse* t = reg.try_get<Traverse>(pawn)) {
        ux = t->x1 - t->x0;
        uy = t->y1 - t->y0;
        mps = t->speed * portal::kStepsASecond;
    } else if (const Mover* m = reg.try_get<Mover>(pawn)) {
        ux = m->vx;
        uy = m->vy;
        mps = std::hypot(ux, uy) * portal::kStepsASecond;
    }
    float len = std::hypot(ux, uy);
    if (len < 1.0e-4f) {
        const Posture* posture = reg.try_get<Posture>(pawn);
        ux = posture != nullptr ? posture->facingX : 1.0f;
        uy = posture != nullptr ? posture->facingY : 0.0f;
        len = std::max(1.0e-3f, std::hypot(ux, uy));
    }
    const bool falls = z - floor > kPortalStep;
    if (!falls && !stand) {
        return false;  // the top of a wall or a rock: nobody comes out standing on that
    }
    reg.remove<Traverse>(pawn);
    reg.remove<Perch>(pawn);
    at.x = x;
    at.y = y;
    at.level = level;
    if (falls && !at_.parkour.runOffFrom(pawn, x, y, z, ux / len, uy / len, std::max(0.8f, mps), at_.time.steps)) {
        at_.parkour.dropFrom(pawn, x, y, z, ux / len, uy / len, at_.time.steps);
    }
    return true;
}

void PortalSystem::bodies(PortalPair& p) {
    entt::registry& reg = at_.things.registry();
    const float radius = portal::radiusNow(p);
    std::vector<Entity> near;
    std::vector<Entity> still;  // of `within`, who is inside yet
    for (const auto [e, thing, at] : reg.view<const Thing, const Position>().each()) {
        if (thing.category != ThingCategory::Pawn) {
            continue;
        }
        for (const PortalEnd& end : p.end) {
            if (std::fabs(at.x - end.x) < p.radius + 0.5f && std::fabs(at.y - end.y) < p.radius + 0.5f) {
                near.push_back(e);
                break;
            }
        }
    }
    std::sort(near.begin(), near.end());
    bool mount = false;
    const bool open = portal::passable(p);
    for (const Entity e : near) {
        if (!at_.things.spawned(e) || reg.any_of<Rider, Held>(e) || !reg.all_of<Health>(e)) {
            continue;
        }
        float feet = 0.0f;
        const float middle = middleOf(e, feet);
        const Position& at = reg.get<Position>(e);
        int in = -1;
        for (int i = 0; i < 2; ++i) {
            // Inside counts a little further out than going in: nobody stands on the edge and flickers.
            const float reach = portalListed(p.within, e) ? p.radius + 0.05f : radius;
            if (portal::away(p.end[i], at.x, at.y, middle) < reach) {
                in = i;
            }
        }
        if (in < 0) {
            continue;
        }
        if (portalListed(p.within, e)) {
            still.push_back(e);
            continue;
        }
        if (at_.things.still(e)) {
            continue;
        }
        const Traverse* t = reg.try_get<Traverse>(e);
        const bool jumps = t != nullptr && (t->kind == TraverseKind::Drop || t->kind == TraverseKind::Leap || t->kind == TraverseKind::Jet);
        // Lying there when it opened, or being carried through a move of their own: once they are done with it.
        if (!open || (!jumps && held_ && held_(e))) {
            continue;
        }
        if (p.age < portal::kOpenSteps || tooBig(e, p.radius)) {
            still.push_back(e);  // it opened round them, or they are too big for it: they stay on this side
            continue;
        }
        if (!across(e, p, in, feet)) {
            still.push_back(e);
            continue;
        }
        still.push_back(e);
        note(e, p, in);
        mount = mount || reg.all_of<Mount>(e);
        // Their way goes on from here, if it was a way through.
        bool way = false;
        if (Mover* mover = reg.try_get<Mover>(e)) {
            const PortalEnd& b = p.end[1 - in];
            const Position& now = reg.get<Position>(e);
            for (size_t k = mover->next; k < mover->path.size() && !way; ++k) {
                const CellPos c = mover->path[k];
                const CellPos before = k > 0 ? mover->path[k - 1] : portalCell(p.end[in].x, p.end[in].y, p.end[in].level);
                if (c == portalCell(b.x, b.y, c.level) && before == portalCell(p.end[in].x, p.end[in].y, before.level)) {
                    mover->next = k + 1 < mover->path.size() ? k + 1 : k;
                    way = true;
                }
            }
            if (!way && !aloftNow(reg, e)) {
                mover->path.clear();
                mover->next = 0;
            }
            mover->fromX = now.x;
            mover->fromY = now.y;
            mover->gaveUp = false;
            mover->blockedSteps = 0;
            mover->heldSteps = 0;
            mover->stuckSteps = 0;
            mover->climbed = 0.0f;
        }
        if (moved_) {
            moved_(e, way);
        }
    }
    // Whatever else is in `within` (a thing in the air, a grenade) is looked at in loose().
    std::vector<Entity> rest;
    for (const Entity e : p.within) {
        if (reg.valid(e) && !(reg.all_of<Thing>(e) && reg.get<Thing>(e).category == ThingCategory::Pawn)) {
            rest.push_back(e);
        }
    }
    p.within = std::move(still);
    for (const Entity e : rest) {
        portalList(p.within, e);
    }
    if (mount && seats_) {
        seats_();
    }
}

void PortalSystem::loose(PortalPair& p) {
    entt::registry& reg = at_.things.registry();
    const float radius = portal::radiusNow(p);
    const bool open = portal::passable(p);
    // One body in flight: whether it goes through now. `size`: half as long as it is at most.
    const auto passes = [&](Entity e, float x, float y, float z, float size) {
        int in = -1;
        const bool inside = portalListed(p.within, e);
        for (int i = 0; i < 2; ++i) {
            if (portal::away(p.end[i], x, y, z) < (inside ? p.radius + 0.05f : radius)) {
                in = i;
            }
        }
        if (in < 0) {
            if (inside) {
                p.within.erase(std::lower_bound(p.within.begin(), p.within.end(), e));
            }
            return -1;
        }
        if (inside || !open || at_.things.still(e)) {
            return -1;
        }
        portalList(p.within, e);
        return size <= p.radius * 0.95f ? in : -1;  // what doesn't fit flies on as if there was nothing
    };
    const auto levelAt = [&](const PortalEnd& b, float x, float y, float z) {
        int level = b.level;
        float floor = 0.0f;
        bool stand = false;
        return at_.parkour.surfaceBelow(x, y, z + 0.1f, level, floor, stand) ? level : b.level;
    };
    for (const FlungBody& seen : std::vector<FlungBody>(at_.flung.bodies())) {
        if (seen.held) {
            continue;
        }
        const int in = passes(seen.thing, seen.x, seen.y, seen.z, std::max({seen.hx, seen.hy, seen.hz}));
        FlungBody* b = in >= 0 ? at_.flung.find(seen.thing) : nullptr;
        if (b == nullptr) {
            continue;
        }
        const PortalEnd& to = p.end[1 - in];
        b->x += to.x - p.end[in].x;
        b->y += to.y - p.end[in].y;
        b->z += to.z - p.end[in].z;
        b->level = levelAt(to, b->x, b->y, b->z);
        b->last = kNoEntity;
        note(b->thing, p, in);
    }
    std::vector<Entity> grenades;
    for (const Entity e : reg.view<Grenade>()) {
        grenades.push_back(e);
    }
    std::sort(grenades.begin(), grenades.end());
    for (const Entity e : grenades) {
        Grenade& g = reg.get<Grenade>(e);
        const int in = passes(e, g.x, g.y, g.z, 0.1f);
        if (in < 0) {
            continue;
        }
        const PortalEnd& to = p.end[1 - in];
        g.x += to.x - p.end[in].x;
        g.y += to.y - p.end[in].y;
        g.z += to.z - p.end[in].z;
        g.level = levelAt(to, g.x, g.y, g.z);
        g.startCell = CellPos{-1, -1, 0};
        note(e, p, in);
    }
    if (!open) {
        return;
    }
    // Balls and pulses of spells: by the way they came this step.
    at_.spells.eachBall([&](SpellBall& b) {
        if (at_.things.still(b.caster)) {
            return;
        }
        const float k = 1.0f / portal::kStepsASecond;
        for (int i = 0; i < 2; ++i) {
            if (portal::enters(p.end[i], radius, b.x - b.vx * k, b.y - b.vy * k, b.z - b.vz * k, b.x, b.y, b.z) < 0.0f) {
                continue;
            }
            const PortalEnd& to = p.end[1 - i];
            b.x += to.x - p.end[i].x;
            b.y += to.y - p.end[i].y;
            b.z += to.z - p.end[i].z;
            b.level = levelAt(to, b.x, b.y, b.z);
            tell("through", b.caster, p, i, static_cast<float>(i));
            return;
        }
    });
}

bool PortalSystem::carry(float& x, float& y, float& z, float nx, float ny, float nz, float most, int& level) const {
    for (const PortalPair& p : pairs_) {
        if (!portal::passable(p)) {
            continue;
        }
        const float radius = portal::radiusNow(p);
        int from = -1;
        float first = most;
        for (int i = 0; i < 2; ++i) {
            const float t = portal::enters(p.end[i], radius, x, y, z, nx, ny, nz);
            if (t >= 0.0f && t < first) {
                first = t;
                from = i;
            }
        }
        if (from < 0) {
            continue;
        }
        const PortalEnd& a = p.end[from];
        const PortalEnd& b = p.end[1 - from];
        // A hair further than the edge, so the next step begins inside.
        const float t = first + 0.02f / std::max(0.02f, std::sqrt((nx - x) * (nx - x) + (ny - y) * (ny - y) + (nz - z) * (nz - z)));
        x += (nx - x) * t + b.x - a.x;
        y += (ny - y) * t + b.y - a.y;
        z += (nz - z) * t + b.z - a.z;
        int lv = b.level;
        float floor = 0.0f;
        bool stand = false;
        level = at_.parkour.surfaceBelow(x, y, z + 0.1f, lv, floor, stand) ? lv : b.level;
        return true;
    }
    return false;
}

void PortalSystem::follow(Entity pawn, float& x, float& y) const {
    const Position* at = at_.things.registry().try_get<Position>(pawn);
    for (size_t i = passes_.size(); at != nullptr && i-- > 0;) {
        const PortalPass& s = passes_[i];
        if (s.what == pawn) {
            if (std::hypot(x + s.dx - at->x, y + s.dy - at->y) < std::hypot(x - at->x, y - at->y)) {
                x += s.dx;
                y += s.dy;
            }
            return;
        }
    }
}

void PortalSystem::addDarks(std::vector<DarkBall>& darks) const {
    for (const PortalPair& p : pairs_) {
        const float radius = portal::radiusNow(p);
        if (radius < 0.3f) {
            continue;
        }
        for (const PortalEnd& e : p.end) {
            DarkBall d;
            d.x = e.x;
            d.y = e.y;
            d.z = e.z;
            d.radius = radius;
            d.level = e.level;
            d.half = static_cast<int>(std::ceil(p.radius)) + 1;
            const size_t wide = static_cast<size_t>(2 * d.half + 1);
            d.cells.assign(wide * wide, 1);
            darks.push_back(std::move(d));
        }
    }
}

// ---- Water ----------------------------------------------------------------------------------------------------------

// The two ends are one place: water stands as high in one as in the other as soon as it can. Until then it runs through the part of
// the opening that is under water, as through any hole of that size.
void PortalSystem::water(const PortalPair& p) {
    const float radius = portal::radiusNow(p);
    if (radius < 0.3f) {
        return;
    }
    struct Wet {
        CellPos cell;
        float depth = 0.0f;  // of it that is over the lowest point of the ball there
    };
    float high[2] = {-radius, -radius};  // of the water, over the middle of its end
    std::vector<Wet> wets[2];
    for (int i = 0; i < 2; ++i) {
        const PortalEnd& e = p.end[i];
        if (e.level >= Map::kLevels) {
            continue;
        }
        const int half = static_cast<int>(std::ceil(radius));
        const CellPos middle = portalCell(e.x, e.y, e.level);
        for (int dy = -half; dy <= half; ++dy) {
            for (int dx = -half; dx <= half; ++dx) {
                const CellPos c{middle.x + dx, middle.y + dy, e.level};
                const float cx = static_cast<float>(c.x) + 0.5f - e.x, cy = static_cast<float>(c.y) + 0.5f - e.y;
                const float r2 = radius * radius - cx * cx - cy * cy;
                const float top = r2 > 0.0f && at_.map.inBounds(c) ? at_.flood.waterAt(c) : std::nanf("");
                const float low = r2 > 0.0f ? e.z - std::sqrt(r2) : 0.0f;
                if (!(top == top) || top <= low + 0.01f) {
                    continue;
                }
                wets[i].push_back(Wet{c, top - low});
                high[i] = std::max(high[i], top - e.z);
            }
        }
    }
    const int from = high[0] > high[1] ? 0 : 1;
    const float drop = high[from] - high[1 - from];
    if (wets[from].empty() || drop < 0.01f) {
        return;
    }
    // The part of the round opening the water stands in front of: a chord's segment, by its depth.
    const float deep = std::min(2.0f * radius, high[from] + radius);
    const float wide = 2.0f * std::sqrt(std::max(0.0f, deep * (2.0f * radius - deep)));
    const float area = std::min(3.14159265f * radius * radius, (deep > radius ? radius * 2.0f : wide) * deep * 0.7f);
    float left = kPortalOrifice * area * std::sqrt(2.0f * at_.flood.numbers().gravity * 0.5f * drop) / portal::kStepsASecond;
    // Into the cell under the middle of the other, and those beside it that are open.
    const PortalEnd& b = p.end[1 - from];
    std::vector<CellPos> into;
    for (int dy = -1; dy <= 1; ++dy) {
        for (int dx = -1; dx <= 1; ++dx) {
            const CellPos c = portalCell(b.x + static_cast<float>(dx), b.y + static_cast<float>(dy), b.level);
            if (at_.map.inBounds(c) && (at_.map.walkable(c) || at_.map.terrain(c) == Terrain::Water || at_.map.terrain(c) == Terrain::Air)) {
                into.push_back(c);
            }
        }
    }
    if (into.empty()) {
        return;
    }
    float whole = 0.0f;
    for (const Wet& w : wets[from]) {
        whole += w.depth;
    }
    left = std::min(left, whole * 0.45f);  // never more than half in one step: no sloshing to and fro
    float went = 0.0f;
    size_t next = static_cast<size_t>(at_.time.steps) % into.size();
    for (const Wet& w : wets[from]) {
        const float share = left * w.depth / whole;
        const float piece = share / static_cast<float>(into.size());
        for (size_t k = 0; k < into.size(); ++k) {
            went += at_.flood.pass(w.cell, into[next], piece);
            next = (next + 1) % into.size();
        }
    }
    if (went > 0.002f && p.age % 6 == 0) {
        tell("water", kNoEntity, p, 1 - from, went * portal::kStepsASecond);  // cubic metres a second out of that end
    }
}

// ---- A short cut ----------------------------------------------------------------------------------------------------

PortalSystem::Landing PortalSystem::landing(const PortalEnd& e, float radius) const {
    Landing out;
    int level = e.level;
    float floor = 0.0f;
    bool stand = false;
    if (!at_.parkour.surfaceBelow(e.x, e.y, e.z, level, floor, stand) || !stand) {
        return out;
    }
    out.cell = portalCell(e.x, e.y, level);
    if (!at_.map.inBounds(out.cell) || !at_.map.walkable(out.cell) || (level < Map::kLevels && at_.map.waterDepthAt(e.x, e.y, level) > 1.0f)) {
        return out;
    }
    const float drop = e.z - portal::kSits * radius - floor;
    out.in = drop < 0.7f;
    out.out = drop < kPortalSafeDrop;
    return out;
}

// To the near end on foot, and on from the far one. The two cells next to each other in it are the ends (MovementSystem's paths may
// jump there; smoothPath keeps both).
bool PortalSystem::joined(CellPos start, float x, float y, CellPos goal, const PortalPair& p, int from, bool smooth, std::vector<CellPos>& out) {
    const Landing a = landing(p.end[from], p.radius);
    const Landing b = landing(p.end[1 - from], p.radius);
    Regions& regions = at_.map.regions();
    if (!a.in || !b.out || start == a.cell || !regions.canWalk(start, a.cell) || !regions.canWalk(b.cell, goal)) {
        return false;
    }
    std::vector<CellPos> after;
    out.clear();
    if (!at_.pathfinder.findPath(start, a.cell, out) || (!(b.cell == goal) && !at_.pathfinder.findPath(b.cell, goal, after)) || out.empty()) {
        out.clear();
        return false;
    }
    after.insert(after.begin(), b.cell);
    out.insert(out.end(), after.begin(), after.end());
    if (smooth) {
        smoothPath(at_.map, x, y, out, start.level);
    }
    return true;
}

bool PortalSystem::wayThrough(CellPos start, CellPos goal, float pace, std::vector<CellPos>& out) {
    for (const PortalPair& p : pairs_) {
        for (int from = 0; from < 2; ++from) {
            const PortalEnd& a = p.end[from];
            const float far = std::hypot(a.x - static_cast<float>(start.x) - 0.5f, a.y - static_cast<float>(start.y) - 0.5f);
            if (far * kPortalDetour / std::max(0.02f, pace) > static_cast<float>(portal::stepsLeft(p))) {
                continue;
            }
            if (joined(start, static_cast<float>(start.x) + 0.5f, static_cast<float>(start.y) + 0.5f, goal, p, from, false, out)) {
                return true;
            }
        }
    }
    return false;
}

// Whoever walks looks now and then whether the door is the shorter way to where they are going, and whether they'd get to it in time.
void PortalSystem::guide(const PortalPair& p) {
    const int left = portal::stepsLeft(p);
    if (left < 20) {
        return;
    }
    entt::registry& reg = at_.things.registry();
    const Landing ends[2] = {landing(p.end[0], p.radius), landing(p.end[1], p.radius)};
    if (!(ends[0].in && ends[1].out) && !(ends[1].in && ends[0].out)) {
        return;
    }
    std::vector<Entity> walkers;
    for (const auto [e, mover, at] : reg.view<const Mover, const Position>().each()) {
        if (mover.next < mover.path.size() && (at_.time.steps + static_cast<int64_t>(entt::to_integral(e) & 0xFFFFFu)) % kPortalAsk == 0) {
            walkers.push_back(e);
        }
    }
    std::sort(walkers.begin(), walkers.end());
    int searches = 0;
    for (const Entity e : walkers) {
        const Position& at = reg.get<Position>(e);
        Mover& mover = reg.get<Mover>(e);
        if (reg.any_of<PlayerControl, Rider, Held, Thrown>(e) || !at_.things.spawned(e) || at_.things.still(e) || mover.climbing(at.level) || aloftNow(reg, e) || at_.parkour.busy(e) ||
            (held_ && held_(e)) || tooBig(e, p.radius) || portalListed(p.within, e)) {
            continue;
        }
        float way = 0.0f;
        float px = at.x, py = at.y;
        bool through = false;
        for (size_t k = mover.next; k < mover.path.size(); ++k) {
            const CellPos c = mover.path[k];
            way += std::hypot(static_cast<float>(c.x) + 0.5f - px, static_cast<float>(c.y) + 0.5f - py);
            px = static_cast<float>(c.x) + 0.5f;
            py = static_cast<float>(c.y) + 0.5f;
            through = through || (k > mover.next && ((c == ends[0].cell && mover.path[k - 1] == ends[1].cell) || (c == ends[1].cell && mover.path[k - 1] == ends[0].cell)));
        }
        if (through || way < kPortalGain) {
            continue;
        }
        const CellPos goal = mover.path.back();
        const float pace = std::max(0.03f, mover.pace > 0.0f ? mover.pace : mover.metresPerStep > 0.0f ? mover.metresPerStep : kPortalPace);
        for (int from = 0; from < 2; ++from) {
            if (!ends[from].in || !ends[1 - from].out) {
                continue;
            }
            const float to = std::hypot(p.end[from].x - at.x, p.end[from].y - at.y) + (ends[from].cell.level != at.level ? 8.0f : 0.0f);
            const float on = std::hypot(static_cast<float>(goal.x) + 0.5f - p.end[1 - from].x, static_cast<float>(goal.y) + 0.5f - p.end[1 - from].y) +
                             (ends[1 - from].cell.level != goal.level ? 8.0f : 0.0f);
            const float gain = way - kPortalDetour * (to + on) - 1.0f;
            if (gain < std::max(kPortalGain, kPortalGainShare * way) || to * kPortalDetour / pace > static_cast<float>(left - 6)) {
                continue;
            }
            std::vector<CellPos> path;
            ++searches;
            if (joined(portalCell(at.x, at.y, at.level), at.x, at.y, goal, p, from, true, path)) {
                mover.walkTo(at.x, at.y, std::move(path));
                tell("way", e, p, from, gain);
            }
            break;
        }
        if (searches >= kPortalSearches) {
            return;
        }
    }
}

void PortalSystem::reroute(const PortalPair& p) {
    entt::registry& reg = at_.things.registry();
    const CellPos a = landing(p.end[0], p.radius).cell, b = landing(p.end[1], p.radius).cell;
    std::vector<Entity> walkers;
    for (const auto [e, mover] : reg.view<const Mover>().each()) {
        for (size_t k = mover.next + 1; k < mover.path.size(); ++k) {
            if ((mover.path[k] == b && mover.path[k - 1] == a) || (mover.path[k] == a && mover.path[k - 1] == b)) {
                walkers.push_back(e);
                break;
            }
        }
    }
    std::sort(walkers.begin(), walkers.end());
    for (const Entity e : walkers) {
        Mover& mover = reg.get<Mover>(e);
        const Position* at = reg.try_get<Position>(e);
        if (at == nullptr || !at_.things.spawned(e)) {
            continue;
        }
        const CellPos goal = mover.path.back();
        const CellPos here = portalCell(at->x, at->y, at->level);
        std::vector<CellPos> path;
        if (at_.map.inBounds(here) && !(here == goal) && at_.map.regions().canWalk(here, goal) && at_.pathfinder.findPath(here, goal, path)) {
            smoothPath(at_.map, at->x, at->y, path, at->level);
            mover.walkTo(at->x, at->y, std::move(path));
        } else {
            mover.path.clear();
            mover.next = 0;
            if (moved_) {
                moved_(e, false);  // there is no other way: they think again
            }
        }
    }
}

// ---- Each step ------------------------------------------------------------------------------------------------------

void PortalSystem::step() {
    passes_.erase(std::remove_if(passes_.begin(), passes_.end(), [this](const PortalPass& s) { return at_.time.steps - s.step > kPortalSeen; }), passes_.end());
    if (pairs_.empty()) {
        return;
    }
    for (PortalPair& p : pairs_) {
        if (!at_.things.stopped()) {
            ++p.age;
        }
        bodies(p);
        loose(p);
        if (!at_.things.stopped() && portal::passable(p)) {
            water(p);
            if (&p == &pairs_.back()) {
                guide(p);
            }
        }
    }
    for (size_t i = 0; i < pairs_.size();) {
        if (pairs_[i].age < pairs_[i].life) {
            ++i;
            continue;
        }
        const PortalPair gone = pairs_[i];
        pairs_.erase(pairs_.begin() + static_cast<std::ptrdiff_t>(i));
        tell("shut", gone.caster, gone, 0, 0.0f);
        tell("shuts", gone.caster, gone, 1, 0.0f);
        reroute(gone);
    }
    at_.spells.showDark();
}

void PortalSystem::hashState(StateHasher& h) const {
    for (const PortalPair& p : pairs_) {
        h.add(static_cast<uint64_t>(p.id));
        h.add(static_cast<uint64_t>(entt::to_integral(p.caster)));
        for (const PortalEnd& e : p.end) {
            for (const float v : {e.x, e.y, e.z}) {
                h.add(v);
            }
            h.add(e.level);
        }
        h.add(p.radius);
        h.add(p.age);
        h.add(p.life);
        for (const Entity e : p.within) {
            h.add(static_cast<uint64_t>(entt::to_integral(e)));
        }
    }
}

void PortalSystem::restore(Saved saved) {
    pairs_ = std::move(saved.pairs);
    next_ = std::max(1u, saved.next);
    passes_.clear();
    const entt::registry& reg = at_.things.registry();
    for (PortalPair& p : pairs_) {
        p.within.erase(std::remove_if(p.within.begin(), p.within.end(), [&](Entity e) { return !reg.valid(e); }), p.within.end());
        std::sort(p.within.begin(), p.within.end());
    }
}

}  // namespace colony
