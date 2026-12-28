// Creatures on their own wings, the Sim's side (docs/design/flight.md): what the flight rule asks of the map, and the snapshot.
#include "ColonySim/Caravans.h"
#include "ColonySim/Combat.h"
#include "ColonySim/Commands.h"
#include "ColonySim/Fighters.h"
#include "ColonySim/Airdrop.h"
#include "ColonySim/Falls.h"
#include "ColonySim/Fire.h"
#include "ColonySim/Flight.h"
#include "ColonySim/WallRun.h"
#include "ColonySim/Glide.h"
#include "ColonySim/GlideWay.h"
#include "ColonySim/Health.h"
#include "ColonySim/Jobs.h"
#include "ColonySim/Levitate.h"
#include "ColonySim/Map.h"
#include "ColonySim/Nests.h"
#include "ColonySim/Outland.h"
#include "ColonySim/Parkour.h"
#include "ColonySim/PawnCarry.h"
#include "ColonySim/Plants.h"
#include "ColonySim/Prisoners.h"
#include "ColonySim/Random.h"
#include "ColonySim/Raids.h"
#include "ColonySim/Regions.h"
#include "ColonySim/Sim.h"
#include "ColonySim/SkyRocks.h"
#include "ColonySim/Snapshot.h"
#include "ColonySim/Spells.h"
#include "ColonySim/Things.h"
#include "ColonySim/Thrown.h"
#include "ColonySim/TransportPods.h"
#include "ColonySim/Weather.h"
#include "ColonySim/WorkFlights.h"
#include "MovementSystem.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <memory>

namespace colony {

namespace {

constexpr float kWingsCrown = 2.2f;  // a tree with its crown stands this many times as high as its bare trunk
constexpr int kWingsCrownCells = 2;  // and its crown reaches this many cells out

}  // namespace

void Sim::setUpFlight() {
    flight_ = std::make_unique<FlightSystem>(*things_, map_, *combat_, *melee_, *health_, *thrown_, *defs_, time_);
    flight_->setEventLog(&events_);
    glide_ = std::make_unique<GlideSystem>(*things_, map_, *combat_, *health_, *parkour_, *weather_, *defs_, time_, settings_.seed);
    glide_->setEventLog(&events_);
    glide_->setFalls(falls_.get());
    glide_->setTumble([this](Entity pawn, float vx, float vy, float vz, float up) {
        return thrown_->fling(pawn, vx, vy, vz, up, ThrowCause::Flight, kNoEntity);
    });
    glide_->setBurning([this](Entity pawn) { return fire_->pawnBurning(pawn); });
    // What both the flyers and the gliders ask of the map.
    const auto surface = [this](float x, float y, float under) {
        float limit = 1.0e6f;
        if (map_.hasSkyLevel()) {
            // The top of a floating rock, seen from over it (sky-rocks.md); from under it, what is on the ground.
            const float rock = map_.skyRocks().topAt(x, y, under);
            if (rock == rock) {
                const float walk = map_.heightAt(x, y, Map::kSkyLevel);
                return std::fabs(walk - rock) < 2.0f ? std::max(walk, rock) : rock;
            }
            limit = map_.heightAt(x, y) + static_cast<float>(Map::kLevels + 1) * Map::kLevelHeightM + 10.0f;
        }
        int level = 0;
        float z = 0.0f;
        bool floor = true;
        return parkour_->surfaceBelow(x, y, limit, level, z, floor) ? z : map_.heightAt(x, y) + Map::kLevelHeightM;
    };
    flight_->setSurface(surface);
    glide_->setSurface(surface);
    if (map_.hasSkyLevel()) {
        const auto rocks = [this](float x, float y, float z, float& outX, float& outY) {
            const SkyRocks& sky = map_.skyRocks();
            if (!sky.solidAt(x, y, z)) {
                return false;
            }
            // Out of it: away from the middles of what it is made of there, the nearest the most.
            outX = outY = 0.0f;
            for (const SkyLump& lump : sky.lumps()) {
                const float dx = x - lump.x;
                const float dy = y - lump.y;
                const float dz = z - lump.z;
                const float d2 = dx * dx + dy * dy + dz * dz;
                if (d2 < lump.radius * lump.radius * 1.7f) {
                    const float share = 1.0f / std::max(1.0f, d2);
                    outX += dx * share;
                    outY += dy * share;
                }
            }
            const float n = std::sqrt(outX * outX + outY * outY);
            outX = n > 1.0e-5f ? outX / n : 1.0f;
            outY = n > 1.0e-5f ? outY / n : 0.0f;
            return true;
        };
        flight_->setRocks(rocks);
        glide_->setRocks(rocks);
        flight_->setRoofs([this](float x, float y, float z, float upTo, float& outX, float& outY) {
            const float top = map_.skyRocks().topAt(x, y, upTo);
            if (!(top > z)) {
                return false;
            }
            float nearest = 1.0e9f;
            for (const SkyRock& rock : map_.skyRocks().rocks()) {
                const float d = std::hypot(x - rock.x, y - rock.y) / std::max(1.0f, rock.radiusM);
                if (rock.topM > z && rock.bottomM < upTo && d < nearest) {
                    nearest = d;
                    const float far = std::max(0.01f, std::hypot(x - rock.x, y - rock.y));
                    outX = (x - rock.x) / far;
                    outY = (y - rock.y) / far;
                }
            }
            return nearest < 1.0e9f;
        });
    }
    const auto trees = [this](float x, float y) {
        const float ground = map_.heightAt(x, y);
        float top = ground;
        const int cx = static_cast<int>(std::floor(x));
        const int cy = static_cast<int>(std::floor(y));
        for (int dy = -kWingsCrownCells; dy <= kWingsCrownCells; ++dy) {
            for (int dx = -kWingsCrownCells; dx <= kWingsCrownCells; ++dx) {
                const CellPos c{cx + dx, cy + dy, 0};
                float tx = 0.0f;
                float ty = 0.0f;
                float radius = 0.0f;
                float height = 0.0f;
                if (map_.inBounds(c) && plants_->trunkOf(c, tx, ty, radius, height)) {
                    top = std::max(top, ground + height * kWingsCrown);
                }
            }
        }
        return top;
    };
    levitate_ = std::make_unique<LevitateSystem>(*things_, map_, *combat_, *health_, *parkour_, *abilities_, *defs_);
    levitate_->setEventLog(&events_);
    levitate_->setTumble([this](Entity pawn, float vx, float vy, float vz, float up) {
        return thrown_->fling(pawn, vx, vy, vz, up, ThrowCause::Flight, kNoEntity);
    });
    levitate_->setTrunks([this](float x, float y, float z, float reach) {
        const int cx = static_cast<int>(std::floor(x));
        const int cy = static_cast<int>(std::floor(y));
        for (int dy = -1; dy <= 1; ++dy) {
            for (int dx = -1; dx <= 1; ++dx) {
                const CellPos c{cx + dx, cy + dy, 0};
                float tx = 0.0f, ty = 0.0f, radius = 0.0f, height = 0.0f;
                if (map_.inBounds(c) && plants_->trunkOf(c, tx, ty, radius, height) && std::hypot(tx - x, ty - y) < radius + reach &&
                    z < map_.heightAt(tx, ty) + height && z > map_.heightAt(tx, ty) - 1.0f) {
                    return true;
                }
            }
        }
        return false;
    });
    if (map_.hasSkyLevel()) {
        levitate_->setRocks([this](float x, float y, float z) { return map_.skyRocks().solidAt(x, y, z); });
    }
    levitate_->setDoors([this](Entity pawn, float x, float y, float dx, float dy, int level) { movement_->openAhead(pawn, x, y, dx, dy, level, map_); });
    spells_->setLevitate(levitate_.get());
    flight_->setTrees(trees);
    glide_->setTrees(trees);
    health_->setWings([this](Entity pawn) { return flight_->wingShare(pawn); });
    fighters_->setFlight(flight_.get(), &rng_);
    walls_ = std::make_unique<WallRunSystem>(*things_, map_, *combat_, *health_, *parkour_, *plants_, *thrown_, *defs_, time_);
    walls_->setEventLog(&events_);
    walls_->setPitchedRoofs(pitchedRoofs_.get());
    walls_->setLanded([this](Entity pawn, Entity prey) { fighters_->landedOn(pawn, prey); });
    fighters_->setWallRun(walls_.get());
    jobs_->addWay(flight_.get());
    glideWay_ = std::make_unique<GlideWay>(*things_, map_, *glide_);
    jobs_->addWay(glideWay_.get());
    jobs_->setGlide(glide_.get(), glideWay_.get());
    airdrop_ = std::make_unique<AirdropSystem>(*things_, map_, *glide_, *defs_, time_, rng_);
    airdrop_->setMaker([this](const AirdropRun& run, const std::string& kind, CellPos cell) { return raids_->paratrooper(run.squad, kind, cell); });
    airdrop_->setLaunch([this](Entity pawn, float x, float y, float z, float vx, float vy) { return flight_->launch(pawn, x, y, z, vx, vy); });
    raids_->setAirdrop(airdrop_.get());
    // Then a craft that is free (WorkFlights.h).
    workFlights_ = std::make_unique<WorkFlights>(*things_, map_, *aircraft_, *health_, *jobs_, time_);
    workFlights_->setTraffic(airTraffic_.get());
    aircraft_->setStays([this](uint32_t craft) {
        const std::vector<WorkFlight>& flights = workFlights_->flights();
        return std::any_of(flights.begin(), flights.end(), [&](const WorkFlight& f) { return f.craft == craft; });
    });
    workFlights_->setEventLog(&events_);
    workFlights_->setPutDown([this](Entity pawn, float x, float y, float z) { putRiderDown(pawn, x, y, z); });
    jobs_->addWay(workFlights_.get());
    jobs_->setCalls([this](Entity pawn, CellPos& to) { return workFlights_->called(pawn, to); });
    jobs_->setHome([this](Entity pawn, CellPos& home) {
        // Its own bed wherever that is, else the open ground nearest the middle of the colony.
        const Entity bed = jobs_->bedOf(pawn);
        if (bed != kNoEntity && things_->spawned(bed)) {
            home = cellOf(things_->registry().get<Position>(bed));
            if (home.level == Map::kSkyLevel) {
                return true;
            }
        } else {
            float x = 0.0f;
            float y = 0.0f;
            if (!raids_->colonyMiddle(x, y)) {
                return false;
            }
            home = CellPos{static_cast<int>(std::floor(x)), static_cast<int>(std::floor(y)), 0};
        }
        home.level = 0;
        Regions& regions = map_.regions();
        for (int r = 0; r <= 40; ++r) {
            for (int dy = -r; dy <= r; ++dy) {
                for (int dx = -r; dx <= r; dx += std::abs(dy) == r ? 1 : std::max(1, 2 * r)) {
                    const CellPos c{home.x + dx, home.y + dy, 0};
                    CellPos open;
                    if (map_.inBounds(c) && map_.walkable(c) && regions.groupCellCount(regions.groupAt(c)) > 200 && flight_->openSpot(c, open)) {
                        home = open;
                        return true;
                    }
                }
            }
        }
        return false;
    });
    const auto cutOff = [this](Entity pawn) {
        const entt::registry& reg = things_->registry();
        if (!reg.all_of<Colonist>(pawn) || reg.any_of<Fighter, Prisoner, CaravanMember, PodPassenger, Outing>(pawn)) {
            return false;
        }
        CellPos home;
        return jobs_->homeOf(pawn, home) && !map_.regions().canReach(cellOf(reg.get<Position>(pawn)), home);
    };
    jobs_->setCutOff(cutOff);
    parkour_->setCutOff([this, cutOff](Entity pawn) {
        const Worker* worker = things_->registry().try_get<Worker>(pawn);
        return worker != nullptr && worker->job.type == JobType::Wait && cutOff(pawn);
    });
    raids_->setLifter([this](Entity raider, Entity captive) {
        if (flight_->carries(raider, captive)) {
            flight_->keep(raider);
        } else if (flight_->canFly(raider)) {
            flight_->take(raider, captive, true);
        }
    });
    raids_->setSnatched([this](Entity pawn) {
        const Flight* wing = flight_->of(pawn);
        return wing != nullptr ? wing->prey : kNoEntity;
    });
    // Nobody with wings, whole or broken, wears anything where they grow or hangs under a glider (flight.md "Nothing on the back").
    const auto winged = [this](Entity pawn) { return flight_->specOf(pawn) != nullptr; };
    combat_->setWinged(winged);
    glide_->setWinged(winged);
    raids_->setWings([this](Entity pawn) { return flight_->canFly(pawn); });
    nests_ = std::make_unique<NestSystem>(*this, splitMix64(settings_.seed ^ 0x6E65737473ULL));
    for (const SkyNest& at : map_.skyRocks().nests()) {
        nests_->place(CellPos{static_cast<int>(std::floor(at.x)), static_cast<int>(std::floor(at.y)), Map::kSkyLevel}, at.radius);
    }
    raids_->setHomes([this](const std::string& faction, CellPos from, CellPos& home) { return nests_->homeOf(faction, from, home); },
                     [this](const std::string& faction, CellPos home, Entity captive) { return nests_->keep(faction, home, captive); });
}

void Sim::showFlight(Entity entity, ThingView& view) const {
    const Flight* wing = flight_->of(entity);
    if (wing == nullptr) {
        return;
    }
    ThingView::Flying& fly = view.flying;
    fly.on = wing->phase != FlightPhase::Ground;
    fly.phase = static_cast<uint8_t>(wing->phase);
    fly.step = wing->step;
    fly.lift = wing->lift;
    fly.vx = wing->vx;
    fly.vy = wing->vy;
    fly.vz = wing->vz;
    fly.yaw = wing->yaw;
    fly.bank = wing->bank;
    fly.flap = wing->flap;
    fly.beat = wing->beat;
    fly.spread = wing->spread;
    fly.stamina = wing->stamina;
    fly.attack = static_cast<uint8_t>(wing->attack);
    fly.prey = wing->prey;
    if (const FlightSpec* spec = flight_->specOf(entity)) {
        fly.pitch = FlightSystem::pitchOf(*wing, *spec);
        fly.arms = spec->arms;
        fly.held = flight_->holdShare(entity);
    }
    fly.strikeIn = flight_->strikeIn(entity);
    if (const FighterSystem::FlyAim aim = fighters_->flyAim(entity); aim.on) {
        fly.aims = true;
        fly.aimKind = static_cast<uint8_t>(aim.kind);
        fly.aimX = aim.x;
        fly.aimY = aim.y;
        fly.aimZ = aim.z;
    }
    fly.blow = static_cast<uint8_t>(wing->blow);
    const int64_t since = time_.steps - wing->blowAt;
    fly.sinceBlow = wing->blowAt >= 0 && since < 60 ? static_cast<int>(since) : -1;
}

void Sim::showWallRun(Entity entity, ThingView& view) const {
    const WallRunner* w = walls_->of(entity);
    if (w == nullptr) {
        return;
    }
    ThingView::OnWall& wall = view.wall;
    const int64_t since = time_.steps - w->landedAt;
    wall.sinceStrike = w->landedAt >= 0 && since < 60 ? static_cast<int>(since) : -1;
    if (w->move == WallMove::Ground) {
        return;
    }
    wall.move = static_cast<uint8_t>(w->move);
    wall.step = w->step;
    wall.steps = w->move == WallMove::Leap ? w->leapSteps : 0;
    wall.strikes = w->move == WallMove::Leap && w->strikes;
    wall.upX = w->at.nx;
    wall.upY = w->at.ny;
    wall.upZ = w->at.nz;
    wall.aheadX = w->fx;
    wall.aheadY = w->fy;
    wall.aheadZ = w->fz;
    wall.vx = w->vx;
    wall.vy = w->vy;
    wall.vz = w->vz;
}

void Sim::applyGliderCommand(const GliderCommand& command, uint64_t id) {
    entt::registry& reg = things_->registry();
    std::string error;
    if (command.action == GliderAction::Tune) {
        if (command.key.empty()) {
            glide_->resetTunes();
        } else if (!glide_->tune(command.key, command.value)) {
            commandFailed(id, "there is no such glider setting");
        }
        return;
    }
    if (!things_->exists(command.pawn) || !reg.all_of<Position, Mover>(command.pawn)) {
        commandFailed(id, "there is no such pawn");
        return;
    }
    if (command.action == GliderAction::Jump) {
        if (!command.key.empty()) {
            const DefId kind = defs_->idOf("Things", command.key);
            if (!glide_->isGlider(kind)) {
                commandFailed(id, "there is no such glider");
                return;
            }
            if (!things_->spawned(command.pawn)) {
                commandFailed(id, "it can't jump");
                return;
            }
            // One of the kind is enough: a jump a minute from the developer menu once left two hundred of them in the bag.
            const Gear* gear = reg.try_get<Gear>(command.pawn);
            const bool has = gear != nullptr && std::any_of(gear->inventory.begin(), gear->inventory.end(), [&](Entity item) {
                const Thing* thing = reg.valid(item) ? reg.try_get<Thing>(item) : nullptr;
                return thing != nullptr && thing->def == kind;
            });
            const Entity pack = has ? kNoEntity : things_->spawn(kind, CellPos{static_cast<int>(reg.get<Position>(command.pawn).x), static_cast<int>(reg.get<Position>(command.pawn).y), 0});
            if (pack != kNoEntity) {
                things_->despawn(pack);
                reg.get_or_emplace<Gear>(command.pawn).inventory.push_back(pack);
                reg.emplace_or_replace<EquippedBy>(pack, EquippedBy{command.pawn});
            }
        }
        const Position at = reg.get<Position>(command.pawn);
        if (!std::isfinite(command.x + command.y + command.value) || command.value < 0.0f ||
            !glide_->jump(command.pawn, at.x + command.x, at.y + command.y, map_.heightAt(at.x, at.y, at.level) + command.value, 0.0f, 0.0f, 0.0f, 0, 0.0f)) {
            commandFailed(id, "it can't jump");
        }
        return;
    }
    if (!reg.all_of<PlayerControl>(command.pawn)) {
        commandFailed(id, "that pawn isn't under direct control");
        return;
    }
    if (command.action == GliderAction::Steer) {
        glide_->steer(command.pawn, command.x, command.y, command.value);  // sent all the time: nothing to say when it has just come down
        return;
    }
    if (command.action == GliderAction::Open && pawnCarrier_->carrying(command.pawn) != kNoEntity) {
        commandFailed(id, "your hands are full");
        return;
    }
    if (!(command.action == GliderAction::Open ? glide_->open(command.pawn, error) : glide_->fold(command.pawn, error))) {
        commandFailed(id, error);
    }
}

void Sim::showLevitation(Entity entity, ThingView& view) const {
    const Levitating* l = levitate_->of(entity);
    if (l == nullptr) {
        return;
    }
    ThingView::Levitation& out = view.levitation;
    const float second = static_cast<float>(kStepsPerRealSecondAt1x);
    out.on = true;
    out.phase = static_cast<uint8_t>(l->phase);
    out.fast = l->fast;
    out.seconds = static_cast<float>(l->step) / second;
    out.left = static_cast<float>(l->left) / second;
    out.most = static_cast<float>(l->most) / second;
    out.room = l->room;
    out.vx = l->vx;
    out.vy = l->vy;
    out.vz = l->vz;
}

void Sim::showGlide(Entity entity, ThingView& view) const {
    const Gliding* g = glide_->of(entity);
    if (g == nullptr) {
        return;
    }
    ThingView::Gliding& out = view.gliding;
    out.on = true;
    out.phase = static_cast<uint8_t>(g->phase);
    out.step = g->step;
    out.lift = g->lift;
    out.vx = g->vx;
    out.vy = g->vy;
    out.vz = g->vz;
    out.air = g->air;
    out.yaw = g->yaw;
    out.bank = g->bank;
    out.lean = g->lean;
    out.open = g->phase == GlidePhase::Falling ? 0.0f : std::max(0.02f, g->open);
    out.torn = glide_->tornOf(g->item);
    if (const GliderSpec* s = glide_->specOf(entity)) {
        out.def = s->def;
        out.canopy = s->canopy;
    }
    if (g->phase == GlidePhase::Falling && !g->runs) {
        // Nothing open yet: drawn as any other fall. No landing of its own: the fall rule says how it ends.
        view.traverse.kind = TraverseKind::Drop;
        view.traverse.landing = LandingKind::Hard;
        view.traverse.started = time_.steps - g->step;
    }
}

void Sim::showNests(Snapshot& out) const {
    out.nests.clear();
    for (const Nest& nest : nests_->nests()) {
        NestView view;
        view.id = nest.id;
        view.x = static_cast<float>(nest.cell.x) + 0.5f;
        view.y = static_cast<float>(nest.cell.y) + 0.5f;
        view.z = nest.z;
        view.radius = nest.radius;
        view.home = nest.home;
        view.captives = nest.captives;
        out.nests.push_back(std::move(view));
    }
}

}  // namespace colony
