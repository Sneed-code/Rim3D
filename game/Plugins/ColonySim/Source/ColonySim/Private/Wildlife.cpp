#include "ColonySim/Wildlife.h"

#include "ColonySim/Clock.h"
#include "ColonySim/Hash.h"
#include "ColonySim/World.h"

#include <algorithm>
#include <cmath>
#include <utility>

// The heads of wild animals in the country round the colony (docs/design/wildlife.md, all ours: RimWorld's wild animals
// come out of nowhere and are never used up).

namespace colony {

namespace {

constexpr double kWildMilli = 1000.0;
constexpr int kWildTrendDays = 5;
constexpr int kWildMostDays = 240;  // no more days than this are caught up in one go

int64_t wildToMilli(double heads) {
    return std::max<int64_t>(0, static_cast<int64_t>(heads * kWildMilli + 0.5));
}

}  // namespace

const char* wildLevelName(WildLevel level) {
    switch (level) {
        case WildLevel::Gone: return "gone";
        case WildLevel::NearlyGone: return "nearly gone";
        case WildLevel::Thin: return "few left";
        case WildLevel::Steady: return "steady";
        case WildLevel::Plenty: return "plenty";
    }
    return "?";
}

WildLevel WildlifeSystem::levelOf(double share) {
    if (share < 0.02) {
        return WildLevel::Gone;
    }
    if (share < 0.15) {
        return WildLevel::NearlyGone;
    }
    if (share < 0.5) {
        return WildLevel::Thin;
    }
    return share <= 1.3 ? WildLevel::Steady : WildLevel::Plenty;
}

WildlifeSystem::WildlifeSystem(const DefDatabase& defs, const World* world, int tile, const std::string& biome, int percent)
    : defs_(defs), world_(world), tile_(tile), biome_(biome), percent_(percent) {
    if (const Def* r = defs.find("Rules", "WildlifeRules")) {
        const auto share = [r](const char* name, float& value) { value = static_cast<float>(r->number(name, static_cast<double>(value))); };
        const auto whole = [r](const char* name, int& value) { value = static_cast<int>(r->number(name, value)); };
        share("rangeArea", rules_.rangeArea);
        whole("tilesAround", rules_.tilesAround);
        share("growth", rules_.growth);
        share("predatorGrowth", rules_.predatorGrowth);
        share("killWaste", rules_.killWaste);
        share("fewest", rules_.fewest);
        share("driftHerd", rules_.driftHerd);
        share("drift", rules_.drift);
        whole("herdFrom", rules_.herdFrom);
        share("coldSeason", rules_.coldSeason);
        share("dryAtWater", rules_.dryAtWater);
        share("dryInland", rules_.dryInland);
        share("wetAtWater", rules_.wetAtWater);
        share("wetInland", rules_.wetInland);
        share("predatorsDare", rules_.predatorsDare);
        share("stayDays", rules_.stayDays);
        whole("newsMin", rules_.newsMin);
        for (size_t i = 0; i < 4 && i < r->count("birthSeason"); ++i) {
            rules_.birthSeason[i] = static_cast<float>(r->numberAt("birthSeason", i, static_cast<double>(rules_.birthSeason[i])));
        }
    }
    rules_.rangeArea = std::max(10000.0f, rules_.rangeArea);
    rules_.tilesAround = std::clamp(rules_.tilesAround, 0, 6);
    rules_.stayDays = std::max(0.1f, rules_.stayDays);
    rules_.driftHerd = std::clamp(rules_.driftHerd, 0.0f, 0.9f);
    rules_.drift = std::clamp(rules_.drift, 0.0f, 0.9f);
    double meat = 0.05;
    if (const Def* r = defs.find("Rules", "AnimalRules")) {
        areaPerDensity_ = std::max(1.0f, static_cast<float>(r->number("areaPerDensity", static_cast<double>(areaPerDensity_))));
        meat = r->number("meatNutrition", meat);
    }

    kindOfDef_.assign(defs.size(), -1);
    const std::vector<DefId> biomes = defs.idsOfKind("Biomes");
    for (const DefId id : defs.idsOfKind("Things")) {
        const Def& def = defs.get(id);
        if (def.text("category") != "Pawn" || def.text("race.intelligence") != "Animal" || def.flag("race.domestic")) {
            continue;
        }
        bool wild = def.has("race.wildBiomes");
        for (const DefId b : biomes) {
            wild = wild || defs.get(b).number(("animals." + def.defName()).c_str(), 0.0) > 0.0;
        }
        if (!wild) {
            continue;
        }
        WildKindFacts k;
        k.def = id;
        k.bodySize = std::max(0.05, def.number("race.baseBodySize", 1.0));
        k.predator = def.flag("race.predator");
        k.foodPerDay = def.number("race.foodPerDay", 1.6 * k.bodySize);
        k.meatNutrition = std::max(0.05, def.number("race.meatAmount", 0.0) * meat);
        if (def.has("race.herd")) {
            const int least = std::max(1, static_cast<int>(def.number("race.herd.minSize", 1.0)));
            k.herdMax = std::max(least, static_cast<int>(def.number("race.herd.maxSize", least)));
            k.herd = 0.5 * (least + k.herdMax);
        }
        kindOfDef_[id.value] = static_cast<int>(facts_.size());
        facts_.push_back(k);
        state_.kinds.push_back(def.defName());
    }
    state_.told.assign(facts_.size(), static_cast<uint8_t>(WildLevel::Steady));
}

int WildlifeSystem::kindIndex(DefId def) const {
    return def.valid() && def.value < kindOfDef_.size() ? kindOfDef_[def.value] : -1;
}

const std::string& WildlifeSystem::biomeOf(int tile) const {
    static const std::string kNone;
    if (tile == tile_ || world_ == nullptr) {
        return biome_;
    }
    if (tile < 0 || tile >= world_->tileCount() || world_->tile(tile).water) {
        return kNone;
    }
    return world_->biomeName(world_->tile(tile));
}

bool WildlifeSystem::eats(size_t predator, size_t prey) const {
    return facts_[predator].predator && !facts_[prey].predator &&
           facts_[prey].bodySize <= facts_[predator].bodySize * static_cast<double>(rules_.predatorsDare) *
                                        (facts_[predator].herdMax > 1 ? 1.5 : 1.0);
}

const WildlifeSystem::Nature& WildlifeSystem::nature(int tile) {
    const std::string& biome = biomeOf(tile);
    const auto known = natures_.find(biome);
    if (known != natures_.end()) {
        return known->second;
    }
    Nature n;
    n.heads.assign(facts_.size(), 0.0);
    n.room.assign(facts_.size(), 0.0);
    n.eaten.assign(facts_.size(), 0.0);
    if (const Def* def = biome.empty() ? nullptr : defs_.find("Biomes", biome)) {
        // As AnimalSystem::populate fills a map: groups by commonality until their weight is the biome's density.
        std::vector<double> groups(facts_.size(), 0.0);
        double weight = 0.0;
        const bool listed = def->count("animals") > 0;
        for (size_t k = 0; k < facts_.size(); ++k) {
            const Def& kind = defs_.get(facts_[k].def);
            groups[k] = std::max(0.0, listed ? def->number(("animals." + kind.defName()).c_str(), 0.0)
                                            : kind.number(("race.wildBiomes." + biome).c_str(), 0.0));
            weight += groups[k] * facts_[k].herd * facts_[k].bodySize;
        }
        const double wanted = def->number("animalDensity", 0.0) * static_cast<double>(rules_.rangeArea) /
                              static_cast<double>(areaPerDensity_) * static_cast<double>(percent_) / 100.0;
        for (size_t k = 0; k < facts_.size() && weight > 0.0; ++k) {
            n.heads[k] = groups[k] * facts_[k].herd / weight * wanted;
        }
        // What the predators eat a day, shared out by how much meat of each prey there is.
        for (size_t p = 0; p < facts_.size(); ++p) {
            if (!facts_[p].predator || n.heads[p] <= 0.0) {
                continue;
            }
            double meat = 0.0;
            for (size_t k = 0; k < facts_.size(); ++k) {
                meat += eats(p, k) ? n.heads[k] * facts_[k].meatNutrition : 0.0;
            }
            const double share = meat > 0.0 ? n.heads[p] * facts_[p].foodPerDay * static_cast<double>(rules_.killWaste) / meat : 0.0;
            for (size_t k = 0; k < facts_.size(); ++k) {
                n.eaten[k] += eats(p, k) ? share : 0.0;
            }
        }
        for (size_t k = 0; k < facts_.size(); ++k) {
            const double young = static_cast<double>(rules_.growth) / std::sqrt(facts_[k].bodySize);
            n.eaten[k] = std::min(n.eaten[k], 0.6 * young);
            n.room[k] = facts_[k].predator ? n.heads[k] : n.heads[k] / (1.0 - n.eaten[k] / std::max(1e-6, young));
        }
        n.tropical = def->text("weatherCycle") == "Tropical";
        static const char* const kSeasons[4] = {"spring", "summer", "fall", "winter"};
        for (int s = 0; s < 4; ++s) {
            n.seasonMean[s] = def->number((std::string("climate.seasonMeanTemperature.") + kSeasons[s]).c_str(), 15.0);
        }
    }
    return natures_.emplace(biome, std::move(n)).first->second;
}

const WildTile* WildlifeSystem::find(int tile) const {
    const auto it = std::lower_bound(state_.tiles.begin(), state_.tiles.end(), tile, [](const WildTile& t, int id) { return t.tile < id; });
    return it != state_.tiles.end() && it->tile == tile ? &*it : nullptr;
}

WildTile& WildlifeSystem::at(int tile) {
    const auto it = std::lower_bound(state_.tiles.begin(), state_.tiles.end(), tile, [](const WildTile& t, int id) { return t.tile < id; });
    if (it != state_.tiles.end() && it->tile == tile) {
        return *it;
    }
    WildTile t;
    t.tile = tile;
    const Nature& n = nature(tile);
    for (const double heads : n.heads) {
        t.milli.push_back(wildToMilli(heads));
    }
    t.on.assign(facts_.size(), 0);
    t.before = t.milli;
    return *state_.tiles.insert(it, std::move(t));
}

bool WildlifeSystem::nearWater(int tile) const {
    if (world_ == nullptr || tile < 0 || tile >= world_->tileCount()) {
        return false;
    }
    if (world_->tile(tile).river != RiverSize::None) {
        return true;
    }
    for (int dir = 0; dir < 8; ++dir) {
        const int next = world_->neighbour(tile, dir);
        if (next >= 0 && world_->tile(next).water) {
            return true;
        }
    }
    return false;
}

double WildlifeSystem::seasonFactor(int tile, int kind, int season) {
    if (facts_[static_cast<size_t>(kind)].herdMax < rules_.herdFrom) {
        return 1.0;
    }
    const Nature& n = nature(tile);
    if (n.seasonMean[season] < 0.0) {
        return static_cast<double>(rules_.coldSeason);
    }
    if (n.tropical && world_ != nullptr && (season == 1 || season == 3)) {
        const bool water = nearWater(tile);
        return static_cast<double>(season == 3 ? (water ? rules_.dryAtWater : rules_.dryInland)
                                               : (water ? rules_.wetAtWater : rules_.wetInland));
    }
    return 1.0;
}

// ---- The map asks and tells ----------------------------------------------------------------------

double WildlifeSystem::expected(int kind, double area, int season) {
    WildlifeSystem& h = home();
    const double all = static_cast<double>(h.at(tile_).milli[static_cast<size_t>(kind)]) / kWildMilli;
    return std::min(all, all * area / static_cast<double>(rules_.rangeArea) * h.seasonFactor(tile_, kind, season));
}

int WildlifeSystem::beyond(int kind) {
    const WildTile& t = home().at(tile_);
    const size_t k = static_cast<size_t>(kind);
    return static_cast<int>(t.milli[k] / 1000) - t.on[k];
}

double WildlifeSystem::share(int kind) {
    WildlifeSystem& h = home();
    const double natural = h.nature(tile_).heads[static_cast<size_t>(kind)];
    return natural > 0.0 ? static_cast<double>(h.at(tile_).milli[static_cast<size_t>(kind)]) / kWildMilli / natural : 1.0;
}

void WildlifeSystem::moved(int kind, int heads) {
    if (active() && kind >= 0) {
        home().at(tile_).on[static_cast<size_t>(kind)] += heads;
    }
}

void WildlifeSystem::count(const std::vector<int>& onMap) {
    WildTile& t = home().at(tile_);
    for (size_t k = 0; k < facts_.size() && k < onMap.size(); ++k) {
        // The first count says who of the tile's own happens to be on the map.
        const int64_t change = t.counted ? static_cast<int64_t>(onMap[k]) - t.on[k] : 0;
        t.milli[k] = std::max<int64_t>(t.milli[k] + change * 1000, static_cast<int64_t>(onMap[k]) * 1000);
        t.on[k] = onMap[k];
    }
    t.counted = true;
}

void WildlifeSystem::mapDropped(int tile) {
    if (find(tile) != nullptr) {
        WildTile& t = at(tile);
        t.on.assign(facts_.size(), 0);
        t.counted = false;
    }
}

double WildlifeSystem::birthChance(int kind, int season) const {
    const WildKindFacts& k = facts_[static_cast<size_t>(kind)];
    const double rate = static_cast<double>(k.predator ? rules_.predatorGrowth : rules_.growth) / std::sqrt(k.bodySize);
    return std::min(1.0, 2.0 * rate * static_cast<double>(rules_.birthSeason[season]));  // half of them are females
}

// ---- The days --------------------------------------------------------------------------------------

void WildlifeSystem::step(int64_t day) {
    if (!active() || owner_ != nullptr) {
        return;
    }
    if (state_.day < 0) {
        state_.day = day;
        state_.trendDay = day;
        // The country round the colony, from here on.
        std::vector<int> ring{tile_};
        at(tile_);
        for (int r = 0; r < rules_.tilesAround && world_ != nullptr && tile_ >= 0; ++r) {
            std::vector<int> next;
            for (const int from : ring) {
                for (int dir = 0; dir < 8; ++dir) {
                    const int n = world_->neighbour(from, dir);
                    if (n >= 0 && find(n) == nullptr && !world_->tile(n).water) {
                        at(n);
                        next.push_back(n);
                    }
                }
            }
            ring = std::move(next);
        }
        return;
    }
    state_.day = std::max(state_.day, day - kWildMostDays);
    while (state_.day < day) {
        ++state_.day;
        this->day(state_.day);
    }
}

void WildlifeSystem::day(int64_t day) {
    const int season = static_cast<int>((day % kDaysPerYear) / kDaysPerSeason);
    for (WildTile& t : state_.tiles) {
        breed(t, season);
    }
    drift(season);
    if (day - state_.trendDay >= kWildTrendDays) {
        state_.trendDay = day;
        for (WildTile& t : state_.tiles) {
            t.before = t.milli;
        }
    }
    tell(day);
}

void WildlifeSystem::breed(WildTile& t, int season) {
    const Nature& n = nature(t.tile);
    const double births = static_cast<double>(rules_.birthSeason[season]);
    std::vector<double> now(facts_.size());
    for (size_t k = 0; k < facts_.size(); ++k) {
        now[k] = static_cast<double>(t.milli[k]) / kWildMilli;
    }
    // Pairs are hard to find among the last few.
    const auto meet = [&](double heads, double natural) {
        const double few = std::max(0.01, std::min(static_cast<double>(rules_.fewest), 0.15 * natural));  // rare kinds make do
        return std::clamp((heads - few) / (2.0 * few), 0.0, 1.0);
    };
    std::vector<double> next = now;
    for (size_t p = 0; p < facts_.size(); ++p) {
        if (!facts_[p].predator || now[p] <= 0.0) {
            continue;
        }
        double meat = 0.0;
        double usual = 0.0;
        for (size_t k = 0; k < facts_.size(); ++k) {
            if (eats(p, k)) {
                meat += now[k] * facts_[k].meatNutrition;
                usual += n.heads[k] * facts_[k].meatNutrition;
            }
        }
        const double food = usual > 0.0 ? std::min(1.4, meat / usual) : 1.0;
        const double rate = static_cast<double>(rules_.predatorGrowth) / std::sqrt(facts_[p].bodySize);
        const double crowd = n.heads[p] > 0.0 ? now[p] / n.heads[p] : 2.0;  // kinds that don't belong here die out
        next[p] = now[p] + rate * now[p] * (food * births * meet(now[p], n.heads[p]) - crowd);
        // Those out of sight hunt here; those on the map do their own killing.
        const double unseen = std::max(0.0, 1.0 - static_cast<double>(t.on[p]) / now[p]);
        if (meat > 0.0 && usual > 0.0 && n.heads[p] > 0.0) {
            const double hungry = now[p] * facts_[p].foodPerDay * static_cast<double>(rules_.killWaste) * unseen;
            const double finds = std::min(1.0, 2.0 * food / (1.0 + food));  // the fewer there are, the harder to find
            for (size_t k = 0; k < facts_.size(); ++k) {
                if (eats(p, k)) {
                    next[k] -= std::min(0.2 * now[k], hungry * finds * now[k] / meat);
                }
            }
        }
    }
    for (size_t k = 0; k < facts_.size(); ++k) {
        if (!facts_[k].predator && now[k] > 0.0) {
            const double rate = static_cast<double>(rules_.growth) / std::sqrt(facts_[k].bodySize);
            const double crowd = n.room[k] > 0.0 ? now[k] / n.room[k] : 2.0;
            next[k] += rate * now[k] * (births * meet(now[k], n.heads[k]) - std::min(3.0, crowd));
        }
        t.milli[k] = std::max(wildToMilli(next[k]), static_cast<int64_t>(t.on[k]) * 1000);
    }
}

void WildlifeSystem::drift(int season) {
    struct Move {
        size_t from, to;  // indexes into tiles; the size of it: the country beyond
        size_t kind;
        int64_t milli;
    };
    std::vector<Move> moves;
    const size_t beyond = state_.tiles.size();
    for (size_t i = 0; i < state_.tiles.size(); ++i) {
        const int tile = state_.tiles[i].tile;
        for (int dir = 0; dir < 8; ++dir) {
            const int other = world_ != nullptr && tile >= 0 ? world_->neighbour(tile, dir) : -1;
            const bool somewhere = world_ == nullptr || (other >= 0 && !world_->tile(other).water && world_->tile(other).hilliness != Hilliness::Impassable);
            if (!somewhere) {
                continue;
            }
            const WildTile* known = other >= 0 ? find(other) : nullptr;
            const size_t j = known != nullptr ? static_cast<size_t>(known - state_.tiles.data()) : beyond;
            if (j < beyond && j < i) {
                continue;  // each pair once
            }
            const int there = other >= 0 ? other : tile;
            const Nature& mine = nature(tile);
            const Nature& theirs = nature(there);
            for (size_t k = 0; k < facts_.size(); ++k) {
                const double a = mine.heads[k] * seasonFactor(tile, static_cast<int>(k), season);
                const double b = theirs.heads[k] * seasonFactor(there, static_cast<int>(k), season);
                if (a <= 0.0 || b <= 0.0) {
                    continue;
                }
                const double fullA = static_cast<double>(state_.tiles[i].milli[k]) / kWildMilli / a;
                const double fullB = j < beyond ? static_cast<double>(state_.tiles[j].milli[k]) / kWildMilli / b : 1.0;
                const double share = static_cast<double>(facts_[k].herdMax >= rules_.herdFrom ? rules_.driftHerd : rules_.drift);
                const double heads = share * (fullA - fullB) * std::min(a, b) / 8.0 * 2.0;
                const int64_t milli = static_cast<int64_t>(heads * kWildMilli);
                if (milli > 0) {
                    moves.push_back(Move{i, j, k, milli});
                } else if (milli < 0) {
                    moves.push_back(Move{j, i, k, -milli});
                }
            }
        }
    }
    for (const Move& m : moves) {
        int64_t heads = m.milli;
        if (m.from < beyond) {
            WildTile& t = state_.tiles[m.from];
            heads = std::clamp<int64_t>(t.milli[m.kind] - static_cast<int64_t>(t.on[m.kind]) * 1000, 0, heads);
            t.milli[m.kind] -= heads;
        }
        if (m.to < beyond) {
            state_.tiles[m.to].milli[m.kind] += heads;
        }
    }
}

// ---- News -----------------------------------------------------------------------------------------

void WildlifeSystem::news(int kind, const char* message, double amount) {
    if (events_ == nullptr) {
        return;
    }
    Event e;
    e.type = EventType::WildlifeNews;
    e.def = facts_[static_cast<size_t>(kind)].def;
    e.message = message;
    e.count = static_cast<int>(amount + 0.5);
    events_->push_back(std::move(e));
}

void WildlifeSystem::tell(int64_t day) {
    const Nature& n = nature(tile_);
    const WildTile& t = at(tile_);
    int worst = -1;
    int back = -1;
    for (size_t k = 0; k < facts_.size(); ++k) {
        if (n.heads[k] < static_cast<double>(rules_.newsMin)) {
            continue;
        }
        const double share = static_cast<double>(t.milli[k]) / kWildMilli / n.heads[k];
        const WildLevel level = levelOf(share);
        const WildLevel told = static_cast<WildLevel>(state_.told[k]);
        if (level <= WildLevel::Thin && level < told && (worst < 0 || level < levelOf(static_cast<double>(t.milli[static_cast<size_t>(worst)]) / kWildMilli / n.heads[static_cast<size_t>(worst)]))) {
            worst = static_cast<int>(k);
        } else if (told <= WildLevel::Thin && share > 0.7 && back < 0) {
            back = static_cast<int>(k);
        }
    }
    // One piece of news a day; the rest waits for tomorrow.
    if (worst >= 0) {
        const size_t k = static_cast<size_t>(worst);
        const double heads = static_cast<double>(t.milli[k]) / kWildMilli;
        const WildLevel level = levelOf(heads / n.heads[k]);
        state_.told[k] = static_cast<uint8_t>(level);
        news(worst, level == WildLevel::Gone ? "gone" : (level == WildLevel::NearlyGone ? "nearly gone" : "few left"), heads);
        return;
    }
    if (back >= 0) {
        const size_t k = static_cast<size_t>(back);
        state_.told[k] = static_cast<uint8_t>(WildLevel::Steady);
        news(back, "back", static_cast<double>(t.milli[k]) / kWildMilli);
        return;
    }
    // The herds move with the seasons.
    if (day % kDaysPerSeason != 0) {
        return;
    }
    const int season = static_cast<int>((day % kDaysPerYear) / kDaysPerSeason);
    int most = -1;
    double change = 0.0;
    for (size_t k = 0; k < facts_.size(); ++k) {
        if (n.heads[k] < static_cast<double>(rules_.newsMin) || t.milli[k] < 1000 * rules_.newsMin) {
            continue;
        }
        const double by = seasonFactor(tile_, static_cast<int>(k), season) - seasonFactor(tile_, static_cast<int>(k), (season + 3) % 4);
        if (std::abs(by) > 0.15 && (most < 0 || n.heads[k] > n.heads[static_cast<size_t>(most)])) {
            most = static_cast<int>(k);
            change = by;
        }
    }
    if (most >= 0) {
        news(most, change > 0.0 ? "herds coming" : "herds going", static_cast<double>(t.milli[static_cast<size_t>(most)]) / kWildMilli);
    }
}

// ---- Questions ------------------------------------------------------------------------------------

std::vector<WildRow> WildlifeSystem::rows() const {
    std::vector<WildRow> out;
    const WildTile* t = home().find(tile_);
    if (!active() || t == nullptr) {
        return out;
    }
    const WildlifeSystem& h = home();
    const auto known = h.natures_.find(h.biomeOf(tile_));
    if (known == h.natures_.end()) {
        return out;
    }
    for (size_t k = 0; k < facts_.size(); ++k) {
        const double natural = known->second.heads[k];
        if (natural < 0.5 && t->milli[k] < 500) {
            continue;
        }
        WildRow r;
        r.def = facts_[k].def;
        r.heads = static_cast<double>(t->milli[k]) / kWildMilli;
        r.share = natural >= 0.5 ? r.heads / natural : 1.0;
        r.level = levelOf(r.share);
        r.onMap = t->on[k];
        const double was = static_cast<double>(t->before[k]) / kWildMilli;
        r.trend = r.heads > was * 1.04 + 0.5 ? 1 : (r.heads < was * 0.96 - 0.5 ? -1 : 0);
        out.push_back(r);
    }
    std::sort(out.begin(), out.end(), [](const WildRow& a, const WildRow& b) { return a.heads != b.heads ? a.heads > b.heads : a.def.value < b.def.value; });
    return out;
}

double WildlifeSystem::heads(int tile, int kind) { return static_cast<double>(home().at(tile).milli[static_cast<size_t>(kind)]) / kWildMilli; }

void WildlifeSystem::setHeads(int tile, int kind, double heads) { home().at(tile).milli[static_cast<size_t>(kind)] = wildToMilli(heads); }

double WildlifeSystem::naturalHeads(int tile, int kind) { return home().nature(tile).heads[static_cast<size_t>(kind)]; }

// ---- Saving ---------------------------------------------------------------------------------------

bool WildlifeSystem::restore(WildSaved state, std::string& error) {
    if (state.kinds.empty()) {
        return true;  // from before there was one: it starts as nature has it
    }
    // The kinds may have changed since: each number goes to the kind of its name.
    std::vector<int> into(state.kinds.size(), -1);
    for (size_t i = 0; i < state.kinds.size(); ++i) {
        into[i] = kindIndex(defs_.idOf("Things", state.kinds[i]));
    }
    WildSaved out;
    out.kinds = state_.kinds;
    out.told = state_.told;
    out.day = state.day;
    out.trendDay = state.trendDay;
    if (state.told.size() != into.size()) {
        error = "the save's wildlife numbers don't match its kinds";
        return false;
    }
    for (size_t i = 0; i < into.size(); ++i) {
        if (into[i] >= 0) {
            out.told[static_cast<size_t>(into[i])] = std::min(state.told[i], static_cast<uint8_t>(WildLevel::Plenty));
        }
    }
    int last = -2;
    for (WildTile& t : state.tiles) {
        if (t.milli.size() != into.size() || t.on.size() != into.size() || t.before.size() != into.size() || t.tile <= last ||
            (t.tile >= 0 && world_ != nullptr && t.tile >= world_->tileCount())) {
            error = "the save's wildlife numbers are damaged";
            return false;
        }
        last = t.tile;
        WildTile made;
        made.tile = t.tile;
        made.counted = t.counted;
        for (const double heads : nature(t.tile).heads) {
            made.milli.push_back(wildToMilli(heads));
        }
        made.before = made.milli;
        made.on.assign(facts_.size(), 0);
        for (size_t i = 0; i < into.size(); ++i) {
            if (into[i] >= 0) {
                made.milli[static_cast<size_t>(into[i])] = std::max<int64_t>(0, t.milli[i]);
                made.on[static_cast<size_t>(into[i])] = std::max(0, t.on[i]);
                made.before[static_cast<size_t>(into[i])] = std::max<int64_t>(0, t.before[i]);
            }
        }
        out.tiles.push_back(std::move(made));
    }
    state_ = std::move(out);
    return true;
}

void WildlifeSystem::hashState(StateHasher& h) const {
    if (!active() || state_.tiles.empty()) {
        return;
    }
    h.add(state_.day);
    h.add(state_.trendDay);
    for (const WildTile& t : state_.tiles) {
        h.add(t.tile);
        h.add(t.counted);
        for (size_t k = 0; k < t.milli.size(); ++k) {
            h.add(t.milli[k]);
            h.add(t.on[k]);
            h.add(t.before[k]);
        }
    }
    for (const uint8_t told : state_.told) {
        h.add(static_cast<int>(told));
    }
}

}  // namespace colony
