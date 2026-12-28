// Fast travel between the places the player's character has been to (sneed 2026-12-23, docs/design/fast-travel.md). Moving
// between maps is DevTravel.cpp's walkAcross; this file has what is unlocked, when it is allowed and where one arrives.
#include "ColonySim/FastTravel.h"

#include "ColonySim/Aircraft.h"
#include "ColonySim/Animals.h"
#include "ColonySim/Areas.h"
#include "ColonySim/Clock.h"
#include "ColonySim/Colonist.h"
#include "ColonySim/Commands.h"
#include "ColonySim/Defs.h"
#include "ColonySim/Events.h"
#include "ColonySim/Fighters.h"
#include "ColonySim/Fire.h"
#include "ColonySim/Hash.h"
#include "ColonySim/Health.h"
#include "ColonySim/Jobs.h"
#include "ColonySim/Map.h"
#include "ColonySim/MentalBreaks.h"
#include "ColonySim/Movement.h"
#include "ColonySim/OtherMaps.h"
#include "ColonySim/Outland.h"
#include "ColonySim/PawnCarry.h"
#include "ColonySim/Riding.h"
#include "ColonySim/Rooms.h"
#include "ColonySim/ShipDeck.h"
#include "ColonySim/Sim.h"
#include "ColonySim/Sites.h"
#include "ColonySim/Things.h"
#include "ColonySim/Trade.h"
#include "ColonySim/Travel.h"
#include "ColonySim/Water.h"
#include "ColonySim/World.h"

#include <algorithm>
#include <cmath>
#include <string>
#include <utility>

namespace colony {

namespace {

Entity fastTravelMainPawn(const Things& things) {
    for (const auto [pawn, colonist] : things.registry().view<const Colonist>().each()) {
        if (colonist.protagonist && things.spawned(pawn)) {
            return pawn;
        }
    }
    return kNoEntity;
}

}  // namespace

FastTravelRules FastTravelRules::read(const DefDatabase& defs) {
    FastTravelRules r;
    if (const Def* d = defs.find("Rules", "WorldTravelRules"); d != nullptr) {
        r.tileMetres = std::clamp(d->number("tileMetres", r.tileMetres), 50.0, 100000.0);
        r.enemyRadius = std::max(0.0f, static_cast<float>(d->number("enemyRadius", r.enemyRadius)));
        r.calmSeconds = std::max(0.0f, static_cast<float>(d->number("calmSeconds", r.calmSeconds)));
        r.minDistance = std::max(0.0f, static_cast<float>(d->number("minDistance", r.minDistance)));
        r.noteSteps = std::max(1, static_cast<int>(d->integer("noteSteps", r.noteSteps)));
    }
    return r;
}

double worldTileScale(const DefDatabase& defs) { return FastTravelRules::read(defs).tileMetres / 1000.0; }

Sim::Traveller Sim::findTraveller() {
    Traveller t{this, world_ != nullptr ? world_->startTile() : -1, fastTravelMainPawn(*things_)};
    for (OtherMap& m : otherMaps_) {
        if (t.pawn == kNoEntity) {
            t = Traveller{m.sim.get(), m.tile, fastTravelMainPawn(*m.sim->things_)};
        }
    }
    return t;
}

bool Sim::freeTraveller(const Traveller& t, std::string& error) {
    if (t.from->pawnCarrier_->carrying(t.pawn) != kNoEntity || t.from->things_->registry().all_of<HandCarried>(t.pawn)) {
        error = "put down who you carry first";
        return false;
    }
    std::string ignored;
    if (t.from->riding_->of(t.pawn) != nullptr) {
        t.from->riding_->dismount(t.pawn, ignored);
    }
    if (t.from->aircraft_->ridden(t.pawn) != nullptr) {
        t.from->aircraft_->dismount(t.pawn, ignored);
    }
    if (t.from->riding_->of(t.pawn) != nullptr || t.from->aircraft_->ridden(t.pawn) != nullptr) {
        error = "land and get out of the machine first";
        return false;
    }
    return true;
}

const TravelPoint* Sim::travelPoint(uint32_t id) const {
    for (const TravelPoint& p : fastTravel_.points) {
        if (p.id == id) {
            return &p;
        }
    }
    return nullptr;
}

// Every step, on the colony's sim: whether the character fights, and now and then whether it stands somewhere new.
void Sim::stepFastTravel() {
    if (settings_.world.visit) {
        return;  // another map: the colony's sim looks
    }
    const Traveller t = findTraveller();
    if (t.pawn == kNoEntity) {
        return;
    }
    for (const Event& e : t.from->events_) {
        const bool own = (e.type == EventType::ShotFired || e.type == EventType::GrenadeThrown || e.type == EventType::MeleeSwing ||
                          e.type == EventType::PawnInjured || e.type == EventType::PawnPartLost) &&
                         e.thing == t.pawn;
        if (own || (e.type == EventType::MeleeHit && (e.thing == t.pawn || e.target == t.pawn))) {
            fastTravel_.foughtAt = time_.steps;
        }
    }
    if (time_.steps % fastTravelRules_.noteSteps != 0) {
        return;
    }
    const CellPos at = cellOf(t.from->things_->registry().get<Position>(t.pawn));
    if (!t.from->map_.inBounds(at)) {
        return;  // still walking in from outside
    }
    const bool home = t.from == this;
    const int tile = home ? -1 : t.tile;
    const auto add = [&](TravelPointKind kind, CellPos cell, const std::string& name) {
        TravelPoint p;
        p.id = fastTravel_.nextId++;
        p.kind = kind;
        p.tile = tile;
        p.cell = cell;
        p.name = name;
        p.foundAt = time_.seconds;
        Event e;
        e.type = EventType::TravelPointFound;
        e.count = static_cast<int>(p.id);
        e.amount = static_cast<float>(tile);
        e.message = p.name;
        events_.push_back(std::move(e));
        fastTravel_.points.push_back(std::move(p));
    };
    const auto known = [&](bool site, CellPos cell) {
        return std::any_of(fastTravel_.points.begin(), fastTravel_.points.end(), [&](const TravelPoint& p) {
            return p.tile == tile && (site ? p.kind == TravelPointKind::Site && p.cell == cell : p.kind != TravelPointKind::Site);
        });
    };
    // A ship's inside goes where the ship goes: no point of its own.
    if (!home && t.from->shipDeck() == nullptr && !known(false, at)) {
        add(world_->tile(tile).settlement != kNoSettlement ? TravelPointKind::Town : TravelPointKind::Place, at, placeName(tile));
    }
    if (t.from->shipDeck() != nullptr) {
        return;
    }
    for (const Site& site : t.from->sites_->sites()) {
        const bool inside = site.entered && at.x >= site.rect.minX && at.y >= site.rect.minY && at.x < site.rect.minX + site.rect.sizeX &&
                            at.y < site.rect.minY + site.rect.sizeY;
        if (inside && !known(true, site.entrance)) {
            const Def* kind = defs_->find("SiteKinds", site.kind);
            add(TravelPointKind::Site, site.entrance, kind != nullptr ? kind->label() : site.kind);
        }
    }
}

// Why the character is in a fight, or empty.
std::string Sim::travellerFight(const Traveller& t) const {
    const int64_t calm = std::llround(fastTravelRules_.calmSeconds * static_cast<float>(kStepsPerRealSecondAt1x));
    const Sim& on = *t.from;
    const entt::registry& reg = on.things_->registry();
    const Position& at = reg.get<Position>(t.pawn);
    for (const auto [e, health, there] : reg.view<const Health, const Position>().each()) {
        (void)health;
        if (e == t.pawn || !on.things_->spawned(e) || !on.aircraft_->hostile(static_cast<uint32_t>(kPlayerFaction), e)) {
            continue;
        }
        const Fighter* fighter = reg.try_get<Fighter>(e);
        if (fighter != nullptr && fighter->target == t.pawn) {
            return "someone is attacking you";
        }
        if (fighter != nullptr && fighter->alert != Alert::Alerted) {
            continue;  // it doesn't know of you
        }
        if (std::hypot(there.x - at.x, there.y - at.y) <= fastTravelRules_.enemyRadius) {
            return "enemies are close";
        }
    }
    if (fastTravel_.foughtAt >= 0 && time_.steps - fastTravel_.foughtAt < calm) {
        return "you were fighting a moment ago";
    }
    return std::string();
}

std::string Sim::fastTravelProblem(uint32_t point) const {
    if (settings_.world.visit) {
        return "only the colony's game knows the places you have been";
    }
    const TravelPoint* to = point == kBasePoint ? nullptr : travelPoint(point);
    if (point != kBasePoint && to == nullptr) {
        return "you haven't been there";
    }
    // Looking changes nothing; the travel itself uses the same finder.
    const Traveller t = const_cast<Sim*>(this)->findTraveller();
    if (t.pawn == kNoEntity) {
        return "your character isn't standing on any map (dead, or on the road)";
    }
    const Sim& on = *t.from;
    const entt::registry& reg = on.things_->registry();
    if (on.health_->incapacitated(t.pawn)) {
        return "your character can't stand up";
    }
    if (on.fire_->pawnBurning(t.pawn)) {
        return "you are on fire";
    }
    if (on.mentalBreaks_->active(t.pawn)) {
        return "your character is in a mental break";
    }
    if (travel_->skipping()) {
        return "time is being skipped";
    }
    if (on.pawnCarrier_->carrying(t.pawn) != kNoEntity || reg.all_of<HandCarried>(t.pawn)) {
        return "put down who you carry first";
    }
    if (std::string fight = travellerFight(t); !fight.empty()) {
        return fight;
    }
    const int toTile = to == nullptr || to->tile < 0 ? (world_ != nullptr ? world_->startTile() : -1) : to->tile;
    if (toTile == t.tile) {
        const CellPos spot = arrivalWant(t, to);
        const Position& at = reg.get<Position>(t.pawn);
        if (std::hypot(static_cast<float>(spot.x) + 0.5f - at.x, static_cast<float>(spot.y) + 0.5f - at.y) < fastTravelRules_.minDistance) {
            return "you are there already";
        }
    }
    return std::string();
}

// The spot a point stands for on its map, before looking for the nearest free one. `to` none: the colony.
CellPos Sim::arrivalWant(const Traveller& t, const TravelPoint* to) const {
    if (to == nullptr) {
        // The character's own bed; the colony knows it by the place it keeps for it while it is away.
        Entity self = t.from == this ? t.pawn : kNoEntity;
        for (const auto [e, away] : things_->registry().view<const AwayPawn>().each()) {
            if (t.from != this && away.tile == t.tile && away.there == t.pawn) {
                self = e;
            }
        }
        const Entity bed = self != kNoEntity ? jobs_->bedOf(self) : kNoEntity;
        if (bed != kNoEntity && things_->spawned(bed)) {
            return cellOf(things_->registry().get<Position>(bed));
        }
        // Else the middle of the Home area.
        const std::vector<uint8_t> cells = homeRangeCells();
        const int w = map_.width();
        int64_t sumX = 0;
        int64_t sumY = 0;
        int64_t count = 0;
        for (size_t i = 0; i < cells.size(); ++i) {
            if (cells[i] != 0) {
                sumX += static_cast<int64_t>(i) % w;
                sumY += static_cast<int64_t>(i) / w;
                ++count;
            }
        }
        return count > 0 ? CellPos{static_cast<int>(sumX / count), static_cast<int>(sumY / count), 0}
                         : CellPos{map_.width() / 2, map_.height() / 2, 0};
    }
    // A town that lets you in: its square. An enemy's or a razed one: where you first came in.
    const Sim* map = to->tile < 0 ? this : otherMap(to->tile);
    if (to->kind == TravelPointKind::Town && map != nullptr) {
        for (const Visit& visit : map->trade_->state().visits) {
            if (visit.kind == VisitKind::Settlement && visit.range > 0 && visit.phase == VisitPhase::Staying && !trade_->hostile(visit.faction)) {
                return visit.spot;
            }
        }
    }
    return to->cell;
}

// The nearest cell a person can stand on with room to step away: in the same room if `want` is in one (beside a bed, not
// through its wall), else anywhere. False if there is none on the whole map.
bool Sim::freeSpotNear(CellPos want, CellPos& spot) {
    want.x = std::clamp(want.x, 0, map_.width() - 1);
    want.y = std::clamp(want.y, 0, map_.height() - 1);
    const auto clear = [&](CellPos c) {
        const float x = static_cast<float>(c.x) + 0.5f;
        const float y = static_cast<float>(c.y) + 0.5f;
        if (!map_.inBounds(c) || !map_.walkable(c) || map_.buildingAt(c) != kNoEntity || !pawnFitsAt(map_, x, y, kPawnRadius, c.level) ||
            waterContactAt(map_, x, y, c.level, kPersonHeightM).swimming()) {
            return false;
        }
        int open = 0;
        for (int dy = -1; dy <= 1; ++dy) {
            for (int dx = -1; dx <= 1; ++dx) {
                const CellPos n{c.x + dx, c.y + dy, c.level};
                open += (dx != 0 || dy != 0) && map_.inBounds(n) && map_.walkable(n) ? 1 : 0;
            }
        }
        return open >= 2;
    };
    // The nearest by straight distance, ties in row order, among the cells of a ring and the next that could beat it.
    const auto search = [&](int reach, RoomId room) {
        int best = -1;
        for (int ring = 0; ring <= reach && (best < 0 || ring * ring <= best); ++ring) {
            for (int y = want.y - ring; y <= want.y + ring; ++y) {
                const bool edgeRow = std::abs(y - want.y) == ring;
                for (int x = want.x - ring; x <= want.x + ring; x += edgeRow || ring == 0 ? 1 : 2 * ring) {
                    const CellPos c{x, y, want.level};
                    const int d = (x - want.x) * (x - want.x) + (y - want.y) * (y - want.y);
                    if ((best < 0 || d < best) && clear(c) && (room == kNoRoom || rooms_->roomAt(c) == room)) {
                        best = d;
                        spot = c;
                    }
                }
            }
        }
        return best >= 0;
    };
    const RoomId room = map_.inBounds(want) ? rooms_->roomAt(want) : kNoRoom;
    return (room != kNoRoom && search(30, room)) || search(std::max(map_.width(), map_.height()), kNoRoom);
}

void Sim::putAt(Entity pawn, CellPos cell) {
    entt::registry& reg = things_->registry();
    Position& pos = reg.get<Position>(pawn);
    pos.x = static_cast<float>(cell.x) + 0.5f;
    pos.y = static_cast<float>(cell.y) + 0.5f;
    pos.level = cell.level;
    reg.remove<Outing>(pawn);  // it was out past the map's edge, or on its way home from there
    if (Mover* mover = reg.try_get<Mover>(pawn)) {
        mover->path.clear();
        mover->next = 0;
        mover->gaveUp = false;
        mover->vx = 0.0f;
        mover->vy = 0.0f;
        mover->fromX = pos.x;
        mover->fromY = pos.y;
        mover->blockedSteps = 0;
        mover->heldSteps = 0;
        mover->ghostSteps = 0;
        mover->stuckSteps = 0;
        mover->phaseSteps = 0;
    }
}

// From one map onto another: its hands empty, the game told of it, the map it came from let go in a while if only a journey made it.
Entity Sim::enterMap(const Traveller& t, Sim& map, int toTile, CellPos spot, std::string& error) {
    CellPos landed;
    const Entity arrived = walkAcross(t.tile, t.pawn, toTile, spot, landed, error);
    if (arrived == kNoEntity) {
        t.from->applyCommand(ControlPawnCommand{t.pawn}, 0);
        return arrived;
    }
    if (&map == this) {
        dev_.homeX = -1;  // developer travel's way back is used up
        dev_.homeY = -1;
        if (!godMode_.on) {
            godModeTakeWeapons();
        }
    }
    for (DevMap& m : dev_.maps) {
        m.leftAt = m.tile == t.tile ? time_.steps : m.leftAt;
    }
    std::erase_if(dev_.maps, [&](const DevMap& m) { return m.tile == toTile; });
    Event e;
    e.type = EventType::OtherMapEntered;
    e.count = 0;  // no caravan
    e.amount = static_cast<float>(&map == this ? -1 : toTile);
    e.cell = spot;
    e.message = &map == this ? std::string() : placeName(toTile);
    events_.push_back(std::move(e));
    return arrived;
}

bool Sim::travelToPoint(uint32_t point, std::string& error) {
    error = fastTravelProblem(point);
    if (!error.empty()) {
        return false;
    }
    const Traveller t = findTraveller();
    if (!freeTraveller(t, error)) {
        return false;
    }
    const int homeTile = world_ != nullptr ? world_->startTile() : -1;
    const TravelPoint* known = point == kBasePoint ? nullptr : travelPoint(point);
    const TravelPoint copy = known != nullptr ? *known : TravelPoint{};
    const TravelPoint* const to = known != nullptr ? &copy : nullptr;
    const int toTile = to == nullptr || to->tile < 0 ? homeTile : to->tile;
    Sim* map = this;
    if (toTile != homeTile) {
        // Its map is still there, or (one only developer travel made) is made again; from now on it is kept.
        const OtherMap* made = makeOtherMap(toTile, error);
        if (made == nullptr) {
            return false;
        }
        map = made->sim.get();
    }
    CellPos spot;
    if (!map->freeSpotNear(arrivalWant(t, to), spot)) {
        error = "there is nowhere to stand there";
        return false;
    }
    Entity arrived = t.pawn;
    t.from->applyCommand(ControlPawnCommand{kNoEntity}, 0);
    if (map == t.from) {
        t.from->jobs_->interrupt(t.pawn, "travelled away");
        t.from->jobs_->putDown(t.pawn);
    } else {
        arrived = enterMap(t, *map, toTile, spot, error);
        if (arrived == kNoEntity) {
            return false;
        }
    }
    map->putAt(arrived, spot);
    map->applyCommand(ControlPawnCommand{arrived}, 0);  // the player walks on, in third person
    return true;
}

void Sim::hashFastTravel(StateHasher& h) const {
    if (fastTravel_.points.empty()) {
        return;  // so hashes recorded before it still match
    }
    h.add(static_cast<uint64_t>(fastTravel_.nextId));
    h.add(fastTravel_.foughtAt);
    for (const TravelPoint& p : fastTravel_.points) {
        h.add(static_cast<uint64_t>(p.id));
        h.add(static_cast<uint64_t>(p.kind));
        h.add(p.tile);
        h.add(p.cell.x);
        h.add(p.cell.y);
        h.add(p.foundAt);
    }
}

}  // namespace colony
