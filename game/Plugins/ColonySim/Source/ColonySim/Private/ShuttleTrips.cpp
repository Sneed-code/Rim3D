// Trips by flying machine to other world tiles (docs/design/outland.md step 3, part 2): the machine flies off its map
// with its rider at the controls and the colonists who got in beside it, is off every map for a while, then comes in
// over the tile's map (made the first time) and lands; everyone gets out there.
#include "ColonySim/Sim.h"

#include "ColonySim/AirTraffic.h"
#include "ColonySim/PlayerParty.h"
#include "ColonySim/Aircraft.h"
#include "ColonySim/SkyRocks.h"
#include "ColonySim/Boats.h"
#include "ColonySim/Colonist.h"
#include "ColonySim/Events.h"
#include "ColonySim/Fighters.h"
#include "ColonySim/Health.h"
#include "ColonySim/Map.h"
#include "ColonySim/OtherMaps.h"
#include "ColonySim/Save.h"
#include "ColonySim/StarPorts.h"
#include "ColonySim/Starship.h"
#include "ColonySim/Things.h"
#include "ColonySim/TransportPods.h"
#include "ColonySim/World.h"

#include <algorithm>
#include <cmath>

namespace colony {

namespace {

// How far past its map's edge a departing machine flies before it is off on its way (ours).
constexpr float kShuttleDepartOutM = 300.0f;
// How high over the ground the starship is gone from the sky, on its way to orbit (ours).
constexpr float kShuttleOrbitOutM = 1500.0f;
// How far out from the map's edge an arriving machine comes in (ours).
constexpr float kShuttleArriveOutM = 150.0f;
// Game seconds a 1 km tile of the world takes (ours: a shuttle is quicker than a caravan, slower than a drop pod).
constexpr double kShuttleSecondsPerTile = 20.0;
constexpr double kShuttleMinSeconds = 30.0;
constexpr double kVoyageSlower = 5.0;  // a boat makes eight or nine metres a second where the shuttle makes forty-five

float shuttleOutside(const Map& map, float x, float y) {
    const float ox = x < 0.0f ? -x : (x > static_cast<float>(map.width()) ? x - static_cast<float>(map.width()) : 0.0f);
    const float oy = y < 0.0f ? -y : (y > static_cast<float>(map.height()) ? y - static_cast<float>(map.height()) : 0.0f);
    return std::max(ox, oy);
}

}  // namespace

bool Sim::checkShuttleTrip(uint32_t aircraftId, int map, int tile, Entity pilot, std::string& error) const {
    if (world_ == nullptr || settings_.world.visit) {
        error = "there is no world map to fly over";
        return false;
    }
    const Sim* from = map < 0 ? this : otherMap(map);
    if (from == nullptr) {
        error = "there is no map on that tile";
        return false;
    }
    const int fromTile = map < 0 ? world_->startTile() : map;
    if (tile < 0 || tile >= world_->width() * world_->height()) {
        error = "no such tile";
        return false;
    }
    if (tile == fromTile) {
        error = "it is on that tile already";
        return false;
    }
    if (tile != world_->startTile() && !world_->canVisit(tile)) {
        error = "there is no ground to land on there";
        return false;
    }
    const Aircraft* a = from->aircraft_->find(aircraftId);
    const AircraftSpec* spec = a != nullptr ? from->aircraft_->spec(a->def) : nullptr;
    if (a == nullptr || spec == nullptr) {
        error = "no such aircraft";
        return false;
    }
    if (!spec->rideable || a->faction != kPlayerFaction) {
        error = "only the colony's own riding machines make trips";
        return false;
    }
    if (spec->boat && !checkVoyage(aircraftId, *from, tile, error)) {
        return false;
    }
    const Entity atControls = a->rider != kNoEntity ? a->rider : pilot;
    if (atControls == kNoEntity || from->colonistOf(atControls) == nullptr) {
        error = "a colonist has to be at the controls";
        return false;
    }
    if (a->order == AircraftOrder::Depart) {
        error = "it is on a trip already";
        return false;
    }
    if (a->def == starship_->craftDef() && starship_->state().fuel < starshipTripFuel(fromTile, tile)) {
        error = "it takes " + std::to_string(static_cast<int>(std::ceil(starshipTripFuel(fromTile, tile)))) + " chemfuel to fly there";
        return false;
    }
    if (a->phase != AircraftPhase::Parked && a->phase != AircraftPhase::Settling && a->phase != AircraftPhase::Flying &&
        a->phase != AircraftPhase::Landing && a->phase != AircraftPhase::Lifting && a->phase != AircraftPhase::Spooling && a->phase != AircraftPhase::Taxiing) {
        error = "it can't fly";
        return false;
    }
    return true;
}

// Enough to cross the world and be put down on the other side.
float Sim::starshipTripFuel(int fromTile, int tile) const {
    const StarshipRules& r = starship_->rules();
    return r.fuelTakeOff + r.fuelPerTile * static_cast<float>(pods_->distance(fromTile, tile));
}

double Sim::shuttleTripSeconds(int fromTile, int tile) const {
    return std::max(kShuttleMinSeconds, kShuttleSecondsPerTile * worldTileScale(*defs_) * static_cast<double>(pods_->distance(fromTile, tile)));
}

std::vector<Entity> Sim::shuttlePassengers(uint32_t aircraftId, int map, Entity pilot) const {
    // Free colonists beside it get in (nearest first, by id among equals), up to its seats.
    std::vector<Entity> out;
    const Sim* from = map < 0 ? this : otherMap(map);
    const Aircraft* a = from != nullptr ? from->aircraft_->find(aircraftId) : nullptr;
    const AircraftSpec* spec = a != nullptr ? from->aircraft_->spec(a->def) : nullptr;
    if (spec == nullptr || spec->passengers <= 0) {
        return out;
    }
    const entt::registry& reg = from->things_->registry();
    const int level = from->airTraffic_->levelAt(a->x, a->y, a->z);  // on a roof pad, those up there
    std::vector<std::pair<float, Entity>> near;
    constexpr float kPartyReachM = 15.0f;  // the player's party stands round him, not all of them at the hatch: they go first
    for (const auto [e, colonist, pos] : reg.view<const Colonist, const Position>().each()) {
        (void)colonist;
        const float dx = pos.x - a->x;
        const float dy = pos.y - a->y;
        const float d2 = dx * dx + dy * dy;
        const bool party = partyWith(reg, e);
        const float reach = party ? std::max(spec->boardReach, kPartyReachM) : spec->boardReach;
        if (e == a->rider || e == pilot || d2 > reach * reach || pos.level != level || reg.all_of<PlayerControl>(e) ||
            from->health_->incapacitated(e) || from->aircraft_->ridden(e) != nullptr) {
            continue;
        }
        near.emplace_back(party ? d2 - 1.0e6f : d2, e);
    }
    std::sort(near.begin(), near.end(), [](const auto& l, const auto& r) {
        return l.first != r.first ? l.first < r.first : entt::to_integral(l.second) < entt::to_integral(r.second);
    });
    if (near.size() > static_cast<size_t>(spec->passengers)) {
        near.resize(static_cast<size_t>(spec->passengers));
    }
    for (const auto& [d2, e] : near) {
        (void)d2;
        out.push_back(e);
    }
    return out;
}

bool Sim::startShuttleTrip(uint32_t aircraftId, int map, int tile, std::string& error) {
    if (!checkShuttleTrip(aircraftId, map, tile, kNoEntity, error)) {
        return false;
    }
    Sim* from = map < 0 ? this : otherMap(map);
    const int fromTile = map < 0 ? world_->startTile() : map;
    const Aircraft* a = from->aircraft_->find(aircraftId);
    // The way there on the map: east and west wrap round the world.
    float wx = static_cast<float>(world_->tileX(tile) - world_->tileX(fromTile));
    const float wy = static_cast<float>(world_->tileY(tile) - world_->tileY(fromTile));
    const float half = static_cast<float>(world_->width()) * 0.5f;
    if (wx > half) {
        wx -= static_cast<float>(world_->width());
    } else if (wx < -half) {
        wx += static_cast<float>(world_->width());
    }
    const std::vector<Entity> inside = shuttlePassengers(aircraftId, map, kNoEntity);
    const bool boat = from->aircraft_->spec(a->def)->boat;
    if (boat ? !from->boats_->leave(aircraftId, error) : !from->aircraft_->depart(aircraftId, wx, wy, error)) {
        return false;
    }
    if (a->def == starship_->craftDef()) {
        starship_->useFuel(starshipTripFuel(fromTile, tile) - starship_->rules().fuelTakeOff);
    }
    ShuttleTrip trip;
    trip.fromMap = map;
    trip.to = tile;
    trip.aircraft = aircraftId;
    trip.def = defs_->get(a->def).defName();
    trip.hp = a->hp;
    const float far = std::max(1.0e-3f, std::sqrt(wx * wx + wy * wy));
    trip.wayX = boat ? wx / far : a->cx;
    trip.wayY = boat ? wy / far : a->cy;
    for (const Entity e : inside) {
        from->things_->despawn(e);
        trip.pawns.push_back(e);
    }
    shuttleTrips_.push_back(std::move(trip));
    return true;
}

void Sim::stepShuttleTrips() {
    const auto emitTrip = [this](EventType type, int count, int tile, CellPos cell) {
        Event e;
        e.type = type;
        e.count = count;
        e.amount = static_cast<float>(tile);
        e.cell = cell;
        e.message = world_ != nullptr && tile >= 0 && tile != world_->startTile() ? placeName(tile) : std::string();
        events_.push_back(std::move(e));
    };
    for (size_t i = 0; i < shuttleTrips_.size();) {
        ShuttleTrip& t = shuttleTrips_[i];
        bool done = false;
        if (t.stage == 0) {
            Sim* from = t.fromMap < 0 ? this : otherMap(t.fromMap);
            const Aircraft* a = from != nullptr ? from->aircraft_->find(t.aircraft) : nullptr;
            const AircraftSpec* hull = a != nullptr ? from->aircraft_->spec(a->def) : nullptr;
            if (hull != nullptr && hull->boat && a->phase != AircraftPhase::Crashing && a->phase != AircraftPhase::Wreck) {
                const BoatState* b = from->boats_->find(t.aircraft);
                if (b == nullptr || b->task != BoatTask::Leave) {
                    done = true;  // called back, or nobody at the helm any more: it lies where it is
                } else if (b->route.empty()) {
                    from->putToSea(t);
                    t.progress = 0.0;
                    t.aircraft = 0;
                    t.seconds = shuttleTripSeconds(t.fromMap < 0 ? world_->startTile() : t.fromMap, t.to) * kVoyageSlower;
                    t.stage = 1;
                    emitTrip(EventType::ShuttleDeparted, static_cast<int>(t.pawns.size()), t.to, CellPos{});
                }
            } else if (from == nullptr || a == nullptr || a->phase == AircraftPhase::Crashing || a->phase == AircraftPhase::Wreck ||
                a->order != AircraftOrder::Depart) {
                // Shot down (or turned back) before it left: those inside get out where it came down.
                if (from != nullptr) {
                    const CellPos at = from->pods_->landHere(t.pawns, {}, a != nullptr
                        ? CellPos{std::clamp(static_cast<int>(a->x), 0, from->map_.width() - 1), std::clamp(static_cast<int>(a->y), 0, from->map_.height() - 1), 0}
                        : CellPos{-1, -1, 0});
                    emitTrip(EventType::ShuttleLost, static_cast<int>(t.pawns.size()), t.to, at);
                }
                done = true;
            } else if (t.to == kStarshipOrbit ? a->z - from->map_.heightAt(a->x, a->y) >= kShuttleOrbitOutM
                                              : shuttleOutside(from->map_, a->x, a->y) >= kShuttleDepartOutM) {
                // Far enough out: off every map now, its rider with those inside.
                t.hp = a->hp;
                const Entity rider = a->rider;
                from->aircraft_->takeAway(t.aircraft);
                if (rider != kNoEntity && from->things_->exists(rider)) {
                    from->things_->registry().remove<PlayerControl>(rider);
                    from->things_->despawn(rider);
                    t.pawns.insert(t.pawns.begin(), rider);
                }
                t.progress = 0.0;
                t.aircraft = 0;
                if (starship_->craftDef().valid() && t.def == defs_->get(starship_->craftDef()).defName()) {
                    starship_->state().craft = 0;
                }
                if (t.to == kStarshipOrbit) {
                    t.stage = 3;  // it stays up there until it is told to land or to jump
                    starship_->state().orbit = true;
                    starship_->announce("in orbit", static_cast<float>(t.pawns.size()));
                    ++i;
                    continue;
                }
                const int fromTile = t.fromMap < 0 ? world_->startTile() : t.fromMap;
                t.seconds = shuttleTripSeconds(fromTile, t.to);
                t.stage = 1;
                emitTrip(EventType::ShuttleDeparted, static_cast<int>(t.pawns.size()), t.to, CellPos{});
            }
        } else if (t.stage == 1) {
            t.progress += 1.0;
            if (t.progress >= t.seconds) {
                Sim* from = t.fromMap < 0 ? this : otherMap(t.fromMap);
                const bool home = world_ == nullptr || t.to == world_->startTile();
                std::string error;
                OtherMap* made = home ? nullptr : makeOtherMap(t.to, error);
                Sim* to = home ? this : (made != nullptr ? made->sim.get() : from);
                const int toMap = home ? -1 : (made != nullptr ? t.to : t.fromMap);
                if (from == nullptr || to == nullptr) {
                    done = true;
                } else {
                    std::vector<Entity> inside = t.pawns;
                    if (to != from && !inside.empty()) {
                        // Colonists of the colony fill the places kept for them, or keep them while away.
                        entt::registry& homeReg = things_->registry();
                        std::vector<Entity> into(inside.size(), kNoEntity);
                        if (to == this) {
                            for (const auto [e, away] : homeReg.view<const AwayPawn>().each()) {
                                for (size_t k = 0; k < inside.size(); ++k) {
                                    if (away.tile == t.fromMap && away.there == inside[k]) {
                                        into[k] = e;
                                    }
                                }
                            }
                        }
                        std::vector<Entity> moved;
                        if (moveOffMapThings(*from, inside, *to, into, from == this, moved, error)) {
                            if (from == this) {
                                for (size_t k = 0; k < inside.size(); ++k) {
                                    if (AwayPawn* away = homeReg.try_get<AwayPawn>(inside[k])) {
                                        away->tile = toMap;
                                        away->there = moved[k];
                                    }
                                }
                            } else if (to != this) {
                                for (const auto [e, away] : homeReg.view<AwayPawn>().each()) {
                                    for (size_t k = 0; k < inside.size(); ++k) {
                                        if (away.tile == t.fromMap && away.there == inside[k]) {
                                            away.tile = toMap;
                                            away.there = moved[k];
                                        }
                                    }
                                }
                            }
                            inside = moved;
                        }
                    }
                    const DefId sailed = defs_->idOf("Things", t.def);
                    if (const AircraftSpec* hull = sailed.valid() ? to->aircraft_->spec(sailed) : nullptr; hull != nullptr && hull->boat) {
                        CellPos at;
                        if (to->comeInFromSea(t, inside, error)) {
                            const Aircraft* in = to->aircraft_->find(t.aircraft);
                            at = CellPos{static_cast<int>(in->x), static_cast<int>(in->y), 0};
                        } else {
                            at = to->pods_->landHere(inside, {}, CellPos{-1, -1, 0});  // no way in: put ashore along the coast
                        }
                        emitTrip(EventType::ShuttleLanded, static_cast<int>(inside.size()), toMap, at);
                        shuttleTrips_.erase(shuttleTrips_.begin() + static_cast<std::ptrdiff_t>(i));
                        continue;
                    }
                    // In over the edge on the side it came from, down near the middle.
                    const Map& m = to->map_;
                    const float cxm = static_cast<float>(m.width()) * 0.5f;
                    const float cym = static_cast<float>(m.height()) * 0.5f;
                    const float reach = std::max(cxm, cym) + kShuttleArriveOutM;
                    float ex = cxm - t.wayX * reach;
                    float ey = cym - t.wayY * reach;
                    // Others came in this way a moment ago: beside them.
                    for (int k = 1; k <= 24 && std::any_of(to->aircraft_->all().begin(), to->aircraft_->all().end(), [&](const Aircraft& o) {
                             return !to->aircraft_->standing(o) && std::hypot(o.x - ex, o.y - ey) < 45.0f;
                         });
                         ++k) {
                        const float side = 50.0f * static_cast<float>((k + 1) / 2) * (k % 2 == 1 ? 1.0f : -1.0f);
                        ex = cxm - t.wayX * reach - t.wayY * side;
                        ey = cym - t.wayY * reach + t.wayX * side;
                    }
                    uint32_t id = 0;
                    // To a pad, the landing zone or open ground near the map's middle (air-traffic.md).
                    float padX = cxm + 0.5f;
                    float padY = cym + 0.5f;
                    const DefId craft = defs_->idOf("Things", t.def);
                    const AircraftSpec* spec = to->aircraft_->spec(craft);
                    const bool starship = craft == starship_->craftDef() && craft.valid();
                    float padYaw = 0.0f;
                    if (spec != nullptr && spec->landLength > 0.0f) {
                        // Home to its dock when that is free, else the nearest open ground it fits on.
                        float wantX = cxm;
                        float wantY = cym;
                        if (home && starship) {
                            wantX = starship_->state().dockX;
                            wantY = starship_->state().dockY;
                        }
                        to->findRoomToLand(wantX, wantY, spec->landLength, spec->landWidth, padX, padY, padYaw);
                    }
                    if (to->aircraft_->arrive(craft, ex, ey, padX, padY, t.hp, kPlayerFaction, id, error)) {
                        if (spec != nullptr && spec->landLength > 0.0f) {
                            to->aircraft_->bringDown(id, padX, padY, padYaw);
                        } else if (const SkyRock* island = m.skyRocks().townIsland()) {
                            to->aircraft_->arrivedNew(id, island->x, island->y, Map::kSkyLevel);
                        } else {
                            to->aircraft_->arrivedNew(id, padX, padY, 0);
                        }
                        if (starship) {
                            starship_->state().craft = id;
                            starship_->state().craftMap = toMap;
                        }
                        t.pawns = inside;
                        t.aircraft = id;
                        t.atMap = toMap;
                        t.padX = padX;
                        t.padY = padY;
                        t.stage = 2;
                    } else {
                        const CellPos at = to->pods_->landHere(inside, {}, CellPos{-1, -1, 0});
                        emitTrip(EventType::ShuttleLanded, static_cast<int>(inside.size()), toMap, at);
                        done = true;
                    }
                }
            }
        } else if (t.stage == 2) {
            Sim* at = t.atMap < 0 ? this : otherMap(t.atMap);
            const Aircraft* a = at != nullptr ? at->aircraft_->find(t.aircraft) : nullptr;
            if (at == nullptr) {
                done = true;
            } else if (a == nullptr || a->phase == AircraftPhase::Crashing || a->phase == AircraftPhase::Wreck) {
                const CellPos cell = at->pods_->landHere(t.pawns, {}, CellPos{-1, -1, 0});
                emitTrip(EventType::ShuttleLost, static_cast<int>(t.pawns.size()), t.atMap, cell);
                done = true;
            } else if (a->phase == AircraftPhase::Settling || a->phase == AircraftPhase::Parked) {
                const CellPos pad{std::clamp(static_cast<int>(a->x), 0, at->map_.width() - 1), std::clamp(static_cast<int>(a->y), 0, at->map_.height() - 1), at->airTraffic_->levelAt(a->x, a->y, a->z)};
                const CellPos cell = at->pods_->landHere(t.pawns, {}, pad);
                emitTrip(EventType::ShuttleLanded, static_cast<int>(t.pawns.size()), t.atMap, cell);
                done = true;
            }
        }
        if (done) {
            shuttleTrips_.erase(shuttleTrips_.begin() + static_cast<std::ptrdiff_t>(i));
        } else {
            ++i;
        }
    }
}

}  // namespace colony
