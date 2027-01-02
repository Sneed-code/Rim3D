// Goods on the road between the towns, met on a map (docs/design/convoys.md).
#include "ColonySim/Convoys.h"

#include "ColonySim/Aircraft.h"
#include "ColonySim/Animals.h"
#include "ColonySim/Clock.h"
#include "ColonySim/Colonist.h"
#include "ColonySim/Combat.h"
#include "ColonySim/Defs.h"
#include "ColonySim/Economy.h"
#include "ColonySim/Fighters.h"
#include "ColonySim/Floors.h"
#include "ColonySim/Hash.h"
#include "ColonySim/Health.h"
#include "ColonySim/Map.h"
#include "ColonySim/Prisoners.h"
#include "ColonySim/Raids.h"
#include "ColonySim/Railway.h"
#include "ColonySim/Random.h"
#include "ColonySim/Regions.h"
#include "ColonySim/Riding.h"
#include "ColonySim/Sim.h"
#include "ColonySim/Snapshot.h"
#include "ColonySim/Things.h"
#include "ColonySim/Thrown.h"
#include "ColonySim/World.h"

#include <entt/entity/registry.hpp>

#include <algorithm>
#include <cmath>
#include <functional>
#include <limits>
#include <queue>

namespace colony {

namespace {

// Names are prefixed because Unreal's unity builds merge .cpp files together.
constexpr int kConvoyThinkEvery = 15;        // steps
constexpr int kConvoyNode = 4;               // metres: a block of the grid its way is found on
constexpr float kConvoyTrailM = 0.5f;        // between two marks of the leader's trail
constexpr float kConvoyBeastFirstM = 2.6f;   // the first animal behind the leader
constexpr float kConvoyBeastGapM = 3.0f;
constexpr float kConvoyWagonGapM = 9.0f;     // from one drawn wagon to the next
constexpr float kConvoyTruckGapM = 11.0f;
constexpr float kConvoyGotAwayM = 40.0f;  // past the edge, a convoy is out of its robbers' reach
constexpr float kConvoyClimbShare = 0.8f;  // of the step a truck can take
constexpr float kConvoyLeaderPace = 0.72f;   // of its own: the guards on foot have to keep up
constexpr float kConvoyOutM = 0.1f;          // metres a step the column goes on past the edge
constexpr float kConvoyEdgeM = 3.0f;         // this near the edge of the map somebody is off it
constexpr float kConvoyGangM = 55.0f;        // robbers this near: the guards see them
constexpr int64_t kConvoyQuiet = 300;        // seconds without a fight: it is over
constexpr int kConvoyGangBeaten = 1000;       // gangSize once they have been beaten off: whoever of them gets up again runs
constexpr int64_t kConvoyLostStays = kSecondsPerDay;

float convoyDist(float ax, float ay, float bx, float by) { return std::sqrt((ax - bx) * (ax - bx) + (ay - by) * (ay - by)); }

float convoyMid(int cell) { return static_cast<float>(cell) + 0.5f; }

bool convoyDead(const entt::registry& reg, Entity e) {
    const Health* h = reg.try_get<Health>(e);
    return h != nullptr && h->dead;
}

void convoyReplace(std::string& text, const std::string& what, const std::string& with) {
    for (size_t at = text.find(what); at != std::string::npos; at = text.find(what, at + with.size())) {
        text.replace(at, what.size(), with);
    }
}

std::string convoyCapital(std::string text) {
    if (!text.empty() && text[0] >= 'a' && text[0] <= 'z') {
        text[0] = static_cast<char>(text[0] - 'a' + 'A');
    }
    return text;
}

std::vector<std::string> convoyTexts(const Def& def, const char* path) {
    std::vector<std::string> out;
    for (size_t i = 0; i < def.count(path); ++i) {
        out.push_back(def.textAt(path, i));
    }
    return out;
}

}  // namespace

const char* convoyWayName(ConvoyWay way) {
    switch (way) {
        case ConvoyWay::Pack: return "pack animals";
        case ConvoyWay::Wagon: return "wagons";
        case ConvoyWay::Truck: return "trucks";
        case ConvoyWay::Train: return "goods train";
    }
    return "?";
}

const char* convoyPhaseName(ConvoyPhase phase) {
    switch (phase) {
        case ConvoyPhase::Rolling: return "on the move";
        case ConvoyPhase::Halted: return "standing";
        case ConvoyPhase::Fighting: return "fighting";
        case ConvoyPhase::Lost: return "left behind";
    }
    return "?";
}

ConvoyRules ConvoyRules::read(const DefDatabase& defs) {
    ConvoyRules r;
    const Def* d = defs.find("Rules", "ConvoyRules");
    if (d == nullptr) {
        return r;
    }
    r.present = true;
    const auto num = [&](const char* key, float& out, float low, float high) { out = std::clamp(static_cast<float>(d->number(key, out)), low, high); };
    const auto whole = [&](const char* key, int& out, int low, int high) { out = std::clamp(static_cast<int>(d->integer(key, out)), low, high); };
    whole("lookEverySeconds", r.lookEverySeconds, 15, 3600);
    whole("most", r.most, 0, 10);
    num("callEveryHours", r.callEveryHours, 0.0f, 10000.0f);
    num("callHours", r.callHours, 0.0f, 48.0f);
    num("hailHours", r.hailHours, 0.1f, 48.0f);
    num("hailReach", r.hailReach, 1.0f, 500.0f);
    num("takeReach", r.takeReach, 1.0f, 50.0f);
    num("worthEachWagon", r.worthEachWagon, 1.0f, 1.0e6f);
    num("worthEachBeast", r.worthEachBeast, 1.0f, 1.0e6f);
    num("worthEachTruck", r.worthEachTruck, 1.0f, 1.0e6f);
    whole("mostWagons", r.mostWagons, 1, 12);
    whole("mostBeasts", r.mostBeasts, 1, 20);
    whole("mostTrucks", r.mostTrucks, 1, 8);
    whole("guardsMin", r.guardsMin, 0, 30);
    whole("guardsMax", r.guardsMax, r.guardsMin, 30);
    num("worthEachGuard", r.worthEachGuard, 1.0f, 1.0e6f);
    whole("silverMin", r.silverMin, 0, 100000);
    whole("silverMax", r.silverMax, r.silverMin, 100000);
    num("payBase", r.payBase, 0.0f, 10000.0f);
    num("payShare", r.payShare, 0.0f, 1.0f);
    num("payFought", r.payFought, 0.0f, 1.0f);
    num("watchReach", r.watchReach, 5.0f, 500.0f);
    num("watchedLeast", r.watchedLeast, 0.0f, 1.0f);
    num("guardGoodwill", r.guardGoodwill, -100.0f, 100.0f);
    num("helpGoodwill", r.helpGoodwill, -100.0f, 100.0f);
    num("robGoodwill", r.robGoodwill, -100.0f, 100.0f);
    num("robGoodwillOther", r.robGoodwillOther, -100.0f, 100.0f);
    num("demandGoodwill", r.demandGoodwill, -100.0f, 100.0f);
    num("demandOdds", r.demandOdds, 0.1f, 100.0f);
    num("ambushChance", r.ambushChance, 0.0f, 1.0f);
    num("ambushPerWorth", r.ambushPerWorth, 0.0f, 1.0f);
    num("trainAmbushChance", r.trainAmbushChance, 0.0f, 1.0f);
    num("gangPerGuard", r.gangPerGuard, 0.1f, 10.0f);
    whole("gangMost", r.gangMost, 1, 60);
    num("gangShare", r.gangShare, 0.0f, 1.0f);
    num("lostShare", r.lostShare, 0.0f, 1.0f);
    num("lootSeconds", r.lootSeconds, 0.0f, 86400.0f);
    num("spilled", r.spilled, 0.0f, 1.0f);
    num("sightM", r.sightM, 0.0f, 500.0f);
    num("standsHours", r.standsHours, 0.1f, 48.0f);
    r.traderKind = d->text("traderKind", r.traderKind);
    r.truck = d->text("truck", r.truck);
    for (const std::string& tech : d->keys("wayByTech")) {
        const std::string way = d->text(("wayByTech." + tech).c_str());
        r.wayByTech[tech] = way == "Truck" ? ConvoyWay::Truck : way == "Wagon" ? ConvoyWay::Wagon : ConvoyWay::Pack;
    }
    r.beasts = convoyTexts(*d, "beasts");
    r.beastsHot = convoyTexts(*d, "beastsHot");
    r.beastsCold = convoyTexts(*d, "beastsCold");
    r.draught = convoyTexts(*d, "draught");
    for (const std::string& key : d->keys("say")) {
        r.say[key] = d->text(("say." + key).c_str());
    }
    return r;
}

ConvoySystem::ConvoySystem(Things& things, Map& map, const Floors& floors, HealthSystem& health, FighterSystem& fighters, RaidSystem& raids,
                           TradeSystem& trade, AnimalSystem& animals, AircraftSystem& aircraft, RidingSystem& riding, const DefDatabase& defs,
                           const GameTime& time, Rng& rng)
    : things_(things),
      map_(map),
      floors_(floors),
      health_(health),
      fighters_(fighters),
      raids_(raids),
      trade_(trade),
      animals_(animals),
      aircraft_(aircraft),
      riding_(riding),
      defs_(defs),
      time_(time),
      rng_(rng),
      rules_(ConvoyRules::read(defs)) {}

int64_t ConvoySystem::now() const { return time_.seconds; }

void ConvoySystem::setEconomy(Economy* economy, const World* world, int tile, bool home) {
    economy_ = economy != nullptr && economy->rules().present ? economy : nullptr;
    world_ = world;
    tile_ = tile;
    home_ = home;
    wares_.clear();
    if (economy_ == nullptr) {
        return;
    }
    // What traders deal in, by the kinds of goods the towns count in.
    wares_.resize(economy_->rules().goods.size());
    for (const DefId id : defs_.idsOfKind("TraderKinds")) {
        const Def& kind = defs_.get(id);
        for (size_t i = 0; i < kind.count("stock"); ++i) {
            const Def* thing = defs_.find("Things", kind.text(("stock." + std::to_string(i) + ".thing").c_str()));
            if (thing == nullptr || thing->number("stats.marketValue", 0.0) <= 0.0 || thing->defName() == "Silver") {
                continue;
            }
            wares_[static_cast<size_t>(economy_->goodOf(*thing))].push_back(thing->defName());
        }
    }
    for (std::vector<std::string>& list : wares_) {
        std::sort(list.begin(), list.end());
        list.erase(std::unique(list.begin(), list.end()), list.end());
    }
}

void ConvoySystem::setTrains(TrainSystem* trains) {
    trains_ = trains;
    if (trains_ != nullptr && !state_.trains.empty()) {
        trains_->restoreHeld(state_.trains);
    }
}

// ---- Small questions -----------------------------------------------------------------------------------------------

Convoy* ConvoySystem::get(uint32_t visit) {
    const auto it = std::find_if(state_.convoys.begin(), state_.convoys.end(), [visit](const Convoy& c) { return c.visit == visit; });
    return it != state_.convoys.end() ? &*it : nullptr;
}

const Convoy* ConvoySystem::find(uint32_t visit) const { return const_cast<ConvoySystem*>(this)->get(visit); }

int ConvoySystem::colonyNear(float x, float y, float reach) const {
    const entt::registry& reg = things_.registry();
    int n = 0;
    for (const auto [e, person, pos] : reg.view<const Colonist, const Position>().each()) {
        (void)person;
        if (pos.level == 0 && convoyDist(pos.x, pos.y, x, y) <= reach && fighters_.factionOf(e) == kPlayerFaction && !reg.all_of<Prisoner>(e) &&
            !health_.incapacitated(e)) {
            ++n;
        }
    }
    return n;
}

bool ConvoySystem::someoneHere() const { return colonyNear(0.0f, 0.0f, std::numeric_limits<float>::max()) > 0; }

float ConvoySystem::valueOf(const std::vector<TradeLine>& lines) const {
    float sum = 0.0f;
    for (const TradeLine& l : lines) {
        if (const Def* def = defs_.find("Things", l.thing)) {
            sum += static_cast<float>(def->number("stats.marketValue", 0.0)) * static_cast<float>(l.count);
        }
    }
    return sum;
}

// Its people on the map, the trader first, then the drivers, then the guards.
void ConvoySystem::crew(Convoy& c, std::vector<Entity>& out) const {
    out.clear();
    const Visit* visit = trade_.convoy(c.visit);
    if (visit == nullptr) {
        return;
    }
    out = visit->members;
    std::erase_if(out, [this](Entity e) { return !things_.spawned(e) || convoyDead(things_.registry(), e); });
    if (const auto it = std::find(out.begin(), out.end(), visit->trader); it != out.end()) {
        std::rotate(out.begin(), it, it + 1);
    }
}

int ConvoySystem::able(const Convoy& c) const {
    const Visit* visit = trade_.convoy(c.visit);
    return visit == nullptr ? 0
                            : static_cast<int>(std::count_if(visit->members.begin(), visit->members.end(), [this](Entity e) {
                                  return things_.spawned(e) && !health_.incapacitated(e);
                              }));
}

bool ConvoySystem::leaderAt(const Convoy& c, float& x, float& y) const {
    const entt::registry& reg = things_.registry();
    if (things_.spawned(c.leader)) {
        const Position& pos = reg.get<Position>(c.leader);
        x = pos.x;
        y = pos.y;
        return true;
    }
    if (c.trail.empty()) {
        return false;
    }
    x = c.trail.back().first;
    y = c.trail.back().second;
    return true;
}

// The point `back` metres behind the head of the column, along the way it came.
bool ConvoySystem::trailAt(const Convoy& c, float back, float& x, float& y) const {
    if (c.trail.empty()) {
        return false;
    }
    float hx = c.trail.back().first;
    float hy = c.trail.back().second;
    size_t i = c.trail.size();
    if (c.out > 0.0f) {
        if (back <= c.out) {
            x = hx + c.outX * (c.out - back);
            y = hy + c.outY * (c.out - back);
            return true;
        }
        back -= c.out;
    } else if (!c.rejoin && c.phase == ConvoyPhase::Rolling && things_.spawned(c.leader)) {
        const Position& pos = things_.registry().get<Position>(c.leader);
        const float ahead = convoyDist(pos.x, pos.y, hx, hy);
        if (ahead < 3.0f * kConvoyTrailM) {
            if (back <= ahead) {
                const float k = ahead > 1.0e-4f ? back / ahead : 0.0f;
                x = pos.x + (hx - pos.x) * k;
                y = pos.y + (hy - pos.y) * k;
                return true;
            }
            back -= ahead;
        }
    }
    for (--i; i > 0; --i) {
        const auto& [px, py] = c.trail[i - 1];
        const float leg = convoyDist(hx, hy, px, py);
        if (back <= leg) {
            const float k = leg > 1.0e-4f ? back / leg : 0.0f;
            x = hx + (px - hx) * k;
            y = hy + (py - hy) * k;
            return true;
        }
        back -= leg;
        hx = px;
        hy = py;
    }
    x = hx;
    y = hy;
    return true;
}

bool ConvoySystem::carrierAt(const Convoy& c, size_t carrier, float& x, float& y) const {
    if (carrier >= c.carriers.size()) {
        return false;
    }
    const ConvoyCarrier& k = c.carriers[carrier];
    if (k.gone) {
        return false;
    }
    if (k.car >= 0) {
        const TrainView* train = trains_ != nullptr ? trains_->train(c.line, c.number) : nullptr;
        if (train == nullptr || static_cast<size_t>(k.car) >= train->cars.size()) {
            return false;
        }
        x = train->cars[static_cast<size_t>(k.car)].pose.x;
        y = train->cars[static_cast<size_t>(k.car)].pose.y;
        return true;
    }
    if (k.craft != 0) {
        const Aircraft* a = aircraft_.find(k.craft);
        if (a == nullptr) {
            return false;
        }
        x = a->x;
        y = a->y;
        return true;
    }
    if (!k.here) {
        return false;
    }
    if (k.wagon) {
        x = k.x;
        y = k.y;
        return true;
    }
    if (!things_.spawned(k.beast)) {
        return false;
    }
    const Position& pos = things_.registry().get<Position>(k.beast);
    x = pos.x;
    y = pos.y;
    return true;
}

bool ConvoySystem::beside(const std::string& faction) const {
    return std::any_of(state_.convoys.begin(), state_.convoys.end(), [&](const Convoy& c) {
        return c.faction == faction && c.phase == ConvoyPhase::Fighting && !c.byColony;
    });
}

float ConvoySystem::odds(const Convoy& c) const {
    const Visit* visit = trade_.convoy(c.visit);
    float x = 0.0f;
    float y = 0.0f;
    if (visit == nullptr || !leaderAt(c, x, y)) {
        return 100.0f;
    }
    const entt::registry& reg = things_.registry();
    const auto armed = [&](Entity e) {
        const Gear* gear = reg.try_get<Gear>(e);
        return gear != nullptr && reg.valid(gear->weapon);
    };
    float theirs = 0.0f;
    for (const Entity e : visit->members) {
        if (things_.spawned(e) && !health_.incapacitated(e)) {
            theirs += armed(e) ? 1.0f : 0.25f;
        }
    }
    float ours = 0.0f;
    for (const auto [e, person, pos] : reg.view<const Colonist, const Position>().each()) {
        (void)person;
        if (convoyDist(pos.x, pos.y, x, y) <= rules_.hailReach && fighters_.factionOf(e) == kPlayerFaction && !reg.all_of<Prisoner>(e) && !health_.incapacitated(e)) {
            ours += armed(e) ? 1.0f : 0.2f;
        }
    }
    return ours / std::max(0.25f, theirs);
}

int ConvoySystem::payFor(const Convoy& c) const {
    const Visit* visit = trade_.convoy(c.visit);
    const float worth = visit != nullptr ? valueOf(visit->stock) : 0.0f;
    return static_cast<int>(std::lround(rules_.payBase + rules_.payShare * worth));
}

// ---- Words ---------------------------------------------------------------------------------------------------------

std::string ConvoySystem::words(const Convoy& c, std::string text) const {
    const auto name = [this](const std::string& faction) {
        const Def* def = defs_.find("Factions", faction);
        std::string label = def != nullptr ? def->label() : faction;
        return label.rfind("the ", 0) == 0 ? label : "the " + label;
    };
    std::string goods;
    const Visit* visit = trade_.convoy(c.visit);
    const std::vector<TradeLine>& lines = !c.spoils.empty() || visit == nullptr ? c.spoils : visit->stock;
    // The three that are worth most.
    std::vector<std::pair<float, std::string>> top;
    for (const TradeLine& l : lines) {
        const Def* def = defs_.find("Things", l.thing);
        top.emplace_back(-valueOf({l}), def != nullptr ? def->label() : l.thing);
    }
    std::sort(top.begin(), top.end());
    for (size_t i = 0; i < std::min<size_t>(3, top.size()); ++i) {
        goods += (i == 0 ? "" : i + 1 == std::min<size_t>(3, top.size()) ? " and " : ", ") + top[i].second;
    }
    goods = goods.empty() ? "goods" : goods;
    const std::string robbers = c.robbers.empty() ? "robbers" : name(c.robbers);
    convoyReplace(text, "{faction}", name(c.faction));
    convoyReplace(text, "{Faction}", convoyCapital(name(c.faction)));
    convoyReplace(text, "{robbers}", robbers);
    convoyReplace(text, "{Robbers}", convoyCapital(robbers));
    convoyReplace(text, "{goods}", goods);
    convoyReplace(text, "{Goods}", convoyCapital(goods));
    convoyReplace(text, "{from}", economy_ != nullptr ? economy_->townName(c.from) : std::string("somewhere"));
    convoyReplace(text, "{to}", economy_ != nullptr ? economy_->townName(c.to) : std::string("somewhere"));
    convoyReplace(text, "{silver}", std::to_string(payFor(c)));
    return text;
}

// `mood`: below 0 it is bad news, above it good.
void ConvoySystem::tell(const Convoy& c, const char* what, float mood) {
    const auto it = rules_.say.find(what);
    if (events_ == nullptr || it == rules_.say.end()) {
        return;
    }
    Event e;
    e.type = EventType::ConvoyNews;
    e.squad = c.visit;
    e.thing = c.leader;
    e.amount = mood;
    float x = 0.0f;
    float y = 0.0f;
    if (leaderAt(c, x, y)) {
        e.cell = CellPos{std::clamp(static_cast<int>(x), 0, map_.width() - 1), std::clamp(static_cast<int>(y), 0, map_.height() - 1), 0};
    }
    e.message = words(c, it->second);
    events_->push_back(std::move(e));
}

void ConvoySystem::hurtFeelings(const Convoy& c, float owner, float other, const char* why) {
    std::string ignored;
    trade_.adjustGoodwill(c.faction, owner, ignored, why);
    if (world_ == nullptr || economy_ == nullptr) {
        return;
    }
    const int tile = economy_->state().towns[static_cast<size_t>(c.to)].tile;
    const int settlement = tile >= 0 ? world_->tile(tile).settlement : kNoSettlement;
    if (settlement != kNoSettlement) {
        const std::string& waits = world_->settlements()[static_cast<size_t>(settlement)].faction;
        if (waits != c.faction) {
            trade_.adjustGoodwill(waits, other, ignored, why);
        }
    }
}

// ---- Who passes ----------------------------------------------------------------------------------------------------

namespace {

// How far a load goes out of its way to call on the colony, and how long nobody must have called before one does.
struct ConvoyRound {
    int tiles = 0;
    float everyHours = 0.0f;
};

ConvoyRound convoyRound(const DefDatabase& defs) {
    ConvoyRound r;
    if (const Def* d = defs.find("Rules", "ConvoyRules")) {
        r.tiles = std::clamp(static_cast<int>(d->integer("detourTiles", 0)), 0, 60);
        r.everyHours = std::clamp(static_cast<float>(d->number("detourEveryHours", 0.0)), 0.0f, 10000.0f);
    }
    return r;
}

}  // namespace

bool ConvoySystem::passes(const EconomyFreight& f, bool anyTime, ConvoyPassage& p) const {
    if (f.train || economy_ == nullptr || world_ == nullptr) {
        return false;
    }
    const ConvoyRound round = convoyRound(defs_);
    // Too far off to be worth looking for its road.
    const auto away = [this](int tile) {
        int dx = std::abs(world_->tileX(tile) - world_->tileX(tile_));
        dx = std::min(dx, world_->width() - dx);
        return dx + std::abs(world_->tileY(tile) - world_->tileY(tile_));
    };
    const int a = economy_->state().towns[static_cast<size_t>(f.from)].tile;
    const int b = economy_->state().towns[static_cast<size_t>(f.to)].tile;
    int across = std::abs(world_->tileX(a) - world_->tileX(b));
    across = std::min(across, world_->width() - across);
    if (away(a) + away(b) > 2 * (across + std::abs(world_->tileY(a) - world_->tileY(b))) + 12 + (home_ ? 4 * round.tiles : 0)) {
        return false;
    }
    const int place = economy_->placeOf(f, now());
    if (place < 0 && !anyTime) {
        return false;
    }
    const std::vector<int>& way = economy_->route(f.from, f.to, false);
    const auto on = std::find(way.begin(), way.end(), tile_);
    if (on != way.end()) {
        const int i = static_cast<int>(on - way.begin());
        if (place != i && !anyTime) {
            return false;
        }
        p.in = i > 0 ? world_->directionTo(tile_, way[static_cast<size_t>(i - 1)]) : -1;
        p.out = i + 1 < static_cast<int>(way.size()) ? world_->directionTo(tile_, way[static_cast<size_t>(i + 1)]) : -1;
        p.next = i + 1;
        p.call = p.out < 0;
        return p.in >= 0 || p.out >= 0;
    }
    if (!home_ || (!anyTime && now() < state_.nextCall)) {
        return false;
    }
    // It goes past next door: near enough to come by and trade.
    int first = -1;
    int last = -1;
    for (int i = 0; i < static_cast<int>(way.size()); ++i) {
        if (world_->directionTo(tile_, way[static_cast<size_t>(i)]) >= 0) {
            first = first < 0 ? i : first;
            last = i;
        }
    }
    if (first < 0) {
        // A colony far from every road is still worth a detour now and then, when nobody has called for a good while.
        const int64_t quiet = static_cast<int64_t>((round.everyHours - rules_.callEveryHours) * static_cast<float>(kSecondsPerHour));
        if (round.tiles <= 0 || (!anyTime && now() < state_.nextCall + quiet)) {
            return false;
        }
        const auto gap = [this](int from, int to) {
            int dx = world_->tileX(to) - world_->tileX(from);
            dx += dx > world_->width() / 2 ? -world_->width() : dx < -world_->width() / 2 ? world_->width() : 0;
            return std::pair<int, int>{dx, world_->tileY(to) - world_->tileY(from)};
        };
        int close = -1;
        int least = round.tiles + 1;
        for (int i = 0; i < static_cast<int>(way.size()); ++i) {
            const auto [dx, dy] = gap(tile_, way[static_cast<size_t>(i)]);
            if (std::max(std::abs(dx), std::abs(dy)) < least) {
                least = std::max(std::abs(dx), std::abs(dy));
                close = i;
            }
        }
        if (close < 0 || (!anyTime && std::abs(place - close) > 2)) {
            return false;
        }
        const auto towards = [&](int tile) {  // the side of the map that faces it
            const auto [dx, dy] = gap(tile_, tile);
            const int sx = 2 * std::abs(dx) >= std::abs(dy) ? (dx > 0) - (dx < 0) : 0;
            const int sy = 2 * std::abs(dy) >= std::abs(dx) ? (dy > 0) - (dy < 0) : 0;
            for (int d = 0; d < 8; ++d) {
                if (World::kNeighbourDx[d] == sx && World::kNeighbourDy[d] == sy) {
                    return d;
                }
            }
            return 0;
        };
        p.in = towards(way[static_cast<size_t>(close)]);
        p.out = towards(b);
        p.next = close;
        p.call = true;
        return true;
    }
    if (!anyTime && (place < first || place > last)) {
        return false;
    }
    p.in = world_->directionTo(tile_, way[static_cast<size_t>(first)]);
    p.out = world_->directionTo(tile_, way[static_cast<size_t>(last)]);
    p.next = last;
    p.call = true;
    return true;
}

void ConvoySystem::look() {
    const auto busyWith = std::count_if(state_.convoys.begin(), state_.convoys.end(), [](const Convoy& c) { return c.phase != ConvoyPhase::Lost; });
    if (busyWith >= rules_.most) {
        return;
    }
    std::vector<uint32_t> ids;
    for (const EconomyFreight& f : economy_->state().freight) {
        if (f.id != 0 && !f.train && f.held < 0 && f.met != tile_) {
            ids.push_back(f.id);
        }
    }
    for (const uint32_t id : ids) {
        const EconomyFreight f = *economy_->freight(id);
        ConvoyPassage p;
        if (!passes(f, false, p)) {
            continue;
        }
        std::string ignored;
        if (come(f, p, ignored)) {
            return;  // one at a time
        }
        economy_->hold(id, tile_);  // no way over this ground: it has gone by
        economy_->letGo(id, p.next);
    }
}

bool ConvoySystem::bring(uint32_t freight, std::string& error, bool anywhere) {
    const EconomyFreight* f = economy_ != nullptr ? economy_->freight(freight) : nullptr;
    if (f == nullptr || f->held >= 0) {
        error = "no such load on the road";
        return false;
    }
    if (f->train) {
        error = "it goes by train";
        return false;
    }
    ConvoyPassage p;
    if (!passes(*f, true, p)) {
        error = "its way doesn't come through here";
        if (!anywhere) {
            return false;
        }
        // Over the map by whatever two sides there is a way between, and on from where it was.
        const EconomyFreight load = *f;
        const int last = static_cast<int>(economy_->route(load.from, load.to, false).size()) - 1;
        for (int in = 0; in < 8; ++in) {
            for (int out = 7; out >= 0; --out) {
                p.in = in;
                p.out = out;
                p.next = std::clamp(economy_->placeOf(load, now()), 0, std::max(0, last));
                p.call = home_;
                if (in != out && come(load, p, error)) {
                    return true;
                }
            }
        }
        return false;
    }
    return come(EconomyFreight(*f), p, error);
}

std::vector<TradeLine> ConvoySystem::goodsOf(const EconomyFreight& f, float& worth) {
    std::vector<TradeLine> out;
    worth = 0.0f;
    for (const auto& [good, amount] : f.goods) {
        const std::vector<std::string>& list = wares_[static_cast<size_t>(good)];
        if (list.empty()) {
            continue;
        }
        // Two different things of a kind, where there are two; a small load is one.
        const int kinds = amount > 150.0f && list.size() > 1 ? 2 : 1;
        for (int k = 0; k < kinds; ++k) {
            const float share = amount / static_cast<float>(kinds);
            const Def* pick = nullptr;
            for (int attempt = 0; attempt < 8; ++attempt) {
                const Def* def = defs_.find("Things", list[rng_.below(static_cast<uint32_t>(list.size()))]);
                if (pick == nullptr || (def->number("stats.marketValue", 0.0) < pick->number("stats.marketValue", 0.0))) {
                    pick = def;
                }
                if (pick->number("stats.marketValue", 0.0) <= static_cast<double>(share) * 1.1) {
                    break;
                }
            }
            const float each = static_cast<float>(pick->number("stats.marketValue", 1.0));
            const int count = std::max(1, static_cast<int>(std::lround(share / each)));
            out.push_back(TradeLine{pick->defName(), count});
            worth += each * static_cast<float>(count);
        }
    }
    return out;
}

// Its way over the map: along the roads where there are some, in from one side and out by the other. `wide`: a wagon has to get
// through. `road`: most of it is one.
bool ConvoySystem::wayOver(int in, int out, bool call, bool wide, const AircraftSpec* truck, std::vector<CellPos>& path, int& callAt, bool& road) const {
    ConvoyPassage p;
    p.in = in;
    p.out = out;
    p.call = call;
    return world_ != nullptr && (in >= 0 || out >= 0) && plan(p, wide, truck, path, callAt, road);
}

bool ConvoySystem::plan(const ConvoyPassage& p, bool wide, const AircraftSpec* truck, std::vector<CellPos>& path, int& callAt, bool& road) const {
    const int nx = map_.width() / kConvoyNode;
    const int ny = map_.height() / kConvoyNode;
    if (nx < 8 || ny < 8) {
        return false;
    }
    const size_t n = static_cast<size_t>(nx * ny);
    DefId floors[4];
    int k = 0;
    for (const char* name : {"PackedDirt", "Flagstone", "BrokenAsphalt", "RoadAsphalt"}) {
        floors[k++] = defs_.idOf("Terrain", name);
    }
    std::vector<uint8_t> cost(n, 0);  // 0: closed
    std::vector<uint8_t> paved(n, 0);
    const uint8_t* trunks = map_.groundTrunks();
    for (int by = 0; by < ny; ++by) {
        for (int bx = 0; bx < nx; ++bx) {
            int shut = 0;
            int trees = 0;
            int on = 0;
            int stands = 0;  // what stands on the road itself
            for (int y = by * kConvoyNode; y < (by + 1) * kConvoyNode; ++y) {
                for (int x = bx * kConvoyNode; x < (bx + 1) * kConvoyNode; ++x) {
                    const CellPos c{x, y, 0};
                    const bool closed = !map_.walkable(c) || map_.isDoor(c) || map_.obstacleDm(c) > 0;
                    shut += closed ? 1 : 0;
                    trees += trunks != nullptr && trunks[static_cast<size_t>(map_.index(c))] != 0 ? 1 : 0;
                    const DefId floor = floors_.at(c);
                    if (floor.valid() && (floor == floors[0] || floor == floors[1] || floor == floors[2] || floor == floors[3])) {
                        ++on;
                        stands += closed ? 1 : 0;
                    }
                }
            }
            const size_t i = static_cast<size_t>(by * nx + bx);
            const bool street = on >= 4;
            // Wheels keep to the road, whatever grows beside it; off it they need all of the ground clear.
            if (wide ? (street ? stands * 4 > on : shut > 0 || trees > 0) : shut > 6) {
                continue;
            }
            paved[i] = street ? 1 : 0;
            cost[i] = static_cast<uint8_t>((street ? 4 : 10) + (street ? 0 : 3 * std::min(4, trees)) + 2 * (street ? stands : shut));
        }
    }
    // A truck stops at a rise it can't step up (AircraftSystem::drive), and stood backing off and trying again for hours: its road
    // has no steeper climb than most of that, from block to block. Down is no matter.
    const auto tooSteep = [&](int fromX, int fromY, int toX, int toY) {
        if (truck == nullptr) {
            return false;
        }
        const float x0 = static_cast<float>(fromX * kConvoyNode) + 2.0f;
        const float y0 = static_cast<float>(fromY * kConvoyNode) + 2.0f;
        const float x1 = static_cast<float>(toX * kConvoyNode) + 2.0f;
        const float y1 = static_cast<float>(toY * kConvoyNode) + 2.0f;
        const float len = convoyDist(x0, y0, x1, y1);
        const float nose = truck->wheelBase * 0.5f;
        for (float m = 0.0f; m < len; m += 1.0f) {
            const float x = x0 + (x1 - x0) * m / len;
            const float y = y0 + (y1 - y0) * m / len;
            if (map_.heightAt(x + (x1 - x0) * nose / len, y + (y1 - y0) * nose / len) - map_.heightAt(x, y) > kConvoyClimbShare * truck->stepUp) {
                return true;
            }
        }
        return false;
    };
    const auto side = [&](int dir, std::vector<std::pair<int, int>>& out) {  // node, what it costs to begin there
        const int dx = World::kNeighbourDx[dir];
        const int dy = World::kNeighbourDy[dir];
        const WorldSite site = world_->siteFor(tile_);
        const float cross = site.roadCross[static_cast<size_t>(dir)];
        const float want = cross > 0.0f ? cross : dx != 0 && dy != 0 ? (dx > 0 ? 0.85f : 0.15f) : 0.5f;
        // Round the rim, so a side that is all rock is walked round: it comes in at the nearest open ground instead.
        const auto rim = [nx, ny](int x, int y) {
            return y == 0 ? x : x == nx - 1 ? nx - 1 + y : y == ny - 1 ? 2 * (nx - 1) + ny - 1 - x : 2 * (nx - 1) + 2 * (ny - 1) - y;
        };
        const int round = 2 * (nx - 1) + 2 * (ny - 1);
        const int along = static_cast<int>(want * static_cast<float>((dy != 0 ? nx : ny) - 1));
        const int aim = dy != 0 ? rim(along, dy > 0 ? ny - 1 : 0) : rim(dx > 0 ? nx - 1 : 0, along);
        for (int y = 0; y < ny; ++y) {
            for (int x = 0; x < nx; x += y == 0 || y == ny - 1 ? 1 : nx - 1) {
                const int i = y * nx + x;
                if (cost[static_cast<size_t>(i)] == 0) {
                    continue;
                }
                int off = std::abs(rim(x, y) - aim);
                off = std::min(off, round - off);
                const bool own = (dy != 0 && y == (dy > 0 ? ny - 1 : 0)) || (dx != 0 && x == (dx > 0 ? nx - 1 : 0));
                // A little to one side is cheap; further off costs more than crossing the map does, or it would cut the corner.
                out.emplace_back(i, (own ? 0 : 4000) + 6 * std::min(off, 6) + 16 * std::max(0, off - 6));
            }
        }
    };
    const auto spot = [&](float x, float y, float nearM, float farM, std::vector<std::pair<int, int>>& out) {
        for (int i = 0; i < nx * ny; ++i) {
            const float d = convoyDist(static_cast<float>(i % nx * kConvoyNode) + 2.0f, static_cast<float>(i / nx * kConvoyNode) + 2.0f, x, y);
            if (cost[static_cast<size_t>(i)] != 0 && d >= nearM && d <= farM) {
                out.emplace_back(i, static_cast<int>(2.0f * d));
            }
        }
    };
    // The middle of the place it calls at or starts from.
    float mx = static_cast<float>(map_.width()) * 0.5f;
    float my = static_cast<float>(map_.height()) * 0.5f;
    if (home_) {
        raids_.colonyMiddle(mx, my);
    }
    for (const Visit& v : trade_.state().visits) {
        if (v.kind == VisitKind::Settlement && v.range > 0) {
            mx = convoyMid(v.spot.x);
            my = convoyMid(v.spot.y);
        }
    }
    const auto leg = [&](const std::vector<std::pair<int, int>>& from, const std::vector<std::pair<int, int>>& to, std::vector<int>& nodes) {
        std::vector<int> best(n, -1);
        std::vector<int> came(n, -1);
        std::vector<int> goal(n, -1);
        for (const auto& [i, c] : to) {
            goal[static_cast<size_t>(i)] = c;
        }
        using Entry = std::pair<int, int>;
        std::priority_queue<Entry, std::vector<Entry>, std::greater<Entry>> open;
        for (const auto& [i, c] : from) {
            best[static_cast<size_t>(i)] = c;
            open.push({c, i});
        }
        int end = -1;
        int least = std::numeric_limits<int>::max();
        while (!open.empty()) {
            const auto [c, i] = open.top();
            open.pop();
            if (c > best[static_cast<size_t>(i)]) {
                continue;
            }
            if (c >= least) {
                break;
            }
            if (goal[static_cast<size_t>(i)] >= 0 && c + goal[static_cast<size_t>(i)] < least) {
                least = c + goal[static_cast<size_t>(i)];
                end = i;
            }
            const int x = i % nx;
            const int y = i / nx;
            for (int d = 0; d < 8; ++d) {
                const int tx = x + World::kNeighbourDx[d];
                const int ty = y + World::kNeighbourDy[d];
                if (tx < 0 || ty < 0 || tx >= nx || ty >= ny) {
                    continue;
                }
                const size_t t = static_cast<size_t>(ty * nx + tx);
                const bool slant = tx != x && ty != y;
                if (cost[t] == 0 || (slant && !(paved[static_cast<size_t>(i)] != 0 && paved[t] != 0) &&
                                     (cost[static_cast<size_t>(y * nx + tx)] == 0 || cost[static_cast<size_t>(ty * nx + x)] == 0))) {
                    continue;
                }
                const int total = c + cost[t] * (slant ? 14 : 10) / 10;
                if ((best[t] < 0 || total < best[t]) && !tooSteep(x, y, tx, ty)) {
                    best[t] = total;
                    came[t] = i;
                    open.push({total, static_cast<int>(t)});
                }
            }
        }
        if (end < 0) {
            return false;
        }
        const size_t start = nodes.size();
        for (int i = end; i >= 0; i = came[static_cast<size_t>(i)]) {
            nodes.push_back(i);
        }
        std::reverse(nodes.begin() + static_cast<std::ptrdiff_t>(start), nodes.end());
        return true;
    };
    const int out = p.out >= 0 ? p.out : p.in;  // one that has come for the town here goes home the way it came
    std::vector<std::pair<int, int>> from;
    std::vector<std::pair<int, int>> to;
    if (p.in >= 0) {
        side(p.in, from);
    } else {
        spot(mx, my, 0.0f, 24.0f, from);
    }
    side(out, to);
    std::vector<int> nodes;
    size_t called = 0;
    if (p.call) {
        std::vector<std::pair<int, int>> stop;
        for (const float reach : {30.0f, 60.0f, 120.0f}) {
            if (stop.empty()) {
                spot(mx, my, home_ ? 14.0f : 0.0f, reach, stop);
            }
        }
        if (!leg(from, stop, nodes)) {
            return false;
        }
        called = nodes.size() - 1;
        if (!leg({{nodes.back(), 0}}, to, nodes)) {
            return false;
        }
    } else if (!leg(from, to, nodes)) {
        return false;
    }
    int streets = 0;
    for (const int i : nodes) {
        streets += paved[static_cast<size_t>(i)];
    }
    road = streets * 10 >= static_cast<int>(nodes.size()) * 6;
    // Its corners: where the way bends, and every sixth block of a straight.
    path.clear();
    callAt = -1;
    int since = 0;
    for (size_t i = 0; i < nodes.size(); ++i) {
        ++since;
        const bool ends = i == 0 || i + 1 == nodes.size() || (p.call && i == called);
        const bool bends = !ends && nodes[i] - nodes[i - 1] != nodes[i + 1] - nodes[i];
        if (!ends && since < (wide ? 2 : 6) && !(bends && since >= 2)) {
            continue;
        }
        since = 0;
        // The middle of the block, or the open cell of it nearest to that.
        const int bx = nodes[i] % nx * kConvoyNode;
        const int by = nodes[i] / nx * kConvoyNode;
        CellPos pick{-1, -1, 0};
        float bestM = 100.0f;
        const bool rim = i == 0 || i + 1 == nodes.size();
        const bool street = paved[static_cast<size_t>(nodes[i])] != 0;
        float sumX = 0.0f;
        float sumY = 0.0f;
        int on = 0;
        const auto onStreet = [&](CellPos c) {
            const DefId floor = floors_.at(c);
            return floor.valid() && (floor == floors[0] || floor == floors[1] || floor == floors[2] || floor == floors[3]);
        };
        for (int j = 0; street && j < kConvoyNode * kConvoyNode; ++j) {
            const CellPos c{bx + j % kConvoyNode, by + j / kConvoyNode, 0};
            if (onStreet(c)) {
                sumX += convoyMid(j % kConvoyNode);
                sumY += convoyMid(j / kConvoyNode);
                ++on;
            }
        }
        const float midX = on > 0 ? sumX / static_cast<float>(on) : 2.0f;
        const float midY = on > 0 ? sumY / static_cast<float>(on) : 2.0f;
        const float wx = rim && bx == 0 ? 0.0f : rim && bx + kConvoyNode >= map_.width() ? 4.0f : midX;
        const float wy = rim && by == 0 ? 0.0f : rim && by + kConvoyNode >= map_.height() ? 4.0f : midY;
        for (int y = 0; y < kConvoyNode; ++y) {
            for (int x = 0; x < kConvoyNode; ++x) {
                const CellPos c{bx + x, by + y, 0};
                const float d = convoyDist(convoyMid(x), convoyMid(y), wx, wy) + (street && !onStreet(c) ? 5.0f : 0.0f);
                if (d < bestM && map_.walkable(c) && !map_.isDoor(c) && map_.obstacleDm(c) == 0) {
                    bestM = d;
                    pick = c;
                }
            }
        }
        if (pick.x < 0) {
            continue;
        }
        path.push_back(pick);
        if (p.call && i == called) {
            callAt = static_cast<int>(path.size()) - 1;
        }
    }
    Regions& regions = map_.regions();
    for (size_t i = 1; i < path.size(); ++i) {
        if (!regions.canReach(path[0], path[i])) {
            return false;
        }
    }
    return path.size() >= 2;
}

bool ConvoySystem::come(const EconomyFreight& f, const ConvoyPassage& p, std::string& error) {
    const int home = economy_->state().towns[static_cast<size_t>(f.from)].tile;
    const int settlement = home >= 0 ? world_->tile(home).settlement : kNoSettlement;
    if (settlement == kNoSettlement) {
        error = "nobody sends it";
        return false;
    }
    Convoy c;
    c.faction = world_->settlements()[static_cast<size_t>(settlement)].faction;
    const Def* faction = defs_.find("Factions", c.faction);
    if (faction == nullptr || !faction->flag("canTrade")) {
        error = "its people don't trade";
        return false;
    }
    if (trade_.hostile(c.faction) && p.call && home_) {
        error = "they keep away from the colony";
        return false;
    }
    const auto way = rules_.wayByTech.find(faction->text("techLevel"));
    c.way = way != rules_.wayByTech.end() ? way->second : ConvoyWay::Pack;
    bool road = false;
    if (c.way != ConvoyWay::Pack && (!plan(p, true, c.way == ConvoyWay::Truck ? aircraft_.spec(defs_.idOf("Things", rules_.truck)) : nullptr, c.path, c.callAt, road) || !road)) {
        c.way = ConvoyWay::Pack;  // no road for wheels
    }
    if (c.way == ConvoyWay::Pack && !plan(p, false, nullptr, c.path, c.callAt, road)) {
        error = "there is no way over this ground";
        return false;
    }
    if (p.in < 0 && colonyNear(convoyMid(c.path[0].x), convoyMid(c.path[0].y), 40.0f) > 0) {
        error = "nobody packs up a load in front of the colony's people";
        return false;
    }
    std::vector<TradeLine> goods = goodsOf(f, c.worth);
    if (goods.empty()) {
        error = "it carries nothing";
        return false;
    }
    const auto many = [&](float each, int most) { return std::clamp(static_cast<int>(std::ceil(c.worth / each)), 1, most); };
    const int carriers = c.way == ConvoyWay::Truck   ? many(rules_.worthEachTruck, rules_.mostTrucks)
                         : c.way == ConvoyWay::Wagon ? many(rules_.worthEachWagon, rules_.mostWagons)
                                                     : many(rules_.worthEachBeast, rules_.mostBeasts);
    const int traders = c.way == ConvoyWay::Truck ? carriers : 1 + std::min(2, (carriers - 1) / 2);
    const int guards = std::clamp(static_cast<int>(std::lround(c.worth / rules_.worthEachGuard)), rules_.guardsMin, rules_.guardsMax);
    const int silver = rules_.silverMin + static_cast<int>(rng_.below(static_cast<uint32_t>(rules_.silverMax - rules_.silverMin + 1)));
    if (!trade_.startConvoy(c.faction, rules_.traderKind, c.path[0], traders, guards, std::move(goods), silver, f.to, c.visit, error)) {
        return false;
    }
    c.freight = f.id;
    c.from = f.from;
    c.to = f.to;
    c.next = p.next;
    c.arrives = p.out < 0;
    c.corner = 1;
    c.cameAt = now();
    c.quietSince = now();
    c.hired = f.guarded;
    c.leader = trade_.convoy(c.visit)->trader;
    economy_->hold(f.id, tile_);
    if (home_ && p.call) {
        state_.nextCall = now() + static_cast<int64_t>(rules_.callEveryHours * static_cast<float>(kSecondsPerHour));
    }
    // The column: its trail runs back over the edge it comes in by, so the animals come in one behind the other.
    const float hx = convoyMid(c.path[0].x);
    const float hy = convoyMid(c.path[0].y);
    float dx = convoyMid(c.path[1].x) - hx;
    float dy = convoyMid(c.path[1].y) - hy;
    if (p.in >= 0) {
        dx = -static_cast<float>(World::kNeighbourDy[p.in] != 0 ? 0 : World::kNeighbourDx[p.in]);
        dy = -static_cast<float>(World::kNeighbourDy[p.in]);
    }
    const float len = std::max(0.01f, std::sqrt(dx * dx + dy * dy));
    for (int i = 120; i >= 0; --i) {
        const float back = static_cast<float>(i) * kConvoyTrailM;
        c.trail.emplace_back(hx - dx / len * back, hy - dy / len * back);
    }
    const float temperature = world_->tile(tile_).temperature;
    const std::vector<std::string>& herd = c.way == ConvoyWay::Wagon ? rules_.draught
                                           : temperature > 22.0f     ? rules_.beastsHot
                                           : temperature < 4.0f      ? rules_.beastsCold
                                                                     : rules_.beasts;
    if (!herd.empty()) {
        c.beast = herd[rng_.below(static_cast<uint32_t>(herd.size()))];
    }
    std::vector<Entity> people;
    crew(c, people);
    size_t driver = 0;
    for (int i = 0; i < carriers; ++i) {
        ConvoyCarrier k;
        k.wagon = c.way == ConvoyWay::Wagon;
        k.back = kConvoyBeastFirstM + static_cast<float>(i) * (k.wagon ? kConvoyWagonGapM : kConvoyBeastGapM);
        if (c.way == ConvoyWay::Truck) {
            const DefId truck = defs_.idOf("Things", rules_.truck);
            float x = 0.0f;
            float y = 0.0f;
            trailAt(c, static_cast<float>(i) * kConvoyTruckGapM, x, y);
            std::string ignored;
            // The ones behind stand beside the road until there is room: nothing is made past the edge.
            x = std::clamp(x, 3.0f, static_cast<float>(map_.width()) - 3.0f);
            y = std::clamp(y, 3.0f, static_cast<float>(map_.height()) - 3.0f);
            x += dy / len * 3.4f * static_cast<float>(i);
            y -= dx / len * 3.4f * static_cast<float>(i);
            while (driver < people.size() && trade_.convoy(c.visit) != nullptr &&
                   things_.registry().get<Visitor>(people[driver]).role == VisitorRole::Guard) {
                ++driver;
            }
            if (!truck.valid() || driver >= people.size() ||
                !aircraft_.spawn(truck, x, y, std::atan2(dy, dx), trade_.convoy(c.visit)->side, k.craft, ignored)) {
                continue;
            }
            riding_.mountCraft(people[driver], k.craft, 0, false, ignored);
            ++driver;
            k.here = true;
        }
        c.carriers.push_back(k);
    }
    // Whether robbers have heard of it, and when they come.
    const float chance = rules_.ambushChance + rules_.ambushPerWorth * c.worth;
    if (!peace_ && rng_.unit() < chance && (!busy_ || !busy_())) {
        float length = 0.0f;
        for (size_t i = 1; i < c.path.size(); ++i) {
            length += convoyDist(convoyMid(c.path[i - 1].x), convoyMid(c.path[i - 1].y), convoyMid(c.path[i].x), convoyMid(c.path[i].y));
        }
        c.ambushAt = now() + static_cast<int64_t>((0.15f + 0.35f * rng_.unit()) * length / 0.1f);
    }
    const uint32_t visit = c.visit;
    state_.convoys.push_back(std::move(c));
    lead(state_.convoys.back());
    follow();
    tell(*find(visit), "comes", 0.0f);
    return true;
}

// ---- Goods trains --------------------------------------------------------------------------------------------------

// The way a load that goes by rail runs over a line: 1 away from the city, -1 towards it, 0 not by this line or not over here.
static int convoyRailWay(const std::vector<int>& line, const std::vector<int>& way, int tile) {
    if (way.size() < 2 || std::find(way.begin(), way.end(), tile) == way.end()) {
        return 0;
    }
    const auto a = std::find(line.begin(), line.end(), way.front());
    const auto b = std::find(line.begin(), line.end(), way.back());
    return a == line.end() || b == line.end() ? 0 : a < b ? 1 : -1;
}

const EconomyFreight* ConvoySystem::loadFor(int line, bool outward) const {
    if (economy_ == nullptr || world_ == nullptr || line < 0 || line >= static_cast<int>(world_->railLines().size())) {
        return nullptr;
    }
    for (const EconomyFreight& f : economy_->state().freight) {
        if (f.id != 0 && f.train && f.held < 0 && f.met != tile_ && now() >= f.left * kSecondsPerDay &&
            convoyRailWay(world_->railLines()[static_cast<size_t>(line)], economy_->route(f.from, f.to, true), tile_) == (outward ? 1 : -1)) {
            return &f;
        }
    }
    return nullptr;
}

void ConvoySystem::lookForTrains() {
    std::vector<TrainPass> due;
    trains_->due(due);
    for (const HeldTrain& h : trains_->held()) {  // stopped by something on the line
        std::erase_if(due, [&](const TrainPass& p) { return p.line == h.line && p.number == h.number; });
        if (h.speed <= 0.0f && h.going == 0) {
            TrainPass p;
            p.line = h.line;
            p.number = h.number;
            p.outward = h.outward;
            p.standing = true;
            due.push_back(p);
        }
    }
    for (const TrainPass& p : due) {
        if (std::any_of(state_.convoys.begin(), state_.convoys.end(), [&](const Convoy& c) { return c.line == p.line && c.number == p.number; })) {
            continue;
        }
        const EconomyFreight* load = loadFor(p.line, p.outward);
        if (load == nullptr && p.standing) {  // at either end of its line it stands facing the way it came, and loads for the way back
            const std::vector<int>& line = world_->railLines()[static_cast<size_t>(p.line)];
            if (tile_ == line.front() || tile_ == line.back()) {
                load = loadFor(p.line, !p.outward);
            }
        }
        if (load == nullptr) {
            continue;
        }
        if (p.standing) {
            std::string ignored;
            comeByTrain(EconomyFreight(*load), p, ignored);
            return;
        }
        if (!p.front || trains_->heldTrain(p.line, p.number) != nullptr) {
            continue;
        }
        // It is coming. Something on the line stops it, or robbers do.
        const float half = trains_->rules().trainM() * 0.5f;
        const float at = trains_->along(p);
        const float way = p.outward ? 1.0f : -1.0f;
        float stop = 0.0f;
        if (trains_->blocked()) {
            if (!trains_->stopShort(p.line, p.outward, stop)) {
                continue;
            }
        } else if (!peace_ && at * way < 0.0f && (!busy_ || !busy_()) &&
                   static_cast<float>(splitMix64(static_cast<uint64_t>(load->id) * 0x9E3779B97F4A7C15ULL ^ static_cast<uint64_t>(tile_)) >> 40) /
                           static_cast<float>(1ULL << 24) <
                       rules_.trainAmbushChance) {
            TrainPass middle = p;
            middle.s = 0.0f;
            stop = trains_->openNear(p.line, trains_->along(middle));  // the middle of the map, on open ground
        } else {
            continue;
        }
        const float edge = p.outward ? -half : 0.0f;
        if ((stop - at) * way < half || (p.outward && stop < half + edge)) {
            continue;  // no room for it to stand on the map
        }
        trains_->hold(p.line, p.number, p.outward, at, p.speed, stop);
    }
}

bool ConvoySystem::comeByTrain(const EconomyFreight& f, const TrainPass& pass, std::string& error) {
    const TrainView* train = trains_->train(pass.line, pass.number);
    const int home = economy_->state().towns[static_cast<size_t>(f.from)].tile;
    const int settlement = home >= 0 ? world_->tile(home).settlement : kNoSettlement;
    if (train == nullptr || settlement == kNoSettlement) {
        error = "no train";
        return false;
    }
    Convoy c;
    c.way = ConvoyWay::Train;
    c.phase = ConvoyPhase::Halted;
    c.faction = world_->settlements()[static_cast<size_t>(settlement)].faction;
    c.line = pass.line;
    c.number = pass.number;
    c.kept = trains_->heldTrain(pass.line, pass.number) != nullptr;
    // The crew stands beside the goods cars, off the line.
    const size_t middle = train->cars.size() / 2;
    const RailPose& pose = train->cars[middle].pose;
    CellPos beside{-1, -1, 0};
    float best = 1.0e9f;
    for (int y = static_cast<int>(pose.y) - 14; y <= static_cast<int>(pose.y) + 14; ++y) {
        for (int x = static_cast<int>(pose.x) - 14; x <= static_cast<int>(pose.x) + 14; ++x) {
            const CellPos cell{x, y, 0};
            if (!map_.inBounds(cell) || !map_.walkable(cell) || map_.isDoor(cell) || map_.obstacleDm(cell) > 0) {
                continue;
            }
            const float off = std::fabs((convoyMid(x) - pose.x) * -pose.dirY + (convoyMid(y) - pose.y) * pose.dirX);
            const float d = convoyDist(convoyMid(x), convoyMid(y), pose.x, pose.y);
            if (off >= 3.2f && d < best && !(map_.onRailway(cell) && off < 4.0f)) {
                best = d;
                beside = cell;
            }
        }
    }
    std::vector<TradeLine> goods = goodsOf(f, c.worth);
    if (beside.x < 0 || goods.empty()) {
        error = "nowhere to stand beside it";
        return false;
    }
    const int guards = std::clamp(static_cast<int>(std::lround(c.worth / rules_.worthEachGuard)), rules_.guardsMin, rules_.guardsMax);
    const int silver = rules_.silverMin + static_cast<int>(rng_.below(static_cast<uint32_t>(rules_.silverMax - rules_.silverMin + 1)));
    if (!trade_.startConvoy(c.faction, rules_.traderKind, beside, 1, guards, std::move(goods), silver, f.to, c.visit, error)) {
        return false;
    }
    const std::vector<int>& way = economy_->route(f.from, f.to, true);
    c.freight = f.id;
    c.from = f.from;
    c.to = f.to;
    c.next = std::min(static_cast<int>(way.size()) - 1, static_cast<int>(std::find(way.begin(), way.end(), tile_) - way.begin()) + 1);
    c.cameAt = now();
    c.quietSince = now();
    c.hired = f.guarded;
    c.leader = trade_.convoy(c.visit)->trader;
    c.trail.emplace_back(convoyMid(beside.x), convoyMid(beside.y));
    for (const size_t car : {middle, middle + 1}) {
        if (car + 1 < train->cars.size()) {
            ConvoyCarrier k;
            k.car = static_cast<int8_t>(car);
            k.here = true;
            c.carriers.push_back(k);
        }
    }
    economy_->hold(f.id, tile_);
    if (c.kept && !trains_->blocked()) {
        c.ambushAt = now() + 30;  // whoever stopped it isn't far
    }
    state_.convoys.push_back(std::move(c));
    tell(state_.convoys.back(), "train", 0.0f);
    return true;
}

// Its people climb aboard: they are gone from the map with it.
void ConvoySystem::aboard(Convoy& c) {
    std::vector<Entity> people;
    crew(c, people);
    for (const Entity e : people) {
        raids_.leaveMap(e);
    }
}

bool ConvoySystem::stepTrain(Convoy& c) {
    const TrainView* train = trains_ != nullptr ? trains_->train(c.line, c.number) : nullptr;
    const bool rolls = train == nullptr || !train->standing;
    if (rolls && c.phase != ConvoyPhase::Fighting) {
        if (c.phase != ConvoyPhase::Lost) {
            pay(c);
            aboard(c);
        }
        end(c);
        return false;
    }
    if (c.phase == ConvoyPhase::Fighting && !c.kept && train != nullptr) {
        c.kept = trains_->hold(c.line, c.number, train->outward, train->s, 0.0f, train->s);  // nobody drives off in a fight
    }
    if (!c.kept || c.phase == ConvoyPhase::Fighting) {
        return true;
    }
    const bool gangLeft = std::any_of(c.gang.begin(), c.gang.end(), [this](Entity e) { return things_.spawned(e) && !health_.incapacitated(e); });
    const bool full = std::any_of(c.carriers.begin(), c.carriers.end(), [](const ConvoyCarrier& k) { return k.loaded; });
    bool go = c.phase == ConvoyPhase::Lost ? !full || now() - c.quietSince > 3 * kSecondsPerHour : now() >= c.haltUntil && c.ambushAt == 0 && !gangLeft;
    const bool late = now() - c.cameAt > static_cast<int64_t>(rules_.standsHours * static_cast<float>(kSecondsPerHour));
    if (go && (!trains_->blocked() || late)) {
        const bool back = trains_->blocked();
        if (c.phase != ConvoyPhase::Lost) {
            pay(c);
            aboard(c);
        }
        trains_->letGo(c.line, c.number, back);
        end(c);
        return false;
    }
    return true;
}

// ---- On its way ----------------------------------------------------------------------------------------------------

void ConvoySystem::lead(Convoy& c) {
    entt::registry& reg = things_.registry();
    std::vector<Entity> people;
    crew(c, people);
    std::erase_if(people, [this](Entity e) { return health_.incapacitated(e); });
    if (people.empty()) {
        return;
    }
    if (c.out <= 0.0f && std::find(people.begin(), people.end(), c.leader) == people.end()) {
        c.leader = people.front();
        c.rejoin = c.way != ConvoyWay::Truck;
    }
    const float reach = c.way == ConvoyWay::Truck ? 7.0f : 2.5f;
    const int corners = static_cast<int>(c.path.size());
    if (c.out <= 0.0f) {
        const Position& pos = reg.get<Position>(c.leader);
        if (c.rejoin) {
            const auto [tx, ty] = c.trail.back();
            if (convoyDist(pos.x, pos.y, tx, ty) < 2.0f) {
                c.rejoin = false;
            } else {
                trade_.sendTo(c.leader, CellPos{static_cast<int>(tx), static_cast<int>(ty), 0});
            }
        }
        if (!c.rejoin) {
            while (c.corner < corners && convoyDist(pos.x, pos.y, convoyMid(c.path[static_cast<size_t>(c.corner)].x), convoyMid(c.path[static_cast<size_t>(c.corner)].y)) < reach) {
                ++c.corner;
                if (c.corner - 1 == c.callAt) {
                    stand(c, rules_.callHours);
                    tell(c, c.arrives ? "arrives" : "calls", 1.0f);
                    return;
                }
            }
            const CellPos last = c.path.back();
            const bool off = pos.x < reach || pos.y < reach || pos.x > static_cast<float>(map_.width()) - reach || pos.y > static_cast<float>(map_.height()) - reach;
            if (c.corner >= corners || (c.corner + 1 >= corners && off)) {
                // The leader is over the edge; the column follows it out.
                pay(c);
                c.out = 0.01f;
                const float ex = std::min(convoyMid(last.x), static_cast<float>(map_.width()) - convoyMid(last.x));
                const float ey = std::min(convoyMid(last.y), static_cast<float>(map_.height()) - convoyMid(last.y));
                c.outX = ex <= ey ? (convoyMid(last.x) < static_cast<float>(map_.width()) * 0.5f ? -1.0f : 1.0f) : 0.0f;
                c.outY = ex <= ey ? 0.0f : (convoyMid(last.y) < static_cast<float>(map_.height()) * 0.5f ? -1.0f : 1.0f);
                raids_.leaveMap(c.leader);
                c.leader = kNoEntity;
                std::erase_if(people, [this](Entity e) { return !things_.spawned(e); });
            } else if (const Fighter* f = reg.try_get<Fighter>(c.leader); f != nullptr && !(f->hasGoal && f->goal == c.path[static_cast<size_t>(c.corner)])) {
                trade_.sendTo(c.leader, c.path[static_cast<size_t>(c.corner)]);
            }
        }
    }
    // The others: drivers along the same way, guards beside the column, and off the map at its end.
    const float length = c.carriers.empty() ? 4.0f : c.carriers.back().back + (c.way == ConvoyWay::Wagon ? 2.0f * kConvoyHitchM : 2.0f);
    const size_t walkers = people.size();
    for (size_t i = 0; i < walkers; ++i) {
        const Entity e = people[i];
        if (e == c.leader) {
            continue;
        }
        const Position& pos = reg.get<Position>(e);
        const Rider* rider = reg.try_get<Rider>(e);
        if (c.out > 0.0f || rider != nullptr) {
            const float edge = rider != nullptr ? 7.0f : kConvoyEdgeM;
            const bool nearEnd = convoyDist(pos.x, pos.y, convoyMid(c.path.back().x), convoyMid(c.path.back().y)) < 12.0f;
            if (nearEnd && (pos.x < edge || pos.y < edge || pos.x > static_cast<float>(map_.width()) - edge || pos.y > static_cast<float>(map_.height()) - edge)) {
                raids_.leaveMap(e);
                continue;
            }
        }
        CellPos goal = c.path.back();
        if (c.out <= 0.0f) {
            float x = 0.0f;
            float y = 0.0f;
            float bx = 0.0f;
            float by = 0.0f;
            const bool front = i == 1;
            const float back = rider != nullptr ? static_cast<float>(i) * kConvoyTruckGapM : front ? 0.0f : length * static_cast<float>(i - 1) / static_cast<float>(std::max<size_t>(1, walkers - 1));
            trailAt(c, back, x, y);
            trailAt(c, back + 2.0f, bx, by);
            const float d = std::max(0.01f, convoyDist(x, y, bx, by));
            const float off = rider != nullptr ? 0.0f : (i % 2 == 0 ? 2.8f : -2.8f);
            const float ahead = front ? 5.0f : 2.0f;  // they are walking too
            goal = CellPos{static_cast<int>(x + (x - bx) / d * ahead - (y - by) / d * off), static_cast<int>(y + (y - by) / d * ahead + (x - bx) / d * off), 0};
            if (!map_.inBounds(goal) || !map_.walkable(goal) || map_.isDoor(goal) || !map_.regions().canReach(cellOf(pos), goal)) {
                goal = c.trail.empty() ? c.path[0] : CellPos{static_cast<int>(x), static_cast<int>(y), 0};
                if (!map_.inBounds(goal) || !map_.walkable(goal)) {
                    goal = c.path[static_cast<size_t>(std::min(c.corner, corners - 1))];
                }
            }
        }
        const Fighter* f = reg.try_get<Fighter>(e);
        if (f != nullptr && (!f->hasGoal || std::abs(f->goal.x - goal.x) + std::abs(f->goal.y - goal.y) > 2)) {
            trade_.sendTo(e, goal);
        }
    }
}

void ConvoySystem::stand(Convoy& c, float hours) {
    c.phase = ConvoyPhase::Halted;
    c.haltUntil = now() + static_cast<int64_t>(hours * static_cast<float>(kSecondsPerHour));
    Visit* visit = trade_.convoy(c.visit);
    if (visit == nullptr) {
        return;
    }
    if (things_.spawned(c.leader)) {
        const Position& pos = things_.registry().get<Position>(c.leader);
        visit->spot = cellOf(pos);
        if (c.way != ConvoyWay::Train && !c.rejoin && convoyDist(pos.x, pos.y, c.trail.back().first, c.trail.back().second) > 0.05f) {
            c.trail.emplace_back(pos.x, pos.y);
        }
        c.rejoin = c.way == ConvoyWay::Pack || c.way == ConvoyWay::Wagon;  // it may step aside to talk
    }
    for (const Entity e : visit->members) {
        if (things_.spawned(e)) {
            trade_.sendTo(e, cellOf(things_.registry().get<Position>(e)));
        }
    }
}

void ConvoySystem::goOn(Convoy& c) {
    c.phase = ConvoyPhase::Rolling;
    c.haltUntil = 0;
    if (c.arrives && c.freight != 0) {  // unloaded: it goes home empty
        economy_->deliver(c.freight);
        c.freight = 0;
        c.worth = 0.0f;
        if (Visit* visit = trade_.convoy(c.visit)) {
            visit->stock.clear();
        }
        for (ConvoyCarrier& k : c.carriers) {
            k.loaded = false;
        }
        c.ambushAt = 0;
    }
    if (c.way != ConvoyWay::Train) {
        lead(c);
    } else {
        c.phase = ConvoyPhase::Halted;
    }
}

// It lets an animal go: wild from now on, for whoever tames it.
void ConvoySystem::unhitch(Convoy&, ConvoyCarrier& k) {
    entt::registry& reg = things_.registry();
    if (reg.valid(k.beast)) {
        reg.remove<Led>(k.beast);
        reg.remove<Mount>(k.beast);
        if (Mover* mover = reg.try_get<Mover>(k.beast)) {
            const Position* pos = reg.try_get<Position>(k.beast);
            mover->path.clear();
            mover->next = 0;
            mover->vx = 0.0f;
            mover->vy = 0.0f;
            if (pos != nullptr) {
                mover->fromX = pos->x;
                mover->fromY = pos->y;
            }
        }
        if (Animal* a = reg.try_get<Animal>(k.beast)) {
            a->mode = AnimalMode::Idle;
            a->until = a->nextThink = now();
        }
    }
    k.beast = kNoEntity;
}

void ConvoySystem::follow() {
    entt::registry& reg = things_.registry();
    for (Convoy& c : state_.convoys) {
        if (c.way == ConvoyWay::Train) {
            continue;
        }
        const bool rolling = c.phase == ConvoyPhase::Rolling;
        if (rolling && c.out > 0.0f) {
            c.out += kConvoyOutM;
        } else if (rolling && !c.rejoin && things_.spawned(c.leader)) {
            const Position& pos = reg.get<Position>(c.leader);
            if (convoyDist(pos.x, pos.y, c.trail.back().first, c.trail.back().second) >= kConvoyTrailM) {
                c.trail.emplace_back(pos.x, pos.y);
                if (c.trail.size() > 260) {
                    c.trail.erase(c.trail.begin(), c.trail.begin() + 60);
                }
            }
            reg.emplace_or_replace<Checked>(c.leader, Checked{c.way == ConvoyWay::Truck ? 1.0f : kConvoyLeaderPace});
        }
        if (c.way == ConvoyWay::Truck) {
            continue;  // they drive themselves
        }
        const float w = static_cast<float>(map_.width());
        const float h = static_cast<float>(map_.height());
        const auto inside = [&](float x, float y) { return x > 0.6f && y > 0.6f && x < w - 0.6f && y < h - 0.6f; };
        for (ConvoyCarrier& k : c.carriers) {
            if (k.gone) {
                continue;
            }
            float x = 0.0f;
            float y = 0.0f;
            trailAt(c, k.back, x, y);
            if (!k.here) {
                if (!inside(x, y)) {
                    continue;
                }
                const DefId kind = defs_.idOf("Things", c.beast);
                k.beast = kind.valid() ? things_.spawn(kind, CellPos{static_cast<int>(x), static_cast<int>(y), 0}) : kNoEntity;
                if (kind.valid() && k.beast == kNoEntity) {
                    continue;  // rock or deep water at the very edge: it comes a step further in, where the leader walked
                }
                k.here = true;
                if (k.beast != kNoEntity && reg.all_of<Position, Mover, Posture>(k.beast)) {
                    Position& at = reg.get<Position>(k.beast);
                    at.x = x;
                    at.y = y;
                    reg.emplace_or_replace<Led>(k.beast, Led{c.visit});
                    reg.emplace_or_replace<Mount>(k.beast, Mount{c.leader});
                }
            }
            float dx = 0.0f;
            float dy = 0.0f;
            if (things_.spawned(k.beast)) {
                Position& at = reg.get<Position>(k.beast);
                Mover& mover = reg.get<Mover>(k.beast);
                Posture& posture = reg.get<Posture>(k.beast);
                dx = x - at.x;
                dy = y - at.y;
                const float step = std::sqrt(dx * dx + dy * dy);
                at.x = x;
                at.y = y;
                mover.vx = dx;
                mover.vy = dy;
                mover.pace = step;
                float ax = 0.0f;
                float ay = 0.0f;
                float bx = 0.0f;
                float by = 0.0f;
                trailAt(c, std::max(0.0f, k.back - 0.7f), ax, ay);
                trailAt(c, k.back + 0.7f, bx, by);
                const float len = convoyDist(ax, ay, bx, by);
                if (len > 0.05f) {
                    posture.facingX = (ax - bx) / len;
                    posture.facingY = (ay - by) / len;
                }
                if (!inside(x, y) && c.out > 0.0f) {
                    reg.remove<Led>(k.beast);
                    reg.remove<Mount>(k.beast);
                    things_.destroy(k.beast);
                    k.beast = kNoEntity;
                }
            }
            if (k.wagon) {
                float ax = 0.0f;
                float ay = 0.0f;
                float bx = 0.0f;
                float by = 0.0f;
                trailAt(c, k.back + kConvoyHitchM - 1.1f, ax, ay);
                trailAt(c, k.back + kConvoyHitchM + 1.1f, bx, by);
                const float len = convoyDist(ax, ay, bx, by);
                if (len > 0.05f) {
                    k.dirX = (ax - bx) / len;
                    k.dirY = (ay - by) / len;
                }
                const float mx = 0.5f * (ax + bx);
                const float my = 0.5f * (ay + by);
                if (k.x != 0.0f || k.y != 0.0f) {
                    k.rolled += convoyDist(mx, my, k.x, k.y);
                }
                k.x = mx;
                k.y = my;
                k.gone = c.out > 0.0f && !inside(mx, my) && k.beast == kNoEntity;
            } else {
                k.gone = c.out > 0.0f && !inside(x, y);
            }
        }
    }
}

// ---- Robbers -------------------------------------------------------------------------------------------------------

bool ConvoySystem::ambush(uint32_t visit, std::string& error) {
    Convoy* c = get(visit);
    if (c == nullptr || c->phase == ConvoyPhase::Lost || !c->gang.empty()) {
        error = "there is nothing to rob there";
        return false;
    }
    comeAsGang(*c);
    if (c->gang.empty()) {
        error = "nobody found a way in";
        return false;
    }
    return true;
}

void ConvoySystem::comeAsGang(Convoy& c) {
    c.ambushAt = 0;
    std::vector<std::string> who;
    for (const std::string& name : economy_->rules().raiders) {
        const std::string faction = raids_.foeNow(name);
        const Def* def = defs_.find("Factions", faction);
        if (def != nullptr && faction != c.faction && trade_.hostile(faction) && def->count("pawnKinds") > 0) {
            who.push_back(faction);
        }
    }
    float x = 0.0f;
    float y = 0.0f;
    if (who.empty() || !leaderAt(c, x, y)) {
        return;
    }
    c.robbers = who[rng_.below(static_cast<uint32_t>(who.size()))];
    const Def& def = *defs_.find("Factions", c.robbers);
    // In from an edge not far off, out of sight of the colony's people.
    CellPos entry{-1, -1, 0};
    float best = 1.0e9f;
    const int w = map_.width();
    const int h = map_.height();
    const CellPos target{std::clamp(static_cast<int>(x), 0, w - 1), std::clamp(static_cast<int>(y), 0, h - 1), 0};
    for (int attempt = 0; attempt < 60; ++attempt) {
        const int edge = static_cast<int>(rng_.below(4));
        const int along = static_cast<int>(rng_.below(static_cast<uint32_t>(edge % 2 == 0 ? w : h)));
        const CellPos cell = edge == 0 ? CellPos{along, h - 3, 0} : edge == 1 ? CellPos{w - 3, along, 0} : edge == 2 ? CellPos{along, 2, 0} : CellPos{2, along, 0};
        const float d = convoyDist(convoyMid(cell.x), convoyMid(cell.y), x, y);
        if (d > 45.0f && d < best && map_.walkable(cell) && map_.obstacleDm(cell) == 0 && !map_.isDoor(cell) &&
            colonyNear(convoyMid(cell.x), convoyMid(cell.y), 45.0f) == 0 && map_.regions().canReach(cell, target)) {
            best = d;
            entry = cell;
        }
    }
    if (entry.x < 0) {
        return;
    }
    const int help = colonyNear(x, y, 60.0f);
    // Enough to beat the convoy's guards, but no more than an ordinary raid would bring now (docs/design/difficulty.md), as they fight
    // whoever of the colony they meet: on day 3 six of them ran over a camp of six (simrun_visit).
    const int guards = std::max(1, able(c));
    const RaidSystem::Threat threat = raids_.threat(false);
    const int fair = static_cast<int>(std::lround(threat.difficulty / std::max(1.0f, threat.base)));
    const int wanted = static_cast<int>(std::lround(rules_.gangPerGuard * static_cast<float>(guards) + 0.6f * static_cast<float>(help)));
    const int size = std::clamp(std::min(wanted, fair), 2, rules_.gangMost);
    float total = 0.0f;
    for (size_t i = 0; i < def.count("pawnKinds"); ++i) {
        total += static_cast<float>(def.number(("pawnKinds." + std::to_string(i) + ".weight").c_str(), 1.0));
    }
    int made = 0;
    for (int ring = 0; ring < 14 && made < size; ++ring) {
        for (int oy = -ring; oy <= ring && made < size; ++oy) {
            for (int ox = -ring; ox <= ring && made < size; ++ox) {
                const CellPos cell{entry.x + ox, entry.y + oy, 0};
                if (std::max(std::abs(ox), std::abs(oy)) != ring || (cell.x + cell.y) % 2 != 0 || !map_.inBounds(cell) || !map_.walkable(cell) ||
                    map_.obstacleDm(cell) > 0 || map_.isDoor(cell) || !map_.regions().canReach(entry, cell)) {
                    continue;
                }
                float pick = rng_.unit() * total;
                std::string kind;
                for (size_t i = 0; i < def.count("pawnKinds"); ++i) {
                    const std::string at = "pawnKinds." + std::to_string(i);
                    kind = def.text((at + ".kind").c_str());
                    pick -= static_cast<float>(def.number((at + ".weight").c_str(), 1.0));
                    if (pick < 0.0f) {
                        break;
                    }
                }
                const Entity robber = raids_.makeKeeper(c.robbers, kind, cell);
                if (robber == kNoEntity) {
                    continue;
                }
                Fighter& f = fighters_.enlist(robber, "robbing");
                f.mode = FightMode::Fight;
                f.advances = true;
                f.hasGoal = true;
                f.goal = target;
                fighters_.replan(robber);
                c.gang.push_back(robber);
                ++made;
            }
        }
    }
    std::sort(c.gang.begin(), c.gang.end());
    c.gangSize = made;
    if (made > 0) {
        tell(c, "robbersSeen", -1.0f);
    }
}

void ConvoySystem::gangRuns(Convoy& c) {
    entt::registry& reg = things_.registry();
    for (const Entity e : c.gang) {
        Fighter* f = things_.spawned(e) ? reg.try_get<Fighter>(e) : nullptr;
        if (f == nullptr || f->mode == FightMode::Flee || health_.incapacitated(e)) {
            continue;
        }
        const Position& pos = reg.get<Position>(e);
        const CellPos here = cellOf(pos);
        const int w = map_.width();
        const int h = map_.height();
        const CellPos ways[4] = {{here.x, h - 1, 0}, {w - 1, here.y, 0}, {here.x, 0, 0}, {0, here.y, 0}};
        CellPos goal = here;
        int best = std::numeric_limits<int>::max();
        for (const CellPos& way : ways) {
            for (int off = 0; off <= 40; off += 2) {
                for (const int sign : {1, -1}) {
                    const bool flat = way.y == here.y;
                    const CellPos cell{flat ? way.x : way.x + sign * off, flat ? way.y + sign * off : way.y, 0};
                    const int d = std::abs(cell.x - here.x) + std::abs(cell.y - here.y);
                    if (d < best && map_.inBounds(cell) && map_.walkable(cell) && map_.regions().canReach(here, cell)) {
                        best = d;
                        goal = cell;
                    }
                }
            }
        }
        f->mode = FightMode::Flee;
        f->advances = false;
        f->hasGoal = true;
        f->goal = goal;
        fighters_.replan(e);
    }
}

void ConvoySystem::startFight(Convoy& c) {
    if (c.phase == ConvoyPhase::Fighting || c.phase == ConvoyPhase::Lost) {
        return;
    }
    c.phase = ConvoyPhase::Fighting;
    c.quietSince = now();
    c.rejoin = c.way == ConvoyWay::Pack || c.way == ConvoyWay::Wagon;
    if (!c.byColony) {
        // On the colony's side before their hands are free, or its own people would shoot at them.
        std::vector<FactionId> sides = fighters_.allies();
        sides.push_back(raids_.factionId(c.faction));
        std::sort(sides.begin(), sides.end());
        sides.erase(std::unique(sides.begin(), sides.end()), sides.end());
        fighters_.setAllies(std::move(sides));
    }
    trade_.convoyArms(c.visit, true);
}

namespace {

// Somebody of theirs and somebody of the colony's are at each other: one has the other in its sights, or is about to reach it.
bool convoyEngaged(const Things& things, const FighterSystem& fighters, const std::vector<Entity>& members) {
    const entt::registry& reg = things.registry();
    const auto at = [&](Entity e, const auto& foe) {
        const Fighter* f = reg.try_get<Fighter>(e);
        if (f == nullptr || f->target == kNoEntity || !things.spawned(f->target) || !foe(f->target)) {
            return false;
        }
        const Position& a = reg.get<Position>(e);
        const Position& b = reg.get<Position>(f->target);
        return f->canFire || convoyDist(a.x, a.y, b.x, b.y) < 12.0f;
    };
    const auto theirs = [&](Entity e) { return std::find(members.begin(), members.end(), e) != members.end(); };
    const auto ours = [&](Entity e) { return fighters.factionOf(e) == kPlayerFaction; };
    if (std::any_of(members.begin(), members.end(), [&](Entity e) { return things.spawned(e) && at(e, ours); })) {
        return true;
    }
    for (const auto [e, person, pos] : reg.view<const Colonist, const Position>().each()) {
        (void)person;
        (void)pos;
        if (ours(e) && at(e, theirs)) {
            return true;
        }
    }
    return false;
}

// One of the colony's, sent to fight, this near.
bool convoyThreatened(const Things& things, const FighterSystem& fighters, float x, float y, float reach) {
    for (const auto [e, f, pos] : things.registry().view<const Fighter, const Position>().each()) {
        if (f.drafted && pos.level == 0 && convoyDist(pos.x, pos.y, x, y) <= reach && fighters.factionOf(e) == kPlayerFaction) {
            return true;
        }
    }
    return false;
}

}  // namespace

void ConvoySystem::fight(Convoy& c) {
    const Visit* visit = trade_.convoy(c.visit);
    const int left = able(c);
    if (visit == nullptr || left == 0 || static_cast<float>(left) <= rules_.lostShare * static_cast<float>(visit->started)) {
        lose(c);
        return;
    }
    const auto up = std::count_if(c.gang.begin(), c.gang.end(), [this](Entity e) {
        const Fighter* f = things_.spawned(e) ? things_.registry().try_get<Fighter>(e) : nullptr;
        return f != nullptr && f->mode != FightMode::Flee && !health_.incapacitated(e);
    });
    float x = 0.0f;
    float y = 0.0f;
    leaderAt(c, x, y);
    if (c.byColony) {
        if (convoyEngaged(things_, fighters_, visit->members) || up > 0) {
            c.quietSince = now();
        }
        if (now() - c.quietSince < kConvoyQuiet) {
            return;
        }
        c.byColony = false;  // they got away with it
    } else if (up > 0) {
        c.quietSince = now();
        return;
    } else {
        const bool helped = colonyNear(x, y, 70.0f) > 0;
        if (helped) {
            c.saved = true;
            hurtFeelings(c, rules_.helpGoodwill, rules_.helpGoodwill * 0.5f, "you kept robbers off their goods");
        }
        tell(c, helped ? "saved" : "heldAlone", 1.0f);
        c.gangSize = kConvoyGangBeaten;
    }
    trade_.convoyArms(c.visit, false);
    c.phase = c.way == ConvoyWay::Train ? ConvoyPhase::Halted : ConvoyPhase::Rolling;
    if (c.way == ConvoyWay::Truck) {  // back behind the wheel
        std::vector<Entity> people;
        crew(c, people);
        size_t next = 0;
        std::string ignored;
        for (const ConvoyCarrier& k : c.carriers) {
            const Aircraft* a = aircraft_.find(k.craft);
            if (a == nullptr || a->rider != kNoEntity) {
                continue;
            }
            for (; next < people.size(); ++next) {
                if (!health_.incapacitated(people[next]) && riding_.of(people[next]) == nullptr && riding_.mountCraft(people[next], k.craft, 0, false, ignored)) {
                    ++next;
                    break;
                }
            }
        }
        // Whoever has a wheel leads.
        for (const Entity e : people) {
            if (riding_.drives(e)) {
                c.leader = e;
                break;
            }
        }
    }
}

void ConvoySystem::takeLoad(Convoy& c, float worth, const char* news) {
    if (c.freight == 0 || economy_ == nullptr) {
        return;
    }
    const auto it = rules_.say.find(news);
    economy_->rob(c.freight, c.worth > 0.0f ? worth / c.worth : 1.0f, it != rules_.say.end() ? it->second : std::string());
    c.worth = std::max(0.0f, c.worth - worth);
}

// Its people are done for: whatever is still aboard stays where it is, and the towns write it off.
void ConvoySystem::lose(Convoy& c) {
    c.phase = ConvoyPhase::Lost;
    c.quietSince = now();
    if (Visit* visit = trade_.convoy(c.visit)) {
        c.spoils = std::move(visit->stock);
        visit->stock.clear();
    }
    const auto up = std::count_if(c.gang.begin(), c.gang.end(), [this](Entity e) { return things_.spawned(e) && !health_.incapacitated(e); });
    c.lootSince = up > 0 ? now() : 0;
    if (c.byColony) {
        hurtFeelings(c, rules_.robGoodwill, rules_.robGoodwillOther, "you robbed their goods wagons");
        tell(c, "robbed", 0.0f);
    } else {
        tell(c, up > 0 ? "lost" : "nobodys", -1.0f);
    }
    takeLoad(c, valueOf(c.spoils), c.byColony ? "newsYou" : "newsRobbed");
    if (c.freight != 0 && economy_ != nullptr) {
        economy_->letGo(c.freight, c.next);  // what the colony had bought of it is made good from elsewhere
        c.freight = 0;
    }
    trade_.convoyRuns(c.visit);
}

// The robbers are off with it.
void ConvoySystem::lootLost(Convoy& c) {
    for (size_t i = 0; i < c.carriers.size(); ++i) {
        if (c.carriers[i].loaded) {
            drop(c, i, rules_.spilled);
        }
    }
    c.spoils.clear();
    c.lootSince = 0;
    tell(c, "carriedOff", -1.0f);
    gangRuns(c);
}

float ConvoySystem::drop(Convoy& c, size_t carrier, float share) {
    ConvoyCarrier& k = c.carriers[carrier];
    if (!k.loaded) {
        return 0.0f;
    }
    Visit* visit = trade_.convoy(c.visit);
    std::vector<TradeLine>& goods = c.phase == ConvoyPhase::Lost || visit == nullptr ? c.spoils : visit->stock;
    const auto full = std::count_if(c.carriers.begin(), c.carriers.end(), [](const ConvoyCarrier& o) { return o.loaded; });
    k.loaded = false;
    float x = 0.0f;
    float y = 0.0f;
    if (!carrierAt(c, carrier, x, y) && !leaderAt(c, x, y)) {
        return 0.0f;
    }
    CellPos at{std::clamp(static_cast<int>(x), 1, map_.width() - 2), std::clamp(static_cast<int>(y), 1, map_.height() - 2), 0};
    bool found = false;
    for (int r = k.car >= 0 ? 3 : 1; r <= 12 && !found; ++r) {
        for (int dy = -r; dy <= r && !found; ++dy) {
            for (int dx = -r; dx <= r && !found; ++dx) {
                const CellPos cell{at.x + dx, at.y + dy, 0};
                if (std::max(std::abs(dx), std::abs(dy)) == r && map_.inBounds(cell) && map_.walkable(cell) && !map_.isDoor(cell) && map_.obstacleDm(cell) == 0 &&
                    !map_.onRailway(cell)) {
                    at = cell;
                    found = true;
                }
            }
        }
    }
    float worth = 0.0f;
    for (TradeLine& l : goods) {
        const int take = full <= 1 ? l.count : (l.count + static_cast<int>(full) - 1) / static_cast<int>(full);
        const int down = share >= 1.0f ? take : static_cast<int>(static_cast<float>(take) * share);
        worth += valueOf({TradeLine{l.thing, take}});
        l.count -= take;
        if (down > 0) {
            trade_.putDown(at, l.thing, down);
        }
    }
    std::erase_if(goods, [](const TradeLine& l) { return l.count <= 0; });
    return worth;
}

// ---- What the player does ------------------------------------------------------------------------------------------

Entity ConvoySystem::spokesman(const Convoy& c) const {
    const Visit* visit = trade_.convoy(c.visit);
    return visit != nullptr && things_.spawned(visit->trader) && !health_.incapacitated(visit->trader) ? visit->trader : c.leader;
}

bool ConvoySystem::near(const Convoy& c, Entity pawn, float reach, std::string& error) const {
    const entt::registry& reg = things_.registry();
    if (!things_.spawned(pawn) || fighters_.factionOf(pawn) != kPlayerFaction || health_.incapacitated(pawn)) {
        error = "it takes one of your own people, on their feet";
        return false;
    }
    const Position& pos = reg.get<Position>(pawn);
    float x = 0.0f;
    float y = 0.0f;
    bool close = leaderAt(c, x, y) && convoyDist(pos.x, pos.y, x, y) <= reach;
    for (size_t i = 0; i < c.carriers.size() && !close; ++i) {
        close = carrierAt(c, i, x, y) && convoyDist(pos.x, pos.y, x, y) <= reach;
    }
    if (!close) {
        error = "too far away for them to hear you";
    }
    return close;
}

bool ConvoySystem::hail(uint32_t id, Entity pawn, std::string& error) {
    Convoy* c = get(id);
    if (c == nullptr || c->phase == ConvoyPhase::Fighting || c->phase == ConvoyPhase::Lost || c->out > 0.0f) {
        error = "nobody there will stop for you now";
        return false;
    }
    if (c->phase == ConvoyPhase::Halted && c->way != ConvoyWay::Train) {
        goOn(*c);
        return true;
    }
    if (trade_.hostile(c->faction)) {
        error = "they won't stop for an enemy";
        return false;
    }
    if (!near(*c, pawn, rules_.hailReach, error)) {
        return false;
    }
    if (c->way == ConvoyWay::Train) {
        const TrainView* train = trains_ != nullptr ? trains_->train(c->line, c->number) : nullptr;
        if (train == nullptr || (c->kept && now() < c->haltUntil)) {
            error = "it is standing as long as it can";
            return false;
        }
        c->kept = c->kept || trains_->hold(c->line, c->number, train->outward, train->s, 0.0f, train->s);
    }
    stand(*c, rules_.hailHours);
    return true;
}

bool ConvoySystem::guard(uint32_t id, Entity pawn, std::string& error) {
    Convoy* c = get(id);
    if (c == nullptr || c->phase == ConvoyPhase::Lost || c->out > 0.0f || c->freight == 0) {
        error = "there is nothing left to guard";
        return false;
    }
    if (c->hired) {
        error = "you have the job already";
        return false;
    }
    if (trade_.hostile(c->faction)) {
        error = "they wouldn't trust you with it";
        return false;
    }
    if (!near(*c, pawn, rules_.hailReach, error)) {
        return false;
    }
    c->hired = true;
    c->looks = 0;
    c->watched = 0;
    economy_->setGuarded(c->freight, true);
    tell(*c, "hired", 1.0f);
    return true;
}

bool ConvoySystem::demand(uint32_t id, Entity pawn, std::string& error) {
    Convoy* c = get(id);
    if (c == nullptr || c->phase == ConvoyPhase::Lost || c->phase == ConvoyPhase::Fighting || c->out > 0.0f) {
        error = "nobody there is listening";
        return false;
    }
    if (std::none_of(c->carriers.begin(), c->carriers.end(), [](const ConvoyCarrier& k) { return k.loaded; })) {
        error = "they have nothing left to hand over";
        return false;
    }
    if (!near(*c, pawn, rules_.hailReach, error)) {
        return false;
    }
    if (odds(*c) < rules_.demandOdds) {
        tell(*c, "refuses", -1.0f);
        return attack(id, pawn, error);
    }
    c->hired = false;
    float worth = 0.0f;
    for (size_t i = 0; i < c->carriers.size(); ++i) {
        worth += drop(*c, i, 1.0f);
    }
    hurtFeelings(*c, rules_.demandGoodwill, rules_.robGoodwillOther, "you held up their goods wagons");
    tell(*c, "gives", 0.0f);
    takeLoad(*c, worth, "newsYou");
    if (c->freight != 0) {
        economy_->letGo(c->freight, c->next);
        c->freight = 0;
    }
    c->ambushAt = 0;
    if (c->phase == ConvoyPhase::Halted && c->way != ConvoyWay::Train) {
        goOn(*c);
    }
    return true;
}

bool ConvoySystem::attack(uint32_t id, Entity pawn, std::string& error) {
    Convoy* c = get(id);
    if (c == nullptr || c->phase == ConvoyPhase::Lost || c->out > 0.0f) {
        error = "nobody is there to attack";
        return false;
    }
    if (!near(*c, pawn, 3.0f * rules_.hailReach, error)) {
        return false;
    }
    c->hired = false;
    c->byColony = true;
    const std::string faction = c->faction;
    trade_.provoke(faction);  // all of theirs here take up arms, and their reputation says so
    c = get(id);
    if (c->phase == ConvoyPhase::Fighting) {
        std::vector<FactionId> sides = fighters_.allies();
        std::erase(sides, raids_.factionId(faction));
        fighters_.setAllies(std::move(sides));
    }
    startFight(*c);
    return true;
}

std::string ConvoySystem::guardedBy(const Convoy& c) const {
    if (c.phase != ConvoyPhase::Lost) {
        return "its people are still with it";
    }
    for (const Entity e : c.gang) {
        const Fighter* f = things_.spawned(e) && !health_.incapacitated(e) ? things_.registry().try_get<Fighter>(e) : nullptr;
        if (f != nullptr && f->mode != FightMode::Flee) {
            return "the robbers have it";
        }
    }
    return std::string();
}

bool ConvoySystem::unload(uint32_t id, Entity pawn, int carrier, std::string& error) {
    Convoy* c = get(id);
    if (c == nullptr || carrier < 0 || carrier >= static_cast<int>(c->carriers.size()) || !c->carriers[static_cast<size_t>(carrier)].loaded) {
        error = "there is nothing on it";
        return false;
    }
    error = guardedBy(*c);
    if (!error.empty()) {
        return false;
    }
    float x = 0.0f;
    float y = 0.0f;
    if (!things_.spawned(pawn) || fighters_.factionOf(pawn) != kPlayerFaction || health_.incapacitated(pawn) || !carrierAt(*c, static_cast<size_t>(carrier), x, y)) {
        error = "it takes one of your own people, on their feet";
        return false;
    }
    const Position& pos = things_.registry().get<Position>(pawn);
    if (convoyDist(pos.x, pos.y, x, y) > rules_.takeReach + (c->way == ConvoyWay::Train ? 9.0f : 0.0f)) {
        error = "too far from it";
        return false;
    }
    drop(*c, static_cast<size_t>(carrier), 1.0f);
    ConvoyCarrier& k = c->carriers[static_cast<size_t>(carrier)];
    if (!k.wagon && k.beast != kNoEntity) {
        unhitch(*c, k);  // free of its load, it wanders off
        k.gone = true;
    }
    return true;
}

void ConvoySystem::pay(Convoy& c) {
    if (!c.hired || c.paid) {
        return;
    }
    c.paid = true;
    const float share = c.looks > 0 ? static_cast<float>(c.watched) / static_cast<float>(c.looks) : 0.0f;
    if (share < rules_.watchedLeast || (c.freight == 0 && !c.arrives)) {
        tell(c, "unpaid", -1.0f);
        if (c.freight != 0) {
            economy_->setGuarded(c.freight, false);
        }
        return;
    }
    const Visit* visit = trade_.convoy(c.visit);
    const int silver = static_cast<int>(std::lround(static_cast<float>(payFor(c)) * std::min(1.0f, share * 1.2f) + (c.saved && visit != nullptr ? rules_.payFought * valueOf(visit->stock) : 0.0f)));
    float x = 0.0f;
    float y = 0.0f;
    if (leaderAt(c, x, y) && silver > 0) {
        trade_.putDown(CellPos{std::clamp(static_cast<int>(x), 2, map_.width() - 3), std::clamp(static_cast<int>(y), 2, map_.height() - 3), 0}, "Silver", silver);
    }
    std::string ignored;
    trade_.adjustGoodwill(c.faction, rules_.guardGoodwill, ignored, "you guarded their goods");
    const auto it = rules_.say.find("paid");
    if (events_ != nullptr && it != rules_.say.end()) {
        std::string text = it->second;
        convoyReplace(text, "{silver}", std::to_string(silver));
        Event e;
        e.type = EventType::ConvoyNews;
        e.squad = c.visit;
        e.amount = 1.0f;
        e.count = silver;
        e.cell = CellPos{std::clamp(static_cast<int>(x), 0, map_.width() - 1), std::clamp(static_cast<int>(y), 0, map_.height() - 1), 0};
        e.message = words(c, std::move(text));
        events_->push_back(std::move(e));
    }
}

// ---- Each step -----------------------------------------------------------------------------------------------------

void ConvoySystem::think(Convoy& c) {
    entt::registry& reg = things_.registry();
    // The robbers.
    std::erase_if(c.gang, [&](Entity e) { return !things_.spawned(e) || convoyDead(reg, e); });
    float x = 0.0f;
    float y = 0.0f;
    const bool placed = leaderAt(c, x, y);
    if (!c.gang.empty()) {
        int up = 0;
        std::vector<Entity> off;
        for (const Entity e : c.gang) {
            Fighter* f = reg.try_get<Fighter>(e);
            const Position& pos = reg.get<Position>(e);
            if (health_.incapacitated(e) || f == nullptr) {
                continue;
            }
            if (f->mode == FightMode::Flee) {
                if (pos.x < kConvoyEdgeM || pos.y < kConvoyEdgeM || pos.x > static_cast<float>(map_.width()) - kConvoyEdgeM ||
                    pos.y > static_cast<float>(map_.height()) - kConvoyEdgeM) {
                    off.push_back(e);
                }
                continue;
            }
            ++up;
            if (placed && now() % 60 == 0 && f->target == kNoEntity) {
                f->goal = CellPos{std::clamp(static_cast<int>(x), 0, map_.width() - 1), std::clamp(static_cast<int>(y), 0, map_.height() - 1), 0};
                fighters_.replan(e);
            }
            if (placed && c.phase != ConvoyPhase::Lost && convoyDist(pos.x, pos.y, x, y) < kConvoyGangM) {
                startFight(c);
            }
        }
        for (const Entity e : off) {
            std::erase(c.gang, e);
            raids_.leaveMap(e);
        }
        if (up > 0 && (static_cast<float>(up) <= rules_.gangShare * static_cast<float>(c.gangSize) || (c.phase == ConvoyPhase::Lost && c.spoils.empty()) ||
                       (c.phase == ConvoyPhase::Rolling && c.out > kConvoyGotAwayM))) {  // it drove off: they stood at the map's edge for good
            gangRuns(c);
        }
        if (c.lootSince > 0 && up > 0) {
            // Nobody in their way for a while, and one of them at the goods.
            bool at = false;
            for (const Entity e : c.gang) {
                const Position& pos = reg.get<Position>(e);
                for (size_t i = 0; i < c.carriers.size() && !at; ++i) {
                    float kx = 0.0f;
                    float ky = 0.0f;
                    at = !health_.incapacitated(e) && carrierAt(c, i, kx, ky) && convoyDist(pos.x, pos.y, kx, ky) < 14.0f;
                }
            }
            if (at && static_cast<float>(now() - c.lootSince) > rules_.lootSeconds) {
                lootLost(c);
            }
        } else if (up == 0) {
            c.lootSince = 0;
        }
    }
    if (c.phase == ConvoyPhase::Lost) {
        return;
    }
    const Visit* visit = trade_.convoy(c.visit);
    if (visit == nullptr) {
        lose(c);
        return;
    }
    if (c.hired && !c.paid && placed) {
        ++c.looks;
        bool seen = colonyNear(x, y, rules_.watchReach) > 0;
        for (size_t i = 0; i < c.carriers.size() && !seen; ++i) {
            float kx = 0.0f;
            float ky = 0.0f;
            seen = carrierAt(c, i, kx, ky) && colonyNear(kx, ky, rules_.watchReach) > 0;
        }
        c.watched += seen ? 1 : 0;
    }
    if (c.phase == ConvoyPhase::Fighting) {
        fight(c);
        return;
    }
    if (visit->phase == VisitPhase::Defending || (placed && c.out <= 0.0f && trade_.hostile(c.faction) && convoyThreatened(things_, fighters_, x, y, rules_.sightM))) {
        c.byColony = true;  // the colony shot at them, or is their enemy and comes for them
        c.hired = false;
        startFight(c);
        return;
    }
    // An animal that is down or has bolted: its load goes on the others.
    for (ConvoyCarrier& k : c.carriers) {
        const Animal* a = k.beast != kNoEntity && reg.valid(k.beast) ? reg.try_get<Animal>(k.beast) : nullptr;
        if (k.here && !k.gone && k.craft == 0 && k.car < 0 && c.out <= 0.0f && (a == nullptr || health_.incapacitated(k.beast) || a->temper != AnimalTemper::Calm)) {
            unhitch(c, k);
            k.loaded = false;
            k.gone = true;
        }
        if (k.craft != 0 && !k.gone && c.out <= 0.0f) {
            const Aircraft* truck = aircraft_.find(k.craft);
            if (truck == nullptr) {
                k.gone = true;  // its driver was off the map before the others
            } else if (truck->phase != AircraftPhase::Parked && truck->phase != AircraftPhase::Flying) {
                k.loaded = false;
                k.gone = true;
            }
        }
    }
    if (c.freight != 0 && c.out <= 0.0f && std::none_of(c.carriers.begin(), c.carriers.end(), [](const ConvoyCarrier& k) { return k.loaded; })) {
        // Nothing left to carry it on: it lies where they stand.
        const float worth = valueOf(visit->stock);
        for (const TradeLine& l : visit->stock) {
            trade_.putDown(CellPos{std::clamp(static_cast<int>(x), 1, map_.width() - 2), std::clamp(static_cast<int>(y), 1, map_.height() - 2), 0}, l.thing, l.count);
        }
        trade_.convoy(c.visit)->stock.clear();
        takeLoad(c, worth, "newsRobbed");
        economy_->letGo(c.freight, c.next);
        c.freight = 0;
    }
    if (c.ambushAt > 0 && now() >= c.ambushAt && c.out <= 0.0f) {
        comeAsGang(c);
    }
    if (c.way == ConvoyWay::Train) {
        return;
    }
    if (c.phase == ConvoyPhase::Halted) {
        if (now() >= c.haltUntil) {
            goOn(c);
        }
        return;
    }
    lead(c);
}

// Whether there is nothing of it left to do here.
bool ConvoySystem::finished(Convoy& c) {
    // Robbers on their feet hold it, not one lying there knocked out (the goods waited hours for that one).
    if (std::any_of(c.gang.begin(), c.gang.end(), [this](Entity e) { return things_.spawned(e) && !health_.incapacitated(e); })) {
        return false;
    }
    if (c.phase == ConvoyPhase::Lost) {
        if (trade_.convoy(c.visit) != nullptr) {
            return false;  // its people are still running
        }
        const bool full = std::any_of(c.carriers.begin(), c.carriers.end(), [](const ConvoyCarrier& k) { return k.loaded && !k.gone; });
        const int64_t since = now() - c.quietSince;
        return full && !c.spoils.empty() ? since > kConvoyLostStays : since > 2 * kSecondsPerHour;
    }
    if (c.way == ConvoyWay::Train) {
        return false;
    }
    if (c.out <= 0.0f) {
        return now() - c.cameAt > 2 * kSecondsPerDay;  // stuck somewhere: it is forgotten
    }
    const Visit* visit = trade_.convoy(c.visit);
    const bool people = visit != nullptr && std::any_of(visit->members.begin(), visit->members.end(), [this](Entity e) { return things_.spawned(e) && !health_.incapacitated(e); });
    const bool carts = std::any_of(c.carriers.begin(), c.carriers.end(), [this](const ConvoyCarrier& k) { return !k.gone && k.here && k.craft == 0; });
    return (!people && !carts) || c.out > 240.0f;
}

void ConvoySystem::dropCarriers(Convoy& c) {
    entt::registry& reg = things_.registry();
    for (ConvoyCarrier& k : c.carriers) {
        if (reg.valid(k.beast)) {
            if (c.phase == ConvoyPhase::Lost) {
                unhitch(c, k);  // left to itself
            } else {
                reg.remove<Led>(k.beast);
                reg.remove<Mount>(k.beast);
                things_.destroy(k.beast);
            }
        }
        k.gone = true;
    }
}

// It is off the map: its people with it, and the goods go on as numbers.
void ConvoySystem::end(Convoy& c) {
    dropCarriers(c);
    if (c.freight != 0 && economy_ != nullptr) {
        economy_->letGo(c.freight, c.next);
        c.freight = 0;
    }
    if (const Visit* visit = trade_.convoy(c.visit); visit != nullptr && c.phase != ConvoyPhase::Lost) {
        // One left behind, wounded: a guest from now on, who walks off when they can.
        const bool behind = std::any_of(visit->members.begin(), visit->members.end(), [this](Entity e) { return things_.spawned(e); });
        if (behind) {
            trade_.convoyRuns(c.visit);
        } else {
            trade_.convoyOver(c.visit);
        }
    }
}

void ConvoySystem::step() {
    if (!rules_.present || economy_ == nullptr || world_ == nullptr) {
        return;
    }
    const int64_t t = now();
    if (rules_.most > 0 && t % rules_.lookEverySeconds == 0 && someoneHere()) {
        look();
        if (trains_ != nullptr) {
            lookForTrains();
        }
    }
    if (state_.convoys.empty() || t % kConvoyThinkEvery != 0) {
        return;
    }
    for (size_t i = 0; i < state_.convoys.size();) {
        think(state_.convoys[i]);
        Convoy& c = state_.convoys[i];
        bool over = c.way == ConvoyWay::Train && !stepTrain(c);
        if (!over && finished(c)) {
            end(c);
            over = true;
        }
        if (over && c.gang.empty()) {
            state_.convoys.erase(state_.convoys.begin() + static_cast<std::ptrdiff_t>(i));
        } else {
            if (over && c.phase != ConvoyPhase::Lost) {
                // Gone on, but robbers still lie here: kept with nothing in it, so that they run when they get up.
                c.phase = ConvoyPhase::Lost;
                c.spoils.clear();
                c.lootSince = 0;
                c.quietSince = t;
            }
            ++i;
        }
    }
}

void ConvoySystem::freeStranded(Economy& economy, const std::vector<int>& live) {
    std::vector<std::pair<uint32_t, int>> lost;
    for (const EconomyFreight& f : economy.state().freight) {
        if (f.held >= 0 && std::find(live.begin(), live.end(), f.held) == live.end()) {
            const std::vector<int>& way = economy.route(f.from, f.to, f.train);
            const auto at = std::find(way.begin(), way.end(), f.held);
            lost.emplace_back(f.id, at == way.end() ? 0 : std::min(static_cast<int>(way.size()) - 1, static_cast<int>(at - way.begin()) + 1));
        }
    }
    for (const auto& [id, at] : lost) {
        economy.letGo(id, at);
    }
}

// ---- Keeping -------------------------------------------------------------------------------------------------------

void ConvoySystem::forget(Entity thing) {
    for (Convoy& c : state_.convoys) {
        std::erase(c.gang, thing);
        c.leader = c.leader == thing ? kNoEntity : c.leader;
        for (ConvoyCarrier& k : c.carriers) {
            k.beast = k.beast == thing ? kNoEntity : k.beast;
        }
    }
}

ConvoyState ConvoySystem::saveState() const {
    ConvoyState out = state_;
    out.trains = trains_ != nullptr ? trains_->held() : std::vector<HeldTrain>{};
    return out;
}

bool ConvoySystem::restore(ConvoyState state, std::string& error) {
    entt::registry& reg = things_.registry();
    for (Convoy& c : state.convoys) {
        if (defs_.find("Factions", c.faction) == nullptr || c.way > ConvoyWay::Train || c.phase > ConvoyPhase::Lost || c.trail.empty() ||
            (c.way != ConvoyWay::Train && (c.path.size() < 2 || c.corner < 0))) {
            error = "the save has goods on the road that don't fit the data files";
            return false;
        }
        for (const TradeLine& l : c.spoils) {
            if (l.count <= 0 || defs_.find("Things", l.thing) == nullptr) {
                error = "the save has goods on the road that the data files can't place";
                return false;
            }
        }
        for (const ConvoyCarrier& k : c.carriers) {
            if (reg.valid(k.beast)) {
                reg.emplace_or_replace<Led>(k.beast, Led{c.visit});
            }
        }
    }
    state_ = std::move(state);
    if (trains_ != nullptr) {
        trains_->restoreHeld(state_.trains);
    }
    state_.trains.clear();
    return true;
}

void ConvoySystem::hashState(StateHasher& h) const {
    if (state_.nextCall != 0) {
        h.add(state_.nextCall);
    }
    for (const Convoy& c : state_.convoys) {
        h.add(c.visit);
        h.add(c.freight);
        h.add(static_cast<uint64_t>(c.phase));
        h.add(c.corner);
        h.add(c.out);
        h.add(c.worth);
        h.add(c.haltUntil);
        h.add(c.ambushAt);
        h.add(c.lootSince);
        h.add(c.hired);
        h.add(c.looks);
        h.add(c.watched);
        h.add(static_cast<uint64_t>(c.gang.size()));
        for (const ConvoyCarrier& k : c.carriers) {
            h.add(k.loaded);
            h.add(k.gone);
            h.add(k.x);
            h.add(k.y);
        }
        for (const TradeLine& l : c.spoils) {
            h.add(l.count);
        }
    }
    if (trains_ != nullptr) {
        for (const HeldTrain& held : trains_->held()) {
            h.add(held.line);
            h.add(held.s);
            h.add(held.speed);
        }
    }
}

// ---- For the snapshot ----------------------------------------------------------------------------------------------

void Sim::viewConvoys(std::vector<ConvoyView>& out) const {
    out.clear();
    const Economy* economy = trade_->economy();
    for (const Convoy& c : convoys_->state().convoys) {
        ConvoyView v;
        v.visit = c.visit;
        v.way = static_cast<uint8_t>(c.way);
        v.phase = static_cast<uint8_t>(c.phase);
        v.faction = c.faction;
        if (economy != nullptr) {
            v.from = economy->townName(c.from);
            v.to = economy->townName(c.to);
        }
        convoys_->leaderAt(c, v.x, v.y);
        v.guards = convoys_->able(c);
        v.hired = c.hired;
        v.hostile = trade_->hostile(c.faction);
        v.gives = convoys_->odds(c) >= convoys_->rules().demandOdds;
        v.robbers = !c.gang.empty();
        v.held = convoys_->guardedBy(c);
        v.pay = convoys_->payFor(c);
        v.goesAt = c.phase == ConvoyPhase::Halted ? c.haltUntil : 0;
        const auto visit = std::find_if(trade_->state().visits.begin(), trade_->state().visits.end(), [&](const Visit& o) { return o.id == c.visit; });
        const bool left = c.phase == ConvoyPhase::Lost || visit == trade_->state().visits.end();
        v.trader = left ? kNoEntity : visit->trader;
        std::vector<std::pair<float, std::string>> load;
        for (const TradeLine& l : left ? c.spoils : visit->stock) {
            const Def* def = defs_->find("Things", l.thing);
            const float worth = def != nullptr ? static_cast<float>(def->number("stats.marketValue", 0.0)) * static_cast<float>(l.count) : 0.0f;
            v.worth += worth;
            load.emplace_back(-worth, l.thing);
        }
        std::sort(load.begin(), load.end());
        for (auto& [worth, thing] : load) {
            v.load.push_back(std::move(thing));
        }
        for (size_t i = 0; i < c.carriers.size(); ++i) {
            const ConvoyCarrier& k = c.carriers[i];
            ConvoyCarrierView w;
            if (!convoys_->carrierAt(c, i, w.x, w.y)) {
                w.kind = 255;  // not on the map: kept, so that an index is a carrier's
            } else {
                w.kind = k.car >= 0 ? 3 : k.craft != 0 ? 2 : k.wagon ? 1 : 0;
            }
            w.beast = k.beast;
            w.craft = k.craft;
            w.car = k.car;
            w.dirX = k.dirX;
            w.dirY = k.dirY;
            w.rolled = k.rolled;
            w.loaded = k.loaded;
            v.carriers.push_back(w);
        }
        out.push_back(std::move(v));
    }
}

}  // namespace colony
