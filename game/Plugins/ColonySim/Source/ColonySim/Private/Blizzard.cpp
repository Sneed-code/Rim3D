// Blizzard: docs/design/abilities.md "Blizzard".
#include "ColonySim/Blizzard.h"

#include "ColonySim/Combat.h"
#include "ColonySim/Fire.h"
#include "ColonySim/Hash.h"
#include "ColonySim/Health.h"
#include "ColonySim/Map.h"
#include "ColonySim/Random.h"
#include "ColonySim/Rifts.h"
#include "ColonySim/Spares.h"
#include "ColonySim/Things.h"

namespace colony {

namespace {

constexpr size_t kBlizzardMost = 3;      // blowing at once: the oldest dies down for a fourth
constexpr int kBlizzardSpreads = 15;     // steps between looks at which doors stand open
constexpr float kBlizzardDouse = 0.15f;  // of a fire's size each of those takes
constexpr float kBlizzardHigh = 7.0f;    // metres to its cloud...
constexpr float kBlizzardLow = 2.5f;     // ...under a roof

}  // namespace

BlizzardSystem::BlizzardSystem(Things& things, Map& map, CombatSystem& combat, HealthSystem& health, Fire& fire, const DefDatabase& defs)
    : things_(things), map_(map), combat_(combat), health_(health), fire_(fire), defs_(defs) {
    readNumbers(defs);
}

void BlizzardSystem::readNumbers(const TunedDefs& defs) {
    numbers_.clear();
    for (const DefId id : defs.idsOfKind("Abilities")) {
        const Def& def = defs.get(id);
        if (!def.has("spell.blizzard")) {
            continue;
        }
        BlizzardNumbers n;
        const auto steps = [&](const char* key, int value) {
            return std::max(1, static_cast<int>(std::lround(def.number(key, static_cast<double>(value) / static_cast<double>(blizzard::kSteps)) * static_cast<double>(blizzard::kSteps))));
        };
        const auto num = [&](const char* key, float value) { return std::max(0.0f, static_cast<float>(def.number(key, static_cast<double>(value)))); };
        n.radius = std::clamp(num("spell.radius.1", n.radius), 1.0f, 20.0f);
        n.life = steps("spell.life", n.life);
        n.every = steps("spell.every", n.every);
        n.damage = num("spell.damage.1", n.damage);
        n.penetration = num("spell.penetration", n.penetration);
        n.machineShare = num("spell.machineShare", n.machineShare);
        n.thaw = steps("spell.blizzard.thaw", n.thaw);
        n.slowPerSecond = num("spell.blizzard.slowPerSecond", n.slowPerSecond);
        n.slowMost = std::min(0.95f, num("spell.blizzard.slowMost", n.slowMost));
        n.celsius = static_cast<float>(def.number("spell.blizzard.celsius", static_cast<double>(n.celsius)));
        n.damageType = defs.idOf("DamageTypes", def.text("spell.damageDef", "Frostbite"));
        numbers_.emplace_back(def.defName(), n);
    }
}

const BlizzardNumbers* BlizzardSystem::numbers(const std::string& ability) const {
    for (const auto& [name, n] : numbers_) {
        if (name == ability) {
            return &n;
        }
    }
    return nullptr;
}

const Chilled* BlizzardSystem::find(Entity thing) const {
    const auto at = std::lower_bound(chilled_.begin(), chilled_.end(), thing, [](const Chilled& c, Entity e) { return c.thing < e; });
    return at != chilled_.end() && at->thing == thing ? &*at : nullptr;
}

float BlizzardSystem::moveFactor(Entity pawn) const {
    const Chilled* c = chilled_.empty() ? nullptr : find(pawn);
    return c != nullptr ? 1.0f - c->slow : 1.0f;
}

bool BlizzardSystem::inside(const Blizzard& storm, float x, float y, int level, float up) const {
    const float dx = x - storm.x, dy = y - storm.y;
    if (level != storm.level || up > storm.high || dx * dx + dy * dy > storm.radius * storm.radius) {
        return false;
    }
    const int h = storm.half();
    const int wide = 2 * h + 1;
    const int ix = static_cast<int>(std::floor(x)) - static_cast<int>(std::floor(storm.x)) + h;
    const int iy = static_cast<int>(std::floor(y)) - static_cast<int>(std::floor(storm.y)) + h;
    return ix >= 0 && iy >= 0 && ix < wide && iy < wide && storm.cells.size() == static_cast<size_t>(wide * wide) && storm.cells[static_cast<size_t>(iy * wide + ix)] != 0;
}

float BlizzardSystem::airAt(CellPos cell, float air) const {
    for (const Blizzard& s : storms_) {
        if (s.blows() && inside(s, static_cast<float>(cell.x) + 0.5f, static_cast<float>(cell.y) + 0.5f, cell.level)) {
            const BlizzardNumbers* n = numbers(s.ability);
            air = std::min(air, n != nullptr ? n->celsius : air);
        }
    }
    return air;
}

void BlizzardSystem::tell(const char* what, const Blizzard& storm, Entity target, float x, float y, float z, float amount) {
    const DefId def = defs_.idOf("Abilities", storm.ability);
    if (events_ == nullptr || !def.valid()) {
        return;
    }
    Event e;
    e.type = EventType::Spell;
    e.thing = storm.caster;
    e.target = target;
    e.def = def;
    e.x = x;
    e.y = y;
    e.z = z;
    e.cell = CellPos{static_cast<int>(std::floor(x)), static_cast<int>(std::floor(y)), storm.level};
    e.amount = amount;
    e.message = what;
    events_->push_back(std::move(e));
}

void BlizzardSystem::open(Entity caster, const std::string& ability, float x, float y, float z, int level, uint32_t seed) {
    const BlizzardNumbers* n = numbers(ability);
    if (n == nullptr) {
        return;
    }
    if (std::count_if(storms_.begin(), storms_.end(), [](const Blizzard& s) { return s.blows(); }) >= static_cast<std::ptrdiff_t>(kBlizzardMost)) {
        for (Blizzard& s : storms_) {
            if (s.blows()) {
                s.age = s.life;
                tell("close", s, kNoEntity, s.x, s.y, s.z, s.radius);
                break;
            }
        }
    }
    Blizzard s;
    s.id = next_++;
    s.caster = caster;
    s.ability = ability;
    s.x = x;
    s.y = y;
    s.z = z;
    s.level = level;
    s.radius = n->radius;
    s.life = n->life;
    s.thaw = n->thaw;
    s.seed = seed;
    const CellPos cell{static_cast<int>(std::floor(x)), static_cast<int>(std::floor(y)), level};
    s.high = map_.inBounds(cell) && map_.roof(cell) != Roof::None ? kBlizzardLow : kBlizzardHigh;
    spreadOpen(map_, s.x, s.y, s.level, s.radius, s.half(), s.cells);
    tell("open", s, kNoEntity, x, y, z, s.radius);
    storms_.push_back(std::move(s));
}

void BlizzardSystem::blow(Blizzard& storm, const BlizzardNumbers& n, Rng& rng) {
    const entt::registry& reg = things_.registry();
    if (storm.age % kBlizzardSpreads == 0) {
        spreadOpen(map_, storm.x, storm.y, storm.level, storm.radius, storm.half(), storm.cells);
        const int h = storm.half();
        for (int dy = -h; dy <= h; ++dy) {
            for (int dx = -h; dx <= h; ++dx) {
                const CellPos c{static_cast<int>(std::floor(storm.x)) + dx, static_cast<int>(std::floor(storm.y)) + dy, storm.level};
                if (inside(storm, static_cast<float>(c.x) + 0.5f, static_cast<float>(c.y) + 0.5f, c.level)) {
                    fire_.extinguish(c, kBlizzardDouse, "frozen");
                }
            }
        }
    }
    std::vector<Entity> in;
    for (const auto [pawn, thing, pos, health] : reg.view<const Thing, const Position, const Health>().each()) {
        if (thing.category == ThingCategory::Pawn && !health.dead && things_.spawned(pawn) && inside(storm, pos.x, pos.y, pos.level, combat_.liftOf(pawn))) {
            in.push_back(pawn);
        }
    }
    std::sort(in.begin(), in.end());
    const bool bites = storm.age % n.every == 0 && n.damageType.valid();
    for (const Entity pawn : in) {
        auto at = std::lower_bound(chilled_.begin(), chilled_.end(), pawn, [](const Chilled& c, Entity e) { return c.thing < e; });
        if (at == chilled_.end() || at->thing != pawn) {
            Chilled fresh;
            fresh.thing = pawn;
            at = chilled_.insert(at, fresh);
        }
        if (!at->inside) {  // two storms over one spot chill no faster than one
            at->inside = true;
            at->slow = std::max(at->slow, std::min(n.slowMost, at->slow + n.slowPerSecond / blizzard::kSteps));
            at->peak = at->slow;
        }
        if (!bites || pawn == storm.caster || (spares_ != nullptr && (*spares_)(storm.caster, pawn)) || !reg.valid(pawn) || reg.get<Health>(pawn).dead) {
            continue;
        }
        const Position spot = reg.get<Position>(pawn);
        const float amount = n.damage * (defs_.get(reg.get<Thing>(pawn).def).flag("race.mechanical") ? n.machineShare : 1.0f);
        if (storm.caster != kNoEntity && reg.valid(storm.caster)) {
            combat_.noteHurt(pawn, storm.caster);
        }
        combat_.strikePawn(pawn, n.damageType, amount, n.penetration, rng);
        tell("bite", storm, pawn, spot.x, spot.y, map_.heightAt(spot.x, spot.y, Map::footLevel(spot.level)) + 1.0f, amount);
    }
}

void BlizzardSystem::step(Rng& rng) {
    if ((storms_.empty() && chilled_.empty()) || things_.stopped()) {
        return;
    }
    for (Chilled& c : chilled_) {
        c.inside = false;
    }
    int thaw = 0;
    for (size_t i = 0; i < storms_.size();) {
        Blizzard& s = storms_[i];
        const BlizzardNumbers* n = numbers(s.ability);
        if (n == nullptr) {
            storms_.erase(storms_.begin() + static_cast<std::ptrdiff_t>(i));
            continue;
        }
        ++s.age;
        if (s.blows()) {
            blow(s, *n, rng);
        } else if (s.age == s.life) {
            tell("close", s, kNoEntity, s.x, s.y, s.z, s.radius);
        } else if (s.age >= s.life + s.thaw) {
            storms_.erase(storms_.begin() + static_cast<std::ptrdiff_t>(i));
            continue;
        }
        ++i;
    }
    for (const auto& [name, n] : numbers_) {
        thaw = std::max(thaw, n.thaw);
    }
    const entt::registry& reg = things_.registry();
    for (Chilled& c : chilled_) {
        if (!c.inside) {
            c.slow -= c.peak / static_cast<float>(std::max(1, thaw));
        }
    }
    chilled_.erase(std::remove_if(chilled_.begin(), chilled_.end(), [&](const Chilled& c) { return c.slow <= 1.0e-5f || !reg.valid(c.thing) || !reg.all_of<Thing>(c.thing); }), chilled_.end());
}

void BlizzardSystem::forget(Entity thing) {
    chilled_.erase(std::remove_if(chilled_.begin(), chilled_.end(), [&](const Chilled& c) { return c.thing == thing; }), chilled_.end());
    for (Blizzard& s : storms_) {
        if (s.caster == thing) {
            s.caster = kNoEntity;
        }
    }
}

void BlizzardSystem::restore(const Saved& saved) {
    storms_.clear();
    chilled_.clear();
    const entt::registry& reg = things_.registry();
    for (const Blizzard& s : saved.storms) {
        if (numbers(s.ability) != nullptr) {
            storms_.push_back(s);
        }
    }
    for (const Chilled& c : saved.chilled) {
        if (reg.valid(c.thing) && reg.all_of<Thing>(c.thing)) {
            chilled_.push_back(c);
        }
    }
    std::sort(storms_.begin(), storms_.end(), [](const Blizzard& a, const Blizzard& b) { return a.id < b.id; });
    std::sort(chilled_.begin(), chilled_.end(), [](const Chilled& a, const Chilled& b) { return a.thing < b.thing; });
    next_ = std::max(1u, saved.next);
}

void BlizzardSystem::hashState(StateHasher& h) const {
    if (storms_.empty() && chilled_.empty()) {
        return;
    }
    h.add(next_);
    for (const Blizzard& s : storms_) {
        h.add(s.id);
        h.add(static_cast<uint64_t>(entt::to_integral(s.caster)));
        h.add(s.age);
        h.add(s.life);
        h.add(s.thaw);
        h.add(s.level);
        h.add(s.seed);
        for (const uint8_t c : s.cells) {
            h.add(static_cast<int>(c));
        }
        for (const float v : {s.x, s.y, s.z, s.radius, s.high}) {
            h.add(v);
        }
    }
    for (const Chilled& c : chilled_) {
        h.add(static_cast<uint64_t>(entt::to_integral(c.thing)));
        h.add(c.slow);
        h.add(c.peak);
    }
}

}  // namespace colony
