#include "ColonySim/LairLife.h"

#include "ColonySim/Animals.h"
#include "ColonySim/Clock.h"
#include "ColonySim/Combat.h"
#include "ColonySim/Colonist.h"
#include "ColonySim/Cover.h"
#include "ColonySim/Defs.h"
#include "ColonySim/Fighters.h"
#include "ColonySim/Hash.h"
#include "ColonySim/Health.h"
#include "ColonySim/Loot.h"
#include "ColonySim/Map.h"
#include "ColonySim/Monsters.h"
#include "ColonySim/Movement.h"
#include "ColonySim/Random.h"
#include "ColonySim/Regions.h"
#include "ColonySim/Things.h"

#include <algorithm>
#include <cmath>
#include <utility>

// Who lives in the great insect lair (docs/design/insect-lair.md "Who lives there").

namespace colony {

namespace {

constexpr float kLairHomeRange = 9.0f;    // metres from a mound beyond which a calm insect walks back
constexpr int kLairGuardEvery = 2;        // seconds between two looks of its insects
constexpr int64_t kLairCallEvery = 45;    // seconds between two calls of the queen
constexpr float kLairQueenCall = 70.0f;   // metres her call carries

}  // namespace

LairSystem::LairSystem(Things& things, Map& map, HealthSystem& health, FighterSystem& fighters, AnimalSystem& animals,
                       MonsterSystem& monsters, LootSystem& loot, const DefDatabase& defs, const GameTime& time, Rng& rng)
    : things_(things), map_(map), health_(health), fighters_(fighters), animals_(animals), monsters_(monsters), loot_(loot),
      defs_(defs), time_(time), rng_(rng), rules_(LairRules::read(defs)) {
    const auto read = [&](const std::vector<std::string>& names, std::vector<DefId>& out) {
        for (const std::string& name : names) {
            if (const DefId id = defs.idOf("Things", name); id.valid()) {
                out.push_back(id);
            }
        }
    };
    read(rules_.guards, guards_);
    read(rules_.tenders, tenders_);
    read(rules_.sleepers, sleepers_);
    queenDef_ = defs.idOf("Things", rules_.queen);
    record_ = defs.idOf("Rules", "LairRules");
}

bool LairSystem::there() const {
    return map_.hasDeepLevel();
}

bool LairSystem::owns(Entity insect) const {
    return insect != kNoEntity && (insect == state_.queen || std::binary_search(state_.brood.begin(), state_.brood.end(), insect));
}

bool LairSystem::up(Entity e) const {
    return things_.spawned(e) && !health_.incapacitated(e);
}

int LairSystem::nestsAtStart() const {
    const std::vector<LairProp>& props = map_.lair().props();
    return static_cast<int>(std::count_if(props.begin(), props.end(), [](const LairProp& p) { return p.kind == LairPropKind::Mound; }));
}

int LairSystem::nestsLeft() const {
    if (!there()) {
        return 0;
    }
    if (!state_.filled) {
        return nestsAtStart();
    }
    int left = 0;
    for (const Entity hive : monsters_.hives()) {
        left += things_.registry().get<Position>(hive).level == Map::kDeepLevel ? 1 : 0;
    }
    return left;
}

SiteStatus LairSystem::status() const {
    SiteStatus out;
    out.key = kKey;
    out.kind = "InsectLair";
    out.mapExists = there();
    if (!there()) {
        return out;
    }
    const CellPos hole = map_.lair().entrance();
    out.x = static_cast<float>(hole.x) + 0.5f;
    out.y = static_cast<float>(hole.y) + 0.5f;
    out.radiusM = map_.lair().holeRadius();
    out.found = state_.found;
    out.entered = state_.entered;
    out.cleared = state_.cleared;
    out.manned = state_.filled;
    return out;
}

void LairSystem::say(const std::string& text, int kind) {
    if (events_ == nullptr) {
        return;
    }
    Event e;
    e.type = EventType::Letter;
    e.def = record_;
    e.message = text;
    e.count = kind;
    e.cell = map_.lair().entrance();
    events_->push_back(std::move(e));
}

void LairSystem::tell(EventType type) {
    if (events_ == nullptr) {
        return;
    }
    Event e;
    e.type = type;
    e.def = record_;
    e.cell = map_.lair().entrance();
    e.message = kKey;
    events_->push_back(std::move(e));
}

// The colony's own, on their feet, with how far each has to go to the hole.
std::vector<LairSystem::Person> LairSystem::people() const {
    std::vector<Person> out;
    const entt::registry& reg = things_.registry();
    const CellPos hole = map_.lair().entrance();
    for (const auto [e, colonist, pos] : reg.view<const Colonist, const Position>().each()) {
        (void)colonist;
        if (fighters_.factionOf(e) == kPlayerFaction && up(e)) {
            const float d = map_.apart(pos.x, pos.y, pos.level, static_cast<float>(hole.x) + 0.5f, static_cast<float>(hole.y) + 0.5f, 0);
            out.push_back(Person{e, pos.x, pos.y, pos.level, d});
        }
    }
    std::sort(out.begin(), out.end(), [](const Person& a, const Person& b) { return a.pawn < b.pawn; });
    return out;
}

// One insect of a kind in a chamber, on a free cell of it.
float LairSystem::reachOf(DefId kind) const {
    if (kind == queenDef_) {
        return rules_.queenBodyM;
    }
    const double size = defs_.get(kind).number("race.baseBodySize", 1.0);
    return size < 0.5 ? 0.6f : size < 1.3 ? 1.5f : 2.1f;
}

Entity LairSystem::hatch(DefId kind, const LairRoom& room) {
    const float mine = kind == queenDef_ ? 2.0f : reachOf(kind);
    const auto clearOfBodies = [this, mine](CellPos c) {
        for (const auto [e, mover, pos] : things_.registry().view<const Mover, const Position>().each()) {
            (void)mover;
            const Thing* thing = things_.registry().try_get<Thing>(e);
            const float space = e == state_.queen ? rules_.queenBodyM : mine + (thing != nullptr && things_.registry().all_of<Animal>(e) ? reachOf(thing->def) : 0.6f);
            if (pos.level == c.level && std::hypot(pos.x - static_cast<float>(c.x) - 0.5f, pos.y - static_cast<float>(c.y) - 0.5f) < space) {
                return false;
            }
        }
        return true;
    };
    for (int tries = 0; tries < 60; ++tries) {
        // The queen lies in the middle of her hall.
        const float spread = kind == queenDef_ ? 0.01f * static_cast<float>(tries) : 0.85f;
        const float along = rng_.range(-spread, spread) * room.rx;
        const float across = rng_.range(-spread, spread) * room.ry;
        const CellPos c{static_cast<int>(std::floor(room.x + room.ux * along - room.uy * across)),
                        static_cast<int>(std::floor(room.y + room.uy * along + room.ux * across)), Map::kDeepLevel};
        // Clear all round: they are big, and nobody hatches inside a neighbour.
        bool free = map_.inBounds(c);
        const int round = std::max(1, static_cast<int>(mine));
        for (int dy = -round; dy <= round && free; ++dy) {
            for (int dx = -round; dx <= round && free; ++dx) {
                const CellPos n{c.x + dx, c.y + dy, c.level};
                free = map_.inBounds(n) && map_.walkable(n);
            }
        }
        if (!free || !clearOfBodies(c)) {
            continue;
        }
        const Entity e = things_.spawn(kind, c);
        if (e != kNoEntity) {
            if (Animal* a = things_.registry().try_get<Animal>(e)) {
                a->staysUntil = time_.seconds + kSecondsPerDay;
            }
            // Each looks its own way; the queen lies along her hall, her face to the way in.
            if (Posture* posture = things_.registry().try_get<Posture>(e)) {
                float fx = rng_.range(-1.0f, 1.0f);
                float fy = rng_.range(-1.0f, 1.0f);
                if (kind == queenDef_) {
                    fx = room.ux;
                    fy = room.uy;
                    for (const LairTunnel& t : map_.lair().tunnels()) {
                        if (t.main && !t.path.empty()) {
                            const auto& end = t.path.back();
                            const float side = (end[0] - room.x) * room.ux + (end[1] - room.y) * room.uy;
                            if (std::hypot(end[0] - room.x, end[1] - room.y) < room.rx + 4.0f) {
                                fx = side < 0.0f ? -room.ux : room.ux;
                                fy = side < 0.0f ? -room.uy : room.uy;
                            }
                        }
                    }
                }
                const float len = std::hypot(fx, fy);
                if (len > 0.01f) {
                    posture->facingX = fx / len;
                    posture->facingY = fy / len;
                }
            }
        }
        return e;
    }
    return kNoEntity;
}

void LairSystem::fill() {
    if (state_.filled || !there()) {
        return;
    }
    state_.filled = true;
    const InsectLair& lair = map_.lair();
    for (const LairProp& p : lair.props()) {
        const CellPos c{static_cast<int>(std::floor(p.x)), static_cast<int>(std::floor(p.y)), Map::kDeepLevel};
        if (p.kind == LairPropKind::Mound) {
            monsters_.spawnHive(c, false);
        }
    }
    Rng loot = loot_.rngFor(0x4C414952ULL, 0);
    for (const LairProp& p : lair.props()) {
        if (p.kind != LairPropKind::Loot) {
            continue;
        }
        const bool hers = p.room == lair.queenRoom().id;
        const CellPos c{static_cast<int>(std::floor(p.x)), static_cast<int>(std::floor(p.y)), Map::kDeepLevel};
        for (const Entity item : loot_.drop(loot_.roll(hers ? rules_.loot : rules_.deadLoot, 0.0f, loot), c)) {
            things_.registry().emplace_or_replace<Forbidden>(item);  // nobody goes down there to tidy up by themselves
        }
    }
    if (queenDef_.valid()) {
        state_.queen = hatch(queenDef_, lair.queenRoom());
    }
    // Its insects: chamber by chamber round the lair, each kind of chamber with its own.
    float left = points_ ? points_() : 0.0f;
    left = left > 0.0f ? left : rules_.points;
    state_.points = left;
    static constexpr LairRoomKind kRound[] = {LairRoomKind::Gate,  LairRoomKind::Brood,  LairRoomKind::Den,    LairRoomKind::Queen,
                                              LairRoomKind::Brood, LairRoomKind::Larder, LairRoomKind::Pocket, LairRoomKind::Den,
                                              LairRoomKind::Brood, LairRoomKind::Midden, LairRoomKind::Nursery, LairRoomKind::Queen};
    int turns[8] = {};
    for (int i = 0; i < rules_.insectsMost * 2; ++i) {
        const int made = static_cast<int>(state_.brood.size());
        if (made >= rules_.insectsMost || (left <= 0.0f && made >= rules_.insectsMin)) {
            break;
        }
        const LairRoomKind want = kRound[static_cast<size_t>(i) % std::size(kRound)];
        std::vector<const LairRoom*> rooms;
        for (const LairRoom& r : lair.rooms()) {
            if (r.kind == want) {
                rooms.push_back(&r);
            }
        }
        const std::vector<DefId>& kinds = want == LairRoomKind::Gate || want == LairRoomKind::Queen ? guards_ : want == LairRoomKind::Den ? sleepers_ : tenders_;
        if (rooms.empty() || kinds.empty()) {
            continue;
        }
        const LairRoom& room = *rooms[static_cast<size_t>(turns[static_cast<size_t>(want)]++) % rooms.size()];
        const DefId kind = kinds[rng_.below(static_cast<uint32_t>(kinds.size()))];
        if (const Entity e = hatch(kind, room); e != kNoEntity) {
            state_.brood.push_back(e);
            left -= static_cast<float>(defs_.get(kind).number("race.combatPower", 50.0));
        }
    }
    std::sort(state_.brood.begin(), state_.brood.end());
    state_.garrison = static_cast<int>(state_.brood.size());
    state_.nextHatch = time_.seconds + static_cast<int64_t>(rules_.hatchSeconds);
}

void LairSystem::goHome(Entity e, const std::vector<Entity>& mounds) {
    const entt::registry& reg = things_.registry();
    const Position& pos = reg.get<Position>(e);
    const LairRoom& hall = map_.lair().queenRoom();
    CellPos home{static_cast<int>(std::floor(hall.x)), static_cast<int>(std::floor(hall.y)), Map::kDeepLevel};
    float best = 1.0e9f;
    for (const Entity m : mounds) {
        const Position& p = reg.get<Position>(m);
        const float d = map_.apart(pos.x, pos.y, pos.level, p.x, p.y, p.level);
        if (d < best) {
            best = d;
            home = cellOf(p);
        }
    }
    if (best > kLairHomeRange) {
        animals_.walkBack(e, home);
    }
}

// Every insect of the nest within her call is out for blood.
void LairSystem::callNest(const std::vector<Person>& people, Entity target) {
    const entt::registry& reg = things_.registry();
    if (state_.queen == kNoEntity || !things_.spawned(state_.queen)) {
        return;
    }
    const Position at = reg.get<Position>(state_.queen);
    if (target == kNoEntity) {
        float best = 1.0e9f;
        for (const Person& p : people) {
            const float d = std::hypot(p.x - at.x, p.y - at.y);
            if (p.level == at.level && d < best) {
                best = d;
                target = p.pawn;
            }
        }
    }
    if (target == kNoEntity) {
        return;
    }
    int out = 0;
    for (const Entity e : state_.brood) {
        if (!up(e)) {
            continue;
        }
        const Position& p = reg.get<Position>(e);
        const Animal& a = reg.get<Animal>(e);
        if (p.level == at.level && std::hypot(p.x - at.x, p.y - at.y) <= kLairQueenCall && (a.temper != AnimalTemper::Manhunter || a.enemy == kNoEntity)) {
            out += animals_.enrage(e, AnimalTemper::Manhunter, target) ? 1 : 0;
        }
    }
    state_.nextCall = time_.seconds + kLairCallEvery;
    if (out > 0 && events_ != nullptr) {
        Event ev;
        ev.type = EventType::MoundNews;
        ev.thing = state_.queen;
        ev.def = queenDef_;
        ev.cell = cellOf(at);
        ev.message = "queencall";
        ev.count = out;
        events_->push_back(std::move(ev));
    }
}

// They guard the place they are in: an insect goes for whoever it sees or feels near it, and those beside it come along. One
// that has followed somebody far enough out of the hole gives up and goes home. RimWorld's hive defence, by chamber.
void LairSystem::guard(const std::vector<Person>& people) {
    entt::registry& reg = things_.registry();
    std::vector<Entity> mounds;
    for (const Entity hive : monsters_.hives()) {
        if (reg.get<Position>(hive).level == Map::kDeepLevel) {
            mounds.push_back(hive);
        }
    }
    const LairRoom& hall = map_.lair().queenRoom();
    bool seen = false;  // the queen sees somebody in her hall
    std::vector<std::pair<Entity, Entity>> woken;  // insect, target
    // In its place, or not far outside: whom it goes for, and whom it lets go of. By one rule: a beetle out at the mouth went for
    // somebody too far out, let go, and went for them again every few seconds, and the colony's alarm with it, all night (soak).
    const auto itsBusiness = [&](const Person& p) { return p.level == Map::kDeepLevel || p.toHole <= rules_.outsideM; };
    const auto look = [&](Entity e) {
        if (!up(e)) {
            return;
        }
        Animal& a = reg.get<Animal>(e);
        const Position& pos = reg.get<Position>(e);
        const bool queen = e == state_.queen;
        a.staysUntil = time_.seconds + kSecondsPerDay;
        // She is too heavy to walk about: she keeps to the middle of her hall and strikes at who comes near it.
        const float strayed = queen ? std::hypot(pos.x - hall.x, pos.y - hall.y) : 0.0f;
        const auto inHerReach = [&](const Person& p) { return std::hypot(p.x - hall.x, p.y - hall.y) <= rules_.queenReachM; };
        if (a.temper == AnimalTemper::Manhunter) {
            bool keep = false;
            for (const Person& p : people) {
                const bool hers = !queen || (p.level == Map::kDeepLevel && inHerReach(p) && strayed <= rules_.queenLeashM);
                keep = keep || (itsBusiness(p) && hers && (p.pawn == a.enemy || a.enemy == kNoEntity));
            }
            if (!keep) {
                a.temperUntil = time_.seconds;  // it calms down at its next think
            }
            return;
        }
        Entity target = kNoEntity;
        float best = rules_.noticeM;
        for (const Person& p : people) {
            if (p.level != pos.level || !itsBusiness(p)) {
                continue;
            }
            const float d = std::hypot(p.x - pos.x, p.y - pos.y);
            if (d >= best) {
                continue;
            }
            if (d <= rules_.feelM || map_.cover().lineOfSight(Viewpoint{pos.x, pos.y, pos.level, Stance::Standing}, Viewpoint{p.x, p.y, p.level, Stance::Standing})) {
                seen = seen || queen;
                if (queen && (!inHerReach(p) || strayed > 1.0f + 0.5f * rules_.queenLeashM)) {
                    continue;
                }
                target = p.pawn;
                best = d;
            }
        }
        if (target == kNoEntity && queen) {
            if (strayed > 1.0f && a.temper == AnimalTemper::Calm && !animals_.onErrand(e)) {
                animals_.walkBack(e, CellPos{static_cast<int>(std::floor(hall.x)), static_cast<int>(std::floor(hall.y)), Map::kDeepLevel});
            } else if (strayed <= 1.0f && a.mode == AnimalMode::Idle) {
                a.nextThink = std::max(a.nextThink, time_.seconds + 30);  // no strolling
            }
            return;
        }
        if (target != kNoEntity) {
            woken.emplace_back(e, target);
        } else if (a.temper == AnimalTemper::Calm && !animals_.onErrand(e)) {
            goHome(e, mounds);
        }
    };
    for (const Entity e : state_.brood) {
        look(e);
    }
    if (state_.queen != kNoEntity) {
        look(state_.queen);
    }
    for (const auto& [e, target] : woken) {
        animals_.enrage(e, AnimalTemper::Manhunter, target);
        const Position at = reg.get<Position>(e);
        for (const Entity other : state_.brood) {
            if (other == e || !up(other)) {
                continue;
            }
            const Position& p = reg.get<Position>(other);
            if (reg.get<Animal>(other).temper == AnimalTemper::Calm && p.level == at.level && std::hypot(p.x - at.x, p.y - at.y) <= rules_.callM) {
                animals_.enrage(other, AnimalTemper::Manhunter, target);
            }
        }
    }
    if (seen && time_.seconds >= state_.nextCall) {
        callNest(people, kNoEntity);
    }
}

// The queen's brood: quick while somebody is down there, slow while nobody is, never more than there were.
void LairSystem::hatchStep(const std::vector<Person>& people) {
    if (state_.cleared || tenders_.empty() || time_.seconds < state_.nextHatch) {
        return;
    }
    const bool visited = std::any_of(people.begin(), people.end(), [](const Person& p) { return p.level == Map::kDeepLevel; });
    state_.nextHatch = time_.seconds + static_cast<int64_t>(visited ? rules_.hatchSeconds : rules_.regrowDays * static_cast<double>(kSecondsPerDay));
    if (static_cast<int>(state_.brood.size()) >= state_.garrison || !up(state_.queen)) {
        return;
    }
    // From a brood chamber that still has a mound, else from beside her.
    std::vector<const LairRoom*> rooms;
    for (const Entity hive : monsters_.hives()) {
        const Position& p = things_.registry().get<Position>(hive);
        const int room = p.level == Map::kDeepLevel ? map_.lair().roomAt(p.x, p.y) : -1;
        if (room >= 0) {
            rooms.push_back(&map_.lair().rooms()[static_cast<size_t>(room)]);
        }
    }
    const LairRoom& from = rooms.empty() ? map_.lair().queenRoom() : *rooms[rng_.below(static_cast<uint32_t>(rooms.size()))];
    const Entity e = hatch(tenders_[rng_.below(static_cast<uint32_t>(tenders_.size()))], from);
    if (e != kNoEntity) {
        state_.brood.insert(std::upper_bound(state_.brood.begin(), state_.brood.end(), e), e);
    }
}

void LairSystem::step(const std::vector<Event>& events, size_t from) {
    if (!there()) {
        return;
    }
    // Whoever was thrown or pushed across the mouth is on the other level now.
    entt::registry& reg = things_.registry();
    for (const auto [e, mover, pos] : reg.view<const Mover, Position>().each()) {
        (void)e;
        (void)mover;
        pos.level = map_.levelStanding(pos.x, pos.y, pos.level);
    }
    bool hurt = false;
    Entity by = kNoEntity;
    const size_t count = events.size();
    for (size_t i = from; i < count && state_.queen != kNoEntity; ++i) {
        const Event& ev = events[i];
        if (ev.type == EventType::PawnInjured && ev.thing == state_.queen) {
            hurt = true;
            const Animal* a = reg.valid(state_.queen) ? reg.try_get<Animal>(state_.queen) : nullptr;
            by = a != nullptr && reg.valid(a->enemy) ? a->enemy : kNoEntity;
        }
    }
    if (!time_.tick && !hurt) {  // by the calendar, once a second at most
        return;
    }
    const std::vector<Person> crowd = people();
    if (hurt && time_.seconds >= state_.nextCall) {
        callNest(crowd, by);
    }
    if (!time_.tick) {
        return;
    }
    float nearest = 1.0e9f;
    bool inside = false;
    for (const Person& p : crowd) {
        nearest = std::min(nearest, p.toHole);
        inside = inside || p.level == Map::kDeepLevel;
    }
    if (!state_.filled && (inside || nearest <= rules_.wakeM)) {
        fill();
    }
    if (!state_.found && (inside || nearest <= rules_.foundM)) {
        state_.found = true;
        say("The ground has fallen in here. A hole wide enough to swallow a house goes down into the dark, its sides scraped by "
            "hundreds of claws. Warm air comes up out of it, and something down there clicks. This is no cave: it is a nest, and a big one. "
            "Every nest has a queen.", 1);
    }
    if (!state_.entered && inside) {
        state_.entered = true;
        tell(EventType::SiteEntered);
    }
    if (!state_.filled) {
        return;
    }
    // The fallen.
    std::erase_if(state_.brood, [&](Entity e) {
        const Health* h = things_.spawned(e) ? reg.try_get<Health>(e) : nullptr;
        return h == nullptr || h->dead;
    });
    if (!state_.cleared && queenDef_.valid()) {
        const Health* h = things_.spawned(state_.queen) ? reg.try_get<Health>(state_.queen) : nullptr;
        if (h == nullptr || h->dead) {
            state_.cleared = true;
            state_.queen = kNoEntity;
            tell(EventType::SiteCleared);
            say("The queen of the nest is dead. No more will hatch down there: what is left of her brood is all there is.", 0);
        }
    }
    if (time_.seconds % kLairGuardEvery == 0 && (inside || nearest <= rules_.wakeM + rules_.outsideM || time_.seconds % 60 == 0)) {
        guard(crowd);
    }
    hatchStep(crowd);
}

bool LairSystem::restore(LairState state, std::string& error) {
    const entt::registry& reg = things_.registry();
    const bool good = (state.queen == kNoEntity || reg.valid(state.queen)) && std::isfinite(state.points) && state.garrison >= 0 &&
                      std::all_of(state.brood.begin(), state.brood.end(), [&](Entity e) { return reg.valid(e); }) &&
                      std::is_sorted(state.brood.begin(), state.brood.end());
    if (!good || (state.filled && !there())) {
        error = "the save file has a bad insect lair";
        return false;
    }
    state_ = std::move(state);
    return true;
}

void LairSystem::hashState(StateHasher& h) const {
    // Nothing to say: nothing added, so the hashes of games without one stay as they were.
    if (state_ == LairState{}) {
        return;
    }
    h.add((state_.found ? 1 : 0) + (state_.entered ? 2 : 0) + (state_.filled ? 4 : 0) + (state_.cleared ? 8 : 0));
    h.add(entt::to_integral(state_.queen));
    h.add(state_.garrison);
    h.add(state_.nextHatch);
    h.add(state_.nextCall);
    for (const Entity e : state_.brood) {
        h.add(entt::to_integral(e));
    }
}

}  // namespace colony
