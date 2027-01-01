// Monsters that come by themselves, at night: docs/design/haunts.md.
#include "ColonySim/Haunts.h"

#include "ColonySim/Animals.h"
#include "ColonySim/Clock.h"
#include "ColonySim/Colonist.h"
#include "ColonySim/Combat.h"
#include "ColonySim/Defs.h"
#include "ColonySim/Events.h"
#include "ColonySim/Fighters.h"
#include "ColonySim/Fire.h"
#include "ColonySim/Hash.h"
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
#include "ColonySim/Thrown.h"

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
constexpr float kHauntKept = 40.0f;        // metres from whoever called them up that the dead stay up (race.raises)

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

// Where the one nearest the middle of them stands: somewhere a monster can surely walk to.
CellPos hauntMidmost(const std::vector<std::pair<float, float>>& people) {
    float mx = 0.0f;
    float my = 0.0f;
    for (const auto& [x, y] : people) {
        mx += x / static_cast<float>(people.size());
        my += y / static_cast<float>(people.size());
    }
    const auto closest = std::min_element(people.begin(), people.end(), [&](const auto& a, const auto& b) {
        return std::hypot(a.first - mx, a.second - my) < std::hypot(b.first - mx, b.second - my);
    });
    return CellPos{static_cast<int>(closest->first), static_cast<int>(closest->second), 0};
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

bool HauntSystem::ready(const Def& incident) const {
    const Def* monster = defs_.find("Things", incident.text("haunt.thing"));
    if (monster == nullptr || !awake(*monster, time_.hourOfDay())) {
        return false;
    }
    const std::vector<std::pair<float, float>> people = hauntPeople(things_.registry(), fighters_);
    if (people.empty() || monster->has("race.ambush") || monster->text("race.haunt.from") != "water") {
        return !people.empty();
    }
    CellPos from;
    return waterNear(hauntMidmost(people), kHauntWaterReach, kHauntWaterClear, 1, from);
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
    const CellPos goal = hauntMidmost(people);
    const uint64_t pick = splitMix64(seed_ ^ 0x6861756E74ULL ^ static_cast<uint64_t>(time_.seconds)) | 1u;
    const SpawnWish* wish = raids_.wish();
    CellPos from;
    bool found = false;
    if (wish != nullptr && wish->hasCell && map_.inBounds(wish->cell) && map_.walkable(wish->cell)) {
        from = wish->cell;
        found = true;
    } else if (monster.has("race.ambush")) {
        found = waitingPlace(monster, goal, pick, from);
    } else if (monster.text("race.haunt.from") == "water") {
        found = waterNear(goal, kHauntWaterReach, kHauntWaterClear, pick, from);
    } else {
        found = edge(goal, pick, wish != nullptr ? wish->edge : -1, from);
    }
    if (!found) {
        f.error = monster.text("race.haunt.from") == "water" ? "there is no water near the colony for it to come out of" : "it finds no way in, or no place to wait";
        return false;
    }
    // Several come together: more of them the bigger the colony (`haunt.count`, `haunt.pointsEach`).
    int many = 1;
    if (incident.count("haunt.count") >= 2) {
        const int least1 = static_cast<int>(incident.numberAt("haunt.count", 0, 1.0));
        const int most = static_cast<int>(incident.numberAt("haunt.count", 1, 1.0));
        many = std::clamp(static_cast<int>(f.points / std::max(1.0f, static_cast<float>(incident.number("haunt.pointsEach", 150.0)))), least1, std::max(least1, most));
    }
    const FactionId side = raids_.factionId(incident.text("faction"));
    int came = 0;
    for (int ring = 0; ring <= 4 && came < many; ++ring) {
        for (int dy = -ring; dy <= ring && came < many; ++dy) {
            for (int dx = -ring; dx <= ring && came < many; ++dx) {
                const CellPos c{from.x + dx, from.y + dy, 0};
                if (std::max(std::abs(dx), std::abs(dy)) != ring || !map_.inBounds(c) || !map_.walkable(c) || (ring > 0 && !map_.regions().canReach(c, from))) {
                    continue;
                }
                const Entity made = things_.spawn(id, c);
                if (made == kNoEntity) {
                    continue;
                }
                ++came;
                if (monster.has("race.ambush")) {
                    Lurker lurker;
                    lurker.until = time_.seconds + static_cast<int64_t>(monster.number("race.ambush.days", 2.0) * static_cast<double>(kSecondsPerDay));
                    lurker.side = side;
                    reg.emplace_or_replace<Lurker>(made, lurker);
                    if (Posture* posture = reg.try_get<Posture>(made)) {  // it faces the way they will come
                        const float gx = hauntMiddle(goal.x) - hauntMiddle(c.x);
                        const float gy = hauntMiddle(goal.y) - hauntMiddle(c.y);
                        const float n = std::max(0.01f, std::hypot(gx, gy));
                        posture->facingX = gx / n;
                        posture->facingY = gy / n;
                    }
                } else {
                    rouse(made, side, goal);
                }
            }
        }
    }
    if (came == 0) {
        f.error = "there is no room for it";
        return false;
    }
    f.text = incident.text("text");
    f.hasCell = incident.flag("haunt.seen");  // some let themselves be seen coming
    f.cell = from;
    return true;
}

void HauntSystem::rouse(Entity made, FactionId side, CellPos goal) {
    entt::registry& reg = things_.registry();
    reg.emplace_or_replace<Faction>(made, Faction{side});
    Fighter& fighter = fighters_.enlist(made, "hunting");
    fighter.advances = true;
    fighter.hasGoal = true;
    fighter.goal = goal;
    Hunter hunter;
    hunter.aloneSince = std::max<int64_t>(1, time_.seconds);
    reg.emplace_or_replace<Hunter>(made, hunter);
}

bool HauntSystem::waitingPlace(const Def& monster, CellPos near, uint64_t pick, CellPos& out) const {
    const std::vector<std::pair<float, float>> people = hauntPeople(things_.registry(), fighters_);
    const bool trees = monster.text("race.ambush.where") == "trees";
    const int room = static_cast<int>(std::ceil(monster.number("race.ambush.room", 2.0)));
    const float least = static_cast<float>(monster.number("race.ambush.nearest", 24.0));
    const int most = static_cast<int>(monster.number("race.ambush.furthest", 60.0));
    std::vector<std::pair<float, CellPos>> spots;
    for (int dy = -most; dy <= most; dy += 3) {
        for (int dx = -most; dx <= most; dx += 3) {
            const CellPos c{near.x + dx, near.y + dy, 0};
            if (dx * dx + dy * dy > most * most || !map_.inBounds(c)) {
                continue;
            }
            const bool clear = std::none_of(people.begin(), people.end(), [&](const std::pair<float, float>& p) {
                return std::hypot(p.first - hauntMiddle(c.x), p.second - hauntMiddle(c.y)) < least;
            });
            if (!clear) {
                continue;
            }
            bool fits = true;
            float low = 1.0e9f;
            float high = -1.0e9f;
            int trunks = 0;
            const int look = trees ? 8 : room;
            for (int qy = -look; qy <= look && fits; ++qy) {
                for (int qx = -look; qx <= look && fits; ++qx) {
                    const CellPos q{c.x + qx, c.y + qy, 0};
                    if (!map_.inBounds(q)) {
                        fits = false;
                    } else if (std::max(std::abs(qx), std::abs(qy)) <= room) {
                        fits = map_.walkable(q) && map_.obstacleDm(q) == 0 && !map_.hasTrunk(q) && map_.roof(q) == Roof::None &&
                               map_.buildingAt(q) == kNoEntity && map_.waterDepthAt(hauntMiddle(q.x), hauntMiddle(q.y)) < 0.05f;
                        low = std::min(low, map_.groundHeight(q));
                        high = std::max(high, map_.groundHeight(q));
                    } else {
                        trunks += map_.hasTrunk(q) ? 1 : 0;
                    }
                }
            }
            if (!fits || high - low > 0.8f || !map_.regions().canReach(c, near)) {
                continue;
            }
            // Among trees, the thicker the better; in the open, on firm ground or else wherever is nearest their way out.
            const float d = std::hypot(static_cast<float>(dx), static_cast<float>(dy));
            const float worth = trees ? static_cast<float>(std::min(trunks, 9)) * 6.0f - 0.2f * d : (map_.firm(c) ? 60.0f : 0.0f) - d;
            if (!trees || trunks >= 2) {
                spots.emplace_back(-worth, c);
            }
        }
    }
    if (spots.empty()) {
        return false;
    }
    std::stable_sort(spots.begin(), spots.end(), [](const auto& a, const auto& b) { return a.first < b.first; });
    out = spots[pick % std::min<size_t>(spots.size(), 10)].second;
    return true;
}

bool HauntSystem::lurks(Entity e) const {
    return things_.registry().valid(e) && things_.registry().all_of<Lurker>(e);
}

void HauntSystem::wake(Entity e) {
    entt::registry& reg = things_.registry();
    if (!lurks(e) || !reg.all_of<Position>(e)) {
        return;
    }
    const FactionId side = reg.get<Lurker>(e).side;
    reg.remove<Lurker>(e);
    rouse(e, side, cellOf(reg.get<Position>(e)));
    fighters_.replan(e);
}

// Those that wait: whoever comes within `race.ambush.range` wakes one, and so does a wound.
void HauntSystem::lookAbout() {
    entt::registry& reg = things_.registry();
    std::vector<Entity> waiting;
    for (const auto [e, lurker] : reg.view<Lurker>().each()) {
        (void)lurker;
        waiting.push_back(e);
    }
    std::sort(waiting.begin(), waiting.end());
    for (const Entity e : waiting) {
        if (!things_.spawned(e) || !reg.all_of<Health, Position, Thing>(e) || reg.get<Health>(e).dead) {
            reg.remove<Lurker>(e);
            continue;
        }
        Lurker& lurker = reg.get<Lurker>(e);
        if (!reg.get<Health>(e).injuries.empty()) {
            wake(e);
            continue;
        }
        if (lurker.wakes != 0) {
            if (time_.seconds >= lurker.wakes) {
                wake(e);
            }
            continue;
        }
        const Def& def = defs_.get(reg.get<Thing>(e).def);
        const Position at = reg.get<Position>(e);
        const float range = static_cast<float>(def.number("race.ambush.range", 4.0));
        float nearest = 1.0e9f;
        for (const auto [other, thing, pos] : reg.view<const Thing, const Position>().each()) {
            // Anybody at all: a raider or a trader as soon as one of the colony. Animals know better than to come near.
            if (other != e && thing.category == ThingCategory::Pawn && pos.level == 0 && !reg.any_of<Animal, Lurker>(other) && things_.spawned(other) &&
                !health_.incapacitated(other) && fighters_.factionOf(other) != lurker.side) {
                nearest = std::min(nearest, std::hypot(pos.x - at.x, pos.y - at.y));
            }
        }
        if (nearest <= range) {
            lurker.wakes = time_.seconds + std::max<int64_t>(1, std::lround(def.number("race.ambush.seconds", 0.4) * static_cast<double>(kStepsPerRealSecondAt1x)));
        } else if (time_.seconds > lurker.until && nearest > 45.0f) {
            raids_.leaveMap(e);
        }
    }
}

void HauntSystem::hashThing(Entity e, StateHasher& h) const {
    if (const Lurker* lurker = things_.registry().try_get<Lurker>(e)) {
        h.add(lurker->until);
        h.add(lurker->wakes);
    }
}

// What comes apart when it is killed (`race.splits`, docs/design/dungeon-monsters.md): smaller ones get up out of what is
// left, on the same side and after the same people. The small one's own def has no `splits`, so it ends there.
void HauntSystem::comeApart(const std::vector<Event>& events, size_t from) {
    entt::registry& reg = things_.registry();
    for (size_t i = from; i < events.size(); ++i) {
        const Event& event = events[i];
        if (event.type != EventType::PawnDied || !reg.valid(event.thing) || !reg.all_of<Thing, Position, Faction>(event.thing) || !things_.spawned(event.thing)) {
            continue;
        }
        const Def& def = defs_.get(reg.get<Thing>(event.thing).def);
        if (!def.has("race.splits") || reg.all_of<Burning>(event.thing)) {  // fire leaves nothing to get up
            continue;
        }
        const DefId into = defs_.idOf("Things", def.text("race.splits.into"));
        const int least = static_cast<int>(def.numberAt("race.splits.count", 0, 2.0));
        const int most = std::max(least, static_cast<int>(def.numberAt("race.splits.count", 1, 2.0)));
        const FactionId side = reg.get<Faction>(event.thing).id;
        const Position at = reg.get<Position>(event.thing);
        if (!into.valid() || at.level != 0) {
            continue;
        }
        const CellPos middle = cellOf(at);
        const uint64_t pick = splitMix64(seed_ ^ 0x73706C6974ULL ^ static_cast<uint64_t>(time_.seconds) ^ (static_cast<uint64_t>(entt::to_integral(event.thing)) << 20));
        const int many = least + static_cast<int>(pick % static_cast<uint64_t>(most - least + 1));
        int came = 0;
        for (int n = 0; n < 9 && came < many; ++n) {
            const int q = n == 8 ? 8 : (n * 3 + static_cast<int>((pick >> 8) % 8)) % 8;  // round it, not side by side; the middle last
            constexpr int kDx[9] = {1, 1, 0, -1, -1, -1, 0, 1, 0};
            constexpr int kDy[9] = {0, 1, 1, 1, 0, -1, -1, -1, 0};
            const CellPos c{middle.x + kDx[q], middle.y + kDy[q], 0};
            if (!map_.inBounds(c) || !map_.walkable(c) || !map_.regions().canReach(c, middle)) {
                continue;
            }
            const Entity made = things_.spawn(into, c);
            if (made == kNoEntity) {
                continue;
            }
            ++came;
            rouse(made, side, middle);
        }
    }
}

// One that calls up the dead (`race.raises`, docs/design/undead.md): every `every` seconds, while somebody it is after is within
// `range` metres and fewer than `most` of its own are up round it, it stands and calls for `seconds`, and `count` of them get up out
// of the ground. When it calls follows from the clock and who it is, so nothing of it is saved.
int HauntSystem::calls(Entity e) const {
    const entt::registry& reg = things_.registry();
    if (!reg.valid(e) || !reg.all_of<Thing, Position, Faction, Fighter>(e) || !things_.spawned(e) || reg.all_of<Lurker>(e) || health_.incapacitated(e) ||
        reg.any_of<KnockedDown, Stunned, Held>(e)) {
        return -1;
    }
    const Def& def = defs_.get(reg.get<Thing>(e).def);
    if (!def.has("race.raises") || reg.get<Fighter>(e).mode == FightMode::Flee) {
        return -1;
    }
    const auto steps = [&def](const char* key, double other) { return std::max<int64_t>(2, std::llround(def.number(key, other) * static_cast<double>(kStepsPerRealSecondAt1x))); };
    const int64_t every = steps("race.raises.every", 28.0);
    const int64_t at = (time_.seconds + static_cast<int64_t>(splitMix64(entt::to_integral(e)) % static_cast<uint64_t>(every))) % every;
    if (at > steps("race.raises.seconds", 1.45)) {
        return -1;
    }
    const Position& here = reg.get<Position>(e);
    const FactionId side = reg.get<Faction>(e).id;
    const DefId into = defs_.idOf("Things", def.text("race.raises.into"));
    const float range = static_cast<float>(def.number("race.raises.range", 20.0));
    int mine = 0;
    bool wanted = false;
    for (const auto [other, thing, pos] : reg.view<const Thing, const Position>().each()) {
        if (other == e || thing.category != ThingCategory::Pawn || pos.level != here.level || !things_.spawned(other) || health_.incapacitated(other)) {
            continue;
        }
        const float d = std::hypot(pos.x - here.x, pos.y - here.y);
        if (thing.def == into && d < kHauntKept) {
            ++mine;
        } else if (!wanted && d <= range && !reg.any_of<Animal, Lurker>(other) && fighters_.factionOf(other) != side) {
            wanted = true;
        }
    }
    return into.valid() && here.level == 0 && wanted && mine < static_cast<int>(def.number("race.raises.most", 6.0)) ? static_cast<int>(at) : -1;
}

bool HauntSystem::raises(Entity e) const { return calls(e) >= 0; }

void HauntSystem::raiseDead() {
    entt::registry& reg = things_.registry();
    std::vector<Entity> callers;
    for (const auto [e, thing, f] : reg.view<const Thing, const Fighter>().each()) {
        (void)f;
        if (thing.category == ThingCategory::Pawn && thing.def.valid() && defs_.get(thing.def).has("race.raises")) {
            callers.push_back(e);
        }
    }
    std::sort(callers.begin(), callers.end());
    for (const Entity e : callers) {
        const Def& def = defs_.get(reg.get<Thing>(e).def);
        if (calls(e) != static_cast<int>(std::llround(def.number("race.raises.seconds", 1.45) * static_cast<double>(kStepsPerRealSecondAt1x)))) {
            continue;
        }
        const DefId into = defs_.idOf("Things", def.text("race.raises.into"));
        const Position at = reg.get<Position>(e);
        const FactionId side = reg.get<Faction>(e).id;
        const CellPos middle = cellOf(at);
        const uint64_t pick = splitMix64(seed_ ^ 0x7261697365ULL ^ static_cast<uint64_t>(time_.seconds) ^ (static_cast<uint64_t>(entt::to_integral(e)) << 20));
        const int least = static_cast<int>(def.numberAt("race.raises.count", 0, 2.0));
        const int most = std::max(least, static_cast<int>(def.numberAt("race.raises.count", 1, 3.0)));
        const int many = least + static_cast<int>(pick % static_cast<uint64_t>(most - least + 1));
        int came = 0;
        for (int n = 0; n < 24 && came < many; ++n) {  // all round it, two to four metres off
            const double turn = 2.399963 * n + static_cast<double>((pick >> 8) % 628) / 100.0;
            const double far = 2.2 + 0.09 * n;
            const CellPos c{static_cast<int>(std::floor(at.x + far * std::cos(turn))), static_cast<int>(std::floor(at.y + far * std::sin(turn))), 0};
            if (!map_.inBounds(c) || !map_.walkable(c) || map_.obstacleDm(c) != 0 || map_.waterDepthAt(hauntMiddle(c.x), hauntMiddle(c.y)) > 0.3f || !map_.regions().canReach(c, middle)) {
                continue;
            }
            const Entity made = things_.spawn(into, c);
            if (made == kNoEntity) {
                continue;
            }
            ++came;
            Lurker lurker;  // it lies there in pieces first
            lurker.until = time_.seconds + kSecondsPerDay;
            lurker.wakes = time_.seconds + 8 + static_cast<int64_t>((pick >> (n % 40)) % 14);
            lurker.side = side;
            reg.emplace_or_replace<Lurker>(made, lurker);
            if (Posture* posture = reg.try_get<Posture>(made)) {
                posture->facingX = static_cast<float>(std::cos(turn));
                posture->facingY = static_cast<float>(std::sin(turn));
            }
        }
    }
}

void HauntSystem::letGo(const std::vector<Event>& events, size_t from) {
    entt::registry& reg = things_.registry();
    for (size_t i = from; i < events.size(); ++i) {
        const Event event = events[i];
        if (event.type != EventType::PawnDied || !reg.valid(event.thing) || !reg.all_of<Thing, Position, Faction>(event.thing)) {
            continue;
        }
        const Def& def = defs_.get(reg.get<Thing>(event.thing).def);
        if (!def.flag("race.raises.held")) {
            continue;
        }
        const DefId into = defs_.idOf("Things", def.text("race.raises.into"));
        const Position at = reg.get<Position>(event.thing);
        const FactionId side = reg.get<Faction>(event.thing).id;
        std::vector<Entity> fall;
        bool another = false;  // somebody else still holds them up
        for (const auto [other, thing, pos] : reg.view<const Thing, const Position>().each()) {
            if (other == event.thing || thing.category != ThingCategory::Pawn || !things_.spawned(other) || health_.incapacitated(other) || std::hypot(pos.x - at.x, pos.y - at.y) >= kHauntKept) {
                continue;
            }
            const Lurker* waits = reg.try_get<Lurker>(other);
            if (thing.def == into && (waits != nullptr ? waits->wakes != 0 && waits->side == side : fighters_.factionOf(other) == side)) {
                fall.push_back(other);
            }
            another = another || (thing.def == reg.get<Thing>(event.thing).def && fighters_.factionOf(other) == side);
        }
        if (another) {
            continue;
        }
        std::sort(fall.begin(), fall.end());
        for (const Entity e : fall) {
            health_.kill(e, DeathCause::VitalPartLost);
        }
    }
}

void HauntSystem::step(const std::vector<Event>& events, size_t from) {
    comeApart(events, from);
    letGo(events, from);
    raiseDead();
    if (time_.seconds % 5 == 0) {
        lookAbout();
    }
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
