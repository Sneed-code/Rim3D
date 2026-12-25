// What the hostile factions come for (docs/design/factions.md): sabotage, people, flesh, or just a look. Part of RaidSystem.
#include "ColonySim/Raids.h"

#include "ColonySim/Animals.h"
#include "ColonySim/Clock.h"
#include "ColonySim/Colonist.h"
#include "ColonySim/Combat.h"
#include "ColonySim/Commander.h"
#include "ColonySim/Construction.h"
#include "ColonySim/Defs.h"
#include "ColonySim/Fighters.h"
#include "ColonySim/Health.h"
#include "ColonySim/Map.h"
#include "ColonySim/Narrator.h"
#include "ColonySim/Prisoners.h"
#include "ColonySim/Random.h"
#include "ColonySim/Regions.h"
#include "ColonySim/Spoilage.h"
#include "ColonySim/Things.h"
#include "ColonySim/Trade.h"

#include <algorithm>
#include <cmath>
#include <utility>

namespace colony {

namespace {

constexpr float kGoalStepsPerSecond = 30.0f;

float goalDist(float ax, float ay, float bx, float by) {
    return std::sqrt((ax - bx) * (ax - bx) + (ay - by) * (ay - by));
}

float goalMid(int v) {
    return static_cast<float>(v) + 0.5f;
}

int64_t goalSteps(float seconds) {
    return static_cast<int64_t>(std::lround(seconds * kGoalStepsPerSecond));
}

// Metres from a point to the nearest edge of a building.
float goalToBuilding(const entt::registry& reg, Entity building, float x, float y) {
    const Footprint* f = reg.try_get<Footprint>(building);
    if (f == nullptr) {
        const Position& p = reg.get<Position>(building);
        return goalDist(p.x, p.y, x, y);
    }
    const CellRect r = f->rect();
    const float dx = std::max({static_cast<float>(r.minX) - x, 0.0f, x - static_cast<float>(r.minX + r.sizeX)});
    const float dy = std::max({static_cast<float>(r.minY) - y, 0.0f, y - static_cast<float>(r.minY + r.sizeY)});
    return std::sqrt(dx * dx + dy * dy);
}

}  // namespace

bool RaidSystem::night() const {
    const int hour = time_.hourOfDay();
    return hour >= 21 || hour < 5;
}

void RaidSystem::letter(int kind, const std::string& text, CellPos cell, uint32_t squad) {
    if (events_ == nullptr) {
        return;
    }
    Event e;
    e.type = EventType::Letter;
    e.def = defs_.idOf("Incidents", "RaidEnemy");
    e.message = text;
    e.count = kind;
    e.cell = cell;
    e.squad = squad;
    events_->push_back(std::move(e));
}

void RaidSystem::deed(const Squad& squad, Entity thing, Entity target, const std::string& what) {
    if (events_ == nullptr) {
        return;
    }
    const entt::registry& reg = things_.registry();
    Event e;
    e.type = EventType::RaidDeed;
    e.squad = squad.id;
    e.thing = thing;
    e.target = target;
    if (reg.valid(target) && reg.all_of<Thing>(target)) {
        e.def = reg.get<Thing>(target).def;
    }
    e.cell = reg.valid(thing) && reg.all_of<Position>(thing) ? cellOf(reg.get<Position>(thing)) : squad.mission.cell;
    e.message = what;
    events_->push_back(std::move(e));
}

bool RaidSystem::unseen(uint32_t squad) const {
    return std::any_of(state_.squads.begin(), state_.squads.end(), [&](const Squad& s) { return s.id == squad && s.mission.hidden; });
}

std::string RaidSystem::foeNow(const std::string& faction) const {
    return factionStandIn(defs_, faction, static_cast<double>(now()) / static_cast<double>(kSecondsPerDay), threatPoints());
}

std::string RaidSystem::describe(const Squad& squad) const {
    const Def* faction = defs_.find("Factions", squad.faction);
    const Def* thing = squad.mission.def.empty() ? nullptr : defs_.find("Things", squad.mission.def);
    std::string how;
    switch (squad.strategy) {
        case RaidStrategy::Assault: break;
        case RaidStrategy::Sappers: how = " They are digging through the walls."; break;
        case RaidStrategy::DropPods: how = " They are dropping in by pod."; break;
        case RaidStrategy::Thieves: how = " They have come to steal, and will go once they have enough."; break;
        case RaidStrategy::Kidnappers: how = " They are after your wounded."; break;
        case RaidStrategy::Siege: how = " They are digging in to shell the colony with mortars."; break;
        case RaidStrategy::Saboteurs:
            how = " Somebody has paid them to blow up your " + (thing != nullptr ? thing->label() : std::string("buildings")) + ". They will leave once it is done.";
            break;
        case RaidStrategy::Abductors: how = " They want people alive, to carry off."; break;
        case RaidStrategy::Frenzy: how = " They have come to kill and eat. They will not stop and they will not run."; break;
        case RaidStrategy::Scouts: how = " They are only here to look. If one of them gets home, the next attack will know where your guns are."; break;
    }
    const bool one = squad.started == 1;
    const std::string label = faction != nullptr ? faction->label() : squad.faction;
    const std::string from = label.rfind("the ", 0) == 0 ? label : "the " + label;
    const std::string who = squad.strategy == RaidStrategy::Scouts ? (one ? " scout from " : " scouts from ") : (one ? " raider from " : " raiders from ");
    return (squad.strategy == RaidStrategy::Scouts ? "Scouts: " : "Raid: ") + std::to_string(squad.started) + who + from + (one ? " has" : " have") +
           (squad.strategy == RaidStrategy::Scouts ? " been seen watching the colony." : " come to attack the colony.") +
           (squad.aboard == 0 ? how : dropping(squad.id) ? " They are jumping out of the sky by parachute." : " Their landers are coming down.");
}

// The building the most worth blowing up, by the rules' list, and a cell beside it to do it from. A place that can't be walked
// to is taken only when none can (they dig their way in).
bool RaidSystem::pickSabotage(CellPos from, Entity& building, CellPos& beside) {
    const entt::registry& reg = things_.registry();
    struct Choice {
        float worth;
        Entity thing;
    };
    std::vector<Choice> list;
    for (const auto [e, thing, pos, hp] : reg.view<const Thing, const Position, const HitPoints>().each()) {
        if (thing.category != ThingCategory::Building || pos.level != 0 || reg.all_of<Unowned>(e)) {
            continue;
        }
        const Def& def = defs_.get(thing.def);
        if (def.flag("mapFeature")) {
            continue;
        }
        const std::string& name = def.defName();
        float worth = 0.0f;
        for (const auto& [start, weight] : rules_.sabotage) {
            if (name.rfind(start, 0) == 0) {
                worth = std::max(worth, weight);
            }
        }
        if (worth > 0.0f) {
            list.push_back(Choice{worth, e});
        }
    }
    // Sorted before the rolls, so they fall the same after a load.
    std::sort(list.begin(), list.end(), [](const Choice& a, const Choice& b) { return a.thing < b.thing; });
    for (Choice& c : list) {
        c.worth *= 0.7f + 0.6f * rng_.unit();
    }
    std::sort(list.begin(), list.end(), [](const Choice& a, const Choice& b) { return a.worth != b.worth ? a.worth > b.worth : a.thing < b.thing; });
    for (const bool reach : {true, false}) {
        for (const Choice& c : list) {
            const Position& p = reg.get<Position>(c.thing);
            const Footprint* f = reg.try_get<Footprint>(c.thing);
            const int wide = f != nullptr ? std::max(f->sizeX, f->sizeY) : 1;
            CellPos at;
            if (nearestFree(p.x, p.y, 0, reach ? from : CellPos{-1, -1, 0}, wide / 2 + 3, at) &&
                goalToBuilding(reg, c.thing, goalMid(at.x), goalMid(at.y)) <= rules_.chargeReach) {
                building = c.thing;
                beside = at;
                return true;
            }
        }
    }
    return false;
}

// A new squad's goal, once its people are there.
void RaidSystem::setMission(Squad& squad) {
    entt::registry& reg = things_.registry();
    RaidMission& mission = squad.mission;
    switch (squad.strategy) {
        case RaidStrategy::Thieves: mission.want = std::max(40.0f, rules_.haulPerPoint * squad.points); break;
        case RaidStrategy::Saboteurs:
            squad.target = mission.cell;
            break;
        case RaidStrategy::Abductors:
            mission.want = std::max(1.0f, std::floor(rules_.takeShare * static_cast<float>(squad.members.size())));
            mission.hidden = true;
            break;
        case RaidStrategy::Scouts: {
            mission.hidden = true;
            CellPos first;
            mission.cell = lookout(squad, 0, first) ? first : squad.entry;
            break;
        }
        case RaidStrategy::Frenzy:
            for (const Entity m : squad.members) {
                reg.get<Raider>(m).frenzied = true;
            }
            break;
        default: break;
    }
    if (mission.hidden || squad.strategy == RaidStrategy::Saboteurs) {
        for (const Entity m : squad.members) {
            if (Fighter* f = reg.try_get<Fighter>(m); f != nullptr && mission.hidden) {
                f->mode = FightMode::Seize;  // it walks, and looks for nobody
                f->goal = squad.strategy == RaidStrategy::Scouts ? mission.cell : squad.target;
                f->advances = false;
            } else if (f != nullptr) {
                f->goal = mission.cell;
            }
        }
    }
}

// Somebody of the colony has noticed a squad that crept in, or it struck.
void RaidSystem::reveal(Squad& squad) {
    if (!squad.mission.hidden) {
        return;
    }
    squad.mission.hidden = false;
    squad.nextThink = now();
    CellPos where = squad.entry;
    for (const Entity m : squad.members) {
        if (things_.spawned(m) && !health_.incapacitated(m)) {
            where = cellOf(things_.registry().get<Position>(m));
            break;
        }
    }
    squadEvent(squad, EventType::RaidArrived, squad.faction);
    deed(squad, squad.members.empty() ? kNoEntity : squad.members.front(), kNoEntity, "spotted");
    letter(static_cast<int>(LetterKind::ThreatBig), describe(squad), where, squad.id);
}

// It has what it came for and leaves, all of it.
void RaidSystem::missionDone(Squad& squad, const char* words) {
    if (squad.mission.stage == MissionStage::Done || squad.state == SquadState::Rout) {
        return;
    }
    squad.mission.stage = MissionStage::Done;
    squad.gaveUp = true;
    squad.giveUpAt = std::min(squad.giveUpAt, now());
    squad.nextThink = now();
    deed(squad, kNoEntity, kNoEntity, "done");
    if (words != nullptr) {
        const Def* faction = defs_.find("Factions", squad.faction);
        const std::string label = faction != nullptr ? faction->label() : squad.faction;
        letter(static_cast<int>(LetterKind::NeutralEvent), (label.rfind("the ", 0) == 0 ? "T" + label.substr(1) : "The " + label) + words, squad.target, squad.id);
    }
}

// A lookout round the colony, about as far as they can see from.
bool RaidSystem::lookout(const Squad& squad, int stop, CellPos& out) {
    float hx = 0.0f;
    float hy = 0.0f;
    if (!colonyMiddle(hx, hy)) {
        return false;
    }
    float dx = goalMid(squad.entry.x) - hx;
    float dy = goalMid(squad.entry.y) - hy;
    const float d = std::max(1.0f, std::sqrt(dx * dx + dy * dy));
    dx /= d;
    dy /= d;
    // The way they came from, then 75 degrees to either side: one by the squad's number, the other after it.
    constexpr float kCos = 0.25881905f;
    constexpr float kSin = 0.9659258f;
    const float side = stop == 0 ? 0.0f : ((stop % 2 == 1) == (squad.id % 2 == 1)) ? 1.0f : -1.0f;
    const float rx = side == 0.0f ? dx : dx * kCos - side * dy * kSin;
    const float ry = side == 0.0f ? dy : side * dx * kSin + dy * kCos;
    for (const float share : {1.0f, 0.85f, 1.2f, 0.7f}) {
        const float x = std::clamp(hx + rx * rules_.scoutDistance * share, 3.0f, static_cast<float>(map_.width()) - 4.0f);
        const float y = std::clamp(hy + ry * rules_.scoutDistance * share, 3.0f, static_cast<float>(map_.height()) - 4.0f);
        if (nearestFree(x, y, 0, squad.entry, 8, out)) {
            return true;
        }
    }
    return false;
}

// Who a frenzied pack or a creeping one goes for: near, and with nobody beside them.
CellPos RaidSystem::preyOf(const Squad& squad, float x, float y, bool& found) const {
    const entt::registry& reg = things_.registry();
    std::vector<std::pair<Entity, CellPos>> people;
    for (const auto [pawn, colonist, pos] : reg.view<const Colonist, const Position>().each()) {
        if (fighters_.factionOf(pawn) == kPlayerFaction && things_.spawned(pawn) && !reg.all_of<Prisoner>(pawn) && pos.level == 0 &&
            !(health_.incapacitated(pawn) && squad.strategy != RaidStrategy::Frenzy) &&
            !(reg.all_of<Health>(pawn) && reg.get<Health>(pawn).dead) && !(squad.strategy == RaidStrategy::Abductors && colonist.protagonist)) {
            people.emplace_back(pawn, cellOf(pos));
        }
    }
    std::sort(people.begin(), people.end(), [](const auto& a, const auto& b) { return a.first < b.first; });
    found = false;
    CellPos best;
    float bestCost = 0.0f;
    for (const auto& [pawn, cell] : people) {
        int friends = 0;
        for (const auto& [other, there] : people) {
            friends += other != pawn && goalDist(goalMid(cell.x), goalMid(cell.y), goalMid(there.x), goalMid(there.y)) <= 12.0f ? 1 : 0;
        }
        const float cost = goalDist(goalMid(cell.x), goalMid(cell.y), x, y) + rules_.preyAlone * static_cast<float>(std::min(friends, 6));
        if (!found || cost < bestCost) {
            best = cell;
            bestCost = cost;
            found = true;
        }
    }
    return best;
}

// Every squadThinkEvery, before its members get their orders.
void RaidSystem::thinkMission(Squad& squad) {
    switch (squad.strategy) {
        case RaidStrategy::Saboteurs: thinkSabotage(squad); break;
        case RaidStrategy::Abductors: thinkCreep(squad); break;
        case RaidStrategy::Frenzy: thinkFrenzy(squad); break;
        case RaidStrategy::Scouts: thinkScouts(squad); break;
        default: break;
    }
}

void RaidSystem::thinkSabotage(Squad& squad) {
    entt::registry& reg = things_.registry();
    RaidMission& mission = squad.mission;
    if (mission.stage != MissionStage::Go) {
        return;
    }
    if (!reg.valid(mission.thing) || !things_.spawned(mission.thing)) {
        missionDone(squad, " see that the job is done, and are leaving.");  // somebody or something else broke it
        return;
    }
    thinkBreach(squad);
    // A third of them carry charges and go straight for it, the nearest to it first; the rest cover them.
    std::vector<std::pair<float, Entity>> able;
    int carriers = 0;
    for (const Entity m : squad.members) {
        if (things_.spawned(m) && !health_.incapacitated(m)) {
            const Position& p = reg.get<Position>(m);
            able.emplace_back(goalDist(p.x, p.y, goalMid(mission.cell.x), goalMid(mission.cell.y)), m);
            carriers += reg.get<Raider>(m).goalThing == mission.thing ? 1 : 0;
        }
    }
    std::sort(able.begin(), able.end());
    const int want = std::max(1, static_cast<int>(able.size() + 1) / 3);
    for (const auto& [d, m] : able) {
        Raider& r = reg.get<Raider>(m);
        if (carriers < want && r.goalThing == kNoEntity && !r.cornered) {
            r.goalThing = mission.thing;
            ++carriers;
        }
        Fighter* f = reg.try_get<Fighter>(m);
        // The covering ones clear the way first: a carrier runs for it once it is close, or nobody stands in front of them.
        const bool go = r.goalThing == mission.thing && !squad.hasBreach && (d <= 30.0f || (f != nullptr && f->known.empty()));
        if (f != nullptr && go != (f->mode == FightMode::Seize)) {
            f->mode = go ? FightMode::Seize : FightMode::Fight;
            f->hasGoal = true;
            f->goal = mission.cell;
            fighters_.replan(m);
        }
    }
}

void RaidSystem::thinkCreep(Squad& squad) {
    entt::registry& reg = things_.registry();
    RaidMission& mission = squad.mission;
    if (mission.stage == MissionStage::Act) {
        thinkKidnap(squad);
        return;
    }
    if (mission.stage != MissionStage::Go) {
        return;
    }
    float cx = 0.0f;
    float cy = 0.0f;
    int able = 0;
    for (const Entity m : squad.members) {
        if (things_.spawned(m) && !health_.incapacitated(m)) {
            cx += reg.get<Position>(m).x;
            cy += reg.get<Position>(m).y;
            ++able;
        }
    }
    if (able == 0) {
        return;
    }
    bool found = false;
    const CellPos prey = preyOf(squad, cx / static_cast<float>(able), cy / static_cast<float>(able), found);
    if (found) {
        squad.target = prey;
    }
    bool near = !mission.hidden;  // noticed: there is no more creeping
    for (const Entity m : squad.members) {
        if (things_.spawned(m) && !health_.incapacitated(m)) {
            const Position& p = reg.get<Position>(m);
            near = near || goalDist(p.x, p.y, goalMid(squad.target.x), goalMid(squad.target.y)) <= rules_.strikeRange;
        }
    }
    if (near) {
        mission.stage = MissionStage::Act;
        reveal(squad);
    }
    for (const Entity m : squad.members) {
        Fighter* f = reg.try_get<Fighter>(m);
        if (f == nullptr || !things_.spawned(m) || health_.incapacitated(m)) {
            continue;
        }
        const FightMode mode = near ? FightMode::Fight : FightMode::Seize;
        if (f->mode != mode || (!near && f->goal != squad.target)) {
            f->mode = mode;
            f->advances = near;
            f->hasGoal = true;
            f->goal = squad.target;
            fighters_.replan(m);
        }
    }
}

void RaidSystem::thinkFrenzy(Squad& squad) {
    entt::registry& reg = things_.registry();
    thinkBreach(squad);
    // Those with nobody to fight go for a body, the downed first.
    struct Meat {
        Entity body;
        float x, y;
    };
    std::vector<Meat> meat;
    bool listed = false;
    for (const Entity m : squad.members) {
        Raider& r = reg.get<Raider>(m);
        Fighter* f = reg.try_get<Fighter>(m);
        if (f == nullptr || !things_.spawned(m) || health_.incapacitated(m)) {
            continue;
        }
        const bool busy = std::any_of(f->known.begin(), f->known.end(), [&](const KnownEnemy& k) {
            return things_.spawned(k.pawn) && !health_.incapacitated(k.pawn);
        });
        if (busy || squad.hasBreach) {
            if (r.goalThing != kNoEntity) {
                r.goalThing = kNoEntity;
                r.busySince = 0;
                f->mode = FightMode::Fight;
                fighters_.replan(m);
            }
            continue;
        }
        if (r.goalThing != kNoEntity) {
            // Still on its way there, whatever an officer has said since, and wherever the body has been taken.
            const bool lies = things_.spawned(r.goalThing);
            const Position& p = reg.get<Position>(m);
            const Position at = lies ? reg.get<Position>(r.goalThing) : Position{};
            if (lies && r.busySince == 0 && goalDist(p.x, p.y, at.x, at.y) > rules_.grabReach + 0.4f) {
                if (map_.regions().canReach(cellOf(p), cellOf(at)) && !(f->mode == FightMode::Seize && f->hasGoal && f->goal == cellOf(at) && cellOf(p) == cellOf(at))) {
                    if (f->mode != FightMode::Seize || !f->hasGoal || f->goal != cellOf(at)) {
                        f->mode = FightMode::Seize;
                        f->hasGoal = true;
                        f->goal = cellOf(at);
                        fighters_.replan(m);
                    }
                } else {
                    r.goalThing = kNoEntity;
                    f->mode = FightMode::Fight;
                    fighters_.replan(m);
                }
            }
            continue;
        }
        if (!listed) {
            listed = true;
            for (const auto [body, colonist, pos] : reg.view<const Colonist, const Position>().each()) {
                const Health* h = reg.try_get<Health>(body);
                if (h == nullptr || !h->incapacitated() || pos.level != 0 || reg.all_of<Kidnapped>(body)) {
                    continue;
                }
                if (const CorpseRot* rot = reg.try_get<CorpseRot>(body); rot != nullptr && rot->days >= 3.0f) {
                    continue;
                }
                const Raider* own = reg.try_get<Raider>(body);
                if (own != nullptr && own->squad == squad.id && !h->dead) {
                    continue;  // its own are left alone until they are dead
                }
                meat.push_back(Meat{body, pos.x, pos.y});
            }
            std::sort(meat.begin(), meat.end(), [](const Meat& a, const Meat& b) { return a.body < b.body; });
        }
        const Position& p = reg.get<Position>(m);
        size_t best = meat.size();
        float bestD = rules_.eatRange;
        for (size_t i = 0; i < meat.size(); ++i) {
            const float d = goalDist(meat[i].x, meat[i].y, p.x, p.y);
            if (d < bestD && map_.regions().canReach(cellOf(p), cellOf(Position{meat[i].x, meat[i].y, 0}))) {
                best = i;
                bestD = d;
            }
        }
        if (best < meat.size()) {
            r.goalThing = meat[best].body;
            f->mode = FightMode::Seize;
            f->hasGoal = true;
            f->goal = cellOf(Position{meat[best].x, meat[best].y, 0});
            fighters_.replan(m);
            meat.erase(meat.begin() + static_cast<std::ptrdiff_t>(best));  // one to a body
        }
    }
}

void RaidSystem::thinkScouts(Squad& squad) {
    entt::registry& reg = things_.registry();
    RaidMission& mission = squad.mission;
    if (!mission.hidden) {
        missionDone(squad, nullptr);  // seen: they run for it with what they have
        return;
    }
    bool there = false;
    for (const Entity m : squad.members) {
        if (!things_.spawned(m) || health_.incapacitated(m)) {
            continue;
        }
        const Position& p = reg.get<Position>(m);
        there = there || goalDist(p.x, p.y, goalMid(mission.cell.x), goalMid(mission.cell.y)) <= 4.0f;
        if (commander_ != nullptr) {
            commander_->lookAround(squad.id, m);
        }
    }
    if (!there) {
        return;
    }
    if (mission.at == 0) {
        mission.at = time_.steps + goalSteps(rules_.scoutLookSeconds);
        return;
    }
    if (time_.steps < mission.at) {
        return;
    }
    mission.at = 0;
    ++mission.stops;
    CellPos next;
    if (mission.stops >= rules_.scoutStops || !lookout(squad, mission.stops, next)) {
        deed(squad, kNoEntity, kNoEntity, "scouted");
        missionDone(squad, nullptr);
        return;
    }
    mission.cell = next;
    for (const Entity m : squad.members) {
        if (Fighter* f = reg.try_get<Fighter>(m)) {
            f->hasGoal = true;
            f->goal = next;
            fighters_.replan(m);
        }
    }
}

// Every step: charges burn down, bodies are eaten.
void RaidSystem::stepMission(Squad& squad) {
    entt::registry& reg = things_.registry();
    RaidMission& mission = squad.mission;
    if (squad.strategy == RaidStrategy::Saboteurs) {
        if (mission.stage == MissionStage::Go && squad.state != SquadState::Rout && reg.valid(mission.thing) && things_.spawned(mission.thing)) {
            for (const Entity m : squad.members) {
                if (!things_.spawned(m) || health_.incapacitated(m)) {
                    continue;
                }
                const Position& p = reg.get<Position>(m);
                if (p.level != 0 || goalToBuilding(reg, mission.thing, p.x, p.y) > rules_.chargeReach) {
                    continue;
                }
                mission.stage = MissionStage::Act;
                mission.at = time_.steps + goalSteps(rules_.chargeSeconds);
                deed(squad, m, mission.thing, "charge");
                letter(static_cast<int>(LetterKind::NegativeEvent),
                       "A charge is burning on your " + defs_.get(reg.get<Thing>(mission.thing).def).label() + ". Keep everybody away from it.",
                       cellOf(reg.get<Position>(mission.thing)), squad.id);
                // Everybody away from it: the way they came.
                for (const Entity other : squad.members) {
                    Raider& r = reg.get<Raider>(other);
                    r.goalThing = kNoEntity;
                    if (things_.spawned(other) && !health_.incapacitated(other) && !r.cornered) {
                        flee(other, squad);
                    }
                }
                break;
            }
        } else if (mission.stage == MissionStage::Act && time_.steps >= mission.at) {
            if (reg.valid(mission.thing) && things_.spawned(mission.thing)) {
                const Entity thing = mission.thing;
                const Position at = reg.get<Position>(thing);
                deed(squad, kNoEntity, thing, "blown");
                Explosion blast;
                blast.x = at.x;
                blast.y = at.y;
                blast.z = map_.heightAt(at.x, at.y, at.level) + 0.6f;
                blast.level = at.level;
                blast.radius = rules_.chargeRadius;
                blast.damage = rules_.chargeDamage;
                blast.damageType = defs_.idOf("DamageTypes", "Bomb");
                blast.source = thing;
                blast.seed = splitMix64(static_cast<uint64_t>(time_.steps) ^ (static_cast<uint64_t>(squad.id) << 40));
                combat_.explode(blast);
                if (reg.valid(thing) && things_.spawned(thing) && reg.all_of<HitPoints>(thing)) {
                    combat_.damageBuilding(thing, reg.get<HitPoints>(thing).current);
                }
            }
            mission.stage = MissionStage::Go;  // missionDone moves it on
            missionDone(squad, " have done what they were paid for, and are leaving.");
        }
        return;
    }
    if (squad.strategy != RaidStrategy::Frenzy) {
        return;
    }
    for (const Entity m : squad.members) {
        Raider& r = reg.get<Raider>(m);
        if (r.goalThing == kNoEntity || !things_.spawned(m)) {
            continue;
        }
        const Entity body = r.goalThing;
        Fighter* f = reg.try_get<Fighter>(m);
        const Health* h = reg.valid(body) ? reg.try_get<Health>(body) : nullptr;
        if (h == nullptr || !things_.spawned(body) || !h->incapacitated() || health_.incapacitated(m)) {
            r.goalThing = kNoEntity;
            r.busySince = 0;
            if (f != nullptr && f->mode == FightMode::Seize) {
                f->mode = FightMode::Fight;
                fighters_.replan(m);
            }
            continue;
        }
        const Position& p = reg.get<Position>(m);
        const Position& b = reg.get<Position>(body);
        if (goalDist(p.x, p.y, b.x, b.y) > rules_.grabReach + 0.4f) {
            r.busySince = 0;
            continue;
        }
        if (r.busySince == 0) {
            r.busySince = std::max<int64_t>(1, time_.steps);
            deed(squad, m, body, "eating");
        }
        if (time_.steps - r.busySince < goalSteps(rules_.eatSeconds)) {
            continue;
        }
        if (!h->dead) {
            health_.kill(body, DeathCause::VitalPartLost);
        }
        reg.emplace_or_replace<CorpseRot>(body, CorpseRot{1000.0f});  // bones and rags are left
        deed(squad, m, body, "ate");
        r.goalThing = kNoEntity;
        r.busySince = 0;
        if (f != nullptr) {
            f->mode = FightMode::Fight;
            fighters_.replan(m);
        }
        squad.nextThink = now();
    }
}

bool RaidSystem::scoutFirst(const std::string& faction, float points, uint32_t& squad) {
    if (commander_ == nullptr || commander_->tactics(faction) < 2 || points < rules_.scoutMinPoints) {
        return false;
    }
    const WarMemory* known = commander_->memory(faction);
    if (known != nullptr && known->scoutedAt >= 0 &&
        static_cast<float>(now() - known->scoutedAt) < rules_.scoutStaleDays * static_cast<float>(kSecondsPerDay)) {
        return false;  // they know the place
    }
    const Def* def = defs_.find("Factions", faction);
    if (def == nullptr || def->has("goals.Frenzy") || !(rng_.unit() < rules_.scoutChance)) {
        return false;
    }
    std::string ignored;
    if (!startRaid(faction, points, -1, RaidStrategy::Scouts, -1.0f, ignored)) {
        return false;
    }
    squad = state_.squads.back().id;
    const float hours = rules_.scoutWaitHoursMin + rng_.unit() * (rules_.scoutWaitHoursMax - rules_.scoutWaitHoursMin);
    state_.pending.push_back(PendingRaid{faction, points, -1, RaidStrategy::Scouts, now() + static_cast<int64_t>(hours * static_cast<float>(kSecondsPerHour))});
    return true;
}

bool RaidSystem::raidDue(int64_t within) const {
    return std::any_of(state_.pending.begin(), state_.pending.end(), [&](const PendingRaid& p) { return p.at - now() < within; });
}

}  // namespace colony
