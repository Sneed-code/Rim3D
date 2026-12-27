// Shuttles and the landing zone (docs/design/landing.md).
#include "ColonySim/Landing.h"

#include "ColonySim/Clock.h"
#include "ColonySim/Hash.h"
#include "ColonySim/Landings.h"
#include "ColonySim/Map.h"
#include "ColonySim/Plants.h"
#include "ColonySim/Random.h"
#include "ColonySim/Regions.h"
#include "ColonySim/Things.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <limits>
#include <utility>

namespace colony {

namespace {

constexpr int kLandingLookEvery = 10;    // steps between looks for targets
constexpr int kLandingAsideRadius = 12;  // cells round the footprint a pawn may be moved to

}  // namespace

const char* shuttlePhaseName(ShuttlePhase phase) {
    switch (phase) {
        case ShuttlePhase::Descending: return "Descending";
        case ShuttlePhase::Landed: return "Landed";
        case ShuttlePhase::Ascending: return "Ascending";
        case ShuttlePhase::Crashing: return "Crashing";
        case ShuttlePhase::Wreck: return "Wreck";
    }
    return "?";
}

LandingRules LandingRules::read(const DefDatabase& defs) {
    LandingRules r;
    if (const Def* d = defs.find("Rules", "LandingRules")) {
        r.present = true;
        r.shuttleDef = d->text("shuttleDef", r.shuttleDef);
        r.descendSteps = std::max(1, static_cast<int>(d->number("descendSteps", r.descendSteps)));
        r.ascendSteps = std::max(1, static_cast<int>(d->number("ascendSteps", r.ascendSteps)));
        r.maxSlopeM = static_cast<float>(d->number("maxSlopeM", r.maxSlopeM));
        r.searchMinM = static_cast<float>(d->number("searchRadiusM.0", r.searchMinM));
        r.searchMaxM = std::max(r.searchMinM, static_cast<float>(d->number("searchRadiusM.1", r.searchMaxM)));
        r.searchTries = std::max(1, static_cast<int>(d->number("searchTries", r.searchTries)));
        r.raidMinM = static_cast<float>(d->number("raidRadiusM.0", r.raidMinM));
        r.raidMaxM = std::max(r.raidMinM, static_cast<float>(d->number("raidRadiusM.1", r.raidMaxM)));
        r.crashSteps = std::max(1, static_cast<int>(d->number("crashSteps", r.crashSteps)));
        r.raidStayS = std::max(1, static_cast<int>(d->number("raidStayS", r.raidStayS)));
        r.raidMaxLanders = std::max(1, static_cast<int>(d->number("raidMaxLanders", r.raidMaxLanders)));
        r.dropStayS = std::max(1, static_cast<int>(d->number("dropStayS", r.dropStayS)));
        r.visitShuttleChance = std::clamp(static_cast<float>(d->number("visitShuttleChance", r.visitShuttleChance)), 0.0f, 1.0f);
    }
    return r;
}

LandingSystem::LandingSystem(Things& things, Map& map, Plants& plants, const DefDatabase& defs, const GameTime& time, Rng& rng)
    : things_(things), map_(map), plants_(plants), defs_(defs), time_(time), rng_(rng), rules_(LandingRules::read(defs)) {
    const Def* main = rules_.present ? defs.find("Things", rules_.shuttleDef) : nullptr;
    if (main == nullptr) {
        return;
    }
    shuttleDef_ = main->id();
    const auto add = [&](const Def& d) {
        ShuttleCraft c;
        c.def = d.defName();
        c.id = d.id();
        c.sizeX = std::max(1, static_cast<int>(d.number("size.0", c.sizeX)));
        c.sizeY = std::max(1, static_cast<int>(d.number("size.1", c.sizeY)));
        c.doorX = static_cast<int>(d.number("shuttle.door.0", -1));
        c.doorY = static_cast<int>(d.number("shuttle.door.1", c.sizeY / 2 + 1));
        c.hold = d.count("shuttle.hold") >= 2;
        c.holdX = static_cast<int>(d.number("shuttle.hold.0", 0));
        c.holdY = static_cast<int>(d.number("shuttle.hold.1", 0));
        c.seats = std::max(1, static_cast<int>(d.number("shuttle.passengerSeats", c.seats)));
        c.wreck = defs_.idOf("Things", d.text("shuttle.wreck"));
        c.blastRadius = static_cast<float>(d.number("shuttle.crashBlast.radius", 0.0));
        c.blastDamage = static_cast<float>(d.number("shuttle.crashBlast.damage", 0.0));
        c.blastType = defs_.idOf("DamageTypes", d.text("shuttle.crashBlast.damageDef", "Bomb"));
        const std::string ship = d.text("shuttle.guns");
        auto battery = std::make_shared<ShipBattery>();
        std::string why;
        if (!ship.empty() && battery->load(defs_, ship, why)) {
            for (size_t gun = 0; gun < battery->gunCount(); ++gun) {
                c.gunItems.push_back(defs_.idOf("Things", defs_.find("ShipGuns", battery->kindOf(gun).defName)->text("like")));
            }
            c.guns = std::move(battery);
        }
        crafts_.push_back(std::move(c));
    };
    add(*main);
    for (const DefId id : defs.idsOfKind("Things")) {
        const Def& d = defs.get(id);
        if (id != shuttleDef_ && d.flag("shuttle.lands")) {
            add(d);
        }
    }
}

const ShuttleCraft* LandingSystem::craft(const std::string& def) const {
    for (const ShuttleCraft& c : crafts_) {
        if (def.empty() || c.def == def) {
            return &c;
        }
    }
    return nullptr;
}

const ShuttleCraft& LandingSystem::craftOf(const Shuttle& s) const {
    static const ShuttleCraft kPlain;
    const ShuttleCraft* c = craft(s.craft);
    return c != nullptr ? *c : crafts_.empty() ? kPlain : crafts_.front();
}

const ShuttleCraft* LandingSystem::factionCraft(const std::string& faction, const char* purpose) const {
    const Def* d = defs_.find("Factions", faction);
    const std::string name = d != nullptr ? d->text((std::string("landers.") + purpose).c_str()) : std::string();
    return name.empty() ? nullptr : craft(name);
}

float LandingSystem::factionChance(const std::string& faction, const char* purpose, float otherwise) const {
    const Def* d = defs_.find("Factions", faction);
    return d == nullptr ? otherwise : static_cast<float>(d->number((std::string("landers.") + purpose + "Chance").c_str(), otherwise));
}

int64_t LandingSystem::steps() const { return time_.steps; }

// ---- The landing zone -------------------------------------------------------------------------

int LandingSystem::paintZone(const CellRect& rect, bool add) {
    int changed = 0;
    for (int y = rect.minY; y < rect.minY + rect.sizeY; ++y) {
        for (int x = rect.minX; x < rect.minX + rect.sizeX; ++x) {
            const CellPos c{x, y, 0};
            if (!map_.onGround(c)) {
                continue;
            }
            const int index = map_.index(c);
            if (add ? zone_.insert(index).second : zone_.erase(index) > 0) {
                ++changed;
            }
        }
    }
    if (changed > 0) {
        ++zoneChanges_;
    }
    return changed;
}

bool LandingSystem::inZone(CellPos c) const { return map_.onGround(c) && zone_.count(map_.index(c)) > 0; }

std::vector<CellPos> LandingSystem::zoneCells() const {
    std::vector<CellPos> cells;
    cells.reserve(zone_.size());
    for (const int index : zone_) {
        cells.push_back(map_.cellAt(index));
    }
    return cells;
}

// ---- Where a shuttle can set down ------------------------------------------------------------

CellPos LandingSystem::local(const ShuttleCraft& craft, CellPos origin, Rot4 rot, int lx, int ly) {
    switch (rot) {
        case Rot4::North: return CellPos{origin.x + lx, origin.y + ly, 0};
        case Rot4::East: return CellPos{origin.x + ly, origin.y + (craft.sizeX - 1 - lx), 0};
        case Rot4::South: return CellPos{origin.x + (craft.sizeX - 1 - lx), origin.y + (craft.sizeY - 1 - ly), 0};
        case Rot4::West: return CellPos{origin.x + (craft.sizeY - 1 - ly), origin.y + lx, 0};
    }
    return origin;
}

bool landingCellOpen(const Map& map, const Things& things, const Plants& plants, const DefDatabase& defs, CellPos c, bool pads) {
    // Hard things stop it: off the map, deep water, rock, any building, a roof or upper floor, items, trees.
    if (!map.inBounds(c) || !map.groundWalkable(c) || map.roof(c) != Roof::None || map.floorAbove(c) || (!pads && !things.itemsAt(c).empty()) ||
        (c.level == 0 && !map.openToSky(static_cast<float>(c.x) + 0.5f, static_cast<float>(c.y) + 0.5f))) {
        return false;
    }
    if (const Entity building = map.buildingAt(c); building != kNoEntity) {
        const Thing* thing = pads ? things.registry().try_get<Thing>(building) : nullptr;
        if (thing == nullptr || !defs.get(thing->def).flag("building.landingPad")) {
            return false;
        }
    }
    return !plants.has(c) || !defs.get(plants.defAt(c)).flag("plant.isTree");
}

std::set<int> LandingSystem::zoneNow() const {
    std::set<int> zone = zone_;
    if (zone.empty() && beaconCells_) {
        for (const CellPos& c : beaconCells_()) {
            if (map_.onGround(c)) {
                zone.insert(map_.index(c));
            }
        }
    }
    return zone;
}

bool LandingSystem::goodsSpot(CellPos& out) const {
    double sx = 0.0;
    double sy = 0.0;
    for (const int index : zone_) {
        sx += map_.cellAt(index).x;
        sy += map_.cellAt(index).y;
    }
    double best = std::numeric_limits<double>::max();
    for (const int index : zone_) {
        const CellPos c = map_.cellAt(index);
        const double dx = c.x - sx / static_cast<double>(zone_.size());
        const double dy = c.y - sy / static_cast<double>(zone_.size());
        if (dx * dx + dy * dy < best && landingCellOpen(map_, things_, plants_, defs_, c, true) && !(taken_ && taken_(CellRect{c.x, c.y, 1, 1}))) {
            best = dx * dx + dy * dy;
            out = c;
        }
    }
    return best < std::numeric_limits<double>::max();
}

bool LandingSystem::siteClear(CellPos origin, Rot4 rot, bool allowPawns) const {
    return !crafts_.empty() && craftFits(crafts_.front(), origin, rot, allowPawns);
}

bool LandingSystem::craftFits(const ShuttleCraft& craft, CellPos origin, Rot4 rot, bool allowPawns) const {
    const CellRect rect = footprintRect(CellPos{origin.x, origin.y, 0}, craft.sizeX, craft.sizeY, rot);
    float low = std::numeric_limits<float>::max();
    float high = std::numeric_limits<float>::lowest();
    for (int y = rect.minY; y < rect.minY + rect.sizeY; ++y) {
        for (int x = rect.minX; x < rect.minX + rect.sizeX; ++x) {
            const CellPos c{x, y, 0};
            if (!landingCellOpen(map_, things_, plants_, defs_, c, false)) {
                return false;
            }
            const float h = map_.groundHeight(c);
            low = std::min(low, h);
            high = std::max(high, h);
        }
    }
    if (high - low > rules_.maxSlopeM || (taken_ && taken_(rect))) {
        return false;
    }
    // People must be able to step out of the door.
    const CellPos d = local(craft, origin, rot, craft.doorX, craft.doorY);
    if (!map_.walkable(d) || map_.isDoor(d)) {
        return false;
    }
    if (!allowPawns) {
        bool pawn = false;
        things_.registry().view<const Position, const Mover>().each([&](const Position& pos, const Mover&) {
            pawn = pawn || rect.contains(cellOf(pos));
        });
        if (pawn) {
            return false;
        }
    }
    return true;
}

bool LandingSystem::findSite(float nearX, float nearY, CellPos& origin, Rot4& rot) const {
    ShuttleOrder order;
    order.nearX = nearX;
    order.nearY = nearY;
    return available() && findPlace(crafts_.front(), order, origin, rot);
}

bool LandingSystem::findPlace(const ShuttleCraft& craft, const ShuttleOrder& order, CellPos& origin, Rot4& rot) const {
    const float nearX = order.nearX;
    const float nearY = order.nearY;
    const float minM = order.maxM > 0.0f ? order.minM : rules_.searchMinM;
    const float maxM = order.maxM > 0.0f ? order.maxM : rules_.searchMaxM;
    const auto reaches = [&](CellPos at, Rot4 facing) {
        return !order.mustReach || map_.regions().canReach(local(craft, at, facing, craft.doorX, craft.doorY), order.reach);
    };
    constexpr Rot4 kRots[4] = {Rot4::North, Rot4::East, Rot4::South, Rot4::West};
    // The painted zone, else the square the landing beacons frame.
    const std::set<int> zone = order.useZone ? zoneNow() : std::set<int>();
    if (!zone.empty()) {
        // The first place from the zone's lowest row on whose whole footprint lies in it (row by row, so many craft stand side
        // by side; one put in the middle would leave no room for a second).
        for (const int index : zone) {
            const CellPos c = map_.cellAt(index);
            for (const Rot4 r : kRots) {
                // North and South (East and West) cover the same cells; they differ in which side the door is on.
                const CellRect rect = footprintRect(c, craft.sizeX, craft.sizeY, r);
                bool inside = true;
                for (int y = rect.minY; y < rect.minY + rect.sizeY && inside; ++y) {
                    for (int x = rect.minX; x < rect.minX + rect.sizeX && inside; ++x) {
                        inside = map_.onGround(CellPos{x, y, 0}) && zone.count(map_.index(CellPos{x, y, 0})) > 0;
                    }
                }
                if (!inside) {
                    continue;
                }
                if (craftFits(craft, c, r, true) && reaches(c, r)) {
                    origin = c;
                    rot = r;
                    return true;
                }
            }
        }
    }
    if (order.nearest) {
        // Square rings round the point, outwards, until one holds a place.
        const int px = static_cast<int>(std::floor(nearX));
        const int py = static_cast<int>(std::floor(nearY));
        const int rings = std::max({px, py, map_.width() - px, map_.height() - py});
        for (int ring = 0; ring <= rings; ++ring) {
            for (int dy = -ring; dy <= ring; ++dy) {
                const int stride = std::abs(dy) == ring ? 1 : 2 * ring;
                for (int dx = -ring; dx <= ring; dx += stride) {
                    for (const Rot4 r : kRots) {
                        const CellRect size = footprintRect(CellPos{}, craft.sizeX, craft.sizeY, r);
                        const CellPos c{px + dx - size.sizeX / 2, py + dy - size.sizeY / 2, 0};
                        if (craftFits(craft, c, r, false) && reaches(c, r)) {
                            origin = c;
                            rot = r;
                            return true;
                        }
                    }
                }
            }
        }
        return false;
    }
    // No zone, or no room in it: a clear spot at random round the colony, then anywhere on the map.
    for (int attempt = 0; attempt < rules_.searchTries * 2; ++attempt) {
        float cx = 0.0f;
        float cy = 0.0f;
        if (attempt < rules_.searchTries) {
            const float angle = rng_.unit() * 6.2831853f;
            const float dist = minM + rng_.unit() * (maxM - minM);
            cx = nearX + std::cos(angle) * dist;
            cy = nearY + std::sin(angle) * dist;
        } else {
            cx = rng_.unit() * static_cast<float>(map_.width());
            cy = rng_.unit() * static_cast<float>(map_.height());
        }
        const Rot4 r = kRots[rng_.below(4)];
        const CellRect size = footprintRect(CellPos{}, craft.sizeX, craft.sizeY, r);
        const CellPos c{static_cast<int>(std::floor(cx)) - size.sizeX / 2, static_cast<int>(std::floor(cy)) - size.sizeY / 2, 0};
        if (craftFits(craft, c, r, false) && reaches(c, r)) {
            origin = c;
            rot = r;
            return true;
        }
    }
    return false;
}

// ---- Shuttles ----------------------------------------------------------------------------------

void LandingSystem::flattenPlants(const CellRect& rect) {
    for (int y = rect.minY; y < rect.minY + rect.sizeY; ++y) {
        for (int x = rect.minX; x < rect.minX + rect.sizeX; ++x) {
            const CellPos c{x, y, 0};
            if (map_.onGround(c) && plants_.has(c)) {
                plants_.remove(c);
            }
        }
    }
}

void LandingSystem::moveAside(const CellRect& rect) {
    entt::registry& reg = things_.registry();
    std::vector<Entity> pawns;
    reg.view<const Position, const Mover>().each([&](Entity pawn, const Position& pos, const Mover&) {
        if (rect.contains(cellOf(pos))) {
            pawns.push_back(pawn);
        }
    });
    std::sort(pawns.begin(), pawns.end());
    for (const Entity pawn : pawns) {
        const CellPos here = cellOf(reg.get<Position>(pawn));
        // The nearest walkable cell outside the footprint, ring by ring round the pawn.
        bool moved = false;
        for (int r = 1; r <= kLandingAsideRadius + std::max(rect.sizeX, rect.sizeY) && !moved; ++r) {
            for (int dy = -r; dy <= r && !moved; ++dy) {
                for (int dx = -r; dx <= r && !moved; ++dx) {
                    if (std::max(std::abs(dx), std::abs(dy)) != r) {
                        continue;
                    }
                    const CellPos c{here.x + dx, here.y + dy, 0};
                    if (rect.contains(c) || !map_.walkable(c)) {
                        continue;
                    }
                    Position& pos = reg.get<Position>(pawn);
                    pos.x = static_cast<float>(c.x) + 0.5f;
                    pos.y = static_cast<float>(c.y) + 0.5f;
                    Mover& mover = reg.get<Mover>(pawn);
                    mover.gaveUp = mover.gaveUp || !mover.arrived();
                    mover.path.clear();
                    mover.next = 0;
                    mover.vx = 0.0f;
                    mover.vy = 0.0f;
                    moved = true;
                }
            }
        }
    }
}

bool LandingSystem::land(uint32_t visit, std::vector<ShuttlePassenger> passengers, float nearX, float nearY, uint32_t& id,
                         std::string& error) {
    ShuttleOrder order;
    order.visit = visit;
    order.passengers = std::move(passengers);
    order.nearX = nearX;
    order.nearY = nearY;
    return land(order, id, error);
}

bool LandingSystem::land(const ShuttleOrder& order, uint32_t& id, std::string& error) {
    const ShuttleCraft* made = available() ? craft(order.craft) : nullptr;
    if (made == nullptr) {
        error = "there is no shuttle in the data files";
        return false;
    }
    CellPos origin;
    Rot4 rot = Rot4::North;
    if (!findPlace(*made, order, origin, rot)) {
        error = "nowhere clear for a shuttle to land";
        return false;
    }
    // It claims the footprint now: those standing there step aside, and nobody builds or walks into it.
    moveAside(footprintRect(origin, made->sizeX, made->sizeY, rot));
    const Entity building = things_.spawn(made->id, origin, 1, rot);
    if (building == kNoEntity) {
        error = "the shuttle couldn't be placed";
        return false;
    }
    Shuttle s;
    s.id = nextId_++;
    s.building = building;
    s.origin = origin;
    s.rot = rot;
    s.phase = ShuttlePhase::Descending;
    s.phaseStep = steps();
    s.visit = order.visit;
    s.passengers = order.passengers;
    s.craft = made == &crafts_.front() ? std::string() : made->def;
    s.faction = order.faction;
    s.squad = order.squad;
    s.quest = order.quest;
    s.liftAt = order.stayS > 0 ? s.phaseStep + rules_.descendSteps + static_cast<int64_t>(order.stayS) * kStepsPerRealSecondAt1x : 0;
    id = s.id;
    openHold(s, false);
    shuttles_.push_back(std::move(s));
    return true;
}

void LandingSystem::openHold(const Shuttle& s, bool open) {
    const ShuttleCraft& c = craftOf(s);
    // A wreck lies closed: its hull is the wreck's, not the craft's with a way in.
    if (!c.hold || s.phase == ShuttlePhase::Wreck || !things_.spawned(s.building)) {
        return;
    }
    const Def& def = defs_.get(c.id);
    for (int ly = 0; ly < c.sizeY; ++ly) {
        for (int lx = 0; lx < c.sizeX; ++lx) {
            if (walkOnCell(def, lx, ly)) {
                map_.setBuilding(local(c, s.origin, s.rot, lx, ly), s.building, open ? Passage::Open : Passage::Blocked, 0);
            }
        }
    }
}

bool LandingSystem::depart(uint32_t id) {
    for (Shuttle& s : shuttles_) {
        if (s.id == id) {
            if (s.phase != ShuttlePhase::Landed) {
                return false;
            }
            s.phase = ShuttlePhase::Ascending;
            s.phaseStep = steps();
            if (craftOf(s).hold) {
                moveAside(footprint(s));  // whoever still stands on its ramp
                openHold(s, false);
            }
            return true;
        }
    }
    return false;
}

bool LandingSystem::cancel(uint32_t id) {
    const auto it = std::find_if(shuttles_.begin(), shuttles_.end(), [&](const Shuttle& s) { return s.id == id; });
    if (it == shuttles_.end()) {
        return false;
    }
    const Entity building = it->building;
    if (things_.spawned(building) && craftOf(*it).hold) {
        moveAside(footprint(*it));  // whoever stands on its ramp
    }
    shuttles_.erase(it);
    if (things_.exists(building)) {
        things_.destroy(building);
    }
    return true;
}

const Shuttle* LandingSystem::find(uint32_t id) const {
    for (const Shuttle& s : shuttles_) {
        if (s.id == id) {
            return &s;
        }
    }
    return nullptr;
}

const Shuttle* LandingSystem::ofVisit(uint32_t visit) const {
    if (visit == 0) {
        return nullptr;
    }
    for (const Shuttle& s : shuttles_) {
        if (s.visit == visit) {
            return &s;
        }
    }
    return nullptr;
}

bool LandingSystem::awaiting(uint32_t visit) const {
    const Shuttle* s = ofVisit(visit);
    return s != nullptr && s->phase == ShuttlePhase::Descending;
}

CellPos LandingSystem::door(const Shuttle& s) const { 
    const ShuttleCraft& c = craftOf(s);
    return local(c, s.origin, s.rot, c.doorX, c.doorY);
}

CellPos LandingSystem::inside(const Shuttle& s) const {
    const ShuttleCraft& c = craftOf(s);
    return c.hold ? local(c, s.origin, s.rot, c.holdX, c.holdY) : door(s);
}

CellRect LandingSystem::footprint(const Shuttle& s) const { 
    const ShuttleCraft& c = craftOf(s);
    return footprintRect(s.origin, c.sizeX, c.sizeY, s.rot);
}

float LandingSystem::centreX(const Shuttle& s) const {
    const CellRect r = footprint(s);
    return static_cast<float>(r.minX) + static_cast<float>(r.sizeX) * 0.5f;
}

float LandingSystem::centreY(const Shuttle& s) const {
    const CellRect r = footprint(s);
    return static_cast<float>(r.minY) + static_cast<float>(r.sizeY) * 0.5f;
}

float LandingSystem::progress(const Shuttle& s) const {
    const int64_t length = s.phase == ShuttlePhase::Descending ? rules_.descendSteps
                           : s.phase == ShuttlePhase::Ascending ? rules_.ascendSteps
                           : s.phase == ShuttlePhase::Crashing  ? rules_.crashSteps
                                                                : 1;
    if (s.phase == ShuttlePhase::Landed || s.phase == ShuttlePhase::Wreck) {
        return 1.0f;
    }
    return std::clamp(static_cast<float>(steps() - s.phaseStep) / static_cast<float>(length), 0.0f, 1.0f);
}

void LandingSystem::step() {
    if (shuttles_.empty()) {
        return;
    }
    const int64_t now = steps();
    for (size_t i = 0; i < shuttles_.size();) {
        Shuttle& s = shuttles_[i];
        if (s.phase == ShuttlePhase::Crashing) {
            if (now - s.phaseStep >= rules_.crashSteps && !strike(s)) {
                shuttles_.erase(shuttles_.begin() + static_cast<std::ptrdiff_t>(i));
                continue;
            }
            ++i;
            continue;
        }
        if (!things_.spawned(s.building)) {
            // Destroyed where it stood (or taken off by something else): anyone aboard is gone with it.
            if (onLost_ && s.phase == ShuttlePhase::Descending) {
                onLost_(s);
            }
            if (s.phase != ShuttlePhase::Wreck && craftOf(s).wreck.valid()) {
                const bool down = s.phase == ShuttlePhase::Landed;
                s.phase = ShuttlePhase::Crashing;
                s.phaseStep = now;
                s.building = kNoEntity;
                s.passengers.clear();
                s.guns.clear();
                s.visit = s.squad = s.quest = 0;  // nobody waits for it any more
                s.liftAt = 0;
                if (!down || strike(s)) {
                    ++i;
                    continue;
                }
            }
            shuttles_.erase(shuttles_.begin() + static_cast<std::ptrdiff_t>(i));
            continue;
        }
        if (s.phase == ShuttlePhase::Descending && now - s.phaseStep >= rules_.descendSteps) {
            s.phase = ShuttlePhase::Landed;
            s.phaseStep = now;
            flattenPlants(footprint(s));
            openHold(s, true);
            if (onLanded_) {
                onLanded_(s);
            }
            s.passengers.clear();
        } else if (s.phase == ShuttlePhase::Ascending && now - s.phaseStep >= rules_.ascendSteps) {
            things_.destroy(s.building);
            shuttles_.erase(shuttles_.begin() + static_cast<std::ptrdiff_t>(i));
            continue;
        } else if (s.phase == ShuttlePhase::Landed && s.liftAt > 0 && now >= s.liftAt) {
            depart(s.id);
        }
        ++i;
    }
}

bool LandingSystem::strike(Shuttle& s) {
    const ShuttleCraft& c = craftOf(s);
    if (onCrash_) {
        onCrash_(s, c);
    }
    const CellRect rect = footprint(s);
    for (int y = rect.minY; y < rect.minY + rect.sizeY; ++y) {
        for (int x = rect.minX; x < rect.minX + rect.sizeX; ++x) {
            if (map_.buildingAt(CellPos{x, y, 0}) != kNoEntity) {
                return false;  // somebody put something there while it fell
            }
        }
    }
    moveAside(rect);
    flattenPlants(rect);
    s.building = things_.spawn(c.wreck, s.origin, 1, s.rot);
    s.phase = ShuttlePhase::Wreck;
    s.phaseStep = steps();
    return s.building != kNoEntity;
}

void LandingSystem::stepGuns(const std::function<void(const Shuttle&, const ShuttlePoint&, float, std::vector<ShuttlePoint>&)>& look,
                             const std::function<void(const Shuttle&, DefId, const ShuttlePoint&, const ShuttlePoint&)>& fire) {
    for (Shuttle& s : shuttles_) {
        const ShuttleCraft& c = craftOf(s);
        if (s.phase != ShuttlePhase::Landed || s.squad == 0 || c.guns == nullptr) {
            continue;
        }
        const bool looks = (steps() - s.phaseStep) % kLandingLookEvery == 0;
        if (s.guns.empty() && !looks) {
            continue;
        }
        ShipBattery guns = *c.guns;  // as in the data; a few small lists, and only for the seconds one stands there
        if (!s.guns.empty() && !guns.restoreGuns(s.guns)) {
            s.guns.clear();
            continue;
        }
        // The ship's frame: x to port, y aft from its middle, z up. On the map the nose is (fx, fy) and port is (fy, -fx).
        const double fx = s.rot == Rot4::East ? 1.0 : s.rot == Rot4::West ? -1.0 : 0.0;
        const double fy = s.rot == Rot4::North ? 1.0 : s.rot == Rot4::South ? -1.0 : 0.0;
        const double x0 = centreX(s);
        const double y0 = centreY(s);
        const double z0 = map_.heightAt(centreX(s), centreY(s));
        const auto outward = [&](const ShipPoint& p) {
            return ShuttlePoint{static_cast<float>(x0 + p.x * fy - p.y * fx), static_cast<float>(y0 - p.x * fx - p.y * fy), static_cast<float>(z0 + p.z)};
        };
        if (looks) {
            for (size_t gun = 0; gun < guns.gunCount(); ++gun) {
                std::vector<ShuttlePoint> seen;
                look(s, outward(guns.shotAt(gun, 0, guns.state(gun).yaw, guns.state(gun).pitch).from), static_cast<float>(guns.kindOf(gun).range), seen);
                std::vector<ShipTarget> targets;
                for (const ShuttlePoint& p : seen) {
                    const double dx = p.x - x0;
                    const double dy = p.y - y0;
                    ShipTarget t;
                    t.at = ShipPoint{dx * fy - dy * fx, -(dx * fx + dy * fy), p.z - z0};
                    targets.push_back(t);
                }
                guns.engage(gun, targets);
            }
        }
        guns.step();
        for (const ShipShot& shot : guns.shots()) {
            const ShipPoint& goal = guns.state(shot.gun).target.at;
            const double far = std::max(4.0, std::sqrt((goal.x - shot.from.x) * (goal.x - shot.from.x) + (goal.y - shot.from.y) * (goal.y - shot.from.y) +
                                                       (goal.z - shot.from.z) * (goal.z - shot.from.z)));
            const ShipPoint to{shot.from.x + shot.direction.x * far, shot.from.y + shot.direction.y * far, shot.from.z + shot.direction.z * far};
            fire(s, c.gunItems[shot.gun], outward(shot.from), outward(to));
        }
        s.guns.clear();
        for (size_t gun = 0; gun < guns.gunCount(); ++gun) {
            s.guns.push_back(guns.state(gun));
        }
    }
}

// ---- Saves -------------------------------------------------------------------------------------

LandingSaved LandingSystem::saved() const {
    LandingSaved out;
    out.nextId = nextId_;
    out.zone.assign(zone_.begin(), zone_.end());
    out.shuttles = shuttles_;
    return out;
}

bool LandingSystem::restore(const LandingSaved& saved, std::string& error) {
    const int cells = map_.width() * map_.height();
    for (const int index : saved.zone) {
        if (index < 0 || index >= cells) {
            error = "the save has a landing zone cell off the map";
            return false;
        }
    }
    uint32_t last = 0;
    for (const Shuttle& s : saved.shuttles) {
        if (s.id == 0 || s.id <= last || s.id >= saved.nextId || static_cast<int>(s.phase) > static_cast<int>(ShuttlePhase::Wreck) ||
            static_cast<int>(s.rot) > static_cast<int>(Rot4::West)) {
            error = "the save has a shuttle that doesn't add up";
            return false;
        }
        last = s.id;
    }
    zone_ = std::set<int>(saved.zone.begin(), saved.zone.end());
    shuttles_ = saved.shuttles;
    nextId_ = saved.nextId;
    for (const Shuttle& s : shuttles_) {
        openHold(s, s.phase == ShuttlePhase::Landed);
    }
    ++zoneChanges_;
    return true;
}

void LandingSystem::hashState(StateHasher& h) const {
    h.add(nextId_);
    h.add(static_cast<uint64_t>(zone_.size()));
    for (const int index : zone_) {
        h.add(index);
    }
    for (const Shuttle& s : shuttles_) {
        h.add(s.id);
        h.add(static_cast<uint64_t>(entt::to_integral(s.building)));
        h.add(s.origin.x);
        h.add(s.origin.y);
        h.add(static_cast<int>(s.rot));
        h.add(static_cast<int>(s.phase));
        h.add(s.phaseStep);
        h.add(s.visit);
        h.add(s.craft.data(), s.craft.size());
        h.add(s.faction.data(), s.faction.size());
        h.add(s.squad);
        h.add(s.quest);
        h.add(s.liftAt);
        for (const ShipGunState& g : s.guns) {
            h.add(g.yaw);
            h.add(g.pitch);
            for (const ShipBarrelState& b : g.barrels) {
                h.add(b.wait);
                h.add(b.left);
            }
        }
        h.add(static_cast<uint64_t>(s.passengers.size()));
        for (const ShuttlePassenger& p : s.passengers) {
            h.add(p.kind.data(), p.kind.size());
            h.add(static_cast<int>(p.role));
        }
    }
}

}  // namespace colony
