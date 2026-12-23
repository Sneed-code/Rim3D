#include "ColonySim/Nests.h"

#include "ColonySim/Animals.h"
#include "ColonySim/Clock.h"
#include "ColonySim/Colonist.h"
#include "ColonySim/Combat.h"
#include "ColonySim/Defs.h"
#include "ColonySim/Fighters.h"
#include "ColonySim/Hash.h"
#include "ColonySim/Health.h"
#include "ColonySim/Jobs.h"
#include "ColonySim/Map.h"
#include "ColonySim/Monsters.h"
#include "ColonySim/Prisoners.h"
#include "ColonySim/Random.h"
#include "ColonySim/Snapshot.h"
#include "ColonySim/Things.h"

#include <algorithm>
#include <cmath>
#include <utility>

namespace colony {

namespace {

constexpr int kNestCheckEvery = 30;       // seconds between looks at the mounds, as MonsterSystem's
constexpr int kNestRaidEvery = 15;        // seconds between orders to those sent at a mound
constexpr float kNestFightRange = 12.0f;  // one of them turns on an insect out to kill this near
constexpr float kNestForgotten = 0.02f;
constexpr int kNestMostInsects = 12;      // that come up at one drill

float nestDist(float ax, float ay, float bx, float by) {
    return std::hypot(ax - bx, ay - by);
}

template <typename T>
void nestDropGone(std::vector<Entity>& list, const T& keep) {
    list.erase(std::remove_if(list.begin(), list.end(), [&](Entity e) { return !keep(e); }), list.end());
}

bool nestHas(const std::vector<Entity>& list, Entity e) {
    return std::find(list.begin(), list.end(), e) != list.end();
}

}  // namespace

NestSystem::NestSystem(Things& things, Map& map, HealthSystem& health, FighterSystem& fighters, AnimalSystem& animals,
                       MonsterSystem& monsters, const DefDatabase& defs, const GameTime& time, Rng& rng)
    : things_(things), map_(map), health_(health), fighters_(fighters), animals_(animals), monsters_(monsters), defs_(defs), time_(time), rng_(rng) {
    hiveDef_ = defs.idOf("Things", "Hive");
    drillDefs_.assign(defs.size(), 0);
    for (const DefId id : defs.idsOfKind("Things")) {
        drillDefs_[id.value] = defs.get(id).text("deepWork.kind") == "drill" ? 1 : 0;
    }
    if (!hiveDef_.valid()) {
        return;
    }
    const Def& def = defs.get(hiveDef_);
    for (size_t i = 0; i < def.count("hive.insects"); ++i) {
        const DefId id = defs.idOf("Things", def.textAt("hive.insects", i));
        if (id.valid()) {
            insectDefs_.push_back(id);
        }
    }
    const auto read = [&](const char* path, float& value) { value = static_cast<float>(def.number(path, static_cast<double>(value))); };
    read("nest.shot", rules_.shot);
    read("nest.blast", rules_.blast);
    read("nest.blastRange", rules_.blastRange);
    read("nest.dug", rules_.dug);
    read("nest.digRange", rules_.digRange);
    read("nest.digging", rules_.digging);
    read("nest.drilling", rules_.drilling);
    read("nest.drillRange", rules_.drillRange);
    read("nest.scoutAt", rules_.scoutAt);
    read("nest.angryAt", rules_.angryAt);
    read("nest.angryLeash", rules_.angryLeash);
    read("nest.nestRange", rules_.nestRange);
    read("nest.intruderRange", rules_.intruderRange);
    read("nest.drillCooldownRange", rules_.drillCooldownRange);
    read("nest.drillPoints.0", rules_.drillPoints);
    read("nest.drillPoints.1", rules_.drillPointsMost);
    rules_.halfLife = std::max(1.0, def.number("nest.halfLife", rules_.halfLife));
    rules_.scouts = static_cast<int>(def.number("nest.scouts", rules_.scouts));
    rules_.scoutEvery = def.number("nest.scoutEvery", rules_.scoutEvery);
    rules_.angrySeconds = def.number("nest.angrySeconds", rules_.angrySeconds);
    rules_.drillMtbDays = def.number("nest.drillMtbDays", rules_.drillMtbDays);
    rules_.drillCooldownDays = def.number("nest.drillCooldownDays", rules_.drillCooldownDays);
    rules_.drillDelay = def.number("nest.drillDelay", rules_.drillDelay);
}

bool NestSystem::isHive(Entity thing) const {
    const entt::registry& reg = things_.registry();
    const Thing* t = things_.spawned(thing) ? reg.try_get<Thing>(thing) : nullptr;
    return t != nullptr && hiveDef_.valid() && t->def == hiveDef_;
}

bool NestSystem::insect(Entity e) const {
    const Thing* t = things_.registry().valid(e) ? things_.registry().try_get<Thing>(e) : nullptr;
    return t != nullptr && std::find(insectDefs_.begin(), insectDefs_.end(), t->def) != insectDefs_.end();
}

NestHive& NestSystem::entry(Entity hive) {
    for (NestHive& h : state_.hives) {
        if (h.hive == hive) {
            return h;
        }
    }
    state_.hives.push_back(NestHive{});
    state_.hives.back().hive = hive;
    return state_.hives.back();
}

uint8_t NestSystem::mood(Entity hive) const {
    for (const NestHive& h : state_.hives) {
        if (h.hive == hive) {
            return time_.seconds < h.angryUntil ? 2 : (h.noise >= rules_.scoutAt * 0.5f ? 1 : 0);
        }
    }
    return 0;
}

float NestSystem::leashOf(Entity hive, float usual) const {
    return mood(hive) == 2 ? std::max(usual, rules_.angryLeash) : usual;
}

void NestSystem::news(const char* what, Entity thing, CellPos cell, int count) {
    if (events_ == nullptr) {
        return;
    }
    Event ev;
    ev.type = EventType::NestNews;
    ev.thing = thing;
    ev.def = hiveDef_;
    ev.cell = cell;
    ev.message = what;
    ev.count = count;
    events_->push_back(std::move(ev));
}

// The mound nearest to a place, within `range` metres.
Entity NestSystem::hiveOf(const std::vector<Entity>& hives, const Position& at, float range) const {
    const entt::registry& reg = things_.registry();
    Entity best = kNoEntity;
    for (const Entity hive : hives) {
        const Position& p = reg.get<Position>(hive);
        const float d = map_.apart(p.x, p.y, p.level, at.x, at.y, at.level);
        if (d <= range) {
            range = d;
            best = hive;
        }
    }
    return best;
}

// The insects on their feet that belong to a mound: it is the nearest one to them.
std::vector<Entity> NestSystem::insectsOf(const std::vector<Entity>& hives, Entity hive) const {
    const entt::registry& reg = things_.registry();
    std::vector<Entity> out;
    for (const auto [e, animal, pos] : reg.view<const Animal, const Position>().each()) {
        if (animal.wild && insect(e) && things_.spawned(e) && !health_.incapacitated(e) &&
            hiveOf(hives, pos, rules_.angryLeash) == hive) {
            out.push_back(e);
        }
    }
    std::sort(out.begin(), out.end());
    return out;
}

// The person on their feet nearest to a noise, of the colony's side (insects fight raiders when those hurt them).
Entity NestSystem::personNear(CellPos cell, float range) const {
    const entt::registry& reg = things_.registry();
    const float x = static_cast<float>(cell.x) + 0.5f;
    const float y = static_cast<float>(cell.y) + 0.5f;
    Entity best = kNoEntity;
    float bestD = range;
    for (const auto [e, colonist, pos] : reg.view<const Colonist, const Position>().each()) {
        (void)colonist;
        const float d = nestDist(pos.x, pos.y, x, y);
        if (pos.level == cell.level && things_.spawned(e) && !health_.incapacitated(e) && fighters_.factionOf(e) == kPlayerFaction &&
            (d < bestD || (d == bestD && e < best))) {
            best = e;
            bestD = d;
        }
    }
    return best;
}

void NestSystem::hear(const std::vector<Entity>& hives, CellPos at, float loudness, float range) {
    if (loudness <= 0.0f || range <= 0.0f) {
        return;
    }
    const entt::registry& reg = things_.registry();
    for (const Entity hive : hives) {
        const Position& p = reg.get<Position>(hive);
        const float d = map_.apart(p.x, p.y, p.level, static_cast<float>(at.x) + 0.5f, static_cast<float>(at.y) + 0.5f, at.level);
        if (d >= range) {
            continue;
        }
        NestHive& h = entry(hive);
        const float add = loudness * (1.0f - d / range);
        if (add * 4.0f >= h.noise) {  // a sound drowned by others doesn't draw them away from those
            h.heard = at;
        }
        h.noise += add;
    }
}

// Every mound of the nest turns out its insects.
void NestSystem::anger(const std::vector<Entity>& hives, Entity hive, Entity target) {
    const entt::registry& reg = things_.registry();
    const Position at = reg.get<Position>(hive);
    const int64_t until = time_.seconds + static_cast<int64_t>(rules_.angrySeconds);
    const bool fresh = mood(hive) != 2;
    int out = 0;
    for (const Entity other : hives) {
        const Position& p = reg.get<Position>(other);
        if (map_.apart(p.x, p.y, p.level, at.x, at.y, at.level) > rules_.nestRange) {
            continue;
        }
        NestHive& h = entry(other);
        h.angryUntil = until;
        h.noise = std::min(h.noise, rules_.angryAt * 0.5f);
        for (const Entity e : insectsOf(hives, other)) {
            const Animal& a = reg.get<Animal>(e);
            if (a.temper != AnimalTemper::Manhunter || a.enemy == kNoEntity) {
                out += animals_.enrage(e, AnimalTemper::Manhunter, target) ? 1 : 0;
            }
        }
    }
    if (fresh && out > 0) {
        news("angry", hive, cellOf(at), out);
    }
}

// Picks and drills at work near the mounds, and what drilling wakes below.
void NestSystem::workNoise(const std::vector<Entity>& hives) {
    const entt::registry& reg = things_.registry();
    const DefDatabase& defs = defs_;
    std::vector<Entity> drills;
    for (const auto [e, worker] : reg.view<const Worker>().each()) {
        const Position* at = reg.try_get<Position>(e);
        const bool there = at != nullptr && at->level == worker.job.cell.level &&  // (else it is still on its way)
                           nestDist(at->x, at->y, static_cast<float>(worker.job.cell.x) + 0.5f, static_cast<float>(worker.job.cell.y) + 0.5f) < 2.2f;
        if (worker.job.type == JobType::Mine && there) {
            hear(hives, worker.job.cell, rules_.digging, rules_.digRange);
        } else if (worker.job.type == JobType::DeepWork && there && things_.spawned(worker.job.site)) {
            const Thing& machine = reg.get<Thing>(worker.job.site);
            if (machine.def.value < defs.size() && drillDefs_[machine.def.value] != 0) {
                drills.push_back(worker.job.site);
            }
        }
    }
    std::sort(drills.begin(), drills.end());
    for (const Entity drill : drills) {
        const CellPos cell = cellOf(reg.get<Position>(drill));
        hear(hives, cell, rules_.drilling, rules_.drillRange);
        drillStep(drill, cell);
    }
}

void NestSystem::drillStep(Entity drill, CellPos cell) {
    if (rules_.drillMtbDays <= 0.0 || insectDefs_.empty()) {
        return;
    }
    for (const NestDrill& d : state_.drills) {
        if (nestDist(static_cast<float>(d.cell.x), static_cast<float>(d.cell.y), static_cast<float>(cell.x), static_cast<float>(cell.y)) <=
                rules_.drillCooldownRange && time_.seconds < d.until) {
            return;
        }
    }
    const double chance = static_cast<double>(kNestCheckEvery) / (rules_.drillMtbDays * static_cast<double>(kSecondsPerDay));
    if (static_cast<double>(rng_.unit()) >= chance) {
        return;
    }
    const float points = std::clamp(monsters_.threatPoints(), rules_.drillPoints, std::max(rules_.drillPoints, rules_.drillPointsMost));
    digUp(cell, points, rules_.drillDelay);
    news("digging", drill, cell, 0);
}

void NestSystem::digUp(CellPos cell, float points, double seconds) {
    state_.digs.push_back(NestDig{cell, time_.seconds + static_cast<int64_t>(seconds), points});
    state_.drills.push_back(NestDrill{cell, time_.seconds + static_cast<int64_t>(rules_.drillCooldownDays * static_cast<double>(kSecondsPerDay))});
}

void NestSystem::digStep() {
    for (size_t i = 0; i < state_.digs.size();) {
        if (time_.seconds < state_.digs[i].due) {
            ++i;
            continue;
        }
        const NestDig dig = state_.digs[i];
        state_.digs.erase(state_.digs.begin() + static_cast<std::ptrdiff_t>(i));
        const int out = monsters_.emerge(dig.cell, dig.points, kNestMostInsects);
        if (out > 0) {
            news("arrived", kNoEntity, dig.cell, out);
        }
    }
}

void NestSystem::addDigging(std::vector<BurrowView>& out) const {
    if (insectDefs_.empty()) {
        return;
    }
    // Three of them, circling in as the time comes. The ids are made up, past any the registry gives.
    uint32_t id = 0;
    for (const NestDig& dig : state_.digs) {
        const float left = std::clamp(static_cast<float>(static_cast<double>(dig.due - time_.seconds) / std::max(1.0, rules_.drillDelay)), 0.0f, 1.0f);
        for (int i = 0; i < 3; ++i) {
            const float angle = static_cast<float>(i) * 2.094f + static_cast<float>(time_.seconds % 6283) * 0.01f;
            const float radius = 1.5f + 6.0f * left;
            BurrowView v;
            v.id = static_cast<Entity>(0xFFF00000u + id++);
            v.def = insectDefs_[static_cast<size_t>(i) % insectDefs_.size()];
            v.x = static_cast<float>(dig.cell.x) + 0.5f + std::cos(angle) * radius;
            v.y = static_cast<float>(dig.cell.y) + 0.5f + std::sin(angle) * radius;
            v.vx = -std::sin(angle) * radius * 0.01f;
            v.vy = std::cos(angle) * radius * 0.01f;
            out.push_back(v);
        }
    }
}

void NestSystem::look(const std::vector<Entity>& hives) {
    const float keep = static_cast<float>(std::pow(0.5, static_cast<double>(kNestCheckEvery) / rules_.halfLife));
    for (const Entity hive : hives) {
        if (std::none_of(state_.hives.begin(), state_.hives.end(), [&](const NestHive& h) { return h.hive == hive; })) {
            continue;
        }
        NestHive h = entry(hive);
        const Entity who = h.noise >= rules_.scoutAt ? personNear(h.heard, rules_.intruderRange) : kNoEntity;
        if (h.noise >= rules_.angryAt && who != kNoEntity) {
            anger(hives, hive, who);
        } else if (h.noise >= rules_.scoutAt && time_.seconds >= h.scoutAfter && time_.seconds >= h.angryUntil) {
            int sent = 0;
            for (const Entity e : insectsOf(hives, hive)) {
                if (sent < rules_.scouts && animals_.investigate(e, h.heard)) {
                    ++sent;
                }
            }
            if (sent > 0) {
                entry(hive).scoutAfter = time_.seconds + static_cast<int64_t>(rules_.scoutEvery);
                news("stirred", hive, h.heard, sent);
            }
        }
        entry(hive).noise *= keep;
    }
    std::erase_if(state_.hives, [&](const NestHive& h) {
        return !isHive(h.hive) || (h.noise < kNestForgotten && time_.seconds >= h.angryUntil && time_.seconds >= h.scoutAfter);
    });
    std::erase_if(state_.drills, [&](const NestDrill& d) { return time_.seconds >= d.until; });
}

// ---- The order ----

bool NestSystem::ordered(Entity hive) const {
    return nestHas(state_.marked, hive);
}

bool NestSystem::canGo(Entity pawn) const {
    const entt::registry& reg = things_.registry();
    const Gear* gear = things_.spawned(pawn) ? reg.try_get<Gear>(pawn) : nullptr;
    const Colonist* c = things_.spawned(pawn) ? reg.try_get<Colonist>(pawn) : nullptr;
    return c != nullptr && gear != nullptr && gear->weapon != kNoEntity && fighters_.factionOf(pawn) == kPlayerFaction &&
           !health_.incapacitated(pawn) && !reg.any_of<Slave, Prisoner, PlayerControl>(pawn) &&
           !std::binary_search(c->disabledWorkTags.begin(), c->disabledWorkTags.end(), std::string("Violent"));
}

bool NestSystem::order(Entity hive, bool on, std::string& error) {
    if (!isHive(hive)) {
        error = "that isn't a brood mound";
        return false;
    }
    if (!on) {
        std::erase(state_.marked, hive);
        if (state_.marked.empty()) {
            endRaid();
        }
        return true;
    }
    if (ordered(hive)) {
        return true;
    }
    if (state_.party.empty()) {
        // Those the player drafted, if any: it chose them. Else all who are armed and able.
        const entt::registry& reg = things_.registry();
        std::vector<Entity> armed;
        std::vector<Entity> drafted;
        for (const auto [e, colonist] : reg.view<const Colonist>().each()) {
            (void)colonist;
            if (!canGo(e)) {
                continue;
            }
            const Fighter* f = reg.try_get<Fighter>(e);
            if (f != nullptr && f->drafted) {
                drafted.push_back(e);
            } else if (f == nullptr || f->defending) {
                armed.push_back(e);
            }
        }
        std::sort(armed.begin(), armed.end());
        std::sort(drafted.begin(), drafted.end());
        if (drafted.empty()) {
            for (const Entity e : armed) {
                std::string why;
                if (fighters_.draft(e, true, why)) {
                    state_.party.push_back(e);
                    state_.called.push_back(e);
                }
            }
        } else {
            state_.party = drafted;
        }
        if (state_.party.empty()) {
            error = "nobody with a weapon can go";
            return false;
        }
    }
    state_.marked.push_back(hive);
    return true;
}

void NestSystem::endRaid() {
    for (const Entity e : state_.called) {
        const Fighter* f = things_.spawned(e) ? things_.registry().try_get<Fighter>(e) : nullptr;
        if (f != nullptr && f->drafted) {
            std::string why;
            fighters_.draft(e, false, why);
        }
    }
    for (const Entity e : state_.party) {  // the player's own hold where they are
        Fighter* f = things_.spawned(e) ? things_.registry().try_get<Fighter>(e) : nullptr;
        if (f != nullptr && isHive(f->forcedBuilding)) {
            f->forcedBuilding = kNoEntity;
            f->anchor = cellOf(things_.registry().get<Position>(e));
            f->nextPlan = time_.steps;
        }
    }
    state_.called.clear();
    state_.party.clear();
    state_.marked.clear();
}

void NestSystem::raidStep() {
    entt::registry& reg = things_.registry();
    nestDropGone(state_.marked, [&](Entity e) { return isHive(e); });
    // Out of it: the dead, the downed, and whoever the player sent back to work.
    nestDropGone(state_.party, [&](Entity e) {
        const Fighter* f = things_.spawned(e) ? reg.try_get<Fighter>(e) : nullptr;
        return f != nullptr && f->drafted && !health_.incapacitated(e);
    });
    if (state_.marked.empty() || state_.party.empty()) {
        if (!state_.marked.empty()) {
            const Entity hive = state_.marked.front();
            news("failed", hive, cellOf(reg.get<Position>(hive)), 0);
        }
        endRaid();
        return;
    }
    const Entity hive = state_.marked.front();
    std::vector<Position> foes;
    for (const auto [e, animal, pos] : reg.view<const Animal, const Position>().each()) {
        if (animal.temper != AnimalTemper::Calm && insect(e) && things_.spawned(e) && !health_.incapacitated(e)) {
            foes.push_back(pos);
        }
    }
    for (const Entity e : state_.party) {
        Fighter& f = reg.get<Fighter>(e);
        if (reg.all_of<PlayerControl>(e)) {
            continue;  // the one the player walks about as goes by itself
        }
        const Position& p = reg.get<Position>(e);
        const bool pressed = std::any_of(foes.begin(), foes.end(), [&](const Position& q) {
            return q.level == p.level && nestDist(p.x, p.y, q.x, q.y) <= kNestFightRange;
        });
        std::string why;
        if (pressed) {
            if (isHive(f.forcedBuilding)) {
                f.anchor = cellOf(p);
                fighters_.orderAttack(e, kNoEntity, why);  // it chooses for itself: the insects first
            }
        } else if (f.forcedBuilding != hive && f.forcedTarget == kNoEntity) {
            fighters_.orderAttack(e, hive, why);
        }
    }
}

// ---- A step ----

void NestSystem::step(const std::vector<Event>& events, size_t from) {
    if (!hiveDef_.valid()) {
        return;
    }
    // The events first: a list of the mounds is only made when one of them matters.
    std::vector<Entity> hives;
    bool listed = false;
    const auto list = [&]() {
        if (!listed) {
            hives = monsters_.hives();
            listed = true;
        }
        return !hives.empty();
    };
    struct News {
        const char* what;
        CellPos cell;
    };
    std::vector<News> gone;
    const entt::registry& reg = things_.registry();
    const size_t count = events.size();  // (news goes into the same list)
    for (size_t i = from; i < count; ++i) {
        const Event& ev = events[i];
        CellPos at{static_cast<int>(std::floor(ev.x)), static_cast<int>(std::floor(ev.y)), 0};
        if (map_.hasDeepLevel() && (ev.type == EventType::ShotFired || ev.type == EventType::Explosion)) {
            // Down in the lair, or over it? Sound only gets from one to the other through the mouth.
            const Position* where = reg.valid(ev.thing) ? reg.try_get<Position>(ev.thing) : nullptr;
            if (ev.cell.level == Map::kDeepLevel || (where != nullptr && where->level == Map::kDeepLevel)) {
                at.level = Map::kDeepLevel;
            }
        }
        if (ev.type == EventType::ShotFired && list()) {
            hear(hives, at, rules_.shot, animals_.hearingOf(ev.def));
        } else if (ev.type == EventType::Explosion && list()) {
            hear(hives, at, rules_.blast, rules_.blastRange);
        } else if (ev.type == EventType::CellMined && list()) {
            hear(hives, ev.cell, rules_.dug, rules_.digRange);
        } else if (ev.type == EventType::ThingDespawned && ev.def == hiveDef_) {
            gone.push_back(News{"destroyed", ev.cell});
        } else if (ev.type == EventType::PawnInjured && insect(ev.thing) && things_.spawned(ev.thing) && list()) {
            // One of them hurt by a person: the nest is out (RimWorld's hive defence).
            const Animal* a = reg.try_get<Animal>(ev.thing);
            const Position& p = reg.get<Position>(ev.thing);
            const Entity hive = hiveOf(hives, p, rules_.angryLeash);
            const bool byPerson = a != nullptr && a->wild && a->enemy != kNoEntity && reg.valid(a->enemy) && !reg.all_of<Animal>(a->enemy);
            if (hive != kNoEntity && byPerson && mood(hive) != 2) {
                anger(hives, hive, a->enemy);
            }
        }
    }
    for (const News& n : gone) {
        news(n.what, kNoEntity, n.cell, static_cast<int>(monsters_.hiveCount()));
    }
    if (!state_.marked.empty() && time_.steps % kNestRaidEvery == 0) {
        raidStep();
    }
    if (!time_.tick) {  // by the calendar, once a second at most
        return;
    }
    if (!state_.digs.empty()) {
        digStep();
    }
    if (time_.seconds % kNestCheckEvery == 0) {
        list();
        workNoise(hives);
        look(hives);
    }
}

bool NestSystem::restore(NestState state, std::string& error) {
    const entt::registry& reg = things_.registry();
    const auto known = [&](const std::vector<Entity>& list) { return std::all_of(list.begin(), list.end(), [&](Entity e) { return reg.valid(e); }); };
    for (const NestHive& h : state.hives) {
        if (!reg.valid(h.hive) || !std::isfinite(h.noise)) {
            error = "the save file has a bad brood mound";
            return false;
        }
    }
    if (!known(state.marked) || !known(state.party) || !known(state.called)) {
        error = "the save file has a bad order against a brood mound";
        return false;
    }
    state_ = std::move(state);
    return true;
}

void NestSystem::hashState(StateHasher& h) const {
    // Nothing to say: nothing added, so the hashes of games from before stay as they were.
    if (state_ == NestState{}) {
        return;
    }
    for (const NestHive& n : state_.hives) {
        h.add(entt::to_integral(n.hive));
        h.add(n.noise);
        h.add(n.heard.x);
        h.add(n.heard.y);
        h.add(n.scoutAfter);
        h.add(n.angryUntil);
    }
    for (const NestDig& d : state_.digs) {
        h.add(d.cell.x);
        h.add(d.cell.y);
        h.add(d.due);
        h.add(d.points);
    }
    for (const NestDrill& d : state_.drills) {
        h.add(d.cell.x);
        h.add(d.cell.y);
        h.add(d.until);
    }
    for (const std::vector<Entity>* list : {&state_.marked, &state_.party, &state_.called}) {
        h.add(static_cast<uint64_t>(list->size()));
        for (const Entity e : *list) {
            h.add(entt::to_integral(e));
        }
    }
}

}  // namespace colony
