#pragma once

#include "ColonySim/Api.h"
#include "ColonySim/Defs.h"
#include "ColonySim/Entity.h"
#include "ColonySim/Grid.h"
#include "ColonySim/ShipGuns.h"

#include <cstdint>
#include <functional>
#include <memory>
#include <set>
#include <string>
#include <vector>

namespace colony {

class Map;
class Plants;
class Rng;
class StateHasher;
class Things;
struct GameTime;

// Shuttles and the landing zone (sneed, 2026-11-17). See docs/design/landing.md.
//
// The player paints a landing zone. A shuttle (a 12 m by 6 m VTOL, the Things def in LandingRules) that comes to the
// colony sets down inside the zone where its whole footprint fits; with no zone, or no room in it, it picks a clear spot
// near the colony at random. Small plants under it (grass, bushes, crops) are flattened when it touches down; trees,
// buildings, items, deep water, rock, roofs and steep ground stop it. While it stands it is an ordinary impassable
// building, so pawns walk round it and raiders can shoot it.
//
// A shuttle goes through three phases on the step clock (real time): Descending, Landed, Ascending. Its passengers step
// out of its door when it lands; the trade system brings visitors and traders this way (docs/design/trade.md).
// Unreal reads `Snapshot::shuttles` and draws the flight, thrusters and dust from the phase and its progress.

// Crashing and Wreck only for craft whose def names a `shuttle.wreck`: shot down, it falls where it was to land, goes up in a
// blast and lies there as that building until it is taken apart.
enum class ShuttlePhase : uint8_t { Descending, Landed, Ascending, Crashing, Wreck };

COLONY_API const char* shuttlePhaseName(ShuttlePhase phase);

// Someone aboard who steps out on landing: a PawnKinds defName and a VisitorRole as a number.
struct ShuttlePassenger {
    std::string kind;
    uint8_t role = 0;
};

// A craft that can land: a Things def with a `shuttle` group. `shuttle.door` is the cell its people step onto, in the def's own
// cells (outside the footprint; default the middle of the -x side). With `shuttle.hold`, a cell of its `walkOn.cells`, people
// appear inside it and walk down its ramp, and those leaving walk up into it; its ramp is shut while it flies.
struct ShuttleCraft {
    std::string def;
    DefId id;
    int sizeX = 6;
    int sizeY = 12;
    int doorX = -1;
    int doorY = 7;
    bool hold = false;
    int holdX = 0;
    int holdY = 0;
    int seats = 8;
    DefId wreck;                         // what is left of it when it is shot to pieces, invalid: nothing
    float blastRadius = 0.0f;            // `shuttle.crashBlast`
    float blastDamage = 0.0f;
    DefId blastType;
    std::shared_ptr<const ShipBattery> guns;  // `shuttle.guns`, a Ships def, in the frame of ShipGuns.h with y 0 at its middle; or null
    std::vector<DefId> gunItems;         // the RimWorld gun each is like
};

// A place in metres on the map, z above sea level.
struct ShuttlePoint {
    float x = 0.0f;
    float y = 0.0f;
    float z = 0.0f;
};

// One shuttle. Saved as a whole.
struct Shuttle {
    uint32_t id = 0;
    Entity building = kNoEntity;  // the Things building that stands on the footprint
    CellPos origin;               // footprint corner with the lowest x and y
    Rot4 rot = Rot4::North;       // North: the nose points to +y and the door is on the -x side
    ShuttlePhase phase = ShuttlePhase::Descending;
    int64_t phaseStep = 0;        // the step its phase began
    uint32_t visit = 0;           // the trade visit it brought, 0 for none
    std::vector<ShuttlePassenger> passengers;  // still aboard, to step out on landing
    std::string craft;            // its Things def; empty: LandingRules' (landing section 2, as is all below)
    std::string faction;          // whose it is, or empty
    uint32_t squad = 0;           // the raid squad (or allies) it brings, 0 for none
    uint32_t quest = 0;           // the quest it comes for, 0 for none
    int64_t liftAt = 0;           // game step it lifts off by itself, 0: when told
    std::vector<ShipGunState> guns;  // its guns as they stand (landing section 3); empty until it first looks for a target
};

// What a shuttle is sent for.
struct ShuttleOrder {
    std::string craft;            // empty: LandingRules' shuttle
    std::string faction;
    uint32_t visit = 0;
    uint32_t squad = 0;
    uint32_t quest = 0;
    std::vector<ShuttlePassenger> passengers;
    float nearX = 0.0f;
    float nearY = 0.0f;
    bool useZone = true;          // false: an enemy or an ally in a hurry, who doesn't use the player's landing zone
    float minM = 0.0f;            // how far from (nearX, nearY); 0 and 0: the rules' numbers
    float maxM = 0.0f;
    bool mustReach = false;       // only where its people can walk to `reach`
    CellPos reach;
    bool nearest = false;         // the clear spot closest to (nearX, nearY), wherever that is, instead of a random one
    int stayS = 0;                // seconds it stands before it lifts off by itself, 0: until told
};

struct LandingSaved {
    uint32_t nextId = 1;
    std::vector<int> zone;            // ground cell indices, ascending
    std::vector<Shuttle> shuttles;    // by id
};

// LandingRules (data/defs/Rules). All ours.
struct COLONY_API LandingRules {
    bool present = false;
    std::string shuttleDef = "Shuttle_VTOL";
    int descendSteps = 360;      // 12 real seconds at 1x
    int ascendSteps = 300;
    float maxSlopeM = 1.5f;      // highest minus lowest ground under the footprint
    float searchMinM = 14.0f;    // a random spot is this far from the colony's middle, or more
    float searchMaxM = 60.0f;
    int searchTries = 300;
    float visitShuttleChance = 0.5f;  // share of visitor groups and trade caravans that come by shuttle

    float raidMinM = 28.0f;      // landers of a raid, or of allies, set down this far from what they go for
    float raidMaxM = 70.0f;
    int crashSteps = 40;         // from the hit that finishes one in the air until it strikes the ground
    int raidStayS = 25;          // and stand this long with the ramp down
    int raidMaxLanders = 5;      // the rest of a bigger raid walks in
    int dropStayS = 60;          // a shuttle that only brings people or goods for a quest

    static LandingRules read(const DefDatabase& defs);
};

// Whether a craft can stand on that cell, whoever's it is (AirTraffic.h): dry open floor or ground, no roof, no building but
// landing pad slabs, no items and no tree. `pads`: a craft on legs, which stands on slabs and over things that lie about.
COLONY_API bool landingCellOpen(const Map& map, const Things& things, const Plants& plants, const DefDatabase& defs, CellPos c, bool pads);

class COLONY_API LandingSystem {
public:
    LandingSystem(Things& things, Map& map, Plants& plants, const DefDatabase& defs, const GameTime& time, Rng& rng);

    const LandingRules& rules() const { return rules_; }
    // Whether shuttles can come at all: the data has LandingRules and the shuttle def.
    bool available() const { return shuttleDef_.valid(); }

    // The craft with this Things def (empty: the rules' shuttle), or null.
    const ShuttleCraft* craft(const std::string& def) const;
    const ShuttleCraft& craftOf(const Shuttle& s) const;
    // The craft a faction sends for a purpose ("visit", "trade", "raid", "quest": `landers.<purpose>` in its Factions def), or
    // null when it has none of its own, and how often it comes by it (`landers.<purpose>Chance`, else `otherwise`).
    const ShuttleCraft* factionCraft(const std::string& faction, const char* purpose) const;
    float factionChance(const std::string& faction, const char* purpose, float otherwise) const;

    // ---- The landing zone ----
    // Adds the rectangle's ground cells (on the map) to the zone or takes them off; returns how many changed.
    int paintZone(const CellRect& rect, bool add);
    bool inZone(CellPos c) const;
    std::vector<CellPos> zoneCells() const;  // in row order
    // What was painted, else what the landing beacons frame: ground cell indices, ascending.
    std::set<int> zoneNow() const;
    // Where goods from orbit are set down: the open cell of the zone nearest its middle; false without a zone or room.
    bool goodsSpot(CellPos& out) const;
    uint64_t zoneChanges() const { return zoneChanges_; }

    // ---- Shuttles ----
    // Finds where a shuttle can set down: in the zone if it has room (the spot nearest the zone's middle), else a clear
    // spot at random near (nearX, nearY). False if there is none.
    bool findSite(float nearX, float nearY, CellPos& origin, Rot4& rot) const;
    // Whether a shuttle's footprint with that corner and facing can be landed on now (`inZone`: pawns are moved aside
    // rather than counted against it).
    bool siteClear(CellPos origin, Rot4 rot, bool allowPawns) const;
    // Sends a shuttle down near (nearX, nearY) with these passengers for a visit (0 for none). It claims its footprint at
    // once (pawns standing there step aside). False with `error` if there is nowhere to land.
    bool land(const ShuttleOrder& order, uint32_t& id, std::string& error);
    bool land(uint32_t visit, std::vector<ShuttlePassenger> passengers, float nearX, float nearY, uint32_t& id, std::string& error);
    // Sends a landed shuttle up; it leaves the map when the ascent ends. False if it is not landed.
    bool depart(uint32_t id);
    // It was never there: gone without a crash, with whoever is still aboard (dev tools).
    bool cancel(uint32_t id);

    const Shuttle* find(uint32_t id) const;
    // The shuttle that brought a visit, or null.
    const Shuttle* ofVisit(uint32_t visit) const;
    // True while a visit's shuttle is still coming down (its people are not out yet).
    bool awaiting(uint32_t visit) const;
    const std::vector<Shuttle>& shuttles() const { return shuttles_; }
    // The cell just outside the door, where passengers step out and board.
    CellPos door(const Shuttle& s) const;
    // Where its people appear and vanish: deep in its hold, or the door for a craft with none.
    CellPos inside(const Shuttle& s) const;
    // The footprint and its middle in metres.
    CellRect footprint(const Shuttle& s) const;
    float centreX(const Shuttle& s) const;
    float centreY(const Shuttle& s) const;
    // 0 to 1 through the shuttle's phase (1 while landed).
    float progress(const Shuttle& s) const;

    // Called when a shuttle touches down, with its passengers still listed; the trade system puts them on the map.
    // Cells framed by landing beacons (Facilities.h): a landing place when the player painted none.
    void setBeaconCells(std::function<std::vector<CellPos>()> cells) { beaconCells_ = std::move(cells); }
    // Whether a flying machine stands on those cells or is coming down to them (AirTraffic.h).
    void setTaken(std::function<bool(const CellRect&)> taken) { taken_ = std::move(taken); }
    // Called when one is destroyed with people still aboard.
    void setOnLost(std::function<void(const Shuttle&)> onLost) { onLost_ = std::move(onLost); }
    void setOnLanded(std::function<void(const Shuttle&)> onLanded) { onLanded_ = std::move(onLanded); }
    // Called where one comes down for good, before its wreck is put there.
    void setOnCrash(std::function<void(const Shuttle&, const ShuttleCraft&)> onCrash) { onCrash_ = std::move(onCrash); }
    // The guns of landed craft that brought fighters: `look` gives the enemies a craft can see from a point within a range,
    // `fire` sends one shot. The ships' rules (ShipGuns.h) do the turning, loading and aiming.
    void stepGuns(const std::function<void(const Shuttle&, const ShuttlePoint&, float, std::vector<ShuttlePoint>&)>& look,
                  const std::function<void(const Shuttle&, DefId, const ShuttlePoint&, const ShuttlePoint&)>& fire);
    // Every step: descents and ascents move on; a shuttle whose building is gone (destroyed) is dropped.
    void step();

    LandingSaved saved() const;
    bool restore(const LandingSaved& saved, std::string& error);
    void hashState(StateHasher& h) const;

private:
    // A footprint cell's world position for a local cell (lx across, ly along, at North).
    static CellPos local(const ShuttleCraft& craft, CellPos origin, Rot4 rot, int lx, int ly);
    bool craftFits(const ShuttleCraft& craft, CellPos origin, Rot4 rot, bool allowPawns) const;
    bool findPlace(const ShuttleCraft& craft, const ShuttleOrder& order, CellPos& origin, Rot4& rot) const;
    // Opens or shuts the way up its ramp (walkOn.cells).
    void openHold(const Shuttle& s, bool open);
    // Its end on the ground: the blast, then the wreck. False when nothing is left of it.
    bool strike(Shuttle& s);
    void flattenPlants(const CellRect& rect);
    void moveAside(const CellRect& rect);
    int64_t steps() const;

    Things& things_;
    Map& map_;
    Plants& plants_;
    const DefDatabase& defs_;
    const GameTime& time_;
    Rng& rng_;
    LandingRules rules_;
    DefId shuttleDef_;
    std::vector<ShuttleCraft> crafts_;  // the rules' shuttle first, then by def order
    std::set<int> zone_;
    uint64_t zoneChanges_ = 0;
    std::vector<Shuttle> shuttles_;
    uint32_t nextId_ = 1;
    std::function<void(const Shuttle&)> onLanded_;
    std::function<void(const Shuttle&)> onLost_;
    std::function<void(const Shuttle&, const ShuttleCraft&)> onCrash_;
    std::function<std::vector<CellPos>()> beaconCells_;
    std::function<bool(const CellRect&)> taken_;
};

}  // namespace colony
