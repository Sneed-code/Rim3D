// The railway on the sim's map (docs/design/railway.md): made with the map, stepped with it.

#include "ColonySim/Sim.h"

#include "ColonySim/CityGround.h"
#include "ColonySim/Combat.h"
#include "ColonySim/Highway.h"
#include "ColonySim/OtherMaps.h"
#include "ColonySim/OuterLand.h"
#include "ColonySim/RailDress.h"
#include "ColonySim/Railway.h"
#include "ColonySim/Riding.h"
#include "ColonySim/Things.h"
#include "ColonySim/Thrown.h"
#include "ColonySim/TownGen.h"
#include "ColonySim/Trains.h"
#include "ColonySim/World.h"

#include <algorithm>
#include <cmath>
#include <functional>
#include <memory>
#include <string>
#include <vector>

namespace colony {

namespace {

constexpr float kRailWaitSeconds = 5.0f;  // someone about to step onto the line stands back for a train this near
constexpr float kRailLookM = 1.6f;        // so far ahead of their feet

}  // namespace

int Sim::townSizeHere() const {
    if (!world_ || !site_ || !settings_.world.visit) {
        return 0;
    }
    const int settlement = world_->tile(site_->tile).settlement;
    if (settlement == kNoSettlement) {
        return 0;
    }
    if (const std::string name = townLayoutOf(settlement); !name.empty()) {
        if (const Def* layout = defs_->find("TownLayouts", name)) {
            const int size = static_cast<int>(std::max(layout->numberAt("size", 0, 0.0), layout->numberAt("size", 1, 0.0)));
            if (size > 0 && size + 16 <= std::min(map_.width(), map_.height())) {
                return size;
            }
        }
    }
    if (const TownPlan plan = townPlanOf(settlement); plan.size > 0) {
        return plan.size;
    }
    return SettlementRules::read(*defs_).baseSizeMax;
}

CellPos Sim::townSquare(int sizeX, int sizeY, int margin) const {
    const bool byHighway = highway_ && highway_->town.x >= 0;  // where it stands by both, or by the road alone
    if (railway_ && railway_->town.x >= 0 && !highway_ && sizeX <= railway_->townSize && sizeY <= railway_->townSize) {
        return CellPos{railway_->town.x + (railway_->townSize - sizeX) / 2, railway_->town.y + (railway_->townSize - sizeY) / 2, 0};
    }
    if (byHighway && sizeX <= highway_->townSize && sizeY <= highway_->townSize) {
        return CellPos{highway_->town.x + (highway_->townSize - sizeX) / 2, highway_->town.y + (highway_->townSize - sizeY) / 2, 0};
    }
    return openSquare(sizeX, sizeY, margin);
}

// One connected world: how high a railway or highway leaves the map at a point of its edge, so that the next tile's meets it.
// It lies on the shared land there, or a bridge's height over its water. Empty anywhere else.
std::function<float(float, float)> Sim::sharedEdge(float overWater, float overLand) const {
    if (!site_->joined) {
        return {};
    }
    return [this, overWater, overLand](float x, float y) {
        const CellPos c{std::clamp(static_cast<int>(x), 0, map_.width() - 1), std::clamp(static_cast<int>(y), 0, map_.height() - 1), 0};
        float ground = map_.groundHeight(c);
        float water = map_.waterSurface(c);
        if (settings_.land != nullptr) {
            const OuterLandPoint p = settings_.land->at(settings_.landX + static_cast<double>(x), settings_.landY + static_cast<double>(y));
            ground = p.ground - settings_.landZ;
            water = p.waterLevel - settings_.landZ;
        }
        return !std::isnan(water) && water > ground ? water + overWater : ground + overLand;
    };
}

std::unique_ptr<RailLayout> Sim::makeRailway() {
    if (settings_.flatMap || !world_ || !site_ || site_->railWays.empty()) {
        return nullptr;
    }
    const RailRules rules = RailRules::read(*defs_);
    // The city hands its line over on the viaduct: beside one of its districts the rails leave this tile as high as they come out there.
    std::function<float(float, float)> edge = sharedEdge(rules.bridgeLiftM, kRailOverBedM);
    if (edge) {
        const float high = CityRules::read(*defs_).railHighM;
        edge = [this, own = std::move(edge), city = sharedEdge(high, high)](float x, float y) {
            const float w = static_cast<float>(map_.width());
            const float h = static_cast<float>(map_.height());
            const bool aside = std::min(x, w - x) < std::min(y, h - y);
            const bool even = (world_->tileY(site_->tile) & 1) == 0;  // the rows lie half a tile over
            const int dir = aside ? (x < w * 0.5f ? 6 : 2) : y < h * 0.5f ? (x < w * 0.5f ? (even ? 7 : 0) : (even ? 0 : 1)) : (x < w * 0.5f ? (even ? 5 : 4) : (even ? 4 : 3));
            const int next = world_->neighbour(site_->tile, dir);
            return next >= 0 && cityDistrictAt(*world_, *defs_, next).any() ? city(x, y) : own(x, y);
        };
    }
    auto layout = std::make_unique<RailLayout>(planRailway(map_, *site_, rules, townSizeHere(), edge));
    if (!layout->any()) {
        return nullptr;
    }
    shapeRailway(map_, *layout, rules);
    railSolids(map_, *defs_, railStands(map_, *layout, rules, site_->mapSeed));
    return layout;
}

std::unique_ptr<HighwayLayout> Sim::makeHighway() {
    if (settings_.flatMap || !world_ || !site_ || std::find(site_->roadEdges.begin(), site_->roadEdges.end(), RoadKind::Highway) == site_->roadEdges.end()) {
        return nullptr;
    }
    const HighwayRules rules = HighwayRules::read(*defs_);
    auto layout = std::make_unique<HighwayLayout>(planHighway(map_, *site_, rules, townSizeHere(), railway_.get(), sharedEdge(rules.bridgeLiftM, 0.0f)));
    if (!layout->any()) {
        return nullptr;
    }
    shapeHighway(map_, *layout, rules);
    return layout;
}

void Sim::stepTrains() {
    trains_->step(*thrown_, rng_);
    stepPassengers();
    if (railway_->viaduct || std::none_of(trains_->trains().begin(), trains_->trains().end(), [](const TrainView& v) { return !v.standing; })) {
        return;
    }
    // Whoever is about to step onto the line waits for the train to pass; the player's own body is the player's business.
    entt::registry& reg = things_->registry();
    std::vector<Entity> wait;
    for (const auto [e, pos, mover, posture] : reg.view<const Position, const Mover, const Posture>().each()) {
        (void)posture;
        const float speed = std::sqrt(mover.vx * mover.vx + mover.vy * mover.vy);
        if (pos.level != 0 || speed < 0.01f || reg.any_of<PlayerControl, Rider, Held, Thrown>(e)) {
            continue;
        }
        const float ax = pos.x + mover.vx / speed * kRailLookM;
        const float ay = pos.y + mover.vy / speed * kRailLookM;
        const CellPos ahead{static_cast<int>(ax), static_cast<int>(ay), 0};
        if (!map_.inBounds(ahead) || !map_.onRailway(ahead)) {
            continue;
        }
        if (trains_->comingTo(ax, ay, kRailWaitSeconds) >= 0.0f && trains_->comingTo(pos.x, pos.y, kRailWaitSeconds) < 0.0f) {
            wait.push_back(e);
        }
    }
    for (const Entity e : wait) {
        reg.emplace_or_replace<Checked>(e, Checked{0.0f});
    }
}

}  // namespace colony
