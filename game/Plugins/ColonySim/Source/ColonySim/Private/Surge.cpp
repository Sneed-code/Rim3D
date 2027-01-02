#include "ColonySim/Surge.h"

#include "ColonySim/BodyMass.h"
#include "ColonySim/BodyMotion.h"
#include "ColonySim/CityDamage.h"
#include "ColonySim/Combat.h"
#include "ColonySim/Cyclone.h"
#include "ColonySim/Events.h"
#include "ColonySim/Fire.h"
#include "ColonySim/Flung.h"
#include "ColonySim/Hash.h"
#include "ColonySim/Health.h"
#include "ColonySim/Holes.h"
#include "ColonySim/Map.h"
#include "ColonySim/Plants.h"
#include "ColonySim/Random.h"
#include "ColonySim/Riding.h"
#include "ColonySim/Things.h"
#include "ColonySim/Thrown.h"
#include "ColonySim/Clock.h"
#include "ColonySim/Windows.h"

#include <algorithm>
#include <cmath>
#include <initializer_list>

// Shockwave, blast wave, dragon's breath: docs/design/abilities.md.

namespace colony {

namespace {

constexpr float kSurgeSteps = 30.0f;
constexpr float kSurgeDt = 1.0f / kSurgeSteps;
constexpr float kSurgeKg = 75.0f;
constexpr float kSurgeThrows = 3.2f;     // metres a second: from this on it takes somebody off their feet...
constexpr float kSurgeStaggers = 0.9f;   // ...and from this on it drives them back
constexpr float kSurgeTop = 17.0f;
constexpr int kSurgeSweeps = 36;         // loose things one sends flying
constexpr int kSurgeKeeps = 75;          // steps a spent one is kept for the eye
constexpr float kSurgeHigh = 1.6f;       // metres over the ground flame still touches what lies there
constexpr size_t kSurgeMost = 12;
constexpr float kSurgeClear = 1.3f;      // metres round their own feet no fire is laid

float surgeChance(uint64_t a, uint64_t salt) { return static_cast<float>(splitMix64(a ^ (salt * 0x9E3779B97F4A7C15ULL)) & 0xFFFFu) / 65535.0f; }

}  // namespace

SurgeNumbers SurgeSystem::read(const Def& def, const DefDatabase& defs) {
    SurgeNumbers n;
    // A spell has it in its `spell` block, what else lets one go (a landing, Martial.h) in one of its own.
    const std::string at = def.has("spell.surge") ? "spell.surge." : "air.";
    const auto num = [&](const char* key, float& value) {
        value = std::max(0.0f, static_cast<float>(def.number((at + key).c_str(), static_cast<double>(value))));
    };
    const std::string kind = def.text((at + "kind").c_str(), "Shock");
    n.kind = kind == "Ring" ? SurgeKind::Ring : kind == "Breath" ? SurgeKind::Breath : SurgeKind::Shock;
    num("reach", n.shape.reach);
    num("half", n.shape.half);
    num("speed", n.shape.speed);
    num("slows", n.shape.slows);
    num("far", n.shape.far);
    num("full", n.shape.full);
    num("push", n.push);
    num("lift", n.lift);
    num("fling", n.fling);
    num("damage.0", n.damage[0]);
    num("damage.1", n.damage[1]);
    num("penetration", n.penetration);
    num("load", n.load);
    num("burn", n.burn);
    num("ignite", n.ignite);
    num("alight", n.alight);
    num("touch", n.touch);
    num("knock", n.knock);
    num("mouth", n.flow.mouth);
    num("wide", n.flow.wide);
    num("seconds", n.flow.seconds);
    n.shape.reach = std::clamp(n.shape.reach, 1.0f, 60.0f);
    n.shape.speed = std::clamp(n.shape.speed, 4.0f, 400.0f);
    n.shape.slows = std::clamp(n.shape.slows, 0.05f, 1.0f);
    n.shape.far = std::clamp(n.shape.far, 0.01f, 1.0f);
    n.shape.half = std::clamp(n.shape.half, 5.0f, 180.0f);
    n.flow.reach = n.shape.reach;
    n.flow.speed = std::max(5.0f, n.shape.speed);
    n.flow.parcels = std::clamp(static_cast<int>(def.number((at + "parcels").c_str(), 240.0)), 1, 2000);
    n.flow.sink = -static_cast<float>(def.number((at + "rise").c_str(), 2.0));  // hot air goes up
    n.damageType = defs.idOf("DamageTypes", def.text((at + "damageDef").c_str(), "Blunt"));
    return n;
}

SurgeSystem::SurgeSystem(Things& things, Map& map, CombatSystem& combat, HealthSystem& health, FlungSystem& flung, ThrowSystem& thrown, CycloneSystem& cyclones,
                         Fire& fire, Plants& plants, const DefDatabase& defs, const GameTime& time)
    : things_(things), map_(map), combat_(combat), health_(health), flung_(flung), thrown_(thrown), cyclones_(cyclones), fire_(fire), plants_(plants), defs_(defs), time_(time) {
    readNumbers(defs);
}

void SurgeSystem::readNumbers(const TunedDefs& defs) {
    numbers_.clear();
    for (const DefId id : defs.idsOfKind("Abilities")) {
        const Def& def = defs.get(id);
        if (def.has("spell.surge") || def.has("air")) {
            numbers_.emplace_back(def.defName(), read(def, defs.all()));
        }
    }
}

const SurgeNumbers* SurgeSystem::numbers(const std::string& ability) const {
    for (const auto& [name, n] : numbers_) {
        if (name == ability) {
            return &n;
        }
    }
    return nullptr;
}

uint32_t SurgeSystem::start(Entity caster, const std::string& ability, float x, float y, float z, float dx, float dy, float dz, int level, uint64_t seed) {
    const SurgeNumbers* n = numbers(ability);
    if (n == nullptr || surges_.size() >= kSurgeMost || !std::isfinite(x + y + z + dx + dy + dz)) {
        return 0;
    }
    Surge s;
    s.id = next_++;
    s.caster = caster;
    s.ability = ability;
    s.level = level;
    s.x = x;
    s.y = y;
    s.z = z;
    if (n->kind != SurgeKind::Breath) {
        dz = 0.0f;  // along the ground
    }
    const float l = std::sqrt(dx * dx + dy * dy + dz * dz);
    s.dx = l > 1.0e-4f ? dx / l : 1.0f;
    s.dy = l > 1.0e-4f ? dy / l : 0.0f;
    s.dz = l > 1.0e-4f ? dz / l : 0.0f;
    s.seed = static_cast<uint32_t>(splitMix64(seed));
    if (n->kind == SurgeKind::Breath) {
        s.stream = cold::Stream(n->flow, cold::Vec{x, y, z}, cold::Vec{s.dx, s.dy, s.dz}, seed);
    }
    surges_.push_back(std::move(s));
    return surges_.back().id;
}

void SurgeSystem::moveMouth(uint32_t id, float x, float y, float z) {
    for (Surge& s : surges_) {
        if (s.id == id) {
            s.x = x;
            s.y = y;
            s.z = z;
        }
    }
}

void SurgeSystem::reached(uint32_t id, Entity thing) {
    for (Surge& s : surges_) {
        if (s.id == id) {
            (void)first(s, thing);
        }
    }
}

void SurgeSystem::stop(uint32_t id) {
    for (Surge& s : surges_) {
        if (s.id == id) {
            s.blowing = false;
        }
    }
}

bool SurgeSystem::first(Surge& s, Entity thing) const {
    const auto at = std::lower_bound(s.done.begin(), s.done.end(), thing);
    if (at != s.done.end() && *at == thing) {
        return false;
    }
    s.done.insert(at, thing);
    return true;
}

bool SurgeSystem::spared(const Surge& s, const SurgeNumbers& n, Entity thing) const {
    (void)n;
    return spares_ != nullptr && (*spares_)(s.caster, thing);
}

bool SurgeSystem::sparedGround(const Surge& s, const SurgeNumbers& n, CellPos cell) const {
    (void)n;
    return spares_ != nullptr && spares_->ground(s.caster, cell);
}

// Nothing solid between: a wall keeps it off what is behind, until it is down.
bool SurgeSystem::reaches(const Surge& s, float x, float y, float z, Entity what) const {
    const float from = s.z + 0.9f;
    const TraceHit hit = combat_.trace(s.x, s.y, from, x, y, z, s.level, s.caster, CellPos{-1, -1, 0}, false);
    return hit.kind == ProjectileHitKind::None || hit.t > 0.96f || (what != kNoEntity && hit.thing == what);
}

// Away from it, as hard as it is there and as light as they are.
void SurgeSystem::shove(const Surge& s, const SurgeNumbers& n, Entity pawn, float force, float wx, float wy) {
    entt::registry& reg = things_.registry();
    const float kg = std::max(1.0f, bodyMassKg(defs_.get(reg.get<Thing>(pawn).def)));
    if (combat_.guards(pawn, s.x, s.y)) {
        return;  // it breaks on the guard they hold up
    }
    const Posture* posture = reg.try_get<Posture>(pawn);
    const bool lies = posture != nullptr && posture->stance == Stance::Prone;
    const float v = std::min(kSurgeTop, n.push * force * std::pow(kSurgeKg / kg, 0.55f) * (lies ? 0.6f : 1.0f));
    const Entity by = things_.exists(s.caster) ? s.caster : kNoEntity;
    if (Thrown* t = reg.try_get<Thrown>(pawn)) {  // in the air already: on top of what they have
        t->vx += wx * v / kSurgeSteps;
        t->vy += wy * v / kSurgeSteps;
        t->vz += v * n.lift / kSurgeSteps;
        t->still = 0;
        return;
    }
    if (reg.any_of<Held>(pawn)) {
        return;
    }
    if (v >= kSurgeThrows) {
        if (reg.all_of<Rider>(pawn) && unseat_) {
            unseat_(pawn);
        }
        if (thrown_.fling(pawn, wx * v, wy * v, 1.1f + n.lift * v, lies ? 0.3f : 0.9f, ThrowCause::Wind, by)) {
            return;
        }
    }
    if (v >= kSurgeStaggers && !reg.any_of<Rider, Mount>(pawn)) {
        combat_.motion().push(pawn, wx, wy, std::min(1.8f, 0.42f * v), 14);
        HitFrom from;
        from.known = true;
        from.x = s.x;
        from.y = s.y;
        combat_.stagger(pawn, HitFrom{true, from.x, from.y, from.blow, true});
    }
}

void SurgeSystem::people(Surge& s, const SurgeNumbers& n, float r0, float r1, Rng& rng) {
    entt::registry& reg = things_.registry();
    std::vector<Entity> met;
    for (const auto [e, at, posture] : reg.view<const Position, const Posture>().each()) {
        (void)posture;
        const float d = std::hypot(at.x - s.x, at.y - s.y);
        if (e != s.caster && at.level == s.level && d >= r0 - 0.4f && d < r1 && things_.spawned(e)) {
            met.push_back(e);
        }
    }
    std::sort(met.begin(), met.end());
    for (const Entity e : met) {
        if (!reg.valid(e) || !reg.all_of<Position>(e) || spared(s, n, e)) {
            continue;
        }
        const Position at = reg.get<Position>(e);
        const float ox = at.x - s.x, oy = at.y - s.y;
        const float d = std::hypot(ox, oy);
        const float force = surge::forceAt(n.shape, d) * surge::sideAt(n.shape, s.dx, s.dy, ox, oy);
        float px = at.x, py = at.y, pz = map_.heightAt(at.x, at.y, at.level) + 0.5f;
        (void)combat_.aimPoint(e, px, py, pz);
        if (force < 0.02f || !reaches(s, px, py, pz, kNoEntity) || !first(s, e)) {
            continue;
        }
        const float wx = d > 0.05f ? ox / d : s.dx;
        const float wy = d > 0.05f ? oy / d : s.dy;
        const Health* h = reg.try_get<Health>(e);
        const bool lives = h != nullptr && !h->dead;
        if (lives) {
            if (things_.exists(s.caster)) {
                combat_.noteHurt(e, s.caster);
            }
            const float harm = n.damage[1] + (n.damage[0] - n.damage[1]) * std::clamp((force - n.shape.far) / std::max(0.01f, 1.0f - n.shape.far), 0.0f, 1.0f);
            if (n.damageType.valid() && harm >= 0.5f) {
                HitFrom from;
                from.known = true;
                from.x = s.x;
                from.y = s.y;
                combat_.strikePawn(e, n.damageType, harm, n.penetration, rng, from);
            }
        }
        if (!reg.valid(e) || !things_.spawned(e)) {
            continue;
        }
        if (n.alight > 0.0f && lives && !reg.get<Health>(e).dead && rng.unit() < n.alight) {
            fire_.setPawnAlight(e, time_.steps);
        }
        shove(s, n, e, force, wx, wy);
    }
}

void SurgeSystem::built(Surge& s, const SurgeNumbers& n, Entity e, float force, float wx, float wy) {
    entt::registry& reg = things_.registry();
    const HitPoints* hp = reg.try_get<HitPoints>(e);
    if (hp == nullptr) {
        return;
    }
    const Position at = reg.get<Position>(e);
    const float z = map_.heightAt(at.x, at.y, at.level);
    const float can = cyclones_.bears(e) * (0.88f + 0.24f * surgeChance(entt::to_integral(e), 1));
    const float strain = can > 0.0f ? n.load * force / can : 0.0f;
    int harm = 0;
    if (strain > 1.0f) {
        harm = std::max(1, static_cast<int>(std::min(1.0f, 0.35f + 1.3f * (strain - 1.0f)) * static_cast<float>(hp->max)));
    } else if (const Window* window = reg.try_get<Window>(e); window != nullptr && !window->broken && strain > 0.3f + 0.2f * surgeChance(entt::to_integral(e), 2)) {
        combat_.breakWindow(e, s.x, s.y, z + 1.5f);  // glass goes long before the wall round it
    }
    const CellPos cell{static_cast<int>(std::floor(at.x)), static_cast<int>(std::floor(at.y)), at.level};
    if (n.burn > 0.0f && map_.inBounds(cell) && fire_.flammabilityAt(cell) > 0.0f) {
        harm += static_cast<int>(n.burn * force);
    }
    if (harm > 0) {
        Holes::note(reg, e, at.x - 0.5f * wx, at.y - 0.5f * wy, z + 1.0f, hp->current, harm, HoleKind::Blow);
        combat_.damageBuilding(e, harm);
    }
}

// What lies, stands and grows where the front passes in this step.
void SurgeSystem::ground(Surge& s, const SurgeNumbers& n, float r0, float r1, Rng& rng) {
    entt::registry& reg = things_.registry();
    const int r = static_cast<int>(r1) + 2;
    const int mx = static_cast<int>(std::floor(s.x)), my = static_cast<int>(std::floor(s.y));
    // The big city's own pieces (docs/design/city-breaking.md): four spots of its walls the front comes to in this step.
    struct CityFront {
        float x, y, pascals, wx, wy, floor;
    };
    std::vector<CityFront> onCity;
    const bool city = s.level == 0 && n.load > 0.0f && combat_.cityHits().press && (spares_ == nullptr || !spares_->buildings(s.caster));
    for (int cy = my - r; cy <= my + r; ++cy) {
        for (int cx = mx - r; cx <= mx + r; ++cx) {
            const CellPos c{cx, cy, s.level};
            const float ox = static_cast<float>(cx) + 0.5f - s.x, oy = static_cast<float>(cy) + 0.5f - s.y;
            const float d = std::hypot(ox, oy);
            if (!map_.inBounds(c) || d < r0 || d >= r1) {
                continue;
            }
            const float force = surge::forceAt(n.shape, d) * surge::sideAt(n.shape, s.dx, s.dy, ox, oy);
            if (force < 0.03f) {
                continue;
            }
            const float x = s.x + ox, y = s.y + oy;
            const float floor = map_.heightAt(x, y, s.level);
            const Entity building = map_.buildingAt(c);
            if (city && building == kNoEntity && combat_.cityHits().breakable(c)) {
                const float ux = d > 0.05f ? ox / d : s.dx, uy = d > 0.05f ? oy / d : s.dy;
                if (reaches(s, x - 1.3f * ux, y - 1.3f * uy, floor + 0.6f, kNoEntity)) {
                    onCity.push_back({x, y, n.load * force, ux, uy, floor});
                }
            }
            if (!reaches(s, x, y, floor + 0.6f, building)) {
                continue;
            }
            const float wx = d > 0.05f ? ox / d : s.dx;
            const float wy = d > 0.05f ? oy / d : s.dy;
            const auto sweep = [&](Entity e) {
                if (s.flung >= kSurgeSweeps || flung_.find(e) != nullptr || !flung_.loose(e)) {
                    return;
                }
                const float kg = std::max(0.05f, flung_.massKg(e));
                const float goes = std::min(kSurgeTop, n.fling * force * std::pow(kg, -0.36f)) * (0.85f + 0.3f * surgeChance(entt::to_integral(e), 3));
                if (goes >= flung_.rules().loose && flung_.fling(e, wx * goes, wy * goes, 0.8f + 0.3f * goes, things_.exists(s.caster) ? s.caster : kNoEntity)) {
                    ++s.flung;
                }
            };
            const std::vector<Entity> items = things_.itemsAt(c);  // a copy: they go flying
            for (const Entity item : items) {
                if (!spared(s, n, item) && first(s, item)) {
                    sweep(item);
                }
            }
            if (building != kNoEntity && reg.valid(building) && reg.all_of<Position, Thing>(building) && !spared(s, n, building) && first(s, building)) {
                if (flung_.loose(building)) {
                    sweep(building);
                } else {
                    built(s, n, building, force, wx, wy);
                }
            }
            if (n.kind == SurgeKind::Shock && s.level == 0 && plants_.has(c)) {
                // Young trees near it snap; grown ones only bend.
                float tx = 0.0f, ty = 0.0f, radius = 0.0f, height = 0.0f;
                if (plants_.trunkOf(c, tx, ty, radius, height) && n.push * force > 7.0f + 70.0f * radius) {
                    combat_.hurtPlant(c, plants_.maxHitPoints(c), tx - wx, ty - wy);
                }
            }
            if (n.ignite > 0.0f && d > kSurgeClear && !sparedGround(s, n, c) && map_.waterDepthAt(x, y, s.level) <= 0.03f) {
                fire_.ignite(c, n.ignite * (0.5f + 0.5f * force) * (0.7f + 0.6f * rng.unit()));
            }
        }
    }
    for (size_t k = 0; k < std::min<size_t>(4, onCity.size()); ++k) {
        const CityFront& p = onCity[(k * onCity.size() / 4 + static_cast<size_t>(s.age) * 7) % onCity.size()];
        combat_.cityHits().press(p.x, p.y, 2.5f, kCityPerWall * p.pascals, p.wx, p.wy, p.floor, p.floor + 9.0f, 3);
    }
}

void SurgeSystem::front(Surge& s, const SurgeNumbers& n, Rng& rng) {
    const float r0 = s.age <= 1 ? 0.0f : surge::frontAt(n.shape, static_cast<float>(s.age - 1) * kSurgeDt);
    const float r1 = surge::frontAt(n.shape, static_cast<float>(s.age) * kSurgeDt);
    if (r1 <= r0) {
        return;
    }
    // Things in the air are pushed on as well.
    for (const FlungBody& seen : flung_.bodies()) {
        const float ox = seen.x - s.x, oy = seen.y - s.y;
        const float d = std::hypot(ox, oy);
        if (seen.held || seen.level != s.level || d < r0 || d >= r1 || d < 0.05f || spared(s, n, seen.thing)) {
            continue;
        }
        const float force = surge::forceAt(n.shape, d) * surge::sideAt(n.shape, s.dx, s.dy, ox, oy);
        if (!reaches(s, seen.x, seen.y, seen.z, seen.thing) || !first(s, seen.thing)) {
            continue;
        }
        FlungBody& b = *flung_.find(seen.thing);
        const float goes = std::min(kSurgeTop, n.fling * force * std::pow(std::max(0.05f, b.kg), -0.36f));
        b.vx += ox / d * goes;
        b.vy += oy / d * goes;
        b.vz += 0.25f * goes;
        b.still = 0;
    }
    people(s, n, r0, r1, rng);
    ground(s, n, r0, r1, rng);
}

void SurgeSystem::breath(Surge& s, const SurgeNumbers& n, Rng& rng) {
    entt::registry& reg = things_.registry();
    const std::vector<Entity> near = windNear(things_, s.x, s.y, n.shape.reach + 4.0f, s.caster);
    const auto meets = [&](const cold::Vec& p, const cold::Vec& q, Entity last, cold::Met& met) {
        return windMeets(things_, map_, combat_, domes_, s.caster, s.level, near, p, q, last, met);
    };
    struct Touch {
        CellPos cell;
        float vx = 0.0f, vy = 0.0f, heat = 0.0f;
        int count = 0;
    };
    std::vector<Touch> touched;
    const auto passes = [&](const cold::Parcel& p, const cold::Vec& from) {
        const float d = std::hypot(p.at.x - from.x, p.at.y - from.y);
        const int bits = std::max(1, static_cast<int>(std::ceil(d / 0.5f)));
        CellPos before{-1, -1, 0};
        for (int i = 0; i < bits; ++i) {
            const float u = (static_cast<float>(i) + 0.5f) / static_cast<float>(bits);
            const float x = from.x + (p.at.x - from.x) * u, y = from.y + (p.at.y - from.y) * u, z = from.z + (p.at.z - from.z) * u;
            const int level = map_.hasSkyLevel() ? map_.levelNear(x, y, z, s.level) : s.level;
            const CellPos c{static_cast<int>(std::floor(x)), static_cast<int>(std::floor(y)), level};
            if (c == before || !map_.inBounds(c) || z > map_.heightAt(x, y, level) + kSurgeHigh) {
                continue;
            }
            before = c;
            auto at = std::find_if(touched.begin(), touched.end(), [&](const Touch& o) { return o.cell == c; });
            if (at == touched.end()) {
                touched.push_back(Touch{c});
                at = touched.end() - 1;
            }
            at->vx += p.speed.x;
            at->vy += p.speed.y;
            at->heat += p.cold;
            ++at->count;
        }
    };
    std::vector<cold::Strike> strikes;
    s.stream.step(kSurgeDt, cold::Vec{s.x, s.y, s.z}, s.blowing, meets, strikes, passes);
    for (const cold::Strike& k : strikes) {
        if (k.thing == kNoEntity) {
            continue;
        }
        auto at = std::lower_bound(s.doses.begin(), s.doses.end(), k.thing, [](const Surge::Dose& o, Entity e) { return o.thing < e; });
        if (at == s.doses.end() || at->thing != k.thing) {
            Surge::Dose fresh;
            fresh.thing = k.thing;
            at = s.doses.insert(at, fresh);
        }
        at->parcels += k.cold;
        at->due += k.cold * n.touch;
        at->wayX += k.way.x;
        at->wayY += k.way.y;
    }
    const bool deals = s.age % 5 == 0 || s.stream.over();
    for (Surge::Dose& d : s.doses) {
        if (!deals || d.due <= 0.0f || !reg.valid(d.thing) || !reg.all_of<Thing, Position>(d.thing) || spared(s, n, d.thing)) {
            continue;
        }
        const float l = std::hypot(d.wayX, d.wayY);
        const float wx = l > 0.01f ? d.wayX / l : s.dx;
        const float wy = l > 0.01f ? d.wayY / l : s.dy;
        const float harm = std::min(d.due, n.damage[0] - d.dealt);
        d.due = 0.0f;
        const Thing thing = reg.get<Thing>(d.thing);
        if (thing.category != ThingCategory::Pawn) {
            if (thing.category == ThingCategory::Building && harm > 0.0f && reg.all_of<HitPoints>(d.thing)) {
                const Position at = reg.get<Position>(d.thing);
                const CellPos c{static_cast<int>(std::floor(at.x)), static_cast<int>(std::floor(at.y)), at.level};
                d.dealt += harm;
                fire_.ignite(c, n.ignite);
                if (n.burn > 0.0f && fire_.flammabilityAt(c) > 0.0f) {
                    combat_.damageBuilding(d.thing, std::max(1, static_cast<int>(harm * n.burn)));
                }
            }
            continue;
        }
        const Health* h = reg.try_get<Health>(d.thing);
        const bool lives = h != nullptr && !h->dead;
        if (lives && harm > 0.0f) {
            d.dealt += harm;
            if (things_.exists(s.caster)) {
                combat_.noteHurt(d.thing, s.caster);
            }
            HitFrom from;
            from.known = true;
            from.x = s.x;
            from.y = s.y;
            combat_.strikePawn(d.thing, n.damageType, harm, n.penetration, rng, from);
        }
        if (!reg.valid(d.thing) || !things_.spawned(d.thing)) {
            continue;
        }
        if (lives && !reg.get<Health>(d.thing).dead && d.parcels >= 2.0f && rng.unit() < n.alight) {
            fire_.setPawnAlight(d.thing, time_.steps);
        }
        if (!d.thrown) {
            d.thrown = d.parcels >= n.knock;
            shove(s, n, d.thing, d.thrown ? 1.0f : 0.3f * std::min(1.0f, d.parcels / n.knock) + 0.12f, wx, wy);
        }
    }
    std::sort(touched.begin(), touched.end(), [](const Touch& l, const Touch& r) {
        return l.cell.level != r.cell.level ? l.cell.level < r.cell.level : l.cell.y != r.cell.y ? l.cell.y < r.cell.y : l.cell.x < r.cell.x;
    });
    for (const Touch& t : touched) {
        if (t.heat > 1.2f && !sparedGround(s, n, t.cell) && map_.waterDepthAt(static_cast<float>(t.cell.x) + 0.5f, static_cast<float>(t.cell.y) + 0.5f, t.cell.level) <= 0.03f) {
            fire_.ignite(t.cell, n.ignite * std::min(1.0f, 0.4f + 0.12f * t.heat));
        }
        const float vx = t.vx / static_cast<float>(t.count), vy = t.vy / static_cast<float>(t.count);
        const float fast = std::hypot(vx, vy);
        const std::vector<Entity> items = things_.itemsAt(t.cell);
        for (const Entity item : items) {
            if (fast < 1.0f || s.flung >= kSurgeSweeps || spared(s, n, item) || flung_.find(item) != nullptr || !flung_.loose(item)) {
                continue;
            }
            const float goes = std::min({n.fling * std::pow(std::max(0.05f, flung_.massKg(item)), -0.45f), 12.0f, fast * 0.6f});
            if (goes >= flung_.rules().loose && flung_.fling(item, vx / fast * goes, vy / fast * goes, 0.8f + 0.2f * goes, things_.exists(s.caster) ? s.caster : kNoEntity)) {
                ++s.flung;
            }
        }
    }
}

void SurgeSystem::step(Rng& rng) {
    for (size_t i = 0; i < surges_.size();) {
        Surge s = std::move(surges_[i]);  // what it does may set off another
        const SurgeNumbers* n = numbers(s.ability);
        ++s.age;
        bool over = n == nullptr;
        if (n != nullptr && n->kind == SurgeKind::Breath) {
            breath(s, *n, rng);
            over = s.stream.over() && s.age > static_cast<int>(n->flow.seconds * kSurgeSteps) + kSurgeKeeps;
        } else if (n != nullptr) {
            front(s, *n, rng);
            over = static_cast<float>(s.age) * kSurgeDt > surge::timeAt(n->shape, n->shape.reach) + static_cast<float>(kSurgeKeeps) * kSurgeDt;
        }
        if (over) {
            surges_.erase(surges_.begin() + static_cast<std::ptrdiff_t>(i));
            continue;
        }
        surges_[i] = std::move(s);
        ++i;
    }
}

void SurgeSystem::write(std::vector<SurgeView>& out) const {
    out.clear();
    for (const Surge& s : surges_) {
        const SurgeNumbers* n = numbers(s.ability);
        if (n == nullptr) {
            continue;
        }
        SurgeView v;
        v.id = s.id;
        v.kind = n->kind;
        v.caster = s.caster;
        v.x = s.x;
        v.y = s.y;
        v.z = s.z;
        v.dx = s.dx;
        v.dy = s.dy;
        v.dz = s.dz;
        v.level = s.level;
        v.age = static_cast<float>(s.age) * kSurgeDt;
        v.seconds = n->kind == SurgeKind::Breath ? n->flow.seconds : surge::timeAt(n->shape, n->shape.reach);
        v.blowing = n->kind == SurgeKind::Breath ? s.blowing && v.age < v.seconds : v.age < v.seconds;
        v.mouth = n->flow.mouth;
        v.wide = n->flow.wide;
        v.seed = s.seed;
        v.shape = n->shape;
        out.push_back(v);
    }
}

SurgeSystem::Saved SurgeSystem::save() const {
    Saved out;
    out.next = next_;
    for (const Surge& s : surges_) {
        out.surges.push_back(Saved::One{s, s.stream.save()});
    }
    return out;
}

void SurgeSystem::restore(const Saved& saved) {
    next_ = std::max(1u, saved.next);
    surges_.clear();
    for (const Saved::One& one : saved.surges) {
        const SurgeNumbers* n = numbers(one.surge.ability);
        if (n == nullptr) {
            continue;
        }
        surges_.push_back(one.surge);
        surges_.back().stream.restore(n->flow, one.stream);
    }
}

void SurgeSystem::hashState(StateHasher& h) const {
    if (surges_.empty()) {
        return;
    }
    h.add(static_cast<uint64_t>(next_));
    for (const Surge& s : surges_) {
        h.add(static_cast<uint64_t>(s.id));
        h.add(static_cast<uint64_t>(entt::to_integral(s.caster)));
        for (const float v : {s.x, s.y, s.z, s.dx, s.dy, s.dz}) {
            h.add(v);
        }
        h.add(s.age);
        h.add(s.flung);
        h.add(static_cast<uint64_t>(s.seed));
        h.add(static_cast<uint64_t>(s.done.size()));
        for (const Surge::Dose& d : s.doses) {
            h.add(static_cast<uint64_t>(entt::to_integral(d.thing)));
            h.add(d.parcels);
            h.add(d.dealt);
        }
        h.add(static_cast<uint64_t>(s.stream.parcels().size()));
        for (const cold::Parcel& p : s.stream.parcels()) {
            h.add(p.at.x);
            h.add(p.at.y);
            h.add(p.at.z);
        }
    }
}

}  // namespace colony
