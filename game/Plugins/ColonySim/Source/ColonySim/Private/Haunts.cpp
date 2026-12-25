// Monsters that come by themselves, at night: docs/design/haunts.md.
#include "ColonySim/Haunts.h"

#include "ColonySim/Animals.h"
#include "ColonySim/Clock.h"
#include "ColonySim/Colonist.h"
#include "ColonySim/Defs.h"
#include "ColonySim/Fighters.h"
#include "ColonySim/Health.h"
#include "ColonySim/Hunter.h"
#include "ColonySim/Map.h"
#include "ColonySim/Movement.h"
#include "ColonySim/Narrator.h"
#include "ColonySim/Raids.h"
#include "ColonySim/Random.h"
#include "ColonySim/Regions.h"
#include "ColonySim/SpawnWish.h"
#include "ColonySim/Things.h"

#include <algorithm>
#include <cmath>
#include <string>
#include <utility>
#include <vector>

namespace colony {

namespace {

// All ours: RimWorld has no such visitors.
constexpr int64_t kHauntEvery = 30;        // game seconds between looks
constexpr float kHauntWaterReach = 140.0f;  // metres from the colony water is looked for
constexpr float kHauntWaterClear = 22.0f;  // metres from every colonist it comes up
constexpr float kHauntStands = 0.25f;      // metres of water it can lie hidden in
constexpr float kHauntHome = 1.6f;         // metres from the place it was going back to

float hauntMiddle(int v) {
    return static_cast<float>(v) + 0.5f;
}

std::vector<std::pair<float, float>> hauntPeople(const entt::registry& reg, const FighterSystem& fighters) {
    std::vector<std::pair<float, float>> out;
    for (const auto [pawn, colonist, pos] : reg.view<const Colonist, const Position>().each()) {
        (void)colonist;
        if (pos.level == 0 && fighters.factionOf(pawn) == kPlayerFaction) {
            out.emplace_back(pos.x, pos.y);
        }
    }
    std::sort(out.begin(), out.end());
    return out;
}

}  // namespace

HauntSystem::HauntSystem(Things& things, Map& map, HealthSystem& health, FighterSystem& fighters, RaidSystem& raids, const DefDatabase& defs,
                         const GameTime& time, uint64_t seed)
    : things_(things), map_(map), health_(health), fighters_(fighters), raids_(raids), defs_(defs), time_(time), seed_(seed) {}

bool HauntSystem::awake(const Def& monster, int hour) {
    if (monster.count("race.haunt.hours") < 2) {
        return true;
    }
    const int from = static_cast<int>(monster.numberAt("race.haunt.hours", 0, 0.0));
    const int to = static_cast<int>(monster.numberAt("race.haunt.hours", 1, 24.0));
    return from <= to ? hour >= from && hour < to : hour >= from || hour < to;
}

bool HauntSystem::waterNear(CellPos at, float reach, float clear, uint64_t pick, CellPos& out) const {
    const std::vector<std::pair<float, float>> people = hauntPeople(things_.registry(), fighters_);
    const int r = static_cast<int>(reach);
    std::vector<std::pair<float, CellPos>> spots;
    for (int dy = -r; dy <= r; dy += 2) {
        for (int dx = -r; dx <= r; dx += 2) {
            const CellPos c{at.x + dx, at.y + dy, 0};
            const float d = std::hypot(static_cast<float>(dx), static_cast<float>(dy));
            if (d > reach || !map_.inBounds(c) || !map_.walkable(c) || map_.obstacleDm(c) != 0 ||
                map_.waterDepthAt(hauntMiddle(c.x), hauntMiddle(c.y)) < kHauntStands || !map_.regions().canReach(c, at)) {
                continue;
            }
            const bool near = std::any_of(people.begin(), people.end(), [&](const std::pair<float, float>& p) {
                return std::hypot(p.first - hauntMiddle(c.x), p.second - hauntMiddle(c.y)) < clear;
            });
            if (!near) {
                spots.emplace_back(d, c);
            }
        }
    }
    if (spots.empty()) {
        return false;
    }
    std::stable_sort(spots.begin(), spots.end(), [](const auto& a, const auto& b) { return a.first < b.first; });
    // Not always the same bank: one of the nearest twenty or so.
    out = spots[pick % std::min<size_t>(spots.size(), pick == 0 ? 1 : 24)].second;
    return true;
}

bool HauntSystem::edge(CellPos to, uint64_t pick, int side, CellPos& out) const {
    const int w = map_.width();
    const int h = map_.height();
    std::vector<CellPos> spots;
    for (int i = 0; i < 2 * (w + h); i += 3) {
        const int s = i < w ? 0 : i < w + h ? 1 : i < 2 * w + h ? 2 : 3;  // north, east, south, west
        const CellPos c = s == 0 ? CellPos{i, h - 2, 0} : s == 1 ? CellPos{w - 2, i - w, 0} : s == 2 ? CellPos{i - w - h, 1, 0} : CellPos{1, i - 2 * w - h, 0};
        if ((side < 0 || side == s) && map_.inBounds(c) && map_.walkable(c) && map_.obstacleDm(c) == 0 && map_.regions().canReach(c, to)) {
            spots.push_back(c);
        }
    }
    if (spots.empty()) {
        return false;
    }
    out = spots[pick % spots.size()];
    return true;
}

bool HauntSystem::come(const Def& incident, IncidentFiring& f) {
    const DefId id = defs_.idOf("Things", incident.text("haunt.thing"));
    if (!id.valid()) {
        f.error = "the defs have no such monster";
        return false;
    }
    const Def& monster = defs_.get(id);
    if (!f.forced && !awake(monster, time_.hourOfDay())) {
        f.error = "it only comes at night";
        return false;
    }
    const float least = static_cast<float>(incident.number("haunt.minPoints", 0.0));
    if (!f.forced && f.points < least) {
        f.error = "the colony is too small to be worth its while";
        return false;
    }
    entt::registry& reg = things_.registry();
    const std::vector<std::pair<float, float>> people = hauntPeople(reg, fighters_);
    if (people.empty()) {
        f.error = "nobody is outside for it to come for";
        return false;
    }
    float mx = 0.0f;
    float my = 0.0f;
    for (const auto& [x, y] : people) {
        mx += x / static_cast<float>(people.size());
        my += y / static_cast<float>(people.size());
    }
    // The one nearest the middle of them: somewhere it can surely walk to.
    const auto closest = std::min_element(people.begin(), people.end(), [&](const auto& a, const auto& b) {
        return std::hypot(a.first - mx, a.second - my) < std::hypot(b.first - mx, b.second - my);
    });
    const CellPos goal{static_cast<int>(closest->first), static_cast<int>(closest->second), 0};
    const uint64_t pick = splitMix64(seed_ ^ 0x6861756E74ULL ^ static_cast<uint64_t>(time_.seconds)) | 1u;
    const SpawnWish* wish = raids_.wish();
    CellPos from;
    bool found = false;
    if (wish != nullptr && wish->hasCell && map_.inBounds(wish->cell) && map_.walkable(wish->cell)) {
        from = wish->cell;
        found = true;
    } else if (monster.text("race.haunt.from") == "water") {
        found = waterNear(goal, kHauntWaterReach, kHauntWaterClear, pick, from);
    } else {
        found = edge(goal, pick, wish != nullptr ? wish->edge : -1, from);
    }
    if (!found) {
        f.error = monster.text("race.haunt.from") == "water" ? "there is no water near the colony for it to come out of" : "it finds no way in";
        return false;
    }
    const Entity made = things_.spawn(id, from);
    if (made == kNoEntity) {
        f.error = "there is no room for it";
        return false;
    }
    reg.emplace_or_replace<Faction>(made, Faction{raids_.factionId(incident.text("faction"))});
    Fighter& fighter = fighters_.enlist(made, "hunting");
    fighter.advances = true;
    fighter.hasGoal = true;
    fighter.goal = goal;
    Hunter hunter;
    hunter.aloneSince = std::max<int64_t>(1, time_.seconds);
    reg.emplace_or_replace<Hunter>(made, hunter);
    f.text = incident.text("text");
    f.hasCell = incident.flag("haunt.seen");  // some let themselves be seen coming
    f.cell = from;
    return true;
}

void HauntSystem::step() {
    if (time_.seconds % kHauntEvery != 0) {
        return;
    }
    entt::registry& reg = things_.registry();
    std::vector<Entity> all;
    for (const auto [e, thing, f] : reg.view<const Thing, const Fighter>().each()) {
        (void)f;
        if (thing.category == ThingCategory::Pawn && thing.def.valid() && !reg.any_of<Colonist, Animal, Raider>(e) && defs_.get(thing.def).has("race.haunt")) {
            all.push_back(e);
        }
    }
    std::sort(all.begin(), all.end());
    for (const Entity e : all) {
        if (!things_.spawned(e) || health_.incapacitated(e)) {
            continue;
        }
        const Def& def = defs_.get(reg.get<Thing>(e).def);
        const bool water = def.text("race.haunt.from") == "water";
        const Position& at = reg.get<Position>(e);
        Fighter& f = reg.get<Fighter>(e);
        if (f.mode == FightMode::Flee) {
            if (water && f.hasGoal && std::hypot(at.x - hauntMiddle(f.goal.x), at.y - hauntMiddle(f.goal.y)) <= kHauntHome) {
                raids_.leaveMap(e);  // under
            }
            continue;
        }
        const Hunter* hunter = reg.try_get<Hunter>(e);
        const int64_t here = hunter != nullptr ? time_.seconds - hunter->aloneSince : 0;
        if (awake(def, time_.hourOfDay()) || static_cast<double>(here) < def.number("race.hunter.aloneSeconds") * 30.0) {
            continue;
        }
        CellPos home;
        if (water && waterNear(cellOf(at), kHauntWaterReach, 0.0f, 0, home)) {
            f.mode = FightMode::Flee;
            f.hasGoal = true;
            f.goal = home;
            f.retreat = false;
            fighters_.replan(e);
        } else {
            (void)raids_.goHome(e);
        }
    }
}

}  // namespace colony
