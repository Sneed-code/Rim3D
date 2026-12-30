#include "ColonySim/Caravans.h"

#include "ColonySim/Clock.h"
#include "ColonySim/Colonist.h"
#include "ColonySim/Defs.h"
#include "ColonySim/FastTravel.h"
#include "ColonySim/Fighters.h"
#include "ColonySim/Hash.h"
#include "ColonySim/Health.h"
#include "ColonySim/Jobs.h"
#include "ColonySim/Map.h"
#include "ColonySim/MentalBreaks.h"
#include "ColonySim/Movement.h"
#include "ColonySim/Needs.h"
#include "ColonySim/Prisoners.h"
#include "ColonySim/Regions.h"
#include "ColonySim/Riding.h"
#include "ColonySim/RoadTraffic.h"
#include "ColonySim/Things.h"
#include "ColonySim/World.h"

#include <algorithm>
#include <cmath>
#include <queue>
#include <utility>

namespace colony {

namespace {

constexpr int kCaravanMaxRepaths = 5;
constexpr float kCaravanExitReach = 1.5f;  // metres from the exit cell's centre that count as there
constexpr float kCaravanOutsideArrive = 1.5f;  // metres from the point out past the edge that count as there
constexpr int kCaravanOutsideBlocked = 30;
constexpr float kCaravanOutsideFirst = 3.0f;   // metres past the edge the first point an arriving colonist may stand
constexpr float kCaravanOutsideProbe = 0.5f;   // metres between the points checked along its line in     // steps in a row with no way on out there before it goes from where it is

// Food first eaten, as RimWorld's preferability: a better meal before a worse one, raw food last.
int caravanFoodRank(const std::string& preferability) {
    if (preferability == "MealLavish") return 7;
    if (preferability == "MealFine") return 6;
    if (preferability == "MealSimple") return 5;
    if (preferability == "MealAwful") return 4;
    if (preferability == "RawTasty") return 3;
    if (preferability == "RawBad") return 2;
    return 1;
}

uint64_t caravanEdgeKey(int a, int b) {
    const auto lo = static_cast<uint64_t>(std::min(a, b));
    const auto hi = static_cast<uint64_t>(std::max(a, b));
    return (lo << 32) | hi;
}

}  // namespace

const char* caravanStateName(CaravanState state) {
    switch (state) {
        case CaravanState::Forming: return "forming";
        case CaravanState::Travelling: return "travelling";
        case CaravanState::Resting: return "resting";
        case CaravanState::Waiting: return "waiting";
    }
    return "?";
}

CaravanRules CaravanRules::read(const DefDatabase& defs) {
    CaravanRules r;
    r.tileScale = worldTileScale(defs);
    const Def* rules = defs.find("Rules", "CaravanRules");
    if (rules == nullptr) {
        return r;
    }
    r.ticksPerTile = std::max(1.0, rules->number("ticksPerTile", r.ticksPerTile));
    r.zeroMassSpeedFactor = rules->number("zeroMassSpeedFactor", r.zeroMassSpeedFactor);
    r.fullMassSpeedFactor = rules->number("fullMassSpeedFactor", r.fullMassSpeedFactor);
    r.carryPerBodySize = rules->number("carryPerBodySize", r.carryPerBodySize);
    r.roadFactor = rules->number("roadFactor", r.roadFactor);
    for (size_t i = 0; i < r.hillOffsets.size() && i < rules->count("hillOffsets"); ++i) {
        r.hillOffsets[i] = rules->numberAt("hillOffsets", i, r.hillOffsets[i]);
    }
    r.winterFrom = rules->number("winterFrom", r.winterFrom);
    r.winterTo = rules->number("winterTo", r.winterTo);
    r.winterOffset = rules->number("winterOffset", r.winterOffset);
    r.restFromHour = static_cast<int>(rules->integer("restFromHour", r.restFromHour));
    r.restToHour = static_cast<int>(rules->integer("restToHour", r.restToHour));
    r.diagonalFactor = rules->number("diagonalFactor", r.diagonalFactor);
    r.formHours = rules->number("formHours", r.formHours);
    r.exitDepth = std::max(0, static_cast<int>(rules->integer("exitDepth", r.exitDepth)));
    r.walkOutM = std::max(0.0f, static_cast<float>(rules->number("walkOutM", r.walkOutM)));
    return r;
}

CaravanSystem::CaravanSystem(Things& things, Map& map, Pathfinder& pathfinder, HealthSystem& health, NeedsSystem& needs,
                             const DefDatabase& defs, const GameTime& time, const World* world)
    : things_(things),
      map_(map),
      pathfinder_(pathfinder),
      health_(health),
      needs_(needs),
      defs_(defs),
      time_(time),
      world_(world),
      rules_(CaravanRules::read(defs)) {
    nutrition_.assign(defs.size(), 0.0f);
    foodRank_.assign(defs.size(), 0);
    for (const DefId id : defs.idsOfKind("Things")) {
        const Def& def = defs.get(id);
        const float nutrition = static_cast<float>(def.number("stats.nutrition", 0.0));
        // Caravans don't eat people (nobody packs them as food) or anything that has no nutrition.
        if (nutrition > 0.0f && !def.flag("humanlike") && def.text("category") != "Pawn") {
            nutrition_[id.value] = nutrition * needs.rules().nutritionFactor(def.text("ingestible.preferability"));
            foodRank_[id.value] = caravanFoodRank(def.text("ingestible.preferability"));
        }
    }
    if (world_ != nullptr) {
        for (const std::string& name : world_->biomeNames()) {
            const Def* biome = defs.find("Biomes", name);
            biomeDifficulty_.push_back(biome != nullptr ? biome->number("movementDifficulty", 1.0) : 1.0);
            std::array<double, 4> shift{0.0, 0.0, 0.0, 0.0};
            if (biome != nullptr && biome->has("climate.seasonMeanTemperature")) {
                static constexpr const char* kSeasons[4] = {"spring", "summer", "fall", "winter"};
                double mean = 0.0;
                for (int s = 0; s < 4; ++s) {
                    shift[static_cast<size_t>(s)] =
                        biome->number((std::string("climate.seasonMeanTemperature.") + kSeasons[s]).c_str(), 0.0);
                    mean += shift[static_cast<size_t>(s)] * 0.25;
                }
                for (double& v : shift) {
                    v -= mean;
                }
            }
            biomeSeasonShift_.push_back(shift);
        }
        for (const WorldRoad& road : world_->roads()) {
            roads_.push_back(caravanEdgeKey(road.tileA, road.tileB));
        }
        std::sort(roads_.begin(), roads_.end());
    }
}

const Caravan* CaravanSystem::find(int id) const {
    for (const Caravan& c : caravans_) {
        if (c.id == id) {
            return &c;
        }
    }
    return nullptr;
}

Caravan* CaravanSystem::findMut(int id) {
    for (Caravan& c : caravans_) {
        if (c.id == id) {
            return &c;
        }
    }
    return nullptr;
}

// ---- The world as a caravan sees it ----------------------------------------------------------

double CaravanSystem::difficulty(int tile, int season) const {
    if (world_ == nullptr || tile < 0 || tile >= world_->tileCount()) {
        return 0.0;
    }
    const WorldTile& t = world_->tile(tile);
    if (t.water || t.biome == kNoBiome || t.hilliness == Hilliness::Impassable || t.biome >= biomeDifficulty_.size()) {
        return 0.0;
    }
    double d = biomeDifficulty_[t.biome] + rules_.hillOffsets[static_cast<size_t>(t.hilliness)];
    // The season's mean temperature on the tile: the biome's season shape around the tile's own yearly mean (W2).
    const double temperature = static_cast<double>(t.temperature) + biomeSeasonShift_[t.biome][static_cast<size_t>(season & 3)];
    if (temperature < rules_.winterFrom && rules_.winterFrom > rules_.winterTo) {
        d += rules_.winterOffset * std::min(1.0, (rules_.winterFrom - temperature) / (rules_.winterFrom - rules_.winterTo));
    }
    return d;
}

double CaravanSystem::stepSeconds(int from, int to, int season) const {
    if (world_ == nullptr) {
        return -1.0;
    }
    int dir = -1;
    for (int d = 0; d < 8; ++d) {
        if (world_->neighbour(from, d) == to) {
            dir = d;
            break;
        }
    }
    const double d = difficulty(to, season);
    if (dir < 0 || d <= 0.0) {
        return -1.0;
    }
    double seconds = rimWorldTicksToSeconds(rules_.ticksPerTile) * rules_.tileScale * d;
    if (dir % 2 == 1) {
        seconds *= rules_.diagonalFactor;
    }
    if (std::binary_search(roads_.begin(), roads_.end(), caravanEdgeKey(from, to))) {
        seconds *= rules_.roadFactor;
    }
    return seconds;
}

std::vector<int> CaravanSystem::findPath(int from, int to, int season) const {
    std::vector<int> path;
    if (world_ == nullptr || from == to || from < 0 || to < 0 || from >= world_->tileCount() || to >= world_->tileCount() ||
        difficulty(to, season) <= 0.0) {
        return path;
    }
    // Dijkstra over the tiles; ties go to the lower tile index, so the path is the same everywhere.
    const auto n = static_cast<size_t>(world_->tileCount());
    std::vector<double> best(n, -1.0);
    std::vector<int> cameFrom(n, -1);
    using Entry = std::pair<double, int>;
    std::priority_queue<Entry, std::vector<Entry>, std::greater<Entry>> open;
    best[static_cast<size_t>(from)] = 0.0;
    open.push({0.0, from});
    while (!open.empty()) {
        const auto [cost, tile] = open.top();
        open.pop();
        if (cost > best[static_cast<size_t>(tile)]) {
            continue;
        }
        if (tile == to) {
            break;
        }
        for (int d = 0; d < 8; ++d) {
            const int next = world_->neighbour(tile, d);
            if (next < 0) {
                continue;
            }
            const double step = stepSeconds(tile, next, season);
            if (step < 0.0) {
                continue;
            }
            const double total = cost + step;
            double& known = best[static_cast<size_t>(next)];
            if (known < 0.0 || total < known) {
                known = total;
                cameFrom[static_cast<size_t>(next)] = tile;
                open.push({total, next});
            }
        }
    }
    if (best[static_cast<size_t>(to)] < 0.0) {
        return path;
    }
    for (int t = to; t != from; t = cameFrom[static_cast<size_t>(t)]) {
        path.push_back(t);
    }
    std::reverse(path.begin(), path.end());
    return path;
}

double CaravanSystem::massOfItem(Entity item) const {
    const entt::registry& reg = things_.registry();
    if (!reg.valid(item) || !reg.all_of<Thing>(item)) {
        return 0.0;
    }
    const Def& def = defs_.get(reg.get<Thing>(item).def);
    const StackCount* stack = reg.try_get<StackCount>(item);
    return def.number("stats.mass", 0.0) * static_cast<double>(stack != nullptr ? stack->count : 1);
}

double CaravanSystem::capacityOfPawn(Entity pawn) const {
    const entt::registry& reg = things_.registry();
    if (!reg.valid(pawn) || !reg.all_of<Thing>(pawn) || health_.incapacitated(pawn)) {
        return 0.0;
    }
    const Def& def = defs_.get(reg.get<Thing>(pawn).def);
    // RimWorld's caravan capacity (not the hauling `carryingCapacity`): 35 kg per body size.
    return def.number("race.baseBodySize", 1.0) * rules_.carryPerBodySize;
}

double CaravanSystem::massOf(const Caravan& c) const {
    double mass = 0.0;
    for (const Entity item : c.items) {
        mass += massOfItem(item);
    }
    // A downed member is carried.
    for (const CaravanWalker& w : c.members) {
        if (health_.incapacitated(w.pawn)) {
            mass += defs_.get(things_.registry().get<Thing>(w.pawn).def).number("stats.mass", 0.0);
        }
    }
    return mass;
}

double CaravanSystem::capacityOf(const Caravan& c) const {
    double capacity = 0.0;
    for (const CaravanWalker& w : c.members) {
        capacity += capacityOfPawn(w.pawn);
    }
    return capacity;
}

double CaravanSystem::speedFactor(const Caravan& c) const {
    if (drivers_ != nullptr && (!c.rides.empty() || !c.cars.empty()) && c.items.size() + c.members.size() > 0) {
        if (const double wheels = drivers_->caravanFactor(c.cars, c.rides); wheels > 0.0) {
            return wheels;  // whatever they carry is in the back
        }
    }
    const double capacity = capacityOf(c);
    const double mass = massOf(c);
    if (capacity <= 0.0 || mass > capacity) {
        return 0.0;
    }
    const double load = mass / capacity;
    return rules_.zeroMassSpeedFactor + (rules_.fullMassSpeedFactor - rules_.zeroMassSpeedFactor) * load;
}

double CaravanSystem::travelSeconds(int from, int to, double speed) const {
    if (from == to) {
        return 0.0;
    }
    const std::vector<int> path = findPath(from, to, time_.season());
    if (path.empty() || speed <= 0.0) {
        return -1.0;
    }
    double moving = 0.0;
    int at = from;
    for (const int next : path) {
        moving += stepSeconds(at, next, time_.season());
        at = next;
    }
    moving /= speed * realTimeRate();
    // Hour by hour from now: it moves in the hours it doesn't rest.
    const auto rests = [&](int64_t hour) {
        const int h = static_cast<int>(hour % 24);
        return rules_.restFromHour > rules_.restToHour ? (h >= rules_.restFromHour || h < rules_.restToHour)
                                                       : (h >= rules_.restFromHour && h < rules_.restToHour);
    };
    const int restHours = (rules_.restToHour - rules_.restFromHour + 24) % 24;
    const double hourSeconds = static_cast<double>(kSecondsPerHour);
    // Whole days first, so a trip round the world is as quick to work out as one next door.
    const double movingPerDay = static_cast<double>(24 - restHours) * hourSeconds;
    const double wholeDays = std::floor(moving / movingPerDay);
    moving -= wholeDays * movingPerDay;
    double total = wholeDays * static_cast<double>(kSecondsPerDay);
    int64_t hour = time_.seconds / kSecondsPerHour;
    double leftInHour = static_cast<double>((hour + 1) * kSecondsPerHour - time_.seconds);
    for (int guard = 0; guard < 72 && moving > 0.0; ++guard) {
        if (rests(hour)) {
            total += leftInHour;
        } else {
            const double part = std::min(moving, leftInHour);
            moving -= part;
            total += part;
        }
        ++hour;
        leftInHour = hourSeconds;
    }
    return total;
}

double CaravanSystem::realTimeRate() const { return static_cast<double>(time_.dayMinutes) / static_cast<double>(kBaseDayMinutes); }

int CaravanSystem::season() const { return time_.season(); }

double CaravanSystem::foodDays(const Caravan& c) const {
    const entt::registry& reg = things_.registry();
    double perDay = 0.0;
    for (const CaravanWalker& w : c.members) {
        if (reg.valid(w.pawn) && reg.all_of<Needs, Thing>(w.pawn) && !health_.incapacitated(w.pawn)) {
            perDay += defs_.get(reg.get<Thing>(w.pawn).def).number("race.foodPerDay", static_cast<double>(needs_.rules().defaultFoodPerDay));
        }
    }
    double nutrition = 0.0;
    for (const Entity item : c.items) {
        if (!reg.valid(item) || !reg.all_of<Thing, StackCount>(item)) {
            continue;
        }
        const DefId def = reg.get<Thing>(item).def;
        nutrition += static_cast<double>(def.value < nutrition_.size() ? nutrition_[def.value] : 0.0f) *
                     static_cast<double>(reg.get<StackCount>(item).count);
    }
    return perDay > 0.0 ? nutrition / perDay : 0.0;
}

bool CaravanSystem::restHour() const {
    const int h = time_.hourOfDay();
    return rules_.restFromHour > rules_.restToHour ? (h >= rules_.restFromHour || h < rules_.restToHour)
                                                   : (h >= rules_.restFromHour && h < rules_.restToHour);
}

bool CaravanSystem::resting(Entity pawn) const {
    const entt::registry& reg = things_.registry();
    const CaravanMember* member = reg.valid(pawn) ? reg.try_get<CaravanMember>(pawn) : nullptr;
    if (member == nullptr || !restHour()) {
        return false;
    }
    const Caravan* c = find(member->caravan);
    return c != nullptr && c->state != CaravanState::Forming;
}

// ---- Commands -----------------------------------------------------------------------------------

bool CaravanSystem::canJoin(Entity pawn, std::string& error) const {
    const entt::registry& reg = things_.registry();
    if (!reg.valid(pawn) || !reg.all_of<Colonist, Thing>(pawn)) {
        error = "only colonists can go in a caravan";
        return false;
    }
    if (!things_.spawned(pawn)) {
        error = "that colonist is not on the map";
        return false;
    }
    if (reg.all_of<CaravanMember>(pawn)) {
        error = "that colonist is in a caravan already";
        return false;
    }
    if (health_.incapacitated(pawn)) {
        error = "that colonist can't walk";
        return false;
    }
    if (reg.all_of<Prisoner>(pawn)) {
        error = "a prisoner can't go in a caravan";
        return false;
    }
    if (reg.all_of<PlayerControl>(pawn)) {
        error = "let go of the colonist you walk first";
        return false;
    }
    if (const Fighter* fighter = reg.try_get<Fighter>(pawn); fighter != nullptr) {
        error = fighter->drafted ? "undraft that colonist first" : "that colonist is fighting";
        return false;
    }
    if (const MentalBreaker* b = reg.try_get<MentalBreaker>(pawn); b != nullptr && b->active) {
        error = "that colonist is in a mental break";
        return false;
    }
    return true;
}

bool CaravanSystem::checkForm(const std::vector<Entity>& pawns, const std::vector<Entity>& items, int destination, Caravan& c,
                              std::string& error) const {
    if (world_ == nullptr || world_->startTile() < 0) {
        error = "there is no world map to travel";
        return false;
    }
    if (pawns.empty()) {
        error = "a caravan needs at least one colonist";
        return false;
    }
    if (destination >= world_->tileCount()) {
        error = "there is no such tile";
        return false;
    }
    if (destination >= 0 && destination != world_->startTile() && findPath(world_->startTile(), destination, time_.season()).empty()) {
        error = "there is no way to that tile";
        return false;
    }
    const entt::registry& reg = things_.registry();
    c = Caravan{};
    c.id = nextId_;
    c.tile = world_->startTile();
    c.destination = destination == world_->startTile() ? -1 : destination;
    c.formedAt = time_.seconds;
    for (const Entity pawn : pawns) {
        if (!canJoin(pawn, error)) {
            return false;
        }
        for (const CaravanWalker& w : c.members) {
            if (w.pawn == pawn) {
                error = "a colonist is named twice";
                return false;
            }
        }
        CaravanWalker w;
        w.pawn = pawn;
        c.members.push_back(w);
    }
    for (const Entity item : items) {
        if (!reg.valid(item) || !reg.all_of<Thing, StackCount>(item) || reg.get<Thing>(item).category != ThingCategory::Item) {
            error = "only items can be packed";
            return false;
        }
        if (!things_.spawned(item)) {
            error = "an item to pack is not lying on the map";
            return false;
        }
        if (std::find(c.items.begin(), c.items.end(), item) != c.items.end()) {
            error = "an item is named twice";
            return false;
        }
        c.items.push_back(item);
    }
    const double mass = massOf(c);
    const double capacity = capacityOf(c);
    if (mass > capacity) {
        error = "too heavy: " + std::to_string(static_cast<int>(std::ceil(mass))) + " kg for " +
                std::to_string(static_cast<int>(capacity)) + " kg the colonists can carry";
        return false;
    }
    if (drivers_ != nullptr) {
        const Position& at = reg.get<Position>(c.members.front().pawn);
        c.cars = drivers_->carsFor(static_cast<int>(c.members.size()), at.x, at.y);
    }
    return true;
}

bool CaravanSystem::form(const std::vector<Entity>& pawns, const std::vector<Entity>& items, int destination, int& id,
                         std::string& error) {
    Caravan c;
    if (!checkForm(pawns, items, destination, c, error)) {
        return false;
    }
    entt::registry& reg = things_.registry();
    // The exit: the map edge facing the way it goes, reachable from the first member.
    // (A member still out past the edge, walking in, counts from the edge cell nearest it.)
    const Position& first = reg.get<Position>(c.members.front().pawn);
    CellPos firstCell = cellOf(Position{std::clamp(first.x, 0.0f, static_cast<float>(map_.width()) - 0.5f),
                                        std::clamp(first.y, 0.0f, static_cast<float>(map_.height()) - 0.5f), first.level});
    // From off the map: the first walkable cell in from the edge, toward the middle.
    const int inX = first.x < 0.0f ? 1 : (first.x >= static_cast<float>(map_.width()) ? -1 : 0);
    const int inY = first.y < 0.0f ? 1 : (first.y >= static_cast<float>(map_.height()) ? -1 : 0);
    for (int k = 0; k < 32 && (inX != 0 || inY != 0) && !map_.walkable(firstCell); ++k) {
        firstCell.x += inX;
        firstCell.y += inY;
    }
    c.exit = exitCell(c, firstCell);
    if (c.exit.x < 0) {
        error = "there is no way to the edge of the map";
        return false;
    }
    for (const CaravanWalker& w : c.members) {
        if (jobs_ != nullptr) {
            jobs_->interrupt(w.pawn, "joined a caravan");
        }
        reg.emplace_or_replace<CaravanMember>(w.pawn, CaravanMember{c.id});
    }
    id = c.id;
    ++nextId_;
    caravans_.push_back(std::move(c));
    emit(EventType::CaravanFormed, caravans_.back(), kNoEntity, "", static_cast<float>(caravans_.back().members.size()));
    return true;
}

bool CaravanSystem::move(int id, int tile, std::string& error) {
    Caravan* c = findMut(id);
    if (c == nullptr) {
        error = "no such caravan";
        return false;
    }
    if (c->state == CaravanState::Forming) {
        error = "the caravan hasn't left the map yet";
        return false;
    }
    if (world_ == nullptr || tile < 0 || tile >= world_->tileCount()) {
        error = "there is no such tile";
        return false;
    }
    if (tile == c->tile) {
        c->path.clear();
        c->destination = tile;
        arrive(*c);
        return true;
    }
    std::vector<int> path = findPath(c->tile, tile, time_.season());
    if (path.empty()) {
        error = "there is no way to that tile";
        return false;
    }
    c->destination = tile;
    c->path = std::move(path);
    c->progress = 0.0;
    c->state = restHour() ? CaravanState::Resting : CaravanState::Travelling;
    startNextTile(*c);
    return true;
}

bool CaravanSystem::stop(int id, std::string& error) {
    Caravan* c = findMut(id);
    if (c == nullptr) {
        error = "no such caravan";
        return false;
    }
    if (c->state == CaravanState::Forming) {
        error = "the caravan hasn't left the map yet";
        return false;
    }
    c->state = CaravanState::Waiting;
    c->destination = -1;
    c->path.clear();
    c->progress = 0.0;
    c->cost = 0.0;
    return true;
}

bool CaravanSystem::enter(int id, std::string& error) {
    Caravan* c = findMut(id);
    if (c == nullptr) {
        error = "no such caravan";
        return false;
    }
    if (c->state == CaravanState::Forming) {
        error = "the caravan hasn't left the map yet";
        return false;
    }
    if (world_ == nullptr || c->tile != world_->startTile()) {
        error = "the caravan is not at the colony";
        return false;
    }
    enterMap(*c);
    return true;
}

// ---- Steps --------------------------------------------------------------------------------------

void CaravanSystem::step() {
    // A caravan that came home is gone from the list; iterate by id so that is safe.
    std::vector<int> ids;
    for (const Caravan& c : caravans_) {
        ids.push_back(c.id);
    }
    for (const int id : ids) {
        Caravan* c = findMut(id);
        if (c == nullptr) {
            continue;
        }
        if (c->state == CaravanState::Forming) {
            stepForming(*c);
        } else {
            stepWorld(*c);
        }
    }
}

void CaravanSystem::dropMember(Caravan& c, Entity pawn, const std::string& why) {
    entt::registry& reg = things_.registry();
    c.members.erase(std::remove_if(c.members.begin(), c.members.end(),
                                   [&](const CaravanWalker& w) {
                                       if (w.pawn == pawn && w.walk == 1) {
                                           pathfinder_.cancel(w.path);
                                       }
                                       return w.pawn == pawn;
                                   }),
                    c.members.end());
    if (reg.valid(pawn)) {
        reg.remove<CaravanMember>(pawn);
        reg.remove<RoadDriver>(pawn);  // in a car, it gets out by itself
        if (Mover* mover = reg.try_get<Mover>(pawn)) {
            mover->path.clear();
            mover->next = 0;
            mover->gaveUp = false;
        }
    }
    emit(EventType::CaravanMemberLost, c, pawn, why);
}

void CaravanSystem::stepForming(Caravan& c) {
    entt::registry& reg = things_.registry();
    const bool late = static_cast<double>(time_.seconds - c.formedAt) >= rules_.formHours * static_cast<double>(kSecondsPerHour);
    std::vector<std::pair<Entity, std::string>> dropped;
    for (CaravanWalker& w : c.members) {
        if (w.walk == 3) {
            continue;
        }
        const Entity pawn = w.pawn;
        std::string why;
        const Fighter* fighter = reg.try_get<Fighter>(pawn);
        if (health_.incapacitated(pawn)) {
            why = "can't walk";
        } else if (fighter != nullptr && !fighter->drafted && fighter->defending && !late) {
            // Attacked on the way: it fights (or takes shelter) by itself, and walks on from there once that is over.
            if (w.walk == 1) {
                pathfinder_.cancel(w.path);
                w.path = PathTicket{};
            }
            w.walk = 0;
            w.repaths = 0;
            continue;
        } else if (fighter != nullptr) {
            why = "went to fight";
        } else if (const MentalBreaker* b = reg.try_get<MentalBreaker>(pawn); b != nullptr && b->active) {
            why = "mental break";
        } else if (reg.all_of<PlayerControl>(pawn)) {
            why = "taken over by the player";
        } else if (late) {
            why = "left behind";
        }
        if (!why.empty()) {
            dropped.emplace_back(pawn, why);
            continue;
        }
        if (!c.cars.empty()) {
            continue;  // stepCars
        }
        Mover& mover = reg.get<Mover>(pawn);
        const Position& pos = reg.get<Position>(pawn);
        const float dx = pos.x - (static_cast<float>(c.exit.x) + 0.5f);
        const float dy = pos.y - (static_cast<float>(c.exit.y) + 0.5f);
        if (w.walk == 4) {
            continue;  // out past the edge: stepOutside walks it
        }
        if (walkOutside_ && rules_.walkOutM > 0.0f && (pos.x < 0.0f || pos.y < 0.0f || pos.x >= static_cast<float>(map_.width()) ||
                                                       pos.y >= static_cast<float>(map_.height()))) {
            // Already out past the edge (it was walking in): it walks on out from where it is.
            mover.path.clear();
            mover.next = 0;
            if (w.walk == 1) {
                pathfinder_.cancel(w.path);
                w.path = PathTicket{};
            }
            w.walk = 4;
            w.repaths = 0;
            continue;
        }
        if (dx * dx + dy * dy <= kCaravanExitReach * kCaravanExitReach) {
            // A colonist walks on over the land past the edge (when the map has it) before it is gone.
            if (walkOutside_ && rules_.walkOutM > 0.0f && reg.all_of<Colonist>(pawn)) {
                mover.path.clear();
                mover.next = 0;
                mover.gaveUp = false;
                if (w.walk == 1) {
                    pathfinder_.cancel(w.path);
                    w.path = PathTicket{};
                }
                w.walk = 4;
                w.repaths = 0;
                continue;
            }
            leaveMap(c, w);
            continue;
        }
        if (w.walk == 0) {
            w.path = pathfinder_.request(cellOf(pos), c.exit);
            w.walk = 1;
        } else if (w.walk == 1) {
            if (pathfinder_.status(w.path) == PathStatus::Queued) {
                continue;
            }
            std::vector<CellPos> route;
            const bool found = pathfinder_.takePath(w.path, route);
            w.path = PathTicket{};
            if (!found) {
                dropped.emplace_back(pawn, "can't reach the edge");
                continue;
            }
            smoothPath(map_, pos.x, pos.y, route);
            mover.walkTo(pos.x, pos.y, std::move(route));
            w.walk = 2;
        } else if (w.walk == 2) {
            if (mover.gaveUp || mover.arrived()) {
                mover.gaveUp = false;
                if (w.repaths >= kCaravanMaxRepaths) {
                    dropped.emplace_back(pawn, "can't reach the edge");
                    continue;
                }
                ++w.repaths;
                w.path = pathfinder_.request(cellOf(pos), c.exit);
                w.walk = 1;
            }
        }
    }
    for (const auto& [pawn, why] : dropped) {
        dropMember(c, pawn, why);
    }
    if (c.members.empty()) {
        const int id = c.id;
        emit(EventType::CaravanCancelled, c, kNoEntity, "nobody left to go");
        caravans_.erase(std::remove_if(caravans_.begin(), caravans_.end(), [&](const Caravan& k) { return k.id == id; }),
                        caravans_.end());
        return;
    }
    if (!c.cars.empty()) {
        stepCars(c);
    }
    const bool allGone = std::all_of(c.members.begin(), c.members.end(), [](const CaravanWalker& w) { return w.walk == 3; });
    if (allGone) {
        setOut(c);
    }
}

void CaravanSystem::leaveCars(Caravan& c) {
    entt::registry& reg = things_.registry();
    for (const uint32_t car : c.cars) {
        drivers_->callOff(car);
    }
    c.cars.clear();
    for (CaravanWalker& w : c.members) {
        if (w.walk == 1) {
            pathfinder_.cancel(w.path);
            w.path = PathTicket{};
        }
        if (w.walk == 5 || w.walk == 1 || w.walk == 2) {
            w.walk = 0;
            w.repaths = 0;
        }
        if (reg.valid(w.pawn) && things_.spawned(w.pawn)) {
            drivers_->letOut(w.pawn);
        }
    }
}

void CaravanSystem::stepCars(Caravan& c) {
    entt::registry& reg = things_.registry();
    // One is wrecked, taken, or dry: on foot, all of them, or they would come apart.
    for (const uint32_t car : c.cars) {
        if (!drivers_->usable(car)) {
            leaveCars(c);
            return;
        }
    }
    const auto in = [&](Entity pawn) {
        const Rider* r = reg.try_get<Rider>(pawn);
        return r != nullptr ? r->craft : 0u;
    };
    const bool driving = std::any_of(c.cars.begin(), c.cars.end(), [&](uint32_t car) { return drivers_->runOf(car) != nullptr; });
    if (!driving && std::any_of(c.members.begin(), c.members.end(), [](const CaravanWalker& w) { return w.walk == 3; })) {
        leaveCars(c);  // the last car never got to the edge: its people walk after the others
        return;
    }
    if (!driving) {
        bool all = true;
        std::vector<int> room;
        for (const uint32_t car : c.cars) {
            room.push_back(drivers_->seatsOf(car));
        }
        size_t car = 0;
        for (CaravanWalker& w : c.members) {  // whose car is whose: in order
            while (car + 1 < c.cars.size() && room[car] == 0) {
                ++car;
            }
            --room[car];
            const uint32_t mine = c.cars[car];
            const Fighter* f = reg.try_get<Fighter>(w.pawn);
            if (f != nullptr) {
                all = false;  // defends the place first
                continue;
            }
            const uint32_t sits = in(w.pawn);
            if (sits == mine) {
                w.walk = 5;
                all = all && drivers_->seated(w.pawn);
                continue;
            }
            all = false;
            if (sits != 0) {
                drivers_->letOut(w.pawn);
                continue;
            }
            if (drivers_->getIn(w.pawn, mine)) {
                if (w.walk == 1) {
                    pathfinder_.cancel(w.path);
                    w.path = PathTicket{};
                }
                w.walk = 5;
                continue;
            }
            Mover& mover = reg.get<Mover>(w.pawn);
            const Position& pos = reg.get<Position>(w.pawn);
            const auto ask = [&] {
                const CellPos to = drivers_->besideCar(mine, pos.x, pos.y);
                if (w.repaths >= kCaravanMaxRepaths || to.x < 0) {
                    return false;
                }
                w.path = pathfinder_.request(cellOf(pos), to);
                w.walk = 1;
                return true;
            };
            if (w.walk == 0 || w.walk == 5) {
                if (!ask()) {
                    leaveCars(c);
                    return;
                }
            } else if (w.walk == 1) {
                if (pathfinder_.status(w.path) == PathStatus::Queued) {
                    continue;
                }
                std::vector<CellPos> route;
                const bool found = pathfinder_.takePath(w.path, route);
                w.path = PathTicket{};
                if (!found) {
                    w.walk = 0;
                    leaveCars(c);
                    return;
                }
                smoothPath(map_, pos.x, pos.y, route);
                mover.walkTo(pos.x, pos.y, std::move(route));
                w.walk = 2;
            } else if (w.walk == 2 && (mover.gaveUp || mover.arrived())) {
                mover.gaveUp = false;
                ++w.repaths;
                if (!ask()) {
                    leaveCars(c);
                    return;
                }
            }
        }
        if (!all) {
            return;
        }
        for (const uint32_t id : c.cars) {
            std::vector<Entity> people;
            for (const CaravanWalker& w : c.members) {
                if (in(w.pawn) == id) {
                    people.push_back(w.pawn);
                }
            }
            if (people.empty()) {
                continue;  // its people went to fight, or stay
            }
            if (!drivers_->sendOut(c.id, id, people, c.exit)) {
                leaveCars(c);
                return;
            }
        }
        std::erase_if(c.cars, [&](uint32_t id) { return drivers_->runOf(id) == nullptr; });
        return;
    }
    // On the way: each one at the edge is off the map with everybody in it.
    for (size_t i = 0; i < c.cars.size();) {
        const RoadRun* run = drivers_->runOf(c.cars[i]);
        if (run == nullptr) {
            // It stopped for something. Those who are still coming walk.
            c.cars.erase(c.cars.begin() + static_cast<std::ptrdiff_t>(i));
            for (CaravanWalker& w : c.members) {
                if (w.walk == 5 && in(w.pawn) == 0) {
                    w.walk = 0;
                    w.repaths = 0;
                }
            }
            continue;
        }
        if (run->phase != RoadPhase::Edge) {
            ++i;
            continue;
        }
        const std::vector<Entity> people = run->people;
        c.rides.push_back(drivers_->takeOff(c.cars[i]));
        c.cars.erase(c.cars.begin() + static_cast<std::ptrdiff_t>(i));
        for (CaravanWalker& w : c.members) {
            if (std::find(people.begin(), people.end(), w.pawn) != people.end()) {
                leaveMap(c, w);
            }
        }
    }
}

// The point `distance` metres straight out past the map's edge from an edge cell (`exitDepth` in from it), and the
// outward way (nx, ny). False for a cell that isn't near an edge.
bool CaravanSystem::outwardTarget(const CellPos& edge, float distance, float& x, float& y, float& nx, float& ny) const {
    const int w = map_.width();
    const int h = map_.height();
    const int d = std::min(rules_.exitDepth, std::min(w, h) / 2);
    nx = 0.0f;
    ny = 0.0f;
    if (edge.y <= d) {
        ny = -1.0f;
    } else if (edge.x >= w - 1 - d) {
        nx = 1.0f;
    } else if (edge.y >= h - 1 - d) {
        ny = 1.0f;
    } else if (edge.x <= d) {
        nx = -1.0f;
    } else {
        return false;
    }
    const float out = distance + static_cast<float>(d) + 0.5f;
    x = static_cast<float>(edge.x) + 0.5f + nx * out;
    y = static_cast<float>(edge.y) + 0.5f + ny * out;
    return true;
}

void CaravanSystem::stepOutside() {
    if (!walkOutside_) {
        return;
    }
    entt::registry& reg = things_.registry();
    for (Caravan& c : caravans_) {
        if (c.state != CaravanState::Forming) {
            continue;
        }
        float tx = 0.0f;
        float ty = 0.0f;
        float nx = 0.0f;
        float ny = 0.0f;
        const bool out = outwardTarget(c.exit, rules_.walkOutM, tx, ty, nx, ny);
        for (CaravanWalker& w : c.members) {
            if (w.walk != 4 || !reg.valid(w.pawn) || !things_.spawned(w.pawn) || !reg.all_of<Position>(w.pawn)) {
                continue;
            }
            const Position& pos = reg.get<Position>(w.pawn);
            const float dx = tx - pos.x;
            const float dy = ty - pos.y;
            if (!out || dx * dx + dy * dy <= kCaravanOutsideArrive * kCaravanOutsideArrive) {
                leaveMap(c, w);
                continue;
            }
            // Only getting closer counts: at deep water one can step from side to side for good, and the caravan never left.
            const float before = dx * dx + dy * dy;
            const bool stepped = walkOutside_(w.pawn, tx, ty);
            const float rx = tx - pos.x;
            const float ry = ty - pos.y;
            if (stepped && rx * rx + ry * ry < before) {
                w.repaths = static_cast<uint8_t>(std::max(0, w.repaths - 1));
                continue;
            }
            w.repaths = static_cast<uint8_t>(w.repaths + 2);
            if (w.repaths >= kCaravanOutsideBlocked * 2) {
                leaveMap(c, w);  // no way on out there (trees, water): it goes from here
            }
        }
    }
}

void CaravanSystem::leaveMap(Caravan& c, CaravanWalker& w) {
    entt::registry& reg = things_.registry();
    if (Mover* mover = reg.try_get<Mover>(w.pawn)) {
        mover->path.clear();
        mover->next = 0;
        mover->gaveUp = false;
        mover->vx = 0.0f;
        mover->vy = 0.0f;
    }
    if (w.walk == 1) {
        pathfinder_.cancel(w.path);
        w.path = PathTicket{};
    }
    reg.remove<RoadDriver>(w.pawn);
    things_.despawn(w.pawn);
    w.walk = 3;
    (void)c;
}

void CaravanSystem::setOut(Caravan& c) {
    entt::registry& reg = things_.registry();
    // The goods are packed: what still lies on the map goes along, what is gone is left out.
    std::vector<Entity> packed;
    for (const Entity item : c.items) {
        if (!things_.spawned(item)) {
            continue;
        }
        if (jobs_ != nullptr) {
            jobs_->forget(item);
        }
        things_.despawn(item);
        packed.push_back(item);
    }
    c.items = std::move(packed);
    (void)reg;
    c.state = CaravanState::Waiting;
    c.tile = world_->startTile();
    c.cameFrom = c.tile;
    emit(EventType::CaravanDeparted, c, kNoEntity, "", static_cast<float>(c.tile));
    if (c.destination >= 0) {
        std::string error;
        if (!move(c.id, c.destination, error)) {
            c.destination = -1;
        }
    }
}

void CaravanSystem::startNextTile(Caravan& c) {
    c.progress = 0.0;
    c.cost = 0.0;
    if (c.path.empty()) {
        return;
    }
    double cost = stepSeconds(c.tile, c.path.front(), time_.season());
    if (cost < 0.0) {
        // The way closed (can't happen on a world that doesn't change, but a plan must not walk into sea).
        std::vector<int> path = c.destination >= 0 ? findPath(c.tile, c.destination, time_.season()) : std::vector<int>{};
        if (path.empty()) {
            c.state = CaravanState::Waiting;
            c.destination = -1;
            c.path.clear();
            return;
        }
        c.path = std::move(path);
        cost = stepSeconds(c.tile, c.path.front(), time_.season());
    }
    c.cost = cost;
}

void CaravanSystem::stepWorld(Caravan& c) {
    entt::registry& reg = things_.registry();
    // A member who died on the way is carried along as a corpse.
    std::vector<Entity> dead;
    for (const CaravanWalker& w : c.members) {
        if (reg.all_of<Health>(w.pawn) && reg.get<Health>(w.pawn).dead) {
            dead.push_back(w.pawn);
        }
    }
    for (const Entity pawn : dead) {
        dropMember(c, pawn, "died");
        c.items.push_back(pawn);
    }
    const bool anyAlive = std::any_of(c.members.begin(), c.members.end(), [&](const CaravanWalker& w) {
        return !health_.incapacitated(w.pawn);
    });
    if (!anyAlive) {
        // Nobody is left who can walk: the caravan is lost, and all it carried with it.
        const int id = c.id;
        emit(EventType::CaravanLost, c, kNoEntity, c.members.empty() ? "all died" : "nobody can walk");
        std::vector<Entity> gone = c.items;
        for (const CaravanWalker& w : c.members) {
            gone.push_back(w.pawn);
            reg.remove<CaravanMember>(w.pawn);
        }
        caravans_.erase(std::remove_if(caravans_.begin(), caravans_.end(), [&](const Caravan& k) { return k.id == id; }),
                        caravans_.end());
        for (const Entity thing : gone) {
            if (reg.valid(thing)) {
                things_.destroy(thing);
            }
        }
        return;
    }
    feed(c);
    if (c.state == CaravanState::Waiting) {
        return;
    }
    c.state = restHour() ? CaravanState::Resting : CaravanState::Travelling;
    if (c.state != CaravanState::Travelling || c.path.empty() || c.cost <= 0.0) {
        return;
    }
    if (drivers_ != nullptr && !c.rides.empty()) {
        drivers_->burn(c.rides, realTimeRate());
    }
    c.progress += speedFactor(c) * realTimeRate();  // one calendar second at the load's speed; 0 when overloaded
    if (c.progress < c.cost) {
        return;
    }
    c.cameFrom = c.tile;
    c.tile = c.path.front();
    c.path.erase(c.path.begin());
    if (c.path.empty()) {
        arrive(c);
    } else {
        startNextTile(c);
    }
}

void CaravanSystem::arrive(Caravan& c) {
    c.state = CaravanState::Waiting;
    c.path.clear();
    c.progress = 0.0;
    c.cost = 0.0;
    c.destination = -1;
    std::string settlement;
    if (world_ != nullptr) {
        const int s = world_->tile(c.tile).settlement;
        if (s != kNoSettlement) {
            settlement = world_->settlements()[static_cast<size_t>(s)].name;
        }
    }
    emit(EventType::CaravanArrived, c, kNoEntity, settlement, static_cast<float>(c.tile));
    if (world_ != nullptr && c.tile == world_->startTile()) {
        enterMap(c);
    }
}

void CaravanSystem::feed(Caravan& c) {
    entt::registry& reg = things_.registry();
    const float seekBelow = needs_.rules().foodSeekBelow;
    for (const CaravanWalker& w : c.members) {
        Needs* needs = reg.try_get<Needs>(w.pawn);
        if (needs == nullptr || needs->food >= seekBelow || health_.incapacitated(w.pawn)) {
            continue;
        }
        Entity food = kNoEntity;
        int bestRank = 0;
        for (const Entity item : c.items) {
            if (!reg.valid(item) || !reg.all_of<Thing, StackCount>(item)) {
                continue;
            }
            const DefId def = reg.get<Thing>(item).def;
            const int rank = def.value < foodRank_.size() ? foodRank_[def.value] : 0;
            if (rank > bestRank || (rank == bestRank && rank > 0 && item < food)) {
                bestRank = rank;
                food = item;
            }
        }
        if (food == kNoEntity) {
            continue;
        }
        const DefId def = reg.get<Thing>(food).def;
        const float nutrition = nutrition_[def.value];
        StackCount& stack = reg.get<StackCount>(food);
        const int wanted = std::max(1, static_cast<int>(std::ceil((1.0f - needs->food) / nutrition - 0.001f)));
        const int eaten = std::min(wanted, stack.count);
        const float before = needs->food;
        needs->food = std::min(1.0f, needs->food + nutrition * static_cast<float>(eaten));
        stack.count -= eaten;
        Event e;
        e.type = EventType::PawnAte;
        e.thing = w.pawn;
        e.def = def;
        e.amount = needs->food - before;
        e.message = "ground";  // no table on the road: RimWorld's "ate without table"
        e.count = c.id;
        if (events_ != nullptr) {
            events_->push_back(std::move(e));
        }
        if (stack.count <= 0) {
            c.items.erase(std::remove(c.items.begin(), c.items.end(), food), c.items.end());
            if (jobs_ != nullptr) {
                jobs_->forget(food);
            }
            things_.destroy(food);
        }
    }
}

// The map edge facing `toward` (a world direction from the start tile), with north at the map's
// row 0: the exit (or entry) is the walkable cell nearest the middle of that edge, `exitDepth`
// cells in, that `from` can reach.
CellPos CaravanSystem::exitCell(const Caravan& c, const CellPos& from) const {
    int side = 0;  // 0 north (y 0), 1 east, 2 south, 3 west
    const int target = c.destination >= 0 ? c.destination : -1;
    if (world_ != nullptr && target >= 0) {
        int dx = world_->tileX(target) - world_->tileX(c.tile);
        const int w = world_->width();
        if (dx > w / 2) dx -= w;
        if (dx < -w / 2) dx += w;
        const int dy = world_->tileY(target) - world_->tileY(c.tile);
        if (std::abs(dx) >= std::abs(dy)) {
            side = dx >= 0 ? 1 : 3;
        } else {
            side = dy >= 0 ? 2 : 0;
        }
    }
    const int w = map_.width();
    const int h = map_.height();
    const int d = std::min(rules_.exitDepth, std::min(w, h) / 2);
    Regions& regions = map_.regions();
    for (int attempt = 0; attempt < 4; ++attempt) {
        const int s = (side + attempt) % 4;
        const int length = s % 2 == 0 ? w : h;
        for (int k = 0; k < length; ++k) {
            // From the middle outward: 0, +1, -1, +2, -2...
            const int offset = (k + 1) / 2 * (k % 2 == 1 ? 1 : -1);
            const int along = length / 2 + offset;
            if (along < 0 || along >= length) {
                continue;
            }
            const CellPos cell = s == 0 ? CellPos{along, d, 0}
                               : s == 1 ? CellPos{w - 1 - d, along, 0}
                               : s == 2 ? CellPos{along, h - 1 - d, 0}
                                        : CellPos{d, along, 0};
            if (map_.walkable(cell) && regions.canReach(from, cell)) {
                return cell;
            }
        }
    }
    return CellPos{-1, -1, 0};
}

void CaravanSystem::enterMap(Caravan& c) {
    entt::registry& reg = things_.registry();
    // In at the edge facing the tile it came from; with no such tile, the north edge.
    Caravan facing = c;
    facing.destination = c.cameFrom != c.tile ? c.cameFrom : -1;
    CellPos centre{map_.width() / 2, map_.height() / 2, 0};
    // The middle of the map (or the walkable cell nearest it: a mountain may stand there) is what the entry must reach.
    if (!map_.walkable(centre)) {
        const CellPos middle = centre;
        bool found = false;
        for (int ring = 1; ring <= std::max(map_.width(), map_.height()) / 2 && !found; ++ring) {
            for (int dy = -ring; dy <= ring && !found; ++dy) {
                const int step = std::abs(dy) == ring ? 1 : 2 * ring;  // the ring's own cells only
                for (int dx = -ring; dx <= ring && !found; dx += step) {
                    const CellPos near{middle.x + dx, middle.y + dy, 0};
                    if (map_.inBounds(near) && map_.walkable(near)) {
                        centre = near;
                        found = true;
                    }
                }
            }
        }
    }
    const CellPos entry = exitCell(facing, centre);
    const CellPos at = entry.x >= 0 ? entry : centre;
    // Pawns on the entry cell, items on the free walkable cells round it.
    std::vector<Entity> pawns;
    for (const CaravanWalker& w : c.members) {
        pawns.push_back(w.pawn);
    }
    // Colonists come in over the land past the edge when the map has it: put down `walkOutM` out, side by side, they
    // walk home by themselves (the outland system walks a colonist found out there home).
    float ox = 0.0f;
    float oy = 0.0f;
    float nx = 0.0f;
    float ny = 0.0f;
    const bool fromOutside = walkOutside_ && openOutside_ && rules_.walkOutM > 0.0f && entry.x >= 0 &&
                             outwardTarget(entry, rules_.walkOutM, ox, oy, nx, ny);
    int placed = 0;
    size_t riding = 0;
    if (drivers_ != nullptr) {
        for (const Aircraft& ride : c.rides) {
            riding += static_cast<size_t>(drivers_->seatsOf(ride));
        }
    }
    for (const Entity pawn : pawns) {
        reg.remove<CaravanMember>(pawn);
        things_.spawnAt(pawn, at);
        if (riding > 0 && !health_.incapacitated(pawn)) {
            --riding;
            continue;  // comes in at the wheel
        }
        if (!fromOutside || !reg.all_of<Colonist, Position>(pawn)) {
            continue;
        }
        // Along the edge from the middle: 0, +2, -2, +4 m...; each on its own straight line out from the edge, as far
        // out (up to walkOutM) as that line is clear of trees and deep water, so the walk in has nothing in the way.
        const float side = static_cast<float>((placed + 1) / 2) * (placed % 2 == 1 ? 2.0f : -2.0f);
        ++placed;
        const float baseX = ox - nx * rules_.walkOutM - ny * side;
        const float baseY = oy - ny * rules_.walkOutM + nx * side;
        float bestX = 0.0f;
        float bestY = 0.0f;
        bool any = false;
        for (float out = kCaravanOutsideFirst; out <= rules_.walkOutM; out += kCaravanOutsideProbe) {
            const float x = baseX + nx * out;
            const float y = baseY + ny * out;
            if (!openOutside_(x, y)) {
                break;
            }
            bestX = x;
            bestY = y;
            any = true;
        }
        if (any) {
            Position& p = reg.get<Position>(pawn);
            p.x = bestX;
            p.y = bestY;
            p.level = 0;
        }
    }
    if (drivers_ != nullptr && !c.rides.empty()) {
        std::vector<Entity> able = pawns;
        std::erase_if(able, [this](Entity e) { return health_.incapacitated(e); });
        size_t from = 0;
        for (const Aircraft& ride : c.rides) {
            const size_t to = std::min(able.size(), from + static_cast<size_t>(drivers_->seatsOf(ride)));
            drivers_->bringIn(ride, std::vector<Entity>(able.begin() + static_cast<std::ptrdiff_t>(from), able.begin() + static_cast<std::ptrdiff_t>(to)), at);
            from = to;
        }
    }
    size_t next = 0;
    for (int ring = 0; ring < 12 && next < c.items.size(); ++ring) {
        for (int y = at.y - ring; y <= at.y + ring && next < c.items.size(); ++y) {
            for (int x = at.x - ring; x <= at.x + ring && next < c.items.size(); ++x) {
                if (std::max(std::abs(x - at.x), std::abs(y - at.y)) != ring) {
                    continue;
                }
                const CellPos cell{x, y, 0};
                if (!map_.walkable(cell) || !things_.itemsAt(cell).empty()) {
                    continue;
                }
                if (things_.spawnAt(c.items[next], cell)) {
                    ++next;
                }
            }
        }
    }
    // Anything that found no room (a map with no ground near the edge) is put down where the pawns stand.
    for (; next < c.items.size(); ++next) {
        things_.spawnAt(c.items[next], at);
    }
    const int id = c.id;
    emit(EventType::CaravanEntered, c, kNoEntity, "", static_cast<float>(pawns.size()));
    if (events_ != nullptr && !events_->empty()) {
        events_->back().cell = at;
    }
    caravans_.erase(std::remove_if(caravans_.begin(), caravans_.end(), [&](const Caravan& k) { return k.id == id; }),
                    caravans_.end());
}

bool CaravanSystem::release(int id, Caravan& out) {
    const auto it = std::find_if(caravans_.begin(), caravans_.end(), [&](const Caravan& c) { return c.id == id; });
    if (it == caravans_.end() || it->state == CaravanState::Forming) {
        return false;
    }
    entt::registry& reg = things_.registry();
    for (const CaravanWalker& w : it->members) {
        if (reg.valid(w.pawn)) {
            reg.remove<CaravanMember>(w.pawn);
        }
    }
    out = std::move(*it);
    caravans_.erase(it);
    return true;
}

int CaravanSystem::adopt(Caravan caravan, bool keepId) {
    if (!keepId) {
        caravan.id = nextId_++;
    }
    entt::registry& reg = things_.registry();
    for (CaravanWalker& w : caravan.members) {
        w.walk = 3;
        w.repaths = 0;
        w.path = PathTicket{};
        reg.emplace_or_replace<CaravanMember>(w.pawn, CaravanMember{caravan.id});
    }
    const int id = caravan.id;
    const auto at = std::lower_bound(caravans_.begin(), caravans_.end(), id, [](const Caravan& c, int k) { return c.id < k; });
    caravans_.insert(at, std::move(caravan));
    return id;
}

void CaravanSystem::forget(Entity thing) {
    entt::registry& reg = things_.registry();
    for (Caravan& c : caravans_) {
        c.items.erase(std::remove(c.items.begin(), c.items.end(), thing), c.items.end());
        const bool member = std::any_of(c.members.begin(), c.members.end(), [&](const CaravanWalker& w) { return w.pawn == thing; });
        if (member) {
            dropMember(c, thing, "gone");
        }
    }
    if (reg.valid(thing)) {
        reg.remove<CaravanMember>(thing);
    }
}

void CaravanSystem::emit(EventType type, const Caravan& c, Entity thing, const std::string& message, float amount) const {
    if (events_ == nullptr) {
        return;
    }
    Event e;
    e.type = type;
    e.thing = thing;
    e.count = c.id;
    e.cell = c.exit;
    e.message = message;
    e.amount = amount;
    events_->push_back(std::move(e));
}

// ---- Saves --------------------------------------------------------------------------------------

bool CaravanSystem::restore(std::vector<Caravan> caravans, int nextId, std::string& error) {
    entt::registry& reg = things_.registry();
    for (const Caravan& c : caravans) {
        if (c.id <= 0 || c.id >= nextId || (world_ != nullptr && (c.tile < 0 || c.tile >= world_->tileCount())) ||
            (world_ == nullptr && c.state != CaravanState::Forming)) {
            error = "the save has a caravan that doesn't fit the world";
            return false;
        }
        for (const CaravanWalker& w : c.members) {
            if (!reg.valid(w.pawn) || !reg.all_of<Thing>(w.pawn) || (w.walk == 3) == things_.spawned(w.pawn)) {
                error = "the save has a caravan member that isn't where its caravan is";
                return false;
            }
        }
        for (const Entity item : c.items) {
            const bool packed = c.state != CaravanState::Forming;
            if (!reg.valid(item) || !reg.all_of<Thing>(item) || (packed && things_.spawned(item))) {
                error = "the save has a caravan item that isn't where its caravan is";
                return false;
            }
        }
    }
    for (Caravan& c : caravans) {
        for (Aircraft& ride : c.rides) {
            ride.def = defs_.idOf("Things", ride.defName);
            if (!ride.def.valid()) {
                error = "the save has a caravan with a car that the data files don't know";
                return false;
            }
        }
    }
    caravans_ = std::move(caravans);
    nextId_ = nextId;
    for (const Caravan& c : caravans_) {
        for (const CaravanWalker& w : c.members) {
            reg.emplace_or_replace<CaravanMember>(w.pawn, CaravanMember{c.id});
            if (w.walk == 5) {
                reg.emplace_or_replace<RoadDriver>(w.pawn, RoadDriver{});
            }
        }
    }
    return true;
}

void CaravanSystem::hashState(StateHasher& h) const {
    h.add(nextId_);
    h.add(static_cast<uint64_t>(caravans_.size()));
    for (const Caravan& c : caravans_) {
        h.add(c.id);
        h.add(static_cast<int>(c.state));
        for (const CaravanWalker& w : c.members) {
            h.add(static_cast<uint64_t>(entt::to_integral(w.pawn)));
            h.add(static_cast<int>(w.walk));
            h.add(static_cast<int>(w.repaths));
        }
        for (const Entity item : c.items) {
            h.add(static_cast<uint64_t>(entt::to_integral(item)));
        }
        h.add(c.tile);
        h.add(c.cameFrom);
        h.add(c.destination);
        for (const int t : c.path) {
            h.add(t);
        }
        h.add(c.progress);
        h.add(c.cost);
        h.add(c.exit.x);
        h.add(c.exit.y);
        h.add(c.formedAt);
        for (const uint32_t car : c.cars) {
            h.add(car);
        }
        for (const Aircraft& ride : c.rides) {
            h.add(ride.fuel);
            h.add(ride.hp);
        }
    }
}

}  // namespace colony
