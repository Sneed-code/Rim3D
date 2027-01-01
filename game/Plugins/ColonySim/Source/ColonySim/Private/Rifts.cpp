// The void rift, and what climbs out of it: docs/design/void-rift.md.
#include "ColonySim/Rifts.h"

#include "ColonySim/ClimbOut.h"
#include "ColonySim/Clock.h"
#include "ColonySim/Colonist.h"
#include "ColonySim/Combat.h"
#include "ColonySim/Fighters.h"
#include "ColonySim/Hash.h"
#include "ColonySim/Haunts.h"
#include "ColonySim/Health.h"
#include "ColonySim/Map.h"
#include "ColonySim/Narrator.h"
#include "ColonySim/Raids.h"
#include "ColonySim/Random.h"
#include "ColonySim/Regions.h"
#include "ColonySim/SpawnWish.h"
#include "ColonySim/Things.h"

#include <algorithm>
#include <cmath>
#include <utility>

namespace colony {

namespace {

constexpr int kRiftSpreads = 15;         // steps between looks at which doors are open
constexpr float kRiftClear = 1.3f;       // metres of clear ground round the hole
constexpr float kRiftLevel = 1.1f;       // the most the ground may rise and fall in it
constexpr float kRiftHolds = 0.58f;      // from this share of a climb on it has hold of the ground: hurt, it lies there instead of falling in
constexpr int kRiftFallFaster = 3;       // and it falls this much faster than it climbed
constexpr float kRiftWish = 14.0f;       // metres round the place the player pointed at that room is looked for
constexpr float kRiftTau = 6.2831853f;

int riftSteps(const Def& def, const char* path, double seconds) {
    return std::max(1, static_cast<int>(std::lround(def.number(path, seconds) * static_cast<double>(kStepsPerRealSecondAt1x))));
}

float riftMiddle(int v) { return static_cast<float>(v) + 0.5f; }

int riftCell(float v) { return static_cast<int>(std::floor(v)); }

}  // namespace

void spreadOpen(const Map& map, float x, float y, int level, float radius, int half, std::vector<uint8_t>& cells) {
    const int wide = 2 * half + 1;
    const int mx = riftCell(x);
    const int my = riftCell(y);
    cells.assign(static_cast<size_t>(wide * wide), 0);
    const auto closed = [&](int cx, int cy) {
        const CellPos c{cx, cy, level};
        return !map.inBounds(c) || (level == 0 && map.terrain(c) == Terrain::Rock) || (map.passage(c) == Passage::Door ? map.obstacleDm(c) > 0 : map.obstacleDm(c) >= 200);
    };
    std::vector<int> open{half * wide + half};
    cells[static_cast<size_t>(open[0])] = 1;
    const float reach = radius + 0.75f;
    for (size_t i = 0; i < open.size(); ++i) {
        const int ix = open[i] % wide;
        const int iy = open[i] / wide;
        for (const auto& way : {std::pair<int, int>{1, 0}, {-1, 0}, {0, 1}, {0, -1}}) {
            const int nx = ix + way.first;
            const int ny = iy + way.second;
            if (nx < 0 || ny < 0 || nx >= wide || ny >= wide || cells[static_cast<size_t>(ny * wide + nx)] != 0) {
                continue;
            }
            const int cx = mx + nx - half;
            const int cy = my + ny - half;
            const float dx = riftMiddle(cx) - x;
            const float dy = riftMiddle(cy) - y;
            if (dx * dx + dy * dy > reach * reach || closed(cx, cy)) {
                continue;
            }
            cells[static_cast<size_t>(ny * wide + nx)] = 1;
            open.push_back(ny * wide + nx);
        }
    }
}

int Rift::half() const { return static_cast<int>(std::ceil(reach)) + 1; }

bool Rift::holds(int cx, int cy) const {
    const int h = half();
    const int wide = 2 * h + 1;
    const int ix = cx - riftCell(x) + h;
    const int iy = cy - riftCell(y) + h;
    return ix >= 0 && iy >= 0 && ix < wide && iy < wide && cells.size() == static_cast<size_t>(wide * wide) && cells[static_cast<size_t>(iy * wide + ix)] != 0;
}

RiftSystem::RiftSystem(Things& things, Map& map, HealthSystem& health, FighterSystem& fighters, RaidSystem& raids, CombatSystem& combat, HauntSystem& haunts,
                       const DefDatabase& defs, const GameTime& time, uint64_t seed)
    : things_(things), map_(map), health_(health), fighters_(fighters), raids_(raids), combat_(combat), haunts_(haunts), defs_(defs), time_(time), seed_(seed) {
    readNumbers(defs);
}

void RiftSystem::readNumbers(const TunedDefs& defs) {
    specs_.clear();
    for (const DefId id : defs.idsOfKind("Rifts")) {
        const Def& def = defs.get(id);
        RiftSpec s;
        s.name = def.defName();
        s.hole = static_cast<float>(def.number("holeM", 2.0));
        s.reach = static_cast<float>(def.number("reachM", 7.5));
        s.opens = riftSteps(def, "opensSeconds", 2.2);
        s.lasts = riftSteps(def, "lastsSeconds", 60.0);
        s.shuts = riftSteps(def, "shutsSeconds", 2.0);
        s.every = riftSteps(def, "everySeconds", 4.0);
        s.climb = riftSteps(def, "climbSeconds", 2.2);
        s.rise = riftSteps(def, "riseSeconds", 3.2);
        s.atOnce = std::max(1, static_cast<int>(def.number("atOnce", 2.0)));
        s.slow = static_cast<float>(def.number("slow", 0.75));
        for (size_t i = 0; i < 3 && def.count("light") == 3; ++i) {
            s.light[i] = static_cast<float>(def.numberAt("light", i, 1.0));
        }
        for (const std::string& who : def.keys("monsters")) {
            const std::string at = "monsters." + who + ".";
            RiftSpec::Comer c;
            c.thing = defs.idOf("Things", who);
            if (!c.thing.valid()) {
                continue;
            }
            c.weight = static_cast<float>(def.number((at + "weight").c_str(), 1.0));
            c.points = static_cast<float>(def.number((at + "points").c_str(), defs.get(c.thing).number("race.combatPower", 100.0)));
            c.back = static_cast<float>(def.number((at + "backM").c_str(), 1.0));
            c.floats = def.flag((at + "floats").c_str());
            s.comers.push_back(c);
        }
        specs_.push_back(std::move(s));
    }
}

const RiftSpec* RiftSystem::spec(const std::string& def) const {
    for (const RiftSpec& s : specs_) {
        if (s.name == def) {
            return &s;
        }
    }
    return nullptr;
}

float RiftSystem::openness(const Rift& rift) const {
    const RiftSpec* s = spec(rift.def);
    if (s == nullptr) {
        return 0.0f;
    }
    const auto ease = [](float t) { return t * t * (3.0f - 2.0f * t); };
    const float up = ease(std::clamp(static_cast<float>(rift.age) / static_cast<float>(s->opens), 0.0f, 1.0f));
    return rift.shutAt < 0 ? up : up * (1.0f - ease(std::clamp(static_cast<float>(rift.age - rift.shutAt) / static_cast<float>(s->shuts), 0.0f, 1.0f)));
}

// A hole that wide needs clear, fairly level ground, with nothing standing on it.
bool RiftSystem::room(float x, float y, int level, float hole) const {
    const float r = hole + kRiftClear;
    const int reach = static_cast<int>(std::ceil(r));
    if (std::any_of(rifts_.begin(), rifts_.end(), [&](const Rift& o) { return o.level == level && std::hypot(o.x - x, o.y - y) < r + o.hole; })) {
        return false;  // two don't run into one another
    }
    float low = 1.0e9f;
    float high = -1.0e9f;
    for (int dy = -reach; dy <= reach; ++dy) {
        for (int dx = -reach; dx <= reach; ++dx) {
            const CellPos c{riftCell(x) + dx, riftCell(y) + dy, level};
            if (std::hypot(riftMiddle(c.x) - x, riftMiddle(c.y) - y) > r) {
                continue;
            }
            if (!map_.inBounds(c) || !map_.walkable(c) || map_.obstacleDm(c) != 0 || map_.hasTrunk(c) || map_.buildingAt(c) != kNoEntity ||
                map_.waterDepthAt(riftMiddle(c.x), riftMiddle(c.y)) > 0.05f) {
                return false;
            }
            const float h = map_.heightAt(riftMiddle(c.x), riftMiddle(c.y), level);
            low = std::min(low, h);
            high = std::max(high, h);
        }
    }
    return high - low <= kRiftLevel;
}

// Somewhere between `least` and `most` metres from `near` that has room and a way there on foot, never on top of anybody.
bool RiftSystem::place(CellPos near, float hole, float least, float most, uint64_t pick, CellPos& out) const {
    const entt::registry& reg = things_.registry();
    std::vector<std::pair<float, float>> people;
    for (const auto [pawn, colonist, pos] : reg.view<const Colonist, const Position>().each()) {
        (void)colonist;
        if (pos.level == near.level) {
            people.emplace_back(pos.x, pos.y);
        }
    }
    const int m = static_cast<int>(most);
    std::vector<std::pair<uint64_t, CellPos>> spots;
    for (int dy = -m; dy <= m; dy += least > 0.0f ? 2 : 1) {
        for (int dx = -m; dx <= m; dx += least > 0.0f ? 2 : 1) {
            const CellPos c{near.x + dx, near.y + dy, near.level};
            const float d = std::hypot(static_cast<float>(dx), static_cast<float>(dy));
            if (d > most || !map_.inBounds(c) || !map_.walkable(c) || map_.obstacleDm(c) != 0) {
                continue;
            }
            if (least > 0.0f && std::any_of(people.begin(), people.end(), [&](const std::pair<float, float>& p) {
                    return std::hypot(p.first - riftMiddle(c.x), p.second - riftMiddle(c.y)) < least;
                })) {
                continue;
            }
            // Pointed at: the nearest. Else any, in an order of its own.
            const uint64_t order = least > 0.0f ? splitMix64(pick ^ (static_cast<uint64_t>(c.x) << 24) ^ static_cast<uint64_t>(c.y)) : static_cast<uint64_t>(d * 1000.0f);
            spots.emplace_back(order, c);
        }
    }
    std::stable_sort(spots.begin(), spots.end(), [](const auto& a, const auto& b) { return a.first < b.first; });
    for (const auto& [order, c] : spots) {
        (void)order;
        if (room(riftMiddle(c.x), riftMiddle(c.y), c.level, hole) && (least <= 0.0f || map_.regions().canReach(c, near))) {
            out = c;
            return true;
        }
    }
    return false;
}

uint32_t RiftSystem::open(const std::string& def, float x, float y, int level, Entity caster, FactionId side, const Wish& wish, std::string& why) {
    const RiftSpec* s = spec(def);
    if (s == nullptr || s->comers.empty() || !std::isfinite(x + y)) {
        why = "the defs have no such rift";
        return 0;
    }
    const float hole = wish.hole > 0.0f ? wish.hole : s->hole;
    if (!map_.inBounds(CellPos{riftCell(x), riftCell(y), level}) || !room(x, y, level, hole)) {
        why = "there is no room for it there";
        return 0;
    }
    Rift r;
    r.id = next_++;
    r.def = def;
    r.caster = caster;
    r.side = side;
    r.x = x;
    r.y = y;
    r.z = map_.heightAt(x, y, level);
    r.level = level;
    r.hole = hole;
    r.reach = s->reach * hole / std::max(0.1f, s->hole);
    r.lasts = wish.seconds > 0.0f ? std::max(s->opens, static_cast<int>(wish.seconds * static_cast<float>(kStepsPerRealSecondAt1x))) : s->lasts;
    r.points = wish.points > 0.0f ? wish.points : 1.0f;  // one comes whatever it costs
    for (const DefId id : wish.monsters) {
        if (id.valid()) {
            r.only.push_back(defs_.get(id).defName());
        }
    }
    r.next = s->opens;
    spread(r);
    rifts_.push_back(std::move(r));
    return rifts_.back().id;
}

void RiftSystem::shut(uint32_t id) {
    for (Rift& r : rifts_) {
        if (r.id == id && r.shutAt < 0) {
            r.points = 0.0f;
            r.lasts = std::min(r.lasts, r.age);
        }
    }
}

void RiftSystem::spread(Rift& rift) const { spreadOpen(map_, rift.x, rift.y, rift.level, rift.reach, rift.half(), rift.cells); }

bool RiftSystem::come(const Def& incident, IncidentFiring& f) {
    const std::string def = incident.text("rift.def");
    const RiftSpec* s = spec(def);
    if (s == nullptr) {
        f.error = "the defs have no such rift";
        return false;
    }
    const float least = static_cast<float>(incident.number("rift.minPoints", 0.0));
    if (!f.forced && f.points < least) {
        f.error = "the colony is too small to be worth its while";
        return false;
    }
    const entt::registry& reg = things_.registry();
    std::vector<std::pair<float, float>> people;
    for (const auto [pawn, colonist, pos] : reg.view<const Colonist, const Position>().each()) {
        (void)colonist;
        if (pos.level == 0 && fighters_.factionOf(pawn) == kPlayerFaction) {
            people.emplace_back(pos.x, pos.y);
        }
    }
    const SpawnWish* wish = raids_.wish();
    const bool pointed = wish != nullptr && wish->hasCell && map_.inBounds(wish->cell);
    if (people.empty() && !pointed) {
        f.error = "nobody is outside for it to come for";
        return false;
    }
    std::sort(people.begin(), people.end());
    CellPos at;
    if (pointed) {
        if (!place(CellPos{wish->cell.x, wish->cell.y, 0}, s->hole, 0.0f, kRiftWish, 0, at)) {
            f.error = "there is no room for it there";
            return false;
        }
    } else {
        const uint64_t pick = splitMix64(seed_ ^ 0x72696674ULL ^ static_cast<uint64_t>(time_.seconds));
        const auto& [px, py] = people[pick % people.size()];
        if (!place(CellPos{riftCell(px), riftCell(py), 0}, s->hole, static_cast<float>(incident.number("rift.nearestM", 16.0)),
                   static_cast<float>(incident.number("rift.furthestM", 42.0)), pick, at)) {
            f.error = "there is no open ground near the colony for it";
            return false;
        }
    }
    Wish w;
    w.points = std::max(f.points, least);
    if (open(def, riftMiddle(at.x), riftMiddle(at.y), 0, kNoEntity, raids_.factionId(incident.text("faction")), w, f.error) == 0) {
        return false;
    }
    f.text = incident.text("text");
    f.hasCell = true;
    f.cell = at;
    return true;
}

// The next one starts to climb. False when nothing it could still pay for is left; true too while there is no way out for it now.
bool RiftSystem::sendOne(Rift& rift, const RiftSpec& s) {
    std::vector<const RiftSpec::Comer*> can;
    float all = 0.0f;
    const RiftSpec::Comer* cheapest = nullptr;
    std::vector<RiftSpec::Comer> asked;  // some the def doesn't have
    std::vector<DefId> only;
    for (const std::string& name : rift.only) {
        const DefId id = defs_.idOf("Things", name);
        if (!id.valid()) {
            continue;
        }
        only.push_back(id);
        if (std::none_of(s.comers.begin(), s.comers.end(), [&](const RiftSpec::Comer& c) { return c.thing == id; })) {
            RiftSpec::Comer c;
            c.thing = id;
            c.points = static_cast<float>(defs_.get(c.thing).number("race.combatPower", 100.0));
            asked.push_back(c);
        }
    }
    const auto look = [&](const RiftSpec::Comer& c) {
        if (!only.empty() && std::find(only.begin(), only.end(), c.thing) == only.end()) {
            return;
        }
        if (cheapest == nullptr || c.points < cheapest->points) {
            cheapest = &c;
        }
        if (c.points <= rift.points && c.weight > 0.0f) {
            can.push_back(&c);
            all += c.weight;
        }
    };
    std::for_each(s.comers.begin(), s.comers.end(), look);
    std::for_each(asked.begin(), asked.end(), look);
    if (can.empty()) {
        if (rift.came > 0 || cheapest == nullptr) {
            return false;
        }
        can.push_back(cheapest);  // one at the least
        all = std::max(cheapest->weight, 0.001f);
    }
    uint64_t roll = splitMix64(seed_ ^ 0x636C696D62ULL ^ (static_cast<uint64_t>(rift.id) << 32) ^ static_cast<uint64_t>(rift.age));
    float at = static_cast<float>(roll % 100000u) * 1.0e-5f * all;
    const RiftSpec::Comer* who = can.back();
    for (const RiftSpec::Comer* c : can) {
        at -= c->weight;
        if (at < 0.0f) {
            who = c;
            break;
        }
    }
    entt::registry& reg = things_.registry();
    // The ways out that others aren't on, from the one it fancies round.
    std::vector<std::pair<float, float>> taken;
    for (const auto [e, c] : reg.view<const RiftClimber>().each()) {
        (void)e;
        if (c.rift == rift.id) {
            taken.emplace_back(c.dx, c.dy);
        }
    }
    const float away = rift.hole + std::max(0.0f, who->back) + 0.35f;
    roll = splitMix64(roll);
    for (int k = 0; k < 16; ++k) {
        const float a = kRiftTau * (static_cast<float>(roll % 1000u) * 0.001f + static_cast<float>((k * 5) % 16) / 16.0f);
        const float dx = std::cos(a);
        const float dy = std::sin(a);
        if (std::any_of(taken.begin(), taken.end(), [&](const std::pair<float, float>& t) { return t.first * dx + t.second * dy > 0.2f; })) {
            continue;
        }
        bool clear = true;
        for (float d = 0.0f; d <= away + 0.8f && clear; d += 0.5f) {
            const CellPos c{riftCell(rift.x + dx * d), riftCell(rift.y + dy * d), rift.level};
            clear = map_.inBounds(c) && map_.walkable(c) && map_.obstacleDm(c) == 0 && std::fabs(map_.heightAt(rift.x + dx * d, rift.y + dy * d, rift.level) - rift.z) < 1.4f;
        }
        const float sx = rift.x + dx * away;
        const float sy = rift.y + dy * away;
        if (!clear) {
            continue;
        }
        const Entity made = things_.spawn(who->thing, CellPos{riftCell(sx), riftCell(sy), rift.level});
        if (made == kNoEntity) {
            continue;
        }
        RiftClimber c;
        c.rift = rift.id;
        c.side = rift.side;
        c.floats = who->floats;
        c.steps = who->floats ? s.rise : s.climb;
        c.x = sx;
        c.y = sy;
        c.dx = dx;
        c.dy = dy;
        c.away = away;
        const float tall = std::max(0.4f, combat_.standsTall(made));
        c.way = who->floats ? away : away - std::max(0.0f, rift.hole - 0.5f * tall);
        c.depth = 1.5f * tall + 0.2f;
        reg.emplace_or_replace<RiftClimber>(made, c);
        reg.emplace_or_replace<Faction>(made, Faction{rift.side});
        if (Posture* posture = reg.try_get<Posture>(made)) {
            posture->facingX = dx;
            posture->facingY = dy;
        }
        const climb::Body b = climb::bodyAt(0.0f, c.floats);
        Position& pos = reg.get<Position>(made);
        pos.x = sx + dx * b.ahead * c.way;
        pos.y = sy + dy * b.ahead * c.way;
        rift.points = std::max(0.0f, rift.points - who->points);
        ++rift.came;
        return true;
    }
    return true;
}

void RiftSystem::climb() {
    entt::registry& reg = things_.registry();
    std::vector<Entity> all;
    for (const auto [e, c] : reg.view<const RiftClimber>().each()) {
        (void)c;
        all.push_back(e);
    }
    std::sort(all.begin(), all.end());
    for (const Entity e : all) {
        if (!things_.spawned(e) || !reg.all_of<Position>(e)) {
            reg.remove<RiftClimber>(e);
            continue;
        }
        RiftClimber& c = reg.get<RiftClimber>(e);
        const float share = static_cast<float>(c.step) / static_cast<float>(c.steps);
        if (!c.falls && health_.incapacitated(e)) {
            if (share >= kRiftHolds) {
                reg.remove<RiftClimber>(e);  // on the ground already: it lies where it fell
                continue;
            }
            c.falls = true;
        }
        c.step += c.falls ? -kRiftFallFaster : 1;
        if (c.falls && c.step <= 0) {
            raids_.leaveMap(e);
            continue;
        }
        const climb::Body b = climb::bodyAt(static_cast<float>(c.step) / static_cast<float>(c.steps), c.floats);
        Position& pos = reg.get<Position>(e);
        pos.x = c.x + c.dx * b.ahead * c.way;
        pos.y = c.y + c.dy * b.ahead * c.way;
        if (Posture* posture = reg.try_get<Posture>(e)) {
            posture->facingX = c.dx;
            posture->facingY = c.dy;
        }
        if (c.step >= c.steps) {
            const FactionId side = c.side;
            pos.x = c.x;
            pos.y = c.y;
            // At whoever is nearest of those it didn't come for.
            CellPos goal = cellOf(pos);
            float nearest = 1.0e9f;
            std::vector<std::pair<Entity, Position>> others;
            for (const auto [o, thing, at, health] : reg.view<const Thing, const Position, const Health>().each()) {
                if (o != e && thing.category == ThingCategory::Pawn && at.level == pos.level && !health.dead && !reg.any_of<RiftClimber>(o) && reg.any_of<Colonist, Fighter>(o) &&
                    fighters_.factionOf(o) != side) {
                    others.emplace_back(o, at);
                }
            }
            std::sort(others.begin(), others.end(), [](const auto& a, const auto& b1) { return a.first < b1.first; });
            for (const auto& [o, at] : others) {
                (void)o;
                const float d = std::hypot(at.x - pos.x, at.y - pos.y);
                if (d < nearest) {
                    nearest = d;
                    goal = cellOf(at);
                }
            }
            reg.remove<RiftClimber>(e);
            haunts_.rouse(e, side, goal);
            fighters_.replan(e);
        }
    }
}

void RiftSystem::step() {
    climb();
    if (rifts_.empty()) {
        return;
    }
    const entt::registry& reg = things_.registry();
    for (Rift& r : rifts_) {
        ++r.age;
        const RiftSpec* s = spec(r.def);
        if (s == nullptr) {
            continue;
        }
        if (r.age % kRiftSpreads == 0) {
            spread(r);
        }
        int climbing = 0;
        for (const auto [e, c] : reg.view<const RiftClimber>().each()) {
            (void)e;
            climbing += c.rift == r.id ? 1 : 0;
        }
        if (r.shutAt >= 0) {
            continue;
        }
        bool more = r.age < r.lasts;
        if (more && r.age >= r.next && climbing < s->atOnce) {
            more = sendOne(r, *s);
            r.next = r.age + s->every;
        }
        if (!more) {
            r.lasts = std::min(r.lasts, r.age);
            r.points = 0.0f;
            if (climbing == 0) {
                r.shutAt = r.age;
            }
        }
    }
    std::erase_if(rifts_, [&](const Rift& r) {
        const RiftSpec* s = spec(r.def);
        return s == nullptr || (r.shutAt >= 0 && r.age - r.shutAt >= s->shuts);
    });
}

float RiftSystem::shareOf(Entity e) const {
    const entt::registry& reg = things_.registry();
    const RiftClimber* c = reg.valid(e) ? reg.try_get<RiftClimber>(e) : nullptr;
    return c == nullptr ? -1.0f : std::clamp(static_cast<float>(c->step) / static_cast<float>(c->steps), 0.0f, 1.0f);
}

float RiftSystem::liftOf(Entity e) const {
    const float share = shareOf(e);
    if (share < 0.0f) {
        return 0.0f;
    }
    const RiftClimber& c = things_.registry().get<RiftClimber>(e);
    return climb::bodyAt(share, c.floats).rise * c.depth;
}

float RiftSystem::moveFactor(Entity pawn) const {
    const entt::registry& reg = things_.registry();
    if (rifts_.empty() || !reg.valid(pawn) || !reg.all_of<Position>(pawn)) {
        return 1.0f;
    }
    const Position& at = reg.get<Position>(pawn);
    float slow = 1.0f;
    for (const Rift& r : rifts_) {
        const RiftSpec* s = spec(r.def);
        if (s == nullptr || at.level != r.level || !r.holds(riftCell(at.x), riftCell(at.y)) || fighters_.sideOf(pawn) == r.side) {
            continue;
        }
        const float far = r.reach * 0.85f * openness(r);
        if (std::hypot(at.x - r.x, at.y - r.y) < far) {
            slow = std::min(slow, s->slow);
        }
    }
    return slow;
}

void RiftSystem::restore(const Saved& saved) {
    rifts_ = saved.rifts;
    next_ = std::max<uint32_t>(1, saved.next);
}

void RiftSystem::hashThing(Entity e, StateHasher& h) const {
    if (const RiftClimber* c = things_.registry().try_get<RiftClimber>(e)) {
        h.add(c->rift);
        h.add(c->side);
        h.add(c->step);
        h.add(c->falls);
        h.add(c->x);
        h.add(c->y);
    }
}

void RiftSystem::hashState(StateHasher& h) const {
    h.add(next_);
    for (const Rift& r : rifts_) {
        h.add(r.id);
        h.add(r.x);
        h.add(r.y);
        h.add(r.hole);
        h.add(r.points);
        h.add(r.age);
        h.add(r.next);
        h.add(r.came);
        h.add(r.shutAt);
        h.add(r.lasts);
    }
}

}  // namespace colony
