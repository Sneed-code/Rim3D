// Singularities: docs/design/abilities.md "Singularity".
#include "ColonySim/Gravity.h"

#include "ColonySim/BodyMass.h"
#include "ColonySim/Clock.h"
#include "ColonySim/CityDamage.h"
#include "ColonySim/Combat.h"
#include "ColonySim/Cyclone.h"
#include "ColonySim/Events.h"
#include "ColonySim/Explosives.h"
#include "ColonySim/Flung.h"
#include "ColonySim/Hash.h"
#include "ColonySim/Health.h"
#include "ColonySim/Holes.h"
#include "ColonySim/Map.h"
#include "ColonySim/Plants.h"
#include "ColonySim/Random.h"
#include "ColonySim/Riding.h"
#include "ColonySim/Rooms.h"
#include "ColonySim/Thrown.h"
#include "ColonySim/Windows.h"

#include <algorithm>
#include <cmath>
#include <string>
#include <utility>

namespace colony {

namespace {

constexpr int kWellMost = 4;       // at once
constexpr int kWellBeat = 10;      // steps between two looks at what stands
constexpr int kWellTakeBeat = 5;   // steps between two looks at what lies loose
constexpr int kWellPeopleBeat = 5;
constexpr float kWellDt = 1.0f / gravity::kStepsASecond;
constexpr float kWellEarth = 9.81f;
constexpr float kWellHigh = 2.4f;  // metres over the floor it hangs at...
constexpr float kWellLow = 1.7f;   // ...under a roof
constexpr float kWellPieceUp = 1.5f;  // the middle of a wall

uint64_t wellCell(CellPos c) {
    return (static_cast<uint64_t>(static_cast<uint32_t>(c.level)) << 48) ^ (static_cast<uint64_t>(static_cast<uint32_t>(c.y)) << 24) ^
           static_cast<uint64_t>(static_cast<uint32_t>(c.x));
}

// The most the pull does in the life of one: as it shuts.
float wellNow(const GravityWell& w) { return gravity::strength(w); }

}  // namespace

GravitySystem::GravitySystem(Things& things, Map& map, CombatSystem& combat, HealthSystem& health, FlungSystem& flung, ThrowSystem& thrown,
                             CycloneSystem& cyclones, Plants& plants, Rooms& rooms, const DefDatabase& defs, const GameTime& time)
    : things_(things), map_(map), combat_(combat), health_(health), flung_(flung), thrown_(thrown), cyclones_(cyclones), plants_(plants), rooms_(rooms),
      defs_(defs), time_(time) {
    readNumbers(defs);
}

void GravitySystem::readNumbers(const TunedDefs& defs) {
    rules_ = {};
    const Def* def = defs.find("Rules", "GravityRules");
    if (def == nullptr) {
        return;
    }
    const auto num = [&](const char* name, float& value) { value = std::max(0.0f, static_cast<float>(def->number(name, static_cast<double>(value)))); };
    const auto whole = [&](const char* name, int& value) { value = std::max(0, static_cast<int>(def->number(name, value))); };
    num("friction", rules_.friction);
    num("fullKg", rules_.fullKg);
    num("standMost", rules_.standMost);
    num("crouchFactor", rules_.crouchFactor);
    num("proneFactor", rules_.proneFactor);
    num("slowFrom", rules_.slowFrom);
    num("slowMost", rules_.slowMost);
    num("topSpeed", rules_.topSpeed);
    num("crushReach", rules_.crushReach);
    num("crush", rules_.crush);
    whole("crushEvery", rules_.crushEvery);
    rules_.crushEvery = std::max(1, rules_.crushEvery);
    num("letGo", rules_.letGo);
    num("letGoReach", rules_.letGoReach);
    num("load", rules_.load);
    num("roofLoad", rules_.roofLoad);
    num("hurtLeast", rules_.hurtLeast);
    num("hurtPerExcess", rules_.hurtPerExcess);
    num("treeHold", rules_.treeHold);
    num("treePerRadius", rules_.treePerRadius);
    num("cropHold", rules_.cropHold);
    whole("breaks", rules_.breaks);
    whole("roofs", rules_.roofs);
    whole("trees", rules_.trees);
    whole("takes", rules_.takes);
    whole("flying", rules_.flying);
    num("limberWood", rules_.limberWood);
    num("limberMetal", rules_.limberMetal);
    num("limberStone", rules_.limberStone);
}

float GravitySystem::chance(uint64_t a, uint64_t salt) const {
    return static_cast<float>(splitMix64(a ^ (salt * 0x9E3779B97F4A7C15ULL)) & 0xFFFFu) / 65535.0f;
}

void GravitySystem::tell(const char* what, const GravityWell& w, float amount) const {
    if (events_ == nullptr) {
        return;
    }
    Event e;
    e.type = EventType::Spell;
    e.thing = w.caster;
    e.def = defs_.idOf("Abilities", "Singularity");
    e.x = w.x;
    e.y = w.y;
    e.z = w.z;
    e.cell = CellPos{static_cast<int>(std::floor(w.x)), static_cast<int>(std::floor(w.y)), w.level};
    e.amount = amount;
    e.message = what;
    events_->push_back(std::move(e));
}

uint32_t GravitySystem::open(GravityWell w) {
    const CellPos cell{static_cast<int>(std::floor(w.x)), static_cast<int>(std::floor(w.y)), w.level};
    if (static_cast<int>(wells_.size()) >= kWellMost || !std::isfinite(w.x + w.y + w.reach + w.peak + w.core) || !map_.inBounds(cell)) {
        return 0;
    }
    w.reach = std::clamp(w.reach, 3.0f, 30.0f);
    w.peak = std::clamp(w.peak, 5.0f, 120.0f);
    w.core = std::clamp(w.core, 0.1f, 2.0f);
    w.life = std::max(30, w.life);
    w.age = 0;
    w.floor = map_.heightAt(w.x, w.y, w.level);
    w.z = w.floor + (map_.roof(cell) != Roof::None ? kWellLow : kWellHigh);
    w.spin = (splitMix64(w.seed) & 1u) != 0 ? 1.0f : -1.0f;
    w.id = next_++;
    wells_.push_back(w);
    tell("open", w, w.reach);
    return w.id;
}

bool GravitySystem::shut(uint32_t id) {
    for (GravityWell& w : wells_) {
        if (w.id == id) {
            w.life = std::min(w.life, w.age + static_cast<int>(gravity::kShuts * gravity::kStepsASecond));
            return true;
        }
    }
    return false;
}

bool GravitySystem::near(float x, float y, float more) const {
    return std::any_of(wells_.begin(), wells_.end(), [&](const GravityWell& w) {
        const float dx = x - w.x, dy = y - w.y, r = w.reach + more;
        return dx * dx + dy * dy < r * r;
    });
}

GravityPull GravitySystem::pullAt(float x, float y, float z, Entity on) const {
    GravityPull all;
    for (const GravityWell& w : wells_) {
        if (on != kNoEntity && w.caster == on) {
            continue;
        }
        const GravityPull p = gravity::pullAt(w, x, y, z);
        all.x += p.x;
        all.y += p.y;
        all.z += p.z;
    }
    return all;
}

float GravitySystem::middleOf(Entity pawn) const {
    const entt::registry& reg = things_.registry();
    const Position& at = reg.get<Position>(pawn);
    const Posture* posture = reg.try_get<Posture>(pawn);
    return map_.heightAt(at.x, at.y, at.level) + (posture != nullptr && posture->stance == Stance::Prone ? 0.3f : 0.9f);
}

float GravitySystem::strainOf(Entity building) const {
    const entt::registry& reg = things_.registry();
    if (wells_.empty() || !reg.valid(building) || !reg.all_of<Footprint, Position, HitPoints, Thing>(building)) {
        return 0.0f;
    }
    const Position& at = reg.get<Position>(building);
    if (!near(at.x, at.y)) {
        return 0.0f;
    }
    const Footprint& foot = reg.get<Footprint>(building);
    const CellRect rect = foot.rect();
    const bool tile = defs_.get(reg.get<Thing>(building).def).has("building.pitchedRoof");
    if (!tile && !foot.isDoor && map_.obstacleDm(CellPos{rect.minX, rect.minY, rect.level}) < 4) {
        return 0.0f;  // flat on the ground
    }
    // The same piece bears a little more or less than its neighbour.
    const float can = cyclones_.bears(building) * (0.88f + 0.24f * chance(entt::to_integral(building), 1));
    if (can <= 0.0f) {
        return 0.0f;
    }
    // Pulled at where it is nearest: a long wall isn't as far off as its middle.
    float worst = 0.0f;
    const float z = map_.heightAt(at.x, at.y, at.level) + kWellPieceUp;
    for (const GravityWell& w : wells_) {
        const float x = std::clamp(w.x, static_cast<float>(rect.minX) + 0.5f, static_cast<float>(rect.minX + rect.sizeX) - 0.5f);
        const float y = std::clamp(w.y, static_cast<float>(rect.minY) + 0.5f, static_cast<float>(rect.minY + rect.sizeY) - 0.5f);
        worst = std::max(worst, gravity::pullAt(w, x, y, z).size());
    }
    return worst * rules_.load / can;
}

float GravitySystem::strainOfRoof(CellPos c) const {
    if (wells_.empty() || !map_.inBounds(c) || map_.roof(c) == Roof::None) {
        return 0.0f;
    }
    const float x = static_cast<float>(c.x) + 0.5f, y = static_cast<float>(c.y) + 0.5f;
    if (!near(x, y)) {
        return 0.0f;
    }
    const float pull = pullAt(x, y, map_.heightAt(x, y, c.level) + Map::kLevelHeightM).size();
    const float can = cyclones_.roofBears(c) * (0.88f + 0.24f * chance(wellCell(c), 4));
    return can > 0.0f ? pull * rules_.roofLoad / can : 0.0f;
}

float GravitySystem::softOf(Entity building) const {
    const entt::registry& reg = things_.registry();
    if (!reg.valid(building) || !reg.all_of<Footprint, Position, HitPoints, Thing>(building)) {
        return 0.0f;
    }
    const Footprint& foot = reg.get<Footprint>(building);
    const CellRect rect = foot.rect();
    if (!foot.isDoor && !defs_.get(reg.get<Thing>(building).def).has("building.pitchedRoof") && map_.obstacleDm(CellPos{rect.minX, rect.minY, rect.level}) < 4) {
        return 0.0f;
    }
    const float can = cyclones_.bears(building);
    return can > 0.0f ? rules_.load / can : 0.0f;
}

float GravitySystem::softOfRoof(CellPos cell) const {
    if (!map_.inBounds(cell) || map_.roof(cell) == Roof::None) {
        return 0.0f;
    }
    const float can = cyclones_.roofBears(cell);
    return can > 0.0f ? rules_.roofLoad / can : 0.0f;
}

float GravitySystem::strainOfTree(CellPos cell) const {
    float x = 0.0f, y = 0.0f, radius = 0.0f, height = 0.0f;
    if (wells_.empty() || !map_.inBounds(cell) || !plants_.has(cell)) {
        return 0.0f;
    }
    const bool tree = plants_.trunkOf(cell, x, y, radius, height);
    if (!tree) {
        x = static_cast<float>(cell.x) + 0.5f;
        y = static_cast<float>(cell.y) + 0.5f;
    }
    // The part of the trunk that hangs beside it.
    const float up = tree ? std::min(0.6f * height, 2.5f) : 0.4f;
    const float can = (tree ? rules_.treeHold + rules_.treePerRadius * radius : rules_.cropHold) * (0.85f + 0.35f * chance(wellCell(cell), 5));
    return can > 0.0f ? pullAt(x, y, map_.heightAt(x, y, cell.level) + up).size() / can : 0.0f;
}

float GravitySystem::limberOf(Entity building) const {
    if (!things_.exists(building)) {
        return 0.0f;
    }
    switch (flung_.stuffOf(building)) {
        case FlungStuff::Stone: return rules_.limberStone;
        case FlungStuff::Metal: return rules_.limberMetal;
        default: return rules_.limberWood;
    }
}

float GravitySystem::moveFactor(Entity pawn) const {
    if (wells_.empty()) {
        return 1.0f;
    }
    const entt::registry& reg = things_.registry();
    const Position* at = reg.valid(pawn) ? reg.try_get<Position>(pawn) : nullptr;
    const Mover* mover = at != nullptr ? reg.try_get<Mover>(pawn) : nullptr;
    if (mover == nullptr || !near(at->x, at->y)) {
        return 1.0f;
    }
    const GravityPull p = pullAt(at->x, at->y, middleOf(pawn), pawn);
    const float flat = std::sqrt(p.x * p.x + p.y * p.y);
    if (flat <= rules_.slowFrom) {
        return 1.0f;
    }
    const float hard = std::min(1.0f, (flat - rules_.slowFrom) / std::max(0.5f, rules_.standMost - rules_.slowFrom));
    const float pace = std::sqrt(mover->vx * mover->vx + mover->vy * mover->vy);
    const float with = pace > 1.0e-4f ? (mover->vx * p.x + mover->vy * p.y) / (pace * flat) : 0.0f;  // -1 right away from it, 1 to it
    return 1.0f + hard * (with < 0.0f ? with : 0.4f * with) * rules_.slowMost;
}

void GravitySystem::warn(std::vector<GrenadeDanger>& out) const {
    for (const GravityWell& w : wells_) {
        GrenadeDanger d;
        d.x = w.x;
        d.y = w.y;
        d.z = w.floor;
        d.level = w.level;
        // As far as somebody can't keep their feet, and a few steps for good measure.
        d.radius = gravity::reachOf(w, rules_.standMost) + 2.0f;
        d.stepsToBlast = 45;
        d.age = 60;
        d.thrower = w.caster;
        d.charged = true;
        out.push_back(d);
    }
}

void GravitySystem::step(Rng& rng) {
    if (wells_.empty()) {
        return;
    }
    for (GravityWell& w : wells_) {
        ++w.age;
    }
    for (const GravityWell& w : wells_) {
        if (w.age >= w.life) {
            close(w);
        }
    }
    std::erase_if(wells_, [](const GravityWell& w) { return w.age >= w.life; });
    if (wells_.empty()) {
        return;
    }
    if (time_.steps % kWellPeopleBeat == 0) {
        people();
    }
    if (time_.steps % kWellTakeBeat == 2) {
        take(static_cast<int>(time_.steps / kWellTakeBeat));
    }
    carry();
    if (time_.steps % rules_.crushEvery == 0) {
        crush(rng);
    }
    if (time_.steps % kWellBeat == 4) {
        structures();
        roofs();
        plants();
    }
}

// Everything in the air near one falls to it.
void GravitySystem::carry() {
    entt::registry& reg = things_.registry();
    const auto cap = [&](float& vx, float& vy, float& vz) {
        const float v = std::sqrt(vx * vx + vy * vy + vz * vz);
        if (v > rules_.topSpeed) {
            const float k = rules_.topSpeed / v;
            vx *= k;
            vy *= k;
            vz *= k;
        }
    };
    for (const FlungBody& seen : flung_.bodies()) {
        if (seen.held || !near(seen.x, seen.y)) {
            continue;
        }
        FlungBody& b = *flung_.find(seen.thing);
        const float share = gravity::shareOf(b.kg, rules_.fullKg);
        for (const GravityWell& w : wells_) {
            gravity::draw(w, wellNow(w), share, b.x, b.y, b.z, kWellDt, b.vx, b.vy, b.vz);
        }
        const float pull = pullAt(b.x, b.y, b.z).size() * share;
        if (pull > rules_.friction * kWellEarth) {
            // It weighs less than it did: what holds a thing to the ground is a little less than what holds it anywhere else.
            const float under = map_.heightAt(b.x, b.y, b.level);
            if (b.z - under < 1.0f) {
                b.vz += 0.4f * kWellEarth * kWellDt;
            }
            b.still = 0;
        }
        cap(b.vx, b.vy, b.vz);
    }
    for (auto [pawn, t, at] : reg.view<Thrown, const Position>().each()) {
        if (!near(at.x, at.y)) {
            continue;
        }
        const float share = gravity::shareOf(std::max(1.0f, bodyMassKg(defs_.get(reg.get<Thing>(pawn).def))), rules_.fullKg);
        float vx = t.vx * gravity::kStepsASecond, vy = t.vy * gravity::kStepsASecond, vz = t.vz * gravity::kStepsASecond;
        bool any = false;
        for (const GravityWell& w : wells_) {
            if (w.caster != pawn) {
                gravity::draw(w, wellNow(w), share, at.x, at.y, t.z, kWellDt, vx, vy, vz);
                any = true;
            }
        }
        if (!any) {
            continue;
        }
        const float pull = pullAt(at.x, at.y, t.z, pawn).size() * share;
        if (pull > rules_.friction * kWellEarth) {
            t.still = 0;
        }
        cap(vx, vy, vz);
        t.vx = vx * kWellDt;
        t.vy = vy * kWellDt;
        t.vz = vz * kWellDt;
    }
}

// Loose things it gets hold of: they hop, slide and are gone.
void GravitySystem::take(int beat) {
    const entt::registry& reg = things_.registry();
    std::vector<std::pair<float, Entity>> found;
    for (const GravityWell& w : wells_) {
        const float now = wellNow(w);
        const int r = static_cast<int>(w.reach) + 1;
        const int mx = static_cast<int>(std::floor(w.x)), my = static_cast<int>(std::floor(w.y));
        for (int y = my - r; y <= my + r; ++y) {
            for (int x = mx - r; x <= mx + r; ++x) {
                const CellPos c{x, y, w.level};
                if (!map_.inBounds(c)) {
                    continue;
                }
                const auto look = [&](Entity e) {
                    if (e == kNoEntity || !reg.valid(e) || !reg.all_of<Position, Thing>(e)) {
                        return;
                    }
                    const Position& at = reg.get<Position>(e);
                    const GravityPull p = gravity::pullAt(w, now, at.x, at.y, map_.heightAt(at.x, at.y, at.level) + 0.2f);
                    const float flat = std::sqrt(p.x * p.x + p.y * p.y);
                    if (flat + p.z < rules_.friction * kWellEarth * 0.9f || (spares_ != nullptr && (*spares_)(w.caster, e)) || !flung_.loose(e)) {
                        return;
                    }
                    const float share = gravity::shareOf(std::max(0.05f, flung_.massKg(e)), rules_.fullKg);
                    if (flat * share < rules_.friction * std::max(0.0f, kWellEarth - p.z * share)) {
                        return;
                    }
                    found.emplace_back(-p.size() * share, e);
                };
                look(map_.buildingAt(c));
                const std::vector<Entity>& items = things_.itemsAt(c);
                for (const Entity e : items) {
                    look(e);
                }
            }
        }
    }
    // What is pulled hardest first.
    std::sort(found.begin(), found.end(), [](const auto& l, const auto& r) { return l.first != r.first ? l.first < r.first : l.second < r.second; });
    found.erase(std::unique(found.begin(), found.end()), found.end());
    int went = 0;
    for (const auto& [pull, e] : found) {
        if (went >= rules_.takes || static_cast<int>(flung_.bodies().size()) >= rules_.flying) {
            break;
        }
        const Position at = reg.get<Position>(e);
        const GravityPull p = pullAt(at.x, at.y, map_.heightAt(at.x, at.y, at.level) + 0.2f);
        const float size = std::max(0.1f, p.size());
        const uint64_t roll = static_cast<uint64_t>(entt::to_integral(e)) ^ (static_cast<uint64_t>(beat) << 20);
        const float start = 0.6f + 1.0f * chance(roll, 6);
        const float hop = 0.8f + 1.3f * chance(roll, 7);
        Entity by = kNoEntity;
        float most = 0.0f;
        for (const GravityWell& w : wells_) {
            const float mine = gravity::pullAt(w, at.x, at.y, w.z).size();
            if (mine > most) {
                most = mine;
                by = w.caster;
            }
        }
        if (flung_.fling(e, p.x / size * start, p.y / size * start, hop, things_.exists(by) ? by : kNoEntity)) {
            ++went;
        }
    }
}

void GravitySystem::people() {
    entt::registry& reg = things_.registry();
    std::vector<Entity> pawns;
    for (const auto [e, at, posture] : reg.view<const Position, const Posture>().each()) {
        (void)posture;
        if (near(at.x, at.y) && things_.spawned(e) && !reg.any_of<Thrown, Held>(e)) {
            pawns.push_back(e);
        }
    }
    std::sort(pawns.begin(), pawns.end());
    for (const Entity e : pawns) {
        if (!reg.valid(e) || reg.any_of<Thrown, Held>(e)) {
            continue;
        }
        const Position at = reg.get<Position>(e);
        const float z = middleOf(e);
        const GravityWell* worst = nullptr;
        float most = 0.0f;
        for (const GravityWell& w : wells_) {
            const float mine = w.caster == e || w.level != at.level || (spares_ != nullptr && (*spares_)(w.caster, e)) ? 0.0f : gravity::pullAt(w, at.x, at.y, z).size();
            if (mine > most) {
                most = mine;
                worst = &w;
            }
        }
        if (worst == nullptr) {
            continue;
        }
        const float share = gravity::shareOf(std::max(1.0f, bodyMassKg(defs_.get(reg.get<Thing>(e).def))), rules_.fullKg);
        const float felt = most * share;
        const Posture& posture = reg.get<Posture>(e);
        const bool lies = posture.stance == Stance::Prone;
        // Who can't hold on slides like anything else.
        const float can = health_.incapacitated(e) ? rules_.friction * kWellEarth * 1.3f
                                                   : rules_.standMost * (lies ? rules_.proneFactor : posture.stance == Stance::Crouching ? rules_.crouchFactor : 1.0f);
        const uint64_t roll = static_cast<uint64_t>(entt::to_integral(e)) ^ (static_cast<uint64_t>(time_.steps) << 20);
        const GravityPull p = gravity::pullAt(*worst, at.x, at.y, z);
        const float size = std::max(0.1f, p.size());
        if (felt > can * (0.95f + 0.15f * chance(roll, 8))) {
            if (reg.all_of<Rider>(e) && unseat_) {
                unseat_(e);
            }
            const Entity by = things_.exists(worst->caster) ? worst->caster : kNoEntity;
            thrown_.fling(e, p.x / size * 2.0f, p.y / size * 2.0f, 1.4f + 1.0f * chance(roll, 9), lies ? 0.3f : 0.9f, ThrowCause::Mind, by);
        } else if (!lies && felt > 0.55f * can && !reg.any_of<Rider, Mount>(e) && chance(roll, 10) < 0.05f) {
            HitFrom from;
            from.known = true;
            from.x = at.x - p.x / size;
            from.y = at.y - p.y / size;
            combat_.stagger(e, HitFrom{true, from.x, from.y, from.blow, true});
        }
    }
}

// What is caught right by it is wrung like a cloth.
void GravitySystem::crush(Rng& rng) {
    entt::registry& reg = things_.registry();
    const DefId blunt = health_.damageTypeId("Blunt");
    if (!blunt.valid() || rules_.crush <= 0.0f) {
        return;
    }
    std::vector<std::pair<Entity, Entity>> caught;
    for (const auto [e, t, at] : reg.view<const Thrown, const Position>().each()) {
        for (const GravityWell& w : wells_) {
            const float dx = at.x - w.x, dy = at.y - w.y, dz = t.z - w.z;
            if (w.caster != e && dx * dx + dy * dy + dz * dz < rules_.crushReach * rules_.crushReach) {
                caught.emplace_back(e, w.caster);
                break;
            }
        }
    }
    std::sort(caught.begin(), caught.end());
    for (const auto& [e, by] : caught) {
        if (!reg.valid(e) || !reg.all_of<Health>(e) || reg.get<Health>(e).dead) {
            continue;
        }
        if (things_.exists(by)) {
            combat_.noteHurt(e, by);
        }
        health_.applyDamage(e, blunt, rules_.crush, -1, rng);
    }
}

void GravitySystem::structures() {
    entt::registry& reg = things_.registry();
    std::vector<Entity> seen;
    for (const GravityWell& w : wells_) {
        if (spares_ != nullptr && spares_->buildings(w.caster)) {
            continue;
        }
        if (w.level == 0 && combat_.cityHits().press) {  // the big city's own pieces (docs/design/city-breaking.md): three spots round it, others each time
            for (uint32_t k = 0; k < 3; ++k) {
                const uint32_t turn = static_cast<uint32_t>(time_.steps / kWellBeat) * 3u + k;
                const float a = 2.39996f * static_cast<float>(turn), out = std::min(w.reach, 10.0f) * std::sqrt(chance(turn, 7));
                const float x = w.x + out * std::cos(a), y = w.y + out * std::sin(a);
                const CellPos c{static_cast<int>(std::floor(x)), static_cast<int>(std::floor(y)), 0};
                if (!map_.inBounds(c)) {
                    continue;
                }
                const float floor = map_.heightAt(x, y, 0);
                combat_.cityHits().press(x, y, 3.0f, gravity::pullAt(w, x, y, floor + kWellPieceUp).size() * rules_.load * kCityPerWall, -std::cos(a), -std::sin(a), floor, floor + 12.0f, 2);
            }
        }
        const int r = static_cast<int>(std::min(w.reach, 10.0f)) + 1;
        const int mx = static_cast<int>(std::floor(w.x)), my = static_cast<int>(std::floor(w.y));
        for (int level = w.level; level <= w.level + 1 && level < Map::kLevels; ++level) {
            for (int y = my - r; y <= my + r; ++y) {
                for (int x = mx - r; x <= mx + r; ++x) {
                    const CellPos c{x, y, level};
                    if (map_.inBounds(c)) {
                        if (const Entity e = map_.buildingAt(c); e != kNoEntity) {
                            seen.push_back(e);
                        }
                    }
                }
            }
        }
    }
    std::sort(seen.begin(), seen.end());
    seen.erase(std::unique(seen.begin(), seen.end()), seen.end());
    std::vector<std::pair<float, Entity>> due;
    int glass = 0;
    for (const Entity e : seen) {
        const float strain = strainOf(e);
        if (strain > 1.0f) {
            due.emplace_back(strain, e);
            continue;
        }
        // Glass doesn't bend: it goes long before the wall round it.
        const Window* window = reg.try_get<Window>(e);
        if (window != nullptr && !window->broken && strain > 0.45f + 0.2f * chance(entt::to_integral(e), 2) && glass < rules_.breaks) {
            ++glass;
            const Position at = reg.get<Position>(e);
            combat_.breakWindow(e, at.x, at.y, map_.heightAt(at.x, at.y, at.level) + 1.5f);
        }
    }
    // The most overloaded first; the rest have their turn when these are gone.
    std::sort(due.begin(), due.end(), [](const auto& l, const auto& r) { return l.first != r.first ? l.first > r.first : l.second < r.second; });
    int broken = 0;
    for (const auto& [strain, e] : due) {
        if (broken >= rules_.breaks) {
            break;
        }
        if (!things_.exists(e)) {
            continue;
        }
        const HitPoints hp = reg.get<HitPoints>(e);
        const Position at = reg.get<Position>(e);
        const float share = std::min(1.0f, rules_.hurtLeast + rules_.hurtPerExcess * (strain - 1.0f));
        const int damage = std::max(1, static_cast<int>(share * static_cast<float>(hp.max)));
        const float z = map_.heightAt(at.x, at.y, at.level);
        const GravityPull p = pullAt(at.x, at.y, z + kWellPieceUp);
        const float size = std::max(0.1f, p.size());
        Holes::note(reg, e, at.x + 0.5f * p.x / size, at.y + 0.5f * p.y / size, z + 1.0f + chance(entt::to_integral(e), 3), hp.current, damage, HoleKind::Blow);
        if (combat_.damageBuilding(e, damage)) {
            ++broken;
        }
    }
}

void GravitySystem::roofs() {
    if (spares_ != nullptr && !wells_.empty() && std::all_of(wells_.begin(), wells_.end(), [&](const GravityWell& w) { return spares_->buildings(w.caster); })) {
        return;
    }
    std::vector<std::pair<float, CellPos>> due;
    for (const CellPos& c : rooms_.thinRoofCells()) {
        if (const float strain = strainOfRoof(c); strain > 1.0f) {
            due.emplace_back(strain, c);
        }
    }
    if (due.empty()) {
        return;
    }
    std::sort(due.begin(), due.end(), [](const auto& l, const auto& r) { return l.first != r.first ? l.first > r.first : wellCell(l.second) < wellCell(r.second); });
    if (static_cast<int>(due.size()) > rules_.roofs) {
        due.resize(static_cast<size_t>(rules_.roofs));
    }
    std::vector<CellPos> gone;
    for (const auto& [strain, c] : due) {
        gone.push_back(c);
    }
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
        e.amount = rules_.topSpeed;
        events_->push_back(std::move(e));
    }
}

void GravitySystem::plants() {
    int felled = 0, torn = 0;
    for (size_t i = 0; i < wells_.size(); ++i) {
        const GravityWell w = wells_[i];
        if (w.level != 0) {
            continue;
        }
        const int r = 6;  // farther out nothing that grows gives way
        const int mx = static_cast<int>(std::floor(w.x)), my = static_cast<int>(std::floor(w.y));
        for (int y = my - r; y <= my + r; ++y) {
            for (int x = mx - r; x <= mx + r; ++x) {
                const CellPos c{x, y, 0};
                if (!map_.inBounds(c) || !plants_.has(c)) {
                    continue;
                }
                float tx = 0.0f, ty = 0.0f, radius = 0.0f, height = 0.0f;
                const bool tree = plants_.trunkOf(c, tx, ty, radius, height);
                if (tree ? felled >= rules_.trees : torn >= 3 * rules_.trees || defs_.get(plants_.defAt(c)).text("plant.harvestedThingDef").empty()) {
                    continue;  // grass bends to it and gets up again
                }
                if (strainOfTree(c) <= 1.0f) {
                    continue;
                }
                const float px = tree ? tx : static_cast<float>(x) + 0.5f, py = tree ? ty : static_cast<float>(y) + 0.5f;
                const float dx = w.x - px, dy = w.y - py;
                const float d = std::max(0.1f, std::sqrt(dx * dx + dy * dy));
                const int most = plants_.maxHitPoints(c);
                // It falls to it: the blow comes from the far side.
                if (combat_.hurtPlant(c, tree ? most : std::max(1, most / 3), px - dx / d, py - dy / d) || !tree) {
                    ++(tree ? felled : torn);
                }
            }
        }
    }
}

// It lets go of what it held.
void GravitySystem::close(const GravityWell& w) {
    entt::registry& reg = things_.registry();
    const auto away = [&](float x, float y, float z, uint64_t id, float& vx, float& vy, float& vz) {
        float dx = x - w.x, dy = y - w.y, dz = z - w.z;
        const float r = std::sqrt(dx * dx + dy * dy + dz * dz);
        if (r > rules_.letGoReach) {
            return false;
        }
        if (r < 0.15f) {
            dx = chance(id, 20) - 0.5f;
            dy = chance(id, 21) - 0.5f;
            dz = 0.2f;
        }
        const float len = std::max(0.05f, std::sqrt(dx * dx + dy * dy + dz * dz));
        const float v = rules_.letGo * (0.75f + 0.5f * chance(id, 22));
        vx = dx / len * v;
        vy = dy / len * v;
        vz = dz / len * v * 0.6f + 1.0f;
        return true;
    };
    for (const FlungBody& seen : flung_.bodies()) {
        if (!seen.held) {
            FlungBody& b = *flung_.find(seen.thing);
            (void)away(b.x, b.y, b.z, entt::to_integral(b.thing), b.vx, b.vy, b.vz);
        }
    }
    for (auto [e, t, at] : reg.view<Thrown, const Position>().each()) {
        float vx = 0.0f, vy = 0.0f, vz = 0.0f;
        if (e != w.caster && away(at.x, at.y, t.z, entt::to_integral(e), vx, vy, vz)) {
            t.vx = vx * kWellDt;
            t.vy = vy * kWellDt;
            t.vz = vz * kWellDt;
        }
    }
    tell("shut", w, w.reach);
}

void GravitySystem::restore(Saved saved) {
    wells_ = std::move(saved.wells);
    next_ = std::max(1u, saved.next);
}

void GravitySystem::hashState(StateHasher& h) const {
    if (wells_.empty()) {
        return;
    }
    for (const GravityWell& w : wells_) {
        h.add(static_cast<uint64_t>(w.id));
        h.add(static_cast<uint64_t>(entt::to_integral(w.caster)));
        for (const float v : {w.x, w.y, w.z, w.floor, w.reach, w.peak, w.core, w.spin}) {
            h.add(v);
        }
        for (const int v : {w.level, w.age, w.life}) {
            h.add(v);
        }
        h.add(static_cast<uint64_t>(w.seed));
    }
}

}  // namespace colony
