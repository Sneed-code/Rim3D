#include "ColonySim/Animals.h"

#include "ColonySim/Combat.h"
#include "ColonySim/Cover.h"
#include "ColonySim/Doors.h"
#include "ColonySim/Health.h"
#include "ColonySim/Map.h"
#include "ColonySim/Melee.h"
#include "ColonySim/Movement.h"
#include "ColonySim/Pathfinder.h"
#include "ColonySim/Regions.h"
#include "ColonySim/Things.h"

#include <algorithm>
#include <cmath>
#include <utility>
#include <vector>

// How hive insects find their way (docs/design/monsters.md "Insects think"). Other animals run straight at what they are
// after and go round at random when something is in the way; an insect takes a path, breaks the door it leads through, and
// breaks a wall when there is no way in at all. RimWorld: insects attack structures in their way once they are after someone.

namespace colony {

namespace {

constexpr int kTrackAskEvery = 15;       // steps between two paths for one insect, at least
constexpr int kTrackRetry = 90;          // and after it found no way at all
constexpr int kTrackBreakLook = 45;      // breaking a door, it looks this often whether there is another way by now
constexpr float kTrackBreakReach = 1.0f; // metres from a building's face at which it hits it
constexpr float kTrackMoved = 2.0f;      // it asks again once its enemy is this far from where the path goes...
constexpr float kTrackMovedShare = 0.25f; // ... or this share of the way still to go, if that is more
constexpr float kTrackSearchSpeed = 0.7f; // share of its top speed on the way to a noise
constexpr float kTrackHomeSpeed = 0.4f;
constexpr float kTrackSpot = 12.0f;      // going to look at a noise, it goes for a colonist it sees this near
constexpr int kTrackLookSeconds = 25;    // and looks about for so long once there
constexpr int kTrackWallReach = 40;      // metres round its enemy in which it looks for a wall to break through

bool trackWalkDone(const Mover& mover) {
    return mover.gaveUp || mover.arrived();
}

void trackStop(Mover& mover) {
    mover.path.clear();
    mover.next = 0;
    mover.gaveUp = false;
}

// Metres from (x, y) to the nearest point of a building's footprint, which comes back in (nx, ny).
float trackFaceOf(const CellRect& r, float x, float y, float& nx, float& ny) {
    nx = std::clamp(x, static_cast<float>(r.minX), static_cast<float>(r.minX + r.sizeX));
    ny = std::clamp(y, static_cast<float>(r.minY), static_cast<float>(r.minY + r.sizeY));
    return std::hypot(x - nx, y - ny);
}

}  // namespace

bool AnimalSystem::onErrand(Entity animal) const {
    const InsectTrack* t = things_.registry().try_get<InsectTrack>(animal);
    return t != nullptr && t->phase != TrackPhase::None && t->task != TrackTask::Chase;
}

float AnimalSystem::hearingOf(DefId gun) const {
    const float own = gun.valid() && gun.value < noise_.size() ? noise_[gun.value] : 0.0f;
    return own > 0.0f ? std::min(own, rules_.hearShot) : rules_.hearShot;
}

void AnimalSystem::dropTrack(Entity e) {
    InsectTrack* t = things_.registry().try_get<InsectTrack>(e);
    if (t == nullptr) {
        return;
    }
    if (t->path.valid() && pathfinder_ != nullptr) {
        pathfinder_->cancel(t->path);
    }
    const int64_t again = t->again;
    *t = InsectTrack{};
    t->again = again;
}

// The shut door at a cell, or none.
Entity AnimalSystem::shutDoorAt(CellPos c) const {
    if (!map_.isDoor(c)) {
        return kNoEntity;
    }
    const entt::registry& reg = things_.registry();
    const Entity e = map_.buildingAt(c);
    const Door* door = e != kNoEntity && reg.valid(e) ? reg.try_get<Door>(e) : nullptr;
    return door != nullptr && !door->open ? e : kNoEntity;
}

bool AnimalSystem::askTrack(Entity e, InsectTrack& t, CellPos goal, int64_t now) {
    if (t.path.valid()) {
        pathfinder_->cancel(t.path);
        t.path = PathTicket{};
    }
    t.goal = goal;
    t.again = now + kTrackAskEvery;
    const PathTicket ticket = pathfinder_->request(cellOf(things_.registry().get<Position>(e)), goal);
    if (pathfinder_->status(ticket) == PathStatus::Failed) {
        pathfinder_->cancel(ticket);
        t.phase = TrackPhase::None;
        return false;
    }
    t.path = ticket;
    t.phase = TrackPhase::Wait;
    return true;
}

// The path has come: it sets off along it, as far as the first shut door (which it will have to break).
void AnimalSystem::takeTrack(Entity e, Animal& a, const Kind& kind, InsectTrack& t, float speedShare, AnimalMode mode) {
    entt::registry& reg = things_.registry();
    std::vector<CellPos> route;
    const bool found = pathfinder_->takePath(t.path, route);
    if (!found) {
        pathfinder_->cancel(t.path);
    }
    t.path = PathTicket{};
    if (!found) {
        t.phase = TrackPhase::None;
        t.blocker = kNoEntity;
        t.again = time_.seconds + kTrackRetry;
        return;
    }
    const Position& pos = reg.get<Position>(e);
    CellPos at = cellOf(pos);
    for (size_t i = 0; i < route.size(); ++i) {
        // Calm it goes no further than a door or fence. After its enemy it runs through a fence (chaseStep) and breaks a door.
        const Entity door = shutDoorAt(route[i]);
        if (door != kNoEntity || (t.task != TrackTask::Chase && map_.blocksAnimals(route[i]))) {
            t.blocker = door;
            route.resize(i);
            break;
        }
        at = route[i];
    }
    Mover& mover = reg.get<Mover>(e);
    t.phase = TrackPhase::Follow;
    a.goal = at;
    a.mode = mode;
    if (route.empty()) {
        trackStop(mover);
        return;
    }
    smoothPath(map_, pos.x, pos.y, route, pos.level);
    mover.gaveUp = false;
    mover.metresPerStep = kind.topSpeed * speedShare;
    mover.walkTo(pos.x, pos.y, std::move(route));
}

// No way in at all: the building it can break through, from the side it can get to, on the straightest line it finds from
// its enemy out to where it stands (then on lines to either side of that). `stand` is the cell to break it from.
Entity AnimalSystem::wallBetween(Entity e, CellPos goal, CellPos& stand) const {
    const entt::registry& reg = things_.registry();
    const Position& pos = reg.get<Position>(e);
    const CellPos here = cellOf(pos);
    const float ahead = std::atan2(pos.y - (static_cast<float>(goal.y) + 0.5f), pos.x - (static_cast<float>(goal.x) + 0.5f));
    for (const float turn : {0.0f, 0.4f, -0.4f, 0.8f, -0.8f, 1.6f, -1.6f, 2.4f, -2.4f, 3.14f}) {
        const float dx = std::cos(ahead + turn);
        const float dy = std::sin(ahead + turn);
        CellPos last = goal;
        for (int i = 1; i <= kTrackWallReach * 4; ++i) {  // a quarter metre at a time
            const float along = static_cast<float>(i) * 0.25f;
            const CellPos c{static_cast<int>(std::floor(static_cast<float>(goal.x) + 0.5f + dx * along)),
                            static_cast<int>(std::floor(static_cast<float>(goal.y) + 0.5f + dy * along)), goal.level};
            if (c == last) {
                continue;
            }
            const CellPos before = last;
            last = c;
            if (!map_.inBounds(c)) {
                break;
            }
            if (map_.walkable(c) && !map_.walkable(before) && (c.x == before.x || c.y == before.y) && map_.regions().canReach(here, c)) {
                const Entity wall = map_.buildingAt(before);
                const HitPoints* hp = wall != kNoEntity && reg.valid(wall) ? reg.try_get<HitPoints>(wall) : nullptr;
                if (hp != nullptr && hp->current > 0 && reg.all_of<Footprint>(wall)) {
                    stand = c;
                    return wall;
                }
                break;  // bare rock on this line
            }
        }
    }
    return kNoEntity;
}

// One look of an insect that is after someone out of its reach. False: there is a straight way, or none at all, and the
// plain chase has it.
bool AnimalSystem::trackChase(Entity e, Animal& a, const Kind& kind, Entity enemy, int64_t now) {
    if (pathfinder_ == nullptr || melee_ == nullptr) {
        return false;
    }
    entt::registry& reg = things_.registry();
    const Position& pos = reg.get<Position>(e);
    const Position& target = reg.get<Position>(enemy);
    const CellPos goal = cellOf(target);
    const float gx = static_cast<float>(goal.x) + 0.5f;
    const float gy = static_cast<float>(goal.y) + 0.5f;
    if (goal.level == pos.level && straightWalkIsClear(map_, pos.x, pos.y, gx, gy, kPawnRadius, pos.level) && !animalLineCrossesDoor(map_, pos.x, pos.y, gx, gy, pos.level)) {
        dropTrack(e);
        return false;
    }
    InsectTrack& t = reg.get_or_emplace<InsectTrack>(e);
    if (t.task != TrackTask::Chase) {
        dropTrack(e);
        t.again = 0;
    }
    Mover& mover = reg.get<Mover>(e);
    if (t.phase == TrackPhase::Follow && trackWalkDone(mover)) {
        trackStop(mover);
        t.phase = t.blocker != kNoEntity ? TrackPhase::Break : TrackPhase::None;
        t.again = t.blocker != kNoEntity ? now + kTrackBreakLook : t.again;
    }
    if (t.phase == TrackPhase::Break) {
        const bool stands = things_.spawned(t.blocker) && reg.all_of<Footprint, HitPoints>(t.blocker);
        const Door* door = stands ? reg.try_get<Door>(t.blocker) : nullptr;
        float nx = 0.0f;
        float ny = 0.0f;
        const float gap = stands ? trackFaceOf(reg.get<Footprint>(t.blocker).rect(), pos.x, pos.y, nx, ny) : 0.0f;
        if (!stands || (door != nullptr && door->open) || gap > kTrackBreakReach || now >= t.again) {
            t.phase = TrackPhase::None;  // through, or time to look for another way
            t.blocker = kNoEntity;
            t.again = 0;
        } else {
            faceToward(e, nx, ny);
            a.mode = AnimalMode::Chase;
            if (melee_->ready(e)) {
                melee_->attack(e, kNoEntity, true);  // a swing at what is in front (FighterSystem::attackBuilding does the same)
            }
            a.nextThink = now + 1;
            return true;
        }
    }
    if (t.phase == TrackPhase::Follow) {
        const float moved = std::hypot(static_cast<float>(t.goal.x) + 0.5f - target.x, static_cast<float>(t.goal.y) + 0.5f - target.y);
        const float left = std::hypot(pos.x - target.x, pos.y - target.y);
        // (With a wall to break the path goes to the wall, not to the enemy: it finishes that first.)
        if (t.blocker == kNoEntity && moved > std::max(kTrackMoved, left * kTrackMovedShare) && now >= t.again) {
            askTrack(e, t, goal, now);  // it runs on along the old path meanwhile
        }
    } else if (t.phase == TrackPhase::None && now >= t.again) {
        t.blocker = kNoEntity;
        if (!map_.walkable(goal) || !askTrack(e, t, goal, now)) {
            CellPos stand;
            const Entity wall = wallBetween(e, goal, stand);
            if (wall != kNoEntity && askTrack(e, t, stand, now)) {
                t.blocker = wall;
            } else {
                t.phase = TrackPhase::None;
                t.again = now + kTrackRetry;
            }
        }
    }
    if (t.phase == TrackPhase::Wait && pathfinder_->status(t.path) != PathStatus::Queued) {
        takeTrack(e, a, kind, t, 1.0f, AnimalMode::Chase);
    }
    if (t.phase == TrackPhase::None) {
        return false;
    }
    a.mode = AnimalMode::Chase;
    a.nextThink = now + 1;
    return true;
}

bool AnimalSystem::investigate(Entity animal, CellPos cell) {
    return sendTrack(animal, cell, TrackTask::Search);
}

bool AnimalSystem::sendTrack(Entity animal, CellPos cell, TrackTask task) {
    entt::registry& reg = things_.registry();
    const Kind* kind = kindOf(animal);
    if (kind == nullptr || !kind->tracker || pathfinder_ == nullptr || !things_.spawned(animal) || !reg.all_of<Mover, Position, Animal>(animal) ||
        health_.incapacitated(animal) || !map_.inBounds(cell)) {
        return false;
    }
    Animal& a = reg.get<Animal>(animal);
    if (!a.started || a.temper != AnimalTemper::Calm || a.burrow != BurrowPhase::None ||
        (a.mode != AnimalMode::Idle && a.mode != AnimalMode::Wander && a.mode != AnimalMode::Sleep && a.mode != AnimalMode::Alert)) {
        return false;
    }
    // A noise from inside rock or a building: to the open cell nearest it.
    const CellPos here = cellOf(reg.get<Position>(animal));
    CellPos goal = cell;
    bool open = false;
    for (int r = 0; r <= 3 && !open; ++r) {
        for (int y = -r; y <= r && !open; ++y) {
            for (int x = -r; x <= r && !open; ++x) {
                const CellPos c{cell.x + x, cell.y + y, cell.level};
                if (std::max(std::abs(x), std::abs(y)) == r && map_.inBounds(c) && map_.walkable(c) && map_.regions().canReach(here, c)) {
                    goal = c;
                    open = true;
                }
            }
        }
    }
    if (!open) {
        return false;
    }
    wake(animal);
    dropTrack(animal);
    InsectTrack& t = reg.get_or_emplace<InsectTrack>(animal);
    t.task = task;
    if (!askTrack(animal, t, goal, time_.seconds)) {
        t.task = TrackTask::Chase;
        return false;
    }
    trackStop(reg.get<Mover>(animal));
    a.mode = AnimalMode::Wander;
    a.nextThink = time_.seconds + 1;
    return true;
}

// One look of a calm insect on its way to a noise, or home. False: it has nothing of the kind to do.
bool AnimalSystem::searchStep(Entity e, Animal& a, const Kind& kind, int64_t now) {
    entt::registry& reg = things_.registry();
    InsectTrack* t = reg.try_get<InsectTrack>(e);
    if (t == nullptr || t->phase == TrackPhase::None) {
        return false;
    }
    if (t->task == TrackTask::Chase || a.mode != AnimalMode::Wander || pathfinder_ == nullptr) {
        dropTrack(e);
        return false;
    }
    const bool search = t->task == TrackTask::Search;
    const Position& pos = reg.get<Position>(e);
    if (search && !peace_) {
        const Entity seen = nearestColonist(e, kTrackSpot);
        if (seen != kNoEntity) {
            const Position& q = reg.get<Position>(seen);
            const Posture* posture = reg.try_get<Posture>(seen);
            if (map_.cover().lineOfSight(Viewpoint{pos.x, pos.y, pos.level, Stance::Standing},
                                         Viewpoint{q.x, q.y, q.level, posture != nullptr ? posture->stance : Stance::Standing})) {
                dropTrack(e);
                enrage(e, AnimalTemper::Manhunter, seen);
                return true;
            }
        }
    }
    if (t->phase == TrackPhase::Wait) {
        if (pathfinder_->status(t->path) == PathStatus::Queued) {
            a.nextThink = now + 1;
            return true;
        }
        takeTrack(e, a, kind, *t, search ? kTrackSearchSpeed : kTrackHomeSpeed, AnimalMode::Wander);
        if (t->phase == TrackPhase::None) {
            dropTrack(e);
            a.mode = AnimalMode::Idle;
            return false;
        }
    }
    Mover& mover = reg.get<Mover>(e);
    if (trackWalkDone(mover)) {
        const CellPos goal = t->goal;
        dropTrack(e);
        trackStop(mover);
        a.mode = AnimalMode::Idle;
        if (!search) {
            return false;
        }
        lookUp(e, a, static_cast<float>(goal.x) + 0.5f, static_cast<float>(goal.y) + 0.5f, kTrackLookSeconds);
        return true;
    }
    a.nextThink = now + 3;
    return true;
}

}  // namespace colony
