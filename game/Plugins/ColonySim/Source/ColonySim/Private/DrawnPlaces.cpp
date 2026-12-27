// Places that stand on a map of their own and are more than a ship (docs/design/great-temple.md): their gates, traps, records and
// guards in tiers, and the way in and out of them. The map itself is ShipDeck.cpp's.
#include "ColonySim/Caravans.h"
#include "ColonySim/Colonist.h"
#include "ColonySim/Commands.h"
#include "ColonySim/Defs.h"
#include "ColonySim/Fighters.h"
#include "ColonySim/Health.h"
#include "ColonySim/Map.h"
#include "ColonySim/PawnCarry.h"
#include "ColonySim/Prisoners.h"
#include "ColonySim/Random.h"
#include "ColonySim/ShipDeck.h"
#include "ColonySim/Sim.h"
#include "ColonySim/SiteGen.h"
#include "ColonySim/Sites.h"
#include "ColonySim/Things.h"
#include "ColonySim/World.h"

#include <algorithm>
#include <cmath>
#include <string>
#include <utility>
#include <vector>

namespace colony {

namespace {

constexpr float kPassagePartyM = 15.0f;  // who stands this near comes along
constexpr const char* kPassageIn = "temple";
constexpr const char* kPassageOut = "outside";

// What can be read in a place, by its PlaceKinds def's `logs`.
std::vector<SiteAsk::Clue> passageLogs(const DefDatabase& defs, const Def& kind) {
    std::vector<SiteAsk::Clue> out;
    for (std::size_t i = 0; i < kind.count("logs"); ++i) {
        if (const Def* log = defs.find("StoryLogs", kind.textAt("logs", i)); log != nullptr) {
            out.push_back(SiteAsk::Clue{log->defName(), log->label(), log->text("text"), false});
        }
    }
    return out;
}

// The cell before a thing's front, a step away from it.
CellPos passageBefore(const Map& map, CellPos low, int wide, int deep, Rot4 rot) {
    const CellRect r = footprintRect(low, wide, deep, rot);
    static constexpr int kX[4] = {0, 1, 0, -1};
    static constexpr int kY[4] = {1, 0, -1, 0};
    const int d = static_cast<int>(rot);
    const CellPos mid{r.minX + r.sizeX / 2, r.minY + r.sizeY / 2, 0};
    for (int step = 1; step < 6; ++step) {
        const CellPos c{mid.x + kX[d] * (r.sizeX / 2 + step), mid.y + kY[d] * (r.sizeY / 2 + step), 0};
        if (map.inBounds(c) && map.walkable(c) && map.buildingAt(c) == kNoEntity) {
            return c;
        }
    }
    return mid;
}

}  // namespace

void Sim::furnishTiers() {
    const ShipDeckRules rules = ShipDeckRules::read(*defs_, shipDeck_->rules.c_str());
    for (size_t tier = 0; tier < rules.kinds.size(); ++tier) {
        const Def* kind = SiteSystem::kindDef(*defs_, rules.kinds[tier]);
        SitePlan plan = shipDeckSite(*shipDeck_, map_, static_cast<int>(tier));
        if (kind == nullptr || plan.rooms.empty()) {
            continue;
        }
        SiteAsk ask;
        ask.kind = rules.kinds[tier];
        ask.guards = kind->text("guards");
        if (!plan.clues.empty()) {
            ask.clues = passageLogs(*defs_, *kind);
        }
        Site& site = sites_->settle(plan, ask, splitMix64(settings_.seed ^ 0x74656D706CULL ^ (static_cast<uint64_t>(tier) << 40)));
        site.behind = kind->text("behind");
        site.nearM = static_cast<float>(kind->number("nearM", 0.0));
        const auto here = [&](CellPos c) {
            return std::any_of(site.rooms.begin(), site.rooms.end(), [&](const SiteRoomInfo& r) {
                return c.x >= r.rect.minX && c.y >= r.rect.minY && c.x < r.rect.minX + r.rect.sizeX && c.y < r.rect.minY + r.rect.sizeY;
            });
        };
        for (const ShipDeckUse& u : shipDeck_->uses) {
            if (here(u.cell)) {
                SiteUse use;
                use.id = u.id;
                use.thing = u.def;
                use.cell = u.cell;
                use.rot = u.face;
                site.uses.push_back(std::move(use));  // the site stands it there itself
            }
        }
        if (tier == 0) {
            for (const ShipDeckGate& g : shipDeck_->gates) {
                SiteGate gate;
                gate.id = g.id;
                gate.thing = g.def;
                gate.cell = g.cell;
                gate.rot = g.face;
                gate.keys = g.keys;
                gate.guardian = g.guardian;
                site.gates.push_back(std::move(gate));
            }
        }
        for (const CellPos& c : shipDeck_->traps) {
            if (here(c)) {
                sites_->hideTrap(defs_->idOf("Things", rules.trap), c, site.guards);
            }
        }
        sites_->standFixtures(site);
    }
}

void Sim::nameDrawnPlaces(int tile, Sim& map) {
    for (SitePromise& p : sites_->stateForAsks().asked) {
        if (p.tile != tile || p.built) {
            continue;
        }
        for (Site& site : map.sites_->sitesForQuests()) {
            if (site.kind == p.ask.kind && site.key.empty()) {
                site.key = p.ask.key;
                p.built = true;
                break;
            }
        }
    }
}

void Sim::stepPassages() {
    if (world_ == nullptr || settings_.world.visit) {
        return;
    }
    const int home = world_->startTile();
    const auto take = [&](int tile, Sim& map) {
        const SiteSystem::Passage asked = map.sites_->takePassage();
        if (asked.pawn == kNoEntity) {
            return false;
        }
        std::string error;
        if (!walkPassage(tile, map, asked.pawn, asked.to, error)) {
            Event e;
            e.type = EventType::CommandFailed;
            e.message = error;
            events_.push_back(std::move(e));
        }
        return true;
    };
    if (take(home, *this)) {
        return;
    }
    for (size_t i = 0; i < otherMaps_.size(); ++i) {
        if (take(otherMaps_[i].tile, *otherMaps_[i].sim)) {  // making a map can move the list, not the maps
            return;
        }
    }
}

bool Sim::walkPassage(int fromTile, Sim& from, Entity pawn, const std::string& to, std::string& error) {
    const entt::registry& reg = from.things_->registry();
    if (!reg.valid(pawn) || !reg.all_of<Colonist, Position, Health>(pawn) || from.health_->incapacitated(pawn)) {
        error = "only somebody on their feet can go through";
        return false;
    }
    const int homeTile = world_->startTile();
    const int inside = templeDeckTile(*world_, *defs_);
    int toTile = -1;
    CellPos spot{-1, -1, 0};
    if (to == kPassageIn) {
        OtherMap* const place = inside >= 0 ? makeOtherMap(inside, error) : nullptr;
        if (place == nullptr || place->sim->shipDeck_ == nullptr) {
            error = error.empty() ? "the door leads nowhere in this game" : error;
            return false;
        }
        toTile = inside;
        spot = place->sim->shipDeck_->arrival;
    } else if (to == kPassageOut) {
        // To the door one came in by: where its thing stands on another map; without one, home.
        toTile = homeTile;
        const auto look = [&](int tile, const Sim& map) {
            for (const Site& s : map.sites_->sites()) {
                for (const SiteUse& u : s.uses) {
                    const Def* what = defs_->find("Things", u.thing);
                    if (what != nullptr && what->text("use.passage") == kPassageIn) {
                        toTile = tile;
                        spot = passageBefore(map.map_, u.cell, std::max(1, static_cast<int>(what->numberAt("size", 0, 1.0))), std::max(1, static_cast<int>(what->numberAt("size", 1, 1.0))), u.rot);
                        return true;
                    }
                }
            }
            return false;
        };
        if (!look(homeTile, *this)) {
            for (const OtherMap& m : otherMaps_) {
                if (look(m.tile, *m.sim)) {
                    break;
                }
            }
        }
        if (spot.x < 0) {
            spot = CellPos{map_.width() / 2, map_.height() / 2, 0};
        }
    } else {
        error = "that leads nowhere";
        return false;
    }
    if (toTile == fromTile) {
        error = "you are there already";
        return false;
    }
    // The one who opened it first, then everybody of the colony close by who can walk and has their hands free.
    std::vector<Entity> party;
    const Position at = reg.get<Position>(pawn);
    for (const auto [e, who, pos] : reg.view<const Colonist, const Position>().each()) {
        (void)who;
        if (e != pawn && from.fighters_->factionOf(e) == kPlayerFaction && !reg.all_of<Prisoner>(e) && !from.health_->incapacitated(e) && pos.level == at.level &&
            std::hypot(pos.x - at.x, pos.y - at.y) <= kPassagePartyM && from.pawnCarrier_->carrying(e) == kNoEntity && !reg.all_of<HandCarried>(e)) {
            party.push_back(e);
        }
    }
    if (from.pawnCarrier_->carrying(pawn) != kNoEntity || reg.all_of<HandCarried>(pawn)) {
        error = "put down who you carry first";
        return false;
    }
    std::sort(party.begin(), party.end());
    party.insert(party.begin(), pawn);
    const bool steered = reg.all_of<PlayerControl>(pawn);
    CellPos landed;
    const std::vector<Entity> arrived = bringAcross(fromTile, party, toTile, spot, landed, error);
    if (arrived.empty()) {
        return false;
    }
    Sim& there = toTile == homeTile ? *this : *otherMap(toTile);
    if (steered) {
        there.applyCommand(ControlPawnCommand{arrived.front()}, 0);
    }
    Event e;
    e.type = EventType::OtherMapEntered;
    e.count = 0;  // no caravan
    e.amount = static_cast<float>(toTile == homeTile ? -1 : toTile);
    e.cell = landed;
    e.message = toTile == homeTile ? std::string() : placeName(toTile);
    events_.push_back(std::move(e));
    return true;
}

}  // namespace colony
