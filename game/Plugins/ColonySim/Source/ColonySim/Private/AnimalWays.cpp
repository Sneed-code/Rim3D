#include "ColonySim/Animals.h"
#include "ColonySim/Towns.h"

#include "ColonySim/Colonist.h"
#include "ColonySim/Combat.h"
#include "ColonySim/Events.h"
#include "ColonySim/Fighters.h"
#include "ColonySim/Fire.h"
#include "ColonySim/Health.h"
#include "ColonySim/Husbandry.h"
#include "ColonySim/Jobs.h"
#include "ColonySim/Map.h"
#include "ColonySim/Movement.h"
#include "ColonySim/Prisoners.h"
#include "ColonySim/Random.h"
#include "ColonySim/Riding.h"
#include "ColonySim/Things.h"

#include <algorithm>
#include <cmath>
#include <map>
#include <utility>

// How wild animals carry themselves when nobody is shooting at them (docs/design/animal-ways.md, all ours): strolling,
// drinking, keeping their place in the herd, looking up at people and predators, creeping up on prey, hunting as a pack,
// and running from flames.

namespace colony {

namespace {

constexpr int kWaysWalkCheck = 5;       // steps between looks at an animal on its way to water
constexpr int kWaysFireBlock = 8;       // flames are gathered into squares of this many metres
constexpr float kWaysCallRange = 30.0f; // metres a leader's herd hears it move off within
constexpr float kWaysPetReach = 1.6f;   // metres between an animal and the one who pets it
constexpr float kWaysPetNear = 1.1f;    // ...near enough to stop there, before the end of its walk
constexpr int kWaysPackMost = 5;        // no more of a pack than this count towards bigger prey

float waysDist2(float ax, float ay, float bx, float by) { return (ax - bx) * (ax - bx) + (ay - by) * (ay - by); }

Rng waysRngFor(uint64_t seed, Entity e, int64_t now) {
    return Rng(splitMix64(seed ^ 0x77617973776179ULL ^ (static_cast<uint64_t>(entt::to_integral(e)) * 0x9E3779B97F4A7C15ULL) ^
                          (static_cast<uint64_t>(now) << 19)),
               13);
}

void waysStop(Mover& mover) {
    mover.path.clear();
    mover.next = 0;
    mover.vx = 0.0f;
    mover.vy = 0.0f;
}

bool waysAble(const entt::registry& reg, Entity e) {
    const Health* h = reg.try_get<Health>(e);
    return h == nullptr || (!h->dead && !h->downed);
}

// At peace: standing, walking, eating, drinking or sleeping as it likes.
bool waysAtEase(AnimalMode mode) {
    switch (mode) {
        case AnimalMode::Idle:
        case AnimalMode::Wander:
        case AnimalMode::GoToFood:
        case AnimalMode::Eat:
        case AnimalMode::Sleep:
        case AnimalMode::GoToWater:
        case AnimalMode::Drink:
        case AnimalMode::Rest:
        case AnimalMode::Alert:
        case AnimalMode::Nuzzle:
        case AnimalMode::Petted:
        case AnimalMode::Trek: return true;
        default: return false;
    }
}

}  // namespace

// ---- Looks ---------------------------------------------------------------------------------------

AnimalLook AnimalSystem::look(Entity animal, bool female) const {
    const Kind* kind = kindOf(animal);
    if (kind == nullptr) {
        return AnimalLook{};
    }
    const Animal& a = things_.registry().get<Animal>(animal);
    const uint64_t salt = splitMix64(seed_ ^ (static_cast<uint64_t>(entt::to_integral(animal)) * 0x9E3779B97F4A7C15ULL));
    const double age = static_cast<double>(std::max<int64_t>(0, time_.seconds - a.bornAt));
    const float grown = kind->adultAgeSeconds > 0 ? static_cast<float>(std::min(1.0, age / static_cast<double>(kind->adultAgeSeconds))) : 1.0f;
    const double life = kind->lifeExpectancyDays * static_cast<double>(kSecondsPerDay);
    return makeAnimalLook(kind->look, salt, female, grown, life > 0.0 ? static_cast<float>(age / life) : 0.0f);
}

// ---- Walking about -------------------------------------------------------------------------------

float AnimalSystem::walkPace(const Kind& kind, const Animal& a, float distance, float food, float cap) const {
    const float trot = kind.topSpeed * rules_.wanderSpeed;
    if (!a.wild || distance > rules_.trotBeyond || food < rules_.starvingBelow * cap) {
        return trot;
    }
    // Big animals take longer steps.
    return std::min(trot, rules_.strollPace * std::clamp(std::pow(kind.bodySize, 0.2f), 0.75f, 1.3f));
}

bool AnimalSystem::searchNear(Entity e, int radius, const std::function<bool(CellPos)>& want, std::vector<CellPos>& route) const {
    route.clear();
    const Position& pos = things_.registry().get<Position>(e);
    const CellPos start = cellOf(pos);
    if (!map_.inBounds(start)) {
        return false;
    }
    if (want(start)) {
        route.push_back(start);
        return true;
    }
    const int side = 2 * radius + 1;
    const auto slot = [&](CellPos c) { return (c.y - start.y + radius) * side + (c.x - start.x + radius); };
    constexpr int kStepX[4] = {1, -1, 0, 0};
    constexpr int kStepY[4] = {0, 0, 1, -1};
    const bool wading = map_.terrain(start) == Terrain::ShallowWater;
    searchFrom_.assign(static_cast<size_t>(side) * static_cast<size_t>(side), 0);
    searchQueue_.clear();
    searchQueue_.push_back(slot(start));
    searchFrom_[static_cast<size_t>(slot(start))] = 5;
    for (size_t head = 0; head < searchQueue_.size(); ++head) {
        const int at = searchQueue_[head];
        const CellPos here{at % side + start.x - radius, at / side + start.y - radius, start.level};
        for (int i = 0; i < 4; ++i) {
            const CellPos next{here.x + kStepX[i], here.y + kStepY[i], start.level};
            if (std::abs(next.x - start.x) > radius || std::abs(next.y - start.y) > radius || !map_.walkable(next) ||
                map_.blocksAnimals(next) || (!wading && map_.terrain(next) == Terrain::ShallowWater)) {
                continue;
            }
            uint8_t& from = searchFrom_[static_cast<size_t>(slot(next))];
            if (from != 0) {
                continue;
            }
            from = static_cast<uint8_t>(i + 1);
            if (want(next)) {
                CellPos c = next;
                while (!(c == start)) {
                    route.push_back(c);
                    const int step = searchFrom_[static_cast<size_t>(slot(c))] - 1;
                    c.x -= kStepX[step];
                    c.y -= kStepY[step];
                }
                std::reverse(route.begin(), route.end());
                return true;
            }
            searchQueue_.push_back(slot(next));
        }
    }
    return false;
}

void AnimalSystem::walkRoute(Entity e, Animal& a, const Kind& kind, std::vector<CellPos> route, float metresPerStep, AnimalMode mode) {
    (void)kind;
    entt::registry& reg = things_.registry();
    const Position& pos = reg.get<Position>(e);
    a.goal = route.back();
    a.mode = mode;
    smoothPath(map_, pos.x, pos.y, route, pos.level);
    Mover& mover = reg.get<Mover>(e);
    mover.metresPerStep = metresPerStep;
    mover.walkTo(pos.x, pos.y, std::move(route));
}

// ---- Water ---------------------------------------------------------------------------------------

bool AnimalSystem::bankCell(CellPos c) const {
    if (!map_.walkable(c) || map_.terrain(c) == Terrain::Water || map_.terrain(c) == Terrain::ShallowWater) {
        return false;
    }
    for (const auto& [ox, oy] : {std::pair<int, int>{1, 0}, {-1, 0}, {0, 1}, {0, -1}}) {
        const CellPos n{c.x + ox, c.y + oy, c.level};
        if (map_.inBounds(n) && (map_.terrain(n) == Terrain::Water || map_.terrain(n) == Terrain::ShallowWater)) {
            return true;
        }
    }
    return false;
}

bool AnimalSystem::startDrink(Entity e, Animal& a, const Kind& kind, Rng& rng) {
    const int64_t now = time_.seconds;
    // Not every one of a herd at the same spot: it passes over some of the bank.
    const uint64_t mine = splitMix64(static_cast<uint64_t>(entt::to_integral(e)) ^ seed_);
    const auto bank = [&](CellPos c) {
        return bankCell(c) && splitMix64(mine ^ (static_cast<uint64_t>(map_.index(c)))) % 3 == 0;
    };
    std::vector<CellPos> route;
    if (things_.registry().get<Position>(e).level != 0 || !searchNear(e, rules_.drinkRadius, bank, route)) {
        // None near: it looks again when it has moved on (a follower waits longer than its leader anyway).
        a.drinkAt = now + rules_.drinkRetry + static_cast<int64_t>(rng.below(3600));
        CellPos far;
        const bool leads = a.herd == 0 || leaders_.find(a.herd) == leaders_.end() || leaders_.at(a.herd) == e;
        if (wildlife_ != nullptr && a.wild && leads && a.trek == TrekWhy::None && farWater(e, rng, far)) {
            startTrek(e, far, TrekWhy::Water);  // trekStep takes it from here
        }
        return false;
    }
    a.feeding = false;
    const float way = static_cast<float>(route.size());
    walkRoute(e, a, kind, std::move(route), walkPace(kind, a, way, capacity(kind, now - a.bornAt), capacity(kind, now - a.bornAt)),
              AnimalMode::GoToWater);
    a.nextThink = now + kWaysWalkCheck;
    return true;
}

void AnimalSystem::faceToward(Entity e, float x, float y) {
    entt::registry& reg = things_.registry();
    const Position& pos = reg.get<Position>(e);
    const float dx = x - pos.x;
    const float dy = y - pos.y;
    const float len = std::sqrt(dx * dx + dy * dy);
    if (Posture* posture = reg.try_get<Posture>(e); posture != nullptr && len > 0.01f) {
        posture->facingX = dx / len;
        posture->facingY = dy / len;
    }
}

// ---- The herd ------------------------------------------------------------------------------------

void AnimalSystem::callHerd(Entity leader, const Animal& a) {
    if (a.herd == 0) {
        return;
    }
    entt::registry& reg = things_.registry();
    const Position lp = reg.get<Position>(leader);
    const int64_t now = time_.seconds;
    for (const auto [e, m, pos] : reg.view<Animal, const Position>().each()) {
        if (e == leader || m.herd != a.herd || !m.wild || !m.started || (m.mode != AnimalMode::Idle && m.mode != AnimalMode::Rest) ||
            waysDist2(pos.x, pos.y, lp.x, lp.y) > kWaysCallRange * kWaysCallRange) {
            continue;
        }
        // They drift after it one by one.
        const int64_t soon = now + 10 + static_cast<int64_t>(waysRngFor(seed_, e, now).below(60));
        m.nextThink = std::min(m.nextThink, soon);
        m.until = std::min(m.until, soon);
    }
}

void AnimalSystem::herdPlace(Entity e, const Kind& kind, const Animal& a, float& dx, float& dy) const {
    const uint64_t h = splitMix64(static_cast<uint64_t>(entt::to_integral(e)) * 0x9E3779B97F4A7C15ULL ^ seed_);
    const float angle = static_cast<float>(h & 0xFFFFu) / 65536.0f * 6.2831853f;
    const float far = std::sqrt(static_cast<float>((h >> 16) & 0xFFFFu) / 65536.0f);
    // Bigger animals and bigger herds stand wider; the young keep to the middle.
    const float wide = std::clamp(0.6f + 0.02f * static_cast<float>(kind.herdMax) + 0.15f * kind.bodySize, 0.7f, 1.6f);
    const bool young = kind.adultAgeSeconds > time_.seconds - a.bornAt;
    const float r = rules_.herdRadius * wide * (young ? 0.45f * far : 0.35f + 0.65f * far);
    dx = std::cos(angle) * r;
    dy = std::sin(angle) * r;
}

// ---- Being petted --------------------------------------------------------------------------------

// The nearest colonist within reach who is up, about and not under orders to fight.
Entity AnimalSystem::nuzzleFriend(Entity e) const {
    const entt::registry& reg = things_.registry();
    const Position& pos = reg.get<Position>(e);
    const float range = static_cast<float>(rules_.nuzzleRange);
    Entity best = kNoEntity;
    float bestD = range * range;
    for (const auto [other, person, op] : reg.view<const Colonist, const Position>().each()) {
        (void)person;
        const float d = waysDist2(pos.x, pos.y, op.x, op.y);
        if (op.level != pos.level || d > bestD || (d == bestD && best != kNoEntity && best < other) || !waysAble(reg, other) ||
            !things_.spawned(other) || reg.all_of<Prisoner>(other)) {
            continue;
        }
        const Faction* side = reg.try_get<Faction>(other);
        const Fighter* fighter = reg.try_get<Fighter>(other);
        const Worker* worker = reg.try_get<Worker>(other);
        if ((side != nullptr && side->id != kPlayerFaction) || (fighter != nullptr && fighter->drafted) ||
            (worker != nullptr && jobIsLyingDown(worker->job))) {
            continue;
        }
        best = other;
        bestD = d;
    }
    return best;
}

bool AnimalSystem::walkToFriend(Entity e, Animal& a, const Kind& kind) {
    const CellPos there = cellOf(things_.registry().get<Position>(a.enemy));
    const AnimalCare* care = husbandry_ != nullptr ? husbandry_->care(e) : nullptr;
    const auto beside = [&](CellPos c) {
        return std::max(std::abs(c.x - there.x), std::abs(c.y - there.y)) == 1 && map_.walkable(c) && tamedMayStand(care, c);
    };
    // Right before, behind or beside them rather than at a corner: within an arm's reach.
    const auto near = [&](CellPos c) { return (c.x == there.x || c.y == there.y) && beside(c); };
    std::vector<CellPos> route;
    if (!searchNear(e, rules_.nuzzleRange + 2, near, route) && !searchNear(e, rules_.nuzzleRange + 2, beside, route)) {
        return false;
    }
    walkRoute(e, a, kind, std::move(route), kind.topSpeed * rules_.wanderSpeed, AnimalMode::Nuzzle);
    a.nextThink = time_.seconds + kWaysWalkCheck;
    return true;
}

bool AnimalSystem::startNuzzle(Entity e, Animal& a, const Kind& kind, Rng& rng) {
    if (kind.nuzzleHours <= 0.0 || a.feeding || a.temper != AnimalTemper::Calm) {
        return false;
    }
    // It decides about once an idle spell, so the visits come out `nuzzleHours` apart.
    const double spell = 0.5 * static_cast<double>(rules_.idleMin + rules_.idleMax);
    if (static_cast<double>(rng.unit()) >= spell / (kind.nuzzleHours * static_cast<double>(kSecondsPerHour))) {
        return false;
    }
    const Entity who = nuzzleFriend(e);
    if (who == kNoEntity) {
        return false;
    }
    a.enemy = who;
    a.until = time_.seconds + rules_.nuzzleWalkSeconds;
    if (!walkToFriend(e, a, kind)) {
        a.enemy = kNoEntity;
        return false;
    }
    return true;
}

// Its side turned to the one who pets it, whichever side is nearer.
void AnimalSystem::standSideOn(Entity e, float x, float y) {
    const Position& p = things_.registry().get<Position>(e);
    const float dx = x - p.x;
    const float dy = y - p.y;
    const Posture* posture = things_.registry().try_get<Posture>(e);
    const float way = posture != nullptr && posture->facingX * -dy + posture->facingY * dx < 0.0f ? -1.0f : 1.0f;
    faceToward(e, p.x - dy * way, p.y + dx * way);
}

bool AnimalSystem::nuzzleStep(Entity e, Animal& a, const Kind& kind, int64_t now) {
    entt::registry& reg = things_.registry();
    Mover& mover = reg.get<Mover>(e);
    const Entity who = a.enemy;
    const bool there = who != kNoEntity && reg.valid(who) && reg.all_of<Position>(who) && things_.spawned(who) && waysAble(reg, who) &&
                       reg.get<Position>(who).level == reg.get<Position>(e).level;
    if (there && now < a.until) {
        const Position& p = reg.get<Position>(e);
        const Position& q = reg.get<Position>(who);
        const float d2 = waysDist2(p.x, p.y, q.x, q.y);
        if (a.mode == AnimalMode::Petted) {
            // It stays while its friend does.
            if (d2 <= 4.0f * kWaysPetReach * kWaysPetReach) {
                standSideOn(e, q.x, q.y);
                a.nextThink = std::min(a.until, now + kWaysWalkCheck);
                return true;
            }
        } else if (d2 <= kWaysPetReach * kWaysPetReach && (d2 <= kWaysPetNear * kWaysPetNear || mover.gaveUp || mover.arrived())) {
            waysStop(mover);
            standSideOn(e, q.x, q.y);
            a.mode = AnimalMode::Petted;
            a.until = now + rules_.pettedSeconds;
            // One with nothing to do stays for it.
            if (Worker* worker = reg.try_get<Worker>(who); worker != nullptr && worker->job.type == JobType::Wait) {
                worker->job.until = std::max(worker->job.until, a.until);
            }
            a.nextThink = now + kWaysWalkCheck;
            if (events_ != nullptr) {
                Event event;
                event.type = EventType::AnimalNuzzled;
                event.thing = e;
                event.target = who;
                event.cell = cellOf(p);
                events_->push_back(std::move(event));
            }
            return true;
        } else if (!mover.gaveUp && !mover.arrived()) {
            a.nextThink = now + kWaysWalkCheck;
            return true;
        } else if (!mover.gaveUp && walkToFriend(e, a, kind)) {
            return true;  // they moved on: after them
        }
    }
    waysStop(mover);
    mover.gaveUp = false;
    a.enemy = kNoEntity;
    a.mode = AnimalMode::Idle;
    return false;
}

// ---- People, predators, noise ----------------------------------------------------------------------

void AnimalSystem::lookUp(Entity e, Animal& a, float x, float y, int64_t seconds) {
    const int64_t now = time_.seconds;
    waysStop(things_.registry().get<Mover>(e));
    wake(e);
    a.mode = AnimalMode::Alert;
    a.until = now + seconds;
    a.nextThink = a.until;
    a.alertAfter = a.until + rules_.alertCooldown;
    a.feeding = false;
    faceToward(e, x, y);
    ++saved_.stats.alerts;
}

void AnimalSystem::notice() {
    struct Threat {
        float x, y;
        int level;
        float radius;       // before the animal's own wildness
        float bodySize;     // a predator's, 0 for a person
    };
    entt::registry& reg = things_.registry();
    const int64_t now = time_.seconds;
    std::vector<Threat> threats;
    std::vector<Entity> grazers;
    for (const auto [e, thing, pos] : reg.view<const Thing, const Position>().each()) {
        if (thing.category != ThingCategory::Pawn || !waysAble(reg, e) || !things_.spawned(e)) {
            continue;
        }
        const Animal* a = reg.try_get<Animal>(e);
        if (a == nullptr) {
            float radius = rules_.noticePerson;
            if (const Posture* posture = reg.try_get<Posture>(e)) {
                radius *= posture->stance == Stance::Prone ? 0.2f : (posture->stance == Stance::Crouching ? 0.3f : 1.0f);
            }
            if (const Mover* mover = reg.try_get<Mover>(e); mover != nullptr && mover->vx * mover->vx + mover->vy * mover->vy > 0.12f * 0.12f) {
                radius *= 1.6f;  // running (over 3.6 m/s)
            }
            threats.push_back(Threat{pos.x, pos.y, pos.level, radius, 0.0f});
            continue;
        }
        const Kind* kind = kindOf(e);
        if (kind == nullptr || !a->started || !a->wild || reg.any_of<Mount, TownOwned>(e)) {
            continue;
        }
        if (kind->predator) {
            if (a->mode != AnimalMode::Sleep && a->mode != AnimalMode::Feast && a->mode != AnimalMode::Gorge && a->burrow == BurrowPhase::None) {
                const float radius = a->mode == AnimalMode::Stalk ? rules_.noticeStalker
                                     : (a->mode == AnimalMode::Chase || a->mode == AnimalMode::Fight || a->mode == AnimalMode::Roar) ? rules_.noticeChase
                                                                                                     : rules_.noticePredator;
                threats.push_back(Threat{pos.x, pos.y, pos.level, radius, bodySize(e)});
            }
        } else if (a->temper == AnimalTemper::Calm && waysAtEase(a->mode)) {
            grazers.push_back(e);
        }
    }
    if (threats.empty()) {
        return;
    }
    std::sort(grazers.begin(), grazers.end());
    for (const Entity e : grazers) {
        const Kind* kind = kindOf(e);
        Animal& a = reg.get<Animal>(e);
        const Position pos = reg.get<Position>(e);
        const float mySize = bodySize(e);
        const AnimalCare* care = reg.try_get<AnimalCare>(e);
        const bool worked = care != nullptr && (care->markTame || care->markHunt || care->heldUntil > now);
        const float shy = kind->domestic || worked ? 0.0f : kind->wildness / 0.7f;
        const float awake = a.mode == AnimalMode::Sleep ? rules_.noticeAsleep : 1.0f;
        const Threat* worst = nullptr;
        float worstShare = 1.0f;  // how far into what it notices the nearest comes: 0 on top of it, 1 at the edge
        for (const Threat& t : threats) {
            const bool person = t.bodySize <= 0.0f;
            if (t.level != pos.level || (!person && mySize > t.bodySize * rules_.preyMaxRatio * 1.3f)) {
                continue;
            }
            const float radius = t.radius * awake * (person ? shy : 1.0f);
            const float d = std::sqrt(waysDist2(pos.x, pos.y, t.x, t.y));
            if (radius > 0.0f && d < radius && d / radius < worstShare) {
                worst = &t;
                worstShare = d / radius;
            }
        }
        if (worst == nullptr) {
            continue;
        }
        const bool person = worst->bodySize <= 0.0f;
        const bool stands = person && mySize >= rules_.bolderAt;
        if (worstShare < 0.6f && !stands) {
            Rng rng = waysRngFor(seed_, e, now);
            wake(e);
            if (person) {
                startFlee(e, a, *kind, worst->x, worst->y, rng, rules_.shySpeed, rules_.shyDistance);
                ++saved_.stats.shied;
            } else {
                startFlee(e, a, *kind, worst->x, worst->y, rng, rules_.preyFleeSpeed);
            }
        } else if (now >= a.alertAfter && a.mode != AnimalMode::Alert) {
            lookUp(e, a, worst->x, worst->y, rules_.alertSeconds);
        }
    }
}

// ---- Hunting ---------------------------------------------------------------------------------------

bool AnimalSystem::stalkStep(Entity e, Animal& a, const Kind& kind, int64_t now) {
    entt::registry& reg = things_.registry();
    const Entity prey = a.enemy;
    const bool there = prey != kNoEntity && reg.valid(prey) && reg.all_of<Animal, Position>(prey) && things_.spawned(prey);
    const Position pos = reg.get<Position>(e);
    const Health* ph = there ? reg.try_get<Health>(prey) : nullptr;
    if (!there || now >= a.until || reg.get<Position>(prey).level != pos.level ||
        waysDist2(pos.x, pos.y, reg.get<Position>(prey).x, reg.get<Position>(prey).y) > rules_.chaseGiveUp * rules_.chaseGiveUp) {
        waysStop(reg.get<Mover>(e));
        a.mode = AnimalMode::Idle;
        a.enemy = kNoEntity;
        a.huntAfter = now + rules_.huntCooldown;
        a.nextThink = now + 2;
        return true;
    }
    const int64_t chaseUntil = now + (kind.herdMax > 1 ? rules_.huntChaseSteps : std::min(rules_.sprintSteps, rules_.huntChaseSteps));
    const Position target = reg.get<Position>(prey);
    const float d2 = waysDist2(pos.x, pos.y, target.x, target.y);
    const AnimalMode preyMode = reg.get<Animal>(prey).mode;
    const bool seen = preyMode == AnimalMode::Flee || preyMode == AnimalMode::Alert || preyMode == AnimalMode::Seized;
    if ((ph != nullptr && ph->dead) || d2 <= rules_.pounceRange * rules_.pounceRange || seen ||
        !walkAt(e, a, kind, target.x, target.y, rules_.stalkSpeed, AnimalMode::Stalk)) {
        beginChase(e, a, kind, prey, AnimalTemper::Calm, chaseUntil);
        return chaseStep(e, a, kind, now);
    }
    a.nextThink = now + 10;
    return true;
}

int AnimalSystem::packSize(Entity e, const Animal& a) const {
    if (a.herd == 0) {
        return 1;
    }
    const entt::registry& reg = things_.registry();
    const Position& pos = reg.get<Position>(e);
    int count = 1;
    for (const auto [mate, m, mp] : reg.view<const Animal, const Position>().each()) {
        if (mate != e && m.herd == a.herd && isAdult(mate) && waysAble(reg, mate) &&
            waysDist2(pos.x, pos.y, mp.x, mp.y) <= rules_.packRange * rules_.packRange) {
            ++count;
        }
    }
    return std::min(count, kWaysPackMost);
}

void AnimalSystem::callPack(Entity e, const Animal& a, const Kind& kind, Entity prey, int64_t until) {
    if (a.herd == 0 || !a.wild) {
        return;
    }
    entt::registry& reg = things_.registry();
    const Position pos = reg.get<Position>(e);
    std::vector<Entity> mates;
    for (const auto [mate, m, mp] : reg.view<Animal, const Position>().each()) {
        const bool free = m.mode == AnimalMode::Idle || m.mode == AnimalMode::Wander || m.mode == AnimalMode::Rest;
        if (mate == e || m.herd != a.herd || !m.wild || !m.started || m.temper != AnimalTemper::Calm || !free || !waysAble(reg, mate) ||
            !isAdult(mate) || waysDist2(pos.x, pos.y, mp.x, mp.y) > rules_.packRange * rules_.packRange) {
            continue;
        }
        const float cap = capacity(kind, time_.seconds - m.bornAt);
        const float food = m.food - foodFallPerSecond(kind, time_.seconds - m.bornAt) * static_cast<float>(time_.seconds - m.foodAt);
        if (food < 0.8f * cap) {
            mates.push_back(mate);
        }
    }
    for (const Entity mate : mates) {
        Animal& m = reg.get<Animal>(mate);
        beginChase(mate, m, kind, prey, AnimalTemper::Calm, until);
        m.mode = AnimalMode::Stalk;
        ++saved_.stats.packHunts;
    }
}

// ---- Flames ----------------------------------------------------------------------------------------

void AnimalSystem::fearFire(const std::map<int, FireCell>& fires) {
    if (fires.empty() || rules_.fireRadius <= 0.0f) {
        return;
    }
    // One burning cell stands for each square of the map that has any: a wildfire is thousands of cells.
    const int width = map_.width();
    std::map<int, std::vector<int>> blocks;
    const int across = width / kWaysFireBlock + 1;
    for (const auto& [index, fire] : fires) {
        blocks[(index / width) / kWaysFireBlock * across + (index % width) / kWaysFireBlock].push_back(index);
    }
    entt::registry& reg = things_.registry();
    const int64_t now = time_.seconds;
    const int reach = static_cast<int>(rules_.fireRadius) / kWaysFireBlock + 1;
    struct Scared {
        Entity e;
        float x, y;
    };
    std::vector<Scared> scared;
    for (const auto [e, a, pos] : reg.view<Animal, const Position>().each()) {
        if (!a.started || a.temper != AnimalTemper::Calm || pos.level != 0 || a.burrow != BurrowPhase::None || reg.all_of<Mount>(e) ||
            a.mode == AnimalMode::Flee || a.mode == AnimalMode::Seized || a.mode == AnimalMode::Leave) {
            continue;
        }
        const int bx = static_cast<int>(pos.x) / kWaysFireBlock;
        const int by = static_cast<int>(pos.y) / kWaysFireBlock;
        float sumX = 0.0f;
        float sumY = 0.0f;
        float weight = 0.0f;
        for (int y = by - reach; y <= by + reach; ++y) {
            for (int x = std::max(0, bx - reach); x <= std::min(across - 1, bx + reach); ++x) {
                const auto block = blocks.find(y * across + x);
                if (block == blocks.end()) {
                    continue;
                }
                for (const int cell : block->second) {
                    const float fx = static_cast<float>(cell % width) + 0.5f;
                    const float fy = static_cast<float>(cell / width) + 0.5f;
                    const float d2 = waysDist2(pos.x, pos.y, fx, fy);
                    if (d2 > rules_.fireRadius * rules_.fireRadius) {
                        continue;
                    }
                    const float w = 1.0f / (d2 + 1.0f);
                    sumX += fx * w;
                    sumY += fy * w;
                    weight += w;
                }
            }
        }
        if (weight > 0.0f) {
            scared.push_back(Scared{e, sumX / weight, sumY / weight});  // away from the whole front, not one flame
        }
    }
    std::sort(scared.begin(), scared.end(), [](const Scared& l, const Scared& r) { return l.e < r.e; });
    for (const Scared& s : scared) {
        const Kind* kind = kindOf(s.e);
        Animal& a = reg.get<Animal>(s.e);
        const AnimalCare* care = reg.try_get<AnimalCare>(s.e);
        if (kind == nullptr || !waysAble(reg, s.e) || !things_.spawned(s.e) || (care != nullptr && care->heldUntil > now)) {
            continue;
        }
        Rng rng = waysRngFor(seed_, s.e, now);
        wake(s.e);
        if (a.mode == AnimalMode::Chase || a.mode == AnimalMode::Stalk || a.mode == AnimalMode::Fight || a.mode == AnimalMode::Roar) {
            a.enemy = kNoEntity;
        }
        startFlee(s.e, a, *kind, s.x, s.y, rng, 1.0f, 0.0f, a.wild ? 1 : 0);
        if (a.mode == AnimalMode::Flee) {
            ++saved_.stats.fireFlights;
        }
    }
}

}  // namespace colony
