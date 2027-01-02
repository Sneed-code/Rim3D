// The meteor spell: docs/design/abilities.md "Meteor".
#include "ColonySim/Meteors.h"

#include "ColonySim/Spares.h"

#include "ColonySim/Clock.h"
#include "ColonySim/Combat.h"
#include "ColonySim/Events.h"
#include "ColonySim/Explosives.h"
#include "ColonySim/Fire.h"
#include "ColonySim/Floors.h"
#include "ColonySim/Flung.h"
#include "ColonySim/Hash.h"
#include "ColonySim/Health.h"
#include "ColonySim/Holes.h"
#include "ColonySim/Map.h"
#include "ColonySim/Plants.h"
#include "ColonySim/Random.h"
#include "ColonySim/Riding.h"
#include "ColonySim/RoofCollapse.h"
#include "ColonySim/Rooms.h"
#include "ColonySim/Thrown.h"

#include <algorithm>
#include <cmath>
#include <string>
#include <utility>

namespace colony {

namespace {

constexpr float kMeteorPi = 3.14159265f;
constexpr float kMeteorStride = 0.25f;  // metres it is followed by where there is something to hit
constexpr float kMeteorRockTop = 3.0f;  // a mountain cell stands at least this high over its foot
constexpr int kMeteorChunksMost = 60;
constexpr size_t kMeteorScars = 48;   // the ground of so many is remembered as broken, the oldest is forgotten first
constexpr int kMeteorAfter = 240;       // steps it is kept once it has burst, for the lumps in the air

CellPos meteorCell(float x, float y, int level) { return CellPos{static_cast<int>(std::floor(x)), static_cast<int>(std::floor(y)), level}; }

// Every cell whose middle is within r of (x, y).
template <typename Fn>
void meteorCells(float x, float y, float r, int level, Fn&& each) {
    const int reach = static_cast<int>(std::ceil(r));
    const CellPos middle = meteorCell(x, y, level);
    for (int dy = -reach; dy <= reach; ++dy) {
        for (int dx = -reach; dx <= reach; ++dx) {
            const CellPos c{middle.x + dx, middle.y + dy, level};
            const float d = std::hypot(static_cast<float>(c.x) + 0.5f - x, static_cast<float>(c.y) + 0.5f - y);
            if (d <= r) {
                each(c, d);
            }
        }
    }
}

}  // namespace

MeteorSystem::MeteorSystem(Things& things, Map& map, CombatSystem& combat, HealthSystem& health, FlungSystem& flung, ThrowSystem& thrown, Fire& fire,
                           Floors& floors, Rooms& rooms, RoofCollapse& roofs, Plants& plants, const DefDatabase& defs, const GameTime& time)
    : things_(things), map_(map), combat_(combat), health_(health), flung_(flung), thrown_(thrown), fire_(fire), floors_(floors), rooms_(rooms),
      roofs_(roofs), plants_(plants), defs_(defs), time_(time), blunt_(health.damageTypeId("Blunt")) {
    readNumbers(defs);
}

void MeteorSystem::readNumbers(const TunedDefs& defs) {
    rules_ = {};
    const Def* def = defs.find("Rules", "MeteorRules");
    if (def == nullptr) {
        return;
    }
    const auto num = [&](const char* name, float& value) { value = std::max(0.0f, static_cast<float>(def->number(name, static_cast<double>(value)))); };
    const auto whole = [&](const char* name, int& value) { value = std::max(0, static_cast<int>(def->number(name, value))); };
    num("size", rules_.size);
    num("slope", rules_.slope);
    num("across", rules_.across);
    num("hole", rules_.hole);
    num("loses", rules_.loses);
    whole("punchChunks", rules_.punchChunks);
    num("punchReach", rules_.punchReach);
    num("punchHurt", rules_.punchHurt);
    num("crush", rules_.crush);
    num("crater", rules_.crater);
    num("craterDepth", rules_.craterDepth);
    num("coreHits", rules_.coreHits);
    num("push", rules_.push);
    num("ignite", rules_.ignite);
    num("igniteChance", rules_.igniteChance);
    whole("chunks", rules_.chunks);
    num("chunkHurt", rules_.chunkHurt);
    num("chunkFire", rules_.chunkFire);
    num("warnFrom", rules_.warnFrom);
    num("roarFrom", rules_.roarFrom);
    whole("most", rules_.most);
    rules_.size = std::clamp(rules_.size, 0.3f, 4.0f);
    rules_.slope = std::clamp(rules_.slope, 30.0f, 90.0f);
    rules_.crater = std::clamp(rules_.crater, 1.0f, 12.0f);
    rules_.loses = std::min(rules_.loses, 0.9f);
}

float MeteorSystem::chance(const MeteorFall& m, uint64_t salt) const {
    return static_cast<float>(splitMix64(m.seed ^ (salt * 0x9E3779B97F4A7C15ULL)) & 0xFFFFu) / 65535.0f;
}

void MeteorSystem::tell(const char* what, const MeteorFall& m, const Spot& at, float amount) const {
    if (events_ == nullptr) {
        return;
    }
    Event e;
    e.type = EventType::Spell;
    e.thing = m.caster;
    e.def = defs_.idOf("Abilities", "Meteor");
    e.x = at.x;
    e.y = at.y;
    e.z = at.z;
    e.cell = meteorCell(at.x, at.y, at.level);
    e.amount = amount;
    e.message = what;
    events_->push_back(std::move(e));
}

// ---- Where it comes from --------------------------------------------------------------------------------------------

bool MeteorSystem::canCall(float x, float y, int& level, float& z, std::string& why) const {
    const CellPos ground = meteorCell(x, y, 0);
    if (!std::isfinite(x + y + z) || !map_.inBounds(ground)) {
        why = "nothing there";
        return false;
    }
    if (level == Map::kDeepLevel) {
        why = "there is no sky down here";
        return false;
    }
    // Floors don't hold it: it is meant for the ground under them. A floating rock is ground of its own.
    level = map_.hasSkyLevel() && map_.levelNear(x, y, z, level) == Map::kSkyLevel ? Map::kSkyLevel : 0;
    if (level == 0 && (map_.roof(ground) == Roof::Thick || map_.terrain(ground) == Terrain::Rock)) {
        why = "a mountain is in the way";
        return false;
    }
    if (static_cast<int>(falls_.size()) >= rules_.most) {
        why = "the sky has no more to give just now";
        return false;
    }
    z = map_.heightAt(x, y, level);
    return true;
}

bool MeteorSystem::rockAt(float x, float y, float z) const {
    const CellPos c = meteorCell(x, y, 0);
    if (!map_.inBounds(c) || (map_.terrain(c) != Terrain::Rock && map_.roof(c) != Roof::Thick)) {
        return false;
    }
    return z < map_.heightAt(x, y, 0) + kMeteorRockTop;
}

// Whether nothing but what people built is on the last stretch.
bool MeteorSystem::clearWay(float x, float y, float z, float dx, float dy, float dz) const {
    for (float back = 0.5f; back < 60.0f; back += 0.5f) {
        const float px = x - dx * back, py = y - dy * back, pz = z - dz * back;
        if (!map_.inBounds(meteorCell(px, py, 0))) {
            break;
        }
        if (rockAt(px, py, pz) || (back > 2.0f && pz < map_.landHeight(px, py))) {
            return false;
        }
    }
    return true;
}

uint32_t MeteorSystem::call(Entity caster, float x, float y, int level, float lookX, float lookY, float seconds, float radius, float damage, const std::string& damageType,
                            uint32_t seed) {
    std::string why;
    MeteorFall m;
    m.level = level;
    m.z = level == Map::kSkyLevel ? map_.heightAt(x, y, level) : 0.0f;
    if (!canCall(x, y, m.level, m.z, why)) {
        return 0;
    }
    m.id = next_++;
    m.caster = caster;
    m.x = x;
    m.y = y;
    m.size = rules_.size;
    m.speed = meteor::terminal(rules_.size);
    m.fall = std::max(30, static_cast<int>(std::lround(seconds * meteor::kStepsASecond)));
    m.seed = seed;
    // Out of the sky beyond the spot and to one side: across the view of whoever calls it. Steeper when a mountain is in the way.
    const float look = std::hypot(lookX, lookY) > 0.01f ? std::atan2(lookY, lookX) : 2.0f * kMeteorPi * chance(m, 1);
    const float side = (chance(m, 2) < 0.5f ? -1.0f : 1.0f) * (0.8f + 0.4f * chance(m, 3)) * rules_.across;
    bool found = false;
    for (const float steeper : {0.0f, 12.0f, 24.0f}) {
        const float slope = std::min(89.0f, rules_.slope + steeper) * kMeteorPi / 180.0f;
        for (const float turn : {side, -side, side * 2.2f, -side * 2.2f, 180.0f}) {
            const float way = look + kMeteorPi + turn * kMeteorPi / 180.0f;
            m.dirX = std::cos(way) * std::cos(slope);
            m.dirY = std::sin(way) * std::cos(slope);
            m.dirZ = -std::sin(slope);
            found = clearWay(x, y, m.z, m.dirX, m.dirY, m.dirZ);
            if (found) {
                break;
            }
        }
        if (found) {
            break;
        }
    }
    if (!found) {
        m.dirX = m.dirY = 0.0f;
        m.dirZ = -1.0f;
    }
    falls_.push_back(m);
    blows_.push_back(Blow{radius, damage, damageType});
    tell("called", m, Spot{m.x, m.y, m.z, m.level}, seconds);
    return m.id;
}

// ---- Down -----------------------------------------------------------------------------------------------------------

namespace {

// It struck a wall, or the floor it lay on is gone: on down to what is under it.
void meteorSettle(const Map& map, const MeteorFall& m, MeteorChunk& c) {
    float x = 0.0f, y = 0.0f, z = 0.0f;
    meteor::chunkAt(c, static_cast<float>(c.land), x, y, z);
    int level = c.level;
    while (level > 0 && level < Map::kLevels && !map.upperFloor(meteorCell(x, y, level))) {
        --level;
    }
    const float drop = z - map.heightAt(x, y, level) - 0.5f * c.size;
    if (drop < 0.3f) {
        return;
    }
    c.x = x;
    c.y = y;
    c.z = z;
    c.vx = c.vy = c.vz = 0.0f;
    c.level = level;
    c.born = m.age;
    c.land = m.age + std::max(1, static_cast<int>(std::lround(std::sqrt(2.0f * drop / meteor::kGravity) * meteor::kStepsASecond)));
    c.down = false;
}

}  // namespace

int MeteorSystem::storeyAt(float x, float y, float z) const {
    const float up = z - map_.heightAt(x, y, 0);
    return std::clamp(static_cast<int>(std::floor(up / Map::kLevelHeightM + 0.01f)), 0, Map::kLevels - 1);
}

void MeteorSystem::step(Rng& rng) {
    if (falls_.empty()) {
        return;
    }
    for (size_t i = 0; i < falls_.size(); ++i) {
        MeteorFall m = falls_[i];
        ++m.age;
        if (m.struck < 0) {
            fly(m, blows_[i], rng);
        }
        for (MeteorChunk& c : m.chunks) {
            if (!c.down && m.age >= c.land) {
                c.down = true;
                land(m, c, rng);
            } else if (c.down) {
                meteorSettle(map_, m, c);
            }
        }
        falls_[i] = std::move(m);
    }
    for (size_t i = falls_.size(); i-- > 0;) {
        if (falls_[i].struck >= 0 && falls_[i].age > falls_[i].struck + kMeteorAfter) {
            falls_.erase(falls_.begin() + static_cast<std::ptrdiff_t>(i));
            blows_.erase(blows_.begin() + static_cast<std::ptrdiff_t>(i));
        }
    }
}

void MeteorSystem::fly(MeteorFall& m, const Blow& blow, Rng& rng) {
    float x0 = 0.0f, y0 = 0.0f, z0 = 0.0f, x1 = 0.0f, y1 = 0.0f, z1 = 0.0f;
    meteor::at(m, static_cast<float>(m.age - 1), x0, y0, z0);
    meteor::at(m, static_cast<float>(m.age), x1, y1, z1);
    // Nothing stands this high.
    if (z1 > m.z + 120.0f) {
        return;
    }
    float t = 1.0f;
    const bool held = domes_ && domes_(x0, y0, z0, x1, y1, z1, m.caster, blow.damage, t);
    const float whole = std::hypot(std::hypot(x1 - x0, y1 - y0), z1 - z0);
    const float go = held ? whole * t : whole + (m.age >= m.fall ? 40.0f : 0.0f);  // a hollow since it was called: on to the bottom of it
    Spot was{x0, y0, z0, 0};
    float smashed = -10.0f;
    const bool city = combat_.cityHits().ray && !sparesBuilt(m);
    for (float gone = 0.0f; gone < go;) {
        gone = std::min(go, gone + kMeteorStride);
        Spot now{x0 + m.dirX * gone, y0 + m.dirY * gone, z0 + m.dirZ * gone, 0};
        if (!map_.inBounds(meteorCell(now.x, now.y, 0))) {
            was = now;
            continue;
        }
        if (map_.hasSkyLevel() && map_.inBounds(meteorCell(now.x, now.y, Map::kSkyLevel)) && map_.levelNear(now.x, now.y, now.z, 0) == Map::kSkyLevel) {
            const float top = map_.heightAt(now.x, now.y, Map::kSkyLevel);
            if (was.z > top && now.z <= top) {
                now.z = top;
                now.level = Map::kSkyLevel;
                strike(m, blow, now, true, rng);
                return;
            }
        }
        if (rockAt(now.x, now.y, now.z) || now.z <= map_.landHeight(now.x, now.y)) {
            now.z = std::max(now.z, map_.landHeight(now.x, now.y));
            strike(m, blow, now, true, rng);
            return;
        }
        // Through a house of the big city, however tall (docs/design/city-breaking.md).
        if (float on = 0.0f; city && combat_.cityHits().ray(was.x, was.y, was.z, now.x, now.y, now.z, on)) {
            combat_.cityHits().hit(was.x + (now.x - was.x) * on, was.y + (now.y - was.y) * on, was.z + (now.z - was.z) * on, m.dirX, m.dirY, m.dirZ, rules_.coreHits);
        }
        const float ground = map_.heightAt(now.x, now.y, 0);
        for (int level = Map::kLevels - 1; level >= 0; --level) {
            const float foot = ground + Map::kLevelHeightM * static_cast<float>(level);
            const CellPos c = meteorCell(now.x, now.y, level);
            const float roof = foot + Map::kLevelHeightM;
            if (was.z > roof && now.z <= roof && map_.roof(c) == Roof::Thin && !(level + 1 < Map::kLevels && map_.upperFloor(CellPos{c.x, c.y, level + 1}))) {
                punch(m, Spot{now.x, now.y, roof, level}, false, rng);
            }
            if (level > 0 && was.z > foot && now.z <= foot && map_.upperFloor(c)) {
                punch(m, Spot{now.x, now.y, foot, level}, true, rng);
            }
        }
        if (gone - smashed >= 0.5f && now.z < ground + Map::kLevelHeightM * static_cast<float>(Map::kLevels)) {
            smashed = gone;
            now.level = storeyAt(now.x, now.y, now.z);
            smash(m, now, rng);
        }
        was = now;
    }
    if (held) {
        was.level = storeyAt(was.x, was.y, was.z);
        strike(m, blow, was, false, rng);
    } else if (m.age >= m.fall + 30) {
        strike(m, blow, was, false, rng);  // out over the edge of everything
    }
}

// "Friends and buildings" (Spares.h): whom and what a player's rock leaves alone.
bool MeteorSystem::spared(const MeteorFall& m, Entity thing) const { return spares_ != nullptr && (*spares_)(m.caster, thing); }

bool MeteorSystem::sparesBuilt(const MeteorFall& m) const { return spares_ != nullptr && spares_->buildings(m.caster); }

void MeteorSystem::burn(const MeteorFall& m, float x, float y, int level, float radius, float often) {
    fire_.igniteRadius(x, y, level, radius, often, time_.steps, [&](CellPos c) { return spares_ != nullptr && spares_->ground(m.caster, c); },
                       [&](Entity e) { return spared(m, e); });
}

void MeteorSystem::smash(MeteorFall& m, const Spot& at, Rng& rng) {
    entt::registry& reg = things_.registry();
    const float r = meteor::sizeNow(m) + 0.45f;
    std::vector<Entity> hit;
    meteorCells(at.x, at.y, r, at.level, [&](CellPos c, float) {
        if (map_.inBounds(c) && !sparesBuilt(m)) {
            if (const Entity e = map_.buildingAt(c); e != kNoEntity && reg.valid(e) && reg.all_of<HitPoints>(e)) {
                const float top = map_.heightAt(at.x, at.y, at.level) + 0.1f * static_cast<float>(map_.obstacleDm(c));
                if (map_.obstacleDm(c) == kObstacleTallDm || at.z - r < top) {
                    hit.push_back(e);
                }
            }
        }
    });
    std::sort(hit.begin(), hit.end());
    hit.erase(std::unique(hit.begin(), hit.end()), hit.end());
    for (const Entity e : hit) {
        if (things_.exists(e)) {
            const HitPoints hp = reg.get<HitPoints>(e);
            Holes::note(reg, e, at.x, at.y, at.z, hp.current, hp.current, HoleKind::Blast);
            combat_.damageBuilding(e, static_cast<int>(rules_.coreHits));
        }
    }
    const float foot = map_.heightAt(at.x, at.y, at.level);
    if (at.z - r > foot + 1.9f || !blunt_.valid()) {
        return;
    }
    std::vector<Entity> under;
    for (const auto [e, pos, posture] : reg.view<const Position, const Posture>().each()) {
        (void)posture;
        if (pos.level == at.level && std::hypot(pos.x - at.x, pos.y - at.y) < r && things_.spawned(e) && reg.all_of<Health>(e) && !spared(m, e)) {
            under.push_back(e);
        }
    }
    std::sort(under.begin(), under.end());
    for (const Entity e : under) {
        if (reg.valid(e) && things_.spawned(e)) {
            if (things_.exists(m.caster)) {
                combat_.noteHurt(e, m.caster);
            }
            combat_.strikePawn(e, blunt_, rules_.crush, 1.0f, rng);
        }
    }
}

// Through a roof or a floor. `at.level`: the storey whose roof it was, or whose floor.
void MeteorSystem::punch(MeteorFall& m, const Spot& at, bool floor, Rng& rng) {
    if (sparesBuilt(m)) {
        return;  // it goes by without a hole
    }
    std::vector<CellPos> gone;
    const float r = rules_.hole * std::cbrt(std::clamp(m.whole, 0.1f, 1.0f));
    meteorCells(at.x, at.y, r + 0.6f, at.level, [&](CellPos c, float d) {
        // A torn rim, not a circle.
        const uint64_t salt = (static_cast<uint64_t>(static_cast<uint32_t>(c.x)) << 24) ^ static_cast<uint64_t>(static_cast<uint32_t>(c.y)) ^ 0x52000000ULL;
        if (map_.inBounds(c) && d <= r - 0.5f + 1.1f * chance(m, salt) && (floor ? map_.upperFloor(c) : map_.roof(c) == Roof::Thin)) {
            gone.push_back(c);
        }
    });
    if (floor) {
        roofs_.breakFloors(gone, rng);
    } else {
        rooms_.blowOff(gone);
        for (const CellPos& c : gone) {
            if (events_ == nullptr) {
                break;
            }
            Event e;
            e.type = EventType::RoofCollapsed;
            e.cell = c;
            e.message = "blown";
            e.x = static_cast<float>(c.x) + 0.5f;
            e.y = static_cast<float>(c.y) + 0.5f;
            e.z = map_.heightAt(e.x, e.y, c.level) + Map::kLevelHeightM;
            e.amount = 12.0f;
            events_->push_back(std::move(e));
        }
    }
    const float was = m.whole;
    m.whole *= 1.0f - rules_.loses;
    const int under = floor ? at.level - 1 : at.level;
    tell("punch", m, at, m.whole);
    // Lumps of it and of what it broke rain into the room, and what they touch burns.
    const float half = m.size * std::cbrt(std::max(0.01f, was - m.whole) / std::max(1.0f, static_cast<float>(rules_.punchChunks)));
    for (int i = 0; i < rules_.punchChunks; ++i) {
        throwOff(m, Spot{at.x, at.y, at.z - 0.4f, under}, 5.0f, -0.4f, half, 100ULL + m.chunks.size());
    }
    burn(m, at.x, at.y, under, r + 0.8f, 0.5f);
    hurl(m, Spot{at.x, at.y, map_.heightAt(at.x, at.y, under), under}, rules_.punchReach, 0.45f * rules_.push, rules_.punchHurt, rng);
}

// ---- The end of it --------------------------------------------------------------------------------------------------

// Whoever stands near is thrown away from it, less the farther off; walls keep it off them.
void MeteorSystem::hurl(const MeteorFall& m, const Spot& at, float reach, float speed, float hurt, Rng& rng) {
    entt::registry& reg = things_.registry();
    std::vector<std::pair<Entity, float>> near;
    for (const auto [e, pos, posture] : reg.view<const Position, const Posture>().each()) {
        (void)posture;
        const float d = std::hypot(pos.x - at.x, pos.y - at.y);
        if (pos.level == at.level && d < reach && things_.spawned(e) && !reg.all_of<Held>(e) && !spared(m, e)) {
            near.emplace_back(e, d);
        }
    }
    std::sort(near.begin(), near.end());
    const Entity by = things_.exists(m.caster) ? m.caster : kNoEntity;
    for (const auto& [e, d] : near) {
        if (!reg.valid(e) || !things_.spawned(e)) {
            continue;
        }
        const Position pos = reg.get<Position>(e);
        float px = 0.0f, py = 0.0f, pz = 0.0f;
        if (combat_.aimPoint(e, px, py, pz)) {
            const TraceHit wall = combat_.trace(at.x, at.y, at.z + 1.2f, px, py, pz, at.level, kNoEntity, CellPos{-1, -1, 0}, false);
            if (wall.kind != ProjectileHitKind::None && wall.t < 0.97f) {
                continue;
            }
        }
        const float share = 1.0f - d / reach;
        if (hurt > 0.0f && blunt_.valid() && reg.all_of<Health>(e)) {
            if (by != kNoEntity) {
                combat_.noteHurt(e, by);
            }
            combat_.strikePawn(e, blunt_, hurt * (0.3f + 0.7f * share), 0.2f, rng);
            if (!reg.valid(e) || !things_.spawned(e)) {
                continue;
            }
        }
        if (reg.all_of<Rider>(e) && unseat_) {
            unseat_(e);
        }
        const float away = std::max(0.2f, d);
        const float v = speed * (0.25f + 0.75f * share);
        thrown_.fling(e, (pos.x - at.x) / away * v, (pos.y - at.y) / away * v, 2.0f + 0.35f * v, 0.9f, ThrowCause::Blow, by);
    }
}

void MeteorSystem::throwOff(MeteorFall& m, const Spot& at, float speed, float up, float half, uint64_t salt) {
    if (static_cast<int>(m.chunks.size()) >= kMeteorChunksMost) {
        return;
    }
    const float turn = 2.0f * kMeteorPi * chance(m, salt * 7 + 1);
    const float rise = up + 0.55f * chance(m, salt * 7 + 2);
    const float v = speed * (0.45f + 0.75f * chance(m, salt * 7 + 3));
    MeteorChunk c;
    c.x = at.x;
    c.y = at.y;
    c.z = at.z;
    // On the way it was going, a little.
    c.vx = std::cos(turn) * std::cos(rise) * v + 0.3f * speed * m.dirX;
    c.vy = std::sin(turn) * std::cos(rise) * v + 0.3f * speed * m.dirY;
    c.vz = std::sin(rise) * v;
    c.size = std::clamp(half * (0.55f + 0.7f * chance(m, salt * 7 + 4)), 0.06f, 0.6f);
    c.level = at.level;
    c.born = m.age;
    c.land = m.age + 1;
    for (int step = 1; step < 200; ++step) {
        c.land = m.age + step;
        float x = 0.0f, y = 0.0f, z = 0.0f;
        meteor::chunkAt(c, static_cast<float>(c.land), x, y, z);
        if (!map_.inBounds(meteorCell(x, y, 0))) {
            return;  // off over the edge
        }
        const CellPos here = meteorCell(x, y, c.level);
        const bool wall = map_.inBounds(here) && map_.obstacleDm(here) == kObstacleTallDm && z < map_.heightAt(x, y, c.level) + Map::kLevelHeightM &&
                          !(meteorCell(at.x, at.y, c.level) == here);
        if (z <= map_.heightAt(x, y, c.level) + 0.6f * c.size || wall) {
            break;
        }
    }
    m.chunks.push_back(c);
}

void MeteorSystem::land(MeteorFall& m, MeteorChunk& c, Rng& rng) {
    float x = 0.0f, y = 0.0f, z = 0.0f;
    meteor::chunkAt(c, static_cast<float>(c.land), x, y, z);
    entt::registry& reg = things_.registry();
    tell("lump", m, Spot{x, y, z, c.level}, c.size);
    if (map_.waterDepthAt(x, y, c.level) < 0.1f) {
        burn(m, x, y, c.level, rules_.chunkFire * std::clamp(c.size / 0.3f, 0.5f, 1.5f), 0.7f);
    }
    std::vector<Entity> under;
    for (const auto [e, pos, posture] : reg.view<const Position, const Posture>().each()) {
        (void)posture;
        if (pos.level == c.level && std::hypot(pos.x - x, pos.y - y) < 0.45f + c.size && things_.spawned(e) && reg.all_of<Health>(e) && !spared(m, e)) {
            under.push_back(e);
        }
    }
    std::sort(under.begin(), under.end());
    for (const Entity e : under) {
        if (reg.valid(e) && blunt_.valid()) {
            if (things_.exists(m.caster)) {
                combat_.noteHurt(e, m.caster);
            }
            combat_.strikePawn(e, blunt_, rules_.chunkHurt * std::clamp(c.size / 0.25f, 0.4f, 2.0f), 0.2f, rng);
        }
    }
}

// The hollow: soft ground only, and never out from under what still stands.
void MeteorSystem::dig(const MeteorFall& m, const Spot& at) {
    const float share = std::cbrt(std::clamp(m.whole, 0.1f, 1.0f));
    const float radius = rules_.crater * share;
    const float depth = rules_.craterDepth * share;
    const float outer = radius * 1.6f;
    meteorCells(at.x, at.y, radius * 0.95f, 0, [&](CellPos c, float) {
        if (map_.inBounds(c) && floors_.at(c).valid()) {
            floors_.set(c, DefId{});
        }
    });
    const auto holds = [&](CellPos c) {  // a cell whose corners stay
        if (!map_.inBounds(c)) {
            return true;
        }
        const Terrain t = map_.terrain(c);
        return t == Terrain::Water || t == Terrain::Rock || map_.buildingAt(c) != kNoEntity || (map_.firm(c) && std::isnan(map_.levelBase(c)));  // ground levelled for a house gives way with it
    };
    const int reach = static_cast<int>(std::ceil(outer)) + 1;
    const int mx = static_cast<int>(std::lround(at.x)), my = static_cast<int>(std::lround(at.y));
    std::vector<std::pair<CellPos, float>> moves;
    for (int y = my - reach; y <= my + reach; ++y) {
        for (int x = mx - reach; x <= mx + reach; ++x) {
            const CellPos corner{x, y, 0};
            const float dx = static_cast<float>(x) - at.x, dy = static_cast<float>(y) - at.y;
            const float d = std::hypot(dx, dy);
            if (!map_.inBounds(corner) || d > outer || holds(corner) || holds(CellPos{x - 1, y, 0}) || holds(CellPos{x, y - 1, 0}) || holds(CellPos{x - 1, y - 1, 0})) {
                continue;
            }
            // More of it lies on the far side of the way it came, and no rim is even.
            const float ahead = d > 0.1f ? (dx * m.dirX + dy * m.dirY) / d : 0.0f;
            const uint64_t salt = (static_cast<uint64_t>(static_cast<uint32_t>(x)) << 24) ^ static_cast<uint64_t>(static_cast<uint32_t>(y)) ^ 0x43000000ULL;
            const float change = meteor::hollow(d, radius, depth) * (0.88f + 0.24f * chance(m, salt));
            moves.emplace_back(corner, map_.groundHeight(corner) + (change > 0.0f ? change * (1.0f + 0.7f * ahead) : change));
        }
    }
    for (const auto& [corner, height] : moves) {
        map_.dent(corner, height);
    }
    // Black round it, farther here than there.
    meteorCells(at.x, at.y, radius * 2.7f, 0, [&](CellPos c, float d) {
        const uint64_t salt = (static_cast<uint64_t>(static_cast<uint32_t>(c.x)) << 24) ^ static_cast<uint64_t>(static_cast<uint32_t>(c.y)) ^ 0x53000000ULL;
        if (map_.inBounds(c) && d < radius * (1.35f + 1.35f * chance(m, salt))) {
            fire_.scorch(c, time_.steps);
        }
    });
    MeteorScar scar;
    scar.x = at.x;
    scar.y = at.y;
    scar.radius = radius;
    scar.dirX = m.dirX;
    scar.dirY = m.dirY;
    scar.seed = m.seed;
    scar.at = time_.steps;
    if (scars_.size() >= kMeteorScars) {
        scars_.erase(scars_.begin());
    }
    scars_.push_back(scar);
}

void MeteorSystem::strike(MeteorFall& m, const Blow& blow, const Spot& at, bool ground, Rng& rng) {
    entt::registry& reg = things_.registry();
    // From here on it is where it struck, and stays there.
    m.x = at.x;
    m.y = at.y;
    m.z = at.z;
    m.level = at.level;
    m.struck = m.age;
    m.fall = m.age;
    const float share = std::cbrt(std::clamp(m.whole, 0.1f, 1.0f));
    const bool rock = map_.inBounds(meteorCell(at.x, at.y, 0)) && at.level == 0 && rockAt(at.x, at.y, at.z);
    const float water = ground && !rock ? map_.waterDepthAt(at.x, at.y, at.level) : 0.0f;
    const bool wet = water > 0.4f;
    tell(!ground ? "burst" : wet ? "splash" : "impact", m, at, rules_.crater * share);
    if (ground) {
        const float core = rules_.crater * share;
        std::vector<std::pair<Entity, float>> built;
        meteorCells(at.x, at.y, core, at.level, [&](CellPos c, float d) {
            if (!map_.inBounds(c)) {
                return;
            }
            if (const Entity e = map_.buildingAt(c); e != kNoEntity && !sparesBuilt(m)) {
                built.emplace_back(e, d);
            }
            if (at.level == 0 && plants_.has(c)) {
                combat_.hurtPlant(c, plants_.maxHitPoints(c), at.x, at.y);
            }
        });
        if (at.level == 0 && combat_.cityHits().blast && !sparesBuilt(m)) {
            combat_.cityHits().blast(at.x, at.y, at.z + 0.6f, core, rules_.coreHits, rules_.coreHits, 0.2f);
        }
        std::sort(built.begin(), built.end());
        built.erase(std::unique(built.begin(), built.end(), [](const auto& l, const auto& r) { return l.first == r.first; }), built.end());
        for (const auto& [e, d] : built) {
            if (things_.exists(e) && reg.all_of<HitPoints>(e)) {
                const int damage = static_cast<int>(rules_.coreHits * (1.0f - 0.8f * d / core));
                Holes::note(reg, e, at.x, at.y, at.z + 0.5f, reg.get<HitPoints>(e).current, damage, HoleKind::Blast);
                combat_.damageBuilding(e, damage);
            }
        }
        if (at.level == 0 && !rock && !wet) {
            dig(m, at);
        }
    }
    Explosion ex;
    ex.x = at.x;
    ex.y = at.y;
    ex.z = at.z + (ground ? 0.6f : 0.0f);
    ex.level = at.level;
    ex.radius = blow.radius * (0.6f + 0.4f * share);
    ex.damage = blow.damage * (0.5f + 0.5f * share) * (wet ? 0.6f : 1.0f);
    ex.damageType = defs_.idOf("DamageTypes", blow.type);
    ex.penetration = 0.5f;
    ex.instigator = reg.valid(m.caster) ? m.caster : kNoEntity;
    ex.ability = true;  // spares whom it should
    ex.seed = (static_cast<uint64_t>(rng.next()) << 32) | rng.next();
    ex.sourceDef = defs_.idOf("Abilities", "Meteor");
    combat_.explode(ex);
    hurl(m, at, ex.radius, rules_.push * share, 0.0f, rng);
    FlungSystem::Blow gust;
    gust.by = ex.instigator;
    gust.kg = 60.0f;
    std::vector<std::pair<Entity, float>> loose;
    meteorCells(at.x, at.y, ex.radius * 0.8f, at.level, [&](CellPos c, float d) {
        if (map_.inBounds(c)) {
            for (const Entity e : things_.itemsAt(c)) {
                loose.emplace_back(e, d);
            }
        }
    });
    std::sort(loose.begin(), loose.end());
    int thrown = 0;
    for (const auto& [e, d] : loose) {
        if (thrown >= 40 || !things_.exists(e) || !flung_.loose(e) || spared(m, e)) {
            continue;
        }
        const Position pos = reg.get<Position>(e);
        const float away = std::max(0.2f, std::hypot(pos.x - at.x, pos.y - at.y));
        const float v = rules_.push * share * (1.0f - d / ex.radius) * std::min(1.0f, std::sqrt(40.0f / std::max(5.0f, flung_.massKg(e))));
        if (v > 1.5f && flung_.fling(e, (pos.x - at.x) / away * v, (pos.y - at.y) / away * v, 0.5f * v + 1.0f, ex.instigator)) {
            ++thrown;
        }
    }
    if (!wet) {
        burn(m, at.x, at.y, at.level, rules_.ignite * share, rules_.igniteChance);
    }
    const float half = m.size * std::cbrt(m.whole / std::max(1.0f, static_cast<float>(rules_.chunks)) * 0.6f);
    for (int i = 0; i < rules_.chunks; ++i) {
        throwOff(m, Spot{at.x, at.y, at.z + 0.8f, at.level}, 15.0f * share, 0.25f, half, 1000ULL + static_cast<uint64_t>(i));
    }
}

// ---- The rest -------------------------------------------------------------------------------------------------------

void MeteorSystem::warn(std::vector<GrenadeDanger>& out) const {
    for (size_t i = 0; i < falls_.size(); ++i) {
        const MeteorFall& m = falls_[i];
        const int left = m.fall - m.age;
        if (m.struck >= 0 || static_cast<float>(left) > rules_.warnFrom * meteor::kStepsASecond) {
            continue;
        }
        GrenadeDanger d;
        d.x = m.x;
        d.y = m.y;
        d.z = m.z;
        d.level = m.level;
        d.radius = blows_[i].radius;
        d.stepsToBlast = std::max(1, left);
        d.thrower = m.caster;
        d.charged = true;
        const int roar = static_cast<int>(rules_.roarFrom * meteor::kStepsASecond);
        if (left <= roar) {
            d.age = roar - left;
            out.push_back(d);
        }
        // Whoever has that piece of the sky before them sees it grow.
        d.age = static_cast<int>(rules_.warnFrom * meteor::kStepsASecond) - left;
        d.mustSee = true;
        d.seeX = m.x - m.dirX * 16.0f;
        d.seeY = m.y - m.dirY * 16.0f;
        d.seeZ = m.z - m.dirZ * 16.0f;
        out.push_back(d);
    }
}

void MeteorSystem::restore(Saved saved) {
    falls_ = std::move(saved.falls);
    blows_ = std::move(saved.blows);
    blows_.resize(falls_.size());
    next_ = std::max(1u, saved.next);
    scars_ = std::move(saved.scars);
}

void MeteorSystem::hashState(StateHasher& h) const {
    for (size_t i = 0; i < falls_.size(); ++i) {
        const MeteorFall& m = falls_[i];
        h.add(static_cast<uint64_t>(m.id));
        h.add(static_cast<uint64_t>(entt::to_integral(m.caster)));
        for (const float v : {m.x, m.y, m.z, m.dirX, m.dirY, m.dirZ, m.speed, m.size, m.whole, blows_[i].radius, blows_[i].damage}) {
            h.add(v);
        }
        for (const int v : {m.level, m.fall, m.age, m.struck}) {
            h.add(v);
        }
        h.add(static_cast<uint64_t>(m.seed));
        for (const MeteorChunk& c : m.chunks) {
            for (const float v : {c.x, c.y, c.z, c.vx, c.vy, c.vz, c.size}) {
                h.add(v);
            }
            h.add(c.land);
            h.add(c.down);
        }
    }
    for (const MeteorScar& s : scars_) {
        for (const float v : {s.x, s.y, s.radius, s.dirX, s.dirY}) {
            h.add(v);
        }
        h.add(static_cast<uint64_t>(s.seed));
        h.add(static_cast<uint64_t>(s.at));
    }
}

}  // namespace colony
