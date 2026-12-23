// One connected world (sneed 2026-12-23, docs/design/joined-world.md): the other tiles' maps lie side by side with the
// colony's in one land, are made ahead on a worker thread, walked onto with no loading, and sleep when nobody is near.
#include "ColonySim/JoinedWorld.h"

#include "ColonySim/Aircraft.h"
#include "ColonySim/Allies.h"
#include "ColonySim/Assault.h"
#include "ColonySim/Caravans.h"
#include "ColonySim/CityGround.h"
#include "ColonySim/Colonist.h"
#include "ColonySim/Combat.h"
#include "ColonySim/Commands.h"
#include "ColonySim/Defs.h"
#include "ColonySim/Fighters.h"
#include "ColonySim/Farming.h"
#include "ColonySim/Filth.h"
#include "ColonySim/Fire.h"
#include "ColonySim/Floors.h"
#include "ColonySim/Hash.h"
#include "ColonySim/Health.h"
#include "ColonySim/Mineables.h"
#include "ColonySim/Movement.h"
#include "ColonySim/OtherMaps.h"
#include "ColonySim/OuterLand.h"
#include "ColonySim/Outland.h"
#include "ColonySim/PawnCarry.h"
#include "ColonySim/Plants.h"
#include "ColonySim/Riding.h"
#include "ColonySim/Roads.h"
#include "ColonySim/Save.h"
#include "ColonySim/Sites.h"
#include "ColonySim/Things.h"
#include "ColonySim/Talents.h"
#include "ColonySim/Trade.h"
#include "ColonySim/TransportPods.h"
#include "ColonySim/Weather.h"
#include "ColonySim/World.h"
#include "ColonySim/Zones.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <utility>

namespace colony {

namespace {

constexpr int kJoinedLookSteps = 15;    // how often it looks who is near what: twice a real second at 1x
constexpr int kJoinedSleepSteps = 300;  // and which maps can sleep

double joinedMsSince(std::chrono::steady_clock::time_point from) {
    return std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - from).count();
}

// Metres from a point to a map of `size` metres a side with its corner at (x, y).
float joinedDistance(float px, float py, int x, int y, int size) {
    const float dx = std::max({static_cast<float>(x) - px, 0.0f, px - static_cast<float>(x + size)});
    const float dy = std::max({static_cast<float>(y) - py, 0.0f, py - static_cast<float>(y + size)});
    return std::sqrt(dx * dx + dy * dy);
}

}  // namespace

JoinedWorldRules JoinedWorldRules::read(const DefDatabase& defs) {
    JoinedWorldRules r;
    if (const Def* travel = defs.find("Rules", "WorldTravelRules")) {
        r.tileMetres = std::clamp(static_cast<int>(travel->integer("tileMetres", r.tileMetres)), 100, 10000);
    }
    if (const Def* rules = defs.find("Rules", "JoinedWorldRules")) {
        r.mapSize = std::clamp(static_cast<int>(rules->integer("mapSize", r.mapSize)), 192, 1024);
        r.prepareM = static_cast<float>(rules->number("prepareM", r.prepareM));
        r.prepareSeconds = static_cast<float>(rules->number("prepareSeconds", r.prepareSeconds));
        r.joinM = static_cast<float>(rules->number("joinM", r.joinM));
        r.sleepM = std::max(r.joinM + 50.0f, static_cast<float>(rules->number("sleepM", r.sleepM)));
        r.workerJoinM = std::min(r.joinM, static_cast<float>(rules->number("workerJoinM", r.workerJoinM)));
        r.workerPrepareM = std::max(r.workerJoinM, static_cast<float>(rules->number("workerPrepareM", r.workerPrepareM)));
        r.lightSpeed = static_cast<float>(rules->number("lightSpeed", r.lightSpeed));
        r.crossM = static_cast<float>(rules->number("crossM", r.crossM));
        r.catchUpDays = static_cast<int>(rules->integer("catchUpDays", r.catchUpDays));
    }
    return r;
}

bool Sim::tilePlace(int tile, int& x, int& y, int& size) const {
    if (!joined() || world_ == nullptr || tile < 0 || tile >= world_->tileCount()) {
        return false;
    }
    const int home = world_->startTile();
    if (tile == home) {
        x = 0;
        y = 0;
        size = map_.width();
        return true;
    }
    const JoinedWorldRules rules = JoinedWorldRules::read(*defs_);
    const int pitch = std::max(rules.tileMetres, map_.width());
    size = std::min(rules.mapSize, pitch);
    if (const Sim* made = otherMap(tile)) {
        size = made->map().width();
    }
    // The short way round the planet, east to west.
    int dx = world_->tileX(tile) - world_->tileX(home);
    const int wide = world_->width();
    dx = dx > wide / 2 ? dx - wide : dx < -wide / 2 ? dx + wide : dx;
    const int dy = world_->tileY(tile) - world_->tileY(home);
    x = dx * pitch + (map_.width() - size) / 2;
    y = dy * pitch + (map_.height() - size) / 2;
    return true;
}

// The clock, weather and plants of a map that stood still (or was made at no particular time) up to now. The rest waits as
// it was: nobody there has gone hungry or walked off, and wounds and fires are as they were left.
void Sim::catchUp(int64_t fromSecond, int64_t toSecond, bool clock) {
    const int64_t most = static_cast<int64_t>(JoinedWorldRules::read(*defs_).catchUpDays) * kSecondsPerDay;
    for (int64_t hour = std::max(fromSecond, toSecond - most) / kSecondsPerHour + 1; hour <= toSecond / kSecondsPerHour; ++hour) {
        plants_->growHour(static_cast<int>(((hour * kSecondsPerHour - 1) % kSecondsPerDay) / kSecondsPerHour));
        filth_->fadeHour(0.0f);
    }
    if (clock) {
        time_.seconds = toSecond;
    }
}

void Sim::prepareMap(int tile) {
    if (otherMap(tile) != nullptr || std::any_of(makingMaps_.begin(), makingMaps_.end(), [&](const auto& p) { return p->tile == tile; })) {
        return;
    }
    finishPacking();
    auto p = std::make_unique<JoinedPending>();
    p->tile = tile;
    p->madeAt = time_.seconds;
    JoinedPending* const job = p.get();
    const auto asleep = std::find_if(sleeping_.begin(), sleeping_.end(), [&](const SleepingMap& m) { return m.tile == tile; });
    if (asleep != sleeping_.end()) {
        LandPlace place;
        int size = 0;
        tilePlace(tile, place.x, place.y, size);
        place.land = outerLand_.get();
        p->fresh = false;
        p->madeAt = asleep->madeAt;
        p->grownFrom = asleep->seconds;
        p->grownTo = time_.seconds;
        // Its save stays in `sleeping_` until the map is let in: a game saved meanwhile still has it.
        p->thread = std::thread([job, bytes = asleep->save, place, defs = defs_] {
            const auto start = std::chrono::steady_clock::now();
            SaveLoadResult loaded = loadSim(bytes, defs, place);
            job->error = loaded.error;
            job->sim = std::move(loaded.sim);
            if (job->sim) {
                job->sim->catchUp(job->grownFrom, job->grownTo, false);
            }
            job->workMs = joinedMsSince(start);
            job->done = true;
        });
    } else {
        p->thread = std::thread([job, settings = otherMapSettings(tile), defs = defs_] {
            const auto start = std::chrono::steady_clock::now();
            auto sim = std::make_unique<Sim>(settings, defs);
            if (!sim->setupErrors().empty()) {
                job->error = sim->setupErrors().front();
            } else {
                job->sim = std::move(sim);
            }
            job->workMs = joinedMsSince(start);
            job->done = true;
        });
    }
    makingMaps_.push_back(std::move(p));
}

// The tile's map, live from this step on. Which step that is depends only on where people are, never on how fast the worker
// thread was: if the map isn't ready the game waits for it.
Sim* Sim::letInMap(int tile) {
    if (Sim* there = otherMap(tile)) {
        return there;
    }
    prepareMap(tile);
    const auto at = std::find_if(makingMaps_.begin(), makingMaps_.end(), [&](const auto& p) { return p->tile == tile; });
    const std::unique_ptr<JoinedPending> job = std::move(*at);
    makingMaps_.erase(at);
    if (!job->done) {
        const auto start = std::chrono::steady_clock::now();
        job->thread.join();
        ++joinedStats_.waits;
        joinedStats_.waitMs += joinedMsSince(start);
    } else {
        job->thread.join();
    }
    joinedStats_.workMs = job->workMs;
    if (!job->sim) {
        return nullptr;
    }
    const auto start = std::chrono::steady_clock::now();
    Sim* const sim = job->sim.get();
    if (job->fresh) {
        sim->time_.seconds = time_.seconds;
        sim->weather_->startAt(time_.seconds);
        ++joinedStats_.made;
    } else {
        sim->catchUp(job->grownTo, time_.seconds, true);
        std::erase_if(sleeping_, [&](const SleepingMap& m) { return m.tile == tile; });
        ++joinedStats_.woken;
    }
    sim->time_.steps = time_.steps;
    sim->time_.dayMinutes = time_.dayMinutes;
    adoptOtherMap(tile, job->madeAt, std::move(job->sim), job->fresh);
    if (job->fresh && !joinedPlace(tile)) {
        sim->freshPrint_ = sim->joinedPrint();
    }
    joinedStats_.joinMs = std::max(joinedStats_.joinMs, joinedMsSince(start));
    return sim;
}

Sim* Sim::holdJoinedMap(int tile) {
    if (!joined() || tile == world_->startTile() || !world_->canVisit(tile)) {
        return nullptr;
    }
    held_.push_back(tile);
    return letInMap(tile);
}

bool Sim::joinedPlace(int tile) const {
    const std::vector<SitePromise>& asked = sites_->stateForAsks().asked;
    return world_->tile(tile).settlement != kNoSettlement ||
           std::any_of(asked.begin(), asked.end(), [&](const SitePromise& p) { return p.tile == tile; });
}

uint64_t Sim::joinedPrint() const {
    const entt::registry& reg = things_->registry();
    uint64_t things = 0;  // in any order
    for (const auto [e, thing, pos] : reg.view<const Thing, const Position>().each()) {
        if (thing.category != ThingCategory::Pawn) {
            const StackCount* stack = reg.try_get<StackCount>(e);
            StateHasher one;
            one.add(thing.def.value);
            one.add(pos.x);
            one.add(pos.y);
            one.add(pos.level);
            one.add(stack != nullptr ? stack->count : 1);
            things += splitMix64(one.value());
        }
    }
    StateHasher h;
    h.add(things);
    h.add(static_cast<uint64_t>(plants_->treesTouched()));
    h.add(mineables_->hash());
    h.add(map_.anyLevelled() ? map_.levelHash() : 0);
    floors_->hashState(h);
    roads_->hashState(h);
    zones_->hashState(h);
    farming_->hashState(h);
    sites_->hashState(h);
    return h.value() | 1;
}

// Nothing of the player's there or on its way, no fight and no fire: nobody would see it run.
bool Sim::otherMapQuiet(const OtherMap& m) const {
    const Sim& map = *m.sim;
    if (!map.settings_.world.joined || !map.caravans_->caravans().empty() || map.fire_->count() > 0 ||
        map.assault_.phase == AssaultPhase::UnderAttack) {
        return false;
    }
    for (const auto [e, away] : things_->registry().view<const AwayPawn>().each()) {
        (void)e;
        if (away.tile == m.tile) {
            return false;
        }
    }
    for (const auto [e, colonist] : map.things_->registry().view<const Colonist>().each()) {
        (void)colonist;
        if (map.things_->spawned(e) && map.fighters_->factionOf(e) == kPlayerFaction) {
            return false;
        }
    }
    for (const ShuttleTrip& trip : shuttleTrips_) {
        if (trip.fromMap == m.tile || trip.to == m.tile || trip.atMap == m.tile) {
            return false;
        }
    }
    for (const PodFlight& flight : pods_->flights()) {
        if (flight.to == m.tile) {
            return false;
        }
    }
    for (const Aircraft& machine : map.aircraft_->all()) {
        if (machine.faction == kPlayerFaction) {
            return false;
        }
    }
    // A quest asks its place how it stands (Errands.cpp), so that one stays awake.
    for (const Site& site : map.sites_->sites()) {
        if (!site.key.empty() || site.claimed) {
            return false;
        }
    }
    return true;
}

void Sim::finishPacking() const {
    for (const std::unique_ptr<JoinedPacking>& p : packing_) {
        p->thread.join();
        sleeping_.push_back(std::move(p->map));
    }
    if (!packing_.empty()) {
        packing_.clear();
        std::sort(sleeping_.begin(), sleeping_.end(), [](const SleepingMap& a, const SleepingMap& b) { return a.tile < b.tile; });
    }
}

const std::vector<SleepingMap>& Sim::sleepingMaps() const {
    finishPacking();
    return sleeping_;
}

void Sim::sleepMaps(const std::vector<int>& near) {
    const auto start = std::chrono::steady_clock::now();
    bool any = false;
    for (size_t i = 0; i < otherMaps_.size();) {
        if (std::find(near.begin(), near.end(), otherMaps_[i].tile) != near.end() || !otherMapQuiet(otherMaps_[i])) {
            ++i;
            continue;
        }
        if (std::find(held_.begin(), held_.end(), otherMaps_[i].tile) != held_.end()) {
            ++i;
            continue;
        }
        if (otherMaps_[i].sim->freshPrint_ != 0 && !joinedPlace(otherMaps_[i].tile) && otherMaps_[i].sim->joinedPrint() == otherMaps_[i].sim->freshPrint_) {
            otherMaps_.erase(otherMaps_.begin() + static_cast<std::ptrdiff_t>(i));  // as the seed makes it again
            ++joinedStats_.dropped;
            continue;
        }
        any = true;
        auto p = std::make_unique<JoinedPacking>();
        p->map.tile = otherMaps_[i].tile;
        p->map.madeAt = otherMaps_[i].madeAt;
        p->map.seconds = time_.seconds;
        p->sim = std::move(otherMaps_[i].sim);
        otherMaps_.erase(otherMaps_.begin() + static_cast<std::ptrdiff_t>(i));
        // Nothing may reach back into the colony from the worker thread.
        p->sim->trade_->setGoodwillOwner(nullptr);
        p->sim->allies_->setOwner(nullptr);
        p->sim->talents_->setStoryGate({});
        JoinedPacking* const job = p.get();
        p->thread = std::thread([job] {
            job->map.hash = job->sim->stateHash();
            job->map.save = saveSim(*job->sim);
            job->sim.reset();
        });
        packing_.push_back(std::move(p));
        ++joinedStats_.slept;
    }
    if (any) {
        joinedStats_.sleepMs = std::max(joinedStats_.sleepMs, joinedMsSince(start));
    }
}

void Sim::stepJoined() {
    if (time_.steps % kJoinedLookSteps == 0) {
        const JoinedWorldRules rules = JoinedWorldRules::read(*defs_);
        const int home = world_->startTile();
        const int pitch = std::max(rules.tileMetres, map_.width());
        const int city = cityTile(*world_, *defs_);  // its flat paving doesn't meet the land yet: reached by travel only
        // Where the player's people are, in the colony's metres, and how fast the one in hand moves.
        struct Person {
            float x, y;
            float speed;  // metres a second
            bool hand;    // the player's own
        };
        std::vector<Person> people;
        const auto gather = [&](const Sim& sim, int ox, int oy) {
            const entt::registry& reg = sim.things_->registry();
            for (const auto [e, colonist, pos] : reg.view<const Colonist, const Position>().each()) {
                (void)colonist;
                if (sim.fighters_->factionOf(e) == kPlayerFaction) {
                    const Mover* mover = reg.try_get<Mover>(e);
                    const float speed = mover != nullptr ? std::hypot(mover->vx, mover->vy) : 0.0f;  // metres a step
                    people.push_back({pos.x + static_cast<float>(ox), pos.y + static_cast<float>(oy),
                                      speed * static_cast<float>(kStepsPerRealSecondAt1x), reg.all_of<PlayerControl>(e)});
                }
            }
        };
        gather(*this, 0, 0);
        for (const OtherMap& m : otherMaps_) {
            int ox = 0;
            int oy = 0;
            int size = 0;
            if (m.sim->settings_.world.joined && tilePlace(m.tile, ox, oy, size)) {
                gather(*m.sim, ox, oy);
            }
        }
        std::vector<int> near;   // somebody within sleepM
        std::vector<int> enter;  // within joinM
        std::vector<int> ahead;  // within prepareM
        const auto add = [](std::vector<int>& list, int tile) {
            const auto at = std::lower_bound(list.begin(), list.end(), tile);
            if (at == list.end() || *at != tile) {
                list.insert(at, tile);
            }
        };
        for (const Person& p : people) {
            const int cx = static_cast<int>(std::floor((p.x - static_cast<float>(map_.width()) * 0.5f) / static_cast<float>(pitch) + 0.5f));
            const int cy = static_cast<int>(std::floor((p.y - static_cast<float>(map_.height()) * 0.5f) / static_cast<float>(pitch) + 0.5f));
            for (int dy = -1; dy <= 1; ++dy) {
                for (int dx = -1; dx <= 1; ++dx) {
                    const int ty = world_->tileY(home) + cy + dy;
                    if (ty < 0 || ty >= world_->height()) {
                        continue;
                    }
                    const int wide = world_->width();
                    const int tile = world_->index(((world_->tileX(home) + cx + dx) % wide + wide) % wide, ty);
                    int x = 0;
                    int y = 0;
                    int size = 0;
                    if (tile == home || tile == city || !world_->canVisit(tile) || !tilePlace(tile, x, y, size)) {
                        continue;
                    }
                    const float d = joinedDistance(p.x, p.y, x, y, size);
                    if (d <= (p.hand ? rules.sleepM : rules.workerPrepareM * 2.0f)) {
                        add(near, tile);
                    }
                    const bool something = joinedPlace(tile) || std::any_of(sleeping_.begin(), sleeping_.end(), [&](const SleepingMap& m) { return m.tile == tile; });
                    if (!something && p.speed > rules.lightSpeed) {
                        continue;  // only passing over empty land
                    }
                    const bool all = p.hand || something;
                    if (d <= (all ? rules.joinM : rules.workerJoinM)) {
                        add(enter, tile);
                        add(near, tile);
                    } else if (d <= (all ? rules.prepareM : rules.workerPrepareM) + p.speed * rules.prepareSeconds) {
                        add(ahead, tile);
                    }
                }
            }
        }
        for (const int tile : enter) {
            letInMap(tile);
        }
        for (const int tile : ahead) {
            prepareMap(tile);
        }
        // Made for somebody who turned back.
        std::erase_if(makingMaps_, [&](const std::unique_ptr<JoinedPending>& p) {
            return p->done && !std::binary_search(near.begin(), near.end(), p->tile) && !std::binary_search(ahead.begin(), ahead.end(), p->tile);
        });
        if (time_.steps % kJoinedSleepSteps == 0) {
            sleepMaps(near);
        }
    }
    crossTiles();
}

void Sim::crossTiles() {
    struct Crossing {
        int from;
        Entity pawn;
        int to;
        float x, y;
    };
    const int home = world_->startTile();
    const float in = JoinedWorldRules::read(*defs_).crossM;
    std::vector<Crossing> crossings;
    const auto look = [&](const Sim& sim, int from) {
        int ox = 0;
        int oy = 0;
        int size = 0;
        const entt::registry& reg = sim.things_->registry();
        std::vector<Entity> out;
        for (const auto [e, colonist, pos] : reg.view<const Colonist, const Position>().each()) {
            (void)colonist;
            if (pos.level == 0 && OutlandSystem::offMap(sim.map_, pos.x, pos.y)) {
                out.push_back(e);
            }
        }
        if (out.empty() || !tilePlace(from, ox, oy, size)) {
            return;
        }
        std::sort(out.begin(), out.end());
        for (const Entity e : out) {
            const Position& pos = reg.get<Position>(e);
            const float gx = pos.x + static_cast<float>(ox);
            const float gy = pos.y + static_cast<float>(oy);
            const auto inside = [&](int tile) {
                int x = 0;
                int y = 0;
                int side = 0;
                if (tile == from || !tilePlace(tile, x, y, side)) {
                    return false;
                }
                const float lx = gx - static_cast<float>(x);
                const float ly = gy - static_cast<float>(y);
                if (lx < in || ly < in || lx > static_cast<float>(side) - in || ly > static_cast<float>(side) - in) {
                    return false;
                }
                crossings.push_back({from, e, tile, lx, ly});
                return true;
            };
            if (inside(home)) {
                continue;
            }
            for (const OtherMap& m : otherMaps_) {
                if (m.sim->settings_.world.joined && inside(m.tile)) {
                    break;
                }
            }
        }
    };
    look(*this, home);
    for (const OtherMap& m : otherMaps_) {
        if (m.sim->settings_.world.joined) {
            look(*m.sim, m.tile);
        }
    }
    for (const Crossing& c : crossings) {
        const auto start = std::chrono::steady_clock::now();
        if (crossTo(c.from, c.pawn, c.to, c.x, c.y)) {
            ++joinedStats_.crossings;
            joinedStats_.crossMs = std::max(joinedStats_.crossMs, joinedMsSince(start));
        }
    }
}

// One pawn on foot over the line between two tiles, in stride: the same place, speed, facing and hand on the controls. One
// that can't go over just now (riding, carrying somebody, down) stays on the land outside its own map until it can.
bool Sim::crossTo(int fromTile, Entity pawn, int toTile, float x, float y) {
    const int home = world_->startTile();
    Sim& from = fromTile == home ? *this : *otherMap(fromTile);
    Sim& to = toTile == home ? *this : *otherMap(toTile);
    const entt::registry& src = from.things_->registry();
    const CellPos cell{static_cast<int>(x), static_cast<int>(y), 0};
    if (src.any_of<Rider, CaravanMember, PodPassenger, HandCarried>(pawn) || from.aircraft_->ridden(pawn) != nullptr ||
        from.pawnCarrier_->carrying(pawn) != kNoEntity || from.health_->incapacitated(pawn) || !to.map_.walkable(cell)) {
        return false;
    }
    const Mover stride = src.get<Mover>(pawn);
    const Posture posture = src.all_of<Posture>(pawn) ? src.get<Posture>(pawn) : Posture{};
    const bool held = src.all_of<PlayerControl>(pawn);
    const Fighter* const fighter = src.try_get<Fighter>(pawn);
    const bool drafted = fighter != nullptr && fighter->drafted;
    int fx = 0, fy = 0, tx = 0, ty = 0, side = 0;
    tilePlace(fromTile, fx, fy, side);
    tilePlace(toTile, tx, ty, side);
    // Where it had been sent, over there.
    const Outing* const outing = src.try_get<Outing>(pawn);
    const bool sent = outing != nullptr && outing->leg == OutingLeg::Out;
    const float goX = sent ? outing->tx + static_cast<float>(fx - tx) : 0.0f;
    const float goY = sent ? outing->ty + static_cast<float>(fy - ty) : 0.0f;

    CellPos at;
    std::string error;
    const Entity arrived = walkAcross(fromTile, pawn, toTile, cell, at, error);
    if (arrived == kNoEntity) {
        return false;
    }
    entt::registry& dst = to.things_->registry();
    if (at == cell) {
        Position& pos = dst.get<Position>(arrived);
        pos.x = x;
        pos.y = y;
    }
    Mover& mover = dst.get<Mover>(arrived);
    mover.vx = stride.vx;
    mover.vy = stride.vy;
    if (dst.all_of<Posture>(arrived)) {
        dst.get<Posture>(arrived) = posture;
    }
    if (drafted) {
        to.applyCommand(DraftCommand{arrived, true}, 0);
    }
    if (held) {
        to.applyCommand(ControlPawnCommand{arrived}, 0);
    } else if (sent) {
        if (!OutlandSystem::offMap(to.map_, goX, goY)) {
            Outing on;
            on.leg = OutingLeg::ToCell;
            on.cell = cellOf(Position{goX, goY, 0});
            dst.emplace_or_replace<Outing>(arrived, on);
        } else {
            to.outland_->order(arrived, goX, goY, error);
        }
    }
    Event e;
    e.type = EventType::TileCrossed;
    e.thing = arrived;
    e.target = pawn;
    e.count = fromTile == home ? -1 : fromTile;
    e.amount = static_cast<float>(toTile == home ? -1 : toTile);
    e.cell = at;
    e.message = toTile == home ? std::string() : placeName(toTile);
    events_.push_back(std::move(e));
    return true;
}

}  // namespace colony
