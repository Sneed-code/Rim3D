// Developer options for looking round the world (sneed 2026-12-22, docs/design/dev-travel.md): the main pawn is on any world
// tile at once and home again, can't be hurt, and nobody turns hostile. The commands are GodModeCommand's SafeOn to Travel.
#include "ColonySim/Aircraft.h"
#include "ColonySim/Animals.h"
#include "ColonySim/Caravans.h"
#include "ColonySim/Colonist.h"
#include "ColonySim/Commands.h"
#include "ColonySim/Defense.h"
#include "ColonySim/Events.h"
#include "ColonySim/Fighters.h"
#include "ColonySim/Health.h"
#include "ColonySim/Jobs.h"
#include "ColonySim/Narrator.h"
#include "ColonySim/Needs.h"
#include "ColonySim/OtherMaps.h"
#include "ColonySim/PawnCarry.h"
#include "ColonySim/Raids.h"
#include "ColonySim/Save.h"
#include "ColonySim/ShipDeck.h"
#include "ColonySim/Starship.h"
#include "ColonySim/Sim.h"
#include "ColonySim/Sites.h"
#include "ColonySim/Things.h"
#include "ColonySim/Trade.h"
#include "ColonySim/TransportPods.h"
#include "ColonySim/World.h"

#include <algorithm>
#include <string>
#include <utility>
#include <vector>

namespace colony {

namespace {

// The player's own pawn: the protagonist, and whoever the player steers.
bool devMainPawn(const entt::registry& reg, Entity pawn) {
    if (!reg.valid(pawn)) {
        return false;
    }
    const Colonist* colonist = reg.try_get<Colonist>(pawn);
    return colonist != nullptr && (colonist->protagonist || reg.all_of<PlayerControl>(pawn));
}

// The protagonist standing on this map, or none.
Entity devProtagonistOn(const Things& things) {
    for (const auto [pawn, colonist] : things.registry().view<const Colonist>().each()) {
        if (colonist.protagonist && things.spawned(pawn)) {
            return pawn;
        }
    }
    return kNoEntity;
}

}  // namespace

void Sim::guardPawns() {
    health_->setSafe([this](Entity pawn) {
        if (dev_.safe && devMainPawn(things_->registry(), pawn)) {
            return true;
        }
        const Aircraft* const flown = aircraft_->ridden(pawn);  // whoever sits on the starship's bridge has its hull round them
        return flown != nullptr && starship_ && flown->def == starship_->craftDef();
    });
}

void Sim::shareDevOptions() {
    fighters_->setPeace(dev_.peace);
    raids_->setPeace(dev_.peace);
    defense_->setPeace(dev_.peace);
    animals_->setPeace(dev_.peace);
    narrator_->setPeace(dev_.peace);
    trade_->setPeace(dev_.peace);
    allies_->setPeace(dev_.peace);
}

void Sim::setDevOptions(bool safe, bool peace) {
    const bool newlySafe = safe && !dev_.safe;
    const bool newlyPeace = peace && !dev_.peace;
    dev_.safe = safe;
    dev_.peace = peace;
    shareDevOptions();
    if (newlySafe) {
        std::vector<Entity> pawns;
        for (const Entity pawn : things_->registry().view<const Colonist>()) {
            if (devMainPawn(things_->registry(), pawn)) {
                pawns.push_back(pawn);
            }
        }
        std::sort(pawns.begin(), pawns.end());
        for (const Entity pawn : pawns) {
            health_->makeWell(pawn);
        }
    }
    if (newlyPeace) {
        fighters_->standDown();
    }
    for (OtherMap& m : otherMaps_) {
        m.sim->setDevOptions(safe, peace);
    }
}

void Sim::stepDevOptions() {
    if (!dev_.safe) {
        return;
    }
    // Hunger can't bring it down either.
    entt::registry& reg = things_->registry();
    for (const auto [pawn, needs] : reg.view<Needs>().each()) {
        if (needs.malnutrition > 0.0f && devMainPawn(reg, pawn)) {
            needs.malnutrition = 0.0f;
        }
    }
}

Entity Sim::walkAcross(int fromTile, Entity pawn, int toTile, CellPos spot, CellPos& at, std::string& error) {
    const std::vector<Entity> arrived = bringAcross(fromTile, {pawn}, toTile, spot, at, error);
    return arrived.empty() ? kNoEntity : arrived.front();
}

std::vector<Entity> Sim::bringAcross(int fromTile, const std::vector<Entity>& pawns, int toTile, CellPos spot, CellPos& at, std::string& error) {
    const int homeTile = world_->startTile();
    const bool home = toTile == homeTile;
    Sim* const from = fromTile == homeTile ? this : otherMap(fromTile);
    Sim* const to = home ? this : otherMap(toTile);
    entt::registry& src = from->things_->registry();

    // Off its map: let go, its hands empty, and with it the weapons god mode gave it, so that they can still be taken back.
    const CellPos leaving = cellOf(src.get<Position>(pawns.front()));
    const bool ours = from->fighters_->factionOf(pawns.front()) == kPlayerFaction;
    for (const Entity pawn : pawns) {
        if (src.all_of<PlayerControl>(pawn)) {
            from->applyCommand(ControlPawnCommand{kNoEntity}, 0);
        }
        from->jobs_->interrupt(pawn, "travelled away");
        from->jobs_->putDown(pawn);
    }
    std::vector<Entity> roots = pawns;
    for (const Entity gift : from->godMode_.gifts) {
        const EquippedBy* owner = src.valid(gift) && src.all_of<GodGift>(gift) ? src.try_get<EquippedBy>(gift) : nullptr;
        if (owner != nullptr && std::find(pawns.begin(), pawns.end(), owner->pawn) != pawns.end() && !src.all_of<Position>(gift)) {
            roots.push_back(gift);
        }
    }
    for (const Entity pawn : pawns) {
        from->things_->despawn(pawn);
    }

    // A colonist of the colony fills the place kept for it, or keeps one while it is away.
    entt::registry& homeReg = things_->registry();
    std::vector<Entity> places(pawns.size(), kNoEntity);
    for (const auto [e, away] : homeReg.view<const AwayPawn>().each()) {
        for (size_t i = 0; i < pawns.size(); ++i) {
            if (from != this && away.tile == fromTile && away.there == pawns[i]) {
                places[i] = e;
            }
        }
    }
    std::vector<Entity> into(roots.size(), kNoEntity);
    if (home) {
        std::copy(places.begin(), places.end(), into.begin());
    }
    std::vector<Entity> moved;
    if (!moveOffMapThings(*from, roots, *to, into, from == this && ours, moved, error)) {
        from->pods_->landHere(pawns, {}, leaving);
        return {};
    }
    for (size_t i = 0; i < pawns.size(); ++i) {
        const Entity place = from == this ? pawns[i] : places[i];
        if (AwayPawn* away = !home && homeReg.valid(place) ? homeReg.try_get<AwayPawn>(place) : nullptr) {
            away->tile = toTile;
            away->there = moved[i];
        }
    }
    const std::vector<Entity> arrived(moved.begin(), moved.begin() + static_cast<std::ptrdiff_t>(pawns.size()));
    for (size_t i = pawns.size(); i < moved.size(); ++i) {
        to->things_->registry().emplace_or_replace<GodGift>(moved[i]);
        to->godMode_.gifts.push_back(moved[i]);
        std::erase(from->godMode_.gifts, roots[i]);
    }
    at = to->pods_->landHere(arrived, {}, spot);
    return arrived;
}

bool Sim::devTravel(int tile, std::string& error) {
    if (world_ == nullptr || settings_.world.visit) {
        error = "there is no world map in this game to travel over";
        return false;
    }
    const int homeTile = world_->startTile();
    if (tile < 0 || tile >= world_->tileCount()) {
        error = "no such tile";
        return false;
    }
    if (tile != homeTile && !world_->canVisit(tile) && tile != shipDeckTile(*world_, *defs_)) {
        error = "there is no ground to stand on there";
        return false;
    }
    // Where the main pawn is.
    Sim* from = this;
    int fromTile = homeTile;
    Entity pawn = devProtagonistOn(*things_);
    for (OtherMap& m : otherMaps_) {
        if (pawn == kNoEntity) {
            pawn = devProtagonistOn(*m.sim->things_);
            from = m.sim.get();
            fromTile = m.tile;
        }
    }
    if (pawn == kNoEntity) {
        error = "your main character isn't standing on any map (dead, or on the road)";
        return false;
    }
    if (tile == fromTile) {
        error = "you are there already";
        return false;
    }
    entt::registry& src = from->things_->registry();
    if (src.get<Health>(pawn).dead) {
        error = "your main character is dead";
        return false;
    }
    if (from->pawnCarrier_->carrying(pawn) != kNoEntity || src.all_of<HandCarried>(pawn)) {
        error = "put down who you carry first";
        return false;
    }
    if (from->aircraft_->ridden(pawn) != nullptr) {
        from->aircraft_->dismount(pawn, error);
        if (from->aircraft_->ridden(pawn) != nullptr) {
            error = "land and get out of the machine first";
            return false;
        }
    }
    const bool home = tile == homeTile;
    const bool newMap = !home && otherMap(tile) == nullptr;
    Sim* to = this;
    if (!home) {
        OtherMap* made = makeOtherMap(tile, error);
        if (made == nullptr) {
            return false;
        }
        to = made->sim.get();
        // Making a map can move the list of them, not the maps themselves: `from` still stands.
    }

    const CellPos leaving = cellOf(src.get<Position>(pawn));
    // Down: at home where it left from; at a settlement in the middle of it; aboard the ship in its hangar; elsewhere in the middle of the map.
    CellPos spot{-1, -1, 0};
    if (home && dev_.homeX >= 0) {
        spot = CellPos{dev_.homeX, dev_.homeY, 0};
    } else if (!home && to->shipDeck() != nullptr) {
        spot = to->shipDeck()->arrival;
    } else if (!home) {
        for (const Visit& visit : to->trade_->state().visits) {
            if (visit.kind == VisitKind::Settlement && visit.range > 0) {
                spot = visit.spot;
            }
        }
    }
    from->applyCommand(ControlPawnCommand{kNoEntity}, 0);
    CellPos at;
    const Entity arrived = walkAcross(fromTile, pawn, tile, spot, at, error);
    if (arrived == kNoEntity) {
        return false;
    }
    if (home && !godMode_.on) {
        godModeTakeWeapons();  // given on another map: god mode is off here
    }
    if (dev_.safe) {
        to->health_->makeWell(arrived);
    }
    if (!to->health_->incapacitated(arrived)) {
        to->applyCommand(ControlPawnCommand{arrived}, 0);  // the player steers it on, in third person
    }

    // The map it left is dropped in a while if only dev travel made it; the one it is on now stays while it is there.
    if (from == this) {
        dev_.homeX = leaving.x;
        dev_.homeY = leaving.y;
    } else if (home) {
        dev_.homeX = -1;
        dev_.homeY = -1;
    }
    for (DevMap& m : dev_.maps) {
        if (m.tile == fromTile) {
            m.leftAt = time_.steps;
        } else if (m.tile == tile) {
            m.leftAt = -1;
        }
    }
    if (newMap) {
        dev_.maps.push_back(DevMap{tile, -1});
    }
    Event e;
    e.type = EventType::OtherMapEntered;
    e.count = 0;  // no caravan
    e.amount = static_cast<float>(home ? -1 : tile);
    e.cell = at;
    e.message = home ? std::string() : placeName(tile);
    events_.push_back(std::move(e));
    return true;
}

// Looking at twenty towns must not leave twenty towns running and in every save: a map that only dev travel made goes
// DevOptions::kDropSteps after the main pawn left it by dev travel, unless someone of the colony is there or on the way. The
// same tile gives the same map again.
void Sim::dropDevMaps() {
    for (size_t i = 0; i < dev_.maps.size();) {
        const DevMap entry = dev_.maps[i];
        if (entry.leftAt < 0 || time_.steps - entry.leftAt < DevOptions::kDropSteps) {
            ++i;
            continue;
        }
        dev_.maps.erase(dev_.maps.begin() + static_cast<std::ptrdiff_t>(i));
        const auto map = std::find_if(otherMaps_.begin(), otherMaps_.end(), [&](const OtherMap& m) { return m.tile == entry.tile; });
        if (map == otherMaps_.end()) {
            continue;
        }
        bool used = !map->sim->caravans_->caravans().empty();
        for (const auto [e, away] : things_->registry().view<const AwayPawn>().each()) {
            (void)e;
            used = used || away.tile == entry.tile;
        }
        for (const auto [e, colonist] : map->sim->things_->registry().view<const Colonist>().each()) {
            (void)colonist;
            used = used || (map->sim->things_->spawned(e) && map->sim->fighters_->factionOf(e) == kPlayerFaction);
        }
        for (const ShuttleTrip& trip : shuttleTrips_) {
            used = used || trip.fromMap == entry.tile || trip.to == entry.tile || trip.atMap == entry.tile;
        }
        for (const PodFlight& flight : pods_->flights()) {
            used = used || flight.to == entry.tile;
        }
        for (const Aircraft& machine : map->sim->aircraft_->all()) {
            used = used || machine.faction == kPlayerFaction;
        }
        // A quest's place, or one the colony claimed (Sites.h): what is left there is not made again from the seed.
        for (const Site& site : map->sim->sites_->sites()) {
            used = used || !site.key.empty() || site.claimed;
        }
        if (!used) {
            otherMaps_.erase(map);
        }
    }
}

}  // namespace colony
