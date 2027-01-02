#include "ColonySim/Plants.h"
#include "ColonySim/SkyRocks.h"
#include "ColonySim/TerrainDress.h"

#include "ColonySim/Clock.h"
#include "ColonySim/Map.h"
#include "ColonySim/Movement.h"
#include "ColonySim/Random.h"

#include <algorithm>
#include <cmath>

namespace colony {

namespace {

// Names are prefixed because Unreal's unity builds merge .cpp files together.
constexpr float kPlantsNoiseCell = 40.0f;   // metres between soil patches
constexpr float kPlantsForestCell = 48.0f;  // metres between forest and meadow patches
constexpr uint64_t kPlantsForestSalt = 0x666F72657374ULL;
constexpr float kPlantsGravelBelow = 0.28f;
constexpr float kPlantsRichAbove = 0.78f;

float plantsLattice(uint64_t seed, int64_t x, int64_t y) {
    uint64_t h = splitMix64(seed);
    h = splitMix64(h ^ static_cast<uint64_t>(x));
    h = splitMix64(h ^ static_cast<uint64_t>(y));
    return static_cast<float>(h >> 40) * (1.0f / 16777216.0f);
}

// Value noise in [0, 1) with lattice points every `cellSize` metres.
float plantsNoise(uint64_t seed, int x, int y, float cellSize) {
    const float gx = static_cast<float>(x) / cellSize;
    const float gy = static_cast<float>(y) / cellSize;
    const float x0f = std::floor(gx);
    const float y0f = std::floor(gy);
    const int64_t x0 = static_cast<int64_t>(x0f);
    const int64_t y0 = static_cast<int64_t>(y0f);
    const float tx = (gx - x0f) * (gx - x0f) * (3.0f - 2.0f * (gx - x0f));
    const float ty = (gy - y0f) * (gy - y0f) * (3.0f - 2.0f * (gy - y0f));
    const float a = plantsLattice(seed, x0, y0);
    const float b = plantsLattice(seed, x0 + 1, y0);
    const float c = plantsLattice(seed, x0, y0 + 1);
    const float d = plantsLattice(seed, x0 + 1, y0 + 1);
    const float top = a + (b - a) * tx;
    const float bottom = c + (d - c) * tx;
    return top + (bottom - top) * ty;
}

double plantsTerrainFertility(const DefDatabase& defs, const char* name) {
    const Def* def = defs.find("Terrain", name);
    return def != nullptr ? def->number("fertility", 0.0) : 0.0;
}

}  // namespace

Plants::Plants(const Map& map, const DefDatabase& defs, uint64_t seed, const std::string& biome, const TerrainDress* dress)
    : map_(map),
      fertility_(static_cast<size_t>(map.width()) * static_cast<size_t>(map.height()), 0.0f),
      kind_(fertility_.size(), 0),
      growth_(fertility_.size(), 0),
      age_(fertility_.size(), 0),
      damage_(fertility_.size(), 0) {
    // The life pace speeds growth and shortens lifespans alike, so a plant's life keeps its shape.
    const double pace = std::max(0.01, defs.tuning(kPaceLifeTuning));
    growthTuning_ = defs.tuning("plantGrowth") * pace;
    if (const Def* rules = defs.find("Rules", "PlantRules")) {
        growStartHour_ = static_cast<int>(rules->numberAt("growHours", 0, growStartHour_));
        growEndHour_ = static_cast<int>(rules->numberAt("growHours", 1, growEndHour_));
        regrowHours_ = std::max(1.0, rules->number("regrowHours", regrowHours_));
    }
    const Def* biomeDef = defs.find("Biomes", biome);
    kindOfDef_.assign(defs.size(), -1);
    for (const DefId id : defs.idsOfKind("Things")) {
        const Def& def = defs.get(id);
        if (def.text("category") != "Plant" || !def.has("plant.growDays")) {
            continue;
        }
        Kind k;
        k.def = id;
        const double growDays = def.number("plant.growDays", 1.0);
        // RimWorld's grow days are for a plant that grows round the clock; it grows only in the
        // growing hours of a day (docs/design/starting-data.md).
        k.growthPerHour = static_cast<double>(kPlantFullGrowth) / (growDays * 24.0);
        k.fertilityMin = static_cast<float>(def.number("plant.fertilityMin", 0.0));
        k.fertilitySensitivity = static_cast<float>(def.number("plant.fertilitySensitivity", 0.0));
        k.lifespanHours = static_cast<uint32_t>(std::max<long>(1, std::lround(growDays * def.number("plant.lifespanDaysPerGrowDays", 8.0) * 24.0 / pace)));
        k.isTree = def.flag("plant.isTree");
        if (k.isTree) {
            treePathCost_ = std::max(treePathCost_, def.number("pathCost", 0.0));
        }
        k.maxHitPoints = std::max(1, static_cast<int>(std::lround(def.number("stats.maxHitPoints", 85.0))));
        k.trunkRadius = static_cast<float>(def.number("visual.stem.radius", 0.25));
        k.trunkHeight = static_cast<float>(def.number("visual.stem.height", 3.0));
        if (biomeDef != nullptr) {
            k.habitat = dress ? dress->habitat(def.defName()) : -1;
            k.commonality = biomeDef->number(("wildPlants." + def.defName()).c_str(), 0.0);
        }
        kindOfDef_[id.value] = static_cast<int>(kinds_.size());
        kinds_.push_back(k);
    }

    // Fertility from the terrain defs. Soil comes in three kinds laid out in patches.
    const double soil = plantsTerrainFertility(defs, "Soil");
    const double gravel = plantsTerrainFertility(defs, "Gravel");
    const double rich = plantsTerrainFertility(defs, "SoilRich");
    const double sand = plantsTerrainFertility(defs, "Sand");
    const double marsh = plantsTerrainFertility(defs, "MarshyTerrain");
    const uint64_t soilSeed = splitMix64(seed ^ 0x736F696CULL);
    for (int y = 0; y < map.height(); ++y) {
        for (int x = 0; x < map.width(); ++x) {
            const CellPos c{x, y, 0};
            double f = 0.0;
            switch (map.terrain(c)) {
                case Terrain::Sand: f = sand; break;
                case Terrain::Soil: {
                    const float n = plantsNoise(soilSeed, x, y, kPlantsNoiseCell);
                    f = n < kPlantsGravelBelow ? gravel : (n > kPlantsRichAbove ? rich : soil);
                    break;
                }
                case Terrain::Marsh: f = marsh; break;
                case Terrain::Water:
                case Terrain::ShallowWater:
                case Terrain::Mud:
                case Terrain::Rock:
                case Terrain::RoughStone:
                case Terrain::Air:
                case Terrain::UpperFloor: break;
            }
            fertility_[static_cast<size_t>(map.index(c))] = static_cast<float>(f);
        }
    }

    if (biomeDef != nullptr && !kinds_.empty()) {
        ForestPatches patches;
        if (biomeDef->has("forestPatches")) {
            patches.set = true;
            patches.openShare = std::clamp(biomeDef->number("forestPatches.openShare", patches.openShare), 0.0, 1.0);
            patches.openTrees = biomeDef->number("forestPatches.openTrees", patches.openTrees);
            patches.denseTrees = biomeDef->number("forestPatches.denseTrees", patches.denseTrees);
            patches.cellMetres = static_cast<float>(std::max(1.0, biomeDef->number("forestPatches.cellMetres", patches.cellMetres)));
        }
        seed_ = seed;
        density_ = biomeDef->number("plantDensity", 0.0);
        patches_ = patches;
        dress_ = dress;
        for (const Kind& k : kinds_) {
            if (k.commonality > 0.0) {
                const double life = static_cast<double>(k.lifespanHours);
                shortestLife_ = shortestLife_ > 0.0 ? std::min(shortestLife_, life) : life;
            }
        }
        generate(seed, density_, patches);
    }
}

size_t Plants::indexOf(CellPos c) const {
    return static_cast<size_t>(map_.index(c));
}

float Plants::fertilityAtIndex(size_t i) const {
    if (fertilityOverride_) {
        const float own = fertilityOverride_(i);
        if (own >= 0.0f) {
            return own;
        }
    }
    return fertility_[i];
}

float Plants::fertility(CellPos c) const {
    return map_.onGround(c) ? fertilityAtIndex(indexOf(c)) : 0.0f;
}

DefId Plants::defAt(CellPos c) const {
    if (c.level == kTopLevel) {
        const TopTree* tree = topTree(c);
        return tree != nullptr ? tree->def : DefId{};
    }
    const uint16_t k = kind_[indexOf(c)];
    return k == 0 ? DefId{} : kinds_[static_cast<size_t>(k) - 1].def;
}

int Plants::kindOfDef(DefId def) const {
    return def.valid() && def.value < kindOfDef_.size() ? kindOfDef_[def.value] : -1;
}

uint32_t Plants::lifespanHours(DefId def) const {
    const int k = kindOfDef(def);
    return k < 0 ? 0 : kinds_[static_cast<size_t>(k)].lifespanHours;
}

uint64_t Plants::cellHash(size_t i) const {
    const uint64_t h = splitMix64(splitMix64((static_cast<uint64_t>(i) << 16) | kind_[i]) ^
                                  ((static_cast<uint64_t>(growth_[i]) << 32) | age_[i]));
    // An unhurt plant hashes as it always did, so old replays keep their checkpoints.
    return damage_[i] == 0 ? h : h ^ splitMix64(0xDA4A6EULL + damage_[i]);
}

void Plants::set(size_t i, uint16_t kind, uint32_t growth, uint32_t age) {
    if (natural_ && !growing_ && kind != kind_[i] && kind_[i] != 0 && kinds_[static_cast<size_t>(kind_[i]) - 1].isTree) {
        ++treesTouched_;
    }
    touch(i);
    if (kind_[i] != 0) {
        hash_ ^= cellHash(i);
        --count_;
    }
    if (kind == 0 || kind != kind_[i]) {
        damage_[i] = 0;
    }
    kind_[i] = kind;
    growth_[i] = kind != 0 ? growth : 0;
    age_[i] = kind != 0 ? age : 0;
    if (kind != 0) {
        hash_ ^= cellHash(i);
        ++count_;
    }
    syncTrunk(i);
}

bool Plants::place(CellPos c, DefId def, float growth) {
    const int k = kindOfDef(def);
    if (k < 0 || !map_.onGround(c)) {
        return false;
    }
    const size_t i = indexOf(c);
    if (kind_[i] != 0 || fertilityAtIndex(i) <= 0.0f || underUpperFloor(c)) {
        return false;
    }
    const float g = std::clamp(growth, 0.0f, 1.0f);
    set(i, static_cast<uint16_t>(k + 1), static_cast<uint32_t>(std::lround(g * static_cast<float>(kPlantFullGrowth))), 0);
    return true;
}

bool Plants::underUpperFloor(CellPos c) const {
    for (int level = 1; level < Map::kLevels; ++level) {
        if (map_.upperFloor(CellPos{c.x, c.y, level})) {
            return true;
        }
    }
    return false;
}

void Plants::setDamage(size_t i, uint16_t damage) {
    if (kind_[i] == 0) {
        return;
    }
    touch(i);
    hash_ ^= cellHash(i);
    damage_[i] = damage;
    hash_ ^= cellHash(i);
}

int Plants::maxHitPoints(CellPos c) const {
    if (const TopTree* tree = c.level == kTopLevel ? topTree(c) : nullptr) {
        return kinds_[static_cast<size_t>(kindOfDef(tree->def))].maxHitPoints;
    }
    if (!map_.onGround(c) || !has(c)) {
        return 0;
    }
    return kinds_[static_cast<size_t>(kind_[indexOf(c)]) - 1].maxHitPoints;
}

int Plants::hitPoints(CellPos c) const {
    const int most = maxHitPoints(c);
    if (const TopTree* tree = c.level == kTopLevel ? topTree(c) : nullptr) {
        return std::max(0, most - tree->damage);
    }
    return most <= 0 ? 0 : std::max(0, most - static_cast<int>(damage_[indexOf(c)]));
}

bool Plants::damage(CellPos c, int amount) {
    if (const TopTree* tree = c.level == kTopLevel && amount > 0 ? topTree(c) : nullptr) {
        const int now = tree->damage + amount;
        const bool dead = now >= maxHitPoints(c);
        setTopTree(topCells_.at(map_.index(c)), dead ? -1 : now);
        return dead;
    }
    if (amount <= 0 || !map_.onGround(c) || !has(c)) {
        return false;
    }
    const size_t i = indexOf(c);
    const int lost = static_cast<int>(damage_[i]) + amount;
    if (lost >= kinds_[static_cast<size_t>(kind_[i]) - 1].maxHitPoints) {
        set(i, 0, 0, 0);
        return true;
    }
    setDamage(i, static_cast<uint16_t>(lost));
    return false;
}

bool Plants::isTree(CellPos c) const {
    if (c.level == kTopLevel) {
        return has(c);
    }
    return map_.onGround(c) && has(c) && kinds_[static_cast<size_t>(kind_[indexOf(c)]) - 1].isTree;
}

void Plants::stemPoint(int cellIndex, int x, int y, float& px, float& py) {
    Map::plantSpot(cellIndex, x, y, px, py);
}

float Plants::trunkRadiusAt(size_t i) const {
    if (kind_[i] == 0) {
        return 0.0f;
    }
    const Kind& k = kinds_[static_cast<size_t>(kind_[i]) - 1];
    if (!k.isTree) {
        return 0.0f;
    }
    // A sapling is thin and short; it fills out as it grows (Unreal draws it from 0.2 of its size up, TerrSproutScale).
    const float grown = 0.2f + 0.8f * static_cast<float>(growth_[i]) / static_cast<float>(kPlantFullGrowth);
    return std::max(0.05f, k.trunkRadius * grown);
}

void Plants::syncTrunk(size_t i) {
    if (trunks_ == nullptr) {
        return;
    }
    const int w = map_.width();
    const CellPos c{static_cast<int>(i % static_cast<size_t>(w)), static_cast<int>(i / static_cast<size_t>(w)), 0};
    if (trunks_->setTrunk(c, trunkRadiusAt(i)) && !bulkTrunks_) {
        refreshTrunkSteps(*trunks_, c.x - 2, c.y - 2, c.x + 2, c.y + 2);
    }
}

void Plants::attachTrunks(Map* map) {
    trunks_ = map;
    if (trunks_ == nullptr) {
        return;
    }
    // The whole layer at once, then every cell's steps once (not 25 cells a tree).
    bulkTrunks_ = true;
    for (size_t i = 0; i < kind_.size(); ++i) {
        syncTrunk(i);
    }
    bulkTrunks_ = false;
    refreshTrunkSteps(*trunks_, 0, 0, map_.width() - 1, map_.height() - 1);
}

bool Plants::trunkOf(CellPos c, float& x, float& y, float& radius, float& height) const {
    if (!isTree(c)) {
        return false;
    }
    if (const TopTree* tree = c.level == kTopLevel ? topTree(c) : nullptr) {
        x = tree->x;
        y = tree->y;
        radius = tree->radius;
        height = tree->height;
        return true;
    }
    const size_t i = indexOf(c);
    const Kind& k = kinds_[static_cast<size_t>(kind_[i]) - 1];
    stemPoint(static_cast<int>(i), c.x, c.y, x, y);
    const float grown = 0.2f + 0.8f * growth(c);
    radius = trunkRadiusAt(i);
    height = std::max(0.5f, k.trunkHeight * grown);
    return true;
}

// ---- Trees of the floating tops ----------------------------------------------------------------

const Plants::TopTree* Plants::topTree(CellPos c) const {
    if (topCells_.empty() || !map_.surface(c)) {
        return nullptr;
    }
    const auto it = topCells_.find(map_.index(c));
    return it == topCells_.end() || topTrees_[static_cast<size_t>(it->second)].gone ? nullptr : &topTrees_[static_cast<size_t>(it->second)];
}

void Plants::attachTopTrees(Map* map, const std::vector<DefId>& woods) {
    static_assert(kTopLevel == Map::kSkyLevel);
    tops_ = map;
    topTrees_.clear();
    topCells_.clear();
    topHash_ = 0;
    if (map == nullptr || !map->hasSkyLevel()) {
        return;
    }
    for (const SkyTree& t : map->skyRocks().trees()) {
        const DefId def = t.kind < woods.size() ? woods[t.kind] : DefId{};
        const int k = kindOfDef(def);
        TopTree tree;
        tree.def = def;
        tree.x = t.x;
        tree.y = t.y;
        tree.radius = t.trunkM;
        tree.height = k < 0 ? 3.0f : kinds_[static_cast<size_t>(k)].trunkHeight * t.scale;
        tree.gone = k < 0;  // data without such a plant: it stands there, and can't be felled
        const int number = static_cast<int>(topTrees_.size());
        topTrees_.push_back(tree);
        const CellPos foot{static_cast<int>(std::floor(t.x)), static_cast<int>(std::floor(t.y)), kTopLevel};
        const int wide = t.kind == 0 ? 1 : 0;  // as the map lays it: the giant's roots take the cells round it
        for (int dy = -wide; dy <= wide && k >= 0; ++dy) {
            for (int dx = -wide; dx <= wide; ++dx) {
                const CellPos c{foot.x + dx, foot.y + dy, kTopLevel};
                if (map_.surface(c) && map_.passage(c) == Passage::Blocked && map_.buildingAt(c) == kNoEntity) {
                    topCells_.emplace(map_.index(c), number);
                }
            }
        }
    }
}

std::vector<CellPos> Plants::topTreeCells(CellPos c) const {
    std::vector<CellPos> out;
    const TopTree* tree = c.level == kTopLevel ? topTree(c) : nullptr;
    if (tree == nullptr) {
        return out;
    }
    const int number = topCells_.at(map_.index(c));
    const CellPos foot{static_cast<int>(std::floor(tree->x)), static_cast<int>(std::floor(tree->y)), kTopLevel};
    out.push_back(foot);
    for (int dy = -1; dy <= 1; ++dy) {
        for (int dx = -1; dx <= 1; ++dx) {
            const CellPos n{foot.x + dx, foot.y + dy, kTopLevel};
            const auto it = map_.inBounds(n) ? topCells_.find(map_.index(n)) : topCells_.end();
            if (it != topCells_.end() && it->second == number && !(n == foot)) {
                out.push_back(n);
            }
        }
    }
    return out;
}

void Plants::setTopTree(int number, int damage) {
    TopTree& tree = topTrees_[static_cast<size_t>(number)];
    const auto mixed = [&] { return tree.gone || tree.damage != 0 ? splitMix64((static_cast<uint64_t>(number) << 32) ^ (tree.gone ? 0xFFFFFFFFULL : static_cast<uint64_t>(tree.damage))) : 0; };
    const CellPos foot{static_cast<int>(std::floor(tree.x)), static_cast<int>(std::floor(tree.y)), kTopLevel};
    const std::vector<CellPos> cells = topTreeCells(foot);
    topHash_ ^= mixed();
    tree.gone = damage < 0;
    tree.damage = std::max(0, damage);
    topHash_ ^= mixed();
    if (tree.gone) {
        for (const CellPos& c : cells) {
            tops_->setSkyTree(c, false);
        }
        ++topTreeChanges_;
    }
}

std::vector<SkyTreeRecord> Plants::topTreeRecords() const {
    std::vector<SkyTreeRecord> out;
    for (size_t i = 0; i < topTrees_.size(); ++i) {
        const TopTree& tree = topTrees_[i];
        if (kindOfDef(tree.def) >= 0 && (tree.gone || tree.damage > 0)) {
            out.push_back({static_cast<int>(i), tree.gone ? -1 : tree.damage});
        }
    }
    return out;
}

bool Plants::restoreTopTrees(const std::vector<SkyTreeRecord>& records) {
    for (const SkyTreeRecord& r : records) {
        if (r.tree < 0 || static_cast<size_t>(r.tree) >= topTrees_.size() || topTrees_[static_cast<size_t>(r.tree)].gone || r.damage < -1) {
            return false;
        }
        setTopTree(r.tree, r.damage);
    }
    return true;
}

void Plants::remove(CellPos c) {
    if (c.level == kTopLevel && topTree(c) != nullptr) {
        setTopTree(topCells_.at(map_.index(c)), -1);
        return;
    }
    if (map_.onGround(c)) {
        set(indexOf(c), 0, 0, 0);
    }
}

void Plants::setGrowth(CellPos c, float growth) {
    if (!map_.onGround(c) || !has(c)) {
        return;
    }
    const size_t i = indexOf(c);
    const float g = std::clamp(growth, 0.0f, 1.0f);
    set(i, kind_[i], static_cast<uint32_t>(std::lround(g * static_cast<float>(kPlantFullGrowth))), age_[i]);
}

size_t Plants::countOf(DefId def) const {
    const int k = kindOfDef(def);
    return k < 0 ? 0 : static_cast<size_t>(std::count(kind_.begin(), kind_.end(), static_cast<uint16_t>(k + 1)));
}

void Plants::growHourSlice(int hourOfDay, int slice, int slices, int64_t hour) {
    const bool growing = hourOfDay >= growStartHour_ && hourOfDay < growEndHour_;
    const size_t begin = kind_.size() * static_cast<size_t>(slice) / static_cast<size_t>(slices);
    const size_t end = kind_.size() * static_cast<size_t>(slice + 1) / static_cast<size_t>(slices);
    if (natural_) {
        if (slices == PlantChanges::kSlices || slices == 1) {
            const size_t first = slices == 1 ? 0 : static_cast<size_t>(slice);
            const size_t last = slices == 1 ? hours_.size() : first + 1;
            for (size_t s = first; s < last; ++s) {
                ++hours_[s];
                growingHours_[s] += growing ? 1 : 0;
            }
        } else {
            natural_ = false;
        }
    }
    growing_ = true;
    const bool sprouts = growing && sprouting_ && density_ > 0.0 && shortestLife_ > 0.0;
    for (size_t i = begin; i < end; ++i) {
        if (kind_[i] == 0) {
            if (sprouts && fertility_[i] > 0.0f) {
                sprout(i, hour);
            }
            continue;
        }
        // No light under an upper floor: whatever was there dies. Nor does anything grow up through a floor indoors.
        const CellPos cell{static_cast<int>(i % static_cast<size_t>(map_.width())), static_cast<int>(i / static_cast<size_t>(map_.width())), 0};
        if (underUpperFloor(cell) ||
            (floored_ && map_.roof(cell) != Roof::None && map_.buildingAt(cell) == kNoEntity && floored_(i))) {
            if (natural_) {
                touched_[i] = true;
            }
            set(i, 0, 0, 0);
            continue;
        }
        const Kind& k = kinds_[static_cast<size_t>(kind_[i]) - 1];
        const uint32_t age = age_[i] + 1;
        uint32_t naturalGrowth = growth_[i];
        uint32_t naturalAge = age_[i];
        const bool own = natural_ && !touched_[i];
        if (own) {
            naturalHours(i, 1, growing ? 1 : 0, naturalGrowth, naturalAge);
        }
        if (age >= k.lifespanHours) {
            set(i, 0, 0, 0);
            continue;
        }
        uint32_t growth = growth_[i];
        const float fertility = fertilityAtIndex(i);
        if ((growing || (anytime_ && anytime_(i))) && growth < kPlantFullGrowth && fertility >= k.fertilityMin) {
            double rate = std::max(0.0, 1.0 + (static_cast<double>(fertility) - 1.0) * k.fertilitySensitivity);
            if (modifier_) {
                rate *= modifier_(i);
            }
            const uint64_t step = static_cast<uint64_t>(std::llround(k.growthPerHour * rate * growthTuning_));
            growth = static_cast<uint32_t>(std::min<uint64_t>(kPlantFullGrowth, growth + step));
        }
        if (own && growth != naturalGrowth) {
            touched_[i] = true;  // warmth, a lamp, a pot: it goes its own way from here
        }
        set(i, kind_[i], growth, age);
    }
    growing_ = false;
}

bool Plants::naturalHours(size_t i, uint32_t hours, uint32_t growing, uint32_t& growth, uint32_t& age) const {
    const Kind& k = kinds_[static_cast<size_t>(kind_[i]) - 1];
    if (hours > 0 && static_cast<uint64_t>(age) + hours >= k.lifespanHours) {
        return false;
    }
    age += hours;
    if (growing > 0 && growth < kPlantFullGrowth && fertility_[i] >= k.fertilityMin) {
        const double rate = std::max(0.0, 1.0 + (static_cast<double>(fertility_[i]) - 1.0) * k.fertilitySensitivity);
        const uint64_t step = static_cast<uint64_t>(std::llround(k.growthPerHour * rate * growthTuning_));
        growth = static_cast<uint32_t>(std::min<uint64_t>(kPlantFullGrowth, growth + step * growing));
    }
    return true;
}

void Plants::beginNatural() {
    natural_ = true;
    origin_ = hash();
    treesTouched_ = 0;
    touched_.assign(kind_.size(), false);
    hours_.assign(static_cast<size_t>(PlantChanges::kSlices), 0);
    growingHours_.assign(static_cast<size_t>(PlantChanges::kSlices), 0);
}

bool Plants::changes(PlantChanges& out) const {
    if (!natural_) {
        return false;
    }
    out.origin = origin_;
    out.hours = hours_;
    out.growing = growingHours_;
    out.plants.clear();
    out.bare.clear();
    for (size_t i = 0; i < touched_.size(); ++i) {
        if (!touched_[i]) {
            continue;
        }
        if (kind_[i] == 0) {
            out.bare.push_back(static_cast<uint32_t>(i));
        } else {
            out.plants.push_back(PlantRecord{static_cast<int>(i), kinds_[static_cast<size_t>(kind_[i]) - 1].def, growth_[i], age_[i], damage_[i]});
        }
    }
    return true;
}

bool Plants::restoreChanges(const PlantChanges& in, bool& sameLand) {
    const size_t slices = static_cast<size_t>(PlantChanges::kSlices);
    if (in.hours.size() != slices || in.growing.size() != slices) {
        return false;
    }
    // A layer something was already done to since the seed made it is not the one the changes belong to.
    sameLand = natural_ && hash() == in.origin;
    beginNatural();
    origin_ = in.origin;
    hours_ = in.hours;
    growingHours_ = in.growing;
    bulkTrunks_ = trunks_ != nullptr;
    growing_ = true;  // nothing here is a touch but what the save says
    const auto done = [this](bool ok) {
        growing_ = false;
        if (trunks_ != nullptr) {
            bulkTrunks_ = false;
            attachTrunks(trunks_);
        }
        return ok;
    };
    for (const uint32_t cell : in.bare) {
        if (cell >= kind_.size()) {
            return done(false);
        }
        touched_[cell] = true;
        set(cell, 0, 0, 0);
    }
    for (const PlantRecord& r : in.plants) {
        const int k = kindOfDef(r.def);
        if (k < 0 || r.cell < 0 || static_cast<size_t>(r.cell) >= kind_.size() || touched_[static_cast<size_t>(r.cell)] || r.growth > kPlantFullGrowth ||
            r.damage >= static_cast<uint32_t>(kinds_[static_cast<size_t>(k)].maxHitPoints)) {
            return done(false);
        }
        touched_[static_cast<size_t>(r.cell)] = true;
        set(static_cast<size_t>(r.cell), 0, 0, 0);
        set(static_cast<size_t>(r.cell), static_cast<uint16_t>(k + 1), r.growth, r.ageHours);
        setDamage(static_cast<size_t>(r.cell), static_cast<uint16_t>(r.damage));
    }
    for (size_t s = 0; s < slices; ++s) {
        const size_t end = kind_.size() * (s + 1) / slices;
        for (size_t i = kind_.size() * s / slices; i < end; ++i) {
            if (kind_[i] == 0 || touched_[i]) {
                continue;
            }
            uint32_t growth = growth_[i];
            uint32_t age = age_[i];
            if (naturalHours(i, hours_[s], growingHours_[s], growth, age)) {
                set(i, kind_[i], growth, age);
            } else {
                set(i, 0, 0, 0);
            }
        }
    }
    return done(true);
}

double Plants::forestAt(int x, int y) const {
    // Trees come in forests and meadows: the share of trees swings between 0.2 and 1.8
    // times the biome's. A biome with `forestPatches` has open ground (few trees, the bushes and
    // grass stay) and dense forest instead, with a 6 m edge between them.
    const uint64_t forestSeed = splitMix64(seed_ ^ kPlantsForestSalt);
    if (!patches_.set) {
        return 0.2 + 1.6 * static_cast<double>(plantsNoise(forestSeed, x, y, kPlantsForestCell));
    }
    const float n = plantsNoise(forestSeed, x, y, patches_.cellMetres);
    const float edge = 6.0f / patches_.cellMetres * 0.25f;  // noise change across about 6 m
    const float t = std::clamp((n - openBelow_) / (2.0f * edge) + 0.5f, 0.0f, 1.0f);
    return patches_.openTrees + (patches_.denseTrees - patches_.openTrees) * static_cast<double>(t);
}

double Plants::wildWeights(int x, int y, float fertility, double forest, std::vector<double>& weight) const {
    const CellCover cover = dress_ ? dress_->cover({x, y}) : CellCover{};
    weight.resize(kinds_.size());
    double total = 0.0;
    for (size_t k = 0; k < kinds_.size(); ++k) {
        const Kind& kind = kinds_[k];
        weight[k] = fertility >= kind.fertilityMin ? kind.commonality * (kind.isTree ? forest : 1.0) : 0.0;
        if (kind.habitat >= 0 && weight[k] > 0.0) {
            weight[k] *= dress_->commonality(kind.habitat, cover);
        }
        total += weight[k];
    }
    return total;
}

// A bare cell in growing light. Which cells carry a plant is fixed by the seed (`density` of them), so ground that was
// always bare stays bare. A kind comes up the seldomer the longer it lives, so that in the long run each has the share of
// the ground that the biome's list gives it.
void Plants::sprout(size_t i, int64_t hour) {
    const uint64_t own = splitMix64(splitMix64(seed_ ^ 0x7370726F7574ULL) ^ static_cast<uint64_t>(i));
    const double carries = density_ * std::min(1.0, static_cast<double>(fertility_[i]));
    if (static_cast<double>(own >> 32) >= carries * 4294967296.0) {
        return;
    }
    // Growing hours only: the wait is counted over the whole day.
    const double share = static_cast<double>(std::max(1, growEndHour_ - growStartHour_)) / 24.0;
    const uint64_t roll = splitMix64(own ^ (static_cast<uint64_t>(hour) * 0x9E3779B97F4A7C15ULL));
    if (static_cast<double>(roll >> 32) * regrowHours_ * share >= 4294967296.0) {
        return;
    }
    const int width = map_.width();
    const int x = static_cast<int>(i % static_cast<size_t>(width));
    const int y = static_cast<int>(i / static_cast<size_t>(width));
    const PlantSprout allowed = sprouting_(i);
    if (allowed == PlantSprout::Nothing || underUpperFloor(CellPos{x, y, 0})) {
        return;
    }
    const double total = wildWeights(x, y, fertility_[i], forestAt(x, y), sproutWeight_);
    if (total <= 0.0) {
        return;
    }
    double pick = static_cast<double>(roll & 0xFFFFFFFFULL) / 4294967296.0 * total;
    for (size_t k = 0; k < kinds_.size(); ++k) {
        const double rate = sproutWeight_[k] * shortestLife_ / static_cast<double>(kinds_[k].lifespanHours);
        if (rate > 0.0 && pick < rate) {
            if (allowed == PlantSprout::All || !kinds_[k].isTree) {
                if (natural_) {
                    touched_[i] = true;  // not one the seed put there: saved by itself
                }
                set(i, static_cast<uint16_t>(k + 1), kPlantFullGrowth / 20, 0);
            }
            return;
        }
        pick -= rate;
    }
}

void Plants::generate(uint64_t seed, double density, const ForestPatches& patches) {
    Rng rng(splitMix64(seed ^ 0x706C616E74ULL), 7);
    const uint64_t forestSeed = splitMix64(seed ^ kPlantsForestSalt);
    // Forest patches: the noise value below which ground is open, taken from this map's own noise so the
    // open share is what the biome asks for.
    float openBelow = 0.0f;
    if (patches.set) {
        std::vector<float> noise;
        noise.reserve(fertility_.size());
        for (int y = 0; y < map_.height(); ++y) {
            for (int x = 0; x < map_.width(); ++x) {
                noise.push_back(plantsNoise(forestSeed, x, y, patches.cellMetres));
            }
        }
        if (patches.openShare <= 0.0) {
            openBelow = -1.0f;
        } else if (patches.openShare >= 1.0) {
            openBelow = 2.0f;
        } else if (!noise.empty()) {
            const auto nth = noise.begin() + static_cast<std::ptrdiff_t>(patches.openShare * static_cast<double>(noise.size() - 1));
            std::nth_element(noise.begin(), nth, noise.end());
            openBelow = *nth;
        }
    }
    openBelow_ = openBelow;
    std::vector<double> weight(kinds_.size());
    for (int y = 0; y < map_.height(); ++y) {
        for (int x = 0; x < map_.width(); ++x) {
            const size_t i = indexOf(CellPos{x, y, 0});
            const float fertility = fertility_[i];
            if (fertility <= 0.0f) {
                continue;
            }
            // One draw decides whether the cell has a plant, so what grows where doesn't shift
            // when a def is added.
            const double chance = density * std::min(1.0, static_cast<double>(fertility));
            if (static_cast<double>(rng.next()) >= chance * 4294967296.0) {
                continue;
            }
            const double total = wildWeights(x, y, fertility, forestAt(x, y), weight);
            if (total <= 0.0) {
                continue;
            }
            double pick = static_cast<double>(rng.next()) / 4294967296.0 * total;
            size_t chosen = kinds_.size();
            for (size_t k = 0; k < kinds_.size(); ++k) {
                if (weight[k] <= 0.0) {
                    continue;
                }
                chosen = k;
                if (pick < weight[k]) {
                    break;
                }
                pick -= weight[k];
            }
            if (chosen == kinds_.size()) {
                continue;
            }
            // A start state a few seasons into the plants' lives: a third fully grown (and older
            // than that), the rest anywhere on the way up.
            const Kind& kind = kinds_[chosen];
            const double growDaysHours = static_cast<double>(kPlantFullGrowth) / kind.growthPerHour;  // growDays x 24
            const double hoursToGrow = growDaysHours * 24.0 / 13.0 / growthTuning_;  // growing 13 hours a day
            uint32_t growth = 0;
            uint32_t age = 0;
            if (rng.below(3) == 0) {
                growth = kPlantFullGrowth;
                const double spare = std::max(0.0, static_cast<double>(kind.lifespanHours) * 0.7 - hoursToGrow);
                age = static_cast<uint32_t>(hoursToGrow + spare * static_cast<double>(rng.next()) / 4294967296.0);
            } else {
                growth = rng.below(kPlantFullGrowth);
                age = static_cast<uint32_t>(static_cast<double>(growth) / static_cast<double>(kPlantFullGrowth) * hoursToGrow);
            }
            set(i, static_cast<uint16_t>(chosen + 1), growth, age);
        }
    }
}

std::vector<PlantRecord> Plants::records() const {
    std::vector<PlantRecord> out;
    out.reserve(count_);
    for (size_t i = 0; i < kind_.size(); ++i) {
        if (kind_[i] != 0) {
            out.push_back(PlantRecord{static_cast<int>(i), kinds_[static_cast<size_t>(kind_[i]) - 1].def, growth_[i], age_[i], damage_[i]});
        }
    }
    return out;
}

bool Plants::restore(const std::vector<PlantRecord>& records) {
    std::fill(kind_.begin(), kind_.end(), uint16_t{0});
    std::fill(growth_.begin(), growth_.end(), 0u);
    std::fill(age_.begin(), age_.end(), 0u);
    std::fill(damage_.begin(), damage_.end(), uint16_t{0});
    count_ = 0;
    hash_ = 0;
    natural_ = false;  // where these came from isn't known
    bulkTrunks_ = trunks_ != nullptr;  // the trunks follow at the end, all at once
    for (const PlantRecord& r : records) {
        const int k = kindOfDef(r.def);
        if (k < 0 || r.cell < 0 || static_cast<size_t>(r.cell) >= kind_.size() || kind_[static_cast<size_t>(r.cell)] != 0 ||
            r.growth > kPlantFullGrowth || r.damage >= static_cast<uint32_t>(kinds_[static_cast<size_t>(k)].maxHitPoints)) {
            restore({});
            return false;
        }
        set(static_cast<size_t>(r.cell), static_cast<uint16_t>(k + 1), r.growth, r.ageHours);
        setDamage(static_cast<size_t>(r.cell), static_cast<uint16_t>(r.damage));
    }
    if (trunks_ != nullptr) {
        bulkTrunks_ = false;
        attachTrunks(trunks_);
    }
    return true;
}

}  // namespace colony
