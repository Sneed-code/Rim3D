// The commander's plans and memory (docs/design/commander.md "Plans and memory"): what a faction knows of the colony, the way in
// it picks from that, and attacks broken off to come again from another side. Part of CommanderSystem.
#include "ColonySim/Commander.h"

#include "ColonySim/Animals.h"
#include "ColonySim/Clock.h"
#include "ColonySim/Combat.h"
#include "ColonySim/Construction.h"
#include "ColonySim/Cover.h"
#include "ColonySim/Defense.h"
#include "ColonySim/Defs.h"
#include "ColonySim/Fighters.h"
#include "ColonySim/Health.h"
#include "ColonySim/Map.h"
#include "ColonySim/Raids.h"
#include "ColonySim/Squads.h"
#include "ColonySim/Things.h"

#include <algorithm>
#include <cmath>

namespace colony {

namespace {

constexpr float kPlanSameGun = 1.5f;  // a gun seen this close to one known is the same one

float planDist(float ax, float ay, float bx, float by) {
    return std::sqrt((ax - bx) * (ax - bx) + (ay - by) * (ay - by));
}

// Adds a spot, or freshens the gun that is known there.
void planNote(std::vector<WarSpot>& spots, const WarSpot& spot) {
    if (spot.kind == WarSpotKind::Gun) {
        for (WarSpot& s : spots) {
            if (s.kind == WarSpotKind::Gun && planDist(s.x, s.y, spot.x, spot.y) <= kPlanSameGun) {
                s.at = std::max(s.at, spot.at);
                s.weight = std::max(s.weight, spot.weight);
                return;
            }
        }
    }
    spots.push_back(spot);
}

}  // namespace

int CommanderSystem::tactics(const std::string& faction) const {
    const Def* def = state_.planning ? defs_.find("Factions", faction) : nullptr;
    return def != nullptr ? static_cast<int>(def->integer("tactics", 0)) : 0;
}

int CommanderSystem::raidMinOf(const std::string& faction) const {
    return tactics(faction) >= 1 ? std::min(rules_.smallRaidMin, rules_.raidMin) : rules_.raidMin;
}

int CommanderSystem::groupMinOf(const Army& army) const {
    return army.started < rules_.raidMin ? std::min(rules_.smallGroupMin, rules_.groupMin) : rules_.groupMin;
}

const WarMemory* CommanderSystem::memory(const std::string& faction) const {
    if (tactics(faction) < 1) {
        return nullptr;
    }
    for (const WarMemory& m : state_.memories) {
        if (m.faction == faction) {
            return &m;
        }
    }
    return nullptr;
}

float CommanderSystem::spotWorth(const WarSpot& spot) const {
    const float days = static_cast<float>(time_.seconds - spot.at) / static_cast<float>(kSecondsPerDay);
    return spot.weight * std::clamp(1.0f - days / std::max(0.1f, rules_.spotDays), 0.0f, 1.0f);
}

float CommanderSystem::danger(const std::string& faction, CellPos entry, CellPos target) const {
    const WarMemory* known = memory(faction);
    if (known == nullptr || known->spots.empty()) {
        return 0.0f;
    }
    const float ax = static_cast<float>(entry.x) + 0.5f;
    const float ay = static_cast<float>(entry.y) + 0.5f;
    const float bx = static_cast<float>(target.x) + 0.5f;
    const float by = static_cast<float>(target.y) + 0.5f;
    const float length = planDist(ax, ay, bx, by);
    const int points = std::max(2, static_cast<int>(length / 6.0f));
    float cost = 0.0f;
    for (const WarSpot& s : known->spots) {
        const float worth = spotWorth(s);
        if (worth <= 0.0f) {
            continue;
        }
        const float reach = s.kind == WarSpotKind::Gun ? rules_.gunReach : rules_.fallenReach;
        // The share of the last stretch (as long as the gun's cover is wide) that it covers.
        int covered = 0;
        int counted = 0;
        for (int i = 0; i <= points; ++i) {
            const float t = static_cast<float>(i) / static_cast<float>(points);
            if ((1.0f - t) * length > 2.0f * rules_.gunReach) {
                continue;
            }
            ++counted;
            covered += planDist(ax + (bx - ax) * t, ay + (by - ay) * t, s.x, s.y) <= reach ? 1 : 0;
        }
        const float share = static_cast<float>(covered) / static_cast<float>(std::max(1, counted));
        cost += worth * share * (s.kind == WarSpotKind::Gun ? rules_.gunCost : rules_.fallenCost);
    }
    return cost;
}

float CommanderSystem::strategyFactor(const std::string& faction, RaidStrategyId strategy) const {
    const WarMemory* known = memory(faction);
    if (known == nullptr || known->beaten == 0) {
        return 1.0f;
    }
    const RaidStrategy way = static_cast<RaidStrategy>(strategy);
    const float more = 1.0f + 0.5f * static_cast<float>(std::min(known->beaten, 4));
    switch (known->lesson) {
        case WarLesson::Guns:  // out of the guns' reach, through a wall they don't cover, or in behind them
            return way == RaidStrategy::Siege || way == RaidStrategy::Sappers || way == RaidStrategy::DropPods ? more
                   : way == RaidStrategy::Assault                                                             ? 1.0f / more
                                                                                                              : 1.0f;
        case WarLesson::People:  // too many of them: draw them out, or take something and go
            return way == RaidStrategy::Siege || way == RaidStrategy::Thieves || way == RaidStrategy::Kidnappers ? more : 1.0f;
        case WarLesson::Vanished: return way == RaidStrategy::Siege || way == RaidStrategy::DropPods ? more : 1.0f;
        case WarLesson::None: break;
    }
    return 1.0f;
}

RaidNotes* CommanderSystem::notesOf(uint32_t raid) {
    for (RaidNotes& n : state_.notes) {
        if (n.raid == raid) {
            return &n;
        }
    }
    return nullptr;
}

// What a raid's people see goes in its notes; a raid that is over leaves its lesson.
void CommanderSystem::watchRaids() {
    if (!state_.planning) {
        state_.notes.clear();
        return;
    }
    const entt::registry& reg = things_.registry();
    for (const Squad& squad : raids_.state().squads) {
        RaidNotes* notes = notesOf(squad.id);
        if (notes == nullptr) {
            // Friends' groups and people only walking home have nothing to learn.
            if (tactics(squad.faction) < 1 || fighters_.alliedWithPlayer(squad.side) || squad.state == SquadState::Rout) {
                continue;
            }
            RaidNotes fresh;
            fresh.raid = squad.id;
            fresh.faction = squad.faction;
            fresh.scouts = squad.strategy == RaidStrategy::Scouts;
            fresh.entry = squad.entry;
            fresh.target = squad.target;
            const auto at = std::lower_bound(state_.notes.begin(), state_.notes.end(), squad.id,
                                             [](const RaidNotes& n, uint32_t id) { return n.raid < id; });
            notes = &*state_.notes.insert(at, std::move(fresh));
        }
        notes->started = squad.started;
        notes->done = notes->done || squad.mission.stage == MissionStage::Done;
        std::vector<Entity> guns;
        std::vector<Entity> people;
        for (const Entity m : squad.members) {
            const Fighter* f = reg.valid(m) ? reg.try_get<Fighter>(m) : nullptr;
            if (f == nullptr || !reg.all_of<Position>(m)) {
                continue;
            }
            const Position& p = reg.get<Position>(m);
            if (health_.incapacitated(m)) {
                const auto at = std::lower_bound(notes->fallen.begin(), notes->fallen.end(), m);
                if (at == notes->fallen.end() || *at != m) {
                    notes->fallen.insert(at, m);
                    planNote(notes->spots, WarSpot{WarSpotKind::Fallen, p.x, p.y, 1.0f, time_.seconds});
                }
                continue;
            }
            for (const KnownEnemy& k : f->known) {
                if (!things_.spawned(k.pawn)) {
                    continue;
                }
                if (reg.all_of<Turret>(k.pawn)) {
                    planNote(notes->spots, WarSpot{WarSpotKind::Gun, k.x, k.y, 1.0f, time_.seconds});
                    guns.push_back(k.pawn);
                } else if (!health_.incapacitated(k.pawn)) {
                    people.push_back(k.pawn);
                }
            }
        }
        const auto count = [](std::vector<Entity>& list) {
            std::sort(list.begin(), list.end());
            return static_cast<int>(std::unique(list.begin(), list.end()) - list.begin());
        };
        notes->guns = std::max(notes->guns, count(guns));
        notes->people = std::max(notes->people, count(people));
    }
    // Over: nobody of it is left standing on the map.
    for (size_t i = 0; i < state_.notes.size();) {
        const uint32_t id = state_.notes[i].raid;
        const bool here = std::any_of(raids_.state().squads.begin(), raids_.state().squads.end(), [&](const Squad& s) { return s.id == id; });
        if (here) {
            ++i;
            continue;
        }
        const RaidNotes notes = state_.notes[i];
        state_.notes.erase(state_.notes.begin() + static_cast<std::ptrdiff_t>(i));
        const auto at = std::lower_bound(state_.memories.begin(), state_.memories.end(), notes.faction,
                                         [](const WarMemory& m, const std::string& name) { return m.faction < name; });
        WarMemory& known = at != state_.memories.end() && at->faction == notes.faction ? *at : *state_.memories.insert(at, [&] {
            WarMemory fresh;
            fresh.faction = notes.faction;
            return fresh;
        }());
        if (notes.scouts) {
            continue;  // told already, or lost
        }
        ++known.raids;
        known.lastRaid = time_.seconds;
        if (notes.done) {
            known.beaten = 0;
            known.lesson = WarLesson::None;
        } else {
            ++known.beaten;
            known.lesson = !notes.told ? WarLesson::Vanished : 2 * notes.guns >= notes.people && notes.guns > 0 ? WarLesson::Guns : WarLesson::People;
            if (!notes.told) {
                // All they know is which way those went who never came back.
                const float mx = 0.4f * static_cast<float>(notes.entry.x) + 0.6f * static_cast<float>(notes.target.x);
                const float my = 0.4f * static_cast<float>(notes.entry.y) + 0.6f * static_cast<float>(notes.target.y);
                planNote(known.spots, WarSpot{WarSpotKind::Fallen, mx, my, 0.5f * static_cast<float>(notes.started), time_.seconds});
            }
        }
    }
}

void CommanderSystem::learn(const RaidNotes& notes, bool scouts) {
    const auto at = std::lower_bound(state_.memories.begin(), state_.memories.end(), notes.faction,
                                     [](const WarMemory& m, const std::string& name) { return m.faction < name; });
    WarMemory& known = at != state_.memories.end() && at->faction == notes.faction ? *at : *state_.memories.insert(at, [&] {
        WarMemory fresh;
        fresh.faction = notes.faction;
        return fresh;
    }());
    known.people = notes.people > 0 || scouts ? notes.people : known.people;
    if (scouts) {
        known.scoutedAt = time_.seconds;
    }
    for (const WarSpot& s : notes.spots) {
        planNote(known.spots, s);
    }
    known.spots.erase(std::remove_if(known.spots.begin(), known.spots.end(), [&](const WarSpot& s) { return spotWorth(s) <= 0.0f; }),
                      known.spots.end());
    if (known.spots.size() > kWarSpots) {
        std::stable_sort(known.spots.begin(), known.spots.end(), [](const WarSpot& a, const WarSpot& b) { return a.at > b.at; });
        known.spots.resize(kWarSpots);
    }
}

void CommanderSystem::reported(uint32_t raid, bool scouts) {
    RaidNotes* notes = notesOf(raid);
    if (notes == nullptr || notes->told) {
        return;  // the first one home tells it
    }
    notes->told = true;
    learn(*notes, scouts);
}

void CommanderSystem::lookAround(uint32_t raid, Entity watcher) {
    const entt::registry& reg = things_.registry();
    RaidNotes* notes = notesOf(raid);
    if (notes == nullptr || !reg.valid(watcher) || !reg.all_of<Position>(watcher)) {
        return;
    }
    const Position& at = reg.get<Position>(watcher);
    int people = 0;
    std::vector<std::pair<Entity, WarSpot>> seen;
    const auto sees = [&](const Position& pos) {
        return pos.level == at.level && planDist(pos.x, pos.y, at.x, at.y) <= rules_.seeRange &&
               map_.cover().lineOfSight(Viewpoint{at.x, at.y, at.level, Stance::Standing}, Viewpoint{pos.x, pos.y, pos.level, Stance::Standing});
    };
    for (const auto [e, thing, pos] : reg.view<const Thing, const Position>().each()) {
        if (thing.category == ThingCategory::Pawn && fighters_.factionOf(e) == kPlayerFaction && things_.spawned(e) && !health_.incapacitated(e) &&
            !reg.all_of<Animal>(e) && sees(pos)) {
            ++people;
        }
    }
    for (const auto [e, turret, pos] : reg.view<const Turret, const Position>().each()) {
        (void)turret;
        if (things_.spawned(e) && !reg.all_of<Rigged>(e) && !reg.all_of<ConstructionSite>(e) && sees(pos)) {
            seen.emplace_back(e, WarSpot{WarSpotKind::Gun, pos.x, pos.y, 1.0f, time_.seconds});
        }
    }
    std::sort(seen.begin(), seen.end(), [](const auto& a, const auto& b) { return a.first < b.first; });
    for (const auto& [e, spot] : seen) {
        planNote(notes->spots, spot);
    }
    notes->guns = std::max(notes->guns, static_cast<int>(seen.size()));
    notes->people = std::max(notes->people, people);
}

// ---- Coming again from another side ------------------------------------------------------------------------------------

bool CommanderSystem::regroup(Army& army, float against) {
    const float lost = static_cast<float>(army.started - able_) / static_cast<float>(std::max(1, army.started));
    if (!state_.planning || army.raid == 0 || army.tries >= rules_.regroups || lost > rules_.regroupLost ||
        against > rules_.regroupRatio * static_cast<float>(able_)) {
        return false;
    }
    std::string faction;
    for (const Squad& s : raids_.state().squads) {
        faction = s.id == army.raid ? s.faction : faction;
    }
    if (tactics(faction) < 1) {
        return false;
    }
    ++army.tries;
    ++stats_.regrouped;
    army.phase = ArmyPhase::Withdraw;
    army.phaseSince = now();
    army.beaten = 0;
    say(army, "breaking off to try another side", army.objective);
    for (size_t i = 0; i < army.groups.size(); ++i) {
        give(army, i, ArmyTask::Regroup, static_cast<uint8_t>(SquadGoal::FallBack),
             CellPos{static_cast<int>(std::floor(army.rallyX)), static_cast<int>(std::floor(army.rallyY)), army.objective.level});
    }
    return true;
}

void CommanderSystem::thinkRegroup(Army& army) {
    const bool back = std::all_of(army.groups.begin(), army.groups.end(), [&](const ArmyGroup& g) {
        const CommandSquad* s = squads_.find(g.squad);
        return s == nullptr || s->goal != SquadGoal::FallBack;
    });
    const int64_t waited = now() - army.phaseSince;
    if (!(back && waited >= steps(rules_.regroupSeconds)) && waited < steps(6.0f * rules_.regroupSeconds)) {
        return;
    }
    // What this attack ran into counts from now on, for itself as for the next raid.
    for (const RaidNotes& n : state_.notes) {
        if (n.raid == army.raid) {
            learn(n, false);
        }
    }
    army.phase = ArmyPhase::FormUp;
    army.phaseSince = now();
    army.contactAt = 0;
    army.probed = true;
    CellPos from;
    for (size_t i = 0; i < army.groups.size(); ++i) {
        if (i < looks_.size() && looks_[i].lead != kNoEntity) {
            from = cellOf(things_.registry().get<Position>(looks_[i].lead));
            break;
        }
    }
    const int old = army.groups.empty() ? 0 : army.groups.front().bearing;
    int bearing = chooseBearing(army, from);
    if (std::abs(bearing - old) < 4) {
        bearing = old > 0 ? old - 6 : old + 6;  // not into the same guns again
    }
    for (size_t i = 0; i < army.groups.size(); ++i) {
        ArmyGroup& g = army.groups[i];
        const int beside = i == 0 ? 0 : i % 2 == 1 ? 3 : -3;
        g.job = i == 0 ? ArmyJob::Main : g.job == ArmyJob::Reserve ? ArmyJob::Reserve : ArmyJob::Flank;
        g.bearing = std::clamp(bearing + beside, -11, 11);
        g.at = kArmyNoBearing;
        if (g.job == ArmyJob::Reserve) {
            holdBack(army, i);
        } else {
            march(army, i);
        }
    }
    say(army, "coming again from another side", army.objective);
}

}  // namespace colony
