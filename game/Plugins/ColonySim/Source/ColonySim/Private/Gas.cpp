// Smoke and tox gas (docs/design/gas.md).
#include "ColonySim/Gas.h"

#include "ColonySim/Animals.h"
#include "ColonySim/Combat.h"
#include "ColonySim/Hash.h"
#include "ColonySim/Genes.h"
#include "ColonySim/Health.h"
#include "ColonySim/Map.h"
#include "ColonySim/Random.h"
#include "ColonySim/Power.h"
#include "ColonySim/Things.h"

#include <algorithm>
#include <cmath>
#include <deque>

namespace colony {

namespace {

int gasInt(const Def& d, const char* key, int fallback) {
    return static_cast<int>(std::lround(d.number(key, static_cast<double>(fallback))));
}

float gasNum(const Def& d, const char* key, float fallback) {
    return static_cast<float>(d.number(key, static_cast<double>(fallback)));
}

constexpr int kGasDx[4] = {1, -1, 0, 0};
constexpr int kGasDy[4] = {0, 0, 1, -1};

}  // namespace

GasNumbers GasNumbers::read(const DefDatabase& defs) {
    GasNumbers n;
    if (const Def* d = defs.find("Rules", "GasRules")) {
        n.diffuseEvery = std::max(1, gasInt(*d, "diffuseEvery", n.diffuseEvery));
        n.diffuseMin = std::clamp(gasInt(*d, "diffuseMin", n.diffuseMin), 0, 255);
        n.fadeEvery = std::max(1, gasInt(*d, "fadeEvery", n.fadeEvery));
        n.toxFade = std::clamp(gasInt(*d, "toxFade", n.toxFade), 0, 255);
        n.smokeFade = std::clamp(gasInt(*d, "smokeFade", n.smokeFade), 0, 255);
        n.roofedFadeFactor = std::clamp(gasNum(*d, "roofedFadeFactor", n.roofedFadeFactor), 0.0f, 1.0f);
        n.effectEvery = std::max(1, gasInt(*d, "effectEvery", n.effectEvery));
        n.buildupPerTick = std::max(0.0f, gasNum(*d, "buildupPerTick", n.buildupPerTick));
        n.animalIrritation = std::clamp(gasNum(*d, "animalIrritation", n.animalIrritation), 0.0f, 1.0f);
        n.exposureFadePerCheck = std::max(0.0f, gasNum(*d, "exposureFadePerCheck", n.exposureFadePerCheck));
        n.overflowReach = std::clamp(gasInt(*d, "overflowReach", n.overflowReach), 0, 200);
    }
    return n;
}

Gas::Gas(Map& map, Things& things, HealthSystem& health, const DefDatabase& defs, uint64_t seed)
    : map_(map), things_(things), health_(health), defs_(defs), seed_(seed), numbers_(GasNumbers::read(defs)) {
    exposure_ = defs.idOf("Hediffs", "ToxGasExposure");
    buildup_ = defs.idOf("Hediffs", "ToxicBuildup");
}

uint64_t Gas::rngSeed(int64_t now, int index, uint64_t what) const {
    return splitMix64(seed_ ^ 0x6A5ULL ^ (static_cast<uint64_t>(index) * 0x9E3779B97F4A7C15ULL) ^ (static_cast<uint64_t>(now) << 20) ^
                      (what * 0xD6E8FEB86659FD93ULL));
}

bool Gas::blocks(CellPos c) const {
    if (c.level != 0 || !map_.inBounds(c)) {
        return true;
    }
    if (map_.terrain(c) == Terrain::Rock) {
        return true;
    }
    const Passage p = map_.passage(c);
    if (p == Passage::Blocked) {
        return true;
    }
    // A vac barrier's film holds gas back while it is powered, though people walk and look through it (facilities.md).
    if (p == Passage::Door) {
        const Entity door = map_.buildingAt(c);
        const entt::registry& reg = things_.registry();
        if (door != kNoEntity && reg.valid(door) && reg.all_of<Thing, PowerPart>(door) &&
            defs_.get(reg.get<Thing>(door).def).flag("building.barrier")) {
            return reg.get<PowerPart>(door).powered;
        }
    }
    // A closed door blocks sight (it has an obstacle height); an open one doesn't, and lets gas through.
    return p == Passage::Door && map_.obstacleDm(c) > 0;
}

uint8_t Gas::density(CellPos cell, GasKind kind) const {
    if (cell.level != 0 || !map_.inBounds(cell)) {
        return 0;
    }
    const auto it = cells_.find(map_.index(cell));
    if (it == cells_.end()) {
        return 0;
    }
    return kind == GasKind::Tox ? it->second.tox : it->second.smoke;
}

bool Gas::hasSmoke() const {
    if (smokeCheckedAt_ != changes_) {
        smokeCheckedAt_ = changes_;
        smokeAny_ = std::any_of(cells_.begin(), cells_.end(), [](const auto& c) { return c.second.smoke > 0; });
    }
    return smokeAny_;
}

int Gas::release(GasKind kind, float x, float y, float radius, int density) {
    density = std::clamp(density, 0, 255);
    const CellPos centre{static_cast<int>(std::floor(x)), static_cast<int>(std::floor(y)), 0};
    if (density == 0 || blocks(centre)) {
        return 0;
    }
    ++releases_;
    const int reach = static_cast<int>(std::ceil(std::max(radius, 0.5f))) + numbers_.overflowReach;
    // Flood out from the centre through open cells, nearest first: the cells in the radius take the gas, and what they
    // can't hold (already full) goes on to the next ones out.
    std::deque<std::pair<CellPos, int>> open;
    std::vector<int> seen;
    open.emplace_back(centre, 0);
    seen.push_back(map_.index(centre));
    std::vector<int> inRadius;
    std::vector<std::pair<int, int>> outside;  // (cell, steps from the centre)
    const float r2 = std::max(radius, 0.5f) * std::max(radius, 0.5f);
    while (!open.empty()) {
        const auto [c, steps] = open.front();
        open.pop_front();
        const float dx = static_cast<float>(c.x) + 0.5f - x;
        const float dy = static_cast<float>(c.y) + 0.5f - y;
        if (dx * dx + dy * dy <= r2 || steps == 0) {
            inRadius.push_back(map_.index(c));
        } else {
            outside.emplace_back(map_.index(c), steps);
        }
        if (steps >= reach) {
            continue;
        }
        for (int k = 0; k < 4; ++k) {
            const CellPos n{c.x + kGasDx[k], c.y + kGasDy[k], 0};
            if (blocks(n)) {
                continue;
            }
            const int idx = map_.index(n);
            if (std::find(seen.begin(), seen.end(), idx) != seen.end()) {
                continue;
            }
            seen.push_back(idx);
            open.emplace_back(n, steps + 1);
        }
        // Enough room found already: stop flooding.
        if (outside.size() > inRadius.size() * 4 + 64) {
            break;
        }
    }
    int leftover = density * static_cast<int>(inRadius.size());
    int touched = 0;
    const auto fill = [&](int idx) {
        if (leftover <= 0) {
            return;
        }
        GasCell& g = cells_[idx];
        uint8_t& v = field(g, kind);
        const int room = 255 - static_cast<int>(v);
        const int add = std::min(room, std::min(leftover, density));
        if (add > 0) {
            v = static_cast<uint8_t>(static_cast<int>(v) + add);
            leftover -= add;
            ++touched;
        } else if (g.smoke == 0 && g.tox == 0) {
            cells_.erase(idx);
        }
    };
    for (const int idx : inRadius) {
        fill(idx);
    }
    std::stable_sort(outside.begin(), outside.end(), [](const auto& a, const auto& b) { return a.second < b.second; });
    for (const auto& [idx, steps] : outside) {
        (void)steps;
        if (leftover <= 0) {
            break;
        }
        fill(idx);
    }
    if (touched > 0) {
        ++changes_;
    }
    return touched;
}

void Gas::step(int64_t now, const std::vector<Event>& events, size_t from) {
    for (size_t i = from; i < events.size(); ++i) {
        const Event& e = events[i];
        if (e.type != EventType::Explosion || !e.struckDef.valid() || e.cell.level != 0) {
            continue;
        }
        const Def& def = defs_.get(e.struckDef);
        const std::string type = def.text("explosion.gas");
        if (type.empty()) {
            continue;
        }
        const GasKind kind = type == "ToxGas" ? GasKind::Tox : GasKind::Smoke;
        if (type != "ToxGas" && type != "Smoke") {
            continue;
        }
        release(kind, e.x, e.y, e.amount, gasInt(def, "explosion.gasDensity", 255));
    }
    if (cells_.empty()) {
        return;
    }
    diffuse(now);
    fade(now);
    if (now % numbers_.effectEvery == 0) {
        affectPawns();
    }
}

void Gas::diffuse(int64_t now) {
    // Each cell spreads once every `diffuseEvery` steps, staggered by its index so the cloud creeps rather than jumps.
    std::vector<int> due;
    for (const auto& [idx, g] : cells_) {
        if (g.tox > numbers_.diffuseMin && (static_cast<int64_t>(idx) * 7 + now) % numbers_.diffuseEvery == 0) {
            due.push_back(idx);
        }
    }
    bool changed = false;
    for (const int idx : due) {
        auto it = cells_.find(idx);
        if (it == cells_.end() || it->second.tox <= numbers_.diffuseMin) {
            continue;
        }
        const CellPos c = map_.cellAt(idx);
        // A random open neighbour thinner than this cell (RimWorld picks one at random).
        int choices[4];
        int count = 0;
        for (int k = 0; k < 4; ++k) {
            const CellPos n{c.x + kGasDx[k], c.y + kGasDy[k], 0};
            if (blocks(n) || density(n, GasKind::Tox) >= it->second.tox) {
                continue;
            }
            choices[count++] = map_.index(n);
        }
        if (count == 0) {
            continue;
        }
        Rng rng(rngSeed(now, idx, 1), 7);
        const int to = choices[rng.below(static_cast<uint32_t>(count))];
        GasCell& other = cells_[to];
        it = cells_.find(idx);
        const int total = static_cast<int>(it->second.tox) + static_cast<int>(other.tox);
        it->second.tox = static_cast<uint8_t>((total + 1) / 2);
        other.tox = static_cast<uint8_t>(total / 2);
        changed = true;
    }
    if (changed) {
        ++changes_;
    }
}

void Gas::clear(const std::vector<CellPos>& cells, int amount) {
    bool changed = false;
    for (const CellPos& c : cells) {
        const auto it = c.level == 0 && map_.inBounds(c) ? cells_.find(map_.index(c)) : cells_.end();
        if (it == cells_.end()) {
            continue;
        }
        it->second.tox = static_cast<uint8_t>(std::max(0, static_cast<int>(it->second.tox) - amount));
        it->second.smoke = static_cast<uint8_t>(std::max(0, static_cast<int>(it->second.smoke) - amount));
        if (it->second.tox == 0 && it->second.smoke == 0) {
            cells_.erase(it);
        }
        changed = true;
    }
    if (changed) {
        ++changes_;
    }
}

void Gas::fade(int64_t now) {
    bool changed = false;
    for (auto it = cells_.begin(); it != cells_.end();) {
        const int idx = it->first;
        if ((static_cast<int64_t>(idx) * 13 + now) % numbers_.fadeEvery != 0) {
            ++it;
            continue;
        }
        bool fades = true;
        if (roofed_ && numbers_.roofedFadeFactor < 1.0f && roofed_(map_.cellAt(idx))) {
            Rng rng(rngSeed(now, idx, 2), 9);
            fades = rng.unit() < numbers_.roofedFadeFactor;
        }
        if (fades) {
            GasCell& g = it->second;
            g.tox = static_cast<uint8_t>(std::max(0, static_cast<int>(g.tox) - numbers_.toxFade));
            g.smoke = static_cast<uint8_t>(std::max(0, static_cast<int>(g.smoke) - numbers_.smokeFade));
            changed = true;
            if (g.tox == 0 && g.smoke == 0) {
                it = cells_.erase(it);
                continue;
            }
        }
        ++it;
    }
    if (changed) {
        ++changes_;
    }
}

float Gas::toxicResistance(Entity pawn) const {
    const entt::registry& reg = things_.registry();
    const Gear* gear = reg.try_get<Gear>(pawn);
    const PawnGenes* genes = reg.try_get<PawnGenes>(pawn);
    float total = genes != nullptr ? geneStat(*genes, "toxicResistance", 0.0f) : 0.0f;  // what its blood does by itself
    if (gear == nullptr) {
        return std::clamp(total, 0.0f, 1.0f);
    }
    for (const Entity piece : gear->apparel) {
        const Thing* thing = reg.valid(piece) ? reg.try_get<Thing>(piece) : nullptr;
        if (thing != nullptr && thing->def.valid()) {
            total += static_cast<float>(defs_.get(thing->def).number("equippedStatOffsets.toxicEnvironmentResistance", 0.0));
        }
    }
    return std::clamp(total, 0.0f, 1.0f);
}

void Gas::affectPawns() {
    entt::registry& reg = things_.registry();
    std::vector<Entity> pawns;
    for (const Entity e : reg.view<Health, Position>()) {
        pawns.push_back(e);
    }
    std::sort(pawns.begin(), pawns.end());
    const float seconds = static_cast<float>(numbers_.effectEvery);
    for (const Entity e : pawns) {
        if (!things_.spawned(e) || reg.get<Health>(e).dead) {
            continue;
        }
        const Thing* thing = reg.try_get<Thing>(e);
        const bool machine = thing != nullptr && thing->def.valid() && defs_.get(thing->def).flag("race.mechanical");
        const Position& at = reg.get<Position>(e);
        const CellPos cell = cellOf(at);
        const float tox = machine ? 0.0f : static_cast<float>(density(cell, GasKind::Tox)) / 255.0f;
        const bool animal = reg.all_of<Animal>(e);
        bool masked = false;
        if (const Gear* gear = reg.try_get<Gear>(e)) {
            for (const Entity piece : gear->apparel) {
                const Thing* worn = reg.valid(piece) ? reg.try_get<Thing>(piece) : nullptr;
                masked = masked || (worn != nullptr && worn->def.valid() && defs_.get(worn->def).flag("apparel.stopsToxGas"));
            }
        }
        // The irritation: eyes, throat and lungs, as strong as the gas is thick (none behind a mask, little for animals).
        if (exposure_.valid()) {
            const float before = health_.environmentSeverity(e, exposure_);
            const float want = masked ? 0.0f : tox * (animal ? numbers_.animalIrritation : 1.0f);
            float next = want;
            if (want < before) {
                next = std::max(want, before - numbers_.exposureFadePerCheck);
            }
            next = std::min(next, 0.99f);
            if (next != before) {
                health_.setEnvironmentSeverity(e, exposure_, next);
            }
        }
        // The poison: toxic buildup as it breathes the gas, cut by its resistance.
        if (buildup_.valid() && tox > 0.0f) {
            const float resist = toxicResistance(e);
            const float add = tox * numbers_.buildupPerTick * seconds * (1.0f - resist);
            if (add > 0.0f) {
                health_.setEnvironmentSeverity(e, buildup_, health_.environmentSeverity(e, buildup_) + add);
            }
        }
    }
}

GasSaved Gas::saved() const {
    GasSaved s;
    s.releases = releases_;
    for (const auto& [idx, g] : cells_) {
        s.cells.push_back(GasRecord{idx, g});
    }
    return s;
}

bool Gas::restore(const GasSaved& saved, std::string& error) {
    cells_.clear();
    const int total = map_.width() * map_.height();
    for (const GasRecord& r : saved.cells) {
        if (r.cell < 0 || r.cell >= total) {
            error = "the save file has gas off the map";
            return false;
        }
        if (r.gas.smoke == 0 && r.gas.tox == 0) {
            continue;
        }
        cells_[r.cell] = r.gas;
    }
    releases_ = saved.releases;
    ++changes_;
    return true;
}

void Gas::hashState(StateHasher& h) const {
    if (cells_.empty() && releases_ == 0) {
        return;
    }
    h.add(static_cast<uint64_t>(cells_.size()));
    for (const auto& [idx, g] : cells_) {
        h.add(idx);
        h.add(static_cast<int>(g.smoke));
        h.add(static_cast<int>(g.tox));
    }
    h.add(releases_);
}

}  // namespace colony
