// Twisters and cyclones: docs/design/cyclone.md.
#include "ColonySim/Cyclone.h"

#include "ColonySim/BodyMass.h"
#include "ColonySim/Clock.h"
#include "ColonySim/Combat.h"
#include "ColonySim/Events.h"
#include "ColonySim/Flung.h"
#include "ColonySim/Hash.h"
#include "ColonySim/Health.h"
#include "ColonySim/Holes.h"
#include "ColonySim/Map.h"
#include "ColonySim/Plants.h"
#include "ColonySim/Random.h"
#include "ColonySim/Rooms.h"
#include "ColonySim/Thrown.h"
#include "ColonySim/Windows.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>

namespace colony {

namespace {

constexpr int kCycloneMost = 4;         // storms at once
constexpr int kCycloneBeat = 10;        // steps between two looks at what stands in the wind...
constexpr int kCycloneSlices = 3;       // ...each at a third of it: all of it every second
constexpr int kCycloneWidePlants = 24;  // a wide storm looks at a twenty-fourth of the plants each time
constexpr int kCycloneFade = 120;       // steps it takes to die down
constexpr float kCycloneDt = 1.0f / cyclone::kStepsASecond;
constexpr float kCycloneGravity = 9.81f;
constexpr int kCycloneLee = 6;          // cells upwind that something tall shelters
constexpr float kCycloneBefore = 60.0f; // metres before the storm people already keep in

uint64_t cycloneCell(CellPos c) {
    return (static_cast<uint64_t>(static_cast<uint32_t>(c.level)) << 48) ^ (static_cast<uint64_t>(static_cast<uint32_t>(c.y)) << 24) ^
           static_cast<uint64_t>(static_cast<uint32_t>(c.x));
}

// Hit points to the power of one and a half: a stone wall has half as many again as a wooden one, and stands nearly twice the load.
float cycloneSturdy(int hitPoints) {
    const float h = static_cast<float>(hitPoints);
    return h * std::sqrt(h);
}

float cyclonePressure(const CycloneWind& w) { return cyclone::kAir * (w.x * w.x + w.y * w.y); }

void cycloneSize(const Def& def, const std::string& key, CycloneSize& s) {
    const auto num = [&](const char* name, float& value) {
        value = std::max(0.0f, static_cast<float>(def.number((key + "." + name).c_str(), static_cast<double>(value))));
    };
    num("core", s.core);
    num("outer", s.outer);
    num("peak", s.peak);
    num("travel", s.travel);
    num("seconds", s.seconds);
    num("warnHours", s.warnHours);
}

}  // namespace

CycloneSystem::CycloneSystem(Things& things, Map& map, CombatSystem& combat, FlungSystem& flung, ThrowSystem& thrown, Plants& plants,
                             Rooms& rooms, const DefDatabase& defs, const GameTime& time)
    : things_(things), map_(map), combat_(combat), flung_(flung), thrown_(thrown), plants_(plants), rooms_(rooms), defs_(defs), time_(time) {
    readNumbers(defs);
}

void CycloneSystem::readNumbers(const TunedDefs& defs) {
    rules_ = {};
    const Def* def = defs.find("Rules", "CycloneRules");
    if (def == nullptr) {
        return;
    }
    cycloneSize(*def, "twister", rules_.twister);
    cycloneSize(*def, "cyclone", rules_.cyclone);
    const auto num = [&](const char* name, float& value) { value = std::max(0.0f, static_cast<float>(def->number(name, static_cast<double>(value)))); };
    const auto whole = [&](const char* name, int& value) { value = std::max(0, static_cast<int>(def->number(name, value))); };
    num("small.0", rules_.small[0]);
    num("small.1", rules_.small[1]);
    num("great.0", rules_.great[0]);
    num("great.1", rules_.great[1]);
    num("wallBase", rules_.wallBase);
    num("wallPerHitPoint", rules_.wallPerHitPoint);
    num("hurtShare", rules_.hurtShare);
    num("doorFactor", rules_.doorFactor);
    num("openTop", rules_.openTop);
    num("glass", rules_.glass);
    num("roofShare", rules_.roofShare);
    num("roofLeast", rules_.roofLeast);
    num("roofMost", rules_.roofMost);
    num("tile", rules_.tile);
    num("tilePerHitPoint", rules_.tilePerHitPoint);
    num("hurtLeast", rules_.hurtLeast);
    num("hurtPerExcess", rules_.hurtPerExcess);
    num("treeSpeed", rules_.treeSpeed);
    num("treePerRadius", rules_.treePerRadius);
    num("cropSpeed", rules_.cropSpeed);
    num("friction", rules_.friction);
    num("staggerSpeed", rules_.staggerSpeed);
    num("throwSpeed", rules_.throwSpeed);
    num("proneFactor", rules_.proneFactor);
    num("slowSpeed", rules_.slowSpeed);
    num("slowMost", rules_.slowMost);
    num("boardKg", rules_.boardKg);
    num("boardSpeed", rules_.boardSpeed);
    num("boardReach", rules_.boardReach);
    num("boardChance", rules_.boardChance);
    num("bodyArea", rules_.bodyArea);
    num("bodyTop", rules_.bodyTop);
    num("shelterSpeed", rules_.shelterSpeed);
    whole("breaks", rules_.breaks);
    whole("roofs", rules_.roofs);
    whole("trees", rules_.trees);
    whole("flying", rules_.flying);
}

const CycloneStorm* CycloneSystem::find(uint32_t id) const {
    for (const CycloneStorm& c : storms_) {
        if (c.id == id) {
            return &c;
        }
    }
    return nullptr;
}

uint32_t CycloneSystem::start(CycloneStorm c) {
    if (static_cast<int>(storms_.size()) >= kCycloneMost || !std::isfinite(c.x + c.y + c.dirX + c.dirY + c.travel + c.core + c.outer + c.peak)) {
        return 0;
    }
    c.core = std::clamp(c.core, 1.5f, 250.0f);
    c.outer = std::clamp(c.outer, c.core * 1.5f, 1200.0f);
    c.peak = std::clamp(c.peak, 5.0f, 140.0f);
    c.travel = std::clamp(c.travel, 0.0f, 30.0f);
    c.spin = c.spin < 0.0f ? -1.0f : 1.0f;
    const float len = std::sqrt(c.dirX * c.dirX + c.dirY * c.dirY);
    c.dirX = len > 1.0e-4f ? c.dirX / len : 1.0f;
    c.dirY = len > 1.0e-4f ? c.dirY / len : 0.0f;
    c.strength = 0.0f;
    c.age = 0;
    c.fade = 0;
    c.wait = std::max(0, c.wait);
    c.life = std::max(1, c.life);
    c.id = next_++;
    storms_.push_back(c);
    return c.id;
}

bool CycloneSystem::change(uint32_t id, float core, float peak, float pace, float dirX, float dirY) {
    for (CycloneStorm& c : storms_) {
        if (c.id != id || !std::isfinite(core + peak + pace + dirX + dirY)) {
            continue;
        }
        if (core >= 0.0f) {
            const float ends = c.outer / c.core;
            c.core = std::clamp(core, 1.5f, 250.0f);
            c.outer = std::clamp(c.core * ends, c.core * 1.5f, 1200.0f);
        }
        if (peak >= 0.0f) {
            c.peak = std::clamp(peak, 5.0f, 140.0f);
        }
        if (pace >= 0.0f) {
            c.travel = std::min(pace, 30.0f);
        }
        if (const float len = std::sqrt(dirX * dirX + dirY * dirY); len > 1.0e-4f) {
            c.dirX = dirX / len;
            c.dirY = dirY / len;
        }
        return true;
    }
    return false;
}

bool CycloneSystem::end(uint32_t id) {
    for (CycloneStorm& c : storms_) {
        if (c.id == id) {
            c.fade = std::max(c.fade, 1);
            return true;
        }
    }
    return false;
}

void CycloneSystem::endWeather() {
    for (CycloneStorm& c : storms_) {
        if (c.weather) {
            c.fade = std::max(c.fade, 1);
        }
    }
}

bool CycloneSystem::weatherOn() const {
    return std::any_of(storms_.begin(), storms_.end(), [](const CycloneStorm& c) { return c.weather && c.fade == 0; });
}

bool CycloneSystem::near(float x, float y) const {
    for (const CycloneStorm& c : storms_) {
        const float dx = x - c.x, dy = y - c.y;
        if (c.strength > 0.0f && dx * dx + dy * dy < c.outer * c.outer) {
            return true;
        }
    }
    return false;
}

CycloneWind CycloneSystem::windAt(float x, float y, float up) const {
    CycloneWind all;
    for (const CycloneStorm& c : storms_) {
        const CycloneWind w = cyclone::windAt(c, x, y, up);
        all.x += w.x;
        all.y += w.y;
        all.up += w.up;
    }
    return all;
}

CycloneWind CycloneSystem::windOn(float x, float y, int level, float up) const {
    const CellPos cell{static_cast<int>(std::floor(x)), static_cast<int>(std::floor(y)), level};
    if (map_.inBounds(cell) && map_.roof(cell) != Roof::None) {
        return CycloneWind{};
    }
    CycloneWind w = windAt(x, y, up);
    const float v = w.speed();
    if (v < 1.0f) {
        return w;
    }
    // In the lee of something taller than a person the worst goes over the top.
    for (int i = 1; i <= kCycloneLee; ++i) {
        const CellPos c{static_cast<int>(std::floor(x - w.x / v * static_cast<float>(i))), static_cast<int>(std::floor(y - w.y / v * static_cast<float>(i))), level};
        if (c.x == cell.x && c.y == cell.y) {
            continue;
        }
        if (!map_.inBounds(c)) {
            break;
        }
        if (map_.obstacleDm(c) >= 18) {
            const float keep = 0.45f + 0.09f * static_cast<float>(i - 1);
            w.x *= keep;
            w.y *= keep;
            w.up *= keep;
            break;
        }
    }
    return w;
}

bool CycloneSystem::gale(CellPos cell) const {
    if (storms_.empty() || (map_.inBounds(cell) && map_.roof(cell) != Roof::None)) {
        return false;
    }
    const float x = static_cast<float>(cell.x) + 0.5f, y = static_cast<float>(cell.y) + 0.5f;
    for (const CycloneStorm& c : storms_) {
        if (!c.weather || c.fade > 0) {
            continue;
        }
        // As if it blew at its full strength already, a way ahead of it too.
        CycloneStorm full = c;
        full.strength = 1.0f;
        const float reach = cyclone::reachOf(full, rules_.shelterSpeed) + kCycloneBefore;
        const float dx = x - c.x, dy = y - c.y;
        if (dx * dx + dy * dy < reach * reach) {
            return true;
        }
    }
    return false;
}

void CycloneSystem::step(Rng& rng) {
    if (storms_.empty()) {
        return;
    }
    travel();
    if (storms_.empty()) {
        return;
    }
    carry();
    if (time_.steps % kCycloneBeat != 0) {
        return;
    }
    const int64_t beat = time_.steps / kCycloneBeat;
    const int slice = static_cast<int>(beat % kCycloneSlices);
    people();
    shed_.clear();
    structures(slice);
    roofs(slice);
    boards(rng);
    plants(beat);
    loose(slice);
}

void CycloneSystem::travel() {
    for (CycloneStorm& c : storms_) {
        if (c.wait > 0 && c.fade == 0) {
            --c.wait;
            continue;
        }
        ++c.age;
        const int grow = c.kind == CycloneKind::Twister ? 60 : 300;
        c.strength = std::min(1.0f, c.strength + 1.0f / static_cast<float>(grow));
        // It wanders a little about its course.
        const float sway = (cyclone::noise(static_cast<float>(c.age) * 0.008f, 0.5f, 0.5f, c.seed) - 0.5f) * (c.kind == CycloneKind::Twister ? 1.6f : 0.5f);
        c.x += (c.dirX - c.dirY * sway) * c.travel * kCycloneDt;
        c.y += (c.dirY + c.dirX * sway) * c.travel * kCycloneDt;
        if (c.crosses) {
            // Past the map: the whole of it lies behind the storm's trailing edge.
            const float w = static_cast<float>(map_.width()), h = static_cast<float>(map_.height());
            const float farX = c.dirX > 0.0f ? w : 0.0f, farY = c.dirY > 0.0f ? h : 0.0f;
            const float ahead = (farX - c.x) * c.dirX + (farY - c.y) * c.dirY;
            const bool off = c.x < -c.outer || c.y < -c.outer || c.x > w + c.outer || c.y > h + c.outer;
            if (ahead < -c.outer || (off && (0.5f * w - c.x) * c.dirX + (0.5f * h - c.y) * c.dirY < 0.0f)) {
                c.fade = kCycloneFade;
            }
        } else if (c.age >= c.life) {
            c.fade = std::max(c.fade, 1);
        }
        if (c.fade > 0) {
            c.strength = std::min(c.strength, 1.0f - static_cast<float>(c.fade) / static_cast<float>(kCycloneFade));
            ++c.fade;
        }
    }
    std::erase_if(storms_, [](const CycloneStorm& c) { return c.fade > kCycloneFade; });
}

// What is in the air already goes with the wind: drag, by its size and weight, so light things circle the eye and heavy ones drop out.
void CycloneSystem::carry() {
    entt::registry& reg = things_.registry();
    for (const FlungBody& seen : flung_.bodies()) {
        if (seen.held || !near(seen.x, seen.y)) {
            continue;
        }
        FlungBody& b = *flung_.find(seen.thing);
        const CellPos cell{static_cast<int>(std::floor(b.x)), static_cast<int>(std::floor(b.y)), b.level};
        const float over = b.z - b.hz - map_.heightAt(b.x, b.y, b.level);
        if (map_.inBounds(cell) && map_.roof(cell) != Roof::None && over < 2.5f) {
            continue;
        }
        const CycloneWind w = windAt(b.x, b.y, std::max(0.0f, over));
        const float rx = w.x - b.vx, ry = w.y - b.vy, rz = w.up - b.vz;
        const float rel = std::sqrt(rx * rx + ry * ry + rz * rz);
        const float area = 4.0f * (b.hx * b.hy + b.hy * b.hz + b.hx * b.hz) / 3.0f;
        const float k = cyclone::kAir * 1.1f * area * rel / std::max(0.05f, b.kg) * kCycloneDt;
        const float share = k / (1.0f + k);  // never past the wind's own speed, however light
        b.vx += rx * share;
        b.vy += ry * share;
        // Close to the ground there is little that goes straight up.
        b.vz += rz * share * std::min(1.0f, 0.35f + 0.3f * std::max(0.0f, over));
    }
    for (auto [pawn, t, at] : reg.view<Thrown, const Position>().each()) {
        if (!near(at.x, at.y)) {
            continue;
        }
        const float over = t.z - map_.heightAt(at.x, at.y, at.level);
        const CycloneWind w = windOn(at.x, at.y, at.level, std::max(0.0f, over));
        const float vx = t.vx * cyclone::kStepsASecond, vy = t.vy * cyclone::kStepsASecond, vz = t.vz * cyclone::kStepsASecond;
        const float flat = std::sqrt(vx * vx + vy * vy);
        if (over < 0.5f || flat > rules_.bodyTop) {
            continue;  // sliding over the ground it is let go of; and a body tumbles out of the wind before it goes as fast
        }
        const float rx = w.x - vx, ry = w.y - vy, rz = w.up - vz;
        const float rel = std::sqrt(rx * rx + ry * ry + rz * rz);
        const float k = cyclone::kAir * rules_.bodyArea * rel / std::max(5.0f, bodyMassKg(defs_.get(reg.get<Thing>(pawn).def))) * kCycloneDt;
        const float share = k / (1.0f + k);
        t.vx += rx * share * kCycloneDt;
        t.vy += ry * share * kCycloneDt;
        t.vz += rz * share * 0.6f * kCycloneDt;
    }
}

float CycloneSystem::chance(uint64_t a, uint64_t salt) const {
    return static_cast<float>(splitMix64(a ^ (salt * 0x9E3779B97F4A7C15ULL)) & 0xFFFFu) / 65535.0f;
}

CycloneSystem::Side CycloneSystem::sideOf(CellPos c) const {
    if (!map_.inBounds(c)) {
        return Side::Open;
    }
    if (map_.obstacleDm(c) >= 18) {
        return Side::Solid;
    }
    if (map_.roof(c) == Roof::None) {
        return Side::Open;
    }
    const RoomId room = rooms_.roomAtLast(c);
    return room == kNoRoom || rooms_.room(room).outdoors() ? Side::Torn : Side::Inside;
}

// What presses on a standing piece, pascals: the difference between the wind outside and the air on its other side, on whichever of
// its two ways is worse. Numbers from the building codes: 0.8 of the wind's pressure on the side it strikes, half of it pulls at the
// back, 0.7 along the sides; inside a house that is whole nothing, inside one that is torn open 0.6 pushes outwards.
float CycloneSystem::load(const CycloneWind& w, const CellRect& rect) const {
    const float v = w.speed();
    if (v < 1.0f) {
        return 0.0f;
    }
    const float q = cyclonePressure(w);
    const float way[2] = {w.x / v, w.y / v};
    const int midX = rect.minX + rect.sizeX / 2, midY = rect.minY + rect.sizeY / 2;
    float worst = 0.0f;
    for (int axis = 0; axis < 2; ++axis) {
        float side[2];
        bool solid = false;
        bool open = false;
        for (int end = 0; end < 2; ++end) {
            CellPos c{midX, midY, rect.level};
            (axis == 0 ? c.x : c.y) = axis == 0 ? (end == 0 ? rect.minX - 1 : rect.minX + rect.sizeX) : (end == 0 ? rect.minY - 1 : rect.minY + rect.sizeY);
            const Side s = sideOf(c);
            if (s == Side::Solid) {
                solid = true;
                break;
            }
            const float facing = way[axis] * (end == 0 ? 1.0f : -1.0f);  // 1: the wind strikes this side square
            const float square = facing * facing;
            side[end] = s == Side::Inside ? 0.0f : s == Side::Torn ? 0.6f : (facing > 0.0f ? 0.8f : -0.5f) * square - 0.7f * (1.0f - square);
            open = open || s == Side::Open;
        }
        if (!solid && open) {
            worst = std::max(worst, std::fabs(side[0] - side[1]));
        }
    }
    return worst * q;
}

float CycloneSystem::bears(Entity building) const {
    const entt::registry& reg = things_.registry();
    const HitPoints* hp = reg.valid(building) ? reg.try_get<HitPoints>(building) : nullptr;
    if (hp == nullptr || hp->max <= 0) {
        return 0.0f;
    }
    const float whole = std::clamp(static_cast<float>(hp->current) / static_cast<float>(hp->max), 0.0f, 1.0f);
    const float left = 1.0f - rules_.hurtShare * (1.0f - whole);
    if (defs_.get(reg.get<Thing>(building).def).has("building.pitchedRoof")) {
        return (rules_.tile + rules_.tilePerHitPoint * static_cast<float>(hp->max)) * left;
    }
    const Footprint* foot = reg.try_get<Footprint>(building);
    // A roof ties the walls together at the top. Once it is off they stand alone.
    float tied = rules_.openTop;
    const Position* at = reg.try_get<Position>(building);
    for (int k = 0; at != nullptr && k < 9; ++k) {
        const CellPos c{static_cast<int>(at->x) + k % 3 - 1, static_cast<int>(at->y) + k / 3 - 1, at->level};
        if (map_.inBounds(c) && map_.roof(c) != Roof::None) {
            tied = 1.0f;
            break;
        }
    }
    return tied * (rules_.wallBase + rules_.wallPerHitPoint * cycloneSturdy(hp->max)) * left * (foot != nullptr && foot->isDoor ? rules_.doorFactor : 1.0f);
}

float CycloneSystem::loadOn(Entity building) const {
    const entt::registry& reg = things_.registry();
    if (!reg.valid(building) || !reg.all_of<Footprint, Position>(building)) {
        return 0.0f;
    }
    const Position& at = reg.get<Position>(building);
    const CycloneWind w = windAt(at.x, at.y, 1.5f + Map::kLevelHeightM * static_cast<float>(at.level < Map::kLevels ? at.level : 0));
    if (defs_.get(reg.get<Thing>(building).def).has("building.pitchedRoof")) {
        return 1.1f * cyclonePressure(w);
    }
    return load(w, reg.get<Footprint>(building).rect());
}

void CycloneSystem::structures(int beat) {
    if (sparesBuilt()) {
        return;
    }
    entt::registry& reg = things_.registry();
    struct Due {
        Entity thing;
        float over;
    };
    if (combat_.cityHits().press && beat % 6 == 0) {  // the big city's own pieces, one spot of each storm at a time
        for (const CycloneStorm& c : storms_) {
            if (c.wait > 0) {
                continue;
            }
            const float a = 2.39996f * static_cast<float>(beat) + 0.7f * static_cast<float>(entt::to_integral(c.caster) % 9u) + c.x * 0.31f + c.y * 0.17f;
            const float out = c.core * (0.3f + 0.9f * chance(static_cast<uint32_t>(beat), 4));
            const float x = c.x + out * std::cos(a), y = c.y + out * std::sin(a);
            const CycloneWind w = windAt(x, y, 4.0f);
            const float v = std::max(1.0f, w.speed()), floor = map_.heightAt(std::clamp(x, 0.5f, static_cast<float>(map_.width()) - 0.5f), std::clamp(y, 0.5f, static_cast<float>(map_.height()) - 0.5f), 0);
            combat_.cityHits().press(x, y, std::max(3.0f, c.core * 0.5f), cyclonePressure(w), w.x / v, w.y / v, floor, floor + 40.0f, rules_.breaks);
        }
    }
    std::vector<Due> due;
    std::vector<Entity> glass;
    for (const auto [e, foot, at, hp] : reg.view<const Footprint, const Position, const HitPoints>().each()) {
        if (static_cast<int>(entt::to_integral(e) % static_cast<uint32_t>(kCycloneSlices)) != beat || !near(at.x, at.y)) {
            continue;
        }
        const Def& def = defs_.get(reg.get<Thing>(e).def);
        const bool tile = def.has("building.pitchedRoof");
        const CellRect rect = foot.rect();
        if (at.level == Map::kDeepLevel || (!tile && !foot.isDoor && map_.obstacleDm(CellPos{rect.minX, rect.minY, rect.level}) < 4)) {
            continue;  // flat on the ground
        }
        const bool stands = foot.isDoor || def.flag("building.holdsRoof") || tile;
        if (!stands && map_.roof(CellPos{rect.minX + rect.sizeX / 2, rect.minY + rect.sizeY / 2, rect.level}) != Roof::None) {
            continue;  // indoors
        }
        // The same piece bears a little more or less than its neighbour.
        const float can = bears(e) * (0.88f + 0.24f * chance(entt::to_integral(e), 1));
        const float on = loadOn(e);
        if (on > can && can > 0.0f) {
            due.push_back(Due{e, on / can - 1.0f});
        } else if (const Window* window = reg.try_get<Window>(e); window != nullptr && !window->broken &&
                                                                   on > rules_.glass * (0.8f + 0.5f * chance(entt::to_integral(e), 2))) {
            glass.push_back(e);
        }
    }
    std::sort(glass.begin(), glass.end());
    for (size_t i = 0; i < glass.size() && i < static_cast<size_t>(rules_.breaks); ++i) {
        const Position& at = reg.get<Position>(glass[i]);
        combat_.breakWindow(glass[i], at.x, at.y, map_.heightAt(at.x, at.y, at.level) + 1.5f);
    }
    // The most overloaded first; the rest have their turn when these are gone.
    std::sort(due.begin(), due.end(), [](const Due& l, const Due& r) { return l.over != r.over ? l.over > r.over : l.thing < r.thing; });
    int broken = 0;
    for (const Due& d : due) {
        if (broken >= rules_.breaks) {
            break;
        }
        const HitPoints hp = reg.get<HitPoints>(d.thing);
        const Position at = reg.get<Position>(d.thing);
        const float share = std::min(1.0f, rules_.hurtLeast + rules_.hurtPerExcess * d.over);
        const int damage = std::max(1, static_cast<int>(share * static_cast<float>(hp.max)));
        const CycloneWind w = windAt(at.x, at.y, 1.5f);
        const float v = std::max(1.0f, w.speed());
        Holes::note(reg, d.thing, at.x - 0.5f * w.x / v, at.y - 0.5f * w.y / v, map_.heightAt(at.x, at.y, at.level) + 1.0f + chance(entt::to_integral(d.thing), 3), hp.current, damage, HoleKind::Blow);
        if (combat_.damageBuilding(d.thing, damage)) {
            ++broken;
            shed_.push_back(Shed{at.x, at.y, at.level});
        }
    }
}

float CycloneSystem::roofBears(CellPos cell) const {
    const entt::registry& reg = things_.registry();
    // The nearest thing that holds it up. Rock holds it best.
    for (int ring = 0; ring <= 7; ++ring) {
        float best = 0.0f;
        for (int dy = -ring; dy <= ring; ++dy) {
            const int stride = std::abs(dy) == ring ? 1 : std::max(1, 2 * ring);
            for (int dx = -ring; dx <= ring; dx += stride) {
                const CellPos c{cell.x + dx, cell.y + dy, cell.level};
                if (!map_.inBounds(c) || !rooms_.roofHolderAt(c)) {
                    continue;
                }
                const Entity wall = map_.buildingAt(c);
                const HitPoints* hp = wall != kNoEntity ? reg.try_get<HitPoints>(wall) : nullptr;
                best = std::max(best, hp == nullptr ? rules_.roofMost : rules_.roofShare * (rules_.wallBase + rules_.wallPerHitPoint * cycloneSturdy(hp->max)));
            }
        }
        if (best > 0.0f) {
            return std::clamp(best, rules_.roofLeast, rules_.roofMost);
        }
    }
    return rules_.roofLeast;
}

void CycloneSystem::roofs(int beat) {
    if (sparesBuilt()) {
        return;
    }
    std::vector<std::pair<float, CellPos>> due;
    for (const CellPos& c : rooms_.thinRoofCells()) {
        const float x = static_cast<float>(c.x) + 0.5f, y = static_cast<float>(c.y) + 0.5f;
        if (!near(x, y) || static_cast<int>(splitMix64(cycloneCell(c)) % static_cast<uint64_t>(kCycloneSlices)) != beat) {
            continue;
        }
        const CycloneWind w = windAt(x, y, Map::kLevelHeightM * static_cast<float>(1 + (c.level < Map::kLevels ? c.level : 0)));
        const float q = cyclonePressure(w);
        if (q * 2.0f < rules_.roofLeast) {
            continue;
        }
        // The wind pulls hardest along an edge, and a hole is an edge: once it has a corner it peels.
        float pull = 0.9f;
        for (const CellPos& n : {CellPos{c.x + 1, c.y, c.level}, CellPos{c.x - 1, c.y, c.level}, CellPos{c.x, c.y + 1, c.level}, CellPos{c.x, c.y - 1, c.level}}) {
            if (!map_.inBounds(n) || map_.roof(n) == Roof::None) {
                pull = 1.5f;
            }
        }
        const RoomId room = rooms_.roomAtLast(c);
        if (room != kNoRoom && rooms_.room(room).outdoors()) {
            pull += 0.5f;  // and what blows in lifts it from below
        }
        if (pull * q < rules_.roofLeast * 0.88f) {
            continue;
        }
        const float can = roofBears(c) * (0.88f + 0.24f * chance(cycloneCell(c), 4));
        if (pull * q > can) {
            due.emplace_back(pull * q / can, c);
        }
    }
    if (due.empty()) {
        return;
    }
    std::sort(due.begin(), due.end(), [](const auto& l, const auto& r) { return l.first != r.first ? l.first > r.first : cycloneCell(l.second) < cycloneCell(r.second); });
    if (static_cast<int>(due.size()) > rules_.roofs) {
        due.resize(static_cast<size_t>(rules_.roofs));
    }
    std::vector<CellPos> gone;
    for (const auto& [over, c] : due) {
        gone.push_back(c);
    }
    rooms_.blowOff(gone);
    for (const CellPos& c : gone) {
        shed_.push_back(Shed{static_cast<float>(c.x) + 0.5f, static_cast<float>(c.y) + 0.5f, c.level});
    }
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
        e.amount = windAt(e.x, e.y, Map::kLevelHeightM).speed();
        events_->push_back(std::move(e));
    }
}

void CycloneSystem::plants(int64_t beat) {
    int felled = 0;
    int torn = 0;
    for (const CycloneStorm& c : storms_) {
        const float reach = cyclone::reachOf(c, std::min(rules_.treeSpeed, rules_.cropSpeed) * 0.85f);
        if (reach <= 0.0f) {
            continue;
        }
        const int rows = reach < 80.0f ? kCycloneSlices : kCycloneWidePlants;
        const int y0 = std::max(0, static_cast<int>(c.y - reach)), y1 = std::min(map_.height() - 1, static_cast<int>(c.y + reach));
        for (int y = y0; y <= y1; ++y) {
            if (static_cast<int64_t>(y % rows) != beat % rows) {
                continue;
            }
            const float dy = static_cast<float>(y) + 0.5f - c.y;
            const float half = std::sqrt(std::max(0.0f, reach * reach - dy * dy));
            const int x0 = std::max(0, static_cast<int>(c.x - half)), x1 = std::min(map_.width() - 1, static_cast<int>(c.x + half));
            // From another place in the row each time, so a full forest falls everywhere at once and not from the left.
            const int width = x1 - x0 + 1;
            const int from = width > 0 ? static_cast<int>(splitMix64(static_cast<uint64_t>(beat) ^ (static_cast<uint64_t>(y) << 32)) % static_cast<uint64_t>(width)) : 0;
            for (int i = 0; i < width; ++i) {
                const CellPos cell{x0 + (from + i) % width, y, 0};
                if (!plants_.has(cell)) {
                    continue;
                }
                float tx = 0.0f, ty = 0.0f, radius = 0.0f, height = 0.0f;
                const bool tree = plants_.trunkOf(cell, tx, ty, radius, height);
                if (!tree) {
                    tx = static_cast<float>(cell.x) + 0.5f;
                    ty = static_cast<float>(cell.y) + 0.5f;
                    if (torn >= 3 * rules_.trees || defs_.get(plants_.defAt(cell)).text("plant.harvestedThingDef").empty()) {
                        continue;  // grass lies down and gets up again
                    }
                } else if (felled >= rules_.trees) {
                    continue;
                }
                const CycloneWind w = windOn(tx, ty, 0, tree ? 0.6f * height : 0.5f);
                const float v = w.speed();
                const float can = (tree ? rules_.treeSpeed + rules_.treePerRadius * radius : rules_.cropSpeed) * (0.85f + 0.35f * chance(cycloneCell(cell), 5));
                if (v <= can) {
                    continue;
                }
                // A tree snaps; a crop is torn to pieces bit by bit.
                const int most = plants_.maxHitPoints(cell);
                if (combat_.hurtPlant(cell, tree ? most : std::max(1, most / 3), tx - w.x / v, ty - w.y / v) || !tree) {
                    ++(tree ? felled : torn);
                }
            }
        }
    }
}

// Picks a loose thing up. True when it flies.
bool CycloneSystem::spared(Entity thing) const {
    return spares_ != nullptr && !storms_.empty() && std::all_of(storms_.begin(), storms_.end(), [&](const CycloneStorm& c) { return (*spares_)(c.caster, thing); });
}

bool CycloneSystem::sparesBuilt() const {
    return spares_ != nullptr && !storms_.empty() && std::all_of(storms_.begin(), storms_.end(), [&](const CycloneStorm& c) { return spares_->buildings(c.caster); });
}

bool CycloneSystem::blown(Entity thing) {
    const entt::registry& reg = things_.registry();
    const Position& at = reg.get<Position>(thing);
    const CycloneWind w = windOn(at.x, at.y, at.level, 0.5f);
    const float v = w.speed();
    if (v < 12.0f) {
        return false;
    }
    float hx = 0.0f, hy = 0.0f, hz = 0.0f;
    flung_.halfSize(thing, hx, hy, hz);
    const float kg = std::max(0.05f, flung_.massKg(thing));
    const float side = 4.0f * hz * std::max(hx, hy), flat = 4.0f * hx * hy;
    const float push = cyclone::kAir * 1.1f * side * v * v;
    const float lift = cyclone::kAir * 0.6f * flat * v * v;
    if (push < rules_.friction * std::max(0.0f, kg * kCycloneGravity - lift)) {
        return false;
    }
    const uint64_t id = entt::to_integral(thing);
    const float share = 0.12f + 0.12f * chance(id ^ static_cast<uint64_t>(time_.steps), 6);
    const float up = 2.0f + 2.5f * chance(id ^ static_cast<uint64_t>(time_.steps), 7) + std::min(5.0f, 0.35f * w.up);
    return flung_.fling(thing, w.x * share, w.y * share, up, kNoEntity);
}

void CycloneSystem::loose(int beat) {
    if (sparesBuilt()) {
        return;
    }
    if (static_cast<int>(flung_.bodies().size()) >= rules_.flying) {
        return;
    }
    const entt::registry& reg = things_.registry();
    std::vector<std::pair<uint64_t, Entity>> found;
    for (const auto [e, thing, at] : reg.view<const Thing, const Position>().each()) {
        if (thing.category == ThingCategory::Pawn || static_cast<int>(entt::to_integral(e) % static_cast<uint32_t>(kCycloneSlices)) != beat || !near(at.x, at.y)) {
            continue;
        }
        const CellPos cell = cellOf(at);
        if (map_.inBounds(cell) && map_.roof(cell) != Roof::None) {
            continue;
        }
        found.emplace_back(splitMix64(static_cast<uint64_t>(entt::to_integral(e)) ^ static_cast<uint64_t>(time_.steps)), e);
    }
    std::sort(found.begin(), found.end());
    int went = 0;
    for (const auto& [order, e] : found) {
        if (went >= 3 || static_cast<int>(flung_.bodies().size()) >= rules_.flying) {
            break;
        }
        if (flung_.loose(e) && blown(e)) {
            ++went;
        }
    }
}

void CycloneSystem::people() {
    entt::registry& reg = things_.registry();
    std::vector<Entity> pawns;
    for (const auto [e, at, posture] : reg.view<const Position, const Posture>().each()) {
        (void)posture;
        if (near(at.x, at.y) && !reg.all_of<Thrown>(e)) {
            pawns.push_back(e);
        }
    }
    std::sort(pawns.begin(), pawns.end());
    for (const Entity e : pawns) {
        const Position at = reg.get<Position>(e);
        const bool own = std::any_of(storms_.begin(), storms_.end(), [&](const CycloneStorm& c) { return c.caster == e; });
        const CycloneWind w = windOn(at.x, at.y, at.level, 1.0f);
        const float v = w.speed();
        if (own || v < rules_.staggerSpeed || spared(e)) {
            continue;
        }
        const Posture& posture = reg.get<Posture>(e);
        const bool lies = posture.stance == Stance::Prone;
        const float kg = bodyMassKg(defs_.get(reg.get<Thing>(e).def));
        // Weight goes with the cube of size and the wind's grip with its square.
        const float size = std::cbrt(std::max(5.0f, kg) / 70.0f);
        const float can = rules_.throwSpeed * std::sqrt(size) * (lies ? rules_.proneFactor : posture.stance == Stance::Crouching ? 1.12f : 1.0f);
        const uint64_t roll = static_cast<uint64_t>(entt::to_integral(e)) ^ (static_cast<uint64_t>(time_.steps) << 20);
        if (v > can * (0.95f + 0.2f * chance(roll, 8))) {
            thrown_.fling(e, w.x * 0.16f, w.y * 0.16f, 2.6f + 1.4f * chance(roll, 9), lies ? 0.3f : 0.9f, ThrowCause::Wind, kNoEntity);
        } else if (!lies && chance(roll, 10) < 0.06f + 0.3f * (v - rules_.staggerSpeed) / std::max(1.0f, can - rules_.staggerSpeed)) {
            HitFrom from;
            from.known = true;
            from.x = at.x - w.x / v;
            from.y = at.y - w.y / v;
            combat_.stagger(e, HitFrom{true, from.x, from.y, from.blow, true});
        }
    }
}

// Boards, sheets and stones off a house go with the wind and strike who stands downwind in the open. What is seen flying is only a
// picture (CycloneDebris.h); who is hit is reckoned here, at most one piece a person at a time.
void CycloneSystem::boards(Rng& rng) {
    if (shed_.empty()) {
        return;
    }
    entt::registry& reg = things_.registry();
    std::vector<Entity> pawns;
    for (const auto [e, at, posture] : reg.view<const Position, const Posture>().each()) {
        (void)posture;
        if (near(at.x, at.y) && windOn(at.x, at.y, at.level, 1.0f).speed() > rules_.shelterSpeed) {
            pawns.push_back(e);
        }
    }
    std::sort(pawns.begin(), pawns.end());
    for (const Entity e : pawns) {
        const Position at = reg.get<Position>(e);
        if (std::any_of(storms_.begin(), storms_.end(), [&](const CycloneStorm& c) { return c.caster == e; }) || spared(e)) {
            continue;
        }
        for (const Shed& s : shed_) {
            const float dx = at.x - s.x, dy = at.y - s.y;
            const float way = dx * dx + dy * dy;
            if (s.level != at.level || way < 0.25f || way > rules_.boardReach * rules_.boardReach) {
                continue;
            }
            const CycloneWind w = windAt(s.x, s.y, 2.0f);
            const float v = std::max(1.0f, w.speed());
            const float along = (dx * w.x + dy * w.y) / v;
            const float aside = std::fabs(dx * w.y - dy * w.x) / v;
            const float wide = 0.8f + 0.25f * along;  // they scatter
            if (along <= 0.0f || aside > wide || chance(entt::to_integral(e) ^ (static_cast<uint64_t>(time_.steps) << 20) ^ (static_cast<uint64_t>(&s - shed_.data()) << 50), 12) > rules_.boardChance) {
                continue;
            }
            FlungSystem::Blow blow;
            blow.kg = rules_.boardKg;
            blow.vx = w.x * rules_.boardSpeed;
            blow.vy = w.y * rules_.boardSpeed;
            blow.hardness = flung_.hardnessOf(FlungStuff::Wood);
            (void)flung_.strikePawn(e, -1, blow, rng);
            break;
        }
    }
}

float CycloneSystem::moveFactor(Entity pawn) const {
    if (storms_.empty()) {
        return 1.0f;
    }
    const entt::registry& reg = things_.registry();
    const Position* at = reg.valid(pawn) ? reg.try_get<Position>(pawn) : nullptr;
    if (at == nullptr || !near(at->x, at->y) || std::any_of(storms_.begin(), storms_.end(), [&](const CycloneStorm& c) { return c.caster == pawn; })) {
        return 1.0f;
    }
    const CycloneWind w = windOn(at->x, at->y, at->level, 1.0f);
    const float v = w.speed();
    if (v <= rules_.slowSpeed) {
        return 1.0f;
    }
    const float hard = std::min(1.0f, (v - rules_.slowSpeed) / std::max(1.0f, rules_.throwSpeed - rules_.slowSpeed));
    const Mover* mover = reg.try_get<Mover>(pawn);
    const float pace = mover != nullptr ? std::sqrt(mover->vx * mover->vx + mover->vy * mover->vy) : 0.0f;
    const float with = pace > 1.0e-4f ? (mover->vx * w.x + mover->vy * w.y) / (pace * v) : 0.0f;  // -1 right against it, 1 with it
    return 1.0f - hard * (0.42f - 0.58f * with) * rules_.slowMost;
}

void CycloneSystem::restore(Saved saved) {
    storms_ = std::move(saved.storms);
    next_ = std::max(1u, saved.next);
}

void CycloneSystem::hashState(StateHasher& h) const {
    if (storms_.empty()) {
        return;
    }
    for (const CycloneStorm& c : storms_) {
        h.add(static_cast<uint64_t>(c.id));
        h.add(static_cast<int>(c.kind));
        for (const float v : {c.x, c.y, c.dirX, c.dirY, c.travel, c.core, c.outer, c.peak, c.spin, c.strength}) {
            h.add(v);
        }
        for (const int v : {c.wait, c.age, c.life, c.fade}) {
            h.add(v);
        }
        h.add(c.crosses);
        h.add(c.weather);
        h.add(static_cast<uint64_t>(entt::to_integral(c.caster)));
        h.add(static_cast<uint64_t>(c.seed));
    }
}

}  // namespace colony
