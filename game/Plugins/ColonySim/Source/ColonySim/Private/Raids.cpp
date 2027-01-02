#include "ColonySim/Raids.h"

#include "ColonySim/Airdrop.h"
#include "ColonySim/Construction.h"
#include "ColonySim/Looks.h"
#include "ColonySim/MechClusters.h"
#include "ColonySim/PawnCarry.h"

#include "ColonySim/Animals.h"
#include "ColonySim/Apparel.h"
#include "ColonySim/Clock.h"
#include "ColonySim/Colonist.h"
#include "ColonySim/Combat.h"
#include "ColonySim/Commander.h"
#include "ColonySim/Cover.h"
#include "ColonySim/Defs.h"
#include "ColonySim/Fighters.h"
#include "ColonySim/Hash.h"
#include "ColonySim/Health.h"
#include "ColonySim/Hunter.h"
#include "ColonySim/Jobs.h"
#include "ColonySim/Landing.h"
#include "ColonySim/Flight.h"
#include "ColonySim/Map.h"
#include "ColonySim/PlayerParty.h"
#include "ColonySim/Riding.h"
#include "ColonySim/Narrator.h"
#include "ColonySim/MentalBreaks.h"
#include "ColonySim/Needs.h"
#include "ColonySim/Prisoners.h"
#include "ColonySim/Random.h"
#include "ColonySim/Regions.h"
#include "ColonySim/RoomStats.h"
#include "ColonySim/Rooms.h"
#include "ColonySim/Sites.h"
#include "ColonySim/Trade.h"
#include "ColonySim/Things.h"
#include "ColonySim/Thrown.h"
#include "ColonySim/Travellers.h"

#include <algorithm>
#include <cstdio>
#include <cmath>
#include <set>
#include <utility>

namespace colony {

namespace {

// The part of keepWorkingRadius within which an enemy that isn't aiming at it still stops a hungry colonist's meal.
constexpr float kRaidHomeReach = 7.0f;  // metres from its nest at which a raider is home
constexpr float kRaidsEatingRadius = 0.6f;

// Names are prefixed because Unreal's unity builds merge .cpp files together.

float raidDist(float ax, float ay, float bx, float by) {
    const float dx = ax - bx;
    const float dy = ay - by;
    return std::sqrt(dx * dx + dy * dy);
}

// One of the two is down in the insect lair and the other isn't: 8 m of rock between them, however near they are on the map.
bool apartUnderground(int a, int b) {
    return (a == Map::kDeepLevel) != (b == Map::kDeepLevel);
}

float raidCurve(const std::vector<RaidRules::Point>& curve, float x) {
    if (curve.empty()) {
        return 0.0f;
    }
    if (x <= curve.front().x) {
        return curve.front().y;
    }
    for (size_t i = 1; i < curve.size(); ++i) {
        if (x <= curve[i].x) {
            const float span = curve[i].x - curve[i - 1].x;
            const float t = span > 0.0f ? (x - curve[i - 1].x) / span : 1.0f;
            return curve[i - 1].y + (curve[i].y - curve[i - 1].y) * t;
        }
    }
    return curve.back().y;
}

void raidReadCurve(const Def& def, const char* key, std::vector<RaidRules::Point>& out) {
    const size_t n = def.count(key);
    if (n == 0) {
        return;
    }
    out.clear();
    for (size_t i = 0; i < n; ++i) {
        const std::string base = std::string(key) + "." + std::to_string(i);
        out.push_back(RaidRules::Point{static_cast<float>(def.number((base + ".0").c_str())),
                                       static_cast<float>(def.number((base + ".1").c_str()))});
    }
}

void raidReadRules(const DefDatabase& defs, RaidRules& r) {
    const Def* def = defs.find("Rules", "RaidRules");
    if (def == nullptr) {
        return;
    }
    const auto num = [&](const char* key, float& out) { out = static_cast<float>(def->number(key, out)); };
    const auto whole = [&](const char* key, int& out) { out = static_cast<int>(def->integer(key, out)); };
    num("difficulty.base", r.base);
    num("difficulty.perLevel", r.perLevel);
    num("difficulty.perDay", r.perDay);
    num("difficulty.questLevelShare", r.questLevelShare);
    num("difficulty.eventLevelShare", r.eventLevelShare);
    num("difficulty.perPerson", r.perPerson);
    num("difficulty.mechFighterPower", r.mechFighterPower);
    raidReadCurve(*def, "difficulty.wealthPerHead", r.wealthPerHead);
    raidReadCurve(*def, "difficulty.gearCost", r.gearCost);
    num("plansMinPoints", r.plansMinPoints);
    num("cleverAtPoints", r.cleverAtPoints);
    r.base = std::max(1.0f, r.base);
    r.mechFighterPower = std::max(1.0f, r.mechFighterPower);
    r.cleverAtPoints = std::max(1.0f, r.cleverAtPoints);
    num("buildingWealthFactor", r.buildingWealthFactor);
    num("threatScale", r.threatScale);
    raidReadCurve(*def, "adaptGrowth", r.adaptGrowth);
    raidReadCurve(*def, "adaptFactor", r.adaptFactor);
    raidReadCurve(*def, "adaptDeath", r.adaptDeath);
    raidReadCurve(*def, "adaptDowned", r.adaptDowned);
    num("adaptMin", r.adaptMin);
    num("adaptMax", r.adaptMax);
    num("adaptGraceDays", r.adaptGraceDays);
    num("adaptGrowthHours", r.adaptGrowthHours);
    num("minPoints", r.minPoints);
    num("maxPoints", r.maxPoints);
    num("fleeLostFraction", r.fleeLostFraction);
    r.fightWhenCaught = def->flag("fightWhenCaught", r.fightWhenCaught);
    r.underFireResponds = def->flag("underFireResponds", r.underFireResponds);
    num("caughtRange", r.caughtRange);
    num("giveUpHoursMin", r.giveUpHoursMin);
    num("giveUpHoursMax", r.giveUpHoursMax);
    whole("squadThinkEvery", r.squadThinkEvery);
    num("advanceRatio", r.advanceRatio);
    num("holdRatio", r.holdRatio);
    num("hysteresis", r.hysteresis);
    num("retargetDistance", r.retargetDistance);
    whole("edgeDepth", r.edgeDepth);
    whole("alarmThinkEvery", r.alarmThinkEvery);
    num("alarmUnseenHours", r.alarmUnseenHours);
    num("sightRange", r.sightRange);
    num("keepWorkingRadius", r.keepWorkingRadius);
    num("defenseLine", r.defenseLine);
    num("defenderLeash", r.defenderLeash);
    num("spotLeash", r.spotLeash);
    num("lineMoves", r.lineMoves);
    whole("shelterSearch", r.shelterSearch);
    num("shelterFlee", r.shelterFlee);
    num("shelterDanger", r.shelterDanger);
    num("weightAssault", r.weightAssault);
    num("weightSappers", r.weightSappers);
    num("weightDropPods", r.weightDropPods);
    num("weightThieves", r.weightThieves);
    num("weightKidnappers", r.weightKidnappers);
    num("blockedBoost", r.blockedBoost);
    num("dropPodsMinPoints", r.dropPodsMinPoints);
    num("dropMinDistance", r.dropMinDistance);
    num("dropMaxDistance", r.dropMaxDistance);
    num("sapDamage", r.sapDamage);
    num("sapReach", r.sapReach);
    whole("sapSearch", r.sapSearch);
    num("grabReach", r.grabReach);
    num("stealMass", r.stealMass);
    num("kidnapRange", r.kidnapRange);
    num("rescueRange", r.rescueRange);
    num("seizeRange", r.seizeRange);
    num("weightSiege", r.weightSiege);
    num("siegeMinPoints", r.siegeMinPoints);
    num("campDistanceMax", r.campDistanceMax);
    num("campDistanceMin", r.campDistanceMin);
    num("campArrive", r.campArrive);
    num("campLeash", r.campLeash);
    num("campDefend", r.campDefend);
    num("campSupplies", r.campSupplies);
    num("builderShare", r.builderShare);
    num("buildReach", r.buildReach);
    num("pointsPerMortar", r.pointsPerMortar);
    whole("mortarsMax", r.mortarsMax);
    whole("coverLinesMin", r.coverLinesMin);
    whole("coverLinesMax", r.coverLinesMax);
    whole("coverLengthMin", r.coverLengthMin);
    whole("coverLengthMax", r.coverLengthMax);
    whole("shellsPerMortar", r.shellsPerMortar);
    whole("resupplyAt", r.resupplyAt);
    whole("resupplyShells", r.resupplyShells);
    whole("resupplyMax", r.resupplyMax);
    num("siegeAssaultLost", r.siegeAssaultLost);
    num("siegeDays", r.siegeDays);
    num("coverShare", r.coverShare);
    num("haulPerPoint", r.haulPerPoint);
    num("chargeReach", r.chargeReach);
    num("chargeSeconds", r.chargeSeconds);
    num("chargeRadius", r.chargeRadius);
    num("chargeDamage", r.chargeDamage);
    num("hiddenSight", r.hiddenSight);
    num("hiddenSightDay", r.hiddenSightDay);
    num("strikeRange", r.strikeRange);
    num("takeShare", r.takeShare);
    num("eatRange", r.eatRange);
    num("eatSeconds", r.eatSeconds);
    num("preyAlone", r.preyAlone);
    whole("scoutCount", r.scoutCount);
    num("scoutMinPoints", r.scoutMinPoints);
    num("scoutStaleDays", r.scoutStaleDays);
    num("scoutDistance", r.scoutDistance);
    num("scoutLookSeconds", r.scoutLookSeconds);
    whole("scoutStops", r.scoutStops);
    num("scoutWaitHours.0", r.scoutWaitHoursMin);
    num("scoutWaitHours.1", r.scoutWaitHoursMax);
    num("scoutChance", r.scoutChance);
    for (const std::string& name : def->keys("sabotage")) {
        r.sabotage.emplace_back(name, static_cast<float>(def->number(("sabotage." + name).c_str(), 0.0)));
    }
    r.scoutCount = std::max(1, r.scoutCount);
    r.siegeMortar = def->text("siegeMortar", r.siegeMortar);
    r.siegeCover = def->text("siegeCover", r.siegeCover);
    r.siegeCoverStuff = def->text("siegeCoverStuff", r.siegeCoverStuff);
    r.siegeShell = def->text("siegeShell", r.siegeShell);
    r.mortarsMax = std::max(1, r.mortarsMax);
    r.coverLinesMax = std::max(r.coverLinesMin, r.coverLinesMax);
    r.coverLengthMax = std::max(r.coverLengthMin, r.coverLengthMax);
    r.pointsPerMortar = std::max(1.0f, r.pointsPerMortar);
    r.squadThinkEvery = std::max(1, r.squadThinkEvery);
    r.alarmThinkEvery = std::max(1, r.alarmThinkEvery);
    r.edgeDepth = std::max(0, r.edgeDepth);
    r.adaptGrowthHours = std::max(0.1f, r.adaptGrowthHours);
    r.adaptMax = std::max(r.adaptMin, r.adaptMax);
    r.giveUpHoursMax = std::max(r.giveUpHoursMin, r.giveUpHoursMax);
    if (const Def* needs = defs.find("Rules", "NeedRules")) {
        r.alarmEatBelow = static_cast<float>(needs->number("food.ravenousBelow", r.alarmEatBelow));
    }
}

float raidCentre(int v) {
    return static_cast<float>(v) + 0.5f;
}

}  // namespace

const char* defenseRoleName(DefenseRole role) {
    switch (role) {
        case DefenseRole::Defender: return "Defender";
        case DefenseRole::Shelter: return "Shelter";
        case DefenseRole::KeepWorking: return "KeepWorking";
        case DefenseRole::Medic: return "Medic";
        case DefenseRole::Firefighter: return "Firefighter";
    }
    return "?";
}

const char* squadStateName(SquadState state) {
    switch (state) {
        case SquadState::Advance: return "Advance";
        case SquadState::Hold: return "Hold";
        case SquadState::FallBack: return "FallBack";
        case SquadState::Rout: return "Rout";
    }
    return "?";
}

const char* raidStrategyName(RaidStrategy strategy) {
    switch (strategy) {
        case RaidStrategy::Assault: return "Assault";
        case RaidStrategy::Sappers: return "Sappers";
        case RaidStrategy::DropPods: return "DropPods";
        case RaidStrategy::Thieves: return "Thieves";
        case RaidStrategy::Kidnappers: return "Kidnappers";
        case RaidStrategy::Siege: return "Siege";
        case RaidStrategy::Saboteurs: return "Saboteurs";
        case RaidStrategy::Abductors: return "Abductors";
        case RaidStrategy::Frenzy: return "Frenzy";
        case RaidStrategy::Scouts: return "Scouts";
    }
    return "?";
}

const char* siegeStageName(SiegeStage stage) {
    switch (stage) {
        case SiegeStage::March: return "March";
        case SiegeStage::Build: return "Build";
        case SiegeStage::Shell: return "Shell";
        case SiegeStage::Assault: return "Assault";
    }
    return "?";
}

bool raidStrategyFromName(const std::string& name, RaidStrategy& out) {
    for (int i = 0; i < kRaidStrategyCount; ++i) {
        const RaidStrategy candidate = static_cast<RaidStrategy>(i);
        if (name == raidStrategyName(candidate)) {
            out = candidate;
            return true;
        }
    }
    return false;
}

RaidSystem::RaidSystem(Things& things, Map& map, Rooms& rooms, CombatSystem& combat, HealthSystem& health, JobSystem& jobs,
                       FighterSystem& fighters, const DefDatabase& defs, const GameTime& time, Rng& rng)
    : things_(things),
      map_(map),
      rooms_(rooms),
      combat_(combat),
      health_(health),
      jobs_(jobs),
      fighters_(fighters),
      defs_(defs),
      time_(time),
      rng_(rng) {
    raidReadRules(defs_, rules_);
    marketValue_.assign(defs_.size(), 0.0f);
    armor_.assign(defs_.size(), 0.0f);
    fighterPower_.assign(defs_.size(), 0.0f);
    for (const DefId id : defs_.idsOfKind("Things")) {
        const Def& def = defs_.get(id);
        marketValue_[id.value] = static_cast<float>(def.number("stats.marketValue", 0.0));
        if (def.text("race.intelligence") == "Mechanoid") {
            fighterPower_[id.value] = static_cast<float>(def.number("race.combatPower", 0.0));
        }
        if (def.has("apparel")) {
            // Armour's sharp mitigation, 50% counting like an old armor rating of 1 (docs/design/armour.md).
            armor_[id.value] = static_cast<float>(def.number("gear.mitigation.sharp", 0.0)) / 50.0f;
        }
    }
}

RaidSystem::~RaidSystem() = default;

int64_t RaidSystem::now() const {
    return time_.seconds;
}

// ---- What a faction brings along (docs/design/party-line.md, the Guess) -------------------------------------
// `brings` on a faction: one creature that comes after the biggest raids, a while behind them and on its own feet. It
// belongs to no squad: it hunts by itself, and when the raid is beaten or gone it goes home the way anybody flees. Nothing
// is remembered about it: whether it is due follows from when the squad came, so a loaded game goes on the same.

namespace {

constexpr int64_t kRaidBeastEvery = 30;  // game seconds

struct RaidBeast {
    DefId def;
    float minPoints = 0.0f;
    float cost = 0.0f;
    int64_t after = 0;

    bool comesWith(float points, RaidStrategy strategy) const {
        return def.valid() && points >= minPoints && strategy != RaidStrategy::Scouts && strategy != RaidStrategy::Siege;
    }
};

// One or a list of them; each comes with a raid big enough for it.
std::vector<RaidBeast> raidBeasts(const DefDatabase& defs, const std::string& faction) {
    std::vector<RaidBeast> out;
    const Def* f = defs.find("Factions", faction);
    const size_t n = f != nullptr ? f->count("brings") : 0;
    for (size_t i = 0; i < n; ++i) {
        const std::string at = "brings." + std::to_string(i);
        RaidBeast b;
        b.def = defs.idOf("Things", f->text((at + ".thing").c_str()));
        b.minPoints = static_cast<float>(f->number((at + ".minPoints").c_str(), 0.0));
        b.cost = static_cast<float>(f->number((at + ".cost").c_str(), 0.0));
        b.after = static_cast<int64_t>(f->number((at + ".afterSeconds").c_str(), 0.0));
        out.push_back(b);
    }
    return out;
}

// Those whose people have gone, to be sent home.
template <typename SideOf>
std::vector<Entity> raidBeastStep(Things& things, Map& map, FighterSystem& fighters, HealthSystem& health, const DefDatabase& defs,
                   const std::vector<Squad>& squads, int64_t at, const SideOf& sideOf) {
    entt::registry& reg = things.registry();
    for (const Squad& squad : squads) {
        const int64_t here = at - squad.arrivedAt;
        for (const RaidBeast& beast : raidBeasts(defs, squad.faction)) {
            if (!beast.comesWith(squad.points, squad.strategy) || here < beast.after || here >= beast.after + kRaidBeastEvery ||
                squad.state == SquadState::Rout) {
                continue;
            }
            CellPos cell = squad.entry;
            bool room = false;
            for (int r = 0; r <= 12 && !room; ++r) {
                for (int dy = -r; dy <= r && !room; ++dy) {
                    for (int dx = -r; dx <= r && !room; ++dx) {
                        const CellPos c{squad.entry.x + dx, squad.entry.y + dy, 0};
                        if (std::max(std::abs(dx), std::abs(dy)) == r && map.inBounds(c) && map.walkable(c) && map.obstacleDm(c) == 0) {
                            cell = c;
                            room = true;
                        }
                    }
                }
            }
            const Entity made = room ? things.spawn(beast.def, cell) : Entity{kNoEntity};
            if (made == kNoEntity) {
                continue;
            }
            reg.emplace_or_replace<Faction>(made, Faction{squad.side});
            Fighter& f = fighters.enlist(made, "raiding");
            f.advances = true;
            f.hasGoal = true;
            f.goal = squad.target;
        }
    }
    // Those already here: with nobody of theirs left fighting, they go.
    std::vector<Entity> leaving;
    std::vector<std::pair<Entity, FactionId>> out;
    for (const auto [e, thing, side, f] : reg.view<const Thing, const Faction, const Fighter>().each()) {
        if (thing.def.valid() && f.mode == FightMode::Fight && !reg.all_of<Raider>(e) && thing.category == ThingCategory::Pawn &&
            !reg.any_of<Colonist, Animal>(e) && defs.get(thing.def).text("race.intelligence") == "Horror" && !defs.get(thing.def).has("race.haunt")) {
            out.emplace_back(e, side.id);
        }
    }
    std::sort(out.begin(), out.end());
    for (const auto& [e, side] : out) {
        const bool company = std::any_of(squads.begin(), squads.end(), [&, own = side](const Squad& s) {
            return sideOf(s.faction) == own && s.state != SquadState::Rout && !s.members.empty();
        });
        Hunter* hunter = reg.try_get<Hunter>(e);
        if (company || !things.spawned(e) || health.incapacitated(e)) {
            if (company && hunter != nullptr) {
                hunter->aloneSince = 0;
            }
            continue;
        }
        // A hunter fights on by itself a while: nobody called it off yet.
        if (hunter != nullptr) {
            hunter->aloneSince = hunter->aloneSince == 0 ? at : hunter->aloneSince;
            const double stays = defs.get(reg.get<Thing>(e).def).number("race.hunter.aloneSeconds") * 30.0;
            if (static_cast<double>(at - hunter->aloneSince) < stays) {
                continue;
            }
        }
        leaving.push_back(e);
    }
    return leaving;
}

}  // namespace

bool RaidSystem::goHome(Entity pawn) {
    entt::registry& reg = things_.registry();
    const CellPos from = cellOf(reg.get<Position>(pawn));
    const int w = map_.width();
    const int h = map_.height();
    CellPos best;
    int bestD = -1;
    for (int i = 0; i < 2 * (w + h); i += 4) {
        const CellPos c = i < w ? CellPos{i, 0, 0} : i < 2 * w ? CellPos{i - w, h - 1, 0} : i < 2 * w + h ? CellPos{0, i - 2 * w, 0} : CellPos{w - 1, i - 2 * w - h, 0};
        const int d = std::abs(c.x - from.x) + std::abs(c.y - from.y);
        if ((bestD < 0 || d < bestD) && map_.walkable(c) && map_.regions().canReach(from, c)) {
            best = c;
            bestD = d;
        }
    }
    Fighter* f = reg.try_get<Fighter>(pawn);
    if (bestD < 0 || f == nullptr) {
        return false;  // no way out: it fights on where it is
    }
    f->mode = FightMode::Flee;
    f->hasGoal = true;
    f->goal = best;
    f->retreat = false;
    fighters_.replan(pawn);
    return true;
}

bool RaidSystem::takeAboard(Entity beast, Entity prey) {
    entt::registry& reg = things_.registry();
    if (!mayTake(std::string(), prey) || !goHome(beast)) {
        return false;
    }
    reg.emplace_or_replace<Kidnapped>(prey, Kidnapped{beast});
    if (events_ != nullptr) {
        Event e;
        e.type = EventType::PawnKidnapped;
        e.thing = beast;
        e.target = prey;
        e.def = reg.get<Thing>(prey).def;
        e.cell = cellOf(reg.get<Position>(beast));
        e.message = "lifted";
        events_->push_back(std::move(e));
    }
    callRescue(beast, prey);
    return true;
}

// ---- Raid points ------------------------------------------------------------------------------

void RaidSystem::setValues(const RoomStats* values) {
    values_ = values;
    for (const DefId id : defs_.idsOfKind("Things")) {
        if (values != nullptr && marketValue_[id.value] <= 0.0f && !defs_.get(id).has("stats.marketValue")) {
            marketValue_[id.value] = values->itemMarketValue(id);
        }
    }
}

// One of a thing, with the stuff it is made of.
float RaidSystem::valueOf(Entity thing, DefId def) const {
    float value = def.value < marketValue_.size() ? marketValue_[def.value] : 0.0f;
    if (values_ == nullptr) {
        return value;
    }
    const entt::registry& reg = things_.registry();
    if (reg.all_of<BuiltOf>(thing)) {
        return values_->marketValueOf(thing);
    }
    if (const MadeOf* made = reg.try_get<MadeOf>(thing); made != nullptr && made->stuff.valid() && !defs_.get(def).has("stats.marketValue")) {
        value += values_->itemStuffCount(def) * marketValue_[made->stuff.value];
    }
    return value;
}

float RaidSystem::colonyWealth(float buildingFactor) const {
    const entt::registry& reg = things_.registry();
    double items = 0.0;
    double buildings = 0.0;
    // In id order, so the sum is the same after a load (the registry's own order is not).
    std::vector<Entity> all(reg.view<const Thing>().begin(), reg.view<const Thing>().end());
    std::sort(all.begin(), all.end());
    for (const Entity e : all) {
        const Thing& thing = reg.get<Thing>(e);
        const float value = valueOf(e, thing.def);
        if (value <= 0.0f) {
            continue;
        }
        if (thing.category == ThingCategory::Item) {
            // On the map, or carried and worn by the player's pawns.
            const EquippedBy* by = reg.try_get<EquippedBy>(e);
            if (by != nullptr ? fighters_.factionOf(by->pawn) != kPlayerFaction : !reg.all_of<Position>(e)) {
                continue;
            }
            if (reg.all_of<SiteStock>(e)) {
                continue;  // still lying in the place to explore it belongs to
            }
            const StackCount* stack = reg.try_get<StackCount>(e);
            items += static_cast<double>(value) * (stack != nullptr ? stack->count : 1);
        } else if (thing.category == ThingCategory::Building && reg.all_of<Position>(e) && !reg.all_of<Unowned>(e)) {
            buildings += value;
        } else if (thing.category == ThingCategory::Pawn && things_.spawned(e) && fighters_.factionOf(e) == kPlayerFaction) {
            // Colonists and tame animals count for their own value too (T1, wiki "Raid points").
            const Health* h = reg.try_get<Health>(e);
            items += h != nullptr && h->dead ? 0.0 : static_cast<double>(value);
        }
    }
    return static_cast<float>(items + buildings * buildingFactor);
}

float RaidSystem::adaptationFactor() const {
    return 1.0f + (raidCurve(rules_.adaptFactor, state_.adaptDays) - 1.0f) * adaptImpact_;
}

void RaidSystem::setAdaptation(float growth, float impact) {
    adaptGrowthRate_ = std::max(0.0f, growth);
    adaptImpact_ = std::clamp(impact, 0.0f, 1.0f);
}

// Every 12 hours the days grow by the step list; whenever a colonist goes down or dies they fall.
void RaidSystem::thinkAdaptation() {
    const entt::registry& reg = things_.registry();
    const int64_t interval = static_cast<int64_t>(rules_.adaptGrowthHours * 3600.0f);
    int guard = 0;
    while (now() >= state_.nextAdaptGrowth && guard++ < 1000) {
        state_.nextAdaptGrowth += interval;
        float add = 0.0f;
        for (const RaidRules::Point& p : rules_.adaptGrowth) {
            if (state_.adaptDays >= p.x) {
                add = p.y;
            }
        }
        add *= 0.5f * adaptGrowthRate_ * (rules_.adaptGrowthHours / 12.0f);
        const float graceDays = static_cast<float>(state_.nextAdaptGrowth - interval) / static_cast<float>(kSecondsPerDay);
        float days = state_.adaptDays + add;
        if (graceDays < rules_.adaptGraceDays) {
            days = std::min(days, std::max(state_.adaptDays, 0.0f));
        }
        state_.adaptDays = std::clamp(days, rules_.adaptMin, rules_.adaptMax);
    }
    // Who is on the colony's books now, in id order.
    std::vector<Entity> live;
    for (const Entity e : reg.view<const Colonist>()) {
        const Health* h = reg.try_get<Health>(e);
        if (things_.spawned(e) && fighters_.factionOf(e) == kPlayerFaction && (h == nullptr || !h->dead)) {
            live.push_back(e);
        }
    }
    std::sort(live.begin(), live.end());
    const float population = static_cast<float>(std::max<size_t>(live.size(), state_.adaptPawns.size()));
    std::vector<RaidState::AdaptPawn> next;
    size_t known = 0;
    float lost = 0.0f;
    for (const Entity e : live) {
        const Health* h = reg.try_get<Health>(e);
        const bool downed = h != nullptr && h->downed;
        while (known < state_.adaptPawns.size() && state_.adaptPawns[known].pawn < e) {
            // Gone from the books: dead (it loses the most) or just gone (nothing).
            const Entity gone = state_.adaptPawns[known].pawn;
            const Health* gh = reg.valid(gone) ? reg.try_get<Health>(gone) : nullptr;
            if (gh != nullptr && gh->dead) {
                lost += raidCurve(rules_.adaptDeath, population);
            }
            ++known;
        }
        bool wasDowned = downed;  // somebody new is not counted as going down
        if (known < state_.adaptPawns.size() && state_.adaptPawns[known].pawn == e) {
            wasDowned = state_.adaptPawns[known].downed;
            ++known;
        }
        if (downed && !wasDowned) {
            lost += raidCurve(rules_.adaptDowned, population);
        }
        next.push_back(RaidState::AdaptPawn{e, downed});
    }
    for (; known < state_.adaptPawns.size(); ++known) {
        const Entity gone = state_.adaptPawns[known].pawn;
        const Health* gh = reg.valid(gone) ? reg.try_get<Health>(gone) : nullptr;
        if (gh != nullptr && gh->dead) {
            lost += raidCurve(rules_.adaptDeath, population);
        }
    }
    state_.adaptPawns = std::move(next);
    if (lost > 0.0f) {
        state_.adaptDays = std::clamp(state_.adaptDays - lost, rules_.adaptMin, rules_.adaptMax);
    }
}

int RaidSystem::colonistCount() const {
    const entt::registry& reg = things_.registry();
    int count = 0;
    for (const auto [pawn, colonist] : reg.view<const Colonist>().each()) {
        const Health* h = reg.try_get<Health>(pawn);
        if (things_.spawned(pawn) && fighters_.factionOf(pawn) == kPlayerFaction && (h == nullptr || !h->dead) && !reg.all_of<HouseGuest>(pawn)) {
            ++count;
        }
    }
    return count;
}

RaidSystem::Threat RaidSystem::threat(bool quest) const {
    const entt::registry& reg = things_.registry();
    const auto tuned = [&](const char* key, float usual) { return threatTuning_ ? threatTuning_(key, usual) : usual; };
    Threat t;
    t.level = level_ ? std::max(1, level_()) : 1;
    t.wealth = colonyWealth();
    // Who can fight, and with what. Whole numbers are added up, so the registry's order (not the same after a load)
    // makes no difference.
    int64_t people = 0;
    int64_t mechPower = 0;
    int64_t gear = 0;
    for (const auto [pawn, thing] : reg.view<const Thing>().each()) {
        if (thing.category != ThingCategory::Pawn || fighters_.factionOf(pawn) != kPlayerFaction || !things_.spawned(pawn) || reg.all_of<HouseGuest>(pawn)) {
            continue;
        }
        const Health* h = reg.try_get<Health>(pawn);
        if (h != nullptr && h->dead) {
            continue;
        }
        if (thing.def.value < fighterPower_.size() && fighterPower_[thing.def.value] > 0.0f) {
            mechPower += static_cast<int64_t>(fighterPower_[thing.def.value]);
        } else if (reg.all_of<Colonist>(pawn)) {
            ++people;
        }
    }
    for (const auto [item, by, thing] : reg.view<const EquippedBy, const Thing>().each()) {
        if (thing.def.value < marketValue_.size() && reg.valid(by.pawn) && reg.all_of<Colonist>(by.pawn) &&
            fighters_.factionOf(by.pawn) == kPlayerFaction) {
            gear += static_cast<int64_t>(valueOf(item, thing.def));
        }
    }
    t.fighters = static_cast<float>(people) + static_cast<float>(mechPower) / rules_.mechFighterPower;
    t.gearEach = people > 0 ? static_cast<float>(gear) / static_cast<float>(people) : 0.0f;

    t.base = std::max(1.0f, tuned("threat.base", rules_.base));
    const float share = std::clamp(tuned(quest ? "threat.questLevelShare" : "threat.eventLevelShare", quest ? rules_.questLevelShare : rules_.eventLevelShare), 0.0f, 1.0f);
    t.levelPart = share * tuned("threat.perLevel", rules_.perLevel) * static_cast<float>(t.level - 1);
    // What the colony is worth in the same measure: its people, each counting for more the richer it is. The base stands
    // for the first of them, so a lone castaway adds nothing.
    const float perHead = t.fighters > 0.0f ? t.wealth / t.fighters : 0.0f;
    const float colony = t.fighters * tuned("threat.perPerson", rules_.perPerson) * raidCurve(rules_.wealthPerHead, perHead);
    t.colonyPart = (1.0f - share) * std::max(0.0f, colony - t.base);
    const float days = static_cast<float>(static_cast<double>(now()) / static_cast<double>(kSecondsPerDay));
    t.dayFactor = 1.0f + tuned("threat.perDay", rules_.perDay) * days;
    if (!quest) {
        // After deaths and downed people the events ease off until the colony is back on its feet (RimWorld's adaptation,
        // only ever as a relief).
        const float usual = 1.0f + (raidCurve(rules_.adaptFactor, 0.0f) - 1.0f) * adaptImpact_;
        t.relief = std::min(1.0f, adaptationFactor() / std::max(0.01f, usual));
    }
    t.difficulty = (t.base + t.levelPart + t.colonyPart) * t.dayFactor * t.relief;
    t.enemyCost = raidCurve(rules_.gearCost, t.gearEach);
    // A difficulty of rules_.base is always one enemy, also when the player raises the base in the menu.
    t.points = t.difficulty / rules_.base * t.enemyCost * rules_.threatScale;
    return t;
}

float RaidSystem::threatPoints(float scale) const {
    const float tune = threatTuning_ ? threatTuning_("events.factor", 1.0f) : 1.0f;
    return std::clamp(threat(false).points * scale * tune, rules_.minPoints, rules_.maxPoints);
}

float RaidSystem::questPoints() const {
    return std::clamp(threat(true).points * questScale_, rules_.minPoints, rules_.maxPoints);
}

// ---- Commands ---------------------------------------------------------------------------------

FactionId RaidSystem::factionId(const std::string& faction) {
    for (size_t i = 0; i < state_.factions.size(); ++i) {
        if (state_.factions[i] == faction) {
            return static_cast<FactionId>(i + 2);
        }
    }
    state_.factions.push_back(faction);
    return static_cast<FactionId>(state_.factions.size() + 1);
}

bool RaidSystem::findEntry(int edge, CellPos& target, CellPos& entry, std::string& error) {
    entt::registry& reg = things_.registry();
    // What it goes for: the player's colonist nearest the middle of the map, else the middle.
    const float mid = static_cast<float>(map_.width()) * 0.5f;
    target = CellPos{map_.width() / 2, map_.height() / 2, 0};
    bool hasTarget = false;
    float bestD = 0.0f;
    for (const auto [pawn, colonist, pos] : reg.view<const Colonist, const Position>().each()) {
        if (fighters_.factionOf(pawn) != kPlayerFaction || health_.incapacitated(pawn)) {
            continue;
        }
        const float d = raidDist(pos.x, pos.y, mid, static_cast<float>(map_.height()) * 0.5f);
        const CellPos c = cellOf(pos);
        if (!hasTarget || d < bestD || (d == bestD && (c.y < target.y || (c.y == target.y && c.x < target.x)))) {
            target = c;
            bestD = d;
            hasTarget = true;
        }
    }
    if (!hasTarget && !nearestFree(raidCentre(target.x), raidCentre(target.y), 0, target, 30, target)) {
        error = "nowhere for a raid to go";
        return false;
    }
    // Where it walks in: a cell near the chosen edge that can reach the target.
    if (!pickEntry(edge, target, true, entry)) {
        error = "no way in from that edge to the colony";
        return false;
    }
    return true;
}

bool RaidSystem::startRaid(const std::string& faction, float points, int edge, std::string& error) {
    return startRaid(faction, points, edge, RaidStrategy::Assault, -1.0f, error);
}

bool RaidSystem::startParty(const std::string& faction, int count, std::string& error) {
    party_ = std::max(1, count);
    const bool started = startRaid(faction, rules_.minPoints, -1, RaidStrategy::Assault, -1.0f, error);
    party_ = 0;
    return started;
}

bool RaidSystem::readPawnKind(const std::string& name, const Def* faction, PawnKind& out, std::string& error) const {
    const Def* kindDef = defs_.find("PawnKinds", name);
    if (kindDef == nullptr) {
        error = "there is no PawnKinds def '" + name + "'";
        return false;
    }
    out = PawnKind{};
    out.defName = kindDef->defName();
    out.race = kindDef->text("race", "Human");
    out.troops = readTroops(faction, kindDef);
    out.combatPower = static_cast<float>(kindDef->number("combatPower", 0.0)) * out.troops.cost;
    for (size_t w = 0; w < kindDef->count("weapons"); ++w) {
        out.weapons.push_back(kindDef->textAt("weapons", w));
    }
    for (size_t a = 0; a < kindDef->count("apparel"); ++a) {
        const std::string ab = "apparel." + std::to_string(a);
        out.apparel.push_back(PawnKind::Wear{kindDef->text((ab + ".thing").c_str()), static_cast<float>(kindDef->number((ab + ".chance").c_str(), 1.0)),
                                             kindDef->text((ab + ".stuff").c_str())});
    }
    if (out.combatPower <= 0.0f || !defs_.idOf("Things", out.race).valid()) {
        error = "pawn kind '" + out.defName + "' has no combat power or an unknown race";
        return false;
    }
    return true;
}

std::vector<CellPos> RaidSystem::cellsFrom(CellPos from, size_t count) const {
    std::vector<CellPos> cells;
    std::vector<CellPos> open{from};
    std::set<int> seen{map_.index(from)};
    for (size_t head = 0; head < open.size() && cells.size() < count && open.size() < 20000; ++head) {
        const CellPos c = open[head];
        if ((c.x + c.y) % 2 == 0 && map_.obstacleDm(c) == 0 && !map_.isDoor(c)) {
            cells.push_back(c);
        }
        const CellPos around[4] = {{c.x + 1, c.y, c.level}, {c.x - 1, c.y, c.level}, {c.x, c.y + 1, c.level}, {c.x, c.y - 1, c.level}};
        for (const CellPos& n : around) {
            if (map_.walkable(n) && seen.insert(map_.index(n)).second) {
                open.push_back(n);
            }
        }
    }
    return cells;
}

int RaidSystem::sendLanders(const Squad& squad, std::vector<std::string>& kinds, CellPos& entry) {
    const ShuttleCraft* craft = landing_ != nullptr ? landing_->factionCraft(squad.faction, "raid") : nullptr;
    if (craft == nullptr) {
        return 0;
    }
    int sent = 0;
    const LandingRules& rules = landing_->rules();
    for (int n = 0; n < rules.raidMaxLanders && !kinds.empty(); ++n) {
        ShuttleOrder order;
        order.craft = craft->def;
        order.faction = squad.faction;
        order.squad = squad.id;
        order.nearX = raidCentre(squad.target.x);
        order.nearY = raidCentre(squad.target.y);
        order.useZone = false;
        order.minM = rules.raidMinM;
        order.maxM = rules.raidMaxM;
        if (wish_ != nullptr && wish_->hasCell) {
            order.nearX = raidCentre(wish_->cell.x);
            order.nearY = raidCentre(wish_->cell.y);
            order.nearest = true;
        }
        order.mustReach = true;
        order.reach = squad.target;
        order.stayS = rules.raidStayS;
        const size_t load = std::min(kinds.size(), static_cast<size_t>(craft->seats));
        for (size_t i = 0; i < load; ++i) {
            order.passengers.push_back(ShuttlePassenger{kinds[i], 0});
        }
        uint32_t id = 0;
        std::string why;
        if (!landing_->land(order, id, why)) {
            // Asked for from the developer menu: look over the whole map before giving up.
            order.nearest = wish_ != nullptr && !order.nearest;
            if (!order.nearest || !landing_->land(order, id, why)) {
                break;
            }
        }
        if (sent == 0) {
            entry = landing_->door(*landing_->find(id));
        }
        kinds.erase(kinds.begin(), kinds.begin() + static_cast<std::ptrdiff_t>(load));
        sent += static_cast<int>(load);
    }
    return sent;
}

// All of them, in as many craft as it takes: nobody walks in beside a drop.
int RaidSystem::sendDrop(const Squad& squad, std::vector<std::string>& kinds, CellPos& entry) {
    if (airdrop_ == nullptr || landing_ == nullptr) {
        return 0;
    }
    const LandingRules& rules = landing_->rules();
    const int sent = airdrop_->send(squad.faction, squad.id, kinds, squad.target, rules.raidMinM, rules.raidMaxM, entry);
    kinds.erase(kinds.begin(), kinds.begin() + sent);
    return sent;
}

bool RaidSystem::dropping(uint32_t squad) const {
    return airdrop_ != nullptr && std::any_of(airdrop_->runs().begin(), airdrop_->runs().end(), [&](const AirdropRun& r) { return r.squad == squad; });
}

Entity RaidSystem::paratrooper(uint32_t squadId, const std::string& kindName, CellPos cell) {
    for (Squad& squad : state_.squads) {
        if (squad.id != squadId) {
            continue;
        }
        squad.aboard = std::max(0, squad.aboard - 1);
        const size_t before = squad.members.size();
        PawnKind kind;
        std::string ignored;
        if (squad.state != SquadState::Rout && !squad.standDown && !peace_ && readPawnKind(kindName, defs_.find("Factions", squad.faction), kind, ignored)) {
            enlistRaider(squad, kind, cell);
        }
        if (squad.members.size() == before) {
            squad.started = std::max(static_cast<int>(squad.members.size()), squad.started - 1);  // stays aboard and goes home
            return kNoEntity;
        }
        const Entity pawn = squad.members.back();
        std::sort(squad.members.begin(), squad.members.end());
        squad.nextThink = now();
        return pawn;
    }
    return kNoEntity;
}

Entity RaidSystem::joinSquad(uint32_t squadId, const std::string& kindName) {
    for (Squad& squad : state_.squads) {
        PawnKind kind;
        std::string ignored;
        if (squad.id != squadId || !readPawnKind(kindName, defs_.find("Factions", squad.faction), kind, ignored)) {
            continue;
        }
        const std::vector<CellPos> cells = cellsFrom(squad.entry, squad.members.size() + 1);  // the last is one nobody stands on
        const size_t before = squad.members.size();
        if (!cells.empty()) {
            enlistRaider(squad, kind, cells.back());
        }
        if (squad.members.size() == before) {
            return kNoEntity;
        }
        const Entity pawn = squad.members.back();
        std::sort(squad.members.begin(), squad.members.end());
        ++squad.started;
        return pawn;
    }
    return kNoEntity;
}

void RaidSystem::enlistRaider(Squad& squad, const PawnKind& kind, CellPos cell) {
    entt::registry& reg = things_.registry();
    uint64_t seed = 0;
    const Entity pawn = makeRaider(kind.race, cell, squad, kind.defName,
                                   squad.strategy == RaidStrategy::Kidnappers || squad.strategy == RaidStrategy::Abductors, &kind.troops, &seed);
    if (pawn == kNoEntity) {
        return;
    }
    if (!kind.weapons.empty()) {
        giveGear(pawn, cell, kind.weapons[rng_.below(static_cast<uint32_t>(kind.weapons.size()))], std::string());
    }
    for (const PawnKind::Wear& wear : kind.apparel) {
        if (rng_.unit() < wear.chance) {
            giveGear(pawn, cell, wear.thing, wear.stuff);
        }
    }
    if (coldDresser_) {
        coldDresser_(pawn);
    }
    giveDefaultShield(pawn, cell, squad.faction);
    giveShieldBelt(pawn, cell, squad.faction, kind.combatPower, seed);
    if (kind.troops.any()) {
        outfitTroop(things_, health_, defs_, kind.troops, seed, pawn);
    }
    markChief(reg, pawn, defs_.find("Factions", squad.faction), kind.defName);
    squad.nerve = kind.troops.nerve;
    const bool siege = squad.strategy == RaidStrategy::Siege;
    Fighter& f = fighters_.enlist(pawn, "raiding");
    f.advances = !siege;
    f.mode = siege ? FightMode::Seize : f.mode;  // it walks to its camp first
    f.squad = squad.id;
    f.hasGoal = true;
    f.goal = siege ? squad.siege.camp : squad.target;
    squad.members.push_back(pawn);
    if (squad.strategy == RaidStrategy::DropPods && events_ != nullptr) {
        Event landed;
        landed.type = EventType::DropPodLanded;
        landed.thing = pawn;
        landed.def = reg.get<Thing>(pawn).def;
        landed.cell = cell;
        landed.squad = squad.id;
        events_->push_back(std::move(landed));
    }
}

void RaidSystem::disembark(const Shuttle& lander) {
    for (Squad& squad : state_.squads) {
        if (squad.id != lander.squad) {
            continue;
        }
        const int load = static_cast<int>(lander.passengers.size());
        squad.aboard = std::max(0, squad.aboard - load);
        if (squad.state == SquadState::Rout || squad.standDown || peace_) {
            squad.started = std::max(static_cast<int>(squad.members.size()), squad.started - load);
            return;  // it is over already: they stay in their seats and go home
        }
        const std::vector<CellPos> cells = cellsFrom(landing_->inside(lander), lander.passengers.size());
        for (size_t i = 0; i < lander.passengers.size() && i < cells.size(); ++i) {
            PawnKind kind;
            std::string ignored;
            if (readPawnKind(lander.passengers[i].kind, defs_.find("Factions", squad.faction), kind, ignored)) {
                enlistRaider(squad, kind, cells[i]);
            }
        }
        std::sort(squad.members.begin(), squad.members.end());
        squad.nextThink = now();
        return;
    }
}

void RaidSystem::dropSquads(const std::vector<uint32_t>& ids) {
    std::erase_if(state_.squads, [&](const Squad& s) { return std::find(ids.begin(), ids.end(), s.id) != ids.end(); });
}

void RaidSystem::landerLost(const Shuttle& lander) {
    for (Squad& squad : state_.squads) {
        if (squad.id == lander.squad) {
            squad.aboard = std::max(0, squad.aboard - static_cast<int>(lander.passengers.size()));
        }
    }
}

bool RaidSystem::startRaid(const std::string& faction, float points, int edge, RaidStrategy strategy, float hour,
                           std::string& error) {
    const Def* factionDef = defs_.find("Factions", faction);
    if (factionDef == nullptr) {
        error = "no Factions def '" + faction + "'";
        return false;
    }
    if (peace_) {
        error = "nobody turns hostile (Developer options), so no raid";
        return false;
    }
    const ShuttleCraft* lander = landing_ != nullptr && landing_->available() ? landing_->factionCraft(faction, "raid") : nullptr;
    AirdropStyle drop;
    const bool dropper = airdrop_ != nullptr && airdrop_->style(faction, drop);
    if (edge < -1 ? !((edge == kRaidByLander && lander != nullptr) || (edge == kRaidByDrop && dropper)) : edge > 3) {
        error = edge == kRaidByDrop ? "the " + factionDef->label() + " have no craft to jump from" : edge == kRaidByLander ? "the " + factionDef->label() + " have no landers" : "the edge must be -1 (any) or 0 to 3";
        return false;
    }
    if (!(points >= 0.0f) || points > 1e6f) {
        error = "raid points must be 0 (from the colony) or more";
        return false;
    }
    if (!(hour < 24.0f) || (hour < 0.0f && hour != -1.0f)) {
        error = "the hour must be -1 (now) or 0 up to 24";
        return false;
    }
    if (hour >= 0.0f) {
        // Held until that hour of the day: the next one, today or tomorrow.
        const int64_t dayStart = now() - now() % kSecondsPerDay;
        int64_t at = dayStart + static_cast<int64_t>(hour * static_cast<float>(kSecondsPerHour));
        if (at <= now()) {
            at += kSecondsPerDay;
        }
        state_.pending.push_back(PendingRaid{faction, points, edge, strategy, at});
        return true;
    }
    // The kinds it can send, with their weights.
    std::vector<PawnKind> kinds;
    std::vector<float> weights;
    for (size_t i = 0; i < factionDef->count("pawnKinds"); ++i) {
        const std::string base = "pawnKinds." + std::to_string(i);
        PawnKind k;
        if (!readPawnKind(factionDef->text((base + ".kind").c_str()), factionDef, k, error)) {
            return false;
        }
        kinds.push_back(std::move(k));
        weights.push_back(static_cast<float>(factionDef->number((base + ".weight").c_str(), 1.0)));
    }
    if (kinds.empty()) {
        error = "faction '" + faction + "' has no pawn kinds to raid with";
        return false;
    }
    entt::registry& reg = things_.registry();

    // What it goes for: the player's colonist nearest the middle of the map, else the middle.
    const float mid = static_cast<float>(map_.width()) * 0.5f;
    CellPos target{map_.width() / 2, map_.height() / 2, 0};
    bool hasTarget = false;
    float bestD = 0.0f;
    // The player's allies (military aid, docs/design/assault.md) go for the player's enemy nearest the middle instead.
    const bool allied = fighters_.alliedWithPlayer(factionId(faction));
    if (allied && strategy != RaidStrategy::DropPods) {
        strategy = RaidStrategy::Assault;  // friends don't steal, dig through walls or carry the colony's people off
    }
    const auto consider = [&](const Position& pos) {
        const float d = raidDist(pos.x, pos.y, mid, static_cast<float>(map_.height()) * 0.5f);
        const CellPos c = cellOf(pos);
        if (!hasTarget || d < bestD || (d == bestD && (c.y < target.y || (c.y == target.y && c.x < target.x)))) {
            target = c;
            bestD = d;
            hasTarget = true;
        }
    };
    if (allied) {
        for (const auto [pawn, faction2, pos] : reg.view<const Faction, const Position>().each()) {
            if (!fighters_.alliedWithPlayer(faction2.id) && faction2.id != kWildFaction && !reg.all_of<Visitor>(pawn) && !reg.all_of<Prisoner>(pawn) &&
                !reg.all_of<Animal>(pawn) && !health_.incapacitated(pawn) && !clusterAsleep(reg, pawn)) {
                consider(pos);
            }
        }
    }
    for (const auto [pawn, colonist, pos] : reg.view<const Colonist, const Position>().each()) {
        if (allied || fighters_.factionOf(pawn) != kPlayerFaction || health_.incapacitated(pawn)) {
            continue;
        }
        consider(pos);
    }
    if (!hasTarget && !nearestFree(raidCentre(target.x), raidCentre(target.y), 0, target, 30, target)) {
        error = "nowhere for a raid to go";
        return false;
    }

    RaidMission mission;
    if (allied && strategy == RaidStrategy::Scouts) {
        strategy = RaidStrategy::Assault;
    }

    // Where it comes: a cell near the chosen edge that can reach the target (sappers settle for one that can't when
    // walls shut the colony off), or, for drop pods, round the target.
    CellPos entry;
    bool found = false;
    if (strategy == RaidStrategy::DropPods) {
        entry = target;
        found = true;
    } else {
        found = pickWayIn(faction, std::max(edge, -1), target, entry);
        if (const Def* from = defs_.find("Factions", faction); !found && from != nullptr && from->flag("homes.air")) {
            found = pickEntry(edge, target, false, entry);  // all of them fly (docs/design/sky-towns.md): no way on foot is no matter
        }
        if (!found && (strategy == RaidStrategy::Sappers || strategy == RaidStrategy::Siege || strategy == RaidStrategy::Saboteurs ||
                       strategy == RaidStrategy::Frenzy || strategy == RaidStrategy::Scouts)) {
            found = pickEntry(edge, target, false, entry);
        }
    }
    // By its own landers: always when asked for, else an assault from anywhere at the faction's chance.
    const bool byLander = lander != nullptr && strategy == RaidStrategy::Assault && (edge == kRaidByLander || wish_ == nullptr || !wish_->hasCell) &&
                          (edge == kRaidByLander || (edge == -1 && rng_.unit() < landing_->factionChance(faction, "raid", 0.5f)));
    // Or out of the sky by parachute, when it is strong enough to have the craft for it.
    const bool byDrop = dropper && !byLander && strategy == RaidStrategy::Assault &&
                        (edge == kRaidByDrop || (edge == -1 && drop.chance > 0.0f && (points > 0.0f ? points : threatPoints()) >= drop.minPoints && rng_.unit() < drop.chance));
    // A people that lives here sets out from its own nest.
    CellPos nest;
    const bool fromNest = strategy != RaidStrategy::DropPods && !byLander && !byDrop && homes_ && homes_(faction, target, nest);
    if (fromNest) {
        entry = nest;
        found = true;
    }
    if (!found && !byLander && !byDrop) {
        error = "no way in from that edge to the colony";
        return false;
    }
    if (strategy == RaidStrategy::Saboteurs) {
        if (!pickSabotage(entry, mission.thing, mission.cell)) {
            error = "there is nothing in the colony worth blowing up";
            return false;
        }
        mission.def = defs_.get(reg.get<Thing>(mission.thing).def).defName();
    }
    if (strategy == RaidStrategy::Thieves) {
        bool loose = false;
        for (const auto [item, thing, pos, stack] : reg.view<const Thing, const Position, const StackCount>().each()) {
            if (thing.category == ThingCategory::Item) {
                loose = true;
                break;
            }
        }
        if (!loose) {
            error = "there is nothing lying about for thieves to steal";
            return false;
        }
    }

    // Buy raiders with the points, as RimWorld does: a kind at random by weight among those the
    // points left still pay for, until none does. At least one.
    if (points <= 0.0f) {
        points = threatPoints();
    }
    // A siege picks its camp and lays it out before anyone comes (docs/design/sieges.md).
    Siege siege;
    if (strategy == RaidStrategy::Siege && !planSiege(siege, points, entry, target, error)) {
        return false;
    }
    std::vector<size_t> chosen;
    float left = points;
    for (const RaidBeast& beast : raidBeasts(defs_, faction)) {
        left -= beast.comesWith(points, strategy) && party_ == 0 ? beast.cost : 0.0f;  // what they bring along is paid for like anybody else (party-line.md)
    }
    for (int guard = 0; guard < 500 && party_ == 0; ++guard) {
        float total = 0.0f;
        for (size_t i = 0; i < kinds.size(); ++i) {
            total += kinds[i].combatPower <= left ? weights[i] : 0.0f;
        }
        if (total <= 0.0f) {
            break;
        }
        float pick = rng_.unit() * total;
        size_t which = kinds.size();
        for (size_t i = 0; i < kinds.size(); ++i) {
            if (kinds[i].combatPower > left || weights[i] <= 0.0f) {
                continue;
            }
            which = i;
            if (pick < weights[i]) {
                break;
            }
            pick -= weights[i];
        }
        chosen.push_back(which);
        left -= kinds[which].combatPower;
    }
    if (strategy == RaidStrategy::Scouts && chosen.size() > static_cast<size_t>(rules_.scoutCount)) {
        chosen.resize(static_cast<size_t>(rules_.scoutCount));
    }
    if (chosen.empty()) {
        size_t cheapest = 0;
        for (size_t i = 1; i < kinds.size(); ++i) {
            if (kinds[i].combatPower < kinds[cheapest].combatPower) {
                cheapest = i;
            }
        }
        chosen.assign(static_cast<size_t>(std::max(1, party_)), cheapest);
    }

    Squad squad;
    squad.id = state_.nextSquad;
    squad.faction = faction;
    squad.side = factionId(faction);
    squad.points = points;
    squad.strategy = strategy;
    squad.arrivedAt = now();
    const float hourSeconds = static_cast<float>(kSecondsPerHour);
    squad.giveUpAt = now() + static_cast<int64_t>((rules_.giveUpHoursMin + rng_.unit() * (rules_.giveUpHoursMax - rules_.giveUpHoursMin)) * hourSeconds);
    squad.entry = entry;
    squad.hasTarget = true;
    squad.target = target;
    squad.nextThink = now() + rules_.squadThinkEvery;
    squad.mission = std::move(mission);
    if (strategy == RaidStrategy::Siege) {
        // It doesn't give up while it sits in its camp: the give-up clock starts when it assaults.
        siege.endsAt = now() + static_cast<int64_t>(rules_.siegeDays * static_cast<float>(kSecondsPerDay));
        squad.giveUpAt = siege.endsAt + static_cast<int64_t>(rules_.giveUpHoursMax * hourSeconds);
        squad.siege = std::move(siege);
    }
    if (byLander || byDrop) {
        std::vector<std::string> aboard;
        for (const size_t which : chosen) {
            aboard.push_back(kinds[which].defName);
        }
        squad.aboard = byDrop ? sendDrop(squad, aboard, squad.entry) : sendLanders(squad, aboard, squad.entry);
        if (squad.aboard == 0 && edge < -1) {
            error = byDrop ? "nowhere open enough for them to jump" : "nowhere clear for their landers";
            return false;
        }
        chosen.erase(chosen.begin(), chosen.begin() + squad.aboard);
        if (!found) {
            chosen.clear();  // no way in on foot for the rest
        }
        if (squad.aboard == 0 && chosen.empty()) {
            error = "no way in to the colony";
            return false;
        }
    }

    // Cells for them: round the target for drop pods, else around the entry, a metre apart (every other cell).
    std::vector<CellPos> cells;
    if (strategy == RaidStrategy::DropPods) {
        const bool there = wish_ != nullptr && wish_->hasCell;  // right where the player pointed
        const float tx = raidCentre(there ? wish_->cell.x : target.x);
        const float ty = raidCentre(there ? wish_->cell.y : target.y);
        const float nearest = there ? 0.0f : rules_.dropMinDistance;
        for (size_t i = 0; i < chosen.size(); ++i) {
            for (int attempt = 0; attempt < 120; ++attempt) {
                const float dx = (rng_.unit() * 2.0f - 1.0f) * rules_.dropMaxDistance;
                const float dy = (rng_.unit() * 2.0f - 1.0f) * rules_.dropMaxDistance;
                const float d = std::sqrt(dx * dx + dy * dy);
                if (d < nearest || d > rules_.dropMaxDistance) {
                    continue;
                }
                const CellPos c{static_cast<int>(std::floor(tx + dx)), static_cast<int>(std::floor(ty + dy)), 0};
                if (map_.onGround(c) && map_.walkable(c) && map_.obstacleDm(c) == 0 && map_.buildingAt(c) == kNoEntity &&
                    map_.openToSky(tx + dx, ty + dy) && std::find(cells.begin(), cells.end(), c) == cells.end()) {
                    cells.push_back(c);
                    break;
                }
            }
        }
        if (!cells.empty()) {
            entry = cells.front();
        }
    } else {
        cells = cellsFrom(entry, chosen.size());
        for (size_t i = 0; fromNest && !cells.empty() && cells.size() < chosen.size(); ++i) {
            cells.push_back(cells[i]);  // a small nest: they stand close
        }
    }
    if (squad.aboard > 0 && cells.size() < chosen.size()) {
        chosen.resize(cells.size());  // the rest are on their way down: whoever has no room on foot stays home
    }
    if (cells.size() < chosen.size()) {
        error = strategy == RaidStrategy::DropPods ? "no room for the drop pods near the colony" : "no room at the edge for the raid";
        return false;
    }

    ++state_.nextSquad;
    if (strategy == RaidStrategy::DropPods) {
        squad.entry = entry;
    }
    for (size_t i = 0; i < chosen.size(); ++i) {
        enlistRaider(squad, kinds[chosen[i]], cells[i]);
    }
    std::sort(squad.members.begin(), squad.members.end());
    if (mounts_ && strategy == RaidStrategy::Assault) {
        mounts_(squad.members, faction, points, squad.id);  // some come on horses or wheels (riding.md)
    }
    squad.started = static_cast<int>(squad.members.size()) + squad.aboard;
    if (squad.started == 0) {
        error = "the raiders couldn't be made";
        return false;
    }
    if (!allied) {
        setMission(squad);
    }
    if (!squad.mission.hidden) {
        squadEvent(squad, EventType::RaidArrived, faction);
    }
    state_.squads.push_back(std::move(squad));
    return true;
}

Entity RaidSystem::makeRaider(const std::string& race, CellPos cell, const Squad& squad, const std::string& kind, bool kidnapper,
                              const TroopSpec* troops, uint64_t* seed, const std::string& people) {
    entt::registry& reg = things_.registry();
    const Entity pawn = things_.spawn(race, cell);
    if (pawn == kNoEntity || !reg.all_of<Mover, Posture>(pawn)) {
        things_.destroy(pawn);
        return kNoEntity;
    }
    // A whole person, made like a colonist; raiders who won't fight are made again.
    const uint64_t base = splitMix64((static_cast<uint64_t>(rng_.next()) << 32) ^ rng_.next());
    const Def* kindDef = defs_.find("PawnKinds", kind);
    const std::string lineage = people.empty() ? troopLineage(defs_, squad.faction, kindDef) : people;
    Colonist person;
    for (uint64_t tries = 0; tries < 20; ++tries) {
        std::string ignored;
        ColonistGenOptions options;
        options.category = "Raider";
        options.traitPoints = traitPoints_;
        options.women = womenOnlyLineage(defs_, lineage);
        if (!generateColonist(defs_, base + tries, false, person, ignored, options)) {
            break;
        }
        if (std::find(person.disabledWorkTags.begin(), person.disabledWorkTags.end(), "Violent") == person.disabledWorkTags.end()) {
            break;
        }
    }
    if (looks_) {
        looks_(pawn, base, person.female, lineage);
    }
    if (troops != nullptr && troops->any()) {
        trainTroop(defs_, *troops, base, person);
    }
    if (seed != nullptr) {
        *seed = base;
    }
    reg.emplace<Colonist>(pawn, std::move(person));
    reg.emplace<Faction>(pawn, Faction{squad.side});
    reg.emplace<Raider>(pawn, Raider{squad.id, kind, kNoEntity, kNoEntity, kidnapper});
    return pawn;
}

// A people that lives on this map is home again: on its feet at its nest.
bool RaidSystem::atHome(const Squad& squad, Entity pawn) const {
    CellPos home;
    const Position& p = things_.registry().get<Position>(pawn);
    return homes_ && !aloftNow(things_.registry(), pawn) && homes_(squad.faction, cellOf(p), home) && p.level == home.level &&
           raidDist(p.x, p.y, raidCentre(home.x), raidCentre(home.y)) <= kRaidHomeReach;
}

Entity RaidSystem::makeKeeper(const std::string& faction, const std::string& kind, CellPos cell) {
    PawnKind k;
    std::string ignored;
    if (!readPawnKind(kind, defs_.find("Factions", faction), k, ignored)) {
        return kNoEntity;
    }
    Squad none;
    none.faction = faction;
    none.side = factionId(faction);
    uint64_t seed = 0;
    const Entity pawn = makeRaider(k.race, cell, none, k.defName, false, &k.troops, &seed);
    if (pawn == kNoEntity) {
        return kNoEntity;
    }
    things_.registry().remove<Raider>(pawn);
    if (!k.weapons.empty()) {
        giveGear(pawn, cell, k.weapons[rng_.below(static_cast<uint32_t>(k.weapons.size()))], std::string());
    }
    for (const PawnKind::Wear& wear : k.apparel) {
        if (rng_.unit() < wear.chance) {
            giveGear(pawn, cell, wear.thing, wear.stuff);
        }
    }
    if (k.troops.any()) {
        outfitTroop(things_, health_, defs_, k.troops, seed, pawn);
    }
    return pawn;
}

Entity RaidSystem::makeTarget(const std::string& faction, const SkirmishFighter& look, CellPos cell) {
    Squad none;
    none.faction = faction;
    none.side = factionId(faction);
    const Entity pawn = makeRaider("Human", cell, none, "Skirmisher", false, nullptr, nullptr, look.lineage);
    if (pawn == kNoEntity) {
        return kNoEntity;
    }
    things_.registry().remove<Raider>(pawn);
    if (!look.weapon.empty()) {
        giveGear(pawn, cell, look.weapon, std::string());
    }
    for (const SkirmishWear& wear : look.apparel) {
        giveGear(pawn, cell, wear.thing, wear.stuff);
    }
    return pawn;
}

void RaidSystem::giveGear(Entity pawn, CellPos cell, const std::string& thing, const std::string& stuff) {
    entt::registry& reg = things_.registry();
    const Entity item = things_.spawn(thing, cell);
    if (item == kNoEntity) {
        return;
    }
    // Clothes its kind names no fabric for are of cloth: without one they would keep neither cold nor blows off.
    const Def& def = defs_.get(reg.get<Thing>(item).def);
    const bool plainClothes = stuff.empty() && def.flag("stuffRequired") && def.text("gear.kind") == "Clothing";
    const DefId made = stuff.empty() && !plainClothes ? DefId{} : defs_.idOf("Things", plainClothes ? "Cloth" : stuff);
    if (made.valid()) {
        // Made of its stuff, with the hit points that gives (docs/design/shields.md).
        reg.emplace_or_replace<MadeOf>(item, MadeOf{made});
        const int hp = combat_.apparelStats().maxHitPoints(reg.get<Thing>(item).def, made);
        reg.emplace_or_replace<HitPoints>(item, HitPoints{hp, hp});
    }
    if (!combat_.equip(pawn, item)) {
        things_.destroy(item);
    }
}

void RaidSystem::giveDefaultShield(Entity pawn, CellPos cell, const std::string& faction) {
    const entt::registry& reg = things_.registry();
    const Gear* gear = reg.try_get<Gear>(pawn);
    if (gear == nullptr || gear->weapon == kNoEntity || !reg.valid(gear->weapon) || !combat_.oneHandMelee(reg.get<Thing>(gear->weapon).def) ||
        combat_.apparelStats().shieldWorn(reg, pawn) != kNoEntity) {
        return;
    }
    const Def* factionDef = defs_.find("Factions", faction);
    if (factionDef != nullptr && !factionDef->flag("shields", true)) {
        return;  // nothing on the arm of one that flies
    }
    const bool neolithic = factionDef != nullptr && factionDef->text("techLevel") == "Neolithic";
    giveGear(pawn, cell, "Apparel_ShieldMedium", neolithic ? "WoodLog" : "Steel");
}

void RaidSystem::giveShieldBelt(Entity pawn, CellPos cell, const std::string& faction, float power, uint64_t seed) {
    const entt::registry& reg = things_.registry();
    const Def* rules = defs_.find("Rules", "RaidRules");
    const Gear* gear = reg.try_get<Gear>(pawn);
    if (rules == nullptr || !rules->has("belts") || gear == nullptr || gear->weapon == kNoEntity || !reg.valid(gear->weapon) ||
        combat_.isGun(reg.get<Thing>(gear->weapon).def) || power < static_cast<float>(rules->number("belts.minPower", 0.0))) {
        return;
    }
    const Def* factionDef = defs_.find("Factions", faction);
    const std::string tech = factionDef != nullptr ? factionDef->text("techLevel") : std::string();
    if (tech == "Neolithic" || tech == "Medieval") {
        return;
    }
    Rng rng(splitMix64(seed ^ 0x5B317ULL));
    // Somebody with both hands on the weapon has no shield on the arm: more of those have a belt.
    const bool shield = combat_.apparelStats().activeShield(reg, pawn) != kNoEntity;
    if (rng.unit() >= static_cast<float>(rules->number(shield ? "belts.chanceWithShield" : "belts.chance", 0.0))) {
        return;
    }
    float total = 0.0f;
    const size_t kinds = rules->count("belts.kinds");
    for (size_t i = 0; i < kinds; ++i) {
        total += static_cast<float>(rules->number(("belts.kinds." + std::to_string(i) + ".weight").c_str(), 1.0));
    }
    float roll = rng.unit() * total;
    for (size_t i = 0; i < kinds; ++i) {
        const std::string at = "belts.kinds." + std::to_string(i);
        roll -= static_cast<float>(rules->number((at + ".weight").c_str(), 1.0));
        if (roll < 0.0f || i + 1 == kinds) {
            giveGear(pawn, cell, rules->text((at + ".thing").c_str()), std::string());
            return;
        }
    }
}

uint32_t RaidSystem::startSkirmish(const std::string& faction, const std::vector<SkirmishFighter>& fighters, const std::vector<CellPos>& cells,
                                   CellPos target, std::string& error) {
    const Def* factionDef = defs_.find("Factions", faction);
    if (factionDef == nullptr) {
        error = "no Factions def '" + faction + "'";
        return 0;
    }
    if (fighters.empty() || cells.size() < fighters.size()) {
        error = "a skirmish needs fighters and a cell for each";
        return 0;
    }
    if (!map_.inBounds(target)) {
        error = "the skirmish's target is off the map";
        return 0;
    }
    Squad squad;
    squad.id = state_.nextSquad++;
    squad.faction = faction;
    squad.side = factionId(faction);
    squad.strategy = RaidStrategy::Assault;
    squad.arrivedAt = now();
    const float hourSeconds = static_cast<float>(kSecondsPerHour);
    squad.giveUpAt = now() + static_cast<int64_t>((rules_.giveUpHoursMin + rng_.unit() * (rules_.giveUpHoursMax - rules_.giveUpHoursMin)) * hourSeconds);
    squad.entry = cells.front();
    squad.hasTarget = true;
    squad.target = target;
    squad.nextThink = now() + rules_.squadThinkEvery;
    const std::string race = "Human";
    for (size_t i = 0; i < fighters.size(); ++i) {
        const CellPos cell = cells[i];
        const Entity pawn = makeRaider(race, cell, squad, "Skirmisher", false, nullptr, nullptr, fighters[i].lineage);
        if (pawn == kNoEntity) {
            continue;
        }
        if (!fighters[i].weapon.empty()) {
            giveGear(pawn, cell, fighters[i].weapon, std::string());
        }
        for (const SkirmishWear& wear : fighters[i].apparel) {
            giveGear(pawn, cell, wear.thing, wear.stuff);
        }
        if (!lineageFlies(defs_, fighters[i].lineage)) {
            giveDefaultShield(pawn, cell, faction);  // nothing on the arm of one that flies
        }
        Fighter& f = fighters_.enlist(pawn, "raiding");
        f.advances = true;
        f.squad = squad.id;
        f.hasGoal = true;
        f.goal = target;
        squad.members.push_back(pawn);
    }
    std::sort(squad.members.begin(), squad.members.end());
    squad.started = static_cast<int>(squad.members.size());
    if (squad.started == 0) {
        error = "the fighters couldn't be made";
        return 0;
    }
    const uint32_t id = squad.id;
    squadEvent(squad, EventType::RaidArrived, faction);
    state_.squads.push_back(std::move(squad));
    return id;
}

// The way in: with no edge chosen, a faction that remembers the place weighs up several and takes the one it fears least.
bool RaidSystem::pickWayIn(const std::string& faction, int edge, CellPos target, CellPos& entry) {
    const WarMemory* known = commander_ != nullptr ? commander_->memory(faction) : nullptr;
    if (edge >= 0 || known == nullptr || known->spots.empty()) {
        return pickEntry(edge, target, true, entry);
    }
    bool found = false;
    float best = 0.0f;
    for (int i = 0; i < commander_->rules().wayTries; ++i) {
        CellPos way;
        if (!pickEntry(-1, target, true, way)) {
            break;
        }
        const float cost = commander_->danger(faction, way, target) + rng_.unit() * commander_->rules().wayRoll;
        if (!found || cost < best) {
            found = true;
            best = cost;
            entry = way;
        }
    }
    return found;
}

// A cell near the chosen edge (-1: any) where a raid can walk in, that can reach `target` when `needReach`. A raid
// with no chosen edge tries the others in turn when the first has no way in (water, rock).
bool RaidSystem::pickEntry(int edge, CellPos target, bool needReach, CellPos& entry) {
    const int w = map_.width();
    const int h = map_.height();
    if (wish_ != nullptr && wish_->hasCell) {
        return nearestFree(raidCentre(wish_->cell.x), raidCentre(wish_->cell.y), 0, needReach ? target : CellPos{-1, -1, 0}, 20, entry);
    }
    if (wish_ != nullptr && wish_->edge >= 0 && edge < 0) {
        edge = wish_->edge;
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
        if (nearestFree(raidCentre(guess.x), raidCentre(guess.y), 0, CellPos{-1, -1, 0}, 6, c) && (!needReach || regions.canReach(c, target))) {
            entry = c;
            return true;
        }
    }
    return false;
}

bool RaidSystem::soundAlarm(bool on, std::string& error) {
    if (on) {
        if (state_.alarm && state_.manual) {
            error = "the alarm is on already";
            return false;
        }
        state_.manual = true;
        state_.suppressed = false;
        setAlarm(true, "sounded");
        state_.nextAlarmThink = now();
        return true;
    }
    if (!state_.alarm) {
        error = "the alarm is off already";
        return false;
    }
    state_.manual = false;
    // Enemies still about: don't sound it again by itself until they are gone.
    const entt::registry& reg = things_.registry();
    for (const auto [pawn, faction] : reg.view<const Faction>().each()) {
        if (!fighters_.alliedWithPlayer(faction.id) && !reg.all_of<Animal>(pawn) && !reg.all_of<Prisoner>(pawn) && !reg.all_of<Visitor>(pawn) && things_.spawned(pawn) &&
            !health_.incapacitated(pawn) && !clusterAsleep(reg, pawn)) {
            state_.suppressed = true;
            break;
        }
    }
    setAlarm(false, "stopped");
    return true;
}

bool RaidSystem::checkRole(Entity pawn, DefenseRole role, bool hasSpot, CellPos spot, std::string& error) const {
    const entt::registry& reg = things_.registry();
    if (!reg.valid(pawn) || !reg.all_of<Colonist, Mover>(pawn) || fighters_.factionOf(pawn) != kPlayerFaction) {
        error = "that isn't one of the colony's pawns";
        return false;
    }
    if (static_cast<int>(role) > static_cast<int>(DefenseRole::Firefighter)) {
        error = "no such defense role";
        return false;
    }
    // A Medic does Doctor work and a Firefighter Firefighter work: a colonist incapable of it can't take the role.
    if (role == DefenseRole::Medic || role == DefenseRole::Firefighter) {
        const char* work = role == DefenseRole::Medic ? "Doctor" : "Firefighter";
        const int index = jobs_.workTypeIndex(defs_.idOf("WorkTypes", work));
        const WorkSettings* settings = reg.try_get<WorkSettings>(pawn);
        if (index < 0 || settings == nullptr || static_cast<size_t>(index) >= settings->entries.size() ||
            settings->entries[static_cast<size_t>(index)].disabled) {
            error = std::string("it can't do ") + work + " work";
            return false;
        }
    }
    if (hasSpot && (role != DefenseRole::Defender || !map_.walkable(spot))) {
        error = role != DefenseRole::Defender ? "only a Defender has a defense spot" : "nobody can stand there";
        return false;
    }
    return true;
}

bool RaidSystem::setRole(Entity pawn, DefenseRole role, bool hasSpot, CellPos spot, std::string& error) {
    if (!checkRole(pawn, role, hasSpot, spot, error)) {
        return false;
    }
    entt::registry& reg = things_.registry();
    DefensePlan plan{role, hasSpot, hasSpot ? spot : CellPos{}};
    reg.emplace_or_replace<DefensePlan>(pawn, plan);
    // Called up already: it takes its new role at the next alarm check.
    if (const Fighter* f = reg.try_get<Fighter>(pawn); f != nullptr && f->defending) {
        fighters_.standDown(pawn);
        state_.nextAlarmThink = now();
    }
    return true;
}

bool RaidSystem::checkShelter(CellPos cell, std::string& error) const {
    if (!map_.walkable(cell) || !rooms_.indoors(cell)) {
        error = "a shelter has to be a room under a roof";
        return false;
    }
    return true;
}

bool RaidSystem::markShelter(CellPos cell, bool clear, std::string& error) {
    if (clear) {
        if (!state_.hasShelter) {
            error = "no shelter is marked";
            return false;
        }
        state_.hasShelter = false;
        return true;
    }
    if (!checkShelter(cell, error)) {
        return false;
    }
    state_.hasShelter = true;
    state_.shelter = cell;
    return true;
}

DefenseRole RaidSystem::roleOf(Entity pawn) const {
    const entt::registry& reg = things_.registry();
    const DefensePlan* plan = reg.valid(pawn) ? reg.try_get<DefensePlan>(pawn) : nullptr;
    return plan != nullptr ? plan->role : DefenseRole::Defender;
}

// ---- Each step --------------------------------------------------------------------------------

void RaidSystem::step() {
    if (now() % 5 == 0) {
        thinkAdaptation();
    }
    if (now() % kRaidBeastEvery == 0) {
        for (const Entity e : raidBeastStep(things_, map_, fighters_, health_, defs_, state_.squads, now(), [this](const std::string& name) { return factionId(name); })) {
            goHome(e);
        }
    }
    for (Squad& squad : state_.squads) {
        if (now() >= squad.nextThink) {
            squad.nextThink = now() + rules_.squadThinkEvery;
            thinkSquad(squad);
        }
        if (squad.state == SquadState::Rout) {
            leaveAtEdge(squad);
        }
    }
    stepStrategies();
    // A squad with nobody left standing on the map is over (its downed stay where they fell).
    state_.squads.erase(std::remove_if(state_.squads.begin(), state_.squads.end(),
                                       [&](const Squad& s) {
                                           if (s.aboard > 0) {
                                               return false;  // the rest are still on their way down
                                           }
                                           for (const Entity m : s.members) {
                                               if (things_.spawned(m) && !health_.incapacitated(m)) {
                                                   return false;
                                               }
                                           }
                                           return true;
                                       }),
                        state_.squads.end());
    // One of the developer menu's two sides who got up when its squad was over already: gone at the edge like the rest.
    std::vector<Entity> late;
    for (const auto [pawn, f, pos] : things_.registry().view<const DevApart, const Fighter, const Position>().each()) {
        if (f.mode == FightMode::Flee && things_.spawned(pawn) && !health_.incapacitated(pawn) && atMapEdge(cellOf(pos), map_.width(), map_.height()) &&
            std::none_of(state_.squads.begin(), state_.squads.end(), [&](const Squad& q) { return q.id == f.squad; })) {
            late.push_back(pawn);
        }
    }
    std::sort(late.begin(), late.end());
    for (const Entity pawn : late) {
        leaveMap(pawn);
    }
    if (now() >= state_.nextAlarmThink) {
        state_.nextAlarmThink = now() + rules_.alarmThinkEvery;
        thinkAlarm();
    }
}

// How much a pawn counts in a fight: its health, its gun and its armor (ours: RimWorld's squads
// don't weigh strength, they only count losses).
float RaidSystem::strength(Entity pawn) const {
    const entt::registry& reg = things_.registry();
    const Health* h = reg.try_get<Health>(pawn);
    if (h != nullptr && h->incapacitated()) {
        return 0.0f;
    }
    float s = h != nullptr ? std::clamp((1.0f - h->pain) * std::min(1.0f, h->movingFactor), 0.1f, 1.0f) : 1.0f;
    const Gear* gear = reg.try_get<Gear>(pawn);
    s *= gear != nullptr && gear->weapon != kNoEntity ? 1.0f : 0.3f;
    if (gear != nullptr) {
        float armor = 0.0f;
        for (const Entity worn : gear->apparel) {
            const DefId def = reg.get<Thing>(worn).def;
            armor += def.value < armor_.size() ? armor_[def.value] : 0.0f;
        }
        s *= 1.0f + 0.5f * armor;
    }
    return s;
}

void RaidSystem::thinkSquad(Squad& squad) {
    entt::registry& reg = things_.registry();
    squad.members.erase(std::remove_if(squad.members.begin(), squad.members.end(),
                                       [&](Entity m) {
                                           const Raider* r = reg.valid(m) ? reg.try_get<Raider>(m) : nullptr;
                                           return r == nullptr || r->squad != squad.id;
                                       }),
                        squad.members.end());
    if (squad.state == SquadState::Rout) {
        // Running: one whose way to its edge is shut looks for another, and with none left turns to fight (cornered).
        for (const Entity m : squad.members) {
            Fighter* f = reg.try_get<Fighter>(m);
            if (Raider& raider = reg.get<Raider>(m); raider.cornered && f != nullptr && f->known.empty() && things_.spawned(m) && !health_.incapacitated(m)) {
                // It turned to fight and has lost sight of everybody: it goes home after all. The colony won't end a friend, and the last
                // raider of a beaten raid stood on the lawn for good, with the alarm on (soak, 384 seed 12 day 24).
                bool open = true;
                exitCell(m, squad, &open);
                if (open) {
                    raider.cornered = false;
                    flee(m, squad);
                }
            }
            if (f == nullptr || f->mode != FightMode::Flee || !f->hasGoal || !things_.spawned(m) || health_.incapacitated(m)) {
                continue;
            }
            const CellPos here = cellOf(reg.get<Position>(m));
            if ((wings_ && wings_(m)) || map_.regions().canReach(here, f->goal)) {
                continue;
            }
            bool reachable = true;
            const CellPos exit = exitCell(m, squad, &reachable);
            if (reachable) {
                f->goal = exit;
                fighters_.replan(m);
            } else if (rules_.fightWhenCaught && reg.get<Raider>(m).loot == kNoEntity) {
                corner(m, "walled in");
            }
        }
        return;
    }
    if (squad.standDown) {
        return;
    }
    int able = 0;
    float fit = 0.0f;  // the able members' fitness to fight, 1 for each unhurt one
    float own = 0.0f;
    float cx = 0.0f;
    float cy = 0.0f;
    std::vector<Entity> enemies;
    for (const Entity m : squad.members) {
        if (!things_.spawned(m) || health_.incapacitated(m)) {
            continue;
        }
        ++able;
        own += strength(m);
        const Health* hurt = reg.try_get<Health>(m);
        fit += hurt != nullptr ? std::clamp((1.0f - hurt->pain) * std::min(1.0f, hurt->movingFactor), 0.0f, 1.0f) : 1.0f;
        const Position& p = reg.get<Position>(m);
        cx += p.x;
        cy += p.y;
        if (const Fighter* f = reg.try_get<Fighter>(m)) {
            for (const KnownEnemy& k : f->known) {
                enemies.push_back(k.pawn);
            }
        }
    }
    if (able == 0) {
        return;
    }
    cx /= static_cast<float>(able);
    cy /= static_cast<float>(able);
    std::sort(enemies.begin(), enemies.end());
    enemies.erase(std::unique(enemies.begin(), enemies.end()), enemies.end());
    float theirs = 0.0f;
    for (const Entity e : enemies) {
        if (things_.spawned(e)) {
            theirs += strength(e);
        }
    }

    const bool allied = fighters_.alliedWithPlayer(squad.side);
    // One of the developer menu's two sides (DevApart) goes for the other side and leaves once that is beaten.
    const bool apart = !squad.members.empty() && reg.all_of<DevApart>(squad.members.front());
    bool rivals = false;
    CellPos rival;
    float rivalD = 0.0f;
    if (apart) {
        for (const auto [pawn, pos] : reg.view<const DevApart, const Position>().each()) {
            const Fighter* f = reg.try_get<Fighter>(pawn);
            if (fighters_.factionOf(pawn) == squad.side || !things_.spawned(pawn) || health_.incapacitated(pawn) || (f != nullptr && f->mode == FightMode::Flee)) {
                continue;
            }
            const CellPos c = cellOf(pos);
            const float d = raidDist(pos.x, pos.y, cx, cy);
            if (!rivals || d < rivalD || (d == rivalD && (c.y < rival.y || (c.y == rival.y && c.x < rival.x)))) {
                rivals = true;
                rival = c;
                rivalD = d;
            }
        }
    }
    // RimWorld's rule: a raid that has lost enough of its pawns flees; one that has been at it too
    // long gives up. Otherwise morale follows the strength it sees against it.
    SquadState next = squad.state;
    // The wounded count as part lost (ours): a squad whose able members are so hurt that they add up to less than half of what
    // came runs too, or two sides that are all hurt and none down would trade shots until the give-up time.
    const int here = squad.started - squad.aboard;  // those in landers are neither lost nor here yet
    const float lost = std::max(static_cast<float>(here - able), static_cast<float>(here) - fit);
    if (peace_) {
        next = SquadState::Rout;  // nobody is hostile any more: they walk off the map
        squad.gaveUp = true;
    } else if (squad.strategy == RaidStrategy::Frenzy && !allied) {
        // Mad: it never holds, falls back or gives up, and what it loses means nothing to it. With nobody left to hunt it wanders off.
        bool prey = false;
        preyOf(squad, cx, cy, prey);
        next = prey || now() < squad.giveUpAt ? SquadState::Advance : SquadState::Rout;
        squad.gaveUp = next == SquadState::Rout;
    } else if (lost >= (squad.nerve >= 0.0f ? squad.nerve : rules_.fleeLostFraction) * static_cast<float>(here) && lost > 0.0f) {
        next = SquadState::Rout;
    } else if (now() >= squad.giveUpAt || (apart && !rivals)) {
        next = SquadState::Rout;
        squad.gaveUp = true;
    } else {
        // A margin in favour of the state it is in, so it doesn't flip back and forth at a threshold.
        const float up = 1.0f + rules_.hysteresis;
        const float down = 1.0f - rules_.hysteresis;
        const float advanceAt = rules_.advanceRatio * (squad.state == SquadState::Advance ? down : up);
        const float holdAt = rules_.holdRatio * (squad.state == SquadState::FallBack ? up : down);
        if (theirs <= 0.0f || own >= advanceAt * theirs) {
            next = SquadState::Advance;
        } else if (own >= holdAt * theirs) {
            next = SquadState::Hold;
        } else {
            next = SquadState::FallBack;
        }
    }

    // The target: the colony's pawn nearest the squad, moved only when it has gone a fair way. A squad of the player's
    // allies (military aid, docs/design/assault.md) goes for the nearest pawn fighting against the player instead.
    bool found = false;
    CellPos nearest;
    float bestD = 0.0f;
    for (const auto [pawn, pos, mover] : reg.view<const Position, const Mover>().each()) {
        const bool wanted = allied ? (reg.all_of<Faction>(pawn) && !fighters_.alliedWithPlayer(fighters_.factionOf(pawn)) &&
                                      reg.get<Faction>(pawn).id != kWildFaction &&
                                      !reg.all_of<Visitor>(pawn) && !reg.all_of<Prisoner>(pawn) && things_.spawned(pawn))
                                   : fighters_.factionOf(pawn) == kPlayerFaction;
        if (!wanted || reg.all_of<Animal>(pawn) || health_.incapacitated(pawn)) {
            continue;
        }
        const float d = raidDist(pos.x, pos.y, cx, cy);
        const CellPos c = cellOf(pos);
        if (!found || d < bestD || (d == bestD && (c.y < nearest.y || (c.y == nearest.y && c.x < nearest.x)))) {
            nearest = c;
            bestD = d;
            found = true;
        }
    }
    const bool retarget = found && (allied || !squad.hasTarget || raidDist(raidCentre(nearest.x), raidCentre(nearest.y), raidCentre(squad.target.x),
                                                                raidCentre(squad.target.y)) > rules_.retargetDistance);
    // Saboteurs go for their building and scouts for their lookouts; cultists pick their own (thinkCreep), a frenzied pack the
    // one with nobody near.
    const bool ownTarget = !allied && (squad.strategy == RaidStrategy::Saboteurs || squad.strategy == RaidStrategy::Scouts ||
                                       (squad.strategy == RaidStrategy::Abductors && squad.mission.stage == MissionStage::Go));
    if (squad.strategy == RaidStrategy::Frenzy && !allied) {
        bool prey = false;
        const CellPos weakest = preyOf(squad, cx, cy, prey);
        if (prey && raidDist(raidCentre(weakest.x), raidCentre(weakest.y), raidCentre(squad.target.x), raidCentre(squad.target.y)) > rules_.retargetDistance) {
            squad.target = weakest;
        }
    } else if (apart) {
        squad.target = rivals ? rival : squad.target;
    } else if (retarget && !ownTarget) {
        squad.hasTarget = true;
        squad.target = nearest;
    }

    const bool changed = next != squad.state;
    squad.state = next;
    if (next == SquadState::Rout && commander_ != nullptr) {
        commander_->releaseRaid(squad.id);  // everyone runs for the edge: no more orders
    }
    const bool commanded = commander_ != nullptr && commander_->commandsRaid(squad.id);
    if (next != SquadState::Rout) {
        switch (squad.strategy) {
            case RaidStrategy::Sappers: thinkBreach(squad); break;
            case RaidStrategy::Thieves: thinkLoot(squad); break;
            case RaidStrategy::Kidnappers: thinkKidnap(squad); break;
            case RaidStrategy::Siege: thinkSiege(squad, lost); break;
            case RaidStrategy::Assault:
            case RaidStrategy::DropPods: break;
            case RaidStrategy::Saboteurs:
            case RaidStrategy::Abductors:
            case RaidStrategy::Frenzy:
            case RaidStrategy::Scouts:
                if (!allied) {
                    thinkMission(squad);
                }
                break;
        }
        if (squad.mission.stage == MissionStage::Done && squad.state != SquadState::Rout) {
            // It has what it came for: gone at the next look, one step on.
            return;
        }
        if (squad.mission.hidden || (squad.strategy == RaidStrategy::Saboteurs && squad.mission.stage == MissionStage::Act)) {
            return;  // creeping, or running from its own charge: it has its orders
        }
    }
    for (const Entity m : squad.members) {
        Fighter* f = reg.try_get<Fighter>(m);
        if (f == nullptr || !things_.spawned(m)) {
            continue;
        }
        if (reg.get<Raider>(m).cornered) {
            continue;  // fights to the death: the squad's mood no longer moves it
        }
        if (next == SquadState::Rout) {
            bool reachable = true;
            f->mode = FightMode::Flee;
            f->hasGoal = true;
            f->goal = exitCell(m, squad, &reachable);
            f->retreat = false;
            fighters_.replan(m);
            if (!reachable && rules_.fightWhenCaught && reg.get<Raider>(m).loot == kNoEntity) {
                corner(m, "walled in");
            }
            continue;
        }
        const Raider& raider = reg.get<Raider>(m);
        if (raider.loot != kNoEntity) {
            // Loaded with loot: it runs for the edge whatever the odds.
            if (f->mode != FightMode::Flee) {
                flee(m, squad);
            }
            continue;
        }
        if (f->mode == FightMode::Seize && (squad.strategy == RaidStrategy::Saboteurs || squad.strategy == RaidStrategy::Frenzy)) {
            continue;  // at its goal, or on its way to it (RaidGoals.cpp)
        }
        if (squad.strategy == RaidStrategy::Siege && squad.siege.stage != SiegeStage::Assault) {
            continue;  // thinkSiege gave it its orders
        }
        if (commanded && f->moveOrdered) {
            continue;  // its commander gives the orders (docs/design/commander.md)
        }
        f->advances = next == SquadState::Advance;
        if (f->retreat != (next == SquadState::FallBack)) {
            f->retreat = next == SquadState::FallBack;
            f->nextPlan = std::min(f->nextPlan, now());
        }
        // Where it heads while it knows no enemy: the squad's target, the wall it digs through, or what it is after.
        CellPos goal = squad.target;
        bool hasGoal = squad.hasTarget;
        if (squad.hasBreach) {
            goal = squad.breachFrom;
            hasGoal = true;
        } else if (raider.goalThing != kNoEntity && things_.spawned(raider.goalThing)) {
            goal = cellOf(reg.get<Position>(raider.goalThing));
            hasGoal = true;
        }
        if (hasGoal && (!f->hasGoal || f->goal != goal)) {
            f->hasGoal = true;
            f->goal = goal;
        }
        if (squad.strategy == RaidStrategy::Thieves) {
            // A thief goes for its loot whatever is about, and fights like the rest when there is none.
            const bool seizing = raider.goalThing != kNoEntity && things_.spawned(raider.goalThing);
            if (seizing != (f->mode == FightMode::Seize)) {
                f->mode = seizing ? FightMode::Seize : FightMode::Fight;
                fighters_.replan(m);
            }
        }
    }
    if (changed) {
        squadEvent(squad, EventType::SquadChanged, squad.gaveUp && next == SquadState::Rout ? "gave up" : squadStateName(next));
    }
}

// The nearest edge cell it can reach, looked for along the edge nearest to it, then the others.
CellPos RaidSystem::exitCell(Entity pawn, const Squad& squad, bool* reachable) {
    const Position& p = things_.registry().get<Position>(pawn);
    const CellPos here = cellOf(p);
    if (CellPos home; homes_ && homes_(squad.faction, here, home)) {
        return home;
    }
    const int w = map_.width();
    const int h = map_.height();
    const bool flies = wings_ && wings_(pawn);
    struct Side {
        float d;
        int edge;
    };
    Side sides[4] = {{static_cast<float>(h - 1 - here.y), 0}, {static_cast<float>(w - 1 - here.x), 1},
                     {static_cast<float>(here.y), 2}, {static_cast<float>(here.x), 3}};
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
                if (map_.inBounds(c) && (flies || (map_.walkable(c) && regions.canReach(here, c)))) {
                    return c;
                }
            }
        }
    }
    if (reachable != nullptr) {
        *reachable = false;
    }
    return squad.entry;
}

// A routed raider with no way out, or caught by an enemy at its heels, turns and fights to the death (sneed,
// docs/design/real-time-combat.md). It counts for the alarm again (it is no longer fleeing) and swings and shoots.
void RaidSystem::corner(Entity pawn, const char* why) {
    entt::registry& reg = things_.registry();
    Raider* raider = reg.try_get<Raider>(pawn);
    Fighter* f = reg.try_get<Fighter>(pawn);
    if (raider == nullptr || f == nullptr || raider->cornered) {
        return;
    }
    raider->cornered = true;
    ++cornered_;
    f->mode = FightMode::Fight;
    f->advances = true;
    f->retreat = false;
    f->hasGoal = false;
    fighters_.replan(pawn);
    if (events_ != nullptr) {
        Event e;
        e.type = EventType::PawnAction;
        e.action = PawnAction::Cornered;
        e.thing = pawn;
        e.def = reg.get<Thing>(pawn).def;
        e.message = why;
        if (const Position* p = reg.try_get<Position>(pawn)) {
            e.cell = cellOf(*p);
        }
        events_->push_back(std::move(e));
    }
}

void RaidSystem::hurt(Entity victim, Entity attacker) {
    const entt::registry& reg = things_.registry();
    if (rules_.underFireResponds && reg.valid(victim) && reg.all_of<Colonist>(victim) && !reg.all_of<Fighter>(victim) &&
        reg.valid(attacker) && attacker != victim) {
        underFire_.emplace_back(victim, attacker);  // answered after combat (takeFire): not while combat walks its lists
    }
    if (const Raider* sneak = reg.valid(victim) ? reg.try_get<Raider>(victim) : nullptr; sneak != nullptr) {
        for (Squad& s : state_.squads) {
            if (s.id == sneak->squad && s.mission.hidden) {
                s.nextThink = std::min(s.nextThink, now());
                exposed_.push_back(s.id);
            }
        }
    }
    if (!rules_.fightWhenCaught) {
        return;
    }
    const Raider* raider = reg.valid(victim) ? reg.try_get<Raider>(victim) : nullptr;
    const Fighter* f = raider != nullptr ? reg.try_get<Fighter>(victim) : nullptr;
    if (f == nullptr || raider->cornered || f->mode != FightMode::Flee || raider->loot != kNoEntity || health_.incapacitated(victim) ||
        !reg.valid(attacker) || !reg.all_of<Position>(attacker) || !reg.all_of<Position>(victim)) {
        return;
    }
    const Position& a = reg.get<Position>(attacker);
    const Position& v = reg.get<Position>(victim);
    const float dx = a.x - v.x;
    const float dy = a.y - v.y;
    if (a.level == v.level && dx * dx + dy * dy <= rules_.caughtRange * rules_.caughtRange) {
        corner(victim, "caught");
    }
}

// Routed raiders who reach the edge of the map leave it, with what they carry.
void RaidSystem::leaveAtEdge(Squad& squad) {
    entt::registry& reg = things_.registry();
    const int w = map_.width();
    const int h = map_.height();
    std::vector<Entity> leaving;
    for (const Entity m : squad.members) {
        if (!things_.spawned(m) || health_.incapacitated(m) || (reg.all_of<Raider>(m) && reg.get<Raider>(m).cornered)) {
            continue;  // a cornered raider fights on wherever it stands
        }
        const CellPos c = cellOf(reg.get<Position>(m));
        if (atMapEdge(c, w, h) || atHome(squad, m)) {
            leaving.push_back(m);
        }
    }
    for (const Entity m : leaving) {
        squad.members.erase(std::find(squad.members.begin(), squad.members.end(), m));
        leaveMap(m);
    }
}

void RaidSystem::withdraw(uint32_t squad) {
    for (Squad& s : state_.squads) {
        if (s.id == squad && s.state != SquadState::Rout) {
            s.giveUpAt = std::min(s.giveUpAt, now());
            s.nextThink = now();
        } else if (s.id == squad) {
            for (const Entity m : s.members) {  // running already, but for those that went to lift somebody
                const Fighter* f = things_.registry().try_get<Fighter>(m);
                if (f != nullptr && f->mode == FightMode::Seize) {
                    flee(m, s);
                }
            }
        }
    }
}

void RaidSystem::standDown(uint32_t squad, bool on) {
    for (Squad& s : state_.squads) {
        if (s.id == squad && s.standDown != on) {
            s.standDown = on;
            s.nextThink = on ? s.nextThink : now();
        }
    }
}

void RaidSystem::carryOff(Entity pawn, Entity comrade) {
    entt::registry& reg = things_.registry();
    Raider& r = reg.get<Raider>(pawn);
    r.goalThing = kNoEntity;
    for (Squad& s : state_.squads) {
        if (s.id == r.squad) {
            reg.emplace<Kidnapped>(comrade, Kidnapped{pawn});
            r.loot = comrade;
            flee(pawn, s);
            return;
        }
    }
}

uint32_t RaidSystem::homeSquad(const std::string& faction, const std::vector<Entity>& pawns) {
    entt::registry& reg = things_.registry();
    Squad squad;
    squad.id = state_.nextSquad++;
    squad.faction = faction;
    squad.side = factionId(faction);
    squad.arrivedAt = now();
    squad.giveUpAt = now();
    squad.nextThink = now();
    squad.state = SquadState::Rout;
    squad.gaveUp = true;
    squad.members = pawns;
    std::sort(squad.members.begin(), squad.members.end());
    squad.started = static_cast<int>(pawns.size());
    if (!pawns.empty()) {
        squad.entry = cellOf(reg.get<Position>(squad.members.front()));
    }
    for (const Entity m : squad.members) {
        Raider& r = reg.get<Raider>(m);
        r.squad = squad.id;
        r.goalThing = kNoEntity;
        r.cornered = false;
        flee(m, squad);
    }
    state_.squads.push_back(std::move(squad));
    return state_.squads.back().id;
}

void RaidSystem::leaveMap(Entity pawn) {
    entt::registry& reg = things_.registry();
    if (const Raider* home = reg.try_get<Raider>(pawn); home != nullptr && commander_ != nullptr) {
        const bool scout = std::any_of(state_.squads.begin(), state_.squads.end(),
                                       [&](const Squad& s) { return s.id == home->squad && s.strategy == RaidStrategy::Scouts; });
        commander_->reported(home->squad, scout);  // what it saw is known at home now
    }
    if (leaves_) {
        leaves_(pawn);  // its horse or vehicle goes with it
    }
    // Whoever a monster has aboard is home with it, wherever that is.
    if (const Entity prey = thrown_ != nullptr ? thrown_->aboard(pawn) : Entity{kNoEntity}; prey != kNoEntity && reg.valid(prey) && reg.all_of<Kidnapped>(prey)) {
        const Def* people = nullptr;
        for (const DefId id : defs_.idsOfKind("Factions")) {
            people = factionId(defs_.get(id).defName()) == fighters_.factionOf(pawn) ? &defs_.get(id) : people;
        }
        if (events_ != nullptr) {
            Event e;
            e.type = EventType::PawnKidnapped;
            e.thing = pawn;
            e.target = prey;
            e.def = reg.get<Thing>(prey).def;
            e.cell = cellOf(reg.get<Position>(pawn));
            e.message = "left the map";
            events_->push_back(std::move(e));
        }
        reg.remove<Held>(prey);
        if (people == nullptr || !taker_ || !taker_(people->defName(), prey)) {
            removeForGood(prey);
        }
    }
    // What it carries goes with it: a stolen item vanishes, a kidnapped colonist is gone for good.
    if (Raider* raider = reg.try_get<Raider>(pawn); raider != nullptr && raider->loot != kNoEntity) {
        const Entity loot = raider->loot;
        raider->loot = kNoEntity;
        if (reg.valid(loot) && reg.all_of<Kidnapped>(loot)) {
            // One of its own that it brought home is no captive.
            const Def* people = nullptr;
            for (const Squad& s : state_.squads) {
                people = s.id == raider->squad ? defs_.find("Factions", s.faction) : people;
            }
            CellPos nest;
            const bool home = people != nullptr && homes_ && homes_(people->defName(), cellOf(reg.get<Position>(pawn)), nest);
            const bool own = reg.all_of<Raider>(loot) && fighters_.factionOf(loot) == fighters_.factionOf(pawn);
            if (events_ != nullptr) {
                Event e;
                e.type = own ? EventType::PawnLeftMap : EventType::PawnKidnapped;
                e.thing = own ? loot : pawn;
                e.target = own ? kNoEntity : loot;
                e.def = reg.get<Thing>(loot).def;
                e.cell = cellOf(reg.get<Position>(pawn));
                e.squad = raider->squad;
                e.message = home ? "taken home" : "left the map";
                events_->push_back(std::move(e));
            }
            const bool kept = !own && (home ? keeper_ && keeper_(people->defName(), nest, loot)
                                            : people != nullptr && taker_ && taker_(people->defName(), loot));
            if (!kept) {
                removeForGood(loot);
            }
        } else if (reg.valid(loot)) {
            reg.remove<Carrying>(pawn);
            things_.destroy(loot);
        }
    }
    if (events_ != nullptr) {
        Event e;
        e.type = EventType::PawnLeftMap;
        e.thing = pawn;
        e.def = reg.get<Thing>(pawn).def;
        e.cell = cellOf(reg.get<Position>(pawn));
        if (const Raider* r = reg.try_get<Raider>(pawn)) {
            e.squad = r->squad;
        }
        events_->push_back(std::move(e));
    }
    if (const Gear* gear = reg.try_get<Gear>(pawn)) {
        std::vector<Entity> carried = gear->apparel;
        carried.insert(carried.end(), gear->stowed.begin(), gear->stowed.end());
        carried.insert(carried.end(), gear->inventory.begin(), gear->inventory.end());
        if (gear->weapon != kNoEntity) {
            carried.push_back(gear->weapon);
        }
        for (const Entity item : carried) {
            things_.destroy(item);
        }
    }
    jobs_.forget(pawn);
    fighters_.forget(pawn);
    things_.destroy(pawn);
}

// ---- Strategies (F12, docs/design/raid-strategies.md) ----------------------------------------------

// The lowest-id able colonist of the player, else none.
static Entity raidFirstColonist(const entt::registry& reg, const FighterSystem& fighters, const HealthSystem& health) {
    Entity first = kNoEntity;
    for (const auto [pawn, colonist, pos] : reg.view<const Colonist, const Position>().each()) {
        if (fighters.factionOf(pawn) != kPlayerFaction || health.incapacitated(pawn)) {
            continue;
        }
        if (first == kNoEntity || pawn < first) {
            first = pawn;
        }
    }
    return first;
}

// True when no edge's middle can reach the colony: walls (or water) shut it off.
bool RaidSystem::colonyWalledOff() {
    const entt::registry& reg = things_.registry();
    const Entity colonist = raidFirstColonist(reg, fighters_, health_);
    if (colonist == kNoEntity) {
        return false;
    }
    const CellPos target = cellOf(reg.get<Position>(colonist));
    const int w = map_.width();
    const int h = map_.height();
    const int d = rules_.edgeDepth;
    const CellPos mids[4] = {{w / 2, h - 1 - d, 0}, {w - 1 - d, h / 2, 0}, {w / 2, d, 0}, {d, h / 2, 0}};
    Regions& regions = map_.regions();
    for (const CellPos& mid : mids) {
        CellPos c;
        if (nearestFree(raidCentre(mid.x), raidCentre(mid.y), 0, CellPos{-1, -1, 0}, 30, c) && regions.canReach(c, target)) {
            return false;
        }
    }
    return true;
}

// A faction without goals of its own.
static bool raidPlain(const Def* faction) {
    return faction == nullptr || faction->keys("goals").empty();
}

RaidStrategy RaidSystem::pickStrategy(float points, const std::string& faction) {
    if (!(points > 0.0f)) {
        points = threatPoints();
    }
    const entt::registry& reg = things_.registry();
    float weight[kRaidStrategyCount] = {rules_.weightAssault, rules_.weightSappers, rules_.weightDropPods, rules_.weightThieves,
                                        rules_.weightKidnappers, rules_.weightSiege, 0.0f, 0.0f, 0.0f, 0.0f};
    // Sieges: big enough raids of a faction that can build mortars (RimWorld: tribes can't siege), when the camp can be
    // built and manned here.
    const Def* factionDef = faction.empty() ? nullptr : defs_.find("Factions", faction);
    const std::string tech = factionDef != nullptr ? factionDef->text("techLevel", "Industrial") : std::string("Industrial");
    // What it comes for (docs/design/factions.md): a faction with `goals` has weights of its own.
    if (!raidPlain(factionDef)) {
        for (int i = 0; i < kRaidStrategyCount; ++i) {
            weight[i] = static_cast<float>(factionDef->number((std::string("goals.") + raidStrategyName(static_cast<RaidStrategy>(i))).c_str(), 0.0));
        }
    }
    if (points < rules_.siegeMinPoints || tech == "Neolithic" || tech == "Medieval" || tech == "Animal" ||
        (factionDef != nullptr && factionDef->has("humanlike") && !factionDef->flag("humanlike")) || construction_ == nullptr ||
        artillery_ == nullptr) {
        weight[static_cast<int>(RaidStrategy::Siege)] = 0.0f;
    }
    if (!(factionDef != nullptr && factionDef->flag("flies")) && colonyWalledOff()) {  // no wall stops those with wings
        weight[static_cast<int>(RaidStrategy::Assault)] = 0.0f;
        weight[static_cast<int>(RaidStrategy::Thieves)] = 0.0f;
        weight[static_cast<int>(RaidStrategy::Kidnappers)] = 0.0f;
        weight[static_cast<int>(RaidStrategy::Sappers)] = std::max(weight[static_cast<int>(RaidStrategy::Sappers)], raidPlain(factionDef) ? 0.0f : 1.0f) *
                                                          rules_.blockedBoost;
        weight[static_cast<int>(RaidStrategy::Abductors)] = 0.0f;
    }
    if (points < rules_.dropPodsMinPoints) {
        weight[static_cast<int>(RaidStrategy::DropPods)] = 0.0f;
    }
    // A handful of ragged raiders just comes at you; the bigger the raid, the cleverer.
    if (points < rules_.plansMinPoints) {
        weight[static_cast<int>(RaidStrategy::Thieves)] = 0.0f;
        weight[static_cast<int>(RaidStrategy::Kidnappers)] = 0.0f;
        weight[static_cast<int>(RaidStrategy::Sappers)] = weight[static_cast<int>(RaidStrategy::Assault)] > 0.0f ? 0.0f : weight[static_cast<int>(RaidStrategy::Sappers)];
    }
    const float clever = std::clamp(points / rules_.cleverAtPoints, 0.5f, 2.0f);
    for (const RaidStrategy s : {RaidStrategy::Sappers, RaidStrategy::DropPods, RaidStrategy::Siege}) {
        weight[static_cast<int>(s)] *= clever;
    }
    bool loose = false;
    for (const auto [item, thing, pos, stack] : reg.view<const Thing, const Position, const StackCount>().each()) {
        if (thing.category == ThingCategory::Item) {
            loose = true;
            break;
        }
    }
    if (!loose) {
        weight[static_cast<int>(RaidStrategy::Thieves)] = 0.0f;
    }
    if (raidFirstColonist(reg, fighters_, health_) == kNoEntity) {
        weight[static_cast<int>(RaidStrategy::Kidnappers)] = 0.0f;
        weight[static_cast<int>(RaidStrategy::Abductors)] = 0.0f;
    }
    if (weight[static_cast<int>(RaidStrategy::Saboteurs)] > 0.0f) {
        const bool any = [&] {
            for (const auto [e, thing, pos, hp] : reg.view<const Thing, const Position, const HitPoints>().each()) {
                if (thing.category != ThingCategory::Building || reg.all_of<Unowned>(e)) {
                    continue;
                }
                const std::string& name = defs_.get(thing.def).defName();
                for (const auto& [start, wanted] : rules_.sabotage) {
                    if (wanted > 0.0f && name.rfind(start, 0) == 0) {
                        return true;
                    }
                }
            }
            return false;
        }();
        if (!any) {
            weight[static_cast<int>(RaidStrategy::Assault)] += weight[static_cast<int>(RaidStrategy::Saboteurs)];
            weight[static_cast<int>(RaidStrategy::Saboteurs)] = 0.0f;
        }
    }
    weight[static_cast<int>(RaidStrategy::Scouts)] = 0.0f;
    if (commander_ != nullptr && !faction.empty()) {
        for (int i = 0; i < kRaidStrategyCount; ++i) {
            weight[i] *= commander_->strategyFactor(faction, static_cast<RaidStrategyId>(i));
        }
    }
    if (factionDef != nullptr) {
        // A people's own ways (Factions `raidWays`): times the usual weight.
        for (int i = 0; i < kRaidStrategyCount; ++i) {
            weight[i] *= std::max(0.0f, static_cast<float>(factionDef->number(
                                            (std::string("raidWays.") + raidStrategyName(static_cast<RaidStrategy>(i))).c_str(), 1.0)));
        }
    }
    float total = 0.0f;
    for (const float w : weight) {
        total += w;
    }
    if (!(total > 0.0f)) {
        return RaidStrategy::Assault;
    }
    float pick = rng_.unit() * total;
    for (int i = 0; i < kRaidStrategyCount; ++i) {
        if (weight[i] <= 0.0f) {
            continue;
        }
        if (pick < weight[i]) {
            return static_cast<RaidStrategy>(i);
        }
        pick -= weight[i];
    }
    return RaidStrategy::Assault;
}

bool RaidSystem::blockedFromColony(CellPos from, CellPos target) const {
    return !map_.regions().canReach(from, target);
}

// The wall to dig through: of the buildings that block the way and touch the ground the raiders can walk on, the one
// nearest the target, walls before anything else. `approach` is the cell beside it they dig from.
bool RaidSystem::findBreach(const Squad& squad, CellPos from, CellPos& wall, CellPos& approach) const {
    if (!map_.onGround(from) || !squad.hasTarget) {
        return false;
    }
    const entt::registry& reg = things_.registry();
    const int w = map_.width();
    const int h = map_.height();
    std::vector<uint8_t> seen(static_cast<size_t>(w) * static_cast<size_t>(h), 0);
    std::vector<CellPos> open{from};
    seen[static_cast<size_t>(map_.index(from))] = 1;
    bool have[2] = {false, false};
    float best[2] = {0.0f, 0.0f};
    CellPos wallAt[2];
    CellPos fromAt[2];
    for (size_t head = 0; head < open.size() && head < static_cast<size_t>(rules_.sapSearch); ++head) {
        const CellPos c = open[head];
        const CellPos around[4] = {{c.x + 1, c.y, 0}, {c.x - 1, c.y, 0}, {c.x, c.y + 1, 0}, {c.x, c.y - 1, 0}};
        for (const CellPos& n : around) {
            if (!map_.onGround(n)) {
                continue;
            }
            if (map_.walkable(n)) {
                uint8_t& mark = seen[static_cast<size_t>(map_.index(n))];
                if (mark == 0) {
                    mark = 1;
                    open.push_back(n);
                }
                continue;
            }
            const Entity building = map_.buildingAt(n);
            if (building == kNoEntity || !reg.all_of<HitPoints>(building) || map_.passage(n) != Passage::Blocked) {
                continue;
            }
            const int tier = defs_.get(reg.get<Thing>(building).def).flag("building.holdsRoof") ? 0 : 1;
            const float dx = static_cast<float>(n.x - squad.target.x);
            const float dy = static_cast<float>(n.y - squad.target.y);
            const float d = dx * dx + dy * dy;
            if (!have[tier] || d < best[tier]) {
                have[tier] = true;
                best[tier] = d;
                wallAt[tier] = n;
                fromAt[tier] = c;
            }
        }
    }
    const int tier = have[0] ? 0 : have[1] ? 1 : -1;
    if (tier < 0) {
        return false;
    }
    wall = wallAt[tier];
    approach = fromAt[tier];
    return true;
}

// Sappers: when walls shut the colony off from where the squad stands, pick the wall to dig through.
void RaidSystem::thinkBreach(Squad& squad) {
    entt::registry& reg = things_.registry();
    if (squad.hasBreach) {
        if (map_.buildingAt(squad.breach) != kNoEntity) {
            return;
        }
        squad.hasBreach = false;
    }
    if (!squad.hasTarget) {
        return;
    }
    Entity lead = kNoEntity;
    for (const Entity m : squad.members) {
        if (things_.spawned(m) && !health_.incapacitated(m) && reg.get<Raider>(m).loot == kNoEntity) {
            lead = m;
            break;
        }
    }
    if (lead == kNoEntity) {
        return;
    }
    const CellPos from = cellOf(reg.get<Position>(lead));
    if (!blockedFromColony(from, squad.target)) {
        return;
    }
    CellPos wall;
    CellPos approach;
    if (!findBreach(squad, from, wall, approach)) {
        return;
    }
    squad.hasBreach = true;
    squad.breach = wall;
    squad.breachFrom = approach;
    if (events_ != nullptr) {
        Event e;
        e.type = EventType::SappersBreaking;
        e.cell = wall;
        e.squad = squad.id;
        e.count = static_cast<int>(squad.members.size()) + squad.aboard;
        events_->push_back(std::move(e));
    }
}

// Thieves: each one without a haul goes for the most valuable loose item nobody else is going for that it can reach.
void RaidSystem::thinkLoot(Squad& squad) {
    entt::registry& reg = things_.registry();
    std::vector<Entity> claimed;
    int able = 0;
    int carrying = 0;
    for (const Entity m : squad.members) {
        const Raider& r = reg.get<Raider>(m);
        if (r.goalThing != kNoEntity && things_.spawned(r.goalThing)) {
            claimed.push_back(r.goalThing);
        }
        able += things_.spawned(m) && !health_.incapacitated(m) ? 1 : 0;
        carrying += r.loot != kNoEntity || r.goalThing != kNoEntity ? 1 : 0;
    }
    std::sort(claimed.begin(), claimed.end());
    if (squad.mission.want > 0.0f && squad.mission.got >= squad.mission.want) {
        missionDone(squad, " have what they came for, and are making off with it.");
        return;
    }
    // The rest fight while these carry (docs/design/factions.md).
    const int grabbers = able >= 4 ? std::max(1, able - static_cast<int>(std::lround(rules_.coverShare * static_cast<float>(able)))) : able;
    bool worth = carrying > 0;
    struct Candidate {
        float value;
        Entity item;
    };
    constexpr float kWorthTaking = 0.1f;  // of the best load on the map (ours)
    float best = 0.0f;
    std::vector<Candidate> candidates;
    bool listed = false;
    Regions& regions = map_.regions();
    for (const Entity m : squad.members) {
        Raider& r = reg.get<Raider>(m);
        if (r.loot != kNoEntity || !things_.spawned(m) || health_.incapacitated(m)) {
            continue;
        }
        if (r.goalThing != kNoEntity && things_.spawned(r.goalThing)) {
            continue;
        }
        r.goalThing = kNoEntity;
        if (carrying >= grabbers) {
            continue;
        }
        if (!listed) {
            listed = true;
            for (const auto [item, thing, pos, stack] : reg.view<const Thing, const Position, const StackCount>().each()) {
                if (thing.category != ThingCategory::Item) {
                    continue;
                }
                const float market = thing.def.value < marketValue_.size() ? marketValue_[thing.def.value] : 0.0f;
                // What one of them can carry off counts, not the whole heap.
                const double mass = std::max(0.001, defs_.get(thing.def).number("stats.mass", 1.0));
                const int load = std::clamp(static_cast<int>(static_cast<double>(rules_.stealMass) / mass), 1, std::max(1, stack.count));
                const float haul = (market > 0.0f ? market : 0.1f) * static_cast<float>(load);
                best = std::max(best, haul);
                if (!std::binary_search(claimed.begin(), claimed.end(), item)) {
                    candidates.push_back(Candidate{haul, item});
                }
            }
            // Nobody goes home with an old shirt while there is silver in the store.
            std::erase_if(candidates, [&](const Candidate& c) { return c.value < kWorthTaking * best; });
            std::sort(candidates.begin(), candidates.end(), [](const Candidate& a, const Candidate& b) {
                return a.value != b.value ? a.value > b.value : a.item < b.item;
            });
        }
        const CellPos here = cellOf(reg.get<Position>(m));
        for (size_t i = 0; i < candidates.size() && i < 12; ++i) {
            if (candidates[i].item == kNoEntity) {
                continue;
            }
            const CellPos there = cellOf(reg.get<Position>(candidates[i].item));
            if (regions.canReach(here, there)) {
                r.goalThing = candidates[i].item;
                candidates[i].item = kNoEntity;  // taken
                ++carrying;
                worth = true;
                break;
            }
        }
    }
    if (!worth && able > 0 && squad.mission.got > 0.0f) {
        missionDone(squad, " have taken all they could reach, and are leaving.");
    }
}

Entity captiveOf(const entt::registry& reg, Entity pawn) {
    const auto other = [&](Entity held) {
        const Faction* theirs = reg.valid(held) ? reg.try_get<Faction>(held) : nullptr;
        const Faction* own = reg.try_get<Faction>(pawn);
        return theirs == nullptr || own == nullptr || theirs->id != own->id;  // one of its own that it brings home is no captive
    };
    if (const Raider* raider = reg.try_get<Raider>(pawn);
        raider != nullptr && raider->loot != kNoEntity && reg.valid(raider->loot) && reg.all_of<Kidnapped>(raider->loot) && other(raider->loot)) {
        return raider->loot;
    }
    const Flight* wing = reg.try_get<Flight>(pawn);
    return wing != nullptr && wing->prey != kNoEntity && other(wing->prey) ? wing->prey : kNoEntity;
}

// Kidnappers: each one without a captive goes for the nearest downed colonist (never the protagonist) in range.
void RaidSystem::thinkKidnap(Squad& squad) {
    entt::registry& reg = things_.registry();
    std::vector<Entity> claimed;
    for (const Entity m : squad.members) {
        const Raider& r = reg.get<Raider>(m);
        if (r.goalThing != kNoEntity) {
            claimed.push_back(r.goalThing);
        }
    }
    Regions& regions = map_.regions();
    // Some peoples only carry off men (the feral harpies: Factions `takes`), and never a child.
    const Def* people = defs_.find("Factions", squad.faction);
    const std::string takes = people != nullptr ? people->text("takes") : std::string();
    for (const Entity m : squad.members) {
        Raider& r = reg.get<Raider>(m);
        if (r.loot != kNoEntity || !things_.spawned(m) || health_.incapacitated(m)) {
            continue;
        }
        if (r.goalThing != kNoEntity) {
            const Entity v = r.goalThing;
            const Health* vh = reg.valid(v) ? reg.try_get<Health>(v) : nullptr;
            if (vh != nullptr && vh->downed && !vh->dead && things_.spawned(v) && !reg.all_of<Kidnapped>(v)) {
                continue;
            }
            claimed.erase(std::remove(claimed.begin(), claimed.end(), v), claimed.end());
            r.goalThing = kNoEntity;
        }
        const Position& mp = reg.get<Position>(m);
        const CellPos here = cellOf(mp);
        Entity best = kNoEntity;
        float bestD = 0.0f;
        for (const auto [pawn, colonist, pos, health] : reg.view<const Colonist, const Position, const Health>().each()) {
            (void)colonist;
            if (!health.downed || health.dead || !mayTake(takes, pawn) || reg.any_of<HandCarried, Held, Thrown>(pawn) ||
                std::find(claimed.begin(), claimed.end(), pawn) != claimed.end()) {
                continue;
            }
            const float d = raidDist(pos.x, pos.y, mp.x, mp.y);
            if (d > rules_.kidnapRange || (best != kNoEntity && (d > bestD || (d == bestD && pawn > best)))) {
                continue;
            }
            if (!(wings_ && wings_(m)) && !regions.canReach(here, cellOf(pos))) {
                continue;
            }
            best = pawn;
            bestD = d;
        }
        if (best != kNoEntity) {
            r.goalThing = best;
            claimed.push_back(best);
        }
    }
}

bool RaidSystem::mayTake(const std::string& takes, Entity pawn) const {
    const entt::registry& reg = things_.registry();
    const Colonist* colonist = reg.valid(pawn) ? reg.try_get<Colonist>(pawn) : nullptr;
    return colonist != nullptr && !colonist->protagonist && fighters_.factionOf(pawn) == kPlayerFaction && !reg.any_of<Kidnapped, Animal>(pawn) &&
           !(takes == "men" && (colonist->female || colonist->age < 18));
}

void RaidSystem::abduct(Entity pawn, Entity captive, Squad& squad) {
    entt::registry& reg = things_.registry();
    reg.emplace<Kidnapped>(captive, Kidnapped{pawn});
    if (lifter_) {
        lifter_(pawn, captive);  // one with wings takes them up in its feet
    }
    Raider& r = reg.get<Raider>(pawn);
    r.loot = captive;
    r.goalThing = kNoEntity;
    if (events_ != nullptr) {
        Event e;
        e.type = EventType::PawnKidnapped;
        e.thing = pawn;
        e.target = captive;
        e.def = reg.get<Thing>(captive).def;
        e.cell = cellOf(reg.get<Position>(pawn));
        e.squad = squad.id;
        e.message = "lifted";
        events_->push_back(std::move(e));
    }
    flee(pawn, squad);
    squad.mission.got += 1.0f;
    if (squad.strategy == RaidStrategy::Abductors && squad.mission.got >= squad.mission.want) {
        missionDone(squad, " have taken who they came for, and are melting away.");
    }
}

// The same who would answer being shot at (takeFire): armed or fighting with their fists, not set to flee or to work on
// whatever happens, not on field duty, not under the player's own orders.
void RaidSystem::callRescue(Entity captor, Entity captive) {
    entt::registry& reg = things_.registry();
    if (fighters_.factionOf(captive) != kPlayerFaction) {
        return;
    }
    const Position from = reg.get<Position>(captor);
    std::vector<Entity> near;
    for (const auto [pawn, colonist, pos] : reg.view<const Colonist, const Position>().each()) {
        (void)colonist;
        if (pawn != captive && fighters_.factionOf(pawn) == kPlayerFaction && raidDist(pos.x, pos.y, from.x, from.y) <= rules_.rescueRange) {
            near.push_back(pawn);
        }
    }
    std::sort(near.begin(), near.end());
    for (const Entity pawn : near) {
        const DefensePlan* plan = reg.try_get<DefensePlan>(pawn);
        const FightResponse response = fighters_.responseOf(pawn);
        const Gear* gear = reg.try_get<Gear>(pawn);
        const bool armed = (gear != nullptr && gear->weapon != kNoEntity && reg.valid(gear->weapon)) || response == FightResponse::Fists;
        if (!armed || !things_.spawned(pawn) || health_.incapacitated(pawn) || FighterSystem::fleeResponse(response) ||
            response == FightResponse::Ignore || reg.any_of<PlayerControl, Prisoner, ForcedWork, Kidnapped, Held, Thrown>(pawn) ||
            (plan != nullptr && (plan->hasSpot || plan->role == DefenseRole::Medic || plan->role == DefenseRole::Firefighter ||
                                 plan->role == DefenseRole::Shelter))) {
            continue;
        }
        const bool fresh = !reg.all_of<Fighter>(pawn);
        Fighter& f = fresh ? fighters_.enlist(pawn, "after the kidnapper") : reg.get<Fighter>(pawn);
        if (!fresh && (!f.defending || f.mode != FightMode::Fight)) {
            continue;  // drafted, sheltering or carrying a friend
        }
        f.defending = true;
        f.moveOrdered = false;
        f.leash = 0.0f;
        const auto known = std::find_if(f.known.begin(), f.known.end(), [&](const KnownEnemy& k) { return k.pawn == captor; });
        if (known == f.known.end()) {
            f.known.push_back(KnownEnemy{captor, from.x, from.y, from.level, time_.seconds});
            fighters_.replan(pawn);
        } else {
            known->x = from.x;  // everybody can see where they are being taken
            known->y = from.y;
            known->level = from.level;
        }
    }
}

// A raider can't carry on (down, dead): the stolen item lies where it fell, the colonist is put down.
void RaidSystem::dropLoot(Entity pawn) {
    entt::registry& reg = things_.registry();
    Raider* r = reg.try_get<Raider>(pawn);
    if (r == nullptr || r->loot == kNoEntity) {
        return;
    }
    const Entity loot = r->loot;
    r->loot = kNoEntity;
    if (!reg.valid(loot)) {
        return;
    }
    if (reg.all_of<Kidnapped>(loot)) {
        reg.remove<Kidnapped>(loot);
        return;
    }
    if (const Carrying* carrying = reg.try_get<Carrying>(pawn); carrying != nullptr && carrying->thing == loot) {
        reg.remove<Carrying>(pawn);
    }
    if (!things_.spawnAt(loot, cellOf(reg.get<Position>(pawn)))) {
        things_.destroy(loot);
    }
}

// Runs for the nearest edge it can reach.
void RaidSystem::flee(Entity pawn, Squad& squad) {
    Fighter* f = things_.registry().try_get<Fighter>(pawn);
    if (f == nullptr) {
        return;
    }
    f->mode = FightMode::Flee;
    f->hasGoal = true;
    f->goal = exitCell(pawn, squad);
    f->retreat = false;
    fighters_.replan(pawn);
}

// Every second: night raids start when their hour comes, sappers dig, thieves and kidnappers lift what they came
// for, carry it, and leave the map with it.
void RaidSystem::stepStrategies() {
    entt::registry& reg = things_.registry();
    for (size_t i = 0; !peace_ && i < state_.pending.size();) {  // night raids wait while nobody turns hostile
        if (now() < state_.pending[i].at) {
            ++i;
            continue;
        }
        if (busy_ && busy_()) {
            // One thing at a time (sneed 2026-12-23). Those who wanted the dark don't come at dawn: the next night then.
            PendingRaid& late = state_.pending[i];
            if (late.strategy != RaidStrategy::Scouts && now() - late.at > 2 * kSecondsPerHour) {
                late.at += kSecondsPerDay;
            }
            ++i;
            continue;
        }
        const PendingRaid pending = state_.pending[i];
        state_.pending.erase(state_.pending.begin() + static_cast<std::ptrdiff_t>(i));
        std::string error;
        // One that sent scouts ahead decides how it comes now that they are back (or not).
        const bool scouted = pending.strategy == RaidStrategy::Scouts;
        const bool quiet = scouted || pending.strategy == RaidStrategy::Abductors;
        const RaidStrategy way = scouted ? pickStrategy(pending.points, pending.faction) : pending.strategy;
        bool came = startRaid(pending.faction, pending.points, pending.edge, way, -1.0f, error);
        if (!came && way != RaidStrategy::Assault && quiet) {
            came = startRaid(pending.faction, pending.points, pending.edge, RaidStrategy::Assault, -1.0f, error);
        }
        if (came && quiet && !state_.squads.back().mission.hidden) {
            const Squad& arrived = state_.squads.back();
            letter(static_cast<int>(LetterKind::ThreatBig), describe(arrived), arrived.entry, arrived.id);
        }
        if (!came && events_ != nullptr) {
            Event e;
            e.type = EventType::CommandFailed;
            e.message = "the " + std::string(raidStrategyName(way)) + " raid waiting for its hour couldn't start: " + error;
            events_->push_back(std::move(e));
        }
    }
    const int w = map_.width();
    const int h = map_.height();
    const std::vector<uint32_t> exposed = std::exchange(exposed_, {});
    for (Squad& squad : state_.squads) {
        if (std::find(exposed.begin(), exposed.end(), squad.id) != exposed.end()) {
            reveal(squad);  // somebody hit one of them
        }
        stepMission(squad);
        if (squad.strategy == RaidStrategy::Siege && squad.siege.stage != SiegeStage::Assault && squad.state != SquadState::Rout) {
            stepSiege(squad);
        }
        if (squad.hasBreach) {
            const Entity wall = map_.buildingAt(squad.breach);
            if (wall == kNoEntity) {
                squad.hasBreach = false;
                squad.nextThink = now();
            } else {
                int diggers = 0;
                const float cx = raidCentre(squad.breach.x);
                const float cy = raidCentre(squad.breach.y);
                for (const Entity m : squad.members) {
                    if (!things_.spawned(m) || health_.incapacitated(m)) {
                        continue;
                    }
                    const Position& p = reg.get<Position>(m);
                    if (p.level == squad.breach.level && raidDist(p.x, p.y, cx, cy) <= rules_.sapReach) {
                        ++diggers;
                    }
                }
                if (diggers > 0 && combat_.damageBuilding(wall, static_cast<int>(std::lround(static_cast<float>(diggers) * rules_.sapDamage)))) {
                    squad.hasBreach = false;
                    squad.nextThink = now();
                }
            }
        }
        const std::vector<Entity> members = squad.members;
        for (const Entity m : members) {
            Raider* r = reg.valid(m) ? reg.try_get<Raider>(m) : nullptr;
            if (r == nullptr || !things_.spawned(m)) {
                continue;
            }
            const bool down = health_.incapacitated(m);
            if (r->loot != kNoEntity) {
                if (down) {
                    dropLoot(m);
                    continue;
                }
                if (reg.valid(r->loot) && reg.all_of<Kidnapped>(r->loot) && !health_.incapacitated(r->loot) && !aloftNow(reg, m) &&
                    !atHome(squad, m)) {
                    // It came round and struggles free (RimWorld's kidnap ends once the captive isn't down). Carried on,
                    // it would walk its own way against the raider's and the two would stay on the map for good.
                    dropLoot(m);
                    if (Fighter* captor = reg.try_get<Fighter>(m); captor != nullptr && squad.state != SquadState::Rout) {
                        captor->mode = FightMode::Fight;  // nothing to run off with any more: it fights on with the rest
                        captor->hasGoal = false;
                        fighters_.replan(m);
                    }
                    squad.nextThink = now();
                    continue;
                }
                const Position& p = reg.get<Position>(m);
                if (things_.spawned(r->loot) && reg.all_of<Kidnapped>(r->loot) && !reg.all_of<Held>(r->loot)) {
                    Position& v = reg.get<Position>(r->loot);
                    v.x = p.x;
                    v.y = p.y;
                    v.level = p.level;
                }
                const CellPos c = cellOf(p);
                if (atMapEdge(c, w, h) || atHome(squad, m)) {
                    if (!reg.valid(r->loot) || !reg.all_of<Raider>(r->loot)) {
                        // It got away with what it came for: that is no loss, and the rest don't lose heart over it.
                        squad.started = std::max(1, squad.started - 1);
                    }
                    squad.members.erase(std::find(squad.members.begin(), squad.members.end(), m));
                    leaveMap(m);
                } else if (reg.valid(r->loot) && reg.all_of<Kidnapped>(r->loot)) {
                    callRescue(m, r->loot);
                }
                continue;
            }
            if (snatched_ && !down) {
                // Snatched up in the fight: whom its people came for it doesn't drop again.
                const Def* people = defs_.find("Factions", squad.faction);
                const std::string takes = people != nullptr ? people->text("takes") : std::string();
                if (const Entity prey = snatched_(m); prey != kNoEntity && !takes.empty() && mayTake(takes, prey)) {
                    abduct(m, prey, squad);
                    callRescue(m, prey);
                    continue;
                }
            }
            if (r->goalThing == kNoEntity || down) {
                continue;
            }
            const Entity goal = r->goalThing;
            const Position& p = reg.get<Position>(m);
            if (!things_.spawned(goal)) {
                r->goalThing = kNoEntity;
                squad.nextThink = now();
                continue;
            }
            const Position& gp = reg.get<Position>(goal);
            const float away = gp.level != p.level ? 1e9f : raidDist(gp.x, gp.y, p.x, p.y);
            const bool aloft = aloftNow(reg, m);
            const bool takes = squad.strategy == RaidStrategy::Kidnappers || squad.strategy == RaidStrategy::Abductors;
            if (takes) {
                // Close to the downed colonist, or with no enemy near it, it stops fighting and goes to lift it; an
                // enemy within seizeRange of a kidnapper still far from its captive makes it fight again.
                Fighter* kf = reg.try_get<Fighter>(m);
                if (kf != nullptr) {
                    bool threatened = false;
                    if (kf->target != kNoEntity && things_.spawned(kf->target)) {
                        const Position& tp = reg.get<Position>(kf->target);
                        threatened = tp.level == p.level && raidDist(tp.x, tp.y, p.x, p.y) <= rules_.seizeRange;
                    }
                    if (kf->mode == FightMode::Fight && (away <= rules_.seizeRange || !threatened || aloft)) {
                        kf->mode = FightMode::Seize;
                        kf->hasGoal = true;
                        kf->goal = cellOf(gp);
                        fighters_.replan(m);
                    } else if (!aloft && kf->mode == FightMode::Seize && away > rules_.seizeRange + 3.0f && threatened) {
                        kf->mode = FightMode::Fight;
                        fighters_.replan(m);
                    }
                }
            }
            if (aloft || away > rules_.grabReach) {
                continue;  // one on its wings has to come down to them first (flight.md)
            }
            if (squad.strategy == RaidStrategy::Thieves) {
                const DefId def = reg.get<Thing>(goal).def;
                const int stack = reg.get<StackCount>(goal).count;
                const double mass = std::max(0.001, defs_.get(def).number("stats.mass", 1.0));
                const int count = std::clamp(static_cast<int>(static_cast<double>(rules_.stealMass) / mass), 1, stack);
                Entity carried = goal;
                if (count < stack) {
                    carried = things_.splitOff(goal, count);
                } else {
                    things_.despawn(goal);
                }
                r->goalThing = kNoEntity;
                if (carried == kNoEntity) {
                    squad.nextThink = now();
                    continue;
                }
                reg.emplace_or_replace<Carrying>(m, Carrying{carried});
                r->loot = carried;
                squad.mission.got += (def.value < marketValue_.size() ? marketValue_[def.value] : 0.0f) * static_cast<float>(count);
                if (events_ != nullptr) {
                    Event e;
                    e.type = EventType::ItemStolen;
                    e.thing = m;
                    e.target = carried;
                    e.def = def;
                    e.cell = cellOf(p);
                    e.squad = squad.id;
                    e.count = count;
                    events_->push_back(std::move(e));
                }
                flee(m, squad);
            } else if (takes) {
                const Health* vh = reg.try_get<Health>(goal);
                if (vh == nullptr || !vh->downed || vh->dead || reg.all_of<Kidnapped>(goal) || reg.all_of<HandCarried>(goal)) {
                    r->goalThing = kNoEntity;
                    squad.nextThink = now();
                    continue;
                }
                abduct(m, goal, squad);
            }
        }
    }
}

// A colonist carried off the map: its gear, bed and jobs go with it.
void RaidSystem::removeForGood(Entity pawn) {
    entt::registry& reg = things_.registry();
    std::vector<Entity> belongings;
    if (const Carrying* carrying = reg.try_get<Carrying>(pawn)) {
        belongings.push_back(carrying->thing);
        reg.remove<Carrying>(pawn);
    }
    if (const Gear* gear = reg.try_get<Gear>(pawn)) {
        belongings.insert(belongings.end(), gear->apparel.begin(), gear->apparel.end());
        belongings.insert(belongings.end(), gear->stowed.begin(), gear->stowed.end());
        belongings.insert(belongings.end(), gear->inventory.begin(), gear->inventory.end());
        if (gear->weapon != kNoEntity) {
            belongings.push_back(gear->weapon);
        }
        reg.remove<Gear>(pawn);
    }
    for (const Entity item : belongings) {
        if (reg.valid(item)) {
            reg.remove<EquippedBy>(item);
            things_.destroy(item);
        }
    }
    for (const auto [bed, owners] : reg.view<Bed>().each()) {
        owners.owners.erase(std::remove(owners.owners.begin(), owners.owners.end(), pawn), owners.owners.end());
    }
    reg.remove<Kidnapped>(pawn);
    jobs_.forget(pawn);
    fighters_.forget(pawn);
    forget(pawn);
    things_.destroy(pawn);
}

void RaidSystem::squadEvent(const Squad& squad, EventType type, std::string message) {
    if (events_ == nullptr || (type == EventType::RaidArrived && fighters_.alliedWithPlayer(squad.side))) {
        return;  // friends coming to help are no raid: AllySystem tells of them
    }
    Event e;
    e.type = type;
    e.squad = squad.id;
    e.cell = squad.entry;
    e.count = static_cast<int>(squad.members.size()) + squad.aboard;
    e.amount = squad.points;
    e.message = std::move(message);
    events_->push_back(std::move(e));
}

void RaidSystem::forget(Entity thing) {
    entt::registry& reg = things_.registry();
    // A raider that goes while carrying a colonist puts it down.
    if (reg.valid(thing)) {
        if (const Raider* gone = reg.try_get<Raider>(thing); gone != nullptr && gone->loot != kNoEntity && reg.valid(gone->loot)) {
            reg.remove<Kidnapped>(gone->loot);
        }
    }
    for (Squad& squad : state_.squads) {
        squad.members.erase(std::remove(squad.members.begin(), squad.members.end(), thing), squad.members.end());
        squad.mission.thing = squad.mission.thing == thing ? kNoEntity : squad.mission.thing;
        for (SiegeBuild& b : squad.siege.builds) {
            b.built = b.built == thing ? kNoEntity : b.built;
        }
        for (const Entity m : squad.members) {
            Raider* r = reg.valid(m) ? reg.try_get<Raider>(m) : nullptr;
            if (r != nullptr) {
                r->goalThing = r->goalThing == thing ? kNoEntity : r->goalThing;
                r->loot = r->loot == thing ? kNoEntity : r->loot;
            }
        }
    }
}

// ---- The alarm --------------------------------------------------------------------------------

bool RaidSystem::canSee(Entity watcher, Entity pawn) const {
    const entt::registry& reg = things_.registry();
    const Position& a = reg.get<Position>(watcher);
    const Position& b = reg.get<Position>(pawn);
    if (a.level != b.level || raidDist(a.x, a.y, b.x, b.y) > rules_.sightRange) {
        return false;
    }
    const Posture* posture = reg.try_get<Posture>(pawn);
    const Stance stance = posture != nullptr ? posture->stance : Stance::Standing;
    return map_.cover().lineOfSight(Viewpoint{a.x, a.y, a.level, Stance::Standing, rideLift(reg, watcher), fighters_.sideOf(watcher)}, Viewpoint{b.x, b.y, b.level, stance, rideLift(reg, pawn)});
}

bool RaidSystem::colonyMiddle(float& x, float& y) const {
    // The middle of the colony's buildings, else of its colonists. Not the map's own buildings: the ruins' ancient walls and
    // the steam geysers (`mapFeature` in their defs) and brood mounds are nobody's home; in the year run a ruin across the
    // map put "home" 60 m from the barracks, so the defenders held their line out in the open. In id order, so the sum is the
    // same after a load.
    const entt::registry& reg = things_.registry();
    std::vector<Entity> buildings;
    std::vector<Entity> colonists;
    for (const auto [e, thing, pos] : reg.view<const Thing, const Position>().each()) {
        if (thing.category == ThingCategory::Building && reg.all_of<Footprint>(e)) {
            const Def& def = defs_.get(thing.def);
            if (!def.flag("mapFeature") && !def.has("hive") && !reg.all_of<Unowned>(e)) {
                buildings.push_back(e);
            }
        } else if (reg.all_of<Colonist>(e) && fighters_.factionOf(e) == kPlayerFaction) {
            colonists.push_back(e);
        }
    }
    std::vector<Entity>& from = buildings.empty() ? colonists : buildings;
    std::sort(from.begin(), from.end());
    float sx = 0.0f;
    float sy = 0.0f;
    const int n = static_cast<int>(from.size());
    for (const Entity e : from) {
        sx += reg.get<Position>(e).x;
        sy += reg.get<Position>(e).y;
    }
    x = n > 0 ? sx / static_cast<float>(n) : 0.0f;
    y = n > 0 ? sy / static_cast<float>(n) : 0.0f;
    return n > 0;
}

void RaidSystem::setAlarm(bool on, const char* why) {
    entt::registry& reg = things_.registry();
    if (on == state_.alarm) {
        return;
    }
    state_.alarm = on;
    if (on) {
        state_.hasHome = colonyMiddle(state_.homeX, state_.homeY);
    } else {
        std::vector<Entity> called;
        for (const auto [pawn, f] : reg.view<const Fighter>().each()) {
            if (f.defending) {
                called.push_back(pawn);
            }
        }
        std::sort(called.begin(), called.end());
        for (const Entity pawn : called) {
            fighters_.standDown(pawn);
        }
        state_.hasThreat = false;
    }
    if (events_ != nullptr) {
        Event e;
        e.type = EventType::AlarmChanged;
        e.message = std::string(on ? "on: " : "off: ") + why;
        events_->push_back(std::move(e));
    }
}

void RaidSystem::thinkAlarm() {
    entt::registry& reg = things_.registry();
    // Enemies on the map that still fight; routed ones running off don't count.
    std::vector<Entity> hostiles;
    for (const auto [pawn, faction, pos] : reg.view<const Faction, const Position>().each()) {
        // Wild animals aren't enemies (Animals.h) until they hunt, fight back or go manhunter (N5); nor are the colony's own
        // animals, until one goes mad.
        const Animal* wild = reg.try_get<Animal>(pawn);
        if ((fighters_.alliedWithPlayer(faction.id) && wild == nullptr) || (wild != nullptr && wild->temper == AnimalTemper::Calm) || health_.incapacitated(pawn) ||
            reg.all_of<Prisoner>(pawn) || reg.all_of<Visitor>(pawn) || clusterAsleep(reg, pawn)) {
            continue;
        }
        const Fighter* f = reg.try_get<Fighter>(pawn);
        if (f != nullptr && (f->mode == FightMode::Flee || (f->alert != Alert::Alerted && reg.all_of<SitePost>(pawn)))) {
            continue;  // running, or a guard of some old place at its post, no danger to the colony until it is roused
        }
        hostiles.push_back(pawn);
    }
    // A colonist on a Berserk break attacks anyone: an enemy until it is downed or the break ends.
    for (const auto [pawn, breaker, pos] : reg.view<const MentalBreaker, const Position>().each()) {
        if (isBerserk(&breaker) && !health_.incapacitated(pawn) && fighters_.factionOf(pawn) == kPlayerFaction) {
            hostiles.push_back(pawn);
        }
    }
    if (peace_) {
        hostiles.clear();  // nobody is hostile: all clear
    }
    std::sort(hostiles.begin(), hostiles.end());
    if (hostiles.empty()) {
        state_.suppressed = false;
        if (state_.alarm && !state_.manual) {
            setAlarm(false, "all clear");
        }
        if (!state_.alarm) {
            return;
        }
    }
    // The colony's pawns, and which enemies one of them sees (or a fighter of theirs knows of).
    std::vector<Entity> ours;
    for (const auto [pawn, pos, mover] : reg.view<const Position, const Mover>().each()) {
        const Animal* animal = reg.try_get<Animal>(pawn);
        if (fighters_.factionOf(pawn) == kPlayerFaction && !health_.incapacitated(pawn) && (animal == nullptr || animal->temper == AnimalTemper::Calm) &&
            !isBerserk(reg.try_get<MentalBreaker>(pawn))) {
            ours.push_back(pawn);
        }
    }
    std::sort(ours.begin(), ours.end());
    std::vector<Entity> spotted;
    const float sneakSight = night() ? rules_.hiddenSight : rules_.hiddenSightDay;
    for (const Entity enemy : hostiles) {
        bool seen = false;
        // One of a squad that creeps in: only somebody close by notices it, and then the word is out.
        const Raider* sneak = reg.try_get<Raider>(enemy);
        Squad* creeping = nullptr;
        for (Squad& s : state_.squads) {
            creeping = sneak != nullptr && s.id == sneak->squad && s.mission.hidden ? &s : creeping;
        }
        if (creeping != nullptr) {
            const Position& at = reg.get<Position>(enemy);
            for (size_t i = 0; i < ours.size() && !seen; ++i) {
                const Position& eye = reg.get<Position>(ours[i]);
                const Worker* asleep = reg.try_get<Worker>(ours[i]);
                const bool sleeping = asleep != nullptr && (asleep->job.type == JobType::LayDown || asleep->job.type == JobType::BedRest);
                seen = !sleeping && raidDist(eye.x, eye.y, at.x, at.y) <= sneakSight && canSee(ours[i], enemy);
            }
            if (seen) {
                spotted.push_back(enemy);
                reveal(*creeping);
            }
            continue;
        }
        for (const Entity pawn : ours) {
            const Fighter* f = reg.try_get<Fighter>(pawn);
            if (f != nullptr && std::any_of(f->known.begin(), f->known.end(), [&](const KnownEnemy& k) { return k.pawn == enemy; })) {
                seen = true;
                break;
            }
        }
        for (size_t i = 0; i < ours.size() && !seen; ++i) {
            seen = canSee(ours[i], enemy);
        }
        if (seen) {
            spotted.push_back(enemy);
        }
    }
    if (!spotted.empty()) {
        float x = 0.0f;
        float y = 0.0f;
        for (const Entity e : spotted) {
            x += reg.get<Position>(e).x;
            y += reg.get<Position>(e).y;
        }
        state_.hasThreat = true;
        state_.threatX = x / static_cast<float>(spotted.size());
        state_.threatY = y / static_cast<float>(spotted.size());
        state_.threatSeenAt = now();
        if (!state_.alarm && !state_.suppressed) {
            setAlarm(true, "enemies spotted");
        }
    } else if (state_.alarm && !state_.manual &&
               static_cast<double>(now() - state_.threatSeenAt) >= static_cast<double>(rules_.alarmUnseenHours) * static_cast<double>(kSecondsPerHour)) {
        // Nobody has seen an enemy for hours: back to work, food and bed, and the alarm sounds again when one shows up. In
        // the soak runs three mad monkeys that never came near kept a colony at its posts for a day, until it dropped.
        setAlarm(false, "no enemy seen for a while");
    }
    if (!state_.alarm) {
        return;
    }
    // Guards of some old place who were roused stay about it: only the colonists near them are called up, not the colony. One
    // colonist down inside a temple 180 m off, in the guards' sight, had 98 of 123 people stand on the line at home for a day
    // while the sick lay untended (soak, 384 seed 7 day 1). Guards who follow somebody home are near the people there. The
    // same goes for angry animals: one colonist at a brood 180 m off kept a colony of eight at its posts, and its two
    // prisoners starved (384 seed 5 day 9).
    // Seen or not: with a raid on the map and only a mad animal in sight this second, the colony was called up and let go
    // again with every glimpse, 170 times in an hour (soak, 512 seed 54 day 6).
    const std::vector<Entity>& danger = hostiles;
    const bool strayOnly = !state_.manual && !danger.empty() &&
                            std::all_of(danger.begin(), danger.end(), [&](Entity e) { return reg.any_of<SitePost, Animal>(e); });
    const auto farFrom = [&](Entity pawn, float radius) {
        const Position& at = reg.get<Position>(pawn);
        return std::none_of(danger.begin(), danger.end(), [&](Entity e) {
            const Position& p = reg.get<Position>(e);
            return !apartUnderground(p.level, at.level) && raidDist(p.x, p.y, at.x, at.y) <= (reg.all_of<Animal>(e) ? radius : rules_.sightRange);
        });
    };
    // Whoever would only run from an animal works on until it is really close, and so does whoever is on its way to somebody
    // hurt. One beetle left in the lair, 60 m from the wounded, sent everybody who came to help them back to the shelter, let
    // them go, and sent them back again, for hours, until four had bled to death (soak, 50 people, 500 seed 504 day 0).
    const auto calledFrom = [&](Entity pawn) {
        const Worker* w = reg.try_get<Worker>(pawn);
        const bool helping = w != nullptr && (w->job.type == JobType::TendPatient || w->job.type == JobType::Rescue);
        const bool up = reg.all_of<Fighter>(pawn);
        return !up && (helping || alarmRole(pawn) == DefenseRole::Shelter) ? rules_.keepWorkingRadius : rules_.sightRange;
    };
    for (const Entity pawn : ours) {
        if (!reg.all_of<Colonist>(pawn) || reg.all_of<PlayerControl>(pawn) || partyWith(reg, pawn)) {
            continue;  // the party is with the player, alarm or not
        }
        if (strayOnly && farFrom(pawn, calledFrom(pawn))) {
            if (const Fighter* f = reg.try_get<Fighter>(pawn); f != nullptr && f->defending) {
                fighters_.standDown(pawn);
            }
            continue;
        }
        if (const Worker* w = reg.try_get<Worker>(pawn); w != nullptr && w->job.type == JobType::BedRest && reg.try_get<Fighter>(pawn) == nullptr) {
            // Resting in bed to get over an illness or wounds: it stays there, as a player leaves the sick undrafted. In the
            // year run (ninth pass) a raid two days after plague and malaria called the sick out of bed, and eight died
            // fighting at a fraction of their strength.
            continue;
        }
        if (excusedToEat(pawn)) {
            if (const Fighter* f = reg.try_get<Fighter>(pawn); f != nullptr && f->defending) {
                fighters_.standDown(pawn);  // off to eat; called up again once fed
            }
            continue;
        }
        callUp(pawn, spotted);
    }
}

bool RaidSystem::excusedToEat(Entity pawn) const {
    const entt::registry& reg = things_.registry();
    const Needs* needs = reg.try_get<Needs>(pawn);
    if (needs == nullptr) {
        return false;
    }
    const Worker* worker = reg.try_get<Worker>(pawn);
    const JobType doing = worker != nullptr ? worker->job.type : JobType::None;
    // Dead on its feet it is let off to sleep in the same way, for a few hours at least: nine mad cobras 70 m out kept the
    // alarm on for a day, and two colonists stood at their posts with no rest left (soak, tropical swamp 384 seed 6 day 23).
    const bool tired = needs->rest < (doing == JobType::LayDown ? rules_.alarmSleptEnough : rules_.alarmSleepBelow);
    if (!(needs->food < rules_.alarmEatBelow) && !tired) {
        return false;
    }
    // Not with an enemy close by that can see it (keepWorkingRadius, the distance a Keep working colonist stops at): in
    // the year run colonists let off to eat sat over their meals while a raider shot them from 1 to 6 m (colony-scenario.md
    // "Eighth pass"). RimWorld's colonists answer a close enemy whatever job they are on.
    const Position* at = reg.try_get<Position>(pawn);
    if (at == nullptr) {
        return true;
    }
    // One already on its way to a meal goes on unless the enemy is much closer (or aims at it): with a single distance a
    // hungry Medic 20 m from a mad hare was let off and called back every few seconds, 600 times an hour, and never ate.
    const bool eating = doing == JobType::Ingest || doing == JobType::LayDown;
    // One running for shelter keeps running till it is there: round the first corner it was let off, walked back to its meal,
    // saw the enemy again and ran again, in and out of one door all day (soak, 384 seed 7 day 1).
    const Fighter* own = reg.try_get<Fighter>(pawn);
    const bool running = own != nullptr && own->defending && own->mode == FightMode::Shelter && own->hasGoal && !(cellOf(*at) == own->goal);
    for (const auto [other, faction, p] : reg.view<const Faction, const Position>().each()) {
        const Animal* wild = reg.try_get<Animal>(other);
        if ((fighters_.alliedWithPlayer(faction.id) && wild == nullptr) || (wild != nullptr && wild->temper == AnimalTemper::Calm) ||
            p.level != at->level || health_.incapacitated(other) || clusterAsleep(reg, other) || reg.all_of<Prisoner>(other) || reg.all_of<Visitor>(other)) {
            continue;
        }
        if (const Fighter* theirs = reg.try_get<Fighter>(other); theirs != nullptr && theirs->mode == FightMode::Flee) {
            continue;
        }
        const Fighter* aiming = reg.try_get<Fighter>(other);
        const float radius = eating && !(aiming != nullptr && aiming->target == pawn) ? rules_.keepWorkingRadius * kRaidsEatingRadius
                                                                                      : rules_.keepWorkingRadius;
        if (raidDist(p.x, p.y, at->x, at->y) <= radius &&
            (running || map_.cover().lineOfSight(Viewpoint{p.x, p.y, p.level, Stance::Standing}, Viewpoint{at->x, at->y, at->level, Stance::Standing}))) {
            return false;
        }
    }
    return true;
}

// The role it answers the alarm in: its plan's, else to the shelter or to the line by what it has in its hands.
DefenseRole RaidSystem::alarmRole(Entity pawn) const {
    const entt::registry& reg = things_.registry();
    const FightResponse response = fighters_.responseOf(pawn);
    const DefensePlan* plan = reg.try_get<DefensePlan>(pawn);
    DefenseRole role = plan != nullptr ? plan->role : DefenseRole::Defender;
    if (role == DefenseRole::Medic || role == DefenseRole::Firefighter) {
        return role;
    }
    // A colonist with no plan of its own and nothing in its hands runs for shelter instead of punching a wolf
    // (RimWorld's default hostility response: an unarmed colonist flees); an armed one defends.
    if (plan == nullptr) {
        const Gear* gear = reg.try_get<Gear>(pawn);
        if ((gear == nullptr || gear->weapon == kNoEntity || !reg.valid(gear->weapon)) && response != FightResponse::Fists) {
            role = DefenseRole::Shelter;
        }
    }
    return FighterSystem::fleeResponse(response) ? DefenseRole::Shelter : role;  // Flee: it runs whatever its defense role
}

// What one colonist does while the alarm is on, by its role.
void RaidSystem::callUp(Entity pawn, const std::vector<Entity>& spotted) {
    entt::registry& reg = things_.registry();
    Fighter* f = reg.try_get<Fighter>(pawn);
    if (f != nullptr && !f->defending) {
        return;  // drafted: the player commands it
    }
    // The pawn's hostile response (sneed 2026-12-05, RimWorld's Attack / Flee / Ignore): Ignore works on through the alarm,
    // and so does one the player has given a "work here" order (the player's manual order beats the response).
    const FightResponse response = fighters_.responseOf(pawn);
    if (response == FightResponse::Ignore || reg.all_of<ForcedWork>(pawn)) {
        if (f != nullptr) {
            fighters_.standDown(pawn);
        }
        return;
    }
    if (const Worker* w = reg.try_get<Worker>(pawn); f == nullptr && w != nullptr && w->job.type == JobType::ManArtillery) {
        return;  // a gun's crew stays at its post (docs/design/artillery.md)
    }
    const DefensePlan* plan = reg.try_get<DefensePlan>(pawn);
    const DefenseRole role = alarmRole(pawn);
    if (role == DefenseRole::Medic || role == DefenseRole::Firefighter) {
        return;  // FieldCare gives it its duty, and calls it to fight only when an enemy comes close (field-care.md)
    }
    const Position& pos = reg.get<Position>(pawn);
    if (role == DefenseRole::KeepWorking) {
        if (f != nullptr) {
            return;  // it has been drawn into the fight already: it stays in it until the alarm stops
        }
        bool close = false;
        for (const Entity e : spotted) {
            const Position& p = reg.get<Position>(e);
            close = close || raidDist(p.x, p.y, pos.x, pos.y) <= rules_.keepWorkingRadius;
        }
        if (!close) {
            return;
        }
        Fighter& fighter = fighters_.enlist(pawn, "enemies close");
        fighter.defending = true;
        fighter.anchor = cellOf(pos);
        fighter.leash = rules_.defenderLeash;
        return;
    }
    if (role == DefenseRole::Shelter) {
        if (f != nullptr && f->mode == FightMode::Shelter) {
            // It keeps its shelter while no enemy is shooting at it and none within shelterDanger can see it. In the year run
            // raiders walked through the base to an unarmed colonist waiting in the open where it had first fled, and shot it
            // there (colony-scenario.md "Eighth pass"): now it moves on, as a fleeing RimWorld colonist keeps fleeing: to a
            // safe roofed cell if there is one, else straight away from the enemy after it. It also leaves a shelter that burns.
            if (tooHot_ && (tooHot_(pawn, cellOf(pos)) || (f->hasGoal && tooHot_(pawn, f->goal)))) {
                const CellPos out = shelterCell(pawn);
                if (!f->hasGoal || out != f->goal) {
                    f->hasGoal = true;
                    f->goal = out;
                    fighters_.replan(pawn);
                }
                return;
            }
            bool chased = false;
            float fromX = 0.0f;
            float fromY = 0.0f;
            float nearest = 0.0f;
            for (const auto [other, faction, p] : reg.view<const Faction, const Position>().each()) {
                if (faction.id == kPlayerFaction || health_.incapacitated(other) || reg.all_of<Prisoner>(other) ||
                    reg.all_of<Visitor>(other) || p.level != pos.level) {
                    continue;
                }
                const Fighter* theirs = reg.try_get<Fighter>(other);
                const float d = raidDist(pos.x, pos.y, p.x, p.y);
                const bool aims = theirs != nullptr && theirs->target == pawn && theirs->mode == FightMode::Fight;
                if (!aims && (d >= rules_.shelterDanger || theirs == nullptr || theirs->mode != FightMode::Fight)) {
                    continue;
                }
                if (!aims && !map_.cover().lineOfSight(Viewpoint{p.x, p.y, p.level, Stance::Standing},
                                                       Viewpoint{pos.x, pos.y, pos.level, Stance::Standing})) {
                    continue;
                }
                if (!chased || d < nearest) {
                    chased = true;
                    nearest = d;
                    fromX = p.x;
                    fromY = p.y;
                }
            }
            if (chased) {
                CellPos goal = shelterCell(pawn);
                if (!rooms_.indoors(goal)) {
                    const float dx = pos.x - fromX;
                    const float dy = pos.y - fromY;
                    const float d = std::sqrt(dx * dx + dy * dy);
                    CellPos out;
                    if (d > 0.0f && nearestFree(pos.x + dx / d * rules_.shelterFlee, pos.y + dy / d * rules_.shelterFlee, pos.level,
                                                cellOf(pos), 8, out)) {
                        goal = out;
                    }
                }
                if (!f->hasGoal || goal != f->goal) {
                    f->hasGoal = true;
                    f->goal = goal;
                    fighters_.replan(pawn);
                }
            }
            return;
        }
        const CellPos goal = shelterCell(pawn);
        Fighter& fighter = f != nullptr ? *f : fighters_.enlist(pawn, "alarm: to the shelter");
        fighter.defending = true;
        fighter.mode = FightMode::Shelter;
        fighter.hasGoal = true;
        fighter.goal = goal;
        fighters_.replan(pawn);
        return;
    }
    // Defender: holds its spot, or a point on the line between home and the threat.
    const CellPos point = defensePoint(pawn, plan);
    if (f == nullptr) {
        Fighter& fighter = fighters_.enlist(pawn, "alarm");
        fighter.defending = true;
        fighter.moveOrdered = true;
        fighter.anchor = point;
        fighter.leash = plan != nullptr && plan->hasSpot ? rules_.spotLeash : rules_.defenderLeash;
        return;
    }
    if (f->mode == FightMode::Rescue) {
        return;  // carrying a downed friend to cover (F10): back on the line when it has laid it down
    }
    const bool hasSpot = plan != nullptr && plan->hasSpot;
    // In contact: a Defender with no spot of its own is let off the line and fights like any
    // fighter, so an enemy out of range of the line can't shoot it from afar. Out of contact again,
    // it goes back to the line.
    const bool contact = !hasSpot && std::any_of(f->known.begin(), f->known.end(), [&](const KnownEnemy& k) {
        return things_.spawned(k.pawn) && !health_.incapacitated(k.pawn);
    });
    if (f->mode == FightMode::Fight && contact) {
        if (f->moveOrdered) {
            f->moveOrdered = false;
            f->leash = 0.0f;
        }
        return;
    }
    if (f->mode != FightMode::Fight || !f->moveOrdered ||
        raidDist(raidCentre(point.x), raidCentre(point.y), raidCentre(f->anchor.x), raidCentre(f->anchor.y)) > rules_.lineMoves) {
        f->mode = FightMode::Fight;
        f->hasGoal = false;
        f->moveOrdered = true;
        f->anchor = point;
        f->leash = hasSpot ? rules_.spotLeash : rules_.defenderLeash;
        f->nextPlan = std::min(f->nextPlan, now());
    }
}

// The nearest free (walkable, no sight-blocking building, not a door) cell to (x, y) within
// `radius` cells, reachable from `from` unless from.x is negative.
bool RaidSystem::nearestFree(float x, float y, int level, CellPos from, int radius, CellPos& out) {
    const CellPos c0{static_cast<int>(std::floor(x)), static_cast<int>(std::floor(y)), level};
    Regions& regions = map_.regions();
    for (int r = 0; r <= radius; ++r) {
        for (int dy = -r; dy <= r; ++dy) {
            for (int dx = -r; dx <= r; ++dx) {
                if (std::max(std::abs(dx), std::abs(dy)) != r) {
                    continue;
                }
                const CellPos c{c0.x + dx, c0.y + dy, level};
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

CellPos RaidSystem::defensePoint(Entity pawn, const DefensePlan* plan) {
    const Position& pos = things_.registry().get<Position>(pawn);
    const CellPos here = cellOf(pos);
    if (plan != nullptr && plan->hasSpot) {
        return plan->spot;
    }
    if (!state_.hasThreat || !state_.hasHome) {
        return here;
    }
    const float dx = state_.threatX - state_.homeX;
    const float dy = state_.threatY - state_.homeY;
    const float d = std::sqrt(dx * dx + dy * dy);
    // Not into a brood mound's reach: insects guard their mounds (monsters.md), and defenders sent toward an infestation
    // woke every insect of it, the alarm stayed on, and more were sent (the year run, colony-scenario.md "Seventh pass").
    std::vector<std::pair<float, float>> mounds;
    for (const auto [b, thing, p] : things_.registry().view<const Thing, const Position>().each()) {
        if (thing.category == ThingCategory::Building && p.level != Map::kDeepLevel && things_.defs().get(thing.def).defName() == "Hive") {
            mounds.emplace_back(p.x, p.y);
        }
    }
    float along = std::min(rules_.defenseLine, d * 0.5f);
    float px = state_.homeX;
    float py = state_.homeY;
    for (; along > 0.0f; along -= 1.0f) {
        px = d > 0.0f ? state_.homeX + dx / d * along : state_.homeX;
        py = d > 0.0f ? state_.homeY + dy / d * along : state_.homeY;
        if (std::none_of(mounds.begin(), mounds.end(), [&](const std::pair<float, float>& m) {
                return raidDist(px, py, m.first, m.second) < rules_.shelterDanger;
            })) {
            break;
        }
    }
    if (along <= 0.0f) {
        px = state_.homeX;
        py = state_.homeY;
    }
    CellPos out;
    return nearestFree(px, py, pos.level, here, 8, out) ? out : here;
}

// Danger: the enemies on the map and the brood mounds. An infestation comes up under overhead mountain, which counts
// as indoors, so the nearest roofed cell was often the hive's cave: in the year run unarmed colonists ran into it and
// were killed there (docs/design/colony-scenario.md "Seventh pass").
std::vector<Position> RaidSystem::shelterDangers() const {
    const entt::registry& reg = things_.registry();
    std::vector<Position> danger;
    for (const auto [other, faction, p] : reg.view<const Faction, const Position>().each()) {
        const Animal* wild = reg.try_get<Animal>(other);
        if ((fighters_.alliedWithPlayer(faction.id) && wild == nullptr) || (wild != nullptr && wild->temper == AnimalTemper::Calm) ||
            health_.incapacitated(other) || reg.all_of<Prisoner>(other) || reg.all_of<Visitor>(other) || clusterAsleep(reg, other)) {
            continue;
        }
        danger.push_back(p);
    }
    for (const auto [b, thing, p] : reg.view<const Thing, const Position>().each()) {
        if (thing.category == ThingCategory::Building && things_.defs().get(thing.def).defName() == "Hive") {
            danger.push_back(p);
        }
    }
    return danger;
}

bool RaidSystem::dangerNear(const Position& at, float radius) {
    if (!dangersKnown_) {
        dangers_ = shelterDangers();
        dangersKnown_ = true;
    }
    return std::any_of(dangers_.begin(), dangers_.end(),
                       [&](const Position& d) { return !apartUnderground(at.level, d.level) && raidDist(at.x, at.y, d.x, d.y) <= radius; });
}

bool RaidSystem::farFromHomeInDanger(const Position& at, float radius) {
    return state_.hasHome && raidDist(at.x, at.y, state_.homeX, state_.homeY) > rules_.sightRange && dangerNear(at, radius);
}

// A cell in the marked shelter room no other sheltering colonist goes to, else the nearest
// indoor cell, else a cell away from the threat.
CellPos RaidSystem::shelterCell(Entity pawn) {
    entt::registry& reg = things_.registry();
    const Position& pos = reg.get<Position>(pawn);
    const CellPos here = cellOf(pos);
    std::vector<CellPos> taken;
    for (const auto [other, f] : reg.view<const Fighter>().each()) {
        if (other != pawn && f.mode == FightMode::Shelter && f.hasGoal) {
            taken.push_back(f.goal);
        }
    }
    std::vector<Position> danger = shelterDangers();
    danger.erase(std::remove_if(danger.begin(), danger.end(), [&](const Position& d) { return apartUnderground(d.level, pos.level); }), danger.end());
    const auto isFree = [&](CellPos c) {
        if (!map_.walkable(c) || map_.obstacleDm(c) != 0 || map_.isDoor(c) || std::find(taken.begin(), taken.end(), c) != taken.end()) {
            return false;
        }
        const float cx = static_cast<float>(c.x) + 0.5f;
        const float cy = static_cast<float>(c.y) + 0.5f;
        return std::none_of(danger.begin(), danger.end(), [&](const Position& d) {
            return raidDist(cx, cy, d.x, d.y) < rules_.shelterDanger;
        });
    };
    Regions& regions = map_.regions();
    if (state_.hasShelter && rooms_.indoors(state_.shelter)) {
        if (const Room* room = rooms_.roomOf(state_.shelter)) {
            for (const CellPos& c : rooms_.cellsOf(*room)) {
                if (isFree(c) && !(tooHot_ && tooHot_(pawn, c)) && regions.canReach(here, c)) {
                    return c;
                }
            }
        }
    }
    // Breadth first from the pawn for the nearest roofed cell that isn't burning hot; `cool` is the way out of one that is.
    const bool roasting = tooHot_ && tooHot_(pawn, here);
    bool hasCool = false;
    CellPos cool;
    std::vector<CellPos> open{here};
    std::set<int> seen{map_.index(here)};
    for (size_t head = 0; head < open.size() && open.size() < static_cast<size_t>(rules_.shelterSearch); ++head) {
        const CellPos c = open[head];
        if (isFree(c) && rooms_.indoors(c) && !(unsafe_ && unsafe_(c)) && !(tooHot_ && tooHot_(pawn, c))) {
            return c;
        }
        if (roasting && !hasCool && isFree(c) && !tooHot_(pawn, c)) {
            hasCool = true;
            cool = c;
        }
        const CellPos around[4] = {{c.x + 1, c.y, c.level}, {c.x - 1, c.y, c.level}, {c.x, c.y + 1, c.level}, {c.x, c.y - 1, c.level}};
        for (const CellPos& n : around) {
            if (map_.inBounds(n) && map_.walkable(n) && seen.insert(map_.index(n)).second) {
                open.push_back(n);
            }
        }
    }
    if (hasCool) {
        return cool;
    }
    // No safe roofed cell: away from the nearest danger if one is close, else from the threat.
    float awayX = state_.threatX;
    float awayY = state_.threatY;
    bool away = state_.hasThreat;
    float nearest = rules_.shelterDanger;
    for (const Position& d : danger) {
        const float dd = raidDist(pos.x, pos.y, d.x, d.y);
        if (dd < nearest) {
            nearest = dd;
            awayX = d.x;
            awayY = d.y;
            away = true;
        }
    }
    if (away) {
        const float dx = pos.x - awayX;
        const float dy = pos.y - awayY;
        const float d = std::sqrt(dx * dx + dy * dy);
        if (d > 0.0f) {
            CellPos out;
            if (nearestFree(pos.x + dx / d * rules_.shelterFlee, pos.y + dy / d * rules_.shelterFlee, pos.level, here, 8, out)) {
                return out;
            }
        }
    }
    return here;
}

// ---- Saves and hashes -------------------------------------------------------------------------

bool RaidSystem::restore(RaidState state, std::string& error) {
    for (const std::string& faction : state.factions) {
        if (defs_.find("Factions", faction) == nullptr) {
            error = "the save names a faction the defs don't have: '" + faction + "'";
            return false;
        }
    }
    for (const Squad& squad : state.squads) {
        if (squad.side < 2 || squad.side >= state.factions.size() + 2 || squad.id == 0 || squad.id >= state.nextSquad) {
            error = "the save has a raid squad that doesn't fit";
            return false;
        }
        for (const SiegeBuild& b : squad.siege.builds) {
            if (!defs_.idOf("Things", b.def).valid() || (!b.stuff.empty() && !defs_.idOf("Things", b.stuff).valid())) {
                error = "the save has a siege camp that builds something the defs don't have";
                return false;
            }
        }
    }
    for (const PendingRaid& p : state.pending) {
        if (defs_.find("Factions", p.faction) == nullptr || static_cast<int>(p.strategy) >= kRaidStrategyCount) {
            error = "the save has a waiting raid that doesn't fit the defs";
            return false;
        }
    }
    state_ = std::move(state);
    return true;
}

void RaidSystem::hashState(StateHasher& h) const {
    h.add(static_cast<uint64_t>(state_.factions.size()));
    for (const std::string& f : state_.factions) {
        h.add(f.data(), f.size());
    }
    h.add(state_.nextSquad);
    h.add(static_cast<uint64_t>(state_.pending.size()));
    for (const PendingRaid& p : state_.pending) {
        h.add(p.faction.data(), p.faction.size());
        h.add(p.points);
        h.add(p.edge);
        h.add(static_cast<int>(p.strategy));
        h.add(p.at);
    }
    h.add(static_cast<uint64_t>(state_.squads.size()));
    for (const Squad& s : state_.squads) {
        h.add(static_cast<int>(s.mission.stage));
        h.add(s.mission.hidden);
        h.add(entt::to_integral(s.mission.thing));
        h.add(s.mission.cell.x);
        h.add(s.mission.cell.y);
        h.add(s.mission.want);
        h.add(s.mission.got);
        h.add(s.mission.at);
        h.add(s.mission.stops);
        h.add(s.nerve);
        h.add(s.id);
        h.add(s.faction.data(), s.faction.size());
        h.add(static_cast<int>(s.strategy));
        h.add(s.hasBreach);
        h.add(s.breach.x);
        h.add(s.breach.y);
        h.add(s.breachFrom.x);
        h.add(s.breachFrom.y);
        h.add(static_cast<int>(s.siege.stage));
        h.add(s.siege.camp.x);
        h.add(s.siege.camp.y);
        h.add(s.siege.camp.level);
        h.add(s.siege.endsAt);
        h.add(s.siege.resupplies);
        h.add(static_cast<uint64_t>(s.siege.builds.size()));
        for (const SiegeBuild& b : s.siege.builds) {
            h.add(b.def.data(), b.def.size());
            h.add(b.stuff.data(), b.stuff.size());
            h.add(b.origin.x);
            h.add(b.origin.y);
            h.add(b.origin.level);
            h.add(static_cast<int>(b.rotation));
            h.add(b.workLeft);
            h.add(b.done);
            h.add(entt::to_integral(b.built));
        }
        h.add(s.side);
        h.add(s.points);
        h.add(s.started);
        h.add(s.aboard);
        h.add(s.arrivedAt);
        h.add(s.giveUpAt);
        h.add(static_cast<int>(s.state));
        h.add(s.gaveUp);
        h.add(s.entry.x);
        h.add(s.entry.y);
        h.add(s.hasTarget);
        h.add(s.target.x);
        h.add(s.target.y);
        h.add(s.nextThink);
        h.add(static_cast<uint64_t>(s.members.size()));
        for (const Entity m : s.members) {
            h.add(entt::to_integral(m));
        }
    }
    h.add(state_.alarm);
    h.add(state_.manual);
    h.add(state_.suppressed);
    h.add(state_.hasThreat);
    h.add(state_.threatX);
    h.add(state_.threatY);
    h.add(state_.threatSeenAt);
    h.add(state_.hasHome);
    h.add(state_.homeX);
    h.add(state_.homeY);
    h.add(state_.hasShelter);
    h.add(state_.shelter.x);
    h.add(state_.shelter.y);
    h.add(state_.shelter.level);
    h.add(state_.nextAlarmThink);
    h.add(state_.adaptDays);
    h.add(state_.nextAdaptGrowth);
    h.add(static_cast<uint64_t>(state_.adaptPawns.size()));
    for (const RaidState::AdaptPawn& p : state_.adaptPawns) {
        h.add(entt::to_integral(p.pawn));
        h.add(p.downed);
    }
}

void RaidSystem::hashThing(Entity e, StateHasher& h) const {
    const entt::registry& reg = things_.registry();
    if (const DefensePlan* plan = reg.try_get<DefensePlan>(e)) {
        h.add(uint64_t{0xDEFE});
        h.add(static_cast<int>(plan->role));
        h.add(plan->hasSpot);
        h.add(plan->spot.x);
        h.add(plan->spot.y);
        h.add(plan->spot.level);
    }
    if (const Raider* r = reg.try_get<Raider>(e)) {
        h.add(uint64_t{0x4A1D});
        h.add(r->squad);
        h.add(r->kind.data(), r->kind.size());
        h.add(entt::to_integral(r->goalThing));
        h.add(entt::to_integral(r->loot));
        h.add(r->sparesDowned);
        h.add(r->cornered);
        h.add(r->frenzied);
        h.add(r->busySince);
    }
    if (const Kidnapped* k = reg.try_get<Kidnapped>(e)) {
        h.add(uint64_t{0x4B1D});
        h.add(entt::to_integral(k->by));
    }
}

// Under fire (sneed, docs/design/real-time-combat.md phase 3): a colonist going about its work who is hurt by an enemy
// doesn't stand there. Whatever its defense role (a Keep working colonist, one shot from beyond the alarm's sight, one
// in bed), it drops the job: armed, it fights from cover with its attacker known; unarmed, it runs for shelter. Being
// shot sounds the alarm, so everyone answers and stands down together when it ends. Not when the player has silenced
// the alarm (their call), nor for a medic or firefighter (field care keeps them on their duty), nor for the
// player's own pawn or a drafted one.
void RaidSystem::takeFire() {
    if (underFire_.empty()) {
        return;
    }
    std::vector<std::pair<Entity, Entity>> hits;
    hits.swap(underFire_);
    std::sort(hits.begin(), hits.end());
    hits.erase(std::unique(hits.begin(), hits.end(), [](const auto& a, const auto& b) { return a.first == b.first; }), hits.end());
    entt::registry& reg = things_.registry();
    for (const auto& [pawn, attacker] : hits) {
        if (!things_.spawned(pawn) || health_.incapacitated(pawn) || reg.all_of<Fighter>(pawn) || reg.all_of<PlayerControl>(pawn) ||
            reg.all_of<Prisoner>(pawn) || fighters_.factionOf(pawn) != kPlayerFaction || !reg.valid(attacker) ||
            !things_.spawned(attacker) || !reg.all_of<Position>(attacker)) {
            continue;
        }
        // An enemy: another side's pawn that isn't a visitor or prisoner, a hostile animal, or a berserk colonist.
        const Animal* wild = reg.try_get<Animal>(attacker);
        if (reg.all_of<DevApart>(attacker)) {
            continue;  // a stray shot from a fight that isn't the colony's
        }
        const bool enemy = (fighters_.factionOf(attacker) != kPlayerFaction && !reg.all_of<Visitor>(attacker) &&
                            !reg.all_of<Prisoner>(attacker) && (wild == nullptr || wild->temper != AnimalTemper::Calm)) ||
                           isBerserk(reg.try_get<MentalBreaker>(attacker));
        if (!enemy) {
            continue;
        }
        const DefensePlan* plan = reg.try_get<DefensePlan>(pawn);
        if (plan != nullptr && (plan->role == DefenseRole::Medic || plan->role == DefenseRole::Firefighter)) {
            continue;
        }
        // Hostile response Ignore (sneed 2026-12-05): it works on even when hit; a player's "work here" order runs its course.
        if (fighters_.responseOf(pawn) == FightResponse::Ignore || reg.all_of<ForcedWork>(pawn)) {
            continue;
        }
        const Position& from = reg.get<Position>(attacker);
        if (!state_.alarm) {
            if (state_.suppressed) {
                continue;
            }
            state_.hasThreat = true;
            state_.threatX = from.x;
            state_.threatY = from.y;
            state_.threatSeenAt = now();
            setAlarm(true, "a colonist is under fire");
        }
        const Position& pos = reg.get<Position>(pawn);
        const Gear* gear = reg.try_get<Gear>(pawn);
        // The fight response (docs/design/focus.md): Flee and FleeOnSight run for shelter armed or not; Fists fights back
        // unarmed too (its fists).
        const FightResponse response = fighters_.responseOf(pawn);
        const bool armed = !FighterSystem::fleeResponse(response) &&
                           ((gear != nullptr && gear->weapon != kNoEntity && reg.valid(gear->weapon)) || response == FightResponse::Fists);
        Fighter& f = fighters_.enlist(pawn, "under fire");
        f.defending = true;
        if (armed) {
            f.anchor = cellOf(pos);
            f.leash = rules_.defenderLeash;
            f.known.push_back(KnownEnemy{attacker, from.x, from.y, from.level, time_.seconds});
        } else {
            f.mode = FightMode::Shelter;
            f.hasGoal = true;
            f.goal = shelterCell(pawn);
        }
        fighters_.replan(pawn);
        if (events_ != nullptr) {
            Event e;
            e.type = EventType::PawnAction;
            e.action = PawnAction::TakeCover;
            e.thing = pawn;
            e.target = attacker;
            e.def = reg.get<Thing>(pawn).def;
            e.message = armed ? "fights back" : "runs";
            e.cell = cellOf(pos);
            events_->push_back(std::move(e));
        }
    }
}

}  // namespace colony
