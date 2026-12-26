// What a tame animal does (task N3, docs/design/husbandry.md): eats hay, kibble and meat as well as grazing, stays in
// its zone or near where it was tamed, walks round walls to get there, starves if nobody feeds it, and works if it
// has learned to haul. The wild animals' own behaviour is in Animals.cpp.
#include "ColonySim/Animals.h"

#include "ColonySim/Fighters.h"
#include "ColonySim/Health.h"
#include "ColonySim/Husbandry.h"
#include "ColonySim/Jobs.h"
#include "ColonySim/Map.h"
#include "ColonySim/Movement.h"
#include "ColonySim/Pathfinder.h"
#include "ColonySim/Plants.h"
#include "ColonySim/Things.h"

#include <algorithm>
#include <cmath>
#include <vector>

namespace colony {

namespace {

// Names are prefixed because Unreal's unity builds merge .cpp files together.

constexpr float kAnimalCareFollowRange = 40.0f;  // metres: a drafted colonist this near is followed (ours)
constexpr float kAnimalCareFollowClose = 4.0f;   // and the animal stays this close to it
constexpr int kAnimalCareWalkCheck = 5;   // seconds between looks at an animal that is walking
constexpr int kAnimalCareTries = 6;       // spots tried for one walk
constexpr float kAnimalCarePenWander = 1.5f;  // the shortest walk in a zone, metres

CellPos animalCareRingCell(CellPos centre, int r, int t) {
    const int side = 2 * r;
    const int k = t / side;
    const int i = t % side;
    switch (k) {
        case 0: return CellPos{centre.x - r + i, centre.y - r, centre.level};
        case 1: return CellPos{centre.x + r, centre.y - r + i, centre.level};
        case 2: return CellPos{centre.x + r - i, centre.y + r, centre.level};
        default: return CellPos{centre.x - r, centre.y + r - i, centre.level};
    }
}

float animalCareDist2(float ax, float ay, float bx, float by) {
    return (ax - bx) * (ax - bx) + (ay - by) * (ay - by);
}

constexpr int kAnimalCareDetour = 24;  // cells round the straight way in which an animal looks for a gap or a gate (ours)

// The pathfinder is people's: it goes over fences and through doors. This is the way round them for an animal, the
// cells after `from` up to `to` with the fewest steps; `gates`: a fence gate is opened for it. Empty: there is none near.
std::vector<CellPos> animalCareWayRound(const Map& map, CellPos from, CellPos to, bool gates) {
    std::vector<CellPos> way;
    if (from.level != to.level || !map.inBounds(from) || !map.inBounds(to)) {
        return way;
    }
    const int x0 = std::max(0, std::min(from.x, to.x) - kAnimalCareDetour);
    const int y0 = std::max(0, std::min(from.y, to.y) - kAnimalCareDetour);
    const int w = std::min(map.width() - 1, std::max(from.x, to.x) + kAnimalCareDetour) - x0 + 1;
    const int h = std::min(map.height() - 1, std::max(from.y, to.y) + kAnimalCareDetour) - y0 + 1;
    const auto open = [&](int x, int y) {
        const CellPos c{x0 + x, y0 + y, from.level};
        return x >= 0 && y >= 0 && x < w && y < h && map.walkable(c) && (!map.blocksAnimals(c) || (gates && map.isFenceGate(c)));
    };
    constexpr int kSides[8][2] = {{1, 0}, {-1, 0}, {0, 1}, {0, -1}, {1, 1}, {1, -1}, {-1, 1}, {-1, -1}};
    const int start = (from.y - y0) * w + from.x - x0;
    const int goal = (to.y - y0) * w + to.x - x0;
    std::vector<int> cameFrom(static_cast<size_t>(w) * static_cast<size_t>(h), -1);
    std::vector<int> queue{start};
    cameFrom[static_cast<size_t>(start)] = start;
    for (size_t head = 0; head < queue.size() && cameFrom[static_cast<size_t>(goal)] < 0; ++head) {
        const int x = queue[head] % w;
        const int y = queue[head] / w;
        for (const auto& side : kSides) {
            const int nx = x + side[0];
            const int ny = y + side[1];
            // (Not past a corner: a diagonal step needs both cells beside it.)
            if (!open(nx, ny) || (side[0] != 0 && side[1] != 0 && (!open(x, ny) || !open(nx, y)))) {
                continue;
            }
            int& before = cameFrom[static_cast<size_t>(ny * w + nx)];
            if (before < 0) {
                before = queue[head];
                queue.push_back(ny * w + nx);
            }
        }
    }
    if (cameFrom[static_cast<size_t>(goal)] >= 0) {
        for (int at = goal; at != start; at = cameFrom[static_cast<size_t>(at)]) {
            way.push_back(CellPos{x0 + at % w, y0 + at / w, from.level});
        }
        std::reverse(way.begin(), way.end());
    }
    return way;
}

}  // namespace

// ---- Food and work --------------------------------------------------------------------------

float AnimalSystem::foodCapacity(Entity animal) const {
    const Kind* kind = kindOf(animal);
    return kind != nullptr ? capacity(*kind, time_.seconds - things_.registry().get<Animal>(animal).bornAt) : 0.0f;
}

float AnimalSystem::foodLevel(Entity animal) const {
    const Kind* kind = kindOf(animal);
    if (kind == nullptr) {
        return 0.0f;
    }
    const Animal& a = things_.registry().get<Animal>(animal);
    const int64_t age = time_.seconds - a.bornAt;
    if (!a.started) {
        return capacity(*kind, age);
    }
    return std::clamp(a.food - foodFallPerSecond(*kind, age) * static_cast<float>(time_.seconds - a.foodAt), 0.0f,
                      capacity(*kind, age));
}

void AnimalSystem::addFood(Entity animal, float nutrition) {
    const Kind* kind = kindOf(animal);
    if (kind == nullptr) {
        return;
    }
    Animal& a = things_.registry().get<Animal>(animal);
    if (!a.started) {
        return;
    }
    const int64_t now = time_.seconds;
    const int64_t age = now - a.bornAt;
    a.food = std::max(0.0f, a.food - foodFallPerSecond(*kind, age) * static_cast<float>(now - a.foodAt));
    a.foodAt = now;
    a.food = std::min(capacity(*kind, age), a.food + nutrition);
}

bool AnimalSystem::goTo(Entity animal, CellPos goal) {
    entt::registry& reg = things_.registry();
    const Kind* kind = kindOf(animal);
    if (kind == nullptr || husbandry_ == nullptr || !reg.all_of<Mover, Position>(animal)) {
        return false;
    }
    Animal& a = reg.get<Animal>(animal);
    if (a.wild || !a.started || a.mode == AnimalMode::Sleep || a.mode == AnimalMode::WaitPath) {
        return false;
    }
    AnimalCare* care = husbandry_->careFor(animal);
    if (care == nullptr || !map_.inBounds(goal)) {
        return false;
    }
    return walkOrPath(animal, a, *kind, *care, goal, AnimalMode::Wander);
}

bool AnimalSystem::walkBack(Entity animal, CellPos goal) {
    entt::registry& reg = things_.registry();
    const Kind* kind = kindOf(animal);
    if (kind == nullptr || !reg.all_of<Mover, Position, Animal>(animal) || !map_.inBounds(goal)) {
        return false;
    }
    Animal& a = reg.get<Animal>(animal);
    if (!a.started || a.temper != AnimalTemper::Calm) {
        return false;
    }
    if (goal.level != reg.get<Position>(animal).level) {
        return kind->tracker && sendTrack(animal, goal, TrackTask::Home);  // (it wakes: out there is no place to sleep)
    }
    if (a.mode != AnimalMode::Idle && a.mode != AnimalMode::Wander) {
        return false;
    }
    if (!walkTo(animal, a, *kind, static_cast<float>(goal.x) + 0.5f, static_cast<float>(goal.y) + 0.5f, AnimalMode::Wander)) {
        return kind->tracker && sendTrack(animal, goal, TrackTask::Home);  // round the corners of its caves (AnimalTrack.cpp)
    }
    a.nextThink = std::max(a.nextThink, time_.seconds + 30);
    return true;
}

bool AnimalSystem::mayWork(Entity animal) const {
    const entt::registry& reg = things_.registry();
    const Kind* kind = kindOf(animal);
    if (kind == nullptr || husbandry_ == nullptr || 
        (!husbandry_->learned(animal, Trainable::Haul) && !husbandry_->learned(animal, Trainable::Rescue))) {
        return false;
    }
    const Animal& a = reg.get<Animal>(animal);
    const AnimalCare* care = husbandry_->care(animal);
    const Health* health = reg.try_get<Health>(animal);
    const int64_t now = time_.seconds;
    if (a.wild || !a.started || a.mode == AnimalMode::Sleep || sleepNow(*kind, a, now) || !isAdult(animal)) {
        return false;
    }
    if (health != nullptr && (health->incapacitated() || !health->injuries.empty())) {
        return false;
    }
    if (care != nullptr && care->heldUntil > now) {
        return false;
    }
    return foodShare(animal) >= static_cast<float>(husbandry_->rules().workMinFood);
}

void AnimalSystem::starveCheck(Entity e, Animal& a, const Kind& kind, AnimalCare& care) {
    (void)kind;
    const int64_t now = time_.seconds;
    if (a.food > 0.0f) {
        care.starvingSince = -1;
        return;
    }
    if (care.starvingSince < 0) {
        care.starvingSince = now;
        return;
    }
    if (static_cast<double>(now - care.starvingSince) >= husbandry_->rules().starveDays * static_cast<double>(kSecondsPerDay)) {
        cancelPath(care);
        if (health_.kill(e, DeathCause::Starvation)) {
            husbandry_->noteStarved(e);
        }
    }
}

// ---- Where it may be ------------------------------------------------------------------------

bool AnimalSystem::tamedMayStand(const AnimalCare* care, CellPos cell) const {
    if (care == nullptr || husbandry_ == nullptr) {
        return true;
    }
    if (care->zone != kNoAnimalZone) {
        return husbandry_->zoneAt(cell) == care->zone;
    }
    if (care->hasHome) {
        const double r = husbandry_->rules().homeRadius;
        return animalCareDist2(static_cast<float>(cell.x) + 0.5f, static_cast<float>(cell.y) + 0.5f,
                               static_cast<float>(care->home.x) + 0.5f, static_cast<float>(care->home.y) + 0.5f) <=
               static_cast<float>(r * r);
    }
    return true;
}

Entity AnimalSystem::edibleItemAt(Entity animal, CellPos cell) const {
    const entt::registry& reg = things_.registry();
    for (const Entity item : things_.itemsAt(cell)) {
        if (reg.valid(item) && reg.all_of<Thing, StackCount>(item) && reg.get<StackCount>(item).count > 0 &&
            husbandry_->animalEats(animal, reg.get<Thing>(item).def)) {
            return item;
        }
    }
    return kNoEntity;
}

// The nearest food in the area the animal may be in: an item it eats, or (for grazers) a plant. The nearest one it can
// walk straight to is `out`; if there is none, the nearest one behind a wall (`blocked`), to be reached by a path.
bool AnimalSystem::findTamedFood(Entity e, Animal& a, const Kind& kind, const AnimalCare& care, Rng& rng, CellPos& out,
                                 bool& isItem, bool& blocked) const {
    (void)a;
    const Position& pos = things_.registry().get<Position>(e);
    const CellPos here = cellOf(pos);
    const int reach = static_cast<int>(husbandry_->rules().itemRadius);
    const int plantReach = static_cast<int>(rules_.grazeRadius);
    bool haveBlocked = false;
    CellPos blockedCell;
    bool blockedItem = false;
    blocked = false;
    for (int r = 0; r <= reach; ++r) {
        const int cells = r == 0 ? 1 : 8 * r;
        const int first = r == 0 ? 0 : static_cast<int>(rng.below(static_cast<uint32_t>(cells)));
        for (int i = 0; i < cells; ++i) {
            const CellPos c = r == 0 ? here : animalCareRingCell(here, r, (first + i) % cells);
            if (!map_.inBounds(c) || !map_.walkable(c) || !tamedMayStand(&care, c)) {
                continue;
            }
            bool item = edibleItemAt(e, c) != kNoEntity;
            if (!item) {
                if (!kind.grazer || r > plantReach || !plants_.has(c)) {
                    continue;
                }
                const DefId plant = plants_.defAt(c);
                if (nutrition_[plant.value] <= 0.0f || plants_.growth(c) < rules_.minPlantGrowth) {
                    continue;
                }
            }
            if (r > 0 && !straightWalkIsClear(map_, pos.x, pos.y, static_cast<float>(c.x) + 0.5f,
                                              static_cast<float>(c.y) + 0.5f, kPawnRadius, pos.level)) {
                if (!haveBlocked) {
                    haveBlocked = true;
                    blockedCell = c;
                    blockedItem = item;
                }
                continue;
            }
            out = c;
            isItem = item;
            return true;
        }
    }
    if (haveBlocked) {
        out = blockedCell;
        isItem = blockedItem;
        blocked = true;
        return true;
    }
    return false;
}

// ---- Walking --------------------------------------------------------------------------------

void AnimalSystem::cancelPath(AnimalCare& care) {
    if (care.path.valid() && pathfinder_ != nullptr) {
        pathfinder_->cancel(care.path);
    }
    care.path = PathTicket{};
}

// A straight walk if the way is clear, else a path (answered a step or more later, see pollPath).
bool AnimalSystem::walkOrPath(Entity e, Animal& a, const Kind& kind, AnimalCare& care, CellPos goal, AnimalMode mode) {
    const int64_t now = time_.seconds;
    const Position pos = things_.registry().get<Position>(e);
    if (walkTo(e, a, kind, static_cast<float>(goal.x) + 0.5f, static_cast<float>(goal.y) + 0.5f, mode)) {
        a.nextThink = now + kAnimalCareWalkCheck;
        return true;
    }
    if (pathfinder_ == nullptr || now < care.noPathUntil || care.path.valid()) {
        return false;
    }
    const PathTicket ticket = pathfinder_->request(cellOf(pos), goal);
    if (pathfinder_->status(ticket) == PathStatus::Failed) {
        pathfinder_->cancel(ticket);
        care.noPathUntil = now + static_cast<int64_t>(husbandry_->rules().repathSeconds);
        return false;
    }
    care.path = ticket;
    care.pathGoal = goal;
    care.pathMode = mode;
    a.mode = AnimalMode::WaitPath;
    a.nextThink = now + 1;
    return true;
}

// True when the animal is free to decide again; false while it waits or has set off along its path.
bool AnimalSystem::pollPath(Entity e, Animal& a, const Kind& kind, AnimalCare& care) {
    entt::registry& reg = things_.registry();
    const int64_t now = time_.seconds;
    if (pathfinder_ == nullptr || !care.path.valid()) {
        care.path = PathTicket{};
        a.mode = AnimalMode::Idle;
        return true;
    }
    const PathStatus status = pathfinder_->status(care.path);
    if (status == PathStatus::Queued) {
        a.nextThink = now + 1;
        return false;
    }
    std::vector<CellPos> route;
    const bool found = status == PathStatus::Found && pathfinder_->takePath(care.path, route);
    if (!found) {
        pathfinder_->cancel(care.path);
    }
    care.path = PathTicket{};
    if (!found) {
        care.noPathUntil = now + static_cast<int64_t>(husbandry_->rules().repathSeconds);
        a.mode = AnimalMode::Idle;
        return true;
    }
    // A tame animal outside its own zone is let in through a fence gate (the handler opening it, as RimWorld's roping).
    const bool outsideZone = care.zone != kNoAnimalZone && husbandry_->zoneAt(cellOf(reg.get<Position>(e))) != care.zone;
    const Position& pos = reg.get<Position>(e);
    const bool shut = std::any_of(route.begin(), route.end(), [&](const CellPos& step) {
        return map_.blocksAnimals(step) && !(outsideZone && map_.isFenceGate(step));
    });
    if (shut) {  // animals can't open doors or cross fences: round them, if there is a way
        route = animalCareWayRound(map_, cellOf(pos), care.pathGoal, outsideZone);
        if (route.empty()) {
            care.noPathUntil = now + static_cast<int64_t>(husbandry_->rules().repathSeconds);
            a.mode = AnimalMode::Idle;
            return true;
        }
    } else {
        smoothPath(map_, pos.x, pos.y, route, pos.level);
    }
    Mover& mover = reg.get<Mover>(e);
    mover.metresPerStep = kind.topSpeed * rules_.wanderSpeed;
    mover.walkTo(pos.x, pos.y, std::move(route));
    a.goal = care.pathGoal;
    a.mode = care.pathMode;
    a.nextThink = now + kAnimalCareWalkCheck;
    return false;
}

// ---- Animal beds (docs/design/husbandry.md, Animal beds) ----------------------------------------

bool AnimalSystem::onOwnBed(Entity e) const {
    if (husbandry_ == nullptr) {
        return false;
    }
    const AnimalCare* care = husbandry_->care(e);
    if (care == nullptr || care->bed == kNoEntity || !husbandry_->bedSuits(e, care->bed)) {
        return false;
    }
    return cellOf(things_.registry().get<Position>(e)) == husbandry_->bedCell(care->bed);
}

bool AnimalSystem::walkToBed(Entity e, Animal& a, const Kind& kind, int64_t now) {
    AnimalCare* care = husbandry_ != nullptr ? husbandry_->careFor(e) : nullptr;
    if (care == nullptr) {
        return false;
    }
    const Entity bed = husbandry_->bedFor(e);
    if (bed == kNoEntity) {
        return false;
    }
    const CellPos cell = husbandry_->bedCell(bed);
    Mover& mover = things_.registry().get<Mover>(e);
    if (a.mode == AnimalMode::WaitPath && care->pathGoal == cell) {
        if (!pollPath(e, a, kind, *care)) {
            return true;  // the path is not answered yet
        }
    }
    if (a.mode == AnimalMode::Wander && a.goal == cell) {
        if (!mover.arrived() && !mover.gaveUp) {
            a.nextThink = now + kAnimalCareWalkCheck;
            return true;
        }
        if (mover.gaveUp) {  // stuck on the way: it lies down where it is and tries again later
            care->noPathUntil = now + static_cast<int64_t>(husbandry_->rules().repathSeconds);
        }
        mover.gaveUp = false;
        mover.path.clear();
        mover.next = 0;
        a.mode = AnimalMode::Idle;
        return false;
    }
    if (now < care->noPathUntil) {
        return false;
    }
    return walkOrPath(e, a, kind, *care, cell, AnimalMode::Wander);
}

// ---- Eating ---------------------------------------------------------------------------------

void AnimalSystem::finishEatingItem(Entity e, Animal& a, const Kind& kind) {
    entt::registry& reg = things_.registry();
    const int64_t now = time_.seconds;
    const Entity item = edibleItemAt(e, a.goal);
    if (item != kNoEntity) {
        const float perUnit = husbandry_->nutritionOf(reg.get<Thing>(item).def);
        const int count = reg.get<StackCount>(item).count;
        const float cap = capacity(kind, now - a.bornAt);
        const float want = std::max(0.0f, cap * rules_.fullAt - foodLevel(e));
        const int units = std::clamp(static_cast<int>(std::ceil(want / perUnit)), 1, count);
        addFood(e, perUnit * static_cast<float>(units));
        if (units >= count) {
            things_.destroy(item);
        } else {
            reg.get<StackCount>(item).count = count - units;
        }
    }
    a.mode = AnimalMode::Idle;
}

// ---- Deciding -------------------------------------------------------------------------------

bool AnimalSystem::followDrafted(Entity e, Animal& a, const Kind& kind, AnimalCare& care) {
    const entt::registry& reg = things_.registry();
    const Position pos = reg.get<Position>(e);
    float best = kAnimalCareFollowRange * kAnimalCareFollowRange;
    CellPos goal;
    bool found = false;
    for (const auto [pawn, fighter, at] : reg.view<const Fighter, const Position>().each()) {
        if (!fighter.drafted || at.level != pos.level) {
            continue;
        }
        const float d2 = animalCareDist2(at.x, at.y, pos.x, pos.y);
        if (d2 < best) {
            best = d2;
            goal = cellOf(at);
            found = true;
        }
    }
    if (!found) {
        return false;
    }
    if (best <= kAnimalCareFollowClose * kAnimalCareFollowClose) {
        a.mode = AnimalMode::Idle;
        a.nextThink = time_.seconds + kAnimalCareWalkCheck;
        return true;
    }
    if (walkOrPath(e, a, kind, care, goal, AnimalMode::Wander)) {
        a.nextThink = std::min(a.nextThink, time_.seconds + kAnimalCareWalkCheck);
        return true;
    }
    return false;
}

void AnimalSystem::decideTamed(Entity e, Animal& a, const Kind& kind, Rng& rng) {
    entt::registry& reg = things_.registry();
    const int64_t now = time_.seconds;
    const Position pos = reg.get<Position>(e);
    const float cap = capacity(kind, now - a.bornAt);
    AnimalCare* care = husbandry_->careFor(e);
    if (care == nullptr) {
        a.nextThink = now + kSecondsPerHour;
        return;
    }

    // Hungry: eat what is close, hay and kibble as well as plants.
    if (a.food < rules_.hungryBelow * cap) {
        a.feeding = true;
    } else if (a.food >= rules_.fullAt * cap) {
        a.feeding = false;
    }
    if (a.feeding) {
        CellPos food;
        bool item = false;
        bool blocked = false;
        if (findTamedFood(e, a, kind, *care, rng, food, item, blocked)) {
            if (!blocked && cellOf(pos) == food) {
                a.goal = food;
                a.mode = item ? AnimalMode::EatItem : AnimalMode::Eat;
                a.until = now + rules_.eatSeconds;
                a.nextThink = a.until;
                return;
            }
            if (walkOrPath(e, a, kind, *care, food, item ? AnimalMode::GoToItem : AnimalMode::GoToFood)) {
                return;
            }
        }
    }

    // Obedience: while a colonist is drafted the animal keeps close to the nearest one.
    if (husbandry_->learned(e, Trainable::Obedience) && followDrafted(e, a, kind, *care)) {
        return;
    }

    // Outside the zone, or too far from home: walk back to the nearest spot it may stand on.
    const CellPos here = cellOf(pos);
    if (!tamedMayStand(care, here)) {
        CellPos target = care->home;
        if (care->zone != kNoAnimalZone) {
            if (const AnimalZone* zone = husbandry_->findZone(care->zone)) {
                float best = 0.0f;
                bool any = false;
                for (const CellPos& c : zone->cells) {
                    const float d = animalCareDist2(static_cast<float>(c.x) + 0.5f, static_cast<float>(c.y) + 0.5f, pos.x, pos.y);
                    if (!any || d < best) {
                        best = d;
                        target = c;
                        any = true;
                    }
                }
            }
        }
        if (care->hasHome || care->zone != kNoAnimalZone) {
            if (walkOrPath(e, a, kind, *care, target, AnimalMode::Wander)) {
                return;
            }
        }
    }

    // Now and then it goes to somebody it likes, to be petted (AnimalWays.cpp).
    if (startNuzzle(e, a, kind, rng)) {
        return;
    }

    // Wander about where it may be.
    const bool zoned = care->zone != kNoAnimalZone;
    const float reachMax = a.feeding ? 2.0f * rules_.wanderMax : rules_.wanderMax;
    const float reachMin = zoned ? kAnimalCarePenWander : rules_.wanderMin;
    if (rng.unit() < rules_.wanderChance) {
        for (int tries = 0; tries < kAnimalCareTries; ++tries) {
            float dx = rng.range(-reachMax, reachMax);
            float dy = rng.range(-reachMax, reachMax);
            const bool joins = tries < 3 && flockSpot(e, kind, rng, dx, dy);  // sheep keep together
            const float d2 = dx * dx + dy * dy;
            if (!joins && (d2 < reachMin * reachMin || d2 > reachMax * reachMax)) {
                continue;
            }
            const CellPos target{static_cast<int>(std::floor(pos.x + dx)), static_cast<int>(std::floor(pos.y + dy)), pos.level};
            if (!tamedMayStand(care, target)) {
                continue;
            }
            if (walkTo(e, a, kind, pos.x + dx, pos.y + dy, AnimalMode::Wander)) {
                a.nextThink = now + kAnimalCareWalkCheck;
                return;
            }
        }
    }
    a.mode = AnimalMode::Idle;
    a.until = now + rules_.idleMin + static_cast<int64_t>(rng.below(static_cast<uint32_t>(rules_.idleMax - rules_.idleMin + 1)));
    a.nextThink = a.until;
}

}  // namespace colony
