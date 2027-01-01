// One connected world (sneed 2026-12-23, docs/design/joined-world.md): the other tiles' maps lie side by side with the
// colony's in one land, are made ahead on a worker thread, walked onto with no loading, and sleep when nobody is near.
#include "ColonySim/JoinedWorld.h"

#include "ColonySim/Aircraft.h"
#include "ColonySim/Allies.h"
#include "ColonySim/Assault.h"
#include "ColonySim/Caller.h"
#include "ColonySim/Caravans.h"
#include "ColonySim/CityGround.h"
#include "ColonySim/Colonist.h"
#include "ColonySim/Combat.h"
#include "ColonySim/Commands.h"
#include "ColonySim/Convoys.h"
#include "ColonySim/RoadTraffic.h"
#include "ColonySim/Defs.h"
#include "ColonySim/Economy.h"
#include "ColonySim/Farming.h"
#include "ColonySim/Fighters.h"
#include "ColonySim/Filth.h"
#include "ColonySim/Fire.h"
#include "ColonySim/Floors.h"
#include "ColonySim/Hash.h"
#include "ColonySim/Health.h"
#include "ColonySim/Jobs.h"
#include "ColonySim/Mineables.h"
#include "ColonySim/Movement.h"
#include "ColonySim/OtherMaps.h"
#include "ColonySim/OuterLand.h"
#include "ColonySim/Outland.h"
#include "ColonySim/PawnCarry.h"
#include "ColonySim/PlayerParty.h"
#include "ColonySim/Plants.h"
#include "ColonySim/Prisoners.h"
#include "ColonySim/Raids.h"
#include "ColonySim/Riding.h"
#include "ColonySim/Roads.h"
#include "ColonySim/Save.h"
#include "ColonySim/Sites.h"
#include "ColonySim/Talents.h"
#include "ColonySim/Things.h"
#include "ColonySim/Trade.h"
#include "ColonySim/TransportPods.h"
#include "ColonySim/Weather.h"
#include "ColonySim/Wildlife.h"
#include "ColonySim/Volcano.h"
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
        r.cityLowShare = static_cast<float>(rules->number("cityLowShare", r.cityLowShare));
        r.cityLowReach = static_cast<float>(rules->number("cityLowReach", r.cityLowReach));
        r.chaseM = static_cast<float>(rules->number("chaseM", r.chaseM));
        r.chaseMost = static_cast<int>(rules->integer("chaseMost", r.chaseMost));
        r.chaseSeconds = static_cast<int>(rules->integer("chaseSeconds", r.chaseSeconds));
        r.catchUpDays = static_cast<int>(rules->integer("catchUpDays", r.catchUpDays));
    }
    return r;
}

constexpr int kCityMostTiles = 6;  // no district lies further north or south of the city's own tile

float Sim::tileRise(int tile) const {
    return joined() && tile != world_->startTile() && cityDistrictAt(*world_, *defs_, tile).any() ? outerLand_->settings().flat.height : 0.0f;
}

// The big city's paving is level: the land is too where it stands, at about its own height there, and comes up to it all round.
void Sim::layCityFlat() {
    const JoinedWorldRules rules = JoinedWorldRules::read(*defs_);
    const int city = cityTile(*world_, *defs_);
    OuterLandSettings::Flat flat;
    int x = 0;
    int y = 0;
    int size = 0;
    if (city < 0 || city == site_->tile || !tilePlace(city, x, y, size)) {
        return;
    }
    flat.x = x;
    flat.y = y;
    flat.size = size;
    flat.lowShare = rules.cityLowShare;
    flat.lowReach = rules.cityLowReach;
    const double mid = flat.size * 0.5;
    const OuterLandPoint p = outerLand_->at(flat.x + mid, flat.y + mid);
    const float sea = outerLand_->seaLevel();
    const float ground = std::isnan(sea) || p.ground < sea ? p.ground : sea + (p.ground - sea) * flat.lowShare;
    flat.height = std::max(ground, (std::isnan(sea) ? p.ground : sea) + 1.5f);
    // Its other districts lie as high, each on a level square of its own.
    for (int tile = 0; tile < world_->tileCount(); ++tile) {
        const bool near = std::abs(world_->tileY(tile) - world_->tileY(city)) <= kCityMostTiles && tile != city && tile != site_->tile;
        if (near && cityDistrictAt(*world_, *defs_, tile).any() && tilePlace(tile, x, y, size)) {
            flat.also.push_back({static_cast<double>(x), static_cast<double>(y)});
        }
    }
    outerLand_->setFlat(flat);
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
    size = std::min(cityDistrictAt(*world_, *defs_, tile).any() ? CityRules::read(*defs_).mapSize : rules.mapSize, pitch);
    if (tile == world_->reservedTile("volcano")) {
        size = std::clamp(static_cast<int>(2.0f * VolcanoShape{}.reach()), size, std::max(size, pitch));  // room for all of it, and for its lava
    }
    if (const Sim* made = otherMap(tile)) {
        size = made->map().width();
    }
    // The short way round the planet, east to west.
    int dx = world_->tileX(tile) - world_->tileX(home);
    const int wide = world_->width();
    dx = dx > wide / 2 ? dx - wide : dx < -wide / 2 ? dx + wide : dx;
    const int dy = world_->tileY(tile) - world_->tileY(home);
    // Every other row lies half a tile over, as the world map draws them: its tiles are hexagons, six neighbours each.
    const int over = ((world_->tileY(tile) & 1) - (world_->tileY(home) & 1)) * (pitch / 2);
    x = dx * pitch + over + (map_.width() - size) / 2;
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
        place.z = tileRise(tile);
        p->fresh = false;
        p->madeAt = asleep->madeAt;
        p->grownFrom = asleep->seconds;
        p->grownTo = time_.seconds;
        // Its save stays in `sleeping_` until the map is let in: a game saved meanwhile still has it.
        p->thread = std::thread([job, bytes = asleep->save, place, defs = defs_, hook = madeAhead_] {
            const auto start = std::chrono::steady_clock::now();
            SaveLoadResult loaded = loadSim(bytes, defs, place);
            job->error = loaded.error;
            job->sim = std::move(loaded.sim);
            if (job->sim) {
                job->sim->catchUp(job->grownFrom, job->grownTo, false);
                if (hook) {
                    hook(job->tile, *job->sim);
                }
            }
            job->workMs = joinedMsSince(start);
            job->done = true;
        });
    } else {
        p->thread = std::thread([job, settings = otherMapSettings(tile), defs = defs_, hook = madeAhead_] {
            const auto start = std::chrono::steady_clock::now();
            auto sim = std::make_unique<Sim>(settings, defs);
            if (!sim->setupErrors().empty()) {
                job->error = sim->setupErrors().front();
            } else {
                job->sim = std::move(sim);
                if (hook) {
                    hook(job->tile, *job->sim);
                }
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
    sim->time_.held = time_.held;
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
    if (volcano_->field() != nullptr) {
        volcano_->hashState(h);  // lava has been here
    }
    return h.value() | 1;
}

// Nothing of the player's there or on its way, no fight and no fire: nobody would see it run.
bool Sim::otherMapQuiet(const OtherMap& m) const {
    const Sim& map = *m.sim;
    if (!map.settings_.world.joined || !map.caravans_->caravans().empty() || map.fire_->count() > 0 ||
        map.assault_.phase == AssaultPhase::UnderAttack) {
        return false;
    }
    if (map.volcano_->field() != nullptr && map.volcano_->field()->anyAwake()) {
        return false;  // lava runs on, and is seen from home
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
        p->sim->trade_->setEconomy(nullptr, p->map.tile);
        p->sim->convoys_->setEconomy(nullptr, nullptr, p->map.tile, false);
        p->sim->traffic_->setEconomy(nullptr, nullptr, p->map.tile, false);
        p->sim->traffic_->setOwner(nullptr);
        p->sim->caller_->setOwner(nullptr);
        p->sim->wildlife_->setOwner(nullptr);
        p->sim->talents_->setStoryGate({});
        p->sim->sites_->setUseGate({});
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
        // Where the player's people are, in the colony's metres, and how fast the one in hand moves.
        struct Person {
            float x, y;
            float speed;  // metres a second
            bool hand;    // the player's own
            bool far;     // near the end of the land its map can carry it over: it needs a map of its own there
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
                                      speed * static_cast<float>(kStepsPerRealSecondAt1x), reg.all_of<PlayerControl>(e),
                                      joinedDistance(pos.x, pos.y, 0, 0, sim.map_.width()) > sim.outland_->rules().reachM * 0.6f});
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
            const int cy = static_cast<int>(std::floor((p.y - static_cast<float>(map_.height()) * 0.5f) / static_cast<float>(pitch) + 0.5f));
            for (int dy = -1; dy <= 1; ++dy) {
                const int row = world_->tileY(home) + cy + dy;
                const float over = static_cast<float>(((row & 1) - (world_->tileY(home) & 1)) * (pitch / 2));
                const int cx = static_cast<int>(std::floor((p.x - over - static_cast<float>(map_.width()) * 0.5f) / static_cast<float>(pitch) + 0.5f));
                for (int dx = -1; dx <= 1; ++dx) {
                    const int ty = row;
                    if (ty < 0 || ty >= world_->height()) {
                        continue;
                    }
                    const int wide = world_->width();
                    const int tile = world_->index(((world_->tileX(home) + cx + dx) % wide + wide) % wide, ty);
                    int x = 0;
                    int y = 0;
                    int size = 0;
                    if (tile == home || !world_->canVisit(tile) || !tilePlace(tile, x, y, size)) {
                        continue;
                    }
                    const float d = joinedDistance(p.x, p.y, x, y, size);
                    if (d <= (p.hand ? rules.sleepM : rules.workerPrepareM * 2.0f)) {
                        add(near, tile);
                    }
                    const bool something = joinedPlace(tile) || std::any_of(sleeping_.begin(), sleeping_.end(), [&](const SleepingMap& m) { return m.tile == tile; });
                    if (!something && p.speed > rules.lightSpeed && !p.far) {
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
            return p->done && !std::binary_search(near.begin(), near.end(), p->tile) && !std::binary_search(ahead.begin(), ahead.end(), p->tile) &&
                   !std::binary_search(trainAhead_.begin(), trainAhead_.end(), p->tile);
        });
        stepChases(rules);
        if (time_.steps % kJoinedSleepSteps == 0) {
            sleepMaps(near);
        }
    }
    crossTrains();
    crossTrainFolk();
    stepTrainFolk();
    crossTiles();
    passShots();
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
        for (const auto [e, thing, pos, mover] : reg.view<const Thing, const Position, const Mover>().each()) {
            (void)mover;
            if (thing.category == ThingCategory::Pawn && reg.any_of<Colonist, Outing>(e) && !sim.onTrain(e) && OutlandSystem::offMap(sim.map_, pos.x, pos.y)) {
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

Sim* Sim::joinedMap(int tile) {
    return tile == world_->startTile() ? this : otherMap(tile);
}

// Somebody over the line between two tiles, in stride: the same place, speed, facing and hand on the controls. Their horse,
// their machine with everybody in it, or the body on their back goes with them. One that can't go over just now (getting on,
// lifting somebody, down) stays on the land outside its own map until it can.
bool Sim::crossTo(int fromTile, Entity pawn, int toTile, float x, float y) {
    const int home = world_->startTile();
    Sim& from = *joinedMap(fromTile);
    Sim& to = *joinedMap(toTile);
    entt::registry& src = from.things_->registry();
    const bool byTrain = from.onTrain(pawn);  // whose line may still have a way to go to the other map's edge
    const CellPos cell{std::clamp(static_cast<int>(x), 0, to.map_.width() - 1), std::clamp(static_cast<int>(y), 0, to.map_.height() - 1), 0};
    if (!src.valid(pawn) || !from.things_->spawned(pawn) || src.any_of<CaravanMember, PodPassenger, HandCarried>(pawn) ||
        from.health_->incapacitated(pawn)) {
        return false;
    }
    std::vector<Entity> group{pawn};
    // What they ride.
    std::vector<std::pair<size_t, Rider>> riders;  // place in the group
    const Aircraft* machine = from.aircraft_->ridden(pawn);
    if (const Rider* on = src.try_get<Rider>(pawn)) {
        if (on->boarding > 0) {
            return false;
        }
        if (on->mount != kNoEntity) {
            if (!from.things_->spawned(on->mount) || !src.all_of<Mount>(on->mount)) {
                return false;
            }
            group.push_back(on->mount);
        } else if (rideOnTrain(on->craft)) {
            // The same train runs on over there.
        } else if (machine == nullptr) {
            const Aircraft* const under = from.aircraft_->find(on->craft);
            if (under == nullptr || under->rider != kNoEntity) {
                return false;  // comes with whoever drives
            }
            machine = under;
        }
        riders.emplace_back(0, *on);
    }
    if (machine != nullptr) {
        if (machine->phase == AircraftPhase::Crashing || machine->phase == AircraftPhase::Wreck ||
            std::any_of(shuttleTrips_.begin(), shuttleTrips_.end(), [&](const ShuttleTrip& t) {
                return t.fromMap == (fromTile == home ? -1 : fromTile) && t.aircraft == machine->id;
            })) {
            return false;
        }
        std::vector<Entity> others;
        for (const auto [e, rider] : src.view<const Rider>().each()) {
            if (e != pawn && rider.craft == machine->id) {
                if (rider.boarding > 0) {
                    return false;
                }
                others.push_back(e);
            }
        }
        std::sort(others.begin(), others.end());
        for (const Entity e : others) {
            riders.emplace_back(group.size(), src.get<Rider>(e));
            group.push_back(e);
        }
    } else if (!byTrain && !to.map_.walkable(cell)) {
        return false;
    }
    HandCarry load;
    const bool carries = src.all_of<HandCarry>(pawn);
    if (carries) {
        load = src.get<HandCarry>(pawn);
        if (load.phase != CarryPhase::Carry || !from.things_->spawned(load.carried)) {
            return false;
        }
        group.push_back(load.carried);
    }

    const Mover stride = src.get<Mover>(pawn);
    const Posture posture = src.all_of<Posture>(pawn) ? src.get<Posture>(pawn) : Posture{};
    const bool held = src.all_of<PlayerControl>(pawn);
    partyWalkedOver_ = partyWalkedOver_ || from.party_->lead().pawn == pawn;  // those with him come after him on foot (SimParty.cpp)
    const bool ours = from.fighters_->factionOf(pawn) == kPlayerFaction;
    const Fighter* const fighter = src.try_get<Fighter>(pawn);
    const bool drafted = ours && fighter != nullptr && fighter->drafted;
    int fx = 0, fy = 0, tx = 0, ty = 0, side = 0;
    tilePlace(fromTile, fx, fy, side);
    tilePlace(toTile, tx, ty, side);
    const float byZ = tileRise(fromTile) - tileRise(toTile);
    const float byX = static_cast<float>(fx - tx);
    const float byY = static_cast<float>(fy - ty);
    // Where it had been sent, over there.
    const Outing* const outing = src.try_get<Outing>(pawn);
    const bool sent = ours && outing != nullptr && outing->leg == OutingLeg::Out;
    const float goX = sent ? outing->tx + byX : 0.0f;
    const float goY = sent ? outing->ty + byY : 0.0f;
    if (ours) {
        callOver(fromTile, toTile, x - byX, y - byY, pawn);
    }

    Aircraft craft;
    if (machine != nullptr) {
        craft = *machine;
    }
    for (const Entity e : group) {
        src.remove<Rider, Mount, HandCarry, HandCarried, GotOff>(e);
    }
    from.outland_->forget(pawn);
    if (craft.id != 0) {
        from.aircraft_->takeAway(craft.id);
    }
    CellPos at;
    std::string error;
    const std::vector<Entity> arrived = bringAcross(fromTile, group, toTile, cell, at, error);
    if (arrived.empty()) {
        if (craft.id != 0) {
            craft.vx = craft.vy = craft.vz = 0.0f;
            from.aircraft_->bringOver(craft);
        }
        return false;
    }
    entt::registry& dst = to.things_->registry();
    const Entity first = arrived.front();
    if (at == cell || craft.id != 0 || byTrain) {
        for (const Entity e : arrived) {
            Position& pos = dst.get<Position>(e);
            pos.x = x;
            pos.y = y;
        }
    }
    Mover& mover = dst.get<Mover>(first);
    mover.vx = stride.vx;
    mover.vy = stride.vy;
    if (dst.all_of<Posture>(first)) {
        dst.get<Posture>(first) = posture;
    }
    uint32_t craftThere = 0;
    if (craft.id != 0) {
        const uint32_t was = craft.id;
        const Entity pilot = craft.rider;
        const auto shift = [&](float& px, float& py) {
            px += byX;
            py += byY;
        };
        shift(craft.x, craft.y);
        craft.z += byZ;
        shift(craft.cx, craft.cy);
        shift(craft.padX, craft.padY);
        shift(craft.rollX, craft.rollY);
        const AircraftInput input = craft.input;
        craftThere = to.aircraft_->bringOver(craft);
        const auto at2 = std::find(group.begin(), group.end(), pilot);
        if (pilot != kNoEntity && at2 != group.end()) {
            to.aircraft_->seat(craftThere, arrived[static_cast<size_t>(at2 - group.begin())], input);
        }
        if (from.riding_->saved().playersCraft == was) {
            from.riding_->notePlayersCraft(0);
            to.riding_->notePlayersCraft(craftThere);
        }
    }
    for (auto& [place, rider] : riders) {
        rider.fromX += byX;
        rider.fromY += byY;
        rider.trip = false;
        if (rider.mount != kNoEntity) {
            rider.mount = arrived[1];
            dst.emplace_or_replace<Mount>(arrived[1], Mount{arrived[place]});
        } else if (!byTrain) {
            rider.craft = craftThere;
        }
        dst.emplace_or_replace<Rider>(arrived[place], rider);
    }
    if (carries) {
        load.carried = arrived.back();
        load.bed = kNoEntity;
        dst.emplace_or_replace<HandCarry>(first, load);
        dst.emplace_or_replace<HandCarried>(arrived.back(), HandCarried{first});
    }
    if (drafted) {
        to.applyCommand(DraftCommand{first, true}, 0);
    }
    if (held) {
        to.applyCommand(ControlPawnCommand{first}, 0);
    } else if (sent) {
        if (!OutlandSystem::offMap(to.map_, goX, goY)) {
            Outing on;
            on.leg = OutingLeg::ToCell;
            on.cell = cellOf(Position{goX, goY, 0});
            dst.emplace_or_replace<Outing>(first, on);
        } else {
            to.outland_->order(first, goX, goY, error);
        }
    }
    const auto chase = std::find_if(chases_.begin(), chases_.end(), [&](const JoinedChase& c) { return c.tile == fromTile && c.pawn == pawn; });
    if (!ours) {
        // It fights on over there: awake, and heading for where they went.
        dst.remove<Outing, SitePost, Raider>(first);
        Fighter f;
        f.advances = true;
        f.anchor = at;
        f.alertAt = to.time_.seconds;
        const bool back = chase != chases_.end() && chase->back;
        if (!back) {
            for (const auto [e, colonist, pos] : dst.view<const Colonist, const Position>().each()) {
                (void)colonist;
                if (to.fighters_->factionOf(e) == kPlayerFaction &&
                    (!f.hasGoal || std::hypot(pos.x - x, pos.y - y) < std::hypot(static_cast<float>(f.goal.x) - x, static_cast<float>(f.goal.y) - y))) {
                    f.hasGoal = true;
                    f.goal = cellOf(pos);
                }
            }
        }
        dst.emplace_or_replace<Fighter>(first, std::move(f));
        if (back) {
            chases_.erase(chase);
        } else {
            const JoinedChase now{toTile, first, chase != chases_.end() ? chase->from : fromTile,
                                  time_.seconds + JoinedWorldRules::read(*defs_).chaseSeconds, false};
            if (chase != chases_.end()) {
                *chase = now;
            } else {
                chases_.push_back(now);
            }
        }
        ++joinedStats_.chasers;
        return true;
    }
    Event e;
    e.type = EventType::TileCrossed;
    e.thing = first;
    e.target = pawn;
    e.count = fromTile == home ? -1 : fromTile;
    e.amount = static_cast<float>(toTile == home ? -1 : toTile);
    e.cell = at;
    e.message = toTile == home ? std::string() : placeName(toTile);
    events_.push_back(std::move(e));
    // The others that went along: who each of them is now.
    for (size_t k = 1; k < arrived.size(); ++k) {
        Event with;
        with.type = EventType::TileCrossed;
        with.thing = arrived[k];
        with.target = group[k];
        with.count = fromTile == home ? -1 : fromTile;
        with.amount = static_cast<float>(toTile == home ? -1 : toTile);
        with.cell = at;
        events_.push_back(std::move(with));
    }
    return true;
}

// Enemies on one tile who are fighting somebody of the player's near the line come over it: a fight goes on where the
// player's people are. (x, y): where they went over, or stand, in that tile's metres. With no `prey` (a shot over the line)
// everybody there who is awake to a fight comes.
void Sim::callOver(int fromTile, int toTile, float x, float y, Entity prey) {
    const JoinedWorldRules rules = JoinedWorldRules::read(*defs_);
    Sim& map = *joinedMap(fromTile);
    const entt::registry& reg = map.things_->registry();
    std::vector<std::pair<float, Entity>> after;
    for (const auto [e, f, pos] : reg.view<const Fighter, const Position>().each()) {
        const float d = std::hypot(pos.x - x, pos.y - y);
        if (d > rules.chaseM || reg.any_of<Outing, PlayerControl, Rider, Prisoner, Visitor>(e) || f.drafted || f.mode != FightMode::Fight || f.alert != Alert::Alerted ||
            map.health_->incapacitated(e) || map.fighters_->factionOf(e) == kPlayerFaction ||
            map.fighters_->alliedWithPlayer(map.fighters_->factionOf(e))) {
            continue;
        }
        if (prey != kNoEntity && f.target != prey &&
            std::none_of(f.known.begin(), f.known.end(), [&](const KnownEnemy& k) { return k.pawn == prey; })) {
            continue;
        }
        after.emplace_back(d, e);
    }
    std::sort(after.begin(), after.end());
    int left = rules.chaseMost;
    for (const JoinedChase& c : chases_) {
        left -= c.tile == toTile && !c.back ? 1 : 0;
    }
    // A stride past where they went, so that the line is behind it.
    int fx = 0, fy = 0, tx = 0, ty = 0, size = 0, side = 0;
    tilePlace(fromTile, fx, fy, size);
    tilePlace(toTile, tx, ty, side);
    const float lx = static_cast<float>(tx - fx);
    const float ly = static_cast<float>(ty - fy);
    const float in = rules.crossM + 2.0f;
    const float gx = std::clamp(x, lx + in, lx + static_cast<float>(side) - in);
    const float gy = std::clamp(y, ly + in, ly + static_cast<float>(side) - in);
    for (const auto& [d, e] : after) {
        (void)d;
        if (left <= 0) {
            break;
        }
        left -= map.outland_->send(e, gx, gy) ? 1 : 0;
    }
}

// Those who went over a line after somebody: they go back when they have seen nobody for a while.
void Sim::stepChases(const JoinedWorldRules& rules) {
    std::erase_if(chases_, [&](JoinedChase& c) {
        Sim* const map = joinedMap(c.tile);
        if (map == nullptr) {
            return true;
        }
        entt::registry& reg = map->things_->registry();
        if (!reg.valid(c.pawn) || !map->things_->spawned(c.pawn) || !reg.all_of<Fighter>(c.pawn) || map->health_->incapacitated(c.pawn) ||
            reg.all_of<Prisoner>(c.pawn)) {
            return true;
        }
        const Fighter& f = reg.get<Fighter>(c.pawn);
        if (!c.back && (f.target != kNoEntity || !f.known.empty())) {
            c.until = time_.seconds + rules.chaseSeconds;
            return false;
        }
        if (time_.seconds < c.until) {
            return false;
        }
        const Position& pos = reg.get<Position>(c.pawn);
        if (c.back && joinedMap(c.from) == nullptr && (OutlandSystem::offMap(map->map_, pos.x, pos.y) || !reg.all_of<Outing>(c.pawn))) {
            map->jobs_->interrupt(c.pawn, "gone home");
            map->things_->destroy(c.pawn);  // off over the land, and nobody is there to see it arrive
            return true;
        }
        if (!reg.all_of<Outing>(c.pawn)) {
            int fx = 0, fy = 0, tx = 0, ty = 0, size = 0, side = 0;
            tilePlace(c.tile, tx, ty, size);
            tilePlace(c.from, fx, fy, side);
            const float in = rules.crossM + 3.0f;
            const float lx = static_cast<float>(fx - tx);
            const float ly = static_cast<float>(fy - ty);
            c.back = map->outland_->send(c.pawn, std::clamp(pos.x, lx + in, lx + static_cast<float>(side) - in),
                                         std::clamp(pos.y, ly + in, ly + static_cast<float>(side) - in));
            c.until = time_.seconds + rules.chaseSeconds;
        }
        return false;
    });
}

// Shots that flew off one tile's edge fly on over the next one, if it is live.
void Sim::passShots() {
    const int home = world_->startTile();
    const auto pass = [&](int tile, Sim& map) {
        if (map.strays_.empty()) {
            return;
        }
        std::vector<Projectile> strays;
        strays.swap(map.strays_);
        int ox = 0, oy = 0, size = 0;
        if (!tilePlace(tile, ox, oy, size)) {
            return;
        }
        for (Projectile& p : strays) {
            const float gx = p.x + static_cast<float>(ox);
            const float gy = p.y + static_cast<float>(oy);
            const auto into = [&](int other, Sim& there) {
                int x = 0, y = 0, side = 0;
                if (other == tile || !tilePlace(other, x, y, side)) {
                    return false;
                }
                Projectile shot = p;
                shot.x = gx - static_cast<float>(x);
                shot.y = gy - static_cast<float>(y);
                shot.z += tileRise(tile) - tileRise(other);
                shot.startCell = CellPos{static_cast<int>(std::floor(shot.x)), static_cast<int>(std::floor(shot.y)), shot.level};
                if (!there.map_.inBounds(shot.startCell)) {
                    return false;
                }
                there.combat_->receive(shot);
                ++joinedStats_.shotsOver;
                const entt::registry& reg = map.things_->registry();
                if (reg.valid(p.launcher) && reg.all_of<Position>(p.launcher) && map.fighters_->factionOf(p.launcher) == kPlayerFaction) {
                    const Position& from = reg.get<Position>(p.launcher);
                    callOver(other, tile, from.x + static_cast<float>(ox - x), from.y + static_cast<float>(oy - y), kNoEntity);
                }
                return true;
            };
            if (into(home, *this)) {
                continue;
            }
            for (OtherMap& m : otherMaps_) {
                if (m.sim->settings_.world.joined && into(m.tile, *m.sim)) {
                    break;
                }
            }
        }
    };
    pass(home, *this);
    for (OtherMap& m : otherMaps_) {
        pass(m.tile, *m.sim);
    }
}

}  // namespace colony
