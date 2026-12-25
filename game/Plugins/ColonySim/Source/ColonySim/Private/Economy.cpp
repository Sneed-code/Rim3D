// The living economy (docs/design/economy.md): what towns make and use, what they send each other, and their prices.
#include "ColonySim/Economy.h"

#include "ColonySim/Clock.h"
#include "ColonySim/Defs.h"
#include "ColonySim/Hash.h"
#include "ColonySim/Oil.h"
#include "ColonySim/Random.h"
#include "ColonySim/World.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <functional>
#include <numeric>
#include <queue>

namespace colony {

namespace {

constexpr float kEconomyPushFades = 0.9f;   // a day
constexpr float kEconomyPushSeen = 0.05f;   // a push smaller than this explains nothing
constexpr float kEconomyNewsReach = 16.0f;  // tiles round the colony whose troubles are heard of
constexpr int kEconomyOrbitWave = 20;       // days the ships' luck holds

bool economyHas(const std::vector<std::string>& list, const std::string& word) {
    return std::find(list.begin(), list.end(), word) != list.end();
}

std::vector<std::string> economyTexts(const Def& def, const std::string& path) {
    std::vector<std::string> out;
    for (size_t i = 0; i < def.count(path.c_str()); ++i) {
        out.push_back(def.textAt(path.c_str(), i));
    }
    return out;
}

std::map<std::string, float> economyTable(const Def& def, const std::string& path) {
    std::map<std::string, float> out;
    for (const std::string& key : def.keys(path.c_str())) {
        out[key] = static_cast<float>(def.number((path + "." + key).c_str(), 1.0));
    }
    return out;
}

// One of the rules' numbers for a tag or a tech level; 1 without one.
float economyOf(const std::map<std::string, float>& table, const std::string& key) {
    const auto it = table.find(key);
    return it != table.end() ? it->second : 1.0f;
}

EconomyRules::Trouble economyTrouble(const Def& def, const std::string& at, const std::vector<EconomyRules::Good>& goods) {
    EconomyRules::Trouble t;
    t.id = def.text((at + ".id").c_str());
    t.perTownYear = static_cast<float>(def.number((at + ".perTownYear").c_str(), 0.0));
    t.only = def.text((at + ".only").c_str());
    t.daysMin = static_cast<int>(def.number((at + ".days.0").c_str(), 5.0));
    t.daysMax = std::max(t.daysMin, static_cast<int>(def.number((at + ".days.1").c_str(), 10.0)));
    for (const EconomyRules::Good& g : goods) {
        t.makes.push_back(static_cast<float>(def.number((at + ".makes." + g.id).c_str(), 1.0)));
        t.uses.push_back(static_cast<float>(def.number((at + ".uses." + g.id).c_str(), 1.0)));
    }
    t.news = def.text((at + ".news").c_str());
    t.why = def.text((at + ".why").c_str());
    return t;
}

void economyReplace(std::string& text, const std::string& slot, const std::string& word) {
    for (size_t from = text.find(slot); from != std::string::npos; from = text.find(slot, from + word.size())) {
        text.replace(from, slot.size(), word);
    }
}

bool economyOneLine(const World& world, int a, int b) {
    return std::any_of(world.railLines().begin(), world.railLines().end(), [&](const std::vector<int>& line) {
        return std::find(line.begin(), line.end(), a) != line.end() && std::find(line.begin(), line.end(), b) != line.end();
    });
}

}  // namespace

std::vector<std::string> tradeWords(const Def& def) {
    std::vector<std::string> words;
    for (size_t i = 0; i < def.count("thingCategories"); ++i) {
        words.push_back(def.textAt("thingCategories", i));
    }
    if (economyHas(words, "FoodRaw") || economyHas(words, "PreparedFood")) {
        words.push_back("Foods");
    }
    if (economyHas(words, "Leathers")) {
        words.push_back("Textiles");
    }
    if (economyHas(words, "BodyPartsArtificial")) {
        words.push_back("Bionics");
    }
    if (def.has("apparel")) {
        words.push_back("Apparel");
    }
    if (def.has("equipmentType") || def.has("tools") || def.has("verbs")) {
        words.push_back("Weapons");
    }
    if (def.has("stuffProps")) {
        words.push_back("Stuff");
        for (size_t i = 0; i < def.count("stuffProps.categories"); ++i) {
            const std::string category = def.textAt("stuffProps.categories", i);
            if (category == "Metallic") {
                words.push_back("Metals");
            } else if (category == "Fabric" || category == "Leathery") {
                words.push_back("Textiles");
            }
        }
    }
    if (def.defName() == "ComponentSpacer") {
        words.push_back("AdvancedComponents");
    }
    std::sort(words.begin(), words.end());
    words.erase(std::unique(words.begin(), words.end()), words.end());
    return words;
}

EconomyRules EconomyRules::read(const DefDatabase& defs) {
    EconomyRules r;
    const Def* def = defs.find("Rules", "EconomyRules");
    if (def == nullptr) {
        return r;
    }
    const auto number = [&](const std::string& path, double fallback) { return static_cast<float>(def->number(path.c_str(), fallback)); };
    const auto whole = [&](const std::string& path, int fallback) { return static_cast<int>(def->number(path.c_str(), fallback)); };
    for (size_t i = 0; i < def->count("price"); ++i) {
        const std::string at = "price." + std::to_string(i);
        r.price.emplace_back(number(at + ".0", 0.0), number(at + ".1", 1.0));
    }
    r.arrowFrom = number("arrowFrom", r.arrowFrom);
    r.madeShare = number("madeShare", r.madeShare);
    r.leastMade = number("leastMade", r.leastMade);
    r.keepsUpTo = number("keepsUpTo", r.keepsUpTo);
    r.spoils = number("spoils", r.spoils);
    r.makeByPrice = number("makeByPrice", r.makeByPrice);
    r.useByPrice = number("useByPrice", r.useByPrice);
    r.stretchedBelow = number("stretchedBelow", r.stretchedBelow);
    r.warmupDays = whole("warmupDays", r.warmupDays);
    r.townSize = economyTable(*def, "townSize");
    r.citySize = number("citySize", r.citySize);
    r.portSize = number("portSize", r.portSize);
    r.stopSize = number("stopSize", r.stopSize);
    r.sizeSpread = number("sizeSpread", r.sizeSpread);
    r.makeSpread = number("makeSpread", r.makeSpread);
    r.everyDays = std::max(1, whole("freight.everyDays", r.everyDays));
    r.wagonLoad = number("freight.wagonLoad", r.wagonLoad);
    r.trainLoad = number("freight.trainLoad", r.trainLoad);
    r.goodsPerTrip = std::max(1, whole("freight.goodsPerTrip", r.goodsPerTrip));
    r.partners = whole("freight.partners", r.partners);
    r.tilesPerDay = std::max(0.5f, number("freight.tilesPerDay", r.tilesPerDay));
    r.roadTilesPerDay = std::max(0.5f, number("freight.roadTilesPerDay", r.roadTilesPerDay));
    r.costPerDay = number("freight.costPerDay", r.costPerDay);
    r.leastGap = number("freight.leastGap", r.leastGap);
    r.mostOfStock = number("freight.mostOfStock", r.mostOfStock);
    r.robbedChance = number("freight.robbedChance", r.robbedChance);
    r.trainDays = std::max(1, whole("freight.trainDays", r.trainDays));
    r.orbitSize = number("orbit.size", r.orbitSize);
    for (size_t i = 0; i < def->count("goods"); ++i) {
        const std::string at = "goods." + std::to_string(i);
        Good g;
        g.id = def->text((at + ".id").c_str());
        g.label = def->text((at + ".label").c_str());
        g.uses = number(at + ".uses", 50.0);
        g.days = number(at + ".days", 30.0);
        g.words = economyTexts(*def, at + ".words");
        g.prefixes = economyTexts(*def, at + ".prefix");
        g.things = economyTexts(*def, at + ".things");
        g.mustHave = def->flag((at + ".mustHave").c_str());
        g.leastMade = number(at + ".leastMade", static_cast<double>(r.leastMade));
        g.rest = def->flag((at + ".rest").c_str());
        for (size_t s = 0; s < 4; ++s) {
            g.season[s] = number(at + ".season." + std::to_string(s), 1.0);
        }
        g.madeBy = economyTable(*def, at + ".madeBy");
        g.usedBy = economyTable(*def, at + ".usedBy");
        r.goods.push_back(std::move(g));
    }
    r.raidsPerTownYear = number("raids.perTownYear", r.raidsPerTownYear);
    r.raidReach = number("raids.reachTiles", r.raidReach);
    r.raidTakes = number("raids.takes", r.raidTakes);
    r.raidGoods = whole("raids.goods", r.raidGoods);
    for (size_t i = 0; i < def->count("raids.by"); ++i) {
        r.raiders.push_back(def->text(("raids.by." + std::to_string(i) + ".faction").c_str()));
    }
    r.raid = economyTrouble(*def, "raids", r.goods);
    r.raid.makes.assign(r.goods.size(), number("raids.makes", 1.0));
    for (size_t i = 0; i < def->count("troubles"); ++i) {
        r.troubles.push_back(economyTrouble(*def, "troubles." + std::to_string(i), r.goods));
    }
    for (const std::string& key : def->keys("why")) {
        r.why[key] = def->text(("why." + key).c_str());
    }
    r.present = !r.goods.empty() && r.price.size() >= 2;
    return r;
}

Economy::Economy(const World& world, const DefDatabase& defs, uint64_t seed, int64_t day)
    : world_(world), defs_(defs), seed_(splitMix64(seed ^ 0x65636F6E6F6D79ULL)), rules_(EconomyRules::read(defs)) {
    if (!rules_.present) {
        return;
    }
    area_.push_back(0.0f);
    for (size_t i = 1; i < rules_.price.size(); ++i) {
        const auto& a = rules_.price[i - 1];
        const auto& b = rules_.price[i];
        area_.push_back(area_.back() + (b.first - a.first) * (a.second + b.second) * 0.5f);
    }
    const size_t goods = rules_.goods.size();

    // Who is joined to whom by road.
    std::vector<int> land(static_cast<size_t>(world.tileCount()));
    std::iota(land.begin(), land.end(), 0);
    const auto rootOf = [&land](int t) {
        while (land[static_cast<size_t>(t)] != t) {
            land[static_cast<size_t>(t)] = land[static_cast<size_t>(land[static_cast<size_t>(t)])];
            t = land[static_cast<size_t>(t)];
        }
        return t;
    };
    for (const WorldRoad& road : world.roads()) {
        land[static_cast<size_t>(rootOf(road.tileA))] = rootOf(road.tileB);
    }

    for (size_t i = 0; i < world.settlements().size(); ++i) {
        const WorldSettlement& s = world.settlements()[i];
        const Def* faction = defs.find("Factions", s.faction);
        if (faction == nullptr || !faction->flag("canTrade")) {
            continue;
        }
        const WorldTile& tile = world.tile(s.tile);
        TownFacts t;
        t.settlement = static_cast<int>(i);
        t.tile = s.tile;
        const std::string tech = faction->text("techLevel");
        t.tags.push_back(tech);
        t.size = economyOf(rules_.townSize, tech);
        for (int d = 0; d < 8; ++d) {
            const int n = world.neighbour(s.tile, d);
            if (n >= 0 && world.tile(n).water && !economyHas(t.tags, "coast")) {
                t.tags.push_back("coast");
            }
        }
        if (tile.river != RiverSize::None) {
            t.tags.push_back("river");
        }
        if (tile.hilliness == Hilliness::LargeHills || tile.hilliness == Hilliness::Mountainous) {
            t.tags.push_back("mountain");
        }
        if (world.biomeName(tile).find("orest") != std::string::npos) {
            t.tags.push_back("forest");
        }
        if (tile.rainfall < 500.0f) {
            t.tags.push_back("dry");
        }
        if (tile.temperature >= 22.0f) {
            t.tags.push_back("warm");
        } else if (tile.temperature < 6.0f) {
            t.tags.push_back("cold");
        }
        t.cold = std::clamp((18.0f - tile.temperature) / 15.0f, 0.0f, 1.0f);
        if (oilFieldOnTile(world, defs, s.tile)) {
            t.tags.push_back("oil");
        }
        for (const WorldRailStop& stop : world.railStops()) {
            if (stop.tile != s.tile) {
                continue;
            }
            t.tags.push_back("rail");
            if (stop.port) {
                t.tags.push_back("port");
            }
            if (stop.city) {
                t.tags.push_back("city");
            }
        }
        if (s.tile == world.cityTile() && !economyHas(t.tags, "city")) {
            t.tags.push_back("city");
        }
        if (economyHas(t.tags, "city")) {
            t.size = rules_.citySize;
        } else if (economyHas(t.tags, "port")) {
            t.size *= rules_.portSize;
        } else if (economyHas(t.tags, "rail")) {
            t.size *= rules_.stopSize;
        }
        Rng rng(splitMix64(seed_ ^ static_cast<uint64_t>(s.tile)));
        if (!economyHas(t.tags, "city")) {
            t.size *= rng.range(1.0f - rules_.sizeSpread, 1.0f + rules_.sizeSpread);
        }
        for (const EconomyRules::Good& g : rules_.goods) {
            float makes = g.uses * t.size * rng.range(1.0f - rules_.makeSpread, 1.0f + rules_.makeSpread);
            float uses = g.uses * t.size;
            for (const std::string& tag : t.tags) {
                makes *= economyOf(g.madeBy, tag);
                uses *= economyOf(g.usedBy, tag);
            }
            t.makes.push_back(makes);
            t.uses.push_back(uses);
        }
        towns_.push_back(std::move(t));
    }
    // All of them together make about what they use, so the world neither fills up nor runs dry.
    for (size_t g = 0; g < goods; ++g) {
        float made = 0.0f;
        float used = 0.0f;
        for (const TownFacts& t : towns_) {
            made += t.makes[g];
            used += t.uses[g];
        }
        for (TownFacts& t : towns_) {
            t.makes[g] = std::max(t.makes[g] * (made > 0.0f ? rules_.madeShare * used / made : 0.0f), rules_.goods[g].leastMade * t.uses[g]);
        }
    }
    for (size_t i = 0; i < towns_.size(); ++i) {
        std::vector<std::pair<float, int>> near;
        const bool rail = economyHas(towns_[i].tags, "rail");
        for (size_t j = 0; j < towns_.size(); ++j) {
            if (j == i) {
                continue;
            }
            // Trains don't change lines: towns on two branches trade by road, or through the city.
            if (rail && economyHas(towns_[j].tags, "rail") && economyOneLine(world_, towns_[i].tile, towns_[j].tile)) {
                towns_[i].partners.push_back(Partner{static_cast<int>(j), rules_.trainDays, true});
            } else {
                near.emplace_back(distance(towns_[i].tile, towns_[j].tile), static_cast<int>(j));
            }
        }
        std::sort(near.begin(), near.end());
        for (size_t n = 0; n < near.size() && n < static_cast<size_t>(std::max(0, rules_.partners)); ++n) {
            const TownFacts& other = towns_[static_cast<size_t>(near[n].second)];
            const bool road = rootOf(towns_[i].tile) == rootOf(other.tile);
            const int days = 1 + static_cast<int>(near[n].first / (road ? rules_.roadTilesPerDay : rules_.tilesPerDay));
            towns_[i].partners.push_back(Partner{near[n].second, days, false});
        }
    }
    TownFacts ships;
    ships.size = rules_.orbitSize;
    for (const EconomyRules::Good& g : rules_.goods) {
        ships.makes.push_back(g.uses * ships.size);
        ships.uses.push_back(g.uses * ships.size);
    }
    towns_.push_back(std::move(ships));

    for (size_t i = 0; i < towns_.size(); ++i) {
        EconomyTown town;
        town.tile = towns_[i].tile;
        town.shelves.resize(goods);
        for (size_t g = 0; g < goods; ++g) {
            town.shelves[g].stock = usual(static_cast<int>(i), static_cast<int>(g));
        }
        state_.towns.push_back(std::move(town));
    }
    for (int64_t d = day - rules_.warmupDays; d <= day; ++d) {
        oneDay(d, false);
    }
    state_.day = day;
    telling_ = true;
}

float Economy::distance(int tileA, int tileB) const {
    int dx = std::abs(world_.tileX(tileA) - world_.tileX(tileB));
    dx = std::min(dx, world_.width() - dx);
    const int dy = world_.tileY(tileA) - world_.tileY(tileB);
    return std::sqrt(static_cast<float>(dx * dx + dy * dy));
}

float Economy::usual(int town, int good) const {
    return std::max(1.0f, towns_[static_cast<size_t>(town)].uses[static_cast<size_t>(good)] * rules_.goods[static_cast<size_t>(good)].days);
}

float Economy::fill(int town, int good) const {
    return state_.towns[static_cast<size_t>(town)].shelves[static_cast<size_t>(good)].stock / usual(town, good);
}

float Economy::curve(float at) const {
    if (at <= rules_.price.front().first) {
        return rules_.price.front().second;
    }
    for (size_t i = 1; i < rules_.price.size(); ++i) {
        const auto& a = rules_.price[i - 1];
        const auto& b = rules_.price[i];
        if (at <= b.first) {
            return a.second + (b.second - a.second) * (at - a.first) / (b.first - a.first);
        }
    }
    return rules_.price.back().second;
}

float Economy::curveArea(float at) const {
    if (at <= rules_.price.front().first) {
        return (at - rules_.price.front().first) * rules_.price.front().second;
    }
    for (size_t i = 1; i < rules_.price.size(); ++i) {
        const auto& a = rules_.price[i - 1];
        if (at <= rules_.price[i].first) {
            return area_[i - 1] + (at - a.first) * (a.second + curve(at)) * 0.5f;
        }
    }
    return area_.back() + (at - rules_.price.back().first) * rules_.price.back().second;
}

float Economy::plain(int town, int good) const {
    return curve(fill(town, good));
}

float Economy::factor(int town, int good) const {
    return factorOver(town, good, 0.0f, 0.0f);
}

float Economy::factorOver(int town, int good, float before, float into) const {
    if (!open(town) || good < 0 || good >= static_cast<int>(rules_.goods.size())) {
        return 1.0f;
    }
    const float all = usual(town, good);
    const float from = fill(town, good) + before / all;
    const float step = into / all;
    // A small deal moves nothing worth working out.
    const float mean = std::abs(step) < 0.002f ? curve(from + step * 0.5f) : (curveArea(from + step) - curveArea(from)) / step;
    const float swing = swing_ ? std::max(0.0f, swing_()) : 1.0f;
    return std::max(0.05f, 1.0f + (mean - 1.0f) * swing);
}

int Economy::arrow(int town, int good) const {
    const float f = factor(town, good);
    return f >= 1.0f + rules_.arrowFrom ? 1 : f <= 1.0f - rules_.arrowFrom ? -1 : 0;
}

int Economy::townAt(int tile) const {
    for (int i = 0; tile >= 0 && i < orbit(); ++i) {
        if (towns_[static_cast<size_t>(i)].tile == tile) {
            return open(i) ? i : kNoTown;
        }
    }
    return kNoTown;
}

int Economy::townOf(const std::string& faction, int nearTile) const {
    int best = kNoTown;
    float bestScore = 0.0f;
    for (int i = 0; nearTile >= 0 && i < orbit(); ++i) {
        const TownFacts& t = towns_[static_cast<size_t>(i)];
        if (!open(i)) {
            continue;
        }
        const bool own = world_.settlements()[static_cast<size_t>(t.settlement)].faction == faction;
        const float score = distance(t.tile, nearTile) + (own ? 0.0f : 10000.0f);
        if (best == kNoTown || score < bestScore) {
            best = i;
            bestScore = score;
        }
    }
    return best;
}

std::string Economy::townName(int town) const {
    if (town < 0 || town >= orbit()) {
        return "the ships overhead";
    }
    return world_.settlements()[static_cast<size_t>(towns_[static_cast<size_t>(town)].settlement)].name;
}

int Economy::goodOf(const Def& thing) const {
    const std::string& name = thing.defName();
    const auto known = goodOf_.find(name);
    if (known != goodOf_.end()) {
        return known->second;
    }
    const std::vector<std::string> words = tradeWords(thing);
    int found = -1;
    // Its own name counts before the words it is sorted by.
    for (size_t g = 0; g < rules_.goods.size() && found < 0; ++g) {
        if (economyHas(rules_.goods[g].things, name)) {
            found = static_cast<int>(g);
        }
    }
    for (size_t g = 0; g < rules_.goods.size() && found < 0; ++g) {
        const EconomyRules::Good& good = rules_.goods[g];
        const bool prefixed = std::any_of(good.prefixes.begin(), good.prefixes.end(), [&](const std::string& p) { return name.compare(0, p.size(), p) == 0; });
        if (prefixed || std::any_of(words.begin(), words.end(), [&](const std::string& w) { return economyHas(good.words, w); })) {
            found = static_cast<int>(g);
        }
    }
    for (size_t g = 0; g < rules_.goods.size() && found < 0; ++g) {
        if (rules_.goods[g].rest) {
            found = static_cast<int>(g);
        }
    }
    goodOf_[name] = found;
    return found;
}

void Economy::push(int town, int good, float amount, PriceCause cause, int from) {
    EconomyShelf& shelf = state_.towns[static_cast<size_t>(town)].shelves[static_cast<size_t>(good)];
    shelf.stock = std::max(0.0f, shelf.stock + amount);
    const float share = amount / usual(town, good);
    if (shelf.cause == cause && shelf.from == from && (shelf.push > 0.0f) == (share > 0.0f)) {
        shelf.push += share;
    } else if (std::abs(share) >= std::abs(shelf.push)) {
        shelf.push = share;
        shelf.cause = cause;
        shelf.from = from;
    }
}

void Economy::dealt(int town, int good, float into) {
    if (open(town) && good >= 0 && good < static_cast<int>(rules_.goods.size()) && into != 0.0f) {
        push(town, good, into, into > 0.0f ? PriceCause::YouSold : PriceCause::YouBought, -1);
    }
}

float Economy::seasonOf(int town, int good, int64_t day) const {
    const int64_t ofYear = ((day % kDaysPerYear) + kDaysPerYear) % kDaysPerYear;
    const float now = rules_.goods[static_cast<size_t>(good)].season[static_cast<size_t>(ofYear / kDaysPerSeason)];
    return 1.0f + (now - 1.0f) * towns_[static_cast<size_t>(town)].cold;
}

std::string Economy::words(const std::string& text, int town, int by) const {
    std::string out = text;
    economyReplace(out, "{town}", townName(town));
    if (by >= 0) {
        const Def* def = defs_.find("Rules", "EconomyRules");
        economyReplace(out, "{by}", def != nullptr ? def->text(("raids.by." + std::to_string(by) + ".called").c_str()) : std::string());
    }
    return out;
}

void Economy::tell(int64_t day, std::string text) {
    if (!telling_ || text.empty()) {
        return;
    }
    if (text[0] >= 'a' && text[0] <= 'z') {
        text[0] = static_cast<char>(text[0] - 'a' + 'A');
    }
    state_.news.push_back(EconomyNews{day, std::move(text)});
    if (state_.news.size() > kEconomyNews) {
        state_.news.erase(state_.news.begin());
    }
}

void Economy::step(int64_t day, const std::vector<int>& razed, bool railShut) {
    if (!rules_.present) {
        return;
    }
    railShut_ = railShut;
    razed_ = razed;
    for (size_t i = 0; i < state_.towns.size(); ++i) {
        EconomyTown& t = state_.towns[i];
        if (!t.gone && t.tile >= 0 && std::binary_search(razed.begin(), razed.end(), t.tile)) {
            t.gone = true;
        }
    }
    while (state_.day < day) {
        ++state_.day;
        oneDay(state_.day, railShut);
    }
}

void Economy::oneDay(int64_t day, bool railShut) {
    state_.troubles.erase(std::remove_if(state_.troubles.begin(), state_.troubles.end(),
                                         [&](const EconomyTrouble& t) { return t.until <= day || !open(t.town); }),
                          state_.troubles.end());
    arrive(day);
    startTroubles(day);
    produce(day);
    send(day, railShut);
}

void Economy::startTroubles(int64_t day) {
    Rng rng(splitMix64(seed_ ^ (static_cast<uint64_t>(day) * 2 + 1)));
    for (int i = 0; i < orbit(); ++i) {
        const TownFacts& t = towns_[static_cast<size_t>(i)];
        const float roll = rng.unit();  // one roll a town a day, so that what happens in one changes nothing in the others
        const uint64_t more = rng.next();
        if (!open(i) || std::any_of(state_.troubles.begin(), state_.troubles.end(), [i](const EconomyTrouble& x) { return x.town == i; })) {
            continue;
        }
        Rng own(splitMix64(more ^ seed_));
        const bool heard = distance(t.tile, world_.startTile() >= 0 ? world_.startTile() : t.tile) <= kEconomyNewsReach || economyHas(t.tags, "city");
        float upTo = rules_.raidsPerTownYear / static_cast<float>(kDaysPerYear);
        if (roll < upTo) {
            // The nearest robbers' camp in reach that the colony hasn't razed.
            int by = -1;
            float best = rules_.raidReach;
            for (size_t s = 0; s < world_.settlements().size(); ++s) {
                const WorldSettlement& camp = world_.settlements()[s];
                const auto who = std::find(rules_.raiders.begin(), rules_.raiders.end(), camp.faction);
                if (who == rules_.raiders.end() || camp.faction == world_.settlements()[static_cast<size_t>(t.settlement)].faction) {
                    continue;
                }
                const bool gone = std::binary_search(razed_.begin(), razed_.end(), camp.tile);
                const float d = distance(camp.tile, t.tile);
                if (!gone && d < best) {
                    best = d;
                    by = static_cast<int>(who - rules_.raiders.begin());
                }
            }
            if (by < 0) {
                continue;
            }
            for (int n = 0; n < rules_.raidGoods; ++n) {
                const int g = static_cast<int>(own.below(static_cast<uint32_t>(rules_.goods.size())));
                push(i, g, -rules_.raidTakes * state_.towns[static_cast<size_t>(i)].shelves[static_cast<size_t>(g)].stock, PriceCause::Raided, by);
            }
            const int days = rules_.raid.daysMin + static_cast<int>(own.below(static_cast<uint32_t>(rules_.raid.daysMax - rules_.raid.daysMin + 1)));
            state_.troubles.push_back(EconomyTrouble{i, -1, by, day + days});
            if (heard) {
                tell(day, words(rules_.raid.news, i, by));
            }
            continue;
        }
        for (size_t k = 0; k < rules_.troubles.size(); ++k) {
            const EconomyRules::Trouble& kind = rules_.troubles[k];
            if (!kind.only.empty() && !economyHas(t.tags, kind.only)) {
                continue;
            }
            upTo += kind.perTownYear / static_cast<float>(kDaysPerYear);
            if (roll < upTo) {
                const int days = kind.daysMin + static_cast<int>(own.below(static_cast<uint32_t>(kind.daysMax - kind.daysMin + 1)));
                state_.troubles.push_back(EconomyTrouble{i, static_cast<int32_t>(k), -1, day + days});
                if (heard) {
                    tell(day, words(kind.news, i, -1));
                }
                break;
            }
        }
    }
}

void Economy::produce(int64_t day) {
    const size_t goods = rules_.goods.size();
    std::vector<const EconomyRules::Trouble*> trouble(towns_.size(), nullptr);
    for (const EconomyTrouble& t : state_.troubles) {
        trouble[static_cast<size_t>(t.town)] = t.kind < 0 ? &rules_.raid : &rules_.troubles[static_cast<size_t>(t.kind)];
    }
    for (size_t i = 0; i < towns_.size(); ++i) {
        EconomyTown& town = state_.towns[i];
        if (town.gone) {
            continue;
        }
        const bool ships = town.tile < 0;
        for (size_t g = 0; g < goods; ++g) {
            EconomyShelf& shelf = town.shelves[g];
            const float dear = plain(static_cast<int>(i), static_cast<int>(g)) - 1.0f;
            float makes = towns_[i].makes[g] * seasonOf(static_cast<int>(i), static_cast<int>(g), day) * std::clamp(1.0f + rules_.makeByPrice * dear, 0.3f, 1.9f);
            float uses = towns_[i].uses[g] * std::clamp(1.0f - rules_.useByPrice * dear, 0.25f, 1.4f);
            if (trouble[i] != nullptr) {
                makes *= trouble[i]->makes[g];
                uses *= trouble[i]->uses[g];
            }
            if (const float left = fill(static_cast<int>(i), static_cast<int>(g)); left < rules_.stretchedBelow && !rules_.goods[g].mustHave) {
                uses *= left / rules_.stretchedBelow;
            }
            if (ships) {  // what the ships could get hold of comes and goes
                Rng luck(splitMix64(seed_ ^ (static_cast<uint64_t>(day + 100000) / kEconomyOrbitWave * 64 + g)), 3);
                makes *= luck.range(0.5f, 1.5f);
            }
            shelf.stock = std::max(0.0f, shelf.stock + makes - uses);
            if (const float over = shelf.stock - rules_.keepsUpTo * usual(static_cast<int>(i), static_cast<int>(g)); over > 0.0f) {
                shelf.stock -= over * rules_.spoils;
            }
            shelf.push *= kEconomyPushFades;
        }
    }
}

void Economy::arrive(int64_t day) {
    std::vector<EconomyFreight> still;
    for (EconomyFreight& f : state_.freight) {
        if (f.arrives > day || f.held >= 0) {
            still.push_back(std::move(f));
            continue;
        }
        takeIn(f);
    }
    state_.freight = std::move(still);
}

void Economy::send(int64_t day, bool railShut) {
    const size_t goods = rules_.goods.size();
    Rng rng(splitMix64(seed_ ^ (static_cast<uint64_t>(day) * 2)));
    // Counting what is on its way already, or everybody would send to the same poor town.
    std::vector<float> coming(towns_.size() * goods, 0.0f);
    for (const EconomyFreight& f : state_.freight) {
        for (const auto& [good, amount] : f.goods) {
            coming[static_cast<size_t>(f.to) * goods + static_cast<size_t>(good)] += amount;
        }
    }
    struct Load {
        float worth = 0.0f;
        int good = 0;
        float amount = 0.0f;
    };
    for (int i = 0; i < orbit(); ++i) {
        const TownFacts& t = towns_[static_cast<size_t>(i)];
        const float luck = rng.unit();
        if (!open(i)) {
            continue;
        }
        const bool wagons = (day + i) % rules_.everyDays == 0;
        for (const bool train : {true, false}) {
            if (train ? railShut : !wagons) {
                continue;
            }
            const float room = train ? rules_.trainLoad : rules_.wagonLoad * std::max(1.0f, t.size);
            std::vector<Load> best;
            const Partner* where = nullptr;
            float bestWorth = 0.0f;
            for (const Partner& p : t.partners) {
                if (p.train != train || !open(p.town)) {
                    continue;
                }
                std::vector<Load> loads;
                for (size_t g = 0; g < goods; ++g) {
                    const float all = usual(p.town, static_cast<int>(g));
                    const float there = curve(fill(p.town, static_cast<int>(g)) + coming[static_cast<size_t>(p.town) * goods + g] / all);
                    const float gap = there - plain(i, static_cast<int>(g)) - rules_.costPerDay * static_cast<float>(p.days);
                    if (gap < rules_.leastGap) {
                        continue;
                    }
                    const float stock = state_.towns[static_cast<size_t>(i)].shelves[g].stock;
                    const float amount = std::min({room / static_cast<float>(rules_.goodsPerTrip), stock * rules_.mostOfStock, gap * 0.5f * all});
                    loads.push_back(Load{gap * amount, static_cast<int>(g), amount});
                }
                std::sort(loads.begin(), loads.end(), [](const Load& a, const Load& b) { return a.worth != b.worth ? a.worth > b.worth : a.good < b.good; });
                if (loads.size() > static_cast<size_t>(rules_.goodsPerTrip)) {
                    loads.resize(static_cast<size_t>(rules_.goodsPerTrip));
                }
                float worth = 0.0f;
                for (const Load& l : loads) {
                    worth += l.worth;
                }
                if (worth > bestWorth) {
                    bestWorth = worth;
                    best = std::move(loads);
                    where = &p;
                }
            }
            if (where == nullptr) {
                continue;
            }
            const bool robbed = !train && luck < rules_.robbedChance;
            EconomyFreight f;
            f.from = i;
            f.to = where->town;
            f.train = train;
            f.arrives = day + where->days;
            f.left = day;
            for (const Load& l : best) {
                push(i, l.good, -l.amount, PriceCause::SentOut, where->town);
                f.goods.emplace_back(l.good, l.amount);
                if (!robbed) {
                    coming[static_cast<size_t>(where->town) * goods + static_cast<size_t>(l.good)] += l.amount;
                }
            }
            if (!robbed) {
                f.id = state_.nextFreight++;
                state_.freight.push_back(std::move(f));
                continue;
            }
            for (const auto& [good, amount] : f.goods) {  // lost on the way; the town that waited for it feels it
                EconomyShelf& shelf = state_.towns[static_cast<size_t>(f.to)].shelves[static_cast<size_t>(good)];
                const float share = -amount / usual(f.to, good);
                if (std::abs(share) >= std::abs(shelf.push)) {
                    shelf.push = share;
                    shelf.cause = PriceCause::Robbed;
                    shelf.from = f.to;
                }
            }
            if (world_.startTile() < 0 || distance(t.tile, world_.startTile()) <= kEconomyNewsReach) {
                tell(day, words(rules_.why.count("robbedNews") != 0 ? rules_.why.at("robbedNews") : std::string(), f.to, -1));
            }
        }
    }
}

// ---- Met on the road -------------------------------------------------------------------------------------------------

void Economy::takeIn(const EconomyFreight& f) {
    if (!open(f.to)) {
        return;  // nobody left to take it in
    }
    for (const auto& [good, amount] : f.goods) {
        push(f.to, good, amount, f.train ? PriceCause::Train : PriceCause::Caravan, f.from);
    }
}

EconomyFreight* Economy::load(uint32_t id) {
    const auto it = std::find_if(state_.freight.begin(), state_.freight.end(), [id](const EconomyFreight& f) { return id != 0 && f.id == id; });
    return it != state_.freight.end() ? &*it : nullptr;
}

const EconomyFreight* Economy::freight(uint32_t id) const { return const_cast<Economy*>(this)->load(id); }

const std::vector<int>& Economy::route(int from, int to, bool train) const {
    static const std::vector<int> kNone;
    if (from < 0 || to < 0 || from >= orbit() || to >= orbit() || from == to) {
        return kNone;
    }
    const int a = towns_[static_cast<size_t>(from)].tile;
    const int b = towns_[static_cast<size_t>(to)].tile;
    // By rail and by road between the same two towns are two ways.
    const auto [slot, fresh] = routes_.try_emplace(std::pair<int, int>{train ? -1 - a : a, b});
    std::vector<int>& way = slot->second;
    if (!fresh) {
        return way;
    }
    if (train) {
        for (const std::vector<int>& line : world_.railLines()) {
            const auto ia = std::find(line.begin(), line.end(), a);
            const auto ib = std::find(line.begin(), line.end(), b);
            if (ia == line.end() || ib == line.end()) {
                continue;
            }
            if (ia < ib) {
                way.assign(ia, ib + 1);
            } else {
                way.assign(ib, ia + 1);
                std::reverse(way.begin(), way.end());
            }
            return way;
        }
        return way;
    }
    if (!roadsKnown_) {
        roadsKnown_ = true;
        for (const WorldRoad& r : world_.roads()) {
            roads_[{std::min(r.tileA, r.tileB), std::max(r.tileA, r.tileB)}] = true;
        }
    }
    // Dijkstra, no further round than twice the straight way; ties go to the lower tile, so it is the same everywhere.
    const float most = 2.0f * distance(a, b) + 6.0f;
    std::map<int, std::pair<float, int>> best;  // cost, where from
    using Entry = std::pair<float, int>;
    std::priority_queue<Entry, std::vector<Entry>, std::greater<Entry>> open;
    best[a] = {0.0f, -1};
    open.push({0.0f, a});
    const float road = rules_.tilesPerDay / std::max(rules_.tilesPerDay, rules_.roadTilesPerDay);
    while (!open.empty()) {
        const auto [cost, tile] = open.top();
        open.pop();
        if (cost > best[tile].first) {
            continue;
        }
        if (tile == b) {
            break;
        }
        for (int d = 0; d < 8; ++d) {
            const int next = world_.neighbour(tile, d);
            if (next < 0 || !world_.canVisit(next) || distance(a, next) + distance(next, b) > most) {
                continue;
            }
            const bool slant = World::kNeighbourDx[d] != 0 && World::kNeighbourDy[d] != 0;
            const bool paved = roads_.count({std::min(tile, next), std::max(tile, next)}) != 0;
            const float hills = 1.0f + 0.35f * static_cast<float>(world_.tile(next).hilliness);
            const float total = cost + (slant ? 1.414f : 1.0f) * (paved ? road : hills);
            const auto known = best.find(next);
            if (known == best.end() || total < known->second.first) {
                best[next] = {total, tile};
                open.push({total, next});
            }
        }
    }
    if (best.count(b) != 0) {
        for (int t = b; t >= 0; t = best[t].second) {
            way.push_back(t);
        }
        std::reverse(way.begin(), way.end());
    }
    return way;
}

int Economy::placeOf(const EconomyFreight& f, int64_t second) const {
    const std::vector<int>& way = route(f.from, f.to, f.train);
    if (way.size() < 2 || f.id == 0) {
        return -1;
    }
    // It sets out some time in the morning and is there by the end of its last day.
    const int64_t leaves = f.left * kSecondsPerDay + static_cast<int64_t>(5 + f.id % 5) * kSecondsPerHour + static_cast<int64_t>(f.id * 37 % 60) * 60;
    const int64_t there = std::max(leaves + 1, f.arrives * kSecondsPerDay);
    if (second < leaves && f.at == 0) {
        return -1;
    }
    const double share = std::clamp(static_cast<double>(second - leaves) / static_cast<double>(there - leaves), 0.0, 1.0);
    const int last = static_cast<int>(way.size()) - 1;
    return std::min(last, std::max(static_cast<int>(share * static_cast<double>(last) + 0.5), f.at));
}

void Economy::hold(uint32_t id, int tile) {
    if (EconomyFreight* f = load(id)) {
        f->held = tile;
        f->met = tile;
    }
}

void Economy::letGo(uint32_t id, int at) {
    if (EconomyFreight* f = load(id)) {
        f->held = -1;
        f->at = std::max(f->at, at);
    }
}

void Economy::setGuarded(uint32_t id, bool on) {
    if (EconomyFreight* f = load(id)) {
        f->guarded = on;
    }
}

void Economy::deliver(uint32_t id) {
    if (const EconomyFreight* f = load(id)) {
        takeIn(*f);
        std::erase_if(state_.freight, [id](const EconomyFreight& g) { return g.id == id; });
    }
}

void Economy::rob(uint32_t id, float share, const std::string& news) {
    EconomyFreight* f = load(id);
    if (f == nullptr) {
        return;
    }
    share = std::clamp(share, 0.0f, 1.0f);
    for (auto& [good, amount] : f->goods) {
        // What it would have brought never comes, and the town knows why it is short.
        EconomyShelf& shelf = state_.towns[static_cast<size_t>(f->to)].shelves[static_cast<size_t>(good)];
        const float felt = -amount * share / usual(f->to, good);
        if (std::abs(felt) >= std::abs(shelf.push)) {
            shelf.push = felt;
            shelf.cause = PriceCause::Robbed;
            shelf.from = f->to;
        }
        amount *= 1.0f - share;
    }
    if (!news.empty()) {
        tell(state_.day, words(news, f->to, -1));
    }
    if (share >= 0.999f) {
        std::erase_if(state_.freight, [id](const EconomyFreight& g) { return g.id == id; });
    }
}

const EconomyTrouble* Economy::troubleBehind(int town, int good, int dir) const {
    for (const EconomyTrouble& t : state_.troubles) {
        if (t.town != town) {
            continue;
        }
        const EconomyRules::Trouble& kind = t.kind < 0 ? rules_.raid : rules_.troubles[static_cast<size_t>(t.kind)];
        const float lack = kind.uses[static_cast<size_t>(good)] / std::max(0.01f, kind.makes[static_cast<size_t>(good)]);
        if (dir > 0 ? lack > 1.1f : lack < 0.9f) {
            return &t;
        }
    }
    return nullptr;
}

std::string Economy::reason(int town, int good) const {
    const int dir = open(town) ? arrow(town, good) : 0;
    if (dir == 0) {
        return std::string();
    }
    const auto why = [this](const char* key) {
        const auto it = rules_.why.find(key);
        return it != rules_.why.end() ? it->second : std::string();
    };
    const auto told = [this](const EconomyTrouble& t) {
        return words(t.kind < 0 ? rules_.raid.why : rules_.troubles[static_cast<size_t>(t.kind)].why, t.town, t.by);
    };
    const TownFacts& facts = towns_[static_cast<size_t>(town)];
    const EconomyShelf& shelf = state_.towns[static_cast<size_t>(town)].shelves[static_cast<size_t>(good)];
    const bool pushed = std::abs(shelf.push) >= kEconomyPushSeen && (shelf.push < 0.0f) == (dir > 0);
    // What the player did comes first: they should see it.
    if (pushed && shelf.cause == PriceCause::YouSold) {
        return why("youSold");
    }
    if (pushed && shelf.cause == PriceCause::YouBought) {
        return why("youBought");
    }
    if (const EconomyTrouble* t = troubleBehind(town, good, dir)) {
        return told(*t);
    }
    if (pushed && shelf.cause == PriceCause::Raided) {
        return words(rules_.raid.why, town, shelf.from);
    }
    if (pushed && shelf.cause == PriceCause::Robbed) {
        return words(why("robbed"), town, -1);
    }
    const float made = facts.makes[static_cast<size_t>(good)] / std::max(0.01f, facts.uses[static_cast<size_t>(good)]);
    const bool byRail = std::any_of(facts.partners.begin(), facts.partners.end(), [](const Partner& p) { return p.train; });
    if (dir > 0 && railShut_ && byRail && made < 0.85f) {
        return why("railShut");
    }
    if (const float season = seasonOf(town, good, state_.day); dir > 0 ? season < 0.88f : season > 1.12f) {
        return why(dir > 0 ? "lean" : "harvest");
    }
    if (pushed && shelf.cause == PriceCause::Train) {
        return words(why("train"), shelf.from, -1);
    }
    if (pushed && shelf.cause == PriceCause::Caravan) {
        return words(why("caravan"), shelf.from, -1);
    }
    if (dir < 0 ? made > 1.15f : made < 0.4f) {
        return why(dir < 0 ? "madeHere" : "notMade");
    }
    for (const Partner& p : facts.partners) {
        if (const EconomyTrouble* t = open(p.town) ? troubleBehind(p.town, good, dir) : nullptr; t != nullptr && t->kind >= 0) {
            return words(why("elsewhere"), p.town, -1).replace(0, std::string("{why}").size(), told(*t));
        }
    }
    if (pushed && shelf.cause == PriceCause::SentOut) {
        return words(why("sentOut"), shelf.from, -1);
    }
    return why(dir > 0 ? "short" : "plenty");
}

std::vector<Economy::Tip> Economy::tips(int town, size_t most) const {
    std::vector<Tip> out;
    for (int g = 0; open(town) && g < static_cast<int>(rules_.goods.size()); ++g) {
        const int dir = arrow(town, g);
        if (dir != 0) {
            out.push_back(Tip{g, dir, factor(town, g), rules_.goods[static_cast<size_t>(g)].label, reason(town, g)});
        }
    }
    // A third off is as far from usual as half as much again.
    const auto off = [](const Tip& t) { return t.factor >= 1.0f ? t.factor : 1.0f / t.factor; };
    std::stable_sort(out.begin(), out.end(), [&](const Tip& a, const Tip& b) { return off(a) > off(b); });
    if (out.size() > most) {
        out.resize(most);
    }
    return out;
}

std::vector<std::string> Economy::coming(int town) const {
    std::vector<std::string> out;
    for (const EconomyFreight& f : state_.freight) {
        if (f.to != town || f.goods.empty()) {
            continue;
        }
        std::string line;
        for (size_t i = 0; i < f.goods.size(); ++i) {
            line += (i == 0 ? "" : i + 1 == f.goods.size() ? " and " : ", ") + rules_.goods[static_cast<size_t>(f.goods[i].first)].label;
        }
        out.push_back(line + (f.train ? " by train from " : " by wagon from ") + townName(f.from));
    }
    return out;
}

bool Economy::restore(EconomyState state, std::string& error) {
    if (state.day < 0 || !rules_.present) {
        return true;  // a save from before the economy: the one just made stands
    }
    // Other goods or towns than when it was saved (the rules were changed): it starts over, no harm to the save.
    bool fits = state.towns.size() == state_.towns.size();
    for (size_t i = 0; i < state.towns.size() && fits; ++i) {
        fits = state.towns[i].tile == state_.towns[i].tile && state.towns[i].shelves.size() == rules_.goods.size();
    }
    if (!fits) {
        return true;
    }
    const int towns = static_cast<int>(state.towns.size()) - 1;
    for (const EconomyTrouble& t : state.troubles) {
        if (t.town < 0 || t.town >= towns || t.kind < -1 || t.kind >= static_cast<int>(rules_.troubles.size())) {
            error = "the save file has a bad trouble in a town";
            return false;
        }
    }
    for (const EconomyFreight& f : state.freight) {
        bool good = f.from >= 0 && f.from < towns && f.to >= 0 && f.to < towns;
        for (const auto& g : f.goods) {
            good = good && g.first >= 0 && g.first < static_cast<int>(rules_.goods.size());
        }
        if (!good || (f.id != 0 && f.id >= state.nextFreight)) {
            error = "the save file has bad goods on their way to a town";
            return false;
        }
    }
    state_ = std::move(state);
    for (EconomyFreight& f : state_.freight) {
        if (f.id == 0) {  // a save from before they could be met on the road
            f.id = state_.nextFreight++;
            f.left = std::max<int64_t>(0, state_.day - 1);
        }
    }
    return true;
}

void Economy::hashState(StateHasher& h) const {
    h.add(state_.day);
    for (const EconomyTown& t : state_.towns) {
        h.add(static_cast<uint64_t>(t.gone ? 1 : 0));
        for (const EconomyShelf& s : t.shelves) {
            h.add(s.stock);
        }
    }
    h.add(static_cast<uint64_t>(state_.troubles.size()));
    for (const EconomyFreight& f : state_.freight) {
        h.add(static_cast<uint64_t>(f.to));
        h.add(f.arrives);
        h.add(static_cast<uint64_t>(f.id));
        h.add(static_cast<int64_t>(f.at));
        h.add(static_cast<int64_t>(f.held));
        h.add(static_cast<uint64_t>(f.guarded ? 1 : 0));
        for (const auto& g : f.goods) {
            h.add(g.second);
        }
    }
}

}  // namespace colony
