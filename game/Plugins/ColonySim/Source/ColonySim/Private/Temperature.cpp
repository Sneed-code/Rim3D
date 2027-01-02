#include "ColonySim/Temperature.h"

#include "ColonySim/Clock.h"
#include "ColonySim/Doors.h"
#include "ColonySim/Hash.h"
#include "ColonySim/Genes.h"
#include "ColonySim/Health.h"
#include "ColonySim/InsectLair.h"
#include "ColonySim/Map.h"
#include "ColonySim/Random.h"
#include "ColonySim/Things.h"
#include "ColonySim/Water.h"

#include <algorithm>
#include <cmath>
#include <utility>

namespace colony {

namespace {

// Names are prefixed because Unreal's unity builds merge .cpp files together.

constexpr float kTempNone = -1000.0f;  // a cell that is in no enclosed room
constexpr int kTempSides[4][2] = {{1, 0}, {-1, 0}, {0, 1}, {0, -1}};

float tempFloat(const Def& def, const char* path, float fallback) {
    return static_cast<float>(def.number(path, fallback));
}

// Game seconds a RimWorld "heat per second" lasts: one RimWorld second is 60 ticks, and a game
// hour is 2,500 ticks. So a heater's 21 per second is 21 * (2500 / 60) = 875 energy per game hour.
constexpr double kTempEnergyPerGameSecond = kRimWorldTicksPerHour / 60.0 / static_cast<double>(kSecondsPerHour);

}  // namespace

TemperatureNumbers TemperatureNumbers::read(const DefDatabase& defs) {
    TemperatureNumbers n;
    const Def* def = defs.find("Rules", "TemperatureRules");
    if (def == nullptr) {
        return n;
    }
    n.intervalSeconds = std::max(1, static_cast<int>(def->integer("intervalSeconds", n.intervalSeconds)));
    n.wall = tempFloat(*def, "conductancePerHour.wall", n.wall);
    n.doorClosed = tempFloat(*def, "conductancePerHour.doorClosed", n.doorClosed);
    n.doorOpen = tempFloat(*def, "conductancePerHour.doorOpen", n.doorOpen);
    n.vent = tempFloat(*def, "conductancePerHour.vent", n.vent);
    n.roofThin = tempFloat(*def, "conductancePerHour.roofThin", n.roofThin);
    n.roofThick = tempFloat(*def, "conductancePerHour.roofThick", n.roofThick);
    n.rock = tempFloat(*def, "conductancePerHour.rock", n.rock);
    n.safeMarginC = tempFloat(*def, "safeMarginC", n.safeMarginC);
    n.frostbiteSeverity = tempFloat(*def, "frostbiteSeverity", n.frostbiteSeverity);
    n.seekWarmthSeverity = tempFloat(*def, "seekWarmthSeverity", n.seekWarmthSeverity);
    n.warmEnoughSeverity = tempFloat(*def, "warmEnoughSeverity", n.warmEnoughSeverity);
    n.thermostatMinC = tempFloat(*def, "thermostatRangeC.min", n.thermostatMinC);
    n.thermostatMaxC = tempFloat(*def, "thermostatRangeC.max", n.thermostatMaxC);
    return n;
}

TemperatureSystem::TemperatureSystem(Map& map, Things& things, Rooms& rooms, HealthSystem& health,
                                     const DefDatabase& defs, uint64_t seed)
    : map_(map), things_(things), rooms_(rooms), health_(health), defs_(defs), seed_(seed),
      numbers_(TemperatureNumbers::read(defs)) {
    sourceDefs_.assign(defs.size(), SourceDef{});
    for (uint32_t i = 0; i < defs.size(); ++i) {
        const Def& d = defs.get(DefId{i});
        if (d.kind() != "Things" || d.text("category") != "Building") {
            continue;
        }
        SourceDef& s = sourceDefs_[i];
        s.pusher = d.has("heatPusher.heatPerSecond");
        s.heatPerSecond = tempFloat(d, "heatPusher.heatPerSecond", 0.0f);
        s.hasMax = d.has("heatPusher.maxTemp");
        s.maxTemp = tempFloat(d, "heatPusher.maxTemp", 0.0f);
        s.hasMin = d.has("heatPusher.minTemp");
        s.minTemp = tempFloat(d, "heatPusher.minTemp", 0.0f);
        s.adjustable = d.flag("heatPusher.adjustable");
        s.isWall = d.flag("building.holdsRoof");
        s.isVent = d.flag("building.vent");
        s.inWall = d.flag("heatPusher.inWall");
        s.exhaustFront = d.flag("heatPusher.exhaustFront");
        if (const std::string companion = d.text("building.companion"); !companion.empty()) {
            s.companion = defs.idOf("Things", companion);
        }
        s.exhaustFactor = tempFloat(d, "heatPusher.exhaustFactor", s.exhaustFactor);
        s.efficiencyHotStartC = tempFloat(d, "heatPusher.efficiencyHotStartC", s.efficiencyHotStartC);
        s.efficiencySpanC = std::max(1.0f, tempFloat(d, "heatPusher.efficiencySpanC", s.efficiencySpanC));
        s.lowPowerFactor = std::clamp(tempFloat(d, "heatPusher.lowPowerFactor", 0.0f), 0.0f, 1.0f);
    }
    hypothermia_ = defs.idOf("Hediffs", "Hypothermia");
    heatstroke_ = defs.idOf("Hediffs", "Heatstroke");
    frostbite_ = defs.idOf("Hediffs", "Frostbite");
    if (const Def* d = defs.find("Hediffs", "Hypothermia")) {
        coldPerDay_ = tempFloat(*d, "severityPerDay.coldBelowComfortMinC", coldPerDay_);
        coldRecoverPerDay_ = -tempFloat(*d, "severityPerDay.recoverPerDay", -coldRecoverPerDay_);
    }
    if (const Def* d = defs.find("Hediffs", "Heatstroke")) {
        hotPerDay_ = tempFloat(*d, "severityPerDay.hotAboveComfortMaxC", hotPerDay_);
        hotRecoverPerDay_ = -tempFloat(*d, "severityPerDay.recoverPerDay", -hotRecoverPerDay_);
    }
    if (const Def* d = defs.find("Hediffs", "Frostbite")) {
        frostbiteBelow_ = tempFloat(*d, "appliesBelowC", frostbiteBelow_);
        frostbiteChancePerHour_ = tempFloat(*d, "chancePerHourBelow", frostbiteChancePerHour_);
    }
}

// ---- Rooms come and go ----------------------------------------------------------------------------

// When the rooms were rebuilt, every new room starts at the mean temperature its cells had (cells
// that were outdoors count as the outdoor temperature), so merging two rooms mixes them and
// splitting one keeps each half's heat.
void TemperatureSystem::syncRooms() {
    rooms_.update();
    if (rooms_.rebuilds() == seenRebuilds_) {
        return;
    }
    seenRebuilds_ = rooms_.rebuilds();
    const std::vector<Room>& list = rooms_.rooms();
    std::vector<float> fresh(list.size(), outdoor_);
    for (const Room& room : list) {
        if (!usesRoomTemperature(room)) {
            continue;
        }
        double sum = 0.0;
        const auto cells = rooms_.cellsOf(room);
        for (const CellPos& c : cells) {
            const float* slot = cellTempOf(c, false);
            const float v = slot != nullptr ? *slot : kTempNone;
            sum += v == kTempNone ? outdoor_ : v;
        }
        if (!cells.empty()) {
            fresh[room.id] = static_cast<float>(sum / static_cast<double>(cells.size()));
        }
    }
    roomTemp_ = std::move(fresh);
    storeCells();
}

float* TemperatureSystem::cellTempOf(CellPos c, bool make) {
    if (cellTemp_.empty()) {
        cellTemp_.resize(static_cast<size_t>(map_.levels()));
    }
    std::vector<float>& level = cellTemp_[static_cast<size_t>(c.level)];
    if (level.empty()) {
        if (!make) {
            return nullptr;
        }
        level.assign(static_cast<size_t>(map_.width()) * static_cast<size_t>(map_.height()), kTempNone);
    }
    return &level[static_cast<size_t>(map_.index(c))];
}

// cellTemp_ always holds the temperature of the room each cell is in now.
void TemperatureSystem::storeCells() {
    for (const CellPos& c : storedCells_) {
        *cellTempOf(c, true) = kTempNone;
    }
    storedCells_.clear();
    for (const Room& room : rooms_.rooms()) {
        if (!usesRoomTemperature(room)) {
            continue;
        }
        for (const CellPos& c : rooms_.cellsOf(room)) {
            *cellTempOf(c, true) = roomTemp_[room.id];
            storedCells_.push_back(c);
        }
    }
}

// ---- Asking ---------------------------------------------------------------------------------------

float TemperatureSystem::roomTemperature(RoomId room) const {
    const std::vector<Room>& list = rooms_.rooms();
    if (room >= list.size() || room >= roomTemp_.size() || !usesRoomTemperature(list[room])) {
        return outdoor_;
    }
    return roomTemp_[room];
}

float TemperatureSystem::temperatureAt(CellPos cell) {
    const float air = airOf(cell);
    return cold_ ? cold_(cell, air) : air;
}

float TemperatureSystem::airOf(CellPos cell) {
    syncRooms();
    if (!map_.inBounds(cell)) {
        return outdoor_;
    }
    if (cell.level == Map::kDeepLevel) {
        return ground_;  // far under the ground: the same all year
    }
    if (const Room* room = rooms_.roomOf(cell)) {
        return usesRoomTemperature(*room) ? roomTemp_[room->id] : outdoor_;
    }
    if (map_.isDoor(cell)) {
        const std::vector<RoomId> beside = rooms_.roomsBesideDoor(cell);
        if (beside.empty()) {
            return outdoor_;
        }
        double sum = 0.0;
        for (const RoomId id : beside) {
            sum += roomTemperature(id);
        }
        return static_cast<float>(sum / static_cast<double>(beside.size()));
    }
    return outdoor_;
}

bool TemperatureSystem::mayBeBetween(float low, float high) {
    syncRooms();
    float coldest = outdoor_;
    float warmest = outdoor_;
    for (const Room& room : rooms_.rooms()) {
        if (usesRoomTemperature(room)) {
            coldest = std::min(coldest, roomTemp_[room.id]);
            warmest = std::max(warmest, roomTemp_[room.id]);
        }
    }
    return warmest >= low && coldest <= high;  // a doorway is the average of what is beside it, so in between
}

float TemperatureSystem::ambientOf(Entity pawn) {
    const entt::registry& reg = things_.registry();
    const Position* pos = reg.valid(pawn) ? reg.try_get<Position>(pawn) : nullptr;
    if (pos == nullptr) {
        return outdoor_;
    }
    const float air = temperatureAt(cellOf(*pos));
    // Waist deep or more, the water keeps a body cool (docs/design/pools.md).
    return air > waterMostC_ && map_.waterDepthAt(pos->x, pos->y, pos->level) >= kWaterWaistShare * kPersonHeightM ? waterMostC_ : air;
}

bool TemperatureSystem::comfortRange(Entity pawn, float& min, float& max) const {
    const entt::registry& reg = things_.registry();
    if (!reg.valid(pawn) || !reg.all_of<Thing>(pawn)) {
        return false;
    }
    const Def& def = defs_.get(reg.get<Thing>(pawn).def);
    if (!def.has("stats.comfyTemperatureMin") || !def.has("stats.comfyTemperatureMax")) {
        return false;
    }
    min = tempFloat(def, "stats.comfyTemperatureMin", 16.0f);
    max = tempFloat(def, "stats.comfyTemperatureMax", 26.0f);
    if (const PawnGenes* genes = reg.try_get<PawnGenes>(pawn)) {
        min += genes->effects.comfyMinC;
        max += genes->effects.comfyMaxC;
    }
    if (modifier_) {
        modifier_(pawn, min, max);
    }
    return true;
}

bool TemperatureSystem::safeRange(Entity pawn, float& min, float& max) const {
    if (!comfortRange(pawn, min, max)) {
        return false;
    }
    min -= numbers_.safeMarginC;
    max += numbers_.safeMarginC;
    return true;
}

bool TemperatureSystem::outsideSafeRange(Entity pawn) {
    float min = 0.0f;
    float max = 0.0f;
    if (!safeRange(pawn, min, max)) {
        return false;
    }
    const float ambient = ambientOf(pawn);
    return ambient < min || ambient > max;
}

bool TemperatureSystem::seriousTemperatureInjury(Entity pawn) const {
    return health_.environmentSeverity(pawn, hypothermia_) >= kSeriousTemperatureInjury ||
           health_.environmentSeverity(pawn, heatstroke_) >= kSeriousTemperatureInjury;
}

float TemperatureSystem::degreesBelowComfort(Entity pawn) {
    float min = 0.0f;
    float max = 0.0f;
    if (!comfortRange(pawn, min, max)) {
        return 0.0f;
    }
    return std::max(0.0f, min - ambientOf(pawn));
}

float TemperatureSystem::degreesAboveComfort(Entity pawn) {
    float min = 0.0f;
    float max = 0.0f;
    if (!comfortRange(pawn, min, max)) {
        return 0.0f;
    }
    return std::max(0.0f, ambientOf(pawn) - max);
}

// ---- Each game second -----------------------------------------------------------------------------

void TemperatureSystem::addHeat(CellPos cell, double heatPerSecond, double seconds, float maxTemp) {
    syncRooms();
    const Room* room = rooms_.roomOf(cell);
    if (room == nullptr || !usesRoomTemperature(*room) || room->id >= roomTemp_.size()) {
        return;
    }
    float& t = roomTemp_[room->id];
    if (t >= maxTemp) {
        return;
    }
    const float dt = static_cast<float>(heatPerSecond * kTempEnergyPerGameSecond * seconds / static_cast<double>(room->cellCount));
    t = std::min(maxTemp, t + dt);
    if (!cellTemp_.empty()) {
        for (const CellPos& c : rooms_.cellsOf(*room)) {
            if (float* stored = cellTempOf(c, false)) {
                *stored = t;
            }
        }
    }
}

void TemperatureSystem::step(int64_t now) {
    syncRooms();
    if (now % numbers_.intervalSeconds != 0) {
        return;
    }
    exchange();
    exposePawns(now);
}

void TemperatureSystem::refreshSources() {
    if (map_.buildingChanges() == sourceChanges_) {
        return;
    }
    sourceChanges_ = map_.buildingChanges();
    sources_.clear();
    const entt::registry& reg = things_.registry();
    for (const auto [entity, thing, footprint] : reg.view<const Thing, const Footprint>().each()) {
        (void)footprint;
        if (thing.def.value < sourceDefs_.size() && sourceDefs_[thing.def.value].pusher) {
            sources_.push_back(entity);
        }
    }
    std::sort(sources_.begin(), sources_.end());
    for (auto it = thermostats_.begin(); it != thermostats_.end();) {
        it = things_.exists(it->first) ? std::next(it) : thermostats_.erase(it);
    }
}

// The temperature on the far side of a wall, from the temperatures at the start of the interval.
float TemperatureSystem::temperatureBeyond(CellPos cell) {
    if (!map_.inBounds(cell)) {
        return outdoor_;
    }
    if (map_.terrain(cell) == Terrain::Rock) {
        return ground_;
    }
    const RoomId id = rooms_.roomAt(cell);
    if (id != kNoRoom && usesRoomTemperature(rooms_.room(id))) {
        return frozen_[id];
    }
    return outdoor_;
}

float TemperatureSystem::temperatureThroughFloor(CellPos cell) {
    const RoomId id = rooms_.roomAt(cell);
    if (id == kNoRoom) {
        return kTempNone;
    }
    return usesRoomTemperature(rooms_.room(id)) ? frozen_[id] : outdoor_;
}

void TemperatureSystem::exchange() {
    refreshSources();
    const std::vector<Room>& list = rooms_.rooms();
    frozen_ = roomTemp_;
    const float hours = static_cast<float>(numbers_.intervalSeconds) / static_cast<float>(kSecondsPerHour);
    const entt::registry& reg = things_.registry();

    // Heat through the boundary, worked out for every room from the temperatures at the start.
    flow_.assign(list.size(), 0.0f);
    for (const Room& room : list) {
        if (!usesRoomTemperature(room)) {
            continue;
        }
        const float t = frozen_[room.id];
        double sum = 0.0;
        for (const CellPos& c : rooms_.cellsOf(room)) {
            const Roof roof = map_.roof(c);
            if (map_.floorAbove(c)) {
                // An upper floor is a thin roof between this room and what is above it.
                const float above = temperatureThroughFloor(CellPos{c.x, c.y, c.level + 1});
                if (above != kTempNone) {
                    sum += numbers_.roofThin * (above - t);
                }
            } else if (roof == Roof::Thin) {
                sum += numbers_.roofThin * (outdoor_ - t);
            } else if (roof == Roof::Thick) {
                sum += numbers_.roofThick * (ground_ - t);
            }
            if (c.level > 0) {
                // And the floor under an upper room, the same way from this side.
                const float below = temperatureThroughFloor(CellPos{c.x, c.y, c.level - 1});
                if (below != kTempNone) {
                    sum += numbers_.roofThin * (below - t);
                }
            }
            for (const auto& side : kTempSides) {
                const CellPos n{c.x + side[0], c.y + side[1], c.level};
                if (!map_.inBounds(n)) {
                    sum += numbers_.wall * (outdoor_ - t);
                    continue;
                }
                if (map_.isDoor(n)) {
                    const Entity door = map_.buildingAt(n);
                    const Door* state = door != kNoEntity ? reg.try_get<Door>(door) : nullptr;
                    const float g = state != nullptr && state->open ? numbers_.doorOpen : numbers_.doorClosed;
                    sum += g * (temperatureBeyond(CellPos{n.x + side[0], n.y + side[1], n.level}) - t);
                } else if (map_.terrain(n) == Terrain::Rock) {
                    sum += numbers_.rock * (ground_ - t);
                } else if (map_.passage(n) == Passage::Blocked) {
                    const Entity building = map_.buildingAt(n);
                    if (building == kNoEntity) {
                        continue;
                    }
                    const SourceDef& s = sourceDefs_[reg.get<Thing>(building).def.value];
                    if (s.isWall) {
                        sum += (s.isVent || things_.holed(building) ? numbers_.vent : numbers_.wall) *
                               (temperatureBeyond(CellPos{n.x + side[0], n.y + side[1], n.level}) - t);
                    }
                }
            }
        }
        flow_[room.id] = static_cast<float>(sum * static_cast<double>(hours) / static_cast<double>(room.cellCount));
    }

    // Then the heaters, coolers and campfires, in entity order, each held by its own limit.
    std::vector<float> now = frozen_;
    for (const Room& room : list) {
        if (usesRoomTemperature(room)) {
            now[room.id] += flow_[room.id];
        }
    }
    working_.clear();
    const double perInterval = kTempEnergyPerGameSecond * static_cast<double>(numbers_.intervalSeconds);
    for (const Entity source : sources_) {
        if (running_ && !running_(source)) {
            continue;
        }
        const SourceDef& s = sourceDefs_[reg.get<Thing>(source).def.value];
        const auto target = thermostats_.find(source);
        const float limit = target != thermostats_.end() ? target->second : (s.heatPerSecond > 0.0f ? s.maxTemp : s.minTemp);
        float heat = s.heatPerSecond;  // this interval's heat per second into the room it works on
        RoomId id = kNoRoom;
        RoomId exhaust = kNoRoom;      // in-wall pushers: the room behind, which takes the heat taken out
        if (s.inWall) {
            // RimWorld's Building_Cooler.TickRare: both sides must be open; the efficiency falls with how hot the
            // hot side is, relative to the cold side or to 40 degrees, whichever is more.
            CellPos cold;
            CellPos hot;
            if (sidesOf(source, cold, hot) && map_.inBounds(cold) && map_.inBounds(hot) &&
                map_.passage(cold) != Passage::Blocked && map_.passage(hot) != Passage::Blocked &&
                map_.terrain(cold) != Terrain::Rock && map_.terrain(hot) != Terrain::Rock && companionWorks(s, hot)) {
                id = rooms_.roomAt(cold);
                if (id != kNoRoom && usesRoomTemperature(list[id])) {
                    const float hotT = temperatureBeyond(hot);
                    const float coldT = frozen_[id];
                    const float span = std::max(hotT - coldT, hotT - s.efficiencyHotStartC);
                    heat = s.heatPerSecond * std::max(0.0f, 1.0f - span / s.efficiencySpanC);
                    const RoomId behind = rooms_.roomAt(hot);
                    exhaust = behind != kNoRoom && usesRoomTemperature(list[behind]) ? behind : kNoRoom;
                }
            }
        } else {
            id = roomOfSource(source);
        }
        bool changed = false;
        float taken = 0.0f;  // degrees the room it works on moved this interval
        if (id != kNoRoom && usesRoomTemperature(list[id])) {
            float& t = now[id];
            const float before = t;
            const float dt = static_cast<float>(static_cast<double>(heat) * perInterval / static_cast<double>(list[id].cellCount));
            if (heat > 0.0f) {
                if (!s.hasMax) {
                    t += dt;
                } else if (t < limit) {
                    t = std::min(limit, t + dt);
                }
            } else if (heat < 0.0f) {
                if (!s.hasMin) {
                    t += dt;
                } else if (t > limit) {
                    t = std::max(limit, t + dt);
                }
            }
            changed = t != before;
            taken = before - t;
        }  // else: heat pushed outdoors is lost
        if (changed) {
            working_.push_back(source);
            if (exhaust != kNoRoom) {
                // The heat taken out of the cold side, and a quarter more, goes into the room behind; outdoors it is
                // lost. RimWorld pushes the cooler's whole output whenever it cools at all; ours pushes what was really
                // taken out (ours: with our slower walls the whole output boiled a room behind a cooler holding its target).
                now[exhaust] += static_cast<float>(static_cast<double>(taken) * static_cast<double>(list[id].cellCount) *
                                                   static_cast<double>(s.exhaustFactor) / static_cast<double>(list[exhaust].cellCount));
            }
        }
        if (s.lowPowerFactor > 0.0f && drawFactor_) {
            drawFactor_(source, changed ? 1.0 : static_cast<double>(s.lowPowerFactor));
        }
    }
    roomTemp_ = std::move(now);
    storeCells();
}

bool TemperatureSystem::working(Entity building) const {
    return std::binary_search(working_.begin(), working_.end(), building);
}

bool TemperatureSystem::companionWorks(const SourceDef& s, CellPos hot) const {
    if (!s.companion.valid()) {
        return true;
    }
    const Entity unit = map_.buildingAt(hot);
    const entt::registry& reg = things_.registry();
    return unit != kNoEntity && reg.valid(unit) && reg.get<Thing>(unit).def == s.companion && !things_.holed(unit);
}

bool TemperatureSystem::sidesOf(Entity building, CellPos& cold, CellPos& hot) const {
    const entt::registry& reg = things_.registry();
    if (!reg.valid(building)) {
        return false;
    }
    const Thing* thing = reg.try_get<Thing>(building);
    const Footprint* footprint = reg.try_get<Footprint>(building);
    if (thing == nullptr || footprint == nullptr || thing->def.value >= sourceDefs_.size() || !sourceDefs_[thing->def.value].inWall) {
        return false;
    }
    const CellRect rect = footprint->rect();
    int dx = 0;
    int dy = 0;
    switch (footprint->rotation) {
        case Rot4::North: dy = 1; break;
        case Rot4::East: dx = 1; break;
        case Rot4::South: dy = -1; break;
        case Rot4::West: dx = -1; break;
    }
    cold = CellPos{rect.minX + dx, rect.minY + dy, rect.level};
    hot = CellPos{rect.minX - dx, rect.minY - dy, rect.level};
    if (sourceDefs_[thing->def.value].exhaustFront) {
        std::swap(cold, hot);
    }
    return true;
}

// The enclosed room a heat source is in: the room of one of its cells, else of a cell next to it.
RoomId TemperatureSystem::roomOfSource(Entity source) {
    const entt::registry& reg = things_.registry();
    const Footprint* footprint = reg.try_get<Footprint>(source);
    if (footprint == nullptr) {
        return kNoRoom;
    }
    const CellRect rect = footprint->rect();
    for (int y = rect.minY - 1; y <= rect.minY + rect.sizeY; ++y) {
        for (int x = rect.minX - 1; x <= rect.minX + rect.sizeX; ++x) {
            const bool corner = (x < rect.minX || x >= rect.minX + rect.sizeX) && (y < rect.minY || y >= rect.minY + rect.sizeY);
            const CellPos c{x, y, rect.level};
            if (corner || !map_.inBounds(c)) {
                continue;
            }
            const RoomId id = rooms_.roomAt(c);
            if (id != kNoRoom) {
                return id;
            }
        }
    }
    return kNoRoom;
}

// ---- Pawns ----------------------------------------------------------------------------------------

void TemperatureSystem::exposePawns(int64_t now) {
    if (!hypothermia_.valid() && !heatstroke_.valid() && !frostbite_.valid()) {
        return;
    }
    entt::registry& reg = things_.registry();
    std::vector<Entity> pawns;
    for (const auto [entity, thing, health, pos] : reg.view<const Thing, const Health, const Position>().each()) {
        if (thing.category == ThingCategory::Pawn && !health.dead) {
            pawns.push_back(entity);
        }
    }
    std::sort(pawns.begin(), pawns.end());
    const float days = static_cast<float>(numbers_.intervalSeconds) / static_cast<float>(kSecondsPerDay);
    const float hours = static_cast<float>(numbers_.intervalSeconds) / static_cast<float>(kSecondsPerHour);
    for (const Entity pawn : pawns) {
        float min = 0.0f;
        float max = 0.0f;
        if (!comfortRange(pawn, min, max) || !health_.tracks(pawn)) {
            continue;
        }
        const float ambient = ambientOf(pawn);
        const float safeMin = min - numbers_.safeMarginC;
        const float safeMax = max + numbers_.safeMarginC;
        // An Impid's thermal resistance: heat and cold injuries build up 90% slower (docs/design/races.md).
        const PawnGenes* genes = reg.try_get<PawnGenes>(pawn);
        const float thermal = genes != nullptr ? genes->effects.thermalDamage : 1.0f;
        if (hypothermia_.valid()) {
            const float before = health_.environmentSeverity(pawn, hypothermia_);
            if (ambient < safeMin) {
                health_.setEnvironmentSeverity(pawn, hypothermia_, before + (safeMin - ambient) * coldPerDay_ * days * thermal);
            } else if (before > 0.0f) {
                health_.setEnvironmentSeverity(pawn, hypothermia_, before - coldRecoverPerDay_ * days);
            }
        }
        if (heatstroke_.valid()) {
            const float before = health_.environmentSeverity(pawn, heatstroke_);
            if (ambient > safeMax) {
                health_.setEnvironmentSeverity(pawn, heatstroke_, before + (ambient - safeMax) * hotPerDay_ * days * thermal);
            } else if (before > 0.0f) {
                health_.setEnvironmentSeverity(pawn, heatstroke_, before - hotRecoverPerDay_ * days);
            }
        }
        if (frostbite_.valid() && ambient < frostbiteBelow_ && health_.partsOfDef(reg.get<Thing>(pawn).def, "Finger").size() > 0) {
            Rng rng(splitMix64(seed_ ^ 0x66726F7374ULL ^ (static_cast<uint64_t>(entt::to_integral(pawn)) * 0x9E3779B97F4A7C15ULL) ^
                               static_cast<uint64_t>(now)));
            if (rng.unit() < frostbiteChancePerHour_ * hours) {
                std::vector<int> parts = health_.partsOfDef(reg.get<Thing>(pawn).def, "Finger");
                const std::vector<int> toes = health_.partsOfDef(reg.get<Thing>(pawn).def, "Toe");
                parts.insert(parts.end(), toes.begin(), toes.end());
                health_.addInjury(pawn, parts[rng.below(static_cast<uint32_t>(parts.size()))], frostbite_,
                                  numbers_.frostbiteSeverity);
            }
        }
    }
}

// ---- Saving ---------------------------------------------------------------------------------------

std::vector<RoomTemperature> TemperatureSystem::roomTemperatures() {
    syncRooms();
    std::vector<RoomTemperature> out;
    for (const Room& room : rooms_.rooms()) {
        if (usesRoomTemperature(room)) {
            out.push_back(RoomTemperature{room.anchor, roomTemp_[room.id]});
        }
    }
    std::sort(out.begin(), out.end(), [&](const RoomTemperature& a, const RoomTemperature& b) {
        return a.anchor.level != b.anchor.level ? a.anchor.level < b.anchor.level : map_.index(a.anchor) < map_.index(b.anchor);
    });
    return out;
}

void TemperatureSystem::restore(const std::vector<RoomTemperature>& temperatures) {
    syncRooms();
    std::fill(roomTemp_.begin(), roomTemp_.end(), outdoor_);
    for (const RoomTemperature& saved : temperatures) {
        if (!map_.inBounds(saved.anchor)) {
            continue;
        }
        const RoomId id = rooms_.roomAt(saved.anchor);
        if (id != kNoRoom && usesRoomTemperature(rooms_.room(id))) {
            roomTemp_[id] = saved.celsius;
        }
    }
    storeCells();
}

bool TemperatureSystem::setThermostat(Entity building, float celsius, std::string* error) {
    const entt::registry& reg = things_.registry();
    const Thing* thing = things_.exists(building) ? reg.try_get<Thing>(building) : nullptr;
    if (thing == nullptr || thing->def.value >= sourceDefs_.size() || !sourceDefs_[thing->def.value].adjustable ||
        !reg.all_of<Footprint>(building)) {
        if (error != nullptr) {
            *error = "that has no thermostat";
        }
        return false;
    }
    if (!std::isfinite(celsius) || celsius < numbers_.thermostatMinC || celsius > numbers_.thermostatMaxC) {
        if (error != nullptr) {
            *error = "that temperature is outside what a thermostat can be set to";
        }
        return false;
    }
    thermostats_[building] = celsius;
    return true;
}

void TemperatureSystem::clearThermostat(Entity building) { thermostats_.erase(building); }

bool TemperatureSystem::hasThermostat(Entity building) const { return thermostats_.count(building) != 0; }

float TemperatureSystem::thermostat(Entity building) const {
    const auto it = thermostats_.find(building);
    if (it != thermostats_.end()) {
        return it->second;
    }
    const Thing* thing = things_.exists(building) ? things_.registry().try_get<Thing>(building) : nullptr;
    if (thing == nullptr || thing->def.value >= sourceDefs_.size()) {
        return 0.0f;
    }
    const SourceDef& s = sourceDefs_[thing->def.value];
    return s.heatPerSecond > 0.0f ? s.maxTemp : s.minTemp;
}

std::vector<Thermostat> TemperatureSystem::thermostats() const {
    std::vector<Thermostat> out;
    for (const auto& [building, celsius] : thermostats_) {
        if (things_.exists(building)) {
            out.push_back(Thermostat{building, celsius});
        }
    }
    return out;
}

void TemperatureSystem::restoreThermostats(const std::vector<Thermostat>& thermostats) {
    thermostats_.clear();
    for (const Thermostat& t : thermostats) {
        setThermostat(t.building, t.celsius);
    }
}

void TemperatureSystem::hashState(StateHasher& hasher) {
    // Only when some are set, so a game with none hashes as it did.
    if (!thermostats_.empty()) {
        hasher.add(static_cast<uint64_t>(thermostats_.size()));
        for (const auto& [building, celsius] : thermostats_) {
            hasher.add(static_cast<uint64_t>(entt::to_integral(building)));
            hasher.add(celsius);
        }
    }
    const std::vector<RoomTemperature> temperatures = roomTemperatures();
    hasher.add(static_cast<uint64_t>(temperatures.size()));
    for (const RoomTemperature& t : temperatures) {
        hasher.add(t.anchor.x);
        hasher.add(t.anchor.y);
        if (t.anchor.level != 0) {
            hasher.add(t.anchor.level);
        }
        hasher.add(t.celsius);
    }
}

}  // namespace colony
