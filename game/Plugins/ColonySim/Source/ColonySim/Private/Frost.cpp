#include "ColonySim/Frost.h"

#include "ColonySim/BodyMass.h"
#include "ColonySim/BodyMotion.h"
#include "ColonySim/Combat.h"
#include "ColonySim/Fire.h"
#include "ColonySim/Flung.h"
#include "ColonySim/Hash.h"
#include "ColonySim/Health.h"
#include "ColonySim/Map.h"
#include "ColonySim/Things.h"

#include <algorithm>
#include <cmath>
#include <initializer_list>
#include <utility>

// Cone of cold, what it does: docs/design/abilities.md "Cone of cold".

namespace colony {

namespace {

constexpr float kFrostSteps = 30.0f;
constexpr float kFrostDt = 1.0f / kFrostSteps;
constexpr float kFrostCeiling = 2.9f;
constexpr float kFrostKg = 75.0f;
constexpr float kFrostHarm = 0.05f;      // hit points: less than that is no blow
constexpr int kFrostKeeps = 90;          // steps a spent blast's strikes are kept for the eye
constexpr size_t kFrostMost = 160;       // things in ice at once; more only cost time
constexpr int kFrostSweeps = 14;         // loose things one blast sends flying
constexpr float kFrostHigh = 1.6f;       // metres over the ground a parcel still touches what lies and burns there
constexpr int kFrostPushSteps = 14;

}  // namespace

FrostNumbers FrostSystem::read(const Def& def) {
    FrostNumbers n;
    const auto num = [&](const char* key, float& value) {
        value = std::max(0.0f, static_cast<float>(def.number((std::string("spell.cold.") + key).c_str(), static_cast<double>(value))));
    };
    num("reach", n.flow.reach);
    num("mouth", n.flow.mouth);
    num("wide", n.flow.wide);
    num("speed", n.flow.speed);
    num("seconds", n.flow.seconds);
    num("freezeLeast", n.freezeLeast);
    num("freezeMost", n.freezeMost);
    num("touch", n.touch);
    num("full", n.full);
    num("push", n.push);
    num("fling", n.fling);
    num("douse", n.douse);
    n.flow.parcels = std::clamp(static_cast<int>(def.number("spell.cold.parcels", n.flow.parcels)), 1, 2000);
    n.flow.reach = std::clamp(n.flow.reach, 0.5f, 60.0f);
    n.flow.speed = std::max(5.0f, n.flow.speed);
    n.full = std::max(n.touch + 0.1f, n.full);
    n.freezeMost = std::max(n.freezeLeast, n.freezeMost);
    return n;
}

FrostSystem::FrostSystem(Things& things, Map& map, CombatSystem& combat, HealthSystem& health, FlungSystem& flung, Fire& fire, const DefDatabase& defs)
    : things_(things), map_(map), combat_(combat), health_(health), flung_(flung), fire_(fire), defs_(defs) {
    for (const DefId id : defs.idsOfKind("Abilities")) {
        const Def& def = defs.get(id);
        if (def.has("spell.cold")) {
            numbers_.emplace_back(def.defName(), read(def));
        }
    }
}

const FrostNumbers* FrostSystem::numbers(const std::string& ability) const {
    for (const auto& [name, n] : numbers_) {
        if (name == ability) {
            return &n;
        }
    }
    return nullptr;
}

const Frozen* FrostSystem::find(Entity thing) const {
    const auto at = std::lower_bound(frozen_.begin(), frozen_.end(), thing, [](const Frozen& f, Entity e) { return f.thing < e; });
    return at != frozen_.end() && at->thing == thing && at->stepsLeft > 0 ? &*at : nullptr;
}

float FrostSystem::hitPoints(Entity thing) const {
    const entt::registry& reg = things_.registry();
    const Thing& t = reg.get<Thing>(thing);
    if (t.category != ThingCategory::Pawn) {
        const HitPoints* hp = reg.try_get<HitPoints>(thing);
        return hp != nullptr ? static_cast<float>(hp->current) : 0.0f;
    }
    float sum = 0.0f;
    const size_t parts = health_.bodyParts(t.def).size();
    for (size_t i = 0; i < parts; ++i) {
        sum += health_.partHitPoints(thing, static_cast<int>(i));
    }
    return sum;
}

// Where it is now, for the ice that breaks off it once it is gone. False: nowhere any more.
bool FrostSystem::place(Frozen& f) const {
    const entt::registry& reg = things_.registry();
    if (!reg.valid(f.thing) || !reg.all_of<Thing>(f.thing)) {
        return false;
    }
    if (const FlungBody* b = flung_.find(f.thing)) {
        f.x = b->x;
        f.y = b->y;
        f.z = b->z;
        return true;
    }
    const Position* at = reg.try_get<Position>(f.thing);
    if (at == nullptr) {
        return false;
    }
    f.x = at->x;
    f.y = at->y;
    f.z = map_.heightAt(at->x, at->y, Map::footLevel(at->level));
    float x = 0.0f, y = 0.0f, z = 0.0f;
    if (reg.get<Thing>(f.thing).category == ThingCategory::Pawn && combat_.aimPoint(f.thing, x, y, z)) {
        f.z = z;
    }
    return true;
}

uint32_t FrostSystem::blast(Entity caster, const std::string& ability, const cold::Vec& mouth, const cold::Vec& way, int level, uint64_t seed) {
    const FrostNumbers* n = numbers(ability);
    if (n == nullptr) {
        return 0;
    }
    ColdBlast b;
    b.id = nextBlast_++;
    b.caster = caster;
    b.ability = ability;
    b.stream = cold::Stream(n->flow, mouth, way, seed);
    b.level = level;
    blasts_.push_back(std::move(b));
    mouths_.push_back(mouth);
    return blasts_.back().id;
}

void FrostSystem::moveMouth(uint32_t id, const cold::Vec& mouth) {
    for (size_t i = 0; i < blasts_.size(); ++i) {
        if (blasts_[i].id == id) {
            mouths_[i] = mouth;
        }
    }
}

void FrostSystem::stop(uint32_t id) {
    for (ColdBlast& b : blasts_) {
        if (b.id == id) {
            b.blowing = false;
        }
    }
}

// A loose thing in the wind: its push is the same for all of a size, so what weighs little flies and what is heavy only stirs.
void FrostSystem::sweep(ColdBlast& b, Entity item, const cold::Vec& speed, const FrostNumbers& n) {
    if (b.flung >= kFrostSweeps || flung_.find(item) != nullptr || !flung_.loose(item)) {
        return;
    }
    const float kg = std::max(0.05f, flung_.massKg(item));
    const float fast = std::sqrt(speed.x * speed.x + speed.y * speed.y);
    const float goes = std::min({n.fling * std::pow(kg, -0.45f), 14.0f, fast * 0.6f});
    if (goes < flung_.rules().loose || fast < 1.0f) {
        return;
    }
    if (flung_.fling(item, speed.x / fast * goes, speed.y / fast * goes, 0.9f + 0.22f * goes, b.caster)) {
        ++b.flung;
    }
}

void FrostSystem::freeze(Frozen& f, const FrostNumbers& n) {
    const entt::registry& reg = things_.registry();
    const Thing& thing = reg.get<Thing>(f.thing);
    const bool pawn = thing.category == ThingCategory::Pawn;
    // More flesh or metal takes more cold: by its surface, not its weight.
    const float big = pawn ? std::clamp(std::pow(bodyMassKg(defs_.get(thing.def)) / kFrostKg, 0.6f), 0.35f, 6.0f) : 1.0f;
    if (f.dose < n.touch * big) {
        return;
    }
    const float share = std::clamp((f.dose / big - n.touch) / (n.full - n.touch), 0.0f, 1.0f);
    const int steps = std::max(1, static_cast<int>(std::lround((n.freezeLeast + (n.freezeMost - n.freezeLeast) * share) * kFrostSteps)));
    const bool fresh = f.stepsLeft <= 0;
    if (fresh) {
        f.health = hitPoints(f.thing);
        f.stepsMost = 0;
    }
    if (steps > f.stepsMost) {
        f.stepsLeft = fresh ? steps : f.stepsLeft + steps - f.stepsMost;
        f.stepsMost = steps;
    }
    if (pawn) {
        fire_.putOutPawn(f.thing);
        if (!f.pushed) {
            // The wind has them before the ice does: driven back along it, stiff as they are.
            f.pushed = true;
            const float metres = n.push * std::min(1.6f, std::sqrt(kFrostKg / std::max(20.0f, bodyMassKg(defs_.get(thing.def)))));
            if (metres > 0.12f && (f.wayX != 0.0f || f.wayY != 0.0f)) {
                combat_.motion().push(f.thing, f.wayX, f.wayY, metres, kFrostPushSteps);
            }
        }
    }
    const bool works = pawn || (thing.category == ThingCategory::Building && defs_.get(thing.def).has("turret"));
    if (works && stun_ && fresh) {
        stun_(f.thing, f.stepsLeft);
    } else if (works) {
        if (Stunned* s = things_.registry().try_get<Stunned>(f.thing)) {
            s->stepsLeft = std::max(s->stepsLeft, f.stepsLeft);
        }
    }
    if (fresh && events_ != nullptr) {
        place(f);
        Event e;
        e.type = EventType::Spell;
        e.target = f.thing;
        e.def = thing.def;
        e.x = f.x;
        e.y = f.y;
        e.z = f.z;
        e.cell = CellPos{static_cast<int>(std::floor(f.x)), static_cast<int>(std::floor(f.y)), 0};
        e.message = "frozen";
        events_->push_back(std::move(e));
    }
}

void FrostSystem::chill(Entity thing, float dose, const cold::Vec& way, const FrostNumbers& n) {
    const entt::registry& reg = things_.registry();
    if (!reg.valid(thing) || !reg.all_of<Thing>(thing)) {
        return;
    }
    if (const Health* h = reg.try_get<Health>(thing); h != nullptr && h->dead) {
        return;
    }
    auto at = std::lower_bound(frozen_.begin(), frozen_.end(), thing, [](const Frozen& f, Entity e) { return f.thing < e; });
    if (at == frozen_.end() || at->thing != thing) {
        if (frozen_.size() >= kFrostMost) {
            return;
        }
        Frozen f;
        f.thing = thing;
        f.seed = static_cast<uint32_t>(entt::to_integral(thing)) * 2654435761u + nextBlast_;
        f.wayX = way.x;
        f.wayY = way.y;
        f.wayZ = way.z;
        at = frozen_.insert(at, f);
    }
    at->dose += dose;
    freeze(*at, n);
}

void FrostSystem::touch(Entity thing, float parcels, const cold::Vec& way) {
    if (!numbers_.empty()) {
        chill(thing, parcels, way, numbers_.front().second);
    }
}

void FrostSystem::blow(ColdBlast& b, cold::Vec& mouth) {
    const FrostNumbers* n = numbers(b.ability);
    const entt::registry& reg = things_.registry();
    if (n == nullptr) {
        return;
    }
    // Only who could be in the way is looked at.
    std::vector<Entity> near;
    const cold::Vec start = b.stream.start();
    const float far = n->flow.reach + 4.0f;
    for (const auto [pawn, at, posture] : reg.view<const Position, const Posture>().each()) {
        (void)posture;
        if (pawn != b.caster && std::hypot(at.x - start.x, at.y - start.y) < far) {
            near.push_back(pawn);
        }
    }
    std::sort(near.begin(), near.end());
    const auto meets = [&](const cold::Vec& p, const cold::Vec& q, Entity last, cold::Met& met) {
        if (q.x < 0.0f || q.y < 0.0f || q.x >= static_cast<float>(map_.width()) || q.y >= static_cast<float>(map_.height())) {
            met.at = p;
            met.t = 0.0f;
            met.normal = cold::Vec{0.0f, 0.0f, 1.0f};
            return true;
        }
        const float dx = q.x - p.x, dy = q.y - p.y, dz = q.z - p.z;
        const float d = std::sqrt(dx * dx + dy * dy + dz * dz);
        if (d < 1.0e-5f) {
            return false;
        }
        const int level = map_.hasSkyLevel() ? map_.levelNear(p.x, p.y, p.z, b.level) : b.level;
        const TraceHit hit = combat_.trace(p.x, p.y, p.z, q.x, q.y, q.z, level, last, CellPos{-1, -1, 0}, true, nullptr, true, &near);
        float t = hit.kind != ProjectileHitKind::None ? hit.t : 2.0f;
        if (hit.kind != ProjectileHitKind::None) {
            met.thing = hit.thing;
            met.pawn = hit.kind == ProjectileHitKind::Pawn;
            met.at = cold::Vec{hit.x, hit.y, hit.z};
            if (met.pawn) {
                // Round, as a body is: off its middle line.
                const Position& at = reg.get<Position>(hit.thing);
                float nx = hit.x - at.x, ny = hit.y - at.y;
                const float l = std::hypot(nx, ny);
                met.normal = l > 0.02f ? cold::Vec{nx / l, ny / l, 0.0f} : cold::Vec{-dx / d, -dy / d, -dz / d};
            } else {
                TraceHit face = hit;
                face.cell.level = level;
                flungFace(map_, face, dx / d, dy / d, dz / d, met.normal.x, met.normal.y, met.normal.z);
            }
        }
        const auto flat = [&](float height, bool up) {
            const float s = std::abs(dz) > 1.0e-5f ? (height - p.z) / dz : 2.0f;
            if (s >= 0.0f && s <= 1.0f && s < t && (up ? dz > 0.0f : dz < 0.0f)) {
                t = s;
                met.thing = kNoEntity;
                met.pawn = false;
                met.at = cold::Vec{p.x + dx * s, p.y + dy * s, height};
                met.normal = cold::Vec{0.0f, 0.0f, up ? -1.0f : 1.0f};
            }
        };
        const CellPos cell{static_cast<int>(std::floor(p.x)), static_cast<int>(std::floor(p.y)), level};
        if (map_.inBounds(cell) && level != Map::kSkyLevel) {
            const float ground = map_.heightAt(p.x, p.y, level);
            if (map_.roof(cell) != Roof::None && p.z < ground + kFrostCeiling) {
                flat(ground + kFrostCeiling, true);
            }
            const float water = map_.waterDepthAt(p.x, p.y, level);
            if (water > 0.03f && p.z > ground + water) {
                flat(ground + water, false);
            }
        }
        float s = 1.0f;
        if (domes_ && domes_(p.x, p.y, p.z, q.x, q.y, q.z, b.caster, s) && s < t) {
            t = s;
            met.thing = kNoEntity;
            met.pawn = false;
            met.at = cold::Vec{p.x + dx * s, p.y + dy * s, p.z + dz * s};
            met.normal = cold::Vec{-dx / d, -dy / d, -dz / d};
        }
        met.t = std::min(1.0f, t);
        return t <= 1.0f;
    };
    struct Touch {
        CellPos cell;
        cold::Vec speed;
        int count = 0;
        float cold = 0.0f;
    };
    std::vector<Touch> touched;
    const auto passes = [&](const cold::Parcel& p, const cold::Vec& from) {
        const float d = std::sqrt((p.at.x - from.x) * (p.at.x - from.x) + (p.at.y - from.y) * (p.at.y - from.y));
        const int bits = std::max(1, static_cast<int>(std::ceil(d / 0.5f)));
        CellPos before{-1, -1, 0};
        for (int i = 0; i < bits; ++i) {
            const float s = (static_cast<float>(i) + 0.5f) / static_cast<float>(bits);
            const float x = from.x + (p.at.x - from.x) * s, y = from.y + (p.at.y - from.y) * s, z = from.z + (p.at.z - from.z) * s;
            const int level = map_.hasSkyLevel() ? map_.levelNear(x, y, z, b.level) : b.level;
            const CellPos c{static_cast<int>(std::floor(x)), static_cast<int>(std::floor(y)), level};
            if (c == before || !map_.inBounds(c) || z > map_.heightAt(x, y, level) + kFrostHigh) {
                continue;
            }
            before = c;
            auto at = std::find_if(touched.begin(), touched.end(), [&](const Touch& o) { return o.cell == c; });
            if (at == touched.end()) {
                touched.push_back(Touch{c, {}, 0, 0.0f});
                at = touched.end() - 1;
            }
            at->speed.x += p.speed.x;
            at->speed.y += p.speed.y;
            ++at->count;
            at->cold += p.cold;
        }
    };
    const size_t before = b.strikes.size();
    b.stream.step(kFrostDt, mouth, b.blowing, meets, b.strikes, passes);
    for (size_t i = before; i < b.strikes.size(); ++i) {
        const cold::Strike s = b.strikes[i];
        if (s.thing != kNoEntity) {
            chill(s.thing, s.cold, s.way, *n);
        }
    }
    std::sort(touched.begin(), touched.end(), [](const Touch& l, const Touch& r) {
        return l.cell.level != r.cell.level ? l.cell.level < r.cell.level : l.cell.y != r.cell.y ? l.cell.y < r.cell.y : l.cell.x < r.cell.x;
    });
    for (const Touch& t : touched) {
        if (fire_.burning(t.cell)) {
            fire_.extinguish(t.cell, n->douse * t.cold, "frozen");
        }
        const std::vector<Entity> items = things_.itemsAt(t.cell);  // a copy: they go flying
        const cold::Vec speed{t.speed.x / static_cast<float>(t.count), t.speed.y / static_cast<float>(t.count), 0.0f};
        const float l = std::max(0.01f, std::hypot(speed.x, speed.y));
        for (const Entity item : items) {
            chill(item, t.cold, cold::Vec{speed.x / l, speed.y / l, 0.0f}, *n);
            sweep(b, item, speed, *n);
        }
    }
}

void FrostSystem::crack(Frozen f, const char* what, float harm, size_t eventsBefore) {
    entt::registry& reg = things_.registry();
    if (reg.valid(f.thing)) {
        // Their own stun goes with the ice; a longer one from elsewhere stays.
        if (Stunned* s = reg.try_get<Stunned>(f.thing); s != nullptr && s->stepsLeft <= f.stepsLeft + 2) {
            s->stepsLeft = 1;
        }
    }
    if (events_ == nullptr) {
        return;
    }
    Event e;
    e.type = EventType::Spell;
    e.target = f.thing;
    if (reg.valid(f.thing) && reg.all_of<Thing>(f.thing)) {
        e.def = reg.get<Thing>(f.thing).def;
    }
    // Whose blow it was, so that the pieces fly the way it went.
    for (size_t i = std::min(eventsBefore, events_->size()); i < events_->size(); ++i) {
        const Event& o = (*events_)[i];
        if (o.target == f.thing && o.thing != f.thing && o.thing != kNoEntity && reg.valid(o.thing)) {
            e.thing = o.thing;
        }
    }
    e.x = f.x;
    e.y = f.y;
    e.z = f.z;
    e.cell = CellPos{static_cast<int>(std::floor(f.x)), static_cast<int>(std::floor(f.y)), 0};
    e.amount = harm;
    e.message = what;
    events_->push_back(std::move(e));
}

void FrostSystem::step(size_t eventsBefore) {
    // What was in ice before this step's blast: harm done to it this step breaks it.
    const entt::registry& reg = things_.registry();
    for (size_t i = 0; i < frozen_.size() && !things_.stopped();) {
        Frozen& f = frozen_[i];
        if (f.stepsLeft <= 0) {  // only chilled: it wears off
            f.dose -= 0.1f;
            if (f.dose <= 0.0f || !reg.valid(f.thing)) {
                frozen_.erase(frozen_.begin() + static_cast<std::ptrdiff_t>(i));
                continue;
            }
            ++i;
            continue;
        }
        const bool here = place(f);
        const Health* h = here ? reg.try_get<Health>(f.thing) : nullptr;
        const float now = here ? hitPoints(f.thing) : 0.0f;
        const float harm = f.health - now;
        const bool broke = !here || (h != nullptr && h->dead) || harm > kFrostHarm;
        if (broke || --f.stepsLeft <= 0) {
            const Frozen was = f;
            frozen_.erase(frozen_.begin() + static_cast<std::ptrdiff_t>(i));
            // Carried off or put away is no blow; destroyed is.
            const bool gone = !here && reg.valid(was.thing);
            crack(was, broke && !gone ? "shatter" : "thaw", std::max(0.0f, harm), eventsBefore);
            continue;
        }
        f.health = now;
        ++i;
    }
    for (size_t i = 0; i < blasts_.size();) {
        ColdBlast& b = blasts_[i];
        if (things_.still(b.caster)) {
            ++i;
            continue;
        }
        ++b.age;
        blow(b, mouths_[i]);
        if (b.stream.over() && b.age > kFrostKeeps) {
            blasts_.erase(blasts_.begin() + static_cast<std::ptrdiff_t>(i));
            mouths_.erase(mouths_.begin() + static_cast<std::ptrdiff_t>(i));
            continue;
        }
        ++i;
    }
}

void FrostSystem::forget(Entity thing) {
    frozen_.erase(std::remove_if(frozen_.begin(), frozen_.end(), [&](const Frozen& f) { return f.thing == thing; }), frozen_.end());
    for (ColdBlast& b : blasts_) {
        if (b.caster == thing) {
            b.caster = kNoEntity;
            b.blowing = false;
        }
    }
}

FrostSystem::Saved FrostSystem::save() const {
    Saved out;
    out.frozen = frozen_;
    out.nextBlast = nextBlast_;
    for (size_t i = 0; i < blasts_.size(); ++i) {
        const ColdBlast& b = blasts_[i];
        out.blasts.push_back(SavedBlast{b.id, b.caster, b.ability, b.stream.save(), mouths_[i], b.level, b.age, b.flung, b.blowing});
    }
    return out;
}

void FrostSystem::restore(const Saved& saved) {
    frozen_.clear();
    blasts_.clear();
    mouths_.clear();
    const entt::registry& reg = things_.registry();
    for (const Frozen& f : saved.frozen) {
        if (reg.valid(f.thing) && reg.all_of<Thing>(f.thing)) {
            frozen_.push_back(f);
        }
    }
    std::sort(frozen_.begin(), frozen_.end(), [](const Frozen& l, const Frozen& r) { return l.thing < r.thing; });
    for (const SavedBlast& s : saved.blasts) {
        if (const FrostNumbers* n = numbers(s.ability)) {
            ColdBlast b;
            b.id = s.id;
            b.caster = s.caster;
            b.ability = s.ability;
            b.stream.restore(n->flow, s.stream);
            b.level = s.level;
            b.age = s.age;
            b.flung = s.flung;
            b.blowing = s.blowing;
            blasts_.push_back(std::move(b));
            mouths_.push_back(s.mouth);
        }
    }
    nextBlast_ = std::max(1u, saved.nextBlast);
}

void FrostSystem::hashState(StateHasher& h) const {
    if (frozen_.empty() && blasts_.empty()) {
        return;
    }
    h.add(nextBlast_);
    for (const Frozen& f : frozen_) {
        h.add(static_cast<uint64_t>(entt::to_integral(f.thing)));
        h.add(f.stepsLeft);
        h.add(f.stepsMost);
        h.add(f.seed);
        h.add(f.pushed);
        for (const float v : {f.dose, f.wayX, f.wayY, f.wayZ, f.x, f.y, f.z, f.health}) {
            h.add(v);
        }
    }
    for (size_t i = 0; i < blasts_.size(); ++i) {
        const ColdBlast& b = blasts_[i];
        const cold::Stream::Saved s = b.stream.save();
        h.add(b.id);
        h.add(static_cast<uint64_t>(entt::to_integral(b.caster)));
        h.add(b.age);
        h.add(b.flung);
        h.add(b.blowing);
        h.add(s.out);
        h.add(s.seed);
        for (const float v : {s.age, s.way.x, s.way.y, s.way.z, mouths_[i].x, mouths_[i].y, mouths_[i].z}) {
            h.add(v);
        }
        for (const cold::Parcel& p : s.parcels) {
            for (const float v : {p.at.x, p.at.y, p.at.z, p.speed.x, p.speed.y, p.speed.z, p.cold}) {
                h.add(v);
            }
        }
    }
}

}  // namespace colony
