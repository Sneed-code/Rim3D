// Creatures on their own wings, the Sim's side (docs/design/flight.md): what the flight rule asks of the map, and the snapshot.
#include "ColonySim/Fighters.h"
#include "ColonySim/Flight.h"
#include "ColonySim/Jobs.h"
#include "ColonySim/Map.h"
#include "ColonySim/Nests.h"
#include "ColonySim/Parkour.h"
#include "ColonySim/Plants.h"
#include "ColonySim/Random.h"
#include "ColonySim/Raids.h"
#include "ColonySim/Regions.h"
#include "ColonySim/Sim.h"
#include "ColonySim/SkyRocks.h"
#include "ColonySim/Snapshot.h"
#include "ColonySim/Things.h"
#include "ColonySim/Thrown.h"
#include "ColonySim/WorkFlights.h"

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
    flight_->setSurface([this](float x, float y, float under) {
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
    });
    if (map_.hasSkyLevel()) {
        flight_->setRocks([this](float x, float y, float z, float& outX, float& outY) {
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
        });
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
    flight_->setTrees([this](float x, float y) {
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
    });
    fighters_->setFlight(flight_.get(), &rng_);
    jobs_->addWay(flight_.get());
    // Then a craft that is free (WorkFlights.h).
    workFlights_ = std::make_unique<WorkFlights>(*things_, map_, *aircraft_, *health_, *jobs_, time_);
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
    raids_->setLifter([this](Entity raider, Entity captive) {
        if (flight_->canFly(raider)) {
            flight_->take(raider, captive, true);
        }
    });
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
    }
    fly.strikeIn = flight_->strikeIn(entity);
    fly.blow = static_cast<uint8_t>(wing->blow);
    const int64_t since = time_.steps - wing->blowAt;
    fly.sinceBlow = wing->blowAt >= 0 && since < 60 ? static_cast<int>(since) : -1;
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
