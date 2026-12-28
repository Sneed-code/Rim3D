#include "ColonySim/Mineables.h"

#include "ColonySim/Events.h"
#include "ColonySim/InsectLair.h"
#include "ColonySim/Map.h"
#include "ColonySim/SkyRocks.h"
#include "ColonySim/Random.h"

#include <algorithm>
#include <cmath>
#include <utility>
#include <vector>

namespace colony {

namespace {

// Names are prefixed because Unreal's unity builds merge .cpp files together.
constexpr float kMineNoiseCell = 96.0f;  // metres between rock-type patches

float mineLattice(uint64_t seed, int64_t x, int64_t y) {
    uint64_t h = splitMix64(seed);
    h = splitMix64(h ^ static_cast<uint64_t>(x));
    h = splitMix64(h ^ static_cast<uint64_t>(y));
    return static_cast<float>(h >> 40) * (1.0f / 16777216.0f);
}

// Value noise in [0, 1) with lattice points every `cellSize` metres.
float mineNoise(uint64_t seed, int x, int y, float cellSize) {
    const float gx = static_cast<float>(x) / cellSize;
    const float gy = static_cast<float>(y) / cellSize;
    const float x0f = std::floor(gx);
    const float y0f = std::floor(gy);
    const int64_t x0 = static_cast<int64_t>(x0f);
    const int64_t y0 = static_cast<int64_t>(y0f);
    const float fx = gx - x0f;
    const float fy = gy - y0f;
    const float tx = fx * fx * (3.0f - 2.0f * fx);
    const float ty = fy * fy * (3.0f - 2.0f * fy);
    const float a = mineLattice(seed, x0, y0);
    const float b = mineLattice(seed, x0 + 1, y0);
    const float c = mineLattice(seed, x0, y0 + 1);
    const float d = mineLattice(seed, x0 + 1, y0 + 1);
    const float top = a + (b - a) * tx;
    const float bottom = c + (d - c) * tx;
    return top + (bottom - top) * ty;
}

}  // namespace

Mineables::Mineables(Map& map, const DefDatabase& defs, uint64_t seed)
    : map_(map),
      map_width_(map.width()),
      map_height_(map.height()),
      seed_(seed),
      kind_(static_cast<size_t>(map.width()) * static_cast<size_t>(map.height()) * static_cast<size_t>(1 + (map.hasSkyLevel() ? 1 : 0) + (map.hasDeepLevel() ? 1 : 0)), 0),
      hp_(kind_.size(), 0) {
    kindOfDef_.assign(defs.size(), -1);
    for (const DefId id : defs.idsOfKind("Things")) {
        const Def& def = defs.get(id);
        if (def.text("category") != "Mineable" || !def.has("mineable.hitPoints")) {
            continue;
        }
        Kind k;
        k.def = id;
        k.hitPoints = static_cast<int>(std::clamp<int64_t>(def.integer("mineable.hitPoints", 1), 1, 65535));
        k.dropDef = defs.idOf("Things", def.text("mineable.dropDef"));
        k.dropCount = static_cast<int>(std::max<int64_t>(1, def.integer("mineable.dropCount", 1)));
        k.dropChance = def.number("mineable.dropChance", 1.0);
        k.isOre = def.flag("mineable.isOre");
        k.commonality = def.number("mineable.commonality", 1.0);
        k.lumpMin = static_cast<int>(std::max<int64_t>(1, static_cast<int64_t>(def.numberAt("mineable.lumpSize", 0, 1.0))));
        k.lumpMax = static_cast<int>(std::max<int64_t>(k.lumpMin, static_cast<int64_t>(def.numberAt("mineable.lumpSize", 1, k.lumpMin))));
        k.standing = def.flag("mineable.standing");
        k.natural = !k.standing && !def.flag("mineable.nest");
        kindOfDef_[id.value] = static_cast<int>(kinds_.size());
        defIds_.push_back(id);
        kinds_.push_back(k);
    }
    if (!kinds_.empty()) {
        generate(defs);
        placeSkyOres(defs);
        placeLair(defs);
        placeVolcano(defs);
    }
}

bool Mineables::map_inBounds(CellPos c) const {
    return map_.onGround(c) || ((c.level == Map::kSkyLevel || c.level == Map::kDeepLevel) && map_.inBounds(c));
}

size_t Mineables::indexOf(CellPos c) const {
    const size_t before = c.level == Map::kSkyLevel ? 1 : c.level == Map::kDeepLevel ? (map_.hasSkyLevel() ? 2 : 1) : 0;
    return static_cast<size_t>(map_.index(c)) + before * groundCells();
}

CellPos Mineables::cellOfIndex(size_t i) const {
    const size_t layer = i / groundCells();
    return map_.cellAt(static_cast<int>(i % groundCells()), layer == 0 ? 0 : layer == 1 && map_.hasSkyLevel() ? Map::kSkyLevel : Map::kDeepLevel);
}

void Mineables::placeLair(const DefDatabase& defs) {
    if (!map_.hasDeepLevel()) {
        return;
    }
    const InsectLair& lair = map_.lair();
    nestEarth_ = defs.idOf("Things", "Rock_NestEarth");
    const CellRect b = lair.bounds();
    if (const int k = kindOfDef(nestEarth_); k >= 0) {
        for (int y = b.minY; y < b.minY + b.sizeY; ++y) {
            for (int x = b.minX; x < b.minX + b.sizeX; ++x) {
                if (const CellPos c{x, y, Map::kDeepLevel}; map_.canDigDeep(c)) {
                    set(indexOf(c), static_cast<uint8_t>(k + 1), static_cast<uint16_t>(kinds_[static_cast<size_t>(k)].hitPoints));
                }
            }
        }
    }
    // What the hive put there. A cell holds the first thing in it; whatever else reaches into that cell goes with it.
    static constexpr const char* kDefs[] = {nullptr, "Nest_Eggs", "Nest_Cocoon", "Nest_Comb", "Nest_Resin", "Nest_Husks",
                                            "Nest_Bones", "Nest_Strand", "Nest_Glow", nullptr, "Nest_Root", nullptr};
    for (size_t i = 0; i < lair.props().size(); ++i) {
        const LairProp& p = lair.props()[i];
        const char* name = kDefs[static_cast<size_t>(p.kind)];
        const int k = name != nullptr ? kindOfDef(defs.idOf("Things", name)) : -1;
        if (k < 0) {
            continue;
        }
        std::vector<CellPos> cells{CellPos{static_cast<int>(std::floor(p.x)), static_cast<int>(std::floor(p.y)), Map::kDeepLevel}};
        if (!lair.floorCell(cells.front().x, cells.front().y)) {
            // It sticks to the wall: reached from the open cell before it.
            cells.front().x = static_cast<int>(std::floor(p.x + p.nx * 0.9f));
            cells.front().y = static_cast<int>(std::floor(p.y + p.ny * 0.9f));
        }
        for (int s = p.firstSolid; s < p.firstSolid + p.solidCount; ++s) {
            const CellPos& at = lair.solids()[static_cast<size_t>(s)].first;
            cells.push_back(CellPos{at.x, at.y, Map::kDeepLevel});
        }
        for (const CellPos& c : cells) {
            if (!map_.inBounds(c) || !lair.floorCell(c.x, c.y)) {
                continue;
            }
            std::vector<int>& here = lairProps_[map_.index(c)];
            if (std::find(here.begin(), here.end(), static_cast<int>(i)) == here.end()) {
                here.push_back(static_cast<int>(i));
            }
            if (!has(c)) {
                set(indexOf(c), static_cast<uint8_t>(k + 1), static_cast<uint16_t>(kinds_[static_cast<size_t>(k)].hitPoints));
            }
        }
    }
}

void Mineables::placeColumn(CellPos c, const DefDatabase& defs) {
    const int k = kindOfDef(defs.idOf("Things", "Rock_CaveColumn"));
    if (k >= 0 && map_inBounds(c) && !has(c)) {
        set(indexOf(c), static_cast<uint8_t>(k + 1), static_cast<uint16_t>(kinds_[static_cast<size_t>(k)].hitPoints));
    }
}

bool Mineables::isStanding(DefId def) const {
    const int k = kindOfDef(def);
    return k >= 0 && kinds_[static_cast<size_t>(k)].standing;
}

// Everything of the hive's that is in a cell goes, with whatever cells it fills besides.
void Mineables::breakLairAt(CellPos c) {
    const auto it = lairProps_.find(map_.index(c));
    if (it == lairProps_.end()) {
        return;
    }
    const std::vector<int> props = std::move(it->second);
    lairProps_.erase(it);
    for (const int prop : props) {
        map_.breakLairProp(static_cast<size_t>(prop));
    }
    // The other cells of the same things: free, unless something else is in them too.
    for (auto other = lairProps_.begin(); other != lairProps_.end();) {
        std::vector<int>& there = other->second;
        const size_t before = there.size();
        std::erase_if(there, [&](int prop) { return std::find(props.begin(), props.end(), prop) != props.end(); });
        if (there.size() != before && there.empty()) {
            set(indexOf(map_.cellAt(other->first, Map::kDeepLevel)), 0, 0);
            other = lairProps_.erase(other);
        } else {
            ++other;
        }
    }
}

// What a cell turns into when its hit points are gone.
void Mineables::open(CellPos c, bool standing, bool grown) {
    if (standing) {
        if (c.level == Map::kDeepLevel) {
            breakLairAt(c);
        } else {
            map_.clearStandingSolid(c);
        }
        return;
    }
    if (c.level != Map::kDeepLevel) {
        map_.setTerrain(c, Terrain::RoughStone);
        return;
    }
    map_.digDeep(c);
    const int k = kindOfDef(nestEarth_);
    for (int dy = -1; dy <= 1 && grown && k >= 0; ++dy) {
        for (int dx = -1; dx <= 1; ++dx) {
            const CellPos n{c.x + dx, c.y + dy, c.level};
            if (map_.inBounds(n) && !has(n) && map_.canDigDeep(n)) {
                set(indexOf(n), static_cast<uint8_t>(k + 1), static_cast<uint16_t>(kinds_[static_cast<size_t>(k)].hitPoints));
            }
        }
    }
    if (grown) {
        dropUnheld();
    }
}

// Ribs, combs, cocoons and pods whose wall is gone don't stay standing in the air.
void Mineables::dropUnheld() {
    std::vector<std::pair<CellPos, DefId>> loose;
    for (const auto& [cell, list] : lairProps_) {
        const CellPos c = map_.cellAt(cell, Map::kDeepLevel);
        for (const int prop : list) {
            if (map_.lair().wallGone(static_cast<size_t>(prop))) {
                loose.emplace_back(c, defAt(c));
                break;
            }
        }
    }
    for (const auto& [c, def] : loose) {
        if (has(c)) {
            set(indexOf(c), 0, 0);
            breakLairAt(c);
            fallen_.emplace_back(c, def);
        }
    }
}

void Mineables::tellMined(std::vector<Event>& events, CellPos c, DefId def) {
    fallen_.insert(fallen_.begin(), {c, def});
    for (const auto& [at, what] : fallen_) {
        Event mined;
        mined.type = EventType::CellMined;
        mined.cell = at;
        mined.def = what;
        mined.amount = static_cast<float>(maxHitPoints(what));
        events.push_back(std::move(mined));
    }
    fallen_.clear();
}

void Mineables::placeSkyOres(const DefDatabase& defs) {
    for (const SkyOre& ore : map_.skyRocks().ores()) {
        place(CellPos{ore.cell.x, ore.cell.y, Map::kSkyLevel}, defs.idOf("Things", ore.def));
    }
}

// The obsidian and the boulders on a volcano (volcano.md): where its shape says, on bare ground.
void Mineables::placeVolcano(const DefDatabase& defs) {
    const VolcanoShape& v = map_.volcano();
    if (!v.on) {
        return;
    }
    const DefId rock = defs.idOf("Things", "Rock_LavaBoulder"), glass = defs.idOf("Things", "Ore_Obsidian");
    const int reach = static_cast<int>(v.reach()) + 1, mx = static_cast<int>(v.x), my = static_cast<int>(v.y);
    for (int y = std::max(0, my - reach); y <= std::min(map_.height() - 1, my + reach); ++y) {
        for (int x = std::max(0, mx - reach); x <= std::min(map_.width() - 1, mx + reach); ++x) {
            const CellPos c{x, y, 0};
            if (map_.terrain(c) != Terrain::RoughStone || map_.hasStandingSolid(c)) {
                continue;
            }
            const int what = v.stands(x, y);
            if (what != 0 && place(c, what == 2 ? glass : rock)) {
                map_.setStandingSolid(c, what == 2 ? kObsidianRadius : kBoulderRadius);
            }
        }
    }
}

DefId Mineables::defAt(CellPos c) const {
    if (!map_inBounds(c)) {
        return DefId{};
    }
    const uint8_t k = kind_[indexOf(c)];
    return k == 0 ? DefId{} : kinds_[static_cast<size_t>(k) - 1].def;
}

int Mineables::kindOfDef(DefId def) const {
    return def.valid() && def.value < kindOfDef_.size() ? kindOfDef_[def.value] : -1;
}

int Mineables::maxHitPoints(DefId def) const {
    const int k = kindOfDef(def);
    return k < 0 ? 0 : kinds_[static_cast<size_t>(k)].hitPoints;
}

bool Mineables::isOre(DefId def) const {
    const int k = kindOfDef(def);
    return k >= 0 && kinds_[static_cast<size_t>(k)].isOre;
}

size_t Mineables::countOf(DefId def) const {
    const int k = kindOfDef(def);
    return k < 0 ? 0 : static_cast<size_t>(std::count(kind_.begin(), kind_.end(), static_cast<uint8_t>(k + 1)));
}

uint64_t Mineables::cellHash(size_t i) const {
    return splitMix64(splitMix64((static_cast<uint64_t>(i) << 16) | kind_[i]) ^ hp_[i]);
}

void Mineables::set(size_t i, uint8_t kind, uint16_t hp) {
    if (!touched_.empty()) {
        touched_[i] = true;
    }
    if (kind_[i] != 0) {
        hash_ ^= cellHash(i);
        --count_;
    }
    kind_[i] = kind;
    hp_[i] = kind != 0 ? hp : 0;
    if (kind != 0) {
        hash_ ^= cellHash(i);
        ++count_;
    }
}

bool Mineables::place(CellPos c, DefId def) {
    const int k = kindOfDef(def);
    if (k < 0 || !map_inBounds(c)) {
        return false;
    }
    if (!kinds_[static_cast<size_t>(k)].standing) {
        map_.setTerrain(c, Terrain::Rock);
    }
    set(indexOf(c), static_cast<uint8_t>(k + 1), static_cast<uint16_t>(kinds_[static_cast<size_t>(k)].hitPoints));
    return true;
}

bool Mineables::hit(CellPos c, int damage) {
    if (!has(c)) {
        return false;
    }
    const size_t i = indexOf(c);
    if (damage < static_cast<int>(hp_[i])) {
        set(i, kind_[i], static_cast<uint16_t>(hp_[i] - std::max(0, damage)));
        return false;
    }
    const bool standing = kinds_[static_cast<size_t>(kind_[i]) - 1].standing;
    set(i, 0, 0);
    open(c, standing, true);
    return true;
}

MineDrop Mineables::dropOf(CellPos c) const {
    MineDrop drop;
    if (!has(c)) {
        return drop;
    }
    const Kind& k = kinds_[static_cast<size_t>(kind_[indexOf(c)]) - 1];
    if (!k.dropDef.valid()) {
        return drop;
    }
    // One draw per cell: whether this cell holds a chunk is a fact about the cell.
    const uint64_t h = splitMix64(splitMix64(seed_ ^ 0x6368756E6BULL) ^ static_cast<uint64_t>(indexOf(c)));
    const double roll = static_cast<double>(h >> 11) * (1.0 / 9007199254740992.0);
    if (k.dropChance < 1.0 && roll >= k.dropChance) {
        return drop;
    }
    drop.def = k.dropDef;
    drop.count = k.dropCount;
    return drop;
}

DefId Mineables::chunkOf(CellPos c) const {
    std::vector<DefId> chunks;
    for (const DefId rock : rockTypes_) {
        const int k = kindOfDef(rock);
        if (k >= 0 && kinds_[static_cast<size_t>(k)].dropDef.valid()) {
            chunks.push_back(kinds_[static_cast<size_t>(k)].dropDef);
        }
    }
    if (chunks.empty() || !map_inBounds(c)) {
        return DefId{};
    }
    const uint64_t h = splitMix64(splitMix64(seed_ ^ 0x6472696C6CULL) ^ static_cast<uint64_t>(map_.index(c)));
    return chunks[h % chunks.size()];
}

void Mineables::generate(const DefDatabase& defs) {
    std::vector<size_t> rockKinds;
    std::vector<size_t> oreKinds;
    for (size_t k = 0; k < kinds_.size(); ++k) {
        if (kinds_[k].isOre) {
            oreKinds.push_back(k);
        } else if (kinds_[k].natural) {
            rockKinds.push_back(k);
        }
    }

    const Def* rules = defs.find("Rules", "WorkRules");
    const int typesMin = rules ? static_cast<int>(rules->numberAt("mining.rockTypesPerMap", 0, 2)) : 2;
    const int typesMax = rules ? static_cast<int>(rules->numberAt("mining.rockTypesPerMap", 1, 3)) : 3;
    const double orePer10k = rules ? rules->number("mining.orePerTenThousandRockCells", 6.0) : 6.0;

    Rng rng(splitMix64(seed_ ^ 0x726F636BULL), 11);
    // Which rock types this map has: a shuffle of the rock defs, the first few kept.
    for (size_t i = rockKinds.size(); i > 1; --i) {
        std::swap(rockKinds[i - 1], rockKinds[rng.below(static_cast<uint32_t>(i))]);
    }
    const size_t wanted = static_cast<size_t>(typesMin + static_cast<int>(rng.below(static_cast<uint32_t>(std::max(1, typesMax - typesMin + 1)))));
    rockKinds.resize(std::min(rockKinds.size(), std::max<size_t>(1, wanted)));
    for (const size_t k : rockKinds) {
        rockTypes_.push_back(kinds_[k].def);
    }

    std::vector<int> rockCells;
    const uint64_t typeSeed = splitMix64(seed_ ^ 0x7479706573ULL);
    for (int y = 0; y < map_.height(); ++y) {
        for (int x = 0; x < map_.width(); ++x) {
            const CellPos c{x, y, 0};
            if (map_.terrain(c) != Terrain::Rock) {
                continue;
            }
            const size_t i = indexOf(c);
            if (rockKinds.empty()) {
                continue;
            }
            const float n = mineNoise(typeSeed, x, y, kMineNoiseCell);
            const size_t pick = std::min(rockKinds.size() - 1, static_cast<size_t>(n * static_cast<float>(rockKinds.size())));
            const Kind& k = kinds_[rockKinds[pick]];
            set(i, static_cast<uint8_t>(rockKinds[pick] + 1), static_cast<uint16_t>(k.hitPoints));
            rockCells.push_back(static_cast<int>(i));
        }
    }

    // Ore lumps: a start cell in the rock, then random growth through neighbouring rock cells.
    if (rockCells.empty()) {
        return;
    }
    std::vector<int> frontier;
    for (const size_t k : oreKinds) {
        const Kind& ore = kinds_[k];
        if (!(ore.commonality > 0.0)) {
            continue;  // made only by the long-range mineral scanner: no random draw, so old maps stay the same
        }
        const double expected = static_cast<double>(rockCells.size()) / 10000.0 * orePer10k * ore.commonality;
        int lumps = static_cast<int>(expected);
        if (static_cast<double>(rng.next()) / 4294967296.0 < expected - static_cast<double>(lumps)) {
            ++lumps;
        }
        for (int lump = 0; lump < lumps; ++lump) {
            const int size = ore.lumpMin + static_cast<int>(rng.below(static_cast<uint32_t>(ore.lumpMax - ore.lumpMin + 1)));
            const int start = rockCells[rng.below(static_cast<uint32_t>(rockCells.size()))];
            frontier.assign(1, start);
            for (int placed = 0; placed < size && !frontier.empty();) {
                const size_t pickAt = rng.below(static_cast<uint32_t>(frontier.size()));
                const int i = frontier[pickAt];
                frontier[pickAt] = frontier.back();
                frontier.pop_back();
                const Kind& here = kinds_[static_cast<size_t>(kind_[static_cast<size_t>(i)]) - 1];
                if (here.isOre) {
                    continue;
                }
                set(static_cast<size_t>(i), static_cast<uint8_t>(k + 1), static_cast<uint16_t>(ore.hitPoints));
                ++placed;
                const CellPos c = map_.cellAt(i);
                const CellPos around[4] = {{c.x + 1, c.y, 0}, {c.x - 1, c.y, 0}, {c.x, c.y + 1, 0}, {c.x, c.y - 1, 0}};
                for (const CellPos& n : around) {
                    if (map_.onGround(n) && kind_[indexOf(n)] != 0 && !kinds_[static_cast<size_t>(kind_[indexOf(n)]) - 1].isOre) {
                        frontier.push_back(static_cast<int>(indexOf(n)));
                    }
                }
            }
        }
    }
}

std::vector<MineableRecord> Mineables::records() const {
    std::vector<MineableRecord> out;
    out.reserve(count_);
    for (size_t i = 0; i < kind_.size(); ++i) {
        if (kind_[i] != 0) {
            out.push_back(MineableRecord{static_cast<int>(i), kinds_[static_cast<size_t>(kind_[i]) - 1].def, hp_[i]});
        }
    }
    return out;
}

bool Mineables::changes(std::vector<MineableRecord>& rock, std::vector<uint32_t>& dug) const {
    if (touched_.empty()) {
        return false;
    }
    for (size_t i = 0; i < touched_.size(); ++i) {
        if (!touched_[i]) {
            continue;
        }
        if (kind_[i] != 0) {
            rock.push_back(MineableRecord{static_cast<int>(i), kinds_[static_cast<size_t>(kind_[i]) - 1].def, hp_[i]});
        } else {
            dug.push_back(static_cast<uint32_t>(i));
        }
    }
    return true;
}

bool Mineables::restoreChanges(const std::vector<MineableRecord>& rock, const std::vector<uint32_t>& dug) {
    // The seed's layer with the changes in it, restored as a whole: one place knows how lair walls and columns open.
    std::vector<MineableRecord> all(kind_.size());
    for (const MineableRecord& r : records()) {
        all[static_cast<size_t>(r.cell)] = r;
    }
    std::vector<bool> changed(kind_.size(), false);
    for (const uint32_t cell : dug) {
        if (cell >= kind_.size()) {
            return false;
        }
        all[cell].hitPoints = 0;
        changed[cell] = true;
    }
    for (const MineableRecord& r : rock) {
        if (r.cell < 0 || static_cast<size_t>(r.cell) >= kind_.size() || r.hitPoints == 0) {
            return false;
        }
        all[static_cast<size_t>(r.cell)] = r;
        changed[static_cast<size_t>(r.cell)] = true;
    }
    all.erase(std::remove_if(all.begin(), all.end(), [](const MineableRecord& r) { return r.hitPoints == 0; }), all.end());
    if (!restore(all, true)) {
        return false;
    }
    touched_ = std::move(changed);
    return true;
}

bool Mineables::restore(const std::vector<MineableRecord>& records, bool cavesKept) {
    // Rock cells with no record were mined (when the map has rock types at all, else the rock is
    // plain solid ground that was never in the layer); cells with one are rock (a test may have
    // placed it).
    touched_.clear();  // where these came from isn't known
    std::vector<uint8_t> wasRock(kind_.size(), 0);  // 1 plain rock, 2 a wall of the lair, 3 something standing
    for (size_t i = 0; i < kind_.size(); ++i) {
        const CellPos c = cellOfIndex(i);
        if (kind_[i] != 0 && kinds_[static_cast<size_t>(kind_[i]) - 1].standing) {
            wasRock[i] = 3;
        } else if (c.level == Map::kDeepLevel) {
            wasRock[i] = kind_[i] != 0 ? 2 : 0;
        } else {
            wasRock[i] = map_.terrain(c) == Terrain::Rock ? 1 : 0;
        }
    }
    std::vector<std::pair<size_t, uint8_t>> untold;  // from before saves knew of them: they stand as they were made
    for (size_t i = 0; i < kind_.size() && !cavesKept; ++i) {
        if (wasRock[i] >= 2) {
            untold.emplace_back(i, kind_[i]);
        }
    }
    std::fill(kind_.begin(), kind_.end(), uint8_t{0});
    std::fill(hp_.begin(), hp_.end(), uint16_t{0});
    count_ = 0;
    hash_ = 0;
    for (const MineableRecord& r : records) {
        const int k = kindOfDef(r.def);
        if (k < 0 || r.cell < 0 || static_cast<size_t>(r.cell) >= kind_.size() || kind_[static_cast<size_t>(r.cell)] != 0 ||
            r.hitPoints == 0 || r.hitPoints > kinds_[static_cast<size_t>(k)].hitPoints) {
            std::fill(kind_.begin(), kind_.end(), uint8_t{0});
            std::fill(hp_.begin(), hp_.end(), uint16_t{0});
            count_ = 0;
            hash_ = 0;
            return false;
        }
        set(static_cast<size_t>(r.cell), static_cast<uint8_t>(k + 1), r.hitPoints);
    }
    for (const auto& [i, kind] : untold) {
        if (kind_[i] == 0) {
            set(i, kind, static_cast<uint16_t>(kinds_[static_cast<size_t>(kind) - 1].hitPoints));
        }
    }
    // The lair opens from the inside out: a cell behind a wall is one only once the wall is gone.
    std::vector<size_t> opened;
    for (size_t i = 0; i < kind_.size(); ++i) {
        if (wasRock[i] == 2 && kind_[i] == 0) {
            opened.push_back(i);
        }
    }
    for (size_t head = 0; head < opened.size(); ++head) {
        const CellPos c = cellOfIndex(opened[head]);
        open(c, false, false);
        for (int dy = -1; dy <= 1; ++dy) {
            for (int dx = -1; dx <= 1; ++dx) {
                const CellPos n{c.x + dx, c.y + dy, c.level};
                if (map_.canDigDeep(n) && kind_[indexOf(n)] == 0 && wasRock[indexOf(n)] == 0) {
                    wasRock[indexOf(n)] = 2;
                    opened.push_back(indexOf(n));
                }
            }
        }
    }
    for (size_t i = 0; i < kind_.size(); ++i) {
        const CellPos c = cellOfIndex(i);
        if (kind_[i] != 0) {
            if (c.level != Map::kDeepLevel && !kinds_[static_cast<size_t>(kind_[i]) - 1].standing) {
                map_.setTerrain(c, Terrain::Rock);
            }
        } else if (wasRock[i] == 3) {
            open(c, true, false);
        } else if (wasRock[i] == 1 && !rockTypes_.empty()) {
            map_.setTerrain(c, Terrain::RoughStone);  // every rock cell had a record once: this one was mined
        }
    }
    return true;
}

}  // namespace colony
