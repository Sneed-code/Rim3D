// Swimming pools and swimming for fun (docs/design/pools.md).
#include "ColonySim/Pools.h"
#include "ColonySim/Combat.h"

#include "ColonySim/Facilities.h"
#include "ColonySim/Flood.h"
#include "ColonySim/Hash.h"
#include "ColonySim/Map.h"
#include "ColonySim/PoolMoves.h"
#include "ColonySim/Random.h"
#include "ColonySim/Things.h"
#include "ColonySim/Water.h"

#include <algorithm>
#include <cmath>
#include <cstdio>

namespace colony {

namespace {

constexpr int kPoolDx[4] = {1, -1, 0, 0};
constexpr int kPoolDy[4] = {0, 0, 1, -1};
constexpr int kPoolChangeSteps = 90;     // three real seconds at the edge
constexpr int kPoolLegMostSteps = 1200;  // a leg that takes longer is given up
constexpr float kPoolThere = 0.3f;       // metres
constexpr float kPoolShoreM = 9.0f;      // how far from where it went in a swimmer keeps, in natural water
constexpr float kPoolApartM = 1.3f;      // swimmers keep this far apart
constexpr float kPoolReachM = 1.0f;      // a swimmer's arms and head, ahead of its middle

float poolNum(const Def& d, const char* path, float fallback) { return static_cast<float>(d.number(path, fallback)); }

float poolMid(int cell) { return static_cast<float>(cell) + 0.5f; }

// 0 up to but not including 1, from the pawn and the step: the sim's own dice are left alone.
float poolRoll(Entity pawn, int64_t step, uint64_t salt) {
    const uint64_t h = splitMix64(splitMix64(static_cast<uint64_t>(entt::to_integral(pawn)) * 0x9E3779B97F4A7C15ULL ^ static_cast<uint64_t>(step)) ^
                                  (salt * 0xC2B2AE3D27D4EB4FULL + 0x706F6F6CULL));
    return static_cast<float>(h >> 40) / 16777216.0f;
}

// The least distance between two pieces of line.
float poolPointLine(float px, float py, float ax, float ay, float bx, float by) {
    const float dx = bx - ax;
    const float dy = by - ay;
    const float len2 = dx * dx + dy * dy;
    const float t = len2 > 1.0e-6f ? std::clamp(((px - ax) * dx + (py - ay) * dy) / len2, 0.0f, 1.0f) : 0.0f;
    const float ex = ax + dx * t - px;
    const float ey = ay + dy * t - py;
    return std::sqrt(ex * ex + ey * ey);
}

float poolLineLine(float ax, float ay, float bx, float by, float cx, float cy, float dx, float dy) {
    const auto side = [](float px, float py, float qx, float qy, float rx, float ry) { return (qx - px) * (ry - py) - (qy - py) * (rx - px); };
    if (side(ax, ay, bx, by, cx, cy) * side(ax, ay, bx, by, dx, dy) < 0.0f && side(cx, cy, dx, dy, ax, ay) * side(cx, cy, dx, dy, bx, by) < 0.0f) {
        return 0.0f;
    }
    return std::min({poolPointLine(ax, ay, cx, cy, dx, dy), poolPointLine(bx, by, cx, cy, dx, dy), poolPointLine(cx, cy, ax, ay, bx, by),
                     poolPointLine(dx, dy, ax, ay, bx, by)});
}

std::string poolText(const char* format, double a, double b = 0.0) {
    char buffer[160];
    std::snprintf(buffer, sizeof(buffer), format, a, b);
    return buffer;
}

}  // namespace

const char* swimStrokeName(SwimStroke stroke) {
    switch (stroke) {
        case SwimStroke::None: return "none";
        case SwimStroke::Crawl: return "crawl";
        case SwimStroke::Breast: return "breaststroke";
        case SwimStroke::Back: return "backstroke";
        case SwimStroke::Butterfly: return "butterfly";
        case SwimStroke::Tread: return "treading water";
        case SwimStroke::Float: return "floating";
        case SwimStroke::Stand: return "standing in the water";
        case SwimStroke::GetIn: return "getting in";
        case SwimStroke::GetOut: return "getting out";
        case SwimStroke::SitIn: return "sitting on the edge";
        case SwimStroke::PullOut: return "climbing out";
        case SwimStroke::LadderIn: return "down the ladder";
        case SwimStroke::LadderOut: return "up the ladder";
    }
    return "?";
}

// Against kSwimSpeedFactor (0.2, about 0.9 m/s): people's own easy paces, a crawl about 1.2 m/s.
float swimStrokePace(SwimStroke stroke) {
    switch (stroke) {
        case SwimStroke::Crawl: return 0.26f;
        case SwimStroke::Breast: return 0.19f;
        case SwimStroke::Back: return 0.20f;
        case SwimStroke::Butterfly: return 0.28f;
        case SwimStroke::GetIn:
        case SwimStroke::GetOut: return 0.2f;
        default: return 0.0f;
    }
}

PoolRules PoolRules::read(const DefDatabase& defs) {
    PoolRules r;
    const Def* d = defs.find("Rules", "PoolRules");
    if (d == nullptr) {
        return r;
    }
    r.shallowM = std::clamp(poolNum(*d, "shallowM", r.shallowM), 0.3f, 3.0f);
    r.deepM = std::clamp(poolNum(*d, "deepM", r.deepM), r.shallowM, 4.0f);
    r.evenM = std::clamp(poolNum(*d, "evenM", r.evenM), 0.3f, 4.0f);
    r.slopeFromM = std::max(3.0f, poolNum(*d, "slopeFromM", r.slopeFromM));
    r.slopeStart = std::clamp(poolNum(*d, "slopeStart", r.slopeStart), 0.0f, 0.9f);
    r.slopeEnd = std::clamp(poolNum(*d, "slopeEnd", r.slopeEnd), r.slopeStart + 0.05f, 1.0f);
    r.gapM = std::clamp(poolNum(*d, "gapM", r.gapM), 0.0f, 0.5f);
    r.drainLitresPerStep = std::max(0.1f, poolNum(*d, "drainLitresPerStep", r.drainLitresPerStep));
    r.carryLitres = std::max(1.0f, poolNum(*d, "carryLitres", r.carryLitres));
    r.carryRadius = std::clamp(poolNum(*d, "carryRadius", r.carryRadius), 5.0f, 200.0f);
    r.refillBelowM = std::max(0.02f, poolNum(*d, "refillBelowM", r.refillBelowM));
    r.swimLeastM = std::max(0.5f, poolNum(*d, "swimLeastM", r.swimLeastM));
    r.treadLeastM = std::max(r.swimLeastM, poolNum(*d, "treadLeastM", r.treadLeastM));
    r.shoreLeastM = std::max(r.swimLeastM, poolNum(*d, "shoreLeastM", r.shoreLeastM));
    r.shoreFlowMost = std::max(0.0f, poolNum(*d, "shoreFlowMost", r.shoreFlowMost));
    r.leastAirC = poolNum(*d, "leastAirC", r.leastAirC);
    r.hotAirC = poolNum(*d, "hotAirC", r.hotAirC);
    r.hotJoy = std::max(1.0f, poolNum(*d, "hotJoy", r.hotJoy));
    r.waterMostC = poolNum(*d, "waterMostC", r.waterMostC);
    r.cellsPerSwimmer = std::max(1.0f, poolNum(*d, "cellsPerSwimmer", r.cellsPerSwimmer));
    r.pathCost = std::clamp(poolNum(*d, "pathCost", r.pathCost), 0.0f, 25.0f);
    r.freshSeconds = std::max(0.0f, poolNum(*d, "freshSeconds", r.freshSeconds));
    r.freshMove = std::clamp(poolNum(*d, "freshMove", r.freshMove), 1.0f, 2.0f);
    r.leastSwimSteps = std::max(0, static_cast<int>(d->integer("leastSwimSteps", r.leastSwimSteps)));
    return r;
}

PoolSystem::~PoolSystem() = default;

PoolSystem::PoolSystem(Map& map, Things& things, const DefDatabase& defs)
    : map_(map), things_(things), defs_(defs), rules_(PoolRules::read(defs)), moves_(std::make_unique<PoolMoveBook>(PoolMoveBook::read(defs))), dug_(defs.size(), 0), above_(defs.size(), 0) {
    for (const DefId id : defs.idsOfKind("Things")) {
        dug_[id.value] = defs.get(id).flag("building.dugPool") ? 1 : 0;
        above_[id.value] = defs.get(id).flag("building.swimPool") ? 1 : 0;
    }
}

// ---- The pools themselves -------------------------------------------------------------------------------------------

void PoolSystem::refresh() {
    if (stamp_ != map_.buildingChanges()) {
        stamp_ = map_.buildingChanges();
        rebuild();
    }
}

void PoolSystem::rebuild() {
    entt::registry& reg = things_.registry();
    std::vector<std::pair<CellPos, Entity>> dug;
    std::vector<Entity> above;
    for (const auto [e, part, pos] : reg.view<const PoolPart, const Position>().each()) {
        if (const CellPos c = cellOf(pos); c.level == 0 && map_.inBounds(c) && map_.buildingAt(c) == e) {
            dug.emplace_back(c, e);
        }
    }
    if (std::find(above_.begin(), above_.end(), uint8_t{1}) != above_.end()) {
        for (const auto [e, thing, pos, footprint] : reg.view<const Thing, const Position, const Footprint>().each()) {
            if (thing.def.valid() && above_[thing.def.value] != 0 && pos.level == 0) {
                above.push_back(e);
            }
        }
    }
    if (dug.empty() && above.empty() && pools_.empty() && cells_.empty()) {
        return;
    }
    const auto byRow = [](CellPos a, CellPos b) { return a.y != b.y ? a.y < b.y : a.x < b.x; };
    std::sort(dug.begin(), dug.end(), [&](const auto& a, const auto& b) { return byRow(a.first, b.first); });
    std::sort(above.begin(), above.end());

    // Cells no longer dug: their water goes with the hole.
    for (const CellPos c : cells_) {
        const auto it = std::lower_bound(dug.begin(), dug.end(), c, [&](const auto& a, CellPos b) { return byRow(a.first, b); });
        if (it == dug.end() || !(it->first == c)) {
            if (flood_ != nullptr) {
                flood_->take(c);
            }
            map_.clearPool(c);
        }
    }
    cells_.clear();
    pools_.clear();
    at_.assign(static_cast<size_t>(map_.width()) * static_cast<size_t>(map_.height()), 0);
    costs_.assign(dug.empty() && above.empty() ? 0 : at_.size(), 0);
    ++changes_;

    const auto mark = [&](CellPos c, uint32_t pool) {
        at_[static_cast<size_t>(map_.index(c))] = pool;
        costs_[static_cast<size_t>(map_.index(c))] = static_cast<uint8_t>(std::lround(rules_.pathCost * 10.0f));
    };
    for (const auto& [c, e] : dug) {
        cells_.push_back(c);
        PoolPart& part = reg.get<PoolPart>(e);
        if (std::isnan(part.ground)) {
            // Dug this moment: the edge is where the ground round it stands now, whatever is dug beside it later.
            part.ground = 1.0e9f;
            for (int k = -1; k < 4; ++k) {
                const CellPos n = k < 0 ? c : CellPos{c.x + kPoolDx[k], c.y + kPoolDy[k], 0};
                if (map_.inBounds(n) && !map_.hasDeck(n)) {
                    const int x1 = std::min(n.x + 1, map_.width() - 1);
                    const int y1 = std::min(n.y + 1, map_.height() - 1);
                    part.ground = std::min(part.ground, std::max({map_.groundHeight(n), map_.groundHeight(CellPos{x1, n.y, 0}),
                                                                  map_.groundHeight(CellPos{n.x, y1, 0}), map_.groundHeight(CellPos{x1, y1, 0})}));
                }
            }
        }
    }
    // Cells that touch are one pool.
    const auto digAt = [&](CellPos c) -> Entity {
        const auto it = std::lower_bound(dug.begin(), dug.end(), c, [&](const auto& a, CellPos b) { return byRow(a.first, b); });
        return it != dug.end() && it->first == c ? it->second : kNoEntity;
    };
    for (const auto& [first, anchor] : dug) {
        if (at_[static_cast<size_t>(map_.index(first))] != 0) {
            continue;
        }
        Pool pool;
        pool.anchor = anchor;
        const uint32_t id = static_cast<uint32_t>(pools_.size() + 1);
        std::vector<CellPos> open{first};
        mark(first, id);
        for (size_t i = 0; i < open.size(); ++i) {
            for (int k = 0; k < 4; ++k) {
                const CellPos n{open[i].x + kPoolDx[k], open[i].y + kPoolDy[k], 0};
                if (map_.inBounds(n) && at_[static_cast<size_t>(map_.index(n))] == 0 && digAt(n) != kNoEntity) {
                    mark(n, id);
                    open.push_back(n);
                }
            }
        }
        std::sort(open.begin(), open.end(), byRow);
        pool.cells = std::move(open);
        // Joined pools, and cells added to one, take after its first cell.
        const PoolPart lead = reg.get<PoolPart>(anchor);
        pool.byHand = lead.byHand;
        pool.flip = lead.flip;
        pool.emptying = lead.emptying;
        pool.rim = lead.ground;
        for (const CellPos c : pool.cells) {
            PoolPart& part = reg.get<PoolPart>(digAt(c));
            part.byHand = lead.byHand;
            part.flip = lead.flip;
            part.emptying = lead.emptying;
            pool.rim = std::min(pool.rim, part.ground);
        }
        shape(pool);
        pools_.push_back(std::move(pool));
    }
    for (const Entity e : above) {
        Pool pool;
        pool.anchor = e;
        pool.above = true;
        const CellRect r = reg.get<Footprint>(e).rect();
        for (int y = r.minY; y < r.minY + r.sizeY; ++y) {
            for (int x = r.minX; x < r.minX + r.sizeX; ++x) {
                const CellPos c{x, y, 0};
                if (map_.inBounds(c)) {
                    pool.cells.push_back(c);
                    mark(c, static_cast<uint32_t>(pools_.size() + 1));
                }
            }
        }
        pool.byHand = false;
        shape(pool);
        pools_.push_back(std::move(pool));
    }
    for (Pool& pool : pools_) {
        fit(pool);
        if (!pool.above) {
            findSource(pool);
        }
    }
}

float PoolSystem::depthAlong(const Pool& pool, float metres) const {
    const float length = static_cast<float>(pool.alongX ? pool.box.sizeX : pool.box.sizeY);
    if (length < rules_.slopeFromM) {
        return rules_.evenM;
    }
    const float share = std::clamp((metres / length - rules_.slopeStart) / (rules_.slopeEnd - rules_.slopeStart), 0.0f, 1.0f);
    return rules_.shallowM + (rules_.deepM - rules_.shallowM) * share;
}

void PoolSystem::shape(Pool& pool) {
    int minX = pool.cells.front().x;
    int maxX = minX;
    int minY = pool.cells.front().y;
    int maxY = minY;
    for (const CellPos c : pool.cells) {
        minX = std::min(minX, c.x);
        maxX = std::max(maxX, c.x);
        minY = std::min(minY, c.y);
        maxY = std::max(maxY, c.y);
    }
    pool.box = CellRect{minX, minY, maxX - minX + 1, maxY - minY + 1, 0};
    pool.alongX = pool.box.sizeX >= pool.box.sizeY;
    if (pool.above) {
        const Def& def = defs_.get(things_.registry().get<Thing>(pool.anchor).def);
        pool.deepest = poolNum(def, "water.fillM", 1.0f);
        pool.rim = map_.heightAt(poolMid(minX), poolMid(minY), 0) + poolNum(def, "water.holdsM", pool.deepest);
        pool.full = pool.rim - (poolNum(def, "water.holdsM", pool.deepest) - pool.deepest);
        pool.fullM3 = static_cast<double>(pool.deepest) * static_cast<double>(pool.cells.size());
        return;
    }
    pool.full = pool.rim - rules_.gapM;
    bool reshaped = false;
    for (const CellPos c : pool.cells) {
        const int length = pool.alongX ? pool.box.sizeX : pool.box.sizeY;
        const int from = pool.alongX ? c.x - minX : c.y - minY;
        float a = depthAlong(pool, static_cast<float>(pool.flip ? length - from : from));
        float b = depthAlong(pool, static_cast<float>(pool.flip ? length - from - 1 : from + 1));
        Map::PoolFloor floor;
        floor.rim = pool.rim;
        floor.floor = pool.rim - 0.5f * (a + b);
        (pool.alongX ? floor.slopeX : floor.slopeY) = a - b;
        reshaped = reshaped || (map_.hasPool(c) && !(map_.poolFloor(c) == floor));
        map_.setPool(c, floor);
        pool.deepest = std::max({pool.deepest, a, b});
        pool.fullM3 += static_cast<double>(std::max(0.0f, pool.full - floor.floor));
    }
    // A bottom that moved under standing water: the water comes to rest over the new one.
    if (reshaped && flood_ != nullptr) {
        double metres = 0.0;
        for (const CellPos c : pool.cells) {
            metres += static_cast<double>(flood_->take(c, flood_->depth(c)));
        }
        lay(pool, metres);
    }
}

// The cells round it one gets in and out at, steps in the middle of the shallow end and a ladder in the middle of the deep one.
void PoolSystem::fit(Pool& pool) const {
    const uint32_t id = at_[static_cast<size_t>(map_.index(pool.cells.front()))];
    const auto inside = [&](CellPos c) { return map_.inBounds(c) && at_[static_cast<size_t>(map_.index(c))] == id; };
    struct Side {
        CellPos cell;
        int k = 0;
        float along = 0.0f;   // cells from the shallow end
        float aside = 0.0f;   // from the middle line
        bool end = false;     // faces along the pool: a head end
    };
    std::vector<Side> sides;
    const float midX = static_cast<float>(pool.box.minX) + 0.5f * static_cast<float>(pool.box.sizeX);
    const float midY = static_cast<float>(pool.box.minY) + 0.5f * static_cast<float>(pool.box.sizeY);
    for (const CellPos c : pool.cells) {
        for (int k = 0; k < 4; ++k) {
            const CellPos out{c.x + kPoolDx[k], c.y + kPoolDy[k], 0};
            if (inside(out) || !map_.inBounds(out) || !map_.walkable(out) || map_.passage(out) != Passage::Open || (!pool.above && map_.hasPool(out))) {
                continue;
            }
            pool.edge.push_back(out);
            Side s;
            s.cell = c;
            s.k = k;
            s.along = static_cast<float>(pool.alongX ? c.x - pool.box.minX : c.y - pool.box.minY);
            if (pool.flip) {
                s.along = static_cast<float>((pool.alongX ? pool.box.sizeX : pool.box.sizeY) - 1) - s.along;
            }
            s.aside = pool.alongX ? std::fabs(poolMid(c.y) - midY) : std::fabs(poolMid(c.x) - midX);
            s.end = (k < 2) == pool.alongX;
            sides.push_back(s);
        }
    }
    std::sort(pool.edge.begin(), pool.edge.end(), [](CellPos a, CellPos b) { return a.y != b.y ? a.y < b.y : a.x < b.x; });
    pool.edge.erase(std::unique(pool.edge.begin(), pool.edge.end()), pool.edge.end());
    if (pool.above || sides.empty()) {
        return;
    }
    const float length = static_cast<float>(pool.alongX ? pool.box.sizeX : pool.box.sizeY);
    const auto pick = [&](bool deep, const Side* not_) -> const Side* {
        const Side* best = nullptr;
        float bestCost = 0.0f;
        for (const Side& s : sides) {
            if (not_ != nullptr && s.cell == not_->cell) {
                continue;
            }
            const float cost = 4.0f * (deep ? length - 1.0f - s.along : s.along) + s.aside + (s.end ? 0.0f : 6.0f);
            if (best == nullptr || cost < bestCost - 1.0e-4f) {
                best = &s;
                bestCost = cost;
            }
        }
        return best;
    };
    const auto add = [&](PoolFitKind kind, const Side& s) { pool.fits.push_back(PoolFit{kind, s.cell, -kPoolDx[s.k], -kPoolDy[s.k]}); };
    const Side* steps = pick(false, nullptr);
    add(PoolFitKind::Steps, *steps);
    if (pool.cells.size() >= 6) {
        if (const Side* ladder = pick(true, steps)) {
            add(PoolFitKind::Ladder, *ladder);
        }
    }
}

// Where to scoop water up: the nearest cell one can stand at beside a river's or lake's water.
void PoolSystem::findSource(Pool& pool) const {
    const CellPos from = pool.cells[pool.cells.size() / 2];
    const int reach = static_cast<int>(rules_.carryRadius);
    float best = rules_.carryRadius * rules_.carryRadius;
    for (int y = std::max(0, from.y - reach); y <= std::min(map_.height() - 1, from.y + reach); ++y) {
        for (int x = std::max(0, from.x - reach); x <= std::min(map_.width() - 1, from.x + reach); ++x) {
            const float d = static_cast<float>((x - from.x) * (x - from.x) + (y - from.y) * (y - from.y));
            if (d >= best) {
                continue;
            }
            const CellPos c{x, y, 0};
            const Terrain t = map_.terrain(c);
            if (t != Terrain::Water && t != Terrain::ShallowWater) {
                continue;
            }
            for (int k = 0; k < 4; ++k) {
                const CellPos bank{x + kPoolDx[k], y + kPoolDy[k], 0};
                if (map_.inBounds(bank) && map_.walkable(bank) && map_.passage(bank) == Passage::Open && !map_.hasPool(bank) &&
                    map_.fixedWaterDepthAt(poolMid(bank.x), poolMid(bank.y)) < 0.3f) {
                    best = d;
                    pool.hasSource = true;
                    pool.source = bank;
                    break;
                }
            }
        }
    }
}

const Pool* PoolSystem::poolAt(CellPos c) const {
    if (at_.empty() || c.level != 0 || !map_.inBounds(c)) {
        return nullptr;
    }
    const uint32_t id = at_[static_cast<size_t>(map_.index(c))];
    return id != 0 && id <= pools_.size() ? &pools_[id - 1] : nullptr;
}

const Pool* PoolSystem::poolOf(Entity building) const {
    const entt::registry& reg = things_.registry();
    if (building == kNoEntity || !reg.valid(building) || !reg.all_of<Position, Footprint>(building)) {
        return nullptr;
    }
    const CellPos c = cellOf(reg.get<Position>(building));
    return map_.inBounds(c) && map_.buildingAt(c) == building ? poolAt(c) : nullptr;
}

double PoolSystem::waterM3(const Pool& pool) const {
    double sum = 0.0;
    if (flood_ != nullptr) {
        for (const CellPos c : pool.cells) {
            sum += static_cast<double>(flood_->depth(c));
        }
    }
    return sum;
}

float PoolSystem::level(const Pool& pool) const {
    // The middle of the surfaces of its wet cells: waves pass over a pool being filled.
    double sum = 0.0;
    int wet = 0;
    if (flood_ != nullptr) {
        for (const CellPos c : pool.cells) {
            if (const float s = flood_->surface(c); !std::isnan(s) && flood_->depth(c) > 0.02f) {
                sum += static_cast<double>(s);
                ++wet;
            }
        }
    }
    return wet > 0 ? static_cast<float>(sum / wet) : std::nanf("");
}

bool PoolSystem::isFull(const Pool& pool) const { return waterM3(pool) >= pool.fullM3 - 0.002 * static_cast<double>(pool.cells.size()); }

bool PoolSystem::takesWater(CellPos c) const {
    const Pool* pool = poolAt(c);
    return pool == nullptr || pool->above || (!pool->emptying && !isFull(*pool));
}

void PoolSystem::pourIn(const Pool& pool) {
    if (flood_ == nullptr) {
        return;
    }
    const double room = pool.fullM3 - waterM3(pool);
    const double metres = std::min(static_cast<double>(rules_.carryLitres) / 1000.0, std::max(0.0, room));  // over one square metre
    if (metres <= 0.0) {
        return;
    }
    lay(pool, metres);
}

void PoolSystem::lay(const Pool& pool, double metres) {
    if (metres <= 0.0) {
        return;
    }
    // Laid where it would come to rest: the lowest places first, all to one height. A heap in one cell would run over the edge.
    const auto stands = [&](CellPos c) { return static_cast<double>(pool.above ? 0.0f : map_.poolFloor(c).floor) + static_cast<double>(flood_->depth(c)); };
    double low = stands(pool.cells.front());
    for (const CellPos& c : pool.cells) {
        low = std::min(low, stands(c));
    }
    double high = low + metres;
    double bottom = low;
    for (int i = 0; i < 40; ++i) {
        const double mid = (bottom + high) * 0.5;
        double held = 0.0;
        for (const CellPos& c : pool.cells) {
            held += std::max(0.0, mid - stands(c));
        }
        (held < metres ? bottom : high) = mid;
    }
    for (const CellPos& c : pool.cells) {
        if (const double add = high - stands(c); add > 1.0e-6) {
            flood_->pour(c, static_cast<float>(add * 1000.0));
        }
    }
}

bool PoolSystem::wantsWater(const Pool& pool) const {
    return !pool.above && pool.byHand && !pool.emptying && pool.hasSource &&
           pool.fullM3 - waterM3(pool) > static_cast<double>(rules_.refillBelowM) * static_cast<double>(pool.cells.size());
}

int PoolSystem::places(const Pool& pool) const {
    return std::max(1, static_cast<int>(static_cast<float>(pool.cells.size()) / rules_.cellsPerSwimmer));
}

void PoolSystem::step() {
    refresh();
    if (flood_ == nullptr) {
        return;
    }
    for (const Pool& pool : pools_) {
        if (!pool.emptying) {
            continue;
        }
        // Out of the drain at the bottom of the deep end.
        const CellPos* deepest = &pool.cells.front();
        for (const CellPos& c : pool.cells) {
            if (map_.poolFloor(c).floor < map_.poolFloor(*deepest).floor) {
                deepest = &c;
            }
        }
        float left = rules_.drainLitresPerStep / 1000.0f;
        left -= flood_->take(*deepest, left);
        for (size_t i = 0; i < pool.cells.size() && left > 1.0e-5f; ++i) {
            left -= flood_->take(pool.cells[i], left);
        }
    }
}

// ---- Swimming -------------------------------------------------------------------------------------------------------

bool PoolSystem::swimmable(const Pool& pool) const {
    if (pool.emptying || flood_ == nullptr) {
        return false;
    }
    int deep = 0;
    for (const CellPos c : pool.cells) {
        deep += flood_->depth(c) >= rules_.swimLeastM ? 1 : 0;
    }
    return deep * 2 >= static_cast<int>(pool.cells.size());
}

bool PoolSystem::openAt(const Pool* pool, float x, float y, float least) const {
    const CellPos c{static_cast<int>(std::floor(x)), static_cast<int>(std::floor(y)), 0};
    if (!map_.inBounds(c) || map_.passage(c) == Passage::Blocked || map_.hasDeck(c) || map_.waterDepthAt(x, y, 0) < least) {
        return false;
    }
    if (pool != nullptr) {
        return poolAt(c) == pool;
    }
    if (poolAt(c) != nullptr) {
        return false;
    }
    float vx = 0.0f;
    float vy = 0.0f;
    map_.flowAt(c, vx, vy);
    return vx * vx + vy * vy <= rules_.shoreFlowMost * rules_.shoreFlowMost;
}

bool PoolSystem::lineOpen(const Pool* pool, float x0, float y0, float x1, float y1, float least) const {
    const float dx = x1 - x0;
    const float dy = y1 - y0;
    const float len = std::sqrt(dx * dx + dy * dy);
    const int parts = std::max(1, static_cast<int>(std::ceil(len / 0.4f)));
    // Shoulders wide: both sides of the line too.
    const float sideX = len > 1.0e-4f ? -dy / len * 0.35f : 0.0f;
    const float sideY = len > 1.0e-4f ? dx / len * 0.35f : 0.0f;
    for (int i = 0; i <= parts; ++i) {
        const float t = static_cast<float>(i) / static_cast<float>(parts);
        const float x = x0 + dx * t;
        const float y = y0 + dy * t;
        if (!openAt(pool, x + sideX, y + sideY, least) || !openAt(pool, x - sideX, y - sideY, least)) {
            return false;
        }
    }
    return true;
}

bool PoolSystem::shoreWay(CellPos bank, int& dx, int& dy) const {
    if (bank.level != 0 || !map_.walkable(bank) || map_.passage(bank) != Passage::Open || poolAt(bank) != nullptr || map_.hasDeck(bank) ||
        map_.fixedWaterDepthAt(poolMid(bank.x), poolMid(bank.y)) > 0.3f) {
        return false;
    }
    for (int k = 0; k < 4; ++k) {
        const CellPos first{bank.x + kPoolDx[k], bank.y + kPoolDy[k], 0};
        if (!map_.inBounds(first) || (map_.terrain(first) != Terrain::Water && map_.terrain(first) != Terrain::ShallowWater)) {
            continue;
        }
        // Water all the way out to where it is deep enough, and room to swim there.
        for (int out = 1; out <= 7; ++out) {
            const float x = poolMid(bank.x + kPoolDx[k] * out);
            const float y = poolMid(bank.y + kPoolDy[k] * out);
            if (!openAt(nullptr, x, y, 0.02f)) {
                break;
            }
            if (openAt(nullptr, x, y, rules_.shoreLeastM) &&
                lineOpen(nullptr, x, y, x + static_cast<float>(kPoolDx[k]) * 3.0f, y + static_cast<float>(kPoolDy[k]) * 3.0f, rules_.shoreLeastM)) {
                dx = kPoolDx[k] * out;
                dy = kPoolDy[k] * out;
                return true;
            }
        }
    }
    return false;
}

bool PoolSystem::planMove(Entity pawn, const Pool& pool, CellPos stand, bool in, Swim& swim) const {
    if (pool.above) {
        return false;  // no stones round it: over its rim as before
    }
    const float girth = girth_ ? girth_(pawn) : 0.0f;
    for (int go = 0; go < 2; ++go) {
        // The steps are waded, the ladder is climbed; anywhere else over the edge.
        for (int k = 0; k < 4; ++k) {
            const CellPos cell{stand.x + kPoolDx[k], stand.y + kPoolDy[k], 0};
            if (poolAt(cell) != &pool) {
                continue;
            }
            const auto fit = std::find_if(pool.fits.begin(), pool.fits.end(),
                                          [&](const PoolFit& f) { return f.cell == cell && f.intoX == kPoolDx[k] && f.intoY == kPoolDy[k]; });
            if (go == 0 && fit == pool.fits.end()) {
                continue;
            }
            if (fit != pool.fits.end() && fit->kind == PoolFitKind::Steps) {
                return false;
            }
            const bool ladder = fit != pool.fits.end() && poolmove::ladderFits(static_cast<double>(girth));
            const SwimStroke stroke = ladder ? (in ? SwimStroke::LadderIn : SwimStroke::LadderOut) : (in ? SwimStroke::SitIn : SwimStroke::PullOut);
            const PoolMove* move = moves_->of(stroke);
            if (move == nullptr) {
                return false;
            }
            const float edgeX = poolMid(stand.x) + 0.5f * static_cast<float>(kPoolDx[k]);
            const float edgeY = poolMid(stand.y) + 0.5f * static_cast<float>(kPoolDy[k]);
            // Room and water where it ends up, or starts from.
            const float water = in ? move->endOutM : move->startOutM;
            if (!openAt(&pool, edgeX - water * static_cast<float>(kPoolDx[k]), edgeY - water * static_cast<float>(kPoolDy[k]), 0.9f)) {
                continue;
            }
            swim.move = stroke;
            swim.edgeX = edgeX;
            swim.edgeY = edgeY;
            swim.outX = -kPoolDx[k];
            swim.outY = -kPoolDy[k];
            swim.began = -1;
            swim.toX = edgeX + move->startOutM * static_cast<float>(swim.outX);
            swim.toY = edgeY + move->startOutM * static_cast<float>(swim.outY);
            return true;
        }
    }
    return false;
}

bool PoolSystem::edgeTaken(Entity pawn, const Swim& swim) const {
    for (const auto [other, theirs] : things_.registry().view<const Swim>().each()) {
        if (other != pawn && theirs.move != SwimStroke::None && theirs.began >= 0 &&
            std::max(std::fabs(theirs.edgeX - swim.edgeX), std::fabs(theirs.edgeY - swim.edgeY)) < 0.9f) {
            return true;
        }
    }
    return false;
}

bool PoolSystem::playMove(Entity pawn, Swim& swim, int64_t step) {
    const PoolMove* move = moves_->of(swim.move);
    if (move == nullptr) {
        return false;
    }
    const auto stepsOf = [](float seconds) { return static_cast<int64_t>(std::lround(seconds * 30.0f)); };
    if (swim.began < 0) {
        if (edgeTaken(pawn, swim) && step < swim.until) {
            swim.stroke = move->into ? SwimStroke::None : SwimStroke::Tread;
            return true;
        }
        swim.began = step;
        swim.stroke = swim.move;
        swim.until = step + stepsOf(move->lasts());
        swim.toX = swim.edgeX + move->endOutM * static_cast<float>(swim.outX);
        swim.toY = swim.edgeY + move->endOutM * static_cast<float>(swim.outY);
    }
    // The clip says when the body goes over: it is taken along then, and is there when that is done.
    const int64_t from = swim.began + stepsOf(kPoolMoveLead + move->from);
    const int64_t to = std::max(from + 1, swim.began + stepsOf(kPoolMoveLead + move->to));
    const Position& pos = things_.registry().get<Position>(pawn);
    const float left = std::hypot(swim.toX - pos.x, swim.toY - pos.y);
    swim.pace = step < from ? 0.0f : left / static_cast<float>(std::max<int64_t>(1, to - step));
    return step < swim.until;
}

bool PoolSystem::begin(Entity pawn, const Pool* pool, int64_t step) {
    entt::registry& reg = things_.registry();
    const CellPos at = cellOf(reg.get<Position>(pawn));
    Swim swim;
    swim.until = step + kPoolChangeSteps;
    if (pool == nullptr) {
        int dx = 0;
        int dy = 0;
        if (!shoreWay(at, dx, dy)) {
            return false;
        }
        swim.toX = poolMid(at.x + dx);
        swim.toY = poolMid(at.y + dy);
    } else {
        // Straight in from the edge, a body's length where there is room.
        bool found = false;
        for (int k = 0; k < 4 && !found; ++k) {
            const CellPos in{at.x + kPoolDx[k], at.y + kPoolDy[k], 0};
            if (poolAt(in) != pool || !openAt(pool, poolMid(in.x), poolMid(in.y), 0.5f)) {
                continue;
            }
            found = true;
            const CellPos further{in.x + kPoolDx[k], in.y + kPoolDy[k], 0};
            const CellPos to = poolAt(further) == pool ? further : in;
            swim.toX = poolMid(to.x);
            swim.toY = poolMid(to.y);
        }
        if (!found) {
            return false;
        }
        planMove(pawn, *pool, at, true, swim);
    }
    swim.homeX = swim.toX;
    swim.homeY = swim.toY;
    reg.emplace_or_replace<Swim>(pawn, swim);
    return true;
}

float PoolSystem::roomBeside(Entity pawn, float x0, float y0, float x1, float y1) const {
    const entt::registry& reg = things_.registry();
    float room = 1.0e9f;
    for (const auto [other, swim, pos] : reg.view<const Swim, const Position>().each()) {
        if (other == pawn || swim.phase == SwimPhase::Change) {
            continue;
        }
        const bool moves = swimStrokePace(swim.stroke) > 0.0f;
        room = std::min(room, poolLineLine(x0, y0, x1, y1, pos.x, pos.y, moves ? swim.toX : pos.x, moves ? swim.toY : pos.y));
    }
    return room;
}

void PoolSystem::nextLeg(Entity pawn, Swim& swim, const Pool* pool, int64_t step) {
    const entt::registry& reg = things_.registry();
    const Position& pos = reg.get<Position>(pawn);
    const bool moved = swimStrokePace(swim.stroke) > 0.0f && swim.stroke != SwimStroke::GetIn;
    const float mood = poolRoll(pawn, step, 1);
    // After some lengths a rest: treading water, or floating on its back; after a rest, lengths again.
    if (!moved || mood < 0.72f) {
        float bestX = 0.0f;
        float bestY = 0.0f;
        float bestScore = 0.0f;
        const auto consider = [&](float tx, float ty, uint64_t salt) {
            const float dx = tx - pos.x;
            const float dy = ty - pos.y;
            const float len = std::sqrt(dx * dx + dy * dy);
            if (len < 2.0f) {
                return;
            }
            // Its arms reach ahead of it: it turns before the wall.
            float ex = tx;
            float ey = ty;
            if (!openAt(pool, tx + dx / len * kPoolReachM, ty + dy / len * kPoolReachM, 0.1f)) {
                ex -= dx / len * 0.6f;
                ey -= dy / len * 0.6f;
            }
            const float way = std::sqrt((ex - pos.x) * (ex - pos.x) + (ey - pos.y) * (ey - pos.y));
            const float score = std::min(way, 25.0f) * (0.8f + 0.2f * poolRoll(pawn, step, salt));
            if (way < 2.0f || score <= bestScore || !lineOpen(pool, pos.x, pos.y, ex, ey, rules_.swimLeastM) ||
                roomBeside(pawn, pos.x, pos.y, ex, ey) < kPoolApartM) {
                return;
            }
            bestScore = score;
            bestX = ex;
            bestY = ey;
        };
        if (pool != nullptr) {
            const size_t every = std::max<size_t>(1, pool->cells.size() / 120);
            for (size_t i = 0; i < pool->cells.size(); i += every) {
                consider(poolMid(pool->cells[i].x), poolMid(pool->cells[i].y), 100 + i);
            }
        } else {
            for (uint64_t i = 0; i < 40; ++i) {
                const float tx = swim.homeX + (poolRoll(pawn, step, 200 + i) * 2.0f - 1.0f) * kPoolShoreM;
                const float ty = swim.homeY + (poolRoll(pawn, step, 300 + i) * 2.0f - 1.0f) * kPoolShoreM;
                consider(tx, ty, 100 + i);
            }
        }
        if (bestScore > 0.0f) {
            // Mostly the same stroke length after length; a new one after a rest.
            if (!moved || poolRoll(pawn, step, 2) < 0.2f) {
                const float which = poolRoll(pawn, step, 3);
                swim.stroke = which < 0.40f ? SwimStroke::Breast : which < 0.72f ? SwimStroke::Crawl : which < 0.93f ? SwimStroke::Back : SwimStroke::Butterfly;
            }
            swim.toX = bestX;
            swim.toY = bestY;
            swim.until = step + kPoolLegMostSteps;
            return;
        }
    }
    // Resting: on its back where there is room to lie, else upright, on its feet where it can stand.
    swim.toX = pos.x;
    swim.toY = pos.y;
    swim.until = step + 240 + static_cast<int64_t>(poolRoll(pawn, step, 4) * 420.0f);
    const Posture* posture = reg.try_get<Posture>(pawn);
    const float fx = posture != nullptr ? posture->facingX : 1.0f;
    const float fy = posture != nullptr ? posture->facingY : 0.0f;
    const float fl = std::sqrt(fx * fx + fy * fy);
    const bool roomToLie = fl > 1.0e-4f && lineOpen(pool, pos.x - fx / fl * 1.1f, pos.y - fy / fl * 1.1f, pos.x + fx / fl * 1.1f, pos.y + fy / fl * 1.1f, 0.6f) &&
                           roomBeside(pawn, pos.x, pos.y, pos.x, pos.y) >= kPoolApartM + 0.5f;
    if (roomToLie && poolRoll(pawn, step, 5) < 0.45f) {
        swim.stroke = SwimStroke::Float;
    } else {
        swim.stroke = map_.waterDepthAt(pos.x, pos.y, 0) >= rules_.treadLeastM ? SwimStroke::Tread : SwimStroke::Stand;
    }
}

bool PoolSystem::swim(Entity pawn, const Pool* pool, int64_t step, bool done) {
    entt::registry& reg = things_.registry();
    Swim& swim = reg.get<Swim>(pawn);
    const Position& pos = reg.get<Position>(pawn);
    const float dx = swim.toX - pos.x;
    const float dy = swim.toY - pos.y;
    const bool there = dx * dx + dy * dy <= kPoolThere * kPoolThere;
    if (swim.phase == SwimPhase::Change) {
        if (done) {
            return false;
        }
        if (step >= swim.until) {
            swim.phase = SwimPhase::GetIn;
            swim.stroke = SwimStroke::GetIn;
            swim.until = step + kPoolLegMostSteps;
        }
        return true;
    }
    ++swim.swum;
    if (swim.phase == SwimPhase::GetOut) {
        if (swim.move != SwimStroke::None && (swim.began >= 0 || there)) {
            return playMove(pawn, swim, step);
        }
        return !there && step < swim.until;
    }
    if (swim.move != SwimStroke::None && swim.phase == SwimPhase::GetIn && swim.began >= 0) {
        done = false;  // on the way in over the edge: it goes through with it first
    }
    if (done) {
        // To the nearest edge it can reach straight; round a corner it gets out on foot.
        const CellPos here = cellOf(pos);
        float best = 1.0e9f;
        float far = 0.0f;
        CellPos out;
        const auto consider = [&](CellPos c) {
            const float ex = poolMid(c.x) - pos.x;
            const float ey = poolMid(c.y) - pos.y;
            const float d = std::sqrt(ex * ex + ey * ey);
            // The steps and the ladder are worth a little way.
            const bool fitted = pool != nullptr && std::any_of(pool->fits.begin(), pool->fits.end(), [&](const PoolFit& f) {
                return f.cell.x - f.intoX == c.x && f.cell.y - f.intoY == c.y;
            });
            const float cost = fitted ? d * 0.5f : d;
            if (cost < best && d > 1.0e-3f && map_.walkable(c) && lineOpen(pool, pos.x, pos.y, poolMid(c.x) - ex / d * 1.1f, poolMid(c.y) - ey / d * 1.1f, 0.02f)) {
                best = cost;
                far = d;
                out = c;
            }
        };
        if (pool != nullptr) {
            for (const CellPos c : pool->edge) {
                consider(c);
            }
        } else {
            for (int y = here.y - 14; y <= here.y + 14; ++y) {
                for (int x = here.x - 14; x <= here.x + 14; ++x) {
                    if (const CellPos c{x, y, 0}; map_.inBounds(c) && map_.walkable(c) && map_.fixedWaterDepthAt(poolMid(x), poolMid(y)) < 0.3f) {
                        consider(c);
                    }
                }
            }
        }
        if (best >= 1.0e9f) {
            return false;
        }
        swim.phase = SwimPhase::GetOut;
        swim.stroke = far > 3.0f ? SwimStroke::Breast : SwimStroke::GetOut;
        swim.toX = poolMid(out.x);
        swim.toY = poolMid(out.y);
        swim.move = SwimStroke::None;
        if (pool != nullptr) {
            planMove(pawn, *pool, out, false, swim);  // it swims up to the edge first
        }
        swim.until = step + kPoolLegMostSteps;
        return true;
    }
    if (swim.phase == SwimPhase::GetIn) {
        if (swim.move != SwimStroke::None && (swim.began >= 0 || there) && playMove(pawn, swim, step)) {
            return true;
        }
        if (there || step >= swim.until) {
            swim.phase = SwimPhase::Water;
            swim.move = SwimStroke::None;
            swim.began = -1;
            swim.pace = 0.0f;
            nextLeg(pawn, swim, pool, step);
        }
        return true;
    }
    if (step >= swim.until || (swimStrokePace(swim.stroke) > 0.0f && there)) {
        nextLeg(pawn, swim, pool, step);
    }
    return true;
}

// ---- The panel ------------------------------------------------------------------------------------------------------

std::vector<std::string> PoolSystem::lines(Entity building) const {
    std::vector<std::string> out;
    const Pool* pool = poolOf(building);
    if (pool == nullptr) {
        return out;
    }
    const double have = waterM3(*pool);
    out.push_back(poolText("Water: %.0f of %.0f cubic metres", have, pool->fullM3) + poolText(" (%.0f%%).", pool->fullM3 > 0.0 ? 100.0 * std::min(1.0, have / pool->fullM3) : 0.0));
    out.push_back(poolText("From %.1f to %.1f metres deep.", static_cast<double>(pool->deepest > rules_.evenM + 0.01f ? rules_.shallowM : pool->deepest),
                           static_cast<double>(pool->deepest)));
    int swimmers = 0;
    for (const auto [e, swim, pos] : things_.registry().view<const Swim, const Position>().each()) {
        swimmers += poolAt(cellOf(pos)) == pool ? 1 : 0;
    }
    out.push_back(poolText("Swimming now: %.0f (room for %.0f).", static_cast<double>(swimmers), static_cast<double>(places(*pool))));
    if (pool->emptying) {
        out.push_back(have > 0.01 ? "It is being emptied." : "It is empty and stays so.");
    } else if (!swimmable(*pool)) {
        out.push_back("Not enough water to swim in yet.");
        if (!pool->hasSource) {
            out.push_back("No river or lake is near enough to carry water from: aim an open pipe valve at it.");
        } else if (pool->byHand) {
            out.push_back("Haulers carry water to it. A water pump and an open pipe valve aimed at it are much faster.");
        }
    }
    if (pool->edge.empty()) {
        out.push_back("Nobody can get in: leave a free cell beside it.");
    }
    return out;
}

std::vector<FacilityAction> PoolSystem::actions(Entity building) const {
    std::vector<FacilityAction> out;
    if (const Pool* pool = poolOf(building); pool != nullptr && !pool->above) {
        out.push_back(FacilityAction{"hand", "Carry water to it", false, pool->byHand, pool->hasSource ? "" : "no river or lake is near enough"});
        out.push_back(FacilityAction{"empty", pool->emptying ? "Stop emptying it" : "Empty it", false, pool->emptying, std::string()});
        out.push_back(FacilityAction{"flip", "Swap the deep and shallow ends", false, false,
                                     static_cast<float>(std::max(pool->box.sizeX, pool->box.sizeY)) < rules_.slopeFromM ? "it is too short to have a deep end" : ""});
    }
    return out;
}

bool PoolSystem::command(Entity building, const std::string& action, std::string& error) {
    refresh();
    const Pool* pool = poolOf(building);
    if (pool == nullptr || pool->above) {
        error = "that is no dug pool";
        return false;
    }
    entt::registry& reg = things_.registry();
    PoolPart want = reg.get<PoolPart>(pool->anchor);
    if (action == "hand") {
        want.byHand = !want.byHand;
    } else if (action == "empty") {
        want.emptying = !want.emptying;
    } else if (action == "flip") {
        want.flip = !want.flip;
    } else {
        error = "a pool can't do that";
        return false;
    }
    for (const CellPos c : pool->cells) {
        PoolPart& part = reg.get<PoolPart>(map_.buildingAt(c));
        part.byHand = want.byHand;
        part.flip = want.flip;
        part.emptying = want.emptying;
    }
    rebuild();
    return true;
}

void PoolSystem::hashThing(Entity e, StateHasher& h) const {
    const entt::registry& reg = things_.registry();
    if (const PoolPart* part = reg.try_get<PoolPart>(e)) {
        h.add(uint64_t{0x706F6F6C});
        h.add(std::isnan(part->ground) ? -1.0f : part->ground);
        h.add(part->byHand);
        h.add(part->flip);
        h.add(part->emptying);
    }
    if (const Swim* swim = reg.try_get<Swim>(e)) {
        h.add(static_cast<int>(swim->phase));
        h.add(static_cast<int>(swim->stroke));
        h.add(swim->toX);
        h.add(swim->toY);
        h.add(swim->homeX);
        h.add(swim->homeY);
        h.add(swim->until);
        h.add(swim->swum);
        h.add(static_cast<int>(swim->move));
        h.add(swim->edgeX);
        h.add(swim->edgeY);
        h.add(swim->outX);
        h.add(swim->outY);
        h.add(swim->began);
        h.add(swim->pace);
    }
    if (const SwimFresh* fresh = reg.try_get<SwimFresh>(e)) {
        h.add(fresh->until);
    }
}

}  // namespace colony
