// Fishing and boats, the Sim's side (docs/design/fishing.md, boats.md): what they ask of the rest of the game, the player's
// orders, voyages to other coasts, and the snapshot.
#include "ColonySim/Aircraft.h"
#include "ColonySim/Animals.h"
#include "ColonySim/Boats.h"
#include "ColonySim/Commands.h"
#include "ColonySim/Construction.h"
#include "ColonySim/Fighters.h"
#include "ColonySim/Fishing.h"
#include "ColonySim/Health.h"
#include "ColonySim/Jobs.h"
#include "ColonySim/Map.h"
#include "ColonySim/Needs.h"
#include "ColonySim/Parkour.h"
#include "ColonySim/PawnCarry.h"
#include "ColonySim/Riding.h"
#include "ColonySim/Sim.h"
#include "ColonySim/Snapshot.h"
#include "ColonySim/StarPorts.h"
#include "ColonySim/Things.h"
#include "ColonySim/TransportPods.h"
#include "ColonySim/Weather.h"
#include "ColonySim/World.h"

#include <algorithm>
#include <cmath>
#include <memory>

namespace colony {

namespace {

constexpr float kSeaHungry = 0.3f;   // a crew comes in to eat
constexpr float kSeaTired = 0.25f;
constexpr float kFisherLeaves = 0.1f;    // an animal that fishes leaves the last of them alone
constexpr float kFisherOneFish = 0.25f;  // food in one fish

}  // namespace

void Sim::wireWaters() {
    fishing_ = std::make_unique<FishingSystem>(map_, *things_, *defs_, settings_.seed);
    fishing_->setClimate([this] { return outdoorTemperature(); }, [this] { return site_ ? site_->temperature : 20.0f; });
    boats_ = std::make_unique<BoatSystem>(map_, *things_, *aircraft_, *riding_, *fishing_, *defs_, time_);
    BoatSystem::Links links;
    links.speed = [this](Entity pawn) { return jobs_->fishingSpeed(pawn); };
    links.yield = [this](Entity pawn) { return jobs_->fishingYield(pawn); };
    links.learn = [this](Entity pawn, double xp) { jobs_->addSkillXp(pawn, "Animals", xp); };
    links.wantsHome = [this](Entity pawn) {
        const Needs* needs = things_->registry().try_get<Needs>(pawn);
        return health_->incapacitated(pawn) || (needs != nullptr && (needs->food < kSeaHungry || needs->rest < kSeaTired));
    };
    links.drop = [this](DefId item, int count, CellPos cell) { construction_->dropNear(item, count, CellRect{cell.x, cell.y, 1, 1, cell.level}); };
    links.danger = [this] {
        const auto all = things_->registry().view<const Fighter, const Position>();
        return std::any_of(all.begin(), all.end(), [this](Entity e) { return killSideOf(e) == KillSide::Enemy && !health_->incapacitated(e); });
    };
    boats_->setLinks(std::move(links));
    construction_->setFishing(fishing_.get());
    jobs_->setWaters(fishing_.get(), boats_.get(), aircraft_.get(), riding_.get());
    jobs_->setFishBite([this](Entity pawn, const std::string& how, float amount) {
        if (const DefId type = defs_->idOf("DamageTypes", how); type.valid()) {
            health_->applyDamage(pawn, type, amount, -1, rng_);
        }
    });
    // Caimans eat out of the same stock people fish from (docs/design/wildlife.md).
    animals_->setFishing([this](CellPos bank, float wanted) {
        for (int i = 0; i < 25; ++i) {  // the water beside it
            const CellPos c{bank.x + i % 5 - 2, bank.y + i / 5 - 2, 0};
            if (fishing_->densityAt(c) > kFisherLeaves) {
                return kFisherOneFish * static_cast<float>(fishing_->take(c, static_cast<int>(std::ceil(wanted / kFisherOneFish))));
            }
        }
        return 0.0f;
    });
}

void Sim::stepWaters(bool calendar) {
    const WindDirection way = weather_->windDirection();
    const float wind = static_cast<float>(weather_->windStrength());
    aircraft_->setWind(static_cast<float>(way.x) * wind, static_cast<float>(way.y) * wind);
    fishing_->fill();  // the first step only: the map is all there by then
    if (calendar) {
        if (time_.seconds % 3600 == 1800) {
            fishing_->survey();  // dams, dykes and dug basins since
        }
        fishing_->step(time_.seconds);
    }
    fishing_->stepLines(time_.steps);
    boats_->step();
}

// The boat a drafted or walked pawn steers, 0 for none.
uint32_t Sim::helmOf(Entity pawn) const {
    const Aircraft* a = aircraft_->ridden(pawn);
    const AircraftSpec* s = a != nullptr ? aircraft_->spec(a->def) : nullptr;
    return s != nullptr && s->boat ? a->id : 0;
}

void Sim::applyWaterOrder(const WaterOrderCommand& command, uint64_t id) {
    std::string error;
    bool ok = false;
    fishing_->fill();
    const std::string& does = command.action;
    if (does == "ground") {
        ok = fishing_->addZone(command.rect, error) != 0;
    } else if (does == "removeGround") {
        ok = fishing_->removeZone(command.boat);
    } else if (does == "setGround") {
        ok = fishing_->setZone(command.boat, command.x != 0.0f, static_cast<double>(command.y));
    } else if (does == "cast" || does == "strike" || does == "reel") {
        const entt::registry& reg = things_->registry();
        if (!things_->spawned(command.pawn) || !reg.all_of<PlayerControl>(command.pawn) || health_->incapacitated(command.pawn)) {
            error = "that pawn isn't under direct control";
        } else if (does == "reel") {
            fishing_->reel(command.pawn);
            ok = true;
        } else if (parkour_->busy(command.pawn) || pawnCarrier_->carrying(command.pawn) != kNoEntity || pawnSwimming(command.pawn)) {
            error = "its hands aren't free";
        } else if (does == "cast") {
            ok = fishing_->cast(command.pawn, command.x, command.y, time_.steps, error);
        } else {
            FishHaul haul;
            ok = fishing_->strike(command.pawn, jobs_->skillLevel(command.pawn, "Animals"), time_.steps, time_.seconds, haul, error);
            if (ok && haul.item.valid()) {
                landForPlayer(command.pawn, haul);
            }
        }
    } else if (does == "sail") {
        ok = boats_->sailTo(command.boat, command.x, command.y, error);
    } else if (does == "fish") {
        ok = boats_->fishHere(command.boat, error);
    } else if (does == "stop") {
        ok = boats_->stop(command.boat);
    } else if (does == "work") {
        ok = boats_->setWork(command.boat, command.value != 0);
    } else if (does == "load") {
        ok = boats_->want(command.boat, defs_->idOf("Things", command.item), command.value, error);
    } else if (does == "unload") {
        ok = boats_->unload(command.boat, error);
    } else {
        error = "no such order";
    }
    if (!ok) {
        commandFailed(id, error.empty() ? "that can't be done" : "water: " + error);
    }
}

// The player's catch: into the boat's hold when there is one under them, else at their feet.
void Sim::landForPlayer(Entity pawn, const FishHaul& haul) {
    const entt::registry& reg = things_->registry();
    const Rider* rider = reg.try_get<Rider>(pawn);
    int left = haul.count;
    if (rider != nullptr && rider->craft != 0) {
        left -= boats_->load(rider->craft, haul.item, haul.count);
    }
    if (left > 0) {
        const CellPos at = cellOf(reg.get<Position>(pawn));
        construction_->dropNear(haul.item, left, CellRect{at.x, at.y, 1, 1, at.level});
    }
    jobs_->addSkillXp(pawn, "Animals", 60.0);
    if (haul.hurt > 0.0f) {
        if (const DefId type = defs_->idOf("DamageTypes", haul.hurts); type.valid()) {
            health_->applyDamage(pawn, type, haul.hurt, -1, rng_);
        }
    }
    Event e;
    e.type = EventType::FishLanded;
    e.thing = pawn;
    e.count = haul.count;
    e.message = defs_->get(haul.item).defName();
    events_.push_back(std::move(e));
}

// ---- Voyages ------------------------------------------------------------------------------------

bool Sim::tileHasSea(int tile) const {
    if (world_ == nullptr || tile < 0) {
        return map_.coast().on;
    }
    const WorldSite site = world_->siteFor(tile);
    const auto wet = std::count(site.waterEdges.begin(), site.waterEdges.end(), true);
    return wet > 0 && wet < 8;
}

bool Sim::checkVoyage(uint32_t craft, const Sim& from, int tile, std::string& error) const {
    if (tile == kStarshipOrbit) {
        error = "it is a boat";
        return false;
    }
    if (!from.map_.coast().on) {
        error = "there is no sea here to sail out on";
        return false;
    }
    if (!tileHasSea(tile)) {
        error = "that place doesn't lie on the coast";
        return false;
    }
    const Aircraft* a = from.aircraft_->find(craft);
    const float fuel = from.aircraft_->fuelShare(*a);
    if (fuel >= 0.0f && fuel < 0.4f) {
        error = "it needs its tank nearly half full for a voyage";
        return false;
    }
    if (a->tilt > 0.2f || a->hp < 0.4f * from.aircraft_->spec(a->def)->maxHp) {
        error = "it isn't fit for the open sea: mend it at a slipway first";
        return false;
    }
    return true;
}

// Off the map with everybody in it and what is in its hold.
void Sim::putToSea(ShuttleTrip& trip) {
    const Aircraft* a = aircraft_->find(trip.aircraft);
    trip.hp = a->hp;
    trip.fuel = std::max(0.0f, a->fuel < 0.0f ? aircraft_->spec(a->def)->fuelTank : a->fuel);
    for (const auto& [item, count] : boats_->emptyHold(trip.aircraft)) {
        trip.cargo.push_back(ShuttleCargo{defs_->get(item).defName(), count});
    }
    const Entity helm = a->rider;
    std::vector<Entity> aboard;
    for (const auto [e, r] : things_->registry().view<const Rider>().each()) {
        if (r.craft == trip.aircraft && e != helm) {
            aboard.push_back(e);
        }
    }
    std::sort(aboard.begin(), aboard.end());
    if (helm != kNoEntity) {
        aboard.insert(aboard.begin(), helm);
    }
    aircraft_->takeAway(trip.aircraft);
    for (const Entity e : aboard) {
        things_->registry().remove<PlayerControl>(e);
        things_->registry().remove<Rider>(e);
        things_->despawn(e);
        trip.pawns.push_back(e);
    }
}

// In from the open sea, the crew aboard, on its way to a landing. False when no boat can come in here.
bool Sim::comeInFromSea(ShuttleTrip& trip, const std::vector<Entity>& crew, std::string& error) {
    const DefId craft = defs_->idOf("Things", trip.def);
    const AircraftSpec* spec = craft.valid() ? aircraft_->spec(craft) : nullptr;
    float x = 0.0f;
    float y = 0.0f;
    float yaw = 0.0f;
    uint32_t id = 0;
    if (spec == nullptr || !boats_->openEdge(*spec, -trip.wayX, -trip.wayY, x, y, yaw) || !aircraft_->launch(craft, x, y, yaw, kPlayerFaction, id, error)) {
        error = "no way in from the sea";
        return false;
    }
    aircraft_->setCondition(id, trip.hp, trip.fuel);
    BoatGoods goods;
    for (const ShuttleCargo& c : trip.cargo) {
        if (const DefId item = defs_->idOf("Things", c.item); item.valid() && c.count > 0) {
            goods.emplace_back(item, c.count);
        }
    }
    boats_->setHold(id, std::move(goods));
    pods_->landHere(crew, {}, CellPos{static_cast<int>(x), static_cast<int>(y), 0});
    std::string ignored;
    for (const Entity e : crew) {
        riding_->mountCraft(e, id, 255, false, ignored);
    }
    const Aircraft* a = aircraft_->find(id);
    trip.aircraft = id;
    if (a->rider == kNoEntity || !boats_->comeIn(id, error)) {
        // Nowhere to land: the crew wades in from where it lies, and the hold is put out with them.
        for (const Entity e : crew) {
            riding_->dismount(e, ignored);
        }
    }
    return true;
}

// ---- The snapshot -------------------------------------------------------------------------------

void Sim::writeWaters(Snapshot& out) const {
    WatersView& w = out.waters;
    w.grounds.clear();
    w.lines.clear();
    w.boats.clear();
    w.shoals.clear();
    w.traps.clear();
    w.windX = 0.0f;
    w.windY = 0.0f;
    const WindDirection way = weather_->windDirection();
    const float wind = static_cast<float>(weather_->windStrength());
    w.windX = static_cast<float>(way.x) * wind;
    w.windY = static_cast<float>(way.y) * wind;
    for (const FishingZone& z : fishing_->zones()) {
        FishingGroundView g;
        g.id = z.id;
        g.rect = z.rect;
        g.on = z.on;
        g.keep = static_cast<float>(z.keep);
        // The water with the most of the ground, looked at every few cells.
        std::vector<int> seen(fishing_->bodies().size(), 0);
        int best = -1;
        const int step = std::max(1, std::max(z.rect.sizeX, z.rect.sizeY) / 24);
        for (int y = z.rect.minY; y < z.rect.minY + z.rect.sizeY; y += step) {
            for (int x = z.rect.minX; x < z.rect.minX + z.rect.sizeX; x += step) {
                const int b = fishing_->bodyAt(CellPos{x, y, 0});
                if (b >= 0 && ++seen[static_cast<size_t>(b)] > (best >= 0 ? seen[static_cast<size_t>(best)] : 0)) {
                    best = b;
                }
            }
        }
        if (best >= 0) {
            const WaterBody& body = fishing_->bodies()[static_cast<size_t>(best)];
            g.water = body.kind;
            g.full = body.most > 0.0 ? static_cast<float>(body.total() / body.most) : 0.0f;
            // What lives here, the commonest first.
            std::vector<std::pair<double, DefId>> kinds;
            for (size_t k = 0; k < body.stock.size(); ++k) {
                if (body.stock[k] >= 1.0) {
                    kinds.emplace_back(-body.stock[k], fishing_->species()[k].item);
                }
            }
            std::sort(kinds.begin(), kinds.end(), [](const auto& l, const auto& r) { return l.first != r.first ? l.first < r.first : l.second.value < r.second.value; });
            for (size_t k = 0; k < kinds.size() && k < 5; ++k) {
                g.kinds.push_back(kinds[k].second);
            }
        }
        w.grounds.push_back(std::move(g));
    }
    for (const PlayerLine& l : fishing_->lines()) {
        w.lines.push_back(FishingLineView{l.pawn, l.x, l.y, time_.steps >= l.biteAt && time_.steps <= l.biteEnds, static_cast<int>(time_.steps - l.castAt)});
    }
    // Colonists fishing for work: the float in front of them.
    for (const auto [e, worker] : things_->registry().view<const Worker>().each()) {
        CellPos water;
        if (worker.job.type == JobType::Fish && worker.job.site == kNoEntity && jobs_->atItsPlace(e) && fishing_->floatFrom(worker.job.cell, water)) {
            w.lines.push_back(FishingLineView{e, static_cast<float>(water.x) + 0.5f, static_cast<float>(water.y) + 0.5f, worker.job.progress > 0.96f,
                                              static_cast<int>(std::min<int64_t>(worker.job.until, 100000))});
        }
    }
    std::sort(w.lines.begin(), w.lines.end(), [](const FishingLineView& l, const FishingLineView& r) { return l.pawn < r.pawn; });
    for (const FishShoal& s : fishing_->shoals(time_.seconds)) {
        w.shoals.push_back(ShoalView{s.x, s.y, s.radius});
    }
    for (const auto [e, trap] : things_->registry().view<const TrapCatch>().each()) {
        w.traps.push_back(FishTrapView{e, trap.held(), fishing_->trapSpec(things_->registry().get<Thing>(e).def).holds});
    }
    std::sort(w.traps.begin(), w.traps.end(), [](const FishTrapView& l, const FishTrapView& r) { return l.trap < r.trap; });
    for (const Aircraft& a : aircraft_->all()) {
        const AircraftSpec* s = aircraft_->spec(a.def);
        if (s == nullptr || !s->boat) {
            continue;
        }
        BoatView v;
        v.craft = a.id;
        v.water = a.tilt;
        v.surface = aircraft_->boatSurface(a.x, a.y);
        v.waves = aircraft_->waveHeight(a.x, a.y);
        v.holdMost = s->hold;
        if (const BoatState* b = boats_->find(a.id)) {
            v.task = b->task;
            v.work = b->work;
            v.holdKg = static_cast<float>(boats_->holdKg(*b));
            v.hold = b->hold;
            v.wanted = b->wanted;
            v.goalX = b->goalX;
            v.goalY = b->goalY;
        }
        w.boats.push_back(std::move(v));
    }
}

}  // namespace colony
