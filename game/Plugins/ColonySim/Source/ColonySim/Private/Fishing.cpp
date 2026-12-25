// Fish stocks, fishing grounds, traps and the player's own line (docs/design/fishing.md).
#include "ColonySim/Fishing.h"

#include "ColonySim/Clock.h"
#include "ColonySim/Construction.h"
#include "ColonySim/Hash.h"
#include "ColonySim/Map.h"
#include "ColonySim/Random.h"
#include "ColonySim/Recreation.h"
#include "ColonySim/Things.h"

#include <entt/entity/registry.hpp>

#include <algorithm>
#include <cmath>

namespace colony {

namespace {

// Names are prefixed because Unreal's unity builds merge .cpp files together.

constexpr float kFishWetM = 0.25f;     // shallower water holds no fish
constexpr int kFishMaxZone = 200;      // cells a side
constexpr int kFishMaxZones = 200;
constexpr int kFishBiteMinSteps = 120;  // the player's float: 4 to 20 seconds until a bite in good water
constexpr int kFishBiteMaxSteps = 600;
constexpr int kFishStrikeSteps = 36;    // how long the bite can be answered, plus a little for skill
constexpr int kFishCastReach = 12;      // metres

double fishUnit(uint64_t h) { return static_cast<double>(h >> 11) / static_cast<double>(1ULL << 53); }

int fishSeason(int64_t second) { return static_cast<int>((second / kSecondsPerDay) % kDaysPerYear / kDaysPerSeason); }

// Fish feed at dawn and dusk and sulk at noon; the day's mean is 1.
double fishHour(int64_t second) {
    static constexpr double kByHour[24] = {0.85, 0.85, 0.85, 0.90, 1.05, 1.30, 1.40, 1.25, 1.05, 0.95, 0.85, 0.80,
                                           0.75, 0.80, 0.85, 0.95, 1.10, 1.30, 1.40, 1.25, 1.00, 0.90, 0.85, 0.80};
    return kByHour[static_cast<size_t>((second % kSecondsPerDay) / kSecondsPerHour)];
}

bool fishDark(int64_t second) {
    const int hour = static_cast<int>((second % kSecondsPerDay) / kSecondsPerHour);
    return hour < 6 || hour >= 19;
}

int fishSeasonNamed(const std::string& name) {
    return name == "spring" ? 0 : name == "summer" ? 1 : name == "autumn" ? 2 : name == "winter" ? 3 : -1;
}

}  // namespace

const char* waterKindName(WaterKind kind) {
    switch (kind) {
        case WaterKind::Pond: return "pond";
        case WaterKind::Lake: return "lake";
        case WaterKind::River: return "river";
        case WaterKind::Sea: return "sea";
    }
    return "";
}

double WaterBody::total() const {
    double sum = 0.0;
    for (const double n : stock) {
        sum += n;
    }
    return sum;
}

int TrapCatch::held() const {
    int n = 0;
    for (const auto& [item, count] : fish) {
        n += count;
    }
    return n;
}

FishingSystem::FishingSystem(const Map& map, Things& things, const DefDatabase& defs, uint64_t seed)
    : map_(map), things_(things), defs_(defs), seed_(splitMix64(seed ^ 0x66697368ULL)) {
    if (const Def* r = defs.find("Rules", "FishingRules")) {
        const auto num = [&](const char* key, double& out) { out = r->number(key, out); };
        num("perSquareMetre", numbers_.perSquareMetre);
        num("mostFish", numbers_.mostFish);
        numbers_.smallestBody = static_cast<int>(r->integer("smallestBody", numbers_.smallestBody));
        num("fullAt", numbers_.fullAt);
        num("batchMin", numbers_.batchMin);
        num("batchMax", numbers_.batchMax);
        num("batchSeconds", numbers_.batchSeconds);
        num("regrowth", numbers_.regrowth);
        num("spawnFactor", numbers_.spawnFactor);
        num("collapseBelow", numbers_.collapseBelow);
        num("immigration", numbers_.immigration);
        num("leave", numbers_.leave);
        num("shoalFactor", numbers_.shoalFactor);
        num("shoalRadius", numbers_.shoalRadius);
        numbers_.shoalHours = std::clamp(static_cast<int>(r->integer("shoalHours", numbers_.shoalHours)), 1, 24);
        num("shoalEvery", numbers_.shoalEvery);
        num("keep", numbers_.keep);
        num("trapKeep", numbers_.trapKeep);
        num("byCatch", numbers_.byCatch);
        num("badChance", numbers_.badChance);
        num("rareChance", numbers_.rareChance);
        num("pauseDays", numbers_.pauseDays);
        num("skillYieldLow", numbers_.skillYieldLow);
        num("speedBase", numbers_.speedBase);
        num("speedPerLevel", numbers_.speedPerLevel);
        num("xpPerSecond", numbers_.xpPerSecond);
        numbers_.fullAt = std::max(1.0, numbers_.fullAt);
        numbers_.batchSeconds = std::max(1.0, numbers_.batchSeconds);
        numbers_.shoalEvery = std::max(100.0, numbers_.shoalEvery);
        numbers_.collapseBelow = std::max(0.001, numbers_.collapseBelow);
        for (size_t i = 0; i < r->count("rare"); ++i) {
            const std::string at = "rare." + std::to_string(i) + ".";
            const DefId item = defs.idOf("Things", r->text((at + "item").c_str()));
            const int low = std::max(1, static_cast<int>(r->integer((at + "min").c_str(), 1)));
            const int high = std::max(low, static_cast<int>(r->integer((at + "max").c_str(), low)));
            if (item.valid()) {
                rare_.push_back({item, {low, high}});
            }
        }
    }
    for (const DefId id : defs.idsOfKind("Things")) {
        const Def& d = defs.get(id);
        if (d.has("fish.water")) {
            FishSpecies s;
            s.item = id;
            s.name = d.defName();
            for (size_t i = 0; i < d.count("fish.water"); ++i) {
                const std::string water = d.textAt("fish.water", i);
                s.fresh = s.fresh || water == "fresh";
                s.salt = s.salt || water == "salt";
            }
            s.share = std::max(0.0f, static_cast<float>(d.number("fish.share", s.share)));
            s.depthMin = static_cast<float>(d.numberAt("fish.depth", 0, s.depthMin));
            s.depthMax = static_cast<float>(d.numberAt("fish.depth", 1, s.depthMax));
            for (size_t i = 0; i < 4; ++i) {
                s.seasons[i] = std::max(0.0f, static_cast<float>(d.numberAt("fish.seasons", i, 1.0)));
            }
            s.spawns = fishSeasonNamed(d.text("fish.spawns"));
            s.meanMin = static_cast<float>(d.numberAt("fish.climate", 0, s.meanMin));
            s.meanMax = static_cast<float>(d.numberAt("fish.climate", 1, s.meanMax));
            s.night = std::max(0.0f, static_cast<float>(d.number("fish.night", s.night)));
            if (d.count("fish.gear") > 0) {
                s.gear = 0;
                for (size_t i = 0; i < d.count("fish.gear"); ++i) {
                    const std::string gear = d.textAt("fish.gear", i);
                    s.gear |= static_cast<uint8_t>(gear == "line" ? FishGear::Line : gear == "trap" ? FishGear::Trap : FishGear::Net);
                }
            }
            s.bites = std::max(0.0f, static_cast<float>(d.number("fish.bites", 0.0)));
            s.hurts = d.text("fish.hurts", "Bite");
            species_.push_back(std::move(s));
        }
        if (d.has("fishTrap")) {
            if (traps_.size() <= id.value) {
                traps_.resize(id.value + 1);
            }
            TrapSpec& t = traps_[id.value];
            t.valid = true;
            t.gear = d.text("fishTrap.gear") == "net" ? FishGear::Net : FishGear::Trap;
            t.perDay = std::max(0.0, d.number("fishTrap.perDay", t.perDay));
            t.holds = std::max(1, static_cast<int>(d.integer("fishTrap.holds", t.holds)));
            t.emptyAt = std::clamp(static_cast<int>(d.integer("fishTrap.emptyAt", t.holds / 2)), 1, t.holds);
        }
    }
    std::sort(species_.begin(), species_.end(), [](const FishSpecies& a, const FishSpecies& b) { return a.name < b.name; });
}

double FishingSystem::unit() { return fishUnit(splitMix64(seed_ ^ splitMix64(++draws_))); }

float FishingSystem::depthAt(CellPos c) const {
    return map_.fixedWaterDepthAt(static_cast<float>(c.x) + 0.5f, static_cast<float>(c.y) + 0.5f);
}

// ---- The waters ---------------------------------------------------------------------------------

void FishingSystem::label(std::vector<WaterBody>& bodies, std::vector<int16_t>& labels) const {
    const int w = map_.width();
    const int h = map_.height();
    const size_t cells = static_cast<size_t>(w) * static_cast<size_t>(h);
    // What each cell is: 0 dry, 1 still fresh water, 2 running, 3 the sea.
    std::vector<uint8_t> what(cells, 0);
    const MapCoast& coast = map_.coast();
    for (int y = 0; y < h; ++y) {
        for (int x = 0; x < w; ++x) {
            const CellPos c{x, y, 0};
            const Terrain t = map_.terrain(c);
            if ((t != Terrain::Water && t != Terrain::ShallowWater) || depthAt(c) < kFishWetM) {
                continue;
            }
            float vx = 0.0f;
            float vy = 0.0f;
            map_.flowAt(c, vx, vy);
            const bool sea = coast.on && coast.at(static_cast<float>(x) + 0.5f, static_cast<float>(y) + 0.5f).s > 0.0f;
            what[static_cast<size_t>(y * w + x)] = sea ? 3 : (vx * vx + vy * vy > 1.0e-4f ? 2 : 1);
        }
    }
    labels.assign(cells, -1);
    std::vector<int> open;
    for (size_t start = 0; start < cells; ++start) {
        if (what[start] == 0 || labels[start] != -1 || bodies.size() >= 30000) {
            continue;
        }
        const uint8_t kind = what[start];
        const int16_t id = static_cast<int16_t>(bodies.size());
        WaterBody b;
        b.anchor = CellPos{static_cast<int>(start) % w, static_cast<int>(start) / w, 0};
        double depth = 0.0;
        open.assign(1, static_cast<int>(start));
        labels[start] = id;
        std::vector<int> mine;
        while (!open.empty()) {
            const int i = open.back();
            open.pop_back();
            mine.push_back(i);
            const int x = i % w;
            const int y = i / w;
            const float d = depthAt(CellPos{x, y, 0});
            depth += static_cast<double>(d);
            b.maxDepth = std::max(b.maxDepth, d);
            b.open = b.open || x == 0 || y == 0 || x == w - 1 || y == h - 1;
            const int next[4] = {x > 0 ? i - 1 : -1, x < w - 1 ? i + 1 : -1, y > 0 ? i - w : -1, y < h - 1 ? i + w : -1};
            for (const int n : next) {
                if (n >= 0 && what[static_cast<size_t>(n)] == kind && labels[static_cast<size_t>(n)] == -1) {
                    labels[static_cast<size_t>(n)] = id;
                    open.push_back(n);
                }
            }
        }
        b.cells = static_cast<int>(mine.size());
        if (b.cells < numbers_.smallestBody) {
            for (const int i : mine) {
                labels[static_cast<size_t>(i)] = -2;  // looked at, no fish
            }
            continue;
        }
        b.meanDepth = static_cast<float>(depth / static_cast<double>(b.cells));
        b.kind = kind == 3 ? WaterKind::Sea : kind == 2 ? WaterKind::River : b.cells < 400 ? WaterKind::Pond : WaterKind::Lake;
        bodies.push_back(std::move(b));
    }
    for (int16_t& l : labels) {
        l = std::max<int16_t>(l, -1);
    }
}

// How many it can hold and of which kinds.
void FishingSystem::stockUp(WaterBody& body) const {
    const double deep = std::clamp(static_cast<double>(body.meanDepth) / 1.5, 0.5, 1.5);
    body.most = std::clamp(numbers_.perSquareMetre * static_cast<double>(body.cells) * deep, 10.0, std::max(10.0, numbers_.mostFish));
    const float mean = tempMean_ ? tempMean_() : 20.0f;
    body.room.assign(species_.size(), 0.0);
    double sum = 0.0;
    for (size_t i = 0; i < species_.size(); ++i) {
        const FishSpecies& s = species_[i];
        if ((body.kind == WaterKind::Sea ? s.salt : s.fresh) && body.maxDepth >= s.depthMin && mean >= s.meanMin && mean <= s.meanMax) {
            body.room[i] = static_cast<double>(s.share);
            sum += body.room[i];
        }
    }
    for (double& r : body.room) {
        r = sum > 0.0 ? r / sum * body.most : 0.0;
    }
    if (sum <= 0.0) {
        body.most = 0.0;  // too cold, too hot, or nothing lives here
    }
}

void FishingSystem::fill() {
    if (filled_ || species_.empty()) {
        return;
    }
    filled_ = true;
    bodies_.clear();
    label(bodies_, labels_);
    for (WaterBody& b : bodies_) {
        stockUp(b);
        b.stock = b.room;  // nobody has fished here before
    }
}

void FishingSystem::survey() {
    if (!filled_) {
        return;
    }
    std::vector<WaterBody> bodies;
    std::vector<int16_t> labels;
    label(bodies, labels);
    if (labels == labels_) {
        return;
    }
    // Every old water's fish go to the new ones by how many of its cells each took over.
    std::map<std::pair<int, int>, int> shared;
    for (size_t i = 0; i < labels.size(); ++i) {
        if (labels[i] >= 0 && labels_[i] >= 0) {
            ++shared[{labels[i], labels_[i]}];
        }
    }
    for (WaterBody& b : bodies) {
        stockUp(b);
        b.stock.assign(species_.size(), 0.0);
    }
    for (const auto& [pair, cells] : shared) {
        const WaterBody& old = bodies_[static_cast<size_t>(pair.second)];
        WaterBody& now = bodies[static_cast<size_t>(pair.first)];
        for (size_t k = 0; k < species_.size(); ++k) {
            now.stock[k] = std::min(now.room[k], now.stock[k] + old.stock[k] * static_cast<double>(cells) / static_cast<double>(old.cells));
        }
    }
    bodies_ = std::move(bodies);
    labels_ = std::move(labels);
    spots_.clear();
}

int FishingSystem::bodyAt(CellPos cell) const {
    if (cell.level != 0 || !map_.inBounds(cell) || labels_.empty()) {
        return -1;
    }
    return labels_[static_cast<size_t>(cell.y * map_.width() + cell.x)];
}

float FishingSystem::densityAt(CellPos cell) const {
    const int b = bodyAt(cell);
    return b < 0 || bodies_[static_cast<size_t>(b)].most <= 0.0
               ? 0.0f
               : static_cast<float>(std::clamp(bodies_[static_cast<size_t>(b)].total() / bodies_[static_cast<size_t>(b)].most, 0.0, 1.0));
}

int FishingSystem::take(CellPos cell, int wanted) {
    const int at = bodyAt(cell);
    if (at < 0) {
        return 0;
    }
    WaterBody& b = bodies_[static_cast<size_t>(at)];
    int got = 0;
    for (; got < wanted; ++got) {
        const double total = b.total();
        if (total < 1.0) {
            break;
        }
        double pick = unit() * total;
        for (double& n : b.stock) {
            if (pick < n || &n == &b.stock.back()) {
                n = std::max(0.0, n - 1.0);
                break;
            }
            pick -= n;
        }
    }
    return got;
}

double FishingSystem::bite(const WaterBody& body, size_t kind, float depth, int64_t second, FishGear gear) const {
    const FishSpecies& s = species_[kind];
    if (body.stock[kind] < 1.0 || (s.gear & static_cast<uint8_t>(gear)) == 0 || depth < s.depthMin || depth > s.depthMax) {
        return 0.0;
    }
    return body.stock[kind] * static_cast<double>(s.seasons[static_cast<size_t>(fishSeason(second))]) *
           static_cast<double>(fishDark(second) ? s.night : 1.0f);
}

double FishingSystem::batchFish(const WaterBody& body) const {
    const double t = std::clamp(body.total() / numbers_.fullAt, 0.0, 1.0);
    return numbers_.batchMin + (numbers_.batchMax - numbers_.batchMin) * t;
}

std::vector<FishShoal> FishingSystem::shoals(int64_t second) const {
    std::vector<FishShoal> out;
    const int64_t slot = second / (kSecondsPerHour * numbers_.shoalHours);
    const int w = map_.width();
    for (size_t b = 0; b < bodies_.size(); ++b) {
        const WaterBody& body = bodies_[b];
        if (body.cells < 1500 || body.most <= 0.0) {
            continue;
        }
        const int count = std::clamp(static_cast<int>(static_cast<double>(body.cells) / numbers_.shoalEvery), 1, 10);
        for (int i = 0; i < count; ++i) {
            uint64_t h = splitMix64(seed_ ^ splitMix64(static_cast<uint64_t>(slot) * 131ULL + static_cast<uint64_t>(i)) ^
                                    (static_cast<uint64_t>(body.anchor.y * w + body.anchor.x) << 20));
            // A poor water shows no shoals: each comes by only if there are fish enough.
            if (fishUnit(splitMix64(h ^ 7ULL)) > 1.4 * body.total() / body.most) {
                continue;
            }
            for (int tries = 0; tries < 64; ++tries) {
                h = splitMix64(h);
                const CellPos c{static_cast<int>((h >> 8) % static_cast<uint64_t>(w)), static_cast<int>((h >> 36) % static_cast<uint64_t>(map_.height())), 0};
                if (bodyAt(c) == static_cast<int>(b) && depthAt(c) > 0.6f) {
                    out.push_back(FishShoal{static_cast<int>(b), static_cast<float>(c.x) + 0.5f, static_cast<float>(c.y) + 0.5f,
                                            static_cast<float>(numbers_.shoalRadius)});
                    break;
                }
            }
        }
    }
    return out;
}

double FishingSystem::shoalFactor(float x, float y, int64_t second) const {
    for (const FishShoal& s : shoals(second)) {
        if ((s.x - x) * (s.x - x) + (s.y - y) * (s.y - y) <= s.radius * s.radius) {
            return numbers_.shoalFactor;
        }
    }
    return 1.0;
}

double FishingSystem::yieldFor(int level, double manipulation) const {
    const double skill = level < 5 ? numbers_.skillYieldLow + 0.10 * level : 0.75 + 0.05 * (std::min(level, 20) - 5);
    return std::max(0.05, skill * (1.0 + 0.3 * (manipulation - 1.0)));
}

double FishingSystem::speedFor(int level, double manipulation) const {
    return std::max(0.6, (numbers_.speedBase + numbers_.speedPerLevel * level) * (1.0 + 0.5 * (manipulation - 1.0)));
}

double FishingSystem::secondsPerFish(CellPos water, double yield, int64_t second) const {
    const int at = bodyAt(water);
    if (at < 0 || yield <= 0.0) {
        return 0.0;
    }
    const WaterBody& b = bodies_[static_cast<size_t>(at)];
    if (b.kind != WaterKind::Sea && tempNow_ && tempNow_() < 0.0f) {
        return 0.0;  // under ice (RimWorld: fresh water freezes, the sea doesn't)
    }
    const float depth = depthAt(water);
    double any = 0.0;
    for (size_t k = 0; k < species_.size(); ++k) {
        any += bite(b, k, depth, second, FishGear::Line);
    }
    if (any < 1.0) {
        return 0.0;
    }
    const double shoal = shoalFactor(static_cast<float>(water.x) + 0.5f, static_cast<float>(water.y) + 0.5f, second);
    return numbers_.batchSeconds / (batchFish(b) * yield * fishHour(second) * shoal);
}

FishHaul FishingSystem::land(CellPos water, FishGear gear, double batch, int64_t second) {
    FishHaul haul;
    const int at = bodyAt(water);
    if (at < 0) {
        return haul;
    }
    WaterBody& b = bodies_[static_cast<size_t>(at)];
    const float depth = depthAt(water);
    const int64_t pause = static_cast<int64_t>(numbers_.pauseDays * static_cast<double>(kSecondsPerDay));
    if (gear == FishGear::Line && !rare_.empty() && (rareAt_ < 0 || second - rareAt_ >= pause) && unit() < numbers_.rareChance * batch) {
        const auto& [item, range] = rare_[std::min(rare_.size() - 1, static_cast<size_t>(unit() * static_cast<double>(rare_.size())))];
        haul.item = item;
        haul.count = range.first + static_cast<int>(unit() * static_cast<double>(range.second - range.first + 1));
        haul.count = std::min(haul.count, range.second);
        haul.rare = true;
        rareAt_ = second;
        return haul;
    }
    double any = 0.0;
    std::vector<double> odds(species_.size(), 0.0);
    for (size_t k = 0; k < species_.size(); ++k) {
        odds[k] = bite(b, k, depth, second, gear);
        any += odds[k];
    }
    if (any < 1.0e-6) {
        return haul;
    }
    double pick = unit() * any;
    size_t kind = 0;
    for (size_t k = 0; k < odds.size(); ++k) {
        if (odds[k] > 0.0) {
            kind = k;
            if (pick < odds[k]) {
                break;
            }
            pick -= odds[k];
        }
    }
    const double wasted = gear == FishGear::Net ? numbers_.byCatch : 0.0;
    b.stock[kind] = std::max(0.0, b.stock[kind] - 1.0 - wasted);
    ++landed_;
    haul.item = species_[kind].item;
    haul.count = 1;
    if (gear == FishGear::Line && species_[kind].bites > 0.0f && (badAt_ < 0 || second - badAt_ >= pause) &&
        unit() < 10.0 * numbers_.badChance * batch) {  // one kind in a dozen bites: ten times as often, for the same odds in all
        haul.hurt = species_[kind].bites;
        haul.hurts = species_[kind].hurts;
        badAt_ = second;
    }
    return haul;
}

// ---- Fishing grounds ----------------------------------------------------------------------------

const FishingZone* FishingSystem::zone(uint32_t id) const {
    for (const FishingZone& z : zones_) {
        if (z.id == id) {
            return &z;
        }
    }
    return nullptr;
}

uint32_t FishingSystem::addZone(const CellRect& rect, std::string& error) {
    CellRect r = rect;
    const int x1 = std::min(r.minX + r.sizeX, map_.width());
    const int y1 = std::min(r.minY + r.sizeY, map_.height());
    r.minX = std::max(0, r.minX);
    r.minY = std::max(0, r.minY);
    r.sizeX = x1 - r.minX;
    r.sizeY = y1 - r.minY;
    if (r.sizeX <= 0 || r.sizeY <= 0 || r.sizeX > kFishMaxZone || r.sizeY > kFishMaxZone || r.level != 0) {
        error = "a fishing ground is up to 200 cells a side, on the ground level";
        return 0;
    }
    if (zones_.size() >= static_cast<size_t>(kFishMaxZones)) {
        error = "there are too many fishing grounds";
        return 0;
    }
    bool water = false;
    for (int y = r.minY; y < r.minY + r.sizeY && !water; ++y) {
        for (int x = r.minX; x < r.minX + r.sizeX && !water; ++x) {
            const int b = bodyAt(CellPos{x, y, 0});
            water = b >= 0 && bodies_[static_cast<size_t>(b)].most > 0.0;
        }
    }
    if (!water) {
        error = "there is no water with fish in it there";
        return 0;
    }
    zones_.push_back(FishingZone{nextZone_++, r, true, numbers_.keep});
    return zones_.back().id;
}

bool FishingSystem::removeZone(uint32_t id) {
    for (size_t i = 0; i < zones_.size(); ++i) {
        if (zones_[i].id == id) {
            zones_.erase(zones_.begin() + static_cast<std::ptrdiff_t>(i));
            spots_.erase(id);
            return true;
        }
    }
    return false;
}

bool FishingSystem::setZone(uint32_t id, bool on, double keep) {
    for (FishingZone& z : zones_) {
        if (z.id == id && std::isfinite(keep)) {
            z.on = on;
            z.keep = std::clamp(keep, 0.0, 1.0);
            return true;
        }
    }
    return false;
}

double FishingSystem::keepAt(CellPos cell) const {
    double keep = -1.0;
    for (const FishingZone& z : zones_) {
        if (z.on && z.rect.contains(cell)) {
            keep = keep < 0.0 ? z.keep : std::min(keep, z.keep);
        }
    }
    return keep < 0.0 ? numbers_.trapKeep : keep;
}

bool FishingSystem::wants(const FishingZone& zone) const {
    if (!zone.on) {
        return false;
    }
    for (const Spot& s : spots(zone)) {
        if (static_cast<double>(densityAt(s.water)) > zone.keep) {
            return true;
        }
    }
    return false;
}

bool FishingSystem::floatFrom(CellPos stand, CellPos& water) const {
    int dx = 0;
    int dy = 0;
    if (!map_.inBounds(stand) || !fishingWay(map_, stand, dx, dy)) {
        return false;
    }
    water = CellPos{stand.x + dx * 2, stand.y + dy * 2, 0};
    if (bodyAt(water) >= 0) {
        return true;
    }
    water = CellPos{stand.x + dx * 3, stand.y + dy * 3, 0};
    return bodyAt(water) >= 0;
}

const std::vector<FishingSystem::Spot>& FishingSystem::spots(const FishingZone& zone) const {
    if (spotsAt_ != map_.buildingChanges()) {
        spots_.clear();
        spotsAt_ = map_.buildingChanges();
    }
    const auto [it, isNew] = spots_.try_emplace(zone.id);
    if (isNew) {
        for (int y = zone.rect.minY - 3; y < zone.rect.minY + zone.rect.sizeY + 3; ++y) {
            for (int x = zone.rect.minX - 3; x < zone.rect.minX + zone.rect.sizeX + 3; ++x) {
                const CellPos stand{x, y, 0};
                CellPos water;
                if (map_.inBounds(stand) && map_.walkable(stand) && floatFrom(stand, water) && zone.rect.contains(water)) {
                    it->second.push_back(Spot{stand, water});
                }
            }
        }
    }
    return it->second;
}

// ---- Traps and set nets -------------------------------------------------------------------------

const TrapSpec& FishingSystem::trapSpec(DefId def) const {
    static const TrapSpec none;
    return def.value < traps_.size() ? traps_[def.value] : none;
}

std::string FishingSystem::whyNotTrap(DefId def, const CellRect& rect) const {
    if (!trapSpec(def).valid) {
        return "";
    }
    for (int y = rect.minY; y < rect.minY + rect.sizeY; ++y) {
        for (int x = rect.minX; x < rect.minX + rect.sizeX; ++x) {
            const CellPos c{x, y, rect.level};
            if (bodyAt(c) < 0 || depthAt(c) < 0.3f) {
                return "it goes in water at least knee deep, with fish in it";
            }
        }
    }
    return "";
}

std::vector<std::pair<DefId, int>> FishingSystem::emptyTrap(Entity trap) {
    TrapCatch* t = things_.registry().valid(trap) ? things_.registry().try_get<TrapCatch>(trap) : nullptr;
    if (t == nullptr) {
        return {};
    }
    std::vector<std::pair<DefId, int>> out;
    out.swap(t->fish);
    return out;
}

void FishingSystem::stepTraps(int64_t second) {
    entt::registry& reg = things_.registry();
    std::vector<Entity> all;
    for (const auto [e, t, thing] : reg.view<TrapCatch, const Thing>().each()) {
        if (things_.spawned(e) && !reg.all_of<ConstructionSite>(e) && trapSpec(thing.def).valid) {
            all.push_back(e);
        }
    }
    std::sort(all.begin(), all.end());
    for (const Entity e : all) {
        const TrapSpec& s = trapSpec(reg.get<Thing>(e).def);
        const CellRect r = reg.get<Footprint>(e).rect();
        const CellPos mid{r.minX + r.sizeX / 2, r.minY + r.sizeY / 2, 0};
        const int body = bodyAt(mid);
        TrapCatch& t = reg.get<TrapCatch>(e);
        const float full = densityAt(mid);
        if (body < 0 || t.held() >= s.holds || static_cast<double>(full) <= keepAt(mid)) {
            continue;
        }
        t.due += s.perDay / 24.0 * static_cast<double>(full) * fishHour(second);
        while (t.due >= 1.0 && t.held() < s.holds) {
            t.due -= 1.0;
            const FishHaul haul = land(mid, s.gear, 0.0, second);
            if (!haul.item.valid()) {
                t.due = 0.0;
                break;
            }
            const auto it = std::find_if(t.fish.begin(), t.fish.end(), [&](const auto& f) { return f.first == haul.item; });
            if (it != t.fish.end()) {
                it->second += haul.count;
            } else {
                t.fish.emplace_back(haul.item, haul.count);
            }
        }
    }
}

// ---- The player's own line ----------------------------------------------------------------------

const PlayerLine* FishingSystem::line(Entity pawn) const {
    for (const PlayerLine& l : lines_) {
        if (l.pawn == pawn) {
            return &l;
        }
    }
    return nullptr;
}

void FishingSystem::reel(Entity pawn) {
    lines_.erase(std::remove_if(lines_.begin(), lines_.end(), [&](const PlayerLine& l) { return l.pawn == pawn; }), lines_.end());
}

bool FishingSystem::cast(Entity pawn, float x, float y, int64_t step, std::string& error) {
    const entt::registry& reg = things_.registry();
    if (!things_.spawned(pawn) || !std::isfinite(x) || !std::isfinite(y)) {
        error = "that pawn can't fish";
        return false;
    }
    const Position& pos = reg.get<Position>(pawn);
    const CellPos c{static_cast<int>(std::floor(x)), static_cast<int>(std::floor(y)), 0};
    if ((pos.x - x) * (pos.x - x) + (pos.y - y) * (pos.y - y) > static_cast<float>(kFishCastReach * kFishCastReach)) {
        error = "the line doesn't reach that far";
        return false;
    }
    if (bodyAt(c) < 0 || depthAt(c) < 0.35f || map_.hasDeck(c)) {
        error = "cast into open water";
        return false;
    }
    reel(pawn);
    const float full = std::max(0.08f, densityAt(c));
    PlayerLine l;
    l.pawn = pawn;
    l.x = x;
    l.y = y;
    l.castAt = step;
    const double wait = kFishBiteMinSteps + unit() * (kFishBiteMaxSteps - kFishBiteMinSteps);
    l.biteAt = step + static_cast<int64_t>(std::min(5400.0, wait / static_cast<double>(full)));
    l.biteEnds = l.biteAt + kFishStrikeSteps;
    lines_.push_back(l);
    return true;
}

bool FishingSystem::strike(Entity pawn, int level, int64_t step, int64_t second, FishHaul& haul, std::string& error) {
    const PlayerLine* l = line(pawn);
    if (l == nullptr) {
        error = "there is no line in the water";
        return false;
    }
    const PlayerLine was = *l;
    reel(pawn);
    if (step < was.biteAt || step > was.biteEnds + level) {
        return true;  // too soon or too late: the hook comes up bare
    }
    const CellPos c{static_cast<int>(std::floor(was.x)), static_cast<int>(std::floor(was.y)), 0};
    const int at = bodyAt(c);
    const double batch = at >= 0 ? 1.0 / batchFish(bodies_[static_cast<size_t>(at)]) : 0.0;
    haul = land(c, FishGear::Line, batch, second);
    return true;
}

void FishingSystem::stepLines(int64_t step) {
    if (lines_.empty()) {
        return;
    }
    const entt::registry& reg = things_.registry();
    for (size_t i = 0; i < lines_.size();) {
        PlayerLine& l = lines_[i];
        const Position* pos = things_.spawned(l.pawn) ? reg.try_get<Position>(l.pawn) : nullptr;
        if (pos == nullptr || (pos->x - l.x) * (pos->x - l.x) + (pos->y - l.y) * (pos->y - l.y) > static_cast<float>((kFishCastReach + 3) * (kFishCastReach + 3))) {
            lines_.erase(lines_.begin() + static_cast<std::ptrdiff_t>(i));  // walked off: the line comes in
            continue;
        }
        if (step > l.biteEnds + 20) {
            // It got away; the next one comes in its own time.
            const double wait = kFishBiteMinSteps + unit() * (kFishBiteMaxSteps - kFishBiteMinSteps);
            const float full = std::max(0.08f, densityAt(CellPos{static_cast<int>(std::floor(l.x)), static_cast<int>(std::floor(l.y)), 0}));
            l.biteAt = step + static_cast<int64_t>(std::min(5400.0, wait / static_cast<double>(full)));
            l.biteEnds = l.biteAt + kFishStrikeSteps;
        }
        ++i;
    }
}

// ---- Time ---------------------------------------------------------------------------------------

// An hour's growth. Fish breed, the last few find each other slowly, the sea and the river send more, and those too many for
// the season move off.
void FishingSystem::grow(int64_t second) {
    const int season = fishSeason(second);
    const double hour = 1.0 / 24.0;
    const double rest = (4.0 - numbers_.spawnFactor) / 3.0;
    for (WaterBody& b : bodies_) {
        for (size_t k = 0; k < species_.size(); ++k) {
            const double room = b.room[k];
            if (room <= 0.0) {
                continue;
            }
            double& n = b.stock[k];
            const FishSpecies& s = species_[k];
            const double breeding = s.spawns < 0 ? 1.0 : s.spawns == season ? numbers_.spawnFactor : std::max(0.0, rest);
            const double few = std::clamp(n / (numbers_.collapseBelow * room), 0.0, 1.0);
            n += numbers_.regrowth * room * breeding * few * hour;
            if (b.open || b.kind == WaterKind::Sea || b.kind == WaterKind::River) {
                n += numbers_.immigration * room * hour;
            }
            if (n > room) {
                n = std::max(room, n - numbers_.leave * room * hour);
            }
            n = std::min(n, room);
        }
    }
}

void FishingSystem::step(int64_t second) {
    if (!filled_) {
        return;
    }
    if (second % kSecondsPerDay == 0) {
        survey();
    }
    if (second % kSecondsPerHour == 0) {
        grow(second);
        stepTraps(second);
    }
}

// ---- Saves --------------------------------------------------------------------------------------

FishingSaved FishingSystem::saved() const {
    FishingSaved out;
    for (const WaterBody& b : bodies_) {
        FishBodySaved s;
        s.anchor = b.anchor;
        s.kind = b.kind;
        s.meanDepth = b.meanDepth;
        s.maxDepth = b.maxDepth;
        for (size_t k = 0; k < species_.size(); ++k) {
            if (b.room[k] > 0.0 || b.stock[k] > 0.0) {
                s.stock.emplace_back(species_[k].name, b.stock[k]);
            }
        }
        out.bodies.push_back(std::move(s));
    }
    for (size_t i = 0; i < labels_.size();) {
        size_t j = i;
        while (j < labels_.size() && labels_[j] == labels_[i]) {
            ++j;
        }
        out.labels.push_back(static_cast<int>(j - i));
        out.labels.push_back(labels_[i]);
        i = j;
    }
    out.zones = zones_;
    out.lines = lines_;
    out.nextZone = nextZone_;
    out.draws = draws_;
    out.badAt = badAt_;
    out.rareAt = rareAt_;
    out.landed = landed_;
    return out;
}

bool FishingSystem::restore(const FishingSaved& saved, std::string& error) {
    zones_ = saved.zones;
    lines_ = saved.lines;
    nextZone_ = saved.nextZone;
    draws_ = saved.draws;
    badAt_ = saved.badAt;
    rareAt_ = saved.rareAt;
    landed_ = saved.landed;
    spots_.clear();
    for (const FishingZone& z : zones_) {
        if (z.id == 0 || z.id >= nextZone_ || z.rect.sizeX <= 0 || z.rect.sizeY <= 0 || !(z.keep >= 0.0 && z.keep <= 1.0)) {
            error = "the save file has a bad fishing ground";
            return false;
        }
    }
    filled_ = false;
    if (saved.labels.empty()) {
        return true;  // a new game's first moment, or a game from before there was fishing: the first step fills its waters
    }
    fill();
    if (!filled_) {
        return true;
    }
    // The waters as they were drawn that day, which the ground may have left behind since (they are drawn again at midnight).
    std::vector<int16_t> labels;
    labels.reserve(labels_.size());
    const size_t cells = static_cast<size_t>(map_.width()) * static_cast<size_t>(map_.height());
    for (size_t i = 0; i + 1 < saved.labels.size(); i += 2) {
        const int run = saved.labels[i];
        const int what = saved.labels[i + 1];
        if (run <= 0 || static_cast<size_t>(run) > cells - labels.size() || what < -1 || what >= static_cast<int>(saved.bodies.size())) {
            error = "the save file has bad waters";
            return false;
        }
        labels.insert(labels.end(), static_cast<size_t>(run), static_cast<int16_t>(what));
    }
    if (labels.size() != cells) {
        error = "the save file has bad waters";
        return false;
    }
    std::vector<WaterBody> bodies(saved.bodies.size());
    std::vector<double> depth(bodies.size(), 0.0);
    const int w = map_.width();
    const int h = map_.height();
    for (size_t i = 0; i < cells; ++i) {
        if (labels[i] < 0) {
            continue;
        }
        WaterBody& b = bodies[static_cast<size_t>(labels[i])];
        const int x = static_cast<int>(i) % w;
        const int y = static_cast<int>(i) / w;
        const float d = depthAt(CellPos{x, y, 0});
        depth[static_cast<size_t>(labels[i])] += static_cast<double>(d);
        b.maxDepth = std::max(b.maxDepth, d);
        ++b.cells;
        b.open = b.open || x == 0 || y == 0 || x == w - 1 || y == h - 1;
    }
    for (size_t i = 0; i < bodies.size(); ++i) {
        WaterBody& b = bodies[i];
        b.kind = saved.bodies[i].kind;
        b.anchor = saved.bodies[i].anchor;
        b.meanDepth = b.cells > 0 ? static_cast<float>(depth[i] / static_cast<double>(b.cells)) : 0.0f;
        if (saved.bodies[i].meanDepth >= 0.0f) {  // the ground under it may have been dug or filled since that day
            b.meanDepth = saved.bodies[i].meanDepth;
            b.maxDepth = saved.bodies[i].maxDepth;
        }
        stockUp(b);
        b.stock.assign(species_.size(), 0.0);
        for (const auto& [name, count] : saved.bodies[i].stock) {
            for (size_t k = 0; k < species_.size(); ++k) {
                if (species_[k].name == name && std::isfinite(count) && count >= 0.0) {
                    b.stock[k] = count;
                }
            }
        }
    }
    bodies_ = std::move(bodies);
    labels_ = std::move(labels);
    return true;
}

void FishingSystem::hashState(StateHasher& h) const {
    if (bodies_.empty() && zones_.empty()) {
        return;  // so older hashes stay on maps without water
    }
    h.add(draws_);
    h.add(badAt_);
    h.add(rareAt_);
    h.add(landed_);
    for (const WaterBody& b : bodies_) {
        h.add(b.cells);
        for (const double n : b.stock) {
            h.add(n);
        }
    }
    for (const FishingZone& z : zones_) {
        h.add(z.id);
        h.add(z.rect.minX);
        h.add(z.rect.minY);
        h.add(z.on);
        h.add(z.keep);
    }
    for (const PlayerLine& l : lines_) {
        h.add(l.biteAt);
    }
}

void FishingSystem::hashThing(Entity e, StateHasher& h) const {
    if (const TrapCatch* t = things_.registry().try_get<TrapCatch>(e)) {
        h.add(t->held());
        h.add(t->due);
    }
}

}  // namespace colony
