// Creatures on their own wings, the Sim's side (docs/design/flight.md): what the flight rule asks of the map, and the snapshot.
#include "ColonySim/Fighters.h"
#include "ColonySim/Flight.h"
#include "ColonySim/Map.h"
#include "ColonySim/Nests.h"
#include "ColonySim/Parkour.h"
#include "ColonySim/Plants.h"
#include "ColonySim/Random.h"
#include "ColonySim/Raids.h"
#include "ColonySim/Sim.h"
#include "ColonySim/Snapshot.h"
#include "ColonySim/Things.h"
#include "ColonySim/Thrown.h"

#include <algorithm>
#include <cmath>
#include <memory>

namespace colony {

namespace {

constexpr float kWingsCrown = 2.2f;  // a tree with its crown stands this many times as high as its bare trunk
constexpr int kWingsCrownCells = 2;  // and its crown reaches this many cells out

}  // namespace

void Sim::setUpFlight() {
    flight_ = std::make_unique<FlightSystem>(*things_, map_, *combat_, *melee_, *health_, *thrown_, *defs_, time_);
    flight_->setEventLog(&events_);
    flight_->setSurface([this](float x, float y, float) {
        int level = 0;
        float z = 0.0f;
        bool floor = true;
        return parkour_->surfaceBelow(x, y, 1.0e6f, level, z, floor) ? z : map_.heightAt(x, y) + Map::kLevelHeightM;
    });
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
    raids_->setLifter([this](Entity raider, Entity captive) {
        if (flight_->canFly(raider)) {
            flight_->take(raider, captive, true);
        }
    });
    raids_->setWings([this](Entity pawn) { return flight_->canFly(pawn); });
    nests_ = std::make_unique<NestSystem>(*this, splitMix64(settings_.seed ^ 0x6E65737473ULL));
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
