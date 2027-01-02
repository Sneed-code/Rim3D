#include "ColonySim/Blizzard.h"
#include "ColonySim/FrostNova.h"
#include "ColonySim/Waves.h"
#include "ColonySim/Sim.h"
#include "ColonySim/Attendants.h"
#include "ColonySim/MechClusters.h"
#include "ColonySim/TerrainDress.h"
#include "ColonySim/TerrainRules.h"
#include "ColonySim/Oil.h"
#include "ColonySim/BodyBuild.h"
#include "ColonySim/Pools.h"
#include "ColonySim/Procgen.h"
#include "ColonySim/Magnet.h"
#include "ColonySim/MechWarfare.h"
#include "ColonySim/Landings.h"
#include "ColonySim/Replay.h"
#include "ColonySim/OuterLand.h"
#include "ColonySim/Outland.h"
#include "ColonySim/Caravans.h"
#include "ColonySim/ShipDeck.h"
#include "ColonySim/Sites.h"
#include "ColonySim/Arena.h"
#include "ColonySim/CityGround.h"
#include "ColonySim/CityDamage.h"
#include "ColonySim/CityLife.h"
#include "ColonySim/Errands.h"
#include "ColonySim/TownChildren.h"
#include "ColonySim/TransportPods.h"

#include "ColonySim/Animals.h"
#include "ColonySim/Breeding.h"
#include "ColonySim/Apparel.h"
#include "ColonySim/BodyMotion.h"
#include "ColonySim/Drugs.h"
#include "ColonySim/Bills.h"
#include "ColonySim/Colonist.h"
#include "ColonySim/Construction.h"
#include "ColonySim/Defs.h"
#include "ColonySim/Dread.h"
#include "ColonySim/Convoys.h"
#include "ColonySim/RoadTraffic.h"
#include "ColonySim/Economy.h"
#include "ColonySim/Departments.h"
#include "ColonySim/DeepResources.h"
#include "ColonySim/Designations.h"
#include "ColonySim/Doors.h"
#include "ColonySim/Explosives.h"
#include "ColonySim/Burials.h"
#include "ColonySim/Wires.h"
#include "ColonySim/Binders.h"
#include "ColonySim/Boats.h"
#include "ColonySim/Fishing.h"
#include "ColonySim/Facilities.h"
#include "ColonySim/SpecialWork.h"
#include "ColonySim/Artillery.h"
#include "ColonySim/Defense.h"
#include "ColonySim/Farming.h"
#include "ColonySim/FieldCare.h"
#include "ColonySim/Falls.h"
#include "ColonySim/Fighters.h"
#include "ColonySim/Filth.h"
#include "ColonySim/BaseWear.h"
#include "ColonySim/Gatherings.h"
#include "ColonySim/Grime.h"
#include "ColonySim/Fire.h"
#include "ColonySim/Flight.h"
#include "ColonySim/Gaze.h"
#include "ColonySim/WallRun.h"
#include "ColonySim/Airdrop.h"
#include "ColonySim/Glide.h"
#include "ColonySim/GlideWay.h"
#include "ColonySim/Gas.h"
#include "ColonySim/Flood.h"
#include "ColonySim/Traits.h"
#include "ColonySim/Floors.h"
#include "ColonySim/Roads.h"
#include "ColonySim/Fuel.h"
#include "ColonySim/Raids.h"
#include "ColonySim/Highway.h"
#include "ColonySim/Railway.h"
#include "ColonySim/Squads.h"
#include "ColonySim/Allies.h"
#include "ColonySim/Commander.h"
#include "ColonySim/Haunts.h"
#include "ColonySim/Hunter.h"
#include "ColonySim/Rifts.h"
#include "ColonySim/Health.h"
#include "ColonySim/Holes.h"
#include "ColonySim/Levitate.h"
#include "ColonySim/Loot.h"
#include "ColonySim/Spoilage.h"
#include "ColonySim/Crafting.h"
#include "ColonySim/Repair.h"
#include "ColonySim/Temperature.h"
#include "ColonySim/Hash.h"
#include "ColonySim/Areas.h"
#include "ColonySim/Landing.h"
#include "ColonySim/StarPorts.h"
#include "ColonySim/Starship.h"
#include "ColonySim/AirTraffic.h"
#include "ColonySim/Aircraft.h"
#include "ColonySim/Husbandry.h"
#include "ColonySim/JobTitles.h"
#include "ColonySim/Jobs.h"
#include "ColonySim/JoinedWorld.h"
#include "ColonySim/Lights.h"
#include "ColonySim/Inspirations.h"
#include "ColonySim/Travel.h"
#include "ColonySim/MentalBreaks.h"
#include "ColonySim/Mineables.h"
#include "ColonySim/Mood.h"
#include "ColonySim/Recreation.h"
#include "ColonySim/Cover.h"
#include "ColonySim/Social.h"
#include "ColonySim/Medicine.h"
#include "ColonySim/Surgery.h"
#include "ColonySim/Prisoners.h"
#include "ColonySim/Protagonist.h"
#include "ColonySim/Quests.h"
#include "ColonySim/Ship.h"
#include "ColonySim/Research.h"
#include "ColonySim/Riding.h"
#include "ColonySim/Resonance.h"
#include "ColonySim/Patch.h"
#include "ColonySim/Abilities.h"
#include "ColonySim/Spells.h"
#include "ColonySim/Flung.h"
#include "ColonySim/Cyclone.h"
#include "ColonySim/LavaField.h"
#include "ColonySim/Volcano.h"
#include "ColonySim/Gravity.h"
#include "ColonySim/Portals.h"
#include "ColonySim/Surge.h"
#include "ColonySim/Meteors.h"
#include "ColonySim/Martial.h"
#include "ColonySim/Push.h"
#include "ColonySim/Spares.h"
#include "ColonySim/AbilityTuning.h"
#include "ColonySim/Frost.h"
#include "ColonySim/Roots.h"
#include "ColonySim/Talents.h"
#include "ColonySim/TalkScene.h"
#include "ColonySim/EggLaying.h"
#include "ColonySim/TownLife.h"
#include "ColonySim/TownGen.h"
#include "ColonySim/Towns.h"
#include "ColonySim/Trade.h"
#include "ColonySim/Troops.h"
#include "ColonySim/Needs.h"
#include "ColonySim/GearShown.h"
#include "ColonySim/Genes.h"
#include "ColonySim/Looks.h"
#include "ColonySim/MapFeatures.h"
#include "ColonySim/MapRoads.h"
#include "ColonySim/Melee.h"
#include "ColonySim/Movement.h"
#include "ColonySim/BodyMass.h"
#include "ColonySim/Solids.h"
#include "ColonySim/Parkour.h"
#include "ColonySim/TakeCover.h"
#include "ColonySim/OtherMaps.h"
#include "ColonySim/Executions.h"
#include "ColonySim/PawnCarry.h"
#include "ColonySim/PlayerParty.h"
#include "ColonySim/Plants.h"
#include "ColonySim/Power.h"
#include "ColonySim/Regions.h"
#include "ColonySim/RoomStats.h"
#include "ColonySim/Rooms.h"
#include "ColonySim/SkyRocks.h"
#include "ColonySim/Snapshot.h"
#include "ColonySim/Monsters.h"
#include "ColonySim/LairLife.h"
#include "ColonySim/Mounds.h"
#include "ColonySim/StockKeeper.h"
#include "ColonySim/Things.h"
#include "ColonySim/Thrown.h"
#include "ColonySim/Topple.h"
#include "ColonySim/RoofCollapse.h"
#include "ColonySim/PitchedRoofs.h"
#include "ColonySim/GlassHouses.h"
#include "ColonySim/UpperFloors.h"
#include "ColonySim/Water.h"
#include "ColonySim/Weather.h"
#include "ColonySim/Wildlife.h"
#include "ColonySim/Windows.h"
#include "ColonySim/WorkTools.h"
#include "ColonySim/WorkFlights.h"
#include "ColonySim/Zones.h"
#include "ColonySim/Disasters.h"
#include "ColonySim/Letters.h"
#include "ColonySim/Narrator.h"
#include "ColonySim/Nests.h"
#include "ColonySim/Customs.h"
#include "ColonySim/Caller.h"
#include "ColonySim/NatureEvents.h"
#include "ColonySim/Trains.h"
#include "MovementSystem.h"
#include "WoundViews.h"

#include <algorithm>
#include <set>
#include <type_traits>
#include <variant>
#include <chrono>
#include <cmath>
#include <cctype>
#include <cstdlib>
#include <utility>

namespace colony {

namespace {
// A wall climb drawn (docs/design/climbing.md): the body against the face this far from the middle of the
// cell in front, and its feet this far under the top when its hands reach the edge. Walls are 0.25 m thick since
// 2026-12-14 (wall-kits.md), so the face is 0.125 m further from the cell in front than with the old 0.5 m walls (0.28).
constexpr float kSimWallFace = 0.405f;
constexpr float kSimWallHang = 1.1f;

// Metal to weld (the snapshot's `welding`): stuff whose stuffProps.categories hold Metallic.
bool simIsMetal(const DefDatabase& defs, DefId stuff) {
    if (!stuff.valid()) {
        return false;
    }
    const Def& def = defs.get(stuff);
    for (size_t i = 0; i < def.count("stuffProps.categories"); ++i) {
        if (def.textAt("stuffProps.categories", i) == "Metallic") {
            return true;
        }
    }
    return false;
}
}  // namespace

namespace {

// Who last hurt a pawn with a bullet, blow or blast, and in which step: the kill feed's credit (Sim::creditKills). Not saved:
// it only names a killer on the PawnDied event and changes nothing in the game.
struct SimKillCredit {
    Entity by = kNoEntity;
    int64_t step = 0;
};

bool simKillCountsAsKill(DeathCause cause) {
    switch (cause) {
        case DeathCause::BloodLoss:
        case DeathCause::VitalPartLost:
        case DeathCause::VitalCapacity:
        case DeathCause::Wounds:
        case DeathCause::None:
            return true;
        default:
            return false;  // hunger, cold, heat, drugs, illness, surgery, slaughter, execution: nobody's kill
    }
}

constexpr int64_t kBillUpkeepSeconds = 60;  // "until you have" bills with a restart stock look at their stock this often
constexpr int64_t kSimPlantSlices = 60;      // the hourly plant pass runs over this many steps (G3, docs/design/sim-cost.md)

const DefDatabase& simEmptyDefs() {
    static const DefDatabase empty;
    return empty;
}

std::string simCellText(CellPos c) {
    return "(" + std::to_string(c.x) + ", " + std::to_string(c.y) + ", level " + std::to_string(c.level) + ")";
}

// True if a job holds the thing (reserved, or carried).
bool simJobUses(const JobSystem& jobs, const entt::registry& reg, Entity thing) {
    if (jobs.reservedBy(JobTarget{thing, CellPos{}}) != kNoEntity) {
        return true;
    }
    for (const auto [pawn, carrying] : reg.view<const Carrying>().each()) {
        (void)pawn;
        if (carrying.thing == thing) {
            return true;
        }
    }
    return false;
}

// The world of the settings, or null when it is off (docs/design/world-map.md). A start tile of -1
// is picked here (the scenario's biome, else any tile a colony can start on) and written back into
// the settings, so saves and replays name it.
std::unique_ptr<World> simMakeWorld(SimSettings& settings, const DefDatabase& defs) {
    WorldSettings& w = settings.world;
    if (!w.enabled) {
        return nullptr;
    }
    if (w.seed == 0) {
        w.seed = settings.seed;
    }
    auto world = std::make_unique<World>(World::generate(defs, w.seed, w.width, w.height, w.generator > 0 ? w.generator : World::kPlanetGenerator));
    w.generator = world->empty() ? w.generator : world->generator();
    w.width = world->width();
    w.height = world->height();
    if (world->empty()) {
        return world;
    }
    if (world->homeTile() >= 0) {
        w.seed = world->seed();  // the one world, whatever seed was asked for
        if (w.startTile < 0 && !w.visit) {
            w.startTile = world->homeTile();
        }
    }
    if (w.startTile < 0 && !w.visit) {
        StartCriteria criteria;
        const Def* scenario = settings.scenario.empty() ? nullptr : defs.find("Scenarios", settings.scenario);
        criteria.biome = scenario != nullptr ? scenario->text("biome", "TemperateForest") : "TemperateForest";
        criteria.seed = w.seed;
        w.startTile = world->suggestStartTile(criteria);
        if (w.startTile < 0) {
            criteria.biome.clear();
            w.startTile = world->suggestStartTile(criteria);
        }
    }
    if (w.visit) {
        // Another map (W5): any land a caravan can stand on, or the water that stands for a ship's inside (ShipDeck.h).
        if (!world->chooseVisitTile(w.startTile) && shipDeckAt(*world, defs, w.startTile) != nullptr) {
            world->boardTile(w.startTile);
        }
    } else if (w.startTile >= 0) {
        world->chooseStartTile(w.startTile);  // refused (the tile stays -1) if a colony can't start there
    }
    return world;
}

std::optional<WorldSite> simStartSite(const World* world, bool joined) {
    if (world == nullptr || world->startTile() < 0) {
        return std::nullopt;
    }
    WorldSite site = world->siteFor(world->startTile());
    if (joined) {
        joinedRouteSides(*world, world->startTile(), site);
    }
    return site;
}

// The map's size and seed, how wet the biome makes it (`mapGen` in the Biomes def) and how much of
// it is hills (the world tile's hilliness; flat with no world).
// The sea coast (docs/design/coast-farms.md): forced by the settings, else toward the world tile's sea or lake
// neighbours, more of the map under water the more of them there are.
void simCoast(MapSettings& map, const SimSettings& settings, const std::optional<WorldSite>& site, const TerrainRules& rules) {
    // Reefs need warm sea; a map with no world tile (tools, tests) keeps them.
    map.coastReefs = !site || site->temperature >= rules.coastReefMinTempC;
    if (settings.coastDeg == settings.coastDeg && settings.coastShare > 0.0f) {
        map.coastDeg = settings.coastDeg;
        map.coastShare = settings.coastShare;
        return;
    }
    if (!site) {
        return;
    }
    float vx = 0.0f;
    float vy = 0.0f;
    int count = 0;
    for (int dir = 0; dir < 8; ++dir) {
        if (site->waterEdges[static_cast<size_t>(dir)]) {
            // World north is the map's y = 0 side, as for the roads (MapRoads.cpp).
            const float dx = static_cast<float>(World::kNeighbourDx[dir]);
            const float dy = static_cast<float>(World::kNeighbourDy[dir]);
            const float len = std::sqrt(dx * dx + dy * dy);
            vx += dx / len;
            vy += dy / len;
            ++count;
        }
    }
    if (count == 0 || count == 8 || vx * vx + vy * vy < 1.0e-4f) {
        return;  // inland, or water all round (an island tile keeps its plain land)
    }
    map.coastDeg = std::atan2(vy, vx) * 180.0f / 3.14159265f;
    map.coastShare = rules.coastShareMin + (rules.coastShareMax - rules.coastShareMin) * std::min(1.0f, static_cast<float>(count - 1) / 4.0f);
}

MapSettings simMapSettings(const SimSettings& settings, uint64_t mapSeed, const std::string& biomeName, const DefDatabase& defs,
                           Hilliness hilliness, const TerrainRules& rules, const SkyRockRules& skyRules, const LairRules& lairRules,
                           const std::optional<WorldSite>& site, float skyTown) {
    MapSettings map{settings.mapSize, settings.mapSize, mapSeed, settings.flatMap};
    map.skyTown = skyTown;
    simCoast(map, settings, site, rules);
    map.land = settings.land;
    map.landX = settings.landX;
    map.landY = settings.landY;
    map.terrainRules = rules.names.empty() ? nullptr : &rules;
    map.hills = mapHillShare(static_cast<int>(hilliness));
    map.mountains = mapMountainShare(static_cast<int>(hilliness));
    if (settings.volcano) {
        map.volcano = standingVolcano(settings.mapSize, mapSeed);
        map.plan = nullptr;
    }
    if (site && site->planet) {
        // The world's rivers, where the world has them (docs/design/world-map.md "What a tile gives its map").
        map.worldRiver.on = true;
        map.worldRiver.out = site->riverFlowsTo == kNoDirection ? -1 : site->riverFlowsTo;
        map.worldRiver.cross = site->riverCross;
        for (size_t dir = 0; dir < 8; ++dir) {
            map.worldRiver.size[dir] = static_cast<uint8_t>(site->riverEdges[dir]);
        }
    }
    if (const Def* biome = defs.find("Biomes", biomeName)) {
        map.river = static_cast<float>(biome->number("mapGen.river", 1.0));
        map.marsh = static_cast<float>(biome->number("mapGen.marsh", 1.0));
        map.skyRocks = static_cast<float>(biome->number("mapGen.skyRocks", 0.0));
        map.skyRules = skyRules.on ? &skyRules : nullptr;
    }
    if (settings.insectLair && lairRules.on && !settings.flatMap && !settings.world.visit && settings.mapSize >= lairRules.minMap) {
        map.lairRules = &lairRules;
        map.lairAt = settings.lairAt;
    }
    if (site && site->home && !settings.world.visit) {
        // The atlas names the plan of its start; the first home world keeps "Homeland", for the games saved on it.
        const Def* atlas = settings.world.generator == World::kHomeGenerator ? defs.find("WorldGen", "HomeAtlas") : nullptr;
        map.plan = MapPlan::read(defs, atlas != nullptr ? atlas->text("plan", "Homeland") : "Homeland", map.width, map.height);
        // The one start map keeps a clearing for the insect lair's hole. On a small one it is too small for it: no lair then.
        if (const PlanArea* spot = map.plan != nullptr ? map.plan->area("lair") : nullptr; spot != nullptr && map.lairRules != nullptr && settings.lairAt.x < 0) {
            if (std::min(spot->rx, spot->ry) >= lairRules.rimOut) {
                map.lairAt = CellPos{static_cast<int>(spot->x), static_cast<int>(spot->y), 0};
            } else {
                map.lairRules = nullptr;
            }
        }
    }
    return map;
}

// The round ground a town in the air needs on this map (docs/design/sky-towns.md), 0 where there is none: a visited
// settlement's, or the one of the Debug page's town scene.
float simSkyTown(const SimSettings& settings, const DefDatabase& defs, const World* world) {
    TownPlan plan;
    if (settings.world.visit && world != nullptr) {
        const int tile = settings.world.startTile;
        if (tile >= 0 && tile < world->tileCount() && world->tile(tile).settlement != kNoSettlement &&
            townInTheAir(defs, townStyleOf(defs, world->settlements()[static_cast<size_t>(world->tile(tile).settlement)].faction))) {
            plan = townPlanFor(*world, defs, static_cast<int>(world->tile(tile).settlement), settings.mapSize - 2 * 8);
        }
    } else if (!settings.town.empty() && townInTheAir(defs, settings.town)) {
        plan = planTown(defs, settings.town, townTiers(defs, settings.town) - 1, townDebugSeed(settings.seed));
    }
    return plan.island;
}

// A height that is over every storey and under every floating rock at a point: to ask for the highest thing on the land.
float simUnderRocks(const Map& map, float x, float y) {
    return map.hasSkyLevel() ? map.heightAt(x, y) + static_cast<float>(Map::kLevels + 1) * Map::kLevelHeightM + 10.0f : 1.0e6f;
}

// What the land's own things are seeded by: the game's seed, but on the one start location the tile's, so its ore,
// ruins, roads and plants are the same in every new game.
uint64_t simLandSeed(const SimSettings& settings, const std::optional<WorldSite>& site) {
    return site && site->home ? site->mapSeed : settings.seed;
}

constexpr int kSimWorkMargin = 16;  // metres: a work square this near the map's edge is the whole map
constexpr int kSimDressChunksAStep = 32;  // of the generators' pieces: a 1 km map is looked over in a second

std::unique_ptr<TerrainDress> simTerrainDress(const Map& map, const TerrainRules& rules, const DefDatabase& defs, const std::string& biome) {
    const Def* def = defs.find("Biomes", biome);
    auto dress = std::make_unique<TerrainDress>();
    dress->build(map, rules, map.seed(), def ? static_cast<float>(def->number("plantDensity", 1.0)) : 1.0f);
    return dress;
}

void simHashCell(StateHasher& h, CellPos c) {
    h.add(c.x);
    h.add(c.y);
    h.add(c.level);
}

// Times its scope into the profile, if there is one.
class SimLap {
public:
    SimLap(StepProfile* profile, const char* name) : profile_(profile), name_(name) {
        if (profile_ != nullptr) {
            start_ = std::chrono::steady_clock::now();
        }
    }
    ~SimLap() {
        if (profile_ != nullptr) {
            profile_->add(name_, std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start_).count());
        }
    }
    SimLap(const SimLap&) = delete;
    SimLap& operator=(const SimLap&) = delete;

private:
    StepProfile* profile_;
    const char* name_;
    std::chrono::steady_clock::time_point start_;
};

}  // namespace

// Where wild plants grow back (docs/design/plants.md "Growing back"): open ground nobody uses, in growing weather, and no
// trees close to buildings.
PlantSprout Sim::sproutAllowed(CellPos c) const {
    const float celsius = temperature_->outdoor();
    if (celsius < 5.0f || celsius > 50.0f || !map_.walkable(c) || map_.roof(c) != Roof::None || map_.buildingAt(c) != kNoEntity ||
        floors_->at(c).valid() || roads_->drawnAsRoad(c) || farming_->zoneAt(c) != kNoGrowingZone || zones_->zoneAt(c) != kNoZone) {
        return PlantSprout::Nothing;
    }
    for (int y = c.y - 2; y <= c.y + 2; ++y) {
        for (int x = c.x - 2; x <= c.x + 2; ++x) {
            const CellPos n{x, y, c.level};
            if (map_.inBounds(n) && (map_.buildingAt(n) != kNoEntity || floors_->at(n).valid())) {
                return PlantSprout::Low;
            }
        }
    }
    return PlantSprout::All;
}

void Sim::refreshTerrainDress() {
    terrainDress_->refresh(map_);
    if (procgen_) {
        procgen_->dress().refreshSome(map_, *plants_, *floors_, kSimDressChunksAStep);
    }
}

const TerrainDress& Sim::terrainDress() const {
    return *terrainDress_;
}

Sim::Sim(const SimSettings& settings) : Sim(settings, nullptr) {}

Sim::Sim(const SimSettings& settings, std::shared_ptr<const DefDatabase> defs)
    : Sim(settings, std::move(defs), EmptyStart{}) {
    if (!settings_.flatMap) {
        const auto roads = [this] {
            std::vector<int> thick;
            for (int i = 0; i < map_.width() * map_.height(); ++i) {
                if (map_.roof(map_.cellAt(i)) == Roof::Thick) {
                    thick.push_back(i);
                }
            }
            if (railway_) {
                layRailway(map_, *things_, *plants_, *floors_, *railway_);  // first, so that roads cross it
            }
            if (site_) {
                // The world map's roads come onto the map from the tile's sides (docs/design/roads-bridges.md).
                MapRoadWays ways;
                ways.cross = site_->roadCross;
                ways.rock = site_->planet ? mineables_.get() : nullptr;
                if (railway_) {
                    ways.town = railway_->town;
                    ways.townSize = railway_->townSize;
                    ways.places = railRoadEnds(*railway_, RailRules::read(*defs_));
                }
                std::array<RoadKind, 8> edges = site_->roadEdges;
                if (highway_) {
                    // The highway is laid by itself; the others come to it, and the town has its own road from it.
                    std::replace(edges.begin(), edges.end(), RoadKind::Highway, RoadKind::None);
                    if (highway_->town.x >= 0) {
                        ways.town = highway_->town;
                        ways.townSize = highway_->townSize;
                        ways.places.push_back({highway_->joinX, highway_->joinY});
                        ways.placeRoad = RoadKind::Asphalt;
                    } else if (highway_->joinX >= 0.0f) {
                        ways.town = CellPos{static_cast<int>(highway_->joinX), static_cast<int>(highway_->joinY), 0};
                        ways.townSize = 0;
                    }
                }
                placeMapRoads(map_, *things_, *plants_, *floors_, edges, splitMix64(simLandSeed(settings_, site_) ^ 0x726F6164ULL), ways);
                if (highway_) {
                    std::string why;
                    layHighway(map_, *things_, *plants_, *floors_, *roads_, *highway_, why);
                    if (!why.empty()) {
                        setupErrors_.push_back(why);
                    }
                }
            }
            thick.erase(std::remove_if(thick.begin(), thick.end(), [this](int i) { return map_.roof(map_.cellAt(i)) == Roof::Thick; }), thick.end());
            roofCollapse_->noteOpened(thick);
        };
        const bool ruins = settings_.ruins && procgen_ != nullptr && procgen_->ruins();
        if (ruins) {
            roads();  // first, so no wall of a ruin is left standing in one
            procgen_->buildRuins(map_, *things_, *plants_, *floors_, *upperFloors_, *loot_);
        }
        placeMapFeatures(map_, *things_, splitMix64(simLandSeed(settings_, site_) ^ 0x66656174ULL), ruins ? procgen_.get() : nullptr, floors_.get());
        if (!ruins) {
            roads();
        }
        if (procgen_) {
            procgen_->placeHives(map_, *things_);
        }
    }
    placeOilField();
    // A scenario may land at an hour of the morning (Crash Landed: 7:00, by daylight) instead of midnight. Only the
    // calendar moves: steps still start at 0, which is how the character screen knows the game hasn't begun.
    if (!settings_.scenario.empty() && settings_.startSecond == 0) {
        if (const Def* landing = defs_->find("Scenarios", settings_.scenario)) {
            time_.seconds = static_cast<int64_t>(std::clamp(landing->number("startHour", 0.0), 0.0, 23.0) * kSecondsPerHour);
        }
    }
    placeStockpileAndThings();
    if (!settings_.scenario.empty()) {
        startScenario();
    }
    if (!settings_.world.visit) {
        sites_->placeOwn();  // after the landing and what the story put down; a visited tile's come with makeOtherMap
    }
    if (!settings_.town.empty()) {
        startDebugTown();  // SimTowns.cpp: the Debug page's town scene
    }
    animals_->populate(settings_.wildAnimals);  // after the colonists, so no herd starts on top of them
    rooms_->noteBedOwners();
    rooms_->update();
    power_->update();
    lights_->update();
    roomStats_->refresh();
    refreshTerrainDress();
    if (procgen_) {
        procgen_->dress().refreshAll(map_, *plants_, *floors_);
    }
    weather_->startAt(time_.seconds);  // again, in case the scenario moved the calendar (a morning landing)
}

Sim::Sim(const SimSettings& settings, std::shared_ptr<const DefDatabase> defs, EmptyStart)
    : settings_(settings),
      // No defs: share a static empty database, owned by nobody.
      defs_(defs ? std::move(defs) : std::shared_ptr<const DefDatabase>(std::shared_ptr<const DefDatabase>(), &simEmptyDefs())),
      motionBook_(MotionBook::read(*defs_)),
      world_(simMakeWorld(settings_, *defs_)),
      site_(simStartSite(world_.get(), settings.world.joined)),
      biome_(site_ && !site_->biome.empty() ? site_->biome : std::string("TemperateForest")),
      // On a world the start tile seeds the map, so the same world and tile always give the same map.
      terrainRules_(std::make_unique<TerrainRules>(TerrainRules::read(*defs_))),
      map_(simMapSettings(settings, site_ ? site_->mapSeed : splitMix64(settings.seed ^ 0x6D6170ULL), biome_, *defs_,
                         site_ ? site_->hilliness : Hilliness::Flat, *terrainRules_, SkyRockRules::read(*defs_), LairRules::read(*defs_), site_, simSkyTown(settings, *defs_, world_.get()))),
      railway_(makeRailway()),
      highway_(makeHighway()),
      terrainDress_(simTerrainDress(map_, *terrainRules_, *defs_, biome_)),
      pathfinder_(map_),
      dangerMaps_(map_),
      zones_(std::make_unique<Zones>(map_)),
      things_(std::make_unique<Things>(map_, defs_)),
      plants_(std::make_unique<Plants>(map_, *defs_, splitMix64(simLandSeed(settings, site_) ^ 0x706C616E74ULL), biome_, terrainDress_.get())),
      mineables_(std::make_unique<Mineables>(map_, *defs_, splitMix64(simLandSeed(settings, site_) ^ 0x6D696E65ULL))),
      deepResources_(std::make_unique<DeepResources>(map_, *defs_, splitMix64(simLandSeed(settings, site_) ^ 0x64656570ULL))),
      designations_(std::make_unique<Designations>(map_)),
      movement_(std::make_unique<MovementSystem>()),
      health_(std::make_unique<HealthSystem>(*things_)),
      combat_(std::make_unique<CombatSystem>(*things_, map_, *health_)),
      time_(),
      rng_(splitMix64(settings.seed ^ 0x7061776EULL)),
      groundHash_(map_.contentHash()) {
    fastTravelRules_ = FastTravelRules::read(*defs_);
    if (settings_.land != nullptr && !settings_.flatMap) {
        plants_->followLand(*settings_.land, settings_.landX, settings_.landY);
    }
    if (!settings_.flatMap) {
        // Caves, crash gouges and the jungle: part of the land, so a loaded game makes them again from the seed.
        auto made = std::make_unique<Procgen>(*defs_, map_.seed());
        if (made->shapeLand(map_, *mineables_, *plants_, *terrainDress_, biome_)) {
            procgen_ = std::move(made);
            groundHash_ = map_.contentHash();
        }
    }
    if (map_.hasDeepLevel()) {  // nothing grows round the insect lair's hole (clearsGround reaches no further than its dead ground)
        const CellPos hole = map_.lair().entrance();
        const int reach = static_cast<int>(std::ceil(map_.lair().deadRadius())) + 1;
        for (int y = hole.y - reach; y <= hole.y + reach; ++y) {
            for (int x = hole.x - reach; x <= hole.x + reach; ++x) {
                const CellPos c{x, y, 0};
                if (map_.inBounds(c) && map_.lair().clearsGround(static_cast<float>(x) + 0.5f, static_cast<float>(y) + 0.5f)) {
                    plants_->remove(c);
                }
            }
        }
    }
    plants_->beginNatural();
    mineables_->beginNatural();
    time_.seconds = settings_.startSecond;
    time_.steps = settings_.startSecond;
    time_.dayMinutes = std::clamp(settings_.dayMinutes, kBaseDayMinutes, kMaxDayMinutes);
    if (world_) {
        worldHash_ = world_->hash();
        if (world_->empty()) {
            setupErrors_.push_back("world: no WorldGen def for the settings");
        } else if (!site_) {
            setupErrors_.push_back("world: tile " + std::to_string(settings_.world.startTile) + " can't start a colony");
        }
    }
    // The big city's tile, when its map was made as one (flat): the district's ground, before anything stands on it.
    const CityDistrictSpot spot = world_ && site_ && settings_.world.visit && settings_.flatMap ? cityDistrictAt(*world_, *defs_, site_->tile) : CityDistrictSpot{};
    if (spot.any()) {
        city_ = std::make_unique<CityGround>();
        std::string why;
        if (!stampCity(*defs_, map_, *city_, why, spot.scene, &*site_, &*world_)) {
            city_.reset();
            setupErrors_.push_back("city: " + why);
        } else if (city_->rail.any()) {
            railway_ = std::make_unique<RailLayout>(city_->rail);  // its station, over the streets
        }
        for (int i = 0; i < map_.width() * map_.height(); ++i) {
            plants_->remove(map_.cellAt(i));
        }
    }
    if (world_ && site_ && settings_.world.visit && settings_.flatMap && !city_ && shipDeckAt(*world_, *defs_, site_->tile) != nullptr) {
        shipDeck_ = std::make_unique<ShipDeck>();  // a ship's inside (ShipDeck.h)
        std::string why;
        if (!stampShipDeck(*defs_, map_, *shipDeck_, why, shipDeckAt(*world_, *defs_, site_->tile), world_->seed())) {
            shipDeck_.reset();
            setupErrors_.push_back("ship: " + why);
        }
        for (int i = 0; i < map_.width() * map_.height(); ++i) {
            plants_->remove(map_.cellAt(i));
        }
    }
    joinRails();
    things_->setEventLog(&events_);
    health_->setEventLog(&events_);
    // Wall climbing (docs/design/climbing.md): the outside face of a full-height wall under an upper floor.
    if (const Def* climb = defs_->find("Rules", "ClimbRules")) {
        map_.setWallClimb(static_cast<float>(climb->number("wallSpeedFactor", 0.0)), static_cast<float>(climb->number("wallLengthM", 3.5)));
    }
    woundViews_ = std::make_unique<WoundViews>(*defs_, *health_);
    weather_ = std::make_unique<Weather>(map_, *defs_, splitMix64(settings.seed ^ 0x636C696D617465ULL), "TemperateForest");
    health_->setWorld(&time_.seconds, settings.seed);
    // The start tile's own yearly mean temperature; the seasons and the daily swing are its biome's.
    weather_ = std::make_unique<Weather>(map_, *defs_, splitMix64(settings.seed ^ 0x636C696D617465ULL), biome_,
                                         site_ ? std::optional<double>(site_->temperature) : std::nullopt);
    // The opening clear weather begins when the game does (a scenario's morning landing, a later map's start), not at
    // midnight of day 1: otherwise it could be long over by the first step, which would then start a storm that the
    // HUD names at once while the sky has hardly begun to cloud over.
    weather_->startAt(time_.seconds);
    weather_->setEventLog(&events_);
    movement_->setWeather(weather_.get());
    combat_->setWeather(weather_.get());
    combat_->setPlants(plants_.get());
    combat_->setRock(mineables_.get(), &map_);
    plants_->attachTrunks(&map_);  // trunks are solid: walkers steer round them, paths avoid them
    if (map_.hasSkyLevel()) {
        std::vector<DefId> woods;  // what each kind of tree on a floating top counts as
        if (const Def* sky = defs_->find("Rules", "SkyRocks")) {
            for (size_t i = 0; i < sky->count("trees"); ++i) {
                woods.push_back(defs_->idOf("Things", sky->textAt("trees", i)));
            }
        }
        plants_->attachTopTrees(&map_, woods);
    }
    if (procgen_) {
        procgen_->placeSolids(map_, *mineables_);
    }
    construction_ = std::make_unique<Construction>(map_, *things_, *plants_, *defs_, rng_, events_);
    needs_ = std::make_unique<NeedsSystem>(*things_, *health_, *defs_);
    mood_ = std::make_unique<MoodSystem>(*things_, *needs_, *defs_);
    drugs_ = std::make_unique<DrugSystem>(*things_, *health_, *defs_);
    drugs_->setEventLog(&events_);
    drugs_->registerThoughts(*mood_);
    needs_->setRestFallFactor([this](Entity pawn) { return drugs_->restFallFactor(pawn); });
    apparel_ = std::make_unique<ApparelSystem>(*things_, *combat_, *health_, *defs_);
    apparel_->registerSituations(*mood_);
    health_->registerSituations(*mood_);
    doorNumbers_ = DoorNumbers::read(*defs_);
    doorHead_.assign(defs_->size(), 0);
    for (uint32_t i = 0; i < defs_->size(); ++i) {
        doorHead_[i] = defs_->get(DefId{i}).flag("building.doorHead") ? 1 : 0;
    }
    movement_->setDoors(doorNumbers_);
    pathfinder_.setDoorCost(doorNumbers_.pathCost);
    // RimWorld's tree path cost is in ticks on top of the 13 a step takes a pawn of 4.6 cells a second (60 ticks a
    // second): 42 makes a tree cell cost about 3.2 m more (docs/design/structure-damage.md "Trees in the way").
    pathfinder_.setTreeCost(static_cast<float>(plants_->treePathCostTicks() * 4.6 / 60.0 * defs_->tuning("treePathCost")));
    // Danger-aware paths (docs/design/danger-paths.md): RimWorld's 8 ticks a point of avoid grid over the 13 of a step.
    pathfinder_.setDanger(&dangerMaps_);
    pathfinder_.setDangerCost(static_cast<float>(Pathfinder::kDefaultDangerCost * defs_->tuning("dangerPathCost")));
    rooms_ = std::make_unique<Rooms>(map_, *things_, *defs_);
    rooms_->setHull(shipDeck_ != nullptr);
    mood_->setRooms(rooms_.get());
    floors_ = std::make_unique<Floors>(map_, *defs_);
    roads_ = std::make_unique<Roads>(map_, *defs_);
    pathfinder_.setGroundCosts(&roads_->walkCostLayer());
    filth_ = std::make_unique<Filth>(map_, *things_, *floors_, *defs_, settings.seed);
    baseWear_ = std::make_unique<BaseWear>(map_, *things_, *floors_, *defs_, settings.seed);
    grime_ = std::make_unique<Grime>(map_, *things_, *floors_, *filth_, *defs_);
    grime_->setBodyHeight([this](Entity pawn) { return bodyHeightM(pawn); });
    roomStats_ = std::make_unique<RoomStats>(map_, *things_, *rooms_, *floors_, *filth_, *plants_, *defs_);
    mood_->setRoomStats(roomStats_.get());
    power_ = std::make_unique<PowerGrid>(map_, *things_, *rooms_, *defs_, events_);
    lights_ = std::make_unique<Lights>(map_, *things_, *rooms_, *defs_, time_);
    lights_->setHouseGlow(shipDeck_ ? ShipDeckRules::read(*defs_, shipDeck_->rules.c_str()).glow : 0.0f);
    windows_ = std::make_unique<Windows>(map_, *things_, *defs_);
    // Glass houses (docs/design/glass-houses.md): daylight through the glass roof, irrigation units on power.
    glassHouses_ = std::make_unique<GlassHouses>(map_, *things_, *rooms_, *windows_, *defs_);
    glassHouses_->setEventLog(&events_);
    glassHouses_->setRunning([this](Entity unit) { return power_->running(unit); });
    lights_->setSkyThrough([this](size_t cell) { return glassHouses_->skyShareAtIndex(cell); });
    // The sun for solar panels is the light grid's; a lamp that draws power glows only while it has it,
    // and the lamps are made again when that changes.
    power_->setWind([this](const GameTime&) { return weather_->wind(); });
    power_->setSun([this](const GameTime&) { return static_cast<double>(lights_->skyGlow()); });
    power_->setOnChange([this] { lights_->markDirty(); });
    // A lamp that burns fuel is dark without it (FuelSystem marks the lamps dirty when that changes).
    lights_->setActive([this](Entity building) { return power_->running(building) && (jobs_ == nullptr || jobs_->fuel().lit(building)); });
    movement_->setLights(lights_.get());
    recreation_ = std::make_unique<RecreationSystem>(*things_, *defs_);
    recreation_->setRooms(rooms_.get());
    research_ = std::make_unique<ResearchSystem>(*things_, *defs_);
    medicine_ = std::make_unique<MedicineSystem>(*things_, *defs_);
    surgery_ = std::make_unique<SurgerySystem>(*things_, *defs_, *health_, research_.get());
    talents_ = std::make_unique<TalentSystem>(*things_, *defs_);
    traits_ = std::make_unique<TraitBook>(things_->registry(), *defs_);
    health_->setTraits(traits_.get());
    movement_->setTraits(traits_.get());
    research_->setTraits(traits_.get());
    temperature_ = std::make_unique<TemperatureSystem>(map_, *things_, *rooms_, *health_, *defs_,
                                                       splitMix64(settings.seed ^ 0x74656D70ULL));
    temperature_->setOutdoor(outdoorTemperature());
    temperature_->setGround(groundTemperature());
    mood_->setTemperature(temperature_.get());
    // What a pawn wears widens its comfortable range (C15): cold insulation lowers the minimum, heat raises the maximum.
    // A nudist's trait lowers the minimum too (ours, TraitStats::comfyMinOffset).
    temperature_->setComfortModifier([this](Entity pawn, float& min, float& max) {
        float cold = 0.0f;
        float heat = 0.0f;
        apparel_->insulation(pawn, cold, heat);
        min -= cold;
        max += heat;
        min += traits_->of(pawn).comfyMinOffset;
    });
    // A heater or cooler that draws power pushes heat only while it has it (E5), and one that burns fuel (a campfire, a
    // passive cooler) only while it has some: before, a campfire with no wood left still warmed its room.
    temperature_->setSourceRunning([this](Entity building) { return !things_->holed(building) && power_->running(building) && (jobs_ == nullptr || jobs_->fuel().lit(building)); });
    // A heater or cooler at its target (or a cooler that can do nothing) draws a tenth of its power, as RimWorld's
    // CompTempControl.lowPowerConsumptionFactor.
    temperature_->setDrawFactor([this](Entity building, double factor) {
        const double full = power_->info(things_->registry().get<Thing>(building).def).consumption;
        power_->setDraw(building, factor >= 1.0 ? -1.0 : full * factor);
    });
    spoilage_ = std::make_unique<SpoilageSystem>(map_, *things_, *temperature_, *roomStats_, *defs_,
                                                 splitMix64(settings.seed ^ 0x73706F696CULL));
    spoilage_->setEventLog(&events_);
    // Eating a poisoned meal gives the FoodPoisoning disease (H2); a fresh wound's chance of infection follows how
    // clean the room it was taken in is.
    spoilage_->setPoisonHandler([this](Entity pawn) { health_->contract(pawn, health_->diseaseId("FoodPoisoning")); });
    health_->setCleanliness([this](Entity pawn) {
        const Position* pos = things_->registry().try_get<Position>(pawn);
        return pos != nullptr ? roomStats_->cellCleanliness(cellOf(*pos)) : 0.0f;
    });
    farming_ = std::make_unique<Farming>(map_, *plants_, *zones_, *defs_, events_);
    farming_->setClimate(temperature_.get(), lights_.get());
    farming_->setForecast(
        [this](int64_t seconds) { return outdoorOverride_ ? *outdoorOverride_ : outdoorTemperatureAt(seconds); },
        [this]() { return time_.seconds; });
    plants_->setGrowthModifier([this](size_t cell) { return farming_->growthFactor(cell) * glassHouses_->growthFactorAtIndex(cell); });
    farming_->setPlantSpots(things_.get(), [this](Entity building) { return power_->running(building); });
    plants_->setFertilityOverride([this](size_t cell) { return farming_->spotFertility(cell); });
    plants_->setSprouting([this](size_t cell) { return sproutAllowed(map_.cellAt(static_cast<int>(cell))); });
    plants_->setFloored([this](size_t cell) { return floors_->at(map_.cellAt(static_cast<int>(cell))).valid(); });
    plants_->setGrowsAnytime([this](size_t cell) { return farming_->sunLampLit(cell); });
    zones_->setCellTaken([this](CellPos c) { return farming_->zoneAt(c) != kNoGrowingZone; });
    lights_->setWeather(weather_.get());
    jobs_ = std::make_unique<JobSystem>(map_, *things_, pathfinder_, *zones_, *construction_, *plants_, *mineables_,
                                        *designations_, *defs_, *health_, *needs_, time_, stats_, events_);
    // `race.sightless`: it goes by ear, day or night (the Guess, party-line.md).
    movement_->setDarkSight([this](Entity pawn) {
        const entt::registry& reg = things_->registry();
        return talents_->statAdded(pawn, "darkVision") > 0.0 ||
               (reg.all_of<Fighter, Thing>(pawn) && !reg.any_of<Colonist, Animal>(pawn) && defs_->get(reg.get<Thing>(pawn).def).flag("race.sightless"));
    });
    movement_->setHeldStill([this](Entity pawn) { return things_->struckStill(pawn) || talkHolds(pawn); });
    movement_->setSpeedFactor([this](Entity pawn) { return pawnMoveFactor(pawn); });
    // The race's body size, cached per def (2026-12-21: melee reach asks it per pair every step; the json lookup was
    // a tenth of a big fight's cost).
    combat_->setBodySize([this, sizes = std::vector<float>()](Entity pawn) mutable {
        const float animal = animals_->bodySize(pawn);
        if (animal > 0.0f) {
            return animal;
        }
        const DefId def = things_->registry().get<Thing>(pawn).def;
        if (def.value >= sizes.size()) {
            sizes.resize(static_cast<size_t>(def.value) + 1, -1.0f);
        }
        float& size = sizes[def.value];
        if (size < 0.0f) {
            size = static_cast<float>(defs_->get(def).number("race.baseBodySize", 1.0));
        }
        return size;
    });
    movement_->setBodyHeight([this](Entity pawn) { return bodyHeightM(pawn); });
    movement_->setSolidBody([this](Entity pawn) { return combat_->motion().wreckRadius(pawn); });
    movement_->setBigBodies([this](std::vector<MovementSystem::BodyPost>& posts) {
        const Entity queen = lair_ != nullptr ? lair_->queen() : kNoEntity;
        const entt::registry& reg = things_->registry();
        // Her guards while they stand: the big ones are not walked through either.
        if (lair_ != nullptr) {
            for (const Entity e : lair_->state().brood) {
                const Mover* mover = things_->spawned(e) ? reg.try_get<Mover>(e) : nullptr;
                const Health* health = mover != nullptr ? reg.try_get<Health>(e) : nullptr;
                const float reach = mover != nullptr ? lair_->reachOf(reg.get<Thing>(e).def) : 0.0f;
                if (reach > 1.0f && mover->path.empty() && health != nullptr && !health->dead && health->movingFactor > 0.0f) {
                    const Position& at = reg.get<Position>(e);
                    posts.push_back({e, at.x, at.y, 0.4f * reach, at.level});
                }
            }
        }
        if (convoys_) {  // drawn wagons and the animals before them
            for (const Convoy& c : convoys_->state().convoys) {
                for (const ConvoyCarrier& k : c.carriers) {
                    if (!k.here || k.gone) {
                        continue;
                    }
                    if (k.wagon) {
                        for (const float at : {-0.95f, 0.75f}) {
                            posts.push_back({k.beast, k.x + k.dirX * at, k.y + k.dirY * at, 0.95f, 0});
                        }
                    }
                    if (things_->spawned(k.beast)) {
                        const Position& at = reg.get<Position>(k.beast);
                        posts.push_back({k.beast, at.x, at.y, 0.55f, 0});
                    }
                }
            }
        }
        if (queen == kNoEntity || !things_->spawned(queen)) {
            return;
        }
        // Her front, and the sac behind her (tools/insects/queen.py).
        const Position& pos = reg.get<Position>(queen);
        const Posture* posture = reg.try_get<Posture>(queen);
        const float fx = posture != nullptr ? posture->facingX : 1.0f;
        const float fy = posture != nullptr ? posture->facingY : 0.0f;
        static constexpr float kBody[3][2] = {{0.0f, 0.9f}, {-2.6f, 1.2f}, {-4.4f, 1.1f}};
        for (const auto& b : kBody) {
            posts.push_back({queen, pos.x + fx * b[0], pos.y + fy * b[0], b[1], pos.level});
        }
    });
    // The room a big animal's body takes, how it turns, and who may come right up to it (docs/design/big-animals.md). A
    // rider takes its mount's.
    movement_->setFootprint([this](Entity pawn) {
        const Rider* rider = things_->registry().try_get<Rider>(pawn);
        const AnimalBody body = animals_->body(rider != nullptr && rider->mount != kNoEntity ? rider->mount : pawn);
        return MovementSystem::BodySpan{body.ahead, body.side, body.calm && rider == nullptr};
    });
    movement_->setBodyTurn([this](Entity pawn) {
        const AnimalBody body = animals_->body(pawn);
        return MovementSystem::BodyTurn{body.turnPerStep, body.gather};
    });
    movement_->setAfter([this](Entity who, Entity body) { return animals_->after(who, body); });
    combat_->setOwnTurn([this](Entity pawn) { return movement_->turnedItself(pawn); });
    // How doors move (Doors.h DoorDrive): an autodoor needs power for its speed; a roller door's own motor (`door.motor`) runs
    // on what the building has.
    movement_->setDoorDrive([this](Entity door) {
        const Def& def = defs_->get(things_->registry().get<Thing>(door).def);
        DoorDrive drive;
        drive.speed = std::clamp(static_cast<float>(def.number("door.openSpeedFactor", 1.0)), 0.1f, 20.0f);
        drive.motor = (def.flag("door.motor") || drive.speed > 1.0f) && power_->running(door);
        if (!drive.motor) {
            drive.speed = std::min(drive.speed, 1.0f);
        }
        drive.holdSteps = static_cast<int>(std::ceil(def.number("door.closeDelayTicks", 0.0) * 0.5));
        return drive;
    });
    movement_->setDoorBody([this](Entity pawn) { return combat_->motion().bodyRadius(pawn); });
    movement_->setDoorLitter([this](CellPos c) { return !things_->itemsAt(c).empty(); });
    movement_->setDoorCraft([this](std::vector<DoorCraft>& out) {
        for (const Aircraft& a : aircraft_->all()) {
            const AircraftSpec* spec = aircraft_->spec(a.def);
            if (spec == nullptr || a.z - map_.heightAt(a.x, a.y) > Map::kLevelHeightM) {
                continue;
            }
            const bool friendly = a.faction == kPlayerFaction || fighters_->alliedWithPlayer(static_cast<FactionId>(a.faction));
            for (size_t i = 0; i + 3 < spec->hitSpheres.size(); i += 4) {
                DoorCraft part;
                float z = 0.0f;
                aircraft_->bodyPoint(a, spec->hitSpheres[i], spec->hitSpheres[i + 1], spec->hitSpheres[i + 2], part.x, part.y, z);
                part.radius = spec->hitSpheres[i + 3];
                part.vx = a.vx;
                part.vy = a.vy;
                part.friendly = friendly;
                out.push_back(part);
            }
        }
    });
    // A door with a motor opens ahead for friends only (sneed 2026-12-06): the colony's own pawns and animals, and visitors;
    // not prisoners, raiders or wild animals. Asleep, seated or downed pawns don't walk, so never ask.
    movement_->setDoorOpensAhead([this](Entity door, Entity pawn) {
        const entt::registry& reg = things_->registry();
        const Def& def = defs_->get(reg.get<Thing>(door).def);
        if ((def.number("door.openSpeedFactor", 1.0) <= 1.0 && !def.flag("door.motor")) || !power_->running(door)) {
            return false;
        }
        if (reg.all_of<Prisoner>(pawn)) {
            return false;
        }
        const Faction* side = reg.try_get<Faction>(pawn);
        return side == nullptr || side->id == kPlayerFaction || reg.all_of<Visitor>(pawn);
    });
    health_->setAsleep([this](Entity pawn) {
        const Worker* worker = things_->registry().try_get<Worker>(pawn);
        return worker != nullptr && jobIsLyingDown(worker->job);
    });
    health_->setImmunityBonus([this](Entity pawn) { return jobs_->bedMonitored(jobs_->bedUnder(pawn)) ? 0.02f : 0.0f; });
    jobs_->setLights(lights_.get());
    jobs_->setWindows(windows_.get());
    jobs_->setPower(power_.get());
    jobs_->setRooms(rooms_.get());
    jobs_->setTemperature(temperature_.get());
    jobs_->setResearch(research_.get());
    jobs_->setDeepResources(deepResources_.get());
    jobs_->setMedicine(medicine_.get());
    jobs_->setDrugs(drugs_.get());
    jobs_->setRaining([this] { return weather_->deteriorationFactor() > 1.0f; });
    jobs_->setShared([this](Entity pawn, Entity other, const std::string& use) {
        const Def* rules = defs_->find("Rules", "DrugRules");
        const std::string at = use == "Smoke" ? "leisure.sharedSmoke." : "leisure.sharedDrink.";
        const std::string label = rules != nullptr ? rules->text((at + "label").c_str()) : std::string();
        if (label.empty()) {
            return;
        }
        const float offset = static_cast<float>(rules->number((at + "opinion").c_str(), 0.0));
        const float days = static_cast<float>(rules->number((at + "days").c_str(), 1.0));
        for (const Entity who : {pawn, other}) {
            mood_->remember(who, use == "Smoke" ? "SharedSmoke" : "SharedDrink", time_.seconds);
            social_->remember(who, who == pawn ? other : pawn, label, offset, days, 1);
        }
    });
    jobs_->setSurgery(surgery_.get());
    jobs_->setRoomStats(roomStats_.get());
    jobs_->setTalents(talents_.get());
    jobs_->setTraits(traits_.get());
    // Worn armour's weight, and being exhausted (rest at 0: sneed's -25%), slow work.
    // Cat-strain feel tiredness and hunger a third worse (geneWorsen, docs/design/races.md).
    jobs_->setGearWorkFactor([this](Entity pawn) {
        return combat_->apparelStats().workFactor(things_->registry(), pawn) * geneWorsen(needs_->performanceFactor(pawn), geneDebuff(pawn)) *
               departments_->workFactor(pawn);
    });
    combat_->setPerformance([this](Entity pawn) { return geneWorsen(needs_->performanceFactor(pawn), geneDebuff(pawn)); });
    // Lineage aim: a gene's shooting accuracy, and the drow's in sunlight (outdoors while the sun is up).
    combat_->setAimFactor([this](Entity pawn) {
        const PawnGenes* genes = genesOf(pawn);
        if (genes == nullptr) {
            return 1.0f;
        }
        return genes->effects.shootingAccuracy * (sunlit(pawn, genes->effects) ? genes->effects.sunShootingAccuracy : 1.0f);
    });
    jobs_->setFilth(filth_.get());
    jobs_->setBaseWear(baseWear_.get());
    jobs_->setApparel(apparel_.get());
    jobs_->setSpoilage(spoilage_.get());
    crafting_ = std::make_unique<CraftingSystem>(*things_, *apparel_, *zones_, *defs_, settings.seed);
    jobs_->setCrafting(crafting_.get());
    repair_ = std::make_unique<RepairSystem>(*things_, *apparel_, *combat_, *defs_);
    jobs_->setRepair(repair_.get());
    jobs_->setFarming(farming_.get());
    fire_ = std::make_unique<Fire>(map_, *things_, *plants_, *floors_, *filth_, *rooms_, *temperature_, *health_, *weather_, *defs_,
                                   settings.seed);
    fire_->setEventLog(&events_);
    baseWear_->setFlames(fire_.get(), &jobs_->fuel());
    // Fire-resistant skin (a gene's flammability factor) keeps a pawn from catching fire.
    fire_->setPawnFactor([this](Entity pawn) {
        const PawnGenes* genes = genesOf(pawn);
        return genes != nullptr ? geneStat(*genes, "flammability", 1.0f) : 1.0f;
    });
    // Burns: an Impid's thermal resistance takes 90% off (docs/design/races.md).
    fire_->setPawnHurt([this](Entity pawn, DefId type, float amount, Rng& rng) {
        const PawnGenes* genes = genesOf(pawn);
        return combat_->hurtPawn(pawn, type, amount * (genes != nullptr ? genes->effects.thermalDamage : 1.0f), rng);
    });
    jobs_->setFire(fire_.get());
    map_.setFireLayer(&fire_->layer());
    weather_->setFireDanger([this] { return fire_->danger(); });
    jobs_->setEmergency([this] {
        return raids_->state().alarm || std::any_of(fire_->all().begin(), fire_->all().end(), [this](const auto& burning) {
                   return burning.first < map_.width() * map_.height() && fire_->home(map_.cellAt(burning.first));
               });
    });
    fire_->setShelter([this](CellPos c) { return glassHouses_->sheltered(c); });
    gas_ = std::make_unique<Gas>(map_, *things_, *health_, *defs_, settings.seed);
    gas_->setRoofed([this](CellPos c) { return map_.roof(c) != Roof::None; });
    flood_ = std::make_unique<Flood>(map_, *things_, *defs_);
    flood_->setRoofed([this](CellPos c) { return (c.level == 0 && map_.roof(c) != Roof::None) || map_.floorAbove(c); });
    flood_->setPowered([this](Entity e) { return power_->powered(e); });
    map_.setFlood(flood_.get());
    swimPools_ = std::make_unique<PoolSystem>(map_, *things_, *defs_);
    swimPools_->setFlood(flood_.get());
    swimPools_->setGirth([this](Entity pawn) {
        const PawnLooks* looks = looksOf(pawn);
        BodySliders build;
        build.weight = looks != nullptr ? looks->weight : 0.0f;
        return bodyGirth(build);
    });
    pathfinder_.setPools(&swimPools_->walkCostLayer());
    temperature_->setWaterMost(swimPools_->rules().waterMostC);
    jobs_->setPools(swimPools_.get(), [this](Entity pawn) {
        // A good swim: refreshed, and a little quicker on its feet for a day.
        mood_->remember(pawn, "Swam", time_.seconds);
        things_->registry().emplace_or_replace<SwimFresh>(pawn, SwimFresh{time_.seconds + static_cast<int64_t>(swimPools_->rules().freshSeconds)});
    });
    wireOil();
    map_.cover().setGas(gas_.get());
    jobs_->fuel().setLights(lights_.get());
    // A wood-fired generator makes power only with fuel, and burns it only while it makes power.
    power_->setFuel([this](Entity building) { return jobs_->fuel().lit(building); });
    jobs_->fuel().setBurning([this](Entity building) { return !power_->hasPower(building) || (facilities_ != nullptr && facilities_->kindOf(building) != FacilityKind::None
                                                      ? power_->running(building)
                                                      : power_->stateOf(building) != PowerState::Off);
    });
    mood_->setActiveSkill([this](Entity pawn) { return jobs_->activeSkill(pawn); });
    fighters_ = std::make_unique<FighterSystem>(*things_, map_, *combat_, *health_, *jobs_, pathfinder_, *defs_, time_);
    fighters_->setFire(fire_.get());
    explosives_ = std::make_unique<ExplosiveSystem>(*things_, map_, *combat_, *health_, *defs_);
    fighters_->setExplosives(explosives_.get());
    mentalBreaks_ = std::make_unique<MentalBreakSystem>(*things_, map_, *health_, *fighters_, *jobs_, *mood_, *rooms_,
                                                        pathfinder_, *defs_, time_);
    combat_->setEventLog(&events_);
    combat_->setTalents(talents_.get());
    health_->setTalents(talents_.get());
    talents_->setMoveHook([this](Entity pawn, const TalentSystem::MoveEffect& effect) { talentMoveEffect(pawn, effect.heal, effect.radius, effect.knockSteps); });
    combat_->setTraits(traits_.get());
    explosives_->setEventLog(&events_);
    fighters_->setEventLog(&events_);
    wildlife_ = std::make_unique<WildlifeSystem>(*defs_, world_.get(), world_ != nullptr ? settings_.world.startTile : -1, biome_, settings_.wildAnimals);
    wildlife_->setEventLog(&events_);
    animals_ = std::make_unique<AnimalSystem>(*things_, map_, *plants_, *health_, *defs_, time_,
                                              splitMix64(settings.seed ^ 0x616E696D616C73ULL), biome_);
    animals_->setEventLog(&events_);
    animals_->setWildlife(wildlife_.get());
    animals_->setFields(farming_.get());
    animals_->setFire(fire_.get());
    husbandry_ = std::make_unique<Husbandry>(*things_, map_, *animals_, *health_, *defs_, time_, settings.seed);
    husbandry_->setEventLog(&events_);
    breeding_ = std::make_unique<Breeding>(*things_, map_, *animals_, *husbandry_, *defs_, time_, settings.seed);
    breeding_->setEventLog(&events_);
    breeding_->setClimate(temperature_.get());
    jobs_->setBreeding(breeding_.get());
    animals_->setFemale([this](Entity animal) { return breeding_->female(animal); });
    animals_->setHusbandry(husbandry_.get());
    animals_->setPathfinder(&pathfinder_);
    combat_->setHoldFire([this](Entity shooter, Entity target) { return fighters_ && fighters_->friendInLineNow(shooter, target); });
    combat_->setHarmHook([this](Entity victim, Entity by) {
        if (things_->exists(victim)) {
            things_->registry().emplace_or_replace<SimKillCredit>(victim, SimKillCredit{by, time_.steps});
        }
    });
    combat_->setHurtHook([this](Entity victim, Entity attacker) {
        animals_->hurt(victim, attacker);
        if (fighters_) {
            fighters_->hurt(victim, attacker);
            fighters_->struck(victim, attacker);  // it knows it is under attack (stealth.md)
        }
        if (raids_) {
            raids_->hurt(victim, attacker);
        }
        if (allies_) {
            allies_->hurt(victim, attacker);
        }
        if (trade_) {
            trade_->hurt(victim, attacker);
        }
        if (executions_) {
            executions_->noteHurt(victim, attacker);  // who has a grudge against whom (executions.md)
        }
        if (clusters_) {
            clusters_->hurt(victim);
        }
        if (MechMove* move = things_->registry().valid(victim) ? things_->registry().try_get<MechMove>(victim) : nullptr) {
            move->struck = 90;  // three seconds of "under attack" for a move that answers one
        }
    });
    jobs_->setHusbandry(husbandry_.get());
    jobs_->setCombat(combat_.get());
    jobs_->setAmmo([this](Entity pawn) { return ammoWanted(pawn); }, [this](Entity pawn, DefId item) { return ammoRoom(pawn, item); },
                   [this](Entity pawn, Entity item, std::string& why) { return takeAmmo(pawn, item, why); });
    husbandry_->setHaulerHook([this](Entity animal, bool on) { jobs_->setAnimalHauler(animal, on); });
    // A failed taming turned the animal on its handler: the handler runs (sneed 2026-12-15).
    // The job that tried is still running when this is called, so the run starts after the jobs' step.
    husbandry_->setTameAttackHook([this](Entity handler, Entity) { tameRunners_.push_back(handler); });
    jobs_->setAnimalWorkGate([this](Entity animal) { return animals_->mayWork(animal); });
    raids_ = std::make_unique<RaidSystem>(*things_, map_, *rooms_, *combat_, *health_, *jobs_, *fighters_, *defs_, time_, rng_);
    raids_->setValues(roomStats_.get());
    // Hotter than the pawn can stand, and much hotter than outside: in a heat wave every house is hot, and still a shelter.
    raids_->setTooHot([this](Entity pawn, CellPos cell) {
        float low = 0.0f;
        float high = 0.0f;
        const float t = temperature_->temperatureAt(cell);
        return temperature_->safeRange(pawn, low, high) && t > high && t > temperature_->outdoor() + temperature_->numbers().safeMarginC;
    });
    mood_->setWealth([this] { return raids_->colonyWealth(1.0f); });
    raids_->setEventLog(&events_);
    squads_ = std::make_unique<SquadSystem>(*things_, map_, *fighters_, *health_, *defs_, time_);
    commander_ = std::make_unique<CommanderSystem>(*things_, map_, *fighters_, *health_, *squads_, *raids_, *defs_, time_, settings.seed);
    commander_->setEventLog(&events_);
    raids_->setCommander(commander_.get());
    raids_->setLooksMaker([this](Entity pawn, uint64_t seed, bool female, const std::string& lineage) {
        giveLooks(pawn, seed, female, lineage.empty() ? joinerLineage(seed) : lineage);
    });
    monsters_ = std::make_unique<MonsterSystem>(*things_, map_, *combat_, *health_, *fighters_, *raids_, *animals_, *defs_, time_, rng_);
    mounds_ = std::make_unique<MoundSystem>(*things_, map_, *health_, *fighters_, *animals_, *monsters_, *defs_, time_, rng_);
    mounds_->setEventLog(&events_);
    monsters_->setNests(mounds_.get());
    prisoners_ = std::make_unique<PrisonerSystem>(*things_, map_, *combat_, *health_, *jobs_, *fighters_, *raids_, *defs_, time_, rng_);
    prisoners_->setEventLog(&events_);
    prisoners_->setRooms(rooms_.get());
    trade_ = std::make_unique<TradeSystem>(*things_, map_, *combat_, *fighters_, *health_, *jobs_, *raids_, *defs_, time_, rng_, settings.seed);
    trade_->setEventLog(&events_);
    if (world_ && !settings.world.visit) {  // the colony's: other maps are given it (makeOtherMap)
        economy_ = std::make_unique<Economy>(*world_, *defs_, settings.seed, time_.day());
        economy_->setSwing([this] { return quests_ ? quests_->tuned("economy.swing", 1.0f) : 1.0f; });
        trade_->setEconomy(economy_.get(), world_->startTile());
    }
    if (city_) {  // its people keep to the crowd places round the square
        // A quiet district (the docks) has few places that near: then further out, until there are enough for everybody who lives here.
        const size_t enough = static_cast<size_t>(CityRules::read(*defs_).people) * 3;
        std::vector<CellPos> places;
        std::set<int> apart;
        for (int range = TradeSystem::kCrowdRangeM; apart.size() < enough && range <= map_.width() + map_.height(); range += 40) {
            places.clear();
            apart.clear();
            for (const CrowdPlace& p : city_->places) {
                const int dx = p.cell.x - city_->arrival.x;
                const int dy = p.cell.y - city_->arrival.y;
                if (dx * dx + dy * dy <= range * range) {
                    places.push_back(p.cell);
                    apart.insert(map_.index(p.cell));
                }
            }
        }
        trade_->setCrowdPlaces(std::move(places));
        trade_->setMarketSpots(city_->market);
        trade_->setTownRace([races = cityRaces(*defs_, city_->scene)](uint64_t roll) { return cityRace(races, roll); });
    }
    trade_->setTalents(talents_.get());
    trade_->setRunning([this](Entity building) { return power_->running(building); });
    trade_->setLooksMaker([this](Entity pawn, uint64_t seed, bool female, const std::string& lineage) {
        giveLooks(pawn, seed, female, lineage.empty() ? "Baseline" : lineage);
    });
    raids_->setColdDresser([this](Entity pawn) { dressForCold(pawn); });
    trade_->setColdDresser([this](Entity pawn) { dressForCold(pawn); });
    raids_->setTraitPoints(scenarioTraitPoints());
    trade_->setTraitPoints(scenarioTraitPoints());
    allies_ = std::make_unique<AllySystem>(*things_, map_, *health_, *fighters_, *raids_, *commander_, *trade_, *defs_, time_, rng_);
    allies_->setEventLog(&events_);
    allies_->setHomeFinder([this](const std::string& faction, int& tiles, int& edge) { return nearestHome(faction, tiles, edge); });
    landing_ = std::make_unique<LandingSystem>(*things_, map_, *plants_, *defs_, time_, rng_);
    aircraft_ = std::make_unique<AircraftSystem>(*things_, *combat_, *defs_, rng_);
    // Flying machines (docs/design/aircraft.md): they keep over the highest ground, roof, wall top or rock top; they
    // attack another side's people who are up and fighting; riders must be awake; bullets can hit them.
    aircraft_->setGround([this](float x, float y, float fromZ) {
        // A floating rock under it (docs/design/sky-rocks.md), from the height it flies at; they keep clear of the rest by
        // setSolid.
        if (map_.hasSkyLevel()) {
            const float rock = map_.skyRocks().topAt(x, y, fromZ + 0.5f);
            if (rock == rock && rock < fromZ + 4.0f) {
                return rock;
            }
        }
        int level = 0;
        float z = 0.0f;
        bool floor = true;
        if (parkour_->surfaceBelow(x, y, simUnderRocks(map_, x, y), level, z, floor)) {
            return z;
        }
        const CellPos c{static_cast<int>(std::floor(x)), static_cast<int>(std::floor(y)), 0};
        if (!map_.inBounds(c)) {
            if (settings_.world.joined && map_.outerLand() != nullptr && swimmerFitsAt(map_, x, y, 0.2f, 0)) {
                return map_.heightAt(x, y);  // open land there, as on the map: something with wheels drives on (joined-world.md)
            }
            return map_.outerLand() != nullptr ? map_.heightAt(x, y) + Map::kLevelHeightM : 0.0f;  // the land past the edge (outland.md)
        }
        return map_.heightAt(x, y) + Map::kLevelHeightM;
    });
    if (map_.hasSkyLevel()) {
        aircraft_->setSolid([this](float x, float y, float z) { return map_.skyRocks().solidAt(x, y, z); });
    }
    // Wheels and tracks (doors.md): in at a door and about on the floor inside, whatever roof is over it. A door that isn't
    // open yet stops it like the wall beside it.
    const auto topAt = [this](float x, float y) {
        int level = 0;
        float z = 0.0f;
        bool floor = true;
        return parkour_->surfaceBelow(x, y, simUnderRocks(map_, x, y), level, z, floor) ? z : map_.heightAt(x, y) + Map::kLevelHeightM;
    };
    aircraft_->setRollGround([this, topAt](float x, float y, float z, bool doorsOpen) {
        const CellPos c{static_cast<int>(std::floor(x)), static_cast<int>(std::floor(y)), 0};
        if (!map_.inBounds(c)) {
            if (settings_.world.joined && map_.outerLand() != nullptr && swimmerFitsAt(map_, x, y, 0.2f, 0)) {
                return map_.heightAt(x, y);  // open land on the next tile (joined-world.md)
            }
            return map_.outerLand() != nullptr ? map_.heightAt(x, y) + Map::kLevelHeightM : 0.0f;
        }
        const float land = map_.heightAt(x, y);
        if (z > land + 0.6f * Map::kLevelHeightM) {
            return topAt(x, y);  // up on something
        }
        if (!map_.walkable(c)) {
            return std::max(topAt(x, y), land);
        }
        if (!doorsOpen && map_.passage(c) == Passage::Door) {
            const entt::registry& reg = things_->registry();
            const Door* door = reg.try_get<Door>(map_.buildingAt(c));
            if (door != nullptr && !door->open && door->openFraction(doorNumbers_) < 0.8f) {
                return land + Map::kLevelHeightM;
            }
        }
        return land;
    });
    aircraft_->setBounds(static_cast<float>(map_.width()), static_cast<float>(map_.height()));
    if (settings_.world.joined) {
        aircraft_->setOutside([this](float x, float y) { return outerLand_ != nullptr && swimmerFitsAt(map_, x, y, riding_->rules().craftRadius, 0); });
        combat_->setOverEdge([this](const Projectile& shot) { strays_.push_back(shot); });
    }
    // Star ports (docs/design/star-port.md): the bench's bills for machines wait for its pad, and put the machine there.
    starPorts_ = std::make_unique<StarPortSystem>(*things_, map_, *defs_, *aircraft_);
    airTraffic_ = std::make_unique<AirTraffic>(*things_, map_, *plants_, *defs_, *aircraft_, *landing_, *starPorts_);
    aircraft_->setTraffic(airTraffic_.get());
    landing_->setTaken([this](const CellRect& rect) { return !airTraffic_->freeForShuttle(rect); });
    starPorts_->setRoomAt([this](CellPos c) { return rooms_->roomAtLast(c); });  // a garage's bay is its room; the panel asks too, so nothing is updated here
    jobs_->bills().setGate([this](Entity building, const Recipe& recipe) { return starPorts_->canWork(building, recipe) && facilities_->canGrow(building, recipe) && starship_->canWork(building, recipe); });
    jobs_->bills().setFinisher([this](Entity building, const Recipe& recipe) {
        std::string why;
        starPorts_->finish(building, recipe, why);  // a pad taken meanwhile: the work is lost (rare; the gate waits for it)
        facilities_->grow(building, recipe, why);
        starship_->finish(building, recipe, why);
    });
    aircraft_->setEnemy([this](uint32_t faction, Entity pawn) {
        const entt::registry& reg = things_->registry();
        if (dev_.peace || !reg.valid(pawn) || !reg.all_of<Position, Health>(pawn) || health_->incapacitated(pawn)) {
            return false;
        }
        if (reg.any_of<Visitor, Prisoner>(pawn) || clusterAsleep(reg, pawn)) {
            return false;  // a cluster still asleep is left asleep: one shot wakes all of it
        }
        if (const Animal* animal = reg.try_get<Animal>(pawn)) {
            return animal->temper != AnimalTemper::Calm && faction == kPlayerFaction;
        }
        const FactionId flown = static_cast<FactionId>(faction);
        return fighters_->sideOf(pawn) != (fighters_->alliedWithPlayer(flown) ? kPlayerFaction : flown);
    });
    // A robot's line to its target: a wall, a rock or a roof between holds its fire (robots.md). Near the ground pawns' own
    // cover answers it; from the air, the highest thing under the line every metre and a half.
    aircraft_->setMap(map_);
    aircraft_->setSees([this](float x0, float y0, float z0, float x1, float y1, float z1) {
        if (z0 - z1 < 2.5f) {
            return map_.cover().lineOfSight(Viewpoint{x0, y0, 0, Stance::Standing}, Viewpoint{x1, y1, 0, Stance::Standing});
        }
        if (map_.hasSkyLevel() && map_.skyRocks().hit(x0, y0, z0, x1, y1, z1)) {
            return false;
        }
        const float len = std::hypot(x1 - x0, y1 - y0);
        const int n = std::min(48, static_cast<int>(len / 1.5f));
        for (int i = 1; i < n; ++i) {
            const float t = static_cast<float>(i) / static_cast<float>(n);
            int level = 0;
            float top = 0.0f;
            bool floor = true;
            if (parkour_->surfaceBelow(x0 + (x1 - x0) * t, y0 + (y1 - y0) * t, simUnderRocks(map_, x0 + (x1 - x0) * t, y0 + (y1 - y0) * t), level, top, floor) && top > z0 + (z1 - z0) * t + 0.3f) {
                return false;
            }
        }
        return true;
    });
    fighters_->setMachines([this](FactionId side, float x, float y, float range, FighterMachine& out) {
        if (starshipOwner().starshipInReach(*this, side, x, y, range, out)) {
            return true;
        }
        HostileMachine machine;
        if (!aircraft_->nearestHostile(static_cast<uint32_t>(side), x, y, range, machine)) {
            return false;
        }
        out = FighterMachine{machine.x, machine.y, machine.z, machine.height};
        return true;
    });
    aircraft_->setCanRide([this](Entity pawn) {
        const entt::registry& reg = things_->registry();
        return reg.valid(pawn) && reg.all_of<Position>(pawn) && !health_->incapacitated(pawn);
    });
    combat_->setFieldDeflect([this](Entity target, float fromX, float fromY, uint64_t seed) {
        if (!magFieldUp(target)) {
            return false;
        }
        const entt::registry& reg = things_->registry();
        const Def& def = defs_->get(reg.get<Thing>(target).def);
        const Position& pos = reg.get<Position>(target);
        const float radius = static_cast<float>(def.number("magField.radius", 2.0));
        const float dx = fromX - pos.x;
        const float dy = fromY - pos.y;
        if (dx * dx + dy * dy <= radius * radius) {
            return false;  // fired from inside the field: nothing to bend it
        }
        const float chance = static_cast<float>(def.number("magField.deflect", 0.5));
        return static_cast<float>(splitMix64(seed ^ 0xF1E1DULL) >> 40) / static_cast<float>(1ULL << 24) < chance;
    });
    aircraft_->setDropRider([this](Entity pawn, float x, float y, float fromZ) { putRiderDown(pawn, x, y, fromZ); });
    aircraft_->setThrowRider([this](Entity pawn, float x, float y, float fromX, float fromY, float vx, float vy) {
        throwRiderDown(pawn, x, y, fromX, fromY, vx, vy);
    });
    combat_->setAirTargets(
        [this](float x0, float y0, float z0, float x1, float y1, float z1, Entity launcher, float& t, uint32_t& airId) {
            const Rider* rider = riding_->of(launcher);  // a passenger doesn't shoot its own vehicle
            return aircraft_->hitTest(x0, y0, z0, x1, y1, z1, launcher, t, airId, rider != nullptr ? rider->craft : 0);
        },
        [this](const AirHit& hit) {
            aircraft_->damage(hit.id, hit.amount, hit.by);
            starshipOwner().starshipStruck(*this, hit);
        });
    trade_->setLanding(landing_.get());
    raids_->setLanding(landing_.get());
    landing_->setOnLanded([this](const Shuttle& shuttle) {
        if (shuttle.squad != 0) {
            raids_->disembark(shuttle);
        } else if (shuttle.quest != 0) {
            quests_->shuttleLanded(shuttle.quest, landing_->inside(shuttle), landing_->door(shuttle), static_cast<int>(shuttle.passengers.size()));
        } else {
            trade_->shuttleLanded(shuttle);
        }
    });
    landing_->setOnLost([this](const Shuttle& shuttle) {
        if (shuttle.squad != 0) {
            raids_->landerLost(shuttle);
        } else if (shuttle.quest != 0) {
            quests_->shuttleLost(shuttle.quest);
        }
    });
    landing_->setOnCrash([this](const Shuttle& shuttle, const ShuttleCraft& craft) {
        if (craft.blastRadius <= 0.0f || !craft.blastType.valid()) {
            return;
        }
        Explosion ex;
        ex.x = landing_->centreX(shuttle);
        ex.y = landing_->centreY(shuttle);
        ex.z = map_.heightAt(ex.x, ex.y) + 1.0f;
        ex.radius = craft.blastRadius;
        ex.damage = craft.blastDamage;
        ex.damageType = craft.blastType;
        ex.penetration = 0.2f;
        ex.seed = splitMix64(static_cast<uint64_t>(time_.steps) * 0x9E3779B97F4A7C15ULL ^ shuttle.id);
        combat_->explode(ex);
        fire_->igniteRadius(ex.x, ex.y, 0, craft.blastRadius * 1.5f, 0.35f, time_.steps);  // its fuel, over the grass around
    });
    prisoners_->setTrade(trade_.get());
    trade_->setPrisoners(prisoners_.get());
    jobs_->setPrisoners(prisoners_.get());
    quests_ = std::make_unique<QuestSystem>(*things_, map_, *raids_, *fighters_, *health_, *defs_, time_, rng_);
    quests_->setEventLog(&events_);
    quests_->setLanding(landing_.get());
    quests_->setRelation([this](const std::string& faction) { return static_cast<int>(trade_->relation(faction)); });
    // Whoever joins walked here through this weather, as raiders and traders do.
    quests_->setJoinMaker([this](CellPos cell, uint64_t seed) {
        const Entity pawn = makeJoiner(cell, seed);
        dressForCold(pawn);
        return pawn;
    });
    quests_->setResearchDone([this](const std::string& project) { return research_->isDone(project); });
    // The main story (docs/design/story.md): the scenario names its first chapter.
    if (const Def* scenario = settings_.scenario.empty() ? nullptr : defs_->find("Scenarios", settings_.scenario)) {
        quests_->setStory(scenario->text("story"));
    }
    quests_->setHomeCounter([this](const std::string& what) { return homeCount(what); });
    // To the main character, who may be off on another map (the far places of the story).
    const auto toHer = [this](const std::function<void(Sim&, Entity)>& give) {
        std::vector<Sim*> maps{this};
        for (OtherMap& map : otherMaps_) {
            maps.push_back(map.sim.get());
        }
        for (Sim* map : maps) {
            for (const auto [pawn, colonist] : map->things_->registry().view<const Colonist>().each()) {
                if (colonist.protagonist) {
                    give(*map, pawn);
                    return;
                }
            }
        }
    };
    quests_->setXpGiver([toHer](int64_t amount) {
        toHer([amount](Sim& map, Entity pawn) {
            std::string error;
            map.talents_->addXp(pawn, amount, map.events_, error);
        });
    });
    quests_->setTeacher([this](const std::string& project) {
        std::string error;
        if (!research_->isDone(project) && research_->unlock(project, error)) {
            Event event;
            event.type = EventType::ResearchDone;
            event.def = defs_->idOf("Research", project);
            event.message = project;
            events_.push_back(std::move(event));
        }
    });
    quests_->setPointGiver([toHer](int count) {
        toHer([count](Sim& map, Entity pawn) {
            std::string error;
            map.talents_->addPoints(pawn, count, map.events_, error);
        });
    });
    raids_->setLevel([this] { return mainLevel(); });
    raids_->setThreatTuning([this](const char* key, float usual) { return quests_->tuned(key, usual); });
    // The story's places are the site system's (Sites.h): the home map's tile, or one some hops away.
    quests_->setSites(
        [this](const StorySiteAsk& want, std::string& error) {
            SiteAsk ask;
            ask.key = want.key;
            ask.kind = want.kind;
            ask.tile = want.home && world_ != nullptr ? world_->startTile() : -1;
            ask.minHops = want.minHops;
            ask.maxHops = want.maxHops;
            ask.points = want.threatPoints;
            ask.guards = want.guards;
            ask.bare = want.bare;
            if (want.home) {
                ask.minDistanceM = want.minDistance;
                ask.maxDistanceM = want.maxDistance;
            }
            for (const StorySiteAsk::Item& item : want.items) {
                ask.items.push_back(SiteAsk::Item{item.id, item.thing, item.count});
            }
            for (const StorySiteAsk::Clue& clue : want.clues) {
                ask.clues.push_back(SiteAsk::Clue{clue.id, clue.title, clue.text, clue.extra});
            }
            for (const StorySiteAsk::Use& use : want.uses) {
                ask.uses.push_back(SiteAsk::Use{use.id, use.thing, use.room});
            }
            return askSite(ask, error);
        },
        [this](const std::string& key, StorySiteState& out) {
            const std::optional<SiteStatus> status = siteByKey(key);
            if (!status) {
                return false;
            }
            out.tile = status->tile;
            out.placed = status->mapExists;
            out.x = status->x;
            out.y = status->y;
            out.radius = status->radiusM;
            out.home = world_ == nullptr || status->tile == world_->startTile();
            out.found = status->found;
            out.entered = status->entered;
            out.uses = status->uses;
            out.used = status->used;
            out.cleared = status->cleared;
            out.cluesRead = status->cluesRead;
            out.itemsTaken = status->itemsTaken;
            return true;
        });
    quests_->setFights([this](const Quest& quest, const Def& def, const std::string& path) { return sendFight(quest, def, path); },
                       [this](const Quest& quest, const Def& def, const std::string& path) { return fightOver(quest, def, path); });
    quests_->setReturner([this](const Quest& quest, const Def& def) { return fetchHome(quest, def); });
    quests_->setVillages([this](const StoryVillage& village, int minHops, int maxHops) { return makeVillage(village, minHops, maxHops); },
                         [this](const StoryVillage& village) { return atVillage(village.tile); },
                         [this](const StoryVillage& village) { return chiefOf(village); });
    quests_->setCity([this](const std::string& goal, const std::string& who, const std::string& scene) { return storyCity(goal, who, scene); },
                     [this](int count, bool really) { return storySilver(count, really); });
    quests_->setTalk([this](const std::string& scene, const std::string& who) { return storyTalk(scene, who); });
    ship_ = std::make_unique<ShipSystem>(*things_, *raids_, *defs_, time_);
    ship_->setEventLog(&events_);
    starship_ = std::make_unique<StarshipSystem>(*things_, *raids_, *starPorts_, *aircraft_, *defs_, time_);
    guardPawns();
    starship_->setEventLog(&events_);
    starPorts_->setTaken([this](float x, float y) { return starship_->holdsDock(x, y); });
    airTraffic_->setTaken([this](float x, float y) { return starship_->holdsDock(x, y); });
    aircraft_->setRoomToLand([this](float x, float y, float yaw, float length, float width) { return roomToLand(x, y, yaw, length, width); });
    caravans_ = std::make_unique<CaravanSystem>(*things_, map_, pathfinder_, *health_, *needs_, *defs_, time_, world_.get());
    caravans_->setEventLog(&events_);
    caravans_->setJobs(jobs_.get());
    caravans_->setSpoilage(spoilage_.get());
    pods_ = std::make_unique<TransportPodSystem>(*things_, map_, pathfinder_, *health_, jobs_->fuel(), *defs_, time_, world_.get());
    pods_->setEventLog(&events_);
    pods_->setJobs(jobs_.get());
    pods_->setLandingSpot([this](CellPos& c) { return landing_->goodsSpot(c); });
    jobs_->setPods(pods_.get());
    // A caravan's pawns sleep on the ground while it rests for the night.
    needs_->setRestingElsewhere([this](Entity pawn) { return caravans_->resting(pawn); });
    needs_->setBedUnder([this](Entity pawn) { return jobs_->bedUnder(pawn); });
    mood_->addSituation("isPrisoner", [this](Entity pawn) { return prisoners_->isPrisoner(pawn) ? 0 : -1; });
    // Night owls like being up at night and not by day (docs/design/mood.md); only pawns that are awake count.
    const auto awakeAt = [this](Entity pawn, bool night) {
        const Worker* worker = things_->registry().try_get<Worker>(pawn);
        if (worker == nullptr || jobIsLyingDown(worker->job)) {
            return -1;
        }
        return mood_->rules().isNightHour(time_.hourOfDay()) == night ? 0 : -1;
    };
    mood_->addSituation("awakeAtNight", [awakeAt](Entity pawn) { return awakeAt(pawn, true); });
    mood_->addSituation("awakeInDay", [awakeAt](Entity pawn) { return awakeAt(pawn, false); });
    mood_->addSituation("noBedroom", [this](Entity pawn) {
        const Entity bed = jobs_->bedOf(pawn);
        if (bed == kNoEntity || !things_->registry().all_of<Position>(bed)) {
            return 0;
        }
        return rooms_->roleAt(cellOf(things_->registry().get<Position>(bed))) == RoomRole::Bedroom ? -1 : 0;
    });
    // A brawler is unhappy with a gun in hand (docs/design/traits.md).
    mood_->addSituation("wieldsRanged", [this](Entity pawn) {
        const Gear* gear = things_->registry().try_get<Gear>(pawn);
        return gear != nullptr && gear->weapon != kNoEntity && things_->registry().valid(gear->weapon) &&
                       combat_->isGun(things_->registry().get<Thing>(gear->weapon).def)
                   ? 0
                   : -1;
    });
    // A pyromaniac enjoys fire: each burning cell within reach counts as two nearby fires, up to four.
    mood_->addSituation("nearFire", [this](Entity pawn) {
        const Position* at = things_->registry().try_get<Position>(pawn);
        if (at == nullptr || fire_->count() == 0) {
            return -1;
        }
        const CellPos here = cellOf(*at);
        constexpr int kPyromaniacFireRadius = 8;
        int units = 0;
        for (int dy = -kPyromaniacFireRadius; dy <= kPyromaniacFireRadius && units < 4; ++dy) {
            for (int dx = -kPyromaniacFireRadius; dx <= kPyromaniacFireRadius && units < 4; ++dx) {
                const CellPos c{here.x + dx, here.y + dy, here.level};
                if (dx * dx + dy * dy <= kPyromaniacFireRadius * kPyromaniacFireRadius && map_.inBounds(c) && fire_->burning(c)) {
                    units += 2;
                }
            }
        }
        return units > 0 ? std::min(units, 4) - 1 : -1;
    });
    combat_->setBeforeDestroy([this](Entity thing) {
        noteWreck(thing);
        jobs_->forget(thing);
        raids_->forget(thing);
        trade_->forget(thing);
        if (convoys_) {
            convoys_->forget(thing);
            traffic_->forget(thing);
        }
        defense_->onDestroy(thing);
        clusters_->wrecked(thing);
        fire_->onDestroy(thing);
        oil_->onDestroy(thing);
        mentalBreaks_->forget(thing);
        caravans_->forget(thing);
        pods_->forget(thing);
    });
    fighters_->setWeather(weather_.get());
    fighters_->setLights(lights_.get());
    fighters_->setStaysAlerted(settings.world.visit);  // another map is a mission site (stealth.md)
    melee_ = std::make_unique<MeleeSystem>(*things_, map_, *combat_, *health_, *defs_, time_,
                                           splitMix64(settings.seed ^ 0x6D656C6565ULL));
    arena_ = std::make_unique<ArenaSystem>(*things_, map_, *trade_, *fighters_, *health_, *melee_, *defs_, time_);
    cityLife_ = std::make_unique<CityLife>(*things_, map_, *trade_, *fighters_, *health_, *defs_, time_);
    cityLife_->setEventLog(&events_);
    trade_->setKept([this](Entity pawn) { return cityLife_->kept(pawn); });
    if (city_ && city_->breaking) {
        cityDamage_ = std::make_unique<CityDamage>(map_, *things_, *health_, *defs_, city_->breaking, city_->originX, city_->originY);
        cityDamage_->setEventLog(&events_);
        CombatSystem::CityHits hits;
        CityDamage* city = cityDamage_.get();
        hits.breakable = [city](CellPos c) { return city->breakable(c); };
        hits.ray = [city](float ax, float ay, float az, float bx, float by, float bz, float& t) { return city->ray(ax, ay, az, bx, by, bz, t); };
        hits.hit = [city](float x, float y, float z, float dx, float dy, float dz, float amount) { return city->hit(x, y, z, dx, dy, dz, amount); };
        hits.blast = [city](float x, float y, float z, float radius, float walls, float things, float edge) { city->blast(x, y, z, radius, walls, things, edge); };
        hits.press = [city](float x, float y, float radius, float pascals, float dirX, float dirY, float low, float high, int most) {
            return city->press(x, y, radius, pascals, dirX, dirY, low, high, most);
        };
        combat_->setCityHits(std::move(hits));
    }
    if (city_) {
        cityLife_->setCity(*city_);
        arena_->setSpots(city_->arena);
        children_ = std::make_unique<TownChildren>(*things_, map_, *trade_, *defs_, time_, splitMix64(settings.seed ^ 0x6368696C64ULL));
        children_->setCity(*city_);
    }
    melee_->setPulled([this](Entity attacker, Entity victim) { return arena_->bout(attacker, victim); });
    melee_->setEventLog(&events_);
    // Elden Ring style melee (souls-combat.md): rolls and raised guards ask the melee system first (stamina, attacks).
    combat_->setRollGate([this](Entity pawn, std::string* why) { return melee_->soulsRollGate(pawn, why); });
    combat_->setRollFacing([this](Entity pawn, float& x, float& y) { return melee_->rollFacing(pawn, x, y); });
    combat_->setGuardGate([this](Entity pawn, std::string* why) { return melee_->soulsGuardGate(pawn, why); });
    fighters_->setMelee(melee_.get());
    parkour_ = std::make_unique<ParkourSystem>(map_, *things_, *melee_, *health_);
    parkour_->setRules(parkourRulesFrom(*defs_));
    falls_ = std::make_unique<FallRule>(*defs_, map_);
    parkour_->setFalls(falls_.get());
    topple_ = std::make_unique<ToppleSystem>(*things_, map_, *defs_);
    jobs_->setTopple(topple_.get());
    combat_->motion().setSolidHit([this](Entity pawn, float dx, float dy) {
        const entt::registry& reg = things_->registry();
        const Position* at = reg.try_get<Position>(pawn);
        const Thing* thing = reg.try_get<Thing>(pawn);
        if (at == nullptr || thing == nullptr || !map_.solids().any(at->level)) {
            return;
        }
        const float speed = std::sqrt(dx * dx + dy * dy) * static_cast<float>(kStepsPerRealSecondAt1x);
        const Entity struck = map_.solids().firstHitFrom(at->x, at->y, at->x + dx, at->y + dy, kPawnRadius * kSolidBodyShare, at->level);
        if (struck != kNoEntity && speed >= static_cast<float>(topple_->numbers().minBumpSpeed)) {
            topple_->bump(struck, dx, dy, bodyMassKg(defs_->get(thing->def)), speed, time_.steps);
        }
    });
    combat_->setBlastHook([this](const Explosion& ex) {
        topple_->blast(ex.x, ex.y, ex.level, ex.radius, ex.damage, time_.steps);
        starshipOwner().starshipBlast(*this, ex);
    });
    falls_->setSpare([this](Entity pawn) { return static_cast<float>(talents_->statAdded(pawn, "fallSafe")); });
    parkour_->setHardLanding([this](Entity pawn, float height, float ux, float uy) { hardLanding(pawn, height, ux, uy); });
    gaitRules_ = gaitRulesFrom(*defs_);
    coverTaker_ = std::make_unique<CoverTaker>(map_, *things_, *health_, *combat_);
    coverTaker_->setRules(coverRulesFrom(*defs_));
    // Lugging a downed pawn by hand (sneed 2026-12-01, pawn-carry.md); the AI's rescues and captures take its lift and lay times.
    pawnCarrier_ = std::make_unique<PawnCarrier>(*things_, *health_, *jobs_);
    pawnCarrier_->setBury([this](Entity pawn, Entity body) {
        const Entity grave = burials_->graveInReach(pawn, body);
        std::string ignored;
        return grave != kNoEntity && facilities_->putIn(grave, body, ignored);
    });
    pawnCarrier_->setRules(pawnCarryRulesFrom(*defs_));
    pawnCarrier_->setPrisoners(prisoners_.get());
    pawnCarrier_->setOwnSide([this](Entity pawn) {
        return fighters_->sideOf(pawn) == kPlayerFaction && !things_->registry().all_of<Prisoner>(pawn);
    });
    pawnCarrier_->setBusyCheck([this](Entity body) {
        const entt::registry& reg = things_->registry();
        if (reg.any_of<Kidnapped, Held, Thrown, ExecutionVictim>(body)) {
            return true;  // carried off, in a beast's jaws or in the air
        }
        for (const auto [pawn, fighter] : reg.view<const Fighter>().each()) {
            if (fighter.mode == FightMode::Rescue && fighter.rescuing == body) {
                return true;
            }
        }
        for (const auto [pawn, worker] : reg.view<const Worker>().each()) {
            if (worker.job.thing == body && (worker.job.type == JobType::Rescue || worker.job.type == JobType::CapturePrisoner)) {
                return true;  // on its way to fetch it, or carrying it
            }
        }
        return false;
    });
    jobs_->setLiftTimes(pawnCarrier_->liftSteps(), pawnCarrier_->laySteps());
    const PawnCarryRules& carries = pawnCarrier_->rules();
    jobs_->setFrontCarry(pawnCarrier_->liftSteps(true), pawnCarrier_->laySteps(true), carries.frontRescue, carries.frontInDanger, carries.frontCapture);
    // Putting downed enemies to death (sneed 2026-12-24, executions.md).
    executions_ = std::make_unique<Executions>(map_, *things_, *health_, *combat_);
    executions_->setRules(executionRulesFrom(*defs_));
    executions_->setEvents(&events_);
    executions_->setSeed(splitMix64(settings.seed ^ 0xDEADULL));
    executions_->setHostile([this](Entity pawn, Entity other) {
        return !things_->registry().any_of<Visitor, Prisoner>(other) && fighters_->sideOf(other) != fighters_->sideOf(pawn);
    });
    executions_->setOwn([this](Entity pawn) { return fighters_->sideOf(pawn) == kPlayerFaction; });
    executions_->setBusy([this](Entity body) {
        const entt::registry& reg = things_->registry();
        if (reg.any_of<Kidnapped, Held, Thrown, Rider>(body) || jobs_->bedUnder(body) != kNoEntity) {
            return true;
        }
        for (const auto [pawn, fighter] : reg.view<const Fighter>().each()) {
            if (fighter.mode == FightMode::Rescue && fighter.rescuing == body && fighter.lifted) {
                return true;
            }
        }
        for (const auto [pawn, worker] : reg.view<const Worker>().each()) {
            if (worker.job.thing == body && (worker.job.type == JobType::Rescue || worker.job.type == JobType::CapturePrisoner)) {
                return true;  // a colonist is on its way to fetch it
            }
        }
        return false;
    });
    executions_->setIdle([this](Entity pawn, float safe) {
        const entt::registry& reg = things_->registry();
        const Fighter* f = reg.try_get<Fighter>(pawn);
        if (f == nullptr || f->mode != FightMode::Fight || f->fallingBack || f->retreat || f->onJob || f->moveOrdered ||
            f->forcedTarget != kNoEntity || f->alert != Alert::Alerted || reg.any_of<Rider, Burning, Gliding, Traverse>(pawn) ||
            (reg.all_of<Melee>(pawn) && reg.get<Melee>(pawn).phase != MeleePhase::Ready)) {
            return false;
        }
        const Position& at = reg.get<Position>(pawn);
        for (const KnownEnemy& k : f->known) {
            if (things_->spawned(k.pawn) && !health_->incapacitated(k.pawn) && k.level == at.level && std::hypot(k.x - at.x, k.y - at.y) < safe) {
                return false;  // someone still fights here
            }
        }
        return true;
    });
    fighters_->setSeed(splitMix64(settings.seed ^ 0x7EA3ULL));  // each fighter's temper (team play)
    upperFloors_ = std::make_unique<UpperFloors>(map_, *rooms_, *things_, plants_.get());
    areas_ = std::make_unique<Areas>();
    jobs_->setAreas(areas_.get());
    if (!settings_.world.visit) {
        // The square people on foot work in (docs/design/areas.md "The work square"); no line on a map it would cover.
        const Def* areaRules = defs_->find("Rules", "AreaRules");
        const int half = areaRules != nullptr ? static_cast<int>(areaRules->number("workHalfM", 0.0)) : 0;
        areas_->setMapSize(map_.width(), map_.height());
        areas_->setWorkHalf(half + kSimWorkMargin < std::min(map_.width(), map_.height()) / 2 ? half : 0);
    }
    departments_ = std::make_unique<DepartmentSystem>(*things_, *jobs_, *areas_, *apparel_, *drugs_, *health_, *defs_, time_);
    stock_ = std::make_unique<StockKeeper>(map_, *things_, jobs_->bills(), *jobs_, *departments_, *plants_, *mineables_, *designations_, *defs_, time_);
    stock_->setFarming(farming_.get());
    jobTitles_ = std::make_unique<JobTitles>(*things_, *jobs_, *departments_, *defs_, time_);
    jobs_->setLeadFactor([this](Entity pawn) { return departments_->workFactor(pawn); });
    roofCollapse_ = std::make_unique<RoofCollapse>(map_, *rooms_, *things_, *health_, *defs_);
    roofCollapse_->setEventLog(&events_);
    roofCollapse_->setInterruptHandler([this](Entity pawn, const std::string& why) { jobs_->interrupt(pawn, why); });
    roofCollapse_->setBeforeDestroy([this](Entity building) { noteWreck(building); });
    construction_->setUpperFloors(upperFloors_.get());
    jobs_->setUpperFloors(upperFloors_.get());
    pitchedRoofs_ = std::make_unique<PitchedRoofs>(map_, *things_, *construction_, *defs_, events_);
    construction_->setPitchedRoofs(pitchedRoofs_.get());
    construction_->setFloors(floors_.get());
    animals_->setMelee(melee_.get());
    animals_->setCombat(combat_.get());
    animals_->setFighters(fighters_.get());
    // Tab picks enemies first (docs/design/focus.md): another side's pawn that isn't a visitor or prisoner, or a mad animal.
    melee_->setHostile([this](Entity pawn, Entity other) {
        const entt::registry& reg = things_->registry();
        if (const Animal* wild = reg.try_get<Animal>(other)) {
            return wild->temper != AnimalTemper::Calm;
        }
        if (reg.any_of<Visitor, Prisoner>(other)) {
            return false;
        }
        return fighters_->sideOf(other) != fighters_->sideOf(pawn);
    });
    // The player's swing without a lock is steered at anyone not on its side (sneed 2026-11-20: "a non-friendly, even
    // neutral"): another faction, a visitor, a wild animal; not its own side, tame animals or prisoners.
    melee_->setNotFriendly([this](Entity pawn, Entity other) {
        const entt::registry& reg = things_->registry();
        if (reg.any_of<Prisoner>(other)) {
            return false;
        }
        if (const Animal* animal = reg.try_get<Animal>(other)) {
            return animal->wild || fighters_->sideOf(other) != fighters_->sideOf(pawn);
        }
        return fighters_->sideOf(other) != fighters_->sideOf(pawn);
    });
    defense_ = std::make_unique<DefenseSystem>(*things_, map_, *combat_, *health_, *power_, *defs_, time_);
    defense_->setEventLog(&events_);
    defense_->setFuel(&jobs_->fuel());
    defense_->setAnimals(animals_.get());
    defense_->setAllies([this](FactionId f) { return fighters_->alliedWithPlayer(f); });
    defense_->setBeforeDestroy([this](Entity thing) {
        jobs_->forget(thing);
        raids_->forget(thing);
        if (convoys_) {
            convoys_->forget(thing);
            traffic_->forget(thing);
        }
        mentalBreaks_->forget(thing);
    });
    fire_->setRunning([this](Entity building) { return power_->running(building); });
    defense_->setOnLearn([this](Entity pawn) { fighters_->replan(pawn); });
    fighters_->setDefense(defense_.get());
    fighters_->setDanger(&dangerMaps_);
    jobs_->setDefense(defense_.get());
    setUpRiding();
    artillery_ = std::make_unique<ArtillerySystem>(*things_, map_, *combat_, *health_, *power_, *jobs_, *defs_, time_);
    artillery_->setRoofCover([this](float x, float y, int level, int& roofLevel, float& roofZ) {
        return pitchedRoofs_ != nullptr && pitchedRoofs_->coverAt(x, y, level, roofLevel, roofZ);
    });
    artillery_->setEventLog(&events_);
    artillery_->setAllies([this](FactionId f) { return fighters_->alliedWithPlayer(f); });
    artillery_->setFuel(&jobs_->fuel());
    raids_->setSiegeParts(construction_.get(), artillery_.get(), &jobs_->fuel());
    fieldCare_ = std::make_unique<FieldCare>(*things_, map_, *health_, *jobs_, *fighters_, *raids_, *defs_, time_);
    party_ = std::make_unique<PlayerParty>(*things_, map_, *health_, *jobs_, *fighters_, *combat_, *riding_, *aircraft_, *pawnCarrier_, *rooms_, *defs_, time_);
    jobs_->setParty(party_.get());
    jobs_->setFieldCare(fieldCare_.get());
    narrator_ = std::make_unique<NarratorSystem>(*raids_, *defs_, time_, settings.seed);
    narrator_->setEventLog(&events_);
    narrator_->setBiome(biome_);
    narrator_->setHold([this] { return eventsHeld(); });
    narrator_->setFight([this] { return homeFought(); });
    narrator_->setTuning([this](const std::string& key, float usual) { return quests_->tuned(key, usual); });
    letters_ = std::make_unique<LetterSystem>(*things_, *defs_, time_);
    loot_ = std::make_unique<LootSystem>(*things_, map_, *defs_, settings.seed);
    lair_ = std::make_unique<LairSystem>(*things_, map_, *health_, *fighters_, *animals_, *monsters_, *loot_, *defs_, time_, rng_);
    lair_->setEventLog(&events_);
    monsters_->setLed([this](Entity e) { return lair_ != nullptr && lair_->owns(e); });
    loot_->setAllies([this](FactionId f) { return fighters_->alliedWithPlayer(f); });
    narrator_->setWorker("ResourcePodCrash", [this](IncidentFiring& f) {
        // Lands near the colony: the middle of the player's colonists, else of the map.
        float sx = 0.0f;
        float sy = 0.0f;
        int n = 0;
        for (const auto [pawn, colonist, pos] : things_->registry().view<const Colonist, const Position>().each()) {
            if (fighters_->factionOf(pawn) == kPlayerFaction && pos.level == 0) {
                sx += pos.x;
                sy += pos.y;
                ++n;
            }
        }
        const CellPos centre = n > 0 ? CellPos{static_cast<int>(sx / static_cast<float>(n)), static_cast<int>(sy / static_cast<float>(n)), 0}
                                     : CellPos{map_.width() / 2, map_.width() / 2, 0};
        Rng rng = loot_->rngFor(0x706F64ULL, time_.seconds);
        std::vector<LootItem> items;
        CellPos where;
        if (!loot_->cargoPod("CargoPod", centre, rng, where, items)) {
            f.error = "no open ground for a cargo pod";
            return false;
        }
        f.hasCell = true;
        f.cell = where;
        f.text = "A cargo pod has crashed nearby, with " + loot_->describe(items) + ".";
        return true;
    });
    customs_ = std::make_unique<CustomsSystem>(*this);
    caller_ = std::make_unique<CallerSystem>(*this, splitMix64(settings.seed ^ 0x63616C6C6572ULL));
    trade_->setCustoms(customs_.get());
    narrator_->setRaidDays([this](const std::string& faction) { return customs_->raidsToday(faction); });
    raids_->setTaker([this](const std::string& faction, Entity captive) { return caller_->take(faction, captive); });
    narrator_->setHostileCheck([this](const std::string& faction) { return trade_->hostile(faction); });
    sites_ = std::make_unique<SiteSystem>(*this);
    shareStory(*this);
    clusters_ = std::make_unique<ClusterSystem>(*this, splitMix64(settings.seed ^ 0x636C7573746572ULL));
    raids_->setUnsafe([this](CellPos cell) { return sites_->unsafe(cell) || clusters_->unsafe(cell); });
    jobs_->setUnsafe([this](CellPos cell) { return sites_->unsafe(cell) || clusters_->unsafe(cell); });
    // A place's gun never leaves, so it counts only where it can hit somebody: behind a wall the wounded are fetched.
    jobs_->setFarDanger([this](const Position& at) {
        return raids_->farFromHomeInDanger(at, fieldCare_->rules().rescueEnemyRadius) || defense_->enemyGunCovers(at);
    });
    jobs_->setDangerNear([this](const Position& at) {
        return raids_->dangerNear(at, fieldCare_->rules().rescueEnemyRadius) || defense_->enemyGunCovers(at);
    });
    errands_ = std::make_unique<ErrandSystem>(*this);
    quests_->setErrands(errands_.get());
    quests_->setBusy([this] { return homeBusy(); });
    raids_->setBusy([this] { return homeBusy(); });
    travellers_ = std::make_unique<TravellerSystem>(*this);
    newcomers_ = std::make_unique<NewcomerSystem>(*this, splitMix64(settings.seed ^ 0x6E6577636F6DULL));
    quests_->setNewcomers(newcomers_.get());
    gatherings_ = std::make_unique<GatheringSystem>(*this);
    jobs_->setGatherings(gatherings_.get());
    quests_->setTravellers(travellers_.get());
    disasters_ = std::make_unique<DisasterSystem>(*narrator_, *power_, *weather_, *plants_, *farming_, *things_, *health_, *mood_,
                                                  *animals_, *fire_, *combat_, map_, *defs_, time_, settings.seed);
    disasters_->setEventLog(&events_);
    disasters_->setCauses([this](DisasterKind kind) { return clusters_->causes(kind); }, [this](bool female) { return std::max(clusters_->droneOn(female), mechDrone()); });
    disasters_->setShelter([this](CellPos c) { return glassHouses_->sheltered(c); });
    setUpVolcano(settings.seed);
    setUpCyclones(settings.seed);
    narrator_->setOfferHold([this] { return homeAttacked() || narrator_->fightHolds(); });
    narrator_->setQuestPace([this] {
        return NarratorSystem::Pace{quests_->tuned("offers.firstDay", 2.0f), quests_->tuned("offers.gapDays", 0.5f), quests_->tuned("offers.chance")};
    });
    narrator_->setWorker("TravellerArrives", [this](IncidentFiring& f) {
        uint32_t id = 0;
        if (!quests_->offerTraveller({}, id, f.error)) {
            return false;
        }
        f.text = quests_->offerText(*quests_->find(id));
        return true;
    });
    narrator_->setWorker("QuestOffer", [this](IncidentFiring& f) {
        uint32_t id = 0;
        if (!quests_->offerRandom(id, f.error)) {
            return false;
        }
        const Quest* quest = quests_->find(id);
        const std::string offer = quest != nullptr ? quests_->offerText(*quest) : std::string();
        f.text = "Quest: " + (!offer.empty() ? offer : std::string("someone has an offer for the colony."));
        return true;
    });
    nature_ = std::make_unique<NatureEvents>(*narrator_, *raids_, *defs_, time_, map_, *things_, *plants_, *animals_, *husbandry_,
                                             *health_, settings.seed);
    nature_->setColonistMaker([this](CellPos cell, uint64_t seed) {
        const Entity pawn = joinColonist(cell, seed);
        dressForCold(pawn);
        return pawn;
    });
    weather_->setConditions([this](int64_t seconds) { return nature_->temperatureOffset(seconds) + clusters_->temperatureOffset(); },
                            [this]() { return nature_->skyFactor() * clusters_->skyFactor(); });
    lights_->setSkyFloor([this]() { return nature_->skyFloor(); });
    // Trouble that other systems carry out (T3): diseases (H2), chitinid infestations and remnant clusters (monsters),
    // and prison breaks (C22). The narrator picks them by their Incidents defs.
    for (const char* name : {"Disease_Flu", "Disease_Plague", "Disease_Malaria", "Disease_SleepingSickness", "Disease_GutWorms",
                             "Disease_MuscleParasites"}) {
        narrator_->setWorker(name, [this, name, seed = settings.seed](IncidentFiring& f) {
            const Def* incident = defs_->find("Incidents", name);
            const DefId disease = health_->diseaseId(incident != nullptr ? incident->text("hediff") : std::string());
            if (!disease.valid()) {
                f.error = "the defs have no such disease";
                return false;
            }
            std::vector<Entity> people;
            for (const auto [pawn, colonist, pos] : things_->registry().view<const Colonist, const Position>().each()) {
                if (fighters_->factionOf(pawn) == kPlayerFaction) {
                    people.push_back(pawn);
                }
            }
            const double fraction = incident->number("maxVictimsFraction", 0.3);
            const int victims = std::max(1, static_cast<int>(std::lround(static_cast<double>(people.size()) * fraction)));
            Rng rng(splitMix64(seed ^ 0x6469736561736ULL ^ static_cast<uint64_t>(time_.seconds)));
            const std::vector<Entity> caught = health_->outbreak(disease, people, victims, rng);
            if (caught.empty()) {
                f.error = "nobody can catch it";
                return false;
            }
            const Position& at = things_->registry().get<Position>(caught.front());
            f.hasCell = true;
            f.cell = cellOf(at);
            f.text = std::string(incident->label()) + ": " + std::to_string(caught.size()) +
                     (caught.size() == 1 ? " colonist has fallen ill." : " colonists have fallen ill.");
            return true;
        });
    }
    narrator_->setWorker("Infestation", [this](IncidentFiring& f) {
        const SpawnWish* wish = raids_->wish();
        bool mountain = wish == nullptr || !wish->hasCell;
        if (!monsters_->infest(f.points, f.error, mountain)) {  // RimWorld's: only under overhead mountain
            // The developer menu's come up anywhere when there is no mountain, so it can be tried on any map.
            mountain = false;
            if (wish == nullptr || wish->hasCell || !monsters_->infest(f.points, f.error, false)) {
                return false;
            }
        }
        f.text = mountain ? "Infestation: chitinids are tunnelling up from under the mountain." : "Infestation: chitinids are tunnelling up out of the ground.";
        return true;
    });
    haunts_ = std::make_unique<HauntSystem>(*things_, map_, *health_, *fighters_, *raids_, *defs_, time_, settings.seed);
    for (const DefId id : defs_->idsOfKind("Incidents")) {
        if (defs_->get(id).has("haunt")) {
            narrator_->setWorker(defs_->get(id).defName(), [this, id](IncidentFiring& f) { return haunts_->come(defs_->get(id), f); });
            narrator_->setReady(defs_->get(id).defName(), [this, id] { return haunts_->ready(defs_->get(id)); });
        }
    }
    rifts_ = std::make_unique<RiftSystem>(*things_, map_, *health_, *fighters_, *raids_, *combat_, *haunts_, *defs_, time_, settings.seed);
    for (const DefId id : defs_->idsOfKind("Incidents")) {
        if (defs_->get(id).has("rift")) {
            narrator_->setWorker(defs_->get(id).defName(), [this, id](IncidentFiring& f) { return rifts_->come(defs_->get(id), f); });
        }
    }
    narrator_->setWorker("CruiseMissileStrike", [this](IncidentFiring& f) {
        // A hostile faction fires a cruise missile at the colony from far away (sneed 2026-12-06): it aims at one of the
        // colony's buildings or colonists, picked by chance, and comes in from a random side about 20 seconds later.
        const Def* incident = defs_->find("Incidents", "CruiseMissileStrike");
        const DefId missile = defs_->idOf("Projectiles", incident != nullptr ? incident->text("missile", "Bullet_CruiseMissile")
                                                                             : std::string("Bullet_CruiseMissile"));
        if (!missile.valid() || artillery_->cruiseOf(missile).steps <= 0) {
            f.error = "no cruise missile def";
            return false;
        }
        std::vector<Entity> targets;
        entt::registry& reg = things_->registry();
        for (const auto [pawn, colonist, pos] : reg.view<const Colonist, const Position>().each()) {
            if (fighters_->factionOf(pawn) == kPlayerFaction && pos.level == 0) {
                targets.push_back(pawn);
            }
        }
        if (targets.empty()) {
            f.error = "no colonists on the map";
            return false;
        }
        std::sort(targets.begin(), targets.end());  // the view has no fixed order: another one after a load
        Rng rng = loot_->rngFor(0x6D69737369ULL, time_.seconds);
        Position aim = reg.get<Position>(targets[rng.below(static_cast<uint32_t>(targets.size()))]);
        if (const SpawnWish* wish = raids_->wish(); wish != nullptr && wish->hasCell) {
            aim.x = static_cast<float>(wish->cell.x) + 0.5f;
            aim.y = static_cast<float>(wish->cell.y) + 0.5f;
        }
        const float bearing = rng.unit() * 6.2831853f;
        const float fromM = incident != nullptr ? static_cast<float>(incident->number("fromM", 6000.0)) : 6000.0f;
        if (artillery_->launchFromAfar(missile, aim.x, aim.y, bearing, fromM, rng) == kNoEntity) {
            f.error = "the missile could not be fired";
            return false;
        }
        const int seconds = std::max(1, artillery_->cruiseOf(missile).steps / 30);
        f.hasCell = true;
        f.cell = CellPos{static_cast<int>(aim.x), static_cast<int>(aim.y), 0};
        f.text = "Cruise missile! Someone far away has fired a cruise missile at the colony. It will hit here in about " +
                 std::to_string(seconds) + " seconds: get everyone clear!";
        return true;
    });
    narrator_->setWorker("RemnantCluster", [this](IncidentFiring& f) {
        const SpawnWish* wish = raids_->wish();
        if (!clusters_->drop(f.points, f.error, wish != nullptr && wish->hasCell ? &wish->cell : nullptr)) {
            return false;
        }
        f.hasCell = true;
        f.cell = clusters_->clusters().back().centre;
        f.text = "Remnant cluster: a fortress of the Remnant is falling out of the sky. It comes down asleep. Anything that touches it wakes all of it.";
        return true;
    });
    // The Remnant without a fortress: out of the sky close by, or walking in from the map's edge (half and half).
    narrator_->setWorker("RemnantRaid", [this, seed = settings.seed](IncidentFiring& f) {
        Rng rng(splitMix64(seed ^ static_cast<uint64_t>(time_.steps) ^ 0x72656D72616964ULL));
        const SpawnWish* wish = raids_->wish();
        const bool walk = wish != nullptr && (wish->way == "OnFoot" || (wish->way.empty() && wish->edge >= 0));
        const bool fall = wish != nullptr && (wish->way == "Sky" || (wish->way.empty() && wish->hasCell));
        const bool sky = !walk && (rng.below(2) == 0 || fall) && clusters_->raidFromSky(f.points, f.error);
        if (!sky && fall) {
            return false;
        }
        if (!sky && !monsters_->remnantCluster(f.points, -1, f.error)) {
            return false;
        }
        f.text = sky ? "Remnant raid: war machines are dropping out of the sky, close to the colony." : "Remnant raid: war machines are walking on the colony.";
        return true;
    });
    // Traders and visitors (C23): trade caravans, orbital traders and visitor groups. The incident def names the way
    // ("trader": "caravan" or "orbital", or "visitor"); a faction that can and is not hostile is picked by chance.
    for (const char* name : {"TraderCaravanArrival", "OrbitalTraderArrival", "VisitorGroup"}) {
        narrator_->setWorker(name, [this, name, seed = settings.seed](IncidentFiring& f) {
            const Def* incident = defs_->find("Incidents", name);
            const std::string way = incident != nullptr ? incident->text("trader") : std::string();
            const VisitKind kind = way == "orbital" ? VisitKind::Orbital : way == "caravan" ? VisitKind::Caravan : VisitKind::Visitors;
            // RimWorld sends a trade ship only to a colony with a powered comms console to hear it (comms-console.md).
            if (kind == VisitKind::Orbital && trade_->commsConsole() == kNoEntity) {
                f.error = "no powered comms console to hear a trade ship";
                return false;
            }
            std::vector<std::string> factions;
            for (const DefId id : defs_->idsOfKind("Factions")) {
                const Def& faction = defs_->get(id);
                if ((kind == VisitKind::Visitors ? faction.flag("canVisit") : faction.flag("canTrade")) &&
                    !trade_->hostile(faction.defName())) {
                    factions.push_back(faction.defName());
                }
            }
            Rng rng(splitMix64(seed ^ 0x7669736974ULL ^ static_cast<uint64_t>(time_.seconds)));
            for (size_t i = factions.size(); i > 1; --i) {
                std::swap(factions[i - 1], factions[rng.below(static_cast<uint32_t>(i))]);
            }
            const SpawnWish* wish = raids_->wish();
            const int edge = wish == nullptr ? -1 : wish->way == "Shuttle" ? kShuttleEdge : wish->edge;
            if (wish != nullptr && !wish->faction.empty()) {
                factions.assign(1, wish->faction);
            }
            std::string lastError = "no faction can send them";
            for (const std::string& faction : factions) {
                uint32_t visit = 0;
                std::string error;
                if (!trade_->startVisit(faction, kind, "", kind == VisitKind::Orbital ? -1 : edge, visit, error)) {
                    lastError = error;
                    continue;
                }
                const Def* factionDef = defs_->find("Factions", faction);
                const std::string label = factionDef != nullptr ? factionDef->label() : faction;
                if (const Visit* v = trade_->find(visit)) {
                    f.hasCell = true;
                    f.cell = v->spot;
                }
                f.text = kind == VisitKind::Visitors  ? "Visitors from the " + label + " have arrived."
                         : kind == VisitKind::Caravan ? "A trade caravan from the " + label + " has arrived."
                                                      : "An orbital trader from the " + label + " is in range to trade.";
                return true;
            }
            f.error = lastError;
            return false;
        });
    }
    narrator_->setWorker("PrisonBreak", [this](IncidentFiring& f) {
        if (prisoners_->breakOut("prison break") == 0) {
            f.error = "no prisoner can walk out";
            return false;
        }
        f.text = "Prison break: the prisoners are out of their cells and running.";
        return true;
    });
    social_ = std::make_unique<SocialSystem>(*things_, *rooms_, *health_, *melee_, *mood_, *jobs_, *defs_, time_,
                                             splitMix64(settings.seed ^ 0x736F6369616CULL));
    social_->setSeeker([this](Entity pawn) { return newcomers_->seeking(pawn) ? newcomers_->seekFactor() : 1.0f; });
    wireFacilities();
    social_->setEventLog(&events_);
    attendants_ = std::make_unique<AttendantSystem>(*things_, *social_, *health_, *mood_, *jobs_, *defs_, time_,
                                                    splitMix64(settings.seed ^ 0x617474656E64ULL));
    attendants_->setEventLog(&events_);
    jobs_->setAttendants(attendants_.get());
    wireTownLife(settings.seed);
    eggLaying_ = std::make_unique<EggLaying>(*things_, map_, *jobs_, *mood_, *rooms_, *defs_, time_, splitMix64(settings.seed ^ 0x65676773ULL));
    eggLaying_->setEventLog(&events_);
    jobs_->setEggLaying(eggLaying_.get());
    // Who shares a pawn's bed: tonight's bedmate (a harem's man takes his women in turn; docs/design/lovin.md "Harems").
    jobs_->setPartnerOf([this](Entity pawn) { return social_->bedmateTonight(pawn); });
    jobs_->setBeforeFindBed([this](Entity pawn) { social_->rotateHaremBeds(pawn); });
    jobs_->setBeforeDeconstruct([this](Entity building) {
        // Not a wall that makes way for a door: the new one stands there at once.
        if (things_->registry().all_of<MarkedForDeconstruct>(building)) {
            noteWreck(building, true);
        }
    });
    // A harem woman picks a free bed in her man's room first.
    jobs_->setBedPreferred([this](Entity pawn, Entity bed) {
        const Entity man = social_->haremMan(pawn);
        if (man == kNoEntity || man == pawn) {
            return false;
        }
        const Entity his = jobs_->bedOf(man);
        const entt::registry& reg = things_->registry();
        if (his == kNoEntity || !reg.all_of<Position>(his) || !reg.all_of<Position>(bed)) {
            return false;
        }
        const RoomId room = rooms_->roomAt(cellOf(reg.get<Position>(his)));
        return room != kNoRoom && room == rooms_->roomAt(cellOf(reg.get<Position>(bed)));
    });
    rooms_->setPartnerOf([this](Entity pawn) { return social_->partner(pawn); });
    rooms_->setMatesOf([this](Entity a, Entity b) { return social_->mates(a, b); });
    // Partners who don't share a bed want to (RimWorld's "want to sleep with partner"; docs/design/lovin.md): a partner
    // on the map whom the pawn thinks well of, and no bed of theirs in common.
    mood_->addSituation("wantToSleepWithPartner", [this](Entity pawn) {
        if (const Entity man = social_->haremMan(pawn); man != kNoEntity) {
            // A harem: the man always has a woman beside him; a woman wants her bed in his room (sneed 2026-12-04).
            if (man == pawn || !social_->romanceAllowed(pawn, man) || social_->concubines(pawn, man) || !things_->spawned(man) || !things_->spawned(pawn) || social_->opinion(pawn, man) <= 0.0f) {
                return -1;
            }
            const Entity mine = jobs_->bedOf(pawn);
            const Entity his = jobs_->bedOf(man);
            const entt::registry& reg = things_->registry();
            if (mine == kNoEntity || his == kNoEntity || !reg.all_of<Position>(mine) || !reg.all_of<Position>(his)) {
                return his == kNoEntity ? -1 : 0;
            }
            const RoomId room = rooms_->roomAt(cellOf(reg.get<Position>(his)));
            return mine == his || (room != kNoRoom && room == rooms_->roomAt(cellOf(reg.get<Position>(mine)))) ? -1 : 0;
        }
        const Entity partner = social_->partner(pawn);
        // A concubine and partner promised each other no shared bed.
        if (partner == kNoEntity || !social_->romanceAllowed(pawn, partner) || social_->concubines(pawn, partner) || !things_->spawned(partner) || !things_->spawned(pawn) || social_->opinion(pawn, partner) <= 0.0f) {
            return -1;
        }
        const Entity bed = jobs_->bedOf(pawn);
        return bed != kNoEntity && bed == jobs_->bedOf(partner) ? -1 : 0;
    });
    // Harem jealousy and libido (sneed 2026-12-04, docs/design/lovin.md).
    mood_->addSituation("haremJealous", [this](Entity pawn) { return social_->haremJealous(pawn) ? 0 : -1; });
    // Glad of a concubine, or of whose concubine it is (docs/design/concubines.md).
    mood_->addSituation("concubine", [this](Entity pawn) {
        const std::vector<Entity> all = social_->partners(pawn);
        return std::any_of(all.begin(), all.end(), [&](Entity other) { return social_->concubines(pawn, other); }) ? 0 : -1;
    });
    mood_->addSituation("sexuallyFrustrated", [this](Entity pawn) { return social_->sexuallyFrustrated(pawn) ? 0 : -1; });
    resonance_ = std::make_unique<ResonanceSystem>(*things_, map_, *health_, *jobs_, *fighters_, *defs_, time_,
                                                   splitMix64(settings.seed ^ 0x7265736F6EULL));
    resonance_->setEventLog(&events_);
    resonance_->setDeaf([this](Entity pawn) { return caller_->deaf(pawn); });
    resonance_->setCut([this](CellPos cell, float radius, int steps, Entity by) {
        const float x = static_cast<float>(cell.x) + 0.5f, y = static_cast<float>(cell.y) + 0.5f;
        empBurst(x, y, map_.heightAt(x, y, cell.level), cell.level, radius, steps, by, fighters_->factionOf(by));
    });
    wireBinders();
    health_->setMods([this](Entity pawn, HealthMods& mods) {
        resonance_->healthMods(pawn, mods);
        mods.debuffFactor = geneDebuff(pawn);  // cat-strain: pain, lost capacities and limb slows a third worse
    });
    patches_ = std::make_unique<PatchSystem>(*things_, map_, *health_, *fighters_, time_);
    patches_->setEventLog(&events_);
    jobs_->setPauseGate([this](Entity pawn) { 
        const GettingClear* clear = things_->registry().try_get<GettingClear>(pawn);  // running from a charged attack
        return things_->registry().any_of<Stunned, Casting, Patching, InPod>(pawn) || (clear != nullptr && clear->stepsLeft > 0);
    });
    combat_->setBeltTest([this](const BeltHit& hit) { return beltStops(hit); });
    combat_->setShieldTest([this](float x0, float y0, float z0, float x1, float y1, float z1, Entity launcher, float maxT,
                                  float damage, bool bursts, float& t) {
        const bool stopped = shieldStops(x0, y0, z0, x1, y1, z1, launcher, maxT, damage, t, bursts ? FieldFlyer::Burst : FieldFlyer::Shot);
        if (!stopped) {
            // As far as this step takes it: roots stop nothing, but it tears them.
            const float far = std::min(1.0f, maxT);
            roots_->graze(x0, y0, z0, x0 + (x1 - x0) * far, y0 + (y1 - y0) * far, z0 + (z1 - z0) * far, damage);
        }
        return stopped;
    });
    combat_->setBubbleTest([this](float x0, float y0, float z0, float x1, float y1, float z1, Entity by, float maxT, float& t) {
        return beltAcross(x0, y0, z0, x1, y1, z1, by, maxT, t);
    });
    artillery_->setSkyShield([this](const std::array<float, 3>& a, const std::array<float, 3>& b, Entity launcher, DefId shell, float& t) {
        const bool emp = defs_->get(shell).flag("explosion.emp");
        const size_t before = events_.size();
        if (!shieldStops(a[0], a[1], a[2], b[0], b[1], b[2], launcher, 1.0f, 0.0f, t, FieldFlyer::Shell)) {
            return false;
        }
        if (emp && before < events_.size()) {
            collapseShield(events_[before].thing);  // the pulse takes the whole field down
        }
        return true;
    });
    combat_->setBurstHook([this](const Explosion& ex) {
        empFromBlast(ex);
        roots_->blast(ex);
        oil_->burst(ex);
    });
    combat_->setBarrels([this](float x0, float y0, float z0, float x1, float y1, float z1, float& t, Entity& drum) {
        return oil_->shotMeets(x0, y0, z0, x1, y1, z1, t, drum); },
                        [this](Entity drum, float damage) { oil_->hurtBarrel(drum, damage); });
    combat_->setMagnetHook([this](Entity pawn, DefId weapon, float ox, float oy, float oz, int level, CellPos startCell, float x,
                                  float y, float z, bool player) {
        return magnetShot(pawn, weapon, ox, oy, oz, level, startCell, x, y, z, player);
    });
    mentalBreaks_->setEventLog(&events_);
    mentalBreaks_->setMelee(melee_.get());
    mentalBreaks_->setFire(fire_.get());
    inspirations_ = std::make_unique<InspirationSystem>(*things_, *health_, *defs_, time_);
    inspirations_->setEventLog(&events_);
    jobs_->setInspirations(inspirations_.get());
    combat_->setInspirations(inspirations_.get());
    prisoners_->setInspirations(inspirations_.get());
    prisoners_->setMentalBreaks(mentalBreaks_.get());
    mentalBreaks_->setSocial(social_.get());
    travel_ = std::make_unique<TravelSystem>(*things_, map_, *jobs_, *raids_, *fire_, *animals_, *fighters_, *mentalBreaks_,
                                             *health_, *needs_, *defs_, time_);
    travel_->setEventLog(&events_);
    // The land past the map's edge (docs/design/outland.md), on generated maps of 192 m or more. Set up here, from the
    // map and plants as generated, before any scenario or save changes them, so a loaded game has the same land.
    outland_ = std::make_unique<OutlandSystem>(*things_, map_, pathfinder_, *health_, *defs_);
    if ((!settings_.flatMap || settings_.land != nullptr) && std::min(map_.width(), map_.height()) >= 192) {
        outerLand_ = std::make_unique<OuterLand>();
        OuterLandSettings land = outerLandSettingsFor(world_.get(), site_ ? site_->tile : -1, *defs_);
        if (settings_.land != nullptr) {
            outerLand_->setupWithin(map_, plants_.get(), *settings_.land, settings_.landX, settings_.landY, settings_.landZ);
        } else {
            if (settings_.world.joined && world_ && site_) {
                // Every tile's land is what the world map says it is, however far it lies: the home's own country only
                // reaches as far into the next tile as it did when tiles were drawn further apart, and coasts stray little.
                const double span = std::max(JoinedWorldRules::read(*defs_).tileMetres, map_.width());
                const double nearer = std::min(1.0, span / land.tileSpanM);
                land.regionFullM *= nearer;
                land.regionFadeM *= nearer;
                land.strayTiles = std::min(land.strayTiles, 0.25);
                land.worldReach = std::max(world_->width() / 2, world_->height());
                land.tileSpanM = span;
                land.rowShift = (world_->tileY(site_->tile) & 1) != 0 ? -0.5 : 0.5;
                land.railFullM = 10.0;  // the next tile lays its own
                land.railGoneM = 60.0;
            }
            outerLand_->setup(map_, plants_.get(), world_.get(), site_ ? site_->tile : -1, site_ ? site_->mapSeed : settings_.seed, land);
            if (settings_.world.joined && world_ && site_) {
                layCityFlat();
                planGates();
            }
        }
        placeVolcano();
        map_.setOuterLand(outerLand_.get(), outland_->rules().reachM);
    }
    outland_->setBusy([this](Entity pawn) {
        const entt::registry& reg = things_->registry();
        if (reg.any_of<PlayerControl, CaravanMember, PodPassenger, Rider>(pawn) || aircraft_->ridden(pawn) != nullptr) {
            return true;
        }
        // In a mental break: on the map that is all it does, out past the edge it walks home first.
        const Position* at = reg.try_get<Position>(pawn);
        return reg.all_of<MentalBreaker>(pawn) && reg.get<MentalBreaker>(pawn).active &&
               (at == nullptr || !OutlandSystem::offMap(map_, at->x, at->y));
    });
    outland_->setNeeds([this](Entity pawn, float& food, float& rest) {
        const Needs* needs = things_->registry().try_get<Needs>(pawn);
        if (needs == nullptr) {
            return false;
        }
        food = needs->food;
        rest = needs->rest;
        return true;
    });
    outland_->setBreaking([this](Entity pawn) {
        const MentalBreaker* b = things_->registry().try_get<MentalBreaker>(pawn);
        return b != nullptr && b->active;
    });
    outland_->setDrafted([this](Entity pawn) {
        const Fighter* f = things_->registry().try_get<Fighter>(pawn);
        return f != nullptr && f->drafted;
    });
    if (outerLand_) {
        // Caravans walk out over that land when they leave, and in from it when they come home (outland.md step 3.4).
        caravans_->setOutside([this](Entity pawn, float x, float y) { return outland_->walkToward(pawn, x, y); },
                              [this](float x, float y) {
                                  return OutlandSystem::offMap(map_, x, y) && swimmerFitsAt(map_, x, y, kPawnRadius, 0);
                              });
    }
    if (railway_ && world_ && site_) {
        trains_ = std::make_unique<TrainSystem>(map_, *world_, site_->tile, *railway_, RailRules::read(*defs_), time_);
        trains_->setEventLog(&events_);
    }
    convoys_ = std::make_unique<ConvoySystem>(*things_, map_, *floors_, *health_, *fighters_, *raids_, *trade_, *animals_, *aircraft_, *riding_, *defs_,
                                              time_, rng_);
    convoys_->setEventLog(&events_);
    convoys_->setBusy([this] { return homeBusy(); });
    convoys_->setTrains(trains_.get());
    if (economy_) {
        convoys_->setEconomy(economy_.get(), world_.get(), world_->startTile(), true);
    }
    traffic_ = std::make_unique<RoadTraffic>(*things_, map_, *health_, *fighters_, *raids_, *trade_, *convoys_, *aircraft_, *riding_, *mountCalls_, *caravans_,
                                           *defs_, time_, rng_);
    traffic_->setRoom([this](CellPos nearTo, CellPos& found) { return roomForMachine(nearTo, found); });
    traffic_->setJoined(settings_.world.joined && outerLand_ != nullptr);
    if (economy_) {
        traffic_->setEconomy(economy_.get(), world_.get(), world_->startTile(), true);
    }
    caravans_->setRoads(traffic_.get());
    map_.regions().update();  // build every region now, not in the first step
}

Sim::~Sim() {
    map_.setFlood(nullptr);  // the things go after the flood, and clear their cells as they go
}

ThreatMap& Sim::threatMap(FactionId faction) {
    std::unique_ptr<ThreatMap>& slot = threatMaps_[faction];
    if (!slot) {
        slot = std::make_unique<ThreatMap>(map_);
    }
    return *slot;
}

void Sim::placeStockpileAndThings() {
    // The stockpile's middle (the landing): the cell nearest the middle, searched in growing squares, with dry ground
    // all round it (no water, marsh, mud or rock within kDryRadius), so the start's things can be put down and built
    // beside; if no such cell is within kDrySearch of the middle, the walkable cell nearest the middle.
    constexpr int kDryRadius = 4;
    constexpr int kDrySearch = 64;
    const int size = map_.width();
    const int mid = size / 2;
    const auto dryAround = [&](CellPos c) {
        for (int y = c.y - kDryRadius; y <= c.y + kDryRadius; ++y) {
            for (int x = c.x - kDryRadius; x <= c.x + kDryRadius; ++x) {
                const CellPos n{x, y, 0};
                if (!map_.walkable(n)) {
                    return false;
                }
                const Terrain t = map_.terrain(n);
                if (t == Terrain::ShallowWater || t == Terrain::Marsh || t == Terrain::Mud) {
                    return false;
                }
            }
        }
        return true;
    };
    for (const bool dry : {true, false}) {
        const int reach = dry ? std::min(kDrySearch, size) : size;
        for (int r = 0; r < reach && !stockpileCell_; ++r) {
            for (int y = mid - r; y <= mid + r && !stockpileCell_; ++y) {
                for (int x = mid - r; x <= mid + r; ++x) {
                    const bool onRing = std::abs(x - mid) == r || std::abs(y - mid) == r;
                    if (onRing && map_.walkable(CellPos{x, y, 0}) && (!dry || dryAround(CellPos{x, y, 0}))) {
                        stockpileCell_ = CellPos{x, y, 0};
                        break;
                    }
                }
            }
        }
    }
    if (!stockpileCell_ || (settings_.pawns == 0 && settings_.items == 0)) {
        return;
    }

    const DefId pawnDef = defs_->idOf("Things", settings_.pawnDef);
    const DefId itemDef = defs_->idOf("Things", settings_.haulItemDef);
    const DefId hauling = defs_->idOf("WorkTypes", "Hauling");
    if (settings_.pawns > 0 && !pawnDef.valid()) {
        setupErrors_.push_back("hauling test: no Things def '" + settings_.pawnDef + "'");
    }
    if (settings_.items > 0 && !itemDef.valid()) {
        setupErrors_.push_back("hauling test: no Things def '" + settings_.haulItemDef + "'");
    }
    if (settings_.pawns > 0 && pawnDef.valid() && !hauling.valid()) {
        setupErrors_.push_back("hauling test: no WorkTypes def 'Hauling'");
    }
    if (!setupErrors_.empty()) {
        return;
    }

    // The stockpile: a square around its middle with a cell for every pawn to carry to at once
    // (each cell is held by one hauler) plus the full stacks, the cells that can hold one.
    const int stackLimit = itemDef.valid() ? jobs_->stackLimit(itemDef) : 1;
    const int cellsWanted = 2 * settings_.pawns + settings_.items / stackLimit + 1;
    const int side = std::clamp(static_cast<int>(std::ceil(std::sqrt(static_cast<double>(cellsWanted)))), 3, 32);
    const CellRect area{stockpileCell_->x - side / 2, stockpileCell_->y - side / 2, side, side, 0};
    zones_->createStockpile(area);

    // Everything reachable from the stockpile (4-connected, so always pathable).
    std::vector<int> reachable{map_.index(*stockpileCell_)};
    std::vector<uint8_t> visited(static_cast<size_t>(size) * static_cast<size_t>(size), 0);
    visited[static_cast<size_t>(reachable[0])] = 1;
    for (size_t head = 0; head < reachable.size(); ++head) {
        const CellPos c = map_.cellAt(reachable[head]);
        const CellPos around[4] = {{c.x + 1, c.y, 0}, {c.x - 1, c.y, 0}, {c.x, c.y + 1, 0}, {c.x, c.y - 1, 0}};
        for (const CellPos& n : around) {
            if (!map_.walkable(n)) {
                continue;
            }
            const int i = map_.index(n);
            if (visited[static_cast<size_t>(i)] == 0) {
                visited[static_cast<size_t>(i)] = 1;
                reachable.push_back(i);
            }
        }
    }
    // Items go outside the stockpile, so every one of them is a haul.
    reachable.erase(std::remove_if(reachable.begin(), reachable.end(),
                                   [&](int i) { return zones_->zoneAt(map_.cellAt(i)) != kNoZone; }),
                    reachable.end());

    for (int i = 0; i < settings_.items && !reachable.empty(); ++i) {
        const uint32_t pick = rng_.below(static_cast<uint32_t>(reachable.size()));
        if (things_->spawn(itemDef, map_.cellAt(reachable[pick])) == kNoEntity) {
            setupErrors_.push_back("hauling test: '" + settings_.haulItemDef + "' is not an item");
            return;
        }
    }
    haulers_.reserve(static_cast<size_t>(settings_.pawns));
    for (int i = 0; i < settings_.pawns; ++i) {
        const Entity pawn = things_->spawn(pawnDef, *stockpileCell_);
        if (pawn == kNoEntity || !things_->registry().all_of<Mover>(pawn)) {
            things_->destroy(pawn);
            setupErrors_.push_back("hauling test: '" + settings_.pawnDef + "' is not a pawn");
            return;
        }
        jobs_->addWorker(pawn, {}, false);  // the benchmark's pawns haul all day: no needs
        haulers_.push_back(pawn);
        const uint64_t looksSeed = splitMix64(settings_.seed ^ 0x6861756C6572ULL) + static_cast<uint64_t>(i);
        giveLooks(pawn, looksSeed, (splitMix64(looksSeed) & 1) != 0, "Baseline");
    }
}

// A new colonist who walks in from outside (a quest's refugee or wanderer): a whole person working for the player.
Entity Sim::makeJoiner(CellPos cell, uint64_t seed) {
    Colonist colonist;
    std::string error;
    ColonistGenOptions options;
    options.traitPoints = scenarioTraitPoints();
    if (!generateColonist(*defs_, seed, false, colonist, error, options)) {
        return kNoEntity;
    }
    makeNameUnique(colonist, seed);
    const Entity pawn = things_->spawn("Human", cell);
    if (pawn == kNoEntity || !things_->registry().all_of<Mover>(pawn)) {
        things_->destroy(pawn);
        return kNoEntity;
    }
    jobs_->addWorker(pawn, colonist.disabledWorkTags);
    // Joiners can be of any race (GeneRules joinerLineageWeights); the player and the first colonists are human.
    giveLooks(pawn, seed, colonist.female, joinerLineage(seed));
    things_->registry().emplace<Colonist>(pawn, std::move(colonist));
    dressJoiner(pawn, seed);
    giveNocturnalSchedule(pawn);
    return pawn;
}

Entity Sim::makeQuestGuest(CellPos cell, const GuestInfo& who) {
    const Entity pawn = makeJoiner(cell, who.seed);
    dressForCold(pawn);
    if (pawn == kNoEntity) {
        return kNoEntity;
    }
    entt::registry& reg = things_->registry();
    if (Colonist* c = reg.try_get<Colonist>(pawn); c != nullptr && !who.first.empty()) {
        c->firstName = who.first;
        c->nickName = who.nick;
        c->lastName = who.last;
    }
    reg.emplace_or_replace<QuestGuest>(pawn, QuestGuest{who.quest});
    return pawn;
}

void Sim::makeNameUnique(Colonist& colonist, uint64_t seed) const {
    std::vector<const Colonist*> taken;
    const entt::registry& reg = things_->registry();
    for (const auto [entity, other] : reg.view<const Colonist>().each()) {
        taken.push_back(&other);
    }
    makeColonistNameUnique(*defs_, seed, colonist, taken);
}

void Sim::giveLooks(Entity pawn, uint64_t seed, bool female, const std::string& lineage) {
    entt::registry& reg = things_->registry();
    const Thing* thing = reg.try_get<Thing>(pawn);
    if (thing == nullptr || thing->category != ThingCategory::Pawn ||
        defs_->get(thing->def).text("race.intelligence", "Humanlike") != "Humanlike") {
        return;
    }
    PawnLooks looks;
    std::string error;
    // Without the looks rules (the test defs) the pawn gets plain looks; that is not an error.
    generateLooks(*defs_, seed, female, lineage, looks, error);
    const bool has = !lineageSometimesGene(*defs_, looks.lineage, seed).empty();
    reg.emplace_or_replace<PawnLooks>(pawn, std::move(looks));
    setSometimesGene(pawn, has);
    giveGenes(pawn);
}

void Sim::setSometimesGene(Entity pawn, bool has) {
    entt::registry& reg = things_->registry();
    const PawnLooks* looks = reg.try_get<PawnLooks>(pawn);
    const Def* own = looks != nullptr ? defs_->find("Lineages", looks->lineage) : nullptr;
    const std::string gene = own != nullptr ? own->text("sometimes.gene") : std::string();
    if (ExtraGenes* extra = reg.try_get<ExtraGenes>(pawn)) {
        // What another lineage's people are sometimes born with goes with that lineage.
        for (const DefId id : defs_->idsOfKind("Lineages")) {
            const std::string other = defs_->get(id).text("sometimes.gene");
            if (!other.empty()) {
                extra->genes.erase(std::remove(extra->genes.begin(), extra->genes.end(), other), extra->genes.end());
            }
        }
        if (extra->genes.empty() && (gene.empty() || !has)) {
            reg.remove<ExtraGenes>(pawn);
        }
    }
    if (has && !gene.empty()) {
        reg.get_or_emplace<ExtraGenes>(pawn).genes.push_back(gene);
    }
}

// Graves, pods, instruments, the machine workshop (docs/design/facilities.md): the systems they work with, and the
// questions those systems ask them.
void Sim::wireFacilities() {
    facilities_ = std::make_unique<Facilities>(*things_, map_, *health_, *jobs_, *defs_, time_);
    FacilityLinks links;
    links.power = power_.get();
    links.rooms = rooms_.get();
    links.gas = gas_.get();
    links.social = social_.get();
    links.mood = mood_.get();
    links.drugs = drugs_.get();
    links.quests = quests_.get();
    links.prisoners = prisoners_.get();
    links.fighters = fighters_.get();
    links.combat = combat_.get();
    links.events = &events_;
    links.oil = oil_.get();
    links.pools = swimPools_.get();
    burials_ = std::make_unique<Burials>(*things_, map_, *health_, *jobs_, *facilities_, *defs_, time_);
    links.burials = burials_.get();
    BurialLinks burying;
    burying.social = social_.get();
    burying.mood = mood_.get();
    burying.fuel = &jobs_->fuel();
    burying.events = &events_;
    burying.strip = [this](Entity body) { apparel_->strip(body); };
    burying.ash = [this](CellPos cell, int layers) { filth_->add(cell, "Ash", layers); };
    burying.clear = [this](Entity body) { raids_->removeForGood(body); };
    burying.laid = [this](Entity building, Entity body) { customs_->buried(building, body); };
    burying.danger = [this]() {
        const auto fighters = things_->registry().view<const Fighter, const Position>();
        return std::any_of(fighters.begin(), fighters.end(), [this](Entity e) { return killSideOf(e) == KillSide::Enemy && !health_->incapacitated(e); });
    };
    burials_->setLinks(std::move(burying));
    social_->setBurials(burials_.get());
    social_->setWedding([this](Entity a, Entity b) { return gatherings_->engaged(a, b); }, [this](Entity a, Entity b) { return gatherings_->promised(a, b); });
    links.remakeGenes = [this](Entity pawn) { giveGenes(pawn); };
    links.leader = [this]() -> Entity {
        // Whoever the player walks, else the main character.
        const entt::registry& reg = things_->registry();
        Entity best = kNoEntity;
        for (const Entity pawn : reg.view<const PlayerControl, const Position>()) {
            best = best == kNoEntity || pawn < best ? pawn : best;
        }
        if (best == kNoEntity) {
            for (const auto [pawn, colonist, pos] : reg.view<const Colonist, const Position>().each()) {
                if (colonist.protagonist && !health_->incapacitated(pawn)) {
                    best = pawn;
                }
            }
        }
        return best;
    };
    facilities_->setLinks(std::move(links));
    jobs_->setFacilities(facilities_.get());
    jobs_->setBurials(burials_.get());
    wires_ = std::make_unique<Wires>(map_, *things_, *defs_, events_);
    Wires::Links wiring;
    wiring.construction = construction_.get();
    wiring.plants = plants_.get();
    wiring.power = power_.get();
    wiring.roads = roads_.get();
    wiring.pitchedRoofs = pitchedRoofs_.get();
    wiring.aircraft = aircraft_.get();
    wiring.fire = fire_.get();
    wiring.health = health_.get();
    wiring.stun = [this](Entity pawn, int steps) { resonance_->stun(pawn, steps); };
    wiring.shocked = [this](Entity pawn) { jobs_->shockedByWire(pawn); };
    wiring.fling = [this](Entity pawn, float vx, float vy, float vz) { (void)thrown_->fling(pawn, vx, vy, vz, 0.8f, ThrowCause::Flight, kNoEntity); };
    wires_->setLinks(std::move(wiring));
    jobs_->setLiveWire([this](const Position& at) { return wires_->dangerAt(at.x, at.y, at.level); });
    combat_->setAloft([this](Entity pawn) {
        // Flung through the air: hit where it is, not on the ground under it (a knell's second pulse, a shot at somebody who flies).
        if (const Thrown* flung = things_->registry().try_get<Thrown>(pawn)) {
            const Position& at = things_->registry().get<Position>(pawn);
            return std::max(0.0f, flung->z - map_.heightAt(at.x, at.y, Map::footLevel(at.level)) - thrown_->rules().bodyRadius);
        }
        if (const float under = rifts_ ? rifts_->liftOf(pawn) : 0.0f; under != 0.0f) {
            return under;  // still climbing out of a rift: what is under the ground can't be hit
        }
        const OffPole* off = things_->registry().try_get<OffPole>(pawn);
        return off != nullptr ? off->lift : jobs_->wirePose(pawn).lift;
    });
    wires_->setExcused([this](Entity pawn, uint32_t wire) { return jobs_->wirePose(pawn).wire == wire; });
    wires_->setTreeHeight([this](DefId tree, int growth) {
        const float full = tree.valid() ? static_cast<float>(defs_->get(tree).number("visual.stem.height", 3.0)) : 3.0f;
        return full * (0.2f + 0.8f * static_cast<float>(growth) * 1.0e-6f) * 1.6f;  // the crown stands over the stem
    });
    power_->setWires([this](std::vector<WireLink>& out) { wires_->links(out); });
    jobs_->setWires(wires_.get());
    wireWaters();
    jobs_->setOffPole([this](Entity pawn, const WirePose& pose) {
        // Hurt too badly to hold on: it falls. Anyone else slides down.
        if (health_->incapacitated(pawn)) {
            thrown_->fling(pawn, 0.0f, 0.0f, 0.0f, pose.lift + 0.9f, ThrowCause::Beast, kNoEntity);
        } else if (things_->registry().all_of<Position>(pawn)) {
            things_->registry().emplace_or_replace<OffPole>(pawn, OffPole{pose.lift, pose.x, pose.y});
        }
    });
    combat_->setWireHook([this](float x0, float y0, float z0, float x1, float y1, float z1, float maxT, float damage) {
        wires_->shot(x0, y0, z0, x1, y1, z1, maxT, damage);
    });
    pathfinder_.setHazards(&wires_->dangerLayer());
    needs_->setPaused([this](Entity pawn) { return facilities_->inStasis(pawn) || (nests_ && nests_->holds(pawn)) || (caller_ && caller_->holds(pawn)); });
    needs_->setBedFactors([this](Entity bed) { return facilities_->sleepFactor(bed); },
                          [this](Entity bed) { return facilities_->sleepHunger(bed); });
    health_->setPaused([this](Entity pawn) { return facilities_->inStasis(pawn) || (nests_ && nests_->holds(pawn)) || (caller_ && caller_->holds(pawn)); });
    drugs_->setPaused([this](Entity pawn) { return facilities_->inStasis(pawn) || (nests_ && nests_->holds(pawn)) || (caller_ && caller_->holds(pawn)); });
    mood_->setPaused([this](Entity pawn) { return facilities_->inStasis(pawn) || (nests_ && nests_->holds(pawn)) || (caller_ && caller_->holds(pawn)); });
    mentalBreaks_->setSlavesBreak(prisoners_->rules().slaveMoodBreaks);
    prisoners_->setTerror([this](Entity slave) { return facilities_->terrorFactor(slave); });
    landing_->setBeaconCells([this]() { return facilities_->beaconCells(); });
    mood_->addSituation("friendUnburied", [this](Entity pawn) { return facilities_->friendUnburied(pawn) ? 0 : -1; });
    mood_->addSituation("emanatorNear", [this](Entity pawn) { return facilities_->soothed(pawn) ? 0 : -1; });
    mood_->addSituation("sleepsOnSlab", [this](Entity pawn) { return facilities_->slabSleeper(pawn) ? 0 : -1; });
}

void Sim::giveGenes(Entity pawn) {
    entt::registry& reg = things_->registry();
    const PawnLooks* looks = reg.try_get<PawnLooks>(pawn);
    if (looks == nullptr) {
        return;
    }
    PawnGenes genes;
    std::string error;
    // Without the Genes defs (the test defs) the pawn has no genes; that is not an error.
    const ExtraGenes* extra = reg.try_get<ExtraGenes>(pawn);
    makeGenes(*defs_, looks->lineage, genes, error, extra != nullptr ? extra->genes : std::vector<std::string>{});
    // Hit points and blood follow the lineage (Orcoid +10%); not saved, like the genes.
    if (Health* health = reg.try_get<Health>(pawn)) {
        if (health->lineageHp != genes.effects.healthScale) {
            health->lineageHp = genes.effects.healthScale;
            health->dirty = true;
        }
    }
    reg.emplace_or_replace<PawnGenes>(pawn, std::move(genes));
    combat_->shedFromWings(pawn);
}

const PawnGenes* Sim::genesOf(Entity pawn) const {
    return things_->exists(pawn) ? things_->registry().try_get<PawnGenes>(pawn) : nullptr;
}

float Sim::geneDebuff(Entity pawn) const {
    const PawnGenes* genes = genesOf(pawn);
    return (genes != nullptr ? genes->effects.debuffFactor : 1.0f) * static_cast<float>(talents_->statFactor(pawn, "badEffects"));  // the resilient talent
}

bool Sim::sunlit(Entity pawn, const GeneEffects& fx) const {
    const Position* at = things_->registry().try_get<Position>(pawn);
    return at != nullptr && lights_ != nullptr && lights_->skyGlow() > fx.sunAbove && lights_->underOpenSky(cellOf(*at));
}

std::string Sim::joinerLineage(uint64_t seed) const {
    const Def* rules = defs_->find("Rules", "GeneRules");
    if (rules == nullptr) {
        return "Baseline";
    }
    std::vector<std::string> names = rules->keys("joinerLineageWeights");
    std::sort(names.begin(), names.end());
    double total = 0.0;
    for (const std::string& name : names) {
        total += std::max(0.0, rules->number(("joinerLineageWeights." + name).c_str(), 0.0));
    }
    if (total <= 0.0) {
        return "Baseline";
    }
    // A stream of its own from the pawn's seed, so the rest of the game's draws are untouched.
    Rng rng(splitMix64(seed ^ 0x6C696E65616765ULL));
    double roll = rng.unit() * total;
    for (const std::string& name : names) {
        const double w = std::max(0.0, rules->number(("joinerLineageWeights." + name).c_str(), 0.0));
        if (roll < w && defs_->find("Lineages", name) != nullptr) {
            return name;
        }
        roll -= w;
    }
    return "Baseline";
}

void Sim::giveNocturnalSchedule(Entity pawn) {
    const PawnGenes* genes = genesOf(pawn);
    if (genes == nullptr || !genes->effects.nocturnal || !needs_->rules().present) {
        return;
    }
    // The standard day turned round by 12 hours: asleep through the day, up and working at night.
    const Schedule standard = needs_->rules().standardSchedule();
    std::string error;
    for (int hour = 0; hour < 24; ++hour) {
        jobs_->setSchedule(pawn, hour, standard.hours[static_cast<size_t>((hour + 12) % 24)], error);
    }
}

const PawnLooks* Sim::looksOf(Entity pawn) const {
    return things_->exists(pawn) ? things_->registry().try_get<PawnLooks>(pawn) : nullptr;
}

Entity Sim::controlledPawn() const {
    for (const Entity pawn : things_->registry().view<const PlayerControl>()) {
        return pawn;
    }
    return kNoEntity;
}

const Colonist* Sim::colonistOf(Entity pawn) const {
    return things_->exists(pawn) ? things_->registry().try_get<Colonist>(pawn) : nullptr;
}

// A town's beast tamed away, or killed by one of the colony's: theft, and its people think less of the colony for it. Either
// way the town owns it no more. (docs/design/faction-towns.md "Beasts")
static void simTownBeasts(Things& things, const DefDatabase& defs, TownBrain* towns, const FighterSystem& fighters,
                          TradeSystem& trade, const std::vector<Event>& events) {
    if (towns == nullptr) {
        return;
    }
    entt::registry& reg = things.registry();
    struct Loss {
        std::string faction;
        bool stolen;
    };
    std::vector<Loss> losses;  // told after the loop: a change of goodwill writes events of its own
    std::vector<std::pair<Entity, bool>> gone;
    for (const auto [e, animal, owned] : reg.view<const Animal, const TownOwned>().each()) {
        const Health* health = reg.try_get<Health>(e);
        if (!animal.wild || (health != nullptr && health->dead)) {
            gone.push_back({e, !animal.wild});
        }
    }
    std::sort(gone.begin(), gone.end());
    for (const auto& [e, stolen] : gone) {
        const bool byColony = stolen || std::any_of(events.begin(), events.end(), [&](const Event& event) {
            return event.type == EventType::PawnDied && event.thing == e && event.target != kNoEntity && reg.valid(event.target) &&
                   fighters.factionOf(event.target) == kPlayerFaction;
        });
        if (const Town* town = towns->town(reg.get<TownOwned>(e).town); town != nullptr && byColony) {
            losses.push_back({town->faction, stolen});
        }
        towns->release(static_cast<uint64_t>(static_cast<std::underlying_type_t<Entity>>(e)));
        reg.remove<TownOwned>(e);
        if (AnimalCare* care = reg.try_get<AnimalCare>(e)) {
            care->name.clear();
        }
    }
    const Def* rules = defs.find("Rules", "FactionRules");
    for (const Loss& loss : losses) {
        std::string ignored;
        const double change = rules != nullptr ? rules->number(loss.stolen ? "goodwillChanges.townAnimalStolen" : "goodwillChanges.townAnimalKilled", 0.0) : 0.0;
        trade.adjustGoodwill(loss.faction, static_cast<float>(change), ignored, loss.stolen ? "an animal of theirs stolen" : "an animal of theirs killed");
    }
}

void Sim::creditKills() {
    entt::registry& reg = things_->registry();
    for (Event& event : events_) {
        if (event.type != EventType::PawnDied || event.target != kNoEntity || !things_->exists(event.thing)) {
            continue;
        }
        const SimKillCredit* credit = reg.try_get<SimKillCredit>(event.thing);
        const Health* health = reg.try_get<Health>(event.thing);
        if (credit == nullptr || time_.steps - credit->step > kKillCreditSteps || !things_->exists(credit->by) ||
            (health != nullptr && !simKillCountsAsKill(health->cause))) {
            continue;
        }
        event.target = credit->by;
    }
}

// What a talent move does at once: mends her wounds, and throws the enemies round her off their feet. Those that can't be
// knocked down (machines and beasts without body zones) are stunned as long.
void Sim::talentMoveEffect(Entity pawn, float heal, float radius, int knockSteps) {
    health_->mend(pawn, heal);
    if (radius <= 0.0f || knockSteps <= 0) {
        return;
    }
    entt::registry& reg = things_->registry();
    const Position at = reg.get<Position>(pawn);
    std::vector<Entity> struck;
    for (const auto [other, mover, pos] : reg.view<const Mover, const Position>().each()) {
        (void)mover;
        const float dx = pos.x - at.x;
        const float dy = pos.y - at.y;
        if (other != pawn && pos.level == at.level && dx * dx + dy * dy <= radius * radius && things_->spawned(other) &&
            !health_->incapacitated(other) && killSideOf(other) == KillSide::Enemy) {
            struck.push_back(other);
        }
    }
    std::sort(struck.begin(), struck.end());
    for (const Entity other : struck) {
        const Position to = reg.get<Position>(other);
        const Posture* posture = reg.try_get<Posture>(other);
        if (!map_.cover().lineOfSight(Viewpoint{at.x, at.y, at.level, Stance::Standing},
                                      Viewpoint{to.x, to.y, to.level, posture != nullptr ? posture->stance : Stance::Standing})) {
            continue;
        }
        if (health_->zoneNames(other).empty() || !combat_->knockDown(other, HitFrom{true, at.x, at.y, true}, 0.0f, knockSteps)) {
            Stunned& stunned = reg.get_or_emplace<Stunned>(other);
            stunned.stepsLeft = std::max(stunned.stepsLeft, knockSteps);
            Mover& mover = reg.get<Mover>(other);
            mover.vx = 0.0f;
            mover.vy = 0.0f;
        }
        if (reg.all_of<Fighter>(other)) {
            fighters_->replan(other);
        }
    }
}

Sim::KillSide Sim::killSideOf(Entity pawn) const {
    if (!things_->exists(pawn)) {
        return KillSide::Neutral;
    }
    const entt::registry& reg = things_->registry();
    if (reg.all_of<Prisoner>(pawn) || reg.all_of<Visitor>(pawn)) {
        return KillSide::Neutral;
    }
    const Faction* faction = reg.try_get<Faction>(pawn);
    const FactionId side = faction != nullptr ? faction->id : kPlayerFaction;
    if (fighters_->alliedWithPlayer(side)) {
        return KillSide::Friendly;
    }
    if (const Animal* animal = reg.try_get<Animal>(pawn)) {
        return animal->temper != AnimalTemper::Calm ? KillSide::Enemy : KillSide::Neutral;
    }
    return side == kWildFaction ? KillSide::Neutral : KillSide::Enemy;
}

std::string Sim::feedName(Entity pawn) const {
    if (!things_->exists(pawn)) {
        return "Someone";
    }
    const entt::registry& reg = things_->registry();
    if (const Colonist* person = reg.try_get<Colonist>(pawn)) {
        const std::string& name = !person->nickName.empty() ? person->nickName : person->firstName;
        if (!name.empty()) {
            return name;
        }
    }
    if (const AnimalCare* care = husbandry_->care(pawn); care != nullptr && !care->name.empty()) {
        return care->name;
    }
    if (const PawnLooks* looks = reg.try_get<PawnLooks>(pawn); looks != nullptr && !looks->name.empty()) {
        return looks->name;
    }
    const Thing* thing = reg.try_get<Thing>(pawn);
    if (thing == nullptr || !thing->def.valid()) {
        return "Someone";
    }
    std::string label = defs_->get(thing->def).label();
    if (!label.empty()) {
        label[0] = static_cast<char>(std::toupper(static_cast<unsigned char>(label[0])));
    }
    return label;
}

int Sim::itemsLeft() const {
    int left = 0;
    for (const auto [item, thing] : things_->registry().view<const Thing>().each()) {
        left += thing.category == ThingCategory::Item && jobs_->storedPriority(item) == StoragePriority::Unstored ? 1 : 0;
    }
    return left;
}

uint64_t Sim::submit(Command command) {
    pending_.emplace_back(++submitted_, std::move(command));
    return submitted_;
}

void Sim::commandFailed(uint64_t id, std::string message) {
    Event event;
    event.type = EventType::CommandFailed;
    event.command = id;
    event.message = std::move(message);
    events_.push_back(std::move(event));
}

bool Sim::startClimb(Entity pawn, float dx, float dy, std::string& error) {
    entt::registry& reg = things_->registry();
    if (!things_->exists(pawn) || !reg.all_of<PlayerControl, Position, Mover>(pawn)) {
        error = "that pawn isn't under direct control";
        return false;
    }
    if (health_->incapacitated(pawn)) {
        error = "that colonist is downed or dead";
        return false;
    }
    if (combat_->rollLocked(pawn)) {
        error = "that colonist is rolling";
        return false;
    }
    // sneed 2026-12-09: no climbing while carrying someone or hauling something (stairs are fine).
    const bool handsFull = parkourHandsFull(reg, pawn);
    const Position& pos = reg.get<Position>(pawn);
    Mover& mover = reg.get<Mover>(pawn);
    if (mover.climbing(pos.level)) {
        error = "that colonist is climbing already";
        return false;
    }
    // The link from this cell whose other end lies most nearly the way the player pushes.
    const CellPos here = cellOf(pos);
    const float want = std::sqrt(dx * dx + dy * dy);
    const bool anyWay = !std::isfinite(want) || want < 1.0e-4f;
    const LevelLink* best = nullptr;
    CellPos to;
    float bestDot = 0.5f;  // within 60 degrees
    // A wall's face (a wall link, climbing.md) is climbed the parkour way when it can be: hand over hand, over the top
    // (sneed 2026-12-09); its link is the way up only if parkour can't climb it.
    const bool parkourFirst = !anyWay && parkour_->canClimbAhead(pawn, dx, dy);
    for (const LevelLink& link : map_.levelLinks()) {
        if ((link.low != here && link.high != here) || (link.wall && parkourFirst)) {
            continue;
        }
        const CellPos other = link.low == here ? link.high : link.low;
        const float ox = static_cast<float>(other.x - here.x);
        const float oy = static_cast<float>(other.y - here.y);
        const float along = std::sqrt(ox * ox + oy * oy);
        const float dot = anyWay || along <= 0.0f ? 1.0f : (ox * dx + oy * dy) / (along * want);
        if (dot >= bestDot && (best == nullptr || dot > bestDot)) {
            best = &link;
            to = other;
            bestDot = dot;
            if (anyWay) {
                break;
            }
        }
    }
    if (best == nullptr) {
        // No stairs: the jump key at a wall, a rock face or a roof's edge climbs it (sneed 2026-12-07).
        if (!anyWay && parkour_->climbAhead(pawn, dx, dy, true)) {
            return true;
        }
        error = handsFull ? "you can't climb while carrying something" : "there are no stairs or ladder that way";
        return false;
    }
    if (handsFull && (best->wall || parkourLadder(*things_, best->building))) {
        error = "you can't climb while carrying something";
        return false;
    }
    if (!map_.walkable(to)) {
        // Stairs up to open air (sneed 2026-12-09): say so rather than stand there.
        error = to.level > here.level ? "there is no floor at the top of the stairs yet: build a ceiling there"
                                      : "the foot of the stairs is blocked";
        return false;
    }
    mover.walkTo(pos.x, pos.y, std::vector<CellPos>{to});
    mover.vx = 0.0f;
    mover.vy = 0.0f;
    return true;
}

void Sim::hardLanding(Entity pawn, float height, float ux, float uy) {
    // sneed 2026-12-09: a high fall lands flat, hurt, and gets up slowly. Blunt damage on both legs and the torso (40%,
    // 40%, 20%), then knocked down forward (the way it was falling) for hardLandDownSeconds before the get-up.
    entt::registry& reg = things_->registry();
    if (!reg.valid(pawn) || !reg.all_of<Thing>(pawn)) {
        return;
    }
    const ParkourRules& rules = parkour_->rules();
    const FallHurt fall = falls_->hurt(pawn, height);
    const float amount = fall.blunt;
    const DefId blunt = health_->damageTypeId("Blunt");
    if (blunt.valid() && amount > 0.0f) {
        const std::vector<BodyPartInfo> parts = health_->bodyParts(reg.get<Thing>(pawn).def);
        for (size_t i = 0; i < parts.size(); ++i) {
            const float share = parts[i].def == "Leg" ? 0.4f : (parts[i].def == "Torso" ? 0.2f : 0.0f);
            if (share > 0.0f && health_->hasPart(pawn, static_cast<int>(i))) {
                health_->applyHit(pawn, blunt, amount * share, static_cast<int>(i));
            }
        }
    }
    if (fall.deadly) {
        health_->kill(pawn, DeathCause::Wounds);
    }
    if (health_->incapacitated(pawn)) {
        return;  // the fall put it down for good: no getting up
    }
    HitFrom from;
    const Position& at = reg.get<Position>(pawn);
    from.known = std::fabs(ux) + std::fabs(uy) > 0.0f;
    from.x = at.x - ux;
    from.y = at.y - uy;
    combat_->knockDown(pawn, from, amount, std::max(1, static_cast<int>(std::lround(rules.hardLandDownSeconds * 30.0f))));
}

void Sim::applySleepCommand(const SleepCommand& sleep, uint64_t id) {
    std::string error;
    if (sleep.wake) {
        if (!jobs_->sleepingByHand(sleep.pawn)) {
            commandFailed(id, "you aren't asleep");
            return;
        }
        jobs_->handsOnStop(sleep.pawn);
        if (travel_->kind() == SkipKind::Night) {
            travel_->cancel("you woke up", error);
        }
        return;
    }
    if (!travel_->playerNightNow()) {
        const NeedRules& rules = needs_->rules();
        commandFailed(id, "you can sleep from " + std::to_string(rules.nightFromHour) + ":00 to " + std::to_string(rules.nightToHour) + ":00");
        return;
    }
    if (travel_->skipping()) {
        commandFailed(id, "time is already being skipped");
        return;
    }
    const std::string threat = travel_->threat();
    if (!threat.empty()) {
        commandFailed(id, "you can't sleep now: " + threat);
        return;
    }
    if (!jobs_->handsOnSleep(sleep.pawn, sleep.bed, error)) {
        commandFailed(id, error);
        return;
    }
    if (!travel_->startPlayerNight(sleep.pawn, error)) {
        jobs_->handsOnStop(sleep.pawn);
        commandFailed(id, error);
    }
}

namespace {

template <typename T, typename = void>
struct SimHasPawn : std::false_type {};
template <typename T>
struct SimHasPawn<T, std::void_t<decltype(std::declval<const T&>().pawn)>> : std::is_same<std::decay_t<decltype(std::declval<const T&>().pawn)>, Entity> {};
template <typename T, typename = void>
struct SimHasPawns : std::false_type {};
template <typename T>
struct SimHasPawns<T, std::void_t<decltype(std::declval<const T&>().pawns)>>
    : std::is_same<std::decay_t<decltype(std::declval<const T&>().pawns)>, std::vector<Entity>> {};

}  // namespace

// Is this command an order to a guest of the colony (Travellers.h)? Looking after them is no order.
bool Sim::guestOrdered(const Command& command, std::optional<Command>& others) const {
    const entt::registry& reg = things_->registry();
    if (reg.storage<HouseGuest>() == nullptr || reg.view<const HouseGuest>().empty()) {
        return false;
    }
    const auto guest = [&](Entity e) { return e != kNoEntity && reg.valid(e) && reg.all_of<HouseGuest>(e); };
    return std::visit(
        [&](const auto& c) {
            using T = std::decay_t<decltype(c)>;
            if constexpr (std::is_same_v<T, DamagePawnCommand> || std::is_same_v<T, TendPawnCommand> || std::is_same_v<T, AssignBedCommand> ||
                          std::is_same_v<T, SetMedicalCareCommand> || std::is_same_v<T, UnstuckCommand> || std::is_same_v<T, SetFactionCommand>) {
                return false;
            } else if constexpr (SimHasPawn<T>::value) {
                return guest(c.pawn);
            } else if constexpr (SimHasPawns<T>::value) {
                if (std::none_of(c.pawns.begin(), c.pawns.end(), guest)) {
                    return false;
                }
                T rest = c;  // everybody else of the group does it
                rest.pawns.erase(std::remove_if(rest.pawns.begin(), rest.pawns.end(), guest), rest.pawns.end());
                if (!rest.pawns.empty()) {
                    others = Command{std::move(rest)};
                    return false;
                }
                return true;
            } else {
                return false;
            }
        },
        command);
}

void Sim::applyCommand(const Command& command, uint64_t id) {
    std::string error;
    if (things_->stopped() && standsStill(command)) {
        return;  // time stands still for them
    }
    if (const auto* step = std::get_if<DirectMoveCommand>(&command); step != nullptr && things_->struckStill(step->pawn)) {
        return;  // held by a blow for a few steps (hitstop.md); a jump or a roll pressed now starts when it is over
    }
    // A colonist in a mental break takes no orders: it isn't the player's to command until it is over.
    Entity ordered = kNoEntity;
    if (const auto* draft = std::get_if<DraftCommand>(&command)) {
        ordered = draft->drafted ? draft->pawn : kNoEntity;
    } else if (const auto* moveOrder = std::get_if<MoveOrderCommand>(&command)) {
        ordered = moveOrder->pawn;
    } else if (const auto* attack = std::get_if<AttackOrderCommand>(&command)) {
        ordered = attack->pawn;
    } else if (const auto* haul = std::get_if<OrderHaulCommand>(&command)) {
        ordered = haul->pawn;
    } else if (const auto* workHere = std::get_if<PrioritizeWorkCommand>(&command)) {
        ordered = workHere->pawn;
    } else if (const auto* slaveOrder = std::get_if<SlaveCommand>(&command)) {
        ordered = slaveOrder->pawn;
    } else if (const auto* control = std::get_if<ControlPawnCommand>(&command)) {
        ordered = control->pawn;
    } else if (const auto* hands = std::get_if<HandsOnCommand>(&command)) {
        ordered = hands->mode == HandsOnMode::Work ? hands->pawn : kNoEntity;
    }
    if (ordered != kNoEntity && mentalBreaks_->active(ordered)) {
        commandFailed(id, "that colonist is in a mental break");
        return;
    }
    std::optional<Command> others;
    if (guestOrdered(command, others)) {
        commandFailed(id, "that is a guest: they help, but nobody gives them orders");
        return;
    }
    if (others) {
        applyCommand(*others, id);
        return;
    }
    if (orderSpecial(command, id)) {
        return;
    }
    // Executions (executions.md).
    if (const auto* execute = std::get_if<ExecuteCommand>(&command)) {
        if (!things_->spawned(execute->pawn) || !things_->registry().all_of<PlayerControl>(execute->pawn)) {
            commandFailed(id, "that pawn isn't under direct control");
            return;
        }
        if (execute->mode == ExecuteMode::Stop) {
            executions_->stop(execute->pawn);
            return;
        }
        const Entity target = execute->target != kNoEntity ? execute->target : executions_->executable(execute->pawn);
        if (things_->stopped() || riding_->of(execute->pawn) != nullptr || aircraft_->ridden(execute->pawn) != nullptr || parkour_->busy(execute->pawn)) {  // stopped time: the other one can't play its part
            commandFailed(id, "not now");
        } else if (!executions_->begin(execute->pawn, target, error)) {
            commandFailed(id, error);
        }
        return;
    }
    if (const auto* lies = std::get_if<BodyLiesCommand>(&command)) {
        entt::registry& reg = things_->registry();
        const float l = std::hypot(lies->headX, lies->headY);
        if (things_->spawned(lies->pawn) && reg.all_of<Health>(lies->pawn) && l > 0.01f && std::isfinite(l) &&
            std::hypot(lies->ahead, lies->right, lies->height) < 3.0f) {
            reg.emplace_or_replace<BodyLies>(lies->pawn, BodyLies{lies->headX / l, lies->headY / l, lies->onBack, lies->ahead, lies->right, lies->height});
        }
        return;
    }
    // Lugging a downed pawn (pawn-carry.md): X picks one up or sets it down; with a body on the back the hands are full, so
    // no shooting, swinging, rolling, jumping, sliding, climbing or taking cover.
    // A dead machine as the target takes its core instead (sneed 2026-12-10: machines are no longer carried).
    if (const auto* carryCmd = std::get_if<CarryPawnCommand>(&command)) {
        const bool wreck = !carryCmd->putDown && things_->registry().valid(carryCmd->target) &&
                           things_->registry().all_of<Thing, Health>(carryCmd->target) &&
                           things_->registry().get<Health>(carryCmd->target).dead &&
                           things_->defs().get(things_->registry().get<Thing>(carryCmd->target).def).flag("race.mechanical");
        const bool seated = carryCmd->putDown && storySeat(carryCmd->pawn, error);
        const bool ok = seated            ? true
                        : carryCmd->putDown ? pawnCarrier_->putDown(carryCmd->pawn, error)
                        : wreck           ? lootCore(carryCmd->pawn, carryCmd->target, error)
                                          : pawnCarrier_->pickUp(carryCmd->pawn, carryCmd->target, error);
        if (!ok) {
            commandFailed(id, error);
        }
        return;
    }
    {
        const Entity actor = std::visit(
            [](const auto& c) -> Entity {
                using Type = std::decay_t<decltype(c)>;
                if constexpr (std::is_same_v<Type, ShootCommand> || std::is_same_v<Type, MeleeCommand> ||
                              std::is_same_v<Type, DodgeRollCommand> || std::is_same_v<Type, JumpCommand> ||
                              std::is_same_v<Type, SlideCommand> || std::is_same_v<Type, CoverCommand> ||
                              std::is_same_v<Type, ClimbCommand>) {
                    return c.pawn;
                } else {
                    return kNoEntity;
                }
            },
            command);
        if (actor != kNoEntity && pawnCarrier_->carrying(actor) != kNoEntity) {
            commandFailed(id, "carrying someone: put them down first");
            return;
        }
        if (actor != kNoEntity && riding_->boarding(actor)) {
            commandFailed(id, "riding: still getting on");
            return;
        }
        riding_->cutGettingOff(actor);
        if (actor != kNoEntity && std::holds_alternative<ShootCommand>(command) && riding_->shootsOwnGun(actor)) {
            const ShootCommand& shot = std::get<ShootCommand>(command);
            if (shot.target == kNoEntity && !riding_->inArc(actor, shot.x, shot.y)) {
                commandFailed(id, "riding: that is further round than it can turn");
                return;
            }
            // From the saddle, or a seat whose hands are free: its own gun (riding.md).
        } else if (actor != kNoEntity && riding_->onAnimal(actor)) {
            commandFailed(id, "riding: get off first");
            return;
        } else if (actor != kNoEntity && (aircraft_->ridden(actor) != nullptr || riding_->of(actor) != nullptr)) {
            commandFailed(id, "riding: the machine's guns are the hands' now");
            return;
        }
    }
    // Jump packs and flying machines (docs/design/aircraft.md); a rider's walking moves are the machine's.
    if (std::holds_alternative<GliderCommand>(command) || std::holds_alternative<JetJumpCommand>(command) || std::holds_alternative<AircraftCommand>(command) ||
        std::holds_alternative<PilotCommand>(command)) {
        if (const auto* early = std::get_if<PilotCommand>(&command); early != nullptr && riding_->boarding(early->pawn)) {
            return;  // not in the saddle yet
        }
        if (const auto* reins = std::get_if<PilotCommand>(&command); reins != nullptr && riding_->onAnimal(reins->pawn)) {
            std::string ignored;
            riding_->pilot(reins->pawn, reins->fx, reins->fy, reins->boost, ignored);
            return;
        }
        applyFlightCommand(command, id);
        return;
    }
    if (const auto* riderMove = std::get_if<DirectMoveCommand>(&command); riderMove != nullptr &&
        (aircraft_->ridden(riderMove->pawn) != nullptr || riding_->of(riderMove->pawn) != nullptr || riding_->gettingOff(riderMove->pawn))) {
        return;
    }
    if (const auto* ride = std::get_if<RideCommand>(&command)) {
        applyRideCommand(*ride, id);
        return;
    }
    // Slides and cover (parkour.md "More moves", take-cover.md): apart from the chain below too.
    if (const auto* slideCmd = std::get_if<SlideCommand>(&command)) {
        if (!things_->exists(slideCmd->pawn) || !things_->registry().all_of<PlayerControl>(slideCmd->pawn)) {
            commandFailed(id, "that pawn isn't under direct control");
        } else if (coverTaker_->inCover(slideCmd->pawn)) {
            commandFailed(id, "that pawn is in cover");
        } else if (!parkour_->slide(slideCmd->pawn, error)) {
            commandFailed(id, error);
        }
        return;
    }
    if (const auto* coverCmd = std::get_if<CoverCommand>(&command)) {
        if (!things_->exists(coverCmd->pawn) || !things_->registry().all_of<PlayerControl>(coverCmd->pawn)) {
            commandFailed(id, "that pawn isn't under direct control");
        } else if (!coverCmd->take) {
            coverTaker_->leave(coverCmd->pawn);
        } else if (parkour_->busy(coverCmd->pawn) || things_->registry().any_of<Perch>(coverCmd->pawn) ||
                   combat_->rollLocked(coverCmd->pawn)) {
            commandFailed(id, "that pawn is busy moving");
        } else if (!coverTaker_->take(coverCmd->pawn, error)) {
            commandFailed(id, error);
        }
        return;
    }
    if (const auto* coverAim = std::get_if<CoverAimCommand>(&command)) {
        if (!coverTaker_->aim(coverAim->pawn, coverAim->aiming, error)) {
            commandFailed(id, error);
        }
        return;
    }
    if (const auto* gaitCmd = std::get_if<SetGaitCommand>(&command)) {
        entt::registry& reg = things_->registry();
        if (!things_->exists(gaitCmd->pawn) || !reg.all_of<PlayerControl>(gaitCmd->pawn)) {
            commandFailed(id, "that pawn isn't under direct control");
        } else if (static_cast<uint8_t>(gaitCmd->gait) >= kGaitCount) {
            commandFailed(id, "no such gait");
        } else if (gaitCmd->gait == Gait::Sprint && melee_->soulsOn() && melee_->stamina(gaitCmd->pawn) <= 0.0f) {
            commandFailed(id, "out of stamina");
        } else {
            GaitState* g = reg.try_get<GaitState>(gaitCmd->pawn);
            if (g == nullptr && gaitCmd->gait != Gait::Run) {
                g = &reg.emplace<GaitState>(gaitCmd->pawn);
            }
            if (g != nullptr) {
                g->chosen = gaitCmd->gait;
            }
        }
        return;
    }
    // Apart from the chain below: MSVC stops at 128 nested else-ifs (C1061).
    if (const auto* assaultCmd = std::get_if<AssaultCommand>(&command)) {
        std::string why;
        Sim* there = otherMap(assaultCmd->map);
        if (there == nullptr) {
            commandFailed(id, "no caravan has been to that tile");
        } else if (!there->assaultCommand(assaultCmd->action, assaultCmd->faction, why)) {
            commandFailed(id, why);
        }
        return;
    }
    if (const auto* levelEarth = std::get_if<LevelEarthCommand>(&command)) {
        const float base = std::round(static_cast<float>(levelEarth->baseCm) / 100.0f / Map::kLevelStepM) * Map::kLevelStepM;
        if (construction_->planLevelEarth(levelEarth->area, base) == 0) {
            commandFailed(id, "no ground there can be levelled to that height");
        }
        return;
    }
    if (const auto* cancelEarth = std::get_if<CancelEarthworksCommand>(&command)) {
        if (construction_->cancelEarthworks(cancelEarth->area) == 0) {
            commandFailed(id, "no earthworks planned there");
        }
        return;
    }
    if (const auto* onMap = std::get_if<MapCommand>(&command)) {
        // For another map (outland.md step 3): handed to that map's sim, applied on its next step.
        Sim* other = otherMap(onMap->tile);
        Command inner;
        if (other == nullptr) {
            commandFailed(id, "there is no map on that tile");
        } else if (!commandFromText(onMap->command, inner, error)) {
            commandFailed(id, "that isn't a command: " + error);
        } else if (std::holds_alternative<MapCommand>(inner)) {
            commandFailed(id, "a map command can't hold another");
        } else {
            other->submit(std::move(inner));
        }
        return;
    }
    if (const auto* outingCmd = std::get_if<OutingCommand>(&command)) {
        if (!outland_->order(outingCmd->pawn, outingCmd->x, outingCmd->y, error)) {
            commandFailed(id, error);
        }
        return;
    }
    if (const auto* moveCmd = std::get_if<MoveBuildingCommand>(&command)) {
        if (!jobs_->orderMove(moveCmd->thing, moveCmd->cell, moveCmd->rot, moveCmd->cancel, error)) {
            commandFailed(id, error);
        }
        return;
    }
    if (const auto* draftOrder = std::get_if<DraftOrderCommand>(&command)) {
        entt::registry& reg = things_->registry();
        const Fighter* fighter = reg.valid(draftOrder->pawn) ? reg.try_get<Fighter>(draftOrder->pawn) : nullptr;
        const JobType type = draftOrder->order == DraftOrder::Rescue  ? JobType::Rescue
                             : draftOrder->order == DraftOrder::Tend ? JobType::TendPatient
                                                                     : JobType::CapturePrisoner;
        const bool arrest = draftOrder->order == DraftOrder::Arrest;
        if (fighter == nullptr || !fighter->drafted) {
            commandFailed(id, "that pawn isn't drafted");
        } else if (!things_->spawned(draftOrder->target) || draftOrder->target == draftOrder->pawn) {
            commandFailed(id, "that isn't someone on the map");
        } else if ((draftOrder->order == DraftOrder::Capture || arrest) && reg.all_of<Animal>(draftOrder->target)) {
            commandFailed(id, "animals can't be taken prisoner: tame or hunt them");  // sneed 2026-12-10
        } else if (arrest && health_->incapacitated(draftOrder->target)) {
            commandFailed(id, "a downed pawn is captured, not arrested");
        } else if (arrest && !prisoners_->setArrest(draftOrder->target, true, error)) {
            commandFailed(id, error);
        } else if (!jobs_->orderDraftJob(draftOrder->pawn, draftOrder->target, type, error)) {
            if (arrest) {
                std::string ignored;
                prisoners_->setArrest(draftOrder->target, false, ignored);
            }
            commandFailed(id, error);
        } else {
            fighters_->beginJob(draftOrder->pawn);
        }
        return;
    }
    if (const auto* gathering = std::get_if<GatheringCommand>(&command)) {
        std::string why;
        if (!gatherings_->apply(*gathering, why)) {
            commandFailed(id, why);
        }
        return;
    }
    if (const auto* wire = std::get_if<WireCommand>(&command)) {
        std::string why;
        if (wire->action == WireAction::Place) {
            const Def* tool = defs_->find("Things", "WireTool");
            if ((tool != nullptr && !research_->unlocked(*tool, why)) || wires_->place(wire->a, wire->b, why) == 0) {
                commandFailed(id, why);
            }
        } else if (!wires_->remove(wire->wire, wire->action == WireAction::Remove, why)) {
            commandFailed(id, why);
        }
        return;
    }
    if (const auto* water = std::get_if<WaterOrderCommand>(&command)) {
        applyWaterOrder(*water, id);
        return;
    }
    if (const auto* road = std::get_if<RoadCommand>(&command)) {
        applyRoadCommand(*road, id);
        return;
    }
    if (const auto* department = std::get_if<DepartmentCommand>(&command)) {
        applyDepartmentCommand(*department, id);
        return;
    }
    if (const auto* god = std::get_if<GodModeCommand>(&command)) {
        applyGodModeCommand(*god, id);
        return;
    }
    if (const auto* ability = std::get_if<AbilityCommand>(&command)) {
        applyAbilityCommand(*ability, id);
        return;
    }
    if (const auto* mountain = std::get_if<VolcanoCommand>(&command)) {
        applyVolcanoCommand(*mountain, id);
        return;
    }
    if (const auto* storm = std::get_if<CycloneCommand>(&command)) {
        applyCycloneCommand(*storm, id);
        return;
    }
    if (const auto* devEvent = std::get_if<DevEventCommand>(&command)) {
        applyDevEventCommand(*devEvent, id);
        return;
    }
    if (const auto* mark = std::get_if<ThingMarkCommand>(&command)) {
        entt::registry& reg = things_->registry();
        const Entity thing = mark->thing;
        if (mark->mark == ThingMark::GlassRoofGable || mark->mark == ThingMark::GlassRoofArch || mark->mark == ThingMark::GlassRoofDome) {
            const Footprint* footprint = things_->spawned(thing) ? reg.try_get<Footprint>(thing) : nullptr;
            const GlassRoofStyle style = mark->mark == ThingMark::GlassRoofArch  ? GlassRoofStyle::Arch
                                         : mark->mark == ThingMark::GlassRoofDome ? GlassRoofStyle::Dome
                                                                                  : GlassRoofStyle::Gable;
            if (footprint == nullptr || !glassHouses_->setStyle(footprint->origin, style)) {
                commandFailed(id, "only a glass house's wall or door can choose its roof");
            }
            return;
        }
        if (mark->mark == ThingMark::DestroyNest) {
            std::string why;
            if (!mounds_->order(thing, mark->on, why)) {
                commandFailed(id, why);
            }
            return;
        }
        if (mark->mark == ThingMark::DoorAuto || mark->mark == ThingMark::DoorStayOpen || mark->mark == ThingMark::DoorStayShut) {
            if (!things_->spawned(thing) || !reg.all_of<Door>(thing) || reg.all_of<Unowned>(thing)) {
                commandFailed(id, "only one of the colony's doors can be told to stay open or shut");
                return;
            }
            const DoorOrder order = mark->mark == ThingMark::DoorAuto || !mark->on ? DoorOrder::Auto
                                    : mark->mark == ThingMark::DoorStayOpen        ? DoorOrder::StayOpen
                                                                                   : DoorOrder::StayShut;
            movement_->orderDoor(reg, map_, thing, order);
            return;
        }
        if (mark->mark == ThingMark::Upright) {
            if (!things_->spawned(thing) || !topple_->toppled(thing)) {
                commandFailed(id, "only a knocked-over building can be stood up");
            } else if (mark->on) {
                reg.emplace_or_replace<UprightMarked>(thing);
            } else {
                reg.remove<UprightMarked>(thing);
            }
            return;
        }
        const bool item = things_->spawned(thing) && reg.all_of<StackCount, Thing>(thing);
        const Health* body = things_->spawned(thing) ? reg.try_get<Health>(thing) : nullptr;
        const bool corpse = body != nullptr && body->dead;
        if (!item && !corpse) {
            commandFailed(id, "only an item or a body can be marked");
            return;
        }
        const bool needsHaul = item && thingNeedsHaulMark(defs_->get(reg.get<Thing>(thing).def));
        if (mark->mark == ThingMark::Haul) {
            if (!needsHaul) {
                commandFailed(id, "that is hauled anyway; only chunks wait for a haul mark");
                return;
            }
            if (mark->on) {
                reg.emplace_or_replace<HaulMarked>(thing);
            } else {
                reg.remove<HaulMarked>(thing);
            }
            return;
        }
        if (needsHaul) {
            commandFailed(id, "a chunk can't be forbidden; mark it to be hauled instead");
            return;
        }
        if (mark->on) {
            reg.emplace_or_replace<Forbidden>(thing);
        } else {
            reg.remove<Forbidden>(thing);
        }
        return;
    }
    if (const auto* setRepair = std::get_if<SetRepairCommand>(&command)) {
        entt::registry& reg = things_->registry();
        if (!things_->spawned(setRepair->thing) || !reg.all_of<Footprint, HitPoints>(setRepair->thing) ||
            reg.all_of<ConstructionSite>(setRepair->thing)) {
            commandFailed(id, "that isn't a built building");
        } else if (reg.all_of<Unowned>(setRepair->thing)) {
            commandFailed(id, "that isn't the colony's to repair");
        } else if (setRepair->repair) {
            reg.remove<NoRepair>(setRepair->thing);
        } else {
            reg.emplace_or_replace<NoRepair>(setRepair->thing);
        }
        return;
    }
    if (const auto* workHere = std::get_if<PrioritizeWorkCommand>(&command)) {
        // Called up by the alarm but not drafted: the player's order comes first (sneed 2026-12-05); it leaves the fight
        // for the work, and the alarm leaves it be until the order is done (RaidSystem::callUp).
        if (const Fighter* called = things_->registry().valid(workHere->pawn) ? things_->registry().try_get<Fighter>(workHere->pawn) : nullptr;
            called != nullptr && called->defending && !called->drafted) {
            fighters_->standDown(workHere->pawn);
        }
        if (!jobs_->orderWorkHere(workHere->pawn, workHere->cell, error, workHere->task)) {
            commandFailed(id, error);
        }
        return;
    }
    if (const auto* slaveOrder = std::get_if<SlaveCommand>(&command)) {
        if (!prisoners_->orderOversee(slaveOrder->pawn, slaveOrder->slave, error)) {
            commandFailed(id, error);
        }
        return;
    }
    if (const auto* unstuck = std::get_if<UnstuckCommand>(&command)) {
        std::string why;
        if (!unstuckPawn(unstuck->pawn, why)) {
            commandFailed(id, why);
        }
        return;
    }
    if (const auto* pod = std::get_if<PodCommand>(&command)) {
        applyPodCommand(*pod, id);
        return;
    }
    if (const auto* scanner = std::get_if<ScannerCommand>(&command)) {
        applyScannerCommand(*scanner, id);
        return;
    }
    if (const auto* bag = std::get_if<InventoryCommand>(&command)) {
        applyInventoryCommand(*bag, id);
        return;
    }
    if (const auto* fightGear = std::get_if<SetOutfitFightGearCommand>(&command)) {
        std::string why;
        if (!apparel_->setFightGear(fightGear->outfit, fightGear->armourInBag, fightGear->clothesInBag, why)) {
            commandFailed(id, why);
        }
        return;
    }
    if (const auto* dressAs = std::get_if<SetOutfitLookCommand>(&command)) {
        std::string why;
        if (!apparel_->setLook(dressAs->outfit, dressAs->female, dressAs->look, why)) {
            commandFailed(id, why);
        }
        return;
    }
    if (const auto* restore = std::get_if<RestoreZoneCommand>(&command)) {
        // An undone zone deletion (sneed 2026-12-10, Ctrl+Z): the zone again, with its settings.
        std::string why;
        bool made = false;
        if (restore->kind == 0) {
            const ZoneId zone = zones_->createStockpile(restore->cells, restore->priority == StoragePriority::Unstored ? StoragePriority::Normal : restore->priority);
            made = zone != kNoZone;
            for (const std::string& name : restore->disallowed) {
                const DefId def = defs_->idOf("Things", name);
                if (made && def.valid()) {
                    zones_->setAllowed(zone, def, false);
                }
            }
        } else if (restore->kind == 1) {
            made = farming_->createZone(restore->cells, defs_->idOf("Things", restore->crop), why) != kNoGrowingZone;
        } else if (restore->kind == 2) {
            made = husbandry_->createZone(restore->cells) != kNoAnimalZone;
        }
        if (!made) {
            commandFailed(id, why.empty() ? std::string("none of those cells can hold the zone now") : why);
        }
        return;
    }
    if (const auto* gearChoice = std::get_if<GearChoiceCommand>(&command)) {
        std::string why;
        if (!applyGearChoice(*gearChoice, why)) {
            commandFailed(id, why);
        }
        return;
    }
    if (const auto* hideGear = std::get_if<HideGearCommand>(&command)) {
        std::string why;
        if (!apparel_->setHideGear(hideGear->pawn, hideGear->hide, why)) {
            commandFailed(id, why);
        }
        return;
    }
    if (const auto* sleep = std::get_if<SleepCommand>(&command)) {
        applySleepCommand(*sleep, id);
        return;
    }
    if (const auto* roofArea = std::get_if<SetRoofAreaCommand>(&command)) {
        if (roofArea->mark > 2) {
            commandFailed(id, "SetRoofArea needs mark 0 (none), 1 (build roof) or 2 (no roof)");
        } else if (rooms_->paintRoofArea(roofArea->area, static_cast<RoofMark>(roofArea->mark)) == 0) {
            commandFailed(id, "the roof area is already so there");
        }
        return;
    }
    if (const auto* landingZone = std::get_if<SetLandingZoneCommand>(&command)) {
        if (landing_->paintZone(landingZone->area, landingZone->add) == 0) {
            commandFailed(id, "the landing zone is already so there");
        }
        return;
    }
    if (const auto* edit = std::get_if<EditColonistCommand>(&command)) {
        error.clear();
        if (!editColonist(*edit, error)) {
            commandFailed(id, error);
        }
        return;
    }
    if (const auto* setTraits = std::get_if<SetColonistTraitsCommand>(&command)) {
        error.clear();
        if (!setStartingTraits(*setTraits, error)) {
            commandFailed(id, error);
        }
        return;
    }
    if (const auto* setGrime = std::get_if<SetGrimeCommand>(&command)) {
        const Thing* thing = things_->exists(setGrime->pawn) ? things_->registry().try_get<Thing>(setGrime->pawn) : nullptr;
        if (thing == nullptr || thing->category != ThingCategory::Pawn) {
            commandFailed(id, "only a pawn has grime");
        } else {
            const PawnGrime* had = grime_->of(setGrime->pawn);
            grime_->set(setGrime->pawn, setGrime->dirtLegs, setGrime->dirtBody, had != nullptr ? had->blood : 0.0f,
                        had != nullptr ? had->bloodKind : -1, had != nullptr ? had->bloodAt : time_.seconds);
        }
        return;
    }
    if (const auto* group = std::get_if<SetWorkGroupCommand>(&command)) {
        Colonist* colonist = things_->exists(group->pawn) ? things_->registry().try_get<Colonist>(group->pawn) : nullptr;
        if (colonist == nullptr) {
            commandFailed(id, "only a colonist can be put in a work group");
        } else if (group->group.size() > Colonist::kMaxWorkGroupLength) {
            commandFailed(id, "a work group's name is at most 24 characters");
        } else {
            colonist->workGroup = group->group;
            departments_->groupChanged(group->pawn);
        }
        return;
    }
    if (const auto* focus = std::get_if<FocusCommand>(&command)) {
        std::string why;
        if (!melee_->focusCommand(focus->pawn, focus->target, focus->mode, &why, focus->viewX, focus->viewY, focus->anySide)) {
            commandFailed(id, why);
        }
        return;
    }
    if (const auto* response = std::get_if<SetFightResponseCommand>(&command)) {
        std::string why;
        if (!melee_->setResponse(response->pawn, response->response, &why)) {
            commandFailed(id, why);
        }
        return;
    }
    if (const auto* alert = std::get_if<SetAlertCommand>(&command)) {
        std::string why;
        if (alert->alert > static_cast<uint8_t>(Alert::Alerted)) {
            commandFailed(id, "no such alert state");
        } else if (!fighters_->setAlert(alert->pawn, static_cast<Alert>(alert->alert), why)) {
            commandFailed(id, why);
        }
        return;
    }
    if (const auto* patch = std::get_if<PatchCommand>(&command)) {
        std::string why;
        if (!patches_->patch(patch->pawn, true, why)) {
            commandFailed(id, why);
        }
        return;
    }
    if (const auto* fac = std::get_if<FacilityCommand>(&command)) {
        std::string facError;
        if (!things_->exists(fac->building) || !things_->registry().all_of<Thing>(fac->building)) {
            commandFailed(id, "that building doesn't exist");
        } else if (!facilities_->command(fac->building, fac->action, fac->pawn, facError)) {
            commandFailed(id, facError);
        }
        return;
    }
    if (const auto* call = std::get_if<MountCallCommand>(&command)) {
        std::string why;
        if (!callMount(*call, why)) {
            commandFailed(id, why);
        }
        return;
    }
    if (const auto* point = std::get_if<TravelToPointCommand>(&command)) {
        std::string why;
        if (!travelToPoint(point->point, why)) {
            commandFailed(id, why);
        }
        return;
    }
    if (const auto* place = std::get_if<ClaimPlaceCommand>(&command)) {
        const bool here = place->tile < 0 || world_ == nullptr || place->tile == world_->startTile();
        Sim* map = here ? this : otherMap(place->tile);
        std::string why = "nobody has been there yet";
        if (map == nullptr || !map->sites_->claim(place->cell, why)) {
            commandFailed(id, why);
        }
        return;
    }
    if (const auto* tuning = std::get_if<QuestTuningCommand>(&command)) {
        quests_->tune(tuning->set);
        return;
    }
    if (const auto* tuned = std::get_if<AbilityTuningCommand>(&command)) {
        tuneAbilities(tuned->set);
        return;
    }
    if (const auto* party = std::get_if<PartyCommand>(&command)) {
        std::string why;
        if (!partyCommand(*party, why)) {
            commandFailed(id, why);
        }
        return;
    }
    if (const auto* squad = std::get_if<SquadCommand>(&command)) {
        std::string why;
        bool ok = true;
        const Formation formation = static_cast<Formation>(std::min<int>(squad->formation, kFormationCount - 1));
        switch (squad->action) {
            case SquadAction::Enable: squads_->setEnabled(true); break;
            case SquadAction::Disable: squads_->setEnabled(false); break;
            case SquadAction::Order:
                ok = squads_->order(squad->pawns, static_cast<SquadGoal>(std::min<int>(squad->goal, kSquadGoalCount - 1)), squad->cell,
                                    squad->hasFacing, squad->facing, squad->radius, squad->guard, formation, squad->spacing, why);
                break;
            case SquadAction::Formation: ok = squads_->setFormation(squad->pawns, formation, squad->spacing, why); break;
            case SquadAction::Disband: squads_->disband(squad->pawns); break;
            case SquadAction::SetGroup: ok = squads_->setGroup(squad->group, squad->pawns, why); break;
        }
        if (!ok) {
            commandFailed(id, why);
        }
        return;
    }
    if (const auto* ally = std::get_if<AllyCommand>(&command)) {
        std::string why;
        Sim* there = ally->map < 0 ? this : otherMap(ally->map);
        if (there == nullptr) {
            commandFailed(id, "no caravan has been to that tile");
        } else if (!there->allyCommand(*ally, why)) {
            commandFailed(id, why);
        }
        return;
    }
    if (const auto* traffic = std::get_if<TrafficCommand>(&command)) {
        std::string why;
        Sim* there = traffic->map < 0 ? this : otherMap(traffic->map);
        if (there == nullptr) {
            commandFailed(id, "nobody of the colony is on that tile");
        } else if (!there->trafficCommand(*traffic, why)) {
            commandFailed(id, why);
        }
        return;
    }
    if (const auto* convoy = std::get_if<ConvoyCommand>(&command)) {
        std::string why;
        Sim* there = convoy->map < 0 ? this : otherMap(convoy->map);
        if (there == nullptr) {
            commandFailed(id, "nobody of the colony is on that tile");
            return;
        }
        ConvoySystem& road = *there->convoys_;
        const bool ok = convoy->action == "hail"     ? road.hail(convoy->visit, convoy->pawn, why)
                        : convoy->action == "guard"  ? road.guard(convoy->visit, convoy->pawn, why)
                        : convoy->action == "demand" ? road.demand(convoy->visit, convoy->pawn, why)
                        : convoy->action == "attack" ? road.attack(convoy->visit, convoy->pawn, why)
                        : convoy->action == "unload" ? road.unload(convoy->visit, convoy->pawn, convoy->carrier, why)
                                                     : (why = "nobody knows what to do", false);
        if (!ok) {
            commandFailed(id, why);
        }
        return;
    }
    if (const auto* army = std::get_if<CommanderCommand>(&command)) {
        std::string why;
        bool ok = true;
        switch (army->action) {
            case CommanderAction::Attack: ok = commander_->start(army->pawns, ArmyStance::Attack, army->cell, army->style, why); break;
            case CommanderAction::Defend: ok = commander_->start(army->pawns, ArmyStance::Defend, army->cell, std::string(), why); break;
            case CommanderAction::Stop: ok = commander_->stop(army->pawns, why); break;
            case CommanderAction::RaidsOn: commander_->setRaids(true, army->side); break;
            case CommanderAction::RaidsOff: commander_->setRaids(false, army->side); break;
            case CommanderAction::PlansOn: commander_->setPlanning(true); break;
            case CommanderAction::PlansOff: commander_->setPlanning(false); break;
        }
        if (!ok) {
            commandFailed(id, why);
        }
        return;
    }
    if (const auto* square = std::get_if<SetWorkSquareCommand>(&command)) {
        std::string why;
        if (!setWorkSquare(square->half, why)) {
            commandFailed(id, why);
        }
        return;
    }
    if (const auto* options = std::get_if<SetCombatOptionsCommand>(&command)) {
        combat_->setRecoveryTurnLock(options->recoveryTurnLock);
        combat_->setSwingMove(options->swingMove);
        combat_->setParryAllowed(options->parry);
        combat_->setHitStop(std::isfinite(options->hitStop) ? std::clamp(options->hitStop, 0.0f, 2.0f) : 1.0f);
        parkour_->setLateJump(options->lateJump);
        return;
    }
    if (const auto* day = std::get_if<SetDayLengthCommand>(&command)) {
        if (!dayMinutesValid(day->minutes)) {
            commandFailed(id, "a day lasts 48 to 120 minutes, not " + std::to_string(day->minutes));
        } else {
            setDayMinutes(day->minutes);
        }
        return;
    }
    if (const auto* shield = std::get_if<ShieldCommand>(&command)) {
        std::string why;
        if (!combat_->setBlocking(shield->pawn, shield->up, &why, false, kNoEntity, shield->hasDir, shield->dirX, shield->dirY)) {
            commandFailed(id, why);
        }
        return;
    }
    // The comms console, before the long chain below (MSVC's limit on nested else-ifs).
    if (const auto* comms = std::get_if<CommsCommand>(&command)) {
        if (comms->action != "RequestCaravan") {
            commandFailed(id, "no comms action '" + comms->action + "' (RequestCaravan)");
        } else if (comms->negotiator != kNoEntity && mentalBreaks_->active(comms->negotiator)) {
            commandFailed(id, "that colonist is in a mental break");
        } else if (!trade_->requestCaravan(comms->faction, comms->traderKind, comms->negotiator, error)) {
            commandFailed(id, error);
        }
        return;
    }
    if (const auto* spawn = std::get_if<SpawnThingCommand>(&command)) {
        const DefId def = defs_->idOf("Things", spawn->def);
        Entity thing = kNoEntity;
        if (!def.valid()) {
            commandFailed(id, "no Things def '" + spawn->def + "'");
        } else if ((thing = things_->spawn(def, spawn->cell, spawn->count, spawn->rot)) == kNoEntity) {
            commandFailed(id, "can't put " + spawn->def + " at " + simCellText(spawn->cell));
        } else if (things_->registry().all_of<Mover>(thing) && !things_->registry().all_of<Animal>(thing) &&
                   defs_->get(def).text("race.intelligence") == "Mechanoid") {
            // A war machine (sneed 2026-11-30, the gun range's machines): no colonist, no looks; it comes with its own gun.
            const std::string weapon = defs_->get(def).text("race.weapon");
            if (!weapon.empty()) {
                const Entity gun = things_->spawn(weapon, spawn->cell);
                if (gun != kNoEntity && !combat_->equip(thing, gun)) {
                    things_->destroy(gun);
                }
            }
        } else if (things_->registry().all_of<Mover>(thing) && !things_->registry().all_of<Animal>(thing)) {
            jobs_->addWorker(thing);  // until factions: every pawn is a colonist
            const uint64_t looksSeed = splitMix64(settings_.seed ^ 0x7370617776ULL ^ (static_cast<uint64_t>(time_.seconds) << 20) ^
                                                  entt::to_integral(thing));
            const bool female = (splitMix64(looksSeed) & 1) != 0;
            giveLooks(thing, looksSeed, female, "Baseline");
            if (PawnLooks* looks = things_->registry().try_get<PawnLooks>(thing)) {
                looks->name = randomFirstName(*defs_, looksSeed, looks->female);  // so the HP bar and the kill feed name it
            }
        }
        if (thing != kNoEntity && spawn->cell.level == Map::kSkyLevel && map_.buildingAt(spawn->cell) == thing) {
            // Put down on a floating top: on level ground, as a built one.
            construction_->evenTop(footprintRect(spawn->cell, static_cast<int>(defs_->get(def).number("size.0", 1.0)), static_cast<int>(defs_->get(def).number("size.1", 1.0)), spawn->rot));
        }
    } else if (const auto* destroy = std::get_if<DestroyThingCommand>(&command)) {
        if (!things_->exists(destroy->thing) || !things_->registry().all_of<Thing>(destroy->thing)) {
            commandFailed(id, "that thing doesn't exist");
        } else if (things_->registry().all_of<EquippedBy>(destroy->thing)) {
            commandFailed(id, "a pawn is holding or wearing that thing");
        } else {
            combat_->dropGear(destroy->thing);
            explosives_->dropBelt(destroy->thing);
            jobs_->forget(destroy->thing);
            fighters_->forget(destroy->thing);
            raids_->forget(destroy->thing);
            convoys_->forget(destroy->thing);
            traffic_->forget(destroy->thing);
            mentalBreaks_->forget(destroy->thing);
            things_->destroy(destroy->thing);
        }
    } else if (const auto* damage = std::get_if<DamagePawnCommand>(&command)) {
        const DefId type = health_->damageTypeId(damage->damageType);
        if (!health_->tracks(damage->pawn)) {
            commandFailed(id, "that thing has no body to hurt");
        } else if (!type.valid()) {
            commandFailed(id, "no DamageTypes def '" + damage->damageType + "'");
        } else if (!(damage->amount > 0.0f)) {
            commandFailed(id, "damage must be more than zero");
        } else if (!health_->applyDamage(damage->pawn, type, damage->amount, damage->part, rng_)) {
            commandFailed(id, "can't hurt that pawn there (dead, or the part is gone)");
        }
    } else if (const auto* tend = std::get_if<TendPawnCommand>(&command)) {
        if (!health_->tracks(tend->pawn)) {
            commandFailed(id, "that thing has no body to tend");
        } else if (health_->tendAll(tend->pawn, tend->quality) == 0) {
            commandFailed(id, "nothing to tend");
        }
    } else if (const auto* work = std::get_if<SetWorkPriorityCommand>(&command)) {
        const DefId type = defs_->idOf("WorkTypes", work->workType);
        if (!type.valid()) {
            commandFailed(id, "no WorkTypes def '" + work->workType + "'");
        } else if (!jobs_->setPriority(work->pawn, type, work->priority, error)) {
            commandFailed(id, error);
        } else {
            departments_->noteOwn(work->pawn, kOwnWork);
        }
    } else if (const auto* create = std::get_if<CreateStockpileCommand>(&command)) {
        if (create->priority == StoragePriority::Unstored) {
            commandFailed(id, "a stockpile's priority can't be Unstored");
        } else if (zones_->createStockpile(create->area, create->priority) == kNoZone) {
            commandFailed(id, "no cell there can hold a stockpile");
        }
    } else if (const auto* remove = std::get_if<RemoveZoneCellsCommand>(&command)) {
        if (zones_->removeCells(remove->area) == 0) {
            commandFailed(id, "no zone there");
        }
    } else if (const auto* priority = std::get_if<SetStockpilePriorityCommand>(&command)) {
        if (!zones_->setPriority(priority->zone, priority->priority)) {
            commandFailed(id, zones_->find(priority->zone) ? "a stockpile's priority can't be Unstored" : "no such zone");
        }
    } else if (const auto* allowed = std::get_if<SetStockpileAllowedCommand>(&command)) {
        const DefId def = defs_->idOf("Things", allowed->def);
        if (!def.valid()) {
            commandFailed(id, "no Things def '" + allowed->def + "'");
        } else if (!zones_->setAllowed(allowed->zone, def, allowed->allowed)) {
            commandFailed(id, "no such zone");
        }
    } else if (const auto* haul = std::get_if<OrderHaulCommand>(&command)) {
        if (!jobs_->orderHaul(haul->pawn, haul->thing, error)) {
            commandFailed(id, error);
        } else {
            fighters_->beginJob(haul->pawn);  // drafted, or called up by the alarm: the job goes first
        }
    } else if (const auto* control = std::get_if<ControlPawnCommand>(&command)) {
        entt::registry& reg = things_->registry();
        if (control->pawn != kNoEntity) {
            if (!things_->spawned(control->pawn) || !reg.all_of<Colonist, Worker, Mover>(control->pawn)) {
                commandFailed(id, "that isn't a colonist on the map");
                return;
            }
            if (health_->incapacitated(control->pawn)) {
                commandFailed(id, "that colonist is downed or dead");
                return;
            }
        }
        // Whoever was controlled before is let go where it stands, and its job system takes over.
        const std::vector<Entity> before(reg.view<PlayerControl>().begin(), reg.view<PlayerControl>().end());
        for (const Entity old : before) {
            reg.remove<PlayerControl>(old);
            // Hands-on work ends and what it carries is put down where it stands (U10).
            jobs_->interrupt(old, "let go by the player");
            jobs_->putDown(old);
        }
        if (control->pawn != kNoEntity) {
            // Its job ends (what it carries is put down) and the job system leaves it alone.
            jobs_->interrupt(control->pawn, "taken over by the player");
            Mover& mover = reg.get<Mover>(control->pawn);
            mover.path.clear();
            mover.next = 0;
            mover.vx = 0.0f;
            mover.vy = 0.0f;
            mover.gaveUp = false;
            reg.emplace<PlayerControl>(control->pawn);
        }
    } else if (const auto* hands = std::get_if<HandsOnCommand>(&command)) {
        entt::registry& reg = things_->registry();
        if (!things_->exists(hands->pawn) || !reg.all_of<PlayerControl, Worker, Position>(hands->pawn)) {
            commandFailed(id, "that pawn isn't under direct control");
        } else if (health_->incapacitated(hands->pawn)) {
            commandFailed(id, "that colonist is downed or dead");
        } else if (hands->mode == HandsOnMode::Stop) {
            jobs_->handsOnStop(hands->pawn);
        } else if (hands->mode == HandsOnMode::PutDown) {
            if (!jobs_->handsOnPutDown(hands->pawn, hands->cell, error)) {
                commandFailed(id, error);
            }
        } else if (!jobs_->handsOn(hands->pawn, hands->thing, hands->cell, error)) {
            commandFailed(id, error);
        }
    } else if (const auto* flick = std::get_if<FlickCommand>(&command)) {
        if (!power_->flick(flick->thing, flick->on, error)) {
            commandFailed(id, error);
        }
    } else if (const auto* circuit = std::get_if<ShortCircuitCommand>(&command)) {
        double released = 0.0;
        if (!power_->shortCircuit(circuit->thing, released, error)) {
            commandFailed(id, error);
        } else if (power_->info(things_->registry().get<Thing>(circuit->thing).def).transmitter) {
            // The conduit or switch burns out.
            combat_->dropGear(circuit->thing);
            explosives_->dropBelt(circuit->thing);
            jobs_->forget(circuit->thing);
            fighters_->forget(circuit->thing);
            things_->destroy(circuit->thing);
        }
    } else if (const auto* createArea = std::get_if<CreateAreaCommand>(&command)) {
        areas_->create(createArea->name);
    } else if (const auto* paintArea = std::get_if<PaintAreaCommand>(&command)) {
        if (areas_->find(paintArea->area) == nullptr) {
            commandFailed(id, "no such area");
        } else if (areas_->paint(paintArea->area, paintArea->rect, paintArea->add) == 0) {
            commandFailed(id, paintArea->add ? "those cells are in the area already" : "none of those cells are in the area");
        }
    } else if (const auto* deleteArea = std::get_if<DeleteAreaCommand>(&command)) {
        if (!areas_->remove(deleteArea->area)) {
            commandFailed(id, "no such area");
        } else {
            departments_->areaRemoved(deleteArea->area);
        }
    } else if (const auto* assignArea = std::get_if<AssignAreaCommand>(&command)) {
        if (!things_->exists(assignArea->pawn)) {
            commandFailed(id, "no such pawn");
        } else if (!areas_->assign(assignArea->pawn, assignArea->area, error)) {
            commandFailed(id, error);
        } else {
            departments_->noteOwn(assignArea->pawn, kOwnArea);
        }
    } else if (const auto* contract = std::get_if<ContractDiseaseCommand>(&command)) {
        const DefId disease = health_->diseaseId(contract->disease);
        if (!things_->exists(contract->pawn) || !health_->tracks(contract->pawn)) {
            commandFailed(id, "that thing has no body to fall ill");
        } else if (!disease.valid()) {
            commandFailed(id, "there is no disease '" + contract->disease + "'");
        } else if (!health_->contract(contract->pawn, disease, contract->severity, contract->part)) {
            commandFailed(id, "that pawn can't catch " + contract->disease + " now");
        }
    } else if (const auto* medical = std::get_if<SetMedicalCareCommand>(&command)) {
        MedicalCare care = MedicalCare::Best;
        if (!things_->exists(medical->pawn) || !health_->tracks(medical->pawn)) {
            commandFailed(id, "that thing has no body to care for");
        } else if (!medicalCareFromName(medical->care, care)) {
            commandFailed(id, "no medical care '" + medical->care + "' (NoCare, NoMedicine, Herbal, Normal or Best)");
        } else {
            things_->registry().emplace_or_replace<MedicalSettings>(medical->pawn, MedicalSettings{care});
        }
    } else if (const auto* prisonerMode = std::get_if<SetPrisonerModeCommand>(&command)) {
        PrisonerMode mode = PrisonerMode::NoInteraction;
        std::string why;
        if (prisoners_->isSlave(prisonerMode->pawn)) {
            // A slave: Emancipate or Release (docs/design/prisoners.md, Slaves).
            if (!prisoners_->slaveOrder(prisonerMode->pawn, prisonerMode->mode, why)) {
                commandFailed(id, why);
            }
        } else if (!prisonerModeFromName(prisonerMode->mode, mode)) {
            commandFailed(id, "no prisoner mode '" + prisonerMode->mode +
                                  "' (NoInteraction, ReduceResistance, AttemptRecruit, Release, Execute, Enslave or ReduceWill)");
        } else if (!prisoners_->setMode(prisonerMode->pawn, mode, why)) {
            commandFailed(id, why);
        }
    } else if (const auto* visitCommand = std::get_if<StartVisitCommand>(&command)) {
        VisitKind kind = VisitKind::Visitors;
        std::string why;
        uint32_t visitId = 0;
        if (!visitKindFromName(visitCommand->kind, kind)) {
            commandFailed(id, "no visit kind '" + visitCommand->kind + "' (Visitors, Caravan or Orbital)");
        } else if (!trade_->startVisit(visitCommand->faction, kind, visitCommand->traderKind, visitCommand->edge, visitId, why)) {
            commandFailed(id, why);
        }
    } else if (const auto* tradeCommand = std::get_if<TradeCommand>(&command)) {
        std::string why;
        Sim* there = tradeCommand->map < 0 ? this : otherMap(tradeCommand->map);
        if (there == nullptr) {
            commandFailed(id, "no caravan has been to that tile");
        } else if (!there->trade_->trade(tradeCommand->visit, tradeCommand->negotiator, tradeCommand->buy, tradeCommand->sell, why)) {
            commandFailed(id, why);
        }
    } else if (const auto* person = std::get_if<TradePersonCommand>(&command)) {
        std::string why;
        Sim* there = person->map < 0 ? this : otherMap(person->map);
        if (there == nullptr) {
            commandFailed(id, "no caravan has been to that tile");
        } else if (!there->trade_->tradePerson(person->visit, person->negotiator, person->pawn, person->buy, why)) {
            commandFailed(id, why);
        }
    } else if (const auto* giftCommand = std::get_if<GiftCommand>(&command)) {
        std::string why;
        Sim* there = giftCommand->map < 0 ? this : otherMap(giftCommand->map);
        if (there == nullptr) {
            commandFailed(id, "no caravan has been to that tile");
        } else if (!there->trade_->gift(giftCommand->visit, giftCommand->items, why)) {
            commandFailed(id, why);
        }
    } else if (const auto* goodwillCommand = std::get_if<AdjustGoodwillCommand>(&command)) {
        std::string why;
        if (!trade_->adjustGoodwill(goodwillCommand->faction, goodwillCommand->delta, why, "dev tool")) {
            commandFailed(id, why);
        }
    } else if (const auto* prisonBed = std::get_if<SetPrisonBedCommand>(&command)) {
        std::string why;
        if (!prisoners_->setPrisonBed(prisonBed->bed, prisonBed->on, why)) {
            commandFailed(id, why);
        }
    } else if (const auto* arrest = std::get_if<ArrestCommand>(&command)) {
        std::string why;
        if (!prisoners_->setArrest(arrest->pawn, arrest->on, why)) {
            commandFailed(id, why);
        }
    } else if (const auto* throwCommand = std::get_if<ThrowCommand>(&command)) {
        DefId item;
        if (!throwCommand->item.empty()) {
            item = defs_->idOf("Things", throwCommand->item);
            if (!item.valid()) {
                commandFailed(id, "there is no such grenade");
                return;
            }
        }
        if (!explosives_->throwAt(throwCommand->pawn, item, throwCommand->target, throwCommand->x, throwCommand->y,
                                  throwCommand->player, &error)) {
            commandFailed(id, error);
        }
    } else if (const auto* explode = std::get_if<ExplodeCommand>(&command)) {
        const DefId type = defs_->idOf("DamageTypes", explode->damageType);
        const CellPos at{static_cast<int>(std::floor(explode->x)), static_cast<int>(std::floor(explode->y)), 0};
        const DefId shell = explode->projectile.empty() ? DefId{} : defs_->idOf("Projectiles", explode->projectile);
        if (!type.valid()) {
            commandFailed(id, "there is no such damage type");
        } else if (!explode->projectile.empty() && !shell.valid()) {
            commandFailed(id, "there is no such projectile");
        } else if (!map_.inBounds(at) || !(explode->radius > 0.0f) || !(explode->damage > 0.0f || (shell.valid() && explode->damage == 0.0f))) {
            commandFailed(id, "that is not a blast on the map");
        } else {
            Explosion blast;
            blast.x = explode->x;
            blast.y = explode->y;
            blast.z = map_.heightAt(explode->x, explode->y) + 0.04f;
            blast.radius = explode->radius;
            blast.damage = explode->damage;
            blast.damageType = type;
            blast.penetration = explode->penetration;
            blast.sourceDef = shell;
            blast.seed = splitMix64(settings_.seed ^ static_cast<uint64_t>(time_.seconds) ^ (id << 20));
            combat_->explode(blast);
        }
    } else if (const auto* setResearch = std::get_if<SetResearchCommand>(&command)) {
        if (!research_->setCurrent(setResearch->project, error)) {
            commandFailed(id, error);
        }
    } else if (const auto* unlockResearch = std::get_if<UnlockResearchCommand>(&command)) {
        const bool wasDone = research_->isDone(unlockResearch->project);
        if (!research_->unlock(unlockResearch->project, error)) {
            commandFailed(id, error);
        } else if (!wasDone) {
            Event event;
            event.type = EventType::ResearchDone;
            event.def = defs_->idOf("Research", unlockResearch->project);
            event.message = unlockResearch->project;
            events_.push_back(std::move(event));
        }
    } else if (const auto* setWeather = std::get_if<SetWeatherCommand>(&command)) {
        if (!weather_->force(setWeather->weather, static_cast<double>(setWeather->hours))) {
            commandFailed(id, "there is no weather called " + setWeather->weather);
        }
    } else if (const auto* mark = std::get_if<MarkAnimalCommand>(&command)) {
        bool ok = false;
        if (mark->mark == "Tame") {
            ok = husbandry_->markTame(mark->animal, mark->on, error);
        } else if (mark->mark == "Slaughter") {
            ok = husbandry_->markSlaughter(mark->animal, mark->on, error);
        } else if (mark->mark == "Hunt") {
            ok = husbandry_->markHunt(mark->animal, mark->on, error);
        } else if (mark->mark == "Release") {
            ok = husbandry_->release(mark->animal, error);
        } else if (mark->mark == "Butcher") {
            ok = husbandry_->markButcher(mark->animal, mark->on, error);
        } else {
            error = "a mark is Tame, Slaughter, Hunt, Butcher or Release";
        }
        if (!ok) {
            commandFailed(id, error);
        }
    } else if (const auto* markArea = std::get_if<MarkAnimalsInAreaCommand>(&command)) {
        if (!husbandry_->markInArea(markArea->area, markArea->mark, markArea->on, error)) {
            commandFailed(id, error);
        }
    } else if (const auto* animalName = std::get_if<SetAnimalNameCommand>(&command)) {
        if (!husbandry_->setName(animalName->animal, animalName->name, error)) {
            commandFailed(id, error);
        }
    } else if (const auto* training = std::get_if<SetTrainingCommand>(&command)) {
        Trainable what = Trainable::Obedience;
        if (!trainableFromName(training->trainable, what)) {
            commandFailed(id, "a trick is Obedience, Release, Rescue or Haul");
        } else if (!husbandry_->setTraining(training->animal, what, training->wanted, error)) {
            commandFailed(id, error);
        }
    } else if (const auto* createAnimalZone = std::get_if<CreateAnimalZoneCommand>(&command)) {
        if (husbandry_->createZone(createAnimalZone->area) == kNoAnimalZone) {
            commandFailed(id, "no free walkable ground in that area for an animal zone");
        }
    } else if (const auto* removeAnimalZone = std::get_if<RemoveAnimalZoneCellsCommand>(&command)) {
        if (husbandry_->removeZoneCells(removeAnimalZone->area) == 0) {
            commandFailed(id, "no animal zone there");
        }
    } else if (const auto* assignAnimalZone = std::get_if<AssignAnimalZoneCommand>(&command)) {
        if (!husbandry_->assignZone(assignAnimalZone->animal, assignAnimalZone->zone, error)) {
            commandFailed(id, error);
        }
    } else if (const auto* setBreeding = std::get_if<SetBreedingCommand>(&command)) {
        const bool ok = setBreeding->animal != kNoEntity ? breeding_->setBreeding(setBreeding->animal, setBreeding->allow, error)
                                                         : husbandry_->setZoneBreeding(setBreeding->zone, setBreeding->allow, error);
        if (!ok) {
            commandFailed(id, error);
        }
    } else if (const auto* createGrowing = std::get_if<CreateGrowingZoneCommand>(&command)) {
        const DefId crop = defs_->idOf("Things", createGrowing->crop);
        if (crop.valid() && !research_->unlocked(defs_->get(crop), error)) {
            commandFailed(id, error);
        } else if (farming_->createZone(createGrowing->area, crop, error) == kNoGrowingZone) {
            commandFailed(id, error);
        }
    } else if (const auto* removeGrowing = std::get_if<RemoveGrowingZoneCellsCommand>(&command)) {
        if (farming_->removeCells(removeGrowing->area) == 0) {
            commandFailed(id, "no growing zone there");
        }
    } else if (const auto* setGrowingCrop = std::get_if<SetGrowingZoneCropCommand>(&command)) {
        const DefId crop = defs_->idOf("Things", setGrowingCrop->crop);
        if (crop.valid() && !research_->unlocked(defs_->get(crop), error)) {
            commandFailed(id, error);
        } else if (!farming_->setCrop(setGrowingCrop->zone, crop, error)) {
            commandFailed(id, error);
        }
    } else if (const auto* setNarrator = std::get_if<SetNarratorCommand>(&command)) {
        if (!narrator_->setNarrator(setNarrator->narrator, setNarrator->difficulty, error)) {
            commandFailed(id, error);
        }
    } else if (const auto* fireIncident = std::get_if<FireIncidentCommand>(&command)) {
        if (!narrator_->fire(fireIncident->incident, fireIncident->points, error)) {
            commandFailed(id, error);
        }
    } else if (const auto* spendTalent = std::get_if<SpendTalentPointCommand>(&command)) {
        if (!talents_->spend(spendTalent->pawn, spendTalent->talent, error)) {
            commandFailed(id, error);
        }
    } else if (const auto* ignite = std::get_if<IgniteCommand>(&command)) {
        if (ignite->pawn != kNoEntity) {
            if (!fire_->setPawnAlight(ignite->pawn, time_.steps, ignite->force)) {
                commandFailed(id, "that pawn can't catch fire");
            }
        } else if (!fire_->ignite(ignite->cell, ignite->size, ignite->force)) {
            commandFailed(id, "nothing there can burn");
        }
    } else if (const auto* home = std::get_if<SetHomeAreaCommand>(&command)) {
        if (fire_->setHome(home->area, home->add) == 0) {
            commandFailed(id, "the home area is already so there");
        }

    } else if (const auto* gun = std::get_if<ArtilleryCommand>(&command)) {
        bool ok = false;
        if (gun->action == "Man") {
            // A drafted colonist, or one the alarm called up, is let go first: the job system walks it to the gun.
            if (const Fighter* f = things_->registry().valid(gun->pawn) ? things_->registry().try_get<Fighter>(gun->pawn) : nullptr;
                f != nullptr && fighters_->factionOf(gun->pawn) == kPlayerFaction && !things_->registry().all_of<PlayerControl>(gun->pawn)) {
                if (f->drafted) {
                    std::string ignored;
                    fighters_->draft(gun->pawn, false, ignored);
                } else if (f->defending) {
                    fighters_->standDown(gun->pawn);
                }
            }
            ok = artillery_->man(gun->building, gun->pawn, error);
        } else if (gun->action == "StopManning") {
            ok = artillery_->stopManning(gun->building, error);
        } else if (gun->action == "Aim") {
            ok = artillery_->aim(gun->building, gun->target, gun->x, gun->y, error);
        } else if (gun->action == "ClearAim") {
            ok = artillery_->clearAim(gun->building, error);
        } else if (gun->action == "HoldFire" || gun->action == "FireAtWill") {
            ok = artillery_->setHoldFire(gun->building, gun->action == "HoldFire", error);
        } else {
            error = "no artillery action '" + gun->action + "' (Man, StopManning, Aim, ClearAim, HoldFire or FireAtWill)";
        }
        if (!ok) {
            commandFailed(id, error);
        }
    } else if (const auto* rearm = std::get_if<RearmTrapCommand>(&command)) {
        if (!defense_->rearm(rearm->trap, &error)) {
            commandFailed(id, error);
        }
    } else if (const auto* carry = std::get_if<CarryWeaponCommand>(&command)) {
        if (!combat_->carryWeapon(carry->pawn, carry->item, &error)) {
            commandFailed(id, error);
        }
    } else if (const auto* switchWeapon = std::get_if<SwitchWeaponCommand>(&command)) {
        if (!combat_->switchWeapon(switchWeapon->pawn, switchWeapon->slot, &error)) {
            commandFailed(id, error);
        }
    } else if (const auto* attune = std::get_if<AttuneCommand>(&command)) {
        if (!resonance_->attune(attune->pawn, attune->level, error)) {
            commandFailed(id, error);
        }
    } else if (const auto* learnPower = std::get_if<LearnPowerCommand>(&command)) {
        if (!resonance_->learn(learnPower->pawn, defs_->idOf("Powers", learnPower->power), error)) {
            commandFailed(id, error);
        }
    } else if (const auto* castPower = std::get_if<CastPowerCommand>(&command)) {
        if (!resonance_->cast(castPower->pawn, defs_->idOf("Powers", castPower->power), castPower->target, castPower->cell,
                              castPower->player, error)) {
            commandFailed(id, error);
        }
    } else if (const auto* talentMove = std::get_if<UseTalentMoveCommand>(&command)) {
        if (!talents_->useMove(talentMove->pawn, talentMove->talent, events_, error)) {
            commandFailed(id, error);
        }
    } else if (const auto* talentXp = std::get_if<AddTalentXpCommand>(&command)) {
        if (!talents_->addXp(talentXp->pawn, talentXp->amount, events_, error)) {
            commandFailed(id, error);
        }
    } else if (const auto* lineage = std::get_if<SetLineageCommand>(&command)) {
        PawnLooks* looks = things_->exists(lineage->pawn) ? things_->registry().try_get<PawnLooks>(lineage->pawn) : nullptr;
        if (looks == nullptr) {
            commandFailed(id, "that thing has no looks to change");
        } else if (!setLineage(*defs_, lineage->lineage, *looks, error)) {
            commandFailed(id, error);
        } else {
            setSometimesGene(lineage->pawn, !lineageSometimesGene(*defs_, looks->lineage, splitMix64(settings_.seed ^ static_cast<uint64_t>(entt::to_integral(lineage->pawn)))).empty());
            giveGenes(lineage->pawn);
        }
    } else if (const auto* moveAsked = std::get_if<DirectMoveCommand>(&command)) {
        DirectMoveCommand moveHere = *moveAsked;
        const DirectMoveCommand* move = &moveHere;
        if (std::isfinite(moveHere.x) && std::isfinite(moveHere.y) && things_->exists(moveHere.pawn)) {
            portals_->follow(moveHere.pawn, moveHere.x, moveHere.y);  // sent before they had seen themselves go through a dimensional door
        }
        entt::registry& reg = things_->registry();
        if (!std::isfinite(move->x) || !std::isfinite(move->y)) {
            commandFailed(id, "that position isn't a number");
        } else if (!things_->exists(move->pawn) || !reg.all_of<PlayerControl, Position, Mover>(move->pawn)) {
            commandFailed(id, "that pawn isn't under direct control");
        } else if (health_->incapacitated(move->pawn)) {
            commandFailed(id, "that colonist is downed or dead");
        } else if (reg.all_of<Gliding>(move->pawn)) {
            // Under a glider: GliderCommand steers it; the same, no failure.
        } else if (reg.all_of<Levitating>(move->pawn)) {
            // Held up by a spell: AbilityAction::Fly steers it; the same, no failure.
        } else if (martial_->carries(move->pawn)) {
            // Dashing, leaping, striking all round: the move carries them; the same, no failure. A flurry lets the feet add to it.
            martial_->walk(move->pawn, move->x - reg.get<Position>(move->pawn).x, move->y - reg.get<Position>(move->pawn).y);
        } else if (combat_->rollLocked(move->pawn) || reg.any_of<Stunned, Casting>(move->pawn) ||
                   (combat_->motion().holdsBody(move->pawn) &&
                    !melee_->freeFeetToWalk(move->pawn, std::hypot(move->x - reg.get<Position>(move->pawn).x,
                                                                   move->y - reg.get<Position>(move->pawn).y)))) {
            // Rolling (P2), stunned, winding up a power (X2) or carried by a clip (a stagger): the player's position is
            // ignored, without a failure because Unreal sends one every step. The player's own swings leave the feet
            // free (BodyMotion::freeFeet): walking goes on while the arms swing. Through its weapon attacks it walks as
            // far as "Move while attacking" lets it (MeleeSystem::swingWalk, sneed 2026-12-27).
            if (!combat_->rollLocked(move->pawn) && !reg.any_of<Stunned, Casting>(move->pawn)) {
                const Position& from = reg.get<Position>(move->pawn);
                float walkX = move->x - from.x;
                float walkY = move->y - from.y;
                if (const float far = std::hypot(walkX, walkY); far > kDirectMaxStep) {
                    walkX *= kDirectMaxStep / far;
                    walkY *= kDirectMaxStep / far;
                }
                melee_->swingWalk(move->pawn, walkX, walkY);
            }
        } else if (melee_->finisherOf(move->pawn) != nullptr) {
            // Through a finisher (sneed 2026-11-20) the body stays at its place beside the body on the ground; no failure.
        } else if (pawnCarrier_->busy(move->pawn)) {
            // Lifting a body onto the back or setting it down (pawn-carry.md): standing still; no failure.
        } else if (jobs_->sleepingByHand(move->pawn)) {
            // Asleep (SleepCommand): lying still until morning or SleepCommand{wake}; the same, no failure.
        } else if (reg.get<Mover>(move->pawn).climbing(reg.get<Position>(move->pawn).level) && !map_.mouthCell(cellOf(reg.get<Position>(move->pawn)))) {
            // Climbing (U17): the movement system takes it up or down; the same, no failure.
        } else if (parkour_->busy(move->pawn)) {
            // Vaulting, climbing, falling or landing (parkour.md): the move carries the body; the same, no failure. Hanging
            // from an edge, the player's move shimmies along it, pulls up, climbs down or lets go.
            const Position& hangPos = reg.get<Position>(move->pawn);
            const float hx = move->x - hangPos.x;
            const float hy = move->y - hangPos.y;
            const float hl = std::sqrt(hx * hx + hy * hy);
            const float hk = hl > kDirectMaxStep ? kDirectMaxStep / hl : 1.0f;
            parkour_->hangMove(move->pawn, hx * hk, hy * hk);
        } else {
            Position& pos = reg.get<Position>(move->pawn);
            Mover& mover = reg.get<Mover>(move->pawn);
            float dx = move->x - pos.x;
            float dy = move->y - pos.y;
            const float length = std::sqrt(dx * dx + dy * dy);
            if (length > kDirectMaxStep) {
                dx *= kDirectMaxStep / length;
                dy *= kDirectMaxStep / length;
            }
            // In cover (take-cover.md): the move slides along it, or (held away long enough) breaks it.
            if (coverTaker_->move(move->pawn, dx, dy)) {
                return;
            }
            melee_->orbitMove(move->pawn, dx, dy);  // locked on with melee: sideways walks round the target (lock-on.md)
            // A swing that leaves the feet free but is drawn on the whole body (a moveset that stays put) goes to the upper
            // body as soon as the player walks under it.
            if (dx * dx + dy * dy > 0.005f * 0.005f) {
                combat_->motion().walkUnder(move->pawn);
            }
            // Tree trunks are solid (sneed 2026-11-20, docs/design/structure-damage.md): the part of the move into a trunk
            // is taken off, so the body slides round it instead of through.
            if (pos.level == 0) {
                const int tcx = static_cast<int>(std::floor(pos.x));
                const int tcy = static_cast<int>(std::floor(pos.y));
                for (int ty = tcy - 1; ty <= tcy + 1; ++ty) {
                    for (int tx = tcx - 1; tx <= tcx + 1; ++tx) {
                        const CellPos tc{tx, ty, 0};
                        float sx = 0.0f;
                        float sy = 0.0f;
                        float radius = 0.0f;
                        float height = 0.0f;
                        if (!map_.inBounds(tc) || !plants_->trunkOf(tc, sx, sy, radius, height)) {
                            continue;
                        }
                        const float reach = radius + kPawnRadius;
                        const float nx = pos.x + dx - sx;
                        const float ny = pos.y + dy - sy;
                        const float d2 = nx * nx + ny * ny;
                        if (d2 >= reach * reach || d2 < 1.0e-8f) {
                            continue;
                        }
                        const float d = std::sqrt(d2);
                        const float ox = pos.x - sx;
                        const float oy = pos.y - sy;
                        if (ox * ox + oy * oy < d2) {
                            continue;  // already in and walking out (a tree grew round it): let it go
                        }
                        // Onto the trunk's edge: keep the sideways part of the move, drop the part going in.
                        dx = sx + nx / d * reach - pos.x;
                        dy = sy + ny / d * reach - pos.y;
                    }
                }
            }
            // On a top, off an edge or onto a top: parkour moves it (parkour.md).
            const bool lugging = pawnCarrier_->carrying(move->pawn) != kNoEntity;  // no parkour with a body on the back
            if (!lugging && parkour_->directMove(move->pawn, dx, dy)) {
                return;
            }
            // Running into a free-standing thing (solids.md "Knocked over"): a hard enough run tips it over, the way it was hit.
            if ((dx != 0.0f || dy != 0.0f) && map_.solids().any(pos.level)) {
                const Entity struck = map_.solids().firstHitFrom(pos.x, pos.y, pos.x + dx, pos.y + dy, kPawnRadius * kSolidBodyShare, pos.level);
                const float speed = std::sqrt(dx * dx + dy * dy) * static_cast<float>(kStepsPerRealSecondAt1x);
                if (struck != kNoEntity && !things_->stopped() && speed >= static_cast<float>(topple_->numbers().minBumpSpeed)) {
                    topple_->bump(struck, dx, dy, bodyMassKg(defs_->get(reg.get<Thing>(move->pawn).def)), speed, time_.steps);
                }
            }
            // The whole move, or sliding along one axis (a wall), or staying where it is.
            const float tries[3][2] = {{dx, dy}, {dx, 0.0f}, {0.0f, dy}};
            float moveX = 0.0f;
            float moveY = 0.0f;
            for (const auto& t : tries) {
                // The player's body may swim out into deep water (docs/design/water.md).
                // Other standing bodies stop it too (sneed 2026-11-18): it slides round them, never through.
                // Furniture and other solid things too (solids.md): their real shape, not their cells.
                if ((t[0] != 0.0f || t[1] != 0.0f) && swimmerFitsAt(map_, pos.x + t[0], pos.y + t[1], kPawnRadius, pos.level) &&
                    solidsClearFrom(map_, pos.x, pos.y, pos.x + t[0], pos.y + t[1], kPawnRadius, pos.level) &&
                    combat_->motion().bodiesClear(move->pawn, pos.x, pos.y, pos.x + t[0], pos.y + t[1], pos.level)) {
                    moveX = t[0];
                    moveY = t[1];
                    break;
                }
            }
            pos.x += moveX;
            pos.y += moveY;
            pos.level = map_.levelStanding(pos.x, pos.y, pos.level);
            mover.vx = moveX;
            mover.vy = moveY;
            // Pushed into a face or a low block: a climb, a mantle or a vault (parkour.md).
            if (!lugging) {
                parkour_->pushed(move->pawn, dx, dy, moveX, moveY);
            }
        }
    } else if (const auto* jump = std::get_if<JumpCommand>(&command)) {
        if (!things_->exists(jump->pawn) || !things_->registry().all_of<PlayerControl>(jump->pawn)) {
            commandFailed(id, "that pawn isn't under direct control");
        } else if (const double high = talents_->statFactor(jump->pawn, "jumpHeight"); jump->charge > 0.0f && high > 1.0 && !parkour_->canLateJump(jump->pawn)) {
            const PawnGenes* jumpGenes = genesOf(jump->pawn);
            const float height = parkour_->rules().jumpHeightM * (jumpGenes != nullptr ? jumpGenes->effects.jumpHeight : 1.0f) *
                                 (1.0f + static_cast<float>(high - 1.0) * std::clamp(jump->charge, 0.0f, 1.0f));
            if (!parkour_->leap(jump->pawn, height, jump->dx, jump->dy, jump->speed, time_.steps, error)) {
                commandFailed(id, error);
            } else {
                coverTaker_->leave(jump->pawn);
            }
        } else if (const PawnGenes* hopGenes = genesOf(jump->pawn);
                   !parkour_->jump(jump->pawn, error, parkour_->rules().jumpHeightM * (hopGenes != nullptr ? hopGenes->effects.jumpHeight : 1.0f))) {
            commandFailed(id, error);
        } else {
            coverTaker_->leave(jump->pawn);
        }
    } else if (const auto* busyClimb = std::get_if<ClimbCommand>(&command); busyClimb != nullptr && parkour_->busy(busyClimb->pawn)) {
        commandFailed(id, "that colonist is climbing already");
    } else if (const auto* climb = std::get_if<ClimbCommand>(&command)) {
        if (!startClimb(climb->pawn, climb->dx, climb->dy, error)) {
            commandFailed(id, error);
        }
    } else if (const auto* busyRoll = std::get_if<DodgeRollCommand>(&command); busyRoll != nullptr && parkour_->busy(busyRoll->pawn)) {
        commandFailed(id, "that pawn is climbing");
    } else if (const auto* roll = std::get_if<DodgeRollCommand>(&command)) {
        const entt::registry& reg = things_->registry();
        if (things_->exists(roll->pawn) && reg.all_of<Mover, Position>(roll->pawn) &&
            reg.get<Mover>(roll->pawn).climbing(reg.get<Position>(roll->pawn).level)) {
            commandFailed(id, "that pawn is climbing");
        } else if (things_->exists(roll->pawn) && reg.all_of<Levitating>(roll->pawn)) {
            commandFailed(id, "can't roll in the air");
        } else if (pawnSwimming(roll->pawn)) {
            commandFailed(id, "can't roll while swimming");
        } else {
            // A roll breaks cover (sneed).
            const bool wasInCover = coverTaker_->inCover(roll->pawn);
            InCover kept{};
            if (wasInCover) {
                kept = things_->registry().get<InCover>(roll->pawn);
                coverTaker_->leave(roll->pawn);
            }
            const bool rolls = combat_->dodgeRoll(roll->pawn, roll->dx, roll->dy, &error);
            if (rolls) {
                martial_->leave(roll->pawn);  // a flurry or a guard is broken off for it
            }
            if (!rolls) {
                commandFailed(id, error);
                if (wasInCover) {
                    things_->registry().emplace_or_replace<InCover>(roll->pawn, kept);  // it didn't roll: still in cover
                }
            }
        }
    }
    // A command is one kind only, so a second chain runs just the same (MSVC's limit on nested else-ifs again).
    if (const auto* schedule = std::get_if<SetScheduleCommand>(&command)) {
        if (!jobs_->setSchedule(schedule->pawn, schedule->hour, schedule->kind, error)) {
            commandFailed(id, error);
        } else {
            departments_->noteOwn(schedule->pawn, kOwnHours);
        }
    } else if (const auto* assign = std::get_if<AssignBedCommand>(&command)) {
        if (!jobs_->assignBed(assign->bed, assign->pawn, error)) {
            commandFailed(id, error);
        }
    } else if (const auto* place = std::get_if<PlaceBlueprintCommand>(&command)) {
        const DefId def = defs_->idOf("Things", place->def);
        const DefId stuff = place->stuff.empty() ? DefId{} : defs_->idOf("Things", place->stuff);
        const DefId floor = def.valid() ? DefId{} : defs_->idOf("Terrain", place->def);
        if (floor.valid() && floors_->isFloorDef(floor)) {
            // A floor (docs/design/construction.md "Floors"): a plan colonists lay, one cell.
            if (!place->stuff.empty() && !stuff.valid()) {
                commandFailed(id, "no Things def '" + place->stuff + "'");
            } else if (!research_->unlocked(defs_->get(floor), error)) {
                commandFailed(id, error);
            } else if (const Entity plan = construction_->placeFloorPlan(floor, stuff, place->cell, error); plan == kNoEntity) {
                commandFailed(id, error);
            } else if (construction_->waitingForFloorRemoval(plan)) {
                // Another floor (or the same in another material) is laid there: a builder takes it up first, then lays
                // the new one (sneed 2026-12-07).
                designations_->set(place->cell, DesignationKind::RemoveFloor);
                Event changed;
                changed.type = EventType::DesignationsChanged;
                events_.push_back(std::move(changed));
            }
        } else if (const BuildTool tool = buildToolOf(*defs_, place->def); tool == BuildTool::AutoCeiling) {
            // The wall tool's "Add ceiling" tick (sneed 2026-12-10), sent after a wall drag with one of its cells.
            construction_->planCeilingsAround(place->cell, stuff);
        } else if (tool == BuildTool::RemoveCeiling) {
            // "Remove ceiling" (sneed 2026-12-10): a planned ceiling is cancelled at once, a built one marked for a builder.
            const Entity site = construction_->buildingSiteAt(place->cell);
            const bool planned = site != kNoEntity && construction_->isUpperFloor(things_->registry().get<Thing>(site).def);
            const std::string why = upperFloors_->whyNotMarkRemove(place->cell, planned);
            if (!why.empty()) {
                commandFailed(id, why);
            } else if (planned) {
                if (!construction_->cancel(site, error)) {
                    commandFailed(id, error);
                }
            } else {
                designations_->set(CellPos{place->cell.x, place->cell.y, 0}, DesignationKind::RemoveCeiling);
                Event changed;
                changed.type = EventType::DesignationsChanged;
                events_.push_back(std::move(changed));
            }
        } else if (tool == BuildTool::StringWire) {
            commandFailed(id, "a wire needs two ends");  // WireCommand
        } else if (tool != BuildTool::None) {
            // A build-menu tool (docs/design/windows.md): marks the cell for a builder instead of planning a building.
            const std::string why = tool == BuildTool::AddWindow ? windows_->whyNotMark(place->cell, *construction_) : windows_->whyNotRemove(place->cell);
            if (!why.empty()) {
                commandFailed(id, why);
            } else {
                designations_->set(place->cell, tool == BuildTool::AddWindow ? DesignationKind::AddWindow : DesignationKind::RemoveWindow);
                Event changed;
                changed.type = EventType::DesignationsChanged;
                events_.push_back(std::move(changed));
            }
        } else if (!def.valid()) {
            commandFailed(id, "no Things def '" + place->def + "'");
        } else if (!place->stuff.empty() && !stuff.valid()) {
            commandFailed(id, "no Things def '" + place->stuff + "'");
        } else if (!research_->unlocked(defs_->get(def), error)) {
            commandFailed(id, error);
        } else if (construction_->placeBlueprint(def, stuff, place->cell, place->rot, error) == kNoEntity && !error.empty()) {
            commandFailed(id, error);  // (no plan and no error: it waits for a ceiling that is still to be built)
        }
    } else if (const auto* cancel = std::get_if<CancelBuildCommand>(&command)) {
        if (!construction_->cancel(cancel->thing, error)) {
            commandFailed(id, error);
        }
    } else if (const auto* deconstruct = std::get_if<DeconstructCommand>(&command)) {
        if (!construction_->markDeconstruct(deconstruct->thing, error)) {
            commandFailed(id, error);
        }
    } else if (const auto* equip = std::get_if<EquipCommand>(&command)) {
        // Grenades go on the belt, a crate of shells or rockets fills the launcher it fits (docs/design/launcher-ammo.md).
        const bool ammo = things_->registry().valid(equip->item) && things_->registry().all_of<Thing>(equip->item) &&
                          isAmmo(things_->registry().get<Thing>(equip->item).def);
        // The order beats a colonist only walking over to pick the thing up for itself (a loose gun, clothes): that
        // colonist's job ends and it thinks again. Any other job using the thing still refuses the order.
        if (const Entity other = jobs_->reservedBy(JobTarget{equip->item, CellPos{}});
            other != kNoEntity && things_->registry().all_of<Worker>(other)) {
            const JobType type = things_->registry().get<Worker>(other).job.type;
            if (type == JobType::EquipWeapon || type == JobType::WearApparel) {
                jobs_->interrupt(other, "the player took that");
            }
        }
        if (simJobUses(*jobs_, things_->registry(), equip->item)) {
            commandFailed(id, "a job is using that thing");
        } else if (!ammo && equip->dualWield && combat_->equipOffhand(equip->pawn, equip->item, error)) {
            // into the off hand: dual wielding
        } else if (ammo ? !takeAmmo(equip->pawn, equip->item, error)
                        : !combat_->equip(equip->pawn, equip->item, &error)) {
            commandFailed(id, error);
        }
    } else if (const auto* shoot = std::get_if<ShootCommand>(&command)) {
        if (explosives_->throwing(shoot->pawn)) {
            commandFailed(id, "that pawn is throwing");
        } else if (pawnSwimming(shoot->pawn)) {
            commandFailed(id, "can't shoot while swimming");
        } else if (const DrawnAim drawn{shoot->aimPawn, shoot->aimPart, shoot->aimDx, shoot->aimDy, shoot->aimUp};
                   !combat_->shoot(shoot->pawn, shoot->target, shoot->x, shoot->y, shoot->z, shoot->player, &error,
                                   shoot->aimPawn != kNoEntity ? &drawn : nullptr)) {
            commandFailed(id, error);
        } else if (shoot->player && shoot->charge > 0.0f) {
            // A charged gun's held trigger (the charge lance): its next shot hits harder.
            entt::registry& reg = things_->registry();
            const Gear* gear = reg.try_get<Gear>(shoot->pawn);
            if (Shooter* s = reg.try_get<Shooter>(shoot->pawn); s != nullptr && gear != nullptr && gear->weapon != kNoEntity) {
                const DefId held = reg.get<Thing>(gear->weapon).def;
                s->chargeFactor = combat_->chargeFactorFor(held, shoot->charge);
                // A bow: the draw's power sets the arrow's speed and (its square, the energy) its damage (bows.md).
                const float power = combat_->drawPowerFor(shoot->pawn, held, shoot->charge);
                s->chargeFactor *= power * power;
                s->speedFactor = combat_->drawSpeedFor(held, power);
            }
        }
    } else if (const auto* stance = std::get_if<SetStanceCommand>(&command)) {
        if (static_cast<int>(stance->stance) > static_cast<int>(Stance::Prone) ||
            !combat_->setStance(stance->pawn, stance->stance)) {
            commandFailed(id, "that is not a pawn");
        }
    } else if (const auto* designate = std::get_if<DesignateCommand>(&command)) {
        const DesignationKind kind = designate->kind;
        const CellRect& area = designate->area;
        int marked = 0;
        if (kind == DesignationKind::None) {
            commandFailed(id, "Designate needs Mine, CutPlant, HarvestPlant, RemoveFloor, AddWindow or RemoveWindow (CancelDesignations takes marks off)");
            return;
        }
        for (int y = std::max(0, area.minY); y < std::min(map_.height(), area.minY + area.sizeY); ++y) {
            for (int x = std::max(0, area.minX); x < std::min(map_.width(), area.minX + area.sizeX); ++x) {
                const CellPos c{x, y, area.level};
                if (!map_.inBounds(c)) {
                    continue;
                }
                bool suits = false;
                if (kind == DesignationKind::Mine) {
                    suits = mineables_->has(c);
                } else if (kind == DesignationKind::RemoveFloor) {
                    suits = floors_->at(c).valid();
                } else if (kind == DesignationKind::AddWindow) {
                    suits = windows_->whyNotAdd(c).empty();
                } else if (kind == DesignationKind::RemoveWindow) {
                    suits = windows_->whyNotRemove(c).empty();
                } else if (kind == DesignationKind::RemoveCeiling) {
                    suits = upperFloors_->ceilingToRemove(x, y) > 0;
                } else if (plants_->has(c)) {
                    const Def& plantDef = defs_->get(plants_->defAt(c));
                    suits = kind == DesignationKind::CutPlant ? (!designate->treesOnly || plantDef.flag("plant.isTree")) : plantDef.has("plant.harvestedThingDef");
                }
                if (suits) {
                    // A tree of a floating top is marked once, however many cells its foot covers.
                    const std::vector<CellPos> foot = kind == DesignationKind::CutPlant || kind == DesignationKind::HarvestPlant ? plants_->topTreeCells(c) : std::vector<CellPos>();
                    designations_->set(kind == DesignationKind::RemoveCeiling ? CellPos{x, y, 0} : (foot.empty() ? c : foot.front()), kind);
                    ++marked;
                }
            }
        }
        if (marked == 0) {
            commandFailed(id, kind == DesignationKind::Mine          ? "there is no rock to mine there"
                              : kind == DesignationKind::RemoveFloor ? "there is no floor to take up there"
                              : kind == DesignationKind::AddWindow   ? "there is no wall to put a window in there"
                              : kind == DesignationKind::RemoveWindow ? "there is no window there"
                              : kind == DesignationKind::RemoveCeiling ? "there is no ceiling to take up there"
                              : kind == DesignationKind::CutPlant    ? (designate->treesOnly ? "there is no tree to chop there" : "there is no plant to cut there")
                                                                     : "there is nothing to harvest there");
        } else {
            Event changed;
            changed.type = EventType::DesignationsChanged;
            events_.push_back(std::move(changed));
        }
    } else if (const auto* cancelMarks = std::get_if<CancelDesignationsCommand>(&command)) {
        std::vector<int> cells;
        for (const auto& [index, kind] : designations_->all()) {
            if ((cancelMarks->kind == DesignationKind::None || cancelMarks->kind == kind) && cancelMarks->area.contains(designations_->cellOf(index))) {
                cells.push_back(index);
            }
        }
        for (const int index : cells) {
            designations_->set(designations_->cellOf(index), DesignationKind::None);
            jobs_->cancelGatherAt(designations_->cellOf(index));
        }
        if (cells.empty()) {
            commandFailed(id, "there is nothing marked there");
        } else {
            Event changed;
            changed.type = EventType::DesignationsChanged;
            events_.push_back(std::move(changed));
        }
    } else if (const auto* draft = std::get_if<DraftCommand>(&command)) {
        if (!fighters_->draft(draft->pawn, draft->drafted, error)) {
            commandFailed(id, error);
        }
    } else if (const auto* moveOrder = std::get_if<MoveOrderCommand>(&command)) {
        squads_->release(moveOrder->pawn);  // ordered on its own: out of its squad
        const uint32_t helm = helmOf(moveOrder->pawn);
        if (helm != 0 ? !boats_->sailTo(helm, static_cast<float>(moveOrder->cell.x) + 0.5f, static_cast<float>(moveOrder->cell.y) + 0.5f, error)
                      : !fighters_->orderMove(moveOrder->pawn, moveOrder->cell, error)) {
            commandFailed(id, error);
        }
    } else if (const auto* attack = std::get_if<AttackOrderCommand>(&command)) {
        if (!fighters_->orderAttack(attack->pawn, attack->target, error)) {
            commandFailed(id, error);
        }
    } else if (const auto* faction = std::get_if<SetFactionCommand>(&command)) {
        if (!fighters_->setFaction(faction->pawn, faction->faction, error)) {
            commandFailed(id, error);
        }
    } else if (const auto* reload = std::get_if<ReloadCommand>(&command)) {
        if (!combat_->reload(reload->pawn, &error)) {
            commandFailed(id, error);
        }
    } else if (const auto* addBill = std::get_if<AddBillCommand>(&command)) {
        const Def* recipeDef = defs_->find("Recipes", addBill->recipe);
        if (recipeDef != nullptr && !research_->unlocked(*recipeDef, error)) {
            commandFailed(id, error);
        } else if (jobs_->bills().addBill(addBill->building, addBill->recipe, addBill->mode, addBill->count, error) == 0) {
            commandFailed(id, error);
        }
    } else if (const auto* removeBill = std::get_if<RemoveBillCommand>(&command)) {
        if (!jobs_->bills().removeBill(removeBill->building, removeBill->bill, error)) {
            commandFailed(id, error);
        }
    } else if (const auto* swimMelee = std::get_if<MeleeCommand>(&command); swimMelee != nullptr && pawnSwimming(swimMelee->pawn)) {
        commandFailed(id, "can't fight while swimming");
    } else if (const auto* busyMelee = std::get_if<MeleeCommand>(&command); busyMelee != nullptr && busyMelee->mode != MeleeMode::Release &&
                                                                         parkour_->busy(busyMelee->pawn)) {
        commandFailed(id, "can't fight while climbing or vaulting");
    } else if (const auto* melee = std::get_if<MeleeCommand>(&command)) {
        const bool player = things_->registry().valid(melee->pawn) && things_->registry().all_of<PlayerControl>(melee->pawn);
        // The player's swing with no target goes at its focus, or down at a body before it (docs/design/focus.md).
        // Where the player clicked (sneed 2026-12-27); locked on, the lock has the say.
        SoulsPress press;
        const float aimLen = std::hypot(melee->aimX, melee->aimY);
        if (player && std::isfinite(aimLen) && aimLen > 1e-4f && melee_->focusOf(melee->pawn) == kNoEntity) {
            press.aimX = melee->aimX / aimLen;
            press.aimY = melee->aimY / aimLen;
        }
        const Entity target = melee->target == kNoEntity && player ? melee_->playerTarget(melee->pawn, press.aimX, press.aimY) : melee->target;
        press.heavy = melee->heavy;
        press.running = melee->running;
        press.jumping = melee->jumping;
        press.hold = melee->hold;
        press.thrust = melee->thrust;
        const bool done = melee->mode == MeleeMode::Block     ? melee_->block(melee->pawn, &error)
                          : melee->mode == MeleeMode::Release ? melee_->soulsRelease(melee->pawn) || true
                          : melee->mode == MeleeMode::Parry   ? melee_->parry(melee->pawn) || true
                          : melee_->soulsOn()                 ? melee_->soulsAttack(melee->pawn, target, player, press, &error)
                                                              : melee_->attack(melee->pawn, target, player, &error, false, press.aimX, press.aimY);
        if (!done) {
            commandFailed(id, error);
        }
    } else if (const auto* billOptions = std::get_if<SetBillOptionsCommand>(&command)) {
        BillSystem::Options options;
        options.skillMin = billOptions->skillMin;
        options.skillMax = billOptions->skillMax;
        options.radius = billOptions->radius;
        options.storeZone = billOptions->storeZone;
        options.countZone = billOptions->countZone;
        options.unpauseAt = billOptions->unpauseAt;
        options.disallowed = billOptions->disallowed;
        if (billOptions->storeZone != 0 && zones_->find(billOptions->storeZone) == nullptr) {
            commandFailed(id, "there is no stockpile " + std::to_string(billOptions->storeZone));
        } else if (billOptions->countZone != 0 && zones_->find(billOptions->countZone) == nullptr) {
            commandFailed(id, "there is no stockpile " + std::to_string(billOptions->countZone));
        } else if (!jobs_->bills().setOptions(billOptions->building, billOptions->bill, options, error)) {
            commandFailed(id, error);
        }
    } else if (const auto* addOperation = std::get_if<AddOperationCommand>(&command)) {
        if (surgery_->add(addOperation->pawn, addOperation->recipe, addOperation->part, error) == 0) {
            commandFailed(id, error);
        }
    } else if (const auto* removeOperation = std::get_if<RemoveOperationCommand>(&command)) {
        if (!surgery_->remove(removeOperation->pawn, removeOperation->operation, error)) {
            commandFailed(id, error);
        }
    } else if (const auto* moveBill = std::get_if<MoveBillCommand>(&command)) {
        if (!jobs_->bills().moveBill(moveBill->building, moveBill->bill, moveBill->index, error)) {
            commandFailed(id, error);
        }
    } else if (const auto* setBill = std::get_if<SetBillCommand>(&command)) {
        if (!jobs_->bills().setBill(setBill->building, setBill->bill, setBill->mode, setBill->count, setBill->suspended,
                                    error)) {
            commandFailed(id, error);
        }
    } else if (const auto* placeFloor = std::get_if<PlaceFloorCommand>(&command)) {
        const DefId floor = placeFloor->floor.empty() ? DefId{} : defs_->idOf("Terrain", placeFloor->floor);
        if (!placeFloor->floor.empty() && !floors_->isFloorDef(floor)) {
            commandFailed(id, "no floor '" + placeFloor->floor + "'");
        } else {
            int changed = 0;
            for (int y = placeFloor->area.minY; y < placeFloor->area.minY + placeFloor->area.sizeY; ++y) {
                for (int x = placeFloor->area.minX; x < placeFloor->area.minX + placeFloor->area.sizeX; ++x) {
                    const CellPos cell{x, y, placeFloor->area.level};
                    const DefId before = floors_->at(cell);
                    if (floors_->set(cell, floor) && floors_->at(cell) != before) {
                        ++changed;
                        if (floor.valid()) {
                            map_.levelGround(CellRect{x, y, 1, 1, cell.level});  // a floor lies flat (docs/design/levelling.md)
                        }
                    }
                }
            }
            if (changed == 0) {
                commandFailed(id, "no floor changed there");
            }
        }
    } else if (const auto* addFilth = std::get_if<AddFilthCommand>(&command)) {
        if (!filth_->add(addFilth->cell, addFilth->kind, addFilth->layers)) {
            commandFailed(id, "no filth could be added there");
        }
    } else if (const auto* raid = std::get_if<StartRaidCommand>(&command)) {
        if (!raids_->startRaid(raid->faction, raid->points, raid->edge, error)) {
            commandFailed(id, error);
        }
    } else if (const auto* threat = std::get_if<StartThreatCommand>(&command)) {
        const bool ok = threat->kind == "Infestation"      ? monsters_->infest(threat->points, error)
                        : threat->kind == "RemnantCluster" ? clusters_->drop(threat->points, error)
                        : threat->kind == "RemnantRaid"    ? monsters_->remnantCluster(threat->points, threat->edge, error)
                        : threat->kind == "RemnantSkyRaid" ? clusters_->raidFromSky(threat->points, error)
                        : threat->kind.rfind("CallBoss:", 0) == 0 ? clusters_->callBoss(threat->kind.substr(9), true, error)
                        : threat->kind.rfind("Boss:", 0) == 0 ? clusters_->callBoss(threat->kind.substr(5), false, error)
                                                           : (error = "no such threat '" + threat->kind + "'", false);
        if (!ok) {
            commandFailed(id, error);
        }
    } else if (const auto* alarm = std::get_if<SoundAlarmCommand>(&command)) {
        if (!raids_->soundAlarm(alarm->on, error)) {
            commandFailed(id, error);
        }
    } else if (const auto* role = std::get_if<SetDefenseRoleCommand>(&command)) {
        if (role->role > static_cast<uint8_t>(DefenseRole::Firefighter)) {
            commandFailed(id, "no such defense role");
        } else if (!raids_->setRole(role->pawn, static_cast<DefenseRole>(role->role), role->hasSpot, role->spot, error)) {
            commandFailed(id, error);
        }
    } else if (const auto* shelter = std::get_if<MarkShelterCommand>(&command)) {
        if (!raids_->markShelter(shelter->cell, shelter->clear, error)) {
            commandFailed(id, error);
        }
    } else if (const auto* setOutfit = std::get_if<SetOutfitCommand>(&command)) {
        if (!apparel_->setOutfit(setOutfit->pawn, setOutfit->outfit, error)) {
            commandFailed(id, error);
        } else {
            departments_->noteOwn(setOutfit->pawn, kOwnOutfit);
        }
    } else if (const auto* editOutfit = std::get_if<EditOutfitCommand>(&command)) {
        if (!apparel_->editOutfit(editOutfit->outfit, editOutfit->disallowed, editOutfit->hitPointsMin,
                                  editOutfit->hitPointsMax, editOutfit->qualityMin, editOutfit->qualityMax, error)) {
            commandFailed(id, error);
        }
    } else if (const auto* addOutfit = std::get_if<AddOutfitCommand>(&command)) {
        if (apparel_->addOutfit(addOutfit->name, error) == 0) {
            commandFailed(id, error);
        }
    } else if (const auto* removeOutfit = std::get_if<RemoveOutfitCommand>(&command)) {
        if (!apparel_->removeOutfit(removeOutfit->outfit, error)) {
            commandFailed(id, error);
        } else {
            departments_->outfitRemoved(removeOutfit->outfit);
        }
    } else if (const auto* strip = std::get_if<StripCommand>(&command)) {
        if (!apparel_->markStrip(strip->thing, strip->strip, error)) {
            commandFailed(id, error);
        }
    } else if (const auto* repairGear = std::get_if<RepairGearCommand>(&command)) {
        if (!repair_->markRepair(repairGear->thing, repairGear->repair, error)) {
            commandFailed(id, error);
        }
    } else if (const auto* fitUpgrade = std::get_if<FitUpgradeCommand>(&command)) {
        if (!repair_->orderFit(fitUpgrade->thing, fitUpgrade->part, fitUpgrade->fit, error)) {
            commandFailed(id, error);
        }
    } else if (const auto* attend = std::get_if<ConcubineRoleCommand>(&command)) {
        if (!(attend->on ? attendants_->offer(attend->pawn, error) : attendants_->giveUp(attend->pawn, error))) {
            commandFailed(id, error);
        }
    } else if (const auto* suggest = std::get_if<SuggestConcubineCommand>(&command)) {
        if (!(suggest->end ? social_->endConcubine(suggest->asker, suggest->other, error)
                           : social_->suggestConcubine(suggest->asker, suggest->other, error))) {
            commandFailed(id, error);
        }
    } else if (const auto* interact = std::get_if<InteractCommand>(&command)) {
        if (!social_->interact(interact->initiator, interact->recipient, interact->interaction, interact->outcome, error)) {
            commandFailed(id, error);
        }
    } else if (const auto* upper = std::get_if<PlaceUpperFloorCommand>(&command)) {
        int changed = 0;
        std::string why;
        for (int y = upper->area.minY; y < upper->area.minY + upper->area.sizeY; ++y) {
            for (int x = upper->area.minX; x < upper->area.minX + upper->area.sizeX; ++x) {
                const CellPos cell{x, y, upper->area.level};
                if (!map_.inBounds(cell)) {
                    continue;
                }
                const bool before = map_.upperFloor(cell);
                const bool done = upper->remove ? upperFloors_->remove(cell, &why) : upperFloors_->lay(cell, &why);
                if (done && map_.upperFloor(cell) != before) {
                    ++changed;
                }
            }
        }
        if (changed == 0) {
            commandFailed(id, why.empty() ? std::string("no upper floor changed there") : why);
        }
    } else if (const auto* thermostat = std::get_if<SetThermostatCommand>(&command)) {
        if (thermostat->clear) {
            temperature_->clearThermostat(thermostat->building);
        } else if (!temperature_->setThermostat(thermostat->building, thermostat->celsius, &error)) {
            commandFailed(id, error);
        }
    } else if (const auto* refuel = std::get_if<SetRefuelCommand>(&command)) {
        if (!jobs_->fuel().setRefuel(refuel->building, refuel->autoRefuel, refuel->fillNow, error)) {
            commandFailed(id, error);
        }
    } else if (const auto* takeDrug = std::get_if<TakeDrugCommand>(&command)) {
        if (!jobs_->orderTakeDrug(takeDrug->pawn, takeDrug->thing, error)) {
            commandFailed(id, error);
        } else {
            fighters_->beginJob(takeDrug->pawn);
        }
    } else if (const auto* drugPolicy = std::get_if<SetDrugPolicyCommand>(&command)) {
        if (!drugs_->setPolicy(drugPolicy->pawn, drugPolicy->policy, error)) {
            commandFailed(id, error);
        } else {
            departments_->noteOwn(drugPolicy->pawn, kOwnDrugs);
        }
    } else if (const auto* drugEntry = std::get_if<SetDrugPolicyEntryCommand>(&command)) {
        DrugPolicyEntry entry;
        entry.drug = drugEntry->drug;
        entry.forAddiction = drugEntry->forAddiction;
        entry.forJoy = drugEntry->forJoy;
        entry.scheduled = drugEntry->scheduled;
        entry.daysFrequency = drugEntry->daysFrequency;
        entry.moodBelow = drugEntry->moodBelow;
        entry.joyBelow = drugEntry->joyBelow;
        if (!drugs_->setEntry(drugEntry->pawn, entry, error)) {
            commandFailed(id, error);
        } else {
            departments_->noteOwn(drugEntry->pawn, kOwnDrugs);
        }
    } else if (const auto* startBreak = std::get_if<StartMentalBreakCommand>(&command)) {
        if (!mentalBreaks_->start(startBreak->pawn, startBreak->breakDef, rng_, error)) {
            commandFailed(id, error);
        }
    } else if (const auto* caravan = std::get_if<CaravanCommand>(&command)) {
        bool ok = false;
        if (caravan->action == "Form" && caravan->map >= 0) {
            int formed = 0;
            ok = formOnMap(caravan->map, caravan->pawns, caravan->items, caravan->tile, formed, error);
        } else if (caravan->action == "Form") {
            int formed = 0;
            ok = caravans_->form(caravan->pawns, caravan->items, caravan->tile, formed, error);
        } else if (caravan->action == "Visit") {
            ok = visitMap(caravan->caravan, error);
        } else if (caravan->action == "Move") {
            ok = caravans_->move(caravan->caravan, caravan->tile, error);
        } else if (caravan->action == "Stop") {
            ok = caravans_->stop(caravan->caravan, error);
        } else if (caravan->action == "Enter") {
            ok = caravans_->enter(caravan->caravan, error);
        } else {
            error = "no caravan action '" + caravan->action + "' (Form, Move, Stop, Enter or Visit)";
        }
        if (!ok) {
            commandFailed(id, error);
        }
    } else if (const auto* reroll = std::get_if<RerollColonistCommand>(&command)) {
        if (!rerollColonist(reroll->slot, error)) {
            commandFailed(id, error);
        }
    } else if (const auto* star = std::get_if<StarshipCommand>(&command)) {
        if (!starshipCommand(*star, error)) {
            commandFailed(id, error);
        }
    } else if (const auto* ship = std::get_if<ShipCommand>(&command)) {
        bool ok = false;
        if (ship->action == "StartReactor") {
            ok = ship_->startReactor(ship->thing, error);
        } else if (ship->action == "Board") {
            ok = ship_->board(ship->thing, ship->pawn, error);
        } else if (ship->action == "Launch") {
            ok = ship_->launch(error);
        } else if (ship->action == "FinishWarmUp") {
            ok = ship_->finishWarmUp(error);
        } else {
            error = "no ship action '" + ship->action + "' (StartReactor, Board, Launch or FinishWarmUp)";
        }
        if (!ok) {
            commandFailed(id, error);
        }
    } else if (const auto* endBreak = std::get_if<EndMentalBreakCommand>(&command)) {
        if (!mentalBreaks_->end(endBreak->pawn, error)) {
            commandFailed(id, error);
        }
    } else if (std::get_if<SkipNightCommand>(&command) != nullptr) {
        if (!travel_->startNight(error)) {
            commandFailed(id, error);
        }
    } else if (const auto* fastTravel = std::get_if<FastTravelCommand>(&command)) {
        if (!travel_->startTravel(fastTravel->pawn, fastTravel->x, fastTravel->y, error)) {
            commandFailed(id, error);
        }
    } else if (std::get_if<CancelSkipCommand>(&command) != nullptr) {
        if (!travel_->cancel("cancelled", error)) {
            commandFailed(id, error);
        }
    } else if (const auto* strategyRaid = std::get_if<StartStrategyRaidCommand>(&command)) {
        RaidStrategy strategy = RaidStrategy::Assault;
        if (strategyRaid->strategy != "Auto" && !raidStrategyFromName(strategyRaid->strategy, strategy)) {
            commandFailed(id, "no raid strategy '" + strategyRaid->strategy + "'");
        } else {
            if (strategyRaid->strategy == "Auto") {
                strategy = raids_->pickStrategy(strategyRaid->points, strategyRaid->faction);
            }
            if (!raids_->startRaid(strategyRaid->faction, strategyRaid->points, strategyRaid->edge, strategy, strategyRaid->hour,
                                   error)) {
                commandFailed(id, error);
            }
        }
    } else if (const auto* quest = std::get_if<QuestCommand>(&command)) {
        uint32_t made = 0;
        bool ok = false;
        if (quest->action == "offer") {
            ok = quest->kind.empty() ? quests_->offerRandom(made, error) : quests_->offer(quest->kind, made, error);
        } else if (quest->action == "offerNow") {
            ok = quests_->offerNow(quest->kind, made, error);
        } else if (quest->action == "accept") {
            ok = quests_->accept(quest->quest, error);
        } else if (quest->action == "decline") {
            ok = quests_->decline(quest->quest, error);
        } else if (quest->action == "start") {
            ok = startQuest(quest->quest, error);
        } else if (quest->action == "come_home") {
            // (dev: the way home a quest like `kind` ends with, for somebody developer travel took along)
            const Def* like = defs_->find("Quests", quest->kind);
            const int tile = findTraveller().tile;
            if (like == nullptr || std::none_of(dev_.maps.begin(), dev_.maps.end(), [&](const DevMap& m) { return m.tile == tile; })) {
                error = "only from where developer travel has gone";
            } else {
                Quest rehearsal;
                rehearsal.id = ~0u;
                ok = !fetchHome(rehearsal, *like);
            }
        } else if (quest->action == "choose") {
            ok = quests_->choose(quest->quest, quest->kind, error);
        } else if (quest->action == "abandon") {
            ok = quests_->abandon(quest->quest, error);
        } else if (quest->action == "readLog") {
            ok = quests_->readLog(quest->kind, error);
        } else if (quest->action == "beginStory") {
            ok = quests_->beginStory(quest->kind, error);
        } else if (quest->action == "advanceStory") {
            ok = quests_->advanceStory(error);
        } else if (quest->action == "advanceStep") {
            ok = quests_->advanceStep(error);
        } else if (quest->action == "scene") {
            ok = startScene(quest->quest, error);
        } else if (quest->action == "talk") {
            const Entity whom = static_cast<Entity>(quest->quest);
            ok = startTalk(quest->kind, whom == kNoEntity ? std::vector<Entity>{} : std::vector<Entity>{whom}, error);
        } else if (quest->action == "ask") {
            ok = quests_->askPersona(quest->kind, error);
        } else if (quest->action == "heard") {
            quests_->heardPersona();
            ok = true;
        } else if (quest->action == "givePersona") {
            ok = quests_->givePersona(quest->kind);
            error = "there is no persona '" + quest->kind + "', or one has been found already";
        } else {
            error = "no quest action '" + quest->action + "' (offer, offerNow, accept, decline, start, choose, abandon, readLog, beginStory, advanceStory, advanceStep, scene, talk, ask, heard or givePersona)";
        }
        if (!ok) {
            commandFailed(id, error);
        }
    }
}

// Landers that stand with the ramp down cover their troops with the nose gun.
void Sim::stepShuttleGuns() {
    landing_->stepGuns(
        [this](const Shuttle& s, const ShuttlePoint& from, float range, std::vector<ShuttlePoint>& out) {
            const uint32_t faction = raids_->factionId(s.faction);
            const CellRect own = landing_->footprint(s);
            for (const auto [e, health, pos] : things_->registry().view<const Health, const Position>().each()) {
                (void)health;
                const float dx = pos.x - from.x;
                const float dy = pos.y - from.y;
                if (pos.level != 0 || dx * dx + dy * dy > range * range || !aircraft_->hostile(faction, e)) {
                    continue;
                }
                // Its own hull is no cover against itself: the line starts where it leaves the footprint.
                const float far = std::max(0.01f, std::sqrt(dx * dx + dy * dy));
                float out0 = 0.0f;
                while (out0 < far && own.contains(CellPos{static_cast<int>(std::floor(from.x + dx / far * out0)), static_cast<int>(std::floor(from.y + dy / far * out0)), 0})) {
                    out0 += 0.5f;
                }
                const float z = map_.heightAt(pos.x, pos.y) + 1.0f;
                if (out0 < far && aircraft_->sees(from.x + dx / far * out0, from.y + dy / far * out0, from.z, pos.x, pos.y, z)) {
                    out.push_back(ShuttlePoint{pos.x, pos.y, z});
                }
            }
        },
        [this](const Shuttle& s, DefId gun, const ShuttlePoint& from, const ShuttlePoint& to) {
            const CellPos cell{static_cast<int>(std::floor(from.x)), static_cast<int>(std::floor(from.y)), 0};
            combat_->fireFrom(s.building, gun, from.x, from.y, from.z, 0, cell, to.x, to.y, to.z, 0.02f, rng_);
        });
}

void Sim::noteWreck(Entity building, bool lookOnly) {
    const entt::registry& reg = things_->registry();
    const Footprint* footprint = reg.valid(building) ? reg.try_get<Footprint>(building) : nullptr;
    const Thing* thing = footprint != nullptr ? reg.try_get<Thing>(building) : nullptr;
    if (thing == nullptr || thing->category != ThingCategory::Building) {
        return;  // only buildings (and frames) leave a wreck
    }
    if (!defs_->get(thing->def).text("shuttle.wreck").empty()) {
        return;  // a shuttle: LandingSystem sees to what is left of it
    }
    const BuiltOf* made = reg.try_get<BuiltOf>(building);
    PendingWreck wreck;
    wreck.def = thing->def;
    wreck.stuff = made != nullptr ? made->stuff : DefId{};
    wreck.rect = footprint->rect();
    wreck.finished = !reg.all_of<ConstructionSite>(building);
    wreck.lookOnly = lookOnly;

    Event& e = wreck.event;
    if (lookOnly) {
        e.action = PawnAction::Deconstruct;
    }
    e.type = EventType::BuildingWrecked;
    e.thing = building;
    e.def = wreck.def;
    e.cell = footprint->origin;
    e.count = wreck.rect.sizeX;
    e.part = wreck.rect.sizeY;
    e.x = static_cast<float>(wreck.rect.minX) + 0.5f * static_cast<float>(wreck.rect.sizeX);
    e.y = static_cast<float>(wreck.rect.minY) + 0.5f * static_cast<float>(wreck.rect.sizeY);
    const CellPos middle{wreck.rect.minX + wreck.rect.sizeX / 2, wreck.rect.minY + wreck.rect.sizeY / 2, wreck.rect.level};
    e.z = map_.inBounds(middle) ? map_.groundHeight(middle) : 0.0f;
    e.message = wreck.stuff.valid() ? defs_->get(wreck.stuff).defName() : std::string();
    e.amount = wreck.finished ? 1.0f : 0.0f;
    wrecks_.push_back(std::move(wreck));
}

void Sim::settleWrecks() {
    if (wrecks_.empty()) {
        return;
    }
    const std::vector<PendingWreck> wrecks = std::move(wrecks_);
    wrecks_.clear();
    const int rubble = filth_->kindIndex("Rubble");
    for (const PendingWreck& wreck : wrecks) {
        // Rolled from the wreck's place and time, not the sim's stream, so a wreck changes no other roll in the game.
        const uint64_t seed = splitMix64(settings_.seed ^ (static_cast<uint64_t>(time_.steps) << 20) ^
                                         static_cast<uint64_t>(static_cast<uint32_t>(wreck.rect.minY * 4096 + wreck.rect.minX)) ^
                                         (static_cast<uint64_t>(wreck.rect.level) << 52));
        Rng roll(seed, 0x52554242ULL);
        if (wreck.lookOnly) {
            events_.push_back(wreck.event);
            continue;
        }
        // RimWorld's filthLeaving: rubble on every cell of the footprint, 1 to 3 layers each.
        if (rubble >= 0) {
            for (int dy = 0; dy < wreck.rect.sizeY; ++dy) {
                for (int dx = 0; dx < wreck.rect.sizeX; ++dx) {
                    const CellPos c{wreck.rect.minX + dx, wreck.rect.minY + dy, wreck.rect.level};
                    filth_->add(c, rubble, 1 + static_cast<int>(roll.below(3)));
                }
            }
        }
        construction_->leaveWreck(wreck.def, wreck.stuff, wreck.rect, wreck.finished, splitMix64(seed));
        events_.push_back(wreck.event);
    }
}

void Sim::dropLostDecks() {
    // Items on a bridge that fell are swept away where the water is deep; in shallow water, marsh or mud they stay where
    // they fell. Pawns need nothing here: one in deep water off a path swims for the nearest shore (MovementSystem).
    for (const uint32_t i : map_.takeLostDecks()) {
        const CellPos c = map_.cellAt(static_cast<int>(i));
        if (map_.groundWalkable(c)) {
            continue;
        }
        const std::vector<Entity> items = things_->itemsAt(c);  // a copy: destroying changes the list
        for (const Entity item : items) {
            jobs_->forget(item);
            things_->destroy(item);
        }
    }
}

bool Sim::applyPregameCommands() {
    if (time_.steps != 0) {
        return false;
    }
    std::vector<std::pair<uint64_t, Command>> applying;
    applying.swap(pending_);
    for (auto& [id, command] : applying) {
        applyCommand(command, id);
        commandLog_.push_back(LoggedCommand{time_.ran(), std::move(command)});
    }
    refreshTerrainDress();
    return true;
}

void Sim::step() {
    stepOnce(false);
    // A skip (P5) runs on inside this call, a batch of steps at a time, so the game's own loop sees time jump.
    for (int left = travel_->batch() - 1; left > 0 && travel_->skipping(); --left) {
        stepOnce(true);
    }
}

void Sim::refreshHomeRange() { areas_->setHomeRange(homeRangeCells(), map_.width(), map_.height()); }

std::vector<uint8_t> Sim::homeRangeCells() const {
    const int w = map_.width();
    const int h = map_.height();
    std::vector<uint8_t> cells(static_cast<size_t>(w) * static_cast<size_t>(h), 0);
    int radius = 10;
    if (const Def* rules = defs_->find("Rules", "AreaRules")) {
        radius = std::clamp(static_cast<int>(rules->number("homeRadius", radius)), 0, 60);
    }
    // One row span per offset: a disc of `radius` cells round each cell of the colony's.
    std::vector<int> span(static_cast<size_t>(radius) + 1, 0);
    for (int dy = 0; dy <= radius; ++dy) {
        span[static_cast<size_t>(dy)] = static_cast<int>(std::floor(std::sqrt(static_cast<float>(radius * radius - dy * dy))));
    }
    const auto stamp = [&](int cx, int cy) {
        for (int dy = -radius; dy <= radius; ++dy) {
            const int y = cy + dy;
            if (y < 0 || y >= h) {
                continue;
            }
            const int half = span[static_cast<size_t>(std::abs(dy))];
            const int x0 = std::max(0, cx - half);
            const int x1 = std::min(w - 1, cx + half);
            if (x0 > x1) {
                continue;
            }
            std::fill(cells.begin() + static_cast<std::ptrdiff_t>(y) * w + x0, cells.begin() + static_cast<std::ptrdiff_t>(y) * w + x1 + 1, uint8_t{1});
        }
    };
    const entt::registry& reg = things_->registry();
    for (const auto [e, thing, footprint] : reg.view<const Thing, const Footprint>().each()) {
        if (thing.category != ThingCategory::Building || reg.all_of<Unowned>(e)) {
            continue;
        }
        const CellRect r = footprint.rect();
        for (int y = r.minY; y < r.minY + r.sizeY; ++y) {
            for (int x = r.minX; x < r.minX + r.sizeX; ++x) {
                stamp(x, y);
            }
        }
    }
    for (const GrowingZone& zone : farming_->zones()) {
        for (const CellPos& c : zone.cells) {
            stamp(c.x, c.y);
        }
    }
    return cells;
}

int Sim::workSquareLeast() const {
    const Def* rules = defs_->find("Rules", "AreaRules");
    return rules != nullptr ? static_cast<int>(rules->number("workHalfLeastM", 100.0)) : 100;
}

bool Sim::setWorkSquare(int half, std::string& why) {
    const int most = std::min(map_.width(), map_.height()) / 2;
    if (half != 0 && (half < std::min(workSquareLeast(), most) || half > most)) {
        why = "the work square reaches " + std::to_string(std::min(workSquareLeast(), most)) + " to " + std::to_string(most) + " m each way";
        return false;
    }
    areas_->setMapSize(map_.width(), map_.height());
    areas_->setWorkHalf(half >= most ? 0 : half);
    return true;
}

void Sim::setDayMinutes(int minutes) {
    time_.dayMinutes = std::clamp(minutes, kBaseDayMinutes, kMaxDayMinutes);
    calendarAcc_ = std::min(calendarAcc_, time_.dayMinutes - 1);
    for (OtherMap& m : otherMaps_) {
        m.sim->setDayMinutes(time_.dayMinutes);  // stepped by the colony's ticks anyway; kept the same to be told right
    }
}

// One step is one game second of action (walking, fighting, work: real time). The calendar moves
// on with it on every step with the 48-minute day and on 48 of every `dayMinutes` steps with a
// longer one; systems of calendar time (needs, health, mood, growth, rot, weather, the narrator...)
// run only on those steps, so a longer day slows them and nothing else (docs/design/day-length.md).
void Sim::stepOnce(bool keepEvents, int tick) {
    SimLap total(profile_, "total");
    if (profile_ != nullptr) {
        ++profile_->steps;
    }
    keepSavePoint();
    if (!keepEvents) {
        events_.clear();
    }
    const size_t firstEvent = events_.size();
    bool calendar = true;
    if (stoppedElsewhere() && !things_->stopped()) {
        things_->stopFor(kNoEntity);  // time stands still on another map of ours: here too, and for everybody
    }
    if (things_->stopped()) {
        calendar = false;
    } else if (tick >= 0) {
        calendar = tick != 0;
    } else {
        calendarAcc_ += kBaseDayMinutes;
        calendar = calendarAcc_ >= time_.dayMinutes;
        if (calendar) {
            calendarAcc_ -= time_.dayMinutes;
        }
    }
    time_.tick = calendar;
    if (calendar) {
        filth_->setNow(time_.seconds);  // before anything drops filth: a loaded game has had no last step to know it from
    }
    const int64_t last = std::max<int64_t>(0, time_.steps - 1);  // as their last step left them
    fire_->setNow(last);
    parkour_->setNow(last);
    aircraft_->setNow(last);
    // A controlled pawn only has a velocity in the steps it was moved.
    for (const auto [pawn, mover] : things_->registry().view<Mover, const PlayerControl>().each()) {
        mover.vx = 0.0f;
        mover.vy = 0.0f;
    }
    // Commands first, in submit order. Swap out the queue so its memory is reused.
    std::vector<std::pair<uint64_t, Command>> applying;
    applying.swap(pending_);
    for (auto& [id, command] : applying) {
        applyCommand(command, id);
        commandLog_.push_back(LoggedCommand{time_.ran(), std::move(command)});
    }
    applying.clear();
    pending_.swap(applying);
    sharePartyLead();
    if (things_->stopped()) {
        stepStill();
        return;
    }

    // The colony's Home area (Areas kHomeArea), made again each game minute while a pawn is limited to it.
    if (areas_->anyHome() && (areas_->homeStale() || time_.steps % 60 == 0)) {
        refreshHomeRange();
    }
    temperature_->setOutdoor(outdoorTemperature());
    if (calendar) {
        { SimLap lap(profile_, "health"); health_->step(time_.seconds, settings_.seed); }
        { SimLap lap(profile_, "needs"); needs_->step(); }
    }
    // A controlled colonist who goes down or dies is let go: the player can't walk it any more.
    {
        entt::registry& reg = things_->registry();
        const std::vector<Entity> controlled(reg.view<PlayerControl>().begin(), reg.view<PlayerControl>().end());
        for (const Entity pawn : controlled) {
            if (health_->incapacitated(pawn)) {
                reg.remove<PlayerControl>(pawn);
            }
        }
    }
    const size_t eventsBefore = events_.size();
    // What happened while time stood still, for all who go by the step's events; whoever watches was told then.
    const size_t eventsHeld = heldEvents_.size();
    events_.insert(events_.end(), std::make_move_iterator(heldEvents_.begin()), std::make_move_iterator(heldEvents_.end()));
    heldEvents_.clear();
    fieldCare_->invalidate();
    if (calendar) {
        SimLap lap(profile_, "jobs");
        jobs_->fuel().step();  // fuel burns by the day
    }
    { SimLap lap(profile_, "jobs"); jobs_->step(); }
    for (const Entity handler : tameRunners_) {
        fighters_->runAway(handler, fighters_->rules().fleeResponseSeconds);
    }
    tameRunners_.clear();
    stepDevOptions();
    stepDevEvents();
    stepGodMode();  // god mode's plans build themselves (docs/design/god-mode.md)
    // A chunk's haul mark goes once it lies in a stockpile (RimWorld's "haul things" is done).
    {
        entt::registry& reg = things_->registry();
        std::vector<Entity> stored;
        for (const auto [item, pos] : reg.view<const HaulMarked, const Position>().each()) {
            if (jobs_->inStorage(cellOf(pos))) {
                stored.push_back(item);
            }
        }
        for (const Entity item : stored) {
            reg.remove<HaulMarked>(item);
        }
    }
    refreshAllies();  // the player's allies fight on its side (docs/design/assault.md)
    if (calendar) {
        // after the jobs, which leave caravan members alone; before movement walks them
        { SimLap lap(profile_, "caravans"); caravans_->step(); }
        {
            SimLap lap(profile_, "pods");
            pods_->step();
            landPods();
        }
        { SimLap lap(profile_, "raids"); raids_->step(); }
        stepAssault();  // a settlement's defenders under attack (docs/design/assault.md): after the raids, before the fighters
        { SimLap lap(profile_, "allies"); allies_->step(); }  // those who came to help (docs/design/allies.md)
        { SimLap lap(profile_, "convoys"); convoys_->step(); }  // goods on the road (docs/design/convoys.md)
        {
            SimLap lap(profile_, "roads");  // everybody else's cars and horses (docs/design/road-traffic.md)
            passRoads();
            traffic_->step();
            if (time_.seconds % 600 == 0) {
                stepOutings(false);
            }
        }
    }
    {
        SimLap lap(profile_, "party");  // who goes along with the player, before those who help them and the fighters think
        party_->step(events_, firstEvent);
        fieldCare_->setPartyFights(party_->state().fighting);
        if (party_->takeMarksChanged()) {
            Event marks;
            marks.type = EventType::DesignationsChanged;
            events_.push_back(std::move(marks));
        }
    }
    { SimLap lap(profile_, "fieldCare"); fieldCare_->step(); }
    {
        std::vector<Event> gained;
        talents_->awardJobXp(events_, eventsBefore, gained);
        events_.insert(events_.end(), gained.begin(), gained.end());
    }
    { SimLap lap(profile_, "commander"); commander_->step(); }  // orders the squads of the armies under a commander
    { SimLap lap(profile_, "squads"); squads_->step(); }  // sets the squad members' places before they plan
    { SimLap lap(profile_, "fighters"); fighters_->step(); }
    { SimLap lap(profile_, "danger"); fighters_->rebuildDanger(); }  // every kDangerRebuildSteps; paths pay from next update
    { SimLap lap(profile_, "riding"); riding_->prepare(); traffic_->steer(); }  // riders get on and off, set their pace, drive (riding.md, road-traffic.md)
    { SimLap lap(profile_, "landing"); landing_->step(); stepShuttleGuns(); }
    { SimLap lap(profile_, "resonance"); resonance_->step(); }
    { SimLap lap(profile_, "patches"); patches_->step(); }
    if (calendar) {
        { SimLap lap(profile_, "prisoners"); prisoners_->step(); }
        if (time_.seconds % 60 == 0) {
            // A doctor plans a free peg leg or wooden arm for every lost limb of a colonist or prisoner whose care allows
            // it (sneed 2026-12-04, docs/design/artificial-limbs.md).
            entt::registry& reg = things_->registry();
            for (const auto [pawn, health, worker] : reg.view<const Health, const Worker>().each()) {
                (void)worker;
                if (health.dead || health.missing.empty() || reg.any_of<Animal, ColonyMech>(pawn) || medicine_->careOf(pawn) == MedicalCare::NoCare) {
                    continue;
                }
                const Faction* side = reg.try_get<Faction>(pawn);
                if (!reg.all_of<Prisoner>(pawn) && side != nullptr && side->id != kPlayerFaction) {
                    continue;
                }
                surgery_->planFreeLimbs(pawn);
            }
        }
        if (economy_ && time_.day() > economy_->state().day) {
            SimLap lap(profile_, "economy");
            std::vector<int> live{world_->startTile()};
            for (const OtherMap& m : otherMaps_) {
                if (!m.sim->townsAsleep()) {
                    live.push_back(m.tile);
                }
            }
            ConvoySystem::freeStranded(*economy_, live);
            economy_->step(time_.day(), razedTiles_, std::any_of(otherMaps_.begin(), otherMaps_.end(), [](const OtherMap& m) {
                return m.sim->trains() != nullptr && m.sim->trains()->blocked();
            }));
        }
        { SimLap lap(profile_, "trade"); trade_->step(events_); }
        if (towns_) {
            SimLap lap(profile_, "towns");
            stepTowns();
        }
        if (time_.seconds % 60 == 0) {
            stepQuestPlaces();
        }
        { SimLap lap(profile_, "quests"); quests_->step(); newcomers_->step(); stepStoryCity(); stepStoryMission(); }
        { SimLap lap(profile_, "ship"); ship_->step(); starship_->step(); }
        { SimLap lap(profile_, "recreation"); recreation_->step(); }
        { SimLap lap(profile_, "drugs"); drugs_->step(time_.seconds); }
        if (time_.seconds % kSecondsPerHour == 0) {
            drugs_->prune();
            talents_->prune();
        }
        if (!travel_->freezingAnimals()) {
            { SimLap lap(profile_, "animals"); animals_->step(); }
            { SimLap lap(profile_, "husbandry"); husbandry_->step(); }
            { SimLap lap(profile_, "breeding"); breeding_->step(); }
        }
        { SimLap lap(profile_, "social"); social_->step(time_.seconds); attendants_->step(time_.seconds); }
        { SimLap lap(profile_, "mentalBreaks"); mentalBreaks_->step(time_.seconds, rng_); }  // before the mood system, which turns its events into memories
        { SimLap lap(profile_, "mood"); mood_->step(time_.seconds, events_); }
        { SimLap lap(profile_, "inspirations"); inspirations_->step(time_.seconds); }
        { SimLap lap(profile_, "facilities"); facilities_->step(); binders_->step(); }  // graves, pods, the machine workshop
        { SimLap lap(profile_, "burials"); burials_->step(); }  // funerals and pyres
        customs_->step();
        { SimLap lap(profile_, "caller"); caller_->step(); }  // the Party Line rings (party-line.md)
        { SimLap lap(profile_, "gatherings"); gatherings_->step(events_); }  // feasts, weddings, holidays (gatherings.md)
    }
    { SimLap lap(profile_, "movement"); movement_->step(things_->registry(), map_); }
    { SimLap lap(profile_, "outland"); outland_->step(time_.steps); }
    { SimLap lap(profile_, "caravans"); caravans_->stepOutside(); }  // members walking out past the edge
    fighters_->pounceStep();  // a pouncing machine's spring (after movement, which leaves it alone)
    { SimLap lap(profile_, "parkour"); parkour_->step(time_.steps); }  // vaults, climbs and drops (parkour.md)
    { SimLap lap(profile_, "mountCalls"); mountCalls_->step(events_, mountsGone_); }  // the player's own on its way (mount-calls.md)
    { SimLap lap(profile_, "aircraft"); stepWaters(calendar); workFlights_->step(); aircraft_->step(time_.steps); workFlights_->sync(); jumpPackStep(); vehicleFuelStep(); stepStarship(); }  // flying machines (aircraft.md)
    { SimLap lap(profile_, "riding"); riding_->sync(); }  // mounts under their riders, riders on their seats
    if (calendar) {
        convoys_->follow();  // pack animals and wagons behind whoever leads them
    }
    { SimLap lap(profile_, "flight"); flight_->step(rng_); }  // creatures on their own wings (flight.md)
    { SimLap lap(profile_, "wallRun"); walls_->step(rng_); }  // creatures on walls and roofs (wall-running.md)
    airdrop_->step();  // troops out of the craft overhead
    { SimLap lap(profile_, "glide"); glide_->step(); }  // under gliders and parachutes (gliders.md)
    { SimLap lap(profile_, "levitate"); levitate_->step(); }  // whom a spell holds up (Levitate.h)
    { SimLap lap(profile_, "nests"); nests_->step(); }  // whoever lives on this map without a town (harpies.md)
    if (trains_) { SimLap lap(profile_, "trains"); stepTrains(); }  // (railway.md)
    { SimLap lap(profile_, "abilities"); abilities_->step(rng_); spells_->step(rng_); dread_->step(rng_); gaze_->step(rng_); }  // what minds hold up, and spells (abilities.md)
    { SimLap lap(profile_, "volcano"); stepVolcano(); }  // lava, what it burns and the ground it leaves (volcano.md)
    { SimLap lap(profile_, "cyclones"); stepCyclones(); }  // the wind takes roofs, walls, trees and whatever is loose (cyclone.md)
    { SimLap lap(profile_, "thrown"); thrown_->step(rng_); flung_->step(rng_); }  // grabs, vehicles into people, bodies in the air (thrown-bodies.md)
    { SimLap lap(profile_, "gait"); gaitStep(); }  // sprinting drains stamina, the breather after it (gait.md)
    { SimLap lap(profile_, "cover"); coverTaker_->step(); }  // in cover: stepping in, leaning out (take-cover.md)
    { SimLap lap(profile_, "pawnCarry"); pawnCarrier_->step(); }  // lugging a downed pawn (pawn-carry.md)
    { SimLap lap(profile_, "autoPickUp"); autoPickUp(); }  // the player's colonist picks up resources it walks past
    travel_->noteVisits();
    { SimLap lap(profile_, "guard"); guardStep(); }  // who had better put a guard up (martial-arts.md)
    { SimLap lap(profile_, "martial"); martial_->step(rng_); }  // dashes, leaps, whirls (martial-arts.md)
    { SimLap lap(profile_, "melee"); melee_->step(); }
    { SimLap lap(profile_, "combat"); combat_->step(rng_); melee_->faceFocus(); }
    {  // (executions.md)
        SimLap lap(profile_, "executions");
        const size_t before = events_.size();
        executions_->step(time_.steps);
        // Whoever put to death someone who had hurt them feels the better for it (sneed 2026-12-24). Told here: the moods
        // have read this step's events already.
        for (size_t i = before; i < events_.size(); ++i) {
            const Event& e = events_[i];
            if (e.type == EventType::Execution && e.message == "died" && (e.count & 2) != 0 && fighters_->sideOf(e.thing) == kPlayerFaction &&
                !things_->registry().all_of<Prisoner>(e.thing)) {
                mood_->remember(e.thing, "TookRevenge", time_.seconds);
            }
        }
    }
    { SimLap lap(profile_, "magnet"); magnetStep(); podStep(); }  // flung things land, pods let colonists out
    { SimLap lap(profile_, "mechWarfare"); mechWarfareStep(); }  // domes recharge, disruptors pulse and hack
    { SimLap lap(profile_, "shieldBelts"); shieldBeltStep(); }  // fields come up and belts charge (shield-belts.md)
    { SimLap lap(profile_, "mechMoves"); mechMovesStep(eventsBefore); }  // slams, throws, rams, the commanders' abilities (mech-moves.md)
    { SimLap lap(profile_, "explosives"); explosives_->step(rng_); }
    if (oil_->pendingBlasts() > 0) {
        oil_->stepBlasts((static_cast<uint64_t>(rng_.next()) << 32) | rng_.next());  // drums, tanks and gas pipes that were hit
    }
    martial_->gain(events_, eventsBefore);  // blows that landed fill the focus
    {
        SimLap lap(profile_, "cityLife");
        if (cityLife_->step()) {  // who works and lives in the city's rooms, and its garrison (city-rooms.md, garrison.md)
            refreshAllies();
        }
    }
    { SimLap lap(profile_, "arena"); arena_->step(events_, eventsBefore); }  // the pit counts this step's blows
    if (children_) {
        SimLap lap(profile_, "townChildren");
        children_->step(events_, eventsBefore);
    }
    animals_->scare(events_, eventsBefore);  // shots and blows this step frighten the animals near them (N5)
    if (fire_->count() > 0 && time_.steps % 15 == 0) {
        animals_->fearFire(fire_->all());  // and flames (animal-ways.md)
    }
    if (const LavaField* lava = volcano_->field(); lava != nullptr && lava->anyAwake() && time_.steps % 30 == 7) {
        // Lava as well (volcano.md): one glowing cell stands for each 4 m of it.
        std::map<int, FireCell> glows;
        for (const auto& [key, chunk] : lava->chunks()) {
            constexpr int kC = LavaField::kChunk;
            for (int i = 0; chunk->awake && i < kC * kC; i += i % kC == kC - 4 ? 3 * kC + 4 : 4) {
                const CellPos cell{chunk->cx * kC + i % kC, chunk->cy * kC + i / kC, 0};
                if (map_.inBounds(cell) && volcano_->hot(cell)) {
                    glows.emplace(map_.index(cell), FireCell{});
                }
            }
        }
        animals_->fearFire(glows);
    }
    fighters_->hear(events_, eventsBefore);  // and fighters in earshot hear them (stealth.md)
    fighters_->noteLosses(events_, eventsBefore);  // friends going down shake those near (team-play.md)
    { SimLap lap(profile_, "defense"); defense_->step(rng_); }
    { SimLap lap(profile_, "artillery"); artillery_->step(rng_); }
    { SimLap lap(profile_, "frost"); frost_->step(eventsBefore); roots_->step(); blizzards_->step(rng_); nova_->step(rng_); }  // icy wind, and what breaks out of the ice (abilities.md "Cone of cold")
    raids_->takeFire();  // colonists hurt this step take cover or run (real-time-combat.md phase 3)
    // Artificial limbs blown or hacked off the dead this step land beside the body as items (artificial-limbs.md).
    for (const HealthSystem::DroppedPart& dropped : health_->takeDroppedParts()) {
        entt::registry& reg = things_->registry();
        const Position* at = reg.valid(dropped.from) ? reg.try_get<Position>(dropped.from) : nullptr;
        const Entity item = at != nullptr ? things_->spawn(dropped.item, cellOf(*at)) : kNoEntity;
        if (HitPoints* hp = item != kNoEntity ? reg.try_get<HitPoints>(item) : nullptr) {
            hp->current = std::max(1, static_cast<int>(std::lround(static_cast<float>(hp->max) * dropped.hpShare)));
        }
    }
    { SimLap lap(profile_, "clusters"); clusters_->step(); }  // Remnant clusters fall, sleep, wake and work (mech-clusters.md)
    { SimLap lap(profile_, "monsters"); monsters_->step(events_, 0); mounds_->step(events_, 0); lair_->step(events_, 0); haunts_->step(events_, firstEvent); rifts_->step(); }  // mounds make jelly, brood and spread; insects hunt (docs/design/monsters.md)
    {
        // Blasts of Burn damage start fires; a pawn that catches fire stops what it was doing.
        { SimLap lap(profile_, "fire"); fire_->step(time_.steps, 0); }  // fire spreads in real time
        { SimLap lap(profile_, "gas"); gas_->step(time_.steps, events_, 0); }  // gas blasts, spreads, thins, poisons
        swimPools_->step();  // pools dug or filled in, and being emptied (pools.md)
        { SimLap lap(profile_, "flood"); flood_->step(time_.steps, events_, 0); }  // water flows, fills, soaks, floats things
        for (size_t i = 0; i < events_.size(); ++i) {
            if (events_[i].type == EventType::PawnCaughtFire) {
                jobs_->interrupt(events_[i].thing, "it caught fire");
            }
        }
    }
    { SimLap lap(profile_, "wires"); wires_->step(time_.steps, firstEvent, rng_); }  // shot, burnt, struck, live ends (power-wires.md)
    { SimLap lap(profile_, "suicide"); fighters_->suicideStep(events_, 0); }  // drones whose fuse ran out, or killed, go off
    { SimLap lap(profile_, "apparel"); apparel_->step(time_.seconds, rng_, events_, calendar); }
    { SimLap lap(profile_, "loot"); loot_->step(events_, 0, raids_->state(), time_.seconds); }  // raiders killed this step drop their packs
    // Many fighters changing places at once get more pathfinding a step (docs/design/big-battles.md); a colony keeps its budget.
    const bool bigBattle = things_->registry().view<const Fighter>().size() >= Pathfinder::kCrowdFighters;
    { SimLap lap(profile_, "pathfinder"); pathfinder_.update(bigBattle ? pathfinder_.crowdBudget(settings_.pathBudget) : settings_.pathBudget); }  // paths asked for this step are ready next step at the earliest
    { SimLap lap(profile_, "rooms"); rooms_->noteBedOwners(); rooms_->update(); rooms_->settleRoofs(); }  // later rooms are roofed by pawns
    if (time_.steps % 60 == 0) {
        construction_->respawnGeysers();  // a steam geyser comes back where a geothermal plan or generator is gone
    }
    { SimLap lap(profile_, "roofCollapse"); roofCollapse_->step(rng_); }  // roofs and floors that lost their holders fall
    if (cityDamage_) {
        SimLap lap(profile_, "cityDamage");
        cityDamage_->step(time_.steps, time_.seconds, roofCollapse_->numbers(), rng_);  // the city's houses come down (city-breaking.md)
    }
    { SimLap lap(profile_, "pitchedRoofs"); pitchedRoofs_->step(time_.steps); }  // slanted roofs: collapse at 51%, gaps planned again
    construction_->stepDeferred();  // plans upstairs waiting for their floor (pre-made blueprints)
    { SimLap lap(profile_, "glassHouses"); glassHouses_->step(time_.steps); }  // glass houses: seals, roofs, irrigation (glass-houses.md)
    dropLostDecks();
    { SimLap lap(profile_, "roads"); stepRoads(firstEvent); }  // blasts crater roads, relaid cells, scorch fades
    if (calendar) {
        { SimLap lap(profile_, "oil"); oil_->step(time_.seconds); }  // before power: the gas plant's output is what it burnt
        SimLap lap(profile_, "power");
        power_->step(time_);
    }
    { SimLap lap(profile_, "lights"); lights_->update(); }
    if (calendar) {
        { SimLap lap(profile_, "filth"); filth_->step(time_.seconds); }
        { SimLap lap(profile_, "grime"); grime_->step(time_.seconds, events_, weather_->effects().rainRate); }
        { SimLap lap(profile_, "baseWear"); baseWear_->step(time_.seconds, weather_->effects().rainRate, temperature_->outdoor()); }
        { SimLap lap(profile_, "roomStats"); roomStats_->step(time_.seconds); }
        { SimLap lap(profile_, "temperature"); temperature_->step(time_.seconds); }
        // From the weather as it is now, not left over from the last step: a loaded game has not had a last step.
        spoilage_->setOutdoorFactor(weather_->deteriorationFactor());  // not saved: the weather says it, also on the first step after a load
        { SimLap lap(profile_, "spoilage"); spoilage_->step(time_.seconds); }
        if (time_.seconds % kBillUpkeepSeconds == 0) {
            jobs_->bills().step();
            crafting_->step();
            repair_->step();
        }
        {
            SimLap lap(profile_, "departments");
            departments_->step();
            jobTitles_->step();
            if (stock_->step()) {
                Event changed;
                changed.type = EventType::DesignationsChanged;
                events_.push_back(std::move(changed));
            }
        }
        time_.seconds += 1;
    }
    time_.steps += 1;
    if (calendar) {
        { SimLap lap(profile_, "weather"); weather_->step(time_.seconds); }
        if (time_.seconds % kSecondsPerDay == 0) {
            jobs_->skillsNewDay();
        }
        // The plants of the hour that just ended grow a slice at a time over the next hour's first minute (G3).
        const int64_t intoHour = time_.seconds % kSecondsPerHour;
        if (time_.seconds >= kSecondsPerHour && intoHour < kSimPlantSlices) {
            SimLap lap(profile_, "hourly");
            plants_->growHourSlice(static_cast<int>(((time_.seconds - intoHour - 1) % kSecondsPerDay) / kSecondsPerHour), static_cast<int>(intoHour),
                                   static_cast<int>(kSimPlantSlices), (time_.seconds - intoHour) / kSecondsPerHour);
        }
        if (time_.seconds % kSecondsPerHour == 0) {
            SimLap lap(profile_, "hourly");
            if (!godMode_.on) {  // no frost or heat takes a crop in god mode
                farming_->growHour(time_.seconds);
            }
            filth_->fadeHour(weather_->effects().rainRate);
            pruneDesignations();
        }
        if (!travel_->skipping()) {
            { SimLap lap(profile_, "narrator"); narrator_->step(); }  // after the clock: incidents come on the narrator's checks (T1)
            { SimLap lap(profile_, "disasters"); disasters_->step(); }  // T3: conditions end, work and strike (held while skipping, like the narrator)
        }
    }
    settleWrecks();
    creditKills();
    simTownBeasts(*things_, *defs_, towns_.get(), *fighters_, *trade_, events_);
    townsHurt(firstEvent);
    for (const Event& event : events_) {  // her talents count for a moment after killing an enemy
        if (event.type == EventType::PawnDied && event.target != kNoEntity && talents_->state(event.target) != nullptr &&
            killSideOf(event.thing) == KillSide::Enemy) {
            talents_->noteKill(event.target);
        }
    }
    talents_->step();
    allies_->settle(events_);  // how those who came to help were treated
    glassHouses_->noteEvents(events_, firstEvent);  // broken glass house panes call the builders (glass-houses.md)
    travel_->afterStep();
    narrator_->postpone(travel_->takeHold());  // a skip that ended (here or by a command) held the narrator back
    { SimLap lap(profile_, "sites"); sites_->step(); }
    { SimLap lap(profile_, "otherMaps"); stepOtherMaps(); stepPassages(); }  // W5: in step with the colony's clock
    { SimLap lap(profile_, "party"); stepParty(); }
    if (joined()) {
        SimLap lap(profile_, "joined");
        stepJoined();
    }
    if (!shuttleTrips_.empty()) {
        stepShuttleTrips();  // trips by flying machine between maps (outland.md step 3)
    }
    stepMountCalls();  // the player's own mounts, on whatever map (mount-calls.md)
    stepHomeReturn();
    watchSavePoints();
    stepFastTravel();  // where the player's character has been, and whether it fights (fast-travel.md)
    personaHears();
    letters_->step(events_, firstEvent);  // last: it reads all the step's events
    stepHitStop();
    if (eventsHeld > 0) {
        events_.erase(events_.begin() + static_cast<std::ptrdiff_t>(eventsBefore), events_.begin() + static_cast<std::ptrdiff_t>(eventsBefore + eventsHeld));
    }
    if (timeStop_.asked) {
        openTimeStop();
    }
    squads_->dropGone();
    mounds_->dropGone();
    trade_->dropGone();
    health_->settlePending();  // a game saved now would walk its first step with these
    refreshAllies();  // the same: the next step's commands and jobs ask who is a friend before it is worked out again
    refreshTerrainDress();
    if (calendar && settings_.checkpointEvery > 0 && time_.seconds % settings_.checkpointEvery == 0) {
        checkpoints_.push_back(Checkpoint{time_.ran(), stateHash()});
    }
}

// The open air's temperature is E1's: the biome's season, the hour and a slow random drift.
float Sim::outdoorTemperature() const {
    return outdoorOverride_ ? *outdoorOverride_ : outdoorTemperatureAt(time_.seconds);
}

float Sim::outdoorTemperatureAt(int64_t gameSeconds) const {
    return static_cast<float>(weather_->temperatureAt(gameSeconds));
}

void Sim::setOutdoorOverride(std::optional<float> celsius) {
    outdoorOverride_ = celsius;
    temperature_->setOutdoor(outdoorTemperature());
    temperature_->setGround(groundTemperature());
}

// RimWorld dresses raiders and visitors for the weather they walk into: until the coldest hour of the next two days is safe,
// a warm coat, a hat and trousers of cloth where it wears nothing as warm. Armour stays on.
void Sim::dressForCold(Entity pawn) {
    if (pawn == kNoEntity) {
        return;
    }
    if (const Colonist* who = things_->registry().try_get<Colonist>(pawn);
        who != nullptr && std::any_of(who->traits.begin(), who->traits.end(), [](const TraitRecord& trait) { return trait.def == "Nudist"; })) {
        return;
    }
    float coldest = outdoorTemperature();
    if (!outdoorOverride_) {
        for (int64_t hour = 1; hour <= 48; ++hour) {
            coldest = std::min(coldest, outdoorTemperatureAt(time_.seconds + hour * kSecondsPerHour));
        }
    }
    entt::registry& reg = things_->registry();
    const DefId cloth = defs_->idOf("Things", "Cloth");
    for (const char* piece : {"Apparel_Tuque", "Apparel_Parka", "Apparel_Pants"}) {
        float min = 0.0f;
        float max = 0.0f;
        const DefId def = defs_->idOf("Things", piece);
        if (!def.valid() || !cloth.valid() || !reg.all_of<Position>(pawn) || !temperature_->safeRange(pawn, min, max) ||
            coldest >= min) {
            continue;
        }
        const Entity item = apparel_->make(def, cloth, -1, cellOf(reg.get<Position>(pawn)));
        if (item == kNoEntity) {
            continue;
        }
        // It takes the place of something thinner, but not of something as warm.
        bool clash = false;
        std::vector<Entity> thinner;
        const float warmth = apparel_->stats().insulationCold(reg, item);
        if (const Gear* gear = reg.try_get<Gear>(pawn)) {
            for (const Entity worn : gear->apparel) {
                if (apparel_->conflicts(item, worn)) {
                    clash = clash || apparel_->stats().insulationCold(reg, worn) >= warmth;
                    thinner.push_back(worn);
                }
            }
        }
        for (size_t i = 0; i < thinner.size() && !clash; ++i) {
            combat_->unequip(pawn, thinner[i]);
            things_->destroy(thinner[i]);
        }
        if (clash || !combat_->equip(pawn, item)) {
            things_->destroy(item);
        }
    }
}

float Sim::groundTemperature() const {
    return outdoorOverride_ ? *outdoorOverride_ : static_cast<float>(weather_->yearMeanTemperature());
}

// Marks whose rock or plant is gone (it died of old age): taken off, so they don't pile up.
void Sim::pruneDesignations() {
    std::vector<int> stale;
    for (const auto& [index, kind] : designations_->all()) {
        const CellPos c = designations_->cellOf(index);
        // Each mark by what it works on (a window mark used to be dropped within the hour for having no plant).
        bool gone = false;
        switch (kind) {
            case DesignationKind::Mine: gone = !mineables_->has(c); break;
            case DesignationKind::CutPlant:
            case DesignationKind::HarvestPlant: gone = !plants_->has(c); break;
            case DesignationKind::RemoveFloor: gone = !floors_->at(c).valid(); break;
            case DesignationKind::AddWindow: gone = !windows_->whyNotMark(c, *construction_).empty(); break;
            case DesignationKind::RemoveWindow: gone = !windows_->whyNotRemove(c).empty(); break;
            case DesignationKind::RemoveCeiling: gone = upperFloors_->ceilingToRemove(c.x, c.y) == 0; break;
            case DesignationKind::None: break;
        }
        if (gone) {
            stale.push_back(index);
        }
    }
    for (const int index : stale) {
        designations_->set(designations_->cellOf(index), DesignationKind::None);
    }
    if (!stale.empty()) {
        Event changed;
        changed.type = EventType::DesignationsChanged;
        events_.push_back(std::move(changed));
    }
}

// How much of a thing the colony's first quest asks for there is (docs/design/story.md).
int Sim::homeCount(const std::string& what) const {
    const entt::registry& reg = things_->registry();
    if (what == "People") {
        // The colony's own, wherever they are: at home, on the road, on another map.
        const auto count = [](const Sim& map) {
            int people = 0;
            const entt::registry& there = map.things_->registry();
            for (const auto [pawn, person, health] : there.view<const Colonist, const Health>(entt::exclude<AwayPawn, Prisoner, Slave, HouseGuest, QuestGuest>).each()) {
                (void)person;
                people += !health.dead && map.fighters_->factionOf(pawn) == kPlayerFaction ? 1 : 0;
            }
            return people;
        };
        int all = count(*this);
        for (const OtherMap& map : otherMaps_) {
            all += count(*map.sim);
        }
        return all;
    }
    if (what == "Crops") {
        // Growing cells with something in them that feeds people.
        int growing = 0;
        for (const GrowingZone& zone : farming_->zones()) {
            const DefId food = zone.crop.valid() ? defs_->idOf("Things", defs_->get(zone.crop).text("plant.harvestedThingDef")) : DefId{};
            if (!food.valid() || defs_->get(food).number("stats.nutrition", 0.0) <= 0.0) {
                continue;
            }
            growing += static_cast<int>(std::count_if(zone.cells.begin(), zone.cells.end(), [&](CellPos c) { return plants_->has(c) && plants_->defAt(c) == zone.crop; }));
        }
        return growing;
    }
    if (what == "Bedrooms") {
        // Sleeping places in bedrooms: rooms of their own, shut in and roofed all over.
        int places = 0;
        for (const auto [building, thing, foot] : reg.view<const Thing, const Footprint>().each()) {
            if (!thing.def.valid() || reg.any_of<Unowned, ConstructionSite>(building) || !defs_->get(thing.def).flag("building.bed")) {
                continue;
            }
            const CellRect rect = foot.rect();
            const RoomId id = rooms_->roomAtLast(CellPos{rect.minX, rect.minY, rect.level});
            if (id != kNoRoom && rooms_->room(id).role == RoomRole::Bedroom && !rooms_->room(id).outdoors()) {
                places += std::max(1, static_cast<int>(defs_->get(thing.def).integer("building.sleepingSlots", 1)));
            }
        }
        return places;
    }
    if (what == "Storage") {
        // Cells to store things in that have a roof over them: stockpiles, and the shelves and racks outside them.
        std::set<int> cells;
        const auto add = [&](CellPos c) {
            if (map_.roof(c) != Roof::None) {
                cells.insert(map_.index(c));
            }
        };
        for (const StockpileZone& zone : zones_->stockpiles()) {
            std::for_each(zone.cells.begin(), zone.cells.end(), add);
        }
        for (const Entity shelf : jobs_->storageBuildings()) {
            if (reg.any_of<Unowned, ConstructionSite>(shelf)) {
                continue;
            }
            const CellRect rect = reg.get<Footprint>(shelf).rect();
            for (int y = rect.minY; y < rect.minY + rect.sizeY; ++y) {
                for (int x = rect.minX; x < rect.minX + rect.sizeX; ++x) {
                    add(CellPos{x, y, rect.level});
                }
            }
        }
        return static_cast<int>(cells.size());
    }
    return 0;
}

int Sim::mainLevel() const {
    const auto levelOn = [](const Sim& sim) {
        for (const auto [pawn, colonist] : sim.things_->registry().view<const Colonist>().each()) {
            if (colonist.protagonist) {
                return sim.talents_->level(pawn);
            }
        }
        return 0;
    };
    int level = levelOn(*this);
    for (const OtherMap& map : otherMaps_) {
        level = std::max(level, levelOn(*map.sim));
    }
    return std::max(1, level);
}

namespace {

// Numbers of NarratorRules `pace` that the Sim itself needs.
float simPace(const DefDatabase& defs, const char* key, float usual) {
    const Def* rules = defs.find("Rules", "NarratorRules");
    return rules != nullptr ? static_cast<float>(rules->number((std::string("pace.") + key).c_str(), usual)) : usual;
}

int64_t simPaceSeconds(const DefDatabase& defs, const char* key, float usualHours) {
    return static_cast<int64_t>(simPace(defs, key, usualHours) * static_cast<float>(kSecondsPerHour));
}

bool simHasRaidToCome(const Quest& quest) {
    return quest.state == QuestState::Active && quest.errand.seed == 0 && quest.launchAt > 0 && !quest.launched;
}

}  // namespace

int Sim::homeTile() const {
    return world_ != nullptr ? world_->startTile() : -1;
}

bool Sim::homeAttacked() const {
    const auto& squads = raids_->state().squads;
    return std::any_of(squads.begin(), squads.end(), [&](const Squad& s) { return !s.standDown && !fighters_->alliedWithPlayer(s.side); });
}

// Only what is after the colony now: a machine asleep or at its post, a mound's calm insects and what lies in wait hold nothing.
bool Sim::homeFought() const {
    const entt::registry& reg = things_->registry();
    for (const auto [e, animal, pos] : reg.view<const Animal, const Position>().each()) {
        (void)pos;
        if (animal.temper == AnimalTemper::Manhunter && killSideOf(e) == KillSide::Enemy && !health_->incapacitated(e)) {
            return true;
        }
    }
    for (const auto [e, fighter, pos] : reg.view<const Fighter, const Position>(entt::exclude<Animal, Lurker>).each()) {
        (void)pos;
        if (fighter.squad != 0 || fighter.mode == FightMode::Flee || killSideOf(e) != KillSide::Enemy || clusterAsleep(reg, e) ||
            health_->incapacitated(e)) {
            continue;  // a raid's people are homeAttacked's
        }
        if (reg.all_of<Hunter>(e) || (fighter.advances && fighter.hasGoal) ||
            std::any_of(fighter.known.begin(), fighter.known.end(), [this](const KnownEnemy& k) { return killSideOf(k.pawn) == KillSide::Friendly; })) {
            return true;
        }
    }
    return false;
}

bool Sim::mainAway() const {
    const entt::registry& reg = things_->registry();
    for (const auto [pawn, person] : reg.view<const Colonist>().each()) {
        if (person.protagonist && !things_->spawned(pawn)) {
            const auto& walking = caravans_->caravans();
            const bool caravan = std::any_of(walking.begin(), walking.end(), [&](const Caravan& c) {
                return std::any_of(c.members.begin(), c.members.end(), [&](const CaravanWalker& w) { return w.pawn == pawn; });
            });
            return caravan || std::any_of(shuttleTrips_.begin(), shuttleTrips_.end(), [&](const ShuttleTrip& t) {
                return std::find(t.pawns.begin(), t.pawns.end(), pawn) != t.pawns.end();
            });
        }
    }
    for (const OtherMap& map : otherMaps_) {
        const entt::registry& there = map.sim->things_->registry();
        for (const auto [pawn, person] : there.view<const Colonist>().each()) {
            const Health* health = person.protagonist ? there.try_get<Health>(pawn) : nullptr;
            if (health != nullptr && !health->dead) {
                return true;
            }
        }
    }
    return false;
}

bool Sim::questPlace(const Quest& quest, int& tile, float& x, float& y, float& radius) const {
    if (quest.state != QuestState::Active) {
        return false;
    }
    x = y = radius = 0.0f;
    if (quest.errand.seed != 0) {
        tile = quest.errand.town;
        if (quest.errand.placeKey.empty()) {
            return tile >= 0;
        }
        const std::optional<SiteStatus> site = siteByKey(quest.errand.placeKey);
        if (!site) {
            return tile >= 0;
        }
        tile = site->tile;
        x = site->x;
        y = site->y;
        radius = site->radiusM;
        return true;
    }
    StorySiteState site;
    std::string label;
    if (!quests_->storySite(quest, site, label)) {
        return false;
    }
    tile = site.home ? homeTile() : site.tile;
    x = site.x;
    y = site.y;
    radius = site.radius;
    return true;
}

bool Sim::atQuestPlace(const Quest& quest) const {
    int tile = -1;
    float x = 0.0f;
    float y = 0.0f;
    float radius = 0.0f;
    if (!questPlace(quest, tile, x, y, radius)) {
        return false;
    }
    const bool home = tile == homeTile();
    const Sim* there = home ? this : otherMap(tile);
    if (there == nullptr || (home && radius <= 0.0f)) {
        return false;
    }
    const float near = radius + simPace(*defs_, "questNear", 15.0f);
    const entt::registry& reg = there->things_->registry();
    for (const auto [pawn, person, pos] : reg.view<const Colonist, const Position>(entt::exclude<HouseGuest, Prisoner>).each()) {
        (void)person;
        if (there->fighters_->factionOf(pawn) == kPlayerFaction && !there->health_->incapacitated(pawn) &&
            (!home || std::hypot(pos.x - x, pos.y - y) <= near)) {
            return true;
        }
    }
    return false;
}

bool Sim::questHolds(const Quest& quest) const {
    if (quest.state != QuestState::Active || quest.startedAt <= 0 ||
        time_.seconds - quest.startedAt >= simPaceSeconds(*defs_, "questHoldHours", 36.0f)) {
        return false;  // however long somebody camps at a place, the world does not wait for ever
    }
    if (!quest.committed && time_.seconds - quest.seenAt >= simPaceSeconds(*defs_, "questLeftHours", 1.0f)) {
        return false;
    }
    int tile = -1;
    float x = 0.0f;
    float y = 0.0f;
    float radius = 0.0f;
    return questPlace(quest, tile, x, y, radius);
}

// A quest with a place begins when somebody of the colony gets there, unless the colony is under attack just then.
void Sim::stepQuestPlaces() {
    const bool attacked = homeAttacked();
    for (Quest& quest : quests_->state().quests) {
        if (quest.state != QuestState::Active) {
            continue;
        }
        const int64_t over = simPaceSeconds(*defs_, "questHoldHours", 36.0f) + simPaceSeconds(*defs_, "questRestHours", 24.0f);
        if (quest.startedAt > 0 && time_.seconds - quest.startedAt >= over) {
            quest.startedAt = 0;
            quest.committed = false;
        }
        if ((quest.startedAt > 0 || !attacked) && atQuestPlace(quest)) {
            if (quest.startedAt <= 0) {
                arriveAt(quest);
            }
            quest.seenAt = time_.seconds;
            quest.startedAt = quest.startedAt > 0 ? quest.startedAt : time_.seconds;
        }
    }
}

bool Sim::underWay(std::string* why) const {
    const auto because = [&](std::string text) {
        if (why != nullptr) {
            *why = std::move(text);
        }
        return true;
    };
    if (homeAttacked()) {
        return because("enemies are at the colony");
    }
    if (narrator_->fightHolds()) {
        return because("the colony is fighting something off");
    }
    if (mainAway()) {
        return because("the main character is away");
    }
    for (const Quest& quest : quests_->state().quests) {
        if (questHolds(quest)) {
            return because("a quest is under way");
        }
    }
    return false;
}

bool Sim::gatheringHolds(std::string* why) const {
    if (!gatherings_->holds()) {
        return false;
    }
    if (why != nullptr) {
        *why = "the colony is at the table";
    }
    return true;
}

bool Sim::homeBusy(std::string* why) const {
    if (underWay(why) || gatheringHolds(why)) {
        return true;
    }
    if (narrator_->eventFresh() && why != nullptr) {
        *why = "something has only just happened";
    }
    return narrator_->eventFresh();
}

bool Sim::eventsHeld(std::string* why) const {
    if (underWay(why) || gatheringHolds(why)) {
        return true;
    }
    if (raids_->raidDue(static_cast<int64_t>(simPaceSeconds(*defs_, "raidDueHours", 6.0f)))) {
        if (why != nullptr) {
            *why = "an attack is on its way";
        }
        return true;
    }
    const auto& quests = quests_->state().quests;
    const bool soon = std::any_of(quests.begin(), quests.end(), [&](const Quest& q) {
        return simHasRaidToCome(q) && q.launchAt - time_.seconds < simPaceSeconds(*defs_, "raidDueHours", 6.0f);
    });
    if (soon && why != nullptr) {
        *why = "a quest's raid is on its way";
    }
    return soon;
}

bool Sim::canStart(const Quest& quest, std::string& why) const {
    int tile = -1;
    float x = 0.0f;
    float y = 0.0f;
    float radius = 0.0f;
    why.clear();
    if (questHolds(quest) && quest.committed) {
        return false;  // it is
    }
    if (simHasRaidToCome(quest) && quests_->village(quest.kind) == nullptr) {
        if (quest.launchAt <= time_.seconds) {
            return false;
        }
    } else if (!questPlace(quest, tile, x, y, radius)) {
        return false;
    }
    if (homeAttacked()) {
        why = "Not while the colony is under attack.";
        return false;
    }
    for (const Quest& other : quests_->state().quests) {
        if (other.id != quest.id && questHolds(other)) {
            why = "Another quest is under way.";
            return false;
        }
    }
    return true;
}

bool Sim::startQuest(uint32_t id, std::string& error) {
    for (Quest& quest : quests_->state().quests) {
        if (quest.id != id || quest.state != QuestState::Active) {
            continue;
        }
        if (!canStart(quest, error)) {
            if (error.empty()) {
                error = "that quest needs no starting";
            }
            return false;
        }
        if (simHasRaidToCome(quest) && quests_->village(quest.kind) == nullptr) {
            quest.deadline -= quest.launchAt - time_.seconds;
            quest.launchAt = time_.seconds;
            return true;
        }
        quest.startedAt = time_.seconds;
        quest.seenAt = time_.seconds;
        quest.committed = true;
        return true;
    }
    error = "that quest is not under way";
    return false;
}

void Sim::shareStory(const Sim& home) {
    const QuestSystem* story = home.quests_.get();
    talents_->setStoryGate([story](const std::string& chapter) { return story->storyDone(chapter); }, [story] { return story->hasStory(); });
    sites_->setUseGate([story](const std::string& site, const std::string& use) { return story->whyNotUse(site, use); });
    trade_->setChiefWanted([&home](const std::string& faction) { return home.chiefMissing(faction); });
    jobs_->setUsable(
        [this, story](Entity pawn, Entity thing, std::string& label, std::string& error) {
            if (headToTake(*story, thing)) {
                label = "take the head";
                return true;
            }
            if (storyUsable(*story, pawn, thing, label, error)) {
                return true;
            }
            return sites_->usable(pawn, thing, label, error);
        },
        [this, story](Entity pawn, Entity thing, std::string& error) {
            if (headToTake(*story, thing)) {
                health_->takeHead(thing);
                things_->registry().get<StoryChief>(thing).headTaken = true;  // the story sees it at its next look
                return true;
            }
            if (things_->registry().all_of<StoryPerson>(thing)) {
                return storyUse(*story, pawn, thing, error);
            }
            return sites_->use(pawn, thing, error);
        });
}

bool Sim::headToTake(const QuestSystem& story, Entity thing) const {
    const entt::registry& reg = things_->registry();
    const StoryChief* chief = reg.valid(thing) ? reg.try_get<StoryChief>(thing) : nullptr;
    const Health* health = chief != nullptr ? reg.try_get<Health>(thing) : nullptr;
    return health != nullptr && health->dead && !chief->headTaken && things_->spawned(thing) && story.headWanted(chief->faction);
}

// ---- The story's village (docs/design/story.md "A village that comes up") ----

int Sim::makeVillage(const StoryVillage& village, int minHops, int maxHops) {
    if (world_ == nullptr || world_->empty() || defs_->find("Factions", village.faction) == nullptr) {
        return -1;
    }
    // Near enough to get to in time, on a tile nobody has been to and nothing stands on: nobody can have seen that it was empty.
    const int home = world_->startTile();
    const auto& asked = sites_->state().asked;
    const std::vector<SleepingMap>& slept = sleepingMaps();
    std::vector<int> hops(static_cast<size_t>(world_->tileCount()), -1);
    std::vector<int> queue{home};
    hops[static_cast<size_t>(home)] = 0;
    const bool onWorld = village.preferX >= 0 && village.preferY >= 0 && village.preferX < world_->width() && village.preferY < world_->height();
    // Our own world keeps a tile for it (HomeAtlas.json, "reserved"); `prefer` serves the older ones.
    const int kept = world_->reservedTile("lizard village");
    const int preferred = kept >= 0 ? kept : onWorld ? world_->index(village.preferX, village.preferY) : -1;
    int best = -1;
    uint64_t bestRank = 0;
    for (size_t i = 0; i < queue.size(); ++i) {
        const int at = queue[i];
        const int n = hops[static_cast<size_t>(at)];
        const WorldTile& tile = world_->tile(at);
        if (n >= std::max(1, minHops) && world_->canVisit(at) && tile.settlement == kNoSettlement && tile.hilliness < Hilliness::Mountainous && otherMap(at) == nullptr &&
            std::none_of(slept.begin(), slept.end(), [at](const SleepingMap& m) { return m.tile == at; }) && world_->nearSettlement(at) < 0 && std::none_of(asked.begin(), asked.end(), [&](const SitePromise& p) { return p.tile == at; }) &&
            !caravans_->findPath(home, at, 0).empty()) {
            // The nearest ring that has one; within the wanted rings any of them, by the game's seed.
            const uint64_t ring = at == preferred && n <= maxHops ? 0 : n <= maxHops ? 1 : static_cast<uint64_t>(n);
            const uint64_t rank = (ring << 48) | (splitMix64(settings_.seed ^ 0x76696C6C616765ULL ^ (static_cast<uint64_t>(at) << 20)) >> 16);
            if (best < 0 || rank < bestRank) {
                best = at;
                bestRank = rank;
            }
        }
        if (n >= maxHops + 6 || (best >= 0 && n > maxHops)) {
            continue;
        }
        for (int d = 0; d < 8; ++d) {
            const int next = world_->neighbour(at, d);
            if (next >= 0 && hops[static_cast<size_t>(next)] < 0) {
                hops[static_cast<size_t>(next)] = n + 1;
                queue.push_back(next);
            }
        }
    }
    if (best >= 0) {
        StoryVillage made = village;
        made.tile = best;
        settleVillage(made);
    }
    return best;
}

void Sim::settleVillage(const StoryVillage& village) {
    if (world_ == nullptr || village.tile < 0) {
        return;
    }
    world_->addSettlement(village.tile, village.faction, village.name);
    for (OtherMap& map : otherMaps_) {
        if (map.sim->world_ != nullptr) {
            map.sim->world_->addSettlement(village.tile, village.faction, village.name);
        }
    }
}

bool Sim::atVillage(int tile) const {
    const Sim* there = tile >= 0 ? otherMap(tile) : nullptr;
    if (there == nullptr) {
        return false;
    }
    for (const auto [pawn, person, pos] : there->things_->registry().view<const Colonist, const Position>().each()) {
        (void)person;
        (void)pos;
        if (there->fighters_->factionOf(pawn) == kPlayerFaction && !there->health_->incapacitated(pawn)) {
            return true;
        }
    }
    return false;
}

StoryChiefState Sim::chiefOf(const StoryVillage& village) {
    StoryChiefState out;
    std::vector<Sim*> maps{this};
    for (OtherMap& map : otherMaps_) {
        maps.push_back(map.sim.get());
    }
    for (Sim* map : maps) {
        const entt::registry& reg = map->things_->registry();
        for (const auto [pawn, chief, health] : reg.view<const StoryChief, const Health>(entt::exclude<AwayPawn>).each()) {
            if (chief.faction != village.faction) {
                continue;
            }
            const bool away = map != this && !atVillage(map->settings_.world.startTile);
            out.known = true;
            out.dead = out.dead || health.dead;
            out.headTaken = out.headTaken || chief.headTaken;
            out.lost = out.lost || (health.dead && (away || map->health_->gibbed(pawn)));
        }
    }
    // Nobody left of them where somebody of ours is looking: got away before, and home again.
    Sim* there = !out.known && !village.chiefDead && atVillage(village.tile) ? otherMap(village.tile) : nullptr;
    if (there != nullptr) {
        const Def* faction = defs_->find("Factions", village.faction);
        const std::string kind = faction != nullptr ? faction->text("chief.kind") : std::string();
        Entity back = kNoEntity;
        for (const Visit& v : there->trade_->state().visits) {
            if (v.kind == VisitKind::Settlement && v.faction == village.faction && back == kNoEntity) {
                std::string error;
                back = there->trade_->addSettlementMember(v.id, true, v.spot, error, kind);
                break;
            }
        }
        out.known = back != kNoEntity;
        out.gone = back == kNoEntity;
    }
    out.gone = out.gone || (!out.known && village.tile >= 0 && settlementRazed(village.tile));
    return out;
}

bool Sim::chiefMissing(const std::string& faction) const {
    if (!quests_->chiefAlive(faction)) {
        return false;
    }
    const auto here = [&](const Sim& map) {
        for (const auto [pawn, chief] : map.things_->registry().view<const StoryChief>().each()) {
            (void)pawn;
            if (chief.faction == faction) {
                return true;
            }
        }
        return false;
    };
    return !here(*this) && std::none_of(otherMaps_.begin(), otherMaps_.end(), [&](const OtherMap& map) { return here(*map.sim); });
}

bool Sim::enemyNear(Entity pawn, float metres, bool sameFloor) const {
    const entt::registry& reg = things_->registry();
    const Position at = reg.get<Position>(pawn);
    for (const auto [other, fighter, pos] : reg.view<const Fighter, const Position>().each()) {
        (void)fighter;
        const FactionId side = fighters_->factionOf(other);
        if (side != kPlayerFaction && side != kWildFaction && !fighters_->alliedWithPlayer(side) && !reg.any_of<Visitor, Prisoner>(other) &&
            !health_->incapacitated(other) && (!sameFloor || pos.level == at.level) && std::hypot(pos.x - at.x, pos.y - at.y) <= metres) {
            return true;
        }
    }
    return false;
}

bool Sim::startScene(uint32_t quest, std::string& error) {
    std::string label;
    const Quest* asked = quests_->find(quest);
    if (asked == nullptr || quests_->sceneOf(*asked, label).empty()) {
        error = "nobody is waiting for an answer";
        return false;
    }
    std::vector<Sim*> maps{this};
    for (OtherMap& map : otherMaps_) {
        maps.push_back(map.sim.get());
    }
    for (Sim* map : maps) {
        for (const auto [pawn, person, pos] : map->things_->registry().view<const Colonist, const Position>().each()) {
            if (!person.protagonist) {
                continue;
            }
            if (map->health_->incapacitated(pawn)) {
                error = "you are in no state for it";
                return false;
            }
            if (map->enemyNear(pawn, 60.0f)) {
                error = "not with enemies this close";
                return false;
            }
            if (const Def* film = defs_->find("Scenes", quests_->sceneOf(*asked, label)); film != nullptr && hasTalk(*film)) {
                std::string taken;
                Event told;
                if (!map->startTalkHere(film->defName(), pawn, {}, told, error, true) || !quests_->takeCall(quest, taken, error)) {
                    return false;
                }
                events_.push_back(std::move(told));
                return true;
            }
            Event e;
            e.type = EventType::StoryScene;
            e.thing = pawn;
            e.cell = cellOf(pos);
            std::string scene;
            if (!quests_->takeCall(quest, scene, error)) {
                return false;
            }
            e.def = defs_->idOf("Scenes", scene);
            e.message = scene;
            events_.push_back(std::move(e));  // with the colony's, wherever she is: another map clears its own when it steps, after this
            return true;
        }
    }
    error = "you are on the road: wait until you have arrived";
    return false;
}

void Sim::shareThreat(const Sim& home) {
    home_ = &home;
    raids_->setLevel([&home] { return home.mainLevel(); });
    raids_->setThreatTuning([&home](const char* key, float usual) { return home.quests_->tuned(key, usual); });
}

void Sim::writeQuests(Snapshot& out) const {
    out.quests.clear();
    for (const Quest& quest : quests_->state().quests) {
        QuestView view;
        view.id = quest.id;
        view.kind = quest.kind;
        const Def* questDef = defs_->find("Quests", quest.kind);
        view.label = questDef != nullptr ? questDef->label() : quest.kind;
        view.state = static_cast<uint8_t>(quest.state);
        view.expiresAt = quest.expiresAt;
        view.deadline = quest.deadline;
        view.people = quest.count;
        view.points = quest.points;
        if (const QuestRules::Effort* effort = quests_->effortOf(quest)) {
            view.effort = quest.effort;
            view.effortName = effort->label;
            view.xp = quests_->xpOf(quest);
        }
        QuestSystem::Advice advice = quests_->adviceOf(quest);
        view.effortWho = std::move(advice.who);
        view.partyLeast = advice.least;
        view.partyMost = advice.most;
        view.advice = std::move(advice.text);
        for (const Quest::Reward& reward : quest.rewards) {
            const int n = static_cast<int>(std::lround(static_cast<float>(reward.count) * quest.errand.payFactor));
            if (n > 0) {
                view.rewards.emplace_back(reward.thing, n);
            }
        }
        view.main = quests_->isMain(quest);
        view.started = questHolds(quest);
        view.canStart = canStart(quest, view.startWhy);
        if (questDef != nullptr && questDef->text("questType") == TravellerSystem::kQuestType) {
            view.label = quests_->titleOf(quest);
            view.text = quests_->offerText(quest);
            const Def* side = defs_->find("Factions", quest.faction);
            view.giver = side != nullptr ? side->label() : quest.faction;
            view.goodwill = static_cast<int>(std::lround(questDef->number("goodwill", 0.0)));
            for (TravellerSystem::Step& step : travellers_->steps(quest)) {
                view.steps.push_back(QuestView::Step{std::move(step.label), step.done, step.done ? 1 : 0, 1});
            }
            if (travellers_->place(quest, view.siteX, view.siteY, view.siteName)) {
                view.siteHome = true;
                view.siteRadius = 4.0f;
            }
        }
        if (quests_->isNewcomer(quest)) {
            view.newcomer = true;
            view.people = static_cast<int>(quest.people.size());
            view.label = quests_->titleOf(quest);
            view.text = quests_->offerText(quest);
            view.race = newcomers_->race(quest);
            view.voice = newcomers_->voice(quest);
            if (newcomers_->place(quest, view.siteX, view.siteY, view.siteName)) {
                view.siteHome = true;
                view.siteRadius = 4.0f;
            }
        }
        if (quest.errand.seed != 0) {
            view.errand = true;
            view.label = errands_->title(quest);
            view.text = errands_->offerText(quest);
            view.giver = errands_->giverName(quest);
            view.goodwill = static_cast<int>(std::lround(quest.errand.goodwill));
            view.now = errands_->nowText(quest);
            view.decideBy = quest.errand.decision.empty() ? 0 : quest.errand.decideBy;
            for (ErrandOption& option : errands_->options(quest)) {
                view.options.push_back(QuestView::Option{std::move(option.id), std::move(option.label), std::move(option.does), std::move(option.whyNot)});
            }
            for (size_t i = 0; i < quest.stepsDone.size(); ++i) {
                view.steps.push_back(QuestView::Step{errands_->stepLabel(quest, i), quest.stepsDone[i] != 0, quest.stepsHave[i],
                                                     errands_->stepNeed(quest, questDef != nullptr ? questDef->textAt("steps", i) : std::string())});
            }
            if (quest.state == QuestState::Active) {
                view.siteTile = quest.errand.town;
                view.siteName = quest.errand.town >= 0 ? placeName(quest.errand.town) : errands_->placeName(quest.errand.placeKey);
                if (const std::optional<SiteStatus> site = siteByKey(quest.errand.placeKey); site && !quest.errand.placeKey.empty()) {
                    view.siteTile = site->tile;
                }
            }
        }
        if (questDef != nullptr && questDef->flag("story")) {
            view.story = true;
            view.chapter = static_cast<int>(questDef->integer("chapter", 0));
            for (StoryStepView& step : quests_->storySteps(quest)) {
                view.steps.push_back(QuestView::Step{std::move(step.label), step.done, step.have, step.need});
            }
            view.scene = quests_->sceneOf(quest, view.sceneButton);
            for (StoryOption& option : quests_->storyOptions(quest, view.now)) {
                view.asksHere = option.here;
                view.options.push_back(QuestView::Option{std::move(option.id), std::move(option.label), std::move(option.does), std::move(option.whyNot)});
            }
            StorySiteState site;
            if (quests_->storySite(quest, site, view.siteName)) {
                view.siteTile = site.tile;
                view.sitePlaced = site.placed;
                view.siteHome = site.home && site.placed;
                view.siteX = site.x;
                view.siteY = site.y;
                view.siteRadius = site.radius;
            }
        }
        out.quests.push_back(std::move(view));
    }
    out.storyPlaces.clear();
    for (const QuestSystem::StoryPlace& place : quests_->storyPlaces()) {
        out.storyPlaces.push_back(StoryPlaceView{place.key, place.label, place.state.tile, place.state.home && place.state.placed,
                                                 place.state.entered, place.state.x, place.state.y, place.state.radius});
    }
    writePlaces(out.knownPlaces);
    out.storyLogs.clear();
    for (const FoundLog& log : quests_->state().logs) {
        out.storyLogs.push_back(StoryLogView{log.name, log.at, log.read});
    }
    out.questItems.clear();
    for (const QuestItem& item : quests_->state().items) {
        out.questItems.push_back(QuestItemView{item.name, item.at});
    }
    out.persona = PersonaView{};
    if (const Def* persona = quests_->personaDef()) {
        const PersonaState& state = quests_->state().persona;
        out.persona.def = persona->id();
        out.persona.since = state.since;
        for (const PersonaSaid& s : state.said) {
            out.persona.said.push_back(PersonaView::Said{s.id, s.at, s.heard});
            out.persona.unheard += s.heard ? 0 : 1;
        }
        out.persona.topics = quests_->personaTopics();
        out.persona.next = quests_->personaNext(out.persona.nextQuest);
    }
}

// What the ship's persona may have something to say about (docs/design/persona.md).
void Sim::personaHears() {
    if (quests_->personaDef() == nullptr) {
        return;
    }
    for (const Event& e : events_) {
        switch (e.type) {
            case EventType::RaidArrived: quests_->personaNews("raid"); break;
            case EventType::PawnDied:
                if (things_->registry().valid(e.thing) && things_->registry().all_of<Colonist>(e.thing) && fighters_->factionOf(e.thing) == kPlayerFaction) {
                    quests_->personaNews("death");
                }
                break;
            case EventType::SkyFallLanded:
            case EventType::ClusterWoke: quests_->personaNews("remnant"); break;
            case EventType::VisitArrived:
                if (e.amount > 0.5f) {  // a caravan or a ship, not somebody passing by
                    quests_->personaNews("trader");
                }
                break;
            case EventType::ResearchDone: quests_->personaNews("research"); break;
            case EventType::PrisonerEnslaved: quests_->personaNews("slave"); break;
            case EventType::PrisonerExecuted: quests_->personaNews("executed"); break;
            case EventType::StarshipChanged:
                if (e.message == "laid down") {
                    quests_->personaNews("keel");
                }
                break;
            default: break;
        }
    }
}

void Sim::writePlaces(std::vector<KnownPlaceView>& out) const {
    out.clear();
    if (settings_.world.visit) {
        return;  // the colony's snapshot has them all
    }
    const int home = world_ != nullptr ? world_->startTile() : -1;
    const auto standing = [](const Site& s) {
        return s.claimed ? KnownPlaceState::Claimed : s.cleared ? KnownPlaceState::Cleared : s.entered ? KnownPlaceState::Entered
                         : s.stocked ? KnownPlaceState::Found : KnownPlaceState::Heard;
    };
    const auto fill = [&](KnownPlaceView& v, const Site& s) {
        v.placed = true;
        v.x = static_cast<float>(s.rect.minX) + static_cast<float>(s.rect.sizeX) * 0.5f;
        v.y = static_cast<float>(s.rect.minY) + static_cast<float>(s.rect.sizeY) * 0.5f;
        v.radius = std::hypot(static_cast<float>(s.rect.sizeX), static_cast<float>(s.rect.sizeY)) * 0.5f;
        v.state = standing(s);
        v.canClaim = SiteSystem::whyNotClaim(s).empty();
    };
    const auto questOf = [&](const std::string& key) -> uint32_t {
        for (const Quest& q : quests_->state().quests) {
            if (q.state == QuestState::Active && q.errand.placeKey == key) {
                return q.id;
            }
        }
        return 0;
    };
    // Named by the story or a quest.
    for (const SitePromise& p : sites_->state().asked) {
        KnownPlaceView v;
        v.key = p.ask.key;
        v.name = quests_->storyPlaceName(p.ask.key);
        v.story = !v.name.empty();
        if (v.name.empty()) {
            v.name = errands_->placeName(p.ask.key);
        }
        const Def* kind = defs_->find("SiteKinds", p.ask.kind);
        if (v.name.empty()) {
            v.name = kind != nullptr ? kind->label() : p.ask.key;
        }
        v.kind = p.ask.kind;
        v.tile = p.tile;
        v.home = p.tile == home;
        v.quest = questOf(p.ask.key);
        const Sim* map = v.home ? this : otherMap(p.tile);
        for (const Site& s : map != nullptr ? map->sites_->sites() : sites_->sites()) {
            if (map != nullptr && s.key == p.ask.key) {
                fill(v, s);
            }
        }
        out.push_back(std::move(v));
    }
    // Come across.
    const auto found = [&](const Sim& map, int tile) {
        for (const Site& s : map.sites_->sites()) {
            if (!s.key.empty() || !s.stocked) {
                continue;
            }
            KnownPlaceView v;
            const Def* kind = SiteSystem::kindDef(*defs_, s.kind);
            v.name = kind != nullptr ? kind->label() : s.kind;
            v.kind = s.kind;
            v.tile = tile;
            v.home = tile == home;
            fill(v, s);
            out.push_back(std::move(v));
        }
    };
    found(*this, home);
    for (const OtherMap& m : otherMaps_) {
        found(*m.sim, m.tile);
    }
    // Towns a job is about.
    for (const Quest& q : quests_->state().quests) {
        if (q.state == QuestState::Active && q.errand.town >= 0) {
            KnownPlaceView v;
            v.name = placeName(q.errand.town);
            v.kind = "Town";
            v.tile = q.errand.town;
            v.quest = q.id;
            out.push_back(std::move(v));
        }
    }
}

void Sim::writeSnapshot(Snapshot& out) const {
    out.motions.clear();
    out.gameSeconds = time_.seconds;
    out.steps = time_.ran();
    writeTimeStop(out);
    out.dayMinutes = time_.dayMinutes;
    out.souls = melee_->soulsOn();
    out.mapWidth = map_.width();
    out.mapHeight = map_.height();
    out.things.clear();
    out.wireHands.clear();
    // Pawns the player's pawn is focused on: their HP bar (focus.md).
    std::vector<Entity> focusedByPlayer;
    for (const auto [pawn, melee] : things_->registry().view<const Melee>().each()) {
        if (melee.focusPlayer && melee.focus != kNoEntity) {
            focusedByPlayer.push_back(melee.focus);
        }
    }
    out.waypoints.clear();
    out.holes.clear();
    out.bills.clear();
    out.zones.clear();
    out.zoneCells.clear();
    out.animalZones.clear();
    out.growingZones.clear();
    out.growingZoneCells.clear();
    out.animalZoneCells.clear();
    out.looks.clear();
    out.wounds.clear();
    out.research.clear();
    out.attuned.clear();
    {
        const entt::registry& reg = things_->registry();
        std::vector<Entity> attuned(reg.view<Attunement>().begin(), reg.view<Attunement>().end());
        std::sort(attuned.begin(), attuned.end());
        for (const Entity pawn : attuned) {
            const Attunement& a = reg.get<Attunement>(pawn);
            out.attuned.push_back(AttunedView{pawn, a.level, a.strain, resonance_->strainLimit(pawn), a.focus, a.powers});
        }
    }
    viewBinders(out);
    out.talents.clear();
    // Everyone with talents, and a protagonist that hasn't earned anything yet (level 1, 0 XP).
    std::vector<Entity> talented;
    for (const auto& entry : talents_->states()) talented.push_back(entry.first);
    for (const Entity pawn : things_->registry().view<const Colonist>()) {
        if (talents_->state(pawn) == nullptr && talents_->eligible(pawn)) talented.push_back(pawn);
    }
    std::sort(talented.begin(), talented.end());
    for (const Entity pawn : talented) {
        TalentView view;
        view.pawn = pawn;
        const TalentState* state = talents_->state(pawn);
        view.xp = state != nullptr ? state->xp : 0;
        const int earned = talents_->pointsEarned(pawn);
        view.xpForNextPoint = earned < talents_->rules().maxPoints ? talents_->xpForPoints(earned + 1) : 0;
        view.pointsFree = talents_->pointsFree(pawn);
        view.level = earned + 1;
        view.maxLevel = talents_->rules().maxPoints + 1;
        view.xpForThisLevel = talents_->xpForPoints(earned);
        for (const TalentDef& talent : talents_->talents()) {
            if (const int rank = talents_->rank(pawn, talent.defName)) {
                view.ranks.push_back(TalentRankView{talent.def, rank});
            }
            if (talents_->storyLocked(talent)) {
                view.storyLocked.push_back(talent.def);
            }
        }
        for (const TalentDef& talent : talents_->talents()) {
            const int rank = talent.isMove ? talents_->rank(pawn, talent.defName) : 0;
            if (rank <= 0) {
                continue;
            }
            TalentMoveView move;
            move.talent = talent.def;
            move.rank = rank;
            move.activeFor = static_cast<float>(TalentMove::at(talent.move.seconds, rank));
            if (state != nullptr) {
                if (const auto now = state->moves.find(talent.defName); now != state->moves.end()) {
                    move.activeLeft = static_cast<float>(now->second.active) / 30.0f;
                    move.cooldownLeft = static_cast<float>(now->second.cooldown) / 30.0f;
                    move.cooldownFor = static_cast<float>(now->second.cooldownFrom) / 30.0f;
                    move.on = talent.move.toggle && now->second.active > 0;
                    move.charge = 1.0f - now->second.spent;
                }
            }
            if (talent.move.toggle) {
                move.toggle = true;
                move.worldSpeed = static_cast<float>(talent.move.worldSpeed);
                move.activeFor = talent.move.drain > 0.0 ? static_cast<float>(1.0 / talent.move.drain) : 0.0f;
                move.activeLeft = move.activeFor * move.charge;
            }
            view.moves.push_back(move);
        }
        view.barrier = state != nullptr ? state->barrier : 0.0f;
        view.barrierFull = talents_->barrierFull(pawn);
        view.killStreak = state != nullptr && state->killLeft > 0;
        view.shut = talents_->shut();
        view.traitPoints = talents_->traitPoints(pawn);
        view.hpFactor = static_cast<float>(talents_->hpFactor(pawn));
        view.chargedJump = static_cast<float>(talents_->statFactor(pawn, "jumpHeight"));
        view.darkVision = talents_->statAdded(pawn, "darkVision") > 0.0;
        out.talents.push_back(std::move(view));
    }
    for (const ResearchProject& project : research_->projects()) {
        ResearchView view;
        view.project = project.def;
        view.progress = research_->progress(project.defName);
        view.cost = research_->cost(project);
        view.done = research_->isDone(project.defName);
        view.available = research_->available(project);
        view.current = research_->current() == project.defName;
        out.research.push_back(view);
    }
    out.caravans.clear();
    for (const Caravan& c : caravans_->caravans()) {
        CaravanView v;
        v.id = c.id;
        v.state = static_cast<uint8_t>(c.state);
        v.tile = c.tile;
        v.nextTile = c.path.empty() ? -1 : c.path.front();
        v.destination = c.destination;
        v.progress = c.cost > 0.0 ? static_cast<float>(std::min(1.0, c.progress / c.cost)) : 0.0f;
        v.pawns = static_cast<int>(c.members.size());
        v.items = static_cast<int>(c.items.size());
        v.massKg = static_cast<float>(caravans_->massOf(c));
        v.capacityKg = static_cast<float>(caravans_->capacityOf(c));
        const double speed = caravans_->speedFactor(c);
        if (c.cost > 0.0 && speed > 0.0) {
            const CaravanRules& rules = caravans_->rules();
            const int restHours = (rules.restToHour - rules.restFromHour + 24) % 24;  // 22 to 6: 8
            const double movingSeconds = static_cast<double>(24 - restHours) * static_cast<double>(kSecondsPerHour);
            v.tilesPerDay = static_cast<float>(movingSeconds * speed * caravans_->realTimeRate() / c.cost);
        }
        out.caravans.push_back(v);
    }
    writeOtherMaps(out.otherMaps);
    out.podGroups.clear();
    for (const PodGroup& g : pods_->groups()) {
        PodGroupView v;
        v.id = g.id;
        v.state = static_cast<uint8_t>(g.state);
        v.pods = g.pods;
        for (const PodWalker& w : g.passengers) {
            (w.walk == 3 ? v.aboard : v.passengers).push_back(w.pawn);
        }
        v.toLoad = g.wanted;
        v.loaded = g.loaded;
        v.massKg = static_cast<float>(pods_->massOf(g));
        v.capacityKg = static_cast<float>(pods_->capacityOf(g));
        v.rangeTiles = pods_->rangeOf(g);
        out.podGroups.push_back(std::move(v));
    }
    out.podFlights.clear();
    for (const PodFlight& f : pods_->flights()) {
        PodFlightView v;
        v.id = f.id;
        v.from = f.from;
        v.to = f.to;
        v.arrival = static_cast<uint8_t>(f.arrival);
        v.pods = f.pods;
        v.pawns = static_cast<int>(f.pawns.size());
        v.items = static_cast<int>(f.items.size());
        v.progress = f.seconds > 0.0 ? static_cast<float>(std::min(1.0, f.progress / f.seconds)) : 1.0f;
        out.podFlights.push_back(v);
    }
    {
        const ShipParts parts = ship_->parts();
        ShipView& s = out.ship;
        s.phase = static_cast<uint8_t>(ship_->state().phase);
        s.activationLeft = ship_->activationLeft();
        s.waves = ship_->state().waves;
        s.beams = parts.beams;
        s.caskets = parts.caskets;
        s.reactors = parts.reactors;
        s.engines = parts.engines;
        s.cores = parts.cores;
        s.sensors = parts.sensors;
        s.riders = parts.ridersAboard;
        s.problem = ship_->launchProblem();
        s.canLaunch = s.problem.empty();
        s.won = ship_->won();
        s.escaped = ship_->state().escaped;
        s.reactor = ship_->state().phase == ShipPhase::Idle ? kNoEntity : ship_->state().reactor;
        s.aboard.clear();
        for (size_t i = 0; i < ship_->state().caskets.size(); ++i) {
            s.aboard.emplace_back(ship_->state().caskets[i], ship_->state().riders[i]);
        }
    }
    writeStarship(out.starship);
    out.apparel.clear();
    out.clothMarks.clear();
    out.inventory.clear();
    out.fittedParts.clear();
    out.outfits.clear();
    for (const OutfitPolicy& outfit : apparel_->outfits()) {
        out.outfits.push_back(OutfitView{outfit.id, outfit.name, outfit.armourInBag, outfit.clothesInBag});
    }
    out.designations.clear();
    for (const auto& [index, kind] : designations_->all()) {
        out.designations.push_back(DesignationView{designations_->cellOf(index), kind});
    }
    for (const StockpileZone& zone : zones_->stockpiles()) {
        out.zones.push_back(ZoneView{zone.id, zone.priority, static_cast<uint32_t>(out.zoneCells.size()),
                                     static_cast<uint32_t>(zone.cells.size())});
        out.zoneCells.insert(out.zoneCells.end(), zone.cells.begin(), zone.cells.end());
    }
    for (const Area& area : areas_->areas()) {
        const std::vector<CellPos> cells = areas_->cellsIn(area.id);
        out.areas.push_back(AreaView{area.id, area.name, static_cast<uint32_t>(out.areaCells.size()), static_cast<uint32_t>(cells.size())});
        out.areaCells.insert(out.areaCells.end(), cells.begin(), cells.end());
    }
    for (const AnimalZone& zone : husbandry_->zones()) {
        out.animalZones.push_back(AnimalZoneView{zone.id, static_cast<uint32_t>(out.animalZoneCells.size()),
                                                 static_cast<uint32_t>(zone.cells.size()), husbandry_->isPen(zone.id), zone.breedingOff});
        out.animalZoneCells.insert(out.animalZoneCells.end(), zone.cells.begin(), zone.cells.end());
    }
    for (const GrowingZone& zone : farming_->zones()) {
        out.growingZones.push_back(GrowingZoneView{zone.id, zone.crop, static_cast<uint32_t>(out.growingZoneCells.size()),
                                                   static_cast<uint32_t>(zone.cells.size())});
        out.growingZoneCells.insert(out.growingZoneCells.end(), zone.cells.begin(), zone.cells.end());
    }
    const entt::registry& reg = things_->registry();
    // An item's quality level for its tooltip colour, -1 for a thing that has none.
    const auto snapshotQualityOf = [&](Entity item) {
        const DefId d = reg.get<Thing>(item).def;
        return apparel_->stats().isApparel(d) || crafting_->hasQuality(d) || reg.all_of<Quality>(item) ? apparel_->stats().qualityOf(reg, item) : -1;
    };
    for (const auto [entity, thing, pos] : reg.view<const Thing, const Position>().each()) {
        if (const Rigged* rig = reg.try_get<Rigged>(entity); rig != nullptr && !rig->spotted && reg.all_of<Trap>(entity) && !reg.get<Trap>(entity).sprung) {
            continue;  // a hidden trap in a place to explore: nobody has seen it yet (docs/design/explore-sites.md)
        }
        ThingView view;
        view.id = entity;
        view.def = thing.def;
        view.category = thing.category;
        view.x = pos.x;
        view.y = pos.y;
        view.z = map_.heightAt(pos.x, pos.y, pos.level);
        if (thing.category == ThingCategory::Item) {
            // On a bed it lies on the mattress, not under it.
            if (const Entity under = map_.buildingAt(cellOf(pos)); under != kNoEntity && reg.all_of<Bed, Thing>(under) && !reg.all_of<Toppled>(under)) {
                view.z += mattressTop(defs_->get(reg.get<Thing>(under).def));
            }
        }
        view.level = pos.level;
        view.outside = OutlandSystem::offMap(map_, pos.x, pos.y);
        if (const Outing* outing = reg.try_get<Outing>(entity)) {
            view.outing = static_cast<uint8_t>(static_cast<int>(outing->leg) + 1);
        }
        if (const Mover* mover = reg.try_get<Mover>(entity)) {
            view.vx = mover->vx;
            view.vy = mover->vy;
            view.pace = mover->pace;
            // On stairs or a ladder the pawn is drawn the share `climb` of the way from where it
            // stands to the cell at the other end (docs/design/levels.md).
            if (mover->climbing(pos.level)) {
                const CellPos to = mover->path[mover->next];
                if (const LevelLink* link = map_.levelLinkBetween(cellOf(pos), to); link != nullptr && !link->level) {
                    const float t = std::clamp(mover->climbed / link->length, 0.0f, 1.0f);
                    const float tx = static_cast<float>(to.x) + 0.5f;
                    const float ty = static_cast<float>(to.y) + 0.5f;
                    view.climb = t;
                    if (link->wall) {
                        // Up the face of the wall: against it, rising, then over the top (docs/design/climbing.md). Going
                        // down is the same path backwards.
                        const bool up = to.level > pos.level;
                        const CellPos low = up ? cellOf(pos) : to;
                        const CellPos top = up ? to : cellOf(pos);
                        const float u = up ? t : 1.0f - t;
                        const float lx = static_cast<float>(low.x) + 0.5f;
                        const float ly = static_cast<float>(low.y) + 0.5f;
                        const float dx = static_cast<float>(top.x - low.x);
                        const float dy = static_cast<float>(top.y - low.y);
                        const float z0 = map_.heightAt(lx, ly, low.level);
                        const float z1 = map_.heightAt(static_cast<float>(top.x) + 0.5f, static_cast<float>(top.y) + 0.5f, top.level);
                        float along = kSimWallFace;
                        float z = z0;
                        if (u < kWallMantleFrom) {
                            const float k = u / kWallMantleFrom;
                            along = kSimWallFace * std::min(1.0f, k * 8.0f);
                            z = z0 + (z1 - kSimWallHang - z0) * k;
                        } else {
                            const float k = (u - kWallMantleFrom) / (1.0f - kWallMantleFrom);
                            along = kSimWallFace + (1.0f - kSimWallFace) * k;
                            z = z1 - kSimWallHang * (1.0f - std::min(1.0f, k * 2.0f));
                        }
                        view.wallClimb = true;
                        view.wallClimbUp = up;
                        view.facingX = dx;
                        view.facingY = dy;
                        view.x = lx + dx * along;
                        view.y = ly + dy * along;
                        view.z = z;
                    } else {
                        view.ladder = parkourLadder(*things_, link->building);
                        view.climbUp = to.level > pos.level;
                        view.x = pos.x + (tx - pos.x) * t;
                        view.y = pos.y + (ty - pos.y) * t;
                        view.z += (map_.heightAt(tx, ty, to.level) - view.z) * t;
                    }
                }
            }
            if (const PawnGenes* genes = reg.try_get<PawnGenes>(entity)) {
                view.jumpHeight = genes->effects.jumpHeight;
            }
            if (const Traverse* tr = reg.try_get<Traverse>(entity)) {
                constexpr float kPerSecond = static_cast<float>(kStepsPerRealSecondAt1x);
                TraverseView& tv = view.traverse;
                tv.kind = tr->kind;
                tv.landing = tr->landing;
                tv.time = static_cast<float>(tr->done) / kPerSecond;
                tv.seconds = static_cast<float>(tr->steps) / kPerSecond;
                tv.catchSeconds = static_cast<float>(tr->catchSteps) / kPerSecond;
                tv.loopSeconds = static_cast<float>(tr->loopSteps) / kPerSecond;
                tv.x0 = tr->x0;
                tv.y0 = tr->y0;
                tv.z0 = tr->z0;
                tv.x1 = tr->x1;
                tv.y1 = tr->y1;
                tv.z1 = tr->z1;
                tv.edge = tr->edge;
                tv.edgeFar = tr->edgeFar;
                tv.topZ = tr->topZ;
                tv.speed = tr->speed * kPerSecond;
                // (Whom time last ran on for alone: their own clock was put back by what was held. shiftOwnClock.)
                tv.started = tr->started + (entity == timeStop_.caster ? time_.held : 0);
                traversePoint(*tr, tr->catchSteps, tv.catchX, tv.catchY, tv.catchZ);
                traversePoint(*tr, tr->catchSteps + tr->loopSteps, tv.pullX, tv.pullY, tv.pullZ);
                tv.side = tr->side;
                tv.runUp = tr->runUp;
                tv.bumped = tr->bumped;
                tv.fx = tr->fx;
                tv.fy = tr->fy;
                tv.freeHang = tr->freeHang;
                tv.lateJump = parkour_->canLateJump(entity);
                view.z = tr->zNow;
            } else if (const Hang* hang = reg.try_get<Hang>(entity)) {
                view.hang.on = true;
                view.hang.freeHang = hang->freeHang;
                view.hang.edgeZ = hang->edgeZ;
                view.hang.fx = hang->fx;
                view.hang.fy = hang->fy;
                view.hang.shimmy = hang->shimmy * static_cast<float>(kStepsPerRealSecondAt1x);
                view.z = hang->edgeZ - parkour_->rules().hangM;
            } else if (const Gliding* glide = reg.try_get<Gliding>(entity)) {
                view.z = glide->z;
            } else if (const Levitating* levitating = reg.try_get<Levitating>(entity)) {
                view.z = levitating->z;
            } else if (flight_->aloft(entity)) {
                view.z = reg.get<Flight>(entity).z;
            } else if (walls_->running(entity)) {
                view.z = reg.get<WallRunner>(entity).at.z;
            } else if (const Perch* perch = reg.try_get<Perch>(entity)) {
                view.perched = true;
                view.z = perch->z;
            } else if (const Worker* builder = reg.try_get<Worker>(entity);
                       builder != nullptr && builder->job.type == JobType::BuildFrame && reg.valid(builder->job.thing) &&
                       cellOf(pos) == builder->job.cell) {
                // Building a wall's upper storey (sneed 2026-12-13): it stands up on the wall top beside it while it works.
                const ConstructionSite* tall = reg.try_get<ConstructionSite>(builder->job.thing);
                CellPos up;
                if (tall != nullptr && construction_->stackedWall(reg.get<Thing>(builder->job.thing).def, tall->origin) &&
                    construction_->wallTopPerch(tall->origin, builder->job.cell, up)) {
                    view.x = static_cast<float>(up.x) + 0.5f;
                    view.y = static_cast<float>(up.y) + 0.5f;
                    view.level = up.level;
                    view.z = map_.heightAt(view.x, view.y, up.level);
                    view.perched = true;
                    view.vx = 0.0f;
                    view.vy = 0.0f;
                }
            }
            if (const Entity pack = wornJumpPack(entity); pack != kNoEntity) {
                const Def& packDef = defs_->get(reg.get<Thing>(pack).def);
                const float cap = static_cast<float>(packDef.number("jumpPack.fuel", 100.0));
                const float cost = static_cast<float>(packDef.number("jumpPack.fuelPerJump", 20.0));
                const JumpPackFuel* fuel = reg.try_get<JumpPackFuel>(pack);
                const float left = fuel != nullptr ? fuel->fuel : cap;
                view.jumpPackFuel = cap > 0.0f ? std::clamp(left / cap, 0.0f, 1.0f) : 0.0f;
                view.jumpPackJumps = cost > 0.0f ? static_cast<int>(std::floor(left / cost + 1.0e-3f)) : 0;
            }
            if (view.level == 0 && !aloftNow(reg, entity) && (!reg.all_of<Rider>(entity) || reg.get<Rider>(entity).craft == 0) && view.climb == 0.0f && view.traverse.kind == TraverseKind::None) {
                const WaterContact water = waterContactAt(map_, view.x, view.y, 0, bodyHeightM(entity));
                view.waterDepth = water.depth;
                view.swimming = water.swimming();
                if (const Swim* swim = reg.try_get<Swim>(entity)) {
                    view.swimwear = true;
                    view.swimStroke = static_cast<uint8_t>(water.depth > 0.3f || swimIsMove(swim->stroke) ? swim->stroke : SwimStroke::None);
                    view.swimming = swim->phase != SwimPhase::Change && swim->stroke != SwimStroke::Stand && swim->stroke != SwimStroke::GetIn &&
                                    swim->stroke != SwimStroke::GetOut && water.depth >= 0.6f;
                } else if (view.swimming) {
                    // Crossing deep water: an easy breaststroke, a crawl in a hurry, upright when it stays where it is.
                    const float pace = std::hypot(view.vx, view.vy);
                    view.swimStroke = static_cast<uint8_t>(pace < 1.0e-4f ? SwimStroke::Tread : pawnSprinting(entity) ? SwimStroke::Crawl : SwimStroke::Breast);
                }
            }
            if (const PawnGrime* grime = grime_->of(entity)) {
                const auto filthDef = [&](int kind) {
                    return kind >= 0 && static_cast<size_t>(kind) < filth_->kinds().size() ? filth_->kinds()[static_cast<size_t>(kind)].def : DefId{};
                };
                view.dirtLegs = grime->dirtLegs;
                view.dirtBody = grime->dirtBody;
                view.blood = grime->blood;
                view.bloodFilth = filthDef(grime->bloodKind);
                view.bloodAge = static_cast<float>(time_.seconds - grime->bloodAt);
                view.weaponBlood = grime->weaponBlood;
                view.weaponBloodFilth = filthDef(grime->weaponKind);
                view.weaponBloodAge = static_cast<float>(time_.seconds - grime->weaponAt);
            }
            view.firstWaypoint = static_cast<uint32_t>(out.waypoints.size());
            for (size_t k = mover->next; k < mover->path.size(); ++k) {
                out.waypoints.push_back(PathPointView{static_cast<float>(mover->path[k].x) + 0.5f,
                                                      static_cast<float>(mover->path[k].y) + 0.5f});
            }
            view.waypointCount = static_cast<uint32_t>(out.waypoints.size()) - view.firstWaypoint;
        }
        if (const Footprint* footprint = reg.try_get<Footprint>(entity)) {
            const CellRect rect = footprint->rect();
            view.rotation = footprint->rotation;
            view.sizeX = rect.sizeX;
            view.sizeY = rect.sizeY;
            view.markedForDeconstruct = reg.all_of<MarkedForDeconstruct>(entity);
            view.noRepair = reg.all_of<NoRepair>(entity);
            if (const Toppled* fallen = reg.try_get<Toppled>(entity)) {
                view.toppled = true;
                view.toppleNx = fallen->nx;
                view.toppleNy = fallen->ny;
                view.toppleEdge = fallen->edge;
                view.toppleC = fallen->c;
                view.toppleS = fallen->s;
                view.toppledAt = fallen->step;
                view.uprightMarked = reg.all_of<UprightMarked>(entity);
            }
            view.unowned = reg.all_of<Unowned>(entity);
            if (mounds_->isHive(entity)) {
                view.nestMarked = mounds_->ordered(entity);
                view.nestMood = mounds_->mood(entity);
            }
            if (reg.all_of<ClusterPart>(entity)) {
                mechWarfareView(entity, view);  // a Remnant cluster's: its field, and what it is doing
            }
            if (const MovePlan* plan = reg.try_get<MovePlan>(entity)) {
                view.moving = true;
                view.moveTo = plan->to;
                view.moveRot = plan->rot;
            }
            if (const Door* door = reg.try_get<Door>(entity)) {
                view.doorOpen = door->openFraction(doorNumbers_);
                view.doorOrder = door->order;
                int doorCells = 1;
                movement_->doorRowOf(entity, view.doorFirst, doorCells);
                view.doorCount = static_cast<uint16_t>(std::min(doorCells, 65535));
            } else if (doorHead_[thing.def.value] != 0 && view.level > 0) {
                // The upper storey of a tall door (docs/design/doors.md): a wall to everybody, drawn moving with the door under it.
                const CellPos under{static_cast<int>(std::floor(view.x)), static_cast<int>(std::floor(view.y)), view.level - 1};
                const Entity below = map_.inBounds(under) ? map_.buildingAt(under) : kNoEntity;
                if (const Door* tall = below != kNoEntity ? reg.try_get<Door>(below) : nullptr) {
                    view.doorOpen = tall->openFraction(doorNumbers_);
                }
            }
            if (const Window* window = reg.try_get<Window>(entity)) {
                view.window = window->broken ? WindowState::Broken : WindowState::Glass;
            }
            if (const PowerPart* part = reg.try_get<PowerPart>(entity)) {
                view.power = power_->stateOf(entity);
                view.powerNet = part->net;
                view.powerWatts = static_cast<float>(part->watts);
                const double capacity = power_->capacityOf(entity);
                view.batteryFill = capacity > 0.0 ? static_cast<float>(part->stored / capacity) : -1.0f;
            }
            // A wall fitting beaten to a hole shows as not running; a split cooler's outdoor unit runs with its cooler in front
            // (its fan, sneed 2026-12-15).
            if (things_->holed(entity)) {
                view.power = PowerState::Unpowered;
            } else if (!defs_->get(view.def).text("building.companionOf").empty()) {
                const Footprint* unit = reg.try_get<Footprint>(entity);
                const CellPos behind = unit != nullptr ? CellPos{unit->rect().minX, unit->rect().minY, unit->rect().level} : CellPos{};
                const CellPos back = companionCellOf(behind, unit != nullptr ? unit->rotation : Rot4::North);
                const CellPos front{2 * behind.x - back.x, 2 * behind.y - back.y, behind.level};
                const Entity cooler = unit != nullptr && map_.inBounds(front) ? map_.buildingAt(front) : kNoEntity;
                view.power = cooler != kNoEntity && power_->running(cooler) && construction_->companionOf(cooler) == entity
                                 ? PowerState::Powered
                                 : PowerState::Unpowered;
            }
        }
        if (const ConstructionSite* site = reg.try_get<ConstructionSite>(entity)) {
            const CellRect rect = site->rect();
            view.rotation = site->rotation;
            view.sizeX = rect.sizeX;
            view.sizeY = rect.sizeY;
            view.stage = site->stage;
            view.stuff = site->stuff;
            view.floor = site->floor;
            view.buildProgress = site->workTotal > 0.0f ? std::min(1.0f, site->workDone / site->workTotal) : 0.0f;
            view.materialsHave = site->materialsHave();
            view.materialsNeeded = site->materialsNeeded();
        } else if (const BuiltOf* made = reg.try_get<BuiltOf>(entity)) {
            view.stuff = made->stuff;
        }
        if (const BillList* list = reg.try_get<BillList>(entity)) {
            view.firstBill = static_cast<uint32_t>(out.bills.size());
            for (const Bill& bill : list->bills) {
                out.bills.push_back(BillView{bill.id, bill.recipe, bill.mode, bill.count, bill.suspended, bill.skillMin, bill.skillMax,
                                             bill.radius, bill.storeZone, bill.countZone, bill.unpauseAt, bill.satisfied, bill.disallowed,
                                             bill.ordered});
            }
            view.billCount = static_cast<uint32_t>(out.bills.size()) - view.firstBill;
        }
        if (const OilPart* works = reg.try_get<OilPart>(entity)) {
            view.oilFlow = works->flow;
            view.oilFlare = works->flare;
            view.pipeArms = works->arms;
            view.pipeSpan = works->span;
            view.valveShut = works->shut;
        }
        if (const Fuel* fuel = reg.try_get<Fuel>(entity)) {
            const FuelSpec& spec = jobs_->fuel().specOf(entity);
            view.fuel = fuel->amount;
            view.fuelCapacity = spec.capacity;
            view.autoRefuel = fuel->autoRefuel;
            view.fillOrdered = fuel->fillOrdered;
        }
        view.forbidden = reg.all_of<Forbidden>(entity);
        view.haulMarked = reg.all_of<HaulMarked>(entity);
        if (const StackCount* stack = reg.try_get<StackCount>(entity)) {
            view.needsHaulMark = defs_->get(reg.get<Thing>(entity).def).flag("designateHaulable", false);
            view.stackCount = stack->count;
            // On a shelf or rack with slots: the slot it is shown at, by its order among the stacks on the building.
            if (thing.category == ThingCategory::Item) {
                const Entity store = jobs_->storageBuildingAt(cellOf(pos));
                const size_t slots = store != kNoEntity ? defs_->get(reg.get<Thing>(store).def).count("visual.storeSlots") : 0;
                if (slots > 0) {
                    const CellRect rect = reg.get<Footprint>(store).rect();
                    size_t before = 0;
                    for (int y = rect.minY; y < rect.minY + rect.sizeY; ++y) {
                        for (int x = rect.minX; x < rect.minX + rect.sizeX; ++x) {
                            for (const Entity other : things_->itemsAt(CellPos{x, y, rect.level})) {
                                before += other < entity ? 1 : 0;
                            }
                        }
                    }
                    if (before < slots) {
                        view.storeOn = store;
                        view.storeSlot = static_cast<uint8_t>(before);
                    }
                }
            }
        }
        if (const Spoilage* spoilage = reg.try_get<Spoilage>(entity)) {
            view.rot = spoilage->rot;
        }
        if (const HitPoints* hp = reg.try_get<HitPoints>(entity)) {
            view.hitPoints = hp->current;
            view.maxHitPoints = hp->max;
            view.durability = ApparelStats::condition(reg, entity);
            if (const BuildingHoles* holes = reg.try_get<BuildingHoles>(entity)) {
                view.firstHole = static_cast<uint32_t>(out.holes.size());
                for (const HoleHit& hit : holes->hits) {
                    const int damage = Holes::shown(hit, hp->current);
                    if (damage > 0) {
                        out.holes.push_back(HoleView{hit.x, hit.y, hit.z, damage, static_cast<uint8_t>(hit.kind)});
                    }
                }
                view.holeCount = static_cast<uint32_t>(out.holes.size()) - view.firstHole;
            }
        }
        if (const Health* health = reg.try_get<Health>(entity)) {
            view.downed = health->downed;
            view.downedAwake = health_->downedAwake(entity);
            view.crawling = health->downed && health->crawls;
            view.severed = health->missing.empty() && !reg.all_of<Wings>(entity) ? uint16_t{0} : health_->severed(entity);
            if (reg.all_of<Wings>(entity)) {
                for (int side = 0; side < 2; ++side) {
                    view.wingHurt[side] = static_cast<uint8_t>(std::lround(health_->wingHurt(entity, side) * 100.0f));
                }
            }
            if (!health->added.empty()) {
                for (int slot = 0; slot < kLimbSlots; ++slot) {
                    float share = 1.0f;
                    view.limbTiers[slot] = static_cast<uint8_t>(health_->limbTier(entity, slot, &share));
                    if (view.limbTiers[slot] != 0 && share <= 0.0f) {
                        view.limbsBroken = static_cast<uint8_t>(view.limbsBroken | (1u << slot));
                    }
                }
            }
            view.dead = health->dead;
            if (const StoryPerson* person = reg.try_get<StoryPerson>(entity)) {
                view.storyWaits = !(home_ != nullptr ? *home_->quests_ : *quests_).wantsPerson(person->key).empty();
            }
            view.questBody = view.dead && reg.all_of<StoryChief>(entity) && headToTake(home_ != nullptr ? *home_->quests_ : *quests_, entity);
            if (const CorpseRot* corpse = reg.try_get<CorpseRot>(entity)) {
                const CorpseLook look = spoilage_->corpseLook(corpse->days, temperature_->temperatureAt(cellOf(reg.get<Position>(entity))));
                view.corpseDays = corpse->days;
                view.corpseStage = look.stage;
                view.flies = look.flies;
                view.fliesFlying = look.flying;
                view.maggots = look.maggots;
            }
            view.pain = std::clamp(health->pain, 0.0f, 1.0f);
            view.bloodLoss = health->bloodLoss;
            view.bleedPerDay = health->bleedPerDay;
            view.firstWound = static_cast<uint32_t>(out.wounds.size());
            if (!health->injuries.empty() || !health->missing.empty() || !health->diseases.empty()) {
                woundViews_->append(entity, thing.def, *health, out.wounds);
            }
            view.woundCount = static_cast<uint32_t>(out.wounds.size()) - view.firstWound;
        }
        if (const PawnLooks* looks = reg.try_get<PawnLooks>(entity)) {
            PawnLooksView l;
            l.lineage = defs_->idOf("Lineages", looks->lineage);
            l.female = looks->female;
            l.body = looks->body;
            l.weight = looks->weight;
            l.height = looks->height;
            l.skin = looks->skin;
            l.hair = looks->hair;
            l.faceShape = looks->faceShape;
            l.brow = looks->brow;
            l.nose = looks->nose;
            l.jaw = looks->jaw;
            l.eyes = looks->eyes;
            l.hairStyle = looks->hairStyle;
            l.beard = looks->beard;
            l.bodyHair = looks->bodyHair;
            l.tattoos = looks->tattoos;
            l.scars = looks->scars;
            l.creator = looks->creator;
            l.builds = looks->builds;
            if (const ExtraGenes* extra = reg.try_get<ExtraGenes>(entity)) {
                l.wings = ownWings(*defs_, *extra);
            }
            if (const Needs* body = reg.try_get<Needs>(entity)) {
                l.fatNow = PhysiqueRules::shown(body->fat);
                l.muscleNow = PhysiqueRules::shown(body->muscle);
            }
            view.looks = static_cast<int32_t>(out.looks.size());
            out.looks.push_back(l);
        }
        if (const Worker* worker = reg.try_get<Worker>(entity)) {
            view.job = worker->job.type;
            if (worker->job.type == JobType::StringWire || worker->job.type == JobType::WireWork) {
                const WirePose pose = jobs_->wirePose(entity);
                if (pose.wire != 0) {
                    out.wireHands.push_back(WireHandView{entity, pose});
                }
            }
            view.area = areas_->areaOf(entity);
            view.jobTarget = worker->job.thing;
            view.jobProgress = worker->job.type != JobType::None ? jobs_->jobProgress(entity) : 0.0f;
            // At work on a tree: work done piles up only in the plant work step, once the walk is over.
            view.felling = worker->job.type == JobType::CutPlant && worker->job.progress > 0.0f && plants_->isTree(worker->job.cell);
            view.atWork = jobs_->atWork(entity);
            view.toolkitTool = static_cast<uint8_t>(jobs_->toolkitTool(entity));
            if (view.atWork && (worker->job.type == JobType::Mine || worker->job.type == JobType::CutPlant)) {
                const WorkToolChoice tool = jobs_->workTool(entity);
                view.workTool = static_cast<uint8_t>(tool.kind);
                view.workToolDef = tool.def;
            }
            if (view.atWork && worker->job.type == JobType::BuildFrame && reg.valid(worker->job.thing) && reg.all_of<Thing>(worker->job.thing)) {
                // Tall things (walls, doors: they fill their cell) are built crouched to half way, then standing.
                const Def& building = defs_->get(reg.get<Thing>(worker->job.thing).def);
                view.workHigh = building.number("fillPercent", 0.0) >= 0.75 && view.jobProgress >= 0.5f;
                const ConstructionSite* site = reg.try_get<ConstructionSite>(worker->job.thing);
                view.welding = site != nullptr && simIsMetal(*defs_, construction_->mainMaterial(building.id(), site->stuff)) &&
                               view.jobProgress >= static_cast<float>(jobs_->workToolRules().weldFrom);
            }
            if (view.atWork && worker->job.type == JobType::RepairBuilding && reg.valid(worker->job.thing)) {
                const BuiltOf* built = reg.try_get<BuiltOf>(worker->job.thing);
                view.welding = built != nullptr && simIsMetal(*defs_, built->stuff);
            }
            if (view.toolkitTool == static_cast<uint8_t>(ToolkitTool::Blowtorch)) {
                view.welding = true;
            }
            view.carryingPawn = jobs_->carryingPawn(entity);
            if (view.carryingPawn != kNoEntity) {
                const CarryView carry = jobs_->carryView(entity);
                view.carryPhase = static_cast<uint8_t>(carry.phase);
                view.carryShare = carry.share;
                view.carryToX = carry.toX;
                view.carryToY = carry.toY;
                view.carryToBed = carry.toBed;
                view.carryFront = carry.front;
            }
        }
        // Lugging a downed pawn by hand (pawn-carry.md): the body on the back, how far up or down it is, and for the
        // player's own colonist the downed body X would pick up.
        if (const Entity handBody = pawnCarrier_->carrying(entity); handBody != kNoEntity) {
            const CarryView carry = pawnCarrier_->view(entity);
            view.carryingPawn = handBody;
            view.carryPhase = static_cast<uint8_t>(carry.phase);
            view.carryShare = carry.share;
            view.carryToX = carry.toX;
            view.carryToY = carry.toY;
            view.carryToBed = carry.toBed;
            view.carryFront = carry.front;
        } else if (reg.all_of<PlayerControl>(entity)) {
            view.carryPickable = pawnCarrier_->pickable(entity);
            view.coreLootable = pawnCarrier_->coreLootable(entity);
            view.executable = things_->stopped() ? kNoEntity : executions_->executable(entity);
        }
        if (reg.all_of<PlayerControl>(entity) && view.carryPhase == static_cast<uint8_t>(CarryPhase::Carry)) {
            view.carryBedNear = pawnCarrier_->bedInReach(entity) != kNoEntity;
            view.carrySeatNear = storyCarBeside(entity) != 0;
        }
        const bool noMind = mindIsPlayersOwn(reg, entity);  // the protagonist: no mood, recreation, beauty or rest need
        if (const Needs* needs = reg.try_get<Needs>(entity)) {
            view.food = needs->food;
            view.rest = noMind ? -1.0f : needs->rest;
        }
        if (const Joy* joy = noMind ? nullptr : reg.try_get<Joy>(entity)) {
            view.joy = joy->level;
            view.comfort = joy->comfort;
            view.outdoors = joy->outdoors;
        }
        if (const Mood* mood = noMind ? nullptr : reg.try_get<Mood>(entity)) {
            view.mood = mood->level;
            view.moodBand = static_cast<int>(mood->band);
        }
        if (reg.all_of<Social>(entity)) {
            view.partner = social_->partner(entity);
            view.socialFight = social_->fighting(entity);
            view.libido = social_->libido(entity);
            if (const Lovin* lovin = reg.try_get<Lovin>(entity)) {
                view.lovin = true;
                view.lovinPose = static_cast<int>(lovin->pose);
            }
        }
        if (const BeautyNeed* beauty = noMind ? nullptr : roomStats_->beautyNeed(entity)) {
            view.beautyNeed = beauty->level;
        }
        if (const Worker* worker = reg.try_get<Worker>(entity)) {
            view.asleep = jobIsLyingDown(worker->job);
            const Job& job = worker->job;
            if (jobIsLyingDown(job)) {
                view.posture = PawnPosture::Lie;
                view.seat = job.thing;
                // A bunk bed: both sleepers lie over its middle, one above the other (slot i is bunk i).
                if (job.thing != kNoEntity && reg.valid(job.thing) && reg.all_of<Bed, Footprint, Thing>(job.thing) &&
                    defs_->get(reg.get<Thing>(job.thing).def).flag("building.bunk")) {
                    const std::vector<Entity>& owners = reg.get<Bed>(job.thing).owners;
                    const auto slot = std::find(owners.begin(), owners.end(), entity);
                    if (slot != owners.end()) {
                        const CellRect rect = reg.get<Footprint>(job.thing).rect();
                        view.bunkTier = static_cast<uint8_t>(std::min<std::ptrdiff_t>(slot - owners.begin(), 255));
                        view.x = static_cast<float>(rect.minX) + static_cast<float>(rect.sizeX) * 0.5f;
                        view.y = static_cast<float>(rect.minY) + static_cast<float>(rect.sizeY) * 0.5f;
                    }
                }
            } else if ((job.type == JobType::Ingest || job.type == JobType::Recreate) && job.chair != kNoEntity &&
                       job.step + 1 == jobStepCount(job.type)) {
                view.posture = PawnPosture::Sit;
                view.seat = job.chair;
            } else if (job.type == JobType::LayEgg) {
                view.eggPhase = static_cast<uint8_t>(eggLaying_->phase(job, view.eggShare));
                view.eggBare = eggBare(static_cast<EggPhase>(view.eggPhase), view.eggShare);
                view.egg = job.thing;
                view.eggBed = job.site;
            }
        }
        if (CityPose at; reg.all_of<Visitor>(entity) && cityLife_->pose(entity, at) && at.act == "Sleep") {
            view.asleep = true;
            view.posture = PawnPosture::Lie;
        }
        if (const Talking* talk = social_->talking(entity)) {
            view.talkDef = talk->def;
            view.talkWith = talk->with;
            view.talkStarted = talk->started;
            view.talkOk = talk->ok;
            view.talkSecondsLeft = static_cast<int>(talk->until - time_.seconds);
        }
        if (const MentalBreaker* breaker = reg.try_get<MentalBreaker>(entity); breaker != nullptr && breaker->active) {
            view.mentalBreak = defs_->idOf("MentalBreaks", breaker->def);
        }
        if (const Carrying* carrying = reg.try_get<Carrying>(entity); carrying && reg.valid(carrying->thing)) {
            view.carriedDef = reg.get<Thing>(carrying->thing).def;
            view.carriedCount = reg.get<StackCount>(carrying->thing).count;
        }
        if (const Posture* posture = reg.try_get<Posture>(entity)) {
            view.stance = view.downed || view.dead ? Stance::Prone : posture->stance;
            if (const InCover* inCover = reg.try_get<InCover>(entity)) {
                view.cover = coverTaker_->view(entity);
                if (inCover->peek == 0) {  // tucked in, it faces out of the cover
                    view.facingX = static_cast<float>(inCover->nx);
                    view.facingY = static_cast<float>(inCover->ny);
                }
            }
            if (view.cover.on && view.cover.peek == 0) {
                // facing set above
            } else if (view.hang.on) {  // hanging, it faces the face
                view.facingX = view.hang.fx;
                view.facingY = view.hang.fy;
            } else if (view.traverse.kind == TraverseKind::HangDown || view.traverse.kind == TraverseKind::HangUp ||
                       view.traverse.kind == TraverseKind::DownFace) {
                view.facingX = view.traverse.fx;
                view.facingY = view.traverse.fy;
            } else if (!view.wallClimb) {  // on a wall it faces the wall
                view.facingX = posture->facingX;
                view.facingY = posture->facingY;
            }
            if (const Worker* guest = reg.try_get<Worker>(entity); guest != nullptr && guest->job.type == JobType::Funeral &&
                                                                    things_->spawned(guest->job.thing) &&
                                                                    cellOf(reg.get<Position>(entity)) == guest->job.cell) {
                const Position& graveAt = reg.get<Position>(guest->job.thing);
                const float gx = graveAt.x - view.x;
                const float gy = graveAt.y - view.y;
                const float gd = std::hypot(gx, gy);
                if (gd > 0.1f) {
                    view.atGraveside = true;
                    view.facingX = gx / gd;
                    view.facingY = gy / gd;
                }
            }
            if (const GatherPlace* place = gatherings_->placeOf(entity); place != nullptr && (place->faceX != 0.0f || place->faceY != 0.0f) &&
                                                                       cellOf(reg.get<Position>(entity)) == place->cell) {
                view.facingX = place->faceX;
                view.facingY = place->faceY;
            }
            if (const Worker* lays = view.eggPhase != 0 ? reg.try_get<Worker>(entity) : nullptr) {
                (void)eggLaying_->faces(lays->job, view.facingX, view.facingY);
            }
            view.shotReadyIn = combat_->shotReadyIn(entity);
            view.rounds = combat_->roundsLeft(entity);
            view.magazineSize = combat_->magazineSize(entity);
            view.reloadTarget = combat_->reloadTarget(entity);
            view.reloading = combat_->reloading(entity);
            if (bool perRound = false; view.reloading) {
                combat_->reloadInfo(entity, view.reloadLeft, view.reloadTotal, view.reloadEmpty, perRound);
            }
            combat_->shotStore(entity, view.shotStore, view.shotStoreSize, view.refillLeft, view.refillSteps);
            combat_->kickOf(entity, view.kickUp, view.kickSide);
            view.rollPhase = static_cast<uint8_t>(combat_->rollPhase(entity));
            if (view.rollPhase != 0) {
                view.rollStepsLeft = combat_->rollStepsLeft(entity);
                combat_->rollDirection(entity, view.rollDirX, view.rollDirY);
            }
            view.hitProof = combat_->hitProof(entity);
            view.struckStill = things_->struckStill(entity);
            if (const BodyMotion* motion = things_->registry().try_get<BodyMotion>(entity)) {
                view.motionClip = motion->clip;
                view.motionTime = motion->clip.valid() ? motion->time : 0.0f;
                view.motionRate = motion->rate;
                view.motionPush = !motion->clip.valid();
                view.motionUpper = motion->upper;
                view.motionFreeFeet = motion->freeFeet;
            }
            view.grenades = explosives_->count(entity);
            view.throwReadyIn = explosives_->throwReadyIn(entity);
            view.knockedDown = combat_->knockedDownFor(entity) > 0 && !combat_->gettingUp(entity);
            view.staggeredFor = combat_->staggeredFor(entity);
            if (const Stunned* stunned = reg.try_get<Stunned>(entity)) {
                view.stunnedFor = executions_->busy(entity) ? 0 : stunned->stepsLeft;
            }
            if (const ResonanceEffects* fx = reg.try_get<ResonanceEffects>(entity)) {
                view.numbed = fx->numbSteps > 0;
                view.burdened = fx->burdenSteps > 0;
            }
            if (const Casting* cast = reg.try_get<Casting>(entity)) {
                view.castPower = cast->power;
                view.castStepsLeft = cast->stepsLeft;
            }
        }
        if (const Gear* gear = reg.try_get<Gear>(entity); gear != nullptr && gear->weapon != kNoEntity) {
            view.weapon = reg.get<Thing>(gear->weapon).def;
            view.ammoLeft = combat_->ammoLeft(gear->weapon);
            view.ammoHolds = combat_->ammoHolds(view.weapon);
            if (const Entity off = combat_->offhand(entity); off != kNoEntity) {
                view.offhand = reg.get<Thing>(off).def;
                view.offhandItem = off;
            }
        }
        if (const Gear* gear = reg.try_get<Gear>(entity); gear != nullptr && !(gear->weapon == kNoEntity && gear->stowed.empty())) {
            for (int slot = 0; slot < kWeaponSlotCount; ++slot) {
                const Entity item = combat_->weaponIn(entity, static_cast<WeaponSlot>(slot));
                if (item != kNoEntity) {
                    view.carried[slot] = reg.get<Thing>(item).def;
                    view.carriedItem[slot] = item;
                    view.carriedQuality[slot] = snapshotQualityOf(item);
                    view.carriedAmmo[slot] = combat_->ammoLeft(item);
                }
            }
            WeaponSlot target = WeaponSlot::Primary;
            if (combat_->switchTarget(entity, target)) {
                view.switchSlot = static_cast<uint8_t>(target);
                view.switchStepsLeft = combat_->switchStepsLeft(entity);
            }
            if (const HandsFree* hands = reg.try_get<HandsFree>(entity)) {
                view.hands = hands->putLeft > 0 ? 1 : 2;
                view.handsStepsLeft = hands->putLeft;
            }
        }
        if (const Gear* gear = reg.try_get<Gear>(entity)) {
            view.firstApparel = static_cast<uint32_t>(out.apparel.size());
            for (const Entity piece : gear->apparel) {
                ApparelView worn;
                worn.item = piece;
                worn.def = reg.get<Thing>(piece).def;
                if (const MadeOf* made = reg.try_get<MadeOf>(piece)) {
                    worn.stuff = made->stuff;
                }
                worn.quality = apparel_->stats().qualityOf(reg, piece);
                worn.hitPointShare = ApparelStats::hitPointShare(reg, piece);
                worn.durability = ApparelStats::condition(reg, piece);
                worn.tainted = reg.all_of<Tainted>(piece);
                worn.firstMark = static_cast<uint32_t>(out.clothMarks.size());
                if (const ClothMarks* torn = reg.try_get<ClothMarks>(piece)) {
                    out.clothMarks.insert(out.clothMarks.end(), torn->marks.begin(), torn->marks.end());
                }
                worn.markCount = static_cast<uint32_t>(out.clothMarks.size()) - worn.firstMark;
                out.apparel.push_back(worn);
            }
            view.apparelCount = static_cast<uint32_t>(out.apparel.size()) - view.firstApparel;
            view.firstInventory = static_cast<uint32_t>(out.inventory.size());
            for (const Entity item : gear->inventory) {
                InventoryItemView bagged;
                bagged.item = item;
                bagged.def = reg.get<Thing>(item).def;
                const StackCount* stack = reg.try_get<StackCount>(item);
                bagged.count = stack != nullptr ? stack->count : 1;
                bagged.massKg = static_cast<float>(jobs_->itemMassFor(entity, item));
                bagged.quality = snapshotQualityOf(item);
                out.inventory.push_back(bagged);
            }
            view.inventoryCount = static_cast<uint32_t>(out.inventory.size()) - view.firstInventory;
        }
        if (view.category == ThingCategory::Pawn) {
            view.loadKg = static_cast<float>(jobs_->loadMass(entity));
            view.capacityKg = static_cast<float>(jobs_->carryCapacity(entity));
            view.moveFactor = pawnMoveFactor(entity);
            view.starving = isStarving(reg, entity);
        }
        if (view.category == ThingCategory::Pawn) {
            view.outfit = apparel_->outfitOf(entity);
            view.markedForStrip = apparel_->stripMarked(entity);
            view.hideGear = apparel_->gearHidden(entity);
            view.look = apparel_->lookOf(entity);
            if (const InPod* inPod = reg.try_get<InPod>(entity)) {
                view.inPod = true;
                view.pod = inPod->pod;
                view.podStepOut = podStepOut(entity);
            }
            // On a pod's floor or ramp (any building with `walkOn`, Landings.h): drawn that high over the ground.
            if (const Position* at = reg.try_get<Position>(entity)) {
                view.podLift = walkLiftAt(map_, *things_, *defs_, at->x, at->y, at->level);
            }
            if (const MagnetHold* hold = reg.try_get<MagnetHold>(entity); hold != nullptr && reg.valid(hold->item)) {
                view.magnetHeld = reg.get<Thing>(hold->item).def;
                const StackCount* heldStack = reg.try_get<StackCount>(hold->item);
                view.magnetHeldCount = heldStack != nullptr ? heldStack->count : 1;
                view.magnetHeldKg = hold->kg;
            }
            view.shieldUp = combat_->shieldUp(entity);
            shieldBeltView(entity, view);
            const Entity shield = combat_->apparelStats().shieldWorn(reg, entity);
            view.shieldSlung = shield != kNoEntity && combat_->apparelStats().activeShield(reg, entity) == kNoEntity;
            if (shield != kNoEntity) {
                view.shield = reg.get<Thing>(shield).def;
                if (const MadeOf* made = reg.try_get<MadeOf>(shield)) {
                    view.shieldStuff = made->stuff;
                }
            }
            if (const Dressing* dressing = reg.try_get<Dressing>(entity); dressing != nullptr && dressing->stepsLeft > 0) {
                view.dressingSteps = dressing->stepsLeft;
            }
        } else if (view.category == ThingCategory::Item && apparel_->stats().isApparel(thing.def)) {
            if (const MadeOf* made = reg.try_get<MadeOf>(entity)) {
                view.stuff = made->stuff;
            }
            view.quality = apparel_->stats().qualityOf(reg, entity);
            view.tainted = reg.all_of<Tainted>(entity);
        } else if (view.category == ThingCategory::Item && crafting_->hasQuality(thing.def)) {
            // Weapons and other crafted things with a quality: made of a stuff and of a quality like clothes.
            if (const MadeOf* made = reg.try_get<MadeOf>(entity)) {
                view.stuff = made->stuff;
            }
            view.quality = apparel_->stats().qualityOf(reg, entity);
        }
        if (view.category == ThingCategory::Item) {
            view.ammoLeft = combat_->ammoLeft(entity);
            view.ammoHolds = combat_->ammoHolds(thing.def);
            view.repairMarked = reg.all_of<RepairMark>(entity);
            if (const FitOrder* order = reg.try_get<FitOrder>(entity)) {
                view.fitOrder = order->part;
            }
            if (const FittedParts* parts = reg.try_get<FittedParts>(entity)) {
                view.firstFitted = static_cast<uint32_t>(out.fittedParts.size());
                out.fittedParts.insert(out.fittedParts.end(), parts->parts.begin(), parts->parts.end());
                view.fittedCount = static_cast<uint32_t>(parts->parts.size());
            }
        }
        if (view.category == ThingCategory::Building && reg.all_of<PodOpen>(entity)) {
            view.opened = true;
        }
        if (view.category == ThingCategory::Building && (construction_->isArt(thing.def) || reg.all_of<Quality>(entity)) &&
            !reg.all_of<ConstructionSite>(entity)) {
            // A sculpture: made of a stuff and of a quality the artist's skill rolled.
            if (const BuiltOf* built = reg.try_get<BuiltOf>(entity)) {
                view.stuff = built->stuff;
            }
            view.quality = apparel_->stats().qualityOf(reg, entity);
        }
        if (view.category == ThingCategory::Pawn) {
            view.faction = fighters_->factionOf(entity);
            view.ally = view.faction != kPlayerFaction && fighters_->alliedWithPlayer(view.faction);
        }
        if (reg.all_of<Animal>(entity)) {
            view.lifeStage = animals_->lifeStage(entity);
            view.bodySize = animals_->bodySize(entity);
            view.food = animals_->foodShare(entity);
            view.asleep = animals_->asleep(entity);
            view.animalTemper = static_cast<int>(reg.get<Animal>(entity).temper);
            view.animalMode = static_cast<int>(reg.get<Animal>(entity).mode);
            if (const AnimalCare* care = husbandry_->care(entity)) {
                view.markTame = care->markTame;
                view.markSlaughter = care->markSlaughter;
                view.markHunt = care->markHunt;
                view.animalZone = care->zone;
                view.animalName = care->name;
                view.learnedTricks = husbandry_->learnedMask(entity);
                view.wantedTricks = husbandry_->wantedMask(entity);
                view.animalBed = care->bed;
            }
            view.sex = static_cast<int>(breeding_->sexOf(entity));
            view.animalLook = animals_->look(entity, breeding_->female(entity));
            if (const QuestPrey* prey = reg.try_get<QuestPrey>(entity)) {
                view.animalLook.r = prey->r;
                view.animalLook.g = prey->g;
                view.animalLook.b = prey->b;
                view.animalLook.grey = 0.0f;
                view.questPrey = true;
            }
            view.turnPerStep = animals_->body(entity).turnPerStep;
            view.pregnant = breeding_->pregnant(entity);
            view.milkFullness = breeding_->fullness(entity, AnimalProduct::Milk);
            view.woolFullness = breeding_->fullness(entity, AnimalProduct::Wool);
            if (const AnimalBreed* breed = breeding_->breed(entity)) {
                view.breedingOff = breed->breedingOff;
            }
        }
        if (thing.category == ThingCategory::Pawn && !reg.all_of<Animal>(entity) && defs_->get(thing.def).integer("race.coats", 1) > 1) {
            // Which of its kind's hides it has (assets/animal_art.json `variants`), its own for as long as it lives.
            view.animalLook.variant = static_cast<uint8_t>((static_cast<uint32_t>(entity) * 2654435761u) >> 24);
        }
        view.onFire = reg.all_of<Burning>(entity);
        if (const Fighter* fighter = reg.try_get<Fighter>(entity)) {
            view.drafted = fighter->drafted;
            view.fighting = true;
            view.fightTarget = fighter->target;
            view.fightSpot = fighter->hasSpot ? fighter->spot : cellOf(pos);
            view.fallingBack = fighter->fallingBack;
            view.alert = static_cast<uint8_t>(fighter->alert);
            view.hasSuspect = fighter->hasSuspect;
            view.suspectX = fighter->suspectX;
            view.suspectY = fighter->suspectY;
            view.defending = fighter->defending;
            view.sheltering = fighter->mode == FightMode::Shelter;
            view.fleeing = fighter->mode == FightMode::Flee;
            view.rescuing = fighter->mode == FightMode::Rescue ? fighter->rescuing : kNoEntity;
            if (fighter->mode == FightMode::Rescue && fighter->lifted && reg.valid(fighter->rescuing)) {
                view.carryingPawn = fighter->rescuing;
            }
        }
        if (reg.all_of<Colonist>(entity) && view.faction == kPlayerFaction) {
            view.defenseRole = static_cast<uint8_t>(raids_->roleOf(entity));
        }
        if (const Raider* raider = reg.try_get<Raider>(entity)) {
            view.squad = raider->squad;
        }
        if (const Prisoner* prisoner = reg.try_get<Prisoner>(entity)) {
            view.prisoner = true;
            view.prisonerMode = static_cast<uint8_t>(prisoner->mode);
            view.resistance = prisoner->resistance;
            view.will = prisoner->will;
        }
        view.houseGuest = reg.all_of<HouseGuest>(entity);
        if (const Slave* slave = reg.try_get<Slave>(entity)) {
            view.slave = true;
            view.suppression = slave->suppression;
            view.cowering = prisoners_->cowering(entity);
        }
        if (const Terrified* terror = reg.try_get<Terrified>(entity)) {
            view.terror.on = true;
            view.terror.cowers = terror->cowers;
            view.terror.seconds = static_cast<float>(terror->stepsMost - terror->stepsLeft) / static_cast<float>(kStepsPerRealSecondAt1x);
            view.terror.left = static_cast<float>(terror->stepsLeft) / static_cast<float>(kStepsPerRealSecondAt1x);
            view.cowering = view.cowering || terror->cowers;
        }
        view.prisonBed = reg.all_of<PrisonBed>(entity);
        if (const Visitor* visitor = reg.try_get<Visitor>(entity)) {
            view.visitor = true;
            view.visitRole = static_cast<uint8_t>(visitor->role);
            view.visit = visitor->visit;
        }
        if (const Pounce* pounce = reg.try_get<Pounce>(entity)) {
            view.pouncing = pounce->stepsLeft > 0;
        }
        if (const Animal* burrower = reg.try_get<Animal>(entity); burrower != nullptr && burrower->burrow != BurrowPhase::None) {
            view.burrowPhase = static_cast<uint8_t>(burrower->burrow);
        }
        if (const Suicide* suicide = reg.try_get<Suicide>(entity)) {
            view.suicideArmed = !suicide->fired;
        }
        view.magField = thing.category == ThingCategory::Pawn && magFieldUp(entity);
        mechMoveView(entity, view);
        mechWarfareView(entity, view);
        if (const Melee* melee = reg.try_get<Melee>(entity)) {
            view.meleePhase = melee->phase;
            view.meleeStepsLeft = melee->stepsLeft;
            view.meleeTarget = melee->phase == MeleePhase::Windup ? melee->target : kNoEntity;
            view.meleeAimed = melee->phase != MeleePhase::Ready && melee->aimed();
            view.meleeWalks = melee_->swingWalks(entity);
            view.blocking = melee_->blocking(entity);
            view.meleeTool = melee->tool;
            view.meleeStrong = melee_->strongSwing(entity);
            view.meleeLow = melee->phase != MeleePhase::Ready && melee->low;
            if (melee_->finisherOf(entity) != nullptr) {
                view.meleeFinisher = melee->finisher;
                view.meleeFinisherT = melee_->finisherProgress(entity);
                view.meleeFinisherTarget = melee->target;
            }
            view.focusTarget = melee->focus;
            view.focusPlayer = melee->focusPlayer;
            view.footwork = time_.steps < melee->footworkUntil;
            view.fightResponse = melee->response;
            view.meleeKind = static_cast<uint8_t>(melee_->attackKind(entity));
            view.meleeCombo = melee->combo;
            view.meleeCharging = melee_->charging(entity);
            view.meleeStunned = melee_->soulsStunned(entity);
            if (melee->parry.from >= 0) {
                const ParryView parry = melee_->parryView(entity);
                view.parryIn = parry.in;
                view.parrySince = parry.since;
                view.parryFoe = parry.foe;
                view.parryPart = parry.part;
            }
        }
        if (const Thrown* t = reg.try_get<Thrown>(entity)) {
            view.thrown = true;
            view.thrownLift = std::max(0.0f, t->z - map_.heightAt(view.x, view.y, pos.level));
            view.thrownVx = t->vx;
            view.thrownVy = t->vy;
            view.thrownVz = t->vz;
            view.thrownSteps = t->steps;
        } else if (const OffPole* off = reg.try_get<OffPole>(entity)) {
            view.onPole = true;
            view.poleMove = 2;
            view.poleLift = off->lift;
            view.x = off->x;
            view.y = off->y;
        } else if (!out.wireHands.empty() && out.wireHands.back().pawn == entity && out.wireHands.back().pose.at) {
            const WirePose& pose = out.wireHands.back().pose;
            view.onPole = true;
            view.poleMove = static_cast<int8_t>(pose.climbing ? (pose.up ? 1 : -1) : 0);
            view.poleLift = pose.lift;
            view.x = pose.x;
            view.y = pose.y;
            view.facingX = pose.faceX;
            view.facingY = pose.faceY;
        }
        if (const Held* held = reg.try_get<Held>(entity)) {
            view.heldBy = held->by;
            view.thrownLift = held->z;
            if (held->mind) {
                view.mindHeld = true;
                if (const MindGrip* grip = abilities_->holding(entity)) {
                    view.thrownVx = grip->vx / static_cast<float>(kStepsPerRealSecondAt1x);
                    view.thrownVy = grip->vy / static_cast<float>(kStepsPerRealSecondAt1x);
                    view.thrownVz = grip->vz / static_cast<float>(kStepsPerRealSecondAt1x);
                    view.thrownSteps = grip->holdMost - grip->holdLeft;
                }
            }
        }
        showFlight(entity, view);
        showWallRun(entity, view);
        showGaze(entity, view);
        view.lurks = haunts_->lurks(entity);
        showClimber(entity, view);
        view.raises = haunts_->raises(entity);
        showGlide(entity, view);
        showLevitation(entity, view);
        if (const Grab* grab = reg.try_get<Grab>(entity)) {
            view.grabStep = thrown_->aboard(entity) != kNoEntity ? 0 : grab->step;  // with them aboard its grab is over: it runs
            view.grabPrey = grab->prey;
        }
        if (view.pouncing && view.meleeTarget == kNoEntity && reg.all_of<Animal>(entity)) {
            view.meleeTarget = reg.get<Animal>(entity).enemy;  // what it springs at, so its leap is drawn to land there
        }
        if (melee_->soulsOn() && reg.any_of<Stamina, PoiseMeter>(entity)) {
            view.stamina = melee_->staminaShare(entity);
            view.poise = melee_->poiseShare(entity);
        }
        view.sprinting = pawnSprinting(entity);
        view.gait = pawnGait(entity);
        view.breathing = pawnBreathing(entity);
        view.wholeHealth = wholeHealth(entity);
        if (std::find(focusedByPlayer.begin(), focusedByPlayer.end(), entity) != focusedByPlayer.end() ||
            reg.all_of<PlayerControl>(entity)) {
            view.lowestPart = lowestPartHealth(entity);
        }
        if (const Patching* patching = reg.try_get<Patching>(entity)) {
            view.patchZone = patching->zone;
            view.patchStepsLeft = patching->stepsLeft;
        }
        if (reg.all_of<Posture>(entity) && !view.dead) {
            // AN1: a pawn down on the floor lies (in the bed under it, if any); cover toward its fight target; a low
            // obstacle it walks over.
            if (view.downed || view.knockedDown) {
                view.posture = PawnPosture::Lie;
                view.seat = view.downed ? jobs_->bedUnder(entity) : kNoEntity;
            }
            const CellPos here = cellOf(pos);
            if (view.fightTarget != kNoEntity && reg.valid(view.fightTarget)) {
                if (const Position* to = reg.try_get<Position>(view.fightTarget); to != nullptr && to->level == pos.level) {
                    const float dx = to->x - pos.x;
                    const float dy = to->y - pos.y;
                    if (dx != 0.0f || dy != 0.0f) {
                        const Dir8 dir = dir8Toward(dx, dy);
                        const Dir8Step st = dir8Step(dir);
                        const CellPos next{here.x + st.dx, here.y + st.dy, here.level};
                        view.coverDir = static_cast<uint8_t>(dir);
                        view.coverHeight = map_.inBounds(next) ? static_cast<float>(map_.obstacleDm(next)) * 0.1f : 0.0f;
                        // Any fighter standing still behind cover toward its target is drawn in cover the same way
                        // the player is (take-cover.md "Everyone"): its back to it, stepping out to shoot is the lean.
                        if (!view.cover.on && view.vx == 0.0f && view.vy == 0.0f && !view.downed && !view.knockedDown) {
                            view.cover = coverTaker_->viewToward(entity, dx, dy);
                        }
                    }
                }
            }
            if ((view.vx != 0.0f || view.vy != 0.0f) && map_.inBounds(here)) {
                const uint8_t dm = map_.obstacleDm(here);
                if (dm > 0 && dm < kObstacleTallDm) {
                    view.vaultHeight = static_cast<float>(dm) * 0.1f;
                }
            }
        }
        if (const Turret* turret = reg.try_get<Turret>(entity)) {
            view.turretPhase = static_cast<uint8_t>(turret->phase);
            view.turretTarget = turret->target;
        }
        if (const Trap* trap = reg.try_get<Trap>(entity)) {
            view.trapState = trap->sprung ? 2 : 1;
        }
        if (const Artillery* gun = reg.try_get<Artillery>(entity)) {
            view.turretPhase = static_cast<uint8_t>(gun->phase);
            view.turretTarget = gun->target;
            view.artilleryCrew = gun->crew;
            view.artilleryManned = artillery_->manned(entity);
            view.artilleryAim = gun->hasAim;
            view.artilleryAimX = gun->aimX;
            view.artilleryAimY = gun->aimY;
            view.artilleryAimPawn = gun->aimPawn;
            view.holdFire = gun->holdFire;
        }
        out.things.push_back(view);
    }
    std::sort(out.things.begin(), out.things.end(),
              [](const ThingView& a, const ThingView& b) { return a.id < b.id; });
    // Who carries whom, on the carried body too (weapon-hold.md, "Carrying a body").
    for (const ThingView& carrier : out.things) {
        if (carrier.carryingPawn == kNoEntity) {
            continue;
        }
        const auto it = std::lower_bound(out.things.begin(), out.things.end(), carrier.carryingPawn,
                                         [](const ThingView& view, Entity value) { return view.id < value; });
        if (it != out.things.end() && it->id == carrier.carryingPawn) {
            it->carriedBy = carrier.id;
        }
    }

    // How far a building being taken down is (docs/design/build-stages.md), from the pawn at it.
    for (const ThingView& builder : out.things) {
        if (builder.job != JobType::Deconstruct || !builder.atWork || builder.jobTarget == kNoEntity) {
            continue;
        }
        const auto it = std::lower_bound(out.things.begin(), out.things.end(), builder.jobTarget,
                                         [](const ThingView& view, Entity value) { return view.id < value; });
        if (it != out.things.end() && it->id == builder.jobTarget) {
            it->takenDown = std::max(it->takenDown, builder.jobProgress);
        }
    }

    out.alarm = raids_->state().alarm;
    out.alarmManual = raids_->state().manual;
    out.squads.clear();
    for (const Squad& squad : raids_->state().squads) {
        out.squads.push_back(SquadView{squad.id, squad.side, static_cast<uint8_t>(squad.state),
                                       static_cast<int>(squad.members.size()), squad.started, squad.target,
                                       static_cast<uint8_t>(squad.strategy), squad.hasBreach, squad.breach,
                                       static_cast<uint8_t>(squad.siege.stage), squad.siege.camp, squad.faction, std::string(),
                                       static_cast<uint8_t>(squad.mission.stage), squad.mission.hidden});
        const Def* after = squad.mission.def.empty() ? nullptr : defs_->find("Things", squad.mission.def);
        switch (squad.strategy) {
            case RaidStrategy::Thieves: out.squads.back().after = "your goods"; break;
            case RaidStrategy::Kidnappers: out.squads.back().after = "your wounded"; break;
            case RaidStrategy::Abductors: out.squads.back().after = "your people, alive"; break;
            case RaidStrategy::Saboteurs: out.squads.back().after = "your " + (after != nullptr ? after->label() : std::string("buildings")); break;
            case RaidStrategy::Frenzy: out.squads.back().after = "blood"; break;
            case RaidStrategy::Scouts: out.squads.back().after = "a look at your defences"; break;
            default: break;
        }
    }

    out.partyCalled = party_->state().called;
    for (const auto [e, m] : things_->registry().view<const PartyMember>().each()) {
        const auto it = std::lower_bound(out.things.begin(), out.things.end(), e,
                                         [](const ThingView& thing, Entity value) { return thing.id < value; });
        if (it != out.things.end() && it->id == e) {
            it->party = !m.in ? 0 : m.order == PartyOrder::Wait ? 3 : m.with ? 2 : 1;
            it->partyGroups = m.groups;
        }
    }
    out.rtsOn = squads_->enabled();
    out.commandSquads.clear();
    for (const CommandSquad& s : squads_->state().squads) {
        if (s.army != 0 && s.side != kPlayerFaction) {
            continue;  // what another side's commander is up to is for the player to find out
        }
        CommandSquadView view;
        view.id = s.id;
        view.side = s.side;
        view.goal = static_cast<uint8_t>(s.goal);
        view.formation = static_cast<uint8_t>(s.formation);
        view.mood = static_cast<uint8_t>(s.mood);
        view.members = static_cast<int>(s.members.size());
        view.able = s.able;
        view.enemies = s.enemies;
        view.target = s.target;
        view.radius = s.radius;
        view.guard = s.guard;
        view.centreX = s.centreX;
        view.centreY = s.centreY;
        view.faceX = s.faceX;
        view.faceY = s.faceY;
        out.commandSquads.push_back(view);
        for (const Entity m : s.members) {
            const auto it = std::lower_bound(out.things.begin(), out.things.end(), m,
                                             [](const ThingView& thing, Entity value) { return thing.id < value; });
            if (it != out.things.end() && it->id == m) {
                it->commandSquad = s.id;
            }
        }
    }
    out.armies.clear();
    for (const Army& a : commander_->state().armies) {
        if (a.side != kPlayerFaction) {
            continue;
        }
        ArmyView view;
        view.id = a.id;
        view.stance = static_cast<uint8_t>(a.stance);
        view.phase = static_cast<uint8_t>(a.phase);
        view.style = a.style;
        view.objective = a.objective;
        view.started = a.started;
        view.groups = static_cast<int>(a.groups.size());
        for (const ArmyGroup& g : a.groups) {
            view.reserves += g.task == ArmyTask::Wait ? 1 : 0;
            view.squads.push_back(g.squad);
        }
        view.able = static_cast<int>(std::count_if(a.members.begin(), a.members.end(), [&](Entity m) { return things_->spawned(m) && !health_->incapacitated(m); }));
        out.armies.push_back(std::move(view));
    }
    out.controlGroups.assign(squads_->state().groups.begin(), squads_->state().groups.end());

    out.visits.clear();
    for (const Visit& visit : trade_->state().visits) {
        VisitView view;
        view.id = visit.id;
        view.kind = static_cast<uint8_t>(visit.kind);
        view.phase = static_cast<uint8_t>(visit.phase);
        view.faction = visit.faction;
        view.traderKind = visit.traderKind;
        view.trader = visit.trader;
        view.leaveAt = visit.leaveAt;
        view.silver = visit.silver;
        view.members = static_cast<int>(visit.members.size());
        view.spot = visit.spot;
        for (const TradeLine& line : visit.stock) {
            view.stock.push_back(StockView{line.thing, line.count});
        }
        view.buysPeople = trade_->dealsInPeople(visit, true);
        for (const Entity pawn : trade_->peopleForSale(visit)) {
            view.people.push_back(PersonForSaleView{pawn, trade_->personValue(pawn), false});
        }
        if (view.buysPeople && visit.phase == VisitPhase::Staying) {
            for (const auto [pawn, thing] : things_->registry().view<const Thing>().each()) {
                if (thing.category == ThingCategory::Pawn && things_->spawned(pawn) && (prisoners_->isPrisoner(pawn) || prisoners_->isSlave(pawn))) {
                    view.people.push_back(PersonForSaleView{pawn, trade_->personValue(pawn), true});
                }
            }
        }
        out.visits.push_back(std::move(view));
    }
    viewConvoys(out.convoys);
    arena_->view(out.arena);
    if (children_) {
        children_->view(out.children);
    } else {
        out.children.clear();
    }
    out.severedPieces.clear();
    for (const SeveredPiece& p : health_->severedPieces()) {
        SeveredPieceView view;
        view.id = p.id;
        view.from = p.from;
        view.bit = p.bit;
        view.x = p.x;
        view.y = p.y;
        view.level = p.level;
        const float life = health_->severedDecayDays() * static_cast<float>(kSecondsPerDay);
        view.decay = life > 0.0f ? std::clamp(static_cast<float>(time_.seconds - p.at) / life, 0.0f, 1.0f) : 1.0f;
        out.severedPieces.push_back(view);
    }
    out.tar = oil_->patches();
    out.oilLeaks.clear();
    for (const OilLeak& leak : oil_->leaks()) {
        if (leak.strength > 0.0f) {
            out.oilLeaks.push_back(leak);
        }
    }
    out.aircraft.clear();
    for (const Aircraft& a : aircraft_->all()) {
        AircraftView view;
        view.id = a.id;
        view.def = a.def;
        view.fuel = aircraft_->fuelShare(a);
        view.x = a.x;
        view.y = a.y;
        view.z = a.z;
        view.vx = a.vx;
        view.vy = a.vy;
        view.vz = a.vz;
        view.yaw = a.yaw;
        view.pitch = a.pitch;
        view.roll = a.roll;
        view.tilt = a.tilt;
        view.gear = a.gear;
        view.spin = a.spin;
        view.turretYaw = a.turretYaw;
        view.gunPitch = a.gunPitch;
        view.steer = a.steer;
        view.wheel = a.wheel;
        view.firing = a.firing;
        view.phase = static_cast<uint8_t>(a.phase);
        const AircraftSpec* spec = aircraft_->spec(a.def);
        view.aimPitch = a.aimPitch;
        view.spread = spec != nullptr ? AircraftSystem::riderSpread(*spec, a.heat) : 0.0f;
        view.spinUp = spec != nullptr && spec->spinUpSteps > 0 ? static_cast<float>(a.spinUp) / static_cast<float>(spec->spinUpSteps) : 1.0f;
        view.health = spec != nullptr && spec->maxHp > 0.0f ? std::clamp(a.hp / spec->maxHp, 0.0f, 1.0f) : 1.0f;
        view.ground = map_.heightAt(a.x, a.y);
        if (map_.hasSkyLevel()) {
            view.ground = std::fmax(view.ground, map_.skyRocks().topAt(a.x, a.y, a.z + 0.5f));  // NaN with no rock below it
        }
        view.rider = a.rider;
        view.faction = a.faction;
        view.target = a.target;
        view.waiting = aircraft_->waiting(a);
        view.workUse = a.workUse;
        view.forWork = workFlights_->suits(a);
        out.aircraft.push_back(view);
        // The rider sits on its seat.
        if (a.rider != kNoEntity) {
            const auto it = std::lower_bound(out.things.begin(), out.things.end(), a.rider,
                                             [](const ThingView& tv, Entity value) { return tv.id < value; });
            if (it != out.things.end() && it->id == a.rider) {
                float sx = 0.0f;
                float sy = 0.0f;
                float sz = 0.0f;
                aircraft_->seatAt(a, sx, sy, sz);
                it->riding = a.id;
                it->x = sx;
                it->y = sy;
                it->z = sz;
                it->vx = a.vx / static_cast<float>(kStepsPerRealSecondAt1x);
                it->vy = a.vy / static_cast<float>(kStepsPerRealSecondAt1x);
                it->posture = PawnPosture::Sit;
                it->facingX = std::cos(a.yaw);
                it->facingY = std::sin(a.yaw);
            }
        }
    }
    writeRiders(out);
    writeWaters(out);
    workFlights_->writeView(out);
    out.shuttles.clear();
    for (const Shuttle& s : landing_->shuttles()) {
        ShuttleView view;
        view.id = s.id;
        view.building = s.building;
        view.x = landing_->centreX(s);
        view.y = landing_->centreY(s);
        view.ground = map_.heightAt(view.x, view.y);
        view.rot = static_cast<uint8_t>(s.rot);
        view.phase = static_cast<uint8_t>(s.phase);
        view.progress = landing_->progress(s);
        view.visit = s.visit;
        view.door = landing_->door(s);
        view.craft = s.craft.empty() ? landing_->rules().shuttleDef : s.craft;
        view.faction = s.faction;
        view.purpose = s.squad != 0 ? 1 : s.quest != 0 ? 2 : 0;
        view.aboard = static_cast<int>(s.passengers.size());
        if (!s.guns.empty()) {
            view.gunYaw = static_cast<float>(s.guns.front().yaw);
            view.gunPitch = static_cast<float>(s.guns.front().pitch);
            view.gunBusy = s.guns.front().hasTarget;
        }
        out.shuttles.push_back(view);
    }
    out.airdrops.clear();
    for (const AirdropRun& run : airdrop_->runs()) {
        AirdropView view;
        view.id = run.id;
        airdrop_->place(run, view.x, view.y);
        view.z = run.z;
        view.yaw = std::atan2(run.dirY, run.dirX);
        view.speed = run.speed;
        view.craft = run.craft;
        view.faction = run.faction;
        view.aboard = static_cast<int>(run.kinds.size()) - run.jumped;
        out.airdrops.push_back(std::move(view));
    }
    if (out.landingZoneChanges != landing_->zoneChanges()) {
        out.landingZoneChanges = landing_->zoneChanges();
        out.landingZone = landing_->zoneCells();
    }
    out.goodwill.clear();
    const double today = static_cast<double>(time_.seconds) / static_cast<double>(kSecondsPerDay);
    const float strong = raids_->threatPoints();
    for (const DefId factionId : defs_->idsOfKind("Factions")) {
        const Def& faction = defs_->get(factionId);
        if (faction.flag("secret")) {
            continue;  // the Vigil (docs/design/story.md): nobody is known to know of it
        }
        out.goodwill.push_back(GoodwillView{faction.defName(), trade_->goodwill(faction.defName()),
                                            static_cast<uint8_t>(trade_->relation(faction.defName()))});
        GoodwillView& standing = out.goodwill.back();
        standing.emerged = factionEmerged(faction, today, strong) || std::any_of(raids_->state().factions.begin(), raids_->state().factions.end(),
                                                                                  [&](const std::string& met) { return met == faction.defName(); });
        standing.noReputation = faction.flag("noReputation");
        if (const Grudge* grudge = trade_->grudge(faction.defName())) {
            standing.provoked = true;
            standing.calmAt = grudge->until;
        }
    }
    showNests(out);
    writeAbilities(out);
    writeSpells(out);
    writeCyclones(out);
    writeVolcano(out);
    wires_->views(out.wires);
    for (const WireHandView& hand : out.wireHands) {
        for (WireView& w : out.wires) {
            if (w.id == hand.pose.wire && hand.pose.carrying) {
                w.carrier = hand.pawn;
            }
        }
    }
    out.skyFalls.clear();
    for (const SkyFall& f : clusters_->falls()) {
        SkyFallView view;
        view.id = f.id;
        view.def = f.def;
        view.stuff = f.stuff;
        view.machine = f.role == ClusterRole::None;
        view.rides = f.rides;
        view.rot = f.rot;
        view.startsAt = f.startsAt;
        view.landsAt = f.landsAt;
        view.cluster = f.cluster;
        const Def& def = defs_->get(f.def);
        const CellRect r = view.machine ? CellRect{f.cell.x, f.cell.y, 1, 1, 0}
                                        : footprintRect(f.cell, static_cast<int>(def.number("size.0", 1.0)), static_cast<int>(def.number("size.1", 1.0)), f.rot);
        view.x = static_cast<float>(r.minX) + static_cast<float>(r.sizeX) * 0.5f;
        view.y = static_cast<float>(r.minY) + static_cast<float>(r.sizeY) * 0.5f;
        view.z = map_.heightAt(view.x, view.y, 0);
        out.skyFalls.push_back(view);
    }
    out.clusters.clear();
    for (const MechCluster& c : clusters_->clusters()) {
        out.clusters.push_back(ClusterView{c.id, static_cast<uint8_t>(c.phase), static_cast<float>(c.centre.x) + 0.5f, static_cast<float>(c.centre.y) + 0.5f, c.radius});
    }
    out.sites.clear();
    for (const Site& site : sites_->sites()) {
        if (!site.stocked) {
            continue;  // nobody has been near it: the player doesn't know of it
        }
        SiteView view;
        view.key = site.key;
        view.kind = site.kind;
        const Def* siteDef = SiteSystem::kindDef(*defs_, site.kind);
        view.label = siteDef != nullptr ? siteDef->label() : site.kind;
        view.rect = site.rect;
        view.entrance = site.entrance;
        view.entered = site.entered;
        view.cleared = site.cleared;
        view.claimed = site.claimed;
        view.canClaim = SiteSystem::whyNotClaim(site).empty() && (siteDef == nullptr || !siteDef->flag("noClaim"));
        view.clues = static_cast<int>(site.clues.size());
        for (const SiteClue& clue : site.clues) {
            if (clue.read) {
                view.read.push_back(clue.title.empty() ? clue.text : clue.title + ". " + clue.text);
            }
        }
        out.sites.push_back(std::move(view));
    }
    writeQuests(out);

    out.rooms.clear();
    for (const Room& room : rooms_->rooms()) {
        if (!room.enclosed()) {
            continue;  // the outdoors has no stats worth showing
        }
        RoomView view;
        view.id = room.id;
        view.role = room.role;
        view.cellCount = room.cellCount;
        view.bounds = room.bounds;
        view.outdoors = room.outdoors();
        view.openRoofCount = room.openRoofCount;
        view.beds = room.beds;
        view.tables = room.tables;
        view.chairs = room.chairs;
        view.stoves = room.stoves;
        if (const RoomStatValues* stats = roomStats_->statsOf(room.id)) {
            view.hasStats = true;
            view.beauty = stats->beauty;
            view.space = stats->space;
            view.wealth = stats->wealth;
            view.cleanliness = stats->cleanliness;
            view.impressiveness = stats->impressiveness;
        }
        view.temperature = temperature_->roomTemperature(room.id);
        out.rooms.push_back(view);
    }
    out.powerNets = power_->nets();
    out.outdoorTemperature = temperature_->outdoor();
    if (out.floorChanges != floors_->changes()) {
        out.floorChanges = floors_->changes();
        out.floors.clear();
        for (const auto& [index, def] : floors_->all()) {
            const auto stuff = floors_->allStuff().find(index);
            out.floors.push_back(FloorView{map_.surfaceCell(index), def, stuff == floors_->allStuff().end() ? DefId{} : stuff->second});
        }
    }
    if (out.filthChanges != filth_->changes()) {
        out.filthChanges = filth_->changes();
        out.filth.clear();
        for (const auto& [index, piles] : filth_->all()) {
            for (const FilthPile& pile : piles) {
                out.filth.push_back(FilthView{map_.cellAt(index), filth_->kinds()[pile.kind].def, pile.thickness,
                                              pile.wetAt >= 0 ? static_cast<float>(time_.seconds - pile.wetAt) : 0.0f});
            }
        }
    }
    if (out.fireChanges != fire_->changes()) {
        out.fireChanges = fire_->changes();
        out.fires.clear();
        for (const auto& [index, fire] : fire_->all()) {
            out.fires.push_back(FireView{map_.cellAt(index), fire.size});
        }
    }
    if (out.gasChanges != gas_->changes()) {
        out.gasChanges = gas_->changes();
        out.gas.clear();
        for (const auto& [index, g] : gas_->all()) {
            out.gas.push_back(GasView{map_.cellAt(index), g.smoke, g.tox});
        }
    }
    if (out.burntChanges != fire_->burntChanges()) {
        out.burntChanges = fire_->burntChanges();
        out.burnt.clear();
        for (const auto& [index, at] : fire_->burntCells()) {
            (void)at;
            out.burnt.push_back(map_.cellAt(index));
        }
    }
    if (out.homeChanges != fire_->homeChanges()) {
        out.homeChanges = fire_->homeChanges();
        out.homeArea.clear();
        for (const int index : fire_->homeCells()) {
            out.homeArea.push_back(map_.cellAt(index));
        }
    }
    if (out.deepChanges != deepResources_->changes()) {
        out.deepChanges = deepResources_->changes();
        out.deepResources.clear();
        for (const DeepCell& c : deepResources_->saved().cells) {
            out.deepResources.push_back(DeepCellView{map_.cellAt(c.cell), c.def, c.units});
        }
    }
    out.roofCells = rooms_->thinRoofCells();
    out.roofChanges = rooms_->roofChanges();
    if (out.roofAreaChanges != rooms_->roofAreaChanges()) {
        out.roofAreaChanges = rooms_->roofAreaChanges();
        out.roofAreaBuild.clear();
        out.roofAreaRemove.clear();
        for (const auto& [key, mark] : rooms_->roofMarks()) {
            (mark == RoofMark::Build ? out.roofAreaBuild : out.roofAreaRemove).push_back(rooms_->cellOfRoofKey(key));
        }
    }
    out.roofCollapses = roofCollapse_->collapses();
    {
        const WeatherEffects effects = weather_->effects();
        WeatherView& w = out.weather;
        w.year = static_cast<int>(time_.year());
        w.dayOfYear = static_cast<int>(time_.dayOfYear());
        w.season = time_.season();
        w.temperature = static_cast<float>(weather_->outdoorTemperature());
        w.weather = weather_->current();
        w.previous = weather_->previous();
        w.transition = weather_->transition();
        w.skyGlow = effects.skyGlow;
        w.rainRate = effects.rainRate;
        w.snowRate = effects.snowRate;
        w.wetness = effects.wetness;
        w.snowChanges = weather_->snowChanges();
        w.snowCover = static_cast<float>(weather_->snowCellCount()) /
                      static_cast<float>(std::max(1, map_.width() * map_.height()));
    }
    out.projectiles.clear();
    for (const auto [shot, p] : reg.view<const Projectile>().each()) {
        out.projectiles.push_back(ProjectileView{shot, p.def, p.x, p.y, p.z, p.vx, p.vy, p.vz, p.level, -1, DefId{}, 0, 0.0f});
    }
    // Things flung by the magnet gauntlets ride their projectiles (Unreal draws the thing).
    for (const auto [item, flung] : reg.view<const MagnetFlung>().each()) {
        for (ProjectileView& shotView : out.projectiles) {
            if (shotView.id == flung.projectile) {
                shotView.payload = reg.get<Thing>(item).def;
                const StackCount* flungStack = reg.try_get<StackCount>(item);
                shotView.payloadCount = flungStack != nullptr ? flungStack->count : 1;
                shotView.payloadKg = flung.kg;
            }
        }
    }
    for (const auto [grenade, g] : reg.view<const Grenade>().each()) {
        out.projectiles.push_back(ProjectileView{grenade, g.def, g.x, g.y, g.z, g.vx, g.vy, g.vz, g.level, g.fuse, DefId{}, 0, 0.0f});
    }
    for (const auto [shell, s] : reg.view<const ArtilleryShell>().each()) {  // a mortar's: on its arc (docs/design/artillery.md)
        float x = 0.0f;
        float y = 0.0f;
        float z = 0.0f;
        float vx = 0.0f;
        float vy = 0.0f;
        float vz = 0.0f;
        artillery_->shellAt(s, x, y, z, vx, vy, vz);
        out.projectiles.push_back(ProjectileView{shell, s.def, x, y, z, vx, vy, vz, s.level, -1, DefId{}, 0, 0.0f});
    }
    std::sort(out.projectiles.begin(), out.projectiles.end(),
              [](const ProjectileView& a, const ProjectileView& b) { return a.id < b.id; });
    out.burrows = animals_->burrows();
    mounds_->addDigging(out.burrows);  // and what is still on its way up beside a drill
    {
        const NarratorState state = narrator_->state();
        NarratorView& n = out.narrator;
        n.narrator = narrator_->narratorDef();
        n.difficulty = narrator_->difficultyDef();
        n.wealth = state.wealth;
        n.threatPoints = state.points;
        n.questPoints = state.points > 0.0f ? quests_->questPointsFor(2) : 0.0f;
        n.incidents = state.incidents;
        n.nextHostileAt = narrator_->nextThreatAt();
        n.nextFriendlyAt = narrator_->nextFriendlyAt();
        n.buildUp = narrator_->buildUp();
        n.heldBy.clear();
        if (!state.narrator.empty()) {
            eventsHeld(&n.heldBy);
        }
        n.conditions.clear();
        for (const NatureCondition& c : nature_->active()) {
            n.conditions.push_back(NarratorConditionView{defs_->idOf("Incidents", c.incident), c.startsAt, c.endsAt});
        }
    }
    {
        TravelView& t = out.travel;
        t.skipKind = static_cast<uint8_t>(travel_->kind());
        t.skipEndsAt = travel_->progress().endsAt;
        t.canSkipNight = travel_->skipping() ? false : travel_->canSkipNight(t.skipWhy);
        if (travel_->skipping()) {
            t.skipWhy = "time is already being skipped";
        } else if (t.canSkipNight) {
            t.skipWhy.clear();
        }
        t.nights = travel_->progress().nights;
        t.travels = travel_->progress().travels;
        t.visitedBlocks = static_cast<uint32_t>(travel_->visitedCount());
        t.visitedBlockSize = travel_->rules().visitedBlock;
    }
    out.gathering = GatheringView{};
    gatherings_->view(out.gathering);
    // Executions (executions.md): the two of them, from the moment the killer sets out.
    for (const auto [killer, e] : reg.view<const Executioner>().each()) {
        const auto viewOf = [&out](Entity who) -> ThingView* {
            const auto it = std::lower_bound(out.things.begin(), out.things.end(), who, [](const ThingView& one, Entity value) { return one.id < value; });
            return it != out.things.end() && it->id == who ? &*it : nullptr;
        };
        ThingView* k = viewOf(killer);
        ThingView* v = viewOf(e.victim);
        if (k == nullptr || v == nullptr) {
            continue;
        }
        const ExecutionVictim* victim = reg.try_get<ExecutionVictim>(e.victim);
        k->executing = e.victim;
        k->shieldSlung = k->shield.valid();  // that hand has work to do
        v->executedBy = killer;
        k->executionDone = v->executionDone = e.killed;
        k->executionMove = v->executionMove = static_cast<int16_t>(e.phase == ExecutionPhase::Strike ? e.move : -1);
        k->executionSeconds = v->executionSeconds = static_cast<float>(e.steps) / static_cast<float>(kStepsPerRealSecondAt1x);
        // Playing its part it is awake and drawn from its clip; from the moment it is dead it is limp.
        const bool performs = executions_->rules().performs(e);
        v->downedAwake = v->downedAwake || performs;
        v->crawling = v->crawling || performs;
        v->executionTemper = static_cast<uint8_t>(victim != nullptr ? victim->temper : ExecutionTemper::Silent);
    }
    addMotions(out);
}

uint64_t Sim::stateHash() const {
    StateHasher h;
    h.add(time_.seconds);
    // The step clock and the day length, only once they differ from the 48-minute day's (so hashes
    // recorded before day lengths existed still match).
    if (time_.steps != time_.seconds || time_.dayMinutes != kBaseDayMinutes || calendarAcc_ != 0) {
        h.add(time_.steps);
        h.add(static_cast<int64_t>(time_.dayMinutes));
        h.add(static_cast<int64_t>(calendarAcc_));
    }
    if (time_.held != 0) {
        h.add(time_.held);
        h.add(entt::to_integral(timeStop_.caster));
        h.add(static_cast<int64_t>(timeStop_.age));
        h.add(static_cast<int64_t>(timeStop_.life));
        for (const Entity e : things_->loosed()) {
            h.add(entt::to_integral(e));
        }
    }
    for (const Things::Struck& s : things_->struck()) {
        h.add(entt::to_integral(s.who));
        h.add(static_cast<int64_t>(s.left));
        h.add(static_cast<int64_t>(s.rest));
    }
    // The map's ground is fixed after generation, so its hash is taken once. Its building layer
    // follows from the buildings' footprints, hashed below. Map layers that change in play
    // (mining, plants, roofs) must keep their own running hash: hashing a 1 km map takes ~10 ms.
    h.add(groundHash_);
    if (world_) {  // the world doesn't change in play: its hash is taken once
        h.add(worldHash_);
        h.add(world_->startTile());
    }
    h.add(rng_.state());
    h.add(rng_.increment());
    h.add(stockpileCell_.has_value());
    if (godMode_.on) {  // only while on, so hashes recorded before god mode still match
        h.add(true);
        h.add(static_cast<uint64_t>(godMode_.gifts.size()));
        for (const Entity gift : godMode_.gifts) {
            h.add(entt::to_integral(gift));
        }
    }
    if (dev_.any()) {  // likewise only when used
        h.add(dev_.safe);
        h.add(dev_.peace);
        h.add(dev_.homeX);
        h.add(dev_.homeY);
        for (const DevMap& m : dev_.maps) {
            h.add(m.tile);
            h.add(m.leftAt);
        }
    }
    hashFastTravel(h);
    if (devEvents_.next != 1) {  // likewise
        h.add(devEvents_.next);
        for (const DevEventRecord& r : devEvents_.records) {
            h.add(r.id);
            h.add(r.at);
            for (const auto* ids : {&r.squads, &r.visits, &r.quests, &r.clusters, &r.falls}) {
                h.add(static_cast<uint64_t>(ids->size()));
                for (const uint32_t each : *ids) {
                    h.add(each);
                }
            }
            h.add(static_cast<uint64_t>(r.disasters.size() + r.weather.size()));
            h.add(static_cast<uint64_t>(r.mad.size() + r.ill.size()));
            h.add(static_cast<uint64_t>(r.blighted.size() + r.plants.size()));
        }
        uint64_t tagged = 0;
        for (const auto [e, spawned] : things_->registry().view<const DevSpawned>().each()) {
            tagged += splitMix64((static_cast<uint64_t>(entt::to_integral(e)) << 32) ^ spawned.event);  // in any order
        }
        h.add(tagged);
    }
    if (stockpileCell_) {
        simHashCell(h, *stockpileCell_);
    }
    h.add(static_cast<uint64_t>(haulers_.size()));
    for (const Entity pawn : haulers_) {
        h.add(entt::to_integral(pawn));
    }
    h.add(stats_.hauls);
    h.add(stats_.failedJobs);
    h.add(stats_.repaths);
    h.add(plants_->hash());
    if (!map_.skyFill().cells.empty()) {
        for (const auto* made : {&map_.skyFill().corners, &map_.skyFill().cells}) {
            for (const auto& [at, cm] : *made) {
                h.add(at);
                h.add(cm);
            }
        }
    }
    h.add(weather_->hash());
    h.add(mineables_->hash());
    if (!map_.scars().empty()) {
        for (const auto& [cell, amount] : map_.scars()) {
            h.add(cell);
            h.add(static_cast<int>(amount));
        }
    }
    deepResources_->hashState(h);
    designations_->hashState(h);
    research_->hashState(h);
    raids_->hashState(h);
    squads_->hashState(h);
    party_->hashState(h);
    commander_->hashState(h);
    mounds_->hashState(h);
    lair_->hashState(h);
    allies_->hashState(h);
    trade_->hashState(h);
    convoys_->hashState(h);
    traffic_->hashState(h);
    hashTrainFolk(h);
    if (economy_) {
        economy_->hashState(h);
    }
    arena_->hashState(h);
    cityLife_->hashState(h);
    if (cityDamage_) {
        cityDamage_->hashState(h);
    }
    quests_->hashState(h);
    newcomers_->hashState(h);
    ship_->hashState(h);
    starship_->hashState(h);
    caravans_->hashState(h);
    outland_->hashState(h);
    pods_->hashState(h);
    sites_->hashState(h);
    clusters_->hashState(h);
    nests_->hashState(h);
    customs_->hashState(h);
    caller_->hashState(h);
    hashOtherMaps(h);
    hashAssault(h);
    h.add(static_cast<uint64_t>(shuttleTrips_.size()));
    for (const ShuttleTrip& t : shuttleTrips_) {
        h.add(t.stage);
        h.add(t.to);
        h.add(t.fromMap);
        h.add(t.atMap);
        h.add(static_cast<uint64_t>(t.aircraft));
        h.add(static_cast<uint64_t>(t.pawns.size()));
        h.add(t.progress);
    }
    talents_->hashState(h);
    drugs_->hashState(h);
    pathfinder_.hashState(h);
    dangerMaps_.hashState(h);
    zones_->hashState(h);
    floors_->hashState(h);
    roads_->hashState(h);
    wires_->hashState(h);
    flung_->hashState(h);
    abilities_->hashState(h);
    spells_->hashState(h);
    rifts_->hashState(h);
    frost_->hashState(h);
    roots_->hashState(h);
    blizzards_->hashState(h);
    nova_->hashState(h);
    dread_->hashState(h);
    cyclones_->hashState(h);
    volcano_->hashState(h);
    gravity_->hashState(h);
    portals_->hashState(h);
    surge_->hashState(h);
    waves_->hashState(h);
    meteors_->hashState(h);
    martial_->hashState(h);
    h.add(static_cast<int>(spares_->friends) + 2 * static_cast<int>(spares_->built));
    for (const AbilityTune& t : abilityTuning_->changed()) {
        h.add(t.key.data(), t.key.size());
        h.add(t.value);
    }
    filth_->hashState(h);
    grime_->hashState(h);
    baseWear_->hashState(h);
    roomStats_->hashState(h);
    wildlife_->hashState(h);
    animals_->hashState(h);
    husbandry_->hashState(h);
    breeding_->hashState(h);
    fire_->hashState(h);
    gas_->hashState(h);
    flood_->hashState(h);
    oil_->hashState(h);
    fishing_->hashState(h);
    boats_->hashState(h);
    temperature_->hashState(h);
    h.add(map_.upperFloorHash());
    if (map_.anyLevelled()) {
        h.add(map_.levelHash());  // only once something was levelled, so older hashes stay
    }
    roofCollapse_->hashState(h);
    pitchedRoofs_->hashState(h);
    glassHouses_->hashState(h);
    h.add(static_cast<uint64_t>(rooms_->roofMarks().size()));
    for (const auto& [key, mark] : rooms_->roofMarks()) {
        h.add(key);
        h.add(static_cast<uint64_t>(mark));
    }
    areas_->hashState(h);
    departments_->hashState(h);
    stock_->hashState(h);
    landing_->hashState(h);
    aircraft_->hashState(h);
    for (const SeveredPiece& p : health_->severedPieces()) {  // only once something was cut off, so older hashes stay
        h.add(p.id);
        h.add(static_cast<uint64_t>(entt::to_integral(p.from)));
        h.add(static_cast<int>(p.bit));
        h.add(p.x);
        h.add(p.y);
        h.add(p.at);
    }
    spoilage_->hashState(h);
    narrator_->hashState(h);
    disasters_->hashState(h);
    travel_->hashState(h);
    nature_->hashState(h);
    crafting_->hashState(h);
    farming_->hashState(h);

    // The entity ids the registry has handed out: the free list in reuse order (it decides the
    // next ids), then every live thing in id order with its components. The registry's own
    // order of live things depends on its history, and a loaded save doesn't repeat that.
    const entt::registry& reg = things_->registry();
    const auto* entities = reg.storage<Entity>();
    const size_t live = entities->free_list();
    h.add(static_cast<uint64_t>(entities->size()));
    h.add(static_cast<uint64_t>(live));
    for (size_t i = live; i < entities->size(); ++i) {
        h.add(entt::to_integral(entities->data()[i]));
    }
    std::vector<Entity> liveIds(entities->data(), entities->data() + live);
    std::sort(liveIds.begin(), liveIds.end());
    for (const Entity e : liveIds) {
        h.add(entt::to_integral(e));
        // Which components it has, then their fields.
        const bool has[] = {reg.all_of<Thing>(e),        reg.all_of<Position>(e),     reg.all_of<Footprint>(e),
                            reg.all_of<StackCount>(e),   reg.all_of<HitPoints>(e),    reg.all_of<Mover>(e),
                            reg.all_of<Worker>(e),       reg.all_of<WorkSettings>(e), reg.all_of<Carrying>(e),
                            reg.all_of<Colonist>(e),     reg.all_of<Health>(e),       reg.all_of<PlayerControl>(e),
                            reg.all_of<Needs>(e),        reg.all_of<Schedule>(e),     reg.all_of<Bed>(e),
                            reg.all_of<ConstructionSite>(e), reg.all_of<BuiltOf>(e),
                            reg.all_of<MarkedForDeconstruct>(e),
                            reg.all_of<Mood>(e),         reg.all_of<Door>(e),
                            reg.all_of<PawnLooks>(e),
                            reg.all_of<BillList>(e),
                            reg.all_of<PowerPart>(e),
                            reg.all_of<Spoilage>(e)};
        uint64_t mask = 0;
        for (size_t bit = 0; bit < sizeof has / sizeof has[0]; ++bit) {
            mask |= has[bit] ? (uint64_t{1} << bit) : 0;
        }
        h.add(mask);
        if (const Thing* thing = reg.try_get<Thing>(e)) {
            h.add(thing->def.value);
            h.add(static_cast<int>(thing->category));
        }
        if (const Position* pos = reg.try_get<Position>(e)) {
            h.add(pos->x);
            h.add(pos->y);
            h.add(pos->level);
        }
        if (const Footprint* f = reg.try_get<Footprint>(e)) {
            h.add(f->sizeX);
            h.add(f->sizeY);
            h.add(f->blocksMovement);
            h.add(f->isDoor);
            h.add(static_cast<int>(f->obstacleDm));
            simHashCell(h, f->origin);
            h.add(static_cast<int>(f->rotation));
        }
        if (const Window* window = reg.try_get<Window>(e)) {
            h.add(uint64_t{0x3D1A0});  // only walls with a window add anything, so older hashes stay as they were
            h.add(window->broken);
        }
        if (const StackCount* stack = reg.try_get<StackCount>(e)) {
            h.add(stack->count);
        }
        if (const Spoilage* spoilage = reg.try_get<Spoilage>(e)) {
            h.add(spoilage->rot);
            h.add(spoilage->decay);
            h.add(spoilage->poisoned);
            for (const DefId ingredient : spoilage->ingredients) {
                h.add(ingredient.value);
            }
        }
        if (const HitPoints* hp = reg.try_get<HitPoints>(e)) {
            h.add(hp->current);
            h.add(hp->max);
        }
        if (const Mover* mover = reg.try_get<Mover>(e)) {
            h.add(mover->metresPerStep);
            h.add(static_cast<uint64_t>(mover->path.size()));
            for (const CellPos& c : mover->path) {
                simHashCell(h, c);
            }
            h.add(static_cast<uint64_t>(mover->next));
            h.add(mover->vx);
            h.add(mover->vy);
            h.add(mover->fromX);
            h.add(mover->fromY);
            h.add(static_cast<uint64_t>(mover->blockedSteps));
            h.add(static_cast<uint64_t>(mover->ghostSteps));
            h.add(static_cast<uint64_t>(mover->heldSteps));
            h.add(mover->gaveUp);
            if (mover->phaseSteps != 0) {
                h.add(static_cast<uint64_t>(mover->phaseSteps + 0x57C0000U));  // only while phasing, so older hashes stay
            }
            if (mover->climbed != 0.0f) {
                h.add(mover->climbed);  // M2; only when climbing, so older hashes stay
            }
        }
        if (const Colonist* c = reg.try_get<Colonist>(e)) {
            for (const std::string* text : {&c->firstName, &c->nickName, &c->lastName, &c->childhood, &c->adulthood}) {
                h.add(text->data(), text->size());
            }
            h.add(c->female);
            h.add(c->age);
            h.add(c->protagonist);
            if (!c->workGroup.empty()) {
                h.add(c->workGroup.data(), c->workGroup.size());  // only when set, so older hashes stay
            }
            for (const TraitRecord& t : c->traits) {
                h.add(t.def.data(), t.def.size());
                h.add(t.degree);
            }
            for (const SkillRecord& s : c->skills) {
                h.add(s.def.data(), s.def.size());
                h.add(s.level);
                h.add(static_cast<int>(s.passion));
                h.add(s.xp);
                h.add(s.xpToday);
                h.add(s.disabled);
                if (s.bonus != 0) {
                    h.add(s.bonus);  // only when set, so older hashes stay
                }
            }
            for (const std::string& tag : c->disabledWorkTags) {
                h.add(tag.data(), tag.size());
            }
        }
        if (const ConstructionSite* site = reg.try_get<ConstructionSite>(e)) {
            h.add(static_cast<int>(site->stage));
            h.add(site->stuff.value);
            simHashCell(h, site->origin);
            h.add(static_cast<int>(site->rotation));
            h.add(site->sizeX);
            h.add(site->sizeY);
            h.add(static_cast<uint64_t>(site->materials.size()));
            for (const MaterialCount& m : site->materials) {
                h.add(m.item.value);
                h.add(m.needed);
                h.add(m.have);
            }
            h.add(site->workTotal);
            h.add(site->workDone);
            if (site->floor.valid()) {
                h.add(site->floor.value);  // only floor plans, so other games hash as before
            }
        }
        if (const BuiltOf* made = reg.try_get<BuiltOf>(e)) {
            h.add(made->stuff.value);
        }
        if (const PawnLooks* looks = reg.try_get<PawnLooks>(e)) {
            h.add(looks->lineage.data(), looks->lineage.size());
            h.add(looks->female);
            h.add(static_cast<int>(looks->body));
            h.add(looks->weight);
            h.add(looks->height);
            h.add(looks->melanin);
            for (const LooksColor* c : {&looks->naturalHair, &looks->skin, &looks->hair, &looks->eyes}) {
                h.add(c->r);
                h.add(c->g);
                h.add(c->b);
            }
            h.add(looks->faceShape);
            h.add(looks->brow);
            h.add(looks->nose);
            h.add(looks->jaw);
            h.add(looks->hairStyle.data(), looks->hairStyle.size());
            h.add(looks->naturalBeard.data(), looks->naturalBeard.size());
            h.add(looks->beard.data(), looks->beard.size());
            h.add(looks->name.data(), looks->name.size());
            h.add(looks->creator.data(), looks->creator.size());
            h.add(looks->naturalBodyHair);
            h.add(looks->bodyHair);
            for (const std::vector<LooksMark>* marks : {&looks->tattoos, &looks->scars}) {
                h.add(static_cast<uint64_t>(marks->size()));
                for (const LooksMark& m : *marks) {
                    h.add(static_cast<int>(m.region));
                    h.add(static_cast<int>(m.style));
                    h.add(m.u);
                    h.add(m.v);
                    h.add(m.size);
                }
            }
        }
        if (const BillList* list = reg.try_get<BillList>(e)) {
            h.add(list->nextId);
            h.add(static_cast<uint64_t>(list->bills.size()));
            for (const Bill& bill : list->bills) {
                h.add(bill.id);
                h.add(bill.recipe.value);
                h.add(static_cast<int>(bill.mode));
                h.add(bill.count);
                h.add(bill.ordered);
                h.add(bill.suspended);
                h.add(bill.skillMin);
                h.add(bill.skillMax);
                h.add(bill.radius);
                h.add(bill.storeZone);
                h.add(bill.countZone);
                h.add(bill.unpauseAt);
                h.add(bill.satisfied);
                for (const DefId def : bill.disallowed) {
                    h.add(def.value);
                }
            }
        }
        if (const StoreIn* store = reg.try_get<StoreIn>(e)) {
            h.add(store->zone);
        }
        if (reg.all_of<RepairMark>(e)) {
            h.add(0x5250u);
        }
        if (const FitOrder* order = reg.try_get<FitOrder>(e)) {
            h.add(order->part.value);
        }
        if (const FittedParts* parts = reg.try_get<FittedParts>(e)) {
            for (const DefId part : parts->parts) {
                h.add(part.value);
            }
        }
        if (const Fuel* fuel = reg.try_get<Fuel>(e)) {
            h.add(fuel->amount);
            h.add(fuel->autoRefuel);
            h.add(fuel->fillOrdered);
        }
        if (const MovePlan* plan = reg.try_get<MovePlan>(e)) {
            simHashCell(h, plan->to);
            h.add(static_cast<int>(plan->rot));
        }
        if (reg.all_of<NoRepair>(e)) {
            h.add(static_cast<uint64_t>(0x4e6f526570ULL));
        }
        if (reg.all_of<Unowned>(e)) {
            h.add(static_cast<uint64_t>(0x556e6f776eULL));
        }
        if (reg.all_of<CoreTaken>(e)) {
            h.add(static_cast<uint64_t>(0x436f7265ULL));
        }
        if (const HouseGuest* house = reg.try_get<HouseGuest>(e)) {
            h.add(house->quest);
        }
        if (const QuestPrey* prey = reg.try_get<QuestPrey>(e)) {
            h.add(prey->quest);
        }
        if (const StoryPerson* person = reg.try_get<StoryPerson>(e)) {
            h.add(person->key.data(), person->key.size());
            h.add(person->talked);
            if (person->bound) {
                h.add(person->bound);
            }
        }
        if (const StoryChief* chief = reg.try_get<StoryChief>(e)) {
            h.add(chief->faction.data(), chief->faction.size());
            h.add(chief->headTaken);
        }
        if (const QuestGuest* guest = reg.try_get<QuestGuest>(e)) {
            h.add(guest->quest);
            h.add(guest->leaving);
        }
        clusters_->hashPart(e, h);
        hashMechMove(e, h);
        if (reg.any_of<SiteStock, SitePost>(e)) {
            h.add(static_cast<uint64_t>(0x5369746553746bULL));
        }
        if (const ForcedWork* forced = reg.try_get<ForcedWork>(e)) {
            simHashCell(h, forced->anchor);
            h.add(forced->workType.value);
            h.add(forced->prefer.value);
            h.add(forced->growingZone);
        }
        if (const Worker* worker = reg.try_get<Worker>(e)) {
            const Job& job = worker->job;
            h.add(static_cast<int>(job.type));
            h.add(entt::to_integral(job.thing));
            simHashCell(h, job.cell);
            h.add(job.count);
            h.add(entt::to_integral(job.chair));
            h.add(entt::to_integral(job.site));
            h.add(job.progress);
            h.add(job.bill);
            h.add(static_cast<uint64_t>(job.picks.size()));
            for (const BillPick& pick : job.picks) {
                h.add(entt::to_integral(pick.item));
                h.add(pick.count);
            }
            h.add(static_cast<uint64_t>(job.used.size()));
            for (const BillUsed& used : job.used) {
                h.add(used.def.value);
                h.add(used.count);
            }
            h.add(job.workType.value);
            if (job.activity.valid()) {
                h.add(job.activity.value);
            }
            h.add(job.forced);
            h.add(static_cast<int>(job.handsOn));
            h.add(static_cast<int>(job.step));
            h.add(static_cast<int>(job.walk));
            h.add(static_cast<int>(job.repaths));
            h.add(job.startedAt);
            h.add(job.until);
            h.add(job.path.slot);
            h.add(job.path.serial);
            h.add(static_cast<uint64_t>(worker->avoid.size()));
            for (const AvoidTarget& avoid : worker->avoid) {
                h.add(entt::to_integral(avoid.target.thing));
                simHashCell(h, avoid.target.cell);
                h.add(avoid.until);
            }
        }
        if (const WorkSettings* work = reg.try_get<WorkSettings>(e)) {
            h.add(static_cast<uint64_t>(work->entries.size()));
            for (const WorkPriority& entry : work->entries) {
                h.add(entry.workType.value);
                h.add(static_cast<int>(entry.priority));
                h.add(entry.disabled);
            }
        }
        if (const Carrying* carrying = reg.try_get<Carrying>(e)) {
            h.add(entt::to_integral(carrying->thing));
        }
        if (const Needs* needs = reg.try_get<Needs>(e)) {
            h.add(needs->food);
            h.add(needs->rest);
            h.add(needs->malnutrition);
            h.add(needs->foodSearchAfter);
            if (needs->fat != 0.0f || needs->muscle != 0.0f) {
                h.add(needs->fat);
                h.add(needs->muscle);
            }
        }
        if (const Joy* joy = reg.try_get<Joy>(e)) {
            h.add(joy->level);
            h.add(joy->comfort);
            h.add(joy->outdoors);
            h.add(static_cast<uint64_t>(joy->tolerance.size()));
            for (const JoyTolerance& t : joy->tolerance) {
                h.add(t.kind.data(), t.kind.size());
                h.add(t.amount);
                h.add(static_cast<int>(t.bored));
            }
        }
        if (const Mood* mood = reg.try_get<Mood>(e)) {
            h.add(mood->level);
            h.add(static_cast<int>(mood->band));
            h.add(static_cast<uint64_t>(mood->memories.size()));
            for (const Memory& memory : mood->memories) {
                h.add(memory.def.data(), memory.def.size());
                h.add(memory.expires);
            }
        }
        if (const Schedule* schedule = reg.try_get<Schedule>(e)) {
            for (const ScheduleKind kind : schedule->hours) {
                h.add(static_cast<int>(kind));
            }
        }
        if (const Door* door = reg.try_get<Door>(e)) {
            h.add(static_cast<uint64_t>(door->progress));
            h.add(static_cast<uint64_t>(door->hold));
            h.add(door->open);
            h.add(static_cast<int>(door->order));
        }
        if (reg.all_of<Forbidden>(e)) {
            h.add(std::string_view("forbidden").size());
        }
        if (reg.all_of<HaulMarked>(e)) {
            h.add(std::string_view("haulMarked").size());
        }
        if (const PowerPart* power = reg.try_get<PowerPart>(e)) {
            h.add(power->on);
            h.add(power->powered);
            h.add(power->stored);
            h.add(power->draw);
        }
        if (const Bed* bed = reg.try_get<Bed>(e)) {
            // An owner destroyed this very step is struck off in the next one, and by loading.
            const auto there = [&](Entity owner) { return reg.valid(owner); };
            h.add(static_cast<uint64_t>(std::count_if(bed->owners.begin(), bed->owners.end(), there)));
            for (const Entity owner : bed->owners) {
                if (there(owner)) {
                    h.add(entt::to_integral(owner));
                }
            }
        }
        if (const Health* health = reg.try_get<Health>(e)) {
            h.add(health->protagonist);
            h.add(static_cast<int>(health->rest));
            h.add(static_cast<uint64_t>(health->injuries.size()));
            for (const Injury& injury : health->injuries) {
                h.add(static_cast<int>(injury.part));
                h.add(injury.hediff.value);
                h.add(injury.severity);
                h.add(injury.tendQuality);
                h.add(injury.peak);
                h.add(injury.infectAt);
            }
            h.add(static_cast<uint64_t>(health->diseases.size()));
            for (const Disease& disease : health->diseases) {
                h.add(disease.def.value);
                h.add(disease.severity);
                h.add(disease.tendQuality);
                h.add(disease.tendedUntil);
                h.add(disease.tendTotal);
                h.add(static_cast<int>(disease.part));
            }
            h.add(static_cast<uint64_t>(health->immunities.size()));
            for (const Immunity& immunity : health->immunities) {
                h.add(immunity.def.value);
                h.add(immunity.level);
            }
            h.add(static_cast<uint64_t>(health->missing.size()));
            for (const MissingPart& missing : health->missing) {
                h.add(static_cast<int>(missing.part));
                h.add(missing.tendQuality);
            }
            h.add(static_cast<uint64_t>(health->added.size()));
            for (const AddedPart& added : health->added) {
                h.add(static_cast<int>(added.part));
                h.add(added.hediff.value);
            }
            h.add(health->bloodLoss);
            if (health->bleedStoppedAt >= 0) {
                h.add(health->bleedStoppedAt);
            }
            for (const int64_t hurtAt : health->zoneHurtAt) {
                if (hurtAt >= 0) {
                    h.add(hurtAt);
                }
            }
            for (const float pile : health->zoneOverkill) {
                if (pile > 0.0f) {
                    h.add(pile);
                }
            }
            h.add(health->dead);
            h.add(static_cast<int>(health->cause));
            if (const CorpseRot* corpse = reg.try_get<CorpseRot>(e)) {
                h.add(corpse->days);
            }
            if (const GaitState* gait = reg.try_get<GaitState>(e)) {  // nothing while nobody sprints or walks
                h.add(uint64_t{0x6A17});
                h.add(static_cast<int>(gait->chosen));
                h.add(gait->winded);
                h.add(gait->sprintSteps);
                h.add(gait->pauseSteps);
                h.add(gait->breathUntil);
            }
            if (!health->environment.empty()) {
                h.add(static_cast<uint64_t>(health->environment.size()));
                for (const EnvironmentHediff& env : health->environment) {
                    h.add(env.def.value);
                    h.add(env.severity);
                }
            }
        }
        medicine_->hashPawn(e, h);
        surgery_->hashPawn(e, h);
        combat_->hashThing(e, h);
        explosives_->hashThing(e, h);
        fighters_->hashThing(e, h);
        party_->hashThing(e, h);
        animals_->hashThing(e, h);
        raids_->hashThing(e, h);
        prisoners_->hashThing(e, h);
        trade_->hashThing(e, h);
        husbandry_->hashThing(e, h);
        breeding_->hashThing(e, h);
        eggLaying_->hashThing(e, h);
        fire_->hashThing(e, h);
        melee_->hashThing(e, h);
        social_->hashThing(e, h);
        attendants_->hashThing(e, h);
        defense_->hashThing(e, h);
        oil_->hashThing(e, h);
        fishing_->hashThing(e, h);
        swimPools_->hashThing(e, h);
        artillery_->hashThing(e, h);
        resonance_->hashThing(e, h);
        facilities_->hashThing(e, h);
        burials_->hashThing(e, h);
        binders_->hashThing(e, h);
        patches_->hashThing(e, h);
        apparel_->hashThing(e, h);
        mentalBreaks_->hashThing(e, h);
        inspirations_->hashThing(e, h);
        riding_->hashThing(e, h);
        thrown_->hashThing(e, h);
        flight_->hashThing(e, h);
        walls_->hashThing(e, h);
        gaze_->hashThing(e, h);
        haunts_->hashThing(e, h);
        rifts_->hashThing(e, h);
        glide_->hashThing(e, h);
        levitate_->hashThing(e, h);
        dread_->hashThing(e, h);
        workFlights_->hashThing(e, h);
        health_->hashWings(e, h);
    }
    airdrop_->hashState(h);
    gatherings_->hashState(h);  // nothing until there has been one
    glide_->hashState(h);  // nothing unless the developer settings changed a number
    workFlights_->hashState(h);
    riding_->hashState(h);
    mountCalls_->hashState(h);
    apparel_->hashState(h);
    parkour_->hash(h);  // adds nothing while nobody vaults, climbs or stands on a top, so older hashes stay
    coverTaker_->hash(h);  // nothing while nobody is in cover
    pawnCarrier_->hash(h);  // nothing while nobody carries a body by hand
    executions_->hash(h);  // nothing while there is none
    return h.value();
}

void Sim::stepMany(int64_t steps) {
    for (int64_t i = 0; i < steps; ++i) {
        step();
    }
}

void Sim::applyScannerCommand(const ScannerCommand& command, uint64_t id) {
    const Entity building = command.building;
    if (!things_->spawned(building) || jobs_->deepKindOf(building) != DeepWorkKind::LongScan) {
        commandFailed(id, "that is not a long-range mineral scanner");
        return;
    }
    const Def& def = defs_->get(things_->registry().get<Thing>(building).def);
    bool allowed = false;
    for (size_t i = 0; i < def.count("deepWork.ores"); ++i) {
        allowed = allowed || def.textAt("deepWork.ores", i) == command.ore;
    }
    const DefId ore = defs_->idOf("Things", command.ore);
    if (!allowed || !ore.valid()) {
        commandFailed(id, "the scanner can't be tuned to '" + command.ore + "'");
        return;
    }
    deepResources_->setTune(things_->registry().get<Footprint>(building).origin, ore);
}


// How fast the pawn walks, as a share of its def's speed: its load, the moveSpeed talents, a bullet stagger, what it
// wears and hunger (a starving pawn walks at 75%, needs.md "Starving"). The movement system and the snapshot (for the
// player's own walk in direct mode) both use it.
bool Sim::unstuckPawn(Entity pawn, std::string& error) {
    entt::registry& reg = things_->registry();
    if (!things_->exists(pawn) || !reg.all_of<Position, Mover>(pawn)) {
        error = "that pawn can't be moved";
        return false;
    }
    Position& pos = reg.get<Position>(pawn);
    const int level = pos.level;
    const int px = static_cast<int>(std::floor(pos.x));
    const int py = static_cast<int>(std::floor(pos.y));
    // Clear: walkable, the pawn fits at its middle, no deep water, and at least three of the eight cells round it
    // walkable too (so not a pocket between walls). Rings outwards, row order within a ring, so it is always the same.
    const auto clear = [&](CellPos c) {
        if (!map_.inBounds(c) || !map_.walkable(c) || !pawnFitsAt(map_, static_cast<float>(c.x) + 0.5f, static_cast<float>(c.y) + 0.5f, kPawnRadius, c.level) ||
            waterContactAt(map_, static_cast<float>(c.x) + 0.5f, static_cast<float>(c.y) + 0.5f, c.level, bodyHeightM(pawn)).swimming()) {
            return false;
        }
        int open = 0;
        for (int dy = -1; dy <= 1; ++dy) {
            for (int dx = -1; dx <= 1; ++dx) {
                const CellPos n{c.x + dx, c.y + dy, c.level};
                open += (dx != 0 || dy != 0) && map_.inBounds(n) && map_.walkable(n) ? 1 : 0;
            }
        }
        return open >= 3;
    };
    constexpr int kUnstuckReach = 12;
    for (int ring = 0; ring <= kUnstuckReach; ++ring) {
        for (int y = py - ring; y <= py + ring; ++y) {
            for (int x = px - ring; x <= px + ring; ++x) {
                if (std::max(std::abs(x - px), std::abs(y - py)) != ring || !clear(CellPos{x, y, level})) {
                    continue;
                }
                pos.x = static_cast<float>(x) + 0.5f;
                pos.y = static_cast<float>(y) + 0.5f;
                Mover& mover = reg.get<Mover>(pawn);
                mover.path.clear();
                mover.next = 0;
                mover.vx = 0.0f;
                mover.vy = 0.0f;
                mover.fromX = pos.x;
                mover.fromY = pos.y;
                mover.blockedSteps = 0;
                mover.heldSteps = 0;
                mover.ghostSteps = 0;
                mover.stuckSteps = 0;
                mover.phaseSteps = 0;
                return true;
            }
        }
    }
    error = "no clear spot nearby";
    return false;
}

bool Sim::pawnSwimming(Entity pawn) const {
    const entt::registry& reg = things_->registry();
    const Position* pos = reg.valid(pawn) ? reg.try_get<Position>(pawn) : nullptr;
    return pos != nullptr && !reg.all_of<Rider>(pawn) && aircraft_->ridden(pawn) == nullptr &&  // in a boat, over a lake: dry
           waterContactAt(map_, pos->x, pos->y, pos->level, bodyHeightM(pawn)).swimming();
}

float Sim::bodyHeightM(Entity pawn) const {
    const entt::registry& reg = things_->registry();
    if (!reg.valid(pawn)) {
        return kPersonHeightM;
    }
    if (const PawnLooks* looks = reg.try_get<PawnLooks>(pawn)) {
        return kPersonHeightM * std::clamp(looks->height, 0.5f, 1.5f);
    }
    const float animal = animals_ ? animals_->bodySize(pawn) : 0.0f;
    if (animal > 0.0f) {
        return std::clamp(0.9f * std::sqrt(animal), 0.25f, 3.0f);
    }
    return kPersonHeightM;
}

float Sim::lowestPartHealth(Entity pawn) const {
    const entt::registry& reg = things_->registry();
    const Health* h = reg.try_get<Health>(pawn);
    if (h == nullptr || !reg.all_of<Thing>(pawn)) {
        return 1.0f;
    }
    if (h->dead) {
        return 0.0f;
    }
    float lowest = 1.0f;
    if (!h->zones.empty()) {
        for (const float z : h->zones) {
            lowest = std::min(lowest, z);
        }
        return std::clamp(lowest, 0.0f, 1.0f);
    }
    const int parts = health_->partCount(reg.get<Thing>(pawn).def);
    for (int i = 0; i < parts; ++i) {
        const float max = health_->partMaxHitPoints(pawn, i);
        if (max > 0.0f) {
            lowest = std::min(lowest, health_->partHitPoints(pawn, i) / max);
        }
    }
    return std::clamp(lowest, 0.0f, 1.0f);
}

float Sim::wholeHealth(Entity pawn) const {
    // The share of all its hit points it still has (body zones: their mean), 0 to 1: a machine sheds parts as it falls.
    const entt::registry& reg = things_->registry();
    const Health* h = reg.try_get<Health>(pawn);
    if (h == nullptr || !reg.all_of<Thing>(pawn)) {
        return 1.0f;
    }
    if (h->dead) {
        return 0.0f;
    }
    if (!h->zones.empty()) {
        float sum = 0.0f;
        for (const float z : h->zones) {
            sum += std::clamp(z, 0.0f, 1.0f);
        }
        return sum / static_cast<float>(h->zones.size());
    }
    float have = 0.0f;
    float most = 0.0f;
    const int parts = health_->partCount(reg.get<Thing>(pawn).def);
    for (int i = 0; i < parts; ++i) {
        const float max = health_->partMaxHitPoints(pawn, i);
        if (max > 0.0f) {
            most += max;
            have += std::clamp(health_->partHitPoints(pawn, i), 0.0f, max);
        }
    }
    return most > 0.0f ? std::clamp(have / most, 0.0f, 1.0f) : 1.0f;
}

float Sim::pawnMoveFactor(Entity pawn) const {
    // The gait's share of the pace (docs/design/gait.md): an AI pawn sprints at sprintFactor, runs at runFactor in a fight
    // and goes at its everyday pace (RimWorld's) otherwise. The player's body is moved by Unreal at its own gait's share.
    const entt::registry& reg = things_->registry();
    float gait = 1.0f;
    if (martial_ != nullptr && martial_->turnsItself(pawn)) {
        return 0.0f;  // the move has their legs
    }
    if (reg.valid(pawn) && !reg.any_of<PlayerControl, Animal, Visitor>(pawn)) {
        if (pawnSprinting(pawn)) {
            gait = gaitRules_.sprintFactor;
        } else if (const Fighter* fighter = reg.try_get<Fighter>(pawn); fighter != nullptr && !fighter->known.empty()) {
            gait = gaitRules_.runFactor;
        } else if (const PartyMember* member = reg.try_get<PartyMember>(pawn); member != nullptr && member->with && member->hurry > 0) {
            gait = gaitRules_.runFactor;  // behind the player, who waits for nobody
        } else {
            gait = gaitRules_.aiEverydayFactor;
        }
    }
    return jobs_->loadSpeedFactor(pawn) * static_cast<float>(talents_->statFactor(pawn, "moveSpeed")) *
           combat_->staggerSpeedFactor(pawn) * combat_->apparelStats().moveFactor(things_->registry(), pawn) * gait *
           pawnCarrier_->moveFactor(pawn) * facilities_->moveFactor(pawn) * spells_->moveFactor(pawn) * rifts_->moveFactor(pawn) * cyclones_->moveFactor(pawn) * gravity_->moveFactor(pawn) * blizzards_->moveFactor(pawn) * nova_->moveFactor(pawn) *
           (reg.valid(pawn) && reg.all_of<SwimFresh>(pawn) && reg.get<SwimFresh>(pawn).until > time_.seconds ? swimPools_->rules().freshMove : 1.0f) *
           (reg.valid(pawn) && reg.all_of<Health>(pawn) ? reg.get<Health>(pawn).moveBoost : 1.0f);
}

bool Sim::pawnSprinting(Entity pawn) const {
    const entt::registry& reg = things_->registry();
    if (!reg.valid(pawn) || reg.any_of<Animal, Visitor>(pawn)) {
        return false;
    }
    const GaitState* g = reg.try_get<GaitState>(pawn);
    const bool spent = melee_->soulsOn() && melee_->stamina(pawn) <= 0.0f;
    if (reg.all_of<PlayerControl>(pawn)) {
        return g != nullptr && g->chosen == Gait::Sprint && !spent;  // the player's sprint key (gait.md)
    }
    // An AI pawn that ran its bar out sprinting runs until half of it is back (GaitRules windedRecoverShare).
    if (pawnWantsSprint(pawn) && !spent && (g == nullptr || !g->winded)) {
        return true;
    }
    // `race.tireless`: wherever it goes, it goes flat out, and it never runs out of breath (the Guess, party-line.md).
    const Fighter* fighter = reg.try_get<Fighter>(pawn);
    return fighter != nullptr && fighter->walk == 2 && !reg.all_of<Colonist>(pawn) && defs_->get(reg.get<Thing>(pawn).def).flag("race.tireless");
}

Gait Sim::pawnGait(Entity pawn) const {
    const entt::registry& reg = things_->registry();
    if (!reg.valid(pawn)) {
        return Gait::Run;
    }
    if (pawnSprinting(pawn)) {
        return Gait::Sprint;
    }
    if (reg.all_of<PlayerControl>(pawn)) {
        const GaitState* g = reg.try_get<GaitState>(pawn);
        return g != nullptr && g->chosen == Gait::Walk ? Gait::Walk : Gait::Run;
    }
    // AI pawns and animals: by the pace they go at (metres per step to metres per real second).
    const Mover* mover = reg.try_get<Mover>(pawn);
    const float pace = mover != nullptr ? mover->pace * 30.0f : 0.0f;
    return pace > 0.0f && pace < gaitRules_.aiWalkBelow ? Gait::Walk : Gait::Run;
}

bool Sim::pawnBreathing(Entity pawn) const {
    const entt::registry& reg = things_->registry();
    const GaitState* g = reg.valid(pawn) ? reg.try_get<GaitState>(pawn) : nullptr;
    return g != nullptr && g->sprintSteps == 0 && time_.steps < g->breathUntil;
}

void Sim::gaitStep() {
    entt::registry& reg = things_->registry();
    // Everyone who sprints now or still has a gait clock, in id order (the same game on every machine).
    gaitOrder_.clear();
    for (const Entity pawn : reg.view<Mover, Position>()) {
        if (reg.all_of<GaitState>(pawn) || pawnSprinting(pawn)) {
            gaitOrder_.push_back(pawn);
        }
    }
    std::sort(gaitOrder_.begin(), gaitOrder_.end());
    const float drain = gaitRules_.sprintStaminaPerSecond / 30.0f;
    const float minStep = gaitRules_.sprintMinSpeed / 30.0f;
    for (const Entity pawn : gaitOrder_) {
        const Mover& mover = reg.get<Mover>(pawn);
        const bool moving = mover.vx * mover.vx + mover.vy * mover.vy >= minStep * minStep;
        const Health* health = reg.try_get<Health>(pawn);
        const bool sprinting = moving && pawnSprinting(pawn) && (health == nullptr || (!health->downed && !health->dead));
        GaitState* g = reg.try_get<GaitState>(pawn);
        if (sprinting) {
            if (g == nullptr) {
                g = &reg.emplace<GaitState>(pawn);
            }
            ++g->sprintSteps;
            g->pauseSteps = 0;
            if (melee_->soulsOn()) {
                melee_->spendStamina(pawn, drain, MeleeSystem::StaminaUse::Legs);
                if (melee_->stamina(pawn) <= 0.0f) {
                    // Out of breath: the player's sprint turns back into a run (Unreal turns its key off), an AI pawn
                    // runs on until half its bar is back.
                    if (reg.all_of<PlayerControl>(pawn)) {
                        g->chosen = Gait::Run;
                    } else {
                        g->winded = true;
                    }
                }
            }
            continue;
        }
        if (g == nullptr) {
            continue;
        }
        if (g->sprintSteps > 0) {
            // A short stop (a skid, a bump) is still the same sprint; a longer one ends it, from when it stopped.
            // (Only while it still means to sprint: the player's key still on, an AI pawn still running from or at someone.)
            if (++g->pauseSteps <= gaitRules_.sprintPauseSteps && pawnSprinting(pawn)) {
                continue;
            }
            // The breather (sneed: 5 s of sprinting, 1.66 s with no stamina back).
            g->breathUntil = time_.steps - (g->pauseSteps - 1) +
                             static_cast<int64_t>(static_cast<float>(g->sprintSteps) * gaitRules_.breatherShare + 0.5f);
            g->sprintSteps = 0;
            g->pauseSteps = 0;
        }
        if (g->winded && (!melee_->soulsOn() || melee_->staminaShare(pawn) >= gaitRules_.windedRecoverShare)) {
            g->winded = false;
        }
        const bool player = reg.all_of<PlayerControl>(pawn);
        if (!g->winded && time_.steps >= g->breathUntil && (!player || g->chosen == Gait::Run)) {
            reg.remove<GaitState>(pawn);  // nothing left to keep
        }
    }
}

bool Sim::pawnWantsSprint(Entity pawn) const {
    const entt::registry& reg = things_->registry();
    if (!reg.valid(pawn) || reg.any_of<PlayerControl, Animal, Visitor>(pawn)) {
        return false;  // visitors walk as fleeing fighters (Trade.h) but are in no hurry
    }
    // Fighters: fleeing or charging into melee (FighterSystem::sprinting, focus.md); carrying a downed friend to cover too.
    if (const Fighter* fighter = reg.try_get<Fighter>(pawn)) {
        return fighters_->sprinting(pawn) || fighter->mode == FightMode::Rescue;
    }
    // Emergencies at work (sneed 2026-11-17, controls.md): rescuing a downed colonist, beating out a fire.
    if (const Worker* worker = reg.try_get<Worker>(pawn)) {
        if (worker->job.type == JobType::FollowPlayer) {
            const PartyMember* member = reg.try_get<PartyMember>(pawn);
            return member != nullptr && member->with && member->hurry > 1;  // far behind the player
        }
        return worker->job.type == JobType::Rescue || worker->job.type == JobType::ExtinguishFire;
    }
    return false;
}

}  // namespace colony
