// Flight, the spell (docs/design/abilities.md "Flight").
#include "ColonySim/FrostNova.h"
#include "ColonySim/Levitate.h"

#include "ColonySim/Abilities.h"
#include "ColonySim/BodyMotion.h"
#include "ColonySim/Combat.h"
#include "ColonySim/Defs.h"
#include "ColonySim/Flight.h"
#include "ColonySim/Hash.h"
#include "ColonySim/Health.h"
#include "ColonySim/InsectLair.h"
#include "ColonySim/Map.h"
#include "ColonySim/Movement.h"
#include "ColonySim/Parkour.h"
#include "ColonySim/Resonance.h"
#include "ColonySim/Riding.h"
#include "ColonySim/SkyRocks.h"
#include "ColonySim/Spells.h"
#include "ColonySim/Things.h"
#include "ColonySim/Thrown.h"
#include "ColonySim/Windows.h"

#include <algorithm>
#include <cmath>
#include <initializer_list>

namespace colony {

namespace {

constexpr float kLevitateSteps = 30.0f;  // steps in a real second at 1x
constexpr float kLevitateDt = 1.0f / kLevitateSteps;
constexpr float kLevitateHalf = 0.28f;    // metres, half a body's width
constexpr float kLevitateTall = 1.78f;    // head to toe, legs hanging a little
constexpr float kLevitateStepUp = 0.6f;   // a rise it lifts over by itself rather than strikes
constexpr float kLevitateLiftRate = 9.0f;  // metres a second it is lifted over one
constexpr float kLevitateSlab = 0.15f;    // how thick a storey's floor or a roof is
constexpr float kLevitateDoorTop = 2.2f;  // the lintel over an open door
constexpr float kLevitateEdge = 1.0f;     // metres from the edge of the map
constexpr float kLevitateHead = 1.0f;     // what of a body goes round a trunk: its middle
constexpr float kLevitateRiseRate = 1.9f;  // metres a second off the ground
constexpr float kLevitateBlinkLeast = 1.5f;
constexpr int kLevitateRiseMost = 60;     // steps, whatever holds it down

}  // namespace

LevitateSystem::LevitateSystem(Things& things, Map& map, CombatSystem& combat, HealthSystem& health, ParkourSystem& parkour, AbilitySystem& abilities,
                               const DefDatabase& defs)
    : things_(things), map_(map), combat_(combat), health_(health), parkour_(parkour), abilities_(abilities) {
    readNumbers(defs);
}

void LevitateSystem::readNumbers(const TunedDefs& defs) {
    numbers_.clear();
    for (const AbilityDef& a : abilities_.abilities()) {
        if (a.kind != AbilityKind::Levitation) {
            continue;
        }
        const Def& def = defs.get(a.def);
        LevitateNumbers n;
        n.ability = a.defName;
        const auto num = [&](const char* key, float& value) { value = std::max(0.0f, static_cast<float>(def.number((std::string("spell.") + key).c_str(), static_cast<double>(value)))); };
        const auto steps = [&](const char* key, int& value) {
            value = std::max(1, static_cast<int>(std::lround(def.number((std::string("spell.") + key).c_str(), static_cast<double>(value) / static_cast<double>(kLevitateSteps)) *
                                                             static_cast<double>(kLevitateSteps))));
        };
        steps("life", n.life);
        steps("warn", n.warn);
        num("speed", n.speed);
        num("fast", n.fast);
        num("climb", n.climb);
        num("drop", n.drop);
        num("ceiling", n.ceiling);
        num("rise", n.rise);
        num("hover", n.hover);
        num("grip", n.grip);
        num("sinkMost", n.sinkMost);
        num("sinkLeast", n.sinkLeast);
        n.sinkLeast = std::max(0.2f, n.sinkLeast);
        n.sinkMost = std::max(n.sinkLeast, n.sinkMost);
        n.grip = std::max(1.0f, n.grip);
        numbers_.push_back(std::move(n));
    }
}

const LevitateNumbers* LevitateSystem::numbers(const std::string& ability) const {
    for (const LevitateNumbers& n : numbers_) {
        if (n.ability == ability) {
            return &n;
        }
    }
    return nullptr;
}

const Levitating* LevitateSystem::of(Entity pawn) const {
    const entt::registry& reg = things_.registry();
    return reg.valid(pawn) ? reg.try_get<Levitating>(pawn) : nullptr;
}

void LevitateSystem::tell(Entity pawn, const char* what, float amount) const {
    const Levitating* l = of(pawn);
    if (events_ == nullptr || l == nullptr) {
        return;
    }
    const Position& at = things_.registry().get<Position>(pawn);
    const AbilityDef* a = abilities_.find(l->ability);
    Event e;
    e.type = EventType::Spell;
    e.thing = pawn;
    e.def = a != nullptr ? a->def : DefId{};
    e.amount = amount;
    e.x = at.x;
    e.y = at.y;
    e.z = l->z;
    e.cell = cellOf(at);
    e.message = what;
    events_->push_back(std::move(e));
}

// ---- What is round them ---------------------------------------------------------------------------------------------

LevitateSystem::Column LevitateSystem::columnAt(float x, float y, float z) const {
    Column out;
    const int cx = static_cast<int>(std::floor(x));
    const int cy = static_cast<int>(std::floor(y));
    if (!map_.inBounds(CellPos{cx, cy, 0})) {
        out.solid = true;
        return out;
    }
    int level = 0;
    float top = 0.0f;
    bool walk = false;
    if ((map_.hasDeepLevel() && map_.lair().in(x, y) > 0.0f && z < map_.lair().ceilingAt(x, y) + 0.3f) ||
        (map_.hasSkyLevel() && map_.skyRocks().topAt(x, y, z + 0.2f) == map_.skyRocks().topAt(x, y, z + 0.2f))) {
        // Down in the lair, or over a floating rock: parkour knows those.
        if (parkour_.surfaceBelow(x, y, z, level, top, walk)) {
            out.floor = top;
            out.level = level;
            out.walk = walk;
            out.ceiling = level == Map::kDeepLevel ? map_.lair().ceilingAt(x, y) : out.ceiling;
            return out;
        }
    }
    for (int lv = Map::kLevels - 1; lv >= 0; --lv) {
        const CellPos c{cx, cy, lv};
        if (map_.walkable(c) || (lv == 0 && map_.terrain(c) == Terrain::Water)) {
            const float h = map_.heightAt(x, y, lv);
            if (h > z && lv > 0) {
                out.ceiling = std::min(out.ceiling, h - kLevitateSlab);
                continue;
            }
            if (map_.isDoor(c)) {
                // Shut, it opens before them, as it does for the player on foot (MovementSystem).
                out.ceiling = std::min(out.ceiling, h + kLevitateDoorTop);
            }
            out.floor = h + (lv == 0 ? std::max(0.0f, map_.waterDepthAt(x, y, lv)) : 0.0f);
            out.level = lv;
            out.walk = true;
            return out;
        }
        if (lv >= 1) {
            const float h = parkour_.topSurface(c);
            if (std::isfinite(h)) {
                if (h <= z) {
                    out.floor = h;
                    out.level = lv;
                    return out;
                }
                out.ceiling = std::min(out.ceiling, h - kLevitateSlab);  // under a roof; a wall says so itself below
            }
            if (map_.terrain(c) == Terrain::Air) {
                continue;
            }
        }
        const float h = map_.groundHeight(c);
        const uint8_t dm = map_.obstacleDm(c);
        const Entity thing = map_.buildingAt(c);
        const entt::registry& reg = things_.registry();
        const bool wall = map_.terrain(c) == Terrain::Rock || dm == 0 || dm == kObstacleTallDm || (thing != kNoEntity && reg.valid(thing) && reg.all_of<Window>(thing));
        const float over = h + 0.1f * static_cast<float>(dm);
        if (wall || over > z) {
            out.solid = true;
            out.floor = h;
            return out;
        }
        out.floor = over;  // a table, a crate, sandbags: over them
        out.level = lv;
        return out;
    }
    out.solid = true;
    return out;
}

bool LevitateSystem::roomAt(float x, float y, float z, float& floor, float& ceiling) const {
    floor = -1.0e6f;
    ceiling = 1.0e6f;
    if (x < kLevitateEdge || y < kLevitateEdge || x > static_cast<float>(map_.width()) - kLevitateEdge || y > static_cast<float>(map_.height()) - kLevitateEdge) {
        return false;
    }
    for (int i = 0; i < 5; ++i) {
        const float px = x + (i == 1 ? kLevitateHalf : i == 2 ? -kLevitateHalf : 0.0f);
        const float py = y + (i == 3 ? kLevitateHalf : i == 4 ? -kLevitateHalf : 0.0f);
        const Column c = columnAt(px, py, z + kLevitateStepUp);
        if (c.solid) {
            return false;
        }
        floor = std::max(floor, c.floor);
        ceiling = std::min(ceiling, c.ceiling);
    }
    if (ceiling < std::max(z, floor) + kLevitateTall) {
        return false;
    }
    if (trunks_ && (trunks_(x, y, z + kLevitateHead, kLevitateHalf) || trunks_(x, y, z + 0.2f, kLevitateHalf))) {
        return false;
    }
    return !rocks_ || (!rocks_(x, y, z + 0.4f) && !rocks_(x, y, z + kLevitateTall));
}

bool LevitateSystem::fits(float x, float y, float z) const {
    float floor = 0.0f, ceiling = 0.0f;
    return roomAt(x, y, z, floor, ceiling) && floor <= z + 0.02f;
}

// ---- Up and down ----------------------------------------------------------------------------------------------------

bool LevitateSystem::canRise(Entity pawn, std::string& why) const {
    const entt::registry& reg = things_.registry();
    if (!reg.valid(pawn) || !things_.spawned(pawn) || !reg.all_of<Position, Mover, Posture, Health>(pawn) || health_.incapacitated(pawn)) {
        why = "not now";
        return false;
    }
    if (reg.any_of<Rider, Mount, Held, Thrown, KnockedDown>(pawn) || aloftNow(reg, pawn)) {
        why = "something else carries them";
        return false;
    }
    if (reg.all_of<FeetHeld>(pawn)) {
        why = "their feet are frozen to the ground";
        return false;
    }
    if (parkour_.busy(pawn)) {
        why = "they are climbing";
        return false;
    }
    return true;
}

bool LevitateSystem::rise(Entity pawn, const std::string& ability) {
    std::string ignored;
    const LevitateNumbers* n = numbers(ability);
    if (n == nullptr || !canRise(pawn, ignored)) {
        return false;
    }
    entt::registry& reg = things_.registry();
    Levitating l;
    l.ability = ability;
    l.left = l.most = n->life;
    l.z = parkour_.feetZ(pawn);
    Position& at = reg.get<Position>(pawn);
    l.lift = std::max(0.0f, l.z - map_.heightAt(at.x, at.y, Map::footLevel(at.level)));
    Mover& mover = reg.get<Mover>(pawn);
    l.vx = mover.vx * kLevitateSteps;
    l.vy = mover.vy * kLevitateSteps;
    mover.path.clear();
    mover.next = 0;
    reg.remove<Perch>(pawn);
    reg.get<Posture>(pawn).stance = Stance::Standing;
    reg.emplace_or_replace<Levitating>(pawn, std::move(l));
    tell(pawn, "rises", static_cast<float>(n->life) * kLevitateDt);
    return true;
}

void LevitateSystem::land(Entity pawn) {
    Levitating* l = things_.registry().valid(pawn) ? things_.registry().try_get<Levitating>(pawn) : nullptr;
    if (l == nullptr || l->phase == LevitatePhase::Sink) {
        return;
    }
    l->phase = LevitatePhase::Sink;
    l->step = 0;
    tell(pawn, "sinks", l->room);
}

void LevitateSystem::steer(Entity pawn, float x, float y, float z, bool fast) {
    Levitating* l = things_.registry().valid(pawn) ? things_.registry().try_get<Levitating>(pawn) : nullptr;
    if (l == nullptr || !std::isfinite(x + y + z)) {
        return;
    }
    const float flat = std::max(1.0f, std::hypot(x, y));
    l->wantX = x / flat;
    l->wantY = y / flat;
    l->wantZ = std::clamp(z, -1.0f, 1.0f);
    l->fast = fast;
}

// It is over: the wait begins.
void LevitateSystem::end(Entity pawn) {
    entt::registry& reg = things_.registry();
    const std::string ability = reg.get<Levitating>(pawn).ability;
    reg.remove<Levitating>(pawn);
    if (const AbilityDef* a = abilities_.find(ability)) {
        abilities_.rest(pawn, *a);
    }
}

// Knocked senseless, shot down, grabbed: nothing holds it, and it falls like any body.
void LevitateSystem::lose(Entity pawn, Levitating& l, const char* why) {
    entt::registry& reg = things_.registry();
    tell(pawn, why, l.room);
    const float vx = l.vx, vy = l.vy, vz = l.vz;
    const float up = l.lift + 0.9f;
    const bool falls = l.room > 0.5f && !reg.any_of<Thrown, Held, Rider>(pawn);
    end(pawn);
    if (falls && tumble_) {
        tumble_(pawn, vx, vy, vz, up);
    }
}

void LevitateSystem::touchDown(Entity pawn, Levitating& l) {
    entt::registry& reg = things_.registry();
    Position& at = reg.get<Position>(pawn);
    const Column c = columnAt(at.x, at.y, l.z + kLevitateStepUp);
    const float vx = l.vx, vy = l.vy;
    l.z = c.floor;
    l.lift = 0.0f;
    l.room = 0.0f;
    tell(pawn, "lands", std::hypot(vx, vy));
    end(pawn);
    at.level = c.level;
    if (!c.walk) {
        reg.emplace_or_replace<Perch>(pawn, Perch{c.floor});
    }
    if (Mover* mover = reg.try_get<Mover>(pawn)) {
        mover->path.clear();
        mover->next = 0;
        mover->vx = vx * kLevitateDt;
        mover->vy = vy * kLevitateDt;
        mover->fromX = at.x;
        mover->fromY = at.y;
    }
}

// ---- Each step ------------------------------------------------------------------------------------------------------

void LevitateSystem::fly(Entity pawn, Levitating& l, const LevitateNumbers& n) {
    entt::registry& reg = things_.registry();
    Position& at = reg.get<Position>(pawn);
    float floor = 0.0f, ceiling = 0.0f;
    roomAt(at.x, at.y, l.z, floor, ceiling);
    if (floor < -1.0e5f) {
        floor = map_.heightAt(at.x, at.y, Map::footLevel(at.level));
    }
    l.room = std::max(0.0f, l.z - floor);
    const bool helpless = reg.all_of<Stunned>(pawn);
    const float speed = l.fast ? n.fast : n.speed;
    const float share = helpless ? 0.0f : l.phase == LevitatePhase::Sink ? 0.6f : 1.0f;
    const float toX = l.wantX * speed * share;
    const float toY = l.wantY * speed * share;
    // The nearer it is to the speed it wants the gentler it pulls: weight without a jerk at either end.
    const float offX = toX - l.vx, offY = toY - l.vy;
    const float off = std::hypot(offX, offY);
    if (off > 1.0e-4f) {
        const float change = std::min(off, std::min(n.grip, 5.0f * off + 0.8f) * kLevitateDt);
        l.vx += offX / off * change;
        l.vy += offY / off * change;
    }
    float toZ = 0.0f;
    if (l.phase == LevitatePhase::Rise) {
        toZ = std::clamp((n.rise - l.room) * 2.5f, 0.0f, kLevitateRiseRate) + std::max(0.0f, l.wantZ) * n.climb * 0.5f;
    } else if (l.phase == LevitatePhase::Sink || helpless) {
        toZ = -std::clamp(l.room * 0.55f, n.sinkLeast, n.sinkMost);
    } else {
        toZ = l.wantZ > 0.0f ? l.wantZ * n.climb : l.wantZ * n.drop;
        if (toZ > 0.0f) {
            toZ = std::min(toZ, std::max(0.0f, floor + n.ceiling - l.z) * 1.5f);
        } else if (toZ < 0.0f) {
            toZ = std::max(toZ, -std::max(0.0f, l.room - n.hover) * 3.0f);  // it stops over the floor, not on it
        } else if (l.z > floor + n.ceiling + 0.5f) {
            toZ = -1.5f;  // out over the edge of a cliff: no higher over the land below than anywhere
        }
    }
    const float offZ = toZ - l.vz;
    l.vz += std::clamp(offZ, -(5.0f * std::fabs(offZ) + 1.0f) * kLevitateDt, (5.0f * std::fabs(offZ) + 1.0f) * kLevitateDt);

    const float dx = l.vx * kLevitateDt, dy = l.vy * kLevitateDt;
    if (doors_ && std::hypot(l.vx, l.vy) > 0.3f && l.room < 2.5f) {
        doors_(pawn, at.x, at.y, dx, dy, Map::footLevel(at.level));
    }
    // Along whatever stands in the way.
    float nx = at.x + dx, ny = at.y + dy;
    float f = 0.0f, c = 0.0f;
    if (!roomAt(nx, ny, l.z, f, c)) {
        const bool stuck = !roomAt(at.x, at.y, l.z, f, c);
        if (!stuck) {
            const float hard = std::hypot(l.vx, l.vy);
            if (roomAt(nx, at.y, l.z, f, c)) {
                ny = at.y;
                l.vy = 0.0f;
            } else if (roomAt(at.x, ny, l.z, f, c)) {
                nx = at.x;
                l.vx = 0.0f;
            } else {
                nx = at.x;
                ny = at.y;
                l.vx = l.vy = 0.0f;
            }
            if (hard - std::hypot(l.vx, l.vy) > 3.0f) {
                tell(pawn, "bumps", hard);
            }
        } else {
            nx = std::clamp(nx, kLevitateEdge, static_cast<float>(map_.width()) - kLevitateEdge);
            ny = std::clamp(ny, kLevitateEdge, static_cast<float>(map_.height()) - kLevitateEdge);
        }
    }
    at.x = nx;
    at.y = ny;
    if (roomAt(nx, ny, l.z, f, c)) {
        floor = f;
        ceiling = c;
    }
    float nz = l.z + l.vz * kLevitateDt;
    const float least = floor + (l.phase == LevitatePhase::Sink || helpless ? 0.0f : l.phase == LevitatePhase::Rise ? 0.0f : n.hover);
    if (nz < least) {
        // The ground comes up under it: over it, quickly but not at once.
        nz = l.phase == LevitatePhase::Sink ? std::max(nz, least) : std::max(nz, std::min(least, l.z + kLevitateLiftRate * kLevitateDt));
        nz = std::max(nz, floor);
        l.vz = std::max(l.vz, 0.0f);
    }
    if (nz > ceiling - kLevitateTall) {
        nz = std::max(std::min(l.z, ceiling - kLevitateTall), floor);
        l.vz = std::min(l.vz, 0.0f);
    }
    l.z = nz;
    l.room = std::max(0.0f, l.z - floor);
}

// Everybody else reads where it is from its Position, its lift and its Mover.
void LevitateSystem::settle(Entity pawn, Levitating& l) const {
    entt::registry& reg = things_.registry();
    Position& at = reg.get<Position>(pawn);
    const Column c = columnAt(at.x, at.y, l.z + 0.2f);
    if (!c.solid) {
        at.level = c.walk ? c.level : 0;
    }
    l.lift = std::max(0.0f, l.z - map_.heightAt(at.x, at.y, Map::footLevel(at.level)));
    if (Mover* mover = reg.try_get<Mover>(pawn)) {
        mover->path.clear();
        mover->next = 0;
        mover->climbed = 0.0f;
        mover->vx = l.vx * kLevitateDt;
        mover->vy = l.vy * kLevitateDt;
    }
}

void LevitateSystem::step() {
    entt::registry& reg = things_.registry();
    if (reg.storage<Levitating>().empty()) {
        return;
    }
    std::vector<Entity> order;
    for (const Entity e : reg.view<Levitating>()) {
        order.push_back(e);
    }
    std::sort(order.begin(), order.end());
    things_.dropStill(order);
    for (const Entity pawn : order) {
        Levitating& l = reg.get<Levitating>(pawn);
        const LevitateNumbers* n = numbers(l.ability);
        if (n == nullptr || !things_.spawned(pawn) || !reg.all_of<Position, Posture, Health, Mover>(pawn)) {
            reg.remove<Levitating>(pawn);
            continue;
        }
        if (health_.incapacitated(pawn) || reg.any_of<Thrown, KnockedDown, Held, Rider>(pawn)) {
            lose(pawn, l, "falls");
            continue;
        }
        ++l.step;
        l.left = std::max(0, l.left - 1);
        if (l.phase == LevitatePhase::Rise && (l.room >= n->rise - 0.12f || l.step >= kLevitateRiseMost)) {
            l.phase = LevitatePhase::Fly;
            l.step = 0;
        }
        if (l.phase != LevitatePhase::Sink) {
            if (l.left == n->warn) {
                tell(pawn, "warns", static_cast<float>(n->warn) * kLevitateDt);
            }
            if (l.left <= 0 || !reg.all_of<PlayerControl>(pawn) || !abilities_.knows(pawn, l.ability)) {
                land(pawn);
            }
        }
        fly(pawn, l, *n);
        if (l.phase == LevitatePhase::Sink && l.room <= 0.02f) {
            touchDown(pawn, l);
            continue;
        }
        settle(pawn, l);
    }
}

// ---- Blinking in the air ----------------------------------------------------------------------------------------------

bool LevitateSystem::blinkWay(Entity pawn, float ax, float ay, float az, bool open, float range, BlinkWay& out, std::string& why) const {
    const Levitating* l = of(pawn);
    out = BlinkWay{};
    if (l == nullptr) {
        why = "not here";
        return false;
    }
    const Position& at = things_.registry().get<Position>(pawn);
    float dx = open ? ax : ax - at.x;
    float dy = open ? ay : ay - at.y;
    float dz = open ? az : az - l->z;
    const float far = std::sqrt(dx * dx + dy * dy + dz * dz);
    if (far < 0.01f) {
        why = "aim somewhere first";
        return false;
    }
    const float whole = open ? range : std::min(range, far);
    dx /= far;
    dy /= far;
    dz /= far;
    float x = at.x, y = at.y, z = l->z;
    float gone = 0.0f;
    constexpr float kPace = 0.25f;
    while (gone + kPace <= whole) {
        const float nx = x + dx * kPace, ny = y + dy * kPace;
        float nz = z + dz * kPace;
        float floor = 0.0f, ceiling = 0.0f;
        if (!roomAt(nx, ny, nz, floor, ceiling)) {
            break;
        }
        nz = std::max(nz, floor + 0.35f);  // along the ground where the way goes into it
        if (nz + kLevitateTall > ceiling) {
            break;
        }
        x = nx;
        y = ny;
        z = nz;
        gone += kPace;
    }
    if (gone < kLevitateBlinkLeast) {
        why = "there is no way there";
        return false;
    }
    out.x = x;
    out.y = y;
    out.z = z;
    out.level = at.level;
    out.metres = gone;
    out.points.push_back(BlinkWay::Point{at.x, at.y, l->z});
    out.points.push_back(BlinkWay::Point{(at.x + x) * 0.5f, (at.y + y) * 0.5f, (l->z + z) * 0.5f});
    out.points.push_back(BlinkWay::Point{x, y, z});
    return true;
}

void LevitateSystem::put(Entity pawn, float x, float y, float z) {
    entt::registry& reg = things_.registry();
    Levitating* l = reg.valid(pawn) ? reg.try_get<Levitating>(pawn) : nullptr;
    if (l == nullptr) {
        return;
    }
    Position& at = reg.get<Position>(pawn);
    at.x = x;
    at.y = y;
    l->z = z;
    settle(pawn, *l);
}

void LevitateSystem::hashThing(Entity pawn, StateHasher& h) const {
    const Levitating* l = of(pawn);
    if (l == nullptr) {
        return;
    }
    h.add(static_cast<int>(l->phase));
    h.add(l->step);
    h.add(l->left);
    h.add(l->fast);
    for (const float v : {l->z, l->lift, l->room, l->vx, l->vy, l->vz, l->wantX, l->wantY, l->wantZ}) {
        h.add(v);
    }
}

}  // namespace colony
