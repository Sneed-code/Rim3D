// A skyhull's flight (docs/design/skyhull.md): people are called aboard, the engine winds up, the whole hull is taken off
// its map as one load (HullCargo.h), is off every map while it crosses the world, waits over the place for a landing
// spot, comes down and is put on that map. The colony's sim runs every flight, whichever maps it goes between.
#include "ColonySim/Sim.h"

#include "ColonySim/Animals.h"
#include "ColonySim/Apparel.h"
#include "ColonySim/Clock.h"
#include "ColonySim/Colonist.h"
#include "ColonySim/Construction.h"
#include "ColonySim/Designations.h"
#include "ColonySim/Events.h"
#include "ColonySim/Facilities.h"
#include "ColonySim/Farming.h"
#include "ColonySim/Fighters.h"
#include "ColonySim/Filth.h"
#include "ColonySim/Fuel.h"
#include "ColonySim/Hash.h"
#include "ColonySim/Health.h"
#include "ColonySim/HullCargo.h"
#include "ColonySim/Jobs.h"
#include "ColonySim/Map.h"
#include "ColonySim/OtherMaps.h"
#include "ColonySim/Plants.h"
#include "ColonySim/Prisoners.h"
#include "ColonySim/Random.h"
#include "ColonySim/Skyhull.h"
#include "ColonySim/Snapshot.h"
#include "ColonySim/Things.h"
#include "ColonySim/Trade.h"
#include "ColonySim/TransportPods.h"
#include "ColonySim/World.h"
#include "ColonySim/Zones.h"

#include <algorithm>
#include <cmath>
#include <map>
#include <memory>
#include <string>
#include <thread>
#include <utility>
#include <vector>

namespace colony {

namespace {

// The pilot is at the controls this near a console's middle (ours).
constexpr float kSkyhullPilotReachM = 3.0f;
// People called aboard are looked after this often, in steps.
constexpr int kSkyhullCallEvery = 30;
// How far a pawn or item in the way is moved at most, cells.
constexpr int kSkyhullPushCells = 90;
// A hull with nowhere to come down looks again this often, in steps.
constexpr int kSkyhullLookAgain = 150;

CellPos skyhullGroundOf(const Position& p) {
    return CellPos{static_cast<int>(std::floor(p.x)), static_cast<int>(std::floor(p.y)), 0};
}

// A deck's width and height, from its corner.
CellPos skyhullSize(const std::vector<CellPos>& cells) {
    CellPos size{0, 0, 0};
    for (const CellPos& c : cells) {
        size.x = std::max(size.x, c.x + 1);
        size.y = std::max(size.y, c.y + 1);
    }
    return size;
}

// From where a flight's load was picked up to its landing spot, as it is turned now.
HullPlacement skyhullPlacement(const SkyhullFlight& f) {
    const CellPos now = skyhullSize(f.cells);
    const bool across = f.turns % 2 != 0;
    HullPlacement at;
    at.fromX = f.cornerX;
    at.fromY = f.cornerY;
    at.sizeX = across ? now.y : now.x;
    at.sizeY = across ? now.x : now.y;
    at.toX = f.landX;
    at.toY = f.landY;
    at.turns = f.turns;
    return at;
}

// Marks of a set of ground cells on one map.
struct SkyhullCells {
    const Map& map;
    std::vector<uint8_t> in;
    SkyhullCells(const Map& m, const std::vector<int>& cells)
        : map(m), in(static_cast<size_t>(m.width()) * static_cast<size_t>(m.height()), 0) {
        for (const int c : cells) {
            in[static_cast<size_t>(c)] = 1;
        }
    }
    bool has(CellPos c) const { return map.inBounds(CellPos{c.x, c.y, 0}) && in[static_cast<size_t>(map.index(CellPos{c.x, c.y, 0}))] != 0; }
};

// The nearest open ground outside `cells`, ring by ring.
bool skyhullBeside(const Map& map, const SkyhullCells& cells, CellPos from, bool itemFree, const Things& things, CellPos& out) {
    for (int r = 1; r <= kSkyhullPushCells; ++r) {
        for (int y = from.y - r; y <= from.y + r; ++y) {
            const bool edge = y == from.y - r || y == from.y + r;
            for (int x = from.x - r; x <= from.x + r; x += edge ? 1 : 2 * r) {
                const CellPos c{x, y, 0};
                if (map.walkable(c) && !cells.has(c) && map.buildingAt(c) == kNoEntity && (!itemFree || things.itemsAt(c).empty())) {
                    out = c;
                    return true;
                }
            }
        }
    }
    return false;
}

}  // namespace

// Making a map takes far longer than a frame, so it is made beside the game while the hull flies: from the settings alone,
// so it comes out the same whenever it is done. The game waits for it only if the hull is there first.
struct Sim::SkyhullMapMaker {
    std::unique_ptr<Sim> sim;
    std::thread thread;
    SkyhullMapMaker(const SimSettings& settings, std::shared_ptr<const DefDatabase> defs)
        : thread([this, settings, defs] { sim = std::make_unique<Sim>(settings, defs); }) {}
    ~SkyhullMapMaker() {
        if (thread.joinable()) {
            thread.join();
        }
    }
    std::unique_ptr<Sim> take() {
        thread.join();
        return std::move(sim);
    }
};

// ---- Helpers of the Sim ---------------------------------------------------------------------------------------------

Sim* Sim::skyhullMap(int map) { return map < 0 ? this : otherMap(map); }

SkyhullFlight* Sim::skyhullFlightOf(Entity engine, int map) {
    for (SkyhullFlight& f : skyhullFlights_) {
        if (f.engine == engine && f.fromMap == map && (f.stage == SkyhullStage::Boarding || f.stage == SkyhullStage::Spooling)) {
            return &f;
        }
    }
    return nullptr;
}

void Sim::skyhullSay(EventType type, const SkyhullFlight& f, std::string message, bool bad) {
    Event e;
    e.type = type;
    e.thing = f.engine;
    e.count = f.id;
    e.part = static_cast<int>(f.stage);
    e.amount = static_cast<float>(f.to);
    e.x = bad ? 1.0f : 0.0f;
    e.message = std::move(message);
    events_.push_back(std::move(e));
}

std::string Sim::skyhullPlace(int tile) const {
    if (tile == kSkyhullOffWorld) {
        return "beyond the world";
    }
    return world_ != nullptr && tile == world_->startTile() ? "home" : placeName(tile);
}

SkyhullLook Sim::skyhullLook(int flight) const {
    for (const SkyhullFlight& f : skyhullFlights_) {
        if (f.id == flight && !f.cargo.empty()) {
            return hullLook(f.cargo, *defs_, skyhullPlacement(f));
        }
    }
    return {};
}

int Sim::skyhullDistance(int map, int tile) const {
    return world_ == nullptr || tile < 0 ? 0 : pods_->distance(map < 0 ? world_->startTile() : map, tile);
}

bool Sim::skyhullCanGo(const SkyhullReport& hull, int map, int tile, std::string& error) const {
    if (world_ == nullptr || settings_.world.visit) {
        error = "there is no world map to fly over";
        return false;
    }
    if (tile == kSkyhullOffWorld) {
        if (!skyhullWayOut_) {
            error = "nobody knows a way off this world yet";
            return false;
        }
        return true;
    }
    if (tile < 0 || tile >= world_->tileCount()) {
        error = "no such tile";
        return false;
    }
    if (tile != world_->startTile() && !world_->canVisit(tile)) {
        error = "there is no ground to land on there";
        return false;
    }
    const int far = skyhullDistance(map, tile);
    if (far > hull.thrustRange) {
        error = "that is " + std::to_string(far) + " tiles away and the thrusters reach " + std::to_string(hull.thrustRange);
        return false;
    }
    const float need = std::max(skyhull_->rules().fuelMin, skyhull_->rules().fuelPerTile * static_cast<float>(far));
    if (hull.fuel + 0.01f < need) {
        error = "that takes " + std::to_string(static_cast<int>(std::ceil(need))) + " chemfuel and the tanks hold " +
                std::to_string(static_cast<int>(hull.fuel));
        return false;
    }
    const WorldTile& t = world_->tile(tile);
    if (t.settlement != kNoSettlement && !hull.jammer) {
        const std::string& owner = world_->settlements()[static_cast<size_t>(t.settlement)].faction;
        if (trade_->hostile(owner)) {
            error = placeName(tile) + " would shoot it down: it needs a signal jammer to come near enemies";
            return false;
        }
    }
    return true;
}

// ---- Orders ---------------------------------------------------------------------------------------------------------

bool Sim::skyhullOrder(const SkyhullCommand& c, std::string& error) {
    if (c.action == "launch") {
        Sim* from = skyhullMap(c.map);
        if (from == nullptr) {
            error = "there is no map on that tile";
            return false;
        }
        const SkyhullReport* found = from->skyhull_->hullOf(c.thing);
        if (found == nullptr) {
            error = "that isn't part of a skyhull with a lift engine";
            return false;
        }
        const SkyhullReport hull = from->skyhull_->inspect(found->engine);
        if (skyhullFlightOf(hull.engine, c.map) != nullptr) {
            error = "it is getting ready to fly already";
            return false;
        }
        if (!hull.problems.empty()) {
            error = hull.problems.front();
            return false;
        }
        if (!skyhullCanGo(hull, c.map, c.tile, error)) {
            return false;
        }
        const entt::registry& reg = from->things_->registry();
        // The pilot: the one asked for, else the player's own colonist if aboard, else the cleverest who can come.
        std::vector<Entity> crew = hull.aboard;
        crew.insert(crew.end(), hull.ashore.begin(), hull.ashore.end());
        std::erase_if(crew, [&](Entity e) { return from->health_->incapacitated(e) || reg.all_of<Slave>(e); });
        Entity pilot = c.pawn;
        if (pilot != kNoEntity && std::find(crew.begin(), crew.end(), pilot) == crew.end()) {
            error = "that person can't fly it";
            return false;
        }
        if (pilot == kNoEntity) {
            for (const Entity e : crew) {
                pilot = reg.all_of<PlayerControl>(e) ? e : pilot;
            }
        }
        if (pilot == kNoEntity) {
            SkyhullReport all = hull;
            all.aboard = crew;
            pilot = from->skyhull_->bestPilot(all);
        }
        if (pilot == kNoEntity) {
            error = "there is nobody who can fly it";
            return false;
        }
        SkyhullFlight f;
        f.id = nextSkyhullFlight_++;
        f.fromMap = c.map;
        f.to = c.tile;
        f.engine = hull.engine;
        f.pilot = pilot;
        f.boarding = crew;
        std::sort(f.boarding.begin(), f.boarding.end());
        f.seed = splitMix64(settings_.seed ^ 0x736B7968756C6CULL ^ (static_cast<uint64_t>(f.id) << 32));
        skyhullFlights_.push_back(std::move(f));
        skyhullSay(EventType::SkyhullStageChanged, skyhullFlights_.back(), "Everyone aboard: the skyhull is leaving for " + skyhullPlace(c.tile) + ".");
        return true;
    }
    SkyhullFlight* f = nullptr;
    for (SkyhullFlight& each : skyhullFlights_) {
        if (each.id == c.flight) {
            f = &each;
        }
    }
    if (f == nullptr) {
        error = "there is no such flight";
        return false;
    }
    if (c.action == "cancel") {
        if (f->stage != SkyhullStage::Boarding && f->stage != SkyhullStage::Spooling) {
            error = "it is in the air already";
            return false;
        }
        skyhullStop(*f, "The launch was called off.", false);
        std::erase_if(skyhullFlights_, [&](const SkyhullFlight& each) { return each.id == c.flight; });
        return true;
    }
    if (c.action == "goNow") {  // without those who aren't aboard yet
        if (f->stage != SkyhullStage::Boarding) {
            error = "nobody is boarding it";
            return false;
        }
        Sim* from = skyhullMap(f->fromMap);
        const SkyhullReport hull = from != nullptr ? from->skyhull_->inspect(f->engine) : SkyhullReport{};
        if (std::find(hull.aboard.begin(), hull.aboard.end(), f->pilot) == hull.aboard.end()) {
            f->pilot = from != nullptr ? from->skyhull_->bestPilot(hull) : kNoEntity;
            if (f->pilot == kNoEntity) {
                error = "there is nobody aboard who can fly it";
                return false;
            }
        }
        for (const Entity e : f->boarding) {
            if (std::find(hull.aboard.begin(), hull.aboard.end(), e) == hull.aboard.end()) {
                from->skyhullRelease(e);
            }
        }
        std::erase_if(f->boarding, [&](Entity e) { return std::find(hull.aboard.begin(), hull.aboard.end(), e) == hull.aboard.end(); });
        return true;
    }
    if (c.action == "spot" || c.action == "land" || c.action == "turn") {
        if (f->stage != SkyhullStage::Hovering) {
            error = "it isn't over a landing place";
            return false;
        }
        Sim* at = skyhullMap(f->atMap);
        if (at == nullptr) {
            error = "there is no map under it";
            return false;
        }
        const CellPos size = skyhullSize(f->cells);
        if (c.action == "turn") {
            const int turns = ((c.x % 4) + 4) % 4;
            if (turns == 0) {
                error = "turn it a quarter left or right";
                return false;
            }
            skyhullTurn(*f, turns);
            return true;
        }
        if (c.action == "spot") {
            const int x = c.x - size.x / 2;
            const int y = c.y - size.y / 2;
            if (!at->skyhull_->canLand(f->cells, x, y, &error)) {
                return false;
            }
            f->landX = x;
            f->landY = y;
            f->haveSpot = true;
            f->picked = true;
            return true;
        }
        if (!f->haveSpot) {
            error = "there is no room for it to land";
            return false;
        }
        skyhullStage(*f, SkyhullStage::Descending);
        return true;
    }
    error = "no skyhull order '" + c.action + "'";
    return false;
}

void Sim::skyhullStage(SkyhullFlight& f, SkyhullStage stage) {
    f.stage = stage;
    f.stageSteps = 0;
    const std::string place = skyhullPlace(f.to);
    std::string say;
    switch (stage) {
        case SkyhullStage::Boarding: break;
        case SkyhullStage::Spooling: say = "The lift engine winds up."; break;
        case SkyhullStage::Cruising: say = "The skyhull is in the air, on its way to " + place + "."; break;
        case SkyhullStage::Hovering: say = "The skyhull hovers over " + place + ". Pick where it lands."; break;
        case SkyhullStage::Descending: say = "The skyhull is coming down."; break;
        case SkyhullStage::Gone: say = "The skyhull has left the world."; break;
    }
    skyhullSay(EventType::SkyhullStageChanged, f, std::move(say));
}

// Someone called aboard goes back to work.
void Sim::skyhullRelease(Entity pawn) {
    const entt::registry& reg = things_->registry();
    const Fighter* fighter = things_->spawned(pawn) ? reg.try_get<Fighter>(pawn) : nullptr;
    if (fighter != nullptr && fighter->drafted) {
        std::string ignored;
        fighters_->draft(pawn, false, ignored);
    }
}

void Sim::skyhullStop(SkyhullFlight& f, const std::string& why, bool bad) {
    if (Sim* from = skyhullMap(f.fromMap)) {
        for (const Entity e : f.boarding) {
            from->skyhullRelease(e);
        }
    }
    skyhullSay(EventType::SkyhullStopped, f, why, bad);
}

// ---- Boarding and take-off --------------------------------------------------------------------------------------------

bool Sim::skyhullBoard(SkyhullFlight& f) {
    Sim& from = *skyhullMap(f.fromMap);
    entt::registry& reg = from.things_->registry();
    const SkyhullReport hull = from.skyhull_->inspect(f.engine);
    const SkyhullCells cells(from.map_, hull.cells);
    std::erase_if(f.boarding, [&](Entity e) { return !from.things_->spawned(e) || from.health_->incapacitated(e); });
    bool ready = true;
    size_t place = 0;
    for (const Entity e : f.boarding) {
        const Position& pos = reg.get<Position>(e);
        bool there = std::binary_search(hull.aboard.begin(), hull.aboard.end(), e);
        CellPos to = skyhullGroundOf(pos);
        if (e == f.pilot) {
            there = false;
            float best = 1.0e9f;
            for (const Entity console : hull.consoles) {
                const Position& c = reg.get<Position>(console);
                const float d2 = (c.x - pos.x) * (c.x - pos.x) + (c.y - pos.y) * (c.y - pos.y);
                there = there || (c.level == pos.level && d2 <= kSkyhullPilotReachM * kSkyhullPilotReachM);
                // The free deck cell beside it nearest to the pilot.
                const CellRect r = reg.get<Footprint>(console).rect();
                for (int y = r.minY - 1; y <= r.minY + r.sizeY; ++y) {
                    for (int x = r.minX - 1; x <= r.minX + r.sizeX; ++x) {
                        const CellPos at{x, y, r.level};
                        const float dx = static_cast<float>(x) + 0.5f - pos.x;
                        const float dy = static_cast<float>(y) + 0.5f - pos.y;
                        if (!r.contains(at) && cells.has(at) && from.map_.walkable(at) && dx * dx + dy * dy < best) {
                            best = dx * dx + dy * dy;
                            to = at;
                        }
                    }
                }
            }
        } else if (!there) {
            // Free deck cells spread over the hull, a different one for each.
            for (size_t tries = 0; tries < hull.cells.size(); ++tries) {
                const size_t k = (place * 37 + tries) % hull.cells.size();
                const CellPos at = from.map_.cellAt(hull.cells[k]);
                if (from.map_.walkable(at) && from.map_.buildingAt(at) == kNoEntity) {
                    to = at;
                    break;
                }
            }
        }
        ++place;
        ready = ready && there;
        if (there || reg.all_of<PlayerControl>(e) || f.stageSteps % kSkyhullCallEvery != 0) {
            continue;  // aboard, or the player walks it there
        }
        const Fighter* fighter = reg.try_get<Fighter>(e);
        const bool walking = fighter != nullptr && fighter->drafted && !reg.get<Mover>(e).arrived();
        std::string why;
        if (!walking && (fighter == nullptr || !fighter->drafted)) {
            from.fighters_->draft(e, true, why);
        }
        if (!walking) {
            from.fighters_->orderMove(e, to, why);
        }
    }
    return ready && !f.boarding.empty();
}

void Sim::skyhullPushOff(const std::vector<int>& cells, const std::vector<Entity>& stay, bool items) {
    entt::registry& reg = things_->registry();
    const SkyhullCells under(map_, cells);
    std::vector<Entity> moved;
    for (const auto [e, thing, pos] : reg.view<const Thing, const Position>().each()) {
        if (!under.has(skyhullGroundOf(pos)) || std::binary_search(stay.begin(), stay.end(), e)) {
            continue;
        }
        if (thing.category == ThingCategory::Pawn || (items && thing.category == ThingCategory::Item)) {
            moved.push_back(e);
        }
    }
    std::sort(moved.begin(), moved.end());
    for (const Entity e : moved) {
        const Position at = reg.get<Position>(e);
        const bool item = reg.get<Thing>(e).category == ThingCategory::Item;
        CellPos to;
        if (!skyhullBeside(map_, under, skyhullGroundOf(at), item, *things_, to)) {
            continue;
        }
        if (reg.all_of<Worker>(e)) {
            jobs_->interrupt(e, "it had to get out of the skyhull's way");
        }
        things_->despawn(e);
        things_->spawnAt(e, to);
        if (Mover* mover = reg.try_get<Mover>(e)) {
            Mover still;
            still.metresPerStep = mover->metresPerStep;
            *mover = still;
        }
    }
}

bool Sim::skyhullLiftOff(SkyhullFlight& f, std::string& error) {
    Sim& from = *skyhullMap(f.fromMap);
    entt::registry& reg = from.things_->registry();
    const SkyhullReport hull = from.skyhull_->inspect(f.engine);
    if (!hull.problems.empty()) {
        error = hull.problems.front();
        return false;
    }
    if (!skyhullCanGo(hull, f.fromMap, f.to, error)) {
        return false;
    }
    if (!std::binary_search(hull.aboard.begin(), hull.aboard.end(), f.pilot) || from.health_->incapacitated(f.pilot)) {
        f.pilot = from.skyhull_->bestPilot(hull);
        if (f.pilot == kNoEntity) {
            error = "the pilot is gone";
            return false;
        }
    }
    const SkyhullRules& rules = from.skyhull_->rules();
    const SkyhullCells cells(from.map_, hull.cells);

    // Who comes along: the colony's people, prisoners, tame animals and machines. Everyone else is left on the ground.
    std::vector<Entity> pawns = hull.aboard;
    for (const auto [e, thing, pos, health] : reg.view<const Thing, const Position, const Health>().each()) {
        if (thing.category != ThingCategory::Pawn || health.dead || reg.all_of<Visitor>(e) || !cells.has(skyhullGroundOf(pos))) {
            continue;
        }
        const Animal* animal = reg.try_get<Animal>(e);
        const Faction* side = reg.try_get<Faction>(e);
        const bool ours = animal != nullptr ? !animal->wild : side == nullptr || side->id == kPlayerFaction;
        if (ours || reg.all_of<Prisoner>(e)) {
            pawns.push_back(e);
        }
    }
    std::sort(pawns.begin(), pawns.end());
    pawns.erase(std::unique(pawns.begin(), pawns.end()), pawns.end());
    {
        // The dead on the deck come too, as goods.
        std::vector<Entity> stay = pawns;
        for (const auto [e, health] : reg.view<const Health>().each()) {
            if (health.dead) {
                stay.push_back(e);
            }
        }
        std::sort(stay.begin(), stay.end());
        from.skyhullPushOff(hull.cells, stay, false);
    }
    // Plans on the deck are called off, and what was brought for them stays aboard.
    std::vector<Entity> plans;
    for (const auto [e, site] : reg.view<const ConstructionSite>().each()) {
        const CellRect r = footprintRect(site.origin, site.sizeX, site.sizeY, site.rotation);
        for (int y = r.minY; y < r.minY + r.sizeY; ++y) {
            for (int x = r.minX; x < r.minX + r.sizeX; ++x) {
                if (cells.has(CellPos{x, y, 0}) && (plans.empty() || plans.back() != e)) {
                    plans.push_back(e);
                }
            }
        }
    }
    std::sort(plans.begin(), plans.end());
    for (const Entity e : plans) {
        std::string ignored;
        from.construction_->cancel(e, ignored);
    }
    for (const int cell : hull.cells) {
        from.farming_->removeCells(CellRect{from.map_.cellAt(cell).x, from.map_.cellAt(cell).y, 1, 1, 0});
    }

    f.quality = from.skyhull_->launchQuality(hull, f.pilot);
    f.control = kNoEntity;
    for (const Entity e : hull.aboard) {
        std::string ignored;
        if (reg.all_of<PlayerControl>(e)) {
            f.control = e;
            reg.remove<PlayerControl>(e);
        }
        from.skyhullRelease(e);
    }
    f.fuelUsed = std::max(rules.fuelMin, rules.fuelPerTile * static_cast<float>(skyhullDistance(f.fromMap, f.to)));
    std::vector<std::pair<Entity, float>> had;
    for (const Entity tank : hull.tanks) {
        had.emplace_back(tank, reg.get<Fuel>(tank).amount);
    }
    from.skyhull_->burn(hull, f.fuelUsed);

    // Corner and shape, from the lowest cell each way.
    CellPos corner = from.map_.cellAt(hull.cells.front());
    for (const int cell : hull.cells) {
        corner.x = std::min(corner.x, from.map_.cellAt(cell).x);
        corner.y = std::min(corner.y, from.map_.cellAt(cell).y);
    }
    if (!packHull(from, hull.cells, pawns, &from == this, kSkyhullAwayTile - f.id, f.cargo, error)) {
        for (const auto& [tank, amount] : had) {
            reg.get<Fuel>(tank).amount = amount;
        }
        return false;
    }
    f.cornerX = corner.x;
    f.cornerY = corner.y;
    f.cells.clear();
    for (const int cell : hull.cells) {
        const CellPos c = from.map_.cellAt(cell);
        f.cells.push_back(CellPos{c.x - corner.x, c.y - corner.y, 0});
    }
    if (&from != this) {
        // The colony's places for them say they are in the air now.
        for (const auto [e, away] : things_->registry().view<AwayPawn>().each()) {
            if (away.tile == f.fromMap && std::binary_search(pawns.begin(), pawns.end(), away.there)) {
                away.tile = kSkyhullAwayTile - f.id;
            }
        }
    }
    // Without a lift anchor the field tears up what grows round the hull.
    if (!hull.anchored) {
        const int reach = static_cast<int>(std::ceil(rules.scorchCells));
        for (const int cell : hull.cells) {
            const CellPos c = from.map_.cellAt(cell);
            const bool rim = !cells.has(CellPos{c.x - 1, c.y, 0}) || !cells.has(CellPos{c.x + 1, c.y, 0}) ||
                             !cells.has(CellPos{c.x, c.y - 1, 0}) || !cells.has(CellPos{c.x, c.y + 1, 0});
            for (int dy = -reach; rim && dy <= reach; ++dy) {
                for (int dx = -reach; dx <= reach; ++dx) {
                    const CellPos at{c.x + dx, c.y + dy, 0};
                    if (static_cast<float>(dx * dx + dy * dy) <= rules.scorchCells * rules.scorchCells && from.map_.inBounds(at) &&
                        from.plants_->has(at) && from.map_.buildingAt(at) == kNoEntity) {
                        from.plants_->remove(at);
                    }
                }
            }
        }
    }
    f.boarding.clear();
    f.mapSecond = time_.seconds;
    const double climb = static_cast<double>(rules.climbSeconds) * kStepsPerRealSecondAt1x;
    f.cruiseSteps = std::max(climb, rules.secondsPerTile * static_cast<double>(skyhullDistance(f.fromMap, f.to)));
    return true;
}

// ---- Arrival ----------------------------------------------------------------------------------------------------------

void Sim::skyhullFindSpot(SkyhullFlight& f) {
    Sim* at = skyhullMap(f.atMap);
    f.haveSpot = false;
    if (at == nullptr) {
        return;
    }
    const CellPos size = skyhullSize(f.cells);
    // Where it stood before if it comes back there, else near the middle.
    const bool back = f.atMap == f.fromMap;
    CellPos spot;
    if (at->skyhull_->findLanding(f.cells, back ? f.cornerX : (at->map_.width() - size.x) / 2, back ? f.cornerY : (at->map_.height() - size.y) / 2, spot)) {
        f.landX = spot.x;
        f.landY = spot.y;
        f.haveSpot = true;
    }
}

void Sim::skyhullTurn(SkyhullFlight& f, int turns) {
    const CellPos size = skyhullSize(f.cells);
    HullPlacement by;
    by.sizeX = size.x;
    by.sizeY = size.y;
    by.turns = turns;
    for (CellPos& c : f.cells) {
        c = by.cell(c);
    }
    f.turns = (f.turns + turns) % 4;
    Sim* at = skyhullMap(f.atMap);
    if (!f.haveSpot || at == nullptr) {
        skyhullFindSpot(f);
        return;
    }
    // Round the middle of the spot it had, or the nearest place to that it fits now.
    const CellPos corner{f.landX + size.x / 2 - by.turnedX() / 2, f.landY + size.y / 2 - by.turnedY() / 2, 0};
    CellPos spot;
    f.haveSpot = at->skyhull_->findLanding(f.cells, corner.x, corner.y, spot);
    if (f.haveSpot) {
        f.landX = spot.x;
        f.landY = spot.y;
    }
}

bool Sim::skyhullTouchDown(SkyhullFlight& f, std::string& error) {
    Sim* at = skyhullMap(f.atMap);
    if (at == nullptr) {
        error = "there is no map under it";
        return false;
    }
    if (!at->skyhull_->canLand(f.cells, f.landX, f.landY, &error)) {
        return false;
    }
    Sim& to = *at;
    entt::registry& reg = to.things_->registry();
    entt::registry& home = things_->registry();
    std::vector<int> under;
    for (const CellPos& c : f.cells) {
        under.push_back(to.map_.index(CellPos{f.landX + c.x, f.landY + c.y, 0}));
    }
    std::sort(under.begin(), under.end());

    // ---- Clear the ground -------------------------------------------------------------------------------------------
    const SkyhullCells cells(to.map_, under);
    std::vector<Entity> plans;
    for (const auto [e, site] : reg.view<const ConstructionSite>().each()) {
        const CellRect r = footprintRect(site.origin, site.sizeX, site.sizeY, site.rotation);
        for (int y = r.minY; y < r.minY + r.sizeY; ++y) {
            for (int x = r.minX; x < r.minX + r.sizeX; ++x) {
                if (cells.has(CellPos{x, y, 0}) && (plans.empty() || plans.back() != e)) {
                    plans.push_back(e);
                }
            }
        }
    }
    std::sort(plans.begin(), plans.end());
    for (const Entity e : plans) {
        std::string ignored;
        to.construction_->cancel(e, ignored);
    }
    to.skyhullPushOff(under, {}, true);
    for (const int cell : under) {
        const CellPos c = to.map_.cellAt(cell);
        to.plants_->remove(c);
        to.filth_->clear(c);
        to.designations_->set(c, DesignationKind::None);
        to.zones_->removeCells(CellRect{c.x, c.y, 1, 1, 0});
        to.farming_->removeCells(CellRect{c.x, c.y, 1, 1, 0});
    }

    // ---- Down it comes ------------------------------------------------------------------------------------------------
    const int awayTile = kSkyhullAwayTile - f.id;
    const auto into = [&](Entity was) {
        if (&to == this) {
            for (const auto [e, away] : home.view<const AwayPawn>().each()) {
                if (away.tile == awayTile && away.there == was) {
                    return e;
                }
            }
        }
        return Entity{kNoEntity};
    };
    std::vector<std::pair<Entity, Entity>> ids;
    if (!unpackHull(to, f.cargo, skyhullPlacement(f), into, ids, error)) {
        return false;
    }
    const auto now = [&](Entity was) {
        const auto it = std::lower_bound(ids.begin(), ids.end(), was, [](const std::pair<Entity, Entity>& p, Entity k) { return p.first < k; });
        return it != ids.end() && it->first == was && reg.valid(it->second) ? it->second : Entity{kNoEntity};
    };
    if (&to != this) {
        for (const auto [e, away] : home.view<AwayPawn>().each()) {
            if (away.tile == awayTile) {
                away.tile = f.atMap;
                away.there = now(away.there);
            }
        }
        to.apparel_->restoreOutfits(apparel_->outfits(), apparel_->nextOutfitId());  // what people wear is the colony's rule
    }
    const Entity control = now(f.control);
    if (control != kNoEntity && !to.health_->incapacitated(control) && reg.view<PlayerControl>().empty()) {
        reg.emplace_or_replace<PlayerControl>(control);
    }
    f.engine = now(f.engine);
    f.pilot = now(f.pilot);
    f.control = kNoEntity;
    f.cargo.clear();
    f.cargo.shrink_to_fit();

    // ---- How well it went -----------------------------------------------------------------------------------------------
    const SkyhullRules& rules = to.skyhull_->rules();
    const float quality = std::clamp(f.quality, 0.0f, 1.0f);
    double days = rules.cooldownDays + (rules.cooldownDaysBest - rules.cooldownDays) * static_cast<double>(quality);
    std::string note = "The skyhull has landed at " + skyhullPlace(f.to) + ".";
    bool bad = false;
    Rng rng(f.seed);
    if (rng.unit() < rules.mishapChance * (1.0f - quality)) {
        bad = true;
        const uint32_t kind = rng.below(3);
        std::vector<Entity> buildings;
        std::vector<Entity> thrusters;
        for (const auto& [was, there] : ids) {
            (void)was;
            if (reg.valid(there) && reg.all_of<HitPoints, Footprint>(there)) {
                buildings.push_back(there);
                if (to.skyhull_->partOf(there) == SkyhullPart::Thruster) {
                    thrusters.push_back(there);
                }
            }
        }
        const auto knock = [&](Entity e, float share) {
            HitPoints& hp = reg.get<HitPoints>(e);
            hp.current = std::max(1, std::min(hp.current, static_cast<int>(static_cast<float>(hp.current) * share)));
        };
        if (kind == 0 && !buildings.empty()) {
            const size_t hits = std::max<size_t>(1, buildings.size() / 10);
            for (size_t i = 0; i < hits; ++i) {
                knock(buildings[rng.below(static_cast<uint32_t>(buildings.size()))], rng.range(0.6f, 0.9f));
            }
            note += " It came down hard, and parts of it are damaged.";
        } else if (kind == 1 && !thrusters.empty()) {
            knock(thrusters[rng.below(static_cast<uint32_t>(thrusters.size()))], 0.4f);
            note += " A thruster broke down on the way and needs repair.";
        } else {
            days *= 2.0;
            note += " The lift engine overheated and needs twice as long to cool.";
        }
    }
    if (f.engine != kNoEntity) {
        to.skyhull_->setReadyAt(f.engine, to.time_.seconds + static_cast<int64_t>(days * static_cast<double>(kSecondsPerDay)));
    }
    Event e;
    e.type = EventType::SkyhullLanded;
    e.thing = f.engine;
    e.count = f.id;
    e.amount = static_cast<float>(f.atMap);
    e.cell = CellPos{f.landX, f.landY, 0};
    e.x = bad ? 1.0f : 0.0f;
    e.message = std::move(note);
    events_.push_back(std::move(e));
    return true;
}

std::unique_ptr<Sim> Sim::skyhullTakeMap(int tile) {
    const auto it = skyhullMakers_.find(tile);
    if (it == skyhullMakers_.end()) {
        return nullptr;
    }
    std::unique_ptr<Sim> made = it->second->take();
    skyhullMakers_.erase(it);
    return made;
}

// ---- Every step -------------------------------------------------------------------------------------------------------

void Sim::stepSkyhullFlights() {
    for (size_t i = 0; i < skyhullFlights_.size();) {
        SkyhullFlight& f = skyhullFlights_[i];
        const SkyhullRules& rules = skyhull_->rules();
        bool done = false;
        std::string error;
        switch (f.stage) {
            case SkyhullStage::Boarding: {
                Sim* from = skyhullMap(f.fromMap);
                if (from == nullptr || from->skyhull_->partOf(f.engine) != SkyhullPart::Engine) {
                    skyhullStop(f, "The launch is off: the lift engine is gone.", true);
                    done = true;
                    break;
                }
                // Looked at three times a second: finding the hull reads every deck cell.
                if (f.stageSteps % 10 == 0 && skyhullBoard(f)) {
                    skyhullStage(f, SkyhullStage::Spooling);
                    break;
                }
                if (f.stageSteps >= rules.boardSeconds * kStepsPerRealSecondAt1x) {
                    skyhullStop(f, "The launch is off: not everyone got aboard in time. Order it again, or take off without them.", true);
                    done = true;
                }
                break;
            }
            case SkyhullStage::Spooling:
                if (f.stageSteps >= rules.spoolSeconds * kStepsPerRealSecondAt1x) {
                    if (skyhullMap(f.fromMap) == nullptr || !skyhullLiftOff(f, error)) {
                        skyhullStop(f, "The launch is off: " + (error.empty() ? std::string("the map is gone") : error) + ".", true);
                        done = true;
                    } else {
                        skyhullStage(f, SkyhullStage::Cruising);
                    }
                }
                break;
            case SkyhullStage::Cruising:
                if (f.to >= 0 && f.to != world_->startTile() && otherMap(f.to) == nullptr && skyhullMakers_.count(f.to) == 0) {
                    skyhullMakers_[f.to] = std::make_shared<SkyhullMapMaker>(otherMapSettings(f.to, f.mapSecond), defs_);
                }
                if (static_cast<double>(f.stageSteps) < f.cruiseSteps) {
                    break;
                }
                if (f.to == kSkyhullOffWorld) {
                    skyhullStage(f, SkyhullStage::Gone);
                    break;
                }
                if (f.to == world_->startTile()) {
                    f.atMap = -1;
                } else if (makeOtherMap(f.to, error, skyhullTakeMap(f.to)) != nullptr) {
                    f.atMap = f.to;
                } else if (!f.turnedBack) {
                    f.turnedBack = true;
                    f.to = f.fromMap < 0 ? world_->startTile() : f.fromMap;
                    skyhullSay(EventType::SkyhullStopped, f, "There is no landing there (" + error + "). The skyhull turns back.", true);
                    f.stageSteps = 0;
                    break;
                }
                skyhullFindSpot(f);
                if (!f.haveSpot && !f.turnedBack && f.atMap != f.fromMap) {
                    f.turnedBack = true;
                    f.to = f.fromMap < 0 ? world_->startTile() : f.fromMap;
                    f.atMap = -2;
                    f.stageSteps = 0;
                    skyhullSay(EventType::SkyhullStopped, f, "There is no room for the skyhull to land there. It turns back.", true);
                    break;
                }
                skyhullStage(f, SkyhullStage::Hovering);
                break;
            case SkyhullStage::Hovering:
                if (!f.haveSpot && f.stageSteps % kSkyhullLookAgain == 0) {
                    skyhullFindSpot(f);
                }
                if (f.haveSpot && f.stageSteps >= rules.hoverSeconds * kStepsPerRealSecondAt1x) {
                    skyhullStage(f, SkyhullStage::Descending);
                }
                break;
            case SkyhullStage::Descending:
                if (f.stageSteps >= rules.descendSeconds * kStepsPerRealSecondAt1x) {
                    if (skyhullTouchDown(f, error)) {
                        done = true;
                    } else {
                        // Something got in the way since: up again, and another spot.
                        f.picked = false;
                        skyhullFindSpot(f);
                        skyhullStage(f, SkyhullStage::Hovering);
                    }
                }
                break;
            case SkyhullStage::Gone: break;
        }
        if (done) {
            skyhullFlights_.erase(skyhullFlights_.begin() + static_cast<std::ptrdiff_t>(i));
        } else {
            ++f.stageSteps;
            ++i;
        }
    }
}

void Sim::hashSkyhullFlights(StateHasher& h) const {
    if (skyhullFlights_.empty() && nextSkyhullFlight_ == 1 && !skyhullWayOut_) {
        return;  // older hashes stay
    }
    h.add(nextSkyhullFlight_);
    h.add(skyhullWayOut_);
    for (const SkyhullFlight& f : skyhullFlights_) {
        h.add(f.id);
        h.add(static_cast<int>(f.stage));
        h.add(f.stageSteps);
        h.add(f.fromMap);
        h.add(f.to);
        h.add(f.atMap);
        h.add(static_cast<uint64_t>(entt::to_integral(f.engine)));
        h.add(static_cast<uint64_t>(entt::to_integral(f.pilot)));
        h.add(static_cast<uint64_t>(f.boarding.size()));
        h.add(f.landX);
        h.add(f.landY);
        h.add(f.haveSpot);
        h.add(static_cast<uint64_t>(f.cells.size()));
        h.add(static_cast<uint64_t>(f.cargo.size()));
        h.add(f.turns);
    }
}

void Sim::writeSkyhulls(std::vector<SkyhullFlightView>& out) const {
    out.clear();
    const SkyhullRules& rules = skyhull_->rules();
    for (const SkyhullFlight& f : skyhullFlights_) {
        SkyhullFlightView v;
        v.id = f.id;
        v.stage = f.stage;
        double whole = 0.0;
        switch (f.stage) {
            case SkyhullStage::Boarding: whole = rules.boardSeconds * kStepsPerRealSecondAt1x; break;
            case SkyhullStage::Spooling: whole = rules.spoolSeconds * kStepsPerRealSecondAt1x; break;
            case SkyhullStage::Cruising: whole = f.cruiseSteps; break;
            case SkyhullStage::Hovering: whole = rules.hoverSeconds * kStepsPerRealSecondAt1x; break;
            case SkyhullStage::Descending: whole = rules.descendSeconds * kStepsPerRealSecondAt1x; break;
            case SkyhullStage::Gone: break;
        }
        v.progress = whole > 0.0 ? static_cast<float>(std::min(1.0, static_cast<double>(f.stageSteps) / whole)) : 1.0f;
        v.secondsLeft = static_cast<float>(std::max(0.0, whole - static_cast<double>(f.stageSteps)) / kStepsPerRealSecondAt1x);
        v.fromMap = f.fromMap;
        v.atMap = f.atMap;
        v.to = f.to;
        v.place = skyhullPlace(f.to);
        v.engine = f.engine;
        v.pilot = f.pilot;
        v.boarding = f.boarding;
        v.cells = static_cast<int>(f.cells.size());
        v.cornerX = f.cornerX;
        v.cornerY = f.cornerY;
        const CellPos size = skyhullSize(f.cells);
        v.sizeX = size.x;
        v.sizeY = size.y;
        v.turns = f.turns;
        v.landX = f.landX;
        v.landY = f.landY;
        v.haveSpot = f.haveSpot;
        v.turnedBack = f.turnedBack;
        out.push_back(std::move(v));
    }
}

}  // namespace colony
