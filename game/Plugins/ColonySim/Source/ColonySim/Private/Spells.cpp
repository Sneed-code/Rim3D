#include "ColonySim/FrostNova.h"
#include "ColonySim/Spells.h"

#include "ColonySim/Colonist.h"
#include "ColonySim/Combat.h"
#include "ColonySim/Defs.h"
#include "ColonySim/Dread.h"
#include "ColonySim/Explosives.h"
#include "ColonySim/Fire.h"
#include "ColonySim/Flung.h"
#include "ColonySim/Frost.h"
#include "ColonySim/Glide.h"
#include "ColonySim/Hash.h"
#include "ColonySim/Health.h"
#include "ColonySim/Levitate.h"
#include "ColonySim/Map.h"
#include "ColonySim/Movement.h"
#include "ColonySim/Portals.h"
#include "ColonySim/Random.h"
#include "ColonySim/Resonance.h"
#include "ColonySim/Riding.h"
#include "ColonySim/Surge.h"
#include "ColonySim/Waves.h"
#include "ColonySim/Roots.h"
#include "ColonySim/Things.h"
#include "ColonySim/Thrown.h"

#include <algorithm>
#include <cmath>
#include <initializer_list>

// Fireball and Thunderbolt: docs/design/abilities.md "Spells".

namespace colony {

namespace {

constexpr float kSpellSteps = 30.0f;  // steps in a real second at 1x
constexpr float kSpellDt = 1.0f / kSpellSteps;
constexpr float kSpellCeiling = 2.9f;
constexpr int kSpellFlightMost = 240;
constexpr float kDoorSlack = 6.0f;  // metres a caster may have walked back while the door is being drawn
constexpr float kSpellSteady = 2.5f;     // metres the aim may wander and still be going for the same people
constexpr float kSpellSky = 60.0f;       // metres over the spot the lightning is looked at from
constexpr int kNovaLands = 4;  // steps from the hands' coming down to their being there
constexpr float kSpellPi = 3.14159265f;
constexpr float kSpellBrow = 0.12f;      // metres from where a gun is aimed from up to between the eyes

float spellLen(float x, float y, float z) { return std::sqrt(x * x + y * y + z * z); }

int spellSteps(double seconds) { return std::max(0, static_cast<int>(std::lround(seconds * static_cast<double>(kSpellSteps)))); }

}  // namespace

SpellSystem::SpellSystem(Things& things, Map& map, CombatSystem& combat, HealthSystem& health, AbilitySystem& abilities, Fire& fire, const DefDatabase& defs)
    : things_(things), map_(map), combat_(combat), health_(health), abilities_(abilities), fire_(fire), defs_(defs) {
    readNumbers(defs);
}

void SpellSystem::readNumbers(const TunedDefs& defs) {
    numbers_.clear();
    for (const AbilityDef& a : abilities_.abilities()) {
        if (a.kind == AbilityKind::Telekinesis || abilityMartial(a.kind)) {
            continue;
        }
        const Def& def = defs.get(a.def);
        SpellNumbers n;
        const auto num = [&](const char* key, float& value) { value = std::max(0.0f, static_cast<float>(def.number((std::string("spell.") + key).c_str(), static_cast<double>(value)))); };
        n.charge = std::max(1, spellSteps(def.number("spell.charge", 1.5)));
        n.hold = std::max(1, spellSteps(def.number("spell.hold", 2.0)));
        n.throwSteps = std::max(1, static_cast<int>(def.number("spell.throwSteps", 6.0)));
        n.stun = spellSteps(def.number("spell.stun", 0.0));
        n.machineStun = spellSteps(def.number("spell.machineStun", 0.0));
        n.showsBefore = spellSteps(def.number("spell.showsBefore", 0.9));
        num("least", n.least);
        num("speed", n.speed);
        num("lob", n.lob);
        num("radius.0", n.radius[0]);
        num("radius.1", n.radius[1]);
        num("damage.0", n.damage[0]);
        num("damage.1", n.damage[1]);
        num("ball.0", n.ball[0]);
        num("ball.1", n.ball[1]);
        num("penetration", n.penetration);
        num("domeFactor", n.domeFactor);
        num("wetReach", n.wetReach);
        num("wetShare", n.wetShare);
        num("showsAt", n.showsAt);
        num("kg", n.kg);
        num("slow", n.slow);
        num("machineShare", n.machineShare);
        num("detour", n.detour);
        num("jumpRange", n.jumpRange);
        num("fade", n.fade);
        num("windUp", n.windUp);
        num("curve", n.curve);
        num("mist", n.mist);
        num("shove.kg", n.shoveKg);
        num("shove.speed", n.shoveSpeed);
        n.curve = std::min(n.curve, 40.0f);
        n.jumps = std::max(0, static_cast<int>(def.number("spell.jumps", 0.0)));
        num("core", n.stormCore);
        num("outer", n.stormOuter);
        num("peak", n.stormPeak);
        num("travel", n.stormTravel);
        n.slow = std::min(1.0f, n.slow);
        n.straight = def.flag("spell.straight");
        n.range = a.range;
        n.shots = std::max(1, static_cast<int>(def.number("spell.shots", 1.0)));
        n.gap = std::max(1, spellSteps(def.number("spell.gap", 0.17)));
        n.life = spellSteps(def.number("spell.life", 0.0));
        n.every = std::max(1, spellSteps(def.number("spell.every", 1.5)));
        n.least = std::min(1.0f, n.least);
        n.speed = std::max(5.0f, n.speed);
        n.lob = std::clamp(n.lob, 5.0f, 60.0f);
        if (a.kind == AbilityKind::ColdCone) {
            const FrostNumbers cold = FrostSystem::read(def);
            n.reach = cold.flow.reach;
            n.wide = cold.flow.wide;
            n.throwSteps = std::max(1, spellSteps(cold.flow.seconds));
        }
        if (def.has("spell.surge")) {
            const SurgeNumbers surge = SurgeSystem::read(def, defs.all());
            n.reach = surge.shape.reach;
            n.wide = surge.shape.half;
            if (surge.kind == SurgeKind::Breath) {
                n.wide = surge.flow.wide;
                n.throwSteps = std::max(n.throwSteps, spellSteps(surge.flow.seconds));
            }
        }
        if (def.has("spell.wave")) {
            const WaveNumbers wave = WaveSystem::read(def, defs.all());
            n.reach = wave.shape.reach + wave.shape.ahead;
            n.wide = wave.shape.wide;
        }
        n.damageType = defs.idOf("DamageTypes", def.text("spell.damageDef", "Burn"));
        numbers_.emplace_back(a.defName, n);
    }
}

const SpellNumbers* SpellSystem::numbers(const std::string& ability) const {
    for (const auto& [name, n] : numbers_) {
        if (name == ability) {
            return &n;
        }
    }
    return nullptr;
}

const SpellCast* SpellSystem::castOf(Entity caster) const {
    for (const SpellCast& c : casts_) {
        if (c.caster == caster) {
            return &c;
        }
    }
    return nullptr;
}

// Cast with one hand, whatever the other one holds: the weapon stays out.
bool SpellSystem::armed(AbilityKind kind) { return kind == AbilityKind::Levitation || kind == AbilityKind::TimeStop; }

void SpellSystem::tell(const char* what, Entity caster, const std::string& ability, float x, float y, float z, int level, float amount) const {
    const AbilityDef* a = abilities_.find(ability);
    if (events_ == nullptr || a == nullptr) {
        return;
    }
    Event e;
    e.type = EventType::Spell;
    e.thing = caster;
    e.def = a->def;
    e.x = x;
    e.y = y;
    e.z = z;
    e.cell = CellPos{static_cast<int>(std::floor(x)), static_cast<int>(std::floor(y)), level};
    e.amount = amount;
    e.message = what;
    events_->push_back(std::move(e));
}

bool SpellSystem::wet(float x, float y, int level) const { return map_.waterDepthAt(x, y, level) > 0.03f; }

bool SpellSystem::hand(Entity caster, float towardX, float towardY, bool letGo, float& x, float& y, float& z, int thrust) const {
    float cx = 0.0f, cy = 0.0f, cz = 0.0f;
    if (!combat_.aimPoint(caster, cx, cy, cz)) {
        return false;
    }
    const entt::registry& reg = things_.registry();
    const Position& at = reg.get<Position>(caster);
    const Posture& posture = reg.get<Posture>(caster);
    float fx = posture.facingX;
    float fy = posture.facingY;
    if (letGo) {
        const float d = std::hypot(towardX, towardY);
        if (d > 0.05f) {
            fx = towardX / d;
            fy = towardY / d;
        }
    }
    // The right hand: before the chest while it swells, up beside the head where the arm lets go.
    // A palm thrust out: at the end of a straight arm, before the breastbone.
    const float ahead = thrust != 0 ? 0.66f : letGo ? 0.35f : 0.5f;
    const float side = thrust == 1 ? 0.13f : thrust == 2 ? -0.13f : letGo ? 0.22f : 0.26f;
    x = at.x + fx * ahead - fy * side;
    y = at.y + fy * ahead + fx * side;
    z = cz + (thrust != 0 ? 0.16f : letGo ? 0.55f : 0.12f);
    const TraceHit blocked = combat_.trace(at.x, at.y, cz, x, y, z, at.level, caster, CellPos{-1, -1, 0}, false);
    if (blocked.kind != ProjectileHitKind::None) {
        x = at.x;  // hard up against a wall: from close to the body
        y = at.y;
        z = cz + 0.3f;
    }
    return true;
}

bool SpellSystem::brow(const SpellCast& c, float& x, float& y, float& z, float& dx, float& dy, float& dz) const {
    float cx = 0.0f, cy = 0.0f, cz = 0.0f;
    if (!combat_.aimPoint(c.caster, cx, cy, cz)) {
        return false;
    }
    const entt::registry& reg = things_.registry();
    const Position& at = reg.get<Position>(c.caster);
    const Posture& posture = reg.get<Posture>(c.caster);
    x = at.x;
    y = at.y;
    z = cz + kSpellBrow;
    dx = c.aimX;
    dy = c.aimY;
    dz = c.aimZ;
    if (!c.open) {
        float tx = c.aimX, ty = c.aimY, tz = c.aimZ;
        if (c.lock != kNoEntity) {
            lockAt(c.lock, tx, ty, tz);
        }
        dx = tx - x;
        dy = ty - y;
        dz = tz - z;
    }
    float flat = std::hypot(dx, dy);
    if (flat < 0.3f) {  // at their own feet or straight up: the way they look
        dx = posture.facingX * std::max(0.3f, flat);
        dy = posture.facingY * std::max(0.3f, flat);
        flat = std::hypot(dx, dy);
    }
    dz = std::clamp(dz, -1.1f * flat, 1.7f * flat);
    const float l = std::max(1.0e-3f, spellLen(dx, dy, dz));
    dx /= l;
    dy /= l;
    dz /= l;
    return true;
}

bool SpellSystem::bothHands(const SpellCast& c, float& x, float& y, float& z, float& dx, float& dy, float& dz) const {
    float cx = 0.0f, cy = 0.0f, cz = 0.0f;
    if (!combat_.aimPoint(c.caster, cx, cy, cz)) {
        return false;
    }
    const entt::registry& reg = things_.registry();
    const Position& at = reg.get<Position>(c.caster);
    const Posture& posture = reg.get<Posture>(c.caster);
    float tx = c.aimX, ty = c.aimY, tz = c.aimZ;
    if (c.open) {
        dx = c.aimX;
        dy = c.aimY;
        dz = c.aimZ;
    } else {
        if (c.lock != kNoEntity) {
            lockAt(c.lock, tx, ty, tz);
        }
        dx = tx - at.x;
        dy = ty - at.y;
        dz = tz - cz;
    }
    float flat = std::hypot(dx, dy);
    if (flat < 0.3f) {  // at their own feet or straight up: the way they look
        dx = posture.facingX * std::max(0.3f, flat);
        dy = posture.facingY * std::max(0.3f, flat);
        flat = std::hypot(dx, dy);
    }
    dz = std::clamp(dz, -1.1f * flat, 1.7f * flat);
    const float l = spellLen(dx, dy, dz);
    dx /= l;
    dy /= l;
    dz /= l;
    // Clear of their own body whichever way it goes.
    x = at.x + dx * 0.62f;
    y = at.y + dy * 0.62f;
    z = cz + 0.05f + dz * 0.45f;
    const TraceHit blocked = combat_.trace(at.x, at.y, cz, x, y, z, at.level, c.caster, CellPos{-1, -1, 0}, false);
    if (blocked.kind != ProjectileHitKind::None) {
        x = at.x + (blocked.x - at.x) * 0.8f;
        y = at.y + (blocked.y - at.y) * 0.8f;
        z = cz + (blocked.z - cz) * 0.8f;
    }
    return true;
}

bool SpellSystem::surgeFrom(const SpellCast& c, const AbilityDef& a, float& x, float& y, float& z, float& dx, float& dy, float& dz) const {
    if (!bothHands(c, x, y, z, dx, dy, dz)) {
        return false;
    }
    const Position& at = things_.registry().get<Position>(c.caster);
    if (a.kind == AbilityKind::DragonBreath) {
        // In front of the lips. Crouched and bent forward as they breathe out (CastMotion), the mouth is half a metre ahead of the
        // hips and hardly over where the breastbone was.
        z += 0.08f * combat_.hitboxScale(c.caster);
        return true;
    }
    // Out of the ground under the foot, or all round them.
    const float flat = std::max(1.0e-3f, std::hypot(dx, dy));
    dx /= flat;
    dy /= flat;
    dz = 0.0f;
    x = at.x;
    y = at.y;
    z = map_.heightAt(at.x, at.y, Map::footLevel(at.level)) + combat_.liftOf(c.caster);
    return true;
}

// ---- Casting --------------------------------------------------------------------------------------------------------

bool SpellSystem::canStrike(Entity caster, const AbilityDef& a, float x, float y, float z, int& level, std::string& why) const {
    const entt::registry& reg = things_.registry();
    if (!reg.valid(caster) || !reg.all_of<Position>(caster) || !std::isfinite(x + y + z)) {
        why = "not here";
        return false;
    }
    const Position& at = reg.get<Position>(caster);
    level = at.level;
    const CellPos ground{static_cast<int>(std::floor(x)), static_cast<int>(std::floor(y)), 0};
    if (!map_.inBounds(ground)) {
        why = "nothing there to strike";
        return false;
    }
    if (level == Map::kDeepLevel) {
        why = "there is no sky down here";
        return false;
    }
    if (map_.hasSkyLevel()) {
        level = map_.levelNear(x, y, z, level == Map::kSkyLevel ? 0 : level);
    }
    if (level != Map::kSkyLevel) {
        // The highest floor there: what the sky sees.
        level = 0;
        for (int up = 1; up < Map::kSkyLevel; ++up) {
            const CellPos over{ground.x, ground.y, up};
            if (map_.inBounds(over) && map_.terrain(over) == Terrain::UpperFloor) {
                level = up;
            }
        }
        if (map_.roof(CellPos{ground.x, ground.y, level}) != Roof::None || !map_.openToSky(x, y)) {
            why = "there's a roof over that spot";
            return false;
        }
    }
    if (std::hypot(x - at.x, y - at.y) > a.range) {
        why = "out of range";
        return false;
    }
    return true;
}

bool SpellSystem::lockAt(Entity whom, float& x, float& y, float& z) const {
    if (!abilities_.middleOf(whom, x, y, z)) {
        return false;
    }
    // A big animal is hit where its hitboxes are, a man's high (CombatSystem::hitboxScale): its own middle is over them.
    const entt::registry& reg = things_.registry();
    if (const Position* at = reg.try_get<Position>(whom); at != nullptr && reg.get<Thing>(whom).category == ThingCategory::Pawn && !reg.all_of<Held>(whom) && !reg.all_of<Thrown>(whom)) {
        z = std::min(z, map_.heightAt(at->x, at->y, Map::footLevel(at->level)) + combat_.liftOf(whom) + 1.15f * combat_.hitboxScale(whom));
    }
    return true;
}

bool SpellSystem::cast(Entity caster, const std::string& ability, float ax, float ay, float az, bool open, Entity lock, std::string& why) {
    const entt::registry& reg = things_.registry();
    const AbilityDef* a = abilities_.find(ability);
    const SpellNumbers* n = numbers(ability);
    if (a == nullptr || n == nullptr) {
        why = "that is no spell";
        return false;
    }
    if (!abilities_.ready(caster, *a, why)) {
        return false;
    }
    if (!std::isfinite(ax + ay + az)) {
        why = "aim somewhere first";
        return false;
    }
    SpellCast c;
    c.caster = caster;
    c.ability = ability;
    c.health = abilities_.hitPoints(caster);
    if (!abilities_.composed(caster, a->breakBlow, c.health)) {
        why = "they can't concentrate";
        return false;
    }
    if (reg.any_of<Rider, Gliding, Casting>(caster)) {
        why = "their hands are full";
        return false;
    }
    if (lock != kNoEntity && lock != caster && a->kind != AbilityKind::DimensionalDoor && lockAt(lock, ax, ay, az)) {
        c.lock = lock;
        open = false;
    }
    c.aimX = ax;
    c.aimY = ay;
    c.aimZ = az;
    c.open = open;
    if (a->kind == AbilityKind::Blink) {
        BlinkWay way;
        if ((heldBody_ && heldBody_(caster)) || !blinkWay(caster, *a, ax, ay, az, open, way, why)) {
            why = why.empty() ? "not now" : why;
            return false;
        }
        abilities_.pay(caster, *a);
        abilities_.rest(caster, *a);
        blink(caster, *a, way);  // all of it, at once
        return true;
    }
    if (spellOpens(a->kind)) {
        c.open = false;
        c.lock = kNoEntity;
        if (!canOpen(caster, *a, c.aimX, c.aimY, c.aimZ, c.level, why)) {
            return false;
        }
    }
    if (a->kind == AbilityKind::DimensionalDoor) {
        PortalPair door;
        if (portals_ == nullptr || !portals_->place(caster, a->range, n->radius[1], ax, ay, az, open, door, why)) {
            why = why.empty() ? "not now" : why;
            return false;
        }
        c.lock = kNoEntity;
        c.open = false;  // from here on the middle of the far ball
        c.aimX = door.end[1].x;
        c.aimY = door.end[1].y;
        c.aimZ = door.end[1].z;
        c.level = door.end[1].level;
    }
    if (a->kind == AbilityKind::TimeStop) {
        if (things_.stopped() || !reg.all_of<PlayerControl>(caster)) {
            why = things_.stopped() ? "time stands still already" : "only somebody you control can do that";  // the world would stand and nobody act in it
            return false;
        }
        c.open = false;
        c.lock = kNoEntity;
        c.level = reg.get<Position>(caster).level;
        if (!combat_.aimPoint(caster, c.aimX, c.aimY, c.aimZ)) {
            why = "not now";
            return false;
        }
    }
    if (a->kind == AbilityKind::Thunderbolt) {
        c.open = false;
        c.lock = kNoEntity;  // the spot is fixed, whoever stood there
        if (!canStrike(caster, *a, ax, ay, az, c.level, why)) {
            return false;
        }
        c.aimZ = map_.heightAt(ax, ay, c.level);
    }
    if (a->kind == AbilityKind::ChainLightning && chainTarget(caster, *a, c.aimX, c.aimY, c.aimZ, c.open, c.lock) == kNoEntity) {
        why = "nobody there to strike";
        return false;
    }
    if (a->kind == AbilityKind::Roots) {
        const Entity whom = chainTarget(caster, *a, c.aimX, c.aimY, c.aimZ, c.open, c.lock);
        if (whom == kNoEntity || roots_ == nullptr || !roots_->canBind(whom, ability, why)) {
            why = why.empty() ? "nobody there to bind" : why;
            return false;
        }
        c.marks.assign(1, whom);  // it is for that one, wherever they run in the meantime
    }
    if (a->kind == AbilityKind::Levitation && (levitate_ == nullptr || (heldBody_ && heldBody_(caster)) || !levitate_->canRise(caster, why))) {
        why = why.empty() ? "not now" : why;
        return false;
    }
    c.heldX = c.aimX;
    c.heldY = c.aimY;
    abilities_.pay(caster, *a);
    if (!armed(a->kind)) {
        combat_.needHands(caster);
    }
    casts_.insert(std::lower_bound(casts_.begin(), casts_.end(), caster, [](const SpellCast& o, Entity e) { return o.caster < e; }), c);
    float x = 0.0f, y = 0.0f, z = 0.0f;
    hand(caster, 0.0f, 0.0f, false, x, y, z);
    tell("cast", caster, ability, x, y, z, reg.get<Position>(caster).level, static_cast<float>(n->charge) * kSpellDt);
    return true;
}

void SpellSystem::aim(Entity caster, float ax, float ay, float az, bool open, Entity lock) {
    if (!std::isfinite(ax + ay + az)) {
        return;
    }
    for (SpellCast& c : casts_) {
        const AbilityDef* a = c.caster == caster ? abilities_.find(c.ability) : nullptr;
        if (a == nullptr || a->kind == AbilityKind::Thunderbolt || spellOpens(a->kind) || a->kind == AbilityKind::TimeStop || a->kind == AbilityKind::DimensionalDoor || (c.phase == SpellPhase::Throw && a->kind != AbilityKind::Knell)) {
            continue;  // the spot was fixed when the cast began
        }
        c.aimX = ax;
        c.aimY = ay;
        c.aimZ = az;
        c.open = open;
        c.lock = lock != caster ? lock : kNoEntity;
    }
}

bool SpellSystem::release(Entity caster, std::string& why) {
    for (SpellCast& c : casts_) {
        if (c.caster == caster) {
            const AbilityDef* a = abilities_.find(c.ability);
            if (a != nullptr && (a->kind == AbilityKind::Fireball || a->kind == AbilityKind::Frostbolt || a->kind == AbilityKind::Shadowbolt)) {
                c.go = true;
                return true;
            }
            why = a != nullptr && a->kind == AbilityKind::Thunderbolt ? "it comes down by itself" : "it goes by itself";
            return false;
        }
    }
    why = "nothing in their hand";
    return false;
}

void SpellSystem::drop(Entity caster) {
    casts_.erase(std::remove_if(casts_.begin(), casts_.end(), [&](const SpellCast& c) { return c.caster == caster; }), casts_.end());
}

void SpellSystem::putOut(Entity caster) {
    const SpellCast* found = castOf(caster);
    if (found == nullptr || found->phase == SpellPhase::Throw) {
        return;
    }
    const SpellCast c = *found;
    drop(caster);
    if (const AbilityDef* a = abilities_.find(c.ability)) {
        abilities_.giveBack(caster, *a);
    }
    float x = c.aimX, y = c.aimY, z = c.aimZ;
    hand(caster, 0.0f, 0.0f, false, x, y, z);
    tell("out", caster, c.ability, x, y, z, 0, c.power);
}

void SpellSystem::breakOff(Entity caster) {
    const SpellCast* found = castOf(caster);
    if (found == nullptr) {
        return;
    }
    const SpellCast c = *found;
    drop(caster);
    if (const AbilityDef* a = abilities_.find(c.ability)) {
        if (c.blast != 0 && a->kind == AbilityKind::DragonBreath) {
            surge_->stop(c.blast);
        } else if (c.blast != 0 && a->kind == AbilityKind::ColdCone) {
            frost_->stop(c.blast);  // what is out goes on without them
        }
        abilities_.rest(caster, *a);
    }
    float x = c.aimX, y = c.aimY, z = c.aimZ;
    if (things_.registry().valid(caster)) {
        hand(caster, 0.0f, 0.0f, false, x, y, z);
    }
    tell("broken", caster, c.ability, x, y, z, 0, c.power);
}

// ---- The fireball in the air ----------------------------------------------------------------------------------------

bool SpellSystem::fly(SpellBall& b, const SpellNumbers& n, Entity& struck, bool& pawn, float normal[3], TraceHit* met) const {
    const float gravity = n.straight ? 0.0f : combat_.gravity() * kSpellSteps * kSpellSteps;
    if (map_.hasSkyLevel()) {
        b.level = map_.levelNear(b.x, b.y, b.z, b.level);
    }
    if (b.turns > 0) {
        --b.turns;
        const float c = std::cos(b.turn), s = std::sin(b.turn);
        const float vx = b.vx * c - b.vy * s;
        b.vy = b.vx * s + b.vy * c;
        b.vx = vx;
    }
    const float nx = b.x + b.vx * kSpellDt;
    const float ny = b.y + b.vy * kSpellDt;
    const float nz = b.z + b.vz * kSpellDt - 0.5f * gravity * kSpellDt * kSpellDt;
    normal[0] = 0.0f;
    normal[1] = 0.0f;
    normal[2] = 1.0f;
    struck = kNoEntity;
    pawn = false;
    const CellPos cell{static_cast<int>(std::floor(b.x)), static_cast<int>(std::floor(b.y)), b.level};
    const TraceHit hit = combat_.trace(b.x, b.y, b.z, nx, ny, nz, b.level, b.caster, CellPos{-1, -1, 0}, true, nullptr, true);
    const float gone = spellLen(nx - b.x, ny - b.y, nz - b.z);
    if (hit.kind != ProjectileHitKind::None) {
        TraceHit face = hit;
        face.cell.level = b.level;
        const float d = std::max(1.0e-4f, gone);
        flungFace(map_, face, (nx - b.x) / d, (ny - b.y) / d, (nz - b.z) / d, normal[0], normal[1], normal[2]);
        struck = hit.thing;
        pawn = hit.kind == ProjectileHitKind::Pawn;
        // A hand's breadth short of it, so the burst is on this side of the wall.
        const float back = std::min(0.12f, gone * hit.t);
        b.x = hit.x - (nx - b.x) / d * back;
        b.y = hit.y - (ny - b.y) / d * back;
        b.z = hit.z - (nz - b.z) / d * back;
        if (met != nullptr) {
            *met = hit;
        }
        return true;
    }
    if (map_.inBounds(cell) && b.level != Map::kSkyLevel && map_.roof(cell) != Roof::None) {
        const float roof = map_.heightAt(b.x, b.y, b.level) + kSpellCeiling;
        if (b.z < roof && nz >= roof) {
            b.z = roof - 0.1f;
            normal[2] = -1.0f;
            return true;
        }
    }
    b.x = nx;
    b.y = ny;
    b.z = nz;
    b.vz -= gravity * kSpellDt;
    const float ground = map_.heightAt(nx, ny, b.level);
    const float water = std::max(0.0f, map_.waterDepthAt(nx, ny, b.level));
    if (nz <= ground + water) {
        b.z = ground + water + 0.02f;
        return true;
    }
    return false;
}

ThrowPath SpellSystem::path(Entity caster, const SpellNumbers& n, float power, float ax, float ay, float az, bool open, Entity lock, int thrust) const {
    ThrowPath best;
    const entt::registry& reg = things_.registry();
    if (!reg.valid(caster) || !reg.all_of<Position>(caster)) {
        return best;
    }
    const Position& at = reg.get<Position>(caster);
    const float gravity = n.straight ? 0.0f : combat_.gravity() * kSpellSteps * kSpellSteps;
    float tx = ax;
    float ty = ay;
    float tz = az;
    float mx = 0.0f;
    float my = 0.0f;
    float mz = 0.0f;
    if (lock != kNoEntity && lockAt(lock, tx, ty, tz)) {
        open = false;
        driftOf(lock, mx, my, mz);
    }
    float x = 0.0f, y = 0.0f, z = 0.0f;
    if (!hand(caster, open ? ax : tx - at.x, open ? ay : ty - at.y, true, x, y, z, thrust)) {
        return best;
    }
    const float tilt = n.straight ? n.curve * kSpellPi / 180.0f : 0.0f;
    if (open && tilt > 0.0f) {
        // It comes back on to the way they look where that meets something.
        const float d = std::max(1.0e-3f, spellLen(ax, ay, az));
        const float dx = ax / d * n.range, dy = ay / d * n.range, dz = az / d * n.range;
        const TraceHit seen = combat_.trace(x, y, z, x + dx, y + dy, z + dz, at.level, caster, CellPos{-1, -1, 0}, true, nullptr, true);
        const float t = seen.kind != ProjectileHitKind::None ? seen.t : 1.0f;
        tx = x + dx * t;
        ty = y + dy * t;
        tz = z + dz * t;
        open = false;
    }
    // Thrown up at one angle and only as hard as it takes to come down there; flatter when a roof or a branch is in the way.
    float bestMiss = 1.0e30f;
    for (const float share : {1.0f, 0.55f, 0.25f, 0.0f}) {
        float vx = 0.0f, vy = 0.0f, vz = 0.0f;
        bool reaches = true;
        float gx = tx;
        float gy = ty;
        if (open) {
            const float d = std::max(1.0e-3f, spellLen(ax, ay, az));
            vx = ax / d * n.speed;
            vy = ay / d * n.speed;
            vz = az / d * n.speed;
        } else {
            float time = 0.0f;
            for (int pass = 0; pass < (mx != 0.0f || my != 0.0f ? 4 : 1); ++pass) {
                gx = tx + mx * time;
                gy = ty + my * time;
                const float dx = gx - x;
                const float dy = gy - y;
                const float d = std::max(0.05f, std::hypot(dx, dy));
                const float dz = tz - z;
                if (n.straight) {
                    const float rise = dz + mz * time;
                    const float whole = std::max(0.05f, spellLen(dx, dy, rise));
                    vx = dx / whole * n.speed;
                    vy = dy / whole * n.speed;
                    vz = rise / whole * n.speed;
                    reaches = whole <= n.range;
                    time = whole / n.speed;
                    continue;
                }
                const float straight = std::atan2(dz, d);
                const float up = std::clamp(std::max(n.lob * share * kSpellPi / 180.0f, straight + (2.0f + 10.0f * share) * kSpellPi / 180.0f), straight + 0.01f, 1.45f);
                const float c = std::cos(up);
                const float fall = d * std::tan(up) - dz;
                float v = fall > 1.0e-4f ? std::sqrt(gravity * d * d / (2.0f * c * c * fall)) : n.speed * 2.0f;
                float angle = up;
                reaches = v <= n.speed;
                if (!reaches) {
                    v = n.speed;
                    // The flatter of the two arcs at full strength, or as far as an arm throws.
                    const float v2 = v * v;
                    const float root = v2 * v2 - gravity * (gravity * d * d + 2.0f * dz * v2);
                    reaches = root >= 0.0f;
                    angle = reaches ? std::atan((v2 - std::sqrt(root)) / (gravity * d)) : 0.75f;
                }
                vx = dx / d * v * std::cos(angle);
                vy = dy / d * v * std::cos(angle);
                vz = v * std::sin(angle);
                time = d / std::max(0.5f, v * std::cos(angle));
            }
        }
        ThrowPath out;
        if (tilt > 0.0f) {
            // Out to the right and back: an arc over the straight way, flatter where something stands in it. All of its turning is
            // done where it arrives; past that it goes straight on.
            const float a = tilt * share;
            const float gone = std::max(0.05f, std::hypot(gx - x, gy - y));
            const float flat = std::max(0.1f, std::hypot(vx, vy));
            const float longer = a > 1.0e-3f ? a / std::sin(a) : 1.0f;
            const float steps = std::max(1.0f, gone * longer / flat * kSpellSteps);
            out.turns = static_cast<int>(std::ceil(steps));
            out.turn = a > 1.0e-3f ? -2.0f * a / steps : 0.0f;
            const float first = -out.turn * 0.5f * (steps + 1.0f);
            const float c = std::cos(first), s = std::sin(first);
            const float wx = vx * c - vy * s;
            vy = vx * s + vy * c;
            vx = wx;
            vz /= longer;
        }
        out.vx = vx;
        out.vy = vy;
        out.vz = vz;
        out.speed = spellLen(vx, vy, vz);
        out.reaches = reaches;
        SpellBall b;
        b.caster = caster;
        b.x = x;
        b.y = y;
        b.z = z;
        b.vx = vx;
        b.vy = vy;
        b.vz = vz;
        b.turn = out.turn;
        b.turns = out.turns;
        b.level = at.level;
        out.points.push_back(ThrowPath::Point{x, y, z});
        float normal[3] = {0.0f, 0.0f, 1.0f};
        for (int i = 0; i < kSpellFlightMost && !out.lands; ++i) {
            if (b.x < 0.0f || b.y < 0.0f || b.x >= static_cast<float>(map_.width()) || b.y >= static_cast<float>(map_.height())) {
                break;
            }
            out.lands = fly(b, n, out.hit, out.pawn, normal);
            out.points.push_back(ThrowPath::Point{b.x, b.y, b.z});
            if (n.straight && !out.lands && spellLen(b.x - x, b.y - y, b.z - z) >= n.range) {
                break;  // spent
            }
        }
        out.x = b.x;
        out.y = b.y;
        out.z = b.z;
        out.nx = normal[0];
        out.ny = normal[1];
        out.nz = normal[2];
        out.hitSpeed = spellLen(b.vx, b.vy, b.vz);
        out.damage = damageOf(n, power);
        out.metres = std::hypot(b.x - x, b.y - y);
        out.seconds = static_cast<float>(out.points.size() - 1) * kSpellDt;
        const float miss = open ? 0.0f : spellLen(b.x - gx, b.y - gy, b.z - tz);
        if (miss < bestMiss - 0.3f) {
            bestMiss = miss;
            best = std::move(out);
        }
        if ((n.straight && tilt <= 0.0f) || miss < 1.0f || (lock != kNoEntity && best.hit == lock)) {
            break;
        }
    }
    return best;
}

void SpellSystem::burst(const SpellBall& b, Rng& rng) {
    const AbilityDef* a = abilities_.find(b.ability);
    const SpellNumbers* n = numbers(b.ability);
    if (a == nullptr || n == nullptr) {
        return;
    }
    const float radius = radiusOf(*n, b.power);
    const int level = map_.levelNear(b.x, b.y, b.z, b.level);
    tell("burst", b.caster, b.ability, b.x, b.y, b.z, level, b.power);
    // The heart of it burns hard at once; the blast lights what else is in reach (Fire).
    const float heart = std::max(0.6f, radius * 0.45f);
    const int r = static_cast<int>(std::ceil(heart));
    const CellPos middle{static_cast<int>(std::floor(b.x)), static_cast<int>(std::floor(b.y)), level};
    if (b.z - map_.heightAt(b.x, b.y, level) < radius && !wet(b.x, b.y, level)) {
        for (int dy = -r; dy <= r; ++dy) {
            for (int dx = -r; dx <= r; ++dx) {
                const CellPos c{middle.x + dx, middle.y + dy, level};
                const float d = std::hypot(static_cast<float>(c.x) + 0.5f - b.x, static_cast<float>(c.y) + 0.5f - b.y);
                if (map_.inBounds(c) && d <= heart && (spares_ == nullptr || !spares_->ground(b.caster, c)) && !wet(static_cast<float>(c.x) + 0.5f, static_cast<float>(c.y) + 0.5f, level)) {
                    fire_.ignite(c, 0.3f + 0.6f * b.power * (1.0f - d / heart));
                }
            }
        }
    }
    Explosion ex;
    ex.x = b.x;
    ex.y = b.y;
    ex.z = b.z;
    ex.level = level;
    ex.radius = radius;
    ex.damage = damageOf(*n, b.power);
    ex.damageType = n->damageType;
    ex.penetration = n->penetration;
    ex.instigator = things_.registry().valid(b.caster) ? b.caster : kNoEntity;
    ex.seed = (static_cast<uint64_t>(rng.next()) << 32) | rng.next();
    ex.sourceDef = a->def;
    ex.ability = true;
    combat_.explode(ex);
}

// ---- The lightning --------------------------------------------------------------------------------------------------

void SpellSystem::strike(const SpellCast& c, const AbilityDef& a, const SpellNumbers& n, Rng& rng) {
    const entt::registry& reg = things_.registry();
    const float x = c.aimX;
    const float y = c.aimY;
    const float ground = map_.heightAt(x, y, c.level);
    const float radius = radiusOf(n, 1.0f);
    const float damage = damageOf(n, 1.0f);
    // It takes the highest thing on the spot.
    const TraceHit top = combat_.trace(x, y, ground + kSpellSky, x, y, ground - 0.2f, c.level, kNoEntity, CellPos{-1, -1, 0}, true, nullptr, true);
    float z = top.kind != ProjectileHitKind::None ? std::max(ground, top.z) : ground;
    float t = 1.0f;
    const bool dome = domes_ && domes_(x, y, ground + kSpellSky, x, y, z, c.caster, damage * n.domeFactor, false, t);
    if (dome) {
        z = ground + kSpellSky + (z - ground - kSpellSky) * t;
    }
    if (events_ != nullptr) {
        Event e;
        e.type = EventType::LightningStrike;
        e.thing = c.caster;
        e.target = top.thing;
        e.def = a.def;
        e.x = x;
        e.y = y;
        e.z = z;
        e.amount = radius;
        e.cell = CellPos{static_cast<int>(std::floor(x)), static_cast<int>(std::floor(y)), c.level};
        e.message = dome ? "dome" : "";
        events_->push_back(std::move(e));
    }
    tell("strike", c.caster, c.ability, x, y, z, c.level, radius);
    if (dome) {
        return;  // it runs down over the field and away
    }
    // Who is in reach, before the blast throws them about.
    struct Shocked {
        Entity pawn;
        float share;
        bool wetOnly;
    };
    std::vector<Shocked> shocked;
    const bool water = wet(x, y, c.level);
    const float reach = water ? radius * std::max(1.0f, n.wetReach) : radius;
    for (const auto [pawn, thing, pos, health] : reg.view<const Thing, const Position, const Health>().each()) {
        const float d = std::hypot(pos.x - x, pos.y - y);
        if (thing.category != ThingCategory::Pawn || health.dead || pos.level != c.level || d > reach || (spares_ != nullptr && (*spares_)(c.caster, pawn))) {
            continue;
        }
        if (d > radius) {
            if (wet(pos.x, pos.y, pos.level)) {
                shocked.push_back(Shocked{pawn, n.wetShare, true});
            }
            continue;
        }
        float px = 0.0f, py = 0.0f, pz = 0.0f;
        combat_.aimPoint(pawn, px, py, pz);
        const TraceHit wall = combat_.trace(x, y, std::max(ground + 0.5f, std::min(z + 0.3f, ground + 2.0f)), px, py, pz, c.level, kNoEntity, CellPos{-1, -1, 0}, false);
        if (wall.kind == ProjectileHitKind::None || wall.t > 0.97f) {
            shocked.push_back(Shocked{pawn, 1.0f - 0.4f * d / radius, false});
        }
    }
    std::sort(shocked.begin(), shocked.end(), [](const Shocked& l, const Shocked& r) { return l.pawn < r.pawn; });
    Explosion ex;
    ex.x = x;
    ex.y = y;
    ex.z = std::min(z, ground + 1.2f);
    ex.level = c.level;
    ex.radius = radius;
    ex.damage = damage;
    ex.damageType = n.damageType;
    ex.penetration = n.penetration;
    ex.instigator = reg.valid(c.caster) ? c.caster : kNoEntity;
    ex.seed = (static_cast<uint64_t>(rng.next()) << 32) | rng.next();
    ex.sourceDef = a.def;
    ex.ability = true;
    combat_.explode(ex);
    for (const Shocked& s : shocked) {
        if (!reg.valid(s.pawn) || !things_.spawned(s.pawn) || reg.get<Health>(s.pawn).dead) {
            continue;
        }
        if (s.wetOnly) {
            combat_.strikePawn(s.pawn, n.damageType, damage * s.share, n.penetration, rng);
            if (!reg.valid(s.pawn) || reg.get<Health>(s.pawn).dead) {
                continue;
            }
        }
        if (stun_ && n.stun > 0) {
            stun_(s.pawn, std::max(1, static_cast<int>(std::lround(static_cast<float>(n.stun) * s.share))));
        }
    }
    if (machines_ && n.machineStun > 0 && (spares_ == nullptr || !spares_->buildings(c.caster))) {
        machines_(x, y, ground, c.level, radius, n.machineStun);
    }
}

// ---- Each step ------------------------------------------------------------------------------------------------------

void SpellSystem::step(Rng& rng) {
    const entt::registry& reg = things_.registry();
    std::vector<Entity> casters;
    casters.reserve(casts_.size());
    for (const SpellCast& c : casts_) {
        casters.push_back(c.caster);
    }
    things_.dropStill(casters);
    for (const Entity caster : casters) {
        const auto found = std::find_if(casts_.begin(), casts_.end(), [&](const SpellCast& c) { return c.caster == caster; });
        if (found == casts_.end()) {
            continue;
        }
        SpellCast& c = *found;
        const AbilityDef* a = abilities_.find(c.ability);
        const SpellNumbers* n = numbers(c.ability);
        if (a == nullptr || n == nullptr || !abilities_.knows(caster, c.ability) || !abilities_.composed(caster, a->breakBlow, c.health) || reg.any_of<Rider, Gliding>(caster)) {
            breakOff(caster);
            continue;
        }
        if (!armed(a->kind)) {
            combat_.needHands(caster);
        }
        ++c.since;
        ++c.step;
        if (!reg.all_of<PlayerControl>(caster)) {  // nobody turns them about: they look where they cast
            const float dx = c.aimX - (c.open ? 0.0f : reg.get<Position>(caster).x);
            const float dy = c.aimY - (c.open ? 0.0f : reg.get<Position>(caster).y);
            const float d = std::hypot(dx, dy);
            if (Posture* posture = things_.registry().try_get<Posture>(caster); posture != nullptr && d > 0.1f) {
                posture->facingX = dx / d;
                posture->facingY = dy / d;
            }
        }
        // How long it has been going for the same place.
        float gx = c.aimX;
        float gy = c.aimY;
        float gz = c.aimZ;
        if (c.lock != kNoEntity && !lockAt(c.lock, gx, gy, gz)) {
            c.lock = kNoEntity;
        }
        if (!c.open && std::hypot(gx - c.heldX, gy - c.heldY) <= kSpellSteady) {
            ++c.steady;
        } else {
            c.steady = 0;
        }
        if (c.steady == 0 || c.lock != kNoEntity) {
            c.heldX = gx;
            c.heldY = gy;
        }
        float x = 0.0f, y = 0.0f, z = 0.0f;
        hand(caster, 0.0f, 0.0f, false, x, y, z);
        const int level = reg.get<Position>(caster).level;
        if (c.phase == SpellPhase::Hands) {
            if (!armed(a->kind) && !combat_.handsFree(caster)) {
                continue;
            }
            c.phase = SpellPhase::Charge;
            c.step = 0;
            tell("charge", caster, c.ability, x, y, z, level, static_cast<float>(n->charge) * kSpellDt);
        }
        if (a->kind == AbilityKind::Thunderbolt) {
            // Two seconds from the word, however long the weapon took to put away.
            c.power = std::clamp(static_cast<float>(c.since) / static_cast<float>(n->charge), 0.0f, 1.0f);
            if (c.since >= n->charge) {
                const SpellCast done = c;
                drop(caster);
                abilities_.rest(caster, *a);
                strike(done, *a, *n, rng);
            }
            continue;
        }
        if (spellOpens(a->kind) || a->kind == AbilityKind::TimeStop || a->kind == AbilityKind::DimensionalDoor) {
            if (c.phase == SpellPhase::Charge) {
                c.power = std::clamp(static_cast<float>(c.step) / static_cast<float>(n->charge), 0.0f, 1.0f);
                if (a->kind == AbilityKind::TimeStop && c.step == n->charge / 2) {
                    tell("shout", caster, c.ability, x, y, z, level, 0.0f);  // as the arms fly open; heard in their own voice
                }
                if (c.step >= n->charge) {
                    PortalPair door;
                    if (std::string why; a->kind == AbilityKind::DimensionalDoor &&
                                         (portals_ == nullptr || !portals_->place(caster, a->range + kDoorSlack, n->radius[1], c.aimX, c.aimY, c.aimZ, true, door, why))) {
                        putOut(caster);  // something stands there by now, or they have no room in front of them: nothing is lost
                        continue;
                    }
                    c.phase = SpellPhase::Throw;
                    c.step = 0;
                    if (a->kind == AbilityKind::DimensionalDoor) {
                        portals_->open(door, n->life);  // which tells of it
                    } else if (a->kind == AbilityKind::DarkZone) {
                        openDark(c, *a, *n);
                    } else if (a->kind == AbilityKind::TimeStop) {
                        if (timeStop_) {
                            timeStop_(c, *n);  // which tells of it
                        }
                    } else if (a->kind == AbilityKind::Singularity) {
                        if (gravity_) {
                            gravity_(c, *n);  // GravitySystem tells of it
                        }
                    } else if (a->kind == AbilityKind::Meteor) {
                        if (meteor_) {
                            meteor_(c, *n);  // MeteorSystem tells of it
                        }
                    } else if (a->kind == AbilityKind::Blizzard) {
                        if (blizzard_) {
                            blizzard_(c, static_cast<uint32_t>(rng.next()));  // BlizzardSystem tells of it
                        }
                    } else if (twister_) {
                        twister_(c, *n);
                        tell("open", caster, c.ability, c.aimX, c.aimY, c.aimZ, c.level, n->stormCore);
                    }
                }
            } else if (c.step >= n->throwSteps) {
                drop(caster);
                abilities_.rest(caster, *a);
            }
            continue;
        }
        if (a->kind == AbilityKind::Roots) {
            if (c.phase == SpellPhase::Charge) {
                c.power = std::clamp(static_cast<float>(c.step) / static_cast<float>(n->charge), 0.0f, 1.0f);
                if (c.step >= n->charge) {
                    // Out of sight by now, or gone: whoever they aim at instead, else nothing is lost.
                    Entity whom = c.marks.empty() ? kNoEntity : chainTarget(caster, *a, c.aimX, c.aimY, c.aimZ, c.open, c.marks.front());
                    std::string why;
                    if (whom == kNoEntity || roots_ == nullptr || !roots_->canBind(whom, c.ability, why) || !roots_->bind(whom, caster, c.ability, rng.next())) {
                        putOut(caster);
                        continue;
                    }
                    c.phase = SpellPhase::Throw;
                    c.step = 0;
                }
            } else if (c.step >= n->throwSteps) {
                drop(caster);
                abilities_.rest(caster, *a);
            }
            continue;
        }
        if (a->kind == AbilityKind::ChainLightning || a->kind == AbilityKind::Levitation) {
            if (c.phase == SpellPhase::Charge) {
                c.power = std::clamp(static_cast<float>(c.step) / static_cast<float>(n->charge), 0.0f, 1.0f);
                if (c.step >= n->charge) {
                    c.phase = SpellPhase::Throw;
                    c.step = 0;
                    if (a->kind == AbilityKind::ChainLightning) {
                        const SpellCast done = c;
                        chain(done, *a, *n, rng);
                    } else if (levitate_ != nullptr) {
                        levitate_->rise(caster, c.ability);
                    }
                }
            } else if (c.step >= n->throwSteps) {
                const bool flies = levitate_ != nullptr && levitate_->of(caster) != nullptr && a->kind == AbilityKind::Levitation;
                drop(caster);
                if (!flies) {  // the wait for the next flight begins when this one is over (Levitate.h)
                    abilities_.rest(caster, *a);
                }
            }
            continue;
        }
        if (a->kind == AbilityKind::PsychicScream) {
            if (c.phase == SpellPhase::Charge) {
                c.power = std::clamp(static_cast<float>(c.step) / static_cast<float>(n->charge), 0.0f, 1.0f);
                float dx = 1.0f, dy = 0.0f, dz = 0.0f;
                if (c.step >= n->charge && dread_ != nullptr && brow(c, x, y, z, dx, dy, dz)) {
                    c.phase = SpellPhase::Throw;
                    c.step = 0;
                    dread_->scream(caster, c.ability, x, y, z, dx, dy, dz, level);
                }
            } else if (c.step >= n->throwSteps) {
                drop(caster);
                abilities_.rest(caster, *a);
            }
            continue;
        }
        if (a->kind == AbilityKind::Knell) {
            if (c.phase == SpellPhase::Charge) {
                c.power = std::clamp(static_cast<float>(c.step) / static_cast<float>(n->charge), 0.0f, 1.0f);
                if (c.step < n->charge) {
                    continue;
                }
                c.phase = SpellPhase::Throw;
                c.step = 0;
            }
            if (c.shot < n->shots && c.step >= c.shot * n->gap) {
                // Whom this one is for: marked, and still there to be hit; else where they look now.
                Entity whom = c.lock;
                if (!c.marks.empty()) {
                    whom = c.marks[std::min(static_cast<size_t>(c.shot), c.marks.size() - 1)];
                    const Health* health = reg.valid(whom) ? reg.try_get<Health>(whom) : nullptr;
                    if (!reg.valid(whom) || !things_.spawned(whom) || (health != nullptr && health->dead)) {
                        whom = kNoEntity;
                    }
                }
                const int thrust = 1 + c.shot % 2;
                const ThrowPath p = path(caster, *n, 1.0f, c.aimX, c.aimY, c.aimZ, c.open && whom == kNoEntity, whom, thrust);
                loose(c, *n, 1.0f, p, level, whom);
                if (!p.points.empty()) {
                    tell("pulse", caster, c.ability, p.points.front().x, p.points.front().y, p.points.front().z, level, static_cast<float>(c.shot));
                }
                ++c.shot;
            }
            if (c.shot >= n->shots && c.step >= (n->shots - 1) * n->gap + n->throwSteps) {
                drop(caster);
                abilities_.rest(caster, *a);
            }
            continue;
        }
        if (spellSurges(a->kind)) {
            float dx = 1.0f, dy = 0.0f, dz = 0.0f;
            if (c.phase == SpellPhase::Charge) {
                c.power = std::clamp(static_cast<float>(c.step) / static_cast<float>(n->charge), 0.0f, 1.0f);
                if (c.step >= n->charge && surge_ != nullptr && surgeFrom(c, *a, x, y, z, dx, dy, dz)) {
                    c.phase = SpellPhase::Throw;
                    c.step = 0;
                    if (a->kind == AbilityKind::Wave) {
                        if (wave_) {
                            wave_(c, x, y, dx, dy, level);  // WaveSystem tells of it
                        }
                        continue;
                    }
                    const uint64_t seed = (static_cast<uint64_t>(rng.next()) << 32) | rng.next();
                    c.blast = surge_->start(caster, c.ability, x, y, z, dx, dy, dz, level, seed);
                    tell("blast", caster, c.ability, x, y, z, level, n->reach);
                }
            } else if (c.step >= n->throwSteps) {
                drop(caster);
                abilities_.rest(caster, *a);
            } else if (a->kind == AbilityKind::DragonBreath && surgeFrom(c, *a, x, y, z, dx, dy, dz)) {
                surge_->moveMouth(c.blast, x, y, z);
            }
            continue;
        }
        if (a->kind == AbilityKind::FrostNova) {
            if (c.phase == SpellPhase::Charge) {
                c.power = std::clamp(static_cast<float>(c.step) / static_cast<float>(n->charge), 0.0f, 1.0f);
                if (c.step >= n->charge && nova_ != nullptr) {
                    c.phase = SpellPhase::Throw;
                    c.step = 0;
                }
            } else if (c.step >= n->throwSteps) {
                drop(caster);
                abilities_.rest(caster, *a);
            } else if (c.step == std::min(kNovaLands, n->throwSteps - 1)) {
                // The palms are down: now it runs.
                const Position& at = reg.get<Position>(caster);
                nova_->burst(caster, c.ability, at.x, at.y, at.level, static_cast<uint32_t>(rng.next()));  // which tells of it
            }
            continue;
        }
        if (a->kind == AbilityKind::ColdCone) {
            float dx = 1.0f, dy = 0.0f, dz = 0.0f;
            if (c.phase == SpellPhase::Charge) {
                c.power = std::clamp(static_cast<float>(c.step) / static_cast<float>(n->charge), 0.0f, 1.0f);
                if (c.step >= n->charge && frost_ != nullptr && bothHands(c, x, y, z, dx, dy, dz)) {
                    c.phase = SpellPhase::Throw;
                    c.step = 0;
                    const uint64_t seed = (static_cast<uint64_t>(rng.next()) << 32) | rng.next();
                    c.blast = frost_->blast(caster, c.ability, cold::Vec{x, y, z}, cold::Vec{dx, dy, dz}, level, seed);
                    tell("blast", caster, c.ability, x, y, z, level, n->reach);
                }
            } else if (c.step >= n->throwSteps) {
                drop(caster);
                abilities_.rest(caster, *a);
            } else if (bothHands(c, x, y, z, dx, dy, dz)) {
                frost_->moveMouth(c.blast, cold::Vec{x, y, z});
            }
            continue;
        }
        if (c.phase == SpellPhase::Charge) {
            c.power = std::clamp(static_cast<float>(c.step) / static_cast<float>(n->charge), 0.0f, 1.0f);
            if (c.power >= 1.0f) {
                c.phase = SpellPhase::Hold;
                c.step = 0;
                tell("full", caster, c.ability, x, y, z, level, static_cast<float>(n->hold) * kSpellDt);
            }
        }
        if ((c.phase == SpellPhase::Charge && c.go && c.power >= n->least) || (c.phase == SpellPhase::Hold && (c.go || c.step >= n->hold))) {
            c.phase = SpellPhase::Throw;
            c.step = 0;
            tell("throw", caster, c.ability, x, y, z, level, c.power);
            continue;
        }
        if (c.phase == SpellPhase::Throw && c.step >= n->throwSteps) {
            const SpellCast done = c;
            const ThrowPath p = path(caster, *n, done.power, done.aimX, done.aimY, done.aimZ, done.open, done.lock);
            drop(caster);
            abilities_.rest(caster, *a);
            if (p.points.empty()) {
                continue;
            }
            loose(done, *n, done.power, p, level);
            tell("away", caster, done.ability, p.points.front().x, p.points.front().y, p.points.front().z, level, p.speed);
        }
    }
    for (size_t i = 0; i < balls_.size();) {
        SpellBall b = balls_[i];
        if (things_.still(b.caster)) {
            ++i;
            continue;
        }
        const SpellNumbers* n = numbers(b.ability);
        ++b.age;
        bend(b);
        const float x0 = b.x, y0 = b.y, z0 = b.z;
        Entity struck = kNoEntity;
        bool pawn = false;
        float normal[3] = {0.0f, 0.0f, 1.0f};
        TraceHit met;
        if (n != nullptr && n->kg > 0.0f && flung_ != nullptr) {
            // Loose things it passes over are knocked along.
            FlungSystem::Blow brush;
            brush.by = b.caster;
            brush.kg = n->kg;
            brush.vx = b.vx;
            brush.vy = b.vy;
            brush.vz = b.vz;
            flung_->shoveLoose(b.x, b.y, b.z, b.level, ballOf(*n, b.power), brush);
        }
        bool stops = n == nullptr || fly(b, *n, struck, pawn, normal, &met) || b.age > kSpellFlightMost;
        const bool spent = !stops && n->straight && static_cast<float>(b.age) * n->speed * kSpellDt >= n->range;
        const bool off = b.x < 0.0f || b.y < 0.0f || b.x >= static_cast<float>(map_.width()) || b.y >= static_cast<float>(map_.height());
        float t = 1.0f;
        bool field = false;
        if (n != nullptr && !off && domes_ && domes_(x0, y0, z0, b.x, b.y, b.z, b.caster, damageOf(*n, b.power), n->straight, t)) {
            field = true;
            b.x = x0 + (b.x - x0) * t;
            b.y = y0 + (b.y - y0) * t;
            b.z = z0 + (b.z - z0) * t;
            stops = true;
        }
        if (off) {
            balls_.erase(balls_.begin() + static_cast<std::ptrdiff_t>(i));  // out over the edge of the map
            continue;
        }
        if (stops) {
            balls_.erase(balls_.begin() + static_cast<std::ptrdiff_t>(i));
            const AbilityDef* a = abilities_.find(b.ability);
            if (field && a != nullptr && n->straight) {
                tell(a->kind == AbilityKind::Knell ? "knock" : a->kind == AbilityKind::Shadowbolt ? "gloom" : "shatter", b.caster, b.ability, b.x, b.y, b.z, b.level, 0.0f);  // all of it went into the field
            } else if (a != nullptr && n != nullptr && a->kind == AbilityKind::Knell) {
                knock(b, *n, met, rng);
            } else if (a != nullptr && n != nullptr && a->kind == AbilityKind::Frostbolt) {
                shatter(b, *a, *n, met, rng);
            } else if (a != nullptr && n != nullptr && a->kind == AbilityKind::Shadowbolt) {
                gloom(b, *n, met, rng);
            } else {
                burst(b, rng);
            }
            continue;
        }
        if (spent) {
            balls_.erase(balls_.begin() + static_cast<std::ptrdiff_t>(i));
            tell("spent", b.caster, b.ability, b.x, b.y, b.z, b.level, b.power);
            continue;
        }
        balls_[i] = b;
        ++i;
    }
    if (things_.stopped()) {
        return;  // the dark, and what is left to see of a blink or a lightning, wait
    }
    stepDark(rng);
    for (BlinkSeen& seen : blinks_) {
        ++seen.age;
    }
    blinks_.erase(std::remove_if(blinks_.begin(), blinks_.end(), [](const BlinkSeen& seen) { return seen.age > 45; }), blinks_.end());
    for (ChainSeen& seen : chains_) {
        ++seen.age;
    }
    chains_.erase(std::remove_if(chains_.begin(), chains_.end(), [](const ChainSeen& seen) { return seen.age > 60; }), chains_.end());
}

void SpellSystem::warn(std::vector<GrenadeDanger>& out) const {
    const entt::registry& reg = things_.registry();
    for (const SpellCast& c : casts_) {
        const AbilityDef* a = abilities_.find(c.ability);
        const SpellNumbers* n = numbers(c.ability);
        if (a == nullptr || n == nullptr || !reg.valid(c.caster) || !reg.all_of<Position, Posture>(c.caster)) {
            continue;
        }
        GrenadeDanger d;
        d.thrower = c.caster;
        d.charged = true;
        hand(c.caster, 0.0f, 0.0f, false, d.seeX, d.seeY, d.seeZ);
        if (a->kind == AbilityKind::Thunderbolt) {
            // The hair stands up and the air crackles there: no need to have seen who does it. Whoever sees the raised hand
            // has a moment more.
            d.x = c.aimX;
            d.y = c.aimY;
            d.z = c.aimZ;
            d.level = c.level;
            d.radius = radiusOf(*n, 1.0f);
            d.stepsToBlast = n->charge - c.since;
            d.age = n->showsBefore - d.stepsToBlast;
            d.charged = true;
            if (d.age > 0) {
                out.push_back(d);
            }
            d.mustSee = true;
            d.age += n->showsBefore / 2;
            if (d.age > 0) {
                out.push_back(d);
            }
            continue;
        }
        if (spellSurges(a->kind)) {
            // A breath drawn deep, arms over the head: whoever sees it gets out of the way it will go.
            float dx = 1.0f, dy = 0.0f, dz = 0.0f;
            if (c.phase != SpellPhase::Charge || !surgeFrom(c, *a, d.x, d.y, d.z, dx, dy, dz)) {
                continue;
            }
            d.level = reg.get<Position>(c.caster).level;
            d.stepsToBlast = std::max(1, n->charge - c.step);
            d.age = c.step;
            d.mustSee = true;
            if (a->kind == AbilityKind::BlastWave) {
                d.radius = n->reach;
                out.push_back(d);
                continue;
            }
            d.rushes = true;
            const bool wave = a->kind == AbilityKind::Wave;
            const float reach = std::min(n->reach, wave ? 16.0f : 12.0f);  // farther off a shockwave only shoves
            d.radius = wave ? 0.5f * n->wide : reach * 0.3f;
            const float mx = d.x, my = d.y;
            for (const float share : {0.3f, 0.75f}) {
                d.x = mx + dx * reach * share;
                d.y = my + dy * reach * share;
                out.push_back(d);
            }
            continue;
        }
        if (a->kind == AbilityKind::FrostNova) {
            // Both fists up, frost running in to their feet: whoever sees it gets out of the circle.
            const Position& at = reg.get<Position>(c.caster);
            d.x = at.x;
            d.y = at.y;
            d.z = map_.heightAt(at.x, at.y, Map::footLevel(at.level));
            d.level = at.level;
            d.radius = radiusOf(*n, 1.0f);
            d.stepsToBlast = std::max(1, n->charge - c.step);
            d.age = c.step;
            d.mustSee = true;
            if (c.phase == SpellPhase::Charge) {
                out.push_back(d);
            }
            continue;
        }
        if (a->kind == AbilityKind::ColdCone) {
            // Two circles down the way it will go: whoever has it before them has the length of a breath.
            float dx = 1.0f, dy = 0.0f, dz = 0.0f;
            if (c.phase != SpellPhase::Charge || !bothHands(c, d.x, d.y, d.z, dx, dy, dz)) {
                continue;
            }
            d.level = reg.get<Position>(c.caster).level;
            d.stepsToBlast = std::max(1, n->charge - c.step);
            d.age = c.step;
            d.mustSee = true;
            d.radius = n->reach * 0.27f;
            const float mx = d.x, my = d.y;
            for (const float share : {0.27f, 0.75f}) {
                d.x = mx + dx * n->reach * share;
                d.y = my + dy * n->reach * share;
                out.push_back(d);
            }
            continue;
        }
        if (spellOpens(a->kind)) {
            if (a->kind == AbilityKind::Meteor) {
                continue;  // it is seen once it is on its way (MeteorSystem::warn)
            }
            // The light goes out of the spot before it opens.
            d.x = c.aimX;
            d.y = c.aimY;
            d.z = c.aimZ;
            d.level = c.level;
            d.radius = radiusOf(*n, 1.0f);
            d.stepsToBlast = std::max(1, n->charge - c.step);
            d.age = c.phase == SpellPhase::Charge ? c.step : 0;
            d.mustSee = true;
            if (c.phase == SpellPhase::Charge) {
                out.push_back(d);
            }
            continue;
        }
        if (a->kind == AbilityKind::Knell || a->kind == AbilityKind::ChainLightning || a->kind == AbilityKind::Levitation || a->kind == AbilityKind::TimeStop || a->kind == AbilityKind::Roots || a->kind == AbilityKind::DimensionalDoor || a->kind == AbilityKind::PsychicScream || c.phase == SpellPhase::Hands || c.power < n->showsAt) {
            continue;
        }
        const ThrowPath p = path(c.caster, *n, c.power, c.aimX, c.aimY, c.aimZ, c.open, c.lock);
        if (!p.lands) {
            continue;
        }
        d.x = p.x;
        d.y = p.y;
        d.z = p.z;
        d.level = reg.get<Position>(c.caster).level;
        if (map_.hasSkyLevel()) {
            d.level = map_.levelNear(p.x, p.y, p.z, d.level);
        }
        d.radius = radiusOf(*n, c.power);
        d.stepsToBlast = std::max(1, static_cast<int>(p.points.size()) + n->throwSteps);
        const int shown = c.phase == SpellPhase::Charge ? static_cast<int>((c.power - n->showsAt) * static_cast<float>(n->charge)) : n->charge;
        d.age = std::min(shown, c.steady);
        d.mustSee = true;
        out.push_back(d);
    }
    for (const SpellBall& ball : balls_) {
        const SpellNumbers* n = numbers(ball.ability);
        if (n == nullptr) {
            continue;
        }
        SpellBall b = ball;
        int left = 0;
        Entity struck = kNoEntity;
        bool pawn = false;
        float normal[3] = {0.0f, 0.0f, 1.0f};
        while (left < kSpellFlightMost && !fly(b, *n, struck, pawn, normal)) {
            ++left;
        }
        GrenadeDanger d;
        d.x = b.x;
        d.y = b.y;
        d.z = b.z;
        d.level = b.level;
        d.radius = radiusOf(*n, b.power);
        d.stepsToBlast = left + 1;
        d.age = ball.age + n->throwSteps;  // the arm goes first
        d.charged = true;
        d.mustSee = true;
        d.seeX = ball.x;
        d.seeY = ball.y;
        d.seeZ = ball.z;
        out.push_back(d);
    }
    for (const DarkZone& zone : zones_) {
        // Nobody stays in it who can feel it.
        GrenadeDanger d;
        d.thrower = zone.caster;
        d.charged = true;
        d.x = zone.x;
        d.y = zone.y;
        d.z = zone.z + 0.5f;
        d.level = zone.level;
        d.radius = zone.radiusNow();
        d.stepsToBlast = 20;
        d.age = zone.age;
        out.push_back(d);
    }
}

void SpellSystem::forget(Entity pawn) {
    drop(pawn);
    for (SpellBall& b : balls_) {
        if (b.caster == pawn) {
            b.caster = kNoEntity;
        }
        if (b.lock == pawn) {
            b.lock = kNoEntity;
        }
    }
    for (DarkZone& zone : zones_) {
        if (zone.caster == pawn) {
            zone.caster = kNoEntity;
        }
    }
    for (SpellCast& c : casts_) {
        std::replace(c.marks.begin(), c.marks.end(), pawn, kNoEntity);
    }
}

void SpellSystem::hashState(StateHasher& h) const {
    if (casts_.empty() && balls_.empty() && zones_.empty()) {
        return;
    }
    h.add(nextBall_);
    for (const SpellCast& c : casts_) {
        h.add(static_cast<uint64_t>(entt::to_integral(c.caster)));
        h.add(static_cast<uint64_t>(entt::to_integral(c.lock)));
        h.add(c.ability.data(), c.ability.size());
        h.add(static_cast<int>(c.phase));
        h.add(c.step);
        h.add(c.since);
        h.add(c.go);
        h.add(c.open);
        h.add(c.level);
        h.add(c.steady);
        h.add(c.blast);
        h.add(c.shot);
        for (const Entity whom : c.marks) {
            h.add(static_cast<uint64_t>(entt::to_integral(whom)));
        }
        for (const float v : {c.power, c.aimX, c.aimY, c.aimZ, c.heldX, c.heldY, c.health}) {
            h.add(v);
        }
    }
    for (const SpellBall& b : balls_) {
        h.add(b.id);
        h.add(static_cast<uint64_t>(entt::to_integral(b.caster)));
        h.add(static_cast<uint64_t>(entt::to_integral(b.lock)));
        h.add(b.ability.data(), b.ability.size());
        h.add(b.level);
        h.add(b.age);
        for (const float v : {b.power, b.x, b.y, b.z, b.vx, b.vy, b.vz}) {
            h.add(v);
        }
    }
    for (const DarkZone& zone : zones_) {
        h.add(zone.id);
        h.add(static_cast<uint64_t>(entt::to_integral(zone.caster)));
        h.add(zone.side);
        h.add(zone.level);
        h.add(zone.age);
        h.add(reinterpret_cast<const char*>(zone.cells.data()), zone.cells.size());
        for (const float v : {zone.x, zone.y, zone.z, zone.radius}) {
            h.add(v);
        }
    }
}

void SpellSystem::restore(const Saved& saved) {
    casts_.clear();
    balls_.clear();
    const entt::registry& reg = things_.registry();
    for (const SpellCast& c : saved.casts) {
        if (reg.valid(c.caster) && numbers(c.ability) != nullptr) {
            casts_.push_back(c);
        }
    }
    for (const SpellBall& b : saved.balls) {
        if (numbers(b.ability) != nullptr) {
            balls_.push_back(b);
        }
    }
    zones_.clear();
    blinks_.clear();
    chains_.clear();
    for (const DarkZone& zone : saved.zones) {
        if (numbers(zone.ability) != nullptr) {
            zones_.push_back(zone);
        }
    }
    showDark();
    nextBall_ = std::max(1u, saved.nextBall);
}

}  // namespace colony
