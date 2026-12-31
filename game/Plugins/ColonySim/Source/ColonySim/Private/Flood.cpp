// Flowing water: floods, burst tanks and pools, rivers let in (docs/design/flood.md).
#include "ColonySim/Flood.h"

#include "ColonySim/Hash.h"
#include "ColonySim/Map.h"
#include "ColonySim/Things.h"

#include <algorithm>
#include <cmath>

namespace colony {

namespace {

// What a cell is to water.
enum FloodKind : uint8_t {
    kFloodOpen,       // holds water, passes it to open neighbours
    kFloodWall,       // stops it: walls, rock, solid buildings
    kFloodReservoir,  // a river's or lake's own water: keeps its surface whatever flows in or out
    kFloodAir,        // an upper storey with no floor: water falls through to the storey below
    kFloodOff,        // off the map: water that gets there is gone
};

constexpr int kFloodDx[4] = {1, -1, 0, 0};
constexpr int kFloodDy[4] = {0, 0, 1, -1};
constexpr int kFloodBack[4] = {1, 0, 3, 2};

float floodNum(const Def& d, const char* key, float fallback) {
    return static_cast<float>(d.number(key, static_cast<double>(fallback)));
}

}  // namespace

struct Flood::Chunk {
    int key = 0;
    int level = 0;
    int cx = 0;
    int cy = 0;
    std::array<float, kCells> depth{};
    std::array<float, kCells * 4> flux{};
    std::array<CellInfo, kCells> cells{};
    std::array<float, kCells> drawn{};
    float maxDelta = 0.0f;
    int quiet = 0;
    bool awake = true;
    bool dirty = true;
    bool fluxOut = false;  // a cell of it sent water into a chunk that wasn't there (made before the depths move)
    uint64_t version = 1;

    CellPos cellOf(int i) const { return CellPos{cx * kChunk + i % kChunk, cy * kChunk + i / kChunk, level}; }
};

FloodNumbers FloodNumbers::read(const DefDatabase& defs) {
    FloodNumbers n;
    if (const Def* d = defs.find("Rules", "FloodRules")) {
        n.friction = std::clamp(floodNum(*d, "friction", n.friction), 0.0f, 0.5f);
        n.doorSeep = std::clamp(floodNum(*d, "doorSeep", n.doorSeep), 0.0f, 1.0f);
        n.minDepthM = std::max(0.0f, floodNum(*d, "minDepthM", n.minDepthM));
        n.wetDepthM = std::max(n.minDepthM, floodNum(*d, "wetDepthM", n.wetDepthM));
        n.quietDeltaM = std::max(0.0f, floodNum(*d, "quietDeltaM", n.quietDeltaM));
        n.quietSteps = std::max(1, static_cast<int>(d->integer("quietSteps", n.quietSteps)));
        n.soakSoilMmPerHour = std::max(0.0f, floodNum(*d, "soakSoilMmPerHour", n.soakSoilMmPerHour));
        n.soakSandMmPerHour = std::max(0.0f, floodNum(*d, "soakSandMmPerHour", n.soakSandMmPerHour));
        n.soakGravelMmPerHour = std::max(0.0f, floodNum(*d, "soakGravelMmPerHour", n.soakGravelMmPerHour));
        n.evaporateMmPerDay = std::max(0.0f, floodNum(*d, "evaporateMmPerDay", n.evaporateMmPerDay));
        n.soakEvery = std::max(1, static_cast<int>(d->integer("soakEvery", n.soakEvery)));
        n.floatMinDepthM = std::max(0.01f, floodNum(*d, "floatMinDepthM", n.floatMinDepthM));
        n.driftMinSpeed = std::max(0.01f, floodNum(*d, "driftMinSpeed", n.driftMinSpeed));
    }
    return n;
}

Flood::Flood(Map& map, Things& things, const DefDatabase& defs)
    : map_(map), things_(things), defs_(defs), numbers_(FloodNumbers::read(defs)) {
    chunksX_ = (map_.width() + kChunk - 1) / kChunk;
    chunksY_ = (map_.height() + kChunk - 1) / kChunk;
    defInfo_.resize(defs.size());
    for (const DefId id : defs.idsOfKind("Things")) {
        const Def& d = defs.get(id);
        DefInfo& in = defInfo_[id.value];
        in.holdsM = std::max(0.0f, floodNum(d, "water.holdsM", 0.0f));
        in.fillM = std::clamp(floodNum(d, "water.fillM", in.holdsM), 0.0f, in.holdsM);
        in.open = d.flag("water.open");
        in.barrierM = std::max(0.0f, floodNum(d, "water.barrierM", 0.0f));
        in.pumpLitres = std::max(0.0f, floodNum(d, "water.pumpLitres", 0.0f));
        // Light, burnable things float (ours: wood, cloth, food, plants, medicine; metal and stone sink); a def can say.
        if (d.has("water.floats")) {
            in.floats = d.flag("water.floats");
        } else {
            bool hard = false;
            for (size_t i = 0; i < d.count("stuffProps.categories"); ++i) {
                const std::string cat = d.textAt("stuffProps.categories", i);
                hard = hard || cat == "Metallic" || cat == "Stony";
            }
            in.floats = !hard && d.text("category") != "Building" && d.text("category") != "Pawn" &&
                        d.number("stats.flammability", 0.0) >= 0.5 && d.number("stats.mass", 1.0) <= 5.0;
        }
    }
}

Flood::~Flood() = default;

const Flood::DefInfo& Flood::info(DefId def) const {
    static const DefInfo kNone;
    return def.valid() && def.value < defInfo_.size() ? defInfo_[def.value] : kNone;
}

DefId Flood::defOf(Entity thing) const {
    const entt::registry& reg = things_.registry();
    if (thing == kNoEntity || !reg.valid(thing)) {
        return DefId{};
    }
    const Thing* t = reg.try_get<Thing>(thing);
    return t != nullptr ? t->def : DefId{};
}

int Flood::keyOf(int level, int chunkX, int chunkY) const { return (level * chunksY_ + chunkY) * chunksX_ + chunkX; }

Flood::Chunk* Flood::find(CellPos c) {
    if (!map_.inBounds(c)) {
        return nullptr;
    }
    const auto it = chunks_.find(keyOf(c.level, c.x / kChunk, c.y / kChunk));
    return it != chunks_.end() ? it->second.get() : nullptr;
}

const Flood::Chunk* Flood::find(CellPos c) const {
    if (!map_.inBounds(c)) {
        return nullptr;
    }
    const auto it = chunks_.find(keyOf(c.level, c.x / kChunk, c.y / kChunk));
    return it != chunks_.end() ? it->second.get() : nullptr;
}

Flood::Chunk& Flood::makeKey(int key) {
    std::unique_ptr<Chunk>& slot = chunks_[key];
    if (!slot) {
        slot = std::make_unique<Chunk>();
        slot->key = key;
        slot->cx = key % chunksX_;
        slot->cy = (key / chunksX_) % chunksY_;
        slot->level = key / (chunksX_ * chunksY_);
        refresh(*slot);
    }
    if (!slot->awake) {
        slot->awake = true;
        slot->quiet = 0;
    }
    return *slot;
}

Flood::Chunk& Flood::make(CellPos c) { return makeKey(keyOf(c.level, c.x / kChunk, c.y / kChunk)); }

Flood::CellInfo Flood::cellInfo(CellPos c) const {
    CellInfo out;
    if (!map_.inBounds(c)) {
        out.kind = kFloodOff;
        return out;
    }
    // The cell's floor is its highest corner: water stands in a cell only where all of it is under the surface, so a
    // river's bank, whose corners slope down into the water, stays dry while the land round it stands above the table.
    const int x1 = std::min(c.x + 1, map_.width() - 1);
    const int y1 = std::min(c.y + 1, map_.height() - 1);
    out.floor = std::max({map_.groundHeight(c), map_.groundHeight(CellPos{x1, c.y, c.level}), map_.groundHeight(CellPos{c.x, y1, c.level}),
                          map_.groundHeight(CellPos{x1, y1, c.level})});
    const Terrain t = map_.terrain(c);
    if (c.level > 0 && t == Terrain::Air) {
        out.kind = kFloodAir;
        return out;
    }
    if (t == Terrain::Rock) {
        out.kind = kFloodWall;
        return out;
    }
    const Entity b = map_.buildingAt(c);
    if (b != kNoEntity) {
        const DefInfo& di = info(defOf(b));
        if (di.holdsM > 0.0f) {
            out.holder = b;
            return out;
        }
        const Passage p = map_.passage(c);
        if (p == Passage::Blocked) {
            out.kind = kFloodWall;
            return out;
        }
        if (p == Passage::Door && map_.obstacleDm(c) > 0) {
            out.seep = numbers_.doorSeep;
        }
        out.floor += di.barrierM;
    }
    if (map_.hasPool(c)) {
        out.floor = map_.poolFloor(c).floor;
        out.lined = true;
        return out;
    }
    if (c.level == 0 && (t == Terrain::Water || t == Terrain::ShallowWater)) {
        const float s = map_.waterSurface(c);
        if (!std::isnan(s)) {
            out.kind = kFloodReservoir;
            out.reservoir = s;
            out.floor = std::min(out.floor, s);
            // Rivers and lakes stand at the water table and spill into anything dug below it. A pond put down by hand
            // on flat ground (test maps, a flat map with no table) has its own banks: it takes water but gives none.
            out.spills = s == map_.waterTable();
        }
    }
    return out;
}

Flood::CellInfo Flood::infoAt(CellPos c) const {
    if (const Chunk* ch = find(c); ch != nullptr && !ch->dirty) {
        return ch->cells[static_cast<size_t>((c.y % kChunk) * kChunk + c.x % kChunk)];
    }
    return cellInfo(c);
}

void Flood::refresh(Chunk& chunk) {
    for (int i = 0; i < kCells; ++i) {
        const CellPos c = chunk.cellOf(i);
        chunk.cells[static_cast<size_t>(i)] = cellInfo(c);
        const CellInfo& ci = chunk.cells[static_cast<size_t>(i)];
        if (ci.kind != kFloodOpen) {
            // Water can't be in a wall, a reservoir or the air: what was there goes to the cells round it.
            float& d = chunk.depth[static_cast<size_t>(i)];
            if (d > 0.0f && ci.kind != kFloodOff) {
                const float litres = d * 1000.0f;
                d = 0.0f;
                if (ci.kind == kFloodAir) {
                    falls_.push_back(Fall{c, litres / 1000.0f / numbers_.stepSeconds});
                    pour(CellPos{c.x, c.y, c.level - 1}, litres);
                } else if (ci.kind == kFloodWall) {
                    pour(c, litres);
                }
            }
            for (int k = 0; k < 4; ++k) {
                chunk.flux[static_cast<size_t>(i * 4 + k)] = 0.0f;
            }
        }
    }
    chunk.dirty = false;
}

float Flood::levelAt(CellPos c, const CellInfo& ci) const {
    switch (ci.kind) {
        case kFloodReservoir: return ci.reservoir;
        case kFloodAir: return ci.floor - Map::kLevelHeightM;  // falls to the storey below
        case kFloodOff: return -1.0e9f;                         // unused: off-map edges are handled apart
        default: break;
    }
    const Chunk* ch = find(c);
    const float d = ch != nullptr ? ch->depth[static_cast<size_t>((c.y % kChunk) * kChunk + c.x % kChunk)] : 0.0f;
    return ci.floor + d;
}

void Flood::noteCell(CellPos cell) {
    if (!map_.inBounds(cell)) {
        return;
    }
    // The river model reads only its water cells (and those it blocked): a change on dry land leaves it as it is.
    if (!riverDirty_ && river_ && river_->contains(cell)) {
        const Terrain t = map_.terrain(cell);
        const size_t i = river_->index(cell);
        if (t == Terrain::Water || t == Terrain::ShallowWater || river_->field.depth[i] > 0.0f || river_->field.solid[i] != 0) {
            riverNoted_.push_back(cell);
        }
    }
    if (Chunk* ch = find(cell)) {
        ch->dirty = true;
    }
    // Neighbours across a chunk's edge read this cell too.
    for (int k = 0; k < 4; ++k) {
        const CellPos n{cell.x + kFloodDx[k], cell.y + kFloodDy[k], cell.level};
        if (n.x / kChunk != cell.x / kChunk || n.y / kChunk != cell.y / kChunk) {
            if (Chunk* nc = find(n)) {
                nc->dirty = true;
            }
        }
    }
    if (woken_.empty() || !(woken_.back() == cell)) {
        woken_.push_back(cell);
    }
}

void Flood::applyWoken() {
    if (woken_.empty()) {
        return;
    }
    std::vector<CellPos> cells;
    cells.swap(woken_);
    for (const CellPos& c : cells) {
        // Water near a change starts moving again: the cell itself, the cells round it, and the storey under a floor
        // taken up.
        bool near = false;
        for (int k = -1; k < 4; ++k) {
            const CellPos n = k < 0 ? c : CellPos{c.x + kFloodDx[k], c.y + kFloodDy[k], c.level};
            if (!map_.inBounds(n)) {
                continue;
            }
            const CellInfo ci = infoAt(n);
            if (ci.kind == kFloodReservoir || depth(n) > 0.0f) {
                near = true;
                make(n);
            }
        }
        const CellPos above{c.x, c.y, c.level + 1};
        if (map_.inBounds(above) && depth(above) > 0.0f) {
            near = true;
            make(above);
        }
        if (near) {
            make(c);
        }
    }
}

bool Flood::pour(CellPos cell, float litres) {
    if (litres <= 0.0f) {
        return false;
    }
    if (cell.level >= Map::kLevels) {
        return true;  // on a floating top: over the edge and away as mist
    }
    // Down through floorless storeys.
    for (int guard = 0; guard < Map::kLevels && map_.inBounds(cell); ++guard) {
        const CellInfo ci = infoAt(cell);
        if (ci.kind == kFloodAir && cell.level > 0) {
            cell.level -= 1;
            continue;
        }
        if (ci.kind == kFloodWall) {
            // Into the open cells round it, shared evenly; nothing if there are none.
            std::vector<CellPos> open;
            for (int k = 0; k < 4; ++k) {
                const CellPos n{cell.x + kFloodDx[k], cell.y + kFloodDy[k], cell.level};
                if (map_.inBounds(n) && infoAt(n).kind == kFloodOpen) {
                    open.push_back(n);
                }
            }
            if (open.empty()) {
                return false;
            }
            for (const CellPos& n : open) {
                pour(n, litres / static_cast<float>(open.size()));
            }
            return true;
        }
        if (ci.kind == kFloodReservoir) {
            return true;  // into the river or lake: it takes it
        }
        if (ci.kind != kFloodOpen) {
            return false;
        }
        Chunk& ch = make(cell);
        ch.depth[static_cast<size_t>((cell.y % kChunk) * kChunk + cell.x % kChunk)] += litres / 1000.0f;
        return true;
    }
    return false;
}

float Flood::take(CellPos cell, float metres) {
    Chunk* ch = find(cell);
    if (ch == nullptr) {
        return 0.0f;
    }
    float& d = ch->depth[static_cast<size_t>((cell.y % kChunk) * kChunk + cell.x % kChunk)];
    const float out = std::clamp(metres, 0.0f, d);
    if (out > 0.0f) {
        d -= out;
        lostM3_ += static_cast<double>(out);
        if (!ch->awake) {
            ch->awake = true;
            ch->quiet = 0;
        }
    }
    return out;
}

bool Flood::fill(Entity building) {
    const entt::registry& reg = things_.registry();
    if (building == kNoEntity || !reg.valid(building)) {
        return false;
    }
    const DefInfo& di = info(defOf(building));
    const Footprint* fp = reg.try_get<Footprint>(building);
    if (di.fillM <= 0.0f || fp == nullptr || !reg.all_of<Position>(building)) {
        return false;
    }
    const CellRect r = fp->rect();
    for (int y = r.minY; y < r.minY + r.sizeY; ++y) {
        for (int x = r.minX; x < r.minX + r.sizeX; ++x) {
            const CellPos c{x, y, r.level};
            if (!map_.inBounds(c)) {
                continue;
            }
            Chunk& ch = make(c);
            if (ch.dirty) {
                refresh(ch);
            }
            const size_t i = static_cast<size_t>((c.y % kChunk) * kChunk + c.x % kChunk);
            if (ch.cells[i].holder == building) {
                ch.depth[i] = std::max(ch.depth[i], di.fillM);
            }
        }
    }
    return true;
}

void Flood::fillBuilt(const std::vector<Event>& events, size_t from) {
    for (size_t i = from; i < events.size(); ++i) {
        const Event& e = events[i];
        if (e.type == EventType::ThingSpawned && info(e.def).fillM > 0.0f) {
            fill(e.thing);
        }
    }
}

int Flood::addSource(CellPos cell, float litresPerStep, int64_t steps) {
    if (!map_.inBounds(cell) || !(litresPerStep > 0.0f) || steps == 0) {
        return 0;
    }
    sources_.push_back(FloodSource{nextSource_, cell, litresPerStep, steps});
    return nextSource_++;
}

bool Flood::stopSource(int id) {
    const auto it = std::find_if(sources_.begin(), sources_.end(), [id](const FloodSource& s) { return s.id == id; });
    if (it == sources_.end()) {
        return false;
    }
    sources_.erase(it);
    return true;
}

void Flood::runSources() {
    for (FloodSource& s : sources_) {
        pour(s.cell, s.litresPerStep);
        if (s.steps > 0) {
            --s.steps;
        }
    }
    sources_.erase(std::remove_if(sources_.begin(), sources_.end(), [](const FloodSource& s) { return s.steps == 0; }), sources_.end());
}

void Flood::findPumps() {
    if (pumpsAt_ == map_.buildingChanges()) {
        return;
    }
    pumpsAt_ = map_.buildingChanges();
    pumps_.clear();
    bool any = false;
    for (const DefInfo& di : defInfo_) {
        any = any || di.pumpLitres > 0.0f;
    }
    if (!any) {
        return;
    }
    const entt::registry& reg = things_.registry();
    for (const auto [e, thing, pos] : reg.view<const Thing, const Position>().each()) {
        if (info(thing.def).pumpLitres > 0.0f && reg.all_of<Footprint>(e)) {
            pumps_.push_back(e);
        }
    }
    std::sort(pumps_.begin(), pumps_.end());
}

void Flood::pump() {
    findPumps();
    const entt::registry& reg = things_.registry();
    for (const Entity p : pumps_) {
        if (!reg.valid(p) || !reg.all_of<Position>(p) || !powered_ || !powered_(p)) {
            continue;
        }
        const Position& at = reg.get<Position>(p);
        const CellPos c = cellOf(at);
        float left = info(defOf(p)).pumpLitres / 1000.0f;
        // The deepest of its cell and the eight round it first, until the step's litres are taken.
        for (int pass = 0; pass < 9 && left > 0.0f; ++pass) {
            Chunk* best = nullptr;
            size_t bestI = 0;
            float bestD = numbers_.minDepthM;
            for (int dy = -1; dy <= 1; ++dy) {
                for (int dx = -1; dx <= 1; ++dx) {
                    const CellPos n{c.x + dx, c.y + dy, c.level};
                    Chunk* ch = find(n);
                    if (ch == nullptr) {
                        continue;
                    }
                    const size_t i = static_cast<size_t>((n.y % kChunk) * kChunk + n.x % kChunk);
                    if (ch->depth[i] > bestD && ch->cells[i].holder == kNoEntity) {
                        best = ch;
                        bestI = i;
                        bestD = ch->depth[i];
                    }
                }
            }
            if (best == nullptr) {
                break;
            }
            const float take = std::min(left, best->depth[bestI]);
            best->depth[bestI] -= take;
            left -= take;
            lostM3_ += static_cast<double>(take);
            if (!best->awake) {
                best->awake = true;
                best->quiet = 0;
            }
        }
    }
}

void Flood::flow() {
    const float dt = numbers_.stepSeconds;
    const float g = numbers_.gravity;
    const float keep = 1.0f - numbers_.friction;
    std::vector<Chunk*> awake;
    for (auto& [key, ch] : chunks_) {
        if (ch->awake) {
            if (ch->dirty) {
                refresh(*ch);
            }
            awake.push_back(ch.get());
        }
    }
    // 1. Each cell's outflow along its four edges ("virtual pipes"): sped up by the difference of the water surfaces,
    // slowed by friction, never more than a free surge of the water over the edge carries, never more than the cell holds.
    std::vector<int> made;
    for (Chunk* ch : awake) {
        ch->fluxOut = false;
        for (int i = 0; i < kCells; ++i) {
            const CellInfo& ci = ch->cells[static_cast<size_t>(i)];
            float* f = &ch->flux[static_cast<size_t>(i * 4)];
            const float d = ch->depth[static_cast<size_t>(i)];
            if ((ci.kind != kFloodOpen && ci.kind != kFloodReservoir) || (ci.kind == kFloodOpen && d <= 0.0f) ||
                (ci.kind == kFloodReservoir && !ci.spills)) {
                f[0] = f[1] = f[2] = f[3] = 0.0f;
                continue;
            }
            const CellPos c = ch->cellOf(i);
            const float h = ci.kind == kFloodReservoir ? ci.reservoir : ci.floor + d;
            float sum = 0.0f;
            for (int k = 0; k < 4; ++k) {
                const CellPos n{c.x + kFloodDx[k], c.y + kFloodDy[k], c.level};
                const bool sameChunk = n.x >= ch->cx * kChunk && n.x < (ch->cx + 1) * kChunk && n.y >= ch->cy * kChunk &&
                                       n.y < (ch->cy + 1) * kChunk;
                const CellInfo ni = sameChunk ? ch->cells[static_cast<size_t>((n.y % kChunk) * kChunk + n.x % kChunk)] : infoAt(n);
                float sill = 0.0f;
                float hn = 0.0f;
                float area = ci.seep;
                if (ni.kind == kFloodWall || (ci.kind == kFloodReservoir && ni.kind == kFloodReservoir) ||
                    ci.holder != ni.holder) {
                    f[k] = 0.0f;
                    continue;
                }
                if (ni.kind == kFloodOff) {
                    hn = ci.floor;  // over the map's edge: it runs off as onto flat ground
                    sill = ci.floor;
                } else {
                    hn = levelAt(n, ni);
                    sill = std::max(ci.floor, ni.kind == kFloodAir ? ci.floor : ni.floor);
                    area = std::min(area, ni.seep);
                }
                const float over = h - sill;  // how deep the water stands over the edge
                if (over <= 0.0f || h <= hn) {
                    f[k] = 0.0f;
                    continue;
                }
                float out = std::max(0.0f, f[k] * keep + dt * g * (h - hn) * area);
                // A surge over an edge moves at most at twice the speed of a wave in water that deep (a dam break's front).
                const float cap = 2.0f * over * std::sqrt(g * over) * area;
                out = std::min(out, cap);
                f[k] = out;
                sum += out;
                if (out > 0.0f && !sameChunk && ni.kind != kFloodOff && find(n) == nullptr) {
                    made.push_back(keyOf(n.level, n.x / kChunk, n.y / kChunk));
                }
            }
            if (ci.kind == kFloodOpen && sum * dt > d) {
                const float scale = d / (sum * dt);
                for (int k = 0; k < 4; ++k) {
                    f[k] *= scale;
                }
            }
        }
    }
    for (const int key : made) {
        if (chunks_.find(key) == chunks_.end()) {
            awake.push_back(&makeKey(key));
        }
    }
    // 2. Depths move by what flows in and out. Water flowing into the air falls to the storey below, off the map it's gone.
    std::vector<std::pair<CellPos, float>> falling;
    for (Chunk* ch : awake) {
        ch->maxDelta = 0.0f;
        for (int i = 0; i < kCells; ++i) {
            const CellInfo& ci = ch->cells[static_cast<size_t>(i)];
            const CellPos c = ch->cellOf(i);
            float in = 0.0f;
            for (int k = 0; k < 4; ++k) {
                const CellPos n{c.x + kFloodDx[k], c.y + kFloodDy[k], c.level};
                const Chunk* nc = (n.x >= ch->cx * kChunk && n.x < (ch->cx + 1) * kChunk && n.y >= ch->cy * kChunk &&
                                   n.y < (ch->cy + 1) * kChunk)
                                      ? ch
                                      : find(n);
                if (nc == nullptr || !nc->awake) {
                    continue;
                }
                in += nc->flux[static_cast<size_t>(((n.y % kChunk) * kChunk + n.x % kChunk) * 4 + kFloodBack[k])];
            }
            const float* f = &ch->flux[static_cast<size_t>(i * 4)];
            if (ci.kind == kFloodOpen) {
                const float out = f[0] + f[1] + f[2] + f[3];
                for (int k = 0; k < 4; ++k) {
                    if (f[k] > 0.0f && !map_.inBounds(CellPos{c.x + kFloodDx[k], c.y + kFloodDy[k], c.level})) {
                        lostM3_ += static_cast<double>(f[k] * dt);
                    }
                }
                float& d = ch->depth[static_cast<size_t>(i)];
                const float before = d;
                d = std::max(0.0f, d + dt * (in - out));
                ch->maxDelta = std::max(ch->maxDelta, std::fabs(d - before));
            } else if (ci.kind == kFloodAir && in > 0.0f) {
                falling.emplace_back(c, in * dt);
                ch->maxDelta = std::max(ch->maxDelta, in * dt);
            } else if (ci.kind == kFloodReservoir) {
                const float out = f[0] + f[1] + f[2] + f[3];
                ch->maxDelta = std::max(ch->maxDelta, std::max(in, out) * dt);
            }
        }
    }
    for (const auto& [c, m3] : falling) {
        falls_.push_back(Fall{c, m3 / dt});
        pour(CellPos{c.x, c.y, c.level - 1}, m3 * 1000.0f);
    }
}

void Flood::wakeAround(Chunk& chunk) {
    // A neighbour chunk is woken (or made) where water could cross the shared edge: its surface and ours differ there.
    for (int side = 0; side < 4; ++side) {
        const int ncx = chunk.cx + kFloodDx[side];
        const int ncy = chunk.cy + kFloodDy[side];
        if (ncx < 0 || ncy < 0 || ncx >= chunksX_ || ncy >= chunksY_) {
            continue;
        }
        const int key = keyOf(chunk.level, ncx, ncy);
        const auto it = chunks_.find(key);
        if (it != chunks_.end() && it->second->awake) {
            continue;
        }
        bool wake = false;
        for (int j = 0; j < kChunk && !wake; ++j) {
            const int lx = side == 0 ? kChunk - 1 : side == 1 ? 0 : j;
            const int ly = side == 2 ? kChunk - 1 : side == 3 ? 0 : j;
            const int i = ly * kChunk + lx;
            const CellInfo& ci = chunk.cells[static_cast<size_t>(i)];
            if (ci.kind == kFloodWall || ci.kind == kFloodOff) {
                continue;
            }
            const CellPos c = chunk.cellOf(i);
            const CellPos n{c.x + kFloodDx[side], c.y + kFloodDy[side], c.level};
            const CellInfo ni = infoAt(n);
            if (ni.kind == kFloodWall || ni.holder != ci.holder || (ci.kind == kFloodReservoir && ni.kind == kFloodReservoir)) {
                continue;
            }
            const float h = ci.kind == kFloodReservoir ? ci.reservoir : ci.floor + chunk.depth[static_cast<size_t>(i)];
            const float hn = levelAt(n, ni);
            const bool ourWater = (ci.kind == kFloodReservoir && ci.spills) || chunk.depth[static_cast<size_t>(i)] > 0.0f;
            const bool theirWater = ni.kind == kFloodReservoir || depth(n) > 0.0f;
            wake = (ourWater && h > std::max(hn, ni.floor) + numbers_.quietDeltaM) ||
                   (theirWater && hn > std::max(h, ci.floor) + numbers_.quietDeltaM);
        }
        if (wake) {
            makeKey(key);
        }
    }
}

void Flood::soak() {
    const float hour = static_cast<float>(numbers_.soakEvery) / 3600.0f;  // a step is a game second
    for (auto& [key, ch] : chunks_) {
        bool any = false;
        for (int i = 0; i < kCells; ++i) {
            float& d = ch->depth[static_cast<size_t>(i)];
            if (d <= 0.0f) {
                continue;
            }
            const CellInfo& ci = ch->cells[static_cast<size_t>(i)];
            const CellPos c = ch->cellOf(i);
            float mm = 0.0f;
            if (ci.holder == kNoEntity) {
                if (c.level == 0 && !ci.lined) {
                    switch (map_.terrain(c)) {
                        case Terrain::Soil: mm += numbers_.soakSoilMmPerHour * hour; break;
                        case Terrain::Sand: mm += numbers_.soakSandMmPerHour * hour; break;
                        case Terrain::RoughStone: mm += numbers_.soakGravelMmPerHour * hour; break;
                        default: break;
                    }
                }
                if (!roofed_ || !roofed_(c)) {
                    mm += numbers_.evaporateMmPerDay * hour / 24.0f;
                }
            }
            const float before = d;
            d = std::max(0.0f, d - mm / 1000.0f);
            if (d < numbers_.minDepthM) {
                d = 0.0f;
            }
            lostM3_ += static_cast<double>(before - d);
            any = any || d > 0.0f;
        }
        (void)any;
    }
}

void Flood::drift(int64_t now) {
    // Floating things move a cell at a time with the current, about as fast as it flows.
    entt::registry& reg = things_.registry();
    std::vector<std::pair<Entity, CellPos>> moves;
    std::vector<Entity> lost;
    for (const auto& [key, ch] : chunks_) {
        if (!ch->awake) {
            continue;
        }
        for (int i = 0; i < kCells; ++i) {
            if (ch->depth[static_cast<size_t>(i)] < numbers_.floatMinDepthM || ch->cells[static_cast<size_t>(i)].holder != kNoEntity) {
                continue;
            }
            const CellPos c = ch->cellOf(i);
            const std::vector<Entity>& items = things_.itemsAt(c);
            if (items.empty()) {
                continue;
            }
            float vx = 0.0f;
            float vy = 0.0f;
            velocity(c, vx, vy);
            const float speed = std::sqrt(vx * vx + vy * vy);
            if (speed < numbers_.driftMinSpeed) {
                continue;
            }
            const int period = std::max(1, static_cast<int>(1.0f / (speed * numbers_.stepSeconds)));
            if ((now + map_.index(c)) % period != 0) {
                continue;
            }
            const int k = std::fabs(vx) >= std::fabs(vy) ? (vx > 0.0f ? 0 : 1) : (vy > 0.0f ? 2 : 3);
            const CellPos n{c.x + kFloodDx[k], c.y + kFloodDy[k], c.level};
            for (const Entity item : items) {
                if (!info(defOf(item)).floats) {
                    continue;
                }
                if (!map_.inBounds(n)) {
                    lost.push_back(item);
                    continue;
                }
                const CellInfo ni = infoAt(n);
                if (ni.kind == kFloodReservoir && map_.terrain(n) == Terrain::Water) {
                    lost.push_back(item);  // carried into a river's or lake's deep water
                } else if (ni.kind == kFloodOpen && ni.holder == kNoEntity && map_.walkable(n)) {
                    moves.emplace_back(item, n);
                }
            }
        }
    }
    for (const Entity item : lost) {
        if (reg.valid(item)) {
            things_.destroy(item);
            ++floatsLost_;
        }
    }
    for (const auto& [item, cell] : moves) {
        if (!reg.valid(item) || !reg.all_of<Position>(item)) {
            continue;
        }
        const CellPos from = cellOf(reg.get<Position>(item));
        things_.despawn(item);
        if (!things_.spawnAt(item, cell)) {
            things_.spawnAt(item, from);
        }
    }
}

void Flood::step(int64_t now, const std::vector<Event>& events, size_t from) {
    falls_.clear();
    fillBuilt(events, from);
    applyWoken();
    runSources();
    pump();
    if (chunks_.empty()) {
        return;
    }
    flow();
    if (now % numbers_.soakEvery == 0) {
        soak();
    }
    drift(now);
    // Settle: quiet chunks sleep, dry sleeping chunks go, drawn water that changed a centimetre counts as a change.
    std::vector<Chunk*> awake;
    for (auto& [key, ch] : chunks_) {
        if (ch->awake) {
            awake.push_back(ch.get());
        }
    }
    for (Chunk* ch : awake) {
        wakeAround(*ch);
    }
    std::vector<int> gone;
    for (auto& [key, ch] : chunks_) {
        bool wet = false;
        bool redraw = false;
        for (int i = 0; i < kCells; ++i) {
            float& d = ch->depth[static_cast<size_t>(i)];
            if (d > 0.0f && d < numbers_.minDepthM && ch->awake) {
                lostM3_ += static_cast<double>(d);
                d = 0.0f;
            }
            wet = wet || d > 0.0f;
            const float was = ch->drawn[static_cast<size_t>(i)];
            if (std::fabs(d - was) >= 0.01f || ((d >= numbers_.wetDepthM) != (was >= numbers_.wetDepthM))) {
                redraw = true;
            }
        }
        if (redraw) {
            ch->drawn = ch->depth;
            ++ch->version;
            ++changes_;
        }
        if (!ch->awake) {
            if (!wet) {
                gone.push_back(key);
            }
            continue;
        }
        ch->quiet = ch->maxDelta < numbers_.quietDeltaM ? ch->quiet + 1 : 0;
        if (ch->quiet >= numbers_.quietSteps) {
            ch->awake = false;
            ch->quiet = 0;
            ch->flux.fill(0.0f);
        }
    }
    for (const int key : gone) {
        chunks_.erase(key);
        ++changes_;
    }
}

float Flood::depth(CellPos cell) const {
    const Chunk* ch = find(cell);
    return ch != nullptr ? ch->depth[static_cast<size_t>((cell.y % kChunk) * kChunk + cell.x % kChunk)] : 0.0f;
}

float Flood::surface(CellPos cell) const {
    const Chunk* ch = find(cell);
    if (ch == nullptr) {
        return std::nanf("");
    }
    const size_t i = static_cast<size_t>((cell.y % kChunk) * kChunk + cell.x % kChunk);
    if (ch->depth[i] <= 0.0f) {
        return std::nanf("");
    }
    const CellInfo ci = ch->dirty ? cellInfo(cell) : ch->cells[i];
    return ci.floor + ch->depth[i];
}

float Flood::waterAt(CellPos cell) const {
    if (!map_.inBounds(cell) || cell.level >= Map::kLevels) {
        return std::nanf("");
    }
    const CellInfo ci = infoAt(cell);
    return ci.kind == kFloodReservoir ? ci.reservoir : surface(cell);
}

float Flood::pass(CellPos from, CellPos to, float m3) {
    if (m3 <= 0.0f || !map_.inBounds(from) || !map_.inBounds(to) || from.level >= Map::kLevels) {
        return 0.0f;
    }
    if (infoAt(from).kind != kFloodReservoir) {
        const double before = lostM3_;
        m3 = take(from, m3);  // a cell is a square metre
        lostM3_ = before;     // it isn't gone, it is elsewhere
    }
    if (m3 > 0.0f && !pour(to, m3 * 1000.0f)) {
        lostM3_ += static_cast<double>(m3);
    }
    return m3;
}

void Flood::velocity(CellPos cell, float& vx, float& vy) const {
    vx = 0.0f;
    vy = 0.0f;
    const Chunk* ch = find(cell);
    if (ch == nullptr || !ch->awake) {
        return;
    }
    const size_t i = static_cast<size_t>((cell.y % kChunk) * kChunk + cell.x % kChunk);
    const float d = ch->depth[i];
    if (d <= 0.0f) {
        return;
    }
    const auto fluxOf = [this](CellPos c, int k) {
        const Chunk* nc = find(c);
        return nc != nullptr && nc->awake ? nc->flux[static_cast<size_t>(((c.y % kChunk) * kChunk + c.x % kChunk) * 4 + k)] : 0.0f;
    };
    const float* f = &ch->flux[i * 4];
    // The flow through the cell's two faces each way, averaged, over its depth (1 m wide).
    const float left = fluxOf(CellPos{cell.x - 1, cell.y, cell.level}, 0) - f[1];
    const float right = f[0] - fluxOf(CellPos{cell.x + 1, cell.y, cell.level}, 1);
    const float down = fluxOf(CellPos{cell.x, cell.y - 1, cell.level}, 2) - f[3];
    const float up = f[2] - fluxOf(CellPos{cell.x, cell.y + 1, cell.level}, 3);
    const float dd = std::max(d, 0.05f);
    vx = 0.5f * (left + right) / dd;
    vy = 0.5f * (down + up) / dd;
}

bool Flood::hidden(CellPos cell) const {
    const Chunk* ch = find(cell);
    if (ch == nullptr) {
        return false;
    }
    const size_t i = static_cast<size_t>((cell.y % kChunk) * kChunk + cell.x % kChunk);
    const Entity h = ch->dirty ? cellInfo(cell).holder : ch->cells[i].holder;
    return h != kNoEntity && !info(defOf(h)).open;
}

bool Flood::openTo(CellPos from, CellPos to) const {
    if (!map_.inBounds(from) || !map_.inBounds(to)) {
        return false;
    }
    const CellInfo a = infoAt(from);
    const CellInfo b = infoAt(to);
    return b.kind == kFloodOpen && a.holder == b.holder && a.lined == b.lined;  // a pool's water ends at its edge
}

float Flood::heldBy(Entity building) const {
    const entt::registry& reg = things_.registry();
    if (building == kNoEntity || !reg.valid(building)) {
        return 0.0f;
    }
    const Footprint* fp = reg.try_get<Footprint>(building);
    if (fp == nullptr || !reg.all_of<Position>(building)) {
        return 0.0f;
    }
    const CellRect r = fp->rect();
    float sum = 0.0f;
    for (int y = r.minY; y < r.minY + r.sizeY; ++y) {
        for (int x = r.minX; x < r.minX + r.sizeX; ++x) {
            sum += depth(CellPos{x, y, r.level});
        }
    }
    return sum;
}

float Flood::capacityOf(Entity building) const {
    const entt::registry& reg = things_.registry();
    if (building == kNoEntity || !reg.valid(building)) {
        return 0.0f;
    }
    const Footprint* fp = reg.try_get<Footprint>(building);
    const CellRect r = fp != nullptr ? fp->rect() : CellRect{};
    return fp != nullptr ? info(defOf(building)).holdsM * static_cast<float>(r.sizeX * r.sizeY) : 0.0f;
}

std::vector<FloodChunkView> Flood::chunks() const {
    std::vector<FloodChunkView> out;
    out.reserve(chunks_.size());
    for (const auto& [key, ch] : chunks_) {
        out.push_back(FloodChunkView{ch->level, ch->cx, ch->cy, ch->version, ch->awake});
    }
    return out;
}

size_t Flood::awakeChunks() const {
    size_t n = 0;
    for (const auto& [key, ch] : chunks_) {
        n += ch->awake ? 1 : 0;
    }
    return n;
}

size_t Flood::wetCells() const {
    size_t n = 0;
    for (const auto& [key, ch] : chunks_) {
        for (const float d : ch->depth) {
            n += d >= numbers_.wetDepthM ? 1 : 0;
        }
    }
    return n;
}

double Flood::totalM3() const {
    double sum = 0.0;
    for (const auto& [key, ch] : chunks_) {
        for (const float d : ch->depth) {
            sum += static_cast<double>(d);
        }
    }
    return sum;
}

FloodSaved Flood::saved() const {
    FloodSaved out;
    for (const auto& [key, ch] : chunks_) {
        out.chunks.push_back(FloodChunkRecord{key, ch->awake, ch->quiet});
        for (int i = 0; i < kCells; ++i) {
            FloodRecord r;
            r.cell = ch->cellOf(i);
            r.depth = ch->depth[static_cast<size_t>(i)];
            bool any = r.depth != 0.0f;
            for (int k = 0; k < 4; ++k) {
                r.flux[static_cast<size_t>(k)] = ch->flux[static_cast<size_t>(i * 4 + k)];
                any = any || r.flux[static_cast<size_t>(k)] != 0.0f;
            }
            if (any) {
                out.cells.push_back(r);
            }
        }
    }
    out.woken = woken_;
    out.sources = sources_;
    out.nextSource = nextSource_;
    out.lostM3 = lostM3_;
    out.floatsLost = floatsLost_;
    return out;
}

bool Flood::restore(const FloodSaved& saved, std::string& error) {
    chunks_.clear();
    const int maxKey = keyOf(Map::kLevels - 1, chunksX_ - 1, chunksY_ - 1);
    for (const FloodChunkRecord& r : saved.chunks) {
        if (r.key < 0 || r.key > maxKey) {
            error = "the save has water outside the map";
            return false;
        }
        Chunk& ch = makeKey(r.key);
        ch.awake = r.awake;
        ch.quiet = r.quiet;
        ch.dirty = true;
    }
    for (const FloodRecord& r : saved.cells) {
        if (!map_.inBounds(r.cell) || !(r.depth >= 0.0f) || r.depth > 100.0f) {
            error = "the save has impossible water";
            return false;
        }
        const auto it = chunks_.find(keyOf(r.cell.level, r.cell.x / kChunk, r.cell.y / kChunk));
        if (it == chunks_.end()) {
            error = "the save has water in a chunk it doesn't list";
            return false;
        }
        Chunk& ch = *it->second;
        const size_t i = static_cast<size_t>((r.cell.y % kChunk) * kChunk + r.cell.x % kChunk);
        ch.depth[i] = r.depth;
        for (int k = 0; k < 4; ++k) {
            ch.flux[i * 4 + static_cast<size_t>(k)] = r.flux[static_cast<size_t>(k)];
        }
    }
    for (auto& [key, ch] : chunks_) {
        // The cache comes from the map as loaded, without moving any water (refresh would push water out of walls).
        for (int i = 0; i < kCells; ++i) {
            ch->cells[static_cast<size_t>(i)] = cellInfo(ch->cellOf(i));
        }
        ch->dirty = false;
        ch->drawn = ch->depth;
    }
    woken_ = saved.woken;
    sources_ = saved.sources;
    nextSource_ = std::max(1, saved.nextSource);
    for (const FloodSource& src : sources_) {
        if (!map_.inBounds(src.cell) || !(src.litresPerStep > 0.0f)) {
            error = "the save has a bad water source";
            return false;
        }
    }
    lostM3_ = saved.lostM3;
    floatsLost_ = saved.floatsLost;
    pumpsAt_ = ~0ULL;
    riverDirty_ = true;
    ++changes_;
    return true;
}

// River currents (docs/design/flood.md): RiverKit's conveyance-weighted solve over the box round the river, from the
// generator's current and the cells as they stand now. A pure function of the map (fixed iterations, sqrt only, kept to
// the centimetre a second), so a game and its reload, Windows and Linux, get the same current.
bool Flood::riverCell(CellPos c, float& depth) const {
    depth = 0.0f;
    const CellInfo ci = cellInfo(c);
    bool blocked = ci.kind == kFloodWall || ci.holder != kNoEntity;
    if (!blocked) {
        const Entity b = map_.buildingAt(c);
        blocked = b != kNoEntity && info(defOf(b)).barrierM > 0.0f;  // sandbags stand in the current
    }
    // Water under a wall or pier still counts as river for the solve without it (solveCurrentsAround).
    const Terrain t = map_.terrain(c);
    const float table = map_.waterSurface(c);
    if (ci.kind == kFloodReservoir || (blocked && (t == Terrain::Water || t == Terrain::ShallowWater) && !std::isnan(table))) {
        depth = std::max((ci.kind == kFloodReservoir ? ci.reservoir : table) - map_.groundHeight(c), 0.05f);
    }
    return blocked;
}

void Flood::solveRiver() const {
    riverDirty_ = false;
    riverNoted_.clear();
    river_.reset();
    if (!map_.hasFlow()) {
        return;
    }
    int x0 = map_.width();
    int y0 = map_.height();
    int x1 = -1;
    int y1 = -1;
    for (int y = 0; y < map_.height(); ++y) {
        for (int x = 0; x < map_.width(); ++x) {
            float vx = 0.0f;
            float vy = 0.0f;
            map_.baseFlowAt(CellPos{x, y, 0}, vx, vy);
            if (vx != 0.0f || vy != 0.0f) {
                x0 = std::min(x0, x);
                y0 = std::min(y0, y);
                x1 = std::max(x1, x);
                y1 = std::max(y1, y);
            }
        }
    }
    if (x1 < 0) {
        return;
    }
    constexpr int kRiverMargin = 2;
    x0 = std::max(0, x0 - kRiverMargin);
    y0 = std::max(0, y0 - kRiverMargin);
    x1 = std::min(map_.width() - 1, x1 + kRiverMargin);
    y1 = std::min(map_.height() - 1, y1 + kRiverMargin);
    auto model = std::make_unique<RiverModel>();
    model->x0 = x0;
    model->y0 = y0;
    riverkit::Field& f = model->field;
    f.resize(x1 - x0 + 1, y1 - y0 + 1, 1.0f);
    f.solid.assign(f.size(), 0);
    std::vector<float> baseX(f.size(), 0.0f);
    std::vector<float> baseY(f.size(), 0.0f);
    for (int j = 0; j < f.ny; ++j) {
        for (int i = 0; i < f.nx; ++i) {
            const CellPos c{x0 + i, y0 + j, 0};
            const size_t k = f.at(i, j);
            f.solid[k] = riverCell(c, f.depth[k]) ? 1 : 0;
            if (f.depth[k] > 0.0f) {
                map_.baseFlowAt(c, baseX[k], baseY[k]);
            }
        }
    }
    // The generator's current stays exactly as it was wherever nothing stands in the river; piers, walls and sandbags
    // bend it (RiverKit: the base plus what a solve with them changes from a solve without).
    riverkit::solveCurrentsAround(f, baseX, baseY);
    for (size_t k = 0; k < f.size(); ++k) {
        f.vx[k] = static_cast<float>(std::lround(f.vx[k] * 100.0f)) * 0.01f;
        f.vy[k] = static_cast<float>(std::lround(f.vy[k] * 100.0f)) * 0.01f;
    }
    riverkit::surfaceRelief(f, model->relief);
    model->version = ++riverVersion_;
    river_ = std::move(model);
}

const RiverModel* Flood::river() const {
    // Things come and go on the banks and in the shallows all day (a plant cut, a body put down): the solve, a fifth of a second
    // on a map of a kilometre, is only for a cell the current really meets differently.
    if (!riverDirty_ && river_ && !riverNoted_.empty()) {
        for (const CellPos c : riverNoted_) {
            const size_t i = river_->index(c);
            float depth = 0.0f;
            if (riverCell(c, depth) != (river_->field.solid[i] != 0) || depth != river_->field.depth[i]) {
                riverDirty_ = true;
                break;
            }
        }
        riverNoted_.clear();
    }
    if (riverDirty_) {
        solveRiver();
    }
    return river_.get();
}

bool Flood::riverCurrent(CellPos cell, float& vx, float& vy) const {
    if (cell.level != 0) {
        return false;
    }
    const RiverModel* m = river();
    if (m == nullptr || !m->contains(cell)) {
        return false;
    }
    const size_t i = m->index(cell);
    vx = m->field.vx[i];
    vy = m->field.vy[i];
    return true;
}

void Flood::hashState(StateHasher& h) const {
    if (chunks_.empty() && woken_.empty() && sources_.empty()) {
        return;
    }
    for (const FloodSource& src : sources_) {
        h.add(src.id);
        h.add(src.cell.x);
        h.add(src.cell.y);
        h.add(src.cell.level);
        h.add(src.litresPerStep);
        h.add(src.steps);
    }
    h.add(static_cast<uint64_t>(chunks_.size()));
    for (const auto& [key, ch] : chunks_) {
        h.add(key);
        h.add(ch->awake);
        h.add(ch->quiet);
        for (int i = 0; i < kCells; ++i) {
            h.add(ch->depth[static_cast<size_t>(i)]);
        }
        for (const float f : ch->flux) {
            h.add(f);
        }
    }
    h.add(static_cast<uint64_t>(woken_.size()));
    h.add(lostM3_);
    h.add(floatsLost_);
}

}  // namespace colony
