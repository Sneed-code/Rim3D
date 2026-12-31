// Crushing wave: docs/design/abilities.md "Crushing wave".
#include "ColonySim/Waves.h"

#include "ColonySim/BodyMass.h"
#include "ColonySim/BodyMotion.h"
#include "ColonySim/Clock.h"
#include "ColonySim/CityDamage.h"
#include "ColonySim/Combat.h"
#include "ColonySim/Cyclone.h"
#include "ColonySim/Events.h"
#include "ColonySim/Explosives.h"
#include "ColonySim/Fighters.h"
#include "ColonySim/Fire.h"
#include "ColonySim/Flung.h"
#include "ColonySim/Hash.h"
#include "ColonySim/Health.h"
#include "ColonySim/Holes.h"
#include "ColonySim/Map.h"
#include "ColonySim/Plants.h"
#include "ColonySim/Push.h"
#include "ColonySim/Random.h"
#include "ColonySim/Riding.h"
#include "ColonySim/Rifts.h"
#include "ColonySim/Spares.h"
#include "ColonySim/Things.h"
#include "ColonySim/Thrown.h"
#include "ColonySim/Water.h"
#include "ColonySim/Windows.h"

#include <algorithm>
#include <cmath>
#include <initializer_list>

namespace colony {

namespace {

constexpr float kWaveSteps = 30.0f;
constexpr float kWaveDt = 1.0f / kWaveSteps;
constexpr float kWaveRho = 1000.0f;     // kilograms a cubic metre
constexpr size_t kWaveMost = 3;         // at once: the oldest is gone for a fourth
constexpr int kWaveSurveys = 5;         // steps between looks at what stands where
constexpr int kWaveAgain = 12;          // steps before the water strikes the same one again
constexpr float kWaveWets = 0.02f;      // metres deep: from here on it wets the ground, and puts out what burns there...
constexpr float kWaveWalks = 0.10f;     // ...and from here on it pulls at the feet
constexpr float kWaveWall = 1.5f;       // metres: what stands at least so high the water doesn't go over
constexpr float kWaveStorey = 3.0f;    // metres: how high a wall is
constexpr int kWaveFlungMost = 60;      // loose things one takes along
constexpr float kWaveCarry = 9.0f;      // metres a second a loose thing starts off at, at most

float waveChance(uint64_t a, uint64_t salt) { return static_cast<float>(splitMix64(a ^ (salt * 0x9E3779B97F4A7C15ULL)) & 0xFFFFu) / 65535.0f; }

// The share of the water's speed a body of that weight (kilograms, as dense as `rho`) takes on in so many seconds: drag against weight.
float waveDrags(float kg, float rho, float depth, float speed, float seconds) {
    const float side = std::cbrt(std::max(0.02f, kg) / rho);
    const float in = std::clamp(depth / std::max(0.02f, side), 0.0f, 1.0f);
    const float k = 0.5f * kWaveRho * side * side * in * std::fabs(speed) * seconds / std::max(0.02f, kg);
    return k / (1.0f + k);
}

}  // namespace

WaveSystem::WaveSystem(Things& things, Map& map, CombatSystem& combat, HealthSystem& health, FlungSystem& flung, ThrowSystem& thrown, CycloneSystem& cyclones,
                       Fire& fire, Plants& plants, const DefDatabase& defs, const GameTime& time)
    : things_(things), map_(map), combat_(combat), health_(health), flung_(flung), thrown_(thrown), cyclones_(cyclones), fire_(fire), plants_(plants), defs_(defs),
      time_(time) {
    readNumbers(defs);
}

WaveNumbers WaveSystem::read(const Def& def, const DefDatabase& defs) {
    WaveNumbers n;
    const auto num = [&](const char* key, float value, float least, float most) {
        return std::clamp(static_cast<float>(def.number(key, static_cast<double>(value))), least, most);
    };
    n.shape.high = num("spell.wave.high", n.shape.high, 0.3f, 8.0f);
    n.shape.wide = num("spell.wave.wide", n.shape.wide, 2.0f, 16.0f);
    n.shape.front = num("spell.wave.front", n.shape.front, 0.8f, 6.0f);
    n.shape.back = num("spell.wave.back", n.shape.back, 1.0f, 10.0f);
    n.shape.speed = num("spell.wave.speed", n.shape.speed, 2.0f, 18.0f);
    n.shape.ahead = num("spell.wave.ahead", n.shape.ahead, 1.5f, 8.0f);
    n.shape.reach = num("spell.wave.reach", n.shape.reach, 4.0f, 26.0f);
    n.shape.rise = num("spell.wave.rears", n.shape.rise, 0.1f, 3.0f);
    n.shape.life = num("spell.life", n.shape.life, 4.0f, 60.0f);
    n.force = num("spell.wave.force", n.force, 0.0f, 20.0f);
    n.press = num("spell.wave.press", n.press, 0.0f, 1.0f);
    n.damage = num("spell.damage.1", n.damage, 0.0f, 1000.0f);
    n.penetration = num("spell.penetration", n.penetration, 0.0f, 2.0f);
    n.damageType = defs.idOf("DamageTypes", def.text("spell.damageDef", "Blunt"));
    n.dryGround = static_cast<int>(num("spell.wave.dryGround", static_cast<float>(n.dryGround), 60.0f, 200000.0f));
    n.dryPeople = static_cast<int>(num("spell.wave.dryPeople", static_cast<float>(n.dryPeople), 60.0f, 200000.0f));
    return n;
}

void WaveSystem::readNumbers(const TunedDefs& defs) {
    numbers_.clear();
    for (const DefId id : defs.idsOfKind("Abilities")) {
        const Def& def = defs.get(id);
        if (def.has("spell.wave")) {
            numbers_.emplace_back(def.defName(), read(def, defs.all()));
        }
    }
}

const WaveNumbers* WaveSystem::numbers(const std::string& ability) const {
    for (const auto& [name, n] : numbers_) {
        if (name == ability) {
            return &n;
        }
    }
    return nullptr;
}

void WaveSystem::tell(const char* what, const Wave& w, Entity target, float x, float y, float z, float amount) {
    const DefId def = defs_.idOf("Abilities", w.ability);
    if (events_ == nullptr || !def.valid()) {
        return;
    }
    Event e;
    e.type = EventType::Spell;
    e.thing = w.caster;
    e.target = target;
    e.def = def;
    e.x = x;
    e.y = y;
    e.z = z;
    e.cell = CellPos{static_cast<int>(std::floor(x)), static_cast<int>(std::floor(y)), w.level};
    e.amount = amount;
    e.message = what;
    events_->push_back(std::move(e));
}

void WaveSystem::survey(Wave& w) const {
    wave::Field& f = w.water;
    const auto roofBy = [&](CellPos c) {
        for (int k = 0; k < 9; ++k) {
            const CellPos q{c.x + k % 3 - 1, c.y + k / 3 - 1, c.level};
            if (map_.inBounds(q) && map_.roof(q) != Roof::None) {
                return true;
            }
        }
        return false;
    };
    for (int iy = 0; iy < wave::kSide; ++iy) {
        for (int ix = 0; ix < wave::kSide; ++ix) {
            const size_t i = wave::Field::at(ix, iy);
            const float x = f.middleX(ix), y = f.middleY(iy);
            const CellPos c{static_cast<int>(std::floor(x)), static_cast<int>(std::floor(y)), w.level};
            if (!map_.inBounds(c)) {
                f.ground[i] = wave::Away;
                f.bed[i] = 0.0f;
                continue;
            }
            const Terrain t = map_.terrain(c);
            f.bed[i] = map_.heightAt(x, y, w.level);
            uint8_t ground = wave::Open;
            if (t == Terrain::Rock) {
                ground = wave::Wall;
            } else if (t == Terrain::Air) {
                ground = wave::Away;
            } else if (const Entity b = map_.buildingAt(c); b != kNoEntity) {
                const float tall = 0.1f * static_cast<float>(map_.obstacleDm(c));
                const Passage p = map_.passage(c);
                const bool high = p == Passage::Door ? tall > 0.0f : p == Passage::Blocked && tall >= kWaveWall;
                if (high && (p == Passage::Door || roofBy(c))) {
                    ground = wave::Wall;
                } else if (p == Passage::Blocked) {
                    f.bed[i] += tall;  // over sandbags and tables it goes, and over the top of a wall without a roof what piles up higher than it
                }
            } else if (const float deep = map_.waterDepthAt(x, y, w.level); deep > 0.3f) {
                ground = wave::Water;
                f.bed[i] += deep;
            }
            f.ground[i] = ground;
        }
    }
}

uint32_t WaveSystem::start(Entity caster, const std::string& ability, float x, float y, float dx, float dy, int level) {
    const WaveNumbers* n = numbers(ability);
    if (n == nullptr || !std::isfinite(x + y + dx + dy)) {
        return 0;
    }
    if (waves_.size() >= kWaveMost) {
        waves_.erase(waves_.begin());
    }
    Wave w;
    w.id = next_++;
    w.caster = caster;
    w.ability = ability;
    w.level = level;
    w.x = x;
    w.y = y;
    w.dx = dx;
    w.dy = dy;
    // The square lies so that the way it goes fits in, its cells on the map's.
    const float half = 0.5f * wave::kCell * static_cast<float>(wave::kSide);
    const float on = std::min(half - 3.0f, 0.5f * (n->shape.reach + n->shape.ahead));
    w.water.clear(std::floor(x + dx * on - half), std::floor(y + dy * on - half));
    survey(w);
    // It wells up on this side of whatever stands there.
    const float wells = n->shape.ahead + std::max(n->shape.back, 0.5f * n->shape.wide) + 2.0f;
    const int h = static_cast<int>(std::ceil(wells)) + 1;
    std::vector<uint8_t> open;
    spreadOpen(map_, x, y, level, wells, h, open);
    const int wide = 2 * h + 1;
    for (int iy = 0; iy < wave::kSide; ++iy) {
        for (int ix = 0; ix < wave::kSide; ++ix) {
            const float px = w.water.middleX(ix), py = w.water.middleY(iy);
            const int cx = static_cast<int>(std::floor(px)) - static_cast<int>(std::floor(x)) + h;
            const int cy = static_cast<int>(std::floor(py)) - static_cast<int>(std::floor(y)) + h;
            const bool in = cx >= 0 && cy >= 0 && cx < wide && cy < wide && open[static_cast<size_t>(cy * wide + cx)] != 0;
            const bool before = (px - x) * dx + (py - y) * dy > 0.7f;  // not behind its caster nor over them
            w.water.source[wave::Field::at(ix, iy)] = in && before ? 1 : 0;
        }
    }
    const float cx = x + dx * n->shape.ahead, cy = y + dy * n->shape.ahead;
    tell("rise", w, kNoEntity, cx, cy, map_.heightAt(cx, cy, Map::footLevel(level)) + 0.5f * n->shape.high, n->shape.high);
    const uint32_t id = w.id;
    waves_.push_back(std::move(w));
    return id;
}

void WaveSystem::drench(Entity pawn, int64_t until) {
    auto at = std::lower_bound(drenched_.begin(), drenched_.end(), pawn, [](const Drenched& d, Entity e) { return d.thing < e; });
    if (at == drenched_.end() || at->thing != pawn) {
        at = drenched_.insert(at, Drenched{pawn, until});
    }
    at->until = std::max(at->until, until);
}

// Whoever is in it: thrown, driven or carried along, by what the water that meets them weighs.
void WaveSystem::people(Wave& w, const WaveNumbers& n, Rng& rng) {
    entt::registry& reg = things_.registry();
    struct Met {
        Entity thing;
        float depth, vx, vy;
    };
    std::vector<Met> met;
    for (const auto [e, at, posture] : reg.view<const Position, const Posture>().each()) {
        (void)posture;
        Met m{e, 0.0f, 0.0f, 0.0f};
        if (at.level == w.level && things_.spawned(e) && w.water.sample(at.x, at.y, m.depth, m.vx, m.vy) && m.depth > kWaveWets) {
            met.push_back(m);
        }
    }
    std::sort(met.begin(), met.end(), [](const Met& a, const Met& b) { return a.thing < b.thing; });
    const Entity by = things_.exists(w.caster) ? w.caster : kNoEntity;
    for (const Met& m : met) {
        const Entity e = m.thing;
        if (!reg.valid(e) || !reg.all_of<Position>(e)) {
            continue;
        }
        const Position at = reg.get<Position>(e);
        const float kg = push_ != nullptr ? push_->massOf(e) : bodyMassKg(defs_.get(reg.get<Thing>(e).def));
        const float size = std::cbrt(kg / 75.0f);
        const float bed = map_.heightAt(at.x, at.y, at.level);
        const float speed = std::hypot(m.vx, m.vy);
        Thrown* flies = reg.try_get<Thrown>(e);
        const float up = flies != nullptr ? flies->z - bed - 0.3f * size : combat_.liftOf(e);
        if (up > m.depth) {
            continue;  // over it
        }
        drench(e, time_.seconds + n.dryPeople);
        if (m.depth > 0.3f * std::min(1.0f, size)) {
            fire_.putOutPawn(e);
        }
        if (e == w.caster || reg.any_of<Held>(e) || (spares_ != nullptr && (*spares_)(w.caster, e))) {
            continue;
        }
        if (flies != nullptr) {
            const float rx = m.vx - flies->vx * kWaveSteps, ry = m.vy - flies->vy * kWaveSteps;
            const float k = waveDrags(kg, 1000.0f, m.depth - std::max(0.0f, up), std::hypot(rx, ry), kWaveDt) * std::min(1.0f, n.force);
            flies->vx += rx * k * kWaveDt;
            flies->vy += ry * k * kWaveDt;
            if (m.depth > 0.5f * size) {
                flies->vz += (0.8f * kWaveDt - flies->vz) * 0.22f;  // it bears them up
            }
            if (speed > 1.0f) {
                flies->still = 0;
            }
            continue;
        }
        if (m.depth < kWaveWalks || speed < 0.4f) {
            continue;
        }
        auto s = std::lower_bound(w.struck.begin(), w.struck.end(), e, [](const Wave::Struck& a, Entity b) { return a.thing < b; });
        if (s == w.struck.end() || s->thing != e) {
            Wave::Struck fresh;
            fresh.thing = e;
            s = w.struck.insert(s, fresh);
        }
        if (w.age < s->next) {
            continue;
        }
        s->next = w.age + kWaveAgain;
        const float wx = m.vx / speed, wy = m.vy / speed;
        const Health* h = reg.try_get<Health>(e);
        const bool lives = h != nullptr && !h->dead;
        const float full = std::clamp(speed * std::min(m.depth, 1.6f) / (0.9f * n.shape.speed * std::min(1.6f, n.shape.high)), 0.0f, 1.0f);
        if (lives && by != kNoEntity) {
            combat_.noteHurt(e, by);
        }
        if (lives && !s->hurt && full > 0.3f) {
            s->hurt = true;
            const float harm = n.damage * full;
            if (n.damageType.valid() && harm >= 0.5f) {
                HitFrom from;
                from.known = true;
                from.x = at.x - wx;
                from.y = at.y - wy;
                combat_.strikePawn(e, n.damageType, harm, n.penetration, rng, from);
            }
            tell("struck", w, e, at.x, at.y, bed + 0.5f * m.depth, full);
        }
        if (push_ == nullptr || !reg.valid(e) || !things_.spawned(e)) {
            continue;
        }
        if (lives && combat_.guards(e, at.x - wx, at.y - wy)) {
            continue;  // it parts on the guard they hold up against it (Martial.h)
        }
        // The water that meets them within a tenth of a second or so: as wide and as high as they stand in it.
        PushMover water;
        water.kg = kWaveRho * 0.5f * size * std::min(m.depth, 1.75f * size) * 0.7f * size;
        water.speed = speed;
        water.force = std::max(0.001f, n.force);
        const Posture& posture = reg.get<Posture>(e);
        const bool lies = posture.stance == Stance::Prone || push_->targetOf(e).lies;
        if (reg.all_of<Mount>(e)) {
            // On wheels, tracks or four legs with somebody on its back: it is shoved along on them.
            const PushResult r = push_->tryPawn(water, e);
            if (r.speed > push_->rules().shoveSpeed) {
                combat_.motion().push(e, wx, wy, std::min(4.0f, r.speed * static_cast<float>(kWaveAgain) * kWaveDt), kWaveAgain);
            }
            continue;
        }
        if (lies) {
            const float goes = std::min(push_->rules().throwMost, speed * waveDrags(kg, 1000.0f, m.depth, speed, 0.4f) * std::min(1.5f, n.force));
            if (goes > 1.2f) {
                thrown_.fling(e, wx * goes, wy * goes, 0.4f + 0.1f * goes, 0.3f, ThrowCause::Wind, by);
            }
            continue;
        }
        (void)push_->pawn(by, water, e, wx, wy);
    }
}

// What lies about goes along; what grows there breaks or bends.
void WaveSystem::loose(Wave& w, const WaveNumbers& n) {
    entt::registry& reg = things_.registry();
    const Entity by = things_.exists(w.caster) ? w.caster : kNoEntity;
    for (const FlungBody& seen : flung_.bodies()) {
        float depth = 0.0f, vx = 0.0f, vy = 0.0f;
        if (seen.held || seen.level != w.level || !w.water.sample(seen.x, seen.y, depth, vx, vy)) {
            continue;
        }
        const float under = map_.heightAt(seen.x, seen.y, seen.level) + depth - (seen.z - seen.hz);
        if (under <= 0.02f || (spares_ != nullptr && (*spares_)(w.caster, seen.thing))) {
            continue;
        }
        FlungBody& b = *flung_.find(seen.thing);
        const float rx = vx - b.vx, ry = vy - b.vy;
        const float volume = 8.0f * b.hx * b.hy * b.hz;
        const float rho = std::clamp(b.kg / std::max(1.0e-4f, volume), 60.0f, 6000.0f);
        const float k = waveDrags(b.kg, rho, under, std::hypot(rx, ry), kWaveDt);
        b.vx += rx * k;
        b.vy += ry * k;
        // As much of it as is under water weighs that much less.
        const float in = std::clamp(under / std::max(0.02f, 2.0f * b.hz), 0.0f, 1.0f);
        b.vz += std::min(1.6f, kWaveRho / rho) * in * wave::kG * kWaveDt;
        b.vz *= 1.0f - 0.12f * in;
        if (std::hypot(vx, vy) > 0.8f) {
            b.still = 0;
        }
    }
    int ix0 = 0, iy0 = 0, ix1 = 0, iy1 = 0;
    if (!w.water.wetBox(ix0, iy0, ix1, iy1)) {
        return;
    }
    for (int iy = iy0 & ~1; iy <= iy1; iy += 2) {
        for (int ix = ix0 & ~1; ix <= ix1; ix += 2) {
            const float x = w.water.x0 + static_cast<float>(ix) * wave::kCell + 0.5f, y = w.water.y0 + static_cast<float>(iy) * wave::kCell + 0.5f;
            float depth = 0.0f, vx = 0.0f, vy = 0.0f;
            if (!w.water.sample(x, y, depth, vx, vy) || depth < 0.05f) {
                continue;
            }
            const float speed = std::hypot(vx, vy);
            const CellPos c{static_cast<int>(std::floor(x)), static_cast<int>(std::floor(y)), w.level};
            if (speed < 1.2f || !map_.inBounds(c)) {
                continue;
            }
            const float wx = vx / speed, wy = vy / speed;
            const auto take = [&](Entity e) {
                if (w.flung >= kWaveFlungMost || !reg.valid(e) || flung_.find(e) != nullptr || !flung_.loose(e) || (spares_ != nullptr && (*spares_)(w.caster, e))) {
                    return;
                }
                const float goes = std::min(kWaveCarry, speed * waveDrags(std::max(0.05f, flung_.massKg(e)), 500.0f, depth, speed, 0.25f) * std::min(1.5f, n.force)) *
                                   (0.85f + 0.3f * waveChance(entt::to_integral(e), 3));
                if (goes >= flung_.rules().loose && flung_.fling(e, wx * goes, wy * goes, 0.3f + 0.15f * goes, by)) {
                    ++w.flung;
                }
            };
            const std::vector<Entity> items = things_.itemsAt(c);  // a copy: they go
            for (const Entity item : items) {
                take(item);
            }
            if (const Entity b = map_.buildingAt(c); b != kNoEntity) {
                take(b);
            }
            if (w.level == 0 && depth > 0.6f && plants_.has(c)) {
                float tx = 0.0f, ty = 0.0f, radius = 0.0f, height = 0.0f;
                if (plants_.trunkOf(c, tx, ty, radius, height) && 1.3f * n.force * speed > 7.0f + 70.0f * radius) {
                    combat_.hurtPlant(c, plants_.maxHitPoints(c), tx - wx, ty - wy);  // young trees snap; grown ones stand in it
                }
            }
        }
    }
}

// Water presses on what stands in it and rams what stands in its way. True when something gave.
bool WaveSystem::built(Wave& w, const WaveNumbers& n) {
    entt::registry& reg = things_.registry();
    wave::Field& f = w.water;
    int ix0 = 0, iy0 = 0, ix1 = 0, iy1 = 0;
    if (n.press <= 0.0f || (spares_ != nullptr && spares_->buildings(w.caster)) || !f.wetBox(ix0, iy0, ix1, iy1)) {
        return false;
    }
    struct Press {
        Entity thing;
        float pascals, wx, wy;
    };
    std::vector<Press> on;
    // The big city's own pieces (docs/design/city-breaking.md): two of the spots it presses on, five steps apart, never the same two.
    struct CityPress {
        float x, y, depth, pascals, wx, wy;
    };
    std::vector<CityPress> onCity;
    const bool cityBeat = w.level == 0 && combat_.cityHits().press && time_.steps % 5 == 0;
    const auto press = [&](int ix, int iy, float depth, float ram, float wx, float wy) {
        const CellPos c{static_cast<int>(std::floor(f.middleX(ix))), static_cast<int>(std::floor(f.middleY(iy))), w.level};
        const Entity b = map_.inBounds(c) ? map_.buildingAt(c) : kNoEntity;
        const bool city = b == kNoEntity && cityBeat && combat_.cityHits().breakable(c);
        if (b == kNoEntity && !city) {
            return;
        }
        // Its head: how deep it stands, over the height of a wall, and how high its speed would carry it. A shallow sheet only presses on
        // the foot of it.
        const float head = depth - 0.5f * std::min(depth, kWaveStorey) + 0.5f * ram * ram / wave::kG;
        const float pascals = kWaveRho * wave::kG * head * std::min(1.0f, depth / 1.0f);
        if (city) {
            onCity.push_back({f.middleX(ix), f.middleY(iy), depth, pascals, wx, wy});
            return;
        }
        for (Press& p : on) {
            if (p.thing == b) {
                if (pascals > p.pascals) {
                    p = Press{b, pascals, wx, wy};
                }
                return;
            }
        }
        on.push_back(Press{b, pascals, wx, wy});
    };
    for (int iy = iy0; iy <= iy1; ++iy) {
        for (int ix = ix0; ix <= ix1; ++ix) {
            const size_t i = wave::Field::at(ix, iy);
            const float depth = f.h[i];
            if (depth < 0.25f) {
                continue;
            }
            const float vx = f.mx[i] / depth, vy = f.my[i] / depth;
            const float v = std::hypot(vx, vy);
            press(ix, iy, depth, v, v > 0.1f ? vx / v : w.dx, v > 0.1f ? vy / v : w.dy);
            for (const auto& [ox, oy] : {std::pair<int, int>{1, 0}, {-1, 0}, {0, 1}, {0, -1}}) {
                const int jx = ix + ox, jy = iy + oy;
                if (jx >= 0 && jy >= 0 && jx < wave::kSide && jy < wave::kSide &&
                    (f.ground[wave::Field::at(jx, jy)] == wave::Wall || f.bed[wave::Field::at(jx, jy)] - f.bed[i] > 0.5f)) {
                    const float ox1 = static_cast<float>(ox), oy1 = static_cast<float>(oy);
                    press(jx, jy, depth, std::max(0.0f, vx * ox1 + vy * oy1), ox1, oy1);
                }
            }
        }
    }
    std::sort(on.begin(), on.end(), [](const Press& a, const Press& b) { return a.thing < b.thing; });
    bool gave = false;
    for (uint32_t k = 0; k < 2 && !onCity.empty(); ++k) {
        const CityPress& p = onCity[(static_cast<size_t>(time_.steps / 5) * 2 + k) * 7919 % onCity.size()];
        const float floor = map_.heightAt(p.x, p.y, 0);
        gave = combat_.cityHits().press(p.x, p.y, 2.0f, kCityPerWall * n.press * n.force * p.pascals, p.wx, p.wy, floor, floor + p.depth, 3) > 0 || gave;
    }
    for (const Press& p : on) {
        const HitPoints* hp = reg.valid(p.thing) ? reg.try_get<HitPoints>(p.thing) : nullptr;
        if (hp == nullptr || !reg.all_of<Position, Thing>(p.thing) || flung_.loose(p.thing) || (spares_ != nullptr && (*spares_)(w.caster, p.thing))) {
            continue;
        }
        auto l = std::lower_bound(w.loads.begin(), w.loads.end(), p.thing, [](const Wave::Load& a, Entity b) { return a.thing < b; });
        const Position at = reg.get<Position>(p.thing);
        const float z = map_.heightAt(at.x, at.y, at.level);
        const bool fresh = l == w.loads.end() || l->thing != p.thing;
        if (fresh) {
            Wave::Load first;
            first.thing = p.thing;
            l = w.loads.insert(l, first);
        }
        if (p.pascals < 1.1f * l->peak) {
            continue;
        }
        if (l->peak < 20000.0f && p.pascals >= 20000.0f) {
            tell("slam", w, p.thing, at.x, at.y, z + 1.0f, p.pascals);
        }
        l->peak = p.pascals;
        // The same piece bears a little more or less than its neighbour (as in a storm, CycloneSystem::structures).
        const float can = cyclones_.bears(p.thing) * (0.88f + 0.24f * waveChance(entt::to_integral(p.thing), 1));
        const float strain = can > 0.0f ? n.press * n.force * p.pascals / can : 0.0f;
        if (strain > 1.0f) {
            const float share = std::min(1.0f, 0.35f + 1.3f * (strain - 1.0f));
            const int harm = share >= 1.0f ? hp->current : static_cast<int>((share - l->dealt) * static_cast<float>(hp->max));
            if (harm > 0) {
                l->dealt = share;
                Holes::note(reg, p.thing, at.x - 0.5f * p.wx, at.y - 0.5f * p.wy, z + 1.0f, hp->current, harm, HoleKind::Blow);
                gave = combat_.damageBuilding(p.thing, harm) || gave;
            }
        } else if (const Window* window = reg.try_get<Window>(p.thing); window != nullptr && !window->broken && strain > 0.3f + 0.2f * waveChance(entt::to_integral(p.thing), 2)) {
            combat_.breakWindow(p.thing, at.x - 2.0f * p.wx, at.y - 2.0f * p.wy, z + 1.5f);  // glass goes long before the wall round it
        }
    }
    return gave;
}

void WaveSystem::soak(Wave& w, const WaveNumbers& n) {
    int ix0 = 0, iy0 = 0, ix1 = 0, iy1 = 0;
    if (!w.water.wetBox(ix0, iy0, ix1, iy1)) {
        return;
    }
    const int64_t until = time_.seconds + n.dryGround;
    for (int iy = iy0; iy <= iy1; ++iy) {
        for (int ix = ix0; ix <= ix1; ++ix) {
            const size_t i = wave::Field::at(ix, iy);
            const uint8_t ground = w.water.ground[i];
            if (w.water.h[i] < kWaveWets || ground != wave::Open) {
                continue;
            }
            const CellPos c{static_cast<int>(std::floor(w.water.middleX(ix))), static_cast<int>(std::floor(w.water.middleY(iy))), w.level};
            if (fire_.burning(c)) {
                fire_.extinguish(c, 1000.0f, "doused");
            }
            int64_t& dry = soaked_[{c.level, map_.index(c)}];
            if (until > dry + 300) {  // not a new number each step
                dry = until;
                ++soakedChanges_;
            }
        }
    }
}

void WaveSystem::step(Rng& rng) {
    if (things_.stopped()) {
        return;
    }
    for (size_t i = 0; i < waves_.size();) {
        Wave w = std::move(waves_[i]);
        const WaveNumbers* n = numbers(w.ability);
        ++w.age;
        const float seconds = static_cast<float>(w.age) * kWaveDt;
        bool over = n == nullptr || !w.water.ready();
        if (!over) {
            if (w.age % kWaveSurveys == 0) {
                survey(w);
            }
            w.water.step(n->shape, wave::driveAt(n->shape, w.x, w.y, w.dx, w.dy, seconds), kWaveDt);
            soak(w, *n);
            loose(w, *n);
            people(w, *n, rng);
            if (built(w, *n)) {
                survey(w);  // it pours through
            }
            over = seconds > n->shape.life;
            if (over) {
                tell("gone", w, kNoEntity, w.x, w.y, map_.heightAt(w.x, w.y, Map::footLevel(w.level)), 0.0f);
            }
        }
        if (over) {
            waves_.erase(waves_.begin() + static_cast<std::ptrdiff_t>(i));
            continue;
        }
        waves_[i] = std::move(w);
        ++i;
    }
    if (time_.steps % 300 == 0 && !(soaked_.empty() && drenched_.empty())) {
        const size_t was = soaked_.size();
        std::erase_if(soaked_, [&](const auto& s) { return s.second <= time_.seconds; });
        soakedChanges_ += soaked_.size() != was ? 1 : 0;
        const entt::registry& reg = things_.registry();
        std::erase_if(drenched_, [&](const Drenched& d) { return d.until <= time_.seconds || !reg.valid(d.thing); });
    }
}

float WaveSystem::wetAt(CellPos cell) const {
    if (soaked_.empty() || !map_.inBounds(cell)) {
        return 0.0f;
    }
    const auto at = soaked_.find({cell.level, map_.index(cell)});
    const float dry = numbers_.empty() ? 14400.0f : static_cast<float>(numbers_.front().second.dryGround);
    return at == soaked_.end() ? 0.0f : std::clamp(static_cast<float>(at->second - time_.seconds) / dry, 0.0f, 1.0f);
}

float WaveSystem::wetOf(Entity pawn) const {
    const auto at = std::lower_bound(drenched_.begin(), drenched_.end(), pawn, [](const Drenched& d, Entity e) { return d.thing < e; });
    const float dry = numbers_.empty() ? 2400.0f : static_cast<float>(numbers_.front().second.dryPeople);
    return at == drenched_.end() || at->thing != pawn ? 0.0f : std::clamp(static_cast<float>(at->until - time_.seconds) / dry, 0.0f, 1.0f);
}

void WaveSystem::warn(std::vector<GrenadeDanger>& out) const {
    for (const Wave& w : waves_) {
        const WaveNumbers* n = numbers(w.ability);
        const wave::Pace p = n != nullptr ? wave::paceAt(n->shape, static_cast<float>(w.age) * kWaveDt) : wave::Pace{};
        if (n == nullptr || p.hold < 0.1f) {
            continue;
        }
        // Whoever sees it come gets out of its way to the side.
        GrenadeDanger d;
        d.thrower = w.caster;
        d.charged = true;
        d.mustSee = true;
        d.rushes = true;
        d.level = w.level;
        d.radius = 0.5f * n->shape.wide;
        d.age = w.age + 8;
        d.seeX = w.x + w.dx * (n->shape.ahead + p.at);
        d.seeY = w.y + w.dy * (n->shape.ahead + p.at);
        d.seeZ = map_.heightAt(d.seeX, d.seeY, w.level) + 0.7f * n->shape.high;
        for (const float before : {4.0f, 9.0f}) {
            if (p.at + before > n->shape.reach) {
                break;
            }
            d.x = d.seeX + w.dx * before;
            d.y = d.seeY + w.dy * before;
            d.z = map_.heightAt(d.x, d.y, w.level);
            d.stepsToBlast = std::max(1, static_cast<int>(before / n->shape.speed * kWaveSteps));
            out.push_back(d);
        }
    }
}

void WaveSystem::forget(Entity thing) {
    for (Wave& w : waves_) {
        if (w.caster == thing) {
            w.caster = kNoEntity;
        }
        std::erase_if(w.struck, [&](const Wave::Struck& s) { return s.thing == thing; });
        std::erase_if(w.loads, [&](const Wave::Load& l) { return l.thing == thing; });
    }
    std::erase_if(drenched_, [&](const Drenched& d) { return d.thing == thing; });
}

WaveSystem::Saved WaveSystem::save() const {
    Saved s;
    s.waves = waves_;
    for (const auto& [where, until] : soaked_) {
        s.soaked.push_back(Soaked{where.first, where.second, until});
    }
    s.drenched = drenched_;
    s.next = next_;
    return s;
}

void WaveSystem::restore(const Saved& saved) {
    waves_.clear();
    const entt::registry& reg = things_.registry();
    for (const Wave& w : saved.waves) {
        if (numbers(w.ability) != nullptr && w.water.ready()) {
            waves_.push_back(w);
        }
    }
    soaked_.clear();
    for (const Soaked& s : saved.soaked) {
        soaked_[{s.level, s.cell}] = s.until;
    }
    drenched_ = saved.drenched;
    std::erase_if(drenched_, [&](const Drenched& d) { return !reg.valid(d.thing) || !reg.all_of<Thing>(d.thing); });
    std::sort(drenched_.begin(), drenched_.end(), [](const Drenched& a, const Drenched& b) { return a.thing < b.thing; });
    ++soakedChanges_;
    next_ = std::max(1u, saved.next);
}

void WaveSystem::hashState(StateHasher& h) const {
    if (waves_.empty() && soaked_.empty() && drenched_.empty()) {
        return;
    }
    h.add(next_);
    for (const Wave& w : waves_) {
        h.add(w.id);
        h.add(static_cast<uint64_t>(entt::to_integral(w.caster)));
        h.add(w.level);
        h.add(w.age);
        h.add(w.flung);
        for (const float v : {w.x, w.y, w.dx, w.dy, w.water.x0, w.water.y0}) {
            h.add(v);
        }
        for (const Wave::Struck& s : w.struck) {
            h.add(static_cast<uint64_t>(entt::to_integral(s.thing)));
            h.add(s.next);
            h.add(s.hurt);
        }
        for (const Wave::Load& l : w.loads) {
            h.add(static_cast<uint64_t>(entt::to_integral(l.thing)));
            h.add(l.peak);
            h.add(l.dealt);
        }
        for (const std::vector<float>* v : {&w.water.h, &w.water.mx, &w.water.my}) {
            for (const float x : *v) {
                h.add(x);
            }
        }
    }
    for (const auto& [where, until] : soaked_) {
        h.add(where.first);
        h.add(where.second);
        h.add(until);
    }
    for (const Drenched& d : drenched_) {
        h.add(static_cast<uint64_t>(entt::to_integral(d.thing)));
        h.add(d.until);
    }
}

}  // namespace colony
