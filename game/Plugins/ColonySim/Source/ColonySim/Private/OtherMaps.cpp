// Other maps (W5, docs/design/other-maps.md): a caravan on another world tile walks onto that tile's
// map, a sim of its own made the first time and kept, stepped in time with the colony's. Colonists
// move between the sims with all their parts (moveOffMapThings, Save.cpp); the colony keeps an
// `AwayPawn` entity for each one away.
#include "ColonySim/OtherMaps.h"

#include "ColonySim/Animals.h"
#include "ColonySim/Convoys.h"
#include "ColonySim/RoadTraffic.h"
#include "ColonySim/Caller.h"
#include "ColonySim/Caravans.h"
#include "ColonySim/CityGround.h"
#include "ColonySim/Construction.h"
#include "ColonySim/Defs.h"
#include "ColonySim/Economy.h"
#include "ColonySim/Hash.h"
#include "ColonySim/Health.h"
#include "ColonySim/Jobs.h"
#include "ColonySim/JoinedWorld.h"
#include "ColonySim/Lights.h"
#include "ColonySim/Quests.h"
#include "ColonySim/Highway.h"
#include "ColonySim/Railway.h"
#include "ColonySim/Random.h"
#include "ColonySim/Research.h"
#include "ColonySim/Rooms.h"
#include "ColonySim/Save.h"
#include "ColonySim/ShipDeck.h"
#include "ColonySim/Sim.h"
#include "ColonySim/Volcano.h"
#include "ColonySim/SiteGen.h"
#include "ColonySim/Sites.h"
#include "ColonySim/Snapshot.h"
#include "ColonySim/Talents.h"
#include "ColonySim/Things.h"
#include "ColonySim/Trade.h"
#include "ColonySim/Wildlife.h"
#include "ColonySim/World.h"
#include "ColonySim/Zones.h"

#include <algorithm>
#include <cstddef>
#include <memory>
#include <string>
#include <utility>
#include <vector>

namespace colony {

namespace {

// The colony's placeholders, in id order (a view's order depends on history; saves and hashes must not).
std::vector<Entity> otherMapsAway(const entt::registry& reg) {
    std::vector<Entity> away(reg.view<const AwayPawn>().begin(), reg.view<const AwayPawn>().end());
    std::sort(away.begin(), away.end());
    return away;
}

}  // namespace

OtherMapRules OtherMapRules::read(const DefDatabase& defs) {
    OtherMapRules r;
    const Def* rules = defs.find("Rules", "OtherMapRules");
    if (rules == nullptr) {
        return r;
    }
    r.mapSize = std::clamp(static_cast<int>(rules->integer("mapSize", r.mapSize)), 32, 1024);
    r.settlementMapSize = std::clamp(static_cast<int>(rules->integer("settlementMapSize", r.settlementMapSize)), 32, 1024);
    return r;
}

const Sim* Sim::otherMap(int tile) const {
    for (const OtherMap& m : otherMaps_) {
        if (m.tile == tile) {
            return m.sim.get();
        }
    }
    return nullptr;
}

Sim* Sim::otherMap(int tile) {
    return const_cast<Sim*>(std::as_const(*this).otherMap(tile));
}

std::string Sim::placeName(int tile) const {
    if (world_ == nullptr || tile < 0 || tile >= world_->tileCount()) {
        return std::string();
    }
    const WorldTile& t = world_->tile(tile);
    if (const CityDistrictSpot spot = cityDistrictAt(*world_, *defs_, tile); spot.any()) {
        return spot.name;
    }
    if (t.settlement != kNoSettlement) {
        return world_->settlements()[static_cast<size_t>(t.settlement)].name;
    }
    if (const char* const deck = shipDeckAt(*world_, *defs_, tile)) {
        return ShipDeckRules::read(*defs_, deck).name;
    }
    const std::string& biome = world_->biomeName(t);
    const Def* def = defs_->find("Biomes", biome);
    return def != nullptr ? def->label() : biome;
}

// The tile's own map: its site's seed, biome and climate, at the colony's time of year and day. A tile of the joined world
// (JoinedWorld.cpp) is cut out of the colony's land.
SimSettings Sim::otherMapSettings(int tile) const {
    const OtherMapRules rules = OtherMapRules::read(*defs_);
    SimSettings s;
    s.seed = splitMix64(settings_.seed ^ 0x6F746865726D6170ULL ^ (static_cast<uint64_t>(tile) << 24));
    s.mapSize = world_->tile(tile).settlement != kNoSettlement ? rules.settlementMapSize : rules.mapSize;
    if (std::any_of(world_->railStops().begin(), world_->railStops().end(), [tile](const WorldRailStop& stop) { return stop.tile == tile; })) {
        s.mapSize = std::max(s.mapSize, RailRules::read(*defs_).mapSize);  // room for the town and its station
    }
    if (world_->tile(tile).road == RoadKind::Highway && world_->tile(tile).settlement != kNoSettlement) {
        s.mapSize = std::max(s.mapSize, HighwayRules::read(*defs_).mapSize);  // and for the highway past it
    }
    s.volcano = tile == world_->reservedTile("volcano");
    if (s.volcano) {
        s.mapSize = std::max(s.mapSize, static_cast<int>(2.0f * VolcanoShape{}.reach()));
    }
    s.pathBudget = settings_.pathBudget;
    s.checkpointEvery = 0;  // the colony's checkpoints take in its hash
    s.wildAnimals = settings_.wildAnimals;
    s.world = settings_.world;
    s.world.startTile = tile;
    s.world.visit = true;
    s.world.joined = false;
    s.startSecond = time_.seconds;
    s.dayMinutes = time_.dayMinutes;
    const char* const aboard = shipDeckAt(*world_, *defs_, tile);
    if (aboard != nullptr) {  // a ship's inside (ShipDeck.h)
        s.mapSize = shipDeckMapSize(*defs_, aboard);
        s.flatMap = true;
        s.wildAnimals = 0;
    } else if (cityDistrictAt(*world_, *defs_, tile).any()) {  // Thalassa: a district to walk in, on flat paving (CityGround.h)
        s.mapSize = CityRules::read(*defs_).mapSize;
        s.flatMap = true;
        s.wildAnimals = 0;
        if (int size = 0; tilePlace(tile, s.landX, s.landY, size)) {  // on its flat in the land (OuterLandSettings::flat)
            s.world.joined = true;
            s.land = outerLand_.get();
            s.landZ = tileRise(tile);
            s.startSecond = 0;
        }
    } else if (tilePlace(tile, s.landX, s.landY, s.mapSize)) {
        s.world.joined = true;
        s.land = outerLand_.get();
        s.startSecond = 0;  // made ahead, at no particular time: set right when it is let in
    }
    return s;
}

// What another map thinks with the colony: its factions' goodwill, its allies, the story.
void Sim::linkOtherMap(Sim& map, int tile) {
    map.trade_->setGoodwillOwner(trade_.get());
    map.trade_->setEconomy(economy_.get(), tile);
    map.convoys_->setEconomy(economy_.get(), map.world_.get(), tile, false);
    map.traffic_->setEconomy(economy_.get(), map.world_.get(), tile, false);
    map.traffic_->setOwner(traffic_.get());
    map.caller_->setOwner(caller_.get());
    map.allies_->setOwner(allies_.get());
    map.volcano_->setOwner(volcano_.get());
    if (map.settings_.volcano) {
        map.volcano_->takeFar(*volcano_);
    }
    map.wildlife_->setOwner(wildlife_.get());  // the country's animals
    map.shareStarshipDeck(*this);
    map.shareThreat(*this);
    map.shareStory(*this);
}

void Sim::adoptOtherMap(int tile, int64_t madeAt, std::unique_ptr<Sim> sim, bool fresh) {
    linkOtherMap(*sim, tile);
    sim->razedTiles_ = razedTiles_;  // a settlement the colony took stays razed (assault.md)
    sim->setDevOptions(dev_.safe, dev_.peace);  // before its people come, so a peaceful visit finds no defenders
    for (const StoryVillage& v : quests_->state().villages) {
        sim->settleVillage(v);  // its world is made anew from the seed, without them
    }
    if (fresh) {
        sim->animals_->thinToWildlife();  // fewer herds where the colony has hunted
        std::string unbuilt;
        sim->buildSettlement(unbuilt);
        if (shipDeckAt(*world_, *defs_, tile) != nullptr) {
            sim->furnishShipDeck();
            nameDrawnPlaces(tile, *sim);
        } else {
            buildAskedSites(tile, *sim);
        }
    }
    const int size = sim->map_.width();
    otherMaps_.push_back(OtherMap{tile, madeAt, std::move(sim)});
    if (fresh) {
        Event made;
        made.type = EventType::OtherMapMade;
        made.count = size;
        made.amount = static_cast<float>(tile);
        made.message = placeName(tile);
        events_.push_back(std::move(made));
    }
}

OtherMap* Sim::makeOtherMap(int tile, std::string& error) {
    const auto find = [&]() -> OtherMap* {
        const auto at = std::find_if(otherMaps_.begin(), otherMaps_.end(), [&](const OtherMap& m) { return m.tile == tile; });
        return at != otherMaps_.end() ? &*at : nullptr;
    };
    if (OtherMap* there = find()) {
        there->sim->wakeTowns();  // somebody is about to come: it is acted out again
        return there;
    }
    const SimSettings s = otherMapSettings(tile);
    if (s.mapSize == 0) {
        error = "the ship's deck plan can't be read";
        return nullptr;
    }
    if (s.land != nullptr) {
        if (letInMap(tile) == nullptr) {
            error = "the map of that tile can't be made";
        }
        return find();
    }
    auto sim = std::make_unique<Sim>(s, defs_);
    if (!sim->setupErrors().empty() || sim->site() == nullptr) {
        error = "the map of that tile can't be made" + (sim->setupErrors().empty() ? std::string() : ": " + sim->setupErrors().front());
        return nullptr;
    }
    adoptOtherMap(tile, time_.seconds, std::move(sim), true);
    return find();
}

// The starship is the colony's wherever it stands, and its inside thinks with the colony: one tree of research, worked on at
// either end of the ramp.
void Sim::shareStarshipDeck(Sim& home) {
    starshipHome_ = &home;
    if (shipDeck_ != nullptr && shipDeck_->rules == kStarshipDeck) {
        research_->setOwner(home.research_.get());
    }
}

// Once, when the ship's map is made: its doors, and the people and stores aboard. All saved with the map from then on.
void Sim::furnishShipDeck() {
    if (shipDeck_ == nullptr) {
        return;
    }
    const ShipDeckRules rules = ShipDeckRules::read(*defs_, shipDeck_->rules.c_str());
    entt::registry& reg = things_->registry();
    if (const DefId leaf = defs_->idOf("Things", rules.door); leaf.valid()) {
        for (const ShipDeckDoor& d : shipDeck_->doors) {
            const Entity door = things_->spawn(leaf, d.cell, 1, d.alongX ? Rot4::North : Rot4::East);
            if (door == kNoEntity) {
                continue;
            }
            if (const int hp = construction_->maxHitPoints(leaf, DefId{}); hp > 0) {
                reg.emplace_or_replace<HitPoints>(door, HitPoints{hp, hp});
            }
            reg.emplace_or_replace<Unowned>(door);
        }
    }
    std::vector<CellPos> larder;
    for (const ShipDeckThing& f : shipDeck_->furniture) {  // the colony's from the start
        const DefId def = defs_->idOf("Things", f.def);
        const Entity thing = def.valid() ? things_->spawn(def, f.cell, 1, f.face) : kNoEntity;
        if (thing == kNoEntity) {
            continue;
        }
        if (const int hp = construction_->maxHitPoints(def, DefId{}); hp > 0) {
            reg.emplace_or_replace<HitPoints>(thing, HitPoints{hp, hp});
        }
        if (defs_->get(def).flag("building.hopper")) {
            larder.push_back(f.cell);
        }
    }
    if (!larder.empty()) {  // raw food goes to the paste machine's larder by itself
        std::sort(larder.begin(), larder.end(), [](CellPos a, CellPos b) { return a.y != b.y ? a.y < b.y : a.x < b.x; });  // a zone's own order
        const ZoneId zone = zones_->createStockpile(larder, StoragePriority::Important);
        for (const DefId id : defs_->idsOfKind("Things")) {
            const Def& def = defs_->get(id);
            if (zone != kNoZone && def.text("category") == "Item" && !jobs_->pasteTakes(id)) {
                zones_->setAllowed(zone, id, false);
            }
        }
    }
    furnishTiers();
    if (const Def* kind = SiteSystem::kindDef(*defs_, rules.kind); kind != nullptr) {
        SiteAsk ask;
        ask.kind = rules.kind;
        ask.guards = kind->text("guards");
        ask.points = rules.points;
        sites_->settle(shipDeckSite(*shipDeck_, map_), ask, splitMix64(settings_.seed ^ 0x6465636BULL));
    }
    rooms_->update();
    lights_->update();
}

bool Sim::visitMap(int caravanId, std::string& error) {
    if (world_ == nullptr || settings_.world.visit) {
        error = "there is no world map to visit";
        return false;
    }
    const Caravan* found = caravans_->find(caravanId);
    if (found == nullptr) {
        error = "no such caravan";
        return false;
    }
    if (found->state == CaravanState::Forming) {
        error = "the caravan hasn't left the map yet";
        return false;
    }
    if (found->state == CaravanState::Travelling) {
        error = "the caravan is on its way: stop it first";
        return false;
    }
    const int tile = found->tile;
    if (tile == world_->startTile()) {
        error = "the caravan is at the colony: use Enter";
        return false;
    }
    if (!world_->canVisit(tile)) {
        error = "there is no ground to walk on there";
        return false;
    }
    if (found->members.empty()) {
        error = "the caravan has nobody in it";
        return false;
    }
    OtherMap* map = makeOtherMap(tile, error);
    if (map == nullptr) {
        return false;
    }
    Caravan taken;
    caravans_->release(caravanId, taken);
    std::vector<Entity> roots;
    for (const CaravanWalker& w : taken.members) {
        roots.push_back(w.pawn);
    }
    const size_t pawns = roots.size();
    roots.insert(roots.end(), taken.items.begin(), taken.items.end());
    std::vector<Entity> made;
    if (!moveOffMapThings(*this, roots, *map->sim, std::vector<Entity>(roots.size(), kNoEntity), true, made, error)) {
        caravans_->adopt(std::move(taken), true);
        return false;
    }
    entt::registry& reg = things_->registry();
    for (size_t i = 0; i < pawns; ++i) {
        AwayPawn& away = reg.get<AwayPawn>(roots[i]);
        away.tile = tile;
        away.there = made[i];
    }
    // Over there it is that map's caravan, waiting on its tile, and it walks on from the side it came from.
    Caravan there = taken;
    for (size_t i = 0; i < pawns; ++i) {
        there.members[i].pawn = made[i];
    }
    there.items.assign(made.begin() + static_cast<std::ptrdiff_t>(pawns), made.end());
    there.state = CaravanState::Waiting;
    there.destination = -1;
    there.path.clear();
    there.progress = 0.0;
    there.cost = 0.0;
    const int arriving = map->sim->caravans_->adopt(std::move(there));
    std::string entering;
    map->sim->caravans_->enter(arriving, entering);
    Event entered;
    entered.type = EventType::OtherMapEntered;
    entered.count = caravanId;
    entered.amount = static_cast<float>(tile);
    entered.message = placeName(tile);
    events_.push_back(std::move(entered));
    return true;
}

bool Sim::formOnMap(int tile, const std::vector<Entity>& pawns, const std::vector<Entity>& items, int destination, int& formed,
                    std::string& error) {
    Sim* map = otherMap(tile);
    if (map == nullptr) {
        error = "no caravan has been to that tile";
        return false;
    }
    return map->caravans_->form(pawns, items, destination, formed, error);
}

void Sim::stepOtherMaps() {
    dropDevMaps();
    for (OtherMap& m : otherMaps_) {
        // (In one connected world such a town can be seen from the next tile, so it is acted out as long as it is let in.)
        if (!m.sim->settings().world.joined && m.sim->stepAsleep(time_.tick)) {
            continue;  // a town nobody of the colony is at goes on as numbers alone (SimTownLife.cpp)
        }
        m.sim->stepOnce(false, time_.tick ? 1 : 0);  // the colony's calendar: both maps keep the same time
        noteAssaults(m);  // how an attack on a settlement there goes; a taken one is razed (assault.md)
        std::vector<int> departed;
        for (const Event& e : m.sim->events()) {
            if (e.type == EventType::CaravanDeparted) {
                departed.push_back(e.count);
            }
            if (e.type == EventType::PersonTraded && e.message == "sold") {
                // The colony at home hears of it, and keeps no place for one of its own who was sold.
                entt::registry& home = things_->registry();
                for (const Entity kept : otherMapsAway(home)) {
                    const AwayPawn& away = home.get<AwayPawn>(kept);
                    if (away.tile == m.tile && away.there == e.thing) {
                        home.destroy(kept);
                    }
                }
                Event heard;
                heard.type = EventType::PersonTraded;
                heard.message = e.message;
                heard.amount = e.amount;
                events_.push_back(std::move(heard));
            }
        }
        relaySiteEvents(*m.sim);
        for (const int id : departed) {
            takeCaravanFrom(m, id);
        }
    }
    stepCityLines();
    if (otherMaps_.empty() || !time_.tick || time_.seconds % kSecondsPerHour != 0) {
        return;
    }
    // A colonist who died away (or is gone from there) no longer has a place kept here.
    entt::registry& reg = things_->registry();
    for (const Entity e : otherMapsAway(reg)) {
        const AwayPawn& away = reg.get<AwayPawn>(e);
        const Sim* map = otherMap(away.tile);
        const bool gone = map == nullptr || !map->things().exists(away.there) ||
                          !map->things().registry().all_of<Thing>(away.there) ||
                          (map->things().registry().all_of<Health>(away.there) && map->things().registry().get<Health>(away.there).dead);
        if (gone) {
            reg.destroy(e);
        }
    }
}

void Sim::takeCaravanFrom(OtherMap& map, int caravanId) {
    Caravan taken;
    if (!map.sim->caravans_->release(caravanId, taken)) {
        return;
    }
    std::vector<Entity> roots;
    for (const CaravanWalker& w : taken.members) {
        roots.push_back(w.pawn);
    }
    const size_t pawns = roots.size();
    roots.insert(roots.end(), taken.items.begin(), taken.items.end());
    // Colonists from here fill the places kept for them.
    entt::registry& reg = things_->registry();
    std::vector<Entity> into(roots.size(), kNoEntity);
    for (const Entity e : otherMapsAway(reg)) {
        const AwayPawn& away = reg.get<AwayPawn>(e);
        for (size_t i = 0; i < pawns; ++i) {
            if (away.tile == map.tile && away.there == roots[i]) {
                into[i] = e;
            }
        }
    }
    std::vector<Entity> made;
    std::string error;
    if (!moveOffMapThings(*map.sim, roots, *this, into, false, made, error)) {
        map.sim->caravans_->adopt(std::move(taken), true);
        return;
    }
    Caravan here = taken;
    for (size_t i = 0; i < pawns; ++i) {
        here.members[i].pawn = made[i];
    }
    here.items.assign(made.begin() + static_cast<std::ptrdiff_t>(pawns), made.end());
    const int id = caravans_->adopt(std::move(here));
    Event left;
    left.type = EventType::OtherMapLeft;
    left.count = id;
    left.amount = static_cast<float>(map.tile);
    left.message = placeName(map.tile);
    events_.push_back(std::move(left));
}

void Sim::hashOtherMaps(StateHasher& h) const {
    h.add(static_cast<uint64_t>(otherMaps_.size()));
    for (const OtherMap& m : otherMaps_) {
        h.add(m.tile);
        h.add(m.madeAt);
        h.add(m.sim->stateHash());
    }
    if (settings_.world.joined) {
        for (const SleepingMap& m : sleepingMaps()) {
            h.add(m.tile);
            h.add(m.madeAt);
            h.add(m.seconds);
            h.add(m.hash);
        }
    }
    const entt::registry& reg = things_->registry();
    for (const Entity e : otherMapsAway(reg)) {
        const AwayPawn& away = reg.get<AwayPawn>(e);
        h.add(static_cast<uint64_t>(entt::to_integral(e)));
        h.add(away.tile);
        h.add(static_cast<uint64_t>(entt::to_integral(away.there)));
        h.add(static_cast<uint64_t>(away.social.memories.size()));
        h.add(static_cast<uint64_t>(away.social.bonds.size()));
    }
}

void Sim::writeOtherMaps(std::vector<OtherMapView>& out) const {
    out.clear();
    const entt::registry& reg = things_->registry();
    for (const OtherMap& m : otherMaps_) {
        OtherMapView v;
        v.tile = m.tile;
        v.name = placeName(m.tile);
        v.size = m.sim->map().width();
        for (const auto [e, away] : reg.view<const AwayPawn>().each()) {
            (void)e;
            v.colonists += away.tile == m.tile ? 1 : 0;
        }
        v.caravans = static_cast<int>(m.sim->caravans().caravans().size());
        for (const Visit& visit : m.sim->trade().state().visits) {
            if (visit.kind == VisitKind::Settlement && visit.range > 0) {
                v.faction = visit.faction;
                v.visit = visit.id;
                v.residents = static_cast<int>(visit.members.size());
                v.hostile = visit.phase == VisitPhase::Defending;
            }
        }
        const AssaultState& a = m.sim->assault();
        v.assault = static_cast<uint8_t>(a.phase);
        v.assaultLine = a.line;
        v.defenders = static_cast<int>(a.posts.size());
        for (const AssaultArrival& c : a.coming) {
            (c.ally ? v.alliesComing : v.reinforcementsComing) += 1;
        }
        v.razed = settlementRazed(m.tile);
        out.push_back(std::move(v));
    }
}

}  // namespace colony
