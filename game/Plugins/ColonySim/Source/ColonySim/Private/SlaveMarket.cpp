// Buying and selling people (docs/design/slave-market.md): the traders who deal in prisoners, and the city's slave market.
#include "ColonySim/Animals.h"
#include "ColonySim/Clock.h"
#include "ColonySim/Combat.h"
#include "ColonySim/Defs.h"
#include "ColonySim/Fighters.h"
#include "ColonySim/Health.h"
#include "ColonySim/Jobs.h"
#include "ColonySim/Map.h"
#include "ColonySim/Prisoners.h"
#include "ColonySim/Raids.h"
#include "ColonySim/Random.h"
#include "ColonySim/Regions.h"
#include "ColonySim/Things.h"
#include "ColonySim/Errands.h"
#include "ColonySim/Trade.h"
#include "ColonySim/Colonist.h"

#include <algorithm>
#include <cmath>
#include <set>
#include <utility>

namespace colony {

namespace {

constexpr const char* kSlaveMarketWord = "Prisoners";  // the heading of TraderKinds' buys and sells

float slaveMarketCurve(const std::vector<std::pair<float, float>>& points, float x) {
    if (points.empty()) {
        return 1.0f;
    }
    if (x <= points.front().first) {
        return points.front().second;
    }
    for (size_t i = 1; i < points.size(); ++i) {
        if (x <= points[i].first) {
            const float span = points[i].first - points[i - 1].first;
            const float t = span > 0.0f ? (x - points[i - 1].first) / span : 1.0f;
            return points[i - 1].second + t * (points[i].second - points[i - 1].second);
        }
    }
    return points.back().second;
}

}  // namespace

SlaveMarketRules SlaveMarketRules::read(const DefDatabase& defs) {
    SlaveMarketRules r;
    const Def* rules = defs.find("Rules", "SlaveMarketRules");
    if (rules == nullptr) {
        return r;
    }
    r.present = true;
    const auto num = [&](const char* key, float& out) { out = static_cast<float>(rules->number(key, out)); };
    num("healthFactorAtZero", r.healthFactorAtZero);
    num("lostCapacityFactor", r.lostCapacityFactor);
    num("weakCapacityFactor", r.weakCapacityFactor);
    num("beautyPerPoint", r.beautyPerPoint);
    num("lowestFactor", r.lowestFactor);
    if (const size_t n = rules->count("skillFactor")) {
        r.skillFactor.clear();
        for (size_t i = 0; i < n; ++i) {
            const std::string at = "skillFactor." + std::to_string(i);
            r.skillFactor.emplace_back(static_cast<float>(rules->number((at + ".0").c_str())), static_cast<float>(rules->number((at + ".1").c_str())));
        }
        std::sort(r.skillFactor.begin(), r.skillFactor.end());
    }
    r.slaveKind = rules->text("slaveKind", r.slaveKind);
    r.marketTrader = rules->text("marketTrader", r.marketTrader);
    r.broughtMin = std::max(0, static_cast<int>(rules->integer("brought.0", r.broughtMin)));
    r.broughtMax = std::max(r.broughtMin, static_cast<int>(rules->integer("brought.1", r.broughtMax)));
    return r;
}

bool TradeSystem::dealsInPeople(const Visit& visit, bool colonySells) const {
    const Def* kind = visit.traderKind.empty() ? nullptr : defs_.find("TraderKinds", visit.traderKind);
    // A ship has nobody on the ground to hand a person over to.
    if (kind == nullptr || visit.kind == VisitKind::Orbital) {
        return false;
    }
    const char* const list = colonySells ? "buys" : "sells";
    for (size_t i = 0; i < kind->count(list); ++i) {
        if (kind->textAt(list, i) == kSlaveMarketWord) {
            return true;
        }
    }
    return false;
}

std::vector<Entity> TradeSystem::peopleForSale(const Visit& visit) const {
    std::vector<Entity> out;
    const entt::registry& reg = things_.registry();
    if (visit.phase != VisitPhase::Staying || !dealsInPeople(visit, false)) {
        return out;
    }
    for (const Entity m : visit.members) {
        const Visitor* v = reg.valid(m) ? reg.try_get<Visitor>(m) : nullptr;
        const Health* hp = v != nullptr ? reg.try_get<Health>(m) : nullptr;
        if (v != nullptr && v->role == VisitorRole::Slave && things_.spawned(m) && (hp == nullptr || !hp->dead)) {
            out.push_back(m);
        }
    }
    return out;
}

float TradeSystem::personValue(Entity pawn) const {
    const entt::registry& reg = things_.registry();
    const Thing* thing = reg.valid(pawn) ? reg.try_get<Thing>(pawn) : nullptr;
    if (thing == nullptr) {
        return 0.0f;
    }
    const float base = static_cast<float>(defs_.get(thing->def).number("stats.marketValue", 1750.0));
    float factor = 1.0f;
    float implants = 0.0f;
    if (const Health* health = reg.try_get<Health>(pawn)) {
        if (health->dead) {
            return 0.0f;
        }
        if (!health->zones.empty()) {
            float sum = 0.0f;
            for (const float z : health->zones) {
                sum += std::clamp(z, 0.0f, 1.0f);
            }
            const float whole = sum / static_cast<float>(health->zones.size());
            factor *= marketRules_.healthFactorAtZero + (1.0f - marketRules_.healthFactorAtZero) * whole;
        }
        for (const DefId id : defs_.idsOfKind("Capacities")) {
            const Def& capacity = defs_.get(id);
            if (capacity.flag("abstract") || capacity.defName() == "CapacityBase") {
                continue;
            }
            const float value = health_.capacityValue(pawn, capacity.defName());
            factor *= value <= 0.0f ? marketRules_.lostCapacityFactor
                                    : marketRules_.weakCapacityFactor + (1.0f - marketRules_.weakCapacityFactor) * std::min(1.0f, value);
        }
        for (const AddedPart& part : health->added) {
            const std::string item = defs_.get(part.hediff).text("spawnThingOnRemoved");
            if (const Def* def = item.empty() ? nullptr : defs_.find("Things", item)) {
                implants += static_cast<float>(def->number("stats.marketValue", 0.0));
            }
        }
    }
    if (const Colonist* person = reg.try_get<Colonist>(pawn)) {
        if (!person->skills.empty()) {
            float levels = 0.0f;
            for (const SkillRecord& s : person->skills) {
                levels += s.disabled ? 0.0f : static_cast<float>(s.level);
            }
            factor *= slaveMarketCurve(marketRules_.skillFactor, levels / static_cast<float>(person->skills.size()));
        }
        float beauty = 0.0f;
        for (const TraitRecord& record : person->traits) {
            const Def* trait = defs_.find("Traits", record.def);
            for (size_t i = 0; trait != nullptr && i < trait->count("degreeDatas"); ++i) {
                const std::string at = "degreeDatas." + std::to_string(i);
                if (trait->integer((at + ".degree").c_str(), 0) == record.degree) {
                    factor *= std::max(0.0f, 1.0f + static_cast<float>(trait->number((at + ".statOffsets.marketValue").c_str(), 0.0)));
                    beauty += static_cast<float>(trait->number((at + ".statOffsets.pawnBeauty").c_str(), 0.0));
                }
            }
        }
        factor *= std::max(0.0f, 1.0f + marketRules_.beautyPerPoint * beauty);
    }
    return base * std::max(marketRules_.lowestFactor, factor) + implants;
}

int TradeSystem::personPrice(Entity pawn, bool colonyBuys, const Visit& visit, Entity negotiator) const {
    float improvement = priceImprovement(negotiator);
    if (visit.kind == VisitKind::Settlement) {
        improvement = std::min(rules_.improvementCap, improvement + rules_.settlementDiscount);
    }
    // A trader in a hurry asks less for the people it brings (TraderKinds `personPrice`).
    const Def* seller = defs_.find("TraderKinds", visit.traderKind);
    const float value = personValue(pawn) * (colonyBuys && seller != nullptr ? static_cast<float>(seller->number("personPrice", 1.0)) : 1.0f);
    return colonyBuys ? static_cast<int>(std::ceil(value * rules_.colonyBuysAt * (1.0f - improvement) - 1e-3f))
                      : static_cast<int>(std::floor(value * rules_.colonySellsAt * (1.0f + improvement) + 1e-3f));
}

bool TradeSystem::tradePerson(uint32_t visitId, Entity negotiator, Entity pawn, bool buy, std::string& error) {
    entt::registry& reg = things_.registry();
    const auto found = std::find_if(state_.visits.begin(), state_.visits.end(), [&](const Visit& v) { return v.id == visitId; });
    if (found == state_.visits.end()) {
        error = "no such visit";
        return false;
    }
    Visit& visit = *found;
    if (prisoners_ == nullptr || !dealsInPeople(visit, !buy)) {
        error = "that trader doesn't deal in people";
        return false;
    }
    if (visit.phase != VisitPhase::Staying) {
        error = visit.phase == VisitPhase::Defending ? "the " + visit.faction + " are fighting the colony" : "the trader is leaving";
        return false;
    }
    if (visit.trader == kNoEntity || !things_.spawned(visit.trader) || health_.incapacitated(visit.trader)) {
        error = "the trader can't trade now";
        return false;
    }
    if (!things_.spawned(negotiator) || !reg.all_of<Mover>(negotiator) || fighters_.factionOf(negotiator) != kPlayerFaction ||
        health_.incapacitated(negotiator) || prisoners_->isSlave(negotiator) || prisoners_->isPrisoner(negotiator)) {
        error = "the negotiator must be one of the colony's free pawns who can act";
        return false;
    }
    if (buy) {
        const std::vector<Entity> people = peopleForSale(visit);
        if (std::find(people.begin(), people.end(), pawn) == people.end()) {
            error = "that person isn't for sale";
            return false;
        }
        const int price = personPrice(pawn, true, visit, negotiator);
        const int silver = silverOnMap();
        if (silver < price) {
            error = "that costs " + std::to_string(price) + " silver and the colony has " + std::to_string(silver);
            return false;
        }
        takeFromMap("Silver", price);
        visit.silver += price;
        visit.members.erase(std::remove(visit.members.begin(), visit.members.end(), pawn), visit.members.end());
        reg.remove<Visitor>(pawn);
        fighters_.standDown(pawn);
        // Nobody's home to run back to: a freed or rebelling one just leaves.
        prisoners_->takeSlave(pawn, kWildFaction);
        emit(EventType::PersonTraded, visit.id, pawn, static_cast<float>(price), "bought");
        return true;
    }
    if (!things_.spawned(pawn) || (!prisoners_->isPrisoner(pawn) && !prisoners_->isSlave(pawn))) {
        error = "only the colony's prisoners and slaves can be sold";
        return false;
    }
    if (health_.incapacitated(pawn) || !map_.regions().canReach(cellOf(reg.get<Position>(pawn)), visit.spot)) {
        error = "that person can't walk to the trader";
        return false;
    }
    // The trader pays with the silver it has; a person can't be handed over for less than its price.
    const int price = personPrice(pawn, false, visit, negotiator);
    if (visit.silver < price) {
        error = "that person is worth " + std::to_string(price) + " silver and the trader has " + std::to_string(visit.silver);
        return false;
    }
    prisoners_->letFrom(pawn);
    std::string ignored;
    fighters_.setFaction(pawn, visit.side, ignored);
    reg.emplace_or_replace<Visitor>(pawn, Visitor{visit.id, VisitorRole::Slave});
    Fighter& f = fighters_.enlist(pawn, "sold");
    f.mode = FightMode::Flee;
    f.advances = false;
    f.hasGoal = true;
    f.goal = visit.spot;
    CellPos stall;
    if (freeStall(visit, stall)) {
        f.goal = stall;
    }
    fighters_.replan(pawn);
    visit.members.insert(std::upper_bound(visit.members.begin(), visit.members.end(), pawn), pawn);
    visit.silver -= price;
    dropGoods(cellOf(reg.get<Position>(negotiator)), "Silver", price);
    emit(EventType::PersonTraded, visit.id, pawn, static_cast<float>(price), "sold");
    return true;
}

bool TradeSystem::freeStall(const Visit& visit, CellPos& out) const {
    if (visit.id != marketVisit()) {
        return false;
    }
    const entt::registry& reg = things_.registry();
    for (const CellPos& stall : market_.stalls) {
        const bool taken = std::any_of(visit.members.begin(), visit.members.end(), [&](Entity m) {
            const Fighter* f = reg.valid(m) && things_.spawned(m) ? reg.try_get<Fighter>(m) : nullptr;
            return f != nullptr && f->goal.x == stall.x && f->goal.y == stall.y;
        });
        if (!taken && map_.walkable(stall)) {
            out = stall;
            return true;
        }
    }
    return false;
}

uint32_t TradeSystem::marketVisit() const {
    // The market's people stand where they are put: a settlement's visit with no range.
    for (const Visit& v : state_.visits) {
        if (v.kind == VisitKind::Settlement && v.range == 0) {
            return v.id;
        }
    }
    return 0;
}

bool TradeSystem::fillStalls(Visit& visit, std::string& error) {
    CellPos stall;
    while (freeStall(visit, stall)) {
        KindInfo kind;
        if (!readTownKind(visit.faction, marketRules_.slaveKind, kind, error)) {
            return false;
        }
        const uint64_t base = splitMix64((static_cast<uint64_t>(rng_.next()) << 32) ^ rng_.next());
        if (!spawnPawn(visit, kind, VisitorRole::Slave, stall, base)) {
            error = "the people for sale couldn't be made";
            return false;
        }
        things_.registry().get<Fighter>(visit.members.back()).goal = stall;
        fighters_.replan(visit.members.back());
    }
    std::sort(visit.members.begin(), visit.members.end());
    return true;
}

bool TradeSystem::startSlaveMarket(const std::string& faction, uint32_t& id, std::string& error) {
    const Def* factionDef = defs_.find("Factions", faction);
    if (factionDef == nullptr || !marketRules_.present || defs_.find("TraderKinds", marketRules_.marketTrader) == nullptr) {
        error = "the data files have no slave market for '" + faction + "'";
        return false;
    }
    if (hostile(faction)) {
        id = 0;
        return true;  // shut: nobody trades with an enemy, and its guards stand with the town's
    }
    if (!map_.inBounds(market_.dealer) || !map_.walkable(market_.dealer)) {
        error = "the slave market has no floor to stand on";
        return false;
    }
    Visit visit;
    visit.kind = VisitKind::Settlement;
    visit.phase = VisitPhase::Staying;
    visit.faction = faction;
    visit.traderKind = marketRules_.marketTrader;
    visit.side = raids_.factionId(faction);
    visit.arrivedAt = now();
    visit.leaveAt = now();
    visit.nextWander = now();
    visit.entry = market_.dealer;
    visit.spot = market_.dealer;
    visit.range = 0;
    visit.restockAt = now() + static_cast<int64_t>(rules_.settlementRestockDays * static_cast<float>(kSecondsPerDay));
    rollStock(visit);

    std::vector<std::pair<std::string, VisitorRole>> bring;
    const char* const dealers = factionDef->count("traderKinds") > 0 ? "traderKinds" : "visitorKinds";
    const char* const guards = factionDef->count("guardKinds") > 0 ? "guardKinds" : "pawnKinds";
    if (!pickKinds(*factionDef, dealers, VisitorRole::Trader, 1, bring, error) ||
        !pickKinds(*factionDef, guards, VisitorRole::Guard, static_cast<int>(market_.guards.size()), bring, error)) {
        return false;
    }
    std::vector<CellPos> cells{market_.dealer};
    cells.insert(cells.end(), market_.guards.begin(), market_.guards.end());
    visit.id = state_.nextVisit;
    for (size_t i = 0; i < bring.size(); ++i) {
        KindInfo info;
        if (!readTownKind(faction, bring[i].first, info, error)) {
            return false;
        }
        const uint64_t base = splitMix64((static_cast<uint64_t>(rng_.next()) << 32) ^ rng_.next());
        if (map_.walkable(cells[i]) && spawnPawn(visit, info, bring[i].second, cells[i], base)) {
            things_.registry().get<Fighter>(visit.members.back()).goal = cells[i];
            fighters_.replan(visit.members.back());
        }
    }
    if (visit.trader == kNoEntity) {
        error = "the slave market's dealer couldn't be made";
        return false;
    }
    ++state_.nextVisit;
    id = visit.id;
    state_.visits.push_back(std::move(visit));
    Visit& added = state_.visits.back();
    if (!fillStalls(added, error)) {
        return false;
    }
    added.started = static_cast<int>(added.members.size());
    emit(EventType::VisitArrived, added.id, added.trader, static_cast<float>(VisitKind::Settlement), added.faction);
    return true;
}

// ---- The arena's people (docs/design/arena.md) -------------------------------------------------------------------------------

bool TradeSystem::startArena(CellPos centre, const std::vector<std::string>& kinds, const std::vector<CellPos>& cells, uint32_t& id,
                             std::vector<Entity>& made, std::string& error, VisitorRole role) {
    // Whose it is: the town's, whose people came with the map.
    const auto town = std::find_if(state_.visits.begin(), state_.visits.end(), [](const Visit& v) { return v.kind == VisitKind::Settlement; });
    if (town == state_.visits.end() || kinds.size() != cells.size()) {
        error = "there is no town to run the arena";
        return false;
    }
    if (town->phase != VisitPhase::Staying || hostile(town->faction)) {
        return false;
    }
    Visit visit;
    visit.kind = VisitKind::Settlement;
    visit.phase = VisitPhase::Staying;
    visit.faction = town->faction;
    visit.side = town->side;
    visit.arrivedAt = now();
    visit.leaveAt = now();
    visit.nextWander = now();
    visit.entry = centre;
    visit.spot = centre;
    visit.range = -1;  // nobody of theirs walks about, and it is not the market's (range 0)
    visit.id = state_.nextVisit;
    for (size_t i = 0; i < kinds.size(); ++i) {
        KindInfo info;
        const uint64_t base = splitMix64((static_cast<uint64_t>(rng_.next()) << 32) ^ rng_.next());
        if (!readTownKind(visit.faction, kinds[i], info, error)) {
            break;
        }
        if (!map_.walkable(cells[i]) || !spawnPawn(visit, info, role, cells[i], base)) {
            error = "the arena's fighters couldn't be made";
            break;
        }
        things_.registry().get<Fighter>(visit.members.back()).goal = cells[i];
        fighters_.replan(visit.members.back());
        made.push_back(visit.members.back());
    }
    if (!error.empty()) {
        for (const Entity m : made) {
            raids_.leaveMap(m);
        }
        made.clear();
        return false;
    }
    std::sort(visit.members.begin(), visit.members.end());
    visit.started = static_cast<int>(visit.members.size());
    ++state_.nextVisit;
    id = visit.id;
    state_.visits.push_back(std::move(visit));
    return true;
}

Entity TradeSystem::placePerson(const std::string& kind, CellPos cell, const GuestInfo& who, int age, std::string& error) {
    const auto town = std::find_if(state_.visits.begin(), state_.visits.end(), [](const Visit& v) { return v.kind == VisitKind::Settlement; });
    KindInfo info;
    if (town == state_.visits.end()) {
        error = "there is no town for them to belong to";
        return kNoEntity;
    }
    if (!readKind(kind, info, error)) {
        return kNoEntity;
    }
    Visit visit;
    visit.kind = VisitKind::Settlement;
    visit.phase = VisitPhase::Staying;
    visit.faction = town->faction;
    visit.side = town->side;
    visit.arrivedAt = now();
    visit.leaveAt = now();
    visit.nextWander = now();
    visit.entry = cell;
    visit.spot = cell;
    visit.range = -1;
    visit.id = state_.nextVisit;
    if (!map_.walkable(cell) || !spawnPawn(visit, info, VisitorRole::Arena, cell, who.seed, false, &who, age)) {
        error = "there is no room for them to stand";
        return kNoEntity;
    }
    const Entity pawn = visit.members.back();
    visit.started = 1;
    ++state_.nextVisit;
    state_.visits.push_back(std::move(visit));
    return pawn;
}

Entity TradeSystem::arenaStandIn(uint32_t id, const std::string& kind, CellPos cell, std::string& error, VisitorRole role) {
    const auto found = std::find_if(state_.visits.begin(), state_.visits.end(), [&](const Visit& v) { return v.id == id; });
    KindInfo info;
    if (found == state_.visits.end() || !readTownKind(found->faction, kind, info, error)) {
        return kNoEntity;
    }
    const uint64_t base = splitMix64((static_cast<uint64_t>(rng_.next()) << 32) ^ rng_.next());
    if (!map_.walkable(cell) || !spawnPawn(*found, info, role, cell, base)) {
        error = "the arena's fighter couldn't be made";
        return kNoEntity;
    }
    const Entity pawn = found->members.back();
    things_.registry().get<Fighter>(pawn).goal = cell;
    fighters_.replan(pawn);
    std::sort(found->members.begin(), found->members.end());
    return pawn;
}

}  // namespace colony
