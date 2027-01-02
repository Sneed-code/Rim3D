#include "ColonySim/Trade.h"

#include "ColonySim/Apparel.h"
#include "ColonySim/Clock.h"
#include "ColonySim/Colonist.h"
#include "ColonySim/Combat.h"
#include "ColonySim/Customs.h"
#include "ColonySim/Construction.h"
#include "ColonySim/Defs.h"
#include "ColonySim/Economy.h"
#include "ColonySim/Errands.h"
#include "ColonySim/Fighters.h"
#include "ColonySim/Hash.h"
#include "ColonySim/Health.h"
#include "ColonySim/Jobs.h"
#include "ColonySim/Landing.h"
#include "ColonySim/Looks.h"
#include "ColonySim/Map.h"
#include "ColonySim/Newcomers.h"
#include "ColonySim/Prisoners.h"
#include "ColonySim/Raids.h"
#include "ColonySim/Random.h"
#include "ColonySim/Regions.h"
#include "ColonySim/Talents.h"
#include "ColonySim/Things.h"
#include "ColonySim/Troops.h"

#include <algorithm>
#include <cmath>
#include <limits>
#include <set>

namespace colony {

namespace {

// Names are prefixed because Unreal's unity builds merge .cpp files together.

bool tradeCellLess(const CellPos& a, const CellPos& b) {
    return a.level != b.level ? a.level < b.level : a.y != b.y ? a.y < b.y : a.x < b.x;
}

float tradeCurve(const std::vector<std::pair<float, float>>& points, float x) {
    if (points.empty()) {
        return 0.0f;
    }
    if (x <= points.front().first) {
        return points.front().second;
    }
    for (size_t i = 1; i < points.size(); ++i) {
        if (x <= points[i].first) {
            const float span = points[i].first - points[i - 1].first;
            const float t = span > 0.0f ? (x - points[i - 1].first) / span : 1.0f;
            return points[i - 1].second + (points[i].second - points[i - 1].second) * t;
        }
    }
    return points.back().second;
}

constexpr int kEdgeMargin = 3;

float tradeCentre(int v) {
    return static_cast<float>(v) + 0.5f;
}

uint64_t tradeNameHash(const std::string& name) {
    uint64_t h = 0xCBF29CE484222325ULL;
    for (const char c : name) {
        h = (h ^ static_cast<unsigned char>(c)) * 0x100000001B3ULL;
    }
    return h;
}

// Adds `count` of `thing` to a stock sorted by name.
void tradeAddStock(std::vector<TradeLine>& stock, const std::string& thing, int count) {
    auto it = std::lower_bound(stock.begin(), stock.end(), thing, [](const TradeLine& l, const std::string& n) { return l.thing < n; });
    if (it != stock.end() && it->thing == thing) {
        it->count += count;
    } else {
        stock.insert(it, TradeLine{thing, count});
    }
}

bool tradeHas(const std::vector<std::string>& list, const std::string& word) {
    return std::find(list.begin(), list.end(), word) != list.end();
}

}  // namespace

const char* visitKindName(VisitKind kind) {
    switch (kind) {
        case VisitKind::Visitors: return "Visitors";
        case VisitKind::Caravan: return "Caravan";
        case VisitKind::Orbital: return "Orbital";
        case VisitKind::Settlement: return "Settlement";
        case VisitKind::Convoy: return "Convoy";
    }
    return "?";
}

bool visitKindFromName(const std::string& name, VisitKind& out) {
    for (const VisitKind kind : {VisitKind::Visitors, VisitKind::Caravan, VisitKind::Orbital, VisitKind::Settlement}) {
        if (name == visitKindName(kind)) {
            out = kind;
            return true;
        }
    }
    return false;
}

const char* visitPhaseName(VisitPhase phase) {
    switch (phase) {
        case VisitPhase::Staying: return "Staying";
        case VisitPhase::Leaving: return "Leaving";
        case VisitPhase::Defending: return "Defending";
    }
    return "?";
}

TradeRules TradeRules::read(const DefDatabase& defs) {
    TradeRules r;
    if (const Def* faction = defs.find("Rules", "FactionRules")) {
        r.hostileAtOrBelow = static_cast<float>(faction->number("hostileAtOrBelow", r.hostileAtOrBelow));
        r.alliedAtOrAbove = static_cast<float>(faction->number("alliedAtOrAbove", r.alliedAtOrAbove));
        r.goodwillMin = static_cast<float>(faction->number("goodwillRange.0", r.goodwillMin));
        r.goodwillMax = static_cast<float>(faction->number("goodwillRange.1", r.goodwillMax));
        r.driftPerDay = static_cast<float>(faction->number("driftTowardNaturalPerDay", r.driftPerDay));
        r.shunsAtOrBelow = static_cast<float>(faction->number("shunsAtOrBelow", r.shunsAtOrBelow));
        r.provokeStrays = static_cast<int>(faction->integer("provoked.strays", r.provokeStrays));
        r.provokeStrayHours = static_cast<float>(faction->number("provoked.strayHours", r.provokeStrayHours));
        r.provokeHours = static_cast<float>(faction->number("provoked.hours", r.provokeHours));
        r.provokeCost = static_cast<float>(faction->number("provoked.cost", r.provokeCost));
        r.provokeRenewCost = static_cast<float>(faction->number("provoked.renewCost", r.provokeRenewCost));
        r.releaseGoodwill = static_cast<float>(faction->number("goodwillChanges.releasePrisoner", r.releaseGoodwill));
        r.giftSilverPerPoint = std::max(1.0f, static_cast<float>(faction->number("goodwillChanges.giftSilverPerPoint", r.giftSilverPerPoint)));
        r.visitorKilledGoodwill = static_cast<float>(faction->number("goodwillChanges.visitorKilled", r.visitorKilledGoodwill));
        r.executedGoodwill = static_cast<float>(faction->number("goodwillChanges.prisonerExecuted", r.executedGoodwill));
    }
    const Def* rules = defs.find("Rules", "TradeRules");
    if (rules == nullptr) {
        return r;
    }
    r.present = true;
    const auto num = [&](const char* key, float& out) { out = static_cast<float>(rules->number(key, out)); };
    num("colonySellsAt", r.colonySellsAt);
    num("colonyBuysAt", r.colonyBuysAt);
    const std::vector<std::string> categories = rules->keys("sellCategoryFactors");
    if (!categories.empty()) {
        r.sellCategoryFactors.clear();
        for (const std::string& name : categories) {
            r.sellCategoryFactors[name] = static_cast<float>(rules->number(("sellCategoryFactors." + name).c_str(), 1.0));
        }
    }
    if (const size_t n = rules->count("alwaysAccepted")) {
        r.alwaysAccepted.clear();
        for (size_t i = 0; i < n; ++i) {
            r.alwaysAccepted.push_back(rules->textAt("alwaysAccepted", i));
        }
    }
    if (const size_t n = rules->count("priceImprovementBySocial")) {
        r.improvementBySocial.clear();
        for (size_t i = 0; i < n; ++i) {
            const std::string at = "priceImprovementBySocial." + std::to_string(i);
            r.improvementBySocial.emplace_back(static_cast<float>(rules->number((at + ".0").c_str())),
                                               static_cast<float>(rules->number((at + ".1").c_str())));
        }
        std::sort(r.improvementBySocial.begin(), r.improvementBySocial.end());
    }
    num("improvementCap", r.improvementCap);
    num("improvementFloor", r.improvementFloor);
    num("orbitalStayHours", r.orbitalStayHours);
    num("caravanStayHours.0", r.caravanStayHoursMin);
    num("caravanStayHours.1", r.caravanStayHoursMax);
    num("visitorStayHours.0", r.visitorStayHoursMin);
    num("visitorStayHours.1", r.visitorStayHoursMax);
    r.visitorCountMin = static_cast<int>(rules->integer("visitorCount.0", r.visitorCountMin));
    r.visitorCountMax = static_cast<int>(rules->integer("visitorCount.1", r.visitorCountMax));
    r.guardCountMin = static_cast<int>(rules->integer("guardCount.0", r.guardCountMin));
    r.guardCountMax = static_cast<int>(rules->integer("guardCount.1", r.guardCountMax));
    num("wanderRadius", r.wanderRadius);
    r.wanderEverySeconds = std::max<int>(1, static_cast<int>(rules->integer("wanderEverySeconds", r.wanderEverySeconds)));
    r.edgeDepth = static_cast<int>(rules->integer("edgeDepth", r.edgeDepth));
    r.leaveTimeoutSeconds = static_cast<int>(rules->integer("leaveTimeoutSeconds", r.leaveTimeoutSeconds));
    r.dropRadius = static_cast<int>(rules->integer("dropRadius", r.dropRadius));
    num("settlementDiscount", r.settlementDiscount);
    num("settlementRestockDays", r.settlementRestockDays);
    r.settlementRestockDays = std::max(0.1f, r.settlementRestockDays);
    num("comms.requestGoodwillCost", r.requestGoodwillCost);
    num("comms.requestCooldownDays", r.requestCooldownDays);
    num("comms.requestArrivalDays", r.requestArrivalDays);
    num("comms.beaconRadius", r.beaconRadius);
    r.visitorCountMax = std::max(r.visitorCountMax, r.visitorCountMin);
    r.guardCountMax = std::max(r.guardCountMax, r.guardCountMin);
    r.caravanStayHoursMax = std::max(r.caravanStayHoursMax, r.caravanStayHoursMin);
    r.visitorStayHoursMax = std::max(r.visitorStayHoursMax, r.visitorStayHoursMin);
    return r;
}

TradeSystem::TradeSystem(Things& things, Map& map, CombatSystem& combat, FighterSystem& fighters, HealthSystem& health,
                         JobSystem& jobs, RaidSystem& raids, const DefDatabase& defs, const GameTime& time, Rng& rng, uint64_t seed)
    : things_(things),
      map_(map),
      combat_(combat),
      fighters_(fighters),
      health_(health),
      jobs_(jobs),
      raids_(raids),
      defs_(defs),
      time_(time),
      rng_(rng),
      seed_(seed) {
    rules_ = TradeRules::read(defs_);
    marketRules_ = SlaveMarketRules::read(defs_);
}

int64_t TradeSystem::now() const {
    return time_.seconds;
}

void TradeSystem::emit(EventType type, uint32_t visit, Entity thing, float amount, const std::string& message) const {
    if (events_ == nullptr) {
        return;
    }
    Event e;
    e.type = type;
    e.squad = visit;
    e.thing = thing;
    e.amount = amount;
    e.message = message;
    const entt::registry& reg = things_.registry();
    if (reg.valid(thing)) {
        if (const Thing* t = reg.try_get<Thing>(thing)) {
            e.def = t->def;
        }
        if (const Position* p = reg.try_get<Position>(thing)) {
            e.cell = cellOf(*p);
        }
    }
    events_->push_back(std::move(e));
}

// ---- Goodwill ---------------------------------------------------------------------------------

float TradeSystem::startGoodwill(const std::string& faction) const {
    const Def* def = defs_.find("Factions", faction);
    if (def == nullptr) {
        return 0.0f;
    }
    const float lo = static_cast<float>(def->number("startingGoodwill.0", 0.0));
    const float hi = static_cast<float>(def->number("startingGoodwill.1", lo));
    if (hi <= lo) {
        return lo;
    }
    // From the world seed and the faction's name, so no random number is drawn and every faction keeps its start in a save.
    const float unit = static_cast<float>(splitMix64(seed_ ^ tradeNameHash(faction)) >> 40) / static_cast<float>(1 << 24);
    return std::round(lo + (hi - lo) * unit);
}

float TradeSystem::goodwill(const std::string& faction) const {
    if (owner_ != nullptr) {
        return owner_->goodwill(faction);
    }
    for (const Standing& s : state_.standings) {
        if (s.faction == faction) {
            return s.goodwill;
        }
    }
    return startGoodwill(faction);
}

bool TradeSystem::adjustGoodwill(const std::string& faction, float delta, std::string& error, const std::string& reason) {
    if (owner_ != nullptr) {
        return owner_->adjustGoodwill(faction, delta, error, reason);  // this map's step turns its settlement hostile if need be
    }
    const Def* def = defs_.find("Factions", faction);
    if (def == nullptr) {
        error = "no Factions def '" + faction + "'";
        return false;
    }
    if (!std::isfinite(delta)) {
        error = "the goodwill change must be a number";
        return false;
    }
    const float before = goodwill(faction);
    float after = std::clamp(before + delta, rules_.goodwillMin, rules_.goodwillMax);
    if (def->flag("permanentEnemy")) {
        after = rules_.goodwillMin;
    }
    auto it = std::lower_bound(state_.standings.begin(), state_.standings.end(), faction,
                               [](const Standing& s, const std::string& n) { return s.faction < n; });
    if (it == state_.standings.end() || it->faction != faction) {
        it = state_.standings.insert(it, Standing{faction, before});
    }
    it->goodwill = after;
    if (after != before) {
        state_.goodwillLog.push_back(GoodwillChange{faction, after - before, reason, now()});
        if (state_.goodwillLog.size() > kGoodwillLogSize) {
            state_.goodwillLog.erase(state_.goodwillLog.begin());
        }
        emit(EventType::GoodwillChanged, 0, kNoEntity, after - before, faction);
        if (delta < 0.0f) {
            sendAwayIfHostile(faction);
        }
    }
    return true;
}

Relation TradeSystem::relation(const std::string& faction) const {
    if (peace_ && goodwill(faction) < rules_.alliedAtOrAbove) {
        return Relation::Neutral;  // goodwill itself is kept, so turning the option off brings the old enemies back
    }
    const Def* def = defs_.find("Factions", faction);
    if (def != nullptr && (def->flag("permanentEnemy") || def->flag("hostile"))) {
        return Relation::Hostile;
    }
    if (const Grudge* g = grudge(faction); g != nullptr && !peace_) {
        return Relation::Hostile;  // here, for a while, whatever they think of the colony elsewhere
    }
    if (def != nullptr && def->flag("noReputation")) {
        return Relation::Neutral;
    }
    const float g = goodwill(faction);
    if (def != nullptr && def->flag("neverHostile") && g <= rules_.hostileAtOrBelow) {
        return Relation::Neutral;
    }
    return g <= rules_.hostileAtOrBelow ? Relation::Hostile : g >= rules_.alliedAtOrAbove ? Relation::Ally : Relation::Neutral;
}

// ---- Striking back (docs/design/factions.md) -------------------------------------------------------------------------

const Grudge* TradeSystem::grudge(const std::string& faction) const {
    for (const Grudge& g : state_.grudges) {
        if (g.faction == faction && g.until > now()) {
            return &g;
        }
    }
    return nullptr;
}

bool TradeSystem::neverHostile(const std::string& faction) const {
    const Def* def = defs_.find("Factions", faction);
    return def != nullptr && (def->flag("neverHostile") || def->flag("noReputation"));
}

void TradeSystem::hurt(Entity victim, Entity attacker) {
    const entt::registry& reg = things_.registry();
    if (attacker == victim || !reg.valid(victim) || !reg.valid(attacker) || fighters_.factionOf(attacker) != kPlayerFaction ||
        fighters_.factionOf(victim) == kPlayerFaction || !reg.all_of<Colonist>(victim)) {
        return;
    }
    const Visitor* guest = reg.try_get<Visitor>(victim);
    if (guest != nullptr ? guest->role == VisitorRole::Slave || guest->role == VisitorRole::Arena : state_.grudges.empty()) {
        return;
    }
    const Fighter* f = reg.try_get<Fighter>(attacker);
    struck_.push_back(Struck{fighters_.factionOf(victim), guest != nullptr, f != nullptr && f->forcedTarget == victim});
}

// Who was hit this step, answered now that combat is done with its lists.
void TradeSystem::answerHits() {
    const std::vector<Struck> struck = std::exchange(struck_, {});
    for (const Struck& hit : struck) {
        std::string faction;
        for (const DefId id : defs_.idsOfKind("Factions")) {
            if (raids_.factionId(defs_.get(id).defName()) == hit.side) {
                faction = defs_.get(id).defName();
                break;
            }
        }
        if (faction.empty()) {
            continue;
        }
        const Grudge* known = grudge(faction);
        if (known != nullptr && known->company && known->until > now()) {
            continue;  // they began it, and nobody holds a shot back against anybody (StoryCity.cpp)
        }
        if (known != nullptr) {
            provoke(faction);  // still at it: it goes on
            continue;
        }
        if (!hit.guest || peace_) {
            continue;
        }
        auto it = std::lower_bound(state_.grudges.begin(), state_.grudges.end(), faction, [](const Grudge& g, const std::string& n) { return g.faction < n; });
        if (it == state_.grudges.end() || it->faction != faction) {
            Grudge fresh;
            fresh.faction = faction;
            it = state_.grudges.insert(it, std::move(fresh));
        }
        if (now() - it->lastHit > static_cast<int64_t>(rules_.provokeStrayHours * static_cast<float>(kSecondsPerHour))) {
            it->strays = 0;
        }
        const bool same = it->strays > 0 && now() - it->lastHit < 15;  // the rest of the same burst
        it->lastHit = now();
        it->strays += same ? 0 : 1;
        if (hit.ordered || it->strays > rules_.provokeStrays) {
            provoke(faction);
        }
    }
}

void TradeSystem::provoke(const std::string& faction) {
    if (peace_ || defs_.find("Factions", faction) == nullptr) {
        return;
    }
    auto it = std::lower_bound(state_.grudges.begin(), state_.grudges.end(), faction, [](const Grudge& g, const std::string& n) { return g.faction < n; });
    if (it == state_.grudges.end() || it->faction != faction) {
        Grudge fresh;
        fresh.faction = faction;
        it = state_.grudges.insert(it, std::move(fresh));
    }
    const int64_t last = it->lastHit;
    const bool fresh = it->until <= now() || it->company;
    it->company = false;
    it->lastHit = now();
    it->until = now() + static_cast<int64_t>(rules_.provokeHours * static_cast<float>(kSecondsPerHour));
    const bool again = !fresh && now() - last >= kSecondsPerHour;
    if (fresh) {
        it->waves = 0;
        const Def* def = defs_.find("Factions", faction);
        it->nextWave = def->has("justice") ? now() + static_cast<int64_t>(def->number("justice.everyMinutes", 60.0) * 60.0 * 0.5) : 0;
        for (Visit& visit : state_.visits) {
            if (visit.faction == faction && visit.kind != VisitKind::Orbital && visit.phase != VisitPhase::Defending) {
                defend(visit);
                visit.leaveAt = it->until;
            }
        }
        emit(EventType::RaidDeed, 0, kNoEntity, 0.0f, "provoked: " + faction);
    }
    std::string ignored;
    if (fresh || again) {
        const Def* def = defs_.find("Factions", faction);
        if (!def->flag("permanentEnemy") && !def->flag("noReputation")) {
            adjustGoodwill(faction, fresh ? rules_.provokeCost : rules_.provokeRenewCost, ignored, "you attacked their people");
        }
    }
}

void TradeSystem::openFire(const std::string& faction, int seconds, float perKill) {
    if (peace_ || seconds <= 0 || defs_.find("Factions", faction) == nullptr) {
        return;
    }
    auto it = std::lower_bound(state_.grudges.begin(), state_.grudges.end(), faction, [](const Grudge& g, const std::string& n) { return g.faction < n; });
    if (it == state_.grudges.end() || it->faction != faction) {
        Grudge fresh;
        fresh.faction = faction;
        it = state_.grudges.insert(it, std::move(fresh));
    }
    if (it->until > now() && !it->company) {
        return;  // they fight already, over something worse
    }
    const bool begins = it->until <= now();
    it->company = true;
    it->lastHit = now();
    it->until = now() + seconds;
    it->nextWave = 0;
    companyPerKill_ = perKill;
    if (!begins) {
        return;
    }
    for (Visit& visit : state_.visits) {
        if (visit.faction == faction && visit.kind == VisitKind::Settlement && visit.phase != VisitPhase::Defending) {
            defend(visit, true);
        }
    }
    emit(EventType::RaidDeed, 0, kNoEntity, 0.0f, "provoked: " + faction);
}

void TradeSystem::ceaseFire(const std::string& faction) {
    for (Grudge& g : state_.grudges) {
        if (g.faction == faction && g.company) {
            g.until = std::min(g.until, now());
        }
    }
}

// Those sent after whoever attacked a power that doesn't take it lying down, and the end of a grudge.
void TradeSystem::stepGrudges() {
    for (size_t i = 0; i < state_.grudges.size();) {
        Grudge& g = state_.grudges[i];
        const Def* def = defs_.find("Factions", g.faction);
        if (g.until > now()) {
            if (def != nullptr && g.nextWave > 0 && now() >= g.nextWave && g.waves < static_cast<int>(def->integer("justice.waves", 1))) {
                ++g.waves;
                g.nextWave = now() + static_cast<int64_t>(def->number("justice.everyMinutes", 60.0) * 60.0);
                const float lo = static_cast<float>(def->number("justice.points.0", 400.0));
                const float hi = std::max(lo, static_cast<float>(def->number("justice.points.1", lo)));
                std::string ignored;
                raids_.startRaid(g.faction, lo + rng_.unit() * (hi - lo), -1, ignored);
            }
            ++i;
            continue;
        }
        const bool fought = g.until > 0;
        if (!fought && now() - g.lastHit <= static_cast<int64_t>(rules_.provokeStrayHours * static_cast<float>(kSecondsPerHour))) {
            ++i;
            continue;
        }
        const std::string faction = g.faction;
        state_.grudges.erase(state_.grudges.begin() + static_cast<std::ptrdiff_t>(i));
        if (fought && !hostile(faction)) {
            const FactionId side = raids_.factionId(faction);
            std::vector<uint32_t> squads;
            for (const Squad& s : raids_.state().squads) {
                if (s.side == side && !s.standDown) {
                    squads.push_back(s.id);
                }
            }
            for (const uint32_t s : squads) {
                raids_.withdraw(s);
            }
        }
    }
}

// Arms down: guests again, on their way home or (at home) about their day.
void TradeSystem::calm(Visit& visit) {
    entt::registry& reg = things_.registry();
    for (const Entity m : visit.members) {
        if (!reg.valid(m) || reg.all_of<Visitor>(m) || reg.all_of<Prisoner>(m)) {
            continue;
        }
        reg.emplace<Visitor>(m, Visitor{visit.id, m == visit.trader ? VisitorRole::Trader : VisitorRole::Guard});
        if (Fighter* f = reg.try_get<Fighter>(m); f != nullptr && things_.spawned(m)) {
            f->mode = FightMode::Flee;
            f->advances = false;
            f->retreat = false;
            f->hasGoal = true;
            f->goal = cellOf(reg.get<Position>(m));
            fighters_.replan(m);
        }
    }
    if (visit.kind == VisitKind::Settlement) {
        visit.phase = VisitPhase::Staying;
        if (visit.nextWander != std::numeric_limits<int64_t>::max()) {  // a town's people go by their town (townControl)
            visit.nextWander = now();
        }
    } else if (visit.kind == VisitKind::Convoy) {
        visit.phase = VisitPhase::Staying;  // and on its way again
    } else {
        leave(visit);
    }
}

void TradeSystem::sendAwayIfHostile(const std::string& faction) {
    if (!hostile(faction)) {
        return;
    }
    for (Visit& visit : state_.visits) {
        if (visit.faction == faction && visit.kind == VisitKind::Settlement && visit.phase == VisitPhase::Staying) {
            defend(visit);
        } else if (visit.faction == faction && visit.kind != VisitKind::Orbital && visit.kind != VisitKind::Convoy && visit.phase == VisitPhase::Staying) {
            leave(visit);
        }
    }
}

std::string TradeSystem::factionOf(Entity pawn) const {
    const FactionId id = fighters_.factionOf(pawn);
    if (id == kPlayerFaction) {
        return std::string();
    }
    for (const DefId def : defs_.idsOfKind("Factions")) {
        if (raids_.factionId(defs_.get(def).defName()) == id) {
            return defs_.get(def).defName();
        }
    }
    return std::string();
}

bool TradeSystem::gift(uint32_t visitId, const std::vector<TradeLine>& items, std::string& error) {
    Visit* visit = nullptr;
    for (Visit& v : state_.visits) {
        if (v.id == visitId) {
            visit = &v;
        }
    }
    if (visit == nullptr) {
        error = "no such visit";
        return false;
    }
    if (visit->phase != VisitPhase::Staying) {
        error = visit->phase == VisitPhase::Defending ? "they are fighting the colony" : "they are leaving";
        return false;
    }
    if (items.empty()) {
        error = "nothing to give";
        return false;
    }
    // A ship takes gifts as it trades: over the comms console, from the beacons' cells.
    std::vector<CellPos> beacon;
    const std::vector<CellPos>* from = nullptr;
    if (visit->kind == VisitKind::Orbital) {
        error = orbitalBlocker(kNoEntity);
        if (!error.empty()) {
            return false;
        }
        beacon = beaconCells();
        from = &beacon;
    }
    std::vector<TradeLine> gifts;
    for (const TradeLine& l : items) {
        if (l.count <= 0 || l.count > 1000000) {
            error = "a gift line needs a count from 1 to 1,000,000";
            return false;
        }
        tradeAddStock(gifts, l.thing, l.count);
    }
    double value = 0.0;
    std::string say;
    for (const TradeLine& l : gifts) {
        const Def* def = defs_.find("Things", l.thing);
        if (def == nullptr) {
            error = "no such thing '" + l.thing + "'";
            return false;
        }
        const double each = def->number("stats.marketValue", l.thing == "Silver" ? 1.0 : 0.0);
        if (each <= 0.0) {
            error = def->label() + " is worth nothing as a gift";
            return false;
        }
        if (countOnMap(l.thing, from) < l.count) {
            error = "the colony hasn't " + std::to_string(l.count) + " of " + def->label() + (from != nullptr ? " by a trade beacon" : "");
            return false;
        }
        value += giftWorth(visit->faction, *def, l.count, &say);
    }
    for (const TradeLine& l : gifts) {
        takeFromMap(l.thing, l.count, from);
        if (l.thing == "Silver") {
            visit->silver += l.count;
        } else if (!visit->traderKind.empty()) {
            tradeAddStock(visit->stock, l.thing, l.count);
        }
    }
    std::string ignored;
    adjustGoodwill(visit->faction, static_cast<float>(value / rules_.giftSilverPerPoint), ignored, value < 0.0 ? "an insulting gift" : "a gift");
    if (customs_ != nullptr) {
        customs_->given(visit->faction, say);
    }
    return true;
}

double TradeSystem::giftWorth(const std::string& faction, const Def& def, int count, std::string* say) const {
    const double value = def.number("stats.marketValue", def.defName() == "Silver" ? 1.0 : 0.0) * count;
    return customs_ != nullptr ? customs_->giftWorth(faction, def, tradeWords(def), value, say) : value;
}

void TradeSystem::noteExecuted(Entity prisoner) {
    const std::string faction = factionOf(prisoner);
    std::string ignored;
    if (!faction.empty()) {
        adjustGoodwill(faction, rules_.executedGoodwill, ignored, "a prisoner put to death");
    }
}

void TradeSystem::noteArrested(Entity pawn) {
    forget(pawn);
    const std::string faction = factionOf(pawn);
    std::string ignored;
    if (!faction.empty() && neverHostile(faction)) {
        provoke(faction);
    } else if (!faction.empty()) {
        adjustGoodwill(faction, std::min(0.0f, rules_.hostileAtOrBelow - goodwill(faction)), ignored, "one of theirs arrested");
    }
}

// ---- One traveller ----------------------------------------------------------------------------

Entity TradeSystem::sendTraveller(const std::string& faction, float hours, std::string& error) {
    return sendOne(faction, std::string(), std::string(), false, hours, error);
}

Entity TradeSystem::sendNewcomer(const std::string& faction, const std::string& kind, const std::string& lineage, bool strong, float hours, std::string& error) {
    return sendOne(faction, kind, lineage, strong, hours, error);
}

Entity TradeSystem::sendOne(const std::string& faction, const std::string& kind, const std::string& lineage, bool strong, float hours, std::string& error) {
    const Def* def = defs_.find("Factions", faction);
    if (def == nullptr) {
        error = "no Factions def '" + faction + "'";
        return kNoEntity;
    }
    double sx = 0.0;
    double sy = 0.0;
    int n = 0;
    for (const auto [pawn, colonist, pos] : things_.registry().view<const Colonist, const Position>().each()) {
        if (fighters_.factionOf(pawn) == kPlayerFaction && !health_.incapacitated(pawn)) {
            sx += static_cast<double>(pos.x);
            sy += static_cast<double>(pos.y);
            ++n;
        }
    }
    Visit visit;
    visit.faction = faction;
    visit.side = raids_.factionId(faction);
    const float mx = n > 0 ? static_cast<float>(sx / n) : static_cast<float>(map_.width()) * 0.5f;
    const float my = n > 0 ? static_cast<float>(sy / n) : static_cast<float>(map_.height()) * 0.5f;
    if (!gatherSpot(mx, my, visit.spot) || !pickEntry(visit.spot, -1, visit.entry)) {
        error = "nobody can reach the colony";
        return kNoEntity;
    }
    // Somebody who can look after themselves, when the faction has guards.
    std::vector<std::pair<std::string, VisitorRole>> bring;
    KindInfo info;
    if (!kind.empty()) {
        bring.emplace_back(kind, VisitorRole::Visitor);
    }
    if ((bring.empty() && !pickKinds(*def, "guardKinds", VisitorRole::Visitor, 1, bring, error) && !pickKinds(*def, "visitorKinds", VisitorRole::Visitor, 1, bring, error)) ||
        !readKind(bring.front().first, info, error)) {
        return kNoEntity;
    }
    info.lineage = lineage;
    info.trainedBy = strong ? defs_.find("Factions", info.def->text("faction")) : nullptr;
    visit.id = state_.nextVisit++;
    visit.arrivedAt = now();
    visit.leaveAt = now() + static_cast<int64_t>(hours * static_cast<float>(kSecondsPerHour));
    visit.nextWander = now() + rules_.wanderEverySeconds;
    visit.started = 1;
    spawnGroup(visit, bring, {info}, {visit.entry}, false);
    if (visit.members.empty()) {
        error = "nobody can reach the colony";
        return kNoEntity;
    }
    const Entity pawn = visit.members.front();
    if (rides_) {
        rides_(visit.members, faction);
    }
    state_.visits.push_back(std::move(visit));
    return pawn;
}

void TradeSystem::hostAlone(const std::string& faction, Entity pawn, float hours) {
    takeOut(pawn);
    Visit visit;
    visit.faction = faction;
    visit.side = raids_.factionId(faction);
    visit.entry = visit.spot = cellOf(things_.registry().get<Position>(pawn));
    visit.id = state_.nextVisit++;
    visit.arrivedAt = now();
    visit.leaveAt = now() + static_cast<int64_t>(hours * static_cast<float>(kSecondsPerHour));
    visit.nextWander = now() + rules_.wanderEverySeconds;
    const uint32_t id = visit.id;
    state_.visits.push_back(std::move(visit));
    joinVisit(id, pawn);
}

void TradeSystem::takeOut(Entity pawn) {
    for (size_t i = 0; i < state_.visits.size(); ++i) {
        Visit& visit = state_.visits[i];
        const auto at = std::find(visit.members.begin(), visit.members.end(), pawn);
        if (at == visit.members.end()) {
            continue;
        }
        visit.members.erase(at);
        if (visit.trader == pawn) {
            visit.trader = kNoEntity;
        }
        if (visit.members.empty() && visit.kind == VisitKind::Visitors) {
            state_.visits.erase(state_.visits.begin() + static_cast<std::ptrdiff_t>(i));
        }
        break;
    }
    things_.registry().remove<Visitor>(pawn);
}

bool TradeSystem::joinVisit(uint32_t id, Entity pawn) {
    const auto visit = std::find_if(state_.visits.begin(), state_.visits.end(), [&](const Visit& v) { return v.id == id; });
    if (visit == state_.visits.end()) {
        return false;
    }
    std::string ignored;
    if (!fighters_.setFaction(pawn, visit->side, ignored)) {
        return false;
    }
    things_.registry().emplace_or_replace<Visitor>(pawn, Visitor{id, VisitorRole::Visitor});
    Fighter& f = fighters_.enlist(pawn, "visiting");
    f.mode = FightMode::Flee;
    f.advances = false;
    f.hasGoal = true;
    f.goal = visit->spot;
    fighters_.replan(pawn);
    visit->members.insert(std::upper_bound(visit->members.begin(), visit->members.end(), pawn), pawn);
    ++visit->started;
    return true;
}

void TradeSystem::keepVisit(uint32_t visit, int64_t until) {
    for (Visit& v : state_.visits) {
        if (v.id == visit && v.phase == VisitPhase::Staying) {
            v.leaveAt = until;
            v.nextWander = until;
        }
    }
}

void TradeSystem::sendTo(Entity pawn, CellPos cell) {
    entt::registry& reg = things_.registry();
    Fighter* f = reg.valid(pawn) ? reg.try_get<Fighter>(pawn) : nullptr;
    if (f != nullptr && things_.spawned(pawn) && !health_.incapacitated(pawn)) {
        f->hasGoal = true;
        f->goal = cell;
        fighters_.replan(pawn);
    }
}

void TradeSystem::sendHome(Entity pawn) {
    for (Visit& visit : state_.visits) {
        if (visit.phase == VisitPhase::Staying && std::find(visit.members.begin(), visit.members.end(), pawn) != visit.members.end()) {
            leave(visit);
            return;
        }
    }
}

// ---- Starting a visit -------------------------------------------------------------------------

bool TradeSystem::readKind(const std::string& kindName, KindInfo& out, std::string& error) const {
    const Def* kindDef = defs_.find("PawnKinds", kindName);
    if (kindDef == nullptr) {
        error = "no PawnKinds def '" + kindName + "'";
        return false;
    }
    out.def = kindDef;
    out.defName = kindDef->defName();
    out.race = kindDef->text("race", "Human");
    if (!defs_.idOf("Things", out.race).valid()) {
        error = "pawn kind '" + kindName + "' has an unknown race";
        return false;
    }
    for (size_t w = 0; w < kindDef->count("weapons"); ++w) {
        out.weapons.push_back(kindDef->textAt("weapons", w));
    }
    for (size_t a = 0; a < kindDef->count("apparel"); ++a) {
        const std::string ab = "apparel." + std::to_string(a);
        out.apparel.push_back(KindInfo::Wear{kindDef->text((ab + ".thing").c_str()), static_cast<float>(kindDef->number((ab + ".chance").c_str(), 1.0)),
                                             kindDef->text((ab + ".stuff").c_str())});
    }
    return true;
}

bool TradeSystem::readTownKind(const std::string& faction, const std::string& kindName, KindInfo& out, std::string& error) const {
    if (!readKind(kindName, out, error)) {
        return false;
    }
    if (townRace_ && out.race == "Human" && out.lineage.empty() && troopLineage(defs_, faction, out.def).empty()) {
        out.lineage = townRace_((static_cast<uint64_t>(rng_.next()) << 32) ^ rng_.next());
    }
    return true;
}

bool TradeSystem::nearestFree(float x, float y, CellPos from, int radius, CellPos& out) const {
    const CellPos c0{static_cast<int>(std::floor(x)), static_cast<int>(std::floor(y)), 0};
    Regions& regions = map_.regions();
    for (int r = 0; r <= radius; ++r) {
        for (int dy = -r; dy <= r; ++dy) {
            for (int dx = -r; dx <= r; ++dx) {
                if (std::max(std::abs(dx), std::abs(dy)) != r) {
                    continue;
                }
                const CellPos c{c0.x + dx, c0.y + dy, 0};
                if (!map_.inBounds(c) || !map_.walkable(c) || map_.obstacleDm(c) > 0 || map_.isDoor(c)) {
                    continue;
                }
                if (from.x >= 0 && !regions.canReach(from, c)) {
                    continue;
                }
                out = c;
                return true;
            }
        }
    }
    return false;
}

// A cell near an edge (0 north, 1 east, 2 south, 3 west, -1 any) that can reach `target`.
bool TradeSystem::pickEntry(const CellPos& target, int edge, CellPos& entry) const {
    const int w = map_.width();
    const int h = map_.height();
    if (const SpawnWish* wish = raids_.wish(); wish != nullptr && wish->hasCell) {
        return nearestFree(tradeCentre(wish->cell.x), tradeCentre(wish->cell.y), target, 20, entry);
    }
    const int firstSide = edge >= 0 ? edge : static_cast<int>(rng_.below(4));
    Regions& regions = map_.regions();
    for (int attempt = 0; attempt < (edge >= 0 ? 40 : 160); ++attempt) {
        const int side = (firstSide + attempt / 40) % 4;
        const int along = static_cast<int>(rng_.below(static_cast<uint32_t>(side % 2 == 0 ? w : h)));
        const int d = rules_.edgeDepth;
        const CellPos guess = side == 0 ? CellPos{along, h - 1 - d, 0}
                            : side == 1 ? CellPos{w - 1 - d, along, 0}
                            : side == 2 ? CellPos{along, d, 0}
                                        : CellPos{d, along, 0};
        CellPos c;
        if (nearestFree(tradeCentre(guess.x), tradeCentre(guess.y), CellPos{-1, -1, 0}, 6, c) && regions.canReach(c, target)) {
            entry = c;
            return true;
        }
    }
    return false;
}

bool TradeSystem::spawnPawn(Visit& visit, const KindInfo& kind, VisitorRole role, CellPos cell, uint64_t base, bool defending, const GuestInfo* who, int age) {
    entt::registry& reg = things_.registry();
    const Entity pawn = things_.spawn(kind.race, cell);
    if (pawn == kNoEntity || !reg.all_of<Mover, Posture>(pawn)) {
        things_.destroy(pawn);
        return false;
    }
    Colonist person;
    std::string ignored;
    ColonistGenOptions options;
    options.traitPoints = traitPoints_;
    const std::string lineage = kind.lineage.empty() ? troopLineage(defs_, visit.faction, kind.def) : kind.lineage;
    options.women = womenOnlyLineage(defs_, lineage) || (who != nullptr && who->female);
    options.age = age;
    bool made = generateColonist(defs_, base, false, person, ignored, options);
    for (int tries = 0; tries < 40 && made && who != nullptr && person.female != who->female; ++tries) {
        made = generateColonist(defs_, ++base, false, person, ignored, options);
    }
    if (who != nullptr) {
        person.firstName = who->first;
        person.nickName = who->nick;
        person.lastName = who->last;
    }
    const auto peaceful = [&] { return std::find(person.disabledWorkTags.begin(), person.disabledWorkTags.end(), "Violent") != person.disabledWorkTags.end(); };
    for (int tries = 0; tries < 20 && made && kind.trainedBy != nullptr && peaceful(); ++tries) {
        made = generateColonist(defs_, ++base, false, person, ignored, options);
    }
    if (!made) {
        things_.destroy(pawn);
        return false;
    }
    if (looks_) {
        looks_(pawn, base, person.female, lineage);
    }
    const TroopSpec troops = readTroops(kind.trainedBy != nullptr ? kind.trainedBy : defs_.find("Factions", visit.faction), kind.def);
    const bool soldier = troops.any() && (role == VisitorRole::Guard || defending || kind.trainedBy != nullptr);
    if (soldier) {
        trainTroop(defs_, troops, base, person);
    }
    reg.emplace<Colonist>(pawn, std::move(person));
    reg.emplace<Faction>(pawn, Faction{visit.side});
    if (!defending) {
        reg.emplace<Visitor>(pawn, Visitor{visit.id, role});
    }
    if (!kind.weapons.empty()) {
        const std::string& gun = kind.weapons[rng_.below(static_cast<uint32_t>(kind.weapons.size()))];
        const Entity item = things_.spawn(gun, cell);
        if (item != kNoEntity && !combat_.equip(pawn, item)) {
            things_.destroy(item);
        }
    }
    for (const KindInfo::Wear& wear : kind.apparel) {
        if (rng_.unit() < wear.chance) {
            const Entity item = things_.spawn(wear.thing, cell);
            // As for raiders (RaidSystem::giveGear): clothes no fabric is named for are of cloth.
            const Def* def = defs_.find("Things", wear.thing);
            const bool plainClothes = wear.stuff.empty() && def != nullptr && def->flag("stuffRequired") && def->text("gear.kind") == "Clothing";
            const DefId stuff = wear.stuff.empty() && !plainClothes ? DefId{} : defs_.idOf("Things", plainClothes ? "Cloth" : wear.stuff);
            if (item != kNoEntity && stuff.valid()) {
                entt::registry& wreg = things_.registry();
                wreg.emplace_or_replace<MadeOf>(item, MadeOf{stuff});
                const int hp = combat_.apparelStats().maxHitPoints(wreg.get<Thing>(item).def, stuff);
                wreg.emplace_or_replace<HitPoints>(item, HitPoints{hp, hp});
            }
            if (item != kNoEntity && !combat_.equip(pawn, item)) {
                things_.destroy(item);
            }
        }
    }
    if (customs_ != nullptr && role != VisitorRole::Slave && role != VisitorRole::Arena && !defending) {
        customs_->dress(pawn, visit.faction, base);
    }
    if (coldDresser_) {
        coldDresser_(pawn);
    }
    if (soldier) {
        outfitTroop(things_, health_, defs_, troops, base, pawn);
    }
    markChief(reg, pawn, defs_.find("Factions", visit.faction), kind.def != nullptr ? kind.def->defName() : std::string());
    // Walking as a fighter in the Flee mode: it never looks for enemies or shoots, it only goes to its goal. A settlement's
    // defender fights, from a post in its base.
    Fighter& f = fighters_.enlist(pawn, defending ? "defending" : "visiting");
    f.mode = defending ? FightMode::Fight : FightMode::Flee;
    f.advances = defending;
    f.hasGoal = true;
    f.goal = visit.spot;
    if (defending) {
        f.anchor = visit.spot;
        CellPos post;
        if (settlementCell(visit, post)) {
            f.goal = post;
        }
        f.alert = Alert::Unaware;  // a guard at its post, at ease until it sees or hears something (stealth.md)
    }
    fighters_.replan(pawn);
    visit.members.push_back(pawn);
    if (role == VisitorRole::Trader) {
        visit.trader = pawn;
    }
    return true;
}

void TradeSystem::dropVisits(const std::vector<uint32_t>& ids) {
    std::erase_if(state_.visits, [&](const Visit& v) { return std::find(ids.begin(), ids.end(), v.id) != ids.end(); });
}

bool TradeSystem::startVisit(const std::string& faction, VisitKind kind, const std::string& traderKind, int edge, uint32_t& id,
                             std::string& error) {
    const Def* factionDef = defs_.find("Factions", faction);
    if (factionDef == nullptr) {
        error = "no Factions def '" + faction + "'";
        return false;
    }
    const bool shuttles = landing_ != nullptr && landing_->available();
    if (edge < (shuttles ? kShuttleEdge : -1) || edge > 3) {
        error = shuttles ? "the edge must be -2 (by shuttle), -1 (any) or 0 to 3" : "the edge must be -1 (any) or 0 to 3";
        return false;
    }
    if (edge == kShuttleEdge && kind == VisitKind::Orbital) {
        error = "an orbital trader stays in orbit";
        return false;
    }
    if (kind == VisitKind::Convoy) {
        error = "a convoy comes by the road";
        return false;
    }
    if (kind == VisitKind::Settlement) {
        error = "a settlement's people come with its map";
        return false;
    }
    if (kind == VisitKind::Visitors ? !factionDef->flag("canVisit") : !factionDef->flag("canTrade")) {
        error = "the " + factionDef->label() + " do not " + (kind == VisitKind::Visitors ? "send visitors" : "trade");
        return false;
    }
    if (relation(faction) == Relation::Hostile) {
        error = (factionDef->label().rfind("the ", 0) == 0 ? "" : "the ") + factionDef->label() + " are hostile to the colony";
        return false;
    }
    if (factionDef->flag("neverHostile") && goodwill(faction) <= rules_.shunsAtOrBelow) {
        error = "the " + factionDef->label() + " want nothing to do with the colony";
        return false;
    }
    entt::registry& reg = things_.registry();

    // The trader kind: asked for, else one of the faction's for that way of coming.
    std::string chosenTrader;
    if (kind != VisitKind::Visitors) {
        const char* list = kind == VisitKind::Caravan ? "traders.caravan" : "traders.orbital";
        std::vector<std::string> options;
        for (size_t i = 0; i < factionDef->count(list); ++i) {
            options.push_back(factionDef->textAt(list, i));
        }
        if (!traderKind.empty()) {
            chosenTrader = traderKind;
        } else if (!options.empty()) {
            chosenTrader = options[rng_.below(static_cast<uint32_t>(options.size()))];
        }
        if (defs_.find("TraderKinds", chosenTrader) == nullptr) {
            error = "the " + factionDef->label() + " have no trader kind for that";
            return false;
        }
    }

    // The colony's middle: its colonists' average, else the map's.
    float sx = 0.0f;
    float sy = 0.0f;
    int n = 0;
    for (const auto [pawn, colonist, pos] : reg.view<const Colonist, const Position>().each()) {
        if (fighters_.factionOf(pawn) == kPlayerFaction && !health_.incapacitated(pawn)) {
            sx += pos.x;
            sy += pos.y;
            ++n;
        }
    }
    const float mx = n > 0 ? sx / static_cast<float>(n) : static_cast<float>(map_.width()) * 0.5f;
    const float my = n > 0 ? sy / static_cast<float>(n) : static_cast<float>(map_.height()) * 0.5f;
    CellPos spot;
    if (!gatherSpot(mx, my, spot)) {
        error = "nowhere for visitors to go";
        return false;
    }

    Visit visit;
    visit.kind = kind;
    visit.faction = faction;
    visit.traderKind = chosenTrader;
    visit.side = raids_.factionId(faction);
    visit.arrivedAt = now();
    visit.spot = spot;
    visit.entry = spot;
    const float hour = static_cast<float>(kSecondsPerHour);
    float stayHours = rules_.orbitalStayHours;
    if (kind == VisitKind::Caravan) {
        stayHours = rules_.caravanStayHoursMin + rng_.unit() * (rules_.caravanStayHoursMax - rules_.caravanStayHoursMin);
    } else if (kind == VisitKind::Visitors) {
        stayHours = rules_.visitorStayHoursMin + rng_.unit() * (rules_.visitorStayHoursMax - rules_.visitorStayHoursMin);
    }
    visit.leaveAt = now() + static_cast<int64_t>(stayHours * hour);
    visit.nextWander = now() + rules_.wanderEverySeconds;

    // The trader's silver and stock.
    if (kind != VisitKind::Visitors) {
        rollStock(visit);
    }

    id = 0;
    if (kind == VisitKind::Orbital) {
        visit.id = state_.nextVisit++;
        id = visit.id;
        state_.visits.push_back(std::move(visit));
        const Visit& added = state_.visits.back();
        emit(EventType::VisitArrived, added.id, kNoEntity, static_cast<float>(kind), added.faction);
        return true;
    }

    // By shuttle or on foot (docs/design/landing.md). The draw is made only when shuttles can come at all.
    bool byShuttle = edge == kShuttleEdge;
    const SpawnWish* wish = raids_.wish();
    if (edge == -1 && shuttles && (wish == nullptr || (wish->way != "OnFoot" && !wish->hasCell))) {
        byShuttle = rng_.unit() < landing_->factionChance(faction, kind == VisitKind::Caravan ? "trade" : "visit", landing_->rules().visitShuttleChance);
    }
    if (!byShuttle && !pickEntry(spot, edge, visit.entry)) {
        error = "no way in from that edge to the colony";
        return false;
    }

    // The pawns to bring: the trader and its guards, or a group of villagers.
    std::vector<std::pair<std::string, VisitorRole>> bring;
    if (kind == VisitKind::Caravan) {
        const int guards = rules_.guardCountMin + static_cast<int>(rng_.below(static_cast<uint32_t>(rules_.guardCountMax - rules_.guardCountMin + 1)));
        if (!pickKinds(*factionDef, "traderKinds", VisitorRole::Trader, 1, bring, error) ||
            !pickKinds(*factionDef, "traderGuardKinds", VisitorRole::Guard, guards, bring, error)) {
            return false;
        }
        bringPeople(visit.traderKind, bring);
    } else {
        const int count = rules_.visitorCountMin + static_cast<int>(rng_.below(static_cast<uint32_t>(rules_.visitorCountMax - rules_.visitorCountMin + 1)));
        if (!pickKinds(*factionDef, "visitorKinds", VisitorRole::Visitor, count, bring, error)) {
            return false;
        }
    }
    const Def* seller = defs_.find("TraderKinds", visit.traderKind);
    const bool peopleOfAnyRace = seller != nullptr && seller->flag("peopleOfAnyRace");
    std::vector<KindInfo> infos;
    for (const auto& m : bring) {
        KindInfo info;
        if (!readKind(m.first, info, error)) {
            return false;
        }
        if (m.second == VisitorRole::Slave && peopleOfAnyRace) {
            info.lineage = NewcomerSystem::anyRace(defs_, rng_);
        }
        infos.push_back(std::move(info));
    }

    if (byShuttle) {
        // The shuttle claims a landing site now; its people step out when it touches down (shuttleLanded).
        std::vector<ShuttlePassenger> passengers;
        for (const auto& m : bring) {
            passengers.push_back(ShuttlePassenger{m.first, static_cast<uint8_t>(m.second)});
        }
        uint32_t shuttle = 0;
        std::string why;
        ShuttleOrder order;
        if (const ShuttleCraft* craft = landing_->factionCraft(faction, kind == VisitKind::Caravan ? "trade" : "visit")) {
            order.craft = craft->def;
        }
        order.faction = faction;
        order.visit = state_.nextVisit;
        order.passengers = std::move(passengers);
        order.nearX = mx;
        order.nearY = my;
        if (wish != nullptr && wish->hasCell) {
            order.nearX = tradeCentre(wish->cell.x);
            order.nearY = tradeCentre(wish->cell.y);
            order.useZone = false;
            order.nearest = true;
        }
        if (landing_->land(order, shuttle, why)) {
            const Shuttle* s = landing_->find(shuttle);
            const CellPos door = landing_->door(*s);
            visit.entry = door;
            // They gather a few metres out from the door.
            const float ox = tradeCentre(door.x) - landing_->centreX(*s);
            const float oy = tradeCentre(door.y) - landing_->centreY(*s);
            const float len = std::max(0.001f, std::sqrt(ox * ox + oy * oy));
            if (!nearestFree(tradeCentre(door.x) + ox / len * 4.0f, tradeCentre(door.y) + oy / len * 4.0f, door, 6, visit.spot)) {
                visit.spot = door;
            }
            visit.id = state_.nextVisit++;
            visit.started = static_cast<int>(bring.size());
            id = visit.id;
            state_.visits.push_back(std::move(visit));
            const Visit& added = state_.visits.back();
            emit(EventType::VisitArrived, added.id, kNoEntity, static_cast<float>(kind), added.faction);
            return true;
        }
        if (edge == kShuttleEdge) {
            error = why;
            return false;
        }
        // Nowhere to land: they walk in instead.
        if (!pickEntry(spot, -1, visit.entry)) {
            error = "no way in to the colony";
            return false;
        }
    }

    // Cells for them around the entry, a metre apart (every other cell).
    const std::vector<CellPos> cells = cellsAround(visit.entry, bring.size());
    if (cells.size() < bring.size()) {
        error = "no room at the edge for the visitors";
        return false;
    }

    visit.id = state_.nextVisit;
    spawnGroup(visit, bring, infos, cells, false);
    if (visit.members.empty() || (kind == VisitKind::Caravan && visit.trader == kNoEntity)) {
        for (const Entity m : visit.members) {
            raids_.leaveMap(m);
        }
        error = "the visitors couldn't be made";
        return false;
    }
    ++state_.nextVisit;
    std::sort(visit.members.begin(), visit.members.end());
    visit.started = static_cast<int>(visit.members.size());
    id = visit.id;
    if (rides_) {
        rides_(visit.members, faction);
    }
    state_.visits.push_back(std::move(visit));
    const Visit& added = state_.visits.back();
    emit(EventType::VisitArrived, added.id, added.trader, static_cast<float>(kind), added.faction);
    return true;
}

bool TradeSystem::startConvoy(const std::string& faction, const std::string& traderKind, CellPos entry, int traders, int guards, std::vector<TradeLine> stock,
                              int silver, int town, uint32_t& id, std::string& error) {
    id = 0;
    const Def* factionDef = defs_.find("Factions", faction);
    if (factionDef == nullptr || defs_.find("TraderKinds", traderKind) == nullptr) {
        error = "nobody to send with the goods";
        return false;
    }
    std::vector<std::pair<std::string, VisitorRole>> bring;
    if (!pickKinds(*factionDef, "traderKinds", VisitorRole::Trader, 1, bring, error) ||
        !pickKinds(*factionDef, "traderKinds", VisitorRole::Visitor, traders - 1, bring, error) ||
        !pickKinds(*factionDef, "traderGuardKinds", VisitorRole::Guard, guards, bring, error)) {
        return false;
    }
    std::vector<KindInfo> infos;
    for (const auto& m : bring) {
        KindInfo info;
        if (!readKind(m.first, info, error)) {
            return false;
        }
        infos.push_back(std::move(info));
    }
    const std::vector<CellPos> cells = cellsAround(entry, bring.size());
    if (cells.size() < bring.size()) {
        error = "no room for them there";
        return false;
    }
    Visit visit;
    visit.id = state_.nextVisit;
    visit.kind = VisitKind::Convoy;
    visit.faction = faction;
    visit.traderKind = traderKind;
    visit.side = raids_.factionId(faction);
    visit.arrivedAt = now();
    visit.leaveAt = now() + kSecondsPerDay;
    visit.entry = entry;
    visit.spot = entry;
    visit.silver = silver;
    visit.range = town;
    for (const TradeLine& l : stock) {
        tradeAddStock(visit.stock, l.thing, l.count);
    }
    spawnGroup(visit, bring, infos, cells, false);
    if (visit.trader == kNoEntity) {
        for (const Entity m : visit.members) {
            raids_.leaveMap(m);
        }
        error = "the people couldn't be made";
        return false;
    }
    ++state_.nextVisit;
    std::sort(visit.members.begin(), visit.members.end());
    visit.started = static_cast<int>(visit.members.size());
    id = visit.id;
    state_.visits.push_back(std::move(visit));
    return true;
}

Visit* TradeSystem::convoy(uint32_t id) {
    const auto it = std::find_if(state_.visits.begin(), state_.visits.end(), [id](const Visit& v) { return v.id == id && v.kind == VisitKind::Convoy; });
    return it != state_.visits.end() ? &*it : nullptr;
}

bool TradeSystem::adoptConvoy(const std::string& faction, const std::string& traderKind, const std::vector<Entity>& people, int silver, int town, uint32_t& id) {
    entt::registry& reg = things_.registry();
    id = 0;
    if (people.empty() || defs_.find("Factions", faction) == nullptr || defs_.find("TraderKinds", traderKind) == nullptr) {
        return false;
    }
    Visit visit;
    visit.id = state_.nextVisit++;
    visit.kind = VisitKind::Convoy;
    visit.faction = faction;
    visit.traderKind = traderKind;
    visit.side = raids_.factionId(faction);
    visit.arrivedAt = now();
    visit.leaveAt = now() + kSecondsPerDay;
    visit.entry = cellOf(reg.get<Position>(people.front()));
    visit.spot = visit.entry;
    visit.silver = silver;
    visit.range = town;
    visit.trader = people.front();
    visit.members = people;
    for (const Entity e : people) {
        reg.emplace_or_replace<Visitor>(e, Visitor{visit.id, e == visit.trader ? VisitorRole::Trader : VisitorRole::Guard});
        Fighter f;
        f.mode = FightMode::Flee;
        f.hasGoal = true;
        f.goal = visit.entry;
        f.anchor = visit.entry;
        reg.emplace_or_replace<Fighter>(e, std::move(f));
    }
    std::sort(visit.members.begin(), visit.members.end());
    visit.started = static_cast<int>(visit.members.size());
    id = visit.id;
    state_.visits.push_back(std::move(visit));
    return true;
}

void TradeSystem::convoyArms(uint32_t id, bool up) {
    Visit* visit = convoy(id);
    if (visit == nullptr || visit->phase == VisitPhase::Leaving || (visit->phase == VisitPhase::Defending) == up) {
        return;
    }
    if (up) {
        defend(*visit);
    } else {
        calm(*visit);
    }
}

void TradeSystem::convoyRuns(uint32_t id) {
    if (Visit* visit = convoy(id); visit != nullptr && visit->phase != VisitPhase::Leaving) {
        calm(*visit);
        leave(*visit);
    }
}

bool TradeSystem::pickKinds(const Def& faction, const char* list, VisitorRole role, int count,
                            std::vector<std::pair<std::string, VisitorRole>>& out, std::string& error) const {
    std::vector<std::string> names;
    std::vector<float> weights;
    for (size_t i = 0; i < faction.count(list); ++i) {
        const std::string at = std::string(list) + "." + std::to_string(i);
        if (faction.has((at + ".kind").c_str())) {
            names.push_back(faction.text((at + ".kind").c_str()));
            weights.push_back(static_cast<float>(faction.number((at + ".weight").c_str(), 1.0)));
        } else {
            names.push_back(faction.textAt(list, i));
            weights.push_back(1.0f);
        }
    }
    if (names.empty()) {
        error = std::string("the ") + faction.label() + " have no " + list;
        return false;
    }
    float total = 0.0f;
    for (const float w : weights) {
        total += std::max(0.0f, w);
    }
    for (int k = 0; k < count; ++k) {
        float pick = rng_.unit() * total;
        size_t which = names.size() - 1;
        for (size_t i = 0; i < names.size(); ++i) {
            if (pick < weights[i]) {
                which = i;
                break;
            }
            pick -= weights[i];
        }
        out.emplace_back(names[which], role);
    }
    return true;
}

std::vector<CellPos> TradeSystem::cellsAround(CellPos from, size_t count) const {
    std::vector<CellPos> cells;
    std::vector<CellPos> open{from};
    std::set<int> seen{map_.index(from)};
    for (size_t head = 0; head < open.size() && cells.size() < count && open.size() < 20000; ++head) {
        const CellPos c = open[head];
        if ((c.x + c.y) % 2 == 0 && map_.obstacleDm(c) == 0 && !map_.isDoor(c)) {
            cells.push_back(c);
        }
        const CellPos around[4] = {{c.x + 1, c.y, 0}, {c.x - 1, c.y, 0}, {c.x, c.y + 1, 0}, {c.x, c.y - 1, 0}};
        for (const CellPos& next : around) {
            if (map_.walkable(next) && seen.insert(map_.index(next)).second) {
                open.push_back(next);
            }
        }
    }
    return cells;
}

void TradeSystem::spawnGroup(Visit& visit, const std::vector<std::pair<std::string, VisitorRole>>& bring, const std::vector<KindInfo>& infos,
                             const std::vector<CellPos>& cells, bool defending) {
    for (size_t i = 0; i < bring.size() && i < cells.size(); ++i) {
        const uint64_t base = splitMix64((static_cast<uint64_t>(rng_.next()) << 32) ^ rng_.next());
        spawnPawn(visit, infos[i], bring[i].second, cells[i], base, defending);
    }
}

void TradeSystem::bringPeople(const std::string& traderKind, std::vector<std::pair<std::string, VisitorRole>>& bring) {
    Visit probe;
    probe.traderKind = traderKind;
    probe.kind = VisitKind::Caravan;
    if (!marketRules_.present || !dealsInPeople(probe, false) || defs_.find("PawnKinds", marketRules_.slaveKind) == nullptr) {
        return;
    }
    const int count = marketRules_.broughtMin + static_cast<int>(rng_.below(static_cast<uint32_t>(marketRules_.broughtMax - marketRules_.broughtMin + 1)));
    for (int i = 0; i < count; ++i) {
        bring.emplace_back(marketRules_.slaveKind, VisitorRole::Slave);
    }
}

void TradeSystem::rollStock(Visit& visit) {
    visit.stock.clear();
    const Def* traderDef = defs_.find("TraderKinds", visit.traderKind);
    if (traderDef == nullptr) {
        visit.silver = 0;
        return;
    }
    const double silverMin = traderDef->number("silver.0", 0.0);
    const double silverMax = std::max(silverMin, traderDef->number("silver.1", silverMin));
    visit.silver = static_cast<int>(std::round(silverMin + rng_.unit() * (silverMax - silverMin)));
    const int town = townOf(visit);
    for (size_t i = 0; i < traderDef->count("stock"); ++i) {
        const std::string at = "stock." + std::to_string(i);
        const std::string thing = traderDef->text((at + ".thing").c_str());
        const int lo = static_cast<int>(traderDef->number((at + ".count.0").c_str(), 0.0));
        const int hi = std::max(lo, static_cast<int>(traderDef->number((at + ".count.1").c_str(), lo)));
        const Def* thingDef = defs_.find("Things", thing);
        if (thingDef == nullptr || thingDef->number("stats.marketValue", 0.0) <= 0.0) {
            continue;  // a thing the game doesn't have yet is skipped (the kind's list is written ahead of the items)
        }
        int count = lo + static_cast<int>(rng_.below(static_cast<uint32_t>(hi - lo + 1)));
        if (count > 0 && town >= 0) {  // a town short of it has little to spare, one full of it brings more
            const float share = std::clamp(economy_->fill(town, economy_->goodOf(*thingDef)), rules_.stockShareMin, rules_.stockShareMax);
            count = std::max(1, static_cast<int>(std::lround(static_cast<float>(count) * share)));
        }
        if (count > 0) {
            tradeAddStock(visit.stock, thing, count);
        }
    }
    if (const auto* own = customs_ != nullptr ? customs_->brings(visit.faction) : nullptr) {
        for (const auto& [thing, count] : *own) {  // what they are known for, whoever trades it
            const Def* thingDef = defs_.find("Things", thing);
            if (thingDef != nullptr && thingDef->number("stats.marketValue", 0.0) > 0.0) {
                tradeAddStock(visit.stock, thing, count);
            }
        }
    }
}

bool TradeSystem::startSettlement(const std::string& faction, CellPos spot, int range, int residents, uint32_t& id, std::string& error, int more) {
    const Def* factionDef = defs_.find("Factions", faction);
    if (factionDef == nullptr) {
        error = "no Factions def '" + faction + "'";
        return false;
    }
    if (!map_.inBounds(spot) || !map_.walkable(spot)) {
        error = "the settlement's middle is not open ground";
        return false;
    }
    const bool defending = hostile(faction);
    Visit visit;
    visit.kind = VisitKind::Settlement;
    visit.phase = defending ? VisitPhase::Defending : VisitPhase::Staying;
    visit.faction = faction;
    visit.side = raids_.factionId(faction);
    visit.arrivedAt = now();
    visit.leaveAt = now();
    visit.nextWander = now() + rules_.wanderEverySeconds;
    visit.entry = spot;
    visit.spot = spot;
    visit.range = std::max(1, range);
    visit.restockAt = now() + static_cast<int64_t>(rules_.settlementRestockDays * static_cast<float>(kSecondsPerDay));

    // Who lives there: fighters of a hostile faction; else a trader (if it trades), half guards, half villagers.
    std::vector<std::pair<std::string, VisitorRole>> bring;
    residents = std::max(1, residents);
    if (defending) {
        if (!pickKinds(*factionDef, factionDef->count("pawnKinds") > 0 ? "pawnKinds" : "guardKinds", VisitorRole::Guard, residents, bring, error)) {
            return false;
        }
    } else {
        std::vector<std::string> base;
        for (size_t i = 0; i < factionDef->count("traders.base"); ++i) {
            if (defs_.find("TraderKinds", factionDef->textAt("traders.base", i)) != nullptr) {
                base.push_back(factionDef->textAt("traders.base", i));
            }
        }
        if (factionDef->flag("canTrade") && !base.empty() && factionDef->count("traderKinds") > 0) {
            visit.traderKind = base[rng_.below(static_cast<uint32_t>(base.size()))];
            rollStock(visit);
            if (!pickKinds(*factionDef, "traderKinds", VisitorRole::Trader, 1, bring, error)) {
                return false;
            }
        }
        const int left = residents - static_cast<int>(bring.size());
        const int guards = (left + 1) / 2;
        const char* guardList = factionDef->count("guardKinds") > 0 ? "guardKinds" : "pawnKinds";
        const char* villagerList = factionDef->count("visitorKinds") > 0 ? "visitorKinds" : guardList;
        if (!pickKinds(*factionDef, guardList, VisitorRole::Guard, guards, bring, error) ||
            !pickKinds(*factionDef, villagerList, VisitorRole::Visitor, left - guards + std::max(0, more), bring, error)) {
            return false;
        }
        bringPeople(visit.traderKind, bring);
    }
    // One of them is who leads them, if the story isn't done with that person.
    if (const std::string chief = factionDef->text("chief.kind"); !chief.empty() && chiefWanted_ && chiefWanted_(faction)) {
        bring.back().first = chief;
    }
    std::vector<KindInfo> infos;
    for (const auto& m : bring) {
        KindInfo info;
        if (!readTownKind(faction, m.first, info, error)) {
            return false;
        }
        infos.push_back(std::move(info));
    }
    std::vector<CellPos> cells;
    if (crowdPlaces_.empty()) {
        cells = cellsAround(spot, bring.size());
    } else {
        cells.push_back(spot);  // the trader, or whoever is first
        std::set<int> taken{map_.index(spot)};
        for (size_t tries = 0; tries < bring.size() * 40 && cells.size() < bring.size(); ++tries) {
            const CellPos c = crowdPlaces_[rng_.below(static_cast<uint32_t>(crowdPlaces_.size()))];
            if (map_.walkable(c) && taken.insert(map_.index(c)).second) {
                cells.push_back(c);
            }
        }
    }
    if (cells.size() < bring.size()) {
        error = "no room in the settlement for its people";
        return false;
    }
    visit.id = state_.nextVisit;
    spawnGroup(visit, bring, infos, cells, defending);
    if (visit.members.empty() || (!visit.traderKind.empty() && visit.trader == kNoEntity)) {
        for (const Entity m : visit.members) {
            raids_.leaveMap(m);
        }
        error = "the settlement's people couldn't be made";
        return false;
    }
    ++state_.nextVisit;
    std::sort(visit.members.begin(), visit.members.end());
    visit.started = static_cast<int>(visit.members.size());
    id = visit.id;
    state_.visits.push_back(std::move(visit));
    Visit& added = state_.visits.back();
    if (!defending) {
        wander(added);  // they go about the base at once
    }
    emit(EventType::VisitArrived, added.id, added.trader, static_cast<float>(VisitKind::Settlement), added.faction);
    return true;
}

void TradeSystem::townControl(uint32_t id) {
    for (Visit& v : state_.visits) {
        if (v.id == id) {
            v.nextWander = std::numeric_limits<int64_t>::max();
            v.restockAt = std::numeric_limits<int64_t>::max();
        }
    }
}

Entity TradeSystem::addSettlementMember(uint32_t id, bool guard, CellPos cell, std::string& error, const std::string& kind, const std::string& lineage) {
    Visit* visit = nullptr;
    for (Visit& v : state_.visits) {
        if (v.id == id) {
            visit = &v;
        }
    }
    const Def* factionDef = visit != nullptr ? defs_.find("Factions", visit->faction) : nullptr;
    if (factionDef == nullptr) {
        error = "no such settlement";
        return kNoEntity;
    }
    const bool defending = visit->phase == VisitPhase::Defending;
    const char* guardList = factionDef->count("guardKinds") > 0 ? "guardKinds" : "pawnKinds";
    const char* villagerList = factionDef->count("visitorKinds") > 0 ? "visitorKinds" : guardList;
    std::vector<std::pair<std::string, VisitorRole>> bring;
    KindInfo info;
    if (!pickKinds(*factionDef, guard || defending ? guardList : villagerList, guard ? VisitorRole::Guard : VisitorRole::Visitor, 1,
                   bring, error)) {
        return kNoEntity;
    }
    if (!kind.empty()) {
        bring.front().first = kind;
    }
    if (!readTownKind(visit->faction, bring.front().first, info, error)) {
        return kNoEntity;
    }
    if (!lineage.empty() && info.race == "Human") {
        info.lineage = lineage;
    }
    const size_t before = visit->members.size();
    const uint64_t base = splitMix64((static_cast<uint64_t>(rng_.next()) << 32) ^ rng_.next());
    if (!spawnPawn(*visit, info, bring.front().second, cell, base, defending) || visit->members.size() == before) {
        error = "the newcomer couldn't be made";
        return kNoEntity;
    }
    const Entity pawn = visit->members.back();
    std::sort(visit->members.begin(), visit->members.end());
    ++visit->started;
    return pawn;
}

void TradeSystem::setVisitStock(uint32_t id, std::vector<TradeLine> stock, int silver) {
    for (Visit& v : state_.visits) {
        if (v.id == id) {
            std::sort(stock.begin(), stock.end(), [](const TradeLine& a, const TradeLine& b) { return a.thing < b.thing; });
            v.stock = std::move(stock);
            v.silver = std::max(0, silver);
        }
    }
}

bool TradeSystem::settlementCell(const Visit& visit, CellPos& out) const {
    for (int attempt = 0; attempt < 8 && !crowdPlaces_.empty(); ++attempt) {
        const CellPos c = crowdPlaces_[rng_.below(static_cast<uint32_t>(crowdPlaces_.size()))];
        if (nearestFree(tradeCentre(c.x), tradeCentre(c.y), visit.spot, 2, out)) {
            return true;
        }
    }
    for (int attempt = 0; attempt < 8; ++attempt) {
        const float x = tradeCentre(visit.spot.x) + (rng_.unit() * 2.0f - 1.0f) * static_cast<float>(visit.range);
        const float y = tradeCentre(visit.spot.y) + (rng_.unit() * 2.0f - 1.0f) * static_cast<float>(visit.range);
        if (nearestFree(x, y, visit.spot, 3, out)) {
            return true;
        }
    }
    return false;
}

void TradeSystem::defend(Visit& visit, bool guardsOnly) {
    entt::registry& reg = things_.registry();
    visit.phase = VisitPhase::Defending;
    for (const Entity m : visit.members) {
        if (const Visitor* v = reg.try_get<Visitor>(m); v != nullptr && (v->role == VisitorRole::Slave || v->role == VisitorRole::Arena)) {
            continue;  // the people for sale (and the pit's fighters) have no part in it: nobody shoots them
        }
        if (const Visitor* v = guardsOnly ? reg.try_get<Visitor>(m) : nullptr; v != nullptr && v->role != VisitorRole::Guard) {
            continue;
        }
        reg.remove<Visitor>(m);
        Fighter* f = reg.try_get<Fighter>(m);
        if (f == nullptr || !things_.spawned(m)) {
            continue;
        }
        f->mode = FightMode::Fight;
        f->advances = true;
        f->anchor = visit.spot;
        f->hasGoal = true;
        CellPos post;
        if (visit.kind == VisitKind::Convoy) {
            f->goal = cellOf(reg.get<Position>(m));  // round the goods
        } else if (visit.range > 0 && settlementCell(visit, post)) {
            f->goal = post;  // a market's guards hold where they stand
        }
        fighters_.replan(m);
    }
}

const Visit* TradeSystem::find(uint32_t id) const {
    for (const Visit& v : state_.visits) {
        if (v.id == id) {
            return &v;
        }
    }
    return nullptr;
}

// ---- Trade ------------------------------------------------------------------------------------

int TradeSystem::colonyHas(const std::string& thing) const {
    return countOnMap(thing, nullptr);
}

int TradeSystem::countOnMap(const std::string& thing, const std::vector<CellPos>* cells) const {
    const DefId def = defs_.idOf("Things", thing);
    if (!def.valid()) {
        return 0;
    }
    const entt::registry& reg = things_.registry();
    int64_t total = 0;
    for (const auto [e, t, stack, pos] : reg.view<const Thing, const StackCount, const Position>().each()) {
        if (t.category == ThingCategory::Item && t.def == def &&
            (cells == nullptr || std::binary_search(cells->begin(), cells->end(), cellOf(pos), tradeCellLess))) {
            total += stack.count;
        }
    }
    return static_cast<int>(std::min<int64_t>(total, 2000000000));
}

// ---- Comms console and trade beacons ------------------------------------------------------------

bool TradeSystem::builtAndRunning(Entity building) const {
    const entt::registry& reg = things_.registry();
    return things_.spawned(building) && !reg.all_of<ConstructionSite>(building) && (!running_ || running_(building));
}

Entity TradeSystem::commsConsole(Entity user) const {
    const entt::registry& reg = things_.registry();
    std::vector<Entity> consoles;
    for (const auto [e, t, fp] : reg.view<const Thing, const Footprint>().each()) {
        if (t.category == ThingCategory::Building && defs_.get(t.def).flag("building.commsConsole") && builtAndRunning(e)) {
            consoles.push_back(e);
        }
    }
    std::sort(consoles.begin(), consoles.end());
    if (user == kNoEntity) {
        return consoles.empty() ? kNoEntity : consoles.front();
    }
    if (!things_.spawned(user)) {
        return kNoEntity;
    }
    const CellPos from = cellOf(reg.get<Position>(user));
    Regions& regions = map_.regions();
    for (const Entity console : consoles) {
        // Any cell beside the console that the user can walk to.
        const CellRect rect = reg.get<Footprint>(console).rect();
        for (int y = rect.minY - 1; y <= rect.minY + rect.sizeY; ++y) {
            for (int x = rect.minX - 1; x <= rect.minX + rect.sizeX; ++x) {
                const CellPos c{x, y, rect.level};
                const bool inside = x >= rect.minX && x < rect.minX + rect.sizeX && y >= rect.minY && y < rect.minY + rect.sizeY;
                if (!inside && map_.walkable(c) && (c == from || regions.canReach(from, c))) {
                    return console;
                }
            }
        }
    }
    return kNoEntity;
}

std::vector<Entity> TradeSystem::tradeBeacons() const {
    const entt::registry& reg = things_.registry();
    std::vector<Entity> beacons;
    for (const auto [e, t, fp] : reg.view<const Thing, const Footprint>().each()) {
        if (t.category == ThingCategory::Building && defs_.get(t.def).flag("building.tradeBeacon") && builtAndRunning(e)) {
            beacons.push_back(e);
        }
    }
    std::sort(beacons.begin(), beacons.end());
    return beacons;
}

std::vector<CellPos> TradeSystem::beaconCells() const {
    const entt::registry& reg = things_.registry();
    std::vector<CellPos> cells;
    for (const Entity beacon : tradeBeacons()) {
        const CellPos at = reg.get<Footprint>(beacon).origin;
        const float radius = static_cast<float>(defs_.get(reg.get<Thing>(beacon).def).number("building.tradeRadius", rules_.beaconRadius));
        const int reach = static_cast<int>(std::ceil(radius));
        const int side = 2 * reach + 1;
        // Spread from the beacon over cells in the radius; a wall, a door or rock stops it (RimWorld: the beacon's district).
        std::vector<uint8_t> seen(static_cast<size_t>(side) * static_cast<size_t>(side), 0);
        std::vector<CellPos> open{at};
        seen[static_cast<size_t>(reach * side + reach)] = 1;
        while (!open.empty()) {
            const CellPos c = open.back();
            open.pop_back();
            cells.push_back(c);
            const int steps[4][2] = {{1, 0}, {-1, 0}, {0, 1}, {0, -1}};
            for (const auto& d : steps) {
                const CellPos n{c.x + d[0], c.y + d[1], c.level};
                const int dx = n.x - at.x;
                const int dy = n.y - at.y;
                if (std::abs(dx) > reach || std::abs(dy) > reach ||
                    static_cast<float>(dx * dx + dy * dy) > radius * radius || !map_.inBounds(n)) {
                    continue;
                }
                uint8_t& mark = seen[static_cast<size_t>((dy + reach) * side + dx + reach)];
                if (mark != 0) {
                    continue;
                }
                mark = 1;
                const Passage passage = map_.passage(n);
                if (passage == Passage::Blocked || passage == Passage::Door || map_.terrain(n) == Terrain::Rock) {
                    continue;
                }
                open.push_back(n);
            }
        }
    }
    std::sort(cells.begin(), cells.end(), tradeCellLess);
    cells.erase(std::unique(cells.begin(), cells.end()), cells.end());
    return cells;
}

int TradeSystem::beaconHas(const std::string& thing) const {
    const std::vector<CellPos> cells = beaconCells();
    return countOnMap(thing, &cells);
}

std::string TradeSystem::orbitalBlocker(Entity negotiator) const {
    if (commsConsole(kNoEntity) == kNoEntity) {
        return "the colony needs a powered comms console to talk to the ship";
    }
    if (negotiator != kNoEntity && commsConsole(negotiator) == kNoEntity) {
        return "the negotiator can't get to a powered comms console";
    }
    if (tradeBeacons().empty()) {
        return "the colony needs a powered orbital trade beacon to trade with a ship";
    }
    return std::string();
}

CellPos TradeSystem::dropSpot(const Visit& visit) const {
    if (visit.kind == VisitKind::Orbital) {
        if (CellPos zone; landing_ != nullptr && landing_->goodsSpot(zone)) {
            return zone;  // the player said where things come down (air-traffic.md)
        }
        const std::vector<Entity> beacons = tradeBeacons();
        if (!beacons.empty()) {
            return things_.registry().get<Footprint>(beacons.front()).origin;
        }
    }
    return visit.spot;
}

bool TradeSystem::requestCaravan(const std::string& faction, const std::string& traderKind, Entity negotiator, std::string& error) {
    if (owner_ != nullptr) {
        error = "only the colony's own map has a comms console to call from";
        return false;
    }
    const Def* factionDef = defs_.find("Factions", faction);
    if (factionDef == nullptr) {
        error = "no faction '" + faction + "'";
        return false;
    }
    if (!factionDef->flag("canTrade")) {
        error = "the " + factionDef->label() + " don't send traders";
        return false;
    }
    if (relation(faction) != Relation::Ally) {
        error = "only an allied faction sends a caravan when asked";
        return false;
    }
    if (!traderKind.empty()) {
        bool listed = false;
        for (size_t i = 0; i < factionDef->count("traders.caravan"); ++i) {
            listed = listed || factionDef->textAt("traders.caravan", i) == traderKind;
        }
        if (!listed) {
            error = "the " + factionDef->label() + " have no '" + traderKind + "' caravans";
            return false;
        }
    }
    const entt::registry& reg = things_.registry();
    if (!things_.spawned(negotiator) || !reg.all_of<Mover>(negotiator) || fighters_.factionOf(negotiator) != kPlayerFaction ||
        health_.incapacitated(negotiator)) {
        error = "the caller must be one of the colony's pawns who can act";
        return false;
    }
    if (commsConsole(kNoEntity) == kNoEntity) {
        error = "the colony needs a powered comms console";
        return false;
    }
    if (commsConsole(negotiator) == kNoEntity) {
        error = "the caller can't get to a powered comms console";
        return false;
    }
    const int64_t t = now();
    const int64_t cooldown = static_cast<int64_t>(rules_.requestCooldownDays * static_cast<float>(kSecondsPerDay));
    for (const CommsCall& call : state_.calls) {
        if (call.faction == faction && t < call.at + cooldown) {
            const int64_t hours = (call.at + cooldown - t + kSecondsPerHour - 1) / kSecondsPerHour;
            error = "the " + factionDef->label() + " were asked lately; ask again in " + std::to_string(hours) + " hours";
            return false;
        }
    }
    if (!adjustGoodwill(faction, -rules_.requestGoodwillCost, error, "a caravan called")) {
        return false;
    }
    auto call = std::lower_bound(state_.calls.begin(), state_.calls.end(), faction,
                                 [](const CommsCall& c, const std::string& f) { return c.faction < f; });
    if (call != state_.calls.end() && call->faction == faction) {
        call->at = t;
    } else {
        state_.calls.insert(call, CommsCall{faction, t});
    }
    CaravanRequest request;
    request.faction = faction;
    request.traderKind = traderKind;
    request.arriveAt = t + static_cast<int64_t>(rules_.requestArrivalDays * static_cast<float>(kSecondsPerDay));
    const auto at = std::upper_bound(state_.requests.begin(), state_.requests.end(), request, [](const CaravanRequest& a, const CaravanRequest& b) {
        return a.arriveAt != b.arriveAt ? a.arriveAt < b.arriveAt : a.faction < b.faction;
    });
    state_.requests.insert(at, request);
    emit(EventType::CaravanRequested, 0, negotiator, rules_.requestArrivalDays, faction);
    return true;
}

// Asked-for caravans whose day has come walk in. One that can't (the faction turned hostile, no way in) is dropped.
void TradeSystem::arriveRequested() {
    const int64_t t = now();
    while (!state_.requests.empty() && state_.requests.front().arriveAt <= t) {
        const CaravanRequest request = state_.requests.front();
        state_.requests.erase(state_.requests.begin());
        uint32_t id = 0;
        std::string error;
        if (!startVisit(request.faction, VisitKind::Caravan, request.traderKind, -1, id, error)) {
            emit(EventType::CaravanRequestFailed, 0, kNoEntity, 0.0f, request.faction + ": " + error);
        }
    }
    // Calls whose cooldown is over are forgotten, so a quiet game keeps no state.
    const int64_t cooldown = static_cast<int64_t>(rules_.requestCooldownDays * static_cast<float>(kSecondsPerDay));
    state_.calls.erase(std::remove_if(state_.calls.begin(), state_.calls.end(), [&](const CommsCall& c) { return t >= c.at + cooldown; }),
                       state_.calls.end());
}

bool TradeSystem::paySilver(int count, std::string& error) {
    if (silverOnMap() < count) {
        error = "the colony doesn't have " + std::to_string(count) + " silver";
        return false;
    }
    takeFromMap("Silver", count, nullptr);
    return true;
}

int TradeSystem::silverOnMap() const {
    return colonyHas("Silver");
}

float TradeSystem::priceImprovement(Entity negotiator) const {
    float improvement = 0.0f;
    if (things_.registry().valid(negotiator)) {
        improvement = tradeCurve(rules_.improvementBySocial, static_cast<float>(jobs_.skillLevel(negotiator, "Social")));
        if (talents_ != nullptr) {
            improvement += 1.0f - static_cast<float>(talents_->statFactor(negotiator, "tradePrice"));
        }
    }
    improvement -= disadvantage_;
    return std::clamp(improvement, rules_.improvementFloor, rules_.improvementCap);
}

float TradeSystem::sellFactor(const Def& def) const {
    float factor = 1.0f;
    for (const std::string& word : tradeWords(def)) {
        const auto it = rules_.sellCategoryFactors.find(word);
        if (it != rules_.sellCategoryFactors.end()) {
            factor *= it->second;
        }
    }
    return factor;
}

bool TradeSystem::accepts(const Visit& visit, const Def& def) const {
    if (visit.traderKind.empty() || def.number("stats.marketValue", 0.0) <= 0.0 || def.defName() == "Silver") {
        return false;
    }
    if (tradeHas(rules_.alwaysAccepted, def.defName())) {
        return true;
    }
    const Def* kind = defs_.find("TraderKinds", visit.traderKind);
    if (kind == nullptr) {
        return false;
    }
    const std::vector<std::string> words = tradeWords(def);
    if (kind->flag("refusesRawPlants") && tradeHas(words, "PlantFoodRaw")) {
        return false;
    }
    for (size_t i = 0; i < kind->count("buys"); ++i) {
        if (tradeHas(words, kind->textAt("buys", i))) {
            return true;
        }
    }
    return false;
}

float TradeSystem::unitPrice(const Def& def, bool colonyBuys, float improvement) const {
    const float value = static_cast<float>(def.number("stats.marketValue", 0.0));
    if (colonyBuys) {
        return value * rules_.colonyBuysAt * (1.0f - improvement);
    }
    return std::min(value * rules_.colonySellsAt * sellFactor(def) * (1.0f + improvement), value * rules_.colonyBuysAt * (1.0f - improvement));
}

int TradeSystem::townOf(const Visit& visit) const {
    if (economy_ == nullptr || !economy_->rules().present) {
        return Economy::kNoTown;
    }
    if (visit.kind == VisitKind::Orbital) {
        return economy_->orbit();
    }
    if (visit.kind == VisitKind::Convoy) {
        return visit.range;
    }
    return visit.kind == VisitKind::Settlement ? economy_->townAt(tile_) : economy_->townOf(visit.faction, tile_);
}

float TradeSystem::improvementWith(const Visit& visit, Entity negotiator) const {
    // A settlement gives a little better prices (RimWorld's settlement price improvement offset).
    const float improvement = priceImprovement(negotiator);
    return visit.kind == VisitKind::Settlement ? std::min(rules_.improvementCap, improvement + rules_.settlementDiscount) : improvement;
}

TradeSystem::Quote TradeSystem::quote(const Visit& visit, float improvement, const std::vector<TradeLine>& buy, const std::vector<TradeLine>& sell) const {
    Quote out;
    const int town = townOf(visit);
    std::map<int, float> in;  // what each kind of goods the colony hands over is worth, and what it takes away
    std::map<int, float> away;
    const auto worth = [&](const TradeLine& l, std::map<int, float>& sum) {
        const Def* def = defs_.find("Things", l.thing);
        if (def != nullptr && town >= 0) {
            sum[economy_->goodOf(*def)] += static_cast<float>(def->number("stats.marketValue", 0.0)) * static_cast<float>(l.count);
        }
    };
    for (const TradeLine& l : sell) {
        worth(l, in);
    }
    for (const TradeLine& l : buy) {
        worth(l, away);
    }
    // The colony's goods come in first, then its purchases go out: both along one price curve (Economy::factorOver).
    const auto line = [&](const TradeLine& l, bool buying) {
        const Def* def = defs_.find("Things", l.thing);
        if (def == nullptr) {
            return 0.0;
        }
        float factor = 1.0f;
        if (town >= 0) {
            const int good = economy_->goodOf(*def);
            factor = buying ? economy_->factorOver(town, good, in[good], -away[good]) : economy_->factorOver(town, good, 0.0f, in[good]);
        }
        return static_cast<double>(unitPrice(*def, buying, improvement)) * static_cast<double>(factor) * l.count;
    };
    for (const TradeLine& l : sell) {
        out.sell.push_back(line(l, false));
        out.sellTotal += out.sell.back();
    }
    for (const TradeLine& l : buy) {
        out.buy.push_back(line(l, true));
        out.buyTotal += out.buy.back();
    }
    return out;
}

float TradeSystem::priceNow(const Visit& visit, const Def& def, bool colonyBuys, float improvement) const {
    const int town = townOf(visit);
    return unitPrice(def, colonyBuys, improvement) * (town >= 0 ? economy_->factor(town, economy_->goodOf(def)) : 1.0f);
}

int TradeSystem::priceArrow(const Visit& visit, const Def& def, std::string& why) const {
    const int town = townOf(visit);
    if (town < 0) {
        return 0;
    }
    const int good = economy_->goodOf(def);
    why = economy_->reason(town, good);
    return economy_->arrow(town, good);
}

int TradeSystem::takeFromMap(const std::string& thing, int count, const std::vector<CellPos>* cells) {
    const DefId def = defs_.idOf("Things", thing);
    entt::registry& reg = things_.registry();
    std::vector<Entity> stacks;
    for (const auto [e, t, stack, pos] : reg.view<const Thing, const StackCount, const Position>().each()) {
        if (t.category == ThingCategory::Item && t.def == def &&
            (cells == nullptr || std::binary_search(cells->begin(), cells->end(), cellOf(pos), tradeCellLess))) {
            stacks.push_back(e);
        }
    }
    std::sort(stacks.begin(), stacks.end());
    int taken = 0;
    for (const Entity e : stacks) {
        if (taken >= count) {
            break;
        }
        StackCount& stack = reg.get<StackCount>(e);
        const int n = std::min(stack.count, count - taken);
        taken += n;
        if (n >= stack.count) {
            things_.destroy(e);
        } else {
            stack.count -= n;
        }
    }
    return taken;
}

// Puts `count` of a thing down near `at`, in stacks.
void TradeSystem::dropGoods(CellPos at, const std::string& thing, int count) {
    const Def* def = defs_.find("Things", thing);
    if (def == nullptr) {
        return;
    }
    const int limit = std::max(1, static_cast<int>(def->integer("stackLimit", 1)));
    Regions& regions = map_.regions();
    while (count > 0) {
        const int n = std::min(count, limit);
        CellPos cell = at;
        bool found = false;
        for (int r = 0; r <= rules_.dropRadius && !found; ++r) {
            for (int dy = -r; dy <= r && !found; ++dy) {
                for (int dx = -r; dx <= r; ++dx) {
                    if (std::max(std::abs(dx), std::abs(dy)) != r) {
                        continue;
                    }
                    const CellPos c{at.x + dx, at.y + dy, at.level};
                    if (map_.inBounds(c) && map_.walkable(c) && map_.obstacleDm(c) == 0 && !map_.isDoor(c) &&
                        things_.itemsAt(c).empty() && regions.canReach(at, c)) {
                        cell = c;
                        found = true;
                        break;
                    }
                }
            }
        }
        if (things_.spawn(thing, cell, n) == kNoEntity) {
            break;
        }
        count -= n;
    }
}

bool TradeSystem::trade(uint32_t visitId, Entity negotiator, const std::vector<TradeLine>& buy, const std::vector<TradeLine>& sell,
                        std::string& error) {
    const entt::registry& reg = things_.registry();
    Visit* visit = nullptr;
    for (Visit& v : state_.visits) {
        if (v.id == visitId) {
            visit = &v;
        }
    }
    if (visit == nullptr) {
        error = "no such visit";
        return false;
    }
    if (visit->traderKind.empty()) {
        error = "those visitors have nothing to trade";
        return false;
    }
    if (visit->phase != VisitPhase::Staying) {
        error = visit->phase == VisitPhase::Defending ? "the " + visit->faction + " are fighting the colony" : "the trader is leaving";
        return false;
    }
    if (visit->kind != VisitKind::Orbital &&
        (visit->trader == kNoEntity || !things_.spawned(visit->trader) || health_.incapacitated(visit->trader))) {
        error = "the trader can't trade now";
        return false;
    }
    if (!things_.spawned(negotiator) || !reg.all_of<Mover>(negotiator) || fighters_.factionOf(negotiator) != kPlayerFaction ||
        health_.incapacitated(negotiator)) {
        error = "the negotiator must be one of the colony's pawns who can act";
        return false;
    }
    if (buy.empty() && sell.empty()) {
        error = "nothing to trade";
        return false;
    }
    // A ship is reached over a powered comms console, and what the colony sells or pays lies by a powered trade beacon.
    std::vector<CellPos> beacon;
    const std::vector<CellPos>* from = nullptr;
    if (visit->kind == VisitKind::Orbital) {
        error = orbitalBlocker(negotiator);
        if (!error.empty()) {
            return false;
        }
        beacon = beaconCells();
        from = &beacon;
    }
    const float improvement = improvementWith(*visit, negotiator);

    // Merge the lines by thing and check each.
    std::vector<TradeLine> buys;
    std::vector<TradeLine> sells;
    for (const TradeLine& l : buy) {
        if (l.count <= 0 || l.count > 1000000) {
            error = "a trade line needs a count from 1 to 1,000,000";
            return false;
        }
        tradeAddStock(buys, l.thing, l.count);
    }
    for (const TradeLine& l : sell) {
        if (l.count <= 0 || l.count > 1000000) {
            error = "a trade line needs a count from 1 to 1,000,000";
            return false;
        }
        tradeAddStock(sells, l.thing, l.count);
    }
    for (const TradeLine& l : buys) {
        const Def* def = defs_.find("Things", l.thing);
        if (def == nullptr || def->number("stats.marketValue", 0.0) <= 0.0 || l.thing == "Silver") {
            error = "'" + l.thing + "' can't be bought";
            return false;
        }
        const auto have = std::lower_bound(visit->stock.begin(), visit->stock.end(), l.thing,
                                           [](const TradeLine& s, const std::string& n) { return s.thing < n; });
        if (have == visit->stock.end() || have->thing != l.thing || have->count < l.count) {
            error = "the trader hasn't " + std::to_string(l.count) + " of " + def->label();
            return false;
        }
    }
    for (const TradeLine& l : sells) {
        const Def* def = defs_.find("Things", l.thing);
        if (def == nullptr || def->kind() != "Things" || !accepts(*visit, *def)) {
            error = "the trader won't take '" + l.thing + "'";
            return false;
        }
        if (countOnMap(l.thing, from) < l.count) {
            error = "the colony hasn't " + std::to_string(l.count) + " of " + def->label() + " to sell" +
                    (from != nullptr ? " by a trade beacon" : "");
            return false;
        }
    }
    // Whole silver: the colony pays rounded up and is paid rounded down.
    const Quote deal = quote(*visit, improvement, buys, sells);
    const int cost = static_cast<int>(std::ceil(deal.buyTotal - 1e-4));
    const int gain = static_cast<int>(std::floor(deal.sellTotal + 1e-4));
    const int net = gain - cost;  // silver the trader owes the colony, or minus what the colony owes it
    int paid = 0;
    int surplus = 0;
    if (net < 0) {
        const int silver = countOnMap("Silver", from);
        if (silver < -net) {
            error = "the deal costs " + std::to_string(-net) + " silver and the colony has " + std::to_string(silver) +
                    (from != nullptr ? " by a trade beacon" : "");
            return false;
        }
    } else {
        paid = std::min(net, visit->silver);
        surplus = net - paid;
    }

    // Do it.
    const CellPos dropAt = dropSpot(*visit);
    if (const int town = townOf(*visit); town >= 0) {
        for (const bool selling : {true, false}) {
            for (const TradeLine& l : selling ? sells : buys) {
                const Def& def = *defs_.find("Things", l.thing);
                const float worth = static_cast<float>(def.number("stats.marketValue", 0.0)) * static_cast<float>(l.count);
                economy_->dealt(town, economy_->goodOf(def), selling ? worth : -worth);
            }
        }
    }
    for (const TradeLine& l : sells) {
        takeFromMap(l.thing, l.count, from);
        tradeAddStock(visit->stock, l.thing, l.count);
    }
    for (const TradeLine& l : buys) {
        for (TradeLine& s : visit->stock) {
            if (s.thing == l.thing) {
                s.count -= l.count;
            }
        }
        dropGoods(dropAt, l.thing, l.count);
    }
    visit->stock.erase(std::remove_if(visit->stock.begin(), visit->stock.end(), [](const TradeLine& s) { return s.count <= 0; }),
                       visit->stock.end());
    if (net < 0) {
        takeFromMap("Silver", -net, from);
        visit->silver += -net;
    } else if (paid > 0) {
        visit->silver -= paid;
        dropGoods(dropAt, "Silver", paid);
    }
    emit(EventType::TradeDone, visit->id, visit->trader, static_cast<float>(net),
         surplus > 0 ? visit->faction + ": " + std::to_string(surplus) + " silver of goods given free" : visit->faction);
    return true;
}

// ---- Each step --------------------------------------------------------------------------------

CellPos TradeSystem::edgeGoal(Entity pawn) const {
    const entt::registry& reg = things_.registry();
    const CellPos here = cellOf(reg.get<Position>(pawn));
    const int w = map_.width();
    const int h = map_.height();
    struct Side {
        int d;
        int edge;
    };
    Side sides[4] = {{h - 1 - here.y, 0}, {w - 1 - here.x, 1}, {here.y, 2}, {here.x, 3}};
    std::sort(std::begin(sides), std::end(sides), [](const Side& a, const Side& b) { return a.d != b.d ? a.d < b.d : a.edge < b.edge; });
    Regions& regions = map_.regions();
    for (const Side& s : sides) {
        for (int off = 0; off <= 40; ++off) {
            for (const int sign : {1, -1}) {
                const int along = (s.edge % 2 == 0 ? here.x : here.y) + sign * off;
                const CellPos c = s.edge == 0 ? CellPos{along, h - 1, 0}
                                : s.edge == 1 ? CellPos{w - 1, along, 0}
                                : s.edge == 2 ? CellPos{along, 0, 0}
                                              : CellPos{0, along, 0};
                if (map_.inBounds(c) && map_.walkable(c) && regions.canReach(here, c)) {
                    return c;
                }
            }
        }
    }
    return here;
}

CellPos TradeSystem::leaveGoal(const Visit& visit, Entity pawn) const {
    if (const Shuttle* s = landing_ != nullptr ? landing_->ofVisit(visit.id) : nullptr; s != nullptr && s->phase == ShuttlePhase::Landed) {
        const CellPos door = landing_->inside(*s);
        const CellPos here = cellOf(things_.registry().get<Position>(pawn));
        if (map_.regions().canReach(here, door)) {
            return door;
        }
    }
    return edgeGoal(pawn);
}

bool TradeSystem::gatherSpot(float mx, float my, CellPos& spot) const {
    if (landing_ != nullptr) {
        const std::vector<CellPos> zone = landing_->zoneCells();
        if (!zone.empty()) {
            float sx = 0.0f;
            float sy = 0.0f;
            for (const CellPos& c : zone) {
                sx += tradeCentre(c.x);
                sy += tradeCentre(c.y);
            }
            const float n = static_cast<float>(zone.size());
            if (nearestFree(sx / n, sy / n, CellPos{-1, -1, 0}, 40, spot)) {
                return true;
            }
        }
    }
    return nearestFree(mx, my, CellPos{-1, -1, 0}, 40, spot);
}

void TradeSystem::shuttleLanded(const Shuttle& shuttle) {
    Visit* visit = nullptr;
    for (Visit& v : state_.visits) {
        if (v.id == shuttle.visit) {
            visit = &v;
        }
    }
    if (visit == nullptr || shuttle.passengers.empty()) {
        return;
    }
    std::vector<std::pair<std::string, VisitorRole>> bring;
    std::vector<KindInfo> infos;
    for (const ShuttlePassenger& p : shuttle.passengers) {
        KindInfo info;
        std::string ignored;
        if (p.role > static_cast<uint8_t>(VisitorRole::Guard) || !readKind(p.kind, info, ignored)) {
            continue;  // a kind the data files dropped since it set out stays aboard
        }
        bring.emplace_back(p.kind, static_cast<VisitorRole>(p.role));
        infos.push_back(std::move(info));
    }
    const std::vector<CellPos> cells = cellsAround(landing_->inside(shuttle), bring.size());
    spawnGroup(*visit, bring, infos, cells, false);
    std::sort(visit->members.begin(), visit->members.end());
    // Their stay is counted from the moment they step out.
    const int64_t late = now() - visit->arrivedAt;
    visit->arrivedAt += late;
    visit->leaveAt += late;
    visit->nextWander += late;
}

void TradeSystem::leave(Visit& visit) {
    entt::registry& reg = things_.registry();
    visit.phase = VisitPhase::Leaving;
    visit.leaveAt = now();
    for (const Entity m : visit.members) {
        Fighter* f = reg.try_get<Fighter>(m);
        if (f == nullptr || !things_.spawned(m) || health_.incapacitated(m)) {
            continue;
        }
        f->mode = FightMode::Flee;
        f->hasGoal = true;
        f->goal = leaveGoal(visit, m);
        fighters_.replan(m);
    }
}

void TradeSystem::wander(Visit& visit) {
    entt::registry& reg = things_.registry();
    visit.nextWander = now() + rules_.wanderEverySeconds;
    for (const Entity m : visit.members) {
        const Visitor* v = reg.try_get<Visitor>(m);
        Fighter* f = reg.try_get<Fighter>(m);
        // A settlement's guards walk about too; a trader always stands at the spot.
        const bool walks = v != nullptr && (v->role == VisitorRole::Visitor || (visit.kind == VisitKind::Settlement && v->role == VisitorRole::Guard));
        if (!walks || f == nullptr || !things_.spawned(m) || health_.incapacitated(m) || (kept_ && kept_(m))) {
            continue;
        }
        CellPos goal;
        bool found = false;
        if (visit.kind == VisitKind::Settlement) {
            found = settlementCell(visit, goal);
        } else {
            const float angle = rng_.unit() * 6.2831853f;
            const float dist = rng_.unit() * rules_.wanderRadius;
            found = nearestFree(tradeCentre(visit.spot.x) + std::cos(angle) * dist, tradeCentre(visit.spot.y) + std::sin(angle) * dist,
                                visit.spot, 3, goal);
        }
        if (found) {
            f->hasGoal = true;
            f->goal = goal;
            fighters_.replan(m);
        }
    }
}

void TradeSystem::step(const std::vector<Event>& events) {
    const int64_t t = now();
    const entt::registry& eventReg = things_.registry();
    if (!struck_.empty()) {
        answerHits();
    }
    if (!state_.grudges.empty() && t % 15 == 0) {
        stepGrudges();
    }
    for (size_t i = 0; i < events.size(); ++i) {
        const Event& e = events[i];
        if (e.type == EventType::PrisonerReleased && eventReg.valid(e.thing)) {
            const std::string faction = factionOf(e.thing);
            std::string ignored;
            if (!faction.empty()) {
                adjustGoodwill(faction, rules_.releaseGoodwill, ignored, "a prisoner released");
            }
        } else if (const Grudge* company = e.type == EventType::PawnDied && eventReg.valid(e.thing) && !state_.grudges.empty() ? grudge(factionOf(e.thing)) : nullptr;
                   company != nullptr && company->company) {
            std::string ignored;
            adjustGoodwill(company->faction, companyPerKill_, ignored, "one of theirs killed");
        } else if (e.type == EventType::PawnDied && eventReg.valid(e.thing) && eventReg.all_of<Visitor>(e.thing) &&
                   eventReg.get<Visitor>(e.thing).role != VisitorRole::Arena &&  // a death in the pit is nobody's fault
                   convoy(eventReg.get<Visitor>(e.thing).visit) == nullptr) {     // and on the road there is somebody to blame (Convoys.h)
            std::string ignored;
            adjustGoodwill(factionOf(e.thing), rules_.visitorKilledGoodwill, ignored, "a visitor died");
            if (customs_ != nullptr && eventReg.get<Visitor>(e.thing).role != VisitorRole::Slave) {
                customs_->guestDied(e.thing, factionOf(e.thing));
            }
        }
    }
    if (!state_.standings.empty() && t / kSecondsPerDay > state_.lastDrift) {
        // Goodwill drifts back toward where the faction started, a little every day.
        const float days = static_cast<float>(t / kSecondsPerDay - state_.lastDrift);
        state_.lastDrift = t / kSecondsPerDay;
        for (auto it = state_.standings.begin(); it != state_.standings.end();) {
            const Def* def = defs_.find("Factions", it->faction);
            const float home = startGoodwill(it->faction);
            if (def != nullptr && !def->flag("permanentEnemy")) {
                const float pull = rules_.driftPerDay * days;
                // Earned reputation stays; a grudge fades, but a war doesn't end by waiting (sneed 2026-12-23).
                const bool war = home > rules_.hostileAtOrBelow && it->goodwill <= rules_.hostileAtOrBelow && !def->flag("neverHostile");
                if (it->goodwill < home && !war) {
                    it->goodwill = std::min(home, it->goodwill + pull);
                }
            }
            if (it->goodwill == home) {
                it = state_.standings.erase(it);
            } else {
                ++it;
            }
        }
    }
    if (!state_.requests.empty() || !state_.calls.empty()) {
        arriveRequested();
    }
    if (state_.visits.empty() || t % 15 != 0) {
        return;
    }
    entt::registry& reg = things_.registry();
    const int w = map_.width();
    const int h = map_.height();
    for (size_t i = 0; i < state_.visits.size();) {
        Visit& visit = state_.visits[i];
        visit.members.erase(std::remove_if(visit.members.begin(), visit.members.end(),
                                           [&](Entity m) {
                                               const Health* hp = reg.valid(m) ? reg.try_get<Health>(m) : nullptr;
                                               return !reg.valid(m) || !things_.spawned(m) || (hp != nullptr && hp->dead);
                                           }),
                            visit.members.end());
        if (visit.trader != kNoEntity && std::find(visit.members.begin(), visit.members.end(), visit.trader) == visit.members.end()) {
            visit.trader = kNoEntity;
        }
        bool over = false;
        const Shuttle* shuttle = landing_ != nullptr ? landing_->ofVisit(visit.id) : nullptr;
        if (shuttle != nullptr && shuttle->phase == ShuttlePhase::Descending) {
            ++i;  // still coming down: its people are aboard
            continue;
        }
        if (visit.kind == VisitKind::Orbital) {
            over = t >= visit.leaveAt;
        } else if (visit.kind == VisitKind::Convoy && visit.phase != VisitPhase::Leaving) {
            // ConvoySystem brings it on, starts and ends its fights, and ends it.
        } else if (visit.kind == VisitKind::Settlement) {
            // Its people live there: they go about the base, the trader's goods come again, and they fight once the colony
            // is their enemy. The visit ends only when they are all gone.
            over = visit.members.empty();
            if (!over && visit.phase == VisitPhase::Defending && !hostile(visit.faction)) {
                calm(visit);  // the grudge is over
            }
            if (!over && visit.phase == VisitPhase::Staying) {
                if (hostile(visit.faction)) {
                    const Grudge* why = grudge(visit.faction);
                    defend(visit, why != nullptr && why->company);
                } else {
                    if (t >= visit.nextWander && visit.range > 0) {
                        wander(visit);
                    }
                    if (t >= visit.restockAt) {
                        visit.restockAt = t + static_cast<int64_t>(rules_.settlementRestockDays * static_cast<float>(kSecondsPerDay));
                        if (!visit.traderKind.empty()) {
                            rollStock(visit);
                        }
                        std::string ignored;
                        if (visit.range == 0) {
                            fillStalls(visit, ignored);
                        }
                    }
                }
            }
        } else if (visit.phase == VisitPhase::Defending) {
            // Guests who were attacked fight until it is made good, their time is up or half of them are down.
            const auto able = std::count_if(visit.members.begin(), visit.members.end(), [&](Entity m) { return !health_.incapacitated(m); });
            if (visit.members.empty()) {
                over = true;
            } else if (!hostile(visit.faction) || t >= visit.leaveAt || 2 * able <= visit.started) {
                calm(visit);
            }
        } else if (visit.phase == VisitPhase::Staying) {
            if (visit.members.empty()) {
                over = true;
            } else if (t >= visit.leaveAt) {
                leave(visit);
            } else if (visit.kind == VisitKind::Visitors && t >= visit.nextWander) {
                wander(visit);
            }
        } else {
            std::vector<Entity> gone;
            const bool timedOut = t >= visit.leaveAt + rules_.leaveTimeoutSeconds;
            const bool boarding = shuttle != nullptr && shuttle->phase == ShuttlePhase::Landed;
            const CellPos door = boarding ? landing_->inside(*shuttle) : CellPos{};
            for (const Entity m : visit.members) {
                const CellPos c = cellOf(reg.get<Position>(m));
                if (boarding) {
                    // Within two cells of the door they climb aboard (one that couldn't reach it walks off the map instead).
                    if (timedOut || (std::abs(c.x - door.x) <= 2 && std::abs(c.y - door.y) <= 2)) {
                        gone.push_back(m);
                        continue;
                    }
                }
                // Within a few cells of the edge counts: a group's goal is shared, so the last ones stop a ring or two short of it.
                if (timedOut || c.x <= kEdgeMargin || c.y <= kEdgeMargin || c.x >= w - 1 - kEdgeMargin || c.y >= h - 1 - kEdgeMargin) {
                    gone.push_back(m);
                }
            }
            for (const Entity m : gone) {
                visit.members.erase(std::find(visit.members.begin(), visit.members.end(), m));
                if (visit.trader == m) {
                    visit.trader = kNoEntity;  // or a save made in the next seconds names someone who is gone
                }
                raids_.leaveMap(m);
            }
            over = visit.members.empty();
        }
        if (over) {
            if (shuttle != nullptr) {
                landing_->depart(shuttle->id);  // everyone aboard (or gone): it lifts off
            }
            emit(EventType::VisitLeft, visit.id, kNoEntity, static_cast<float>(visit.kind), visit.faction);
            state_.visits.erase(state_.visits.begin() + static_cast<std::ptrdiff_t>(i));
        } else {
            ++i;
        }
    }
}

void TradeSystem::forget(Entity thing) {
    for (Visit& visit : state_.visits) {
        visit.members.erase(std::remove(visit.members.begin(), visit.members.end(), thing), visit.members.end());
        if (visit.trader == thing) {
            visit.trader = kNoEntity;
        }
    }
}

void TradeSystem::dropGone() {
    const entt::registry& reg = things_.registry();
    for (Visit& visit : state_.visits) {
        std::erase_if(visit.members, [&](Entity m) { return !reg.valid(m); });
        if (visit.trader != kNoEntity && !reg.valid(visit.trader)) {
            visit.trader = kNoEntity;
        }
    }
}

bool TradeSystem::restore(TradeState state, std::string& error) {
    uint32_t last = 0;
    for (const Visit& v : state.visits) {
        if (v.id == 0 || v.id >= state.nextVisit || v.id <= last || defs_.find("Factions", v.faction) == nullptr ||
            (!v.traderKind.empty() && defs_.find("TraderKinds", v.traderKind) == nullptr)) {
            error = "the save has a visit that doesn't fit the data files";
            return false;
        }
        last = v.id;
        for (const TradeLine& s : v.stock) {
            if (s.count <= 0 || defs_.find("Things", s.thing) == nullptr) {
                error = "the save has trader stock that the data files can't place";
                return false;
            }
        }
    }
    state.grudges.erase(std::remove_if(state.grudges.begin(), state.grudges.end(),
                                       [&](const Grudge& g) { return defs_.find("Factions", g.faction) == nullptr; }),
                        state.grudges.end());
    for (const CaravanRequest& r : state.requests) {
        if (defs_.find("Factions", r.faction) == nullptr || (!r.traderKind.empty() && defs_.find("TraderKinds", r.traderKind) == nullptr)) {
            error = "the save has a caravan request that doesn't fit the data files";
            return false;
        }
    }
    std::vector<Standing> kept;
    for (const Standing& s : state.standings) {
        if (defs_.find("Factions", s.faction) != nullptr) {
            kept.push_back(s);  // a faction the data files dropped is forgotten
        }
    }
    state.standings = std::move(kept);
    state_ = std::move(state);
    return true;
}

void TradeSystem::hashState(StateHasher& h) const {
    if (state_.visits.empty() && state_.standings.empty() && state_.nextVisit == 1 && state_.lastDrift == 0 && state_.requests.empty() &&
        state_.calls.empty()) {
        return;  // a game that never met the system hashes as it did before it existed
    }
    for (const Grudge& g : state_.grudges) {
        h.add(g.faction.data(), g.faction.size());
        h.add(g.strays);
        h.add(g.lastHit);
        h.add(g.until);
        h.add(g.nextWave);
        h.add(g.waves);
        h.add(g.company);
    }
    h.add(state_.nextVisit);
    h.add(state_.lastDrift);
    h.add(static_cast<uint64_t>(state_.standings.size()));
    for (const Standing& s : state_.standings) {
        h.add(s.faction.data(), s.faction.size());
        h.add(s.goodwill);
    }
    h.add(static_cast<uint64_t>(state_.visits.size()));
    for (const Visit& v : state_.visits) {
        h.add(v.id);
        h.add(static_cast<int>(v.kind));
        h.add(static_cast<int>(v.phase));
        h.add(v.faction.data(), v.faction.size());
        h.add(v.traderKind.data(), v.traderKind.size());
        h.add(v.side);
        h.add(v.arrivedAt);
        h.add(v.leaveAt);
        h.add(v.nextWander);
        h.add(v.entry.x);
        h.add(v.entry.y);
        h.add(v.spot.x);
        h.add(v.spot.y);
        h.add(v.silver);
        h.add(v.started);
        h.add(entt::to_integral(v.trader));
        h.add(static_cast<uint64_t>(v.stock.size()));
        for (const TradeLine& s : v.stock) {
            h.add(s.thing.data(), s.thing.size());
            h.add(s.count);
        }
        h.add(static_cast<uint64_t>(v.members.size()));
        for (const Entity m : v.members) {
            h.add(entt::to_integral(m));
        }
        if (v.kind == VisitKind::Settlement) {
            h.add(v.restockAt);
            h.add(v.range);
        }
    }
    if (!state_.requests.empty() || !state_.calls.empty()) {  // comms: only once a caravan was asked for
        h.add(static_cast<uint64_t>(state_.requests.size()));
        for (const CaravanRequest& r : state_.requests) {
            h.add(r.faction.data(), r.faction.size());
            h.add(r.traderKind.data(), r.traderKind.size());
            h.add(r.arriveAt);
        }
        h.add(static_cast<uint64_t>(state_.calls.size()));
        for (const CommsCall& c : state_.calls) {
            h.add(c.faction.data(), c.faction.size());
            h.add(c.at);
        }
    }
}

void TradeSystem::hashThing(Entity e, StateHasher& h) const {
    if (const Visitor* v = things_.registry().try_get<Visitor>(e)) {
        h.add(v->visit);
        h.add(static_cast<int>(v->role));
    }
}

}  // namespace colony
