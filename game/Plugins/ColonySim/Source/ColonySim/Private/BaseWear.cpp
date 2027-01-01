#include "ColonySim/BaseWear.h"

#include "ColonySim/Clock.h"
#include "ColonySim/Construction.h"
#include "ColonySim/Fire.h"
#include "ColonySim/Floors.h"
#include "ColonySim/Fuel.h"
#include "ColonySim/Hash.h"
#include "ColonySim/Health.h"
#include "ColonySim/Jobs.h"
#include "ColonySim/Map.h"
#include "ColonySim/Random.h"
#include "ColonySim/Things.h"

#include <algorithm>
#include <cmath>

namespace colony {

namespace {

// Names are prefixed because Unreal's unity builds merge .cpp files together.

constexpr int kBaseWearSideX[4] = {0, 1, 0, -1};  // north, east, south, west
constexpr int kBaseWearSideY[4] = {1, 0, -1, 0};
constexpr float kBaseWearGone = 0.002f;  // a path or a smudge fainter than this is forgotten

// Takes `share` of what is left to go.
void baseWearGrow(float& mark, float share) {
    if (share > 0.0f) {
        mark += (1.0f - mark) * std::min(share, 1.0f);
    }
}

void baseWearGrowTo(float& mark, float cap, float share) {
    if (mark < cap && share > 0.0f) {
        mark += (cap - mark) * std::min(share, 1.0f);
    }
}

void baseWearKeep(WearMarks& m, float share) {
    m.stain *= share;
    m.moss *= share;
    m.touch *= share;
    m.soot *= share;
}

// 0 to 1, always the same for a cell of a map.
float baseWearVary(uint64_t seed, int key, uint64_t what) {
    return static_cast<float>(splitMix64(splitMix64(seed ^ what) ^ static_cast<uint64_t>(static_cast<uint32_t>(key))) >> 40) / static_cast<float>(1ULL << 24);
}

bool baseWearHandWork(JobType type) {
    switch (type) {
        case JobType::DoBill:
        case JobType::Research:
        case JobType::DeepWork:
        case JobType::RepairGear:
        case JobType::MendWorn:
        case JobType::ManArtillery:
        case JobType::Refuel:
            return true;
        default:
            return false;
    }
}

uint8_t baseWearByte(float v) {
    return static_cast<uint8_t>(std::clamp(v, 0.0f, 1.0f) * 255.0f + 0.5f);
}

bool baseWearMark(float v) {
    return v >= 0.0f && v <= 1.0f;  // false for NaN too
}

}  // namespace

BaseWearNumbers BaseWearNumbers::read(const DefDatabase& defs) {
    BaseWearNumbers n;
    const Def* def = defs.find("Rules", "BaseWearRules");
    if (def == nullptr) {
        return n;
    }
    const auto num = [&](const char* path, float& into) { into = static_cast<float>(def->number(path, into)); };
    num("stainPerDay", n.stainPerDay);
    num("stainPerRainDay", n.stainPerRainDay);
    num("damagedStainFactor", n.damagedStainFactor);
    num("wetMemoryDays", n.wetMemoryDays);
    num("dampPerWetShare", n.dampPerWetShare);
    num("mossPerDay", n.mossPerDay);
    num("mossDiesPerDay", n.mossDiesPerDay);
    num("mossMinC", n.mossMinC);
    num("mossFullC", n.mossFullC);
    num("stainStuff.wood", n.stainStuff[0]);
    num("stainStuff.stone", n.stainStuff[1]);
    num("stainStuff.metal", n.stainStuff[2]);
    num("stainStuff.other", n.stainStuff[3]);
    num("mossStuff.wood", n.mossStuff[0]);
    num("mossStuff.stone", n.mossStuff[1]);
    num("mossStuff.metal", n.mossStuff[2]);
    num("mossStuff.other", n.mossStuff[3]);
    num("openShade", n.openShade);
    num("sunSideShade", n.sunSideShade);
    num("besideShade", n.besideShade);
    num("treeShade", n.treeShade);
    num("waterShade", n.waterShade);
    num("shadeVary", n.shadeVary);
    num("floorTread", n.floorTread);
    num("groundTread", n.groundTread);
    num("groundRegrowDays", n.groundRegrowDays);
    num("doorTouch", n.doorTouch);
    num("jambTouch", n.jambTouch);
    num("passTouch", n.passTouch);
    num("workTouch", n.workTouch);
    num("fireSoot", n.fireSoot);
    num("flameSootPerHour", n.flameSootPerHour);
    num("sootWashPerRainDay", n.sootWashPerRainDay);
    num("cleanTouch", n.cleanTouch);
    num("cleanSoot", n.cleanSoot);
    num("mendFactor", n.mendFactor);
    num("mendedKeeps", n.mendedKeeps);
    num("ruinStain", n.ruinStain);
    num("ruinMoss", n.ruinMoss);
    return n;
}

BaseWear::BaseWear(const Map& map, Things& things, const Floors& floors, const DefDatabase& defs, uint64_t seed)
    : map_(map), things_(things), floors_(floors), defs_(defs), numbers_(BaseWearNumbers::read(defs)), seed_(splitMix64(seed ^ 0xBA5E3EA2ULL)) {
    stuff_.assign(defs.size(), WearStuff::Other);
    sootCap_.assign(defs.size(), 0.0f);
    floorKind_.assign(defs.size(), 0);
    for (const DefId id : defs.idsOfKind("Terrain")) {
        const std::string step = defs.get(id).text("visual.sound.step");
        floorKind_[id.value] = step == "Step_Wood" ? 1 : step == "Step_Tile" || step == "Step_Stone" ? 2 : step == "Step_Metal" ? 3 : 0;
    }
    const Def* rules = defs.find("Rules", "BaseWearRules");
    for (const DefId id : defs.idsOfKind("Things")) {
        const Def& d = defs.get(id);
        for (size_t i = 0; i < d.count("stuffProps.categories"); ++i) {
            const std::string cat = d.textAt("stuffProps.categories", i);
            if (cat == "Metallic") {
                stuff_[id.value] = WearStuff::Metal;
            } else if (cat == "Woody") {
                stuff_[id.value] = WearStuff::Wood;
            } else if (cat == "Stony") {
                stuff_[id.value] = WearStuff::Stone;
            }
        }
        if (rules != nullptr) {
            sootCap_[id.value] = std::clamp(static_cast<float>(rules->number(("soot." + d.defName()).c_str(), 0.0)), 0.0f, 1.0f);
        }
    }
}

int BaseWear::keyOf(CellPos c) const { return map_.index(c) + c.level * map_.width() * map_.height(); }

CellPos BaseWear::cellOfKey(int key) const {
    const int area = map_.width() * map_.height();
    return map_.cellAt(key % area, key / area);
}

// Out in the weather: air, not a wall or rock, nothing over it.
bool BaseWear::open(CellPos c) const {
    return map_.inBounds(c) && map_.roof(c) == Roof::None && map_.passage(c) != Passage::Blocked && map_.terrain(c) != Terrain::Rock;
}

bool BaseWear::softGround(CellPos c) const {
    if (!map_.onGround(c) || map_.passage(c) == Passage::Blocked || floors_.at(c).valid() || map_.hasDeck(c)) {
        return false;
    }
    switch (map_.terrain(c)) {
        case Terrain::Soil:
        case Terrain::Sand:
        case Terrain::Mud:
        case Terrain::Marsh: return true;
        default: return false;
    }
}

WearStuff BaseWear::stuffOf(Entity building) const {
    const entt::registry& reg = things_.registry();
    if (!reg.valid(building)) {
        return WearStuff::Other;
    }
    const BuiltOf* of = reg.try_get<BuiltOf>(building);
    return of != nullptr && of->stuff.valid() && of->stuff.value < stuff_.size() ? stuff_[of->stuff.value] : WearStuff::Other;
}

WearMarks* BaseWear::piece(CellPos c) {
    if (!map_.inBounds(c)) {
        return nullptr;
    }
    const Entity there = map_.buildingAt(c);
    if (there == kNoEntity) {
        return nullptr;
    }
    WearMarks& m = pieces_[keyOf(c)];
    const uint32_t id = static_cast<uint32_t>(entt::to_integral(there));
    if (m.thing != id) {
        m = WearMarks{};
        m.thing = id;
        // Ruins and wreckage were old before anyone came, and so were a faction's towns (`mapFeature`).
        const Thing* what = things_.registry().valid(there) ? things_.registry().try_get<Thing>(there) : nullptr;
        if (what != nullptr && (things_.registry().all_of<Unowned>(there) || defs_.get(what->def).flag("mapFeature"))) {
            const int key = keyOf(c);
            const WearStuff s = stuffOf(there);
            m.stain = std::clamp(numbers_.ruinStain * (0.6f + 0.6f * baseWearVary(seed_, key, 1)), 0.0f, 1.0f);
            m.moss = std::clamp(numbers_.ruinMoss * numbers_.mossStuff[static_cast<size_t>(s)] * (0.4f + 0.8f * baseWearVary(seed_, key, 2)), 0.0f, 1.0f);
        }
    }
    return &m;
}

const WearMarks* BaseWear::marksAt(CellPos c) const {
    if (!map_.inBounds(c)) {
        return nullptr;
    }
    const auto it = pieces_.find(keyOf(c));
    const Entity there = map_.buildingAt(c);
    return it != pieces_.end() && there != kNoEntity && it->second.thing == static_cast<uint32_t>(entt::to_integral(there)) ? &it->second : nullptr;
}

GroundWear BaseWear::groundAt(CellPos c) const {
    const auto it = map_.inBounds(c) ? ground_.find(keyOf(c)) : ground_.end();
    return it != ground_.end() ? it->second : GroundWear{};
}

float BaseWear::roofAgeAt(CellPos c) const {
    const auto it = map_.inBounds(c) ? roofs_.find(keyOf(c)) : roofs_.end();
    return it != roofs_.end() ? it->second : 0.0f;
}

float BaseWear::shadeAt(CellPos c) const {
    if (!open(c)) {
        return 0.0f;
    }
    const auto stands = [&](int dx, int dy) {
        const CellPos n{c.x + dx, c.y + dy, c.level};
        return map_.inBounds(n) && (map_.passage(n) == Passage::Blocked || map_.terrain(n) == Terrain::Rock);
    };
    float shade = numbers_.openShade;
    shade += stands(0, -1) || stands(0, -2) ? numbers_.sunSideShade : 0.0f;
    shade += stands(1, 0) ? numbers_.besideShade : 0.0f;
    shade += stands(-1, 0) ? numbers_.besideShade : 0.0f;
    if (c.level == 0) {
        bool tree = false;
        bool water = false;
        for (int dy = -3; dy <= 3; ++dy) {
            for (int dx = -3; dx <= 3; ++dx) {
                const CellPos n{c.x + dx, c.y + dy, 0};
                if (!map_.inBounds(n)) {
                    continue;
                }
                tree = tree || (std::abs(dx) <= 2 && std::abs(dy) <= 2 && map_.hasTrunk(n));
                const Terrain t = map_.terrain(n);
                water = water || t == Terrain::Water || t == Terrain::ShallowWater || t == Terrain::Marsh || t == Terrain::Mud;
            }
        }
        shade += (tree ? numbers_.treeShade : 0.0f) + (water ? numbers_.waterShade : 0.0f);
    }
    shade += numbers_.shadeVary * (2.0f * baseWearVary(seed_, keyOf(c), 3) - 1.0f);
    return std::clamp(shade, 0.05f, 1.0f);
}

float BaseWear::dampAt(CellPos c) const { return shadeAt(c) * std::min(1.0f, wetSpell_ * numbers_.dampPerWetShare); }

// ---- Feet, hands and flames ---------------------------------------------------------------------------------------

void BaseWear::passed(CellPos c) {
    if (!map_.inBounds(c) || c.level >= Map::kLevels) {
        return;  // no paths kept on the floating tops
    }
    if (softGround(c)) {
        float& tread = ground_[keyOf(c)].tread;
        tread = std::min(1.0f, tread + numbers_.groundTread);
    } else if (c.level > 0 || floors_.at(c).valid()) {
        baseWearGrow(ground_[keyOf(c)].tread, numbers_.floorTread);
    }
    const bool door = map_.isDoor(c);
    if (WearMarks* m = piece(c)) {
        baseWearGrow(m->touch, door ? numbers_.doorTouch : numbers_.passTouch);
    }
    for (int i = 0; i < 4; ++i) {
        if (WearMarks* m = piece(CellPos{c.x + kBaseWearSideX[i], c.y + kBaseWearSideY[i], c.level})) {
            baseWearGrow(m->touch, door ? numbers_.jambTouch : numbers_.passTouch);
        }
    }
}

void BaseWear::walk() {
    const entt::registry& reg = things_.registry();
    // In id order: `passed` changes marks shared by neighbouring cells.
    std::map<uint32_t, int> now;
    for (const auto [entity, health, pos] : reg.view<const Health, const Position>().each()) {
        if (health.dead || health.downed) {
            continue;
        }
        const CellPos c = cellOf(pos);
        now.emplace(static_cast<uint32_t>(entt::to_integral(entity)), map_.inBounds(c) ? keyOf(c) : -1);
    }
    for (const auto& [id, key] : now) {
        const auto was = walkers_.find(id);
        if (key >= 0 && was != walkers_.end() && was->second != key) {
            passed(cellOfKey(key));
        }
    }
    walkers_ = std::move(now);
}

void BaseWear::minute() {
    const entt::registry& reg = things_.registry();
    // Work at a bench: its near side and the floor before it.
    std::vector<std::pair<uint32_t, CellPos>> workers;
    for (const auto [entity, worker, pos] : reg.view<const Worker, const Position>().each()) {
        if (baseWearHandWork(worker.job.type) && worker.job.progress > 0.0f) {
            workers.emplace_back(static_cast<uint32_t>(entt::to_integral(entity)), cellOf(pos));
        }
    }
    std::sort(workers.begin(), workers.end(), [](const auto& a, const auto& b) { return a.first < b.first; });
    for (const auto& [id, c] : workers) {
        const Job& job = reg.get<Worker>(static_cast<Entity>(id)).job;
        const Entity at = job.site != kNoEntity ? job.site : job.thing;
        const Footprint* print = reg.valid(at) ? reg.try_get<Footprint>(at) : nullptr;
        if (print == nullptr || !map_.inBounds(c)) {
            continue;
        }
        const CellRect r = print->rect();
        const CellPos near{std::clamp(c.x, r.minX, r.minX + r.sizeX - 1), std::clamp(c.y, r.minY, r.minY + r.sizeY - 1), r.level};
        if (near.level != c.level || std::abs(near.x - c.x) > 1 || std::abs(near.y - c.y) > 1) {
            continue;  // still on its way
        }
        if (WearMarks* m = piece(near)) {
            baseWearGrow(m->touch, numbers_.workTouch);
        }
        if (!softGround(c) && (c.level > 0 || floors_.at(c).valid())) {
            baseWearGrow(ground_[keyOf(c)].tread, numbers_.workTouch);
        }
    }
    if (fire_ == nullptr) {
        return;
    }
    for (const auto& [index, flame] : fire_->all()) {
        const CellPos c = map_.cellAt(index);
        for (int dy = -1; dy <= 1; ++dy) {
            for (int dx = -1; dx <= 1; ++dx) {
                if (WearMarks* m = piece(CellPos{c.x + dx, c.y + dy, 0})) {
                    baseWearGrow(m->soot, numbers_.fireSoot * flame.size);
                }
            }
        }
        if (floors_.at(c).valid()) {
            baseWearGrow(ground_[index].soot, 2.0f * numbers_.fireSoot * flame.size);
        }
    }
}

// ---- Weather and growth -------------------------------------------------------------------------------------------

// Every cell of every building has its marks, and those of buildings that are gone go too.
void BaseWear::syncPieces() {
    const entt::registry& reg = things_.registry();
    for (auto it = pieces_.begin(); it != pieces_.end();) {
        const Entity there = map_.buildingAt(cellOfKey(it->first));
        it = there == kNoEntity || static_cast<uint32_t>(entt::to_integral(there)) != it->second.thing ? pieces_.erase(it) : std::next(it);
    }
    for (const auto [entity, print, thing, pos] : reg.view<const Footprint, const Thing, const Position>().each()) {
        (void)pos;
        if (thing.category != ThingCategory::Building || reg.all_of<ConstructionSite>(entity)) {
            continue;
        }
        const CellRect r = print.rect();
        if (r.level >= Map::kLevels) {
            continue;  // a brood mound in the insect lair, or a thing on a floating rock: no colony's base
        }
        for (int y = r.minY; y < r.minY + r.sizeY; ++y) {
            for (int x = r.minX; x < r.minX + r.sizeX; ++x) {
                piece(CellPos{x, y, r.level});
            }
        }
    }
}

void BaseWear::hour(float rainRate, float outdoorC) {
    constexpr float kDay = 1.0f / 24.0f;  // an hour, in days
    const entt::registry& reg = things_.registry();
    const float rain = std::clamp(rainRate, 0.0f, 2.0f);
    wetSpell_ += ((rain > 0.01f ? 1.0f : 0.0f) - wetSpell_) * std::min(1.0f, kDay / std::max(numbers_.wetMemoryDays, kDay));
    syncPieces();

    const float warm = std::clamp((outdoorC - numbers_.mossMinC) / std::max(numbers_.mossFullC - numbers_.mossMinC, 0.1f), 0.0f, 1.0f);
    const float weather = (numbers_.stainPerDay + numbers_.stainPerRainDay * rain) * kDay;
    const float wash = 1.0f - std::min(1.0f, numbers_.sootWashPerRainDay * rain * kDay);
    for (auto& [key, m] : pieces_) {
        const CellPos c = cellOfKey(key);
        bool out = map_.roof(c) == Roof::None;
        float damp = 0.0f;
        for (int i = 0; i < 4; ++i) {
            const CellPos side{c.x + kBaseWearSideX[i], c.y + kBaseWearSideY[i], c.level};
            if (open(side)) {
                out = true;
                damp = std::max(damp, dampAt(side));
            }
        }
        if (!out) {
            continue;  // indoors nothing weathers
        }
        const Entity building = static_cast<Entity>(m.thing);
        const size_t s = static_cast<size_t>(stuffOf(building));
        float hurt = 0.0f;
        if (const HitPoints* hp = reg.try_get<HitPoints>(building); hp != nullptr && hp->max > 0) {
            hurt = std::clamp(1.0f - static_cast<float>(hp->current) / static_cast<float>(hp->max), 0.0f, 1.0f);
        }
        baseWearGrow(m.stain, weather * numbers_.stainStuff[s] * (1.0f + numbers_.damagedStainFactor * hurt));
        const float mossTo = std::min(1.0f, damp) * numbers_.mossStuff[s];
        if (m.moss < mossTo) {
            baseWearGrowTo(m.moss, mossTo, numbers_.mossPerDay * kDay * warm);
        } else {
            m.moss += (mossTo - m.moss) * std::min(1.0f, numbers_.mossDiesPerDay * kDay);
        }
        m.soot *= wash;
    }

    // Lit torches, campfires, stoves: soot on themselves and on what stands beside them.
    if (fuel_ != nullptr) {
        std::vector<uint32_t> lit;
        for (const auto [entity, fuel, thing, pos] : reg.view<const Fuel, const Thing, const Position>().each()) {
            (void)pos;
            if (fuel.amount > 0.0f && thing.def.value < sootCap_.size() && sootCap_[thing.def.value] > 0.0f && reg.all_of<Footprint>(entity) &&
                !reg.all_of<ConstructionSite>(entity)) {
                lit.push_back(static_cast<uint32_t>(entt::to_integral(entity)));
            }
        }
        std::sort(lit.begin(), lit.end());
        for (const uint32_t id : lit) {
            const Entity entity = static_cast<Entity>(id);
            const float cap = sootCap_[reg.get<Thing>(entity).def.value];
            const CellRect r = reg.get<Footprint>(entity).rect();
            if (r.level >= Map::kLevels) {
                continue;
            }
            for (int y = r.minY - 1; y <= r.minY + r.sizeY; ++y) {
                for (int x = r.minX - 1; x <= r.minX + r.sizeX; ++x) {
                    if (WearMarks* m = piece(CellPos{x, y, r.level})) {
                        baseWearGrowTo(m->soot, cap, numbers_.flameSootPerHour);
                    }
                }
            }
        }
    }

    // Paths grow over; a floor taken up or built over takes its marks with it.
    const float regrow = numbers_.groundRegrowDays > 0.0f ? kDay / numbers_.groundRegrowDays : 1.0f;
    for (auto it = ground_.begin(); it != ground_.end();) {
        const CellPos c = cellOfKey(it->first);
        GroundWear& g = it->second;
        if (softGround(c)) {
            g.tread = std::max(0.0f, g.tread - regrow);
            g.soot *= wash;
        } else if (c.level > 0 ? !map_.upperFloor(c) : !floors_.at(c).valid()) {
            g = GroundWear{};
        }
        it = g.tread < kBaseWearGone && g.soot < kBaseWearGone && softGround(c) ? ground_.erase(it) : (g.tread <= 0.0f && g.soot <= 0.0f ? ground_.erase(it) : std::next(it));
    }

    // The tops of roofs.
    for (int level = 0; level < Map::kLevels; ++level) {
        for (int y = 0; y < map_.height(); ++y) {
            for (int x = 0; x < map_.width(); ++x) {
                const CellPos c{x, y, level};
                if (level > 0 && !map_.hasUpperChunk(c)) {
                    x |= Map::kUpperChunk - 1;  // nothing built in the rest of this chunk's row
                    continue;
                }
                if (map_.roof(c) == Roof::Thin && !map_.floorAbove(c)) {
                    baseWearGrow(roofs_[keyOf(c)], weather);
                }
            }
        }
    }
    for (auto it = roofs_.begin(); it != roofs_.end();) {
        const CellPos c = cellOfKey(it->first);
        it = map_.roof(c) != Roof::Thin || map_.floorAbove(c) ? roofs_.erase(it) : std::next(it);
    }
    ++changes_;
}

void BaseWear::step(int64_t now, float rainRate, float outdoorC) {
    walk();
    if (now % 60 == 0) {
        minute();
    }
    if (now % kSecondsPerHour == 0) {
        hour(rainRate, outdoorC);
    }
}

// ---- Taking marks off ---------------------------------------------------------------------------------------------

void BaseWear::cleaned(CellPos c) {
    if (!map_.inBounds(c)) {
        return;
    }
    if (const auto it = ground_.find(keyOf(c)); it != ground_.end()) {
        it->second.soot *= numbers_.cleanSoot;
    }
    for (int i = 0; i < 4; ++i) {
        const CellPos side{c.x + kBaseWearSideX[i], c.y + kBaseWearSideY[i], c.level};
        if (marksAt(side) != nullptr) {
            WearMarks& m = pieces_[keyOf(side)];
            m.touch *= numbers_.cleanTouch;
            m.soot *= numbers_.cleanSoot;
        }
    }
    ++changes_;
}

void BaseWear::mended(Entity building, int hp, int maxHp, bool whole) {
    const entt::registry& reg = things_.registry();
    const Footprint* print = reg.valid(building) ? reg.try_get<Footprint>(building) : nullptr;
    if (print == nullptr || maxHp <= 0 || (hp <= 0 && !whole)) {
        return;
    }
    const float share = static_cast<float>(std::max(hp, 0)) / static_cast<float>(maxHp);
    const float keep = std::max(0.0f, 1.0f - share * numbers_.mendFactor) * (whole ? numbers_.mendedKeeps : 1.0f);
    const CellRect r = print->rect();
    for (int y = r.minY; y < r.minY + r.sizeY; ++y) {
        for (int x = r.minX; x < r.minX + r.sizeX; ++x) {
            const CellPos c{x, y, r.level};
            if (marksAt(c) != nullptr) {
                baseWearKeep(pieces_[keyOf(c)], keep);
            }
        }
    }
    if (whole) {
        ++changes_;
    }
}

// ---- Drawing ------------------------------------------------------------------------------------------------------

bool BaseWear::writeTexels(int level, std::vector<uint8_t>& pieces, std::vector<uint8_t>& ground) const {
    const int w = map_.width();
    const int h = map_.height();
    const int area = w * h;
    const int from = level * area;
    const int to = from + area;
    if (level < 0 || level >= Map::kLevels ||
        (level > 0 && pieces_.lower_bound(from) == pieces_.lower_bound(to) && ground_.lower_bound(from) == ground_.lower_bound(to) &&
         roofs_.lower_bound(from) == roofs_.lower_bound(to))) {
        return false;
    }
    pieces.assign(static_cast<size_t>(area) * 4, 0);
    ground.assign(static_cast<size_t>(area) * 4, 0);
    const auto put = [](uint8_t* t, float r, float g, float b, float a) {
        t[0] = baseWearByte(b);
        t[1] = baseWearByte(g);
        t[2] = baseWearByte(r);
        t[3] = baseWearByte(a);
    };
    const float wet = std::min(1.0f, wetSpell_ * numbers_.dampPerWetShare);
    const auto end = pieces_.lower_bound(to);
    for (auto it = pieces_.lower_bound(from); it != end; ++it) {
        const CellPos c = cellOfKey(it->first);
        if (const WearMarks* own = marksAt(c)) {
            put(&pieces[static_cast<size_t>(it->first - from) * 4], own->stain, own->moss, own->touch, own->soot);
        }
        for (int dy = -1; dy <= 1; ++dy) {
            for (int dx = -1; dx <= 1; ++dx) {
                const CellPos n{c.x + dx, c.y + dy, level};
                if ((dx == 0 && dy == 0) || !map_.inBounds(n)) {
                    continue;
                }
                const size_t at = static_cast<size_t>(map_.index(n)) * 4;
                if (ground[at + 1] == 0 && open(n)) {
                    // At least 1: the material reads "in the open" from it, even in a dry spell.
                    ground[at + 1] = std::max<uint8_t>(1, baseWearByte(shadeAt(n) * wet));
                }
                if (dx != 0 && dy != 0) {
                    continue;
                }
                if (marksAt(n) != nullptr) {
                    continue;
                }
                float sum[4] = {0.0f, 0.0f, 0.0f, 0.0f};
                float count = 0.0f;
                for (int i = 0; i < 4; ++i) {
                    if (const WearMarks* m = marksAt(CellPos{n.x + kBaseWearSideX[i], n.y + kBaseWearSideY[i], level})) {
                        sum[0] += m->stain;
                        sum[1] += m->moss;
                        sum[2] += m->touch;
                        sum[3] += m->soot;
                        count += 1.0f;
                    }
                }
                if (count > 0.0f) {
                    put(&pieces[at], sum[0] / count, sum[1] / count, sum[2] / count, sum[3] / count);
                }
            }
        }
    }
    for (auto it = ground_.lower_bound(from); it != ground_.lower_bound(to); ++it) {
        uint8_t* t = &ground[static_cast<size_t>(it->first - from) * 4];
        t[2] = softGround(cellOfKey(it->first)) ? uint8_t{0} : baseWearByte(it->second.tread);
        t[0] = baseWearByte(it->second.soot);
    }
    for (auto it = roofs_.lower_bound(from); it != roofs_.lower_bound(to); ++it) {
        // Out over the eaves too, which hang past the walls.
        const CellPos c = cellOfKey(it->first);
        const uint8_t age = baseWearByte(it->second);
        for (int dy = -1; dy <= 1; ++dy) {
            for (int dx = -1; dx <= 1; ++dx) {
                const CellPos n{c.x + dx, c.y + dy, level};
                if (map_.inBounds(n)) {
                    uint8_t& a = ground[static_cast<size_t>(map_.index(n)) * 4 + 3];
                    a = std::max(a, age);
                }
            }
        }
    }
    return true;
}

uint8_t BaseWear::floorKind(CellPos c) const {
    DefId def = floors_.at(c);
    if (!def.valid() && c.level > 0) {
        def = map_.upperFloorStyle(c);
    }
    if (!def.valid() || def.value >= floorKind_.size()) {
        return map_.upperFloor(c) ? uint8_t{4} : uint8_t{0};
    }
    // A floor of cloth (carpet) has no kind: it is not hard enough to show any of this.
    const DefId stuff = floors_.stuffAt(c);
    if (floorKind_[def.value] != 0 && stuff.valid() && stuff.value < stuff_.size() && stuff_[stuff.value] != WearStuff::Other) {
        return static_cast<uint8_t>(static_cast<int>(stuff_[stuff.value]) + 1);
    }
    return floorKind_[def.value];
}

bool BaseWear::writeKinds(int level, std::vector<uint8_t>& out) const {
    if (level < 0 || level >= Map::kLevels) {
        return false;
    }
    out.assign(static_cast<size_t>(map_.width()) * static_cast<size_t>(map_.height()), 0);
    bool any = level == 0;
    for (int y = 0; y < map_.height(); ++y) {
        for (int x = 0; x < map_.width(); ++x) {
            const CellPos c{x, y, level};
            if (level > 0 && !map_.hasUpperChunk(c)) {
                x |= Map::kUpperChunk - 1;  // nothing built in the rest of this chunk's row
                continue;
            }
            const Entity there = map_.buildingAt(c);
            const int kind = there == kNoEntity ? 0 : static_cast<int>(stuffOf(there)) + 1;
            const int code = kind + 8 * static_cast<int>(floorKind(c));
            out[static_cast<size_t>(map_.index(c))] = static_cast<uint8_t>(code);
            any = any || code != 0;
        }
    }
    return any;
}

void BaseWear::writePaths(std::vector<float>& out) const {
    out.assign(static_cast<size_t>(map_.width()) * static_cast<size_t>(map_.height()), 0.0f);
    for (const auto& [key, g] : ground_) {
        if (static_cast<size_t>(key) >= out.size()) {
            break;
        }
        if (g.tread > 0.0f && softGround(map_.cellAt(key))) {
            out[static_cast<size_t>(key)] = g.tread;
        }
    }
}

// ---- Saves --------------------------------------------------------------------------------------------------------

void BaseWear::hashState(StateHasher& h) const {
    h.add(static_cast<uint64_t>(pieces_.size()));
    for (const auto& [key, m] : pieces_) {
        h.add(key);
        h.add(m.thing);
        h.add(m.stain);
        h.add(m.moss);
        h.add(m.touch);
        h.add(m.soot);
    }
    h.add(static_cast<uint64_t>(ground_.size()));
    for (const auto& [key, g] : ground_) {
        h.add(key);
        h.add(g.tread);
        h.add(g.soot);
    }
    h.add(static_cast<uint64_t>(roofs_.size()));
    for (const auto& [key, age] : roofs_) {
        h.add(key);
        h.add(age);
    }
    for (const auto& [id, key] : walkers_) {
        h.add(id);
        h.add(key);
    }
    h.add(wetSpell_);
}

BaseWearState BaseWear::state() const {
    BaseWearState s;
    s.pieces.reserve(pieces_.size());
    for (const auto& [key, m] : pieces_) {
        s.pieces.push_back({key, m});
    }
    s.ground.reserve(ground_.size());
    for (const auto& [key, g] : ground_) {
        s.ground.push_back({key, g});
    }
    s.roofs.reserve(roofs_.size());
    for (const auto& [key, age] : roofs_) {
        s.roofs.push_back({key, age});
    }
    for (const auto& [id, key] : walkers_) {
        s.walkers.push_back({id, key});
    }
    s.wetSpell = wetSpell_;
    return s;
}

bool BaseWear::restore(const BaseWearState& s, std::string& error) {
    const int cells = map_.width() * map_.height() * (Map::kSkyLevel + 1);  // buildings on the floating tops wear too
    const auto bad = [&](int key) { return key < 0 || key >= cells; };
    std::map<int, WearMarks> pieces;
    std::map<int, GroundWear> ground;
    std::map<int, float> roofs;
    std::map<uint32_t, int> walkers;
    for (const BaseWearState::Piece& p : s.pieces) {
        const WearMarks& m = p.marks;
        if (bad(p.key) || !baseWearMark(m.stain) || !baseWearMark(m.moss) || !baseWearMark(m.touch) || !baseWearMark(m.soot)) {
            error = "the save has marks on a building that can't be";
            return false;
        }
        pieces[p.key] = m;
    }
    for (const BaseWearState::Ground& g : s.ground) {
        if (bad(g.key) || !baseWearMark(g.wear.tread) || !baseWearMark(g.wear.soot)) {
            error = "the save has a worn floor that can't be";
            return false;
        }
        ground[g.key] = g.wear;
    }
    for (const BaseWearState::RoofAge& r : s.roofs) {
        if (bad(r.key) || !baseWearMark(r.age)) {
            error = "the save has a worn roof that can't be";
            return false;
        }
        roofs[r.key] = r.age;
    }
    for (const BaseWearState::Walker& wk : s.walkers) {
        if (wk.key >= map_.width() * map_.height() * map_.levels()) {  // the floating tops too
            error = "the save has a walker off the map";
            return false;
        }
        walkers[wk.pawn] = wk.key;
    }
    pieces_ = std::move(pieces);
    ground_ = std::move(ground);
    roofs_ = std::move(roofs);
    walkers_ = std::move(walkers);
    wetSpell_ = baseWearMark(s.wetSpell) ? s.wetSpell : 0.0f;
    ++changes_;
    return true;
}

}  // namespace colony
