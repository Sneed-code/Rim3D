// The city's children (docs/design/town-children.md).
#include "ColonySim/TownChildren.h"

#include "ColonySim/CityGround.h"
#include "ColonySim/Clock.h"
#include "ColonySim/Defs.h"
#include "ColonySim/Events.h"
#include "ColonySim/Health.h"
#include "ColonySim/Map.h"
#include "ColonySim/Movement.h"
#include "ColonySim/Regions.h"
#include "ColonySim/Things.h"
#include "ColonySim/Trade.h"

#include <algorithm>
#include <cmath>

namespace colony {

namespace {

constexpr int kChildStepsPerSecond = 30;
constexpr int kChildPathBudget = 1500;
constexpr float kChildRadius = 0.22f;
constexpr float kChildBeside = 0.75f;  // metres from the grown-up's middle to the child's
constexpr float kChildRoom = 0.6f;     // from anybody else's

float childDistance(CellPos c, float x, float y) {
    return std::hypot(static_cast<float>(c.x) + 0.5f - x, static_cast<float>(c.y) + 0.5f - y);
}

CellPos childCell(float x, float y) {
    return CellPos{static_cast<int>(std::floor(x)), static_cast<int>(std::floor(y)), 0};
}

}  // namespace

const char* childDoingName(ChildDoing doing) {
    switch (doing) {
        case ChildDoing::Indoors: return "Indoors";
        case ChildDoing::WithAdult: return "WithAdult";
        case ChildDoing::ToPlay: return "ToPlay";
        case ChildDoing::Play: return "Play";
        case ChildDoing::Sit: return "Sit";
        case ChildDoing::Home: return "Home";
        case ChildDoing::Shelter: return "Shelter";
    }
    return "?";
}

TownChildrenRules TownChildrenRules::read(const DefDatabase& defs) {
    TownChildrenRules r;
    const Def* rules = defs.find("Rules", "TownChildrenRules");
    if (rules == nullptr) {
        return r;
    }
    r.present = true;
    const auto num = [&](const char* key, float& out, float least) { out = std::max(least, static_cast<float>(rules->number(key, out))); };
    r.most = std::clamp(static_cast<int>(rules->integer("most", r.most)), 0, kMostEver);
    r.fromHour = std::clamp(static_cast<int>(rules->integer("fromHour", r.fromHour)), 0, 23);
    r.toHour = std::clamp(static_cast<int>(rules->integer("toHour", r.toHour)), 0, 24);
    r.calmSeconds = std::max(1, static_cast<int>(rules->integer("calmSeconds", r.calmSeconds)));
    num("walkSpeed", r.walkSpeed, 0.1f);
    num("runSpeed", r.runSpeed, 0.1f);
    num("doorRange", r.doorRange, 1.0f);
    num("playRange", r.playRange, 1.0f);
    num("companionRange", r.companionRange, 1.0f);
    num("marketDistance", r.marketDistance, 0.0f);
    num("arenaDistance", r.arenaDistance, 0.0f);
    num("shotRange", r.shotRange, 0.0f);
    num("fightRange", r.fightRange, 0.0f);
    for (size_t i = 0; i < rules->count("looks"); ++i) {
        r.looks.push_back(rules->textAt("looks", i));
    }
    return r;
}

TownChildren::TownChildren(const Things& things, Map& map, const TradeSystem& trade, const DefDatabase& defs, const GameTime& time, uint64_t seed)
    : things_(things), map_(map), trade_(trade), time_(time), rules_(TownChildrenRules::read(defs)), rng_(seed, 0x6B696473u), paths_(map) {}

int TownChildren::seconds(int least, int most) {
    return least + static_cast<int>(rng_.below(static_cast<uint32_t>(most - least + 1)));
}

bool TownChildren::offLimits(float x, float y) const {
    if (arena_.x >= 0 && childDistance(arena_, x, y) < rules_.arenaDistance) {
        return true;
    }
    return std::any_of(keepAway_.begin(), keepAway_.end(), [&](CellPos c) { return childDistance(c, x, y) < rules_.marketDistance; });
}

void TownChildren::setCity(const CityGround& city) {
    children_.clear();
    playPlaces_.clear();
    keepAway_.clear();
    arena_ = city.arena.present() ? city.arena.centre : CellPos{-1, -1, 0};
    if (city.hasMarket) {
        keepAway_ = city.market.stalls;
        keepAway_.insert(keepAway_.end(), city.market.guards.begin(), city.market.guards.end());
        keepAway_.push_back(city.market.dealer);
    }
    const auto fits = [&](CellPos c) { return !offLimits(static_cast<float>(c.x) + 0.5f, static_cast<float>(c.y) + 0.5f); };
    for (const CrowdPlace& p : city.places) {
        if ((p.action == "walk" || p.action == "stand") && fits(p.cell)) {
            playPlaces_.push_back(p.cell);
        }
    }
    std::vector<CellPos> doors;
    for (const CellPos& c : city.doors) {
        if (fits(c) && childDistance(c, static_cast<float>(city.arrival.x), static_cast<float>(city.arrival.y)) <= rules_.doorRange) {
            doors.push_back(c);
        }
    }
    const size_t many = std::min({static_cast<size_t>(rules_.most), rules_.looks.size(), doors.size()});
    for (size_t i = 0; i < many; ++i) {
        const size_t pick = rng_.below(static_cast<uint32_t>(doors.size()));
        TownChild c;
        c.look = rules_.looks[i];
        c.door = doors[pick];
        doors.erase(doors.begin() + static_cast<std::ptrdiff_t>(pick));
        c.x = static_cast<float>(c.door.x) + 0.5f;
        c.y = static_cast<float>(c.door.y) + 0.5f;
        c.until = time_.steps + static_cast<int64_t>(seconds(2, 40)) * kChildStepsPerSecond;
        children_.push_back(std::move(c));
    }
    // Their ways go round where they may not be: every cell there, and a metre round it, costs as much as a cell can.
    offCosts_.assign(static_cast<size_t>(map_.width()) * static_cast<size_t>(map_.height()), 0);
    for (int y = 0; y < map_.height(); ++y) {
        for (int x = 0; x < map_.width(); ++x) {
            const float mx = static_cast<float>(x) + 0.5f;
            const float my = static_cast<float>(y) + 0.5f;
            if (offLimits(mx, my) || offLimits(mx - 1.0f, my) || offLimits(mx + 1.0f, my) || offLimits(mx, my - 1.0f) || offLimits(mx, my + 1.0f)) {
                offCosts_[static_cast<size_t>(map_.index(CellPos{x, y, 0}))] = 255;
            }
        }
    }
    paths_.setHazards(&offCosts_);
}

const Visit* TownChildren::town() const {
    for (const Visit& v : trade_.state().visits) {
        if (v.kind == VisitKind::Settlement) {
            return &v;
        }
    }
    return nullptr;
}

// Anything that could hurt somebody near one of them. The pit's own bouts are out of `fightRange` by where they may go.
bool TownChildren::danger(const std::vector<Event>& events, size_t firstEvent) const {
    const entt::registry& reg = things_.registry();
    for (size_t i = firstEvent; i < events.size(); ++i) {
        const Event& e = events[i];
        float range = 0.0f;
        switch (e.type) {
            case EventType::ShotFired:
            case EventType::ProjectileHit:
            case EventType::GrenadeThrown:
            case EventType::Explosion: range = rules_.shotRange; break;
            case EventType::MeleeSwing:
            case EventType::MeleeHit:
            case EventType::PawnInjured:
            case EventType::PawnPartLost:
            case EventType::PawnDowned:
            case EventType::PawnDied:
            case EventType::PawnKnockedDown:
            case EventType::PawnCaughtFire:
            case EventType::FireStarted: range = rules_.fightRange; break;
            default: continue;
        }
        float x = e.x;
        float y = e.y;
        const Position* at = e.thing != kNoEntity && reg.valid(e.thing) ? reg.try_get<Position>(e.thing) : nullptr;
        if (at != nullptr) {
            x = at->x;
            y = at->y;
        } else if (x == 0.0f && y == 0.0f) {
            x = static_cast<float>(e.cell.x);
            y = static_cast<float>(e.cell.y);
        }
        for (const TownChild& c : children_) {
            if (c.doing != ChildDoing::Indoors && std::hypot(c.x - x, c.y - y) < range) {
                return true;
            }
            if (childDistance(c.door, x, y) < range) {
                return true;  // nor do they come out into it
            }
        }
    }
    return false;
}

// One of the town's ordinary people, up and well, who is not on the way to a place children don't go.
bool TownChildren::companionFit(Entity adult) const {
    const entt::registry& reg = things_.registry();
    if (adult == kNoEntity || !things_.spawned(adult)) {
        return false;
    }
    const Visitor* v = reg.try_get<Visitor>(adult);
    const Health* h = reg.try_get<Health>(adult);
    const Visit* home = town();
    if (v == nullptr || home == nullptr || v->visit != home->id || v->role != VisitorRole::Visitor || (h != nullptr && h->incapacitated())) {
        return false;
    }
    const Position& at = reg.get<Position>(adult);
    return at.level == 0 && !offLimits(at.x, at.y);
}

void TownChildren::enter(TownChild& c, ChildDoing doing, int secondsLong) {
    c.doing = doing;
    c.until = time_.steps + static_cast<int64_t>(secondsLong) * kChildStepsPerSecond;
    if (doing != ChildDoing::WithAdult) {
        c.adult = kNoEntity;
    }
}

void TownChildren::goTo(TownChild& c, CellPos goal) {
    paths_.cancel(c.ticket);
    c.path.clear();
    c.next = 0;
    c.goal = goal;
    c.ticket = paths_.request(childCell(c.x, c.y), goal);
    c.askAgain = time_.steps + 2 * kChildStepsPerSecond;
}

void TownChildren::decide(TownChild& c) {
    const uint32_t roll = rng_.below(100);
    if (roll < 45) {
        const Visit* home = town();
        Entity best = kNoEntity;
        float nearest = rules_.companionRange;
        if (home != nullptr) {
            for (const Entity m : home->members) {
                const bool taken = std::any_of(children_.begin(), children_.end(), [&](const TownChild& o) { return o.adult == m; });
                if (taken || !companionFit(m)) {
                    continue;
                }
                const Position& at = things_.registry().get<Position>(m);
                const float d = std::hypot(at.x - c.x, at.y - c.y);
                if (d < nearest) {
                    nearest = d;
                    best = m;
                }
            }
        }
        if (best != kNoEntity) {
            enter(c, ChildDoing::WithAdult, seconds(60, 180));
            c.adult = best;
            c.path.clear();
            c.askAgain = 0;
            return;
        }
    }
    if (roll < 80 && !playPlaces_.empty()) {
        // Beside one who plays already, or somewhere open not far from its own door.
        for (const TownChild& o : children_) {
            if (&o != &c && (o.doing == ChildDoing::Play || o.doing == ChildDoing::ToPlay) && childDistance(o.goal, static_cast<float>(c.door.x), static_cast<float>(c.door.y)) < rules_.playRange) {
                for (const CellPos step : {CellPos{2, 0, 0}, CellPos{-2, 0, 0}, CellPos{0, 2, 0}, CellPos{0, -2, 0}}) {
                    const CellPos beside{o.goal.x + step.x, o.goal.y + step.y, 0};
                    const float bx = static_cast<float>(beside.x) + 0.5f;
                    const float by = static_cast<float>(beside.y) + 0.5f;
                    const bool free = std::none_of(children_.begin(), children_.end(), [&](const TownChild& p) { return &p != &c && p.goal == beside; });
                    if (free && map_.inBounds(beside) && !offLimits(bx, by) && pawnFitsAt(map_, bx, by, kChildRadius) && map_.regions().canReach(c.door, beside)) {
                        enter(c, ChildDoing::ToPlay, 120);
                        goTo(c, beside);
                        return;
                    }
                }
            }
        }
        std::vector<CellPos> nearby;  // the city is large: a place drawn out of all of them would hardly ever be near the door
        for (const CellPos& p : playPlaces_) {
            if (childDistance(p, static_cast<float>(c.door.x), static_cast<float>(c.door.y)) < rules_.playRange && map_.walkable(p)) {
                nearby.push_back(p);
            }
        }
        if (!nearby.empty()) {
            enter(c, ChildDoing::ToPlay, 120);
            goTo(c, nearby[rng_.below(static_cast<uint32_t>(nearby.size()))]);
            return;
        }
    }
    if (roll < 90 && childDistance(c.door, c.x, c.y) < 1.0f) {
        enter(c, ChildDoing::Sit, seconds(40, 120));
        return;
    }
    enter(c, ChildDoing::Home, 600);
    goTo(c, c.door);
}

// A step straight towards a point, and whether it is there. The caller sees to walls and to where children don't go.
bool TownChildren::moveTowards(TownChild& c, float x, float y, float speed) {
    const float dx = x - c.x;
    const float dy = y - c.y;
    const float d = std::hypot(dx, dy);
    const float stride = speed / static_cast<float>(kChildStepsPerSecond);
    if (d < 0.02f) {
        return true;
    }
    const float go = std::min(stride, d);
    c.x += dx / d * go;
    c.y += dy / d * go;
    c.speed = go * static_cast<float>(kChildStepsPerSecond);
    c.yaw = std::atan2(dy, dx);
    return d <= stride;
}

// Whether a way goes into a place children don't go. One that only leads out of it is fine.
bool TownChildren::goesAstray(float x, float y, const std::vector<CellPos>& path) const {
    bool inside = offLimits(x, y);
    for (const CellPos& cell : path) {
        float tx = 0.0f;
        float ty = 0.0f;
        cellWalkPoint(map_, cell, tx, ty);
        const int parts = std::max(1, static_cast<int>(std::ceil(std::hypot(tx - x, ty - y) / 0.5f)));
        for (int i = 1; i <= parts; ++i) {
            const float t = static_cast<float>(i) / static_cast<float>(parts);
            const bool now = offLimits(x + (tx - x) * t, y + (ty - y) * t);
            if (now && !inside) {
                return true;
            }
            inside = now;
        }
        x = tx;
        y = ty;
    }
    return false;
}

bool TownChildren::follow(TownChild& c, float speed) {
    if (c.path.empty()) {
        const PathStatus status = paths_.status(c.ticket);
        if (status == PathStatus::Found) {
            paths_.takePath(c.ticket, c.path);
            c.ticket = PathTicket{};
            c.next = 0;
            if (goesAstray(c.x, c.y, c.path)) {
                if (c.doing != ChildDoing::Home && c.doing != ChildDoing::Shelter) {
                    enter(c, ChildDoing::Home, 600);  // not there, then
                    goTo(c, c.door);
                    return false;
                }
                // The quick search keeps to one belt of ground; the slow one finds the way round. Rare, and never far.
                // Without any way round it goes home all the same.
                std::vector<CellPos> round;
                if (paths_.findPathFullGrid(childCell(c.x, c.y), c.goal, round)) {
                    c.path = std::move(round);
                }
            }
            std::vector<CellPos> straight = c.path;
            smoothPath(map_, c.x, c.y, straight, 0);
            if (!goesAstray(c.x, c.y, straight)) {
                c.path = std::move(straight);  // else it keeps to the cells, which go round
            }
            if (c.path.empty()) {
                return true;  // it stands there already
            }
        } else {
            if (status != PathStatus::Queued && time_.steps >= c.askAgain) {
                goTo(c, c.goal);
            }
            return false;
        }
    }
    if (c.next >= c.path.size()) {
        return true;
    }
    float x = 0.0f;
    float y = 0.0f;
    cellWalkPoint(map_, c.path[c.next], x, y);
    if (moveTowards(c, x, y, speed)) {
        ++c.next;
    }
    return c.next >= c.path.size();
}

// Nobody walks through a child or a child through anybody: it steps aside, where there is room.
void TownChildren::giveWay(TownChild& c) {
    float px = 0.0f;
    float py = 0.0f;
    const auto from = [&](float x, float y) {
        const float dx = c.x - x;
        const float dy = c.y - y;
        const float d = std::hypot(dx, dy);
        if (d < kChildRoom && d > 0.001f) {
            px += dx / d * (kChildRoom - d);
            py += dy / d * (kChildRoom - d);
        }
    };
    for (const auto [e, pos, body] : things_.registry().view<const Position, const Health>().each()) {
        (void)e;
        (void)body;
        if (pos.level == 0) {
            from(pos.x, pos.y);
        }
    }
    for (const TownChild& o : children_) {
        if (&o != &c && o.doing != ChildDoing::Indoors) {
            from(o.x, o.y);
        }
    }
    const float push = std::hypot(px, py);
    if (push < 0.001f) {
        return;
    }
    const float most = 1.2f / static_cast<float>(kChildStepsPerSecond);
    const float share = std::min(1.0f, most / push);
    const float nx = c.x + px * share;
    const float ny = c.y + py * share;
    if (pawnFitsAt(map_, nx, ny, kChildRadius) && !offLimits(nx, ny)) {
        c.x = nx;
        c.y = ny;
    }
}

void TownChildren::step(const std::vector<Event>& events, size_t firstEvent) {
    if (children_.empty()) {
        return;
    }
    const int64_t now = time_.steps;
    const Visit* home = town();
    if (danger(events, firstEvent) || (home != nullptr && trade_.hostile(home->faction))) {
        calmAt_ = now + static_cast<int64_t>(rules_.calmSeconds) * kChildStepsPerSecond;
    }
    const bool calm = now >= calmAt_;
    const int hour = time_.hourOfDay();
    const bool day = hour >= rules_.fromHour && hour < rules_.toHour;
    paths_.update(kChildPathBudget);

    for (TownChild& c : children_) {
        c.speed = 0.0f;
        if (c.doing == ChildDoing::Indoors) {
            if (now >= c.until && calm && day && home != nullptr) {
                c.x = static_cast<float>(c.door.x) + 0.5f;
                c.y = static_cast<float>(c.door.y) + 0.5f;
                decide(c);
                if (c.doing == ChildDoing::Home) {
                    enter(c, ChildDoing::Sit, seconds(40, 120));  // it only just came out
                }
            }
            continue;
        }
        if (!calm && c.doing != ChildDoing::Shelter) {
            // To the nearest door of any of their homes.
            CellPos in = c.door;
            for (const TownChild& o : children_) {
                if (childDistance(o.door, c.x, c.y) < childDistance(in, c.x, c.y)) {
                    in = o.door;
                }
            }
            enter(c, ChildDoing::Shelter, 0);
            goTo(c, in);
        } else if (calm && (!day || home == nullptr) && c.doing != ChildDoing::Home && c.doing != ChildDoing::Shelter) {
            enter(c, ChildDoing::Home, 600);
            goTo(c, c.door);
        }
        switch (c.doing) {
            case ChildDoing::Indoors: break;
            case ChildDoing::WithAdult: {
                if (now >= c.until || !companionFit(c.adult)) {
                    enter(c, ChildDoing::Home, 600);
                    goTo(c, c.door);
                    break;
                }
                const Position& at = things_.registry().get<Position>(c.adult);
                // On whichever side it is of the grown-up, a little behind the shoulder.
                float dx = c.x - at.x;
                float dy = c.y - at.y;
                const float d = std::hypot(dx, dy);
                if (d > 3.0f) {
                    const CellPos there = childCell(at.x, at.y);
                    if (now >= c.askAgain && childDistance(c.goal, at.x, at.y) > 2.0f) {
                        goTo(c, there);
                    }
                    if (follow(c, d > 6.0f ? rules_.runSpeed : rules_.walkSpeed * 1.5f)) {
                        c.goal = CellPos{-1, -1, 0};
                    }
                } else if (d > kChildBeside + 0.25f || d < kChildBeside - 0.15f) {
                    const float tx = d > 0.01f ? at.x + dx / d * kChildBeside : at.x + kChildBeside;
                    const float ty = d > 0.01f ? at.y + dy / d * kChildBeside : at.y;
                    if (straightWalkIsClear(map_, c.x, c.y, tx, ty, kChildRadius)) {
                        moveTowards(c, tx, ty, std::min(rules_.runSpeed, rules_.walkSpeed * (0.7f + d)));
                    }
                    c.path.clear();
                    c.goal = CellPos{-1, -1, 0};
                } else {
                    c.yaw = std::atan2(-dy, -dx);  // looks up at them
                }
                break;
            }
            case ChildDoing::ToPlay:
                if (follow(c, rules_.walkSpeed * 1.4f)) {
                    enter(c, ChildDoing::Play, seconds(40, 120));
                } else if (now >= c.until) {
                    enter(c, ChildDoing::Home, 600);
                    goTo(c, c.door);
                }
                break;
            case ChildDoing::Play:
            case ChildDoing::Sit:
                if (now >= c.until) {
                    decide(c);
                }
                break;
            case ChildDoing::Home:
            case ChildDoing::Shelter: {
                const bool hurry = c.doing == ChildDoing::Shelter;
                if (follow(c, hurry ? rules_.runSpeed : rules_.walkSpeed)) {
                    enter(c, ChildDoing::Indoors, seconds(60, 240));
                    // It comes out of its own door, whichever one it went in by: unseen, it is there already.
                    c.x = static_cast<float>(c.door.x) + 0.5f;
                    c.y = static_cast<float>(c.door.y) + 0.5f;
                }
                break;
            }
        }
        // Whatever led it here, it turns back at the edge of where it may be.
        if (c.doing == ChildDoing::WithAdult && offLimits(c.x, c.y)) {
            enter(c, ChildDoing::Home, 600);
            goTo(c, c.door);
        }
        if (c.doing != ChildDoing::Indoors && c.doing != ChildDoing::Sit) {
            giveWay(c);
        }
    }
}

void TownChildren::view(std::vector<TownChildView>& out) const {
    out.clear();
    for (size_t i = 0; i < children_.size(); ++i) {
        const TownChild& c = children_[i];
        if (c.doing == ChildDoing::Indoors) {
            continue;
        }
        TownChildView v;
        v.id = static_cast<int>(i);
        v.look = c.look;
        v.x = c.x;
        v.y = c.y;
        v.z = map_.heightAt(c.x, c.y);
        v.yaw = c.yaw;
        v.speed = c.speed;
        v.pose = c.doing == ChildDoing::Sit          ? ChildPose::Sit
                 : c.doing == ChildDoing::Play       ? ChildPose::Play
                 : c.speed > rules_.walkSpeed * 1.8f ? ChildPose::Run
                 : c.speed > 0.05f                   ? ChildPose::Walk
                                                     : ChildPose::Stand;
        out.push_back(std::move(v));
    }
}

}  // namespace colony
