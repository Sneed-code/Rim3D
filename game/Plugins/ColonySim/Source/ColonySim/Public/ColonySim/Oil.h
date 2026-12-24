#pragma once

#include "ColonySim/Api.h"
#include "ColonySim/Defs.h"
#include "ColonySim/Entity.h"
#include "ColonySim/Grid.h"

#include <array>
#include <cstdint>
#include <functional>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

namespace colony {

class CombatSystem;
class Fire;
class Flood;
class Map;
class Plants;
class PowerGrid;
class StateHasher;
class Things;
class World;
struct Explosion;
struct FacilityAction;

// Pipes and crude oil (docs/design/oil.md, sneed 2026-12-23).
//
// PIPES are one strong steel kit for everything: water, crude oil, gas, chemfuel. A line carries one fluid at a time, the one
// its newest source gives; swap the source and it carries the new one. They lie on the ground, dive under it for a stretch
// (through rock, under walls, roads and other pipes) or run raised on steel supports. Joined pipes are one net with a flow, as
// in a factory game: nothing is simulated inside them. Machines join at their ports. Valves split a line; an open valve at a
// line's end pours out, water into the flood layer. A broken pipe spews what it carries until the nearest valves shut.
//
// OIL: tar patches on the ground, pump jacks over them, the refinery that makes plastic, gas and chemfuel, the gas power
// plant, and the tanks of a fuel depot. Amounts are units (one is a cubic metre); a machine's rates are units a game day.

enum class Fluid : uint8_t { Crude, Water, Gas, Fuel };  // Fuel is chemfuel
inline constexpr int kFluidCount = 4;
COLONY_API const char* fluidName(Fluid fluid);
COLONY_API bool fluidFromName(const std::string& name, Fluid& out);

enum class OilRole : uint8_t {
    None,
    Pipe,        // lies on the ground
    Valve,       // a pipe with a wheel: shut, it splits the line
    Buried,      // where a pipe goes under the ground: joins the next one that faces it on the same line
    Post,        // a steel support with the pipe on top: spans to the next one on the same line
    PumpJack,
    WaterPump,
    Refinery,
    PowerPlant,  // burns gas for power
    Tank,
    FuelPump,    // fills the colony's vehicles that stand near it
};

// What a Things def's `oil` field says, read once per def. Rates are units a game day.
struct OilPort {
    Fluid fluid = Fluid::Crude;
    CellPos cell;     // the cell of the footprint it is on, as placed facing North
    CellPos way;      // and the side it looks out of, one cell
};

struct OilSpec {
    OilRole role = OilRole::None;
    Fluid fluid = Fluid::Crude;         // a tank's
    std::vector<OilPort> ports;         // where pipes join it
    int reach = 0;                      // a buried or raised pipe: cells to the next one, at most
    double perDay = 0.0;                // pump jack: crude; water pump: water; power plant: gas burnt at full power
    double capacity = 0.0;              // a tank without a `fuel` field (gas): units; a refinery: how much of a product waits inside
    int waterReach = 3;                 // water pump: cells in front of it its hose reaches
    // Refinery, per unit of crude:
    double water = 0.0;
    double makesFuel = 0.0;
    double makesPlastic = 0.0;
    double makesGas = 0.0;
    // When it goes up: the reach of the fireball with a full tank (m), and how much of that an empty one keeps.
    double blast = 0.0;
    double emptyBlast = 0.3;
    double blastDamage = 0.0;           // of the part that breaks things
    double fillReach = 0.0;             // fuel pump: how near a vehicle must stand, metres
    bool barrel = false;                // an item: drums that burn and burst (Chemfuel, CrudeOil)
};

// On every building whose def has an `oil` field.
struct OilPart {
    double held = 0.0;     // a gas tank's gas; a pump jack's crude waiting for a barrel; a refinery's chemfuel waiting
    double plastic = 0.0;  // a refinery's plastic waiting
    bool open = true;      // a machine's own valve: shut, it takes and gives nothing
    uint8_t valve = 0;     // a valve: 0 opens by itself when both its sides are joined, 1 open, 2 shut (the player's word)
    bool autoShut = true;  // a valve: shuts by itself when the pipe beside it breaks, and opens again once it is mended
    bool tripped = false;  // it did

    // Worked out every second or when pipes change; not saved, not hashed.
    float flow = 0.0f;     // 0 to 1: how hard it works now (a pump jack's stroke, the plant's burners)
    uint8_t arms = 0;      // pipes: bit per side (1 north, 2 east, 4 south, 8 west) something joins; 16 a buried or raised link
    uint8_t span = 0;      // a raised pipe: cells to the next support north or east of it, 0 none
    bool shut = false;     // a valve: shut now
    float flare = 0.0f;    // refinery: 0 to 1, the share of its gas burnt off at the flare
    float throughput = 0.0f;  // units a day through it now
    std::array<int, kFluidCount> net{{-1, -1, -1, -1}};  // index into nets()
    const char* why = nullptr;  // why it stands still, in plain words
};

struct TarPatch {
    float x = 0.0f;  // centre, map metres
    float y = 0.0f;
    float radius = 2.4f;
    uint32_t seed = 0;  // its outline (the same rule here and in Unreal: tarEdge)
};

// How far a patch's edge lies from its centre in a direction (radians): a lobed pool, not a disc.
COLONY_API float tarEdge(const TarPatch& patch, float angle);

// Where a pipe pours out: broken, or an open valve at its end. Spills go on until it is mended or shut off.
struct OilLeak {
    CellPos cell;
    bool outlet = false;             // an open end, not a break
    std::vector<CellPos> from;       // the pipes that were joined to the broken one (an outlet: the valve itself)
    int seconds = 0;                 // since it broke
    bool burning = false;
    float gas = 0.0f;                // seconds of unburnt gas hanging about it
    float left = 0.0f;               // seconds the pipe's own contents still run
    Fluid fluid = Fluid::Water;
    float strength = 0.0f;           // 0 (nothing comes) to 1 (a full jet) in the last second
};

struct OilNet {
    Fluid fluid = Fluid::Water;
    bool any = false;                // something gives it a fluid
    std::vector<Entity> machines;    // in id order
    int pipes = 0;
    bool atEdge = false;     // a pipe of it stands on the map's last cells: it can go on to another map
    // As of the last second, units a day; stored and capacity in units.
    double supply = 0.0;
    double demand = 0.0;
    double stored = 0.0;
    double capacity = 0.0;
};

struct OilNumbers {
    double leakPerDay = 1700.0;    // units a day out of a broken pipe, if that much comes: 20 litres a second
    double outletPerDay = 1700.0;  // and out of an open end
    int leakRuns = 25;             // seconds a broken pipe's own contents run
    int valveSeconds = 40;         // from the break until the nearest valves are shut
    double sparkChance = 0.35;     // that the hit that breaks a gas pipe also lights it
    int patches = 3;
    double patchRadiusMin = 2.0;
    double patchRadiusMax = 2.9;
    double patchApart = 8.5;       // metres from the field's middle to a patch's
    double waterClear = 25.0;      // metres from any water
    double centreClear = 60.0;     // metres from the map's middle, where games start
    double centreMost = 220.0;     // and at most this far on the start map, inside the people's first work square
    double edgeClear = 24.0;
    double otherTileChance = 0.15; // other tiles that have a field
    int barrelBatch = 10;          // crude is drummed this many units at a time
    int fuelBatch = 25;
    int plasticBatch = 5;
    int pileStacks = 2;            // products wait inside once this many stacks lie beside the machine
    double barrelRadius = 1.1;     // RimWorld's chemfuel: 1.1 m, plus the root of 0.037 per unit in the stack
    double barrelPerUnit = 0.037;
    double barrelDamage = 10.0;
    double barrelBreak = 0.333;    // it goes up below this share of its hit points
    static OilNumbers read(const DefDatabase& defs);
};

// Something about to go up: a drum, a tank, a gas pipe.
struct OilBlast {
    float x = 0.0f;
    float y = 0.0f;
    float z = 0.0f;
    int level = 0;
    float radius = 0.0f;   // of the fireball
    float damage = 0.0f;
    float breaks = 0.0f;   // damage of the blast that breaks things (half the fireball's reach); 0 for flames only
    int steps = 0;         // until it does
};

struct OilSaved {
    std::vector<TarPatch> patches;
    std::vector<OilLeak> leaks;
    std::vector<OilBlast> blasts;
};

// Whether a tile of the world has an oil field: the start tile and the city always, others by chance from the world's seed.
COLONY_API bool oilFieldOnTile(const World& world, const DefDatabase& defs, int tile);

class COLONY_API OilSystem {
public:
    OilSystem(Map& map, Things& things, Plants& plants, PowerGrid& power, CombatSystem& combat, const DefDatabase& defs);

    void setFire(Fire* fire) { fire_ = fire; }
    void setFlood(Flood* flood) { flood_ = flood; }
    // Whether a cell still takes water: an open valve aimed at a full pool stops by itself (Pools.h).
    void setTakesWater(std::function<bool(CellPos)> takes) { takesWater_ = std::move(takes); }
    void setFilth(std::function<void(CellPos, const char*)> spill) { spill_ = std::move(spill); }
    // Plans a valve in place of a pipe. False, with the reason, if it can't.
    void setPlanValve(std::function<bool(CellPos, std::string&)> plan) { planValve_ = std::move(plan); }
    // Puts `count` of an item round a building.
    void setDrop(std::function<void(DefId, int, const CellRect&)> drop) { drop_ = std::move(drop); }
    // The fuel pump: gives vehicles within reach (m) of a point up to `most` chemfuel; returns how much went in.
    void setFillVehicles(std::function<double(float, float, float, double)> fill) { fillVehicles_ = std::move(fill); }

    const OilNumbers& numbers() const { return numbers_; }
    const OilSpec& spec(DefId def) const;
    const OilSpec& specOf(Entity building) const;

    // ---- Tar
    const std::vector<TarPatch>& patches() const { return patches_; }
    // Finds dry open ground for a field and lays its patches (the plants in them die). `near` is where to look first, if the
    // map has a place for it. False when the map has no room. `homeMap`: keeps it within the people's reach.
    bool placeField(uint64_t seed, bool homeMap, const CellPos* near = nullptr);
    void addPatch(const TarPatch& patch);
    int patchAt(CellPos c) const;  // index into patches(), -1 for none
    // Why a building can't go there as far as oil goes: a pump jack needs its wellhead in a tar patch nobody pumps, a water
    // pump water before it, and nothing else but pipes stands on tar. Empty when it can.
    std::string whyNotBuild(DefId def, const CellRect& rect, Rot4 rot) const;
    // The cell under a pump jack's horse head.
    static CellPos wellCell(const CellRect& rect, Rot4 rot);

    // ---- Pipes and machines
    void update();                 // the nets again if a building came or went
    void step(int64_t second);     // one game second
    void stepBlasts(uint64_t seed);  // what is due to go up (every step)
    const std::vector<OilNet>& nets() const { return nets_; }
    const std::vector<OilLeak>& leaks() const { return leaks_; }
    // The net a pipe is in, or that a machine's port of this fluid is on; null for none.
    const OilNet* netOf(Entity building, Fluid fluid = Fluid::Water) const;
    bool isPipe(DefId def) const { return pipeRole(spec(def).role); }
    static bool pipeRole(OilRole role) { return role == OilRole::Pipe || role == OilRole::Valve || role == OilRole::Buried || role == OilRole::Post; }
    // 0 to 1 of a gas power plant's full output (PowerGrid::setOutputShare); 1 for every other building.
    double powerShare(Entity building) const;
    double storedIn(Entity tank) const;
    double capacityOf(Entity tank) const;

    // ---- Danger
    // Buildings and barrels about to be destroyed by damage or fire (CombatSystem::setBeforeDestroy).
    void onDestroy(Entity thing);
    // A shot's way this step, against the drums that lie about: where along it (0 to 1) and which it meets first.
    bool shotMeets(float x0, float y0, float z0, float x1, float y1, float z1, float& t, Entity& barrel) const;
    void hurtBarrel(Entity barrel, float damage);
    // Every blast shakes the drums near it.
    void burst(const Explosion& explosion);
    int pendingBlasts() const { return static_cast<int>(blasts_.size()); }

    // ---- The panel (Facilities links it)
    std::vector<std::string> lines(Entity building) const;
    std::vector<FacilityAction> actions(Entity building) const;
    bool command(Entity building, const std::string& action, std::string& error);

    OilSaved saved() const { return OilSaved{patches_, leaks_, blasts_}; }
    bool restore(const OilSaved& saved, std::string& error);
    void hashState(StateHasher& h) const;
    void hashThing(Entity e, StateHasher& h) const;

private:
    struct Node {
        Entity entity = kNoEntity;
        CellPos cell;
        OilRole role = OilRole::Pipe;
        Rot4 rot = Rot4::North;
        std::vector<int> links;  // joined pieces, valves counted as open
        int ports = 0;
        CellPos portWay;         // towards the last port that joins it
    };

    void rebuild();
    int nodeAt(CellPos c) const;
    void stepValves(int64_t second);
    void stepLeaks(int64_t second);
    void breakPipe(Entity pipe);
    bool works(Entity building, const OilPart& part) const;  // valve open, powered
    double take(Entity tank, double want);
    double put(Entity tank, double have);
    bool pileFull(const CellRect& rect, DefId item) const;
    void addBlast(Entity thing, float radius, float damage, float breaks);

    Map& map_;
    Things& things_;
    Plants& plants_;
    PowerGrid& power_;
    CombatSystem& combat_;
    const DefDatabase& defs_;
    Fire* fire_ = nullptr;
    Flood* flood_ = nullptr;
    std::function<bool(CellPos)> takesWater_;
    std::function<void(CellPos, const char*)> spill_;
    std::function<bool(CellPos, std::string&)> planValve_;
    std::function<void(DefId, int, const CellRect&)> drop_;
    std::function<double(float, float, float, double)> fillVehicles_;
    OilNumbers numbers_;
    std::vector<OilSpec> specs_;  // per def id
    OilSpec none_;
    DefId crude_;
    DefId chemfuel_;
    DefId plastic_;
    DefId burn_;
    DefId bomb_;

    std::vector<TarPatch> patches_;
    std::vector<OilNet> nets_;
    std::vector<Node> nodes_;       // every pipe, in id order
    std::unordered_map<uint64_t, int> nodeAt_;
    std::vector<OilLeak> leaks_;
    bool dirty_ = false;
    std::vector<Entity> machines_;  // every oil building that is not a pipe, in id order
    std::vector<OilBlast> blasts_;
    uint64_t buildingChanges_ = 0;
    bool built_ = false;
};

}  // namespace colony
