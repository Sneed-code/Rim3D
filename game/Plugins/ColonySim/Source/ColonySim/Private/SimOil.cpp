// The sim's oil works: links, the tile's field and vehicles' fuel (docs/design/oil.md).
#include "ColonySim/Aircraft.h"
#include "ColonySim/CityGround.h"
#include "ColonySim/Combat.h"
#include "ColonySim/Construction.h"
#include "ColonySim/Filth.h"
#include "ColonySim/Fire.h"
#include "ColonySim/Flood.h"
#include "ColonySim/MapPlan.h"
#include "ColonySim/Oil.h"
#include "ColonySim/Pools.h"
#include "ColonySim/Power.h"
#include "ColonySim/Sim.h"
#include "ColonySim/Things.h"
#include "ColonySim/World.h"

#include <algorithm>
#include <cmath>

namespace colony {

namespace {
constexpr int kOilBagEvery = 30;  // steps between looks into the riders' bags
constexpr int kOilMinMap = 256;
}  // namespace

void Sim::wireOil() {
    oil_ = std::make_unique<OilSystem>(map_, *things_, *plants_, *power_, *combat_, *defs_);
    oil_->setFire(fire_.get());
    oil_->setFlood(flood_.get());
    oil_->setTakesWater([this](CellPos cell) { return swimPools_->takesWater(cell); });
    oil_->setDrop([this](DefId item, int count, const CellRect& rect) { construction_->dropNear(item, count, rect, true); });
    oil_->setFilth([this](CellPos cell, const char* kind) { filth_->add(cell, kind); });
    oil_->setPlanValve([this](CellPos cell, std::string& error) {
        return construction_->placeBlueprint(defs_->idOf("Things", "PipeValve"), DefId{}, cell, Rot4::North, error) != kNoEntity;
    });
    oil_->setFillVehicles([this](float x, float y, float reach, double most) {
        double gave = 0.0;
        std::vector<uint32_t> near;
        for (const Aircraft& a : aircraft_->all()) {
            if ((a.x - x) * (a.x - x) + (a.y - y) * (a.y - y) <= reach * reach && std::fabs(a.vx) + std::fabs(a.vy) < 0.5f) {
                near.push_back(a.id);
            }
        }
        for (const uint32_t id : near) {
            gave += static_cast<double>(aircraft_->addFuel(id, static_cast<float>(most - gave)));
        }
        return gave;
    });
    construction_->setOil(oil_.get());
    power_->setOutputShare([this](Entity building) { return oil_->powerShare(building); });
    fire_->setBurntUp([this](Entity thing) { oil_->onDestroy(thing); });
}

bool Sim::hasOilField() const {
    if (defs_->find("Rules", "OilRules") == nullptr) {
        return false;
    }
    if (settings_.flatMap && !city_) {
        return false;  // a bare test map, or a ship's deck
    }
    if (site_ && world_ != nullptr) {
        return oilFieldOnTile(*world_, *defs_, site_->tile);
    }
    return std::min(map_.width(), map_.height()) >= kOilMinMap;
}

void Sim::placeOilField() {
    if (!hasOilField() || !oil_->patches().empty()) {
        return;
    }
    // The hand-planned start map keeps a place for it (docs/design/start-location.md); elsewhere the seed finds one.
    const PlanArea* const kept = map_.plan() != nullptr ? map_.plan()->area("oil") : nullptr;
    const CellPos spot = kept != nullptr ? CellPos{static_cast<int>(kept->x), static_cast<int>(kept->y), 0} : CellPos{};
    oil_->placeField(splitMix64(settings_.seed ^ 0x6F696CULL), !settings_.world.visit, kept != nullptr ? &spot : nullptr);
}

// A rider with chemfuel in the bag tops the tank up as they go, as a jump pack is.
void Sim::vehicleFuelStep() {
    if (time_.steps % kOilBagEvery != 0) {
        return;
    }
    entt::registry& reg = things_->registry();
    const DefId chemfuel = defs_->idOf("Things", "Chemfuel");
    std::vector<std::pair<uint32_t, Entity>> riders;
    for (const Aircraft& a : aircraft_->all()) {
        if (a.rider != kNoEntity && aircraft_->fuelRoom(a.id) >= 1.0f) {
            riders.emplace_back(a.id, a.rider);
        }
    }
    for (const auto& [craft, rider] : riders) {
        Gear* gear = reg.valid(rider) ? reg.try_get<Gear>(rider) : nullptr;
        if (gear == nullptr) {
            continue;
        }
        for (size_t i = 0; i < gear->inventory.size() && aircraft_->fuelRoom(craft) >= 1.0f;) {
            const Entity item = gear->inventory[i];
            StackCount* stack = reg.valid(item) && reg.all_of<Thing>(item) && reg.get<Thing>(item).def == chemfuel ? reg.try_get<StackCount>(item) : nullptr;
            if (stack == nullptr) {
                ++i;
                continue;
            }
            const int pour = std::min(stack->count, static_cast<int>(aircraft_->fuelRoom(craft)));
            aircraft_->addFuel(craft, static_cast<float>(pour));
            if (pour >= stack->count) {
                gear->inventory.erase(gear->inventory.begin() + static_cast<std::ptrdiff_t>(i));
                things_->destroy(item);
            } else {
                stack->count -= pour;
                ++i;
            }
        }
    }
}

}  // namespace colony
