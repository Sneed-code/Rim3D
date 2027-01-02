#include "ColonySim/Rooms.h"

#include "ColonySim/Defs.h"
#include "ColonySim/Needs.h"
#include "ColonySim/Random.h"
#include "ColonySim/Things.h"

#include <algorithm>
#include <climits>
#include <cstdlib>
#include <cmath>
#include <iterator>
#include <string>

namespace colony {

namespace {

// Names are prefixed because Unreal's unity builds merge .cpp files together.

RoomRole roomsRoleFromName(const std::string& name) {
    for (const RoomRole role : {RoomRole::Bedroom, RoomRole::Barracks, RoomRole::Kitchen, RoomRole::DiningRoom}) {
        if (name == roomRoleName(role)) {
            return role;
        }
    }
    return RoomRole::None;
}

std::vector<RoomNumbers::RoleRule> roomsDefaultRoles() {
    RoomNumbers::RoleRule barracks;
    barracks.role = RoomRole::Barracks;
    barracks.minBeds = 2;
    RoomNumbers::RoleRule bedroom;
    bedroom.role = RoomRole::Bedroom;
    bedroom.minBeds = 1;
    RoomNumbers::RoleRule kitchen;
    kitchen.role = RoomRole::Kitchen;
    kitchen.minStoves = 1;
    RoomNumbers::RoleRule dining;
    dining.role = RoomRole::DiningRoom;
    dining.minTables = 1;
    return {barracks, bedroom, kitchen, dining};
}

constexpr int kRoomsNeighbours[8][2] = {{1, 0}, {-1, 0}, {0, 1}, {0, -1}, {1, 1}, {1, -1}, {-1, 1}, {-1, -1}};

}  // namespace

const char* roomRoleName(RoomRole role) {
    switch (role) {
        case RoomRole::None: return "None";
        case RoomRole::Bedroom: return "Bedroom";
        case RoomRole::Barracks: return "Barracks";
        case RoomRole::Kitchen: return "Kitchen";
        case RoomRole::DiningRoom: return "DiningRoom";
    }
    return "?";
}

RoomNumbers RoomNumbers::read(const DefDatabase& defs) {
    RoomNumbers n;
    n.roles = roomsDefaultRoles();
    const Def* def = defs.find("Rules", "RoomRules");
    if (def == nullptr) {
        return n;
    }
    n.roofSupportRadius = static_cast<float>(def->number("roofSupportRadius", n.roofSupportRadius));
    n.ceilingSupportCells = static_cast<int>(def->number("ceilingSupportCells", n.ceilingSupportCells));
    n.structureSpanCells = std::max(0, static_cast<int>(def->number("structureSpanCells", n.structureSpanCells)));
    n.hugeRoomCells = std::max(1, static_cast<int>(def->integer("hugeRoomCells", n.hugeRoomCells)));
    n.roofWork = std::max(1.0, def->number("roofWork", n.roofWork));
    n.roofCellsPerBuild = std::max(1, static_cast<int>(def->integer("roofCellsPerBuild", n.roofCellsPerBuild)));
    if (def->count("roleOrder") > 0) {
        n.roles.clear();
        for (size_t i = 0; i < def->count("roleOrder"); ++i) {
            const std::string name = def->textAt("roleOrder", i);
            RoleRule rule;
            rule.role = roomsRoleFromName(name);
            if (rule.role == RoomRole::None) {
                continue;
            }
            const std::string base = "roles." + name + ".";
            rule.minBeds = static_cast<int>(def->integer((base + "minBeds").c_str(), 0));
            rule.minTables = static_cast<int>(def->integer((base + "minTables").c_str(), 0));
            rule.minChairs = static_cast<int>(def->integer((base + "minChairs").c_str(), 0));
            rule.minStoves = static_cast<int>(def->integer((base + "minStoves").c_str(), 0));
            n.roles.push_back(rule);
        }
    }
    return n;
}

Rooms::Rooms(Map& map, Things& things, const DefDatabase& defs)
    : map_(map), things_(things), numbers_(RoomNumbers::read(defs)) {
    isBed_.assign(defs.size(), 0);
    isTable_.assign(defs.size(), 0);
    isChair_.assign(defs.size(), 0);
    isStove_.assign(defs.size(), 0);
    holdsRoof_.assign(defs.size(), 0);
    ceilingReach_.assign(defs.size(), 0);
    farthestReach_ = std::clamp(numbers_.ceilingSupportCells, 0, 32);
    for (uint32_t i = 0; i < defs.size(); ++i) {
        const Def& d = defs.get(DefId{i});
        if (d.kind() != "Things" || d.text("category") != "Building") {
            continue;
        }
        isBed_[i] = d.flag("building.bed") ? 1 : 0;
        isTable_[i] = d.flag("building.isTable") ? 1 : 0;
        isChair_[i] = d.flag("building.isSittable") ? 1 : 0;
        isStove_[i] = d.flag("building.isStove") ? 1 : 0;
        holdsRoof_[i] = d.flag("building.holdsRoof") ? 1 : 0;
        if (holdsRoof_[i] != 0) {
            const int own = static_cast<int>(d.number("building.ceilingReach", numbers_.ceilingSupportCells));
            ceilingReach_[i] = static_cast<uint8_t>(std::clamp(own, 0, 32));
            farthestReach_ = std::max(farthestReach_, static_cast<int>(ceilingReach_[i]));
        }
    }
    const int reach = static_cast<int>(std::floor(numbers_.roofSupportRadius));
    const float r2 = numbers_.roofSupportRadius * numbers_.roofSupportRadius;
    for (int dy = -reach; dy <= reach; ++dy) {
        for (int dx = -reach; dx <= reach; ++dx) {
            if ((dx != 0 || dy != 0) && static_cast<float>(dx * dx + dy * dy) <= r2) {
                supportOffsets_.emplace_back(dx, dy);
            }
        }
    }
    std::sort(supportOffsets_.begin(), supportOffsets_.end(), [](const auto& a, const auto& b) {
        const int da = a.first * a.first + a.second * a.second;
        const int db = b.first * b.first + b.second * b.second;
        return da != db ? da < db : (a.second != b.second ? a.second < b.second : a.first < b.first);
    });
}

void Rooms::update() {
    Regions& regions = map_.regions();
    regions.update();
    const uint64_t regionChanges = regions.changeCount();
    const uint64_t buildingChanges = map_.buildingChanges();
    if (built_ && regionChanges == regionChanges_ && buildingChanges == buildingChanges_ && !ownersChanged_) {
        return;
    }
    ownersChanged_ = false;
    const bool structural = !built_ || regionChanges != regionChanges_;
    built_ = true;
    regionChanges_ = regionChanges;
    buildingChanges_ = buildingChanges;
    if (structural) {
        rebuild();
    } else {
        scanContents();
    }
}

void Rooms::rebuild() {
    ++rebuilds_;
    const Regions& regions = map_.regions();
    const size_t limit = regions.idLimit();
    rooms_.clear();
    roomOfRegion_.assign(limit, kNoRoom);
    roomRegions_.clear();
    firstRegion_.clear();
    cells_.clear();

    // Rooms: regions joined across every border that is not a door.
    for (RegionId id = 0; id < limit; ++id) {
        const Region& start = regions.region(id);
        if (!start.alive || start.kind != RegionKind::Normal || roomOfRegion_[id] != kNoRoom) {
            continue;
        }
        Room room;
        room.id = static_cast<RoomId>(rooms_.size());
        const size_t first = roomRegions_.size();
        firstRegion_.push_back(static_cast<uint32_t>(first));
        roomRegions_.push_back(id);
        roomOfRegion_[id] = room.id;
        int minX = start.bounds.minX, minY = start.bounds.minY;
        int maxX = minX + start.bounds.sizeX - 1, maxY = minY + start.bounds.sizeY - 1;
        room.anchor = start.anchor;
        room.bounds.level = start.bounds.level;
        for (size_t head = first; head < roomRegions_.size(); ++head) {
            const Region& r = regions.region(roomRegions_[head]);
            room.cellCount += r.cellCount;
            ++room.regionCount;
            // Joined over stairs, a room is its lowest storey's, whichever of them was numbered first.
            if (r.bounds.level < Map::kLevels && room.bounds.level < Map::kLevels) {
                room.bounds.level = std::min(room.bounds.level, r.bounds.level);
            }
            minX = std::min(minX, r.bounds.minX);
            minY = std::min(minY, r.bounds.minY);
            maxX = std::max(maxX, r.bounds.minX + r.bounds.sizeX - 1);
            maxY = std::max(maxY, r.bounds.minY + r.bounds.sizeY - 1);
            if (r.anchor.y < room.anchor.y || (r.anchor.y == room.anchor.y && r.anchor.x < room.anchor.x) ||
                (r.anchor.y == room.anchor.y && r.anchor.x == room.anchor.x && r.anchor.level < room.anchor.level)) {
                room.anchor = r.anchor;
            }
            for (const RegionLink& link : r.links) {
                if (regions.region(link.other).kind == RegionKind::Normal && roomOfRegion_[link.other] == kNoRoom) {
                    roomOfRegion_[link.other] = room.id;
                    roomRegions_.push_back(link.other);
                }
            }
        }
        room.bounds = CellRect{minX, minY, maxX - minX + 1, maxY - minY + 1, room.bounds.level};
        room.touchesEdge = minX == 0 || minY == 0 || maxX == map_.width() - 1 || maxY == map_.height() - 1;
        room.huge = room.cellCount > numbers_.hugeRoomCells;
        rooms_.push_back(room);
    }
    firstRegion_.push_back(static_cast<uint32_t>(roomRegions_.size()));

    // The cells of the rooms that can be roofed.
    for (Room& room : rooms_) {
        if (!room.enclosed()) {
            continue;
        }
        room.firstCell = static_cast<uint32_t>(cells_.size());
        for (uint32_t k = firstRegion_[room.id]; k < firstRegion_[room.id + 1]; ++k) {
            const RegionId rid = roomRegions_[k];
            const CellRect& b = regions.region(rid).bounds;
            for (int y = b.minY; y < b.minY + b.sizeY; ++y) {
                for (int x = b.minX; x < b.minX + b.sizeX; ++x) {
                    const CellPos c{x, y, b.level};
                    if (regions.regionAtNow(c) == rid) {
                        cells_.push_back(c);
                    }
                }
            }
        }
        room.listedCells = static_cast<uint32_t>(cells_.size()) - room.firstCell;
        if (room.bounds.level == Map::kDeepLevel) {
            room.openToAir = true;  // the insect lair: never a room to roof
        } else if (room.bounds.level == Map::kSkyLevel) {
            // On a floating rock: a glade shut in by trees, or by lumps of ore alone, is no room.
            bool built = false;
            for (const CellPos& c : cellsOf(room)) {
                for (const auto& n : kRoomsNeighbours) {
                    const CellPos side{c.x + n[0], c.y + n[1], c.level};
                    if ((n[0] != 0 && n[1] != 0) || !map_.inBounds(side)) {
                        continue;
                    }
                    built = built || (map_.buildingAt(side) != kNoEntity && roofHolderAt(side));
                    room.openToAir = room.openToAir || (map_.passage(side) == Passage::Blocked && map_.buildingAt(side) == kNoEntity);
                }
            }
            room.openToAir = room.openToAir || !built;
        }
        if (room.bounds.level > 0) {
            // An upper room that reaches the edge of its floor is open to the air, unless a wall stands on the wall below there.
            for (const CellPos& c : cellsOf(room)) {
                for (const auto& n : kRoomsNeighbours) {
                    const CellPos side{c.x + n[0], c.y + n[1], c.level};
                    if ((n[0] == 0 || n[1] == 0) && map_.inBounds(side) && map_.terrain(side) == Terrain::Air && !map_.stairwell(side) && !roofHolderAt(side)) {
                        room.openToAir = true;
                    }
                }
            }
            if (room.openToAir) {
                cells_.resize(room.firstCell);
                room.listedCells = 0;
            }
        }
    }

    roof();
    scanContents();
    levelRooms();
}

// An enclosed, roofed room on the ground is levelled to the base its walls stand on (the base most of
// them share), with the furniture that stands in it, so its floor is flat (docs/design/levelling.md).
void Rooms::levelRooms() {
    std::vector<CellPos> cells;
    std::vector<float> bases;
    for (const Room& room : rooms_) {
        if (room.bounds.level == Map::kSkyLevel && !room.outdoors()) {
            // On a floating rock nothing is dug: the floor is filled up to the walls' height, and the walls with it if the
            // rock stands higher inside.
            float base = std::nanf("");
            cells.clear();
            for (const CellPos& c : cellsOf(room)) {
                for (int dy = -1; dy <= 1; ++dy) {
                    for (int dx = -1; dx <= 1; ++dx) {
                        const CellPos side{c.x + dx, c.y + dy, c.level};
                        if (map_.inBounds(side) && ((dx == 0 && dy == 0) || map_.buildingAt(side) != kNoEntity)) {
                            cells.push_back(side);
                            base = std::fmax(base, std::fmax(map_.skyBase(side), map_.skyCellTop(side)));
                        }
                    }
                }
            }
            base = std::ceil(base * 100.0f - 0.01f) * 0.01f;
            if (std::any_of(cells.begin(), cells.end(), [&](const CellPos& c) { return !(std::fabs(map_.skyBase(c) - base) < 0.005f); })) {
                map_.fillSky(cells, base);
            }
            continue;
        }
        if (room.bounds.level != 0 || room.outdoors()) {
            continue;
        }
        cells.clear();
        bases.clear();
        const RoomId id = room.id;
        for (const CellPos& c : cellsOf(room)) {
            cells.push_back(c);
            for (const auto& n : kRoomsNeighbours) {
                const CellPos side{c.x + n[0], c.y + n[1], 0};
                if (!map_.inBounds(side)) {
                    continue;
                }
                const Entity building = map_.buildingAt(side);
                if (building == kNoEntity) {
                    continue;
                }
                const RegionId region = map_.regions().regionAtNow(side);
                const RoomId other = region != kNoRegion && region < roomOfRegion_.size() ? roomOfRegion_[region] : kNoRoom;
                if (other == id) {
                    continue;
                }
                if (holdsRoof_[things_.registry().get<Thing>(building).def.value] != 0 || other != kNoRoom) {
                    if (map_.levelled(side)) {
                        bases.push_back(map_.levelBase(side));
                    }
                } else {
                    cells.push_back(side);  // furniture that blocks walking stands in no region but is in the room
                }
            }
        }
        if (bases.empty()) {
            continue;  // walled by rock only: a cave keeps its ground
        }
        std::sort(bases.begin(), bases.end());
        float base = bases[0];
        size_t bestRun = 0;
        for (size_t i = 0; i < bases.size();) {
            size_t j = i;
            while (j < bases.size() && bases[j] == bases[i]) {
                ++j;
            }
            if (j - i > bestRun) {
                bestRun = j - i;
                base = bases[i];
            }
            i = j;
        }
        std::sort(cells.begin(), cells.end(), [](const CellPos& a, const CellPos& b) { return a.y != b.y ? a.y < b.y : a.x < b.x; });
        cells.erase(std::unique(cells.begin(), cells.end(), [](const CellPos& a, const CellPos& b) { return a.x == b.x && a.y == b.y; }), cells.end());
        map_.planCells(cells, base);  // dug by pawns (docs/design/earthworks.md)
    }
}

RoomId Rooms::roomAtLast(CellPos c) const {
    if (!map_.inBounds(c)) {
        return kNoRoom;
    }
    const RegionId region = map_.regions().regionAtNow(c);
    return region != kNoRegion && region < roomOfRegion_.size() && roomOfRegion_[region] < rooms_.size() ? roomOfRegion_[region] : kNoRoom;
}

bool Rooms::roofHolderAt(CellPos c) const {
    if (map_.terrain(c) == Terrain::Rock) {
        return true;
    }
    const Entity building = map_.buildingAt(c);
    return building != kNoEntity && holdsRoof_[things_.registry().get<Thing>(building).def.value] != 0;
}

bool Rooms::roofSupported(CellPos c) const {
    if (!map_.inBounds(c)) {
        return false;
    }
    if (hull_ || roofHolderAt(c)) {
        return true;
    }
    for (const auto& [dx, dy] : supportOffsets_) {
        const CellPos n{c.x + dx, c.y + dy, c.level};
        if (map_.inBounds(n) && roofHolderAt(n)) {
            return true;
        }
    }
    return false;
}

bool Rooms::ceilingSupported(CellPos below, const std::function<DefId(CellPos)>* plannedHolderAt) const {
    if (!map_.inBounds(below)) {
        return false;
    }
    const int common = std::clamp(numbers_.ceilingSupportCells, 0, 32);
    // Whether the holder at `n`, `far` cells off, carries a ceiling here.
    const auto holds = [&](CellPos n, int far) {
            // A holder hanging off others reaches that much less far (structure-support.md); a planned one counts as
            // standing on its own (it waits to be built until it would).
        if (roofHolderAt(n)) {
            const Entity building = map_.buildingAt(n);
            const int reach = map_.terrain(n) == Terrain::Rock || building == kNoEntity
                                  ? common
                                  : static_cast<int>(ceilingReach_[things_.registry().get<Thing>(building).def.value]);
            if (far > reach) {
                return false;
            }
            const int span = holderSpan(n);
            return span <= numbers_.structureSpanCells && far <= reach - span;
        }
        if (plannedHolderAt == nullptr) {
            return false;
        }
        const DefId planned = (*plannedHolderAt)(n);
        return planned.valid() && planned.value < ceilingReach_.size() && far <= static_cast<int>(ceilingReach_[planned.value]);
    };
    // Outwards ring by ring: most ceilings are held by a wall close by.
    for (int far = 0; far <= farthestReach_; ++far) {
        for (int dy = -far; dy <= far; ++dy) {
            const int step = std::abs(dy) == far || far == 0 ? 1 : 2 * far;
            for (int dx = -far; dx <= far; dx += step) {
                const CellPos n{below.x + dx, below.y + dy, below.level};
                if (map_.inBounds(n) && holds(n, far)) {
                    return true;
                }
            }
        }
    }
    return false;
}

namespace {

uint64_t roomsSpanKey(CellPos c) {
    return (static_cast<uint64_t>(static_cast<uint32_t>(c.level)) << 48) | (static_cast<uint64_t>(static_cast<uint32_t>(c.y)) << 24) |
           static_cast<uint64_t>(static_cast<uint32_t>(c.x));
}

}  // namespace

// Holders upstairs, level by level from the bottom: one over a held holder carries straight down (span of the one
// below); the rest hang off their level's held ones, one more per cell along a 4-way chain of holders.
void Rooms::refreshSpans() const {
    const uint64_t stamp = map_.buildingChanges() * 0x9E3779B97F4A7C15ull ^ map_.upperFloorChanges() * 0xC2B2AE3D27D4EB4Full ^
                           map_.rockChanges();
    if (stamp == spanStamp_) {
        return;
    }
    spanStamp_ = stamp;
    spans_.clear();
    std::vector<CellPos> holders;
    for (const CellPos& c : map_.upperBuildingCells()) {  // by level, then row: lower levels done first
        if (roofHolderAt(c)) {
            holders.push_back(c);
        }
    }
    const auto find = [this](CellPos c) {
        const uint64_t key = roomsSpanKey(c);
        const auto it = std::lower_bound(spans_.begin(), spans_.end(), std::make_pair(key, INT32_MIN));
        return it != spans_.end() && it->first == key ? it->second : kNoSpan;
    };
    size_t begin = 0;
    while (begin < holders.size()) {
        const int level = holders[begin].level;
        size_t end = begin;
        while (end < holders.size() && holders[end].level == level) {
            ++end;
        }
        // Spans on this level, by key; then Dijkstra with unit steps (a bucket queue by span).
        std::vector<std::pair<uint64_t, int>> here;
        here.reserve(end - begin);
        for (size_t i = begin; i < end; ++i) {
            const CellPos c = holders[i];
            const CellPos under{c.x, c.y, c.level - 1};
            int span = kNoSpan;
            if (roofHolderAt(under)) {
                span = under.level == 0 ? 0 : find(under);
                if (span > numbers_.structureSpanCells) {
                    span = kNoSpan;  // standing on one that is falling
                }
            }
            here.emplace_back(roomsSpanKey(c), span);
        }
        std::sort(here.begin(), here.end());
        const auto at = [&here](CellPos c) -> int* {
            const uint64_t key = roomsSpanKey(c);
            const auto it = std::lower_bound(here.begin(), here.end(), std::make_pair(key, INT32_MIN));
            return it != here.end() && it->first == key ? &it->second : nullptr;
        };
        const int limit = numbers_.structureSpanCells + 1;  // nothing past this matters: it falls
        std::vector<std::vector<CellPos>> buckets(static_cast<size_t>(limit) + 1);
        for (size_t i = begin; i < end; ++i) {
            const int span = *at(holders[i]);
            if (span <= limit) {
                buckets[static_cast<size_t>(span)].push_back(holders[i]);
            }
        }
        for (int span = 0; span < limit; ++span) {
            for (size_t k = 0; k < buckets[static_cast<size_t>(span)].size(); ++k) {
                const CellPos c = buckets[static_cast<size_t>(span)][k];
                if (*at(c) != span) {
                    continue;  // reached more cheaply since
                }
                constexpr int kDx[4] = {1, -1, 0, 0};
                constexpr int kDy[4] = {0, 0, 1, -1};
                for (int d = 0; d < 4; ++d) {
                    int* next = at(CellPos{c.x + kDx[d], c.y + kDy[d], c.level});
                    if (next != nullptr && *next > span + 1) {
                        *next = span + 1;
                        buckets[static_cast<size_t>(span + 1)].push_back(CellPos{c.x + kDx[d], c.y + kDy[d], c.level});
                    }
                }
            }
        }
        for (auto& entry : here) {
            if (entry.second > numbers_.structureSpanCells) {
                entry.second = kNoSpan;
            }
        }
        spans_.insert(spans_.end(), here.begin(), here.end());
        std::sort(spans_.begin(), spans_.end());
        begin = end;
    }
}

int Rooms::holderSpan(CellPos c) const {
    if (!map_.inBounds(c) || !roofHolderAt(c)) {
        return kNoSpan;
    }
    if (c.level == 0) {
        return 0;
    }
    refreshSpans();
    const uint64_t key = roomsSpanKey(c);
    const auto it = std::lower_bound(spans_.begin(), spans_.end(), std::make_pair(key, INT32_MIN));
    return it != spans_.end() && it->first == key ? it->second : kNoSpan;
}

int Rooms::plannedSpan(CellPos c) const {
    if (!map_.inBounds(c)) {
        return kNoSpan;
    }
    if (c.level == 0) {
        return 0;
    }
    const CellPos under{c.x, c.y, c.level - 1};
    int best = kNoSpan;
    if (roofHolderAt(under)) {
        const int span = holderSpan(under);
        best = span <= numbers_.structureSpanCells ? span : kNoSpan;
    }
    constexpr int kDx[4] = {1, -1, 0, 0};
    constexpr int kDy[4] = {0, 0, 1, -1};
    for (int d = 0; d < 4; ++d) {
        const CellPos n{c.x + kDx[d], c.y + kDy[d], c.level};
        if (map_.inBounds(n) && roofHolderAt(n)) {
            const int span = holderSpan(n);
            if (span < numbers_.structureSpanCells) {
                best = std::min(best, span + 1);
            }
        }
    }
    return best;
}

std::vector<CellPos> Rooms::unsupportedStructures() const {
    std::vector<CellPos> out;
    for (const CellPos& c : map_.upperFloorCells()) {
        if (roofHolderAt(c) && holderSpan(c) > numbers_.structureSpanCells) {
            out.push_back(c);
        }
    }
    // A wall's upper storeys stand on no floor, only on the storey under them: with that gone they come down (left in the
    // air, a save of such a game could not be loaded).
    const size_t onFloors = out.size();
    for (const auto [building, thing, footprint, position] : things_.registry().view<const Thing, const Footprint, const Position>().each()) {
        (void)position;  // spawned ones only
        const CellPos c = footprint.origin;
        if (c.level > 0 && holdsRoof_[thing.def.value] != 0 && map_.buildingAt(c) == building && map_.terrain(c) == Terrain::Air) {
            if (!buildingFitsCell(map_, things_.defs().get(thing.def), c)) {
                out.push_back(c);
            }
        }
    }
    std::sort(out.begin() + static_cast<std::ptrdiff_t>(onFloors), out.end(), [](const CellPos& a, const CellPos& b) {
        return a.level != b.level ? a.level < b.level : (a.y != b.y ? a.y < b.y : a.x < b.x);
    });
    return out;
}

// A thin roof stays while a roof holder is in reach, whether or not the room is kept closed (RimWorld's). With
// nothing in reach any more it falls (M3): the cell is reported through takeUnsupportedRoofs for RoofCollapse.
// Enclosed rooms get a build-roof area over their cells and the walls round them (RimWorld's
// AutoBuildRoofAreaSetter), not over cells marked to stay open; pawns build the roof (roofWork). The first time,
// and with instant roofs, the roof goes up at once.
void Rooms::roof() {
    std::vector<CellPos> fresh;
    for (const CellPos& c : thinCells_) {
        Roof& slot = map_.roofSlot(c);
        if (slot != Roof::Thin) {
            continue;
        }
        if (map_.floorAbove(c)) {
            slot = Roof::None;  // its roof is the floor above now
        } else if (roofSupported(c)) {
            fresh.push_back(c);
        } else {
            slot = Roof::None;
            unsupported_.push_back(c);
        }
    }
    const bool instant = instantRoofs_ || !roofedOnce_;
    bool marked = false;
    const auto mark = [&](int x, int y, int level) {
        const CellPos c{x, y, level};
        if (roofMark(c) == RoofMark::Remove) {
            return false;  // the player keeps it open
        }
        if (roofMark(c) == RoofMark::None) {
            setRoofMark(c, RoofMark::Build, marked);
        }
        if (!instant) {
            return true;
        }
        Roof& slot = map_.roofSlot(c);
        if (slot != Roof::None || map_.floorAbove(c)) {
            return false;  // already roofed, or an upper floor is its roof
        }
        slot = Roof::Thin;
        fresh.push_back(c);
        return true;
    };
    for (const Room& room : rooms_) {
        if (!room.enclosed()) {
            continue;
        }
        for (const CellPos& c : cellsOf(room)) {
            if (map_.floorAbove(c)) {
                continue;  // its roof is the floor above
            }
            if ((instant && !roofSupported(c)) || roofMark(c) == RoofMark::Remove) {
                continue;
            }
            mark(c.x, c.y, c.level);
            // The walls, doors and furniture round a roofed cell are under the roof too.
            for (const auto& n : kRoomsNeighbours) {
                const int nx = c.x + n[0];
                const int ny = c.y + n[1];
                if (map_.inBounds(CellPos{nx, ny, c.level}) && map_.passage(CellPos{nx, ny, c.level}) != Passage::Open) {
                    mark(nx, ny, c.level);
                    // All of a big thing: the far cell of one that fills a corner touches no free cell.
                    const Entity stands = map_.buildingAt(CellPos{nx, ny, c.level});
                    const Footprint* print = stands != kNoEntity && !roofHolderAt(CellPos{nx, ny, c.level}) ? things_.registry().try_get<Footprint>(stands) : nullptr;
                    if (print == nullptr) {
                        continue;
                    }
                    const CellRect all = print->rect();
                    for (int py = all.minY; py < all.minY + all.sizeY; ++py) {
                        for (int px = all.minX; px < all.minX + all.sizeX; ++px) {
                            const CellPos under{px, py, c.level};
                            if (map_.inBounds(under) && map_.passage(under) != Passage::Open && !map_.floorAbove(under) && (!instant || roofSupported(under))) {
                                mark(px, py, c.level);
                            }
                        }
                    }
                }
            }
        }
    }
    if (marked) {
        ++roofAreaChanges_;
    }
    std::sort(fresh.begin(), fresh.end(), [&](const CellPos& a, const CellPos& b) {
        return a.level != b.level ? a.level < b.level : map_.index(a) < map_.index(b);
    });
    fresh.erase(std::unique(fresh.begin(), fresh.end(), [](const CellPos& a, const CellPos& b) {
                    return a.x == b.x && a.y == b.y && a.level == b.level;
                }),
                fresh.end());
    if (fresh != thinCells_) {
        ++roofChanges_;
        thinCells_ = std::move(fresh);
    }
    refreshRoofWork();
}

// ---- Roof areas ---------------------------------------------------------------------------------

uint64_t Rooms::roofKey(CellPos c) const {
    return static_cast<uint64_t>(c.level) * static_cast<uint64_t>(map_.width()) * static_cast<uint64_t>(map_.height()) +
           static_cast<uint64_t>(map_.index(c));
}

CellPos Rooms::cellOfRoofKey(uint64_t key) const {
    const uint64_t perLevel = static_cast<uint64_t>(map_.width()) * static_cast<uint64_t>(map_.height());
    return map_.cellAt(static_cast<int>(key % perLevel), static_cast<int>(key / perLevel));
}

RoofMark Rooms::roofMark(CellPos c) const {
    if (marks_.empty() || !map_.inBounds(c)) {
        return RoofMark::None;
    }
    const uint64_t key = roofKey(c);
    const auto it = std::lower_bound(marks_.begin(), marks_.end(), key, [](const auto& m, uint64_t k) { return m.first < k; });
    return it != marks_.end() && it->first == key ? it->second : RoofMark::None;
}

void Rooms::setRoofMark(CellPos c, RoofMark mark, bool& changed) {
    const uint64_t key = roofKey(c);
    const auto it = std::lower_bound(marks_.begin(), marks_.end(), key, [](const auto& m, uint64_t k) { return m.first < k; });
    const bool there = it != marks_.end() && it->first == key;
    if (mark == RoofMark::None) {
        if (there) {
            marks_.erase(it);
            changed = true;
        }
    } else if (!there) {
        marks_.insert(it, {key, mark});
        changed = true;
    } else if (it->second != mark) {
        it->second = mark;
        changed = true;
    }
}

int Rooms::paintRoofArea(CellRect rect, RoofMark mark) {
    int count = 0;
    for (int y = rect.minY; y < rect.minY + rect.sizeY; ++y) {
        for (int x = rect.minX; x < rect.minX + rect.sizeX; ++x) {
            const CellPos c{x, y, rect.level};
            if (!map_.inBounds(c)) {
                continue;
            }
            bool changed = false;
            setRoofMark(c, mark, changed);
            count += changed ? 1 : 0;
        }
    }
    if (count > 0) {
        ++roofAreaChanges_;
        refreshRoofWork();
    }
    return count;
}

bool Rooms::restoreRoofMarks(const std::vector<std::pair<uint64_t, RoofMark>>& marks) {
    const uint64_t perLevel = static_cast<uint64_t>(map_.width()) * static_cast<uint64_t>(map_.height());
    for (size_t i = 0; i < marks.size(); ++i) {
        if (marks[i].first >= perLevel * static_cast<uint64_t>(Map::kSkyLevel + 1) || marks[i].second == RoofMark::None ||
            (i > 0 && marks[i - 1].first >= marks[i].first)) {
            return false;
        }
    }
    marks_ = marks;
    ++roofAreaChanges_;
    refreshRoofWork();
    return true;
}

// A roof can go up over the cell now: open sky, held up by a holder in reach, and next to a holder or a roof
// (RimWorld's: a new roof joins one, or a wall).
bool Rooms::roofBuildable(CellPos c) const {
    if (!map_.inBounds(c) || map_.roof(c) != Roof::None || (c.level > 0 && map_.terrain(c) == Terrain::Air) || !roofSupported(c)) {
        return false;
    }
    if (roofHolderAt(c)) {
        return true;
    }
    for (const auto& n : kRoomsNeighbours) {
        const CellPos side{c.x + n[0], c.y + n[1], c.level};
        if (map_.inBounds(side) && (roofHolderAt(side) || map_.roof(side) != Roof::None)) {
            return true;
        }
    }
    return false;
}

void Rooms::refreshRoofWork() {
    roofWork_.clear();
    for (const auto& [key, mark] : marks_) {
        const CellPos c = cellOfRoofKey(key);
        if (mark == RoofMark::Build ? roofBuildable(c) : map_.roof(c) == Roof::Thin) {
            roofWork_.push_back(c);
        }
    }
}

bool Rooms::roofWorkWanted(CellPos c, bool& build) const {
    const RoofMark mark = roofMark(c);
    build = mark == RoofMark::Build;
    if (mark == RoofMark::None) {
        return false;
    }
    return build ? roofBuildable(c) : map_.roof(c) == Roof::Thin;
}

void Rooms::putThinRoof(CellPos c) {
    map_.roofSlot(c) = Roof::Thin;
    const auto less = [&](const CellPos& a, const CellPos& b) {
        return a.level != b.level ? a.level < b.level : map_.index(a) < map_.index(b);
    };
    thinCells_.insert(std::lower_bound(thinCells_.begin(), thinCells_.end(), c, less), c);
}

int Rooms::addThinRoofs(const std::vector<CellPos>& cells) {
    int count = 0;
    for (const CellPos& c : cells) {
        if (map_.inBounds(c) && map_.roof(c) == Roof::None && roofSupported(c)) {
            putThinRoof(c);
            ++count;
        }
    }
    if (count > 0) {
        ++roofChanges_;
    }
    return count;
}

int Rooms::affectRoof(CellPos c) {
    bool build = false;
    if (!roofWorkWanted(c, build)) {
        return 0;
    }
    int count = 0;
    if (build) {
        putThinRoof(c);
        ++count;
        // The marked cells round it go up with it (RimWorld roofs up to nine cells a build), nearest first.
        for (const auto& n : kRoomsNeighbours) {
            if (count >= numbers_.roofCellsPerBuild) {
                break;
            }
            const CellPos side{c.x + n[0], c.y + n[1], c.level};
            if (roofMark(side) == RoofMark::Build && roofBuildable(side)) {
                putThinRoof(side);
                ++count;
            }
        }
    } else {
        map_.roofSlot(c) = Roof::None;
        thinCells_.erase(std::remove_if(thinCells_.begin(), thinCells_.end(),
                                        [&](const CellPos& t) { return t.x == c.x && t.y == c.y && t.level == c.level; }),
                         thinCells_.end());
        count = 1;
    }
    ++roofChanges_;
    built_ = false;  // the rooms' open-roof counts (indoors, outdoors) are worked out again at the next update
    refreshRoofWork();
    return count;
}

void Rooms::blowOff(const std::vector<CellPos>& cells) {
    bool any = false;
    for (const CellPos& c : cells) {
        const auto found = std::find_if(thinCells_.begin(), thinCells_.end(), [&](const CellPos& t) { return t.x == c.x && t.y == c.y && t.level == c.level; });
        if (found != thinCells_.end()) {
            map_.roofSlot(c) = Roof::None;
            thinCells_.erase(found);
            any = true;
        }
    }
    if (any) {
        ++roofChanges_;
        built_ = false;
        refreshRoofWork();
    }
}

bool Rooms::restoreThinRoofs(const std::vector<CellPos>& cells) {
    for (const CellPos& c : cells) {
        if (!map_.inBounds(c)) {
            return false;
        }
    }
    thinCells_ = cells;
    roofedOnce_ = true;  // a loaded save keeps the roofs it had
    for (const CellPos& c : thinCells_) {
        Roof& slot = map_.roofSlot(c);
        if (slot == Roof::None) {
            slot = Roof::Thin;
        }
    }
    return true;
}

std::vector<CellPos> Rooms::takeUnsupportedRoofs() {
    std::vector<CellPos> out = std::move(unsupported_);
    unsupported_.clear();
    return out;
}

void Rooms::noteBedOwners() {
    if (!partnerOf_) {
        return;
    }
    // Order-free: a sum of mixed entries, so the registry's order does not matter.
    uint64_t signature = 0;
    for (const auto [bed, b] : things_.registry().view<const Bed>().each()) {
        for (const Entity owner : b.owners) {
            const uint64_t partner = owner == kNoEntity ? 0 : static_cast<uint64_t>(partnerOf_(owner));
            signature += splitMix64((static_cast<uint64_t>(bed) << 32) ^ static_cast<uint64_t>(owner) ^ (partner << 20));
        }
    }
    if (signature != ownerSignature_) {
        ownerSignature_ = signature;
        ownersChanged_ = true;
    }
}

// Two beds or more that one couple owns between them, and nobody else: every bed has an owner, the
// owners are two pawns at most, and two are each other's partners.
bool Rooms::roomsCoupleOwnsBeds(const std::vector<Entity>& beds) const {
    if (!partnerOf_) {
        return false;
    }
    const entt::registry& reg = things_.registry();
    if (matesOf_) {
        // Every bed owned, and one owner the lover or spouse of every other (a couple, or a man and his women).
        std::vector<Entity> owners;
        for (const Entity bed : beds) {
            const Bed* b = reg.try_get<Bed>(bed);
            if (b == nullptr || std::none_of(b->owners.begin(), b->owners.end(), [](Entity o) { return o != kNoEntity; })) {
                return false;
            }
            for (const Entity owner : b->owners) {
                if (owner != kNoEntity && std::find(owners.begin(), owners.end(), owner) == owners.end()) {
                    owners.push_back(owner);
                }
            }
        }
        if (owners.size() < 2) {
            return false;
        }
        for (const Entity head : owners) {
            if (std::all_of(owners.begin(), owners.end(), [&](Entity o) { return o == head || matesOf_(head, o); })) {
                return true;
            }
        }
        return false;
    }
    Entity first = kNoEntity;
    Entity second = kNoEntity;
    for (const Entity bed : beds) {
        const Bed* b = reg.try_get<Bed>(bed);
        if (b == nullptr) {
            return false;
        }
        bool owned = false;
        for (const Entity owner : b->owners) {
            if (owner == kNoEntity) {
                continue;
            }
            owned = true;
            if (first == kNoEntity || first == owner) {
                first = owner;
            } else if (second == kNoEntity || second == owner) {
                second = owner;
            } else {
                return false;
            }
        }
        if (!owned) {
            return false;
        }
    }
    return first != kNoEntity && second != kNoEntity && partnerOf_(first) == second && partnerOf_(second) == first;
}

// What is in each room and the role that gives it. Only enclosed rooms are looked at.
void Rooms::scanContents() {
    const entt::registry& reg = things_.registry();
    std::vector<Entity> seen;
    std::vector<Entity> beds;
    for (Room& room : rooms_) {
        room.beds = room.tables = room.chairs = room.stoves = 0;
        room.role = RoomRole::None;
        if (!room.enclosed()) {
            room.openRoofCount = room.cellCount;
            continue;
        }
        room.openRoofCount = 0;
        seen.clear();
        for (const CellPos& c : cellsOf(room)) {
            if (map_.roof(c) == Roof::None) {
                ++room.openRoofCount;
            }
            const Entity building = map_.buildingAt(c);
            if (building != kNoEntity) {
                seen.push_back(building);
            }
        }
        std::sort(seen.begin(), seen.end());
        seen.erase(std::unique(seen.begin(), seen.end()), seen.end());
        for (const Entity building : seen) {
            const uint32_t def = reg.get<Thing>(building).def.value;
            room.beds += isBed_[def];
            room.tables += isTable_[def];
            room.chairs += isChair_[def];
            room.stoves += isStove_[def];
        }
        if (room.outdoors()) {
            continue;
        }
        // A couple's beds count as one for the role: their room is a bedroom, not a barracks (RimWorld).
        int roleBeds = room.beds;
        if (room.beds >= 2) {
            beds.clear();
            for (const Entity building : seen) {
                if (isBed_[reg.get<Thing>(building).def.value] != 0) {
                    beds.push_back(building);
                }
            }
            roleBeds = roomsCoupleOwnsBeds(beds) ? 1 : room.beds;
        }
        for (const RoomNumbers::RoleRule& rule : numbers_.roles) {
            if (roleBeds >= rule.minBeds && room.tables >= rule.minTables && room.chairs >= rule.minChairs &&
                room.stoves >= rule.minStoves) {
                room.role = rule.role;
                break;
            }
        }
    }
}

std::span<const CellPos> Rooms::cellsOf(const Room& room) const {
    return std::span<const CellPos>(cells_.data() + room.firstCell, room.listedCells);
}

RoomId Rooms::roomAt(CellPos c) {
    update();
    const RegionId region = map_.regions().regionAtNow(c);
    return region != kNoRegion && region < roomOfRegion_.size() ? roomOfRegion_[region] : kNoRoom;
}

const Room* Rooms::roomOf(CellPos c) {
    const RoomId id = roomAt(c);
    return id == kNoRoom ? nullptr : &rooms_[id];
}

std::vector<RoomId> Rooms::roomsBesideDoor(CellPos door) {
    std::vector<RoomId> out;
    for (const auto& n : kRoomsNeighbours) {
        if (n[0] != 0 && n[1] != 0) {
            continue;  // the four sides only
        }
        const RoomId id = roomAt(CellPos{door.x + n[0], door.y + n[1], door.level});
        if (id != kNoRoom) {
            out.push_back(id);
        }
    }
    std::sort(out.begin(), out.end());
    out.erase(std::unique(out.begin(), out.end()), out.end());
    return out;
}

RoomRole Rooms::roleAt(CellPos c) {
    const Room* room = roomOf(c);
    return room != nullptr ? room->role : RoomRole::None;
}

bool Rooms::indoors(CellPos c) {
    const Room* room = roomOf(c);
    if (room != nullptr) {
        return !room->outdoors();
    }
    return map_.inBounds(c) && map_.roof(c) != Roof::None;
}

}  // namespace colony
